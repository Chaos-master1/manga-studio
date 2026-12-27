#pragma once

#include "../../DocumentModel.h"

namespace DocUnits
{
constexpr qreal unitsPerInch = 1200.0;
constexpr qreal mmPerInch = 25.4;

qreal mmToUnits(qreal mm);
qreal unitsToMm(qreal units);
qreal mmToPx(qreal mm, qreal dpi);
qreal pxToMm(qreal px, qreal dpi);
}

namespace PageGeometry
{
QSizeF canvasSizeMm(const PageSpec &spec);
QRectF trimRectMm(const PageSpec &spec);
QSizeF canvasSizePx(const PageSpec &spec, int dpi);
QPointF normToPageMm(const QPointF &norm, const PageSpec &spec);
QPointF pageMmToNorm(const QPointF &mm, const PageSpec &spec);
}
