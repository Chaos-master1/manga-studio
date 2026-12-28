#pragma once

#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QRectF>
#include <QSize>
#include <QString>

class Panel3DManager;
struct PanelNode;
struct ProjectDocument;

namespace CrowAi
{

struct FaceDetailRegion
{
    QString characterId;
    QString displayName;
    QRectF normalizedCropBox; // [0..1] square-in-px portrait crop box
    QString prompt;           // pure solo single-character portrait prompt
    double strength = 0.52;
    int seed = -1;
};

struct DiffusionProbeStatus
{
    bool comfyUiReachable = false;
    QString comfyUrl = QStringLiteral("http://127.0.0.1:8188");
    bool mangaSidecarReachable = false;
    QString mangaSidecarUrl = QStringLiteral("http://127.0.0.1:8788");
    QString mangaSidecarDevice;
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
    /* Crow Studio v11.0: Local RTX Neural Manga Sidecar parameters */
    int targetWidth = 0;
    int targetHeight = 0;
    int seed = -1;
    double depthScale = 0.55;
    double cannyScale = 0.45;
    double depthEnd = 0.0;
    double cannyEnd = 0.0;
    double regionalSplitX = 0.50;
    QList<FaceDetailRegion> faceRegions;
};

struct ControlNetShotTuning
{
    double depthScale = 0.46;
    double cannyScale = 0.34;
    double depthEnd = 0.72;
    double cannyEnd = 0.56;
    QString shotClass = QStringLiteral("medium");
};

struct DiffusionFinishResult
{
    bool success = false;
    QString backendUsed;
    QString errorMessage;
    double edgeIoU = 1.0;
    int facesRefined = 0;
    bool regionalModeUsed = false;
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

    /* Crow Studio v11.0: Built-in RTX Neural Manga Sidecar (Animagine XL 4.0 + Dual ControlNet) */
    static QString defaultMangaSidecarUrl();
    static QSize snapSdxlBucket(int w, int h);
    static ControlNetShotTuning recommendControlNetTuning(const PanelNode &panel);
    static QString buildMangaPromptForPanel(
        const PanelNode &panel,
        const ProjectDocument &doc,
        const QString &stylePreset);
    static QStringList buildRegionalPromptsForPanel(
        const PanelNode &panel,
        const ProjectDocument &doc,
        const QString &stylePreset);
    static QList<FaceDetailRegion> buildFaceDetailerTargetsForPanel(
        const PanelNode &panel,
        const ProjectDocument &doc,
        const QString &stylePreset,
        Panel3DManager &mgr,
        int targetW,
        int targetH,
        int baseSeed = -1);
    static void preparePromptsForSidecar(const QList<QPair<QString, QString>> &promptStylePairs);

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
