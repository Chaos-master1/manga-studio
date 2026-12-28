#pragma once

#include <QIcon>

enum class StudioIconId
{
    Select,
    Panel,
    Balloon,
    Text,
    Tone,
    Pencil,
    InkPen,
    Eraser,
    VectorTrim,
    Eyedropper,
    SinglePage,
    TwoPageSpread,
    StoryboardWall,
    Stage3D,
    Prop3D,
    ExportPsd,
    ExportWebtoon,
    ExportPng,
    ComplianceShield,
    Inspect,
    Polish,
    Undo,
    Redo,
    Camera,
    SunLight,
    PlayVrma,
    AddPage,
    DuplicatePage,
    AiSpark,
    RectSelect,
    Lasso,
    Fill,
    Gradient,
    PanelKnife,
    Store
};

/* Crisp 2x HiDPI vector icon renderer using QPainterPath (no external SVG dependency). */
class StudioIcons
{
public:
    static QIcon icon(StudioIconId id, int logicalPx = 20);
};
