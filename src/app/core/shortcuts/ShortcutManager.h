#pragma once

#include <QKeySequence>
#include <QHash>
#include <QJsonObject>
#include <QStringList>

/*
 * MangaStudio Keyboard Shortcut System
 *
 * Provides centralized, configurable keyboard shortcuts for all studio actions.
 * Default shortcuts are chosen for professional manga workflow speed.
 *
 * Storage: JSON in %AppData%/MangaStudio/MangaStudio/shortcuts.json
 */

enum class ShortcutAction
{
    // File operations
    NewStory,
    OpenStory,
    Save,
    SaveAs,
    PinSnapshot,
    ImportMaterial,

    // Edit operations
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    Delete,
    SelectAll,

    // View overlays
    ToggleBleed,
    ToggleSafe,
    ToggleHeading,
    ToggleRulers,
    ToggleGuides,
    TogglePanelFrames,
    ToggleDialogue,
    ToggleTone,
    ToggleCastLabels,
    ResetView,
    ZoomIn,
    ZoomOut,
    FitToScreen,
    ActualPixels,

    // Tools (matching StudioTool enum order)
    ToolSelect,
    ToolPanel,
    ToolBalloon,
    ToolText,
    ToolTone,
    ToolPencil,
    ToolInk,
    ToolEraser,
    ToolEyedropper,
    ToolFill,
    ToolGradient,
    ToolLasso,
    ToolRectSelect,

    // Page operations
    AddPage,
    DuplicatePage,
    DeletePage,
    NextPage,
    PrevPage,
    ApplyTemplate,
    CustomizeLayout,
    EnterTemplateEdit,
    ExitTemplateEdit,
    SaveAsCustomTemplate,

    // Cast
    NewCharacter,
    NewCharacterFromLibrary,
    RemoveCharacter,
    GeneratePoseBank,

    // Materials / Styles
    ApplyBalloonStyle,
    ApplyBalloonStyleToAll,
    ApplyScreentone,
    ApplyScreentoneToAll,
    AddSfx,
    ApplyTextStyle,
    ResetBalloonStyle,
    ResetScreentone,
    ResetSfx,
    ResetTextStyle,
    SaveBalloonCustom,
    SaveScreentoneCustom,
    SaveSfxCustom,
    SaveTextStyleCustom,

    // Export
    RunPreflight,
    ExportCurrentPage,
    ExportAllPages,

    // Navigation
    PanCanvas,
    RotateCanvasLeft,
    RotateCanvasRight,
    FlipCanvasHorizontal,
    FlipCanvasVertical,
    ResetCanvasRotation,

    Count
};

QString shortcutActionName(ShortcutAction action);
QString shortcutActionDescription(ShortcutAction action);
QKeySequence shortcutActionDefaultKey(ShortcutAction action);

class ShortcutManager
{
public:
    ShortcutManager();

    void loadDefaults();
    bool loadFromFile(const QString &filePath);
    bool saveToFile(const QString &filePath) const;

    QKeySequence keyFor(ShortcutAction action) const;
    void setKeyFor(ShortcutAction action, const QKeySequence &sequence);
    void resetToDefault(ShortcutAction action);
    void resetAllToDefaults();

    bool isConflicting(ShortcutAction action, const QKeySequence &sequence) const;
    QList<ShortcutAction> conflictsFor(const QKeySequence &sequence) const;

    QStringList allActionNames() const;
    QJsonObject toJson() const;
    void fromJson(const QJsonObject &json);

    void ensureAllActionsPresent();

private:
    QHash<ShortcutAction, QKeySequence> m_bindings;
};
