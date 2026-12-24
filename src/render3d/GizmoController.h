#pragma once

#include "PoseEngine.h"

#include <QColor>
#include <QPointF>
#include <QQuaternion>
#include <QVector3D>
#include <memory>
#include <vector>

namespace Render3D
{

struct GizmoOverlayTri2D
{
    QPointF p0;
    QPointF p1;
    QPointF p2;
    QColor color;
    float depth = 0.0f;
};

/* PImpl wrapper over tinygizmo providing pixel-ray unprojection, 2D triangle overlay
 * projection through CameraMatrices, and safe quaternion/translation dragging. */
class GizmoController
{
public:
    GizmoController();
    ~GizmoController();

    GizmoController(const GizmoController &) = delete;
    GizmoController &operator=(const GizmoController &) = delete;

    void setViewportSize(int width, int height);
    void setCamera(const CameraMatrices &cam, float fovDeg);
    void setTargetTransform(const QVector3D &worldPos, const QQuaternion &worldRot);
    void setRotateMode(bool rotateMode);
    bool rotateMode() const;

    bool updatePointer(
        const QPointF &pixelPos,
        bool leftMouseDown,
        QQuaternion *outNewWorldRot = nullptr,
        QVector3D *outNewWorldPos = nullptr);

    const std::vector<GizmoOverlayTri2D> &overlayTriangles() const;
    bool isActive() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace Render3D
