#pragma once

#include "KalidoPoseSolver.h"
#include "../app/DocumentModel.h"

#include <QImage>
#include <QList>
#include <QString>
#include <array>

namespace CrowAi
{

struct OnnxModelInfo
{
    QString key;          // "movenet", "colorize", "upscale"
    QString displayName;
    QString fileName;
    QString url;
    QString fullPath;
    bool present = false;
    qint64 fileSizeBytes = 0;
};

struct OnnxRuntimeStatus
{
    bool onnxRuntimeAvailable = false;
    bool directMlCompiled = false;
    bool directMlActive = false;
    QString executionProviderName; // e.g. "DirectML GPU" or "CPU"
    QList<OnnxModelInfo> models;
    int readyModels() const;
};

struct PoseEstimationResult
{
    bool success = false;
    QString errorMessage;
    QString executionProvider;
    qint64 elapsedMs = 0;
    std::array<Keypoint2D, 17> keypoints{};
    QList<Panel3DBoneRotation> boneRotations;
    QImage overlayImage;
};

struct NeuralImageResult
{
    bool success = false;
    QString errorMessage;
    QString executionProvider;
    qint64 elapsedMs = 0;
    double edgeIoU = 1.0; // Structural agreement against input lineart (0..1)
    QImage outputImage;
};

/* Native C++20 ONNX Runtime neural engine supporting DirectML GPU acceleration
 * (with transparent CPU fallback) for:
 * 1) MoveNet SinglePose Thunder -> KalidoPoseSolver (Photo-to-3D-Pose)
 * 2) MangaColorizationV2 (5-channel B&W Manga -> Full Color)
 * 3) Real-ESRGAN General x4v3 (4x Anime/Manga Super-Resolution)
 * 4) Sobel Structural-Agreement Edge IoU Guard */
class OnnxAiEngine
{
public:
    static QString modelsDirectory();
    static OnnxRuntimeStatus inspectStatus();
    static bool downloadModel(const QString &modelKey, QString *errorOut = nullptr);
    static int downloadAllMissingModels(QString *errorOut = nullptr);

    static PoseEstimationResult estimatePoseFromImage(const QImage &photo);
    static NeuralImageResult colorizeMangaPanel(
        const QImage &bwPanel,
        bool preserveSharpInk = true);
    static NeuralImageResult upscaleImage4x(const QImage &inputImage);

    static double computeStructuralEdgeIoU(const QImage &referenceImg, const QImage &candidateImg);
    static QImage compositeBackgroundOnly(
        const QImage &originalPanel,
        const QImage &aiPanel,
        const QImage &characterMask);
};

} // namespace CrowAi
