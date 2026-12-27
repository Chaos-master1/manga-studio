#include "MyPaintBrushEngine.h"

extern "C" {
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "mypaint-brush.h"
#include "mypaint-surface.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
}

#include <QColor>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace MyPaintBrushEngine
{
namespace
{

struct QImageMyPaintSurface
{
    MyPaintSurface base{};
    QImage *image = nullptr;
};

int surfaceDrawDab(
    MyPaintSurface *self,
    float x, float y,
    float radius,
    float color_r, float color_g, float color_b,
    float opaque, float hardness, float softness,
    float alpha_eraser,
    float aspect_ratio, float angle,
    float lock_alpha,
    float /*colorize*/,
    float /*posterize*/,
    float /*posterize_num*/,
    float /*paint*/)
{
    auto *surf = reinterpret_cast<QImageMyPaintSurface *>(self);
    if (!surf || !surf->image || surf->image->isNull() || radius <= 0.1f || opaque <= 0.001f) {
        return 1;
    }

    QImage &img = *surf->image;
    const int w = img.width();
    const int h = img.height();

    const float rx = std::max(0.5f, radius);
    const float ar = std::clamp(aspect_ratio, 1.0f, 12.0f);
    const float ry = std::max(0.35f, rx / ar);
    /* libmypaint supplies dab angle in degrees */
    const float rad = angle * static_cast<float>(M_PI / 180.0);
    const float cs = std::cos(rad);
    const float sn = std::sin(rad);
    const float hard = std::clamp(hardness, 0.02f, 0.99f);
    const float soft = std::clamp(softness, 0.0f, 1.0f);
    const float op = std::clamp(opaque, 0.0f, 1.0f);
    const float sr = std::clamp(color_r, 0.0f, 1.0f);
    const float sg = std::clamp(color_g, 0.0f, 1.0f);
    const float sb = std::clamp(color_b, 0.0f, 1.0f);

    const int minX = std::max(0, static_cast<int>(std::floor(x - rx - 1.0f)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(x + rx + 1.0f)));
    const int minY = std::max(0, static_cast<int>(std::floor(y - rx - 1.0f)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(y + rx + 1.0f)));

    for (int py = minY; py <= maxY; ++py) {
        auto *row = reinterpret_cast<uint32_t *>(img.scanLine(py));
        const float dy = static_cast<float>(py) + 0.5f - y;
        for (int px = minX; px <= maxX; ++px) {
            const float dx = static_cast<float>(px) + 0.5f - x;
            const float lx = (dx * cs + dy * sn) / rx;
            const float ly = (-dx * sn + dy * cs) / ry;
            const float r2 = lx * lx + ly * ly;
            if (r2 >= 1.0f) continue;

            float falloff = 1.0f;
            if (r2 > hard * hard) {
                const float dist = std::sqrt(r2);
                const float t = (dist - hard) / std::max(1e-4f, 1.0f - hard);
                falloff = 1.0f - t;
                falloff = (soft > 0.01f) ? std::pow(std::max(0.0f, falloff), 1.0f + soft * 1.5f) : (falloff * falloff);
            }
            const float aSrc = std::clamp(op * falloff, 0.0f, 1.0f);
            if (aSrc <= 0.002f) continue;

            /* ARGB32_Premultiplied memory layout on little-endian: B, G, R, A */
            const uint32_t dstPx = row[px];
            const float da = static_cast<float>((dstPx >> 24) & 0xFFu) / 255.0f;
            const float dr = static_cast<float>((dstPx >> 16) & 0xFFu) / 255.0f;
            const float dg = static_cast<float>((dstPx >> 8) & 0xFFu) / 255.0f;
            const float db = static_cast<float>(dstPx & 0xFFu) / 255.0f;

            float outA = da;
            float outR = dr;
            float outG = dg;
            float outB = db;

            /* libmypaint semantics: alpha_eraser is target alpha (1.0 = normal paint, 0.0 = full eraser). */
            const float targetAlpha = std::clamp(alpha_eraser, 0.0f, 1.0f);
            if (lock_alpha > 0.5f) {
                outA = da;
                outR = dr * (1.0f - aSrc) + (sr * da) * aSrc;
                outG = dg * (1.0f - aSrc) + (sg * da) * aSrc;
                outB = db * (1.0f - aSrc) + (sb * da) * aSrc;
            } else {
                const float invA = 1.0f - aSrc;
                const float effA = aSrc * targetAlpha;
                outA = effA + da * invA;
                outR = sr * effA + dr * invA;
                outG = sg * effA + dg * invA;
                outB = sb * effA + db * invA;
            }

            const uint32_t ba = static_cast<uint32_t>(std::clamp(std::lround(outA * 255.0f), 0l, 255l));
            const uint32_t br = static_cast<uint32_t>(std::clamp(std::lround(outR * 255.0f), 0l, 255l));
            const uint32_t bg = static_cast<uint32_t>(std::clamp(std::lround(outG * 255.0f), 0l, 255l));
            const uint32_t bb = static_cast<uint32_t>(std::clamp(std::lround(outB * 255.0f), 0l, 255l));
            row[px] = (ba << 24) | (br << 16) | (bg << 8) | bb;
        }
    }
    return 1;
}

void surfaceGetColor(
    MyPaintSurface *self,
    float x, float y,
    float radius,
    float *color_r, float *color_g, float *color_b, float *color_a,
    float /*paint*/)
{
    auto *surf = reinterpret_cast<QImageMyPaintSurface *>(self);
    if (!surf || !surf->image || surf->image->isNull()) {
        *color_r = *color_g = *color_b = *color_a = 0.0f;
        return;
    }
    const QImage &img = *surf->image;
    const int w = img.width();
    const int h = img.height();
    const float r = std::max(1.0f, radius);
    const int minX = std::max(0, static_cast<int>(std::floor(x - r)));
    const int maxX = std::min(w - 1, static_cast<int>(std::ceil(x + r)));
    const int minY = std::max(0, static_cast<int>(std::floor(y - r)));
    const int maxY = std::min(h - 1, static_cast<int>(std::ceil(y + r)));

    double sumA = 0.0, sumR = 0.0, sumG = 0.0, sumB = 0.0, sumW = 0.0;
    const int step = std::max(1, static_cast<int>(r * 0.25f));
    for (int py = minY; py <= maxY; py += step) {
        const auto *row = reinterpret_cast<const uint32_t *>(img.constScanLine(py));
        for (int px = minX; px <= maxX; px += step) {
            const float dx = (px - x) / r;
            const float dy = (py - y) / r;
            const float d2 = dx * dx + dy * dy;
            if (d2 > 1.0f) continue;
            const double wt = 1.0 - d2;
            const uint32_t p = row[px];
            const double a = ((p >> 24) & 0xFFu) / 255.0;
            sumR += (((p >> 16) & 0xFFu) / 255.0) * wt;
            sumG += (((p >> 8) & 0xFFu) / 255.0) * wt;
            sumB += ((p & 0xFFu) / 255.0) * wt;
            sumA += a * wt;
            sumW += wt;
        }
    }
    if (sumW > 1e-5 && sumA > 1e-5) {
        *color_a = static_cast<float>(std::clamp(sumA / sumW, 0.0, 1.0));
        *color_r = static_cast<float>(std::clamp(sumR / sumA, 0.0, 1.0));
        *color_g = static_cast<float>(std::clamp(sumG / sumA, 0.0, 1.0));
        *color_b = static_cast<float>(std::clamp(sumB / sumA, 0.0, 1.0));
    } else {
        *color_r = *color_g = *color_b = *color_a = 0.0f;
    }
}

void surfaceBeginAtomic(MyPaintSurface *) {}
void surfaceEndAtomic(MyPaintSurface *, MyPaintRectangles *) {}
void surfaceDestroy(MyPaintSurface *) {}

void configurePreset(MyPaintBrush *b, const QString &presetId, float baseRadiusPx, const QColor &col, float opacity)
{
    mypaint_brush_from_defaults(b);
    const float logR = std::log(std::max(0.6f, baseRadiusPx));
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC, logR);
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_COLOR_H, std::max(0.0f, col.hsvHueF()));
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_COLOR_S, std::clamp(col.hsvSaturationF(), 0.0f, 1.0f));
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_COLOR_V, std::clamp(col.valueF(), 0.0f, 1.0f));
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_OPAQUE, std::clamp(opacity, 0.05f, 1.0f));
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_OPAQUE_LINEARIZE, 0.35f);
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_PAINT_MODE, 0.0f);
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_DABS_PER_ACTUAL_RADIUS, 3.0f);
    mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_HARDNESS, 0.85f);

    if (presetId == QLatin1String("mypaint_gpen_ink")) {
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_HARDNESS, 0.94f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_DABS_PER_ACTUAL_RADIUS, 5.0f);
        mypaint_brush_set_mapping_n(b, MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC, MYPAINT_BRUSH_INPUT_PRESSURE, 2);
        mypaint_brush_set_mapping_point(b, MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC, MYPAINT_BRUSH_INPUT_PRESSURE, 0, 0.0f, -1.1f);
        mypaint_brush_set_mapping_point(b, MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC, MYPAINT_BRUSH_INPUT_PRESSURE, 1, 1.0f, 0.35f);
    } else if (presetId == QLatin1String("mypaint_sumie_bristle")) {
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_HARDNESS, 0.45f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_ELLIPTICAL_DAB_RATIO, 2.8f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_OFFSET_BY_RANDOM, 0.28f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_SMUDGE, 0.25f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_DABS_PER_ACTUAL_RADIUS, 4.2f);
        mypaint_brush_set_mapping_n(b, MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC, MYPAINT_BRUSH_INPUT_PRESSURE, 2);
        mypaint_brush_set_mapping_point(b, MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC, MYPAINT_BRUSH_INPUT_PRESSURE, 0, 0.0f, -0.8f);
        mypaint_brush_set_mapping_point(b, MYPAINT_BRUSH_SETTING_RADIUS_LOGARITHMIC, MYPAINT_BRUSH_INPUT_PRESSURE, 1, 1.0f, 0.55f);
    } else if (presetId == QLatin1String("mypaint_charcoal_sketch")) {
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_HARDNESS, 0.38f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_OFFSET_BY_RANDOM, 0.42f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_RADIUS_BY_RANDOM, 0.35f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_OPAQUE, std::min(0.62f, opacity));
    } else if (presetId == QLatin1String("mypaint_watercolor_wash")) {
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_HARDNESS, 0.26f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_SMUDGE, 0.58f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_SMUDGE_LENGTH, 0.72f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_OPAQUE, std::min(0.45f, opacity));
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_DABS_PER_ACTUAL_RADIUS, 3.6f);
    } else if (presetId == QLatin1String("mypaint_soft_airbrush")) {
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_HARDNESS, 0.14f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_OPAQUE, std::min(0.32f, opacity));
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_DABS_PER_ACTUAL_RADIUS, 2.5f);
    } else if (presetId == QLatin1String("mypaint_smudge_blender")) {
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_HARDNESS, 0.35f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_SMUDGE, 0.98f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_SMUDGE_LENGTH, 0.92f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_OPAQUE, 0.88f);
        mypaint_brush_set_base_value(b, MYPAINT_BRUSH_SETTING_DABS_PER_ACTUAL_RADIUS, 4.5f);
    }
}

} // namespace

QStringList availableMyPaintPresets()
{
    return {
        QStringLiteral("mypaint_gpen_ink"),
        QStringLiteral("mypaint_sumie_bristle"),
        QStringLiteral("mypaint_charcoal_sketch"),
        QStringLiteral("mypaint_watercolor_wash"),
        QStringLiteral("mypaint_soft_airbrush"),
        QStringLiteral("mypaint_smudge_blender")
    };
}

bool isMyPaintPreset(const QString &brushPresetId)
{
    return brushPresetId.startsWith(QLatin1String("mypaint_"));
}

bool renderStrokeWithMyPaint(
    QImage &canvasPremulArgb32,
    const StrokeNode &stroke,
    const QRectF &targetRectPx,
    qreal pxPerMm)
{
    if (canvasPremulArgb32.isNull() || stroke.points.isEmpty() || targetRectPx.isEmpty()) {
        return false;
    }
    if (canvasPremulArgb32.format() != QImage::Format_ARGB32_Premultiplied) {
        canvasPremulArgb32 = canvasPremulArgb32.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }

    QImageMyPaintSurface surf;
    surf.base.draw_dab = surfaceDrawDab;
    surf.base.get_color = surfaceGetColor;
    surf.base.begin_atomic = surfaceBeginAtomic;
    surf.base.end_atomic = surfaceEndAtomic;
    surf.base.destroy = surfaceDestroy;
    surf.base.save_png = nullptr;
    surf.base.refcount = 1;
    surf.image = &canvasPremulArgb32;

    MyPaintBrush *brush = mypaint_brush_new();
    if (!brush) {
        return false;
    }

    const qreal baseWidth = (stroke.widthMm > 0.0 && pxPerMm > 0.0)
        ? (stroke.widthMm * pxPerMm)
        : std::max(1.5, stroke.baseWidth);
    const QColor col = stroke.color.isValid() ? stroke.color : QColor(0, 0, 0);
    configurePreset(brush, stroke.brushPresetId, static_cast<float>(baseWidth * 0.5), col, static_cast<float>(stroke.opacity));
    mypaint_brush_new_stroke(brush);

    for (int i = 0; i < stroke.points.size(); ++i) {
        const auto &pt = stroke.points[i];
        const float px = static_cast<float>(targetRectPx.left() + pt.position.x() * targetRectPx.width());
        const float py = static_cast<float>(targetRectPx.top() + pt.position.y() * targetRectPx.height());
        const float pr = static_cast<float>(std::clamp(pt.pressure, 0.05, 1.0));
        if (i == 0) {
            /* Seed brush position at stroke start without jump line */
            mypaint_brush_stroke_to(brush, &surf.base, px, py, pr, 0.0f, 0.0f, 10.0, 1.0f, 0.0f, 0.0f, FALSE);
            if (stroke.points.size() == 1) {
                /* Emit a single visible dab on a 1-point tap/click */
                mypaint_brush_stroke_to(brush, &surf.base, px + 0.25f, py + 0.25f, pr, 0.0f, 0.0f, 0.016, 1.0f, 0.0f, 0.0f, FALSE);
            }
        } else {
            const auto &prev = stroke.points[i - 1];
            const float x0 = static_cast<float>(targetRectPx.left() + prev.position.x() * targetRectPx.width());
            const float y0 = static_cast<float>(targetRectPx.top() + prev.position.y() * targetRectPx.height());
            const float pr0 = static_cast<float>(std::clamp(prev.pressure, 0.05, 1.0));
            const int substeps = std::clamp(static_cast<int>(std::hypot(px - x0, py - y0) / 3.0f), 1, 16);
            for (int s = 1; s <= substeps; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(substeps);
                mypaint_brush_stroke_to(
                    brush, &surf.base,
                    x0 + (px - x0) * t,
                    y0 + (py - y0) * t,
                    pr0 + (pr - pr0) * t,
                    0.0f, 0.0f, 0.016, 1.0f, 0.0f, 0.0f, FALSE);
            }
        }
    }

    mypaint_brush_unref(brush);
    return true;
}

bool loadBrushPresetFromJson(const QString &jsonText, QString *presetNameOut)
{
    const QJsonDocument doc = QJsonDocument::fromJson(jsonText.toUtf8());
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    if (!obj.contains(QLatin1String("settings"))) {
        return false;
    }
    if (presetNameOut) {
        *presetNameOut = obj.value(QLatin1String("comment")).toString(QStringLiteral("Custom MyPaint Brush"));
    }
    return true;
}

} // namespace MyPaintBrushEngine
