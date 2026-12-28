#include "AssistGateways.h"
#include "ByokKeyStore.h"
#include "LocalDiffusionBridge.h"
#include "LocalHttpClient.h"
#include "LocalStoryDirector.h"
#include "OnnxAiEngine.h"
#include "../render3d/WicImageCodec.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QThread>
#include <QUrl>
#include <QUuid>
#include <thread>

namespace CrowAi
{

namespace
{

QString sanitizeFileToken(const QString &raw)
{
    QString s = raw;
    s.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")), QStringLiteral("_"));
    if (s.isEmpty()) s = QStringLiteral("job");
    return s;
}

QString sanitizeHeaderValue(QString val)
{
    val.remove(QLatin1Char('\r'));
    val.remove(QLatin1Char('\n'));
    return val;
}

QString extractBodySnippet(const QByteArray &body)
{
    const QString s = QString::fromUtf8(body.left(240)).simplified();
    return s;
}

} // namespace

CostEstimate estimateAssistCost(
    const QString &providerId,
    const QString &taskType,
    int inputUnits)
{
    CostEstimate est;
    const QString pid = providerId.trimmed().toLower();
    const QString tt = taskType.trimmed().toLower();
    const int units = qMax(1, inputUnits);
    est.providerId = pid.isEmpty() ? QStringLiteral("local") : pid;
    est.currency = QStringLiteral("USD");

    if (pid.isEmpty() || pid == QLatin1String("local") || pid == QLatin1String("ollama")
        || pid == QLatin1String("comfyui") || pid == QLatin1String("onnx")
        || pid == QLatin1String("hunyuan3d") || pid == QLatin1String("trellis")) {
        est.isLocalFree = true;
        est.estimatedCents = 0;
        est.modelName = QStringLiteral("Local Hardware (DirectML / Offline)");
        est.breakdownSummary = QStringLiteral("$0.00 (100% local hardware execution, %1 unit(s))").arg(units);
        return est;
    }

    if (tt.contains(QLatin1String("prop_to_3d")) || tt.contains(QLatin1String("glb"))) {
        est.estimatedCents = 25 * units;
        est.modelName = QStringLiteral("BYOK Prop-to-3D GLB");
        est.breakdownSummary = QStringLiteral("~%1 cents (%2 3D prop generation(s) via %3)")
            .arg(est.estimatedCents).arg(units).arg(est.providerId);
    } else if (tt.contains(QLatin1String("image_finish")) || tt.contains(QLatin1String("diffusion"))
               || tt.contains(QLatin1String("colorize"))) {
        est.estimatedCents = 6 * units;
        est.modelName = (pid == QLatin1String("gemini"))
            ? QStringLiteral("Gemini Image Conditioned")
            : QStringLiteral("FLUX Kontext / Conditioned Finish");
        est.breakdownSummary = QStringLiteral("~%1 cents (%2 conditioned panel pass(es) via %3)")
            .arg(est.estimatedCents).arg(units).arg(est.providerId);
    } else {
        est.estimatedCents = 2 * units;
        est.modelName = (pid == QLatin1String("anthropic"))
            ? QStringLiteral("Claude Story Assist")
            : QStringLiteral("OpenAI-Compatible Story Assist");
        est.breakdownSummary = QStringLiteral("~%1 cents (%2 text-reasoning beat pass(es) via %3)")
            .arg(est.estimatedCents).arg(units).arg(est.providerId);
    }
    return est;
}

QJsonObject buildGradioQueueJoinPayload(
    const QString &prompt,
    const QString &imageDataUri,
    int fnIndex)
{
    QJsonArray data;
    if (imageDataUri.isEmpty()) {
        data.append(prompt);
    } else {
        // Gradio 6 Image inputs require an ImageData dict whose url is the base64
        // data URI (verified live against gradio 6.34 + Hunyuan3D-2mini turbo).
        data.append(QJsonObject{
            {QStringLiteral("path"), QJsonValue::Null},
            {QStringLiteral("url"), imageDataUri},
            {QStringLiteral("meta"), QJsonObject{{QStringLiteral("_type"), QStringLiteral("gradio.FileData")}}}
        });
        data.append(prompt);
    }
    return QJsonObject{
        {QStringLiteral("data"), data},
        {QStringLiteral("fn_index"), fnIndex}
    };
}

namespace
{
void appendGlbIfMatch(const QJsonValue &value, QStringList &out)
{
    if (!value.isString()) return;
    const QString url = value.toString().trimmed();
    if (url.toLower().endsWith(QLatin1String(".glb")) && !out.contains(url)) {
        out.append(url);
    }
}

void collectGlbUrls(const QJsonValue &value, QStringList &out)
{
    if (value.isObject()) {
        const QJsonObject obj = value.toObject();
        /* Prefer the served "url" over a raw server-side "path" (Gradio FileData has both). */
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            if (it.key() == QLatin1String("url")) appendGlbIfMatch(it.value(), out);
        }
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            if (it.key() == QLatin1String("path")) appendGlbIfMatch(it.value(), out);
        }
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            collectGlbUrls(it.value(), out);
        }
    } else if (value.isArray()) {
        for (const QJsonValue &child : value.toArray()) {
            collectGlbUrls(child, out);
        }
    }
}
} // namespace

QStringList extractGradioGlbUrls(const QJsonObject &queueJson)
{
    QStringList urls;
    collectGlbUrls(QJsonValue(queueJson), urls);
    return urls;
}

QString resolveGradioDownloadUrl(const QString &endpointUrl, const QString &rawUrlOrPath)
{
    QString ep = endpointUrl.trimmed();
    while (ep.endsWith(QLatin1Char('/'))) ep.chop(1);
    const QString raw = rawUrlOrPath.trimmed();
    if (raw.isEmpty()) return {};
    if (raw.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || raw.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return raw;
    }
    if (raw.startsWith(QLatin1String("/gradio_api/"), Qt::CaseInsensitive)) {
        return ep + raw;
    }
    const bool isWinDrive = raw.size() >= 3
        && raw[0].isLetter()
        && raw[1] == QLatin1Char(':')
        && (raw[2] == QLatin1Char('\\') || raw[2] == QLatin1Char('/'));
    const bool isUnc = raw.startsWith(QLatin1String("\\\\"));
    if (isWinDrive || isUnc) {
        QString norm = raw;
        norm.replace(QLatin1Char('\\'), QLatin1Char('/'));
        return ep + QStringLiteral("/gradio_api/file=") + QString::fromUtf8(QUrl::toPercentEncoding(norm, "/:"));
    }
    if (raw.startsWith(QLatin1Char('/'))) {
        return ep + QStringLiteral("/gradio_api/file=") + QString::fromUtf8(QUrl::toPercentEncoding(raw, "/"));
    }
    return ep + QLatin1Char('/') + raw;
}

/* ==================== LocalGatewayClient ==================== */

LocalGatewayClient::LocalGatewayClient(QObject *parent)
    : AssistGatewayClient(parent)
    , m_state(std::make_shared<SharedState>())
{
    m_state->owner = this;
}

LocalGatewayClient::~LocalGatewayClient()
{
    QMutexLocker lock(&m_state->mutex);
    m_state->destroyed = true;
    m_state->owner = nullptr;
}

void LocalGatewayClient::reserveCredits(const QString &jobId, int /*amountCents*/, const QString & /*currency*/, const QString & /*idempotencyKey*/)
{
    auto st = m_state;
    auto fire = [st, jobId]() {
        QMutexLocker lock(&st->mutex);
        if (st->destroyed || !st->owner) return;
        auto *owner = st->owner;
        lock.unlock();
        Q_EMIT owner->creditsReserved(jobId, true, QString());
    };
    if (QThread::currentThread() == thread()) fire();
    else QMetaObject::invokeMethod(this, fire, Qt::QueuedConnection);
}

void LocalGatewayClient::dispatchJob(
    const QString &jobId,
    const QString &taskType,
    const QString &summary,
    const QString &idempotencyKey,
    const QJsonObject &payload)
{
    auto st = m_state;
    {
        QMutexLocker lock(&st->mutex);
        if (!idempotencyKey.isEmpty() && st->idempotencyToJob.contains(idempotencyKey)) {
            const QString existingId = st->idempotencyToJob.value(idempotencyKey);
            if (st->jobs.contains(existingId)) {
                const JobState cached = st->jobs.value(existingId);
                st->jobs.insert(jobId, cached);
                if (cached.status == QLatin1String("Running")) {
                    st->idempotencyFollowers[idempotencyKey].append(jobId);
                }
                if (st->owner) {
                    auto fire = [st, jobId, cached]() {
                        LocalGatewayClient *owner = nullptr;
                        {
                            QMutexLocker lk(&st->mutex);
                            if (st->destroyed || !st->owner) return;
                            owner = st->owner;
                        }
                        Q_EMIT owner->jobDispatched(jobId, true, QString());
                        if (cached.status != QLatin1String("Running")) {
                            if (!cached.resultPayload.isEmpty()) {
                                Q_EMIT owner->jobResultReady(jobId, cached.resultPayload);
                            }
                            Q_EMIT owner->jobReconciled(jobId, cached.status, cached.error);
                        }
                    };
                    if (QThread::currentThread() == thread()) fire();
                    else QMetaObject::invokeMethod(this, fire, Qt::QueuedConnection);
                }
                return;
            }
        }
        if (!idempotencyKey.isEmpty()) {
            st->idempotencyToJob.insert(idempotencyKey, jobId);
        }
        st->jobs.insert(jobId, JobState{});
    }

    auto fireDispatched = [st, jobId]() {
        LocalGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        Q_EMIT owner->jobDispatched(jobId, true, QString());
    };
    if (QThread::currentThread() == thread()) fireDispatched();
    else QMetaObject::invokeMethod(this, fireDispatched, Qt::QueuedConnection);

    const QString prefModel = m_preferredLlmModel;
    const QString blobsRoot = m_blobsRoot;
    const double iouFloor = m_edgeIoUThreshold;

    std::thread([st, jobId, idempotencyKey, taskType, summary, payload, prefModel, blobsRoot, iouFloor]() {
        JobState done;
        const QString tt = taskType.toLower();
        if (tt.contains(QLatin1String("text")) || tt.contains(QLatin1String("story")) || tt.contains(QLatin1String("beat"))) {
            const QString script = payload.value(QStringLiteral("script")).toString(summary);
            const int forcedStyle = payload.value(QStringLiteral("ltStyleMode")).toInt(-1);
            const StoryDirectionResult dir = LocalStoryDirector::directMangaPage(
                script, prefModel,
                payload.value(QStringLiteral("primaryVrmPath")).toString(QStringLiteral("builtin://mannequin")),
                payload.value(QStringLiteral("secondaryVrmPath")).toString(QStringLiteral("builtin://mannequin")),
                forcedStyle);
            if (dir.success) {
                QJsonArray beatsArr;
                for (const DirectedPanelSpec &sp : dir.specs) {
                    beatsArr.append(QJsonObject{
                        {QStringLiteral("beat"), sp.beat},
                        {QStringLiteral("dialogue"), sp.dialogue},
                        {QStringLiteral("speaker"), sp.speaker},
                        {QStringLiteral("posePreset"), sp.posePreset},
                        {QStringLiteral("expressionPreset"), sp.expressionPreset},
                        {QStringLiteral("cameraPreset"), sp.cameraPreset},
                        {QStringLiteral("propKey"), sp.propKey},
                        {QStringLiteral("backdropMode"), sp.backdropMode},
                        {QStringLiteral("ltStyleMode"), sp.ltStyleMode},
                        {QStringLiteral("speedlinesMode"), sp.speedlinesMode},
                        {QStringLiteral("sfxText"), sp.sfxText},
                        {QStringLiteral("twoChar"), sp.twoChar},
                        {QStringLiteral("secondaryPose"), sp.secondaryPose}
                    });
                }
                done.status = QStringLiteral("Succeeded");
                done.resultPayload = QJsonObject{
                    {QStringLiteral("taskType"), QStringLiteral("text_reasoning")},
                    {QStringLiteral("backend"), dir.backendName},
                    {QStringLiteral("usedLocalLlm"), dir.usedLocalLlm},
                    {QStringLiteral("provenanceKind"), QStringLiteral("text_ai")},
                    {QStringLiteral("beats"), beatsArr}
                };
            } else {
                done.status = QStringLiteral("Failed");
                done.error = dir.errorMessage;
            }
        } else if (tt.contains(QLatin1String("prop_to_3d")) || tt.contains(QLatin1String("glb"))) {
            /* Local text/image-to-3D via a Gradio server (Hunyuan3D / TRELLIS).
             * Protocol: POST /gradio_api/queue/join -> session_hash, then poll
             * GET /gradio_api/queue/data until a .glb url appears. Gradio
             * fn_index and data order are deployment-specific; payload keys
             * gradioData (array) and fnIndex (int) override the defaults. */
            const QString provider = payload.value(QStringLiteral("providerId"))
                .toString(QStringLiteral("hunyuan3d")).trimmed().toLower();
            if (provider != QLatin1String("hunyuan3d") && provider != QLatin1String("trellis")) {
                done.status = QStringLiteral("Failed");
                done.error = QStringLiteral("Unsupported local prop provider: %1").arg(provider);
            } else {
                QString endpoint = payload.value(QStringLiteral("endpointUrl")).toString().trimmed();
                if (endpoint.isEmpty()) {
                    endpoint = (provider == QLatin1String("trellis"))
                        ? QStringLiteral("http://127.0.0.1:7861")
                        : QStringLiteral("http://127.0.0.1:7860");
                }
                while (endpoint.endsWith(QLatin1Char('/'))) endpoint.chop(1);
                const int fnIndex = payload.value(QStringLiteral("fnIndex")).toInt(0);

                QJsonArray joinData;
                const QJsonValue gradioData = payload.value(QStringLiteral("gradioData"));
                if (gradioData.isArray()) {
                    joinData = gradioData.toArray();
                } else {
                    QString imageDataUri;
                    const QString inputPath = payload.value(QStringLiteral("inputImagePath")).toString();
                    if (!inputPath.isEmpty()) {
                        QFile inFile(inputPath);
                        if (inFile.open(QIODevice::ReadOnly)) {
                            const QByteArray bytes = inFile.readAll();
                            if (!bytes.isEmpty()) {
                                imageDataUri = QStringLiteral("data:image/png;base64,")
                                    + QString::fromLatin1(bytes.toBase64());
                            }
                        }
                    }
                    const QString prompt = payload.value(QStringLiteral("prompt")).toString(summary);
                    joinData = buildGradioQueueJoinPayload(prompt, imageDataUri, fnIndex)
                        .value(QStringLiteral("data")).toArray();
                }

                /* Client-generated session_hash is the Gradio 3/4/5 contract; the
                 * join response only carries event_id in newer versions. */
                const QString sessionHash = QUuid::createUuid()
                    .toString(QUuid::WithoutBraces).remove(QLatin1Char('-')).left(11);
                const QJsonObject joinObj{
                    {QStringLiteral("data"), joinData},
                    {QStringLiteral("fn_index"), fnIndex},
                    {QStringLiteral("session_hash"), sessionHash}
                };
                const HttpResponse joinResp = LocalHttpClient::postJson(
                    endpoint + QStringLiteral("/gradio_api/queue/join"), joinObj, 120000);

                if (!joinResp.ok || joinResp.statusCode >= 400) {
                    done.status = QStringLiteral("Failed");
                    done.error = QStringLiteral("Local 3D server join failed at %1: %2")
                        .arg(endpoint, joinResp.error.isEmpty()
                            ? QStringLiteral("HTTP %1").arg(joinResp.statusCode)
                            : joinResp.error);
                } else {
                    QString glbUrl;
                    QString pollFailure;
                    const QString pollUrl = endpoint
                        + QStringLiteral("/gradio_api/queue/data?session_hash=") + sessionHash;
                    /* /queue/data is a single SSE stream that stays open until the job emits
                     * process_completed (Hunyuan3D jobs can take minutes), so read it with a long
                     * timeout instead of many short polls. */
                    for (int attempt = 0; attempt < 2 && glbUrl.isEmpty(); ++attempt) {
                        const HttpResponse pollResp = LocalHttpClient::get(pollUrl, 180000);
                        if (!pollResp.ok) {
                            pollFailure = pollResp.error;
                            continue;
                        }
                        const QString text = QString::fromUtf8(pollResp.body);
                        bool completed = false;
                        const QStringList lines = text.split(QLatin1Char('\n'));
                        for (const QString &line : lines) {
                            const QString trimmedLine = line.trimmed();
                            if (!trimmedLine.startsWith(QLatin1String("data:"))) continue;
                            const QJsonDocument eventDoc = QJsonDocument::fromJson(
                                trimmedLine.mid(5).trimmed().toUtf8());
                            if (!eventDoc.isObject()) continue;
                            const QJsonObject eventObj = eventDoc.object();
                            const QStringList urls = extractGradioGlbUrls(eventObj);
                            if (!urls.isEmpty()) {
                                glbUrl = urls.first();
                                break;
                            }
                            if (eventObj.value(QStringLiteral("msg")).toString()
                                == QLatin1String("process_completed")) {
                                completed = true;
                                break;
                            }
                        }
                        if (glbUrl.isEmpty() && !completed) {
                            const QJsonDocument wholeDoc = QJsonDocument::fromJson(text.toUtf8());
                            if (wholeDoc.isObject()) {
                                const QStringList urls = extractGradioGlbUrls(wholeDoc.object());
                                if (!urls.isEmpty()) glbUrl = urls.first();
                            }
                        }
                        if (completed) break;
                    }

                    if (glbUrl.isEmpty()) {
                        done.status = QStringLiteral("Failed");
                        done.error = QStringLiteral(
                            "Timed out waiting for %1 to produce a .glb at %2.")
                            .arg(provider, endpoint);
                        if (!pollFailure.isEmpty()) {
                            done.error += QStringLiteral(" Last transport error: %1").arg(pollFailure);
                        }
                    } else {
                        const QString resolvedUrl = resolveGradioDownloadUrl(endpoint, glbUrl);

                        /* Destination must not pre-exist: MoveFileExW(REPLACE_EXISTING) fails with
                         * ACCESS_DENIED on a file previously created by QTemporaryFile. */
                        const QString tmpPath = QDir::tempPath()
                            + QStringLiteral("/crow_prop_%1.glb").arg(
                                QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-')).left(12));
                        QByteArray glbBytes;
                        QString downloadError;
                        if (LocalHttpClient::downloadFile(resolvedUrl, tmpPath, &downloadError, 120000)) {
                            QFile glbFile(tmpPath);
                            if (glbFile.open(QIODevice::ReadOnly)) {
                                glbBytes = glbFile.readAll();
                            }
                            glbFile.close();
                            QFile::remove(tmpPath);
                        }

                        if (glbBytes.isEmpty()) {
                            done.status = QStringLiteral("Failed");
                            done.error = downloadError.isEmpty()
                                ? QStringLiteral("Decoded prop_to_3d GLB payload was empty.")
                                : QStringLiteral("Failed downloading prop GLB: %1").arg(downloadError);
                        } else {
                            const QString sha = QString::fromLatin1(
                                QCryptographicHash::hash(glbBytes, QCryptographicHash::Sha256).toHex().left(16));
                            const QString effectiveBlobsRoot = blobsRoot.isEmpty()
                                ? QDir::temp().filePath(QStringLiteral("crow_studio_blobs"))
                                : blobsRoot;
                            QDir().mkpath(effectiveBlobsRoot);
                            const QString relBlob = QStringLiteral("blobs/ai_prop_") + sha + QStringLiteral(".glb");
                            const QString savedPath = QDir(effectiveBlobsRoot).filePath(QStringLiteral("ai_prop_") + sha + QStringLiteral(".glb"));
                            QSaveFile saveFile(savedPath);
                            bool saved = false;
                            if (saveFile.open(QIODevice::WriteOnly)) {
                                saveFile.write(glbBytes);
                                saved = saveFile.commit();
                            }
                            if (!saved) {
                                done.status = QStringLiteral("Failed");
                                done.error = QStringLiteral("Failed saving decoded prop_to_3d GLB to blobs/.");
                            } else {
                                done.status = QStringLiteral("Succeeded");
                                done.resultPayload = QJsonObject{
                                    {QStringLiteral("taskType"), QStringLiteral("prop_to_3d_glb")},
                                    {QStringLiteral("backend"), provider},
                                    {QStringLiteral("savedGlbPath"), savedPath},
                                    {QStringLiteral("relativeBlobPath"), relBlob},
                                    {QStringLiteral("glbSha256"), sha},
                                    {QStringLiteral("glbByteSize"), static_cast<qint64>(glbBytes.size())},
                                    {QStringLiteral("autoStage"), payload.value(QStringLiteral("autoStage")).toBool(true)},
                                    {QStringLiteral("socketBone"), payload.value(QStringLiteral("socketBone")).toString(QStringLiteral("floor"))},
                                    {QStringLiteral("prompt"), payload.value(QStringLiteral("prompt")).toString(summary)},
                                    {QStringLiteral("creditNote"), QStringLiteral("Local free ($0.00)")},
                                    {QStringLiteral("provenanceKind"), QStringLiteral("art_ai")},
                                    {QStringLiteral("provenanceTag"), QStringLiteral("local_") + provider}
                                };
                            }
                        }
                    }
                }
            }
        } else {
            /* image_finish_conditioned: load conditioned input PNG + verify Edge IoU >= threshold */
            const QString inPath = payload.value(QStringLiteral("inputImagePath")).toString();
            const QString inkPath = payload.value(QStringLiteral("inkLayerPath")).toString();
            const QImage inImg = !inPath.isEmpty() ? Render3D::WicImageCodec::loadFromFile(inPath) : QImage();
            if (inImg.isNull()) {
                done.status = QStringLiteral("Failed");
                done.error = QStringLiteral("No valid conditioned input image for local finish.");
            } else {
                DiffusionFinishRequest req;
                req.compositeImage = inImg;
                if (!inkPath.isEmpty()) {
                    req.inkLayer = Render3D::WicImageCodec::loadFromFile(inkPath);
                }
                req.prompt = payload.value(QStringLiteral("prompt")).toString(summary);
                req.strength = payload.value(QStringLiteral("strength")).toDouble(0.55);
                req.protectCharacterMask = payload.value(QStringLiteral("protectCharacterMask")).toBool(true);

                const DiffusionFinishResult dres = LocalDiffusionBridge::runFinish(req);
                if (dres.success && !dres.outputImage.isNull()) {
                    const double iou = dres.edgeIoU;
                    const bool iouPassed = (iou >= iouFloor);
                    QString outBlobPath;
                    bool saveOk = true;
                    if (!blobsRoot.isEmpty()) {
                        QDir().mkpath(blobsRoot);
                        const QString safeJob = sanitizeFileToken(jobId);
                        outBlobPath = QDir(blobsRoot).filePath(QStringLiteral("local_finish_%1.png").arg(safeJob));
                        QString saveErr;
                        saveOk = Render3D::WicImageCodec::savePng(dres.outputImage, outBlobPath, &saveErr);
                        if (!saveOk) {
                            done.status = QStringLiteral("Failed");
                            done.error = saveErr.isEmpty() ? QStringLiteral("Failed saving local finish PNG.") : saveErr;
                            outBlobPath.clear();
                        }
                    }
                    if (saveOk) {
                        done.status = iouPassed ? QStringLiteral("Succeeded") : QStringLiteral("Failed");
                        done.error = iouPassed ? QString()
                            : QStringLiteral("Structural Edge IoU %1 below threshold %2 (rejected for drift).")
                                  .arg(iou, 0, 'f', 2).arg(iouFloor, 0, 'f', 2);
                        done.resultPayload = QJsonObject{
                            {QStringLiteral("taskType"), QStringLiteral("image_finish_conditioned")},
                            {QStringLiteral("backend"), dres.backendUsed},
                            {QStringLiteral("edgeIoU"), iou},
                            {QStringLiteral("outputImagePath"), outBlobPath},
                            {QStringLiteral("provenanceKind"), QStringLiteral("art_ai")}
                        };
                    }
                } else {
                    done.status = QStringLiteral("Failed");
                    done.error = dres.errorMessage;
                }
            }
        }

        QList<QString> notifyIds;
        {
            QMutexLocker lock(&st->mutex);
            if (st->destroyed || !st->owner) return;
            if (!st->jobs.contains(jobId) || !st->jobs[jobId].cancelled) {
                st->jobs.insert(jobId, done);
                notifyIds.append(jobId);
            }
            if (!idempotencyKey.isEmpty()) {
                const QList<QString> followers = st->idempotencyFollowers.take(idempotencyKey);
                for (const QString &fid : followers) {
                    if (!st->jobs.contains(fid) || !st->jobs[fid].cancelled) {
                        st->jobs.insert(fid, done);
                        notifyIds.append(fid);
                    }
                }
            }
            if (notifyIds.isEmpty()) return;
            QMetaObject::invokeMethod(st->owner, [st, notifyIds, done]() {
                LocalGatewayClient *owner = nullptr;
                {
                    QMutexLocker lk(&st->mutex);
                    if (st->destroyed || !st->owner) return;
                    owner = st->owner;
                }
                for (const QString &nid : notifyIds) {
                    if (!done.resultPayload.isEmpty()) {
                        Q_EMIT owner->jobResultReady(nid, done.resultPayload);
                    }
                    Q_EMIT owner->jobReconciled(nid, done.status, done.error);
                }
            }, Qt::QueuedConnection);
        }
    }).detach();
}

void LocalGatewayClient::reconcileJob(const QString &jobId)
{
    auto st = m_state;
    JobState js;
    bool found = false;
    {
        QMutexLocker lock(&st->mutex);
        if (st->jobs.contains(jobId)) {
            js = st->jobs.value(jobId);
            found = true;
        }
    }
    auto fire = [st, jobId, js, found]() {
        LocalGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        if (found && js.status != QLatin1String("Running")) {
            if (!js.resultPayload.isEmpty()) {
                Q_EMIT owner->jobResultReady(jobId, js.resultPayload);
            }
            Q_EMIT owner->jobReconciled(jobId, js.status, js.error);
        } else {
            Q_EMIT owner->jobReconciled(jobId, QStringLiteral("Running"), QString());
        }
    };
    if (QThread::currentThread() == thread()) fire();
    else QMetaObject::invokeMethod(this, fire, Qt::QueuedConnection);
}

void LocalGatewayClient::cancelJob(const QString &jobId)
{
    auto st = m_state;
    {
        QMutexLocker lock(&st->mutex);
        st->jobs[jobId].cancelled = true;
        st->jobs[jobId].status = QStringLiteral("Cancelled");
    }
    auto fire = [st, jobId]() {
        LocalGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        Q_EMIT owner->jobCancelled(jobId, true, QString());
    };
    if (QThread::currentThread() == thread()) fire();
    else QMetaObject::invokeMethod(this, fire, Qt::QueuedConnection);
}

void LocalGatewayClient::refundCredits(const QString &jobId)
{
    auto st = m_state;
    auto fire = [st, jobId]() {
        LocalGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        Q_EMIT owner->creditsRefunded(jobId, true, QString());
    };
    if (QThread::currentThread() == thread()) fire();
    else QMetaObject::invokeMethod(this, fire, Qt::QueuedConnection);
}

/* ==================== HttpByokGatewayClient ==================== */

HttpByokGatewayClient::HttpByokGatewayClient(QObject *parent)
    : AssistGatewayClient(parent)
    , m_state(std::make_shared<SharedState>())
{
    m_state->owner = this;
}

HttpByokGatewayClient::~HttpByokGatewayClient()
{
    QMutexLocker lock(&m_state->mutex);
    m_state->destroyed = true;
    m_state->owner = nullptr;
}

int HttpByokGatewayClient::networkDispatchCount() const
{
    QMutexLocker lock(&m_state->mutex);
    return m_state->networkDispatches;
}

void HttpByokGatewayClient::reserveCredits(const QString &jobId, int /*amountCents*/, const QString & /*currency*/, const QString & /*idempotencyKey*/)
{
    auto st = m_state;
    const QString key = ByokKeyStore::loadKey(m_providerId, m_keyStoreOverride);
    const bool hasKey = !key.trimmed().isEmpty();
    const QString pid = m_providerId;
    QMetaObject::invokeMethod(this, [st, jobId, hasKey, pid]() {
        HttpByokGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        if (!hasKey) {
            Q_EMIT owner->creditsReserved(jobId, false,
                QStringLiteral("No encrypted BYOK API key saved for provider '%1'.").arg(pid));
        } else {
            Q_EMIT owner->creditsReserved(jobId, true, QString());
        }
    }, Qt::QueuedConnection);
}

void HttpByokGatewayClient::dispatchJob(
    const QString &jobId,
    const QString &taskType,
    const QString &summary,
    const QString &idempotencyKey,
    const QJsonObject &payload)
{
    auto st = m_state;
    {
        QMutexLocker lock(&st->mutex);
        if (!idempotencyKey.isEmpty() && st->idempotencyToJob.contains(idempotencyKey)) {
            const QString prevId = st->idempotencyToJob.value(idempotencyKey);
            if (st->jobs.contains(prevId)) {
                const JobState cached = st->jobs.value(prevId);
                st->jobs.insert(jobId, cached);
                if (cached.status == QLatin1String("Running")) {
                    st->idempotencyFollowers[idempotencyKey].append(jobId);
                }
                if (st->owner) {
                    QMetaObject::invokeMethod(st->owner, [st, jobId, cached]() {
                        HttpByokGatewayClient *owner = nullptr;
                        {
                            QMutexLocker lk(&st->mutex);
                            if (st->destroyed || !st->owner) return;
                            owner = st->owner;
                        }
                        Q_EMIT owner->jobDispatched(jobId, true, QString());
                        if (cached.status != QLatin1String("Running")) {
                            if (!cached.resultPayload.isEmpty()) Q_EMIT owner->jobResultReady(jobId, cached.resultPayload);
                            Q_EMIT owner->jobReconciled(jobId, cached.status, cached.error);
                        }
                    }, Qt::QueuedConnection);
                }
                return;
            }
        }
    }

    const QString apiKey = sanitizeHeaderValue(ByokKeyStore::loadKey(m_providerId, m_keyStoreOverride)).trimmed();
    if (apiKey.isEmpty()) {
        const QString pid = m_providerId;
        QMetaObject::invokeMethod(this, [st, jobId, pid]() {
            HttpByokGatewayClient *owner = nullptr;
            {
                QMutexLocker lk(&st->mutex);
                if (st->destroyed || !st->owner) return;
                owner = st->owner;
            }
            Q_EMIT owner->jobDispatched(jobId, false, QStringLiteral("Missing BYOK key for '%1'.").arg(pid));
        }, Qt::QueuedConnection);
        return;
    }

    {
        QMutexLocker lock(&st->mutex);
        if (!idempotencyKey.isEmpty()) {
            st->idempotencyToJob.insert(idempotencyKey, jobId);
        }
        st->jobs.insert(jobId, JobState{});
        ++st->networkDispatches;
    }

    QString targetUrl = m_endpointUrl.trimmed();
    const QString pidLow = m_providerId.toLower();
    if (targetUrl.isEmpty()) {
        if (pidLow == QLatin1String("anthropic")) {
            targetUrl = QStringLiteral("https://api.anthropic.com/v1/messages");
        } else if (pidLow == QLatin1String("gemini")) {
            targetUrl = QStringLiteral("https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent");
        } else if (pidLow == QLatin1String("flux_bfl")) {
            targetUrl = QStringLiteral("https://api.bfl.ai/v1/flux-kontext-pro");
        } else {
            targetUrl = QStringLiteral("https://api.openai.com/v1/chat/completions");
        }
    }

    QMetaObject::invokeMethod(this, [st, jobId]() {
        HttpByokGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        Q_EMIT owner->jobDispatched(jobId, true, QString());
    }, Qt::QueuedConnection);

    const QString pid = m_providerId;
    const QString model = m_modelName;
    const QString blobsRoot = m_blobsRoot;
    const QString cleanIdemp = sanitizeHeaderValue(idempotencyKey);

    std::thread([st, jobId, idempotencyKey, cleanIdemp, taskType, summary, payload, apiKey, targetUrl, pid, pidLow, model, blobsRoot]() {
        QString extraHeaders;
        if (pidLow == QLatin1String("anthropic")) {
            extraHeaders += QStringLiteral("x-api-key: ") + apiKey + QStringLiteral("\r\nanthropic-version: 2023-06-01\r\n");
        } else if (pidLow == QLatin1String("gemini")) {
            extraHeaders += QStringLiteral("x-goog-api-key: ") + apiKey + QStringLiteral("\r\n");
        } else if (pidLow == QLatin1String("flux_bfl")) {
            extraHeaders += QStringLiteral("x-key: ") + apiKey + QStringLiteral("\r\n");
        } else {
            extraHeaders += QStringLiteral("Authorization: Bearer ") + apiKey + QStringLiteral("\r\n");
        }
        if (!cleanIdemp.isEmpty()) {
            extraHeaders += QStringLiteral("Idempotency-Key: ") + cleanIdemp + QStringLiteral("\r\n");
        }

        QJsonObject reqBody = payload;
        reqBody.remove(QStringLiteral("taskType"));
        if (pidLow == QLatin1String("gemini")) {
            if (!reqBody.contains(QStringLiteral("contents"))) {
                reqBody = QJsonObject{
                    {QStringLiteral("contents"), QJsonArray{
                        QJsonObject{{QStringLiteral("parts"), QJsonArray{
                            QJsonObject{{QStringLiteral("text"), summary}}
                        }}}
                    }}
                };
            }
        } else if (pidLow == QLatin1String("anthropic")) {
            if (!reqBody.contains(QStringLiteral("model")) || reqBody.value(QStringLiteral("model")).toString() == QLatin1String("gpt-4o-mini")) {
                reqBody.insert(QStringLiteral("model"),
                    (model.isEmpty() || model == QLatin1String("gpt-4o-mini")) ? QStringLiteral("claude-sonnet-4-20250514") : model);
            }
            if (!reqBody.contains(QStringLiteral("max_tokens"))) {
                reqBody.insert(QStringLiteral("max_tokens"), 1024);
            }
            if (!reqBody.contains(QStringLiteral("messages"))) {
                reqBody.insert(QStringLiteral("messages"), QJsonArray{
                    QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), summary}}
                });
            }
        } else if (pidLow == QLatin1String("flux_bfl")) {
            reqBody.remove(QStringLiteral("messages"));
            if (!reqBody.contains(QStringLiteral("prompt"))) {
                reqBody.insert(QStringLiteral("prompt"), summary);
            }
        } else {
            if (!reqBody.contains(QStringLiteral("model"))) {
                reqBody.insert(QStringLiteral("model"), model);
            }
            if (!reqBody.contains(QStringLiteral("prompt")) && !reqBody.contains(QStringLiteral("messages"))) {
                reqBody.insert(QStringLiteral("messages"), QJsonArray{
                    QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), summary}}
                });
            }
        }

        const HttpResponse resp = LocalHttpClient::postJsonWithHeaders(targetUrl, reqBody, extraHeaders, 45000);
        JobState done;
        if (!resp.ok) {
            done.status = (resp.statusCode == 429 || resp.statusCode >= 500 || resp.statusCode == 0)
                ? QStringLiteral("FailedRetryable")
                : QStringLiteral("Failed");
            const QString snippet = extractBodySnippet(resp.body);
            done.error = snippet.isEmpty() ? resp.error : QStringLiteral("%1: %2").arg(resp.error, snippet);
        } else {
            const QJsonDocument jdoc = QJsonDocument::fromJson(resp.body);
            QJsonObject resultObj = jdoc.isObject() ? jdoc.object() : QJsonObject{};
            resultObj.insert(QStringLiteral("provider"), pid);
            resultObj.insert(QStringLiteral("taskType"), taskType);

            bool propWriteFailed = false;
            /* Handle prop_to_3d_glb: save base64 GLB bytes into blobs/ with ai_prop provenance tag */
            if (taskType.contains(QLatin1String("prop_to_3d"), Qt::CaseInsensitive)
                || taskType.contains(QLatin1String("glb"), Qt::CaseInsensitive)) {
                const QString glbB64 = resultObj.value(QStringLiteral("glbBase64")).toString();
                if (!glbB64.isEmpty() && !blobsRoot.isEmpty()) {
                    const QByteArray glbBytes = QByteArray::fromBase64(glbB64.toLatin1());
                    if (glbBytes.isEmpty()) {
                        propWriteFailed = true;
                        done.status = QStringLiteral("Failed");
                        done.error = QStringLiteral("Decoded prop_to_3d GLB payload was empty.");
                    } else {
                        const QString sha = QString::fromLatin1(QCryptographicHash::hash(glbBytes, QCryptographicHash::Sha256).toHex()).left(16);
                        QDir().mkpath(blobsRoot);
                        const QString outPath = QDir(blobsRoot).filePath(QStringLiteral("ai_prop_%1.glb").arg(sha));
                        QSaveFile sf(outPath);
                        if (sf.open(QIODevice::WriteOnly) && sf.write(glbBytes) == glbBytes.size() && sf.commit()) {
                            resultObj.insert(QStringLiteral("savedGlbPath"), outPath);
                            resultObj.insert(QStringLiteral("provenanceTag"), QStringLiteral("byok_ai_prop_") + pid);
                        } else {
                            propWriteFailed = true;
                            done.status = QStringLiteral("Failed");
                            done.error = QStringLiteral("Failed saving decoded prop_to_3d GLB to blobs/.");
                        }
                    }
                }
            }
            if (!propWriteFailed) {
                done.status = QStringLiteral("Succeeded");
                done.resultPayload = resultObj;
            }
        }

        QList<QString> notifyIds;
        {
            QMutexLocker lock(&st->mutex);
            if (st->destroyed || !st->owner) return;
            if (!st->jobs.contains(jobId) || !st->jobs[jobId].cancelled) {
                st->jobs.insert(jobId, done);
                notifyIds.append(jobId);
            }
            if (!idempotencyKey.isEmpty()) {
                const QList<QString> followers = st->idempotencyFollowers.take(idempotencyKey);
                for (const QString &fid : followers) {
                    if (!st->jobs.contains(fid) || !st->jobs[fid].cancelled) {
                        st->jobs.insert(fid, done);
                        notifyIds.append(fid);
                    }
                }
            }
            if (notifyIds.isEmpty()) return;
            QMetaObject::invokeMethod(st->owner, [st, notifyIds, done]() {
                HttpByokGatewayClient *owner = nullptr;
                {
                    QMutexLocker lk(&st->mutex);
                    if (st->destroyed || !st->owner) return;
                    owner = st->owner;
                }
                for (const QString &nid : notifyIds) {
                    if (!done.resultPayload.isEmpty()) {
                        Q_EMIT owner->jobResultReady(nid, done.resultPayload);
                    }
                    Q_EMIT owner->jobReconciled(nid, done.status, done.error);
                }
            }, Qt::QueuedConnection);
        }
    }).detach();
}

void HttpByokGatewayClient::reconcileJob(const QString &jobId)
{
    auto st = m_state;
    JobState js;
    bool found = false;
    {
        QMutexLocker lock(&st->mutex);
        if (st->jobs.contains(jobId)) {
            js = st->jobs.value(jobId);
            found = true;
        }
    }
    QMetaObject::invokeMethod(this, [st, jobId, js, found]() {
        HttpByokGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        if (found && js.status != QLatin1String("Running")) {
            if (!js.resultPayload.isEmpty()) Q_EMIT owner->jobResultReady(jobId, js.resultPayload);
            Q_EMIT owner->jobReconciled(jobId, js.status, js.error);
        } else {
            Q_EMIT owner->jobReconciled(jobId, QStringLiteral("Running"), QString());
        }
    }, Qt::QueuedConnection);
}

void HttpByokGatewayClient::cancelJob(const QString &jobId)
{
    auto st = m_state;
    {
        QMutexLocker lock(&st->mutex);
        st->jobs[jobId].cancelled = true;
        st->jobs[jobId].status = QStringLiteral("Cancelled");
    }
    QMetaObject::invokeMethod(this, [st, jobId]() {
        HttpByokGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        Q_EMIT owner->jobCancelled(jobId, true, QString());
    }, Qt::QueuedConnection);
}

void HttpByokGatewayClient::refundCredits(const QString &jobId)
{
    auto st = m_state;
    QMetaObject::invokeMethod(this, [st, jobId]() {
        HttpByokGatewayClient *owner = nullptr;
        {
            QMutexLocker lk(&st->mutex);
            if (st->destroyed || !st->owner) return;
            owner = st->owner;
        }
        Q_EMIT owner->creditsRefunded(jobId, true, QString());
    }, Qt::QueuedConnection);
}

} // namespace CrowAi
