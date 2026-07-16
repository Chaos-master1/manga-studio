#include "AssistGatewayClient.h"

AssistGatewayClient::AssistGatewayClient(QObject *parent)
    : QObject(parent)
{
}

AssistGatewayClient::~AssistGatewayClient()
{
}

void AssistGatewayClient::reserveCredits(const QString &jobId, int amountCents, const QString &currency)
{
    Q_UNUSED(jobId);
    Q_UNUSED(amountCents);
    Q_UNUSED(currency);
}

void AssistGatewayClient::dispatchJob(const QString &jobId, const QString &taskType, const QString &summary)
{
    Q_UNUSED(jobId);
    Q_UNUSED(taskType);
    Q_UNUSED(summary);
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
