#include "MainWindow.h"
#include "LocalAiDock.h"
#include "NavigatorDock.h"
#include "ReferenceWindow.h"

#include "ExportPipeline.h"
#include "PsdExporter.h"
#include "io/BookPublisher.h"
#include "io/CrowPackManager.h"
#include "AnimaticDialog.h"
#include "CharacterForgeDialog.h"
#include "CommandPaletteDialog.h"
#include "CrowStoreDialog.h"
#include "ModelManagerDialog.h"
#include "ScriptEditorDialog.h"
#include "ShortcutEditorDialog.h"
#include "../ai/AssistGateways.h"
#include "../ai/MangaWorldEngine.h"
#include "../ai/OnnxAiEngine.h"
#include "../render3d/AnimeCharacterBuilder.h"
#include "core/threading/ExportWorker.h"
#include <QProgressBar>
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
#include "ReaderPreviewDialog.h"
#include "Theme.h"
#include "ProjectStore.h"
#include "CrowProjectDb.h"
#include "../render3d/GlbVrmLoader.h"
#include "../render3d/WicImageCodec.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QIcon>
#include <QLineEdit>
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
#include <QSettings>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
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
#include <QStandardPaths>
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

QString MainWindow::makeInfoText(const QString &title, const QString &body)
{
    return QStringLiteral(
        "<div style='background:#1c202a;border:1px solid #2a303e;border-radius:6px;padding:8px 10px;'>"
        "<div style='color:#ef6b64;font-weight:700;font-size:10.5pt;margin:0 0 6px 0;'>%1</div>"
        "<div style='color:#d4dae6;line-height:1.45;font-size:9pt;'>%2</div>"
        "</div>")
        .arg(title, body);
}

QString MainWindow::toolLabel(StudioTool tool)
{
    switch (tool) {
    case StudioTool::Select:     return "Select";
    case StudioTool::Panel:      return "Panel";
    case StudioTool::Balloon:    return "Balloon";
    case StudioTool::Text:       return "Text";
    case StudioTool::Tone:       return "Tone";
    case StudioTool::Pencil:     return "Pencil";
    case StudioTool::Ink:        return "Ink";
    case StudioTool::Eraser:     return "Eraser";
    case StudioTool::Eyedropper: return "Eyedropper";
    case StudioTool::Fill:       return "Fill";
    case StudioTool::Gradient:   return "Gradient";
    case StudioTool::Lasso:      return "Lasso";
    case StudioTool::RectSelect: return "Rect Select";
    case StudioTool::PanelKnife: return "Panel Knife";
    }
    return "Select";
}

QString MainWindow::selectionLabel(const StudioSession *session)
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

QString MainWindow::snapshotStateForFile(const QString &filePath)
{
    QFileInfo info(filePath);
    if (!info.exists()) {
        return QStringLiteral("missing");
    }
    return QStringLiteral("pinned %1").arg(info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
}

int MainWindow::layerRowModelIndex(const QListWidget *list, int row, const StudioSession *session)
{
    if (!list || !session) return -1;
    QListWidgetItem *it = list->item(row);
    if (!it) return -1;
    const int modelIdx = it->data(Qt::UserRole + 1).toInt();
    const PageNode *pg = session->activePage();
    if (!pg || modelIdx < 0 || modelIdx >= pg->layers.size()) return -1;
    return modelIdx;
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_session = new StudioSession(this);
    m_localGatewayClient = new CrowAi::LocalGatewayClient(this);
    m_session->setGatewayClient(m_localGatewayClient);
    connect(m_session, &StudioSession::assistJobRevisionOffered, this, [this](const QString &jobId) {
        const AssistJob *job = m_session ? m_session->assistJobById(jobId) : nullptr;
        if (!job || !job->taskType.contains(QLatin1String("prop_to_3d"))) return;
        const QJsonObject rev = QJsonDocument::fromJson(job->offeredRevision.summary.toUtf8()).object();
        const QString saved = rev.value(QStringLiteral("savedGlbPath")).toString();
        const QString relBlob = rev.value(QStringLiteral("relativeBlobPath")).toString();
        const bool autoStage = rev.value(QStringLiteral("autoStage")).toBool(true);
        const QString socketBone = rev.value(QStringLiteral("socketBone")).toString(QStringLiteral("floor"));
        if (saved.isEmpty() || !QFileInfo::exists(saved)) {
            statusBar()->showMessage(
                QStringLiteral("Local 3D prop job offered, but GLB file was missing: %1").arg(saved), 9000);
            return;
        }
        if (m_panel3DManager) {
            m_panel3DManager->invalidateModel(saved);
        }
        if (autoStage && m_session->activePanel()) {
            PanelScene3D sc = m_session->activePanel3DScene();
            if (!sc.enabled) {
                m_session->enable3DOnActivePanel(QStringLiteral("builtin://mannequin"));
                sc = m_session->activePanel3DScene();
            }
            const Render3D::VrmModel propModel = Render3D::GlbVrmLoader::loadFromFile(saved);
            const QString blobsRoot = m_panel3DManager ? m_panel3DManager->projectBlobsRoot() : QString();
            const bool insideBlobs = !blobsRoot.isEmpty() && !relBlob.isEmpty()
                && QFileInfo(saved).absoluteFilePath().startsWith(QFileInfo(blobsRoot).absoluteFilePath(), Qt::CaseInsensitive);
            StagePropItem prop;
            prop.id = QStringLiteral("ai-prop-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
            prop.propKey = insideBlobs ? relBlob : QFileInfo(saved).absoluteFilePath();
            prop.socketBone = socketBone.trimmed().isEmpty() ? QStringLiteral("floor") : socketBone.trimmed();
            prop.floorSnap = (prop.socketBone.compare(QLatin1String("floor"), Qt::CaseInsensitive) == 0);
            prop.scale = propModel.valid
                ? Panel3DManager::recommendedPropScaleForModel(propModel, prop.floorSnap ? 0.65 : 0.35)
                : 1.0;
            if (!prop.floorSnap && !sc.characters.isEmpty()) {
                prop.characterId = sc.characters.first().id;
            } else {
                prop.worldPos = QVector3D(0.35f, 0.0f, 0.25f);
            }
            sc.props.append(prop);
            m_session->updateActivePanel3DScene(sc, true);
            m_session->acceptAssistRevision(jobId);
            refreshUi();
            statusBar()->showMessage(
                QStringLiteral("Staged local 3D prop into active panel: %1").arg(QFileInfo(saved).fileName()), 9000);
        } else {
            statusBar()->showMessage(
                QStringLiteral("Local 3D prop ready: %1").arg(saved), 9000);
        }
    });
    connect(m_session, &StudioSession::assistJobStateChanged, this,
            [this](const QString &jobId, AssistJobState, AssistJobState newState) {
        if (newState != AssistJobState::FailedRetryable && newState != AssistJobState::FailedTerminal) return;
        const AssistJob *job = m_session ? m_session->assistJobById(jobId) : nullptr;
        if (!job || !job->taskType.contains(QLatin1String("prop_to_3d"))) return;
        statusBar()->showMessage(QStringLiteral("Local 3D prop job failed: %1").arg(job->lastError), 9000);
    });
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

    m_shortcutManager.loadFromFile(shortcutsFilePath());
    buildMenus();
    applyShortcutsFromManager();
    buildStatusBar();
    buildCanvas();
    buildDockPanels();
    loadStudioProject();
    bindSession();
    m_isDirty = false;
    refreshUi();

    setDockNestingEnabled(true);
}

MainWindow::~MainWindow()
{
    shutdownAsyncExport();
}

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
    auto *openStoryAction = fileMenu->addAction("Open Story...");
    m_recentProjectsMenu = fileMenu->addMenu("Open Recent");
    rebuildRecentProjectsMenu();
    connect(openStoryAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString filePath = QFileDialog::getOpenFileName(
            this,
            QStringLiteral("Open Crow Studio Story"),
            m_projectRootPath,
            QStringLiteral("Crow Studio Project (*.crow);;All Files (*.*)"));
        if (filePath.isEmpty()) return;
        QString err;
        if (!openProjectFromCrow(filePath, &err)) {
            QMessageBox::warning(this, QStringLiteral("Open Story"), err.isEmpty() ? QStringLiteral("Failed to open project file.") : err);
        }
    });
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
            m_activeProjectCrowPath.isEmpty() ? (m_projectRootPath + QStringLiteral("/project.crow")) : m_activeProjectCrowPath,
            QStringLiteral("Crow Studio Project (*.crow);;All Files (*.*)"));
        if (dbPath.isEmpty()) return;
        QString err;
        if (saveProjectToCrow(dbPath, &err)) {
            statusBar()->showMessage(QStringLiteral("Saved Crow Studio project: %1").arg(dbPath), 5000);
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
        QString err;
        if (!openProjectFromCrow(dbPath, &err)) {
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
        MaterialCard card;
        card.id = asset.id;
        card.name = asset.name;
        card.category = asset.category;
        card.source = asset.source;
        card.createdAt = asset.createdAt;
        m_session->addMaterialToLibrary(asset, card);
        refreshMaterialsDock();
        QMessageBox::information(this, "Imported", QString("Material '%1' added to library.").arg(asset.name));
    });
    auto *importPsdAction = fileMenu->addAction("Import Layered PSD (.psd)...");
    connect(importPsdAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString filePath = QFileDialog::getOpenFileName(
            this, QStringLiteral("Import Layered PSD"), QString(), QStringLiteral("Photoshop Documents (*.psd)"));
        if (filePath.isEmpty()) return;
        PageNode importedPage;
        importedPage.id = QStringLiteral("page-psd-%1").arg(QDateTime::currentMSecsSinceEpoch());
        importedPage.title = QFileInfo(filePath).completeBaseName();
        const QString blobsDir = QDir(m_projectRootPath).filePath(QStringLiteral("blobs"));
        const PsdImportResult res = PsdExporter::importPsdToPage(filePath, blobsDir, importedPage);
        if (!res.success) {
            QMessageBox::warning(this, QStringLiteral("Import PSD Failed"), res.errorMessage);
            return;
        }
        ProjectDocument doc = m_session->document();
        doc.pages.append(importedPage);
        const int newIdx = static_cast<int>(doc.pages.size()) - 1;
        m_session->replaceDocument(doc, newIdx, 0);
        QString summary = QStringLiteral("Imported %1 layer(s), %2 group(s), %3 mask(s) (%4x%5, %6-bit %7).")
            .arg(res.importedLayerCount).arg(res.importedGroupCount).arg(res.importedMaskCount)
            .arg(res.width).arg(res.height).arg(res.bitDepth).arg(res.colorModeName);
        if (!res.report.isEmpty()) {
            summary += QStringLiteral("\n\nImport notes:\n- ") + res.report.join(QStringLiteral("\n- "));
        }
        QMessageBox::information(this, QStringLiteral("PSD Imported"), summary);
    });
    auto *exportPdfAction = fileMenu->addAction("Export Print PDF");
    auto *exportPngAction = fileMenu->addAction("Export PNG");
    auto *exportJpegAction = fileMenu->addAction("Export JPEG Proof...");
    auto *exportTiffAction = fileMenu->addAction("Export Print TIFF (600 DPI)...");
    auto *exportPsdAction = fileMenu->addAction("Export Multi-Layer PSD (.psd)");
    auto *exportEpubAction = fileMenu->addAction("Export EPUB 3 (Fixed-Layout)...");
    auto *exportBoothAction = fileMenu->addAction("Export Booth.pm Digital ZIP...");
    auto *exportCbzAction = fileMenu->addAction("Export CBZ Comic Archive (.cbz)...");
    exportCbzAction->setObjectName(QStringLiteral("actionExportCbz"));
    auto *exportCrowPackAction = fileMenu->addAction("Export Signed .crowpack Asset Bundle...");
    auto *installCrowPackAction = fileMenu->addAction("Install .crowpack Asset Bundle...");
    connect(exportCrowPackAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString outPath = QFileDialog::getSaveFileName(
            this, QStringLiteral("Export Signed .crowpack Asset Bundle"),
            m_projectRootPath + QStringLiteral("/exports/studio_pack.crowpack"),
            QStringLiteral("CrowPack Asset Bundle (*.crowpack)"));
        if (outPath.isEmpty()) return;
        CrowPackManifest m;
        m.packId = QStringLiteral("crow-chapter-pack");
        m.name = m_session->document().title + QStringLiteral(" Assets");
        m.author = QStringLiteral("Crow Studio Creator");
        m.version = QStringLiteral("1.0.0");
        QMap<QString, QByteArray> payloads;
        payloads.insert(QStringLiteral("project_metadata.json"),
            QJsonDocument(serializeDocument(m_session->document())).toJson(QJsonDocument::Compact));
        QString err;
        if (CrowPackManager::createPack(outPath, m, payloads, QImage(), &err)) {
            QMessageBox::information(this, QStringLiteral("CrowPack Created"),
                QStringLiteral("Signed .crowpack saved to:\n%1").arg(outPath));
        } else {
            QMessageBox::warning(this, QStringLiteral("CrowPack Export Failed"), err);
        }
    });
    connect(installCrowPackAction, &QAction::triggered, this, [this]() {
        const QString inPath = QFileDialog::getOpenFileName(
            this, QStringLiteral("Install Signed .crowpack Asset Bundle"),
            m_projectRootPath, QStringLiteral("CrowPack Asset Bundle (*.crowpack)"));
        if (inPath.isEmpty()) return;
        const QString installRoot = QDir(m_projectRootPath).filePath(QStringLiteral("installed_packs"));
        QStringList installed;
        CrowPackManifest man;
        QString err;
        if (CrowPackManager::installPack(inPath, installRoot, &installed, &man, &err)) {
            QMessageBox::information(this, QStringLiteral("CrowPack Installed"),
                QStringLiteral("Verified SHA-256 & installed '%1' (%2 files).").arg(man.name).arg(installed.size()));
        } else {
            QMessageBox::warning(this, QStringLiteral("CrowPack Verification Failed"), err);
        }
    });
    auto *exportWebtoonAction = fileMenu->addAction("Export Webtoon Strip (800px Slices)...");
    auto *webtoonSimAction = fileMenu->addAction("Webtoon Smartphone Pacing Simulator...");
    fileMenu->addSeparator();
    auto *compliancePreflightAction = fileMenu->addAction("Clean-Room AI Compliance Preflight...");

    m_asyncExportMenuActions = {exportPdfAction, exportPngAction, exportJpegAction, exportTiffAction, exportPsdAction};

    auto selectedExportIndices = [this]() {
        QList<int> indices;
        if (m_session) {
            const int n = m_session->document().pages.size();
            for (int i = 0; i < n; ++i) indices.append(i);
        }
        return indices;
    };

    connect(exportPdfAction, &QAction::triggered, this, [this, selectedExportIndices]() {
        ExportProfile profile;
        profile.name = "Print PDF";
        profile.format = ExportFormat::Pdf;
        profile.colorMode = ColorMode::Grayscale;
        profile.dpi = 600;
        profile.exportAllPages = true;
        ExportPipeline preflightPipe(m_session);
        preflightPipe.setScreentoneLibrary(m_screentoneLibrary);
        preflightPipe.setBalloonStyleLibrary(m_balloonStyleLibrary);
        preflightPipe.setTextStyleLibrary(m_textStyleLibrary);
        const auto preflight = preflightPipe.runPreflight(profile);
        if (!preflight.passed) {
            QMessageBox::warning(this, "Export", preflight.errors.join("\n"));
            return;
        }
        const QString outPath = QFileDialog::getSaveFileName(this, "Export Print PDF",
            m_projectRootPath + "/exports/page.pdf", "PDF Files (*.pdf)");
        if (outPath.isEmpty()) return;
        profile.outputDirectory = QFileInfo(outPath).absolutePath();
        profile.outputFileName = outPath;
        if (!startAsyncExport(selectedExportIndices(), profile, outPath)) {
            QMessageBox::warning(this, "Export", "An export is already running or no pages are available.");
        }
    });
    connect(exportPngAction, &QAction::triggered, this, [this, selectedExportIndices]() {
        ExportProfile profile;
        profile.name = "PNG 600dpi";
        profile.format = ExportFormat::Png;
        profile.colorMode = ColorMode::Grayscale;
        profile.dpi = 600;
        profile.exportAllPages = true;
        ExportPipeline preflightPipe(m_session);
        preflightPipe.setScreentoneLibrary(m_screentoneLibrary);
        preflightPipe.setBalloonStyleLibrary(m_balloonStyleLibrary);
        preflightPipe.setTextStyleLibrary(m_textStyleLibrary);
        const auto preflight = preflightPipe.runPreflight(profile);
        if (!preflight.passed) {
            QMessageBox::warning(this, "Export", preflight.errors.join("\n"));
            return;
        }
        const QString outDir = QFileDialog::getExistingDirectory(this, "Export PNG Folder",
            m_projectRootPath + "/exports");
        if (outDir.isEmpty()) return;
        profile.outputDirectory = outDir;
        if (!startAsyncExport(selectedExportIndices(), profile)) {
            QMessageBox::warning(this, "Export", "An export is already running or no pages are available.");
        }
    });
    connect(exportTiffAction, &QAction::triggered, this, [this, selectedExportIndices]() {
        const QStringList modes{QStringLiteral("Grayscale (B&W Print)"), QStringLiteral("RGB"), QStringLiteral("CMYK")};
        bool okMode = false;
        const QString choice = QInputDialog::getItem(this, QStringLiteral("Export TIFF"), QStringLiteral("Color mode:"), modes, 0, false, &okMode);
        if (!okMode) return;
        const QString outDir = QFileDialog::getExistingDirectory(this, QStringLiteral("Export TIFF Folder"),
            m_projectRootPath + QStringLiteral("/exports"));
        if (outDir.isEmpty()) return;
        ExportProfile profile;
        profile.name = QStringLiteral("Print TIFF 600");
        profile.format = ExportFormat::Tiff;
        profile.dpi = 600;
        profile.colorMode = (choice == modes[2]) ? ColorMode::Cmyk : ((choice == modes[1]) ? ColorMode::Rgb : ColorMode::Grayscale);
        profile.exportAllPages = true;
        profile.outputDirectory = outDir;
        ExportPipeline preflightPipe(m_session);
        preflightPipe.setScreentoneLibrary(m_screentoneLibrary);
        preflightPipe.setBalloonStyleLibrary(m_balloonStyleLibrary);
        preflightPipe.setTextStyleLibrary(m_textStyleLibrary);
        const auto preflight = preflightPipe.runPreflight(profile);
        if (!preflight.passed) {
            QMessageBox::warning(this, "Export TIFF", preflight.errors.join("\n"));
            return;
        }
        if (!startAsyncExport(selectedExportIndices(), profile)) {
            QMessageBox::warning(this, QStringLiteral("Export TIFF"), QStringLiteral("An export is already running."));
        }
    });
    connect(exportPsdAction, &QAction::triggered, this, [this, selectedExportIndices]() {
        ExportProfile profile;
        profile.name = "Multi-Layer PSD 600dpi";
        profile.format = ExportFormat::Psd;
        profile.colorMode = ColorMode::Rgb;
        profile.dpi = 600;
        profile.exportAllPages = true;
        ExportPipeline preflightPipe(m_session);
        preflightPipe.setScreentoneLibrary(m_screentoneLibrary);
        preflightPipe.setBalloonStyleLibrary(m_balloonStyleLibrary);
        preflightPipe.setTextStyleLibrary(m_textStyleLibrary);
        const auto preflight = preflightPipe.runPreflight(profile);
        if (!preflight.passed) {
            QMessageBox::warning(this, "Export PSD", preflight.errors.join("\n"));
            return;
        }
        const QString outDir = QFileDialog::getExistingDirectory(this, "Export Multi-Layer PSD Folder",
            m_projectRootPath + "/exports");
        if (outDir.isEmpty()) return;
        profile.outputDirectory = outDir;
        if (!startAsyncExport(selectedExportIndices(), profile)) {
            QMessageBox::warning(this, "Export PSD", "An export is already running or no pages are available.");
        }
    });
    connect(exportJpegAction, &QAction::triggered, this, [this, selectedExportIndices]() {
        ExportProfile profile;
        profile.name = QStringLiteral("JPEG Proof 300dpi");
        profile.format = ExportFormat::Jpeg;
        profile.colorMode = ColorMode::Rgb;
        profile.dpi = 300;
        profile.exportAllPages = true;
        const QString outDir = QFileDialog::getExistingDirectory(this, QStringLiteral("Export JPEG Proof Folder"),
            m_projectRootPath + QStringLiteral("/exports/jpeg"));
        if (outDir.isEmpty()) return;
        profile.outputDirectory = outDir;
        if (!startAsyncExport(selectedExportIndices(), profile)) {
            QMessageBox::warning(this, QStringLiteral("Export JPEG"), QStringLiteral("An export is already running or no pages are available."));
        }
    });
    connect(exportEpubAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString outPath = QFileDialog::getSaveFileName(
            this, QStringLiteral("Export Fixed-Layout EPUB 3"),
            m_projectRootPath + QStringLiteral("/exports/chapter.epub"),
            QStringLiteral("EPUB 3 eBook (*.epub)"));
        if (outPath.isEmpty()) return;
        BookPublishOptions opts;
        opts.dpi = 200;
        opts.panel3DManager = m_panel3DManager.get();
        opts.screentoneLibrary = m_screentoneLibrary;
        opts.balloonStyleLibrary = m_balloonStyleLibrary;
        opts.textStyleLibrary = m_textStyleLibrary;
        opts.blobsRootPath = QDir(m_projectRootPath).filePath(QStringLiteral("blobs"));
        const BookPublishResult res = BookPublisher::exportEpub3(m_session->document(), outPath, opts);
        if (res.success) {
            QMessageBox::information(this, QStringLiteral("EPUB 3 Export"),
                QStringLiteral("Exported %1-page Fixed-Layout EPUB 3 to:\n%2").arg(res.pageCount).arg(res.outputPath));
        } else {
            QMessageBox::warning(this, QStringLiteral("EPUB 3 Export"), res.errorMessage);
        }
    });
    connect(exportBoothAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString outPath = QFileDialog::getSaveFileName(
            this, QStringLiteral("Export Booth.pm Digital ZIP"),
            m_projectRootPath + QStringLiteral("/exports/chapter_booth.zip"),
            QStringLiteral("ZIP Package (*.zip)"));
        if (outPath.isEmpty()) return;
        BookPublishOptions opts;
        opts.dpi = 200;
        opts.includeCleanRoomCert = true;
        opts.panel3DManager = m_panel3DManager.get();
        opts.screentoneLibrary = m_screentoneLibrary;
        opts.balloonStyleLibrary = m_balloonStyleLibrary;
        opts.textStyleLibrary = m_textStyleLibrary;
        opts.blobsRootPath = QDir(m_projectRootPath).filePath(QStringLiteral("blobs"));
        const BookPublishResult res = BookPublisher::exportBoothZip(m_session->document(), outPath, opts);
        if (res.success) {
            QMessageBox::information(this, QStringLiteral("Booth.pm Export"),
                QStringLiteral("Exported %1-page Booth.pm ZIP (with cover, pages, README, and Clean-Room certificate) to:\n%2")
                    .arg(res.pageCount).arg(res.outputPath));
        } else {
            QMessageBox::warning(this, QStringLiteral("Booth.pm Export"), res.errorMessage);
        }
    });
    connect(exportCbzAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString outPath = QFileDialog::getSaveFileName(
            this, QStringLiteral("Export CBZ Comic Archive"),
            m_projectRootPath + QStringLiteral("/exports/chapter.cbz"),
            QStringLiteral("CBZ Comic Archive (*.cbz)"));
        if (outPath.isEmpty()) return;
        BookPublishOptions opts;
        opts.dpi = 200;
        opts.includeCleanRoomCert = true;
        opts.panel3DManager = m_panel3DManager.get();
        opts.screentoneLibrary = m_screentoneLibrary;
        opts.balloonStyleLibrary = m_balloonStyleLibrary;
        opts.textStyleLibrary = m_textStyleLibrary;
        opts.blobsRootPath = QDir(m_projectRootPath).filePath(QStringLiteral("blobs"));
        const BookPublishResult res = BookPublisher::exportCbz(m_session->document(), outPath, opts);
        if (res.success) {
            QMessageBox::information(this, QStringLiteral("CBZ Export"),
                QStringLiteral("Exported %1-page CBZ archive (with ComicInfo.xml) to:\n%2")
                    .arg(res.pageCount).arg(res.outputPath));
        } else {
            QMessageBox::warning(this, QStringLiteral("CBZ Export"), res.errorMessage);
        }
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
                QStringLiteral("Exported %1 smart-cut PNG slice(s) (800px wide, %2px total height) to:\n%3")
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
        const QStringList platforms{
            QStringLiteral("WEBTOON Canvas"),
            QStringLiteral("WEBTOON Contest (Strict No-AI)"),
            QStringLiteral("Tapas (Strict No-AI Art)"),
            QStringLiteral("Shonen Jump+ / Manga Plus"),
            QStringLiteral("Amazon Kindle / KDP"),
            QStringLiteral("Steam Store (Visual Novel / Comic)"),
            QStringLiteral("Print B4 / Commercial Press")
        };
        const int defIdx = (m_session->readingDirection() == ReadingDirection::VerticalScroll) ? 0 : 3;
        bool okChoice = false;
        const QString picked = QInputDialog::getItem(
            this, QStringLiteral("Target Submission Platform"),
            QStringLiteral("Audit provenance & disclosure requirements for:"), platforms, defIdx, false, &okChoice);
        if (!okChoice) return;
        const int pIdx = qMax(0, platforms.indexOf(picked));
        const TargetPlatform target = static_cast<TargetPlatform>(pIdx);
        const CleanRoomCertificate cert = CompliancePreflight::auditDocument(m_session->document(), target);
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
    auto *cutAction = editMenu->addAction("Cut");
    cutAction->setShortcut(QKeySequence::Cut);
    auto *copyAction = editMenu->addAction("Copy");
    copyAction->setShortcut(QKeySequence::Copy);
    auto *pasteAction = editMenu->addAction("Paste");
    pasteAction->setShortcut(QKeySequence::Paste);
    auto *duplicateAction = editMenu->addAction("Duplicate Selection");
    duplicateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    connect(duplicateAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->duplicateSelection();
    });
    auto *freeTransformAction = editMenu->addAction("Free Transform Selection");
    freeTransformAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));
    connect(freeTransformAction, &QAction::triggered, this, [this]() {
        if (!m_session || !m_session->hasSelection()) return;
        if (m_canvas && m_canvas->beginFreeTransform()) {
            m_canvas->setFocus();
            return;
        }
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Free Transform Selection"));
        auto *lay = new QFormLayout(&dlg);
        auto *sx = new QDoubleSpinBox(&dlg); sx->setRange(0.1, 5.0); sx->setSingleStep(0.1); sx->setValue(1.0);
        auto *sy = new QDoubleSpinBox(&dlg); sy->setRange(0.1, 5.0); sy->setSingleStep(0.1); sy->setValue(1.0);
        auto *rot = new QDoubleSpinBox(&dlg); rot->setRange(-360.0, 360.0); rot->setSingleStep(5.0); rot->setValue(0.0);
        lay->addRow(QStringLiteral("Scale X:"), sx);
        lay->addRow(QStringLiteral("Scale Y:"), sy);
        lay->addRow(QStringLiteral("Rotate (deg):"), rot);
        auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        lay->addRow(btns);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        if (dlg.exec() == QDialog::Accepted) {
            m_session->applyFreeTransformToSelection(sx->value(), sy->value(), rot->value());
        }
    });
    auto *magicWandAction = editMenu->addAction("Magic Wand Select (Panel Center)");
    magicWandAction->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_W));
    connect(magicWandAction, &QAction::triggered, this, [this]() {
        if (m_canvas && m_session) {
            const PanelNode *pn = m_session->activePanel();
            const QPointF pt = pn ? m_canvas->mapPageNormalizedToWidget(pn->normalizedRect.center()) : m_canvas->rect().center();
            m_canvas->triggerMagicWandAt(pt, 0.14);
        }
    });
    editMenu->addSeparator();
    auto *deleteSelectionAction = editMenu->addAction("Delete Selection");
    deleteSelectionAction->setShortcut(QKeySequence(Qt::Key_Delete));
    editMenu->addSeparator();
    auto *findReplaceAction = editMenu->addAction("Find && Replace Dialogue...");
    findReplaceAction->setShortcuts({QKeySequence::Find, QKeySequence(Qt::CTRL | Qt::Key_H)});
    connect(findReplaceAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Find & Replace (All Pages)"));
        auto *lay = new QFormLayout(&dlg);
        auto *findEdit = new QLineEdit(&dlg);
        auto *replEdit = new QLineEdit(&dlg);
        auto *caseChk = new QCheckBox(QStringLiteral("Case sensitive"), &dlg);
        auto *statusLbl = new QLabel(QStringLiteral("Enter dialogue or SFX text to search across all pages."), &dlg);
        lay->addRow(QStringLiteral("Find:"), findEdit);
        lay->addRow(QStringLiteral("Replace with:"), replEdit);
        lay->addRow(QString(), caseChk);
        lay->addRow(statusLbl);
        auto *btnRow = new QHBoxLayout();
        auto *countBtn = new QPushButton(QStringLiteral("Count"), &dlg);
        auto *replNextBtn = new QPushButton(QStringLiteral("Replace Next"), &dlg);
        auto *replAllBtn = new QPushButton(QStringLiteral("Replace All"), &dlg);
        auto *closeBtn = new QPushButton(QStringLiteral("Close"), &dlg);
        btnRow->addWidget(countBtn);
        btnRow->addWidget(replNextBtn);
        btnRow->addWidget(replAllBtn);
        btnRow->addWidget(closeBtn);
        lay->addRow(btnRow);
        connect(countBtn, &QPushButton::clicked, &dlg, [&]() {
            const int n = m_session->countTextMatches(findEdit->text(), caseChk->isChecked());
            statusLbl->setText(QStringLiteral("Found %1 match(es) across chapter.").arg(n));
        });
        connect(replNextBtn, &QPushButton::clicked, &dlg, [&]() {
            const int n = m_session->findReplaceText(findEdit->text(), replEdit->text(), caseChk->isChecked(), false);
            statusLbl->setText(n > 0 ? QStringLiteral("Replaced 1 occurrence.") : QStringLiteral("No matches found."));
        });
        connect(replAllBtn, &QPushButton::clicked, &dlg, [&]() {
            const int n = m_session->findReplaceText(findEdit->text(), replEdit->text(), caseChk->isChecked(), true);
            statusLbl->setText(QStringLiteral("Replaced %1 occurrence(s) across chapter.").arg(n));
        });
        connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
        dlg.exec();
    });
    editMenu->addSeparator();
    auto *bringForwardAction = editMenu->addAction("Bring Forward");
    bringForwardAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketRight));
    auto *sendBackwardAction = editMenu->addAction("Send Back");
    sendBackwardAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));
    auto *preferencesAction = editMenu->addAction("Preferences...");
    preferencesAction->setObjectName(QStringLiteral("actionPreferences"));
    connect(preferencesAction, &QAction::triggered, this, &MainWindow::showPreferencesDialog);
    auto *shortcutsAction = editMenu->addAction("Keyboard Shortcuts...");
    shortcutsAction->setObjectName(QStringLiteral("actionKeyboardShortcuts"));
    connect(shortcutsAction, &QAction::triggered, this, &MainWindow::showShortcutEditorDialog);
    auto *scriptEditorAction = editMenu->addAction("Chapter Script && Lettering Editor...");
    scriptEditorAction->setObjectName(QStringLiteral("actionScriptEditor"));
    scriptEditorAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    connect(scriptEditorAction, &QAction::triggered, this, &MainWindow::showScriptEditorDialog);

    auto *pageMenu = menuBar()->addMenu("&Page");
    auto *addPageAction = pageMenu->addAction("Add Page");
    auto *duplicatePageAction = pageMenu->addAction("Duplicate Page");
    auto *splitPanelAction = pageMenu->addAction("Split Panel");
    auto *slantSplitAction = pageMenu->addAction("Slant-Split Panel (Action Cut)");
    slantSplitAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K));
    connect(slantSplitAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->slantSplitActivePanel(0.07);
    });
    auto *convertPolyAction = pageMenu->addAction("Convert Panel to Slanted Polygon");
    convertPolyAction->setObjectName(QStringLiteral("actionConvertPanelPolygon"));
    connect(convertPolyAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->convertActivePanelToPolygon();
    });
    auto *borderlessAction = pageMenu->addAction("Toggle Panel Borderless (Tachikiri)");
    borderlessAction->setObjectName(QStringLiteral("actionTogglePanelBorderless"));
    connect(borderlessAction, &QAction::triggered, this, [this]() {
        if (m_session && m_session->activePanel()) {
            m_session->setActivePanelBorderless(!m_session->activePanel()->borderless);
        }
    });
    auto *fullBleedAction = pageMenu->addAction("Toggle Panel Full-Bleed");
    fullBleedAction->setObjectName(QStringLiteral("actionTogglePanelFullBleed"));
    connect(fullBleedAction, &QAction::triggered, this, [this]() {
        if (m_session) m_session->toggleActivePanelFullBleed();
    });
    pageMenu->addSeparator();
    m_applyTemplateAction = pageMenu->addAction("Apply Panel Template...");
    m_applyTemplateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    m_customizeLayoutAction = pageMenu->addAction("Customize Current Layout...");
    m_enterTemplateEditAction = pageMenu->addAction("Enter Template Edit Mode");
    m_exitTemplateEditAction = pageMenu->addAction("Exit Template Edit Mode");
    m_saveAsCustomAction = pageMenu->addAction("Save Current Layout as Custom...");

    auto *castMenu = menuBar()->addMenu("&Cast");
    m_openCharacterForgeAction = castMenu->addAction("Character Forge...");
    m_openCharacterForgeAction->setObjectName(QStringLiteral("openCharacterForgeAction"));
    m_openCharacterForgeAction->setShortcut(QKeySequence("Ctrl+Alt+C"));
    connect(m_openCharacterForgeAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        PanelScene3D curScene = m_session->activePanel3DScene();
        const QString existingUri = (!curScene.characters.isEmpty()) ? curScene.characters[0].vrmFilePath : QString();
        const auto initParams = Render3D::AnimeCharacterBuilder::isAnimeBuiltinUri(existingUri)
            ? Render3D::AnimeCharacterBuilder::fromUri(existingUri)
            : Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective"));
        CharacterForgeDialog dlg(m_panel3DManager.get(), initParams, this);
        if (dlg.exec() != QDialog::Accepted) return;
        const QString uri = dlg.resultUri();
        if (!curScene.enabled || curScene.characters.isEmpty()) {
            m_session->enable3DOnActivePanel(uri);
        } else {
            curScene.characters[0].vrmFilePath = uri;
            curScene.characters[0].displayName = QStringLiteral("Anime (%1)").arg(dlg.resultParams().presetName);
            m_session->updateActivePanel3DScene(curScene, true);
        }
    });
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
    auto *matImportAction = materialsMenu->addAction("Import Material...");
    connect(matImportAction, &QAction::triggered, importMaterialAction, &QAction::trigger);
    m_generateMissingAssetAction = materialsMenu->addAction("Generate Missing Asset");
    auto *crowStoreAction = materialsMenu->addAction("Crow Asset Store (Browse && Share)...");
    crowStoreAction->setObjectName(QStringLiteral("actionCrowStore"));
    crowStoreAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+S")));
    crowStoreAction->setIcon(StudioIcons::icon(StudioIconId::Store, 18));
    crowStoreAction->setIconText(QStringLiteral("Crow Store"));
    connect(crowStoreAction, &QAction::triggered, this, [this]() {
        CrowStoreDialog dlg(this, true);
        connect(&dlg, &CrowStoreDialog::packInstalled, this, [this](const InstalledStorePack &pack) {
            statusBar()->showMessage(QStringLiteral("Installed store pack '%1' v%2 (%3 files).")
                .arg(pack.name, pack.version).arg(pack.installedFiles.size()), 5000);
        });
        dlg.exec();
    });
    m_generateMissingAssetAction->setObjectName(QStringLiteral("actionGenerateMissingAsset"));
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
    m_addSfxMaterialAction->setShortcut(QKeySequence("Ctrl+Alt+S"));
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
    auto *localPropAction = assistMenu->addAction("Generate 3D Prop (Local Hunyuan3D / TRELLIS)...");
    m_localPropAction = localPropAction;
    if (m_generateMissingAssetAction) {
        connect(m_generateMissingAssetAction, &QAction::triggered, localPropAction, &QAction::trigger);
    }
    connect(localPropAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Generate 3D Prop (Local Hunyuan3D / TRELLIS)"));
        dlg.resize(500, 290);
        auto *form = new QFormLayout(&dlg);

        auto *provCombo = new QComboBox(&dlg);
        provCombo->addItems({QStringLiteral("hunyuan3d"), QStringLiteral("trellis")});

        auto *endpointEdit = new QLineEdit(QStringLiteral("http://127.0.0.1:7860"), &dlg);
        connect(provCombo, &QComboBox::currentTextChanged, &dlg, [endpointEdit](const QString &p) {
            const QString cur = endpointEdit->text().trimmed();
            if (cur == QLatin1String("http://127.0.0.1:7860") || cur == QLatin1String("http://127.0.0.1:7861") || cur.isEmpty()) {
                endpointEdit->setText(p == QLatin1String("trellis")
                    ? QStringLiteral("http://127.0.0.1:7861")
                    : QStringLiteral("http://127.0.0.1:7860"));
            }
        });

        auto *promptEdit = new QLineEdit(&dlg);
        promptEdit->setPlaceholderText(QStringLiteral("e.g. vintage Japanese lantern, samurai helmet, sci-fi crate"));

        auto *imgRow = new QHBoxLayout();
        auto *imgEdit = new QLineEdit(&dlg);
        imgEdit->setPlaceholderText(QStringLiteral("Reference image (required by Hunyuan3D-2 server)"));
        auto *browseBtn = new QPushButton(QStringLiteral("Browse..."), &dlg);
        auto *captureBtn = new QPushButton(QStringLiteral("Capture Panel"), &dlg);
        imgRow->addWidget(imgEdit, 1);
        imgRow->addWidget(browseBtn);
        imgRow->addWidget(captureBtn);

        connect(browseBtn, &QPushButton::clicked, &dlg, [&dlg, imgEdit]() {
            const QString picked = QFileDialog::getOpenFileName(
                &dlg, QStringLiteral("Select Prop Reference Image"), QString(),
                QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
            if (!picked.isEmpty()) imgEdit->setText(picked);
        });
        connect(captureBtn, &QPushButton::clicked, &dlg, [this, imgEdit]() {
            const PanelNode *pn = m_session ? m_session->activePanel() : nullptr;
            if (!pn) {
                statusBar()->showMessage(QStringLiteral("Select an active panel first."), 4000);
                return;
            }
            QImage snap;
            if (pn->scene3d.enabled && m_panel3DManager) {
                const auto ro = m_panel3DManager->renderPanelScene(pn->scene3d, 512, 512, false);
                if (ro.success) snap = ro.compositePreview;
            } else if (const PageNode *pg = m_session->activePage()) {
                QImage full(960, 1280, QImage::Format_ARGB32);
                full.fill(Qt::white);
                QPainter pp(&full);
                PageRenderOptions ro;
                PageRenderer::renderPage(pp, *pg, QRectF(0, 0, full.width(), full.height()), ro);
                pp.end();
                const QRect crop(
                    qRound(pn->normalizedRect.left() * full.width()),
                    qRound(pn->normalizedRect.top() * full.height()),
                    qMax(16, qRound(pn->normalizedRect.width() * full.width())),
                    qMax(16, qRound(pn->normalizedRect.height() * full.height())));
                snap = full.copy(crop.intersected(full.rect()));
            }
            if (snap.isNull()) {
                statusBar()->showMessage(QStringLiteral("Could not capture active panel image."), 4000);
                return;
            }
            const QString outPath = QDir::temp().filePath(
                QStringLiteral("crow_prop_ref_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
            if (Render3D::WicImageCodec::savePng(snap, outPath)) {
                imgEdit->setText(outPath);
            }
        });

        auto *socketCombo = new QComboBox(&dlg);
        socketCombo->addItem(QStringLiteral("Floor (Auto-Snap)"), QStringLiteral("floor"));
        socketCombo->addItem(QStringLiteral("Right Hand"), QStringLiteral("rightHand"));
        socketCombo->addItem(QStringLiteral("Left Hand"), QStringLiteral("leftHand"));
        socketCombo->addItem(QStringLiteral("Back"), QStringLiteral("back"));
        socketCombo->addItem(QStringLiteral("Head"), QStringLiteral("head"));

        auto *autoStageCheck = new QCheckBox(QStringLiteral("Auto-stage generated .glb into active 3D panel"), &dlg);
        autoStageCheck->setChecked(true);

        auto *noteLbl = new QLabel(
            QStringLiteral("Cost: $0.00 (local Gradio server). Start scripts/hunyuan3d_server.py before dispatching."),
            &dlg);
        noteLbl->setWordWrap(true);
        noteLbl->setStyleSheet(QStringLiteral("color: #9ca6b8; font-size: 8pt;"));

        form->addRow(QStringLiteral("Provider:"), provCombo);
        form->addRow(QStringLiteral("Endpoint:"), endpointEdit);
        form->addRow(QStringLiteral("Prompt:"), promptEdit);
        form->addRow(QStringLiteral("Reference Image:"), imgRow);
        form->addRow(QStringLiteral("Attach Socket:"), socketCombo);
        form->addRow(autoStageCheck);
        form->addRow(noteLbl);

        auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        btns->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Generate Prop"));
        form->addRow(btns);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        if (dlg.exec() != QDialog::Accepted) return;

        const QString provider = provCombo->currentText().trimmed().toLower();
        const QString prompt = promptEdit->text().trimmed();
        const QString imagePath = imgEdit->text().trimmed();
        if (prompt.isEmpty() && imagePath.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Generate 3D Prop"),
                QStringLiteral("Provide a reference image and/or prompt before dispatching."));
            return;
        }
        if (provider == QLatin1String("hunyuan3d") && imagePath.isEmpty()) {
            const auto ans = QMessageBox::question(
                this, QStringLiteral("No Reference Image"),
                QStringLiteral("The bundled Hunyuan3D-2 server requires a reference image.\nContinue anyway?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (ans != QMessageBox::Yes) return;
        }

        const CrowAi::CostEstimate est = CrowAi::estimateAssistCost(provider, QStringLiteral("prop_to_3d_glb"));
        AssistJob job;
        job.id = QStringLiteral("local-prop-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
        job.name = QStringLiteral("Generate 3D Prop (%1)").arg(provider);
        job.taskType = QStringLiteral("prop_to_3d_glb");
        job.summary = prompt.isEmpty() ? QFileInfo(imagePath).fileName() : prompt;
        job.state = AssistJobState::Draft;
        job.creditCostCents = est.estimatedCents;
        job.currency = est.currency;
        job.createdAt = QDateTime::currentDateTimeUtc();
        job.updatedAt = job.createdAt;
        m_session->addAssistJob(job);
        m_session->requestCreditsForJob(job.id);
        m_session->dispatchAssistJob(job.id, QJsonObject{
            {QStringLiteral("providerId"), provider},
            {QStringLiteral("endpointUrl"), endpointEdit->text().trimmed()},
            {QStringLiteral("prompt"), prompt},
            {QStringLiteral("inputImagePath"), imagePath},
            {QStringLiteral("autoStage"), autoStageCheck->isChecked()},
            {QStringLiteral("socketBone"), socketCombo->currentData().toString()}
        });
        statusBar()->showMessage(
            QStringLiteral("Dispatched local %1 prop generation job %2...").arg(provider, job.id), 6000);
    });
    auto *naturalizePoseAction = assistMenu->addAction("Naturalize Pose");
    connect(naturalizePoseAction, &QAction::triggered, this, &MainWindow::naturalizePoseForActive);
    auto *parseStorySceneAction = assistMenu->addAction("Parse Story Scene");
    parseStorySceneAction->setObjectName(QStringLiteral("actionParseStoryScene"));
    connect(parseStorySceneAction, &QAction::triggered, this, [this]() {
        if (!m_session || !m_localAiDock) return;
        QStringList lines;
        if (const PageNode *pg = m_session->activePage()) {
            for (const PanelNode &pn : pg->panels) {
                for (const SpeechBalloonNode &bn : pn.balloons) {
                    const QString t = bn.text.trimmed();
                    if (!t.isEmpty() && t != QLatin1String("…")) {
                        lines.append(QStringLiteral("\"%1\"").arg(t));
                    }
                }
            }
            if (lines.isEmpty() && !pg->notes.trimmed().isEmpty()) {
                lines.append(pg->notes.trimmed());
            }
        }
        if (lines.isEmpty() && !m_session->document().storyLogline.trimmed().isEmpty()) {
            lines.append(m_session->document().storyLogline.trimmed());
        }
        m_localAiDock->show();
        m_localAiDock->raise();
        m_localAiDock->loadScriptAndProposeBeats(lines.join(QLatin1Char('\n')));
        statusBar()->showMessage(QStringLiteral("Parsed active page into reviewable §35 story beat cards."), 5000);
    });
    auto *genChapterAction = assistMenu->addAction("Generate Autonomous Manga Chapter (Crow Noir)");
    genChapterAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_G));
    connect(genChapterAction, &QAction::triggered, this, [this]() {
        CrowAi::ChapterGenerationSpec spec;
        spec.genrePreset = QStringLiteral("crow_noir");
        spec.targetPages = 4;
        spec.enableJapaneseVerticalText = true;
        spec.enableSsaa2x = true;
        m_session->loadAutonomousChapter(spec);
        refreshUi();
    });
    auto *auditContinuityAction = assistMenu->addAction("Audit Chapter Continuity (World State)");
    connect(auditContinuityAction, &QAction::triggered, this, [this]() {
        const CrowAi::ContinuityReport rep = m_session->auditChapterContinuity();
        if (rep.passed) {
            QMessageBox::information(this, "Continuity Audit",
                QStringLiteral("PASS: %1 pages and %2 panels verified with 0 continuity errors.")
                    .arg(rep.pagesScanned).arg(rep.panelsScanned));
        } else {
            const auto ans = QMessageBox::question(this, "Continuity Audit",
                QStringLiteral("Detected %1 continuity issue(s).\nFirst: %2\n\nAuto-fix all repairable issues now?")
                    .arg(rep.issues.size()).arg(rep.issues.first().description),
                QMessageBox::Yes | QMessageBox::No);
            if (ans == QMessageBox::Yes) {
                const int fixed = m_session->autoFixChapterContinuity();
                refreshUi();
                QMessageBox::information(this, "Continuity Auto-Fix",
                    QStringLiteral("Repaired %1 continuity issue(s).").arg(fixed));
            }
        }
    });
    auto *modelHubAction = assistMenu->addAction("Local AI && ONNX Model Hub...");
    modelHubAction->setObjectName(QStringLiteral("actionModelManagerHub"));
    connect(modelHubAction, &QAction::triggered, this, [this]() {
        ModelManagerDialog dlg(this);
        dlg.exec();
    });

    auto *windowMenu = menuBar()->addMenu("&Window");
    auto *cmdPaletteAction = windowMenu->addAction("Command Palette...");
    cmdPaletteAction->setObjectName(QStringLiteral("actionCommandPalette"));
    cmdPaletteAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    cmdPaletteAction->setShortcutContext(Qt::WindowShortcut);
    connect(cmdPaletteAction, &QAction::triggered, this, &MainWindow::showCommandPalette);
    auto *presetMenu = windowMenu->addMenu("Workspace Presets");
    auto *presetFull = presetMenu->addAction("Full Studio");
    auto *presetInk = presetMenu->addAction("Inking Focus");
    auto *preset3D = presetMenu->addAction("3D Staging && Lighting");
    auto *presetStory = presetMenu->addAction("Storyboard && Script");
    connect(presetFull, &QAction::triggered, this, [this]() { applyWorkspacePreset(QStringLiteral("full")); });
    connect(presetInk, &QAction::triggered, this, [this]() { applyWorkspacePreset(QStringLiteral("inking")); });
    connect(preset3D, &QAction::triggered, this, [this]() { applyWorkspacePreset(QStringLiteral("staging3d")); });
    connect(presetStory, &QAction::triggered, this, [this]() { applyWorkspacePreset(QStringLiteral("storyboard")); });
    windowMenu->addSeparator();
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
    viewMenu->addSeparator();
    m_viewSoftProofCmyk = viewMenu->addAction("CMYK Soft-Proof (ICC)");
    m_viewSoftProofCmyk->setCheckable(true);
    m_viewGamutWarning = viewMenu->addAction("CMYK Gamut Warning");
    m_viewGamutWarning->setCheckable(true);
    connect(m_viewSoftProofCmyk, &QAction::toggled, m_session, &StudioSession::setSoftProofCmyk);
    connect(m_viewGamutWarning, &QAction::toggled, m_session, &StudioSession::setGamutWarning);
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
    auto *syncPersp3dAction = perspMenu->addAction("Sync Ruler to Active 3D Camera");
    connect(syncPersp3dAction, &QAction::triggered, this, [this]() {
        if (m_session && m_panel3DManager) {
            m_session->syncPerspectiveRulerTo3DCamera(m_panel3DManager.get());
        }
    });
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
    auto *symMenu = viewMenu->addMenu("Symmetry Ruler");
    auto *symGroup = new QActionGroup(this);
    symGroup->setExclusive(true);
    m_symOffAction = symMenu->addAction("Off");
    m_symVertAction = symMenu->addAction("Vertical Mirror");
    m_symHorizAction = symMenu->addAction("Horizontal Mirror");
    m_symQuadAction = symMenu->addAction("Quad (4-Way)");
    m_symRadial6Action = symMenu->addAction("Radial 6-Fold");
    m_symRadial8Action = symMenu->addAction("Radial 8-Fold");
    for (QAction *sa : { m_symOffAction, m_symVertAction, m_symHorizAction, m_symQuadAction, m_symRadial6Action, m_symRadial8Action }) {
        sa->setCheckable(true);
        symGroup->addAction(sa);
    }
    symMenu->addSeparator();
    auto *symCenterAction = symMenu->addAction("Center on Active Panel");
    connect(m_symOffAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        SymmetryRulerConfig sr = m_session->activePageSymmetryRuler();
        sr.enabled = false;
        m_session->setActivePageSymmetryRuler(sr, true);
    });
    connect(m_symVertAction, &QAction::triggered, this, [this]() { if (m_session) m_session->toggleSymmetryRuler(1); });
    connect(m_symHorizAction, &QAction::triggered, this, [this]() { if (m_session) m_session->toggleSymmetryRuler(2); });
    connect(m_symQuadAction, &QAction::triggered, this, [this]() { if (m_session) m_session->toggleSymmetryRuler(3); });
    connect(m_symRadial6Action, &QAction::triggered, this, [this]() { if (m_session) m_session->toggleSymmetryRuler(4); });
    connect(m_symRadial8Action, &QAction::triggered, this, [this]() { if (m_session) m_session->toggleSymmetryRuler(5); });
    connect(symCenterAction, &QAction::triggered, this, [this]() {
        if (!m_session || !m_session->activePanel()) return;
        SymmetryRulerConfig sr = m_session->activePageSymmetryRuler();
        sr.center = m_session->activePanel()->normalizedRect.center();
        m_session->setActivePageSymmetryRuler(sr, true);
    });
    auto *canvasXformMenu = viewMenu->addMenu("Canvas Transform");
    m_flipCanvasHAction = canvasXformMenu->addAction("Flip Canvas Horizontal");
    m_flipCanvasHAction->setObjectName(QStringLiteral("actionFlipCanvasH"));
    m_flipCanvasHAction->setCheckable(true);
    m_flipCanvasVAction = canvasXformMenu->addAction("Flip Canvas Vertical");
    m_flipCanvasVAction->setObjectName(QStringLiteral("actionFlipCanvasV"));
    m_flipCanvasVAction->setCheckable(true);
    canvasXformMenu->addSeparator();
    m_rotateCanvasLeftAction = canvasXformMenu->addAction("Rotate Canvas Left (-15°)");
    m_rotateCanvasLeftAction->setObjectName(QStringLiteral("actionRotateCanvasLeft"));
    m_rotateCanvasRightAction = canvasXformMenu->addAction("Rotate Canvas Right (+15°)");
    m_rotateCanvasRightAction->setObjectName(QStringLiteral("actionRotateCanvasRight"));
    m_resetCanvasTransformAction = canvasXformMenu->addAction("Reset Canvas Rotation && Flip");
    m_resetCanvasTransformAction->setObjectName(QStringLiteral("actionResetCanvasTransform"));
    connect(m_flipCanvasHAction, &QAction::toggled, this, [this](bool checked) {
        if (m_session) m_session->setCanvasFlippedH(checked);
    });
    connect(m_flipCanvasVAction, &QAction::toggled, this, [this](bool checked) {
        if (m_session) m_session->setCanvasFlippedV(checked);
    });
    connect(m_rotateCanvasLeftAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        qreal deg = std::fmod(m_session->document().view.canvasRotation - 15.0, 360.0);
        if (deg > 180.0) deg -= 360.0;
        if (deg < -180.0) deg += 360.0;
        m_session->setCanvasRotation(deg);
    });
    connect(m_rotateCanvasRightAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        qreal deg = std::fmod(m_session->document().view.canvasRotation + 15.0, 360.0);
        if (deg > 180.0) deg -= 360.0;
        if (deg < -180.0) deg += 360.0;
        m_session->setCanvasRotation(deg);
    });
    connect(m_resetCanvasTransformAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        m_session->setCanvasRotation(0.0);
        m_session->setCanvasFlippedH(false);
        m_session->setCanvasFlippedV(false);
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
    auto *readerPreviewAction = viewMenu->addAction("Reader Preview (RTL/LTR Spread & Scroll)...");
    readerPreviewAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    connect(readerPreviewAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const QString blobsDir = QDir(m_projectRootPath).filePath(QStringLiteral("blobs"));
        ReaderPreviewDialog dlg(m_session, m_panel3DManager.get(), blobsDir, this);
        dlg.exec();
    });
    auto *animaticAction = viewMenu->addAction("2.5D Animatic Motion-Comic Timeline...");
    connect(animaticAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        AnimaticDialog dlg(m_session->document(), m_panel3DManager.get(), this);
        dlg.exec();
    });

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
    m_viewToggleBlend2D = viewMenu->addAction("Blend2D AVX2 JIT Canvas");
    m_viewToggleBlend2D->setObjectName(QStringLiteral("actionToggleBlend2D"));
    m_viewToggleBlend2D->setCheckable(true);
    m_viewToggleBlend2D->setChecked(true);
    connect(m_viewToggleBlend2D, &QAction::toggled, this, [this](bool checked) {
        if (m_canvas) {
            m_canvas->setUseBlend2DCanvas(checked);
        }
    });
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
    topCommandBar->addAction(crowStoreAction);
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

    auto *panelKnifeToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::PanelKnife, 22), QStringLiteral("Panel Knife"));
    panelKnifeToolAction->setObjectName(QStringLiteral("toolPanelKnifeAction"));
    panelKnifeToolAction->setToolTip(QStringLiteral("Free-Angle Panel Knife / Frame Cutter (K) · Hold Shift for 15° snap"));
    panelKnifeToolAction->setCheckable(true);
    panelKnifeToolAction->setShortcut(QKeySequence("K"));
    panelKnifeToolAction->setShortcutContext(Qt::WindowShortcut);
    toolGroup->addAction(panelKnifeToolAction);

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
    pencilToolAction->setShortcutContext(Qt::WindowShortcut);
    toolGroup->addAction(pencilToolAction);

    auto *inkToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::InkPen, 22), QStringLiteral("Ink"));
    inkToolAction->setToolTip(QStringLiteral("Japanese G-Pen Ink (7)"));
    inkToolAction->setCheckable(true);
    inkToolAction->setShortcut(QKeySequence("7"));
    inkToolAction->setShortcutContext(Qt::WindowShortcut);
    toolGroup->addAction(inkToolAction);

    auto *eraserToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Eraser, 22), QStringLiteral("Eraser"));
    eraserToolAction->setToolTip(QStringLiteral("Eraser / Vector Trim (8)"));
    eraserToolAction->setCheckable(true);
    eraserToolAction->setShortcut(QKeySequence("8"));
    eraserToolAction->setShortcutContext(Qt::WindowShortcut);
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
    eyedropperToolAction->setShortcutContext(Qt::WindowShortcut);
    toolGroup->addAction(eyedropperToolAction);

    auto *rectSelectToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::RectSelect, 22), QStringLiteral("Rect Select"));
    rectSelectToolAction->setObjectName(QStringLiteral("toolRectSelectAction"));
    rectSelectToolAction->setToolTip(QStringLiteral("Rectangular Marquee (M) · Alt+Click = Magic Wand"));
    rectSelectToolAction->setCheckable(true);
    rectSelectToolAction->setShortcut(QKeySequence("M"));
    rectSelectToolAction->setShortcutContext(Qt::WindowShortcut);
    toolGroup->addAction(rectSelectToolAction);

    auto *lassoToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Lasso, 22), QStringLiteral("Lasso"));
    lassoToolAction->setObjectName(QStringLiteral("toolLassoAction"));
    lassoToolAction->setToolTip(QStringLiteral("Freehand Lasso Selection (L)"));
    lassoToolAction->setCheckable(true);
    lassoToolAction->setShortcut(QKeySequence("L"));
    lassoToolAction->setShortcutContext(Qt::WindowShortcut);
    toolGroup->addAction(lassoToolAction);

    auto *fillToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Fill, 22), QStringLiteral("Fill"));
    fillToolAction->setObjectName(QStringLiteral("toolFillAction"));
    fillToolAction->setToolTip(QStringLiteral("Paint Bucket Fill (G)"));
    fillToolAction->setCheckable(true);
    fillToolAction->setShortcut(QKeySequence("G"));
    fillToolAction->setShortcutContext(Qt::WindowShortcut);
    toolGroup->addAction(fillToolAction);

    auto *gradientToolAction = mainToolbar->addAction(StudioIcons::icon(StudioIconId::Gradient, 22), QStringLiteral("Gradient"));
    gradientToolAction->setObjectName(QStringLiteral("toolGradientAction"));
    gradientToolAction->setToolTip(QStringLiteral("Manga Gradient Fill (Shift+G)"));
    gradientToolAction->setCheckable(true);
    gradientToolAction->setShortcut(QKeySequence("Shift+G"));
    gradientToolAction->setShortcutContext(Qt::WindowShortcut);
    toolGroup->addAction(gradientToolAction);

    m_toolActions.clear();
    m_toolActions.insert(static_cast<int>(StudioTool::Select), selectToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Panel), panelToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::PanelKnife), panelKnifeToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Balloon), balloonToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Text), textToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Tone), toneToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Pencil), pencilToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Ink), inkToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Eraser), eraserToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Eyedropper), eyedropperToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::RectSelect), rectSelectToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Lasso), lassoToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Fill), fillToolAction);
    m_toolActions.insert(static_cast<int>(StudioTool::Gradient), gradientToolAction);

    connect(newStoryAction, &QAction::triggered, m_session, &StudioSession::resetToDefaultStory);
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::persistStudioProject);
    connect(m_pinSnapshotAction, &QAction::triggered, this, &MainWindow::pinSnapshot);
    connect(m_undoAction, &QAction::triggered, m_session, &StudioSession::undo);
    connect(m_redoAction, &QAction::triggered, m_session, &StudioSession::redo);
    connect(addPageAction, &QAction::triggered, m_session, &StudioSession::addPage);
    connect(duplicatePageAction, &QAction::triggered, m_session, &StudioSession::duplicateActivePage);
    connect(splitPanelAction, &QAction::triggered, m_session, &StudioSession::splitActivePanel);
    connect(deleteSelectionAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        if (m_session->hasSelection()) m_session->deleteSelectedRegion(); else m_session->deleteSelection();
    });
    connect(cutAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        QString err;
        if (!m_session->cutSelectionToClipboard(&err)) {
            statusBar()->showMessage(err, 3000);
        }
    });
    connect(copyAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        QString err;
        if (!m_session->copySelectionToClipboard(&err)) {
            statusBar()->showMessage(err, 3000);
        } else {
            statusBar()->showMessage(QStringLiteral("Selection copied"), 2000);
        }
    });
    connect(pasteAction, &QAction::triggered, this, [this]() {
        if (!m_session) return;
        const int n = m_session->pasteFromClipboard();
        statusBar()->showMessage(n > 0 ? QStringLiteral("Pasted %1 item(s)").arg(n) : QStringLiteral("Clipboard has no Crow Studio items"), 2500);
        if (n > 0 && m_canvas) m_canvas->update();
    });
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
    connect(rectSelectToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::RectSelect); });
    connect(lassoToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Lasso); });
    connect(fillToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Fill); });
    connect(gradientToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::Gradient); });
    connect(panelKnifeToolAction, &QAction::triggered, this, [this]() { m_session->setActiveTool(StudioTool::PanelKnife); });
}

void MainWindow::buildStatusBar()
{
    m_statusSummary = new QLabel(this);
    statusBar()->addPermanentWidget(m_statusSummary, 1);

    m_zoomLabel = new QLabel(QStringLiteral("Zoom: 100%"), this);
    m_zoomLabel->setMinimumWidth(110);
    statusBar()->addPermanentWidget(m_zoomLabel);

    m_canvasTransformBtn = new QPushButton(QStringLiteral("View: 0°"), this);
    m_canvasTransformBtn->setObjectName(QStringLiteral("statusCanvasTransformBtn"));
    m_canvasTransformBtn->setToolTip(QStringLiteral("Click to reset canvas rotation & flip"));
    m_canvasTransformBtn->setFlat(true);
    m_canvasTransformBtn->setStyleSheet(QStringLiteral(
        "QPushButton { padding: 2px 8px; border-radius: 3px; color: #c7d0df; background: #1c212c; border: 1px solid #2d3446; font-size: 8.5pt; }"));
    connect(m_canvasTransformBtn, &QPushButton::clicked, this, [this]() {
        if (m_resetCanvasTransformAction) m_resetCanvasTransformAction->trigger();
    });
    statusBar()->addPermanentWidget(m_canvasTransformBtn);

    auto *brushSizeLabel = new QLabel(QStringLiteral("Brush:"), this);
    statusBar()->addPermanentWidget(brushSizeLabel);
    m_brushSizeSpin = new QDoubleSpinBox(this);
    m_brushSizeSpin->setRange(0.5, 50.0);
    m_brushSizeSpin->setValue(2.0);
    m_brushSizeSpin->setSingleStep(0.5);
    m_brushSizeSpin->setDecimals(1);
    m_brushSizeSpin->setMinimumWidth(108);
    m_brushSizeSpin->setStyleSheet(QStringLiteral("QDoubleSpinBox { padding: 2px 6px; }"));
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
    connect(m_canvas, &PageCanvas::eyedropperPickedColor, this, [this](const QColor &c) {
        if (!m_session || !c.isValid()) return;
        m_session->setStrokeColor(c);
        refreshBrushesDock();
        if (m_canvas) m_canvas->update();
        statusBar()->showMessage(QStringLiteral("Sampled color %1").arg(c.name(QColor::HexRgb).toUpper()), 2500);
    });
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

void MainWindow::bindSession()
{
    connect(m_autosaveTimer, &QTimer::timeout, this, &MainWindow::flushAutosave);
    connect(m_session, &StudioSession::documentChanged, this, [this]() {
        m_isDirty = true;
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
        if (!m_session || !item) return;
        const int modelIdx = item->data(Qt::UserRole + 1).toInt();
        if (modelIdx >= 0) m_session->setLayerVisibility(modelIdx, item->checkState() == Qt::Checked);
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
        m_session->setActivePanelCompositionHint(m_storyCompositionHintEdit->toPlainText());
    });
}


bool MainWindow::saveProjectToCrow(const QString &crowPath, QString *errorOut)
{
    if (!m_session || crowPath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No active session or empty project path.");
        return false;
    }
    const QString absCrow = QFileInfo(crowPath).absoluteFilePath();
    const QString srcBlobs = (m_panel3DManager && !m_panel3DManager->projectBlobsRoot().isEmpty())
        ? m_panel3DManager->projectBlobsRoot() : m_projectStore.blobsRootPath();
    QString err;
    if (!CrowProjectDb::saveProject(
            absCrow, m_session->document(), m_session->activePageIndex(), m_session->activePanelIndex(),
            srcBlobs, &err)) {
        if (errorOut) *errorOut = err;
        return false;
    }
    m_activeProjectCrowPath = absCrow;
    m_projectRootPath = QFileInfo(absCrow).absolutePath();
    if (m_panel3DManager) {
        m_panel3DManager->setProjectBlobsRoot(QDir(m_projectRootPath).filePath(QStringLiteral("blobs")));
    }
    syncLocalGatewayBlobsRoot();
    m_isDirty = false;
    m_projectStore.clearAutosave(nullptr);
    if (m_promptOnCloseEnabled && !m_skipPersistOnClose) {
        QSettings().setValue(QStringLiteral("lastCrowProjectPath"), absCrow);
    }
    recordRecentProject(absCrow);
    return true;
}

bool MainWindow::openProjectFromCrow(const QString &crowPath, QString *errorOut)
{
    if (!m_session || crowPath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No active session or empty project path.");
        return false;
    }
    const QString absCrow = QFileInfo(crowPath).absoluteFilePath();
    StudioBootstrapState state;
    QString err;
    if (!CrowProjectDb::loadProject(absCrow, &state, &err)) {
        if (errorOut) *errorOut = err;
        return false;
    }
    m_session->replaceDocument(state.document, state.activePageIndex, state.activePanelIndex);
    m_activeProjectCrowPath = absCrow;
    m_projectRootPath = state.projectRootPath.isEmpty() ? QFileInfo(absCrow).absolutePath() : state.projectRootPath;
    if (m_panel3DManager) {
        m_panel3DManager->setProjectBlobsRoot(QDir(m_projectRootPath).filePath(QStringLiteral("blobs")));
    }
    syncLocalGatewayBlobsRoot();
    m_isDirty = false;
    m_projectStore.clearAutosave(nullptr);
    if (m_promptOnCloseEnabled && !m_skipPersistOnClose) {
        QSettings().setValue(QStringLiteral("lastCrowProjectPath"), absCrow);
    }
    recordRecentProject(absCrow);
    if (!state.missingOrCorruptBlobs.isEmpty()) {
        statusBar()->showMessage(
            QStringLiteral("Warning: %1 project blob(s) missing or failed SHA-256 verification.").arg(state.missingOrCorruptBlobs.size()),
            8000);
    }
    refreshUi();
    return true;
}

void MainWindow::loadStudioProject()
{
    const QString lastCrow = QSettings().value(QStringLiteral("lastCrowProjectPath")).toString();
    StudioBootstrapState state;
    bool loadedCrow = false;
    if (!lastCrow.isEmpty() && QFileInfo::exists(lastCrow)) {
        QString err;
        if (CrowProjectDb::loadProject(lastCrow, &state, &err)) {
            loadedCrow = true;
            m_activeProjectCrowPath = QFileInfo(lastCrow).absoluteFilePath();
        }
    }
    if (!loadedCrow) {
        state = m_projectStore.ensureStudioSession(true);
        m_projectRootPath = state.projectRootPath;
        if (m_panel3DManager) {
            m_panel3DManager->setProjectBlobsRoot(m_projectStore.blobsRootPath());
        }
        syncLocalGatewayBlobsRoot();
        m_session->replaceDocument(state.document, state.activePageIndex, state.activePanelIndex);
        m_isDirty = false;
        return;
    }
    m_projectRootPath = state.projectRootPath;
    if (m_panel3DManager) {
        m_panel3DManager->setProjectBlobsRoot(QDir(m_projectRootPath).filePath(QStringLiteral("blobs")));
    }
    syncLocalGatewayBlobsRoot();
    m_session->replaceDocument(state.document, state.activePageIndex, state.activePanelIndex);
    m_isDirty = false;
}

void MainWindow::syncLocalGatewayBlobsRoot()
{
    if (!m_localGatewayClient) return;
    QString root = m_panel3DManager ? m_panel3DManager->projectBlobsRoot() : QString();
    if (root.isEmpty()) root = m_projectStore.blobsRootPath();
    m_localGatewayClient->setBlobsRoot(root);
}

void MainWindow::persistStudioProject()
{
    QString errorMessage;
    if (!m_activeProjectCrowPath.isEmpty()) {
        if (!saveProjectToCrow(m_activeProjectCrowPath, &errorMessage)) {
            statusBar()->showMessage(QString("Project save failed: %1").arg(errorMessage), 6000);
        } else {
            statusBar()->showMessage(QString("Saved: %1").arg(m_activeProjectCrowPath), 4000);
        }
        return;
    }
    if (m_promptOnCloseEnabled) {
        const QString chosen = QFileDialog::getSaveFileName(
            this, QStringLiteral("Save Crow Studio Project"),
            m_projectRootPath + QStringLiteral("/project.crow"),
            QStringLiteral("Crow Studio Project (*.crow)"));
        if (!chosen.isEmpty()) {
            if (!saveProjectToCrow(chosen, &errorMessage)) {
                statusBar()->showMessage(QString("Project save failed: %1").arg(errorMessage), 6000);
            } else {
                statusBar()->showMessage(QString("Saved: %1").arg(chosen), 4000);
            }
        }
        return;
    }
    if (!m_projectStore.saveStudioSession(
            m_session->document(), m_session->activePageIndex(), m_session->activePanelIndex(), &errorMessage)) {
        statusBar()->showMessage(QString("Project save failed: %1").arg(errorMessage), 5000);
    } else {
        m_isDirty = false;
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
    if (!m_isDirty) {
        return;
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

    m_session->restoreProjectDocumentUndoable(restored);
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

QDialog *MainWindow::createPreferencesDialog(QWidget *parent)
{
    auto *dlg = new QDialog(parent ? parent : this);
    dlg->setObjectName(QStringLiteral("studioPreferencesDialog"));
    dlg->setWindowTitle(QStringLiteral("Crow Studio — Preferences"));
    dlg->resize(520, 390);
    dlg->setStyleSheet(QStringLiteral(
        "QDialog { background: #14171f; color: #e6eaf2; }"
        "QLabel { color: #d8dee9; }"
        "QGroupBox { color: #cfd6e6; border: 1px solid #353c4d; border-radius: 5px; margin-top: 8px; padding-top: 8px; font-weight: 600; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }"
        "QCheckBox { color: #e6eaf2; }"
        "QComboBox, QLineEdit { background: #1b202b; color: #e6eaf2; border: 1px solid #353c4d; border-radius: 3px; padding: 4px; }"
        "QPushButton { background: #252b38; color: #e6eaf2; border: 1px solid #3d465c; border-radius: 4px; padding: 5px 10px; }"
        "QPushButton:hover { background: #31394a; }"));

    auto *root = new QVBoxLayout(dlg);
    root->setContentsMargins(14, 14, 14, 14);
    root->setSpacing(10);

    auto *renderBox = new QGroupBox(QStringLiteral("Canvas && Color"), dlg);
    auto *renderLay = new QVBoxLayout(renderBox);

    auto *blend2dCheck = new QCheckBox(QStringLiteral("Blend2D AVX2 JIT Vector Canvas"), renderBox);
    blend2dCheck->setObjectName(QStringLiteral("prefBlend2DCheck"));
    blend2dCheck->setChecked(m_canvas ? m_canvas->useBlend2DCanvas() : true);
    connect(blend2dCheck, &QCheckBox::toggled, dlg, [this](bool checked) {
        if (m_viewToggleBlend2D) {
            m_viewToggleBlend2D->setChecked(checked);
        } else if (m_canvas) {
            m_canvas->setUseBlend2DCanvas(checked);
        }
    });

    auto *softProofCheck = new QCheckBox(QStringLiteral("CMYK Soft-Proof Preview (ICC)"), renderBox);
    softProofCheck->setObjectName(QStringLiteral("prefSoftProofCheck"));
    softProofCheck->setChecked(m_session ? m_session->document().view.softProofCmyk : false);
    connect(softProofCheck, &QCheckBox::toggled, dlg, [this](bool checked) {
        if (m_session) m_session->setSoftProofCmyk(checked);
    });

    auto *gamutCheck = new QCheckBox(QStringLiteral("Out-of-Gamut Warning Overlay"), renderBox);
    gamutCheck->setObjectName(QStringLiteral("prefGamutWarningCheck"));
    gamutCheck->setChecked(m_session ? m_session->document().view.gamutWarning : false);
    connect(gamutCheck, &QCheckBox::toggled, dlg, [this](bool checked) {
        if (m_session) m_session->setGamutWarning(checked);
    });

    renderLay->addWidget(blend2dCheck);
    renderLay->addWidget(softProofCheck);
    renderLay->addWidget(gamutCheck);
    root->addWidget(renderBox);

    auto *docBox = new QGroupBox(QStringLiteral("Document && Privacy"), dlg);
    auto *docForm = new QFormLayout(docBox);

    auto *dirCombo = new QComboBox(docBox);
    dirCombo->setObjectName(QStringLiteral("prefReadingDirCombo"));
    dirCombo->addItem(QStringLiteral("RTL Manga (Right-to-Left)"), static_cast<int>(ReadingDirection::Rtl));
    dirCombo->addItem(QStringLiteral("LTR Comic (Left-to-Right)"), static_cast<int>(ReadingDirection::Ltr));
    dirCombo->addItem(QStringLiteral("Webtoon Vertical Scroll"), static_cast<int>(ReadingDirection::VerticalScroll));
    if (m_session) {
        const int idx = dirCombo->findData(static_cast<int>(m_session->readingDirection()));
        if (idx >= 0) dirCombo->setCurrentIndex(idx);
    }
    connect(dirCombo, qOverload<int>(&QComboBox::currentIndexChanged), dlg, [this, dirCombo](int) {
        if (m_session) {
            m_session->setReadingDirection(static_cast<ReadingDirection>(dirCombo->currentData().toInt()));
        }
    });

    auto *feedbackCheck = new QCheckBox(QStringLiteral("Opt-In Local Creative Feedback Ledger (Private by Default)"), docBox);
    feedbackCheck->setObjectName(QStringLiteral("prefOptInFeedbackCheck"));
    feedbackCheck->setChecked(m_session ? m_session->worldState().optInFeedbackEnabled : false);
    connect(feedbackCheck, &QCheckBox::toggled, dlg, [this](bool checked) {
        if (m_session) m_session->setOptInFeedbackEnabled(checked);
    });

    docForm->addRow(QStringLiteral("Reading Direction:"), dirCombo);
    docForm->addRow(feedbackCheck);
    root->addWidget(docBox);

    auto *pathsBox = new QGroupBox(QStringLiteral("Studio Directories && Models"), dlg);
    auto *pathsForm = new QFormLayout(pathsBox);

    auto makePathRow = [&](const QString &pathStr, const QString &btnLabel, std::function<void()> onClick) {
        auto *row = new QHBoxLayout();
        auto *edit = new QLineEdit(pathStr, pathsBox);
        edit->setReadOnly(true);
        auto *btn = new QPushButton(btnLabel, pathsBox);
        connect(btn, &QPushButton::clicked, dlg, std::move(onClick));
        row->addWidget(edit, 1);
        row->addWidget(btn);
        return row;
    };

    const QString logsDir = StudioLog::logsRootPath();
    const QString modelsDir = CrowAi::OnnxAiEngine::modelsDirectory();
    pathsForm->addRow(QStringLiteral("Project:"), makePathRow(m_projectRootPath, QStringLiteral("Open"), [this]() { openProjectFolder(); }));
    pathsForm->addRow(QStringLiteral("Logs:"), makePathRow(logsDir, QStringLiteral("Open"), [this, logsDir]() { openExternalPath(logsDir); }));
    pathsForm->addRow(QStringLiteral("ONNX Models:"), makePathRow(modelsDir, QStringLiteral("Open"), [this, modelsDir]() {
        QDir().mkpath(modelsDir);
        openExternalPath(modelsDir);
    }));
    root->addWidget(pathsBox);

    auto *bottomRow = new QHBoxLayout();
    auto *modelHubBtn = new QPushButton(QStringLiteral("Local AI Model Hub..."), dlg);
    modelHubBtn->setObjectName(QStringLiteral("prefModelHubBtn"));
    connect(modelHubBtn, &QPushButton::clicked, dlg, [this, dlg]() {
        ModelManagerDialog hub(dlg);
        hub.exec();
        if (m_localAiDock) m_localAiDock->refreshRuntimeStatus();
    });
    auto *closeBtn = new QPushButton(QStringLiteral("Close"), dlg);
    connect(closeBtn, &QPushButton::clicked, dlg, &QDialog::accept);
    bottomRow->addWidget(modelHubBtn);
    bottomRow->addStretch(1);
    bottomRow->addWidget(closeBtn);
    root->addLayout(bottomRow);

    return dlg;
}

void MainWindow::showPreferencesDialog()
{
    QDialog *dlg = createPreferencesDialog(this);
    dlg->exec();
    dlg->deleteLater();
}

QString MainWindow::shortcutsFilePath() const
{
    const QString root = m_projectRootPath.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        : m_projectRootPath;
    return QDir(root).filePath(QStringLiteral("shortcuts.json"));
}

void MainWindow::applyShortcutsFromManager()
{
    auto bindKey = [this](QAction *act, ShortcutAction sa) {
        if (!act) return;
        const QKeySequence seq = m_shortcutManager.keyFor(sa);
        if (!seq.isEmpty()) {
            act->setShortcut(seq);
        }
    };
    bindKey(m_saveAction, ShortcutAction::Save);
    bindKey(m_pinSnapshotAction, ShortcutAction::PinSnapshot);
    bindKey(m_undoAction, ShortcutAction::Undo);
    bindKey(m_redoAction, ShortcutAction::Redo);
    bindKey(m_applyTemplateAction, ShortcutAction::ApplyTemplate);
    bindKey(m_applyBalloonStyleAction, ShortcutAction::ApplyBalloonStyle);
    bindKey(m_applyScreentoneAction, ShortcutAction::ApplyScreentone);
    bindKey(m_addSfxMaterialAction, ShortcutAction::AddSfx);
    bindKey(m_applyTextStyleAction, ShortcutAction::ApplyTextStyle);
    bindKey(m_newCharacterAction, ShortcutAction::NewCharacter);
    bindKey(m_newCharacterFromLibraryAction, ShortcutAction::NewCharacterFromLibrary);
    bindKey(m_toolActions.value(static_cast<int>(StudioTool::Pencil), nullptr), ShortcutAction::ToolPencil);
    bindKey(m_toolActions.value(static_cast<int>(StudioTool::Ink), nullptr), ShortcutAction::ToolInk);
    bindKey(m_toolActions.value(static_cast<int>(StudioTool::Eraser), nullptr), ShortcutAction::ToolEraser);
    bindKey(m_toolActions.value(static_cast<int>(StudioTool::Eyedropper), nullptr), ShortcutAction::ToolEyedropper);
    bindKey(m_toolActions.value(static_cast<int>(StudioTool::RectSelect), nullptr), ShortcutAction::ToolRectSelect);
    bindKey(m_toolActions.value(static_cast<int>(StudioTool::Lasso), nullptr), ShortcutAction::ToolLasso);
    bindKey(m_toolActions.value(static_cast<int>(StudioTool::Fill), nullptr), ShortcutAction::ToolFill);
    bindKey(m_toolActions.value(static_cast<int>(StudioTool::Gradient), nullptr), ShortcutAction::ToolGradient);
    bindKey(m_rotateCanvasLeftAction, ShortcutAction::RotateCanvasLeft);
    bindKey(m_rotateCanvasRightAction, ShortcutAction::RotateCanvasRight);
    bindKey(m_flipCanvasHAction, ShortcutAction::FlipCanvasHorizontal);
    bindKey(m_flipCanvasVAction, ShortcutAction::FlipCanvasVertical);
    bindKey(m_resetCanvasTransformAction, ShortcutAction::ResetCanvasRotation);
}

void MainWindow::showScriptEditorDialog()
{
    if (!m_session) return;
    ScriptEditorDialog dlg(m_session, this);
    dlg.exec();
}

void MainWindow::showCommandPalette()
{
    CommandPaletteDialog dlg(this, this);
    if (dlg.exec() == QDialog::Accepted) {
        if (QAction *act = dlg.selectedAction()) {
            act->trigger();
        }
    }
}

void MainWindow::showShortcutEditorDialog()
{
    ShortcutEditorDialog dlg(&m_shortcutManager, shortcutsFilePath(), this);
    if (dlg.exec() == QDialog::Accepted) {
        applyShortcutsFromManager();
        statusBar()->showMessage(QStringLiteral("Updated and saved keyboard shortcuts."), 4000);
    }
}

void MainWindow::applyWorkspacePreset(const QString &presetId)
{
    const QString p = presetId.trimmed().toLower();
    auto setVis = [](QDockWidget *d, bool v) {
        if (d) d->setVisible(v);
    };

    if (p == QLatin1String("inking")) {
        if (m_viewSinglePageAction) m_viewSinglePageAction->trigger();
        setVis(m_layersDock, true);
        setVis(m_brushesDock, true);
        setVis(m_pagesDock, true);
        setVis(m_inspectorDock, false);
        setVis(m_castDock, false);
        setVis(m_materialsDock, false);
        setVis(m_storyDock, false);
        setVis(m_projectDock, false);
        setVis(m_textDock, false);
        setVis(m_polishDock, false);
        setVis(m_snapshotsDock, false);
        setVis(m_historyDock, false);
        setVis(m_queueDock, false);
        setVis(m_stage3DDock, false);
        setVis(m_localAiDock, false);
        if (m_layersDock) m_layersDock->raise();
        if (m_brushesDock) m_brushesDock->raise();
        statusBar()->showMessage(QStringLiteral("Workspace preset: Inking Focus"), 3000);
    } else if (p == QLatin1String("staging3d")) {
        if (m_viewSinglePageAction) m_viewSinglePageAction->trigger();
        setVis(m_pagesDock, true);
        setVis(m_castDock, true);
        setVis(m_inspectorDock, true);
        setVis(m_stage3DDock, true);
        setVis(m_layersDock, false);
        setVis(m_brushesDock, false);
        setVis(m_materialsDock, false);
        setVis(m_storyDock, false);
        setVis(m_projectDock, false);
        setVis(m_textDock, false);
        setVis(m_polishDock, false);
        setVis(m_snapshotsDock, false);
        setVis(m_historyDock, false);
        setVis(m_queueDock, false);
        setVis(m_localAiDock, false);
        if (m_stage3DDock) m_stage3DDock->raise();
        statusBar()->showMessage(QStringLiteral("Workspace preset: 3D Staging & Lighting"), 3000);
    } else if (p == QLatin1String("storyboard")) {
        if (m_viewStoryboardAction) m_viewStoryboardAction->trigger();
        setVis(m_pagesDock, true);
        setVis(m_storyDock, true);
        setVis(m_localAiDock, true);
        setVis(m_castDock, true);
        setVis(m_layersDock, false);
        setVis(m_brushesDock, false);
        setVis(m_materialsDock, false);
        setVis(m_inspectorDock, false);
        setVis(m_projectDock, false);
        setVis(m_textDock, false);
        setVis(m_polishDock, false);
        setVis(m_snapshotsDock, false);
        setVis(m_historyDock, false);
        setVis(m_queueDock, false);
        setVis(m_stage3DDock, false);
        if (m_localAiDock) m_localAiDock->raise();
        if (m_storyDock) m_storyDock->raise();
        statusBar()->showMessage(QStringLiteral("Workspace preset: Storyboard & Script"), 3000);
    } else {
        if (m_viewSinglePageAction) m_viewSinglePageAction->trigger();
        for (QDockWidget *d : {
                 m_pagesDock, m_castDock, m_materialsDock, m_projectDock, m_storyDock,
                 m_inspectorDock, m_layersDock, m_brushesDock, m_textDock, m_polishDock,
                 m_historyDock, m_snapshotsDock, m_queueDock }) {
            setVis(d, true);
        }
        setVis(m_stage3DDock, true);
        setVis(m_localAiDock, true);
        if (m_pagesDock) m_pagesDock->raise();
        if (m_inspectorDock) m_inspectorDock->raise();
        if (m_stage3DDock) m_stage3DDock->raise();
        if (m_historyDock) m_historyDock->raise();
        statusBar()->showMessage(QStringLiteral("Workspace preset: Full Studio"), 3000);
    }
}

void MainWindow::recordRecentProject(const QString &path)
{
    const QString abs = QFileInfo(path).absoluteFilePath();
    if (abs.isEmpty()) return;
    QSettings settings(QStringLiteral("CrowStudio"), QStringLiteral("MangaStudio"));
    QStringList list = settings.value(QStringLiteral("recentProjects")).toStringList();
    list.removeAll(abs);
    list.prepend(abs);
    while (list.size() > 8) {
        list.removeLast();
    }
    settings.setValue(QStringLiteral("recentProjects"), list);
    rebuildRecentProjectsMenu();
}

QStringList MainWindow::recentProjects() const
{
    QSettings settings(QStringLiteral("CrowStudio"), QStringLiteral("MangaStudio"));
    return settings.value(QStringLiteral("recentProjects")).toStringList();
}

void MainWindow::rebuildRecentProjectsMenu()
{
    if (!m_recentProjectsMenu) return;
    m_recentProjectsMenu->clear();
    const QStringList recents = recentProjects();
    if (recents.isEmpty()) {
        QAction *empty = m_recentProjectsMenu->addAction(QStringLiteral("(No recent projects)"));
        empty->setEnabled(false);
        return;
    }
    for (const QString &p : recents) {
        const QString label = QStringLiteral("%1  (%2)").arg(QFileInfo(p).fileName(), QFileInfo(p).absolutePath());
        QAction *act = m_recentProjectsMenu->addAction(label);
        act->setToolTip(p);
        connect(act, &QAction::triggered, this, [this, p]() {
            QString err;
            if (!openProjectFromCrow(p, &err)) {
                QMessageBox::warning(this, QStringLiteral("Open Recent"),
                    err.isEmpty() ? QStringLiteral("Could not open %1").arg(p) : err);
            }
        });
    }
    m_recentProjectsMenu->addSeparator();
    QAction *clearAct = m_recentProjectsMenu->addAction(QStringLiteral("Clear Recent Projects"));
    connect(clearAct, &QAction::triggered, this, [this]() {
        QSettings settings(QStringLiteral("CrowStudio"), QStringLiteral("MangaStudio"));
        settings.remove(QStringLiteral("recentProjects"));
        rebuildRecentProjectsMenu();
    });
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
    if (m_skipPersistOnClose) {
        shutdownAsyncExport();
        QMainWindow::closeEvent(event);
        return;
    }
    if (m_promptOnCloseEnabled && m_isDirty) {
        QMessageBox box(this);
        box.setIcon(QMessageBox::Question);
        box.setWindowTitle(QStringLiteral("Unsaved Changes"));
        box.setText(QStringLiteral("Save changes to project before closing?"));
        box.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Save);
        const int res = box.exec();
        if (res == QMessageBox::Cancel) {
            event->ignore();
            return;
        }
        if (res == QMessageBox::Save) {
            QString err;
            bool ok = false;
            if (!m_activeProjectCrowPath.isEmpty()) {
                ok = saveProjectToCrow(m_activeProjectCrowPath, &err);
            } else {
                const QString chosen = QFileDialog::getSaveFileName(
                    this, QStringLiteral("Save Crow Studio Project"),
                    m_projectRootPath + QStringLiteral("/project.crow"),
                    QStringLiteral("Crow Studio Project (*.crow)"));
                if (!chosen.isEmpty()) {
                    ok = saveProjectToCrow(chosen, &err);
                }
            }
            if (!ok) {
                event->ignore();
                return;
            }
        } else {
            m_projectStore.clearAutosave(nullptr);
            m_isDirty = false;
        }
    } else if (!m_isDirty) {
        m_projectStore.clearAutosave(nullptr);
    }
    shutdownAsyncExport();
    QMainWindow::closeEvent(event);
}

bool MainWindow::startAsyncExport(const QList<int> &pageIndices, const ExportProfile &profile, const QString &pdfDocumentPath)
{
    if (!m_session || pageIndices.isEmpty()) return false;
    if (m_exportWorker && m_exportWorker->isRunning()) return false;

    DocumentSnapshot snapshot(m_session->document());
    auto *worker = new ExportWorker(std::move(snapshot), this);
    m_exportWorker = worker;
    m_lastAsyncExportSucceeded = false;

    worker->setScreentoneLibrary(m_session->screentoneLibrary());
    worker->setBalloonStyleLibrary(m_session->balloonStyleLibrary());
    worker->setTextStyleLibrary(m_session->textStyleLibrary());
    if (m_panel3DManager) {
        worker->setProjectBlobsRoot(m_panel3DManager->projectBlobsRoot());
    }

    ExportProfile baseProfile = profile;
    baseProfile.outputFileName.clear();
    if (profile.format == ExportFormat::Pdf) {
        const QString dir = profile.outputDirectory.isEmpty() ? QDir::currentPath() : profile.outputDirectory;
        const QString target = !pdfDocumentPath.isEmpty() ? pdfDocumentPath
            : (!profile.outputFileName.isEmpty()
                ? (QFileInfo(profile.outputFileName).isAbsolute()
                    ? profile.outputFileName
                    : QDir(dir).filePath(profile.outputFileName))
                : QDir(dir).filePath(QStringLiteral("chapter.pdf")));
        worker->setPdfDocumentTarget(target);
    }

    for (int idx : pageIndices) {
        ExportJob job;
        job.pageIndex = idx;
        job.profile = baseProfile;
        if (pageIndices.size() == 1 && !profile.outputFileName.isEmpty() && profile.format != ExportFormat::Pdf) {
            job.outputFilePath = profile.outputFileName;
        }
        worker->enqueue(job);
    }

    connect(worker, &ExportWorker::progress, this, [this](int done, int total) {
        if (m_exportProgressBar) {
            m_exportProgressBar->setMaximum(qMax(1, total));
            m_exportProgressBar->setValue(qBound(0, done, qMax(1, total)));
        }
        if (m_exportStatusLabel) {
            m_exportStatusLabel->setText(QStringLiteral("Exporting page %1 of %2...").arg(done).arg(total));
        }
    });
    connect(worker, &ExportWorker::exportError, this, [this](int pageIndex, const QString &err) {
        if (m_exportStatusLabel) {
            m_exportStatusLabel->setText(pageIndex >= 0
                ? QStringLiteral("Page %1 export error: %2").arg(pageIndex + 1).arg(err)
                : QStringLiteral("Export error: %1").arg(err));
        }
    });
    connect(worker, &ExportWorker::batchFinished, this, &MainWindow::handleExportBatchFinished);
    connect(worker, &QThread::finished, this, [this, worker]() {
        if (m_exportWorker == worker) m_exportWorker = nullptr;
        worker->deleteLater();
    });

    if (m_exportProgressBar) {
        m_exportProgressBar->setRange(0, qMax(1, pageIndices.size()));
        m_exportProgressBar->setValue(0);
    }
    if (m_exportStatusLabel) {
        m_exportStatusLabel->setText(QStringLiteral("Starting export of %1 page(s)...").arg(pageIndices.size()));
    }
    if (m_exportCancelButton) m_exportCancelButton->setEnabled(true);
    for (QAction *a : m_asyncExportMenuActions) {
        if (a) a->setEnabled(false);
    }
    if (m_queueDock) {
        m_queueDock->setVisible(true);
        m_queueDock->raise();
    }
    if (statusBar()) {
        statusBar()->showMessage(QStringLiteral("Export running in background — see Queue tab for progress."), 6000);
    }
    worker->start();
    return true;
}

void MainWindow::cancelAsyncExport()
{
    if (m_exportWorker && m_exportWorker->isRunning()) {
        m_exportWorker->cancel();
        if (m_exportStatusLabel) m_exportStatusLabel->setText(QStringLiteral("Cancelling export..."));
        if (m_exportCancelButton) m_exportCancelButton->setEnabled(false);
    }
}

bool MainWindow::isAsyncExportRunning() const
{
    return m_exportWorker && m_exportWorker->isRunning();
}

void MainWindow::shutdownAsyncExport()
{
    if (m_exportWorker && m_exportWorker->isRunning()) {
        m_exportWorker->cancel();
        m_exportWorker->wait(15000);
    }
}

void MainWindow::handleExportBatchFinished(bool allOk, int succeededCount, int totalCount)
{
    m_lastAsyncExportSucceeded = allOk;
    if (m_exportProgressBar && allOk) {
        m_exportProgressBar->setValue(m_exportProgressBar->maximum());
    }
    if (m_exportStatusLabel) {
        if (allOk) {
            m_exportStatusLabel->setText(QStringLiteral("Export complete: %1 page(s) exported.").arg(succeededCount));
        } else {
            m_exportStatusLabel->setText(QStringLiteral("Export stopped: %1 of %2 page(s) succeeded (cancelled or error).")
                .arg(succeededCount).arg(totalCount));
        }
    }
    if (m_exportCancelButton) m_exportCancelButton->setEnabled(false);
    for (QAction *a : m_asyncExportMenuActions) {
        if (a) a->setEnabled(true);
    }
    if (statusBar()) {
        statusBar()->showMessage(allOk
            ? QStringLiteral("Export complete (%1 page(s)). Details in Queue tab.").arg(succeededCount)
            : QStringLiteral("Export cancelled or failed. Details in Queue tab."), 10000);
    }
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
    if (!m_initialDockLayoutApplied) {
        m_initialDockLayoutApplied = true;
        if (m_pagesDock && m_inspectorDock) {
            resizeDocks({m_pagesDock, m_inspectorDock}, {290, 445}, Qt::Horizontal);
        }
        if (m_historyDock) {
            resizeDocks({m_historyDock}, {165}, Qt::Vertical);
        }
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

