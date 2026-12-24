#include "MainWindow.h"
#include "LocalAiDock.h"
#include "NavigatorDock.h"
#include "ReferenceWindow.h"

#include "ExportPipeline.h"
#include "CompliancePreflight.h"
#include "PageCanvas.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "Stage3DDock.h"
#include "StoryboardWallWidget.h"
#include "StudioIcons.h"
#include "StudioTheme.h"
#include "WebtoonExporter.h"
#include "WebtoonPreviewDialog.h"
#include "Theme.h"
#include "ProjectStore.h"
#include "CrowProjectDb.h"
#include "../render3d/WicImageCodec.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QStackedWidget>
#include <QtMath>
#include <cmath>
#include "StudioSession.h"
#include "core/crash/StudioCrashHandler.h"
#include "core/log/StudioLog.h"
#include "core/profiling/StudioProfiler.h"
#include "library/BalloonStyleDialog.h"
#include "library/SfxDialog.h"
#include "library/TextStyleDialog.h"
#include "library/BalloonStyleLibrary.h"
#include "library/PanelTemplateDialog.h"
#include "library/PanelTemplateLibrary.h"
#include "library/ScreentoneDialog.h"
#include "library/ScreentoneLibrary.h"
#include "library/CastLibrary.h"
#include "library/CastDialog.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

namespace
{
QString makeInfoText(const QString &title, const QString &body)
{
    return QStringLiteral(
        "<div style='background:#1c202a;border:1px solid #2a303e;border-radius:6px;padding:8px 10px;'>"
        "<div style='color:#ef6b64;font-weight:700;font-size:10.5pt;margin:0 0 6px 0;'>%1</div>"
        "<div style='color:#d4dae6;line-height:1.45;font-size:9pt;'>%2</div>"
        "</div>")
        .arg(title, body);
}

QString toolLabel(StudioTool tool)
{
    switch (tool) {
    case StudioTool::Select:
        return "Select";
    case StudioTool::Panel:
        return "Panel";
    case StudioTool::Balloon:
        return "Balloon";
    case StudioTool::Text:
        return "Text";
    case StudioTool::Tone:
        return "Tone";
    }

    return "Select";
}

QString selectionLabel(const StudioSession *session)
{
    if (const SceneObjectNode *object = session->activeObject(); object != nullptr) {
        return QString("Object: %1").arg(object->sourceName);
    }
    if (const SpeechBalloonNode *balloon = session->activeBalloon(); balloon != nullptr) {
        return QString("Balloon: %1").arg(balloon->label);
    }
    if (const PanelNode *panel = session->activePanel(); panel != nullptr) {
        return QString("Panel: %1").arg(panel->label);
    }

    return "Nothing selected";
}

QString snapshotStateForFile(const QString &filePath)
{
    QFileInfo info(filePath);
    if (!info.exists()) {
        return QStringLiteral("missing");
    }
    return QStringLiteral("pinned %1").arg(info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_session = new StudioSession(this);
    m_panelTemplateLibrary = new PanelTemplateLibrary(this);
    m_panelTemplateLibrary->load();
    m_session->attachPanelTemplateLibrary(m_panelTemplateLibrary);
    m_balloonStyleLibrary = new BalloonStyleLibrary(this);
    m_balloonStyleLibrary->load();
    m_session->attachBalloonStyleLibrary(m_balloonStyleLibrary);
    m_screentoneLibrary = new ScreentoneLibrary(this);
    m_screentoneLibrary->load();
    m_session->attachScreentoneLibrary(m_screentoneLibrary);
    m_sfxLibrary = new SfxLibrary(this);
    m_sfxLibrary->load();
    m_session->attachSfxLibrary(m_sfxLibrary);
    m_textStyleLibrary = new TextStyleLibrary(this);
    m_textStyleLibrary->load();
    m_session->attachTextStyleLibrary(m_textStyleLibrary);
    m_castLibrary = new CastLibrary(this);
    m_castLibrary->load();
    m_session->attachCastLibrary(m_castLibrary);
    connect(m_session, &StudioSession::characterApprovalRejected, this, [this](CharacterApprovalState attempted, const QString &reason) {
        Q_UNUSED(attempted)
        QMessageBox::warning(this, "Approval Rejected", reason);
    });

    setObjectName("MangaStudioMainWindow");
    setWindowTitle("Crow Studio - Native Manga Workstation");
    const QImage logoImg = Render3D::WicImageCodec::loadFromFile(QStringLiteral(":/brand/crow-studio-logo.png"));
    if (!logoImg.isNull()) {
        setWindowIcon(QIcon(QPixmap::fromImage(logoImg)));
    }
    m_panel3DManager = std::make_unique<Panel3DManager>();
    resize(1680, 1020);

    StudioTheme::applyToApplication(qApp);

    m_autosaveTimer = new QTimer(this);
    m_autosaveTimer->setSingleShot(true);
    m_autosaveTimer->setInterval(750);

    buildMenus();
    buildStatusBar();
    buildCanvas();
    buildDockPanels();
    loadStudioProject();
    bindSession();
    refreshUi();

    setDockNestingEnabled(true);
}

MainWindow::~MainWindow() = default;

void MainWindow::buildMenus()
{
    auto *fileMenu = menuBar()->addMenu("&File");
    auto *newStoryAction = fileMenu->addAction("New Story");
    auto *new3DStarterAction = fileMenu->addAction("New 3D Starter Chapter");
    connect(new3DStarterAction, &QAction::triggered, this, [this]() {
        if (m_session) {
            m_session->loadCrowStudioStarterChapter();
        }
    });
    fileMenu->addAction("Open Story...");
    fileMenu->addSeparator();
    auto *importVrmAction = fileMenu->addAction("Import 3D Character (.vrm / .glb)...");
    connect(importVrmAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString vrmPath = QFileDialog::getOpenFileName(
            this,
            QStringLiteral("Import 3D Character (.vrm / .glb)"),
            QString(),
            QStringLiteral("VRM / glTF Models (*.vrm *.glb);;All Files (*.*)"));
        if (vrmPath.isEmpty()) return;
        if (m_panel3DManager) {
            m_panel3DManager->invalidateModel(vrmPath);
        }
        m_session->enable3DOnActivePanel(vrmPath);
        if (m_stage3DDock) {
            m_stage3DDock->show();
            m_stage3DDock->raise();
        }
    });
    fileMenu->addSeparator();
    m_saveAction = fileMenu->addAction("Save");
    m_saveAction->setShortcut(QKeySequence::Save);
    auto *saveCrowAction = fileMenu->addAction("Save Project (.crow)...");
    auto *openCrowAction = fileMenu->addAction("Open Project (.crow)...");
    connect(saveCrowAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString dbPath = QFileDialog::getSaveFileName(
            this,
            QStringLiteral("Save Crow Studio Project"),
            m_projectRootPath + QStringLiteral("/project.crow"),
            QStringLiteral("Crow Studio Project (*.crow);;All Files (*.*)"));
        if (dbPath.isEmpty()) return;
        QString err;
        if (CrowProjectDb::saveProject(
                dbPath,
                m_session->document(),
                m_session->activePageIndex(),
                m_session->activePanelIndex(),
                m_projectStore.blobsRootPath(),
                &err)) {
            QMessageBox::information(this, QStringLiteral("Save Project"),
                QStringLiteral("Saved Crow SQLite WAL project:\n%1").arg(dbPath));
        } else {
            QMessageBox::warning(this, QStringLiteral("Save Project"), err);
        }
    });
    connect(openCrowAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString dbPath = QFileDialog::getOpenFileName(
            this,
            QStringLiteral("Open Crow Studio Project"),
            m_projectRootPath,
            QStringLiteral("Crow Studio Project (*.crow);;All Files (*.*)"));
        if (dbPath.isEmpty()) return;
        StudioBootstrapState state;
        QString err;
        if (CrowProjectDb::loadProject(dbPath, &state, &err)) {
            m_session->replaceDocument(state.document, state.activePageIndex, state.activePanelIndex);
            refreshUi();
        } else {
            QMessageBox::warning(this, QStringLiteral("Open Project"), err);
        }
    });
    m_pinSnapshotAction = fileMenu->addAction("Pin Snapshot...");
    m_pinSnapshotAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    fileMenu->addSeparator();
    auto *openProjectAction = fileMenu->addAction("Open Project Folder");
    auto *openSnapshotsAction = fileMenu->addAction("Open Snapshots Folder");
    auto *openCrashesAction = fileMenu->addAction("Open Crash Dumps Folder");
    fileMenu->addSeparator();
    auto *importMaterialAction = fileMenu->addAction("Import Material (PNG)...");
    importMaterialAction->setShortcut(QKeySequence("Ctrl+Shift+I"));
    connect(importMaterialAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString filePath = QFileDialog::getOpenFileName(this, "Import Material", QString(), "Images (*.png *.jpg *.jpeg *.bmp)");
        if (filePath.isEmpty()) return;
        QFileInfo fi(filePath);
        MaterialAsset asset;
        asset.id = QString("asset-%1").arg(QDateTime::currentMSecsSinceEpoch());
        asset.name = fi.completeBaseName();
        asset.category = "Imported";
        asset.source = "User import";
        asset.filePath = filePath;
        asset.tags = {};
        asset.defaultScale = 1.0;
        asset.defaultRotation = 0.0;
        asset.defaultDepth = 0;
        asset.createdAt = QDateTime::currentDateTime();
        m_session->mutableDocument().materialAssets.append(asset);
        MaterialCard card;
        card.id = asset.id;
        card.name = asset.name;
        card.category = asset.category;
        card.source = asset.source;
        card.createdAt = asset.createdAt;
        m_session->mutableDocument().materials.append(card);
        refreshMaterialsDock();
        QMessageBox::information(this, "Imported", QString("Material '%1' added to library.").arg(asset.name));
    });
    auto *exportPdfAction = fileMenu->addAction("Export Print PDF");
    auto *exportPngAction = fileMenu->addAction("Export PNG");
    auto *exportPsdAction = fileMenu->addAction("Export Multi-Layer PSD (.psd)");
    auto *exportWebtoonAction = fileMenu->addAction("Export Webtoon Strip (800px Slices)...");
    auto *webtoonSimAction = fileMenu->addAction("Webtoon Smartphone Pacing Simulator...");
    fileMenu->addSeparator();
    auto *compliancePreflightAction = fileMenu->addAction("Clean-Room AI Compliance Preflight...");

    connect(exportPdfAction, &QAction::triggered, this, [this]() {
        ExportPipeline pipeline(m_session);
        pipeline.setPanel3DManager(m_panel3DManager.get());
        pipeline.setScreentoneLibrary(m_screentoneLibrary);
        const auto preflight = pipeline.runPreflight();
        if (!preflight.passed) {
            QMessageBox::warning(this, "Export", preflight.errors.join("\n"));
            return;
        }
        const QString outPath = QFileDialog::getSaveFileName(this, "Export Print PDF",
            m_projectRootPath + "/exports/page.pdf", "PDF Files (*.pdf)");
        if (outPath.isEmpty()) return;
        ExportProfile profile;
        profile.name = "Print PDF";
        profile.format = ExportFormat::Pdf;
        profile.dpi = 600;
        profile.exportAllPages = true;
        profile.outputDirectory = QFileInfo(outPath).absolutePath();
        QString err;
        if (pipeline.exportAllPages(profile, &err))
            QMessageBox::information(this, "Export", "PDF export complete.");
        else
            QMessageBox::warning(this, "Export", "Export failed: " + err);
    });
    connect(exportPngAction, &QAction::triggered, this, [this]() {
        ExportPipeline pipeline(m_session);
        pipeline.setPanel3DManager(m_panel3DManager.get());
        pipeline.setScreentoneLibrary(m_screentoneLibrary);
        const auto preflight = pipeline.runPreflight();
        if (!preflight.passed) {
            QMessageBox::warning(this, "Export", preflight.errors.join("\n"));
            return;
        }
        const QString outDir = QFileDialog::getExistingDirectory(this, "Export PNG Folder",
            m_projectRootPath + "/exports");
        if (outDir.isEmpty()) return;
        ExportProfile profile;
        profile.name = "PNG 600dpi";
        profile.format = ExportFormat::Png;
        profile.dpi = 600;
        profile.exportAllPages = true;
        profile.outputDirectory = outDir;
        QString err;
        if (pipeline.exportAllPages(profile, &err))
            QMessageBox::information(this, "Export", "PNG export complete.");
        else
            QMessageBox::warning(this, "Export", "Export failed: " + err);
    });
    connect(exportPsdAction, &QAction::triggered, this, [this]() {
        ExportPipeline pipeline(m_session);
        pipeline.setPanel3DManager(m_panel3DManager.get());
        pipeline.setScreentoneLibrary(m_screentoneLibrary);
        const auto preflight = pipeline.runPreflight();
        if (!preflight.passed) {
            QMessageBox::warning(this, "Export PSD", preflight.errors.join("\n"));
            return;
        }
        const QString outDir = QFileDialog::getExistingDirectory(this, "Export Multi-Layer PSD Folder",
            m_projectRootPath + "/exports");
        if (outDir.isEmpty()) return;
        ExportProfile profile;
        profile.name = "Multi-Layer PSD 600dpi";
        profile.format = ExportFormat::Psd;
        profile.dpi = 600;
        profile.exportAllPages = true;
        profile.outputDirectory = outDir;
        QString err;
        if (pipeline.exportAllPages(profile, &err))
            QMessageBox::information(this, "Export PSD", "Layered PSD export complete.");
        else
            QMessageBox::warning(this, "Export PSD", "Export failed: " + err);
    });
    connect(exportWebtoonAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString outDir = QFileDialog::getExistingDirectory(
            this,
            QStringLiteral("Export Webtoon 800px Vertical Strip"),
            m_projectRootPath + QStringLiteral("/exports/webtoon"));
        if (outDir.isEmpty()) return;
        const WebtoonExportResult res = WebtoonExporter::exportVerticalStrip(m_session, m_panel3DManager.get(), outDir);
        if (res.success) {
            QMessageBox::information(
                this,
                QStringLiteral("Webtoon Export"),
                QStringLiteral("Exported %1 smart-cut JPEG slice(s) (800px wide, %2px total height) to:\n%3")
                    .arg(res.sliceCount)
                    .arg(res.totalStitchedHeight)
                    .arg(outDir));
        } else {
            QMessageBox::warning(this, QStringLiteral("Webtoon Export"), res.errorMessage);
        }
    });
    connect(webtoonSimAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        WebtoonPreviewDialog dlg(m_session, m_panel3DManager.get(), this);
        dlg.exec();
    });
    connect(compliancePreflightAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const CleanRoomCertificate cert = CompliancePreflight::auditDocument(
            m_session->document(),
            m_session->readingDirection() == ReadingDirection::VerticalScroll
                ? TargetPlatform::WebtoonCanvas
                : TargetPlatform::ShonenJumpPlus);
        const QMessageBox::StandardButton choice = QMessageBox::question(
            this,
            QStringLiteral("Clean-Room AI Compliance Preflight"),
            cert.toMarkdown() + QStringLiteral("\nSave JSON + Markdown Clean-Room Certificate files?"),
            QMessageBox::Save | QMessageBox::Close,
            QMessageBox::Save);
        if (choice == QMessageBox::Save) {
            const QString outDir = QFileDialog::getExistingDirectory(
                this,
                QStringLiteral("Save Clean-Room Certificate"),
                m_projectRootPath + QStringLiteral("/exports"));
            if (!outDir.isEmpty()) {
                QString err;
                const bool okJ = CompliancePreflight::exportCertificateJson(cert, outDir + QStringLiteral("/cleanroom_certificate.json"), &err);
                const bool okM = CompliancePreflight::exportCertificateMarkdown(cert, outDir + QStringLiteral("/cleanroom_certificate.md"), &err);
                if (okJ && okM) {
                    QMessageBox::information(this, QStringLiteral("Clean-Room Certificate"),
                        QStringLiteral("Saved cleanroom_certificate.json and cleanroom_certificate.md to:\n%1").arg(outDir));
                } else {
                    QMessageBox::warning(this, QStringLiteral("Clean-Room Certificate"), err);
                }
            }
        }
    });

    connect(openProjectAction, &QAction::triggered, this, &MainWindow::openProjectFolder);
    connect(openSnapshotsAction, &QAction::triggered, this, &MainWindow::openSnapshotsFolder);
    connect(openCrashesAction, &QAction::triggered, this, &MainWindow::openCrashDumpsFolder);

    auto *editMenu = menuBar()->addMenu("&Edit");
    m_undoAction = editMenu->addAction("Undo");
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_redoAction = editMenu->addAction("Redo");
    m_redoAction->setShortcut(QKeySequence::Redo);
    editMenu->addSeparator();
    auto *deleteSelectionAction = editMenu->addAction("Delete Selection");
    deleteSelectionAction->setShortcut(QKeySequence(Qt::Key_Delete));
    editMenu->addSeparator();
    auto *bringForwardAction = editMenu->addAction("Bring Forward");
    bringForwardAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketRight));
    auto *sendBackwardAction = editMenu->addAction("Send Back");
    sendBackwardAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));
    auto *preferencesAction = editMenu->addAction("Preferences...");
    connect(preferencesAction, &QAction::triggered, this, [this]() {
        QMessageBox::information(this, "Preferences",
            "Preferences dialog coming soon.\n\n"
            "Current settings are stored in the project session file.");
    });

    auto *pageMenu = menuBar()->addMenu("&Page");
    auto *addPageAction = pageMenu->addAction("Add Page");
    auto *duplicatePageAction = pageMenu->addAction("Duplicate Page");
    auto *splitPanelAction = pageMenu->addAction("Split Panel");
    auto *slantSplitAction = pageMenu->addAction("Slant-Split Panel (Action Cut)");
    slantSplitAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K));
    connect(slantSplitAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->slantSplitActivePanel(0.07);
    });
    pageMenu->addSeparator();
    m_applyTemplateAction = pageMenu->addAction("Apply Panel Template...");
    m_applyTemplateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    m_customizeLayoutAction = pageMenu->addAction("Customize Current Layout...");
    m_enterTemplateEditAction = pageMenu->addAction("Enter Template Edit Mode");
    m_exitTemplateEditAction = pageMenu->addAction("Exit Template Edit Mode");
    m_saveAsCustomAction = pageMenu->addAction("Save Current Layout as Custom...");

    auto *castMenu = menuBar()->addMenu("&Cast");
    m_newCharacterAction = castMenu->addAction("New Character...");
    m_newCharacterAction->setShortcut(QKeySequence("Ctrl+Shift+N"));
    connect(m_newCharacterAction, &QAction::triggered, this, &MainWindow::newCharacterFromDialog);
    m_newCharacterFromLibraryAction = castMenu->addAction("New Character from Library...");
    m_newCharacterFromLibraryAction->setShortcut(QKeySequence("Ctrl+Shift+C"));
    connect(m_newCharacterFromLibraryAction, &QAction::triggered, this, &MainWindow::showCastLibraryDialog);
    m_removeCharacterAction = castMenu->addAction("Remove Character");
    connect(m_removeCharacterAction, &QAction::triggered, this, &MainWindow::removeActiveCharacter);
    castMenu->addSeparator();
    m_generatePoseBankAction = castMenu->addAction("Generate Pose Bank (no cloud)");
    connect(m_generatePoseBankAction, &QAction::triggered, this, &MainWindow::generatePoseBankForActive);
    m_openCharacterInspectorAction = castMenu->addAction("Open Character Lock Inspector");
    connect(m_openCharacterInspectorAction, &QAction::triggered, this, &MainWindow::openCharacterLockInspector);
    castMenu->addSeparator();
    m_applyBalloonStyleAction = castMenu->addAction("Apply Balloon Style...");
    m_applyBalloonStyleAction->setShortcut(QKeySequence("Ctrl+Shift+B"));
    connect(m_applyBalloonStyleAction, &QAction::triggered, this, &MainWindow::showBalloonStyleDialog);
    m_applyBalloonStyleToAllAction = castMenu->addAction("Apply Balloon Style to All on Page");
    connect(m_applyBalloonStyleToAllAction, &QAction::triggered, this, &MainWindow::applyBalloonStyleToAllOnPage);
    m_resetBalloonStyleAction = castMenu->addAction("Reset Active Balloon Style");
    connect(m_resetBalloonStyleAction, &QAction::triggered, this, &MainWindow::resetActiveBalloonStyle);
    m_saveBalloonAsCustomAction = castMenu->addAction("Save Active Balloon as Custom...");
    connect(m_saveBalloonAsCustomAction, &QAction::triggered, this, &MainWindow::saveActiveBalloonAsCustom);
    castMenu->addSeparator();
    m_applyTextStyleAction = castMenu->addAction("Apply Text Style...");
    m_applyTextStyleAction->setShortcut(QKeySequence("Ctrl+Shift+Y"));
    connect(m_applyTextStyleAction, &QAction::triggered, this, &MainWindow::showTextStyleDialog);
    m_resetTextStyleAction = castMenu->addAction("Reset Active Balloon Text");
    connect(m_resetTextStyleAction, &QAction::triggered, this, &MainWindow::resetActiveBalloonText);
    m_saveTextStyleAsCustomAction = castMenu->addAction("Save Active Balloon Text as Custom...");
    connect(m_saveTextStyleAsCustomAction, &QAction::triggered, this, &MainWindow::saveActiveTextStyleAsCustom);

    auto *materialsMenu = menuBar()->addMenu("&Materials");
    materialsMenu->addAction("Import Material...");
    materialsMenu->addAction("Generate Missing Asset");
    materialsMenu->addSeparator();
    m_applyScreentoneAction = materialsMenu->addAction("Apply Screentone...");
    m_applyScreentoneAction->setShortcut(QKeySequence("Ctrl+Shift+G"));
    connect(m_applyScreentoneAction, &QAction::triggered, this, &MainWindow::showScreentoneDialog);
    m_applyScreentoneToAllAction = materialsMenu->addAction("Apply Screentone to All on Page");
    connect(m_applyScreentoneToAllAction, &QAction::triggered, this, &MainWindow::applyScreentoneToAllOnPage);
    m_resetScreentoneAction = materialsMenu->addAction("Reset Active Panel Tone");
    connect(m_resetScreentoneAction, &QAction::triggered, this, &MainWindow::resetActiveTone);
    m_saveScreentoneAsCustomAction = materialsMenu->addAction("Save Active Panel Tone as Custom...");
    connect(m_saveScreentoneAsCustomAction, &QAction::triggered, this, &MainWindow::saveActiveToneAsCustom);
    materialsMenu->addSeparator();
    m_addSfxMaterialAction = materialsMenu->addAction("Add SFX from Library...");
    m_addSfxMaterialAction->setShortcut(QKeySequence("Ctrl+Shift+S"));
    connect(m_addSfxMaterialAction, &QAction::triggered, this, &MainWindow::showAddSfxDialog);
    m_applySfxMaterialAction = materialsMenu->addAction("Apply SFX to Armed Material...");
    connect(m_applySfxMaterialAction, &QAction::triggered, this, &MainWindow::showApplySfxDialog);
    m_resetSfxAction = materialsMenu->addAction("Reset Active SFX");
    connect(m_resetSfxAction, &QAction::triggered, this, &MainWindow::resetActiveSfx);
    m_saveSfxAsCustomAction = materialsMenu->addAction("Save Active SFX as Custom...");
    connect(m_saveSfxAsCustomAction, &QAction::triggered, this, &MainWindow::saveActiveSfxAsCustom);

    auto *assistMenu = menuBar()->addMenu("&Assist");
    auto *polishPanelAction = assistMenu->addAction("Polish Panel");
    connect(polishPanelAction, &QAction::triggered, this, [this]() {
        if (m_session->activePageIndex() < 0) {
            QMessageBox::information(this, "Polish Panel", "No active page selected.");
            return;
        }
        m_session->dispatchAssistJob("polish-panel");
    });
    auto *naturalizePoseAction = assistMenu->addAction("Naturalize Pose");
    connect(naturalizePoseAction, &QAction::triggered, this, &MainWindow::naturalizePoseForActive);
    auto *parseStorySceneAction = assistMenu->addAction("Parse Story Scene");
    connect(parseStorySceneAction, &QAction::triggered, this, [this]() {
        QMessageBox::information(this, "Parse Story Scene",
            "Story scene parsing will analyze the active page's dialogue and composition\n"
            "to suggest panel splits and balloon placement.");
    });

    auto *windowMenu = menuBar()->addMenu("&Window");
    m_resetWorkspaceAction = windowMenu->addAction("Reset Workspace");
    connect(m_resetWorkspaceAction, &QAction::triggered, m_session, &StudioSession::resetViewState);
    auto *refWinAction = windowMenu->addAction("Floating Reference Image Window...");
    refWinAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
    connect(refWinAction, &QAction::triggered, this, [this]() {
        if (!m_referenceWindow) {
            m_referenceWindow = new ReferenceWindow(m_session, m_panel3DManager.get(), this);
        }
        m_referenceWindow->show();
        m_referenceWindow->raise();
        m_referenceWindow->activateWindow();
    });

    auto *viewMenu = menuBar()->addMenu("&View");
    m_viewShowBleed = viewMenu->addAction("Show Bleed");
    m_viewShowSafe = viewMenu->addAction("Show Safe Marks");
    m_viewShowHeading = viewMenu->addAction("Show Page Heading");
    m_viewShowRulers = viewMenu->addAction("Show Rulers");
    m_viewShowGuides = viewMenu->addAction("Show Guide Cross");
    viewMenu->addSeparator();
    m_viewShowPanelFrames = viewMenu->addAction("Show Panel Frames");
    m_viewShowDialogue = viewMenu->addAction("Show Dialogue");
    m_viewShowTone = viewMenu->addAction("Show Tone");
    m_viewShowCastLabels = viewMenu->addAction("Show Cast Labels");
    auto *perspMenu = viewMenu->addMenu("Perspective Rulers");
    auto *perspGroup = new QActionGroup(this);
    perspGroup->setExclusive(true);
    m_perspOffAction = perspMenu->addAction("Off");
    m_persp1PtAction = perspMenu->addAction("1-Point Perspective");
    m_persp2PtAction = perspMenu->addAction("2-Point Perspective");
    m_persp2PtAction->setShortcut(QKeySequence("Ctrl+Shift+P"));
    m_persp3PtAction = perspMenu->addAction("3-Point Perspective");
    for (QAction *pa : {m_perspOffAction, m_persp1PtAction, m_persp2PtAction, m_persp3PtAction}) {
        pa->setCheckable(true);
        perspGroup->addAction(pa);
    }
    perspMenu->addSeparator();
    m_perspSnapAction = perspMenu->addAction("Snap Pencil / Ink Strokes");
    m_perspSnapAction->setCheckable(true);
    m_perspSnapAction->setChecked(true);
    connect(m_perspOffAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        PerspectiveRulerConfig pr = m_session->activePagePerspectiveRuler();
        pr.enabled = false;
        m_session->setActivePagePerspectiveRuler(pr, true);
    });
    connect(m_persp1PtAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        PerspectiveRulerConfig pr = m_session->activePagePerspectiveRuler();
        pr.enabled = true;
        pr.pointCount = 1;
        pr.vp1 = QPointF(0.50, pr.horizonY);
        m_session->setActivePagePerspectiveRuler(pr, true);
    });
    connect(m_persp2PtAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->togglePerspectiveRuler(2);
    });
    connect(m_persp3PtAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        PerspectiveRulerConfig pr = m_session->activePagePerspectiveRuler();
        pr.enabled = true;
        pr.pointCount = 3;
        m_session->setActivePagePerspectiveRuler(pr, true);
    });
    connect(m_perspSnapAction, &QAction::toggled, this, [this](bool v) {
        if (!m_session) return;
        PerspectiveRulerConfig pr = m_session->activePagePerspectiveRuler();
        if (pr.snapStrokes != v) {
            pr.snapStrokes = v;
            m_session->setActivePagePerspectiveRuler(pr, true);
        }
    });
    viewMenu->addSeparator();
    auto *viewModeGroup = new QActionGroup(this);
    viewModeGroup->setExclusive(true);
    m_viewSinglePageAction = viewMenu->addAction("Single Page View");
    m_viewSinglePageAction->setCheckable(true);
    m_viewSinglePageAction->setChecked(true);
    m_viewSinglePageAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_1));
    viewModeGroup->addAction(m_viewSinglePageAction);

    m_viewSpreadAction = viewMenu->addAction("2-Page Spread View");
    m_viewSpreadAction->setCheckable(true);
    m_viewSpreadAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_2));
    viewModeGroup->addAction(m_viewSpreadAction);

    m_viewStoryboardAction = viewMenu->addAction("Chapter Storyboard Wall");
    m_viewStoryboardAction->setCheckable(true);
    m_viewStoryboardAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_3));
    viewModeGroup->addAction(m_viewStoryboardAction);
    auto *viewPhoneSimAction = viewMenu->addAction("Webtoon Smartphone Pacing Simulator...");
    viewPhoneSimAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_4));
    connect(viewPhoneSimAction, &QAction::triggered, webtoonSimAction, &QAction::trigger);

    connect(m_viewSinglePageAction, &QAction::triggered, this, [this]() {
        if (m_canvas) m_canvas->setViewMode(PageCanvas::CanvasViewMode::SinglePage);
        if (m_centerStack && m_canvas) m_centerStack->setCurrentWidget(m_canvas);
    });
    connect(m_viewSpreadAction, &QAction::triggered, this, [this]() {
        if (m_canvas) m_canvas->setViewMode(PageCanvas::CanvasViewMode::TwoPageSpread);
        if (m_centerStack && m_canvas) m_centerStack->setCurrentWidget(m_canvas);
    });
    connect(m_viewStoryboardAction, &QAction::triggered, this, [this]() {
        if (m_centerStack && m_storyboardWall) m_centerStack->setCurrentWidget(m_storyboardWall);
        if (m_storyboardWall) m_storyboardWall->rebuildThumbnails();
    });
    viewMenu->addSeparator();
    m_viewToggle3DStage = viewMenu->addAction("Show 3D Stage & LT Dock");
    m_viewToggle3DStage->setCheckable(true);
    m_viewToggle3DStage->setChecked(true);
    m_viewToggleAiDock = viewMenu->addAction("Show Local AI Studio Dock");
    m_viewToggleAiDock->setCheckable(true);
    m_viewToggleAiDock->setChecked(true);
    auto *dirMenu = viewMenu->addMenu("Reading Direction");
    m_readingDirRtlAction = dirMenu->addAction("RTL (Manga)");
    m_readingDirLtrAction = dirMenu->addAction("LTR (Comic)");
    m_readingDirWebtoonAction = dirMenu->addAction("Vertical Scroll (Webtoon)");
    for (QAction *a : { m_readingDirRtlAction, m_readingDirLtrAction, m_readingDirWebtoonAction }) {
        a->setCheckable(true);
    }
    connect(m_readingDirRtlAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->setReadingDirection(ReadingDirection::Rtl);
    });
    connect(m_readingDirLtrAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->setReadingDirection(ReadingDirection::Ltr);
    });
    connect(m_readingDirWebtoonAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->setReadingDirection(ReadingDirection::VerticalScroll);
    });

    for (QAction *action : { m_viewShowBleed, m_viewShowSafe, m_viewShowHeading,
                              m_viewShowRulers, m_viewShowGuides, m_viewShowPanelFrames,
                              m_viewShowDialogue, m_viewShowTone, m_viewShowCastLabels }) {
        action->setCheckable(true);
    }
    connect(m_viewShowBleed, &QAction::toggled, m_session, &StudioSession::setViewShowBleed);
    connect(m_viewShowSafe, &QAction::toggled, m_session, &StudioSession::setViewShowSafe);
    connect(m_viewShowHeading, &QAction::toggled, m_session, &StudioSession::setViewShowHeading);
    connect(m_viewShowRulers, &QAction::toggled, m_session, &StudioSession::setViewShowRulers);
    connect(m_viewShowGuides, &QAction::toggled, m_session, &StudioSession::setViewShowGuides);
    connect(m_viewShowPanelFrames, &QAction::toggled, m_session, &StudioSession::setViewShowPanelFrames);
    connect(m_viewShowDialogue, &QAction::toggled, m_session, &StudioSession::setViewShowDialogue);
    connect(m_viewShowTone, &QAction::toggled, m_session, &StudioSession::setViewShowTone);
    connect(m_viewShowCastLabels, &QAction::toggled, m_session, &StudioSession::setViewShowCastLabels);

    /* ===== Top Studio Command Bar (Brand, History, View Modes, Quick Export) ===== */
    m_undoAction->setIcon(StudioIcons::icon(StudioIconId::Undo, 18));
    m_redoAction->setIcon(StudioIcons::icon(StudioIconId::Redo, 18));
    m_viewSinglePageAction->setIcon(StudioIcons::icon(StudioIconId::SinglePage, 18));
    m_viewSinglePageAction->setIconText(QStringLiteral("Single"));
    m_viewSpreadAction->setIcon(StudioIcons::icon(StudioIconId::TwoPageSpread, 18));
    m_viewSpreadAction->setIconText(QStringLiteral("Spread"));
    m_viewStoryboardAction->setIcon(StudioIcons::icon(StudioIconId::StoryboardWall, 18));
    m_viewStoryboardAction->setIconText(QStringLiteral("Storyboard"));
    m_viewToggle3DStage->setIcon(StudioIcons::icon(StudioIconId::Stage3D, 18));
    m_viewToggle3DStage->setIconText(QStringLiteral("3D Stage"));
    m_viewToggleAiDock->setIcon(StudioIcons::icon(StudioIconId::AiSpark, 18));
    m_viewToggleAiDock->setIconText(QStringLiteral("AI Studio"));
    exportWebtoonAction->setIcon(StudioIcons::icon(StudioIconId::ExportWebtoon, 18));
    exportWebtoonAction->setIconText(QStringLiteral("Webtoon"));
    exportPsdAction->setIcon(StudioIcons::icon(StudioIconId::ExportPsd, 18));
    exportPsdAction->setIconText(QStringLiteral("PSD"));
    compliancePreflightAction->setIcon(StudioIcons::icon(StudioIconId::ComplianceShield, 18));
    compliancePreflightAction->setIconText(QStringLiteral("Clean-Room"));

    auto *topCommandBar = addToolBar(QStringLiteral("Studio Command"));
    topCommandBar->setObjectName(QStringLiteral("studioCommandBar"));
    topCommandBar->setMovable(false);
    topCommandBar->setIconSize(QSize(18, 18));
    topCommandBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    auto *brandPill = new QWidget(topCommandBar);
    auto *brandLay = new QHBoxLayout(brandPill);
    brandLay->setContentsMargins(6, 2, 10, 2);
    brandLay->setSpacing(6);
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr) {
        const QImage brandImg = Render3D::WicImageCodec::loadFromFile(QStringLiteral(":/brand/crow-studio-logo.png"));
        if (!brandImg.isNull()) {
            auto *logoLbl = new QLabel(brandPill);
            logoLbl->setPixmap(QPixmap::fromImage(brandImg).scaled(22, 22, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            brandLay->addWidget(logoLbl);
        }
    }
    auto *brandText = new QLabel(QStringLiteral("CROW STUDIO"), brandPill);
    brandText->setStyleSheet(QStringLiteral("QLabel { color: #eef1f6; font-weight: 800; font-size: 9pt; letter-spacing: 1px; }"));
    brandLay->addWidget(brandText);
    topCommandBar->addWidget(brandPill);

    topCommandBar->addSeparator();
    topCommandBar->addAction(m_undoAction);
    topCommandBar->addAction(m_redoAction);
    topCommandBar->addSeparator();
    topCommandBar->addAction(m_viewSinglePageAction);
    topCommandBar->addAction(m_viewSpreadAction);
    topCommandBar->addAction(m_viewStoryboardAction);
    topCommandBar->addSeparator();
    topCommandBar->addAction(m_viewToggle3DStage);
    topCommandBar->addAction(m_viewToggleAiDock);
    topCommandBar->addSeparator();
    topCommandBar->addAction(exportWebtoonAction);
    topCommandBar->addAction(exportPsdAction);
    topCommandBar->addAction(compliancePreflightAction);
    topCommandBar->addSeparator();
    auto *inspectToolbarAction = topCommandBar->addAction(StudioIcons::icon(StudioIconId::Inspect, 18), QStringLiteral("Inspect"));
    connect(inspectToolbarAction, &QAction::triggered, this, &MainWindow::refreshInspectorDock);
    auto *polishToolbarAction = topCommandBar->addAction(StudioIcons::icon(StudioIconId::Polish, 18), QStringLiteral("Polish"));
    connect(polishToolbarAction, &QAction::triggered, this, &MainWindow::refreshPolishDock);

    /* ===== Left Vertical Drawing Tool Rail (2x HiDPI Vector Icons) ===== */
    auto *mainToolbar = new QToolBar(QStringLiteral("Tools"), this);
    mainToolbar->setObjectName(QStringLiteral("drawingToolRail"));
    mainToolbar->setMovable(false);
    mainToolbar->setOrientation(Qt::Vertical);
    mainToolbar->setIconSize(QSize(22, 22));
    mainToolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    addToolBar(Qt::LeftToolBarArea, mainToolbar);

    auto *toolGroup = new QActionGroup(this);
    toolGroup->setExclusive(true);

    auto *selectToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Select, 22), QStringLiteral("Select"));
    selectToolAction->setToolTip(QStringLiteral("Select / Transform (1)"));
    selectToolAction->setCheckable(true);
    selectToolAction->setChecked(true);
    toolGroup->addAction(selectToolAction);

    auto *panelToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Panel, 22), QStringLiteral("Panel"));
    panelToolAction->setToolTip(QStringLiteral("Draw Manga Panel Frame (2)"));
    panelToolAction->setCheckable(true);
    toolGroup->addAction(panelToolAction);

    auto *balloonToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Balloon, 22), QStringLiteral("Balloon"));
    balloonToolAction->setToolTip(QStringLiteral("Speech Balloon Tool (3)"));
    balloonToolAction->setCheckable(true);
    toolGroup->addAction(balloonToolAction);

    auto *textToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Text, 22), QStringLiteral("Text"));
    textToolAction->setToolTip(QStringLiteral("Dialogue & Furigana Text (4)"));
    textToolAction->setCheckable(true);
    toolGroup->addAction(textToolAction);

    auto *toneToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Tone, 22), QStringLiteral("Tone"));
    toneToolAction->setToolTip(QStringLiteral("Apply Screentone (5)"));
    toneToolAction->setCheckable(true);
    toolGroup->addAction(toneToolAction);

    mainToolbar->addSeparator();
    auto *pencilToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Pencil, 22), QStringLiteral("Pencil"));
    pencilToolAction->setToolTip(QStringLiteral("Blue / Graphite Pencil (6)"));
    pencilToolAction->setCheckable(true);
    pencilToolAction->setShortcut(QKeySequence("6"));
    pencilToolAction->setShortcutContext(Qt::ApplicationShortcut);
    toolGroup->addAction(pencilToolAction);

    auto *inkToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::InkPen, 22), QStringLiteral("Ink"));
    inkToolAction->setToolTip(QStringLiteral("Japanese G-Pen Ink (7)"));
    inkToolAction->setCheckable(true);
    inkToolAction->setShortcut(QKeySequence("7"));
    inkToolAction->setShortcutContext(Qt::ApplicationShortcut);
    toolGroup->addAction(inkToolAction);

    auto *eraserToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Eraser, 22), QStringLiteral("Eraser"));
    eraserToolAction->setToolTip(QStringLiteral("Eraser / Vector Trim (8)"));
    eraserToolAction->setCheckable(true);
    eraserToolAction->setShortcut(QKeySequence("8"));
    eraserToolAction->setShortcutContext(Qt::ApplicationShortcut);
    toolGroup->addAction(eraserToolAction);

    auto *vectorTrimAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::VectorTrim, 22), QStringLiteral("Vector Trim"));
    vectorTrimAction->setCheckable(true);
    vectorTrimAction->setChecked(m_session ? m_session->vectorEraseMode() : true);
    vectorTrimAction->setToolTip(QStringLiteral("Vector Erase Up To Intersection (Clipper2)"));
    connect(vectorTrimAction, &QAction::toggled, this, [this](bool checked) {
        if (m_session) {
            m_session->setVectorEraseMode(checked);
        }
    });

    auto *eyedropperToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Eyedropper, 22), QStringLiteral("Eyedropper"));
    eyedropperToolAction->setToolTip(QStringLiteral("Color / Tone Eyedropper (9)"));
    eyedropperToolAction->setCheckable(true);
    eyedropperToolAction->setShortcut(QKeySequence("9"));
    eyedropperToolAction->setShortcutContext(Qt::ApplicationShortcut);
    toolGroup->addAction(eyedropperToolAction);

    connect(newStoryAction, &QAction::triggered, m_session, &StudioSession::resetToDefaultStory);
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::persistStudioProject);
    connect(m_pinSnapshotAction, &QAction::triggered, this, &MainWindow::pinSnapshot);
    connect(m_undoAction, &QAction::triggered, m_session, &StudioSession::undo);
    connect(m_redoAction, &QAction::triggered, m_session, &StudioSession::redo);
    connect(addPageAction, &QAction::triggered, m_session, &StudioSession::addPage);
    connect(duplicatePageAction, &QAction::triggered, m_session, &StudioSession::duplicateActivePage);
    connect(splitPanelAction, &QAction::triggered, m_session, &StudioSession::splitActivePanel);
    connect(deleteSelectionAction, &QAction::triggered, m_session, &StudioSession::deleteSelection);
    connect(bringForwardAction, &QAction::triggered, m_session, &StudioSession::bringSelectedObjectForward);
    connect(sendBackwardAction, &QAction::triggered, m_session, &StudioSession::sendSelectedObjectBackward);
    connect(selectToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Select); });
    connect(panelToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Panel); });
    connect(balloonToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Balloon); });
    connect(textToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Text); });
    connect(toneToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Tone); });
    connect(pencilToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Pencil); });
    connect(inkToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Ink); });
    connect(eraserToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Eraser); });
    connect(eyedropperToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Eyedropper); });
}

void MainWindow::buildStatusBar()
{
    m_statusSummary = new QLabel(this);
    statusBar()->addPermanentWidget(m_statusSummary, 1);

    m_zoomLabel = new QLabel(QStringLiteral("Zoom: 100%"), this);
    m_zoomLabel->setMinimumWidth(110);
    statusBar()->addPermanentWidget(m_zoomLabel);

    auto *brushSizeLabel = new QLabel(QStringLiteral("Brush:"), this);
    statusBar()->addPermanentWidget(brushSizeLabel);
    m_brushSizeSpin = new QDoubleSpinBox(this);
    m_brushSizeSpin->setRange(0.5, 50.0);
    m_brushSizeSpin->setValue(2.0);
    m_brushSizeSpin->setSingleStep(0.5);
    m_brushSizeSpin->setDecimals(1);
    m_brushSizeSpin->setMinimumWidth(98);
    m_brushSizeSpin->setSuffix("px");
    statusBar()->addPermanentWidget(m_brushSizeSpin);
    connect(m_brushSizeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double value) { if (m_canvas) m_canvas->setBrushSize(value); });
}

void MainWindow::buildCanvas()
{
    m_centerStack = new QStackedWidget(this);

    m_canvas = new PageCanvas(m_centerStack);
    m_canvas->setSession(m_session);
    m_canvas->setPanel3DManager(m_panel3DManager.get());
    connect(m_canvas, &PageCanvas::zoomChanged, this, &MainWindow::handleZoomChanged);
    connect(m_canvas, &PageCanvas::brushSizeChanged, this, [this](qreal size) {
        if (m_brushSizeSpin) m_brushSizeSpin->setValue(size);
    });

    m_storyboardWall = new StoryboardWallWidget(m_centerStack);
    m_storyboardWall->setContext(m_session, m_panel3DManager.get());
    connect(m_storyboardWall, &StoryboardWallWidget::openPageRequested, this, [this](int pageIndex) {
        if (m_session) {
            m_session->selectPage(pageIndex);
        }
        if (m_canvas) {
            m_canvas->setViewMode(PageCanvas::CanvasViewMode::SinglePage);
        }
        if (m_centerStack && m_canvas) {
            m_centerStack->setCurrentWidget(m_canvas);
        }
        if (m_viewSinglePageAction) {
            const QSignalBlocker b(m_viewSinglePageAction);
            m_viewSinglePageAction->setChecked(true);
        }
    });

    m_centerStack->addWidget(m_canvas);
    m_centerStack->addWidget(m_storyboardWall);
    setCentralWidget(m_centerStack);
}

void MainWindow::buildDockPanels()
{
    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);

    auto *pagesDock = createListDock("Pages", &m_pagesList);
    addDockWidget(Qt::LeftDockWidgetArea, pagesDock);

    auto *castDock = createListDock("Cast", &m_castList);
    addDockWidget(Qt::LeftDockWidgetArea, castDock);
    tabifyDockWidget(pagesDock, castDock);
    connect(m_castList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        if (!m_session || !item) return;
        int idx = m_castList->row(item);
        m_session->selectCharacter(idx);
        refreshCharacterEditorControls();
        if (m_characterEditorWidget) m_characterEditorWidget->setVisible(true);
    });

    auto *materialsDock = createListDock("Materials", &m_materialsList);
    addDockWidget(Qt::LeftDockWidgetArea, materialsDock);
    tabifyDockWidget(pagesDock, materialsDock);
    m_materialsList->setDragEnabled(true);
    m_materialsList->setDragDropMode(QAbstractItemView::DragOnly);
    m_materialsList->setDefaultDropAction(Qt::CopyAction);

    auto *projectDock = createTextDock("Project", &m_projectText);
    addDockWidget(Qt::LeftDockWidgetArea, projectDock);
    tabifyDockWidget(pagesDock, projectDock);

    auto *storyDock = new QDockWidget(QStringLiteral("Story"), this);
    storyDock->setObjectName(QStringLiteral("storyDock"));
    auto *storyWidget = new QWidget(this);
    auto *storyLayout = new QVBoxLayout(storyWidget);
    storyLayout->setContentsMargins(4, 4, 4, 4);

    storyLayout->addWidget(new QLabel(QStringLiteral("Logline:"), storyWidget));
    m_storyLoglineEdit = new QTextEdit(storyWidget);
    m_storyLoglineEdit->setMaximumHeight(60);
    m_storyLoglineEdit->setPlaceholderText(QStringLiteral("Enter story logline..."));
    storyLayout->addWidget(m_storyLoglineEdit);

    storyLayout->addWidget(new QLabel(QStringLiteral("Page notes:"), storyWidget));
    m_storyPageNotesEdit = new QTextEdit(storyWidget);
    m_storyPageNotesEdit->setMaximumHeight(60);
    m_storyPageNotesEdit->setPlaceholderText(QStringLiteral("Notes for current page..."));
    storyLayout->addWidget(m_storyPageNotesEdit);

    m_storyBeatHeaderLabel = new QLabel(QStringLiteral("Panel beats:"), storyWidget);
    storyLayout->addWidget(m_storyBeatHeaderLabel);
    m_storyBeatList = new QListWidget(storyWidget);
    m_storyBeatList->setMinimumHeight(100);
    storyLayout->addWidget(m_storyBeatList);

    storyLayout->addWidget(new QLabel(QStringLiteral("Composition hint:"), storyWidget));
    m_storyCompositionHintEdit = new QTextEdit(storyWidget);
    m_storyCompositionHintEdit->setMaximumHeight(50);
    m_storyCompositionHintEdit->setPlaceholderText(QStringLiteral("AI composition suggestion for active panel..."));
    storyLayout->addWidget(m_storyCompositionHintEdit);

    m_storyApplyHintButton = new QPushButton(QStringLiteral("Apply Hint to Panel"), storyWidget);
    storyLayout->addWidget(m_storyApplyHintButton);

    storyDock->setWidget(storyWidget);
    addDockWidget(Qt::LeftDockWidgetArea, storyDock);
    tabifyDockWidget(pagesDock, storyDock);

    auto *inspectorDock = createTextDock("Inspector", &m_inspectorText);
    addDockWidget(Qt::RightDockWidgetArea, inspectorDock);

    auto *inspectorContainer = new QWidget(inspectorDock);
    auto *inspectorLayout = new QVBoxLayout(inspectorContainer);
    inspectorLayout->setContentsMargins(0, 0, 0, 0);
    inspectorLayout->setSpacing(0);
    inspectorLayout->addWidget(m_inspectorText, 1);

    m_templateEditorWidget = new QWidget(inspectorContainer);
    m_templateEditorWidget->setObjectName("TemplateEditorWidget");
    m_templateEditorWidget->setVisible(false);
    auto *editorLayout = new QVBoxLayout(m_templateEditorWidget);
    editorLayout->setContentsMargins(8, 8, 8, 8);
    editorLayout->setSpacing(6);
    auto *editorTitle = new QLabel(QStringLiteral("Template editor"), m_templateEditorWidget);
    QFont titleFont = editorTitle->font();
    titleFont.setBold(true);
    titleFont.setPointSize(11);
    editorTitle->setFont(titleFont);
    editorLayout->addWidget(editorTitle);

    auto *gutterRow = new QHBoxLayout();
    auto *gutterLabel = new QLabel(QStringLiteral("Gutter (0..1)"), m_templateEditorWidget);
    m_gutterSpinBox = new QDoubleSpinBox(m_templateEditorWidget);
    m_gutterSpinBox->setDecimals(3);
    m_gutterSpinBox->setRange(0.0, 0.20);
    m_gutterSpinBox->setSingleStep(0.002);
    m_gutterSpinBox->setValue(0.02);
    connect(m_gutterSpinBox, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &MainWindow::handleGutterChanged);
    gutterRow->addWidget(gutterLabel);
    gutterRow->addWidget(m_gutterSpinBox, 1);
    editorLayout->addLayout(gutterRow);

    auto *buttonRow = new QHBoxLayout();
    m_saveAsCustomButton = new QPushButton(QStringLiteral("Save as custom..."), m_templateEditorWidget);
    connect(m_saveAsCustomButton, &QPushButton::clicked, this, &MainWindow::promptSaveAsCustom);
    m_exitTemplateEditButton = new QPushButton(QStringLiteral("Exit"), m_templateEditorWidget);
    connect(m_exitTemplateEditButton, &QPushButton::clicked, this, &MainWindow::exitTemplateEditMode);
    buttonRow->addWidget(m_saveAsCustomButton);
    buttonRow->addWidget(m_exitTemplateEditButton);
    editorLayout->addLayout(buttonRow);

    auto *editorHint = new QLabel(QStringLiteral("Drag on canvas to add a panel.\nPress Delete on a panel to remove it (strokes/balloons preserved as loose).\nPress Ctrl+S to save as custom.\nPress Esc to exit."), m_templateEditorWidget);
    editorHint->setWordWrap(true);
    editorLayout->addWidget(editorHint);
    inspectorLayout->addWidget(m_templateEditorWidget);

    m_balloonEditorWidget = new QWidget(inspectorContainer);
    m_balloonEditorWidget->setObjectName("BalloonEditorWidget");
    m_balloonEditorWidget->setVisible(false);
    auto *balloonLayout = new QVBoxLayout(m_balloonEditorWidget);
    balloonLayout->setContentsMargins(8, 8, 8, 8);
    balloonLayout->setSpacing(6);
    auto *balloonTitle = new QLabel(QStringLiteral("Balloon style editor"), m_balloonEditorWidget);
    QFont balloonTitleFont = balloonTitle->font();
    balloonTitleFont.setBold(true);
    balloonTitleFont.setPointSize(11);
    balloonTitle->setFont(balloonTitleFont);
    balloonLayout->addWidget(balloonTitle);

    m_balloonStyleHeaderLabel = new QLabel(QStringLiteral("(no active balloon)"), m_balloonEditorWidget);
    m_balloonStyleHeaderLabel->setWordWrap(true);
    balloonLayout->addWidget(m_balloonStyleHeaderLabel);

    auto *shapeRow = new QHBoxLayout();
    shapeRow->addWidget(new QLabel(QStringLiteral("Shape"), m_balloonEditorWidget));
    m_balloonShapeCombo = new QComboBox(m_balloonEditorWidget);
    m_balloonShapeCombo->addItem(QStringLiteral("Rect"), static_cast<int>(BalloonShape::Rect));
    m_balloonShapeCombo->addItem(QStringLiteral("Rounded"), static_cast<int>(BalloonShape::Rounded));
    m_balloonShapeCombo->addItem(QStringLiteral("Oval"), static_cast<int>(BalloonShape::Oval));
    m_balloonShapeCombo->addItem(QStringLiteral("Cloud"), static_cast<int>(BalloonShape::Cloud));
    m_balloonShapeCombo->addItem(QStringLiteral("Jagged"), static_cast<int>(BalloonShape::Jagged));
    m_balloonShapeCombo->addItem(QStringLiteral("Whisper"), static_cast<int>(BalloonShape::Whisper));
    m_balloonShapeCombo->addItem(QStringLiteral("Burst"), static_cast<int>(BalloonShape::Burst));
    m_balloonShapeCombo->addItem(QStringLiteral("Caption"), static_cast<int>(BalloonShape::Caption));
    m_balloonShapeCombo->addItem(QStringLiteral("Spike"), static_cast<int>(BalloonShape::Spike));
    m_balloonShapeCombo->addItem(QStringLiteral("Spiked"), static_cast<int>(BalloonShape::Spiked));
    m_balloonShapeCombo->addItem(QStringLiteral("Wavy"), static_cast<int>(BalloonShape::Wavy));
    m_balloonShapeCombo->addItem(QStringLiteral("Heart"), static_cast<int>(BalloonShape::Heart));
    connect(m_balloonShapeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_session == nullptr) return;
        const int idx = m_balloonShapeCombo->currentData().toInt();
        m_session->setActiveBalloonShape(static_cast<BalloonShape>(idx));
    });
    shapeRow->addWidget(m_balloonShapeCombo, 1);
    balloonLayout->addLayout(shapeRow);

    auto *tailRow = new QHBoxLayout();
    tailRow->addWidget(new QLabel(QStringLiteral("Tail position"), m_balloonEditorWidget));
    m_balloonTailCombo = new QComboBox(m_balloonEditorWidget);
    m_balloonTailCombo->addItem(QStringLiteral("None"), static_cast<int>(BalloonTailPosition::None));
    m_balloonTailCombo->addItem(QStringLiteral("Auto"), static_cast<int>(BalloonTailPosition::Auto));
    m_balloonTailCombo->addItem(QStringLiteral("Top-left"), static_cast<int>(BalloonTailPosition::TopLeft));
    m_balloonTailCombo->addItem(QStringLiteral("Top-right"), static_cast<int>(BalloonTailPosition::TopRight));
    m_balloonTailCombo->addItem(QStringLiteral("Bottom-left"), static_cast<int>(BalloonTailPosition::BottomLeft));
    m_balloonTailCombo->addItem(QStringLiteral("Bottom-right"), static_cast<int>(BalloonTailPosition::BottomRight));
    m_balloonTailCombo->addItem(QStringLiteral("Left"), static_cast<int>(BalloonTailPosition::Left));
    m_balloonTailCombo->addItem(QStringLiteral("Right"), static_cast<int>(BalloonTailPosition::Right));
    m_balloonTailCombo->addItem(QStringLiteral("Top"), static_cast<int>(BalloonTailPosition::Top));
    m_balloonTailCombo->addItem(QStringLiteral("Bottom"), static_cast<int>(BalloonTailPosition::Bottom));
    connect(m_balloonTailCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_session == nullptr) return;
        const int idx = m_balloonTailCombo->currentData().toInt();
        m_session->setActiveBalloonTailPosition(static_cast<BalloonTailPosition>(idx));
    });
    tailRow->addWidget(m_balloonTailCombo, 1);
    balloonLayout->addLayout(tailRow);

    auto *borderRow = new QHBoxLayout();
    borderRow->addWidget(new QLabel(QStringLiteral("Border width"), m_balloonEditorWidget));
    m_balloonBorderWidthSpin = new QDoubleSpinBox(m_balloonEditorWidget);
    m_balloonBorderWidthSpin->setDecimals(3);
    m_balloonBorderWidthSpin->setRange(0.001, 0.020);
    m_balloonBorderWidthSpin->setSingleStep(0.0005);
    m_balloonBorderWidthSpin->setValue(0.004);
    connect(m_balloonBorderWidthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &MainWindow::handleBalloonBorderWidthChanged);
    borderRow->addWidget(m_balloonBorderWidthSpin, 1);
    balloonLayout->addLayout(borderRow);

    auto *cornerRow = new QHBoxLayout();
    cornerRow->addWidget(new QLabel(QStringLiteral("Corner radius"), m_balloonEditorWidget));
    m_balloonCornerRadiusSpin = new QDoubleSpinBox(m_balloonEditorWidget);
    m_balloonCornerRadiusSpin->setDecimals(2);
    m_balloonCornerRadiusSpin->setRange(0.0, 0.30);
    m_balloonCornerRadiusSpin->setSingleStep(0.01);
    m_balloonCornerRadiusSpin->setValue(0.03);
    connect(m_balloonCornerRadiusSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &MainWindow::handleBalloonCornerRadiusChanged);
    cornerRow->addWidget(m_balloonCornerRadiusSpin, 1);
    balloonLayout->addLayout(cornerRow);

    m_balloonDashedCheck = new QCheckBox(QStringLiteral("Dashed border"), m_balloonEditorWidget);
    connect(m_balloonDashedCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_session == nullptr) return;
        m_session->setActiveBalloonDashed(checked);
    });
    balloonLayout->addWidget(m_balloonDashedCheck);

    auto *colorRow = new QHBoxLayout();
    m_balloonFillColorButton = new QPushButton(QStringLiteral("Fill color..."), m_balloonEditorWidget);
    connect(m_balloonFillColorButton, &QPushButton::clicked, this, [this]() {
        if (m_session == nullptr || m_session->activeBalloon() == nullptr) return;
        const QColor current(QString::fromLatin1(m_session->activeBalloon()->fillColorOverride.isEmpty()
            ? "white" : m_session->activeBalloon()->fillColorOverride.toUtf8().constData()));
        const QColor picked = QColorDialog::getColor(current, this, tr("Balloon fill color"));
        if (picked.isValid()) {
            m_session->setActiveBalloonFillColor(picked.name(QColor::HexRgb));
            if (m_balloonStyleHeaderLabel) {
                m_balloonStyleHeaderLabel->setText(QStringLiteral("Fill: %1").arg(picked.name(QColor::HexRgb)));
            }
        }
    });
    m_balloonBorderColorButton = new QPushButton(QStringLiteral("Border color..."), m_balloonEditorWidget);
    connect(m_balloonBorderColorButton, &QPushButton::clicked, this, [this]() {
        if (m_session == nullptr || m_session->activeBalloon() == nullptr) return;
        const QColor current(QString::fromLatin1(m_session->activeBalloon()->borderColorOverride.isEmpty()
            ? "black" : m_session->activeBalloon()->borderColorOverride.toUtf8().constData()));
        const QColor picked = QColorDialog::getColor(current, this, tr("Balloon border color"));
        if (picked.isValid()) {
            m_session->setActiveBalloonBorderColor(picked.name(QColor::HexRgb));
            if (m_balloonStyleHeaderLabel) {
                m_balloonStyleHeaderLabel->setText(QStringLiteral("Border: %1").arg(picked.name(QColor::HexRgb)));
            }
        }
    });
    colorRow->addWidget(m_balloonFillColorButton);
    colorRow->addWidget(m_balloonBorderColorButton);
    balloonLayout->addLayout(colorRow);

    auto *balloonButtonRow = new QHBoxLayout();
    m_balloonResetButton = new QPushButton(QStringLiteral("Reset"), m_balloonEditorWidget);
    connect(m_balloonResetButton, &QPushButton::clicked, this, &MainWindow::resetActiveBalloonStyle);
    m_balloonSaveAsCustomButton = new QPushButton(QStringLiteral("Save as custom..."), m_balloonEditorWidget);
    connect(m_balloonSaveAsCustomButton, &QPushButton::clicked, this, &MainWindow::saveActiveBalloonAsCustom);
    balloonButtonRow->addWidget(m_balloonResetButton);
    balloonButtonRow->addWidget(m_balloonSaveAsCustomButton);
    balloonLayout->addLayout(balloonButtonRow);

    auto *balloonHint = new QLabel(QStringLiteral("Customize the active balloon's shape, tail, border, and colors. Reset returns to the style's defaults. Save as custom writes a new user-sourced entry."), m_balloonEditorWidget);
    balloonHint->setWordWrap(true);
    balloonLayout->addWidget(balloonHint);
    balloonLayout->addStretch(1);
    inspectorLayout->addWidget(m_balloonEditorWidget);

    m_screentoneEditorWidget = new QWidget(inspectorContainer);
    m_screentoneEditorWidget->setObjectName("ScreentoneEditorWidget");
    m_screentoneEditorWidget->setVisible(false);
    auto *screentoneLayout = new QVBoxLayout(m_screentoneEditorWidget);
    screentoneLayout->setContentsMargins(8, 8, 8, 8);
    screentoneLayout->setSpacing(6);
    auto *screentoneTitle = new QLabel(QStringLiteral("Screentone editor"), m_screentoneEditorWidget);
    QFont sctFont = screentoneTitle->font();
    sctFont.setBold(true);
    sctFont.setPointSize(11);
    screentoneTitle->setFont(sctFont);
    screentoneLayout->addWidget(screentoneTitle);

    m_screentoneHeaderLabel = new QLabel(QStringLiteral("(no active panel)"), m_screentoneEditorWidget);
    m_screentoneHeaderLabel->setWordWrap(true);
    screentoneLayout->addWidget(m_screentoneHeaderLabel);

    auto *densityRow = new QHBoxLayout();
    densityRow->addWidget(new QLabel(QStringLiteral("Density"), m_screentoneEditorWidget));
    m_screentoneDensitySpin = new QDoubleSpinBox(m_screentoneEditorWidget);
    m_screentoneDensitySpin->setDecimals(2);
    m_screentoneDensitySpin->setRange(0.05, 1.0);
    m_screentoneDensitySpin->setSingleStep(0.05);
    m_screentoneDensitySpin->setValue(0.5);
    connect(m_screentoneDensitySpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveToneDensity(v);
    });
    densityRow->addWidget(m_screentoneDensitySpin, 1);
    screentoneLayout->addLayout(densityRow);

    auto *angleRow = new QHBoxLayout();
    angleRow->addWidget(new QLabel(QStringLiteral("Angle (deg)"), m_screentoneEditorWidget));
    m_screentoneAngleSpin = new QDoubleSpinBox(m_screentoneEditorWidget);
    m_screentoneAngleSpin->setDecimals(1);
    m_screentoneAngleSpin->setRange(0.0, 180.0);
    m_screentoneAngleSpin->setSingleStep(5.0);
    m_screentoneAngleSpin->setValue(0.0);
    connect(m_screentoneAngleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveToneAngle(v);
    });
    angleRow->addWidget(m_screentoneAngleSpin, 1);
    screentoneLayout->addLayout(angleRow);

    auto *scaleRow = new QHBoxLayout();
    scaleRow->addWidget(new QLabel(QStringLiteral("Scale"), m_screentoneEditorWidget));
    m_screentoneScaleSpin = new QDoubleSpinBox(m_screentoneEditorWidget);
    m_screentoneScaleSpin->setDecimals(2);
    m_screentoneScaleSpin->setRange(0.5, 4.0);
    m_screentoneScaleSpin->setSingleStep(0.1);
    m_screentoneScaleSpin->setValue(1.0);
    connect(m_screentoneScaleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveToneScale(v);
    });
    scaleRow->addWidget(m_screentoneScaleSpin, 1);
    screentoneLayout->addLayout(scaleRow);

    m_screentoneColorButton = new QPushButton(QStringLiteral("Color..."), m_screentoneEditorWidget);
    connect(m_screentoneColorButton, &QPushButton::clicked, this, [this]() {
        if (m_session == nullptr || m_session->activePanel() == nullptr) return;
        const QColor current(QString::fromLatin1(m_session->activePanel()->toneColor.isEmpty()
            ? "#1a1410" : m_session->activePanel()->toneColor.toUtf8().constData()));
        const QColor picked = QColorDialog::getColor(current, this, tr("Screentone color"));
        if (picked.isValid()) {
            m_session->setActiveToneColor(picked.name(QColor::HexRgb));
        }
    });
    screentoneLayout->addWidget(m_screentoneColorButton);

    auto *sctButtonRow = new QHBoxLayout();
    m_screentoneResetButton = new QPushButton(QStringLiteral("Reset"), m_screentoneEditorWidget);
    connect(m_screentoneResetButton, &QPushButton::clicked, this, &MainWindow::resetActiveTone);
    m_screentoneSaveAsCustomButton = new QPushButton(QStringLiteral("Save as custom..."), m_screentoneEditorWidget);
    connect(m_screentoneSaveAsCustomButton, &QPushButton::clicked, this, &MainWindow::saveActiveToneAsCustom);
    sctButtonRow->addWidget(m_screentoneResetButton);
    sctButtonRow->addWidget(m_screentoneSaveAsCustomButton);
    screentoneLayout->addLayout(sctButtonRow);

    auto *screentoneHint = new QLabel(QStringLiteral("Customize the active panel's tone. Apply from the picker (Materials menu) first. Reset returns to the style's defaults."), m_screentoneEditorWidget);
    screentoneHint->setWordWrap(true);
    screentoneLayout->addWidget(screentoneHint);
    screentoneLayout->addStretch(1);
    inspectorLayout->addWidget(m_screentoneEditorWidget);

    m_sfxEditorWidget = new QWidget(inspectorContainer);
    m_sfxEditorWidget->setObjectName("SfxEditorWidget");
    m_sfxEditorWidget->setVisible(false);
    auto *sfxLayout = new QVBoxLayout(m_sfxEditorWidget);
    sfxLayout->setContentsMargins(8, 8, 8, 8);
    sfxLayout->setSpacing(6);
    auto *sfxTitle = new QLabel(QStringLiteral("SFX editor"), m_sfxEditorWidget);
    QFont sfxFont = sfxTitle->font();
    sfxFont.setBold(true);
    sfxFont.setPointSize(11);
    sfxTitle->setFont(sfxFont);
    sfxLayout->addWidget(sfxTitle);

    m_sfxHeaderLabel = new QLabel(QStringLiteral("(no active SFX)"), m_sfxEditorWidget);
    m_sfxHeaderLabel->setWordWrap(true);
    sfxLayout->addWidget(m_sfxHeaderLabel);

    auto *sfxShapeRow = new QHBoxLayout();
    sfxShapeRow->addWidget(new QLabel(QStringLiteral("Shape"), m_sfxEditorWidget));
    m_sfxShapeCombo = new QComboBox(m_sfxEditorWidget);
    m_sfxShapeCombo->addItem("Impact burst", static_cast<int>(SfxShape::ImpactBurst));
    m_sfxShapeCombo->addItem("Slash", static_cast<int>(SfxShape::Slash));
    m_sfxShapeCombo->addItem("Boom", static_cast<int>(SfxShape::Boom));
    m_sfxShapeCombo->addItem("Sparkle", static_cast<int>(SfxShape::Sparkle));
    m_sfxShapeCombo->addItem("Freeze", static_cast<int>(SfxShape::Freeze));
    m_sfxShapeCombo->addItem("Electric", static_cast<int>(SfxShape::Electric));
    m_sfxShapeCombo->addItem("Star", static_cast<int>(SfxShape::Star));
    m_sfxShapeCombo->addItem("Flame", static_cast<int>(SfxShape::Flame));
    m_sfxShapeCombo->addItem("Punch", static_cast<int>(SfxShape::Punch));
    m_sfxShapeCombo->addItem("Shockwave", static_cast<int>(SfxShape::Shockwave));
    connect(m_sfxShapeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_session) m_session->setActiveSfxShape(static_cast<SfxShape>(m_sfxShapeCombo->currentData().toInt()));
    });
    sfxShapeRow->addWidget(m_sfxShapeCombo, 1);
    sfxLayout->addLayout(sfxShapeRow);

    auto *sfxScaleRow = new QHBoxLayout();
    sfxScaleRow->addWidget(new QLabel(QStringLiteral("Scale"), m_sfxEditorWidget));
    m_sfxScaleSpin = new QDoubleSpinBox(m_sfxEditorWidget);
    m_sfxScaleSpin->setDecimals(2);
    m_sfxScaleSpin->setRange(0.25, 4.0);
    m_sfxScaleSpin->setSingleStep(0.05);
    m_sfxScaleSpin->setValue(1.0);
    connect(m_sfxScaleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveSfxScale(v);
    });
    sfxScaleRow->addWidget(m_sfxScaleSpin, 1);
    sfxLayout->addLayout(sfxScaleRow);

    auto *sfxRotRow = new QHBoxLayout();
    sfxRotRow->addWidget(new QLabel(QStringLiteral("Rotation (deg)"), m_sfxEditorWidget));
    m_sfxRotationSpin = new QDoubleSpinBox(m_sfxEditorWidget);
    m_sfxRotationSpin->setDecimals(1);
    m_sfxRotationSpin->setRange(-180.0, 180.0);
    m_sfxRotationSpin->setSingleStep(5.0);
    m_sfxRotationSpin->setValue(0.0);
    connect(m_sfxRotationSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveSfxRotation(v);
    });
    sfxRotRow->addWidget(m_sfxRotationSpin, 1);
    sfxLayout->addLayout(sfxRotRow);

    auto *sfxColorRow = new QHBoxLayout();
    m_sfxPrimaryButton = new QPushButton(QStringLiteral("Primary color..."), m_sfxEditorWidget);
    connect(m_sfxPrimaryButton, &QPushButton::clicked, this, [this]() {
        if (m_session == nullptr || m_session->activeSfx() == nullptr) return;
        const MaterialCard *m = m_session->activeSfx();
        const QString cur = m->sfxPrimaryColorOverride.isEmpty() ? "#ffe066" : m->sfxPrimaryColorOverride;
        const QColor picked = QColorDialog::getColor(QColor(cur), this, tr("SFX primary color"));
        if (picked.isValid()) m_session->setActiveSfxPrimaryColor(picked.name(QColor::HexRgb));
    });
    m_sfxAccentButton = new QPushButton(QStringLiteral("Accent color..."), m_sfxEditorWidget);
    connect(m_sfxAccentButton, &QPushButton::clicked, this, [this]() {
        if (m_session == nullptr || m_session->activeSfx() == nullptr) return;
        const MaterialCard *m = m_session->activeSfx();
        const QString cur = m->sfxAccentColorOverride.isEmpty() ? "#1a1410" : m->sfxAccentColorOverride;
        const QColor picked = QColorDialog::getColor(QColor(cur), this, tr("SFX accent color"));
        if (picked.isValid()) m_session->setActiveSfxAccentColor(picked.name(QColor::HexRgb));
    });
    sfxColorRow->addWidget(m_sfxPrimaryButton);
    sfxColorRow->addWidget(m_sfxAccentButton);
    sfxLayout->addLayout(sfxColorRow);

    auto *sfxButtonRow = new QHBoxLayout();
    m_sfxResetButton = new QPushButton(QStringLiteral("Reset"), m_sfxEditorWidget);
    connect(m_sfxResetButton, &QPushButton::clicked, this, &MainWindow::resetActiveSfx);
    m_sfxSaveAsCustomButton = new QPushButton(QStringLiteral("Save as custom..."), m_sfxEditorWidget);
    connect(m_sfxSaveAsCustomButton, &QPushButton::clicked, this, &MainWindow::saveActiveSfxAsCustom);
    sfxButtonRow->addWidget(m_sfxResetButton);
    sfxButtonRow->addWidget(m_sfxSaveAsCustomButton);
    sfxLayout->addLayout(sfxButtonRow);

    auto *sfxHint = new QLabel(QStringLiteral("Customize the active SFX material. Apply from the picker (Materials menu) first. Reset returns to the style's defaults."), m_sfxEditorWidget);
    sfxHint->setWordWrap(true);
    sfxLayout->addWidget(sfxHint);
    sfxLayout->addStretch(1);
    inspectorLayout->addWidget(m_sfxEditorWidget);

    m_textStyleEditorWidget = new QWidget(inspectorContainer);
    m_textStyleEditorWidget->setObjectName("TextStyleEditorWidget");
    m_textStyleEditorWidget->setVisible(false);
    auto *textLayout = new QVBoxLayout(m_textStyleEditorWidget);
    textLayout->setContentsMargins(8, 8, 8, 8);
    textLayout->setSpacing(6);
    auto *textTitle = new QLabel(QStringLiteral("Text style editor"), m_textStyleEditorWidget);
    QFont tFont = textTitle->font();
    tFont.setBold(true);
    tFont.setPointSize(11);
    textTitle->setFont(tFont);
    textLayout->addWidget(textTitle);

    m_textStyleHeaderLabel = new QLabel(QStringLiteral("(no active balloon)"), m_textStyleEditorWidget);
    m_textStyleHeaderLabel->setWordWrap(true);
    textLayout->addWidget(m_textStyleHeaderLabel);

    auto *fontRow = new QHBoxLayout();
    fontRow->addWidget(new QLabel(QStringLiteral("Font"), m_textStyleEditorWidget));
    m_textFontFamilyCombo = new QFontComboBox(m_textStyleEditorWidget);
    connect(m_textFontFamilyCombo, &QFontComboBox::currentFontChanged, this, [this](const QFont &f) {
        if (m_session) m_session->setActiveBalloonTextFamily(f.family());
    });
    fontRow->addWidget(m_textFontFamilyCombo, 1);
    textLayout->addLayout(fontRow);

    auto *fontSizeRow = new QHBoxLayout();
    fontSizeRow->addWidget(new QLabel(QStringLiteral("Size"), m_textStyleEditorWidget));
    m_textFontSizeSpin = new QDoubleSpinBox(m_textStyleEditorWidget);
    m_textFontSizeSpin->setDecimals(1);
    m_textFontSizeSpin->setRange(6.0, 96.0);
    m_textFontSizeSpin->setSingleStep(0.5);
    m_textFontSizeSpin->setValue(12.0);
    connect(m_textFontSizeSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveBalloonTextSize(static_cast<int>(v));
    });
    fontSizeRow->addWidget(m_textFontSizeSpin, 1);
    textLayout->addLayout(fontSizeRow);

    auto *flagsRow = new QHBoxLayout();
    m_textBoldCheck = new QCheckBox(QStringLiteral("Bold"), m_textStyleEditorWidget);
    connect(m_textBoldCheck, &QCheckBox::toggled, this, [this](bool v) {
        if (m_session) m_session->setActiveBalloonTextBold(v);
    });
    m_textItalicCheck = new QCheckBox(QStringLiteral("Italic"), m_textStyleEditorWidget);
    connect(m_textItalicCheck, &QCheckBox::toggled, this, [this](bool v) {
        if (m_session) m_session->setActiveBalloonTextItalic(v);
    });
    m_textVerticalCheck = new QCheckBox(QStringLiteral("Vertical"), m_textStyleEditorWidget);
    m_textVerticalCheck->setToolTip(QStringLiteral("Japanese Tategumi Vertical Typesetting (Kinsoku + Tate-chu-yoko)"));
    connect(m_textVerticalCheck, &QCheckBox::toggled, this, [this](bool v) {
        if (m_session) m_session->setActiveBalloonVerticalText(v);
    });
    flagsRow->addWidget(m_textBoldCheck);
    flagsRow->addWidget(m_textItalicCheck);
    flagsRow->addWidget(m_textVerticalCheck);
    flagsRow->addStretch(1);
    textLayout->addLayout(flagsRow);

    m_textColorButton = new QPushButton(QStringLiteral("Color..."), m_textStyleEditorWidget);
    connect(m_textColorButton, &QPushButton::clicked, this, [this]() {
        if (m_session == nullptr || m_session->activeBalloon() == nullptr) return;
        const SpeechBalloonNode *b = m_session->activeBalloon();
        QString cur = "#1a1410";
        if (!b->textColorOverride.isEmpty()) cur = b->textColorOverride;
        else if (!b->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(b->textStyleLibraryId)) cur = s->color;
        }
        const QColor picked = QColorDialog::getColor(QColor(cur), this, tr("Balloon text color"));
        if (picked.isValid()) m_session->setActiveBalloonTextColor(picked.name(QColor::HexRgb));
    });
    textLayout->addWidget(m_textColorButton);

    auto *spacingRow = new QHBoxLayout();
    spacingRow->addWidget(new QLabel(QStringLiteral("Letter spacing"), m_textStyleEditorWidget));
    m_textLetterSpacingSpin = new QDoubleSpinBox(m_textStyleEditorWidget);
    m_textLetterSpacingSpin->setDecimals(1);
    m_textLetterSpacingSpin->setRange(-5.0, 20.0);
    m_textLetterSpacingSpin->setSingleStep(0.5);
    m_textLetterSpacingSpin->setValue(0.0);
    connect(m_textLetterSpacingSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveBalloonTextLetterSpacing(v);
    });
    spacingRow->addWidget(m_textLetterSpacingSpin, 1);
    textLayout->addLayout(spacingRow);

    auto *textButtonRow = new QHBoxLayout();
    m_textResetButton = new QPushButton(QStringLiteral("Reset"), m_textStyleEditorWidget);
    connect(m_textResetButton, &QPushButton::clicked, this, &MainWindow::resetActiveBalloonText);
    m_textSaveAsCustomButton = new QPushButton(QStringLiteral("Save as custom..."), m_textStyleEditorWidget);
    connect(m_textSaveAsCustomButton, &QPushButton::clicked, this, &MainWindow::saveActiveTextStyleAsCustom);
    textButtonRow->addWidget(m_textResetButton);
    textButtonRow->addWidget(m_textSaveAsCustomButton);
    textLayout->addLayout(textButtonRow);

    auto *textHint = new QLabel(QStringLiteral("Customize the active balloon's text. Apply from the picker (Cast menu) first. Reset returns to the style's defaults."), m_textStyleEditorWidget);
    textHint->setWordWrap(true);
    textLayout->addWidget(textHint);
    textLayout->addStretch(1);
    inspectorLayout->addWidget(m_textStyleEditorWidget);

    m_characterEditorWidget = new QWidget(inspectorContainer);
    m_characterEditorWidget->setObjectName("CharacterEditorWidget");
    m_characterEditorWidget->setVisible(false);
    auto *charLayout = new QVBoxLayout(m_characterEditorWidget);
    charLayout->setContentsMargins(8, 8, 8, 8);
    charLayout->setSpacing(6);

    auto *charTitle = new QLabel(QStringLiteral("Character Lock Inspector"), m_characterEditorWidget);
    QFont charTitleFont = charTitle->font();
    charTitleFont.setBold(true);
    charTitle->setFont(charTitleFont);
    charLayout->addWidget(charTitle);

    auto *charStateRow = new QHBoxLayout;
    m_characterStateBadge = new QLabel(QStringLiteral("Concept"), m_characterEditorWidget);
    m_characterStateBadge->setAlignment(Qt::AlignCenter);
    m_characterStateBadge->setAutoFillBackground(true);
    m_characterStateBadge->setMinimumHeight(24);
    m_characterStateBadge->setMaximumHeight(24);
    m_characterStateBadge->setStyleSheet("QLabel { background: #6b6b6b; color: white; border-radius: 3px; padding: 2px 8px; font-weight: bold; font-size: 11px; }");
    charStateRow->addWidget(m_characterStateBadge, 1);
    m_characterVersionLabel = new QLabel(QStringLiteral("v1"), m_characterEditorWidget);
    m_characterVersionLabel->setAlignment(Qt::AlignCenter);
    m_characterVersionLabel->setStyleSheet("color: #7a6a4a;");
    charStateRow->addWidget(m_characterVersionLabel);
    charLayout->addLayout(charStateRow);

    auto *charNameRow = new QHBoxLayout;
    charNameRow->addWidget(new QLabel(QStringLiteral("Name"), m_characterEditorWidget));
    m_characterNameEdit = new QLineEdit(m_characterEditorWidget);
    charNameRow->addWidget(m_characterNameEdit, 1);
    charLayout->addLayout(charNameRow);

    auto *charRoleRow = new QHBoxLayout;
    charRoleRow->addWidget(new QLabel(QStringLiteral("Role"), m_characterEditorWidget));
    m_characterRoleEdit = new QLineEdit(m_characterEditorWidget);
    charRoleRow->addWidget(m_characterRoleEdit, 1);
    charLayout->addLayout(charRoleRow);

    auto *charConceptLabel = new QLabel(QStringLiteral("Concept text"), m_characterEditorWidget);
    charLayout->addWidget(charConceptLabel);
    m_characterConceptEdit = new QTextEdit(m_characterEditorWidget);
    m_characterConceptEdit->setMaximumHeight(48);
    m_characterConceptEdit->setPlaceholderText("Describe the character concept…");
    charLayout->addWidget(m_characterConceptEdit);

    auto *charStructuredLabel = new QLabel(QStringLiteral("Structured prompt"), m_characterEditorWidget);
    charLayout->addWidget(charStructuredLabel);
    m_characterStructuredPromptEdit = new QTextEdit(m_characterEditorWidget);
    m_characterStructuredPromptEdit->setMaximumHeight(48);
    m_characterStructuredPromptEdit->setPlaceholderText("manga style, male, late teens, school uniform…");
    charLayout->addWidget(m_characterStructuredPromptEdit);

    auto *charNegativeLabel = new QLabel(QStringLiteral("Negative prompt"), m_characterEditorWidget);
    charLayout->addWidget(charNegativeLabel);
    m_characterNegativePromptEdit = new QTextEdit(m_characterEditorWidget);
    m_characterNegativePromptEdit->setMaximumHeight(48);
    m_characterNegativePromptEdit->setPlaceholderText("low quality, deformed hands…");
    charLayout->addWidget(m_characterNegativePromptEdit);

    auto *charRefRow = new QHBoxLayout;
    charRefRow->addWidget(new QLabel(QStringLiteral("Reference images"), m_characterEditorWidget));
    charLayout->addLayout(charRefRow);
    m_characterRefList = new QListWidget(m_characterEditorWidget);
    m_characterRefList->setMaximumHeight(60);
    charLayout->addWidget(m_characterRefList);
    auto *charRefBtnRow = new QHBoxLayout;
    m_characterAddRefButton = new QPushButton(QStringLiteral("Add…"), m_characterEditorWidget);
    charRefBtnRow->addWidget(m_characterAddRefButton);
    m_characterRemoveRefButton = new QPushButton(QStringLiteral("Remove"), m_characterEditorWidget);
    charRefBtnRow->addWidget(m_characterRemoveRefButton);
    charRefBtnRow->addStretch(1);
    charLayout->addLayout(charRefBtnRow);

    auto *charAnchorRow = new QHBoxLayout;
    charAnchorRow->addWidget(new QLabel(QStringLiteral("Style anchors"), m_characterEditorWidget));
    charLayout->addLayout(charAnchorRow);
    m_characterAnchorList = new QListWidget(m_characterEditorWidget);
    m_characterAnchorList->setMaximumHeight(60);
    charLayout->addWidget(m_characterAnchorList);
    auto *charAnchorBtnRow = new QHBoxLayout;
    m_characterAddAnchorButton = new QPushButton(QStringLiteral("Add…"), m_characterEditorWidget);
    charAnchorBtnRow->addWidget(m_characterAddAnchorButton);
    m_characterRemoveAnchorButton = new QPushButton(QStringLiteral("Remove"), m_characterEditorWidget);
    charAnchorBtnRow->addWidget(m_characterRemoveAnchorButton);
    charAnchorBtnRow->addStretch(1);
    charLayout->addLayout(charAnchorBtnRow);

    auto *charStateBtnRow = new QHBoxLayout;
    m_characterMoveToDraftButton = new QPushButton(QStringLiteral("Move to Draft"), m_characterEditorWidget);
    charStateBtnRow->addWidget(m_characterMoveToDraftButton);
    m_characterApproveButton = new QPushButton(QStringLiteral("Approve"), m_characterEditorWidget);
    charStateBtnRow->addWidget(m_characterApproveButton);
    m_characterLockButton = new QPushButton(QStringLiteral("Lock"), m_characterEditorWidget);
    charStateBtnRow->addWidget(m_characterLockButton);
    charLayout->addLayout(charStateBtnRow);

    auto *charReopenRow = new QHBoxLayout;
    m_characterReopenButton = new QPushButton(QStringLiteral("Reopen (Locked→Draft)"), m_characterEditorWidget);
    charReopenRow->addWidget(m_characterReopenButton);
    m_characterReapproveButton = new QPushButton(QStringLiteral("Re-approve (Locked→Approved)"), m_characterEditorWidget);
    charReopenRow->addWidget(m_characterReapproveButton);
    charLayout->addLayout(charReopenRow);

    m_characterGeneratePoseBankButton = new QPushButton(QStringLiteral("Generate Pose Bank (stub)"), m_characterEditorWidget);
    charLayout->addWidget(m_characterGeneratePoseBankButton);

    auto *charRevertRow = new QHBoxLayout;
    charRevertRow->addWidget(new QLabel(QStringLiteral("Revert to version"), m_characterEditorWidget));
    m_characterRevertCombo = new QComboBox(m_characterEditorWidget);
    m_characterRevertCombo->setMinimumWidth(80);
    charRevertRow->addWidget(m_characterRevertCombo, 1);
    m_characterRevertButton = new QPushButton(QStringLiteral("Revert"), m_characterEditorWidget);
    charRevertRow->addWidget(m_characterRevertButton);
    charLayout->addLayout(charRevertRow);

    m_characterSaveAsCustomButton = new QPushButton(QStringLiteral("Save as Custom…"), m_characterEditorWidget);
    charLayout->addWidget(m_characterSaveAsCustomButton);

    m_characterHintLabel = new QLabel(QStringLiteral("State: Concept → Draft → Approved → Lock requires lock notes. Approval requires non-empty structured prompt."), m_characterEditorWidget);
    m_characterHintLabel->setWordWrap(true);
    m_characterHintLabel->setStyleSheet("color: #7a6a4a; font-size: 10px;");
    charLayout->addWidget(m_characterHintLabel);
    charLayout->addStretch(1);

    inspectorLayout->addWidget(m_characterEditorWidget);

    connect(m_characterNameEdit, &QLineEdit::textEdited, this, &MainWindow::handleCharacterNameEdited);
    connect(m_characterRoleEdit, &QLineEdit::textEdited, this, &MainWindow::handleCharacterRoleEdited);
    connect(m_characterConceptEdit, &QTextEdit::textChanged, this, &MainWindow::handleCharacterConceptEdited);
    connect(m_characterStructuredPromptEdit, &QTextEdit::textChanged, this, &MainWindow::handleCharacterStructuredPromptEdited);
    connect(m_characterNegativePromptEdit, &QTextEdit::textChanged, this, &MainWindow::handleCharacterNegativePromptEdited);
    connect(m_characterAddRefButton, &QPushButton::clicked, this, &MainWindow::handleAddCharacterRefClicked);
    connect(m_characterRemoveRefButton, &QPushButton::clicked, this, &MainWindow::handleRemoveCharacterRefClicked);
    connect(m_characterAddAnchorButton, &QPushButton::clicked, this, &MainWindow::handleAddCharacterAnchorClicked);
    connect(m_characterRemoveAnchorButton, &QPushButton::clicked, this, &MainWindow::handleRemoveCharacterAnchorClicked);
    connect(m_characterMoveToDraftButton, &QPushButton::clicked, this, &MainWindow::handleCharacterMoveToDraftClicked);
    connect(m_characterApproveButton, &QPushButton::clicked, this, &MainWindow::handleCharacterApproveClicked);
    connect(m_characterLockButton, &QPushButton::clicked, this, &MainWindow::handleCharacterLockClicked);
    connect(m_characterReopenButton, &QPushButton::clicked, this, &MainWindow::handleCharacterReopenClicked);
    connect(m_characterReapproveButton, &QPushButton::clicked, this, &MainWindow::handleCharacterReapproveClicked);
    connect(m_characterGeneratePoseBankButton, &QPushButton::clicked, this, &MainWindow::generatePoseBankForActive);
    connect(m_characterSaveAsCustomButton, &QPushButton::clicked, this, &MainWindow::handleSaveActiveCharacterAsCustomClicked);
    connect(m_characterRevertButton, &QPushButton::clicked, this, [this]() {
        int ver = m_characterRevertCombo->currentData().toInt();
        if (ver > 0 && m_session) m_session->revertActiveCharacterToVersion(ver);
        refreshCharacterEditorControls();
        refreshCastDock();
    });

    m_objectEditorWidget = new QWidget(inspectorContainer);
    m_objectEditorWidget->setObjectName("ObjectEditorWidget");
    m_objectEditorWidget->setVisible(false);
    auto *objLayout = new QVBoxLayout(m_objectEditorWidget);
    objLayout->setContentsMargins(8, 8, 8, 8);
    objLayout->setSpacing(6);

    auto *objTitle = new QLabel(QStringLiteral("Object Editor"), m_objectEditorWidget);
    QFont objTitleFont = objTitle->font();
    objTitleFont.setBold(true);
    objTitle->setFont(objTitleFont);
    objLayout->addWidget(objTitle);

    m_objectSourceLabel = new QLabel(QStringLiteral("(no object selected)"), m_objectEditorWidget);
    m_objectSourceLabel->setWordWrap(true);
    m_objectSourceLabel->setStyleSheet("color: #7a6a4a;");
    objLayout->addWidget(m_objectSourceLabel);

    auto *objDepthRow = new QHBoxLayout;
    objDepthRow->addWidget(new QLabel(QStringLiteral("Depth"), m_objectEditorWidget));
    m_objectDepthSpin = new QDoubleSpinBox(m_objectEditorWidget);
    m_objectDepthSpin->setRange(-100, 100);
    m_objectDepthSpin->setDecimals(0);
    m_objectDepthSpin->setSingleStep(1);
    objDepthRow->addWidget(m_objectDepthSpin);
    objLayout->addLayout(objDepthRow);

    auto *objRotRow = new QHBoxLayout;
    objRotRow->addWidget(new QLabel(QStringLiteral("Rotation"), m_objectEditorWidget));
    m_objectRotationSpin = new QDoubleSpinBox(m_objectEditorWidget);
    m_objectRotationSpin->setRange(-360, 360);
    m_objectRotationSpin->setDecimals(1);
    m_objectRotationSpin->setSuffix(QString::fromUtf8("\xc2\xb0"));
    objRotRow->addWidget(m_objectRotationSpin);
    objLayout->addLayout(objRotRow);

    auto *objScaleRow = new QHBoxLayout;
    objScaleRow->addWidget(new QLabel(QStringLiteral("Scale"), m_objectEditorWidget));
    m_objectScaleSpin = new QDoubleSpinBox(m_objectEditorWidget);
    m_objectScaleSpin->setRange(0.1, 10.0);
    m_objectScaleSpin->setDecimals(2);
    m_objectScaleSpin->setSingleStep(0.1);
    objScaleRow->addWidget(m_objectScaleSpin);
    objLayout->addLayout(objScaleRow);

    auto *objOpacityRow = new QHBoxLayout;
    objOpacityRow->addWidget(new QLabel(QStringLiteral("Opacity"), m_objectEditorWidget));
    m_objectOpacitySpin = new QDoubleSpinBox(m_objectEditorWidget);
    m_objectOpacitySpin->setRange(0.0, 1.0);
    m_objectOpacitySpin->setDecimals(2);
    m_objectOpacitySpin->setSingleStep(0.05);
    objOpacityRow->addWidget(m_objectOpacitySpin);
    objLayout->addLayout(objOpacityRow);

    m_objectDeleteButton = new QPushButton(QStringLiteral("Delete Object"), m_objectEditorWidget);
    m_objectDeleteButton->setStyleSheet("QPushButton { color: #c0392b; }");
    objLayout->addWidget(m_objectDeleteButton);

    objLayout->addStretch(1);
    inspectorLayout->addWidget(m_objectEditorWidget);

    connect(m_objectDepthSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (!m_session) return;
        SceneObjectNode *obj = m_session->mutableActiveObject();
        if (!obj) return;
        obj->depth = static_cast<int>(v);
    });
    connect(m_objectRotationSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (!m_session) return;
        SceneObjectNode *obj = m_session->mutableActiveObject();
        if (!obj) return;
        obj->rotation = v;
    });
    connect(m_objectScaleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (!m_session) return;
        SceneObjectNode *obj = m_session->mutableActiveObject();
        if (!obj) return;
        obj->scale = v;
    });
    connect(m_objectOpacitySpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (!m_session) return;
        SceneObjectNode *obj = m_session->mutableActiveObject();
        if (!obj) return;
        obj->opacity = v;
    });
    connect(m_objectDeleteButton, &QPushButton::clicked, this, [this]() {
        if (!m_session) return;
        m_session->deleteSelection();
        refreshObjectEditorControls();
    });

    inspectorDock->setWidget(inspectorContainer);

    auto *layersDock = new QDockWidget(QStringLiteral("Layers"), this);
    layersDock->setObjectName(QStringLiteral("LayersDock"));
    layersDock->setAllowedAreas(Qt::AllDockWidgetAreas);
    auto *layersContainer = new QWidget(layersDock);
    auto *layersLayout = new QVBoxLayout(layersContainer);
    layersLayout->setContentsMargins(6, 6, 6, 6);
    layersLayout->setSpacing(6);

    auto *layerControlsRow = new QHBoxLayout();
    layerControlsRow->setSpacing(6);
    m_layerBlendCombo = new QComboBox(layersContainer);
    m_layerBlendCombo->setObjectName(QStringLiteral("layerBlendCombo"));
    m_layerBlendCombo->addItem(QStringLiteral("Normal"), static_cast<int>(LayerBlendMode::Normal));
    m_layerBlendCombo->addItem(QStringLiteral("Multiply"), static_cast<int>(LayerBlendMode::Multiply));
    m_layerBlendCombo->addItem(QStringLiteral("Screen"), static_cast<int>(LayerBlendMode::Screen));
    m_layerBlendCombo->addItem(QStringLiteral("Overlay"), static_cast<int>(LayerBlendMode::Overlay));
    m_layerBlendCombo->addItem(QStringLiteral("Soft Light"), static_cast<int>(LayerBlendMode::SoftLight));
    m_layerBlendCombo->setMinimumWidth(92);
    layerControlsRow->addWidget(m_layerBlendCombo);

    m_layerOpacitySlider = new QSlider(Qt::Horizontal, layersContainer);
    m_layerOpacitySlider->setObjectName(QStringLiteral("layerOpacitySlider"));
    m_layerOpacitySlider->setRange(0, 100);
    m_layerOpacitySlider->setValue(100);
    layerControlsRow->addWidget(m_layerOpacitySlider, 1);

    m_layerOpacityLabel = new QLabel(QStringLiteral("100%"), layersContainer);
    m_layerOpacityLabel->setMinimumWidth(38);
    m_layerOpacityLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layerControlsRow->addWidget(m_layerOpacityLabel);
    layersLayout->addLayout(layerControlsRow);

    m_layersList = new QListWidget(layersContainer);
    m_layersList->setAlternatingRowColors(true);
    layersLayout->addWidget(m_layersList, 1);

    auto *layerBtnRow = new QHBoxLayout();
    layerBtnRow->setSpacing(6);
    auto *addLayerBtn = new QPushButton(QStringLiteral("+ Layer"), layersContainer);
    connect(addLayerBtn, &QPushButton::clicked, this, [this]() {
        if (!m_session) return;
        const PageNode *page = m_session->activePage();
        const int nextNum = page ? static_cast<int>(page->layers.size()) + 1 : 1;
        m_session->addLayer(QStringLiteral("Layer %1").arg(nextNum));
    });
    auto *lockLayerBtn = new QPushButton(QStringLiteral("Lock / Unlock"), layersContainer);
    connect(lockLayerBtn, &QPushButton::clicked, this, [this]() {
        if (!m_session || !m_layersList) return;
        const PageNode *page = m_session->activePage();
        const int row = m_layersList->currentRow();
        if (page && row >= 0 && row < page->layers.size()) {
            m_session->setLayerLocked(row, !page->layers[row].locked);
        }
    });
    layerBtnRow->addWidget(addLayerBtn);
    layerBtnRow->addWidget(lockLayerBtn);
    layersLayout->addLayout(layerBtnRow);

    connect(m_layersList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0) {
            m_selectedLayerIndex = row;
        }
        syncLayerControlsFromSelection();
    });
    connect(m_layerOpacitySlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_layerOpacityLabel) {
            m_layerOpacityLabel->setText(QStringLiteral("%1%").arg(val));
        }
        if (!m_session || !m_layersList) return;
        const int row = m_layersList->currentRow() >= 0 ? m_layersList->currentRow() : m_selectedLayerIndex;
        m_session->setLayerOpacity(row, static_cast<qreal>(val) / 100.0);
    });
    connect(m_layerBlendCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!m_session || !m_layersList || !m_layerBlendCombo) return;
        const int row = m_layersList->currentRow() >= 0 ? m_layersList->currentRow() : m_selectedLayerIndex;
        const auto mode = static_cast<LayerBlendMode>(m_layerBlendCombo->currentData().toInt());
        m_session->setLayerBlendMode(row, mode);
    });

    layersDock->setWidget(layersContainer);
    addDockWidget(Qt::RightDockWidgetArea, layersDock);
    tabifyDockWidget(inspectorDock, layersDock);

    auto *brushesDock = new QDockWidget(QStringLiteral("Brushes"), this);
    brushesDock->setObjectName(QStringLiteral("brushesDock"));
    brushesDock->setAllowedAreas(Qt::AllDockWidgetAreas);
    auto *brushesContainer = new QWidget(brushesDock);
    auto *brushesLayout = new QVBoxLayout(brushesContainer);
    brushesLayout->setContentsMargins(8, 8, 8, 8);
    brushesLayout->setSpacing(8);

    auto *presetsTitle = new QLabel(QStringLiteral("PRESSURE BRUSHES"), brushesContainer);
    presetsTitle->setStyleSheet(QStringLiteral("font-size: 8pt; font-weight: 700; color: #9ca6b8; letter-spacing: 0.5px;"));
    brushesLayout->addWidget(presetsTitle);

    auto *presetGrid = new QGridLayout();
    presetGrid->setSpacing(6);
    struct BrushUiSpec {
        int presetIdx;
        const char *label;
        const char *tip;
    };
    const BrushUiSpec brushSpecs[] = {
        {1, "G-Pen Ink", "Crisp ink taper (curve 1.50, 2.5px)"},
        {5, "Maru Pen", "Fine hairline nib (curve 1.65, 1.2px)"},
        {0, "Draft Pencil", "Graphite/blue rough (curve 1.00, 1.5px)"},
        {3, "Marker", "Chisel shading marker (curve 0.70, 4.0px)"},
        {4, "Soft Brush", "Airy wash & feathering (curve 0.50, 8.0px)"},
        {2, "Eraser", "Vector/raster clean eraser (5.0px)"}
    };
    m_brushPresetButtons.clear();
    for (int i = 0; i < 6; ++i) {
        const auto &spec = brushSpecs[i];
        auto *btn = new QPushButton(QString::fromUtf8(spec.label), brushesContainer);
        btn->setObjectName(QStringLiteral("brushPresetBtn_%1").arg(i));
        btn->setProperty("presetIdx", spec.presetIdx);
        btn->setCheckable(true);
        btn->setMinimumHeight(30);
        btn->setToolTip(QString::fromUtf8(spec.tip));
        connect(btn, &QPushButton::clicked, this, [this, btn]() {
            if (!m_session) return;
            const int idx = btn->property("presetIdx").toInt();
            m_session->setActiveBrushPresetIndex(idx);
            const BrushPreset preset = m_session->activeBrushPreset();
            if (preset.tool == QLatin1String("Ink")) {
                m_session->setActiveTool(StudioTool::Ink);
            } else if (preset.tool == QLatin1String("Eraser")) {
                m_session->setActiveTool(StudioTool::Eraser);
            } else {
                m_session->setActiveTool(StudioTool::Pencil);
            }
            if (m_canvas) {
                m_canvas->setBrushSize(preset.baseWidth);
            }
            if (m_brushSizeSpin) {
                QSignalBlocker block(m_brushSizeSpin);
                m_brushSizeSpin->setValue(preset.baseWidth);
            }
            refreshBrushesDock();
        });
        presetGrid->addWidget(btn, i / 2, i % 2);
        m_brushPresetButtons.append(btn);
    }
    brushesLayout->addLayout(presetGrid);

    auto *paletteTitle = new QLabel(QStringLiteral("MANGA & WEBTOON INK PALETTE"), brushesContainer);
    paletteTitle->setStyleSheet(QStringLiteral("font-size: 8pt; font-weight: 700; color: #9ca6b8; letter-spacing: 0.5px;"));
    brushesLayout->addWidget(paletteTitle);

    auto *swatchGrid = new QGridLayout();
    swatchGrid->setSpacing(6);
    struct SwatchSpec {
        const char *name;
        const char *hex;
    };
    const SwatchSpec swatches[] = {
        {"Sumi Ink", "#111318"},
        {"Charcoal Ink", "#2c313d"},
        {"Non-Photo Blue", "#2b72b5"},
        {"Crimson Accent", "#dc3d34"},
        {"Screentone Slate", "#6b768a"},
        {"Warm Skin", "#f4ccb6"},
        {"Sunset Amber", "#e88c38"},
        {"Paper White", "#fcfbf7"}
    };
    m_colorSwatchButtons.clear();
    for (int i = 0; i < 8; ++i) {
        auto *sw = new QPushButton(brushesContainer);
        sw->setObjectName(QStringLiteral("colorSwatchBtn_%1").arg(i));
        sw->setFixedHeight(26);
        sw->setToolTip(QStringLiteral("%1 (%2)").arg(QString::fromUtf8(swatches[i].name), QString::fromUtf8(swatches[i].hex)));
        sw->setProperty("swatchHex", QString::fromUtf8(swatches[i].hex));
        connect(sw, &QPushButton::clicked, this, [this, sw]() {
            if (!m_session) return;
            const QColor c(sw->property("swatchHex").toString());
            m_session->setStrokeColor(c);
            refreshBrushesDock();
        });
        swatchGrid->addWidget(sw, i / 4, i % 4);
        m_colorSwatchButtons.append(sw);
    }
    brushesLayout->addLayout(swatchGrid);

    m_brushInfoLabel = new QLabel(QStringLiteral("G-Pen Ink · 2.5px · Curve 1.50"), brushesContainer);
    m_brushInfoLabel->setWordWrap(true);
    m_brushInfoLabel->setStyleSheet(QStringLiteral("padding: 6px 8px; background: #101319; border: 1px solid #262c3a; border-radius: 4px; color: #c7d0df; font-size: 8.5pt;"));
    brushesLayout->addWidget(m_brushInfoLabel);
    brushesLayout->addStretch(1);

    brushesDock->setWidget(brushesContainer);
    addDockWidget(Qt::RightDockWidgetArea, brushesDock);
    tabifyDockWidget(inspectorDock, brushesDock);

    auto *textDock = createTextDock("Text", &m_textText);
    addDockWidget(Qt::RightDockWidgetArea, textDock);
    tabifyDockWidget(inspectorDock, textDock);

    auto *polishDock = createTextDock("Polish", &m_polishText);
    addDockWidget(Qt::RightDockWidgetArea, polishDock);
    tabifyDockWidget(inspectorDock, polishDock);

    auto *historyDock = createListDock("History", &m_historyList);
    addDockWidget(Qt::BottomDockWidgetArea, historyDock);

    auto *snapshotsDock = createListDock("Snapshots", &m_snapshotsList);
    addDockWidget(Qt::BottomDockWidgetArea, snapshotsDock);
    tabifyDockWidget(historyDock, snapshotsDock);
    m_snapshotsList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_snapshotsList, &QListWidget::customContextMenuRequested,
        this, &MainWindow::handleSnapshotContextMenu);

    auto *queueDock = new QDockWidget(QStringLiteral("Queue"), this);
    queueDock->setObjectName(QStringLiteral("queueDock"));
    auto *queueWidget = new QWidget(this);
    auto *queueLayout = new QVBoxLayout(queueWidget);
    queueLayout->setContentsMargins(4, 4, 4, 4);
    m_assistQueueList = new QListWidget(queueWidget);
    m_assistQueueList->setMinimumHeight(120);
    queueLayout->addWidget(m_assistQueueList);

    auto *queueBtnRow = new QHBoxLayout();
    m_assistNewJobButton = new QPushButton(QStringLiteral("New Job"), queueWidget);
    queueBtnRow->addWidget(m_assistNewJobButton);
    m_assistDispatchButton = new QPushButton(QStringLiteral("Dispatch"), queueWidget);
    queueBtnRow->addWidget(m_assistDispatchButton);
    m_assistCancelButton = new QPushButton(QStringLiteral("Cancel"), queueWidget);
    queueBtnRow->addWidget(m_assistCancelButton);
    m_assistRetryButton = new QPushButton(QStringLiteral("Retry"), queueWidget);
    queueBtnRow->addWidget(m_assistRetryButton);
    queueLayout->addLayout(queueBtnRow);

    auto *queueBtnRow2 = new QHBoxLayout();
    m_assistAcceptButton = new QPushButton(QStringLiteral("Accept"), queueWidget);
    queueBtnRow2->addWidget(m_assistAcceptButton);
    m_assistRejectButton = new QPushButton(QStringLiteral("Reject"), queueWidget);
    queueBtnRow2->addWidget(m_assistRejectButton);
    m_assistRevertButton = new QPushButton(QStringLiteral("Revert"), queueWidget);
    queueBtnRow2->addWidget(m_assistRevertButton);
    queueLayout->addLayout(queueBtnRow2);

    m_assistCreditsLabel = new QLabel(QStringLiteral("Credits: 0"), queueWidget);
    queueLayout->addWidget(m_assistCreditsLabel);

    queueDock->setWidget(queueWidget);
    addDockWidget(Qt::BottomDockWidgetArea, queueDock);
    tabifyDockWidget(historyDock, queueDock);

    m_navigatorDock = new NavigatorDock(this);
    m_navigatorDock->setContext(m_session, m_canvas, m_panel3DManager.get());
    addDockWidget(Qt::BottomDockWidgetArea, m_navigatorDock);
    tabifyDockWidget(historyDock, m_navigatorDock);

    m_stage3DDock = new Stage3DDock(this);
    m_stage3DDock->setContext(m_session, m_panel3DManager.get());
    addDockWidget(Qt::RightDockWidgetArea, m_stage3DDock);
    tabifyDockWidget(inspectorDock, m_stage3DDock);
    if (m_viewToggle3DStage) {
        connect(m_viewToggle3DStage, &QAction::toggled, m_stage3DDock, &QDockWidget::setVisible);
        connect(m_stage3DDock, &QDockWidget::visibilityChanged, m_viewToggle3DStage, &QAction::setChecked);
    }

    m_localAiDock = new LocalAiDock(this);
    m_localAiDock->setContext(m_session, m_panel3DManager.get());
    addDockWidget(Qt::RightDockWidgetArea, m_localAiDock);
    tabifyDockWidget(inspectorDock, m_localAiDock);
    if (m_viewToggleAiDock) {
        connect(m_viewToggleAiDock, &QAction::triggered, this, [this](bool checked) {
            if (!m_localAiDock) return;
            if (checked) {
                m_localAiDock->setVisible(true);
                m_localAiDock->raise();
            } else {
                m_localAiDock->setVisible(false);
            }
        });
        connect(m_localAiDock, &QDockWidget::visibilityChanged, m_viewToggleAiDock, &QAction::setChecked);
    }

    m_pagesDock = pagesDock;
    m_inspectorDock = inspectorDock;
    m_historyDock = historyDock;
    pagesDock->setMinimumWidth(260);
    inspectorDock->setMinimumWidth(350);

    pagesDock->raise();
    inspectorDock->raise();
    m_stage3DDock->raise();
    historyDock->raise();

    polishDockTabBars();
    refreshBrushesDock();
}

void MainWindow::bindSession()
{
    connect(m_autosaveTimer, &QTimer::timeout, this, &MainWindow::flushAutosave);
    connect(m_session, &StudioSession::documentChanged, this, [this]() {
        scheduleAutosave();
        refreshUi();
    });
    connect(m_session, &StudioSession::selectionChanged, this, [this]() {
        refreshUi();
    });
    connect(m_session, &StudioSession::toolChanged, this, &MainWindow::refreshUi);
    connect(m_pagesList, &QListWidget::currentRowChanged, m_session, &StudioSession::selectPage);
    connect(m_materialsList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        m_session->setArmedMaterialIndex(m_materialsList->row(item));
    });
    connect(m_layersList, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        m_session->setLayerVisibility(m_layersList->row(item), item->checkState() == Qt::Checked);
    });
    connect(m_textText, &QTextEdit::textChanged, this, &MainWindow::handleTextDockEdited);
    connect(m_snapshotsList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        if (item != nullptr) {
            restoreSnapshot(item->data(Qt::UserRole).toString());
        }
    });
    connect(m_applyTemplateAction, &QAction::triggered, this, &MainWindow::showPanelTemplateDialog);
    connect(m_customizeLayoutAction, &QAction::triggered, this, &MainWindow::customizeCurrentLayout);
    connect(m_enterTemplateEditAction, &QAction::triggered, this, &MainWindow::enterTemplateEditMode);
    connect(m_exitTemplateEditAction, &QAction::triggered, this, &MainWindow::exitTemplateEditMode);
    connect(m_saveAsCustomAction, &QAction::triggered, this, &MainWindow::promptSaveAsCustom);

    connect(m_canvas, &PageCanvas::requestApplyPanelTemplate, this, &MainWindow::showPanelTemplateDialog);
    connect(m_canvas, &PageCanvas::requestCustomizeCurrentLayout, this, &MainWindow::customizeCurrentLayout);
    connect(m_canvas, &PageCanvas::requestSaveAsCustom, this, &MainWindow::promptSaveAsCustom);
    connect(m_canvas, &PageCanvas::requestExitTemplateEdit, this, &MainWindow::exitTemplateEditMode);

    connect(m_assistQueueList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) { m_selectedAssistJobId.clear(); return; }
        QListWidgetItem *item = m_assistQueueList->item(row);
        if (item) m_selectedAssistJobId = item->data(Qt::UserRole).toString();
    });
    connect(m_assistNewJobButton, &QPushButton::clicked, this, [this]() {
        if (!m_session) return;
        AssistJob job;
        job.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        job.name = QStringLiteral("New Assist Job");
        job.taskType = QStringLiteral("cleanup");
        job.summary = QStringLiteral("Describe the task here");
        job.creditCostCents = 50;
        job.currency = QStringLiteral("USD");
        job.createdAt = QDateTime::currentDateTime();
        job.updatedAt = job.createdAt;
        m_session->addAssistJob(job);
    });
    connect(m_assistDispatchButton, &QPushButton::clicked, this, [this]() {
        if (!m_session || m_selectedAssistJobId.isEmpty()) return;
        AssistJob *job = m_session->assistJobById(m_selectedAssistJobId);
        if (!job) return;
        if (job->state == AssistJobState::Draft) {
            m_session->requestCreditsForJob(m_selectedAssistJobId);
        }
        if (job->state == AssistJobState::CreditReserved) {
            m_session->dispatchAssistJob(m_selectedAssistJobId);
        }
    });
    connect(m_assistCancelButton, &QPushButton::clicked, this, [this]() {
        if (!m_session || m_selectedAssistJobId.isEmpty()) return;
        m_session->cancelAssistJob(m_selectedAssistJobId);
    });
    connect(m_assistRetryButton, &QPushButton::clicked, this, [this]() {
        if (!m_session || m_selectedAssistJobId.isEmpty()) return;
        m_session->retryAssistJob(m_selectedAssistJobId);
    });
    connect(m_assistAcceptButton, &QPushButton::clicked, this, [this]() {
        if (!m_session || m_selectedAssistJobId.isEmpty()) return;
        m_session->acceptAssistRevision(m_selectedAssistJobId);
    });
    connect(m_assistRejectButton, &QPushButton::clicked, this, [this]() {
        if (!m_session || m_selectedAssistJobId.isEmpty()) return;
        m_session->rejectAssistRevision(m_selectedAssistJobId);
    });
    connect(m_assistRevertButton, &QPushButton::clicked, this, [this]() {
        if (!m_session || m_selectedAssistJobId.isEmpty()) return;
        m_session->revertAssistJob(m_selectedAssistJobId);
    });

    connect(m_storyLoglineEdit, &QTextEdit::textChanged, this, [this]() {
        if (!m_session || m_refreshingTextDock) return;
        m_session->mutableDocument().storyLogline = m_storyLoglineEdit->toPlainText();
        m_session->documentChanged();
    });
    connect(m_storyPageNotesEdit, &QTextEdit::textChanged, this, [this]() {
        if (!m_session || m_refreshingTextDock) return;
        PageNode *page = nullptr;
        if (m_session->activePageIndex() >= 0 && m_session->activePageIndex() < m_session->document().pages.size()) {
            page = &m_session->mutableDocument().pages[m_session->activePageIndex()];
        }
        if (page) {
            page->notes = m_storyPageNotesEdit->toPlainText();
            m_session->documentChanged();
        }
    });
    connect(m_storyBeatList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!m_session || row < 0) return;
        m_session->selectPanel(row);
    });
    connect(m_storyApplyHintButton, &QPushButton::clicked, this, [this]() {
        if (!m_session) return;
        PanelNode *panel = nullptr;
        if (m_session->activePageIndex() >= 0 && m_session->activePageIndex() < m_session->document().pages.size()) {
            if (m_session->activePanelIndex() >= 0 && m_session->activePanelIndex() < m_session->document().pages[m_session->activePageIndex()].panels.size()) {
                panel = &m_session->mutableDocument().pages[m_session->activePageIndex()].panels[m_session->activePanelIndex()];
            }
        }
        if (panel) {
            panel->compositionHint = m_storyCompositionHintEdit->toPlainText();
            m_session->documentChanged();
        }
    });
}

void MainWindow::loadStudioProject()
{
    const StudioBootstrapState state = m_projectStore.ensureStudioSession(true);
    m_projectRootPath = state.projectRootPath;
    if (m_panel3DManager) {
        m_panel3DManager->setProjectBlobsRoot(m_projectStore.blobsRootPath());
    }
    m_session->replaceDocument(state.document, state.activePageIndex, state.activePanelIndex);
}

void MainWindow::persistStudioProject()
{
    QString errorMessage;
    if (!m_projectStore.saveStudioSession(
            m_session->document(),
            m_session->activePageIndex(),
            m_session->activePanelIndex(),
            &errorMessage)) {
        statusBar()->showMessage(QString("Project save failed: %1").arg(errorMessage), 5000);
        MS_LOG_ERROR(QStringLiteral("Manual save failed: %1").arg(errorMessage));
    } else {
        MS_LOG_INFO(QStringLiteral("Manual save complete at %1").arg(m_projectStore.sessionPath()));
    }
}

void MainWindow::scheduleAutosave()
{
    if (m_autosaveTimer == nullptr) {
        return;
    }
    m_autosaveTimer->start();
}

void MainWindow::flushAutosave()
{
    if (m_autosaveTimer != nullptr) {
        m_autosaveTimer->stop();
    }

    QString errorMessage;
    if (!m_projectStore.saveAutosave(
            m_session->document(),
            m_session->activePageIndex(),
            m_session->activePanelIndex(),
            &errorMessage)) {
        statusBar()->showMessage(QString("Autosave failed: %1").arg(errorMessage), 5000);
        MS_LOG_ERROR(QStringLiteral("Autosave failed: %1").arg(errorMessage));
    } else {
        MS_LOG_DEBUG(QStringLiteral("Autosave flushed to %1").arg(m_projectStore.autosavePath()));
    }
}

void MainWindow::pinSnapshot()
{
    bool accepted = false;
    const QString raw = QInputDialog::getText(this,
        QStringLiteral("Pin snapshot"),
        QStringLiteral("Snapshot label (will be stored under <project>/snapshots/<label>/):"),
        QLineEdit::Normal,
        QStringLiteral("Snapshot %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))),
        &accepted);
    if (!accepted) {
        return;
    }
    const QString snapshotId = raw.trimmed();
    if (snapshotId.isEmpty()) {
        return;
    }

    QString errorMessage;
    if (!m_projectStore.saveSnapshot(snapshotId, m_session->document(), &errorMessage)) {
        QMessageBox::warning(this, QStringLiteral("Pin snapshot failed"),
            QStringLiteral("Could not write snapshot: %1").arg(errorMessage));
        return;
    }

    m_session->pinSnapshot(snapshotId);
    MS_LOG_INFO(QStringLiteral("Snapshot pinned: %1").arg(snapshotId));
    statusBar()->showMessage(QString("Pinned snapshot: %1").arg(snapshotId), 5000);
    refreshUi();
}

void MainWindow::restoreSnapshot(const QString &snapshotId)
{
    if (snapshotId.isEmpty()) {
        return;
    }

    ProjectDocument restored;
    QString errorMessage;
    if (!m_projectStore.loadSnapshot(snapshotId, &restored, &errorMessage)) {
        QMessageBox::warning(this, QStringLiteral("Restore snapshot failed"),
            QStringLiteral("Could not read snapshot: %1").arg(errorMessage));
        return;
    }

    const QMessageBox::StandardButton choice = QMessageBox::question(this,
        QStringLiteral("Restore snapshot"),
        QStringLiteral("Restore '%1' as the current document state?\n\nThe current state is preserved on the undo stack.").arg(snapshotId),
        QMessageBox::Yes | QMessageBox::No);
    if (choice != QMessageBox::Yes) {
        return;
    }

    m_session->captureUndoPoint();
    m_session->replaceDocument(restored, 0, 0);
    MS_LOG_INFO(QStringLiteral("Snapshot restored: %1").arg(snapshotId));
    statusBar()->showMessage(QString("Restored snapshot: %1").arg(snapshotId), 5000);
    refreshUi();
}

void MainWindow::deleteSnapshotEntry(const QString &snapshotId)
{
    if (snapshotId.isEmpty()) {
        return;
    }

    const QMessageBox::StandardButton choice = QMessageBox::question(this,
        QStringLiteral("Delete snapshot"),
        QStringLiteral("Permanently delete snapshot '%1'?").arg(snapshotId),
        QMessageBox::Yes | QMessageBox::No);
    if (choice != QMessageBox::Yes) {
        return;
    }

    QString errorMessage;
    if (!m_projectStore.deleteSnapshot(snapshotId, &errorMessage)) {
        QMessageBox::warning(this, QStringLiteral("Delete snapshot failed"),
            QStringLiteral("Could not delete snapshot: %1").arg(errorMessage));
        return;
    }

    m_session->removeSnapshotCard(snapshotId);
    MS_LOG_INFO(QStringLiteral("Snapshot deleted: %1").arg(snapshotId));
    refreshUi();
}

void MainWindow::handleSnapshotContextMenu(const QPoint &position)
{
    QListWidgetItem *item = m_snapshotsList->itemAt(position);
    if (item == nullptr) {
        return;
    }
    const QString snapshotId = item->data(Qt::UserRole).toString();
    if (snapshotId.isEmpty()) {
        return;
    }

    QMenu menu(this);
    QAction *restore = menu.addAction(QStringLiteral("Restore snapshot"));
    QAction *remove = menu.addAction(QStringLiteral("Delete snapshot"));
    QAction *chosen = menu.exec(m_snapshotsList->viewport()->mapToGlobal(position));
    if (chosen == restore) {
        restoreSnapshot(snapshotId);
    } else if (chosen == remove) {
        deleteSnapshotEntry(snapshotId);
    }
}

void MainWindow::openExternalPath(const QString &path)
{
    if (path.isEmpty()) {
        return;
    }
    const QFileInfo info(path);
    if (!info.exists()) {
        statusBar()->showMessage(QString("Path not found: %1").arg(path), 5000);
        MS_LOG_WARN(QStringLiteral("openExternalPath: missing %1").arg(path));
        return;
    }
    const QString target = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
    const bool opened = QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    if (!opened) {
        statusBar()->showMessage(QString("Could not open: %1").arg(target), 5000);
        MS_LOG_WARN(QStringLiteral("openExternalPath: openUrl failed for %1").arg(target));
    }
}

void MainWindow::openProjectFolder()
{
    openExternalPath(m_projectRootPath);
}

void MainWindow::openSnapshotsFolder()
{
    openExternalPath(m_projectStore.snapshotRootPath());
}

void MainWindow::openCrashDumpsFolder()
{
    openExternalPath(StudioCrashHandler::crashDumpsRootPath());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_autosaveTimer != nullptr && m_autosaveTimer->isActive()) {
        m_autosaveTimer->stop();
    }
    if (!m_skipPersistOnClose) {
        persistStudioProject();
        m_projectStore.clearAutosave(nullptr);
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::polishDockTabBars()
{
    for (QTabBar *tb : findChildren<QTabBar *>()) {
        if (!tb) continue;
        tb->setElideMode(Qt::ElideNone);
        tb->setExpanding(false);
        tb->setUsesScrollButtons(false);
        tb->updateGeometry();
    }
    if (m_pagesDock && m_inspectorDock) {
        resizeDocks({m_pagesDock, m_inspectorDock}, {290, 445}, Qt::Horizontal);
    }
    if (m_historyDock) {
        resizeDocks({m_historyDock}, {165}, Qt::Vertical);
    }
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    polishDockTabBars();
    QTimer::singleShot(0, this, &MainWindow::polishDockTabBars);
}

void MainWindow::loadStarterShowcaseForDemo(const QString &optionalVrmPath)
{
    if (!m_session) {
        return;
    }
    m_session->loadCrowStudioStarterChapter();
    if (!optionalVrmPath.isEmpty() && QFileInfo::exists(optionalVrmPath)) {
        ProjectDocument doc = m_session->document();
        for (PageNode &pg : doc.pages) {
            for (PanelNode &pn : pg.panels) {
                for (Panel3DCharacter &ch : pn.scene3d.characters) {
                    if (ch.vrmFilePath.compare(QLatin1String("builtin://mannequin"), Qt::CaseInsensitive) == 0) {
                        ch.vrmFilePath = optionalVrmPath;
                    }
                }
            }
        }
        m_session->replaceDocument(doc, 0, 0);
    }
    if (m_autosaveTimer) {
        m_autosaveTimer->stop();
    }
    refreshUi();
}

void MainWindow::setViewModeForDemo(int modeIndex)
{
    if (modeIndex == 2) {
        if (m_viewStoryboardAction) m_viewStoryboardAction->setChecked(true);
        if (m_centerStack && m_storyboardWall) m_centerStack->setCurrentWidget(m_storyboardWall);
        if (m_storyboardWall) m_storyboardWall->rebuildThumbnails();
    } else if (modeIndex == 1) {
        if (m_viewSpreadAction) m_viewSpreadAction->setChecked(true);
        if (m_canvas) m_canvas->setViewMode(PageCanvas::CanvasViewMode::TwoPageSpread);
        if (m_centerStack && m_canvas) m_centerStack->setCurrentWidget(m_canvas);
    } else {
        if (m_viewSinglePageAction) m_viewSinglePageAction->setChecked(true);
        if (m_canvas) m_canvas->setViewMode(PageCanvas::CanvasViewMode::SinglePage);
        if (m_centerStack && m_canvas) m_centerStack->setCurrentWidget(m_canvas);
    }
}

void MainWindow::refreshUi()
{
    const ProjectDocument &document = m_session->document();
    const PageNode *page = m_session->activePage();

    setWindowTitle(QString("Crow Studio - %1").arg(document.title));
    QString statusText = QString("%1 | %2 | %3 | Tool: %4 | %5 | Panels: %6")
        .arg(document.title,
             page != nullptr ? page->title : QStringLiteral("No page"),
             document.lane,
             toolLabel(m_session->activeTool()),
             selectionLabel(m_session),
             page != nullptr ? QString::number(page->panels.size()) : QStringLiteral("0"));
    if (const MaterialCard *material = m_session->armedMaterial(); material != nullptr) {
        statusText += QString(" | Armed material: %1").arg(material->name);
    }
    m_statusSummary->setText(statusText);

    m_undoAction->setEnabled(m_session->canUndo());
    m_redoAction->setEnabled(m_session->canRedo());

    {
        const QSignalBlocker bleedBlock(m_viewShowBleed);
        const QSignalBlocker safeBlock(m_viewShowSafe);
        const QSignalBlocker headingBlock(m_viewShowHeading);
        const QSignalBlocker rulersBlock(m_viewShowRulers);
        const QSignalBlocker guidesBlock(m_viewShowGuides);
        const QSignalBlocker panelFramesBlock(m_viewShowPanelFrames);
        const QSignalBlocker dialogueBlock(m_viewShowDialogue);
        const QSignalBlocker toneBlock(m_viewShowTone);
        const QSignalBlocker castBlock(m_viewShowCastLabels);
        const StudioViewState &view = document.view;
        m_viewShowBleed->setChecked(view.showBleed);
        m_viewShowSafe->setChecked(view.showSafe);
        m_viewShowHeading->setChecked(view.showHeading);
        m_viewShowRulers->setChecked(view.showRulers);
        m_viewShowGuides->setChecked(view.showGuides);
        m_viewShowPanelFrames->setChecked(view.showPanelFrames);
        m_viewShowDialogue->setChecked(view.showDialogue);
        m_viewShowTone->setChecked(view.showTone);
        m_viewShowCastLabels->setChecked(view.showCastLabels);
    }
    if (m_perspOffAction && m_session) {
        const PerspectiveRulerConfig pr = m_session->activePagePerspectiveRuler();
        const QSignalBlocker b0(m_perspOffAction);
        const QSignalBlocker b1(m_persp1PtAction);
        const QSignalBlocker b2(m_persp2PtAction);
        const QSignalBlocker b3(m_persp3PtAction);
        const QSignalBlocker bSnap(m_perspSnapAction);
        m_perspOffAction->setChecked(!pr.enabled);
        m_persp1PtAction->setChecked(pr.enabled && pr.pointCount == 1);
        m_persp2PtAction->setChecked(pr.enabled && pr.pointCount == 2);
        m_persp3PtAction->setChecked(pr.enabled && pr.pointCount == 3);
        m_perspSnapAction->setChecked(pr.snapStrokes);
    }

    refreshPagesDock();
    refreshCastDock();
    refreshMaterialsDock();
    refreshProjectDock();
    refreshStoryDock();
    refreshInspectorDock();
    refreshLayersDock();
    refreshBrushesDock();
    refreshTextDock();
    refreshPolishDock();
    refreshHistoryDock();
    refreshSnapshotsDock();
    refreshQueueDock();
    refreshTemplateEditorControls();
    refreshBalloonEditorControls();
    refreshScreentoneEditorControls();
    refreshSfxEditorControls();
    refreshTextStyleEditorControls();
    refreshObjectEditorControls();
    if (m_readingDirRtlAction && m_readingDirLtrAction && m_readingDirWebtoonAction) {
        const QSignalBlocker br(m_readingDirRtlAction);
        const QSignalBlocker bl(m_readingDirLtrAction);
        const QSignalBlocker bw(m_readingDirWebtoonAction);
        m_readingDirRtlAction->setChecked(document.readingDirection == ReadingDirection::Rtl);
        m_readingDirLtrAction->setChecked(document.readingDirection == ReadingDirection::Ltr);
        m_readingDirWebtoonAction->setChecked(document.readingDirection == ReadingDirection::VerticalScroll);
    }
    if (m_stage3DDock) {
        m_stage3DDock->syncFromSession();
    }
    if (m_storyboardWall && m_centerStack && m_centerStack->currentWidget() == m_storyboardWall) {
        m_storyboardWall->rebuildThumbnails();
    }
}

void MainWindow::refreshPagesDock()
{
    m_pagesList->blockSignals(true);
    m_pagesList->clear();

    const bool hasGui = (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr);
    if (hasGui) {
        m_pagesList->setIconSize(QSize(56, 80));
        m_pagesList->setSpacing(4);
    }

    const ProjectDocument &document = m_session->document();
    const int activePageIdx = m_session->activePageIndex();
    for (int i = 0; i < document.pages.size(); ++i) {
        const PageNode &page = document.pages[i];
        const QString suffix = page.templateCustomized ? QStringLiteral(" *") : QString();
        bool has3D = false;
        for (const PanelNode &pn : page.panels) {
            if (pn.scene3d.enabled) {
                has3D = true;
                break;
            }
        }
        const QString label = hasGui
            ? QStringLiteral("#%1 %2%3\n%4 | %5p%6")
                  .arg(i + 1)
                  .arg(page.title, suffix, page.templateLabel)
                  .arg(page.panels.size())
                  .arg(has3D ? QStringLiteral(" | 3D") : QString())
            : QString("%1 - %2%3").arg(page.title, page.templateLabel, suffix);

        auto *item = new QListWidgetItem(label);
        if (hasGui) {
            QImage thumb(112, 160, QImage::Format_ARGB32);
            thumb.fill(Qt::white);
            PageRenderOptions opts;
            opts.view = &document.view;
            opts.screentoneLibrary = m_screentoneLibrary;
            opts.balloonStyleLibrary = m_balloonStyleLibrary;
            opts.textStyleLibrary = m_textStyleLibrary;
            opts.panel3DManager = m_panel3DManager.get();
            opts.forExport = true;
            opts.burnText = true;
            opts.showGuidesAndMeta = false;
            QPainter tp(&thumb);
            tp.setRenderHint(QPainter::Antialiasing, true);
            PageRenderer::renderPage(tp, page, thumb.rect(), opts);
            tp.setPen(QPen((i == activePageIdx) ? MangaTheme::DarkAccent : QColor("#2b3242"), (i == activePageIdx) ? 4 : 2));
            tp.setBrush(Qt::NoBrush);
            tp.drawRect(thumb.rect().adjusted(1, 1, -2, -2));
            tp.end();
            item->setIcon(QIcon(QPixmap::fromImage(thumb)));
        }
        m_pagesList->addItem(item);
    }

    m_pagesList->setCurrentRow(activePageIdx);
    m_pagesList->blockSignals(false);
}

void MainWindow::refreshCastDock()
{
    m_castList->clear();
    const bool hasGui = (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr);
    if (hasGui) {
        m_castList->setIconSize(QSize(42, 42));
        m_castList->setSpacing(4);
    }

    for (const CharacterCard &character : m_session->document().cast) {
        const QString stateStr = characterApprovalStateName(character.approvalState);
        const QString text = QString("%1  v%2  [%3]").arg(character.name).arg(character.currentVersion).arg(stateStr);
        auto *item = new QListWidgetItem(text);
        if (hasGui) {
            QPixmap pm(84, 84);
            pm.fill(Qt::transparent);
            pm.setDevicePixelRatio(2.0);
            QPainter ap(&pm);
            ap.setRenderHint(QPainter::Antialiasing, true);

            QColor ringColor = MangaTheme::BadgeConcept;
            if (character.approvalState == CharacterApprovalState::Draft) ringColor = MangaTheme::BadgeDraft;
            else if (character.approvalState == CharacterApprovalState::Approved) ringColor = MangaTheme::BadgeApproved;
            else if (character.approvalState == CharacterApprovalState::Locked) ringColor = MangaTheme::BadgeLocked;

            ap.setBrush(QColor("#1c202a"));
            ap.setPen(QPen(ringColor, 2.2));
            ap.drawEllipse(QRectF(2, 2, 38, 38));

            ap.setPen(Qt::NoPen);
            ap.setBrush(QColor("#d4dae6"));
            ap.drawEllipse(QPointF(21, 16), 6.2, 6.8);
            ap.drawRoundedRect(QRectF(12, 24, 18, 11), 5, 5);

            const QString mono = character.name.trimmed().isEmpty() ? QStringLiteral("?") : character.name.trimmed().left(1).toUpper();
            QFont mf = ap.font();
            mf.setPointSize(7);
            mf.setBold(true);
            ap.setFont(mf);
            ap.setPen(ringColor);
            ap.drawText(QRectF(26, 26, 13, 13), Qt::AlignCenter, mono);
            ap.end();
            item->setIcon(QIcon(pm));
        }
        m_castList->addItem(item);
    }
    if (m_session->activeCharacterIndex() >= 0 && m_session->activeCharacterIndex() < m_castList->count())
        m_castList->setCurrentRow(m_session->activeCharacterIndex());
}

void MainWindow::refreshMaterialsDock()
{
    m_materialsList->blockSignals(true);
    m_materialsList->clear();
    const bool hasGui = (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr);
    if (hasGui) {
        m_materialsList->setIconSize(QSize(40, 40));
        m_materialsList->setSpacing(3);
    }

    const int armedMaterialIndex = m_session->armedMaterialIndex();
    int row = 0;
    for (const MaterialCard &material : m_session->document().materials) {
        QString label = QString("%1 - %2 - %3").arg(material.category, material.name, material.source);
        if (row == armedMaterialIndex) {
            label.prepend("[armed] ");
        }
        auto *item = new QListWidgetItem(label);
        if (hasGui) {
            QPixmap pm(80, 80);
            pm.fill(Qt::transparent);
            pm.setDevicePixelRatio(2.0);
            QPainter mp(&pm);
            mp.setRenderHint(QPainter::Antialiasing, true);
            const QRectF r(1.5, 1.5, 37.0, 37.0);
            mp.fillRect(r, QColor("#fcfbf7"));
            mp.setClipRect(r);

            const QString cat = material.category.toLower();
            const QString nm = material.name.toLower();
            if (cat.contains(QLatin1String("tone")) || nm.contains(QLatin1String("dot")) || nm.contains(QLatin1String("hatch"))) {
                mp.setPen(Qt::NoPen);
                mp.setBrush(QColor("#1a1410"));
                for (int y = 5; y <= 35; y += 6) {
                    for (int x = 5; x <= 35; x += 6) {
                        mp.drawEllipse(QPointF(x, y), 1.4, 1.4);
                    }
                }
            } else if (cat.contains(QLatin1String("sfx")) || cat.contains(QLatin1String("effect"))) {
                mp.setPen(QPen(QColor("#191716"), 1.6));
                mp.setBrush(QColor("#ffe066"));
                QPolygonF burst;
                for (int k = 0; k < 12; ++k) {
                    const qreal a = (M_PI * 2.0 * k) / 12.0;
                    const qreal rad = (k % 2 == 0) ? 15.0 : 7.0;
                    burst << QPointF(20.0 + rad * std::cos(a), 20.0 + rad * std::sin(a));
                }
                mp.drawPolygon(burst);
            } else {
                mp.setPen(QPen(QColor("#191716"), 1.6));
                mp.setBrush(QColor("#ffffff"));
                mp.drawRoundedRect(QRectF(6, 8, 28, 20), 8, 8);
            }

            mp.setClipping(false);
            mp.setPen(QPen((row == armedMaterialIndex) ? MangaTheme::DarkAccent : QColor("#2b3242"),
                           (row == armedMaterialIndex) ? 2.4 : 1.2));
            mp.setBrush(Qt::NoBrush);
            mp.drawRoundedRect(r, 3.0, 3.0);
            mp.end();
            item->setIcon(QIcon(pm));
        }
        m_materialsList->addItem(item);
        ++row;
    }
    m_materialsList->blockSignals(false);
}

void MainWindow::refreshProjectDock()
{
    const ProjectDocument &document = m_session->document();
    const PageNode *page = m_session->activePage();

    m_projectText->setHtml(makeInfoText(
        document.title,
        QString("%1<br/>%2<br/>Active page: %3<br/>Cast entries: %4<br/>Materials: %5<br/>Stored at: %6")
            .arg(document.pageFormat,
                 document.storyLogline,
                 page != nullptr ? page->title : QStringLiteral("None"),
                 QString::number(document.cast.size()),
                 QString::number(document.materials.size()),
                 m_projectRootPath)));
}

void MainWindow::refreshStoryDock()
{
    const ProjectDocument &document = m_session->document();
    const PageNode *page = m_session->activePage();
    const PanelNode *panel = m_session->activePanel();

    {
        const QSignalBlocker loglineBlock(m_storyLoglineEdit);
        m_storyLoglineEdit->setPlainText(document.storyLogline);
    }

    {
        const QSignalBlocker notesBlock(m_storyPageNotesEdit);
        m_storyPageNotesEdit->setPlainText(page != nullptr ? page->notes : QString());
    }

    m_storyBeatList->clear();
    if (page != nullptr) {
        for (int i = 0; i < page->panels.size(); ++i) {
            const PanelNode &p = page->panels[i];
            QString beat = p.beat.isEmpty() ? QStringLiteral("(no beat)") : p.beat;
            auto *item = new QListWidgetItem(
                QStringLiteral("P%1: %2 — %3").arg(i + 1).arg(p.label, beat),
                m_storyBeatList);
            item->setData(Qt::UserRole, i);
        }
    }

    {
        const QSignalBlocker hintBlock(m_storyCompositionHintEdit);
        m_storyCompositionHintEdit->setPlainText(panel != nullptr ? panel->compositionHint : QString());
    }
}

void MainWindow::refreshInspectorDock()
{
    const PanelNode *panel = m_session->activePanel();
    const SceneObjectNode *object = m_session->activeObject();
    const SpeechBalloonNode *balloon = m_session->activeBalloon();
    const PageNode *page = m_session->activePage();

    QString templateHeader;
    if (page != nullptr) {
        QString base = page->templateLabel;
        if (base.isEmpty()) {
            base = QStringLiteral("(no template)");
        }
        if (page->templateCustomized && !page->templateLibraryId.isEmpty()) {
            templateHeader = QString("<p style='margin:0 0 6px 0;'>Template: <b>%1</b> (modified)</p>").arg(base.toHtmlEscaped());
        } else if (!page->templateLibraryId.isEmpty()) {
            templateHeader = QString("<p style='margin:0 0 6px 0;'>Template: <b>%1</b></p>").arg(base.toHtmlEscaped());
        } else {
            templateHeader = QString("<p style='margin:0 0 6px 0;'>Template: <b>%1</b></p>").arg(base.toHtmlEscaped());
        }
    }

    if (panel == nullptr) {
        m_inspectorText->setHtml(templateHeader + makeInfoText("Selection", "Choose a panel from the page canvas or the page list."));
        return;
    }

    if (object != nullptr) {
        m_inspectorText->setHtml(templateHeader + makeInfoText(
            object->label,
            QString("Source: %1<br/>Category: %2<br/>Layer: %3<br/>Depth: %4 of %5")
                .arg(object->sourceName,
                     object->category,
                     object->layerName,
                     QString::number(m_session->activeObjectIndex() + 1),
                     QString::number(panel->objects.size()))));
        return;
    }

    if (balloon != nullptr) {
        m_inspectorText->setHtml(templateHeader + makeInfoText(
            balloon->label,
            QString("Style: %1<br/>Copy: %2<br/>Tail: %3, %4")
                .arg(balloon->styleName,
                     balloon->text,
                     QString::number(balloon->tailAnchor.x(), 'f', 3),
                     QString::number(balloon->tailAnchor.y(), 'f', 3))));
        return;
    }

    m_inspectorText->setHtml(templateHeader + makeInfoText(
        panel->label,
        QString("Beat: %1<br/>Camera: %2<br/>Dialogue: %3<br/>Objects: %4<br/>Balloons: %5<br/>Tone: %6<br/>Finish: %7")
            .arg(panel->beat,
                 panel->camera,
                 panel->dialogue,
                 QString::number(panel->objects.size()),
                 QString::number(panel->balloons.size()),
                 panel->tonePreset,
                 panel->finishHint)));
}

void MainWindow::refreshLayersDock()
{
    if (!m_layersList || !m_session) {
        return;
    }
    const int savedRow = m_layersList->currentRow() >= 0 ? m_layersList->currentRow() : m_selectedLayerIndex;
    m_layersList->blockSignals(true);
    m_layersList->clear();

    if (const PageNode *page = m_session->activePage(); page != nullptr) {
        for (const LayerNode &layer : page->layers) {
            const QString lockSuffix = layer.locked ? QStringLiteral("  [Locked]") : QString();
            const QString label = QStringLiteral("%1  (%2%%3)")
                .arg(layer.name)
                .arg(qRound(layer.opacity * 100.0))
                .arg(lockSuffix);
            auto *item = new QListWidgetItem(label, m_layersList);
            item->setData(Qt::UserRole, layer.name);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            item->setCheckState(layer.visible ? Qt::Checked : Qt::Unchecked);
        }
        if (!page->layers.isEmpty()) {
            const int targetRow = qBound(0, savedRow, static_cast<int>(page->layers.size()) - 1);
            m_selectedLayerIndex = targetRow;
            m_layersList->setCurrentRow(targetRow);
        }
    }
    m_layersList->blockSignals(false);
    syncLayerControlsFromSelection();
}

void MainWindow::syncLayerControlsFromSelection()
{
    if (!m_session || !m_layersList || !m_layerOpacitySlider || !m_layerBlendCombo) {
        return;
    }
    const PageNode *page = m_session->activePage();
    if (!page || page->layers.isEmpty()) {
        m_layerOpacitySlider->setEnabled(false);
        m_layerBlendCombo->setEnabled(false);
        return;
    }
    const int row = qBound(0, m_layersList->currentRow() >= 0 ? m_layersList->currentRow() : m_selectedLayerIndex, static_cast<int>(page->layers.size()) - 1);
    const LayerNode &layer = page->layers[row];
    m_layerOpacitySlider->setEnabled(true);
    m_layerBlendCombo->setEnabled(true);
    {
        QSignalBlocker blockSlider(m_layerOpacitySlider);
        const int pct = qRound(qBound(0.0, layer.opacity, 1.0) * 100.0);
        m_layerOpacitySlider->setValue(pct);
        if (m_layerOpacityLabel) {
            m_layerOpacityLabel->setText(QStringLiteral("%1%").arg(pct));
        }
    }
    {
        QSignalBlocker blockCombo(m_layerBlendCombo);
        int idx = m_layerBlendCombo->findData(static_cast<int>(layer.blendMode));
        if (idx < 0) idx = 0;
        m_layerBlendCombo->setCurrentIndex(idx);
    }
}

void MainWindow::refreshBrushesDock()
{
    if (!m_session) {
        return;
    }
    const int activePreset = m_session->activeBrushPresetIndex();
    const QString currentHex = m_session->strokeColor().name(QColor::HexRgb).toLower();
    for (QPushButton *btn : m_brushPresetButtons) {
        if (!btn) continue;
        const bool selected = (btn->property("presetIdx").toInt() == activePreset);
        btn->setChecked(selected);
        btn->setStyleSheet(selected
            ? QStringLiteral("QPushButton { background: #dc3d34; color: #ffffff; border: 1px solid #f06a62; border-radius: 4px; font-weight: 700; padding: 4px 6px; }")
            : QStringLiteral("QPushButton { background: #1d222d; color: #dfe4ee; border: 1px solid #2d3444; border-radius: 4px; padding: 4px 6px; } QPushButton:hover { background: #272e3c; }"));
    }
    for (QPushButton *sw : m_colorSwatchButtons) {
        if (!sw) continue;
        const QString hex = sw->property("swatchHex").toString().toLower();
        const bool isCurrent = (hex == currentHex);
        sw->setStyleSheet(isCurrent
            ? QStringLiteral("QPushButton { background-color: %1; border: 2px solid #dc3d34; border-radius: 4px; }").arg(hex)
            : QStringLiteral("QPushButton { background-color: %1; border: 1px solid #353d4f; border-radius: 4px; } QPushButton:hover { border: 1px solid #dfe4ee; }").arg(hex));
    }
    if (m_brushInfoLabel) {
        const BrushPreset p = m_session->activeBrushPreset();
        m_brushInfoLabel->setText(QStringLiteral("%1 · %2px · Curve %3 · %4")
            .arg(p.name)
            .arg(m_canvas ? m_canvas->brushSize() : p.baseWidth, 0, 'f', 1)
            .arg(p.pressureCurve, 0, 'f', 2)
            .arg(currentHex.toUpper()));
    }
}

void MainWindow::refreshTextDock()
{
    const PanelNode *panel = m_session->activePanel();
    const SpeechBalloonNode *balloon = m_session->activeBalloon();
    m_refreshingTextDock = true;

    if (panel == nullptr) {
        m_textText->setReadOnly(true);
        m_textText->setHtml(makeInfoText("Text tools", "Balloon copy, narration, and SFX timing will surface here."));
        m_refreshingTextDock = false;
        return;
    }

    m_textText->setReadOnly(false);
    if (balloon != nullptr) {
        m_textText->setPlainText(balloon->text);
        m_textText->setToolTip(QString("%1 - %2").arg(balloon->label, balloon->styleName));
    } else {
        m_textText->setPlainText(panel->dialogue);
        m_textText->setToolTip(QString("%1 dialogue note").arg(panel->label));
    }
    m_refreshingTextDock = false;
}

void MainWindow::refreshPolishDock()
{
    const PanelNode *panel = m_session->activePanel();
    const ProjectDocument &document = m_session->document();

    QString body = QString("Assist queue: %1 pending job(s).").arg(document.assistQueue.size());
    if (panel != nullptr) {
        body += QString("<br/><br/>Selected panel action:<br/>%1").arg(panel->finishHint);
    }
    body += QString("<br/><br/>%1").arg(StudioProfiler::summaryLine().toHtmlEscaped());

    m_polishText->setHtml(makeInfoText("Assist revisions", body));
}

void MainWindow::refreshHistoryDock()
{
    m_historyList->clear();
    for (const QString &entry : m_session->document().history) {
        m_historyList->addItem(entry);
    }
}

void MainWindow::refreshSnapshotsDock()
{
    m_snapshotsList->blockSignals(true);
    m_snapshotsList->clear();

    const ProjectDocument &document = m_session->document();
    QHash<QString, QString> stateByLabel;
    for (const SnapshotCard &card : document.snapshots) {
        stateByLabel.insert(card.label, card.state);
    }

    const QStringList files = m_projectStore.listSnapshots();
    QHash<QString, QString> seen;
    for (const QString &snapshotId : files) {
        const QString state = stateByLabel.value(snapshotId,
            snapshotStateForFile(m_projectStore.snapshotRootPath() + QStringLiteral("/") + snapshotId + QStringLiteral("/snapshot.json")));
        auto *item = new QListWidgetItem(QString("%1 - %2").arg(snapshotId, state), m_snapshotsList);
        item->setData(Qt::UserRole, snapshotId);
        seen.insert(snapshotId, state);
    }
    for (const SnapshotCard &card : document.snapshots) {
        if (!seen.contains(card.label)) {
            auto *item = new QListWidgetItem(QString("%1 - %2 (missing)").arg(card.label, card.state), m_snapshotsList);
            item->setData(Qt::UserRole, card.label);
        }
    }

    m_snapshotsList->blockSignals(false);
}

void MainWindow::refreshQueueDock()
{
    m_assistQueueList->clear();
    for (const AssistJob &job : m_session->assistJobs()) {
        auto *item = new QListWidgetItem(
            QStringLiteral("[%1] %2 — %3").arg(assistJobStateName(job.state), job.name, job.summary),
            m_assistQueueList);
        item->setData(Qt::UserRole, job.id);
    }
    for (const AssistJobCard &job : m_session->document().assistQueue) {
        m_assistQueueList->addItem(QString("%1 - %2").arg(job.state, job.name));
    }
    m_assistCreditsLabel->setText(QStringLiteral("Credits spent: %1¢").arg(m_session->totalCreditsSpent()));
}

void MainWindow::handleTextDockEdited()
{
    if (m_refreshingTextDock) {
        return;
    }

    m_session->updateSelectedText(m_textText->toPlainText());
}

void MainWindow::handleZoomChanged(qreal zoom)
{
    if (m_zoomLabel == nullptr) {
        return;
    }
    m_zoomLabel->setText(QStringLiteral("Zoom: %1%").arg(qRound(zoom * 100.0)));
}

void MainWindow::showPanelTemplateDialog()
{
    if (m_panelTemplateLibrary == nullptr) {
        return;
    }
    PanelTemplateDialog dialog(m_panelTemplateLibrary, this);
    if (dialog.exec() == QDialog::Accepted) {
        const PanelTemplate selected = dialog.selectedTemplate();
        if (selected.id.isEmpty()) {
            return;
        }
        if (dialog.wantsCustomize()) {
            handleTemplateCustomize(selected.id);
        } else {
            handleTemplateApply(selected.id);
        }
    }
}

void MainWindow::customizeCurrentLayout()
{
    if (m_session == nullptr) {
        return;
    }
    if (const PageNode *page = m_session->activePage(); page == nullptr || page->templateLibraryId.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("Apply a template first before customizing."), 5000);
        return;
    }
    enterTemplateEditMode();
}

void MainWindow::enterTemplateEditMode()
{
    if (m_session == nullptr) {
        return;
    }
    m_session->enterTemplateEditMode();
    statusBar()->showMessage(QStringLiteral("Template edit mode - drag to add panel, Delete to remove, Ctrl+S to save, Esc to exit."), 5000);
    refreshUi();
}

void MainWindow::exitTemplateEditMode()
{
    if (m_session == nullptr) {
        return;
    }
    m_session->exitTemplateEditMode();
    statusBar()->showMessage(QStringLiteral("Template edit mode exited."), 3000);
    refreshUi();
}

void MainWindow::promptSaveAsCustom()
{
    if (m_session == nullptr || m_panelTemplateLibrary == nullptr) {
        return;
    }
    const PageNode *page = m_session->activePage();
    if (page == nullptr) {
        return;
    }
    bool accepted = false;
    const QString rawName = QInputDialog::getText(this,
        QStringLiteral("Save as custom panel template"),
        QStringLiteral("Name for your custom panel template:"),
        QLineEdit::Normal,
        QStringLiteral("My custom layout"),
        &accepted);
    if (!accepted) {
        return;
    }
    const QString name = rawName.trimmed();
    if (name.isEmpty()) {
        return;
    }
    const QString rawTags = QInputDialog::getText(this,
        QStringLiteral("Tags"),
        QStringLiteral("Tags (comma-separated, optional):"),
        QLineEdit::Normal,
        QString(),
        &accepted);
    QStringList tags;
    if (accepted && !rawTags.trimmed().isEmpty()) {
        for (const QString &tag : rawTags.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString cleaned = tag.trimmed();
            if (!cleaned.isEmpty()) {
                tags.append(cleaned);
            }
        }
    }
    PanelTemplate saved = m_session->saveCurrentAsCustom(name, tags);
    if (saved.id.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Save as custom failed"),
            QStringLiteral("Could not save the current layout as a custom template."));
        return;
    }
    statusBar()->showMessage(QString("Saved custom template: %1").arg(saved.name), 5000);
    refreshUi();
}

void MainWindow::handleGutterChanged(qreal gutter)
{
    if (m_session == nullptr) {
        return;
    }
    m_session->setTemplateGutter(gutter);
}

void MainWindow::handleTemplateApply(const QString &templateId)
{
    if (m_session == nullptr || templateId.isEmpty()) {
        return;
    }
    m_session->applyPanelTemplateFromLibrary(templateId);
    statusBar()->showMessage(QString("Applied panel template: %1").arg(templateId), 3000);
    refreshUi();
}

void MainWindow::handleTemplateCustomize(const QString &templateId)
{
    if (m_session == nullptr || templateId.isEmpty()) {
        return;
    }
    m_session->applyPanelTemplateFromLibrary(templateId);
    m_session->enterTemplateEditMode();
    statusBar()->showMessage(QStringLiteral("Customizing template - drag to add panel, Delete to remove, Ctrl+S to save, Esc to exit."), 5000);
    refreshUi();
}

void MainWindow::refreshTemplateEditorControls()
{
    if (m_templateEditorWidget == nullptr) {
        return;
    }
    const bool editing = m_session != nullptr && m_session->isTemplateEditMode();
    m_templateEditorWidget->setVisible(editing);
    m_enterTemplateEditAction->setEnabled(!editing);
    m_exitTemplateEditAction->setEnabled(editing);
    m_saveAsCustomAction->setEnabled(m_session != nullptr && m_session->activePage() != nullptr);
}

void MainWindow::refreshBalloonEditorControls()
{
    if (m_balloonEditorWidget == nullptr) {
        return;
    }
    const SpeechBalloonNode *balloon = (m_session != nullptr) ? m_session->activeBalloon() : nullptr;
    const bool showEditor = balloon != nullptr
        && m_session != nullptr
        && m_session->activeTool() == StudioTool::Balloon;
    m_balloonEditorWidget->setVisible(showEditor);

    if (m_applyBalloonStyleAction) m_applyBalloonStyleAction->setEnabled(balloon != nullptr);
    if (m_applyBalloonStyleToAllAction) m_applyBalloonStyleToAllAction->setEnabled(m_session != nullptr && m_session->activePage() != nullptr);
    if (m_resetBalloonStyleAction) m_resetBalloonStyleAction->setEnabled(balloon != nullptr);
    if (m_saveBalloonAsCustomAction) m_saveBalloonAsCustomAction->setEnabled(balloon != nullptr);

    if (balloon == nullptr) {
        if (m_balloonStyleHeaderLabel) m_balloonStyleHeaderLabel->setText(QStringLiteral("(no active balloon)"));
        return;
    }

    QString header = balloon->styleName.isEmpty()
        ? QStringLiteral("Custom (no library link)")
        : QStringLiteral("Style: %1 [%2]%3")
              .arg(balloon->styleName, balloon->styleLibraryId,
                   balloon->styleCustomized ? QStringLiteral(" • customized") : QString());
    if (m_balloonStyleHeaderLabel) m_balloonStyleHeaderLabel->setText(header);

    auto block = [](QObject *w) { w->blockSignals(true); };
    auto unblock = [](QObject *w) { w->blockSignals(false); };
    if (m_balloonShapeCombo) {
        block(m_balloonShapeCombo);
        const int shapeIdx = balloon->shapeOverride >= 0 ? balloon->shapeOverride : static_cast<int>(BalloonShape::Rounded);
        int target = m_balloonShapeCombo->findData(shapeIdx);
        if (target < 0) target = 1;
        m_balloonShapeCombo->setCurrentIndex(target);
        unblock(m_balloonShapeCombo);
    }
    if (m_balloonTailCombo) {
        block(m_balloonTailCombo);
        const int tailIdx = balloon->tailPositionOverride >= 0 ? balloon->tailPositionOverride : static_cast<int>(BalloonTailPosition::Auto);
        int target = m_balloonTailCombo->findData(tailIdx);
        if (target < 0) target = 1;
        m_balloonTailCombo->setCurrentIndex(target);
        unblock(m_balloonTailCombo);
    }
    if (m_balloonBorderWidthSpin) {
        block(m_balloonBorderWidthSpin);
        m_balloonBorderWidthSpin->setValue(balloon->borderWidthOverride > 0 ? balloon->borderWidthOverride : 0.004);
        unblock(m_balloonBorderWidthSpin);
    }
    if (m_balloonCornerRadiusSpin) {
        block(m_balloonCornerRadiusSpin);
        m_balloonCornerRadiusSpin->setValue(balloon->cornerRadiusOverride >= 0 ? balloon->cornerRadiusOverride : 0.03);
        unblock(m_balloonCornerRadiusSpin);
    }
    if (m_balloonDashedCheck) {
        block(m_balloonDashedCheck);
        m_balloonDashedCheck->setChecked(balloon->dashedOverrideSet ? balloon->dashedOverride : false);
        unblock(m_balloonDashedCheck);
    }
}

QDockWidget *MainWindow::createListDock(const QString &title, QListWidget **listWidget)
{
    auto *dock = new QDockWidget(title, this);
    dock->setObjectName(title + "Dock");
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);

    auto *list = new QListWidget(dock);
    dock->setWidget(list);
    *listWidget = list;

    return dock;
}

QDockWidget *MainWindow::createTextDock(const QString &title, QTextEdit **textWidget)
{
    auto *dock = new QDockWidget(title, this);
    dock->setObjectName(title + "Dock");
    dock->setAllowedAreas(Qt::AllDockWidgetAreas);

    auto *text = new QTextEdit(dock);
    text->setReadOnly(true);
    dock->setWidget(text);
    *textWidget = text;

    return dock;
}

void MainWindow::showBalloonStyleDialog()
{
    if (m_balloonStyleLibrary == nullptr) {
        return;
    }
    if (m_session == nullptr || m_session->activeBalloon() == nullptr) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("showBalloonStyleDialog: no active balloon selected."));
        return;
    }
    BalloonStyleDialog dialog(m_balloonStyleLibrary, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const BalloonStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) {
        return;
    }
    if (dialog.isCustomizeRequested()) {
        m_session->applyBalloonStyleFromLibrary(selected->id);
        refreshUi();
        return;
    }
    m_session->applyBalloonStyleFromLibrary(selected->id);
    refreshUi();
}

void MainWindow::applyBalloonStyleToAllOnPage()
{
    if (m_balloonStyleLibrary == nullptr || m_session == nullptr) {
        return;
    }
    BalloonStyleDialog dialog(m_balloonStyleLibrary, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const BalloonStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) {
        return;
    }
    m_session->applyBalloonStyleToAllOnPage(selected->id);
    refreshUi();
}

void MainWindow::resetActiveBalloonStyle()
{
    if (m_session == nullptr) return;
    m_session->resetActiveBalloonStyleOverrides();
    refreshUi();
}

void MainWindow::saveActiveBalloonAsCustom()
{
    if (m_session == nullptr || m_balloonStyleLibrary == nullptr) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save balloon style as custom"),
                                                tr("Style name:"), QLineEdit::Normal,
                                                tr("My balloon style"), &ok);
    if (!ok || name.isEmpty()) return;
    const BalloonStyle saved = m_session->saveCurrentBalloonStyleAsCustom(name, {});
    if (saved.id.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("saveActiveBalloonAsCustom: could not save (no active balloon or library missing)."));
    } else {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Saved balloon style '%1' as custom id=%2.").arg(name, saved.id));
    }
    refreshUi();
}

void MainWindow::handleBalloonBorderWidthChanged(qreal width)
{
    if (m_session == nullptr) return;
    m_session->setActiveBalloonBorderWidth(width);
}

void MainWindow::handleBalloonCornerRadiusChanged(qreal radius)
{
    if (m_session == nullptr) return;
    m_session->setActiveBalloonCornerRadius(radius);
}

void MainWindow::showScreentoneDialog()
{
    if (m_screentoneLibrary == nullptr) return;
    if (m_session == nullptr || m_session->activePanel() == nullptr) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("showScreentoneDialog: no active panel selected."));
        return;
    }
    ScreentoneDialog dialog(m_screentoneLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const ScreentoneStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->applyScreentoneFromLibrary(selected->id);
    refreshUi();
}

void MainWindow::applyScreentoneToAllOnPage()
{
    if (m_screentoneLibrary == nullptr || m_session == nullptr) return;
    ScreentoneDialog dialog(m_screentoneLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const ScreentoneStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->applyScreentoneToAllOnPage(selected->id);
    refreshUi();
}

void MainWindow::resetActiveTone()
{
    if (m_session == nullptr) return;
    m_session->resetActiveToneOverrides();
    refreshUi();
}

void MainWindow::saveActiveToneAsCustom()
{
    if (m_session == nullptr || m_screentoneLibrary == nullptr) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save screentone as custom"),
                                                tr("Style name:"), QLineEdit::Normal,
                                                tr("My screentone"), &ok);
    if (!ok || name.isEmpty()) return;
    const ScreentoneStyle saved = m_session->saveCurrentToneAsCustom(name, {});
    if (saved.id.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("saveActiveToneAsCustom: could not save (no active panel or library missing)."));
    } else {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Saved screentone '%1' as custom id=%2.").arg(name, saved.id));
    }
    refreshUi();
}

void MainWindow::refreshScreentoneEditorControls()
{
    if (m_screentoneEditorWidget == nullptr) return;
    const PanelNode *panel = (m_session != nullptr) ? m_session->activePanel() : nullptr;
    const bool show = panel != nullptr && m_session != nullptr
        && m_session->activeTool() == StudioTool::Tone;
    m_screentoneEditorWidget->setVisible(show);

    if (m_applyScreentoneAction) m_applyScreentoneAction->setEnabled(panel != nullptr);
    if (m_applyScreentoneToAllAction) m_applyScreentoneToAllAction->setEnabled(m_session != nullptr && m_session->activePage() != nullptr);
    if (m_resetScreentoneAction) m_resetScreentoneAction->setEnabled(panel != nullptr);
    if (m_saveScreentoneAsCustomAction) m_saveScreentoneAsCustomAction->setEnabled(panel != nullptr);

    if (panel == nullptr) {
        if (m_screentoneHeaderLabel) m_screentoneHeaderLabel->setText(QStringLiteral("(no active panel)"));
        return;
    }

    QString header;
    if (!panel->toneStyleLibraryId.isEmpty()) {
        header = QStringLiteral("Style: %1 [%2]%3")
                      .arg(panel->tonePreset, panel->toneStyleLibraryId,
                           panel->toneCustomized ? QStringLiteral(" • customized") : QString());
    } else {
        header = QStringLiteral("Preset: %1 (built-in)").arg(panel->tonePreset);
    }
    if (m_screentoneHeaderLabel) m_screentoneHeaderLabel->setText(header);

    if (m_screentoneDensitySpin) {
        m_screentoneDensitySpin->blockSignals(true);
        m_screentoneDensitySpin->setValue(panel->toneDensity >= 0 ? panel->toneDensity : 0.5);
        m_screentoneDensitySpin->blockSignals(false);
    }
    if (m_screentoneAngleSpin) {
        m_screentoneAngleSpin->blockSignals(true);
        m_screentoneAngleSpin->setValue(panel->toneAngle >= 0 ? panel->toneAngle : 0.0);
        m_screentoneAngleSpin->blockSignals(false);
    }
    if (m_screentoneScaleSpin) {
        m_screentoneScaleSpin->blockSignals(true);
        m_screentoneScaleSpin->setValue(panel->toneScale >= 0 ? panel->toneScale : 1.0);
        m_screentoneScaleSpin->blockSignals(false);
    }
}

void MainWindow::showAddSfxDialog()
{
    if (m_sfxLibrary == nullptr || m_session == nullptr) return;
    SfxDialog dialog(m_sfxLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const SfxStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->addSfxMaterialFromLibrary(selected->id);
    refreshUi();
}

void MainWindow::showApplySfxDialog()
{
    if (m_sfxLibrary == nullptr || m_session == nullptr) return;
    if (m_session->activeSfx() == nullptr) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("showApplySfxDialog: arm an SFX material first (or use Add SFX from Library)."));
        return;
    }
    SfxDialog dialog(m_sfxLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const SfxStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->applySfxFromLibraryToArmed(selected->id);
    refreshUi();
}

void MainWindow::resetActiveSfx()
{
    if (m_session == nullptr) return;
    m_session->resetActiveSfxOverrides();
    refreshUi();
}

void MainWindow::saveActiveSfxAsCustom()
{
    if (m_session == nullptr || m_sfxLibrary == nullptr) return;
    if (m_session->activeSfx() == nullptr) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save SFX as custom"),
                                                tr("Style name:"), QLineEdit::Normal,
                                                tr("My SFX"), &ok);
    if (!ok || name.isEmpty()) return;
    const SfxStyle saved = m_session->saveCurrentSfxAsCustom(name, {});
    if (saved.id.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("saveActiveSfxAsCustom: could not save (no active SFX or library missing)."));
    } else {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Saved SFX '%1' as custom id=%2.").arg(name, saved.id));
    }
    refreshUi();
}

void MainWindow::refreshSfxEditorControls()
{
    if (m_sfxEditorWidget == nullptr) return;
    const MaterialCard *sfx = (m_session != nullptr) ? m_session->activeSfx() : nullptr;
    const bool show = sfx != nullptr;
    m_sfxEditorWidget->setVisible(show);

    if (m_addSfxMaterialAction) m_addSfxMaterialAction->setEnabled(m_sfxLibrary != nullptr);
    if (m_applySfxMaterialAction) m_applySfxMaterialAction->setEnabled(sfx != nullptr);
    if (m_resetSfxAction) m_resetSfxAction->setEnabled(sfx != nullptr);
    if (m_saveSfxAsCustomAction) m_saveSfxAsCustomAction->setEnabled(sfx != nullptr);

    if (sfx == nullptr) {
        if (m_sfxHeaderLabel) m_sfxHeaderLabel->setText(QStringLiteral("(no active SFX)"));
        return;
    }

    QString header;
    if (!sfx->sfxLibraryId.isEmpty()) {
        header = QStringLiteral("Style: %1 [%2]%3")
                      .arg(sfx->name, sfx->sfxLibraryId,
                           sfx->sfxCustomized ? QStringLiteral(" • customized") : QString());
    } else {
        header = QStringLiteral("Material: %1").arg(sfx->name);
    }
    if (m_sfxHeaderLabel) m_sfxHeaderLabel->setText(header);

    if (m_sfxShapeCombo) {
        m_sfxShapeCombo->blockSignals(true);
        int shapeIdx = 0;
        if (sfx->sfxShapeOverride >= 0) shapeIdx = m_sfxShapeCombo->findData(sfx->sfxShapeOverride);
        else if (!sfx->sfxLibraryId.isEmpty() && m_sfxLibrary) {
            if (auto *s = m_sfxLibrary->byId(sfx->sfxLibraryId)) {
                shapeIdx = m_sfxShapeCombo->findData(static_cast<int>(s->shape));
            }
        }
        if (shapeIdx < 0) shapeIdx = 0;
        m_sfxShapeCombo->setCurrentIndex(shapeIdx);
        m_sfxShapeCombo->blockSignals(false);
    }
    if (m_sfxScaleSpin) {
        m_sfxScaleSpin->blockSignals(true);
        qreal scale = sfx->sfxScaleOverride;
        if (scale <= 0.0 && !sfx->sfxLibraryId.isEmpty() && m_sfxLibrary) {
            if (auto *s = m_sfxLibrary->byId(sfx->sfxLibraryId)) scale = s->scale;
        }
        if (scale <= 0.0) scale = 1.0;
        m_sfxScaleSpin->setValue(scale);
        m_sfxScaleSpin->blockSignals(false);
    }
    if (m_sfxRotationSpin) {
        m_sfxRotationSpin->blockSignals(true);
        qreal rot = sfx->sfxRotationOverride;
        if (rot < -180.0 && !sfx->sfxLibraryId.isEmpty() && m_sfxLibrary) {
            if (auto *s = m_sfxLibrary->byId(sfx->sfxLibraryId)) rot = s->rotation;
        }
        if (rot < -180.0) rot = 0.0;
        m_sfxRotationSpin->setValue(rot);
        m_sfxRotationSpin->blockSignals(false);
    }
}

void MainWindow::showTextStyleDialog()
{
    if (m_textStyleLibrary == nullptr || m_session == nullptr) return;
    if (m_session->activeBalloon() == nullptr) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("showTextStyleDialog: no active balloon."));
        return;
    }
    TextStyleDialog dialog(m_textStyleLibrary, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const TextStyle *selected = dialog.selectedStyle();
    if (selected == nullptr) return;
    m_session->applyTextStyleFromLibrary(selected->id);
    refreshUi();
}

void MainWindow::resetActiveBalloonText()
{
    if (m_session == nullptr) return;
    m_session->resetActiveBalloonTextOverrides();
    refreshUi();
}

void MainWindow::saveActiveTextStyleAsCustom()
{
    if (m_session == nullptr || m_textStyleLibrary == nullptr) return;
    if (m_session->activeBalloon() == nullptr) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save text style as custom"),
                                                tr("Style name:"), QLineEdit::Normal,
                                                tr("My text style"), &ok);
    if (!ok || name.isEmpty()) return;
    const TextStyle saved = m_session->saveCurrentTextStyleAsCustom(name, {});
    if (saved.id.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("saveActiveTextStyleAsCustom: could not save."));
    } else {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Saved text style '%1' as custom id=%2.").arg(name, saved.id));
    }
    refreshUi();
}

void MainWindow::refreshTextStyleEditorControls()
{
    if (m_textStyleEditorWidget == nullptr) return;
    const SpeechBalloonNode *balloon = (m_session != nullptr) ? m_session->activeBalloon() : nullptr;
    const bool show = balloon != nullptr;
    m_textStyleEditorWidget->setVisible(show);

    if (m_applyTextStyleAction) m_applyTextStyleAction->setEnabled(balloon != nullptr);
    if (m_resetTextStyleAction) m_resetTextStyleAction->setEnabled(balloon != nullptr);
    if (m_saveTextStyleAsCustomAction) m_saveTextStyleAsCustomAction->setEnabled(balloon != nullptr);

    if (balloon == nullptr) {
        if (m_textStyleHeaderLabel) m_textStyleHeaderLabel->setText(QStringLiteral("(no active balloon)"));
        return;
    }

    QString header;
    if (!balloon->textStyleLibraryId.isEmpty()) {
        header = QStringLiteral("Style: %1 [%2]%3")
                      .arg(balloon->textStyleLibraryId, balloon->textStyleLibraryId,
                           balloon->textCustomized ? QStringLiteral(" • customized") : QString());
    } else {
        header = QStringLiteral("No text style applied");
    }
    if (m_textStyleHeaderLabel) m_textStyleHeaderLabel->setText(header);

    if (m_textFontFamilyCombo) {
        m_textFontFamilyCombo->blockSignals(true);
        QString family = balloon->textFontFamilyOverride;
        if (family.isEmpty() && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) family = s->fontFamily;
        }
        if (family.isEmpty()) family = "Comic Sans MS";
        m_textFontFamilyCombo->setCurrentFont(QFont(family));
        m_textFontFamilyCombo->blockSignals(false);
    }
    if (m_textFontSizeSpin) {
        m_textFontSizeSpin->blockSignals(true);
        int size = balloon->textFontSizeOverride;
        if (size <= 0 && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) size = s->fontSize;
        }
        if (size <= 0) size = 12;
        m_textFontSizeSpin->setValue(static_cast<double>(size));
        m_textFontSizeSpin->blockSignals(false);
    }
    if (m_textBoldCheck) {
        m_textBoldCheck->blockSignals(true);
        bool bold = balloon->textBoldOverride;
        if (!balloon->textBoldOverrideSet && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) bold = s->bold;
        }
        m_textBoldCheck->setChecked(bold);
        m_textBoldCheck->blockSignals(false);
    }
    if (m_textItalicCheck) {
        m_textItalicCheck->blockSignals(true);
        bool italic = balloon->textItalicOverride;
        if (!balloon->textItalicOverrideSet && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) italic = s->italic;
        }
        m_textItalicCheck->setChecked(italic);
        m_textItalicCheck->blockSignals(false);
    }
    if (m_textVerticalCheck) {
        m_textVerticalCheck->blockSignals(true);
        m_textVerticalCheck->setChecked(balloon->verticalText || balloon->styleName.contains(QLatin1String("Vertical"), Qt::CaseInsensitive));
        m_textVerticalCheck->blockSignals(false);
    }
    if (m_textLetterSpacingSpin) {
        m_textLetterSpacingSpin->blockSignals(true);
        qreal spacing = balloon->textLetterSpacingOverride;
        if (spacing < -999.0 && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) spacing = s->letterSpacing;
        }
        if (spacing < -999.0) spacing = 0.0;
        m_textLetterSpacingSpin->setValue(spacing);
        m_textLetterSpacingSpin->blockSignals(false);
    }
}

void MainWindow::refreshObjectEditorControls()
{
    if (!m_objectEditorWidget) return;
    const SceneObjectNode *obj = (m_session != nullptr) ? m_session->activeObject() : nullptr;
    const bool show = obj != nullptr;
    m_objectEditorWidget->setVisible(show);
    if (!show) {
        if (m_objectSourceLabel) m_objectSourceLabel->setText(QStringLiteral("(no object selected)"));
        return;
    }
    if (m_objectSourceLabel) m_objectSourceLabel->setText(QString("%1 [%2]").arg(obj->label, obj->category));
    if (m_objectDepthSpin) {
        m_objectDepthSpin->blockSignals(true);
        m_objectDepthSpin->setValue(obj->depth);
        m_objectDepthSpin->blockSignals(false);
    }
    if (m_objectRotationSpin) {
        m_objectRotationSpin->blockSignals(true);
        m_objectRotationSpin->setValue(obj->rotation);
        m_objectRotationSpin->blockSignals(false);
    }
    if (m_objectScaleSpin) {
        m_objectScaleSpin->blockSignals(true);
        m_objectScaleSpin->setValue(obj->scale);
        m_objectScaleSpin->blockSignals(false);
    }
    if (m_objectOpacitySpin) {
        m_objectOpacitySpin->blockSignals(true);
        m_objectOpacitySpin->setValue(obj->opacity);
        m_objectOpacitySpin->blockSignals(false);
    }
}

void MainWindow::showCastLibraryDialog()
{
    if (!m_session || !m_castLibrary) return;
    CastDialog dlg(m_castLibrary, this);
    if (dlg.exec() == QDialog::Accepted && dlg.selectedEntry()) {
        m_session->addCharacterFromLibrary(dlg.selectedEntry()->id);
        refreshCastDock();
        refreshCharacterEditorControls();
    }
}

void MainWindow::newCharacterFromDialog()
{
    if (!m_session) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "New Character", "Name:", QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    QString role = QInputDialog::getText(this, "New Character", "Role:", QLineEdit::Normal, QString(), &ok);
    if (!ok || role.trimmed().isEmpty()) role = "Unnamed";
    m_session->addBlankCharacter(name.trimmed(), role.trimmed());
    refreshCastDock();
    refreshCharacterEditorControls();
}

void MainWindow::generatePoseBankForActive()
{
    if (!m_session) return;
    bool ok = m_session->generatePoseBank();
    if (ok)
        QMessageBox::information(this, "Pose Bank", "Stub pose bank generated successfully.");
    else
        QMessageBox::warning(this, "Pose Bank", "Pose bank generation failed. Requires Approved or Locked state.");
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::naturalizePoseForActive()
{
    if (!m_session) return;
    if (m_session->activeCharacter() == nullptr) {
        QMessageBox::information(this, "Naturalize Pose",
            "Select a character in the Cast dock first.");
        return;
    }
    if (m_session->activePanel() == nullptr) {
        QMessageBox::information(this, "Naturalize Pose",
            "Select a panel with strokes to naturalize.");
        return;
    }
    bool ok = m_session->naturalizePoseForActive();
    if (ok) {
        QMessageBox::information(this, "Naturalize Pose",
            "Local naturalization pass applied to the active panel based on the\n"
            "active character's pose bank. See character history for the audit entry.");
    } else {
        QMessageBox::warning(this, "Naturalize Pose",
            "Naturalization failed. The character must be Approved or Locked,\n"
            "and the active panel must contain at least one stroke.");
    }
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::openCharacterLockInspector()
{
    if (!m_session || !m_session->activeCharacter()) {
        QMessageBox::information(this, "No Active Character", "Select a character in the Cast dock first.");
        return;
    }
    if (m_characterEditorWidget) m_characterEditorWidget->setVisible(true);
    refreshCharacterEditorControls();
}

void MainWindow::removeActiveCharacter()
{
    if (!m_session || !m_session->activeCharacter()) return;
    auto reply = QMessageBox::question(this, "Remove Character",
        QString("Remove '%1' from cast?").arg(m_session->activeCharacter()->name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) return;
    int idx = m_session->activeCharacterIndex();
    m_session->removeCharacter(idx);
    refreshCastDock();
    refreshCharacterEditorControls();
}

void MainWindow::refreshCharacterEditorControls()
{
    if (!m_session) return;
    const CharacterCard *c = m_session->activeCharacter();
    if (!c) {
        if (m_characterEditorWidget) m_characterEditorWidget->setVisible(false);
        return;
    }
    m_characterStateBadge->setText(characterApprovalStateName(c->approvalState));
    QString badgeColor;
    switch (c->approvalState) {
    case CharacterApprovalState::Concept:  badgeColor = "#6b6b6b"; break;
    case CharacterApprovalState::Draft:    badgeColor = "#4a7ab5"; break;
    case CharacterApprovalState::Approved: badgeColor = "#4a9a4a"; break;
    case CharacterApprovalState::Locked:   badgeColor = "#c89a3c"; break;
    }
    m_characterStateBadge->setStyleSheet(QString("QLabel { background: %1; color: white; border-radius: 3px; padding: 2px 8px; font-weight: bold; font-size: 11px; }").arg(badgeColor));
    m_characterVersionLabel->setText(QString("v%1").arg(c->currentVersion));
    m_characterNameEdit->blockSignals(true);
    m_characterNameEdit->setText(c->name);
    m_characterNameEdit->blockSignals(false);
    m_characterRoleEdit->blockSignals(true);
    m_characterRoleEdit->setText(c->role);
    m_characterRoleEdit->blockSignals(false);
    m_characterConceptEdit->blockSignals(true);
    m_characterConceptEdit->setText(c->conceptText);
    m_characterConceptEdit->blockSignals(false);
    m_characterStructuredPromptEdit->blockSignals(true);
    m_characterStructuredPromptEdit->setText(c->structuredPromptText);
    m_characterStructuredPromptEdit->blockSignals(false);
    m_characterNegativePromptEdit->blockSignals(true);
    m_characterNegativePromptEdit->setText(c->negativePromptText);
    m_characterNegativePromptEdit->blockSignals(false);
    m_characterRefList->clear();
    for (const QString &ref : c->referenceImageRefs) m_characterRefList->addItem(ref);
    m_characterAnchorList->clear();
    for (const QString &anchor : c->styleAnchors) m_characterAnchorList->addItem(anchor);
    m_characterMoveToDraftButton->setEnabled(c->approvalState == CharacterApprovalState::Concept);
    m_characterApproveButton->setEnabled(c->approvalState == CharacterApprovalState::Draft);
    m_characterLockButton->setEnabled(c->approvalState == CharacterApprovalState::Approved);
    m_characterReopenButton->setEnabled(c->approvalState == CharacterApprovalState::Locked);
    m_characterReapproveButton->setEnabled(c->approvalState == CharacterApprovalState::Locked);
    m_characterGeneratePoseBankButton->setEnabled(
        c->approvalState == CharacterApprovalState::Approved || c->approvalState == CharacterApprovalState::Locked);
    m_characterSaveAsCustomButton->setEnabled(
        c->approvalState == CharacterApprovalState::Approved || c->approvalState == CharacterApprovalState::Locked);
    m_characterRevertCombo->clear();
    for (const CharacterVersion &v : c->history) {
        m_characterRevertCombo->addItem(
            QString("v%1 - %2").arg(v.version).arg(v.notes.isEmpty() ? characterApprovalStateName(v.approvalState) : v.notes),
            v.version);
    }
    m_characterRevertButton->setEnabled(!c->history.isEmpty());
    QString hint;
    switch (c->approvalState) {
    case CharacterApprovalState::Concept:
        hint = "Concept → Draft to begin. Fill structured prompt before approval.";
        break;
    case CharacterApprovalState::Draft:
        hint = "Draft → Approved (requires structured prompt).";
        break;
    case CharacterApprovalState::Approved:
        hint = "Approved → Locked (requires lock notes). Pose bank available.";
        break;
    case CharacterApprovalState::Locked:
        hint = "Locked → Re-approve (creates new version). Pose bank available.";
        break;
    }
    m_characterHintLabel->setText(hint);
}

void MainWindow::handleCharacterNameEdited(const QString &name)
{
    if (m_session) m_session->setActiveCharacterName(name);
    refreshCastDock();
}

void MainWindow::handleCharacterRoleEdited(const QString &role)
{
    if (m_session) m_session->setActiveCharacterRole(role);
    refreshCastDock();
}

void MainWindow::handleCharacterConceptEdited()
{
    if (!m_session || !m_characterConceptEdit) return;
    m_session->setActiveCharacterConceptText(m_characterConceptEdit->toPlainText());
}

void MainWindow::handleCharacterStructuredPromptEdited()
{
    if (!m_session || !m_characterStructuredPromptEdit) return;
    m_session->setActiveCharacterStructuredPrompt(m_characterStructuredPromptEdit->toPlainText());
}

void MainWindow::handleCharacterNegativePromptEdited()
{
    if (!m_session || !m_characterNegativePromptEdit) return;
    m_session->setActiveCharacterNegativePrompt(m_characterNegativePromptEdit->toPlainText());
}

void MainWindow::handleAddCharacterRefClicked()
{
    if (!m_session) return;
    bool ok = false;
    QString ref = QInputDialog::getText(this, "Add Reference Image", "Image description or path:", QLineEdit::Normal, QString(), &ok);
    if (!ok || ref.trimmed().isEmpty()) return;
    m_session->addActiveCharacterReferenceImageRef(ref.trimmed());
    refreshCharacterEditorControls();
}

void MainWindow::handleRemoveCharacterRefClicked()
{
    if (!m_session) return;
    auto *item = m_characterRefList->currentItem();
    if (!item) return;
    m_session->removeActiveCharacterReferenceImageRef(item->text());
    refreshCharacterEditorControls();
}

void MainWindow::handleAddCharacterAnchorClicked()
{
    if (!m_session) return;
    bool ok = false;
    QString anchor = QInputDialog::getText(this, "Add Style Anchor", "Style anchor:", QLineEdit::Normal, QString(), &ok);
    if (!ok || anchor.trimmed().isEmpty()) return;
    m_session->addActiveCharacterStyleAnchor(anchor.trimmed());
    refreshCharacterEditorControls();
}

void MainWindow::handleRemoveCharacterAnchorClicked()
{
    if (!m_session) return;
    auto *item = m_characterAnchorList->currentItem();
    if (!item) return;
    m_session->removeActiveCharacterStyleAnchor(item->text());
    refreshCharacterEditorControls();
}

void MainWindow::handleCharacterMoveToDraftClicked()
{
    if (m_session) m_session->transitionActiveCharacterTo(CharacterApprovalState::Draft);
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleCharacterApproveClicked()
{
    if (m_session) m_session->transitionActiveCharacterTo(CharacterApprovalState::Approved);
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleCharacterLockClicked()
{
    if (!m_session) return;
    bool ok = false;
    QString notes = QInputDialog::getText(this, "Lock Character", "Lock notes (required):", QLineEdit::Normal, QString(), &ok);
    if (!ok || notes.trimmed().isEmpty()) {
        QMessageBox::warning(this, "Lock Cancelled", "Lock requires non-empty lock notes.");
        return;
    }
    m_session->transitionActiveCharacterTo(CharacterApprovalState::Locked, notes.trimmed());
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleCharacterReopenClicked()
{
    if (m_session) m_session->transitionActiveCharacterTo(CharacterApprovalState::Draft);
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleCharacterReapproveClicked()
{
    if (m_session) m_session->transitionActiveCharacterTo(CharacterApprovalState::Approved);
    refreshCharacterEditorControls();
    refreshCastDock();
}

void MainWindow::handleSaveActiveCharacterAsCustomClicked()
{
    if (!m_session) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "Save as Custom", "Custom name:", QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    m_session->saveCurrentCharacterAsCustom(name.trimmed(), {});
    QMessageBox::information(this, "Saved", QString("Character saved as '%1' to library.").arg(name.trimmed()));
}
