#pragma once

#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>

namespace CrowAi
{

struct DiffusionProbeStatus
{
    bool comfyUiReachable = false;
    QString comfyUrl = QStringLiteral("http://127.0.0.1:8188");
    bool sdCppCliFound = false;
    QString sdCppExePath;
    bool hasLocalCheckpoint = false;
    QString checkpointPath;
    QString summary;
};

struct DiffusionFinishRequest
{
    QImage inkLayer;
    QImage compositeImage;
    QImage characterMask;
    QImage depthMap;
    QImage normalMap;
    QImage instanceIdMap;
    QImage openPoseMap;
    QString stylePreset = QStringLiteral("Published Manga Ink");
    QString prompt = QStringLiteral("masterpiece, anime manga illustration, crisp ink lines, atmospheric lighting");
    QString checkpointPath;
    QString controlNetPath;
    QString ipAdapterPath;
    QStringList regionalPrompts;
    bool protectCharacterMask = true;
    double strength = 0.55;
};

struct DiffusionFinishResult
{
    bool success = false;
    QString backendUsed;
    QString errorMessage;
    double edgeIoU = 1.0;
    QImage outputImage;
};

/* §24 Local Diffusion Finish Bridge:
 * Probes running ComfyUI (http://127.0.0.1:8188) and leejet/stable-diffusion.cpp
 * CLI executables (`sd.exe` / `sd-cli.exe`), enforcing character mask protection
 * and Structural-Agreement Edge IoU verification. */
class LocalDiffusionBridge
{
public:
    static DiffusionProbeStatus probeRuntime();
    static DiffusionFinishResult runFinish(const DiffusionFinishRequest &req);

    /* Crow Studio v10.0: ComfyUI model auto-discovery & Multi-ControlNet workflow chaining */
    static QStringList parseComfyObjectInfoChoices(
        const QByteArray &objectInfoJson,
        const QString &nodeClass,
        const QString &inputKey);
    static QString selectBestAnimeCheckpoint(const QStringList &choices);
    static QJsonObject buildComfyMultiControlNetWorkflow(
        const QString &ckptName,
        const QString &baseImageName,
        const QString &prompt,
        const QString &negativePrompt,
        double denoiseStrength,
        const QList<QPair<QString, QString>> &controlNetPairs);
};

} // namespace CrowAi
