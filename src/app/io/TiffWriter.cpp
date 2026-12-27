#include "TiffWriter.h"
#include "../core/color/ColorManager.h"

#include <QByteArray>
#include <QFileInfo>
#include <QImage>
#include <QSaveFile>
#include <QVector>
#include <QtMath>
#include <cstring>
#include <zlib.h>

namespace
{

constexpr quint16 kTypeShort = 3;
constexpr quint16 kTypeLong = 4;
constexpr quint16 kTypeRational = 5;
constexpr quint16 kTypeUndefined = 7;

struct TiffEntry
{
    quint16 tag = 0;
    quint16 type = 0;
    quint32 count = 0;
    QByteArray rawValues;
    quint32 valueOffset = 0;
    bool inlineValue = false;
};

QByteArray u16Le(quint16 v)
{
    QByteArray b(2, 0);
    b[0] = static_cast<char>(v & 0xFF);
    b[1] = static_cast<char>((v >> 8) & 0xFF);
    return b;
}

QByteArray u32Le(quint32 v)
{
    QByteArray b(4, 0);
    b[0] = static_cast<char>(v & 0xFF);
    b[1] = static_cast<char>((v >> 8) & 0xFF);
    b[2] = static_cast<char>((v >> 16) & 0xFF);
    b[3] = static_cast<char>((v >> 24) & 0xFF);
    return b;
}

TiffEntry makeShort(quint16 tag, quint16 v)
{
    TiffEntry e;
    e.tag = tag; e.type = kTypeShort; e.count = 1; e.rawValues = u16Le(v);
    return e;
}

TiffEntry makeLong(quint16 tag, quint32 v)
{
    TiffEntry e;
    e.tag = tag; e.type = kTypeLong; e.count = 1; e.rawValues = u32Le(v);
    return e;
}

TiffEntry makeShortArray(quint16 tag, const QVector<quint16> &vals)
{
    TiffEntry e;
    e.tag = tag; e.type = kTypeShort; e.count = static_cast<quint32>(vals.size());
    for (quint16 v : vals) e.rawValues.append(u16Le(v));
    return e;
}

TiffEntry makeLongArray(quint16 tag, const QVector<quint32> &vals)
{
    TiffEntry e;
    e.tag = tag; e.type = kTypeLong; e.count = static_cast<quint32>(vals.size());
    for (quint32 v : vals) e.rawValues.append(u32Le(v));
    return e;
}

TiffEntry makeRational(quint16 tag, quint32 num, quint32 den)
{
    TiffEntry e;
    e.tag = tag; e.type = kTypeRational; e.count = 1;
    e.rawValues = u32Le(num) + u32Le(den);
    return e;
}

TiffEntry makeUndefinedBytes(quint16 tag, const QByteArray &bytes)
{
    TiffEntry e;
    e.tag = tag;
    e.type = kTypeUndefined;
    e.count = static_cast<quint32>(bytes.size());
    e.rawValues = bytes;
    return e;
}

qsizetype align4(qsizetype v)
{
    return (v + 3) & ~qsizetype(3);
}

} // namespace

namespace TiffWriter
{

bool write(
    const QImage &image,
    const QString &filePath,
    ColorMode mode,
    int dpi,
    QString *errorOut,
    const QByteArray &iccProfileBytes,
    const QString &cmykProfilePath)
{
    if (image.isNull() || image.width() <= 0 || image.height() <= 0 || dpi <= 0) {
        if (errorOut) *errorOut = QStringLiteral("Invalid image or DPI for TIFF export.");
        return false;
    }

    const int width = image.width();
    const int height = image.height();
    int spp = 1;
    quint16 photo = 1;
    if (mode == ColorMode::Rgb) {
        spp = 3;
        photo = 2;
    } else if (mode == ColorMode::Cmyk) {
        spp = 4;
        photo = 5;
    }
    const int rowStride = width * spp;
    const int rowsPerStrip = qMax(1, qMin(height, 65536 / qMax(1, rowStride)));
    const int stripCount = (height + rowsPerStrip - 1) / rowsPerStrip;

    const QImage src = (image.format() == QImage::Format_ARGB32) ? image : image.convertToFormat(QImage::Format_ARGB32);
    QImage cmykConverted;
    if (mode == ColorMode::Cmyk) {
        cmykConverted = ColorManager::rgbToCmyk8888(src, cmykProfilePath, ColorManager::RenderingIntent::RelativeColorimetric, true);
        if (cmykConverted.isNull()) {
            if (errorOut) *errorOut = QStringLiteral("CMYK color conversion failed for TIFF export.");
            return false;
        }
    }

    QByteArray effectiveIcc = iccProfileBytes;
    if (effectiveIcc.isEmpty()) {
        if (mode == ColorMode::Cmyk) {
            const QString cmykPath = !cmykProfilePath.trimmed().isEmpty() ? cmykProfilePath : ColorManager::defaultCmykProfilePath();
            effectiveIcc = ColorManager::loadIccProfileBytes(cmykPath);
        } else if (mode == ColorMode::Rgb) {
            effectiveIcc = ColorManager::loadIccProfileBytes(ColorManager::defaultSrgbProfilePath());
            if (effectiveIcc.isEmpty()) {
                effectiveIcc = ColorManager::builtinSrgbProfileBytes();
            }
        }
    }

    QVector<QByteArray> compressedStrips;
    compressedStrips.reserve(stripCount);
    QVector<quint32> stripByteCounts;
    stripByteCounts.reserve(stripCount);
    QVector<quint32> stripOffsets(stripCount, 0);

    QByteArray stripRaw;
    QByteArray compBuf;
    for (int s = 0; s < stripCount; ++s) {
        const int y0 = s * rowsPerStrip;
        const int rowCount = qMin(rowsPerStrip, height - y0);
        stripRaw.resize(rowCount * rowStride);
        for (int r = 0; r < rowCount; ++r) {
            const int y = y0 + r;
            const QRgb *srcLine = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            uchar *dst = reinterpret_cast<uchar *>(stripRaw.data()) + static_cast<qsizetype>(r * rowStride);
            if (mode == ColorMode::Grayscale) {
                for (int x = 0; x < width; ++x) {
                    const QRgb px = srcLine[x];
                    const quint32 lum = (static_cast<quint32>(qRed(px)) * 299u
                        + static_cast<quint32>(qGreen(px)) * 587u
                        + static_cast<quint32>(qBlue(px)) * 114u + 500u) / 1000u;
                    dst[x] = static_cast<uchar>(lum);
                }
            } else if (mode == ColorMode::Rgb) {
                for (int x = 0; x < width; ++x) {
                    const QRgb px = srcLine[x];
                    dst[x * 3] = static_cast<uchar>(qRed(px));
                    dst[x * 3 + 1] = static_cast<uchar>(qGreen(px));
                    dst[x * 3 + 2] = static_cast<uchar>(qBlue(px));
                }
            } else if (!cmykConverted.isNull()) {
                std::memcpy(dst, cmykConverted.constScanLine(y), static_cast<size_t>(width) * 4u);
            }
        }

        const uLong srcLen = static_cast<uLong>(stripRaw.size());
        uLongf destLen = compressBound(srcLen);
        compBuf.resize(static_cast<int>(destLen));
        const int zrc = compress2(reinterpret_cast<Bytef *>(compBuf.data()), &destLen,
                                  reinterpret_cast<const Bytef *>(stripRaw.constData()), srcLen,
                                  Z_DEFAULT_COMPRESSION);
        if (zrc != Z_OK) {
            if (errorOut) *errorOut = QStringLiteral("zlib compress2 failed on TIFF strip.");
            return false;
        }
        compBuf.resize(static_cast<int>(destLen));
        compressedStrips.append(compBuf);
        stripByteCounts.append(static_cast<quint32>(destLen));
    }

    QVector<quint16> bpsVals;
    for (int k = 0; k < spp; ++k) bpsVals.append(8);

    QVector<TiffEntry> entries;
    entries.append(makeLong(256, static_cast<quint32>(width)));                 // ImageWidth
    entries.append(makeLong(257, static_cast<quint32>(height)));                // ImageLength
    entries.append(makeShortArray(258, bpsVals));                               // BitsPerSample
    entries.append(makeShort(259, 8));                                          // Compression = Adobe Deflate
    entries.append(makeShort(262, photo));                                      // Photometric
    entries.append(makeLongArray(273, QVector<quint32>(stripCount, 0)));        // StripOffsets (filled below)
    entries.append(makeShort(277, static_cast<quint16>(spp)));                  // SamplesPerPixel
    entries.append(makeLong(278, static_cast<quint32>(rowsPerStrip)));          // RowsPerStrip
    entries.append(makeLongArray(279, stripByteCounts));                        // StripByteCounts
    entries.append(makeRational(282, static_cast<quint32>(dpi), 1));            // XResolution
    entries.append(makeRational(283, static_cast<quint32>(dpi), 1));            // YResolution
    entries.append(makeShort(284, 1));                                          // PlanarConfiguration = chunky
    entries.append(makeShort(296, 2));                                          // ResolutionUnit = inch
    if (mode == ColorMode::Cmyk) {
        entries.append(makeShort(332, 1));                                      // InkSet = CMYK
    }
    if (!effectiveIcc.isEmpty()) {
        entries.append(makeUndefinedBytes(34675, effectiveIcc));                // ICCProfile
    }

    std::sort(entries.begin(), entries.end(), [](const TiffEntry &a, const TiffEntry &b) { return a.tag < b.tag; });

    const qsizetype ifdOffset = 8;
    const qsizetype ifdSize = 2 + static_cast<qsizetype>(entries.size()) * 12 + 4;
    const qsizetype valueAreaStart = align4(ifdOffset + ifdSize);
    qsizetype extraRelCursor = 0;

    for (TiffEntry &e : entries) {
        const qsizetype vSize = e.rawValues.size();
        if (vSize <= 4) {
            e.inlineValue = true;
        } else {
            e.inlineValue = false;
            e.valueOffset = static_cast<quint32>(valueAreaStart + extraRelCursor);
            extraRelCursor = align4(extraRelCursor + vSize);
        }
    }

    const qsizetype extraTotalBytes = extraRelCursor;
    const quint64 stripsStartOffset64 = static_cast<quint64>(valueAreaStart) + static_cast<quint64>(extraTotalBytes);
    quint64 runningOffset64 = stripsStartOffset64;
    for (int i = 0; i < stripCount; ++i) {
        if (runningOffset64 > 0xFFFFFFFFULL || runningOffset64 + stripByteCounts[i] > 0xFFFFFFFFULL) {
            if (errorOut) *errorOut = QStringLiteral("TIFF file exceeds classic 32-bit 4 GiB offset limit.");
            return false;
        }
        stripOffsets[i] = static_cast<quint32>(runningOffset64);
        runningOffset64 += stripByteCounts[i];
    }
    const quint32 stripsStartOffset = static_cast<quint32>(stripsStartOffset64);
    const quint32 runningOffset = static_cast<quint32>(runningOffset64);

    QByteArray extraArea(extraTotalBytes, 0);
    auto writeAt = [](QByteArray &buf, qsizetype pos, const QByteArray &bytes) {
        for (int k = 0; k < bytes.size(); ++k) {
            buf[pos + k] = bytes[k];
        }
    };

    for (TiffEntry &e : entries) {
        if (e.tag == 273) {
            e.rawValues.clear();
            for (quint32 off : stripOffsets) e.rawValues.append(u32Le(off));
        }
        if (e.inlineValue) {
            continue;
        }
        const qsizetype relPos = static_cast<qsizetype>(e.valueOffset) - valueAreaStart;
        writeAt(extraArea, relPos, e.rawValues);
    }

    const qsizetype expectedTotal = static_cast<qsizetype>(stripsStartOffset) + (runningOffset - stripsStartOffset);
    QByteArray fileBytes;
    fileBytes.reserve(expectedTotal);
    auto appendU16 = [&fileBytes](quint16 v) {
        fileBytes.append(static_cast<char>(v & 0xFF));
        fileBytes.append(static_cast<char>((v >> 8) & 0xFF));
    };
    auto appendU32 = [&fileBytes](quint32 v) {
        fileBytes.append(static_cast<char>(v & 0xFF));
        fileBytes.append(static_cast<char>((v >> 8) & 0xFF));
        fileBytes.append(static_cast<char>((v >> 16) & 0xFF));
        fileBytes.append(static_cast<char>((v >> 24) & 0xFF));
    };

    fileBytes.append('I');
    fileBytes.append('I');
    appendU16(42);
    appendU32(static_cast<quint32>(ifdOffset));

    appendU16(static_cast<quint16>(entries.size()));
    for (const TiffEntry &e : entries) {
        appendU16(e.tag);
        appendU16(e.type);
        appendU32(e.count);
        if (e.inlineValue) {
            QByteArray padded(4, 0);
            for (int k = 0; k < e.rawValues.size(); ++k) padded[k] = e.rawValues[k];
            fileBytes.append(padded);
        } else {
            appendU32(e.valueOffset);
        }
    }
    appendU32(0); // next IFD = 0
    while (fileBytes.size() < valueAreaStart) {
        fileBytes.append(char(0));
    }
    fileBytes.append(extraArea);
    for (const QByteArray &cs : compressedStrips) {
        fileBytes.append(cs);
    }

    if (fileBytes.size() != expectedTotal) {
        if (errorOut) *errorOut = QStringLiteral("Internal TIFF layout size mismatch.");
        return false;
    }

    QSaveFile out(filePath);
    if (!out.open(QIODevice::WriteOnly) || out.write(fileBytes) != fileBytes.size() || !out.commit()) {
        if (errorOut) *errorOut = out.errorString().isEmpty() ? QStringLiteral("Failed writing TIFF file %1.").arg(filePath) : out.errorString();
        return false;
    }
    return true;
}

}
