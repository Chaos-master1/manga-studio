#pragma once

#include "../DocumentModel.h"

#include <QPainterPath>
#include <QPolygonF>

class QImage;
class QPainter;
class QRectF;

namespace StrokeEngine
{

/* Lightweight zero-dependency C++20 One-Euro + Spring-Mass stroke stabilizer
 * (implements the ink-stroke-modeler algorithm cleanly without pulling abseil-cpp). */
class StrokeStabilizer
{
public:
    void reset();
    void configure(qreal minCutoffHz, qreal beta, qreal springStiffness = 0.55);
    void configureFromSmoothing(qreal smoothing01);
    QPointF filter(const QPointF &rawPos, qreal dtSeconds = 1.0 / 120.0);

private:
    static qreal smoothingFactor(qreal dt, qreal cutoffHz);

    bool m_initialized = false;
    qreal m_minCutoffHz = 3.5;
    qreal m_beta = 0.025;
    qreal m_dCutoffHz = 1.5;
    qreal m_springStiffness = 0.65;
    QPointF m_prevFiltered;
    QPointF m_prevDeriv;
};

QRectF boundingBox(const StrokeNode &stroke);

/* Builds a variable-width Tapered Ribbon polygon for Ink G-pen strokes
 * using interpolated per-point pressure + entry/exit nib taper. */
QPolygonF buildRibbonPolygon(const StrokeNode &stroke, const QRectF &targetRectInPixels, qreal pxPerMm = 0.0);

/* Builds a Clipper2-cleaned non-self-intersecting QPainterPath for Ink G-pen strokes
 * (dissolves hairpin/loop self-intersections cleanly). */
QPainterPath buildRibbonPath(const StrokeNode &stroke, const QRectF &targetRectInPixels, qreal pxPerMm = 0.0);

void paintTo(QPainter &painter,
             const StrokeNode &stroke,
             const QRectF &targetRectInPixels,
             qreal pxPerMm = 0.0);

void paintToWithOpacity(QPainter &painter,
                        const StrokeNode &stroke,
                        const QRectF &targetRectInPixels,
                        qreal opacity,
                        qreal pxPerMm = 0.0);

void paintEraserTo(QPainter &painter,
                   const StrokeNode &stroke,
                   const QRectF &targetRectInPixels,
                   qreal pxPerMm = 0.0);

void paintToImage(QImage &image,
                  const StrokeNode &stroke,
                  const QRectF &targetRectInPixels,
                  qreal pxPerMm = 0.0);

qreal effectiveWidthFor(const StrokeNode &stroke, qreal pressure, qreal pxPerMm = 0.0);

QList<StrokePoint> simplify(const QList<StrokePoint> &points, qreal tolerance);
StrokeNode simplifyStroke(const StrokeNode &stroke, qreal tolerance);
qreal perpendicularDistanceSquared(const QPointF &p, const QPointF &a, const QPointF &b);

/* Wave 27: Morphological Gap-Closing Smart Bucket Fill (seals micro-gaps up to 2*gapCloseRadiusPx
 * and expands under anti-aliased ink pixels to prevent white halos). */
QImage smartGapClosingFill(
    const QImage &lineartRgba,
    const QPoint &seedPx,
    const QColor &fillColor,
    int gapCloseRadiusPx = 3,
    int expandPx = 1);

/* Wave 27: libmypaint-inspired organic dry-brush / sumi-e dab stamper. */
QImage renderOrganicBrushStamp(
    const StrokeNode &stroke,
    const QRectF &targetRectInPixels,
    qreal pxPerMm = 0.0);

}
