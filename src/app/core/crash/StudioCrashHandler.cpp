#include "StudioCrashHandler.h"

#include "../log/StudioLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>
#include <QtGlobal>

#include <atomic>
#include <cstdio>
#include <ctime>

#ifdef Q_OS_WIN
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <dbghelp.h>
#endif

namespace StudioCrashHandler
{

namespace
{

std::atomic<bool> g_installed(false);
std::atomic<bool> g_pendingCrash(false);

QString crashDumpsRoot()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return base + QStringLiteral("/crashdumps");
}

QString pendingMarkerPath()
{
    return crashDumpsRoot() + QStringLiteral("/.pending-crash");
}

QString ensureDumpsDir()
{
    const QString root = crashDumpsRoot();
    QDir().mkpath(root);
    return root;
}

void writePendingMarker()
{
    ensureDumpsDir();
    QFile file(pendingMarkerPath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        const QDateTime now = QDateTime::currentDateTime();
        const QByteArray payload = QStringLiteral("pending crash at %1\n").arg(now.toString(Qt::ISODate)).toUtf8();
        file.write(payload);
        file.close();
    }
}

void dumpRecentLogTo(const QString &sidecarPath)
{
    QFile sidecar(sidecarPath);
    if (!sidecar.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return;
    }
    const QString recent = StudioLog::takeRecentLines(200);
    sidecar.write(recent.toUtf8());
    sidecar.write("\n");
    sidecar.close();
}

#ifdef Q_OS_WIN

LONG WINAPI winUnhandledExceptionFilter(EXCEPTION_POINTERS *exceptionPointers)
{
    static std::atomic<bool> alreadyHandling(false);
    if (alreadyHandling.exchange(true)) {
        return EXCEPTION_EXECUTE_HANDLER;
    }

    const QString root = ensureDumpsDir();
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    const QString dumpPath = root + QStringLiteral("/studio-") + stamp + QStringLiteral(".dmp");
    const QString sidecarPath = root + QStringLiteral("/studio-") + stamp + QStringLiteral(".log");

    dumpRecentLogTo(sidecarPath);

    HANDLE file = CreateFileW(
        reinterpret_cast<LPCWSTR>(dumpPath.utf16()),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION info{};
        info.ThreadId = GetCurrentThreadId();
        info.ExceptionPointers = exceptionPointers;
        info.ClientPointers = FALSE;

        const DWORD flags = MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, static_cast<MINIDUMP_TYPE>(flags), &info, nullptr, nullptr);
        CloseHandle(file);
    }

    writePendingMarker();
    g_pendingCrash.store(true);

    StudioLog::writeLine(StudioLog::Level::Fatal,
        QStringLiteral("Unhandled exception. Dump: %1, sidecar: %2").arg(dumpPath, sidecarPath));

    return EXCEPTION_EXECUTE_HANDLER;
}

#endif

}

QString crashDumpsRootPath()
{
    return crashDumpsRoot();
}

void install()
{
    if (g_installed.exchange(true)) {
        return;
    }

#ifdef Q_OS_WIN
    SetUnhandledExceptionFilter(winUnhandledExceptionFilter);
    StudioLog::writeLine(StudioLog::Level::Info, QStringLiteral("Windows unhandled exception filter installed."));
#endif

    ensureDumpsDir();
    g_pendingCrash.store(QFileInfo::exists(pendingMarkerPath()));
}

bool hasPendingCrash()
{
    return g_pendingCrash.load() || QFileInfo::exists(pendingMarkerPath());
}

void clearPendingCrash()
{
    QFile::remove(pendingMarkerPath());
    g_pendingCrash.store(false);
}

}
