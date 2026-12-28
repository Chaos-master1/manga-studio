#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace CrowAi
{

struct HttpResponse
{
    bool ok = false;
    int statusCode = 0;
    QByteArray body;
    QString error;
};

/* Zero-dependency native Windows HTTP/HTTPS client backed by winhttp.lib.
 * Enforces localhost proxy bypass (127.0.0.1 / localhost / ::1) and blocks
 * unsafe cross-host redirects whenever custom auth headers are present. */
class LocalHttpClient
{
public:
    static bool isLoopbackHost(const QString &host);
    static HttpResponse get(const QString &url, int timeoutMs = 4000);
    static HttpResponse getWithHeaders(const QString &url, const QString &extraHeaders, int timeoutMs = 4000);
    static HttpResponse postJson(const QString &url, const QJsonObject &payload, int timeoutMs = 45000);
    static HttpResponse postJsonWithHeaders(
        const QString &url,
        const QJsonObject &payload,
        const QString &extraHeaders,
        int timeoutMs = 45000);
    static HttpResponse postRaw(
        const QString &url,
        const QByteArray &body,
        const QString &contentTypeHeader,
        int timeoutMs = 45000);
    static HttpResponse postRawWithHeaders(
        const QString &url,
        const QByteArray &body,
        const QString &contentTypeHeader,
        const QString &extraHeaders,
        int timeoutMs = 45000);
    static bool downloadFile(
        const QString &url,
        const QString &destPath,
        QString *errorOut = nullptr,
        int timeoutMs = 120000);
};

} // namespace CrowAi
