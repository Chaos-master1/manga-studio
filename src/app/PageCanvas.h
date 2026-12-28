#pragma once

#include "DocumentModel.h"
#include "drawing/StrokeEngine.h"

#include <QElapsedTimer>
class Panel3DManager;
#include "core/cursor/CursorManager.h"

#include <QHash>
#include <QImage>
#include <QTransform>
#include <QWidget>

class QKeyEvent;
class QMenu;
class QMouseEvent;
class QPaintEvent;
class QPlainTextEdit;
class QTabletEvent;
class QTimer;
class QWheelEvent;
class StudioSession;

class PageCanvas : public QWidget
{
    Q_OBJECT

public:
    enum class ResizeHandle
    {
        None,
        TopLeft,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left
    };

    enum class CanvasViewMode
    {
        SinglePage,
        TwoPageSpread
    };

    explicit PageCanvas(QWidget *parent = nullptr);
    void setSession(StudioSession *session);
    void setPanel3DManager(Panel3DManager *manager);
    void setViewMode(CanvasViewMode mode);
    CanvasViewMode viewMode() const { return m_viewMode; }
    qreal zoom() const { return m_zoom; }
    void setZoom(qreal zoom, const QPointF &anchorCanvasPos);
    void resetView();
    QPointF panOffset() const { return m_panOffset; }
    void setPanOffset(const QPointF &offset);
    QRectF visibleNormalizedPageRect() const;
    QPointF mapWidgetToPageNormalized(const QPointF &widgetPoint) const;
    QPointF mapPageNormalizedToWidget(const QPointF &pageNorm) const;
    qreal brushSize() const { return m_brushSize; }
    void setBrushSize(qreal size) { m_brushSize = qBound(0.5, size, 50.0); }
    QColor sampledColor() const { return m_sampledColor; }

    /* Wave 15A: Interactive Free Transform overlay (Ctrl+T) & Magic Wand trigger */
    bool beginFreeTransform();
    bool commitFreeTransform();
    void cancelFreeTransform();
    bool isFreeTransformActive() const { return m_freeTransformActive; }
    bool triggerMagicWandAt(const QPointF &widgetPoint, qreal tolerance = 0.14);

    /* Wave 15B (§22): Visual 3D Re-Render Diff Overlay for Baked panels */
    void setShowRenderDiffOverlay(bool enabled);
    bool showRenderDiffOverlay() const { return m_showRenderDiffOverlay; }

    /* Wave 42: Live Blend2D AVX2 JIT vector stroke canvas toggle */
    void setUseBlend2DCanvas(bool enabled);
    bool useBlend2DCanvas() const { return m_useBlend2DCanvas; }
    bool isMarchingAntsTimerActive() const;

    /* Crow Studio v9.0: Direct on-canvas inline speech balloon lettering */
    bool startInlineBalloonEdit(int panelIndex, int balloonIndex);
    void commitInlineBalloonEdit();
    void cancelInlineBalloonEdit();
    bool isInlineBalloonEditing() const;
    QPlainTextEdit *inlineBalloonEditor() const { return m_inlineBalloonEditor; }

    /* Magnetic 1/2/3-point perspective ray snap in normalized page coords (shared between live ink & tests). */
    static QPointF snapPointToPerspectiveRay(
        const QPointF &originNorm,
        const QPointF &currentNorm,
        const PerspectiveRulerConfig &cfg,
        int *outAxisLocked = nullptr);

Q_SIGNALS:
    void zoomChanged(qreal zoom);
    void viewportChanged();
    void brushSizeChanged(qreal size);
    void requestApplyPanelTemplate();
    void requestCustomizeCurrentLayout();
    void requestSaveAsCustom();
    void requestExitTemplateEdit();
    void eyedropperPickedColor(const QColor &color);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void tabletEvent(QTabletEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class DragTarget
    {
        None,
        Balloon,
        BalloonTail,
        Object,
        PanelDraft,
        ResizePanel,
        PanelCorner,
        ResizeBalloon,
        ResizeObject,
        Stroke,
        RegionSelection,
        GradientDraft,
        PerspectiveVp1,
        PerspectiveVp2,
        PerspectiveVp3,
        SymmetryCenter,
        PanelKnifeDraft,
        StrokeNode,
        FreeTransformMove,
        FreeTransformScale,
        FreeTransformRotate
    };

    QRectF pageRect() const;
    bool computeSpreadLayout(int &outLeftPageIdx, int &outRightPageIdx, QRectF &outLeftRect, QRectF &outRightRect) const;
    QPointF toLayoutCoords(const QPointF &canvasPoint) const;
    QTransform viewRotationFlipTransform() const;
    QTransform widgetFromLayoutTransform() const;
    QRectF widgetRectForPageNorm(const QRectF &pageNormRect) const;
    QPointF normalizedPagePoint(const QPointF &canvasPoint) const;
    QPointF snapNormalizedPoint(const QPointF &normalizedPoint) const;
    QRectF canvasRectForNormalizedRect(const QRectF &normalizedRect) const;
    QRectF selectedNormalizedRect() const;
    ResizeHandle resizeHandleAt(const QPointF &canvasPoint) const;
    QRectF resizedRectFromDrag(const QPointF &normalizedPoint) const;
    void drawResizeHandles(QPainter &painter, const QRectF &canvasRect) const;
    void drawTemplateEditBanner(QPainter &painter) const;
    void invalidateStrokeCache();
    void invalidateStrokeCacheForPage(int pageIndex);
    void ensureStrokeCacheForActivePage();
    void beginStrokeAt(const QPointF &canvasPoint, qreal pressure);
    void continueStrokeAt(const QPointF &canvasPoint, qreal pressure);
    void endStroke();
    void cancelStroke();
    bool isStrokeToolActive() const;
    void populateTemplateContextMenu(QMenu &menu);
    void updateCursor();
    QColor sampleColorAt(const QPointF &canvasPoint) const;

    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;
    CanvasViewMode m_viewMode = CanvasViewMode::SinglePage;
    StrokeEngine::StrokeStabilizer m_inkStabilizer;
    QElapsedTimer m_strokeStepTimer;
    DragTarget m_dragTarget = DragTarget::None;
    ResizeHandle m_resizeHandle = ResizeHandle::None;
    QPointF m_lastDragPoint;
    QPointF m_panelDraftStart;
    QPointF m_panelDraftCurrent;
    QRectF m_resizeStartRect;
    QHash<int, QImage> m_strokeCacheByPage;
    int m_strokeCachePageIndex = -1;
    QImage m_eraserScratch;
    QPointF m_lastSmoothedPoint;
    bool m_hasSmoothedPoint = false;
    bool m_dragGestureOpen = false;
    QPointF m_lastRawStrokeLocal;
    qreal m_lastRawStrokePressure = 1.0;
    bool m_hasLastRawStrokeLocal = false;
    void closeDragGesture();
    QPointF m_perspStrokeOriginNorm;
    int m_perspLockedAxis = -1;
    QPointF m_gradStartNorm;
    QPointF m_gradCurrentNorm;
    QPointF m_knifeStartNorm;
    QPointF m_knifeCurrentNorm;
    int m_selectedStrokePanel = -1;
    int m_selectedStrokeIndex = -1;
    int m_hoveredStrokePanel = -1;
    int m_hoveredStrokeIndex = -1;
    int m_strokeSelectionPageIndex = -2;
    bool m_selectionDragging = false;
    qreal m_zoom = 1.0;
    qreal m_brushSize = 2.0;
    QPointF m_panOffset = QPointF(0.0, 0.0);
    bool m_panning = false;
    QPointF m_panAnchor;
    QColor m_sampledColor = QColor("#1a1410");
    CursorManager m_cursorManager;
    /* Wave 15A/15B interactive state */
    QTimer *m_antsTimer = nullptr;
    qreal m_marchingAntsOffset = 0.0;
    void syncMarchingAntsTimer();
    bool m_freeTransformActive = false;
    QRectF m_ftBaseRectNorm;
    qreal m_ftScaleX = 1.0;
    qreal m_ftScaleY = 1.0;
    qreal m_ftRotDeg = 0.0;
    QPointF m_ftTranslateNorm;
    QPointF m_ftDragStartNorm;
    qreal m_ftStartRotDeg = 0.0;
    qreal m_ftStartScaleX = 1.0;
    qreal m_ftStartScaleY = 1.0;
    int m_dragStrokeNodeIdx = -1;
    int m_dragPanelCornerIdx = -1;
    QPlainTextEdit *m_inlineBalloonEditor = nullptr;
    int m_inlineEditPage = -1;
    int m_inlineEditPanel = -1;
    int m_inlineEditBalloon = -1;
    bool m_committingInlineEdit = false;
    bool m_showRenderDiffOverlay = false;
    bool m_useBlend2DCanvas = true;

    void hitTestStrokeAt(const QPointF &canvasPoint, int &outPanelIndex, int &outStrokeIndex) const;
    int hitTestSelectedStrokeNode(const QPointF &widgetPoint) const;
    void clearStrokeSelection();
    void drawStrokeSelectionOverlay(QPainter &painter) const;
    void drawFreeTransformOverlay(QPainter &painter) const;
    static qreal distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b);
};
