#pragma once

#include "../DocumentModel.h"

#include <QString>

class Panel3DManager;
class ScreentoneLibrary;
class BalloonStyleLibrary;
class TextStyleLibrary;

struct BookPublishOptions
{
    int dpi = 200;
    int maxLongEdgePx = 2000;
    bool includeCleanRoomCert = true;
    QString language = QStringLiteral("ja");
    QString author = QStringLiteral("Crow Studio Creator");
    Panel3DManager *panel3DManager = nullptr;
    const ScreentoneLibrary *screentoneLibrary = nullptr;
    const BalloonStyleLibrary *balloonStyleLibrary = nullptr;
    const TextStyleLibrary *textStyleLibrary = nullptr;
    QString blobsRootPath;
};

struct BookPublishResult
{
    bool success = false;
    int pageCount = 0;
    QString outputPath;
    QString errorMessage;
};

/* EPUB 3 Fixed-Layout (RTL/LTR manga) & Booth.pm / Gumroad digital ZIP packager. */
class BookPublisher
{
public:
    static BookPublishResult exportEpub3(
        const ProjectDocument &document,
        const QString &epubFilePath,
        const BookPublishOptions &opts = BookPublishOptions{});

    static BookPublishResult exportBoothZip(
        const ProjectDocument &document,
        const QString &zipFilePath,
        const BookPublishOptions &opts = BookPublishOptions{});

    static BookPublishResult exportCbz(
        const ProjectDocument &document,
        const QString &cbzFilePath,
        const BookPublishOptions &opts = BookPublishOptions{});
};
