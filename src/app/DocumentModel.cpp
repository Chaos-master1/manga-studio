#include "DocumentModel.h"

QString characterApprovalStateName(CharacterApprovalState state)
{
    switch (state) {
    case CharacterApprovalState::Concept:  return QStringLiteral("Concept");
    case CharacterApprovalState::Draft:    return QStringLiteral("Draft");
    case CharacterApprovalState::Approved: return QStringLiteral("Approved");
    case CharacterApprovalState::Locked:   return QStringLiteral("Locked");
    }
    return QStringLiteral("Concept");
}

CharacterApprovalState characterApprovalStateFromName(const QString &name, CharacterApprovalState fallback)
{
    const QString n = name.trimmed().toLower();
    if (n == "concept")  return CharacterApprovalState::Concept;
    if (n == "draft")    return CharacterApprovalState::Draft;
    if (n == "approved") return CharacterApprovalState::Approved;
    if (n == "locked")   return CharacterApprovalState::Locked;
    return fallback;
}

QString assistJobStateName(AssistJobState state)
{
    switch (state) {
    case AssistJobState::Draft:               return QStringLiteral("Draft");
    case AssistJobState::CreditReservePending: return QStringLiteral("CreditReservePending");
    case AssistJobState::CreditReserved:       return QStringLiteral("CreditReserved");
    case AssistJobState::DispatchPending:      return QStringLiteral("DispatchPending");
    case AssistJobState::Dispatched:           return QStringLiteral("Dispatched");
    case AssistJobState::Running:             return QStringLiteral("Running");
    case AssistJobState::ReconcilePending:    return QStringLiteral("ReconcilePending");
    case AssistJobState::Succeeded:           return QStringLiteral("Succeeded");
    case AssistJobState::Offered:             return QStringLiteral("Offered");
    case AssistJobState::Accepted:            return QStringLiteral("Accepted");
    case AssistJobState::Rejected:            return QStringLiteral("Rejected");
    case AssistJobState::Reverted:            return QStringLiteral("Reverted");
    case AssistJobState::CancelRequested:     return QStringLiteral("CancelRequested");
    case AssistJobState::Cancelled:           return QStringLiteral("Cancelled");
    case AssistJobState::FailedRetryable:     return QStringLiteral("FailedRetryable");
    case AssistJobState::FailedTerminal:      return QStringLiteral("FailedTerminal");
    case AssistJobState::RefundPending:       return QStringLiteral("RefundPending");
    case AssistJobState::Refunded:            return QStringLiteral("Refunded");
    }
    return QStringLiteral("Draft");
}

AssistJobState assistJobStateFromName(const QString &name, AssistJobState fallback)
{
    const QString n = name.trimmed().toLower();
    if (n == "draft")                return AssistJobState::Draft;
    if (n == "creditreservepending") return AssistJobState::CreditReservePending;
    if (n == "creditreserved")       return AssistJobState::CreditReserved;
    if (n == "dispatchpending")      return AssistJobState::DispatchPending;
    if (n == "dispatched")           return AssistJobState::Dispatched;
    if (n == "running")              return AssistJobState::Running;
    if (n == "reconcilepending")     return AssistJobState::ReconcilePending;
    if (n == "succeeded")            return AssistJobState::Succeeded;
    if (n == "offered")              return AssistJobState::Offered;
    if (n == "accepted")             return AssistJobState::Accepted;
    if (n == "rejected")             return AssistJobState::Rejected;
    if (n == "reverted")             return AssistJobState::Reverted;
    if (n == "cancelrequested")      return AssistJobState::CancelRequested;
    if (n == "cancelled")            return AssistJobState::Cancelled;
    if (n == "failedretryable")      return AssistJobState::FailedRetryable;
    if (n == "failedterminal")       return AssistJobState::FailedTerminal;
    if (n == "refundpending")        return AssistJobState::RefundPending;
    if (n == "refunded")             return AssistJobState::Refunded;
    return fallback;
}

QString layerBlendModeName(LayerBlendMode mode)
{
    switch (mode) {
    case LayerBlendMode::Normal:     return QStringLiteral("Normal");
    case LayerBlendMode::Multiply:   return QStringLiteral("Multiply");
    case LayerBlendMode::Screen:     return QStringLiteral("Screen");
    case LayerBlendMode::Overlay:    return QStringLiteral("Overlay");
    case LayerBlendMode::Darken:     return QStringLiteral("Darken");
    case LayerBlendMode::Lighten:    return QStringLiteral("Lighten");
    case LayerBlendMode::ColorDodge: return QStringLiteral("ColorDodge");
    case LayerBlendMode::ColorBurn:  return QStringLiteral("ColorBurn");
    case LayerBlendMode::HardLight:  return QStringLiteral("HardLight");
    case LayerBlendMode::SoftLight:  return QStringLiteral("SoftLight");
    case LayerBlendMode::Difference: return QStringLiteral("Difference");
    case LayerBlendMode::Exclusion:  return QStringLiteral("Exclusion");
    }
    return QStringLiteral("Normal");
}

LayerBlendMode layerBlendModeFromName(const QString &name, LayerBlendMode fallback)
{
    const QString n = name.trimmed().toLower().remove(QLatin1Char(' '));
    if (n == QLatin1String("normal"))     return LayerBlendMode::Normal;
    if (n == QLatin1String("multiply"))   return LayerBlendMode::Multiply;
    if (n == QLatin1String("screen"))     return LayerBlendMode::Screen;
    if (n == QLatin1String("overlay"))    return LayerBlendMode::Overlay;
    if (n == QLatin1String("darken"))     return LayerBlendMode::Darken;
    if (n == QLatin1String("lighten"))    return LayerBlendMode::Lighten;
    if (n == QLatin1String("colordodge")) return LayerBlendMode::ColorDodge;
    if (n == QLatin1String("colorburn"))  return LayerBlendMode::ColorBurn;
    if (n == QLatin1String("hardlight"))  return LayerBlendMode::HardLight;
    if (n == QLatin1String("softlight"))  return LayerBlendMode::SoftLight;
    if (n == QLatin1String("difference")) return LayerBlendMode::Difference;
    if (n == QLatin1String("exclusion"))  return LayerBlendMode::Exclusion;
    return fallback;
}

ProjectDocument makeDefaultProjectDocument()
{
    ProjectDocument document;
    document.title = "Untitled Story";
    document.lane = "Cinematic seinen";
    document.pageFormat = "Black-and-white print page";
    document.storyLogline = "A suspended swordsman returns to a rain-soaked school district to settle one unfinished vow.";

    PageNode pageOne;
    pageOne.id = "page-1";
    pageOne.title = "Page 1";
    pageOne.templateLabel = "Cinematic focus";
    pageOne.notes = "Open on weather, silhouette, and tension before the first line lands.";
    pageOne.panels = {
        {"panel-1", "Panel 1", QRectF(0.07, 0.05, 0.33, 0.27), "Establish the rain and school facade.", "Wide establishing shot", "No dialogue. Let the weather breathe.", "Keep blacks heavy around windows and rooftops."},
        {"panel-2", "Panel 2", QRectF(0.46, 0.05, 0.40, 0.27), "Reveal the locked lead entering frame.", "Medium silhouette", "SFX: tap tap", "Preserve the face shadow until page two."},
        {"panel-3", "Panel 3", QRectF(0.07, 0.39, 0.74, 0.27), "Show the corridor perspective and target classroom.", "Long corridor push", "Caption: One last promise.", "Use tone falloff to pull depth down the hallway."},
        {"panel-4", "Panel 4", QRectF(0.07, 0.73, 0.29, 0.16), "Hand reaches for the classroom handle.", "Insert close-up", "SFX: click", "Metal highlight should stay controlled, not glossy."},
        {"panel-5", "Panel 5", QRectF(0.48, 0.73, 0.36, 0.16), "Eyes finally catch light before entry.", "Tight face crop", "Lead: I made it back.", "Naturalize the neck angle before final polish."}
    };
    pageOne.layers = {
        {"Guides", true},
        {"Panel frames", true},
        {"Characters", true},
        {"Dialogue", true},
        {"Tone", true},
        {"Effects", true},
        {"Drawing", true}
    };
    pageOne.panels[0].objects = {
        {"object-1", "School facade", "Background", QRectF(0.10, 0.11, 0.25, 0.12), "Tone", "School hallway background"}
    };
    pageOne.panels[0].tonePreset = "Light dots";
    pageOne.panels[2].tonePreset = "Shadow hatch";
    pageOne.panels[3].tonePreset = "Dense dots";
    pageOne.panels[2].objects = {
        {"object-1", "Hallway perspective", "Background", QRectF(0.14, 0.44, 0.48, 0.15), "Tone", "School hallway background"}
    };
    pageOne.panels[1].balloons = {
        {"balloon-1", "Balloon 1", "SFX: tap tap", QRectF(0.54, 0.08, 0.16, 0.09), QPointF(0.62, 0.22), "SFX whisper"}
    };
    pageOne.panels[4].balloons = {
        {"balloon-1", "Balloon 1", "I made it back.", QRectF(0.54, 0.75, 0.18, 0.10), QPointF(0.62, 0.84), "Dialogue oval"}
    };

    PageNode pageTwo;
    pageTwo.id = "page-2";
    pageTwo.title = "Page 2";
    pageTwo.templateLabel = "Action stack";
    pageTwo.notes = "Keep the confrontation tighter and let the pose bank drive the beat clarity.";
    pageTwo.panels = {
        {"panel-1", "Panel 1", QRectF(0.08, 0.06, 0.77, 0.20), "Classroom reveal.", "Wide interior", "No dialogue.", "Hold the desks in flat grayscale for now."},
        {"panel-2", "Panel 2", QRectF(0.08, 0.33, 0.33, 0.21), "Secondary character reacts.", "Reaction close-up", "Who are you?", "Use a balloon tail from upper left."},
        {"panel-3", "Panel 3", QRectF(0.50, 0.33, 0.35, 0.21), "Lead drops the wet sword bag.", "Medium action", "SFX: thud", "Add splash droplets from the prop library."},
        {"panel-4", "Panel 4", QRectF(0.08, 0.63, 0.77, 0.22), "First stare-down across desks.", "Symmetric two-shot", "Lead: Someone who kept count.", "Keep the horizon level and calm."}
    };
    pageTwo.layers = {
        {"Guides", true},
        {"Panel frames", true},
        {"Characters", true},
        {"Dialogue", true},
        {"Tone", true},
        {"Effects", false},
        {"Drawing", true}
    };
    pageTwo.panels[0].objects = {
        {"object-1", "Desk cluster", "Background module", QRectF(0.19, 0.12, 0.36, 0.09), "Tone", "Classroom desk cluster"}
    };
    pageTwo.panels[0].tonePreset = "Light dots";
    pageTwo.panels[2].tonePreset = "Dense dots";
    pageTwo.panels[3].tonePreset = "Shadow hatch";
    pageTwo.panels[2].objects = {
        {"object-1", "Sword carry bag", "Prop", QRectF(0.57, 0.39, 0.12, 0.09), "Characters", "Sword carry bag"},
        {"object-2", "Rain splash", "Effect", QRectF(0.67, 0.45, 0.09, 0.06), "Effects", "Rain streak overlay"}
    };
    pageTwo.panels[1].balloons = {
        {"balloon-1", "Balloon 1", "Who are you?", QRectF(0.12, 0.36, 0.18, 0.10), QPointF(0.23, 0.49), "Dialogue oval"}
    };
    pageTwo.panels[3].balloons = {
        {"balloon-1", "Balloon 1", "Someone who kept count.", QRectF(0.18, 0.66, 0.24, 0.11), QPointF(0.31, 0.80), "Dialogue oval"}
    };

    document.pages = {pageOne, pageTwo};
    document.cast = {
        {"char-lead-001", "Main Character", "Lead", "A suspended swordsman returning to settle a vow.", "manga lead, male, late teens, long coat, school uniform, wet hair, neutral expression", "low quality, deformed hands, extra fingers, blurry face", CharacterApprovalState::Locked, 1, {}, {}, {}, {}, QDateTime::currentDateTime(), QDateTime::currentDateTime(), "Official library", "lead, swordsman, school"},
        {"char-side-001", "Side Character", "Witness", "The class witness who finally speaks up.", "manga side, female, mid teens, school uniform, surprised expression", "low quality, extra limbs, blurry", CharacterApprovalState::Draft, 1, {}, {}, {}, {}, QDateTime::currentDateTime(), QDateTime::currentDateTime(), "Official library", "side, witness, student"},
        {"char-extra-001", "Hallway Extra", "Background extra", "Silent hallway extra with umbrella.", "manga extra, neutral, school uniform, holding umbrella", "low quality, distorted", CharacterApprovalState::Concept, 1, {}, {}, {}, {}, QDateTime::currentDateTime(), QDateTime::currentDateTime(), "Official library", "extra, background"}
    };
    document.materials = {
        {"mat-bg-hallway", "School hallway background", "Background", "Official library"},
        {"mat-fx-rain", "Rain streak overlay", "Effect", "Official library"},
        {"mat-prop-swordbag", "Sword carry bag", "Prop", "Generated and approved"},
        {"mat-mod-desks", "Classroom desk cluster", "Background module", "Official library"},
        {"mat-bal-whisper", "Oval whisper balloon", "Balloon preset", "Official library"},
        {"mat-bal-vertical", "Vertical dialogue balloon", "Balloon preset", "Official library"},
        {"mat-bal-narration", "Narration box", "Balloon preset", "Official library"},
        {"mat-sfx-impact", "Impact SFX burst", "SFX preset", "Official library"},
        {"mat-tpl-grid", "Standard grid", "Panel template", "Official library"},
        {"mat-tpl-focus", "Cinematic focus", "Panel template", "Official library"},
        {"mat-tpl-action", "Action stack", "Panel template", "Official library"}
    };
    document.assistQueue = {
        {"Naturalize pose - Panel 5", "Ready to run", "Fix shoulder tension after the face crop is approved."},
        {"Generate rain splash inserts", "Waiting", "Create small reusable droplets for page two floor beats."}
    };
    document.snapshots = {
        {"Autosave 00: Page shell", "Latest autosave"},
        {"Named snapshot: Corridor lighting", "Pinned reference"}
    };
    document.history = {
        "Project bootstrapped into native studio shell",
        "Page 1 and Page 2 templates loaded",
        "Lead character lock carried into cast shelf"
    };

    document.toolState.brushPresets = {
        {"brush-pencil", "Pencil", "Pencil", 1.5, 0.3, 4.0, 0.8, 1.0, 0.0, 1.0, true, false, false, QColor("#1a1410"), 0.0, 0.35},
        {"brush-ink", "Ink", "Ink", 2.5, 0.5, 8.0, 1.0, 1.0, 0.2, 1.5, true, false, false, QColor("#1a1410"), 0.0, 0.08},
        {"brush-eraser", "Eraser", "Eraser", 5.0, 1.0, 15.0, 1.0, 1.0, 0.0, 0.8, false, false, false, QColor("#ffffff"), 0.0, 0.0},
        {"brush-marker", "Marker", "Pencil", 4.0, 1.0, 10.0, 0.7, 0.8, 0.1, 0.7, true, true, false, QColor("#1a1410"), 0.0, 0.18},
        {"brush-soft", "Soft Brush", "Pencil", 8.0, 2.0, 20.0, 0.4, 0.5, 0.3, 0.5, true, true, true, QColor("#1a1410"), 0.0, 0.22},
        {"brush-detail", "Maru Pen", "Ink", 1.2, 0.25, 4.5, 1.0, 1.0, 0.25, 1.65, true, false, false, QColor("#111318"), 0.0, 0.04},
        {"organic_sumie", "Organic Dry Brush (Sumi-e)", "Ink", 6.0, 1.5, 16.0, 0.92, 0.85, 0.15, 1.25, true, true, false, QColor("#0d0d0f"), 0.0, 0.45},
        {"mypaint_gpen_ink", "MyPaint G-Pen", "Ink", 2.8, 0.4, 12.0, 1.0, 1.0, 0.22, 1.45, true, false, false, QColor("#0d0d10"), 0.0, 0.05},
        {"mypaint_sumie_bristle", "MyPaint Sumi-e Bristle", "Ink", 8.0, 1.5, 24.0, 0.92, 0.90, 0.18, 1.25, true, true, false, QColor("#101014"), 0.0, 0.35},
        {"mypaint_charcoal_sketch", "MyPaint Charcoal", "Pencil", 5.5, 1.2, 18.0, 0.65, 0.80, 0.10, 1.05, true, true, false, QColor("#2a2e38"), 0.0, 0.50},
        {"mypaint_watercolor_wash", "MyPaint Watercolor Wash", "Pencil", 14.0, 3.0, 40.0, 0.48, 0.65, 0.25, 0.85, true, true, true, QColor("#36609e"), 0.0, 0.15},
        {"mypaint_soft_airbrush", "MyPaint Soft Airbrush", "Pencil", 18.0, 4.0, 50.0, 0.35, 0.50, 0.25, 0.70, true, true, true, QColor("#1a1410"), 0.0, 0.05},
        {"mypaint_smudge_blender", "MyPaint Smudge Blender", "Pencil", 12.0, 2.5, 36.0, 0.90, 0.85, 0.20, 0.90, true, false, true, QColor("#1a1410"), 0.0, 0.05}
    };
    document.toolState.activeBrushPresetIndex = 1;

    document.exportProfiles = {
        {"export-web", "Web PNG", ExportFormat::Png, ColorMode::Rgb, 150, QString(), 0.0, 0.0, 0.0, true, {}, QString()},
        {"export-print", "Print PNG", ExportFormat::Png, ColorMode::Rgb, 600, QString(), 3.0, 5.0, 5.0, true, {}, QString()},
        {"export-pdf", "PDF Print", ExportFormat::Pdf, ColorMode::Rgb, 600, QString(), 3.0, 5.0, 5.0, true, {}, QString()},
        {"export-cmyk", "CMYK TIFF", ExportFormat::Tiff, ColorMode::Cmyk, 600, QString(), 3.0, 5.0, 5.0, true, {}, QString()},
        {"export-gray", "Grayscale TIFF", ExportFormat::Tiff, ColorMode::Grayscale, 600, QString(), 3.0, 5.0, 5.0, true, {}, QString()}
    };

    return document;
}

QString readingDirectionName(ReadingDirection dir)
{
    switch (dir) {
    case ReadingDirection::Rtl:            return QStringLiteral("RTL");
    case ReadingDirection::Ltr:            return QStringLiteral("LTR");
    case ReadingDirection::VerticalScroll: return QStringLiteral("VerticalScroll");
    }
    return QStringLiteral("RTL");
}

ReadingDirection readingDirectionFromName(const QString &name, ReadingDirection fallback)
{
    const QString n = name.trimmed().toLower();
    if (n == QLatin1String("rtl")) return ReadingDirection::Rtl;
    if (n == QLatin1String("ltr")) return ReadingDirection::Ltr;
    if (n == QLatin1String("verticalscroll") || n == QLatin1String("webtoon")) return ReadingDirection::VerticalScroll;
    return fallback;
}

QString panelRenderStateName(PanelRenderState state)
{
    switch (state) {
    case PanelRenderState::None:  return QStringLiteral("None");
    case PanelRenderState::Live:  return QStringLiteral("Live");
    case PanelRenderState::Baked: return QStringLiteral("Baked");
    }
    return QStringLiteral("None");
}

PanelRenderState panelRenderStateFromName(const QString &name, PanelRenderState fallback)
{
    const QString n = name.trimmed().toLower();
    if (n == QLatin1String("none"))  return PanelRenderState::None;
    if (n == QLatin1String("live"))  return PanelRenderState::Live;
    if (n == QLatin1String("baked")) return PanelRenderState::Baked;
    return fallback;
}

ProjectDocument makeCrowStudioStarterDocument()
{
    ProjectDocument doc = makeDefaultProjectDocument();
    doc.title = QStringLiteral("Crow Studio - 3D Manga Starter");
    doc.readingDirection = ReadingDirection::Rtl;

    PageNode starterPage;
    starterPage.id = QStringLiteral("page-1");
    starterPage.title = QStringLiteral("Page 1 (3D LT Starter)");
    starterPage.templateLabel = QStringLiteral("Crow 3-Panel Action");
    starterPage.notes = QStringLiteral("Interactive First-60-Seconds demo: click any panel to orbit 3D camera, switch poses, or toggle B&W Screentone / Greyscale / Webtoon Color.");
    starterPage.layers = {
        {QStringLiteral("Guides"), true},
        {QStringLiteral("Panel frames"), true},
        {QStringLiteral("Characters"), true},
        {QStringLiteral("Dialogue"), true},
        {QStringLiteral("Tone"), true},
        {QStringLiteral("Effects"), true},
        {QStringLiteral("Drawing"), true}
    };

    auto makeMannequinChar = [](const QString &id, const QString &name, const QString &pose) {
        Panel3DCharacter ch;
        ch.id = id;
        ch.displayName = name;
        ch.vrmFilePath = QStringLiteral("builtin://anime/shonen_hero");
        ch.posePreset = pose;
        ch.scale = 1.0;
        return ch;
    };

    PanelNode p1;
    p1.id = QStringLiteral("panel-1");
    p1.label = QStringLiteral("Panel 1");
    p1.normalizedRect = QRectF(0.08, 0.06, 0.84, 0.27);
    p1.beat = QStringLiteral("Hero arrives cleanly posed on rooftop in B&W Screentone.");
    p1.camera = QStringLiteral("Bust");
    p1.dialogue = QStringLiteral("Same character. Panel 1 or Panel 300.");
    p1.finishHint = QStringLiteral("Orbit camera or load your own .vrm in the 3D Stage Dock.");
    p1.scene3d.enabled = true;
    p1.scene3d.renderState = PanelRenderState::Live;
    p1.scene3d.characters.append(makeMannequinChar(QStringLiteral("char-lead-001"), QStringLiteral("Studio Lead"), QStringLiteral("Hero Confident")));
    Panel3DCharacter fenceProp;
    fenceProp.id = QStringLiteral("prop-roof");
    fenceProp.displayName = QStringLiteral("Rooftop Wire Fence");
    fenceProp.vrmFilePath = QStringLiteral("builtin://prop/rooftop_fence");
    fenceProp.posZ = -0.65;
    p1.scene3d.characters.append(fenceProp);
    p1.scene3d.camera.preset = QStringLiteral("Bust");
    p1.scene3d.camera.yawDeg = 18.0;
    p1.scene3d.camera.pitchDeg = 4.0;
    p1.scene3d.camera.distance = 1.15;
    p1.scene3d.lt.styleMode = 0; // B&W Screentone
    p1.scene3d.lt.backdropMode = 1; // Manga Sky halftone sunset behind rooftop hero
    p1.scene3d.lt.screentonePitchPx = 3.2;
    p1.scene3d.lt.screentoneDensity = 0.65;
    p1.scene3d.lt.betaNuriThreshold = 0.24;
    p1.scene3d.lt.ssaa2x = true;
    p1.scene3d.lt.enableStudioAo = true;
    p1.scene3d.lt.enableAnimeNprV5 = true;
    p1.scene3d.lt.enableDualQuatSkinning = true;
    p1.scene3d.lt.inkWeightModulation = 0.70;
    SpeechBalloonNode b1{QStringLiteral("balloon-1"), QStringLiteral("Balloon 1"), QStringLiteral("Same 3D cast.\nZero drift!"), QRectF(0.095, 0.070, 0.255, 0.145), QPointF(0.385, 0.150), QStringLiteral("Dialogue oval")};
    b1.rubyEnabled = true;
    b1.rubyText = QStringLiteral("Kyokko / Studio");
    p1.balloons = { b1 };

    PanelNode p2;
    p2.id = QStringLiteral("panel-2");
    p2.label = QStringLiteral("Panel 2");
    p2.normalizedRect = QRectF(0.08, 0.36, 0.415, 0.56);
    p2.polygonCorners = {QPointF(0.08, 0.36), QPointF(0.495, 0.36), QPointF(0.455, 0.92), QPointF(0.08, 0.92)};
    p2.beat = QStringLiteral("Katana Draw action cut with low camera angle & focus lines.");
    p2.camera = QStringLiteral("Hero Low-Angle");
    p2.dialogue = QStringLiteral("Next move!");
    p2.finishHint = QStringLiteral("Try Blue Pencil Draft mode to hand-ink over 3D!");
    p2.scene3d.enabled = true;
    p2.scene3d.renderState = PanelRenderState::Live;
    Panel3DCharacter c2 = makeMannequinChar(QStringLiteral("char-lead-001"), QStringLiteral("Studio Lead"), QStringLiteral("Katana Draw"));
    c2.handPoseRight = QStringLiteral("Sword Grip");
    p2.scene3d.characters.append(c2);
    StagePropItem katanaProp;
    katanaProp.id = QStringLiteral("prop-katana");
    katanaProp.propKey = QStringLiteral("katana");
    katanaProp.characterId = QStringLiteral("char-lead-001");
    katanaProp.socketBone = QStringLiteral("rightHand");
    katanaProp.gripOffset = QVector3D(0.0f, 0.02f, 0.0f);
    p2.scene3d.props.append(katanaProp);
    p2.scene3d.camera.preset = QStringLiteral("Hero Low-Angle");
    p2.scene3d.camera.yawDeg = -28.0;
    p2.scene3d.camera.pitchDeg = -8.0;
    p2.scene3d.camera.distance = 2.25;
    p2.scene3d.camera.targetOffsetY = 0.06;
    p2.scene3d.lt.styleMode = 0; // B&W Screentone
    p2.scene3d.lt.screentonePitchPx = 3.2;
    p2.scene3d.lt.screentoneDensity = 0.65;
    p2.scene3d.lt.betaNuriThreshold = 0.24;
    p2.scene3d.lt.speedlinesMode = 1; // Radial Focus
    p2.scene3d.lt.speedlinesStrength = 0.45;
    p2.scene3d.lt.ssaa2x = true;
    p2.scene3d.lt.enableStudioAo = true;
    p2.scene3d.lt.enableAnimeNprV5 = true;
    p2.scene3d.lt.enableDualQuatSkinning = true;
    p2.scene3d.lt.inkWeightModulation = 0.70;
    p2.balloons = {
        {QStringLiteral("balloon-1"), QStringLiteral("Balloon 1"), QStringLiteral("LIVE 3D!"), QRectF(0.095, 0.375, 0.165, 0.105), QPointF(0.245, 0.455), QStringLiteral("SFX burst")}
    };
    {
        SceneObjectNode sfx;
        sfx.id = QStringLiteral("sfx-shing");
        sfx.label = QStringLiteral("SHING!!");
        sfx.category = QStringLiteral("SFX");
        sfx.normalizedRect = QRectF(0.11, 0.74, 0.32, 0.14);
        sfx.layerName = QStringLiteral("Effects");
        sfx.sourceName = QStringLiteral("SHING!! (Sword Gleam)");
        p2.objects.append(sfx);
    }

    PanelNode p3;
    p3.id = QStringLiteral("panel-3");
    p3.label = QStringLiteral("Panel 3");
    p3.normalizedRect = QRectF(0.475, 0.36, 0.445, 0.56);
    p3.polygonCorners = {QPointF(0.515, 0.36), QPointF(0.92, 0.36), QPointF(0.92, 0.92), QPointF(0.475, 0.92)};
    p3.beat = QStringLiteral("Reaction guard in Webtoon Color mode.");
    p3.camera = QStringLiteral("Three-Quarter");
    p3.dialogue = QStringLiteral("Ready for export.");
    p3.finishHint = QStringLiteral("Switch between Screentone, Greyscale, and Webtoon Color anytime.");
    p3.scene3d.enabled = true;
    p3.scene3d.renderState = PanelRenderState::Live;
    Panel3DCharacter c3;
    c3.id = QStringLiteral("char-side-001");
    c3.displayName = QStringLiteral("Studio Witness");
    c3.vrmFilePath = QStringLiteral("builtin://anime/shojo_lead");
    c3.posePreset = QStringLiteral("Victory Peace");
    c3.scale = 1.0;
    c3.posX = -0.22;
    p3.scene3d.characters.append(c3);
    p3.scene3d.camera.preset = QStringLiteral("Three-Quarter");
    p3.scene3d.camera.yawDeg = 24.0;
    p3.scene3d.camera.pitchDeg = 6.0;
    p3.scene3d.camera.distance = 2.05;
    p3.scene3d.lt.styleMode = 0; // Unified B&W Screentone on Page 1 (Page 2 showcases Greyscale + Webtoon Color)
    p3.scene3d.lt.backdropMode = 1;
    p3.scene3d.lt.screentonePitchPx = 3.2;
    p3.scene3d.lt.screentoneDensity = 0.65;
    p3.scene3d.lt.betaNuriThreshold = 0.24;
    p3.scene3d.lt.ssaa2x = true;
    p3.scene3d.lt.enableStudioAo = true;
    p3.scene3d.lt.enableAnimeNprV5 = true;
    p3.scene3d.lt.enableDualQuatSkinning = true;
    p3.scene3d.lt.inkWeightModulation = 0.70;
    p3.balloons = {
        {QStringLiteral("balloon-1"), QStringLiteral("Balloon 1"), QStringLiteral("Print & Webtoon\nfrom one model."), QRectF(0.640, 0.372, 0.270, 0.140), QPointF(0.635, 0.495), QStringLiteral("Dialogue oval")}
    };

    starterPage.panels = {p1, p2, p3};

    /* Page 2: Shrine Torii Gate showdown for 2-Page Spread & Storyboard Wall */
    PageNode pageTwo;
    pageTwo.id = QStringLiteral("page-2");
    pageTwo.title = QStringLiteral("Page 2 (Torii Showdown)");
    pageTwo.templateLabel = QStringLiteral("Two-Up Action");
    pageTwo.notes = QStringLiteral("Staged with builtin://prop/torii_gate for instant 2-Page Spread & 800px Webtoon preview.");
    pageTwo.layers = starterPage.layers;

    PanelNode p2a;
    p2a.id = QStringLiteral("p2-panel-1");
    p2a.label = QStringLiteral("Panel 1");
    p2a.normalizedRect = QRectF(0.08, 0.06, 0.84, 0.44);
    p2a.beat = QStringLiteral("Standoff beneath the Shrine Torii Gate.");
    p2a.camera = QStringLiteral("Wide Establishing");
    p2a.scene3d.enabled = true;
    p2a.scene3d.renderState = PanelRenderState::Live;
    Panel3DCharacter roninChar;
    roninChar.id = QStringLiteral("char-ronin-001");
    roninChar.displayName = QStringLiteral("Ronin");
    roninChar.vrmFilePath = QStringLiteral("builtin://anime/ronin");
    roninChar.posePreset = QStringLiteral("Katana Draw");
    roninChar.handPoseRight = QStringLiteral("Sword Grip");
    roninChar.yawDeg = 18.0;
    roninChar.scale = 1.0;
    p2a.scene3d.characters.append(roninChar);
    StagePropItem roninKatana;
    roninKatana.id = QStringLiteral("prop-ronin-katana");
    roninKatana.propKey = QStringLiteral("katana");
    roninKatana.characterId = QStringLiteral("char-ronin-001");
    roninKatana.socketBone = QStringLiteral("rightHand");
    roninKatana.gripOffset = QVector3D(0.0f, 0.02f, 0.0f);
    StagePropItem toriiProp;
    toriiProp.id = QStringLiteral("prop-torii");
    toriiProp.propKey = QStringLiteral("torii_gate");
    toriiProp.socketBone = QStringLiteral("floor");
    toriiProp.worldPos = QVector3D(0.0f, 0.0f, -0.95f);
    p2a.scene3d.props = {roninKatana, toriiProp};
    p2a.scene3d.camera.preset = QStringLiteral("Wide Establishing");
    p2a.scene3d.camera.yawDeg = 16.0;
    p2a.scene3d.camera.pitchDeg = 5.0;
    p2a.scene3d.camera.distance = 2.65;
    p2a.scene3d.lt.styleMode = 1; // Greyscale Manga Wash
    p2a.scene3d.lt.backdropMode = 1; // Dusk wash behind Torii Gate
    p2a.scene3d.lt.screentonePitchPx = 3.2;
    p2a.scene3d.lt.screentoneDensity = 0.65;
    p2a.scene3d.lt.betaNuriThreshold = 0.24;
    p2a.scene3d.lt.ssaa2x = true;
    p2a.scene3d.lt.enableStudioAo = true;
    p2a.scene3d.lt.enableAnimeNprV5 = true;
    p2a.scene3d.lt.enableDualQuatSkinning = true;
    p2a.scene3d.lt.inkWeightModulation = 0.70;
    p2a.balloons = {
        {QStringLiteral("balloon-1"), QStringLiteral("Balloon 1"), QStringLiteral("Step across the gate\nand show me."), QRectF(0.11, 0.09, 0.25, 0.14), QPointF(0.41, 0.22), QStringLiteral("Dialogue oval")}
    };

    PanelNode p2b;
    p2b.id = QStringLiteral("p2-panel-2");
    p2b.label = QStringLiteral("Panel 2");
    p2b.normalizedRect = QRectF(0.08, 0.53, 0.84, 0.40);
    p2b.beat = QStringLiteral("Crisp pointing declaration.");
    p2b.camera = QStringLiteral("Close-Up");
    p2b.scene3d.enabled = true;
    p2b.scene3d.renderState = PanelRenderState::Live;
    Panel3DCharacter p2bHero = makeMannequinChar(QStringLiteral("char-lead-001"), QStringLiteral("Studio Lead"), QStringLiteral("Pointing Accuse"));
    p2bHero.expressionPreset = QStringLiteral("angry");
    p2bHero.expressionWeight = 0.85;
    p2b.scene3d.characters.append(p2bHero);
    p2b.scene3d.camera.preset = QStringLiteral("Close-Up");
    p2b.scene3d.camera.yawDeg = -16.0;
    p2b.scene3d.camera.pitchDeg = 3.0;
    p2b.scene3d.camera.distance = 1.05;
    p2b.scene3d.lt.styleMode = 2; // Webtoon Color
    p2b.scene3d.lt.backdropMode = 4; // Cyber Horizon
    p2b.scene3d.lt.screentonePitchPx = 3.2;
    p2b.scene3d.lt.betaNuriThreshold = 0.24;
    p2b.scene3d.lt.ssaa2x = true;
    p2b.scene3d.lt.enableStudioAo = true;
    p2b.scene3d.lt.enableAnimeNprV5 = true;
    p2b.scene3d.lt.enableDualQuatSkinning = true;
    p2b.scene3d.lt.inkWeightModulation = 0.70;
    {
        SceneObjectNode sfx;
        sfx.id = QStringLiteral("sfx-doom");
        sfx.label = QStringLiteral("DOOM!!");
        sfx.category = QStringLiteral("SFX");
        sfx.normalizedRect = QRectF(0.62, 0.56, 0.26, 0.16);
        sfx.layerName = QStringLiteral("Effects");
        sfx.sourceName = QStringLiteral("DOOM!! (Gogogo)");
        p2b.objects.append(sfx);
    }

    pageTwo.panels = {p2a, p2b};

    doc.pages = {starterPage, pageTwo};
    if (!doc.cast.isEmpty()) {
        doc.cast[0].vrmFilePath = QStringLiteral("builtin://anime/shonen_hero");
    }
    return doc;
}
