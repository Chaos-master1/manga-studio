#include "VectorLineArtExtractor.h"
#include "../app/drawing/StrokeEngine.h"

#include <QHash>
#include <QUuid>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Render3D
{
namespace
{

struct QuantPosKey
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t z = 0;
    bool operator==(const QuantPosKey &o) const noexcept { return x == o.x && y == o.y && z == o.z; }
    bool operator<(const QuantPosKey &o) const noexcept
    {
        if (x != o.x) return x < o.x;
        if (y != o.y) return y < o.y;
        return z < o.z;
    }
};

struct EdgeKey
{
    QuantPosKey a;
    QuantPosKey b;
    bool operator==(const EdgeKey &o) const noexcept { return a == o.a && b == o.b; }
};

size_t qHash(const EdgeKey &k, size_t seed = 0) noexcept
{
    size_t h = seed;
    auto mix = [&](std::int32_t v) {
        h ^= std::hash<std::int32_t>{}(v) + 0x9e3779b9u + (h << 6) + (h >> 2);
    };
    mix(k.a.x); mix(k.a.y); mix(k.a.z);
    mix(k.b.x); mix(k.b.y); mix(k.b.z);
    return h;
}

QuantPosKey quantPos(const QVector3D &p)
{
    // 0.5 mm weld tolerance so split UV/normal seams share silhouette edges cleanly
    constexpr float kScale = 2000.0f;
    return {
        static_cast<std::int32_t>(std::lround(p.x() * kScale)),
        static_cast<std::int32_t>(std::lround(p.y() * kScale)),
        static_cast<std::int32_t>(std::lround(p.z() * kScale))
    };
}

EdgeKey makeEdgeKey(const QVector3D &p0, const QVector3D &p1)
{
    QuantPosKey a = quantPos(p0);
    QuantPosKey b = quantPos(p1);
    if (b < a) std::swap(a, b);
    return {a, b};
}

struct AdjEdge
{
    QVector3D p0;
    QVector3D p1;
    QVector3D nA;
    QVector3D nB;
    bool frontA = false;
    bool frontB = false;
    int triCount = 0;
};

struct ProjectedSeg
{
    QPointF a; // panelNorm [0..1]
    QPointF b;
    float pressure = 0.7f;
};

quint64 quant2D(const QPointF &p, int wPx, int hPx)
{
    // 1.5 px chaining tolerance
    const std::int32_t qx = static_cast<std::int32_t>(std::lround(p.x() * wPx / 1.5));
    const std::int32_t qy = static_cast<std::int32_t>(std::lround(p.y() * hPx / 1.5));
    return (static_cast<quint64>(static_cast<std::uint32_t>(qx)) << 32) |
           static_cast<quint64>(static_cast<std::uint32_t>(qy));
}

bool projectPoint(const QMatrix4x4 &viewProj, const QVector3D &wp, QPointF &outNorm, float &outDepth01)
{
    const QVector4D clip = viewProj.map(QVector4D(wp, 1.0f));
    if (clip.w() <= 1e-4f) return false;
    const float ndcX = clip.x() / clip.w();
    const float ndcY = clip.y() / clip.w();
    const float ndcZ = clip.z() / clip.w();
    if (ndcZ < 0.0f || ndcZ > 1.0f) return false;
    outNorm = QPointF(static_cast<qreal>(ndcX * 0.5f + 0.5f), static_cast<qreal>(0.5f - ndcY * 0.5f));
    outDepth01 = ndcZ;
    return true;
}

} // namespace

VectorLineArtResult VectorLineArtExtractor::extractFromScene(
    const std::vector<PosedCharacterInstance> &instances,
    const CameraMatrices &cam,
    const QVector3D &lightDirWorld,
    int widthPx,
    int heightPx,
    const QImage &depthMap,
    const VectorLineArtParams &params)
{
    VectorLineArtResult res;
    if (instances.empty() || widthPx < 16 || heightPx < 16) {
        res.summary = QStringLiteral("No instances or invalid canvas size.");
        return res;
    }

    const QVector3D lDir = (lightDirWorld.lengthSquared() > 1e-6f)
        ? lightDirWorld.normalized()
        : QVector3D(0.55f, 0.52f, 0.65f).normalized();
    const float cosCrease = std::cos(qDegreesToRadians(std::clamp(params.creaseAngleDeg, 8.0f, 120.0f)));
    (void)depthMap;

    /* Aspect-matched exact 32-bit CPU Z-buffer for Hidden-Line Removal (HLR) */
    const int maxDim = std::max(widthPx, heightPx);
    const int zbScaleMax = 512;
    const int zbW = std::max(16, (widthPx >= heightPx) ? zbScaleMax : static_cast<int>(std::lround(zbScaleMax * (static_cast<double>(widthPx) / std::max(1, maxDim)))));
    const int zbH = std::max(16, (heightPx > widthPx) ? zbScaleMax : static_cast<int>(std::lround(zbScaleMax * (static_cast<double>(heightPx) / std::max(1, maxDim)))));
    std::vector<float> zBuf(static_cast<size_t>(zbW) * static_cast<size_t>(zbH), 1.0f);

    struct SkinnedPrimCache
    {
        const VrmPrimitive *prim = nullptr;
        std::vector<QVector3D> worldPos;
    };
    std::vector<SkinnedPrimCache> skinnedPrims;

    for (const PosedCharacterInstance &inst : instances) {
        if (!inst.model || !inst.model->valid) continue;
        const EvaluatedCharacter eval = PoseEngine::evaluateCharacter(inst, nullptr);
        for (const EvaluatedMeshDraw &draw : eval.draws) {
            if (draw.meshIndex < 0 || static_cast<size_t>(draw.meshIndex) >= inst.model->meshes.size()) continue;
            const VrmMesh &mesh = inst.model->meshes[static_cast<size_t>(draw.meshIndex)];
            const bool useSkin = (draw.skinIndex >= 0 &&
                                  static_cast<size_t>(draw.skinIndex) < eval.skinJointMatrices.size() &&
                                  !eval.skinJointMatrices[static_cast<size_t>(draw.skinIndex)].empty());
            const auto *joints = useSkin ? &eval.skinJointMatrices[static_cast<size_t>(draw.skinIndex)] : nullptr;

            for (size_t pi = 0; pi < mesh.primitives.size(); ++pi) {
                const VrmPrimitive &prim = mesh.primitives[pi];
                if (prim.vertices.empty() || prim.indices.size() < 3) continue;
                bool primDoubleSided = false;
                if (prim.materialIndex >= 0 && static_cast<size_t>(prim.materialIndex) < inst.model->materials.size()) {
                    const VrmMaterial &mat = inst.model->materials[static_cast<size_t>(prim.materialIndex)];
                    if (mat.suppressOutline) continue; // Keep eye catchlights clean
                    primDoubleSided = mat.doubleSided;
                }

                /* Pre-filter active morph targets once per primitive instead of QMap lookup per vertex */
                std::vector<std::pair<size_t, float>> activeMorphs;
                for (size_t mi = 0; mi < prim.morphTargets.size(); ++mi) {
                    const quint64 mk = (static_cast<quint64>(static_cast<quint32>(draw.meshIndex)) << 32)
                        | static_cast<quint64>(static_cast<quint32>(mi));
                    const float mw = eval.activeMorphWeights.value(mk, 0.0f);
                    if (mw > 0.001f) {
                        activeMorphs.emplace_back(mi, mw);
                    }
                }

                SkinnedPrimCache cache;
                cache.prim = &prim;
                cache.worldPos.resize(prim.vertices.size());
                for (size_t vi = 0; vi < prim.vertices.size(); ++vi) {
                    const VrmVertex &v = prim.vertices[vi];
                    QVector3D lp(v.pos[0], v.pos[1], v.pos[2]);
                    for (const auto &[mi, mw] : activeMorphs) {
                        if (vi < prim.morphTargets[mi].positionDeltas.size()) {
                            lp += prim.morphTargets[mi].positionDeltas[vi] * mw;
                        }
                    }
                    if (joints) {
                        QVector3D skinned(0.0f, 0.0f, 0.0f);
                        float wSum = 0.0f;
                        for (int k = 0; k < 4; ++k) {
                            const float w = v.weights[k];
                            if (w <= 1e-5f) continue;
                            const size_t ji = static_cast<size_t>(v.joints[k]);
                            if (ji < joints->size()) {
                                skinned += ((*joints)[ji].map(lp)) * w;
                                wSum += w;
                            }
                        }
                        cache.worldPos[vi] = (wSum > 1e-4f) ? (skinned / wSum) : draw.nodeWorld.map(lp);
                    } else {
                        cache.worldPos[vi] = draw.nodeWorld.map(lp);
                    }
                }

                if (params.depthOcclusionTest) {
                    for (size_t t = 0; t + 2 < prim.indices.size(); t += 3) {
                        const std::uint32_t i0 = prim.indices[t + 0];
                        const std::uint32_t i1 = prim.indices[t + 1];
                        const std::uint32_t i2 = prim.indices[t + 2];
                        if (i0 >= cache.worldPos.size() || i1 >= cache.worldPos.size() || i2 >= cache.worldPos.size()) continue;
                        const QVector3D &p0 = cache.worldPos[i0];
                        const QVector3D &p1 = cache.worldPos[i1];
                        const QVector3D &p2 = cache.worldPos[i2];
                        const QVector3D fn = QVector3D::crossProduct(p1 - p0, p2 - p0);
                        if (fn.lengthSquared() < 1e-10f) continue;
                        const QVector3D triCenter = (p0 + p1 + p2) * (1.0f / 3.0f);
                        if (!primDoubleSided && QVector3D::dotProduct(fn, cam.eye - triCenter) < 0.0f) continue;

                        QPointF s0, s1, s2;
                        float z0 = 1.0f, z1 = 1.0f, z2 = 1.0f;
                        if (!projectPoint(cam.viewProj, p0, s0, z0) ||
                            !projectPoint(cam.viewProj, p1, s1, z1) ||
                            !projectPoint(cam.viewProj, p2, s2, z2)) {
                            continue;
                        }
                        const float x0 = static_cast<float>(s0.x() * zbW);
                        const float y0 = static_cast<float>(s0.y() * zbH);
                        const float x1 = static_cast<float>(s1.x() * zbW);
                        const float y1 = static_cast<float>(s1.y() * zbH);
                        const float x2 = static_cast<float>(s2.x() * zbW);
                        const float y2 = static_cast<float>(s2.y() * zbH);
                        const float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
                        if (std::abs(area) < 1e-5f) continue;
                        const float invArea = 1.0f / area;

                        const int minX = std::max(0, static_cast<int>(std::floor(std::min({x0, x1, x2}))));
                        const int maxX = std::min(zbW - 1, static_cast<int>(std::ceil(std::max({x0, x1, x2}))));
                        const int minY = std::max(0, static_cast<int>(std::floor(std::min({y0, y1, y2}))));
                        const int maxY = std::min(zbH - 1, static_cast<int>(std::ceil(std::max({y0, y1, y2}))));
                        for (int py = minY; py <= maxY; ++py) {
                            const float cy = py + 0.5f;
                            for (int px = minX; px <= maxX; ++px) {
                                const float cx = px + 0.5f;
                                const float w0 = ((x1 - cx) * (y2 - cy) - (y1 - cy) * (x2 - cx)) * invArea;
                                const float w1 = ((x2 - cx) * (y0 - cy) - (y2 - cy) * (x0 - cx)) * invArea;
                                const float w2 = 1.0f - w0 - w1;
                                if (w0 >= -0.001f && w1 >= -0.001f && w2 >= -0.001f) {
                                    const float z = w0 * z0 + w1 * z1 + w2 * z2;
                                    const size_t zi = static_cast<size_t>(py) * static_cast<size_t>(zbW) + static_cast<size_t>(px);
                                    if (z >= 0.0f && z < zBuf[zi]) {
                                        zBuf[zi] = z;
                                    }
                                }
                            }
                        }
                    }
                }
                skinnedPrims.push_back(std::move(cache));
            }
        }
    }

    auto isSampleVisible = [&](const QPointF &normPt, float zSample) -> bool {
        if (!params.depthOcclusionTest) return true;
        const int cx = std::clamp(static_cast<int>(normPt.x() * zbW), 0, zbW - 1);
        const int cy = std::clamp(static_cast<int>(normPt.y() * zbH), 0, zbH - 1);
        float zMin = 1.0f;
        for (int dy = -1; dy <= 1; ++dy) {
            const int yy = std::clamp(cy + dy, 0, zbH - 1);
            for (int dx = -1; dx <= 1; ++dx) {
                const int xx = std::clamp(cx + dx, 0, zbW - 1);
                zMin = std::min(zMin, zBuf[static_cast<size_t>(yy) * static_cast<size_t>(zbW) + static_cast<size_t>(xx)]);
            }
        }
        return (zMin >= 0.9999f) || (zSample <= zMin + 0.0028f);
    };

    std::vector<ProjectedSeg> segments;
    segments.reserve(4096);

    for (const SkinnedPrimCache &cache : skinnedPrims) {
        const VrmPrimitive &prim = *cache.prim;
        const std::vector<QVector3D> &worldPos = cache.worldPos;
        {
            {
                /* Build welded edge adjacency map for this primitive */
                QHash<EdgeKey, AdjEdge> edgeMap;
                edgeMap.reserve(static_cast<qsizetype>(prim.indices.size()));
                for (size_t t = 0; t + 2 < prim.indices.size(); t += 3) {
                    const std::uint32_t i0 = prim.indices[t + 0];
                    const std::uint32_t i1 = prim.indices[t + 1];
                    const std::uint32_t i2 = prim.indices[t + 2];
                    if (i0 >= worldPos.size() || i1 >= worldPos.size() || i2 >= worldPos.size()) continue;
                    const QVector3D &p0 = worldPos[i0];
                    const QVector3D &p1 = worldPos[i1];
                    const QVector3D &p2 = worldPos[i2];
                    QVector3D fn = QVector3D::crossProduct(p1 - p0, p2 - p0);
                    if (fn.lengthSquared() < 1e-10f) continue;
                    fn.normalize();
                    const QVector3D triCenter = (p0 + p1 + p2) * (1.0f / 3.0f);
                    const bool front = QVector3D::dotProduct(fn, cam.eye - triCenter) >= 0.0f;

                    auto reg = [&](const QVector3D &ea, const QVector3D &eb) {
                        const EdgeKey ek = makeEdgeKey(ea, eb);
                        auto it = edgeMap.find(ek);
                        if (it == edgeMap.end()) {
                            AdjEdge ae;
                            ae.p0 = ea; ae.p1 = eb;
                            ae.nA = fn; ae.frontA = front; ae.triCount = 1;
                            edgeMap.insert(ek, ae);
                        } else if (it->triCount == 1) {
                            it->nB = fn; it->frontB = front; it->triCount = 2;
                        } else {
                            ++it->triCount;
                        }
                    };
                    reg(p0, p1);
                    reg(p1, p2);
                    reg(p2, p0);
                }

                /* Classify, project, depth-cull, and pressure-modulate edges */
                const float minLenSq = params.minStrokeLengthPx * params.minStrokeLengthPx;
                for (auto it = edgeMap.constBegin(); it != edgeMap.constEnd(); ++it) {
                    const AdjEdge &e = it.value();
                    bool keep = false;
                    QVector3D edgeN = e.nA;
                    if (e.triCount == 2) {
                        if (e.frontA != e.frontB && params.includeSilhouettes) {
                            keep = true;
                            ++res.silhouetteEdgeCount;
                            edgeN = e.frontA ? e.nA : e.nB;
                        } else if ((e.frontA || e.frontB) && params.includeCreases &&
                                   QVector3D::dotProduct(e.nA, e.nB) < cosCrease) {
                            keep = true;
                            ++res.creaseEdgeCount;
                            edgeN = (e.nA + e.nB).normalized();
                        }
                    } else if (e.triCount == 1 && e.frontA && params.includeMaterialBorders) {
                        keep = true;
                        ++res.silhouetteEdgeCount;
                    }
                    if (!keep) continue;

                    QPointF a2, b2;
                    float zA = 0.0f, zB = 0.0f;
                    if (!projectPoint(cam.viewProj, e.p0, a2, zA) || !projectPoint(cam.viewProj, e.p1, b2, zB)) continue;
                    if ((a2.x() < -0.05 && b2.x() < -0.05) || (a2.x() > 1.05 && b2.x() > 1.05) ||
                        (a2.y() < -0.05 && b2.y() < -0.05) || (a2.y() > 1.05 && b2.y() > 1.05)) {
                        continue;
                    }
                    const double dxPx = (b2.x() - a2.x()) * widthPx;
                    const double dyPx = (b2.y() - a2.y()) * heightPx;
                    if (dxPx * dxPx + dyPx * dyPx < 2.25) continue;

                    if (params.depthOcclusionTest) {
                        int visCount = 0;
                        constexpr float kTs[3] = {0.20f, 0.50f, 0.80f};
                        for (float t : kTs) {
                            QPointF sp;
                            float zs = 1.0f;
                            if (projectPoint(cam.viewProj, e.p0 * (1.0f - t) + e.p1 * t, sp, zs)) {
                                if (sp.x() >= 0.0 && sp.x() <= 1.0 && sp.y() >= 0.0 && sp.y() <= 1.0) {
                                    if (isSampleVisible(sp, zs)) ++visCount;
                                } else {
                                    ++visCount;
                                }
                            }
                        }
                        if (visCount < 2) {
                            continue;
                        }
                    }

                    const float ndl = std::clamp(QVector3D::dotProduct(edgeN, lDir), -1.0f, 1.0f);
                    const float pressure = std::clamp(0.95f - 0.52f * (ndl * 0.5f + 0.5f), 0.38f, 1.0f);
                    segments.push_back({a2, b2, pressure});
                }
                (void)minLenSq;
            }
        }
    }

    if (segments.empty()) {
        res.summary = QStringLiteral("No visible vector contours extracted.");
        return res;
    }

    /* Chain adjacent projected segments into continuous polylines */
    QHash<quint64, std::vector<size_t>> adj;
    adj.reserve(static_cast<qsizetype>(segments.size() * 2));
    for (size_t i = 0; i < segments.size(); ++i) {
        adj[quant2D(segments[i].a, widthPx, heightPx)].push_back(i);
        adj[quant2D(segments[i].b, widthPx, heightPx)].push_back(i);
    }

    std::vector<bool> used(segments.size(), false);
    const double minStrokePx = std::max(2.0f, params.minStrokeLengthPx);
    const QString batchTag = QUuid::createUuid().toString(QUuid::WithoutBraces).left(6);

    for (size_t i = 0; i < segments.size(); ++i) {
        if (used[i]) continue;
        used[i] = true;
        QList<StrokePoint> chain;
        chain.append({segments[i].a, segments[i].pressure});
        chain.append({segments[i].b, segments[i].pressure});

        // Extend forward
        for (int iter = 0; iter < 120; ++iter) {
            const quint64 tailKey = quant2D(chain.last().position, widthPx, heightPx);
            const auto it = adj.constFind(tailKey);
            if (it == adj.constEnd()) break;
            bool found = false;
            for (size_t cand : *it) {
                if (used[cand]) continue;
                used[cand] = true;
                const quint64 kA = quant2D(segments[cand].a, widthPx, heightPx);
                const QPointF nextPt = (kA == tailKey) ? segments[cand].b : segments[cand].a;
                chain.append({nextPt, segments[cand].pressure});
                found = true;
                break;
            }
            if (!found) break;
        }

        // Compute pixel length and discard tiny specks
        double lenPx = 0.0;
        for (int p = 1; p < chain.size(); ++p) {
            const double dx = (chain[p].position.x() - chain[p - 1].position.x()) * widthPx;
            const double dy = (chain[p].position.y() - chain[p - 1].position.y()) * heightPx;
            lenPx += std::sqrt(dx * dx + dy * dy);
        }
        if (lenPx < minStrokePx) continue;

        /* Simplify via Crow Studio RDP and apply subtle nib entry/exit taper */
        QList<StrokePoint> simplified = (chain.size() > 3)
            ? StrokeEngine::simplify(chain, 0.0012)
            : chain;
        if (simplified.size() >= 3) {
            simplified.first().pressure = std::min(simplified.first().pressure, 0.36);
            simplified.last().pressure = std::min(simplified.last().pressure, 0.34);
        }

        StrokeNode sn;
        sn.id = QStringLiteral("vec3d-%1-%2").arg(batchTag).arg(res.chainedStrokeCount + 1);
        sn.tool = QStringLiteral("Ink");
        sn.layerName = QStringLiteral("Drawing");
        sn.color = QColor(0, 0, 0);
        sn.baseWidth = std::max(1.2, params.baseInkWidthMm * 4.5);
        sn.widthMm = params.baseInkWidthMm;
        sn.opacity = 1.0;
        sn.pressureSize = true;
        sn.minWidthFactor = 0.25;
        sn.analogGrain = 0.06;
        sn.coordSpace = QStringLiteral("panelNorm");
        sn.points = std::move(simplified);
        res.strokes.append(std::move(sn));
        ++res.chainedStrokeCount;
    }

    res.success = !res.strokes.isEmpty();
    res.summary = QStringLiteral("Extracted %1 editable vector ink strokes (%2 silhouette + %3 crease edges).")
        .arg(res.chainedStrokeCount).arg(res.silhouetteEdgeCount).arg(res.creaseEdgeCount);
    return res;
}

} // namespace Render3D
