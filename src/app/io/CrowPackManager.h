#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

struct CrowPackAssetEntry
{
    QString relativePath; // e.g. "looks/shonen_hero.crowchar"
    QString category;     // "character", "pose", "prop", "stageset", "stylepack", "tone", "balloon"
    QString sha256;
    qint64 byteSize = 0;
};

struct CrowPackManifest
{
    QString packId;
    QString name;
    QString author;
    QString version = QStringLiteral("1.0.0");
    QString description;
    int minSchemaVersion = 1;
    int maxSchemaVersion = 2;
    QString aiProvenanceTag = QStringLiteral("clean-room");
    QString createdUtc;
    QList<CrowPackAssetEntry> assets;
    QString manifestDigestSha256; // Tamper-evident SHA-256 over metadata + sorted asset hashes
};

/* Wave 16B (Phase 5 §39): Signed .crowpack asset ecosystem manager built over ZipWriter.
 * Verifies every bundled asset's SHA-256 hash + manifest digest and blocks path traversal on install. */
class CrowPackManager
{
public:
    static QString computeManifestDigest(const CrowPackManifest &manifest);

    static bool createPack(
        const QString &outCrowPackPath,
        const CrowPackManifest &manifestIn,
        const QMap<QString, QByteArray> &assetPayloads,
        const QImage &previewThumbnail = QImage(),
        QString *errorOut = nullptr);

    static bool verifyAndInspectPack(
        const QString &crowPackPath,
        CrowPackManifest *outManifest = nullptr,
        QImage *outPreviewThumbnail = nullptr,
        QString *errorOut = nullptr);

    static bool installPack(
        const QString &crowPackPath,
        const QString &targetInstallRoot,
        QStringList *outInstalledFiles = nullptr,
        CrowPackManifest *outManifest = nullptr,
        QString *errorOut = nullptr);
};
