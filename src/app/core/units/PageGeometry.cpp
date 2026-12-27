#include "PageGeometry.h"

#include <QtMath>

namespace DocUnits
{

qreal mmToUnits(qreal mm)
{
    return mm / mmPerInch * unitsPerInch;
}

qreal unitsToMm(qreal units)
{
    return units * mmPerInch / unitsPerInch;
}

qreal mmToPx(qreal mm, qreal dpi)
{
    return mm / mmPerInch * dpi;
}

qreal pxToMm(qreal px, qreal dpi)
{
    return dpi > 0.0 ? px * mmPerInch / dpi : 0.0;
}

} // namespace DocUnits

namespace PageGeometry
{

QSizeF canvasSizeMm(const PageSpec &spec)
{
    const qreal extra = spec.includeBleedCanvas ? 2.0 * qMax(0.0, spec.bleedMm) : 0.0;
    return QSizeF(qMax(1.0, spec.trimWidthMm) + extra, qMax(1.0, spec.trimHeightMm) + extra);
}

QRectF trimRectMm(const PageSpec &spec)
{
    const qreal off = spec.includeBleedCanvas ? qMax(0.0, spec.bleedMm) : 0.0;
    const QSizeF cs = canvasSizeMm(spec);
    const qreal extra = spec.includeBleedCanvas ? 2.0 * qMax(0.0, spec.bleedMm) : 0.0;
    return QRectF(off, off, cs.width() - extra, cs.height() - extra);
}

QSizeF canvasSizePx(const PageSpec &spec, int dpi)
{
    const QSizeF mm = canvasSizeMm(spec);
    return QSizeF(qRound(DocUnits::mmToPx(mm.width(), dpi)), qRound(DocUnits::mmToPx(mm.height(), dpi)));
}

QPointF normToPageMm(const QPointF &norm, const PageSpec &spec)
{
    const QSizeF mm = canvasSizeMm(spec);
    return QPointF(norm.x() * mm.width(), norm.y() * mm.height());
}

QPointF pageMmToNorm(const QPointF &mm, const PageSpec &spec)
{
    const QSizeF cs = canvasSizeMm(spec);
    return QPointF(cs.width() > 0.0 ? mm.x() / cs.width() : 0.0, cs.height() > 0.0 ? mm.y() / cs.height() : 0.0);
}

} // namespace PageGeometry
