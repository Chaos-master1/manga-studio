#pragma once

#include "PoseEngine.h"
#include "VrmTypes.h"
#include "../app/DocumentModel.h"

#include <QImage>
#include <QList>
#include <QString>
#include <vector>

namespace Render3D
{

struct VectorLineArtParams
{
    float creaseAngleDeg = 50.0f;
    bool includeSilhouettes = true;
    bool includeCreases = true;
    bool includeMaterialBorders = true;
    bool depthOcclusionTest = true;
    float minStrokeLengthPx = 5.0f;
    float baseInkWidthMm = 0.42f;
};

struct VectorLineArtResult
{
    bool success = false;
    QList<StrokeNode> strokes;
    int silhouetteEdgeCount = 0;
    int creaseEdgeCount = 0;
    int chainedStrokeCount = 0;
    QString summary;
};

/* Wave 26C: TRUE Geometric 3D-to-Vector-Bezier Manga LineArt Extractor.
 * Computes view-dependent silhouettes, sharp creases, and open material borders
 * directly from posed/morphed/skinned 3D triangle topology, depth-culls against
 * the rendered depth buffer, chains adjacent edges into continuous polylines,
 * RDP-simplifies, and emits editable StrokeNodes with lighting-modulated G-Pen
 * pressure taper for Crow Studio's Clipper2 Vector Eraser & Node Editor. */
class VectorLineArtExtractor
{
public:
    static VectorLineArtResult extractFromScene(
        const std::vector<PosedCharacterInstance> &instances,
        const CameraMatrices &cam,
        const QVector3D &lightDirWorld,
        int widthPx,
        int heightPx,
        const QImage &depthMap = QImage(),
        const VectorLineArtParams &params = {});
};

} // namespace Render3D
