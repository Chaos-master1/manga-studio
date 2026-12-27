#ifndef MOCKASSISTBROKER_H
#define MOCKASSISTBROKER_H

#include "AssistGatewayClient.h"

#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <functional>

/* Per-job stateful & fault-injectable Assist Broker for deterministic
 * verification of the 18-state Assist machine, idempotency deduplication,
 * disconnect/timeout recovery, cancel races, and credit refund invariants. */
class MockAssistBroker : public AssistGatewayClient
{
    Q_OBJECT
public:
    enum class FaultMode
    {
        None = 0,
        ReserveDenied,
        DispatchDisconnect,         // Network drop before provider accepted -> retryable failure
        DispatchTimeoutServerRan,   // Client timed out, but provider actually ran & succeeded -> reconcile recovers!
        ReconcileFailed,            // Provider failed during inference -> refund required
        CancelRaceAlreadyFinished   // Cancel arrives just after provider finished -> transitions to Offered
    };

    explicit MockAssistBroker(QObject *parent = nullptr);
    ~MockAssistBroker() override;

    void setLatencyMs(int ms) { m_latencyMs = qMax(0, ms); }
    void setFaultForJob(const QString &jobId, FaultMode mode);
    void setDefaultFault(FaultMode mode) { m_defaultFault = mode; }
    void setResultPayloadForJob(const QString &jobId, const QJsonObject &payload);

    int executedProviderRuns() const { return m_executedProviderRuns; }
    int refundCalls() const { return m_refundCalls; }
    bool hasExecutedIdempotencyKey(const QString &key) const { return m_idempotencyExecuted.contains(key); }

    void reserveCredits(
        const QString &jobId,
        int amountCents,
        const QString &currency,
        const QString &idempotencyKey = QString()) override;
    void dispatchJob(
        const QString &jobId,
        const QString &taskType,
        const QString &summary,
        const QString &idempotencyKey = QString(),
        const QJsonObject &payload = QJsonObject()) override;
    void reconcileJob(const QString &jobId) override;
    void cancelJob(const QString &jobId) override;
    void refundCredits(const QString &jobId) override;

private:
    struct BrokerJob
    {
        QString idempotencyKey;
        QString providerState = QStringLiteral("Pending");
        QJsonObject resultPayload;
        bool creditsReserved = false;
        bool refunded = false;
    };

    FaultMode faultFor(const QString &jobId) const;
    void schedule(const std::function<void()> &fn);

    int m_latencyMs = 15;
    FaultMode m_defaultFault = FaultMode::None;
    QHash<QString, FaultMode> m_jobFaults;
    QHash<QString, QJsonObject> m_customPayloads;
    QHash<QString, BrokerJob> m_jobs;
    QSet<QString> m_idempotencyExecuted;
    int m_executedProviderRuns = 0;
    int m_refundCalls = 0;
};

#endif // MOCKASSISTBROKER_H
