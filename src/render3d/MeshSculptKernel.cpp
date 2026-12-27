#include "MeshSculptKernel.h"

#include <QHash>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Render3D
{
namespace
{

constexpr float kHalfPi = 1.57079632679f;

struct QuantPosKey
{
    std::int64_t x = 0;
    std::int64_t y = 0;
    std::int64_t z = 0;
    bool operator==(const QuantPosKey &o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

inline uint qHash(const QuantPosKey &k, uint seed = 0) noexcept
{
    std::uint64_t h = static_cast<std::uint64_t>(k.x) * 73856093ull
        ^ static_cast<std::uint64_t>(k.y) * 19349663ull
        ^ static_cast<std::uint64_t>(k.z) * 83492791ull;
    h ^= h >> 33;
    return static_cast<uint>(h) ^ seed;
}

void recomputeSmoothNormals(VrmPrimitive &prim)
{
    const size_t vCount = prim.vertices.size();
    std::vector<QVector3D> accum(vCount, QVector3D(0.0f, 0.0f, 0.0f));
    for (size_t t = 0; t + 2 < prim.indices.size(); t += 3) {
        const std::uint32_t i0 = prim.indices[t + 0];
        const std::uint32_t i1 = prim.indices[t + 1];
        const std::uint32_t i2 = prim.indices[t + 2];
        if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;
        const QVector3D p0(prim.vertices[i0].pos[0], prim.vertices[i0].pos[1], prim.vertices[i0].pos[2]);
        const QVector3D p1(prim.vertices[i1].pos[0], prim.vertices[i1].pos[1], prim.vertices[i1].pos[2]);
        const QVector3D p2(prim.vertices[i2].pos[0], prim.vertices[i2].pos[1], prim.vertices[i2].pos[2]);
        const QVector3D fn = QVector3D::crossProduct(p1 - p0, p2 - p0);
        accum[i0] += fn;
        accum[i1] += fn;
        accum[i2] += fn;
    }
    for (size_t i = 0; i < vCount; ++i) {
        if (accum[i].lengthSquared() > 1e-12f) {
            const QVector3D n = accum[i].normalized();
            prim.vertices[i].normal[0] = n.x();
            prim.vertices[i].normal[1] = n.y();
            prim.vertices[i].normal[2] = n.z();
        }
    }
}

std::vector<std::vector<std::uint32_t>> buildOneRing(const VrmPrimitive &prim)
{
    const size_t vCount = prim.vertices.size();
    std::vector<std::vector<std::uint32_t>> adj(vCount);
    for (size_t t = 0; t + 2 < prim.indices.size(); t += 3) {
        const std::uint32_t tri[3] = {prim.indices[t + 0], prim.indices[t + 1], prim.indices[t + 2]};
        if (tri[0] >= vCount || tri[1] >= vCount || tri[2] >= vCount) continue;
        for (int a = 0; a < 3; ++a) {
            const std::uint32_t u = tri[a];
            const std::uint32_t v = tri[(a + 1) % 3];
            const std::uint32_t w = tri[(a + 2) % 3];
            adj[u].push_back(v);
            adj[u].push_back(w);
        }
    }
    for (auto &nbs : adj) {
        std::sort(nbs.begin(), nbs.end());
        nbs.erase(std::unique(nbs.begin(), nbs.end()), nbs.end());
    }
    return adj;
}

} // namespace

int MeshSculptKernel::applyBrushStroke(VrmPrimitive &prim, const SculptStrokeParams &params)
{
    const size_t vCount = prim.vertices.size();
    if (vCount == 0 || params.radiusM <= 1e-5f || params.strength <= 1e-5f) {
        return 0;
    }

    const float r = params.radiusM;
    const float rSq = r * r;
    const float str = std::clamp(params.strength, 0.0f, 1.0f);
    const float dMag = params.delta.length();

    std::vector<QVector3D> origPos(vCount);
    for (size_t i = 0; i < vCount; ++i) {
        origPos[i] = QVector3D(prim.vertices[i].pos[0], prim.vertices[i].pos[1], prim.vertices[i].pos[2]);
    }
    std::vector<std::vector<std::uint32_t>> oneRing;
    if (params.brush == SculptBrushType::Smooth) {
        oneRing = buildOneRing(prim);
    }

    std::vector<QVector3D> accumDelta(vCount, QVector3D(0.0f, 0.0f, 0.0f));
    std::vector<float> accumWeight(vCount, 0.0f);

    auto applyAt = [&](const QVector3D &c, const QVector3D &d, std::vector<bool> &touched) {
        for (size_t i = 0; i < vCount; ++i) {
            const QVector3D p = origPos[i];
            const float distSq = (p - c).lengthSquared();
            if (distSq >= rSq) continue;
            const float dist = std::sqrt(distSq);
            const float cs = std::cos(kHalfPi * (dist / r));
            const float w = cs * cs * str;
            if (w <= 1e-5f) continue;

            const QVector3D n(prim.vertices[i].normal[0], prim.vertices[i].normal[1], prim.vertices[i].normal[2]);
            const QVector3D nUnit = (n.lengthSquared() > 1e-8f) ? n.normalized() : QVector3D(0.0f, 0.0f, 1.0f);
            QVector3D delta(0.0f, 0.0f, 0.0f);

            switch (params.brush) {
            case SculptBrushType::Grab:
                delta = d * w;
                break;
            case SculptBrushType::Inflate:
                delta = nUnit * (dMag * w);
                break;
            case SculptBrushType::Pinch:
                delta = (c - p) * (0.45f * w);
                break;
            case SculptBrushType::Crease:
                delta = -nUnit * (dMag * 0.60f * w) + (c - p) * (0.25f * w);
                break;
            case SculptBrushType::Smooth:
                if (!oneRing[i].empty()) {
                    QVector3D avg(0.0f, 0.0f, 0.0f);
                    for (std::uint32_t nb : oneRing[i]) {
                        avg += origPos[nb];
                    }
                    avg /= static_cast<float>(oneRing[i].size());
                    delta = (avg - p) * w;
                }
                break;
            }

            /* Blend overlapping primary + mirror-X brushes cleanly without doubling at centerline */
            if (w > accumWeight[i]) {
                accumDelta[i] = delta;
                accumWeight[i] = w;
            }
            touched[i] = true;
        }
    };

    std::vector<bool> touched(vCount, false);
    applyAt(params.center, params.delta, touched);
    if (params.symmetryX && std::abs(params.center.x()) > 1e-4f) {
        applyAt(QVector3D(-params.center.x(), params.center.y(), params.center.z()),
                QVector3D(-params.delta.x(), params.delta.y(), params.delta.z()),
                touched);
    }

    int count = 0;
    for (size_t i = 0; i < vCount; ++i) {
        if (touched[i]) {
            prim.vertices[i].pos[0] = origPos[i].x() + accumDelta[i].x();
            prim.vertices[i].pos[1] = origPos[i].y() + accumDelta[i].y();
            prim.vertices[i].pos[2] = origPos[i].z() + accumDelta[i].z();
            ++count;
        }
    }
    if (count > 0) {
        recomputeSmoothNormals(prim);
        computeSmoothOutlineNormals(prim);
    }
    return count;
}

void MeshSculptKernel::computeSmoothOutlineNormals(VrmPrimitive &prim)
{
    const size_t vCount = prim.vertices.size();
    if (vCount == 0 || prim.indices.size() < 3) {
        return;
    }

    QHash<QuantPosKey, QVector3D> welded;
    welded.reserve(static_cast<int>(vCount));

    auto keyOf = [](const VrmVertex &v) -> QuantPosKey {
        return {
            static_cast<std::int64_t>(std::llround(static_cast<double>(v.pos[0]) * 10000.0)),
            static_cast<std::int64_t>(std::llround(static_cast<double>(v.pos[1]) * 10000.0)),
            static_cast<std::int64_t>(std::llround(static_cast<double>(v.pos[2]) * 10000.0))
        };
    };

    for (size_t t = 0; t + 2 < prim.indices.size(); t += 3) {
        const std::uint32_t i0 = prim.indices[t + 0];
        const std::uint32_t i1 = prim.indices[t + 1];
        const std::uint32_t i2 = prim.indices[t + 2];
        if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;
        const QVector3D p0(prim.vertices[i0].pos[0], prim.vertices[i0].pos[1], prim.vertices[i0].pos[2]);
        const QVector3D p1(prim.vertices[i1].pos[0], prim.vertices[i1].pos[1], prim.vertices[i1].pos[2]);
        const QVector3D p2(prim.vertices[i2].pos[0], prim.vertices[i2].pos[1], prim.vertices[i2].pos[2]);
        const QVector3D crossN = QVector3D::crossProduct(p1 - p0, p2 - p0);
        if (!std::isfinite(crossN.x()) || !std::isfinite(crossN.y()) || !std::isfinite(crossN.z()) || !(crossN.lengthSquared() >= 1e-16f)) continue;
        const QVector3D unitN = crossN.normalized();

        auto accumAngle = [&](std::uint32_t idx, const QVector3D &eA, const QVector3D &eB) {
            const float la = eA.length();
            const float lb = eB.length();
            if (la < 1e-7f || lb < 1e-7f) return;
            const float cs = std::clamp(QVector3D::dotProduct(eA / la, eB / lb), -1.0f, 1.0f);
            const float ang = std::acos(cs);
            welded[keyOf(prim.vertices[idx])] += unitN * ang;
        };
        accumAngle(i0, p1 - p0, p2 - p0);
        accumAngle(i1, p2 - p1, p0 - p1);
        accumAngle(i2, p0 - p2, p1 - p2);
    }

    for (size_t i = 0; i < vCount; ++i) {
        const QVector3D sn = welded.value(keyOf(prim.vertices[i]));
        if (sn.lengthSquared() > 1e-10f) {
            const QVector3D n = sn.normalized();
            prim.vertices[i].smoothNormal[0] = n.x();
            prim.vertices[i].smoothNormal[1] = n.y();
            prim.vertices[i].smoothNormal[2] = n.z();
        } else {
            prim.vertices[i].smoothNormal[0] = prim.vertices[i].normal[0];
            prim.vertices[i].smoothNormal[1] = prim.vertices[i].normal[1];
            prim.vertices[i].smoothNormal[2] = prim.vertices[i].normal[2];
        }
    }
}

QStringList ArkitBlendshapeRig::canonical52Channels()
{
    return {
        QStringLiteral("browDownLeft"),
        QStringLiteral("browDownRight"),
        QStringLiteral("browInnerUp"),
        QStringLiteral("browOuterUpLeft"),
        QStringLiteral("browOuterUpRight"),
        QStringLiteral("cheekPuff"),
        QStringLiteral("cheekSquintLeft"),
        QStringLiteral("cheekSquintRight"),
        QStringLiteral("eyeBlinkLeft"),
        QStringLiteral("eyeBlinkRight"),
        QStringLiteral("eyeLookDownLeft"),
        QStringLiteral("eyeLookDownRight"),
        QStringLiteral("eyeLookInLeft"),
        QStringLiteral("eyeLookInRight"),
        QStringLiteral("eyeLookOutLeft"),
        QStringLiteral("eyeLookOutRight"),
        QStringLiteral("eyeLookUpLeft"),
        QStringLiteral("eyeLookUpRight"),
        QStringLiteral("eyeSquintLeft"),
        QStringLiteral("eyeSquintRight"),
        QStringLiteral("eyeWideLeft"),
        QStringLiteral("eyeWideRight"),
        QStringLiteral("jawForward"),
        QStringLiteral("jawLeft"),
        QStringLiteral("jawOpen"),
        QStringLiteral("jawRight"),
        QStringLiteral("mouthClose"),
        QStringLiteral("mouthDimpleLeft"),
        QStringLiteral("mouthDimpleRight"),
        QStringLiteral("mouthFrownLeft"),
        QStringLiteral("mouthFrownRight"),
        QStringLiteral("mouthFunnel"),
        QStringLiteral("mouthLeft"),
        QStringLiteral("mouthLowerDownLeft"),
        QStringLiteral("mouthLowerDownRight"),
        QStringLiteral("mouthPressLeft"),
        QStringLiteral("mouthPressRight"),
        QStringLiteral("mouthPucker"),
        QStringLiteral("mouthRight"),
        QStringLiteral("mouthRollLower"),
        QStringLiteral("mouthRollUpper"),
        QStringLiteral("mouthShrugLower"),
        QStringLiteral("mouthShrugUpper"),
        QStringLiteral("mouthSmileLeft"),
        QStringLiteral("mouthSmileRight"),
        QStringLiteral("mouthStretchLeft"),
        QStringLiteral("mouthStretchRight"),
        QStringLiteral("mouthUpperUpLeft"),
        QStringLiteral("mouthUpperUpRight"),
        QStringLiteral("noseSneerLeft"),
        QStringLiteral("noseSneerRight"),
        QStringLiteral("tongueOut")
    };
}

QMap<QString, float> ArkitBlendshapeRig::mapArkitToVrmExpressions(const QMap<QString, float> &arkitWeights)
{
    auto g = [&](const char *k) -> float {
        return std::clamp(arkitWeights.value(QString::fromLatin1(k), 0.0f), 0.0f, 1.0f);
    };

    const float blinkL = g("eyeBlinkLeft");
    const float blinkR = g("eyeBlinkRight");
    const float smileL = g("mouthSmileLeft");
    const float smileR = g("mouthSmileRight");
    const float frown = 0.5f * (g("mouthFrownLeft") + g("mouthFrownRight"));
    const float browDown = 0.5f * (g("browDownLeft") + g("browDownRight"));
    const float browInnerUp = g("browInnerUp");
    const float eyeWide = 0.5f * (g("eyeWideLeft") + g("eyeWideRight"));
    const float jawOpen = g("jawOpen");
    const float funnel = g("mouthFunnel");
    const float pucker = g("mouthPucker");
    const float stretch = 0.5f * (g("mouthStretchLeft") + g("mouthStretchRight"));
    const float sneer = 0.5f * (g("noseSneerLeft") + g("noseSneerRight"));

    QMap<QString, float> vrm;
    vrm.insert(QStringLiteral("blinkLeft"), blinkL);
    vrm.insert(QStringLiteral("blinkRight"), blinkR);
    vrm.insert(QStringLiteral("blink"), std::min(blinkL, blinkR));
    vrm.insert(QStringLiteral("happy"), std::clamp(0.5f * (smileL + smileR) + 0.25f * (g("cheekSquintLeft") + g("cheekSquintRight")) * 0.5f, 0.0f, 1.0f));
    vrm.insert(QStringLiteral("angry"), std::clamp(0.75f * browDown + 0.35f * sneer, 0.0f, 1.0f));
    vrm.insert(QStringLiteral("sad"), std::clamp(0.65f * frown + 0.55f * browInnerUp, 0.0f, 1.0f));
    vrm.insert(QStringLiteral("surprised"), std::clamp(0.65f * eyeWide + 0.55f * jawOpen, 0.0f, 1.0f));
    vrm.insert(QStringLiteral("smirk"), std::clamp(std::abs(smileL - smileR) * 1.2f, 0.0f, 1.0f));
    vrm.insert(QStringLiteral("aa"), std::clamp(jawOpen * (1.0f - 0.5f * funnel), 0.0f, 1.0f));
    vrm.insert(QStringLiteral("ih"), std::clamp(stretch * 0.85f, 0.0f, 1.0f));
    vrm.insert(QStringLiteral("ou"), std::clamp(pucker * 0.90f, 0.0f, 1.0f));
    vrm.insert(QStringLiteral("ee"), std::clamp(0.5f * (stretch + 0.5f * jawOpen), 0.0f, 1.0f));
    vrm.insert(QStringLiteral("oh"), std::clamp(0.65f * funnel + 0.45f * jawOpen, 0.0f, 1.0f));
    return vrm;
}

} // namespace Render3D
