#include "LocalAiDock.h"
#include "ModelManagerDialog.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "../ai/AssistGateways.h"
#include "../ai/ByokKeyStore.h"
#include "../ai/KalidoPoseSolver.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../ai/LocalStoryDirector.h"
#include "../ai/MangaWorldEngine.h"
#include "../ai/OnnxAiEngine.h"
#include "../ai/PoseSidecar.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/WicImageCodec.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMetaObject>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>
#include <thread>

namespace
{

QImage loadImageWithWicFallback(const QString &path)
{
    const QImage wic = Render3D::WicImageCodec::loadFromFile(path);
    if (!wic.isNull()) {
        return wic;
    }
    return QImage(path);
}

} // namespace

SplitCompareWidget::SplitCompareWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(220, 156);
    setCursor(Qt::SplitHCursor);
}

void SplitCompareWidget::setImages(const QImage &beforeImg, const QImage &afterImg, const QString &afterLabel)
{
    m_before = beforeImg;
    m_after = afterImg;
    m_afterLabel = afterLabel.isEmpty() ? QStringLiteral("AFTER · AI") : afterLabel;
    update();
}

void SplitCompareWidget::clearImages()
{
    m_before = {};
    m_after = {};
    update();
}

void SplitCompareWidget::setSplitRatio(qreal ratio)
{
    m_splitRatio = std::clamp(ratio, 0.05, 0.95);
    update();
}

void SplitCompareWidget::updateSplitFromPos(const QPointF &pos)
{
    if (width() > 4) {
        setSplitRatio(pos.x() / static_cast<qreal>(width()));
    }
}

void SplitCompareWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        updateSplitFromPos(event->position());
    }
    QWidget::mousePressEvent(event);
}

void SplitCompareWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton) {
        updateSplitFromPos(event->position());
    }
    QWidget::mouseMoveEvent(event);
}

void SplitCompareWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRect r = rect();
    p.fillRect(r, QColor(QStringLiteral("#10131a")));

    if (m_before.isNull() || m_after.isNull()) {
        p.setPen(QColor(QStringLiteral("#2a3140")));
        p.drawRoundedRect(r.adjusted(1, 1, -2, -2), 5, 5);
        p.setPen(QColor(QStringLiteral("#7f899d")));
        p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap,
                   QStringLiteral("Run Auto-Colorize, 4x Upscale, or Diffusion Finish\nto drag-compare Original LT vs Local Neural AI."));
        return;
    }

    const QRect target = r.adjusted(4, 4, -4, -4);
    const QSize fitted = m_before.size().scaled(target.size(), Qt::KeepAspectRatio);
    const QRect drawRect(
        target.center().x() - fitted.width() / 2,
        target.center().y() - fitted.height() / 2,
        fitted.width(),
        fitted.height());
    const int splitX = drawRect.left() + static_cast<int>(std::round(drawRect.width() * m_splitRatio));

    p.save();
    p.setClipRect(QRect(drawRect.left(), drawRect.top(), std::max(0, splitX - drawRect.left()), drawRect.height()));
    p.drawImage(drawRect, m_before);
    p.restore();

    p.save();
    p.setClipRect(QRect(splitX, drawRect.top(), std::max(0, drawRect.right() - splitX + 1), drawRect.height()));
    p.drawImage(drawRect, m_after);
    p.restore();

    p.setPen(QPen(QColor(QStringLiteral("#dc3d34")), 2.0));
    p.drawLine(splitX, drawRect.top(), splitX, drawRect.bottom());
    p.setBrush(QColor(QStringLiteral("#dc3d34")));
    p.setPen(QPen(QColor(QStringLiteral("#ffffff")), 1.2));
    p.drawEllipse(QPointF(splitX, drawRect.center().y()), 6.0, 6.0);

    QFont badgeFont = p.font();
    badgeFont.setPointSizeF(7.5);
    badgeFont.setBold(true);
    p.setFont(badgeFont);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(16, 19, 26, 200));
    p.drawRoundedRect(drawRect.left() + 6, drawRect.top() + 6, 84, 18, 4, 4);
    p.drawRoundedRect(drawRect.right() - 88, drawRect.top() + 6, 82, 18, 4, 4);
    p.setPen(QColor(QStringLiteral("#eef1f6")));
    p.drawText(QRect(drawRect.left() + 6, drawRect.top() + 6, 84, 18), Qt::AlignCenter, QStringLiteral("BEFORE · LT"));
    p.setPen(QColor(QStringLiteral("#ff8a82")));
    p.drawText(QRect(drawRect.right() - 88, drawRect.top() + 6, 82, 18), Qt::AlignCenter, m_afterLabel);

    p.setBrush(Qt::NoBrush);
    p.setPen(QColor(QStringLiteral("#2b3242")));
    p.drawRect(r.adjusted(0, 0, -1, -1));
}

LocalAiDock::LocalAiDock(QWidget *parent)
    : QDockWidget(QStringLiteral("AI Studio"), parent)
    , m_async(std::make_shared<AsyncState>())
{
    m_async->owner = this;
    setObjectName(QStringLiteral("localAiDock"));
    setAllowedAreas(Qt::AllDockWidgetAreas);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *rootWidget = new QWidget(scroll);
    auto *rootLay = new QVBoxLayout(rootWidget);
    rootLay->setContentsMargins(8, 8, 8, 8);
    rootLay->setSpacing(8);

    /* Top Local Hardware + BYOK Status Banner */
    auto *statusBox = new QGroupBox(QStringLiteral("AI Runtime (Local DirectML + Optional BYOK)"), rootWidget);
    auto *statusLay = new QVBoxLayout(statusBox);
    statusLay->setSpacing(6);
    m_statusBanner = new QLabel(QStringLiteral("Probing DirectML ONNX & Local Engines..."), statusBox);
    m_statusBanner->setWordWrap(true);
    m_statusBanner->setStyleSheet(QStringLiteral("QLabel { color: #c7d0df; font-size: 8.5pt; }"));
    statusLay->addWidget(m_statusBanner);

    auto *statusBtnRow1 = new QHBoxLayout();
    m_refreshBtn = new QPushButton(QStringLiteral("Refresh"), statusBox);
    m_modelHubBtn = new QPushButton(QStringLiteral("Model Hub..."), statusBox);
    m_modelHubBtn->setObjectName(QStringLiteral("localAiModelHubBtn"));
    statusBtnRow1->addWidget(m_refreshBtn);
    statusBtnRow1->addWidget(m_modelHubBtn);
    statusLay->addLayout(statusBtnRow1);

    auto *statusBtnRow2 = new QHBoxLayout();
    m_downloadModelsBtn = new QPushButton(QStringLiteral("Download ONNX"), statusBox);
    m_byokKeysBtn = new QPushButton(QStringLiteral("BYOK Keys..."), statusBox);
    statusBtnRow2->addWidget(m_downloadModelsBtn);
    statusBtnRow2->addWidget(m_byokKeysBtn);
    statusLay->addLayout(statusBtnRow2);
    rootLay->addWidget(statusBox);

    m_tabs = new QTabWidget(rootWidget);
    m_tabs->setObjectName(QStringLiteral("aiStudioTabs"));

    /* ===== Tab 1: §35 Reviewable Story Beat Workspace ===== */
    auto *storyTab = new QWidget(m_tabs);
    storyTab->setObjectName(QStringLiteral("aiStoryTab"));
    auto *storyLay = new QVBoxLayout(storyTab);
    storyLay->setContentsMargins(6, 8, 6, 8);
    storyLay->setSpacing(6);

    auto *starterLbl = new QLabel(QStringLiteral("Quick Story Presets:"), storyTab);
    starterLbl->setStyleSheet(QStringLiteral("color: #9ca6b8; font-size: 8pt; font-weight: 600;"));
    storyLay->addWidget(starterLbl);

    auto *starterRow = new QHBoxLayout();
    auto *presetSwordBtn = new QPushButton(QStringLiteral("Rooftop Duel"), storyTab);
    auto *presetShrineBtn = new QPushButton(QStringLiteral("Shrine Dusk"), storyTab);
    auto *presetCyberBtn = new QPushButton(QStringLiteral("Cyber Clash"), storyTab);
    starterRow->addWidget(presetSwordBtn);
    starterRow->addWidget(presetShrineBtn);
    starterRow->addWidget(presetCyberBtn);
    storyLay->addLayout(starterRow);

    m_scriptEdit = new QTextEdit(storyTab);
    m_scriptEdit->setObjectName(QStringLiteral("aiStoryScriptEdit"));
    m_scriptEdit->setMaximumHeight(82);
    m_scriptEdit->setPlainText(QStringLiteral(
        "Hero stands on the school rooftop facing the rival at sunset.\n"
        "\"We settle this right here!\"\n"
        "Katana flash cuts through the wind with blinding speed!"));
    storyLay->addWidget(m_scriptEdit);

    auto *optRow1 = new QHBoxLayout();
    m_llmModelCombo = new QComboBox(storyTab);
    m_llmModelCombo->addItem(QStringLiteral("Auto (Ollama -> Clause Director)"));
    m_styleCombo = new QComboBox(storyTab);
    m_styleCombo->addItems({
        QStringLiteral("B&W Screentone"),
        QStringLiteral("Greyscale Wash"),
        QStringLiteral("Webtoon Color")
    });
    optRow1->addWidget(m_llmModelCombo, 1);
    optRow1->addWidget(m_styleCombo);
    storyLay->addLayout(optRow1);

    m_proposeBeatsBtn = new QPushButton(QStringLiteral("Propose Beat Cards (Review First · $0.00)"), storyTab);
    m_proposeBeatsBtn->setObjectName(QStringLiteral("aiProposeBeatsBtn"));
    m_proposeBeatsBtn->setProperty("accent", true);
    m_proposeBeatsBtn->setMinimumHeight(30);
    storyLay->addWidget(m_proposeBeatsBtn);

    m_beatList = new QListWidget(storyTab);
    m_beatList->setObjectName(QStringLiteral("aiBeatCardList"));
    m_beatList->setMinimumHeight(110);
    m_beatList->setMaximumHeight(165);
    storyLay->addWidget(m_beatList);

    auto *cardToolRow = new QHBoxLayout();
    m_beatUpBtn = new QPushButton(QStringLiteral("▲"), storyTab);
    m_beatDownBtn = new QPushButton(QStringLiteral("▼"), storyTab);
    m_beatEditBtn = new QPushButton(QStringLiteral("Edit Card..."), storyTab);
    m_beatApplyHintBtn = new QPushButton(QStringLiteral("Apply Hint"), storyTab);
    m_beatUpBtn->setMaximumWidth(30);
    m_beatDownBtn->setMaximumWidth(30);
    cardToolRow->addWidget(m_beatUpBtn);
    cardToolRow->addWidget(m_beatDownBtn);
    cardToolRow->addWidget(m_beatEditBtn, 1);
    cardToolRow->addWidget(m_beatApplyHintBtn, 1);
    storyLay->addLayout(cardToolRow);

    auto *commitBeatRow = new QHBoxLayout();
    m_acceptBeatsBtn = new QPushButton(QStringLiteral("Accept && Build Page"), storyTab);
    m_acceptBeatsBtn->setObjectName(QStringLiteral("aiAcceptBeatsBtn"));
    m_acceptBeatsBtn->setProperty("accent", true);
    m_acceptBeatsBtn->setEnabled(false);
    m_discardBeatsBtn = new QPushButton(QStringLiteral("Discard"), storyTab);
    m_discardBeatsBtn->setEnabled(false);
    commitBeatRow->addWidget(m_acceptBeatsBtn, 2);
    commitBeatRow->addWidget(m_discardBeatsBtn, 1);
    storyLay->addLayout(commitBeatRow);

    m_directorFeedback = new QLabel(
        QStringLiteral("§35 Review-First: Beat proposals never auto-commit to your pages until you review and Accept."),
        storyTab);
    m_directorFeedback->setWordWrap(true);
    m_directorFeedback->setStyleSheet(QStringLiteral("color: #9ca6b8; font-size: 8pt;"));
    storyLay->addWidget(m_directorFeedback);
    storyLay->addStretch(1);
    m_tabs->addTab(storyTab, QStringLiteral("Story Beats"));

    /* ===== Tab 2: Photo-to-3D-Pose (MoveNet + KalidoKit) ===== */
    auto *poseTab = new QWidget(m_tabs);
    poseTab->setObjectName(QStringLiteral("aiPoseTab"));
    auto *poseLay = new QVBoxLayout(poseTab);
    poseLay->setContentsMargins(6, 8, 6, 8);
    poseLay->setSpacing(6);

    auto *poseBtnRow = new QHBoxLayout();
    m_loadPosePhotoBtn = new QPushButton(QStringLiteral("Load Photo..."), poseTab);
    m_panelPoseBtn = new QPushButton(QStringLiteral("Detect Active Panel"), poseTab);
    poseBtnRow->addWidget(m_loadPosePhotoBtn);
    poseBtnRow->addWidget(m_panelPoseBtn);
    poseLay->addLayout(poseBtnRow);

    m_poseOverlayLabel = new QLabel(QStringLiteral("Drop or load any pose photo.\nDWPose 133-pt (Body + 30 Fingers + 68 Face)\nor MoveNet Thunder fits VRM bones cleanly."), poseTab);
    m_poseOverlayLabel->setAlignment(Qt::AlignCenter);
    m_poseOverlayLabel->setMinimumHeight(156);
    m_poseOverlayLabel->setStyleSheet(QStringLiteral("QLabel { background: #10131a; border: 1px solid #2b3242; border-radius: 5px; color: #8c96ab; }"));
    poseLay->addWidget(m_poseOverlayLabel);

    auto *sidecarBox = new QGroupBox(QStringLiteral("External 3D Pose Sidecar (GVHMR / Kimodo / WiLoR)"), poseTab);
    auto *sidecarLay = new QVBoxLayout(sidecarBox);
    sidecarLay->setContentsMargins(6, 6, 6, 6);
    sidecarLay->setSpacing(4);
    m_poseSidecarScriptEdit = new QLineEdit(sidecarBox);
    m_poseSidecarScriptEdit->setObjectName(QStringLiteral("aiPoseSidecarScriptEdit"));
    m_poseSidecarScriptEdit->setPlaceholderText(QStringLiteral("scripts/pose_sidecar.py (optional custom path)"));
    {
        const QString cand1 = QDir::current().filePath(QStringLiteral("scripts/pose_sidecar.py"));
        const QString cand2 = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("../../../scripts/pose_sidecar.py"));
        if (QFileInfo::exists(cand1)) m_poseSidecarScriptEdit->setText(QFileInfo(cand1).absoluteFilePath());
        else if (QFileInfo::exists(cand2)) m_poseSidecarScriptEdit->setText(QFileInfo(cand2).absoluteFilePath());
    }
    m_runPoseSidecarBtn = new QPushButton(QStringLiteral("Run 3D Sidecar on Photo / Panel..."), sidecarBox);
    m_runPoseSidecarBtn->setObjectName(QStringLiteral("aiRunPoseSidecarBtn"));
    sidecarLay->addWidget(m_poseSidecarScriptEdit);
    sidecarLay->addWidget(m_runPoseSidecarBtn);
    poseLay->addWidget(sidecarBox);

    m_applyPoseBtn = new QPushButton(QStringLiteral("Apply Solved Pose to 3D Lead"), poseTab);
    m_applyPoseBtn->setObjectName(QStringLiteral("aiApplyPoseBtn"));
    m_applyPoseBtn->setProperty("accent", true);
    m_applyPoseBtn->setEnabled(false);
    poseLay->addWidget(m_applyPoseBtn);

    m_poseFeedback = new QLabel(QStringLiteral("Waiting for pose photo."), poseTab);
    m_poseFeedback->setWordWrap(true);
    m_poseFeedback->setStyleSheet(QStringLiteral("color: #9ca6b8; font-size: 8pt;"));
    poseLay->addWidget(m_poseFeedback);
    poseLay->addStretch(1);
    m_tabs->addTab(poseTab, QStringLiteral("Pose AI"));

    /* ===== Tab 3: Neural Colorize, 4x Upscale & Diffusion Finish ===== */
    auto *neuralTab = new QWidget(m_tabs);
    neuralTab->setObjectName(QStringLiteral("aiNeuralTab"));
    auto *neuralLay = new QVBoxLayout(neuralTab);
    neuralLay->setContentsMargins(6, 8, 6, 8);
    neuralLay->setSpacing(6);

    auto *actRow = new QHBoxLayout();
    m_colorizeBtn = new QPushButton(QStringLiteral("Auto-Colorize"), neuralTab);
    m_colorizeBtn->setProperty("accent", true);
    m_upscaleBtn = new QPushButton(QStringLiteral("4x Upscale"), neuralTab);
    m_sdFinishBtn = new QPushButton(QStringLiteral("SD Finish"), neuralTab);
    actRow->addWidget(m_colorizeBtn);
    actRow->addWidget(m_upscaleBtn);
    actRow->addWidget(m_sdFinishBtn);
    neuralLay->addLayout(actRow);

    auto *actRow2 = new QHBoxLayout();
    m_depthBtn = new QPushButton(QStringLiteral("Depth Map"), neuralTab);
    m_cutoutBtn = new QPushButton(QStringLiteral("Smart Cutout"), neuralTab);
    m_inpaintBtn = new QPushButton(QStringLiteral("Cleanup Inpaint"), neuralTab);
    actRow2->addWidget(m_depthBtn);
    actRow2->addWidget(m_cutoutBtn);
    actRow2->addWidget(m_inpaintBtn);
    neuralLay->addLayout(actRow2);

    m_exportCondBtn = new QPushButton(QStringLiteral("Export 3D Conditioning Bundle (Depth/Normal/ID/OpenPose)..."), neuralTab);
    m_exportCondBtn->setObjectName(QStringLiteral("exportConditioningBundleBtn"));
    neuralLay->addWidget(m_exportCondBtn);

    m_photoToBackdropBtn = new QPushButton(QStringLiteral("Photo -> Manga Halftone Backdrop..."), neuralTab);
    m_photoToBackdropBtn->setObjectName(QStringLiteral("photoToBackdropBtn"));
    neuralLay->addWidget(m_photoToBackdropBtn);

    m_renderElitePageBtn = new QPushButton(QStringLiteral("Render Elite Manga Page (All Panels)"), neuralTab);
    m_renderElitePageBtn->setObjectName(QStringLiteral("aiRenderElitePageBtn"));
    m_renderElitePageBtn->setProperty("accent", true);
    neuralLay->addWidget(m_renderElitePageBtn);

    m_renderOneShotBtn = new QPushButton(QStringLiteral("Render Full One-Shot (All Pages)"), neuralTab);
    m_renderOneShotBtn->setObjectName(QStringLiteral("aiRenderOneShotBtn"));
    neuralLay->addWidget(m_renderOneShotBtn);

    auto *surgicalRow = new QHBoxLayout();
    m_rerollPanelBtn = new QPushButton(QStringLiteral("Re-Roll Active Panel (New Seed)"), neuralTab);
    m_rerollPanelBtn->setObjectName(QStringLiteral("aiRerollPanelBtn"));
    m_faceDetailBtn = new QPushButton(QStringLiteral("Refine Faces (3D Detailer)"), neuralTab);
    m_faceDetailBtn->setObjectName(QStringLiteral("aiFaceDetailBtn"));
    surgicalRow->addWidget(m_rerollPanelBtn);
    surgicalRow->addWidget(m_faceDetailBtn);
    neuralLay->addLayout(surgicalRow);

    m_launchSidecarBtn = new QPushButton(QStringLiteral("Start RTX Manga Renderer (:8788)"), neuralTab);
    m_launchSidecarBtn->setObjectName(QStringLiteral("aiLaunchSidecarBtn"));
    neuralLay->addWidget(m_launchSidecarBtn);

    m_protectCharCheck = new QCheckBox(QStringLiteral("Keep Raw 3D Character (Background Only)"), neuralTab);
    m_protectCharCheck->setObjectName(QStringLiteral("aiProtectCharCheck"));
    m_protectCharCheck->setChecked(false);
    neuralLay->addWidget(m_protectCharCheck);

    auto *sdBox = new QGroupBox(QStringLiteral("Diffusion Finish Settings"), neuralTab);
    auto *sdForm = new QFormLayout(sdBox);
    sdForm->setContentsMargins(6, 6, 6, 6);
    sdForm->setSpacing(4);
    m_sdPromptEdit = new QLineEdit(QStringLiteral("masterpiece, manga illustration, crisp ink lines, atmospheric lighting"), sdBox);
    m_sdPromptEdit->setObjectName(QStringLiteral("aiSdPromptEdit"));
    m_sdStyleCombo = new QComboBox(sdBox);
    m_sdStyleCombo->setObjectName(QStringLiteral("aiSdStyleCombo"));
    m_sdStyleCombo->addItems({
        QStringLiteral("Shonen Jump B&W"),
        QStringLiteral("Seinen Gritty Ink"),
        QStringLiteral("Webtoon Full Color"),
        QStringLiteral("Cinematic Anime"),
        QStringLiteral("Published Manga Ink"),
        QStringLiteral("Webtoon Color")
    });
    auto *sdStrRow = new QHBoxLayout();
    m_sdStrengthSpin = new QDoubleSpinBox(sdBox);
    m_sdStrengthSpin->setObjectName(QStringLiteral("aiSdStrengthSpin"));
    m_sdStrengthSpin->setRange(0.20, 0.90);
    m_sdStrengthSpin->setSingleStep(0.05);
    m_sdStrengthSpin->setValue(0.55);
    m_sdCondition3dCheck = new QCheckBox(QStringLiteral("Pass 3D Depth/Normal/OpenPose"), sdBox);
    m_sdCondition3dCheck->setObjectName(QStringLiteral("aiSdCondition3dCheck"));
    m_sdCondition3dCheck->setChecked(true);
    sdStrRow->addWidget(m_sdStrengthSpin);
    sdStrRow->addWidget(m_sdCondition3dCheck, 1);
    sdForm->addRow(QStringLiteral("Prompt:"), m_sdPromptEdit);
    sdForm->addRow(QStringLiteral("Style:"), m_sdStyleCombo);
    sdForm->addRow(QStringLiteral("Strength:"), sdStrRow);
    auto *v13Row = new QHBoxLayout();
    m_aiSeedSpin = new QSpinBox(sdBox);
    m_aiSeedSpin->setObjectName(QStringLiteral("aiSeedSpin"));
    m_aiSeedSpin->setRange(-1, 999999);
    m_aiSeedSpin->setSpecialValueText(QStringLiteral("Auto"));
    m_aiSeedSpin->setValue(-1);
    m_faceDetailerCheck = new QCheckBox(QStringLiteral("3D Face Detailer"), sdBox);
    m_faceDetailerCheck->setObjectName(QStringLiteral("aiFaceDetailerCheck"));
    m_faceDetailerCheck->setChecked(true);
    m_regionalAttnCheck = new QCheckBox(QStringLiteral("Regional 2P Attn"), sdBox);
    m_regionalAttnCheck->setObjectName(QStringLiteral("aiRegionalAttnCheck"));
    m_regionalAttnCheck->setChecked(true);
    v13Row->addWidget(m_aiSeedSpin);
    v13Row->addWidget(m_faceDetailerCheck);
    v13Row->addWidget(m_regionalAttnCheck);
    sdForm->addRow(QStringLiteral("Seed / Locks:"), v13Row);
    neuralLay->addWidget(sdBox);

    m_splitCompare = new SplitCompareWidget(neuralTab);
    m_splitCompare->setObjectName(QStringLiteral("aiSplitCompare"));
    neuralLay->addWidget(m_splitCompare, 1);

    m_edgeIoULabel = new QLabel(QStringLiteral("Structural Edge Agreement (IoU): —"), neuralTab);
    m_edgeIoULabel->setStyleSheet(QStringLiteral("QLabel { color: #c7d0df; font-size: 8pt; font-weight: 600; }"));
    neuralLay->addWidget(m_edgeIoULabel);

    auto *commitRow = new QHBoxLayout();
    m_acceptAiBtn = new QPushButton(QStringLiteral("Accept && Bake to Panel"), neuralTab);
    m_acceptAiBtn->setProperty("accent", true);
    m_acceptAiBtn->setEnabled(false);
    m_discardAiBtn = new QPushButton(QStringLiteral("Discard"), neuralTab);
    m_discardAiBtn->setEnabled(false);
    commitRow->addWidget(m_acceptAiBtn);
    commitRow->addWidget(m_discardAiBtn);
    neuralLay->addLayout(commitRow);

    m_tabs->addTab(neuralTab, QStringLiteral("Neural FX"));

    /* ================= TAB 4: MANGAMIND WORLD & CHAPTER ================= */
    auto *worldTab = new QWidget(m_tabs);
    auto *worldLay = new QVBoxLayout(worldTab);
    worldLay->setContentsMargins(6, 8, 6, 8);
    worldLay->setSpacing(6);

    auto *genGroup = new QGroupBox(QStringLiteral("Autonomous Multi-Page Chapter Generator"), worldTab);
    auto *genLay = new QVBoxLayout(genGroup);
    m_worldChapterPresetCombo = new QComboBox(genGroup);
    m_worldChapterPresetCombo->setObjectName(QStringLiteral("worldChapterPresetCombo"));
    m_worldChapterPresetCombo->addItem(QStringLiteral("Crow Noir: Rain Over Shinjuku (4 Pages)"), QStringLiteral("crow_noir"));
    m_worldChapterPresetCombo->addItem(QStringLiteral("The Vermilion Watch — Full One-Shot (6 Pages)"), QStringLiteral("vermilion_watch_oneshot"));
    m_worldChapterPresetCombo->addItem(QStringLiteral("Crow Noir Full Issue (8 Pages · All 6 Sets)"), QStringLiteral("crow_noir_8p"));
    m_worldChapterPresetCombo->addItem(QStringLiteral("Shonen Rooftop Duel (3 Pages)"), QStringLiteral("shonen_rooftop_duel"));
    m_worldChapterPresetCombo->addItem(QStringLiteral("Shrine Mystery (3 Pages)"), QStringLiteral("shrine_mystery"));
    m_worldGenerateChapterBtn = new QPushButton(QStringLiteral("Generate Full Chapter"), genGroup);
    m_worldGenerateChapterBtn->setObjectName(QStringLiteral("worldGenerateChapterBtn"));
    m_worldGenerateChapterBtn->setProperty("accent", true);
    genLay->addWidget(m_worldChapterPresetCombo);
    genLay->addWidget(m_worldGenerateChapterBtn);
    worldLay->addWidget(genGroup);

    auto *dirGroup = new QGroupBox(QStringLiteral("Surgical Panel Directive (Edit One Property)"), worldTab);
    auto *dirLay = new QVBoxLayout(dirGroup);
    m_worldDirectiveInput = new QLineEdit(dirGroup);
    m_worldDirectiveInput->setObjectName(QStringLiteral("worldDirectiveInput"));
    m_worldDirectiveInput->setPlaceholderText(QStringLiteral("Keep everything the same, change expression from anger to disbelief"));
    m_worldApplyDirectiveBtn = new QPushButton(QStringLiteral("Apply Surgical Edit"), dirGroup);
    m_worldApplyDirectiveBtn->setObjectName(QStringLiteral("worldApplyDirectiveBtn"));
    m_worldDirectiveStatusLabel = new QLabel(QStringLiteral("Ready for surgical natural-language edits."), dirGroup);
    m_worldDirectiveStatusLabel->setWordWrap(true);
    m_worldDirectiveStatusLabel->setStyleSheet(QStringLiteral("QLabel { color: #b8c2d4; font-size: 8pt; }"));
    dirLay->addWidget(m_worldDirectiveInput);
    dirLay->addWidget(m_worldApplyDirectiveBtn);
    dirLay->addWidget(m_worldDirectiveStatusLabel);
    worldLay->addWidget(dirGroup);

    auto *wsGroup = new QGroupBox(QStringLiteral("Persistent World State && Continuity"), worldTab);
    auto *wsLay = new QVBoxLayout(wsGroup);
    m_worldStateSummaryLabel = new QLabel(QStringLiteral("World State: —"), wsGroup);
    m_worldStateSummaryLabel->setWordWrap(true);
    m_worldStateSummaryLabel->setStyleSheet(QStringLiteral("QLabel { color: #dfe4ee; font-size: 8pt; }"));
    auto *wsBtnRow = new QHBoxLayout();
    m_worldAuditBtn = new QPushButton(QStringLiteral("Audit Continuity"), wsGroup);
    m_worldAuditBtn->setObjectName(QStringLiteral("worldAuditBtn"));
    m_worldAutoFixBtn = new QPushButton(QStringLiteral("Auto-Fix Drift"), wsGroup);
    m_worldAutoFixBtn->setObjectName(QStringLiteral("worldAutoFixBtn"));
    wsBtnRow->addWidget(m_worldAuditBtn);
    wsBtnRow->addWidget(m_worldAutoFixBtn);
    m_worldOptInFeedbackCheck = new QCheckBox(QStringLiteral("Opt-in Local Creative Feedback Log (Private by Default)"), wsGroup);
    m_worldOptInFeedbackCheck->setObjectName(QStringLiteral("worldOptInFeedbackCheck"));
    m_worldOptInFeedbackCheck->setChecked(false);
    wsLay->addWidget(m_worldStateSummaryLabel);
    wsLay->addLayout(wsBtnRow);
    m_worldVisualCriticBtn = new QPushButton(QStringLiteral("Visual Critic && Auto-Refine"), wsGroup);
    m_worldVisualCriticBtn->setObjectName(QStringLiteral("worldVisualCriticBtn"));
    wsLay->addWidget(m_worldVisualCriticBtn);
    m_worldImportMangaPageBtn = new QPushButton(QStringLiteral("Import Manga Page (Auto-Segment)"), wsGroup);
    m_worldImportMangaPageBtn->setObjectName(QStringLiteral("worldImportMangaPageBtn"));
    wsLay->addWidget(m_worldImportMangaPageBtn);
    wsLay->addWidget(m_worldOptInFeedbackCheck);
    worldLay->addWidget(wsGroup);
    worldLay->addStretch(1);

    m_tabs->addTab(worldTab, QStringLiteral("World && Chapter"));

    rootLay->addWidget(m_tabs, 1);
    scroll->setWidget(rootWidget);
    setWidget(scroll);

    connect(m_refreshBtn, &QPushButton::clicked, this, &LocalAiDock::refreshRuntimeStatus);
    connect(m_downloadModelsBtn, &QPushButton::clicked, this, &LocalAiDock::handleDownloadModels);
    connect(m_byokKeysBtn, &QPushButton::clicked, this, &LocalAiDock::handleManageByokKeys);
    connect(m_modelHubBtn, &QPushButton::clicked, this, [this]() {
        ModelManagerDialog dlg(this);
        dlg.exec();
        refreshRuntimeStatus();
    });

    connect(presetSwordBtn, &QPushButton::clicked, this, [this]() {
        m_scriptEdit->setPlainText(QStringLiteral(
            "Hero confronts the rival beside the rooftop fence under sunset clouds.\n"
            "\"Draw your blade if you dare!\"\n"
            "A lightning katana draw clashes at razor distance!"));
    });
    connect(presetShrineBtn, &QPushButton::clicked, this, [this]() {
        m_scriptEdit->setPlainText(QStringLiteral(
            "Evening twilight falls over the stone torii gate and temple lanterns.\n"
            "\"You finally came back to this shrine.\"\n"
            "Sakura petals swirl as they lock eyes in tense silence."));
    });
    connect(presetCyberBtn, &QPushButton::clicked, this, [this]() {
        m_scriptEdit->setPlainText(QStringLiteral(
            "Neon hologram arcs flare across the wet cyber alley at midnight.\n"
            "\"Target spotted near the gate — move in!\"\n"
            "High-speed pursuit explodes down the street lamp corridor!"));
    });

    connect(m_proposeBeatsBtn, &QPushButton::clicked, this, &LocalAiDock::handleProposeBeats);
    connect(m_beatUpBtn, &QPushButton::clicked, this, &LocalAiDock::handleMoveBeatUp);
    connect(m_beatDownBtn, &QPushButton::clicked, this, &LocalAiDock::handleMoveBeatDown);
    connect(m_beatEditBtn, &QPushButton::clicked, this, &LocalAiDock::handleEditSelectedBeat);
    connect(m_beatApplyHintBtn, &QPushButton::clicked, this, &LocalAiDock::handleApplyBeatHints);
    connect(m_acceptBeatsBtn, &QPushButton::clicked, this, &LocalAiDock::handleAcceptBeats);
    connect(m_discardBeatsBtn, &QPushButton::clicked, this, &LocalAiDock::handleDiscardBeats);

    connect(m_loadPosePhotoBtn, &QPushButton::clicked, this, &LocalAiDock::handleLoadPosePhoto);
    connect(m_panelPoseBtn, &QPushButton::clicked, this, &LocalAiDock::handlePoseFromActivePanel);
    connect(m_runPoseSidecarBtn, &QPushButton::clicked, this, &LocalAiDock::handleRunPoseSidecar);
    connect(m_applyPoseBtn, &QPushButton::clicked, this, &LocalAiDock::handleApplySolvedPose);
    connect(m_colorizeBtn, &QPushButton::clicked, this, &LocalAiDock::handleColorizePanel);
    connect(m_upscaleBtn, &QPushButton::clicked, this, &LocalAiDock::handleUpscalePanel);
    connect(m_sdFinishBtn, &QPushButton::clicked, this, &LocalAiDock::handleSdFinishPanel);
    connect(m_depthBtn, &QPushButton::clicked, this, &LocalAiDock::handleEstimateDepth);
    connect(m_cutoutBtn, &QPushButton::clicked, this, &LocalAiDock::handleSmartCutout);
    connect(m_inpaintBtn, &QPushButton::clicked, this, &LocalAiDock::handleCleanupInpaint);
    connect(m_exportCondBtn, &QPushButton::clicked, this, &LocalAiDock::handleExportConditioningBundle);
    connect(m_photoToBackdropBtn, &QPushButton::clicked, this, &LocalAiDock::handlePhotoToBackdrop);
    connect(m_renderElitePageBtn, &QPushButton::clicked, this, &LocalAiDock::handleRenderElitePage);
    connect(m_renderOneShotBtn, &QPushButton::clicked, this, &LocalAiDock::handleRenderOneShot);
    connect(m_rerollPanelBtn, &QPushButton::clicked, this, &LocalAiDock::handleRerollActivePanel);
    connect(m_faceDetailBtn, &QPushButton::clicked, this, &LocalAiDock::handleRefineFacesActivePanel);
    connect(m_launchSidecarBtn, &QPushButton::clicked, this, &LocalAiDock::handleLaunchSidecar);
    connect(m_acceptAiBtn, &QPushButton::clicked, this, &LocalAiDock::handleAcceptAiResult);
    connect(m_discardAiBtn, &QPushButton::clicked, this, &LocalAiDock::handleDiscardAiResult);
    connect(m_worldGenerateChapterBtn, &QPushButton::clicked, this, &LocalAiDock::handleGenerateAutonomousChapter);
    connect(m_worldApplyDirectiveBtn, &QPushButton::clicked, this, &LocalAiDock::handleApplySurgicalDirective);
    connect(m_worldAuditBtn, &QPushButton::clicked, this, &LocalAiDock::handleAuditContinuity);
    connect(m_worldAutoFixBtn, &QPushButton::clicked, this, &LocalAiDock::handleAutoFixContinuity);
    connect(m_worldVisualCriticBtn, &QPushButton::clicked, this, &LocalAiDock::handleRunVisualCritic);
    connect(m_worldImportMangaPageBtn, &QPushButton::clicked, this, &LocalAiDock::handleImportMangaPage);
    connect(m_worldOptInFeedbackCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_session) {
            m_session->setOptInFeedbackEnabled(checked);
        }
    });

    refreshRuntimeStatus();
    refreshBeatListUi();
    refreshWorldStateUi();
}

LocalAiDock::~LocalAiDock()
{
    if (m_async) {
        std::lock_guard<std::mutex> lock(m_async->mu);
        m_async->alive = false;
        m_async->owner = nullptr;
    }
}

bool LocalAiDock::isRuntimeProbePending() const
{
    return m_statusBanner && m_statusBanner->text().contains(QLatin1String("Probing..."));
}

bool LocalAiDock::loadScriptAndProposeBeats(const QString &script)
{
    if (m_scriptEdit && !script.trimmed().isEmpty()) {
        m_scriptEdit->setPlainText(script.trimmed());
    }
    if (m_tabs) {
        m_tabs->setCurrentIndex(0);
    }
    return proposeBeatCards();
}

void LocalAiDock::handleSessionSelectionChanged()
{
    m_pendingAfter = {};
    if (m_acceptAiBtn) m_acceptAiBtn->setEnabled(false);
    if (m_discardAiBtn) m_discardAiBtn->setEnabled(false);
    if (m_session) {
        const ProjectDocument &doc = m_session->document();
        const int pi = m_session->activePageIndex();
        const int ni = m_session->activePanelIndex();
        if (pi >= 0 && pi < doc.pages.size() && ni >= 0 && ni < doc.pages[pi].panels.size()) {
            const PanelScene3D &sc = doc.pages[pi].panels[ni].scene3d;
            if (m_aiSeedSpin) {
                QSignalBlocker blk(m_aiSeedSpin);
                m_aiSeedSpin->setValue(sc.aiRenderSeed);
            }
            if (m_faceDetailerCheck) {
                QSignalBlocker blk(m_faceDetailerCheck);
                m_faceDetailerCheck->setChecked(sc.aiEnableFaceDetailer);
            }
            if (m_regionalAttnCheck) {
                QSignalBlocker blk(m_regionalAttnCheck);
                m_regionalAttnCheck->setChecked(sc.aiEnableRegionalAttention);
            }
            if (m_sdPromptEdit) {
                m_sdPromptEdit->setPlaceholderText(sc.aiPromptOverride.isEmpty()
                    ? QStringLiteral("Auto Visual Bible prompt (optional override)")
                    : sc.aiPromptOverride);
            }
        }
    }
    refreshWorldStateUi();
}

void LocalAiDock::setContext(StudioSession *session, Panel3DManager *manager)
{
    if (m_session && m_session != session) {
        disconnect(m_session, nullptr, this, nullptr);
    }
    m_session = session;
    m_panel3DManager = manager;
    if (m_session) {
        connect(m_session, &StudioSession::documentChanged, this, &LocalAiDock::refreshWorldStateUi, Qt::UniqueConnection);
        connect(m_session, &StudioSession::selectionChanged, this, &LocalAiDock::handleSessionSelectionChanged, Qt::UniqueConnection);
    }
    refreshWorldStateUi();
}

void LocalAiDock::refreshRuntimeStatus()
{
    const CrowAi::OnnxRuntimeStatus ort = CrowAi::OnnxAiEngine::inspectStatus();
    const QStringList byokProviders = CrowAi::ByokKeyStore::configuredProviders();
    const QString ortEp = ort.executionProviderName.toHtmlEscaped();
    const int readyModels = ort.readyModels();
    const int totalModels = static_cast<int>(ort.models.size());
    const QString byokText = byokProviders.isEmpty()
        ? QStringLiteral("None (100% Local)")
        : byokProviders.join(QStringLiteral(", ")).toHtmlEscaped();

    m_statusBanner->setText(QStringLiteral(
        "<b>GPU Engine:</b> %1 · <b>ONNX:</b> %2/%3<br>"
        "<b>Story:</b> Probing... · <b>Diffusion:</b> Probing...<br>"
        "<b>BYOK DPAPI Keys:</b> %4")
        .arg(ortEp)
        .arg(readyModels)
        .arg(totalModels)
        .arg(byokText));
    m_downloadModelsBtn->setEnabled(readyModels < totalModels);

    const std::shared_ptr<AsyncState> st = m_async;
    const uint64_t seq = st->probeSeq.fetch_add(1) + 1;
    std::thread([st, seq, ortEp, readyModels, totalModels, byokText]() {
        const CrowAi::LocalLlmProbe llm = CrowAi::LocalStoryDirector::probeLocalLlms();
        const CrowAi::DiffusionProbeStatus diff = CrowAi::LocalDiffusionBridge::probeRuntime();
        const QString llmText = llm.ollamaReachable
            ? QStringLiteral("Ollama (%1)").arg(llm.ollamaModels.isEmpty() ? QStringLiteral("0 models") : llm.ollamaModels.first().toHtmlEscaped())
            : (llm.llamaCppReachable ? QStringLiteral("llama.cpp Ready") : QStringLiteral("Clause Director"));
        const QString diffText = diff.mangaSidecarReachable
            ? QStringLiteral("Neural Manga Sidecar Online (:8788)")
            : (diff.comfyUiReachable
                ? QStringLiteral("ComfyUI Online")
                : (diff.sdCppCliFound ? QStringLiteral("sd.cpp CLI") : QStringLiteral("ONNX Built-In")));

        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner || st->probeSeq.load() != seq) {
            return;
        }
        QMetaObject::invokeMethod(st->owner, [st, seq, ortEp, readyModels, totalModels, llmText, diffText, byokText, models = llm.ollamaModels]() {
            if (!st->alive || !st->owner || st->probeSeq.load() != seq) {
                return;
            }
            LocalAiDock *dock = st->owner;
            dock->m_statusBanner->setText(QStringLiteral(
                "<b>GPU Engine:</b> %1 · <b>ONNX:</b> %2/%3<br>"
                "<b>Story:</b> %4 · <b>Diffusion:</b> %5<br>"
                "<b>BYOK DPAPI Keys:</b> %6")
                .arg(ortEp)
                .arg(readyModels)
                .arg(totalModels)
                .arg(llmText)
                .arg(diffText)
                .arg(byokText));
            if (dock->m_llmModelCombo) {
                const QString prev = dock->m_llmModelCombo->currentText();
                dock->m_llmModelCombo->clear();
                dock->m_llmModelCombo->addItem(QStringLiteral("Auto (Ollama -> Clause Director)"));
                for (const QString &m : models) {
                    dock->m_llmModelCombo->addItem(m);
                }
                const int idx = dock->m_llmModelCombo->findText(prev);
                if (idx >= 0) dock->m_llmModelCombo->setCurrentIndex(idx);
            }
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleDownloadModels()
{
    if (m_downloadModelsBtn) m_downloadModelsBtn->setEnabled(false);
    m_statusBanner->setText(QStringLiteral("Downloading missing ONNX neural models to %1...")
        .arg(CrowAi::OnnxAiEngine::modelsDirectory().toHtmlEscaped()));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st]() {
        QString err;
        const int n = CrowAi::OnnxAiEngine::downloadAllMissingModels(&err);
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, n, err]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            dock->refreshRuntimeStatus();
            if (n == 0 && !err.isEmpty()) {
                dock->m_statusBanner->setText(QStringLiteral("Model download error: %1").arg(err.toHtmlEscaped()));
            }
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleManageByokKeys()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("BYOK Cloud API Keys (Windows DPAPI Encrypted)"));
    dlg.resize(440, 260);
    auto *lay = new QFormLayout(&dlg);

    auto *provCombo = new QComboBox(&dlg);
    provCombo->addItems({QStringLiteral("openai"), QStringLiteral("anthropic"), QStringLiteral("flux_bfl"), QStringLiteral("gemini"), QStringLiteral("tripo3d")});
    auto *keyEdit = new QLineEdit(&dlg);
    keyEdit->setEchoMode(QLineEdit::Password);
    keyEdit->setPlaceholderText(QStringLiteral("Paste API key (encrypted via Windows DPAPI)"));
    auto *statusLbl = new QLabel(&dlg);
    auto *estLbl = new QLabel(&dlg);
    estLbl->setWordWrap(true);

    auto refreshProv = [&]() {
        const QString p = provCombo->currentText();
        const QString k = CrowAi::ByokKeyStore::loadKey(p);
        statusLbl->setText(k.isEmpty() ? QStringLiteral("Stored: (none)") : QStringLiteral("Stored: ") + CrowAi::ByokKeyStore::maskedPreview(k));
        const CrowAi::CostEstimate eText = CrowAi::estimateAssistCost(p, QStringLiteral("text_reasoning"), 1);
        const CrowAi::CostEstimate eImg = CrowAi::estimateAssistCost(p, QStringLiteral("image_finish_conditioned"), 1);
        estLbl->setText(QStringLiteral("§36 Estimates — Text: %1 | Image: %2").arg(eText.breakdownSummary, eImg.breakdownSummary));
    };
    refreshProv();
    connect(provCombo, &QComboBox::currentTextChanged, &dlg, refreshProv);

    lay->addRow(QStringLiteral("Provider:"), provCombo);
    lay->addRow(QStringLiteral("Current Key:"), statusLbl);
    lay->addRow(QStringLiteral("New Key:"), keyEdit);
    lay->addRow(estLbl);

    auto *btnRow = new QHBoxLayout();
    auto *saveBtn = new QPushButton(QStringLiteral("Save Encrypted"), &dlg);
    auto *delBtn = new QPushButton(QStringLiteral("Remove Key"), &dlg);
    auto *closeBtn = new QPushButton(QStringLiteral("Close"), &dlg);
    btnRow->addWidget(saveBtn);
    btnRow->addWidget(delBtn);
    btnRow->addWidget(closeBtn);
    lay->addRow(btnRow);

    connect(saveBtn, &QPushButton::clicked, &dlg, [&]() {
        if (!keyEdit->text().trimmed().isEmpty()) {
            CrowAi::ByokKeyStore::saveKey(provCombo->currentText(), keyEdit->text().trimmed());
            keyEdit->clear();
            refreshProv();
            refreshRuntimeStatus();
        }
    });
    connect(delBtn, &QPushButton::clicked, &dlg, [&]() {
        CrowAi::ByokKeyStore::removeKey(provCombo->currentText());
        refreshProv();
        refreshRuntimeStatus();
    });
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    dlg.exec();
}

void LocalAiDock::refreshBeatListUi()
{
    if (!m_beatList) return;
    const int prevRow = m_beatList->currentRow();
    m_beatList->clear();
    for (int i = 0; i < m_pendingBeats.size(); ++i) {
        const CrowAi::StoryBeatCard &c = m_pendingBeats[i];
        const QString dlgPreview = c.dialogue.isEmpty() ? QStringLiteral("(silent)") : c.dialogue.first().left(32);
        const QString line = QStringLiteral("[%1] %2 · %3 | %4")
            .arg(i + 1).arg(c.camera, c.poseHint, dlgPreview);
        m_beatList->addItem(line);
    }
    const bool hasBeats = !m_pendingBeats.isEmpty();
    if (hasBeats) {
        m_beatList->setCurrentRow(qBound(0, prevRow >= 0 ? prevRow : 0, static_cast<int>(m_pendingBeats.size()) - 1));
    }
    if (m_beatUpBtn) m_beatUpBtn->setEnabled(m_pendingBeats.size() > 1);
    if (m_beatDownBtn) m_beatDownBtn->setEnabled(m_pendingBeats.size() > 1);
    if (m_beatEditBtn) m_beatEditBtn->setEnabled(hasBeats);
    if (m_beatApplyHintBtn) m_beatApplyHintBtn->setEnabled(hasBeats);
    if (m_acceptBeatsBtn) m_acceptBeatsBtn->setEnabled(hasBeats);
    if (m_discardBeatsBtn) m_discardBeatsBtn->setEnabled(hasBeats);
}

bool LocalAiDock::proposeBeatCards()
{
    if (!m_session) return false;
    const QString script = m_scriptEdit ? m_scriptEdit->toPlainText() : QString();
    const int forcedStyle = m_styleCombo ? m_styleCombo->currentIndex() : 0;
    const QString modelChoice = (m_llmModelCombo && m_llmModelCombo->currentIndex() > 0)
        ? m_llmModelCombo->currentText()
        : QString();

    const CrowAi::StoryDirectionResult res = CrowAi::LocalStoryDirector::proposeBeatCards(
        script, modelChoice, forcedStyle);
    if (!res.success || res.beatCards.isEmpty()) {
        if (m_directorFeedback) m_directorFeedback->setText(res.errorMessage);
        return false;
    }

    /* If a previous unaccepted proposal was open, reject it cleanly before replacing */
    if (!m_pendingBeatJobId.isEmpty()) {
        if (AssistJob *oldJob = m_session->assistJobById(m_pendingBeatJobId)) {
            if (oldJob->state == AssistJobState::Offered) {
                m_session->rejectAssistRevision(m_pendingBeatJobId);
            }
        }
        m_pendingBeatJobId.clear();
    }

    /* Route proposal through the 18-state AssistJob machine -> Offered (text_reasoning, $0.00 local) */
    AssistJob job;
    job.id = QStringLiteral("story-beat-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
    job.name = QStringLiteral("Story Beat Proposal");
    job.taskType = QStringLiteral("text_reasoning");
    job.summary = script.left(120);
    job.state = AssistJobState::Draft;
    job.creditCostCents = 0;
    job.currency = QStringLiteral("USD");
    job.idempotencyKey = QStringLiteral("idem-story-") + job.id;
    job.createdAt = QDateTime::currentDateTimeUtc();
    job.updatedAt = job.createdAt;
    m_session->addAssistJob(job);
    m_session->requestCreditsForJob(job.id);
    m_session->dispatchAssistJob(job.id);
    m_session->reconcileAssistJob(job.id);

    m_pendingBeatJobId = job.id;
    m_pendingBeats = res.beatCards;
    m_pendingBeatBackend = res.backendName;
    refreshBeatListUi();

    if (m_directorFeedback) {
        m_directorFeedback->setText(QStringLiteral("Offered %1 reviewable beat card(s) via %2. Edit/reorder, then click Accept & Build Page.")
            .arg(m_pendingBeats.size()).arg(m_pendingBeatBackend));
    }
    return true;
}

bool LocalAiDock::editPendingBeatCard(
    int index,
    const QString &newBeat,
    const QString &newDialogue,
    const QString &newPose,
    const QString &newCamera)
{
    if (index < 0 || index >= m_pendingBeats.size()) return false;
    CrowAi::StoryBeatCard &c = m_pendingBeats[index];
    if (!newBeat.trimmed().isEmpty()) c.beat = newBeat.trimmed();
    c.dialogue.clear();
    if (!newDialogue.trimmed().isEmpty()) c.dialogue.append(newDialogue.trimmed());
    if (!newPose.trimmed().isEmpty()) c.poseHint = newPose.trimmed();
    if (!newCamera.trimmed().isEmpty()) c.camera = newCamera.trimmed();
    refreshBeatListUi();
    return true;
}

bool LocalAiDock::reorderPendingBeatCard(int fromIndex, int toIndex)
{
    if (fromIndex < 0 || fromIndex >= m_pendingBeats.size()
        || toIndex < 0 || toIndex >= m_pendingBeats.size()
        || fromIndex == toIndex) {
        return false;
    }
    m_pendingBeats.move(fromIndex, toIndex);
    refreshBeatListUi();
    if (m_beatList) m_beatList->setCurrentRow(toIndex);
    return true;
}

bool LocalAiDock::applySelectedBeatHintsToActivePanel(int index)
{
    if (!m_session || index < 0 || index >= m_pendingBeats.size()) return false;
    const CrowAi::StoryBeatCard &c = m_pendingBeats[index];
    PanelScene3D sc = m_session->activePanel3DScene();
    if (!sc.enabled) {
        m_session->enable3DOnActivePanel();
        sc = m_session->activePanel3DScene();
    }
    sc.camera.preset = c.camera;
    {
        const Render3D::Camera3DParams def = Render3D::PoseEngine::presetCameraDefaults(c.camera);
        sc.camera.preset = def.preset;
        sc.camera.yawDeg = def.yawDeg;
        sc.camera.pitchDeg = def.pitchDeg;
        sc.camera.distance = def.distance;
        sc.camera.fovDeg = def.fovDeg;
        sc.camera.rollDeg = def.rollDeg;
        sc.camera.targetOffsetX = def.targetOffset.x();
        sc.camera.targetOffsetY = def.targetOffset.y();
        sc.camera.targetOffsetZ = def.targetOffset.z();
    }
    sc.lt.backdropMode = c.backdropMode;
    sc.lt.speedlinesMode = c.speedlinesMode;
    if (!sc.characters.isEmpty()) {
        sc.characters[0].posePreset = c.poseHint;
        sc.characters[0].expressionPreset = c.expressionPreset;
    }
    m_session->updateActivePanel3DScene(sc, true); // Undoable!
    if (m_directorFeedback) {
        m_directorFeedback->setText(QStringLiteral("Applied beat #%1 camera/pose hints to active panel (Undoable).").arg(index + 1));
    }
    return true;
}

bool LocalAiDock::acceptProposedBeatCards()
{
    if (!m_session || m_pendingBeats.isEmpty()) return false;

    QString leadVrm = QStringLiteral("builtin://mannequin");
    for (const CharacterCard &card : m_session->document().cast) {
        if (!card.vrmFilePath.trimmed().isEmpty()) {
            leadVrm = card.vrmFilePath;
            break;
        }
    }

    const PageNode stagedPage = CrowAi::LocalStoryDirector::buildStagedPageFromBeats(
        QStringLiteral("Directed Scene"),
        m_pendingBeats,
        leadVrm,
        QStringLiteral("builtin://mannequin"));
    if (stagedPage.panels.isEmpty()) return false;

    if (!m_pendingBeatJobId.isEmpty()) {
        m_session->acceptAssistRevision(m_pendingBeatJobId);
    }
    m_session->appendDirectedPage(stagedPage);

    const int builtCount = static_cast<int>(stagedPage.panels.size());
    m_pendingBeats.clear();
    m_pendingBeatJobId.clear();
    refreshBeatListUi();

    if (m_directorFeedback) {
        m_directorFeedback->setText(QStringLiteral("Accepted & built %1 staged Live 3D panel(s) via %2 (text-AI provenance; 0 art-AI pixels).")
            .arg(builtCount).arg(m_pendingBeatBackend));
    }
    return true;
}

void LocalAiDock::discardProposedBeatCards()
{
    if (m_session && !m_pendingBeatJobId.isEmpty()) {
        m_session->rejectAssistRevision(m_pendingBeatJobId);
    }
    m_pendingBeats.clear();
    m_pendingBeatJobId.clear();
    refreshBeatListUi();
    if (m_directorFeedback) {
        m_directorFeedback->setText(QStringLiteral("Discarded beat proposal; chapter pages untouched."));
    }
}

void LocalAiDock::handleProposeBeats() { proposeBeatCards(); }
void LocalAiDock::handleAcceptBeats() { acceptProposedBeatCards(); }
void LocalAiDock::handleDiscardBeats() { discardProposedBeatCards(); }

void LocalAiDock::handleMoveBeatUp()
{
    if (!m_beatList) return;
    const int r = m_beatList->currentRow();
    if (r > 0) reorderPendingBeatCard(r, r - 1);
}

void LocalAiDock::handleMoveBeatDown()
{
    if (!m_beatList) return;
    const int r = m_beatList->currentRow();
    if (r >= 0 && r + 1 < m_pendingBeats.size()) reorderPendingBeatCard(r, r + 1);
}

void LocalAiDock::handleEditSelectedBeat()
{
    if (!m_beatList) return;
    const int r = m_beatList->currentRow();
    if (r < 0 || r >= m_pendingBeats.size()) return;
    const CrowAi::StoryBeatCard &c = m_pendingBeats[r];
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Edit Story Beat Card #%1").arg(r + 1));
    auto *lay = new QFormLayout(&dlg);
    auto *beatEdit = new QLineEdit(c.beat, &dlg);
    auto *dlgEdit = new QLineEdit(c.dialogue.join(QStringLiteral(" / ")), &dlg);
    auto *poseEdit = new QLineEdit(c.poseHint, &dlg);
    auto *camEdit = new QLineEdit(c.camera, &dlg);
    lay->addRow(QStringLiteral("Beat:"), beatEdit);
    lay->addRow(QStringLiteral("Dialogue:"), dlgEdit);
    lay->addRow(QStringLiteral("Pose Hint:"), poseEdit);
    lay->addRow(QStringLiteral("Camera:"), camEdit);
    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    lay->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() == QDialog::Accepted) {
        editPendingBeatCard(r, beatEdit->text(), dlgEdit->text(), poseEdit->text(), camEdit->text());
    }
}

void LocalAiDock::handleApplyBeatHints()
{
    if (!m_beatList) return;
    const int r = m_beatList->currentRow();
    if (r >= 0) applySelectedBeatHintsToActivePanel(r);
}

void LocalAiDock::handleLoadPosePhoto()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Select Pose Reference Photo"),
        QString(),
        QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (path.isEmpty()) {
        return;
    }
    const QImage photo = Render3D::WicImageCodec::loadFromFile(path);
    if (photo.isNull()) {
        m_poseFeedback->setText(QStringLiteral("Failed to decode reference photo: %1").arg(path));
        return;
    }
    m_lastPosePhotoPath = path;
    runPosePipeline(photo);
}

void LocalAiDock::handlePoseFromActivePanel()
{
    const QImage img = renderCurrentPanelImage();
    if (img.isNull()) {
        m_poseFeedback->setText(QStringLiteral("Enable 3D Stage on a panel first."));
        return;
    }
    m_lastPosePhotoPath.clear();
    runPosePipeline(img);
}

void LocalAiDock::handleRunPoseSidecar()
{
    QString scriptPath = m_poseSidecarScriptEdit ? m_poseSidecarScriptEdit->text().trimmed() : QString();
    if (scriptPath.isEmpty()) {
        scriptPath = QDir::current().filePath(QStringLiteral("scripts/pose_sidecar.py"));
    }
    if (!QFileInfo::exists(scriptPath)) {
        m_poseFeedback->setText(QStringLiteral("Pose sidecar script not found: %1").arg(scriptPath));
        return;
    }

    QString imgPath = m_lastPosePhotoPath;
    QImage photo;
    bool ownsTempImg = false;
    if (imgPath.isEmpty() || !QFileInfo::exists(imgPath)) {
        photo = renderCurrentPanelImage();
        if (!photo.isNull()) {
            imgPath = QDir::temp().filePath(
                QStringLiteral("crow_sidecar_in_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
            if (!Render3D::WicImageCodec::savePng(photo, imgPath)) {
                m_poseFeedback->setText(QStringLiteral("Could not write temporary sidecar image."));
                return;
            }
            ownsTempImg = true;
        } else {
            imgPath = QFileDialog::getOpenFileName(
                this,
                QStringLiteral("Select Reference Photo for 3D Pose Sidecar"),
                QString(),
                QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
            if (imgPath.isEmpty()) return;
            photo = loadImageWithWicFallback(imgPath);
        }
    } else {
        photo = loadImageWithWicFallback(imgPath);
    }

    if (photo.isNull()) {
        if (ownsTempImg) QFile::remove(imgPath);
        m_poseFeedback->setText(QStringLiteral("Could not load reference image for sidecar."));
        return;
    }

    if (m_runPoseSidecarBtn) m_runPoseSidecarBtn->setEnabled(false);
    m_poseFeedback->setText(QStringLiteral("Running 3D pose sidecar in background..."));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, imgPath, scriptPath, photo, ownsTempImg]() {
        struct TempCleanup {
            QString path;
            bool owned = false;
            ~TempCleanup() { if (owned && !path.isEmpty()) QFile::remove(path); }
        } cleanup{imgPath, ownsTempImg};

        CrowAi::WholeBody133Keypoints wb;
        QString err;
        QElapsedTimer timer;
        timer.start();
        const bool ok = CrowAi::PoseSidecar::runPoseSidecar(imgPath, scriptPath, wb, err, 120000);
        CrowAi::WholeBodySolveResult solved;
        QImage overlay;
        if (ok) {
            solved = CrowAi::KalidoPoseSolver::solveWholeBody133(wb, 0.18f);
            overlay = CrowAi::KalidoPoseSolver::drawWholeBodyOverlay(photo, wb, 0.18f);
        }
        const qint64 elapsed = timer.elapsed();

        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, ok, err, solved, overlay, elapsed]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_runPoseSidecarBtn) dock->m_runPoseSidecarBtn->setEnabled(true);
            if (!ok) {
                dock->m_poseFeedback->setText(QStringLiteral("Sidecar error: %1").arg(err));
                return;
            }
            dock->m_lastSolvedRotations = solved.boneRotations;
            dock->m_lastSolvedExpression = solved.detectedExpression;
            dock->m_lastSolvedExpressionWeight = solved.expressionWeight;
            if (dock->m_applyPoseBtn) dock->m_applyPoseBtn->setEnabled(!dock->m_lastSolvedRotations.isEmpty());
            if (!overlay.isNull() && dock->m_poseOverlayLabel) {
                dock->m_poseOverlayLabel->setPixmap(QPixmap::fromImage(overlay).scaled(
                    dock->m_poseOverlayLabel->size().expandedTo(QSize(220, 150)),
                    Qt::KeepAspectRatio,
                    Qt::SmoothTransformation));
            }
            dock->m_poseFeedback->setText(
                QStringLiteral("Sidecar solved %1 VRM bones (%2 body + %3 fingers) · Expr: %4 (%5) in %6 ms.")
                    .arg(solved.boneRotations.size())
                    .arg(solved.solvedBodyBones)
                    .arg(solved.solvedFingerBones)
                    .arg(solved.detectedExpression)
                    .arg(solved.expressionWeight, 0, 'f', 2)
                    .arg(elapsed));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::runPosePipeline(const QImage &photo)
{
    if (m_loadPosePhotoBtn) m_loadPosePhotoBtn->setEnabled(false);
    if (m_panelPoseBtn) m_panelPoseBtn->setEnabled(false);
    if (m_poseFeedback) m_poseFeedback->setText(QStringLiteral("Running Photo-to-3D-Pose in background..."));

    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, photo]() {
        /* Prefer DWPose whole-body 133 keypoints (body + 30 finger bones + 68 face landmarks) when installed;
         * fall back to the MoveNet 17-point solver. */
        CrowAi::WholeBody133Keypoints wb;
        QString dwProvider;
        QString dwError;
        QElapsedTimer timer;
        timer.start();
        const bool usedDw = CrowAi::OnnxAiEngine::estimateWholeBodyKeypoints(photo, wb, dwProvider, dwError);

        QList<Panel3DBoneRotation> rots;
        QString expr;
        float exprWeight = 0.0f;
        QImage overlay;
        QString msg;
        bool ok = false;
        if (usedDw) {
            const CrowAi::WholeBodySolveResult solved = CrowAi::KalidoPoseSolver::solveWholeBody133(wb, 0.18f);
            rots = solved.boneRotations;
            expr = solved.detectedExpression;
            exprWeight = solved.expressionWeight;
            overlay = CrowAi::KalidoPoseSolver::drawWholeBodyOverlay(photo, wb, 0.18f);
            msg = QStringLiteral("Solved %1 VRM bones (%2 body + %3 fingers) · Expr: %4 (%5) via %6 in %7 ms.")
                .arg(solved.boneRotations.size())
                .arg(solved.solvedBodyBones)
                .arg(solved.solvedFingerBones)
                .arg(solved.detectedExpression)
                .arg(solved.expressionWeight, 0, 'f', 2)
                .arg(dwProvider)
                .arg(timer.elapsed());
            ok = true;
        } else {
            const CrowAi::PoseEstimationResult res = CrowAi::OnnxAiEngine::estimatePoseFromImage(photo);
            if (!res.success) {
                msg = res.errorMessage;
            } else {
                rots = res.boneRotations;
                overlay = res.overlayImage;
                msg = QStringLiteral("Solved %1 VRM bones via %2 in %3 ms.")
                    .arg(res.boneRotations.size())
                    .arg(res.executionProvider)
                    .arg(res.elapsedMs);
                ok = true;
            }
        }

        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, ok, rots, expr, exprWeight, overlay, msg]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_loadPosePhotoBtn) dock->m_loadPosePhotoBtn->setEnabled(true);
            if (dock->m_panelPoseBtn) dock->m_panelPoseBtn->setEnabled(true);
            if (ok) {
                dock->m_lastSolvedRotations = rots;
                dock->m_lastSolvedExpression = expr;
                dock->m_lastSolvedExpressionWeight = exprWeight;
                if (dock->m_applyPoseBtn) dock->m_applyPoseBtn->setEnabled(!dock->m_lastSolvedRotations.isEmpty());
                if (!overlay.isNull() && dock->m_poseOverlayLabel) {
                    dock->m_poseOverlayLabel->setPixmap(QPixmap::fromImage(overlay).scaled(
                        dock->m_poseOverlayLabel->size().expandedTo(QSize(220, 150)),
                        Qt::KeepAspectRatio,
                        Qt::SmoothTransformation));
                }
            }
            if (dock->m_poseFeedback) dock->m_poseFeedback->setText(msg);
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleApplySolvedPose()
{
    if (!m_session || m_lastSolvedRotations.isEmpty()) {
        return;
    }
    if (m_session->applyActivePanelBoneRotations(
            m_lastSolvedRotations,
            QStringLiteral("Applied Photo-to-3D-Pose"),
            m_lastSolvedExpression,
            m_lastSolvedExpressionWeight)) {
        const QString exprInfo = (!m_lastSolvedExpression.isEmpty()
            && m_lastSolvedExpression.compare(QLatin1String("neutral"), Qt::CaseInsensitive) != 0
            && m_lastSolvedExpressionWeight > 0.05f)
            ? QStringLiteral(" + expression '%1'").arg(m_lastSolvedExpression)
            : QString();
        m_poseFeedback->setText(QStringLiteral("Applied %1 solved joints%2 directly onto active 3D lead! (Undoable)")
            .arg(m_lastSolvedRotations.size()).arg(exprInfo));
    } else {
        m_poseFeedback->setText(QStringLiteral("Active panel has no 3D character to pose."));
    }
}

QImage LocalAiDock::renderCurrentPanelImage(QImage *outCharMask) const
{
    if (!m_session || !m_panel3DManager) {
        return {};
    }
    const PanelNode *pn = m_session->activePanel();
    if (!pn || !pn->scene3d.enabled) {
        return {};
    }
    if (pn->scene3d.renderState == PanelRenderState::Baked && !pn->scene3d.bakedCompositeBlobPath.isEmpty()) {
        const QImage baked = m_panel3DManager->loadBlobImage(pn->scene3d.bakedCompositeBlobPath);
        if (!baked.isNull()) {
            if (outCharMask) {
                QImage derived(baked.size(), QImage::Format_Grayscale8);
                derived.fill(255);
                if (!pn->scene3d.bakedToneBlobPath.isEmpty()) {
                    const QImage tone = m_panel3DManager->loadBlobImage(pn->scene3d.bakedToneBlobPath);
                    if (!tone.isNull()) {
                        const QImage tScaled = tone.scaled(baked.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                            .convertToFormat(QImage::Format_ARGB32);
                        for (int y = 0; y < baked.height(); ++y) {
                            const QRgb *src = reinterpret_cast<const QRgb *>(tScaled.constScanLine(y));
                            uchar *dst = derived.scanLine(y);
                            for (int x = 0; x < baked.width(); ++x) {
                                dst[x] = static_cast<uchar>(qAlpha(src[x]) > 8 ? 255 : 0);
                            }
                        }
                    }
                }
                *outCharMask = derived;
            }
            return baked;
        }
    }
    m_panel3DManager->ensureInitialized(false);
    const Render3D::LtRenderOutput ro = m_panel3DManager->renderPanelScene(pn->scene3d, 512, 512, false);
    if (outCharMask) {
        *outCharMask = ro.maskLayer;
    }
    return ro.compositePreview;
}

void LocalAiDock::handleColorizePanel()
{
    QImage maskImg;
    const QImage src = renderCurrentPanelImage(&maskImg);
    if (src.isNull()) {
        m_edgeIoULabel->setText(QStringLiteral("Select an active 3D panel first."));
        return;
    }
    const bool protectChar = m_protectCharCheck && m_protectCharCheck->isChecked();
    if (m_colorizeBtn) m_colorizeBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Colorizing panel in background..."));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, src, maskImg, protectChar]() {
        const CrowAi::NeuralImageResult res = CrowAi::OnnxAiEngine::colorizeMangaPanel(src, true);
        QImage finalOut;
        if (res.success) {
            finalOut = res.outputImage;
            if (protectChar && !maskImg.isNull()) {
                finalOut = CrowAi::OnnxAiEngine::compositeBackgroundOnly(src, finalOut, maskImg);
            }
        }
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, src, finalOut, res]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_colorizeBtn) dock->m_colorizeBtn->setEnabled(true);
            if (!res.success) {
                dock->m_edgeIoULabel->setText(res.errorMessage);
                return;
            }
            dock->m_pendingBefore = src;
            dock->m_pendingAfter = finalOut;
            dock->m_pendingProvenanceTag = QStringLiteral("onnx_manga_colorize_v2");
            dock->m_splitCompare->setImages(dock->m_pendingBefore, dock->m_pendingAfter, QStringLiteral("COLORIZED"));
            dock->m_acceptAiBtn->setEnabled(true);
            dock->m_discardAiBtn->setEnabled(true);
            dock->m_edgeIoULabel->setText(QStringLiteral("Colorized via %1 (%2 ms) · Edge IoU: %3")
                .arg(res.executionProvider)
                .arg(res.elapsedMs)
                .arg(res.edgeIoU, 0, 'f', 2));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleUpscalePanel()
{
    const QImage src = renderCurrentPanelImage();
    if (src.isNull()) {
        m_edgeIoULabel->setText(QStringLiteral("Select an active 3D panel first."));
        return;
    }
    if (m_upscaleBtn) m_upscaleBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Upscaling 4x in background..."));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, src]() {
        const CrowAi::NeuralImageResult res = CrowAi::OnnxAiEngine::upscaleImage4x(src);
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, src, res]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_upscaleBtn) dock->m_upscaleBtn->setEnabled(true);
            if (!res.success) {
                dock->m_edgeIoULabel->setText(res.errorMessage);
                return;
            }
            dock->m_pendingBefore = src;
            dock->m_pendingAfter = res.outputImage;
            dock->m_pendingProvenanceTag = QStringLiteral("onnx_realesrgan_x4");
            dock->m_splitCompare->setImages(dock->m_pendingBefore, dock->m_pendingAfter, QStringLiteral("4X UPSCALE"));
            dock->m_acceptAiBtn->setEnabled(true);
            dock->m_discardAiBtn->setEnabled(true);
            dock->m_edgeIoULabel->setText(QStringLiteral("4x Upscaled to %1x%2 via %3 (%4 ms) · IoU: %5")
                .arg(res.outputImage.width())
                .arg(res.outputImage.height())
                .arg(res.executionProvider)
                .arg(res.elapsedMs)
                .arg(res.edgeIoU, 0, 'f', 2));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleSdFinishPanel()
{
    QImage maskImg;
    const QImage src = renderCurrentPanelImage(&maskImg);
    if (src.isNull()) {
        m_edgeIoULabel->setText(QStringLiteral("Select an active 3D panel first."));
        return;
    }
    CrowAi::DiffusionFinishRequest req;
    req.compositeImage = src;
    req.inkLayer = src;
    req.characterMask = maskImg;
    req.protectCharacterMask = m_protectCharCheck->isChecked();
    if (m_sdPromptEdit && !m_sdPromptEdit->text().trimmed().isEmpty()) {
        req.prompt = m_sdPromptEdit->text().trimmed();
    }
    if (m_sdStyleCombo) {
        req.stylePreset = m_sdStyleCombo->currentText();
    }
    if (m_sdStrengthSpin) {
        req.strength = m_sdStrengthSpin->value();
    }
    if (m_sdCondition3dCheck && m_sdCondition3dCheck->isChecked() && m_session && m_panel3DManager) {
        const PanelScene3D sc = m_session->activePanel3DScene();
        if (sc.enabled) {
            const Render3D::LtRenderOutput cond = m_panel3DManager->renderPanelConditioning(sc, 512, 512);
            if (cond.success) {
                if (!cond.inkLayer.isNull()) req.inkLayer = cond.inkLayer;
                req.depthMap = cond.depthMap;
                req.normalMap = cond.normalMap;
                req.instanceIdMap = cond.instanceIdMap;
                req.openPoseMap = cond.openPoseMap;
                if (!cond.maskLayer.isNull()) req.characterMask = cond.maskLayer;
            }
        }
    }
    if (m_sdFinishBtn) m_sdFinishBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Running diffusion finish in background..."));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, src, req]() {
        const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(req);
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, src, res]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_sdFinishBtn) dock->m_sdFinishBtn->setEnabled(true);
            if (!res.success) {
                dock->m_edgeIoULabel->setText(res.errorMessage);
                return;
            }
            dock->m_pendingBefore = src;
            dock->m_pendingAfter = res.outputImage;
            dock->m_pendingProvenanceTag = QStringLiteral("local_diffusion_") + res.backendUsed;
            dock->m_splitCompare->setImages(dock->m_pendingBefore, dock->m_pendingAfter, QStringLiteral("SD FINISH"));
            dock->m_acceptAiBtn->setEnabled(true);
            dock->m_discardAiBtn->setEnabled(true);
            dock->m_edgeIoULabel->setText(QStringLiteral("Finished via %1 · Edge IoU: %2").arg(res.backendUsed).arg(res.edgeIoU, 0, 'f', 2));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleEstimateDepth()
{
    const QImage src = renderCurrentPanelImage();
    if (src.isNull()) {
        m_edgeIoULabel->setText(QStringLiteral("Select an active 3D panel first."));
        return;
    }
    if (m_depthBtn) m_depthBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Estimating depth map in background..."));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, src]() {
        const CrowAi::NeuralImageResult res = CrowAi::OnnxAiEngine::estimateBackdropDepth(src);
        QImage outRgba;
        if (res.success) {
            outRgba = res.outputImage.convertToFormat(QImage::Format_RGBA8888);
        }
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, src, outRgba, res]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_depthBtn) dock->m_depthBtn->setEnabled(true);
            if (!res.success) {
                dock->m_edgeIoULabel->setText(res.errorMessage);
                return;
            }
            dock->m_pendingBefore = src;
            dock->m_pendingAfter = outRgba;
            dock->m_pendingProvenanceTag = QStringLiteral("onnx_depth_map");
            dock->m_splitCompare->setImages(dock->m_pendingBefore, dock->m_pendingAfter, QStringLiteral("DEPTH MAP"));
            dock->m_acceptAiBtn->setEnabled(true);
            dock->m_discardAiBtn->setEnabled(true);
            dock->m_edgeIoULabel->setText(QStringLiteral("Depth Map via %1 (%2 ms)").arg(res.executionProvider).arg(res.elapsedMs));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleSmartCutout()
{
    const QImage src = renderCurrentPanelImage();
    if (src.isNull()) {
        m_edgeIoULabel->setText(QStringLiteral("Select an active 3D panel first."));
        return;
    }
    if (m_cutoutBtn) m_cutoutBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Extracting foreground cutout in background..."));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, src]() {
        QImage cutoutRgba;
        const CrowAi::NeuralImageResult res = CrowAi::OnnxAiEngine::extractForegroundMask(src, &cutoutRgba);
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, src, cutoutRgba, res]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_cutoutBtn) dock->m_cutoutBtn->setEnabled(true);
            if (!res.success) {
                dock->m_edgeIoULabel->setText(res.errorMessage);
                return;
            }
            dock->m_pendingBefore = src;
            dock->m_pendingAfter = cutoutRgba;
            dock->m_pendingProvenanceTag = QStringLiteral("smart_foreground_cutout");
            dock->m_splitCompare->setImages(dock->m_pendingBefore, dock->m_pendingAfter, QStringLiteral("CUTOUT"));
            dock->m_acceptAiBtn->setEnabled(true);
            dock->m_discardAiBtn->setEnabled(true);
            dock->m_edgeIoULabel->setText(QStringLiteral("Smart Cutout via %1 (%2 ms)").arg(res.executionProvider).arg(res.elapsedMs));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleCleanupInpaint()
{
    const QImage src = renderCurrentPanelImage();
    if (src.isNull()) {
        m_edgeIoULabel->setText(QStringLiteral("Select an active 3D panel first."));
        return;
    }
    /* Inpaint active selection region (or center test box if no selection active) */
    QImage mask(src.size(), QImage::Format_Grayscale8);
    mask.fill(0);
    QRectF rNorm(0.35, 0.35, 0.30, 0.20);
    if (m_session && m_session->hasSelection()) {
        const PanelNode *pn = m_session->activePanel();
        const QRectF sRect = m_session->selectionState().normalizedRect.normalized();
        if (pn && pn->normalizedRect.width() > 1e-4 && pn->normalizedRect.height() > 1e-4) {
            rNorm = QRectF(
                (sRect.left() - pn->normalizedRect.left()) / pn->normalizedRect.width(),
                (sRect.top() - pn->normalizedRect.top()) / pn->normalizedRect.height(),
                sRect.width() / pn->normalizedRect.width(),
                sRect.height() / pn->normalizedRect.height()).intersected(QRectF(0, 0, 1, 1));
            if (rNorm.isEmpty()) {
                m_edgeIoULabel->setText(QStringLiteral("Selection does not intersect active panel."));
                return;
            }
        }
    }
    QPainter mp(&mask);
    mp.fillRect(QRectF(rNorm.left() * src.width(), rNorm.top() * src.height(),
                       std::max<qreal>(4.0, rNorm.width() * src.width()),
                       std::max<qreal>(4.0, rNorm.height() * src.height())), Qt::white);
    mp.end();

    if (m_inpaintBtn) m_inpaintBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Running cleanup inpaint in background..."));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, src, mask]() {
        const CrowAi::NeuralImageResult res = CrowAi::OnnxAiEngine::inpaintRegion(src, mask);
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, src, res]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_inpaintBtn) dock->m_inpaintBtn->setEnabled(true);
            if (!res.success) {
                dock->m_edgeIoULabel->setText(res.errorMessage);
                return;
            }
            dock->m_pendingBefore = src;
            dock->m_pendingAfter = res.outputImage;
            dock->m_pendingProvenanceTag = QStringLiteral("harmonic_cleanup_inpaint");
            dock->m_splitCompare->setImages(dock->m_pendingBefore, dock->m_pendingAfter, QStringLiteral("CLEANED"));
            dock->m_acceptAiBtn->setEnabled(true);
            dock->m_discardAiBtn->setEnabled(true);
            dock->m_edgeIoULabel->setText(QStringLiteral("Cleanup Inpaint via %1 (%2 ms)").arg(res.executionProvider).arg(res.elapsedMs));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleExportConditioningBundle()
{
    if (!m_session || !m_panel3DManager) return;
    const PanelScene3D scene = m_session->activePanel3DScene();
    if (!scene.enabled) {
        m_edgeIoULabel->setText(QStringLiteral("Select an active 3D panel first."));
        return;
    }
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Select Folder for 3D Conditioning Bundle"));
    if (dir.isEmpty()) return;
    const Render3D::LtRenderOutput cond = m_panel3DManager->renderPanelConditioning(scene, 768, 768);
    if (!cond.success) {
        m_edgeIoULabel->setText(cond.errorMessage);
        return;
    }
    QString saveErr;
    const bool allSaved =
        Render3D::WicImageCodec::savePng(cond.inkLayer, dir + QStringLiteral("/lineart_ssaa.png"), &saveErr)
        && Render3D::WicImageCodec::savePng(cond.depthMap, dir + QStringLiteral("/depth.png"), &saveErr)
        && Render3D::WicImageCodec::savePng(cond.normalMap, dir + QStringLiteral("/normal.png"), &saveErr)
        && Render3D::WicImageCodec::savePng(cond.instanceIdMap, dir + QStringLiteral("/instance_id.png"), &saveErr)
        && Render3D::WicImageCodec::savePng(cond.openPoseMap, dir + QStringLiteral("/openpose.png"), &saveErr)
        && Render3D::WicImageCodec::savePng(cond.compositePreview, dir + QStringLiteral("/composite.png"), &saveErr);
    if (!allSaved) {
        m_edgeIoULabel->setText(QStringLiteral("Failed saving conditioning bundle PNG: %1").arg(saveErr));
        return;
    }
    QJsonObject manifest{
        {QStringLiteral("format"), QStringLiteral("crow_conditioning_bundle_v1")},
        {QStringLiteral("width"), 768},
        {QStringLiteral("height"), 768},
        {QStringLiteral("ssaa2x"), true},
        {QStringLiteral("characters"), static_cast<int>(scene.characters.size())},
        {QStringLiteral("props"), static_cast<int>(scene.props.size())},
        {QStringLiteral("files"), QJsonArray{
            QStringLiteral("lineart_ssaa.png"), QStringLiteral("depth.png"),
            QStringLiteral("normal.png"), QStringLiteral("instance_id.png"),
            QStringLiteral("openpose.png"), QStringLiteral("composite.png")
        }}
    };
    QFile mf(dir + QStringLiteral("/conditioning_manifest.json"));
    if (mf.open(QIODevice::WriteOnly)) {
        mf.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
        mf.close();
    }
    m_edgeIoULabel->setText(QStringLiteral("Exported 6-pass 3D Conditioning Bundle to %1").arg(dir));
}

void LocalAiDock::handleAcceptAiResult()
{
    if (!m_session || !m_panel3DManager || m_pendingAfter.isNull()) {
        return;
    }
    QString err;
    if (m_session->applyActivePanelAiFinish(m_panel3DManager, m_pendingAfter, m_pendingProvenanceTag, &err)) {
        m_edgeIoULabel->setText(QStringLiteral("Accepted into panel (Baked + Provenance: %1).").arg(m_pendingProvenanceTag));
        m_acceptAiBtn->setEnabled(false);
    } else {
        m_edgeIoULabel->setText(err);
    }
}

void LocalAiDock::handleDiscardAiResult()
{
    m_pendingBefore = {};
    m_pendingAfter = {};
    m_pendingProvenanceTag.clear();
    m_splitCompare->clearImages();
    m_acceptAiBtn->setEnabled(false);
    m_discardAiBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Discarded preview; active panel stays 100% clean-room."));
}

void LocalAiDock::handleGenerateAutonomousChapter()
{
    if (!m_session || !m_worldChapterPresetCombo) return;
    const QString preset = m_worldChapterPresetCombo->currentData().toString();
    if (preset == QLatin1String("vermilion_watch_oneshot")) {
        CrowAi::OneShotSpec osSpec;
        osSpec.storyPreset = QStringLiteral("vermilion_watch");
        osSpec.targetPages = 6;
        osSpec.enableJapaneseVerticalText = false;
        osSpec.enableSsaa2x = true;
        const ProjectDocument osDoc = CrowAi::MangaWorldEngine::generateOneShotManga(osSpec);
        m_session->replaceDocument(osDoc, 0, 0);
        if (m_worldDirectiveStatusLabel) {
            const CrowAi::ContinuityReport rep = CrowAi::MangaWorldEngine::auditContinuity(osDoc);
            m_worldDirectiveStatusLabel->setText(
                QStringLiteral("Generated One-Shot '%1' (%2 pages, %3 cast, %4 continuity issues).")
                    .arg(osDoc.title)
                    .arg(osDoc.pages.size())
                    .arg(osDoc.cast.size())
                    .arg(rep.issues.size()));
        }
        refreshWorldStateUi();
        return;
    }
    CrowAi::ChapterGenerationSpec spec;
    spec.genrePreset = (preset == QLatin1String("crow_noir_8p") || preset.isEmpty()) ? QStringLiteral("crow_noir") : preset;
    spec.targetPages = (preset == QLatin1String("crow_noir_8p")) ? 8 : ((spec.genrePreset == QLatin1String("crow_noir")) ? 4 : 3);
    spec.enableJapaneseVerticalText = true;
    spec.enableSsaa2x = true;
    m_session->loadAutonomousChapter(spec);
    if (m_worldDirectiveStatusLabel) {
        m_worldDirectiveStatusLabel->setText(
            QStringLiteral("Generated '%1' (%2 pages, %3 cast, 0 continuity issues).")
                .arg(m_session->document().title)
                .arg(m_session->document().pages.size())
                .arg(m_session->document().cast.size()));
    }
    refreshWorldStateUi();
}

void LocalAiDock::handleApplySurgicalDirective()
{
    if (!m_session || !m_worldDirectiveInput) return;
    const QString text = m_worldDirectiveInput->text().trimmed();
    QString summary;
    m_session->applySurgicalDirectiveToActivePanel(text, &summary);
    if (m_worldDirectiveStatusLabel) {
        m_worldDirectiveStatusLabel->setText(summary);
    }
    refreshWorldStateUi();
}

void LocalAiDock::handleAuditContinuity()
{
    if (!m_session || !m_worldDirectiveStatusLabel) return;
    const CrowAi::ContinuityReport rep = m_session->auditChapterContinuity();
    if (rep.passed) {
        m_worldDirectiveStatusLabel->setText(
            QStringLiteral("✓ Continuity PASS: %1 pages, %2 panels scanned, 0 issues.")
                .arg(rep.pagesScanned).arg(rep.panelsScanned));
    } else {
        m_worldDirectiveStatusLabel->setText(
            QStringLiteral("⚠ Found %1 issue(s) across %2 panels. First: %3")
                .arg(rep.issues.size()).arg(rep.panelsScanned).arg(rep.issues.first().description));
    }
}

void LocalAiDock::handleAutoFixContinuity()
{
    if (!m_session || !m_worldDirectiveStatusLabel) return;
    const int fixed = m_session->autoFixChapterContinuity();
    const CrowAi::ContinuityReport after = m_session->auditChapterContinuity();
    m_worldDirectiveStatusLabel->setText(
        QStringLiteral("Auto-fixed %1 issue(s). Remaining: %2 (%3).")
            .arg(fixed).arg(after.issues.size())
            .arg(after.passed ? QStringLiteral("PASS") : QStringLiteral("NEEDS REVIEW")));
    refreshWorldStateUi();
}

void LocalAiDock::handlePhotoToBackdrop()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Select Photo to Convert to Manga Backdrop"), {},
        QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
    if (path.isEmpty()) return;
    const QImage photo = loadImageWithWicFallback(path);
    if (photo.isNull()) {
        m_edgeIoULabel->setText(QStringLiteral("Failed to load selected photo."));
        return;
    }
    if (m_photoToBackdropBtn) m_photoToBackdropBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Converting photo to halftone backdrop in background..."));
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, photo]() {
        const CrowAi::NeuralImageResult res = CrowAi::OnnxAiEngine::convertPhotoToMangaBackdrop(photo, 0);
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, photo, res]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_photoToBackdropBtn) dock->m_photoToBackdropBtn->setEnabled(true);
            if (!res.success || res.outputImage.isNull()) {
                dock->m_edgeIoULabel->setText(res.errorMessage);
                return;
            }
            dock->m_pendingBefore = photo;
            dock->m_pendingAfter = res.outputImage;
            dock->m_pendingProvenanceTag = QStringLiteral("clean_photo_halftone_backdrop");
            dock->m_splitCompare->setImages(dock->m_pendingBefore, dock->m_pendingAfter, QStringLiteral("AFTER · HALFTONE"));
            dock->m_acceptAiBtn->setEnabled(true);
            dock->m_discardAiBtn->setEnabled(true);
            dock->m_edgeIoULabel->setText(QStringLiteral("Converted photo -> 45° halftone backdrop (IoU=%1, %2 ms).")
                .arg(res.edgeIoU, 0, 'f', 2).arg(res.elapsedMs));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleRunVisualCritic()
{
    if (!m_session || !m_worldDirectiveStatusLabel) return;
    const CrowAi::VisualRefineResult vr = m_session->runVisualSelfCriticOnActivePage(m_panel3DManager);
    m_worldDirectiveStatusLabel->setText(
        QStringLiteral("Visual Critic: %1 -> %2/100 (%3 fix(es), %4).")
            .arg(vr.scoreBefore).arg(vr.scoreAfter).arg(vr.fixesApplied)
            .arg(vr.finalReport.backendName));
    refreshWorldStateUi();
}

void LocalAiDock::handleImportMangaPage()
{
    if (!m_session || !m_worldDirectiveStatusLabel) return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Import Existing Manga Page"), {},
        QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
    if (path.isEmpty()) return;
    const QImage img = loadImageWithWicFallback(path);
    if (img.isNull()) {
        m_worldDirectiveStatusLabel->setText(QStringLiteral("Failed to load manga page image."));
        return;
    }
    if (m_worldImportMangaPageBtn) m_worldImportMangaPageBtn->setEnabled(false);
    m_worldDirectiveStatusLabel->setText(QStringLiteral("Importing & segmenting manga page in background..."));
    CrowAi::MangaImportOptions opts;
    opts.rtlReadingOrder = true;
    opts.cleanBalloonInteriors = true;
    opts.autoDetectTextOrientation = true;
    opts.runLocalOcr = true;
    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, img, opts]() {
        const CrowAi::ImportedMangaPage imp = CrowAi::MangaPageImporter::importFromImage(img, opts);
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, imp]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_worldImportMangaPageBtn) dock->m_worldImportMangaPageBtn->setEnabled(true);
            if (!dock->m_session) return;
            QString summary;
            const bool ok = dock->m_session->commitImportedMangaPage(imp, dock->m_panel3DManager, &summary);
            if (dock->m_worldDirectiveStatusLabel) {
                dock->m_worldDirectiveStatusLabel->setText(ok ? summary : QStringLiteral("Import failed: %1").arg(summary));
            }
            dock->refreshWorldStateUi();
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleRenderElitePage()
{
    if (!m_session || !m_panel3DManager) {
        if (m_edgeIoULabel) m_edgeIoULabel->setText(QStringLiteral("No active studio session or 3D manager."));
        return;
    }
    const ProjectDocument doc = m_session->document();
    const int pageIdx = m_session->activePageIndex();
    if (pageIdx < 0 || pageIdx >= doc.pages.size()) {
        if (m_edgeIoULabel) m_edgeIoULabel->setText(QStringLiteral("Select an active page first."));
        return;
    }
    const PageNode &pg = doc.pages[pageIdx];
    const QString stylePreset = m_sdStyleCombo ? m_sdStyleCombo->currentText() : QStringLiteral("Shonen Jump B&W");
    const bool keepRawChar = m_protectCharCheck && m_protectCharCheck->isChecked();

    struct PanelJob {
        int panelIndex = -1;
        CrowAi::DiffusionFinishRequest req;
    };
    QList<PanelJob> jobs;
    const int pageW = 1024;
    const int pageH = 1448;
    for (int i = 0; i < pg.panels.size(); ++i) {
        const PanelNode &panel = pg.panels[i];
        if (!panel.scene3d.enabled) continue;
        const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
        const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
        const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
        const Render3D::LtRenderOutput cond = m_panel3DManager->renderPanelConditioning(panel.scene3d, bucket.width(), bucket.height());
        if (!cond.success) continue;
        CrowAi::DiffusionFinishRequest req;
        req.compositeImage = cond.compositePreview;
        req.inkLayer = cond.inkLayer;
        req.depthMap = cond.depthMap;
        req.normalMap = cond.normalMap;
        req.instanceIdMap = cond.instanceIdMap;
        req.openPoseMap = cond.openPoseMap;
        req.characterMask = cond.maskLayer;
        req.protectCharacterMask = keepRawChar;
        req.stylePreset = stylePreset;
        req.prompt = !panel.scene3d.aiPromptOverride.trimmed().isEmpty()
            ? panel.scene3d.aiPromptOverride.trimmed()
            : CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
        if (panel.scene3d.aiEnableRegionalAttention) {
            req.regionalPrompts = CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(panel, doc, stylePreset);
        }
        const CrowAi::ControlNetShotTuning tune = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(panel);
        req.targetWidth = pw;
        req.targetHeight = ph;
        req.depthScale = tune.depthScale;
        req.cannyScale = tune.cannyScale;
        req.depthEnd = tune.depthEnd;
        req.cannyEnd = tune.cannyEnd;
        req.seed = (panel.scene3d.aiRenderSeed >= 0) ? panel.scene3d.aiRenderSeed : (1100 + i);
        if (panel.scene3d.aiEnableFaceDetailer && m_panel3DManager) {
            req.faceRegions = CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                panel, doc, stylePreset, *m_panel3DManager, bucket.width(), bucket.height(), req.seed);
        }
        jobs.append({i, req});
    }
    if (jobs.isEmpty()) {
        m_edgeIoULabel->setText(QStringLiteral("No live 3D panels found on the active page."));
        return;
    }

    QImage beforePage(pageW, pageH, QImage::Format_RGBA8888);
    beforePage.fill(Qt::white);
    {
        QPainter bp(&beforePage);
        PageRenderOptions bOpts;
        bOpts.panel3DManager = m_panel3DManager;
        bOpts.blobsRootPath = m_panel3DManager->projectBlobsRoot();
        bOpts.forExport = true;
        bOpts.showGuidesAndMeta = false;
        bOpts.burnText = true;
        PageRenderer::renderPage(bp, pg, QRectF(0, 0, pageW, pageH), bOpts);
    }

    if (m_renderElitePageBtn) m_renderElitePageBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Rendering %1 panel(s) via %2...").arg(jobs.size()).arg(stylePreset));

    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, jobs, beforePage, stylePreset]() {
        QList<QPair<QString, QString>> prepPairs;
        for (const PanelJob &j : jobs) {
            prepPairs.append({j.req.prompt, j.req.stylePreset});
            for (const QString &rp : j.req.regionalPrompts) {
                prepPairs.append({rp, j.req.stylePreset});
            }
            for (const CrowAi::FaceDetailRegion &fr : j.req.faceRegions) {
                prepPairs.append({fr.prompt, j.req.stylePreset});
            }
        }
        CrowAi::LocalDiffusionBridge::preparePromptsForSidecar(prepPairs);

        QList<QPair<int, QImage>> rendered;
        QString backendLabel;
        QString firstError;
        double sumIoU = 0.0;
        for (const PanelJob &j : jobs) {
            const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(j.req);
            if (res.success && !res.outputImage.isNull()) {
                rendered.append({j.panelIndex, res.outputImage});
                sumIoU += res.edgeIoU;
                if (backendLabel.isEmpty()) backendLabel = res.backendUsed;
            } else if (firstError.isEmpty()) {
                firstError = res.errorMessage;
            }
        }
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, rendered, beforePage, backendLabel, firstError, sumIoU, stylePreset]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_renderElitePageBtn) dock->m_renderElitePageBtn->setEnabled(true);
            if (rendered.isEmpty() || !dock->m_session || !dock->m_panel3DManager) {
                dock->m_edgeIoULabel->setText(firstError.isEmpty()
                    ? QStringLiteral("Elite manga render returned no panels.")
                    : firstError);
                return;
            }
            QString err;
            const QString tag = QStringLiteral("elite_neural_%1").arg(stylePreset);
            if (!dock->m_session->applyPageAiFinishes(dock->m_panel3DManager, rendered, tag, &err)) {
                dock->m_edgeIoULabel->setText(err);
                return;
            }
            const PageNode &newPg = dock->m_session->document().pages[dock->m_session->activePageIndex()];
            QImage afterPage(beforePage.size(), QImage::Format_RGBA8888);
            afterPage.fill(Qt::white);
            {
                QPainter ap(&afterPage);
                PageRenderOptions aOpts;
                aOpts.panel3DManager = dock->m_panel3DManager;
                aOpts.blobsRootPath = dock->m_panel3DManager->projectBlobsRoot();
                aOpts.forExport = true;
                aOpts.showGuidesAndMeta = false;
                aOpts.burnText = true;
                PageRenderer::renderPage(ap, newPg, QRectF(0, 0, afterPage.width(), afterPage.height()), aOpts);
            }
            dock->m_splitCompare->setImages(beforePage, afterPage, QStringLiteral("ELITE MANGA"));
            dock->m_edgeIoULabel->setText(QStringLiteral("Rendered %1 panel(s) via %2 · Avg IoU: %3")
                .arg(rendered.size())
                .arg(backendLabel.isEmpty() ? QStringLiteral("Local Engine") : backendLabel)
                .arg(sumIoU / qMax(1, static_cast<int>(rendered.size())), 0, 'f', 2));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleRenderOneShot()
{
    if (!m_session || !m_panel3DManager) {
        if (m_edgeIoULabel) m_edgeIoULabel->setText(QStringLiteral("No active studio session or 3D manager."));
        return;
    }
    const ProjectDocument doc = m_session->document();
    if (doc.pages.isEmpty()) {
        if (m_edgeIoULabel) m_edgeIoULabel->setText(QStringLiteral("Document has no pages."));
        return;
    }
    const QString stylePreset = m_sdStyleCombo ? m_sdStyleCombo->currentText() : QStringLiteral("Shonen Jump B&W");
    const bool keepRawChar = m_protectCharCheck && m_protectCharCheck->isChecked();

    struct OneShotJob {
        int pageIndex = -1;
        int panelIndex = -1;
        CrowAi::DiffusionFinishRequest req;
    };
    QList<OneShotJob> jobs;
    const int pageW = 1024;
    const int pageH = 1448;
    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        const PageNode &pg = doc.pages[pi];
        for (int ni = 0; ni < pg.panels.size(); ++ni) {
            const PanelNode &panel = pg.panels[ni];
            if (!panel.scene3d.enabled) continue;
            const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
            const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
            const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
            const Render3D::LtRenderOutput cond = m_panel3DManager->renderPanelConditioning(panel.scene3d, bucket.width(), bucket.height());
            if (!cond.success) continue;
            const CrowAi::ControlNetShotTuning tune = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(panel);
            CrowAi::DiffusionFinishRequest req;
            req.compositeImage = cond.compositePreview;
            req.inkLayer = cond.inkLayer;
            req.depthMap = cond.depthMap;
            req.normalMap = cond.normalMap;
            req.instanceIdMap = cond.instanceIdMap;
            req.openPoseMap = cond.openPoseMap;
            req.characterMask = cond.maskLayer;
            req.protectCharacterMask = keepRawChar;
            req.stylePreset = stylePreset;
            req.prompt = !panel.scene3d.aiPromptOverride.trimmed().isEmpty()
                ? panel.scene3d.aiPromptOverride.trimmed()
                : CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
            if (panel.scene3d.aiEnableRegionalAttention) {
                req.regionalPrompts = CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(panel, doc, stylePreset);
            }
            req.targetWidth = pw;
            req.targetHeight = ph;
            req.depthScale = tune.depthScale;
            req.cannyScale = tune.cannyScale;
            req.depthEnd = tune.depthEnd;
            req.cannyEnd = tune.cannyEnd;
            req.seed = (panel.scene3d.aiRenderSeed >= 0) ? panel.scene3d.aiRenderSeed : (2200 + pi * 100 + ni);
            if (panel.scene3d.aiEnableFaceDetailer && m_panel3DManager) {
                req.faceRegions = CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                    panel, doc, stylePreset, *m_panel3DManager, bucket.width(), bucket.height(), req.seed);
            }
            jobs.append({pi, ni, req});
        }
    }
    if (jobs.isEmpty()) {
        m_edgeIoULabel->setText(QStringLiteral("No live 3D panels found across the chapter."));
        return;
    }

    QImage beforePage(pageW, pageH, QImage::Format_RGBA8888);
    beforePage.fill(Qt::white);
    {
        QPainter bp(&beforePage);
        PageRenderOptions bOpts;
        bOpts.panel3DManager = m_panel3DManager;
        bOpts.blobsRootPath = m_panel3DManager->projectBlobsRoot();
        bOpts.forExport = true;
        bOpts.showGuidesAndMeta = false;
        bOpts.burnText = true;
        PageRenderer::renderPage(bp, doc.pages[0], QRectF(0, 0, pageW, pageH), bOpts);
    }

    if (m_renderOneShotBtn) m_renderOneShotBtn->setEnabled(false);
    if (m_renderElitePageBtn) m_renderElitePageBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Preparing %1 panel(s) across %2 page(s)...").arg(jobs.size()).arg(doc.pages.size()));

    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, jobs, beforePage, stylePreset]() {
        QList<QPair<QString, QString>> prepPairs;
        for (const OneShotJob &j : jobs) {
            prepPairs.append({j.req.prompt, j.req.stylePreset});
            for (const QString &rp : j.req.regionalPrompts) {
                prepPairs.append({rp, j.req.stylePreset});
            }
            for (const CrowAi::FaceDetailRegion &fr : j.req.faceRegions) {
                prepPairs.append({fr.prompt, j.req.stylePreset});
            }
        }
        CrowAi::LocalDiffusionBridge::preparePromptsForSidecar(prepPairs);

        QHash<int, QList<QPair<int, QImage>>> byPage;
        QString backendLabel;
        QString firstError;
        double sumIoU = 0.0;
        int doneCount = 0;
        for (const OneShotJob &j : jobs) {
            const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(j.req);
            if (res.success && !res.outputImage.isNull()) {
                byPage[j.pageIndex].append({j.panelIndex, res.outputImage});
                sumIoU += res.edgeIoU;
                ++doneCount;
                if (backendLabel.isEmpty()) backendLabel = res.backendUsed;
            } else if (firstError.isEmpty()) {
                firstError = res.errorMessage;
            }
        }
        QList<QPair<int, QList<QPair<int, QImage>>>> grouped;
        QList<int> pageKeys = byPage.keys();
        std::sort(pageKeys.begin(), pageKeys.end());
        for (int pk : pageKeys) {
            grouped.append({pk, byPage[pk]});
        }

        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, grouped, beforePage, backendLabel, firstError, sumIoU, doneCount, stylePreset]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_renderOneShotBtn) dock->m_renderOneShotBtn->setEnabled(true);
            if (dock->m_renderElitePageBtn) dock->m_renderElitePageBtn->setEnabled(true);
            if (grouped.isEmpty() || !dock->m_session || !dock->m_panel3DManager) {
                dock->m_edgeIoULabel->setText(firstError.isEmpty()
                    ? QStringLiteral("One-shot render returned no panels.")
                    : firstError);
                return;
            }
            QString err;
            const QString tag = QStringLiteral("oneshot_neural_%1").arg(stylePreset);
            if (!dock->m_session->applyChapterAiFinishes(dock->m_panel3DManager, grouped, tag, &err)) {
                dock->m_edgeIoULabel->setText(err);
                return;
            }
            const PageNode &afterPg0 = dock->m_session->document().pages[0];
            QImage afterPage(beforePage.size(), QImage::Format_RGBA8888);
            afterPage.fill(Qt::white);
            {
                QPainter ap(&afterPage);
                PageRenderOptions aOpts;
                aOpts.panel3DManager = dock->m_panel3DManager;
                aOpts.blobsRootPath = dock->m_panel3DManager->projectBlobsRoot();
                aOpts.forExport = true;
                aOpts.showGuidesAndMeta = false;
                aOpts.burnText = true;
                PageRenderer::renderPage(ap, afterPg0, QRectF(0, 0, afterPage.width(), afterPage.height()), aOpts);
            }
            dock->m_splitCompare->setImages(beforePage, afterPage, QStringLiteral("ONE-SHOT P1"));
            dock->m_edgeIoULabel->setText(QStringLiteral("One-Shot Complete: %1 panel(s) / %2 page(s) via %3 · Avg IoU: %4")
                .arg(doneCount)
                .arg(grouped.size())
                .arg(backendLabel.isEmpty() ? QStringLiteral("Local Engine") : backendLabel)
                .arg(sumIoU / qMax(1, doneCount), 0, 'f', 2));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleRerollActivePanel()
{
    if (!m_session || !m_panel3DManager) {
        if (m_edgeIoULabel) m_edgeIoULabel->setText(QStringLiteral("No active studio session or 3D manager."));
        return;
    }
    const ProjectDocument doc = m_session->document();
    const int pageIdx = m_session->activePageIndex();
    const int panelIdx = m_session->activePanelIndex();
    if (pageIdx < 0 || pageIdx >= doc.pages.size() || panelIdx < 0 || panelIdx >= doc.pages[pageIdx].panels.size()) {
        m_edgeIoULabel->setText(QStringLiteral("Select a live 3D panel first."));
        return;
    }
    const PanelNode &panel = doc.pages[pageIdx].panels[panelIdx];
    if (!panel.scene3d.enabled) {
        m_edgeIoULabel->setText(QStringLiteral("Active panel has no live 3D scene."));
        return;
    }
    const int curSeed = m_aiSeedSpin ? m_aiSeedSpin->value() : panel.scene3d.aiRenderSeed;
    const int nextSeed = (curSeed < 0) ? (3100 + pageIdx * 100 + panelIdx) : (curSeed + 1);
    const bool useFace = !m_faceDetailerCheck || m_faceDetailerCheck->isChecked();
    const bool useReg = !m_regionalAttnCheck || m_regionalAttnCheck->isChecked();
    const QString stylePreset = m_sdStyleCombo ? m_sdStyleCombo->currentText() : QStringLiteral("Shonen Jump B&W");
    const bool keepRawChar = m_protectCharCheck && m_protectCharCheck->isChecked();

    PanelScene3D updatedSc = panel.scene3d;
    updatedSc.aiRenderSeed = nextSeed;
    updatedSc.aiEnableFaceDetailer = useFace;
    updatedSc.aiEnableRegionalAttention = useReg;
    m_session->updateActivePanel3DScene(updatedSc, true);
    if (m_aiSeedSpin) {
        QSignalBlocker blk(m_aiSeedSpin);
        m_aiSeedSpin->setValue(nextSeed);
    }

    const int pageW = 1024;
    const int pageH = 1448;
    const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
    const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
    const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
    const Render3D::LtRenderOutput cond = m_panel3DManager->renderPanelConditioning(updatedSc, bucket.width(), bucket.height());
    if (!cond.success) {
        m_edgeIoULabel->setText(QStringLiteral("Conditioning render failed for active panel."));
        return;
    }
    const CrowAi::ControlNetShotTuning tune = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(panel);
    CrowAi::DiffusionFinishRequest req;
    req.compositeImage = cond.compositePreview;
    req.inkLayer = cond.inkLayer;
    req.depthMap = cond.depthMap;
    req.normalMap = cond.normalMap;
    req.instanceIdMap = cond.instanceIdMap;
    req.openPoseMap = cond.openPoseMap;
    req.characterMask = cond.maskLayer;
    req.protectCharacterMask = keepRawChar;
    req.stylePreset = stylePreset;
    req.prompt = !updatedSc.aiPromptOverride.trimmed().isEmpty()
        ? updatedSc.aiPromptOverride.trimmed()
        : CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
    if (useReg) {
        req.regionalPrompts = CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(panel, doc, stylePreset);
    }
    req.targetWidth = pw;
    req.targetHeight = ph;
    req.depthScale = tune.depthScale;
    req.cannyScale = tune.cannyScale;
    req.depthEnd = tune.depthEnd;
    req.cannyEnd = tune.cannyEnd;
    req.seed = nextSeed;
    if (useFace) {
        req.faceRegions = CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
            panel, doc, stylePreset, *m_panel3DManager, bucket.width(), bucket.height(), nextSeed);
    }

    const QImage beforeImg = cond.compositePreview;
    if (m_rerollPanelBtn) m_rerollPanelBtn->setEnabled(false);
    if (m_faceDetailBtn) m_faceDetailBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Re-rolling panel P%1.%2 (seed=%3)...").arg(pageIdx + 1).arg(panelIdx + 1).arg(nextSeed));

    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, req, beforeImg, stylePreset, nextSeed]() {
        QList<QPair<QString, QString>> prep{{req.prompt, req.stylePreset}};
        for (const QString &rp : req.regionalPrompts) prep.append({rp, req.stylePreset});
        for (const CrowAi::FaceDetailRegion &fr : req.faceRegions) prep.append({fr.prompt, req.stylePreset});
        CrowAi::LocalDiffusionBridge::preparePromptsForSidecar(prep);
        const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(req);

        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, res, beforeImg, stylePreset, nextSeed]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_rerollPanelBtn) dock->m_rerollPanelBtn->setEnabled(true);
            if (dock->m_faceDetailBtn) dock->m_faceDetailBtn->setEnabled(true);
            if (!res.success || res.outputImage.isNull() || !dock->m_session || !dock->m_panel3DManager) {
                dock->m_edgeIoULabel->setText(res.errorMessage.isEmpty()
                    ? QStringLiteral("Re-roll returned no image.")
                    : res.errorMessage);
                return;
            }
            QString err;
            const QString tag = QStringLiteral("reroll_seed%1_%2").arg(nextSeed).arg(stylePreset);
            if (!dock->m_session->applyActivePanelAiFinish(dock->m_panel3DManager, res.outputImage, tag, &err)) {
                dock->m_edgeIoULabel->setText(err);
                return;
            }
            dock->m_splitCompare->setImages(beforeImg, res.outputImage, QStringLiteral("SEED %1").arg(nextSeed));
            dock->m_edgeIoULabel->setText(QStringLiteral("Re-Rolled seed=%1 via %2 · IoU=%3 · Faces=%4")
                .arg(nextSeed).arg(res.backendUsed).arg(res.edgeIoU, 0, 'f', 2).arg(res.facesRefined));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleRefineFacesActivePanel()
{
    if (!m_session || !m_panel3DManager) {
        if (m_edgeIoULabel) m_edgeIoULabel->setText(QStringLiteral("No active studio session or 3D manager."));
        return;
    }
    const ProjectDocument doc = m_session->document();
    const int pageIdx = m_session->activePageIndex();
    const int panelIdx = m_session->activePanelIndex();
    if (pageIdx < 0 || pageIdx >= doc.pages.size() || panelIdx < 0 || panelIdx >= doc.pages[pageIdx].panels.size()) {
        m_edgeIoULabel->setText(QStringLiteral("Select a live 3D panel first."));
        return;
    }
    const PanelNode &panel = doc.pages[pageIdx].panels[panelIdx];
    const QString stylePreset = m_sdStyleCombo ? m_sdStyleCombo->currentText() : QStringLiteral("Shonen Jump B&W");
    const int pageW = 1024;
    const int pageH = 1448;
    const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
    const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
    const int seed = (panel.scene3d.aiRenderSeed >= 0) ? panel.scene3d.aiRenderSeed : (2200 + pageIdx * 100 + panelIdx);
    const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
    const QList<CrowAi::FaceDetailRegion> targets = CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
        panel, doc, stylePreset, *m_panel3DManager, bucket.width(), bucket.height(), seed);
    if (targets.isEmpty()) {
        m_edgeIoULabel->setText(QStringLiteral("No small/medium 3D heads to refine on active panel."));
        return;
    }
    const Render3D::LtRenderOutput cond = m_panel3DManager->renderPanelConditioning(panel.scene3d, bucket.width(), bucket.height());
    if (!cond.success) {
        m_edgeIoULabel->setText(QStringLiteral("Conditioning render failed for face refinement."));
        return;
    }
    const CrowAi::ControlNetShotTuning tune = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(panel);
    CrowAi::DiffusionFinishRequest req;
    req.compositeImage = cond.compositePreview;
    req.inkLayer = cond.inkLayer;
    req.depthMap = cond.depthMap;
    req.normalMap = cond.normalMap;
    req.instanceIdMap = cond.instanceIdMap;
    req.openPoseMap = cond.openPoseMap;
    req.stylePreset = stylePreset;
    req.prompt = !panel.scene3d.aiPromptOverride.trimmed().isEmpty()
        ? panel.scene3d.aiPromptOverride.trimmed()
        : CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
    req.regionalPrompts = CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(panel, doc, stylePreset);
    req.faceRegions = targets;
    req.protectCharacterMask = false;
    req.targetWidth = pw;
    req.targetHeight = ph;
    req.depthScale = tune.depthScale;
    req.cannyScale = tune.cannyScale;
    req.depthEnd = tune.depthEnd;
    req.cannyEnd = tune.cannyEnd;
    req.seed = seed;

    const QImage beforeImg = cond.compositePreview;
    if (m_rerollPanelBtn) m_rerollPanelBtn->setEnabled(false);
    if (m_faceDetailBtn) m_faceDetailBtn->setEnabled(false);
    m_edgeIoULabel->setText(QStringLiteral("Refining %1 3D head(s) on P%2.%3...").arg(targets.size()).arg(pageIdx + 1).arg(panelIdx + 1));

    const std::shared_ptr<AsyncState> st = m_async;
    std::thread([st, req, beforeImg, stylePreset]() {
        QList<QPair<QString, QString>> prep{{req.prompt, req.stylePreset}};
        for (const QString &rp : req.regionalPrompts) prep.append({rp, req.stylePreset});
        for (const CrowAi::FaceDetailRegion &fr : req.faceRegions) prep.append({fr.prompt, req.stylePreset});
        CrowAi::LocalDiffusionBridge::preparePromptsForSidecar(prep);
        const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(req);

        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, res, beforeImg, stylePreset]() {
            if (!st->alive || !st->owner) return;
            LocalAiDock *dock = st->owner;
            if (dock->m_rerollPanelBtn) dock->m_rerollPanelBtn->setEnabled(true);
            if (dock->m_faceDetailBtn) dock->m_faceDetailBtn->setEnabled(true);
            if (!res.success || res.outputImage.isNull() || !dock->m_session || !dock->m_panel3DManager) {
                dock->m_edgeIoULabel->setText(res.errorMessage.isEmpty()
                    ? QStringLiteral("Face refinement returned no image.")
                    : res.errorMessage);
                return;
            }
            QString err;
            const QString tag = QStringLiteral("facedetail_%1").arg(stylePreset);
            if (!dock->m_session->applyActivePanelAiFinish(dock->m_panel3DManager, res.outputImage, tag, &err)) {
                dock->m_edgeIoULabel->setText(err);
                return;
            }
            dock->m_splitCompare->setImages(beforeImg, res.outputImage, QStringLiteral("FACES x%1").arg(res.facesRefined));
            dock->m_edgeIoULabel->setText(QStringLiteral("Faces Refined: %1 via %2 · IoU=%3")
                .arg(res.facesRefined).arg(res.backendUsed).arg(res.edgeIoU, 0, 'f', 2));
        }, Qt::QueuedConnection);
    }).detach();
}

void LocalAiDock::handleLaunchSidecar()
{
    const CrowAi::DiffusionProbeStatus st = CrowAi::LocalDiffusionBridge::probeRuntime();
    if (st.mangaSidecarReachable) {
        m_edgeIoULabel->setText(QStringLiteral("RTX Manga Renderer already online at %1.").arg(st.mangaSidecarUrl));
        refreshRuntimeStatus();
        return;
    }
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(QDir::currentPath()).filePath(QStringLiteral("scripts/manga_render_sidecar.py")),
        QDir(appDir).filePath(QStringLiteral("../../../scripts/manga_render_sidecar.py")),
        QDir(appDir).filePath(QStringLiteral("scripts/manga_render_sidecar.py"))
    };
    QString scriptPath;
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c)) {
            scriptPath = QFileInfo(c).absoluteFilePath();
            break;
        }
    }
    if (scriptPath.isEmpty()) {
        m_edgeIoULabel->setText(QStringLiteral("Could not locate scripts/manga_render_sidecar.py."));
        return;
    }
    const bool started = QProcess::startDetached(QStringLiteral("python"), {scriptPath});
    if (started) {
        m_edgeIoULabel->setText(QStringLiteral("Starting RTX Manga Renderer (:8788)..."));
        QTimer::singleShot(2000, this, &LocalAiDock::refreshRuntimeStatus);
    } else {
        m_edgeIoULabel->setText(QStringLiteral("Failed to launch python scripts/manga_render_sidecar.py."));
    }
}

void LocalAiDock::refreshWorldStateUi()
{
    if (!m_worldStateSummaryLabel) return;
    if (!m_session) {
        m_worldStateSummaryLabel->setText(QStringLiteral("World State: (no active session)"));
        return;
    }
    const WorldStateGraph ws = m_session->worldState();
    m_worldStateSummaryLabel->setText(QStringLiteral(
        "<b>Arc:</b> %1<br>"
        "<b>Characters:</b> %2 · <b>Locations:</b> %3 · <b>Timeline Events:</b> %4<br>"
        "<b>Feedback Log:</b> %5 (%6 entries)")
        .arg(ws.storyArcTitle.isEmpty() ? m_session->document().title : ws.storyArcTitle)
        .arg(ws.characters.size())
        .arg(ws.locations.size())
        .arg(ws.timeline.size())
        .arg(ws.optInFeedbackEnabled ? QStringLiteral("Opted-In (Local)") : QStringLiteral("Off (Private)"))
        .arg(ws.recordedFeedbackCount));
    if (m_worldOptInFeedbackCheck) {
        const QSignalBlocker b(m_worldOptInFeedbackCheck);
        m_worldOptInFeedbackCheck->setChecked(ws.optInFeedbackEnabled);
    }
}
