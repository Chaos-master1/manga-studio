#pragma once

#include "../DocumentModel.h"

#include <QList>

struct VectorEraseResult
{
    int strokesRemoved = 0;
    int strokesTrimmed = 0;
    int strokesSplit = 0;

    bool modified() const
    {
        return strokesRemoved > 0 || strokesTrimmed > 0 || strokesSplit > 0;
    }
};

/* Vector Erase-Up-To-Intersection powered by Clipper2 polygon inflation and
 * exact parametric polyline crossing computation. */
class VectorEraser
{
public:
    static VectorEraseResult eraseAtIntersection(
        QList<StrokeNode> &strokes,
        const StrokeNode &eraserStroke,
        qreal hitRadius = 0.014);
};
