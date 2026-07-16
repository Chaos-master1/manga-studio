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
        {"School hallway background", "Background", "Official library"},
        {"Rain streak overlay", "Effect", "Official library"},
        {"Sword carry bag", "Prop", "Generated and approved"},
        {"Classroom desk cluster", "Background module", "Official library"},
        {"Oval whisper balloon", "Balloon preset", "Official library"},
        {"Vertical dialogue balloon", "Balloon preset", "Official library"},
        {"Narration box", "Balloon preset", "Official library"},
        {"Impact SFX burst", "SFX preset", "Official library"},
        {"Standard grid", "Panel template", "Official library"},
        {"Cinematic focus", "Panel template", "Official library"},
        {"Action stack", "Panel template", "Official library"}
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
        {"brush-pencil", "Pencil", "Pencil", 1.5, 0.3, 4.0, 0.8, 1.0, 0.0, 1.0, true, false, false, QColor("#1a1410")},
        {"brush-ink", "Ink", "Ink", 2.5, 0.5, 8.0, 1.0, 1.0, 0.2, 1.5, true, false, false, QColor("#1a1410")},
        {"brush-eraser", "Eraser", "Eraser", 5.0, 1.0, 15.0, 1.0, 1.0, 0.0, 0.8, false, false, false, QColor("#ffffff")},
        {"brush-marker", "Marker", "Pencil", 4.0, 1.0, 10.0, 0.7, 0.8, 0.1, 0.7, true, true, false, QColor("#1a1410")},
        {"brush-soft", "Soft Brush", "Pencil", 8.0, 2.0, 20.0, 0.4, 0.5, 0.3, 0.5, true, true, true, QColor("#1a1410")}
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
