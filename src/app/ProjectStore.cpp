#include "ProjectStore.h"

#include "core/log/StudioLog.h"
#include "provider/ProviderTypes.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace
{
QJsonObject serializeBalloon(const SpeechBalloonNode &balloon);
QJsonObject serializeObject(const SceneObjectNode &object);
QJsonObject serializePanel(const PanelNode &panel);
QJsonObject serializeLayer(const LayerNode &layer);
QJsonObject serializePage(const PageNode &page);
QJsonObject serializeCharacter(const CharacterCard &character);
QJsonObject serializeMaterial(const MaterialCard &material);
QJsonObject serializeAssistJob(const AssistJobCard &job);
QJsonObject serializeSnapshot(const SnapshotCard &snapshot);
QJsonObject serializeViewState(const StudioViewState &view);
QJsonObject serializeStrokePoint(const StrokePoint &point);
QJsonObject serializeStroke(const StrokeNode &stroke);
QJsonObject serializeMaterialAsset(const MaterialAsset &asset);
MaterialAsset deserializeMaterialAsset(const QJsonObject &json);
QJsonObject serializeAssistJobFull(const AssistJob &job);
AssistJob deserializeAssistJobFull(const QJsonObject &json);

PanelNode deserializePanel(const QJsonObject &json);
PageNode deserializePage(const QJsonObject &json);
SpeechBalloonNode deserializeBalloon(const QJsonObject &json);
SceneObjectNode deserializeObject(const QJsonObject &json);
LayerNode deserializeLayer(const QJsonObject &json);
CharacterCard deserializeCharacter(const QJsonObject &json);
MaterialCard deserializeMaterial(const QJsonObject &json);
AssistJobCard deserializeAssistJob(const QJsonObject &json);
SnapshotCard deserializeSnapshot(const QJsonObject &json);
StudioViewState deserializeViewState(const QJsonObject &json);
StrokePoint deserializeStrokePoint(const QJsonObject &json);
StrokeNode deserializeStroke(const QJsonObject &json);

QJsonObject serializeBalloon(const SpeechBalloonNode &balloon)
{
    return {
        {"id", balloon.id},
        {"label", balloon.label},
        {"text", balloon.text},
        {"x", balloon.normalizedRect.x()},
        {"y", balloon.normalizedRect.y()},
        {"width", balloon.normalizedRect.width()},
        {"height", balloon.normalizedRect.height()},
        {"tailX", balloon.tailAnchor.x()},
        {"tailY", balloon.tailAnchor.y()},
        {"styleName", balloon.styleName},
        {"styleLibraryId", balloon.styleLibraryId},
        {"styleCustomized", balloon.styleCustomized},
        {"borderWidthOverride", balloon.borderWidthOverride},
        {"cornerRadiusOverride", balloon.cornerRadiusOverride},
        {"shapeOverride", balloon.shapeOverride},
        {"tailPositionOverride", balloon.tailPositionOverride},
        {"tailSizeOverride", balloon.tailSizeOverride},
        {"dashedOverride", balloon.dashedOverride},
        {"dashedOverrideSet", balloon.dashedOverrideSet},
        {"fillColorOverride", balloon.fillColorOverride},
        {"borderColorOverride", balloon.borderColorOverride},
        {"textStyleLibraryId", balloon.textStyleLibraryId},
        {"textCustomized", balloon.textCustomized},
        {"textFontFamilyOverride", balloon.textFontFamilyOverride},
        {"textFontSizeOverride", balloon.textFontSizeOverride},
        {"textBoldOverride", balloon.textBoldOverride},
        {"textBoldOverrideSet", balloon.textBoldOverrideSet},
        {"textItalicOverride", balloon.textItalicOverride},
        {"textItalicOverrideSet", balloon.textItalicOverrideSet},
        {"textColorOverride", balloon.textColorOverride},
        {"textLetterSpacingOverride", balloon.textLetterSpacingOverride}
    };
}

SpeechBalloonNode deserializeBalloon(const QJsonObject &json)
{
    SpeechBalloonNode balloon;
    balloon.id = json["id"].toString();
    balloon.label = json["label"].toString();
    balloon.text = json["text"].toString();
    balloon.normalizedRect = QRectF(
        json["x"].toDouble(),
        json["y"].toDouble(),
        json["width"].toDouble(),
        json["height"].toDouble());
    balloon.tailAnchor = QPointF(json["tailX"].toDouble(), json["tailY"].toDouble());
    balloon.styleName = json["styleName"].toString();
    balloon.styleLibraryId = json["styleLibraryId"].toString();
    balloon.styleCustomized = json["styleCustomized"].toBool(false);
    balloon.borderWidthOverride = json["borderWidthOverride"].toDouble(-1.0);
    balloon.cornerRadiusOverride = json["cornerRadiusOverride"].toDouble(-1.0);
    balloon.shapeOverride = json["shapeOverride"].toInt(-1);
    balloon.tailPositionOverride = json["tailPositionOverride"].toInt(-1);
    balloon.tailSizeOverride = json["tailSizeOverride"].toDouble(-1.0);
    balloon.dashedOverride = json["dashedOverride"].toBool(false);
    balloon.dashedOverrideSet = json["dashedOverrideSet"].toBool(false);
    balloon.fillColorOverride = json["fillColorOverride"].toString();
    balloon.borderColorOverride = json["borderColorOverride"].toString();
    balloon.textStyleLibraryId = json["textStyleLibraryId"].toString();
    balloon.textCustomized = json["textCustomized"].toBool(false);
    balloon.textFontFamilyOverride = json["textFontFamilyOverride"].toString();
    balloon.textFontSizeOverride = json["textFontSizeOverride"].toInt(-1);
    balloon.textBoldOverride = json["textBoldOverride"].toBool(false);
    balloon.textBoldOverrideSet = json["textBoldOverrideSet"].toBool(false);
    balloon.textItalicOverride = json["textItalicOverride"].toBool(false);
    balloon.textItalicOverrideSet = json["textItalicOverrideSet"].toBool(false);
    balloon.textColorOverride = json["textColorOverride"].toString();
    balloon.textLetterSpacingOverride = json["textLetterSpacingOverride"].toDouble(-999.0);
    return balloon;
}

QJsonObject serializeObject(const SceneObjectNode &object)
{
    QJsonObject o;
    o["id"] = object.id;
    o["label"] = object.label;
    o["category"] = object.category;
    o["x"] = object.normalizedRect.x();
    o["y"] = object.normalizedRect.y();
    o["width"] = object.normalizedRect.width();
    o["height"] = object.normalizedRect.height();
    o["layerName"] = object.layerName;
    o["sourceName"] = object.sourceName;
    o["depth"] = object.depth;
    o["rotation"] = object.rotation;
    o["scale"] = object.scale;
    o["opacity"] = object.opacity;
    o["materialAssetId"] = object.materialAssetId;
    o["snappedToEdge"] = object.snappedToEdge;
    return o;
}

SceneObjectNode deserializeObject(const QJsonObject &json)
{
    SceneObjectNode object;
    object.id = json["id"].toString();
    object.label = json["label"].toString();
    object.category = json["category"].toString();
    object.normalizedRect = QRectF(
        json["x"].toDouble(),
        json["y"].toDouble(),
        json["width"].toDouble(),
        json["height"].toDouble());
    object.layerName = json["layerName"].toString();
    object.sourceName = json["sourceName"].toString();
    object.depth = json["depth"].toInt();
    object.rotation = json["rotation"].toDouble();
    object.scale = json["scale"].toDouble(1.0);
    object.opacity = json["opacity"].toDouble(1.0);
    object.materialAssetId = json["materialAssetId"].toString();
    object.snappedToEdge = json["snappedToEdge"].toBool();
    return object;
}

QJsonObject serializePanel(const PanelNode &panel)
{
    QJsonArray balloons;
    for (const SpeechBalloonNode &balloon : panel.balloons) {
        balloons.append(serializeBalloon(balloon));
    }

    QJsonArray objects;
    for (const SceneObjectNode &object : panel.objects) {
        objects.append(serializeObject(object));
    }

    QJsonArray strokes;
    for (const StrokeNode &stroke : panel.strokes) {
        strokes.append(serializeStroke(stroke));
    }

    return {
        {"id", panel.id},
        {"label", panel.label},
        {"x", panel.normalizedRect.x()},
        {"y", panel.normalizedRect.y()},
        {"width", panel.normalizedRect.width()},
        {"height", panel.normalizedRect.height()},
        {"beat", panel.beat},
        {"camera", panel.camera},
        {"dialogue", panel.dialogue},
        {"finishHint", panel.finishHint},
        {"tonePreset", panel.tonePreset},
        {"toneStyleLibraryId", panel.toneStyleLibraryId},
        {"toneCustomized", panel.toneCustomized},
        {"toneDensity", panel.toneDensity},
        {"toneAngle", panel.toneAngle},
        {"toneScale", panel.toneScale},
        {"toneColor", panel.toneColor},
        {"balloons", balloons},
        {"objects", objects},
        {"strokes", strokes},
        {"notes", panel.notes},
        {"compositionHint", panel.compositionHint}
    };
}

PanelNode deserializePanel(const QJsonObject &json)
{
    PanelNode panel;
    panel.id = json["id"].toString();
    panel.label = json["label"].toString();
    panel.normalizedRect = QRectF(
        json["x"].toDouble(),
        json["y"].toDouble(),
        json["width"].toDouble(),
        json["height"].toDouble());
    panel.beat = json["beat"].toString();
    panel.camera = json["camera"].toString();
    panel.dialogue = json["dialogue"].toString();
    panel.finishHint = json["finishHint"].toString();
    panel.tonePreset = json["tonePreset"].toString("None");
    panel.toneStyleLibraryId = json["toneStyleLibraryId"].toString();
    panel.toneCustomized = json["toneCustomized"].toBool(false);
    panel.toneDensity = json["toneDensity"].toDouble(-1.0);
    panel.toneAngle = json["toneAngle"].toDouble(-1.0);
    panel.toneScale = json["toneScale"].toDouble(-1.0);
    panel.toneColor = json["toneColor"].toString();
    for (const QJsonValue &value : json["balloons"].toArray()) {
        panel.balloons.append(deserializeBalloon(value.toObject()));
    }
    for (const QJsonValue &value : json["objects"].toArray()) {
        panel.objects.append(deserializeObject(value.toObject()));
    }
    if (json.contains("strokes")) {
        for (const QJsonValue &value : json["strokes"].toArray()) {
            panel.strokes.append(deserializeStroke(value.toObject()));
        }
    }
    panel.notes = json["notes"].toString();
    panel.compositionHint = json["compositionHint"].toString();
    return panel;
}

QJsonObject serializeLayer(const LayerNode &layer)
{
    return {
        {"name", layer.name},
        {"visible", layer.visible}
    };
}

LayerNode deserializeLayer(const QJsonObject &json)
{
    LayerNode layer;
    layer.name = json["name"].toString();
    layer.visible = json["visible"].toBool(true);
    return layer;
}

void ensureLayer(PageNode &page, const QString &layerName, bool visible)
{
    for (const LayerNode &layer : page.layers) {
        if (layer.name == layerName) {
            return;
        }
    }
    page.layers.prepend({layerName, visible});
}

QJsonObject serializePage(const PageNode &page)
{
    QJsonArray panels;
    for (const PanelNode &panel : page.panels) {
        panels.append(serializePanel(panel));
    }

    QJsonArray layers;
    for (const LayerNode &layer : page.layers) {
        layers.append(serializeLayer(layer));
    }

    QJsonArray looseStrokes;
    for (const StrokeNode &stroke : page.looseStrokes) {
        looseStrokes.append(serializeStroke(stroke));
    }

    QJsonArray looseBalloons;
    for (const SpeechBalloonNode &balloon : page.looseBalloons) {
        looseBalloons.append(serializeBalloon(balloon));
    }

    return {
        {"id", page.id},
        {"title", page.title},
        {"templateLabel", page.templateLabel},
        {"templateLibraryId", page.templateLibraryId},
        {"templateCustomized", page.templateCustomized},
        {"notes", page.notes},
        {"panels", panels},
        {"layers", layers},
        {"looseStrokes", looseStrokes},
        {"looseBalloons", looseBalloons}
    };
}

PageNode deserializePage(const QJsonObject &json)
{
    PageNode page;
    page.id = json["id"].toString();
    page.title = json["title"].toString();
    page.templateLabel = json["templateLabel"].toString();
    page.templateLibraryId = json["templateLibraryId"].toString();
    page.templateCustomized = json["templateCustomized"].toBool(false);
    page.notes = json["notes"].toString();

    for (const QJsonValue &value : json["panels"].toArray()) {
        page.panels.append(deserializePanel(value.toObject()));
    }

    for (const QJsonValue &value : json["layers"].toArray()) {
        page.layers.append(deserializeLayer(value.toObject()));
    }
    ensureLayer(page, "Guides", true);

    if (json.contains("looseStrokes")) {
        for (const QJsonValue &value : json["looseStrokes"].toArray()) {
            page.looseStrokes.append(deserializeStroke(value.toObject()));
        }
    }
    if (json.contains("looseBalloons")) {
        for (const QJsonValue &value : json["looseBalloons"].toArray()) {
            page.looseBalloons.append(deserializeBalloon(value.toObject()));
        }
    }

    return page;
}

QJsonObject serializeProviderArtifactRef(const provider::ProviderArtifactRef &ref)
{
    QJsonObject o;
    o["id"] = ref.id;
    o["providerFamily"] = ref.providerFamily;
    o["artifactKind"] = ref.artifactKind;
    o["schemaId"] = ref.schemaId;
    o["blobId"] = ref.blobId;
    o["providerVersion"] = ref.providerVersion;
    o["createdAt"] = ref.createdAt.isValid() ? ref.createdAt.toString(Qt::ISODate) : QString();
    return o;
}

provider::ProviderArtifactRef deserializeProviderArtifactRef(const QJsonObject &json)
{
    provider::ProviderArtifactRef ref;
    ref.id = json["id"].toString();
    ref.providerFamily = json["providerFamily"].toString();
    ref.artifactKind = json["artifactKind"].toString();
    ref.schemaId = json["schemaId"].toString();
    ref.blobId = json["blobId"].toString();
    ref.providerVersion = json["providerVersion"].toString();
    const QString createdAtStr = json["createdAt"].toString();
    if (!createdAtStr.isEmpty())
        ref.createdAt = QDateTime::fromString(createdAtStr, Qt::ISODate);
    return ref;
}

QJsonObject serializeCharacterLockRecord(const CharacterLockRecord &record)
{
    QJsonObject o;
    o["id"] = record.id;
    o["version"] = record.version;
    o["approvedAt"] = record.approvedAt.isValid() ? record.approvedAt.toString(Qt::ISODate) : QString();
    o["approvedBy"] = record.approvedBy;
    o["lockNotes"] = record.lockNotes;
    QJsonArray ids;
    for (const QString &id : record.linkedProviderArtifactIds)
        ids.append(id);
    o["linkedProviderArtifactIds"] = ids;
    return o;
}

CharacterLockRecord deserializeCharacterLockRecord(const QJsonObject &json)
{
    CharacterLockRecord record;
    record.id = json["id"].toString();
    record.version = json["version"].toInt();
    const QString approvedAtStr = json["approvedAt"].toString();
    if (!approvedAtStr.isEmpty())
        record.approvedAt = QDateTime::fromString(approvedAtStr, Qt::ISODate);
    record.approvedBy = json["approvedBy"].toString();
    record.lockNotes = json["lockNotes"].toString();
    const QJsonArray ids = json["linkedProviderArtifactIds"].toArray();
    for (const QJsonValue &v : ids)
        record.linkedProviderArtifactIds.append(v.toString());
    return record;
}

QJsonObject serializeCharacterVersion(const CharacterVersion &version)
{
    QJsonObject o;
    o["id"] = version.id;
    o["version"] = version.version;
    o["conceptText"] = version.conceptText;
    o["structuredPromptText"] = version.structuredPromptText;
    o["negativePromptText"] = version.negativePromptText;
    o["approvalState"] = characterApprovalStateName(version.approvalState);
    /* Document model stores only the opaque id; the full ProviderArtifactRef
     * lives in the provider layer. See ProviderTypes.h / MASTER_PLAN.md. */
    o["providerArtifactId"] = version.providerArtifactId;
    o["createdAt"] = version.createdAt.isValid() ? version.createdAt.toString(Qt::ISODate) : QString();
    o["notes"] = version.notes;
    return o;
}

CharacterVersion deserializeCharacterVersion(const QJsonObject &json)
{
    CharacterVersion version;
    version.id = json["id"].toString();
    version.version = json["version"].toInt();
    version.conceptText = json["conceptText"].toString();
    version.structuredPromptText = json["structuredPromptText"].toString();
    version.negativePromptText = json["negativePromptText"].toString();
    version.approvalState = characterApprovalStateFromName(json["approvalState"].toString(), CharacterApprovalState::Concept);
    /* New format: opaque id string. Backward compat: older sessions stored a
     * nested providerArtifactRef object — fall back to its id if present so
     * legacy project files keep loading. */
    if (json.contains("providerArtifactId") && json["providerArtifactId"].isString()) {
        version.providerArtifactId = json["providerArtifactId"].toString();
    } else if (json.contains("providerArtifactRef") && json["providerArtifactRef"].isObject()) {
        const provider::ProviderArtifactRef legacy = deserializeProviderArtifactRef(json["providerArtifactRef"].toObject());
        version.providerArtifactId = legacy.id;
    }
    const QString createdAtStr = json["createdAt"].toString();
    if (!createdAtStr.isEmpty())
        version.createdAt = QDateTime::fromString(createdAtStr, Qt::ISODate);
    version.notes = json["notes"].toString();
    return version;
}

QJsonObject serializeCharacter(const CharacterCard &character)
{
    QJsonObject o;
    o["id"] = character.id;
    o["name"] = character.name;
    o["role"] = character.role;
    o["conceptText"] = character.conceptText;
    o["structuredPromptText"] = character.structuredPromptText;
    o["negativePromptText"] = character.negativePromptText;
    o["approvalState"] = characterApprovalStateName(character.approvalState);
    o["currentVersion"] = character.currentVersion;
    o["lockRecord"] = serializeCharacterLockRecord(character.lockRecord);
    QJsonArray refs;
    for (const QString &r : character.referenceImageRefs)
        refs.append(r);
    o["referenceImageRefs"] = refs;
    QJsonArray anchors;
    for (const QString &a : character.styleAnchors)
        anchors.append(a);
    o["styleAnchors"] = anchors;
    QJsonArray history;
    for (const CharacterVersion &v : character.history)
        history.append(serializeCharacterVersion(v));
    o["history"] = history;
    o["createdAt"] = character.createdAt.isValid() ? character.createdAt.toString(Qt::ISODate) : QString();
    o["updatedAt"] = character.updatedAt.isValid() ? character.updatedAt.toString(Qt::ISODate) : QString();
    o["source"] = character.source;
    o["tags"] = character.tags;
    return o;
}

CharacterCard deserializeCharacter(const QJsonObject &json)
{
    CharacterCard character;
    character.id = json["id"].toString();
    character.name = json["name"].toString();
    character.role = json["role"].toString();
    character.conceptText = json["conceptText"].toString();
    character.structuredPromptText = json["structuredPromptText"].toString();
    character.negativePromptText = json["negativePromptText"].toString();
    character.approvalState = characterApprovalStateFromName(json["approvalState"].toString(), CharacterApprovalState::Concept);
    character.currentVersion = json["currentVersion"].toInt(1);
    character.lockRecord = deserializeCharacterLockRecord(json["lockRecord"].toObject());
    const QJsonArray refs = json["referenceImageRefs"].toArray();
    for (const QJsonValue &v : refs)
        character.referenceImageRefs.append(v.toString());
    const QJsonArray anchors = json["styleAnchors"].toArray();
    for (const QJsonValue &v : anchors)
        character.styleAnchors.append(v.toString());
    const QJsonArray history = json["history"].toArray();
    for (const QJsonValue &v : history)
        character.history.append(deserializeCharacterVersion(v.toObject()));
    const QString createdAtStr = json["createdAt"].toString();
    if (!createdAtStr.isEmpty())
        character.createdAt = QDateTime::fromString(createdAtStr, Qt::ISODate);
    const QString updatedAtStr = json["updatedAt"].toString();
    if (!updatedAtStr.isEmpty())
        character.updatedAt = QDateTime::fromString(updatedAtStr, Qt::ISODate);
    character.source = json["source"].toString();
    character.tags = json["tags"].toString();
    return character;
}

QJsonObject serializeMaterial(const MaterialCard &material)
{
    QJsonObject o;
    o["id"] = material.id;
    o["name"] = material.name;
    o["category"] = material.category;
    o["source"] = material.source;
    o["sfxLibraryId"] = material.sfxLibraryId;
    o["sfxCustomized"] = material.sfxCustomized;
    o["sfxShapeOverride"] = material.sfxShapeOverride;
    o["sfxPrimaryColorOverride"] = material.sfxPrimaryColorOverride;
    o["sfxAccentColorOverride"] = material.sfxAccentColorOverride;
    o["sfxScaleOverride"] = material.sfxScaleOverride;
    o["sfxRotationOverride"] = material.sfxRotationOverride;
    return o;
}

MaterialCard deserializeMaterial(const QJsonObject &json)
{
    MaterialCard material;
    material.id = json["id"].toString();
    material.name = json["name"].toString();
    material.category = json["category"].toString();
    material.source = json["source"].toString();
    material.sfxLibraryId = json["sfxLibraryId"].toString();
    material.sfxCustomized = json["sfxCustomized"].toBool();
    material.sfxShapeOverride = json["sfxShapeOverride"].toInt(-1);
    material.sfxPrimaryColorOverride = json["sfxPrimaryColorOverride"].toString();
    material.sfxAccentColorOverride = json["sfxAccentColorOverride"].toString();
    material.sfxScaleOverride = json["sfxScaleOverride"].toDouble(-1.0);
    material.sfxRotationOverride = json["sfxRotationOverride"].toDouble(-360.0);
    return material;
}

QJsonObject serializeMaterialAsset(const MaterialAsset &asset)
{
    QJsonObject o;
    o["id"] = asset.id;
    o["name"] = asset.name;
    o["category"] = asset.category;
    o["source"] = asset.source;
    o["filePath"] = asset.filePath;
    o["tags"] = QJsonArray::fromStringList(asset.tags);
    o["defaultScale"] = asset.defaultScale;
    o["defaultRotation"] = asset.defaultRotation;
    o["defaultDepth"] = asset.defaultDepth;
    o["createdAt"] = asset.createdAt.isValid() ? asset.createdAt.toString(Qt::ISODate) : QString();
    return o;
}

MaterialAsset deserializeMaterialAsset(const QJsonObject &json)
{
    MaterialAsset asset;
    asset.id = json["id"].toString();
    asset.name = json["name"].toString();
    asset.category = json["category"].toString();
    asset.source = json["source"].toString();
    asset.filePath = json["filePath"].toString();
    for (const auto &v : json["tags"].toArray()) asset.tags.append(v.toString());
    asset.defaultScale = json["defaultScale"].toDouble(1.0);
    asset.defaultRotation = json["defaultRotation"].toDouble();
    asset.defaultDepth = json["defaultDepth"].toInt();
    const QString createdAtStr = json["createdAt"].toString();
    if (!createdAtStr.isEmpty())
        asset.createdAt = QDateTime::fromString(createdAtStr, Qt::ISODate);
    return asset;
}

QJsonObject serializeAssistJob(const AssistJobCard &job)
{
    return {
        {"name", job.name},
        {"state", job.state},
        {"summary", job.summary}
    };
}

AssistJobCard deserializeAssistJob(const QJsonObject &json)
{
    AssistJobCard job;
    job.name = json["name"].toString();
    job.state = json["state"].toString();
    job.summary = json["summary"].toString();
    return job;
}

QJsonObject serializeAssistRevision(const provider::AssistRevision &rev)
{
    QJsonObject o;
    o["id"] = rev.id;
    o["jobId"] = rev.jobId;
    o["providerFamily"] = rev.providerFamily;
    o["artifactKind"] = rev.artifactKind;
    o["blobId"] = rev.blobId;
    o["summary"] = rev.summary;
    o["createdAt"] = rev.createdAt.isValid() ? rev.createdAt.toString(Qt::ISODate) : QString();
    o["accepted"] = rev.accepted;
    return o;
}

provider::AssistRevision deserializeAssistRevision(const QJsonObject &json)
{
    provider::AssistRevision rev;
    rev.id = json["id"].toString();
    rev.jobId = json["jobId"].toString();
    rev.providerFamily = json["providerFamily"].toString();
    rev.artifactKind = json["artifactKind"].toString();
    rev.blobId = json["blobId"].toString();
    rev.summary = json["summary"].toString();
    const QString ts = json["createdAt"].toString();
    if (!ts.isEmpty()) rev.createdAt = QDateTime::fromString(ts, Qt::ISODate);
    rev.accepted = json["accepted"].toBool();
    return rev;
}

QJsonObject serializeCreditReservation(const CreditReservation &res)
{
    QJsonObject o;
    o["id"] = res.id;
    o["jobId"] = res.jobId;
    o["amountCents"] = res.amountCents;
    o["currency"] = res.currency;
    o["reservedAt"] = res.reservedAt.isValid() ? res.reservedAt.toString(Qt::ISODate) : QString();
    o["confirmed"] = res.confirmed;
    o["refunded"] = res.refunded;
    return o;
}

CreditReservation deserializeCreditReservation(const QJsonObject &json)
{
    CreditReservation res;
    res.id = json["id"].toString();
    res.jobId = json["jobId"].toString();
    res.amountCents = json["amountCents"].toInt();
    res.currency = json["currency"].toString();
    const QString ts = json["reservedAt"].toString();
    if (!ts.isEmpty()) res.reservedAt = QDateTime::fromString(ts, Qt::ISODate);
    res.confirmed = json["confirmed"].toBool();
    res.refunded = json["refunded"].toBool();
    return res;
}

QJsonObject serializeCreditTransaction(const CreditTransaction &tx)
{
    QJsonObject o;
    o["id"] = tx.id;
    o["reservationId"] = tx.reservationId;
    o["jobId"] = tx.jobId;
    o["type"] = tx.type;
    o["amountCents"] = tx.amountCents;
    o["currency"] = tx.currency;
    o["createdAt"] = tx.createdAt.isValid() ? tx.createdAt.toString(Qt::ISODate) : QString();
    o["notes"] = tx.notes;
    return o;
}

CreditTransaction deserializeCreditTransaction(const QJsonObject &json)
{
    CreditTransaction tx;
    tx.id = json["id"].toString();
    tx.reservationId = json["reservationId"].toString();
    tx.jobId = json["jobId"].toString();
    tx.type = json["type"].toString();
    tx.amountCents = json["amountCents"].toInt();
    tx.currency = json["currency"].toString();
    const QString ts = json["createdAt"].toString();
    if (!ts.isEmpty()) tx.createdAt = QDateTime::fromString(ts, Qt::ISODate);
    tx.notes = json["notes"].toString();
    return tx;
}

QJsonObject serializeAssistJobFull(const AssistJob &job)
{
    QJsonObject o;
    o["id"] = job.id;
    o["name"] = job.name;
    o["taskType"] = job.taskType;
    o["summary"] = job.summary;
    o["state"] = assistJobStateName(job.state);
    o["creditCostCents"] = job.creditCostCents;
    o["currency"] = job.currency;
    o["idempotencyKey"] = job.idempotencyKey;
    o["offeredRevision"] = serializeAssistRevision(job.offeredRevision);
    QJsonArray revs;
    for (const provider::AssistRevision &r : job.revisionHistory) revs.append(serializeAssistRevision(r));
    o["revisionHistory"] = revs;
    o["reservation"] = serializeCreditReservation(job.reservation);
    QJsonArray txs;
    for (const CreditTransaction &t : job.transactions) txs.append(serializeCreditTransaction(t));
    o["transactions"] = txs;
    o["createdAt"] = job.createdAt.isValid() ? job.createdAt.toString(Qt::ISODate) : QString();
    o["updatedAt"] = job.updatedAt.isValid() ? job.updatedAt.toString(Qt::ISODate) : QString();
    o["retryCount"] = job.retryCount;
    o["lastError"] = job.lastError;
    return o;
}

AssistJob deserializeAssistJobFull(const QJsonObject &json)
{
    AssistJob job;
    job.id = json["id"].toString();
    job.name = json["name"].toString();
    job.taskType = json["taskType"].toString();
    job.summary = json["summary"].toString();
    job.state = assistJobStateFromName(json["state"].toString());
    job.creditCostCents = json["creditCostCents"].toInt();
    job.currency = json["currency"].toString();
    job.idempotencyKey = json["idempotencyKey"].toString();
    job.offeredRevision = deserializeAssistRevision(json["offeredRevision"].toObject());
    for (const QJsonValue &v : json["revisionHistory"].toArray())
        job.revisionHistory.append(deserializeAssistRevision(v.toObject()));
    job.reservation = deserializeCreditReservation(json["reservation"].toObject());
    for (const QJsonValue &v : json["transactions"].toArray())
        job.transactions.append(deserializeCreditTransaction(v.toObject()));
    const QString ts1 = json["createdAt"].toString();
    if (!ts1.isEmpty()) job.createdAt = QDateTime::fromString(ts1, Qt::ISODate);
    const QString ts2 = json["updatedAt"].toString();
    if (!ts2.isEmpty()) job.updatedAt = QDateTime::fromString(ts2, Qt::ISODate);
    job.retryCount = json["retryCount"].toInt();
    job.lastError = json["lastError"].toString();
    return job;
}

QJsonObject serializeSnapshot(const SnapshotCard &snapshot)
{
    return {
        {"label", snapshot.label},
        {"state", snapshot.state},
        {"id", snapshot.id},
        {"description", snapshot.description},
        {"createdAt", snapshot.createdAt.isValid() ? snapshot.createdAt.toString(Qt::ISODate) : QString()},
        {"author", snapshot.author},
        {"pageCount", snapshot.pageCount},
        {"fileSizeBytes", snapshot.fileSizeBytes},
        {"checksum", snapshot.checksum}
    };
}

SnapshotCard deserializeSnapshot(const QJsonObject &json)
{
    SnapshotCard snapshot;
    snapshot.label = json["label"].toString();
    snapshot.state = json["state"].toString();
    snapshot.id = json["id"].toString();
    snapshot.description = json["description"].toString();
    const QString ts = json["createdAt"].toString();
    if (!ts.isEmpty()) snapshot.createdAt = QDateTime::fromString(ts, Qt::ISODate);
    snapshot.author = json["author"].toString();
    snapshot.pageCount = json["pageCount"].toInt();
    snapshot.fileSizeBytes = json["fileSizeBytes"].toVariant().toLongLong();
    snapshot.checksum = json["checksum"].toString();
    return snapshot;
}

QJsonObject serializeViewState(const StudioViewState &view)
{
    return {
        {"showBleed", view.showBleed},
        {"showSafe", view.showSafe},
        {"showHeading", view.showHeading},
        {"showRulers", view.showRulers},
        {"showGuides", view.showGuides},
        {"showPanelFrames", view.showPanelFrames},
        {"showDialogue", view.showDialogue},
        {"showTone", view.showTone},
        {"showCastLabels", view.showCastLabels}
    };
}

QJsonObject serializeStrokePoint(const StrokePoint &point)
{
    return {
        {"x", point.position.x()},
        {"y", point.position.y()},
        {"pressure", point.pressure}
    };
}

StrokePoint deserializeStrokePoint(const QJsonObject &json)
{
    StrokePoint point;
    point.position = QPointF(json["x"].toDouble(), json["y"].toDouble());
    point.pressure = json["pressure"].toDouble(1.0);
    return point;
}

QJsonObject serializeStroke(const StrokeNode &stroke)
{
    QJsonArray points;
    for (const StrokePoint &point : stroke.points) {
        points.append(serializeStrokePoint(point));
    }
    return {
        {"id", stroke.id},
        {"tool", stroke.tool},
        {"layerName", stroke.layerName},
        {"color", stroke.color.name(QColor::HexArgb)},
        {"baseWidth", stroke.baseWidth},
        {"points", points}
    };
}

StrokeNode deserializeStroke(const QJsonObject &json)
{
    StrokeNode stroke;
    stroke.id = json["id"].toString();
    stroke.tool = json["tool"].toString(QStringLiteral("Pencil"));
    stroke.layerName = json["layerName"].toString(QStringLiteral("Drawing"));
    stroke.color = QColor(json["color"].toString(QStringLiteral("#1a1410")));
    if (!stroke.color.isValid()) {
        stroke.color = QColor("#1a1410");
    }
    stroke.baseWidth = json["baseWidth"].toDouble(2.0);
    for (const QJsonValue &value : json["points"].toArray()) {
        stroke.points.append(deserializeStrokePoint(value.toObject()));
    }
    stroke.normalizedRect = json.contains("boundingBox")
        ? QRectF(json["boundingBox"].toObject()["x"].toDouble(),
                 json["boundingBox"].toObject()["y"].toDouble(),
                 json["boundingBox"].toObject()["width"].toDouble(),
                 json["boundingBox"].toObject()["height"].toDouble())
        : QRectF();
    return stroke;
}

StudioViewState deserializeViewState(const QJsonObject &json)
{
    StudioViewState view;
    if (!json.contains("showBleed")) {
        return view;
    }
    view.showBleed = json["showBleed"].toBool(true);
    view.showSafe = json["showSafe"].toBool(true);
    view.showHeading = json["showHeading"].toBool(true);
    view.showRulers = json["showRulers"].toBool(true);
    view.showGuides = json["showGuides"].toBool(true);
    view.showPanelFrames = json["showPanelFrames"].toBool(true);
    view.showDialogue = json["showDialogue"].toBool(true);
    view.showTone = json["showTone"].toBool(true);
    view.showCastLabels = json["showCastLabels"].toBool(true);
    return view;
}

} // anonymous namespace

QJsonObject serializeSnapshotManifest(const SnapshotManifest &manifest)
{
    QJsonArray snaps;
    for (const SnapshotCard &s : manifest.snapshots) {
        snaps.append(serializeSnapshot(s));
    }
    return {
        {"projectId", manifest.projectId},
        {"projectName", manifest.projectName},
        {"version", manifest.version},
        {"snapshots", snaps},
        {"maxRetained", manifest.maxRetained},
        {"lastPrunedAt", manifest.lastPrunedAt.isValid() ? manifest.lastPrunedAt.toString(Qt::ISODate) : QString()}
    };
}

SnapshotManifest deserializeSnapshotManifest(const QJsonObject &json)
{
    SnapshotManifest manifest;
    manifest.projectId = json["projectId"].toString();
    manifest.projectName = json["projectName"].toString();
    manifest.version = json["version"].toInt(1);
    manifest.maxRetained = json["maxRetained"].toInt(10);
    const QString ts = json["lastPrunedAt"].toString();
    if (!ts.isEmpty()) manifest.lastPrunedAt = QDateTime::fromString(ts, Qt::ISODate);
    for (const QJsonValue &v : json["snapshots"].toArray()) {
        manifest.snapshots.append(deserializeSnapshot(v.toObject()));
    }
    return manifest;
}

QJsonObject serializeDocument(const ProjectDocument &document)
{
    QJsonArray pages;
    for (const PageNode &page : document.pages) {
        pages.append(serializePage(page));
    }

    QJsonArray cast;
    for (const CharacterCard &character : document.cast) {
        cast.append(serializeCharacter(character));
    }

    QJsonArray materials;
    for (const MaterialCard &material : document.materials) {
        materials.append(serializeMaterial(material));
    }

    QJsonArray materialAssets;
    for (const MaterialAsset &asset : document.materialAssets) {
        materialAssets.append(serializeMaterialAsset(asset));
    }

    QJsonArray assistQueue;
    for (const AssistJobCard &job : document.assistQueue) {
        assistQueue.append(serializeAssistJob(job));
    }

    QJsonArray assistJobs;
    for (const AssistJob &job : document.assistJobs) {
        assistJobs.append(serializeAssistJobFull(job));
    }

    QJsonArray snapshots;
    for (const SnapshotCard &snapshot : document.snapshots) {
        snapshots.append(serializeSnapshot(snapshot));
    }

    QJsonObject manifestJson = serializeSnapshotManifest(document.snapshotManifest);

    QJsonArray history;
    for (const QString &entry : document.history) {
        history.append(entry);
    }

    return {
        {"title", document.title},
        {"lane", document.lane},
        {"pageFormat", document.pageFormat},
        {"storyLogline", document.storyLogline},
        {"pages", pages},
        {"cast", cast},
        {"materials", materials},
        {"assistQueue", assistQueue},
        {"assistJobs", assistJobs},
        {"materialAssets", materialAssets},
        {"snapshots", snapshots},
        {"snapshotManifest", manifestJson},
        {"history", history},
        {"view", serializeViewState(document.view)}
    };
}

ProjectDocument deserializeDocument(const QJsonObject &json)
{
    ProjectDocument document;
    document.title = json["title"].toString();
    document.lane = json["lane"].toString();
    document.pageFormat = json["pageFormat"].toString();
    document.storyLogline = json["storyLogline"].toString();

    for (const QJsonValue &value : json["pages"].toArray()) {
        document.pages.append(deserializePage(value.toObject()));
    }

    for (const QJsonValue &value : json["cast"].toArray()) {
        document.cast.append(deserializeCharacter(value.toObject()));
    }

    for (const QJsonValue &value : json["materials"].toArray()) {
        document.materials.append(deserializeMaterial(value.toObject()));
    }

    for (const QJsonValue &value : json["materialAssets"].toArray()) {
        document.materialAssets.append(deserializeMaterialAsset(value.toObject()));
    }

    for (const QJsonValue &value : json["assistQueue"].toArray()) {
        document.assistQueue.append(deserializeAssistJob(value.toObject()));
    }

    for (const QJsonValue &value : json["assistJobs"].toArray()) {
        document.assistJobs.append(deserializeAssistJobFull(value.toObject()));
    }

    for (const QJsonValue &value : json["snapshots"].toArray()) {
        document.snapshots.append(deserializeSnapshot(value.toObject()));
    }

    if (json.contains("snapshotManifest")) {
        document.snapshotManifest = deserializeSnapshotManifest(json["snapshotManifest"].toObject());
    } else {
        document.snapshotManifest.snapshots = document.snapshots;
        document.snapshotManifest.projectName = document.title;
    }

    for (const QJsonValue &value : json["history"].toArray()) {
        document.history.append(value.toString());
    }

    document.view = deserializeViewState(json["view"].toObject());

    return document;
}

ProjectStore::ProjectStore() = default;

StudioBootstrapState ProjectStore::deserializeSessionRoot(const QJsonObject &root) const
{
    StudioBootstrapState state;
    state.sessionVersion = root["version"].toInt(0);
    state.savedAt = root["savedAt"].toString();
    state.activePageIndex = root["activePageIndex"].toInt(0);
    state.activePanelIndex = root["activePanelIndex"].toInt(0);
    state.document = deserializeDocument(root["document"].toObject());

    if (state.document.pages.isEmpty()) {
        state.document = makeDefaultProjectDocument();
        state.activePageIndex = 0;
        state.activePanelIndex = 0;
    }
    return state;
}

StudioBootstrapState ProjectStore::ensureStudioSession() const
{
    StudioBootstrapState state;
    state.projectRootPath = defaultProjectRootPath();

    QString errorMessage;
    if (!ensureProjectFolders(&errorMessage)) {
        state.document = makeDefaultProjectDocument();
        return state;
    }

    QFile sessionFile(sessionPath());
    if (!sessionFile.exists()) {
        state.document = makeDefaultProjectDocument();
        state.sessionVersion = currentSessionVersion();
        saveStudioSession(state.document, state.activePageIndex, state.activePanelIndex, nullptr);
        return state;
    }

    if (!sessionFile.open(QIODevice::ReadOnly)) {
        state.document = makeDefaultProjectDocument();
        return state;
    }

    const QJsonDocument json = QJsonDocument::fromJson(sessionFile.readAll());
    sessionFile.close();

    if (!json.isObject()) {
        state.document = makeDefaultProjectDocument();
        state.sessionVersion = currentSessionVersion();
        saveStudioSession(state.document, state.activePageIndex, state.activePanelIndex, nullptr);
        return state;
    }

    const QJsonObject root = json.object();
    const int loadedVersion = root["version"].toInt(0);
    if (loadedVersion != currentSessionVersion()) {
        state.document = makeDefaultProjectDocument();
        state.sessionVersion = currentSessionVersion();
        saveStudioSession(state.document, state.activePageIndex, state.activePanelIndex, nullptr);
        return state;
    }

    state = deserializeSessionRoot(root);
    return state;
}

bool ProjectStore::saveStudioSession(
    const ProjectDocument &document,
    int activePageIndex,
    int activePanelIndex,
    QString *errorMessage) const
{
    if (!ensureProjectFolders(errorMessage)) {
        return false;
    }

    const QJsonObject root = {
        {"version", currentSessionVersion()},
        {"savedAt", QDateTime::currentDateTime().toString(Qt::ISODate)},
        {"activePageIndex", activePageIndex},
        {"activePanelIndex", activePanelIndex},
        {"document", serializeDocument(document)}
    };

    return writeAtomic(sessionPath(), QJsonDocument(root).toJson(QJsonDocument::Indented), errorMessage);
}

bool ProjectStore::saveAutosave(
    const ProjectDocument &document,
    int activePageIndex,
    int activePanelIndex,
    QString *errorMessage) const
{
    if (!ensureProjectFolders(errorMessage)) {
        return false;
    }

    const QJsonObject root = {
        {"version", currentSessionVersion()},
        {"savedAt", QDateTime::currentDateTime().toString(Qt::ISODate)},
        {"kind", "autosave"},
        {"activePageIndex", activePageIndex},
        {"activePanelIndex", activePanelIndex},
        {"document", serializeDocument(document)}
    };

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);

    const int rotations = maxAutosaveRotations();
    const QString oldestPath = autosaveRotatedPath(rotations - 1);
    if (QFile::exists(oldestPath)) {
        if (!QFile::remove(oldestPath) && errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed to remove oldest autosave rotation: %1").arg(oldestPath);
            return false;
        }
    }
    for (int index = rotations - 2; index >= 1; --index) {
        const QString fromPath = autosaveRotatedPath(index);
        const QString toPath = autosaveRotatedPath(index + 1);
        if (QFile::exists(fromPath)) {
            if (QFile::exists(toPath)) {
                QFile::remove(toPath);
            }
            if (!QFile::rename(fromPath, toPath)) {
                if (errorMessage != nullptr) {
                    *errorMessage = QStringLiteral("Failed to rotate autosave %1 -> %2").arg(fromPath, toPath);
                }
                return false;
            }
        }
    }
    if (QFile::exists(autosavePath())) {
        const QString firstRotation = autosaveRotatedPath(1);
        if (QFile::exists(firstRotation)) {
            QFile::remove(firstRotation);
        }
        if (!QFile::rename(autosavePath(), firstRotation)) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Failed to rotate previous autosave to %1").arg(firstRotation);
            }
            return false;
        }
    }

    return writeAtomic(autosavePath(), payload, errorMessage);
}

bool ProjectStore::loadAutosave(StudioBootstrapState *outState, QString *errorMessage) const
{
    if (outState == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("loadAutosave called with null outState");
        }
        return false;
    }

    QString loadPath = autosavePath();
    if (!QFile::exists(loadPath)) {
        for (int index = 1; index < maxAutosaveRotations(); ++index) {
            const QString candidate = autosaveRotatedPath(index);
            if (QFile::exists(candidate)) {
                loadPath = candidate;
                break;
            }
        }
    }
    QFile file(loadPath);
    if (!file.exists()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Autosave does not exist.");
        }
        return false;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = file.errorString();
        }
        return false;
    }

    const QJsonDocument json = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (!json.isObject()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Autosave JSON is malformed.");
        }
        return false;
    }

    const QJsonObject root = json.object();
    if (root["version"].toInt(0) != currentSessionVersion()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Autosave version mismatch.");
        }
        return false;
    }

    *outState = deserializeSessionRoot(root);
    outState->projectRootPath = defaultProjectRootPath();
    return true;
}

bool ProjectStore::hasNewerAutosave(qint64 *ageSeconds) const
{
    const QFileInfo sessionInfo(sessionPath());
    QDateTime newestAutosave;
    QString newestPath = autosavePath();
    if (!QFile::exists(newestPath)) {
        for (int index = 1; index < maxAutosaveRotations(); ++index) {
            const QString candidate = autosaveRotatedPath(index);
            if (QFile::exists(candidate)) {
                newestPath = candidate;
                break;
            }
        }
    }
    const QFileInfo autosaveInfo(newestPath);
    if (!autosaveInfo.exists()) {
        return false;
    }
    newestAutosave = autosaveInfo.lastModified();

    if (!sessionInfo.exists()) {
        if (ageSeconds != nullptr) {
            const QDateTime now = QDateTime::currentDateTime();
            *ageSeconds = newestAutosave.secsTo(now);
        }
        return true;
    }

    if (newestAutosave <= sessionInfo.lastModified()) {
        return false;
    }

    if (ageSeconds != nullptr) {
        const QDateTime now = QDateTime::currentDateTime();
        *ageSeconds = newestAutosave.secsTo(now);
    }
    return true;
}

bool ProjectStore::clearAutosave(QString *errorMessage) const
{
    QString firstError;
    for (int index = maxAutosaveRotations() - 1; index >= 0; --index) {
        const QString path = index == 0 ? autosavePath() : autosaveRotatedPath(index);
        if (!QFile::exists(path)) {
            continue;
        }
        if (!QFile::remove(path)) {
            if (firstError.isEmpty()) {
                firstError = QStringLiteral("Failed to remove autosave file: %1").arg(path);
            }
        }
    }
    if (!firstError.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = firstError;
        }
        return false;
    }
    return true;
}

bool ProjectStore::saveSnapshot(
    const QString &snapshotId,
    const ProjectDocument &document,
    QString *errorMessage) const
{
    if (!ensureProjectFolders(errorMessage)) {
        return false;
    }

    const QString dirPath = snapshotRootPath() + QStringLiteral("/") + snapshotId;
    if (!QDir().mkpath(dirPath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed to create snapshot directory: %1").arg(dirPath);
        }
        return false;
    }

    const QJsonObject root = {
        {"version", currentSessionVersion()},
        {"kind", "snapshot"},
        {"snapshotId", snapshotId},
        {"savedAt", QDateTime::currentDateTime().toString(Qt::ISODate)},
        {"document", serializeDocument(document)}
    };

    if (!writeAtomic(dirPath + QStringLiteral("/snapshot.json"),
            QJsonDocument(root).toJson(QJsonDocument::Indented),
            errorMessage)) {
        return false;
    }

    QString pruneError;
    pruneOldSnapshots(maxSnapshotRetained(), &pruneError);
    if (!pruneError.isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("Snapshot retention prune failed: %1").arg(pruneError));
    }
    return true;
}

bool ProjectStore::loadSnapshot(
    const QString &snapshotId,
    ProjectDocument *outDocument,
    QString *errorMessage) const
{
    if (outDocument == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("loadSnapshot called with null outDocument");
        }
        return false;
    }

    const QString path = snapshotRootPath() + QStringLiteral("/") + snapshotId + QStringLiteral("/snapshot.json");
    QFile file(path);
    if (!file.exists()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Snapshot file does not exist: %1").arg(path);
        }
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = file.errorString();
        }
        return false;
    }

    const QJsonDocument json = QJsonDocument::fromJson(file.readAll());
    file.close();

    if (!json.isObject()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Snapshot JSON is malformed.");
        }
        return false;
    }

    const QJsonObject root = json.object();
    if (root["version"].toInt(0) != currentSessionVersion()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Snapshot version mismatch.");
        }
        return false;
    }

    *outDocument = deserializeDocument(root["document"].toObject());
    return true;
}

bool ProjectStore::deleteSnapshot(const QString &snapshotId, QString *errorMessage) const
{
    const QString dirPath = snapshotRootPath() + QStringLiteral("/") + snapshotId;
    QDir dir(dirPath);
    if (!dir.exists()) {
        return true;
    }
    if (!dir.removeRecursively()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed to remove snapshot directory: %1").arg(dirPath);
        }
        return false;
    }
    return true;
}

QStringList ProjectStore::listSnapshots() const
{
    QStringList result;
    QDir dir(snapshotRootPath());
    if (!dir.exists()) {
        return result;
    }
    const QStringList entries = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &entry : entries) {
        if (QFile::exists(dir.filePath(entry) + QStringLiteral("/snapshot.json"))) {
            result.append(entry);
        }
    }
    return result;
}

int ProjectStore::pruneOldSnapshots(int keepCount, QString *errorMessage) const
{
    if (keepCount < 0) {
        keepCount = 0;
    }
    QDir dir(snapshotRootPath());
    if (!dir.exists()) {
        return 0;
    }
    QList<QPair<QDateTime, QString>> entries;
    const QStringList dirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : dirs) {
        const QString snapshotFile = dir.filePath(name) + QStringLiteral("/snapshot.json");
        const QFileInfo info(snapshotFile);
        if (!info.exists()) {
            continue;
        }
        entries.append({info.lastModified(), name});
    }
    std::sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) {
        return a.first > b.first;
    });
    int removed = 0;
    for (int index = keepCount; index < entries.size(); ++index) {
        const QString snapshotDir = dir.filePath(entries[index].second);
        if (!QDir(snapshotDir).removeRecursively()) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Failed to remove old snapshot directory: %1").arg(snapshotDir);
            }
            continue;
        }
        ++removed;
    }
    return removed;
}

QString ProjectStore::sessionPath() const
{
    return defaultProjectRootPath() + QStringLiteral("/studio-session.json");
}

QString ProjectStore::autosavePath() const
{
    return defaultProjectRootPath() + QStringLiteral("/autosave.json");
}

QString ProjectStore::autosaveRotatedPath(int rotation) const
{
    return defaultProjectRootPath() + QStringLiteral("/autosave-%1.json").arg(rotation);
}

QString ProjectStore::snapshotRootPath() const
{
    return defaultProjectRootPath() + QStringLiteral("/snapshots");
}

QString ProjectStore::exportsRootPath() const
{
    return defaultProjectRootPath() + QStringLiteral("/exports");
}

QString ProjectStore::backupsRootPath() const
{
    return defaultProjectRootPath() + QStringLiteral("/backups");
}

bool ProjectStore::saveSnapshotManifest(const SnapshotManifest &manifest, QString *errorMessage) const
{
    if (!ensureProjectFolders(errorMessage)) return false;
    const QString path = defaultProjectRootPath() + QStringLiteral("/snapshot-manifest.json");
    const QJsonObject obj = serializeSnapshotManifest(manifest);
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    return writeAtomic(path, payload, errorMessage);
}

bool ProjectStore::loadSnapshotManifest(SnapshotManifest *outManifest, QString *errorMessage) const
{
    const QString path = defaultProjectRootPath() + QStringLiteral("/snapshot-manifest.json");
    QFile file(path);
    if (!file.exists()) {
        if (outManifest != nullptr) {
            *outManifest = SnapshotManifest();
        }
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage != nullptr) {
            *errorMessage = file.errorString();
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (errorMessage != nullptr) {
            *errorMessage = parseError.errorString();
        }
        return false;
    }
    if (outManifest != nullptr) {
        *outManifest = deserializeSnapshotManifest(doc.object());
    }
    return true;
}

QString ProjectStore::appProjectsRootPath() const
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/projects");
}

QString ProjectStore::defaultProjectRootPath() const
{
    return appProjectsRootPath() + QStringLiteral("/untitled-story");
}

bool ProjectStore::ensureProjectFolders(QString *errorMessage) const
{
    QDir root;
    const QStringList requiredPaths = {
        appProjectsRootPath(),
        defaultProjectRootPath(),
        defaultProjectRootPath() + QStringLiteral("/blobs"),
        defaultProjectRootPath() + QStringLiteral("/cache"),
        defaultProjectRootPath() + QStringLiteral("/snapshots"),
        defaultProjectRootPath() + QStringLiteral("/exports"),
        defaultProjectRootPath() + QStringLiteral("/backups")
    };

    for (const QString &path : requiredPaths) {
        if (!root.mkpath(path)) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Failed to create project path: %1").arg(path);
            }
            return false;
        }
    }

    return true;
}

bool ProjectStore::writeAtomic(const QString &finalPath, const QByteArray &payload, QString *errorMessage) const
{
    const QString tempPath = finalPath + QStringLiteral(".tmp");
    QFile tempFile(tempPath);
    if (!tempFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorMessage != nullptr) {
            *errorMessage = tempFile.errorString();
        }
        return false;
    }

    const qint64 written = tempFile.write(payload);
    tempFile.close();
    if (written <= 0) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed to write temp file: %1").arg(tempPath);
        }
        QFile::remove(tempPath);
        return false;
    }

    if (QFile::exists(finalPath)) {
        if (!QFile::remove(finalPath)) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Failed to remove existing file before rename: %1").arg(finalPath);
            }
            QFile::remove(tempPath);
            return false;
        }
    }

    if (!QFile::rename(tempPath, finalPath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Failed to rename temp file: %1 -> %2").arg(tempPath, finalPath);
        }
        QFile::remove(tempPath);
        return false;
    }

    return true;
}
