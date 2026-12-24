#pragma once

#include "VrmTypes.h"

#include <QMap>
#include <QQuaternion>
#include <QString>
#include <vector>

namespace Render3D
{

/* NormalizedBoneRig implements the two-layer VRM 0.0 / VRM 1.0 humanoid rig abstraction:
 * - Captures initial world-rest orientations R_rest across every skeleton node on load.
 * - Normalizes humanoid bone keys (accepting both VRM 0.0 and VRM 1.0 aliases).
 * - Converts preset/UI/VRMA normalized local rotations R_norm into node-local rotations via:
 *       R_raw_local = inverse(R_parent_rest) * R_norm_local * R_bone_rest
 *   so VRM 0.0 (identity rest poses) and VRM 1.0 (unbaked non-identity rest poses)
 *   deform identically under the exact same Euler pose inputs. */
class NormalizedBoneRig
{
public:
    static QString canonicalBoneName(const QString &rawName);

    static void captureRestPose(VrmModel &model);

    static QQuaternion normalizedToRawLocalRotation(
        const VrmModel &model,
        int nodeIndex,
        const QQuaternion &normalizedLocalRotation);

    static void evaluateWorldMatrices(
        const VrmModel &model,
        const QMatrix4x4 &instanceWorldTransform,
        const QMap<QString, QQuaternion> &normalizedBoneRotations,
        std::vector<QMatrix4x4> &outWorldMatrices);
};

} // namespace Render3D
