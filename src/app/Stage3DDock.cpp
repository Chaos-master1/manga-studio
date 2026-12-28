#include "Stage3DDock.h"
#include "CharacterForgeDialog.h"
#include "CrowCharProfile.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "../render3d/AnimeCharacterBuilder.h"
#include "../render3d/GizmoController.h"
#include "../render3d/GlbVrmLoader.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/Stage3DRhiViewport.h"
#include "../render3d/StagePropFactory.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMatrix3x3>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QUuid>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace
{

QQuaternion rotationFromMatrixCol3(const QMatrix4x4 &m)
{
    const QVector3D c0 = m.column(0).toVector3D().normalized();
    const QVector3D c1 = m.column(1).toVector3D().normalized();
    const QVector3D c2 = m.column(2).toVector3D().normalized();
    QMatrix3x3 r3;
    r3(0, 0) = c0.x(); r3(1, 0) = c0.y(); r3(2, 0) = c0.z();
    r3(0, 1) = c1.x(); r3(1, 1) = c1.y(); r3(2, 1) = c1.z();
    r3(0, 2) = c2.x(); r3(1, 2) = c2.y(); r3(2, 2) = c2.z();
    return QQuaternion::fromRotationMatrix(r3).normalized();
}

bool queryBoneGizmoState(
    const PanelScene3D &scene,
    Panel3DManager &mgr,
    const QString &boneName,
    int charIndex,
    float aspect,
    Render3D::CameraMatrices &outCam,
    float &outFovDeg,
    QVector3D &outPos,
    QQuaternion &outWorldRot,
    QQuaternion &outParentRot)
{
    if (boneName.isEmpty() || boneName == QLatin1String("Off")) {
        return false;
    }
    const std::vector<Render3D::PosedCharacterInstance> instances = Panel3DManager::toRenderInstances(scene, mgr);
    const size_t ci = (charIndex >= 0 && static_cast<size_t>(charIndex) < instances.size())
        ? static_cast<size_t>(charIndex) : static_cast<size_t>(0);
    if (instances.empty() || !instances[ci].model || !instances[ci].model->valid) {
        return false;
    }
    const Render3D::Camera3DParams camParams = Panel3DManager::toRenderCamera(scene.camera);
    outFovDeg = camParams.fovDeg;
    outCam = Render3D::PoseEngine::computeCameraMatrices(instances, camParams, aspect);

    const Render3D::EvaluatedCharacter eval = Render3D::PoseEngine::evaluateCharacter(instances[ci]);
    const auto &map = instances[ci].model->humanoid.boneNameToNodeIndex;
    const int nodeIdx = map.value(boneName, -1);
    if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= eval.nodeWorldMatrices.size()) {
        return false;
    }
    const QMatrix4x4 &bm = eval.nodeWorldMatrices[static_cast<size_t>(nodeIdx)];
    outPos = bm.column(3).toVector3D();
    outWorldRot = rotationFromMatrixCol3(bm);

    const int parentIdx = instances[ci].model->nodes[static_cast<size_t>(nodeIdx)].parentIndex;
    if (parentIdx >= 0 && static_cast<size_t>(parentIdx) < eval.nodeWorldMatrices.size()) {
        outParentRot = rotationFromMatrixCol3(eval.nodeWorldMatrices[static_cast<size_t>(parentIdx)]);
    } else {
        outParentRot = rotationFromMatrixCol3(eval.instanceWorld);
    }
    return true;
}

} // namespace

Stage3DPreviewWidget::Stage3DPreviewWidget(QWidget *parent)
    : QWidget(parent)
    , m_rhiViewport(new Stage3DRhiViewport(this))
    , m_gizmo(std::make_unique<Render3D::GizmoController>())
{
    setMinimumHeight(230);
    setMaximumHeight(320);
    setCursor(Qt::OpenHandCursor);
    setMouseTracking(true);
    m_gizmo->setRotateMode(true);

    m_rhiViewport->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_rhiViewport->setVisible(false);
    m_rhiViewport->setRenderCallback([this](Render3D::LtMangaRenderer &renderer, int widthPx, int heightPx, void *dstTex, qint64 *outMs) -> bool {
        if (!m_session || !m_panel3DManager) {
            return false;
        }
        const PanelNode *panel = m_session->activePanel();
        if (!panel || !panel->scene3d.enabled) {
            return false;
        }
        const auto instances = Panel3DManager::toRenderInstances(panel->scene3d, *m_panel3DManager);
        const auto cam = Panel3DManager::toRenderCamera(panel->scene3d.camera);
        const auto lt = Panel3DManager::toRenderLt(panel->scene3d.lt, widthPx, heightPx, panel->scene3d.bluePencilDraftMode);
        return renderer.renderSceneToTexture(instances, cam, lt, dstTex, outMs);
    });
}

Stage3DPreviewWidget::~Stage3DPreviewWidget() = default;

void Stage3DPreviewWidget::setContext(StudioSession *session, Panel3DManager *manager)
{
    m_session = session;
    m_panel3DManager = manager;
    refreshPreview();
}

void Stage3DPreviewWidget::setZeroCopyEnabled(bool enabled)
{
    m_zeroCopyEnabled = enabled;
    refreshPreview();
}

void Stage3DPreviewWidget::refreshPreview()
{
    if (m_rhiViewport) {
        const PanelNode *panel = m_session ? m_session->activePanel() : nullptr;
        const bool showRhi = m_zeroCopyEnabled
            && panel && panel->scene3d.enabled
            && panel->scene3d.renderState != PanelRenderState::Baked
            && m_activeGizmoBone == QLatin1String("Off");
        if (m_rhiViewport->isVisible() != showRhi) {
            m_rhiViewport->setVisible(showRhi);
        }
        if (showRhi) {
            m_rhiViewport->setGeometry(rect());
            m_rhiViewport->update();
        }
    }
    update();
}

void Stage3DPreviewWidget::setTargetCharacterIndex(int idx)
{
    m_targetCharIndex = std::max(0, idx);
    update();
}

bool Stage3DPreviewWidget::applyBoneQuaternionDelta(
    PanelScene3D &scene, int charIndex, const QString &boneName, const QQuaternion &deltaLocal)
{
    if (charIndex < 0 || charIndex >= scene.characters.size()) return false;
    if (boneName.trimmed().isEmpty() || boneName == QLatin1String("Off")) return false;
    if (deltaLocal.isNull()) return false;
    const QQuaternion cur = scene.characters[charIndex].boneQuaternions.value(boneName, QQuaternion());
    const QQuaternion next = (deltaLocal.normalized() * cur.normalized()).normalized();
    if (next.isNull() || !std::isfinite(next.scalar())) return false;
    scene.characters[charIndex].boneQuaternions.insert(boneName, next);
    return true;
}

bool Stage3DPreviewWidget::applyIkTargetDelta(
    PanelScene3D &scene, int charIndex, const QString &ikBoneName, const QVector3D &deltaWorld, Panel3DManager *mgr)
{
    if (charIndex < 0 || charIndex >= scene.characters.size()) return false;
    const QString b = ikBoneName.trimmed();
    if (b != QLatin1String("leftHand") && b != QLatin1String("rightHand")
        && b != QLatin1String("leftFoot") && b != QLatin1String("rightFoot")) {
        return false;
    }
    Panel3DCharacter &ch = scene.characters[charIndex];
    QVector3D curTarget;
    if (ch.ikTargets.contains(b)) {
        curTarget = ch.ikTargets.value(b);
    } else if (mgr) {
        const auto instances = Panel3DManager::toRenderInstances(scene, *mgr);
        if (static_cast<size_t>(charIndex) < instances.size() && instances[static_cast<size_t>(charIndex)].model) {
            const Render3D::EvaluatedCharacter ev = Render3D::PoseEngine::evaluateCharacter(instances[static_cast<size_t>(charIndex)]);
            const int bIdx = instances[static_cast<size_t>(charIndex)].model->humanoid.boneNameToNodeIndex.value(b, -1);
            if (bIdx >= 0 && static_cast<size_t>(bIdx) < ev.nodeWorldMatrices.size()) {
                curTarget = ev.nodeWorldMatrices[static_cast<size_t>(bIdx)].column(3).toVector3D();
            }
        }
    }
    ch.ikTargets.insert(b, curTarget + deltaWorld);
    return true;
}

void Stage3DPreviewWidget::setActiveGizmoBone(const QString &boneName)
{
    m_activeGizmoBone = boneName.isEmpty() ? QStringLiteral("Off") : boneName;
    m_gizmoDragging = false;
    refreshPreview();
}

void Stage3DPreviewWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_rhiViewport) {
        m_rhiViewport->setGeometry(rect());
    }
}

void Stage3DPreviewWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    if (m_rhiViewport && m_rhiViewport->isVisible() && m_rhiViewport->isZeroCopyActive()) {
        painter.fillRect(rect(), QColor(246, 245, 242));
        painter.setPen(QPen(QColor("#2b3242"), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
        return;
    }

    painter.fillRect(rect(), QColor("#14171e"));

    if (!m_session || !m_panel3DManager) {
        painter.setPen(QColor(110, 106, 98));
        painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("3D Stage unavailable"));
        return;
    }

    const PanelNode *panel = m_session->activePanel();
    if (!panel || !panel->scene3d.enabled) {
        painter.setPen(QColor(95, 90, 82));
        painter.drawText(
            rect().adjusted(14, 14, -14, -14),
            Qt::AlignCenter | Qt::TextWordWrap,
            QStringLiteral("Selected panel is 2D only.\nClick 'Enable 3D Stage' below to pose a .vrm or mannequin and extract manga LT lineart + screentones."));
        return;
    }

    QElapsedTimer timer;
    timer.start();
    const int w = std::max(128, qRound(width() * std::max<qreal>(1.0, devicePixelRatioF())));
    const int h = std::max(128, qRound(height() * std::max<qreal>(1.0, devicePixelRatioF())));
    const Render3D::LtRenderOutput out = m_panel3DManager->renderPanelScene(panel->scene3d, w, h, false);
    m_lastRenderMs = timer.elapsed();

    if (out.success && !out.compositePreview.isNull()) {
        const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
        const QImage &img = out.compositePreview;
        const QSize fitted = img.size().scaled(size(), Qt::KeepAspectRatio);
        const QRect targetRect(
            (width() - fitted.width()) / 2,
            (height() - fitted.height()) / 2,
            fitted.width(),
            fitted.height());
        Q_UNUSED(dpr);
        painter.save();
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(targetRect, img);
        painter.restore();
        painter.setPen(QPen(QColor(180, 176, 168), 1));
        painter.drawRect(targetRect.adjusted(0, 0, -1, -1));
    } else {
        painter.setPen(QColor(160, 45, 35));
        painter.drawText(
            rect().adjusted(12, 12, -12, -12),
            Qt::AlignCenter | Qt::TextWordWrap,
            out.errorMessage.isEmpty() ? QStringLiteral("D3D11 Render failed.") : out.errorMessage);
    }

    /* Draw interactive 3D bone gizmo overlay (tinygizmo) when a target bone is active */
    if (m_gizmo && m_activeGizmoBone != QLatin1String("Off")) {
        Render3D::CameraMatrices cam;
        float fovDeg = 35.0f;
        QVector3D bonePos;
        QQuaternion boneRot, parentRot;
        const float aspect = static_cast<float>(std::max(1, width())) / static_cast<float>(std::max(1, height()));
        if (queryBoneGizmoState(panel->scene3d, *m_panel3DManager, m_activeGizmoBone, m_targetCharIndex, aspect, cam, fovDeg, bonePos, boneRot, parentRot)) {
            m_gizmo->setViewportSize(std::max(1, width()), std::max(1, height()));
            m_gizmo->setCamera(cam, fovDeg);
            m_gizmo->setTargetTransform(bonePos, boneRot);
            if (!m_gizmoDragging) {
                m_gizmo->updatePointer(m_lastHoverPos, false);
            }
            painter.save();
            painter.setPen(Qt::NoPen);
            for (const Render3D::GizmoOverlayTri2D &tri : m_gizmo->overlayTriangles()) {
                QPolygonF poly;
                poly << tri.p0 << tri.p1 << tri.p2;
                painter.setBrush(tri.color);
                painter.drawPolygon(poly);
            }
            painter.restore();
        }
    }

    /* Overlay status badge + drag instructions */
    const bool baked = (panel->scene3d.renderState == PanelRenderState::Baked);
    const QString badge = baked
        ? QStringLiteral("FROZEN RASTER | %1 ms").arg(m_lastRenderMs)
        : QStringLiteral("LIVE D3D11 %1 | %2 ms")
              .arg(m_panel3DManager->isSoftwareWarp() ? QStringLiteral("WARP") : QStringLiteral("GPU"))
              .arg(m_lastRenderMs);

    const QRect badgeRect(8, 8, std::min(width() - 16, 210), 20);
    painter.fillRect(badgeRect, baked ? QColor(180, 90, 20, 215) : QColor(20, 24, 32, 200));
    painter.setPen(Qt::white);
    QFont f = painter.font();
    f.setPointSize(8);
    f.setBold(true);
    painter.setFont(f);
    painter.drawText(badgeRect.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, badge);

    const QRect hintRect(8, height() - 22, width() - 16, 18);
    painter.setPen(QColor(90, 88, 84));
    f.setBold(false);
    painter.setFont(f);
    const QString hintText = (m_activeGizmoBone == QLatin1String("Off"))
        ? QStringLiteral("Drag: Orbit | Shift/Right-Drag: Pan | Wheel: Zoom")
        : QStringLiteral("Gizmo [%1]: Drag Ring to Pose Bone | Drag Outside: Orbit").arg(m_activeGizmoBone);
    painter.drawText(hintRect, Qt::AlignCenter, hintText);
}

void Stage3DPreviewWidget::mousePressEvent(QMouseEvent *event)
{
    if (!m_session) {
        return;
    }
    const PanelNode *panel = m_session->activePanel();
    if (!panel || !panel->scene3d.enabled) {
        return;
    }
    m_lastHoverPos = event->position();

    if (event->button() == Qt::LeftButton && m_gizmo && m_panel3DManager && m_activeGizmoBone != QLatin1String("Off")) {
        /* Wave 17: Live 2-Bone IK Drag Mode when bone starts with "IK: " */
        if (m_activeGizmoBone.startsWith(QLatin1String("IK: "))) {
            m_gizmoDragging = true;
            m_lastPos = event->pos();
            setCursor(Qt::SizeAllCursor);
            m_session->captureUndoPoint(QStringLiteral("Drag 2-Bone IK Target"));
            update();
            return;
        }
        Render3D::CameraMatrices cam;
        float fovDeg = 35.0f;
        QVector3D bonePos;
        QQuaternion boneRot, parentRot;
        const float aspect = static_cast<float>(std::max(1, width())) / static_cast<float>(std::max(1, height()));
        if (queryBoneGizmoState(panel->scene3d, *m_panel3DManager, m_activeGizmoBone, m_targetCharIndex, aspect, cam, fovDeg, bonePos, boneRot, parentRot)) {
            m_gizmo->setViewportSize(std::max(1, width()), std::max(1, height()));
            m_gizmo->setCamera(cam, fovDeg);
            m_gizmo->setTargetTransform(bonePos, boneRot);
            QQuaternion newRot;
            m_gizmo->updatePointer(event->position(), false);
            m_gizmo->updatePointer(event->position(), true, &newRot, nullptr);
            if (m_gizmo->isActive() || newRot != boneRot) {
                m_gizmoDragging = true;
                m_lastGizmoWorldRot = boneRot;
                setCursor(Qt::SizeAllCursor);
                m_session->captureUndoPoint(QStringLiteral("Pose 3D Bone Gizmo"));
                update();
                return;
            }
        }
    }

    if (event->button() == Qt::LeftButton || event->button() == Qt::RightButton || event->button() == Qt::MiddleButton) {
        m_dragging = true;
        m_panning = (event->button() == Qt::RightButton || event->button() == Qt::MiddleButton
                     || (event->modifiers() & Qt::ShiftModifier));
        m_lastPos = event->pos();
        setCursor(Qt::ClosedHandCursor);
        m_session->captureUndoPoint(m_panning ? QStringLiteral("Pan 3D Camera") : QStringLiteral("Orbit 3D Camera"));
    }
}

void Stage3DPreviewWidget::mouseMoveEvent(QMouseEvent *event)
{
    m_lastHoverPos = event->position();

    if (m_gizmoDragging && m_session && m_panel3DManager && m_gizmo && m_activeGizmoBone != QLatin1String("Off")) {
        PanelScene3D scene = m_session->activePanel3DScene();
        if (scene.enabled && m_activeGizmoBone.startsWith(QLatin1String("IK: "))) {
            const QPoint dPx = event->pos() - m_lastPos;
            m_lastPos = event->pos();
            const QString ikBone = m_activeGizmoBone.mid(4).trimmed();
            const float sens = 0.0045f * static_cast<float>(std::max(0.5, scene.camera.distance));
            const float yawRad = qDegreesToRadians(static_cast<float>(scene.camera.yawDeg));
            const QVector3D camRight(std::cos(yawRad), 0.0f, -std::sin(yawRad));
            const QVector3D deltaWorld = camRight * (static_cast<float>(dPx.x()) * sens)
                + QVector3D(0.0f, -static_cast<float>(dPx.y()) * sens, 0.0f);
            if (applyIkTargetDelta(scene, m_targetCharIndex, ikBone, deltaWorld, m_panel3DManager)) {
                m_session->updateActivePanel3DScene(scene, false);
                update();
                Q_EMIT sceneInteracted();
            }
            return;
        }
        if (scene.enabled) {
            Render3D::CameraMatrices cam;
            float fovDeg = 35.0f;
            QVector3D bonePos;
            QQuaternion boneRot, parentRot;
            const float aspect = static_cast<float>(std::max(1, width())) / static_cast<float>(std::max(1, height()));
            if (queryBoneGizmoState(scene, *m_panel3DManager, m_activeGizmoBone, m_targetCharIndex, aspect, cam, fovDeg, bonePos, boneRot, parentRot)) {
                m_gizmo->setViewportSize(std::max(1, width()), std::max(1, height()));
                m_gizmo->setCamera(cam, fovDeg);
                QQuaternion newWorldRot;
                if (m_gizmo->updatePointer(event->position(), true, &newWorldRot, nullptr)) {
                    const QQuaternion deltaWorld = (newWorldRot * m_lastGizmoWorldRot.conjugated()).normalized();
                    const QQuaternion deltaLocal = (parentRot.conjugated() * deltaWorld * parentRot).normalized();
                    m_lastGizmoWorldRot = newWorldRot;

                    if (scene.characters.isEmpty()) {
                        scene.characters.append(Panel3DCharacter());
                    }
                    applyBoneQuaternionDelta(scene, m_targetCharIndex, m_activeGizmoBone, deltaLocal);
                    m_session->updateActivePanel3DScene(scene, false);
                    update();
                    Q_EMIT sceneInteracted();
                    return;
                }
            }
        }
        update();
        return;
    }

    if (!m_dragging || !m_session) {
        if (m_activeGizmoBone != QLatin1String("Off")) {
            update();
        }
        return;
    }
    PanelScene3D scene = m_session->activePanel3DScene();
    if (!scene.enabled) {
        return;
    }

    const QPoint delta = event->pos() - m_lastPos;
    m_lastPos = event->pos();

    if (m_panning) {
        const double sens = 0.003 * std::max(0.5, scene.camera.distance);
        scene.camera.targetOffsetX = std::clamp(scene.camera.targetOffsetX - delta.x() * sens, -1.5, 1.5);
        scene.camera.targetOffsetY = std::clamp(scene.camera.targetOffsetY + delta.y() * sens, -1.5, 1.5);
    } else {
        scene.camera.yawDeg = std::fmod(scene.camera.yawDeg + delta.x() * 0.65 + 540.0, 360.0) - 180.0;
        scene.camera.pitchDeg = std::clamp(scene.camera.pitchDeg + delta.y() * 0.55, -72.0, 72.0);
    }

    /* Undo coalescing: pushUndo=false throughout mouse drag! */
    m_session->updateActivePanel3DScene(scene, false);
    update();
    Q_EMIT sceneInteracted();
}

void Stage3DPreviewWidget::mouseReleaseEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    if (m_gizmoDragging && m_gizmo) {
        m_gizmo->updatePointer(m_lastHoverPos, false);
        m_gizmoDragging = false;
        setCursor(Qt::OpenHandCursor);
        update();
    }
    if (m_dragging) {
        m_dragging = false;
        m_panning = false;
        setCursor(Qt::OpenHandCursor);
    }
}

void Stage3DPreviewWidget::wheelEvent(QWheelEvent *event)
{
    if (!m_session) {
        return;
    }
    PanelScene3D scene = m_session->activePanel3DScene();
    if (!scene.enabled) {
        return;
    }
    const qreal steps = event->angleDelta().y() / 120.0;
    if (std::abs(steps) < 0.01) {
        return;
    }
    m_session->captureUndoPoint(QStringLiteral("Zoom 3D Camera"));
    scene.camera.distance = std::clamp(scene.camera.distance * std::pow(0.90, steps), 0.40, 8.0);
    m_session->updateActivePanel3DScene(scene, false);
    refreshPreview();
    Q_EMIT sceneInteracted();
    event->accept();
}

Stage3DDock::Stage3DDock(QWidget *parent)
    : QDockWidget(QStringLiteral("3D Stage"), parent)
{
    setObjectName(QStringLiteral("stage3DDock"));
    buildUi();
}

void Stage3DDock::setContext(StudioSession *session, Panel3DManager *manager)
{
    m_session = session;
    m_panel3DManager = manager;
    if (m_preview) {
        m_preview->setContext(session, manager);
    }
    syncFromSession();
}

void Stage3DDock::buildUi()
{
    auto *outer = new QWidget(this);
    auto *outerLay = new QVBoxLayout(outer);
    outerLay->setContentsMargins(8, 8, 8, 8);
    outerLay->setSpacing(6);

    /* Pinned Live D3D11 / QRhi 3D Viewport + Compact Status Pill */
    m_preview = new Stage3DPreviewWidget(outer);
    connect(m_preview, &Stage3DPreviewWidget::sceneInteracted, this, [this]() {
        if (m_statusLabel && m_session) {
            const PanelScene3D s = m_session->activePanel3DScene();
            m_statusLabel->setText(QStringLiteral("Cam Yaw %1 deg | Pitch %2 deg | Dist %3m")
                                       .arg(s.camera.yawDeg, 0, 'f', 0)
                                       .arg(s.camera.pitchDeg, 0, 'f', 0)
                                       .arg(s.camera.distance, 0, 'f', 2));
        }
    });
    outerLay->addWidget(m_preview);

    m_statusLabel = new QLabel(QStringLiteral("No active 3D panel"), outer);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setStyleSheet(QStringLiteral("QLabel { background: #12151c; border: 1px solid #282f3e; border-radius: 4px; padding: 4px 8px; color: #eef1f6; font-weight: 600; font-size: 8.5pt; }"));
    m_modelLabel = new QLabel(QStringLiteral("Model: builtin://mannequin"), outer);
    m_modelLabel->setWordWrap(true);
    m_modelLabel->setStyleSheet(QStringLiteral("QLabel { color: #9ca6b8; font-size: 8pt; padding: 0 2px; }"));
    outerLay->addWidget(m_statusLabel);
    outerLay->addWidget(m_modelLabel);

    auto *tabs = new QTabWidget(outer);
    outerLay->addWidget(tabs, 1);

    auto makeScrollTab = [&](const QString &title, QWidget **outBody, QVBoxLayout **outLay) {
        auto *scroll = new QScrollArea(tabs);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto *body = new QWidget(scroll);
        auto *lay = new QVBoxLayout(body);
        lay->setContentsMargins(6, 6, 6, 6);
        lay->setSpacing(8);
        scroll->setWidget(body);
        tabs->addTab(scroll, title);
        *outBody = body;
        *outLay = lay;
    };

    auto bindCoalescedSlider = [this](QSlider *sl, void (Stage3DDock::*slot)()) {
        connect(sl, &QSlider::sliderPressed, this, [this]() {
            if (m_session) {
                m_session->captureUndoPoint();
            }
        });
        connect(sl, &QSlider::valueChanged, this, slot);
    };

    /* ================= TAB 1: STAGE & PROPS ================= */
    QWidget *stageBody = nullptr;
    QVBoxLayout *stageLay = nullptr;
    makeScrollTab(QStringLiteral("Stage"), &stageBody, &stageLay);

    auto *sceneRow1 = new QHBoxLayout();
    m_enableBtn = new QPushButton(QStringLiteral("Enable 3D Stage"), stageBody);
    m_enableBtn->setProperty("accent", true);
    m_loadVrmBtn = new QPushButton(QStringLiteral("Load .vrm / .glb..."), stageBody);
    sceneRow1->addWidget(m_enableBtn);
    sceneRow1->addWidget(m_loadVrmBtn);
    stageLay->addLayout(sceneRow1);

    auto *sceneRow2a = new QHBoxLayout();
    m_animeBuilderBtn = new QPushButton(QStringLiteral("Character Forge..."), stageBody);
    m_animeBuilderBtn->setObjectName(QStringLiteral("stage3dAnimeBuilderBtn"));
    m_twoCharBtn = new QPushButton(QStringLiteral("2-Char Scene"), stageBody);
    sceneRow2a->addWidget(m_animeBuilderBtn);
    sceneRow2a->addWidget(m_twoCharBtn);
    stageLay->addLayout(sceneRow2a);

    auto *sceneRow2b = new QHBoxLayout();
    m_mannequinBtn = new QPushButton(QStringLiteral("Mannequin"), stageBody);
    m_reverseShotBtn = new QPushButton(QStringLiteral("Shot-Rev-Shot"), stageBody);
    sceneRow2b->addWidget(m_mannequinBtn);
    sceneRow2b->addWidget(m_reverseShotBtn);
    stageLay->addLayout(sceneRow2b);

    auto *propGroup = new QGroupBox(QStringLiteral("3D Props (Built-In && Custom .glb)"), stageBody);
    auto *propGroupLay = new QVBoxLayout(propGroup);
    m_propCombo = new QComboBox(propGroup);
    m_propCombo->setObjectName(QStringLiteral("stage3dPropCombo"));
    m_propCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_propCombo->setMinimumContentsLength(10);
    for (const QString &key : Render3D::StagePropFactory::availablePropKeys()) {
        m_propCombo->addItem(Render3D::StagePropFactory::displayNameForKey(key), key);
    }
    propGroupLay->addWidget(m_propCombo);

    auto *propActionRow = new QHBoxLayout();
    m_stagePropBtn = new QPushButton(QStringLiteral("Stage Built-In"), propGroup);
    m_stagePropBtn->setObjectName(QStringLiteral("stage3dStagePropBtn"));
    m_importGlbPropBtn = new QPushButton(QStringLiteral("Import .glb..."), propGroup);
    m_importGlbPropBtn->setObjectName(QStringLiteral("stage3dImportGlbPropBtn"));
    propActionRow->addWidget(m_stagePropBtn, 1);
    propActionRow->addWidget(m_importGlbPropBtn, 1);
    propGroupLay->addLayout(propActionRow);

    auto *stagedRow = new QHBoxLayout();
    m_stagedPropsCombo = new QComboBox(propGroup);
    m_stagedPropsCombo->setObjectName(QStringLiteral("stage3dStagedPropsCombo"));
    m_stagedPropsCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_stagedPropsCombo->setMinimumContentsLength(8);
    m_stagedPropsCombo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_removePropBtn = new QPushButton(QStringLiteral("Remove"), propGroup);
    m_removePropBtn->setObjectName(QStringLiteral("stage3dRemovePropBtn"));
    m_removePropBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    stagedRow->addWidget(m_stagedPropsCombo, 1);
    stagedRow->addWidget(m_removePropBtn);
    propGroupLay->addLayout(stagedRow);

    auto *propXformForm = new QFormLayout();
    auto *sockScaleRow = new QHBoxLayout();
    m_propSocketCombo = new QComboBox(propGroup);
    m_propSocketCombo->setObjectName(QStringLiteral("stage3dPropSocketCombo"));
    m_propSocketCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_propSocketCombo->setMinimumContentsLength(6);
    m_propSocketCombo->addItems({
        QStringLiteral("floor"),
        QStringLiteral("rightHand"),
        QStringLiteral("leftHand"),
        QStringLiteral("head"),
        QStringLiteral("back")
    });
    m_propScaleSpin = new QDoubleSpinBox(propGroup);
    m_propScaleSpin->setObjectName(QStringLiteral("stage3dPropScaleSpin"));
    m_propScaleSpin->setRange(0.05, 10.0);
    m_propScaleSpin->setSingleStep(0.05);
    m_propScaleSpin->setValue(1.0);
    m_propScaleSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_propScaleSpin->setMinimumWidth(42);
    m_propScaleSpin->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    sockScaleRow->addWidget(m_propSocketCombo, 1);
    sockScaleRow->addWidget(new QLabel(QStringLiteral("Scale"), propGroup));
    sockScaleRow->addWidget(m_propScaleSpin, 1);
    propXformForm->addRow(QStringLiteral("Socket"), sockScaleRow);

    auto *xyzRow = new QHBoxLayout();
    m_propPosXSpin = new QDoubleSpinBox(propGroup);
    m_propPosXSpin->setObjectName(QStringLiteral("stage3dPropPosXSpin"));
    m_propPosYSpin = new QDoubleSpinBox(propGroup);
    m_propPosYSpin->setObjectName(QStringLiteral("stage3dPropPosYSpin"));
    m_propPosZSpin = new QDoubleSpinBox(propGroup);
    m_propPosZSpin->setObjectName(QStringLiteral("stage3dPropPosZSpin"));
    for (QDoubleSpinBox *sp : {m_propPosXSpin, m_propPosYSpin, m_propPosZSpin}) {
        sp->setRange(-10.0, 10.0);
        sp->setSingleStep(0.05);
        sp->setDecimals(2);
        sp->setButtonSymbols(QAbstractSpinBox::NoButtons);
        sp->setMinimumWidth(42);
        sp->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        xyzRow->addWidget(sp, 1);
    }
    propXformForm->addRow(QStringLiteral("Pos X/Y/Z"), xyzRow);

    m_propYawSpin = new QDoubleSpinBox(propGroup);
    m_propYawSpin->setObjectName(QStringLiteral("stage3dPropYawSpin"));
    m_propYawSpin->setRange(-180.0, 180.0);
    m_propYawSpin->setSingleStep(5.0);
    m_propYawSpin->setSuffix(QStringLiteral("°"));
    propXformForm->addRow(QStringLiteral("Prop Yaw"), m_propYawSpin);
    propGroupLay->addLayout(propXformForm);
    stageLay->addWidget(propGroup);

    auto *setGroup = new QGroupBox(QStringLiteral("3D Manga Stage Sets (Architecture)"), stageBody);
    auto *setRow = new QHBoxLayout(setGroup);
    m_stageSetCombo = new QComboBox(setGroup);
    m_stageSetCombo->setObjectName(QStringLiteral("stage3dStageSetCombo"));
    for (const QString &key : Render3D::StagePropFactory::availableStageSetKeys()) {
        m_stageSetCombo->addItem(Render3D::StagePropFactory::displayNameForSetKey(key), key);
    }
    m_loadStageSetBtn = new QPushButton(QStringLiteral("Load 3D Set"), setGroup);
    m_loadStageSetBtn->setObjectName(QStringLiteral("stage3dLoadSetBtn"));
    setRow->addWidget(m_stageSetCombo, 1);
    setRow->addWidget(m_loadStageSetBtn);
    stageLay->addWidget(setGroup);

    auto *camGroup = new QGroupBox(QStringLiteral("Camera / Bone Gizmo"), stageBody);
    auto *camForm = new QFormLayout(camGroup);
    m_cameraCombo = new QComboBox(camGroup);
    m_cameraCombo->addItems(Render3D::PoseEngine::availableCameraPresets());
    m_charYawSlider = new QSlider(Qt::Horizontal, camGroup);
    m_charYawSlider->setRange(-180, 180);
    m_gizmoBoneCombo = new QComboBox(camGroup);
    m_gizmoBoneCombo->addItems({
        QStringLiteral("Off"),
        QStringLiteral("head"),
        QStringLiteral("neck"),
        QStringLiteral("chest"),
        QStringLiteral("spine"),
        QStringLiteral("leftUpperArm"),
        QStringLiteral("leftLowerArm"),
        QStringLiteral("rightUpperArm"),
        QStringLiteral("rightLowerArm"),
        QStringLiteral("leftUpperLeg"),
        QStringLiteral("rightUpperLeg"),
        QStringLiteral("leftHand"),
        QStringLiteral("rightHand"),
        QStringLiteral("IK: rightHand"),
        QStringLiteral("IK: leftHand"),
        QStringLiteral("IK: rightFoot"),
        QStringLiteral("IK: leftFoot")
    });
    m_targetCharCombo = new QComboBox(camGroup);
    m_targetCharCombo->setObjectName(QStringLiteral("stage3dTargetCharacterCombo"));
    m_cameraRollSpin = new QDoubleSpinBox(camGroup);
    m_cameraRollSpin->setObjectName(QStringLiteral("stage3dCameraRollSpin"));
    m_cameraRollSpin->setRange(-45.0, 45.0);
    m_cameraRollSpin->setSingleStep(1.0);
    m_cameraRollSpin->setSuffix(QStringLiteral("°"));
    camForm->addRow(QStringLiteral("Target Character"), m_targetCharCombo);
    camForm->addRow(QStringLiteral("Camera Framing"), m_cameraCombo);
    camForm->addRow(QStringLiteral("Dutch Roll"), m_cameraRollSpin);
    camForm->addRow(QStringLiteral("Character Yaw"), m_charYawSlider);
    camForm->addRow(QStringLiteral("Bone Gizmo"), m_gizmoBoneCombo);
    m_syncRulerBtn = new QPushButton(QStringLiteral("Sync 2D Perspective Ruler to 3D Camera"), camGroup);
    m_syncRulerBtn->setObjectName(QStringLiteral("stage3dSyncRulerBtn"));
    camForm->addRow(m_syncRulerBtn);
    stageLay->addWidget(camGroup);

    m_zeroCopyCheck = new QCheckBox(QStringLiteral("Zero-Copy QRhiViewport (D3D11)"), stageBody);
    m_zeroCopyCheck->setChecked(true);
    if (m_preview) {
        m_preview->setZeroCopyEnabled(true);
    }
    stageLay->addWidget(m_zeroCopyCheck);
    stageLay->addStretch(1);

    /* ================= TAB 2: POSE & VRMA ================= */
    QWidget *poseBody = nullptr;
    QVBoxLayout *poseLay = nullptr;
    makeScrollTab(QStringLiteral("Pose"), &poseBody, &poseLay);

    auto *poseGroup = new QGroupBox(QStringLiteral("Pose / Expression"), poseBody);
    auto *poseForm = new QFormLayout(poseGroup);
    m_poseCombo = new QComboBox(poseGroup);
    m_poseCombo->addItems(Render3D::PoseEngine::availablePosePresets());
    m_leftHandPoseCombo = new QComboBox(poseGroup);
    m_leftHandPoseCombo->addItems(Render3D::PoseEngine::availableHandPosePresets());
    m_rightHandPoseCombo = new QComboBox(poseGroup);
    m_rightHandPoseCombo->addItems(Render3D::PoseEngine::availableHandPosePresets());
    m_exprCombo = new QComboBox(poseGroup);
    m_exprCombo->addItems(Render3D::PoseEngine::availableExpressionPresets());
    m_exprWeightSlider = new QSlider(Qt::Horizontal, poseGroup);
    m_exprWeightSlider->setRange(0, 100);
    poseForm->addRow(QStringLiteral("Pose Preset"), m_poseCombo);
    poseForm->addRow(QStringLiteral("Left Hand"), m_leftHandPoseCombo);
    poseForm->addRow(QStringLiteral("Right Hand"), m_rightHandPoseCombo);
    poseForm->addRow(QStringLiteral("Expression"), m_exprCombo);
    poseForm->addRow(QStringLiteral("Expr Strength"), m_exprWeightSlider);
    m_pinFeetCheck = new QCheckBox(QStringLiteral("Pin Feet to Floor (2-Bone IK)"), poseGroup);
    m_pinFeetCheck->setObjectName(QStringLiteral("stage3dPinFeetCheck"));
    poseForm->addRow(m_pinFeetCheck);
    m_ozzLookAtCheck = new QCheckBox(QStringLiteral("Head Look-At Target (ozz IK)"), poseGroup);
    m_ozzLookAtCheck->setObjectName(QStringLiteral("stage3dOzzLookAtCheck"));
    poseForm->addRow(m_ozzLookAtCheck);
    poseLay->addWidget(poseGroup);

    auto *windGroup = new QGroupBox(QStringLiteral("Hair && Cloth Wind Physics (SpringBone)"), poseBody);
    auto *windForm = new QFormLayout(windGroup);
    m_windEnableCheck = new QCheckBox(QStringLiteral("Enable Verlet Wind Simulation"), windGroup);
    m_windStrengthSlider = new QSlider(Qt::Horizontal, windGroup);
    m_windStrengthSlider->setRange(0, 100);
    m_windStrengthSlider->setValue(45);
    m_windAzimuthSlider = new QSlider(Qt::Horizontal, windGroup);
    m_windAzimuthSlider->setRange(-180, 180);
    m_windAzimuthSlider->setValue(45);
    windForm->addRow(m_windEnableCheck);
    windForm->addRow(QStringLiteral("Wind Strength"), m_windStrengthSlider);
    windForm->addRow(QStringLiteral("Wind Direction"), m_windAzimuthSlider);
    poseLay->addWidget(windGroup);

    auto *vrmaGroup = new QGroupBox(QStringLiteral("Motion Animation (.vrma)"), poseBody);
    auto *vrmaLayout = new QFormLayout(vrmaGroup);
    auto *vrmaBtnRow = new QHBoxLayout();
    m_loadVrmaBtn = new QPushButton(QStringLiteral("Load .vrma..."), vrmaGroup);
    m_demoVrmaBtn = new QPushButton(QStringLiteral("Demo Slash"), vrmaGroup);
    vrmaBtnRow->addWidget(m_loadVrmaBtn);
    vrmaBtnRow->addWidget(m_demoVrmaBtn);
    m_vrmaScrubSlider = new QSlider(Qt::Horizontal, vrmaGroup);
    m_vrmaScrubSlider->setRange(0, 1000);
    m_vrmaTimeLabel = new QLabel(QStringLiteral("0.00s / 0.00s"), vrmaGroup);
    vrmaLayout->addRow(vrmaBtnRow);
    vrmaLayout->addRow(QStringLiteral("Timeline Scrub"), m_vrmaScrubSlider);
    vrmaLayout->addRow(QStringLiteral("Clip Time"), m_vrmaTimeLabel);
    poseLay->addWidget(vrmaGroup);
    poseLay->addStretch(1);

    /* ================= TAB 3: LOOK (.CROWCHAR) ================= */
    QWidget *lookBody = nullptr;
    QVBoxLayout *lookLay = nullptr;
    makeScrollTab(QStringLiteral("Look"), &lookBody, &lookLay);

    auto *lookGroup = new QGroupBox(QStringLiteral("Non-Destructive Material Overrides"), lookBody);
    auto *lookLayout = new QFormLayout(lookGroup);
    m_hairTintBtn = new QPushButton(QStringLiteral("Pick Hair Tint..."), lookGroup);
    m_hairTintStrengthSpin = new QDoubleSpinBox(lookGroup);
    m_hairTintStrengthSpin->setRange(0.0, 1.0);
    m_hairTintStrengthSpin->setSingleStep(0.05);
    m_clothTintBtn = new QPushButton(QStringLiteral("Pick Cloth Tint..."), lookGroup);
    m_clothTintStrengthSpin = new QDoubleSpinBox(lookGroup);
    m_clothTintStrengthSpin->setRange(0.0, 1.0);
    m_clothTintStrengthSpin->setSingleStep(0.05);
    m_outlineScaleSpin = new QDoubleSpinBox(lookGroup);
    m_outlineScaleSpin->setRange(0.4, 2.5);
    m_outlineScaleSpin->setSingleStep(0.05);
    m_outlineScaleSpin->setValue(1.0);

    auto *charBtnRow = new QHBoxLayout();
    m_saveCrowCharBtn = new QPushButton(QStringLiteral("Save .crowchar..."), lookGroup);
    m_loadCrowCharBtn = new QPushButton(QStringLiteral("Load .crowchar..."), lookGroup);
    charBtnRow->addWidget(m_saveCrowCharBtn);
    charBtnRow->addWidget(m_loadCrowCharBtn);
    m_updateLookBtn = new QPushButton(QStringLiteral("Migrate to Latest Look"), lookGroup);
    m_updateLookBtn->setObjectName(QStringLiteral("stage3dMigrateLookBtn"));
    m_updateLookBtn->setEnabled(false);
    lookLayout->addRow(QStringLiteral("Look Version"), m_updateLookBtn);

    lookLayout->addRow(QStringLiteral("Hair Dye Color"), m_hairTintBtn);
    lookLayout->addRow(QStringLiteral("Hair Dye Strength"), m_hairTintStrengthSpin);
    lookLayout->addRow(QStringLiteral("Cloth Dye Color"), m_clothTintBtn);
    lookLayout->addRow(QStringLiteral("Cloth Dye Strength"), m_clothTintStrengthSpin);
    lookLayout->addRow(QStringLiteral("Outline Scale"), m_outlineScaleSpin);
    lookLayout->addRow(charBtnRow);
    lookLay->addWidget(lookGroup);
    lookLay->addStretch(1);

    /* ================= TAB 4: LT INK & FX ================= */
    QWidget *ltBody = nullptr;
    QVBoxLayout *ltLay = nullptr;
    makeScrollTab(QStringLiteral("LT Ink"), &ltBody, &ltLay);

    auto *ltGroup = new QGroupBox(QStringLiteral("Manga LT Extraction"), ltBody);
    auto *ltForm = new QFormLayout(ltGroup);

    m_ltStyleCombo = new QComboBox(ltGroup);
    m_ltStyleCombo->addItems({
        QStringLiteral("B&W Screentone (45 deg)"),
        QStringLiteral("Greyscale Manga Wash"),
        QStringLiteral("Webtoon Full Color")
    });

    m_lightYawSlider = new QSlider(Qt::Horizontal, ltGroup);
    m_lightYawSlider->setRange(-180, 180);
    m_lightPitchSlider = new QSlider(Qt::Horizontal, ltGroup);
    m_lightPitchSlider->setRange(5, 80);

    m_lineThicknessSpin = new QDoubleSpinBox(ltGroup);
    m_lineThicknessSpin->setRange(0.4, 3.0);
    m_lineThicknessSpin->setSingleStep(0.1);
    m_toneBandsSpin = new QSpinBox(ltGroup);
    m_toneBandsSpin->setRange(2, 6);
    m_densitySpin = new QDoubleSpinBox(ltGroup);
    m_densitySpin->setRange(0.15, 1.35);
    m_densitySpin->setSingleStep(0.05);
    m_pitchPxSpin = new QDoubleSpinBox(ltGroup);
    m_pitchPxSpin->setRange(3.0, 12.0);
    m_pitchPxSpin->setSingleStep(0.5);
    m_depthFogSpin = new QDoubleSpinBox(ltGroup);
    m_depthFogSpin->setRange(0.0, 1.0);
    m_depthFogSpin->setSingleStep(0.05);
    m_crosshatchSpin = new QDoubleSpinBox(ltGroup);
    m_crosshatchSpin->setRange(0.0, 1.0);
    m_crosshatchSpin->setSingleStep(0.05);

    m_hullCheck = new QCheckBox(QStringLiteral("Inverted-Hull Silhouette"), ltGroup);
    m_rimKnockoutCheck = new QCheckBox(QStringLiteral("Rim White Knockout"), ltGroup);
    m_shadowsCheck = new QCheckBox(QStringLiteral("Directional Self-Shadows"), ltGroup);
    m_bluePencilCheck = new QCheckBox(QStringLiteral("Blue Pencil Draft Mode (Hidden on Export)"), ltGroup);

    m_foreshortenSpin = new QDoubleSpinBox(ltGroup);
    m_foreshortenSpin->setRange(0.0, 1.0);
    m_foreshortenSpin->setSingleStep(0.05);
    m_speedlinesCombo = new QComboBox(ltGroup);
    m_speedlinesCombo->addItems({
        QStringLiteral("Off"),
        QStringLiteral("Radial Focus (Shuchu-sen)"),
        QStringLiteral("Horizontal Streak"),
        QStringLiteral("Vertical Gloom")
    });
    m_speedlinesStrengthSpin = new QDoubleSpinBox(ltGroup);
    m_speedlinesStrengthSpin->setRange(0.0, 1.0);
    m_speedlinesStrengthSpin->setSingleStep(0.05);
    m_backdropCombo = new QComboBox(ltGroup);
    m_backdropCombo->setObjectName(QStringLiteral("stage3DBackdropCombo"));
    m_backdropCombo->addItems({
        QStringLiteral("Paper White"),
        QStringLiteral("Manga Sky / Sunset"),
        QStringLiteral("Shojo Sakura Bloom"),
        QStringLiteral("Noir Vignette"),
        QStringLiteral("Cyber Horizon")
    });
    m_lightingMoodCombo = new QComboBox(ltGroup);
    m_lightingMoodCombo->setObjectName(QStringLiteral("stage3dLightingMoodCombo"));
    m_lightingMoodCombo->addItem(QStringLiteral("Custom Lighting"));
    m_lightingMoodCombo->addItems(Render3D::PoseEngine::availableLightingMoods());
    m_ssaa2xCheck = new QCheckBox(QStringLiteral("2x Supersampled Ink (SSAA)"), ltGroup);
    m_ssaa2xCheck->setObjectName(QStringLiteral("stage3dSsaa2xCheck"));
    m_studioAoCheck = new QCheckBox(QStringLiteral("Studio GTAO && Variable G-Pen Ink"), ltGroup);
    m_studioAoCheck->setObjectName(QStringLiteral("stage3dStudioAoCheck"));
    m_joltPhysicsCheck = new QCheckBox(QStringLiteral("Jolt Physics Hair/Cloth"), ltGroup);
    m_joltPhysicsCheck->setObjectName(QStringLiteral("stage3dJoltPhysicsCheck"));
    m_animeNprV5Check = new QCheckBox(QStringLiteral("Anime NPR v5.0 (Hair Shadow && Depth Rim)"), ltGroup);
    m_animeNprV5Check->setObjectName(QStringLiteral("stage3dAnimeNprV5Check"));
    m_dqsCheck = new QCheckBox(QStringLiteral("Dual-Quaternion Skinning (Zero Joint Collapse)"), ltGroup);
    m_dqsCheck->setObjectName(QStringLiteral("stage3dDqsCheck"));
    m_extractVectorInkBtn = new QPushButton(QStringLiteral("Extract 3D -> Vector Ink"), ltGroup);
    m_extractVectorInkBtn->setObjectName(QStringLiteral("stage3dExtractVectorInkBtn"));
    m_betaNuriSpin = new QDoubleSpinBox(ltGroup);
    m_betaNuriSpin->setObjectName(QStringLiteral("stage3dBetaNuriSpin"));
    m_betaNuriSpin->setRange(0.0, 0.45);
    m_betaNuriSpin->setSingleStep(0.02);
    m_betaNuriSpin->setValue(0.14);
    m_weatherCombo = new QComboBox(ltGroup);
    m_weatherCombo->setObjectName(QStringLiteral("stage3dWeatherCombo"));
    m_weatherCombo->addItems({
        QStringLiteral("Off"),
        QStringLiteral("Manga Rain"),
        QStringLiteral("Sakura Petals"),
        QStringLiteral("Embers / Sparks"),
        QStringLiteral("Noir Venetian Blinds")
    });
    m_faceSdfCheck = new QCheckBox(QStringLiteral("Anime Face SDF Shading"), ltGroup);
    m_angelRingCheck = new QCheckBox(QStringLiteral("Hair Angel-Ring Specular"), ltGroup);

    ltForm->addRow(QStringLiteral("Style"), m_ltStyleCombo);
    ltForm->addRow(QStringLiteral("Lighting Mood"), m_lightingMoodCombo);
    ltForm->addRow(QStringLiteral("Light Yaw"), m_lightYawSlider);
    ltForm->addRow(QStringLiteral("Light Pitch"), m_lightPitchSlider);
    ltForm->addRow(QStringLiteral("Line Width"), m_lineThicknessSpin);
    ltForm->addRow(QStringLiteral("Tone Bands"), m_toneBandsSpin);
    ltForm->addRow(QStringLiteral("Tone Density"), m_densitySpin);
    ltForm->addRow(QStringLiteral("Dot Pitch (px)"), m_pitchPxSpin);
    ltForm->addRow(QStringLiteral("Beta-Nuri Cut"), m_betaNuriSpin);
    ltForm->addRow(QStringLiteral("Depth Fog"), m_depthFogSpin);
    ltForm->addRow(QStringLiteral("Crosshatch"), m_crosshatchSpin);
    ltForm->addRow(QStringLiteral("Foreshorten Lie"), m_foreshortenSpin);
    ltForm->addRow(QStringLiteral("3D Speedlines"), m_speedlinesCombo);
    ltForm->addRow(QStringLiteral("Speedline Strength"), m_speedlinesStrengthSpin);
    ltForm->addRow(QStringLiteral("Weather / Atmo FX"), m_weatherCombo);
    ltForm->addRow(QStringLiteral("Backdrop"), m_backdropCombo);
    ltForm->addRow(m_ssaa2xCheck);
    ltForm->addRow(m_studioAoCheck);
    ltForm->addRow(m_joltPhysicsCheck);
    ltForm->addRow(m_animeNprV5Check);
    ltForm->addRow(m_dqsCheck);
    ltForm->addRow(m_extractVectorInkBtn);
    ltForm->addRow(m_hullCheck);
    ltForm->addRow(m_rimKnockoutCheck);
    ltForm->addRow(m_shadowsCheck);
    ltForm->addRow(m_faceSdfCheck);
    ltForm->addRow(m_angelRingCheck);
    ltForm->addRow(m_bluePencilCheck);
    ltLay->addWidget(ltGroup);

    auto *packGroup = new QGroupBox(QStringLiteral("StyleFormPack (Chapter Look Lock)"), ltBody);
    auto *packForm = new QFormLayout(packGroup);
    m_stylePackCombo = new QComboBox(packGroup);
    for (const StyleFormPack &sp : StudioSession::availableStyleFormPacks()) {
        m_stylePackCombo->addItem(sp.name, sp.id);
    }
    m_stylePackLockCheck = new QCheckBox(QStringLiteral("Lock Chapter Style Automatically"), packGroup);
    m_overrideStylePackCheck = new QCheckBox(QStringLiteral("Override Pack on Active Panel"), packGroup);
    m_applyStylePackBtn = new QPushButton(QStringLiteral("Apply Pack to Chapter"), packGroup);
    packForm->addRow(QStringLiteral("Genre Pack"), m_stylePackCombo);
    packForm->addRow(m_stylePackLockCheck);
    packForm->addRow(m_overrideStylePackCheck);
    packForm->addRow(m_applyStylePackBtn);
    ltLay->addWidget(packGroup);

    auto *bakeRow = new QHBoxLayout();
    m_bakeBtn = new QPushButton(QStringLiteral("Freeze to Raster (Bake)"), ltBody);
    m_bakeBtn->setProperty("accent", true);
    m_liveBtn = new QPushButton(QStringLiteral("Return to Live 3D"), ltBody);
    m_diffOverlayBtn = new QPushButton(QStringLiteral("Diff Preview"), ltBody);
    m_diffOverlayBtn->setCheckable(true);
    m_diffOverlayBtn->setToolTip(QStringLiteral("Compare old Baked 3D pixels (Cyan) vs new Live 3D pose/camera (Magenta) before re-baking (§22)."));
    bakeRow->addWidget(m_bakeBtn);
    bakeRow->addWidget(m_liveBtn);
    bakeRow->addWidget(m_diffOverlayBtn);
    connect(m_diffOverlayBtn, &QPushButton::toggled, this, &Stage3DDock::diffOverlayToggled);
    ltLay->addLayout(bakeRow);
    ltLay->addStretch(1);

    /* Signal connections */
    connect(m_enableBtn, &QPushButton::clicked, this, &Stage3DDock::handleToggle3D);
    connect(m_loadVrmBtn, &QPushButton::clicked, this, &Stage3DDock::handleLoadVrm);
    connect(m_animeBuilderBtn, &QPushButton::clicked, this, &Stage3DDock::handleAnimeBuilder);
    connect(m_mannequinBtn, &QPushButton::clicked, this, &Stage3DDock::handleUseMannequin);
    connect(m_twoCharBtn, &QPushButton::clicked, this, &Stage3DDock::handleTwoCharStaging);
    connect(m_reverseShotBtn, &QPushButton::clicked, this, &Stage3DDock::handleShotReverseShot);
    connect(m_syncRulerBtn, &QPushButton::clicked, this, &Stage3DDock::handleSyncPerspectiveRuler);
    connect(m_pinFeetCheck, &QCheckBox::toggled, this, &Stage3DDock::handlePoseOrExprChanged);
    connect(m_ozzLookAtCheck, &QCheckBox::toggled, this, &Stage3DDock::handlePoseOrExprChanged);
    connect(m_stagePropBtn, &QPushButton::clicked, this, &Stage3DDock::handleStageProp);
    connect(m_importGlbPropBtn, &QPushButton::clicked, this, &Stage3DDock::handleImportGlbProp);
    connect(m_removePropBtn, &QPushButton::clicked, this, &Stage3DDock::handleRemoveStagedProp);
    connect(m_stagedPropsCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        syncFromSession();
    });
    connect(m_propSocketCombo, &QComboBox::currentTextChanged, this, &Stage3DDock::handleStagedPropTransformChanged);
    connect(m_propScaleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleStagedPropTransformChanged);
    connect(m_propPosXSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleStagedPropTransformChanged);
    connect(m_propPosYSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleStagedPropTransformChanged);
    connect(m_propPosZSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleStagedPropTransformChanged);
    connect(m_propYawSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleStagedPropTransformChanged);
    connect(m_loadStageSetBtn, &QPushButton::clicked, this, &Stage3DDock::handleLoadStageSet);
    connect(m_gizmoBoneCombo, &QComboBox::currentTextChanged, this, [this](const QString &bone) {
        if (m_preview) {
            m_preview->setActiveGizmoBone(bone);
        }
    });
    connect(m_poseCombo, &QComboBox::currentTextChanged, this, &Stage3DDock::handlePoseOrExprChanged);
    connect(m_leftHandPoseCombo, &QComboBox::currentTextChanged, this, &Stage3DDock::handlePoseOrExprChanged);
    connect(m_rightHandPoseCombo, &QComboBox::currentTextChanged, this, &Stage3DDock::handlePoseOrExprChanged);
    connect(m_exprCombo, &QComboBox::currentTextChanged, this, &Stage3DDock::handlePoseOrExprChanged);
    bindCoalescedSlider(m_exprWeightSlider, &Stage3DDock::handlePoseOrExprChanged);
    bindCoalescedSlider(m_charYawSlider, &Stage3DDock::handlePoseOrExprChanged);
    connect(m_windEnableCheck, &QCheckBox::toggled, this, &Stage3DDock::handleWindChanged);
    bindCoalescedSlider(m_windStrengthSlider, &Stage3DDock::handleWindChanged);
    bindCoalescedSlider(m_windAzimuthSlider, &Stage3DDock::handleWindChanged);
    connect(m_applyStylePackBtn, &QPushButton::clicked, this, &Stage3DDock::handleApplyStyleFormPack);
    connect(m_stylePackLockCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (!m_session) return;
        StyleFormPack sp = m_session->activeStyleFormPack();
        if (sp.locked == checked) return;
        sp.locked = checked;
        m_session->applyStyleFormPack(sp, true);
    });
    connect(m_overrideStylePackCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (!m_session) return;
        PanelScene3D s = m_session->activePanel3DScene();
        if (!s.enabled || s.overrideStylePack == checked) return;
        s.overrideStylePack = checked;
        applySceneUpdate(s, true);
    });
    connect(m_cameraCombo, &QComboBox::currentTextChanged, this, &Stage3DDock::handleCameraPresetChanged);
    connect(m_cameraRollSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleCameraRollChanged);
    connect(m_targetCharCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx < 0) return;
        if (m_preview) m_preview->setTargetCharacterIndex(idx);
        syncFromSession();
    });

    connect(m_ltStyleCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_lightingMoodCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &Stage3DDock::handleLightingMoodChanged);
    connect(m_ssaa2xCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_studioAoCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_joltPhysicsCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_animeNprV5Check, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_dqsCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_extractVectorInkBtn, &QPushButton::clicked, this, &Stage3DDock::handleExtractVectorInk);
    connect(m_betaNuriSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_weatherCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &Stage3DDock::handleLtSettingsChanged);
    bindCoalescedSlider(m_lightYawSlider, &Stage3DDock::handleLtSettingsChanged);
    bindCoalescedSlider(m_lightPitchSlider, &Stage3DDock::handleLtSettingsChanged);
    connect(m_lineThicknessSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_toneBandsSpin, qOverload<int>(&QSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_densitySpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_pitchPxSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_depthFogSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_crosshatchSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_foreshortenSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_speedlinesCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_speedlinesStrengthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_backdropCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_hullCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_rimKnockoutCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_shadowsCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_faceSdfCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_angelRingCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_bluePencilCheck, &QCheckBox::toggled, this, &Stage3DDock::handleLtSettingsChanged);
    connect(m_bakeBtn, &QPushButton::clicked, this, &Stage3DDock::handleFreezeToRaster);
    connect(m_liveBtn, &QPushButton::clicked, this, &Stage3DDock::handleReturnToLive);
    connect(m_loadVrmaBtn, &QPushButton::clicked, this, &Stage3DDock::handleLoadVrma);
    connect(m_demoVrmaBtn, &QPushButton::clicked, this, &Stage3DDock::handleDemoVrma);
    bindCoalescedSlider(m_vrmaScrubSlider, &Stage3DDock::handleVrmaTimeChanged);
    connect(m_hairTintBtn, &QPushButton::clicked, this, &Stage3DDock::handlePickHairTint);
    connect(m_clothTintBtn, &QPushButton::clicked, this, &Stage3DDock::handlePickClothTint);
    connect(m_hairTintStrengthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLookChanged);
    connect(m_clothTintStrengthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLookChanged);
    connect(m_outlineScaleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &Stage3DDock::handleLookChanged);
    connect(m_saveCrowCharBtn, &QPushButton::clicked, this, &Stage3DDock::handleSaveCrowChar);
    connect(m_loadCrowCharBtn, &QPushButton::clicked, this, &Stage3DDock::handleLoadCrowChar);
    if (m_updateLookBtn) {
        connect(m_updateLookBtn, &QPushButton::clicked, this, [this]() {
            if (!m_session) return;
            const PanelScene3D s = m_session->activePanel3DScene();
            if (!s.enabled) return;
            if (m_session->migratePanelCharacterLook(selectedCharacterIndex(s), QString())) {
                syncFromSession();
                if (m_preview) m_preview->refreshPreview();
            }
        });
    }
    connect(m_zeroCopyCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_preview) {
            m_preview->setZeroCopyEnabled(checked);
        }
    });

    setWidget(outer);
}

void Stage3DDock::syncFromSession()
{
    if (!m_session) {
        return;
    }
    const PanelNode *panel = m_session->activePanel();
    const bool hasPanel = (panel != nullptr);
    const bool enabled = hasPanel && panel->scene3d.enabled;

    m_enableBtn->setEnabled(hasPanel);
    m_enableBtn->setText(enabled ? QStringLiteral("Disable 3D") : QStringLiteral("Enable 3D Stage"));
    m_loadVrmBtn->setEnabled(hasPanel);
    if (m_animeBuilderBtn) m_animeBuilderBtn->setEnabled(hasPanel);
    m_mannequinBtn->setEnabled(hasPanel);
    m_twoCharBtn->setEnabled(hasPanel);
    m_reverseShotBtn->setEnabled(enabled);
    if (m_syncRulerBtn) m_syncRulerBtn->setEnabled(enabled);
    if (m_pinFeetCheck) m_pinFeetCheck->setEnabled(enabled);
    if (m_ozzLookAtCheck) m_ozzLookAtCheck->setEnabled(enabled);
    if (m_stagePropBtn) {
        m_stagePropBtn->setEnabled(hasPanel);
    }
    if (m_importGlbPropBtn) {
        m_importGlbPropBtn->setEnabled(hasPanel);
    }
    if (m_loadStageSetBtn) {
        m_loadStageSetBtn->setEnabled(hasPanel);
    }
    if (m_lightingMoodCombo) m_lightingMoodCombo->setEnabled(enabled);
    if (m_ssaa2xCheck) m_ssaa2xCheck->setEnabled(enabled);
    if (m_studioAoCheck) m_studioAoCheck->setEnabled(enabled);
    if (m_joltPhysicsCheck) m_joltPhysicsCheck->setEnabled(enabled);
    if (m_animeNprV5Check) m_animeNprV5Check->setEnabled(enabled);
    if (m_dqsCheck) m_dqsCheck->setEnabled(enabled);
    if (m_extractVectorInkBtn) m_extractVectorInkBtn->setEnabled(enabled);
    if (m_betaNuriSpin) m_betaNuriSpin->setEnabled(enabled);
    if (m_weatherCombo) m_weatherCombo->setEnabled(enabled);
    m_poseCombo->setEnabled(enabled);
    m_leftHandPoseCombo->setEnabled(enabled);
    m_rightHandPoseCombo->setEnabled(enabled);
    m_windEnableCheck->setEnabled(enabled);
    m_windStrengthSlider->setEnabled(enabled);
    m_windAzimuthSlider->setEnabled(enabled);
    m_cameraCombo->setEnabled(enabled);
    if (m_cameraRollSpin) m_cameraRollSpin->setEnabled(enabled);
    if (m_targetCharCombo) m_targetCharCombo->setEnabled(enabled);
    m_exprCombo->setEnabled(enabled);
    m_gizmoBoneCombo->setEnabled(enabled);
    m_exprWeightSlider->setEnabled(enabled);
    m_charYawSlider->setEnabled(enabled);
    m_ltStyleCombo->setEnabled(enabled);
    m_lightYawSlider->setEnabled(enabled);
    m_lightPitchSlider->setEnabled(enabled);
    m_lineThicknessSpin->setEnabled(enabled);
    m_toneBandsSpin->setEnabled(enabled);
    m_densitySpin->setEnabled(enabled);
    m_pitchPxSpin->setEnabled(enabled);
    m_depthFogSpin->setEnabled(enabled);
    m_crosshatchSpin->setEnabled(enabled);
    m_hullCheck->setEnabled(enabled);
    m_rimKnockoutCheck->setEnabled(enabled);
    m_shadowsCheck->setEnabled(enabled);
    m_bluePencilCheck->setEnabled(enabled);
    m_foreshortenSpin->setEnabled(enabled);
    m_speedlinesCombo->setEnabled(enabled);
    m_speedlinesStrengthSpin->setEnabled(enabled);
    m_backdropCombo->setEnabled(enabled);
    m_faceSdfCheck->setEnabled(enabled);
    m_angelRingCheck->setEnabled(enabled);
    m_loadVrmaBtn->setEnabled(enabled);
    m_demoVrmaBtn->setEnabled(enabled);
    m_vrmaScrubSlider->setEnabled(enabled);
    m_hairTintBtn->setEnabled(enabled);
    m_hairTintStrengthSpin->setEnabled(enabled);
    m_clothTintBtn->setEnabled(enabled);
    m_clothTintStrengthSpin->setEnabled(enabled);
    m_outlineScaleSpin->setEnabled(enabled);
    m_saveCrowCharBtn->setEnabled(enabled);
    m_loadCrowCharBtn->setEnabled(enabled);
    if (m_updateLookBtn) m_updateLookBtn->setEnabled(false);
    const bool isBaked = enabled && panel->scene3d.renderState == PanelRenderState::Baked;
    const bool isStale = enabled && Panel3DManager::isBakeStale(panel->scene3d);
    m_bakeBtn->setEnabled(enabled && (!isBaked || isStale));
    m_bakeBtn->setText(isStale ? QStringLiteral("Re-bake (Stale)") : QStringLiteral("Freeze to Raster (Bake)"));
    m_liveBtn->setEnabled(isBaked);
    if (m_diffOverlayBtn) {
        m_diffOverlayBtn->setEnabled(isBaked);
        if (!isBaked && m_diffOverlayBtn->isChecked()) {
            m_diffOverlayBtn->setChecked(false);
        }
    }
    if (m_overrideStylePackCheck) m_overrideStylePackCheck->setEnabled(enabled);

    if (!enabled) {
        m_statusLabel->setText(hasPanel
            ? QStringLiteral("Panel '%1': 2D Vector/Raster Mode").arg(panel->label)
            : QStringLiteral("No panel selected"));
        m_modelLabel->setText(QStringLiteral("Model: (none)"));
        if (m_preview) m_preview->refreshPreview();
        return;
    }

    const PanelScene3D &s = panel->scene3d;
    if (m_targetCharCombo) {
        const int prevTarget = m_preview ? m_preview->targetCharacterIndex() : 0;
        const QSignalBlocker bTc(m_targetCharCombo);
        m_targetCharCombo->clear();
        for (int ci = 0; ci < s.characters.size(); ++ci) {
            const Panel3DCharacter &c = s.characters[ci];
            const QString label = c.displayName.isEmpty()
                ? (c.vrmFilePath.startsWith(QLatin1String("builtin://prop/"))
                    ? QFileInfo(c.vrmFilePath).fileName()
                    : QStringLiteral("Character %1").arg(ci + 1))
                : c.displayName;
            m_targetCharCombo->addItem(QStringLiteral("%1. %2").arg(ci + 1).arg(label), ci);
        }
        const int safeIdx = std::clamp(prevTarget, 0, std::max(0, static_cast<int>(s.characters.size()) - 1));
        m_targetCharCombo->setCurrentIndex(s.characters.isEmpty() ? -1 : safeIdx);
        if (m_preview) m_preview->setTargetCharacterIndex(s.characters.isEmpty() ? 0 : safeIdx);
    }
    if (m_cameraRollSpin) {
        const QSignalBlocker brs(m_cameraRollSpin);
        m_cameraRollSpin->setValue(s.camera.rollDeg);
    }
    const int leadIdx = selectedCharacterIndex(s);
    const Panel3DCharacter lead = s.characters.isEmpty() ? Panel3DCharacter() : s.characters[leadIdx];
    const QString path = lead.vrmFilePath.trimmed().isEmpty() ? QStringLiteral("builtin://mannequin") : lead.vrmFilePath;
    const QString dispModel = (path == QLatin1String("builtin://mannequin")) ? path : QFileInfo(path).fileName();

    QString stateDesc = panelRenderStateName(s.renderState);
    if (isStale) stateDesc += QStringLiteral(" — Stale Bake — Update");
    if (s.overrideStylePack) stateDesc += QStringLiteral(" [Override Pack]");
    m_statusLabel->setText(QStringLiteral("%1 | State: %2 | Chars: %3")
                               .arg(panel->label,
                                    stateDesc,
                                    QString::number(std::max<qsizetype>(1, s.characters.size()))));
    if (m_updateLookBtn && m_session) {
        const bool hasNewer = CrowCharProfile::hasNewerLookVersion(m_session->document(), lead);
        m_updateLookBtn->setEnabled(hasNewer);
        m_updateLookBtn->setText(hasNewer ? QStringLiteral("Update Look Available — Migrate") : QStringLiteral("Look Up to Date"));
    }
    m_modelLabel->setText(QStringLiteral("Model: %1").arg(dispModel));

    const QSignalBlocker b1(m_poseCombo);
    const QSignalBlocker b1lh(m_leftHandPoseCombo);
    const QSignalBlocker b1rh(m_rightHandPoseCombo);
    const QSignalBlocker b1we(m_windEnableCheck);
    const QSignalBlocker b1ws(m_windStrengthSlider);
    const QSignalBlocker b1wa(m_windAzimuthSlider);
    const QSignalBlocker b1sp(m_stylePackCombo);
    const QSignalBlocker b1spl(m_stylePackLockCheck);
    const QSignalBlocker b2(m_cameraCombo);
    const QSignalBlocker b3(m_exprCombo);
    const QSignalBlocker b4(m_exprWeightSlider);
    const QSignalBlocker b5(m_charYawSlider);
    const QSignalBlocker b6(m_ltStyleCombo);
    const QSignalBlocker b7(m_lightYawSlider);
    const QSignalBlocker b8(m_lightPitchSlider);
    const QSignalBlocker b9(m_lineThicknessSpin);
    const QSignalBlocker b10(m_toneBandsSpin);
    const QSignalBlocker b11(m_densitySpin);
    const QSignalBlocker b12(m_pitchPxSpin);
    const QSignalBlocker b13(m_depthFogSpin);
    const QSignalBlocker b14(m_crosshatchSpin);
    const QSignalBlocker b15(m_hullCheck);
    const QSignalBlocker b16(m_rimKnockoutCheck);
    const QSignalBlocker b17(m_shadowsCheck);
    const QSignalBlocker b18(m_bluePencilCheck);
    const QSignalBlocker b19(m_foreshortenSpin);
    const QSignalBlocker b20(m_speedlinesCombo);
    const QSignalBlocker b21(m_speedlinesStrengthSpin);
    const QSignalBlocker b21b(m_backdropCombo);
    const QSignalBlocker b21c(m_ssaa2xCheck);
    const QSignalBlocker b21ao(m_studioAoCheck);
    const QSignalBlocker b21jp(m_joltPhysicsCheck);
    const QSignalBlocker b21npr(m_animeNprV5Check);
    const QSignalBlocker b21dqs(m_dqsCheck);
    const QSignalBlocker b21ozz(m_ozzLookAtCheck);
    const QSignalBlocker b21pf(m_pinFeetCheck);
    const QSignalBlocker b21d(m_betaNuriSpin);
    const QSignalBlocker b21e(m_weatherCombo);
    const QSignalBlocker b21lm(m_lightingMoodCombo);
    const QSignalBlocker b22(m_faceSdfCheck);
    const QSignalBlocker b23(m_angelRingCheck);
    const QSignalBlocker b24(m_vrmaScrubSlider);
    const QSignalBlocker b25(m_hairTintStrengthSpin);
    const QSignalBlocker b26(m_clothTintStrengthSpin);
    const QSignalBlocker b27(m_outlineScaleSpin);

    m_poseCombo->setCurrentText(lead.posePreset);
    m_leftHandPoseCombo->setCurrentText(lead.handPoseLeft.isEmpty() ? QStringLiteral("Relaxed") : lead.handPoseLeft);
    m_rightHandPoseCombo->setCurrentText(lead.handPoseRight.isEmpty() ? QStringLiteral("Relaxed") : lead.handPoseRight);
    m_windEnableCheck->setChecked(s.windEnabled);
    m_windStrengthSlider->setValue(qRound(s.windStrength * 100.0));
    m_windAzimuthSlider->setValue(qRound(s.windAzimuthDeg));
    if (m_session) {
        const StyleFormPack sp = m_session->activeStyleFormPack();
        const int spIdx = m_stylePackCombo->findData(sp.id);
        if (spIdx >= 0) m_stylePackCombo->setCurrentIndex(spIdx);
        m_stylePackLockCheck->setChecked(sp.locked);
    }
    if (m_overrideStylePackCheck) {
        const QSignalBlocker bOv(m_overrideStylePackCheck);
        m_overrideStylePackCheck->setChecked(s.overrideStylePack);
    }
    m_cameraCombo->setCurrentText(s.camera.preset);
    m_exprCombo->setCurrentText(lead.expressionPreset);
    m_exprWeightSlider->setValue(qRound(lead.expressionWeight * 100.0));
    m_charYawSlider->setValue(qRound(lead.yawDeg));
    if (m_lightingMoodCombo) {
        m_lightingMoodCombo->setCurrentIndex(0);
    }
    if (m_pinFeetCheck) m_pinFeetCheck->setChecked(lead.pinFeetToFloor);
    if (m_ozzLookAtCheck) m_ozzLookAtCheck->setChecked(lead.enableHeadLookAt);
    m_ltStyleCombo->setCurrentIndex(std::clamp(s.lt.styleMode, 0, 2));
    m_lightYawSlider->setValue(qRound(s.lt.lightYawDeg));
    m_lightPitchSlider->setValue(qRound(s.lt.lightPitchDeg));
    m_lineThicknessSpin->setValue(s.lt.lineThickness);
    m_toneBandsSpin->setValue(s.lt.toneBands);
    m_densitySpin->setValue(s.lt.screentoneDensity);
    m_pitchPxSpin->setValue(s.lt.screentonePitchPx);
    m_depthFogSpin->setValue(s.lt.depthFogStrength);
    m_crosshatchSpin->setValue(s.lt.crosshatchStrength);
    m_foreshortenSpin->setValue(s.lt.foreshorteningStrength);
    m_speedlinesCombo->setCurrentIndex(std::clamp(s.lt.speedlinesMode, 0, 3));
    m_speedlinesStrengthSpin->setValue(s.lt.speedlinesStrength);
    m_backdropCombo->setCurrentIndex(std::clamp(s.lt.backdropMode, 0, 4));
    m_ssaa2xCheck->setChecked(s.lt.ssaa2x);
    m_studioAoCheck->setChecked(s.lt.enableStudioAo);
    m_joltPhysicsCheck->setChecked(s.lt.enableJoltPhysics);
    m_animeNprV5Check->setChecked(s.lt.enableAnimeNprV5);
    if (m_dqsCheck) m_dqsCheck->setChecked(s.lt.enableDualQuatSkinning);
    m_betaNuriSpin->setValue(s.lt.betaNuriThreshold);
    m_weatherCombo->setCurrentIndex(std::clamp(s.lt.weatherMode, 0, 4));
    m_hullCheck->setChecked(s.lt.invertHullOutline);
    m_rimKnockoutCheck->setChecked(s.lt.rimWhiteKnockout);
    m_shadowsCheck->setChecked(s.lt.shadowsEnabled);
    m_faceSdfCheck->setChecked(s.lt.enableFaceSdf);
    m_angelRingCheck->setChecked(s.lt.enableHairAngelRing);
    m_bluePencilCheck->setChecked(s.bluePencilDraftMode);

    float vrmaDur = 0.0f;
    if (!lead.vrmaFilePath.isEmpty() && m_panel3DManager) {
        if (const auto *clip = m_panel3DManager->loadOrGetVrma(lead.vrmaFilePath); clip && clip->valid) {
            vrmaDur = clip->durationSec;
        }
    }
    const int scrubVal = (vrmaDur > 1e-4f)
        ? std::clamp(qRound((lead.vrmaTimeSec / vrmaDur) * 1000.0), 0, 1000)
        : 0;
    m_vrmaScrubSlider->setValue(scrubVal);
    m_vrmaTimeLabel->setText(QStringLiteral("%1s / %2s")
        .arg(lead.vrmaTimeSec, 0, 'f', 2)
        .arg(static_cast<double>(vrmaDur), 0, 'f', 2));
    m_hairTintStrengthSpin->setValue(lead.hairTintStrength);
    m_clothTintStrengthSpin->setValue(lead.clothTintStrength);
    m_outlineScaleSpin->setValue(lead.outlineWidthScale);

    if (m_preview) {
        m_preview->refreshPreview();
    }

    if (m_stagedPropsCombo) {
        const QSignalBlocker bSp(m_stagedPropsCombo);
        const int prevIdx = m_stagedPropsCombo->currentIndex();
        m_stagedPropsCombo->clear();
        for (int pi = 0; pi < s.props.size(); ++pi) {
            const StagePropItem &pr = s.props[pi];
            const QString rawKey = pr.propKey.trimmed();
            const QString baseName = (rawKey.contains(QLatin1Char('/')) || rawKey.contains(QLatin1Char('\\')))
                ? QFileInfo(rawKey).fileName()
                : rawKey;
            m_stagedPropsCombo->addItem(
                QStringLiteral("%1. %2 [%3]").arg(pi + 1).arg(baseName, pr.socketBone.isEmpty() ? QStringLiteral("floor") : pr.socketBone),
                pi);
        }
        const bool hasProps = !s.props.isEmpty();
        const int safePropIdx = hasProps ? std::clamp(prevIdx, 0, static_cast<int>(s.props.size()) - 1) : -1;
        m_stagedPropsCombo->setCurrentIndex(safePropIdx);
        m_stagedPropsCombo->setEnabled(hasProps);
        if (m_removePropBtn) m_removePropBtn->setEnabled(hasProps);
        if (m_propSocketCombo) m_propSocketCombo->setEnabled(hasProps);
        if (m_propScaleSpin) m_propScaleSpin->setEnabled(hasProps);
        if (m_propPosXSpin) m_propPosXSpin->setEnabled(hasProps);
        if (m_propPosYSpin) m_propPosYSpin->setEnabled(hasProps);
        if (m_propPosZSpin) m_propPosZSpin->setEnabled(hasProps);
        if (m_propYawSpin) m_propYawSpin->setEnabled(hasProps);
        if (hasProps && safePropIdx >= 0) {
            const StagePropItem &pr = s.props[safePropIdx];
            const QSignalBlocker bSk(m_propSocketCombo);
            const QSignalBlocker bSc(m_propScaleSpin);
            const QSignalBlocker bPx(m_propPosXSpin);
            const QSignalBlocker bPy(m_propPosYSpin);
            const QSignalBlocker bPz(m_propPosZSpin);
            const QSignalBlocker bYw(m_propYawSpin);
            const QString sock = pr.socketBone.trimmed().isEmpty() ? QStringLiteral("floor") : pr.socketBone.trimmed();
            const int sockIdx = m_propSocketCombo->findText(sock, Qt::MatchFixedString);
            if (sockIdx >= 0) m_propSocketCombo->setCurrentIndex(sockIdx);
            m_propScaleSpin->setValue(std::clamp(pr.scale, 0.05, 10.0));
            m_propPosXSpin->setValue(pr.worldPos.x());
            m_propPosYSpin->setValue(pr.worldPos.y());
            m_propPosZSpin->setValue(pr.worldPos.z());
            m_propYawSpin->setValue(pr.yawDeg);
        }
    }
}

int Stage3DDock::selectedCharacterIndex(const PanelScene3D &s) const
{
    if (s.characters.isEmpty()) return 0;
    const int idx = m_targetCharCombo && m_targetCharCombo->currentIndex() >= 0
        ? m_targetCharCombo->currentIndex()
        : (m_preview ? m_preview->targetCharacterIndex() : 0);
    return std::clamp(idx, 0, static_cast<int>(s.characters.size()) - 1);
}

void Stage3DDock::applySceneUpdate(const PanelScene3D &scene, bool pushUndo)
{
    if (!m_session) {
        return;
    }
    m_session->updateActivePanel3DScene(scene, pushUndo);
    if (m_preview) {
        m_preview->refreshPreview();
    }
}

void Stage3DDock::handleToggle3D()
{
    if (!m_session) return;
    const PanelNode *panel = m_session->activePanel();
    if (!panel) return;
    if (panel->scene3d.enabled) {
        m_session->clearActivePanel3D();
    } else {
        m_session->enable3DOnActivePanel(QStringLiteral("builtin://mannequin"));
    }
}

void Stage3DDock::handleLoadVrm()
{
    if (!m_session) return;
    const QString file = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Load 3D Character (.vrm / .glb)"),
        QString(),
        QStringLiteral("3D Character Models (*.vrm *.glb);;All Files (*.*)"));
    if (file.isEmpty()) {
        return;
    }
    if (m_panel3DManager) {
        m_panel3DManager->invalidateModel(file);
    }
    m_session->enable3DOnActivePanel(file);
}

void Stage3DDock::handleUseMannequin()
{
    if (!m_session) return;
    m_session->enable3DOnActivePanel(QStringLiteral("builtin://mannequin"));
}

void Stage3DDock::handleSyncPerspectiveRuler()
{
    if (!m_session || !m_panel3DManager) return;
    m_session->syncPerspectiveRulerTo3DCamera(m_panel3DManager);
}

void Stage3DDock::handleAnimeBuilder()
{
    if (!m_session) return;
    PanelScene3D curScene = m_session->activePanel3DScene();
    const int ci = selectedCharacterIndex(curScene);
    const QString existingUri = (!curScene.characters.isEmpty() && ci < curScene.characters.size())
        ? curScene.characters[ci].vrmFilePath : QString();
    Render3D::AnimeParametricParams params = Render3D::AnimeCharacterBuilder::isAnimeBuiltinUri(existingUri)
        ? Render3D::AnimeCharacterBuilder::fromUri(existingUri)
        : Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero"));

    CharacterForgeDialog dlg(m_panel3DManager, params, this);
    if (dlg.exec() != QDialog::Accepted) return;

    const Render3D::AnimeParametricParams forged = dlg.resultParams();
    const QString uri = Render3D::AnimeCharacterBuilder::toUri(forged);
    if (!curScene.enabled || curScene.characters.isEmpty()) {
        m_session->enable3DOnActivePanel(uri);
    } else {
        curScene.characters[ci].vrmFilePath = uri;
        curScene.characters[ci].displayName = QStringLiteral("Anime (%1)").arg(forged.presetName);
        applySceneUpdate(curScene, true);
    }
}

void Stage3DDock::handleTwoCharStaging()
{
    if (!m_session) return;
    const PanelScene3D existing = m_session->activePanel3DScene();
    const QString leadPath = existing.characters.isEmpty()
        ? QStringLiteral("builtin://mannequin")
        : existing.characters[0].vrmFilePath;
    m_session->applyTwoCharStagingToActivePanel(leadPath, leadPath);
}

void Stage3DDock::handleShotReverseShot()
{
    if (!m_session) return;
    m_session->flipActivePanelShotReverseShot();
}

void Stage3DDock::handleStageProp()
{
    if (!m_session || !m_propCombo) return;
    const QString propKey = m_propCombo->currentData().toString();
    if (propKey.isEmpty()) return;

    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) {
        m_session->enable3DOnActivePanel(QStringLiteral("builtin://mannequin"));
        s = m_session->activePanel3DScene();
    }

    StagePropItem p;
    p.id = QStringLiteral("prop-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    p.propKey = propKey;
    if (propKey == QLatin1String("katana")) {
        p.socketBone = QStringLiteral("rightHand");
        p.characterId = s.characters.isEmpty() ? QString() : s.characters[selectedCharacterIndex(s)].id;
        p.gripOffset = QVector3D(0.0f, 0.02f, 0.0f);
    } else {
        p.socketBone = QStringLiteral("floor");
        p.floorSnap = true;
        const int n = s.props.size();
        if (propKey == QLatin1String("rooftop_fence") || propKey == QLatin1String("torii_gate") || propKey == QLatin1String("city_blocks") || propKey == QLatin1String("cyber_arch")) {
            p.worldPos = QVector3D(0.0f, 0.0f, static_cast<float>(-0.85 - 0.35 * n));
        } else {
            p.worldPos = QVector3D(static_cast<float>(-0.6 + 0.55 * (n % 4)), 0.0f, static_cast<float>(0.25 + 0.12 * n));
        }
    }
    s.props.append(p);
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleImportGlbProp()
{
    if (!m_session) return;
    const QString file = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Import External 3D Prop (.glb / .gltf)"),
        QString(),
        QStringLiteral("3D Prop Models (*.glb *.gltf);;All Files (*.*)"));
    if (file.isEmpty()) return;

    const Render3D::VrmModel propModel = Render3D::GlbVrmLoader::loadFromFile(file);
    if (!propModel.valid) {
        QMessageBox::warning(this, QStringLiteral("Import .glb Prop"),
            propModel.errorMessage.isEmpty() ? QStringLiteral("Failed to load .glb prop model.") : propModel.errorMessage);
        return;
    }

    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) {
        m_session->enable3DOnActivePanel(QStringLiteral("builtin://mannequin"));
        s = m_session->activePanel3DScene();
    }
    if (m_panel3DManager) {
        m_panel3DManager->invalidateModel(file);
    }

    const QFileInfo fi(file);
    QString propKey = fi.absoluteFilePath();
    const bool isSelfContainedGlb = (fi.suffix().compare(QLatin1String("glb"), Qt::CaseInsensitive) == 0);
    if (isSelfContainedGlb && m_panel3DManager && !m_panel3DManager->projectBlobsRoot().isEmpty()) {
        const QString blobsRoot = m_panel3DManager->projectBlobsRoot();
        QFile inF(file);
        if (inF.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = inF.readAll();
            inF.close();
            if (!bytes.isEmpty()) {
                const QString sha = QString::fromLatin1(
                    QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(16));
                QDir().mkpath(blobsRoot);
                const QString destName = QStringLiteral("ext_prop_%1.glb").arg(sha);
                const QString destPath = QDir(blobsRoot).filePath(destName);
                if (!QFileInfo::exists(destPath)) {
                    QSaveFile outF(destPath);
                    if (outF.open(QIODevice::WriteOnly)) {
                        if (outF.write(bytes) == bytes.size()) {
                            outF.commit();
                        } else {
                            outF.cancelWriting();
                        }
                    }
                }
                if (QFileInfo::exists(destPath)) {
                    propKey = QStringLiteral("blobs/") + destName;
                }
            }
        }
    }

    StagePropItem p;
    p.id = QStringLiteral("prop-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    p.propKey = propKey;
    p.socketBone = QStringLiteral("floor");
    p.floorSnap = true;
    p.scale = Panel3DManager::recommendedPropScaleForModel(propModel, 0.65);
    const int n = static_cast<int>(s.props.size());
    p.worldPos = QVector3D(static_cast<float>(-0.4 + 0.45 * (n % 4)), 0.0f, static_cast<float>(0.2 + 0.12 * n));
    s.props.append(p);
    applySceneUpdate(s, true);
    syncFromSession();
    if (m_stagedPropsCombo) {
        m_stagedPropsCombo->setCurrentIndex(static_cast<int>(s.props.size()) - 1);
    }
}

void Stage3DDock::handleRemoveStagedProp()
{
    if (!m_session || !m_stagedPropsCombo) return;
    PanelScene3D s = m_session->activePanel3DScene();
    const int idx = m_stagedPropsCombo->currentIndex();
    if (!s.enabled || idx < 0 || idx >= s.props.size()) return;
    s.props.removeAt(idx);
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleStagedPropTransformChanged()
{
    if (!m_session || !m_stagedPropsCombo) return;
    PanelScene3D s = m_session->activePanel3DScene();
    const int idx = m_stagedPropsCombo->currentIndex();
    if (!s.enabled || idx < 0 || idx >= s.props.size()) return;
    StagePropItem &p = s.props[idx];
    const QString sock = m_propSocketCombo ? m_propSocketCombo->currentText().trimmed() : QStringLiteral("floor");
    p.socketBone = sock.isEmpty() ? QStringLiteral("floor") : sock;
    p.floorSnap = (p.socketBone.compare(QLatin1String("floor"), Qt::CaseInsensitive) == 0);
    if (!p.floorSnap && p.characterId.isEmpty() && !s.characters.isEmpty()) {
        p.characterId = s.characters[selectedCharacterIndex(s)].id;
    }
    if (m_propScaleSpin) p.scale = std::clamp(m_propScaleSpin->value(), 0.05, 10.0);
    if (m_propPosXSpin && m_propPosYSpin && m_propPosZSpin) {
        p.worldPos = QVector3D(
            static_cast<float>(m_propPosXSpin->value()),
            static_cast<float>(m_propPosYSpin->value()),
            static_cast<float>(m_propPosZSpin->value()));
    }
    if (m_propYawSpin) p.yawDeg = m_propYawSpin->value();
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleLoadStageSet()
{
    if (!m_session || !m_stageSetCombo) return;
    const QString setKey = m_stageSetCombo->currentData().toString();
    if (setKey.isEmpty()) return;

    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) {
        m_session->enable3DOnActivePanel(Render3D::AnimeCharacterBuilder::toUri(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero"))));
        s = m_session->activePanel3DScene();
    }

    /* Replace any previously staged full architectural set so sets don't overlap. */
    for (int i = s.props.size() - 1; i >= 0; --i) {
        if (s.props[i].propKey.startsWith(QLatin1String("set/"))) {
            s.props.removeAt(i);
        }
    }

    StagePropItem setProp;
    setProp.id = QStringLiteral("set-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    setProp.propKey = QStringLiteral("set/") + setKey;
    setProp.socketBone = QStringLiteral("floor");
    setProp.floorSnap = false;
    setProp.worldPos = QVector3D(0.0f, 0.0f, 0.0f);
    s.props.append(setProp);
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleLightingMoodChanged()
{
    if (!m_session || !m_lightingMoodCombo) return;
    const int idx = m_lightingMoodCombo->currentIndex();
    if (idx <= 0) return; // Index 0 = "Custom Lighting"
    const QString mood = m_lightingMoodCombo->currentText();
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;

    float yaw = static_cast<float>(s.lt.lightYawDeg);
    float pitch = static_cast<float>(s.lt.lightPitchDeg);
    float beta = static_cast<float>(s.lt.betaNuriThreshold);
    float hatch = static_cast<float>(s.lt.crosshatchStrength);
    int backdrop = s.lt.backdropMode;
    int weather = s.lt.weatherMode;
    bool rim = s.lt.rimWhiteKnockout;
    if (!Render3D::PoseEngine::applyLightingMood(mood, yaw, pitch, beta, hatch, backdrop, weather, rim)) {
        return;
    }
    s.lt.lightYawDeg = yaw;
    s.lt.lightPitchDeg = pitch;
    s.lt.betaNuriThreshold = beta;
    s.lt.crosshatchStrength = hatch;
    s.lt.backdropMode = backdrop;
    s.lt.weatherMode = weather;
    s.lt.rimWhiteKnockout = rim;
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleWindChanged()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    s.windEnabled = m_windEnableCheck && m_windEnableCheck->isChecked();
    s.windStrength = m_windStrengthSlider ? (m_windStrengthSlider->value() / 100.0) : 0.45;
    s.windAzimuthDeg = m_windAzimuthSlider ? static_cast<qreal>(m_windAzimuthSlider->value()) : 45.0;
    const bool pushUndo = (qobject_cast<QSlider *>(sender()) == nullptr);
    applySceneUpdate(s, pushUndo);
}

void Stage3DDock::handleApplyStyleFormPack()
{
    if (!m_session || !m_stylePackCombo) return;
    const QString targetId = m_stylePackCombo->currentData().toString();
    StyleFormPack chosen;
    for (const StyleFormPack &sp : StudioSession::availableStyleFormPacks()) {
        if (sp.id == targetId) {
            chosen = sp;
            break;
        }
    }
    chosen.locked = m_stylePackLockCheck && m_stylePackLockCheck->isChecked();
    m_session->applyStyleFormPack(chosen, true);
    syncFromSession();
}

void Stage3DDock::handlePoseOrExprChanged()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    if (s.characters.isEmpty()) {
        s.characters.append(Panel3DCharacter());
    }
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    const int ciPose = selectedCharacterIndex(s);
    s.characters[ciPose].posePreset = m_poseCombo->currentText();
    if (m_leftHandPoseCombo) s.characters[ciPose].handPoseLeft = m_leftHandPoseCombo->currentText();
    if (m_rightHandPoseCombo) s.characters[ciPose].handPoseRight = m_rightHandPoseCombo->currentText();
    s.characters[ciPose].expressionPreset = m_exprCombo->currentText();
    s.characters[ciPose].expressionWeight = m_exprWeightSlider->value() / 100.0;
    s.characters[ciPose].yawDeg = m_charYawSlider->value();
    if (m_pinFeetCheck) s.characters[ciPose].pinFeetToFloor = m_pinFeetCheck->isChecked();
    if (m_ozzLookAtCheck) s.characters[ciPose].enableHeadLookAt = m_ozzLookAtCheck->isChecked();
    const bool pushUndo = (qobject_cast<QSlider *>(sender()) == nullptr);
    applySceneUpdate(s, pushUndo);
}

void Stage3DDock::handleCameraPresetChanged()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    const Render3D::Camera3DParams defCam = Render3D::PoseEngine::presetCameraDefaults(m_cameraCombo->currentText());
    s.camera.preset = defCam.preset;
    s.camera.yawDeg = defCam.yawDeg;
    s.camera.pitchDeg = defCam.pitchDeg;
    s.camera.distance = defCam.distance;
    s.camera.fovDeg = defCam.fovDeg;
    s.camera.targetOffsetX = 0.0;
    s.camera.targetOffsetY = 0.0;
    s.camera.targetOffsetZ = 0.0;
    s.camera.rollDeg = defCam.rollDeg;
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleCameraRollChanged()
{
    if (!m_session || !m_cameraRollSpin) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled || qAbs(s.camera.rollDeg - m_cameraRollSpin->value()) < 1e-6) return;
    s.camera.rollDeg = m_cameraRollSpin->value();
    applySceneUpdate(s, true);
}

void Stage3DDock::handleLtSettingsChanged()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    s.lt.styleMode = m_ltStyleCombo->currentIndex();
    s.lt.lightYawDeg = m_lightYawSlider->value();
    s.lt.lightPitchDeg = m_lightPitchSlider->value();
    s.lt.lineThickness = m_lineThicknessSpin->value();
    s.lt.toneBands = m_toneBandsSpin->value();
    s.lt.screentoneDensity = m_densitySpin->value();
    s.lt.screentonePitchPx = m_pitchPxSpin->value();
    s.lt.depthFogStrength = m_depthFogSpin->value();
    s.lt.crosshatchStrength = m_crosshatchSpin->value();
    s.lt.foreshorteningStrength = m_foreshortenSpin->value();
    s.lt.speedlinesMode = m_speedlinesCombo->currentIndex();
    s.lt.speedlinesStrength = m_speedlinesStrengthSpin->value();
    s.lt.backdropMode = std::clamp(m_backdropCombo->currentIndex(), 0, 4);
    s.lt.ssaa2x = m_ssaa2xCheck && m_ssaa2xCheck->isChecked();
    s.lt.enableStudioAo = m_studioAoCheck && m_studioAoCheck->isChecked();
    s.lt.inkWeightModulation = s.lt.enableStudioAo ? 0.75 : 0.0;
    s.lt.enableJoltPhysics = m_joltPhysicsCheck && m_joltPhysicsCheck->isChecked();
    s.lt.enableAnimeNprV5 = m_animeNprV5Check && m_animeNprV5Check->isChecked();
    s.lt.enableDualQuatSkinning = m_dqsCheck && m_dqsCheck->isChecked();
    s.lt.betaNuriThreshold = m_betaNuriSpin ? m_betaNuriSpin->value() : 0.14;
    s.lt.weatherMode = m_weatherCombo ? std::clamp(m_weatherCombo->currentIndex(), 0, 4) : 0;
    s.lt.invertHullOutline = m_hullCheck->isChecked();
    s.lt.rimWhiteKnockout = m_rimKnockoutCheck->isChecked();
    s.lt.shadowsEnabled = m_shadowsCheck->isChecked();
    s.lt.enableFaceSdf = m_faceSdfCheck->isChecked();
    s.lt.enableHairAngelRing = m_angelRingCheck->isChecked();
    s.bluePencilDraftMode = m_bluePencilCheck->isChecked();
    const bool pushUndo = (qobject_cast<QSlider *>(sender()) == nullptr);
    applySceneUpdate(s, pushUndo);
}

void Stage3DDock::handleFreezeToRaster()
{
    if (!m_session || !m_panel3DManager) return;
    QString err;
    if (!m_session->bakeActivePanel3D(m_panel3DManager, &err)) {
        QMessageBox::warning(this, QStringLiteral("Freeze to Raster"), err);
    }
}

void Stage3DDock::handleReturnToLive()
{
    if (!m_session) return;
    const PanelNode *panel = m_session->activePanel();
    if (panel && !panel->strokes.isEmpty()) {
        const auto reply = QMessageBox::question(
            this,
            QStringLiteral("Return Panel to Live 3D"),
            QStringLiteral("This panel has %1 manual ink stroke(s).\nReturning to Live 3D will update the 3D render underneath while preserving your strokes on top.\n\nProceed?")
                .arg(panel->strokes.size()),
            QMessageBox::Yes | QMessageBox::No);
        if (reply != QMessageBox::Yes) {
            return;
        }
    }
    m_session->returnActivePanel3DToLive(m_panel3DManager);
}

void Stage3DDock::handleExtractVectorInk()
{
    if (!m_session || !m_panel3DManager) return;
    QString summary;
    const int added = m_session->extractActivePanel3DToVectorInk(m_panel3DManager, &summary);
    if (m_statusLabel && !summary.isEmpty()) {
        m_statusLabel->setText(summary);
    }
    (void)added;
}

void Stage3DDock::handleLoadVrma()
{
    if (!m_session || !m_panel3DManager) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    const QString file = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Load VRM Animation (.vrma / .glb)"),
        QString(),
        QStringLiteral("VRM Animation (*.vrma *.glb);;All Files (*.*)"));
    if (file.isEmpty()) return;
    const auto *clip = m_panel3DManager->loadOrGetVrma(file);
    if (!clip || !clip->valid) {
        QMessageBox::warning(this, QStringLiteral("Load .vrma"), QStringLiteral("Failed to load VRMA clip."));
        return;
    }
    if (s.characters.isEmpty()) s.characters.append(Panel3DCharacter());
    const int ci = selectedCharacterIndex(s);
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    s.characters[ci].vrmaFilePath = file;
    s.characters[ci].vrmaTimeSec = 0.0;
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleDemoVrma()
{
    if (!m_session || !m_panel3DManager) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    if (s.characters.isEmpty()) s.characters.append(Panel3DCharacter());
    const int ci = selectedCharacterIndex(s);
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    s.characters[ci].vrmaFilePath = QStringLiteral("builtin://vrma/hero_slash");
    s.characters[ci].vrmaTimeSec = 0.75;
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleVrmaTimeChanged()
{
    if (!m_session || !m_panel3DManager) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled || s.characters.isEmpty()) return;
    const int ci = selectedCharacterIndex(s);
    if (s.characters[ci].vrmaFilePath.isEmpty()) return;
    const auto *clip = m_panel3DManager->loadOrGetVrma(s.characters[ci].vrmaFilePath);
    if (!clip || !clip->valid) return;
    const double t = (m_vrmaScrubSlider->value() / 1000.0) * static_cast<double>(clip->durationSec);
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    s.characters[ci].vrmaTimeSec = t;
    m_vrmaTimeLabel->setText(QStringLiteral("%1s / %2s")
        .arg(t, 0, 'f', 2)
        .arg(static_cast<double>(clip->durationSec), 0, 'f', 2));
    const bool pushUndo = (qobject_cast<QSlider *>(sender()) == nullptr);
    applySceneUpdate(s, pushUndo);
}

void Stage3DDock::handlePickHairTint()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    if (s.characters.isEmpty()) s.characters.append(Panel3DCharacter());
    const int ci = selectedCharacterIndex(s);
    const QColor init(s.characters[ci].hairTintHex.isEmpty() ? QStringLiteral("#4f86ff") : s.characters[ci].hairTintHex);
    const QColor picked = QColorDialog::getColor(init, this, QStringLiteral("Pick Hair Dye Tint"));
    if (!picked.isValid()) return;
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    s.characters[ci].hairTintHex = picked.name();
    if (s.characters[ci].hairTintStrength < 0.05) {
        s.characters[ci].hairTintStrength = 0.65;
    }
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handlePickClothTint()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    if (s.characters.isEmpty()) s.characters.append(Panel3DCharacter());
    const int ci = selectedCharacterIndex(s);
    const QColor init(s.characters[ci].clothTintHex.isEmpty() ? QStringLiteral("#c93d5a") : s.characters[ci].clothTintHex);
    const QColor picked = QColorDialog::getColor(init, this, QStringLiteral("Pick Cloth Dye Tint"));
    if (!picked.isValid()) return;
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    s.characters[ci].clothTintHex = picked.name();
    if (s.characters[ci].clothTintStrength < 0.05) {
        s.characters[ci].clothTintStrength = 0.65;
    }
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleLookChanged()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    if (s.characters.isEmpty()) s.characters.append(Panel3DCharacter());
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    const int ci = selectedCharacterIndex(s);
    s.characters[ci].hairTintStrength = m_hairTintStrengthSpin->value();
    s.characters[ci].clothTintStrength = m_clothTintStrengthSpin->value();
    s.characters[ci].outlineWidthScale = m_outlineScaleSpin->value();
    applySceneUpdate(s, true);
}

void Stage3DDock::handleSaveCrowChar()
{
    if (!m_session) return;
    const PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled || s.characters.isEmpty()) return;
    const QString out = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Save Look Profile (.crowchar)"),
        QStringLiteral("character.crowchar"),
        QStringLiteral("Crow Character Profile (*.crowchar);;All Files (*.*)"));
    if (out.isEmpty()) return;
    QString err;
    if (!CrowCharProfile::saveProfile(out, s.characters[selectedCharacterIndex(s)], &err)) {
        QMessageBox::warning(this, QStringLiteral("Save .crowchar"), err);
    }
}

void Stage3DDock::handleLoadCrowChar()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    const QString file = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Load Look Profile (.crowchar)"),
        QString(),
        QStringLiteral("Crow Character Profile (*.crowchar);;All Files (*.*)"));
    if (file.isEmpty()) return;
    if (s.characters.isEmpty()) s.characters.append(Panel3DCharacter());
    QString err;
    if (!CrowCharProfile::loadProfile(file, &s.characters[selectedCharacterIndex(s)], &err)) {
        QMessageBox::warning(this, QStringLiteral("Load .crowchar"), err);
        return;
    }
    /* Preserve PanelRenderState::Baked across edits so stale-bake badge alerts artist instead of silent unbake. */
    applySceneUpdate(s, true);
    syncFromSession();
}
