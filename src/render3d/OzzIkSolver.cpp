#include "OzzIkSolver.h"

#include <ozz/animation/runtime/ik_aim_job.h>
#include <ozz/animation/runtime/ik_two_bone_job.h>
#include <ozz/base/maths/simd_math.h>
#include <ozz/base/maths/simd_quaternion.h>

#include <QtMath>
#include <algorithm>
#include <cmath>

namespace Render3D
{

namespace
{

ozz::math::Float4x4 toOzzMatrix(const QMatrix4x4 &m)
{
    const float *d = m.constData(); // Qt stores column-major
    ozz::math::Float4x4 o;
    o.cols[0] = ozz::math::simd_float4::LoadPtrU(d + 0);
    o.cols[1] = ozz::math::simd_float4::LoadPtrU(d + 4);
    o.cols[2] = ozz::math::simd_float4::LoadPtrU(d + 8);
    o.cols[3] = ozz::math::simd_float4::LoadPtrU(d + 12);
    return o;
}

ozz::math::SimdFloat4 toOzzVec(const QVector3D &v)
{
    return ozz::math::simd_float4::Load(v.x(), v.y(), v.z(), 0.0f);
}

QQuaternion toQtQuat(const ozz::math::SimdQuaternion &q)
{
    alignas(16) float f[4]{};
    ozz::math::StorePtrU(q.xyzw, f);
    return QQuaternion(f[3], f[0], f[1], f[2]).normalized();
}

void collectDescendants(const VrmModel &model, int rootIdx, std::vector<int> &out)
{
    const size_t n = model.nodes.size();
    if (rootIdx < 0 || static_cast<size_t>(rootIdx) >= n) return;
    std::vector<bool> visited(n, false);
    visited[static_cast<size_t>(rootIdx)] = true;
    out.push_back(rootIdx);
    for (size_t s = 0; s < out.size(); ++s) {
        const int cur = out[s];
        for (int child : model.nodes[static_cast<size_t>(cur)].children) {
            if (child >= 0 && static_cast<size_t>(child) < n && !visited[static_cast<size_t>(child)]) {
                visited[static_cast<size_t>(child)] = true;
                out.push_back(child);
            }
        }
    }
}

void applyLocalCorrectionToSubtree(
    const VrmModel &model,
    std::vector<QMatrix4x4> &nodeWorldMatrices,
    int jointIdx,
    const QQuaternion &localCorrection)
{
    if (jointIdx < 0 || static_cast<size_t>(jointIdx) >= nodeWorldMatrices.size()) {
        return;
    }
    const QMatrix4x4 &jointWorld = nodeWorldMatrices[static_cast<size_t>(jointIdx)];
    bool invertible = false;
    const QMatrix4x4 jointInv = jointWorld.inverted(&invertible);
    if (!invertible) {
        return;
    }
    QMatrix4x4 corrMat;
    corrMat.setToIdentity();
    corrMat.rotate(localCorrection.normalized());
    /* M_child' = M_joint * R_local_corr * M_joint^-1 * M_child */
    const QMatrix4x4 worldDelta = jointWorld * corrMat * jointInv;

    std::vector<int> subtree;
    subtree.reserve(24);
    collectDescendants(model, jointIdx, subtree);
    for (int idx : subtree) {
        if (idx >= 0 && static_cast<size_t>(idx) < nodeWorldMatrices.size()) {
            nodeWorldMatrices[static_cast<size_t>(idx)] = worldDelta * nodeWorldMatrices[static_cast<size_t>(idx)];
        }
    }
}

float angleDegBetween(const QVector3D &a, const QVector3D &b)
{
    const float la = a.length();
    const float lb = b.length();
    if (la < 1e-5f || lb < 1e-5f) {
        return 0.0f;
    }
    const float d = std::clamp(QVector3D::dotProduct(a / la, b / lb), -1.0f, 1.0f);
    return qRadiansToDegrees(std::acos(d));
}

QVector3D worldForwardOf(const QMatrix4x4 &m, const QVector3D &localFwd)
{
    return (m.mapVector(localFwd)).normalized();
}

} // namespace

OzzAimResult OzzIkSolver::solveHeadLookAt(
    const VrmModel &model,
    std::vector<QMatrix4x4> &nodeWorldMatrices,
    const QVector3D &targetWorld,
    float weight,
    float spineShare,
    float neckShare,
    float headShare)
{
    OzzAimResult res;
    const int headIdx = model.humanoid.boneNameToNodeIndex.value(QStringLiteral("head"), -1);
    if (headIdx < 0 || static_cast<size_t>(headIdx) >= nodeWorldMatrices.size()) {
        return res;
    }

    const QVector3D worldRestFwd(0.0f, 0.0f, (model.specVersion == VrmSpecVersion::Vrm0) ? -1.0f : 1.0f);
    const QQuaternion restWorldInv = model.nodes[static_cast<size_t>(headIdx)].restWorldRotation.conjugated();
    const QVector3D localFwd = restWorldInv.rotatedVector(worldRestFwd).normalized();
    const QVector3D localUp = restWorldInv.rotatedVector(QVector3D(0.0f, 1.0f, 0.0f)).normalized();
    const QVector3D poleWorld(0.0f, 1.0f, 0.0f);

    const QVector3D headPos0 = nodeWorldMatrices[static_cast<size_t>(headIdx)].column(3).toVector3D();
    const QVector3D toTarget0 = targetWorld - headPos0;
    if (toTarget0.lengthSquared() < 1e-5f) {
        return res;
    }
    res.initialAimErrorDeg = angleDegBetween(worldForwardOf(nodeWorldMatrices[static_cast<size_t>(headIdx)], localFwd), toTarget0);

    const float clampedWeight = std::clamp(weight, 0.0f, 1.0f);
    auto runAim = [&](int idx, float share, QQuaternion &outCorr) -> bool {
        if (idx < 0 || static_cast<size_t>(idx) >= nodeWorldMatrices.size() || share <= 0.0f) {
            return false;
        }
        const ozz::math::Float4x4 ozzJoint = toOzzMatrix(nodeWorldMatrices[static_cast<size_t>(idx)]);
        ozz::math::SimdQuaternion corr;
        ozz::animation::IKAimJob job;
        job.target = toOzzVec(targetWorld);
        job.forward = toOzzVec(localFwd);
        job.up = toOzzVec(localUp);
        job.pole_vector = toOzzVec(poleWorld);
        job.weight = std::clamp(share * clampedWeight, 0.0f, 1.0f);
        job.joint = &ozzJoint;
        job.joint_correction = &corr;
        if (!job.Run()) {
            return false;
        }
        outCorr = toQtQuat(corr);
        applyLocalCorrectionToSubtree(model, nodeWorldMatrices, idx, outCorr);
        return true;
    };

    int chestIdx = model.humanoid.boneNameToNodeIndex.value(QStringLiteral("upperChest"), -1);
    if (chestIdx < 0) {
        chestIdx = model.humanoid.boneNameToNodeIndex.value(QStringLiteral("chest"), -1);
    }
    if (chestIdx < 0) {
        chestIdx = model.humanoid.boneNameToNodeIndex.value(QStringLiteral("spine"), -1);
    }
    const int neckIdx = model.humanoid.boneNameToNodeIndex.value(QStringLiteral("neck"), -1);

    const bool sOk = runAim(chestIdx, spineShare, res.spineCorrection);
    const bool nOk = runAim(neckIdx, neckShare, res.neckCorrection);
    const bool hOk = runAim(headIdx, headShare, res.headCorrection);

    const QVector3D headPos1 = nodeWorldMatrices[static_cast<size_t>(headIdx)].column(3).toVector3D();
    res.finalAimErrorDeg = angleDegBetween(worldForwardOf(nodeWorldMatrices[static_cast<size_t>(headIdx)], localFwd), targetWorld - headPos1);
    res.reached = (sOk || nOk || hOk);
    return res;
}

OzzTwoBoneResult OzzIkSolver::solveLimbTwoBoneIk(
    const VrmModel &model,
    std::vector<QMatrix4x4> &nodeWorldMatrices,
    const QString &startBone,
    const QString &midBone,
    const QString &endBone,
    const QVector3D &targetWorld,
    const QVector3D &poleVectorWorld,
    float soften,
    float weight)
{
    OzzTwoBoneResult res;
    const int startIdx = model.humanoid.boneNameToNodeIndex.value(startBone, -1);
    const int midIdx = model.humanoid.boneNameToNodeIndex.value(midBone, -1);
    const int endIdx = model.humanoid.boneNameToNodeIndex.value(endBone, -1);
    if (startIdx < 0 || midIdx < 0 || endIdx < 0
        || static_cast<size_t>(startIdx) >= nodeWorldMatrices.size()
        || static_cast<size_t>(midIdx) >= nodeWorldMatrices.size()
        || static_cast<size_t>(endIdx) >= nodeWorldMatrices.size()) {
        return res;
    }

    const QMatrix4x4 &mStart = nodeWorldMatrices[static_cast<size_t>(startIdx)];
    const QMatrix4x4 &mMid = nodeWorldMatrices[static_cast<size_t>(midIdx)];
    const QMatrix4x4 &mEnd = nodeWorldMatrices[static_cast<size_t>(endIdx)];

    const QVector3D pStart = mStart.column(3).toVector3D();
    const QVector3D pMid = mMid.column(3).toVector3D();
    const QVector3D pEnd = mEnd.column(3).toVector3D();
    res.initialErrorMeters = (targetWorld - pEnd).length();

    /* Compute normalized hinge axis in mid-joint local space perpendicular to the bend plane. */
    QVector3D boneA = pMid - pStart;
    QVector3D boneB = pEnd - pMid;
    QVector3D worldHinge = QVector3D::crossProduct(boneA, boneB);
    if (worldHinge.lengthSquared() < 1e-6f) {
        QVector3D hint = poleVectorWorld - pStart;
        if (hint.lengthSquared() < 1e-6f) {
            hint = QVector3D(0.0f, 0.0f, -1.0f);
        }
        worldHinge = QVector3D::crossProduct(targetWorld - pStart, hint);
    }
    if (worldHinge.lengthSquared() < 1e-6f) {
        worldHinge = QVector3D(0.0f, 1.0f, 0.0f);
    }
    worldHinge.normalize();

    bool midInvOk = false;
    const QMatrix4x4 midInv = mMid.inverted(&midInvOk);
    QVector3D localMidAxis = midInvOk ? midInv.mapVector(worldHinge) : QVector3D(0.0f, 0.0f, 1.0f);
    if (localMidAxis.lengthSquared() < 1e-6f) {
        localMidAxis = QVector3D(0.0f, 0.0f, 1.0f);
    }
    localMidAxis.normalize();

    /* ozz expects pole_vector as a direction from the start joint (or scene direction). */
    QVector3D poleDir = poleVectorWorld - pStart;
    if (poleDir.lengthSquared() < 1e-6f) {
        poleDir = QVector3D(0.0f, 0.0f, -1.0f);
    }
    poleDir.normalize();

    const ozz::math::Float4x4 ozzStart = toOzzMatrix(mStart);
    const ozz::math::Float4x4 ozzMid = toOzzMatrix(mMid);
    const ozz::math::Float4x4 ozzEnd = toOzzMatrix(mEnd);
    ozz::math::SimdQuaternion startCorr;
    ozz::math::SimdQuaternion midCorr;
    bool ozzReached = false;

    ozz::animation::IKTwoBoneJob job;
    job.target = toOzzVec(targetWorld);
    job.mid_axis = toOzzVec(localMidAxis);
    job.pole_vector = toOzzVec(poleDir);
    job.soften = std::clamp(soften, 0.5f, 1.0f);
    job.weight = std::clamp(weight, 0.0f, 1.0f);
    job.start_joint = &ozzStart;
    job.mid_joint = &ozzMid;
    job.end_joint = &ozzEnd;
    job.start_joint_correction = &startCorr;
    job.mid_joint_correction = &midCorr;
    job.reached = &ozzReached;

    if (!job.Run()) {
        return res;
    }

    res.startCorrection = toQtQuat(startCorr);
    res.midCorrection = toQtQuat(midCorr);
    applyLocalCorrectionToSubtree(model, nodeWorldMatrices, startIdx, res.startCorrection);
    applyLocalCorrectionToSubtree(model, nodeWorldMatrices, midIdx, res.midCorrection);

    const QVector3D pEndAfter = nodeWorldMatrices[static_cast<size_t>(endIdx)].column(3).toVector3D();
    res.endErrorMeters = (targetWorld - pEndAfter).length();

    /* If mid_axis sign bent away from target (collinear start ambiguity), retry negated mid_axis once. */
    if (res.endErrorMeters > res.initialErrorMeters + 0.02f) {
        // Undo & test opposite hinge sign
        applyLocalCorrectionToSubtree(model, nodeWorldMatrices, midIdx, res.midCorrection.conjugated());
        applyLocalCorrectionToSubtree(model, nodeWorldMatrices, startIdx, res.startCorrection.conjugated());

        job.mid_axis = toOzzVec(-localMidAxis);
        if (job.Run()) {
            const QQuaternion s2 = toQtQuat(startCorr);
            const QQuaternion m2 = toQtQuat(midCorr);
            applyLocalCorrectionToSubtree(model, nodeWorldMatrices, startIdx, s2);
            applyLocalCorrectionToSubtree(model, nodeWorldMatrices, midIdx, m2);
            const float err2 = (targetWorld - nodeWorldMatrices[static_cast<size_t>(endIdx)].column(3).toVector3D()).length();
            if (err2 < res.endErrorMeters) {
                res.startCorrection = s2;
                res.midCorrection = m2;
                res.endErrorMeters = err2;
            } else {
                applyLocalCorrectionToSubtree(model, nodeWorldMatrices, midIdx, m2.conjugated());
                applyLocalCorrectionToSubtree(model, nodeWorldMatrices, startIdx, s2.conjugated());
                applyLocalCorrectionToSubtree(model, nodeWorldMatrices, startIdx, res.startCorrection);
                applyLocalCorrectionToSubtree(model, nodeWorldMatrices, midIdx, res.midCorrection);
            }
        } else {
            applyLocalCorrectionToSubtree(model, nodeWorldMatrices, startIdx, res.startCorrection);
            applyLocalCorrectionToSubtree(model, nodeWorldMatrices, midIdx, res.midCorrection);
        }
    }

    res.reached = ozzReached || (res.endErrorMeters < 0.03f);
    return res;
}

} // namespace Render3D
