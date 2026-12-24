#include "LocalHttpClient.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QUrl>

#include <vector>

namespace CrowAi
{
namespace
{

struct WinHttpHandle
{
    HINTERNET h = nullptr;
    WinHttpHandle() = default;
    explicit WinHttpHandle(HINTERNET handle) : h(handle) {}
    ~WinHttpHandle()
    {
        if (h) {
            WinHttpCloseHandle(h);
        }
    }
    WinHttpHandle(const WinHttpHandle &) = delete;
    WinHttpHandle &operator=(const WinHttpHandle &) = delete;
};

HttpResponse executeRequest(
    const QString &method,
    const QString &urlStr,
    const QByteArray &body,
    const QString &headers,
    int timeoutMs,
    QFile *streamOutFile = nullptr)
{
    HttpResponse res;
    const QUrl url(urlStr);
    if (!url.isValid() || url.host().isEmpty()) {
        res.error = QStringLiteral("Invalid URL: %1").arg(urlStr);
        return res;
    }

    const bool isHttps = (url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0);
    const bool isHttp = (url.scheme().compare(QLatin1String("http"), Qt::CaseInsensitive) == 0);
    if (!isHttps && !isHttp) {
        res.error = QStringLiteral("Unsupported URL scheme: %1").arg(url.scheme());
        return res;
    }

    const INTERNET_PORT port = static_cast<INTERNET_PORT>(url.port(isHttps ? 443 : 80));
    QString pathAndQuery = url.path(QUrl::FullyEncoded);
    if (pathAndQuery.isEmpty()) {
        pathAndQuery = QStringLiteral("/");
    }
    if (url.hasQuery()) {
        pathAndQuery += QLatin1Char('?') + url.query(QUrl::FullyEncoded);
    }

    WinHttpHandle hSession(WinHttpOpen(
        L"CrowStudio/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0));
    if (!hSession.h) {
        res.error = QStringLiteral("WinHttpOpen failed (%1)").arg(GetLastError());
        return res;
    }

    WinHttpSetTimeouts(hSession.h, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    const std::wstring wHost = url.host().toStdWString();
    WinHttpHandle hConnect(WinHttpConnect(hSession.h, wHost.c_str(), port, 0));
    if (!hConnect.h) {
        res.error = QStringLiteral("WinHttpConnect failed (%1)").arg(GetLastError());
        return res;
    }

    const std::wstring wMethod = method.toStdWString();
    const std::wstring wPath = pathAndQuery.toStdWString();
    const DWORD flags = isHttps ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle hRequest(WinHttpOpenRequest(
        hConnect.h,
        wMethod.c_str(),
        wPath.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        flags));
    if (!hRequest.h) {
        res.error = QStringLiteral("WinHttpOpenRequest failed (%1)").arg(GetLastError());
        return res;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    const std::wstring wHeaders = headers.toStdWString();
    const LPCWSTR hdrPtr = wHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : wHeaders.c_str();
    const DWORD hdrLen = wHeaders.empty() ? 0 : static_cast<DWORD>(wHeaders.size());
    LPVOID bodyPtr = body.isEmpty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char *>(body.constData());
    const DWORD bodyLen = static_cast<DWORD>(body.size());

    if (!WinHttpSendRequest(hRequest.h, hdrPtr, hdrLen, bodyPtr, bodyLen, bodyLen, 0)) {
        res.error = QStringLiteral("WinHttpSendRequest failed (%1)").arg(GetLastError());
        return res;
    }
    if (!WinHttpReceiveResponse(hRequest.h, nullptr)) {
        res.error = QStringLiteral("WinHttpReceiveResponse failed (%1)").arg(GetLastError());
        return res;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(
        hRequest.h,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,
        &statusCode,
        &statusSize,
        WINHTTP_NO_HEADER_INDEX);
    res.statusCode = static_cast<int>(statusCode);

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest.h, &avail)) {
            res.error = QStringLiteral("WinHttpQueryDataAvailable failed (%1)").arg(GetLastError());
            return res;
        }
        if (avail == 0) {
            break;
        }
        std::vector<char> buf(avail);
        DWORD downloaded = 0;
        if (!WinHttpReadData(hRequest.h, buf.data(), avail, &downloaded)) {
            res.error = QStringLiteral("WinHttpReadData failed (%1)").arg(GetLastError());
            return res;
        }
        if (downloaded > 0) {
            if (streamOutFile) {
                if (streamOutFile->write(buf.data(), static_cast<qint64>(downloaded)) != static_cast<qint64>(downloaded)) {
                    res.error = QStringLiteral("Disk write error while downloading.");
                    return res;
                }
            } else {
                res.body.append(buf.data(), static_cast<qsizetype>(downloaded));
            }
        }
    }

    res.ok = (res.statusCode >= 200 && res.statusCode < 300);
    if (!res.ok && res.error.isEmpty()) {
        res.error = QStringLiteral("HTTP %1").arg(res.statusCode);
    }
    return res;
}

} // namespace

HttpResponse LocalHttpClient::get(const QString &url, int timeoutMs)
{
    return executeRequest(QStringLiteral("GET"), url, QByteArray(), QString(), timeoutMs);
}

HttpResponse LocalHttpClient::postJson(const QString &url, const QJsonObject &payload, int timeoutMs)
{
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    return executeRequest(
        QStringLiteral("POST"),
        url,
        bytes,
        QStringLiteral("Content-Type: application/json\r\n"),
        timeoutMs);
}

HttpResponse LocalHttpClient::postRaw(
    const QString &url,
    const QByteArray &body,
    const QString &contentTypeHeader,
    int timeoutMs)
{
    const QString hdr = QStringLiteral("Content-Type: %1\r\n").arg(contentTypeHeader);
    return executeRequest(QStringLiteral("POST"), url, body, hdr, timeoutMs);
}

bool LocalHttpClient::downloadFile(
    const QString &url,
    const QString &destPath,
    QString *errorOut,
    int timeoutMs)
{
    const QFileInfo fi(destPath);
    if (!fi.absolutePath().isEmpty()) {
        QDir().mkpath(fi.absolutePath());
    }
    const QString tmpPath = destPath + QStringLiteral(".part");
    QFile f(tmpPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = QStringLiteral("Cannot open destination file: %1").arg(tmpPath);
        return false;
    }
    const HttpResponse r = executeRequest(QStringLiteral("GET"), url, QByteArray(), QString(), timeoutMs, &f);
    f.close();
    if (!r.ok) {
        QFile::remove(tmpPath);
        if (errorOut) *errorOut = r.error;
        return false;
    }
    QFile::remove(destPath);
    if (!QFile::rename(tmpPath, destPath)) {
        QFile::remove(tmpPath);
        if (errorOut) *errorOut = QStringLiteral("Failed to move downloaded file to %1").arg(destPath);
        return false;
    }
    return true;
}

} // namespace CrowAi
