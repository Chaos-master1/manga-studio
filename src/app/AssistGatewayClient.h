#ifndef ASSISTGATEWAYCLIENT_H
#define ASSISTGATEWAYCLIENT_H

#include <QJsonObject>
#include <QObject>
#include <QString>

class AssistGatewayClient : public QObject
{
    Q_OBJECT
public:
    explicit AssistGatewayClient(QObject *parent = nullptr);
    virtual ~AssistGatewayClient();

    virtual void reserveCredits(
        const QString &jobId,
        int amountCents,
        const QString &currency,
        const QString &idempotencyKey = QString());

    virtual void dispatchJob(
        const QString &jobId,
        const QString &taskType,
        const QString &summary,
        const QString &idempotencyKey = QString(),
        const QJsonObject &payload = QJsonObject());

    virtual void reconcileJob(const QString &jobId);
    virtual void cancelJob(const QString &jobId);
    virtual void refundCredits(const QString &jobId);

Q_SIGNALS:
    void creditsReserved(const QString &jobId, bool success, const QString &error = QString());
    void jobDispatched(const QString &jobId, bool success, const QString &error = QString());
    void jobResultReady(const QString &jobId, const QJsonObject &resultPayload);
    void jobReconciled(const QString &jobId, const QString &state, const QString &error = QString());
    void jobCancelled(const QString &jobId, bool success, const QString &error = QString());
    void creditsRefunded(const QString &jobId, bool success, const QString &error = QString());
};

#endif // ASSISTGATEWAYCLIENT_H
