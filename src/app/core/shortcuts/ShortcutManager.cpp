#include "ShortcutManager.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>

QString shortcutActionName(ShortcutAction action)
{
    switch (action) {
    case ShortcutAction::NewStory: return QStringLiteral("NewStory");
    case ShortcutAction::OpenStory: return QStringLiteral("OpenStory");
    case ShortcutAction::Save: return QStringLiteral("Save");
    case ShortcutAction::SaveAs: return QStringLiteral("SaveAs");
    case ShortcutAction::PinSnapshot: return QStringLiteral("PinSnapshot");
    case ShortcutAction::ImportMaterial: return QStringLiteral("ImportMaterial");
    case ShortcutAction::Undo: return QStringLiteral("Undo");
    case ShortcutAction::Redo: return QStringLiteral("Redo");
    case ShortcutAction::Cut: return QStringLiteral("Cut");
    case ShortcutAction::Copy: return QStringLiteral("Copy");
    case ShortcutAction::Paste: return QStringLiteral("Paste");
    case ShortcutAction::Delete: return QStringLiteral("Delete");
    case ShortcutAction::SelectAll: return QStringLiteral("SelectAll");
    case ShortcutAction::ToggleBleed: return QStringLiteral("ToggleBleed");
    case ShortcutAction::ToggleSafe: return QStringLiteral("ToggleSafe");
    case ShortcutAction::ToggleHeading: return QStringLiteral("ToggleHeading");
    case ShortcutAction::ToggleRulers: return QStringLiteral("ToggleRulers");
    case ShortcutAction::ToggleGuides: return QStringLiteral("ToggleGuides");
    case ShortcutAction::TogglePanelFrames: return QStringLiteral("TogglePanelFrames");
    case ShortcutAction::ToggleDialogue: return QStringLiteral("ToggleDialogue");
    case ShortcutAction::ToggleTone: return QStringLiteral("ToggleTone");
    case ShortcutAction::ToggleCastLabels: return QStringLiteral("ToggleCastLabels");
    case ShortcutAction::ResetView: return QStringLiteral("ResetView");
    case ShortcutAction::ZoomIn: return QStringLiteral("ZoomIn");
    case ShortcutAction::ZoomOut: return QStringLiteral("ZoomOut");
    case ShortcutAction::FitToScreen: return QStringLiteral("FitToScreen");
    case ShortcutAction::ActualPixels: return QStringLiteral("ActualPixels");
    case ShortcutAction::ToolSelect: return QStringLiteral("ToolSelect");
    case ShortcutAction::ToolPanel: return QStringLiteral("ToolPanel");
    case ShortcutAction::ToolBalloon: return QStringLiteral("ToolBalloon");
    case ShortcutAction::ToolText: return QStringLiteral("ToolText");
    case ShortcutAction::ToolTone: return QStringLiteral("ToolTone");
    case ShortcutAction::ToolPencil: return QStringLiteral("ToolPencil");
    case ShortcutAction::ToolInk: return QStringLiteral("ToolInk");
    case ShortcutAction::ToolEraser: return QStringLiteral("ToolEraser");
    case ShortcutAction::ToolEyedropper: return QStringLiteral("ToolEyedropper");
    case ShortcutAction::ToolFill: return QStringLiteral("ToolFill");
    case ShortcutAction::ToolGradient: return QStringLiteral("ToolGradient");
    case ShortcutAction::ToolLasso: return QStringLiteral("ToolLasso");
    case ShortcutAction::ToolRectSelect: return QStringLiteral("ToolRectSelect");
    case ShortcutAction::AddPage: return QStringLiteral("AddPage");
    case ShortcutAction::DuplicatePage: return QStringLiteral("DuplicatePage");
    case ShortcutAction::DeletePage: return QStringLiteral("DeletePage");
    case ShortcutAction::NextPage: return QStringLiteral("NextPage");
    case ShortcutAction::PrevPage: return QStringLiteral("PrevPage");
    case ShortcutAction::ApplyTemplate: return QStringLiteral("ApplyTemplate");
    case ShortcutAction::CustomizeLayout: return QStringLiteral("CustomizeLayout");
    case ShortcutAction::EnterTemplateEdit: return QStringLiteral("EnterTemplateEdit");
    case ShortcutAction::ExitTemplateEdit: return QStringLiteral("ExitTemplateEdit");
    case ShortcutAction::SaveAsCustomTemplate: return QStringLiteral("SaveAsCustomTemplate");
    case ShortcutAction::NewCharacter: return QStringLiteral("NewCharacter");
    case ShortcutAction::NewCharacterFromLibrary: return QStringLiteral("NewCharacterFromLibrary");
    case ShortcutAction::RemoveCharacter: return QStringLiteral("RemoveCharacter");
    case ShortcutAction::GeneratePoseBank: return QStringLiteral("GeneratePoseBank");
    case ShortcutAction::ApplyBalloonStyle: return QStringLiteral("ApplyBalloonStyle");
    case ShortcutAction::ApplyBalloonStyleToAll: return QStringLiteral("ApplyBalloonStyleToAll");
    case ShortcutAction::ApplyScreentone: return QStringLiteral("ApplyScreentone");
    case ShortcutAction::ApplyScreentoneToAll: return QStringLiteral("ApplyScreentoneToAll");
    case ShortcutAction::AddSfx: return QStringLiteral("AddSfx");
    case ShortcutAction::ApplyTextStyle: return QStringLiteral("ApplyTextStyle");
    case ShortcutAction::ResetBalloonStyle: return QStringLiteral("ResetBalloonStyle");
    case ShortcutAction::ResetScreentone: return QStringLiteral("ResetScreentone");
    case ShortcutAction::ResetSfx: return QStringLiteral("ResetSfx");
    case ShortcutAction::ResetTextStyle: return QStringLiteral("ResetTextStyle");
    case ShortcutAction::SaveBalloonCustom: return QStringLiteral("SaveBalloonCustom");
    case ShortcutAction::SaveScreentoneCustom: return QStringLiteral("SaveScreentoneCustom");
    case ShortcutAction::SaveSfxCustom: return QStringLiteral("SaveSfxCustom");
    case ShortcutAction::SaveTextStyleCustom: return QStringLiteral("SaveTextStyleCustom");
    case ShortcutAction::RunPreflight: return QStringLiteral("RunPreflight");
    case ShortcutAction::ExportCurrentPage: return QStringLiteral("ExportCurrentPage");
    case ShortcutAction::ExportAllPages: return QStringLiteral("ExportAllPages");
    case ShortcutAction::PanCanvas: return QStringLiteral("PanCanvas");
    case ShortcutAction::RotateCanvasLeft: return QStringLiteral("RotateCanvasLeft");
    case ShortcutAction::RotateCanvasRight: return QStringLiteral("RotateCanvasRight");
    case ShortcutAction::FlipCanvasHorizontal: return QStringLiteral("FlipCanvasHorizontal");
    case ShortcutAction::FlipCanvasVertical: return QStringLiteral("FlipCanvasVertical");
    case ShortcutAction::ResetCanvasRotation: return QStringLiteral("ResetCanvasRotation");
    case ShortcutAction::Count: return QStringLiteral("Count");
    }
    return QStringLiteral("Unknown");
}

QString shortcutActionDescription(ShortcutAction action)
{
    switch (action) {
    case ShortcutAction::NewStory: return QStringLiteral("Create new story");
    case ShortcutAction::OpenStory: return QStringLiteral("Open existing story");
    case ShortcutAction::Save: return QStringLiteral("Save project");
    case ShortcutAction::SaveAs: return QStringLiteral("Save project as...");
    case ShortcutAction::PinSnapshot: return QStringLiteral("Pin snapshot of current state");
    case ShortcutAction::ImportMaterial: return QStringLiteral("Import material image");
    case ShortcutAction::Undo: return QStringLiteral("Undo last action");
    case ShortcutAction::Redo: return QStringLiteral("Redo last undone action");
    case ShortcutAction::Cut: return QStringLiteral("Cut selection");
    case ShortcutAction::Copy: return QStringLiteral("Copy selection");
    case ShortcutAction::Paste: return QStringLiteral("Paste from clipboard");
    case ShortcutAction::Delete: return QStringLiteral("Delete selection");
    case ShortcutAction::SelectAll: return QStringLiteral("Select all on active page");
    case ShortcutAction::ToggleBleed: return QStringLiteral("Show/hide bleed overlay");
    case ShortcutAction::ToggleSafe: return QStringLiteral("Show/hide safe area overlay");
    case ShortcutAction::ToggleHeading: return QStringLiteral("Show/hide heading overlay");
    case ShortcutAction::ToggleRulers: return QStringLiteral("Show/hide rulers");
    case ShortcutAction::ToggleGuides: return QStringLiteral("Show/hide guides");
    case ShortcutAction::TogglePanelFrames: return QStringLiteral("Show/hide panel frames");
    case ShortcutAction::ToggleDialogue: return QStringLiteral("Show/hide dialogue text");
    case ShortcutAction::ToggleTone: return QStringLiteral("Show/hide screentones");
    case ShortcutAction::ToggleCastLabels: return QStringLiteral("Show/hide cast labels");
    case ShortcutAction::ResetView: return QStringLiteral("Reset view state to defaults");
    case ShortcutAction::ZoomIn: return QStringLiteral("Zoom in");
    case ShortcutAction::ZoomOut: return QStringLiteral("Zoom out");
    case ShortcutAction::FitToScreen: return QStringLiteral("Fit page to screen");
    case ShortcutAction::ActualPixels: return QStringLiteral("View at 100% zoom");
    case ShortcutAction::ToolSelect: return QStringLiteral("Select tool");
    case ShortcutAction::ToolPanel: return QStringLiteral("Panel tool");
    case ShortcutAction::ToolBalloon: return QStringLiteral("Balloon tool");
    case ShortcutAction::ToolText: return QStringLiteral("Text tool");
    case ShortcutAction::ToolTone: return QStringLiteral("Tone tool");
    case ShortcutAction::ToolPencil: return QStringLiteral("Pencil tool");
    case ShortcutAction::ToolInk: return QStringLiteral("Ink tool");
    case ShortcutAction::ToolEraser: return QStringLiteral("Eraser tool");
    case ShortcutAction::ToolEyedropper: return QStringLiteral("Eyedropper tool");
    case ShortcutAction::ToolFill: return QStringLiteral("Fill tool");
    case ShortcutAction::ToolGradient: return QStringLiteral("Gradient tool");
    case ShortcutAction::ToolLasso: return QStringLiteral("Lasso selection tool");
    case ShortcutAction::ToolRectSelect: return QStringLiteral("Rectangular selection tool");
    case ShortcutAction::AddPage: return QStringLiteral("Add new page");
    case ShortcutAction::DuplicatePage: return QStringLiteral("Duplicate current page");
    case ShortcutAction::DeletePage: return QStringLiteral("Delete current page");
    case ShortcutAction::NextPage: return QStringLiteral("Go to next page");
    case ShortcutAction::PrevPage: return QStringLiteral("Go to previous page");
    case ShortcutAction::ApplyTemplate: return QStringLiteral("Apply panel template");
    case ShortcutAction::CustomizeLayout: return QStringLiteral("Customize panel layout");
    case ShortcutAction::EnterTemplateEdit: return QStringLiteral("Enter template edit mode");
    case ShortcutAction::ExitTemplateEdit: return QStringLiteral("Exit template edit mode");
    case ShortcutAction::SaveAsCustomTemplate: return QStringLiteral("Save current layout as custom template");
    case ShortcutAction::NewCharacter: return QStringLiteral("New character");
    case ShortcutAction::NewCharacterFromLibrary: return QStringLiteral("New character from library");
    case ShortcutAction::RemoveCharacter: return QStringLiteral("Remove selected character");
    case ShortcutAction::GeneratePoseBank: return QStringLiteral("Generate pose bank");
    case ShortcutAction::ApplyBalloonStyle: return QStringLiteral("Apply balloon style");
    case ShortcutAction::ApplyBalloonStyleToAll: return QStringLiteral("Apply balloon style to all on page");
    case ShortcutAction::ApplyScreentone: return QStringLiteral("Apply screentone");
    case ShortcutAction::ApplyScreentoneToAll: return QStringLiteral("Apply screentone to all on page");
    case ShortcutAction::AddSfx: return QStringLiteral("Add SFX material");
    case ShortcutAction::ApplyTextStyle: return QStringLiteral("Apply text style");
    case ShortcutAction::ResetBalloonStyle: return QStringLiteral("Reset balloon style to default");
    case ShortcutAction::ResetScreentone: return QStringLiteral("Reset screentone to default");
    case ShortcutAction::ResetSfx: return QStringLiteral("Reset SFX to default");
    case ShortcutAction::ResetTextStyle: return QStringLiteral("Reset text style to default");
    case ShortcutAction::SaveBalloonCustom: return QStringLiteral("Save current balloon as custom style");
    case ShortcutAction::SaveScreentoneCustom: return QStringLiteral("Save current tone as custom style");
    case ShortcutAction::SaveSfxCustom: return QStringLiteral("Save current SFX as custom style");
    case ShortcutAction::SaveTextStyleCustom: return QStringLiteral("Save current text as custom style");
    case ShortcutAction::RunPreflight: return QStringLiteral("Run preflight check");
    case ShortcutAction::ExportCurrentPage: return QStringLiteral("Export current page");
    case ShortcutAction::ExportAllPages: return QStringLiteral("Export all pages");
    case ShortcutAction::PanCanvas: return QStringLiteral("Pan canvas (Space+drag)");
    case ShortcutAction::RotateCanvasLeft: return QStringLiteral("Rotate canvas left");
    case ShortcutAction::RotateCanvasRight: return QStringLiteral("Rotate canvas right");
    case ShortcutAction::FlipCanvasHorizontal: return QStringLiteral("Flip canvas horizontally");
    case ShortcutAction::FlipCanvasVertical: return QStringLiteral("Flip canvas vertically");
    case ShortcutAction::ResetCanvasRotation: return QStringLiteral("Reset canvas rotation");
    case ShortcutAction::Count: return QStringLiteral("Count");
    }
    return QStringLiteral("Unknown action");
}

QKeySequence shortcutActionDefaultKey(ShortcutAction action)
{
    switch (action) {
    case ShortcutAction::NewStory: return QKeySequence(QKeySequence::New);
    case ShortcutAction::OpenStory: return QKeySequence(QKeySequence::Open);
    case ShortcutAction::Save: return QKeySequence(QKeySequence::Save);
    case ShortcutAction::SaveAs: return QKeySequence(QKeySequence::SaveAs);
    case ShortcutAction::PinSnapshot: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S);
    case ShortcutAction::ImportMaterial: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    case ShortcutAction::Undo: return QKeySequence(QKeySequence::Undo);
    case ShortcutAction::Redo: return QKeySequence(QKeySequence::Redo);
    case ShortcutAction::Cut: return QKeySequence(QKeySequence::Cut);
    case ShortcutAction::Copy: return QKeySequence(QKeySequence::Copy);
    case ShortcutAction::Paste: return QKeySequence(QKeySequence::Paste);
    case ShortcutAction::Delete: return QKeySequence(QKeySequence::Delete);
    case ShortcutAction::SelectAll: return QKeySequence(QKeySequence::SelectAll);
    case ShortcutAction::ToggleBleed: return QKeySequence();
    case ShortcutAction::ToggleSafe: return QKeySequence();
    case ShortcutAction::ToggleHeading: return QKeySequence();
    case ShortcutAction::ToggleRulers: return QKeySequence();
    case ShortcutAction::ToggleGuides: return QKeySequence();
    case ShortcutAction::TogglePanelFrames: return QKeySequence();
    case ShortcutAction::ToggleDialogue: return QKeySequence();
    case ShortcutAction::ToggleTone: return QKeySequence();
    case ShortcutAction::ToggleCastLabels: return QKeySequence();
    case ShortcutAction::ResetView: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R);
    case ShortcutAction::ZoomIn: return QKeySequence(QKeySequence::ZoomIn);
    case ShortcutAction::ZoomOut: return QKeySequence(QKeySequence::ZoomOut);
    case ShortcutAction::FitToScreen: return QKeySequence(Qt::CTRL | Qt::Key_0);
    case ShortcutAction::ActualPixels: return QKeySequence(Qt::CTRL | Qt::Key_1);
    case ShortcutAction::ToolSelect: return QKeySequence(Qt::Key_1);
    case ShortcutAction::ToolPanel: return QKeySequence(Qt::Key_2);
    case ShortcutAction::ToolBalloon: return QKeySequence(Qt::Key_3);
    case ShortcutAction::ToolText: return QKeySequence(Qt::Key_4);
    case ShortcutAction::ToolTone: return QKeySequence(Qt::Key_5);
    case ShortcutAction::ToolPencil: return QKeySequence(Qt::Key_6);
    case ShortcutAction::ToolInk: return QKeySequence(Qt::Key_7);
    case ShortcutAction::ToolEraser: return QKeySequence(Qt::Key_8);
    case ShortcutAction::ToolEyedropper: return QKeySequence(Qt::Key_9);
    case ShortcutAction::ToolFill: return QKeySequence(Qt::Key_G);
    case ShortcutAction::ToolGradient: return QKeySequence(Qt::SHIFT | Qt::Key_G);
    case ShortcutAction::ToolLasso: return QKeySequence(Qt::Key_L);
    case ShortcutAction::ToolRectSelect: return QKeySequence(Qt::Key_M);
    case ShortcutAction::AddPage: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N);
    case ShortcutAction::DuplicatePage: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D);
    case ShortcutAction::DeletePage: return QKeySequence(Qt::CTRL | Qt::Key_Delete);
    case ShortcutAction::NextPage: return QKeySequence(Qt::Key_PageDown);
    case ShortcutAction::PrevPage: return QKeySequence(Qt::Key_PageUp);
    case ShortcutAction::ApplyTemplate: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P);
    case ShortcutAction::CustomizeLayout: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L);
    case ShortcutAction::EnterTemplateEdit: return QKeySequence();
    case ShortcutAction::ExitTemplateEdit: return QKeySequence(Qt::Key_Escape);
    case ShortcutAction::SaveAsCustomTemplate: return QKeySequence(Qt::CTRL | Qt::Key_S);
    case ShortcutAction::NewCharacter: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N);
    case ShortcutAction::NewCharacterFromLibrary: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C);
    case ShortcutAction::RemoveCharacter: return QKeySequence();
    case ShortcutAction::GeneratePoseBank: return QKeySequence();
    case ShortcutAction::ApplyBalloonStyle: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B);
    case ShortcutAction::ApplyBalloonStyleToAll: return QKeySequence();
    case ShortcutAction::ApplyScreentone: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T);
    case ShortcutAction::ApplyScreentoneToAll: return QKeySequence();
    case ShortcutAction::AddSfx: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_X);
    case ShortcutAction::ApplyTextStyle: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Y);
    case ShortcutAction::ResetBalloonStyle: return QKeySequence();
    case ShortcutAction::ResetScreentone: return QKeySequence();
    case ShortcutAction::ResetSfx: return QKeySequence();
    case ShortcutAction::ResetTextStyle: return QKeySequence();
    case ShortcutAction::SaveBalloonCustom: return QKeySequence();
    case ShortcutAction::SaveScreentoneCustom: return QKeySequence();
    case ShortcutAction::SaveSfxCustom: return QKeySequence();
    case ShortcutAction::SaveTextStyleCustom: return QKeySequence();
    case ShortcutAction::RunPreflight: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E);
    case ShortcutAction::ExportCurrentPage: return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O);
    case ShortcutAction::ExportAllPages: return QKeySequence();
    case ShortcutAction::PanCanvas: return QKeySequence(Qt::Key_Space);
    case ShortcutAction::RotateCanvasLeft: return QKeySequence(Qt::ALT | Qt::Key_Left);
    case ShortcutAction::RotateCanvasRight: return QKeySequence(Qt::ALT | Qt::Key_Right);
    case ShortcutAction::FlipCanvasHorizontal: return QKeySequence(Qt::Key_H);
    case ShortcutAction::FlipCanvasVertical: return QKeySequence(Qt::Key_V);
    case ShortcutAction::ResetCanvasRotation: return QKeySequence(Qt::Key_0);
    case ShortcutAction::Count: return QKeySequence();
    }
    return QKeySequence();
}

ShortcutManager::ShortcutManager()
{
    loadDefaults();
}

void ShortcutManager::loadDefaults()
{
    m_bindings.clear();
    for (int i = 0; i < static_cast<int>(ShortcutAction::Count); ++i) {
        const ShortcutAction action = static_cast<ShortcutAction>(i);
        m_bindings[action] = shortcutActionDefaultKey(action);
    }
}

bool ShortcutManager::loadFromFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.exists()) {
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray data = file.readAll();
    file.close();
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) {
        return false;
    }
    fromJson(doc.object());
    return true;
}

bool ShortcutManager::saveToFile(const QString &filePath) const
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    const QJsonDocument doc(toJson());
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

QKeySequence ShortcutManager::keyFor(ShortcutAction action) const
{
    return m_bindings.value(action, shortcutActionDefaultKey(action));
}

void ShortcutManager::setKeyFor(ShortcutAction action, const QKeySequence &sequence)
{
    m_bindings[action] = sequence;
}

void ShortcutManager::resetToDefault(ShortcutAction action)
{
    m_bindings[action] = shortcutActionDefaultKey(action);
}

void ShortcutManager::resetAllToDefaults()
{
    loadDefaults();
}

bool ShortcutManager::isConflicting(ShortcutAction action, const QKeySequence &sequence) const
{
    if (sequence.isEmpty()) {
        return false;
    }
    for (auto it = m_bindings.begin(); it != m_bindings.end(); ++it) {
        if (it.key() != action && it.value() == sequence) {
            return true;
        }
    }
    return false;
}

QList<ShortcutAction> ShortcutManager::conflictsFor(const QKeySequence &sequence) const
{
    QList<ShortcutAction> result;
    if (sequence.isEmpty()) {
        return result;
    }
    for (auto it = m_bindings.begin(); it != m_bindings.end(); ++it) {
        if (it.value() == sequence) {
            result.append(it.key());
        }
    }
    return result;
}

QStringList ShortcutManager::allActionNames() const
{
    QStringList result;
    for (int i = 0; i < static_cast<int>(ShortcutAction::Count); ++i) {
        result.append(shortcutActionName(static_cast<ShortcutAction>(i)));
    }
    return result;
}

QJsonObject ShortcutManager::toJson() const
{
    QJsonObject root;
    QJsonObject bindings;
    for (auto it = m_bindings.begin(); it != m_bindings.end(); ++it) {
        const QString key = shortcutActionName(it.key());
        const QString value = it.value().toString();
        bindings[key] = value;
    }
    root[QStringLiteral("bindings")] = bindings;
    root[QStringLiteral("version")] = 1;
    return root;
}

void ShortcutManager::fromJson(const QJsonObject &json)
{
    const QJsonObject bindings = json[QStringLiteral("bindings")].toObject();
    for (auto it = bindings.begin(); it != bindings.end(); ++it) {
        const QString name = it.key();
        const QKeySequence seq(it.value().toString());
        for (int i = 0; i < static_cast<int>(ShortcutAction::Count); ++i) {
            const ShortcutAction action = static_cast<ShortcutAction>(i);
            if (shortcutActionName(action) == name) {
                m_bindings[action] = seq;
                break;
            }
        }
    }
}

void ShortcutManager::ensureAllActionsPresent()
{
    for (int i = 0; i < static_cast<int>(ShortcutAction::Count); ++i) {
        const ShortcutAction action = static_cast<ShortcutAction>(i);
        if (!m_bindings.contains(action)) {
            m_bindings[action] = shortcutActionDefaultKey(action);
        }
    }
}
