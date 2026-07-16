#pragma once

#include "../DocumentModel.h"

class QImage;
class QPainter;
class QRectF;

namespace StrokeEngine
{

QRectF boundingBox(const StrokeNode &stroke);

void paintTo(QPainter &painter,
             const StrokeNode &stroke,
             const QRectF &targetRectInPixels);

void paintToWithOpacity(QPainter &painter,
                        const StrokeNode &stroke,
                        const QRectF &targetRectInPixels,
                        qreal opacity);

void paintEraserTo(QPainter &painter,
                   const StrokeNode &stroke,
                   const QRectF &targetRectInPixels);

void paintToImage(QImage &image,
                  const StrokeNode &stroke,
                  const QRectF &targetRectInPixels);

qreal effectiveWidthFor(const StrokeNode &stroke, qreal pressure);

/* Ramer-Douglas-Peucker stroke simplification.
 *
 * Returns a copy of `points` with collinear vertices whose perpendicular distance
 * to their neighbour segment is below `tolerance` removed. Endpoints are
 * always preserved. Pressure values for retained intermediate points are
 * preserved exactly; if no point on a segment survived, the segment's
 * retained point carries the average pressure of its two endpoints, which
 * keeps pen-width modulation close to the original.
 *
 * `tolerance` is interpreted in the same normalised 0..1 page-coordinate
 * space as `StrokePoint::position`. A tolerance of 0.0 returns the input
 * untouched; 0.001 is a reasonable starting point for inked line work.
 * The function never increases point count and always keeps the first
 * and last points. */
QList<StrokePoint> simplify(const QList<StrokePoint> &points, qreal tolerance);

/* Convenience wrapper that returns a stroke where `points` and the cached
 * `normalizedRect` have been replaced with the simplified path.
 * Strokes with fewer than 3 points are returned unchanged. */
StrokeNode simplifyStroke(const StrokeNode &stroke, qreal tolerance);

/* Square of the perpendicular distance from point `p` to the segment ab,
 * in the same coordinate space as the inputs. */
qreal perpendicularDistanceSquared(const QPointF &p, const QPointF &a, const QPointF &b);

}
