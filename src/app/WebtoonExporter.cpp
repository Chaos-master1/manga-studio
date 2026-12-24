#include "WebtoonExporter.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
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
    const int w = img.width();
    const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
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

int findSmartCutY(const QImage &stitched, int startY, int maxSliceHeight)
{
    const int totalH = stitched.height();
    const int idealCut = std::min(totalH, startY + maxSliceHeight);
    if (idealCut >= totalH) {
        return totalH;
    }

    const int searchMin = std::max(startY + std::min(256, maxSliceHeight / 2), idealCut - 96);
    int bestY = idealCut;
    qint64 bestScore = std::numeric_limits<qint64>::max();

    /* Walk downwards so on exact 0-score white gap ties we pick the latest gap near idealCut
     * or keep the clean middle gap without needlessly shrinking slices. */
    for (int candY = searchMin; candY <= idealCut; ++candY) {
        const qint64 s = scoreScanlineInkAndVariance(stitched, candY);
        if (s < bestScore || (s == 0 && bestScore == 0 && candY <= idealCut)) {
            bestScore = s;
            bestY = candY;
        }
    }
    return std::max(startY + 1, bestY);
}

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

    QDir dir(outputDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        res.errorMessage = QStringLiteral("Failed to create Webtoon export folder: %1").arg(outputDir);
        return res;
    }

    const int widthPx = std::clamp(options.stripWidthPx, 320, 2048);
    const int maxSliceH = std::clamp(options.maxSliceHeightPx, 320, 4096);
    const int gapPx = std::clamp(options.pageGapPx, 0, 256);
    const int pageHeightPx = std::max(400, qRound(widthPx * 1.4325));
    const int pageCount = static_cast<int>(document.pages.size());
    const int totalH = pageCount * pageHeightPx + std::max(0, pageCount - 1) * gapPx;

    QImage stitched(widthPx, totalH, QImage::Format_ARGB32);
    stitched.fill(Qt::white);

    PageRenderOptions opts;
    opts.view = &document.view;
    opts.screentoneLibrary = screentones;
    opts.balloonStyleLibrary = balloons;
    opts.textStyleLibrary = textStyles;
    opts.panel3DManager = panel3DManager;
    opts.forExport = true;
    opts.burnText = options.burnText;
    opts.showGuidesAndMeta = false;

    QPainter painter(&stitched);
    painter.setRenderHint(QPainter::Antialiasing, true);
    int yCursor = 0;
    for (int i = 0; i < pageCount; ++i) {
        const QRectF targetRect(0.0, static_cast<qreal>(yCursor), static_cast<qreal>(widthPx), static_cast<qreal>(pageHeightPx));
        PageRenderer::renderPage(painter, document.pages[i], targetRect, opts);
        yCursor += pageHeightPx + gapPx;
    }
    painter.end();

    res.totalStitchedHeight = totalH;

    int cutStart = 0;
    int sliceIdx = 1;
    while (cutStart < totalH) {
        const int cutEnd = findSmartCutY(stitched, cutStart, maxSliceH);
        const int sliceH = cutEnd - cutStart;
        const QImage slice = stitched.copy(0, cutStart, widthPx, sliceH);
        const QString ext = options.useJpeg ? QStringLiteral("jpg") : QStringLiteral("png");
        const QString outPath = dir.filePath(QStringLiteral("episode_%1.%2")
                                                 .arg(sliceIdx, 3, 10, QChar('0'))
                                                 .arg(ext));
        QString saveErr;
        const bool ok = options.useJpeg
            ? Render3D::WicImageCodec::saveJpeg(slice, outPath, options.jpegQuality, &saveErr)
            : Render3D::WicImageCodec::savePng(slice, outPath, &saveErr);
        if (!ok) {
            res.errorMessage = saveErr.isEmpty()
                ? QStringLiteral("Failed saving Webtoon slice: %1").arg(outPath)
                : saveErr;
            return res;
        }
        res.writtenFiles.append(outPath);
        cutStart = cutEnd;
        ++sliceIdx;
    }

    res.sliceCount = static_cast<int>(res.writtenFiles.size());
    res.success = res.sliceCount > 0;
    return res;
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
