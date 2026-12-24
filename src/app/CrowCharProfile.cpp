#include "CrowCharProfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

bool CrowCharProfile::saveProfile(
    const QString &filePath,
    const Panel3DCharacter &character,
    QString *errorOut)
{
    if (filePath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Empty .crowchar profile path.");
        return false;
    }

    QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());

    const QJsonObject root{
        {QStringLiteral("schema"), QStringLiteral("crowchar/1")},
        {QStringLiteral("displayName"), character.displayName},
        {QStringLiteral("baseVrmPath"), character.vrmFilePath},
        {QStringLiteral("characterVersionTag"), character.characterVersionTag},
        {QStringLiteral("defaultPose"), character.posePreset},
        {QStringLiteral("defaultExpression"), character.expressionPreset},
        {QStringLiteral("expressionWeight"), character.expressionWeight},
        {QStringLiteral("hairTintHex"), character.hairTintHex},
        {QStringLiteral("hairTintStrength"), std::clamp(character.hairTintStrength, 0.0, 1.0)},
        {QStringLiteral("clothTintHex"), character.clothTintHex},
        {QStringLiteral("clothTintStrength"), std::clamp(character.clothTintStrength, 0.0, 1.0)},
        {QStringLiteral("skinTintHex"), character.skinTintHex},
        {QStringLiteral("skinTintStrength"), std::clamp(character.skinTintStrength, 0.0, 1.0)},
        {QStringLiteral("outlineWidthScale"), std::clamp(character.outlineWidthScale, 0.4, 2.5)}
    };

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to write .crowchar file: %1").arg(filePath);
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

bool CrowCharProfile::loadProfile(
    const QString &filePath,
    Panel3DCharacter *outCharacter,
    QString *errorOut)
{
    if (!outCharacter || !QFileInfo::exists(filePath)) {
        if (errorOut) *errorOut = QStringLiteral(".crowchar profile not found: %1").arg(filePath);
        return false;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open .crowchar file: %1").arg(filePath);
        return false;
    }
    const QByteArray bytes = file.readAll();
    file.close();

    QJsonParseError err;
    const QJsonDocument jdoc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError || !jdoc.isObject()) {
        if (errorOut) *errorOut = QStringLiteral("Invalid .crowchar JSON: %1").arg(err.errorString());
        return false;
    }

    const QJsonObject root = jdoc.object();
    if (root[QStringLiteral("schema")].toString() != QLatin1String("crowchar/1")) {
        if (errorOut) *errorOut = QStringLiteral("Unsupported .crowchar schema.");
        return false;
    }

    outCharacter->crowCharPath = filePath;
    if (!root[QStringLiteral("displayName")].toString().isEmpty()) {
        outCharacter->displayName = root[QStringLiteral("displayName")].toString();
    }
    if (!root[QStringLiteral("baseVrmPath")].toString().isEmpty()) {
        outCharacter->vrmFilePath = root[QStringLiteral("baseVrmPath")].toString();
    }
    outCharacter->hairTintHex = root[QStringLiteral("hairTintHex")].toString();
    outCharacter->hairTintStrength = std::clamp(root[QStringLiteral("hairTintStrength")].toDouble(0.0), 0.0, 1.0);
    outCharacter->clothTintHex = root[QStringLiteral("clothTintHex")].toString();
    outCharacter->clothTintStrength = std::clamp(root[QStringLiteral("clothTintStrength")].toDouble(0.0), 0.0, 1.0);
    outCharacter->skinTintHex = root[QStringLiteral("skinTintHex")].toString();
    outCharacter->skinTintStrength = std::clamp(root[QStringLiteral("skinTintStrength")].toDouble(0.0), 0.0, 1.0);
    outCharacter->outlineWidthScale = std::clamp(root[QStringLiteral("outlineWidthScale")].toDouble(1.0), 0.4, 2.5);
    return true;
}
