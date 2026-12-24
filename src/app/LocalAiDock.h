#pragma once

#include "../ai/KalidoPoseSolver.h"

#include <QDockWidget>
#include <QImage>
#include <QList>
#include <QWidget>

class Panel3DManager;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QTabWidget;
class QTextEdit;
class StudioSession;

/* Interactive before/after curtain splitter comparing original 3D LT panel render
 * against local neural AI outputs (Colorize / 4x Upscale / Diffusion Finish). */
class SplitCompareWidget : public QWidget
{
    Q_OBJECT
public:
    explicit SplitCompareWidget(QWidget *parent = nullptr);

    void setImages(const QImage &beforeImg, const QImage &afterImg, const QString &afterLabel = QStringLiteral("AFTER · AI"));
    void clearImages();
    void setSplitRatio(qreal ratio);
    qreal splitRatio() const { return m_splitRatio; }
    bool hasComparison() const { return !m_before.isNull() && !m_after.isNull(); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    void updateSplitFromPos(const QPointF &pos);

    QImage m_before;
    QImage m_after;
    QString m_afterLabel = QStringLiteral("AFTER · AI");
    qreal m_splitRatio = 0.50;
};

/* Unified 100% Local AI Studio Dock (DirectML ONNX + Ollama + ComfyUI/sd.cpp):
 * - Tab 1: Story Director (Zero-Drawing Script -> Full Staged 3D Manga Page)
 * - Tab 2: Photo-to-3D-Pose (MoveNet SinglePose Thunder + KalidoPoseSolver)
 * - Tab 3: Neural Colorize, 4x Anime Upscale & Diffusion Finish + Split Diff */
class LocalAiDock : public QDockWidget
{
    Q_OBJECT
public:
    explicit LocalAiDock(QWidget *parent = nullptr);

    void setContext(StudioSession *session, Panel3DManager *manager);
    void refreshRuntimeStatus();
    bool triggerGeneratePage();

private:
    void handleDownloadModels();
    void handleGeneratePage();
    void handleLoadPosePhoto();
    void handlePoseFromActivePanel();
    void handleApplySolvedPose();
    void handleColorizePanel();
    void handleUpscalePanel();
    void handleSdFinishPanel();
    void handleAcceptAiResult();
    void handleDiscardAiResult();
    QImage renderCurrentPanelImage(QImage *outCharMask = nullptr) const;
    void runPosePipeline(const QImage &photo);

    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;

    QLabel *m_statusBanner = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_downloadModelsBtn = nullptr;
    QTabWidget *m_tabs = nullptr;

    /* Tab 1: Story Director */
    QTextEdit *m_scriptEdit = nullptr;
    QComboBox *m_llmModelCombo = nullptr;
    QComboBox *m_styleCombo = nullptr;
    QPushButton *m_generatePageBtn = nullptr;
    QLabel *m_directorFeedback = nullptr;

    /* Tab 2: Photo-to-3D-Pose */
    QLabel *m_poseOverlayLabel = nullptr;
    QPushButton *m_applyPoseBtn = nullptr;
    QLabel *m_poseFeedback = nullptr;
    QList<Panel3DBoneRotation> m_lastSolvedRotations;

    /* Tab 3: Colorize / Upscale / Diffusion + Diff */
    QPushButton *m_colorizeBtn = nullptr;
    QPushButton *m_upscaleBtn = nullptr;
    QPushButton *m_sdFinishBtn = nullptr;
    QCheckBox *m_protectCharCheck = nullptr;
    SplitCompareWidget *m_splitCompare = nullptr;
    QLabel *m_edgeIoULabel = nullptr;
    QPushButton *m_acceptAiBtn = nullptr;
    QPushButton *m_discardAiBtn = nullptr;
    QImage m_pendingBefore;
    QImage m_pendingAfter;
    QString m_pendingProvenanceTag;
};
