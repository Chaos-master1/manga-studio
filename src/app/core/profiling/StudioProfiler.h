#pragma once

#include <QString>

#include <chrono>
#include <cstdint>
#include <vector>

namespace StudioProfiler
{

struct Entry
{
    QString name;
    qint64 calls = 0;
    qint64 totalNanos = 0;
    qint64 peakNanos = 0;

    double totalMs() const { return totalNanos / 1.0e6; }
    double peakMs() const  { return peakNanos  / 1.0e6; }
    double averageMs() const { return calls > 0 ? totalMs() / calls : 0.0; }
};

bool isEnabled();
void beginFrame();
void endFrame();
void recordSample(const QString &name, qint64 elapsedNanos);
QVector<Entry> topEntries(int count = 12);
QString summaryLine();

class ScopeTimer
{
public:
    explicit ScopeTimer(const QString &name)
        : m_name(name)
        , m_start(std::chrono::steady_clock::now())
    {
    }

    ~ScopeTimer()
    {
        if (!isEnabled()) {
            return;
        }
        const auto end = std::chrono::steady_clock::now();
        const qint64 nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(end - m_start).count();
        recordSample(m_name, nanos);
    }

    ScopeTimer(const ScopeTimer &) = delete;
    ScopeTimer &operator=(const ScopeTimer &) = delete;

private:
    QString m_name;
    std::chrono::steady_clock::time_point m_start;
};

}

#define MS_PROFILE_SCOPE(name)      ::StudioProfiler::ScopeTimer MS_UNIQUE_NAME(_msProfScope)(name)
#define MS_PROFILE_FUNCTION()       MS_PROFILE_SCOPE(QString::fromLatin1(__FUNCTION__))

#ifdef _MSC_VER
#  define MS_UNIQUE_NAME_INNER2(prefix, line) prefix##line
#  define MS_UNIQUE_NAME_INNER(prefix, line)  MS_UNIQUE_NAME_INNER2(prefix, line)
#  define MS_UNIQUE_NAME(prefix)              MS_UNIQUE_NAME_INNER(prefix, __LINE__)
#else
#  define MS_UNIQUE_NAME(prefix)              MS_UNIQUE_NAME_INNER(prefix, __COUNTER__)
#endif
