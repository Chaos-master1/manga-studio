#pragma once

#include "../DocumentModel.h"

#include <QTransform>

namespace StrokeGeometry
{
qreal legacyPxToMm(qreal pxWidth);
QPointF pageNormToPanelLocal(const QPointF &pageNorm, const QRectF &panelNormRect);
QPointF panelLocalToPageNorm(const QPointF &panelLocal, const QRectF &panelNormRect);
QRectF panelBBoxToPageNorm(const QRectF &localBBox, const QRectF &panelNormRect);
QRectF localBBoxFromPoints(const QList<StrokePoint> &points, qreal padX, qreal padY);
}
