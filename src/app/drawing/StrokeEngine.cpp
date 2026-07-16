#include "StrokeEngine.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>

namespace
{

constexpr qreal pressureWidthFloor = 0.4;
constexpr qreal pressureWidthRange = 0.6;
constexpr qreal velocityWidthFloor = 0.5;
constexpr qreal velocityWidthRange = 0.5;
constexpr qreal velocitySmoothing = 0.3;

QPointF mapToTarget(const StrokePoint &point, const QRectF &target)
{
    return QPointF(
        target.left() + point.position.x() * target.width(),
        target.top() + point.position.y() * target.height());
}

qreal velocityFactor(const StrokePoint &a, const StrokePoint &b, const QRectF &target)
{
    const qreal dx = (b.position.x() - a.position.x()) * target.width();
    const qreal dy = (b.position.y() - a.position.y()) * target.height();
    const qreal dist = qSqrt(dx * dx + dy * dy);
    const qreal normalizedDist = qBound(0.0, dist / 20.0, 1.0);
    return velocityWidthFloor + velocityWidthRange * (1.0 - normalizedDist);
}

void paintSmoothStroke(QPainter &painter,
                       const StrokeNode &stroke,
                       const QRectF &targetRectInPixels)
{
    if (stroke.points.size() < 3) {
        return;
    }
    QPainterPath path;
    const QPointF first = mapToTarget(stroke.points[0], targetRectInPixels);
    const QPointF second = mapToTarget(stroke.points[1], targetRectInPixels);
    const QPointF start = QPointF((first.x() + second.x()) / 2.0, (first.y() + second.y()) / 2.0);
    path.moveTo(start);

    for (int i = 1; i < stroke.points.size() - 1; ++i) {
        const QPointF p1 = mapToTarget(stroke.points[i], targetRectInPixels);
        const QPointF p2 = mapToTarget(stroke.points[i + 1], targetRectInPixels);
        const QPointF mid = QPointF((p1.x() + p2.x()) / 2.0, (p1.y() + p2.y()) / 2.0);
        path.quadTo(p1, mid);
    }

    const QPointF last = mapToTarget(stroke.points.last(), targetRectInPixels);
    path.lineTo(last);

    const qreal avgPressure = stroke.points.first().pressure;
    const qreal baseWidth = StrokeEngine::effectiveWidthFor(stroke, avgPressure);
    QPen strokePen(stroke.color, baseWidth);
    strokePen.setCapStyle(Qt::RoundCap);
    strokePen.setJoinStyle(Qt::RoundJoin);
    strokePen.setCosmetic(false);
    painter.setPen(strokePen);
    painter.drawPath(path);
}

}

QRectF StrokeEngine::boundingBox(const StrokeNode &stroke)
{
    if (stroke.points.isEmpty()) {
        return QRectF();
    }
    qreal minX = stroke.points.first().position.x();
    qreal minY = stroke.points.first().position.y();
    qreal maxX = minX;
    qreal maxY = minY;
    for (const StrokePoint &point : stroke.points) {
        const qreal x = point.position.x();
        const qreal y = point.position.y();
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
    }
    return QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
}

qreal StrokeEngine::effectiveWidthFor(const StrokeNode &stroke, qreal pressure)
{
    const qreal clamped = qBound(0.0, pressure, 1.0);
    const qreal curved = qPow(clamped, stroke.pressureCurve);
    return stroke.baseWidth * (pressureWidthFloor + pressureWidthRange * curved);
}

void StrokeEngine::paintTo(QPainter &painter,
                           const StrokeNode &stroke,
                           const QRectF &targetRectInPixels)
{
    if (stroke.points.isEmpty() || !targetRectInPixels.isValid()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (stroke.points.size() == 1) {
        const StrokePoint &only = stroke.points.first();
        const QPointF p = mapToTarget(only, targetRectInPixels);
        const qreal width = effectiveWidthFor(stroke, only.pressure);
        QPen dotPen(stroke.color, width);
        dotPen.setCapStyle(Qt::RoundCap);
        dotPen.setCosmetic(false);
        painter.setPen(dotPen);
        painter.drawPoint(p);
        painter.restore();
        return;
    }
    if (stroke.tool == QLatin1String("Ink") && stroke.points.size() >= 3) {
        paintSmoothStroke(painter, stroke, targetRectInPixels);
        painter.restore();
        return;
    }
    for (int index = 0; index < stroke.points.size() - 1; ++index) {
        const StrokePoint &a = stroke.points[index];
        const StrokePoint &b = stroke.points[index + 1];
        const qreal avgPressure = (a.pressure + b.pressure) * 0.5;
        const qreal vFactor = velocityFactor(a, b, targetRectInPixels);
        const qreal baseWidth = effectiveWidthFor(stroke, avgPressure);
        const qreal width = baseWidth * vFactor;
        QPen segPen(stroke.color, width);
        segPen.setCapStyle(Qt::RoundCap);
        segPen.setJoinStyle(Qt::RoundJoin);
        segPen.setCosmetic(false);
        painter.setPen(segPen);
        painter.drawLine(mapToTarget(a, targetRectInPixels),
                         mapToTarget(b, targetRectInPixels));
    }
    painter.restore();
}

void StrokeEngine::paintToWithOpacity(QPainter &painter,
                                      const StrokeNode &stroke,
                                      const QRectF &targetRectInPixels,
                                      qreal opacity)
{
    if (stroke.points.isEmpty() || !targetRectInPixels.isValid() || opacity <= 0.0) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    QColor adjustedColor = stroke.color;
    if (opacity < 1.0) {
        adjustedColor.setAlphaF(adjustedColor.alphaF() * opacity);
    }

    if (stroke.points.size() == 1) {
        const StrokePoint &only = stroke.points.first();
        const QPointF p = mapToTarget(only, targetRectInPixels);
        const qreal width = effectiveWidthFor(stroke, only.pressure);
        QPen dotPen(adjustedColor, width);
        dotPen.setCapStyle(Qt::RoundCap);
        dotPen.setCosmetic(false);
        painter.setPen(dotPen);
        painter.drawPoint(p);
        painter.restore();
        return;
    }
    if (stroke.tool == QLatin1String("Ink") && stroke.points.size() >= 3) {
        QPainterPath path;
        const QPointF first = mapToTarget(stroke.points[0], targetRectInPixels);
        const QPointF second = mapToTarget(stroke.points[1], targetRectInPixels);
        const QPointF start = QPointF((first.x() + second.x()) / 2.0, (first.y() + second.y()) / 2.0);
        path.moveTo(start);
        for (int i = 1; i < stroke.points.size() - 1; ++i) {
            const QPointF p1 = mapToTarget(stroke.points[i], targetRectInPixels);
            const QPointF p2 = mapToTarget(stroke.points[i + 1], targetRectInPixels);
            const QPointF mid = QPointF((p1.x() + p2.x()) / 2.0, (p1.y() + p2.y()) / 2.0);
            path.quadTo(p1, mid);
        }
        const QPointF last = mapToTarget(stroke.points.last(), targetRectInPixels);
        path.lineTo(last);
        const qreal avgPressure = stroke.points.first().pressure;
        const qreal baseWidth = effectiveWidthFor(stroke, avgPressure);
        QPen strokePen(adjustedColor, baseWidth);
        strokePen.setCapStyle(Qt::RoundCap);
        strokePen.setJoinStyle(Qt::RoundJoin);
        strokePen.setCosmetic(false);
        painter.setPen(strokePen);
        painter.drawPath(path);
        painter.restore();
        return;
    }
    for (int index = 0; index < stroke.points.size() - 1; ++index) {
        const StrokePoint &a = stroke.points[index];
        const StrokePoint &b = stroke.points[index + 1];
        const qreal avgPressure = (a.pressure + b.pressure) * 0.5;
        const qreal vFactor = velocityFactor(a, b, targetRectInPixels);
        const qreal baseWidth = effectiveWidthFor(stroke, avgPressure);
        const qreal width = baseWidth * vFactor;
        QPen segPen(adjustedColor, width);
        segPen.setCapStyle(Qt::RoundCap);
        segPen.setJoinStyle(Qt::RoundJoin);
        segPen.setCosmetic(false);
        painter.setPen(segPen);
        painter.drawLine(mapToTarget(a, targetRectInPixels),
                         mapToTarget(b, targetRectInPixels));
    }
    painter.restore();
}

void StrokeEngine::paintEraserTo(QPainter &painter,
                                 const StrokeNode &stroke,
                                 const QRectF &targetRectInPixels)
{
    if (stroke.points.isEmpty() || !targetRectInPixels.isValid()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    if (stroke.points.size() == 1) {
        const StrokePoint &only = stroke.points.first();
        const QPointF p = mapToTarget(only, targetRectInPixels);
        const qreal width = effectiveWidthFor(stroke, only.pressure);
        QPen dotPen(Qt::black, width);
        dotPen.setCapStyle(Qt::RoundCap);
        dotPen.setCosmetic(false);
        painter.setPen(dotPen);
        painter.drawPoint(p);
        painter.restore();
        return;
    }
    for (int index = 0; index < stroke.points.size() - 1; ++index) {
        const StrokePoint &a = stroke.points[index];
        const StrokePoint &b = stroke.points[index + 1];
        const qreal avgPressure = (a.pressure + b.pressure) * 0.5;
        const qreal vFactor = velocityFactor(a, b, targetRectInPixels);
        const qreal baseWidth = effectiveWidthFor(stroke, avgPressure);
        const qreal width = baseWidth * vFactor;
        QPen segPen(Qt::black, width);
        segPen.setCapStyle(Qt::RoundCap);
        segPen.setJoinStyle(Qt::RoundJoin);
        segPen.setCosmetic(false);
        painter.setPen(segPen);
        painter.drawLine(mapToTarget(a, targetRectInPixels),
                         mapToTarget(b, targetRectInPixels));
    }
    painter.restore();
}

void StrokeEngine::paintToImage(QImage &image,
                                const StrokeNode &stroke,
                                const QRectF &targetRectInPixels)
{
    if (stroke.points.isEmpty() || !targetRectInPixels.isValid() || image.isNull()) {
        return;
    }
    QPainter painter(&image);
    if (stroke.tool == QLatin1String("Eraser")) {
        paintEraserTo(painter, stroke, targetRectInPixels);
    } else {
        paintTo(painter, stroke, targetRectInPixels);
    }
}

qreal StrokeEngine::perpendicularDistanceSquared(const QPointF &p,
                                                 const QPointF &a,
                                                 const QPointF &b)
{
    const qreal dx = b.x() - a.x();
    const qreal dy = b.y() - a.y();
    const qreal lengthSquared = dx * dx + dy * dy;
    if (lengthSquared <= 0.0) {
        /* Degenerate segment - distance from point to a single anchor. */
        const qreal ex = p.x() - a.x();
        const qreal ey = p.y() - a.y();
        return ex * ex + ey * ey;
    }
    /* Cross product magnitude gives the doubled triangle area; distance is
     * twice the area divided by the base length. Squaring both sides lets us
     * compare against tol^2 without any sqrt calls in the hot loop. */
    const qreal cross = (b.x() - a.x()) * (a.y() - p.y())
                      - (a.x() - p.x()) * (b.y() - a.y());
    return (cross * cross) / lengthSquared;
}

QList<StrokePoint> StrokeEngine::simplify(const QList<StrokePoint> &points, qreal tolerance)
{
    if (points.size() < 3) {
        return points;
    }
    const qreal tol = qMax(0.0, tolerance);
    const qreal tolSquared = tol * tol;

    /* Standard RDP: keep a mask bit per retained point, walk the polyline and
     * recursively split, then compact into the output list preserving input
     * order. Implemented iteratively to stay stack-friendly on the very long
     * paths generated by high-Hz styli (10k+ points per stroke in practice). */
    QVector<bool> retained(points.size(), false);
    retained[0] = true;
    retained[retained.size() - 1] = true;

    QVector<QPair<int, int>> stack;
    stack.reserve(points.size() / 4);
    stack.push_back({0, points.size() - 1});

    while (!stack.isEmpty()) {
        const auto range = stack.takeLast();
        const int first = range.first;
        const int last = range.second;
        if (last - first < 2) {
            continue;
        }
        const StrokePoint &a = points[first];
        const StrokePoint &b = points[last];

        qreal maxDistanceSquared = tolSquared;
        int farthestIndex = -1;
        for (int index = first + 1; index < last; ++index) {
            const qreal d = perpendicularDistanceSquared(points[index].position,
                                                        a.position,
                                                        b.position);
            if (d > maxDistanceSquared) {
                maxDistanceSquared = d;
                farthestIndex = index;
            }
        }
        if (farthestIndex >= 0) {
            retained[farthestIndex] = true;
            stack.push_back({first, farthestIndex});
            stack.push_back({farthestIndex, last});
        }
    }

    QList<StrokePoint> simplified;
    simplified.reserve(points.size());
    for (int i = 0; i < points.size(); ++i) {
        if (retained[i]) {
            simplified.append(points[i]);
        }
    }
    return simplified;
}

StrokeNode StrokeEngine::simplifyStroke(const StrokeNode &stroke, qreal tolerance)
{
    StrokeNode result = stroke;
    if (stroke.points.size() < 3) {
        return result;
    }
    const QList<StrokePoint> simplified = simplify(stroke.points, tolerance);
    if (simplified.size() == stroke.points.size()) {
        /* Nothing was dropped (tolerance was effectively 0 or the path is
         * already minimal). Leave the stroke untouched so callers can detect
         * "no-op" passes by comparing point counts. */
        return result;
    }
    result.points = simplified;
    if (simplified.size() >= 2) {
        /* Recompute the cached normalised bounding box so cache invalidation
         * downstream (e.g. PageCanvas::ensureStrokeCacheForActivePage) can
         * still early-out when the rect is unchanged. */
        qreal minX = simplified.first().position.x();
        qreal minY = simplified.first().position.y();
        qreal maxX = minX;
        qreal maxY = minY;
        for (const StrokePoint &p : simplified) {
            if (p.position.x() < minX) minX = p.position.x();
            if (p.position.x() > maxX) maxX = p.position.x();
            if (p.position.y() < minY) minY = p.position.y();
            if (p.position.y() > maxY) maxY = p.position.y();
        }
        result.normalizedRect = QRectF(QPointF(minX, minY),
                                       QPointF(maxX, maxY)).normalized();
    }
    return result;
}
