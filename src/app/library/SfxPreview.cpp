#include "SfxPreview.h"

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QColor>
#include <cmath>

SfxPreview::SfxPreview(QWidget *parent) : QWidget(parent) {
    setMinimumSize(120, 72);
    setAutoFillBackground(false);
}

void SfxPreview::setStyle(const SfxStyle &style) {
    m_style = style;
    update();
}

static QPolygonF starPolygon(qreal cx, qreal cy, qreal rOuter, qreal rInner, int points) {
    QPolygonF poly;
    for (int i = 0; i < points * 2; ++i) {
        const qreal r = (i % 2 == 0) ? rOuter : rInner;
        const qreal a = (M_PI / points) * i - M_PI / 2.0;
        poly << QPointF(cx + r * std::cos(a), cy + r * std::sin(a));
    }
    return poly;
}

void SfxPreview::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRect r = rect();
    p.fillRect(r, QColor(QStringLiteral("#fcfbf7")));
    p.setPen(QPen(QColor(QStringLiteral("#c9d0dc")), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(r.adjusted(0, 0, -1, -1));

    const QColor primary(m_style.primaryColor);
    const QColor accent(m_style.accentColor);

    const qreal cx = r.center().x();
    const qreal cy = r.center().y();
    const qreal baseR = std::min(r.width(), r.height()) * 0.40 * m_style.scale;

    p.translate(cx, cy);
    p.rotate(m_style.rotation);

    switch (m_style.shape) {
    case SfxShape::ImpactBurst: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.5));
        p.drawPolygon(starPolygon(0, 0, baseR, baseR * 0.55, 14));
        break;
    }
    case SfxShape::Slash: {
        QPainterPath path;
        path.moveTo(-baseR, baseR * 0.7);
        path.quadTo(0, -baseR * 0.5, baseR, -baseR * 0.9);
        path.quadTo(0, baseR * 0.9, -baseR, baseR * 0.7);
        path.closeSubpath();
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.5));
        p.drawPath(path);
        for (int i = 0; i < 3; ++i) {
            p.drawLine(QPointF(-baseR * 0.6 + i * baseR * 0.4, baseR * 0.95),
                       QPointF(-baseR * 0.4 + i * baseR * 0.4, baseR * 0.3));
        }
        break;
    }
    case SfxShape::Boom: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.5));
        QPainterPath cloud;
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * (M_PI * 2.0 / 8.0);
            const qreal rr = baseR * (0.9 + 0.1 * std::sin(i * 2.3));
            cloud.addEllipse(QPointF(rr * std::cos(a), rr * std::sin(a)), baseR * 0.45, baseR * 0.45);
        }
        p.drawPath(cloud);
        p.setPen(QPen(accent, 2.0));
        p.setBrush(Qt::NoBrush);
        const QString txt = "BOOM";
        QFont f = p.font();
        f.setBold(true);
        f.setPointSize(static_cast<int>(baseR * 0.45));
        p.setFont(f);
        p.drawText(QRectF(-baseR, -baseR * 0.5, baseR * 2, baseR), Qt::AlignCenter, txt);
        break;
    }
    case SfxShape::Sparkle: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.0));
        const qreal inner = baseR * 0.25;
        p.drawPolygon(starPolygon(0, 0, baseR, inner, 4));
        p.drawPolygon(starPolygon(-baseR * 0.7, -baseR * 0.6, baseR * 0.45, inner * 0.6, 4));
        p.drawPolygon(starPolygon(baseR * 0.7, baseR * 0.6, baseR * 0.45, inner * 0.6, 4));
        break;
    }
    case SfxShape::Freeze: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.5));
        for (int i = 0; i < 6; ++i) {
            const qreal a = i * (M_PI * 2.0 / 6.0);
            p.drawLine(QPointF(0, 0), QPointF(baseR * std::cos(a), baseR * std::sin(a)));
        }
        p.setBrush(Qt::white);
        p.setPen(QPen(accent, 1.5));
        p.drawEllipse(QPointF(0, 0), baseR * 0.4, baseR * 0.4);
        break;
    }
    case SfxShape::Electric: {
        p.setBrush(Qt::NoBrush);
        QPen pen(primary, 2.5);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        QPainterPath path;
        path.moveTo(-baseR, -baseR * 0.6);
        path.lineTo(-baseR * 0.3, baseR * 0.1);
        path.lineTo(-baseR * 0.5, baseR * 0.5);
        path.lineTo(baseR * 0.4, -baseR * 0.4);
        path.lineTo(baseR * 0.1, -baseR * 0.7);
        path.lineTo(baseR, -baseR * 0.2);
        p.drawPath(path);
        break;
    }
    case SfxShape::Star: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.5));
        p.drawPolygon(starPolygon(0, 0, baseR, baseR * 0.45, 5));
        break;
    }
    case SfxShape::Flame: {
        QPainterPath path;
        path.moveTo(0, -baseR);
        path.quadTo(baseR * 0.7, -baseR * 0.3, baseR * 0.5, baseR * 0.4);
        path.quadTo(baseR * 0.2, baseR * 0.95, 0, baseR);
        path.quadTo(-baseR * 0.2, baseR * 0.95, -baseR * 0.5, baseR * 0.4);
        path.quadTo(-baseR * 0.7, -baseR * 0.3, 0, -baseR);
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.5));
        p.drawPath(path);
        break;
    }
    case SfxShape::Punch: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.5));
        QPainterPath cloud;
        for (int i = 0; i < 6; ++i) {
            const qreal a = i * (M_PI * 2.0 / 6.0);
            const qreal rr = baseR * 0.8;
            cloud.addEllipse(QPointF(rr * std::cos(a), rr * std::sin(a)), baseR * 0.35, baseR * 0.35);
        }
        p.drawPath(cloud);
        p.setBrush(accent);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0, 0), baseR * 0.25, baseR * 0.25);
        break;
    }
    case SfxShape::Shockwave: {
        p.setBrush(Qt::NoBrush);
        QPen pen(accent, 2.0);
        p.setPen(pen);
        p.drawEllipse(QPointF(0, 0), baseR * 0.9, baseR * 0.9);
        p.setPen(QPen(primary, 1.5));
        p.drawEllipse(QPointF(0, 0), baseR * 0.6, baseR * 0.6);
        p.setBrush(primary);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0, 0), baseR * 0.15, baseR * 0.15);
        break;
    }
    }
}
