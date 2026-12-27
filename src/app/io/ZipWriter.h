#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>

/* Lightweight standards-compliant ZIP archive writer & reader built on zlib.
 * Supports uncompressed Stored entries (required for EPUB 3 `mimetype` first entry)
 * and raw Deflate (method 8) entries with IEEE CRC-32 checksums. */
class ZipWriter
{
public:
    struct Entry
    {
        QString name;
        QByteArray data;
        bool storeUncompressed = false;
    };

    void addEntry(const QString &entryName, const QByteArray &data, bool storeUncompressed = false);
    int entryCount() const { return static_cast<int>(m_entries.size()); }

    QByteArray buildBytes(QString *errorOut = nullptr) const;
    bool writeToFile(const QString &filePath, QString *errorOut = nullptr) const;

    /* Reads all stored/deflated entries from a ZIP file (used for verification & inspection). */
    static QMap<QString, QByteArray> readEntriesFromFile(
        const QString &filePath,
        QStringList *orderedNamesOut = nullptr,
        QString *errorOut = nullptr);

private:
    QList<Entry> m_entries;
};
