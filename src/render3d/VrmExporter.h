#pragma once

#include "VrmTypes.h"

#include <QByteArray>
#include <QString>

namespace Render3D
{

/* Standards-compliant glTF 2.0 + VRM 1.0 (VRMC_vrm / VRMC_materials_mtoon / VRMC_springBone)
 * binary (.vrm / .glb) exporter for Crow Character Forge models. */
class VrmExporter
{
public:
    static QByteArray serializeVrm1Glb(const VrmModel &model, QString *errorOut = nullptr);
    static bool exportVrm1(const VrmModel &model, const QString &filePath, QString *errorOut = nullptr);
};

} // namespace Render3D
