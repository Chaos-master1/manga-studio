#include "WebtoonExporter.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "core/units/PageGeometry.h"
#include "../render3d/WicImageCodec.h"

#include <QDir>
#include <QImage>
#include <QPainter>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{

qint64 scoreScanlineInkAndVariance(const QImage &img, int y)
{
    const QImage argb = (img.format() == QImage::Format_ARGB32 || img.format() == QImage::Format_RGB32)
        ? img
        : img.convertToFormat(QImage::Format_ARGB32);
    const int w = argb.width();
    const QRgb *row = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
    qint64 score = 0;
    int prevLum = 255;
    for (int x = 0; x < w; ++x) {
        const QRgb px = row[x];
        const int r = qRed(px);
        const int g = qGreen(px);
        const int b = qBlue(px);
        const int lum = (r + g + b) / 3;
        if (r < 246 || g < 246 || b < 246) {
            score += (255 - lum) + 12;
        }
        if (x > 0) {
            score += std::abs(lum - prevLum);
        }
        prevLum = lum;
    }
    return score;
}

/* Pure shared boundary decision. img holds the uncut suffix starting at global cutStartInImg
 * and has at least min(remainingTotalH, maxSliceHeight + 1) valid rows from startInImg. */
int findNextCutOffsetInSuffix(const QImage &img, int startInImg, int remainingTotalH, int maxSliceH, int minSliceH)
{
    if (remainingTotalH <= 0) return 0;
    if (remainingTotalH <= maxSliceH) return remainingTotalH;

    const int idealEnd = startInImg + maxSliceH;
    int searchMin = std::max(startInImg + std::min(256, maxSliceH / 2), idealEnd - 96);
    if (minSliceH > 0) {
        searchMin = std::max(searchMin, startInImg + std::min(minSliceH, maxSliceH));
    }
    searchMin = std::min(searchMin, idealEnd);

    int bestY = idealEnd;
    qint64 bestScore = std::numeric_limits<qint64>::max();
    for (int candY = searchMin; candY <= idealEnd; ++candY) {
        if (candY >= img.height()) break;
        const qint64 s = scoreScanlineInkAndVariance(img, candY);
        if (s < bestScore || (s == 0 && bestScore == 0 && candY <= idealEnd)) {
            bestScore = s;
            bestY = candY;
        }
    }
    const int offset = bestY - startInImg;
    return std::max(1, std::min(offset, maxSliceH));
}

int clampedWidth(const WebtoonExportOptions &o)
{
    return std::clamp(o.stripWidthPx, 320, 2048);
}

int clampedMaxSliceH(const WebtoonExportOptions &o)
{
    return std::clamp(o.maxSliceHeightPx, 320, 4096);
}

int clampedGap(const WebtoonExportOptions &o)
{
    return std::clamp(o.pageGapPx, 0, 256);
}

PageRenderOptions makeWebtoonRenderOptions(
    const ProjectDocument &doc,
    Panel3DManager *mgr,
    ScreentoneLibrary *sc,
    BalloonStyleLibrary *bl,
    TextStyleLibrary *tl,
    bool burnText)
{
    const QSizeF canvasMm = PageGeometry::canvasSizeMm(doc.pageSpec);
    PageRenderOptions opts;
    opts.view = &doc.view;
    opts.screentoneLibrary = sc;
    opts.balloonStyleLibrary = bl;
    opts.textStyleLibrary = tl;
    opts.panel3DManager = mgr;
    opts.forExport = true;
    opts.burnText = burnText;
    opts.showGuidesAndMeta = false;
    opts.pageWidthMm = canvasMm.width();
    opts.pageHeightMm = canvasMm.height();
    opts.materialAssets = &doc.materialAssets;
    opts.blobsRootPath = mgr ? mgr->projectBlobsRoot() : QString();
    return opts;
}

/* Bounded rolling uncut-suffix buffer. Never retains more than one slice tail + one page of rows. */
class RollingSliceWriter
{
public:
    RollingSliceWriter(const QDir &outDir, const WebtoonExportOptions &opts, int widthPx, int maxSliceH)
        : m_dir(outDir)
        , m_opts(opts)
        , m_widthPx(widthPx)
        , m_maxSliceH(maxSliceH)
    {
    }

    bool ok() const { return m_ok; }

    bool appendPage(const QImage &pageImg, int slotHeightPx, int gapAfterPx)
    {
        if (!m_ok || pageImg.isNull() || slotHeightPx <= 0) {
            m_ok = false;
            m_result.errorMessage = QStringLiteral("Webtoon slice buffer received an invalid page image.");
            return false;
        }
        const int gap = qMax(0, gapAfterPx);
        const int neededH = m_buf.height() + slotHeightPx + gap;
        QImage grown(m_widthPx, neededH, QImage::Format_ARGB32);
        grown.fill(Qt::white);
        if (m_buf.height() > 0) {
            QPainter blit(&grown);
            blit.drawImage(0, 0, m_buf);
            blit.end();
        }
        {
            QPainter bp(&grown);
            if (pageImg.width() == m_widthPx && pageImg.height() == slotHeightPx) {
                bp.drawImage(0, m_buf.height(), pageImg);
            } else {
                bp.setRenderHint(QPainter::SmoothPixmapTransform, true);
                bp.drawImage(QRectF(0.0, static_cast<qreal>(m_buf.height()), static_cast<qreal>(m_widthPx), static_cast<qreal>(slotHeightPx)),
                             pageImg, QRectF(pageImg.rect()));
            }
            bp.end();
        }
        m_buf = grown;
        m_totalAppendedRows += (slotHeightPx + gap);
        m_result.totalStitchedHeight = m_totalAppendedRows;

        while (m_unconsumedRows() > m_maxSliceH) {
            if (!emitNextSlice(0)) return false;
        }
        return true;
    }

    bool finish()
    {
        if (!m_ok) return false;
        while (m_unconsumedRows() > 0) {
            if (!emitNextSlice(0)) return false;
        }
        m_result.sliceCount = m_result.writtenFiles.size();
        m_result.success = m_ok && m_result.sliceCount > 0;
        return m_result.success;
    }

    WebtoonExportResult result() const { return m_result; }

private:
    int m_unconsumedRows() const { return m_buf.height(); }

    bool emitNextSlice(int minSliceH)
    {
        const int rem = m_unconsumedRows();
        if (rem <= 0) return true;
        const int sliceH = findNextCutOffsetInSuffix(m_buf, 0, rem, m_maxSliceH, minSliceH);
        const QImage slice = m_buf.copy(0, 0, m_widthPx, sliceH);
        const int nextIdx = m_result.writtenFiles.size() + 1;
        const QString ext = m_opts.useJpeg ? QStringLiteral("jpg") : QStringLiteral("png");
        const QString outPath = m_dir.filePath(QStringLiteral("episode_%1.%2")
                                                  .arg(nextIdx, 3, 10, QChar('0'))
                                                  .arg(ext));
        QString saveErr;
        bool saved = false;
        if (m_opts.useJpeg) {
            saved = Render3D::WicImageCodec::saveJpeg(slice, outPath, m_opts.jpegQuality, &saveErr);
        } else {
            saved = Render3D::WicImageCodec::savePng(slice.convertToFormat(QImage::Format_RGB32), outPath, &saveErr);
        }
        if (!saved) {
            m_ok = false;
            m_result.errorMessage = saveErr.isEmpty()
                ? QStringLiteral("Failed saving Webtoon slice: %1").arg(outPath)
                : saveErr;
            m_result.success = false;
            return false;
        }
        m_result.writtenFiles.append(outPath);
        const int nextCutGlobal = (m_result.cutEndPositionsY.isEmpty() ? 0 : m_result.cutEndPositionsY.last()) + sliceH;
        m_result.cutEndPositionsY.append(nextCutGlobal);

        if (sliceH < m_buf.height()) {
            QImage rest = m_buf.copy(0, sliceH, m_widthPx, m_buf.height() - sliceH);
            m_buf = rest;
        } else {
            m_buf = QImage();
        }
        return true;
    }

    QDir m_dir;
    WebtoonExportOptions m_opts;
    int m_widthPx = 800;
    int m_maxSliceH = 1280;
    QImage m_buf;
    int m_totalAppendedRows = 0;
    bool m_ok = true;
    WebtoonExportResult m_result;
};

} // namespace

WebtoonExportResult WebtoonExporter::exportVerticalStrip(
    const ProjectDocument &document,
    const QString &outputDir,
    Panel3DManager *panel3DManager,
    ScreentoneLibrary *screentones,
    BalloonStyleLibrary *balloons,
    TextStyleLibrary *textStyles,
    const WebtoonExportOptions &options)
{
    WebtoonExportResult res;
    if (document.pages.isEmpty()) {
        res.errorMessage = QStringLiteral("Cannot export Webtoon strip: project has no pages.");
        return res;
    }
    if (outputDir.trimmed().isEmpty()) {
        res.errorMessage = QStringLiteral("Webtoon export folder is empty.");
        return res;
    }

    QDir dir(outputDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        res.errorMessage = QStringLiteral("Failed to create Webtoon export folder: %1").arg(outputDir);
        return res;
    }

    const int widthPx = clampedWidth(options);
    const int maxSliceH = clampedMaxSliceH(options);
    const int gapPx = clampedGap(options);
    const QSizeF canvasMm = PageGeometry::canvasSizeMm(document.pageSpec);
    const int pageHeightPx = std::max(64, qRound(widthPx * (canvasMm.height() / std::max(1.0, canvasMm.width()))));
    const PageRenderOptions opts = makeWebtoonRenderOptions(
        document, panel3DManager, screentones, balloons, textStyles, options.burnText);

    RollingSliceWriter writer(dir, options, widthPx, maxSliceH);
    const int pageCount = static_cast<int>(document.pages.size());
    for (int i = 0; i < pageCount; ++i) {
        QImage pageImg(widthPx, pageHeightPx, QImage::Format_ARGB32);
        if (pageImg.isNull()) {
            res.errorMessage = QStringLiteral("Out of memory rendering Webtoon page %1.").arg(i + 1);
            return res;
        }
        pageImg.fill(Qt::white);
        {
            QPainter p(&pageImg);
            p.setRenderHint(QPainter::Antialiasing, true);
            PageRenderer::renderPage(p, document.pages[i], QRectF(0.0, 0.0, widthPx, pageHeightPx), opts);
            p.end();
        }
        if (!writer.appendPage(pageImg, pageHeightPx, i < pageCount - 1 ? gapPx : 0)) {
            break;
        }
    }
    if (writer.ok()) writer.finish();
    return writer.result();
}

WebtoonExportResult WebtoonExporter::exportVerticalStripFromImages(
    const QList<QImage> &pageImages,
    const QString &outputDir,
    const WebtoonExportOptions &options)
{
    WebtoonExportResult res;
    if (pageImages.isEmpty()) {
        res.errorMessage = QStringLiteral("Cannot export Webtoon strip from zero page images.");
        return res;
    }
    /* Pre-validate ALL inputs before touching disk so bad input never leaves partial files. */
    for (int i = 0; i < pageImages.size(); ++i) {
        const QImage &im = pageImages[i];
        if (im.isNull() || im.width() <= 0 || im.height() <= 0) {
            res.errorMessage = QStringLiteral("Webtoon export aborted: page image %1 is null or empty.").arg(i + 1);
            return res;
        }
    }
    if (outputDir.trimmed().isEmpty()) {
        res.errorMessage = QStringLiteral("Webtoon export folder is empty.");
        return res;
    }
    QDir dir(outputDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        res.errorMessage = QStringLiteral("Failed to create Webtoon export folder: %1").arg(outputDir);
        return res;
    }

    const int widthPx = clampedWidth(options);
    const int maxSliceH = clampedMaxSliceH(options);
    const int gapPx = clampedGap(options);

    RollingSliceWriter writer(dir, options, widthPx, maxSliceH);
    for (int i = 0; i < pageImages.size(); ++i) {
        const QImage &im = pageImages[i];
        const int slotH = std::max(1, qRound(widthPx * (static_cast<double>(im.height()) / im.width())));
        if (!writer.appendPage(im, slotH, i < pageImages.size() - 1 ? gapPx : 0)) {
            break;
        }
    }
    if (writer.ok()) writer.finish();
    return writer.result();
}

WebtoonExportResult WebtoonExporter::exportVerticalStrip(
    StudioSession *session,
    Panel3DManager *panel3DManager,
    const QString &outputDir,
    const WebtoonExportOptions &options)
{
    if (!session) {
        WebtoonExportResult err;
        err.errorMessage = QStringLiteral("Null StudioSession.");
        return err;
    }
    return exportVerticalStrip(
        session->document(),
        outputDir,
        panel3DManager,
        session->screentoneLibrary(),
        session->balloonStyleLibrary(),
        session->textStyleLibrary(),
        options);
}

QList<int> WebtoonExporter::planCutPositionsForStrip(const QImage &strip, int maxSliceHeightPx)
{
    return planCutPositionsForPage(strip, maxSliceHeightPx, 0);
}

QList<int> WebtoonExporter::planCutPositionsForPage(const QImage &pageImg, int maxSliceHeightPx, int minSliceHeightPx)
{
    QList<int> cuts;
    if (pageImg.isNull() || pageImg.width() <= 0 || pageImg.height() <= 0) return cuts;
    const int maxH = std::clamp(maxSliceHeightPx, 64, 65536);
    const int minH = std::max(0, minSliceHeightPx);
    const QImage argb = (pageImg.format() == QImage::Format_ARGB32 || pageImg.format() == QImage::Format_RGB32)
        ? pageImg
        : pageImg.convertToFormat(QImage::Format_ARGB32);
    int cutStart = 0;
    const int totalH = argb.height();
    while (cutStart < totalH) {
        const int rem = totalH - cutStart;
        const int offset = findNextCutOffsetInSuffix(argb, cutStart, rem, maxH, minH);
        const int endY = qBound(cutStart + 1, cutStart + offset, totalH);
        cuts.append(endY);
        cutStart = endY;
    }
    return cuts;
}

QImage WebtoonExporter::renderReferenceStrip(
    const ProjectDocument &document,
    Panel3DManager *panel3DManager,
    ScreentoneLibrary *screentones,
    BalloonStyleLibrary *balloons,
    TextStyleLibrary *textStyles,
    int widthPx,
    int *pageHeightOutPx,
    int *pageGapOutPx,
    bool burnText)
{
    if (document.pages.isEmpty()) return QImage();
    WebtoonExportOptions defaults;
    const int w = std::clamp(widthPx, 320, 2048);
    const int gapPx = std::clamp(defaults.pageGapPx, 0, 256);
    const QSizeF canvasMm = PageGeometry::canvasSizeMm(document.pageSpec);
    const int pageHeightPx = std::max(64, qRound(w * (canvasMm.height() / std::max(1.0, canvasMm.width()))));
    if (pageHeightOutPx) *pageHeightOutPx = pageHeightPx;
    if (pageGapOutPx) *pageGapOutPx = gapPx;

    const int pageCount = static_cast<int>(document.pages.size());
    const qint64 totalH64 = static_cast<qint64>(pageCount) * pageHeightPx
        + static_cast<qint64>(pageCount - 1) * gapPx;
    if (totalH64 > 2000000) return QImage();
    const int totalH = static_cast<int>(totalH64);

    QImage strip(w, totalH, QImage::Format_ARGB32);
    strip.fill(Qt::white);
    const PageRenderOptions opts = makeWebtoonRenderOptions(
        document, panel3DManager, screentones, balloons, textStyles, burnText);
    QPainter p(&strip);
    p.setRenderHint(QPainter::Antialiasing, true);
    int y = 0;
    for (int i = 0; i < document.pages.size(); ++i) {
        p.save();
        p.translate(0.0, static_cast<qreal>(y));
        PageRenderer::renderPage(p, document.pages[i], QRectF(0.0, 0.0, w, pageHeightPx), opts);
        p.restore();
        y += pageHeightPx + gapPx;
    }
    p.end();
    return strip;
}
