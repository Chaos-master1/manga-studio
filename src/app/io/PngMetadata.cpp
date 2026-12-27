#include "PngMetadata.h"

#include "../../render3d/WicImageCodec.h"

#include <QByteArray>
#include <QDataStream>
#include <QImage>
#include <QSaveFile>
#include <QtMath>
#include <zlib.h>

namespace
{

quint32 readBe32(const QByteArray &b, qsizetype pos)
{
    return (static_cast<quint32>(static_cast<quint8>(b[pos])) << 24)
        | (static_cast<quint32>(static_cast<quint8>(b[pos + 1])) << 16)
        | (static_cast<quint32>(static_cast<quint8>(b[pos + 2])) << 8)
        | static_cast<quint32>(static_cast<quint8>(b[pos + 3]));
}

QByteArray appendBe32(QByteArray b, quint32 v)
{
    b.append(static_cast<char>((v >> 24) & 0xFF));
    b.append(static_cast<char>((v >> 16) & 0xFF));
    b.append(static_cast<char>((v >> 8) & 0xFF));
    b.append(static_cast<char>(v & 0xFF));
    return b;
}

} // namespace

namespace PngMetadata
{

bool writePngWithDpi(const QImage &image, const QString &filePath, int dpi, QString *errorOut)
{
    if (dpi <= 0) {
        if (errorOut) *errorOut = QStringLiteral("DPI must be positive for PNG export.");
        return false;
    }
    QByteArray rawPng;
    if (!Render3D::WicImageCodec::encodePng(image, &rawPng, errorOut)) {
        return false;
    }
    if (rawPng.size() < 33 || rawPng.left(4).toHex() != QByteArrayLiteral("89504e47")) {
        if (errorOut) *errorOut = QStringLiteral("Encoded PNG signature invalid.");
        return false;
    }

    /* Build pHYs chunk: 9-byte data (ppuX, ppuY, unit=1 meter) */
    const quint32 ppu = static_cast<quint32>(qRound(static_cast<double>(dpi) / 0.0254));
    QByteArray physBody = QByteArrayLiteral("pHYs");
    physBody = appendBe32(physBody, ppu);
    physBody = appendBe32(physBody, ppu);
    physBody.append(char(1));

    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, reinterpret_cast<const Bytef *>(physBody.constData()), static_cast<uInt>(physBody.size()));
    QByteArray physChunk = appendBe32(QByteArray(), 9) + physBody;
    physChunk = appendBe32(physChunk, static_cast<quint32>(crc));

    QByteArray outPng;
    outPng.append(rawPng.left(8)); // PNG signature

    qsizetype pos = 8;
    bool firstChunk = true;
    bool physInserted = false;
    bool sawIend = false;
    while (pos + 12 <= rawPng.size()) {
        const quint32 len = readBe32(rawPng, pos);
        const qsizetype chunkTotal = 12 + static_cast<qsizetype>(len);
        if (len > static_cast<quint32>(rawPng.size()) || pos + chunkTotal > rawPng.size()) break;
        const QByteArray type = rawPng.mid(pos + 4, 4);
        const QByteArray chunk = rawPng.mid(pos, chunkTotal);

        if (firstChunk) {
            if (type != QByteArrayLiteral("IHDR")) {
                if (errorOut) *errorOut = QStringLiteral("PNG first chunk is not IHDR.");
                return false;
            }
            outPng.append(chunk); // IHDR
            outPng.append(physChunk);
            physInserted = true;
            firstChunk = false;
        } else if (type != QByteArrayLiteral("pHYs")) {
            outPng.append(chunk);
        }
        pos += chunkTotal;
        if (type == QByteArrayLiteral("IEND")) {
            sawIend = true;
            break;
        }
    }

    if (!physInserted) {
        if (errorOut) *errorOut = QStringLiteral("PNG had no IHDR chunk.");
        return false;
    }
    if (!sawIend) {
        if (errorOut) *errorOut = QStringLiteral("PNG is truncated (missing IEND chunk).");
        return false;
    }

    QSaveFile out(filePath);
    if (!out.open(QIODevice::WriteOnly) || out.write(outPng) != outPng.size() || !out.commit()) {
        if (errorOut) *errorOut = QStringLiteral("Failed atomic write of PNG %1.").arg(filePath);
        return false;
    }
    return true;
}

}
