#include "LocalAiDock.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../ai/LocalStoryDirector.h"
#include "../ai/OnnxAiEngine.h"
#include "../render3d/WicImageCodec.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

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

    /* Left side: Original LT render */
    p.save();
    p.setClipRect(QRect(drawRect.left(), drawRect.top(), std::max(0, splitX - drawRect.left()), drawRect.height()));
    p.drawImage(drawRect, m_before);
    p.restore();

    /* Right side: Local Neural AI result */
    p.save();
    p.setClipRect(QRect(splitX, drawRect.top(), std::max(0, drawRect.right() - splitX + 1), drawRect.height()));
    p.drawImage(drawRect, m_after);
    p.restore();

    /* Crimson curtain divider & handle */
    p.setPen(QPen(QColor(QStringLiteral("#dc3d34")), 2.0));
    p.drawLine(splitX, drawRect.top(), splitX, drawRect.bottom());
    p.setBrush(QColor(QStringLiteral("#dc3d34")));
    p.setPen(QPen(QColor(QStringLiteral("#ffffff")), 1.2));
    p.drawEllipse(QPointF(splitX, drawRect.center().y()), 6.0, 6.0);

    /* Minimal corner tags */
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
{
    setObjectName(QStringLiteral("localAiDock"));
    setAllowedAreas(Qt::AllDockWidgetAreas);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *rootWidget = new QWidget(scroll);
    auto *rootLay = new QVBoxLayout(rootWidget);
    rootLay->setContentsMargins(8, 8, 8, 8);
    rootLay->setSpacing(8);

    /* Top Local Hardware Status Banner */
    auto *statusBox = new QGroupBox(QStringLiteral("Local Neural Runtime (100% Offline)"), rootWidget);
    auto *statusLay = new QVBoxLayout(statusBox);
    statusLay->setSpacing(6);
    m_statusBanner = new QLabel(QStringLiteral("Probing DirectML ONNX & Local Engines..."), statusBox);
    m_statusBanner->setWordWrap(true);
    m_statusBanner->setStyleSheet(QStringLiteral("QLabel { color: #c7d0df; font-size: 8.5pt; }"));
    statusLay->addWidget(m_statusBanner);

    auto *statusBtnRow = new QHBoxLayout();
    m_refreshBtn = new QPushButton(QStringLiteral("Refresh Status"), statusBox);
    m_downloadModelsBtn = new QPushButton(QStringLiteral("Download Missing Models"), statusBox);
    statusBtnRow->addWidget(m_refreshBtn);
    statusBtnRow->addWidget(m_downloadModelsBtn);
    statusLay->addLayout(statusBtnRow);
    rootLay->addWidget(statusBox);

    m_tabs = new QTabWidget(rootWidget);
    m_tabs->setObjectName(QStringLiteral("aiStudioTabs"));

    /* ===== Tab 1: Story Director (Script -> Staged Live 3D Page) ===== */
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
    m_scriptEdit->setMaximumHeight(96);
    m_scriptEdit->setPlainText(QStringLiteral(
        "Hero stands on the school rooftop facing the rival at sunset. "
        "\"We settle this right here!\" "
        "Katana flash cuts through the wind with blinding speed!"));
    storyLay->addWidget(m_scriptEdit);

    auto *optRow1 = new QHBoxLayout();
    m_llmModelCombo = new QComboBox(storyTab);
    m_llmModelCombo->addItem(QStringLiteral("Auto (Ollama -> Built-In Engine)"));
    m_styleCombo = new QComboBox(storyTab);
    m_styleCombo->addItems({
        QStringLiteral("B&W Screentone"),
        QStringLiteral("Greyscale Wash"),
        QStringLiteral("Webtoon Color")
    });
    optRow1->addWidget(m_llmModelCombo, 1);
    optRow1->addWidget(m_styleCombo);
    storyLay->addLayout(optRow1);

    m_generatePageBtn = new QPushButton(QStringLiteral("Generate Live 3D Manga Page"), storyTab);
    m_generatePageBtn->setObjectName(QStringLiteral("aiGeneratePageBtn"));
    m_generatePageBtn->setProperty("accent", true);
    m_generatePageBtn->setMinimumHeight(34);
    storyLay->addWidget(m_generatePageBtn);

    m_directorFeedback = new QLabel(QStringLiteral("Writes 3-4 staged 3D panels, balloons & SFX directly onto a new page."), storyTab);
    m_directorFeedback->setWordWrap(true);
    m_directorFeedback->setStyleSheet(QStringLiteral("color: #9ca6b8; font-size: 8pt;"));
    storyLay->addWidget(m_directorFeedback);
    storyLay->addStretch(1);
    m_tabs->addTab(storyTab, QStringLiteral("Director"));

    /* ===== Tab 2: Photo-to-3D-Pose (MoveNet + KalidoKit) ===== */
    auto *poseTab = new QWidget(m_tabs);
    poseTab->setObjectName(QStringLiteral("aiPoseTab"));
    auto *poseLay = new QVBoxLayout(poseTab);
    poseLay->setContentsMargins(6, 8, 6, 8);
    poseLay->setSpacing(6);

    auto *poseBtnRow = new QHBoxLayout();
    auto *loadPhotoBtn = new QPushButton(QStringLiteral("Load Photo..."), poseTab);
    auto *panelPoseBtn = new QPushButton(QStringLiteral("Detect Active Panel"), poseTab);
    poseBtnRow->addWidget(loadPhotoBtn);
    poseBtnRow->addWidget(panelPoseBtn);
    poseLay->addLayout(poseBtnRow);

    m_poseOverlayLabel = new QLabel(QStringLiteral("Drop or load any pose photo.\nMoveNet Thunder (ONNX) extracts 17 joints\n-> KalidoPoseSolver fits VRM bones cleanly."), poseTab);
    m_poseOverlayLabel->setAlignment(Qt::AlignCenter);
    m_poseOverlayLabel->setMinimumHeight(156);
    m_poseOverlayLabel->setStyleSheet(QStringLiteral("QLabel { background: #10131a; border: 1px solid #2b3242; border-radius: 5px; color: #8c96ab; }"));
    poseLay->addWidget(m_poseOverlayLabel);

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

    m_protectCharCheck = new QCheckBox(QStringLiteral("Protect 3D Character (AI paints background only)"), neuralTab);
    neuralLay->addWidget(m_protectCharCheck);

    m_splitCompare = new SplitCompareWidget(neuralTab);
    m_splitCompare->setObjectName(QStringLiteral("aiSplitCompare"));
    neuralLay->addWidget(m_splitCompare, 1);

    m_edgeIoULabel = new QLabel(QStringLiteral("Structural Edge Agreement (IoU): —"), neuralTab);
    m_edgeIoULabel->setStyleSheet(QStringLiteral("QLabel { color: #c7d0df; font-size: 8pt; font-weight: 600; }"));
    neuralLay->addWidget(m_edgeIoULabel);

    auto *commitRow = new QHBoxLayout();
    m_acceptAiBtn = new QPushButton(QStringLiteral("Accept & Bake to Panel"), neuralTab);
    m_acceptAiBtn->setProperty("accent", true);
    m_acceptAiBtn->setEnabled(false);
    m_discardAiBtn = new QPushButton(QStringLiteral("Discard"), neuralTab);
    m_discardAiBtn->setEnabled(false);
    commitRow->addWidget(m_acceptAiBtn);
    commitRow->addWidget(m_discardAiBtn);
    neuralLay->addLayout(commitRow);

    m_tabs->addTab(neuralTab, QStringLiteral("Neural FX"));

    rootLay->addWidget(m_tabs, 1);
    scroll->setWidget(rootWidget);
    setWidget(scroll);

    connect(m_refreshBtn, &QPushButton::clicked, this, &LocalAiDock::refreshRuntimeStatus);
    connect(m_downloadModelsBtn, &QPushButton::clicked, this, &LocalAiDock::handleDownloadModels);

    connect(presetSwordBtn, &QPushButton::clicked, this, [this]() {
        m_scriptEdit->setPlainText(QStringLiteral(
            "Hero confronts the rival beside the rooftop fence under sunset clouds. "
            "\"Draw your blade if you dare!\" "
            "A lightning katana draw clashes at razor distance!"));
    });
    connect(presetShrineBtn, &QPushButton::clicked, this, [this]() {
        m_scriptEdit->setPlainText(QStringLiteral(
            "Evening twilight falls over the stone torii gate and temple lanterns. "
            "\"You finally came back to this shrine.\" "
            "Sakura petals swirl as they lock eyes in tense silence."));
    });
    connect(presetCyberBtn, &QPushButton::clicked, this, [this]() {
        m_scriptEdit->setPlainText(QStringLiteral(
            "Neon hologram arcs flare across the wet cyber alley at midnight. "
            "\"Target spotted near the gate — move in!\" "
            "High-speed pursuit explodes down the street lamp corridor!"));
    });

    connect(m_generatePageBtn, &QPushButton::clicked, this, &LocalAiDock::handleGeneratePage);
    connect(loadPhotoBtn, &QPushButton::clicked, this, &LocalAiDock::handleLoadPosePhoto);
    connect(panelPoseBtn, &QPushButton::clicked, this, &LocalAiDock::handlePoseFromActivePanel);
    connect(m_applyPoseBtn, &QPushButton::clicked, this, &LocalAiDock::handleApplySolvedPose);
    connect(m_colorizeBtn, &QPushButton::clicked, this, &LocalAiDock::handleColorizePanel);
    connect(m_upscaleBtn, &QPushButton::clicked, this, &LocalAiDock::handleUpscalePanel);
    connect(m_sdFinishBtn, &QPushButton::clicked, this, &LocalAiDock::handleSdFinishPanel);
    connect(m_acceptAiBtn, &QPushButton::clicked, this, &LocalAiDock::handleAcceptAiResult);
    connect(m_discardAiBtn, &QPushButton::clicked, this, &LocalAiDock::handleDiscardAiResult);

    refreshRuntimeStatus();
}

void LocalAiDock::setContext(StudioSession *session, Panel3DManager *manager)
{
    m_session = session;
    m_panel3DManager = manager;
}

void LocalAiDock::refreshRuntimeStatus()
{
    const CrowAi::OnnxRuntimeStatus ort = CrowAi::OnnxAiEngine::inspectStatus();
    const CrowAi::LocalLlmProbe llm = CrowAi::LocalStoryDirector::probeLocalLlms();
    const CrowAi::DiffusionProbeStatus diff = CrowAi::LocalDiffusionBridge::probeRuntime();

    const QString llmText = llm.ollamaReachable
        ? QStringLiteral("Ollama (%1)").arg(llm.ollamaModels.isEmpty() ? QStringLiteral("0 models") : llm.ollamaModels.first())
        : (llm.llamaCppReachable ? QStringLiteral("llama.cpp Ready") : QStringLiteral("Built-In Director"));

    m_statusBanner->setText(QStringLiteral(
        "<b>GPU Engine:</b> %1<br>"
        "<b>ONNX Models:</b> %2/3 Ready (Pose / Colorize / 4x Upscale)<br>"
        "<b>Story LLM:</b> %3 | <b>Diffusion:</b> %4")
        .arg(ort.executionProviderName)
        .arg(ort.readyModels())
        .arg(llmText)
        .arg(diff.comfyUiReachable ? QStringLiteral("ComfyUI Online") : (diff.sdCppCliFound ? QStringLiteral("sd.cpp CLI") : QStringLiteral("ONNX Built-In"))));

    m_downloadModelsBtn->setEnabled(ort.readyModels() < 3);
    if (m_llmModelCombo) {
        const QString prev = m_llmModelCombo->currentText();
        m_llmModelCombo->clear();
        m_llmModelCombo->addItem(QStringLiteral("Auto (Ollama -> Built-In Engine)"));
        for (const QString &m : llm.ollamaModels) {
            m_llmModelCombo->addItem(m);
        }
        const int idx = m_llmModelCombo->findText(prev);
        if (idx >= 0) m_llmModelCombo->setCurrentIndex(idx);
    }
}

void LocalAiDock::handleDownloadModels()
{
    m_statusBanner->setText(QStringLiteral("Downloading missing ONNX neural models to %1...").arg(CrowAi::OnnxAiEngine::modelsDirectory()));
    QString err;
    const int n = CrowAi::OnnxAiEngine::downloadAllMissingModels(&err);
    refreshRuntimeStatus();
    if (n == 0 && !err.isEmpty()) {
        m_statusBanner->setText(QStringLiteral("Model download error: %1").arg(err));
    }
}

bool LocalAiDock::triggerGeneratePage()
{
    if (!m_session) {
        return false;
    }
    const QString script = m_scriptEdit ? m_scriptEdit->toPlainText() : QString();
    QString leadVrm = QStringLiteral("builtin://mannequin");
    const QList<CharacterCard> &cast = m_session->document().cast;
    for (const CharacterCard &card : cast) {
        if (!card.vrmFilePath.trimmed().isEmpty()) {
            leadVrm = card.vrmFilePath;
            break;
        }
    }
    const int forcedStyle = m_styleCombo ? m_styleCombo->currentIndex() : 0;
    const QString modelChoice = (m_llmModelCombo && m_llmModelCombo->currentIndex() > 0)
        ? m_llmModelCombo->currentText()
        : QString();

    const CrowAi::StoryDirectionResult res = CrowAi::LocalStoryDirector::directMangaPage(
        script, modelChoice, leadVrm, QStringLiteral("builtin://mannequin"), forcedStyle);
    if (!res.success) {
        if (m_directorFeedback) m_directorFeedback->setText(res.errorMessage);
        return false;
    }
    m_session->appendDirectedPage(res.generatedPage);
    if (m_directorFeedback) {
        m_directorFeedback->setText(QStringLiteral("Generated %1 live 3D panels via %2.")
            .arg(res.generatedPage.panels.size())
            .arg(res.backendName));
    }
    return true;
}

void LocalAiDock::handleGeneratePage()
{
    triggerGeneratePage();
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
    runPosePipeline(photo);
}

void LocalAiDock::handlePoseFromActivePanel()
{
    const QImage img = renderCurrentPanelImage();
    if (img.isNull()) {
        m_poseFeedback->setText(QStringLiteral("Enable 3D Stage on a panel first."));
        return;
    }
    runPosePipeline(img);
}

void LocalAiDock::runPosePipeline(const QImage &photo)
{
    const CrowAi::PoseEstimationResult res = CrowAi::OnnxAiEngine::estimatePoseFromImage(photo);
    if (!res.success) {
        m_poseFeedback->setText(res.errorMessage);
        return;
    }
    m_lastSolvedRotations = res.boneRotations;
    m_applyPoseBtn->setEnabled(!m_lastSolvedRotations.isEmpty());
    if (!res.overlayImage.isNull() && m_poseOverlayLabel) {
        const QPixmap pm = QPixmap::fromImage(res.overlayImage).scaled(
            m_poseOverlayLabel->size().expandedTo(QSize(220, 150)),
            Qt::KeepAspectRatio,
            Qt::SmoothTransformation);
        m_poseOverlayLabel->setPixmap(pm);
    }
    m_poseFeedback->setText(QStringLiteral("Solved %1 VRM bones via %2 in %3 ms.")
        .arg(m_lastSolvedRotations.size())
        .arg(res.executionProvider)
        .arg(res.elapsedMs));
}

void LocalAiDock::handleApplySolvedPose()
{
    if (!m_session || m_lastSolvedRotations.isEmpty()) {
        return;
    }
    if (m_session->applyActivePanelBoneRotations(m_lastSolvedRotations)) {
        m_poseFeedback->setText(QStringLiteral("Applied %1 solved joints directly onto active 3D lead! (Undoable)")
            .arg(m_lastSolvedRotations.size()));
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
    const CrowAi::NeuralImageResult res = CrowAi::OnnxAiEngine::colorizeMangaPanel(src, true);
    if (!res.success) {
        m_edgeIoULabel->setText(res.errorMessage);
        return;
    }
    QImage finalOut = res.outputImage;
    if (m_protectCharCheck->isChecked() && !maskImg.isNull()) {
        finalOut = CrowAi::OnnxAiEngine::compositeBackgroundOnly(src, finalOut, maskImg);
    }
    m_pendingBefore = src;
    m_pendingAfter = finalOut;
    m_pendingProvenanceTag = QStringLiteral("onnx_manga_colorize_v2");
    m_splitCompare->setImages(m_pendingBefore, m_pendingAfter, QStringLiteral("COLORIZED"));
    m_acceptAiBtn->setEnabled(true);
    m_discardAiBtn->setEnabled(true);
    m_edgeIoULabel->setText(QStringLiteral("Colorized via %1 (%2 ms) · Edge IoU: %3")
        .arg(res.executionProvider)
        .arg(res.elapsedMs)
        .arg(res.edgeIoU, 0, 'f', 2));
}

void LocalAiDock::handleUpscalePanel()
{
    const QImage src = renderCurrentPanelImage();
    if (src.isNull()) {
        m_edgeIoULabel->setText(QStringLiteral("Select an active 3D panel first."));
        return;
    }
    const CrowAi::NeuralImageResult res = CrowAi::OnnxAiEngine::upscaleImage4x(src);
    if (!res.success) {
        m_edgeIoULabel->setText(res.errorMessage);
        return;
    }
    m_pendingBefore = src;
    m_pendingAfter = res.outputImage;
    m_pendingProvenanceTag = QStringLiteral("onnx_realesrgan_x4");
    m_splitCompare->setImages(m_pendingBefore, m_pendingAfter, QStringLiteral("4X UPSCALE"));
    m_acceptAiBtn->setEnabled(true);
    m_discardAiBtn->setEnabled(true);
    m_edgeIoULabel->setText(QStringLiteral("4x Upscaled to %1x%2 via %3 (%4 ms) · IoU: %5")
        .arg(res.outputImage.width())
        .arg(res.outputImage.height())
        .arg(res.executionProvider)
        .arg(res.elapsedMs)
        .arg(res.edgeIoU, 0, 'f', 2));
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
    const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(req);
    if (!res.success) {
        m_edgeIoULabel->setText(res.errorMessage);
        return;
    }
    m_pendingBefore = src;
    m_pendingAfter = res.outputImage;
    m_pendingProvenanceTag = QStringLiteral("local_diffusion_") + res.backendUsed;
    m_splitCompare->setImages(m_pendingBefore, m_pendingAfter, QStringLiteral("SD FINISH"));
    m_acceptAiBtn->setEnabled(true);
    m_discardAiBtn->setEnabled(true);
    m_edgeIoULabel->setText(QStringLiteral("Finished via %1 · Edge IoU: %2").arg(res.backendUsed).arg(res.edgeIoU, 0, 'f', 2));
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
