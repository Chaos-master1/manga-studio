#include "MeshRaytracerBvh.h"

#ifdef _MSC_VER
#pragma warning(disable: 4702)
#pragma warning(push, 0)
#endif
#define TINYBVH_IMPLEMENTATION
#include "tiny_bvh.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QElapsedTimer>
#include <QMatrix4x4>
#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Render3D
{

namespace
{

struct TriMeta
{
    int meshIndex = -1;
    int primitiveIndex = -1;
    int triangleIndex = -1;
    QVector3D faceNormal;
};

constexpr float kTwoPi = 6.28318530718f;
constexpr float kGoldenAngle = 2.39996322973f;

void buildOrthonormalBasis(const QVector3D &n, QVector3D &t, QVector3D &b)
{
    const QVector3D up = (std::abs(n.y()) < 0.9f) ? QVector3D(0.0f, 1.0f, 0.0f) : QVector3D(1.0f, 0.0f, 0.0f);
    t = QVector3D::crossProduct(up, n).normalized();
    b = QVector3D::crossProduct(n, t).normalized();
}

} // namespace

struct MeshRaytracerBvh::Impl
{
    tinybvh::BVH bvh;
    std::vector<tinybvh::bvhvec4> tris;
    std::vector<TriMeta> meta;
};

MeshRaytracerBvh::MeshRaytracerBvh()
    : m_impl(std::make_unique<Impl>())
{
}

MeshRaytracerBvh::~MeshRaytracerBvh() = default;

bool MeshRaytracerBvh::buildFromModel(const VrmModel &model)
{
    QElapsedTimer timer;
    timer.start();

    m_impl->tris.clear();
    m_impl->meta.clear();
    m_triangleCount = 0;

    for (size_t mi = 0; mi < model.meshes.size(); ++mi) {
        const auto &mesh = model.meshes[mi];
        for (size_t pi = 0; pi < mesh.primitives.size(); ++pi) {
            const auto &prim = mesh.primitives[pi];
            const size_t vCount = prim.vertices.size();
            for (size_t ti = 0; ti + 2 < prim.indices.size(); ti += 3) {
                const std::uint32_t i0 = prim.indices[ti + 0];
                const std::uint32_t i1 = prim.indices[ti + 1];
                const std::uint32_t i2 = prim.indices[ti + 2];
                if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;

                const auto &v0 = prim.vertices[i0];
                const auto &v1 = prim.vertices[i1];
                const auto &v2 = prim.vertices[i2];
                const QVector3D p0(v0.pos[0], v0.pos[1], v0.pos[2]);
                const QVector3D p1(v1.pos[0], v1.pos[1], v1.pos[2]);
                const QVector3D p2(v2.pos[0], v2.pos[1], v2.pos[2]);
                if (!std::isfinite(p0.x()) || !std::isfinite(p0.y()) || !std::isfinite(p0.z())
                    || !std::isfinite(p1.x()) || !std::isfinite(p1.y()) || !std::isfinite(p1.z())
                    || !std::isfinite(p2.x()) || !std::isfinite(p2.y()) || !std::isfinite(p2.z())) {
                    continue;
                }
                const QVector3D fn = QVector3D::crossProduct(p1 - p0, p2 - p0);
                if (!std::isfinite(fn.x()) || !std::isfinite(fn.y()) || !std::isfinite(fn.z()) || !(fn.lengthSquared() >= 1e-12f)) {
                    continue;
                }

                m_impl->tris.push_back(tinybvh::bvhvec4(p0.x(), p0.y(), p0.z(), 0.0f));
                m_impl->tris.push_back(tinybvh::bvhvec4(p1.x(), p1.y(), p1.z(), 0.0f));
                m_impl->tris.push_back(tinybvh::bvhvec4(p2.x(), p2.y(), p2.z(), 0.0f));
                m_impl->meta.push_back({
                    static_cast<int>(mi),
                    static_cast<int>(pi),
                    static_cast<int>(ti / 3),
                    fn.normalized()
                });
            }
        }
    }

    m_triangleCount = static_cast<int>(m_impl->meta.size());
    if (m_triangleCount == 0) {
        m_lastBuildMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
        return false;
    }

    m_impl->bvh.Build(m_impl->tris.data(), static_cast<uint32_t>(m_triangleCount));
    m_lastBuildMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
    return true;
}

RayHitResult MeshRaytracerBvh::intersectRay(const QVector3D &origin, const QVector3D &dir) const
{
    RayHitResult out;
    if (m_triangleCount <= 0 || dir.lengthSquared() < 1e-10f) {
        return out;
    }
    const QVector3D d = dir.normalized();
    tinybvh::Ray ray(
        tinybvh::bvhvec3(origin.x(), origin.y(), origin.z()),
        tinybvh::bvhvec3(d.x(), d.y(), d.z()));
    m_impl->bvh.Intersect(ray);

    if (ray.hit.t < 1e29f && ray.hit.prim < static_cast<uint32_t>(m_impl->meta.size())) {
        const TriMeta &tm = m_impl->meta[ray.hit.prim];
        out.hit = true;
        out.t = ray.hit.t;
        out.worldPos = origin + d * ray.hit.t;
        out.worldNormal = tm.faceNormal;
        out.meshIndex = tm.meshIndex;
        out.primitiveIndex = tm.primitiveIndex;
        out.triangleIndex = tm.triangleIndex;
    }
    return out;
}

RayHitResult MeshRaytracerBvh::raycastViewport(const CameraMatrices &cam, float normX, float normY) const
{
    bool invOk = false;
    const QMatrix4x4 invVp = cam.viewProj.inverted(&invOk);
    if (!invOk) {
        return {};
    }
    const float ndcX = normX * 2.0f - 1.0f;
    const float ndcY = 1.0f - normY * 2.0f;
    const QVector4D pNearH = invVp * QVector4D(ndcX, ndcY, 0.0f, 1.0f);
    const QVector4D pFarH = invVp * QVector4D(ndcX, ndcY, 1.0f, 1.0f);
    if (std::abs(pNearH.w()) < 1e-6f || std::abs(pFarH.w()) < 1e-6f) {
        return {};
    }
    const QVector3D pNear = pNearH.toVector3D() / pNearH.w();
    const QVector3D pFar = pFarH.toVector3D() / pFarH.w();
    return intersectRay(pNear, pFar - pNear);
}

int MeshRaytracerBvh::bakeRaytracedAo(VrmModel &model, int samplesPerVertex, float maxDist)
{
    MeshRaytracerBvh tracer;
    if (!tracer.buildFromModel(model)) {
        return 0;
    }
    const int samples = std::clamp(samplesPerVertex, 4, 64);
    const float dist = std::clamp(maxDist, 0.04f, 1.2f);
    const float bias = 0.0045f;

    /* Precompute cosine-weighted Fibonacci hemisphere samples in tangent space */
    std::vector<QVector3D> hemiDirs;
    hemiDirs.reserve(static_cast<size_t>(samples));
    for (int s = 0; s < samples; ++s) {
        const float u = (static_cast<float>(s) + 0.5f) / static_cast<float>(samples);
        const float sinTheta = std::sqrt(u);
        const float cosTheta = std::sqrt(std::max(0.0f, 1.0f - u));
        const float phi = kGoldenAngle * static_cast<float>(s);
        hemiDirs.emplace_back(sinTheta * std::cos(phi), sinTheta * std::sin(phi), cosTheta);
    }

    int shadedVerts = 0;
    for (auto &mesh : model.meshes) {
        for (auto &prim : mesh.primitives) {
            for (auto &v : prim.vertices) {
                QVector3D n(v.smoothNormal[0], v.smoothNormal[1], v.smoothNormal[2]);
                if (n.lengthSquared() < 1e-6f) {
                    n = QVector3D(v.normal[0], v.normal[1], v.normal[2]);
                }
                if (n.lengthSquared() < 1e-6f) {
                    v.vertexAo = 1.0f;
                    continue;
                }
                n.normalize();
                const QVector3D p(v.pos[0], v.pos[1], v.pos[2]);
                const QVector3D origin = p + n * bias;

                QVector3D tVec, bVec;
                buildOrthonormalBasis(n, tVec, bVec);

                int occluded = 0;
                for (int s = 0; s < samples; ++s) {
                    const QVector3D &hd = hemiDirs[static_cast<size_t>(s)];
                    const QVector3D rd = (tVec * hd.x() + bVec * hd.y() + n * hd.z()).normalized();
                    tinybvh::Ray r(
                        tinybvh::bvhvec3(origin.x(), origin.y(), origin.z()),
                        tinybvh::bvhvec3(rd.x(), rd.y(), rd.z()),
                        dist);
                    if (tracer.m_impl->bvh.IsOccluded(r)) {
                        ++occluded;
                    }
                }
                const float rawAo = 1.0f - (static_cast<float>(occluded) / static_cast<float>(samples));
                v.vertexAo = std::clamp(0.25f + 0.75f * rawAo, 0.25f, 1.0f);
                ++shadedVerts;
            }
        }
    }
    (void)kTwoPi;
    return shadedVerts;
}

} // namespace Render3D
