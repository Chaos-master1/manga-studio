#pragma once

#include "VrmTypes.h"

#include <QMap>
#include <QMatrix4x4>
#include <QString>
#include <QVector3D>
#include <vector>

namespace Render3D
{

struct JoltWindParams
{
    QVector3D windDir = QVector3D(1.0f, 0.12f, 0.28f);
    float windStrength = 1.0f;
    QVector3D gravity = QVector3D(0.0f, -9.81f, 0.0f);
    int subSteps = 24;
    float stiffness = 0.72f;
    float damping = 0.35f;
};

struct JoltChainResult
{
    bool success = false;
    int simulatedBodies = 0;
    int activeColliders = 0;
    int collisionContacts = 0;
    float maxTipDisplacementM = 0.0f;
    QMap<int, QMatrix4x4> nodeWorldOverrides;
    QString summary;
};

/* Wave 29A: Real C++20 JoltPhysics hair/ribbon/cloth secondary motion & collision solver.
 * Runs deterministically on a single-threaded JPH::PhysicsSystem with narrowphase capsule/sphere
 * collision resolution against character anatomy and JPH::SoftBodySharedSettings cloth patches. */
class JoltClothHairSolver
{
public:
    static JoltChainResult solveCharacterSecondaryMotion(
        const VrmModel &model,
        const std::vector<QMatrix4x4> &baseNodeWorlds,
        const JoltWindParams &params = {});

    static bool simulateClothPatch(
        int gridW,
        int gridH,
        float widthM,
        float heightM,
        const QVector3D &windVec,
        const QVector3D &obstacleCenter,
        float obstacleRadius,
        std::vector<QVector3D> &outVertices,
        int *outContacts = nullptr);
};

} // namespace Render3D
