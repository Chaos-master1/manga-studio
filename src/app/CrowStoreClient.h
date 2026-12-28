#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

struct StoreAssetSummary
{
    QString packId;
    QString name;
    QString author;
    QString version;
    QString category;
    QString license;
    QString aiProvenanceTag;
    QString description;
    QStringList tags;
    int downloads = 0;
    double avgRating = 0.0;
    int ratingCount = 0;
    qint64 byteSize = 0;
    QString manifestDigestSha256;
    QString thumbnailUrl;
    QString downloadUrl;
};

struct StoreAuthSession
{
    QString token;
    QString username;
    QString displayName;
    bool isValid() const { return !token.isEmpty(); }
};

struct InstalledStorePack
{
    QString packId;
    QString name;
    QString author;
    QString version;
    QString category;
    QString aiProvenanceTag;
    QString manifestDigestSha256;
    QString installDir;
    QStringList installedFiles;
};

/* HTTP client & local installer for the Fab/Unity-style Crow Asset Store (`store/server.py`).
 * Verifies every downloaded or local `.crowpack` via `CrowPackManager::verifyAndInspectPack()`. */
class CrowStoreClient
{
public:
    static QString defaultStoreBaseUrl();
    static void saveStoreBaseUrl(const QString &url);
    static QString storeInstallRoot();

    static QList<StoreAssetSummary> parseCatalogJson(
        const QByteArray &jsonBytes,
        const QString &baseUrl,
        int *outTotal = nullptr);

    static QList<InstalledStorePack> listInstalledPacks(const QString &installRoot = QString());

    static bool installLocalPackToStudio(
        const QString &crowPackPath,
        const QString &installRoot = QString(),
        InstalledStorePack *outInstalled = nullptr,
        QString *errorOut = nullptr);

    static bool uninstallPack(
        const QString &packId,
        const QString &installRoot = QString(),
        QString *errorOut = nullptr);

    static bool fetchCatalog(
        const QString &baseUrl,
        const QString &query,
        const QString &category,
        const QString &provenance,
        const QString &sort,
        QList<StoreAssetSummary> *outItems,
        int *outTotal = nullptr,
        QString *errorOut = nullptr,
        int timeoutMs = 4000);

    static QImage fetchThumbnail(const QString &thumbnailUrl, int timeoutMs = 4000);

    static bool downloadAndInstallPack(
        const StoreAssetSummary &asset,
        const QString &installRoot = QString(),
        InstalledStorePack *outInstalled = nullptr,
        QString *errorOut = nullptr);

    static bool registerAccount(
        const QString &baseUrl,
        const QString &username,
        const QString &displayName,
        const QString &password,
        StoreAuthSession *outSession,
        QString *errorOut = nullptr);

    static bool loginAccount(
        const QString &baseUrl,
        const QString &username,
        const QString &password,
        StoreAuthSession *outSession,
        QString *errorOut = nullptr);

    static bool publishPack(
        const QString &baseUrl,
        const StoreAuthSession &session,
        const QString &crowPackPath,
        const QString &category,
        const QString &license,
        const QString &tags,
        QString *errorOut = nullptr);

    static bool submitReview(
        const QString &baseUrl,
        const StoreAuthSession &session,
        const QString &packId,
        int rating,
        const QString &comment,
        QString *errorOut = nullptr);
};
