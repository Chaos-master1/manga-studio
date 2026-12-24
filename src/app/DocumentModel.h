#pragma once

#include <QColor>
#include <QDateTime>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>

#include "provider/ProviderTypes.h"

enum class StudioTool
{
    Select,
    Panel,
    Balloon,
    Text,
    Tone,
    Pencil,
    Ink,
    Eraser,
    Eyedropper,
    Fill,
    Gradient,
    Lasso,
    RectSelect
};

struct SpeechBalloonNode
{
    QString id;
    QString label;
    QString text;
    QRectF normalizedRect;
    QPointF tailAnchor;
    QString styleName;
    QString styleLibraryId;
    bool styleCustomized = false;
    qreal borderWidthOverride = -1.0;
    qreal cornerRadiusOverride = -1.0;
    int shapeOverride = -1;
    int tailPositionOverride = -1;
    qreal tailSizeOverride = -1.0;
    bool dashedOverride = false;
    bool dashedOverrideSet = false;
    QString fillColorOverride;
    QString borderColorOverride;
    QString textStyleLibraryId;
    bool textCustomized = false;
    QString textFontFamilyOverride;
    int textFontSizeOverride = -1;
    bool textBoldOverride = false;
    bool textBoldOverrideSet = false;
    bool textItalicOverride = false;
    bool textItalicOverrideSet = false;
    QString textColorOverride;
    qreal textLetterSpacingOverride = -999.0;
    bool rubyEnabled = false;
    QString rubyText;
    qreal textOutlineWidth = 0.0;
    QString textOutlineColor;
    bool autoFitText = false;
    bool verticalText = false;
};

struct SceneObjectNode
{
    QString id;
    QString label;
    QString category;
    QRectF normalizedRect;
    QString layerName;
    QString sourceName;
    int depth = 0;
    qreal rotation = 0.0;
    qreal scale = 1.0;
    qreal opacity = 1.0;
    QString materialAssetId;
    bool snappedToEdge = false;
};

struct StrokePoint
{
    QPointF position;
    qreal pressure = 1.0;

    StrokePoint() = default;
    StrokePoint(const QPointF &pos, qreal p) : position(pos), pressure(p) {}
};

struct StrokeNode
{
    QString id;
    QString tool = QStringLiteral("Pencil");
    QString layerName = QStringLiteral("Drawing");
    QColor color = QColor("#1a1410");
    qreal baseWidth = 2.0;
    qreal pressureCurve = 1.0; /* 1.0=linear, <1.0=soft start, >1.0=hard start */
    QList<StrokePoint> points;
    QRectF normalizedRect;
};

struct BrushPreset
{
    QString id;
    QString name;
    QString tool = QStringLiteral("Pencil");
    qreal baseWidth = 2.0;
    qreal minWidth = 0.5;
    qreal maxWidth = 8.0;
    qreal opacity = 1.0;
    qreal flow = 1.0;
    qreal smoothing = 0.0;
    qreal pressureCurve = 1.0; /* 1.0=linear, <1.0=soft start, >1.0=hard start */
    bool pressureSize = true;
    bool pressureOpacity = false;
    bool pressureFlow = false;
    QColor color = QColor("#1a1410");
};

enum class SelectionMode
{
    Rect,
    Lasso,
    MagicWand
};

struct SelectionState
{
    bool active = false;
    SelectionMode mode = SelectionMode::Rect;
    QList<QPointF> normalizedPath;
    QRectF normalizedRect;
    bool closed = false;
};

enum class FillMode
{
    Solid,
    Gradient,
    Pattern
};

struct FillConfig
{
    FillMode mode = FillMode::Solid;
    QColor color = QColor("#1a1410");
    qreal tolerance = 0.0;
    bool fillAllPanels = false;
};

enum class ReadingDirection
{
    Rtl = 0,
    Ltr = 1,
    VerticalScroll = 2
};

enum class PanelRenderState
{
    None = 0,
    Live = 1,
    Baked = 2
};

struct Panel3DBoneRotation
{
    QString boneName;
    qreal pitchDeg = 0.0;
    qreal yawDeg = 0.0;
    qreal rollDeg = 0.0;
};

struct Panel3DCharacter
{
    QString id;
    QString displayName;
    QString vrmFilePath; // Empty or "builtin://mannequin" uses built-in mannequin
    QString characterVersionTag;
    qreal posX = 0.0;
    qreal posY = 0.0;
    qreal posZ = 0.0;
    qreal yawDeg = 0.0;
    qreal scale = 1.0;
    QString posePreset = QStringLiteral("Neutral");
    QString handPoseLeft = QStringLiteral("Relaxed");
    QString handPoseRight = QStringLiteral("Relaxed");
    QList<Panel3DBoneRotation> boneRotations;
    QString expressionPreset = QStringLiteral("Neutral");
    qreal expressionWeight = 0.0;
    QString vrmaFilePath;
    qreal vrmaTimeSec = 0.0;
    QString crowCharPath;
    QString hairTintHex;
    qreal hairTintStrength = 0.0;
    QString clothTintHex;
    qreal clothTintStrength = 0.0;
    QString skinTintHex;
    qreal skinTintStrength = 0.0;
    qreal outlineWidthScale = 1.0;
};

struct Panel3DCamera
{
    QString preset = QStringLiteral("Bust");
    qreal yawDeg = 12.0;
    qreal pitchDeg = 4.0;
    qreal distance = 1.45;
    qreal fovDeg = 35.0;
    qreal targetOffsetX = 0.0;
    qreal targetOffsetY = 0.0;
    qreal targetOffsetZ = 0.0;
};

struct PanelLtSettings
{
    int styleMode = 0; // 0 = B&W Screentone, 1 = Greyscale, 2 = Webtoon Color
    qreal lightYawDeg = 38.0;
    qreal lightPitchDeg = 32.0;
    qreal lineThickness = 1.35;
    qreal depthEdgeThreshold = 0.018;
    qreal normalEdgeThreshold = 0.42;
    int toneBands = 3;
    qreal screentoneDensity = 0.55;
    qreal screentonePitchPx = 5.0;
    qreal screentoneAngleDeg = 45.0;
    bool invertHullOutline = true;
    bool rimWhiteKnockout = true;
    qreal depthFogStrength = 0.25;
    qreal crosshatchStrength = 0.35;
    bool shadowsEnabled = true;
    qreal foreshorteningStrength = 0.35;
    int speedlinesMode = 0; // 0=Off, 1=RadialFocus, 2=HorizontalMotion, 3=VerticalDrop
    qreal speedlinesStrength = 0.65;
    bool enableFaceSdf = true;
    bool enableHairAngelRing = true;
    int backdropMode = 0; // 0=PaperWhite, 1=MangaSky, 2=ShojoSakura, 3=NoirVignette, 4=CyberHorizon
};

struct PanelScene3D
{
    bool enabled = false;
    PanelRenderState renderState = PanelRenderState::None;
    bool bluePencilDraftMode = false;
    QList<Panel3DCharacter> characters;
    Panel3DCamera camera;
    PanelLtSettings lt;
    QString bakedInkBlobPath;
    QString bakedToneBlobPath;
    QString bakedCompositeBlobPath;
    QString bakedSceneHash;
    QString aiProvenanceTag; // Empty for 100% clean-room; populated when AI output is accepted
    bool windEnabled = false;
    qreal windStrength = 0.45;
    qreal windAzimuthDeg = 45.0;
    qreal windGustPhase = 0.0;
};

struct PanelNode
{
    QString id;
    QString label;
    QRectF normalizedRect;
    QString beat;
    QString camera;
    QString dialogue;
    QString finishHint;
    QString tonePreset = "None";
    QString toneStyleLibraryId;
    bool toneCustomized = false;
    qreal toneDensity = -1.0;
    qreal toneAngle = -1.0;
    qreal toneScale = -1.0;
    QString toneColor;
    QList<SpeechBalloonNode> balloons;
    QList<SceneObjectNode> objects;
    QList<StrokeNode> strokes;
    QString notes;
    QString compositionHint;
    PanelScene3D scene3d;
    QList<QPointF> polygonCorners; // Optional page-normalized vertices (>= 3) for slanted/polygonal panels
};

enum class PanelTemplateSource
{
    BuiltIn,
    User
};

struct PanelTemplatePanel
{
    QString id;
    QString label;
    QRectF normalizedRect;
    QString beat;
    QString camera;
    QString dialogue;
    QString finishHint;
};

struct PanelTemplate
{
    QString id;
    QString name;
    QString category;
    PanelTemplateSource source = PanelTemplateSource::BuiltIn;
    QStringList tags;
    qreal gutter = 0.02;
    QList<PanelTemplatePanel> panels;
    QDateTime createdAt;
};

enum class BalloonShape
{
    Rect = 0,
    Rounded = 1,
    Oval = 2,
    Cloud = 3,
    Jagged = 4,
    Whisper = 5,
    Burst = 6,
    Caption = 7,
    Spike = 8,
    Wavy = 9,
    Spiked = 10,
    Heart = 11
};

enum class BalloonTailPosition
{
    None = 0,
    Auto = 1,
    TopLeft = 2,
    TopRight = 3,
    BottomLeft = 4,
    BottomRight = 5,
    Left = 6,
    Right = 7,
    Top = 8,
    Bottom = 9
};

enum class BalloonStyleSource
{
    BuiltIn,
    User
};

struct BalloonStyle
{
    QString id;
    QString name;
    QString category;
    BalloonStyleSource source = BalloonStyleSource::BuiltIn;
    QStringList tags;
    BalloonShape shape = BalloonShape::Rounded;
    qreal borderWidth = 0.004;
    qreal cornerRadius = 0.02;
    BalloonTailPosition tailPosition = BalloonTailPosition::Auto;
    qreal tailSize = 0.08;
    bool dashed = false;
    QString fillColor = QStringLiteral("white");
    QString borderColor = QStringLiteral("black");
    QDateTime createdAt;
};

enum class ScreentonePattern
{
    Dots = 0,
    Hatch = 1,
    CrossHatch = 2,
    Noise = 3,
    Lines = 4,
    Bricks = 5,
    Stars = 6,
    Gradient = 7,
    Wave = 8,
    Mesh = 9,
    Lizard = 10,
    Stipple = 11,
    Zip = 12,
    Sunburst = 13,
    Sponge = 14
};

enum class ScreentoneStyleSource
{
    BuiltIn,
    User
};

struct ScreentoneStyle
{
    QString id;
    QString name;
    QString category;
    ScreentoneStyleSource source = ScreentoneStyleSource::BuiltIn;
    QStringList tags;
    ScreentonePattern pattern = ScreentonePattern::Dots;
    qreal density = 0.50;
    qreal angle = 45.0;
    qreal scale = 1.0;
    QString color = QStringLiteral("#1a1410");
    QDateTime createdAt;
};

enum class SfxShape
{
    ImpactBurst = 0,
    Slash = 1,
    Boom = 2,
    Sparkle = 3,
    Freeze = 4,
    Electric = 5,
    Star = 6,
    Flame = 7,
    Punch = 8,
    Shockwave = 9
};

enum class SfxStyleSource
{
    BuiltIn,
    User
};

struct SfxStyle
{
    QString id;
    QString name;
    QString category;
    SfxStyleSource source = SfxStyleSource::BuiltIn;
    QStringList tags;
    SfxShape shape = SfxShape::ImpactBurst;
    QString primaryColor = QStringLiteral("#ffe066");
    QString accentColor = QStringLiteral("#1a1410");
    qreal scale = 1.0;
    qreal rotation = 0.0;
    QDateTime createdAt;
};

enum class TextStyleSource
{
    BuiltIn,
    User
};

struct TextStyle
{
    QString id;
    QString name;
    QString category;
    TextStyleSource source = TextStyleSource::BuiltIn;
    QStringList tags;
    QString fontFamily = QStringLiteral("Segoe UI");
    int fontSize = 12;
    bool bold = false;
    bool italic = false;
    QString color = QStringLiteral("#1a1410");
    qreal letterSpacing = 0.0;
    QDateTime createdAt;
};

enum class LayerBlendMode
{
    Normal,
    Multiply,
    Screen,
    Overlay,
    Darken,
    Lighten,
    ColorDodge,
    ColorBurn,
    HardLight,
    SoftLight,
    Difference,
    Exclusion
};

struct LayerNode
{
    QString name;
    bool visible = true;
    qreal opacity = 1.0;
    LayerBlendMode blendMode = LayerBlendMode::Normal;
    bool locked = false;
    QString groupName;
    int sortOrder = 0;
};

struct PerspectiveRulerConfig
{
    bool enabled = false;
    int pointCount = 2; // 1, 2, or 3 vanishing points
    bool snapStrokes = true;
    qreal horizonY = 0.42;
    QPointF vp1 = QPointF(0.10, 0.42);
    QPointF vp2 = QPointF(0.90, 0.42);
    QPointF vp3 = QPointF(0.50, 1.38);
    int gridDensity = 12;
};

struct PageNode
{
    QString id;
    QString title;
    QString templateLabel;
    QString templateLibraryId;
    bool templateCustomized = false;
    QString notes;
    QList<PanelNode> panels;
    QList<LayerNode> layers;
    QList<StrokeNode> looseStrokes;
    QList<SpeechBalloonNode> looseBalloons;
    PerspectiveRulerConfig perspectiveRuler;
};

enum class CharacterApprovalState
{
    Concept,
    Draft,
    Approved,
    Locked
};

QString characterApprovalStateName(CharacterApprovalState state);
CharacterApprovalState characterApprovalStateFromName(const QString &name, CharacterApprovalState fallback = CharacterApprovalState::Concept);

struct CharacterLockRecord
{
    QString id;
    int version = 0;
    QDateTime approvedAt;
    QString approvedBy;
    QString lockNotes;
    QStringList linkedProviderArtifactIds;
};

struct CharacterVersion
{
    QString id;
    int version = 0;
    QString conceptText;
    QString structuredPromptText;
    QString negativePromptText;
    CharacterApprovalState approvalState = CharacterApprovalState::Concept;
    /* Opaque id into the provider's artifact store. The full ProviderArtifactRef
     * lives in the provider adapter layer, not in the document model. Adding
     * a new provider (or a new field on ProviderArtifactRef) does not require
     * a schema change to CharacterVersion — only the lookup-by-id path in
     * the provider adapter needs to be updated. */
    QString providerArtifactId;
    QDateTime createdAt;
    QString notes;
};

struct CharacterDefinition
{
    QString id;
    QString name;
    QString role;
    QString conceptText;
    QString structuredPromptText;
    QString negativePromptText;
    CharacterApprovalState approvalState = CharacterApprovalState::Concept;
    int currentVersion = 1;
    CharacterLockRecord lockRecord;
    QStringList referenceImageRefs;
    QStringList styleAnchors;
    QList<CharacterVersion> history;
    QDateTime createdAt;
    QDateTime updatedAt;
    QString source;
    QString tags;
    QString vrmFilePath;
};

using CharacterCard = CharacterDefinition;

enum class CastLibrarySource
{
    BuiltIn,
    User
};

struct CastLibraryEntry
{
    QString id;
    QString name;
    QString role;
    QString category;
    QString conceptText;
    QString structuredPromptText;
    QString negativePromptText;
    QStringList defaultReferenceImageHints;
    QStringList defaultStyleAnchors;
    QStringList tags;
    CastLibrarySource source = CastLibrarySource::BuiltIn;
    QDateTime createdAt;
};

struct MaterialCard
{
    QString id;
    QString name;
    QString category;
    QString source;
    QString sfxLibraryId;
    bool sfxCustomized = false;
    int sfxShapeOverride = -1;
    QString sfxPrimaryColorOverride;
    QString sfxAccentColorOverride;
    qreal sfxScaleOverride = -1.0;
    qreal sfxRotationOverride = -360.0;
    QDateTime createdAt;
};

struct MaterialAsset
{
    QString id;
    QString name;
    QString category;
    QString source;
    QString filePath;
    QStringList tags;
    qreal defaultScale = 1.0;
    qreal defaultRotation = 0.0;
    int defaultDepth = 0;
    QDateTime createdAt;
};

struct AssistJobCard
{
    QString name;
    QString state;
    QString summary;
};

enum class AssistJobState
{
    Draft,
    CreditReservePending,
    CreditReserved,
    DispatchPending,
    Dispatched,
    Running,
    ReconcilePending,
    Succeeded,
    Offered,
    Accepted,
    Rejected,
    Reverted,
    CancelRequested,
    Cancelled,
    FailedRetryable,
    FailedTerminal,
    RefundPending,
    Refunded
};

QString assistJobStateName(AssistJobState state);
AssistJobState assistJobStateFromName(const QString &name, AssistJobState fallback = AssistJobState::Draft);

struct CreditReservation
{
    QString id;
    QString jobId;
    int amountCents = 0;
    QString currency;
    QDateTime reservedAt;
    bool confirmed = false;
    bool refunded = false;
};

struct CreditTransaction
{
    QString id;
    QString reservationId;
    QString jobId;
    QString type;
    int amountCents = 0;
    QString currency;
    QDateTime createdAt;
    QString notes;
};

struct AssistJob
{
    QString id;
    QString name;
    QString taskType;
    QString summary;
    AssistJobState state = AssistJobState::Draft;
    int creditCostCents = 0;
    QString currency;
    QString idempotencyKey;
    provider::AssistRevision offeredRevision;
    QList<provider::AssistRevision> revisionHistory;
    CreditReservation reservation;
    QList<CreditTransaction> transactions;
    QDateTime createdAt;
    QDateTime updatedAt;
    int retryCount = 0;
    QString lastError;
};

struct SnapshotCard
{
    QString label;
    QString state;
    QString id;
    QString description;
    QDateTime createdAt;
    QString author;
    int pageCount = 0;
    qint64 fileSizeBytes = 0;
    QString checksum;
};

struct SnapshotManifest
{
    QString projectId;
    QString projectName;
    int version = 1;
    QList<SnapshotCard> snapshots;
    int maxRetained = 10;
    QDateTime lastPrunedAt;
};

struct StudioViewState
{
    bool showBleed = true;
    bool showSafe = true;
    bool showHeading = true;
    bool showRulers = true;
    bool showGuides = true;
    bool showPanelFrames = true;
    bool showDialogue = true;
    bool showTone = true;
    bool showCastLabels = true;
    bool showGrid = false;
    qreal gridSpacing = 0.05;
    bool snapToGrid = false;
    bool snapToPanels = true;
    bool snapToGuides = true;
    qreal canvasRotation = 0.0;
    bool canvasFlippedH = false;
    bool canvasFlippedV = false;
};

enum class ExportFormat
{
    Png,
    Pdf,
    Tiff,
    Psd
};

enum class ColorMode
{
    Rgb,
    Cmyk,
    Grayscale
};

struct ExportProfile
{
    QString id;
    QString name;
    ExportFormat format = ExportFormat::Png;
    ColorMode colorMode = ColorMode::Rgb;
    int dpi = 600;
    QString colorProfile;
    qreal trimMarginMm = 3.0;
    qreal bleedMarginMm = 5.0;
    qreal safeMarginMm = 5.0;
    bool exportAllPages = true;
    QList<int> selectedPageIndices;
    QString outputDirectory;
};

struct ExportPreflightResult
{
    bool passed = true;
    QStringList warnings;
    QStringList errors;
    int totalPages = 0;
    int panelsWithNoBeats = 0;
    int panelsWithEmptyDialogue = 0;
    int panelsWithNoObjects = 0;
    int balloonsWithEmptyText = 0;
    bool textNotBurned = false;
};

struct DocumentStats
{
    int totalPages = 0;
    int totalPanels = 0;
    int totalStrokes = 0;
    int totalBalloons = 0;
    int totalObjects = 0;
    int totalCharacters = 0;
    int totalMaterials = 0;
    int totalLayers = 0;
    int wordCount = 0;
};

struct StudioToolState
{
    QList<BrushPreset> brushPresets;
    int activeBrushPresetIndex = 0;
    FillConfig fillConfig;
    SelectionState selectionState;
    QList<QColor> recentColors;
};

struct StyleFormPack
{
    QString id = QStringLiteral("shonen-ink");
    QString name = QStringLiteral("Shonen Ink Classic");
    bool locked = false;
    int ltStyleMode = 0; // 0=B&W Screentone, 1=Greyscale, 2=WebtoonColor
    qreal lineThickness = 1.35;
    qreal screentoneDensity = 0.55;
    qreal screentonePitchPx = 5.0;
    qreal screentoneAngleDeg = 45.0;
    int toneBands = 3;
    bool enableFaceSdf = true;
    bool enableHairAngelRing = true;
    qreal crosshatchStrength = 0.35;
    QString defaultBalloonStyleId;
    QString defaultTextStyleId;
};

struct ProjectDocument
{
    QString title;
    QString lane;
    QString pageFormat;
    QString storyLogline;
    QList<PageNode> pages;
    QList<CharacterCard> cast;
    QList<MaterialCard> materials;
    QList<MaterialAsset> materialAssets;
    QList<AssistJobCard> assistQueue;
    QList<AssistJob> assistJobs;
    QList<SnapshotCard> snapshots;
    SnapshotManifest snapshotManifest;
    QList<QString> history;
    StudioViewState view;
    StudioToolState toolState;
    QList<ExportProfile> exportProfiles;
    ReadingDirection readingDirection = ReadingDirection::Rtl;
    StyleFormPack styleFormPack;
};

ProjectDocument makeDefaultProjectDocument();
ProjectDocument makeCrowStudioStarterDocument();
QString readingDirectionName(ReadingDirection dir);
ReadingDirection readingDirectionFromName(const QString &name, ReadingDirection fallback = ReadingDirection::Rtl);
QString panelRenderStateName(PanelRenderState state);
PanelRenderState panelRenderStateFromName(const QString &name, PanelRenderState fallback = PanelRenderState::None);
QString characterApprovalStateName(CharacterApprovalState state);
CharacterApprovalState characterApprovalStateFromName(const QString &name, CharacterApprovalState fallback);
QString assistJobStateName(AssistJobState state);
AssistJobState assistJobStateFromName(const QString &name, AssistJobState fallback);

/*
 * DocumentSnapshot — immutable deep copy of a ProjectDocument for thread-safe
 * background operations (e.g. export).  Captured on the main thread and passed
 * to a worker thread so the main thread can continue editing safely.
 */
struct DocumentSnapshot
{
    ProjectDocument document;

    explicit DocumentSnapshot(const ProjectDocument &source)
        : document(source)
    {
    }

    DocumentSnapshot() = default;
    DocumentSnapshot(const DocumentSnapshot &) = default;
    DocumentSnapshot &operator=(const DocumentSnapshot &) = default;
};
