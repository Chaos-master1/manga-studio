#include "GizmoController.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "tiny-gizmo.hpp"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QtMath>
#include <QMatrix3x3>
#include <QMatrix4x4>
#include <QVector4D>
#include <algorithm>
#include <cmath>

namespace Render3D
{

namespace
{

minalg::float3 toMg3(const QVector3D &v)
{
    return {v.x(), v.y(), v.z()};
}

minalg::float4 toMgQuat(const QQuaternion &q)
{
    const QQuaternion n = q.isNull() ? QQuaternion() : q.normalized();
    return {n.x(), n.y(), n.z(), n.scalar()};
}

QQuaternion fromMgQuat(const minalg::float4 &q)
{
    const QQuaternion qq(q.w, q.x, q.y, q.z);
    if (qq.isNull() || !std::isfinite(qq.scalar()) || !std::isfinite(qq.x()) || !std::isfinite(qq.y()) || !std::isfinite(qq.z())) {
        return QQuaternion();
    }
    return qq.normalized();
}

QQuaternion cameraOrientationFromView(const QMatrix4x4 &view)
{
    bool ok = false;
    const QMatrix4x4 invView = view.inverted(&ok);
    if (!ok) {
        return QQuaternion();
    }
    const QVector3D c0 = invView.column(0).toVector3D().normalized();
    const QVector3D c1 = invView.column(1).toVector3D().normalized();
    const QVector3D c2 = invView.column(2).toVector3D().normalized();
    QMatrix3x3 r3;
    r3(0, 0) = c0.x(); r3(1, 0) = c0.y(); r3(2, 0) = c0.z();
    r3(0, 1) = c1.x(); r3(1, 1) = c1.y(); r3(2, 1) = c1.z();
    r3(0, 2) = c2.x(); r3(1, 2) = c2.y(); r3(2, 2) = c2.z();
    return QQuaternion::fromRotationMatrix(r3).normalized();
}

} // namespace

struct GizmoController::Impl
{
    tinygizmo::gizmo_context ctx;
    tinygizmo::rigid_transform xform;
    CameraMatrices cam;
    int viewportW = 280;
    int viewportH = 260;
    float fovDeg = 35.0f;
    bool rotateMode = true;
    bool modeDirty = true;
    bool active = false;
    std::vector<GizmoOverlayTri2D> tris;

    tinygizmo::gizmo_application_state buildState(const QPointF &pixelPos, bool mouseDown) const
    {
        tinygizmo::gizmo_application_state st;
        const float w = static_cast<float>(std::max(1, viewportW));
        const float h = static_cast<float>(std::max(1, viewportH));
        st.viewport_size = {w, h};
        st.mouse_left = mouseDown;
        st.screenspace_scale = 90.0f;
        st.cam.yfov = qDegreesToRadians(std::clamp(fovDeg, 10.0f, 120.0f));
        st.cam.near_clip = std::max(0.01f, cam.nearPlane);
        st.cam.far_clip = std::max(st.cam.near_clip + 1.0f, cam.farPlane);
        st.cam.position = toMg3(cam.eye);
        st.cam.orientation = toMgQuat(cameraOrientationFromView(cam.view));

        const double nx = (2.0 * pixelPos.x() / static_cast<double>(w)) - 1.0;
        const double ny = 1.0 - (2.0 * pixelPos.y() / static_cast<double>(h));
        bool invOk = false;
        const QMatrix4x4 invVp = cam.viewProj.inverted(&invOk);
        QVector3D origin = cam.eye;
        QVector3D dir(0.0f, 0.0f, -1.0f);
        if (invOk) {
            const QVector4D pNear = invVp.map(QVector4D(static_cast<float>(nx), static_cast<float>(ny), 0.0f, 1.0f));
            const QVector4D pFar = invVp.map(QVector4D(static_cast<float>(nx), static_cast<float>(ny), 1.0f, 1.0f));
            if (std::abs(pNear.w()) > 1e-5f && std::abs(pFar.w()) > 1e-5f) {
                const QVector3D wNear = pNear.toVector3DAffine();
                const QVector3D wFar = pFar.toVector3DAffine();
                origin = wNear;
                dir = (wFar - wNear).normalized();
            }
        }
        st.ray_origin = toMg3(origin);
        st.ray_direction = toMg3(dir);
        return st;
    }

    void syncModeIfNeeded(const QPointF &pixelPos)
    {
        if (!modeDirty) {
            return;
        }
        tinygizmo::gizmo_application_state s0 = buildState(pixelPos, false);
        s0.hotkey_ctrl = true;
        ctx.update(s0);

        tinygizmo::gizmo_application_state s1 = s0;
        s1.hotkey_ctrl = true;
        s1.hotkey_rotate = rotateMode;
        s1.hotkey_translate = !rotateMode;
        ctx.update(s1);
        modeDirty = false;
    }
};

GizmoController::GizmoController()
    : m_impl(std::make_unique<Impl>())
{
    m_impl->ctx.render = [this](const tinygizmo::geometry_mesh &mesh) {
        const float w = static_cast<float>(std::max(1, m_impl->viewportW));
        const float h = static_cast<float>(std::max(1, m_impl->viewportH));

        auto projectVert = [&](const tinygizmo::geometry_vertex &v, QPointF &outPt, float &outDepth) -> bool {
            const QVector4D clip = m_impl->cam.viewProj.map(QVector4D(v.position.x, v.position.y, v.position.z, 1.0f));
            if (clip.w() <= 1e-4f) {
                return false;
            }
            const float invW = 1.0f / clip.w();
            const float sx = (clip.x() * invW * 0.5f + 0.5f) * w;
            const float sy = (0.5f - clip.y() * invW * 0.5f) * h;
            if (!std::isfinite(sx) || !std::isfinite(sy)) {
                return false;
            }
            outPt = QPointF(sx, sy);
            outDepth = clip.z() * invW;
            return true;
        };

        for (const minalg::uint3 &tri : mesh.triangles) {
            if (tri.x >= mesh.vertices.size() || tri.y >= mesh.vertices.size() || tri.z >= mesh.vertices.size()) {
                continue;
            }
            const auto &v0 = mesh.vertices[tri.x];
            const auto &v1 = mesh.vertices[tri.y];
            const auto &v2 = mesh.vertices[tri.z];
            QPointF p0, p1, p2;
            float d0 = 0.0f, d1 = 0.0f, d2 = 0.0f;
            if (!projectVert(v0, p0, d0) || !projectVert(v1, p1, d1) || !projectVert(v2, p2, d2)) {
                continue;
            }
            GizmoOverlayTri2D out;
            out.p0 = p0;
            out.p1 = p1;
            out.p2 = p2;
            out.depth = (d0 + d1 + d2) / 3.0f;
            out.color = QColor::fromRgbF(
                std::clamp(v0.color.x, 0.0f, 1.0f),
                std::clamp(v0.color.y, 0.0f, 1.0f),
                std::clamp(v0.color.z, 0.0f, 1.0f),
                std::clamp(v0.color.w, 0.35f, 0.92f));
            m_impl->tris.push_back(out);
        }
    };
}

GizmoController::~GizmoController() = default;

void GizmoController::setViewportSize(int width, int height)
{
    m_impl->viewportW = std::max(1, width);
    m_impl->viewportH = std::max(1, height);
}

void GizmoController::setCamera(const CameraMatrices &cam, float fovDeg)
{
    m_impl->cam = cam;
    m_impl->fovDeg = fovDeg;
}

void GizmoController::setTargetTransform(const QVector3D &worldPos, const QQuaternion &worldRot)
{
    m_impl->xform.position = toMg3(worldPos);
    m_impl->xform.orientation = toMgQuat(worldRot);
    m_impl->xform.scale = {1.0f, 1.0f, 1.0f};
}

void GizmoController::setRotateMode(bool rotateMode)
{
    if (m_impl->rotateMode != rotateMode) {
        m_impl->rotateMode = rotateMode;
        m_impl->modeDirty = true;
    }
}

bool GizmoController::rotateMode() const
{
    return m_impl->rotateMode;
}

bool GizmoController::updatePointer(
    const QPointF &pixelPos,
    bool leftMouseDown,
    QQuaternion *outNewWorldRot,
    QVector3D *outNewWorldPos)
{
    m_impl->syncModeIfNeeded(pixelPos);

    const tinygizmo::gizmo_application_state st = m_impl->buildState(pixelPos, leftMouseDown);
    m_impl->ctx.update(st);

    const bool changed = tinygizmo::transform_gizmo("bone_gizmo", m_impl->ctx, m_impl->xform);
    m_impl->active = leftMouseDown && changed;

    m_impl->tris.clear();
    m_impl->ctx.draw();
    std::sort(m_impl->tris.begin(), m_impl->tris.end(), [](const GizmoOverlayTri2D &a, const GizmoOverlayTri2D &b) {
        return a.depth > b.depth;
    });

    if (changed) {
        if (outNewWorldRot) {
            *outNewWorldRot = fromMgQuat(m_impl->xform.orientation);
        }
        if (outNewWorldPos) {
            const auto &p = m_impl->xform.position;
            if (std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)) {
                *outNewWorldPos = QVector3D(p.x, p.y, p.z);
            }
        }
    }
    return changed;
}

const std::vector<GizmoOverlayTri2D> &GizmoController::overlayTriangles() const
{
    return m_impl->tris;
}

bool GizmoController::isActive() const
{
    return m_impl->active;
}

} // namespace Render3D
