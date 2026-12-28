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
#include "ModelManagerDialog.h"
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

    auto *colorUtilRow = new QHBoxLayout();
    auto *swapColorBtn = new QPushButton(QStringLiteral("Swap Ink / Paper (Shift+X)"), brushesContainer);
    swapColorBtn->setObjectName(QStringLiteral("brushSwapColorBtn"));
    swapColorBtn->setShortcut(QKeySequence(QStringLiteral("Shift+X")));
    connect(swapColorBtn, &QPushButton::clicked, this, [this]() {
        if (!m_session) return;
        const QColor cur = m_session->strokeColor().isValid() ? m_session->strokeColor() : QColor(QStringLiteral("#111318"));
        const QColor next = m_secondaryStrokeColor.isValid() ? m_secondaryStrokeColor : QColor(QStringLiteral("#ffffff"));
        m_secondaryStrokeColor = cur;
        m_session->setStrokeColor(next);
        refreshBrushesDock();
    });
    auto *customColorBtn = new QPushButton(QStringLiteral("Custom Color..."), brushesContainer);
    customColorBtn->setObjectName(QStringLiteral("brushCustomColorBtn"));
    connect(customColorBtn, &QPushButton::clicked, this, [this]() {
        if (!m_session) return;
        const QColor picked = QColorDialog::getColor(m_session->strokeColor(), this, QStringLiteral("Pick Ink Color"));
        if (picked.isValid()) {
            m_session->setStrokeColor(picked);
            refreshBrushesDock();
        }
    });
    colorUtilRow->addWidget(swapColorBtn, 1);
    colorUtilRow->addWidget(customColorBtn, 0);
    brushesLayout->addLayout(colorUtilRow);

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
    m_castDock = castDock;
    m_materialsDock = materialsDock;
    m_storyDock = storyDock;
    m_layersDock = layersDock;
    m_brushesDock = brushesDock;
    m_snapshotsDock = snapshotsDock;
    m_projectDock = projectDock;
    m_textDock = textDock;
    m_polishDock = polishDock;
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
    if (m_symOffAction && m_symVertAction && m_symHorizAction && m_symQuadAction && m_symRadial6Action && m_symRadial8Action) {
        const SymmetryRulerConfig sr = m_session ? m_session->activePageSymmetryRuler() : SymmetryRulerConfig{};
        const QSignalBlocker s0(m_symOffAction);
        const QSignalBlocker s1(m_symVertAction);
        const QSignalBlocker s2(m_symHorizAction);
        const QSignalBlocker s3(m_symQuadAction);
        const QSignalBlocker s4(m_symRadial6Action);
        const QSignalBlocker s5(m_symRadial8Action);
        m_symOffAction->setChecked(!sr.enabled);
        m_symVertAction->setChecked(sr.enabled && sr.mode == 1);
        m_symHorizAction->setChecked(sr.enabled && sr.mode == 2);
        m_symQuadAction->setChecked(sr.enabled && sr.mode == 3);
        m_symRadial6Action->setChecked(sr.enabled && sr.mode == 4);
        m_symRadial8Action->setChecked(sr.enabled && sr.mode == 5);
    }
    if (m_flipCanvasHAction && m_flipCanvasVAction) {
        const QSignalBlocker bfH(m_flipCanvasHAction);
        const QSignalBlocker bfV(m_flipCanvasVAction);
        m_flipCanvasHAction->setChecked(document.view.canvasFlippedH);
        m_flipCanvasVAction->setChecked(document.view.canvasFlippedV);
    }
    if (m_canvasTransformBtn) {
        const qreal rot = document.view.canvasRotation;
        const bool fh = document.view.canvasFlippedH;
        const bool fv = document.view.canvasFlippedV;
        const bool active = (std::abs(rot) > 0.05) || fh || fv;
        QStringList parts;
        parts << QStringLiteral("%1%2°").arg(rot > 0.05 ? QStringLiteral("+") : QString()).arg(qRound(rot));
        if (fh) parts << QStringLiteral("FlipH");
        if (fv) parts << QStringLiteral("FlipV");
        m_canvasTransformBtn->setText(QStringLiteral("View: %1").arg(parts.join(QStringLiteral(" · "))));
        m_canvasTransformBtn->setStyleSheet(active
            ? QStringLiteral("QPushButton { padding: 2px 8px; border-radius: 3px; color: #fff8ed; background: #92400e; border: 1px solid #f59e0b; font-size: 8.5pt; font-weight: 600; }")
            : QStringLiteral("QPushButton { padding: 2px 8px; border-radius: 3px; color: #c7d0df; background: #1c212c; border: 1px solid #2d3446; font-size: 8.5pt; }"));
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

