#include "MangaOcrEngine.h"
#include "LocalHttpClient.h"
#include "LocalStoryDirector.h"
#include "../render3d/WicImageCodec.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>

namespace CrowAi
{
namespace
{

bool isLikelyVisionModel(const QString &modelName)
{
    const QString lower = modelName.toLower();
    static const char *kHints[] = {
        "vl", "vision", "llava", "minicpm-v", "moondream",
        "gemma3", "pixtral", "qwen2.5vl", "qwen3-vl", "bakllava", "ocr"
    };
    for (const char *hint : kHints) {
        if (lower.contains(QLatin1String(hint))) {
            return true;
        }
    }
    return false;
}

QString cleanOcrText(QString raw)
{
    raw = raw.trimmed();
    if (raw.size() >= 2 && ((raw.startsWith(QLatin1Char('"')) && raw.endsWith(QLatin1Char('"')))
                            || (raw.startsWith(QLatin1Char('\'')) && raw.endsWith(QLatin1Char('\''))))) {
        raw = raw.mid(1, raw.size() - 2).trimmed();
    }
    if (raw.startsWith(QStringLiteral("```"))) {
        const qsizetype nl = raw.indexOf(QLatin1Char('\n'));
        if (nl > 0) raw = raw.mid(nl + 1);
        if (raw.endsWith(QStringLiteral("```"))) raw.chop(3);
        raw = raw.trimmed();
    }
    return raw;
}

} // namespace

QString MangaOcrEngine::detectOllamaVisionModel()
{
    const LocalLlmProbe probe = LocalStoryDirector::probeLocalLlms();
    if (!probe.ollamaReachable) {
        return {};
    }
    for (const QString &m : probe.ollamaModels) {
        if (isLikelyVisionModel(m)) {
            return m;
        }
    }
    return {};
}

BalloonOcrResult MangaOcrEngine::recognizeCropWithOllama(
    const QImage &crop,
    const QString &modelName,
    bool preferVerticalHint,
    int timeoutMs)
{
    BalloonOcrResult res;
    if (crop.isNull() || crop.width() < 8 || crop.height() < 8 || modelName.trimmed().isEmpty()) {
        return res;
    }

    QByteArray pngBytes;
    {
        QBuffer buf(&pngBytes);
        buf.open(QIODevice::WriteOnly);
        crop.save(&buf, "PNG");
    }
    if (pngBytes.isEmpty()) {
        return res;
    }

    const QString prompt = preferVerticalHint
        ? QStringLiteral("Transcribe ONLY the exact dialogue text inside this manga speech bubble (may be vertical Japanese). Output raw text only with no quotes, markdown, or explanation. If blank, output nothing.")
        : QStringLiteral("Transcribe ONLY the exact dialogue text inside this manga speech bubble. Output raw text only with no quotes, markdown, or explanation. If blank, output nothing.");

    const QJsonObject body{
        {QStringLiteral("model"), modelName.trimmed()},
        {QStringLiteral("prompt"), prompt},
        {QStringLiteral("images"), QJsonArray{QString::fromLatin1(pngBytes.toBase64())}},
        {QStringLiteral("stream"), false},
        {QStringLiteral("options"), QJsonObject{{QStringLiteral("temperature"), 0.0}}}
    };

    const HttpResponse resp = LocalHttpClient::postJson(
        QStringLiteral("http://127.0.0.1:11434/api/generate"),
        body,
        timeoutMs);
    if (!resp.ok || resp.statusCode >= 400) {
        return res;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(resp.body);
    if (!doc.isObject()) {
        return res;
    }
    res.text = cleanOcrText(doc.object().value(QStringLiteral("response")).toString());
    res.backendUsed = QStringLiteral("Ollama VLM (%1)").arg(modelName.trimmed());
    res.confidence = res.text.isEmpty() ? 0.0 : 0.85;
    res.success = true;
    return res;
}

bool MangaOcrEngine::parseSidecarOcrJson(
    const QJsonObject &json,
    int expectedCount,
    QStringList &textsOut,
    QString &errorOut)
{
    textsOut.clear();
    errorOut.clear();
    if (json.contains(QStringLiteral("error")) && !json.value(QStringLiteral("error")).toString().isEmpty()) {
        errorOut = json.value(QStringLiteral("error")).toString();
        return false;
    }
    const QJsonValue tv = json.value(QStringLiteral("texts"));
    if (!tv.isArray()) {
        errorOut = QStringLiteral("OCR sidecar JSON missing 'texts' array.");
        return false;
    }
    const QJsonArray arr = tv.toArray();
    if (expectedCount >= 0 && arr.size() != expectedCount) {
        errorOut = QStringLiteral("OCR sidecar returned %1 text(s), expected %2.")
            .arg(arr.size()).arg(expectedCount);
        return false;
    }
    for (const QJsonValue &v : arr) {
        if (!v.isString()) {
            errorOut = QStringLiteral("OCR sidecar 'texts' array contains a non-string entry.");
            return false;
        }
        textsOut.append(v.toString().trimmed());
    }
    return true;
}

bool MangaOcrEngine::runOcrSidecar(
    const QStringList &cropImagePaths,
    const QString &scriptPath,
    QStringList &textsOut,
    QString &errorOut,
    int timeoutMs)
{
    textsOut.clear();
    errorOut.clear();
    if (cropImagePaths.isEmpty()) {
        return true;
    }
    if (!QFileInfo::exists(scriptPath)) {
        errorOut = QStringLiteral("OCR sidecar script not found: %1").arg(scriptPath);
        return false;
    }

    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        errorOut = QStringLiteral("Failed to create temporary directory for OCR sidecar.");
        return false;
    }
    const QString manifestPath = tmp.filePath(QStringLiteral("manifest.json"));
    const QString outPath = tmp.filePath(QStringLiteral("ocr_out.json"));
    {
        QJsonArray cropsArr;
        for (const QString &p : cropImagePaths) {
            cropsArr.append(p);
        }
        QFile mf(manifestPath);
        if (!mf.open(QIODevice::WriteOnly)) {
            errorOut = QStringLiteral("Failed writing OCR manifest JSON.");
            return false;
        }
        mf.write(QJsonDocument(QJsonObject{{QStringLiteral("crops"), cropsArr}}).toJson(QJsonDocument::Compact));
        mf.close();
    }

    struct Launcher { QString exe; QStringList prefix; };
    QList<Launcher> launchers;
    if (!QStandardPaths::findExecutable(QStringLiteral("python")).isEmpty()) {
        launchers.append({QStringLiteral("python"), {}});
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("py")).isEmpty()) {
        launchers.append({QStringLiteral("py"), {QStringLiteral("-3")}});
    }
    if (launchers.isEmpty()) {
        errorOut = QStringLiteral("No Python interpreter ('python' or 'py') found in PATH.");
        return false;
    }

    bool started = false;
    int exitCode = -1;
    QByteArray stderrBuf;
    for (const Launcher &l : launchers) {
        QProcess proc;
        QStringList args = l.prefix;
        args << scriptPath << QStringLiteral("--manifest") << manifestPath << QStringLiteral("--out") << outPath;
        proc.start(l.exe, args);
        if (!proc.waitForStarted(5000)) {
            continue;
        }
        started = true;
        if (!proc.waitForFinished(timeoutMs)) {
            proc.kill();
            proc.waitForFinished(3000);
            errorOut = QStringLiteral("OCR sidecar timed out after %1 ms.").arg(timeoutMs);
            return false;
        }
        exitCode = proc.exitCode();
        stderrBuf = proc.readAllStandardError();
        break;
    }
    if (!started) {
        errorOut = QStringLiteral("Failed to launch Python OCR sidecar.");
        return false;
    }

    QFile outF(outPath);
    if (!outF.open(QIODevice::ReadOnly)) {
        errorOut = QStringLiteral("OCR sidecar exited %1 without writing output (%2).")
            .arg(exitCode).arg(QString::fromUtf8(stderrBuf.left(240)).trimmed());
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(outF.readAll());
    outF.close();
    if (!doc.isObject()) {
        errorOut = QStringLiteral("OCR sidecar output was not valid JSON.");
        return false;
    }
    return parseSidecarOcrJson(doc.object(), static_cast<int>(cropImagePaths.size()), textsOut, errorOut);
}

BatchOcrResult MangaOcrEngine::recognizeBalloons(
    const QList<QImage> &balloonCrops,
    bool preferVerticalHint,
    const QString &optionalSidecarScript)
{
    BatchOcrResult batch;
    batch.texts.reserve(balloonCrops.size());
    if (balloonCrops.isEmpty()) {
        return batch;
    }

    /* Tier 1: Local Ollama Vision LLM (skip when caller explicitly supplied a sidecar script) */
    if (optionalSidecarScript.trimmed().isEmpty()) {
        const QString visionModel = detectOllamaVisionModel();
        if (!visionModel.isEmpty()) {
            batch.usedOcr = true;
            batch.backendUsed = QStringLiteral("Ollama VLM (%1)").arg(visionModel);
            for (const QImage &crop : balloonCrops) {
                const BalloonOcrResult r = recognizeCropWithOllama(crop, visionModel, preferVerticalHint, 15000);
                batch.texts.append(r.success ? r.text : QString());
                if (r.success && !r.text.isEmpty()) {
                    ++batch.populatedCount;
                }
            }
            return batch;
        }
    }

    /* Tier 2: External Python OCR Sidecar (explicit path or env CROW_OCR_BACKEND_CMD) */
    QString scriptPath = optionalSidecarScript.trimmed();
    if (scriptPath.isEmpty() && !qEnvironmentVariable("CROW_OCR_BACKEND_CMD").trimmed().isEmpty()) {
        const QString cand = QDir::current().filePath(QStringLiteral("scripts/manga_ocr_sidecar.py"));
        if (QFileInfo::exists(cand)) {
            scriptPath = cand;
        }
    }
    if (!scriptPath.isEmpty() && QFileInfo::exists(scriptPath)) {
        QTemporaryDir tmp;
        if (tmp.isValid()) {
            QStringList paths;
            paths.reserve(balloonCrops.size());
            bool allSaved = true;
            for (int i = 0; i < balloonCrops.size(); ++i) {
                const QString p = tmp.filePath(QStringLiteral("crop_%1.png").arg(i));
                if (!Render3D::WicImageCodec::savePng(balloonCrops[i], p)) {
                    allSaved = false;
                    break;
                }
                paths.append(p);
            }
            if (allSaved) {
                QStringList ocrTexts;
                QString err;
                if (runOcrSidecar(paths, scriptPath, ocrTexts, err, 60000)) {
                    batch.usedOcr = true;
                    batch.backendUsed = QStringLiteral("OCR Sidecar");
                    batch.texts = ocrTexts;
                    for (const QString &t : ocrTexts) {
                        if (!t.trimmed().isEmpty()) ++batch.populatedCount;
                    }
                    return batch;
                }
                batch.errorMessage = err;
            }
        }
    }

    /* Tier 3: Clean offline fallback */
    batch.usedOcr = false;
    batch.backendUsed = QStringLiteral("Offline Placeholder");
    batch.texts.resize(balloonCrops.size());
    return batch;
}

} // namespace CrowAi
