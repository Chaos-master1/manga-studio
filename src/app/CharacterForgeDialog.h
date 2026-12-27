#pragma once

#include "../render3d/AnimeCharacterBuilder.h"
#include "../render3d/D3D11Context.h"
#include "../render3d/LtMangaRenderer.h"
#include "../render3d/MeshRaytracerBvh.h"
#include "../render3d/MeshSculptKernel.h"

#include <QDialog>
#include <QImage>
#include <QString>
#include <QWidget>
#include <memory>

class Panel3DManager;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QTabWidget;
class QTimer;

/* Interactive barycentric DNA triangle widget (Seinen Sharp / Shonen Hero / Shojo Delicate) */
class DnaBlendTriangleWidget : public QWidget
{
    Q_OBJECT
public:
    explicit DnaBlendTriangleWidget(QWidget *parent = nullptr);

    void setWeights(float wa, float wb, float wc);
    void weights(float &wa, float &wb, float &wc) const;

Q_SIGNALS:
    void weightsChanged(float wa, float wb, float wc);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updateFromPoint(const QPointF &pos);
    QPolygonF trianglePolygon() const;

    float m_wa = 0.34f; // Top: Seinen Sharp
    float m_wb = 0.33f; // Bottom-Left: Shonen Hero
    float m_wc = 0.33f; // Bottom-Right: Shojo Delicate
    bool m_dragging = false;
};

/* Live interactive 3D turntable viewport widget for CharacterForgeDialog */
class ForgeViewportWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ForgeViewportWidget(QWidget *parent = nullptr);

    void setImage(const QImage &img);
    void setCameraAngles(float yawDeg, float pitchDeg, float distance);
    void setSculptMode(bool enabled);
    bool isSculptMode() const { return m_sculptMode; }
    void setSculptBrushRadiusPx(float r);
    QRect imageTargetRect() const;
    float yawDeg() const { return m_yawDeg; }
    float pitchDeg() const { return m_pitchDeg; }
    float distance() const { return m_distance; }

Q_SIGNALS:
    void cameraDragged(float yawDeg, float pitchDeg, float distance);
    void sculptStrokeAt(QPointF startNorm, QPointF endNorm, bool isStrokeStart);
    void sculptStrokeEnded();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QImage m_image;
    bool m_dragging = false;
    bool m_sculptDragging = false;
    bool m_sculptMode = false;
    bool m_hoverActive = false;
    float m_sculptRadiusPx = 38.0f;
    QPointF m_lastPos;
    QPointF m_hoverPos;
    float m_yawDeg = 16.0f;
    float m_pitchDeg = 4.0f;
    float m_distance = 1.18f;
};

/* MetaHuman-class dedicated Anime Character Forge Studio dialog */
class CharacterForgeDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CharacterForgeDialog(
        Panel3DManager *mgr,
        const Render3D::AnimeParametricParams &initialParams,
        QWidget *parent = nullptr);
    ~CharacterForgeDialog() override;

    Render3D::AnimeParametricParams resultParams() const { return m_params; }
    QString resultUri() const;
    void setParams(const Render3D::AnimeParametricParams &params);
    void setExpression(const QString &exprName);
    void setRenderStyle(Render3D::LtStyleMode mode, bool clay = false);
    void setCameraFraming(const QString &framing);
    QImage renderPreviewImage(int w = 720, int h = 760);
    QImage exportTurnaroundSheet(int width = 1400, int height = 560);

    /* Wave 40: Live interactive tinybvh raycast 3D sculpting API (UI drag + automated testing) */
    void setSculptMode(bool enabled);
    bool isSculptMode() const { return m_viewport && m_viewport->isSculptMode(); }
    bool applyInteractiveSculptDrag(QPointF startNorm, QPointF endNorm, bool pushUndo = true);
    bool undoSculptStroke();
    void resetSculptEdits();
    int sculptUndoDepth() const { return m_sculptUndoStack.size(); }
    const Render3D::VrmModel *activeModel() const { return m_currentModel.get(); }

private Q_SLOTS:
    void scheduleRebuild();
    void rebuildAndRender();
    void handleDnaBlend(float wa, float wb, float wc);
    void handleRandomizeDna();
    void handleExportVrm();
    void handleExportTurnaround();
    void handleResetPreset();

private:
    void buildUi();
    void syncWidgetsFromParams();
    QWidget *buildDnaTab();
    QWidget *buildFaceTab();
    QWidget *buildBodyTab();
    QWidget *buildHairTab();
    QWidget *buildWardrobeTab();
    QWidget *makeSliderRow(
        const QString &label,
        float *target,
        float minVal,
        float maxVal,
        int steps,
        QList<std::function<void()>> &syncList,
        const QString &suffix = QString());
    QWidget *makeColorRow(
        const QString &label,
        QColor *target,
        QList<std::function<void()>> &syncList);

    Panel3DManager *m_panel3DManager = nullptr;
    Render3D::D3D11Context m_d3d;
    Render3D::LtMangaRenderer m_renderer;
    std::shared_ptr<const Render3D::VrmModel> m_currentModel;
    std::shared_ptr<Render3D::VrmModel> m_sculptedModel;
    Render3D::MeshRaytracerBvh m_sculptBvh;
    QList<std::vector<std::vector<QVector3D>>> m_sculptUndoStack;
    bool m_hasSculptEdits = false;
    int m_sculptRev = 0;
    QString m_baseModelSha;
    float m_sculptRadiusM = 0.09f;
    float m_sculptStrength = 0.45f;
    QString m_lastModelSha;
    bool m_rendererInitAttempted = false;

    Render3D::AnimeParametricParams m_params;
    Render3D::AnimeParametricParams m_basePresetParams;
    QString m_activeExpression = QStringLiteral("neutral");
    QString m_activeHandPose = QStringLiteral("Relaxed");
    Render3D::LtStyleMode m_styleMode = Render3D::LtStyleMode::WebtoonColor;
    bool m_clayPreview = false;
    QString m_cameraFraming = QStringLiteral("Bust");
    float m_camYawDeg = 16.0f;
    float m_camPitchDeg = 4.0f;
    float m_camDist = 1.18f;
    QVector3D m_camTargetOffset = QVector3D(0.0f, 0.08f, 0.0f);
    bool m_syncing = false;

    ForgeViewportWidget *m_viewport = nullptr;
    DnaBlendTriangleWidget *m_dnaTriangle = nullptr;
    QTabWidget *m_tabs = nullptr;
    QLabel *m_statsLabel = nullptr;
    QComboBox *m_exprCombo = nullptr;
    QComboBox *m_handPoseCombo = nullptr;
    QComboBox *m_scarCombo = nullptr;
    QComboBox *m_hairStyleCombo = nullptr;
    QComboBox *m_bangStyleCombo = nullptr;
    QComboBox *m_outfitCombo = nullptr;
    QCheckBox *m_ahogeCheck = nullptr;
    QCheckBox *m_skirtCheck = nullptr;
    QCheckBox *m_glassesCheck = nullptr;
    QCheckBox *m_scarfCheck = nullptr;
    QCheckBox *m_headbandCheck = nullptr;
    QCheckBox *m_earringsCheck = nullptr;
    QCheckBox *m_capeCheck = nullptr;
    QComboBox *m_sculptBrushCombo = nullptr;
    QCheckBox *m_sculptSymmetryCheck = nullptr;
    QPushButton *m_sculptModeBtn = nullptr;
    QSlider *m_sculptRadiusSlider = nullptr;
    QSlider *m_sculptStrengthSlider = nullptr;
    QPushButton *m_sculptUndoBtn = nullptr;
    QPushButton *m_sculptResetBtn = nullptr;
    QPushButton *m_exportTurnaroundBtn = nullptr;
    QTimer *m_debounceTimer = nullptr;
    QList<std::function<void()>> m_syncCallbacks;
};
