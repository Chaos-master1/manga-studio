#pragma once

#include "DocumentModel.h"

#include <QString>
#include <QJsonObject>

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

    static QJsonObject characterToSnapshotJson(const Panel3DCharacter &ch);
    static Panel3DCharacter characterFromSnapshotJson(const QJsonObject &obj);
    static const CharacterCard *findLookCard(const ProjectDocument &doc, const Panel3DCharacter &ch);
    static bool hasNewerLookVersion(const ProjectDocument &doc, const Panel3DCharacter &ch);
};
