#include "ExportPipeline.h"
#include "core/color/ColorManager.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "PsdExporter.h"
#include "StudioSession.h"
#include "../render3d/WicImageCodec.h"

#include <QCoreApplication>
#include <QThread>
#include <memory>
#include <cmath>
#include "core/log/StudioLog.h"
#include "core/units/PageGeometry.h"
#include "io/TiffWriter.h"
#include "io/PngMetadata.h"
#include "io/PdfPageBoxPatch.h"
#include "library/BalloonStyleLibrary.h"
#include "library/TextStyleLibrary.h"
#include "CrowCharProfile.h"

#include <QDir>
#include <QSet>
#include <QFontDatabase>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPdfWriter>
#include <QPdfOutputIntent>
#include <QColorSpace>
#include <QPageLayout>
#include <QMarginsF>
#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

ExportPipeline::ExportPipeline(StudioSession *session, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_hasSnapshot(false)
{
}

ExportPipeline::ExportPipeline(const DocumentSnapshot &snapshot, QObject *parent)
    : QObject(parent)
    , m_session(nullptr)
    , m_snapshot(snapshot)
    , m_hasSnapshot(true)
{
}

ExportPipeline::~ExportPipeline() = default;

const ProjectDocument &ExportPipeline::document() const
{
    if (m_hasSnapshot) {
        return m_snapshot.document;
    }
    if (m_session) {
        return m_session->document();
    }
    static const ProjectDocument emptyDocument;
    return emptyDocument;
}

bool ExportPipeline::canBurnText() const
{
    if (!m_textBurnEnabled) {
        return false;
    }
    return qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr;
}

void ExportPipeline::setPanel3DManager(Panel3DManager *manager)
{
    m_panel3DManager = manager;
}

void ExportPipeline::setScreentoneLibrary(const ScreentoneLibrary *library)
{
    m_screentoneLibrary = library;
}

void ExportPipeline::setBalloonStyleLibrary(const BalloonStyleLibrary *library)
{
    m_balloonStyleLibrary = library;
}

void ExportPipeline::setTextStyleLibrary(const TextStyleLibrary *library)
{
    m_textStyleLibrary = library;
}

void ExportPipeline::setProjectBlobsRoot(const QString &path)
{
    m_projectBlobsRoot = path;
}

void ExportPipeline::setCancelFlag(const std::atomic<bool> *flag)
{
    m_cancelFlag = flag;
}

QString ExportPipeline::outputFilePathFor(const ExportProfile &profile, int pageIndex)
{
    QString ext = QStringLiteral("png");
    if (profile.format == ExportFormat::Tiff) ext = QStringLiteral("tiff");
    else if (profile.format == ExportFormat::Pdf) ext = QStringLiteral("pdf");
    else if (profile.format == ExportFormat::Psd) ext = QStringLiteral("psd");
    else if (profile.format == ExportFormat::Jpeg) ext = QStringLiteral("jpg");
    const QString dir = profile.outputDirectory.isEmpty() ? QDir::currentPath() : profile.outputDirectory;
    if (profile.outputFileName.isEmpty()) {
        const QString defaultFile = QStringLiteral("page_%1.%2").arg(pageIndex + 1, 3, 10, QChar('0')).arg(ext);
        return QDir(dir).filePath(defaultFile);
    }
    const QFileInfo fi(profile.outputFileName);
    const QString base = fi.isAbsolute() ? profile.outputFileName : QDir(dir).filePath(profile.outputFileName);
    if (profile.exportAllPages && profile.format != ExportFormat::Pdf) {
        const QFileInfo bfi(base);
        const QString suffix = bfi.suffix().isEmpty() ? ext : bfi.suffix();
        return QDir(bfi.absolutePath()).filePath(
            QStringLiteral("%1_%2.%3").arg(bfi.completeBaseName()).arg(pageIndex + 1, 3, 10, QChar('0')).arg(suffix));
    }
    return base;
}

ExportPreflightResult ExportPipeline::runPreflight(const ExportProfile &profile) const
{
    ExportPreflightResult result;
    if (!m_session && !m_hasSnapshot) {
        result.passed = false;
        result.errors.append(QStringLiteral("No session attached."));
        return result;
    }

    const ProjectDocument &doc = document();
    result.totalPages = doc.pages.size();

    PageRenderOptions measureOpts;
    measureOpts.textStyleLibrary = m_textStyleLibrary
        ? m_textStyleLibrary : (m_session ? m_session->textStyleLibrary() : nullptr);
    measureOpts.balloonStyleLibrary = m_balloonStyleLibrary
        ? m_balloonStyleLibrary : (m_session ? m_session->balloonStyleLibrary() : nullptr);
    measureOpts.burnText = true;

    const QSizeF canvasMm = PageGeometry::canvasSizeMm(doc.pageSpec);
    const double aspectHOverW = canvasMm.width() > 0.0 ? canvasMm.height() / canvasMm.width() : 1.432;
    const QRectF refPageRect(0.0, 0.0, 720.0, 720.0 * aspectHOverW);
    const bool guiAvailable = qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr;
    QSet<QString> installedFamiliesLower;
    if (guiAvailable) {
        for (const QString &fam : QFontDatabase::families()) installedFamiliesLower.insert(fam.toLower());
    }
    QMap<QString, int> missingFontCounts;

    int webtoonColor3DCount = 0;
    int stylePackDivergedCount = 0;
    int staleBakedCount = 0;
    int lookUpdateAvailableCount = 0;
    const StyleFormPack &sp = doc.styleFormPack;
    for (const PageNode &page : doc.pages) {
        for (const PanelNode &panel : page.panels) {
            if (panel.beat.isEmpty()) result.panelsWithNoBeats++;
            if (panel.dialogue.isEmpty() && panel.balloons.isEmpty()) result.panelsWithEmptyDialogue++;
            if (panel.objects.isEmpty() && panel.strokes.isEmpty() && panel.balloons.isEmpty()) result.panelsWithNoObjects++;
            if (panel.scene3d.enabled && !panel.scene3d.bluePencilDraftMode && panel.scene3d.lt.styleMode == 2) {
                ++webtoonColor3DCount;
            }
            if (panel.scene3d.enabled && Panel3DManager::isBakeStale(panel.scene3d)) {
                ++staleBakedCount;
            }
            if (panel.scene3d.enabled) {
                for (const Panel3DCharacter &ch : panel.scene3d.characters) {
                    if (CrowCharProfile::hasNewerLookVersion(doc, ch)) ++lookUpdateAvailableCount;
                }
            }
            if (panel.scene3d.enabled && sp.locked) {
                const PanelLtSettings &lt = panel.scene3d.lt;
                const bool diverged = panel.scene3d.overrideStylePack
                    || lt.styleMode != sp.ltStyleMode
                    || qAbs(lt.lineThickness - sp.lineThickness) > 0.02
                    || qAbs(lt.screentoneDensity - sp.screentoneDensity) > 0.02
                    || qAbs(lt.screentonePitchPx - sp.screentonePitchPx) > 0.05
                    || qAbs(lt.screentoneAngleDeg - sp.screentoneAngleDeg) > 0.1
                    || lt.toneBands != sp.toneBands;
                if (diverged) ++stylePackDivergedCount;
            }
            for (const SpeechBalloonNode &balloon : panel.balloons) {
                if (balloon.text.isEmpty()) result.balloonsWithEmptyText++;
                if (!balloon.text.isEmpty() && !canBurnText()) result.textNotBurned = true;
                if (!balloon.text.trimmed().isEmpty() && PageRenderer::balloonTextOverflows(balloon, refPageRect, measureOpts)) {
                    ++result.balloonsOverflowing;
                }
                if (guiAvailable && !balloon.text.trimmed().isEmpty()) {
                    const QString fam = PageRenderer::balloonEffectiveFontFamily(balloon, measureOpts);
                    if (!fam.trimmed().isEmpty() && !installedFamiliesLower.contains(fam.toLower())) {
                        missingFontCounts[fam] = missingFontCounts.value(fam, 0) + 1;
                    }
                }
            }
        }
    }

    if (result.totalPages == 0) {
        result.errors.append(QStringLiteral("No pages to export."));
    }
    if (profile.dpi <= 0) {
        result.errors.append(QStringLiteral("Export DPI must be a positive integer (got %1).").arg(profile.dpi));
    }
    if (result.panelsWithNoBeats > 0) {
        result.warnings.append(QStringLiteral("%1 panel(s) have no beat description.").arg(result.panelsWithNoBeats));
    }
    if (result.panelsWithEmptyDialogue > 0) {
        result.warnings.append(QStringLiteral("%1 panel(s) have no dialogue.").arg(result.panelsWithEmptyDialogue));
    }
    if (result.panelsWithNoObjects > 0) {
        result.warnings.append(QStringLiteral("%1 panel(s) have no 2D objects, strokes, or balloons (3D-only panels may appear here).")
            .arg(result.panelsWithNoObjects));
    }
    if (result.balloonsWithEmptyText > 0) {
        result.warnings.append(QStringLiteral("%1 balloon(s) have empty text.").arg(result.balloonsWithEmptyText));
    }
    if (result.balloonsOverflowing > 0) {
        result.warnings.append(QStringLiteral("%1 balloon(s) have text overflow (text exceeds balloon interior).").arg(result.balloonsOverflowing));
    }
    for (auto it = missingFontCounts.cbegin(); it != missingFontCounts.cend(); ++it) {
        result.warnings.append(QStringLiteral("Font family '%1' is not installed on this machine (%2 balloon(s)); Qt fallback will be used when burning text.")
            .arg(it.key()).arg(it.value()));
    }
    if (profile.colorMode == ColorMode::Grayscale && webtoonColor3DCount > 0) {
        result.warnings.append(QStringLiteral("%1 Webtoon-color 3D panel(s) converted to grayscale for monochrome print profile.").arg(webtoonColor3DCount));
    }
    if (stylePackDivergedCount > 0) {
        result.warnings.append(QStringLiteral("%1 3D panel(s) diverge from locked StyleFormPack '%2' (explicit override or custom LT values).")
            .arg(stylePackDivergedCount).arg(sp.name));
    }
    if (staleBakedCount > 0) {
        result.warnings.append(QStringLiteral("%1 Baked 3D panel(s) have stale raster bakes (3D settings changed since last bake).").arg(staleBakedCount));
    }
    if (lookUpdateAvailableCount > 0) {
        result.warnings.append(QStringLiteral("%1 3D character instance(s) have Update Look Available (newer Look version than pinned characterVersionTag).").arg(lookUpdateAvailableCount));
    }
    if (result.textNotBurned) {
        result.warnings.append(QStringLiteral("Balloon text will not be burned into pixels in this runtime (GUI font engine unavailable); run export from the Crow Studio application to burn text."));
    }

    result.passed = result.errors.isEmpty();
    return result;
}

QImage ExportPipeline::renderPage(int pageIndex, int widthPx, int heightPx) const
{
    return renderPageContent(pageIndex, widthPx, heightPx);
}

QImage ExportPipeline::renderPageContent(int pageIndex, int widthPx, int heightPx, int dpi, bool forceGrayscaleLt) const
{
    const ProjectDocument &doc = document();
    const QSizeF canvasMm = PageGeometry::canvasSizeMm(doc.pageSpec);
    QImage image(widthPx, heightPx, QImage::Format_ARGB32);
    image.fill(Qt::white);

    const qreal effDpi = dpi > 0 ? static_cast<qreal>(dpi)
        : (canvasMm.width() > 0.0 ? (static_cast<qreal>(widthPx) * 25.4 / canvasMm.width()) : 96.0);
    image.setDotsPerMeterX(static_cast<int>(std::lround(effDpi * 1000.0 / 25.4)));
    image.setDotsPerMeterY(static_cast<int>(std::lround(effDpi * 1000.0 / 25.4)));

    if (pageIndex < 0 || pageIndex >= doc.pages.size()) {
        return image;
    }

    const PageNode &page = doc.pages[pageIndex];
    bool has3DPanels = false;
    for (const PanelNode &panel : page.panels) {
        if (panel.scene3d.enabled) {
            has3DPanels = true;
            break;
        }
    }

    /* Reuse one warm Panel3DManager across all pages in this pipeline instance, and honor a
     * caller-supplied worker manager even on worker threads. */
    Panel3DManager *activeMgr = m_panel3DManager;
    if (has3DPanels && !activeMgr) {
        if (!m_ownedRenderManager) {
            m_ownedRenderManager = std::make_unique<Panel3DManager>();
        }
        if (!m_projectBlobsRoot.isEmpty()) {
            m_ownedRenderManager->setProjectBlobsRoot(m_projectBlobsRoot);
        }
        activeMgr = m_ownedRenderManager.get();
    }

    PageRenderOptions opts;
    opts.view = &doc.view;
    opts.screentoneLibrary = m_screentoneLibrary
        ? m_screentoneLibrary
        : (m_session ? m_session->screentoneLibrary() : nullptr);
    opts.balloonStyleLibrary = m_balloonStyleLibrary
        ? m_balloonStyleLibrary
        : (m_session ? m_session->balloonStyleLibrary() : nullptr);
    opts.textStyleLibrary = m_textStyleLibrary
        ? m_textStyleLibrary
        : (m_session ? m_session->textStyleLibrary() : nullptr);
    opts.panel3DManager = activeMgr;
    opts.pageWidthMm = canvasMm.width();
    opts.pageHeightMm = canvasMm.height();
    opts.materialAssets = &doc.materialAssets;
    opts.forExport = true;
    opts.burnText = canBurnText();
    opts.showGuidesAndMeta = false;
    opts.forceGrayscaleLt = forceGrayscaleLt;
    opts.blobsRootPath = activeMgr ? activeMgr->projectBlobsRoot() : m_projectBlobsRoot;
    opts.pageNumber = pageIndex + 1;
    opts.showPageNumbers = doc.pageSpec.showPageNumbers;
    opts.runningHeader = doc.pageSpec.runningHeader;

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    PageRenderer::renderPage(painter, page, QRectF(0.0, 0.0, widthPx, heightPx), opts);
    painter.end();
    return image;
}

void ExportPipeline::drawCropMarksIfEnabled(QImage &image) const
{
    const ProjectDocument &doc = document();
    const PageSpec &spec = doc.pageSpec;
    if (!spec.showCropMarks || image.isNull()) {
        return;
    }
    /* Black hairline crop marks outside trim corners (only when user explicitly enables them). */
    const QSizeF canvasMm = PageGeometry::canvasSizeMm(spec);
    const QRectF trimMm = PageGeometry::trimRectMm(spec);
    const qreal pxPerMm = image.width() / qMax(1.0, canvasMm.width());
    const qreal lenPx = qMax(6.0, 2.0 * pxPerMm);
    const qreal gapPx = qMax(1.5, 0.4 * pxPerMm);

    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(Qt::black, qMax(1.0, pxPerMm * 0.12)));
    auto markCorner = [&](qreal x, qreal y, qreal sx, qreal sy) {
        p.drawLine(QPointF(x, y + sy * gapPx), QPointF(x, y + sy * (gapPx + lenPx)));
        p.drawLine(QPointF(x + sx * gapPx, y), QPointF(x + sx * (gapPx + lenPx), y));
    };
    const qreal xL = trimMm.left() * pxPerMm;
    const qreal xR = trimMm.right() * pxPerMm;
    const qreal yT = trimMm.top() * pxPerMm;
    const qreal yB = trimMm.bottom() * pxPerMm;
    markCorner(xL, yT, -1.0, -1.0);
    markCorner(xR, yT, 1.0, -1.0);
    markCorner(xL, yB, -1.0, 1.0);
    markCorner(xR, yB, 1.0, 1.0);
    Q_UNUSED(image);
    Q_UNUSED(canvasMm);
}

bool ExportPipeline::exportPage(int pageIndex, const ExportProfile &profile, QString *errorMessage)
{
    const ProjectDocument &doc = document();
    if (pageIndex < 0 || pageIndex >= doc.pages.size()) {
        if (errorMessage) *errorMessage = QStringLiteral("Invalid page index %1.").arg(pageIndex);
        return false;
    }

    const QSizeF canvasMm = PageGeometry::canvasSizeMm(doc.pageSpec);
    const QSizeF pxSz = PageGeometry::canvasSizePx(doc.pageSpec, qMax(1, profile.dpi));
    const int widthPx = static_cast<int>(pxSz.width());
    const int heightPx = static_cast<int>(pxSz.height());
    (void)canvasMm;

    auto resolvePath = [&]() -> QString {
        const QString p = outputFilePathFor(profile, pageIndex);
        QDir().mkpath(QFileInfo(p).absolutePath());
        return p;
    };

    if (profile.format == ExportFormat::Pdf) {
        const QString filePath = resolvePath();
        return exportPdfPages({pageIndex}, profile, filePath, errorMessage);
    }

    if (profile.format == ExportFormat::Psd) {
        const QString filePath = resolvePath();
        const PageNode &page = doc.pages[pageIndex];
        bool has3DPanels = false;
        for (const PanelNode &panel : page.panels) {
            if (panel.scene3d.enabled) { has3DPanels = true; break; }
        }
        Panel3DManager *activeMgr = m_panel3DManager;
        if (has3DPanels && !activeMgr) {
            if (!m_ownedRenderManager) m_ownedRenderManager = std::make_unique<Panel3DManager>();
            if (!m_projectBlobsRoot.isEmpty()) m_ownedRenderManager->setProjectBlobsRoot(m_projectBlobsRoot);
            activeMgr = m_ownedRenderManager.get();
        }
        PageRenderOptions opts;
        opts.view = &doc.view;
        opts.screentoneLibrary = m_screentoneLibrary ? m_screentoneLibrary : (m_session ? m_session->screentoneLibrary() : nullptr);
        opts.balloonStyleLibrary = m_balloonStyleLibrary ? m_balloonStyleLibrary : (m_session ? m_session->balloonStyleLibrary() : nullptr);
        opts.textStyleLibrary = m_textStyleLibrary ? m_textStyleLibrary : (m_session ? m_session->textStyleLibrary() : nullptr);
        opts.panel3DManager = activeMgr;
        opts.pageWidthMm = canvasMm.width();
        opts.pageHeightMm = canvasMm.height();
        opts.materialAssets = &doc.materialAssets;
        opts.forExport = true;
        opts.burnText = canBurnText();
        opts.showGuidesAndMeta = false;
        opts.forceGrayscaleLt = (profile.colorMode == ColorMode::Grayscale);
        opts.blobsRootPath = activeMgr ? activeMgr->projectBlobsRoot() : m_projectBlobsRoot;
        opts.pageNumber = pageIndex + 1;
        opts.showPageNumbers = doc.pageSpec.showPageNumbers;
        opts.runningHeader = doc.pageSpec.runningHeader;
        return PsdExporter::exportLayeredPage(page, widthPx, heightPx, static_cast<double>(profile.dpi), opts, filePath, errorMessage);
    }

    QImage image = renderPageContent(pageIndex, widthPx, heightPx, profile.dpi, profile.colorMode == ColorMode::Grayscale);
    if (image.isNull()) {
        if (errorMessage) *errorMessage = QStringLiteral("Failed to render page %1.").arg(pageIndex + 1);
        return false;
    }
    if (doc.pageSpec.showCropMarks) {
        drawCropMarksIfEnabled(image);
    }

    if (profile.format == ExportFormat::Png) {
        const QString filePath = resolvePath();
        QImage outImg = image;
        if (profile.colorMode == ColorMode::Grayscale) {
            outImg = convertToGrayscale(image).convertToFormat(QImage::Format_ARGB32);
        }
        outImg.setDotsPerMeterX(image.dotsPerMeterX());
        outImg.setDotsPerMeterY(image.dotsPerMeterY());
        return PngMetadata::writePngWithDpi(outImg, filePath, profile.dpi, errorMessage);
    }
    if (profile.format == ExportFormat::Jpeg) {
        const QString filePath = resolvePath();
        QImage outImg = image;
        if (profile.colorMode == ColorMode::Grayscale) {
            outImg = convertToGrayscale(image).convertToFormat(QImage::Format_RGB32);
        } else {
            outImg = image.convertToFormat(QImage::Format_RGB32);
        }
        return Render3D::WicImageCodec::saveJpeg(outImg, filePath, 92, errorMessage);
    }
    if (profile.format == ExportFormat::Tiff) {
        const QString filePath = resolvePath();
        const QByteArray iccBytes = !profile.colorProfile.trimmed().isEmpty()
            ? ColorManager::loadIccProfileBytes(profile.colorProfile)
            : QByteArray();
        return TiffWriter::write(image, filePath, profile.colorMode, profile.dpi, errorMessage, iccBytes, profile.colorProfile);
    }

    if (errorMessage) *errorMessage = QStringLiteral("Unsupported export format.");
    return false;
}

QImage ExportPipeline::convertToCmyk(const QImage &rgbImage)
{
    if (rgbImage.isNull()) return QImage();
    const QImage cmyk8 = ColorManager::rgbToCmyk8888(rgbImage, QString(), ColorManager::RenderingIntent::RelativeColorimetric, true);
    QImage packed(cmyk8.width(), cmyk8.height(), QImage::Format_ARGB32);
    for (int y = 0; y < cmyk8.height(); ++y) {
        const uchar *s = cmyk8.constScanLine(y);
        QRgb *d = reinterpret_cast<QRgb *>(packed.scanLine(y));
        for (int x = 0; x < cmyk8.width(); ++x) {
            d[x] = qRgba(s[x * 4 + 0], s[x * 4 + 1], s[x * 4 + 2], s[x * 4 + 3]);
        }
    }
    return packed;
}

QImage ExportPipeline::convertToGrayscale(const QImage &rgbImage)
{
    if (rgbImage.isNull()) return QImage();
    return rgbImage.convertToFormat(QImage::Format_Grayscale8);
}

bool ExportPipeline::saveTiff(const QImage &image, const QString &filePath, ColorMode colorMode, int dpi)
{
    return TiffWriter::write(image, filePath, colorMode, dpi > 0 ? dpi : 600, nullptr);
}

bool ExportPipeline::exportAllPages(const ExportProfile &profile, QString *errorMessage)
{
    const ProjectDocument &doc = document();
    if (profile.format == ExportFormat::Pdf) {
        const QString dir = profile.outputDirectory.isEmpty() ? QDir::currentPath() : profile.outputDirectory;
        const QString pdfTarget = !profile.outputFileName.isEmpty()
            ? (QFileInfo(profile.outputFileName).isAbsolute()
                ? profile.outputFileName
                : QDir(dir).filePath(profile.outputFileName))
            : QDir(dir).filePath(QStringLiteral("chapter.pdf"));
        QDir().mkpath(QFileInfo(pdfTarget).absolutePath());
        return exportPdfDocument(profile, pdfTarget, errorMessage);
    }

    QList<int> pagesToExport;
    if (profile.exportAllPages) {
        for (int i = 0; i < doc.pages.size(); ++i) pagesToExport.append(i);
    } else {
        pagesToExport = profile.selectedPageIndices;
    }

    for (int i = 0; i < pagesToExport.size(); ++i) {
        if (m_cancelFlag && m_cancelFlag->load()) {
            if (errorMessage) *errorMessage = QStringLiteral("Export cancelled.");
            Q_EMIT exportFinished(false, QString());
            return false;
        }
        Q_EMIT exportProgress(i + 1, pagesToExport.size(), QString("Page %1").arg(pagesToExport[i] + 1));
        if (!exportPage(pagesToExport[i], profile, errorMessage)) {
            Q_EMIT exportFinished(false, QString());
            return false;
        }
    }

    Q_EMIT exportFinished(true, profile.outputDirectory);
    return true;
}


namespace
{
QImage toCmyk8888ForPrint(const QImage &image, const QString &cmykProfilePath)
{
    return ColorManager::rgbToCmyk8888(image, cmykProfilePath, ColorManager::RenderingIntent::RelativeColorimetric, true);
}
}

bool ExportPipeline::exportPdfPages(const QList<int> &pageIndices, const ExportProfile &profile, const QString &filePath, QString *errorMessage)
{
    if (pageIndices.isEmpty() || filePath.trimmed().isEmpty()) {
        if (errorMessage) *errorMessage = QStringLiteral("No pages selected for PDF export.");
        return false;
    }
    const ProjectDocument &doc = document();
    const QSizeF canvasMm = PageGeometry::canvasSizeMm(doc.pageSpec);
    const QSizeF pxSz = PageGeometry::canvasSizePx(doc.pageSpec, qMax(1, profile.dpi));
    const int wPx = static_cast<int>(pxSz.width());
    const int hPx = static_cast<int>(pxSz.height());

    QDir().mkpath(QFileInfo(filePath).absolutePath());
    const QString workPath = filePath + QStringLiteral(".part");
    QFile::remove(workPath);

    QPdfWriter writer(workPath);
    writer.setPdfVersion(QPdfWriter::PdfVersion_1_4); // avoids /UserUnit scaling ambiguity on page boxes
    writer.setTitle(doc.title);
    writer.setCreator(QStringLiteral("Crow Studio"));
    const QPageSize pageSize(canvasMm, QPageSize::Millimeter, QString(), QPageSize::ExactMatch);
    const QPageLayout layout(pageSize, QPageLayout::Portrait,
                             QMarginsF(0.0, 0.0, 0.0, 0.0), QPageLayout::Millimeter,
                             QMarginsF(0.0, 0.0, 0.0, 0.0));
    writer.setPageLayout(layout);
    if (!writer.pageLayout().isEquivalentTo(layout)) {
        writer.setPageSize(pageSize);
        writer.setPageMargins(QMarginsF(0.0, 0.0, 0.0, 0.0), QPageLayout::Millimeter);
    }
    writer.setResolution(qMax(72, profile.dpi));
    writer.setColorModel(profile.colorMode == ColorMode::Cmyk
        ? QPdfWriter::ColorModel::CMYK
        : (profile.colorMode == ColorMode::Grayscale ? QPdfWriter::ColorModel::Grayscale : QPdfWriter::ColorModel::RGB));

    QByteArray pdfIntentIcc;
    QString pdfIntentDesc;
    int pdfIntentChannels = (profile.colorMode == ColorMode::Cmyk) ? 4 : (profile.colorMode == ColorMode::Rgb ? 3 : 1);
    {
        QString iccPath = profile.colorProfile;
        if (iccPath.trimmed().isEmpty() && profile.colorMode == ColorMode::Cmyk) {
            iccPath = ColorManager::defaultCmykProfilePath();
        }
        pdfIntentIcc = !iccPath.trimmed().isEmpty()
            ? ColorManager::loadIccProfileBytes(iccPath)
            : QByteArray();
        if (!pdfIntentIcc.isEmpty()) {
            pdfIntentDesc = ColorManager::describeIccProfile(pdfIntentIcc);
            if (pdfIntentDesc.isEmpty()) pdfIntentDesc = QFileInfo(iccPath).completeBaseName();
        }
    }

    QPainter painter;
    if (!painter.begin(&writer)) {
        if (errorMessage) *errorMessage = QStringLiteral("Failed to initialize QPdfWriter painter for %1.").arg(filePath);
        QFile::remove(workPath);
        return false;
    }

    for (int i = 0; i < pageIndices.size(); ++i) {
        if (m_cancelFlag && m_cancelFlag->load()) {
            painter.end();
            QFile::remove(workPath);
            if (errorMessage) *errorMessage = QStringLiteral("PDF export cancelled.");
            return false;
        }
        if (i > 0 && !writer.newPage()) {
            painter.end();
            QFile::remove(workPath);
            if (errorMessage) *errorMessage = QStringLiteral("QPdfWriter newPage failed at page %1.").arg(i + 1);
            return false;
        }
        const int pageIdx = pageIndices[i];
        if (pageIdx < 0 || pageIdx >= doc.pages.size()) {
            painter.end();
            QFile::remove(workPath);
            if (errorMessage) *errorMessage = QStringLiteral("Invalid page index in PDF export: %1").arg(pageIdx);
            return false;
        }

        QImage img = renderPageContent(pageIdx, wPx, hPx, profile.dpi, profile.colorMode == ColorMode::Grayscale);
        if (doc.pageSpec.showCropMarks) {
            drawCropMarksIfEnabled(img);
        }
        QImage outImg = img;
        if (profile.colorMode == ColorMode::Grayscale) {
            outImg = convertToGrayscale(img);
        } else if (profile.colorMode == ColorMode::Cmyk) {
            outImg = toCmyk8888ForPrint(img, profile.colorProfile);
        }
        painter.save();
        painter.setRenderHint(QPainter::LosslessImageRendering, true);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRect vp = painter.viewport();
        painter.setViewport(vp);
        painter.setWindow(QRect(0, 0, wPx, hPx));
        painter.drawImage(QRectF(0.0, 0.0, static_cast<qreal>(wPx), static_cast<qreal>(hPx)), outImg);
        painter.restore();

        Q_EMIT exportProgress(i + 1, pageIndices.size(), QStringLiteral("Page %1").arg(pageIdx + 1));
    }

    const bool ended = painter.end();
    if (!ended || !QFileInfo::exists(workPath) || QFileInfo(workPath).size() <= 128) {
        if (errorMessage) *errorMessage = QStringLiteral("PDF writer failed to finalize %1.").arg(filePath);
        QFile::remove(workPath);
        return false;
    }

    /* Compute PDF boxes in points (bottom-left origin) */
    const qreal ptPerMm = 72.0 / 25.4;
    const QRectF mediaRect(0.0, 0.0, canvasMm.width() * ptPerMm, canvasMm.height() * ptPerMm);
    const QRectF trimMmRect = PageGeometry::trimRectMm(doc.pageSpec);
    const QRectF trimPtRect(
        trimMmRect.left() * ptPerMm,
        (canvasMm.height() - trimMmRect.top() - trimMmRect.height()) * ptPerMm,
        trimMmRect.width() * ptPerMm,
        trimMmRect.height() * ptPerMm);

    QList<QRectF> mediaBoxes, trimBoxes, bleedBoxes;
    for (int i = 0; i < pageIndices.size(); ++i) {
        mediaBoxes.append(mediaRect);
        trimBoxes.append(trimPtRect);
        bleedBoxes.append(mediaRect);
    }
    if (!PdfPageBoxPatch::applyToFile(
            workPath, mediaBoxes, trimBoxes, bleedBoxes,
            doc.readingDirection == ReadingDirection::Rtl, errorMessage,
            pdfIntentIcc, pdfIntentDesc, pdfIntentChannels)) {
        QFile::remove(workPath);
        return false;
    }
#ifdef Q_OS_WIN
    const std::wstring wSrc = QDir::toNativeSeparators(workPath).toStdWString();
    const std::wstring wDst = QDir::toNativeSeparators(filePath).toStdWString();
    if (!MoveFileExW(wSrc.c_str(), wDst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        if (errorMessage) *errorMessage = QStringLiteral("Failed to atomically finalize PDF into place: %1").arg(filePath);
        QFile::remove(workPath);
        return false;
    }
#else
    if (QFileInfo::exists(filePath) && !QFile::remove(filePath)) {
        if (errorMessage) *errorMessage = QStringLiteral("Cannot replace existing PDF (file locked): %1").arg(filePath);
        QFile::remove(workPath);
        return false;
    }
    if (!QFile::rename(workPath, filePath)) {
        if (errorMessage) *errorMessage = QStringLiteral("Failed to finalize PDF into place: %1").arg(filePath);
        QFile::remove(workPath);
        return false;
    }
#endif
    return true;
}

bool ExportPipeline::exportPdfDocument(const ExportProfile &profile, const QString &pdfFilePath, QString *errorMessage)
{
    const ProjectDocument &doc = document();
    QList<int> indices;
    if (profile.exportAllPages) {
        for (int i = 0; i < doc.pages.size(); ++i) indices.append(i);
    } else {
        for (int idx : profile.selectedPageIndices) {
            if (idx >= 0 && idx < doc.pages.size()) indices.append(idx);
        }
    }
    QDir().mkpath(QFileInfo(pdfFilePath).absolutePath());
    const bool ok = exportPdfPages(indices, profile, pdfFilePath, errorMessage);
    Q_EMIT exportFinished(ok, ok ? pdfFilePath : QString());
    return ok;
}
