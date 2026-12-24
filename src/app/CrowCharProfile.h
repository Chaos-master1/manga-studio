#pragma once

#include "DocumentModel.h"

#include <QString>

/* Non-destructive .crowchar character look profile preserving original .vrm geometry
 * while storing anime palette overrides (Hair/Cloth/Skin tints, outline weight, default pose). */
class CrowCharProfile
{
public:
    static bool saveProfile(
        const QString &filePath,
        const Panel3DCharacter &character,
        QString *errorOut = nullptr);

    static bool loadProfile(
        const QString &filePath,
        Panel3DCharacter *outCharacter,
        QString *errorOut = nullptr);
};
