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
 * Used exclusively by local AI adapters (Ollama, llama.cpp, ComfyUI, and
 * 1-click local ONNX weight download). */
class LocalHttpClient
{
public:
    static HttpResponse get(const QString &url, int timeoutMs = 4000);
    static HttpResponse postJson(const QString &url, const QJsonObject &payload, int timeoutMs = 45000);
    static HttpResponse postRaw(
        const QString &url,
        const QByteArray &body,
        const QString &contentTypeHeader,
        int timeoutMs = 45000);
    static bool downloadFile(
        const QString &url,
        const QString &destPath,
        QString *errorOut = nullptr,
        int timeoutMs = 120000);
};

} // namespace CrowAi
