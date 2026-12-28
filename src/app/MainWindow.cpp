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
#include "ModelManagerDialog.h"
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


namespace
{
int layerRowModelIndex(const QListWidget *list, int row, const StudioSession *session)
{
    if (!list || !session) return -1;
    QListWidgetItem *it = list->item(row);
    if (!it) return -1;
    const int modelIdx = it->data(Qt::UserRole + 1).toInt();
    const PageNode *pg = session->activePage();
    if (!pg || modelIdx < 0 || modelIdx >= pg->layers.size()) return -1;
    return modelIdx;
}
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

    buildMenus();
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

    m_characterGeneratePoseBankButton = new QPushButton(QStringLiteral("Generate 3D Pose Sheet (6 Poses)"), m_characterEditorWidget);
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
        if (m_session) m_session->setActiveObjectDepth(static_cast<int>(v));
    });
    connect(m_objectRotationSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveObjectRotation(v);
    });
    connect(m_objectScaleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveObjectScale(v);
    });
    connect(m_objectOpacitySpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (m_session) m_session->setActiveObjectOpacity(v);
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
        const int modelIdx = layerRowModelIndex(m_layersList, row, m_session);
        if (page && modelIdx >= 0) {
            m_session->setLayerLocked(modelIdx, !page->layers[modelIdx].locked);
        }
    });
    layerBtnRow->addWidget(addLayerBtn);
    layerBtnRow->addWidget(lockLayerBtn);
    layersLayout->addLayout(layerBtnRow);

    auto *layerBtnRow2 = new QHBoxLayout();
    layerBtnRow2->setSpacing(6);
    auto *clipLayerBtn = new QPushButton(QStringLiteral("Clip To Below"), layersContainer);
    connect(clipLayerBtn, &QPushButton::clicked, this, [this]() {
        if (!m_session || !m_layersList || !m_session->activePage()) return;
        const int modelIdx = layerRowModelIndex(m_layersList, m_layersList->currentRow(), m_session);
        if (modelIdx >= 0) {
            m_session->setLayerClipped(modelIdx, !m_session->activePage()->layers[modelIdx].clipped);
        }
    });
    auto *groupLayerBtn = new QPushButton(QStringLiteral("+ Group"), layersContainer);
    connect(groupLayerBtn, &QPushButton::clicked, this, [this]() {
        if (!m_session || !m_session->activePage()) return;
        const int n = static_cast<int>(m_session->activePage()->layerGroups.size()) + 1;
        m_session->addLayerGroup(QStringLiteral("Group %1").arg(n));
    });
    layerBtnRow2->addWidget(clipLayerBtn, 1);
    layerBtnRow2->addWidget(groupLayerBtn, 1);
    layersLayout->addLayout(layerBtnRow2);

    auto *layerBtnRow3 = new QHBoxLayout();
    layerBtnRow3->setSpacing(6);
    m_layerLockAlphaBtn = new QPushButton(QStringLiteral("Lock Alpha"), layersContainer);
    m_layerLockAlphaBtn->setObjectName(QStringLiteral("lockAlphaLayerBtn"));
    m_layerLockAlphaBtn->setCheckable(true);
    connect(m_layerLockAlphaBtn, &QPushButton::clicked, this, [this]() {
        if (!m_session || !m_layersList || !m_session->activePage()) return;
        const int modelIdx = layerRowModelIndex(m_layersList, m_layersList->currentRow(), m_session);
        if (modelIdx >= 0) {
            const bool next = !m_session->activePage()->layers[modelIdx].lockTransparency;
            m_session->setLayerLockTransparency(modelIdx, next);
            syncLayerControlsFromSelection();
        }
    });
    m_layerMaskBtn = new QPushButton(QStringLiteral("Apply Mask"), layersContainer);
    m_layerMaskBtn->setObjectName(QStringLiteral("layerMaskBtn"));
    connect(m_layerMaskBtn, &QPushButton::clicked, this, [this]() {
        if (!m_session || !m_layersList || !m_session->activePage()) return;
        const int modelIdx = layerRowModelIndex(m_layersList, m_layersList->currentRow(), m_session);
        if (modelIdx >= 0) {
            const QString blobsDir = m_projectRootPath + QStringLiteral("/blobs");
            QDir().mkpath(blobsDir);
            m_session->paintLayerMaskStroke(modelIdx, blobsDir, QPointF(0.25, 0.25), QPointF(0.75, 0.75), 0.30, true);
            refreshLayersDock();
        }
    });
    layerBtnRow3->addWidget(m_layerLockAlphaBtn, 1);
    layerBtnRow3->addWidget(m_layerMaskBtn, 1);
    layersLayout->addLayout(layerBtnRow3);

    connect(m_layersList, &QListWidget::currentRowChanged, this, [this](int row) {
        const int modelIdx = layerRowModelIndex(m_layersList, row, m_session);
        if (modelIdx >= 0 && m_session) {
            m_selectedLayerIndex = modelIdx;
            m_session->setStrokeLayerName(m_session->activePage()->layers[modelIdx].name);
        }
        syncLayerControlsFromSelection();
    });
    connect(m_layerOpacitySlider, &QSlider::sliderPressed, this, [this]() {
        if (m_session) m_session->beginUndoGesture();
    });
    connect(m_layerOpacitySlider, &QSlider::sliderReleased, this, [this]() {
        if (m_session) m_session->endUndoGesture();
    });
    connect(m_layerOpacitySlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_layerOpacityLabel) {
            m_layerOpacityLabel->setText(QStringLiteral("%1%").arg(val));
        }
        if (!m_session || !m_layersList) return;
        const int row = m_layersList->currentRow();
        const int modelIdx = layerRowModelIndex(m_layersList, row, m_session);
        if (modelIdx >= 0) m_session->setLayerOpacity(modelIdx, static_cast<qreal>(val) / 100.0);
    });
    connect(m_layerBlendCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!m_session || !m_layersList || !m_layerBlendCombo) return;
        const int row = m_layersList->currentRow();
        const int modelIdx = layerRowModelIndex(m_layersList, row, m_session);
        const auto mode = static_cast<LayerBlendMode>(m_layerBlendCombo->currentData().toInt());
        if (modelIdx >= 0) m_session->setLayerBlendMode(modelIdx, mode);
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

    auto *myPaintTitle = new QLabel(QStringLiteral("MYPAINT NATURAL MEDIA (libmypaint)"), brushesContainer);
    myPaintTitle->setStyleSheet(QStringLiteral("font-size: 7.5pt; font-weight: 700; color: #9ca6b8; letter-spacing: 0.4px; margin-top: 4px;"));
    brushesLayout->addWidget(myPaintTitle);

    auto *mpGrid = new QGridLayout();
    mpGrid->setSpacing(6);
    const BrushUiSpec mpSpecs[] = {
        {7,  "MP G-Pen",      "libmypaint tapered G-Pen ink"},
        {8,  "MP Sumi-e",     "libmypaint elliptical bristle sumi-e"},
        {9,  "MP Charcoal",   "libmypaint grainy charcoal sketch"},
        {10, "MP Watercolor", "libmypaint wet pigment wash"},
        {11, "MP Airbrush",   "libmypaint soft feathered airbrush"},
        {12, "MP Smudge",     "libmypaint real canvas-sampling pigment smudge"}
    };
    for (int i = 0; i < 6; ++i) {
        const auto &spec = mpSpecs[i];
        auto *btn = new QPushButton(QString::fromUtf8(spec.label), brushesContainer);
        btn->setObjectName(QStringLiteral("mypaintPresetBtn_%1").arg(i));
        btn->setProperty("presetIdx", spec.presetIdx);
        btn->setCheckable(true);
        btn->setMinimumHeight(28);
        btn->setToolTip(QString::fromUtf8(spec.tip));
        connect(btn, &QPushButton::clicked, this, [this, btn]() {
            if (!m_session) return;
            const int idx = btn->property("presetIdx").toInt();
            m_session->setActiveBrushPresetIndex(idx);
            const BrushPreset preset = m_session->activeBrushPreset();
            m_session->setActiveTool(preset.tool == QLatin1String("Ink") ? StudioTool::Ink : StudioTool::Pencil);
            if (m_canvas) {
                m_canvas->setBrushSize(preset.baseWidth);
            }
            if (m_brushSizeSpin) {
                QSignalBlocker block(m_brushSizeSpin);
                m_brushSizeSpin->setValue(preset.baseWidth);
            }
            refreshBrushesDock();
        });
        mpGrid->addWidget(btn, i / 2, i % 2);
        m_brushPresetButtons.append(btn);
    }
    brushesLayout->addLayout(mpGrid);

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

    auto *dynamicsTitle = new QLabel(QStringLiteral("STROKE DYNAMICS & STABILIZER"), brushesContainer);
    dynamicsTitle->setStyleSheet(QStringLiteral("font-size: 8pt; font-weight: 700; color: #9ca6b8; letter-spacing: 0.5px;"));
    brushesLayout->addWidget(dynamicsTitle);

    auto *grainRow = new QHBoxLayout();
    grainRow->addWidget(new QLabel(QStringLiteral("Analog Grain:"), brushesContainer));
    m_brushGrainSlider = new QSlider(Qt::Horizontal, brushesContainer);
    m_brushGrainSlider->setObjectName(QStringLiteral("brushGrainSlider"));
    m_brushGrainSlider->setRange(0, 100);
    m_brushGrainSlider->setValue(8);
    m_brushGrainLabel = new QLabel(QStringLiteral("8%"), brushesContainer);
    m_brushGrainLabel->setMinimumWidth(34);
    m_brushGrainLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    grainRow->addWidget(m_brushGrainSlider, 1);
    grainRow->addWidget(m_brushGrainLabel);
    brushesLayout->addLayout(grainRow);

    auto *smoothRow = new QHBoxLayout();
    smoothRow->addWidget(new QLabel(QStringLiteral("Stabilizer:"), brushesContainer));
    m_brushSmoothingSlider = new QSlider(Qt::Horizontal, brushesContainer);
    m_brushSmoothingSlider->setObjectName(QStringLiteral("brushSmoothingSlider"));
    m_brushSmoothingSlider->setRange(0, 100);
    m_brushSmoothingSlider->setValue(20);
    m_brushSmoothingLabel = new QLabel(QStringLiteral("20%"), brushesContainer);
    m_brushSmoothingLabel->setMinimumWidth(34);
    m_brushSmoothingLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    smoothRow->addWidget(m_brushSmoothingSlider, 1);
    smoothRow->addWidget(m_brushSmoothingLabel);
    brushesLayout->addLayout(smoothRow);

    connect(m_brushGrainSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_brushGrainLabel) m_brushGrainLabel->setText(QStringLiteral("%1%").arg(val));
        if (!m_session) return;
        const int idx = m_session->activeBrushPresetIndex();
        BrushPreset bp = m_session->activeBrushPreset();
        bp.analogGrain = static_cast<qreal>(val) / 100.0;
        m_session->updateBrushPreset(idx, bp);
        refreshBrushesDock();
    });
    connect(m_brushSmoothingSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_brushSmoothingLabel) m_brushSmoothingLabel->setText(QStringLiteral("%1%").arg(val));
        if (!m_session) return;
        const int idx = m_session->activeBrushPresetIndex();
        BrushPreset bp = m_session->activeBrushPreset();
        bp.smoothing = static_cast<qreal>(val) / 100.0;
        m_session->updateBrushPreset(idx, bp);
        refreshBrushesDock();
    });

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
    m_queueDock = queueDock;
    auto *queueWidget = new QWidget(this);
    auto *queueLayout = new QVBoxLayout(queueWidget);
    queueLayout->setContentsMargins(4, 4, 4, 4);

    m_exportStatusLabel = new QLabel(QStringLiteral("Export: idle"), queueWidget);
    m_exportStatusLabel->setWordWrap(true);
    queueLayout->addWidget(m_exportStatusLabel);
    auto *exportProgRow = new QHBoxLayout();
    m_exportProgressBar = new QProgressBar(queueWidget);
    m_exportProgressBar->setObjectName(QStringLiteral("exportProgressBar"));
    m_exportProgressBar->setRange(0, 100);
    m_exportProgressBar->setValue(0);
    exportProgRow->addWidget(m_exportProgressBar, 1);
    m_exportCancelButton = new QPushButton(QStringLiteral("Cancel Export"), queueWidget);
    m_exportCancelButton->setObjectName(QStringLiteral("exportCancelButton"));
    m_exportCancelButton->setEnabled(false);
    connect(m_exportCancelButton, &QPushButton::clicked, this, &MainWindow::cancelAsyncExport);
    exportProgRow->addWidget(m_exportCancelButton);
    queueLayout->addLayout(exportProgRow);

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
    if (m_canvas) {
        connect(m_stage3DDock, &Stage3DDock::diffOverlayToggled, m_canvas, &PageCanvas::setShowRenderDiffOverlay);
    }
    addDockWidget(Qt::RightDockWidgetArea, m_stage3DDock);
    tabifyDockWidget(inspectorDock, m_stage3DDock);
    if (m_viewToggle3DStage) {
        connect(m_viewToggle3DStage, &QAction::triggered, this, [this](bool checked) {
            if (!m_stage3DDock) return;
            if (checked) {
                m_stage3DDock->setVisible(true);
                m_stage3DDock->raise();
            } else {
                m_stage3DDock->setVisible(false);
            }
        });
        connect(m_stage3DDock, &QDockWidget::visibilityChanged, this, [this](bool vis) {
            if (!m_viewToggle3DStage) return;
            const QSignalBlocker blk(m_viewToggle3DStage);
            m_viewToggle3DStage->setChecked(vis);
        });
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
        if (m_viewSoftProofCmyk) {
            const QSignalBlocker spBlock(m_viewSoftProofCmyk);
            m_viewSoftProofCmyk->setChecked(view.softProofCmyk);
        }
        if (m_viewGamutWarning) {
            const QSignalBlocker gwBlock(m_viewGamutWarning);
            m_viewGamutWarning->setChecked(view.gamutWarning);
        }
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
    refreshCharacterEditorControls();
    if (m_session) {
        if (QAction *ta = m_toolActions.value(static_cast<int>(m_session->activeTool()), nullptr)) {
            const QSignalBlocker bt(ta);
            ta->setChecked(true);
        }
    }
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
        document.title.toHtmlEscaped(),
        QString("%1<br/>%2<br/>Active page: %3<br/>Cast entries: %4<br/>Materials: %5<br/>Stored at: %6")
            .arg(document.pageFormat.toHtmlEscaped(),
                 document.storyLogline.toHtmlEscaped(),
                 page != nullptr ? page->title.toHtmlEscaped() : QStringLiteral("None"),
                 QString::number(document.cast.size()),
                 QString::number(document.materials.size()),
                 m_projectRootPath.toHtmlEscaped())));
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
            object->label.toHtmlEscaped(),
            QString("Source: %1<br/>Category: %2<br/>Layer: %3<br/>Depth: %4 of %5")
                .arg(object->sourceName.toHtmlEscaped(),
                     object->category.toHtmlEscaped(),
                     object->layerName.toHtmlEscaped(),
                     QString::number(m_session->activeObjectIndex() + 1),
                     QString::number(panel->objects.size()))));
        return;
    }

    if (balloon != nullptr) {
        m_inspectorText->setHtml(templateHeader + makeInfoText(
            balloon->label.toHtmlEscaped(),
            QString("Style: %1<br/>Copy: %2<br/>Tail: %3, %4")
                .arg(balloon->styleName.toHtmlEscaped(),
                     balloon->text.toHtmlEscaped(),
                     QString::number(balloon->tailAnchor.x(), 'f', 3),
                     QString::number(balloon->tailAnchor.y(), 'f', 3))));
        return;
    }

    m_inspectorText->setHtml(templateHeader + makeInfoText(
        panel->label.toHtmlEscaped(),
        QString("Beat: %1<br/>Camera: %2<br/>Dialogue: %3<br/>Objects: %4<br/>Balloons: %5<br/>Tone: %6<br/>Finish: %7")
            .arg(panel->beat.toHtmlEscaped(),
                 panel->camera.toHtmlEscaped(),
                 panel->dialogue.toHtmlEscaped(),
                 QString::number(panel->objects.size()),
                 QString::number(panel->balloons.size()),
                 panel->tonePreset.toHtmlEscaped(),
                 panel->finishHint.toHtmlEscaped())));
}

void MainWindow::refreshLayersDock()
{
    if (!m_layersList || !m_session) {
        return;
    }
    int savedModelIdx = m_selectedLayerIndex;
    if (m_layersList->currentItem()) {
        savedModelIdx = m_layersList->currentItem()->data(Qt::UserRole + 1).isValid() ? m_layersList->currentItem()->data(Qt::UserRole + 1).toInt() : savedModelIdx;
    }
    m_layersList->blockSignals(true);
    m_layersList->clear();

    const PageNode *page = m_session->activePage();
    if (page != nullptr) {
        const int count = static_cast<int>(page->layers.size());
        for (int i = count - 1; i >= 0; --i) {
            const LayerNode &layer = page->layers[i];
            const QString lockSuffix = layer.locked ? QStringLiteral("  [Locked]") : QString();
            const QString clipSuffix = layer.clipped ? QStringLiteral("  [Clip]") : QString();
            const QString alphaSuffix = layer.lockTransparency ? QStringLiteral("  [Alpha]") : QString();
            const QString maskSuffix = !layer.maskBlobId.isEmpty() ? QStringLiteral("  [Mask]") : QString();
            const QString indent = layer.layerGroupId.isEmpty() ? QString() : QStringLiteral("    ");
            const QString label = QStringLiteral("%1%2  (%3%%4%5%6%7)")
                .arg(indent, layer.name)
                .arg(qRound(layer.opacity * 100.0))
                .arg(lockSuffix)
                .arg(clipSuffix)
                .arg(alphaSuffix)
                .arg(maskSuffix);
            auto *item = new QListWidgetItem(label, m_layersList);
            item->setData(Qt::UserRole, layer.id);
            item->setData(Qt::UserRole + 1, i);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            item->setCheckState(layer.visible ? Qt::Checked : Qt::Unchecked);
        }
        if (!page->layers.isEmpty()) {
            int targetRow = count - 1;
            for (int r = 0; r < m_layersList->count(); ++r) {
                if (m_layersList->item(r)->data(Qt::UserRole + 1).toInt() == savedModelIdx) {
                    targetRow = r;
                    break;
                }
            }
            m_selectedLayerIndex = m_layersList->item(targetRow)->data(Qt::UserRole + 1).toInt();
            m_layersList->setCurrentRow(targetRow);
        } else {
            m_selectedLayerIndex = 0;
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
    const int modelIdx = layerRowModelIndex(m_layersList, m_layersList->currentRow(), m_session);
    if (modelIdx < 0 || modelIdx >= page->layers.size()) {
        m_layerOpacitySlider->setEnabled(false);
        m_layerBlendCombo->setEnabled(false);
        return;
    }
    const LayerNode &layer = page->layers[modelIdx];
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
    if (m_layerLockAlphaBtn) {
        QSignalBlocker blockAlpha(m_layerLockAlphaBtn);
        m_layerLockAlphaBtn->setChecked(layer.lockTransparency);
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
    if (m_brushGrainSlider) {
        const BrushPreset p = m_session->activeBrushPreset();
        const int gPct = qRound(qBound(0.0, p.analogGrain, 1.0) * 100.0);
        QSignalBlocker blockG(m_brushGrainSlider);
        m_brushGrainSlider->setValue(gPct);
        if (m_brushGrainLabel) m_brushGrainLabel->setText(QStringLiteral("%1%").arg(gPct));
    }
    if (m_brushSmoothingSlider) {
        const BrushPreset p = m_session->activeBrushPreset();
        const int sPct = qRound(qBound(0.0, p.smoothing, 1.0) * 100.0);
        QSignalBlocker blockS(m_brushSmoothingSlider);
        m_brushSmoothingSlider->setValue(sPct);
        if (m_brushSmoothingLabel) m_brushSmoothingLabel->setText(QStringLiteral("%1%").arg(sPct));
    }
    if (m_brushInfoLabel) {
        const BrushPreset p = m_session->activeBrushPreset();
        m_brushInfoLabel->setText(QStringLiteral("%1 · %2px · Curve %3 · Grain %4% · %5")
            .arg(p.name)
            .arg(m_canvas ? m_canvas->brushSize() : p.baseWidth, 0, 'f', 1)
            .arg(p.pressureCurve, 0, 'f', 2)
            .arg(qRound(qBound(0.0, p.analogGrain, 1.0) * 100.0))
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
        body += QString("<br/><br/>Selected panel action:<br/>%1").arg(panel->finishHint.toHtmlEscaped());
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
        QString styleName = balloon->textStyleLibraryId;
        if (m_textStyleLibrary) {
            if (const TextStyle *ts = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) {
                if (!ts->name.isEmpty()) styleName = ts->name;
            }
        }
        header = QStringLiteral("Style: %1 [%2]%3")
                      .arg(styleName, balloon->textStyleLibraryId,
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
        if (spacing <= -998.0 && !balloon->textStyleLibraryId.isEmpty() && m_textStyleLibrary) {
            if (auto *s = m_textStyleLibrary->byId(balloon->textStyleLibraryId)) spacing = s->letterSpacing;
        }
        if (spacing <= -998.0) spacing = 0.0;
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
    if (ok) {
        QString sheetMsg = QStringLiteral("3D Pose Bank generated successfully.");
        const CharacterDefinition *chDef = m_session->activeCharacter();
        if (chDef && m_panel3DManager) {
            const QStringList poses = {
                QStringLiteral("Neutral"), QStringLiteral("Hero Confident"), QStringLiteral("Action Punch"),
                QStringLiteral("Dramatic Guard"), QStringLiteral("Katana Draw"), QStringLiteral("Victory Peace")
            };
            QImage sheet(3 * 240 + 4 * 12, 2 * 300 + 3 * 12, QImage::Format_RGBA8888);
            sheet.fill(QColor(18, 20, 26));
            QPainter sp(&sheet);
            for (int i = 0; i < poses.size(); ++i) {
                PanelScene3D sc;
                sc.enabled = true;
                sc.renderState = PanelRenderState::Live;
                Panel3DCharacter c;
                c.id = chDef->id;
                c.vrmFilePath = chDef->vrmFilePath.isEmpty() ? QStringLiteral("builtin://anime/shonen_hero") : chDef->vrmFilePath;
                c.posePreset = poses[i];
                sc.characters = {c};
                sc.camera.preset = QStringLiteral("Full Body");
                sc.lt.styleMode = 2;
                const Render3D::LtRenderOutput out = m_panel3DManager->renderPanelScene(sc, 240, 300, false);
                const QRect cell(12 + (i % 3) * 252, 12 + (i / 3) * 312, 240, 300);
                if (out.success && !out.compositePreview.isNull()) sp.drawImage(cell, out.compositePreview);
                sp.setPen(QColor(240, 242, 248));
                sp.drawText(cell.adjusted(6, 4, -6, -4), Qt::AlignTop | Qt::AlignLeft, poses[i]);
            }
            sp.end();
            const QString outDir = QDir(m_projectRootPath).filePath(QStringLiteral("exports"));
            QDir().mkpath(outDir);
            const QString sheetPath = QDir(outDir).filePath(QStringLiteral("pose_sheet_%1.png").arg(chDef->id));
            if (Render3D::WicImageCodec::savePng(sheet, sheetPath)) {
                sheetMsg = QStringLiteral("Rendered 6-pose 3D character sheet:\n%1").arg(sheetPath);
            }
        }
        QMessageBox::information(this, QStringLiteral("3D Pose Sheet"), sheetMsg);
    } else {
        QMessageBox::warning(this, QStringLiteral("3D Pose Sheet"), QStringLiteral("Pose sheet generation requires Approved or Locked character state."));
    }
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

