#include "StrokeEngine.h"
#include "MyPaintBrushEngine.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QQueue>
#include <QtMath>

#include <clipper2/clipper.h>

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
    const qreal refDist = qMax(2.0, target.width() * (20.0 / 470.0));
    const qreal normalizedDist = qBound(0.0, dist / refDist, 1.0);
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
                    const QColor &color,
                    qreal pxPerMm)
{
    QColor effectiveColor = color;
    if (stroke.pressureOpacity && !stroke.points.isEmpty()) {
        qreal avgP = 0.0;
        for (const StrokePoint &pt : stroke.points) avgP += qBound(0.0, pt.pressure, 1.0);
        avgP /= stroke.points.size();
        effectiveColor.setAlphaF(effectiveColor.alphaF() * (0.20 + 0.80 * qPow(avgP, stroke.pressureCurve)));
    }
    const QPainterPath ribbonPath = StrokeEngine::buildRibbonPath(stroke, targetRectInPixels, pxPerMm);
    if (!ribbonPath.isEmpty()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(effectiveColor);
        painter.drawPath(ribbonPath);
        return;
    }
    /* Coincident-point fallback so degenerate 2-point taps still render visibly. */
    const StrokePoint &first = stroke.points.first();
    const qreal width = StrokeEngine::effectiveWidthFor(stroke, first.pressure, pxPerMm);
    QPen dotPen(effectiveColor, width);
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

void StrokeEngine::StrokeStabilizer::configureFromSmoothing(qreal smoothing01)
{
    const qreal s = qBound(0.0, smoothing01, 1.0);
    /* smoothing=0 -> snappy 12 Hz cutoff, stiffness 0.95; smoothing=1 -> velvety 0.9 Hz cutoff, stiffness 0.25 */
    const qreal cutoff = 12.0 * qPow(0.075, s);
    const qreal beta = 0.08 * (1.0 - 0.75 * s);
    const qreal spring = 0.95 - 0.70 * s;
    configure(cutoff, beta, spring);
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

QPolygonF StrokeEngine::buildRibbonPolygon(const StrokeNode &stroke, const QRectF &targetRectInPixels, qreal pxPerMm)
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
    const qreal minStepPx = qMax(0.05, 0.25 * (targetRectInPixels.width() / 470.0));
    for (const RibbonSample &s : samples) {
        if (clean.isEmpty()) {
            clean.push_back(s);
        } else {
            const QPointF d = s.pos - clean.back().pos;
            const qreal dist = qSqrt(d.x() * d.x() + d.y() * d.y());
            if (dist >= minStepPx) {
                totalLen += dist;
                clean.push_back({s.pos, s.pressure, totalLen});
            }
        }
    }
    if (clean.size() < 2 || totalLen < qMax(0.1, 0.5 * (targetRectInPixels.width() / 470.0))) {
        return empty;
    }

    const qreal taperDist = qMin(totalLen * 0.16, qMax(0.5, 18.0 * (targetRectInPixels.width() / 470.0)));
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

        qreal halfWidth = 0.5 * effectiveWidthFor(stroke, clean[i].pressure, pxPerMm) * taper;
        if (stroke.analogGrain > 0.001) {
            /* Wave 15C: Deterministic FastNoiseLite-style 2D value noise for organic G-pen / paper tooth */
            auto hash2 = [](int ix, int iy) -> qreal {
                quint32 h = static_cast<quint32>(ix) * 374761393u + static_cast<quint32>(iy) * 668265263u;
                h = (h ^ (h >> 13u)) * 1274126177u;
                return static_cast<qreal>((h ^ (h >> 16u)) & 0xFFFFu) / 65535.0;
            };
            const qreal freq = 0.35;
            const qreal gx = clean[i].pos.x() * freq;
            const qreal gy = clean[i].pos.y() * freq;
            const int ix = static_cast<int>(std::floor(gx));
            const int iy = static_cast<int>(std::floor(gy));
            const qreal fx = gx - ix;
            const qreal fy = gy - iy;
            const qreal sx = fx * fx * (3.0 - 2.0 * fx);
            const qreal sy = fy * fy * (3.0 - 2.0 * fy);
            const qreal n00 = hash2(ix, iy);
            const qreal n10 = hash2(ix + 1, iy);
            const qreal n01 = hash2(ix, iy + 1);
            const qreal n11 = hash2(ix + 1, iy + 1);
            const qreal noise01 = (n00 + (n10 - n00) * sx) * (1.0 - sy) + (n01 + (n11 - n01) * sx) * sy;
            const qreal grain = qBound(0.0, stroke.analogGrain, 1.0);
            const qreal leftMod  = 1.0 + (noise01 - 0.5) * 0.36 * grain;
            const qreal rightMod = 1.0 + (hash2(ix + 17, iy - 11) - 0.5) * 0.36 * grain;
            leftSide.push_back(clean[i].pos + normal * (halfWidth * leftMod));
            rightSide.push_back(clean[i].pos - normal * (halfWidth * rightMod));
        } else {
            leftSide.push_back(clean[i].pos + normal * halfWidth);
            rightSide.push_back(clean[i].pos - normal * halfWidth);
        }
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

QPainterPath StrokeEngine::buildRibbonPath(const StrokeNode &stroke, const QRectF &targetRectInPixels, qreal pxPerMm)
{
    const QPolygonF ribbon = buildRibbonPolygon(stroke, targetRectInPixels, pxPerMm);
    if (ribbon.size() < 3) {
        return QPainterPath();
    }

    /* Dissolve self-intersections (hairpin turns / loops) via Clipper2 NonZero union */
    constexpr double kScale = 100.0;
    Clipper2Lib::Path64 rawPath;
    rawPath.reserve(static_cast<size_t>(ribbon.size()));
    for (const QPointF &pt : ribbon) {
        rawPath.emplace_back(static_cast<int64_t>(std::llround(pt.x() * kScale)),
                             static_cast<int64_t>(std::llround(pt.y() * kScale)));
    }
    const Clipper2Lib::Paths64 subject{rawPath};
    const Clipper2Lib::Paths64 cleaned = Clipper2Lib::Union(subject, Clipper2Lib::FillRule::NonZero);

    QPainterPath out;
    out.setFillRule(Qt::OddEvenFill);
    if (!cleaned.empty()) {
        for (const Clipper2Lib::Path64 &poly : cleaned) {
            if (poly.size() < 3) continue;
            out.moveTo(static_cast<qreal>(poly[0].x) / kScale, static_cast<qreal>(poly[0].y) / kScale);
            for (size_t i = 1; i < poly.size(); ++i) {
                out.lineTo(static_cast<qreal>(poly[i].x) / kScale, static_cast<qreal>(poly[i].y) / kScale);
            }
            out.closeSubpath();
        }
    }
    if (out.isEmpty()) {
        out.setFillRule(Qt::WindingFill);
        out.addPolygon(ribbon);
        out.closeSubpath();
    }
    return out;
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

qreal StrokeEngine::effectiveWidthFor(const StrokeNode &stroke, qreal pressure, qreal pxPerMm)
{
    const qreal basePx = (stroke.widthMm > 0.0 && pxPerMm > 0.0) ? (stroke.widthMm * pxPerMm) : stroke.baseWidth;
    if (!stroke.pressureSize) {
        return qMax(0.0, basePx);
    }
    const qreal clamped = qBound(0.0, pressure, 1.0);
    const qreal curved = qPow(clamped, stroke.pressureCurve);
    const qreal floorF = qBound(0.05, stroke.minWidthFactor, 1.0);
    const qreal rangeF = qMax(0.0, 1.20 - floorF);
    return qMax(0.0, basePx) * (floorF + rangeF * curved);
}

void StrokeEngine::paintTo(QPainter &painter,
                           const StrokeNode &stroke,
                           const QRectF &targetRectInPixels,
                           qreal pxPerMm)
{
    if (stroke.points.isEmpty() || !targetRectInPixels.isValid()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    QColor liveBaseColor = stroke.color;
    if (stroke.opacity < 0.999) {
        liveBaseColor.setAlphaF(liveBaseColor.alphaF() * qBound(0.0, stroke.opacity, 1.0));
    }
    if (stroke.points.size() == 1) {
        const StrokePoint &only = stroke.points.first();
        const QPointF p = mapToTarget(only, targetRectInPixels);
        const qreal width = effectiveWidthFor(stroke, only.pressure, pxPerMm);
        QColor dotCol = liveBaseColor;
        if (stroke.pressureOpacity) {
            dotCol.setAlphaF(dotCol.alphaF() * (0.20 + 0.80 * qPow(qBound(0.0, only.pressure, 1.0), stroke.pressureCurve)));
        }
        QPen dotPen(dotCol, width);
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
    if (MyPaintBrushEngine::isMyPaintPreset(stroke.brushPresetId)) {
        const int bw = std::clamp(qRound(targetRectInPixels.width()), 2, 4096);
        const int bh = std::clamp(qRound(targetRectInPixels.height()), 2, 4096);
        QImage buf(bw, bh, QImage::Format_ARGB32_Premultiplied);
        buf.fill(Qt::transparent);
        MyPaintBrushEngine::renderStrokeWithMyPaint(buf, stroke, QRectF(0.0, 0.0, bw, bh), pxPerMm);
        painter.drawImage(targetRectInPixels, buf);
        painter.restore();
        return;
    }
    if (stroke.tool == QLatin1String("Ink") && stroke.points.size() >= 2) {
        if (stroke.brushPresetId == QLatin1String("organic_sumie")
            || stroke.brushPresetId == QLatin1String("dry_brush")) {
            const QImage stamp = renderOrganicBrushStamp(stroke, targetRectInPixels, pxPerMm);
            painter.drawImage(targetRectInPixels.topLeft(), stamp);
        } else {
            paintInkRibbon(painter, stroke, targetRectInPixels, liveBaseColor, pxPerMm);
        }
        painter.restore();
        return;
    }
    for (int index = 0; index < stroke.points.size() - 1; ++index) {
        const StrokePoint &a = stroke.points[index];
        const StrokePoint &b = stroke.points[index + 1];
        const qreal avgPressure = (a.pressure + b.pressure) * 0.5;
        const qreal vFactor = velocityFactor(a, b, targetRectInPixels);
        const qreal baseWidth = effectiveWidthFor(stroke, avgPressure, pxPerMm);
        const qreal width = baseWidth * vFactor;
        QColor segCol = liveBaseColor;
        if (stroke.pressureOpacity) {
            segCol.setAlphaF(segCol.alphaF() * (0.20 + 0.80 * qPow(qBound(0.0, avgPressure, 1.0), stroke.pressureCurve)));
        }
        QPen segPen(segCol, width);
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
                                      qreal opacity,
                                      qreal pxPerMm)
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
        const qreal width = effectiveWidthFor(stroke, only.pressure, pxPerMm);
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
    if (MyPaintBrushEngine::isMyPaintPreset(stroke.brushPresetId)) {
        const int bw = std::clamp(qRound(targetRectInPixels.width()), 2, 4096);
        const int bh = std::clamp(qRound(targetRectInPixels.height()), 2, 4096);
        QImage buf(bw, bh, QImage::Format_ARGB32_Premultiplied);
        buf.fill(Qt::transparent);
        StrokeNode sCopy = stroke;
        sCopy.opacity = qBound(0.0, stroke.opacity * opacity, 1.0);
        MyPaintBrushEngine::renderStrokeWithMyPaint(buf, sCopy, QRectF(0.0, 0.0, bw, bh), pxPerMm);
        painter.drawImage(targetRectInPixels, buf);
        painter.restore();
        return;
    }
    if (stroke.tool == QLatin1String("Ink") && stroke.points.size() >= 2) {
        if (stroke.brushPresetId == QLatin1String("organic_sumie")
            || stroke.brushPresetId == QLatin1String("dry_brush")) {
            StrokeNode sCopy = stroke;
            sCopy.color = adjustedColor;
            const QImage stamp = renderOrganicBrushStamp(sCopy, targetRectInPixels, pxPerMm);
            painter.drawImage(targetRectInPixels.topLeft(), stamp);
        } else {
            paintInkRibbon(painter, stroke, targetRectInPixels, adjustedColor, pxPerMm);
        }
        painter.restore();
        return;
    }
    for (int index = 0; index < stroke.points.size() - 1; ++index) {
        const StrokePoint &a = stroke.points[index];
        const StrokePoint &b = stroke.points[index + 1];
        const qreal avgPressure = (a.pressure + b.pressure) * 0.5;
        const qreal vFactor = velocityFactor(a, b, targetRectInPixels);
        const qreal baseWidth = effectiveWidthFor(stroke, avgPressure, pxPerMm);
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
                                 const QRectF &targetRectInPixels,
                                 qreal pxPerMm)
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
        const qreal width = effectiveWidthFor(stroke, only.pressure, pxPerMm);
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
        const qreal baseWidth = effectiveWidthFor(stroke, avgPressure, pxPerMm);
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
                                const QRectF &targetRectInPixels,
                                qreal pxPerMm)
{
    if (stroke.points.isEmpty() || !targetRectInPixels.isValid() || image.isNull()) {
        return;
    }
    if (image.format() == QImage::Format_ARGB32_Premultiplied
        && MyPaintBrushEngine::isMyPaintPreset(stroke.brushPresetId)) {
        MyPaintBrushEngine::renderStrokeWithMyPaint(image, stroke, targetRectInPixels, pxPerMm);
        return;
    }
    QPainter painter(&image);
    if (stroke.tool == QLatin1String("Eraser")) {
        paintEraserTo(painter, stroke, targetRectInPixels, pxPerMm);
    } else {
        paintTo(painter, stroke, targetRectInPixels, pxPerMm);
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

QImage StrokeEngine::smartGapClosingFill(
    const QImage &lineartRgba,
    const QPoint &seedPx,
    const QColor &fillColor,
    int gapCloseRadiusPx,
    int expandPx)
{
    if (lineartRgba.isNull() || lineartRgba.width() < 2 || lineartRgba.height() < 2) {
        return {};
    }
    const QImage src = lineartRgba.convertToFormat(QImage::Format_RGBA8888);
    const int w = src.width();
    const int h = src.height();
    const int sx = std::clamp(seedPx.x(), 0, w - 1);
    const int sy = std::clamp(seedPx.y(), 0, h - 1);
    const int r = std::clamp(gapCloseRadiusPx, 0, 12);
    const int exp = std::clamp(expandPx, 0, 6);
    const size_t n = static_cast<size_t>(w) * h;

    std::vector<uchar> ink(n, 0);
    for (int y = 0; y < h; ++y) {
        const uchar *row = src.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const int lum = (row[x * 4 + 0] * 299 + row[x * 4 + 1] * 587 + row[x * 4 + 2] * 114) / 1000;
            if (row[x * 4 + 3] > 64 && lum < 150) {
                ink[static_cast<size_t>(y) * w + x] = 1;
            }
        }
    }

    std::vector<uchar> closed = ink;
    if (r > 0) {
        std::vector<uchar> dil(n, 0);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                uchar hit = 0;
                const int y0 = std::max(0, y - r), y1 = std::min(h - 1, y + r);
                const int x0 = std::max(0, x - r), x1 = std::min(w - 1, x + r);
                for (int yy = y0; yy <= y1 && !hit; ++yy) {
                    const size_t off = static_cast<size_t>(yy) * w;
                    for (int xx = x0; xx <= x1; ++xx) {
                        if (ink[off + xx]) { hit = 1; break; }
                    }
                }
                dil[static_cast<size_t>(y) * w + x] = hit;
            }
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                uchar allSet = 1;
                const int y0 = std::max(0, y - r), y1 = std::min(h - 1, y + r);
                const int x0 = std::max(0, x - r), x1 = std::min(w - 1, x + r);
                for (int yy = y0; yy <= y1 && allSet; ++yy) {
                    const size_t off = static_cast<size_t>(yy) * w;
                    for (int xx = x0; xx <= x1; ++xx) {
                        if (!dil[off + xx]) { allSet = 0; break; }
                    }
                }
                closed[static_cast<size_t>(y) * w + x] = allSet;
            }
        }
    }

    std::vector<uchar> filled(n, 0);
    if (!closed[static_cast<size_t>(sy) * w + sx]) {
        QQueue<QPoint> q;
        q.enqueue(QPoint(sx, sy));
        filled[static_cast<size_t>(sy) * w + sx] = 1;
        while (!q.isEmpty()) {
            const QPoint p = q.dequeue();
            const int dx[4] = {-1, 1, 0, 0};
            const int dy[4] = {0, 0, -1, 1};
            for (int k = 0; k < 4; ++k) {
                const int nx = p.x() + dx[k];
                const int ny = p.y() + dy[k];
                if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
                const size_t ni = static_cast<size_t>(ny) * w + nx;
                if (!filled[ni] && !closed[ni]) {
                    filled[ni] = 1;
                    q.enqueue(QPoint(nx, ny));
                }
            }
        }
    }

    std::vector<uchar> finalMask = filled;
    if (exp > 0) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (filled[static_cast<size_t>(y) * w + x]) continue;
                const int y0 = std::max(0, y - exp), y1 = std::min(h - 1, y + exp);
                const int x0 = std::max(0, x - exp), x1 = std::min(w - 1, x + exp);
                uchar touch = 0;
                for (int yy = y0; yy <= y1 && !touch; ++yy) {
                    const size_t off = static_cast<size_t>(yy) * w;
                    for (int xx = x0; xx <= x1; ++xx) {
                        if (filled[off + xx]) { touch = 1; break; }
                    }
                }
                if (touch) finalMask[static_cast<size_t>(y) * w + x] = 1;
            }
        }
    }

    QImage out(w, h, QImage::Format_RGBA8888);
    out.fill(Qt::transparent);
    const uchar cr = static_cast<uchar>(fillColor.red());
    const uchar cg = static_cast<uchar>(fillColor.green());
    const uchar cb = static_cast<uchar>(fillColor.blue());
    const uchar ca = static_cast<uchar>(fillColor.alpha());
    for (int y = 0; y < h; ++y) {
        uchar *row = out.scanLine(y);
        for (int x = 0; x < w; ++x) {
            if (finalMask[static_cast<size_t>(y) * w + x]) {
                row[x * 4 + 0] = cr;
                row[x * 4 + 1] = cg;
                row[x * 4 + 2] = cb;
                row[x * 4 + 3] = ca;
            }
        }
    }
    return out;
}

QImage StrokeEngine::renderOrganicBrushStamp(
    const StrokeNode &stroke,
    const QRectF &targetRectInPixels,
    qreal pxPerMm)
{
    const int w = std::max(1, qRound(targetRectInPixels.width()));
    const int h = std::max(1, qRound(targetRectInPixels.height()));
    QImage out(w, h, QImage::Format_RGBA8888);
    out.fill(Qt::transparent);
    if (stroke.points.size() < 2) return out;

    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);

    const double grain = std::clamp(stroke.analogGrain, 0.05, 1.0);
    for (int i = 0; i < stroke.points.size() - 1; ++i) {
        const QPointF a = mapToTarget(stroke.points[i], targetRectInPixels) - targetRectInPixels.topLeft();
        const QPointF b = mapToTarget(stroke.points[i + 1], targetRectInPixels) - targetRectInPixels.topLeft();
        const double dist = std::hypot(b.x() - a.x(), b.y() - a.y());
        const int steps = std::max(1, static_cast<int>(std::ceil(dist / 1.5)));
        for (int s = 0; s <= steps; ++s) {
            const double t = static_cast<double>(s) / steps;
            const double pr = stroke.points[i].pressure * (1.0 - t) + stroke.points[i + 1].pressure * t;
            const double rad = std::max(0.6, effectiveWidthFor(stroke, pr, pxPerMm) * 0.5);
            const unsigned int seed = static_cast<unsigned int>((i * 73856093) ^ (s * 19349663));
            const double hVal = ((seed & 0xFFFFu) / 65535.0) * 2.0 - 1.0;
            const double rMod = rad * (1.0 + hVal * grain * 0.25);
            QColor col = stroke.color;
            col.setAlphaF(std::clamp(stroke.opacity * (0.78 + 0.22 * (1.0 - grain * std::abs(hVal))), 0.15, 1.0));
            p.setBrush(col);
            const QPointF pt = a * (1.0 - t) + b * t;
            p.drawEllipse(pt, rMod, rMod * (0.86 + 0.14 * pr));
        }
    }
    p.end();
    return out;
}
