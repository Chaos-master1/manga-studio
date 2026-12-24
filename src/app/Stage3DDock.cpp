#include "Stage3DDock.h"
#include "CrowCharProfile.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "../render3d/GizmoController.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/Stage3DRhiViewport.h"
#include "../render3d/StagePropFactory.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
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
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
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
    if (instances.empty() || !instances[0].model || !instances[0].model->valid) {
        return false;
    }
    const Render3D::Camera3DParams camParams = Panel3DManager::toRenderCamera(scene.camera);
    outFovDeg = camParams.fovDeg;
    outCam = Render3D::PoseEngine::computeCameraMatrices(instances, camParams, aspect);

    const Render3D::EvaluatedCharacter eval = Render3D::PoseEngine::evaluateCharacter(instances[0]);
    const auto &map = instances[0].model->humanoid.boneNameToNodeIndex;
    const int nodeIdx = map.value(boneName, -1);
    if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= eval.nodeWorldMatrices.size()) {
        return false;
    }
    const QMatrix4x4 &bm = eval.nodeWorldMatrices[static_cast<size_t>(nodeIdx)];
    outPos = bm.column(3).toVector3D();
    outWorldRot = rotationFromMatrixCol3(bm);

    const int parentIdx = instances[0].model->nodes[static_cast<size_t>(nodeIdx)].parentIndex;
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
    const int w = std::max(128, width());
    const int h = std::max(128, height());
    const Render3D::LtRenderOutput out = m_panel3DManager->renderPanelScene(panel->scene3d, w, h, false);
    m_lastRenderMs = timer.elapsed();

    if (out.success && !out.compositePreview.isNull()) {
        const QImage &img = out.compositePreview;
        const QSize fitted = img.size().scaled(size(), Qt::KeepAspectRatio);
        const QRect targetRect(
            (width() - fitted.width()) / 2,
            (height() - fitted.height()) / 2,
            fitted.width(),
            fitted.height());
        painter.drawImage(targetRect, img);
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
        if (queryBoneGizmoState(panel->scene3d, *m_panel3DManager, m_activeGizmoBone, aspect, cam, fovDeg, bonePos, boneRot, parentRot)) {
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
        Render3D::CameraMatrices cam;
        float fovDeg = 35.0f;
        QVector3D bonePos;
        QQuaternion boneRot, parentRot;
        const float aspect = static_cast<float>(std::max(1, width())) / static_cast<float>(std::max(1, height()));
        if (queryBoneGizmoState(panel->scene3d, *m_panel3DManager, m_activeGizmoBone, aspect, cam, fovDeg, bonePos, boneRot, parentRot)) {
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
        if (scene.enabled) {
            Render3D::CameraMatrices cam;
            float fovDeg = 35.0f;
            QVector3D bonePos;
            QQuaternion boneRot, parentRot;
            const float aspect = static_cast<float>(std::max(1, width())) / static_cast<float>(std::max(1, height()));
            if (queryBoneGizmoState(scene, *m_panel3DManager, m_activeGizmoBone, aspect, cam, fovDeg, bonePos, boneRot, parentRot)) {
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
                    if (scene.renderState == PanelRenderState::Baked) {
                        scene.renderState = PanelRenderState::Live;
                    }
                    auto &rots = scene.characters[0].boneRotations;
                    int foundIdx = -1;
                    for (int i = 0; i < rots.size(); ++i) {
                        if (rots[i].boneName == m_activeGizmoBone) {
                            foundIdx = i;
                            break;
                        }
                    }
                    if (foundIdx < 0) {
                        Panel3DBoneRotation nb;
                        nb.boneName = m_activeGizmoBone;
                        rots.append(nb);
                        foundIdx = rots.size() - 1;
                    }
                    const QQuaternion curQ = QQuaternion::fromEulerAngles(
                        static_cast<float>(rots[foundIdx].pitchDeg),
                        static_cast<float>(rots[foundIdx].yawDeg),
                        static_cast<float>(rots[foundIdx].rollDeg));
                    const QQuaternion nextQ = (deltaLocal * curQ).normalized();
                    float p = 0.0f, y = 0.0f, r = 0.0f;
                    nextQ.getEulerAngles(&p, &y, &r);
                    rots[foundIdx].pitchDeg = std::clamp(static_cast<double>(p), -160.0, 160.0);
                    rots[foundIdx].yawDeg = std::clamp(static_cast<double>(y), -160.0, 160.0);
                    rots[foundIdx].rollDeg = std::clamp(static_cast<double>(r), -160.0, 160.0);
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
    if (scene.renderState == PanelRenderState::Baked) {
        scene.renderState = PanelRenderState::Live;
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
    if (scene.renderState == PanelRenderState::Baked) {
        scene.renderState = PanelRenderState::Live;
    }
    const qreal steps = event->angleDelta().y() / 120.0;
    if (std::abs(steps) < 0.01) {
        return;
    }
    scene.camera.distance = std::clamp(scene.camera.distance * std::pow(0.90, steps), 0.40, 8.0);
    m_session->updateActivePanel3DScene(scene, false);
    update();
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

    auto *sceneRow2 = new QHBoxLayout();
    m_mannequinBtn = new QPushButton(QStringLiteral("Mannequin"), stageBody);
    m_twoCharBtn = new QPushButton(QStringLiteral("2-Char Scene"), stageBody);
    m_reverseShotBtn = new QPushButton(QStringLiteral("Shot-Rev-Shot"), stageBody);
    sceneRow2->addWidget(m_mannequinBtn);
    sceneRow2->addWidget(m_twoCharBtn);
    sceneRow2->addWidget(m_reverseShotBtn);
    stageLay->addLayout(sceneRow2);

    auto *propGroup = new QGroupBox(QStringLiteral("Built-In 3D Props"), stageBody);
    auto *propRow = new QHBoxLayout(propGroup);
    m_propCombo = new QComboBox(propGroup);
    for (const QString &key : Render3D::StagePropFactory::availablePropKeys()) {
        m_propCombo->addItem(Render3D::StagePropFactory::displayNameForKey(key), key);
    }
    m_stagePropBtn = new QPushButton(QStringLiteral("Stage Prop"), propGroup);
    propRow->addWidget(m_propCombo, 1);
    propRow->addWidget(m_stagePropBtn);
    stageLay->addWidget(propGroup);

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
        QStringLiteral("rightUpperLeg")
    });
    camForm->addRow(QStringLiteral("Camera Framing"), m_cameraCombo);
    camForm->addRow(QStringLiteral("Character Yaw"), m_charYawSlider);
    camForm->addRow(QStringLiteral("Bone Gizmo"), m_gizmoBoneCombo);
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
    poseLay->addWidget(poseGroup);

    auto *windGroup = new QGroupBox(QStringLiteral("Hair & Cloth Wind Physics (SpringBone)"), poseBody);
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
    m_faceSdfCheck = new QCheckBox(QStringLiteral("Anime Face SDF Shading"), ltGroup);
    m_angelRingCheck = new QCheckBox(QStringLiteral("Hair Angel-Ring Specular"), ltGroup);

    ltForm->addRow(QStringLiteral("Style"), m_ltStyleCombo);
    ltForm->addRow(QStringLiteral("Light Yaw"), m_lightYawSlider);
    ltForm->addRow(QStringLiteral("Light Pitch"), m_lightPitchSlider);
    ltForm->addRow(QStringLiteral("Line Width"), m_lineThicknessSpin);
    ltForm->addRow(QStringLiteral("Tone Bands"), m_toneBandsSpin);
    ltForm->addRow(QStringLiteral("Tone Density"), m_densitySpin);
    ltForm->addRow(QStringLiteral("Dot Pitch (px)"), m_pitchPxSpin);
    ltForm->addRow(QStringLiteral("Depth Fog"), m_depthFogSpin);
    ltForm->addRow(QStringLiteral("Crosshatch"), m_crosshatchSpin);
    ltForm->addRow(QStringLiteral("Foreshorten Lie"), m_foreshortenSpin);
    ltForm->addRow(QStringLiteral("3D Speedlines"), m_speedlinesCombo);
    ltForm->addRow(QStringLiteral("Speedline Strength"), m_speedlinesStrengthSpin);
    ltForm->addRow(QStringLiteral("Backdrop"), m_backdropCombo);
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
    m_applyStylePackBtn = new QPushButton(QStringLiteral("Apply Pack to Chapter"), packGroup);
    packForm->addRow(QStringLiteral("Genre Pack"), m_stylePackCombo);
    packForm->addRow(m_stylePackLockCheck);
    packForm->addRow(m_applyStylePackBtn);
    ltLay->addWidget(packGroup);

    auto *bakeRow = new QHBoxLayout();
    m_bakeBtn = new QPushButton(QStringLiteral("Freeze to Raster (Bake)"), ltBody);
    m_bakeBtn->setProperty("accent", true);
    m_liveBtn = new QPushButton(QStringLiteral("Return to Live 3D"), ltBody);
    bakeRow->addWidget(m_bakeBtn);
    bakeRow->addWidget(m_liveBtn);
    ltLay->addLayout(bakeRow);
    ltLay->addStretch(1);

    /* Signal connections */
    connect(m_enableBtn, &QPushButton::clicked, this, &Stage3DDock::handleToggle3D);
    connect(m_loadVrmBtn, &QPushButton::clicked, this, &Stage3DDock::handleLoadVrm);
    connect(m_mannequinBtn, &QPushButton::clicked, this, &Stage3DDock::handleUseMannequin);
    connect(m_twoCharBtn, &QPushButton::clicked, this, &Stage3DDock::handleTwoCharStaging);
    connect(m_reverseShotBtn, &QPushButton::clicked, this, &Stage3DDock::handleShotReverseShot);
    connect(m_stagePropBtn, &QPushButton::clicked, this, &Stage3DDock::handleStageProp);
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
    connect(m_cameraCombo, &QComboBox::currentTextChanged, this, &Stage3DDock::handleCameraPresetChanged);

    connect(m_ltStyleCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &Stage3DDock::handleLtSettingsChanged);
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
    m_mannequinBtn->setEnabled(hasPanel);
    m_twoCharBtn->setEnabled(hasPanel);
    m_reverseShotBtn->setEnabled(enabled);
    if (m_stagePropBtn) {
        m_stagePropBtn->setEnabled(hasPanel);
    }
    m_poseCombo->setEnabled(enabled);
    m_leftHandPoseCombo->setEnabled(enabled);
    m_rightHandPoseCombo->setEnabled(enabled);
    m_windEnableCheck->setEnabled(enabled);
    m_windStrengthSlider->setEnabled(enabled);
    m_windAzimuthSlider->setEnabled(enabled);
    m_cameraCombo->setEnabled(enabled);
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
    m_bakeBtn->setEnabled(enabled && panel->scene3d.renderState != PanelRenderState::Baked);
    m_liveBtn->setEnabled(enabled && panel->scene3d.renderState == PanelRenderState::Baked);

    if (!enabled) {
        m_statusLabel->setText(hasPanel
            ? QStringLiteral("Panel '%1': 2D Vector/Raster Mode").arg(panel->label)
            : QStringLiteral("No panel selected"));
        m_modelLabel->setText(QStringLiteral("Model: (none)"));
        if (m_preview) m_preview->refreshPreview();
        return;
    }

    const PanelScene3D &s = panel->scene3d;
    const Panel3DCharacter lead = s.characters.isEmpty() ? Panel3DCharacter() : s.characters[0];
    const QString path = lead.vrmFilePath.trimmed().isEmpty() ? QStringLiteral("builtin://mannequin") : lead.vrmFilePath;
    const QString dispModel = (path == QLatin1String("builtin://mannequin")) ? path : QFileInfo(path).fileName();

    m_statusLabel->setText(QStringLiteral("%1 | State: %2 | Chars: %3")
                               .arg(panel->label,
                                    panelRenderStateName(s.renderState),
                                    QString::number(std::max<qsizetype>(1, s.characters.size()))));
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
    m_cameraCombo->setCurrentText(s.camera.preset);
    m_exprCombo->setCurrentText(lead.expressionPreset);
    m_exprWeightSlider->setValue(qRound(lead.expressionWeight * 100.0));
    m_charYawSlider->setValue(qRound(lead.yawDeg));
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
    const QString propPath = QStringLiteral("builtin://prop/") + propKey;

    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled || s.characters.isEmpty()) {
        m_session->enable3DOnActivePanel(propPath);
        syncFromSession();
        return;
    }

    Panel3DCharacter propChar;
    propChar.id = QStringLiteral("prop-%1").arg(propKey);
    propChar.displayName = Render3D::StagePropFactory::displayNameForKey(propKey);
    propChar.vrmFilePath = propPath;
    if (propKey == QLatin1String("katana")) {
        propChar.posX = 0.24;
        propChar.posY = 0.86;
        propChar.posZ = 0.36;
        propChar.yawDeg = -32.0;
    } else if (propKey == QLatin1String("rooftop_fence") || propKey == QLatin1String("torii_gate") || propKey == QLatin1String("city_blocks")) {
        propChar.posZ = -0.65;
    } else {
        propChar.posX = 0.48;
        propChar.posZ = 0.10;
    }

    int existingPropIdx = -1;
    for (int i = 0; i < s.characters.size(); ++i) {
        if (s.characters[i].vrmFilePath.startsWith(QLatin1String("builtin://prop/"))) {
            existingPropIdx = i;
            break;
        }
    }
    if (existingPropIdx >= 0) {
        s.characters[existingPropIdx] = propChar;
    } else {
        s.characters.append(propChar);
    }
    s.renderState = PanelRenderState::Live;
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleWindChanged()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    s.renderState = PanelRenderState::Live;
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
    s.renderState = PanelRenderState::Live;
    s.characters[0].posePreset = m_poseCombo->currentText();
    if (m_leftHandPoseCombo) s.characters[0].handPoseLeft = m_leftHandPoseCombo->currentText();
    if (m_rightHandPoseCombo) s.characters[0].handPoseRight = m_rightHandPoseCombo->currentText();
    s.characters[0].expressionPreset = m_exprCombo->currentText();
    s.characters[0].expressionWeight = m_exprWeightSlider->value() / 100.0;
    s.characters[0].yawDeg = m_charYawSlider->value();
    const bool pushUndo = (qobject_cast<QSlider *>(sender()) == nullptr);
    applySceneUpdate(s, pushUndo);
}

void Stage3DDock::handleCameraPresetChanged()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    s.renderState = PanelRenderState::Live;
    const Render3D::Camera3DParams defCam = Render3D::PoseEngine::presetCameraDefaults(m_cameraCombo->currentText());
    s.camera.preset = defCam.preset;
    s.camera.yawDeg = defCam.yawDeg;
    s.camera.pitchDeg = defCam.pitchDeg;
    s.camera.distance = defCam.distance;
    s.camera.fovDeg = defCam.fovDeg;
    s.camera.targetOffsetX = 0.0;
    s.camera.targetOffsetY = 0.0;
    s.camera.targetOffsetZ = 0.0;
    applySceneUpdate(s, true);
}

void Stage3DDock::handleLtSettingsChanged()
{
    if (!m_session) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    s.renderState = PanelRenderState::Live;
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
    s.renderState = PanelRenderState::Live;
    s.characters[0].vrmaFilePath = file;
    s.characters[0].vrmaTimeSec = 0.0;
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleDemoVrma()
{
    if (!m_session || !m_panel3DManager) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    if (s.characters.isEmpty()) s.characters.append(Panel3DCharacter());
    s.renderState = PanelRenderState::Live;
    s.characters[0].vrmaFilePath = QStringLiteral("builtin://vrma/hero_slash");
    s.characters[0].vrmaTimeSec = 0.75;
    applySceneUpdate(s, true);
    syncFromSession();
}

void Stage3DDock::handleVrmaTimeChanged()
{
    if (!m_session || !m_panel3DManager) return;
    PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled || s.characters.isEmpty() || s.characters[0].vrmaFilePath.isEmpty()) return;
    const auto *clip = m_panel3DManager->loadOrGetVrma(s.characters[0].vrmaFilePath);
    if (!clip || !clip->valid) return;
    const double t = (m_vrmaScrubSlider->value() / 1000.0) * static_cast<double>(clip->durationSec);
    s.renderState = PanelRenderState::Live;
    s.characters[0].vrmaTimeSec = t;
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
    const QColor init(s.characters[0].hairTintHex.isEmpty() ? QStringLiteral("#4f86ff") : s.characters[0].hairTintHex);
    const QColor picked = QColorDialog::getColor(init, this, QStringLiteral("Pick Hair Dye Tint"));
    if (!picked.isValid()) return;
    s.renderState = PanelRenderState::Live;
    s.characters[0].hairTintHex = picked.name();
    if (s.characters[0].hairTintStrength < 0.05) {
        s.characters[0].hairTintStrength = 0.65;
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
    const QColor init(s.characters[0].clothTintHex.isEmpty() ? QStringLiteral("#c93d5a") : s.characters[0].clothTintHex);
    const QColor picked = QColorDialog::getColor(init, this, QStringLiteral("Pick Cloth Dye Tint"));
    if (!picked.isValid()) return;
    s.renderState = PanelRenderState::Live;
    s.characters[0].clothTintHex = picked.name();
    if (s.characters[0].clothTintStrength < 0.05) {
        s.characters[0].clothTintStrength = 0.65;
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
    s.renderState = PanelRenderState::Live;
    s.characters[0].hairTintStrength = m_hairTintStrengthSpin->value();
    s.characters[0].clothTintStrength = m_clothTintStrengthSpin->value();
    s.characters[0].outlineWidthScale = m_outlineScaleSpin->value();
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
    if (!CrowCharProfile::saveProfile(out, s.characters[0], &err)) {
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
    if (!CrowCharProfile::loadProfile(file, &s.characters[0], &err)) {
        QMessageBox::warning(this, QStringLiteral("Load .crowchar"), err);
        return;
    }
    s.renderState = PanelRenderState::Live;
    applySceneUpdate(s, true);
    syncFromSession();
}
