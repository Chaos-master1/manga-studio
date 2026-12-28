#pragma once

#include "../app/DocumentModel.h"

#include <QImage>
#include <QList>
#include <array>

namespace CrowAi
{

/* Standard 17-point COCO / MoveNet anatomical landmark in normalized [0..1] image space. */
struct Keypoint2D
{
    float x = 0.0f;
    float y = 0.0f;
    float score = 0.0f;
};

/* Wave 30: DWPose / COCO-WholeBody 133-keypoint landmark bundle */
struct WholeBody133Keypoints
{
    std::array<Keypoint2D, 17> body{};
    std::array<Keypoint2D, 21> leftHand{};
    std::array<Keypoint2D, 21> rightHand{};
    std::array<Keypoint2D, 68> face{};
    bool hasHands = false;
    bool hasFace = false;
};

struct WholeBodySolveResult
{
    QList<Panel3DBoneRotation> boneRotations;
    QString detectedExpression = QStringLiteral("neutral");
    float expressionWeight = 0.0f;
    int solvedBodyBones = 0;
    int solvedFingerBones = 0;
};

/* C++20 anatomical kinematics solver adapted from yeemachine/kalidokit (poseSolver.ts).
 * Translates 2D/estimated keypoints into smoothed, joint-clamped VRM NormalizedBoneRig
 * Euler rotations in degrees (zero twisted skeletons across VRM 0.0 and VRM 1.0). */
class KalidoPoseSolver
{
public:
    static QList<Panel3DBoneRotation> solveVrmPoseFromKeypoints(
        const std::array<Keypoint2D, 17> &kp,
        float minConfidence = 0.18f);

    static WholeBodySolveResult solveWholeBody133(
        const WholeBody133Keypoints &wb,
        float minConfidence = 0.18f);

    static QImage drawSkeletonOverlay(
        const QImage &sourceImage,
        const std::array<Keypoint2D, 17> &kp,
        float minConfidence = 0.18f);

    static QImage drawWholeBodyOverlay(
        const QImage &sourceImage,
        const WholeBody133Keypoints &wb,
        float minConfidence = 0.18f);
};

} // namespace CrowAi
