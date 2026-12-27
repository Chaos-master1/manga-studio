#pragma once

#include "../DocumentModel.h"

#include <QColor>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>

namespace Blend2DCanvasBridge
{

struct BenchmarkResult
{
    bool jitActive = false;
    int strokeCount = 0;
    double blend2dMs = 0.0;
    double qpainterMs = 0.0;
    double speedupX = 1.0;
    int nonZeroPixels = 0;
    QString cpuArch;
};

/* Returns true when Blend2D is built with runtime JIT pipeline compilation (AsmJit AVX2/SSE4.2). */
bool isJitActive();

/* Returns concise runtime description (version, CPU arch, SIMD features). */
QString runtimeSummary();

/* Renders vector manga strokes onto a Format_ARGB32_Premultiplied QImage via Blend2D zero-copy JIT pipelines. */
bool renderStrokesToImage(
    QImage &targetArgb32Premul,
    const QList<StrokeNode> &strokes,
    const QRectF &targetRectPx,
    qreal pxPerMm = 0.0,
    int threadCount = 4);

/* Draws an angled uniform manga screentone dot screen inside clipRectPx via Blend2D. */
void paintHalftoneTone(
    QImage &targetArgb32Premul,
    const QRectF &clipRectPx,
    double pitchPx,
    double angleDeg,
    double density01,
    const QColor &inkColor = Qt::black);

/* Draws tapered radial Shuchu-sen focus speedlines around focusPx via Blend2D. */
void paintSpeedlines(
    QImage &targetArgb32Premul,
    const QRectF &panelRectPx,
    const QPointF &focusPx,
    int rayCount,
    double innerRadiusPx,
    double outerRadiusPx,
    const QColor &inkColor = Qt::black);

/* Benchmarks identical tapered G-Pen strokes rendered with Blend2D JIT vs QPainter. */
BenchmarkResult benchmarkAgainstQPainter(
    int width = 1024,
    int height = 1024,
    int strokeCount = 120);

} // namespace Blend2DCanvasBridge
