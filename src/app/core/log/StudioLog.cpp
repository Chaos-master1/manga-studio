#include "StudioLog.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QStringList>
#include <QTextStream>
#include <QThread>
#include <QtGlobal>
#include <atomic>
#include <deque>

namespace StudioLog
{

namespace
{

constexpr qint64 kMaxLogFileBytes = 5 * 1024 * 1024;
constexpr int kMaxRotatedFiles = 5;
constexpr int kRecentLineBuffer = 500;

QMutex &logMutex()
{
    static QMutex mutex;
    return mutex;
}

std::deque<QString> &recentLines()
{
    static std::deque<QString> buffer;
    return buffer;
}

QString ensureTrailingSlash(const QString &path)
{
    if (path.isEmpty()) {
        return path;
    }
    return path.endsWith(QLatin1Char('/')) ? path : path + QLatin1Char('/');
}

QString logsRoot()
{
    return ensureTrailingSlash(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + QStringLiteral("logs");
}

QString crashMarkerFile()
{
    return ensureTrailingSlash(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) + QStringLiteral("crashdumps/.pending-crash");
}

QString currentLogFile()
{
    const QString dateStamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd"));
    return logsRoot() + QStringLiteral("/studio-") + dateStamp + QStringLiteral(".log");
}

bool ensureLogsDir()
{
    QDir().mkpath(logsRoot());
    return QFileInfo(logsRoot()).isDir();
}

void rotateIfNeeded(const QString &path)
{
    QFileInfo info(path);
    if (!info.exists() || info.size() < kMaxLogFileBytes) {
        return;
    }

    for (int index = kMaxRotatedFiles - 1; index >= 1; --index) {
        const QString older = path + QStringLiteral(".") + QString::number(index);
        const QString newer = path + QStringLiteral(".") + QString::number(index + 1);
        if (QFile::exists(older)) {
            if (QFile::exists(newer)) {
                QFile::remove(newer);
            }
            QFile::rename(older, newer);
        }
    }

    const QString firstRotation = path + QStringLiteral(".1");
    if (QFile::exists(firstRotation)) {
        QFile::remove(firstRotation);
    }
    QFile::rename(path, firstRotation);
}

QString formatLine(Level level, const QString &message)
{
    const QDateTime now = QDateTime::currentDateTime();
    const QString threadId = QString::number(static_cast<qulonglong>(reinterpret_cast<quintptr>(QThread::currentThreadId())));
    return QStringLiteral("%1 [%2] [%3] %4 - %5")
        .arg(now.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")))
        .arg(levelName(level))
        .arg(threadId, 8, QLatin1Char(' '))
        .arg(QLatin1String("studio"))
        .arg(message);
}

void appendRecent(const QString &line)
{
    auto &buffer = recentLines();
    buffer.push_back(line);
    while (buffer.size() > kRecentLineBuffer) {
        buffer.pop_front();
    }
}

void appendToFile(const QString &line)
{
    if (!ensureLogsDir()) {
        return;
    }

    const QString path = currentLogFile();
    rotateIfNeeded(path);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        return;
    }

    QTextStream stream(&file);
    stream << line << QLatin1Char('\n');
    stream.flush();
}

void writeToConsole(Level level, const QString &line)
{
    FILE *target = (level == Level::Error || level == Level::Fatal) ? stderr : stdout;
    fprintf(target, "%s\n", line.toLocal8Bit().constData());
    fflush(target);
}

}

QString levelName(Level level)
{
    switch (level) {
    case Level::Debug: return QStringLiteral("DEBUG");
    case Level::Info:  return QStringLiteral("INFO");
    case Level::Warn:  return QStringLiteral("WARN");
    case Level::Error: return QStringLiteral("ERROR");
    case Level::Fatal: return QStringLiteral("FATAL");
    }
    return QStringLiteral("INFO");
}

bool isConsoleMirrorEnabled()
{
    static const std::atomic<int> cached([]() {
        const QByteArray value = qgetenv("MANGASTUDIO_LOG_CONSOLE");
        return (value == "1" || value.toLower() == "true") ? 1 : 0;
    }());
    return cached.load() != 0;
}

QString logsRootPath()
{
    return logsRoot();
}

QString currentLogFilePath()
{
    return currentLogFile();
}

QString crashMarkerPath()
{
    return crashMarkerFile();
}

void writeLine(Level level, const QString &message)
{
    const QString line = formatLine(level, message);
    {
        QMutexLocker locker(&logMutex());
        appendRecent(line);
        appendToFile(line);
    }

    if (isConsoleMirrorEnabled()) {
        writeToConsole(level, line);
    }
}

QString takeRecentLines(int maxLines)
{
    QMutexLocker locker(&logMutex());
    const auto &buffer = recentLines();
    const int bufferSize = static_cast<int>(buffer.size());
    const int take = qMin(maxLines, bufferSize);
    QStringList lines;
    lines.reserve(take);
    for (int index = bufferSize - take; index < bufferSize; ++index) {
        lines.append(buffer[index]);
    }
    return lines.join(QLatin1Char('\n'));
}

namespace
{

void qtMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    Level level = Level::Info;
    switch (type) {
    case QtDebugMsg:    level = Level::Debug; break;
    case QtInfoMsg:     level = Level::Info;  break;
    case QtWarningMsg:  level = Level::Warn;  break;
    case QtCriticalMsg: level = Level::Error; break;
    case QtFatalMsg:    level = Level::Fatal; break;
    }

    QString enriched = message;
    if (context.file != nullptr) {
        enriched += QStringLiteral("  (%1:%2)").arg(QString::fromLatin1(context.file)).arg(context.line);
    }

    writeLine(level, enriched);
}

}

void installMessageHandler()
{
    static std::atomic<bool> installed(false);
    if (installed.exchange(true)) {
        return;
    }
    qInstallMessageHandler(qtMessageHandler);
    ensureLogsDir();
    writeLine(Level::Info, QStringLiteral("Studio logger installed. Root: %1").arg(logsRoot()));
}

}
