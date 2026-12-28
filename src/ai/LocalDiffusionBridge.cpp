#include "LocalDiffusionBridge.h"
#include "LocalHttpClient.h"
#include "OnnxAiEngine.h"
#include "../app/DocumentModel.h"
#include "../render3d/WicImageCodec.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <cmath>
#include <limits>

namespace CrowAi
{
namespace
{

QString findExecutable(const QStringList &names)
{
    for (const QString &name : names) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            return found;
        }
    }
    const QString modelsDir = OnnxAiEngine::modelsDirectory();
    const QString appDir = QDir(modelsDir).filePath(QStringLiteral("../bin"));
    for (const QString &name : names) {
        const QString cand = QDir(appDir).filePath(name);
        if (QFileInfo::exists(cand)) {
            return QFileInfo(cand).absoluteFilePath();
        }
    }
    return {};
}

QString findFirstCheckpoint(const QString &explicitPath)
{
    if (!explicitPath.isEmpty() && QFileInfo::exists(explicitPath)) {
        return explicitPath;
    }
    const QDir modelsDir(OnnxAiEngine::modelsDirectory());
    const QStringList patterns = {QStringLiteral("*.gguf"), QStringLiteral("*.safetensors")};
    const QFileInfoList hits = modelsDir.entryInfoList(patterns, QDir::Files);
    if (!hits.isEmpty()) {
        return hits.first().absoluteFilePath();
    }
    return {};
}

QString encodeImagePngBase64(const QImage &img)
{
    if (img.isNull()) return {};
    const QString tmp = QDir::temp().filePath(
        QStringLiteral("crow_b64_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(10)));
    if (!Render3D::WicImageCodec::savePng(img, tmp)) {
        return {};
    }
    QFile f(tmp);
    QByteArray bytes;
    if (f.open(QIODevice::ReadOnly)) {
        bytes = f.readAll();
        f.close();
    }
    QFile::remove(tmp);
    return QString::fromLatin1(bytes.toBase64());
}

} // namespace

QString LocalDiffusionBridge::defaultMangaSidecarUrl()
{
    const QByteArray env = qgetenv("CROW_MANGA_RENDERER_URL");
    QString url = env.isEmpty()
        ? QStringLiteral("http://127.0.0.1:8788")
        : QString::fromUtf8(env).trimmed();
    while (url.endsWith(QLatin1Char('/'))) url.chop(1);
    return url;
}

QSize LocalDiffusionBridge::snapSdxlBucket(int w, int h)
{
    static const QSize kBuckets[] = {
        QSize(1024, 1024),
        QSize(1152, 896),
        QSize(1216, 832),
        QSize(1344, 768),
        QSize(896, 1152),
        QSize(832, 1216),
        QSize(768, 1344),
    };
    const double target = static_cast<double>(qMax(64, w)) / static_cast<double>(qMax(64, h));
    QSize best = kBuckets[0];
    double bestDiff = std::numeric_limits<double>::max();
    for (const QSize &b : kBuckets) {
        const double diff = std::abs((static_cast<double>(b.width()) / static_cast<double>(b.height())) - target);
        if (diff < bestDiff) {
            bestDiff = diff;
            best = b;
        }
    }
    return best;
}

QString LocalDiffusionBridge::buildMangaPromptForPanel(
    const PanelNode &panel,
    const ProjectDocument &doc,
    const QString &stylePreset)
{
    QStringList tags;
    const PanelScene3D &sc = panel.scene3d;
    int realChars = 0;
    for (const Panel3DCharacter &ch : sc.characters) {
        if (ch.vrmFilePath.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
            continue;
        }
        ++realChars;
        const QString vlow = ch.vrmFilePath.toLower();
        const QString nlow = ch.displayName.toLower();
        if (vlow.contains(QLatin1String("shojo")) || nlow.contains(QLatin1String("witness")) || nlow.contains(QLatin1String("girl"))) {
            tags << QStringLiteral("1girl, expressive anime girl, long hair, school uniform");
        } else if (vlow.contains(QLatin1String("ronin")) || nlow.contains(QLatin1String("ronin"))) {
            tags << QStringLiteral("1boy, ronin swordsman, dark haori coat, samurai attire");
        } else {
            tags << QStringLiteral("1boy, anime male protagonist, messy black hair, dark coat, scarf");
        }
        if (!ch.posePreset.trimmed().isEmpty()) {
            const QString p = ch.posePreset.toLower();
            if (p.contains(QLatin1String("katana"))) tags << QStringLiteral("drawing sword, dynamic action pose, motion lines");
            else if (p.contains(QLatin1String("pointing"))) tags << QStringLiteral("pointing at viewer, intense gaze, foreshortening");
            else if (p.contains(QLatin1String("victory")) || p.contains(QLatin1String("peace"))) tags << QStringLiteral("peace sign, turning head, gentle breeze");
            else if (p.contains(QLatin1String("confident"))) tags << QStringLiteral("standing, confident stance, wind blowing hair");
            else tags << ch.posePreset.toLower();
        }
        if (!ch.expressionPreset.trimmed().isEmpty()) {
            const QString e = ch.expressionPreset.toLower();
            if (e.contains(QLatin1String("angry"))) tags << QStringLiteral("angry, furrowed brows, sharp eyes, shouting");
            else if (e.contains(QLatin1String("smirk"))) tags << QStringLiteral("smirk, confident eyes");
            else if (e.contains(QLatin1String("shock")) || e.contains(QLatin1String("surpris"))) tags << QStringLiteral("surprised, wide eyes");
            else tags << e;
        }
    }
    if (realChars == 0) {
        tags << QStringLiteral("scenery, dramatic establishing manga panel");
    }

    for (const StagePropItem &pr : sc.props) {
        const QString pk = pr.propKey.toLower();
        if (pk.contains(QLatin1String("katana"))) tags << QStringLiteral("holding katana, gleaming blade");
        else if (pk.contains(QLatin1String("torii"))) tags << QStringLiteral("shinto shrine, torii gate, stone steps, lantern");
        else if (pk.contains(QLatin1String("alley")) || pk.contains(QLatin1String("street"))) tags << QStringLiteral("japanese city alley, neon reflections, power lines");
    }
    for (const Panel3DCharacter &ch : sc.characters) {
        if (ch.vrmFilePath.contains(QLatin1String("rooftop_fence"), Qt::CaseInsensitive)) {
            tags << QStringLiteral("school rooftop, chain-link fence, dramatic sky clouds, city skyline");
        } else if (ch.vrmFilePath.contains(QLatin1String("torii_gate"), Qt::CaseInsensitive)) {
            tags << QStringLiteral("shinto shrine, torii gate, lantern, dramatic dusk");
        }
    }

    const QString cam = sc.camera.preset.toLower();
    if (cam.contains(QLatin1String("low-angle")) || cam.contains(QLatin1String("dutch"))) {
        tags << QStringLiteral("from below, dutch angle");
    } else if (cam.contains(QLatin1String("close-up")) || cam.contains(QLatin1String("bust"))) {
        tags << QStringLiteral("upper body, close-up");
    } else if (cam.contains(QLatin1String("wide"))) {
        tags << QStringLiteral("wide shot");
    } else if (cam.contains(QLatin1String("three-quarter"))) {
        tags << QStringLiteral("cowboy shot");
    }

    Q_UNUSED(doc);
    const QString sLow = stylePreset.toLower();
    if (sLow.contains(QLatin1String("webtoon")) || sLow.contains(QLatin1String("color"))) {
        tags << QStringLiteral("vibrant rim light");
    } else if (sLow.contains(QLatin1String("seinen")) || sLow.contains(QLatin1String("gritty"))) {
        tags << QStringLiteral("heavy crosshatching");
    } else {
        tags << QStringLiteral("g-pen ink");
    }
    return tags.join(QStringLiteral(", "));
}

void LocalDiffusionBridge::preparePromptsForSidecar(const QList<QPair<QString, QString>> &promptStylePairs)
{
    if (promptStylePairs.isEmpty()) return;
    const QString url = defaultMangaSidecarUrl();
    const HttpResponse hr = LocalHttpClient::get(url + QStringLiteral("/health"), 350);
    if (!hr.ok) return;
    QJsonArray items;
    for (const auto &p : promptStylePairs) {
        items.append(QJsonObject{
            {QStringLiteral("prompt"), p.first},
            {QStringLiteral("style_preset"), p.second}
        });
    }
    (void)LocalHttpClient::postJson(
        url + QStringLiteral("/prepare-prompts"),
        QJsonObject{{QStringLiteral("items"), items}},
        60000);
}

DiffusionProbeStatus LocalDiffusionBridge::probeRuntime()
{
    DiffusionProbeStatus st;
    st.mangaSidecarUrl = defaultMangaSidecarUrl();
    const HttpResponse mr = LocalHttpClient::get(st.mangaSidecarUrl + QStringLiteral("/health"), 350);
    if (mr.ok) {
        const QJsonObject mj = QJsonDocument::fromJson(mr.body).object();
        if (mj.value(QStringLiteral("status")).toString() == QLatin1String("ok")) {
            st.mangaSidecarReachable = true;
            st.mangaSidecarDevice = mj.value(QStringLiteral("device")).toString();
        }
    }
    const HttpResponse r = LocalHttpClient::get(st.comfyUrl + QStringLiteral("/system_stats"), 450);
    st.comfyUiReachable = r.ok;
    st.sdCppExePath = findExecutable({QStringLiteral("sd-cli.exe"), QStringLiteral("sd.exe")});
    st.sdCppCliFound = !st.sdCppExePath.isEmpty();
    st.checkpointPath = findFirstCheckpoint(QString());
    st.hasLocalCheckpoint = !st.checkpointPath.isEmpty();

    if (st.mangaSidecarReachable) {
        st.summary = QStringLiteral("Neural Manga Sidecar Online (%1 · %2)")
            .arg(st.mangaSidecarUrl, st.mangaSidecarDevice.isEmpty() ? QStringLiteral("CUDA") : st.mangaSidecarDevice);
    } else if (st.comfyUiReachable) {
        st.summary = QStringLiteral("ComfyUI Local Server Connected (127.0.0.1:8188)");
    } else if (st.sdCppCliFound && st.hasLocalCheckpoint) {
        st.summary = QStringLiteral("stable-diffusion.cpp CLI + Local Weights Ready");
    } else if (st.sdCppCliFound) {
        st.summary = QStringLiteral("sd.exe Ready (Place .gguf/.safetensors checkpoint in models/)");
    } else {
        st.summary = QStringLiteral("ONNX Local Engine Active; RTX Manga Sidecar (:8788) / ComfyUI optional");
    }
    return st;
}

DiffusionFinishResult LocalDiffusionBridge::runFinish(const DiffusionFinishRequest &req)
{
    DiffusionFinishResult out;
    if (req.compositeImage.isNull() && req.inkLayer.isNull()) {
        out.errorMessage = QStringLiteral("No input panel image provided.");
        return out;
    }
    const QImage baseImg = req.compositeImage.isNull() ? req.inkLayer : req.compositeImage;
    const DiffusionProbeStatus st = probeRuntime();
    const QString ckpt = findFirstCheckpoint(req.checkpointPath);

    /* Path A0: Crow Neural Manga Renderer Sidecar (Animagine XL 4.0 + Dual ControlNet) */
    if (st.mangaSidecarReachable) {
        QJsonObject payload{
            {QStringLiteral("prompt"), req.prompt},
            {QStringLiteral("style_preset"), req.stylePreset},
            {QStringLiteral("depth_scale"), req.depthScale},
            {QStringLiteral("canny_scale"), req.cannyScale},
            {QStringLiteral("seed"), req.seed},
            {QStringLiteral("output_width"), req.targetWidth > 0 ? req.targetWidth : baseImg.width()},
            {QStringLiteral("output_height"), req.targetHeight > 0 ? req.targetHeight : baseImg.height()}
        };
        const QString compB64 = encodeImagePngBase64(baseImg);
        if (!compB64.isEmpty()) payload.insert(QStringLiteral("composite_b64"), compB64);
        if (!req.depthMap.isNull()) {
            const QString db = encodeImagePngBase64(req.depthMap);
            if (!db.isEmpty()) payload.insert(QStringLiteral("depth_b64"), db);
        }
        if (!req.inkLayer.isNull()) {
            const QString ib = encodeImagePngBase64(req.inkLayer);
            if (!ib.isEmpty()) payload.insert(QStringLiteral("ink_b64"), ib);
        }
        if (!req.openPoseMap.isNull()) {
            const QString pb = encodeImagePngBase64(req.openPoseMap);
            if (!pb.isEmpty()) payload.insert(QStringLiteral("openpose_b64"), pb);
        }

        const HttpResponse mr = LocalHttpClient::postJson(
            st.mangaSidecarUrl + QStringLiteral("/render-panel"),
            payload,
            300000);
        if (!mr.ok) {
            out.errorMessage = QStringLiteral("Neural Manga Sidecar error: %1").arg(mr.error);
            out.backendUsed = QStringLiteral("Neural Manga Sidecar");
            return out;
        }
        const QJsonObject mj = QJsonDocument::fromJson(mr.body).object();
        const QByteArray imgBytes = QByteArray::fromBase64(mj.value(QStringLiteral("image_b64")).toString().toLatin1());
        const QImage loaded = Render3D::WicImageCodec::loadFromMemory(imgBytes);
        if (loaded.isNull()) {
            out.errorMessage = QStringLiteral("Neural Manga Sidecar returned invalid PNG image.");
            out.backendUsed = QStringLiteral("Neural Manga Sidecar");
            return out;
        }
        out.outputImage = (req.protectCharacterMask && !req.characterMask.isNull())
            ? OnnxAiEngine::compositeBackgroundOnly(baseImg, loaded, req.characterMask)
            : loaded;
        out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(
            req.inkLayer.isNull() ? baseImg : req.inkLayer,
            out.outputImage);
        out.backendUsed = mj.value(QStringLiteral("backend")).toString(QStringLiteral("Animagine XL 4.0 + Dual ControlNet"));
        out.success = true;
        return out;
    }

    /* Path A: stable-diffusion.cpp CLI (pure C++/GGML, zero Python) */
    if (st.sdCppCliFound && !ckpt.isEmpty()) {
        const QString tmpBase = QDir::temp().filePath(
            QStringLiteral("crow_sd_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
        const QString inPath = tmpBase + QStringLiteral("_in.png");
        const QString outPath = tmpBase + QStringLiteral("_out.png");
        if (!Render3D::WicImageCodec::savePng(baseImg, inPath)) {
            out.errorMessage = QStringLiteral("Failed to stage temporary PNG for sd.cpp.");
            return out;
        }
        QProcess proc;
        QStringList args{
            QStringLiteral("-m"), ckpt,
            QStringLiteral("-i"), inPath,
            QStringLiteral("-p"), req.prompt,
            QStringLiteral("-n"), QStringLiteral("blurry, distorted anatomy, watermark, lowres"),
            QStringLiteral("--strength"), QString::number(req.strength, 'f', 2),
            QStringLiteral("--steps"), QStringLiteral("16"),
            QStringLiteral("-o"), outPath
        };
        QString cnImgPath;
        if (!req.controlNetPath.isEmpty() && QFileInfo::exists(req.controlNetPath)) {
            const QImage cnSrc = !req.depthMap.isNull() ? req.depthMap : (!req.openPoseMap.isNull() ? req.openPoseMap : req.inkLayer);
            if (!cnSrc.isNull()) {
                cnImgPath = tmpBase + QStringLiteral("_cn.png");
                if (Render3D::WicImageCodec::savePng(cnSrc, cnImgPath)) {
                    args << QStringLiteral("--control-net") << req.controlNetPath
                         << QStringLiteral("--control-image") << cnImgPath
                         << QStringLiteral("--control-strength") << QStringLiteral("0.85");
                }
            }
        }
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(st.sdCppExePath, args);
        QByteArray procLog;
        QElapsedTimer procTimer;
        procTimer.start();
        bool timedOut = false;
        while (proc.state() != QProcess::NotRunning) {
            proc.waitForReadyRead(100);
            if (procLog.size() < 262144) {
                procLog.append(proc.readAll());
            } else {
                (void)proc.readAll();
            }
            if (procTimer.elapsed() > 180000) {
                timedOut = true;
                proc.kill();
                proc.waitForFinished(3000);
                break;
            }
        }
        if (procLog.size() < 262144) {
            procLog.append(proc.readAll());
        }
        const bool okExit = !timedOut && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
        const QImage loaded = okExit ? Render3D::WicImageCodec::loadFromFile(outPath) : QImage();
        QFile::remove(inPath);
        QFile::remove(outPath);
        if (!cnImgPath.isEmpty()) QFile::remove(cnImgPath);
        if (!loaded.isNull()) {
            out.outputImage = (req.protectCharacterMask && !req.characterMask.isNull())
                ? OnnxAiEngine::compositeBackgroundOnly(baseImg, loaded, req.characterMask)
                : loaded;
            out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(
                req.inkLayer.isNull() ? baseImg : req.inkLayer,
                out.outputImage);
            out.backendUsed = QStringLiteral("stable-diffusion.cpp");
            out.success = true;
            return out;
        }
        out.errorMessage = timedOut
            ? QStringLiteral("sd.cpp timed out after 180s.")
            : QStringLiteral("sd.cpp failed: %1").arg(QString::fromUtf8(procLog.right(512)));
        return out;
    }

    /* Path B: ComfyUI Local REST API (/upload/image -> /prompt -> /history -> /view) */
    if (st.comfyUiReachable) {
        const QString tmpIn = QDir::temp().filePath(
            QStringLiteral("crow_comfy_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
        if (!Render3D::WicImageCodec::savePng(baseImg, tmpIn)) {
            out.errorMessage = QStringLiteral("Failed to write temp image for ComfyUI.");
            return out;
        }
        QFile f(tmpIn);
        QByteArray pngBytes;
        if (f.open(QIODevice::ReadOnly)) {
            pngBytes = f.readAll();
            f.close();
        }
        QFile::remove(tmpIn);
        const QString boundary = QStringLiteral("----CrowBoundary7MA4YWxkTrZu0gW");
        QByteArray mp;
        mp.append("--" + boundary.toLatin1() + "\r\n");
        mp.append("Content-Disposition: form-data; name=\"image\"; filename=\"crow_panel.png\"\r\n");
        mp.append("Content-Type: image/png\r\n\r\n");
        mp.append(pngBytes);
        mp.append("\r\n--" + boundary.toLatin1() + "--\r\n");
        const HttpResponse up = LocalHttpClient::postRaw(
            st.comfyUrl + QStringLiteral("/upload/image"),
            mp,
            QStringLiteral("multipart/form-data; boundary=") + boundary,
            15000);
        if (!up.ok) {
            out.errorMessage = QStringLiteral("ComfyUI /upload/image failed: %1").arg(up.error);
            return out;
        }
        const QJsonObject upObj = QJsonDocument::fromJson(up.body).object();
        const QString uploadedName = upObj.value(QStringLiteral("name")).toString(QStringLiteral("crow_panel.png"));
        QString ckptName = !ckpt.isEmpty() ? QFileInfo(ckpt).fileName() : QString();
        if (ckptName.isEmpty()) {
            const HttpResponse oi = LocalHttpClient::get(st.comfyUrl + QStringLiteral("/object_info/CheckpointLoaderSimple"), 1500);
            if (oi.ok) {
                ckptName = selectBestAnimeCheckpoint(
                    parseComfyObjectInfoChoices(oi.body, QStringLiteral("CheckpointLoaderSimple"), QStringLiteral("ckpt_name")));
            }
            if (ckptName.isEmpty()) {
                ckptName = QStringLiteral("model.safetensors");
            }
        }

        /* Auto-discover installed ControlNets and chain Depth + OpenPose + Lineart when available */
        QList<QPair<QString, QString>> cnPairs;
        auto uploadCondImage = [&](const QImage &condImg, const QString &tag) -> QString {
            if (condImg.isNull()) return {};
            const QString tmpCond = QDir::temp().filePath(
                QStringLiteral("crow_comfy_%1_%2.png").arg(tag, QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
            if (!Render3D::WicImageCodec::savePng(condImg, tmpCond)) return {};
            QFile cf(tmpCond);
            QByteArray condBytes;
            if (cf.open(QIODevice::ReadOnly)) { condBytes = cf.readAll(); cf.close(); }
            QFile::remove(tmpCond);
            if (condBytes.isEmpty()) return {};
            QByteArray cmp;
            cmp.append("--" + boundary.toLatin1() + "\r\n");
            cmp.append("Content-Disposition: form-data; name=\"image\"; filename=\"crow_" + tag.toUtf8() + ".png\"\r\n");
            cmp.append("Content-Type: image/png\r\n\r\n");
            cmp.append(condBytes);
            cmp.append("\r\n--" + boundary.toLatin1() + "--\r\n");
            const HttpResponse cup = LocalHttpClient::postRaw(
                st.comfyUrl + QStringLiteral("/upload/image"),
                cmp,
                QStringLiteral("multipart/form-data; boundary=") + boundary,
                15000);
            if (!cup.ok) return {};
            return QJsonDocument::fromJson(cup.body).object().value(QStringLiteral("name")).toString();
        };

        if (!req.controlNetPath.isEmpty()) {
            const QImage condImg = !req.depthMap.isNull()
                ? req.depthMap
                : (!req.openPoseMap.isNull() ? req.openPoseMap : (!req.normalMap.isNull() ? req.normalMap : req.inkLayer));
            const QString cnName = uploadCondImage(condImg, QStringLiteral("cond"));
            if (!cnName.isEmpty()) {
                cnPairs.append({ QFileInfo(req.controlNetPath).fileName(), cnName });
            }
        } else {
            const HttpResponse cnInfo = LocalHttpClient::get(st.comfyUrl + QStringLiteral("/object_info/ControlNetLoader"), 1500);
            if (cnInfo.ok) {
                const QStringList cnChoices = parseComfyObjectInfoChoices(
                    cnInfo.body, QStringLiteral("ControlNetLoader"), QStringLiteral("control_net_name"));
                auto pickCn = [&](const QStringList &keys) -> QString {
                    for (const QString &c : cnChoices) {
                        for (const QString &k : keys) {
                            if (c.contains(k, Qt::CaseInsensitive)) return c;
                        }
                    }
                    return {};
                };
                if (!req.depthMap.isNull()) {
                    const QString m = pickCn({ QStringLiteral("depth") });
                    const QString n = m.isEmpty() ? QString() : uploadCondImage(req.depthMap, QStringLiteral("depth"));
                    if (!n.isEmpty()) cnPairs.append({ m, n });
                }
                if (!req.openPoseMap.isNull()) {
                    const QString m = pickCn({ QStringLiteral("openpose"), QStringLiteral("pose") });
                    const QString n = m.isEmpty() ? QString() : uploadCondImage(req.openPoseMap, QStringLiteral("pose"));
                    if (!n.isEmpty()) cnPairs.append({ m, n });
                }
                if (!req.inkLayer.isNull()) {
                    const QString m = pickCn({ QStringLiteral("lineart"), QStringLiteral("canny"), QStringLiteral("scribble") });
                    const QString n = m.isEmpty() ? QString() : uploadCondImage(req.inkLayer, QStringLiteral("lineart"));
                    if (!n.isEmpty()) cnPairs.append({ m, n });
                }
            }
        }

        const QJsonObject workflow = buildComfyMultiControlNetWorkflow(
            ckptName,
            uploadedName,
            req.prompt,
            QStringLiteral("blurry, distorted anatomy, watermark, lowres"),
            req.strength,
            cnPairs);
        const HttpResponse pr = LocalHttpClient::postJson(
            st.comfyUrl + QStringLiteral("/prompt"),
            QJsonObject{{QStringLiteral("prompt"), workflow}},
            15000);
        if (!pr.ok) {
            out.errorMessage = QStringLiteral("ComfyUI /prompt rejected workflow (%1). Ensure checkpoint '%2' is installed in ComfyUI.").arg(pr.error, ckptName);
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        const QString promptId = QJsonDocument::fromJson(pr.body).object().value(QStringLiteral("prompt_id")).toString();
        if (promptId.isEmpty()) {
            out.errorMessage = QStringLiteral("ComfyUI returned empty prompt_id.");
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        /* Poll /history/<promptId> up to 60s */
        QString outFilename;
        QString outSubfolder;
        bool comfyError = false;
        const QString histUrl = st.comfyUrl + QStringLiteral("/history/") + QString::fromUtf8(QUrl::toPercentEncoding(promptId));
        for (int attempt = 0; attempt < 120; ++attempt) {
            const HttpResponse hr = LocalHttpClient::get(histUrl, 3000);
            if (hr.ok) {
                const QJsonObject histRoot = QJsonDocument::fromJson(hr.body).object();
                if (histRoot.contains(promptId)) {
                    const QJsonObject entry = histRoot.value(promptId).toObject();
                    const QString statusStr = entry.value(QStringLiteral("status")).toObject().value(QStringLiteral("status_str")).toString();
                    if (statusStr.compare(QLatin1String("error"), Qt::CaseInsensitive) == 0) {
                        comfyError = true;
                        break;
                    }
                    const QJsonObject outputs = entry.value(QStringLiteral("outputs")).toObject();
                    for (auto it = outputs.begin(); it != outputs.end(); ++it) {
                        const QJsonArray imgs = it.value().toObject().value(QStringLiteral("images")).toArray();
                        if (!imgs.isEmpty()) {
                            outFilename = imgs.first().toObject().value(QStringLiteral("filename")).toString();
                            outSubfolder = imgs.first().toObject().value(QStringLiteral("subfolder")).toString();
                            break;
                        }
                    }
                    if (!outFilename.isEmpty()) break;
                }
            }
            QThread::msleep(500);
        }
        if (comfyError) {
            out.errorMessage = QStringLiteral("ComfyUI reported execution error for prompt %1.").arg(promptId);
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        if (outFilename.isEmpty()) {
            out.errorMessage = QStringLiteral("ComfyUI prompt %1 timed out before producing an output image.").arg(promptId);
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        QUrl viewQUrl(st.comfyUrl + QStringLiteral("/view"));
        QUrlQuery vq;
        vq.addQueryItem(QStringLiteral("filename"), outFilename);
        vq.addQueryItem(QStringLiteral("subfolder"), outSubfolder);
        vq.addQueryItem(QStringLiteral("type"), QStringLiteral("output"));
        viewQUrl.setQuery(vq);
        const HttpResponse vr = LocalHttpClient::get(viewQUrl.toString(QUrl::FullyEncoded), 15000);
        const QImage loaded = vr.ok ? Render3D::WicImageCodec::loadFromMemory(vr.body) : QImage();
        if (loaded.isNull()) {
            out.errorMessage = QStringLiteral("ComfyUI /view download failed for %1.").arg(outFilename);
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        out.outputImage = (req.protectCharacterMask && !req.characterMask.isNull())
            ? OnnxAiEngine::compositeBackgroundOnly(baseImg, loaded, req.characterMask)
            : loaded;
        out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(
            req.inkLayer.isNull() ? baseImg : req.inkLayer,
            out.outputImage);
        out.backendUsed = QStringLiteral("ComfyUI");
        out.success = true;
        return out;
    }

    /* Path C: Built-in local Mangaka Finishing Pass (zero external Python/server required) */
    const bool wantsColor = req.stylePreset.contains(QLatin1String("color"), Qt::CaseInsensitive)
                         || req.stylePreset.contains(QLatin1String("webtoon"), Qt::CaseInsensitive);
    if (wantsColor) {
        const NeuralImageResult colRes = OnnxAiEngine::colorizeMangaPanel(baseImg, true, 1.38);
        if (colRes.success && !colRes.outputImage.isNull()) {
            out.outputImage = (req.protectCharacterMask && !req.characterMask.isNull())
                ? OnnxAiEngine::compositeBackgroundOnly(baseImg, colRes.outputImage, req.characterMask)
                : colRes.outputImage;
            out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(req.inkLayer.isNull() ? baseImg : req.inkLayer, out.outputImage);
            out.backendUsed = QStringLiteral("Built-In ONNX Colorizer (%1)").arg(colRes.executionProvider);
            out.success = true;
            return out;
        }
    }

    /* Published Manga Ink local finish: adaptive contrast + crisp 45° halftone + pure #000 ink overlay.
     * Wave 33b: Detect already-halftoned binary B&W inputs and apply a 5x5 low-pass de-screen first so
     * midtone screentones are cleanly re-screened instead of crushed into solid black. */
    QImage inkFinishInput = baseImg;
    {
        const QImage probe = baseImg.convertToFormat(QImage::Format_RGBA8888);
        const int pw = probe.width();
        const int ph = probe.height();
        if (pw >= 16 && ph >= 16) {
            qint64 extremePx = 0;
            qint64 flipCnt = 0;
            qint64 sampleCnt = 0;
            qint64 edgePairs = 0;
            for (int y = 0; y < ph; y += 2) {
                const uchar *row = probe.constScanLine(y);
                int prevBin = -1;
                for (int x = 0; x < pw; x += 2) {
                    const int lum = (row[x * 4 + 0] * 299 + row[x * 4 + 1] * 587 + row[x * 4 + 2] * 114) / 1000;
                    ++sampleCnt;
                    if (lum < 15 || lum > 240) ++extremePx;
                    const int bin = (lum < 128) ? 0 : 1;
                    if (prevBin >= 0) {
                        ++edgePairs;
                        if (bin != prevBin) ++flipCnt;
                    }
                    prevBin = bin;
                }
            }
            const double extremeFrac = static_cast<double>(extremePx) / std::max<qint64>(1, sampleCnt);
            const double flipFrac = static_cast<double>(flipCnt) / std::max<qint64>(1, edgePairs);
            if (extremeFrac > 0.78 && flipFrac > 0.14) {
                QImage descreened(pw, ph, QImage::Format_RGBA8888);
                for (int y = 0; y < ph; ++y) {
                    uchar *dst = descreened.scanLine(y);
                    const int y0 = std::max(0, y - 2), y1 = std::min(ph - 1, y + 2);
                    for (int x = 0; x < pw; ++x) {
                        const int x0 = std::max(0, x - 2), x1 = std::min(pw - 1, x + 2);
                        int sumR = 0, sumG = 0, sumB = 0, cnt = 0;
                        for (int yy = y0; yy <= y1; ++yy) {
                            const uchar *sr = probe.constScanLine(yy);
                            for (int xx = x0; xx <= x1; ++xx) {
                                sumR += sr[xx * 4 + 0];
                                sumG += sr[xx * 4 + 1];
                                sumB += sr[xx * 4 + 2];
                                ++cnt;
                            }
                        }
                        dst[x * 4 + 0] = static_cast<uchar>(sumR / std::max(1, cnt));
                        dst[x * 4 + 1] = static_cast<uchar>(sumG / std::max(1, cnt));
                        dst[x * 4 + 2] = static_cast<uchar>(sumB / std::max(1, cnt));
                        dst[x * 4 + 3] = 255;
                    }
                }
                inkFinishInput = descreened;
            }
        }
    }

    const NeuralImageResult inkRes = OnnxAiEngine::convertPhotoToMangaBackdrop(inkFinishInput, 0);
    if (inkRes.success && !inkRes.outputImage.isNull()) {
        auto overlayInk = [&](QImage &target) {
            if (!req.inkLayer.isNull()) {
                const QImage inkScaled = (req.inkLayer.size() == target.size())
                    ? req.inkLayer.convertToFormat(QImage::Format_RGBA8888)
                    : req.inkLayer.scaled(target.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
                for (int y = 0; y < target.height(); ++y) {
                    const uchar *ir = inkScaled.constScanLine(y);
                    uchar *dr = target.scanLine(y);
                    for (int x = 0; x < target.width(); ++x) {
                        const float a = ir[x * 4 + 3] / 255.0f;
                        const float lum = 0.299f * ir[x * 4 + 0] + 0.587f * ir[x * 4 + 1] + 0.114f * ir[x * 4 + 2];
                        const float inkAlpha = a * std::clamp((200.0f - lum) / 200.0f, 0.0f, 1.0f);
                        if (inkAlpha > 0.08f) {
                            dr[x * 4 + 0] = static_cast<uchar>(std::round(dr[x * 4 + 0] * (1.0f - inkAlpha)));
                            dr[x * 4 + 1] = static_cast<uchar>(std::round(dr[x * 4 + 1] * (1.0f - inkAlpha)));
                            dr[x * 4 + 2] = static_cast<uchar>(std::round(dr[x * 4 + 2] * (1.0f - inkAlpha)));
                        }
                    }
                }
            }
        };

        QImage combined = inkRes.outputImage.convertToFormat(QImage::Format_RGBA8888);
        overlayInk(combined);
        const bool useCharMask = req.protectCharacterMask && !req.characterMask.isNull();
        out.outputImage = useCharMask
            ? OnnxAiEngine::compositeBackgroundOnly(baseImg, combined, req.characterMask)
            : combined;
        if (req.inkLayer.isNull() && !useCharMask) {
            out.edgeIoU = inkRes.edgeIoU;
        } else {
            QImage structuralEval = OnnxAiEngine::convertPhotoToMangaBackdrop(inkFinishInput, 1).outputImage.convertToFormat(QImage::Format_RGBA8888);
            overlayInk(structuralEval);
            if (useCharMask) {
                structuralEval = OnnxAiEngine::compositeBackgroundOnly(baseImg, structuralEval, req.characterMask);
            }
            out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(req.inkLayer.isNull() ? baseImg : req.inkLayer, structuralEval);
        }
        out.backendUsed = QStringLiteral("Built-In Mangaka Ink Finish");
        out.success = true;
        return out;
    }

    out.errorMessage = QStringLiteral("Local finishing pass failed.");
    return out;
}

QStringList LocalDiffusionBridge::parseComfyObjectInfoChoices(
    const QByteArray &objectInfoJson,
    const QString &nodeClass,
    const QString &inputKey)
{
    QStringList out;
    const QJsonDocument jd = QJsonDocument::fromJson(objectInfoJson);
    if (!jd.isObject()) return out;
    const QJsonObject clsObj = jd.object().value(nodeClass).toObject();
    const QJsonObject reqInputs = clsObj.value(QStringLiteral("input")).toObject().value(QStringLiteral("required")).toObject();
    const QJsonArray spec = reqInputs.value(inputKey).toArray();
    if (spec.isEmpty()) return out;
    const QJsonArray choices = spec.first().toArray();
    for (const QJsonValue &v : choices) {
        const QString s = v.toString().trimmed();
        if (!s.isEmpty()) out.append(s);
    }
    return out;
}

QString LocalDiffusionBridge::selectBestAnimeCheckpoint(const QStringList &choices)
{
    const QStringList prefs = {
        QStringLiteral("illustrious"), QStringLiteral("noob"), QStringLiteral("animagine"),
        QStringLiteral("pony"), QStringLiteral("manga"), QStringLiteral("anime"), QStringLiteral("sdxl")
    };
    for (const QString &pref : prefs) {
        for (const QString &c : choices) {
            if (c.contains(pref, Qt::CaseInsensitive)) return c;
        }
    }
    return choices.isEmpty() ? QString() : choices.first();
}

QJsonObject LocalDiffusionBridge::buildComfyMultiControlNetWorkflow(
    const QString &ckptName,
    const QString &baseImageName,
    const QString &prompt,
    const QString &negativePrompt,
    double denoiseStrength,
    const QList<QPair<QString, QString>> &controlNetPairs)
{
    QJsonObject wf{
        {QStringLiteral("1"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("CheckpointLoaderSimple")},
            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("ckpt_name"), ckptName}}}
        }},
        {QStringLiteral("2"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("LoadImage")},
            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("image"), baseImageName}}}
        }},
        {QStringLiteral("3"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("VAEEncode")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("pixels"), QJsonArray{QStringLiteral("2"), 0}},
                {QStringLiteral("vae"), QJsonArray{QStringLiteral("1"), 2}}
            }}
        }},
        {QStringLiteral("4"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("CLIPTextEncode")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("text"), prompt},
                {QStringLiteral("clip"), QJsonArray{QStringLiteral("1"), 1}}
            }}
        }},
        {QStringLiteral("5"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("CLIPTextEncode")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("text"), negativePrompt},
                {QStringLiteral("clip"), QJsonArray{QStringLiteral("1"), 1}}
            }}
        }}
    };

    QJsonValue positiveCondRef = QJsonArray{QStringLiteral("4"), 0};
    int nextId = 9;
    for (const auto &pair : controlNetPairs) {
        if (pair.first.isEmpty() || pair.second.isEmpty()) continue;
        const QString loaderId = QString::number(nextId++);
        const QString imgId = QString::number(nextId++);
        const QString applyId = QString::number(nextId++);
        wf.insert(loaderId, QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("ControlNetLoader")},
            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("control_net_name"), pair.first}}}
        });
        wf.insert(imgId, QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("LoadImage")},
            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("image"), pair.second}}}
        });
        wf.insert(applyId, QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("ControlNetApply")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("conditioning"), positiveCondRef},
                {QStringLiteral("control_net"), QJsonArray{loaderId, 0}},
                {QStringLiteral("image"), QJsonArray{imgId, 0}},
                {QStringLiteral("strength"), 0.80}
            }}
        });
        positiveCondRef = QJsonArray{applyId, 0};
    }

    wf.insert(QStringLiteral("6"), QJsonObject{
        {QStringLiteral("class_type"), QStringLiteral("KSampler")},
        {QStringLiteral("inputs"), QJsonObject{
            {QStringLiteral("model"), QJsonArray{QStringLiteral("1"), 0}},
            {QStringLiteral("positive"), positiveCondRef},
            {QStringLiteral("negative"), QJsonArray{QStringLiteral("5"), 0}},
            {QStringLiteral("latent_image"), QJsonArray{QStringLiteral("3"), 0}},
            {QStringLiteral("seed"), 42},
            {QStringLiteral("steps"), 22},
            {QStringLiteral("cfg"), 6.5},
            {QStringLiteral("sampler_name"), QStringLiteral("euler")},
            {QStringLiteral("scheduler"), QStringLiteral("normal")},
            {QStringLiteral("denoise"), denoiseStrength}
        }}
    });
    wf.insert(QStringLiteral("7"), QJsonObject{
        {QStringLiteral("class_type"), QStringLiteral("VAEDecode")},
        {QStringLiteral("inputs"), QJsonObject{
            {QStringLiteral("samples"), QJsonArray{QStringLiteral("6"), 0}},
            {QStringLiteral("vae"), QJsonArray{QStringLiteral("1"), 2}}
        }}
    });
    wf.insert(QStringLiteral("8"), QJsonObject{
        {QStringLiteral("class_type"), QStringLiteral("SaveImage")},
        {QStringLiteral("inputs"), QJsonObject{
            {QStringLiteral("images"), QJsonArray{QStringLiteral("7"), 0}},
            {QStringLiteral("filename_prefix"), QStringLiteral("crow_out")}
        }}
    });
    return wf;
}

} // namespace CrowAi
