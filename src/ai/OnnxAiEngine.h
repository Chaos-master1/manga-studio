#pragma once

#include "KalidoPoseSolver.h"
#include "../app/DocumentModel.h"

#include <QImage>
#include <QList>
#include <QString>
#include <QVector>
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

struct DetectedMangaRegion
{
    QRectF normalizedRect; // Page-normalized [0..1]
    int classId = 0;       // 0=bubble, 1=text_bubble, 2=text_free
    float confidence = 0.0f;
    QString label;
};

struct TextDetectionResult
{
    bool success = false;
    QString errorMessage;
    QString executionProvider;
    qint64 elapsedMs = 0;
    QList<DetectedMangaRegion> regions;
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
    static void shutdown();
    static bool downloadModel(const QString &modelKey, QString *errorOut = nullptr);
    static int downloadAllMissingModels(QString *errorOut = nullptr);

    static PoseEstimationResult estimatePoseFromImage(const QImage &photo);
    /* Decode a COCO-WholeBody 133-point vector (133*3 floats, x/y/score in image-normalized
     * coordinates) into WholeBody133Keypoints: body 0..16, leftHand 91..111, rightHand 112..132.
     * Face points (23..90) are intentionally not exposed to the solver: KalidoPoseSolver expects
     * dlib-68 ordering, which differs from COCO face ordering, so hasFace stays false here.
     * Pure function (no IO) so it is unit-testable without model weights. */
    static bool decodeCocoWholeBody133(const QVector<float> &normalized133, WholeBody133Keypoints &out);
    /* Run the DWPose whole-body ONNX model (dwpose_wholebody registry entry) on a photo.
     * The same 133-point contract accepts a future RTMW3D model swapped in via the registry.
     * Returns false with errorOut set when weights are missing or inference fails. */
    static bool estimateWholeBodyKeypoints(const QImage &photo, WholeBody133Keypoints &out,
                                           QString &providerOut, QString &errorOut);
    static WholeBodySolveResult estimateWholeBodyPose(const QImage &photo);
    static NeuralImageResult colorizeMangaPanel(
        const QImage &bwPanel,
        bool preserveSharpInk = true,
        double chromaBoost = 1.35);
    static NeuralImageResult upscaleImage4x(const QImage &inputImage);

    /* Wave 16A: Monocular Backdrop Depth (Depth-Anything ONNX or structural prior),
     * Smart Foreground Cutout (BiRefNet/U2Net/MobileSAM ONNX or edge-aware segmentation),
     * and Manga Cleanup Inpainting (LaMa-Manga ONNX or boundary diffusion solver). */
    static NeuralImageResult estimateBackdropDepth(const QImage &backdropImage);
    static NeuralImageResult extractForegroundMask(const QImage &inputImage, QImage *outCutoutRgba = nullptr);
    static NeuralImageResult inpaintRegion(const QImage &inputImage, const QImage &maskGray8);

    /* Wave 27: 1-Click Real Photo -> Published Manga Background (Depth + Structural Ink + 45° Halftone) */
    static NeuralImageResult convertPhotoToMangaBackdrop(const QImage &photo, int toneStyle = 0);

    /* Wave 43: DirectML RT-DETR Comic Text & Speech Balloon Detector (comic_text_detector.onnx) */
    static TextDetectionResult detectMangaTextAndBalloons(const QImage &pageImage, float scoreThreshold = 0.35f);

    static double computeStructuralEdgeIoU(const QImage &referenceImg, const QImage &candidateImg);
    static QImage compositeBackgroundOnly(
        const QImage &originalPanel,
        const QImage &aiPanel,
        const QImage &characterMask);
};

} // namespace CrowAi
