#include "ZipWriter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringList>
#include <algorithm>
#include <cstring>
#include <limits>
#include <zlib.h>

namespace
{

void appendU16(QByteArray &out, quint16 v)
{
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
}

void appendU32(QByteArray &out, quint32 v)
{
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
    out.append(static_cast<char>((v >> 16) & 0xFFu));
    out.append(static_cast<char>((v >> 24) & 0xFFu));
}

quint16 readU16(const uchar *p)
{
    return static_cast<quint16>(p[0]) | (static_cast<quint16>(p[1]) << 8);
}

quint32 readU32(const uchar *p)
{
    return static_cast<quint32>(p[0])
        | (static_cast<quint32>(p[1]) << 8)
        | (static_cast<quint32>(p[2]) << 16)
        | (static_cast<quint32>(p[3]) << 24);
}

bool deflateRaw(const QByteArray &src, QByteArray &dst)
{
    dst.clear();
    if (src.isEmpty()) {
        return true;
    }
    z_stream zs = {};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return false;
    }
    const uLong bound = deflateBound(&zs, static_cast<uLong>(src.size()));
    dst.resize(static_cast<qsizetype>(bound + 16));
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(src.constData()));
    zs.avail_in = static_cast<uInt>(src.size());
    zs.next_out = reinterpret_cast<Bytef *>(dst.data());
    zs.avail_out = static_cast<uInt>(dst.size());

    const int rc = deflate(&zs, Z_FINISH);
    const qsizetype produced = static_cast<qsizetype>(zs.total_out);
    deflateEnd(&zs);
    if (rc != Z_STREAM_END) {
        dst.clear();
        return false;
    }
    dst.resize(produced);
    return true;
}

bool inflateRaw(const uchar *src, size_t srcLen, size_t expectedLen, QByteArray &dst, size_t maxBytes = 256ULL * 1024ULL * 1024ULL)
{
    dst.clear();
    if (expectedLen > maxBytes) {
        return false;
    }
    if (expectedLen == 0) {
        return true;
    }
    z_stream zs = {};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
        return false;
    }
    zs.next_in = const_cast<Bytef *>(reinterpret_cast<const Bytef *>(src));
    zs.avail_in = static_cast<uInt>(srcLen);

    uchar chunk[65536];
    int rc = Z_OK;
    do {
        zs.next_out = chunk;
        zs.avail_out = sizeof(chunk);
        rc = inflate(&zs, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END) {
            inflateEnd(&zs);
            dst.clear();
            return false;
        }
        const size_t have = sizeof(chunk) - zs.avail_out;
        if (static_cast<size_t>(dst.size()) + have > maxBytes) {
            inflateEnd(&zs);
            dst.clear();
            return false;
        }
        if (have > 0) {
            dst.append(reinterpret_cast<const char *>(chunk), static_cast<qsizetype>(have));
        }
    } while (rc != Z_STREAM_END);

    inflateEnd(&zs);
    if (static_cast<size_t>(dst.size()) != expectedLen) {
        dst.clear();
        return false;
    }
    return true;
}

} // namespace

void ZipWriter::addEntry(const QString &entryName, const QByteArray &data, bool storeUncompressed)
{
    QString clean = entryName;
    clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (clean.startsWith(QLatin1Char('/'))) {
        clean.remove(0, 1);
    }
    if (clean.isEmpty()) {
        return;
    }
    m_entries.append(Entry{clean, data, storeUncompressed});
}

QByteArray ZipWriter::buildBytes(QString *errorOut) const
{
    QByteArray out;
    struct CentralRec
    {
        QByteArray nameUtf8;
        quint16 flags = 0;
        quint16 method = 0;
        quint32 crc = 0;
        quint32 compSize = 0;
        quint32 uncompSize = 0;
        quint32 localHeaderOffset = 0;
    };
    QList<CentralRec> records;
    records.reserve(m_entries.size());

    if (m_entries.size() > 65535) {
        if (errorOut) *errorOut = QStringLiteral("ZIP archive exceeds 65535-entry limit.");
        return {};
    }

    for (const Entry &e : m_entries) {
        if (e.name.isEmpty() || e.name.startsWith(QLatin1Char('/')) || e.name.contains(QLatin1Char(':'))
            || e.name.contains(QLatin1Char('\\')) || e.name.split(QLatin1Char('/')).contains(QStringLiteral(".."))) {
            if (errorOut) *errorOut = QStringLiteral("ZIP entry contains unsafe path: '%1'.").arg(e.name);
            return {};
        }
        const QByteArray nameUtf8 = e.name.toUtf8();
        if (nameUtf8.size() > 65535) {
            if (errorOut) *errorOut = QStringLiteral("ZIP entry name exceeds 65535-byte limit.");
            return {};
        }
        const bool nonAscii = (nameUtf8.size() != e.name.size());
        const quint16 flags = nonAscii ? 0x0800u : 0x0000u;

        const quint32 crc = static_cast<quint32>(
            crc32(0L, reinterpret_cast<const Bytef *>(e.data.constData()), static_cast<uInt>(e.data.size())));

        QByteArray payload;
        quint16 method = 0; // Stored
        if (!e.storeUncompressed && !e.data.isEmpty()) {
            QByteArray deflated;
            if (deflateRaw(e.data, deflated) && deflated.size() < e.data.size()) {
                payload = std::move(deflated);
                method = 8; // Deflate
            } else {
                payload = e.data;
                method = 0;
            }
        } else {
            payload = e.data;
            method = 0;
        }

        const quint64 nextOff = static_cast<quint64>(out.size()) + 30ULL + static_cast<quint64>(nameUtf8.size()) + static_cast<quint64>(payload.size());
        if (nextOff > 0xFFFFFFFFULL || static_cast<quint64>(payload.size()) > 0xFFFFFFFFULL || static_cast<quint64>(e.data.size()) > 0xFFFFFFFFULL) {
            if (errorOut) *errorOut = QStringLiteral("ZIP archive exceeds 4 GiB classic ZIP limit.");
            return {};
        }

        CentralRec rec;
        rec.nameUtf8 = nameUtf8;
        rec.flags = flags;
        rec.method = method;
        rec.crc = crc;
        rec.compSize = static_cast<quint32>(payload.size());
        rec.uncompSize = static_cast<quint32>(e.data.size());
        rec.localHeaderOffset = static_cast<quint32>(out.size());
        records.append(rec);

        /* Local file header (30 bytes + filename) */
        appendU32(out, 0x04034B50u);
        appendU16(out, 20u); // version needed (2.0)
        appendU16(out, rec.flags);
        appendU16(out, rec.method);
        appendU16(out, 0u); // mod time
        appendU16(out, 0x5421u); // mod date (2022-01-01)
        appendU32(out, rec.crc);
        appendU32(out, rec.compSize);
        appendU32(out, rec.uncompSize);
        appendU16(out, static_cast<quint16>(rec.nameUtf8.size()));
        appendU16(out, 0u); // extra length
        out.append(rec.nameUtf8);
        out.append(payload);
    }

    const quint32 cdOffset = static_cast<quint32>(out.size());
    for (const CentralRec &rec : records) {
        appendU32(out, 0x02014B50u);
        appendU16(out, 20u); // version made by
        appendU16(out, 20u); // version needed
        appendU16(out, rec.flags);
        appendU16(out, rec.method);
        appendU16(out, 0u);
        appendU16(out, 0x5421u);
        appendU32(out, rec.crc);
        appendU32(out, rec.compSize);
        appendU32(out, rec.uncompSize);
        appendU16(out, static_cast<quint16>(rec.nameUtf8.size()));
        appendU16(out, 0u); // extra length
        appendU16(out, 0u); // comment length
        appendU16(out, 0u); // disk number start
        appendU16(out, 0u); // internal attr
        appendU32(out, 0u); // external attr
        appendU32(out, rec.localHeaderOffset);
        out.append(rec.nameUtf8);
    }

    const quint32 cdSize = static_cast<quint32>(out.size()) - cdOffset;
    /* End of central directory record (22 bytes) */
    appendU32(out, 0x06054B50u);
    appendU16(out, 0u);
    appendU16(out, 0u);
    appendU16(out, static_cast<quint16>(records.size()));
    appendU16(out, static_cast<quint16>(records.size()));
    appendU32(out, cdSize);
    appendU32(out, cdOffset);
    appendU16(out, 0u); // comment length

    Q_UNUSED(errorOut);
    return out;
}

bool ZipWriter::writeToFile(const QString &filePath, QString *errorOut) const
{
    const QFileInfo fi(filePath);
    if (!fi.absolutePath().isEmpty()) {
        QDir().mkpath(fi.absolutePath());
    }
    QString buildErr;
    const QByteArray bytes = buildBytes(&buildErr);
    if (!buildErr.isEmpty() || (bytes.isEmpty() && !m_entries.isEmpty())) {
        if (errorOut) *errorOut = buildErr.isEmpty() ? QStringLiteral("Failed building ZIP archive.") : buildErr;
        return false;
    }
    QSaveFile f(filePath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open ZIP for writing: %1").arg(filePath);
        return false;
    }
    if (f.write(bytes) != bytes.size() || !f.commit()) {
        if (errorOut) *errorOut = QStringLiteral("Failed committing ZIP archive: %1").arg(filePath);
        return false;
    }
    return true;
}

QMap<QString, QByteArray> ZipWriter::readEntriesFromFile(
    const QString &filePath,
    QStringList *orderedNamesOut,
    QString *errorOut)
{
    QMap<QString, QByteArray> result;
    if (orderedNamesOut) orderedNamesOut->clear();

    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Cannot open ZIP: %1").arg(filePath);
        return result;
    }
    const QByteArray bytes = f.readAll();
    f.close();

    const uchar *raw = reinterpret_cast<const uchar *>(bytes.constData());
    const qsizetype n = bytes.size();
    if (n < 22) {
        if (errorOut) *errorOut = QStringLiteral("ZIP file too small.");
        return result;
    }

    /* Locate End of Central Directory (EOCD) scanning backwards and matching comment length to EOF */
    qsizetype eocdPos = -1;
    const qsizetype minPos = qMax<qsizetype>(0, n - 65557);
    for (qsizetype p = n - 22; p >= minPos; --p) {
        if (readU32(raw + p) == 0x06054B50u) {
            const quint16 commentLen = readU16(raw + p + 20);
            if (p + 22 + static_cast<qsizetype>(commentLen) == n) {
                eocdPos = p;
                break;
            }
        }
    }
    if (eocdPos < 0) {
        if (errorOut) *errorOut = QStringLiteral("ZIP EOCD signature not found.");
        return result;
    }

    const quint16 entryCount = readU16(raw + eocdPos + 10);
    const quint64 cdSize = readU32(raw + eocdPos + 12);
    const quint64 cdOffset = readU32(raw + eocdPos + 16);
    if (cdOffset + cdSize > static_cast<quint64>(n) || cdOffset > static_cast<quint64>(eocdPos)) {
        if (errorOut) *errorOut = QStringLiteral("ZIP central directory out of bounds.");
        return result;
    }

    constexpr quint64 kMaxTotalUncompressed = 512ULL * 1024ULL * 1024ULL;
    quint64 totalUncompressed = 0;

    qsizetype pos = static_cast<qsizetype>(cdOffset);
    for (quint16 i = 0; i < entryCount; ++i) {
        if (pos + 46 > n || readU32(raw + pos) != 0x02014B50u) {
            if (errorOut) *errorOut = QStringLiteral("Malformed ZIP central directory entry.");
            return {};
        }
        const quint16 method = readU16(raw + pos + 10);
        const quint32 expectedCrc = readU32(raw + pos + 16);
        const quint32 compSize = readU32(raw + pos + 20);
        const quint32 uncompSize = readU32(raw + pos + 24);
        const quint16 nameLen = readU16(raw + pos + 28);
        const quint16 extraLen = readU16(raw + pos + 30);
        const quint16 commLen = readU16(raw + pos + 32);
        const quint32 localOff = readU32(raw + pos + 42);
        if (static_cast<quint64>(pos) + 46ULL + nameLen + extraLen + commLen > static_cast<quint64>(n)) {
            if (errorOut) *errorOut = QStringLiteral("Truncated ZIP central directory entry.");
            return {};
        }
        const QString name = QString::fromUtf8(reinterpret_cast<const char *>(raw + pos + 46), nameLen);
        if (name.isEmpty() || name.startsWith(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))
            || name.contains(QLatin1Char(':')) || name.split(QLatin1Char('/')).contains(QStringLiteral(".."))) {
            if (errorOut) *errorOut = QStringLiteral("Unsafe ZIP entry path rejected: '%1'.").arg(name);
            return {};
        }
        pos += 46 + nameLen + extraLen + commLen;

        if (static_cast<quint64>(localOff) + 30ULL > static_cast<quint64>(n) || readU32(raw + localOff) != 0x04034B50u) {
            if (errorOut) *errorOut = QStringLiteral("Malformed ZIP local header for '%1'.").arg(name);
            return {};
        }
        const quint16 lNameLen = readU16(raw + localOff + 26);
        const quint16 lExtraLen = readU16(raw + localOff + 28);
        const quint64 dataOff = static_cast<quint64>(localOff) + 30ULL + lNameLen + lExtraLen;
        if (dataOff + compSize > static_cast<quint64>(n)) {
            if (errorOut) *errorOut = QStringLiteral("Truncated ZIP payload for '%1'.").arg(name);
            return {};
        }
        if (totalUncompressed + uncompSize > kMaxTotalUncompressed) {
            if (errorOut) *errorOut = QStringLiteral("ZIP uncompressed size exceeds safety budget.");
            return {};
        }

        QByteArray payload;
        if (method == 0) {
            if (compSize != uncompSize) {
                if (errorOut) *errorOut = QStringLiteral("Stored ZIP size mismatch for '%1'.").arg(name);
                return {};
            }
            payload = QByteArray(reinterpret_cast<const char *>(raw + static_cast<qsizetype>(dataOff)), static_cast<qsizetype>(compSize));
        } else if (method == 8) {
            if (!inflateRaw(raw + static_cast<qsizetype>(dataOff), compSize, uncompSize, payload)) {
                if (errorOut) *errorOut = QStringLiteral("Failed to inflate ZIP entry '%1'.").arg(name);
                return {};
            }
        } else {
            if (errorOut) *errorOut = QStringLiteral("Unsupported ZIP compression method %1 for '%2'.").arg(method).arg(name);
            return {};
        }
        const quint32 actualCrc = static_cast<quint32>(
            crc32(0L, reinterpret_cast<const Bytef *>(payload.constData()), static_cast<uInt>(payload.size())));
        if (actualCrc != expectedCrc) {
            if (errorOut) *errorOut = QStringLiteral("ZIP CRC-32 mismatch for '%1'.").arg(name);
            return {};
        }
        totalUncompressed += static_cast<quint64>(payload.size());
        if (orderedNamesOut) orderedNamesOut->append(name);
        result.insert(name, std::move(payload));
    }

    return result;
}
