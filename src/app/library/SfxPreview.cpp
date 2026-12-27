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

    QString comicText;
    QColor textFill(QStringLiteral("#141210"));

    switch (m_style.shape) {
    case SfxShape::ImpactBurst: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.8));
        p.drawPolygon(starPolygon(0, 0, baseR * 1.12, baseR * 0.56, 14));
        comicText = QStringLiteral("DON!!");
        break;
    }
    case SfxShape::Slash: {
        QPainterPath path;
        path.moveTo(-baseR * 1.25, baseR * 0.65);
        path.quadTo(-baseR * 0.1, -baseR * 0.55, baseR * 1.25, -baseR * 0.72);
        path.quadTo(0, baseR * 0.42, -baseR * 1.25, baseR * 0.65);
        path.closeSubpath();
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.7));
        p.drawPath(path);
        comicText = QStringLiteral("SLASH!!");
        break;
    }
    case SfxShape::Boom: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.7));
        QPainterPath cloud;
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * (M_PI * 2.0 / 8.0);
            const qreal rr = baseR * (0.85 + 0.1 * std::sin(i * 2.3));
            cloud.addEllipse(QPointF(rr * std::cos(a), rr * std::sin(a)), baseR * 0.45, baseR * 0.45);
        }
        p.drawPath(cloud);
        comicText = QStringLiteral("BOOM!!");
        textFill = QColor(QStringLiteral("#b91c1c"));
        break;
    }
    case SfxShape::Sparkle: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.2));
        const qreal inner = baseR * 0.25;
        p.drawPolygon(starPolygon(0, 0, baseR, inner, 4));
        p.drawPolygon(starPolygon(-baseR * 0.85, -baseR * 0.55, baseR * 0.42, inner * 0.55, 4));
        p.drawPolygon(starPolygon(baseR * 0.85, baseR * 0.52, baseR * 0.38, inner * 0.55, 4));
        comicText = QStringLiteral("KIRA!");
        break;
    }
    case SfxShape::Freeze: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.8));
        for (int i = 0; i < 6; ++i) {
            const qreal a = i * (M_PI * 2.0 / 6.0);
            p.drawLine(QPointF(0, 0), QPointF(baseR * 1.15 * std::cos(a), baseR * 1.15 * std::sin(a)));
        }
        p.setBrush(QColor(QStringLiteral("#e0f2fe")));
        p.setPen(QPen(accent, 1.6));
        p.drawEllipse(QPointF(0, 0), baseR * 0.42, baseR * 0.42);
        comicText = QStringLiteral("FREEZE!");
        textFill = QColor(QStringLiteral("#0369a1"));
        break;
    }
    case SfxShape::Electric: {
        p.setBrush(Qt::NoBrush);
        QPen pen(accent, 5.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        QPainterPath path;
        path.moveTo(-baseR * 1.2, -baseR * 0.52);
        path.lineTo(-baseR * 0.3, baseR * 0.10);
        path.lineTo(-baseR * 0.55, baseR * 0.55);
        path.lineTo(baseR * 0.42, -baseR * 0.45);
        path.lineTo(baseR * 0.15, -baseR * 0.72);
        path.lineTo(baseR * 1.2, -baseR * 0.18);
        p.setPen(pen);
        p.drawPath(path);
        p.setPen(QPen(primary, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        comicText = QStringLiteral("ZAP!!");
        textFill = QColor(QStringLiteral("#0f766e"));
        break;
    }
    case SfxShape::Star: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.7));
        p.drawPolygon(starPolygon(0, 0, baseR * 1.08, baseR * 0.48, 5));
        comicText = QStringLiteral("POW!!");
        break;
    }
    case SfxShape::Flame: {
        QPainterPath path;
        path.moveTo(0, -baseR * 1.05);
        path.quadTo(baseR * 0.78, -baseR * 0.32, baseR * 0.58, baseR * 0.42);
        path.quadTo(baseR * 0.25, baseR * 0.95, 0, baseR * 0.95);
        path.quadTo(-baseR * 0.25, baseR * 0.95, -baseR * 0.58, baseR * 0.42);
        path.quadTo(-baseR * 0.78, -baseR * 0.32, 0, -baseR * 1.05);
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.7));
        p.drawPath(path);
        comicText = QStringLiteral("FLARE!");
        textFill = QColor(QStringLiteral("#9a3412"));
        break;
    }
    case SfxShape::Punch: {
        p.setBrush(primary);
        p.setPen(QPen(accent, 1.7));
        QPainterPath cloud;
        for (int i = 0; i < 6; ++i) {
            const qreal a = i * (M_PI * 2.0 / 6.0);
            const qreal rr = baseR * 0.80;
            cloud.addEllipse(QPointF(rr * std::cos(a), rr * std::sin(a)), baseR * 0.36, baseR * 0.36);
        }
        p.drawPath(cloud);
        comicText = QStringLiteral("WHAM!!");
        break;
    }
    case SfxShape::Shockwave: {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(accent, 2.4));
        p.drawEllipse(QPointF(0, 0), baseR * 0.98, baseR * 0.98);
        p.setPen(QPen(primary, 1.8));
        p.drawEllipse(QPointF(0, 0), baseR * 0.66, baseR * 0.66);
        p.setBrush(primary);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0, 0), baseR * 0.18, baseR * 0.18);
        comicText = QStringLiteral("CRACK!");
        break;
    }
    }

    if (!comicText.isEmpty()) {
        QFont f(QStringLiteral("Impact"));
        f.setBold(true);
        f.setItalic(true);
        f.setPointSize(qMax(9, qRound(baseR * 0.42)));
        QPainterPath txtPath;
        QFontMetricsF fm(f);
        const QRectF tb = fm.boundingRect(comicText);
        txtPath.addText(-tb.center().x(), -tb.center().y() + fm.ascent() * 0.15, f, comicText);
        p.rotate(-6.0);
        p.setPen(QPen(Qt::white, 3.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(txtPath);
        p.setPen(QPen(QColor(QStringLiteral("#141210")), 0.8));
        p.setBrush(textFill);
        p.drawPath(txtPath);
    }
}
