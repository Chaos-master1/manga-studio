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

    /* Per-role distinct stylized anime bust portrait (hair silhouette, eyes, collar/scarf & palette) */
    const QString key = (m_entry.id + QLatin1Char(' ') + m_entry.name + QLatin1Char(' ') + m_entry.category).toLower();
    QColor accent("#dc3d34");
    QColor hairCol("#242c44");
    QColor eyeCol("#e05050");
    QColor outfitCol("#283044");
    int variant = 0; // 0=hero spiky, 1=rival swept, 2=mentor ponytail, 3=villain high-collar, 4=comic round, 5=narrator emblem
    if (key.contains(QLatin1String("rival"))) {
        variant = 1; accent = QColor("#38bdf8"); hairCol = QColor("#b0b8d4"); eyeCol = QColor("#22c55e"); outfitCol = QColor("#1f2432");
    } else if (key.contains(QLatin1String("mentor"))) {
        variant = 2; accent = QColor("#d4a84f"); hairCol = QColor("#1e2028"); eyeCol = QColor("#6ea8c8"); outfitCol = QColor("#2c3844");
    } else if (key.contains(QLatin1String("villain")) || key.contains(QLatin1String("oathbreaker"))) {
        variant = 3; accent = QColor("#a855f7"); hairCol = QColor("#2d1f36"); eyeCol = QColor("#d946ef"); outfitCol = QColor("#1a1522");
    } else if (key.contains(QLatin1String("comic")) || key.contains(QLatin1String("side"))) {
        variant = 4; accent = QColor("#f59e0b"); hairCol = QColor("#7c443e"); eyeCol = QColor("#f59e0b"); outfitCol = QColor("#303e5c");
    } else if (key.contains(QLatin1String("narrator")) || key.contains(QLatin1String("caption"))) {
        variant = 5; accent = QColor("#94a3b8"); hairCol = QColor("#334155"); eyeCol = QColor("#cbd5e1"); outfitCol = QColor("#1e293b");
    }

    const qreal cx = r.width() * 0.5;
    const qreal portraitBottom = r.height() - 2.0;
    const qreal headCy = r.height() * 0.42;
    const qreal headRx = qMin(22.0, r.width() * 0.16);
    const qreal headRy = qMin(25.0, r.height() * 0.24);

    if (variant == 5) {
        /* Narrator: crisp stylized feather-quill & open book emblem inside glowing crest */
        p.setBrush(QColor(accent.red(), accent.green(), accent.blue(), 26));
        p.setPen(QPen(accent, 1.8));
        p.drawEllipse(QPointF(cx, r.height() * 0.50), headRx * 1.45, headRx * 1.45);
        QPainterPath quill;
        quill.moveTo(cx - 14, r.height() * 0.68);
        quill.cubicTo(cx - 8, r.height() * 0.34, cx + 10, r.height() * 0.22, cx + 16, r.height() * 0.24);
        quill.cubicTo(cx + 12, r.height() * 0.42, cx + 2, r.height() * 0.54, cx - 10, r.height() * 0.62);
        quill.closeSubpath();
        p.setBrush(QColor("#e2e8f0"));
        p.setPen(QPen(accent, 1.4));
        p.drawPath(quill);
        p.drawLine(QPointF(cx - 16, r.height() * 0.72), QPointF(cx + 14, r.height() * 0.30));
    } else {
        /* Shoulders / Outfit */
        QPainterPath shoulders;
        shoulders.moveTo(cx - headRx * 2.05, portraitBottom);
        shoulders.quadTo(cx - headRx * 1.50, portraitBottom - headRy * 1.25, cx - headRx * 0.46, headCy + headRy * 0.78);
        shoulders.lineTo(cx + headRx * 0.46, headCy + headRy * 0.78);
        shoulders.quadTo(cx + headRx * 1.50, portraitBottom - headRy * 1.25, cx + headRx * 2.05, portraitBottom);
        shoulders.closeSubpath();
        p.setBrush(outfitCol);
        p.setPen(QPen(accent, 1.7));
        p.drawPath(shoulders);

        /* Distinct collar / scarf / cape detail */
        if (variant == 0) {
            p.setBrush(accent);
            p.setPen(QPen(accent.darker(145), 1.0));
            p.drawRoundedRect(QRectF(cx - headRx * 0.72, headCy + headRy * 0.68, headRx * 1.44, 12.0), 4.0, 4.0);
        } else if (variant == 3) {
            QPainterPath collar;
            collar.moveTo(cx - headRx * 1.15, headCy + headRy * 0.28);
            collar.lineTo(cx - headRx * 0.42, headCy + headRy * 0.92);
            collar.lineTo(cx + headRx * 0.42, headCy + headRy * 0.92);
            collar.lineTo(cx + headRx * 1.15, headCy + headRy * 0.28);
            collar.lineTo(cx + headRx * 1.35, portraitBottom);
            collar.lineTo(cx - headRx * 1.35, portraitBottom);
            collar.closeSubpath();
            p.setBrush(QColor("#14101a"));
            p.setPen(QPen(accent, 1.5));
            p.drawPath(collar);
        } else if (variant == 2) {
            /* Ponytail silhouette behind shoulder */
            QPainterPath tail;
            tail.moveTo(cx + headRx * 0.55, headCy - headRy * 0.65);
            tail.quadTo(cx + headRx * 1.45, headCy - headRy * 0.2, cx + headRx * 1.28, headCy + headRy * 1.18);
            tail.quadTo(cx + headRx * 0.85, headCy + headRy * 0.45, cx + headRx * 0.45, headCy - headRy * 0.35);
            tail.closeSubpath();
            p.setBrush(hairCol);
            p.setPen(QPen(accent.lighter(120), 1.0));
            p.drawPath(tail);
        }

        /* Back hair volume silhouette */
        QPainterPath backHair;
        backHair.addEllipse(QPointF(cx, headCy - 3.0), headRx * 1.24, headRy * 1.18);
        p.setBrush(hairCol);
        p.setPen(Qt::NoPen);
        p.drawPath(backHair);

        /* Sculpted anime face contour */
        QPainterPath face;
        face.moveTo(cx - headRx * 0.88, headCy - headRy * 0.20);
        face.cubicTo(cx - headRx * 0.92, headCy - headRy * 0.95, cx + headRx * 0.92, headCy - headRy * 0.95, cx + headRx * 0.88, headCy - headRy * 0.20);
        face.cubicTo(cx + headRx * 0.80, headCy + headRy * 0.58, cx + headRx * 0.24, headCy + headRy * 0.98, cx, headCy + headRy * 1.02);
        face.cubicTo(cx - headRx * 0.24, headCy + headRy * 0.98, cx - headRx * 0.80, headCy + headRy * 0.58, cx - headRx * 0.88, headCy - headRy * 0.20);
        face.closeSubpath();
        p.setBrush(QColor("#fae4d8"));
        p.setPen(QPen(QColor("#2c2426"), 1.2));
        p.drawPath(face);

        /* Expressive anime eyes */
        p.setPen(Qt::NoPen);
        for (int s : {-1, 1}) {
            const qreal ex = cx + s * headRx * 0.38;
            const qreal ey = headCy + headRy * 0.08;
            p.setBrush(eyeCol);
            p.drawEllipse(QPointF(ex, ey), 3.4, 4.0);
            p.setBrush(QColor("#1a1622"));
            p.drawRect(QRectF(ex - 4.4, ey - 4.8, 8.8, 2.2));
            p.setBrush(Qt::white);
            p.drawEllipse(QPointF(ex - 1.2, ey - 1.4), 1.3, 1.3);
        }

        /* Distinct hair bangs silhouette */
        QPainterPath bangs;
        bangs.moveTo(cx - headRx * 1.15, headCy + 2.0);
        if (variant == 0) {
            bangs.lineTo(cx - headRx * 1.38, headCy - headRy * 0.55);
            bangs.lineTo(cx - headRx * 0.65, headCy - headRy * 0.92);
            bangs.lineTo(cx, headCy - headRy * 1.36);
            bangs.lineTo(cx + headRx * 0.65, headCy - headRy * 0.95);
            bangs.lineTo(cx + headRx * 1.38, headCy - headRy * 0.52);
            bangs.lineTo(cx + headRx * 1.12, headCy + 2.0);
            bangs.lineTo(cx + headRx * 0.52, headCy - headRy * 0.25);
            bangs.lineTo(cx, headCy - headRy * 0.05);
            bangs.lineTo(cx - headRx * 0.52, headCy - headRy * 0.25);
        } else if (variant == 1) {
            bangs.quadTo(cx - headRx * 1.1, headCy - headRy * 1.22, cx, headCy - headRy * 1.18);
            bangs.quadTo(cx + headRx * 1.1, headCy - headRy * 1.22, cx + headRx * 1.15, headCy + 4.0);
            bangs.lineTo(cx + headRx * 0.72, headCy - headRy * 0.10);
            bangs.lineTo(cx + headRx * 0.20, headCy - headRy * 0.45);
            bangs.lineTo(cx - headRx * 0.36, headCy + 2.0);
            bangs.lineTo(cx - headRx * 0.80, headCy - headRy * 0.28);
        } else {
            bangs.quadTo(cx - headRx * 1.12, headCy - headRy * 1.25, cx, headCy - headRy * 1.16);
            bangs.quadTo(cx + headRx * 1.12, headCy - headRy * 1.25, cx + headRx * 1.15, headCy + 2.0);
            bangs.lineTo(cx + headRx * 0.65, headCy - headRy * 0.32);
            bangs.lineTo(cx + headRx * 0.18, headCy - headRy * 0.18);
            bangs.lineTo(cx - headRx * 0.18, headCy - headRy * 0.40);
            bangs.lineTo(cx - headRx * 0.65, headCy - headRy * 0.26);
        }
        bangs.closeSubpath();
        p.setBrush(hairCol);
        p.setPen(QPen(accent.lighter(125), 1.0));
        p.drawPath(bangs);

        /* Subtle Angel-Ring hair sheen */
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, 130), 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(cx - headRx * 0.72, headCy - headRy * 0.92, headRx * 1.44, headRy * 0.85), 35 * 16, 110 * 16);
    }

    /* Outer card frame (NoBrush so portrait stays crisp and visible!) */
    p.setPen(QPen(QColor(QStringLiteral("#2e3648")), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(0, 0, width() - 1, height() - 1);
}
