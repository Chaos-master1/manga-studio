#include "BookPublisher.h"

#include "../CompliancePreflight.h"
#include "../ExportPipeline.h"
#include "../core/units/PageGeometry.h"
#include "../../render3d/WicImageCodec.h"
#include "ZipWriter.h"

#include <QBuffer>
#include <QDateTime>
#include <QFileInfo>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace
{

QString xmlEscape(const QString &s)
{
    QString out = s;
    out.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    out.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    out.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    out.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    out.replace(QLatin1Char('\''), QStringLiteral("&apos;"));
    return out;
}

QByteArray encodePngBytes(const QImage &img, QString *errorOut)
{
    QByteArray ba;
    if (!Render3D::WicImageCodec::encodePng(img, &ba, errorOut) || ba.isEmpty()) {
        if (errorOut && errorOut->isEmpty()) {
            *errorOut = QStringLiteral("PNG encoder produced empty output.");
        }
        return QByteArray();
    }
    return ba;
}

QSize computeTargetSize(const PageSpec &spec, int dpi, int maxLongEdgePx)
{
    const QSizeF px = PageGeometry::canvasSizePx(spec, qBound(72, dpi, 600));
    int w = qMax(64, static_cast<int>(std::lround(px.width())));
    int h = qMax(64, static_cast<int>(std::lround(px.height())));
    const int longEdge = qMax(w, h);
    if (maxLongEdgePx > 0 && longEdge > maxLongEdgePx) {
        const double scale = static_cast<double>(maxLongEdgePx) / static_cast<double>(longEdge);
        w = qMax(64, static_cast<int>(std::lround(w * scale)));
        h = qMax(64, static_cast<int>(std::lround(h * scale)));
    }
    return QSize(w, h);
}

} // namespace

BookPublishResult BookPublisher::exportEpub3(
    const ProjectDocument &document,
    const QString &epubFilePath,
    const BookPublishOptions &opts)
{
    BookPublishResult res;
    res.outputPath = epubFilePath;
    if (document.pages.isEmpty()) {
        res.errorMessage = QStringLiteral("Cannot export EPUB 3 with zero pages.");
        return res;
    }

    ExportPipeline pipe(DocumentSnapshot{document});
    pipe.setPanel3DManager(opts.panel3DManager);
    pipe.setScreentoneLibrary(opts.screentoneLibrary);
    pipe.setBalloonStyleLibrary(opts.balloonStyleLibrary);
    pipe.setTextStyleLibrary(opts.textStyleLibrary);
    pipe.setProjectBlobsRoot(opts.blobsRootPath);

    const QSize pagePx = computeTargetSize(document.pageSpec, opts.dpi, opts.maxLongEdgePx);
    const bool isRtl = (document.readingDirection == ReadingDirection::Rtl);
    const QString ppd = isRtl ? QStringLiteral("rtl") : QStringLiteral("ltr");
    const QString title = xmlEscape(document.title.isEmpty() ? QStringLiteral("Untitled Manga") : document.title);
    const QString author = xmlEscape(opts.author.isEmpty() ? QStringLiteral("Crow Studio Creator") : opts.author);
    const QString lang = xmlEscape(opts.language.isEmpty() ? QStringLiteral("ja") : opts.language);
    const QString bookUuid = QStringLiteral("urn:uuid:") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString modifiedIso = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss'Z'"));

    ZipWriter zip;
    /* EPUB 3 requirement: `mimetype` MUST be first entry and stored uncompressed (no extra field). */
    zip.addEntry(QStringLiteral("mimetype"), QByteArray("application/epub+zip"), true);

    const QString containerXml = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n"
        "  <rootfiles>\n"
        "    <rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>\n"
        "  </rootfiles>\n"
        "</container>\n");
    zip.addEntry(QStringLiteral("META-INF/container.xml"), containerXml.toUtf8(), false);

    QString manifestItems;
    QString spineItems;
    QString navItems;

    manifestItems += QStringLiteral("    <item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/>\n");

    const int nPages = static_cast<int>(document.pages.size());
    for (int i = 0; i < nPages; ++i) {
        const QString numStr = QStringLiteral("%1").arg(i + 1, 3, 10, QLatin1Char('0'));
        const QString imgHref = QStringLiteral("images/page_%1.png").arg(numStr);
        const QString xhtmlHref = QStringLiteral("page_%1.xhtml").arg(numStr);
        const QString pageTitle = xmlEscape(document.pages[i].title.isEmpty()
            ? QStringLiteral("Page %1").arg(i + 1) : document.pages[i].title);

        const QImage rendered = pipe.renderPage(i, pagePx.width(), pagePx.height());
        if (rendered.isNull()) {
            res.errorMessage = QStringLiteral("Failed to render page %1 for EPUB 3.").arg(i + 1);
            return res;
        }
        QString encErr;
        const QByteArray pngBytes = encodePngBytes(rendered, &encErr);
        if (pngBytes.isEmpty()) {
            res.errorMessage = QStringLiteral("Failed to encode page %1 PNG for EPUB 3: %2").arg(QString::number(i + 1), encErr);
            return res;
        }
        zip.addEntry(QStringLiteral("OEBPS/") + imgHref, pngBytes, false);

        const QString pageXhtml = QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<!DOCTYPE html>\n"
            "<html xmlns=\"http://www.w3.org/1999/xhtml\" xml:lang=\"%1\">\n"
            "<head>\n"
            "  <meta charset=\"UTF-8\"/>\n"
            "  <title>%2</title>\n"
            "  <meta name=\"viewport\" content=\"width=%3, height=%4\"/>\n"
            "  <style>html,body{margin:0;padding:0;width:%3px;height:%4px;overflow:hidden;background:#ffffff;}img{display:block;width:100%;height:100%;object-fit:contain;}</style>\n"
            "</head>\n"
            "<body>\n"
            "  <img src=\"%5\" alt=\"%2\"/>\n"
            "</body>\n"
            "</html>\n")
            .arg(lang, pageTitle, QString::number(pagePx.width()), QString::number(pagePx.height()), imgHref);
        zip.addEntry(QStringLiteral("OEBPS/") + xhtmlHref, pageXhtml.toUtf8(), false);

        const QString coverProp = (i == 0) ? QStringLiteral(" properties=\"cover-image\"") : QString();
        manifestItems += QStringLiteral("    <item id=\"img_%1\" href=\"%2\" media-type=\"image/png\"%3/>\n")
            .arg(numStr, imgHref, coverProp);
        manifestItems += QStringLiteral("    <item id=\"page_%1\" href=\"%2\" media-type=\"application/xhtml+xml\"/>\n")
            .arg(numStr, xhtmlHref);

        const bool rightSide = isRtl ? ((i % 2) == 0) : ((i % 2) == 1);
        const QString spreadProp = rightSide ? QStringLiteral("page-spread-right") : QStringLiteral("page-spread-left");
        spineItems += QStringLiteral("    <itemref idref=\"page_%1\" properties=\"%2\"/>\n")
            .arg(numStr, spreadProp);
        navItems += QStringLiteral("        <li><a href=\"%1\">%2</a></li>\n").arg(xhtmlHref, pageTitle);
    }

    const QString navXhtml = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE html>\n"
        "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\" xml:lang=\"%1\">\n"
        "<head><meta charset=\"UTF-8\"/><title>%2</title></head>\n"
        "<body>\n"
        "  <nav epub:type=\"toc\" id=\"toc\">\n"
        "    <h1>%2</h1>\n"
        "    <ol>\n%3    </ol>\n"
        "  </nav>\n"
        "</body>\n"
        "</html>\n").arg(lang, title, navItems);
    zip.addEntry(QStringLiteral("OEBPS/nav.xhtml"), navXhtml.toUtf8(), false);

    const QString contentOpf = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" unique-identifier=\"bookid\" prefix=\"rendition: http://www.idpf.org/vocab/rendition/#\">\n"
        "  <metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n"
        "    <dc:identifier id=\"bookid\">%1</dc:identifier>\n"
        "    <dc:title>%2</dc:title>\n"
        "    <dc:creator>%3</dc:creator>\n"
        "    <dc:language>%4</dc:language>\n"
        "    <meta property=\"dcterms:modified\">%5</meta>\n"
        "    <meta property=\"rendition:layout\">pre-paginated</meta>\n"
        "    <meta property=\"rendition:orientation\">auto</meta>\n"
        "    <meta property=\"rendition:spread\">landscape</meta>\n"
        "  </metadata>\n"
        "  <manifest>\n%6  </manifest>\n"
        "  <spine page-progression-direction=\"%7\">\n%8  </spine>\n"
        "</package>\n")
        .arg(bookUuid, title, author, lang, modifiedIso, manifestItems, ppd, spineItems);
    zip.addEntry(QStringLiteral("OEBPS/content.opf"), contentOpf.toUtf8(), false);

    QString writeErr;
    if (!zip.writeToFile(epubFilePath, &writeErr)) {
        res.errorMessage = writeErr;
        return res;
    }

    res.success = true;
    res.pageCount = nPages;
    return res;
}

BookPublishResult BookPublisher::exportBoothZip(
    const ProjectDocument &document,
    const QString &zipFilePath,
    const BookPublishOptions &opts)
{
    BookPublishResult res;
    res.outputPath = zipFilePath;
    if (document.pages.isEmpty()) {
        res.errorMessage = QStringLiteral("Cannot export Booth.pm ZIP with zero pages.");
        return res;
    }

    ExportPipeline pipe(DocumentSnapshot{document});
    pipe.setPanel3DManager(opts.panel3DManager);
    pipe.setScreentoneLibrary(opts.screentoneLibrary);
    pipe.setBalloonStyleLibrary(opts.balloonStyleLibrary);
    pipe.setTextStyleLibrary(opts.textStyleLibrary);
    pipe.setProjectBlobsRoot(opts.blobsRootPath);

    const QSize pagePx = computeTargetSize(document.pageSpec, opts.dpi, opts.maxLongEdgePx);
    ZipWriter zip;
    const int nPages = static_cast<int>(document.pages.size());

    for (int i = 0; i < nPages; ++i) {
        const QImage rendered = pipe.renderPage(i, pagePx.width(), pagePx.height());
        if (rendered.isNull()) {
            res.errorMessage = QStringLiteral("Failed to render page %1 for Booth.pm ZIP.").arg(i + 1);
            return res;
        }
        QString encErr;
        const QByteArray pngBytes = encodePngBytes(rendered, &encErr);
        if (pngBytes.isEmpty()) {
            res.errorMessage = QStringLiteral("Failed to encode page %1 PNG for Booth.pm ZIP: %2").arg(QString::number(i + 1), encErr);
            return res;
        }
        if (i == 0) {
            zip.addEntry(QStringLiteral("cover.png"), pngBytes, false);
        }
        const QString numStr = QStringLiteral("%1").arg(i + 1, 3, 10, QLatin1Char('0'));
        zip.addEntry(QStringLiteral("pages/%1.png").arg(numStr), pngBytes, false);
    }

    const QString readme = QStringLiteral(
        "Title: %1\n"
        "Author: %2\n"
        "Pages: %3\n"
        "Reading Direction: %4\n"
        "Image Size: %5x%6 px (%7 DPI)\n"
        "Generated by: Crow Studio Native\n")
        .arg(document.title.isEmpty() ? QStringLiteral("Untitled Manga") : document.title,
             opts.author,
             QString::number(nPages),
             readingDirectionName(document.readingDirection),
             QString::number(pagePx.width()),
             QString::number(pagePx.height()),
             QString::number(opts.dpi));
    zip.addEntry(QStringLiteral("README.txt"), readme.toUtf8(), false);

    if (opts.includeCleanRoomCert) {
        const CleanRoomCertificate cert = CompliancePreflight::auditDocument(document, TargetPlatform::GenericPrint);
        zip.addEntry(QStringLiteral("CLEAN_ROOM_PROVENANCE.json"), cert.toJson().toUtf8(), false);
        zip.addEntry(QStringLiteral("CLEAN_ROOM_PROVENANCE.md"), cert.toMarkdown().toUtf8(), false);
    }

    QString writeErr;
    if (!zip.writeToFile(zipFilePath, &writeErr)) {
        res.errorMessage = writeErr;
        return res;
    }

    res.success = true;
    res.pageCount = nPages;
    return res;
}

BookPublishResult BookPublisher::exportCbz(
    const ProjectDocument &document,
    const QString &cbzFilePath,
    const BookPublishOptions &opts)
{
    BookPublishResult res;
    res.outputPath = cbzFilePath;
    if (document.pages.isEmpty()) {
        res.errorMessage = QStringLiteral("Cannot export CBZ with zero pages.");
        return res;
    }

    ExportPipeline pipe(DocumentSnapshot{document});
    pipe.setPanel3DManager(opts.panel3DManager);
    pipe.setScreentoneLibrary(opts.screentoneLibrary);
    pipe.setBalloonStyleLibrary(opts.balloonStyleLibrary);
    pipe.setTextStyleLibrary(opts.textStyleLibrary);
    pipe.setProjectBlobsRoot(opts.blobsRootPath);

    const QSize pagePx = computeTargetSize(document.pageSpec, opts.dpi, opts.maxLongEdgePx);
    ZipWriter zip;
    const int nPages = static_cast<int>(document.pages.size());
    QString pagesXml;

    for (int i = 0; i < nPages; ++i) {
        const QImage rendered = pipe.renderPage(i, pagePx.width(), pagePx.height());
        if (rendered.isNull()) {
            res.errorMessage = QStringLiteral("Failed to render page %1 for CBZ.").arg(i + 1);
            return res;
        }
        QString encErr;
        const QByteArray pngBytes = encodePngBytes(rendered, &encErr);
        if (pngBytes.isEmpty()) {
            res.errorMessage = QStringLiteral("Failed to encode page %1 PNG for CBZ: %2").arg(QString::number(i + 1), encErr);
            return res;
        }
        const QString numStr = QStringLiteral("%1").arg(i + 1, 3, 10, QLatin1Char('0'));
        zip.addEntry(QStringLiteral("%1.png").arg(numStr), pngBytes, false);

        const QString pageType = (i == 0) ? QStringLiteral("FrontCover") : QStringLiteral("Story");
        pagesXml += QStringLiteral("    <Page Image=\"%1\" Type=\"%2\" ImageWidth=\"%3\" ImageHeight=\"%4\" />\n")
            .arg(i).arg(pageType).arg(rendered.width()).arg(rendered.height());
    }

    QString mangaTag = QStringLiteral("YesAndRightToLeft");
    if (document.readingDirection == ReadingDirection::Ltr) {
        mangaTag = QStringLiteral("No");
    } else if (document.readingDirection == ReadingDirection::VerticalScroll) {
        mangaTag = QStringLiteral("Yes");
    }

    QString notes;
    if (opts.includeCleanRoomCert) {
        const CleanRoomCertificate cert = CompliancePreflight::auditDocument(document, TargetPlatform::GenericPrint);
        notes = QStringLiteral("Generated by Crow Studio Native. Clean-Room SHA-256: %1").arg(cert.certificateSha256);
        zip.addEntry(QStringLiteral("CLEAN_ROOM_PROVENANCE.json"), cert.toJson().toUtf8(), false);
    } else {
        notes = QStringLiteral("Generated by Crow Studio Native.");
    }

    const QString title = xmlEscape(document.title.isEmpty() ? QStringLiteral("Untitled Manga") : document.title);
    const QString writer = xmlEscape(opts.author);
    const QString lang = xmlEscape(opts.language.isEmpty() ? QStringLiteral("ja") : opts.language);
    const QString comicInfoXml = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<ComicInfo xmlns:xsd=\"http://www.w3.org/2001/XMLSchema\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">\n"
        "  <Title>%1</Title>\n"
        "  <Series>%1</Series>\n"
        "  <Writer>%2</Writer>\n"
        "  <PageCount>%3</PageCount>\n"
        "  <LanguageISO>%4</LanguageISO>\n"
        "  <Manga>%5</Manga>\n"
        "  <Notes>%6</Notes>\n"
        "  <Pages>\n%7  </Pages>\n"
        "</ComicInfo>\n")
        .arg(title, writer, QString::number(nPages), lang, mangaTag, xmlEscape(notes), pagesXml);
    zip.addEntry(QStringLiteral("ComicInfo.xml"), comicInfoXml.toUtf8(), false);

    QString writeErr;
    if (!zip.writeToFile(cbzFilePath, &writeErr)) {
        res.errorMessage = writeErr;
        return res;
    }

    res.success = true;
    res.pageCount = nPages;
    return res;
}
