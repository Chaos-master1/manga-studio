#include "LocalDiffusionBridge.h"
#include "LocalHttpClient.h"
#include "OnnxAiEngine.h"
#include "../render3d/WicImageCodec.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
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
            QStringLiteral("--strength"), QString::number(req.strength, 'f', 2),
            QStringLiteral("--steps"), QStringLiteral("16"),
            QStringLiteral("-o"), outPath
        };
        proc.start(st.sdCppExePath, args);
        const bool finished = proc.waitForFinished(180000);
        const QImage loaded = (finished && proc.exitCode() == 0)
            ? Render3D::WicImageCodec::loadFromFile(outPath)
            : QImage();
        QFile::remove(inPath);
        QFile::remove(outPath);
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
        out.errorMessage = QStringLiteral("sd.cpp failed: %1").arg(QString::fromUtf8(proc.readAllStandardError()));
        return out;
    }

    /* Path B: ComfyUI Local REST API (/upload/image + /prompt) */
    if (st.comfyUiReachable) {
        const QString tmpIn = QDir::temp().filePath(QStringLiteral("crow_comfy_in.png"));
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
        out.errorMessage = QStringLiteral("ComfyUI server reachable at %1, uploaded panel cleanly; select a saved ComfyUI API workflow template or use built-in ONNX Colorize/Upscale.").arg(st.comfyUrl);
        out.backendUsed = QStringLiteral("ComfyUI");
        return out;
    }

    out.errorMessage = QStringLiteral("No external ComfyUI (:8188) or sd.cpp checkpoint active. Place a .gguf/.safetensors model in '%1' or launch ComfyUI — or use the built-in 1-click ONNX Auto-Colorize & 4x Upscale tools!")
        .arg(OnnxAiEngine::modelsDirectory());
    return out;
}

} // namespace CrowAi
