#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/SoftBody/SoftBodyCreationSettings.h>
#include <Jolt/Physics/SoftBody/SoftBodyMotionProperties.h>
#include <Jolt/Physics/SoftBody/SoftBodySharedSettings.h>

#include "JoltClothHairSolver.h"

#include <QQuaternion>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>

namespace Render3D
{
namespace
{

namespace Layers
{
static constexpr JPH::ObjectLayer NON_MOVING = 0;
static constexpr JPH::ObjectLayer MOVING = 1;
static constexpr JPH::ObjectLayer NUM_LAYERS = 2;
}

namespace BroadPhaseLayers
{
static constexpr JPH::BroadPhaseLayer NON_MOVING(0);
static constexpr JPH::BroadPhaseLayer MOVING(1);
static constexpr JPH::uint NUM_LAYERS = 2;
}

class BPLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface
{
public:
    BPLayerInterfaceImpl()
    {
        mObjectToBroadPhase[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
        mObjectToBroadPhase[Layers::MOVING] = BroadPhaseLayers::MOVING;
    }
    JPH::uint GetNumBroadPhaseLayers() const override { return BroadPhaseLayers::NUM_LAYERS; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer inLayer) const override { return mObjectToBroadPhase[inLayer]; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer inLayer) const override
    {
        switch ((JPH::BroadPhaseLayer::Type)inLayer) {
        case (JPH::BroadPhaseLayer::Type)BroadPhaseLayers::NON_MOVING: return "NON_MOVING";
        case (JPH::BroadPhaseLayer::Type)BroadPhaseLayers::MOVING: return "MOVING";
        default: return "INVALID";
        }
    }
#endif
private:
    JPH::BroadPhaseLayer mObjectToBroadPhase[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl final : public JPH::ObjectVsBroadPhaseLayerFilter
{
public:
    bool ShouldCollide(JPH::ObjectLayer inLayer1, JPH::BroadPhaseLayer inLayer2) const override
    {
        if (inLayer1 == Layers::NON_MOVING) return inLayer2 == BroadPhaseLayers::MOVING;
        return true;
    }
};

class ObjectLayerPairFilterImpl final : public JPH::ObjectLayerPairFilter
{
public:
    bool ShouldCollide(JPH::ObjectLayer inObj1, JPH::ObjectLayer inObj2) const override
    {
        if (inObj1 == Layers::NON_MOVING) return inObj2 == Layers::MOVING;
        return true;
    }
};

void ensureJoltInitialized()
{
    static std::once_flag sOnce;
    std::call_once(sOnce, []() {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}

JPH::RVec3 toJph(const QVector3D &v)
{
    return JPH::RVec3(v.x(), v.y(), v.z());
}

QVector3D fromJph(const JPH::RVec3 &v)
{
    return QVector3D(static_cast<float>(v.GetX()), static_cast<float>(v.GetY()), static_cast<float>(v.GetZ()));
}

class ContactCounterListener final : public JPH::ContactListener
{
public:
    mutable int contacts = 0;
    void OnContactAdded(const JPH::Body &, const JPH::Body &, const JPH::ContactManifold &, JPH::ContactSettings &) override
    {
        ++contacts;
    }
};

} // namespace

JoltChainResult JoltClothHairSolver::solveCharacterSecondaryMotion(
    const VrmModel &model,
    const std::vector<QMatrix4x4> &baseNodeWorlds,
    const JoltWindParams &params)
{
    JoltChainResult res;
    if (model.springChains.empty() || baseNodeWorlds.size() != model.nodes.size()) {
        res.summary = QStringLiteral("No secondary spring chains available.");
        return res;
    }

    ensureJoltInitialized();

    JPH::TempAllocatorImpl tempAlloc(4 * 1024 * 1024);
    JPH::JobSystemSingleThreaded jobSystem(JPH::cMaxPhysicsJobs);
    BPLayerInterfaceImpl bpLayerInterface;
    ObjectVsBroadPhaseLayerFilterImpl objVsBpFilter;
    ObjectLayerPairFilterImpl objPairFilter;
    ContactCounterListener contactListener;

    size_t estBodies = model.springColliders.size() + 8;
    for (const VrmSpringChain &chain : model.springChains) {
        estBodies += chain.jointNodeIndices.size() + 2;
    }
    const JPH::uint maxBodies = static_cast<JPH::uint>(std::max<size_t>(1024, estBodies * 2));
    const JPH::uint maxPairs = static_cast<JPH::uint>(std::max<size_t>(2048, estBodies * 8));
    const JPH::uint maxContacts = static_cast<JPH::uint>(std::max<size_t>(2048, estBodies * 8));

    JPH::PhysicsSystem physics;
    physics.Init(maxBodies, 0, maxPairs, maxContacts, bpLayerInterface, objVsBpFilter, objPairFilter);
    physics.SetGravity(JPH::Vec3(params.gravity.x(), params.gravity.y(), params.gravity.z()));
    physics.SetContactListener(&contactListener);

    JPH::BodyInterface &bi = physics.GetBodyInterface();
    std::vector<JPH::BodyID> allBodies;
    std::vector<JPH::Ref<JPH::Constraint>> allConstraints;

    /* 1. Add character anatomy colliders (model springColliders + fallback head/chest capsules) */
    for (const VrmSpringCollider &col : model.springColliders) {
        if (col.nodeIndex < 0 || static_cast<size_t>(col.nodeIndex) >= baseNodeWorlds.size()) continue;
        const QMatrix4x4 &nw = baseNodeWorlds[static_cast<size_t>(col.nodeIndex)];
        const QVector3D worldA = nw.map(col.offset);
        if (col.isCapsule) {
            const QVector3D worldB = nw.map(col.tailOffset);
            const QVector3D delta = worldB - worldA;
            const float len = delta.length();
            const float r = std::max(0.02f, col.radius);
            if (len > 0.01f) {
                const QVector3D mid = (worldA + worldB) * 0.5f;
                const QQuaternion rot = QQuaternion::rotationTo(QVector3D(0.0f, 1.0f, 0.0f), delta.normalized());
                JPH::CapsuleShapeSettings cs(len * 0.5f, r);
                auto sr = cs.Create();
                if (sr.IsValid()) {
                    JPH::BodyCreationSettings bcs(sr.Get(), toJph(mid), JPH::Quat(rot.x(), rot.y(), rot.z(), rot.scalar()),
                                                    JPH::EMotionType::Static, Layers::NON_MOVING);
                    JPH::BodyID id = bi.CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
                    if (!id.IsInvalid()) { allBodies.push_back(id); ++res.activeColliders; }
                }
            }
        } else {
            JPH::SphereShapeSettings ss(std::max(0.025f, col.radius));
            auto sr = ss.Create();
            if (sr.IsValid()) {
                JPH::BodyCreationSettings bcs(sr.Get(), toJph(worldA), JPH::Quat::sIdentity(),
                                                JPH::EMotionType::Static, Layers::NON_MOVING);
                JPH::BodyID id = bi.CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
                if (!id.IsInvalid()) { allBodies.push_back(id); ++res.activeColliders; }
            }
        }
    }

    if (res.activeColliders == 0) {
        // Fallback head & chest spheres from humanoid bone map
        auto addFallbackBoneSphere = [&](const char *boneName, float radius) {
            const auto it = model.humanoid.boneNameToNodeIndex.constFind(QString::fromLatin1(boneName));
            if (it == model.humanoid.boneNameToNodeIndex.constEnd()) return;
            const int ni = it.value();
            if (ni < 0 || static_cast<size_t>(ni) >= baseNodeWorlds.size()) return;
            const QVector3D p = baseNodeWorlds[static_cast<size_t>(ni)].column(3).toVector3D();
            JPH::SphereShapeSettings ss(radius);
            auto sr = ss.Create();
            if (sr.IsValid()) {
                JPH::BodyCreationSettings bcs(sr.Get(), toJph(p), JPH::Quat::sIdentity(),
                                                JPH::EMotionType::Static, Layers::NON_MOVING);
                JPH::BodyID id = bi.CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
                if (!id.IsInvalid()) { allBodies.push_back(id); ++res.activeColliders; }
            }
        };
        addFallbackBoneSphere("head", 0.11f);
        addFallbackBoneSphere("chest", 0.14f);
        addFallbackBoneSphere("upperChest", 0.13f);
        addFallbackBoneSphere("hips", 0.13f);
    }

    /* 2. Spawn dynamic distance-constrained chains for every VrmSpringChain */
    struct SimJoint
    {
        int nodeIdx = -1;
        QVector3D restPos;
        QVector3D restTipDir = QVector3D(0.0f, -1.0f, 0.0f);
        JPH::BodyID bodyId;
        JPH::BodyID anchorId;
        float restLen = 0.08f;
    };
    std::vector<std::vector<SimJoint>> simChains;

    for (const VrmSpringChain &chain : model.springChains) {
        if (chain.jointNodeIndices.empty()) continue;
        std::vector<SimJoint> sjList;
        JPH::BodyID prevBodyId;
        QVector3D prevPos;

        for (size_t j = 0; j < chain.jointNodeIndices.size(); ++j) {
            const int ni = chain.jointNodeIndices[j];
            if (ni < 0 || static_cast<size_t>(ni) >= baseNodeWorlds.size()) continue;
            const QVector3D pos = baseNodeWorlds[static_cast<size_t>(ni)].column(3).toVector3D();
            SimJoint sj;
            sj.nodeIdx = ni;
            sj.restPos = pos;

            float radius = std::max(0.018f, chain.hitRadius);
            const bool isRoot = (j == 0);
            if (isRoot) {
                // Static anchor pinned at root position
                JPH::SphereShapeSettings ss(0.015f);
                auto sr = ss.Create();
                if (!sr.IsValid()) continue;
                JPH::BodyCreationSettings bcs(sr.Get(), toJph(pos), JPH::Quat::sIdentity(),
                                                JPH::EMotionType::Static, Layers::NON_MOVING);
                sj.bodyId = bi.CreateAndAddBody(bcs, JPH::EActivation::DontActivate);
                if (sj.bodyId.IsInvalid()) continue;
                sj.anchorId = sj.bodyId;
                allBodies.push_back(sj.bodyId);
                prevBodyId = sj.bodyId;
                prevPos = pos;
                if (j + 1 < chain.jointNodeIndices.size()) {
                    const int nextNi = chain.jointNodeIndices[j + 1];
                    if (nextNi >= 0 && static_cast<size_t>(nextNi) < baseNodeWorlds.size()) {
                        const QVector3D dir = baseNodeWorlds[static_cast<size_t>(nextNi)].column(3).toVector3D() - pos;
                        if (dir.lengthSquared() > 1e-6f) sj.restTipDir = dir.normalized();
                    }
                }
                sjList.push_back(sj);
                continue;
            }

            JPH::SphereShapeSettings ss(radius);
            auto sr = ss.Create();
            if (!sr.IsValid()) continue;
            JPH::BodyCreationSettings bcs(sr.Get(), toJph(pos), JPH::Quat::sIdentity(),
                                            JPH::EMotionType::Dynamic, Layers::MOVING);
            bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            bcs.mMassPropertiesOverride.mMass = 0.15f;
            bcs.mLinearDamping = std::clamp(params.damping, 0.05f, 0.98f);
            bcs.mAngularDamping = 0.5f;
            bcs.mAllowSleeping = false;
            sj.bodyId = bi.CreateAndAddBody(bcs, JPH::EActivation::Activate);
            if (sj.bodyId.IsInvalid()) continue;
            allBodies.push_back(sj.bodyId);
            ++res.simulatedBodies;

            const QVector3D seg = pos - prevPos;
            const float segLen = std::max(0.03f, seg.length());
            sj.restLen = segLen;
            sj.restTipDir = (seg.lengthSquared() > 1e-6f) ? seg.normalized() : QVector3D(0.0f, -1.0f, 0.0f);

            if (!prevBodyId.IsInvalid()) {
                JPH::DistanceConstraintSettings dcs;
                dcs.mPoint1 = toJph(prevPos);
                dcs.mPoint2 = toJph(pos);
                dcs.mMinDistance = segLen * 0.92f;
                dcs.mMaxDistance = segLen * 1.04f;
                dcs.mLimitsSpringSettings.mFrequency = 6.0f + params.stiffness * 8.0f;
                dcs.mLimitsSpringSettings.mDamping = 0.6f;
                JPH::Body *b1 = physics.GetBodyLockInterfaceNoLock().TryGetBody(prevBodyId);
                JPH::Body *b2 = physics.GetBodyLockInterfaceNoLock().TryGetBody(sj.bodyId);
                if (b1 && b2) {
                    JPH::Constraint *c = dcs.Create(*b1, *b2);
                    physics.AddConstraint(c);
                    allConstraints.emplace_back(c);
                }
            }
            prevBodyId = sj.bodyId;
            prevPos = pos;
            sjList.push_back(sj);
        }

        if (sjList.size() >= 2) {
            simChains.push_back(std::move(sjList));
        }
    }

    if (res.simulatedBodies == 0) {
        for (JPH::Constraint *c : allConstraints) physics.RemoveConstraint(c);
        allConstraints.clear();
        for (JPH::BodyID id : allBodies) {
            bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
        res.summary = QStringLiteral("No dynamic hair/cloth joints found in model.");
        return res;
    }

    /* 3. Step deterministic Jolt simulation with wind + flutter force */
    physics.OptimizeBroadPhase();
    const QVector3D windNorm = (params.windDir.lengthSquared() > 1e-6f) ? params.windDir.normalized() : QVector3D(1.0f, 0.1f, 0.2f);
    const int steps = std::clamp(params.subSteps, 4, 90);
    constexpr float dt = 1.0f / 60.0f;
    for (int s = 0; s < steps; ++s) {
        const float flutter = 1.0f + 0.18f * std::sin(s * 0.35f);
        const QVector3D wForce = windNorm * (params.windStrength * 1.8f * flutter);
        for (const auto &sc : simChains) {
            for (size_t j = 1; j < sc.size(); ++j) {
                bi.AddForce(sc[j].bodyId, JPH::Vec3(wForce.x(), wForce.y(), wForce.z()));
            }
        }
        physics.Update(dt, 1, &tempAlloc, &jobSystem);
    }

    /* 4. Read back final solved positions and emit hierarchical chain-ordered world transforms */
    for (const auto &sc : simChains) {
        QQuaternion accumSwing;
        for (size_t j = 0; j + 1 < sc.size(); ++j) {
            const QVector3D pCur = fromJph(bi.GetPosition(sc[j].bodyId));
            const QVector3D pNext = fromJph(bi.GetPosition(sc[j + 1].bodyId));
            const float disp = (pNext - sc[j + 1].restPos).length();
            res.maxTipDisplacementM = std::max(res.maxTipDisplacementM, disp);

            const QVector3D restDir = sc[j + 1].restTipDir;
            const QVector3D solvedVec = pNext - pCur;
            if (solvedVec.lengthSquared() > 1e-6f) {
                const QQuaternion swing = QQuaternion::rotationTo(restDir, solvedVec.normalized());
                accumSwing = swing;
                QMatrix4x4 w = baseNodeWorlds[static_cast<size_t>(sc[j].nodeIdx)];
                w.setColumn(3, QVector4D(pCur, 1.0f));
                QMatrix4x4 rotOnly;
                rotOnly.rotate(swing);
                QMatrix4x4 baseRot = baseNodeWorlds[static_cast<size_t>(sc[j].nodeIdx)];
                baseRot.setColumn(3, QVector4D(0.0f, 0.0f, 0.0f, 1.0f));
                QMatrix4x4 finalW = rotOnly * baseRot;
                finalW.setColumn(3, QVector4D(pCur, 1.0f));
                res.nodeWorldOverrides.insert(sc[j].nodeIdx, finalW);
            }
        }
        if (sc.size() >= 2) {
            const auto &tip = sc.back();
            const QVector3D pTip = fromJph(bi.GetPosition(tip.bodyId));
            QMatrix4x4 rotOnly;
            rotOnly.rotate(accumSwing);
            QMatrix4x4 baseRot = baseNodeWorlds[static_cast<size_t>(tip.nodeIdx)];
            baseRot.setColumn(3, QVector4D(0.0f, 0.0f, 0.0f, 1.0f));
            QMatrix4x4 finalTip = rotOnly * baseRot;
            finalTip.setColumn(3, QVector4D(pTip, 1.0f));
            res.nodeWorldOverrides.insert(tip.nodeIdx, finalTip);
        }
    }

    res.collisionContacts = contactListener.contacts;
    res.success = true;
    res.summary = QStringLiteral("JoltPhysics solved %1 hair/cloth bodies, %2 colliders, %3 contacts, maxDisp=%4m")
        .arg(res.simulatedBodies)
        .arg(res.activeColliders)
        .arg(res.collisionContacts)
        .arg(res.maxTipDisplacementM, 0, 'f', 3);

    for (JPH::Constraint *c : allConstraints) physics.RemoveConstraint(c);
    allConstraints.clear();
    for (JPH::BodyID id : allBodies) {
        bi.RemoveBody(id);
        bi.DestroyBody(id);
    }
    return res;
}

bool JoltClothHairSolver::simulateClothPatch(
    int gridW,
    int gridH,
    float widthM,
    float heightM,
    const QVector3D &windVec,
    const QVector3D &obstacleCenter,
    float obstacleRadius,
    std::vector<QVector3D> &outVertices,
    int *outContacts)
{
    outVertices.clear();
    if (gridW < 2 || gridH < 2 || widthM <= 0.01f || heightM <= 0.01f) {
        return false;
    }

    ensureJoltInitialized();

    JPH::TempAllocatorImpl tempAlloc(4 * 1024 * 1024);
    JPH::JobSystemSingleThreaded jobSystem(JPH::cMaxPhysicsJobs);
    BPLayerInterfaceImpl bpLayerInterface;
    ObjectVsBroadPhaseLayerFilterImpl objVsBpFilter;
    ObjectLayerPairFilterImpl objPairFilter;
    ContactCounterListener contactListener;

    JPH::PhysicsSystem physics;
    physics.Init(128, 0, 128, 128, bpLayerInterface, objVsBpFilter, objPairFilter);
    physics.SetGravity(JPH::Vec3(windVec.x(), -9.81f + windVec.y(), windVec.z()));
    physics.SetContactListener(&contactListener);

    JPH::BodyInterface &bi = physics.GetBodyInterface();

    /* Static sphere obstacle body */
    JPH::BodyID obsId;
    if (obstacleRadius > 0.01f) {
        JPH::SphereShapeSettings os(obstacleRadius);
        auto sr = os.Create();
        if (sr.IsValid()) {
            JPH::BodyCreationSettings ob(sr.Get(), toJph(obstacleCenter), JPH::Quat::sIdentity(),
                                         JPH::EMotionType::Static, Layers::NON_MOVING);
            obsId = bi.CreateAndAddBody(ob, JPH::EActivation::DontActivate);
        }
    }

    /* Soft-body cloth grid */
    JPH::Ref<JPH::SoftBodySharedSettings> shared = new JPH::SoftBodySharedSettings();
    std::vector<JPH::SoftBodySharedSettings::VertexAttributes> attrs;
    attrs.reserve(static_cast<size_t>(gridW) * static_cast<size_t>(gridH));

    for (int gy = 0; gy < gridH; ++gy) {
        const float v = static_cast<float>(gy) / static_cast<float>(gridH - 1);
        for (int gx = 0; gx < gridW; ++gx) {
            const float u = static_cast<float>(gx) / static_cast<float>(gridW - 1);
            const float x = (u - 0.5f) * widthM;
            const float y = (1.0f - v) * heightM;
            const float invMass = (gy == 0) ? 0.0f : 1.0f; // Pin top edge
            shared->mVertices.emplace_back(JPH::Float3(x, y, 0.0f), JPH::Float3(0.0f, 0.0f, 0.0f), invMass);
            attrs.emplace_back(1.0e-4f, 1.0e-4f, 1.0e-3f);
        }
    }

    for (int gy = 0; gy < gridH - 1; ++gy) {
        for (int gx = 0; gx < gridW - 1; ++gx) {
            const JPH::uint32 i00 = static_cast<JPH::uint32>(gy * gridW + gx);
            const JPH::uint32 i10 = i00 + 1;
            const JPH::uint32 i01 = i00 + static_cast<JPH::uint32>(gridW);
            const JPH::uint32 i11 = i01 + 1;
            shared->AddFace(JPH::SoftBodySharedSettings::Face(i00, i01, i10));
            shared->AddFace(JPH::SoftBodySharedSettings::Face(i10, i01, i11));
        }
    }
    shared->CreateConstraints(attrs.data(), static_cast<JPH::uint>(attrs.size()), JPH::SoftBodySharedSettings::EBendType::Dihedral);
    shared->Optimize();

    JPH::SoftBodyCreationSettings sbcs(shared, JPH::RVec3::sZero(), JPH::Quat::sIdentity(), Layers::MOVING);
    sbcs.mNumIterations = 6;
    sbcs.mVertexRadius = 0.015f;
    sbcs.mAllowSleeping = false;
    JPH::BodyID clothId = bi.CreateAndAddSoftBody(sbcs, JPH::EActivation::Activate);
    if (clothId.IsInvalid()) {
        if (!obsId.IsInvalid()) { bi.RemoveBody(obsId); bi.DestroyBody(obsId); }
        return false;
    }

    physics.OptimizeBroadPhase();
    constexpr float dt = 1.0f / 60.0f;
    for (int step = 0; step < 30; ++step) {
        physics.Update(dt, 1, &tempAlloc, &jobSystem);
    }

    int deflected = 0;
    {
        JPH::BodyLockRead lock(physics.GetBodyLockInterface(), clothId);
        if (lock.Succeeded()) {
            const JPH::Body &body = lock.GetBody();
            const auto *mp = static_cast<const JPH::SoftBodyMotionProperties *>(body.GetMotionProperties());
            const auto &verts = mp->GetVertices();
            outVertices.reserve(verts.size());
            for (const auto &v : verts) {
                const QVector3D wp(v.mPosition.GetX(), v.mPosition.GetY(), v.mPosition.GetZ());
                if (obstacleRadius > 0.01f && (wp - obstacleCenter).length() <= obstacleRadius + 0.06f) {
                    ++deflected;
                }
                outVertices.push_back(wp);
            }
        }
    }
    if (outContacts) {
        *outContacts = std::max(deflected, contactListener.contacts);
    }

    bi.RemoveBody(clothId);
    bi.DestroyBody(clothId);
    if (!obsId.IsInvalid()) {
        bi.RemoveBody(obsId);
        bi.DestroyBody(obsId);
    }
    return !outVertices.empty();
}

} // namespace Render3D
