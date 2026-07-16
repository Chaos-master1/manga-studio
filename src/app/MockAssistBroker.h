#ifndef MOCKASSISTBROKER_H
#define MOCKASSISTBROKER_H

#include "AssistGatewayClient.h"
#include <QTimer>

class MockAssistBroker : public AssistGatewayClient
{
    Q_OBJECT
public:
    explicit MockAssistBroker(QObject *parent = nullptr);
    ~MockAssistBroker();

    void reserveCredits(const QString &jobId, int amountCents, const QString &currency) override;
    void dispatchJob(const QString &jobId, const QString &taskType, const QString &summary) override;
    void reconcileJob(const QString &jobId) override;
    void cancelJob(const QString &jobId) override;
    void refundCredits(const QString &jobId) override;

private Q_SLOTS:
    void handleReserveTimeout();
    void handleDispatchTimeout();
    void handleReconcileTimeout();
    void handleCancelTimeout();
    void handleRefundTimeout();

private:
    QTimer m_reserveTimer;
    QTimer m_dispatchTimer;
    QTimer m_reconcileTimer;
    QTimer m_cancelTimer;
    QTimer m_refundTimer;
    QString m_lastJobId;
};

#endif // MOCKASSISTBROKER_H
