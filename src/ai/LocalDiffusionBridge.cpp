#include "LocalDiffusionBridge.h"
#include "LocalHttpClient.h"
#include "OnnxAiEngine.h"
#include "../render3d/WicImageCodec.h"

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

} // namespace

DiffusionProbeStatus LocalDiffusionBridge::probeRuntime()
{
    DiffusionProbeStatus st;
    const HttpResponse r = LocalHttpClient::get(st.comfyUrl + QStringLiteral("/system_stats"), 450);
    st.comfyUiReachable = r.ok;
    st.sdCppExePath = findExecutable({QStringLiteral("sd-cli.exe"), QStringLiteral("sd.exe")});
    st.sdCppCliFound = !st.sdCppExePath.isEmpty();
    st.checkpointPath = findFirstCheckpoint(QString());
    st.hasLocalCheckpoint = !st.checkpointPath.isEmpty();

    if (st.comfyUiReachable) {
        st.summary = QStringLiteral("ComfyUI Local Server Connected (127.0.0.1:8188)");
    } else if (st.sdCppCliFound && st.hasLocalCheckpoint) {
        st.summary = QStringLiteral("stable-diffusion.cpp CLI + Local Weights Ready");
    } else if (st.sdCppCliFound) {
        st.summary = QStringLiteral("sd.exe Ready (Place .gguf/.safetensors checkpoint in models/)");
    } else {
        st.summary = QStringLiteral("ONNX Local Engine Active; ComfyUI (:8188) / sd.cpp optional");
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
        const QString ckptName = !ckpt.isEmpty() ? QFileInfo(ckpt).fileName() : QStringLiteral("model.safetensors");

        /* Submit conditioned img2img workflow graph to ComfyUI /prompt (with optional ControlNet pass) */
        QJsonValue positiveCondRef = QJsonArray{QStringLiteral("4"), 0};
        QJsonObject workflow{
            {QStringLiteral("1"), QJsonObject{
                {QStringLiteral("class_type"), QStringLiteral("CheckpointLoaderSimple")},
                {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("ckpt_name"), ckptName}}}
            }},
            {QStringLiteral("2"), QJsonObject{
                {QStringLiteral("class_type"), QStringLiteral("LoadImage")},
                {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("image"), uploadedName}}}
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
                    {QStringLiteral("text"), req.prompt},
                    {QStringLiteral("clip"), QJsonArray{QStringLiteral("1"), 1}}
                }}
            }},
            {QStringLiteral("5"), QJsonObject{
                {QStringLiteral("class_type"), QStringLiteral("CLIPTextEncode")},
                {QStringLiteral("inputs"), QJsonObject{
                    {QStringLiteral("text"), QStringLiteral("blurry, distorted anatomy, watermark")},
                    {QStringLiteral("clip"), QJsonArray{QStringLiteral("1"), 1}}
                }}
            }}
        };
        const QImage condImg = !req.depthMap.isNull()
            ? req.depthMap
            : (!req.openPoseMap.isNull() ? req.openPoseMap : (!req.normalMap.isNull() ? req.normalMap : QImage()));
        if (!req.controlNetPath.isEmpty() && !condImg.isNull()) {
            const QString tmpCond = QDir::temp().filePath(
                QStringLiteral("crow_comfy_cond_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
            if (Render3D::WicImageCodec::savePng(condImg, tmpCond)) {
                QFile cf(tmpCond);
                QByteArray condBytes;
                if (cf.open(QIODevice::ReadOnly)) {
                    condBytes = cf.readAll();
                    cf.close();
                }
                QFile::remove(tmpCond);
                if (!condBytes.isEmpty()) {
                    QByteArray cmp;
                    cmp.append("--" + boundary.toLatin1() + "\r\n");
                    cmp.append("Content-Disposition: form-data; name=\"image\"; filename=\"crow_cond.png\"\r\n");
                    cmp.append("Content-Type: image/png\r\n\r\n");
                    cmp.append(condBytes);
                    cmp.append("\r\n--" + boundary.toLatin1() + "--\r\n");
                    const HttpResponse cup = LocalHttpClient::postRaw(
                        st.comfyUrl + QStringLiteral("/upload/image"),
                        cmp,
                        QStringLiteral("multipart/form-data; boundary=") + boundary,
                        15000);
                    if (cup.ok) {
                        const QString condName = QJsonDocument::fromJson(cup.body).object()
                            .value(QStringLiteral("name")).toString(QStringLiteral("crow_cond.png"));
                        workflow.insert(QStringLiteral("9"), QJsonObject{
                            {QStringLiteral("class_type"), QStringLiteral("ControlNetLoader")},
                            {QStringLiteral("inputs"), QJsonObject{
                                {QStringLiteral("control_net_name"), QFileInfo(req.controlNetPath).fileName()}
                            }}
                        });
                        workflow.insert(QStringLiteral("10"), QJsonObject{
                            {QStringLiteral("class_type"), QStringLiteral("LoadImage")},
                            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("image"), condName}}}
                        });
                        workflow.insert(QStringLiteral("11"), QJsonObject{
                            {QStringLiteral("class_type"), QStringLiteral("ControlNetApply")},
                            {QStringLiteral("inputs"), QJsonObject{
                                {QStringLiteral("conditioning"), QJsonArray{QStringLiteral("4"), 0}},
                                {QStringLiteral("control_net"), QJsonArray{QStringLiteral("9"), 0}},
                                {QStringLiteral("image"), QJsonArray{QStringLiteral("10"), 0}},
                                {QStringLiteral("strength"), 0.85}
                            }}
                        });
                        positiveCondRef = QJsonArray{QStringLiteral("11"), 0};
                    }
                }
            }
        }
        workflow.insert(QStringLiteral("6"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("KSampler")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("model"), QJsonArray{QStringLiteral("1"), 0}},
                {QStringLiteral("positive"), positiveCondRef},
                {QStringLiteral("negative"), QJsonArray{QStringLiteral("5"), 0}},
                {QStringLiteral("latent_image"), QJsonArray{QStringLiteral("3"), 0}},
                {QStringLiteral("seed"), 42},
                {QStringLiteral("steps"), 18},
                {QStringLiteral("cfg"), 7.0},
                {QStringLiteral("sampler_name"), QStringLiteral("euler")},
                {QStringLiteral("scheduler"), QStringLiteral("normal")},
                {QStringLiteral("denoise"), req.strength}
            }}
        });
        workflow.insert(QStringLiteral("7"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("VAEDecode")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("samples"), QJsonArray{QStringLiteral("6"), 0}},
                {QStringLiteral("vae"), QJsonArray{QStringLiteral("1"), 2}}
            }}
        });
        workflow.insert(QStringLiteral("8"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("SaveImage")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("images"), QJsonArray{QStringLiteral("7"), 0}},
                {QStringLiteral("filename_prefix"), QStringLiteral("crow_out")}
            }}
        });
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

} // namespace CrowAi
