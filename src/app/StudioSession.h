#pragma once

#include "DocumentModel.h"
#include "../ai/MangaPageImporter.h"
#include "../ai/MangaWorldEngine.h"
#include "../ai/MangaVisualCritic.h"

class Panel3DManager;
#include "library/PanelTemplateLibrary.h"
#include "library/BalloonStyleLibrary.h"
#include "library/ScreentoneLibrary.h"
#include "library/SfxLibrary.h"
#include "library/TextStyleLibrary.h"
#include "library/CastLibrary.h"

#include <QObject>
#include <QJsonObject>
#include <QPointF>
#include <QPointer>
#include <functional>

class AssistGatewayClient;

class StudioSession : public QObject
{
    Q_OBJECT

public:
    explicit StudioSession(QObject *parent = nullptr);

    const ProjectDocument &document() const;
    ProjectDocument &mutableDocument();
    const PageNode *activePage() const;
    PageNode *mutableActivePage();
    const PanelNode *activePanel() const;
    PanelNode *mutableActivePanel();
    const SpeechBalloonNode *activeBalloon() const;
    const SceneObjectNode *activeObject() const;
    SceneObjectNode *mutableActiveObject();
    const MaterialCard *armedMaterial() const;
    StudioTool activeTool() const;

    int activePageIndex() const;
    int activePanelIndex() const;
    int activeBalloonIndex() const;
    int activeObjectIndex() const;
    int armedMaterialIndex() const;
    int panelIndexAt(const QPointF &normalizedPoint) const;
    int balloonIndexAt(int panelIndex, const QPointF &normalizedPoint) const;
    int objectIndexAt(int panelIndex, const QPointF &normalizedPoint) const;

    bool canUndo() const;
    bool canRedo() const;
    int deltaUndoEntryCount() const;
    void captureUndoPoint();
    void undo();
    void redo();
    void resetToDefaultStory();
    void replaceDocument(const ProjectDocument &document, int activePageIndex = 0, int activePanelIndex = 0);
    void addPage();
    bool movePage(int fromIndex, int toIndex);
    bool deletePage(int index);
    bool deleteActivePage();
    int appendDirectedPage(const PageNode &page);
    void addPanelToActivePage(const QRectF &normalizedRect);
    void duplicateActivePage();
    void splitActivePanel();
    bool slantSplitActivePanel(qreal slantOffset = 0.07);
    int knifeSplitPanelsAlongLine(const QPointF &p0PageNorm, const QPointF &p1PageNorm, qreal gutterNorm = 0.016);
    bool convertActivePanelToPolygon();
    bool moveActivePanelPolygonCorner(int cornerIndex, const QPointF &normalizedPos);
    void setActivePanelBorderless(bool borderless);
    void setActivePanelBorderWidthScale(qreal scale);
    void toggleActivePanelFullBleed();
    void addBalloonToActivePanel(const QPointF &normalizedPoint);
    void cycleToneOnPanel(int panelIndex);
    void setActiveTool(StudioTool tool);
    void setArmedMaterialIndex(int index);
    void clearArmedMaterial();
    void setLayerVisibility(int layerIndex, bool visible);
    void setLayerOpacity(int layerIndex, qreal opacity);
    void setLayerBlendMode(int layerIndex, LayerBlendMode mode);
    void setLayerLocked(int layerIndex, bool locked);
    void moveLayer(int fromIndex, int toIndex);
    void addLayer(const QString &name);
    void removeLayer(int layerIndex);
    void renameLayer(int layerIndex, const QString &newName);
    void setLayerClipped(int layerIndex, bool clipped);
    void setLayerLockTransparency(int layerIndex, bool locked);
    void addLayerGroup(const QString &name);
    void assignLayerToGroup(int layerIndex, const QString &groupId);
    void setLayerGroupVisibility(const QString &groupId, bool visible);
    void setLayerGroupOpacity(const QString &groupId, qreal opacity);
    bool paintLayerMaskStroke(int layerIndex, const QString &blobsRoot, const QPointF &pageNormA, const QPointF &pageNormB, qreal radiusNorm, bool reveal);
    QString activeLayerName() const { return m_strokeLayerName; }
    void insertArmedMaterialAt(const QPointF &normalizedPoint);
    void insertObjectAtPanel(int panelIndex, const SceneObjectNode &object);
    void deleteSelection();
    void applyPanelTemplate(const QString &templateName);
    void applyPanelTemplateFromLibrary(const QString &templateId);
    bool applyPanelTemplateByNameFallback(const QString &templateName);
    void resizeSelectedPanelTo(const QRectF &normalizedRect);
    void resizeSelectedBalloonTo(const QRectF &normalizedRect);
    void resizeSelectedObjectTo(const QRectF &normalizedRect);
    void nudgeSelection(const QPointF &delta);
    void moveSelectedBalloonTailTo(const QPointF &normalizedPoint);
    void bringSelectedObjectForward();
    void sendSelectedObjectBackward();
    void moveSelectedObjectBy(const QPointF &delta);
    void moveSelectedBalloonBy(const QPointF &delta);
    void updateSelectedText(const QString &text);
    void pinSnapshot(const QString &snapshotId);
    void removeSnapshotCard(const QString &snapshotId);
    void selectPage(int index);
    void selectPanel(int index);
    void selectBalloon(int panelIndex, int balloonIndex);
    void selectObject(int panelIndex, int objectIndex);
    void selectPanelAt(const QPointF &normalizedPoint);
    void beginStroke(const QString &tool, const QColor &color, qreal baseWidth, const QString &layerName, qreal pressureCurve = 1.0);
    void appendStrokePoint(const QPointF &normalizedPoint, qreal pressure);
    StrokeNode endStroke();
    void cancelStroke();
    const StrokeNode &inProgressStroke() const;
    void setStrokeTool(StudioTool tool);
    void setStrokeColor(const QColor &color);
    QColor strokeColor() const { return m_strokeColor; }
    void setStrokeWidth(qreal width);
    qreal strokeWidth() const { return m_strokeWidth; }
    void setStrokeLayerName(const QString &layerName);
    bool vectorEraseMode() const { return m_vectorEraseMode; }
    void setVectorEraseMode(bool enabled) { m_vectorEraseMode = enabled; }
    bool deleteStrokeAt(int pageIndex, int panelIndex, int strokeIndex);
    bool adjustStrokeWidth(int panelIndex, int strokeIndex, qreal newWidthMm);
    bool moveStrokeControlPoint(int panelIndex, int strokeIndex, int pointIndex, const QPointF &newPanelNormPos, qreal newPressure = -1.0);

    // Stroke simplification (Ramer-Douglas-Peucker). Mutates the active
    // panel's strokes when inside a single panel, or all panels on the active
    // page when `panelIndex < 0`. `tolerance` is in normalised page units;
    // values <= 0 are no-ops. Returns the number of points removed (so the
    // caller can decide to keep undo history quiet when nothing changed).
    int simplifyActivePanelStrokes(qreal tolerance);
    int simplifyStroke(int pageIndex, int panelIndex, int strokeIndex, qreal tolerance);
    void setViewShowBleed(bool visible);
    void setViewShowSafe(bool visible);
    void setViewShowHeading(bool visible);
    void setViewShowRulers(bool visible);
    void setViewShowGuides(bool visible);
    void setViewShowPanelFrames(bool visible);
    void setViewShowDialogue(bool visible);
    void setViewShowTone(bool visible);
    void setViewShowCastLabels(bool visible);
    void setViewShowGrid(bool visible);
    void setGridSpacing(qreal spacing);
    void setSnapToGrid(bool enabled);
    void setSnapToPanels(bool enabled);
    void setSnapToGuides(bool enabled);
    void setCanvasRotation(qreal degrees);
    void setCanvasFlippedH(bool flipped);
    void setCanvasFlippedV(bool flipped);
    void setSoftProofCmyk(bool enabled);
    void setGamutWarning(bool enabled);
    void setSoftProofIccPath(const QString &iccPath);
    void resetViewState();

    // Cross-page Find & Replace (dialogue balloons & SFX labels)
    struct ScriptBalloonEdit
    {
        QString balloonId;
        int pageIndex = -1;
        int panelIndex = -1;
        int balloonIndex = -1;
        QString text;
        QString styleName;
        bool verticalText = false;
        bool updateStyle = false;
        bool updateVertical = false;
    };
    int applyChapterScriptEdits(const QList<ScriptBalloonEdit> &edits);
    int countTextMatches(const QString &query, bool caseSensitive = false) const;
    int findReplaceText(const QString &query, const QString &replacement, bool caseSensitive = false, bool replaceAll = true);

    // Document stats
    DocumentStats documentStats() const;

    // Brush presets
    QList<BrushPreset> brushPresets() const;
    int activeBrushPresetIndex() const;
    void setActiveBrushPresetIndex(int index);
    void addBrushPreset(const BrushPreset &preset);
    void removeBrushPreset(int index);
    void updateBrushPreset(int index, const BrushPreset &preset);
    BrushPreset activeBrushPreset() const;

    // Recent colors
    QList<QColor> recentColors() const;
    void addRecentColor(const QColor &color);

    // Selection
    void beginSelection(SelectionMode mode, const QPointF &normalizedPoint);
    void updateSelection(const QPointF &normalizedPoint);
    void endSelection();
    void clearSelection();
    bool hasSelection() const;
    SelectionState selectionState() const;
    void moveSelection(const QPointF &normalizedOffset);
    void deleteSelectedRegion();
    QJsonObject serializeSelectionForClipboard() const;
    int pasteFromClipboardJson(const QJsonObject &payload);
    bool copySelectionToClipboard(QString *errorOut = nullptr) const;
    bool cutSelectionToClipboard(QString *errorOut = nullptr);
    int pasteFromClipboard();
    int duplicateSelection(const QPointF &offset = QPointF(0.025, 0.025));
    bool magicWandSelectAt(const QImage &renderedPage, const QPointF &pageNormPoint, qreal tolerance = 0.12);
    bool applyFreeTransformToSelection(qreal scaleX, qreal scaleY, qreal rotationDeg, const QPointF &translateNorm = QPointF(0.0, 0.0));

    // Fill
    void setFillColor(const QColor &color);
    void setFillTolerance(qreal tolerance);
    FillConfig fillConfig() const;
    void fillActivePanel(const QColor &color);
    void fillSelection(const QColor &color);
    bool smartFillActivePanelAt(const QPointF &pageNormPoint, const QColor &color, Panel3DManager *mgr = nullptr, int gapCloseRadiusPx = 4);
    bool importMangaPageImage(const QImage &pageImg, Panel3DManager *mgr = nullptr, bool rtlReadingOrder = true, QString *summaryOut = nullptr, bool enableLocalOcr = true);
    bool commitImportedMangaPage(const CrowAi::ImportedMangaPage &imp, Panel3DManager *mgr = nullptr, QString *summaryOut = nullptr);
    void addGradientToActivePanel(const QPointF &startPanelLocal, const QPointF &endPanelLocal, const QColor &color);

    PanelTemplateLibrary *panelTemplateLibrary() { return m_panelTemplateLibrary.data(); }
    void attachPanelTemplateLibrary(PanelTemplateLibrary *library);

    void enterTemplateEditMode();
    void exitTemplateEditMode();
    bool isTemplateEditMode() const;
    void markTemplateCustomized();
    void setTemplateGutter(qreal gutter);
    void addTemplatePanel(const QRectF &normalizedRect);
    void deleteActiveTemplatePanel();
    PanelTemplate saveCurrentAsCustom(const QString &name, const QStringList &tags);

    BalloonStyleLibrary *balloonStyleLibrary() { return m_balloonStyleLibrary.data(); }
    void attachBalloonStyleLibrary(BalloonStyleLibrary *library);

    bool applyBalloonStyleFromLibrary(const QString &id);
    bool applyBalloonStyleToAllOnPage(const QString &id);
    void resetActiveBalloonStyleOverrides();
    void setActiveBalloonBorderWidth(qreal width);
    void setActiveBalloonCornerRadius(qreal radius);
    void setActiveBalloonShape(BalloonShape shape);
    void setActiveBalloonTailPosition(BalloonTailPosition pos);
    void setActiveBalloonDashed(bool dashed);
    void setActiveBalloonFillColor(const QString &color);
    void setActiveBalloonBorderColor(const QString &color);
    BalloonStyle saveCurrentBalloonStyleAsCustom(const QString &name, const QStringList &tags);

    ScreentoneLibrary *screentoneLibrary() { return m_screentoneLibrary.data(); }
    void attachScreentoneLibrary(ScreentoneLibrary *library);

    bool applyScreentoneFromLibrary(const QString &id);
    bool applyScreentoneToAllOnPage(const QString &id);
    void resetActiveToneOverrides();
    void setActiveToneDensity(qreal density);
    void setActiveToneAngle(qreal angle);
    void setActiveToneScale(qreal scale);
    void setActiveToneColor(const QString &color);
    ScreentoneStyle saveCurrentToneAsCustom(const QString &name, const QStringList &tags);

    SfxLibrary *sfxLibrary() { return m_sfxLibrary.data(); }
    void attachSfxLibrary(SfxLibrary *library);

    int armedSfxShape() const;
    int activeSfxIndex() const;
    MaterialCard *activeSfx();
    const MaterialCard *activeSfx() const;
    void selectSfx(int index);
    void addSfxMaterialFromLibrary(const QString &id);
    bool removeSfxMaterial(int index);
    bool applySfxFromLibraryToArmed(const QString &id);
    void setActiveSfxShape(SfxShape shape);
    void setActiveSfxPrimaryColor(const QString &color);
    void setActiveSfxAccentColor(const QString &color);
    void setActiveSfxScale(qreal scale);
    void setActiveSfxRotation(qreal rotation);
    void resetActiveSfxOverrides();
    SfxStyle saveCurrentSfxAsCustom(const QString &name, const QStringList &tags);

    TextStyleLibrary *textStyleLibrary() { return m_textStyleLibrary.data(); }
    void attachTextStyleLibrary(TextStyleLibrary *library);

    bool applyTextStyleFromLibrary(const QString &id);
    void resetActiveBalloonTextOverrides();
    void setActiveBalloonTextFamily(const QString &family);
    void setActiveBalloonTextSize(int size);
    void setActiveBalloonTextBold(bool bold);
    void setActiveBalloonTextItalic(bool italic);
    void setActiveBalloonTextColor(const QString &color);
    void setActiveBalloonTextLetterSpacing(qreal spacing);
    void setActiveBalloonRubyText(const QString &text);
    void setActiveBalloonRubyEnabled(bool enabled);
    void setActiveBalloonTextOutline(qreal width, const QString &color);
    void setActiveBalloonAutoFit(bool enabled);
    void setActiveBalloonVerticalText(bool enabled);
    TextStyle saveCurrentTextStyleAsCustom(const QString &name, const QStringList &tags);

    CastLibrary *castLibrary() { return m_castLibrary.data(); }
    void attachCastLibrary(CastLibrary *library);

    int activeCharacterIndex() const;
    const CharacterCard *activeCharacter() const;
    CharacterCard *activeCharacter();
    void selectCharacter(int index);
    int addBlankCharacter(const QString &name, const QString &role);
    int addCharacterFromLibrary(const QString &libraryId);
    bool removeCharacter(int index);
    void setActiveCharacterName(const QString &name);
    void setActiveCharacterRole(const QString &role);
    void setActiveCharacterConceptText(const QString &text);
    void setActiveCharacterStructuredPrompt(const QString &text);
    void setActiveCharacterNegativePrompt(const QString &text);
    void setActiveCharacterReferenceImageRefs(const QStringList &refs);
    void setActiveCharacterStyleAnchors(const QStringList &anchors);
    void addActiveCharacterReferenceImageRef(const QString &ref);
    void removeActiveCharacterReferenceImageRef(const QString &ref);
    void addActiveCharacterStyleAnchor(const QString &anchor);
    void removeActiveCharacterStyleAnchor(const QString &anchor);
    bool transitionActiveCharacterTo(CharacterApprovalState target, const QString &lockNotes = QString(), const QString &approvedBy = QString());
    bool generatePoseBank();
    bool naturalizePoseForActive();
    bool revertActiveCharacterToVersion(int version);
    CastLibraryEntry saveCurrentCharacterAsCustom(const QString &name, const QStringList &tags);

    void addAssistJob(const AssistJob &job);
    void removeAssistJob(const QString &jobId);
    AssistJob *assistJobById(const QString &jobId);
    QList<AssistJob> assistJobs() const;
    void transitionAssistJobTo(const QString &jobId, AssistJobState newState);
    void requestCreditsForJob(const QString &jobId);
    void dispatchAssistJob(const QString &jobId, const QJsonObject &payload = QJsonObject());
    void reconcileAssistJob(const QString &jobId);
    void cancelAssistJob(const QString &jobId);
    void refundAssistJob(const QString &jobId);
    void acceptAssistRevision(const QString &jobId);
    void rejectAssistRevision(const QString &jobId);
    void revertAssistJob(const QString &jobId);
    void retryAssistJob(const QString &jobId);
    void cleanupTerminalJobs();
    int totalCreditsSpent() const;
    int totalNonRefundedInferenceCents() const;
    void setGatewayClient(AssistGatewayClient *client);
    void setProjectDbPath(const QString &crowDbPath);
    QString projectDbPath() const { return m_projectDbPath; }
    int reconcilePendingJobsOnStartup();

    ReadingDirection readingDirection() const;
    void setReadingDirection(ReadingDirection dir);
    void loadCrowStudioStarterChapter();
    void captureUndoPoint(const QString &actionLabel);
    void beginUndoGesture();
    void endUndoGesture();
    void restoreProjectDocumentUndoable(const ProjectDocument &document);
    void setActiveObjectDepth(int depth);
    void setActiveObjectRotation(qreal degrees);
    void setActiveObjectScale(qreal scale);
    void setActiveObjectOpacity(qreal opacity);
    void setActivePanelCompositionHint(const QString &hint);
    void addMaterialToLibrary(const MaterialAsset &asset, const MaterialCard &card);
    PanelScene3D activePanel3DScene() const;
    void enable3DOnActivePanel(const QString &vrmFilePath = QStringLiteral("builtin://mannequin"));
    void updateActivePanel3DScene(const PanelScene3D &scene, bool pushUndo = true);
    bool bakeActivePanel3D(Panel3DManager *manager, QString *errorOut = nullptr);
    void returnActivePanel3DToLive(Panel3DManager *manager = nullptr);
    void clearActivePanel3D();
    void applyTwoCharStagingToActivePanel(const QString &primaryVrmPath, const QString &secondaryVrmPath);
    void flipActivePanelShotReverseShot();
    bool applyActivePanelBoneRotations(
        const QList<Panel3DBoneRotation> &rotations,
        const QString &historyNote = QStringLiteral("Applied Photo-to-3D-Pose"),
        const QString &expressionPreset = QString(),
        double expressionWeight = 0.0);
    bool applyActivePanelAiFinish(Panel3DManager *manager, const QImage &aiImage, const QString &aiTag, QString *errorOut = nullptr);
    bool applyPageAiFinishes(Panel3DManager *manager, const QList<QPair<int, QImage>> &panelImages, const QString &aiTag, QString *errorOut = nullptr);
    bool applyChapterAiFinishes(
        Panel3DManager *manager,
        const QList<QPair<int, QList<QPair<int, QImage>>>> &pagePanelImages,
        const QString &aiTag,
        QString *errorOut = nullptr);
    static void insertOrReplaceAiFinishLayer(PageNode &pg, const LayerNode &aiLayer);

    PerspectiveRulerConfig activePagePerspectiveRuler() const;
    void setActivePagePerspectiveRuler(const PerspectiveRulerConfig &cfg, bool pushUndo = true);
    void togglePerspectiveRuler(int pointCount);
    bool syncPerspectiveRulerTo3DCamera(Panel3DManager *mgr);

    /* Crow Studio v8.0: Interactive Symmetry Ruler (aspect-corrected on physical page mm) */
    SymmetryRulerConfig activePageSymmetryRuler() const;
    void setActivePageSymmetryRuler(const SymmetryRulerConfig &cfg, bool recordUndo = true);
    void toggleSymmetryRuler(int mode = 1);
    static QList<QList<StrokePoint>> buildSymmetryStrokes(
        const QList<StrokePoint> &panelLocalPts,
        const QRectF &panelRectNorm,
        const SymmetryRulerConfig &cfg,
        qreal pageAspect);

    static QList<StyleFormPack> availableStyleFormPacks();
    StyleFormPack activeStyleFormPack() const { return m_document.styleFormPack; }
    void applyStyleFormPack(const StyleFormPack &pack, bool applyToAllExistingPanels = true);

    static QList<StageSetPreset> availableStageSets();
    bool applyStageSetToActivePanel(const QString &stageSetId);

    QString captureLookSnapshotFromPanel(int castIndex, int sceneCharIndex, const QString &notes = QString());
    bool migratePanelCharacterLook(int sceneCharIndex, const QString &targetVersionTag = QString());

    /* Wave 24C: MangaMind Persistent World State, Surgical Directives & Autonomous Chapter */
    WorldStateGraph worldState() const { return m_document.worldState; }
    void setWorldState(const WorldStateGraph &ws, bool pushUndo = true);
    void setOptInFeedbackEnabled(bool enabled);
    bool applySurgicalDirectiveToActivePanel(const QString &directiveText, QString *summaryOut = nullptr);
    CrowAi::ContinuityReport auditChapterContinuity() const;
    int autoFixChapterContinuity();
    void loadAutonomousChapter(const CrowAi::ChapterGenerationSpec &spec);
    int extractActivePanel3DToVectorInk(Panel3DManager *mgr, QString *summaryOut = nullptr);
    CrowAi::VisualRefineResult runVisualSelfCriticOnActivePage(Panel3DManager *mgr);

Q_SIGNALS:
    void documentChanged();
    void selectionChanged();
    void toolChanged();
    void characterApprovalRejected(CharacterApprovalState attempted, const QString &reason);
    void assistJobAdded(const QString &jobId);
    void assistJobRemoved(const QString &jobId);
    void assistJobStateChanged(const QString &jobId, AssistJobState oldState, AssistJobState newState);
    void assistJobCreditsReserved(const QString &jobId, bool success, const QString &error = QString());
    void assistJobDispatched(const QString &jobId, bool success, const QString &error = QString());
    void assistJobReconciled(const QString &jobId, const QString &state);
    void assistJobCancelled(const QString &jobId, bool success);
    void assistJobRefunded(const QString &jobId, bool success);
    void assistJobRevisionOffered(const QString &jobId);
    void assistJobTransitionRejected(const QString &jobId, const QString &reason);

private Q_SLOTS:
    void onGatewayCreditsReserved(const QString &jobId, bool success, const QString &error);
    void onGatewayJobDispatched(const QString &jobId, bool success, const QString &error);
    void onGatewayJobResultReady(const QString &jobId, const QJsonObject &resultPayload);
    void onGatewayJobReconciled(const QString &jobId, const QString &state, const QString &error);
    void onGatewayJobCancelled(const QString &jobId, bool success, const QString &error);
    void onGatewayCreditsRefunded(const QString &jobId, bool success, const QString &error);

private:
    void persistAssistJobDurably(const QString &jobId) const;
    void mutateWithUndo(const std::function<void(ProjectDocument &)> &fn, bool pushUndo = true);
    void mutateActivePageWithDeltaUndo(const std::function<void(PageNode &)> &fn, bool pushUndo = true);
    struct SessionSnapshot
    {
        ProjectDocument document;
        int activePageIndex = 0;
        int activePanelIndex = 0;
        int activeBalloonIndex = -1;
        int activeObjectIndex = -1;
        bool isPageDelta = false;
        int deltaPageIndex = -1;
        PageNode deltaPage;
    };

    SessionSnapshot currentSnapshot() const;
    SessionSnapshot currentPageDeltaSnapshot(int pageIndex) const;
    void restoreSnapshot(const SessionSnapshot &snapshot);
    void upgradeLastDeltaSnapshotToFull();
    void pushUndoSnapshot();
    void pushPageDeltaUndo(int pageIndex);
    void refillPanelsFromTemplate(const PanelTemplate &templateEntry, bool customized);
    void moveSelectedPanelContentToLoose(int panelIndex);

    ProjectDocument m_document;
    QList<SessionSnapshot> m_undoStack;
    QList<SessionSnapshot> m_redoStack;
    int m_activePageIndex = 0;
    int m_activePanelIndex = 0;
    int m_activeBalloonIndex = -1;
    int m_activeObjectIndex = -1;
    int m_armedMaterialIndex = -1;
    StudioTool m_activeTool = StudioTool::Select;
    StrokeNode m_inProgressStroke;
    QColor m_strokeColor = QColor("#1a1410");
    qreal m_strokeWidth = 2.0;
    QString m_strokeLayerName = QStringLiteral("Drawing");
    bool m_vectorEraseMode = true;
    QPointer<PanelTemplateLibrary> m_panelTemplateLibrary;
    QPointer<BalloonStyleLibrary> m_balloonStyleLibrary;
    QPointer<ScreentoneLibrary> m_screentoneLibrary;
    QPointer<SfxLibrary> m_sfxLibrary;
    QPointer<TextStyleLibrary> m_textStyleLibrary;
    QPointer<CastLibrary> m_castLibrary;
    int m_activeCharacterIndex = -1;
    bool m_templateEditMode = false;
    QPointer<AssistGatewayClient> m_gatewayClient;
    QString m_projectDbPath;
    int m_undoGestureDepth = 0;
    bool m_gestureSnapshotTaken = false;
};
