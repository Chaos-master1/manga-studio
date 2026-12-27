#pragma once

#include "../DocumentModel.h"

#include <QImage>
#include <QRectF>
#include <QString>
#include <QStringList>

namespace MyPaintBrushEngine
{

/* Returns the 6 studio presets powered by vendored pure-C mypaint/libmypaint. */
QStringList availableMyPaintPresets();

/* Returns true if brushPresetId should be routed through libmypaint. */
bool isMyPaintPreset(const QString &brushPresetId);

/* Renders a pressure-sensitive stroke onto a Format_ARGB32_Premultiplied QImage using
 * official libmypaint (real dab engine + true canvas-sampling pigment smudge). */
bool renderStrokeWithMyPaint(
    QImage &canvasPremulArgb32,
    const StrokeNode &stroke,
    const QRectF &targetRectPx,
    qreal pxPerMm = 0.0);

/* Parses a .myb JSON preset string using Qt QJsonDocument (zero json-c dependency). */
bool loadBrushPresetFromJson(const QString &jsonText, QString *presetNameOut = nullptr);

} // namespace MyPaintBrushEngine
