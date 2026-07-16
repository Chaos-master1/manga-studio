#include "MockAssistBroker.h"

MockAssistBroker::MockAssistBroker(QObject *parent)
    : AssistGatewayClient(parent)
{
    m_reserveTimer.setSingleShot(true);
    connect(&m_reserveTimer, &QTimer::timeout, this, &MockAssistBroker::handleReserveTimeout);

    m_dispatchTimer.setSingleShot(true);
    connect(&m_dispatchTimer, &QTimer::timeout, this, &MockAssistBroker::handleDispatchTimeout);

    m_reconcileTimer.setSingleShot(true);
    connect(&m_reconcileTimer, &QTimer::timeout, this, &MockAssistBroker::handleReconcileTimeout);

    m_cancelTimer.setSingleShot(true);
    connect(&m_cancelTimer, &QTimer::timeout, this, &MockAssistBroker::handleCancelTimeout);

    m_refundTimer.setSingleShot(true);
    connect(&m_refundTimer, &QTimer::timeout, this, &MockAssistBroker::handleRefundTimeout);
}

MockAssistBroker::~MockAssistBroker()
{
}

void MockAssistBroker::reserveCredits(const QString &jobId, int amountCents, const QString &currency)
{
    Q_UNUSED(amountCents);
    Q_UNUSED(currency);
    m_lastJobId = jobId;
    m_reserveTimer.start(100);
}

void MockAssistBroker::dispatchJob(const QString &jobId, const QString &taskType, const QString &summary)
{
    Q_UNUSED(taskType);
    Q_UNUSED(summary);
    m_lastJobId = jobId;
    m_dispatchTimer.start(200);
}

void MockAssistBroker::reconcileJob(const QString &jobId)
{
    m_lastJobId = jobId;
    m_reconcileTimer.start(150);
}

void MockAssistBroker::cancelJob(const QString &jobId)
{
    m_lastJobId = jobId;
    m_cancelTimer.start(100);
}

void MockAssistBroker::refundCredits(const QString &jobId)
{
    m_lastJobId = jobId;
    m_refundTimer.start(100);
}

void MockAssistBroker::handleReserveTimeout()
{
    Q_EMIT creditsReserved(m_lastJobId, true);
}

void MockAssistBroker::handleDispatchTimeout()
{
    Q_EMIT jobDispatched(m_lastJobId, true);
}

void MockAssistBroker::handleReconcileTimeout()
{
    Q_EMIT jobReconciled(m_lastJobId, QStringLiteral("Succeeded"));
}

void MockAssistBroker::handleCancelTimeout()
{
    Q_EMIT jobCancelled(m_lastJobId, true);
}

void MockAssistBroker::handleRefundTimeout()
{
    Q_EMIT creditsRefunded(m_lastJobId, true);
}
