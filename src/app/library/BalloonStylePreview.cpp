#include "BalloonStylePreview.h"

#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QBrush>
#include <QFont>

namespace {

QPainterPath buildPath(BalloonShape shape, const QRectF &r, qreal corner, qreal tailSize, BalloonTailPosition tailPos)
{
    QPainterPath path;
    const QRectF body = tailPos == BalloonTailPosition::None ? r : r.adjusted(0, 0, 0, -qMax<qreal>(4.0, tailSize * r.height()));

    switch (shape) {
        case BalloonShape::Rect:
            path.addRect(body);
            break;
        case BalloonShape::Oval:
            path.addEllipse(body);
            break;
        case BalloonShape::Rounded:
            path.addRoundedRect(body, corner, corner);
            break;
        case BalloonShape::Caption:
            path.addRect(body);
            break;
        case BalloonShape::Heart: {
            QPainterPath p;
            const qreal w = body.width();
            const qreal h = body.height();
            const QPointF c = body.center();
            QPainterPath left;
            left.addEllipse(QRectF(c.x() - w * 0.5, c.y() - h * 0.35, w * 0.5, h * 0.5));
            QPainterPath right;
            right.addEllipse(QRectF(c.x(), c.y() - h * 0.35, w * 0.5, h * 0.5));
            QPainterPath bottom;
            bottom.addPolygon(QPolygonF({
                QPointF(c.x() - w * 0.5, c.y() - h * 0.10),
                QPointF(c.x() + w * 0.5, c.y() - h * 0.10),
                QPointF(c.x(), body.bottom())
            }));
            p = left.united(right).united(bottom);
            path = p;
            break;
        }
        case BalloonShape::Cloud: {
            QPainterPath p;
            const int lobes = 7;
            const QPointF c = body.center();
            const qreal rx = body.width() * 0.5;
            const qreal ry = body.height() * 0.5;
            for (int i = 0; i < lobes; ++i) {
                const qreal t = static_cast<qreal>(i) / lobes * 2.0 * M_PI;
                const qreal rr = 0.25 + 0.10 * std::sin(t * 3.0);
                const QPointF pos(c.x() + rx * 0.78 * std::cos(t), c.y() + ry * 0.78 * std::sin(t));
                p.addEllipse(QRectF(pos.x() - rx * rr, pos.y() - ry * rr, rx * rr * 2, ry * rr * 2));
            }
            path = p;
            break;
        }
        case BalloonShape::Jagged: {
            QPolygonF poly;
            const int points = 18;
            for (int i = 0; i < points; ++i) {
                const qreal t = static_cast<qreal>(i) / points * 2.0 * M_PI;
                const qreal rr = 0.95 + 0.18 * std::sin(t * 7.0);
                QPointF p;
                p.setX(body.center().x() + body.width() * 0.5 * rr * std::cos(t));
                p.setY(body.center().y() + body.height() * 0.5 * rr * std::sin(t));
                poly << p;
            }
            path.addPolygon(poly);
            path.closeSubpath();
            break;
        }
        case BalloonShape::Spike:
        case BalloonShape::Spiked: {
            QPolygonF poly;
            const int points = 16;
            for (int i = 0; i < points; ++i) {
                const qreal t = static_cast<qreal>(i) / points * 2.0 * M_PI;
                const qreal rr = (i % 2 == 0) ? 0.95 : 0.55;
                QPointF p;
                p.setX(body.center().x() + body.width() * 0.5 * rr * std::cos(t));
                p.setY(body.center().y() + body.height() * 0.5 * rr * std::sin(t));
                poly << p;
            }
            path.addPolygon(poly);
            path.closeSubpath();
            break;
        }
        case BalloonShape::Burst: {
            QPolygonF poly;
            const int points = 20;
            for (int i = 0; i < points; ++i) {
                const qreal t = static_cast<qreal>(i) / points * 2.0 * M_PI;
                const qreal rr = (i % 2 == 0) ? 1.0 : 0.6;
                QPointF p;
                p.setX(body.center().x() + body.width() * 0.5 * rr * std::cos(t));
                p.setY(body.center().y() + body.height() * 0.5 * rr * std::sin(t));
                poly << p;
            }
            path.addPolygon(poly);
            path.closeSubpath();
            break;
        }
        case BalloonShape::Wavy: {
            QPainterPath p;
            const QRectF r2 = body;
            const qreal amp = qMin(r2.width(), r2.height()) * 0.06;
            const int steps = 60;
            QPolygonF poly;
            for (int i = 0; i <= steps; ++i) {
                const qreal t = static_cast<qreal>(i) / steps;
                const qreal x = r2.left() + r2.width() * t;
                const qreal y = r2.top() + (i % 2 == 0 ? 0 : amp);
                poly << QPointF(x, y);
            }
            for (int i = steps; i >= 0; --i) {
                const qreal t = static_cast<qreal>(i) / steps;
                const qreal x = r2.left() + r2.width() * t;
                const qreal y = r2.bottom() - (i % 2 == 0 ? 0 : amp);
                poly << QPointF(x, y);
            }
            p.addPolygon(poly);
            p.closeSubpath();
            path = p;
            break;
        }
        case BalloonShape::Whisper:
            path.addRoundedRect(body, corner, corner);
            break;
    }
    return path;
}

void appendTail(QPainterPath &path, const QRectF &body, BalloonTailPosition pos, qreal tailSize)
{
    if (pos == BalloonTailPosition::None || tailSize <= 0.0) {
        return;
    }
    QPointF a, b, c;
    if (pos == BalloonTailPosition::Auto) {
        pos = BalloonTailPosition::BottomLeft;
    }
    const qreal ts = qMax<qreal>(4.0, tailSize * body.height());
    switch (pos) {
        case BalloonTailPosition::BottomLeft:
            a = body.bottomLeft() + QPointF(body.width() * 0.10, 0);
            b = body.bottomLeft() + QPointF(body.width() * 0.30, 0);
            c = body.bottomLeft() + QPointF(body.width() * 0.05, ts);
            break;
        case BalloonTailPosition::BottomRight:
            a = body.bottomRight() + QPointF(-body.width() * 0.10, 0);
            b = body.bottomRight() + QPointF(-body.width() * 0.30, 0);
            c = body.bottomRight() + QPointF(-body.width() * 0.05, ts);
            break;
        case BalloonTailPosition::TopLeft:
            a = body.topLeft() + QPointF(body.width() * 0.10, 0);
            b = body.topLeft() + QPointF(body.width() * 0.30, 0);
            c = body.topLeft() + QPointF(body.width() * 0.05, -ts);
            break;
        case BalloonTailPosition::TopRight:
            a = body.topRight() + QPointF(-body.width() * 0.10, 0);
            b = body.topRight() + QPointF(-body.width() * 0.30, 0);
            c = body.topRight() + QPointF(-body.width() * 0.05, -ts);
            break;
        case BalloonTailPosition::Bottom:
            a = body.bottomLeft() + QPointF(body.width() * 0.40, 0);
            b = body.bottomLeft() + QPointF(body.width() * 0.60, 0);
            c = QPointF(body.center().x(), body.bottom() + ts);
            break;
        case BalloonTailPosition::Top:
            a = body.topLeft() + QPointF(body.width() * 0.40, 0);
            b = body.topLeft() + QPointF(body.width() * 0.60, 0);
            c = QPointF(body.center().x(), body.top() - ts);
            break;
        case BalloonTailPosition::Left:
            a = body.topLeft() + QPointF(0, body.height() * 0.30);
            b = body.topLeft() + QPointF(0, body.height() * 0.50);
            c = QPointF(body.left() - ts, body.center().y());
            break;
        case BalloonTailPosition::Right:
            a = body.topRight() + QPointF(0, body.height() * 0.30);
            b = body.topRight() + QPointF(0, body.height() * 0.50);
            c = QPointF(body.right() + ts, body.center().y());
            break;
        default:
            return;
    }
    path.moveTo(a);
    path.lineTo(c);
    path.lineTo(b);
    path.closeSubpath();
}

} // namespace

BalloonStylePreview::BalloonStylePreview(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(140, 100);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setAutoFillBackground(false);
}

void BalloonStylePreview::setStyle(const BalloonStyle &style)
{
    m_style = style;
    update();
}

void BalloonStylePreview::setSelected(bool selected)
{
    m_selected = selected;
    update();
}

void BalloonStylePreview::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF bg(QPointF(0, 0), size());
    p.fillRect(bg, QColor("#fcfbf7"));
    p.setPen(QPen(QColor("#191716"), 1));
    p.drawRect(bg.adjusted(0.5, 0.5, -0.5, -0.5));

    if (m_selected) {
        QPen selPen(QColor("#dc3d34"), 3);
        p.setPen(selPen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(bg.adjusted(2, 2, -2, -2));
    }

    const QRectF body = bg.adjusted(14, 18, -14, -22);
    QPainterPath path = buildPath(m_style.shape, body, m_style.cornerRadius * 30.0, m_style.tailSize, m_style.tailPosition);
    appendTail(path, body, m_style.tailPosition, m_style.tailSize);

    QColor fill(m_style.fillColor);
    QColor border(m_style.borderColor);
    if (m_style.shape == BalloonShape::Caption && fill == QColor("white")) {
        fill = QColor("#1a1410");
        border = QColor("#1a1410");
    }

    p.setPen(QPen(border, qMax<qreal>(1.0, m_style.borderWidth * 1000.0), m_style.dashed ? Qt::DashLine : Qt::SolidLine));
    p.setBrush(QBrush(fill));
    p.drawPath(path);

    QFont f = p.font();
    f.setPointSize(qMax(7, qMin(10, static_cast<int>(body.height() * 0.30))));
    p.setFont(f);
    p.setPen(QColor("#1d1a16"));
    if (m_style.shape == BalloonShape::Caption && fill == QColor("#1a1410")) {
        p.setPen(QColor("#fbf6ec"));
    }
    p.drawText(bg.adjusted(6, 2, -6, -4), Qt::AlignTop | Qt::AlignHCenter | Qt::TextWordWrap, m_style.name);
}
