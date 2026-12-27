#include "CrowCharProfile.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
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
        {QStringLiteral("lookCharacterId"), character.lookCharacterId},
        {QStringLiteral("defaultPose"), character.posePreset},
        {QStringLiteral("defaultExpression"), character.expressionPreset},
        {QStringLiteral("expressionWeight"), character.expressionWeight},
        {QStringLiteral("handPoseLeft"), character.handPoseLeft},
        {QStringLiteral("handPoseRight"), character.handPoseRight},
        {QStringLiteral("hairTintHex"), character.hairTintHex},
        {QStringLiteral("hairTintStrength"), std::clamp(character.hairTintStrength, 0.0, 1.0)},
        {QStringLiteral("clothTintHex"), character.clothTintHex},
        {QStringLiteral("clothTintStrength"), std::clamp(character.clothTintStrength, 0.0, 1.0)},
        {QStringLiteral("skinTintHex"), character.skinTintHex},
        {QStringLiteral("skinTintStrength"), std::clamp(character.skinTintStrength, 0.0, 1.0)},
        {QStringLiteral("outlineWidthScale"), std::clamp(character.outlineWidthScale, 0.4, 2.5)}
    };
    QJsonObject mutableRoot = root;
    if (!character.expressionWeights.isEmpty()) {
        QJsonObject ew;
        for (auto it = character.expressionWeights.cbegin(); it != character.expressionWeights.cend(); ++it) {
            ew.insert(it.key(), it.value());
        }
        mutableRoot.insert(QStringLiteral("expressionWeights"), ew);
    }

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open .crowchar file for atomic write: %1").arg(filePath);
        return false;
    }
    const QByteArray bytes = QJsonDocument(mutableRoot).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (errorOut) *errorOut = QStringLiteral("Failed to commit .crowchar file: %1").arg(filePath);
        return false;
    }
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
    auto readStr = [&](const char *k, const QString &cur) {
        return root.contains(QString::fromLatin1(k)) ? root[QString::fromLatin1(k)].toString(cur) : cur;
    };
    outCharacter->displayName = readStr("displayName", outCharacter->displayName);
    outCharacter->vrmFilePath = readStr("baseVrmPath", outCharacter->vrmFilePath);
    if (root.contains(QStringLiteral("characterVersionTag"))) {
        outCharacter->characterVersionTag = root[QStringLiteral("characterVersionTag")].toString();
    }
    if (root.contains(QStringLiteral("lookCharacterId"))) {
        outCharacter->lookCharacterId = root[QStringLiteral("lookCharacterId")].toString();
    }
    outCharacter->posePreset = readStr("defaultPose", outCharacter->posePreset);
    outCharacter->expressionPreset = readStr("defaultExpression", outCharacter->expressionPreset);
    outCharacter->expressionWeight = root.contains(QStringLiteral("expressionWeight"))
        ? root[QStringLiteral("expressionWeight")].toDouble(outCharacter->expressionWeight) : outCharacter->expressionWeight;
    outCharacter->handPoseLeft = readStr("handPoseLeft", outCharacter->handPoseLeft);
    outCharacter->handPoseRight = readStr("handPoseRight", outCharacter->handPoseRight);
    outCharacter->hairTintHex = readStr("hairTintHex", outCharacter->hairTintHex);
    outCharacter->hairTintStrength = std::clamp(root.value("hairTintStrength").toDouble(outCharacter->hairTintStrength), 0.0, 1.0);
    outCharacter->clothTintHex = readStr("clothTintHex", outCharacter->clothTintHex);
    outCharacter->clothTintStrength = std::clamp(root.value("clothTintStrength").toDouble(outCharacter->clothTintStrength), 0.0, 1.0);
    outCharacter->skinTintHex = readStr("skinTintHex", outCharacter->skinTintHex);
    outCharacter->skinTintStrength = std::clamp(root.value("skinTintStrength").toDouble(outCharacter->skinTintStrength), 0.0, 1.0);
    outCharacter->outlineWidthScale = std::clamp(root.value("outlineWidthScale").toDouble(outCharacter->outlineWidthScale), 0.4, 2.5);
    if (root.contains(QStringLiteral("expressionWeights")) && root.value(QStringLiteral("expressionWeights")).isObject()) {
        outCharacter->expressionWeights.clear();
        const QJsonObject ew = root.value(QStringLiteral("expressionWeights")).toObject();
        for (auto it = ew.constBegin(); it != ew.constEnd(); ++it) {
            outCharacter->expressionWeights.insert(it.key(), it.value().toDouble(0.0));
        }
    }
    return true;
}

QJsonObject CrowCharProfile::characterToSnapshotJson(const Panel3DCharacter &ch)
{
    QJsonObject o;
    o["id"] = ch.id;
    o["displayName"] = ch.displayName;
    o["vrmFilePath"] = ch.vrmFilePath;
    o["characterVersionTag"] = ch.characterVersionTag;
    o["lookCharacterId"] = ch.lookCharacterId;
    o["crowCharPath"] = ch.crowCharPath;
    o["posePreset"] = ch.posePreset;
    o["expressionPreset"] = ch.expressionPreset;
    o["expressionWeight"] = ch.expressionWeight;
    o["handPoseLeft"] = ch.handPoseLeft;
    o["handPoseRight"] = ch.handPoseRight;
    o["hairTintHex"] = ch.hairTintHex;
    o["hairTintStrength"] = ch.hairTintStrength;
    o["clothTintHex"] = ch.clothTintHex;
    o["clothTintStrength"] = ch.clothTintStrength;
    o["skinTintHex"] = ch.skinTintHex;
    o["skinTintStrength"] = ch.skinTintStrength;
    o["outlineWidthScale"] = ch.outlineWidthScale;
    if (!ch.expressionWeights.isEmpty()) {
        QJsonObject ew;
        for (auto it = ch.expressionWeights.cbegin(); it != ch.expressionWeights.cend(); ++it) ew[it.key()] = it.value();
        o["expressionWeights"] = ew;
    }
    return o;
}

Panel3DCharacter CrowCharProfile::characterFromSnapshotJson(const QJsonObject &o)
{
    Panel3DCharacter ch;
    ch.id = o.value("id").toString();
    ch.displayName = o.value("displayName").toString();
    ch.vrmFilePath = o.value("vrmFilePath").toString();
    ch.characterVersionTag = o.value("characterVersionTag").toString();
    ch.lookCharacterId = o.value("lookCharacterId").toString();
    ch.crowCharPath = o.value("crowCharPath").toString();
    ch.posePreset = o.value("posePreset").toString(QStringLiteral("Neutral"));
    ch.expressionPreset = o.value("expressionPreset").toString(QStringLiteral("Neutral"));
    ch.expressionWeight = o.value("expressionWeight").toDouble(0.0);
    ch.handPoseLeft = o.value("handPoseLeft").toString(QStringLiteral("Relaxed"));
    ch.handPoseRight = o.value("handPoseRight").toString(QStringLiteral("Relaxed"));
    ch.hairTintHex = o.value("hairTintHex").toString();
    ch.hairTintStrength = o.value("hairTintStrength").toDouble(0.0);
    ch.clothTintHex = o.value("clothTintHex").toString();
    ch.clothTintStrength = o.value("clothTintStrength").toDouble(0.0);
    ch.skinTintHex = o.value("skinTintHex").toString();
    ch.skinTintStrength = o.value("skinTintStrength").toDouble(0.0);
    ch.outlineWidthScale = o.value("outlineWidthScale").toDouble(1.0);
    const QJsonObject ew = o.value("expressionWeights").toObject();
    for (auto it = ew.constBegin(); it != ew.constEnd(); ++it) {
        ch.expressionWeights.insert(it.key(), it.value().toDouble(0.0));
    }
    return ch;
}

const CharacterCard *CrowCharProfile::findLookCard(const ProjectDocument &doc, const Panel3DCharacter &ch)
{
    if (!ch.lookCharacterId.isEmpty()) {
        for (const CharacterCard &c : doc.cast) {
            if (c.id == ch.lookCharacterId) return &c;
        }
    }
    if (!ch.crowCharPath.isEmpty()) {
        for (const CharacterCard &c : doc.cast) {
            if (!c.vrmFilePath.isEmpty() && c.vrmFilePath == ch.vrmFilePath && !ch.vrmFilePath.startsWith(QLatin1String("builtin://"))) {
                return &c;
            }
        }
    }
    return nullptr;
}

bool CrowCharProfile::hasNewerLookVersion(const ProjectDocument &doc, const Panel3DCharacter &ch)
{
    const CharacterCard *card = findLookCard(doc, ch);
    if (!card || card->lookHistory.isEmpty()) return false;
    return card->lookHistory.last().versionTag != ch.characterVersionTag;
}
