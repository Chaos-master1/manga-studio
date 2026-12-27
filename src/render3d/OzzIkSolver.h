#pragma once

#include "VrmTypes.h"

#include <QQuaternion>
#include <QString>
#include <QVector3D>
#include <vector>

namespace Render3D
{

struct OzzAimResult
{
    bool reached = false;
    QQuaternion spineCorrection;
    QQuaternion neckCorrection;
    QQuaternion headCorrection;
    float initialAimErrorDeg = 180.0f;
    float finalAimErrorDeg = 180.0f;
};

struct OzzTwoBoneResult
{
    bool reached = false;
    QQuaternion startCorrection;
    QQuaternion midCorrection;
    float initialErrorMeters = 999.0f;
    float endErrorMeters = 999.0f;
};

/* Wave 37A: Data-oriented SIMD IK & Look-At powered by guillaumeblanc/ozz-animation
 * (IKAimJob + IKTwoBoneJob with Soften IK) operating directly on VrmModel node world matrices. */
class OzzIkSolver
{
public:
    /* Chains ozz::animation::IKAimJob across spine/chest -> neck -> head so the head tracks targetWorld. */
    static OzzAimResult solveHeadLookAt(
        const VrmModel &model,
        std::vector<QMatrix4x4> &nodeWorldMatrices,
        const QVector3D &targetWorld,
        float weight = 1.0f,
        float spineShare = 0.25f,
        float neckShare = 0.40f,
        float headShare = 1.0f);

    /* Runs ozz::animation::IKTwoBoneJob with Soften IK on a 3-joint limb chain (e.g. upperArm -> lowerArm -> hand). */
    static OzzTwoBoneResult solveLimbTwoBoneIk(
        const VrmModel &model,
        std::vector<QMatrix4x4> &nodeWorldMatrices,
        const QString &startBone,
        const QString &midBone,
        const QString &endBone,
        const QVector3D &targetWorld,
        const QVector3D &poleVectorWorld,
        float soften = 0.97f,
        float weight = 1.0f);
};

} // namespace Render3D
