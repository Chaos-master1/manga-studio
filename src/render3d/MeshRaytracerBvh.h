#pragma once

#include "PoseEngine.h"
#include "VrmTypes.h"

#include <QVector3D>
#include <cstdint>
#include <memory>
#include <vector>

namespace Render3D
{

struct RayHitResult
{
    bool hit = false;
    float t = 0.0f;
    QVector3D worldPos;
    QVector3D worldNormal;
    int meshIndex = -1;
    int primitiveIndex = -1;
    int triangleIndex = -1;
};

/* Wave 40: AVX2-accelerated BVH raytracer powered by jbikker/tinybvh.
 * Drives live interactive mouse-drag 3D sculpting AND raytraced cavity AO (RTAO). */
class MeshRaytracerBvh
{
public:
    MeshRaytracerBvh();
    ~MeshRaytracerBvh();

    MeshRaytracerBvh(const MeshRaytracerBvh &) = delete;
    MeshRaytracerBvh &operator=(const MeshRaytracerBvh &) = delete;

    bool buildFromModel(const VrmModel &model);
    bool isValid() const { return m_triangleCount > 0; }
    int triangleCount() const { return m_triangleCount; }
    double lastBuildMs() const { return m_lastBuildMs; }

    RayHitResult intersectRay(const QVector3D &origin, const QVector3D &dir) const;
    RayHitResult raycastViewport(const CameraMatrices &cam, float normX, float normY) const;

    /* Shoots Fibonacci-hemisphere occlusion rays via tinybvh and writes cavity AO [0.25..1.0] to v.vertexAo. */
    static int bakeRaytracedAo(VrmModel &model, int samplesPerVertex = 16, float maxDist = 0.24f);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    int m_triangleCount = 0;
    double m_lastBuildMs = 0.0;
};

} // namespace Render3D
