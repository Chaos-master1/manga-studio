#pragma once

#include "DocumentModel.h"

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
    bool useJpeg = true;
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
};

/* Stitches a multi-page manga/webtoon chapter into an 800px-wide seamless vertical
 * scroll canvas and smart-slices it along minimum-variance whitespace rows so
 * balloons and faces are never severed across WEBTOON/Tapas episode uploads. */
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
};
