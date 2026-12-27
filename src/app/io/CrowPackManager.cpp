#include "CrowPackManager.h"
#include "ZipWriter.h"
#include "../../render3d/WicImageCodec.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>

namespace
{

bool isSafeRelativeAssetPath(const QString &relPath)
{
    if (relPath.isEmpty() || relPath.startsWith(QLatin1Char('/')) || relPath.startsWith(QLatin1Char('\\'))) {
        return false;
    }
    if (relPath.contains(QLatin1String("..")) || relPath.contains(QLatin1Char(':'))) {
        return false;
    }
    const QString norm = QDir::cleanPath(relPath);
    if (norm.isEmpty() || norm == QLatin1String(".") || norm.startsWith(QLatin1String("../"))
        || QFileInfo(norm).isAbsolute()) {
        return false;
    }
    return true;
}

QString sha256Hex(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QString inferAssetCategory(const QString &relPath)
{
    const QString low = relPath.toLower();
    if (low.endsWith(QLatin1String(".crowchar")) || low.endsWith(QLatin1String(".vrm"))) return QStringLiteral("character");
    if (low.endsWith(QLatin1String(".vrma"))) return QStringLiteral("pose");
    if (low.endsWith(QLatin1String(".glb"))) return QStringLiteral("prop");
    if (low.contains(QLatin1String("style"))) return QStringLiteral("stylepack");
    if (low.contains(QLatin1String("tone"))) return QStringLiteral("tone");
    if (low.contains(QLatin1String("stage")) || low.contains(QLatin1String("set"))) return QStringLiteral("stageset");
    return QStringLiteral("asset");
}

} // namespace

QString CrowPackManager::computeManifestDigest(const CrowPackManifest &manifest)
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    auto feed = [&](const QString &s) {
        const QByteArray u = s.toUtf8();
        h.addData(u);
        h.addData(QByteArrayView("\n", 1));
    };
    feed(QStringLiteral("crowpack/1"));
    feed(manifest.packId);
    feed(manifest.name);
    feed(manifest.author);
    feed(manifest.version);
    feed(manifest.description);
    feed(QString::number(manifest.minSchemaVersion));
    feed(QString::number(manifest.maxSchemaVersion));
    feed(manifest.aiProvenanceTag);
    feed(manifest.createdUtc);

    QList<CrowPackAssetEntry> sorted = manifest.assets;
    std::sort(sorted.begin(), sorted.end(), [](const CrowPackAssetEntry &a, const CrowPackAssetEntry &b) {
        return a.relativePath < b.relativePath;
    });
    for (const CrowPackAssetEntry &e : sorted) {
        feed(e.relativePath + QLatin1Char('|') + e.category + QLatin1Char('|') + e.sha256 + QLatin1Char('|') + QString::number(e.byteSize));
    }
    return QString::fromLatin1(h.result().toHex());
}

bool CrowPackManager::createPack(
    const QString &outCrowPackPath,
    const CrowPackManifest &manifestIn,
    const QMap<QString, QByteArray> &assetPayloads,
    const QImage &previewThumbnail,
    QString *errorOut)
{
    if (manifestIn.packId.trimmed().isEmpty() || manifestIn.name.trimmed().isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack requires non-empty packId and name.");
        return false;
    }
    if (assetPayloads.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack requires at least one asset payload.");
        return false;
    }

    CrowPackManifest m = manifestIn;
    if (m.createdUtc.isEmpty()) {
        m.createdUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    }
    m.assets.clear();

    ZipWriter zip;
    for (auto it = assetPayloads.cbegin(); it != assetPayloads.cend(); ++it) {
        const QString rel = QString(it.key()).replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (!isSafeRelativeAssetPath(rel) || rel == QLatin1String("manifest.json")) {
            if (errorOut) *errorOut = QStringLiteral("Invalid CrowPack asset path: %1").arg(rel);
            return false;
        }
        CrowPackAssetEntry ent;
        ent.relativePath = rel;
        ent.category = inferAssetCategory(rel);
        ent.sha256 = sha256Hex(it.value());
        ent.byteSize = it.value().size();
        m.assets.append(ent);
        zip.addEntry(rel, it.value(), false);
    }

    if (!previewThumbnail.isNull()) {
        QByteArray pngBytes;
        if (Render3D::WicImageCodec::encodePng(previewThumbnail, &pngBytes) && !pngBytes.isEmpty()) {
            CrowPackAssetEntry prevEnt;
            prevEnt.relativePath = QStringLiteral("preview.png");
            prevEnt.category = QStringLiteral("preview");
            prevEnt.sha256 = sha256Hex(pngBytes);
            prevEnt.byteSize = pngBytes.size();
            m.assets.append(prevEnt);
            zip.addEntry(QStringLiteral("preview.png"), pngBytes, true);
        }
    }

    m.manifestDigestSha256 = computeManifestDigest(m);

    QJsonObject root;
    root[QStringLiteral("schema")] = QStringLiteral("crowpack/1");
    root[QStringLiteral("packId")] = m.packId;
    root[QStringLiteral("name")] = m.name;
    root[QStringLiteral("author")] = m.author;
    root[QStringLiteral("version")] = m.version;
    root[QStringLiteral("description")] = m.description;
    root[QStringLiteral("minSchemaVersion")] = m.minSchemaVersion;
    root[QStringLiteral("maxSchemaVersion")] = m.maxSchemaVersion;
    root[QStringLiteral("aiProvenanceTag")] = m.aiProvenanceTag;
    root[QStringLiteral("createdUtc")] = m.createdUtc;
    root[QStringLiteral("manifestDigestSha256")] = m.manifestDigestSha256;

    QJsonArray arr;
    for (const CrowPackAssetEntry &e : m.assets) {
        QJsonObject ao;
        ao[QStringLiteral("relativePath")] = e.relativePath;
        ao[QStringLiteral("category")] = e.category;
        ao[QStringLiteral("sha256")] = e.sha256;
        ao[QStringLiteral("byteSize")] = e.byteSize;
        arr.append(ao);
    }
    root[QStringLiteral("assets")] = arr;

    zip.addEntry(QStringLiteral("manifest.json"), QJsonDocument(root).toJson(QJsonDocument::Indented), false);
    return zip.writeToFile(outCrowPackPath, errorOut);
}

bool CrowPackManager::verifyAndInspectPack(
    const QString &crowPackPath,
    CrowPackManifest *outManifest,
    QImage *outPreviewThumbnail,
    QString *errorOut)
{
    const QMap<QString, QByteArray> byPath = ZipWriter::readEntriesFromFile(crowPackPath, nullptr, errorOut);
    if (byPath.isEmpty()) {
        return false;
    }
    if (!byPath.contains(QStringLiteral("manifest.json"))) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack archive missing manifest.json.");
        return false;
    }

    QJsonParseError pe{};
    const QJsonDocument jdoc = QJsonDocument::fromJson(byPath.value(QStringLiteral("manifest.json")), &pe);
    if (pe.error != QJsonParseError::NoError || !jdoc.isObject()) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack manifest.json is malformed.");
        return false;
    }

    const QJsonObject root = jdoc.object();
    if (root.value(QStringLiteral("schema")).toString() != QLatin1String("crowpack/1")) {
        if (errorOut) *errorOut = QStringLiteral("Unsupported CrowPack schema version.");
        return false;
    }

    CrowPackManifest m;
    m.packId = root.value(QStringLiteral("packId")).toString();
    m.name = root.value(QStringLiteral("name")).toString();
    m.author = root.value(QStringLiteral("author")).toString();
    m.version = root.value(QStringLiteral("version")).toString();
    m.description = root.value(QStringLiteral("description")).toString();
    m.minSchemaVersion = root.value(QStringLiteral("minSchemaVersion")).toInt(1);
    m.maxSchemaVersion = root.value(QStringLiteral("maxSchemaVersion")).toInt(2);
    m.aiProvenanceTag = root.value(QStringLiteral("aiProvenanceTag")).toString();
    m.createdUtc = root.value(QStringLiteral("createdUtc")).toString();
    m.manifestDigestSha256 = root.value(QStringLiteral("manifestDigestSha256")).toString();

    if (m.minSchemaVersion > 2 || m.maxSchemaVersion < 1) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack schema range [%1..%2] incompatible with Studio schema v2.")
            .arg(m.minSchemaVersion).arg(m.maxSchemaVersion);
        return false;
    }

    const QJsonArray arr = root.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject ao = v.toObject();
        CrowPackAssetEntry e;
        e.relativePath = ao.value(QStringLiteral("relativePath")).toString();
        e.category = ao.value(QStringLiteral("category")).toString();
        e.sha256 = ao.value(QStringLiteral("sha256")).toString();
        e.byteSize = static_cast<qint64>(ao.value(QStringLiteral("byteSize")).toDouble(0.0));
        if (!isSafeRelativeAssetPath(e.relativePath)) {
            if (errorOut) *errorOut = QStringLiteral("Unsafe path in CrowPack manifest: %1").arg(e.relativePath);
            return false;
        }
        if (!byPath.contains(e.relativePath)) {
            if (errorOut) *errorOut = QStringLiteral("CrowPack missing listed asset: %1").arg(e.relativePath);
            return false;
        }
        const QByteArray &payload = byPath.value(e.relativePath);
        if (payload.size() != e.byteSize || sha256Hex(payload) != e.sha256) {
            if (errorOut) *errorOut = QStringLiteral("CrowPack SHA-256 mismatch (tampered or corrupted asset): %1").arg(e.relativePath);
            return false;
        }
        m.assets.append(e);
    }

    const QString expectedDigest = computeManifestDigest(m);
    if (expectedDigest != m.manifestDigestSha256) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack manifest digest verification failed (tampered metadata).");
        return false;
    }

    if (outPreviewThumbnail && byPath.contains(QStringLiteral("preview.png"))) {
        bool previewListed = false;
        for (const CrowPackAssetEntry &e : m.assets) {
            if (e.relativePath == QLatin1String("preview.png")) {
                previewListed = true;
                break;
            }
        }
        if (previewListed) {
            *outPreviewThumbnail = Render3D::WicImageCodec::loadFromMemory(byPath.value(QStringLiteral("preview.png")));
        }
    }
    if (outManifest) *outManifest = m;
    return true;
}

bool CrowPackManager::installPack(
    const QString &crowPackPath,
    const QString &targetInstallRoot,
    QStringList *outInstalledFiles,
    CrowPackManifest *outManifest,
    QString *errorOut)
{
    QStringList orderedNames;
    const QMap<QString, QByteArray> byPath = ZipWriter::readEntriesFromFile(crowPackPath, &orderedNames, errorOut);
    if (byPath.isEmpty()) {
        return false;
    }

    /* Validate manifest and every asset digest on the single parsed ZIP buffer (no TOCTOU double-read). */
    CrowPackManifest m;
    if (!byPath.contains(QStringLiteral("manifest.json"))) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack missing manifest.json.");
        return false;
    }
    QJsonParseError jerr;
    const QJsonDocument jdoc = QJsonDocument::fromJson(byPath.value(QStringLiteral("manifest.json")), &jerr);
    if (jerr.error != QJsonParseError::NoError || !jdoc.isObject()) {
        if (errorOut) *errorOut = QStringLiteral("Invalid CrowPack manifest.json: %1").arg(jerr.errorString());
        return false;
    }
    const QJsonObject root = jdoc.object();
    if (root.value(QStringLiteral("schema")).toString() != QLatin1String("crowpack/1")) {
        if (errorOut) *errorOut = QStringLiteral("Unsupported CrowPack schema version.");
        return false;
    }
    m.packId = root.value(QStringLiteral("packId")).toString();
    m.name = root.value(QStringLiteral("name")).toString();
    m.author = root.value(QStringLiteral("author")).toString();
    m.version = root.value(QStringLiteral("version")).toString();
    m.description = root.value(QStringLiteral("description")).toString();
    m.minSchemaVersion = root.value(QStringLiteral("minSchemaVersion")).toInt(1);
    m.maxSchemaVersion = root.value(QStringLiteral("maxSchemaVersion")).toInt(2);
    m.aiProvenanceTag = root.value(QStringLiteral("aiProvenanceTag")).toString();
    m.manifestDigestSha256 = root.value(QStringLiteral("manifestDigestSha256")).toString();
    m.createdUtc = root.value(QStringLiteral("createdUtc")).toString();
    if (m.minSchemaVersion > 2 || m.maxSchemaVersion < 1) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack schema range [%1..%2] incompatible with Studio schema v2.")
            .arg(m.minSchemaVersion).arg(m.maxSchemaVersion);
        return false;
    }

    const QJsonArray assetsArr = root.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue &av : assetsArr) {
        const QJsonObject ao = av.toObject();
        CrowPackAssetEntry e;
        e.relativePath = ao.value(QStringLiteral("relativePath")).toString();
        e.category = ao.value(QStringLiteral("category")).toString();
        e.sha256 = ao.value(QStringLiteral("sha256")).toString();
        e.byteSize = static_cast<qint64>(ao.value(QStringLiteral("byteSize")).toDouble(0.0));
        if (!isSafeRelativeAssetPath(e.relativePath)) {
            if (errorOut) *errorOut = QStringLiteral("Unsafe path in CrowPack manifest: %1").arg(e.relativePath);
            return false;
        }
        if (!byPath.contains(e.relativePath)) {
            if (errorOut) *errorOut = QStringLiteral("CrowPack missing listed asset: %1").arg(e.relativePath);
            return false;
        }
        const QByteArray &payload = byPath.value(e.relativePath);
        if (payload.size() != e.byteSize || sha256Hex(payload) != e.sha256) {
            if (errorOut) *errorOut = QStringLiteral("CrowPack SHA-256 mismatch (tampered or corrupted asset): %1").arg(e.relativePath);
            return false;
        }
        m.assets.append(e);
    }
    if (computeManifestDigest(m) != m.manifestDigestSha256) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack manifest digest verification failed (tampered metadata).");
        return false;
    }

    QString safeId = m.packId;
    safeId.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")), QStringLiteral("_"));
    while (safeId.startsWith(QLatin1Char('.'))) safeId.remove(0, 1);
    if (safeId.isEmpty() || safeId == QLatin1String(".") || safeId == QLatin1String("..")) {
        if (errorOut) *errorOut = QStringLiteral("Invalid CrowPack packId.");
        return false;
    }

    QDir rootDir(targetInstallRoot);
    if (!rootDir.mkpath(QStringLiteral("."))) {
        if (errorOut) *errorOut = QStringLiteral("Failed to create CrowPack install root directory.");
        return false;
    }
    const QString canonicalRoot = QFileInfo(rootDir.absolutePath()).canonicalFilePath();
    if (canonicalRoot.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Failed to resolve canonical CrowPack install root.");
        return false;
    }

    const QDir packDir(QDir(canonicalRoot).filePath(safeId));
    if (!packDir.mkpath(QStringLiteral("."))) {
        if (errorOut) *errorOut = QStringLiteral("Failed to create CrowPack install directory.");
        return false;
    }
    const QString canonicalPack = QFileInfo(packDir.absolutePath()).canonicalFilePath();
    const QString rootPrefix = canonicalRoot.endsWith(QLatin1Char('/')) ? canonicalRoot : (canonicalRoot + QLatin1Char('/'));
    if (canonicalPack.isEmpty() || !canonicalPack.startsWith(rootPrefix, Qt::CaseInsensitive)) {
        if (errorOut) *errorOut = QStringLiteral("CrowPack install path escaped target root.");
        return false;
    }
    const QString packPrefix = canonicalPack.endsWith(QLatin1Char('/')) ? canonicalPack : (canonicalPack + QLatin1Char('/'));

    QStringList installed;
    for (const CrowPackAssetEntry &e : m.assets) {
        const QString fullDest = QDir::cleanPath(packDir.filePath(e.relativePath));
        const QString destAbs = QFileInfo(fullDest).absoluteFilePath();
        if (!destAbs.startsWith(packPrefix, Qt::CaseInsensitive)) {
            if (errorOut) *errorOut = QStringLiteral("Unsafe CrowPack asset destination: %1").arg(e.relativePath);
            return false;
        }
        QDir().mkpath(QFileInfo(destAbs).absolutePath());
        QSaveFile sf(destAbs);
        if (!sf.open(QIODevice::WriteOnly) || sf.write(byPath.value(e.relativePath)) != byPath.value(e.relativePath).size() || !sf.commit()) {
            if (errorOut) *errorOut = QStringLiteral("Failed writing installed CrowPack asset: %1").arg(destAbs);
            return false;
        }
        installed.append(destAbs);
    }
    {
        const QString manifestDest = packDir.filePath(QStringLiteral("manifest.json"));
        const QByteArray manifestBytes = byPath.value(QStringLiteral("manifest.json"));
        QSaveFile mf(manifestDest);
        if (!mf.open(QIODevice::WriteOnly) || mf.write(manifestBytes) != manifestBytes.size() || !mf.commit()) {
            if (errorOut) *errorOut = QStringLiteral("Failed writing CrowPack manifest.json.");
            return false;
        }
    }

    if (outInstalledFiles) *outInstalledFiles = installed;
    if (outManifest) *outManifest = m;
    return true;
}
