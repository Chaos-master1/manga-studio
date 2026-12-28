#include "LocalHttpClient.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QUrl>
#include <QUuid>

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

bool ensureWinsockInitialized()
{
    // Intentionally never call WSACleanup() during static teardown so detached
    // worker threads exiting near process shutdown cannot race with Winsock teardown.
    static const bool kReady = []() {
        WSADATA wsa = {};
        return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    }();
    return kReady;
}

bool isLoopbackPortReachable(const QString &host, INTERNET_PORT port, int timeoutMs)
{
    if (!ensureWinsockInitialized()) {
        return true; // Fall back to WinHTTP if Winsock could not initialize.
    }

    QString cleanHost = host.trimmed();
    if (cleanHost.startsWith(QLatin1Char('[')) && cleanHost.endsWith(QLatin1Char(']'))) {
        cleanHost = cleanHost.mid(1, cleanHost.size() - 2);
    }

    const QByteArray hostUtf8 = cleanHost.toUtf8();
    const QByteArray portUtf8 = QByteArray::number(static_cast<unsigned int>(port));

    addrinfo hints = {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    addrinfo *result = nullptr;
    if (getaddrinfo(hostUtf8.constData(), portUtf8.constData(), &hints, &result) != 0 || !result) {
        return false;
    }

    std::vector<WSAPOLLFD> pfds;
    auto closeAll = [&pfds]() {
        for (WSAPOLLFD &pfd : pfds) {
            if (pfd.fd != INVALID_SOCKET) {
                closesocket(pfd.fd);
                pfd.fd = INVALID_SOCKET;
            }
        }
        pfds.clear();
    };

    for (addrinfo *ai = result; ai != nullptr; ai = ai->ai_next) {
        SOCKET s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == INVALID_SOCKET) {
            continue;
        }
        u_long nonBlocking = 1;
        if (ioctlsocket(s, FIONBIO, &nonBlocking) != 0) {
            closesocket(s);
            continue;
        }
        const int rc = ::connect(s, ai->ai_addr, static_cast<int>(ai->ai_addrlen));
        if (rc == 0) {
            closesocket(s);
            freeaddrinfo(result);
            closeAll();
            return true;
        }
        const int wsaErr = WSAGetLastError();
        if (wsaErr == WSAEWOULDBLOCK || wsaErr == WSAEINPROGRESS) {
            WSAPOLLFD pfd = {};
            pfd.fd = s;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            pfds.push_back(pfd);
        } else {
            closesocket(s);
        }
    }
    freeaddrinfo(result);

    if (pfds.empty()) {
        return false;
    }

    const int budgetMs = qBound(50, timeoutMs, 200);
    QElapsedTimer timer;
    timer.start();
    while (!pfds.empty()) {
        const qint64 rem = static_cast<qint64>(budgetMs) - timer.elapsed();
        if (rem <= 0) {
            break;
        }
        const int pollRc = WSAPoll(pfds.data(), static_cast<ULONG>(pfds.size()), static_cast<INT>(rem));
        if (pollRc <= 0) {
            break;
        }
        for (size_t i = 0; i < pfds.size();) {
            WSAPOLLFD &pfd = pfds[i];
            if (pfd.revents == 0) {
                ++i;
                continue;
            }
            if ((pfd.revents & POLLOUT) && !(pfd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                int soErr = 0;
                int soErrLen = sizeof(soErr);
                if (getsockopt(pfd.fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&soErr), &soErrLen) == 0
                    && soErr == 0) {
                    closeAll();
                    return true;
                }
            }
            closesocket(pfd.fd);
            pfd.fd = INVALID_SOCKET;
            pfds.erase(pfds.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }

    closeAll();
    return false;
}

HttpResponse executeRequest(
    const QString &method,
    const QString &urlStr,
    const QByteArray &body,
    const QString &headers,
    int timeoutMs,
    QFile *streamOutFile = nullptr,
    bool allowCrossHostRedirects = false)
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

    /* Security & reliability: bypass system/corporate HTTP proxies for loopback hosts
     * (Ollama, llama.cpp, ComfyUI, local test servers). */
    const bool loopback = LocalHttpClient::isLoopbackHost(url.host());
    if (loopback && timeoutMs > 0 && timeoutMs <= 2000) {
        const int connectBudgetMs = qBound(50, qMin(timeoutMs, 120), 120);
        if (!isLoopbackPortReachable(url.host(), port, connectBudgetMs)) {
            res.error = QStringLiteral("Local loopback service unreachable on %1:%2 (fast probe %3 ms).")
                .arg(url.host())
                .arg(port)
                .arg(connectBudgetMs);
            return res;
        }
    }
    const DWORD accessType = loopback ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY;

    WinHttpHandle hSession(WinHttpOpen(
        L"CrowStudio/1.0",
        accessType,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0));
    if (!hSession.h) {
        res.error = QStringLiteral("WinHttpOpen failed (%1)").arg(GetLastError());
        return res;
    }

    WinHttpSetTimeouts(hSession.h, timeoutMs, timeoutMs, timeoutMs, timeoutMs);
    if (loopback) {
        DWORD connectRetries = 0;
        WinHttpSetOption(hSession.h, WINHTTP_OPTION_CONNECT_RETRIES, &connectRetries, sizeof(connectRetries));
    }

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

    /* Never leak Authorization / x-api-key / x-goog-api-key headers across redirects; only allow redirects
     * for unauthenticated static model weight downloads, and even then block HTTPS->HTTP downgrade. */
    const bool hasSensitiveHeaders = headers.contains(QLatin1String("Authorization:"), Qt::CaseInsensitive)
        || headers.contains(QLatin1String("x-api-key:"), Qt::CaseInsensitive)
        || headers.contains(QLatin1String("x-goog-api-key:"), Qt::CaseInsensitive)
        || headers.contains(QLatin1String("x-key:"), Qt::CaseInsensitive);
    DWORD redirectPolicy = (allowCrossHostRedirects && !hasSensitiveHeaders)
        ? WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP
        : WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(hRequest.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    QString sanitizedHeaders = headers;
    if (!sanitizedHeaders.isEmpty()) {
        const QStringList lines = sanitizedHeaders.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QString clean;
        for (const QString &ln : lines) {
            QString t = ln;
            t.remove(QLatin1Char('\r'));
            if (!t.trimmed().isEmpty() && t.indexOf(QLatin1Char(':')) > 0) {
                clean += t + QStringLiteral("\r\n");
            }
        }
        sanitizedHeaders = clean;
    }

    std::wstring wHeaders = sanitizedHeaders.toStdWString();
    const LPCWSTR hdrPtr = wHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : wHeaders.c_str();
    const DWORD hdrLen = wHeaders.empty() ? 0 : static_cast<DWORD>(wHeaders.size());
    LPVOID bodyPtr = body.isEmpty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char *>(body.constData());
    const DWORD bodyLen = static_cast<DWORD>(body.size());

    const BOOL sent = WinHttpSendRequest(hRequest.h, hdrPtr, hdrLen, bodyPtr, bodyLen, bodyLen, 0);
    if (!wHeaders.empty()) {
        SecureZeroMemory(wHeaders.data(), wHeaders.size() * sizeof(wchar_t));
    }
    if (!sent) {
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

    qint64 expectedContentLen = -1;
    wchar_t clBuf[64] = {};
    DWORD clSize = sizeof(clBuf);
    if (WinHttpQueryHeaders(hRequest.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, clBuf, &clSize, WINHTTP_NO_HEADER_INDEX)) {
        bool okLen = false;
        const qint64 parsed = QString::fromWCharArray(clBuf).trimmed().toLongLong(&okLen);
        if (okLen && parsed >= 0) {
            expectedContentLen = parsed;
        }
    }

    constexpr qsizetype kMaxInMemoryBytes = 32 * 1024 * 1024;
    std::vector<char> buf(65536);
    qint64 totalRead = 0;
    QElapsedTimer deadline;
    deadline.start();
    const qint64 maxDurationMs = static_cast<qint64>(qMax(5000, timeoutMs)) * 4;

    for (;;) {
        if (deadline.elapsed() > maxDurationMs) {
            res.error = QStringLiteral("HTTP transfer exceeded deadline (%1 ms).").arg(maxDurationMs);
            return res;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest.h, &avail)) {
            res.error = QStringLiteral("WinHttpQueryDataAvailable failed (%1)").arg(GetLastError());
            return res;
        }
        if (avail == 0) {
            break;
        }
        const DWORD toRead = (avail > buf.size()) ? static_cast<DWORD>(buf.size()) : avail;
        DWORD downloaded = 0;
        if (!WinHttpReadData(hRequest.h, buf.data(), toRead, &downloaded)) {
            res.error = QStringLiteral("WinHttpReadData failed (%1)").arg(GetLastError());
            return res;
        }
        if (downloaded > 0) {
            totalRead += static_cast<qint64>(downloaded);
            if (streamOutFile) {
                if (streamOutFile->write(buf.data(), static_cast<qint64>(downloaded)) != static_cast<qint64>(downloaded)) {
                    res.error = QStringLiteral("Disk write error while downloading.");
                    return res;
                }
            } else {
                if (res.body.size() + static_cast<qsizetype>(downloaded) > kMaxInMemoryBytes) {
                    res.error = QStringLiteral("HTTP response exceeded 32 MB safety limit.");
                    return res;
                }
                res.body.append(buf.data(), static_cast<qsizetype>(downloaded));
            }
        }
    }

    if (expectedContentLen >= 0 && totalRead != expectedContentLen) {
        res.error = QStringLiteral("Truncated HTTP response (%1 of %2 bytes received).").arg(totalRead).arg(expectedContentLen);
        return res;
    }

    res.ok = (res.statusCode >= 200 && res.statusCode < 300);
    if (!res.ok && res.error.isEmpty()) {
        res.error = QStringLiteral("HTTP %1").arg(res.statusCode);
    }
    return res;
}

} // namespace

bool LocalHttpClient::isLoopbackHost(const QString &host)
{
    const QString h = host.trimmed().toLower();
    return h == QLatin1String("localhost")
        || h == QLatin1String("127.0.0.1")
        || h == QLatin1String("::1")
        || h == QLatin1String("[::1]")
        || h.endsWith(QLatin1String(".localhost"));
}

HttpResponse LocalHttpClient::get(const QString &url, int timeoutMs)
{
    return executeRequest(QStringLiteral("GET"), url, QByteArray(), QString(), timeoutMs, nullptr, false);
}

HttpResponse LocalHttpClient::getWithHeaders(const QString &url, const QString &extraHeaders, int timeoutMs)
{
    QString hdrs = extraHeaders;
    if (!hdrs.isEmpty() && !hdrs.endsWith(QLatin1String("\r\n"))) {
        hdrs += QStringLiteral("\r\n");
    }
    return executeRequest(QStringLiteral("GET"), url, QByteArray(), hdrs, timeoutMs, nullptr, false);
}

HttpResponse LocalHttpClient::postJson(const QString &url, const QJsonObject &payload, int timeoutMs)
{
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    return executeRequest(
        QStringLiteral("POST"),
        url,
        bytes,
        QStringLiteral("Content-Type: application/json\r\n"),
        timeoutMs,
        nullptr,
        false);
}

HttpResponse LocalHttpClient::postJsonWithHeaders(
    const QString &url,
    const QJsonObject &payload,
    const QString &extraHeaders,
    int timeoutMs)
{
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    QString hdrs = QStringLiteral("Content-Type: application/json\r\n");
    if (!extraHeaders.isEmpty()) {
        hdrs += extraHeaders;
        if (!hdrs.endsWith(QLatin1String("\r\n"))) {
            hdrs += QStringLiteral("\r\n");
        }
    }
    return executeRequest(QStringLiteral("POST"), url, bytes, hdrs, timeoutMs, nullptr, false);
}

HttpResponse LocalHttpClient::postRaw(
    const QString &url,
    const QByteArray &body,
    const QString &contentTypeHeader,
    int timeoutMs)
{
    return postRawWithHeaders(url, body, contentTypeHeader, QString(), timeoutMs);
}

HttpResponse LocalHttpClient::postRawWithHeaders(
    const QString &url,
    const QByteArray &body,
    const QString &contentTypeHeader,
    const QString &extraHeaders,
    int timeoutMs)
{
    QString cleanCt = contentTypeHeader;
    cleanCt.remove(QLatin1Char('\r'));
    cleanCt.remove(QLatin1Char('\n'));
    QString hdr = QStringLiteral("Content-Type: %1\r\n").arg(cleanCt);
    if (!extraHeaders.isEmpty()) {
        hdr += extraHeaders;
        if (!hdr.endsWith(QLatin1String("\r\n"))) {
            hdr += QStringLiteral("\r\n");
        }
    }
    return executeRequest(QStringLiteral("POST"), url, body, hdr, timeoutMs, nullptr, false);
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
    const QString uniq = QUuid::createUuid().toString(QUuid::Id128).left(12);
    const QString tmpPath = destPath + QStringLiteral(".part.%1.%2").arg(GetCurrentProcessId()).arg(uniq);
    QFile f(tmpPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = QStringLiteral("Cannot open destination file: %1").arg(tmpPath);
        return false;
    }
    const HttpResponse r = executeRequest(QStringLiteral("GET"), url, QByteArray(), QString(), timeoutMs, &f, true);
    const bool flushOk = f.flush() && (f.error() == QFileDevice::NoError);
    const qint64 writtenBytes = f.size();
    f.close();
    if (!r.ok || !flushOk || writtenBytes <= 0) {
        QFile::remove(tmpPath);
        if (errorOut) {
            *errorOut = !r.ok ? r.error
                : (!flushOk ? QStringLiteral("Failed flushing downloaded file.") : QStringLiteral("Downloaded file is empty."));
        }
        return false;
    }
    const std::wstring wTmp = QDir::toNativeSeparators(tmpPath).toStdWString();
    const std::wstring wDst = QDir::toNativeSeparators(destPath).toStdWString();
    if (!MoveFileExW(wTmp.c_str(), wDst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD err = GetLastError();
        QFile::remove(tmpPath);
        if (errorOut) *errorOut = QStringLiteral("Failed moving downloaded file to %1 (win32=%2)").arg(destPath).arg(err);
        return false;
    }
    return true;
}

} // namespace CrowAi
