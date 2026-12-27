#pragma once

#include "DocumentModel.h"

#include <QList>
#include <QImage>
#include <QString>
#include <QStringList>

class BalloonStyleLibrary;
class Panel3DManager;
class ScreentoneLibrary;
class StudioSession;
class TextStyleLibrary;

struct WebtoonExportOptions
{
    int stripWidthPx = 800;
    int maxSliceHeightPx = 1280;
    int pageGapPx = 32;
    bool useJpeg = false; /* PNG default per Master Plan §37; JPEG available explicitly. */
    int jpegQuality = 92;
    bool burnText = true;
};

struct WebtoonExportResult
{
    bool success = false;
    QStringList writtenFiles;
    int totalStitchedHeight = 0;
    int sliceCount = 0;
    QString errorMessage;
    QList<int> cutEndPositionsY;
};

/* Streams a multi-page chapter through a bounded rolling strip buffer into smart-cut slices
 * along minimum-variance whitespace rows so balloons and faces are never severed. */
class WebtoonExporter
{
public:
    static WebtoonExportResult exportVerticalStrip(
        const ProjectDocument &document,
        const QString &outputDir,
        Panel3DManager *panel3DManager = nullptr,
        ScreentoneLibrary *screentones = nullptr,
        BalloonStyleLibrary *balloons = nullptr,
        TextStyleLibrary *textStyles = nullptr,
        const WebtoonExportOptions &options = WebtoonExportOptions{});

    static WebtoonExportResult exportVerticalStrip(
        StudioSession *session,
        Panel3DManager *panel3DManager,
        const QString &outputDir,
        const WebtoonExportOptions &options = WebtoonExportOptions{});

    static WebtoonExportResult exportVerticalStripFromImages(
        const QList<QImage> &pageImages,
        const QString &outputDir,
        const WebtoonExportOptions &options = WebtoonExportOptions{});

    static QList<int> planCutPositionsForStrip(const QImage &strip, int maxSliceHeightPx);
    static QList<int> planCutPositionsForPage(const QImage &pageImg, int maxSliceHeightPx, int minSliceHeightPx = 0);

    static QImage renderReferenceStrip(
        const ProjectDocument &document,
        Panel3DManager *panel3DManager,
        ScreentoneLibrary *screentones,
        BalloonStyleLibrary *balloons,
        TextStyleLibrary *textStyles,
        int widthPx = 800,
        int *pageHeightOutPx = nullptr,
        int *pageGapOutPx = nullptr,
        bool burnText = true);
};
