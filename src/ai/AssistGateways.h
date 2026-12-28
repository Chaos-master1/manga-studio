#pragma once

#include "../app/AssistGatewayClient.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMutex>
#include <QSet>
#include <QString>
#include <memory>

namespace CrowAi
{

struct CostEstimate
{
    int estimatedCents = 0;
    QString currency = QStringLiteral("USD");
    QString providerId;
    QString modelName;
    QString breakdownSummary;
    bool isLocalFree = false;
};

/* Computes §36 pre-dispatch cost estimate before reserving credits or dispatching. */
CostEstimate estimateAssistCost(
    const QString &providerId,
    const QString &taskType,
    int inputUnits = 1);

/* Gradio queue helpers for local text/image-to-3D servers (Hunyuan3D/TRELLIS).
 * Pure functions (unit-testable). NOTE: Gradio fn_index and the order of
 * `data` inputs are deployment-specific; callers may override both via the
 * job payload keys `gradioData` (array) and `fnIndex` (int). */
QJsonObject buildGradioQueueJoinPayload(
    const QString &prompt,
    const QString &imageDataUri,
    int fnIndex);
QStringList extractGradioGlbUrls(const QJsonObject &queueJson);
QString resolveGradioDownloadUrl(const QString &endpointUrl, const QString &rawUrlOrPath);

/* Real async off-thread Local AI Gateway (Ollama / llama.cpp / ComfyUI / sd.cpp / ONNX).
 * Zero cloud calls, $0 cost, Edge IoU >= 0.55 quality guard on conditioned image finishes. */
class LocalGatewayClient : public AssistGatewayClient
{
    Q_OBJECT
public:
    explicit LocalGatewayClient(QObject *parent = nullptr);
    ~LocalGatewayClient() override;

    void setBlobsRoot(const QString &blobsRoot) { m_blobsRoot = blobsRoot; }
    void setPreferredLlmModel(const QString &model) { m_preferredLlmModel = model; }
    void setEdgeIoUThreshold(double threshold) { m_edgeIoUThreshold = threshold; }

    void reserveCredits(const QString &jobId, int amountCents, const QString &currency, const QString &idempotencyKey = QString()) override;
    void dispatchJob(const QString &jobId, const QString &taskType, const QString &summary, const QString &idempotencyKey = QString(), const QJsonObject &payload = QJsonObject()) override;
    void reconcileJob(const QString &jobId) override;
    void cancelJob(const QString &jobId) override;
    void refundCredits(const QString &jobId) override;

private:
    struct JobState
    {
        QString status = QStringLiteral("Running");
        QString error;
        QJsonObject resultPayload;
        bool cancelled = false;
    };

    struct SharedState
    {
        mutable QMutex mutex;
        LocalGatewayClient *owner = nullptr;
        bool destroyed = false;
        QHash<QString, JobState> jobs;
        QHash<QString, QString> idempotencyToJob;
        QHash<QString, QList<QString>> idempotencyFollowers;
    };

    QString m_blobsRoot;
    QString m_preferredLlmModel;
    double m_edgeIoUThreshold = 0.55;
    std::shared_ptr<SharedState> m_state;
};

/* Real async BYOK HTTP/HTTPS Gateway Client (OpenAI / Anthropic / FLUX Kontext / Gemini / Prop-to-3D).
 * Loads API keys exclusively via Windows DPAPI ByokKeyStore (never plaintext on disk or logs).
 * Sends Idempotency-Key header, supports custom endpoint overrides for self-hosted/test servers,
 * and saves returned prop_to_3d_glb assets into project blobs with ai_prop provenance. */
class HttpByokGatewayClient : public AssistGatewayClient
{
    Q_OBJECT
public:
    explicit HttpByokGatewayClient(QObject *parent = nullptr);
    ~HttpByokGatewayClient() override;

    void setProviderId(const QString &providerId) { m_providerId = providerId; }
    void setEndpointUrl(const QString &url) { m_endpointUrl = url; }
    void setModelName(const QString &model) { m_modelName = model; }
    void setKeyStorePathOverride(const QString &path) { m_keyStoreOverride = path; }
    void setBlobsRoot(const QString &blobsRoot) { m_blobsRoot = blobsRoot; }

    QString providerId() const { return m_providerId; }
    QString endpointUrl() const { return m_endpointUrl; }
    int networkDispatchCount() const;

    void reserveCredits(const QString &jobId, int amountCents, const QString &currency, const QString &idempotencyKey = QString()) override;
    void dispatchJob(const QString &jobId, const QString &taskType, const QString &summary, const QString &idempotencyKey = QString(), const QJsonObject &payload = QJsonObject()) override;
    void reconcileJob(const QString &jobId) override;
    void cancelJob(const QString &jobId) override;
    void refundCredits(const QString &jobId) override;

private:
    struct JobState
    {
        QString status = QStringLiteral("Running");
        QString error;
        QJsonObject resultPayload;
        bool cancelled = false;
    };

    struct SharedState
    {
        mutable QMutex mutex;
        HttpByokGatewayClient *owner = nullptr;
        bool destroyed = false;
        QHash<QString, JobState> jobs;
        QHash<QString, QString> idempotencyToJob;
        QHash<QString, QList<QString>> idempotencyFollowers;
        int networkDispatches = 0;
    };

    QString m_providerId = QStringLiteral("openai");
    QString m_endpointUrl;
    QString m_modelName = QStringLiteral("gpt-4o-mini");
    QString m_keyStoreOverride;
    QString m_blobsRoot;
    std::shared_ptr<SharedState> m_state;
};

} // namespace CrowAi
