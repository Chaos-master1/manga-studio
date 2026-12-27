#include "MockAssistBroker.h"

#include <QPointer>
#include <QTimer>

MockAssistBroker::MockAssistBroker(QObject *parent)
    : AssistGatewayClient(parent)
{
}

MockAssistBroker::~MockAssistBroker() = default;

void MockAssistBroker::setFaultForJob(const QString &jobId, FaultMode mode)
{
    m_jobFaults.insert(jobId, mode);
}

void MockAssistBroker::setResultPayloadForJob(const QString &jobId, const QJsonObject &payload)
{
    m_customPayloads.insert(jobId, payload);
}

MockAssistBroker::FaultMode MockAssistBroker::faultFor(const QString &jobId) const
{
    return m_jobFaults.value(jobId, m_defaultFault);
}

void MockAssistBroker::schedule(const std::function<void()> &fn)
{
    if (m_latencyMs <= 0) {
        fn();
        return;
    }
    QPointer<MockAssistBroker> guard(this);
    QTimer::singleShot(m_latencyMs, this, [guard, fn]() {
        if (guard) fn();
    });
}

void MockAssistBroker::reserveCredits(
    const QString &jobId,
    int /*amountCents*/,
    const QString & /*currency*/,
    const QString &idempotencyKey)
{
    const FaultMode fault = faultFor(jobId);
    m_jobs[jobId].idempotencyKey = idempotencyKey;
    schedule([this, jobId, fault]() {
        if (fault == FaultMode::ReserveDenied) {
            Q_EMIT creditsReserved(jobId, false, QStringLiteral("Insufficient credits (simulated fault)."));
            return;
        }
        m_jobs[jobId].creditsReserved = true;
        Q_EMIT creditsReserved(jobId, true, QString());
    });
}

void MockAssistBroker::dispatchJob(
    const QString &jobId,
    const QString &taskType,
    const QString &summary,
    const QString &idempotencyKey,
    const QJsonObject & /*payload*/)
{
    const FaultMode fault = faultFor(jobId);
    BrokerJob &rec = m_jobs[jobId];
    if (!idempotencyKey.isEmpty()) {
        rec.idempotencyKey = idempotencyKey;
    }

    schedule([this, jobId, taskType, summary, fault]() {
        BrokerJob &j = m_jobs[jobId];
        if (fault == FaultMode::DispatchDisconnect) {
            j.providerState = QStringLiteral("Disconnected");
            Q_EMIT jobDispatched(jobId, false, QStringLiteral("Network disconnect before provider ack."));
            return;
        }

        /* Idempotency deduplication: same key never executes provider compute twice! */
        const QString key = j.idempotencyKey;
        const bool alreadyRan = !key.isEmpty() && m_idempotencyExecuted.contains(key);
        if (!alreadyRan) {
            if (!key.isEmpty()) {
                m_idempotencyExecuted.insert(key);
            }
            ++m_executedProviderRuns;
        }

        j.resultPayload = m_customPayloads.contains(jobId)
            ? m_customPayloads.value(jobId)
            : QJsonObject{
                  {QStringLiteral("jobId"), jobId},
                  {QStringLiteral("taskType"), taskType},
                  {QStringLiteral("summary"), summary},
                  {QStringLiteral("deduplicated"), alreadyRan}
              };

        if (fault == FaultMode::DispatchTimeoutServerRan) {
            /* Provider actually completed, but client timed out waiting for HTTP response.
             * Calling reconcileJob(jobId) after restart/reconnect will recover Succeeded! */
            j.providerState = QStringLiteral("Succeeded");
            Q_EMIT jobDispatched(jobId, false, QStringLiteral("Dispatch timeout after server accepted."));
            return;
        }

        j.providerState = (fault == FaultMode::ReconcileFailed)
            ? QStringLiteral("Failed")
            : QStringLiteral("Succeeded");
        Q_EMIT jobDispatched(jobId, true, QString());
    });
}

void MockAssistBroker::reconcileJob(const QString &jobId)
{
    const FaultMode fault = faultFor(jobId);
    schedule([this, jobId, fault]() {
        if (!m_jobs.contains(jobId)) {
            Q_EMIT jobReconciled(jobId, QStringLiteral("Failed"), QStringLiteral("Unknown job ID on provider."));
            return;
        }
        const BrokerJob rec = m_jobs.value(jobId);
        if (fault == FaultMode::ReconcileFailed || rec.providerState == QLatin1String("Failed")) {
            Q_EMIT jobReconciled(jobId, QStringLiteral("Failed"), QStringLiteral("Provider execution failed."));
            return;
        }
        if (rec.providerState == QLatin1String("Cancelled")) {
            Q_EMIT jobReconciled(jobId, QStringLiteral("Cancelled"), QStringLiteral("Job cancelled on provider."));
            return;
        }
        if (rec.providerState == QLatin1String("Running")) {
            Q_EMIT jobReconciled(jobId, QStringLiteral("Running"), QString());
            return;
        }
        if (rec.providerState == QLatin1String("Disconnected") || rec.providerState.isEmpty()) {
            Q_EMIT jobReconciled(jobId, QStringLiteral("Unknown"), QStringLiteral("Provider state unavailable after disconnect."));
            return;
        }
        if (!rec.resultPayload.isEmpty()) {
            Q_EMIT jobResultReady(jobId, rec.resultPayload);
        }
        Q_EMIT jobReconciled(jobId, QStringLiteral("Succeeded"), QString());
    });
}

void MockAssistBroker::cancelJob(const QString &jobId)
{
    const FaultMode fault = faultFor(jobId);
    schedule([this, jobId, fault]() {
        BrokerJob &rec = m_jobs[jobId];
        if (fault == FaultMode::CancelRaceAlreadyFinished) {
            /* Provider already finished before cancel arrived -> offer result instead of dropping paid output! */
            if (!rec.resultPayload.isEmpty()) {
                Q_EMIT jobResultReady(jobId, rec.resultPayload);
            }
            Q_EMIT jobCancelled(jobId, false, QStringLiteral("Job already finished on provider."));
            return;
        }
        rec.providerState = QStringLiteral("Cancelled");
        Q_EMIT jobCancelled(jobId, true, QString());
    });
}

void MockAssistBroker::refundCredits(const QString &jobId)
{
    schedule([this, jobId]() {
        BrokerJob &rec = m_jobs[jobId];
        if (rec.refunded) {
            Q_EMIT creditsRefunded(jobId, true, QStringLiteral("Already refunded (idempotent)."));
            return;
        }
        ++m_refundCalls;
        rec.refunded = true;
        Q_EMIT creditsRefunded(jobId, true, QString());
    });
}
