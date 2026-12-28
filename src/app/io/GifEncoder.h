#pragma once

#include <QImage>
#include <QList>
#include <QString>

struct GifFrame
{
    QImage image;
    int delayMs = 83;
};

/* Pure C++20 animated GIF89a encoder with a manga-tuned 256-color Global Color Table
 * (6x6x6 RGB cube + 40-level pure grayscale ramp), 4x4 Bayer ordered dithering,
 * Netscape 2.0 looping, and spec-compliant variable-width LZW compression. */
class GifEncoder
{
public:
    static bool writeAnimatedGif(
        const QString &filePath,
        const QList<GifFrame> &frames,
        int loopCount = 0,
        QString *errorOut = nullptr);
};
