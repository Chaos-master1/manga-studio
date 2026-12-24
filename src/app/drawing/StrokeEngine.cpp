#include "StrokeEngine.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QtMath>

namespace
{

constexpr qreal pressureWidthFloor = 0.25;
constexpr qreal pressureWidthRange = 0.95;
constexpr qreal velocityWidthFloor = 0.5;
constexpr qreal velocityWidthRange = 0.5;
constexpr qreal kTwoPi = 6.283185307179586;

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

qreal smoothstep01(qreal t)
{
    const qreal x = qBound(0.0, t, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

void paintInkRibbon(QPainter &painter,
                    const StrokeNode &stroke,
                    const QRectF &targetRectInPixels,
                    const QColor &color)
{
    const QPolygonF ribbon = StrokeEngine::buildRibbonPolygon(stroke, targetRectInPixels);
    if (ribbon.size() >= 3) {
        QPainterPath path;
        path.addPolygon(ribbon);
        path.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(path);
        return;
    }
    /* Coincident-point fallback so degenerate 2-point taps still render visibly. */
    const StrokePoint &first = stroke.points.first();
    const qreal width = StrokeEngine::effectiveWidthFor(stroke, first.pressure);
    QPen dotPen(color, width);
    dotPen.setCapStyle(Qt::RoundCap);
    dotPen.setCosmetic(false);
    painter.setPen(dotPen);
    painter.drawPoint(mapToTarget(first, targetRectInPixels));
}

}

void StrokeEngine::StrokeStabilizer::reset()
{
    m_initialized = false;
    m_prevFiltered = QPointF();
    m_prevDeriv = QPointF();
}

void StrokeEngine::StrokeStabilizer::configure(qreal minCutoffHz, qreal beta, qreal springStiffness)
{
    m_minCutoffHz = qMax(0.1, minCutoffHz);
    m_beta = qMax(0.0, beta);
    m_springStiffness = qBound(0.05, springStiffness, 1.0);
}

qreal StrokeEngine::StrokeStabilizer::smoothingFactor(qreal dt, qreal cutoffHz)
{
    const qreal r = kTwoPi * cutoffHz * dt;
    return r / (r + 1.0);
}

QPointF StrokeEngine::StrokeStabilizer::filter(const QPointF &rawPos, qreal dtSeconds)
{
    const qreal dt = qMax(1.0e-4, dtSeconds);
    if (!m_initialized) {
        m_initialized = true;
        m_prevFiltered = rawPos;
        m_prevDeriv = QPointF(0.0, 0.0);
        return rawPos;
    }

    const QPointF rawDeriv = (rawPos - m_prevFiltered) / dt;
    const qreal aD = smoothingFactor(dt, m_dCutoffHz);
    const QPointF ed = m_prevDeriv + aD * (rawDeriv - m_prevDeriv);
    m_prevDeriv = ed;

    const qreal speed = qSqrt(ed.x() * ed.x() + ed.y() * ed.y());
    const qreal cutoff = m_minCutoffHz + m_beta * speed;
    const qreal a = smoothingFactor(dt, cutoff);
    const QPointF oneEuro = m_prevFiltered + a * (rawPos - m_prevFiltered);
    const QPointF damped = m_prevFiltered + m_springStiffness * (oneEuro - m_prevFiltered);
    m_prevFiltered = damped;
    return damped;
}

QPolygonF StrokeEngine::buildRibbonPolygon(const StrokeNode &stroke, const QRectF &targetRectInPixels)
{
    QPolygonF empty;
    if (stroke.points.size() < 2 || !targetRectInPixels.isValid()) {
        return empty;
    }

    struct RibbonSample
    {
        QPointF pos;
        qreal pressure = 1.0;
        qreal arcLen = 0.0;
    };

    QVector<RibbonSample> samples;
    samples.reserve(stroke.points.size() * 4);

    if (stroke.points.size() == 2) {
        const QPointF a = mapToTarget(stroke.points[0], targetRectInPixels);
        const QPointF b = mapToTarget(stroke.points[1], targetRectInPixels);
        const qreal pa = stroke.points[0].pressure;
        const qreal pb = stroke.points[1].pressure;
        constexpr int segs = 6;
        for (int s = 0; s <= segs; ++s) {
            const qreal t = static_cast<qreal>(s) / segs;
            samples.push_back({a + t * (b - a), pa + t * (pb - pa), 0.0});
        }
    } else {
        const QPointF p0 = mapToTarget(stroke.points[0], targetRectInPixels);
        const QPointF p1 = mapToTarget(stroke.points[1], targetRectInPixels);
        samples.push_back({p0, stroke.points[0].pressure, 0.0});
        QPointF segStart = (p0 + p1) * 0.5;
        samples.push_back({segStart, (stroke.points[0].pressure + stroke.points[1].pressure) * 0.5, 0.0});

        for (int i = 1; i < stroke.points.size() - 1; ++i) {
            const QPointF ctrl = mapToTarget(stroke.points[i], targetRectInPixels);
            const QPointF next = mapToTarget(stroke.points[i + 1], targetRectInPixels);
            const QPointF segEnd = (ctrl + next) * 0.5;
            const qreal pStart = (stroke.points[i - 1].pressure + stroke.points[i].pressure) * 0.5;
            const qreal pCtrl = stroke.points[i].pressure;
            const qreal pEnd = (stroke.points[i].pressure + stroke.points[i + 1].pressure) * 0.5;

            constexpr int subSteps = 4;
            for (int k = 1; k <= subSteps; ++k) {
                const qreal t = static_cast<qreal>(k) / subSteps;
                const qreal u = 1.0 - t;
                const QPointF pt = (u * u) * segStart + (2.0 * u * t) * ctrl + (t * t) * segEnd;
                const qreal pr = (u * u) * pStart + (2.0 * u * t) * pCtrl + (t * t) * pEnd;
                samples.push_back({pt, pr, 0.0});
            }
            segStart = segEnd;
        }
        const QPointF lastPt = mapToTarget(stroke.points.last(), targetRectInPixels);
        samples.push_back({lastPt, stroke.points.last().pressure, 0.0});
    }

    QVector<RibbonSample> clean;
    clean.reserve(samples.size());
    qreal totalLen = 0.0;
    for (const RibbonSample &s : samples) {
        if (clean.isEmpty()) {
            clean.push_back(s);
        } else {
            const QPointF d = s.pos - clean.back().pos;
            const qreal dist = qSqrt(d.x() * d.x() + d.y() * d.y());
            if (dist >= 0.25) {
                totalLen += dist;
                clean.push_back({s.pos, s.pressure, totalLen});
            }
        }
    }
    if (clean.size() < 2 || totalLen < 0.5) {
        return empty;
    }

    const qreal taperDist = qMin(totalLen * 0.16, 18.0);
    QVector<QPointF> leftSide;
    QVector<QPointF> rightSide;
    leftSide.reserve(clean.size());
    rightSide.reserve(clean.size());

    for (int i = 0; i < clean.size(); ++i) {
        QPointF tangent;
        if (i == 0) {
            tangent = clean[1].pos - clean[0].pos;
        } else if (i == clean.size() - 1) {
            tangent = clean[i].pos - clean[i - 1].pos;
        } else {
            tangent = clean[i + 1].pos - clean[i - 1].pos;
        }
        const qreal len = qSqrt(tangent.x() * tangent.x() + tangent.y() * tangent.y());
        if (len <= 1.0e-5) {
            tangent = QPointF(1.0, 0.0);
        } else {
            tangent /= len;
        }
        const QPointF normal(-tangent.y(), tangent.x());

        qreal taper = 1.0;
        if (taperDist > 1.0e-4) {
            const qreal head = smoothstep01(clean[i].arcLen / taperDist);
            const qreal tail = smoothstep01((totalLen - clean[i].arcLen) / taperDist);
            taper = 0.22 + 0.78 * qMin(head, tail);
        }

        const qreal halfWidth = 0.5 * effectiveWidthFor(stroke, clean[i].pressure) * taper;
        leftSide.push_back(clean[i].pos + normal * halfWidth);
        rightSide.push_back(clean[i].pos - normal * halfWidth);
    }

    QPolygonF polygon;
    polygon.reserve(clean.size() * 2);
    for (int i = 0; i < leftSide.size(); ++i) {
        polygon.append(leftSide[i]);
    }
    for (int i = rightSide.size() - 1; i >= 0; --i) {
        polygon.append(rightSide[i]);
    }
    return polygon;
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
    if (stroke.tool == QLatin1String("Fill") && stroke.points.size() >= 2) {
        const QPointF p0 = mapToTarget(stroke.points.first(), targetRectInPixels);
        const QPointF p1 = mapToTarget(stroke.points.last(), targetRectInPixels);
        const QRectF fillRect = QRectF(p0, p1).normalized();
        painter.fillRect(fillRect.isEmpty() ? targetRectInPixels : fillRect, stroke.color);
        painter.restore();
        return;
    }
    if (stroke.tool == QLatin1String("Gradient") && stroke.points.size() >= 2) {
        const QPointF p0 = mapToTarget(stroke.points.first(), targetRectInPixels);
        const QPointF p1 = mapToTarget(stroke.points.last(), targetRectInPixels);
        QLinearGradient grad(p0, p1);
        QColor c0 = stroke.color;
        if (c0.alpha() == 255) c0.setAlpha(215);
        QColor c1 = c0;
        c1.setAlpha(0);
        grad.setColorAt(0.0, c0);
        grad.setColorAt(1.0, c1);
        painter.fillRect(targetRectInPixels, grad);
        painter.restore();
        return;
    }
    if (stroke.tool == QLatin1String("Ink") && stroke.points.size() >= 2) {
        paintInkRibbon(painter, stroke, targetRectInPixels, stroke.color);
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
    if (stroke.tool == QLatin1String("Fill") && stroke.points.size() >= 2) {
        const QPointF p0 = mapToTarget(stroke.points.first(), targetRectInPixels);
        const QPointF p1 = mapToTarget(stroke.points.last(), targetRectInPixels);
        const QRectF fillRect = QRectF(p0, p1).normalized();
        painter.fillRect(fillRect.isEmpty() ? targetRectInPixels : fillRect, adjustedColor);
        painter.restore();
        return;
    }
    if (stroke.tool == QLatin1String("Gradient") && stroke.points.size() >= 2) {
        const QPointF p0 = mapToTarget(stroke.points.first(), targetRectInPixels);
        const QPointF p1 = mapToTarget(stroke.points.last(), targetRectInPixels);
        QLinearGradient grad(p0, p1);
        QColor c0 = adjustedColor;
        if (c0.alpha() == 255) c0.setAlpha(qRound(215.0 * opacity));
        QColor c1 = c0;
        c1.setAlpha(0);
        grad.setColorAt(0.0, c0);
        grad.setColorAt(1.0, c1);
        painter.fillRect(targetRectInPixels, grad);
        painter.restore();
        return;
    }
    if (stroke.tool == QLatin1String("Ink") && stroke.points.size() >= 2) {
        paintInkRibbon(painter, stroke, targetRectInPixels, adjustedColor);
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
