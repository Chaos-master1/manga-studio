#pragma once

#include "VrmTypes.h"

#include <QMap>
#include <QStringList>
#include <QVector3D>

namespace Render3D
{

enum class SculptBrushType
{
    Grab = 0,
    Smooth = 1,
    Inflate = 2,
    Pinch = 3,
    Crease = 4
};

struct SculptStrokeParams
{
    SculptBrushType brush = SculptBrushType::Grab;
    QVector3D center = QVector3D(0.0f, 0.0f, 0.0f);
    QVector3D delta = QVector3D(0.0f, 0.0f, 0.0f);
    float radiusM = 0.08f;
    float strength = 0.65f;
    bool symmetryX = true;
};

/* Wave 34: Direct 3D Mesh Sculpting Kernel for Character Forge v5.0.
 * Supports Grab, Smooth, Inflate, Pinch, and Crease brushes with smooth cosine-squared
 * falloff, optional Mirror-X symmetry, and automatic smooth normal recomputation. */
class MeshSculptKernel
{
public:
    static int applyBrushStroke(VrmPrimitive &prim, const SculptStrokeParams &params);
    /* Wave 39: Angle-weighted seam-welded outline normal baker (eliminates split-edge hull seams). */
    static void computeSmoothOutlineNormals(VrmPrimitive &prim);
};

/* Wave 34: Standard 52-channel Apple ARKit FACS Blendshape Rig & VRM 1.0 mapper. */
class ArkitBlendshapeRig
{
public:
    static QStringList canonical52Channels();
    static QMap<QString, float> mapArkitToVrmExpressions(const QMap<QString, float> &arkitWeights);
};

} // namespace Render3D
