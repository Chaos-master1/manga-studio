#pragma once

#include "VrmTypes.h"

#include <QByteArray>
#include <QString>

namespace Render3D
{

class GlbVrmLoader
{
public:
    static VrmModel loadFromFile(const QString &filePath);
    static VrmModel loadFromMemory(const QByteArray &glbBytes,
                                   const QString &virtualName = QStringLiteral("memory.vrm"),
                                   const QString &baseDir = QString());

    /* Wave 43: fastgltf-validated fast entry point (falls back cleanly for full VRM 0.0/1.0 extensions). */
    static VrmModel loadFromMemoryFast(const QByteArray &glbBytes,
                                       const QString &virtualName = QStringLiteral("memory.vrm"),
                                       const QString &baseDir = QString());

    /* Built-in stylized anime-proportion 3D mannequin with full VRM humanoid rig
     * so Crow Studio works immediately on launch with zero external downloads. */
    static VrmModel createProceduralMannequin();

    /* Generates compact, valid GLB binaries for automated VRM 0.0 & VRM 1.0 unit tests
     * (including non-identity authoring rest rotations on VRM 1.0). */
    static QByteArray buildMinimalTestVrmBytes(bool vrm1);
};

} // namespace Render3D
