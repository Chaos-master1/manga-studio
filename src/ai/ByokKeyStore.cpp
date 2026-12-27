#include "ByokKeyStore.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dpapi.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>
#include <QStandardPaths>

namespace CrowAi
{
namespace
{

QMutex g_byokStoreMutex;

struct ScopedLocalFree
{
    BYTE *ptr = nullptr;
    DWORD len = 0;
    bool zeroOnFree = false;
    ~ScopedLocalFree()
    {
        if (ptr) {
            if (zeroOnFree && len > 0) SecureZeroMemory(ptr, len);
            LocalFree(ptr);
        }
    }
};

QString resolvedPath(const QString &overridePath)
{
    return overridePath.trimmed().isEmpty() ? ByokKeyStore::defaultStorePath() : overridePath;
}

bool loadRootObjectChecked(const QString &path, QJsonObject &outRoot, QString *errorOut)
{
    outRoot = QJsonObject{};
    QFile f(path);
    if (!f.exists()) {
        return true;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to read BYOK key store: %1").arg(path);
        return false;
    }
    const QByteArray raw = f.readAll();
    f.close();
    if (raw.trimmed().isEmpty()) {
        return true;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) *errorOut = QStringLiteral("BYOK key store is corrupt; refusing to overwrite: %1").arg(path);
        return false;
    }
    outRoot = doc.object();
    return true;
}

QJsonObject loadRootObject(const QString &path)
{
    QJsonObject out;
    loadRootObjectChecked(path, out, nullptr);
    return out;
}

bool writeRootObject(const QString &path, const QJsonObject &root, QString *errorOut)
{
    const QFileInfo fi(path);
    if (!fi.absolutePath().isEmpty()) {
        QDir().mkpath(fi.absolutePath());
    }
    QSaveFile f(path);
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (!f.open(QIODevice::WriteOnly)
        || f.write(bytes) != bytes.size()
        || !f.commit()) {
        if (errorOut) *errorOut = QStringLiteral("Failed to atomically write BYOK key store: %1").arg(path);
        return false;
    }
    return true;
}

} // namespace

QString ByokKeyStore::defaultStorePath()
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(appData).filePath(QStringLiteral("byok_keys.dpapi.json"));
}

bool ByokKeyStore::protectBytes(const QByteArray &plaintext, QByteArray &outCiphertext, QString *errorOut)
{
    outCiphertext.clear();
    if (plaintext.isEmpty()) {
        return true;
    }
    DATA_BLOB inBlob = {};
    inBlob.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(plaintext.constData()));
    inBlob.cbData = static_cast<DWORD>(plaintext.size());

    DATA_BLOB outBlob = {};
    if (!CryptProtectData(&inBlob, L"CrowStudioBYOK", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        if (errorOut) *errorOut = QStringLiteral("CryptProtectData failed (%1)").arg(GetLastError());
        return false;
    }
    ScopedLocalFree guard{outBlob.pbData, outBlob.cbData, false};
    outCiphertext = QByteArray(reinterpret_cast<const char *>(outBlob.pbData), static_cast<qsizetype>(outBlob.cbData));
    return true;
}

bool ByokKeyStore::unprotectBytes(const QByteArray &ciphertext, QByteArray &outPlaintext, QString *errorOut)
{
    outPlaintext.clear();
    if (ciphertext.isEmpty()) {
        return true;
    }
    DATA_BLOB inBlob = {};
    inBlob.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(ciphertext.constData()));
    inBlob.cbData = static_cast<DWORD>(ciphertext.size());

    DATA_BLOB outBlob = {};
    if (!CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        if (errorOut) *errorOut = QStringLiteral("CryptUnprotectData failed (%1)").arg(GetLastError());
        return false;
    }
    ScopedLocalFree guard{outBlob.pbData, outBlob.cbData, true};
    outPlaintext = QByteArray(reinterpret_cast<const char *>(outBlob.pbData), static_cast<qsizetype>(outBlob.cbData));
    return true;
}

bool ByokKeyStore::saveKey(
    const QString &providerId,
    const QString &apiKey,
    const QString &storePathOverride,
    QString *errorOut)
{
    const QString pid = providerId.trimmed().toLower();
    if (pid.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Provider ID must not be empty.");
        return false;
    }
    QMutexLocker locker(&g_byokStoreMutex);
    const QString path = resolvedPath(storePathOverride);
    QJsonObject root;
    if (!loadRootObjectChecked(path, root, errorOut)) {
        return false;
    }
    root.insert(QStringLiteral("schema"), QStringLiteral("crow-byok-dpapi/1"));
    QJsonObject keys = root.value(QStringLiteral("keys")).toObject();

    if (apiKey.trimmed().isEmpty()) {
        keys.remove(pid);
    } else {
        QByteArray cipher;
        if (!protectBytes(apiKey.trimmed().toUtf8(), cipher, errorOut)) {
            return false;
        }
        keys.insert(pid, QString::fromLatin1(cipher.toBase64()));
    }
    root.insert(QStringLiteral("keys"), keys);
    return writeRootObject(path, root, errorOut);
}

QString ByokKeyStore::loadKey(
    const QString &providerId,
    const QString &storePathOverride,
    QString *errorOut)
{
    const QString pid = providerId.trimmed().toLower();
    if (pid.isEmpty()) return {};
    QMutexLocker locker(&g_byokStoreMutex);
    const QJsonObject root = loadRootObject(resolvedPath(storePathOverride));
    const QJsonObject keys = root.value(QStringLiteral("keys")).toObject();
    const QString b64 = keys.value(pid).toString();
    if (b64.isEmpty()) return {};
    const QByteArray cipher = QByteArray::fromBase64(b64.toLatin1());
    QByteArray plain;
    if (!unprotectBytes(cipher, plain, errorOut)) {
        return {};
    }
    const QString result = QString::fromUtf8(plain);
    if (!plain.isEmpty()) {
        SecureZeroMemory(plain.data(), static_cast<size_t>(plain.size()));
    }
    return result;
}

bool ByokKeyStore::hasKey(const QString &providerId, const QString &storePathOverride)
{
    const QString pid = providerId.trimmed().toLower();
    if (pid.isEmpty()) return false;
    QMutexLocker locker(&g_byokStoreMutex);
    const QJsonObject root = loadRootObject(resolvedPath(storePathOverride));
    const QJsonObject keys = root.value(QStringLiteral("keys")).toObject();
    return !keys.value(pid).toString().isEmpty();
}

bool ByokKeyStore::removeKey(const QString &providerId, const QString &storePathOverride)
{
    return saveKey(providerId, QString(), storePathOverride, nullptr);
}

QStringList ByokKeyStore::configuredProviders(const QString &storePathOverride)
{
    QMutexLocker locker(&g_byokStoreMutex);
    const QJsonObject root = loadRootObject(resolvedPath(storePathOverride));
    return root.value(QStringLiteral("keys")).toObject().keys();
}

QString ByokKeyStore::maskedPreview(const QString &apiKey)
{
    const QString k = apiKey.trimmed();
    if (k.size() <= 6) {
        return k.isEmpty() ? QStringLiteral("(not set)") : QStringLiteral("****");
    }
    return k.left(3) + QStringLiteral("…") + k.right(4);
}

} // namespace CrowAi
