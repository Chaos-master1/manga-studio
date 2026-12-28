#include "CrowStoreClient.h"

#include "io/CrowPackManager.h"
#include "../ai/LocalHttpClient.h"
#include "../render3d/WicImageCodec.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace
{

QString normalizeBaseUrl(const QString &raw)
{
    QString u = raw.trimmed();
    while (u.endsWith(QLatin1Char('/'))) {
        u.chop(1);
    }
    if (u.isEmpty()) {
        return QStringLiteral("http://127.0.0.1:8787");
    }
    return u;
}

QString resolveUrl(const QString &baseUrl, const QString &pathOrUrl)
{
    if (pathOrUrl.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || pathOrUrl.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return pathOrUrl;
    }
    if (pathOrUrl.startsWith(QLatin1Char('/'))) {
        return normalizeBaseUrl(baseUrl) + pathOrUrl;
    }
    return normalizeBaseUrl(baseUrl) + QLatin1Char('/') + pathOrUrl;
}

bool isValidPackId(const QString &packId)
{
    static const QRegularExpression re(QStringLiteral("^[a-zA-Z0-9][a-zA-Z0-9_-]{1,63}$"));
    return re.match(packId).hasMatch();
}

QString jsonErrorDetail(const QByteArray &body, const QString &fallback)
{
    const QJsonDocument jd = QJsonDocument::fromJson(body);
    if (jd.isObject()) {
        const QString d = jd.object().value(QStringLiteral("detail")).toString();
        if (!d.isEmpty()) return d;
    }
    return fallback;
}

} // namespace

QString CrowStoreClient::defaultStoreBaseUrl()
{
    QSettings st(QStringLiteral("CrowStudio"), QStringLiteral("MangaStudio"));
    return normalizeBaseUrl(st.value(QStringLiteral("storeBaseUrl"), QStringLiteral("http://127.0.0.1:8787")).toString());
}

void CrowStoreClient::saveStoreBaseUrl(const QString &url)
{
    QSettings st(QStringLiteral("CrowStudio"), QStringLiteral("MangaStudio"));
    st.setValue(QStringLiteral("storeBaseUrl"), normalizeBaseUrl(url));
}

QString CrowStoreClient::storeInstallRoot()
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(appData).filePath(QStringLiteral("store_packs"));
}

QList<StoreAssetSummary> CrowStoreClient::parseCatalogJson(
    const QByteArray &jsonBytes,
    const QString &baseUrl,
    int *outTotal)
{
    QList<StoreAssetSummary> out;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes);
    if (!doc.isObject()) {
        if (outTotal) *outTotal = 0;
        return out;
    }
    const QJsonObject root = doc.object();
    const QJsonArray arr = root.value(QStringLiteral("items")).toArray();
    if (outTotal) {
        *outTotal = root.value(QStringLiteral("total")).toInt(arr.size());
    }
    for (const QJsonValue &v : arr) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        StoreAssetSummary a;
        a.packId = o.value(QStringLiteral("packId")).toString();
        a.name = o.value(QStringLiteral("name")).toString();
        a.author = o.value(QStringLiteral("author")).toString();
        a.version = o.value(QStringLiteral("version")).toString(QStringLiteral("1.0.0"));
        a.category = o.value(QStringLiteral("category")).toString(QStringLiteral("asset"));
        a.license = o.value(QStringLiteral("license")).toString(QStringLiteral("CC0"));
        a.aiProvenanceTag = o.value(QStringLiteral("aiProvenanceTag")).toString(QStringLiteral("clean-room"));
        a.description = o.value(QStringLiteral("description")).toString();
        for (const QJsonValue &tv : o.value(QStringLiteral("tags")).toArray()) {
            const QString ts = tv.toString().trimmed();
            if (!ts.isEmpty()) a.tags.append(ts);
        }
        a.downloads = o.value(QStringLiteral("downloads")).toInt(0);
        a.avgRating = o.value(QStringLiteral("avgRating")).toDouble(0.0);
        a.ratingCount = o.value(QStringLiteral("ratingCount")).toInt(0);
        a.byteSize = static_cast<qint64>(o.value(QStringLiteral("byteSize")).toDouble(0.0));
        a.manifestDigestSha256 = o.value(QStringLiteral("manifestDigestSha256")).toString();
        a.thumbnailUrl = resolveUrl(baseUrl, o.value(QStringLiteral("thumbnailUrl")).toString());
        a.downloadUrl = resolveUrl(baseUrl, o.value(QStringLiteral("downloadUrl")).toString());
        out.append(a);
    }
    return out;
}

bool CrowStoreClient::installLocalPackToStudio(
    const QString &crowPackPath,
    const QString &installRoot,
    InstalledStorePack *outInstalled,
    QString *errorOut)
{
    CrowPackManifest manifest;
    QString verifyErr;
    if (!CrowPackManager::verifyAndInspectPack(crowPackPath, &manifest, nullptr, &verifyErr)) {
        if (errorOut) *errorOut = verifyErr;
        return false;
    }
    if (!isValidPackId(manifest.packId)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid packId in manifest: %1").arg(manifest.packId);
        return false;
    }
    const QString root = installRoot.isEmpty() ? storeInstallRoot() : installRoot;
    QStringList installedFiles;
    if (!CrowPackManager::installPack(crowPackPath, root, &installedFiles, &manifest, errorOut)) {
        return false;
    }
    const QString packDir = QDir(root).filePath(manifest.packId);
    QDir().mkpath(packDir);
    QJsonObject meta;
    meta[QStringLiteral("packId")] = manifest.packId;
    meta[QStringLiteral("name")] = manifest.name;
    meta[QStringLiteral("author")] = manifest.author;
    meta[QStringLiteral("version")] = manifest.version;
    meta[QStringLiteral("aiProvenanceTag")] = manifest.aiProvenanceTag;
    meta[QStringLiteral("manifestDigestSha256")] = manifest.manifestDigestSha256;
    QString cat = QStringLiteral("asset");
    for (const CrowPackAssetEntry &e : manifest.assets) {
        if (e.category != QLatin1String("preview")) {
            cat = e.category;
            break;
        }
    }
    meta[QStringLiteral("category")] = cat;
    QJsonArray fArr;
    for (const QString &fp : installedFiles) {
        fArr.append(fp);
    }
    meta[QStringLiteral("installedFiles")] = fArr;

    QSaveFile mf(QDir(packDir).filePath(QStringLiteral("store_meta.json")));
    if (mf.open(QIODevice::WriteOnly)) {
        mf.write(QJsonDocument(meta).toJson(QJsonDocument::Indented));
        mf.commit();
    }

    if (outInstalled) {
        outInstalled->packId = manifest.packId;
        outInstalled->name = manifest.name;
        outInstalled->author = manifest.author;
        outInstalled->version = manifest.version;
        outInstalled->category = cat;
        outInstalled->aiProvenanceTag = manifest.aiProvenanceTag;
        outInstalled->manifestDigestSha256 = manifest.manifestDigestSha256;
        outInstalled->installDir = packDir;
        outInstalled->installedFiles = installedFiles;
    }
    return true;
}

QList<InstalledStorePack> CrowStoreClient::listInstalledPacks(const QString &installRoot)
{
    QList<InstalledStorePack> out;
    const QString root = installRoot.isEmpty() ? storeInstallRoot() : installRoot;
    QDir rootDir(root);
    if (!rootDir.exists()) {
        return out;
    }
    const QFileInfoList subdirs = rootDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : subdirs) {
        const QString metaPath = QDir(fi.absoluteFilePath()).filePath(QStringLiteral("store_meta.json"));
        QFile f(metaPath);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonDocument jd = QJsonDocument::fromJson(f.readAll());
        f.close();
        if (!jd.isObject()) continue;
        const QJsonObject o = jd.object();
        InstalledStorePack p;
        p.packId = o.value(QStringLiteral("packId")).toString(fi.fileName());
        p.name = o.value(QStringLiteral("name")).toString(p.packId);
        p.author = o.value(QStringLiteral("author")).toString();
        p.version = o.value(QStringLiteral("version")).toString(QStringLiteral("1.0.0"));
        p.category = o.value(QStringLiteral("category")).toString(QStringLiteral("asset"));
        p.aiProvenanceTag = o.value(QStringLiteral("aiProvenanceTag")).toString(QStringLiteral("clean-room"));
        p.manifestDigestSha256 = o.value(QStringLiteral("manifestDigestSha256")).toString();
        p.installDir = fi.absoluteFilePath();
        for (const QJsonValue &fv : o.value(QStringLiteral("installedFiles")).toArray()) {
            p.installedFiles.append(fv.toString());
        }
        out.append(p);
    }
    return out;
}

bool CrowStoreClient::uninstallPack(
    const QString &packId,
    const QString &installRoot,
    QString *errorOut)
{
    if (!isValidPackId(packId)) {
        if (errorOut) *errorOut = QStringLiteral("Invalid packId: %1").arg(packId);
        return false;
    }
    const QString root = installRoot.isEmpty() ? storeInstallRoot() : installRoot;
    QDir packDir(QDir(root).filePath(packId));
    if (!packDir.exists()) {
        if (errorOut) *errorOut = QStringLiteral("Installed pack folder not found.");
        return false;
    }
    if (!packDir.removeRecursively()) {
        if (errorOut) *errorOut = QStringLiteral("Failed removing pack folder: %1").arg(packDir.absolutePath());
        return false;
    }
    return true;
}

bool CrowStoreClient::fetchCatalog(
    const QString &baseUrl,
    const QString &query,
    const QString &category,
    const QString &provenance,
    const QString &sort,
    QList<StoreAssetSummary> *outItems,
    int *outTotal,
    QString *errorOut,
    int timeoutMs)
{
    QUrl url(normalizeBaseUrl(baseUrl) + QStringLiteral("/api/v1/assets"));
    QUrlQuery uq;
    if (!query.trimmed().isEmpty()) uq.addQueryItem(QStringLiteral("q"), query.trimmed());
    if (!category.trimmed().isEmpty() && category.compare(QLatin1String("all"), Qt::CaseInsensitive) != 0) {
        uq.addQueryItem(QStringLiteral("category"), category.trimmed());
    }
    if (!provenance.trimmed().isEmpty() && provenance.compare(QLatin1String("all"), Qt::CaseInsensitive) != 0) {
        uq.addQueryItem(QStringLiteral("provenance"), provenance.trimmed());
    }
    if (!sort.trimmed().isEmpty()) uq.addQueryItem(QStringLiteral("sort"), sort.trimmed());
    uq.addQueryItem(QStringLiteral("limit"), QStringLiteral("48"));
    url.setQuery(uq);

    const CrowAi::HttpResponse resp = CrowAi::LocalHttpClient::get(url.toString(QUrl::FullyEncoded), timeoutMs);
    if (!resp.ok) {
        if (errorOut) *errorOut = resp.error.isEmpty() ? QStringLiteral("Store server unreachable.") : resp.error;
        return false;
    }
    if (outItems) {
        *outItems = parseCatalogJson(resp.body, baseUrl, outTotal);
    }
    return true;
}

QImage CrowStoreClient::fetchThumbnail(const QString &thumbnailUrl, int timeoutMs)
{
    if (thumbnailUrl.isEmpty()) return {};
    const CrowAi::HttpResponse resp = CrowAi::LocalHttpClient::get(thumbnailUrl, timeoutMs);
    if (!resp.ok || resp.body.isEmpty()) return {};
    return Render3D::WicImageCodec::loadFromMemory(resp.body);
}

bool CrowStoreClient::downloadAndInstallPack(
    const StoreAssetSummary &asset,
    const QString &installRoot,
    InstalledStorePack *outInstalled,
    QString *errorOut)
{
    if (asset.downloadUrl.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Asset has no download URL.");
        return false;
    }
    const QString tmpPack = QDir::temp().filePath(
        QStringLiteral("crow_dl_%1.crowpack").arg(QUuid::createUuid().toString(QUuid::Id128).left(10)));
    QString dlErr;
    if (!CrowAi::LocalHttpClient::downloadFile(asset.downloadUrl, tmpPack, &dlErr, 120000)) {
        if (errorOut) *errorOut = dlErr;
        return false;
    }
    const bool ok = installLocalPackToStudio(tmpPack, installRoot, outInstalled, errorOut);
    QFile::remove(tmpPack);
    return ok;
}

bool CrowStoreClient::registerAccount(
    const QString &baseUrl,
    const QString &username,
    const QString &displayName,
    const QString &password,
    StoreAuthSession *outSession,
    QString *errorOut)
{
    const QString url = normalizeBaseUrl(baseUrl) + QStringLiteral("/api/v1/auth/register");
    const QJsonObject payload{
        { QStringLiteral("username"), username.trimmed() },
        { QStringLiteral("displayName"), displayName.trimmed() },
        { QStringLiteral("password"), password }
    };
    const CrowAi::HttpResponse r = CrowAi::LocalHttpClient::postJson(url, payload, 8000);
    if (!r.ok) {
        if (errorOut) *errorOut = jsonErrorDetail(r.body, r.error.isEmpty() ? QStringLiteral("Registration failed.") : r.error);
        return false;
    }
    const QJsonObject obj = QJsonDocument::fromJson(r.body).object();
    const QJsonObject u = obj.value(QStringLiteral("user")).toObject();
    if (outSession) {
        outSession->token = obj.value(QStringLiteral("token")).toString();
        outSession->username = u.value(QStringLiteral("username")).toString();
        outSession->displayName = u.value(QStringLiteral("displayName")).toString();
    }
    return true;
}

bool CrowStoreClient::loginAccount(
    const QString &baseUrl,
    const QString &username,
    const QString &password,
    StoreAuthSession *outSession,
    QString *errorOut)
{
    const QString url = normalizeBaseUrl(baseUrl) + QStringLiteral("/api/v1/auth/login");
    const QJsonObject payload{
        { QStringLiteral("username"), username.trimmed() },
        { QStringLiteral("password"), password }
    };
    const CrowAi::HttpResponse r = CrowAi::LocalHttpClient::postJson(url, payload, 8000);
    if (!r.ok) {
        if (errorOut) *errorOut = jsonErrorDetail(r.body, r.error.isEmpty() ? QStringLiteral("Sign in failed.") : r.error);
        return false;
    }
    const QJsonObject obj = QJsonDocument::fromJson(r.body).object();
    const QJsonObject u = obj.value(QStringLiteral("user")).toObject();
    if (outSession) {
        outSession->token = obj.value(QStringLiteral("token")).toString();
        outSession->username = u.value(QStringLiteral("username")).toString();
        outSession->displayName = u.value(QStringLiteral("displayName")).toString();
    }
    return true;
}

bool CrowStoreClient::publishPack(
    const QString &baseUrl,
    const StoreAuthSession &session,
    const QString &crowPackPath,
    const QString &category,
    const QString &license,
    const QString &tags,
    QString *errorOut)
{
    if (!session.isValid()) {
        if (errorOut) *errorOut = QStringLiteral("Sign in to the Crow Asset Store before publishing.");
        return false;
    }
    QFile f(crowPackPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Cannot read .crowpack file: %1").arg(crowPackPath);
        return false;
    }
    const QByteArray fileBytes = f.readAll();
    f.close();

    const QString boundary = QStringLiteral("----CrowStoreBoundary%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(12));
    QByteArray mp;
    auto addField = [&](const QByteArray &name, const QString &val) {
        mp.append("--" + boundary.toLatin1() + "\r\n");
        mp.append("Content-Disposition: form-data; name=\"" + name + "\"\r\n\r\n");
        mp.append(val.toUtf8() + "\r\n");
    };
    addField("category", category);
    addField("license", license);
    addField("tags", tags);

    mp.append("--" + boundary.toLatin1() + "\r\n");
    mp.append("Content-Disposition: form-data; name=\"file\"; filename=\"" + QFileInfo(crowPackPath).fileName().toUtf8() + "\"\r\n");
    mp.append("Content-Type: application/octet-stream\r\n\r\n");
    mp.append(fileBytes);
    mp.append("\r\n--" + boundary.toLatin1() + "--\r\n");

    const QString url = normalizeBaseUrl(baseUrl) + QStringLiteral("/api/v1/assets");
    const QString authHdr = QStringLiteral("Authorization: Bearer %1\r\n").arg(session.token);
    const CrowAi::HttpResponse r = CrowAi::LocalHttpClient::postRawWithHeaders(
        url, mp, QStringLiteral("multipart/form-data; boundary=") + boundary, authHdr, 120000);
    if (!r.ok) {
        if (errorOut) *errorOut = jsonErrorDetail(r.body, r.error.isEmpty() ? QStringLiteral("Upload failed.") : r.error);
        return false;
    }
    return true;
}

bool CrowStoreClient::submitReview(
    const QString &baseUrl,
    const StoreAuthSession &session,
    const QString &packId,
    int rating,
    const QString &comment,
    QString *errorOut)
{
    if (!session.isValid()) {
        if (errorOut) *errorOut = QStringLiteral("Sign in to rate or review packs.");
        return false;
    }
    const QString url = normalizeBaseUrl(baseUrl) + QStringLiteral("/api/v1/assets/%1/reviews").arg(packId);
    const QJsonObject payload{
        { QStringLiteral("rating"), qBound(1, rating, 5) },
        { QStringLiteral("comment"), comment.trimmed() }
    };
    const QString authHdr = QStringLiteral("Authorization: Bearer %1\r\n").arg(session.token);
    const CrowAi::HttpResponse r = CrowAi::LocalHttpClient::postJsonWithHeaders(url, payload, authHdr, 8000);
    if (!r.ok) {
        if (errorOut) *errorOut = jsonErrorDetail(r.body, r.error.isEmpty() ? QStringLiteral("Review failed.") : r.error);
        return false;
    }
    return true;
}
