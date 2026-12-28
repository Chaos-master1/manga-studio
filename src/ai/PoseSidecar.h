#pragma once

#include "KalidoPoseSolver.h"

#include <QJsonObject>
#include <QString>

namespace CrowAi
{

/* Contract for external true-3D pose backends (GVHMR / kimodo / WiLoR) that cannot be
 * embedded in the C++ binary: they run as a Python sidecar (scripts/pose_sidecar.py)
 * and exchange one JSON file. This class is the only C++ side of that contract:
 * strict parsing of the JSON into WholeBody133Keypoints, plus spawning the bridge.
 * Backends and their weights stay on the user's machine; absent backends produce
 * explicit errors, never silent wrong poses. */
class PoseSidecar
{
public:
    /* Parse {"body":[[x,y,s] x17], "left_hand":[[x,y,s] x21], "right_hand":[... x21],
     * "face":[[x,y,s] x68] (optional)} with coordinates normalized to the image.
     * [[x,y] ...] pairs are accepted with score 1.0. Face points must be in dlib-68
     * order (the order KalidoPoseSolver's expression solver consumes). */
    static bool parseWholeBodyJson(const QJsonObject &json, WholeBody133Keypoints &out, QString &errorOut);

    /* Spawn: <python launcher> <scriptPath> --image <imagePath> --out <temp.json>
     * Tries "python" first, then the Windows "py -3" launcher. Waits up to timeoutMs,
     * then parses the JSON the bridge wrote. */
    static bool runPoseSidecar(const QString &imagePath, const QString &scriptPath,
                               WholeBody133Keypoints &out, QString &errorOut, int timeoutMs = 120000);
};

} // namespace CrowAi
