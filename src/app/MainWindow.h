#pragma once

#include "ProjectStore.h"
#include "core/shortcuts/ShortcutManager.h"
#include "library/PanelTemplateDialog.h"
#include "library/PanelTemplateLibrary.h"
#include "library/BalloonStyleLibrary.h"
#include "library/ScreentoneLibrary.h"
#include "library/SfxLibrary.h"
#include "library/TextStyleLibrary.h"
#include "library/CastLibrary.h"

#include <QMainWindow>
#include <QPointer>
#include <memory>

class QAction;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDockWidget;
class QFontComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QLineEdit;
class QPushButton;
class QShowEvent;
class QSlider;
class QStackedWidget;
class QTextEdit;
class QTimer;

class QProgressBar;
class ExportWorker;
class PageCanvas;
class LocalAiDock;
class NavigatorDock;
class Panel3DManager;
class ReferenceWindow;
class Stage3DDock;
class StoryboardWallWidget;
class StudioSession;
namespace CrowAi { class LocalGatewayClient; }

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    StudioSession *session() const { return m_session; }
    Panel3DManager *panel3DManager() const { return m_panel3DManager.get(); }
    ProjectStore *projectStore() { return &m_projectStore; }
    void loadStarterShowcaseForDemo(const QString &optionalVrmPath = QString());
    void setViewModeForDemo(int modeIndex);
    void setSkipPersistOnCloseForDemo(bool skip) { m_skipPersistOnClose = skip; }
    void setClosePromptEnabled(bool enabled) { m_promptOnCloseEnabled = enabled; }
    QDialog *createPreferencesDialog(QWidget *parent = nullptr);
    void showPreferencesDialog();
    bool saveProjectToCrow(const QString &crowPath, QString *errorOut = nullptr);
    bool openProjectFromCrow(const QString &crowPath, QString *errorOut = nullptr);
    QString activeCrowPath() const { return m_activeProjectCrowPath; }
    bool isDirty() const { return m_isDirty; }

    /* Crow Studio v8.0: Command Palette, Shortcut Editor, Workspace Presets, Recent Projects */
    void showCommandPalette();
    void showShortcutEditorDialog();
    void showScriptEditorDialog();
    void applyWorkspacePreset(const QString &presetId);
    void recordRecentProject(const QString &path);
    QStringList recentProjects() const;
    QString shortcutsFilePath() const;
    void applyShortcutsFromManager();

    bool startAsyncExport(const QList<int> &pageIndices, const ExportProfile &profile, const QString &pdfDocumentPath = QString());
    void cancelAsyncExport();
    bool isAsyncExportRunning() const;
    bool lastAsyncExportSucceeded() const { return m_lastAsyncExportSucceeded; }
    QProgressBar *exportProgressBar() const { return m_exportProgressBar; }

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    static QString makeInfoText(const QString &title, const QString &body);
    static QString toolLabel(StudioTool tool);
    static QString selectionLabel(const StudioSession *session);
    static QString snapshotStateForFile(const QString &filePath);
    static int layerRowModelIndex(const QListWidget *list, int row, const StudioSession *session);

    void rebuildRecentProjectsMenu();
    void polishDockTabBars();
    void shutdownAsyncExport();
    void handleExportBatchFinished(bool allOk, int succeededCount, int totalCount);
    void buildMenus();
    void buildStatusBar();
    void buildCanvas();
    void buildDockPanels();
    void loadStudioProject();
    void syncLocalGatewayBlobsRoot();
    void persistStudioProject();
    void scheduleAutosave();
    void flushAutosave();
    void pinSnapshot();
    void restoreSnapshot(const QString &snapshotId);
    void deleteSnapshotEntry(const QString &snapshotId);
    void handleSnapshotContextMenu(const QPoint &position);
    void openProjectFolder();
    void openSnapshotsFolder();
    void openCrashDumpsFolder();
    void openExternalPath(const QString &path);
    void bindSession();
    void refreshUi();
    void refreshPagesDock();
    void refreshCastDock();
    void refreshMaterialsDock();
    void refreshProjectDock();
    void refreshStoryDock();
    void refreshInspectorDock();
    void refreshLayersDock();
    void syncLayerControlsFromSelection();
    void refreshBrushesDock();
    void refreshTextDock();
    void refreshPolishDock();
    void refreshHistoryDock();
    void refreshSnapshotsDock();
    void refreshQueueDock();
    void refreshTemplateEditorControls();
    void refreshBalloonEditorControls();
    void handleTextDockEdited();
    void handleZoomChanged(qreal zoom);
    void showPanelTemplateDialog();
    void customizeCurrentLayout();
    void enterTemplateEditMode();
    void exitTemplateEditMode();
    void promptSaveAsCustom();
    void handleGutterChanged(qreal gutter);
    void handleTemplateApply(const QString &templateId);
    void handleTemplateCustomize(const QString &templateId);
    void showBalloonStyleDialog();
    void applyBalloonStyleToAllOnPage();
    void resetActiveBalloonStyle();
    void saveActiveBalloonAsCustom();
    void handleBalloonBorderWidthChanged(qreal width);
    void handleBalloonCornerRadiusChanged(qreal radius);
    void showScreentoneDialog();
    void applyScreentoneToAllOnPage();
    void resetActiveTone();
    void saveActiveToneAsCustom();
    void refreshScreentoneEditorControls();
    void showAddSfxDialog();
    void showApplySfxDialog();
    void resetActiveSfx();
    void saveActiveSfxAsCustom();
    void refreshSfxEditorControls();
    void showTextStyleDialog();
    void resetActiveBalloonText();
    void saveActiveTextStyleAsCustom();
    void refreshTextStyleEditorControls();
    void refreshObjectEditorControls();
    void newCharacterFromDialog();
    void showCastLibraryDialog();
    void generatePoseBankForActive();
    void naturalizePoseForActive();
    void openCharacterLockInspector();
    void removeActiveCharacter();
    void refreshCharacterEditorControls();
    void handleCharacterNameEdited(const QString &name);
    void handleCharacterRoleEdited(const QString &role);
    void handleCharacterConceptEdited();
    void handleCharacterStructuredPromptEdited();
    void handleCharacterNegativePromptEdited();
    void handleAddCharacterRefClicked();
    void handleAddCharacterAnchorClicked();
    void handleRemoveCharacterRefClicked();
    void handleRemoveCharacterAnchorClicked();
    void handleCharacterMoveToDraftClicked();
    void handleCharacterApproveClicked();
    void handleCharacterLockClicked();
    void handleCharacterReopenClicked();
    void handleCharacterReapproveClicked();
    void handleSaveActiveCharacterAsCustomClicked();
    void handleRevertCharacterToVersionClicked(int version);
    QDockWidget *createListDock(const QString &title, QListWidget **listWidget);
    QDockWidget *createTextDock(const QString &title, QTextEdit **textWidget);

    ProjectStore m_projectStore;
    QString m_projectRootPath;
    bool m_refreshingTextDock = false;
    bool m_skipPersistOnClose = false;
    bool m_promptOnCloseEnabled = true;
    bool m_isDirty = false;
    bool m_initialDockLayoutApplied = false;
    QString m_activeProjectCrowPath;
    StudioSession *m_session = nullptr;
    CrowAi::LocalGatewayClient *m_localGatewayClient = nullptr;
    PageCanvas *m_canvas = nullptr;
    QStackedWidget *m_centerStack = nullptr;
    StoryboardWallWidget *m_storyboardWall = nullptr;
    std::unique_ptr<Panel3DManager> m_panel3DManager;
    Stage3DDock *m_stage3DDock = nullptr;
    LocalAiDock *m_localAiDock = nullptr;
    NavigatorDock *m_navigatorDock = nullptr;
    ReferenceWindow *m_referenceWindow = nullptr;
    QAction *m_viewToggle3DStage = nullptr;
    QAction *m_viewToggleAiDock = nullptr;
    QAction *m_viewToggleBlend2D = nullptr;
    QAction *m_viewSinglePageAction = nullptr;
    QAction *m_viewSpreadAction = nullptr;
    QAction *m_viewStoryboardAction = nullptr;
    QAction *m_readingDirRtlAction = nullptr;
    QAction *m_readingDirLtrAction = nullptr;
    QAction *m_readingDirWebtoonAction = nullptr;
    PanelTemplateLibrary *m_panelTemplateLibrary = nullptr;
    BalloonStyleLibrary *m_balloonStyleLibrary = nullptr;
    QLabel *m_statusSummary = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QPushButton *m_canvasTransformBtn = nullptr;
    QDoubleSpinBox *m_brushSizeSpin = nullptr;
    QListWidget *m_pagesList = nullptr;
    QListWidget *m_castList = nullptr;
    QListWidget *m_materialsList = nullptr;
    QListWidget *m_layersList = nullptr;
    QListWidget *m_historyList = nullptr;
    QListWidget *m_snapshotsList = nullptr;
    QListWidget *m_queueList = nullptr;
    QPointer<ExportWorker> m_exportWorker;
    QProgressBar *m_exportProgressBar = nullptr;
    QLabel *m_exportStatusLabel = nullptr;
    QPushButton *m_exportCancelButton = nullptr;
    QDockWidget *m_queueDock = nullptr;
    QList<QAction *> m_asyncExportMenuActions;
    bool m_lastAsyncExportSucceeded = false;
    QTextEdit *m_projectText = nullptr;
    QTextEdit *m_storyText = nullptr;
    QTextEdit *m_inspectorText = nullptr;
    QTextEdit *m_textText = nullptr;
    QTextEdit *m_polishText = nullptr;
    QWidget *m_templateEditorWidget = nullptr;
    QDoubleSpinBox *m_gutterSpinBox = nullptr;
    QPushButton *m_saveAsCustomButton = nullptr;
    QPushButton *m_exitTemplateEditButton = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_pinSnapshotAction = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QAction *m_resetWorkspaceAction = nullptr;
    QAction *m_viewShowBleed = nullptr;
    QAction *m_viewShowSafe = nullptr;
    QAction *m_viewShowHeading = nullptr;
    QAction *m_viewShowRulers = nullptr;
    QAction *m_viewShowGuides = nullptr;
    QAction *m_viewShowPanelFrames = nullptr;
    QAction *m_viewShowDialogue = nullptr;
    QAction *m_viewShowTone = nullptr;
    QAction *m_viewShowCastLabels = nullptr;
    QAction *m_viewSoftProofCmyk = nullptr;
    QAction *m_viewGamutWarning = nullptr;
    QAction *m_perspOffAction = nullptr;
    QAction *m_persp1PtAction = nullptr;
    QAction *m_persp2PtAction = nullptr;
    QAction *m_persp3PtAction = nullptr;
    QAction *m_perspSnapAction = nullptr;
    QAction *m_symOffAction = nullptr;
    QAction *m_symVertAction = nullptr;
    QAction *m_symHorizAction = nullptr;
    QAction *m_symQuadAction = nullptr;
    QAction *m_symRadial6Action = nullptr;
    QAction *m_symRadial8Action = nullptr;
    QAction *m_flipCanvasHAction = nullptr;
    QAction *m_flipCanvasVAction = nullptr;
    QAction *m_rotateCanvasLeftAction = nullptr;
    QAction *m_rotateCanvasRightAction = nullptr;
    QAction *m_resetCanvasTransformAction = nullptr;
    QColor m_secondaryStrokeColor = QColor(QStringLiteral("#ffffff"));
    QMenu *m_recentProjectsMenu = nullptr;
    QAction *m_localPropAction = nullptr;
    QAction *m_generateMissingAssetAction = nullptr;
    ShortcutManager m_shortcutManager;
    QAction *m_applyTemplateAction = nullptr;
    QAction *m_customizeLayoutAction = nullptr;
    QAction *m_enterTemplateEditAction = nullptr;
    QAction *m_exitTemplateEditAction = nullptr;
    QAction *m_saveAsCustomAction = nullptr;
    QAction *m_applyBalloonStyleAction = nullptr;
    QAction *m_applyBalloonStyleToAllAction = nullptr;
    QAction *m_resetBalloonStyleAction = nullptr;
    QAction *m_saveBalloonAsCustomAction = nullptr;
    QWidget *m_balloonEditorWidget = nullptr;
    QLabel *m_balloonStyleHeaderLabel = nullptr;
    QComboBox *m_balloonShapeCombo = nullptr;
    QComboBox *m_balloonTailCombo = nullptr;
    QDoubleSpinBox *m_balloonBorderWidthSpin = nullptr;
    QDoubleSpinBox *m_balloonCornerRadiusSpin = nullptr;
    QCheckBox *m_balloonDashedCheck = nullptr;
    QPushButton *m_balloonFillColorButton = nullptr;
    QPushButton *m_balloonBorderColorButton = nullptr;
    QPushButton *m_balloonResetButton = nullptr;
    QPushButton *m_balloonSaveAsCustomButton = nullptr;
    QAction *m_applyScreentoneAction = nullptr;
    QAction *m_applyScreentoneToAllAction = nullptr;
    QAction *m_resetScreentoneAction = nullptr;
    QAction *m_saveScreentoneAsCustomAction = nullptr;
    QWidget *m_screentoneEditorWidget = nullptr;
    QLabel *m_screentoneHeaderLabel = nullptr;
    QDoubleSpinBox *m_screentoneDensitySpin = nullptr;
    QDoubleSpinBox *m_screentoneAngleSpin = nullptr;
    QDoubleSpinBox *m_screentoneScaleSpin = nullptr;
    QPushButton *m_screentoneColorButton = nullptr;
    QPushButton *m_screentoneResetButton = nullptr;
    QPushButton *m_screentoneSaveAsCustomButton = nullptr;
    ScreentoneLibrary *m_screentoneLibrary = nullptr;
    QAction *m_addSfxMaterialAction = nullptr;
    QAction *m_applySfxMaterialAction = nullptr;
    QAction *m_resetSfxAction = nullptr;
    QAction *m_saveSfxAsCustomAction = nullptr;
    QWidget *m_sfxEditorWidget = nullptr;
    QLabel *m_sfxHeaderLabel = nullptr;
    QComboBox *m_sfxShapeCombo = nullptr;
    QDoubleSpinBox *m_sfxScaleSpin = nullptr;
    QDoubleSpinBox *m_sfxRotationSpin = nullptr;
    QPushButton *m_sfxPrimaryButton = nullptr;
    QPushButton *m_sfxAccentButton = nullptr;
    QPushButton *m_sfxResetButton = nullptr;
    QPushButton *m_sfxSaveAsCustomButton = nullptr;
    SfxLibrary *m_sfxLibrary = nullptr;
    QAction *m_applyTextStyleAction = nullptr;
    QAction *m_resetTextStyleAction = nullptr;
    QAction *m_saveTextStyleAsCustomAction = nullptr;
    QWidget *m_textStyleEditorWidget = nullptr;
    QLabel *m_textStyleHeaderLabel = nullptr;
    QFontComboBox *m_textFontFamilyCombo = nullptr;
    QDoubleSpinBox *m_textFontSizeSpin = nullptr;
    QCheckBox *m_textBoldCheck = nullptr;
    QCheckBox *m_textItalicCheck = nullptr;
    QCheckBox *m_textVerticalCheck = nullptr;
    QPushButton *m_textColorButton = nullptr;
    QDoubleSpinBox *m_textLetterSpacingSpin = nullptr;
    QPushButton *m_textResetButton = nullptr;
    QPushButton *m_textSaveAsCustomButton = nullptr;
    TextStyleLibrary *m_textStyleLibrary = nullptr;
    QAction *m_newCharacterAction = nullptr;
    QAction *m_newCharacterFromLibraryAction = nullptr;
    QAction *m_openCharacterForgeAction = nullptr;
    QAction *m_generatePoseBankAction = nullptr;
    QAction *m_openCharacterInspectorAction = nullptr;
    QAction *m_removeCharacterAction = nullptr;
    CastLibrary *m_castLibrary = nullptr;
    QWidget *m_characterEditorWidget = nullptr;
    QLabel *m_characterHeaderLabel = nullptr;
    QLabel *m_characterStateBadge = nullptr;
    QLabel *m_characterVersionLabel = nullptr;
    QLineEdit *m_characterNameEdit = nullptr;
    QLineEdit *m_characterRoleEdit = nullptr;
    QTextEdit *m_characterConceptEdit = nullptr;
    QTextEdit *m_characterStructuredPromptEdit = nullptr;
    QTextEdit *m_characterNegativePromptEdit = nullptr;
    QListWidget *m_characterRefList = nullptr;
    QListWidget *m_characterAnchorList = nullptr;
    QPushButton *m_characterAddRefButton = nullptr;
    QPushButton *m_characterRemoveRefButton = nullptr;
    QPushButton *m_characterAddAnchorButton = nullptr;
    QPushButton *m_characterRemoveAnchorButton = nullptr;
    QPushButton *m_characterMoveToDraftButton = nullptr;
    QPushButton *m_characterApproveButton = nullptr;
    QPushButton *m_characterLockButton = nullptr;
    QPushButton *m_characterReopenButton = nullptr;
    QPushButton *m_characterReapproveButton = nullptr;
    QPushButton *m_characterGeneratePoseBankButton = nullptr;
    QPushButton *m_characterSaveAsCustomButton = nullptr;
    QComboBox *m_characterRevertCombo = nullptr;
    QPushButton *m_characterRevertButton = nullptr;
    QLabel *m_characterHintLabel = nullptr;
    QWidget *m_objectEditorWidget = nullptr;
    QLabel *m_objectHeaderLabel = nullptr;
    QLabel *m_objectSourceLabel = nullptr;
    QDoubleSpinBox *m_objectDepthSpin = nullptr;
    QDoubleSpinBox *m_objectRotationSpin = nullptr;
    QDoubleSpinBox *m_objectScaleSpin = nullptr;
    QDoubleSpinBox *m_objectOpacitySpin = nullptr;
    QPushButton *m_objectDeleteButton = nullptr;
    QTimer *m_autosaveTimer = nullptr;
    QListWidget *m_assistQueueList = nullptr;
    QPushButton *m_assistNewJobButton = nullptr;
    QPushButton *m_assistDispatchButton = nullptr;
    QPushButton *m_assistCancelButton = nullptr;
    QPushButton *m_assistRetryButton = nullptr;
    QPushButton *m_assistAcceptButton = nullptr;
    QPushButton *m_assistRejectButton = nullptr;
    QPushButton *m_assistRevertButton = nullptr;
    QLabel *m_assistInspectorHeader = nullptr;
    QLabel *m_assistStateBadge = nullptr;
    QLabel *m_assistJobNameLabel = nullptr;
    QLabel *m_assistJobSummaryLabel = nullptr;
    QLabel *m_assistJobTypeLabel = nullptr;
    QLabel *m_assistCreditsLabel = nullptr;
    QLabel *m_assistStatusCreditsLabel = nullptr;
    QString m_selectedAssistJobId;
    QTextEdit *m_storyLoglineEdit = nullptr;
    QTextEdit *m_storyPageNotesEdit = nullptr;
    QListWidget *m_storyBeatList = nullptr;
    QTextEdit *m_storyCompositionHintEdit = nullptr;
    QPushButton *m_storyApplyHintButton = nullptr;
    QLabel *m_storyBeatHeaderLabel = nullptr;
    QComboBox *m_layerBlendCombo = nullptr;
    QSlider *m_layerOpacitySlider = nullptr;
    QLabel *m_layerOpacityLabel = nullptr;
    QPushButton *m_layerLockAlphaBtn = nullptr;
    QPushButton *m_layerMaskBtn = nullptr;
    QSlider *m_brushGrainSlider = nullptr;
    QLabel *m_brushGrainLabel = nullptr;
    QSlider *m_brushSmoothingSlider = nullptr;
    QLabel *m_brushSmoothingLabel = nullptr;
    QLabel *m_brushInfoLabel = nullptr;
    QList<QPushButton *> m_brushPresetButtons;
    QList<QPushButton *> m_colorSwatchButtons;
    QDockWidget *m_pagesDock = nullptr;
    QDockWidget *m_inspectorDock = nullptr;
    QDockWidget *m_historyDock = nullptr;
    QDockWidget *m_castDock = nullptr;
    QDockWidget *m_materialsDock = nullptr;
    QDockWidget *m_storyDock = nullptr;
    QDockWidget *m_layersDock = nullptr;
    QDockWidget *m_brushesDock = nullptr;
    QDockWidget *m_snapshotsDock = nullptr;
    QDockWidget *m_projectDock = nullptr;
    QDockWidget *m_textDock = nullptr;
    QDockWidget *m_polishDock = nullptr;
    QHash<int, QAction *> m_toolActions;
    int m_selectedLayerIndex = 0;
};
