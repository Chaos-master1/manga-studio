#pragma once

#include "DocumentModel.h"

#include <QDockWidget>
#include <QPoint>
#include <QQuaternion>
#include <QWidget>
#include <memory>

namespace Render3D { class GizmoController; }

class Panel3DManager;
class Stage3DRhiViewport;
class StudioSession;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;

class Stage3DPreviewWidget : public QWidget
{
    Q_OBJECT
public:
    explicit Stage3DPreviewWidget(QWidget *parent = nullptr);
    ~Stage3DPreviewWidget() override;

    void setContext(StudioSession *session, Panel3DManager *manager);
    void refreshPreview();
    void setActiveGizmoBone(const QString &boneName);
    QString activeGizmoBone() const { return m_activeGizmoBone; }
    void setZeroCopyEnabled(bool enabled);
    bool isZeroCopyEnabled() const { return m_zeroCopyEnabled; }
    Stage3DRhiViewport *rhiViewport() const { return m_rhiViewport; }
    void setTargetCharacterIndex(int idx);
    int targetCharacterIndex() const { return m_targetCharIndex; }
    static bool applyBoneQuaternionDelta(PanelScene3D &scene, int charIndex, const QString &boneName, const QQuaternion &deltaLocal);
    static bool applyIkTargetDelta(PanelScene3D &scene, int charIndex, const QString &ikBoneName, const QVector3D &deltaWorld, Panel3DManager *mgr = nullptr);

Q_SIGNALS:
    void sceneInteracted();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;
    Stage3DRhiViewport *m_rhiViewport = nullptr;
    bool m_zeroCopyEnabled = false;
    std::unique_ptr<Render3D::GizmoController> m_gizmo;
    QString m_activeGizmoBone = QStringLiteral("Off");
    int m_targetCharIndex = 0;
    bool m_dragging = false;
    bool m_panning = false;
    bool m_gizmoDragging = false;
    QQuaternion m_lastGizmoWorldRot;
    QPointF m_lastHoverPos;
    QPoint m_lastPos;
    qint64 m_lastRenderMs = 0;
};

class Stage3DDock : public QDockWidget
{
    Q_OBJECT
public:
    explicit Stage3DDock(QWidget *parent = nullptr);

    void setContext(StudioSession *session, Panel3DManager *manager);
    void syncFromSession();
    Stage3DPreviewWidget *previewWidget() const { return m_preview; }
    QSlider *lightYawSlider() const { return m_lightYawSlider; }

Q_SIGNALS:
    void diffOverlayToggled(bool enabled);

private Q_SLOTS:
    void handleToggle3D();
    void handleLoadVrm();
    void handleAnimeBuilder();
    void handleUseMannequin();
    void handleSyncPerspectiveRuler();
    void handleTwoCharStaging();
    void handleShotReverseShot();
    void handleStageProp();
    void handleImportGlbProp();
    void handleRemoveStagedProp();
    void handleStagedPropTransformChanged();
    void handleLoadStageSet();
    void handleLightingMoodChanged();
    void handlePoseOrExprChanged();
    void handleCameraPresetChanged();
    void handleCameraRollChanged();
    void handleLtSettingsChanged();
    void handleFreezeToRaster();
    void handleReturnToLive();
    void handleExtractVectorInk();
    void handleLoadVrma();
    void handleDemoVrma();
    void handleVrmaTimeChanged();
    void handlePickHairTint();
    void handlePickClothTint();
    void handleLookChanged();
    void handleWindChanged();
    void handleApplyStyleFormPack();
    void handleSaveCrowChar();
    void handleLoadCrowChar();

private:
    void buildUi();
    void applySceneUpdate(const PanelScene3D &scene, bool pushUndo = true);
    int selectedCharacterIndex(const PanelScene3D &s) const;

    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;

    Stage3DPreviewWidget *m_preview = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_modelLabel = nullptr;

    QPushButton *m_enableBtn = nullptr;
    QPushButton *m_loadVrmBtn = nullptr;
    QPushButton *m_animeBuilderBtn = nullptr;
    QPushButton *m_mannequinBtn = nullptr;
    QPushButton *m_twoCharBtn = nullptr;
    QPushButton *m_reverseShotBtn = nullptr;
    QPushButton *m_syncRulerBtn = nullptr;
    QCheckBox *m_pinFeetCheck = nullptr;
    QCheckBox *m_ozzLookAtCheck = nullptr;
    QComboBox *m_propCombo = nullptr;
    QPushButton *m_stagePropBtn = nullptr;
    QPushButton *m_importGlbPropBtn = nullptr;
    QComboBox *m_stagedPropsCombo = nullptr;
    QPushButton *m_removePropBtn = nullptr;
    QComboBox *m_propSocketCombo = nullptr;
    QDoubleSpinBox *m_propScaleSpin = nullptr;
    QDoubleSpinBox *m_propPosXSpin = nullptr;
    QDoubleSpinBox *m_propPosYSpin = nullptr;
    QDoubleSpinBox *m_propPosZSpin = nullptr;
    QDoubleSpinBox *m_propYawSpin = nullptr;
    QComboBox *m_stageSetCombo = nullptr;
    QPushButton *m_loadStageSetBtn = nullptr;

    QComboBox *m_poseCombo = nullptr;
    QComboBox *m_leftHandPoseCombo = nullptr;
    QComboBox *m_rightHandPoseCombo = nullptr;
    QComboBox *m_cameraCombo = nullptr;
    QDoubleSpinBox *m_cameraRollSpin = nullptr;
    QComboBox *m_targetCharCombo = nullptr;
    QComboBox *m_exprCombo = nullptr;
    QComboBox *m_gizmoBoneCombo = nullptr;
    QSlider *m_exprWeightSlider = nullptr;
    QSlider *m_charYawSlider = nullptr;
    QCheckBox *m_windEnableCheck = nullptr;
    QSlider *m_windStrengthSlider = nullptr;
    QSlider *m_windAzimuthSlider = nullptr;
    QComboBox *m_stylePackCombo = nullptr;
    QCheckBox *m_stylePackLockCheck = nullptr;
    QCheckBox *m_overrideStylePackCheck = nullptr;
    QPushButton *m_applyStylePackBtn = nullptr;

    QComboBox *m_ltStyleCombo = nullptr;
    QSlider *m_lightYawSlider = nullptr;
    QSlider *m_lightPitchSlider = nullptr;
    QDoubleSpinBox *m_lineThicknessSpin = nullptr;
    QSpinBox *m_toneBandsSpin = nullptr;
    QDoubleSpinBox *m_densitySpin = nullptr;
    QDoubleSpinBox *m_pitchPxSpin = nullptr;
    QDoubleSpinBox *m_depthFogSpin = nullptr;
    QDoubleSpinBox *m_crosshatchSpin = nullptr;

    QCheckBox *m_hullCheck = nullptr;
    QCheckBox *m_rimKnockoutCheck = nullptr;
    QCheckBox *m_shadowsCheck = nullptr;
    QCheckBox *m_bluePencilCheck = nullptr;
    QDoubleSpinBox *m_foreshortenSpin = nullptr;
    QComboBox *m_speedlinesCombo = nullptr;
    QDoubleSpinBox *m_speedlinesStrengthSpin = nullptr;
    QComboBox *m_backdropCombo = nullptr;
    QComboBox *m_lightingMoodCombo = nullptr;
    QCheckBox *m_ssaa2xCheck = nullptr;
    QCheckBox *m_studioAoCheck = nullptr;
    QCheckBox *m_joltPhysicsCheck = nullptr;
    QCheckBox *m_animeNprV5Check = nullptr;
    QCheckBox *m_dqsCheck = nullptr;
    QPushButton *m_extractVectorInkBtn = nullptr;
    QDoubleSpinBox *m_betaNuriSpin = nullptr;
    QComboBox *m_weatherCombo = nullptr;
    QCheckBox *m_faceSdfCheck = nullptr;
    QCheckBox *m_angelRingCheck = nullptr;

    QPushButton *m_bakeBtn = nullptr;
    QPushButton *m_liveBtn = nullptr;
    QPushButton *m_diffOverlayBtn = nullptr;

    QPushButton *m_loadVrmaBtn = nullptr;
    QPushButton *m_demoVrmaBtn = nullptr;
    QSlider *m_vrmaScrubSlider = nullptr;
    QLabel *m_vrmaTimeLabel = nullptr;

    QPushButton *m_hairTintBtn = nullptr;
    QDoubleSpinBox *m_hairTintStrengthSpin = nullptr;
    QPushButton *m_clothTintBtn = nullptr;
    QDoubleSpinBox *m_clothTintStrengthSpin = nullptr;
    QDoubleSpinBox *m_outlineScaleSpin = nullptr;
    QPushButton *m_saveCrowCharBtn = nullptr;
    QPushButton *m_loadCrowCharBtn = nullptr;
    QPushButton *m_updateLookBtn = nullptr;
    QCheckBox *m_zeroCopyCheck = nullptr;
};
