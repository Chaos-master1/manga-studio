#include "PageCanvas.h"

#include "Theme.h"
#include "StudioSession.h"
#include "core/profiling/StudioProfiler.h"
#include "drawing/StrokeEngine.h"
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
#include <QRectF>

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

QColor objectFillColor(const QString &category)
{
    if (category.contains("Background", Qt::CaseInsensitive)) {
        return MangaTheme::ObjectFillBackground;
    }
    if (category.contains("Effect", Qt::CaseInsensitive)) {
        return MangaTheme::ObjectFillEffect;
    }
    return MangaTheme::ObjectFillDefault;
}

void drawTonePattern(QPainter &painter, const QRectF &rect, const PanelNode &panel, ScreentoneLibrary *library)
{
    ScreentoneStyle style;
    bool haveStyle = false;
    if (library != nullptr && !panel.toneStyleLibraryId.isEmpty()) {
        const ScreentoneStyle *entry = library->byId(panel.toneStyleLibraryId);
        if (entry != nullptr) {
            style = *entry;
            haveStyle = true;
        }
    }
    if (!haveStyle) {
        const QString preset = panel.tonePreset;
        if (preset == "Light dots") {
            style.id = "light-dots-v1";
            style.pattern = ScreentonePattern::Dots;
            style.density = 0.35;
            style.color = MangaTheme::DefaultInk.name();
        } else if (preset == "Medium dots") {
            style.id = "medium-dots-v1";
            style.pattern = ScreentonePattern::Dots;
            style.density = 0.55;
            style.color = MangaTheme::DefaultInk.name();
        } else if (preset == "Dense dots") {
            style.id = "dense-dots-v1";
            style.pattern = ScreentonePattern::Dots;
            style.density = 0.80;
            style.color = MangaTheme::DefaultInk.name();
        } else if (preset == "Shadow hatch") {
            style.id = "shadow-hatch-v1";
            style.pattern = ScreentonePattern::Hatch;
            style.density = 0.60;
            style.angle = 45.0;
            style.color = MangaTheme::DefaultInk.name();
        } else if (preset == "None" || preset.isEmpty()) {
            return;
        } else {
            return;
        }
    }
    if (panel.toneDensity >= 0) style.density = panel.toneDensity;
    if (panel.toneAngle >= 0) style.angle = panel.toneAngle;
    if (panel.toneScale >= 0) style.scale = panel.toneScale;
    if (!panel.toneColor.isEmpty()) style.color = panel.toneColor;

    painter.save();
    painter.setClipRect(rect);

    const int cellPx = qMax(8, static_cast<int>(20 * style.scale * (rect.width() / 100.0)));
    const QColor color(style.color);
    const qreal alpha = qBound(0.05, style.density, 1.0);
    QColor dotColor = color;
    dotColor.setAlphaF(alpha);

    painter.translate(rect.center());
    painter.rotate(style.angle);
    painter.translate(-rect.center());

    const int countX = static_cast<int>(rect.width() / cellPx) + 2;
    const int countY = static_cast<int>(rect.height() / cellPx) + 2;
    const qreal startX = rect.left() - cellPx;
    const qreal startY = rect.top() - cellPx;

    switch (style.pattern) {
        case ScreentonePattern::Dots: {
            painter.setPen(Qt::NoPen);
            painter.setBrush(dotColor);
            const qreal radius = cellPx * 0.35;
            for (int j = 0; j < countY; ++j) {
                for (int i = 0; i < countX; ++i) {
                    painter.drawEllipse(QPointF(startX + i * cellPx, startY + j * cellPx), radius, radius);
                }
            }
            break;
        }
        case ScreentonePattern::Hatch: {
            painter.setPen(QPen(dotColor, qMax(1.0, cellPx * 0.20)));
            const int spacing = cellPx;
            for (int j = -countY; j < countY; ++j) {
                painter.drawLine(QPointF(rect.left() - rect.height(), startY + j * spacing),
                                 QPointF(rect.right() + rect.height(), startY + j * spacing + rect.height()));
            }
            break;
        }
        case ScreentonePattern::CrossHatch: {
            painter.setPen(QPen(dotColor, qMax(1.0, cellPx * 0.18)));
            const int spacing = cellPx;
            for (int j = -countY; j < countY; ++j) {
                painter.drawLine(QPointF(rect.left() - rect.height(), startY + j * spacing),
                                 QPointF(rect.right() + rect.height(), startY + j * spacing + rect.height()));
            }
            for (int i = -countX; i < countX; ++i) {
                painter.drawLine(QPointF(startX + i * spacing, rect.top()),
                                 QPointF(startX + i * spacing, rect.bottom()));
            }
            break;
        }
        case ScreentonePattern::Lines: {
            painter.setPen(QPen(dotColor, qMax(1.0, cellPx * 0.18)));
            const int spacing = qMax(2, cellPx / 2);
            for (int j = -countY * 2; j < countY * 2; ++j) {
                painter.drawLine(QPointF(rect.left() - rect.height(), startY + j * spacing),
                                 QPointF(rect.right() + rect.height(), startY + j * spacing));
            }
            break;
        }
        case ScreentonePattern::Bricks: {
            painter.setBrush(dotColor);
            painter.setPen(Qt::NoPen);
            const int w = cellPx * 2;
            const int h = cellPx;
            for (int j = -countY; j < countY * 2; ++j) {
                const int xOffset = (j % 2 == 0) ? 0 : w / 2;
                for (int i = -countX; i < countX; ++i) {
                    const QRectF brick(startX + i * w + xOffset, startY + j * h, w * 0.7, h * 0.7);
                    painter.drawRect(brick);
                }
            }
            break;
        }
        case ScreentonePattern::Noise: {
            painter.setPen(Qt::NoPen);
            painter.setBrush(dotColor);
            const int n = static_cast<int>(rect.width() * rect.height() * 0.001 * style.density);
            for (int i = 0; i < n; ++i) {
                const qreal x = rect.left() + (QRandomGenerator::global()->bounded(RAND_MAX) % static_cast<int>(rect.width()));
                const qreal y = rect.top() + (QRandomGenerator::global()->bounded(RAND_MAX) % static_cast<int>(rect.height()));
                painter.drawEllipse(QPointF(x, y), 0.6, 0.6);
            }
            break;
        }
        case ScreentonePattern::Stars: {
            painter.setBrush(dotColor);
            painter.setPen(Qt::NoPen);
            const int spacing = cellPx * 2;
            for (int j = -countY; j < countY; ++j) {
                for (int i = -countX; i < countX; ++i) {
                    const QPointF c(startX + i * spacing, startY + j * spacing);
                    const qreal radius = cellPx * 0.25;
                    QPolygonF star;
                    for (int k = 0; k < 5; ++k) {
                        const qreal t = k / 5.0 * 2.0 * M_PI - M_PI / 2.0;
                        star << QPointF(c.x() + radius * std::cos(t), c.y() + radius * std::sin(t));
                    }
                    painter.drawPolygon(star);
                }
            }
            break;
        }
        case ScreentonePattern::Mesh: {
            painter.setPen(QPen(dotColor, qMax(1.0, cellPx * 0.10)));
            const int spacing = cellPx;
            for (int j = -countY; j < countY; ++j) {
                painter.drawLine(QPointF(rect.left(), startY + j * spacing), QPointF(rect.right(), startY + j * spacing));
            }
            for (int i = -countX; i < countX; ++i) {
                painter.drawLine(QPointF(startX + i * spacing, rect.top()), QPointF(startX + i * spacing, rect.bottom()));
            }
            break;
        }
        case ScreentonePattern::Gradient: {
            QLinearGradient grad(rect.topLeft(), rect.bottomLeft());
            QColor transparent = color;
            transparent.setAlphaF(0.0);
            grad.setColorAt(0.0, dotColor);
            grad.setColorAt(1.0, transparent);
            painter.fillRect(rect, QBrush(grad));
            break;
        }
        default: {
            painter.setPen(Qt::NoPen);
            painter.setBrush(dotColor);
            const qreal radius = cellPx * 0.30;
            for (int j = 0; j < countY; ++j) {
                for (int i = 0; i < countX; ++i) {
                    painter.drawEllipse(QPointF(startX + i * cellPx, startY + j * cellPx), radius, radius);
                }
            }
            break;
        }
    }
    painter.restore();
}

bool balloonStyleHasTail(const QString &styleName)
{
    return !styleName.contains("Narration", Qt::CaseInsensitive)
        && !styleName.contains("SFX", Qt::CaseInsensitive);
}

QPainterPath cloudBalloonPath(const QRectF &rect)
{
    QPainterPath path;
    const qreal cx = rect.center().x();
    const qreal cy = rect.center().y();
    const qreal rx = rect.width() / 2.0;
    const qreal ry = rect.height() / 2.0;
    const qreal bumpR = qMin(rx, ry) * 0.28;
    const int bumps = 8;
    for (int i = 0; i < bumps; ++i) {
        const qreal angle = (static_cast<qreal>(i) / bumps) * 6.283185307179586;
        const qreal bx = cx + qCos(angle) * (rx - bumpR * 0.3);
        const qreal by = cy + qSin(angle) * (ry - bumpR * 0.3);
        const qreal nextAngle = (static_cast<qreal>(i + 1) / bumps) * 6.283185307179586;
        const qreal nx = cx + qCos(nextAngle) * (rx - bumpR * 0.3);
        const qreal ny = cy + qSin(nextAngle) * (ry - bumpR * 0.3);
        const qreal midAngle = (angle + nextAngle) / 2.0;
        const qreal cpx = cx + qCos(midAngle) * rx;
        const qreal cpy = cy + qSin(midAngle) * ry;
        if (i == 0) path.moveTo(bx, by);
        path.quadTo(cpx, cpy, nx, ny);
    }
    path.closeSubpath();
    return path;
}

QPolygonF spikedBalloonPolygon(const QRectF &rect)
{
    QPolygonF polygon;
    const QPointF center = rect.center();
    const qreal outerX = rect.width() / 2.0;
    const qreal outerY = rect.height() / 2.0;
    const qreal innerX = outerX * 0.85;
    const qreal innerY = outerY * 0.85;
    constexpr int points = 20;

    for (int index = 0; index < points; ++index) {
        const qreal angle = (static_cast<qreal>(index) / points) * 6.283185307179586;
        const bool outer = index % 2 == 0;
        const qreal radiusX = outer ? outerX : innerX;
        const qreal radiusY = outer ? outerY : innerY;
        polygon.append(QPointF(center.x() + qCos(angle) * radiusX, center.y() + qSin(angle) * radiusY));
    }
    return polygon;
}

QPainterPath wavyBalloonPath(const QRectF &rect)
{
    QPainterPath path;
    const qreal w = rect.width();
    const qreal h = rect.height();
    const qreal amplitude = h * 0.06;
    const int waves = 6;
    path.moveTo(rect.left(), rect.top() + h * 0.5);
    for (int i = 0; i <= waves * 4; ++i) {
        const qreal t = static_cast<qreal>(i) / (waves * 4);
        const qreal x = rect.left() + t * w;
        const qreal y = rect.top() + h * 0.5 + qSin(t * waves * 6.283185307179586) * amplitude;
        path.lineTo(x, y);
    }
    for (int i = waves * 4; i >= 0; --i) {
        const qreal t = static_cast<qreal>(i) / (waves * 4);
        const qreal x = rect.left() + t * w;
        const qreal y = rect.bottom() - h * 0.5 + qSin(t * waves * 6.283185307179586) * amplitude;
        path.lineTo(x, y);
    }
    path.closeSubpath();
    return path;
}

QPolygonF heartBalloonPolygon(const QRectF &rect)
{
    QPolygonF polygon;
    const qreal w = rect.width();
    const qreal h = rect.height();
    const qreal cx = rect.center().x();
    const qreal cy = rect.center().y();
    constexpr int points = 32;
    for (int i = 0; i < points; ++i) {
        const qreal t = (static_cast<qreal>(i) / points) * 6.283185307179586;
        const qreal hx = 16.0 * qPow(qSin(t), 3.0);
        const qreal hy = -(13.0 * qCos(t) - 5.0 * qCos(2.0 * t) - 2.0 * qCos(3.0 * t) - qCos(4.0 * t));
        const qreal sx = w / 36.0;
        const qreal sy = h / 36.0;
        polygon.append(QPointF(cx + hx * sx, cy + hy * sy));
    }
    return polygon;
}

QPolygonF sfxBurstPolygon(const QRectF &rect)
{
    QPolygonF polygon;
    const QPointF center = rect.center();
    const qreal outerX = rect.width() / 2.0;
    const qreal outerY = rect.height() / 2.0;
    const qreal innerX = outerX * 0.72;
    const qreal innerY = outerY * 0.72;
    constexpr int points = 14;

    for (int index = 0; index < points; ++index) {
        const qreal angle = (static_cast<qreal>(index) / points) * 6.283185307179586;
        const bool outer = index % 2 == 0;
        const qreal radiusX = outer ? outerX : innerX;
        const qreal radiusY = outer ? outerY : innerY;
        polygon.append(QPointF(center.x() + qCos(angle) * radiusX, center.y() + qSin(angle) * radiusY));
    }

    return polygon;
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

void drawVerticalText(QPainter &painter, const QRectF &rect, const QString &text)
{
    QFontMetrics metrics(painter.font());
    const QString normalized = text.simplified();
    const qreal lineHeight = metrics.height() + 1.0;
    const qreal totalHeight = lineHeight * normalized.size();
    qreal y = rect.center().y() - totalHeight / 2.0;

    for (const QChar character : normalized) {
        if (character.isSpace()) {
            y += lineHeight;
            continue;
        }
        const QRectF charRect(rect.left(), y, rect.width(), lineHeight);
        painter.drawText(charRect, Qt::AlignCenter, QString(character));
        y += lineHeight;
    }
}

void drawOutlinedText(QPainter &painter, const QRectF &rect, const QString &text, const QColor &textColor, qreal outlineWidth, const QColor &outlineColor)
{
    if (outlineWidth <= 0.0 || text.isEmpty()) {
        painter.setPen(textColor);
        painter.drawText(rect, Qt::AlignCenter | Qt::TextWordWrap, text);
        return;
    }
    QFontMetrics metrics(painter.font());
    const QRect textBounds = metrics.boundingRect(rect.toRect(), Qt::AlignCenter | Qt::TextWordWrap, text);
    QPainterPath path;
    path.addText(textBounds.center().x() - textBounds.width() / 2, textBounds.center().y() + metrics.ascent() / 2 - metrics.height() / 2, painter.font(), text);
    painter.setPen(QPen(outlineColor, outlineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(path);
    painter.setPen(Qt::NoPen);
    painter.setBrush(textColor);
    painter.drawPath(path);
}

void drawRubyText(QPainter &painter, const QRectF &rect, const QString &text, const QString &rubyText)
{
    if (rubyText.isEmpty() || text.isEmpty()) {
        painter.drawText(rect, Qt::AlignCenter | Qt::TextWordWrap, text);
        return;
    }
    QFont mainFont = painter.font();
    QFont rubyFont = mainFont;
    rubyFont.setPointSize(qMax(6, mainFont.pointSize() - 4));
    QFontMetrics mainMetrics(mainFont);
    QFontMetrics rubyMetrics(rubyFont);
    const qreal rubyHeight = rubyMetrics.height();
    const qreal mainHeight = mainMetrics.height();
    const qreal spacing = 2.0;
    const qreal totalHeight = rubyHeight + spacing + mainHeight;
    qreal y = rect.center().y() - totalHeight / 2.0;
    const QRectF rubyRect(rect.left(), y, rect.width(), rubyHeight);
    painter.setFont(rubyFont);
    painter.drawText(rubyRect, Qt::AlignCenter, rubyText);
    y += rubyHeight + spacing;
    const QRectF mainRect(rect.left(), y, rect.width(), mainHeight);
    painter.setFont(mainFont);
    painter.drawText(mainRect, Qt::AlignCenter | Qt::TextWordWrap, text);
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
}

void PageCanvas::setSession(StudioSession *session)
{
    if (m_session == session) {
        return;
    }

    if (m_session != nullptr) {
        disconnect(m_session, nullptr, this, nullptr);
    }

    m_session = session;

    if (m_session != nullptr) {
        connect(m_session, &StudioSession::documentChanged, this, [this]() {
            if (m_session != nullptr) {
                invalidateStrokeCacheForPage(m_session->activePageIndex());
            } else {
                invalidateStrokeCache();
            }
            update();
        });
        connect(m_session, &StudioSession::selectionChanged, this, qOverload<>(&PageCanvas::update));
        connect(m_session, &StudioSession::toolChanged, this, &PageCanvas::updateCursor);
    }

    invalidateStrokeCache();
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
    if (!pageRect().adjusted(-handleSize(), -handleSize(), handleSize(), handleSize()).contains(canvasPoint)) {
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
        color = MangaTheme::DefaultInk;
        break;
    case StudioTool::Ink:
        toolName = QStringLiteral("Ink");
        color = QColor("#000000");
        break;
    case StudioTool::Eraser:
        toolName = QStringLiteral("Eraser");
        color = QColor("#ffffff");
        break;
    default:
        return;
    }
    m_session->captureUndoPoint();
    const qreal pressureCurve = m_session->activeBrushPreset().pressureCurve;
    m_session->beginStroke(toolName, color, m_brushSize, QStringLiteral("Drawing"), pressureCurve);
    m_lastSmoothedPoint = normalizedPagePoint(canvasPoint);
    m_hasSmoothedPoint = true;
    m_session->appendStrokePoint(m_lastSmoothedPoint, pressure);
    m_dragTarget = DragTarget::Stroke;
    update();
}

void PageCanvas::continueStrokeAt(const QPointF &canvasPoint, qreal pressure)
{
    if (m_dragTarget != DragTarget::Stroke || m_session == nullptr) {
        return;
    }
    const QPointF raw = normalizedPagePoint(canvasPoint);
    QPointF smoothed = raw;
    if (m_hasSmoothedPoint) {
        constexpr qreal alpha = 0.4;
        smoothed = m_lastSmoothedPoint + alpha * (raw - m_lastSmoothedPoint);
    }
    m_lastSmoothedPoint = smoothed;
    m_hasSmoothedPoint = true;
    m_session->appendStrokePoint(smoothed, pressure);
    update();
}

void PageCanvas::endStroke()
{
    if (m_dragTarget != DragTarget::Stroke) {
        return;
    }
    m_session->endStroke();
    m_dragTarget = DragTarget::None;
    m_hasSmoothedPoint = false;
    update();
}

void PageCanvas::cancelStroke()
{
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
            if (QLineF(normalized, stroke.points.first().position).length() < bestDistance) {
                bestDistance = QLineF(normalized, stroke.points.first().position).length();
                bestStroke = s;
            }
        } else {
            for (int i = 0; i < stroke.points.size() - 1; ++i) {
                const qreal d = distanceToSegment(normalized, stroke.points[i].position, stroke.points[i + 1].position);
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
        const QRectF canvasRect = canvasRectForNormalizedRect(
            stroke.normalizedRect.isValid() && !stroke.normalizedRect.isEmpty()
                ? stroke.normalizedRect
                : StrokeEngine::boundingBox(stroke).adjusted(-0.01, -0.01, 0.01, 0.01));
        QPen pen(color, width);
        pen.setStyle(style);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(canvasRect);
    };
    drawOutline(m_hoveredStrokePanel, m_hoveredStrokeIndex, QColor(58, 160, 255, 200), 1, Qt::SolidLine);
    drawOutline(m_selectedStrokePanel, m_selectedStrokeIndex, QColor(255, 138, 58, 230), 2, Qt::DashLine);
}

QRectF PageCanvas::pageRect() const
{
    return QRectF(width() * 0.24, 42.0, width() * 0.52, height() - 84.0);
}

QPointF PageCanvas::toLayoutCoords(const QPointF &canvasPoint) const
{
    return QPointF(
        (canvasPoint.x() - m_panOffset.x()) / m_zoom,
        (canvasPoint.y() - m_panOffset.y()) / m_zoom);
}

QPointF PageCanvas::normalizedPagePoint(const QPointF &canvasPoint) const
{
    const QPointF layout = toLayoutCoords(canvasPoint);
    const QRectF page = pageRect();
    return QPointF(
        (layout.x() - page.left()) / page.width(),
        (layout.y() - page.top()) / page.height());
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
    const QPointF anchorLayout = toLayoutCoords(anchorCanvasPos);
    m_zoom = newZoom;
    m_panOffset = QPointF(
        anchorCanvasPos.x() - anchorLayout.x() * m_zoom,
        anchorCanvasPos.y() - anchorLayout.y() * m_zoom);
    Q_EMIT zoomChanged(m_zoom);
    update();
}

void PageCanvas::resetView()
{
    m_zoom = 1.0;
    m_panOffset = QPointF(0.0, 0.0);
    Q_EMIT zoomChanged(m_zoom);
    update();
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

    const QRectF selectedRect = canvasRectForNormalizedRect(selectedNormalizedRect());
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

    painter.save();
    painter.translate(m_panOffset);
    painter.scale(m_zoom, m_zoom);

    const QRectF page = pageRect();
    const QRectF bleedRect = page.adjusted(-18.0, -18.0, 18.0, 18.0);
    const QRectF safeRect = page.adjusted(20.0, 20.0, -20.0, -20.0);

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

    painter.fillRect(page, MangaTheme::PageBackground);

    QPen framePen(MangaTheme::PageFrame);
    framePen.setWidth(3);
    painter.setPen(framePen);
    painter.drawRect(page);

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

    if (m_session != nullptr && m_session->activePage() != nullptr) {
        ensureStrokeCacheForActivePage();
        if (m_strokeCacheByPage.contains(m_session->activePageIndex())) {
            const QImage &cache = m_strokeCacheByPage.value(m_session->activePageIndex());
            painter.drawImage(page.topLeft(), cache);
        }
        if (!m_session->inProgressStroke().id.isEmpty()) {
            const PageNode *activePage = m_session->activePage();
            const int activePanel = m_session->activePanelIndex();
            if (activePanel >= 0 && activePanel < activePage->panels.size()) {
                const PanelNode &panel = activePage->panels[activePanel];
                const QRectF panelCanvasRect = canvasRectForNormalizedRect(panel.normalizedRect);
                const StrokeNode &inProgress = m_session->inProgressStroke();
                if (inProgress.tool == QLatin1String("Eraser")) {
                    const QSize needed(static_cast<int>(qMax(1.0, panelCanvasRect.width())),
                                        static_cast<int>(qMax(1.0, panelCanvasRect.height())));
                    if (m_eraserScratch.size() != needed) {
                        m_eraserScratch = QImage(needed, QImage::Format_ARGB32_Premultiplied);
                    }
                    m_eraserScratch.fill(Qt::transparent);
                    QPainter scratchPainter(&m_eraserScratch);
                    scratchPainter.translate(-panelCanvasRect.left(), -panelCanvasRect.top());
                    StrokeEngine::paintEraserTo(scratchPainter, inProgress, panelCanvasRect);
                    scratchPainter.end();
                    painter.drawImage(panelCanvasRect.topLeft(), m_eraserScratch);
                } else {
                    StrokeEngine::paintTo(painter, inProgress, panelCanvasRect);
                }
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

    const PageNode *activePage = m_session != nullptr ? m_session->activePage() : nullptr;
    const int selectedPanelIndex = m_session != nullptr ? m_session->activePanelIndex() : -1;
    const int selectedBalloonIndex = m_session != nullptr ? m_session->activeBalloonIndex() : -1;
    const int selectedObjectIndex = m_session != nullptr ? m_session->activeObjectIndex() : -1;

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
        const bool toneVisible = view.showTone && isLayerVisible(activePage, "Tone");

        for (int index = 0; index < activePage->panels.size(); ++index) {
            const PanelNode &panel = activePage->panels[index];
            QRectF panelRect(
                page.left() + panel.normalizedRect.left() * page.width(),
                page.top() + panel.normalizedRect.top() * page.height(),
                panel.normalizedRect.width() * page.width(),
                panel.normalizedRect.height() * page.height());

            if (toneVisible && (panel.tonePreset != "None" || !panel.toneStyleLibraryId.isEmpty())) {
                drawTonePattern(painter, panelRect.adjusted(4.0, 4.0, -4.0, -4.0), panel, m_session->screentoneLibrary());
            }

            if (panelFramesVisible) {
                QPen panelPen(index == selectedPanelIndex ? MangaTheme::PanelFrameSelected : MangaTheme::PanelFrameDefault, index == selectedPanelIndex ? 4 : 2);
                painter.setPen(panelPen);
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(panelRect);

                QFont labelFont = painter.font();
                labelFont.setPointSize(8);
                labelFont.setCapitalization(QFont::AllUppercase);
                painter.setFont(labelFont);
                const QRectF labelRect = panelRect.adjusted(6.0, 4.0, -6.0, -4.0);
                const QString labelText = panel.label;
                QFontMetrics fm(labelFont);
                const QRect textBounds = fm.boundingRect(labelText);
                const QRectF bgRect(labelRect.left(), labelRect.top(), textBounds.width() + 8.0, textBounds.height() + 4.0);
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(255, 255, 255, 180));
                painter.drawRoundedRect(bgRect, 3.0, 3.0);
                painter.setPen(index == selectedPanelIndex ? MangaTheme::PanelLabelSelected : MangaTheme::PanelLabelDefault);
                painter.drawText(labelRect, Qt::AlignLeft | Qt::AlignTop, labelText);

                if (index > 0) {
                    const PanelNode &prev = activePage->panels[index - 1];
                    QRectF prevRect(
                        page.left() + prev.normalizedRect.left() * page.width(),
                        page.top() + prev.normalizedRect.top() * page.height(),
                        prev.normalizedRect.width() * page.width(),
                        prev.normalizedRect.height() * page.height());
                    const qreal gutterLeft = qMax(prevRect.right(), panelRect.left());
                    const qreal gutterRight = qMin(prevRect.left(), panelRect.right());
                    const qreal gutterTop = qMax(prevRect.bottom(), panelRect.top());
                    const qreal gutterBottom = qMin(prevRect.top(), panelRect.bottom());
                    const bool horizontalGutter = (gutterLeft < gutterRight);
                    const bool verticalGutter = (gutterTop < gutterBottom);
                    painter.setPen(QPen(MangaTheme::GutterGuide, 1, Qt::DashLine));
                    painter.setBrush(Qt::NoBrush);
                    if (horizontalGutter) {
                        const qreal midY = (gutterTop + gutterBottom) / 2.0;
                        painter.drawLine(QPointF(gutterLeft, midY), QPointF(gutterRight, midY));
                    }
                    if (verticalGutter) {
                        const qreal midX = (gutterLeft + gutterRight) / 2.0;
                        painter.drawLine(QPointF(midX, gutterTop), QPointF(midX, gutterBottom));
                    }
                }
            }

            if (dialogueVisible) {
                for (int balloonIndex = 0; balloonIndex < panel.balloons.size(); ++balloonIndex) {
                    const SpeechBalloonNode &balloon = panel.balloons[balloonIndex];
                    const bool balloonSelected = index == selectedPanelIndex && balloonIndex == selectedBalloonIndex;
                    QRectF balloonRect(
                        page.left() + balloon.normalizedRect.left() * page.width(),
                        page.top() + balloon.normalizedRect.top() * page.height(),
                        balloon.normalizedRect.width() * page.width(),
                        balloon.normalizedRect.height() * page.height());
                    QPointF tailPoint(
                        page.left() + balloon.tailAnchor.x() * page.width(),
                        page.top() + balloon.tailAnchor.y() * page.height());
                    QPointF tailStart(balloonRect.center().x(), balloonRect.bottom() - 2.0);

                    const bool isVertical = balloon.styleName.contains("Vertical", Qt::CaseInsensitive);
                    painter.setPen(QPen(balloonSelected ? MangaTheme::BalloonFrameSelected : MangaTheme::BalloonFrameDefault, balloonSelected ? 3 : 2));
                    painter.setBrush(balloonSelected ? MangaTheme::BalloonFillSelected : MangaTheme::BalloonFillDefault);
                    const int shapeIdx = balloon.shapeOverride >= 0 ? balloon.shapeOverride : static_cast<int>(BalloonShape::Rounded);
                    const auto shape = static_cast<BalloonShape>(shapeIdx);
                    switch (shape) {
                    case BalloonShape::Rect:
                    case BalloonShape::Caption:
                        painter.drawRect(balloonRect);
                        break;
                    case BalloonShape::Oval:
                    case BalloonShape::Whisper:
                        painter.drawEllipse(balloonRect);
                        break;
                    case BalloonShape::Cloud:
                        painter.drawPath(cloudBalloonPath(balloonRect));
                        break;
                    case BalloonShape::Jagged:
                    case BalloonShape::Burst:
                        painter.drawPolygon(sfxBurstPolygon(balloonRect));
                        break;
                    case BalloonShape::Spike:
                    case BalloonShape::Spiked:
                        painter.drawPolygon(spikedBalloonPolygon(balloonRect));
                        break;
                    case BalloonShape::Wavy:
                        painter.drawPath(wavyBalloonPath(balloonRect));
                        break;
                    case BalloonShape::Heart:
                        painter.drawPolygon(heartBalloonPolygon(balloonRect));
                        break;
                    default:
                        painter.drawRoundedRect(balloonRect, 18.0, 18.0);
                        break;
                    }
                    if (shape != BalloonShape::Caption && shape != BalloonShape::Whisper) {
                        QPainterPath tailPath;
                        QPointF tailBase(balloonRect.center().x(), balloonRect.bottom() - 3.0);
                        QPointF tailTip = tailPoint;
                        qreal dx = tailTip.x() - tailBase.x();
                        qreal dy = tailTip.y() - tailBase.y();
                        qreal len = qSqrt(dx * dx + dy * dy);
                        if (len > 1.0) {
                            QPointF perp(-dy / len, dx / len);
                            tailPath.moveTo(tailBase + perp * 4.0);
                            tailPath.lineTo(tailTip);
                            tailPath.lineTo(tailBase - perp * 4.0);
                            tailPath.closeSubpath();
                            painter.setPen(Qt::NoPen);
                            painter.setBrush(balloonSelected ? MangaTheme::BalloonFillSelected : MangaTheme::BalloonFillDefault);
                            painter.drawPath(tailPath);
                            painter.setPen(QPen(balloonSelected ? MangaTheme::BalloonFrameSelected : MangaTheme::BalloonFrameDefault, balloonSelected ? 3 : 2));
                            painter.setBrush(Qt::NoBrush);
                            painter.drawPath(tailPath);
                        }
                    }
                    if (balloonSelected && balloonStyleHasTail(balloon.styleName) && m_session != nullptr && m_session->activeTool() == StudioTool::Select) {
                        painter.setPen(QPen(MangaTheme::BalloonTailHandle, 2));
                        painter.setBrush(MangaTheme::HandleFill);
                        painter.drawEllipse(tailPoint, handleSize() * 0.55, handleSize() * 0.55);
                    }

                    QFont balloonFont = painter.font();
                    balloonFont.setPointSize(9);
                    balloonFont.setCapitalization(QFont::MixedCase);
                    painter.setFont(balloonFont);
                    painter.setPen(MangaTheme::BalloonText);
                    const QRectF textRect = balloonRect.adjusted(10.0, 8.0, -10.0, -8.0);
                    if (isVertical) {
                        drawVerticalText(painter, textRect, balloon.text);
                    } else if (balloon.rubyEnabled && !balloon.rubyText.isEmpty()) {
                        drawRubyText(painter, textRect, balloon.text, balloon.rubyText);
                    } else if (balloon.textOutlineWidth > 0.0) {
                        const QColor outlineColor = balloon.textOutlineColor.isEmpty() ? QColor("#ffffff") : QColor(balloon.textOutlineColor);
                        drawOutlinedText(painter, textRect, balloon.text, MangaTheme::BalloonText, balloon.textOutlineWidth, outlineColor);
                    } else {
                        painter.drawText(textRect, Qt::AlignCenter | Qt::TextWordWrap, balloon.text);
                    }
                    /* Text overflow detection */
                    if (!balloon.text.isEmpty()) {
                        QFontMetrics fm(balloonFont);
                        const QRect textBounds = fm.boundingRect(textRect.toRect(), Qt::AlignCenter | Qt::TextWordWrap, balloon.text);
                        if (textBounds.height() > textRect.height() || textBounds.width() > textRect.width()) {
                            painter.save();
                            painter.setPen(QPen(QColor(255, 50, 50, 200), 2, Qt::DashLine));
                            painter.setBrush(Qt::NoBrush);
                            painter.drawRect(balloonRect.adjusted(2, 2, -2, -2));
                            const QPointF warnPos(balloonRect.right() - 12, balloonRect.top() + 12);
                            painter.setPen(QPen(QColor(255, 50, 50), 1));
                            painter.setBrush(QColor(255, 50, 50));
                            painter.drawEllipse(warnPos, 4, 4);
                            painter.restore();
                        }
                    }
                }
            }

            for (int objectIndex = 0; objectIndex < panel.objects.size(); ++objectIndex) {
                const SceneObjectNode &object = panel.objects[objectIndex];
                if (!isLayerVisible(activePage, object.layerName)) {
                    continue;
                }

                const bool objectSelected = index == selectedPanelIndex && objectIndex == selectedObjectIndex;
                QRectF objectRect(
                    page.left() + object.normalizedRect.left() * page.width(),
                    page.top() + object.normalizedRect.top() * page.height(),
                    object.normalizedRect.width() * page.width(),
                    object.normalizedRect.height() * page.height());

                painter.setPen(QPen(objectSelected ? MangaTheme::ObjectFrameSelected : MangaTheme::ObjectFrameDefault, objectSelected ? 3 : 2));
                painter.setBrush(objectSelected ? MangaTheme::ObjectFillSelected : objectFillColor(object.category));
                painter.drawRoundedRect(objectRect, 8.0, 8.0);

                QFont objectFont = painter.font();
                objectFont.setPointSize(8);
                objectFont.setCapitalization(QFont::AllUppercase);
                painter.setFont(objectFont);
                painter.setPen(MangaTheme::BalloonText);
                painter.drawText(objectRect.adjusted(8.0, 6.0, -8.0, -6.0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, object.sourceName);
            }
        }
    }

    painter.restore();

    painter.setPen(MangaTheme::HeadingText);
    QFont smallFont = painter.font();
    smallFont.setPointSize(9);
    smallFont.setCapitalization(QFont::AllUppercase);
    painter.setFont(smallFont);

    if (view.showHeading) {
        const QString pageHeading = activePage != nullptr
            ? QString("%1 - %2").arg(activePage->title, activePage->templateLabel)
            : QStringLiteral("Page stage - 1/1200 in document units");
        painter.drawText(QRectF(page.left(), 12.0, page.width(), 22.0), Qt::AlignCenter, pageHeading);

        QFont bodyFont = painter.font();
        bodyFont.setCapitalization(QFont::MixedCase);
        bodyFont.setPointSize(12);
        painter.setFont(bodyFont);
        painter.setPen(MangaTheme::SubtitleText);
        painter.drawText(QRectF(34.0, 36.0, 340.0, 80.0), Qt::AlignLeft | Qt::AlignTop, "Native manga page stage");

        QString rightText = "Cast, materials, and polish stay docked around one permanent canvas.";
        if (view.showCastLabels) {
            if (const PanelNode *panel = m_session != nullptr ? m_session->activePanel() : nullptr) {
                rightText = QString("%1\n%2").arg(panel->beat, panel->finishHint);
            }
        }

        painter.drawText(QRectF(width() - 340.0, 36.0, 300.0, 120.0), Qt::AlignRight | Qt::AlignTop, rightText);
    }

    if (m_session != nullptr && m_session->activeTool() == StudioTool::Select) {
        const QRectF selectedRect = canvasRectForNormalizedRect(selectedNormalizedRect());
        if (selectedRect.isValid() && !selectedRect.isEmpty()) {
            drawResizeHandles(painter, selectedRect);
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
        if (sel.active && !sel.normalizedPath.isEmpty()) {
            painter.save();
            QPen selPen(QColor(0, 120, 255, 200), 1.5, Qt::DashLine);
            painter.setPen(selPen);
            painter.setBrush(QColor(0, 120, 255, 30));
            if (sel.mode == SelectionMode::Rect) {
                const QRectF selRect = canvasRectForNormalizedRect(sel.normalizedRect);
                painter.drawRect(selRect);
            } else {
                QPainterPath path;
                const QPointF first = QPointF(
                    page.left() + sel.normalizedPath.first().x() * page.width(),
                    page.top() + sel.normalizedPath.first().y() * page.height());
                path.moveTo(first);
                for (int i = 1; i < sel.normalizedPath.size(); ++i) {
                    const QPointF p = QPointF(
                        page.left() + sel.normalizedPath[i].x() * page.width(),
                        page.top() + sel.normalizedPath[i].y() * page.height());
                    path.lineTo(p);
                }
                if (sel.closed) {
                    path.closeSubpath();
                }
                painter.drawPath(path);
            }
            painter.restore();
        }
    }

    if (m_dragTarget == DragTarget::PanelDraft) {
        const QRectF draftRect(
            page.left() + qMin(m_panelDraftStart.x(), m_panelDraftCurrent.x()) * page.width(),
            page.top() + qMin(m_panelDraftStart.y(), m_panelDraftCurrent.y()) * page.height(),
            qAbs(m_panelDraftCurrent.x() - m_panelDraftStart.x()) * page.width(),
            qAbs(m_panelDraftCurrent.y() - m_panelDraftStart.y()) * page.height());
        QPen draftPen(MangaTheme::PanelFrameSelected, 2);
        draftPen.setStyle(Qt::DashLine);
        painter.setPen(draftPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(draftRect);
    }

    drawTemplateEditBanner(painter);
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

    if (m_session->activeTool() == StudioTool::RectSelect || m_session->activeTool() == StudioTool::Lasso) {
        const QPointF normalizedPoint = normalizedPagePoint(event->position());
        const SelectionMode mode = m_session->activeTool() == StudioTool::RectSelect
            ? SelectionMode::Rect : SelectionMode::Lasso;
        m_session->beginSelection(mode, normalizedPoint);
        event->accept();
        return;
    }

    if (m_session->activeTool() == StudioTool::Fill) {
        const QColor color = m_session->fillConfig().color;
        if (m_session->hasSelection()) {
            m_session->fillSelection(color);
        } else {
            m_session->fillActivePanel(color);
        }
        event->accept();
        return;
    }

    if (isStrokeToolActive()) {
        beginStrokeAt(event->position(), 1.0);
        event->accept();
        return;
    }

    const QRectF page = pageRect();
    if (!page.adjusted(-handleSize(), -handleSize(), handleSize(), handleSize()).contains(event->position())) {
        return;
    }

    const QPointF normalizedPoint = normalizedPagePoint(event->position());

    if (m_session->activeTool() == StudioTool::Select) {
        const ResizeHandle handle = resizeHandleAt(event->position());
        if (handle != ResizeHandle::None) {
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

    if (!page.contains(event->position())) {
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
        const QPointF tailPoint = QPointF(
            page.left() + activeBalloon->tailAnchor.x() * page.width(),
            page.top() + activeBalloon->tailAnchor.y() * page.height());
        const QRectF tailHitRect(
            tailPoint.x() - handleSize(),
            tailPoint.y() - handleSize(),
            handleSize() * 2.0,
            handleSize() * 2.0);
        if (balloonStyleHasTail(activeBalloon->styleName) && tailHitRect.contains(event->position())) {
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
        if (objectIndex >= 0) {
            m_session->captureUndoPoint();
            m_dragTarget = DragTarget::Object;
            m_lastDragPoint = normalizedPoint;
        } else if (balloonIndex >= 0) {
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
    case StudioTool::Balloon:
        if (balloonIndex < 0) {
            m_session->addBalloonToActivePanel(normalizedPoint);
        }
        break;
    case StudioTool::Text:
        if (balloonIndex < 0) {
            m_session->selectPanel(panelIndex);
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
        if (event->buttons() & Qt::LeftButton) {
            const QPointF normalizedPoint = normalizedPagePoint(event->position());
            m_session->updateSelection(normalizedPoint);
            update();
        }
        return;
    }

    if (m_panning) {
        m_panOffset = event->position() - m_panAnchor;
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
    case DragTarget::PanelDraft:
        m_panelDraftCurrent = snapNormalizedPoint(currentNormalized);
        update();
        break;
    case DragTarget::ResizePanel:
        m_session->resizeSelectedPanelTo(resizedRectFromDrag(currentNormalized));
        break;
    case DragTarget::ResizeBalloon:
        m_session->resizeSelectedBalloonTo(resizedRectFromDrag(currentNormalized));
        break;
    case DragTarget::ResizeObject:
        m_session->resizeSelectedObjectTo(resizedRectFromDrag(currentNormalized));
        break;
    case DragTarget::None:
        break;
    }

    m_lastDragPoint = currentNormalized;
}

void PageCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    QWidget::mouseReleaseEvent(event);
    if (event->button() == Qt::MiddleButton && m_panning) {
        m_panning = false;
        event->accept();
        return;
    }
    if (m_session != nullptr && (m_session->activeTool() == StudioTool::RectSelect || m_session->activeTool() == StudioTool::Lasso)) {
        m_session->endSelection();
        event->accept();
        return;
    }
    if (m_dragTarget == DragTarget::Stroke) {
        endStroke();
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
    const int toolIndex = static_cast<int>(m_session->activeTool());
    setCursor(m_cursorManager.cursorForTool(toolIndex));
}

QColor PageCanvas::sampleColorAt(const QPointF &canvasPoint) const
{
    const QRectF page = pageRect();
    if (!page.contains(canvasPoint)) {
        return QColor();
    }
    if (m_session == nullptr) {
        return QColor();
    }
    const int pageIndex = m_session->activePageIndex();
    if (!m_strokeCacheByPage.contains(pageIndex)) {
        return QColor();
    }
    const QImage &cache = m_strokeCacheByPage.value(pageIndex);
    if (cache.isNull()) {
        return QColor();
    }
    const QPointF layout = toLayoutCoords(canvasPoint);
    const int x = static_cast<int>(layout.x() - page.left());
    const int y = static_cast<int>(layout.y() - page.top());
    if (x < 0 || y < 0 || x >= cache.width() || y >= cache.height()) {
        return QColor();
    }
    return cache.pixelColor(x, y);
}
