#include "ExportPipeline.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "PsdExporter.h"
#include "StudioSession.h"
#include "../render3d/WicImageCodec.h"

#include <QCoreApplication>
#include <QThread>
#include <memory>
#include "core/log/StudioLog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPrinter>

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

ExportPreflightResult ExportPipeline::runPreflight() const
{
    ExportPreflightResult result;
    if (!m_session && !m_hasSnapshot) {
        result.passed = false;
        result.errors.append(QStringLiteral("No session attached."));
        return result;
    }

    const ProjectDocument &doc = document();
    result.totalPages = doc.pages.size();

    for (const PageNode &page : doc.pages) {
        for (const PanelNode &panel : page.panels) {
            if (panel.beat.isEmpty()) result.panelsWithNoBeats++;
            if (panel.dialogue.isEmpty() && panel.balloons.isEmpty()) result.panelsWithEmptyDialogue++;
            if (panel.objects.isEmpty() && panel.strokes.isEmpty() && panel.balloons.isEmpty()) result.panelsWithNoObjects++;
            for (const SpeechBalloonNode &balloon : panel.balloons) {
                if (balloon.text.isEmpty()) result.balloonsWithEmptyText++;
                if (!balloon.text.isEmpty() && !canBurnText()) result.textNotBurned = true;
            }
        }
    }

    if (result.totalPages == 0) {
        result.passed = false;
        result.errors.append(QStringLiteral("No pages to export."));
    }
    if (result.panelsWithNoBeats > 0) {
        result.warnings.append(QStringLiteral("%1 panel(s) have no beat description.").arg(result.panelsWithNoBeats));
    }
    if (result.balloonsWithEmptyText > 0) {
        result.warnings.append(QStringLiteral("%1 balloon(s) have empty text.").arg(result.balloonsWithEmptyText));
    }
    if (result.textNotBurned) {
        result.warnings.append(QStringLiteral("Text is not burned into images. Ensure fonts are installed on the target system."));
    }

    return result;
}

QImage ExportPipeline::renderPage(int pageIndex, int widthPx, int heightPx) const
{
    return renderPageContent(pageIndex, widthPx, heightPx);
}

QImage ExportPipeline::renderPageContent(int pageIndex, int widthPx, int heightPx) const
{
    QImage image(widthPx, heightPx, QImage::Format_ARGB32);
    image.fill(Qt::white);

    const ProjectDocument &doc = document();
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

    /* Direct3D 11 immediate device context is single-threaded: when running headless
     * (without m_panel3DManager) or on a background ExportWorker thread, instantiate
     * a thread-local Panel3DManager so hardware/WARP 3D LT panels export cleanly. */
    std::unique_ptr<Panel3DManager> workerLocalMgr;
    Panel3DManager *activeMgr = m_panel3DManager;
    const bool onMainThread = QCoreApplication::instance()
        && (QThread::currentThread() == QCoreApplication::instance()->thread());
    if (has3DPanels && (!activeMgr || !onMainThread)) {
        workerLocalMgr = std::make_unique<Panel3DManager>();
        if (activeMgr && !activeMgr->projectBlobsRoot().isEmpty()) {
            workerLocalMgr->setProjectBlobsRoot(activeMgr->projectBlobsRoot());
        }
        activeMgr = workerLocalMgr.get();
    }

    PageRenderOptions opts;
    opts.view = &doc.view;
    opts.screentoneLibrary = m_screentoneLibrary
        ? m_screentoneLibrary
        : (m_session ? m_session->screentoneLibrary() : nullptr);
    opts.balloonStyleLibrary = m_session ? m_session->balloonStyleLibrary() : nullptr;
    opts.textStyleLibrary = m_session ? m_session->textStyleLibrary() : nullptr;
    opts.panel3DManager = activeMgr;
    opts.forExport = true;
    opts.burnText = canBurnText();
    opts.showGuidesAndMeta = false;

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    PageRenderer::renderPage(painter, page, QRectF(0.0, 0.0, widthPx, heightPx), opts);
    painter.end();
    return image;
}

void ExportPipeline::drawBleedSafeTrim(QImage &image, int pageIndex) const
{
    Q_UNUSED(pageIndex);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const int w = image.width();
    const int h = image.height();
    const qreal dpiScale = image.dotsPerMeterX() / 39.37;

    const int bleedPx = static_cast<int>(5.0 / 25.4 * dpiScale);
    const int safePx = static_cast<int>(5.0 / 25.4 * dpiScale);
    const int trimPx = static_cast<int>(3.0 / 25.4 * dpiScale);

    painter.setPen(QPen(QColor(255, 0, 0, 128), 1, Qt::DashLine));
    painter.drawRect(trimPx, trimPx, w - 2 * trimPx, h - 2 * trimPx);

    painter.setPen(QPen(QColor(0, 128, 255, 128), 1, Qt::DashLine));
    painter.drawRect(safePx, safePx, w - 2 * safePx, h - 2 * safePx);

    painter.setPen(QPen(QColor(0, 200, 0, 64), 1, Qt::DotLine));
    painter.drawRect(bleedPx, bleedPx, w - 2 * bleedPx, h - 2 * bleedPx);

    painter.end();
}

bool ExportPipeline::exportPage(int pageIndex, const ExportProfile &profile, QString *errorMessage)
{
    const ProjectDocument &doc = document();
    if (pageIndex < 0 || pageIndex >= doc.pages.size()) {
        if (errorMessage) *errorMessage = QStringLiteral("Invalid page index %1.").arg(pageIndex);
        return false;
    }

    const int widthPx = static_cast<int>(mangaWidthMm() * profile.dpi / 25.4);
    const int heightPx = static_cast<int>(mangaHeightMm() * profile.dpi / 25.4);

    QDir outputDir(profile.outputDirectory);
    if (!outputDir.exists()) {
        outputDir.mkpath(QStringLiteral("."));
    }

    const QString pageName = QString("page_%1").arg(pageIndex + 1, 3, 10, QChar('0'));
    QString filePath;

    if (profile.format == ExportFormat::Psd) {
        filePath = outputDir.filePath(pageName + QStringLiteral(".psd"));
        const PageNode &page = doc.pages[pageIndex];
        bool has3DPanels = false;
        for (const PanelNode &panel : page.panels) {
            if (panel.scene3d.enabled) {
                has3DPanels = true;
                break;
            }
        }
        std::unique_ptr<Panel3DManager> workerLocalMgr;
        Panel3DManager *activeMgr = m_panel3DManager;
        const bool onMainThread = QCoreApplication::instance()
            && (QThread::currentThread() == QCoreApplication::instance()->thread());
        if (has3DPanels && (!activeMgr || !onMainThread)) {
            workerLocalMgr = std::make_unique<Panel3DManager>();
            if (activeMgr && !activeMgr->projectBlobsRoot().isEmpty()) {
                workerLocalMgr->setProjectBlobsRoot(activeMgr->projectBlobsRoot());
            }
            activeMgr = workerLocalMgr.get();
        }
        PageRenderOptions opts;
        opts.view = &doc.view;
        opts.screentoneLibrary = m_screentoneLibrary
            ? m_screentoneLibrary
            : (m_session ? m_session->screentoneLibrary() : nullptr);
        opts.balloonStyleLibrary = m_session ? m_session->balloonStyleLibrary() : nullptr;
        opts.textStyleLibrary = m_session ? m_session->textStyleLibrary() : nullptr;
        opts.panel3DManager = activeMgr;
        opts.forExport = true;
        opts.burnText = canBurnText();
        opts.showGuidesAndMeta = false;
        return PsdExporter::exportLayeredPage(page, widthPx, heightPx, static_cast<double>(profile.dpi), opts, filePath, errorMessage);
    }

    QImage image = renderPageContent(pageIndex, widthPx, heightPx);
    if (image.isNull()) {
        if (errorMessage) *errorMessage = QStringLiteral("Failed to render page %1.").arg(pageIndex + 1);
        return false;
    }

    if (profile.trimMarginMm > 0 || profile.bleedMarginMm > 0 || profile.safeMarginMm > 0) {
        drawBleedSafeTrim(image, pageIndex);
    }

    if (profile.format == ExportFormat::Png) {
        filePath = outputDir.filePath(pageName + QStringLiteral(".png"));
        if (!image.save(filePath, "PNG") && !Render3D::WicImageCodec::savePng(image, filePath, errorMessage)) {
            if (errorMessage && errorMessage->isEmpty()) {
                *errorMessage = QStringLiteral("Failed to save PNG to %1.").arg(filePath);
            }
            return false;
        }
    } else if (profile.format == ExportFormat::Pdf) {
        filePath = outputDir.filePath(pageName + QStringLiteral(".pdf"));
        QImage exportImage = image;
        if (profile.colorMode == ColorMode::Grayscale) {
            exportImage = convertToGrayscale(image);
        }
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(filePath);
        printer.setPageSize(QPageSize(QSizeF(mangaWidthMm(), mangaHeightMm()), QPageSize::Millimeter));
        QPainter pdfPainter(&printer);
        pdfPainter.drawImage(QRectF(0, 0, printer.width(), printer.height()), exportImage);
        pdfPainter.end();
    } else if (profile.format == ExportFormat::Tiff) {
        filePath = outputDir.filePath(pageName + QStringLiteral(".tiff"));
        QImage exportImage = image;
        if (profile.colorMode == ColorMode::Grayscale) {
            exportImage = convertToGrayscale(image);
        } else if (profile.colorMode == ColorMode::Cmyk) {
            exportImage = convertToCmyk(image);
        }
        if (!saveTiff(exportImage, filePath, profile.colorMode)) {
            if (errorMessage) *errorMessage = QStringLiteral("Failed to save TIFF to %1.").arg(filePath);
            return false;
        }
    }

    return true;
}

QImage ExportPipeline::convertToCmyk(const QImage &rgbImage)
{
    if (rgbImage.isNull()) return QImage();

    QImage cmykImage(rgbImage.width(), rgbImage.height(), QImage::Format_ARGB32);
    for (int y = 0; y < rgbImage.height(); ++y) {
        const QRgb *rgbLine = reinterpret_cast<const QRgb *>(rgbImage.scanLine(y));
        QRgb *cmykLine = reinterpret_cast<QRgb *>(cmykImage.scanLine(y));
        for (int x = 0; x < rgbImage.width(); ++x) {
            const QRgb rgb = rgbLine[x];
            const qreal r = qRed(rgb) / 255.0;
            const qreal g = qGreen(rgb) / 255.0;
            const qreal b = qBlue(rgb) / 255.0;

            qreal c = 1.0 - r;
            qreal m = 1.0 - g;
            qreal y_ = 1.0 - b;
            qreal k = qMin(c, qMin(m, y_));

            if (k < 1.0) {
                c = (c - k) / (1.0 - k);
                m = (m - k) / (1.0 - k);
                y_ = (y_ - k) / (1.0 - k);
            } else {
                c = m = y_ = 0.0;
            }

            const int cByte = qRound(c * 255);
            const int mByte = qRound(m * 255);
            const int yByte = qRound(y_ * 255);
            const int kByte = qRound(k * 255);
            cmykLine[x] = qRgba(cByte, mByte, yByte, kByte);
        }
    }
    return cmykImage;
}

QImage ExportPipeline::convertToGrayscale(const QImage &rgbImage)
{
    if (rgbImage.isNull()) return QImage();
    return rgbImage.convertToFormat(QImage::Format_Grayscale8);
}

bool ExportPipeline::saveTiff(const QImage &image, const QString &filePath, ColorMode colorMode)
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }

    /* Minimal TIFF writer: single IFD, no compression (uncompressed), stripped */
    const int width = image.width();
    const int height = image.height();
    const int samplesPerPixel = (colorMode == ColorMode::Cmyk) ? 4 : 1;
    const int bitsPerSample = 8;
    const int bytesPerRow = width * samplesPerPixel;
    const int stripSize = bytesPerRow * height;
    const int photometric = (colorMode == ColorMode::Cmyk) ? 5 /* CMYK */ : 1 /* MinIsBlack */;

    /* TIFF header */
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream << quint8(0x49) << quint8(0x49); /* little-endian magic */
    stream << quint16(42); /* TIFF magic */
    stream << quint32(8); /* IFD offset */

    /* IFD entries */
    struct TiffEntry {
        quint16 tag;
        quint16 type;
        quint32 count;
        quint32 value;
    };

    const int numEntries = 10;
    const int ifdSize = 2 + numEntries * 12 + 4;
    const int dataOffset = 8 + ifdSize;

    stream << quint16(numEntries);

    auto writeEntry = [&](quint16 tag, quint16 type, quint32 count, quint32 value) {
        stream << tag << type << count << value;
    };

    writeEntry(256, 3, 1, width);                /* ImageWidth */
    writeEntry(257, 3, 1, height);             /* ImageLength */
    writeEntry(258, 3, 1, bitsPerSample);      /* BitsPerSample */
    writeEntry(259, 3, 1, 1);                   /* Compression = None */
    writeEntry(262, 3, 1, photometric);         /* PhotometricInterpretation */
    writeEntry(273, 4, 1, dataOffset);          /* StripOffsets */
    writeEntry(277, 3, 1, samplesPerPixel);     /* SamplesPerPixel */
    writeEntry(278, 4, 1, height);               /* RowsPerStrip */
    writeEntry(279, 4, 1, stripSize);            /* StripByteCounts */
    writeEntry(282, 5, 1, 8 + ifdSize - 8);     /* XResolution (placeholder) */

    stream << quint32(0); /* next IFD offset = 0 */

    /* Write resolution data (RATIONAL: 2x32-bit) */
    stream << quint32(72) << quint32(1); /* 72 dpi */
    stream << quint32(72) << quint32(1); /* 72 dpi */

    /* Write pixel data */
    for (int y = 0; y < height; ++y) {
        const uchar *line = image.scanLine(y);
        for (int x = 0; x < width; ++x) {
            if (colorMode == ColorMode::Cmyk) {
                const QRgb cmyk = reinterpret_cast<const QRgb *>(line)[x];
                file.putChar(qRed(cmyk));
                file.putChar(qGreen(cmyk));
                file.putChar(qBlue(cmyk));
                file.putChar(qAlpha(cmyk));
            } else {
                file.putChar(line[x]);
            }
        }
    }

    file.close();
    return true;
}

bool ExportPipeline::exportAllPages(const ExportProfile &profile, QString *errorMessage)
{
    const ProjectDocument &doc = document();
    QList<int> pagesToExport;

    if (profile.exportAllPages) {
        for (int i = 0; i < doc.pages.size(); ++i) {
            pagesToExport.append(i);
        }
    } else {
        pagesToExport = profile.selectedPageIndices;
    }

    for (int i = 0; i < pagesToExport.size(); ++i) {
        Q_EMIT exportProgress(i + 1, pagesToExport.size(),
            QString("Page %1").arg(pagesToExport[i] + 1));

        if (!exportPage(pagesToExport[i], profile, errorMessage)) {
            Q_EMIT exportFinished(false, QString());
            return false;
        }
    }

    Q_EMIT exportFinished(true, profile.outputDirectory);
    return true;
}
