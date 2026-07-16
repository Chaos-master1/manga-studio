#pragma once

#include "DocumentModel.h"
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

    explicit PageCanvas(QWidget *parent = nullptr);
    void setSession(StudioSession *session);
    qreal zoom() const { return m_zoom; }
    void setZoom(qreal zoom, const QPointF &anchorCanvasPos);
    void resetView();
    qreal brushSize() const { return m_brushSize; }
    void setBrushSize(qreal size) { m_brushSize = qBound(0.5, size, 50.0); }
    QColor sampledColor() const { return m_sampledColor; }

Q_SIGNALS:
    void zoomChanged(qreal zoom);
    void brushSizeChanged(qreal size);
    void requestApplyPanelTemplate();
    void requestCustomizeCurrentLayout();
    void requestSaveAsCustom();
    void requestExitTemplateEdit();
    void eyedropperPickedColor(const QColor &color);

protected:
    void paintEvent(QPaintEvent *event) override;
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
        Stroke
    };

    QRectF pageRect() const;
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
