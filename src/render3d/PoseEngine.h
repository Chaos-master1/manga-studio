#pragma once

#include "VrmTypes.h"

#include <QMap>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QString>
#include <QStringList>
#include <vector>

namespace Render3D
{

struct CameraMatrices
{
    QMatrix4x4 view;
    QMatrix4x4 proj;      // Direct3D 11 depth [0..1], right-handed view space
    QMatrix4x4 viewProj;
    QVector3D eye = QVector3D(0.0f, 1.35f, 1.5f);
    QVector3D target = QVector3D(0.0f, 1.32f, 0.0f);
    float nearPlane = 0.05f;
    float farPlane = 45.0f;
};

struct EvaluatedMeshDraw
{
    int meshIndex = -1;
    int skinIndex = -1;
    QMatrix4x4 nodeWorld;
};

struct EvaluatedCharacter
{
    const VrmModel *model = nullptr;
    QMatrix4x4 instanceWorld;
    QVector3D headWorldPos = QVector3D(0.0f, 1.45f, 0.0f);
    QVector3D headForward = QVector3D(0.0f, 0.0f, 1.0f);
    QVector3D headRight = QVector3D(-1.0f, 0.0f, 0.0f);
    std::vector<QMatrix4x4> nodeWorldMatrices;
    /* Per-skin final bone matrices (up to 1024 per skin): world[joint] * IBM[joint] */
    std::vector<std::vector<QMatrix4x4>> skinJointMatrices;
    /* Mesh draw items derived from visible scene nodes */
    std::vector<EvaluatedMeshDraw> draws;
    /* Active expression morph weights keyed by (meshIndex << 16 | targetIndex) */
    QMap<quint64, float> activeMorphWeights;
};

class PoseEngine
{
public:
    static QStringList availablePosePresets();
    static QStringList availableHandPosePresets();
    static QStringList availableCameraPresets();
    static QStringList availableExpressionPresets();

    /* Returns normalized local humanoid bone rotations for a named pose preset + custom Euler overrides. */
    static QMap<QString, QQuaternion> buildPoseRotations(
        const QString &posePreset,
        const QList<PoseBoneRotation> &overrides = {});

    /* Returns 30-finger canonical VRM humanoid rotations for Left/Right hand grip presets. */
    static QMap<QString, QQuaternion> buildHandPoseRotations(
        const QString &leftHandPose,
        const QString &rightHandPose);

    /* Computes right-handed Direct3D 11 (z in [0,1]) camera matrices framing one or more characters. */
    static CameraMatrices computeCameraMatrices(
        const std::vector<PosedCharacterInstance> &characters,
        const Camera3DParams &camera,
        float aspectRatio);

    /* Returns sensible default camera parameters for a named camera preset. */
    static Camera3DParams presetCameraDefaults(const QString &presetName);

    /* Evaluates skeleton world matrices, 256-bone skinning matrices, and active expression morph weights. */
    static EvaluatedCharacter evaluateCharacter(const PosedCharacterInstance &instance);

    /* Helper for two-character manga composition (Shot-Reverse-Shot / Two-Shot). */
    static std::vector<PosedCharacterInstance> buildTwoCharStaging(
        const VrmModel *primaryModel,
        const VrmModel *secondaryModel,
        const QString &primaryPose,
        const QString &secondaryPose,
        bool reverseShot);

    /* Evaluates directional shadow view-projection matrix covering character bounds. */
    static QMatrix4x4 computeShadowViewProj(
        const std::vector<PosedCharacterInstance> &characters,
        float lightYawDeg,
        float lightPitchDeg);
};

} // namespace Render3D
