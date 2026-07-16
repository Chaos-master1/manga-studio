#pragma once

#include <QString>

namespace StudioLog
{

enum class Level
{
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
    Fatal = 4
};

QString levelName(Level level);

bool isConsoleMirrorEnabled();
QString logsRootPath();
QString currentLogFilePath();
QString crashMarkerPath();

void installMessageHandler();
void writeLine(Level level, const QString &message);
QString takeRecentLines(int maxLines = 200);

}

#define MS_LOG_DEBUG(message) ::StudioLog::writeLine(::StudioLog::Level::Debug, (message))
#define MS_LOG_INFO(message)  ::StudioLog::writeLine(::StudioLog::Level::Info,  (message))
#define MS_LOG_WARN(message)  ::StudioLog::writeLine(::StudioLog::Level::Warn,  (message))
#define MS_LOG_ERROR(message) ::StudioLog::writeLine(::StudioLog::Level::Error, (message))
#define MS_LOG_FATAL(message) ::StudioLog::writeLine(::StudioLog::Level::Fatal, (message))
