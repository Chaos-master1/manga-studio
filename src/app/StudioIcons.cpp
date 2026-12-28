#include "StudioIcons.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace
{

void drawVectorGlyph(QPainter &p, StudioIconId id, const QColor &strokeColor, const QColor &accentColor)
{
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    /* Coordinate space is normalized 0..24 */
    QPen pen(strokeColor, 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    QPen accentPen(accentColor, 1.85, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (id) {
    case StudioIconId::Select: {
        QPolygonF arrow;
        arrow << QPointF(6.0, 3.5) << QPointF(18.5, 13.0) << QPointF(12.8, 13.8)
              << QPointF(15.2, 19.6) << QPointF(12.6, 20.6) << QPointF(10.1, 14.8)
              << QPointF(6.0, 18.2);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 40));
        p.drawPolygon(arrow);
        break;
    }
    case StudioIconId::Panel: {
        p.drawRoundedRect(QRectF(3.5, 3.5, 17.0, 17.0), 1.5, 1.5);
        p.drawLine(QPointF(3.5, 11.5), QPointF(20.5, 11.5));
        p.drawLine(QPointF(12.2, 11.5), QPointF(10.0, 20.5));
        break;
    }
    case StudioIconId::Balloon: {
        QPainterPath bubble;
        bubble.addRoundedRect(QRectF(3.2, 4.0, 17.6, 12.6), 5.5, 5.5);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 26));
        p.drawPath(bubble);
        QPolygonF tail;
        tail << QPointF(8.0, 16.4) << QPointF(6.2, 20.5) << QPointF(11.8, 16.4);
        p.drawPolygon(tail);
        break;
    }
    case StudioIconId::Text: {
        p.drawLine(QPointF(5.5, 5.5), QPointF(18.5, 5.5));
        p.drawLine(QPointF(12.0, 5.5), QPointF(12.0, 19.0));
        p.drawLine(QPointF(9.0, 19.0), QPointF(15.0, 19.0));
        p.setPen(accentPen);
        p.drawLine(QPointF(18.2, 11.5), QPointF(18.2, 19.0));
        p.drawLine(QPointF(16.0, 14.2), QPointF(20.4, 14.2));
        break;
    }
    case StudioIconId::Tone: {
        p.drawRoundedRect(QRectF(3.5, 3.5, 17.0, 17.0), 2.0, 2.0);
        p.setPen(Qt::NoPen);
        p.setBrush(strokeColor);
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                const qreal rad = ((r + c) % 2 == 0) ? 1.55 : 1.05;
                p.drawEllipse(QPointF(7.2 + c * 4.8, 7.2 + r * 4.8), rad, rad);
            }
        }
        break;
    }
    case StudioIconId::Pencil: {
        QPolygonF body;
        body << QPointF(4.5, 19.5) << QPointF(6.0, 14.2) << QPointF(15.8, 4.4)
             << QPointF(19.6, 8.2) << QPointF(9.8, 18.0);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 32));
        p.drawPolygon(body);
        p.drawLine(QPointF(13.6, 6.6), QPointF(17.4, 10.4));
        break;
    }
    case StudioIconId::InkPen: {
        /* Iconic manga G-Pen nib */
        QPolygonF nib;
        nib << QPointF(12.0, 3.0) << QPointF(17.2, 13.8) << QPointF(14.5, 18.2)
            << QPointF(9.5, 18.2) << QPointF(6.8, 13.8);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 36));
        p.drawPolygon(nib);
        p.setPen(accentPen);
        p.drawLine(QPointF(12.0, 3.2), QPointF(12.0, 11.8));
        p.setBrush(accentColor);
        p.drawEllipse(QPointF(12.0, 12.6), 1.35, 1.35);
        p.setPen(pen);
        p.drawRoundedRect(QRectF(8.6, 18.2, 6.8, 2.8), 0.8, 0.8);
        break;
    }
    case StudioIconId::Eraser: {
        QPolygonF er;
        er << QPointF(9.5, 5.2) << QPointF(19.2, 11.4) << QPointF(14.0, 19.2)
           << QPointF(4.8, 19.2) << QPointF(4.2, 13.4);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 28));
        p.drawPolygon(er);
        p.drawLine(QPointF(7.0, 9.2), QPointF(16.4, 15.2));
        p.drawLine(QPointF(13.5, 19.2), QPointF(20.5, 19.2));
        break;
    }
    case StudioIconId::VectorTrim: {
        p.drawLine(QPointF(4.0, 19.0), QPointF(19.5, 4.5));
        p.drawLine(QPointF(4.0, 8.5), QPointF(11.0, 12.5));
        p.setPen(QPen(accentColor, 1.75, Qt::DashLine, Qt::RoundCap));
        p.drawLine(QPointF(11.0, 12.5), QPointF(19.5, 17.5));
        p.setPen(Qt::NoPen);
        p.setBrush(accentColor);
        p.drawEllipse(QPointF(11.2, 12.5), 2.1, 2.1);
        break;
    }
    case StudioIconId::Eyedropper: {
        p.drawLine(QPointF(4.5, 19.5), QPointF(13.5, 10.5));
        p.drawRoundedRect(QRectF(12.5, 4.5, 7.0, 7.0), 2.2, 2.2);
        p.setPen(accentPen);
        p.drawLine(QPointF(11.8, 8.8), QPointF(15.2, 12.2));
        break;
    }
    case StudioIconId::SinglePage: {
        p.drawRoundedRect(QRectF(6.0, 3.5, 12.0, 17.0), 1.5, 1.5);
        p.setPen(accentPen);
        p.drawRect(QRectF(8.2, 6.0, 7.6, 5.2));
        p.setPen(pen);
        p.drawRect(QRectF(8.2, 13.0, 7.6, 5.0));
        break;
    }
    case StudioIconId::TwoPageSpread: {
        p.drawRoundedRect(QRectF(2.8, 4.5, 8.6, 15.0), 1.2, 1.2);
        p.drawRoundedRect(QRectF(12.6, 4.5, 8.6, 15.0), 1.2, 1.2);
        p.setPen(accentPen);
        p.drawLine(QPointF(12.0, 3.8), QPointF(12.0, 20.2));
        break;
    }
    case StudioIconId::StoryboardWall: {
        p.drawRoundedRect(QRectF(3.5, 4.0, 7.5, 7.2), 1.2, 1.2);
        p.drawRoundedRect(QRectF(13.0, 4.0, 7.5, 7.2), 1.2, 1.2);
        p.drawRoundedRect(QRectF(3.5, 13.0, 7.5, 7.2), 1.2, 1.2);
        p.setPen(accentPen);
        p.drawRoundedRect(QRectF(13.0, 13.0, 7.5, 7.2), 1.2, 1.2);
        break;
    }
    case StudioIconId::Stage3D: {
        QPolygonF top, left, right;
        top << QPointF(12.0, 3.2) << QPointF(19.8, 7.5) << QPointF(12.0, 11.8) << QPointF(4.2, 7.5);
        left << QPointF(4.2, 7.5) << QPointF(12.0, 11.8) << QPointF(12.0, 20.6) << QPointF(4.2, 16.2);
        right << QPointF(19.8, 7.5) << QPointF(12.0, 11.8) << QPointF(12.0, 20.6) << QPointF(19.8, 16.2);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 35));
        p.drawPolygon(top);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 16));
        p.drawPolygon(left);
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(right);
        break;
    }
    case StudioIconId::Prop3D: {
        p.drawLine(QPointF(5.0, 19.0), QPointF(19.5, 4.5));
        p.setPen(accentPen);
        p.drawLine(QPointF(7.2, 12.8), QPointF(11.2, 16.8));
        break;
    }
    case StudioIconId::ExportPsd: {
        p.drawPolygon(QPolygonF{QPointF(12, 3.5), QPointF(20, 7.5), QPointF(12, 11.5), QPointF(4, 7.5)});
        p.drawPolyline(QPolygonF{QPointF(4, 12.0), QPointF(12, 16.0), QPointF(20, 12.0)});
        p.setPen(accentPen);
        p.drawPolyline(QPolygonF{QPointF(4, 16.5), QPointF(12, 20.5), QPointF(20, 16.5)});
        break;
    }
    case StudioIconId::ExportWebtoon: {
        p.drawRoundedRect(QRectF(6.5, 3.0, 11.0, 18.0), 1.5, 1.5);
        p.drawLine(QPointF(6.5, 9.0), QPointF(17.5, 9.0));
        p.setPen(QPen(accentColor, 1.75, Qt::DashLine));
        p.drawLine(QPointF(4.0, 14.5), QPointF(20.0, 14.5));
        break;
    }
    case StudioIconId::ExportPng: {
        p.drawRoundedRect(QRectF(3.5, 4.5, 17.0, 15.0), 2.0, 2.0);
        p.drawPolyline(QPolygonF{QPointF(5.5, 16.5), QPointF(10.0, 11.0), QPointF(13.8, 14.5), QPointF(16.2, 12.0), QPointF(18.8, 16.5)});
        p.setBrush(accentColor);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(15.8, 8.2), 1.5, 1.5);
        break;
    }
    case StudioIconId::ComplianceShield: {
        QPainterPath shield;
        shield.moveTo(12.0, 3.2);
        shield.lineTo(19.2, 6.2);
        shield.lineTo(19.2, 12.2);
        shield.quadTo(19.2, 17.6, 12.0, 20.8);
        shield.quadTo(4.8, 17.6, 4.8, 12.2);
        shield.lineTo(4.8, 6.2);
        shield.closeSubpath();
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 24));
        p.drawPath(shield);
        p.setPen(accentPen);
        p.drawPolyline(QPolygonF{QPointF(8.6, 12.2), QPointF(11.0, 14.8), QPointF(15.6, 9.6)});
        break;
    }
    case StudioIconId::Inspect: {
        p.drawEllipse(QPointF(10.5, 10.5), 5.6, 5.6);
        p.setPen(accentPen);
        p.drawLine(QPointF(14.8, 14.8), QPointF(19.8, 19.8));
        break;
    }
    case StudioIconId::Polish: {
        QPainterPath star;
        star.moveTo(12, 3.2);
        star.quadTo(12, 12, 20.8, 12);
        star.quadTo(12, 12, 12, 20.8);
        star.quadTo(12, 12, 3.2, 12);
        star.quadTo(12, 12, 12, 3.2);
        p.setBrush(QColor(accentColor.red(), accentColor.green(), accentColor.blue(), 80));
        p.setPen(accentPen);
        p.drawPath(star);
        break;
    }
    case StudioIconId::Undo: {
        p.drawArc(QRectF(6.0, 7.5, 12.5, 11.0), 180 * 16, -210 * 16);
        p.drawPolyline(QPolygonF{QPointF(6.0, 5.5), QPointF(5.8, 11.0), QPointF(11.0, 10.5)});
        break;
    }
    case StudioIconId::Redo: {
        p.drawArc(QRectF(5.5, 7.5, 12.5, 11.0), 0, 210 * 16);
        p.drawPolyline(QPolygonF{QPointF(18.0, 5.5), QPointF(18.2, 11.0), QPointF(13.0, 10.5)});
        break;
    }
    case StudioIconId::Camera: {
        p.drawRoundedRect(QRectF(3.5, 7.0, 12.0, 10.0), 2.0, 2.0);
        p.drawPolygon(QPolygonF{QPointF(15.5, 10.0), QPointF(20.5, 7.6), QPointF(20.5, 16.4), QPointF(15.5, 14.0)});
        p.setPen(accentPen);
        p.drawEllipse(QPointF(9.5, 12.0), 2.4, 2.4);
        break;
    }
    case StudioIconId::SunLight: {
        p.setBrush(QColor(accentColor.red(), accentColor.green(), accentColor.blue(), 60));
        p.drawEllipse(QPointF(12.0, 12.0), 4.0, 4.0);
        for (int i = 0; i < 8; ++i) {
            const qreal a = (M_PI * 2.0 * i) / 8.0;
            p.drawLine(
                QPointF(12.0 + 6.4 * std::cos(a), 12.0 + 6.4 * std::sin(a)),
                QPointF(12.0 + 9.0 * std::cos(a), 12.0 + 9.0 * std::sin(a)));
        }
        break;
    }
    case StudioIconId::PlayVrma: {
        QPolygonF tri;
        tri << QPointF(7.0, 5.0) << QPointF(19.0, 12.0) << QPointF(7.0, 19.0);
        p.setBrush(QColor(accentColor.red(), accentColor.green(), accentColor.blue(), 70));
        p.setPen(accentPen);
        p.drawPolygon(tri);
        break;
    }
    case StudioIconId::AddPage: {
        p.drawRoundedRect(QRectF(5.5, 3.5, 13.0, 17.0), 1.5, 1.5);
        p.setPen(accentPen);
        p.drawLine(QPointF(12.0, 8.5), QPointF(12.0, 15.5));
        p.drawLine(QPointF(8.5, 12.0), QPointF(15.5, 12.0));
        break;
    }
    case StudioIconId::DuplicatePage: {
        p.drawRoundedRect(QRectF(4.2, 6.2, 11.2, 14.3), 1.5, 1.5);
        p.setPen(accentPen);
        p.drawRoundedRect(QRectF(8.6, 3.5, 11.2, 14.3), 1.5, 1.5);
        break;
    }
    case StudioIconId::AiSpark: {
        QPainterPath star;
        star.moveTo(11.0, 2.8);
        star.quadTo(11.4, 10.6, 19.2, 11.0);
        star.quadTo(11.4, 11.4, 11.0, 19.2);
        star.quadTo(10.6, 11.4, 2.8, 11.0);
        star.quadTo(10.6, 10.6, 11.0, 2.8);
        p.setPen(accentPen);
        p.setBrush(QColor(accentColor.red(), accentColor.green(), accentColor.blue(), 65));
        p.drawPath(star);
        p.setPen(pen);
        p.drawEllipse(QPointF(18.5, 5.2), 1.6, 1.6);
        break;
    }
    case StudioIconId::RectSelect: {
        QPen dash(strokeColor, 1.75, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(dash);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(4.0, 5.0, 16.0, 14.0));
        p.setPen(accentPen);
        p.drawLine(QPointF(16.0, 19.0), QPointF(21.0, 19.0));
        p.drawLine(QPointF(18.5, 16.5), QPointF(18.5, 21.5));
        break;
    }
    case StudioIconId::Lasso: {
        QPainterPath lp;
        lp.moveTo(6.0, 12.0);
        lp.cubicTo(4.0, 5.0, 15.0, 3.0, 18.8, 7.8);
        lp.cubicTo(21.8, 12.0, 15.5, 17.0, 9.8, 15.8);
        lp.cubicTo(7.2, 15.2, 6.2, 14.0, 6.0, 12.0);
        p.setPen(pen);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 22));
        p.drawPath(lp);
        p.setPen(accentPen);
        p.drawEllipse(QPointF(9.5, 16.5), 1.6, 1.6);
        p.drawLine(QPointF(9.5, 18.1), QPointF(11.8, 21.2));
        break;
    }
    case StudioIconId::Fill: {
        QPolygonF bucket;
        bucket << QPointF(4.5, 12.0) << QPointF(11.5, 5.0) << QPointF(17.5, 11.0) << QPointF(10.5, 18.0);
        p.setPen(pen);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 34));
        p.drawPolygon(bucket);
        p.drawArc(QRectF(7.2, 2.8, 6.5, 6.2), 180 * 16, -180 * 16);
        QPainterPath drop;
        drop.moveTo(18.6, 12.5);
        drop.quadTo(21.2, 16.8, 18.6, 19.8);
        drop.quadTo(16.0, 16.8, 18.6, 12.5);
        p.setPen(accentPen);
        p.setBrush(accentColor);
        p.drawPath(drop);
        break;
    }
    case StudioIconId::Gradient: {
        QLinearGradient lg(4.0, 0.0, 20.0, 0.0);
        lg.setColorAt(0.0, strokeColor);
        lg.setColorAt(0.55, accentColor);
        lg.setColorAt(1.0, QColor(255, 255, 255, 20));
        p.setPen(pen);
        p.setBrush(lg);
        p.drawRoundedRect(QRectF(3.5, 5.0, 17.0, 14.0), 2.0, 2.0);
        break;
    }
    case StudioIconId::PanelKnife: {
        // Two polygon panel halves separated by a diagonal blade gutter
        QPolygonF topHalf;
        topHalf << QPointF(3.5, 4.0) << QPointF(17.5, 4.0) << QPointF(3.5, 16.5);
        QPolygonF botHalf;
        botHalf << QPointF(20.5, 7.5) << QPointF(20.5, 20.0) << QPointF(6.5, 20.0);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 26));
        p.setPen(pen);
        p.drawPolygon(topHalf);
        p.drawPolygon(botHalf);
        // Crimson diagonal blade line
        p.setPen(accentPen);
        p.drawLine(QPointF(2.5, 19.5), QPointF(21.5, 4.5));
        p.setBrush(accentColor);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(21.0, 5.0), 1.6, 1.6);
        break;
    }
    case StudioIconId::Store: {
        // Storefront awning + clean shopping body
        QPolygonF awning;
        awning << QPointF(3.0, 9.5) << QPointF(5.5, 4.5) << QPointF(18.5, 4.5) << QPointF(21.0, 9.5);
        p.setPen(accentPen);
        p.setBrush(QColor(accentColor.red(), accentColor.green(), accentColor.blue(), 46));
        p.drawPolygon(awning);
        p.setPen(pen);
        p.setBrush(QColor(strokeColor.red(), strokeColor.green(), strokeColor.blue(), 22));
        p.drawRoundedRect(QRectF(4.5, 9.5, 15.0, 10.5), 1.5, 1.5);
        p.drawRect(QRectF(9.5, 13.5, 5.0, 6.5));
        break;
    }
    }
}

QPixmap renderGlyphPixmap(StudioIconId id, int logicalPx, const QColor &strokeColor, const QColor &accentColor)
{
    const int dpr = 2;
    const int px = std::max(12, logicalPx) * dpr;
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    pm.setDevicePixelRatio(static_cast<qreal>(dpr));

    QPainter painter(&pm);
    painter.scale(static_cast<qreal>(logicalPx) / 24.0, static_cast<qreal>(logicalPx) / 24.0);
    drawVectorGlyph(painter, id, strokeColor, accentColor);
    painter.end();
    return pm;
}

} // namespace

QIcon StudioIcons::icon(StudioIconId id, int logicalPx)
{
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) == nullptr) {
        return {};
    }
    QIcon out;
    out.addPixmap(renderGlyphPixmap(id, logicalPx, QColor("#d4dae6"), QColor("#dc3d34")), QIcon::Normal, QIcon::Off);
    out.addPixmap(renderGlyphPixmap(id, logicalPx, QColor("#ffffff"), QColor("#ef534a")), QIcon::Active, QIcon::Off);
    out.addPixmap(renderGlyphPixmap(id, logicalPx, QColor("#ffffff"), QColor("#ff6b63")), QIcon::Normal, QIcon::On);
    out.addPixmap(renderGlyphPixmap(id, logicalPx, QColor("#636d80"), QColor("#7a4a48")), QIcon::Disabled, QIcon::Off);
    return out;
}
