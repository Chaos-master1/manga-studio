#include "AssistGatewayClient.h"

AssistGatewayClient::AssistGatewayClient(QObject *parent)
    : QObject(parent)
{
}

AssistGatewayClient::~AssistGatewayClient() = default;

void AssistGatewayClient::reserveCredits(
    const QString &jobId,
    int amountCents,
    const QString &currency,
    const QString &idempotencyKey)
{
    Q_UNUSED(jobId);
    Q_UNUSED(amountCents);
    Q_UNUSED(currency);
    Q_UNUSED(idempotencyKey);
}

void AssistGatewayClient::dispatchJob(
    const QString &jobId,
    const QString &taskType,
    const QString &summary,
    const QString &idempotencyKey,
    const QJsonObject &payload)
{
    Q_UNUSED(jobId);
    Q_UNUSED(taskType);
    Q_UNUSED(summary);
    Q_UNUSED(idempotencyKey);
    Q_UNUSED(payload);
}

void AssistGatewayClient::reconcileJob(const QString &jobId)
{
    Q_UNUSED(jobId);
}

void AssistGatewayClient::cancelJob(const QString &jobId)
{
    Q_UNUSED(jobId);
}

void AssistGatewayClient::refundCredits(const QString &jobId)
{
    Q_UNUSED(jobId);
}
