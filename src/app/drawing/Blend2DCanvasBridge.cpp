#include "Blend2DCanvasBridge.h"
#include "StrokeEngine.h"

#include <blend2d/blend2d.h>

#include <QElapsedTimer>
#include <QPainter>
#include <QPolygonF>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Blend2DCanvasBridge
{

namespace
{

uint32_t toBlRgba32(const QColor &c)
{
    const QColor s = c.toRgb();
    return BLRgba32(
        static_cast<uint32_t>(std::clamp(s.red(), 0, 255)),
        static_cast<uint32_t>(std::clamp(s.green(), 0, 255)),
        static_cast<uint32_t>(std::clamp(s.blue(), 0, 255)),
        static_cast<uint32_t>(std::clamp(s.alpha(), 0, 255))).value;
}

bool ensurePremulTarget(QImage &img)
{
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
        return false;
    }
    if (img.format() != QImage::Format_ARGB32_Premultiplied) {
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    return true;
}

void appendPolygonToPath(BLPath &path, const QPolygonF &poly)
{
    if (poly.size() < 3) {
        return;
    }
    path.move_to(poly[0].x(), poly[0].y());
    for (int i = 1; i < poly.size(); ++i) {
        path.line_to(poly[i].x(), poly[i].y());
    }
    path.close();
}

void appendDryBrushDabs(BLContext &ctx, const StrokeNode &stroke, const QRectF &targetRect, qreal pxPerMm)
{
    if (stroke.points.isEmpty()) {
        return;
    }
    const uint32_t col = toBlRgba32(stroke.color.isValid() ? stroke.color : QColor(0, 0, 0));
    const double strokeOp = std::clamp(static_cast<double>(stroke.opacity), 0.0, 1.0);
    for (int i = 0; i < stroke.points.size(); ++i) {
        const auto &pt = stroke.points[i];
        const double px = targetRect.left() + pt.position.x() * targetRect.width();
        const double py = targetRect.top() + pt.position.y() * targetRect.height();
        const double r = std::max(0.8, static_cast<double>(StrokeEngine::effectiveWidthFor(stroke, pt.pressure, pxPerMm)) * 0.55);
        for (int b = 0; b < 5; ++b) {
            const uint32_t seed = static_cast<uint32_t>(i * 73856093 ^ b * 19349663);
            const double ang = static_cast<double>(seed % 360u) * (M_PI / 180.0);
            const double dist = r * 0.42 * (static_cast<double>((seed >> 8) % 100u) / 100.0);
            const double dr = r * (0.28 + 0.35 * (static_cast<double>((seed >> 16) % 100u) / 100.0));
            const double alpha = strokeOp * (0.55 + 0.40 * (static_cast<double>((seed >> 20) % 100u) / 100.0));
            ctx.set_global_alpha(alpha);
            ctx.fill_circle(px + std::cos(ang) * dist, py + std::sin(ang) * dist, dr, BLRgba32(col));
        }
    }
    ctx.set_global_alpha(1.0);
}

QList<StrokeNode> buildBenchmarkStrokes(int strokeCount)
{
    QList<StrokeNode> out;
    out.reserve(strokeCount);
    for (int s = 0; s < strokeCount; ++s) {
        StrokeNode st;
        st.tool = QStringLiteral("Ink");
        st.brushPresetId = QStringLiteral("g_pen");
        st.color = QColor(0, 0, 0);
        st.baseWidth = 2.6 + (s % 5) * 0.85;
        st.opacity = 1.0;
        const double phase = s * 0.23;
        const double yBase = 0.05 + 0.90 * (static_cast<double>(s) / std::max(1, strokeCount - 1));
        for (int p = 0; p < 18; ++p) {
            const double t = static_cast<double>(p) / 17.0;
            StrokePoint pt;
            pt.position = QPointF(
                0.04 + 0.92 * t,
                std::clamp(yBase + std::sin(t * M_PI * 2.0 + phase) * 0.035, 0.01, 0.99));
            pt.pressure = 0.25 + 0.75 * std::sin(t * M_PI);
            st.points.append(pt);
        }
        out.append(st);
    }
    return out;
}

int countNonZeroPixels(const QImage &img)
{
    int count = 0;
    const int w = img.width();
    const int h = img.height();
    for (int y = 0; y < h; ++y) {
        const auto *row = reinterpret_cast<const uint32_t *>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            if ((row[x] & 0xFF000000u) != 0u) {
                ++count;
            }
        }
    }
    return count;
}

} // namespace

bool isJitActive()
{
#ifdef BL_BUILD_NO_JIT
    return false;
#else
    BLRuntimeBuildInfo bi{};
    bi.reset();
    if (bl_runtime_query_info(BL_RUNTIME_INFO_TYPE_BUILD, &bi) != BL_SUCCESS) {
        return false;
    }
    return (bi.build_type == BL_RUNTIME_BUILD_TYPE_RELEASE || bi.build_type == BL_RUNTIME_BUILD_TYPE_DEBUG);
#endif
}

QString runtimeSummary()
{
    BLRuntimeBuildInfo bi{};
    bi.reset();
    bl_runtime_query_info(BL_RUNTIME_INFO_TYPE_BUILD, &bi);

    BLRuntimeSystemInfo si{};
    si.reset();
    bl_runtime_query_info(BL_RUNTIME_INFO_TYPE_SYSTEM, &si);

    QString arch = QStringLiteral("unknown");
    if (si.cpu_arch == BL_RUNTIME_CPU_ARCH_X86) {
        arch = QStringLiteral("x86_64");
    } else if (si.cpu_arch == BL_RUNTIME_CPU_ARCH_ARM) {
        arch = QStringLiteral("ARM64");
    }

    QString simd = QStringLiteral("SSE2");
    if (si.cpu_features & BL_RUNTIME_CPU_FEATURE_X86_AVX512) {
        simd = QStringLiteral("AVX-512");
    } else if (si.cpu_features & BL_RUNTIME_CPU_FEATURE_X86_AVX2) {
        simd = QStringLiteral("AVX2");
    } else if (si.cpu_features & BL_RUNTIME_CPU_FEATURE_X86_AVX) {
        simd = QStringLiteral("AVX");
    } else if (si.cpu_features & BL_RUNTIME_CPU_FEATURE_X86_SSE4_2) {
        simd = QStringLiteral("SSE4.2");
    }

    return QStringLiteral("Blend2D %1.%2.%3 · %4 %5 JIT (%6T)")
        .arg(bi.major_version)
        .arg(bi.minor_version)
        .arg(bi.patch_version)
        .arg(arch, simd)
        .arg(si.thread_count);
}

bool renderStrokesToImage(
    QImage &targetArgb32Premul,
    const QList<StrokeNode> &strokes,
    const QRectF &targetRectPx,
    qreal pxPerMm,
    int threadCount)
{
    if (!ensurePremulTarget(targetArgb32Premul)) {
        return false;
    }

    BLImage blImg;
    const BLResult res = blImg.create_from_data(
        targetArgb32Premul.width(),
        targetArgb32Premul.height(),
        BL_FORMAT_PRGB32,
        targetArgb32Premul.bits(),
        static_cast<intptr_t>(targetArgb32Premul.bytesPerLine()));
    if (res != BL_SUCCESS) {
        return false;
    }

    BLContextCreateInfo ci{};
    ci.reset();
    ci.thread_count = static_cast<uint32_t>(std::clamp(threadCount, 0, 8));
    BLContext ctx(blImg, ci);
    ctx.clip_to_rect(targetRectPx.left(), targetRectPx.top(), targetRectPx.width(), targetRectPx.height());

    for (const StrokeNode &stroke : strokes) {
        if (stroke.points.isEmpty()) {
            continue;
        }
        const bool isEraser = (stroke.tool.compare(QLatin1String("Eraser"), Qt::CaseInsensitive) == 0);
        ctx.set_comp_op(isEraser ? BL_COMP_OP_DST_OUT : BL_COMP_OP_SRC_OVER);
        ctx.set_global_alpha(isEraser ? 1.0 : std::clamp(static_cast<double>(stroke.opacity), 0.0, 1.0));

        if (!isEraser && stroke.brushPresetId == QLatin1String("organic_sumie")) {
            appendDryBrushDabs(ctx, stroke, targetRectPx, pxPerMm);
            continue;
        }

        const QColor color = isEraser
            ? QColor(0, 0, 0, 255)
            : (stroke.color.isValid() ? stroke.color : QColor(0, 0, 0));
        const uint32_t rgba = toBlRgba32(color);

        const bool isRibbonTool = isEraser
            || stroke.tool.compare(QLatin1String("Ink"), Qt::CaseInsensitive) == 0
            || stroke.tool.compare(QLatin1String("Marker"), Qt::CaseInsensitive) == 0;
        if (isRibbonTool) {
            const QPolygonF ribbon = StrokeEngine::buildRibbonPolygon(stroke, targetRectPx, pxPerMm);
            if (ribbon.size() >= 3) {
                BLPath path;
                appendPolygonToPath(path, ribbon);
                ctx.fill_path(path, BLRgba32(rgba));
                continue;
            }
        }

        /* Variable pressure/velocity segments for Pencil/Screentone; dot for 1-point tap */
        const double x0 = targetRectPx.left() + stroke.points[0].position.x() * targetRectPx.width();
        const double y0 = targetRectPx.top() + stroke.points[0].position.y() * targetRectPx.height();
        if (stroke.points.size() == 1) {
            const double r = std::max(0.75, static_cast<double>(StrokeEngine::effectiveWidthFor(stroke, stroke.points[0].pressure, pxPerMm)) * 0.5);
            ctx.fill_circle(x0, y0, r, BLRgba32(rgba));
        } else {
            ctx.set_stroke_caps(BL_STROKE_CAP_ROUND);
            ctx.set_stroke_join(BL_STROKE_JOIN_ROUND);
            const double baseOp = isEraser ? 1.0 : std::clamp(static_cast<double>(stroke.opacity), 0.0, 1.0);
            for (int i = 0; i < stroke.points.size() - 1; ++i) {
                const auto &a = stroke.points[i];
                const auto &b = stroke.points[i + 1];
                const double avgP = (a.pressure + b.pressure) * 0.5;
                const double segW = std::max(0.6, static_cast<double>(StrokeEngine::effectiveWidthFor(stroke, avgP, pxPerMm)));
                const double segOp = stroke.pressureOpacity
                    ? (baseOp * (0.20 + 0.80 * std::pow(std::clamp(avgP, 0.0, 1.0), stroke.pressureCurve)))
                    : baseOp;
                ctx.set_global_alpha(segOp);
                ctx.set_stroke_width(segW);
                ctx.stroke_line(
                    targetRectPx.left() + a.position.x() * targetRectPx.width(),
                    targetRectPx.top() + a.position.y() * targetRectPx.height(),
                    targetRectPx.left() + b.position.x() * targetRectPx.width(),
                    targetRectPx.top() + b.position.y() * targetRectPx.height(),
                    BLRgba32(rgba));
            }
        }
    }

    ctx.end();
    return true;
}

void paintHalftoneTone(
    QImage &targetArgb32Premul,
    const QRectF &clipRectPx,
    double pitchPx,
    double angleDeg,
    double density01,
    const QColor &inkColor)
{
    if (!ensurePremulTarget(targetArgb32Premul) || clipRectPx.isEmpty()) {
        return;
    }
    const double d = std::clamp(density01, 0.0, 1.0);
    if (d <= 0.01) {
        return;
    }
    const double pitch = std::max(3.0, pitchPx);
    const double radius = std::clamp(std::sqrt(d) * 0.48 * pitch, 0.4, pitch * 0.52);

    BLImage blImg;
    if (blImg.create_from_data(
            targetArgb32Premul.width(),
            targetArgb32Premul.height(),
            BL_FORMAT_PRGB32,
            targetArgb32Premul.bits(),
            static_cast<intptr_t>(targetArgb32Premul.bytesPerLine())) != BL_SUCCESS) {
        return;
    }

    BLContextCreateInfo ci{};
    ci.reset();
    ci.thread_count = 4;
    BLContext ctx(blImg, ci);
    ctx.clip_to_rect(clipRectPx.left(), clipRectPx.top(), clipRectPx.width(), clipRectPx.height());

    const double cx = clipRectPx.center().x();
    const double cy = clipRectPx.center().y();
    const double rad = angleDeg * (M_PI / 180.0);
    const double cs = std::cos(rad);
    const double sn = std::sin(rad);
    const double diag = std::hypot(clipRectPx.width(), clipRectPx.height()) * 0.6;
    const int n = static_cast<int>(std::ceil(diag / pitch)) + 1;

    BLPath dots;
    for (int gy = -n; gy <= n; ++gy) {
        const double ly = gy * pitch;
        for (int gx = -n; gx <= n; ++gx) {
            const double lx = gx * pitch;
            const double px = cx + lx * cs - ly * sn;
            const double py = cy + lx * sn + ly * cs;
            if (px < clipRectPx.left() - pitch || px > clipRectPx.right() + pitch ||
                py < clipRectPx.top() - pitch || py > clipRectPx.bottom() + pitch) {
                continue;
            }
            dots.add_circle(BLCircle(px, py, radius));
        }
    }
    ctx.fill_path(dots, BLRgba32(toBlRgba32(inkColor)));
    ctx.end();
}

void paintSpeedlines(
    QImage &targetArgb32Premul,
    const QRectF &panelRectPx,
    const QPointF &focusPx,
    int rayCount,
    double innerRadiusPx,
    double outerRadiusPx,
    const QColor &inkColor)
{
    if (!ensurePremulTarget(targetArgb32Premul) || panelRectPx.isEmpty() || rayCount <= 0) {
        return;
    }
    BLImage blImg;
    if (blImg.create_from_data(
            targetArgb32Premul.width(),
            targetArgb32Premul.height(),
            BL_FORMAT_PRGB32,
            targetArgb32Premul.bits(),
            static_cast<intptr_t>(targetArgb32Premul.bytesPerLine())) != BL_SUCCESS) {
        return;
    }

    BLContextCreateInfo ci{};
    ci.reset();
    ci.thread_count = 4;
    BLContext ctx(blImg, ci);
    ctx.clip_to_rect(panelRectPx.left(), panelRectPx.top(), panelRectPx.width(), panelRectPx.height());

    BLPath rays;
    const double baseInner = std::max(10.0, innerRadiusPx);
    const double baseOuter = std::max(baseInner + 20.0, outerRadiusPx);
    for (int i = 0; i < rayCount; ++i) {
        const uint32_t h1 = static_cast<uint32_t>(i * 2654435761u);
        const double jitter = (static_cast<double>(h1 % 100u) / 100.0 - 0.5) * 0.032;
        const double ang = (2.0 * M_PI * i) / std::max(1, rayCount) + jitter;
        const double rIn = baseInner * (0.82 + 0.38 * (static_cast<double>((h1 >> 8) % 100u) / 100.0));
        const double halfW = 0.004 + 0.013 * (static_cast<double>((h1 >> 16) % 100u) / 100.0);

        const double tipX = focusPx.x() + std::cos(ang) * rIn;
        const double tipY = focusPx.y() + std::sin(ang) * rIn;
        const double outAX = focusPx.x() + std::cos(ang - halfW) * baseOuter;
        const double outAY = focusPx.y() + std::sin(ang - halfW) * baseOuter;
        const double outBX = focusPx.x() + std::cos(ang + halfW) * baseOuter;
        const double outBY = focusPx.y() + std::sin(ang + halfW) * baseOuter;

        rays.move_to(tipX, tipY);
        rays.line_to(outAX, outAY);
        rays.line_to(outBX, outBY);
        rays.close();
    }
    ctx.fill_path(rays, BLRgba32(toBlRgba32(inkColor)));
    ctx.end();
}

BenchmarkResult benchmarkAgainstQPainter(int width, int height, int strokeCount)
{
    BenchmarkResult res;
    res.jitActive = isJitActive();
    res.strokeCount = strokeCount;
    res.cpuArch = runtimeSummary();

    const QList<StrokeNode> strokes = buildBenchmarkStrokes(strokeCount);
    const QRectF rect(0.0, 0.0, width, height);

    /* Warmup Blend2D JIT pipeline once so benchmark reflects steady-state interactive drawing. */
    QImage warm(width, height, QImage::Format_ARGB32_Premultiplied);
    warm.fill(Qt::transparent);
    renderStrokesToImage(warm, strokes.mid(0, std::min(16, strokeCount)), rect, 0.0, 4);

    QImage blCanvas(width, height, QImage::Format_ARGB32_Premultiplied);
    blCanvas.fill(Qt::transparent);
    QElapsedTimer tBl;
    tBl.start();
    renderStrokesToImage(blCanvas, strokes, rect, 0.0, 4);
    res.blend2dMs = static_cast<double>(tBl.nsecsElapsed()) / 1.0e6;
    res.nonZeroPixels = countNonZeroPixels(blCanvas);

    QImage qpCanvas(width, height, QImage::Format_ARGB32_Premultiplied);
    qpCanvas.fill(Qt::transparent);
    QElapsedTimer tQp;
    tQp.start();
    {
        QPainter qp(&qpCanvas);
        qp.setRenderHint(QPainter::Antialiasing, true);
        for (const StrokeNode &st : strokes) {
            StrokeEngine::paintTo(qp, st, rect, 0.0);
        }
    }
    res.qpainterMs = static_cast<double>(tQp.nsecsElapsed()) / 1.0e6;
    res.speedupX = (res.blend2dMs > 0.01) ? (res.qpainterMs / res.blend2dMs) : 1.0;
    return res;
}

} // namespace Blend2DCanvasBridge
