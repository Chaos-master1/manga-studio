#include "StrokeGeometry.h"

namespace StrokeGeometry
{

qreal legacyPxToMm(qreal pxWidth)
{
    /* Reference layout page width is ~480 px representing 127 mm */
    return qMax(0.01, pxWidth) * (127.0 / 480.0);
}

QPointF pageNormToPanelLocal(const QPointF &pageNorm, const QRectF &panelNormRect)
{
    const qreal pw = panelNormRect.width();
    const qreal ph = panelNormRect.height();
    if (qAbs(pw) < 1.0e-9 || qAbs(ph) < 1.0e-9) {
        return QPointF(0.0, 0.0);
    }
    return QPointF((pageNorm.x() - panelNormRect.left()) / pw,
                   (pageNorm.y() - panelNormRect.top()) / ph);
}

QPointF panelLocalToPageNorm(const QPointF &panelLocal, const QRectF &panelNormRect)
{
    return QPointF(panelNormRect.left() + panelLocal.x() * panelNormRect.width(),
                   panelNormRect.top() + panelLocal.y() * panelNormRect.height());
}

QRectF panelBBoxToPageNorm(const QRectF &localBBox, const QRectF &panelNormRect)
{
    return QRectF(
        panelLocalToPageNorm(localBBox.topLeft(), panelNormRect),
        QSizeF(localBBox.width() * panelNormRect.width(), localBBox.height() * panelNormRect.height())).normalized();
}

QRectF localBBoxFromPoints(const QList<StrokePoint> &points, qreal padX, qreal padY)
{
    if (points.isEmpty()) {
        return QRectF();
    }
    qreal minX = points.first().position.x();
    qreal maxX = minX;
    qreal minY = points.first().position.y();
    qreal maxY = minY;
    for (const StrokePoint &pt : points) {
        minX = qMin(minX, pt.position.x());
        maxX = qMax(maxX, pt.position.x());
        minY = qMin(minY, pt.position.y());
        maxY = qMax(maxY, pt.position.y());
    }
    return QRectF(QPointF(minX - padX, minY - padY), QPointF(maxX + padX, maxY + padY));
}

}
