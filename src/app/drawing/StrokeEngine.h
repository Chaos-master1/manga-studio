#pragma once

#include "../DocumentModel.h"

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
QPolygonF buildRibbonPolygon(const StrokeNode &stroke, const QRectF &targetRectInPixels);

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

QList<StrokePoint> simplify(const QList<StrokePoint> &points, qreal tolerance);
StrokeNode simplifyStroke(const StrokeNode &stroke, qreal tolerance);
qreal perpendicularDistanceSquared(const QPointF &p, const QPointF &a, const QPointF &b);

}
