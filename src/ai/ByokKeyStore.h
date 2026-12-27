#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace CrowAi
{

/* Windows DPAPI-encrypted local API key store for BYOK cloud gateways.
 * Keys are encrypted with CryptProtectData (user-scoped DPAPI) before ever
 * touching disk — plaintext API keys are NEVER written to project files,
 * logs, or settings JSON. */
class ByokKeyStore
{
public:
    static QString defaultStorePath();

    static bool protectBytes(const QByteArray &plaintext, QByteArray &outCiphertext, QString *errorOut = nullptr);
    static bool unprotectBytes(const QByteArray &ciphertext, QByteArray &outPlaintext, QString *errorOut = nullptr);

    static bool saveKey(
        const QString &providerId,
        const QString &apiKey,
        const QString &storePathOverride = QString(),
        QString *errorOut = nullptr);

    static QString loadKey(
        const QString &providerId,
        const QString &storePathOverride = QString(),
        QString *errorOut = nullptr);

    static bool hasKey(const QString &providerId, const QString &storePathOverride = QString());
    static bool removeKey(const QString &providerId, const QString &storePathOverride = QString());
    static QStringList configuredProviders(const QString &storePathOverride = QString());
    static QString maskedPreview(const QString &apiKey);
};

} // namespace CrowAi
