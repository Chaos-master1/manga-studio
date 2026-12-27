#pragma once

#include "VrmTypes.h"

#include <QString>
#include <QStringList>

namespace Render3D
{

/* Procedural 3D manga prop geometry generator producing clean VrmModel meshes
 * (with normals, UVs, and LT material roles) for instant scene staging without
 * external asset downloads: builtin://prop/<key>. */
class StagePropFactory
{
public:
    static QStringList availablePropKeys();
    static QString displayNameForKey(const QString &propKey);
    static VrmModel createProp(const QString &propKey);

    /* Wave 23: Full multi-element procedural 3D architectural manga stage sets (builtin://set/<key>) */
    static QStringList availableStageSetKeys();
    static QString displayNameForSetKey(const QString &setKey);
    static VrmModel createStageSet(const QString &setKey);
};

} // namespace Render3D
