#include "PageCanvas.h"
#include "core/color/ColorManager.h"
#include "PageRenderer.h"

#include <QScopeGuard>
#include "PageRenderer.h"
#include "Panel3DManager.h"

#include "Theme.h"
#include "StudioSession.h"
#include "core/profiling/StudioProfiler.h"
#include "drawing/StrokeEngine.h"
#include "drawing/StrokeGeometry.h"
#include "library/ScreentoneLibrary.h"

#include <QTabletEvent>
#include <QRandomGenerator>
#include <QPainterPath>
#include <QCursor>

#include <QAction>
#include <QContextMenuEvent>
#include <QFont>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPen>
#include <QPlainTextEdit>
#include <QRectF>
#include <QTimer>
#include <QtMath>

namespace
{
bool isLayerVisible(const PageNode *page, const QString &layerName)
{
    if (page == nullptr) {
        return false;
    }

    for (const LayerNode &layer : page->layers) {
        if (layer.name == layerName) {
            return layer.visible;
        }
    }

    return false;
}

qreal layerOpacity(const PageNode *page, const QString &layerName)
{
    if (page == nullptr) {
        return 1.0;
    }

    for (const LayerNode &layer : page->layers) {
        if (layer.name == layerName) {
            return layer.opacity;
        }
    }

    return 1.0;
}
bool balloonStyleHasTail(const QString &styleName)
{
    return !styleName.contains("Narration", Qt::CaseInsensitive)
        && !styleName.contains("SFX", Qt::CaseInsensitive);
}


constexpr qreal handleSize()
{
    return 8.0;
}

QPointF handleCenter(const QRectF &rect, PageCanvas::ResizeHandle handle)
{
    switch (handle) {
    case PageCanvas::ResizeHandle::TopLeft:
        return rect.topLeft();
    case PageCanvas::ResizeHandle::Top:
        return QPointF(rect.center().x(), rect.top());
    case PageCanvas::ResizeHandle::TopRight:
        return rect.topRight();
    case PageCanvas::ResizeHandle::Right:
        return QPointF(rect.right(), rect.center().y());
    case PageCanvas::ResizeHandle::BottomRight:
        return rect.bottomRight();
    case PageCanvas::ResizeHandle::Bottom:
        return QPointF(rect.center().x(), rect.bottom());
    case PageCanvas::ResizeHandle::BottomLeft:
        return rect.bottomLeft();
    case PageCanvas::ResizeHandle::Left:
        return QPointF(rect.left(), rect.center().y());
    case PageCanvas::ResizeHandle::None:
        return QPointF();
    }

    return QPointF();
}

QRectF handleRect(const QRectF &rect, PageCanvas::ResizeHandle handle)
{
    const QPointF center = handleCenter(rect, handle);
    const qreal halfSize = handleSize() / 2.0;
    return QRectF(center.x() - halfSize, center.y() - halfSize, handleSize(), handleSize());
}


}

PageCanvas::PageCanvas(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("PageCanvas");
    setMinimumSize(900, 700);
    setAutoFillBackground(true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);

    /* Wave 15A: Demand-driven marching-ants timer (zero idle wakeups without selection) */
    m_antsTimer = new QTimer(this);
    m_antsTimer->setInterval(120);
    connect(m_antsTimer, &QTimer::timeout, this, [this]() {
        if (m_session && m_session->hasSelection()) {
            m_marchingAntsOffset = std::fmod(m_marchingAntsOffset + 1.5, 12.0);
            update();
        } else {
            m_antsTimer->stop();
        }
    });
}

bool PageCanvas::isMarchingAntsTimerActive() const
{
    return m_antsTimer && m_antsTimer->isActive();
}

void PageCanvas::syncMarchingAntsTimer()
{
    if (!m_antsTimer) {
        return;
    }
    const bool wantActive = (m_session != nullptr && m_session->hasSelection());
    if (wantActive && !m_antsTimer->isActive()) {
        m_antsTimer->start();
    } else if (!wantActive && m_antsTimer->isActive()) {
        m_antsTimer->stop();
    }
}

void PageCanvas::setSession(StudioSession *session)
{
    if (m_session == session) {
        return;
    }

    cancelInlineBalloonEdit();

    if (m_session != nullptr) {
        disconnect(m_session, nullptr, this, nullptr);
    }

    m_session = session;

    if (m_session != nullptr) {
        connect(m_session, &StudioSession::documentChanged, this, [this]() {
            if (m_session != nullptr) {
                if (m_inlineBalloonEditor && m_inlineBalloonEditor->isVisible()
                    && m_inlineEditPage != m_session->activePageIndex()) {
                    cancelInlineBalloonEdit();
                }
                invalidateStrokeCacheForPage(m_session->activePageIndex());
                const PageNode *pg = m_session->activePage();
                if (!pg
                    || m_selectedStrokePanel < 0
                    || m_selectedStrokePanel >= pg->panels.size()
                    || m_selectedStrokeIndex < 0
                    || m_selectedStrokeIndex >= pg->panels[m_selectedStrokePanel].strokes.size()) {
                    m_selectedStrokePanel = -1;
                    m_selectedStrokeIndex = -1;
                }
                if (!pg
                    || m_hoveredStrokePanel < 0
                    || m_hoveredStrokePanel >= pg->panels.size()
                    || m_hoveredStrokeIndex < 0
                    || m_hoveredStrokeIndex >= pg->panels[m_hoveredStrokePanel].strokes.size()) {
                    m_hoveredStrokePanel = -1;
                    m_hoveredStrokeIndex = -1;
                }
            } else {
                invalidateStrokeCache();
                m_selectedStrokePanel = -1;
                m_selectedStrokeIndex = -1;
                m_hoveredStrokePanel = -1;
                m_hoveredStrokeIndex = -1;
            }
            syncMarchingAntsTimer();
            update();
        });
        connect(m_session, &StudioSession::selectionChanged, this, [this]() {
            syncMarchingAntsTimer();
            update();
        });
        connect(m_session, &StudioSession::toolChanged, this, &PageCanvas::updateCursor);
    }

    syncMarchingAntsTimer();
    invalidateStrokeCache();
    update();
}

void PageCanvas::setPanel3DManager(Panel3DManager *manager)
{
    m_panel3DManager = manager;
    update();
}

void PageCanvas::invalidateStrokeCache()
{
    m_strokeCacheByPage.clear();
    m_strokeCachePageIndex = -1;
}

void PageCanvas::invalidateStrokeCacheForPage(int pageIndex)
{
    if (pageIndex < 0) {
        invalidateStrokeCache();
        return;
    }
    m_strokeCacheByPage.remove(pageIndex);
    if (m_strokeCachePageIndex == pageIndex) {
        m_strokeCachePageIndex = -1;
    }
}

bool PageCanvas::isStrokeToolActive() const
{
    if (m_session == nullptr) {
        return false;
    }
    const StudioTool tool = m_session->activeTool();
    return tool == StudioTool::Pencil || tool == StudioTool::Ink || tool == StudioTool::Eraser;
}

void PageCanvas::ensureStrokeCacheForActivePage()
{
    if (m_session == nullptr) {
        return;
    }
    const PageNode *page = m_session->activePage();
    if (page == nullptr) {
        return;
    }
    const int pageIndex = m_session->activePageIndex();
    if (m_strokeCachePageIndex == pageIndex && m_strokeCacheByPage.contains(pageIndex)) {
        return;
    }
    m_strokeCacheByPage.clear();
    m_strokeCachePageIndex = pageIndex;

    const QRectF pageR = pageRect();
    if (pageR.width() <= 0 || pageR.height() <= 0) {
        return;
    }
    QImage cache(pageR.width(), pageR.height(), QImage::Format_ARGB32_Premultiplied);
    cache.fill(Qt::transparent);

    QPainter painter(&cache);
    painter.setRenderHint(QPainter::Antialiasing, true);

    for (const PanelNode &panel : page->panels) {
        const QRectF panelCanvasRect = canvasRectForNormalizedRect(panel.normalizedRect);
        const QRectF strokeRect(
            panelCanvasRect.left() - pageR.left(),
            panelCanvasRect.top() - pageR.top(),
            panelCanvasRect.width(),
            panelCanvasRect.height());
        if (strokeRect.width() <= 0 || strokeRect.height() <= 0) {
            continue;
        }
        for (const StrokeNode &stroke : panel.strokes) {
            bool layerVisible = true;
            qreal opacity = 1.0;
            LayerBlendMode blendMode = LayerBlendMode::Normal;
            for (const LayerNode &layer : page->layers) {
                if (layer.name == stroke.layerName) {
                    layerVisible = layer.visible;
                    opacity = layer.opacity;
                    blendMode = layer.blendMode;
                    break;
                }
            }
            if (!layerVisible) {
                continue;
            }
            if (blendMode != LayerBlendMode::Normal) {
                switch (blendMode) {
                case LayerBlendMode::Multiply:
                    painter.setCompositionMode(QPainter::CompositionMode_Multiply);
                    break;
                case LayerBlendMode::Screen:
                    painter.setCompositionMode(QPainter::CompositionMode_Screen);
                    break;
                case LayerBlendMode::Overlay:
                    painter.setCompositionMode(QPainter::CompositionMode_Overlay);
                    break;
                case LayerBlendMode::Darken:
                    painter.setCompositionMode(QPainter::CompositionMode_Darken);
                    break;
                case LayerBlendMode::Lighten:
                    painter.setCompositionMode(QPainter::CompositionMode_Lighten);
                    break;
                case LayerBlendMode::ColorDodge:
                    painter.setCompositionMode(QPainter::CompositionMode_ColorDodge);
                    break;
                case LayerBlendMode::ColorBurn:
                    painter.setCompositionMode(QPainter::CompositionMode_ColorBurn);
                    break;
                case LayerBlendMode::HardLight:
                    painter.setCompositionMode(QPainter::CompositionMode_HardLight);
                    break;
                case LayerBlendMode::SoftLight:
                    painter.setCompositionMode(QPainter::CompositionMode_SoftLight);
                    break;
                case LayerBlendMode::Difference:
                    painter.setCompositionMode(QPainter::CompositionMode_Difference);
                    break;
                case LayerBlendMode::Exclusion:
                    painter.setCompositionMode(QPainter::CompositionMode_Exclusion);
                    break;
                default:
                    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
                    break;
                }
            } else {
                painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
            }
            if (opacity < 1.0) {
                StrokeEngine::paintToWithOpacity(painter, stroke, strokeRect, opacity);
            } else {
                StrokeEngine::paintTo(painter, stroke, strokeRect);
            }
        }
    }
    painter.end();
    m_strokeCacheByPage.insert(pageIndex, cache);
}

void PageCanvas::beginStrokeAt(const QPointF &canvasPoint, qreal pressure)
{
    if (m_session == nullptr || !isStrokeToolActive()) {
        return;
    }
    const QRectF pageWidget = widgetFromLayoutTransform().map(pageRect()).boundingRect();
    if (!pageWidget.adjusted(-handleSize(), -handleSize(), handleSize(), handleSize()).contains(canvasPoint)) {
        return;
    }
    const int panelIndex = m_session->panelIndexAt(normalizedPagePoint(canvasPoint));
    if (panelIndex < 0) {
        return;
    }
    m_session->selectPanel(panelIndex);

    QString toolName;
    QColor color;
    switch (m_session->activeTool()) {
    case StudioTool::Pencil:
        toolName = QStringLiteral("Pencil");
        color = m_session->strokeColor().isValid() ? m_session->strokeColor() : QColor("#1a1410");
        break;
    case StudioTool::Ink:
        toolName = QStringLiteral("Ink");
        color = m_session->strokeColor().isValid() ? m_session->strokeColor() : QColor("#000000");
        break;
    case StudioTool::Eraser:
        toolName = QStringLiteral("Eraser");
        color = QColor("#ffffff");
        break;
    default:
        return;
    }
    if (!m_dragGestureOpen) {
        m_session->beginUndoGesture();
        m_dragGestureOpen = true;
    }
    m_session->captureUndoPoint();
    const qreal pressureCurve = m_session->activeBrushPreset().pressureCurve;
    m_session->beginStroke(toolName, color, m_brushSize, QString(), pressureCurve);

    m_inkStabilizer.reset();
    m_inkStabilizer.configureFromSmoothing(m_session->activeBrushPreset().smoothing);
    m_strokeStepTimer.restart();

    const QPointF pageNormStart = normalizedPagePoint(canvasPoint);
    m_perspStrokeOriginNorm = pageNormStart;
    m_perspLockedAxis = -1;
    const PanelNode *ap = m_session->activePanel();
    const QRectF panelRectNorm = ap ? ap->normalizedRect : QRectF(0.0, 0.0, 1.0, 1.0);
    const QPointF localStart = StrokeGeometry::pageNormToPanelLocal(pageNormStart, panelRectNorm);
    m_lastSmoothedPoint = m_inkStabilizer.filter(pageNormStart, 1.0 / 120.0);
    m_hasSmoothedPoint = true;
    m_lastRawStrokeLocal = localStart;
    m_lastRawStrokePressure = pressure;
    m_hasLastRawStrokeLocal = true;
    m_session->appendStrokePoint(localStart, pressure);
    m_dragTarget = DragTarget::Stroke;
    update();
}

void PageCanvas::continueStrokeAt(const QPointF &canvasPoint, qreal pressure)
{
    if (m_dragTarget != DragTarget::Stroke || m_session == nullptr) {
        return;
    }
    QPointF pageNorm = normalizedPagePoint(canvasPoint);
    const PageNode *activePage = m_session->activePage();
    if (activePage != nullptr
        && activePage->perspectiveRuler.enabled
        && activePage->perspectiveRuler.snapStrokes
        && m_session->activeTool() != StudioTool::Eraser) {
        pageNorm = snapPointToPerspectiveRay(m_perspStrokeOriginNorm, pageNorm, activePage->perspectiveRuler, &m_perspLockedAxis);
    }
    const qreal dtSec = m_strokeStepTimer.isValid()
        ? qBound(0.002, static_cast<qreal>(m_strokeStepTimer.restart()) / 1000.0, 0.05)
        : (1.0 / 120.0);
    const QPointF filteredPageNorm = m_inkStabilizer.filter(pageNorm, dtSec);
    const PanelNode *ap = m_session->activePanel();
    const QRectF panelRectNorm = ap ? ap->normalizedRect : QRectF(0.0, 0.0, 1.0, 1.0);
    const QPointF localSmoothed = StrokeGeometry::pageNormToPanelLocal(filteredPageNorm, panelRectNorm);
    m_lastSmoothedPoint = filteredPageNorm;
    m_hasSmoothedPoint = true;
    m_lastRawStrokeLocal = StrokeGeometry::pageNormToPanelLocal(pageNorm, panelRectNorm);
    m_lastRawStrokePressure = pressure;
    m_hasLastRawStrokeLocal = true;
    m_session->appendStrokePoint(localSmoothed, pressure);
    update();
}

QPointF PageCanvas::snapPointToPerspectiveRay(
    const QPointF &originNorm,
    const QPointF &currentNorm,
    const PerspectiveRulerConfig &cfg,
    int *outAxisLocked)
{
    if (!cfg.enabled) {
        return currentNorm;
    }
    const QPointF delta = currentNorm - originNorm;
    const qreal dist = std::hypot(delta.x(), delta.y());
    if (dist < 1.0e-5) {
        return currentNorm;
    }

    auto unitDir = [](const QPointF &v, const QPointF &fallback) -> QPointF {
        const qreal len = std::hypot(v.x(), v.y());
        return (len > 1.0e-5) ? (v / len) : fallback;
    };

    /* Candidate axes in page normalized coords:
     * 0: VP1 ray, 1: VP2 ray (2-pt/3-pt), 2: VP3 ray (3-pt), 3: Vertical (1-pt/2-pt), 4: Horizon Horizontal (1-pt). */
    QPointF rays[5];
    bool validRay[5] = {false, false, false, false, false};

    if (cfg.pointCount >= 1) {
        rays[0] = unitDir(cfg.vp1 - originNorm, QPointF(1.0, 0.0));
        validRay[0] = true;
    }
    if (cfg.pointCount >= 2) {
        rays[1] = unitDir(cfg.vp2 - originNorm, QPointF(-1.0, 0.0));
        validRay[1] = true;
    }
    if (cfg.pointCount == 3) {
        rays[2] = unitDir(cfg.vp3 - originNorm, QPointF(0.0, 1.0));
        validRay[2] = true;
    } else {
        rays[3] = QPointF(0.0, 1.0);
        validRay[3] = true;
    }
    if (cfg.pointCount == 1) {
        rays[4] = QPointF(1.0, 0.0);
        validRay[4] = true;
    }

    int chosenAxis = (outAxisLocked != nullptr) ? *outAxisLocked : -1;
    if (chosenAxis < 0 || chosenAxis >= 5 || !validRay[chosenAxis]) {
        if (dist < 0.008 && outAxisLocked != nullptr) {
            return currentNorm;
        }
        const QPointF deltaDir = delta / dist;
        qreal bestAlign = -1.0;
        int bestIdx = 0;
        for (int a = 0; a < 5; ++a) {
            if (!validRay[a]) {
                continue;
            }
            const qreal align = std::abs(QPointF::dotProduct(deltaDir, rays[a]));
            if (align > bestAlign) {
                bestAlign = align;
                bestIdx = a;
            }
        }
        chosenAxis = bestIdx;
        if (outAxisLocked != nullptr) {
            *outAxisLocked = chosenAxis;
        }
    }

    const QPointF axisDir = rays[chosenAxis];
    const qreal proj = QPointF::dotProduct(delta, axisDir);
    return originNorm + axisDir * proj;
}

void PageCanvas::endStroke()
{
    if (m_dragTarget != DragTarget::Stroke) {
        return;
    }
    const auto gestureScope = qScopeGuard([this]() { closeDragGesture(); });
    Q_UNUSED(gestureScope);
    if (m_session != nullptr && m_hasLastRawStrokeLocal) {
        m_session->appendStrokePoint(m_lastRawStrokeLocal, m_lastRawStrokePressure);
    }
    m_hasLastRawStrokeLocal = false;
    if (m_session != nullptr) {
        m_session->endStroke();
    }
    m_dragTarget = DragTarget::None;
    m_hasSmoothedPoint = false;
    update();
}


void PageCanvas::closeDragGesture()
{
    if (m_dragGestureOpen) {
        if (m_session) {
            m_session->endUndoGesture();
        }
        m_dragGestureOpen = false;
    }
}

void PageCanvas::cancelStroke()
{
    if (m_dragTarget == DragTarget::Stroke) {
        closeDragGesture();
    }
    m_hasLastRawStrokeLocal = false;

    if (m_dragTarget == DragTarget::Stroke && m_session != nullptr) {
        m_session->cancelStroke();
    }
    m_dragTarget = DragTarget::None;
    m_hasSmoothedPoint = false;
    update();
}

qreal PageCanvas::distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const qreal lenSq = QPointF::dotProduct(ab, ab);
    if (lenSq <= 0.0) {
        return QLineF(p, a).length();
    }
    const qreal t = qBound(0.0, QPointF::dotProduct(p - a, ab) / lenSq, 1.0);
    const QPointF projection = a + t * ab;
    return QLineF(p, projection).length();
}

void PageCanvas::hitTestStrokeAt(const QPointF &canvasPoint, int &outPanelIndex, int &outStrokeIndex) const
{
    outPanelIndex = -1;
    outStrokeIndex = -1;
    if (m_session == nullptr) {
        return;
    }
    const PageNode *activePage = m_session->activePage();
    if (activePage == nullptr) {
        return;
    }
    const QPointF normalized = normalizedPagePoint(canvasPoint);
    const int panelIndex = m_session->panelIndexAt(normalized);
    if (panelIndex < 0 || panelIndex >= activePage->panels.size()) {
        return;
    }
    const PanelNode &panel = activePage->panels[panelIndex];
    constexpr qreal hitRadius = 0.018;
    qreal bestDistance = hitRadius;
    int bestStroke = -1;
    for (int s = 0; s < panel.strokes.size(); ++s) {
        const StrokeNode &stroke = panel.strokes[s];
        if (stroke.points.size() == 1) {
            if (QLineF(normalized, StrokeGeometry::panelLocalToPageNorm(stroke.points.first().position, panel.normalizedRect)).length() < bestDistance) {
                bestDistance = QLineF(normalized, StrokeGeometry::panelLocalToPageNorm(stroke.points.first().position, panel.normalizedRect)).length();
                bestStroke = s;
            }
        } else {
            for (int i = 0; i < stroke.points.size() - 1; ++i) {
                const qreal d = distanceToSegment(normalized, StrokeGeometry::panelLocalToPageNorm(stroke.points[i].position, panel.normalizedRect), StrokeGeometry::panelLocalToPageNorm(stroke.points[i + 1].position, panel.normalizedRect));
                if (d < bestDistance) {
                    bestDistance = d;
                    bestStroke = s;
                }
            }
        }
    }
    if (bestStroke >= 0) {
        outPanelIndex = panelIndex;
        outStrokeIndex = bestStroke;
    }
}

void PageCanvas::clearStrokeSelection()
{
    if (m_selectedStrokePanel != -1 || m_selectedStrokeIndex != -1
        || m_hoveredStrokePanel != -1 || m_hoveredStrokeIndex != -1) {
        m_selectedStrokePanel = -1;
        m_selectedStrokeIndex = -1;
        m_hoveredStrokePanel = -1;
        m_hoveredStrokeIndex = -1;
        update();
    }
}

void PageCanvas::drawStrokeSelectionOverlay(QPainter &painter) const
{
    if (m_session == nullptr) {
        return;
    }
    const PageNode *activePage = m_session->activePage();
    if (activePage == nullptr) {
        return;
    }
    auto drawOutline = [&](int panelIndex, int strokeIndex, const QColor &color, int width, Qt::PenStyle style) {
        if (panelIndex < 0 || panelIndex >= activePage->panels.size()) {
            return;
        }
        const PanelNode &panel = activePage->panels[panelIndex];
        if (strokeIndex < 0 || strokeIndex >= panel.strokes.size()) {
            return;
        }
        const StrokeNode &stroke = panel.strokes[strokeIndex];
        const QRectF localB = stroke.normalizedRect.isValid() && !stroke.normalizedRect.isEmpty()
            ? stroke.normalizedRect
            : StrokeEngine::boundingBox(stroke).adjusted(-0.01, -0.01, 0.01, 0.01);
        const QRectF pageNormB = StrokeGeometry::panelBBoxToPageNorm(localB, panel.normalizedRect);
        const QRectF canvasRect = widgetRectForPageNorm(pageNormB);
        QPen pen(color, width);
        pen.setStyle(style);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(canvasRect);
    };
    drawOutline(m_hoveredStrokePanel, m_hoveredStrokeIndex, QColor(58, 160, 255, 200), 1, Qt::SolidLine);
    drawOutline(m_selectedStrokePanel, m_selectedStrokeIndex, QColor(255, 138, 58, 230), 2, Qt::DashLine);

    /* Wave 15A: Interactive Bezier / Stroke control-point handles on the selected stroke */
    if (m_selectedStrokePanel >= 0 && m_selectedStrokePanel < activePage->panels.size()) {
        const PanelNode &panel = activePage->panels[m_selectedStrokePanel];
        if (m_selectedStrokeIndex >= 0 && m_selectedStrokeIndex < panel.strokes.size()) {
            const StrokeNode &st = panel.strokes[m_selectedStrokeIndex];
            const int nPts = static_cast<int>(st.points.size());
            const int step = std::max(1, nPts / 12);
            painter.save();
            for (int i = 0; i < nPts; i += step) {
                const QPointF pNorm = StrokeGeometry::panelLocalToPageNorm(st.points[i].position, panel.normalizedRect);
                const QPointF wPt = mapPageNormalizedToWidget(pNorm);
                const bool isDragged = (m_dragTarget == DragTarget::StrokeNode && m_dragStrokeNodeIdx == i);
                painter.setPen(QPen(QColor("#0f131b"), 1.5));
                painter.setBrush(isDragged ? QColor("#e11d48") : QColor("#38bdf8"));
                painter.drawEllipse(wPt, isDragged ? 5.5 : 4.2, isDragged ? 5.5 : 4.2);
            }
            if (nPts > 1 && ((nPts - 1) % step) != 0) {
                const QPointF pNorm = StrokeGeometry::panelLocalToPageNorm(st.points.last().position, panel.normalizedRect);
                const QPointF wPt = mapPageNormalizedToWidget(pNorm);
                painter.setPen(QPen(QColor("#0f131b"), 1.5));
                painter.setBrush(QColor("#38bdf8"));
                painter.drawEllipse(wPt, 4.2, 4.2);
            }
            painter.restore();
        }
    }
}

int PageCanvas::hitTestSelectedStrokeNode(const QPointF &widgetPoint) const
{
    if (!m_session || m_selectedStrokePanel < 0 || m_selectedStrokeIndex < 0) return -1;
    const PageNode *activePage = m_session->activePage();
    if (!activePage || m_selectedStrokePanel >= activePage->panels.size()) return -1;
    const PanelNode &panel = activePage->panels[m_selectedStrokePanel];
    if (m_selectedStrokeIndex >= panel.strokes.size()) return -1;
    const StrokeNode &st = panel.strokes[m_selectedStrokeIndex];
    const int nPts = static_cast<int>(st.points.size());
    const int step = std::max(1, nPts / 12);
    int bestIdx = -1;
    qreal bestDist = 11.0;
    for (int i = 0; i < nPts; i += step) {
        const QPointF wPt = mapPageNormalizedToWidget(StrokeGeometry::panelLocalToPageNorm(st.points[i].position, panel.normalizedRect));
        const qreal d = QLineF(widgetPoint, wPt).length();
        if (d < bestDist) {
            bestDist = d;
            bestIdx = i;
        }
    }
    if (nPts > 1) {
        const QPointF wPt = mapPageNormalizedToWidget(StrokeGeometry::panelLocalToPageNorm(st.points.last().position, panel.normalizedRect));
        const qreal d = QLineF(widgetPoint, wPt).length();
        if (d < bestDist) {
            bestIdx = nPts - 1;
        }
    }
    return bestIdx;
}

bool PageCanvas::beginFreeTransform()
{
    if (!m_session || !m_session->hasSelection()) return false;
    const QRectF r = m_session->selectionState().normalizedRect.normalized();
    if (r.width() < 1e-4 || r.height() < 1e-4) return false;
    m_freeTransformActive = true;
    m_ftBaseRectNorm = r;
    m_ftScaleX = 1.0;
    m_ftScaleY = 1.0;
    m_ftRotDeg = 0.0;
    m_ftTranslateNorm = QPointF(0.0, 0.0);
    update();
    return true;
}

bool PageCanvas::commitFreeTransform()
{
    if (!m_freeTransformActive || !m_session) return false;
    const bool ok = m_session->applyFreeTransformToSelection(m_ftScaleX, m_ftScaleY, m_ftRotDeg, m_ftTranslateNorm);
    m_freeTransformActive = false;
    update();
    return ok;
}

void PageCanvas::cancelFreeTransform()
{
    if (!m_freeTransformActive) return;
    m_freeTransformActive = false;
    update();
}

void PageCanvas::setShowRenderDiffOverlay(bool enabled)
{
    if (m_showRenderDiffOverlay != enabled) {
        m_showRenderDiffOverlay = enabled;
        update();
    }
}

void PageCanvas::setUseBlend2DCanvas(bool enabled)
{
    if (m_useBlend2DCanvas != enabled) {
        m_useBlend2DCanvas = enabled;
        invalidateStrokeCache();
        update();
    }
}

bool PageCanvas::triggerMagicWandAt(const QPointF &widgetPoint, qreal tolerance)
{
    if (!m_session) return false;
    const PageNode *pg = m_session->activePage();
    if (!pg) return false;
    const QPointF normPt = normalizedPagePoint(widgetPoint);
    QImage rendered(512, 720, QImage::Format_RGBA8888);
    rendered.fill(Qt::white);
    QPainter p(&rendered);
    PageRenderOptions ro;
    ro.forExport = false;
    ro.burnText = false;
    ro.showGuidesAndMeta = false;
    ro.panel3DManager = m_panel3DManager;
    ro.blobsRootPath = m_panel3DManager ? m_panel3DManager->projectBlobsRoot() : QString();
    PageRenderer::renderPage(p, *pg, QRectF(0, 0, rendered.width(), rendered.height()), ro);
    p.end();
    const bool ok = m_session->magicWandSelectAt(rendered, normPt, tolerance);
    update();
    return ok;
}

void PageCanvas::drawFreeTransformOverlay(QPainter &painter) const
{
    if (!m_freeTransformActive) return;
    const QPointF c = m_ftBaseRectNorm.center() + m_ftTranslateNorm;
    const qreal hw = m_ftBaseRectNorm.width() * 0.5 * m_ftScaleX;
    const qreal hh = m_ftBaseRectNorm.height() * 0.5 * m_ftScaleY;
    const qreal rad = qDegreesToRadians(m_ftRotDeg);
    const qreal cs = std::cos(rad), sn = std::sin(rad);
    auto mapCorner = [&](qreal dx, qreal dy) -> QPointF {
        const QPointF pn(c.x() + dx * cs - dy * sn, c.y() + dx * sn + dy * cs);
        return mapPageNormalizedToWidget(pn);
    };

    const QPointF tl = mapCorner(-hw, -hh);
    const QPointF tr = mapCorner( hw, -hh);
    const QPointF br = mapCorner( hw,  hh);
    const QPointF bl = mapCorner(-hw,  hh);
    const QPointF topMid = (tl + tr) * 0.5;
    const QPointF rotHandle = mapCorner(0.0, -hh - 0.045);

    painter.save();
    painter.setPen(QPen(QColor("#e11d48"), 2.0));
    painter.setBrush(QColor(225, 29, 72, 24));
    painter.drawPolygon(QPolygonF{tl, tr, br, bl});

    /* Rotation lollipop handle */
    painter.drawLine(topMid, rotHandle);
    painter.setPen(QPen(QColor("#0f131b"), 1.5));
    painter.setBrush(QColor("#f43f5e"));
    painter.drawEllipse(rotHandle, 6.0, 6.0);

    /* 8 scale corner & midpoint handles */
    const QList<QPointF> handles = {tl, topMid, tr, (tr + br) * 0.5, br, (br + bl) * 0.5, bl, (bl + tl) * 0.5};
    painter.setBrush(QColor("#ffffff"));
    painter.setPen(QPen(QColor("#e11d48"), 1.6));
    for (const QPointF &hp : handles) {
        painter.drawRect(QRectF(hp.x() - 4.5, hp.y() - 4.5, 9.0, 9.0));
    }

    /* Live HUD badge */
    const QString hud = QStringLiteral("Free Transform · S:%1%×%2% · R:%3° · Enter=Apply / Esc=Cancel")
        .arg(qRound(m_ftScaleX * 100.0)).arg(qRound(m_ftScaleY * 100.0)).arg(m_ftRotDeg, 0, 'f', 1);
    const QRectF hudR(tl.x(), tl.y() - 32.0, 340.0, 22.0);
    painter.fillRect(hudR, QColor(15, 19, 27, 225));
    painter.setPen(QColor("#f8fafc"));
    painter.setFont(QFont(QStringLiteral("Segoe UI"), 8, QFont::DemiBold));
    painter.drawText(hudR.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, hud);
    painter.restore();
}

void PageCanvas::setViewMode(CanvasViewMode mode)
{
    if (m_viewMode != mode) {
        m_viewMode = mode;
        update();
    }
}

bool PageCanvas::computeSpreadLayout(int &outLeftPageIdx, int &outRightPageIdx, QRectF &outLeftRect, QRectF &outRightRect) const
{
    if (m_viewMode != CanvasViewMode::TwoPageSpread || m_session == nullptr || m_session->document().pages.size() < 2) {
        return false;
    }
    const int pageCount = static_cast<int>(m_session->document().pages.size());
    const int cur = std::clamp(m_session->activePageIndex(), 0, pageCount - 1);
    const int pairStart = (cur / 2) * 2;
    const int p0 = pairStart;
    const int p1 = (pairStart + 1 < pageCount) ? (pairStart + 1) : -1;

    if (m_session->readingDirection() == ReadingDirection::Rtl && p1 >= 0) {
        outLeftPageIdx = p1;
        outRightPageIdx = p0;
    } else {
        outLeftPageIdx = p0;
        outRightPageIdx = p1;
    }

    const qreal spreadW = std::max<qreal>(240.0, width() * 0.84);
    const qreal h = std::max<qreal>(180.0, height() - 84.0);
    const qreal gap = 14.0;
    const qreal eachW = (spreadW - gap) * 0.5;
    const qreal leftX = (width() - spreadW) * 0.5;
    outLeftRect = QRectF(leftX, 42.0, eachW, h);
    outRightRect = QRectF(leftX + eachW + gap, 42.0, eachW, h);
    return true;
}

QRectF PageCanvas::pageRect() const
{
    int lIdx = -1;
    int rIdx = -1;
    QRectF lRect;
    QRectF rRect;
    if (computeSpreadLayout(lIdx, rIdx, lRect, rRect)) {
        const int cur = m_session ? m_session->activePageIndex() : 0;
        if (cur == rIdx && rIdx >= 0) {
            return rRect;
        }
        return lRect;
    }
    return QRectF(width() * 0.24, 42.0, width() * 0.52, height() - 84.0);
}

QPointF PageCanvas::toLayoutCoords(const QPointF &canvasPoint) const
{
    return widgetFromLayoutTransform().inverted().map(canvasPoint);
}

QTransform PageCanvas::viewRotationFlipTransform() const
{
    QTransform t;
    const QRectF r = pageRect();
    if (!m_session || r.isEmpty()) {
        return t;
    }
    const StudioViewState &v = m_session->document().view;
    t.translate(r.center().x(), r.center().y());
    t.rotate(v.canvasRotation);
    t.scale(v.canvasFlippedH ? -1.0 : 1.0, v.canvasFlippedV ? -1.0 : 1.0);
    t.translate(-r.center().x(), -r.center().y());
    return t;
}

QTransform PageCanvas::widgetFromLayoutTransform() const
{
    QTransform t;
    t.translate(m_panOffset.x(), m_panOffset.y());
    t.scale(m_zoom, m_zoom);
    return t * viewRotationFlipTransform();
}

QRectF PageCanvas::widgetRectForPageNorm(const QRectF &pageNormRect) const
{
    const QRectF page = pageRect();
    const QRectF layoutRect(
        page.left() + pageNormRect.left() * page.width(),
        page.top() + pageNormRect.top() * page.height(),
        pageNormRect.width() * page.width(),
        pageNormRect.height() * page.height());
    return widgetFromLayoutTransform().map(layoutRect).boundingRect();
}

QPointF PageCanvas::normalizedPagePoint(const QPointF &canvasPoint) const
{
    const QPointF layout = toLayoutCoords(canvasPoint);
    const QRectF page = pageRect();
    return QPointF(
        (layout.x() - page.left()) / page.width(),
        (layout.y() - page.top()) / page.height());
}

QPointF PageCanvas::mapWidgetToPageNormalized(const QPointF &widgetPoint) const
{
    return normalizedPagePoint(widgetPoint);
}

QPointF PageCanvas::mapPageNormalizedToWidget(const QPointF &pageNorm) const
{
    const QRectF page = pageRect();
    const QPointF layoutPt(page.left() + pageNorm.x() * page.width(), page.top() + pageNorm.y() * page.height());
    return widgetFromLayoutTransform().map(layoutPt);
}

QPointF PageCanvas::snapNormalizedPoint(const QPointF &normalizedPoint) const
{
    if (m_session == nullptr) {
        return normalizedPoint;
    }
    const StudioViewState view = m_session->document().view;
    if (!view.snapToGrid) {
        return normalizedPoint;
    }
    const qreal spacing = view.gridSpacing;
    return QPointF(
        qRound(normalizedPoint.x() / spacing) * spacing,
        qRound(normalizedPoint.y() / spacing) * spacing);
}

void PageCanvas::setZoom(qreal zoom, const QPointF &anchorCanvasPos)
{
    const qreal newZoom = qBound(0.25, zoom, 4.0);
    if (qFuzzyCompare(newZoom, m_zoom)) {
        return;
    }
    const QPointF viewLayoutPt(
        (anchorCanvasPos.x() - m_panOffset.x()) / m_zoom,
        (anchorCanvasPos.y() - m_panOffset.y()) / m_zoom);
    m_zoom = newZoom;
    m_panOffset = QPointF(
        anchorCanvasPos.x() - viewLayoutPt.x() * m_zoom,
        anchorCanvasPos.y() - viewLayoutPt.y() * m_zoom);
    Q_EMIT zoomChanged(m_zoom);
    Q_EMIT viewportChanged();
    update();
}

void PageCanvas::resetView()
{
    m_zoom = 1.0;
    m_panOffset = QPointF(0.0, 0.0);
    Q_EMIT zoomChanged(m_zoom);
    Q_EMIT viewportChanged();
    update();
}

void PageCanvas::setPanOffset(const QPointF &offset)
{
    m_panOffset = offset;
    Q_EMIT viewportChanged();
    update();
}

QRectF PageCanvas::visibleNormalizedPageRect() const
{
    const QRectF page = pageRect();
    if (page.isEmpty()) {
        return QRectF(0.0, 0.0, 1.0, 1.0);
    }
    const QPointF topLeft = normalizedPagePoint(QPointF(0.0, 0.0));
    const QPointF botRight = normalizedPagePoint(QPointF(width(), height()));
    return QRectF(topLeft, botRight).normalized();
}

void PageCanvas::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    Q_EMIT viewportChanged();
}

QRectF PageCanvas::canvasRectForNormalizedRect(const QRectF &normalizedRect) const
{
    const QRectF page = pageRect();
    return QRectF(
        page.left() + normalizedRect.left() * page.width(),
        page.top() + normalizedRect.top() * page.height(),
        normalizedRect.width() * page.width(),
        normalizedRect.height() * page.height());
}

QRectF PageCanvas::selectedNormalizedRect() const
{
    if (m_session == nullptr) {
        return QRectF();
    }

    if (const SceneObjectNode *object = m_session->activeObject(); object != nullptr) {
        return object->normalizedRect;
    }

    if (const SpeechBalloonNode *balloon = m_session->activeBalloon(); balloon != nullptr) {
        return balloon->normalizedRect;
    }

    if (const PanelNode *panel = m_session->activePanel(); panel != nullptr) {
        return panel->normalizedRect;
    }

    return QRectF();
}

PageCanvas::ResizeHandle PageCanvas::resizeHandleAt(const QPointF &canvasPoint) const
{
    if (m_session == nullptr || m_session->activeTool() != StudioTool::Select) {
        return ResizeHandle::None;
    }

    const QRectF selectedRect = widgetRectForPageNorm(selectedNormalizedRect());
    if (!selectedRect.isValid() || selectedRect.isEmpty()) {
        return ResizeHandle::None;
    }

    const ResizeHandle handles[] = {
        ResizeHandle::TopLeft,
        ResizeHandle::Top,
        ResizeHandle::TopRight,
        ResizeHandle::Right,
        ResizeHandle::BottomRight,
        ResizeHandle::Bottom,
        ResizeHandle::BottomLeft,
        ResizeHandle::Left
    };

    for (ResizeHandle handle : handles) {
        if (handleRect(selectedRect, handle).adjusted(-2.0, -2.0, 2.0, 2.0).contains(canvasPoint)) {
            return handle;
        }
    }

    return ResizeHandle::None;
}

QRectF PageCanvas::resizedRectFromDrag(const QPointF &normalizedPoint) const
{
    QRectF rect = m_resizeStartRect;

    switch (m_resizeHandle) {
    case ResizeHandle::TopLeft:
        rect.setTopLeft(normalizedPoint);
        break;
    case ResizeHandle::Top:
        rect.setTop(normalizedPoint.y());
        break;
    case ResizeHandle::TopRight:
        rect.setTopRight(normalizedPoint);
        break;
    case ResizeHandle::Right:
        rect.setRight(normalizedPoint.x());
        break;
    case ResizeHandle::BottomRight:
        rect.setBottomRight(normalizedPoint);
        break;
    case ResizeHandle::Bottom:
        rect.setBottom(normalizedPoint.y());
        break;
    case ResizeHandle::BottomLeft:
        rect.setBottomLeft(normalizedPoint);
        break;
    case ResizeHandle::Left:
        rect.setLeft(normalizedPoint.x());
        break;
    case ResizeHandle::None:
        break;
    }

    return rect.normalized();
}

void PageCanvas::drawResizeHandles(QPainter &painter, const QRectF &canvasRect) const
{
    const ResizeHandle handles[] = {
        ResizeHandle::TopLeft,
        ResizeHandle::Top,
        ResizeHandle::TopRight,
        ResizeHandle::Right,
        ResizeHandle::BottomRight,
        ResizeHandle::Bottom,
        ResizeHandle::BottomLeft,
        ResizeHandle::Left
    };

    painter.save();
    QPen outlinePen(MangaTheme::HandleOutline, 1);
    painter.setPen(outlinePen);
    painter.setBrush(MangaTheme::HandleFill);
    for (ResizeHandle handle : handles) {
        painter.drawRect(handleRect(canvasRect, handle));
    }
    painter.restore();
}

void PageCanvas::drawTemplateEditBanner(QPainter &painter) const
{
    if (m_session == nullptr || !m_session->isTemplateEditMode()) {
        return;
    }
    const QRectF page = pageRect();
    const QRectF bannerRect(page.left(), page.bottom() + 6.0, page.width(), 26.0);

    painter.save();
    painter.fillRect(bannerRect, QColor(201, 109, 45, 220));
    painter.setPen(MangaTheme::TemplateBannerText);
    QFont bannerFont = painter.font();
    bannerFont.setPointSize(10);
    bannerFont.setBold(true);
    painter.setFont(bannerFont);
    painter.drawText(bannerRect.adjusted(12.0, 0.0, -12.0, 0.0), Qt::AlignVCenter | Qt::AlignLeft,
        QStringLiteral("Customizing template  -  drag to add panel  -  Delete to remove  -  Esc to exit  -  Ctrl+S to save as custom"));
    painter.restore();
}

void PageCanvas::populateTemplateContextMenu(QMenu &menu)
{
    QAction *apply = menu.addAction(QStringLiteral("Apply panel template..."));
    QObject::connect(apply, &QAction::triggered, this, &PageCanvas::requestApplyPanelTemplate);

    if (m_session != nullptr && m_session->isTemplateEditMode()) {
        QAction *saveAs = menu.addAction(QStringLiteral("Save current layout as custom..."));
        QObject::connect(saveAs, &QAction::triggered, this, &PageCanvas::requestSaveAsCustom);
        QAction *exit = menu.addAction(QStringLiteral("Exit customize mode"));
        QObject::connect(exit, &QAction::triggered, this, &PageCanvas::requestExitTemplateEdit);
    } else if (m_session != nullptr && !m_session->document().pages.isEmpty()
        && !m_session->activePage()->templateLibraryId.isEmpty()) {
        QAction *customize = menu.addAction(QStringLiteral("Customize current layout..."));
        QObject::connect(customize, &QAction::triggered, this, &PageCanvas::requestCustomizeCurrentLayout);
    }
}

void PageCanvas::paintEvent(QPaintEvent *event)
{
    MS_PROFILE_SCOPE(QStringLiteral("PageCanvas::paintEvent"));
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    painter.fillRect(rect(), MangaTheme::CanvasBackground);
    {
        painter.save();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 16));
        const int step = 24;
        for (int y = 12; y < height(); y += step) {
            for (int x = 12; x < width(); x += step) {
                painter.drawEllipse(QPointF(x, y), 1.0, 1.0);
            }
        }
        painter.restore();
    }

    painter.save();
    painter.setTransform(widgetFromLayoutTransform());

    const QRectF page = pageRect();
    const qreal bleedMm = m_session ? m_session->document().pageSpec.bleedMm : 3.0;
    const qreal safeMm = m_session ? m_session->document().pageSpec.safeMarginMm : 5.0;
    const qreal pageWmm = m_session ? qMax(1.0, m_session->document().pageSpec.trimWidthMm) : 127.0;
    const qreal pxPerMmCanvas = page.width() / pageWmm;
    const qreal bleedPx = qMax(6.0, bleedMm * pxPerMmCanvas);
    const qreal safePx = qMax(8.0, safeMm * pxPerMmCanvas);
    const QRectF bleedRect = page.adjusted(-bleedPx, -bleedPx, bleedPx, bleedPx);
    const QRectF safeRect = page.adjusted(safePx, safePx, -safePx, -safePx);

    const StudioViewState view = m_session != nullptr ? m_session->document().view : StudioViewState{};

    if (view.showBleed) {
        QPen bleedPen(MangaTheme::BleedGuide);
        bleedPen.setWidth(1);
        bleedPen.setStyle(Qt::DashLine);
        painter.setPen(bleedPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(bleedRect);
        QFont guideFont = painter.font();
        guideFont.setPointSize(7);
        painter.setFont(guideFont);
        painter.setPen(MangaTheme::GuideLabel);
        painter.drawText(bleedRect.adjusted(3.0, 2.0, -3.0, -2.0), Qt::AlignLeft | Qt::AlignTop, "BLEED");
    }

    if (view.showSafe) {
        QPen safePen(MangaTheme::SafeGuide);
        safePen.setWidth(1);
        safePen.setStyle(Qt::DashLine);
        painter.setPen(safePen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(safeRect);
        QFont guideFont = painter.font();
        guideFont.setPointSize(7);
        painter.setFont(guideFont);
        painter.setPen(MangaTheme::GuideLabel);
        painter.drawText(safeRect.adjusted(3.0, 2.0, -3.0, -2.0), Qt::AlignRight | Qt::AlignBottom, "SAFE");
    }

    if (view.showRulers) {
        QPen trimPen(MangaTheme::TrimGuide);
        trimPen.setWidth(2);
        trimPen.setStyle(Qt::SolidLine);
        painter.setPen(trimPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(page);
        QFont guideFont = painter.font();
        guideFont.setPointSize(7);
        painter.setFont(guideFont);
        painter.setPen(MangaTheme::GuideLabel);
        painter.drawText(page.adjusted(3.0, 2.0, -3.0, -2.0), Qt::AlignLeft | Qt::AlignBottom, "TRIM");
    }

    /* Multi-pass soft drop shadow under the B4 manuscript sheet */
    for (int s = 3; s >= 1; --s) {
        const qreal spread = s * 5.0;
        painter.fillRect(page.adjusted(-spread * 0.45, -spread * 0.25, spread, spread * 1.15),
                         QColor(0, 0, 0, 26 + (4 - s) * 14));
    }

    painter.fillRect(page, MangaTheme::PageBackground);

    QPen framePen(MangaTheme::PageFrame);
    framePen.setWidth(2);
    painter.setPen(framePen);
    painter.drawRect(page);

    /* Authentic Japanese B4 Tombo corner & center crop marks */
    if (view.showBleed || view.showRulers) {
        painter.save();
        painter.setPen(QPen(QColor(148, 163, 184, 175), 1.0));
        const qreal mark = 14.0;
        const qreal gap = 4.0;
        auto drawCornerTombo = [&](const QPointF &pt, qreal sx, qreal sy) {
            painter.drawLine(QPointF(pt.x(), pt.y() + sy * gap), QPointF(pt.x(), pt.y() + sy * (gap + mark)));
            painter.drawLine(QPointF(pt.x() + sx * gap, pt.y()), QPointF(pt.x() + sx * (gap + mark), pt.y()));
        };
        drawCornerTombo(page.topLeft(), -1.0, -1.0);
        drawCornerTombo(page.topRight(), 1.0, -1.0);
        drawCornerTombo(page.bottomLeft(), -1.0, 1.0);
        drawCornerTombo(page.bottomRight(), 1.0, 1.0);
        const QPointF c = page.center();
        painter.drawLine(QPointF(c.x(), page.top() - 20.0), QPointF(c.x(), page.top() - 6.0));
        painter.drawLine(QPointF(c.x(), page.bottom() + 6.0), QPointF(c.x(), page.bottom() + 20.0));
        painter.drawLine(QPointF(page.left() - 20.0, c.y()), QPointF(page.left() - 6.0, c.y()));
        painter.drawLine(QPointF(page.right() + 6.0, c.y()), QPointF(page.right() + 20.0, c.y()));
        painter.restore();
    }

    if (view.showGrid) {
        QPen gridPen(QColor(121, 127, 138, 40), 1, Qt::DotLine);
        painter.setPen(gridPen);
        painter.setBrush(Qt::NoBrush);
        const qreal spacing = view.gridSpacing * page.width();
        const qreal startX = page.left();
        const qreal startY = page.top();
        for (qreal x = startX; x <= page.right(); x += spacing) {
            painter.drawLine(QPointF(x, page.top()), QPointF(x, page.bottom()));
        }
        for (qreal y = startY; y <= page.bottom(); y += spacing) {
            painter.drawLine(QPointF(page.left(), y), QPointF(page.right(), y));
        }
    }

    const PageNode *activePage = m_session != nullptr ? m_session->activePage() : nullptr;
    const int selectedPanelIndex = m_session != nullptr ? m_session->activePanelIndex() : -1;
    const int selectedBalloonIndex = m_session != nullptr ? m_session->activeBalloonIndex() : -1;
    const int selectedObjectIndex = m_session != nullptr ? m_session->activeObjectIndex() : -1;

    /* Shared Canvas & Export PageRenderer draws panels, screentones, 3D LT stage,
     * placed objects, committed brush strokes, panel frames, and all 12 balloon types. */
    if (activePage != nullptr) {
        int spreadLeftIdx = -1;
        int spreadRightIdx = -1;
        QRectF spreadLeftRect;
        QRectF spreadRightRect;
        if (computeSpreadLayout(spreadLeftIdx, spreadRightIdx, spreadLeftRect, spreadRightRect)) {
            const int curIdx = m_session->activePageIndex();
            const int partnerIdx = (curIdx == spreadLeftIdx) ? spreadRightIdx : spreadLeftIdx;
            const QRectF &partnerRect = (curIdx == spreadLeftIdx) ? spreadRightRect : spreadLeftRect;
            if (partnerIdx >= 0 && partnerIdx < m_session->document().pages.size()) {
                painter.fillRect(partnerRect, MangaTheme::PageBackground);
                PageRenderOptions partnerOpts;
                partnerOpts.view = &view;
                partnerOpts.screentoneLibrary = m_session->screentoneLibrary();
                partnerOpts.balloonStyleLibrary = m_session->balloonStyleLibrary();
                partnerOpts.textStyleLibrary = m_session->textStyleLibrary();
                partnerOpts.panel3DManager = m_panel3DManager;
                partnerOpts.pageWidthMm = m_session->document().pageSpec.trimWidthMm;
                partnerOpts.pageHeightMm = m_session->document().pageSpec.trimHeightMm;
                partnerOpts.materialAssets = &m_session->document().materialAssets;
                partnerOpts.blobsRootPath = m_panel3DManager ? m_panel3DManager->projectBlobsRoot() : QString();
                partnerOpts.useBlend2DCanvas = m_useBlend2DCanvas;
                partnerOpts.forExport = false;
                partnerOpts.burnText = true;
                partnerOpts.showGuidesAndMeta = false;
                PageRenderer::renderPage(painter, m_session->document().pages[partnerIdx], partnerRect, partnerOpts);
                painter.save();
                painter.setPen(QPen(QColor(110, 114, 124), 1));
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(partnerRect);
                painter.restore();
            }
            const QRectF spineRect(spreadLeftRect.right(), spreadLeftRect.top(), spreadRightRect.left() - spreadLeftRect.right(), spreadLeftRect.height());
            painter.fillRect(spineRect, QColor(42, 44, 52, 190));
        }

        PageRenderOptions renderOpts;
        renderOpts.view = &view;
        renderOpts.screentoneLibrary = m_session->screentoneLibrary();
        renderOpts.balloonStyleLibrary = m_session->balloonStyleLibrary();
        renderOpts.textStyleLibrary = m_session->textStyleLibrary();
        renderOpts.panel3DManager = m_panel3DManager;
        renderOpts.pageWidthMm = m_session->document().pageSpec.trimWidthMm;
        renderOpts.pageHeightMm = m_session->document().pageSpec.trimHeightMm;
        renderOpts.materialAssets = &m_session->document().materialAssets;
        renderOpts.blobsRootPath = m_panel3DManager ? m_panel3DManager->projectBlobsRoot() : QString();
        renderOpts.useBlend2DCanvas = m_useBlend2DCanvas;
        renderOpts.forExport = false;
        renderOpts.burnText = true;
        renderOpts.showGuidesAndMeta = true;
        renderOpts.activePanelIndex = selectedPanelIndex;
        renderOpts.activeBalloonIndex = selectedBalloonIndex;
        if (view.softProofCmyk) {
            const int pw = qBound(64, qRound(page.width()), 2400);
            const int ph = qBound(64, qRound(page.height()), 3200);
            QImage pageBuf(pw, ph, QImage::Format_RGBA8888);
            pageBuf.fill(Qt::white);
            {
                QPainter bp(&pageBuf);
                bp.setRenderHint(QPainter::Antialiasing, true);
                PageRenderer::renderPage(bp, *activePage, QRectF(0.0, 0.0, pw, ph), renderOpts);
            }
            const ColorManager::SoftProofResult proof = ColorManager::softProofToSrgb(
                pageBuf,
                view.softProofIccPath,
                view.gamutWarning);
            painter.drawImage(page, proof.image.isNull() ? pageBuf : proof.image);
            painter.save();
            const QString badge = view.gamutWarning
                ? QStringLiteral("CMYK SOFT-PROOF + GAMUT (%1 px)").arg(proof.outOfGamutPixels)
                : QStringLiteral("CMYK SOFT-PROOF");
            QFont bf(QStringLiteral("Segoe UI"), 8, QFont::Bold);
            painter.setFont(bf);
            const QRectF pill(page.left() + 8.0, page.top() + 8.0, 220.0, 20.0);
            painter.setBrush(QColor(22, 24, 30, 210));
            painter.setPen(QPen(view.gamutWarning ? QColor(128, 255, 0) : QColor(220, 61, 52), 1.0));
            painter.drawRoundedRect(pill, 4.0, 4.0);
            painter.setPen(QColor(240, 244, 248));
            painter.drawText(pill, Qt::AlignCenter, badge);
            painter.restore();
        } else {
            PageRenderer::renderPage(painter, *activePage, page, renderOpts);
        }

        /* Re-apply subtle page grid over white sheet when enabled */
        if (view.showGrid) {
            QPen gridPen(QColor(121, 127, 138, 40), 1, Qt::DotLine);
            painter.setPen(gridPen);
            painter.setBrush(Qt::NoBrush);
            const qreal spacing = view.gridSpacing * page.width();
            for (qreal x = page.left(); x <= page.right(); x += spacing) {
                painter.drawLine(QPointF(x, page.top()), QPointF(x, page.bottom()));
            }
            for (qreal y = page.top(); y <= page.bottom(); y += spacing) {
                painter.drawLine(QPointF(page.left(), y), QPointF(page.right(), y));
            }
        }

        /* Live interactive in-progress stroke preview */
        if (!m_session->inProgressStroke().id.isEmpty()) {
            const int activePanel = m_session->activePanelIndex();
            if (activePanel >= 0 && activePanel < activePage->panels.size()) {
                const PanelNode &panel = activePage->panels[activePanel];
                const QRectF panelCanvasRect = canvasRectForNormalizedRect(panel.normalizedRect);
                const StrokeNode &inProgress = m_session->inProgressStroke();
                painter.save();
                painter.setClipPath(PageRenderer::panelClipPathInPage(page, panel));
                if (inProgress.tool == QLatin1String("Eraser")) {
                    QPen erPen(QColor(220, 61, 52, 210), qMax(1.5, inProgress.baseWidth * 0.6), Qt::DashLine, Qt::RoundCap);
                    painter.setPen(erPen);
                    painter.setBrush(Qt::NoBrush);
                    QPainterPath ep;
                    for (int i = 0; i < inProgress.points.size(); ++i) {
                        const QPointF lp(
                            panelCanvasRect.left() + inProgress.points[i].position.x() * panelCanvasRect.width(),
                            panelCanvasRect.top() + inProgress.points[i].position.y() * panelCanvasRect.height());
                        if (i == 0) ep.moveTo(lp); else ep.lineTo(lp);
                    }
                    painter.drawPath(ep);
                } else {
                    StrokeEngine::paintTo(painter, inProgress, panelCanvasRect, pxPerMmCanvas);
                    if (activePage->symmetryRuler.enabled) {
                        const qreal trimW = (m_session->document().pageSpec.trimWidthMm > 1.0)
                            ? m_session->document().pageSpec.trimWidthMm : 127.0;
                        const qreal trimH = (m_session->document().pageSpec.trimHeightMm > 1.0)
                            ? m_session->document().pageSpec.trimHeightMm : 182.0;
                        const auto mirrorLists = StudioSession::buildSymmetryStrokes(
                            inProgress.points, panel.normalizedRect, activePage->symmetryRuler, trimW / trimH);
                        for (const auto &mPts : mirrorLists) {
                            StrokeNode mirror = inProgress;
                            mirror.points = mPts;
                            StrokeEngine::paintTo(painter, mirror, panelCanvasRect, pxPerMmCanvas);
                        }
                    }
                }
                painter.restore();
            }
        }
    }

    if (view.showSafe) {
        QPen safePen(QColor(184, 166, 125, 190));
        safePen.setStyle(Qt::SolidLine);
        painter.setPen(safePen);
        painter.drawRect(safeRect);
    }

    if (view.showRulers) {
        painter.save();
        QPen rulerPen(QColor(121, 127, 138, 90), 1);
        rulerPen.setStyle(Qt::DashLine);
        painter.setPen(rulerPen);
        painter.drawLine(QPointF(page.left() - 8.0, page.top()), QPointF(page.left() - 8.0, page.bottom()));
        painter.drawLine(QPointF(page.right() + 8.0, page.top()), QPointF(page.right() + 8.0, page.bottom()));
        painter.drawLine(QPointF(page.left(), page.top() - 8.0), QPointF(page.right(), page.top() - 8.0));
        painter.drawLine(QPointF(page.left(), page.bottom() + 8.0), QPointF(page.right(), page.bottom() + 8.0));
        painter.restore();
    }

    if (activePage != nullptr) {
        if (view.showGuides && isLayerVisible(activePage, "Guides")) {
            painter.save();
            QPen guideCrossPen(QColor(121, 127, 138, 90), 1);
            guideCrossPen.setStyle(Qt::DashLine);
            painter.setPen(guideCrossPen);
            painter.drawLine(QPointF(page.center().x(), page.top()), QPointF(page.center().x(), page.bottom()));
            painter.drawLine(QPointF(page.left(), page.center().y()), QPointF(page.right(), page.center().y()));
            painter.drawLine(QPointF(page.left() + page.width() / 3.0, page.top()), QPointF(page.left() + page.width() / 3.0, page.bottom()));
            painter.drawLine(QPointF(page.left() + (page.width() * 2.0) / 3.0, page.top()), QPointF(page.left() + (page.width() * 2.0) / 3.0, page.bottom()));
            painter.drawLine(QPointF(page.left(), page.top() + page.height() / 3.0), QPointF(page.right(), page.top() + page.height() / 3.0));
            painter.drawLine(QPointF(page.left(), page.top() + (page.height() * 2.0) / 3.0), QPointF(page.right(), page.top() + (page.height() * 2.0) / 3.0));
            painter.restore();
        }

        const bool panelFramesVisible = view.showPanelFrames && isLayerVisible(activePage, "Panel frames");
        const bool dialogueVisible = view.showDialogue && isLayerVisible(activePage, "Dialogue");

        /* Canvas interactive overlays (panel labels, gutters, tail drag handles, object selection border) */
        for (int index = 0; index < activePage->panels.size(); ++index) {
            const PanelNode &panel = activePage->panels[index];
            const QRectF panelRect = PageRenderer::panelRectInPage(page, panel);

            if (panelFramesVisible) {
                if (index == selectedPanelIndex) {
                    painter.save();
                    painter.setPen(QPen(MangaTheme::PanelFrameSelected, 3));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawRect(panelRect);
                    painter.restore();
                }

                const bool isSel = (index == selectedPanelIndex);
                QFont labelFont = painter.font();
                labelFont.setPointSizeF(7.5);
                labelFont.setWeight(QFont::DemiBold);
                labelFont.setCapitalization(QFont::AllUppercase);
                painter.setFont(labelFont);
                QString labelText = QStringLiteral("P%1").arg(index + 1);
                if (!panel.label.isEmpty() && panel.label != QStringLiteral("Panel %1").arg(index + 1)) {
                    labelText = panel.label;
                }
                if (panel.scene3d.enabled) {
                    if (panel.scene3d.renderState == PanelRenderState::Baked) {
                        labelText += Panel3DManager::isBakeStale(panel.scene3d)
                            ? QStringLiteral(" · 3D BAKED (STALE)")
                            : QStringLiteral(" · 3D BAKED");
                    } else {
                        labelText += QStringLiteral(" · 3D LIVE");
                    }
                }
                const QFontMetricsF fm(labelFont);
                const qreal dotGap = panel.scene3d.enabled ? 10.0 : 0.0;
                const qreal pillW = fm.horizontalAdvance(labelText) + 14.0 + dotGap;
                const qreal pillH = fm.height() + 6.0;
                const QRectF bgRect(panelRect.left() + 6.0, panelRect.top() + 5.0, pillW, pillH);
                painter.setPen(QPen(isSel ? QColor(220, 61, 52, 235) : QColor(50, 58, 75, 210), isSel ? 1.3 : 1.0));
                painter.setBrush(QColor(20, 23, 30, 224));
                painter.drawRoundedRect(bgRect, pillH * 0.5, pillH * 0.5);
                qreal textX = bgRect.left() + 7.0;
                if (panel.scene3d.enabled) {
                    painter.setPen(Qt::NoPen);
                    const bool staleBake = Panel3DManager::isBakeStale(panel.scene3d);
                    painter.setBrush(panel.scene3d.renderState == PanelRenderState::Baked
                        ? (staleBake ? QColor(234, 179, 8) : QColor(72, 187, 120))
                        : QColor(220, 61, 52));
                    painter.drawEllipse(QPointF(textX + 2.5, bgRect.center().y()), 3.0, 3.0);
                    textX += dotGap;
                }
                painter.setPen(isSel ? QColor(255, 226, 224) : QColor(223, 228, 238));
                painter.drawText(QRectF(textX, bgRect.top(), bgRect.right() - textX - 5.0, bgRect.height()),
                                 Qt::AlignLeft | Qt::AlignVCenter, labelText);

                if (index > 0) {
                    const PanelNode &prev = activePage->panels[index - 1];
                    const QRectF prevRect = PageRenderer::panelRectInPage(page, prev);
                    const qreal gutterLeft = qMax(prevRect.right(), panelRect.left());
                    const qreal gutterRight = qMin(prevRect.left(), panelRect.right());
                    const qreal gutterTop = qMax(prevRect.bottom(), panelRect.top());
                    const qreal gutterBottom = qMin(prevRect.top(), panelRect.bottom());
                    painter.setPen(QPen(MangaTheme::GutterGuide, 1, Qt::DashLine));
                    painter.setBrush(Qt::NoBrush);
                    if (gutterLeft < gutterRight) {
                        const qreal midY = (gutterTop + gutterBottom) / 2.0;
                        painter.drawLine(QPointF(gutterLeft, midY), QPointF(gutterRight, midY));
                    }
                    if (gutterTop < gutterBottom) {
                        const qreal midX = (gutterLeft + gutterRight) / 2.0;
                        painter.drawLine(QPointF(midX, gutterTop), QPointF(midX, gutterBottom));
                    }
                }
            }

            if (dialogueVisible && m_session != nullptr && m_session->activeTool() == StudioTool::Select) {
                for (int balloonIndex = 0; balloonIndex < panel.balloons.size(); ++balloonIndex) {
                    const SpeechBalloonNode &balloon = panel.balloons[balloonIndex];
                    const bool balloonSelected = (index == selectedPanelIndex && balloonIndex == selectedBalloonIndex);
                    if (balloonSelected && balloonStyleHasTail(balloon.styleName)) {
                        const QPointF tailPoint(
                            page.left() + balloon.tailAnchor.x() * page.width(),
                            page.top() + balloon.tailAnchor.y() * page.height());
                        painter.setPen(QPen(MangaTheme::BalloonTailHandle, 2));
                        painter.setBrush(MangaTheme::HandleFill);
                        painter.drawEllipse(tailPoint, handleSize() * 0.55, handleSize() * 0.55);
                    }
                }
            }

            for (int objectIndex = 0; objectIndex < panel.objects.size(); ++objectIndex) {
                if (index == selectedPanelIndex && objectIndex == selectedObjectIndex) {
                    const SceneObjectNode &object = panel.objects[objectIndex];
                    const QRectF objectRect(
                        page.left() + object.normalizedRect.left() * page.width(),
                        page.top() + object.normalizedRect.top() * page.height(),
                        object.normalizedRect.width() * page.width(),
                        object.normalizedRect.height() * page.height());
                    painter.setPen(QPen(MangaTheme::ObjectFrameSelected, 3));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawRoundedRect(objectRect, 8.0, 8.0);
                }
            }
        }
    }

    if (activePage != nullptr && activePage->perspectiveRuler.enabled) {
        const PerspectiveRulerConfig &pr = activePage->perspectiveRuler;
        auto toPagePt = [&page](const QPointF &n) -> QPointF {
            return QPointF(page.left() + n.x() * page.width(), page.top() + n.y() * page.height());
        };
        const qreal hy = page.top() + pr.horizonY * page.height();
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        /* Horizon Eye-Level Line */
        QPen hPen(QColor(56, 189, 248, 210), 1.4, Qt::DashDotLine);
        painter.setPen(hPen);
        painter.drawLine(QPointF(page.left() - page.width() * 0.25, hy), QPointF(page.right() + page.width() * 0.25, hy));

        auto drawVpFan = [&](const QPointF &vpNorm, const QColor &col, const QString &label) {
            const QPointF vp = toPagePt(vpNorm);
            QColor rayCol = col;
            rayCol.setAlpha(68);
            painter.setPen(QPen(rayCol, 1.0));
            const int spokes = std::clamp(pr.gridDensity, 6, 20);
            for (int k = 0; k < spokes; ++k) {
                const qreal ang = (2.0 * M_PI * k) / spokes;
                const qreal rayLen = std::hypot(page.width(), page.height()) * 1.4;
                painter.drawLine(vp, QPointF(vp.x() + rayLen * std::cos(ang), vp.y() + rayLen * std::sin(ang)));
            }
            painter.setPen(QPen(QColor("#0f131b"), 1.6));
            painter.setBrush(col);
            painter.drawEllipse(vp, 7.0, 7.0);
            QFont vf = painter.font();
            vf.setPointSize(7);
            vf.setBold(true);
            painter.setFont(vf);
            painter.setPen(col);
            painter.drawText(QPointF(vp.x() + 10.0, vp.y() - 6.0), label);
        };
        drawVpFan(pr.vp1, QColor("#22d3ee"), QStringLiteral("VP1"));
        if (pr.pointCount >= 2) {
            drawVpFan(pr.vp2, QColor("#a855f7"), QStringLiteral("VP2"));
        }
        if (pr.pointCount == 3) {
            drawVpFan(pr.vp3, QColor("#f59e0b"), QStringLiteral("VP3"));
        }
        painter.restore();
    }

    if (activePage != nullptr && activePage->symmetryRuler.enabled) {
        const SymmetryRulerConfig &sr = activePage->symmetryRuler;
        const QPointF ctr(page.left() + sr.center.x() * page.width(), page.top() + sr.center.y() * page.height());
        const qreal rayLen = std::hypot(page.width(), page.height()) * 1.15;
        const qreal baseRad = qDegreesToRadians(sr.axisAngleDeg);
        auto drawSymAxis = [&](qreal rad) {
            const qreal dx = std::cos(rad) * rayLen;
            const qreal dy = std::sin(rad) * rayLen;
            painter.drawLine(QPointF(ctr.x() - dx, ctr.y() - dy), QPointF(ctr.x() + dx, ctr.y() + dy));
        };
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(QColor(179, 102, 255, 200), 1.5, Qt::DashLine));
        switch (sr.mode) {
        case 1: drawSymAxis(baseRad + M_PI_2); break;
        case 2: drawSymAxis(baseRad); break;
        case 3:
            drawSymAxis(baseRad);
            drawSymAxis(baseRad + M_PI_2);
            break;
        case 4:
            for (int k = 0; k < 3; ++k) drawSymAxis(baseRad + (M_PI * k) / 3.0);
            break;
        case 5:
            for (int k = 0; k < 4; ++k) drawSymAxis(baseRad + (M_PI * k) / 4.0);
            break;
        default: break;
        }
        QPolygonF diamond;
        diamond << QPointF(ctr.x(), ctr.y() - 7.5) << QPointF(ctr.x() + 7.5, ctr.y())
                << QPointF(ctr.x(), ctr.y() + 7.5) << QPointF(ctr.x() - 7.5, ctr.y());
        painter.setPen(QPen(QColor("#11131a"), 1.6));
        painter.setBrush(QColor("#b366ff"));
        painter.drawPolygon(diamond);
        painter.restore();
    }

    if (m_dragTarget == DragTarget::PanelKnifeDraft) {
        const QPointF a(page.left() + m_knifeStartNorm.x() * page.width(), page.top() + m_knifeStartNorm.y() * page.height());
        const QPointF b(page.left() + m_knifeCurrentNorm.x() * page.width(), page.top() + m_knifeCurrentNorm.y() * page.height());
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        const qreal bandPx = qMax(4.0, 0.016 * page.height());
        painter.setPen(QPen(QColor(220, 61, 52, 72), bandPx, Qt::SolidLine, Qt::FlatCap));
        painter.drawLine(a, b);
        painter.setPen(QPen(QColor(255, 200, 96, 235), 2.0, Qt::DashLine));
        painter.drawLine(a, b);
        painter.setPen(QPen(QColor("#14171f"), 1.5));
        painter.setBrush(QColor("#dc3d34"));
        painter.drawEllipse(a, 5.0, 5.0);
        painter.setBrush(QColor("#ffc860"));
        painter.drawEllipse(b, 5.0, 5.0);
        painter.restore();
    }

    if (m_dragTarget == DragTarget::GradientDraft) {
        const QPointF a(page.left() + m_gradStartNorm.x() * page.width(), page.top() + m_gradStartNorm.y() * page.height());
        const QPointF b(page.left() + m_gradCurrentNorm.x() * page.width(), page.top() + m_gradCurrentNorm.y() * page.height());
        painter.save();
        painter.setPen(QPen(QColor("#dc3d34"), 2.0, Qt::DashLine));
        painter.drawLine(a, b);
        painter.setBrush(QColor("#dc3d34"));
        painter.drawEllipse(a, 4.5, 4.5);
        painter.setBrush(Qt::white);
        painter.drawEllipse(b, 4.5, 4.5);
        painter.restore();
    }

    painter.restore();

    painter.setPen(MangaTheme::HeadingText);
    QFont smallFont = painter.font();
    smallFont.setPointSize(9);
    smallFont.setCapitalization(QFont::AllUppercase);
    painter.setFont(smallFont);

    if (view.showHeading) {
        const QString pageHeading = activePage != nullptr
            ? QString("%1  •  %2").arg(activePage->title, activePage->templateLabel)
            : QStringLiteral("Crow Studio Stage");
        const QPointF topPageWidget = widgetFromLayoutTransform().map(QPointF(page.center().x(), page.top() - 22.0));
        const qreal pillW = std::min(static_cast<qreal>(width()) - 24.0, 380.0);
        const qreal pillX = std::clamp(topPageWidget.x() - pillW * 0.5, 12.0, std::max(12.0, width() - pillW - 12.0));
        const qreal pillY = std::max(6.0, std::min(topPageWidget.y() - 22.0, 12.0));
        const QRectF pillRect(pillX, pillY, pillW, 24.0);
        painter.save();
        painter.setPen(QPen(QColor("#2b3242"), 1.0));
        painter.setBrush(QColor(20, 23, 30, 228));
        painter.drawRoundedRect(pillRect, 12.0, 12.0);
        painter.setPen(QColor("#e4e8f0"));
        QFont pillFont = painter.font();
        pillFont.setCapitalization(QFont::MixedCase);
        pillFont.setPointSize(8);
        pillFont.setBold(true);
        painter.setFont(pillFont);
        painter.drawText(pillRect, Qt::AlignCenter, pageHeading);
        painter.restore();
    }

    if (m_session != nullptr && m_session->activeTool() == StudioTool::Select) {
        const QRectF selectedRect = widgetRectForPageNorm(selectedNormalizedRect());
        if (selectedRect.isValid() && !selectedRect.isEmpty()) {
            drawResizeHandles(painter, selectedRect);
        }
        const PanelNode *ap = m_session->activePanel();
        if (ap != nullptr && ap->polygonCorners.size() >= 3
            && m_session->activeBalloon() == nullptr && m_session->activeObject() == nullptr) {
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing, true);
            for (int k = 0; k < ap->polygonCorners.size(); ++k) {
                const QPointF pt = mapPageNormalizedToWidget(ap->polygonCorners[k]);
                const bool dragged = (m_dragTarget == DragTarget::PanelCorner && m_dragPanelCornerIdx == k);
                const qreal r = 6.5;
                QPolygonF diamond;
                diamond << QPointF(pt.x(), pt.y() - r) << QPointF(pt.x() + r, pt.y())
                        << QPointF(pt.x(), pt.y() + r) << QPointF(pt.x() - r, pt.y());
                painter.setPen(QPen(QColor("#0f131b"), 1.6));
                painter.setBrush(dragged ? QColor("#f59e0b") : QColor("#38bdf8"));
                painter.drawPolygon(diamond);
            }
            painter.restore();
        }
    }

    if (m_session != nullptr && m_session->activeTool() == StudioTool::Select) {
        const int activePageIdx = m_session->activePageIndex();
        if (m_strokeSelectionPageIndex != activePageIdx) {
            m_selectedStrokePanel = -1;
            m_selectedStrokeIndex = -1;
            m_hoveredStrokePanel = -1;
            m_hoveredStrokeIndex = -1;
            m_strokeSelectionPageIndex = activePageIdx;
        }
        drawStrokeSelectionOverlay(painter);
    }

    if (m_session != nullptr) {
        const SelectionState sel = m_session->selectionState();
        if (sel.active && (!sel.normalizedPath.isEmpty() || !sel.normalizedRect.isEmpty())) {
            painter.save();
            /* Wave 15A: Dual-pass animated marching-ants selection border + Magic Wand pixel tint */
            if (sel.mode == SelectionMode::MagicWand && !sel.pixelMask.isNull()) {
                QImage tint(sel.pixelMask.size(), QImage::Format_RGBA8888);
                tint.fill(Qt::transparent);
                for (int y = 0; y < sel.pixelMask.height(); ++y) {
                    const uchar *sm = sel.pixelMask.constScanLine(y);
                    uchar *dst = tint.scanLine(y);
                    for (int x = 0; x < sel.pixelMask.width(); ++x) {
                        if (sm[x] > 128) {
                            dst[x * 4 + 0] = 56; dst[x * 4 + 1] = 189; dst[x * 4 + 2] = 248; dst[x * 4 + 3] = 72;
                        }
                    }
                }
                painter.drawImage(widgetRectForPageNorm(QRectF(0.0, 0.0, 1.0, 1.0)), tint);
            }
            QPen underPen(QColor(255, 255, 255, 230), 1.8, Qt::SolidLine);
            QPen antsPen(QColor(24, 24, 32, 240), 1.8, Qt::CustomDashLine);
            antsPen.setDashPattern({5.0, 5.0});
            antsPen.setDashOffset(m_marchingAntsOffset);
            if (sel.mode == SelectionMode::Rect || sel.mode == SelectionMode::MagicWand) {
                const QRectF selRect = widgetRectForPageNorm(sel.normalizedRect);
                painter.setBrush(QColor(56, 189, 248, 24));
                painter.setPen(underPen);
                painter.drawRect(selRect);
                painter.setBrush(Qt::NoBrush);
                painter.setPen(antsPen);
                painter.drawRect(selRect);
            } else {
                QPainterPath path;
                const QPointF first = widgetFromLayoutTransform().map(QPointF(
                    page.left() + sel.normalizedPath.first().x() * page.width(),
                    page.top() + sel.normalizedPath.first().y() * page.height()));
                path.moveTo(first);
                for (int i = 1; i < sel.normalizedPath.size(); ++i) {
                    const QPointF p = widgetFromLayoutTransform().map(QPointF(
                        page.left() + sel.normalizedPath[i].x() * page.width(),
                        page.top() + sel.normalizedPath[i].y() * page.height()));
                    path.lineTo(p);
                }
                if (sel.closed) {
                    path.closeSubpath();
                }
                painter.setBrush(QColor(56, 189, 248, 24));
                painter.setPen(underPen);
                painter.drawPath(path);
                painter.setBrush(Qt::NoBrush);
                painter.setPen(antsPen);
                painter.drawPath(path);
            }
            painter.restore();
        }
        drawFreeTransformOverlay(painter);

        /* Wave 15B (§22): Visual 3D Re-Render Diff Overlay atop active Baked panel */
        if (m_showRenderDiffOverlay && m_panel3DManager) {
            const PanelNode *ap = m_session->activePanel();
            if (ap && ap->scene3d.enabled && ap->scene3d.renderState == PanelRenderState::Baked
                && !ap->scene3d.bakedCompositeBlobPath.isEmpty()) {
                const QImage oldBaked = m_panel3DManager->loadBlobImage(ap->scene3d.bakedCompositeBlobPath);
                PanelScene3D liveProbe = ap->scene3d;
                liveProbe.renderState = PanelRenderState::Live;
                const QRectF pWidgetRect = widgetRectForPageNorm(ap->normalizedRect);
                const int rw = std::clamp(qRound(pWidgetRect.width()), 128, 768);
                const int rh = std::clamp(qRound(pWidgetRect.height()), 128, 768);
                const Render3D::LtRenderOutput liveRes = m_panel3DManager->renderPanelScene(liveProbe, rw, rh, false);
                if (!oldBaked.isNull() && liveRes.success && !liveRes.compositePreview.isNull()) {
                    int diffPx = 0;
                    const QImage diffImg = Panel3DManager::computeRenderDiffOverlay(oldBaked, liveRes.compositePreview, &diffPx);
                    if (!diffImg.isNull()) {
                        painter.save();
                        painter.drawImage(pWidgetRect, diffImg);
                        const QRectF badgeR(pWidgetRect.left() + 8.0, pWidgetRect.bottom() - 28.0, 290.0, 20.0);
                        painter.fillRect(badgeR, QColor(15, 19, 27, 220));
                        painter.setPen(QColor("#f8fafc"));
                        painter.setFont(QFont(QStringLiteral("Segoe UI"), 8, QFont::DemiBold));
                        painter.drawText(badgeR.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                            QStringLiteral("3D RE-RENDER DIFF · Cyan=Old · Magenta=New (%1 px)").arg(diffPx));
                        painter.restore();
                    }
                }
            }
        }
    }

    if (m_dragTarget == DragTarget::PanelDraft) {
        const QRectF layoutDraft(
            page.left() + qMin(m_panelDraftStart.x(), m_panelDraftCurrent.x()) * page.width(),
            page.top() + qMin(m_panelDraftStart.y(), m_panelDraftCurrent.y()) * page.height(),
            qAbs(m_panelDraftCurrent.x() - m_panelDraftStart.x()) * page.width(),
            qAbs(m_panelDraftCurrent.y() - m_panelDraftStart.y()) * page.height());
        const QRectF draftRect = widgetFromLayoutTransform().map(layoutDraft).boundingRect();
        QPen draftPen(MangaTheme::PanelFrameSelected, 2);
        draftPen.setStyle(Qt::DashLine);
        painter.setPen(draftPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(draftRect);
    }

    painter.save();
    painter.setTransform(widgetFromLayoutTransform());
    drawTemplateEditBanner(painter);
    painter.restore();
}

void PageCanvas::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_BracketLeft) {
        setBrushSize(m_brushSize - 0.5);
        Q_EMIT brushSizeChanged(m_brushSize);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_BracketRight) {
        setBrushSize(m_brushSize + 0.5);
        Q_EMIT brushSizeChanged(m_brushSize);
        event->accept();
        return;
    }

    if (event->key() == Qt::Key_0 && (event->modifiers() & Qt::ControlModifier)) {
        resetView();
        event->accept();
        return;
    }

    if (m_session == nullptr) {
        QWidget::keyPressEvent(event);
        return;
    }

    if (event->key() == Qt::Key_9) {
        m_session->setActiveTool(StudioTool::Eyedropper);
        event->accept();
        return;
    }

    if (m_session->isTemplateEditMode() && event->key() == Qt::Key_Escape) {
        m_session->exitTemplateEditMode();
        event->accept();
        return;
    }

    if (m_session->isTemplateEditMode()
        && (event->key() == Qt::Key_S || event->key() == Qt::Key_S)
        && (event->modifiers() & Qt::ControlModifier)) {
        Q_EMIT requestSaveAsCustom();
        event->accept();
        return;
    }

    if (m_freeTransformActive) {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            commitFreeTransform();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Escape) {
            cancelFreeTransform();
            event->accept();
            return;
        }
    }
    if ((event->modifiers() & Qt::ControlModifier) && event->key() == Qt::Key_T && m_session->hasSelection()) {
        beginFreeTransform();
        event->accept();
        return;
    }

    if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)
        && m_session->isTemplateEditMode()
        && m_session->activeTool() == StudioTool::Select
        && m_session->activePanelIndex() >= 0) {
        m_session->deleteActiveTemplatePanel();
        event->accept();
        return;
    }

    if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)
        && m_selectedStrokePanel >= 0 && m_selectedStrokeIndex >= 0
        && m_session->activeTool() == StudioTool::Select) {
        const int pageIdx = m_session->activePageIndex();
        if (m_session->deleteStrokeAt(pageIdx, m_selectedStrokePanel, m_selectedStrokeIndex)) {
            m_selectedStrokePanel = -1;
            m_selectedStrokeIndex = -1;
            m_hoveredStrokePanel = -1;
            m_hoveredStrokeIndex = -1;
            update();
            event->accept();
            return;
        }
    }

    const qreal step = event->modifiers() & Qt::ShiftModifier ? 0.02 : 0.006;
    QPointF delta;
    switch (event->key()) {
    case Qt::Key_Left:
        delta = QPointF(-step, 0.0);
        break;
    case Qt::Key_Right:
        delta = QPointF(step, 0.0);
        break;
    case Qt::Key_Up:
        delta = QPointF(0.0, -step);
        break;
    case Qt::Key_Down:
        delta = QPointF(0.0, step);
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }

    m_session->nudgeSelection(delta);
    event->accept();
}

void PageCanvas::mousePressEvent(QMouseEvent *event)
{
    QWidget::mousePressEvent(event);
    if (isInlineBalloonEditing()) {
        commitInlineBalloonEdit();
    }
    setFocus();

    if (event->button() == Qt::MiddleButton) {
        m_panning = true;
        m_panAnchor = event->position() - m_panOffset;
        event->accept();
        return;
    }

    if (m_session == nullptr) {
        return;
    }

    if (m_session->activeTool() == StudioTool::Eyedropper) {
        const QColor color = sampleColorAt(event->position());
        if (color.isValid()) {
            m_sampledColor = color;
            Q_EMIT eyedropperPickedColor(color);
        }
        event->accept();
        return;
    }

    /* Wave 15A: Free Transform interactive handle hit-testing */
    if (m_freeTransformActive) {
        const QPointF c = m_ftBaseRectNorm.center() + m_ftTranslateNorm;
        const qreal hw = m_ftBaseRectNorm.width() * 0.5 * m_ftScaleX;
        const qreal hh = m_ftBaseRectNorm.height() * 0.5 * m_ftScaleY;
        const qreal rad = qDegreesToRadians(m_ftRotDeg);
        const qreal cs = std::cos(rad), sn = std::sin(rad);
        auto mapCorner = [&](qreal dx, qreal dy) {
            return mapPageNormalizedToWidget(QPointF(c.x() + dx * cs - dy * sn, c.y() + dx * sn + dy * cs));
        };
        const QPointF rotH = mapCorner(0.0, -hh - 0.045);
        m_ftDragStartNorm = normalizedPagePoint(event->position());
        m_ftStartRotDeg = m_ftRotDeg;
        m_ftStartScaleX = m_ftScaleX;
        m_ftStartScaleY = m_ftScaleY;
        m_lastDragPoint = m_ftDragStartNorm;
        if (QLineF(event->position(), rotH).length() <= 14.0) {
            m_dragTarget = DragTarget::FreeTransformRotate;
            event->accept();
            return;
        }
        for (const QPointF &ch : {mapCorner(-hw, -hh), mapCorner(hw, -hh), mapCorner(hw, hh), mapCorner(-hw, hh)}) {
            if (QLineF(event->position(), ch).length() <= 13.0) {
                m_dragTarget = DragTarget::FreeTransformScale;
                event->accept();
                return;
            }
        }
        m_dragTarget = DragTarget::FreeTransformMove;
        event->accept();
        return;
    }

    /* Wave 15A: Selected stroke Bezier control-point drag hit-test */
    if (m_session->activeTool() == StudioTool::Select && m_selectedStrokePanel >= 0 && m_selectedStrokeIndex >= 0) {
        const int hitNode = hitTestSelectedStrokeNode(event->position());
        if (hitNode >= 0) {
            if (!m_dragGestureOpen) {
                m_session->beginUndoGesture();
                m_dragGestureOpen = true;
            }
            m_dragStrokeNodeIdx = hitNode;
            m_dragTarget = DragTarget::StrokeNode;
            m_lastDragPoint = normalizedPagePoint(event->position());
            event->accept();
            return;
        }
    }

    if (m_session->activeTool() == StudioTool::RectSelect || m_session->activeTool() == StudioTool::Lasso) {
        if (m_session->activeTool() == StudioTool::RectSelect && (event->modifiers() & Qt::AltModifier)) {
            m_selectionDragging = false;
            triggerMagicWandAt(event->position(), 0.14);
            event->accept();
            return;
        }
        const QPointF normalizedPoint = normalizedPagePoint(event->position());
        const SelectionMode mode = m_session->activeTool() == StudioTool::RectSelect
            ? SelectionMode::Rect : SelectionMode::Lasso;
        m_selectionDragging = true;
        m_session->beginSelection(mode, normalizedPoint);
        event->accept();
        return;
    }

    if (m_session->activeTool() == StudioTool::PanelKnife) {
        const QPointF normalizedPoint = normalizedPagePoint(event->position());
        m_dragTarget = DragTarget::PanelKnifeDraft;
        m_knifeStartNorm = normalizedPoint;
        m_knifeCurrentNorm = normalizedPoint;
        event->accept();
        return;
    }

    if (m_session->activeTool() == StudioTool::Fill) {
        const QPointF normPt = normalizedPagePoint(event->position());
        const QColor color = m_session->strokeColor().isValid() ? m_session->strokeColor() : m_session->fillConfig().color;
        if (m_session->hasSelection()) {
            m_session->fillSelection(color);
        } else {
            const int clickedPanel = m_session->panelIndexAt(normPt);
            if (clickedPanel >= 0) {
                m_session->selectPanel(clickedPanel);
            }
            m_session->smartFillActivePanelAt(normPt, color, m_panel3DManager);
        }
        event->accept();
        return;
    }
    if (m_session->activeTool() == StudioTool::Gradient) {
        const QPointF normalizedPoint = normalizedPagePoint(event->position());
        const int pIdx = m_session->panelIndexAt(normalizedPoint);
        if (pIdx >= 0) {
            m_session->selectPanel(pIdx);
            m_dragTarget = DragTarget::GradientDraft;
            m_gradStartNorm = normalizedPoint;
            m_gradCurrentNorm = normalizedPoint;
            event->accept();
            return;
        }
    }

    {
        int lIdx = -1;
        int rIdx = -1;
        QRectF lRect;
        QRectF rRect;
        if (computeSpreadLayout(lIdx, rIdx, lRect, rRect)) {
            const int curIdx = m_session->activePageIndex();
            const int partnerIdx = (curIdx == lIdx) ? rIdx : lIdx;
            const QRectF &partnerRect = (curIdx == lIdx) ? rRect : lRect;
            const QPointF layoutPt = toLayoutCoords(event->position());
            if (partnerIdx >= 0 && partnerRect.contains(layoutPt)) {
                m_session->selectPage(partnerIdx);
                update();
                event->accept();
                return;
            }
        }
    }

    if (isStrokeToolActive()) {
        beginStrokeAt(event->position(), 1.0);
        event->accept();
        return;
    }

    const QRectF page = pageRect();
    const QPointF normalizedPoint = normalizedPagePoint(event->position());

    if (m_session->activeTool() == StudioTool::Select) {
        const PageNode *activePage = m_session->activePage();
        if (activePage != nullptr && activePage->symmetryRuler.enabled) {
            const QPointF layoutPt = toLayoutCoords(event->position());
            const QPointF ctrPt(
                page.left() + activePage->symmetryRuler.center.x() * page.width(),
                page.top() + activePage->symmetryRuler.center.y() * page.height());
            if (QLineF(layoutPt, ctrPt).length() <= 14.0) {
                if (m_session && !m_dragGestureOpen) {
                    m_session->beginUndoGesture();
                    m_dragGestureOpen = true;
                }
                m_session->captureUndoPoint();
                m_dragTarget = DragTarget::SymmetryCenter;
                m_lastDragPoint = normalizedPoint;
                return;
            }
        }
        if (activePage != nullptr && activePage->perspectiveRuler.enabled) {
            const PerspectiveRulerConfig &pr = activePage->perspectiveRuler;
            const QPointF layoutPt = toLayoutCoords(event->position());
            auto hitVp = [&](const QPointF &vpNorm) -> bool {
                const QPointF vpPt(page.left() + vpNorm.x() * page.width(), page.top() + vpNorm.y() * page.height());
                return QLineF(layoutPt, vpPt).length() <= 14.0;
            };
            if (hitVp(pr.vp1)) {
                if (m_session && !m_dragGestureOpen) {
                    m_session->beginUndoGesture();
                    m_dragGestureOpen = true;
                }
                m_session->captureUndoPoint();
                m_dragTarget = DragTarget::PerspectiveVp1;
                m_lastDragPoint = normalizedPoint;
                return;
            }
            if (pr.pointCount >= 2 && hitVp(pr.vp2)) {
                if (m_session && !m_dragGestureOpen) {
                    m_session->beginUndoGesture();
                    m_dragGestureOpen = true;
                }
                m_session->captureUndoPoint();
                m_dragTarget = DragTarget::PerspectiveVp2;
                m_lastDragPoint = normalizedPoint;
                return;
            }
            if (pr.pointCount == 3 && hitVp(pr.vp3)) {
                if (m_session && !m_dragGestureOpen) {
                    m_session->beginUndoGesture();
                    m_dragGestureOpen = true;
                }
                m_session->captureUndoPoint();
                m_dragTarget = DragTarget::PerspectiveVp3;
                m_lastDragPoint = normalizedPoint;
                return;
            }
        }
    }

    const QRectF pageWidgetRect = widgetFromLayoutTransform().map(page).boundingRect();
    if (!pageWidgetRect.adjusted(-handleSize(), -handleSize(), handleSize(), handleSize()).contains(event->position())) {
        return;
    }

    if (m_session->activeTool() == StudioTool::Select) {
        const PanelNode *ap = m_session->activePanel();
        if (ap != nullptr && ap->polygonCorners.size() >= 3
            && m_session->activeBalloon() == nullptr && m_session->activeObject() == nullptr) {
            for (int k = 0; k < ap->polygonCorners.size(); ++k) {
                const QPointF pt = mapPageNormalizedToWidget(ap->polygonCorners[k]);
                if (QLineF(event->position(), pt).length() <= 12.0) {
                    if (!m_dragGestureOpen) {
                        m_session->beginUndoGesture();
                        m_dragGestureOpen = true;
                    }
                    m_session->captureUndoPoint();
                    m_dragTarget = DragTarget::PanelCorner;
                    m_dragPanelCornerIdx = k;
                    m_lastDragPoint = normalizedPoint;
                    event->accept();
                    return;
                }
            }
        }
        const ResizeHandle handle = resizeHandleAt(event->position());
        if (handle != ResizeHandle::None) {
            if (m_session && !m_dragGestureOpen) {
                m_session->beginUndoGesture();
                m_dragGestureOpen = true;
            }
            m_session->captureUndoPoint();
            m_resizeHandle = handle;
            m_resizeStartRect = selectedNormalizedRect();
            m_lastDragPoint = normalizedPoint;
            if (m_session->activeObject() != nullptr) {
                m_dragTarget = DragTarget::ResizeObject;
            } else if (m_session->activeBalloon() != nullptr) {
                m_dragTarget = DragTarget::ResizeBalloon;
            } else if (m_session->activePanel() != nullptr) {
                m_dragTarget = DragTarget::ResizePanel;
            }
            return;
        }

        int strokePanel = -1;
        int strokeIndex = -1;
        hitTestStrokeAt(event->position(), strokePanel, strokeIndex);
        m_hoveredStrokePanel = -1;
        m_hoveredStrokeIndex = -1;
        m_selectedStrokePanel = strokePanel;
        m_selectedStrokeIndex = strokeIndex;
        m_strokeSelectionPageIndex = m_session->activePageIndex();
        update();
        if (strokeIndex >= 0) {
            return;
        }
    }

    if (!pageWidgetRect.contains(event->position())) {
        return;
    }

    const int panelIndex = m_session->panelIndexAt(normalizedPoint);
    if (panelIndex < 0) {
        return;
    }

    if (m_session->armedMaterial() != nullptr) {
        m_session->insertArmedMaterialAt(normalizedPoint);
        return;
    }

    const int objectIndex = m_session->objectIndexAt(panelIndex, normalizedPoint);
    const int balloonIndex = m_session->balloonIndexAt(panelIndex, normalizedPoint);
    const SpeechBalloonNode *activeBalloon = m_session->activeBalloon();
    if (m_session->activeTool() == StudioTool::Select && activeBalloon != nullptr) {
        const QPointF tailPoint = widgetFromLayoutTransform().map(QPointF(
            page.left() + activeBalloon->tailAnchor.x() * page.width(),
            page.top() + activeBalloon->tailAnchor.y() * page.height()));
        const QRectF tailHitRect(
            tailPoint.x() - handleSize(),
            tailPoint.y() - handleSize(),
            handleSize() * 2.0,
            handleSize() * 2.0);
        if (balloonStyleHasTail(activeBalloon->styleName) && tailHitRect.contains(event->position())) {
            if (m_session && !m_dragGestureOpen) {
                m_session->beginUndoGesture();
                m_dragGestureOpen = true;
            }
            m_session->captureUndoPoint();
            m_dragTarget = DragTarget::BalloonTail;
            m_lastDragPoint = normalizedPoint;
            return;
        }
    }

    if (objectIndex >= 0) {
        m_session->selectObject(panelIndex, objectIndex);
    } else if (balloonIndex >= 0) {
        m_session->selectBalloon(panelIndex, balloonIndex);
    } else {
        m_session->selectPanel(panelIndex);
    }

    switch (m_session->activeTool()) {
    case StudioTool::Select:
        if (m_session->hasSelection() && objectIndex < 0 && balloonIndex < 0
            && m_session->selectionState().normalizedRect.normalized().contains(normalizedPoint)) {
            if (!m_dragGestureOpen) {
                m_session->beginUndoGesture();
                m_dragGestureOpen = true;
            }
            m_session->captureUndoPoint();
            m_dragTarget = DragTarget::RegionSelection;
            m_lastDragPoint = normalizedPoint;
            break;
        }
        if (objectIndex >= 0) {
            if (m_session && !m_dragGestureOpen) {
                m_session->beginUndoGesture();
                m_dragGestureOpen = true;
            }
            m_session->captureUndoPoint();
            m_dragTarget = DragTarget::Object;
            m_lastDragPoint = normalizedPoint;
        } else if (balloonIndex >= 0) {
            if (m_session && !m_dragGestureOpen) {
                m_session->beginUndoGesture();
                m_dragGestureOpen = true;
            }
            m_session->captureUndoPoint();
            m_dragTarget = DragTarget::Balloon;
            m_lastDragPoint = normalizedPoint;
        }
        break;
    case StudioTool::Panel:
        m_dragTarget = DragTarget::PanelDraft;
        m_panelDraftStart = snapNormalizedPoint(normalizedPoint);
        m_panelDraftCurrent = snapNormalizedPoint(normalizedPoint);
        break;
    case StudioTool::PanelKnife:
        break; // Handled before panelIndex < 0 so slashes can start in page margins.
    case StudioTool::Balloon:
        if (balloonIndex < 0) {
            m_session->addBalloonToActivePanel(normalizedPoint);
        }
        break;
    case StudioTool::Text:
        if (balloonIndex >= 0) {
            startInlineBalloonEdit(panelIndex, balloonIndex);
        } else {
            m_session->addBalloonToActivePanel(normalizedPoint);
            if (m_session->activeBalloonIndex() >= 0) {
                startInlineBalloonEdit(panelIndex, m_session->activeBalloonIndex());
            }
        }
        break;
    case StudioTool::Tone:
        m_session->cycleToneOnPanel(panelIndex);
        break;
    }
}

void PageCanvas::mouseMoveEvent(QMouseEvent *event)
{
    QWidget::mouseMoveEvent(event);

    if (m_session == nullptr) {
        return;
    }

    if (m_dragTarget == DragTarget::None && m_session->activeTool() == StudioTool::Select) {
        int hoverPanel = -1;
        int hoverStroke = -1;
        hitTestStrokeAt(event->position(), hoverPanel, hoverStroke);
        if (hoverPanel != m_hoveredStrokePanel || hoverStroke != m_hoveredStrokeIndex) {
            m_hoveredStrokePanel = hoverPanel;
            m_hoveredStrokeIndex = hoverStroke;
            update();
        }
    }

    if (m_session->activeTool() == StudioTool::RectSelect || m_session->activeTool() == StudioTool::Lasso) {
        if (m_selectionDragging && (event->buttons() & Qt::LeftButton)) {
            const QPointF normalizedPoint = normalizedPagePoint(event->position());
            m_session->updateSelection(normalizedPoint);
            update();
        }
        return;
    }

    if (m_panning) {
        m_panOffset = event->position() - m_panAnchor;
        Q_EMIT viewportChanged();
        update();
        return;
    }

    if (m_dragTarget == DragTarget::Stroke) {
        if (event->buttons() & Qt::LeftButton) {
            continueStrokeAt(event->position(), 1.0);
        }
        return;
    }

    if (m_dragTarget == DragTarget::None || !(event->buttons() & Qt::LeftButton)) {
        return;
    }

    const QPointF currentNormalized = normalizedPagePoint(event->position());
    const QPointF delta = currentNormalized - m_lastDragPoint;

    if (delta.isNull()) {
        return;
    }

    switch (m_dragTarget) {
    case DragTarget::BalloonTail:
        m_session->moveSelectedBalloonTailTo(currentNormalized);
        break;
    case DragTarget::Balloon:
        m_session->moveSelectedBalloonBy(delta);
        break;
    case DragTarget::Object:
        m_session->moveSelectedObjectBy(delta);
        break;
    case DragTarget::RegionSelection:
        m_session->moveSelection(delta);
        break;
    case DragTarget::PanelDraft:
        m_panelDraftCurrent = snapNormalizedPoint(currentNormalized);
        update();
        break;
    case DragTarget::GradientDraft:
        m_gradCurrentNorm = currentNormalized;
        update();
        break;
    case DragTarget::PanelKnifeDraft: {
        QPointF endPt = currentNormalized;
        if (event->modifiers() & Qt::ShiftModifier) {
            const QPointF d = currentNormalized - m_knifeStartNorm;
            const qreal len = std::hypot(d.x(), d.y());
            if (len > 1.0e-4) {
                const qreal snapRad = qDegreesToRadians(15.0);
                const qreal ang = std::round(std::atan2(d.y(), d.x()) / snapRad) * snapRad;
                endPt = m_knifeStartNorm + QPointF(len * std::cos(ang), len * std::sin(ang));
            }
        }
        m_knifeCurrentNorm = endPt;
        update();
        break;
    }
    case DragTarget::SymmetryCenter: {
        SymmetryRulerConfig sr = m_session->activePageSymmetryRuler();
        sr.center = QPointF(std::clamp(currentNormalized.x(), 0.0, 1.0), std::clamp(currentNormalized.y(), 0.0, 1.0));
        m_session->setActivePageSymmetryRuler(sr, false);
        update();
        break;
    }
    case DragTarget::ResizePanel:
        m_session->resizeSelectedPanelTo(resizedRectFromDrag(currentNormalized));
        break;
    case DragTarget::PanelCorner:
        m_session->moveActivePanelPolygonCorner(m_dragPanelCornerIdx, currentNormalized);
        update();
        break;
    case DragTarget::ResizeBalloon:
        m_session->resizeSelectedBalloonTo(resizedRectFromDrag(currentNormalized));
        break;
    case DragTarget::ResizeObject:
        m_session->resizeSelectedObjectTo(resizedRectFromDrag(currentNormalized));
        break;
    case DragTarget::PerspectiveVp1:
    case DragTarget::PerspectiveVp2:
    case DragTarget::PerspectiveVp3: {
        PerspectiveRulerConfig pr = m_session->activePagePerspectiveRuler();
        const bool keepHorizonSync = !(event->modifiers() & Qt::ShiftModifier);
        if (m_dragTarget == DragTarget::PerspectiveVp1) {
            pr.vp1 = currentNormalized;
            if (keepHorizonSync) {
                pr.horizonY = currentNormalized.y();
                pr.vp2.setY(pr.horizonY);
            }
        } else if (m_dragTarget == DragTarget::PerspectiveVp2) {
            pr.vp2 = currentNormalized;
            if (keepHorizonSync) {
                pr.horizonY = currentNormalized.y();
                pr.vp1.setY(pr.horizonY);
            }
        } else {
            pr.vp3 = currentNormalized;
        }
        m_session->setActivePagePerspectiveRuler(pr, false);
        update();
        break;
    }
    case DragTarget::StrokeNode: {
        const PageNode *pg = m_session->activePage();
        if (pg && m_selectedStrokePanel >= 0 && m_selectedStrokePanel < pg->panels.size()) {
            const QRectF pr = pg->panels[m_selectedStrokePanel].normalizedRect;
            const QPointF localPos = StrokeGeometry::pageNormToPanelLocal(currentNormalized, pr);
            m_session->moveStrokeControlPoint(m_selectedStrokePanel, m_selectedStrokeIndex, m_dragStrokeNodeIdx, localPos);
            update();
        }
        break;
    }
    case DragTarget::FreeTransformMove:
        m_ftTranslateNorm += delta;
        update();
        break;
    case DragTarget::FreeTransformScale: {
        const QPointF c = m_ftBaseRectNorm.center() + m_ftTranslateNorm;
        const qreal d0 = std::max(0.01, QLineF(c, m_ftDragStartNorm).length());
        const qreal d1 = std::max(0.01, QLineF(c, currentNormalized).length());
        const qreal ratio = qBound(0.15, d1 / d0, 5.0);
        m_ftScaleX = qBound(0.15, m_ftStartScaleX * ratio, 5.0);
        m_ftScaleY = qBound(0.15, m_ftStartScaleY * ratio, 5.0);
        update();
        break;
    }
    case DragTarget::FreeTransformRotate: {
        const QPointF c = m_ftBaseRectNorm.center() + m_ftTranslateNorm;
        const qreal a0 = std::atan2(m_ftDragStartNorm.y() - c.y(), m_ftDragStartNorm.x() - c.x());
        const qreal a1 = std::atan2(currentNormalized.y() - c.y(), currentNormalized.x() - c.x());
        m_ftRotDeg = m_ftStartRotDeg + qRadiansToDegrees(a1 - a0);
        update();
        break;
    }
    case DragTarget::None:
        break;
    }

    m_lastDragPoint = currentNormalized;
}

void PageCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    const auto gestureScope = qScopeGuard([this]() { closeDragGesture(); });
    Q_UNUSED(gestureScope);
    QWidget::mouseReleaseEvent(event);
    if (event->button() == Qt::MiddleButton && m_panning) {
        m_panning = false;
        event->accept();
        return;
    }
    if (m_session != nullptr && (m_session->activeTool() == StudioTool::RectSelect || m_session->activeTool() == StudioTool::Lasso)) {
        if (m_selectionDragging) {
            m_selectionDragging = false;
            m_session->endSelection();
        }
        event->accept();
        return;
    }
    if (m_dragTarget == DragTarget::Stroke) {
        endStroke();
        event->accept();
        return;
    }
    if (m_dragTarget == DragTarget::GradientDraft) {
        const PanelNode *panel = m_session->activePanel();
        if (panel && panel->normalizedRect.width() > 1e-4 && panel->normalizedRect.height() > 1e-4) {
            const QRectF &pr = panel->normalizedRect;
            const QPointF sLocal((m_gradStartNorm.x() - pr.left()) / pr.width(), (m_gradStartNorm.y() - pr.top()) / pr.height());
            const QPointF eLocal((m_gradCurrentNorm.x() - pr.left()) / pr.width(), (m_gradCurrentNorm.y() - pr.top()) / pr.height());
            const QColor gCol = m_session->strokeColor().isValid() ? m_session->strokeColor() : m_session->fillConfig().color;
            m_session->addGradientToActivePanel(sLocal, eLocal, gCol);
        }
        m_dragTarget = DragTarget::None;
        update();
        event->accept();
        return;
    }
    if (m_dragTarget == DragTarget::PanelKnifeDraft) {
        const QPointF p0 = m_knifeStartNorm;
        const QPointF p1 = m_knifeCurrentNorm;
        m_dragTarget = DragTarget::None;
        if (m_session) {
            m_session->knifeSplitPanelsAlongLine(p0, p1, 0.016);
        }
        update();
        event->accept();
        return;
    }
    if (m_dragTarget == DragTarget::PanelDraft) {
        const QRectF draftRect(m_panelDraftStart, m_panelDraftCurrent);
        if (m_session->isTemplateEditMode()) {
            if (draftRect.normalized().width() >= 0.04 && draftRect.normalized().height() >= 0.04) {
                m_session->addTemplatePanel(draftRect);
            }
        } else if (draftRect.normalized().width() >= 0.05 && draftRect.normalized().height() >= 0.05) {
            m_session->addPanelToActivePage(draftRect);
        } else {
            m_session->splitActivePanel();
        }
        update();
    }
    m_dragTarget = DragTarget::None;
    m_resizeHandle = ResizeHandle::None;
    m_resizeStartRect = QRectF();
}

void PageCanvas::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        const qreal factor = event->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;
        setZoom(m_zoom * factor, event->position());
        event->accept();
        return;
    }
    QPointF delta;
    if (event->modifiers() & Qt::ShiftModifier) {
        delta = QPointF(event->angleDelta().y(), 0.0);
    } else {
        delta = QPointF(0.0, event->angleDelta().y());
    }
    if (event->modifiers() & Qt::AltModifier) {
        delta = QPointF(event->angleDelta().x(), event->angleDelta().y());
    }
    delta /= 2.0;
    m_panOffset += delta;
    Q_EMIT viewportChanged();
    update();
    event->accept();
}

void PageCanvas::tabletEvent(QTabletEvent *event)
{
    if (m_session == nullptr || !isStrokeToolActive()) {
        QWidget::tabletEvent(event);
        return;
    }

    const qreal pressure = qBound(0.05, event->pressure(), 1.0);
    switch (event->type()) {
    case QEvent::TabletPress:
        beginStrokeAt(event->position(), pressure);
        event->accept();
        break;
    case QEvent::TabletMove:
        continueStrokeAt(event->position(), pressure);
        event->accept();
        break;
    case QEvent::TabletRelease:
        endStroke();
        event->accept();
        break;
    default:
        QWidget::tabletEvent(event);
        break;
    }
}

void PageCanvas::contextMenuEvent(QContextMenuEvent *event)
{
    QWidget::contextMenuEvent(event);
    if (m_session == nullptr) {
        return;
    }
    QMenu menu(this);
    populateTemplateContextMenu(menu);
    if (menu.actions().isEmpty()) {
        return;
    }
    menu.exec(event->globalPos());
}

void PageCanvas::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasText())
        event->acceptProposedAction();
    else
        event->ignore();
}

void PageCanvas::dragMoveEvent(QDragMoveEvent *event)
{
    if (event->mimeData()->hasText())
        event->acceptProposedAction();
    else
        event->ignore();
}

void PageCanvas::dropEvent(QDropEvent *event)
{
    if (!m_session || !event->mimeData()->hasText()) {
        event->ignore();
        return;
    }
    const QString materialName = event->mimeData()->text();
    const QPointF normalizedPoint = normalizedPagePoint(event->position());
    const int panelIdx = m_session->panelIndexAt(normalizedPoint);
    if (panelIdx < 0) {
        event->ignore();
        return;
    }
    SceneObjectNode obj;
    obj.label = materialName;
    obj.category = QStringLiteral("Imported");
    obj.normalizedRect = QRectF(normalizedPoint.x() - 0.04, normalizedPoint.y() - 0.04, 0.08, 0.08);
    obj.layerName = QStringLiteral("Characters");
    obj.sourceName = materialName;
    obj.depth = 0;
    obj.rotation = 0.0;
    obj.scale = 1.0;
    obj.opacity = 1.0;
    obj.snappedToEdge = false;
    m_session->insertObjectAtPanel(panelIdx, obj);
    Q_EMIT zoomChanged(m_zoom);
    event->acceptProposedAction();
}

void PageCanvas::updateCursor()
{
    if (m_session == nullptr) {
        setCursor(m_cursorManager.cursorFor(CursorType::Default));
        return;
    }
    if (m_session->activeTool() == StudioTool::PanelKnife) {
        setCursor(Qt::CrossCursor);
        return;
    }
    const int toolIndex = static_cast<int>(m_session->activeTool());
    setCursor(m_cursorManager.cursorForTool(toolIndex));
}

QColor PageCanvas::sampleColorAt(const QPointF &canvasPoint) const
{
    if (m_session == nullptr || m_session->activePage() == nullptr) {
        return QColor();
    }
    const QPointF pageNorm = normalizedPagePoint(canvasPoint);
    if (pageNorm.x() < 0.0 || pageNorm.x() > 1.0 || pageNorm.y() < 0.0 || pageNorm.y() > 1.0) {
        return QColor();
    }
    const QRectF prLayout = pageRect();
    const int rw = 800;
    const int rh = qMax(100, qRound(800.0 * prLayout.height() / qMax(1.0, prLayout.width())));
    QImage img(rw, rh, QImage::Format_ARGB32);
    img.fill(Qt::white);
    PageRenderOptions opts;
    opts.view = &m_session->document().view;
    opts.screentoneLibrary = m_session->screentoneLibrary();
    opts.balloonStyleLibrary = m_session->balloonStyleLibrary();
    opts.textStyleLibrary = m_session->textStyleLibrary();
    opts.panel3DManager = m_panel3DManager;
    opts.forExport = false;
    opts.burnText = false;
    opts.showGuidesAndMeta = false;
    opts.pageWidthMm = m_session->document().pageSpec.trimWidthMm;
    opts.pageHeightMm = m_session->document().pageSpec.trimHeightMm;
    opts.materialAssets = &m_session->document().materialAssets;
    opts.blobsRootPath = m_panel3DManager ? m_panel3DManager->projectBlobsRoot() : QString();
    {
        QPainter p(&img);
        PageRenderer::renderPage(p, *m_session->activePage(), QRectF(0, 0, rw, rh), opts);
    }
    const int px = qBound(0, qRound(pageNorm.x() * (rw - 1)), rw - 1);
    const int py = qBound(0, qRound(pageNorm.y() * (rh - 1)), rh - 1);
    return img.pixelColor(px, py);
}

bool PageCanvas::isInlineBalloonEditing() const
{
    return m_inlineBalloonEditor != nullptr && m_inlineBalloonEditor->isVisible();
}

bool PageCanvas::startInlineBalloonEdit(int panelIndex, int balloonIndex)
{
    if (m_session == nullptr) {
        return false;
    }
    const PageNode *pg = m_session->activePage();
    if (pg == nullptr || panelIndex < 0 || panelIndex >= pg->panels.size()) {
        return false;
    }
    const PanelNode &panel = pg->panels[panelIndex];
    if (balloonIndex < 0 || balloonIndex >= panel.balloons.size()) {
        return false;
    }
    m_session->selectBalloon(panelIndex, balloonIndex);
    const SpeechBalloonNode &bal = panel.balloons[balloonIndex];

    if (!m_inlineBalloonEditor) {
        m_inlineBalloonEditor = new QPlainTextEdit(this);
        m_inlineBalloonEditor->setObjectName(QStringLiteral("inlineBalloonEditor"));
        m_inlineBalloonEditor->setStyleSheet(QStringLiteral(
            "QPlainTextEdit { background: #121620; color: #f1f5f9; border: 2px solid #dc3d34; "
            "border-radius: 4px; padding: 4px 6px; font-size: 9.5pt; }"));
        m_inlineBalloonEditor->installEventFilter(this);
    }

    QRect editorRect = widgetRectForPageNorm(bal.normalizedRect).toAlignedRect();
    const int ew = std::max(160, editorRect.width());
    const int eh = std::max(56, editorRect.height());
    const int maxX = std::max(0, width() - ew);
    const int maxY = std::max(0, height() - eh);
    editorRect = QRect(std::clamp(editorRect.x(), 0, maxX), std::clamp(editorRect.y(), 0, maxY), ew, eh);

    m_inlineEditPage = m_session->activePageIndex();
    m_inlineEditPanel = panelIndex;
    m_inlineEditBalloon = balloonIndex;
    m_inlineBalloonEditor->setGeometry(editorRect);
    m_inlineBalloonEditor->setPlainText(bal.text);
    m_inlineBalloonEditor->selectAll();
    m_inlineBalloonEditor->show();
    m_inlineBalloonEditor->raise();
    m_inlineBalloonEditor->setFocus(Qt::MouseFocusReason);
    return true;
}

void PageCanvas::commitInlineBalloonEdit()
{
    if (m_committingInlineEdit || !m_inlineBalloonEditor || !m_inlineBalloonEditor->isVisible()) {
        return;
    }
    m_committingInlineEdit = true;
    const auto guard = qScopeGuard([this]() { m_committingInlineEdit = false; });
    Q_UNUSED(guard);

    const QString newText = m_inlineBalloonEditor->toPlainText();
    const int editPage = m_inlineEditPage;
    const int editPanel = m_inlineEditPanel;
    const int editBalloon = m_inlineEditBalloon;
    m_inlineBalloonEditor->hide();
    m_inlineEditPage = -1;
    m_inlineEditPanel = -1;
    m_inlineEditBalloon = -1;

    if (m_session == nullptr || editPage != m_session->activePageIndex()) {
        return;
    }
    const PageNode *pg = m_session->activePage();
    if (pg == nullptr || editPanel < 0 || editPanel >= pg->panels.size()) {
        return;
    }
    const PanelNode &panel = pg->panels[editPanel];
    if (editBalloon < 0 || editBalloon >= panel.balloons.size()) {
        return;
    }
    if (panel.balloons[editBalloon].text != newText) {
        m_session->selectBalloon(editPanel, editBalloon);
        m_session->updateSelectedText(newText);
    }
}

void PageCanvas::cancelInlineBalloonEdit()
{
    if (m_committingInlineEdit || !m_inlineBalloonEditor) {
        return;
    }
    m_committingInlineEdit = true;
    const auto guard = qScopeGuard([this]() { m_committingInlineEdit = false; });
    Q_UNUSED(guard);
    m_inlineBalloonEditor->hide();
    m_inlineEditPage = -1;
    m_inlineEditPanel = -1;
    m_inlineEditBalloon = -1;
}

void PageCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (m_session != nullptr && event->button() == Qt::LeftButton) {
        const StudioTool tool = m_session->activeTool();
        if (tool == StudioTool::Select || tool == StudioTool::Text) {
            const QPointF normalizedPoint = normalizedPagePoint(event->position());
            const int panelIndex = m_session->panelIndexAt(normalizedPoint);
            if (panelIndex >= 0) {
                const int balloonIndex = m_session->balloonIndexAt(panelIndex, normalizedPoint);
                if (balloonIndex >= 0) {
                    startInlineBalloonEdit(panelIndex, balloonIndex);
                    event->accept();
                    return;
                }
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

bool PageCanvas::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_inlineBalloonEditor && m_inlineBalloonEditor != nullptr) {
        if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Escape) {
                cancelInlineBalloonEdit();
                setFocus();
                return true;
            }
            if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
                && (ke->modifiers() & Qt::ControlModifier)) {
                commitInlineBalloonEdit();
                setFocus();
                return true;
            }
        } else if (event->type() == QEvent::FocusOut) {
            commitInlineBalloonEdit();
        }
    }
    return QWidget::eventFilter(watched, event);
}
