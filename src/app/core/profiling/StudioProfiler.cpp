#include "StudioProfiler.h"

#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QString>
#include <QVector>
#include <algorithm>
#include <atomic>

namespace StudioProfiler
{

namespace
{

std::atomic<bool> &enabledFlag()
{
    static std::atomic<bool> flag([]() {
        const QByteArray value = qgetenv("MANGASTUDIO_PROFILE");
        return (value == "1" || value.toLower() == "true") ? true : false;
    }());
    return flag;
}

QMutex &profilerMutex()
{
    static QMutex mutex;
    return mutex;
}

QHash<QString, Entry> &entriesByName()
{
    static QHash<QString, Entry> entries;
    return entries;
}

}

bool isEnabled()
{
    return enabledFlag().load();
}

void beginFrame()
{
}

void endFrame()
{
    QMutexLocker locker(&profilerMutex());
    auto &entries = entriesByName();
    for (auto iterator = entries.begin(); iterator != entries.end(); ++iterator) {
        iterator->calls = 0;
        iterator->totalNanos = 0;
        iterator->peakNanos = 0;
    }
}

void recordSample(const QString &name, qint64 elapsedNanos)
{
    QMutexLocker locker(&profilerMutex());
    auto &entries = entriesByName();
    Entry &entry = entries[name];
    entry.name = name;
    entry.calls += 1;
    entry.totalNanos += elapsedNanos;
    if (elapsedNanos > entry.peakNanos) {
        entry.peakNanos = elapsedNanos;
    }
}

QVector<Entry> topEntries(int count)
{
    QMutexLocker locker(&profilerMutex());
    QVector<Entry> entries;
    entries.reserve(entriesByName().size());
    for (auto iterator = entriesByName().cbegin(); iterator != entriesByName().cend(); ++iterator) {
        entries.append(iterator.value());
    }

    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.totalNanos > b.totalNanos;
    });

    if (entries.size() > count) {
        entries.resize(count);
    }
    return entries;
}

QString summaryLine()
{
    QVector<Entry> entries = topEntries(8);
    if (entries.isEmpty()) {
        return QStringLiteral("Profiler idle. Set MANGASTUDIO_PROFILE=1 to enable.");
    }

    QStringList parts;
    parts.append(QStringLiteral("Profiler top samples:"));
    for (const Entry &entry : entries) {
        parts.append(QStringLiteral("%1 (%2 calls, %3 ms total, %4 ms peak)")
            .arg(entry.name)
            .arg(entry.calls)
            .arg(QString::number(entry.totalMs(), 'f', 2))
            .arg(QString::number(entry.peakMs(), 'f', 2)));
    }
    return parts.join(QLatin1String(" | "));
}

}
