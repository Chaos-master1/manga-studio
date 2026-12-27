#include "ScreentonePreview.h"

#include <QPainter>
#include <QPainterPath>
#include <QFont>
#include <QColor>
#include <QRandomGenerator>
#include <cmath>

namespace {

void paintPattern(QPainter &p, const QRectF &r, ScreentonePattern pattern, qreal density, qreal angleDeg, qreal scale, const QColor &color)
{
    if (r.width() < 1.0 || r.height() < 1.0) {
        return;
    }
    const int rw = qMax(1, static_cast<int>(r.width()));
    const int rh = qMax(1, static_cast<int>(r.height()));
    const int cellPx = qMax(8, static_cast<int>(20 * scale));
    const qreal diagPad = (std::abs(angleDeg) > 0.1) ? (std::hypot(r.width(), r.height()) * 0.5) : 0.0;
    const QRectF pr = r.adjusted(-diagPad, -diagPad, diagPad, diagPad);
    QRandomGenerator detRng(0xC0FFEEu);
    p.save();
    p.setClipRect(r);
    p.translate(r.center());
    p.rotate(angleDeg);
    p.translate(-r.center());
    p.setPen(Qt::NoPen);
    p.setBrush(QBrush(color));

    const qreal alpha = qBound(0.05, density, 1.0);
    QColor dot = color;
    dot.setAlphaF(alpha);

    switch (pattern) {
        case ScreentonePattern::Dots: {
            for (int y = static_cast<int>(pr.top()) - cellPx; y < pr.bottom() + cellPx; y += cellPx) {
                for (int x = static_cast<int>(pr.left()) - cellPx; x < pr.right() + cellPx; x += cellPx) {
                    const qreal radius = cellPx * 0.35 * density;
                    p.setBrush(dot);
                    p.drawEllipse(QPointF(x, y), radius, radius);
                }
            }
            break;
        }
        case ScreentonePattern::Hatch: {
            p.setPen(QPen(dot, qMax(1.0, cellPx * 0.20)));
            const int spacing = qMax(3, static_cast<int>(cellPx * 0.6 * (1.0 - density * 0.5 + 0.5)));
            for (int y = static_cast<int>(pr.top()) - cellPx; y < pr.bottom() + cellPx; y += spacing) {
                p.drawLine(QPointF(pr.left() - cellPx, y), QPointF(pr.right() + cellPx, y));
            }
            break;
        }
        case ScreentonePattern::CrossHatch: {
            p.setPen(QPen(dot, qMax(1.0, cellPx * 0.20)));
            const int spacing = qMax(3, static_cast<int>(cellPx * 0.6 * (1.0 - density * 0.5 + 0.5)));
            for (int y = static_cast<int>(pr.top()) - cellPx; y < pr.bottom() + cellPx; y += spacing) {
                p.drawLine(QPointF(pr.left() - cellPx, y), QPointF(pr.right() + cellPx, y));
            }
            for (int x = static_cast<int>(pr.left()) - cellPx; x < pr.right() + cellPx; x += spacing) {
                p.drawLine(QPointF(x, pr.top() - cellPx), QPointF(x, pr.bottom() + cellPx));
            }
            break;
        }
        case ScreentonePattern::Noise: {
            const int n = static_cast<int>(r.width() * r.height() * density * 0.04);
            p.setBrush(dot);
            for (int i = 0; i < n; ++i) {
                const qreal x = r.left() + detRng.bounded(rw);
                const qreal y = r.top() + detRng.bounded(rh);
                p.drawEllipse(QPointF(x, y), 0.6, 0.6);
            }
            break;
        }
        case ScreentonePattern::Lines: {
            p.setPen(QPen(dot, qMax(1.0, cellPx * 0.18)));
            const int spacing = qMax(2, static_cast<int>(cellPx * 0.4));
            for (int y = static_cast<int>(r.top()) - cellPx; y < r.bottom() + cellPx; y += spacing) {
                p.drawLine(QPointF(r.left() - cellPx, y), QPointF(r.right() + cellPx, y));
            }
            break;
        }
        case ScreentonePattern::Bricks: {
            p.setBrush(dot);
            p.setPen(Qt::NoPen);
            const int w = cellPx * 2;
            const int h = cellPx;
            for (int y = static_cast<int>(r.top()) - h; y < r.bottom() + h; y += h) {
                const int row = (y / h);
                const int xOffset = (row % 2 == 0) ? 0 : w / 2;
                for (int x = static_cast<int>(r.left()) - w + xOffset; x < r.right() + w; x += w) {
                    p.drawRect(QRectF(x, y, w * (0.85 - 0.3 * density), h * (0.85 - 0.3 * density)));
                }
            }
            break;
        }
        case ScreentonePattern::Stars: {
            p.setBrush(dot);
            p.setPen(Qt::NoPen);
            const int spacing = cellPx * 2;
            for (int y = static_cast<int>(r.top()) - spacing; y < r.bottom() + spacing; y += spacing) {
                for (int x = static_cast<int>(r.left()) - spacing; x < r.right() + spacing; x += spacing) {
                    const qreal radius = cellPx * 0.25 * (0.5 + density);
                    QPolygonF star;
                    for (int i = 0; i < 5; ++i) {
                        const qreal t = i / 5.0 * 2.0 * M_PI - M_PI / 2.0;
                        star << QPointF(x + radius * std::cos(t), y + radius * std::sin(t));
                    }
                    p.drawPolygon(star);
                }
            }
            break;
        }
        case ScreentonePattern::Gradient: {
            QLinearGradient grad(r.topLeft(), r.bottomLeft());
            QColor transparent = color;
            transparent.setAlphaF(0.0);
            grad.setColorAt(0.0, dot);
            grad.setColorAt(1.0, transparent);
            p.fillRect(r, QBrush(grad));
            break;
        }
        case ScreentonePattern::Mesh: {
            p.setPen(QPen(dot, qMax(1.0, cellPx * 0.10)));
            const int spacing = cellPx;
            for (int y = static_cast<int>(r.top()) - spacing; y < r.bottom() + spacing; y += spacing) {
                p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            }
            for (int x = static_cast<int>(r.left()) - spacing; x < r.right() + spacing; x += spacing) {
                p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            }
            break;
        }
        case ScreentonePattern::Wave: {
            p.setPen(QPen(dot, qMax(1.0, cellPx * 0.20)));
            const int spacing = cellPx;
            for (int y = static_cast<int>(r.top()) - spacing; y < r.bottom() + spacing; y += spacing) {
                QPainterPath path;
                path.moveTo(r.left() - cellPx, y);
                for (int x = 0; x <= r.width() + 2 * cellPx; x += 4) {
                    path.lineTo(r.left() - cellPx + x, y + 4.0 * std::sin(x * 0.05));
                }
                p.drawPath(path);
            }
            break;
        }
        case ScreentonePattern::Lizard: {
            p.setPen(QPen(dot, qMax(1.0, cellPx * 0.12)));
            const int spacing = cellPx / 2;
            for (int y = static_cast<int>(r.top()) - spacing; y < r.bottom() + spacing; y += spacing) {
                for (int x = static_cast<int>(r.left()) - spacing; x < r.right() + spacing; x += spacing) {
                    p.drawLine(QPointF(x, y), QPointF(x + spacing * 0.5, y + spacing));
                }
            }
            break;
        }
        case ScreentonePattern::Stipple: {
            p.setBrush(dot);
            const int n = static_cast<int>(r.width() * r.height() * density * 0.01);
            for (int i = 0; i < n; ++i) {
                const qreal x = r.left() + detRng.bounded(rw);
                const qreal y = r.top() + detRng.bounded(rh);
                p.drawEllipse(QPointF(x, y), 0.8, 0.8);
            }
            break;
        }
        case ScreentonePattern::Zip: {
            p.setPen(QPen(dot, qMax(1.0, cellPx * 0.20)));
            for (int y = static_cast<int>(r.top()) - cellPx; y < r.bottom() + cellPx; y += cellPx) {
                p.drawLine(QPointF(r.left() - cellPx, y + cellPx * 0.3),
                           QPointF(r.right() + cellPx, y + cellPx * 0.7));
                p.drawLine(QPointF(r.left() - cellPx, y + cellPx * 0.7),
                           QPointF(r.right() + cellPx, y + cellPx * 0.3));
            }
            break;
        }
        case ScreentonePattern::Sunburst: {
            p.setPen(QPen(dot, qMax(1.0, cellPx * 0.10)));
            const QPointF c = r.center();
            const qreal radius = qMax(r.width(), r.height());
            const int rays = 16 + static_cast<int>(density * 16);
            for (int i = 0; i < rays; ++i) {
                const qreal t = i / static_cast<qreal>(rays) * 2.0 * M_PI;
                p.drawLine(c, QPointF(c.x() + radius * std::cos(t), c.y() + radius * std::sin(t)));
            }
            break;
        }
        case ScreentonePattern::Sponge: {
            p.setBrush(dot);
            p.setPen(Qt::NoPen);
            const int n = static_cast<int>(r.width() * r.height() * density * 0.005);
            for (int i = 0; i < n; ++i) {
                const qreal x = r.left() + detRng.bounded(rw);
                const qreal y = r.top() + detRng.bounded(rh);
                const qreal sz = 2.0 + detRng.bounded(6) * density;
                p.drawEllipse(QPointF(x, y), sz, sz);
            }
            break;
        }
    }
    p.restore();
}

} // namespace

ScreentonePreview::ScreentonePreview(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(140, 100);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setAutoFillBackground(false);
}

void ScreentonePreview::setStyle(const ScreentoneStyle &style)
{
    m_style = style;
    update();
}

void ScreentonePreview::setSelected(bool selected)
{
    m_selected = selected;
    update();
}

void ScreentonePreview::paintEvent(QPaintEvent *event)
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

    const QRectF body = bg.adjusted(4.0, 4.0, -4.0, -24.0);
    paintPattern(p, body, m_style.pattern, m_style.density, m_style.angle, m_style.scale, QColor(m_style.color));

    /* Crisp dark Obsidian footer bar so every screentone label is 100% legible over dense/dark patterns */
    const QRectF footer(1.0, bg.height() - 23.0, bg.width() - 2.0, 22.0);
    p.fillRect(footer, QColor(QStringLiteral("#181c24")));
    p.setPen(QPen(QColor(QStringLiteral("#2a3242")), 1.0));
    p.drawLine(footer.topLeft(), footer.topRight());

    QFont f = p.font();
    f.setPointSize(8);
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor(QStringLiteral("#eef1f6")));
    const QString label = QFontMetrics(f).elidedText(m_style.name, Qt::ElideRight, qRound(footer.width()) - 10);
    p.drawText(footer.adjusted(5.0, 0.0, -5.0, 0.0), Qt::AlignCenter, label);
}
