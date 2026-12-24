#include "CastPreview.h"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

CastPreview::CastPreview(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(140, 100);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
}

void CastPreview::setEntry(const CastLibraryEntry &entry)
{
    m_entry = entry;
    update();
}

void CastPreview::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRect r = rect();
    QLinearGradient bgGrad(0.0, 0.0, 0.0, r.height());
    bgGrad.setColorAt(0.0, QColor(QStringLiteral("#1d2330")));
    bgGrad.setColorAt(1.0, QColor(QStringLiteral("#10131a")));
    p.fillRect(r, bgGrad);

    /* Subtle manga screentone corner accent */
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(220, 61, 52, 42));
    for (int gy = 10; gy < r.height() - 36; gy += 9) {
        for (int gx = r.width() - 48; gx < r.width() - 8; gx += 9) {
            p.drawEllipse(QPointF(gx, gy), 1.6, 1.6);
        }
    }

    /* Stylized Obsidian-Crimson anime bust portrait (CastCard owns footer caption) */
    const qreal cx = r.width() * 0.5;
    const qreal portraitBottom = r.height() - 4.0;
    const qreal headCy = r.height() * 0.37;
    const qreal headRx = qMin(22.0, r.width() * 0.16);
    const qreal headRy = qMin(25.0, r.height() * 0.25);

    QPainterPath shoulders;
    shoulders.moveTo(cx - headRx * 2.0, portraitBottom);
    shoulders.quadTo(cx - headRx * 1.45, portraitBottom - headRy * 1.15, cx - headRx * 0.45, headCy + headRy * 0.78);
    shoulders.lineTo(cx + headRx * 0.45, headCy + headRy * 0.78);
    shoulders.quadTo(cx + headRx * 1.45, portraitBottom - headRy * 1.15, cx + headRx * 2.0, portraitBottom);
    shoulders.closeSubpath();

    p.setBrush(QColor(QStringLiteral("#2a3244")));
    p.setPen(QPen(QColor(QStringLiteral("#dc3d34")), 1.7));
    p.drawPath(shoulders);

    p.setBrush(QColor(QStringLiteral("#343e54")));
    p.setPen(QPen(QColor(QStringLiteral("#f06a62")), 1.6));
    p.drawEllipse(QPointF(cx, headCy), headRx, headRy);

    /* Subtle rim light arc on cheek/hair */
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(238, 241, 246, 175), 1.4));
    p.drawArc(QRectF(cx - headRx * 0.85, headCy - headRy * 0.85, headRx * 1.7, headRy * 1.7), 35 * 16, 85 * 16);

    /* Outer card frame (NoBrush so portrait stays crisp and visible!) */
    p.setPen(QPen(QColor(QStringLiteral("#2e3648")), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(0, 0, width() - 1, height() - 1);
}
