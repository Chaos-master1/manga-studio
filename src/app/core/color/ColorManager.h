#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QString>

namespace ColorManager
{

enum class RenderingIntent
{
    Perceptual = 0,
    RelativeColorimetric = 1,
    Saturation = 2,
    AbsoluteColorimetric = 3
};

struct SoftProofResult
{
    QImage image;
    qint64 outOfGamutPixels = 0;
    bool usedIccProfile = false;
    QString profileDescription;
};

/* System / default ICC profile discovery (Windows spool\drivers\color + built-in sRGB fallback) */
QString defaultSrgbProfilePath();
QString defaultCmykProfilePath();
QByteArray loadIccProfileBytes(const QString &profilePath);
QByteArray builtinSrgbProfileBytes();
QString describeIccProfile(const QByteArray &iccBytes);
bool isValidIccProfile(const QByteArray &iccBytes);

/* Real LittleCMS (lcms2) ICC transforms:
   - rgbToCmyk8888: sRGB -> target CMYK ICC (defaults to Windows RSWOP.icm).
     When preservePureBlackK is true, neutral manga ink blacks (r==g==b && r<=12) map to pure K-only (0,0,0,255-r)
     to prevent 4-plate registration blur on 1200 DPI lineart while transforming chromatic colors via ICC.
   - cmykToSrgb: CMYK (Format_CMYK8888 or raw 4-byte CMYK buffer) -> sRGB Format_RGBA8888.
   - softProofToSrgb: sRGB -> CMYK proofing transform with optional out-of-gamut alarm highlight. */
QImage rgbToCmyk8888(
    const QImage &rgbImage,
    const QString &cmykProfilePath = QString(),
    RenderingIntent intent = RenderingIntent::RelativeColorimetric,
    bool preservePureBlackK = true,
    bool *usedIccOut = nullptr);

QImage cmykToSrgb(
    const QImage &cmykImage,
    const QByteArray &sourceCmykIcc = QByteArray(),
    RenderingIntent intent = RenderingIntent::RelativeColorimetric,
    bool *usedIccOut = nullptr);

QImage cmykBufferToSrgb(
    const uchar *cmykBytes,
    int width,
    int height,
    const QByteArray &sourceCmykIcc = QByteArray(),
    RenderingIntent intent = RenderingIntent::RelativeColorimetric,
    bool *usedIccOut = nullptr);

SoftProofResult softProofToSrgb(
    const QImage &rgbImage,
    const QString &cmykProfilePath = QString(),
    bool gamutWarning = false,
    const QColor &gamutHighlight = QColor(128, 255, 0),
    RenderingIntent intent = RenderingIntent::RelativeColorimetric);

} // namespace ColorManager
