#pragma once

#include "../ai/KalidoPoseSolver.h"
#include "../ai/LocalStoryDirector.h"

#include <QDockWidget>
#include <QImage>
#include <QList>
#include <QWidget>
#include <atomic>
#include <memory>
#include <mutex>

class Panel3DManager;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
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

/* Unified AI Studio Dock (DirectML ONNX + Ollama + ComfyUI/sd.cpp + DPAPI BYOK):
 * - Tab 1: §35 Reviewable Story Beat Workspace (Propose -> Edit/Reorder -> Explicit Accept)
 * - Tab 2: Photo-to-3D-Pose (MoveNet SinglePose Thunder + KalidoPoseSolver)
 * - Tab 3: Neural Colorize, 4x Anime Upscale & Diffusion Finish + Split Diff */
class LocalAiDock : public QDockWidget
{
    Q_OBJECT
public:
    explicit LocalAiDock(QWidget *parent = nullptr);
    ~LocalAiDock() override;

    void setContext(StudioSession *session, Panel3DManager *manager);
    void refreshRuntimeStatus();
    bool isRuntimeProbePending() const;
    bool loadScriptAndProposeBeats(const QString &script);

    /* §35 Reviewable Story Beat Workspace programmatic API (also exercised by GUI test G11) */
    bool proposeBeatCards();
    int pendingBeatCardCount() const { return static_cast<int>(m_pendingBeats.size()); }
    QString pendingAssistJobId() const { return m_pendingBeatJobId; }
    QList<CrowAi::StoryBeatCard> pendingBeatCards() const { return m_pendingBeats; }
    bool editPendingBeatCard(
        int index,
        const QString &newBeat,
        const QString &newDialogue,
        const QString &newPose,
        const QString &newCamera);
    bool reorderPendingBeatCard(int fromIndex, int toIndex);
    bool applySelectedBeatHintsToActivePanel(int index);
    bool acceptProposedBeatCards();
    void discardProposedBeatCards();

private:
    void handleDownloadModels();
    void handleManageByokKeys();
    void handleProposeBeats();
    void handleEditSelectedBeat();
    void handleMoveBeatUp();
    void handleMoveBeatDown();
    void handleApplyBeatHints();
    void handleAcceptBeats();
    void handleDiscardBeats();
    void refreshBeatListUi();

    void handleLoadPosePhoto();
    void handlePoseFromActivePanel();
    void handleRunPoseSidecar();
    void handleApplySolvedPose();
    void handleColorizePanel();
    void handleUpscalePanel();
    void handleSdFinishPanel();
    void handleRenderElitePage();
    void handleRenderOneShot();
    void handleRerollActivePanel();
    void handleRefineFacesActivePanel();
    void handleLaunchSidecar();
    void handleEstimateDepth();
    void handleSmartCutout();
    void handleCleanupInpaint();
    void handleExportConditioningBundle();
    void handlePhotoToBackdrop();
    void handleAcceptAiResult();
    void handleDiscardAiResult();
    void handleGenerateAutonomousChapter();
    void handleApplySurgicalDirective();
    void handleAuditContinuity();
    void handleAutoFixContinuity();
    void handleRunVisualCritic();
    void handleImportMangaPage();
    void handleSessionSelectionChanged();
    void refreshWorldStateUi();
    QImage renderCurrentPanelImage(QImage *outCharMask = nullptr) const;
    void runPosePipeline(const QImage &photo);

    struct AsyncState
    {
        std::mutex mu;
        bool alive = true;
        LocalAiDock *owner = nullptr;
        std::atomic<uint64_t> probeSeq{0};
    };

    std::shared_ptr<AsyncState> m_async;
    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;

    QLabel *m_statusBanner = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_downloadModelsBtn = nullptr;
    QPushButton *m_byokKeysBtn = nullptr;
    QPushButton *m_modelHubBtn = nullptr;
    QTabWidget *m_tabs = nullptr;

    /* Tab 1: §35 Reviewable Story Beat Workspace */
    QTextEdit *m_scriptEdit = nullptr;
    QComboBox *m_llmModelCombo = nullptr;
    QComboBox *m_styleCombo = nullptr;
    QPushButton *m_proposeBeatsBtn = nullptr;
    QListWidget *m_beatList = nullptr;
    QPushButton *m_beatUpBtn = nullptr;
    QPushButton *m_beatDownBtn = nullptr;
    QPushButton *m_beatEditBtn = nullptr;
    QPushButton *m_beatApplyHintBtn = nullptr;
    QPushButton *m_acceptBeatsBtn = nullptr;
    QPushButton *m_discardBeatsBtn = nullptr;
    QLabel *m_directorFeedback = nullptr;
    QList<CrowAi::StoryBeatCard> m_pendingBeats;
    QString m_pendingBeatJobId;
    QString m_pendingBeatBackend;

    /* Tab 2: Photo-to-3D-Pose */
    QPushButton *m_loadPosePhotoBtn = nullptr;
    QPushButton *m_panelPoseBtn = nullptr;
    QLabel *m_poseOverlayLabel = nullptr;
    QLineEdit *m_poseSidecarScriptEdit = nullptr;
    QPushButton *m_runPoseSidecarBtn = nullptr;
    QPushButton *m_applyPoseBtn = nullptr;
    QLabel *m_poseFeedback = nullptr;
    QList<Panel3DBoneRotation> m_lastSolvedRotations;
    QString m_lastSolvedExpression;
    float m_lastSolvedExpressionWeight = 0.0f;
    QString m_lastPosePhotoPath;

    /* Tab 3: Colorize / Upscale / Diffusion + Diff */
    QPushButton *m_colorizeBtn = nullptr;
    QPushButton *m_upscaleBtn = nullptr;
    QPushButton *m_sdFinishBtn = nullptr;
    QPushButton *m_renderElitePageBtn = nullptr;
    QPushButton *m_renderOneShotBtn = nullptr;
    QPushButton *m_rerollPanelBtn = nullptr;
    QPushButton *m_faceDetailBtn = nullptr;
    QPushButton *m_launchSidecarBtn = nullptr;
    QLineEdit *m_sdPromptEdit = nullptr;
    QComboBox *m_sdStyleCombo = nullptr;
    QDoubleSpinBox *m_sdStrengthSpin = nullptr;
    QCheckBox *m_sdCondition3dCheck = nullptr;
    QCheckBox *m_faceDetailerCheck = nullptr;
    QCheckBox *m_regionalAttnCheck = nullptr;
    QSpinBox *m_aiSeedSpin = nullptr;
    QPushButton *m_depthBtn = nullptr;
    QPushButton *m_cutoutBtn = nullptr;
    QPushButton *m_inpaintBtn = nullptr;
    QPushButton *m_exportCondBtn = nullptr;
    QPushButton *m_photoToBackdropBtn = nullptr;
    QCheckBox *m_protectCharCheck = nullptr;
    SplitCompareWidget *m_splitCompare = nullptr;
    QLabel *m_edgeIoULabel = nullptr;
    QPushButton *m_acceptAiBtn = nullptr;
    QPushButton *m_discardAiBtn = nullptr;
    QImage m_pendingBefore;
    QImage m_pendingAfter;
    QString m_pendingProvenanceTag;

    /* Tab 4: Wave 24C — MangaMind World State & Autonomous Chapter */
    QComboBox *m_worldChapterPresetCombo = nullptr;
    QPushButton *m_worldGenerateChapterBtn = nullptr;
    QLineEdit *m_worldDirectiveInput = nullptr;
    QPushButton *m_worldApplyDirectiveBtn = nullptr;
    QLabel *m_worldDirectiveStatusLabel = nullptr;
    QLabel *m_worldStateSummaryLabel = nullptr;
    QPushButton *m_worldAuditBtn = nullptr;
    QPushButton *m_worldAutoFixBtn = nullptr;
    QPushButton *m_worldVisualCriticBtn = nullptr;
    QPushButton *m_worldImportMangaPageBtn = nullptr;
    QCheckBox *m_worldOptInFeedbackCheck = nullptr;
};
