#pragma once

#include "DocumentModel.h"
#include "drawing/StrokeEngine.h"

#include <QElapsedTimer>
class Panel3DManager;
#include "core/cursor/CursorManager.h"

#include <QHash>
#include <QImage>
#include <QWidget>

class QKeyEvent;
class QMenu;
class QMouseEvent;
class QPaintEvent;
class QTabletEvent;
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
    qreal brushSize() const { return m_brushSize; }
    void setBrushSize(qreal size) { m_brushSize = qBound(0.5, size, 50.0); }
    QColor sampledColor() const { return m_sampledColor; }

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
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void tabletEvent(QTabletEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    enum class DragTarget
    {
        None,
        Balloon,
        BalloonTail,
        Object,
        PanelDraft,
        ResizePanel,
        ResizeBalloon,
        ResizeObject,
        Stroke,
        GradientDraft,
        PerspectiveVp1,
        PerspectiveVp2,
        PerspectiveVp3
    };

    QRectF pageRect() const;
    bool computeSpreadLayout(int &outLeftPageIdx, int &outRightPageIdx, QRectF &outLeftRect, QRectF &outRightRect) const;
    QPointF toLayoutCoords(const QPointF &canvasPoint) const;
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
    QPointF m_perspStrokeOriginNorm;
    int m_perspLockedAxis = -1;
    QPointF m_gradStartNorm;
    QPointF m_gradCurrentNorm;
    int m_selectedStrokePanel = -1;
    int m_selectedStrokeIndex = -1;
    int m_hoveredStrokePanel = -1;
    int m_hoveredStrokeIndex = -1;
    int m_strokeSelectionPageIndex = -2;
    qreal m_zoom = 1.0;
    qreal m_brushSize = 2.0;
    QPointF m_panOffset = QPointF(0.0, 0.0);
    bool m_panning = false;
    QPointF m_panAnchor;
    QColor m_sampledColor = QColor("#1a1410");
    CursorManager m_cursorManager;
    void hitTestStrokeAt(const QPointF &canvasPoint, int &outPanelIndex, int &outStrokeIndex) const;
    void clearStrokeSelection();
    void drawStrokeSelectionOverlay(QPainter &painter) const;
    static qreal distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b);
};
