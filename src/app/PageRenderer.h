#pragma once

#include "DocumentModel.h"

#include <QPainterPath>

class BalloonStyleLibrary;
class Panel3DManager;
class ScreentoneLibrary;
class TextStyleLibrary;
class QPainter;

enum PageLayerFlag : unsigned int
{
    PageLayerPaper       = 1u << 0,
    PageLayerToneAnd3D   = 1u << 1,
    PageLayer3DInk       = 1u << 2,
    PageLayerManualArt   = 1u << 3,
    PageLayerPanelFrames = 1u << 4,
    PageLayerBalloons    = 1u << 5,
    PageLayerAll         = 0x3Fu
};

struct PageRenderOptions
{
    const StudioViewState *view = nullptr;
    const ScreentoneLibrary *screentoneLibrary = nullptr;
    const BalloonStyleLibrary *balloonStyleLibrary = nullptr;
    const TextStyleLibrary *textStyleLibrary = nullptr;
    Panel3DManager *panel3DManager = nullptr;
    bool forExport = false;
    bool burnText = true;
    bool showGuidesAndMeta = false;
    int activePanelIndex = -1;
    int activeBalloonIndex = -1;
    unsigned int layerMask = PageLayerAll;
};

/* Unified Manga Page Renderer shared identically between PageCanvas (viewport)
 * and ExportPipeline (PNG / JPEG / PSD / TIFF / PDF export). */
class PageRenderer
{
public:
    static QRectF panelRectInPage(const QRectF &pageRect, const PanelNode &panel);
    static QPainterPath panelClipPathInPage(const QRectF &pageRect, const PanelNode &panel);

    static void renderPage(
        QPainter &painter,
        const PageNode &page,
        const QRectF &pageRect,
        const PageRenderOptions &options);

    static void renderTonePattern(
        QPainter &painter,
        const QRectF &rect,
        const PanelNode &panel,
        const ScreentoneLibrary *library);

    static void renderBalloon(
        QPainter &painter,
        const SpeechBalloonNode &balloon,
        const QRectF &pageRect,
        const PageRenderOptions &options,
        bool isSelected = false);

    /* W3C JLREQ Tategumi helper (Kinsoku Shori + Tate-chu-yoko grouping) exposed for deterministic layout tests. */
    static QStringList layoutVerticalColumnsForTest(const QString &text, int maxCellsPerColumn);
};
