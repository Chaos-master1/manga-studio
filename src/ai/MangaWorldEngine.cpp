#include "MangaWorldEngine.h"
#include "../render3d/AnimeCharacterBuilder.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/StagePropFactory.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace CrowAi
{
namespace
{

QString extractSetKeyFromScene(const PanelScene3D &scene)
{
    for (const StagePropItem &pr : scene.props) {
        const QString k = pr.propKey.trimmed().toLower();
        if (k.startsWith(QLatin1String("set/"))) {
            return k.mid(4);
        }
        if (k.startsWith(QLatin1String("builtin://set/"))) {
            return k.mid(14);
        }
    }
    return QString();
}

void setStageSetOnScene(PanelScene3D &scene, const QString &setKey)
{
    for (int i = scene.props.size() - 1; i >= 0; --i) {
        const QString k = scene.props[i].propKey.trimmed().toLower();
        if (k.startsWith(QLatin1String("set/")) || k.startsWith(QLatin1String("builtin://set/"))) {
            scene.props.removeAt(i);
        }
    }
    StagePropItem sp;
    sp.id = QStringLiteral("set-%1").arg(setKey);
    sp.propKey = QStringLiteral("set/") + setKey;
    sp.socketBone = QStringLiteral("floor");
    sp.floorSnap = false; // Architectural sets keep walking deck at y = 0.0
    sp.worldPos = QVector3D(0.0f, 0.0f, 0.0f);
    scene.props.append(sp);
}

bool sceneHasSocketedProp(const PanelScene3D &scene, const QString &charId, const QString &propKey)
{
    const QString targetKey = propKey.trimmed().toLower();
    for (const StagePropItem &pr : scene.props) {
        if (pr.propKey.trimmed().toLower() == targetKey) {
            if (charId.isEmpty() || pr.characterId.isEmpty() || pr.characterId == charId) {
                return true;
            }
        }
    }
    return false;
}

double rectOverlapFractionOfSmaller(const QRectF &a, const QRectF &b)
{
    const QRectF inter = a.intersected(b);
    if (inter.isEmpty()) return 0.0;
    const double areaA = std::max(1e-9, a.width() * a.height());
    const double areaB = std::max(1e-9, b.width() * b.height());
    const double interArea = inter.width() * inter.height();
    return interArea / std::min(areaA, areaB);
}

QString matchExpressionToken(const QString &clause)
{
    struct ExprRule { const char *kw; const char *preset; };
    static const ExprRule kRules[] = {
        {"disbelief", "disbelief"},
        {"skeptical", "disbelief"},
        {"smirk",     "smirk"},
        {"grin",      "smirk"},
        {"determined","determined"},
        {"serious",   "determined"},
        {"grit",      "gritTeeth"},
        {"clench",    "gritTeeth"},
        {"shock",     "shock"},
        {"stunned",   "shock"},
        {"surpris",   "surprised"},
        {"angry",     "angry"},
        {"anger",     "angry"},
        {"rage",      "angry"},
        {"furious",   "angry"},
        {"sorrow",    "sorrow"},
        {"sad",       "sorrow"},
        {"grief",     "sorrow"},
        {"happy",     "happy"},
        {"joy",       "happy"},
        {"smile",     "happy"},
        {"blink",     "blink"},
        {"neutral",   "neutral"},
        {"calm",      "neutral"},
    };
    const QString low = clause.toLower();
    for (const auto &r : kRules) {
        if (low.contains(QLatin1String(r.kw))) {
            return QString::fromLatin1(r.preset);
        }
    }
    return QString();
}

QString matchPoseToken(const QString &clause)
{
    const QString low = clause.toLower();
    const QStringList presets = Render3D::PoseEngine::availablePosePresets();
    for (const QString &p : presets) {
        if (low.contains(p.toLower())) {
            return p;
        }
    }
    if (low.contains(QLatin1String("cross arm")) || low.contains(QLatin1String("crossed"))) return QStringLiteral("Arms Crossed");
    if (low.contains(QLatin1String("draw sword")) || low.contains(QLatin1String("draw katana")) || low.contains(QLatin1String("draw blade"))) return QStringLiteral("Katana Draw");
    if (low.contains(QLatin1String("punch"))) return QStringLiteral("Action Punch");
    if (low.contains(QLatin1String("point")) || low.contains(QLatin1String("accuse"))) return QStringLiteral("Pointing Accuse");
    if (low.contains(QLatin1String("kneel")) || low.contains(QLatin1String("despair"))) return QStringLiteral("Kneeling Despair");
    if (low.contains(QLatin1String("guard")) || low.contains(QLatin1String("block"))) return QStringLiteral("Dramatic Guard");
    if (low.contains(QLatin1String("run"))) return QStringLiteral("Dynamic Run");
    if (low.contains(QLatin1String("leap")) || low.contains(QLatin1String("jump"))) return QStringLiteral("Midair Leap");
    if (low.contains(QLatin1String("peace"))) return QStringLiteral("Victory Peace");
    if (low.contains(QLatin1String("seat")) || low.contains(QLatin1String("sit"))) return QStringLiteral("Seated Calm");
    if (low.contains(QLatin1String("shoulder"))) return QStringLiteral("Over Shoulder");
    return QString();
}

QString matchHandPoseToken(const QString &clause)
{
    const QString low = clause.toLower();
    for (const QString &hp : Render3D::PoseEngine::availableHandPosePresets()) {
        if (low.contains(hp.toLower())) {
            return hp;
        }
    }
    if (low.contains(QLatin1String("fist"))) return QStringLiteral("Closed Fist");
    if (low.contains(QLatin1String("palm"))) return QStringLiteral("Open Palm");
    if (low.contains(QLatin1String("sword grip")) || low.contains(QLatin1String("grip blade"))) return QStringLiteral("Sword Grip");
    return QString();
}

QString matchCameraToken(const QString &clause)
{
    const QString low = clause.toLower();
    for (const QString &cp : Render3D::PoseEngine::availableCameraPresets()) {
        if (low.contains(cp.toLower())) {
            return cp;
        }
    }
    if (low.contains(QLatin1String("close up")) || low.contains(QLatin1String("closeup"))) return QStringLiteral("Close-Up");
    if (low.contains(QLatin1String("dutch")) || low.contains(QLatin1String("tilt"))) return QStringLiteral("Low Dutch");
    if (low.contains(QLatin1String("wide"))) return QStringLiteral("Wide Establishing");
    if (low.contains(QLatin1String("low angle")) || low.contains(QLatin1String("low-angle"))) return QStringLiteral("Hero Low-Angle");
    return QString();
}

/* Extracts target clause after "to " when user writes "from X to Y" or "change ... to Y". */
QString extractTargetValueClause(const QString &fullLow)
{
    const QRegularExpression fromToRe(QStringLiteral("\\bfrom\\b[^,;.]*?\\bto\\b\\s+([^,;.]*)"));
    const auto m = fromToRe.match(fullLow);
    if (m.hasMatch()) {
        return m.captured(1).trimmed();
    }
    const QRegularExpression toRe(QStringLiteral("\\b(?:change|switch|set|turn|make)\\b[^,;.]*?\\b(?:to|into)\\b\\s+([^,;.]*)"));
    const auto m2 = toRe.match(fullLow);
    if (m2.hasMatch()) {
        return m2.captured(1).trimmed();
    }
    return fullLow;
}

CharacterCard makeForgeCastMember(
    const QString &id,
    const QString &name,
    const QString &role,
    const QString &presetKey,
    const QString &summary)
{
    const auto p = Render3D::AnimeCharacterBuilder::presetParams(presetKey);
    const QString uri = Render3D::AnimeCharacterBuilder::toUri(p);
    CharacterCard cc;
    cc.id = id;
    cc.name = name;
    cc.role = role;
    cc.conceptText = summary;
    cc.structuredPromptText = QStringLiteral("Character Forge v3.0 preset=%1 (59-joint VRM 1.0, 18 morphs)").arg(presetKey);
    cc.vrmFilePath = uri;
    cc.approvalState = CharacterApprovalState::Locked;
    cc.currentVersion = 1;
    cc.lockRecord.id = QStringLiteral("lock-%1").arg(id);
    cc.lockRecord.version = 1;
    cc.lockRecord.approvedBy = QStringLiteral("Crow Character Forge");
    cc.lockRecord.approvedAt = QDateTime::currentDateTimeUtc();
    cc.lockRecord.lockNotes = QStringLiteral("Canonical locked Character Forge v3.0 cast member.");
    cc.source = QStringLiteral("Crow Character Forge v3.0");
    cc.tags = QStringLiteral("clean-room,character-forge,v3");
    cc.createdAt = QDateTime::currentDateTimeUtc();
    cc.updatedAt = cc.createdAt;
    return cc;
}

SpeechBalloonNode makeBalloon(
    const QString &id,
    const QString &text,
    const QRectF &panelRect,
    bool rightSide,
    bool verticalJp,
    double topFrac,
    double heightFrac,
    double widthFrac,
    const QPointF &tailTargetPanelNorm,
    const QString &styleName = QStringLiteral("Dialogue oval"))
{
    const double bw = panelRect.width() * widthFrac;
    const double bh = panelRect.height() * heightFrac;
    const double bx = rightSide
        ? (panelRect.right() - panelRect.width() * 0.03 - bw)
        : (panelRect.left() + panelRect.width() * 0.03);
    const double by = panelRect.top() + panelRect.height() * topFrac;
    const QRectF bRect(bx, by, bw, bh);
    const QPointF tail(
        panelRect.left() + panelRect.width() * tailTargetPanelNorm.x(),
        panelRect.top() + panelRect.height() * tailTargetPanelNorm.y());

    SpeechBalloonNode bn;
    bn.id = id;
    bn.label = id;
    bn.text = text;
    bn.normalizedRect = bRect;
    bn.tailAnchor = tail;
    bn.styleName = styleName;
    bn.verticalText = verticalJp;
    bn.autoFitText = true;
    bn.textFontSizeOverride = verticalJp ? 13 : 12;
    bn.textBoldOverride = (styleName == QLatin1String("SFX burst"));
    bn.textBoldOverrideSet = true;
    return bn;
}

SceneObjectNode makeSfxObject(
    const QString &id,
    const QString &label,
    const QRectF &panelRect,
    double leftFrac,
    double topFrac,
    double wFrac,
    double hFrac)
{
    SceneObjectNode sfx;
    sfx.id = id;
    sfx.label = label;
    sfx.category = QStringLiteral("SFX");
    sfx.layerName = QStringLiteral("Effects");
    sfx.sourceName = label;
    sfx.normalizedRect = QRectF(
        panelRect.left() + panelRect.width() * leftFrac,
        panelRect.top() + panelRect.height() * topFrac,
        panelRect.width() * wFrac,
        panelRect.height() * hFrac);
    return sfx;
}

void applyMoodToPanel(PanelScene3D &sc, const QString &moodName, int weatherOverride, double betaNuri, bool ssaa2x)
{
    float ly = 42.0f, lp = 28.0f, lb = static_cast<float>(betaNuri), lh = 0.42f;
    int lbg = 0, lw = weatherOverride;
    bool lrim = true;
    Render3D::PoseEngine::applyLightingMood(moodName, ly, lp, lb, lh, lbg, lw, lrim);
    sc.lt.styleMode = 0; // Crisp published B&W manga screentone + beta-nuri
    sc.lt.lightYawDeg = ly;
    sc.lt.lightPitchDeg = lp;
    sc.lt.crosshatchStrength = lh;
    sc.lt.backdropMode = lbg;
    sc.lt.rimWhiteKnockout = lrim;
    sc.lt.weatherMode = (weatherOverride >= 0) ? weatherOverride : lw;
    sc.lt.betaNuriThreshold = betaNuri;
    sc.lt.ssaa2x = ssaa2x;
    sc.lt.enableFaceSdf = true;
    sc.lt.enableHairAngelRing = true;
    sc.lt.enableStudioAo = true;
    sc.lt.enableAnimeNprV5 = true;
    sc.lt.enableDualQuatSkinning = true;
    sc.lt.inkWeightModulation = 0.70;
    sc.lt.shadowsEnabled = true;
    sc.lt.invertHullOutline = true;
    sc.lt.lineThickness = 1.35;
}

Panel3DCharacter makeActor(
    const QString &id,
    const QString &displayName,
    const QString &uri,
    const QString &pose,
    const QString &expr,
    double exprW,
    double posX,
    double yawDeg,
    const QString &handL = QStringLiteral("Relaxed"),
    const QString &handR = QStringLiteral("Relaxed"))
{
    Panel3DCharacter c;
    c.id = id;
    c.lookCharacterId = id;
    c.displayName = displayName;
    c.vrmFilePath = uri;
    c.characterVersionTag = QStringLiteral("v1.0-locked");
    c.posePreset = pose;
    c.handPoseLeft = handL;
    c.handPoseRight = handR;
    c.expressionPreset = expr;
    c.expressionWeight = exprW;
    c.posX = posX;
    c.yawDeg = yawDeg;
    c.scale = 1.0;
    return c;
}

void attachPropToActor(PanelScene3D &sc, const QString &charId, const QString &propKey, const QString &propId)
{
    const QString key = propKey.trimmed();
    if (key.isEmpty()) return;
    StagePropItem item;
    item.id = propId;
    item.propKey = key;
    item.socketBone = QStringLiteral("rightHand");
    item.characterId = charId;
    item.gripOffset = QVector3D(0.0f, 0.02f, 0.0f);
    sc.props.append(item);
}

void attachKatanaToActor(PanelScene3D &sc, const QString &charId, const QString &propId)
{
    attachPropToActor(sc, charId, QStringLiteral("katana"), propId);
}

double wrappedYawDeltaDeg(double a, double b)
{
    double d = std::fmod(std::abs(a - b), 360.0);
    if (d > 180.0) d = 360.0 - d;
    return d;
}

QList<LayerNode> defaultMangaLayers()
{
    return {
        {QStringLiteral("Guides"), true},
        {QStringLiteral("Panel frames"), true},
        {QStringLiteral("Characters"), true},
        {QStringLiteral("Dialogue"), true},
        {QStringLiteral("Tone"), true},
        {QStringLiteral("Effects"), true},
        {QStringLiteral("Drawing"), true}
    };
}

} // namespace

void MangaWorldEngine::syncWorldStateFromDocument(ProjectDocument &doc)
{
    if (doc.worldState.storyArcTitle.isEmpty()) {
        doc.worldState.storyArcTitle = doc.title.isEmpty() ? QStringLiteral("Active Manga Arc") : doc.title;
    }

    auto findChar = [&](const QString &cid, const QString &name) -> int {
        for (int i = 0; i < doc.worldState.characters.size(); ++i) {
            if (!cid.isEmpty() && doc.worldState.characters[i].characterId == cid) return i;
            if (!name.isEmpty() && doc.worldState.characters[i].displayName.compare(name, Qt::CaseInsensitive) == 0) return i;
        }
        return -1;
    };
    auto findLoc = [&](const QString &setKey) -> int {
        for (int i = 0; i < doc.worldState.locations.size(); ++i) {
            if (doc.worldState.locations[i].stageSetKey.compare(setKey, Qt::CaseInsensitive) == 0) return i;
        }
        return -1;
    };

    for (const CharacterCard &cc : doc.cast) {
        if (findChar(cc.id, cc.name) < 0) {
            WorldCharacterState wc;
            wc.characterId = cc.id;
            wc.displayName = cc.name;
            wc.canonicalVrmUri = cc.vrmFilePath.trimmed().isEmpty()
                ? QStringLiteral("builtin://mannequin")
                : cc.vrmFilePath;
            doc.worldState.characters.append(wc);
        }
    }

    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        const PageNode &page = doc.pages[pi];
        for (int ni = 0; ni < page.panels.size(); ++ni) {
            const PanelNode &pn = page.panels[ni];
            if (!pn.scene3d.enabled) continue;
            const QString setKey = extractSetKeyFromScene(pn.scene3d);
            if (!setKey.isEmpty() && findLoc(setKey) < 0) {
                WorldLocationState wl;
                wl.locationId = QStringLiteral("loc-") + setKey;
                wl.displayName = Render3D::StagePropFactory::displayNameForSetKey(setKey);
                wl.stageSetKey = setKey;
                wl.weatherMode = pn.scene3d.lt.weatherMode;
                wl.timeOfDay = (pn.scene3d.lt.backdropMode == 3) ? QStringLiteral("Night") : QStringLiteral("Day");
                doc.worldState.locations.append(wl);
                if (doc.worldState.activeLocationId.isEmpty()) {
                    doc.worldState.activeLocationId = wl.locationId;
                }
            }
            for (const Panel3DCharacter &ch : pn.scene3d.characters) {
                const QString keyId = !ch.lookCharacterId.isEmpty() ? ch.lookCharacterId : ch.id;
                if (findChar(keyId, ch.displayName) < 0) {
                    WorldCharacterState wc;
                    wc.characterId = keyId;
                    wc.displayName = ch.displayName.isEmpty() ? keyId : ch.displayName;
                    wc.canonicalVrmUri = ch.vrmFilePath;
                    wc.activeLocationId = setKey.isEmpty() ? QString() : (QStringLiteral("loc-") + setKey);
                    wc.emotionalState = ch.expressionPreset;
                    wc.poseState = ch.posePreset;
                    doc.worldState.characters.append(wc);
                }
            }
        }
    }
}

SurgicalEditResult MangaWorldEngine::applySurgicalDirective(
    PanelScene3D &scene,
    WorldStateGraph *worldState,
    const QString &directiveText,
    int targetCharIndex)
{
    SurgicalEditResult res;
    const QString raw = directiveText.trimmed();
    if (!scene.enabled || raw.isEmpty()) {
        res.summary = QStringLiteral("No active 3D panel or empty directive.");
        return res;
    }

    const QString low = raw.toLower();
    const QString targetClause = extractTargetValueClause(low);

    /* Resolve target character without touching other cast members */
    int charIdx = std::clamp(targetCharIndex, 0, std::max(0, static_cast<int>(scene.characters.size()) - 1));
    if (!scene.characters.isEmpty()) {
        for (int i = 0; i < scene.characters.size(); ++i) {
            const QString nm = scene.characters[i].displayName.toLower();
            if (!nm.isEmpty() && low.contains(nm)) {
                charIdx = i;
                break;
            }
        }
        if (low.contains(QLatin1String("rival")) || low.contains(QLatin1String("antagonist")) || low.contains(QLatin1String("second character"))) {
            if (scene.characters.size() >= 2) charIdx = 1;
        } else if (low.contains(QLatin1String("protagonist")) || low.contains(QLatin1String("lead")) || low.contains(QLatin1String("hero")) || low.contains(QLatin1String("detective")) || low.contains(QLatin1String("first character"))) {
            charIdx = 0;
        }
    }

    bool touchedExpr = false, touchedPose = false, touchedHand = false;
    bool touchedCam = false, touchedLighting = false, touchedWeather = false, touchedSet = false, touchedProp = false;

    /* 1. Expression (STRICTLY parse after "to " when "from X to Y" is used) */
    static const QRegularExpression kExprWordRe(QStringLiteral("\\b(?:expression|face|emotion|from)\\b"));
    static const QRegularExpression kMoodWordRe(QStringLiteral("\\bmood\\b"));
    const bool mentionsExpr = kExprWordRe.match(low).hasMatch();
    if (!scene.characters.isEmpty() && (mentionsExpr || !matchExpressionToken(targetClause).isEmpty())) {
        const QString newExpr = matchExpressionToken(targetClause);
        if (!newExpr.isEmpty() && (mentionsExpr || !kMoodWordRe.match(low).hasMatch())) {
            Panel3DCharacter &ch = scene.characters[charIdx];
            ch.expressionPreset = newExpr;
            ch.expressionWeight = (newExpr == QLatin1String("neutral")) ? 0.0 : 0.90;
            res.changedFields.append(QStringLiteral("char[%1].expression=%2").arg(charIdx).arg(newExpr));
            touchedExpr = true;
        }
    }

    /* 2. Pose */
    if (!scene.characters.isEmpty()) {
        const QString newPose = matchPoseToken(targetClause);
        if (!newPose.isEmpty()) {
            scene.characters[charIdx].posePreset = newPose;
            res.changedFields.append(QStringLiteral("char[%1].pose=%2").arg(charIdx).arg(newPose));
            touchedPose = true;
        }
    }

    /* 3. Hand Pose */
    if (!scene.characters.isEmpty() && low.contains(QLatin1String("hand"))) {
        const QString newHand = matchHandPoseToken(targetClause);
        if (!newHand.isEmpty()) {
            if (low.contains(QLatin1String("left hand"))) {
                scene.characters[charIdx].handPoseLeft = newHand;
            } else {
                scene.characters[charIdx].handPoseRight = newHand;
            }
            res.changedFields.append(QStringLiteral("char[%1].handPose=%2").arg(charIdx).arg(newHand));
            touchedHand = true;
        }
    }

    /* 4. Camera framing / zoom / Dutch tilt */
    const QString camPreset = matchCameraToken(targetClause);
    if (!camPreset.isEmpty()) {
        const Render3D::Camera3DParams def = Render3D::PoseEngine::presetCameraDefaults(camPreset);
        scene.camera.preset = def.preset;
        scene.camera.distance = def.distance;
        scene.camera.pitchDeg = def.pitchDeg;
        scene.camera.fovDeg = def.fovDeg;
        scene.camera.rollDeg = def.rollDeg;
        res.changedFields.append(QStringLiteral("camera.preset=%1").arg(def.preset));
        touchedCam = true;
    } else if (low.contains(QLatin1String("closer")) || low.contains(QLatin1String("zoom in"))) {
        scene.camera.distance = std::max(0.75, scene.camera.distance * 0.78);
        res.changedFields.append(QStringLiteral("camera.distance=%1").arg(scene.camera.distance, 0, 'f', 2));
        touchedCam = true;
    } else if (low.contains(QLatin1String("wider")) || low.contains(QLatin1String("pull back")) || low.contains(QLatin1String("zoom out"))) {
        scene.camera.distance = std::min(6.0, scene.camera.distance * 1.28);
        res.changedFields.append(QStringLiteral("camera.distance=%1").arg(scene.camera.distance, 0, 'f', 2));
        touchedCam = true;
    }

    /* 5. Lighting moods */
    for (const QString &mood : Render3D::PoseEngine::availableLightingMoods()) {
        const QRegularExpression moodRe(QStringLiteral("\\b") + QRegularExpression::escape(mood.toLower()) + QStringLiteral("\\b"));
        if (moodRe.match(targetClause).hasMatch() || moodRe.match(low).hasMatch()) {
            float ly = static_cast<float>(scene.lt.lightYawDeg);
            float lp = static_cast<float>(scene.lt.lightPitchDeg);
            float lb = static_cast<float>(scene.lt.betaNuriThreshold);
            float lh = static_cast<float>(scene.lt.crosshatchStrength);
            int lbg = scene.lt.backdropMode;
            int lw = scene.lt.weatherMode;
            bool lrim = scene.lt.rimWhiteKnockout;
            if (Render3D::PoseEngine::applyLightingMood(mood, ly, lp, lb, lh, lbg, lw, lrim)) {
                scene.lt.lightYawDeg = ly;
                scene.lt.lightPitchDeg = lp;
                scene.lt.betaNuriThreshold = lb;
                scene.lt.crosshatchStrength = lh;
                scene.lt.backdropMode = lbg;
                scene.lt.weatherMode = lw;
                scene.lt.rimWhiteKnockout = lrim;
                res.changedFields.append(QStringLiteral("lighting.mood=%1").arg(mood));
                touchedLighting = true;
                break;
            }
        }
    }

    /* 6. Weather FX */
    if (targetClause.contains(QLatin1String("clear weather")) || targetClause.contains(QLatin1String("no rain")) || targetClause.contains(QLatin1String("weather off"))) {
        scene.lt.weatherMode = 0;
        res.changedFields.append(QStringLiteral("weather=Off"));
        touchedWeather = true;
    } else if (targetClause.contains(QLatin1String("rain"))) {
        scene.lt.weatherMode = 1;
        res.changedFields.append(QStringLiteral("weather=MangaRain"));
        touchedWeather = true;
    } else if (targetClause.contains(QLatin1String("sakura")) || targetClause.contains(QLatin1String("petal"))) {
        scene.lt.weatherMode = 2;
        res.changedFields.append(QStringLiteral("weather=SakuraPetals"));
        touchedWeather = true;
    } else if (targetClause.contains(QLatin1String("ember")) || targetClause.contains(QLatin1String("spark"))) {
        scene.lt.weatherMode = 3;
        res.changedFields.append(QStringLiteral("weather=EmbersSparks"));
        touchedWeather = true;
    } else if (targetClause.contains(QLatin1String("blind"))) {
        scene.lt.weatherMode = 4;
        res.changedFields.append(QStringLiteral("weather=NoirBlinds"));
        touchedWeather = true;
    }

    /* 7. Architectural 3D Stage Set swap */
    for (const QString &setKey : Render3D::StagePropFactory::availableStageSetKeys()) {
        const QString keyPhrase = setKey;
        const QString dispPhrase = QString(setKey).replace(QLatin1Char('_'), QLatin1Char(' '));
        if (targetClause.contains(keyPhrase) || targetClause.contains(dispPhrase)) {
            setStageSetOnScene(scene, setKey);
            res.changedFields.append(QStringLiteral("stageSet=%1").arg(setKey));
            touchedSet = true;
            break;
        }
    }

    /* 8. Katana socket attach / remove */
    if (!scene.characters.isEmpty() && low.contains(QLatin1String("katana"))) {
        const QString cid = scene.characters[charIdx].id;
        if (low.contains(QLatin1String("remove")) || low.contains(QLatin1String("drop")) || low.contains(QLatin1String("sheath")) || low.contains(QLatin1String("without"))) {
            for (int i = scene.props.size() - 1; i >= 0; --i) {
                if (scene.props[i].propKey.compare(QLatin1String("katana"), Qt::CaseInsensitive) == 0 &&
                    (scene.props[i].characterId.isEmpty() || scene.props[i].characterId == cid)) {
                    scene.props.removeAt(i);
                }
            }
            res.changedFields.append(QStringLiteral("prop.katana=removed"));
            touchedProp = true;
        } else if (!sceneHasSocketedProp(scene, cid, QStringLiteral("katana"))) {
            attachKatanaToActor(scene, cid, QStringLiteral("kat-%1").arg(cid));
            res.changedFields.append(QStringLiteral("prop.katana=attached"));
            touchedProp = true;
        }
    }

    if (!touchedExpr) res.preservedFields.append(QStringLiteral("expression"));
    if (!touchedPose) res.preservedFields.append(QStringLiteral("pose"));
    if (!touchedHand) res.preservedFields.append(QStringLiteral("handPose"));
    if (!touchedCam) res.preservedFields.append(QStringLiteral("camera"));
    if (!touchedLighting) res.preservedFields.append(QStringLiteral("lighting"));
    if (!touchedWeather) res.preservedFields.append(QStringLiteral("weather"));
    if (!touchedSet) res.preservedFields.append(QStringLiteral("stageSet"));
    if (!touchedProp) res.preservedFields.append(QStringLiteral("props"));
    if (scene.characters.size() >= 2) {
        res.preservedFields.append(QStringLiteral("char[%1]").arg(charIdx == 0 ? 1 : 0));
    }

    res.applied = !res.changedFields.isEmpty();
    if (res.applied) {
        res.summary = QStringLiteral("Surgical edit applied (%1); preserved %2.")
            .arg(res.changedFields.join(QStringLiteral(", ")),
                 res.preservedFields.join(QStringLiteral(", ")));
        if (worldState && !scene.characters.isEmpty()) {
            const Panel3DCharacter &ch = scene.characters[charIdx];
            const QString targetId = !ch.lookCharacterId.isEmpty() ? ch.lookCharacterId : ch.id;
            for (WorldCharacterState &wc : worldState->characters) {
                if (wc.characterId == targetId || (!ch.displayName.isEmpty() && wc.displayName == ch.displayName)) {
                    if (touchedExpr) wc.emotionalState = ch.expressionPreset;
                    if (touchedPose) wc.poseState = ch.posePreset;
                    if (touchedProp) {
                        wc.holdingPropKey = sceneHasSocketedProp(scene, ch.id, QStringLiteral("katana"))
                            ? QStringLiteral("katana") : QString();
                    }
                    break;
                }
            }
            recordCreativeFeedbackEvent(*worldState, QStringLiteral("surgical_directive"), raw, res.changedFields);
        }
    } else {
        res.summary = QStringLiteral("No recognized surgical edit fields in directive; scene left completely unchanged.");
    }
    return res;
}

ContinuityReport MangaWorldEngine::auditContinuity(const ProjectDocument &doc)
{
    ContinuityReport rep;
    rep.pagesScanned = static_cast<int>(doc.pages.size());

    /* Build quick lookup maps from WorldStateGraph */
    QHash<QString, WorldCharacterState> charById;
    QHash<QString, WorldCharacterState> charByName;
    for (const WorldCharacterState &wc : doc.worldState.characters) {
        if (!wc.characterId.isEmpty()) charById.insert(wc.characterId, wc);
        if (!wc.displayName.isEmpty()) charByName.insert(wc.displayName.toLower(), wc);
    }
    QHash<QString, WorldLocationState> locBySet;
    for (const WorldLocationState &wl : doc.worldState.locations) {
        if (!wl.stageSetKey.isEmpty()) locBySet.insert(wl.stageSetKey.toLower(), wl);
    }

    struct SetAxisState {
        QString charA;
        QString charB;
        bool aLeftOfB = true;
        double camYaw = 0.0;
        int weather = -1;
    };
    QHash<QString, SetAxisState> setAxisByKey;
    QString prevSetKey;
    int prevWeather = -1;
    bool hasPrevPanel = false;

    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        const PageNode &page = doc.pages[pi];
        for (int ni = 0; ni < page.panels.size(); ++ni) {
            const PanelNode &pn = page.panels[ni];
            ++rep.panelsScanned;

            /* 5. BalloonOverlap check */
            for (int a = 0; a < pn.balloons.size(); ++a) {
                for (int b = a + 1; b < pn.balloons.size(); ++b) {
                    const double ov = rectOverlapFractionOfSmaller(pn.balloons[a].normalizedRect, pn.balloons[b].normalizedRect);
                    if (ov > 0.20) {
                        ContinuityIssue iss;
                        iss.id = QStringLiteral("ov-%1-%2-%3-%4").arg(pi).arg(ni).arg(a).arg(b);
                        iss.severity = QStringLiteral("warning");
                        iss.category = QStringLiteral("BalloonOverlap");
                        iss.pageIndex = pi;
                        iss.panelIndex = ni;
                        iss.description = QStringLiteral("P%1 Panel %2: Balloons %3 & %4 overlap by %5%.")
                            .arg(pi + 1).arg(ni + 1).arg(a + 1).arg(b + 1).arg(qRound(ov * 100.0));
                        iss.fixHint = QStringLiteral("Separate balloons cleanly inside panel bounds.");
                        iss.autoFixable = true;
                        rep.issues.append(iss);
                    }
                }
            }

            if (!pn.scene3d.enabled) {
                hasPrevPanel = false;
                continue;
            }

            const QString setKey = extractSetKeyFromScene(pn.scene3d).toLower();

            /* 1. IdentityDrift & 3. PropDiscontinuity */
            for (int ci = 0; ci < pn.scene3d.characters.size(); ++ci) {
                const Panel3DCharacter &ch = pn.scene3d.characters[ci];
                const WorldCharacterState *wsChar = nullptr;
                const QString lookupId = !ch.lookCharacterId.isEmpty() ? ch.lookCharacterId : ch.id;
                if (charById.contains(lookupId)) {
                    wsChar = &charById[lookupId];
                } else if (charByName.contains(ch.displayName.toLower())) {
                    wsChar = &charByName[ch.displayName.toLower()];
                }
                if (wsChar) {
                    if (!wsChar->canonicalVrmUri.isEmpty() && ch.vrmFilePath != wsChar->canonicalVrmUri) {
                        ContinuityIssue iss;
                        iss.id = QStringLiteral("id-%1-%2-%3").arg(pi).arg(ni).arg(ci);
                        iss.severity = QStringLiteral("error");
                        iss.category = QStringLiteral("IdentityDrift");
                        iss.pageIndex = pi;
                        iss.panelIndex = ni;
                        iss.description = QStringLiteral("P%1 Panel %2: Character '%3' URI drifted from canonical locked model.")
                            .arg(pi + 1).arg(ni + 1).arg(ch.displayName);
                        iss.fixHint = QStringLiteral("Restore canonical Character Forge v3.0 URI.");
                        iss.autoFixable = true;
                        rep.issues.append(iss);
                    }
                    if (!wsChar->holdingPropKey.isEmpty() &&
                        (wsChar->activeLocationId.isEmpty() || wsChar->activeLocationId == (QStringLiteral("loc-") + setKey)) &&
                        !sceneHasSocketedProp(pn.scene3d, ch.id, wsChar->holdingPropKey)) {
                        ContinuityIssue iss;
                        iss.id = QStringLiteral("prop-%1-%2-%3").arg(pi).arg(ni).arg(ci);
                        iss.severity = QStringLiteral("warning");
                        iss.category = QStringLiteral("PropDiscontinuity");
                        iss.pageIndex = pi;
                        iss.panelIndex = ni;
                        iss.description = QStringLiteral("P%1 Panel %2: '%3' is missing held prop '%4'.")
                            .arg(pi + 1).arg(ni + 1).arg(ch.displayName, wsChar->holdingPropKey);
                        iss.fixHint = QStringLiteral("Re-socket '%1' onto rightHand.").arg(wsChar->holdingPropKey);
                        iss.autoFixable = true;
                        rep.issues.append(iss);
                    }
                }
            }

            /* 4. SetWeatherDrift */
            if (!setKey.isEmpty()) {
                if (locBySet.contains(setKey)) {
                    const int expectedWeather = locBySet[setKey].weatherMode;
                    if (pn.scene3d.lt.weatherMode != expectedWeather) {
                        ContinuityIssue iss;
                        iss.id = QStringLiteral("wx-%1-%2").arg(pi).arg(ni);
                        iss.severity = QStringLiteral("warning");
                        iss.category = QStringLiteral("SetWeatherDrift");
                        iss.pageIndex = pi;
                        iss.panelIndex = ni;
                        iss.description = QStringLiteral("P%1 Panel %2: Set '%3' weatherMode=%4 drifts from WorldState=%5.")
                            .arg(pi + 1).arg(ni + 1).arg(setKey).arg(pn.scene3d.lt.weatherMode).arg(expectedWeather);
                        iss.fixHint = QStringLiteral("Align weatherMode to location canonical state.");
                        iss.autoFixable = true;
                        rep.issues.append(iss);
                    }
                } else if (hasPrevPanel && setKey == prevSetKey && pn.scene3d.lt.weatherMode != prevWeather) {
                    ContinuityIssue iss;
                    iss.id = QStringLiteral("wxp-%1-%2").arg(pi).arg(ni);
                    iss.severity = QStringLiteral("warning");
                    iss.category = QStringLiteral("SetWeatherDrift");
                    iss.pageIndex = pi;
                    iss.panelIndex = ni;
                    iss.description = QStringLiteral("P%1 Panel %2: Weather changed mid-scene in '%3'.").arg(pi + 1).arg(ni + 1).arg(setKey);
                    iss.fixHint = QStringLiteral("Align weatherMode with previous panel.");
                    iss.autoFixable = true;
                    rep.issues.append(iss);
                }
            }

            /* 2. Spatial180Flip (persists last 2-char staging per setKey across 1-character cutaways) */
            if (pn.scene3d.characters.size() >= 2) {
                const QString curA = !pn.scene3d.characters[0].lookCharacterId.isEmpty()
                    ? pn.scene3d.characters[0].lookCharacterId : pn.scene3d.characters[0].id;
                const QString curB = !pn.scene3d.characters[1].lookCharacterId.isEmpty()
                    ? pn.scene3d.characters[1].lookCharacterId : pn.scene3d.characters[1].id;
                const bool curALeftOfB = (pn.scene3d.characters[0].posX <= pn.scene3d.characters[1].posX);
                if (setAxisByKey.contains(setKey)) {
                    const SetAxisState &prevAxis = setAxisByKey[setKey];
                    const double yawDelta = wrappedYawDeltaDeg(pn.scene3d.camera.yawDeg, prevAxis.camYaw);
                    if ((curA == prevAxis.charA && curB == prevAxis.charB) || (curA == prevAxis.charB && curB == prevAxis.charA)) {
                        const bool sameOrder = (curA == prevAxis.charA) ? (curALeftOfB == prevAxis.aLeftOfB) : (curALeftOfB != prevAxis.aLeftOfB);
                        if (!sameOrder && yawDelta < 90.0) {
                            ContinuityIssue iss;
                            iss.id = QStringLiteral("flip-%1-%2").arg(pi).arg(ni);
                            iss.severity = QStringLiteral("error");
                            iss.category = QStringLiteral("Spatial180Flip");
                            iss.pageIndex = pi;
                            iss.panelIndex = ni;
                            iss.description = QStringLiteral("P%1 Panel %2: 180-degree staging flip without reverse camera yaw (%3° delta).")
                                .arg(pi + 1).arg(ni + 1).arg(qRound(yawDelta));
                            iss.fixHint = QStringLiteral("Restore consistent left/right screen placement.");
                            iss.autoFixable = true;
                            rep.issues.append(iss);
                        }
                    }
                }
                setAxisByKey.insert(setKey, SetAxisState{curA, curB, curALeftOfB, pn.scene3d.camera.yawDeg, pn.scene3d.lt.weatherMode});
            }

            prevSetKey = setKey;
            prevWeather = pn.scene3d.lt.weatherMode;
            hasPrevPanel = true;
        }
    }

    rep.passed = rep.issues.isEmpty();
    return rep;
}

int MangaWorldEngine::autoFixContinuity(ProjectDocument &doc)
{
    int fixedCount = 0;

    QHash<QString, WorldCharacterState> charById;
    QHash<QString, WorldCharacterState> charByName;
    for (const WorldCharacterState &wc : doc.worldState.characters) {
        if (!wc.characterId.isEmpty()) charById.insert(wc.characterId, wc);
        if (!wc.displayName.isEmpty()) charByName.insert(wc.displayName.toLower(), wc);
    }
    QHash<QString, WorldLocationState> locBySet;
    for (const WorldLocationState &wl : doc.worldState.locations) {
        if (!wl.stageSetKey.isEmpty()) locBySet.insert(wl.stageSetKey.toLower(), wl);
    }

    struct SetAxisState {
        QString charA;
        QString charB;
        bool aLeftOfB = true;
        double camYaw = 0.0;
        int weather = -1;
    };
    QHash<QString, SetAxisState> setAxisByKey;
    QString prevSetKey;
    int prevWeather = -1;
    bool hasPrevPanel = false;

    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        PageNode &page = doc.pages[pi];
        for (int ni = 0; ni < page.panels.size(); ++ni) {
            PanelNode &pn = page.panels[ni];

            /* Fix 5: Separate overlapping balloons cleanly inside panel bounds */
            for (int a = 0; a < pn.balloons.size(); ++a) {
                for (int b = a + 1; b < pn.balloons.size(); ++b) {
                    if (rectOverlapFractionOfSmaller(pn.balloons[a].normalizedRect, pn.balloons[b].normalizedRect) > 0.20) {
                        QRectF rb = pn.balloons[b].normalizedRect;
                        const double padX = pn.normalizedRect.width() * 0.03;
                        const double w = std::min(rb.width(), pn.normalizedRect.width() * 0.30);
                        const double h = std::min(rb.height(), pn.normalizedRect.height() * 0.55);
                        const bool placeLeft = (pn.balloons[a].normalizedRect.center().x() >= pn.normalizedRect.center().x());
                        const double nx = placeLeft
                            ? (pn.normalizedRect.left() + padX)
                            : (pn.normalizedRect.right() - padX - w);
                        double ny = pn.normalizedRect.top() + pn.normalizedRect.height() * 0.06;
                        QRectF candidate(nx, ny, w, h);
                        if (rectOverlapFractionOfSmaller(pn.balloons[a].normalizedRect, candidate) > 0.20) {
                            candidate.moveTop(std::min(pn.normalizedRect.bottom() - h - 0.01,
                                                       pn.balloons[a].normalizedRect.bottom() + 0.015));
                        }
                        pn.balloons[b].normalizedRect = candidate;
                        ++fixedCount;
                    }
                }
            }

            if (!pn.scene3d.enabled) {
                hasPrevPanel = false;
                continue;
            }

            const QString setKey = extractSetKeyFromScene(pn.scene3d).toLower();

            /* Fix 1 & 3: IdentityDrift & PropDiscontinuity */
            for (int ci = 0; ci < pn.scene3d.characters.size(); ++ci) {
                Panel3DCharacter &ch = pn.scene3d.characters[ci];
                const WorldCharacterState *wsChar = nullptr;
                const QString lookupId = !ch.lookCharacterId.isEmpty() ? ch.lookCharacterId : ch.id;
                if (charById.contains(lookupId)) {
                    wsChar = &charById[lookupId];
                } else if (charByName.contains(ch.displayName.toLower())) {
                    wsChar = &charByName[ch.displayName.toLower()];
                }
                if (wsChar) {
                    if (!wsChar->canonicalVrmUri.isEmpty() && ch.vrmFilePath != wsChar->canonicalVrmUri) {
                        ch.vrmFilePath = wsChar->canonicalVrmUri;
                        ++fixedCount;
                    }
                    if (!wsChar->holdingPropKey.isEmpty() &&
                        (wsChar->activeLocationId.isEmpty() || wsChar->activeLocationId == (QStringLiteral("loc-") + setKey)) &&
                        !sceneHasSocketedProp(pn.scene3d, ch.id, wsChar->holdingPropKey)) {
                        attachPropToActor(pn.scene3d, ch.id, wsChar->holdingPropKey,
                                          QStringLiteral("autofix-%1-%2-%3").arg(pi).arg(ni).arg(ci));
                        ++fixedCount;
                    }
                }
            }

            /* Fix 4: SetWeatherDrift */
            if (!setKey.isEmpty()) {
                if (locBySet.contains(setKey)) {
                    const int expectedWeather = locBySet[setKey].weatherMode;
                    if (pn.scene3d.lt.weatherMode != expectedWeather) {
                        pn.scene3d.lt.weatherMode = expectedWeather;
                        ++fixedCount;
                    }
                } else if (hasPrevPanel && setKey == prevSetKey && pn.scene3d.lt.weatherMode != prevWeather) {
                    pn.scene3d.lt.weatherMode = prevWeather;
                    ++fixedCount;
                }
            }

            /* Fix 2: Spatial180Flip (persists last 2-char staging per setKey across 1-character cutaways) */
            if (pn.scene3d.characters.size() >= 2) {
                const QString curA = !pn.scene3d.characters[0].lookCharacterId.isEmpty()
                    ? pn.scene3d.characters[0].lookCharacterId : pn.scene3d.characters[0].id;
                const QString curB = !pn.scene3d.characters[1].lookCharacterId.isEmpty()
                    ? pn.scene3d.characters[1].lookCharacterId : pn.scene3d.characters[1].id;
                const bool curALeftOfB = (pn.scene3d.characters[0].posX <= pn.scene3d.characters[1].posX);
                if (setAxisByKey.contains(setKey)) {
                    const SetAxisState &prevAxis = setAxisByKey[setKey];
                    const double yawDelta = wrappedYawDeltaDeg(pn.scene3d.camera.yawDeg, prevAxis.camYaw);
                    if ((curA == prevAxis.charA && curB == prevAxis.charB) || (curA == prevAxis.charB && curB == prevAxis.charA)) {
                        const bool sameOrder = (curA == prevAxis.charA) ? (curALeftOfB == prevAxis.aLeftOfB) : (curALeftOfB != prevAxis.aLeftOfB);
                        if (!sameOrder && yawDelta < 90.0) {
                            std::swap(pn.scene3d.characters[0].posX, pn.scene3d.characters[1].posX);
                            std::swap(pn.scene3d.characters[0].yawDeg, pn.scene3d.characters[1].yawDeg);
                            ++fixedCount;
                        }
                    }
                }
                setAxisByKey.insert(setKey, SetAxisState{curA, curB, (pn.scene3d.characters[0].posX <= pn.scene3d.characters[1].posX), pn.scene3d.camera.yawDeg, pn.scene3d.lt.weatherMode});
            }

            prevSetKey = setKey;
            prevWeather = pn.scene3d.lt.weatherMode;
            hasPrevPanel = true;
        }
    }
    return fixedCount;
}

ProjectDocument MangaWorldEngine::generateAutonomousChapter(const ChapterGenerationSpec &spec)
{
    const QString preset = spec.genrePreset.trimmed().toLower();
    const bool vertJp = spec.enableJapaneseVerticalText;
    const bool ssaa = spec.enableSsaa2x;

    ProjectDocument doc;
    doc.schemaVersion = 2;
    doc.readingDirection = ReadingDirection::Rtl;
    doc.pageFormat = QStringLiteral("B5 Tankobon (127×182mm)");
    doc.lane = QStringLiteral("Clean-Room Autonomous Chapter");
    doc.styleFormPack.id = QStringLiteral("crow-noir-ssaa");
    doc.styleFormPack.name = QStringLiteral("Crow Noir Published Ink");
    doc.styleFormPack.locked = true;
    doc.styleFormPack.ltStyleMode = 0;
    doc.styleFormPack.lineThickness = 1.35;
    doc.styleFormPack.screentoneDensity = 0.52;
    doc.styleFormPack.enableFaceSdf = true;
    doc.styleFormPack.enableHairAngelRing = true;
    doc.view.showCastLabels = false;
    doc.view.showBleed = false;
    doc.view.showSafe = false;
    doc.view.showHeading = false;
    doc.view.showRulers = false;
    doc.view.showGuides = false;

    const bool isShonen = (preset == QLatin1String("shonen_rooftop_duel"));
    const bool isShrine = (preset == QLatin1String("shrine_mystery"));

    doc.title = !spec.title.trimmed().isEmpty()
        ? spec.title.trimmed()
        : (isShonen ? QStringLiteral("SKYLINE CLASH — 屋上の決闘")
                    : (isShrine ? QStringLiteral("VERMILION ECHO — 朱い鳥居")
                                : QStringLiteral("CROW NOIR: Rain Over Shinjuku — 鴉の雨")));
    doc.storyLogline = spec.customScript.trimmed().isEmpty()
        ? (isShonen ? QStringLiteral("Two rivals settle a rooftop promise under a burning Tokyo sunset.")
                    : (isShrine ? QStringLiteral("A midnight vow returns beneath the vermilion shrine gates.")
                                : QStringLiteral("Detective Kaito Kuroda confronts Reina Kisaragi and her blade Renji from Shinjuku office to wet alley to rooftop sunset.")))
        : spec.customScript.trimmed();

    /* Locked Character Forge v3.0 Cast */
    CharacterCard cKaito = makeForgeCastMember(
        QStringLiteral("cast-kaito"),
        QStringLiteral("Kaito Kuroda"),
        QStringLiteral("Protagonist Detective"),
        isShonen ? QStringLiteral("shonen_hero") : QStringLiteral("seinen_detective"),
        QStringLiteral("Trenchcoat detective with glasses and quiet resolve."));
    CharacterCard cReina = makeForgeCastMember(
        QStringLiteral("cast-reina"),
        QStringLiteral("Reina Kisaragi"),
        QStringLiteral("Noir Antagonist"),
        isShonen ? QStringLiteral("cyber_rival") : QStringLiteral("noir_antagonist"),
        QStringLiteral("Razor-sharp strategist in dark tactical armor."));
    CharacterCard cRenji = makeForgeCastMember(
        QStringLiteral("cast-renji"),
        QStringLiteral("Renji Takahashi"),
        QStringLiteral("Enforcer Ronin"),
        isShrine ? QStringLiteral("shojo_lead") : QStringLiteral("ronin"),
        QStringLiteral("Silent swordsman loyal to Reina."));
    if (spec.castVrmOverrides.size() >= 1 && !spec.castVrmOverrides[0].trimmed().isEmpty()) {
        cKaito.vrmFilePath = spec.castVrmOverrides[0].trimmed();
    }
    if (spec.castVrmOverrides.size() >= 2 && !spec.castVrmOverrides[1].trimmed().isEmpty()) {
        cReina.vrmFilePath = spec.castVrmOverrides[1].trimmed();
    }
    if (spec.castVrmOverrides.size() >= 3 && !spec.castVrmOverrides[2].trimmed().isEmpty()) {
        cRenji.vrmFilePath = spec.castVrmOverrides[2].trimmed();
    }
    doc.cast = {cKaito, cReina, cRenji};

    /* Populate WorldStateGraph (Characters + Locations + Timeline) */
    WorldStateGraph &ws = doc.worldState;
    ws.storyArcTitle = doc.title;
    ws.activeLocationId = QStringLiteral("loc-detective_office");
    ws.optInFeedbackEnabled = false;
    ws.recordedFeedbackCount = 0;

    ws.characters = {
        {cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("loc-detective_office"), QStringLiteral("left"),  QStringLiteral("determined"), QStringLiteral("Arms Crossed"), QString(), {QStringLiteral("glasses"), QStringLiteral("trenchcoat")}},
        {cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("loc-detective_office"), QStringLiteral("right"), QStringLiteral("smirk"),      QStringLiteral("Pointing Accuse"), QString(), {QStringLiteral("tactical_armor"), QStringLiteral("scar")}},
        {cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("loc-rainy_alley"),      QStringLiteral("right"), QStringLiteral("angry"),      QStringLiteral("Katana Draw"), QStringLiteral("katana"), {QStringLiteral("obi"), QStringLiteral("topknot")}},
    };

    const QString setP1 = isShonen ? QStringLiteral("highschool_classroom") : (isShrine ? QStringLiteral("dojo_hall") : QStringLiteral("detective_office"));
    const QString setP2 = isShonen ? QStringLiteral("tokyo_rooftop")        : (isShrine ? QStringLiteral("rainy_alley") : QStringLiteral("rainy_alley"));
    const QString setP3 = isShonen ? QStringLiteral("tokyo_rooftop")        : (isShrine ? QStringLiteral("shrine_courtyard") : QStringLiteral("tokyo_rooftop"));
    const QString setP4 = QStringLiteral("shrine_courtyard");

    ws.locations = {
        {QStringLiteral("loc-") + setP1, Render3D::StagePropFactory::displayNameForSetKey(setP1), setP1, QStringLiteral("Midnight"), QStringLiteral("Noir Detective"), 4, {QStringLiteral("Case file open")}},
        {QStringLiteral("loc-") + setP2, Render3D::StagePropFactory::displayNameForSetKey(setP2), setP2, QStringLiteral("Night Rain"), QStringLiteral("Rainy Night"), 1, {QStringLiteral("Wet pavement")}},
        {QStringLiteral("loc-") + setP3, Render3D::StagePropFactory::displayNameForSetKey(setP3), setP3, QStringLiteral("Sunset"), QStringLiteral("Golden Sunset"), 3, {QStringLiteral("Final duel")}},
        {QStringLiteral("loc-") + setP4, Render3D::StagePropFactory::displayNameForSetKey(setP4), setP4, QStringLiteral("Dawn"), QStringLiteral("Shonen Daylight"), 2, {QStringLiteral("Case resolved")}},
    };
    if (spec.targetPages >= 5) {
        auto ensureLoc = [&](const QString &sk, const QString &tod, const QString &mood, int wfx, const QString &note) {
            const QString lid = QStringLiteral("loc-") + sk;
            for (const auto &ex : ws.locations) { if (ex.locationId == lid) return; }
            ws.locations.append({lid, Render3D::StagePropFactory::displayNameForSetKey(sk), sk, tod, mood, wfx, {note}});
        };
        ensureLoc(QStringLiteral("highschool_classroom"), QStringLiteral("Afternoon"), QStringLiteral("Shonen Daylight"), 0, QStringLiteral("Academy flashback"));
        ensureLoc(QStringLiteral("dojo_hall"), QStringLiteral("Dusk"), QStringLiteral("Dramatic Rim"), 3, QStringLiteral("Dojo duel"));
    }

    auto makePage = [&](int idx, const QString &title, const QList<QRectF> &rects) {
        PageNode pg;
        pg.id = QStringLiteral("auto-p%1").arg(idx + 1);
        pg.title = title;
        pg.templateLabel = QStringLiteral("Crow Noir %1-Panel").arg(rects.size());
        pg.layers = defaultMangaLayers();
        for (int i = 0; i < rects.size(); ++i) {
            PanelNode pn;
            pn.id = QStringLiteral("auto-p%1-n%2").arg(idx + 1).arg(i + 1);
            pn.label = QStringLiteral("Panel %1").arg(i + 1);
            pn.normalizedRect = rects[i];
            pn.scene3d.enabled = true;
            pn.scene3d.renderState = PanelRenderState::Live;
            pg.panels.append(pn);
        }
        return pg;
    };

    /* Page 1: 4 Asymmetric Panels — Detective Office + Noir Blinds */
    {
        const QList<QRectF> r1 = {
            QRectF(0.05, 0.04, 0.90, 0.28),
            QRectF(0.51, 0.34, 0.44, 0.30),
            QRectF(0.05, 0.34, 0.44, 0.30),
            QRectF(0.05, 0.66, 0.90, 0.29)
        };
        PageNode p1 = makePage(0, QStringLiteral("Page 1 — The Midnight File"), r1);
        // P1 N1: Wide establishing Kaito at office window
        {
            PanelNode &n = p1.panels[0];
            n.beat = QStringLiteral("Kaito studies the case file under Venetian blinds.");
            setStageSetOnScene(n.scene3d, setP1);
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("determined"), 0.85, 0.0, 10.0)};
            n.scene3d.camera = {QStringLiteral("Wide Establishing"), 12.0, 4.0, 3.10, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b1-1"), vertJp ? QStringLiteral("午前二時、雨の新宿") : QStringLiteral("2:00 AM. Rain over Shinjuku."), n.normalizedRect, true, vertJp, 0.05, 0.86, 0.13, QPointF(0.52, 0.35), QStringLiteral("Narration box")));
            n.balloons.append(makeBalloon(QStringLiteral("b1-2"), vertJp ? QStringLiteral("奴の痕跡だ…") : QStringLiteral("Her final trace..."), n.normalizedRect, false, vertJp, 0.10, 0.58, 0.11, QPointF(0.45, 0.32)));
        }
        // P1 N2: Reina's entrance (right side)
        {
            PanelNode &n = p1.panels[1];
            n.beat = QStringLiteral("Reina steps from the doorway shadow.");
            setStageSetOnScene(n.scene3d, setP1);
            n.scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Pointing Accuse"), QStringLiteral("smirk"), 0.90, 0.0, -16.0, QStringLiteral("Relaxed"), QStringLiteral("Pointing"))};
            n.scene3d.camera = {QStringLiteral("Bust"), -12.0, 3.0, 1.85, 36.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b1-3"), vertJp ? QStringLiteral("遅いよ、黒田") : QStringLiteral("Too slow, Kuroda."), n.normalizedRect, true, vertJp, 0.06, 0.60, 0.18, QPointF(0.56, 0.32)));
        }
        // P1 N3: Kaito's stunned disbelief close-up (left side)
        {
            PanelNode &n = p1.panels[2];
            n.beat = QStringLiteral("Kaito stares in disbelief at the revealed photograph.");
            setStageSetOnScene(n.scene3d, setP1);
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("disbelief"), 0.95, 0.0, 14.0)};
            n.scene3d.camera = {QStringLiteral("Close-Up"), 8.0, 2.0, 1.18, 34.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.scene3d.lt.speedlinesMode = 1;
            n.scene3d.lt.speedlinesStrength = 0.55;
            n.balloons.append(makeBalloon(QStringLiteral("b1-4"), vertJp ? QStringLiteral("まさか…お前が！") : QStringLiteral("Impossible... it was you!"), n.normalizedRect, false, vertJp, 0.06, 0.60, 0.18, QPointF(0.42, 0.38), QStringLiteral("Shout burst")));
        }
        // P1 N4: Two-character office standoff
        {
            PanelNode &n = p1.panels[3];
            n.beat = QStringLiteral("Kaito and Reina lock eyes across the office.");
            setStageSetOnScene(n.scene3d, setP1);
            n.scene3d.characters = {
                makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("determined"), 0.85, -0.52, 24.0),
                makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Pointing Accuse"), QStringLiteral("smirk"), 0.85, 0.52, -26.0, QStringLiteral("Relaxed"), QStringLiteral("Pointing"))
            };
            n.scene3d.camera = {QStringLiteral("Three-Quarter"), 10.0, 5.0, 2.95, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b1-5"), vertJp ? QStringLiteral("屋上で待つ") : QStringLiteral("Meet me on the roof."), n.normalizedRect, true, vertJp, 0.07, 0.58, 0.12, QPointF(0.68, 0.35)));
            n.objects.append(makeSfxObject(QStringLiteral("sfx-p1"), QStringLiteral("ゴゴゴ"), n.normalizedRect, 0.04, 0.72, 0.22, 0.22));
        }
        doc.pages.append(p1);
        ws.timeline.append({QStringLiteral("ev-p1"), 0, 3, QStringLiteral("loc-") + setP1, QStringLiteral("Reina reveals herself in the detective office and challenges Kaito to the rooftop."), {QStringLiteral("Case file open"), QStringLiteral("Rooftop ultimatum issued")}});
    }

    /* Page 2: 4 Dynamic Panels — Rainy Tokyo Alley + Manga Rain + Katana Ambush */
    {
        const QList<QRectF> r2 = {
            QRectF(0.05, 0.04, 0.90, 0.27),
            QRectF(0.51, 0.33, 0.44, 0.31),
            QRectF(0.05, 0.33, 0.44, 0.31),
            QRectF(0.05, 0.66, 0.90, 0.29)
        };
        PageNode p2 = makePage(1, QStringLiteral("Page 2 — Ambush in the Rain"), r2);
        p2.panels[1].polygonCorners = {QPointF(0.515, 0.33), QPointF(0.95, 0.33), QPointF(0.95, 0.64), QPointF(0.485, 0.64)};
        p2.panels[2].polygonCorners = {QPointF(0.05, 0.33), QPointF(0.495, 0.33), QPointF(0.465, 0.64), QPointF(0.05, 0.64)};
        // P2 N1: Renji draws katana in the wet alley
        {
            PanelNode &n = p2.panels[0];
            n.beat = QStringLiteral("Renji blocks the alley beneath pouring rain.");
            setStageSetOnScene(n.scene3d, setP2);
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("angry"), 0.90, 0.0, -10.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("kat-p2-1"));
            n.scene3d.camera = {QStringLiteral("Wide Establishing"), -12.0, 4.0, 3.05, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b2-1"), vertJp ? QStringLiteral("ここから先は通さん") : QStringLiteral("Not one step further."), n.normalizedRect, true, vertJp, 0.05, 0.86, 0.13, QPointF(0.54, 0.32)));
            n.objects.append(makeSfxObject(QStringLiteral("sfx-p2-rain"), QStringLiteral("ザアァァ"), n.normalizedRect, 0.05, 0.68, 0.24, 0.24));
        }
        // P2 N2: Renji gritTeeth close-up
        {
            PanelNode &n = p2.panels[1];
            n.beat = QStringLiteral("Renji grips his steel tightly.");
            setStageSetOnScene(n.scene3d, setP2);
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("gritTeeth"), 0.95, 0.0, -14.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
            n.scene3d.characters[0].enableHeadLookAt = true;
            n.scene3d.characters[0].lookAtX = -0.18; n.scene3d.characters[0].lookAtY = 1.48; n.scene3d.characters[0].lookAtZ = 1.25;
            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("kat-p2-2"));
            n.scene3d.camera = {QStringLiteral("Close-Up"), -8.0, 2.0, 1.25, 35.0, 0.0, 0.0, 0.0, -4.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.scene3d.lt.speedlinesMode = 2;
            n.scene3d.lt.speedlinesStrength = 0.55;
            n.balloons.append(makeBalloon(QStringLiteral("b2-2"), vertJp ? QStringLiteral("抜くぞ！") : QStringLiteral("Drawing steel!"), n.normalizedRect, true, vertJp, 0.06, 0.55, 0.18, QPointF(0.56, 0.38), QStringLiteral("Shout burst")));
        }
        // P2 N3: Kaito defensive guard
        {
            PanelNode &n = p2.panels[2];
            n.beat = QStringLiteral("Kaito raises his guard against the strike.");
            setStageSetOnScene(n.scene3d, setP2);
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Dramatic Guard"), QStringLiteral("determined"), 0.90, 0.0, 14.0, QStringLiteral("Open Palm"), QStringLiteral("Closed Fist"))};
            n.scene3d.camera = {QStringLiteral("Bust"), 10.0, 3.0, 1.78, 36.0, 0.0, 0.0, 0.0, 4.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b2-3"), vertJp ? QStringLiteral("どけ、蓮司！") : QStringLiteral("Stand aside, Renji!"), n.normalizedRect, false, vertJp, 0.06, 0.56, 0.18, QPointF(0.42, 0.35)));
        }
        // P2 N4: Two-char alley clash (Kaito left, Renji right — consistent 180° rule)
        {
            PanelNode &n = p2.panels[3];
            n.beat = QStringLiteral("Kaito faces Renji in the neon alley.");
            setStageSetOnScene(n.scene3d, setP2);
            n.scene3d.characters = {
                makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Action Punch"), QStringLiteral("determined"), 0.90, -0.52, 24.0, QStringLiteral("Closed Fist"), QStringLiteral("Closed Fist")),
                makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("angry"), 0.90, 0.52, -26.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))
            };
            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("kat-p2-4"));
            n.scene3d.camera = {QStringLiteral("Three-Quarter"), 12.0, 4.0, 3.05, 38.0, 0.0, 0.0, 0.0, -3.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.scene3d.lt.speedlinesMode = 1;
            n.scene3d.lt.speedlinesStrength = 0.60;
            n.objects.append(makeSfxObject(QStringLiteral("sfx-p2-slash"), QStringLiteral("シャキーン!"), n.normalizedRect, 0.68, 0.08, 0.28, 0.22));
        }
        doc.pages.append(p2);
        ws.timeline.append({QStringLiteral("ev-p2"), 1, 3, QStringLiteral("loc-") + setP2, QStringLiteral("Renji ambushes Kaito with his katana in the rainy alley."), {QStringLiteral("Renji draws katana")}});
    }

    /* Page 3: 4 High-Octane Panels — Tokyo Rooftop Sunset Duel */
    if (spec.targetPages >= 3) {
        const QList<QRectF> r3 = {
            QRectF(0.05, 0.04, 0.90, 0.28),
            QRectF(0.51, 0.34, 0.44, 0.30),
            QRectF(0.05, 0.34, 0.44, 0.30),
            QRectF(0.05, 0.66, 0.90, 0.29)
        };
        PageNode p3 = makePage(2, QStringLiteral("Page 3 — Skyline Confrontation"), r3);
        // P3 N1: Wide rooftop sunset standoff (Kaito left, Reina right)
        {
            PanelNode &n = p3.panels[0];
            n.beat = QStringLiteral("Above the Tokyo skyline, embers drift at sunset.");
            setStageSetOnScene(n.scene3d, setP3);
            n.scene3d.characters = {
                makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("determined"), 0.90, -0.54, 22.0),
                makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("smirk"), 0.85, 0.54, -22.0)
            };
            n.scene3d.camera = {QStringLiteral("Wide Establishing"), 10.0, 5.0, 3.35, 39.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Golden Sunset"), 3, 0.14, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b3-1"), vertJp ? QStringLiteral("もう逃げ場はない") : QStringLiteral("Nowhere left to run."), n.normalizedRect, false, vertJp, 0.06, 0.62, 0.12, QPointF(0.32, 0.34)));
        }
        // P3 N2: Reina shock close-up
        {
            PanelNode &n = p3.panels[1];
            n.beat = QStringLiteral("Reina's smirk breaks into shock.");
            setStageSetOnScene(n.scene3d, setP3);
            n.scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Dramatic Guard"), QStringLiteral("shock"), 0.95, 0.0, -14.0)};
            n.scene3d.characters[0].enableHeadLookAt = true;
            n.scene3d.characters[0].lookAtX = -0.15; n.scene3d.characters[0].lookAtY = 1.48; n.scene3d.characters[0].lookAtZ = 1.20;
            n.scene3d.camera = {QStringLiteral("Close-Up"), -8.0, 2.0, 1.18, 34.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Golden Sunset"), 3, 0.14, ssaa);
            n.scene3d.lt.speedlinesMode = 2;
            n.scene3d.lt.speedlinesStrength = 0.62;
            n.balloons.append(makeBalloon(QStringLiteral("b3-2"), vertJp ? QStringLiteral("なぜ知っている！") : QStringLiteral("How do you know?!"), n.normalizedRect, true, vertJp, 0.06, 0.58, 0.18, QPointF(0.56, 0.38), QStringLiteral("Shout burst")));
        }
        // P3 N3: Kaito pointing accuse
        {
            PanelNode &n = p3.panels[2];
            n.beat = QStringLiteral("Kaito delivers the final deduction.");
            setStageSetOnScene(n.scene3d, setP3);
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Pointing Accuse"), QStringLiteral("determined"), 0.92, 0.0, 14.0, QStringLiteral("Relaxed"), QStringLiteral("Pointing"))};
            n.scene3d.camera = {QStringLiteral("Bust"), 10.0, 2.0, 1.78, 36.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Golden Sunset"), 3, 0.14, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b3-3"), vertJp ? QStringLiteral("真相は一つだ") : QStringLiteral("There is only one truth."), n.normalizedRect, false, vertJp, 0.06, 0.58, 0.18, QPointF(0.42, 0.35)));
        }
        // P3 N4: Final rooftop clash (same 180° left/right order!)
        {
            PanelNode &n = p3.panels[3];
            n.beat = QStringLiteral("Sunset wind whips past the chain-link fence.");
            setStageSetOnScene(n.scene3d, setP3);
            n.scene3d.characters = {
                makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Pointing Accuse"), QStringLiteral("determined"), 0.90, -0.52, 22.0, QStringLiteral("Relaxed"), QStringLiteral("Pointing")),
                makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Dramatic Guard"), QStringLiteral("gritTeeth"), 0.90, 0.52, -24.0, QStringLiteral("Open Palm"), QStringLiteral("Closed Fist"))
            };
            n.scene3d.camera = {QStringLiteral("Three-Quarter"), 12.0, 6.0, 3.05, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Golden Sunset"), 3, 0.14, ssaa);
            n.scene3d.lt.speedlinesMode = 1;
            n.scene3d.lt.speedlinesStrength = 0.50;
            n.objects.append(makeSfxObject(QStringLiteral("sfx-p3"), QStringLiteral("バッ!"), n.normalizedRect, 0.72, 0.70, 0.22, 0.22));
        }
        doc.pages.append(p3);
        ws.timeline.append({QStringLiteral("ev-p3"), 2, 3, QStringLiteral("loc-") + setP3, QStringLiteral("Kaito exposes Reina's motive on the rooftop at sunset."), {QStringLiteral("Motive exposed")}});
    }

    /* Page 4: 3-Panel Finale Splash — Shrine Courtyard + Sakura Petals */
    if (spec.targetPages >= 4) {
        const QList<QRectF> r4 = {
            QRectF(0.51, 0.04, 0.44, 0.34),
            QRectF(0.05, 0.04, 0.44, 0.34),
            QRectF(0.05, 0.40, 0.90, 0.55)
        };
        PageNode p4 = makePage(3, QStringLiteral("Page 4 — Dawn Under the Torii"), r4);
        // P4 N1: Renji lowers his head in sorrow
        {
            PanelNode &n = p4.panels[0];
            n.beat = QStringLiteral("Renji accepts the truth beneath the morning sky.");
            setStageSetOnScene(n.scene3d, setP4);
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("sorrow"), 0.85, 0.0, -10.0)};
            n.scene3d.camera = {QStringLiteral("Bust"), -10.0, 4.0, 1.80, 36.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Shonen Daylight"), 2, 0.12, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b4-1"), vertJp ? QStringLiteral("…俺の負けだ") : QStringLiteral("...My defeat."), n.normalizedRect, true, vertJp, 0.06, 0.58, 0.18, QPointF(0.55, 0.36)));
        }
        // P4 N2: Reina over shoulder departure
        {
            PanelNode &n = p4.panels[1];
            n.beat = QStringLiteral("Reina looks back one last time.");
            setStageSetOnScene(n.scene3d, setP4);
            n.scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("smirk"), 0.75, 0.0, 12.0)};
            n.scene3d.camera = {QStringLiteral("Bust"), 10.0, 3.0, 1.80, 36.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Shonen Daylight"), 2, 0.12, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b4-2"), vertJp ? QStringLiteral("また会おう") : QStringLiteral("Until next time."), n.normalizedRect, false, vertJp, 0.06, 0.58, 0.18, QPointF(0.45, 0.36)));
        }
        // P4 N3: Full-width Shrine Torii Splash Finale
        {
            PanelNode &n = p4.panels[2];
            n.beat = QStringLiteral("Kaito stands before the vermilion Torii gate as sakura petals fall.");
            setStageSetOnScene(n.scene3d, setP4);
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("happy"), 0.80, 0.0, 6.0)};
            n.scene3d.camera = {QStringLiteral("Three-Quarter"), 6.0, 3.0, 2.75, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Shonen Daylight"), 2, 0.12, ssaa);
            n.balloons.append(makeBalloon(QStringLiteral("b4-3"), vertJp ? QStringLiteral("夜は明けた") : QStringLiteral("Dawn has broken."), n.normalizedRect, true, vertJp, 0.06, 0.42, 0.12, QPointF(0.55, 0.32)));
            n.objects.append(makeSfxObject(QStringLiteral("sfx-p4-end"), vertJp ? QStringLiteral("第一話・完") : QStringLiteral("END OF CH. 1"), n.normalizedRect, 0.02, 0.81, 0.26, 0.15));
        }
        doc.pages.append(p4);
        ws.timeline.append({QStringLiteral("ev-p4"), 3, 2, QStringLiteral("loc-") + setP4, QStringLiteral("Case resolved at the shrine courtyard under drifting sakura petals."), {QStringLiteral("Case resolved")}});
    }

    /* Pages 5–8 (Wave 33 Flagship 8-Page Full Issue across ALL 6 architectural sets + JoltPhysics wind) */
    if (spec.targetPages >= 5) {
        const QList<QRectF> r4 = {
            QRectF(0.05, 0.04, 0.90, 0.27),
            QRectF(0.51, 0.33, 0.44, 0.29),
            QRectF(0.05, 0.33, 0.44, 0.29),
            QRectF(0.05, 0.64, 0.90, 0.31),
        };
        PageNode p5 = makePage(4, QStringLiteral("Page 5 — Academy Pact (Flashback)"), r4);
        const QString s5 = QStringLiteral("highschool_classroom");
        for (int i = 0; i < 4; ++i) {
            PanelNode &n = p5.panels[i];
            setStageSetOnScene(n.scene3d, s5);
            n.scene3d.lt.enableJoltPhysics = true;
            n.scene3d.windEnabled = true;
            n.scene3d.windStrength = 0.55;
            applyMoodToPanel(n.scene3d, QStringLiteral("Shonen Daylight"), 0, 0.12, ssaa);
        }
        p5.panels[0].scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("determined"), 0.85, -0.35, 16.0), makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("smirk"), 0.70, 0.35, -18.0)};
        p5.panels[0].scene3d.camera = {QStringLiteral("Three-Quarter"), 12.0, 2.0, 2.85, 36.0, 0.0, 0.0, 0.0, 0.0};
        p5.panels[0].balloons.append(makeBalloon(QStringLiteral("b5-1"), vertJp ? QStringLiteral("三年前、この教室で") : QStringLiteral("Three years ago..."), p5.panels[0].normalizedRect, true, vertJp, 0.06, 0.44, 0.10, QPointF(0.50, 0.35), QStringLiteral("Narration box")));
        p5.panels[1].scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Pointing Accuse"), QStringLiteral("determined"), 0.80, 0.0, -14.0)};
        p5.panels[1].scene3d.camera = {QStringLiteral("Bust"), -14.0, 2.0, 1.72, 35.0, 0.0, 0.0, 0.0, 0.0};
        p5.panels[1].balloons.append(makeBalloon(QStringLiteral("b5-2"), vertJp ? QStringLiteral("忘れないで、黒田") : QStringLiteral("Don't forget."), p5.panels[1].normalizedRect, false, vertJp, 0.05, 0.56, 0.16, QPointF(0.45, 0.34)));
        p5.panels[2].scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Thinking Chin"), QStringLiteral("neutral"), 0.50, 0.0, 14.0)};
        p5.panels[2].scene3d.camera = {QStringLiteral("Bust"), 12.0, 3.0, 1.78, 35.0, 0.0, 0.0, 0.0, 0.0};
        p5.panels[2].balloons.append(makeBalloon(QStringLiteral("b5-3"), vertJp ? QStringLiteral("約束は果たす") : QStringLiteral("I keep my vow."), p5.panels[2].normalizedRect, false, vertJp, 0.06, 0.54, 0.16, QPointF(0.52, 0.34)));
        p5.panels[3].scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("sad"), 0.70, -0.32, 10.0), makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("neutral"), 0.50, 0.36, -12.0)};
        p5.panels[3].scene3d.camera = {QStringLiteral("Three-Quarter"), -8.0, 2.0, 2.95, 38.0, 0.0, 0.0, 0.0, 0.0};
        p5.panels[3].balloons.append(makeBalloon(QStringLiteral("b5-4"), vertJp ? QStringLiteral("あの日の誓い") : QStringLiteral("That day's oath."), p5.panels[3].normalizedRect, true, vertJp, 0.06, 0.42, 0.10, QPointF(0.52, 0.34)));
        doc.pages.append(p5);
        ws.timeline.append({QStringLiteral("ev-p5"), 4, 2, QStringLiteral("loc-") + s5, QStringLiteral("Flashback pact in the sunlit academy classroom."), {QStringLiteral("Flashback")}});
    }

    if (spec.targetPages >= 6) {
        const QList<QRectF> r4 = {
            QRectF(0.05, 0.04, 0.90, 0.27),
            QRectF(0.51, 0.33, 0.44, 0.29),
            QRectF(0.05, 0.33, 0.44, 0.29),
            QRectF(0.05, 0.64, 0.90, 0.31),
        };
        PageNode p6 = makePage(5, QStringLiteral("Page 6 — Midnight Pursuit"), r4);
        p6.panels[1].polygonCorners = {QPointF(0.515, 0.33), QPointF(0.95, 0.33), QPointF(0.95, 0.62), QPointF(0.485, 0.62)};
        p6.panels[2].polygonCorners = {QPointF(0.05, 0.33), QPointF(0.495, 0.33), QPointF(0.465, 0.62), QPointF(0.05, 0.62)};
        const QString s6 = QStringLiteral("rainy_alley");
        for (int i = 0; i < 4; ++i) {
            PanelNode &n = p6.panels[i];
            setStageSetOnScene(n.scene3d, s6);
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.16, ssaa);
        }
        p6.panels[0].scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("angry"), 0.90, 0.0, -10.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
        attachKatanaToActor(p6.panels[0].scene3d, cRenji.id, QStringLiteral("kat-p6-1"));
        p6.panels[0].scene3d.camera = {QStringLiteral("Three-Quarter"), -14.0, 2.0, 2.70, 38.0, 0.0, 0.0, 0.0, 0.0};
        p6.panels[0].balloons.append(makeBalloon(QStringLiteral("b6-1"), vertJp ? QStringLiteral("雨音が消える") : QStringLiteral("The rain stops."), p6.panels[0].normalizedRect, true, vertJp, 0.06, 0.44, 0.10, QPointF(0.50, 0.35), QStringLiteral("Narration box")));
        p6.panels[1].scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Action Punch"), QStringLiteral("determined"), 0.95, 0.0, 20.0)};
        p6.panels[1].scene3d.characters[0].enableHeadLookAt = true;
        p6.panels[1].scene3d.characters[0].lookAtX = 0.22; p6.panels[1].scene3d.characters[0].lookAtY = 1.48; p6.panels[1].scene3d.characters[0].lookAtZ = 1.40;
        p6.panels[1].scene3d.camera = {QStringLiteral("Bust"), 18.0, -4.0, 1.78, 36.0, 0.0, 0.0, 0.0, 0.0};
        p6.panels[1].balloons.append(makeBalloon(QStringLiteral("b6-2"), vertJp ? QStringLiteral("逃がさない！") : QStringLiteral("Not escaping!"), p6.panels[1].normalizedRect, false, vertJp, 0.05, 0.56, 0.16, QPointF(0.45, 0.36), QStringLiteral("Shout burst")));
        p6.panels[2].scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Dramatic Guard"), QStringLiteral("angry"), 0.90, 0.0, -18.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
        attachKatanaToActor(p6.panels[2].scene3d, cRenji.id, QStringLiteral("kat-p6-3"));
        p6.panels[2].scene3d.camera = {QStringLiteral("Bust"), -16.0, 4.0, 1.74, 34.0, 0.0, 0.0, 0.0, 0.0};
        p6.panels[2].balloons.append(makeBalloon(QStringLiteral("b6-3"), vertJp ? QStringLiteral("来るか、探偵") : QStringLiteral("Come then."), p6.panels[2].normalizedRect, false, vertJp, 0.06, 0.54, 0.16, QPointF(0.52, 0.34)));
        p6.panels[3].scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("determined"), 0.85, -0.40, 24.0), makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("angry"), 0.85, 0.40, -24.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
        attachKatanaToActor(p6.panels[3].scene3d, cRenji.id, QStringLiteral("kat-p6-4"));
        p6.panels[3].scene3d.camera = {QStringLiteral("Three-Quarter"), 0.0, -4.0, 2.95, 38.0, 0.0, 0.0, 0.0, 0.0};
        p6.panels[3].objects.append(makeSfxObject(QStringLiteral("sfx-p6"), vertJp ? QStringLiteral("ドクン") : QStringLiteral("THUMP"), p6.panels[3].normalizedRect, 0.05, 0.72, 0.24, 0.18));
        doc.pages.append(p6);
        ws.timeline.append({QStringLiteral("ev-p6"), 5, 1, QStringLiteral("loc-") + s6, QStringLiteral("Midnight chase converges in the rainy alley."), {QStringLiteral("Pursuit")}});
    }

    if (spec.targetPages >= 7) {
        const QList<QRectF> r4 = {
            QRectF(0.05, 0.04, 0.90, 0.27),
            QRectF(0.51, 0.33, 0.44, 0.29),
            QRectF(0.05, 0.33, 0.44, 0.29),
            QRectF(0.05, 0.64, 0.90, 0.31),
        };
        PageNode p7 = makePage(6, QStringLiteral("Page 7 — The Blade's Verdict"), r4);
        p7.panels[1].polygonCorners = {QPointF(0.515, 0.33), QPointF(0.95, 0.33), QPointF(0.95, 0.62), QPointF(0.485, 0.62)};
        p7.panels[2].polygonCorners = {QPointF(0.05, 0.33), QPointF(0.495, 0.33), QPointF(0.465, 0.62), QPointF(0.05, 0.62)};
        const QString s7 = QStringLiteral("dojo_hall");
        for (int i = 0; i < 4; ++i) {
            PanelNode &n = p7.panels[i];
            setStageSetOnScene(n.scene3d, s7);
            n.scene3d.lt.enableJoltPhysics = true;
            n.scene3d.windEnabled = true;
            n.scene3d.windStrength = 0.75;
            applyMoodToPanel(n.scene3d, QStringLiteral("Dramatic Rim"), 3, 0.15, ssaa);
        }
        p7.panels[0].scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("angry"), 1.0, 0.25, -18.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip")), makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Dramatic Guard"), QStringLiteral("determined"), 0.90, -0.35, 22.0)};
        attachKatanaToActor(p7.panels[0].scene3d, cRenji.id, QStringLiteral("kat-p7-1"));
        p7.panels[0].scene3d.camera = {QStringLiteral("Three-Quarter"), 6.0, 2.0, 2.85, 38.0, 0.0, 0.0, 0.0, 0.0};
        p7.panels[0].objects.append(makeSfxObject(QStringLiteral("sfx-p7"), vertJp ? QStringLiteral("カキン！") : QStringLiteral("CLANG!"), p7.panels[0].normalizedRect, 0.06, 0.10, 0.24, 0.18));
        p7.panels[1].scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("surprised"), 0.85, 0.0, -14.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
        attachKatanaToActor(p7.panels[1].scene3d, cRenji.id, QStringLiteral("kat-p7-2"));
        p7.panels[1].scene3d.camera = {QStringLiteral("Bust"), -10.0, 2.0, 1.78, 35.0, 0.0, 0.0, 0.0, 0.0};
        p7.panels[1].balloons.append(makeBalloon(QStringLiteral("b7-2"), vertJp ? QStringLiteral("見切った…？") : QStringLiteral("He read it...?"), p7.panels[1].normalizedRect, false, vertJp, 0.05, 0.56, 0.16, QPointF(0.45, 0.34), QStringLiteral("Thought cloud")));
        p7.panels[2].scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Pointing Accuse"), QStringLiteral("determined"), 0.95, 0.0, 12.0)};
        p7.panels[2].scene3d.camera = {QStringLiteral("Bust"), 10.0, 2.0, 1.74, 35.0, 0.0, 0.0, 0.0, 0.0};
        p7.panels[2].balloons.append(makeBalloon(QStringLiteral("b7-3"), vertJp ? QStringLiteral("もう終わりだ") : QStringLiteral("It is over."), p7.panels[2].normalizedRect, false, vertJp, 0.06, 0.54, 0.16, QPointF(0.52, 0.34)));
        p7.panels[3].scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("neutral"), 0.70, -0.35, 10.0), makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("sad"), 0.75, 0.35, -14.0)};
        p7.panels[3].scene3d.camera = {QStringLiteral("Three-Quarter"), -8.0, 2.0, 2.95, 38.0, 0.0, 0.0, 0.0, 0.0};
        p7.panels[3].balloons.append(makeBalloon(QStringLiteral("b7-4"), vertJp ? QStringLiteral("真実は消えない") : QStringLiteral("Truth stays."), p7.panels[3].normalizedRect, true, vertJp, 0.06, 0.42, 0.10, QPointF(0.52, 0.34)));
        doc.pages.append(p7);
        ws.timeline.append({QStringLiteral("ev-p7"), 6, 3, QStringLiteral("loc-") + s7, QStringLiteral("Final blade clash inside the wooden dojo hall."), {QStringLiteral("Verdict")}});
    }

    if (spec.targetPages >= 8) {
        const QList<QRectF> r3 = {
            QRectF(0.51, 0.04, 0.44, 0.34),
            QRectF(0.05, 0.04, 0.44, 0.34),
            QRectF(0.05, 0.40, 0.90, 0.55),
        };
        PageNode p8 = makePage(7, QStringLiteral("Page 8 — Dawn Over Shinjuku (Epilogue)"), r3);
        const QString s8 = QStringLiteral("shrine_courtyard");
        for (int i = 0; i < 3; ++i) {
            PanelNode &n = p8.panels[i];
            setStageSetOnScene(n.scene3d, s8);
            applyMoodToPanel(n.scene3d, QStringLiteral("Shonen Daylight"), 2, 0.12, ssaa);
        }
        p8.panels[0].scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("smirk"), 0.80, 0.0, 14.0)};
        p8.panels[0].scene3d.camera = {QStringLiteral("Bust"), 10.0, 2.0, 1.76, 35.0, 0.0, 0.0, 0.0, 0.0};
        p8.panels[0].balloons.append(makeBalloon(QStringLiteral("b8-1"), vertJp ? QStringLiteral("次の夜にまた") : QStringLiteral("Until next night."), p8.panels[0].normalizedRect, false, vertJp, 0.06, 0.56, 0.18, QPointF(0.45, 0.34)));
        p8.panels[1].scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("neutral"), 0.55, 0.0, -10.0)};
        p8.panels[1].scene3d.camera = {QStringLiteral("Bust"), -8.0, 2.0, 1.80, 35.0, 0.0, 0.0, 0.0, 0.0};
        p8.panels[1].balloons.append(makeBalloon(QStringLiteral("b8-2"), vertJp ? QStringLiteral("悪くないな") : QStringLiteral("Not bad."), p8.panels[1].normalizedRect, false, vertJp, 0.06, 0.54, 0.18, QPointF(0.52, 0.34)));
        p8.panels[2].scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Victory Peace"), QStringLiteral("happy"), 0.85, 0.0, 6.0)};
        p8.panels[2].scene3d.camera = {QStringLiteral("Three-Quarter"), 6.0, 3.0, 2.80, 38.0, 0.0, 0.0, 0.0, 0.0};
        p8.panels[2].balloons.append(makeBalloon(QStringLiteral("b8-3"), vertJp ? QStringLiteral("新しい朝が来る") : QStringLiteral("A new dawn."), p8.panels[2].normalizedRect, true, vertJp, 0.06, 0.44, 0.12, QPointF(0.55, 0.32)));
        p8.panels[2].objects.append(makeSfxObject(QStringLiteral("sfx-p8-end"), vertJp ? QStringLiteral("完結") : QStringLiteral("FIN"), p8.panels[2].normalizedRect, 0.03, 0.80, 0.22, 0.16));
        doc.pages.append(p8);
        ws.timeline.append({QStringLiteral("ev-p8"), 7, 2, QStringLiteral("loc-") + s8, QStringLiteral("Epilogue beneath the sunlit shrine torii gate."), {QStringLiteral("Epilogue")}});
    }

    return doc;
}

ProjectDocument MangaWorldEngine::generateOneShotManga(const OneShotSpec &spec)
{
    const bool vertJp = spec.enableJapaneseVerticalText;
    const bool ssaa = spec.enableSsaa2x;
    const int pageCount = std::clamp(spec.targetPages, 4, 6);
    const bool useCustom = (!spec.customScript.trimmed().isEmpty()
        || spec.storyPreset.trimmed().compare(QLatin1String("custom"), Qt::CaseInsensitive) == 0);

    ProjectDocument doc;
    doc.schemaVersion = 2;
    doc.readingDirection = vertJp ? ReadingDirection::Rtl : ReadingDirection::Ltr;
    doc.pageFormat = QStringLiteral("B5 Tankobon (127×182mm)");
    doc.lane = QStringLiteral("Crow Studio v12.0 One-Shot");
    doc.styleFormPack.id = QStringLiteral("crow-oneshot-ink");
    doc.styleFormPack.name = QStringLiteral("Shonen Jump B&W One-Shot");
    doc.styleFormPack.locked = true;
    doc.styleFormPack.ltStyleMode = 0;
    doc.styleFormPack.lineThickness = 1.35;
    doc.styleFormPack.screentoneDensity = 0.48;
    doc.styleFormPack.enableFaceSdf = true;
    doc.styleFormPack.enableHairAngelRing = true;
    doc.view.showCastLabels = false;
    doc.view.showBleed = false;
    doc.view.showSafe = false;
    doc.view.showHeading = false;
    doc.view.showRulers = false;
    doc.view.showGuides = false;

    /* Locked Cast Visual Bible (styleAnchors drive identical appearance across every panel) */
    CharacterCard cKaito = makeForgeCastMember(
        QStringLiteral("cast-kaito"),
        QStringLiteral("Kaito Kuroda"),
        QStringLiteral("Protagonist Inspector"),
        QStringLiteral("seinen_detective"),
        QStringLiteral("Tired inspector in charcoal trenchcoat and wire-frame glasses."));
    cKaito.styleAnchors = {
        QStringLiteral("1boy"), QStringLiteral("messy short black hair"), QStringLiteral("sharp tired eyes"),
        QStringLiteral("wire-frame glasses"), QStringLiteral("dark charcoal trenchcoat"),
        QStringLiteral("white shirt"), QStringLiteral("loosened black tie")
    };

    CharacterCard cReina = makeForgeCastMember(
        QStringLiteral("cast-reina"),
        QStringLiteral("Reina Kisaragi"),
        QStringLiteral("Watchmaker's Daughter"),
        QStringLiteral("noir_antagonist"),
        QStringLiteral("Razor-sharp strategist with silver-white bob hair and crimson scarf."));
    cReina.styleAnchors = {
        QStringLiteral("1girl"), QStringLiteral("white hair"), QStringLiteral("short hair"),
        QStringLiteral("bob cut"), QStringLiteral("scarf"), QStringLiteral("high-collar black coat"),
        QStringLiteral("sharp eyes")
    };

    CharacterCard cRenji = makeForgeCastMember(
        QStringLiteral("cast-renji"),
        QStringLiteral("Renji Takahashi"),
        QStringLiteral("Shrine Guardian Ronin"),
        QStringLiteral("ronin"),
        QStringLiteral("Loyal swordsman guarding Akane Shrine with a dark haori and katana."));
    cRenji.styleAnchors = {
        QStringLiteral("1boy"), QStringLiteral("dark hair high ponytail"), QStringLiteral("scar across nose"),
        QStringLiteral("black kimono"), QStringLiteral("black shirt"), QStringLiteral("dark samurai haori jacket"), QStringLiteral("hakama")
    };

    if (spec.castVrmOverrides.size() >= 1 && !spec.castVrmOverrides[0].trimmed().isEmpty()) {
        cKaito.vrmFilePath = spec.castVrmOverrides[0].trimmed();
    }
    if (spec.castVrmOverrides.size() >= 2 && !spec.castVrmOverrides[1].trimmed().isEmpty()) {
        cReina.vrmFilePath = spec.castVrmOverrides[1].trimmed();
    }
    if (spec.castVrmOverrides.size() >= 3 && !spec.castVrmOverrides[2].trimmed().isEmpty()) {
        cRenji.vrmFilePath = spec.castVrmOverrides[2].trimmed();
    }
    doc.cast = {cKaito, cReina, cRenji};

    WorldStateGraph &ws = doc.worldState;
    ws.optInFeedbackEnabled = false;
    ws.recordedFeedbackCount = 0;

    auto makePage = [&](int idx, const QString &title, const QString &tplLabel, const QList<QRectF> &rects) {
        PageNode pg;
        pg.id = QStringLiteral("os-p%1").arg(idx + 1);
        pg.title = title;
        pg.templateLabel = tplLabel;
        pg.layers = defaultMangaLayers();
        for (int i = 0; i < rects.size(); ++i) {
            PanelNode pn;
            pn.id = QStringLiteral("os-p%1-n%2").arg(idx + 1).arg(i + 1);
            pn.label = QStringLiteral("Panel %1").arg(i + 1);
            pn.normalizedRect = rects[i];
            pn.scene3d.enabled = true;
            pn.scene3d.renderState = PanelRenderState::Live;
            pg.panels.append(pn);
        }
        return pg;
    };

    auto makeWideBalloon = [&](
        const QString &id,
        const QString &text,
        const QRectF &panelRect,
        double leftFrac,
        double topFrac,
        double widthFrac,
        double heightFrac,
        const QPointF &tailTargetPanelNorm,
        const QString &styleName = QStringLiteral("Dialogue oval")) -> SpeechBalloonNode {
        SpeechBalloonNode bn;
        bn.id = id;
        bn.label = id;
        bn.text = text;
        bn.normalizedRect = QRectF(
            panelRect.left() + panelRect.width() * leftFrac,
            panelRect.top() + panelRect.height() * topFrac,
            panelRect.width() * widthFrac,
            panelRect.height() * heightFrac);
        bn.tailAnchor = QPointF(
            panelRect.left() + panelRect.width() * tailTargetPanelNorm.x(),
            panelRect.top() + panelRect.height() * tailTargetPanelNorm.y());
        bn.styleName = styleName;
        bn.verticalText = vertJp;
        bn.autoFitText = true;
        bn.textFontSizeOverride = (styleName == QLatin1String("Narration box")) ? 11 : 12;
        bn.textBoldOverride = (styleName == QLatin1String("Shout burst"));
        bn.textBoldOverrideSet = true;
        return bn;
    };

    /* Custom Script One-Shot synthesis — Structured Manga Script Director (backward-compatible w/ plain prose) */
    if (useCustom && !spec.customScript.trimmed().isEmpty()) {
        doc.title = !spec.title.trimmed().isEmpty() ? spec.title.trimmed() : QStringLiteral("CUSTOM ONE-SHOT");
        doc.storyLogline = spec.customScript.trimmed().left(220);
        ws.storyArcTitle = doc.title;

        auto setKeyFromText = [](const QString &t) -> QString {
            const QString low = t.toLower();
            if (low.contains(QLatin1String("alley")) || low.contains(QLatin1String("rain")) || low.contains(QLatin1String("street")))
                return QStringLiteral("rainy_alley");
            if (low.contains(QLatin1String("rooftop")) || low.contains(QLatin1String("skyline")) || low.contains(QLatin1String("train")) || low.contains(QLatin1String("roof")))
                return QStringLiteral("tokyo_rooftop");
            if (low.contains(QLatin1String("shrine")) || low.contains(QLatin1String("torii")) || low.contains(QLatin1String("dawn")) || low.contains(QLatin1String("sakura")))
                return QStringLiteral("shrine_courtyard");
            if (low.contains(QLatin1String("class")) || low.contains(QLatin1String("school")) || low.contains(QLatin1String("academy")))
                return QStringLiteral("highschool_classroom");
            if (low.contains(QLatin1String("dojo")) || low.contains(QLatin1String("hall")))
                return QStringLiteral("dojo_hall");
            if (low.contains(QLatin1String("office")) || low.contains(QLatin1String("desk")) || low.contains(QLatin1String("precinct")))
                return QStringLiteral("detective_office");
            return QString();
        };
        auto moodForSet = [](const QString &sk, QString &outMood, int &outWeather) {
            if (sk == QLatin1String("rainy_alley")) { outMood = QStringLiteral("Rainy Night"); outWeather = 1; }
            else if (sk == QLatin1String("tokyo_rooftop")) { outMood = QStringLiteral("Golden Sunset"); outWeather = 3; }
            else if (sk == QLatin1String("shrine_courtyard")) { outMood = QStringLiteral("Shonen Daylight"); outWeather = 2; }
            else if (sk == QLatin1String("highschool_classroom")) { outMood = QStringLiteral("Shonen Daylight"); outWeather = 0; }
            else if (sk == QLatin1String("dojo_hall")) { outMood = QStringLiteral("Dramatic Rim"); outWeather = 3; }
            else { outMood = QStringLiteral("Noir Detective"); outWeather = 4; }
        };
        auto resolveCast = [&](const QString &name) -> const CharacterCard * {
            const QString low = name.trimmed().toLower();
            if (low.isEmpty()) return nullptr;
            for (const CharacterCard &card : doc.cast) {
                const QString fullLow = card.name.toLower();
                const QString firstLow = fullLow.section(QLatin1Char(' '), 0, 0);
                if (low == fullLow || low == firstLow || fullLow.contains(low)) {
                    return &card;
                }
            }
            return nullptr;
        };

        struct ScriptPanelItem {
            QString setKey = QStringLiteral("detective_office");
            QString beat;
            QString dialogue;
            QString balloonStyle = QStringLiteral("Dialogue oval");
            QString sfx;
            bool isSilent = false;
            int speakerIdx = -1; // -1 unspecified, 0..2 cast index
            bool twoChar = false;
            int secondCharIdx = 1;
            QString poseHint;
            QString exprHint;
            bool equipKatana = false;
            int speedlines = 0;
        };

        const bool hasStructuredMarkers = spec.customScript.contains(QRegularExpression(
            QStringLiteral("(\\[SCENE:|\\[SILENT|\\[SFX:|^(?:INT\\.|EXT\\.|NARRATOR:|SFX:|[A-Z]{2,}(?:\\s*\\([^)]+\\))?:))"),
            QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption));

        QList<ScriptPanelItem> parsedItems;
        if (hasStructuredMarkers) {
            QString curSet = QStringLiteral("detective_office");
            const QStringList lines = spec.customScript.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
            const QRegularExpression reScene(QStringLiteral("^\\s*(?:\\[\\s*SCENE\\s*:\\s*([^\\]]+)\\]|(?:INT|EXT)\\.\\s*(.+))$"), QRegularExpression::CaseInsensitiveOption);
            const QRegularExpression reSilent(QStringLiteral("^\\s*\\[\\s*SILENT(?:\\s*:\\s*([^\\]]*))?\\]\\s*$"), QRegularExpression::CaseInsensitiveOption);
            const QRegularExpression reSfx(QStringLiteral("^\\s*(?:\\[\\s*SFX\\s*:\\s*([^\\]]+)\\]|SFX\\s*:\\s*(.+))$"), QRegularExpression::CaseInsensitiveOption);
            const QRegularExpression reSpeak(QStringLiteral("^\\s*([A-Za-z][A-Za-z0-9_ ]{0,24}?)(?:\\s*\\(([^)]+)\\))?\\s*:\\s*(.+)$"));

            auto applyActionKeywords = [&](const QString &txt, ScriptPanelItem &it) {
                const QString low = txt.toLower();
                if (low.contains(QLatin1String("katana")) || low.contains(QLatin1String("blade")) || low.contains(QLatin1String("slash")) || low.contains(QLatin1String("sword"))) {
                    it.poseHint = QStringLiteral("Katana Draw");
                    it.equipKatana = true;
                    it.speedlines = 1;
                    if (it.exprHint.isEmpty()) it.exprHint = QStringLiteral("angry");
                } else if (low.contains(QLatin1String("run")) || low.contains(QLatin1String("dash")) || low.contains(QLatin1String("sprint"))) {
                    it.poseHint = QStringLiteral("Dynamic Run");
                    it.speedlines = 1;
                } else if (low.contains(QLatin1String("tears")) || low.contains(QLatin1String("grief")) || low.contains(QLatin1String("kneel")) || low.contains(QLatin1String("weep"))) {
                    it.poseHint = QStringLiteral("Kneeling Despair");
                    it.exprHint = QStringLiteral("sorrow");
                }
                int hitCount = 0;
                int firstIdx = -1, secondIdx = -1;
                for (int ci = 0; ci < doc.cast.size(); ++ci) {
                    const QString first = doc.cast[ci].name.section(QLatin1Char(' '), 0, 0).toLower();
                    if (low.contains(first)) {
                        if (firstIdx < 0) firstIdx = ci;
                        else if (secondIdx < 0) secondIdx = ci;
                        ++hitCount;
                    }
                }
                if (hitCount >= 2 && firstIdx >= 0 && secondIdx >= 0) {
                    it.twoChar = true;
                    it.speakerIdx = firstIdx;
                    it.secondCharIdx = secondIdx;
                } else if (it.speakerIdx < 0 && firstIdx >= 0) {
                    it.speakerIdx = firstIdx;
                }
            };

            for (const QString &rawLn : lines) {
                const QString ln = rawLn.trimmed();
                if (ln.isEmpty()) continue;

                if (const auto m = reScene.match(ln); m.hasMatch()) {
                    const QString desc = !m.captured(1).isEmpty() ? m.captured(1) : m.captured(2);
                    const QString sk = setKeyFromText(desc);
                    if (!sk.isEmpty()) curSet = sk;
                    continue;
                }
                if (const auto m = reSilent.match(ln); m.hasMatch()) {
                    ScriptPanelItem it;
                    it.setKey = curSet;
                    it.isSilent = true;
                    it.beat = m.captured(1).trimmed().isEmpty()
                        ? QStringLiteral("Quiet atmospheric pause.") : m.captured(1).trimmed();
                    applyActionKeywords(it.beat, it);
                    parsedItems.append(it);
                    continue;
                }
                if (const auto m = reSfx.match(ln); m.hasMatch()) {
                    const QString sfxVal = (!m.captured(1).isEmpty() ? m.captured(1) : m.captured(2)).trimmed();
                    if (!parsedItems.isEmpty() && parsedItems.last().sfx.isEmpty()) {
                        parsedItems.last().sfx = sfxVal;
                    } else {
                        ScriptPanelItem it;
                        it.setKey = curSet;
                        it.isSilent = true;
                        it.sfx = sfxVal;
                        it.beat = QStringLiteral("Impact moment: ") + sfxVal;
                        parsedItems.append(it);
                    }
                    continue;
                }
                if (const auto m = reSpeak.match(ln); m.hasMatch()) {
                    const QString spk = m.captured(1).trimmed();
                    const QString emo = m.captured(2).trimmed().toLower();
                    const QString lineText = m.captured(3).trimmed();
                    ScriptPanelItem it;
                    it.setKey = curSet;
                    it.dialogue = lineText;
                    it.beat = QStringLiteral("%1: %2").arg(spk, lineText);
                    if (spk.compare(QLatin1String("NARRATOR"), Qt::CaseInsensitive) == 0
                        || spk.compare(QLatin1String("CAPTION"), Qt::CaseInsensitive) == 0) {
                        it.balloonStyle = QStringLiteral("Narration box");
                    } else {
                        if (const CharacterCard *cc = resolveCast(spk)) {
                            for (int ci = 0; ci < doc.cast.size(); ++ci) {
                                if (doc.cast[ci].id == cc->id) { it.speakerIdx = ci; break; }
                            }
                        }
                        if (emo.contains(QLatin1String("whisper"))) {
                            it.balloonStyle = QStringLiteral("Whisper");
                            it.exprHint = QStringLiteral("somber");
                        } else if (emo.contains(QLatin1String("shout")) || emo.contains(QLatin1String("yell")) || emo.contains(QLatin1String("scream"))) {
                            it.balloonStyle = QStringLiteral("Shout burst");
                            it.exprHint = QStringLiteral("angry");
                            it.speedlines = 2;
                        } else if (emo.contains(QLatin1String("thought")) || emo.contains(QLatin1String("think"))) {
                            it.balloonStyle = QStringLiteral("Thought cloud");
                            it.poseHint = QStringLiteral("Thinking Chin");
                        } else {
                            it.balloonStyle = QStringLiteral("Dialogue oval");
                            if (!emo.isEmpty()) it.exprHint = emo;
                        }
                    }
                    applyActionKeywords(lineText, it);
                    parsedItems.append(it);
                    continue;
                }

                ScriptPanelItem it;
                it.setKey = curSet;
                it.beat = ln;
                const QString maybeSet = setKeyFromText(ln);
                if (!maybeSet.isEmpty()) { curSet = maybeSet; it.setKey = curSet; }
                applyActionKeywords(ln, it);
                if (!it.twoChar && !it.equipKatana) {
                    it.dialogue = ln;
                    it.balloonStyle = QStringLiteral("Narration box");
                } else {
                    it.isSilent = true;
                }
                parsedItems.append(it);
            }
        }

        ws.activeLocationId = QStringLiteral("loc-detective_office");
        ws.characters = {
            {cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("loc-detective_office"), QStringLiteral("left"), QStringLiteral("determined"), QStringLiteral("Hero Confident"), QString(), {QStringLiteral("glasses"), QStringLiteral("trenchcoat")}},
            {cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("loc-detective_office"), QStringLiteral("right"), QStringLiteral("smirk"), QStringLiteral("Arms Crossed"), QString(), {QStringLiteral("crimson_scarf")}},
            {cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("loc-rainy_alley"), QStringLiteral("right"), QStringLiteral("angry"), QStringLiteral("Katana Draw"), QStringLiteral("katana"), {QStringLiteral("haori")}},
        };

        const QStringList setsCycle = {
            QStringLiteral("detective_office"), QStringLiteral("rainy_alley"),
            QStringLiteral("tokyo_rooftop"), QStringLiteral("dojo_hall"),
            QStringLiteral("tokyo_rooftop"), QStringLiteral("shrine_courtyard")
        };
        const QStringList moodsCycle = {
            QStringLiteral("Noir Detective"), QStringLiteral("Rainy Night"),
            QStringLiteral("Rainy Night"), QStringLiteral("Dramatic Rim"),
            QStringLiteral("Golden Sunset"), QStringLiteral("Shonen Daylight")
        };
        const int weatherCycle[] = {4, 1, 1, 3, 3, 2};
        const QList<QList<QRectF>> layouts = {
            {QRectF(0.05, 0.04, 0.90, 0.27), QRectF(0.05, 0.33, 0.52, 0.30), QRectF(0.59, 0.33, 0.36, 0.30), QRectF(0.05, 0.65, 0.90, 0.30)},
            {QRectF(0.05, 0.04, 0.42, 0.52), QRectF(0.49, 0.04, 0.46, 0.25), QRectF(0.49, 0.31, 0.46, 0.25), QRectF(0.05, 0.58, 0.90, 0.37)},
            {QRectF(0.05, 0.04, 0.90, 0.23), QRectF(0.05, 0.29, 0.44, 0.29), QRectF(0.51, 0.29, 0.44, 0.29), QRectF(0.05, 0.60, 0.90, 0.35)},
            {QRectF(0.05, 0.04, 0.50, 0.28), QRectF(0.57, 0.04, 0.38, 0.28), QRectF(0.05, 0.34, 0.90, 0.30), QRectF(0.05, 0.66, 0.90, 0.29)},
            {QRectF(0.05, 0.04, 0.48, 0.30), QRectF(0.55, 0.04, 0.40, 0.30), QRectF(0.05, 0.36, 0.90, 0.59)},
            {QRectF(0.05, 0.04, 0.44, 0.36), QRectF(0.51, 0.04, 0.44, 0.36), QRectF(0.05, 0.42, 0.90, 0.53)}
        };

        auto ensureLocation = [&](const QString &sk, const QString &mood, int wfx, const QString &note) {
            for (const auto &l : ws.locations) { if (l.stageSetKey == sk) return; }
            ws.locations.append({QStringLiteral("loc-") + sk, Render3D::StagePropFactory::displayNameForSetKey(sk), sk,
                                 (sk == QLatin1String("shrine_courtyard")) ? QStringLiteral("Dawn") : QStringLiteral("Night"),
                                 mood, wfx, {note}});
        };

        if (!parsedItems.isEmpty()) {
            /* Ensure Renji always keeps katana only when in rainy_alley; match canonical WorldState to script */
            int itemCursor = 0;
            for (int pi = 0; pi < pageCount; ++pi) {
                const QList<QRectF> &rects = layouts[pi % layouts.size()];
                PageNode pg = makePage(pi, QStringLiteral("Page %1").arg(pi + 1),
                                       QStringLiteral("Scripted Layout %1 (%2p)").arg(pi + 1).arg(rects.size()), rects);
                QString pageFirstSetKey;
                for (int ni = 0; ni < rects.size(); ++ni) {
                    PanelNode &n = pg.panels[ni];
                    const ScriptPanelItem &it = parsedItems[itemCursor % parsedItems.size()];
                    ++itemCursor;
                    if (ni == 0) pageFirstSetKey = it.setKey;
                    QString mood;
                    int wfx = 0;
                    moodForSet(it.setKey, mood, wfx);
                    ensureLocation(it.setKey, mood, wfx, QStringLiteral("Script scene"));
                    setStageSetOnScene(n.scene3d, it.setKey);
                    applyMoodToPanel(n.scene3d, mood, wfx, 0.14, ssaa);
                    n.beat = it.beat;
                    if (it.speedlines > 0) {
                        n.scene3d.lt.speedlinesMode = it.speedlines;
                        n.scene3d.lt.speedlinesStrength = 0.52;
                    }
                    if (it.twoChar && doc.cast.size() >= 2) {
                        const int idxA = std::min(it.speakerIdx, it.secondCharIdx);
                        const int idxB = std::max(it.speakerIdx, it.secondCharIdx);
                        const CharacterCard &cA = doc.cast[std::clamp(idxA, 0, static_cast<int>(doc.cast.size()) - 1)];
                        const CharacterCard &cB = doc.cast[std::clamp(idxB, 0, static_cast<int>(doc.cast.size()) - 1)];
                        n.scene3d.characters = {
                            makeActor(cA.id, cA.name, cA.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("determined"), 0.85, -0.55, 22.0),
                            makeActor(cB.id, cB.name, cB.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("smirk"), 0.85, 0.55, -22.0)
                        };
                        if (it.setKey == QLatin1String("rainy_alley") && (cA.id == cRenji.id || cB.id == cRenji.id)) {
                            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("os-s-kat-%1-%2").arg(pi).arg(ni));
                        }
                        n.scene3d.camera = {QStringLiteral("Three-Quarter"), 6.0, 3.0, 3.10, 38.0, 0.0, 0.0, 0.0, 0.0};
                    } else if (it.isSilent && it.speakerIdx < 0 && !it.equipKatana) {
                        n.scene3d.camera = {QStringLiteral("Wide Establishing"), 6.0, 4.0, 3.20, 38.0, 0.0, 0.0, 0.0, 0.0};
                    } else {
                        const int cIdx = (it.speakerIdx >= 0 && it.speakerIdx < doc.cast.size())
                            ? it.speakerIdx : ((ni % 2 == 0) ? 0 : 1);
                        const CharacterCard &lead = doc.cast[cIdx];
                        const QString pose = !it.poseHint.isEmpty() ? it.poseHint
                            : ((lead.id == cRenji.id && it.setKey == QLatin1String("rainy_alley")) ? QStringLiteral("Katana Draw")
                               : (ni == 0 ? QStringLiteral("Hero Confident") : QStringLiteral("Over Shoulder")));
                        const QString expr = !it.exprHint.isEmpty() ? it.exprHint : QStringLiteral("determined");
                        n.scene3d.characters = {makeActor(lead.id, lead.name, lead.vrmFilePath, pose, expr, 0.86, 0.0, (ni % 2 == 0) ? 10.0 : -12.0)};
                        if ((it.equipKatana && lead.id == cRenji.id) || (lead.id == cRenji.id && it.setKey == QLatin1String("rainy_alley"))) {
                            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("os-s-kat-%1-%2").arg(pi).arg(ni));
                        }
                        const QString camPreset = (it.poseHint == QLatin1String("Kneeling Despair") || it.balloonStyle == QLatin1String("Thought cloud"))
                            ? QStringLiteral("Close-Up") : QStringLiteral("Bust");
                        n.scene3d.camera = {camPreset, 8.0, 2.0, (camPreset == QLatin1String("Close-Up")) ? 1.25 : 1.80, 35.0, 0.0, 0.0, 0.0, 0.0};
                    }
                    if (!it.sfx.isEmpty()) {
                        const QString sfxText = (it.sfx.contains(QLatin1String("SHING"), Qt::CaseInsensitive)
                                                 || it.sfx.contains(QLatin1String("ZASH"), Qt::CaseInsensitive))
                            ? (QStringLiteral("slash:") + it.sfx)
                            : it.sfx;
                        n.objects.append(makeSfxObject(QStringLiteral("os-s-sfx-%1-%2").arg(pi).arg(ni), sfxText,
                                                       n.normalizedRect, 0.62, 0.70, 0.34, 0.24));
                    }
                    if (!it.isSilent && !it.dialogue.isEmpty()) {
                        n.balloons.append(makeWideBalloon(
                            QStringLiteral("os-s-b-%1-%2").arg(pi).arg(ni),
                            it.dialogue.left(120),
                            n.normalizedRect,
                            (ni % 2 == 0) ? 0.03 : 0.56,
                            0.04,
                            0.41,
                            (it.balloonStyle == QLatin1String("Narration box")) ? 0.23 : 0.28,
                            QPointF(0.50, 0.35),
                            it.balloonStyle));
                    }
                }
                doc.pages.append(pg);
                ws.timeline.append({QStringLiteral("os-ev-%1").arg(pi + 1), pi, static_cast<int>(rects.size()),
                                    QStringLiteral("loc-") + (pageFirstSetKey.isEmpty() ? QStringLiteral("detective_office") : pageFirstSetKey),
                                    QStringLiteral("Structured script page %1").arg(pi + 1), {}});
            }
            return doc;
        }

        const QStringList rawLines = spec.customScript.split(
            QRegularExpression(QStringLiteral("[\\r\\n]+|(?<=[.!?])\\s+")), Qt::SkipEmptyParts);
        QStringList beats;
        for (const QString &ln : rawLines) {
            const QString t = ln.trimmed();
            if (!t.isEmpty()) beats.append(t);
        }
        if (beats.isEmpty()) beats.append(spec.customScript.trimmed());

        for (int sIdx = 0; sIdx < setsCycle.size(); ++sIdx) {
            ensureLocation(setsCycle[sIdx], moodsCycle[sIdx], weatherCycle[sIdx], QStringLiteral("Act ") + QString::number(sIdx + 1));
        }

        int beatCursor = 0;
        for (int pi = 0; pi < pageCount; ++pi) {
            const QList<QRectF> &rects = layouts[pi % layouts.size()];
            PageNode pg = makePage(pi, QStringLiteral("Page %1").arg(pi + 1),
                                   QStringLiteral("One-Shot Layout %1 (%2p)").arg(pi + 1).arg(rects.size()), rects);
            const QString sk = setsCycle[pi % setsCycle.size()];
            const QString mood = moodsCycle[pi % moodsCycle.size()];
            const int wfx = weatherCycle[pi % 6];
            for (int ni = 0; ni < rects.size(); ++ni) {
                PanelNode &n = pg.panels[ni];
                setStageSetOnScene(n.scene3d, sk);
                applyMoodToPanel(n.scene3d, mood, wfx, 0.14, ssaa);
                const QString beatLine = beats[beatCursor % beats.size()];
                ++beatCursor;
                n.beat = beatLine;
                const bool isSilent = ((pi == 1 && ni == 3) || (pi == 3 && ni == 1));
                if (isSilent) {
                    n.scene3d.camera = {QStringLiteral("Wide Establishing"), 6.0, 4.0, 3.20, 38.0, 0.0, 0.0, 0.0, 0.0};
                    n.objects.append(makeSfxObject(QStringLiteral("os-c-sfx-%1-%2").arg(pi).arg(ni), QStringLiteral("ambient:SHAAA..."), n.normalizedRect, 0.04, 0.72, 0.34, 0.20));
                    continue;
                }
                const bool useTwo = (ni == rects.size() - 1 && (pi == 0 || pi == 2 || pi == 4));
                if (useTwo) {
                    n.scene3d.characters = {
                        makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("determined"), 0.85, -0.50, 22.0),
                        makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("smirk"), 0.85, 0.50, -22.0)
                    };
                    n.scene3d.camera = {QStringLiteral("Three-Quarter"), 8.0, 4.0, 3.00, 38.0, 0.0, 0.0, 0.0, 0.0};
                } else if (sk == QLatin1String("rainy_alley") && ni % 2 == 1) {
                    n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("angry"), 0.90, 0.0, -12.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
                    attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("os-c-kat-%1-%2").arg(pi).arg(ni));
                    n.scene3d.camera = {QStringLiteral("Hero Low-Angle"), -10.0, -6.0, 2.35, 36.0, 0.0, 0.0, 0.0, -4.0};
                } else {
                    const CharacterCard &lead = (ni % 2 == 0) ? cKaito : cReina;
                    n.scene3d.characters = {makeActor(lead.id, lead.name, lead.vrmFilePath,
                                                      (ni == 0) ? QStringLiteral("Hero Confident") : QStringLiteral("Over Shoulder"),
                                                      (pi >= 4) ? QStringLiteral("determined") : QStringLiteral("serious"),
                                                      0.85, 0.0, (ni % 2 == 0) ? 10.0 : -12.0)};
                    n.scene3d.camera = {(ni == 1) ? QStringLiteral("Close-Up") : QStringLiteral("Bust"), 8.0, 2.0, (ni == 1) ? 1.25 : 1.85, 35.0, 0.0, 0.0, 0.0, 0.0};
                }
                const QString bStyle = (pi == 0 && ni == 0) ? QStringLiteral("Narration box")
                    : ((pi == 2 && ni == 2) ? QStringLiteral("Thought cloud")
                    : ((pi == 3 && ni == 0) ? QStringLiteral("Whisper")
                    : ((pi == 4 && ni == rects.size() - 1) ? QStringLiteral("Shout burst") : QStringLiteral("Dialogue oval"))));
                n.balloons.append(makeWideBalloon(
                    QStringLiteral("os-c-b-%1-%2").arg(pi).arg(ni),
                    beatLine.left(110),
                    n.normalizedRect,
                    (ni % 2 == 0) ? 0.03 : 0.56,
                    0.05,
                    0.41,
                    (bStyle == QLatin1String("Narration box")) ? 0.24 : 0.28,
                    QPointF(0.50, 0.36),
                    bStyle));
            }
            doc.pages.append(pg);
            ws.timeline.append({QStringLiteral("os-ev-%1").arg(pi + 1), pi, static_cast<int>(rects.size()), QStringLiteral("loc-") + sk,
                                QStringLiteral("Custom story act page %1").arg(pi + 1), {}});
        }
        return doc;
    }

    /* Flagship 6-page Kishōtenketsu One-Shot: "THE VERMILION WATCH" */
    doc.title = !spec.title.trimmed().isEmpty() ? spec.title.trimmed() : QStringLiteral("THE VERMILION WATCH");
    doc.storyLogline = QStringLiteral("Inspector Kaito Kuroda investigates a pocket watch frozen at 2:14 AM—uncovering a precinct cover-up alongside watchmaker's daughter Reina Kisaragi and shrine guardian Renji Takahashi.");
    ws.storyArcTitle = doc.title;
    ws.activeLocationId = QStringLiteral("loc-detective_office");

    ws.characters = {
        {cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("loc-detective_office"), QStringLiteral("left"),  QStringLiteral("determined"), QStringLiteral("Seated Calm"), QString(), {QStringLiteral("glasses"), QStringLiteral("trenchcoat"), QStringLiteral("pocket_watch")}},
        {cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("loc-detective_office"), QStringLiteral("right"), QStringLiteral("smirk"),      QStringLiteral("Over Shoulder"), QString(), {QStringLiteral("crimson_scarf")}},
        {cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("loc-rainy_alley"),      QStringLiteral("right"), QStringLiteral("angry"),      QStringLiteral("Katana Draw"), QStringLiteral("katana"), {QStringLiteral("haori"), QStringLiteral("scar")}},
    };
    ws.locations = {
        {QStringLiteral("loc-detective_office"), Render3D::StagePropFactory::displayNameForSetKey(QStringLiteral("detective_office")), QStringLiteral("detective_office"), QStringLiteral("2:14 AM"), QStringLiteral("Noir Detective"), 4, {QStringLiteral("Stopped pocket watch found")}},
        {QStringLiteral("loc-rainy_alley"),      Render3D::StagePropFactory::displayNameForSetKey(QStringLiteral("rainy_alley")),      QStringLiteral("rainy_alley"),      QStringLiteral("Night Rain"), QStringLiteral("Rainy Night"), 1, {QStringLiteral("Akane Shrine steps")}},
        {QStringLiteral("loc-tokyo_rooftop"),    Render3D::StagePropFactory::displayNameForSetKey(QStringLiteral("tokyo_rooftop")),    QStringLiteral("tokyo_rooftop"),    QStringLiteral("4:52 AM"), QStringLiteral("Golden Sunset"), 3, {QStringLiteral("Above Shinjuku Station")}},
        {QStringLiteral("loc-shrine_courtyard"), Render3D::StagePropFactory::displayNameForSetKey(QStringLiteral("shrine_courtyard")), QStringLiteral("shrine_courtyard"), QStringLiteral("6:00 AM Dawn"), QStringLiteral("Shonen Daylight"), 2, {QStringLiteral("Truth revealed")}},
    };

    /* Page 1 — I. The Stopped Watch (4 panels: wide banner + 58/37 mid + wide bottom hook) */
    {
        const QList<QRectF> r1 = {
            QRectF(0.05, 0.04, 0.90, 0.27),
            QRectF(0.05, 0.33, 0.54, 0.30),
            QRectF(0.61, 0.33, 0.34, 0.30),
            QRectF(0.05, 0.65, 0.90, 0.30)
        };
        PageNode p1 = makePage(0, QStringLiteral("I. The Stopped Watch"), QStringLiteral("Ki — Establishing Noir (4p)"), r1);
        {
            PanelNode &n = p1.panels[0];
            n.beat = QStringLiteral("Kaito sits by rain-streaked Venetian blinds examining a brass pocket watch on his desk.");
            setStageSetOnScene(n.scene3d, QStringLiteral("detective_office"));
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Seated Calm"), QStringLiteral("determined"), 0.85, 0.0, 10.0)};
            n.scene3d.camera = {QStringLiteral("Wide Establishing"), 12.0, 4.0, 3.10, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b1-1"),
                QStringLiteral("SHINJUKU, 2:14 AM. SIX MONTHS SINCE MASTER WATCHMAKER KISARAGI VANISHED."),
                n.normalizedRect, 0.025, 0.05, 0.37, 0.29, QPointF(0.45, 0.45), QStringLiteral("Narration box")));
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b1-2"),
                QStringLiteral("Every cog is intact... so why did it stop at 2:14?"),
                n.normalizedRect, 0.63, 0.60, 0.34, 0.33, QPointF(0.58, 0.48), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p1.panels[1];
            n.beat = QStringLiteral("Close-up of Kaito holding the open brass pocket watch etched with a vermilion seal.");
            setStageSetOnScene(n.scene3d, QStringLiteral("detective_office"));
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Thinking Chin"), QStringLiteral("determined"), 0.90, 0.0, 12.0)};
            n.scene3d.camera = {QStringLiteral("Close-Up"), 8.0, 2.0, 1.24, 34.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b1-3"),
                QStringLiteral("That vermilion seal etched inside the gear... that's Akane Shrine."),
                n.normalizedRect, 0.03, 0.05, 0.49, 0.30, QPointF(0.48, 0.36), QStringLiteral("Thought cloud")));
        }
        {
            PanelNode &n = p1.panels[2];
            n.beat = QStringLiteral("Reina steps silently into the doorway shadow, crimson scarf catching the hall light.");
            n.polygonCorners = {QPointF(0.625, 0.33), QPointF(0.95, 0.33), QPointF(0.95, 0.63), QPointF(0.595, 0.63)};
            setStageSetOnScene(n.scene3d, QStringLiteral("detective_office"));
            n.scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("smirk"), 0.88, 0.0, -18.0)};
            n.scene3d.camera = {QStringLiteral("Bust"), -10.0, 2.0, 1.65, 35.0, 0.0, 0.0, 0.0, -3.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.objects.append(makeSfxObject(QStringLiteral("vw-sfx-klick"), QStringLiteral("ambient:KLICK!"), n.normalizedRect, 0.04, 0.72, 0.50, 0.22));
        }
        {
            PanelNode &n = p1.panels[3];
            n.beat = QStringLiteral("Kaito and Reina face each other across the dark office desk before the bell rings.");
            setStageSetOnScene(n.scene3d, QStringLiteral("detective_office"));
            n.scene3d.characters = {
                makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("disbelief"), 0.85, -0.52, 24.0),
                makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Pointing Accuse"), QStringLiteral("smirk"), 0.88, 0.52, -26.0, QStringLiteral("Relaxed"), QStringLiteral("Pointing"))
            };
            n.scene3d.camera = {QStringLiteral("Three-Quarter"), 10.0, 4.0, 2.95, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b1-4"),
                QStringLiteral("Put my father's watch down, Inspector... before the bell rings twice."),
                n.normalizedRect, 0.56, 0.03, 0.41, 0.26, QPointF(0.68, 0.36), QStringLiteral("Dialogue oval")));
            n.objects.append(makeSfxObject(QStringLiteral("vw-sfx-doom"), QStringLiteral("DOOM!!"), n.normalizedRect, 0.03, 0.70, 0.24, 0.24));
        }
        doc.pages.append(p1);
        ws.timeline.append({QStringLiteral("vw-ev-1"), 0, 4, QStringLiteral("loc-detective_office"), QStringLiteral("Reina interrupts Kaito inspecting the stopped 2:14 pocket watch."), {QStringLiteral("Vermilion seal noticed")}});
    }

    /* Page 2 — II. The Ledger in the Rain (5 panels: tall left + 2 stacked right + silent alley + ambush) */
    {
        const QList<QRectF> r2 = {
            QRectF(0.05, 0.04, 0.42, 0.50),
            QRectF(0.49, 0.04, 0.46, 0.24),
            QRectF(0.49, 0.30, 0.46, 0.24),
            QRectF(0.05, 0.56, 0.55, 0.39),
            QRectF(0.62, 0.56, 0.33, 0.39)
        };
        PageNode p2 = makePage(1, QStringLiteral("II. The Ledger in the Rain"), QStringLiteral("Sho — 5-Panel Tension Build (5p)"), r2);
        {
            PanelNode &n = p2.panels[0];
            n.beat = QStringLiteral("Kaito stares in stunned disbelief at Reina in the doorway.");
            setStageSetOnScene(n.scene3d, QStringLiteral("detective_office"));
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("disbelief"), 0.92, 0.0, 14.0)};
            n.scene3d.camera = {QStringLiteral("Close-Up"), 8.0, 2.0, 1.24, 34.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b2-1"),
                QStringLiteral("Reina?! The precinct swore you fled Tokyo the night he vanished!"),
                n.normalizedRect, 0.04, 0.04, 0.72, 0.21, QPointF(0.50, 0.34), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p2.panels[1];
            n.beat = QStringLiteral("Reina reveals the hidden ledger in a tense over-the-shoulder glance.");
            setStageSetOnScene(n.scene3d, QStringLiteral("detective_office"));
            n.scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("determined"), 0.88, 0.0, -14.0)};
            n.scene3d.camera = {QStringLiteral("Bust"), -10.0, 2.0, 1.78, 35.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Noir Detective"), 4, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b2-2"),
                QStringLiteral("They lied. Your chief wasn't investigating my father—he was burying his ledger."),
                n.normalizedRect, 0.02, 0.04, 0.36, 0.56, QPointF(0.48, 0.34), QStringLiteral("Dialogue oval")));
        }
        {
            /* Silent ma Beat #1: atmospheric rainy alley establishing shot (0 chars, 0 dialogue!) */
            PanelNode &n = p2.panels[2];
            n.beat = QStringLiteral("Empty rain-drenched Japanese stone alley leading toward the glowing shrine steps.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.camera = {QStringLiteral("Wide Establishing"), 6.0, 4.0, 3.20, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.objects.append(makeSfxObject(QStringLiteral("vw-sfx-rain"), QStringLiteral("ambient:SHAAAA!!"), n.normalizedRect, 0.05, 0.66, 0.42, 0.26));
        }
        {
            PanelNode &n = p2.panels[3];
            n.beat = QStringLiteral("Renji blocks the wet alley steps in pouring rain gripping his katana.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("angry"), 0.88, 0.0, -10.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("vw-kat-2-4"));
            n.scene3d.camera = {QStringLiteral("Hero Low-Angle"), -10.0, -6.0, 2.50, 37.0, 0.0, 0.0, 0.0, -3.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b2-4"),
                QStringLiteral("No police badge climbs these steps tonight."),
                n.normalizedRect, 0.04, 0.05, 0.52, 0.22, QPointF(0.48, 0.34), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p2.panels[4];
            n.beat = QStringLiteral("Extreme close-up of Renji clenching his teeth and drawing his katana.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("gritTeeth"), 0.95, 0.0, -14.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("vw-kat-2-5"));
            n.scene3d.camera = {QStringLiteral("Close-Up"), -8.0, 2.0, 1.24, 34.0, 0.0, 0.0, 0.0, -4.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.scene3d.lt.speedlinesMode = 2;
            n.scene3d.lt.speedlinesStrength = 0.55;
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b2-5"),
                QStringLiteral("DRAWING STEEL!"),
                n.normalizedRect, 0.05, 0.04, 0.72, 0.20, QPointF(0.50, 0.35), QStringLiteral("Shout burst")));
            n.objects.append(makeSfxObject(QStringLiteral("vw-sfx-shing"), QStringLiteral("slash:SHING!!"), n.normalizedRect, 0.16, 0.74, 0.76, 0.20));
        }
        doc.pages.append(p2);
        ws.timeline.append({QStringLiteral("vw-ev-2"), 1, 5, QStringLiteral("loc-rainy_alley"), QStringLiteral("Reina reveals the chief buried her father's ledger; Renji ambushes them in the alley."), {QStringLiteral("Renji draws blade")}});
    }

    /* Page 3 — III. Blade in the Downpour (4 diagonal slanted action panels) */
    {
        const QList<QRectF> r3 = {
            QRectF(0.05, 0.04, 0.90, 0.23),
            QRectF(0.05, 0.29, 0.44, 0.30),
            QRectF(0.51, 0.29, 0.44, 0.30),
            QRectF(0.05, 0.61, 0.90, 0.34)
        };
        PageNode p3 = makePage(2, QStringLiteral("III. Blade in the Downpour"), QStringLiteral("Action — Slanted Dynamic Cuts (4p)"), r3);
        p3.panels[0].polygonCorners = {QPointF(0.05, 0.04), QPointF(0.95, 0.04), QPointF(0.95, 0.25), QPointF(0.05, 0.285)};
        p3.panels[1].polygonCorners = {QPointF(0.05, 0.30), QPointF(0.495, 0.285), QPointF(0.465, 0.59), QPointF(0.05, 0.575)};
        p3.panels[2].polygonCorners = {QPointF(0.515, 0.285), QPointF(0.95, 0.27), QPointF(0.95, 0.59), QPointF(0.485, 0.59)};
        p3.panels[3].polygonCorners = {QPointF(0.05, 0.60), QPointF(0.95, 0.62), QPointF(0.95, 0.95), QPointF(0.05, 0.95)};
        {
            PanelNode &n = p3.panels[0];
            n.beat = QStringLiteral("Dynamic slanted katana slash arcing through sheets of rain.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("angry"), 0.95, 0.0, -16.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))};
            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("vw-kat-3-1"));
            n.scene3d.camera = {QStringLiteral("Low Dutch"), -14.0, -8.0, 2.30, 40.0, 0.0, 0.0, 0.0, 14.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.scene3d.lt.speedlinesMode = 1;
            n.scene3d.lt.speedlinesStrength = 0.62;
            n.objects.append(makeSfxObject(QStringLiteral("vw-sfx-zash"), QStringLiteral("slash:ZASH!!"), n.normalizedRect, 0.60, 0.14, 0.34, 0.62));
        }
        {
            PanelNode &n = p3.panels[1];
            n.beat = QStringLiteral("Kaito raises his arms in a defensive guard against the wet blade strike.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Dramatic Guard"), QStringLiteral("determined"), 0.92, 0.0, 14.0, QStringLiteral("Open Palm"), QStringLiteral("Closed Fist"))};
            n.scene3d.camera = {QStringLiteral("Bust"), 10.0, 2.0, 1.78, 36.0, 0.0, 0.0, 0.0, 4.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b3-2"),
                QStringLiteral("Wait—you're guarding the shrine, not hunting her!"),
                n.normalizedRect, 0.04, 0.03, 0.64, 0.25, QPointF(0.45, 0.34), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p3.panels[2];
            n.beat = QStringLiteral("Kaito and Renji locked in a fierce close clash in the rainy alley.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {
                makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Action Punch"), QStringLiteral("determined"), 0.92, -0.48, 24.0, QStringLiteral("Closed Fist"), QStringLiteral("Closed Fist")),
                makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Katana Draw"), QStringLiteral("gritTeeth"), 0.92, 0.48, -24.0, QStringLiteral("Relaxed"), QStringLiteral("Sword Grip"))
            };
            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("vw-kat-3-3"));
            n.scene3d.camera = {QStringLiteral("Three-Quarter"), 0.0, 4.0, 3.05, 38.0, 0.0, 0.0, 0.0, -3.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.scene3d.lt.speedlinesMode = 1;
            n.scene3d.lt.speedlinesStrength = 0.52;
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b3-3"),
                QStringLiteral("Kisaragi entrusted that watch to me! I won't hand it to dirty cops!"),
                n.normalizedRect, 0.28, 0.04, 0.68, 0.30, QPointF(0.65, 0.38), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p3.panels[3];
            n.beat = QStringLiteral("Reina steps between them holding the sprung-open brass pocket watch in the rain.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("angry"), 0.92, 0.0, -6.0, QStringLiteral("Open Palm"), QStringLiteral("Open Palm"))};
            n.scene3d.camera = {QStringLiteral("Wide Establishing"), 6.0, 2.0, 2.05, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.15, ssaa);
            n.scene3d.lt.speedlinesMode = 0;
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b3-4"),
                QStringLiteral("STOP! BOTH OF YOU—LOOK INSIDE THE GEARS!"),
                n.normalizedRect, 0.58, 0.04, 0.38, 0.26, QPointF(0.48, 0.32), QStringLiteral("Shout burst")));
            n.objects.append(makeSfxObject(QStringLiteral("vw-sfx-krak"), QStringLiteral("KRAK!!"), n.normalizedRect, 0.72, 0.66, 0.24, 0.26));
        }
        doc.pages.append(p3);
        ws.timeline.append({QStringLiteral("vw-ev-3"), 2, 4, QStringLiteral("loc-rainy_alley"), QStringLiteral("Kaito deflects Renji's slash; Reina springs open the pocket watch."), {QStringLiteral("Watch opened")}});
    }

    /* Page 4 — IV. The Twist at 2:14 (4 panels: wide reveal + tall silent gut-punch + stacked + rooftop transition) */
    {
        const QList<QRectF> r4 = {
            QRectF(0.05, 0.04, 0.90, 0.23),
            QRectF(0.05, 0.29, 0.36, 0.37),
            QRectF(0.43, 0.29, 0.52, 0.37),
            QRectF(0.05, 0.68, 0.90, 0.27)
        };
        PageNode p4 = makePage(3, QStringLiteral("IV. The Twist at 2:14"), QStringLiteral("Ten — Silent Gut-Punch Twist (4p)"), r4);
        {
            PanelNode &n = p4.panels[0];
            n.beat = QStringLiteral("Kaito stares down in shock reading the microfilm order hidden inside the watch.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Thinking Chin"), QStringLiteral("shock"), 0.92, 0.0, 8.0)};
            n.scene3d.camera = {QStringLiteral("Close-Up"), 8.0, 2.0, 1.24, 34.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b4-1"),
                QStringLiteral("My own chief... signed the 2:14 transfer order..."),
                n.normalizedRect, 0.03, 0.08, 0.36, 0.34, QPointF(0.45, 0.40), QStringLiteral("Whisper")));
        }
        {
            /* Silent ma Beat #2: Kaito's quiet resolve in pouring rain (ZERO dialogue!) */
            PanelNode &n = p4.panels[1];
            n.beat = QStringLiteral("Extreme close-up of Kaito clenching the pocket watch in pouring rain, grim resolve, tears or rain on glasses.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Kneeling Despair"), QStringLiteral("determined"), 0.95, 0.0, 6.0)};
            n.scene3d.camera = {QStringLiteral("Close-Up"), 4.0, 4.0, 1.18, 34.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.16, ssaa);
        }
        {
            PanelNode &n = p4.panels[2];
            n.beat = QStringLiteral("Renji lowers his katana in somber sorrow, speaking about the dawn express train.");
            setStageSetOnScene(n.scene3d, QStringLiteral("rainy_alley"));
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("sorrow"), 0.88, 0.0, -10.0)};
            attachKatanaToActor(n.scene3d, cRenji.id, QStringLiteral("vw-kat-4-3"));
            n.scene3d.camera = {QStringLiteral("Bust"), -10.0, 3.0, 1.82, 35.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Rainy Night"), 1, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b4-3"),
                QStringLiteral("The armored express leaves at dawn. Once it crosses the bay, he died for nothing."),
                n.normalizedRect, 0.02, 0.04, 0.42, 0.36, QPointF(0.46, 0.34), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p4.panels[3];
            n.beat = QStringLiteral("Tokyo rooftop above Shinjuku station at pre-dawn with floating embers and dramatic clouds.");
            setStageSetOnScene(n.scene3d, QStringLiteral("tokyo_rooftop"));
            n.scene3d.camera = {QStringLiteral("Wide Establishing"), 10.0, 5.0, 3.30, 39.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Golden Sunset"), 3, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b4-4"),
                QStringLiteral("4:52 AM — ABOVE SHINJUKU STATION. ONE ROOFTOP LEFT."),
                n.normalizedRect, 0.03, 0.08, 0.38, 0.28, QPointF(0.48, 0.45), QStringLiteral("Narration box")));
        }
        doc.pages.append(p4);
        ws.timeline.append({QStringLiteral("vw-ev-4"), 3, 4, QStringLiteral("loc-tokyo_rooftop"), QStringLiteral("Kaito learns his own chief signed the 2:14 order; race to the rooftop before dawn."), {QStringLiteral("Betrayal uncovered")}});
    }

    /* Page 5 — V. Climax Over Shinjuku (3 panels: 54/46 pair + MASSIVE 58% Hero Splash!) */
    if (pageCount >= 5) {
        const QList<QRectF> r5 = {
            QRectF(0.05, 0.04, 0.48, 0.30),
            QRectF(0.55, 0.04, 0.40, 0.30),
            QRectF(0.05, 0.36, 0.90, 0.59)
        };
        PageNode p5 = makePage(4, QStringLiteral("V. Climax Over Shinjuku"), QStringLiteral("Climax — Full-Width Hero Splash (3p)"), r5);
        {
            PanelNode &n = p5.panels[0];
            n.beat = QStringLiteral("Reina grips her crimson scarf in the fierce rooftop wind looking down at the train.");
            setStageSetOnScene(n.scene3d, QStringLiteral("tokyo_rooftop"));
            n.scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Dramatic Guard"), QStringLiteral("determined"), 0.90, 0.0, -12.0)};
            n.scene3d.camera = {QStringLiteral("Close-Up"), -8.0, 2.0, 1.36, 34.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Golden Sunset"), 3, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b5-1"),
                QStringLiteral("They've spotted us! The express pulls out in three minutes!"),
                n.normalizedRect, 0.03, 0.04, 0.46, 0.23, QPointF(0.46, 0.34), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p5.panels[1];
            n.beat = QStringLiteral("Renji smirks beside the rooftop chain-link fence as wind whips his haori.");
            setStageSetOnScene(n.scene3d, QStringLiteral("tokyo_rooftop"));
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("smirk"), 0.88, 0.0, -10.0)};
            n.scene3d.camera = {QStringLiteral("Bust"), -8.0, 2.0, 1.80, 35.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Golden Sunset"), 3, 0.14, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b5-2"),
                QStringLiteral("Then I'll hold the stairwell. Inspector—finish what my master started."),
                n.normalizedRect, 0.02, 0.04, 0.41, 0.44, QPointF(0.48, 0.32), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p5.panels[2];
            n.beat = QStringLiteral("Massive hero low-angle splash of Kaito charging forward and Reina behind him above Shinjuku rooftop, wind and glowing bell.");
            setStageSetOnScene(n.scene3d, QStringLiteral("tokyo_rooftop"));
            n.scene3d.characters = {
                makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Dynamic Run"), QStringLiteral("determined"), 0.95, -0.50, 20.0),
                makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("determined"), 0.90, 0.50, -18.0)
            };
            n.scene3d.camera = {QStringLiteral("Hero Low-Angle"), 8.0, -8.0, 3.05, 39.0, 0.0, 0.0, 0.0, -4.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Golden Sunset"), 3, 0.14, ssaa);
            n.scene3d.lt.speedlinesMode = 1;
            n.scene3d.lt.speedlinesStrength = 0.55;
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b5-3"),
                QStringLiteral("LET THE WHOLE CITY HEAR THE BELL RING!"),
                n.normalizedRect, 0.03, 0.03, 0.44, 0.16, QPointF(0.24, 0.27), QStringLiteral("Shout burst")));
            n.objects.append(makeSfxObject(QStringLiteral("vw-sfx-gooon"), QStringLiteral("ambient:GOOOON!!"), n.normalizedRect, 0.56, 0.72, 0.40, 0.22));
        }
        doc.pages.append(p5);
        ws.timeline.append({QStringLiteral("vw-ev-5"), 4, 3, QStringLiteral("loc-tokyo_rooftop"), QStringLiteral("Kaito and Reina make their final rooftop dash as Renji holds the stairwell."), {QStringLiteral("Signal bell rung")}});
    }

    /* Page 6 — VI. Dawn Under the Vermilion Torii (3 serene closing panels + 53% Finale Splash) */
    if (pageCount >= 6) {
        const QList<QRectF> r6 = {
            QRectF(0.05, 0.04, 0.44, 0.36),
            QRectF(0.51, 0.04, 0.44, 0.36),
            QRectF(0.05, 0.42, 0.90, 0.53)
        };
        PageNode p6 = makePage(5, QStringLiteral("VI. Dawn Under the Vermilion Torii"), QStringLiteral("Ketsu — Sunrise Finale Splash (3p)"), r6);
        {
            PanelNode &n = p6.panels[0];
            n.beat = QStringLiteral("Renji stands calm under falling sakura petals with his sword sheathed at dawn.");
            setStageSetOnScene(n.scene3d, QStringLiteral("shrine_courtyard"));
            n.scene3d.characters = {makeActor(cRenji.id, cRenji.name, cRenji.vrmFilePath, QStringLiteral("Arms Crossed"), QStringLiteral("happy"), 0.75, 0.0, -8.0)};
            n.scene3d.camera = {QStringLiteral("Bust"), -8.0, 3.0, 1.85, 36.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Shonen Daylight"), 2, 0.12, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b6-1a"),
                QStringLiteral("BY 6:00 AM, PROSECUTORS SEIZED THE 2:14 LEDGER."),
                n.normalizedRect, 0.03, 0.03, 0.60, 0.17, QPointF(0.45, 0.35), QStringLiteral("Narration box")));
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b6-1b"),
                QStringLiteral("You kept your word, Detective."),
                n.normalizedRect, 0.38, 0.72, 0.58, 0.22, QPointF(0.50, 0.56), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p6.panels[1];
            n.beat = QStringLiteral("Reina smiles softly looking over her shoulder beneath cherry blossoms at sunrise.");
            setStageSetOnScene(n.scene3d, QStringLiteral("shrine_courtyard"));
            n.scene3d.characters = {makeActor(cReina.id, cReina.name, cReina.vrmFilePath, QStringLiteral("Over Shoulder"), QStringLiteral("happy"), 0.80, 0.0, 12.0)};
            n.scene3d.camera = {QStringLiteral("Bust"), 10.0, 2.0, 1.80, 36.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Shonen Daylight"), 2, 0.12, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b6-2"),
                QStringLiteral("Broken clocks still tell the truth... if someone listens."),
                n.normalizedRect, 0.03, 0.03, 0.54, 0.20, QPointF(0.52, 0.28), QStringLiteral("Dialogue oval")));
        }
        {
            PanelNode &n = p6.panels[2];
            n.beat = QStringLiteral("Serene sunrise finale splash of Kaito standing beneath the vermilion torii gate as sakura petals drift in the wind.");
            setStageSetOnScene(n.scene3d, QStringLiteral("shrine_courtyard"));
            n.scene3d.characters = {makeActor(cKaito.id, cKaito.name, cKaito.vrmFilePath, QStringLiteral("Hero Confident"), QStringLiteral("happy"), 0.82, 0.0, 6.0)};
            n.scene3d.camera = {QStringLiteral("Three-Quarter"), 6.0, 3.0, 2.75, 38.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(n.scene3d, QStringLiteral("Shonen Daylight"), 2, 0.12, ssaa);
            n.balloons.append(makeWideBalloon(QStringLiteral("vw-b6-3"),
                QStringLiteral("2:15... time moves forward again."),
                n.normalizedRect, 0.60, 0.06, 0.36, 0.20, QPointF(0.55, 0.36), QStringLiteral("Thought cloud")));
            n.objects.append(makeSfxObject(QStringLiteral("vw-sfx-fin"), QStringLiteral("ambient:THE VERMILION WATCH - FIN"), n.normalizedRect, 0.03, 0.82, 0.56, 0.13));
        }
        doc.pages.append(p6);
        ws.timeline.append({QStringLiteral("vw-ev-6"), 5, 3, QStringLiteral("loc-shrine_courtyard"), QStringLiteral("Prosecutors seize the ledger at dawn; time ticks forward to 2:15."), {QStringLiteral("Case closed")}});
    }

    return doc;
}

ProjectDocument MangaWorldEngine::generateCastReferenceSheetDoc(const ProjectDocument &sourceDoc)
{
    ProjectDocument src = sourceDoc;
    if (src.cast.isEmpty()) {
        OneShotSpec defSpec;
        defSpec.storyPreset = QStringLiteral("vermilion_watch");
        defSpec.targetPages = 6;
        src = generateOneShotManga(defSpec);
    }

    ProjectDocument doc;
    doc.schemaVersion = 2;
    doc.title = QStringLiteral("VISUAL BIBLE — CAST REFERENCE SHEET");
    doc.storyLogline = QStringLiteral("3x3 Turnaround & Expression Sheet locking character designs across all panels.");
    doc.readingDirection = ReadingDirection::Ltr;
    doc.pageFormat = QStringLiteral("B5 Tankobon (127×182mm)");
    doc.lane = QStringLiteral("Crow Studio v13.0 Visual Bible");
    doc.cast = src.cast.mid(0, std::min<qsizetype>(3, src.cast.size()));
    doc.view.showCastLabels = false;
    doc.view.showBleed = false;
    doc.view.showSafe = false;
    doc.view.showHeading = false;
    doc.view.showRulers = false;
    doc.view.showGuides = false;

    PageNode pg;
    pg.id = QStringLiteral("cast-sheet-p1");
    pg.title = QStringLiteral("Cast Reference Sheet (3x3)");
    pg.templateLabel = QStringLiteral("Visual Bible 3x3 Grid (9p)");
    pg.layers = defaultMangaLayers();

    const int rows = static_cast<int>(doc.cast.size());
    const double marginX = 0.04;
    const double marginTop = 0.05;
    const double gap = 0.018;
    const double cellW = (1.0 - 2.0 * marginX - 2.0 * gap) / 3.0;
    const double cellH = (0.94 - marginTop - (rows - 1) * gap) / std::max(1, rows);

    for (int r = 0; r < rows; ++r) {
        const CharacterCard &card = doc.cast[r];
        const QString firstName = card.name.section(QLatin1Char(' '), 0, 0).toUpper();
        const bool isRenji = card.name.contains(QLatin1String("Renji"), Qt::CaseInsensitive);
        const bool isReina = card.name.contains(QLatin1String("Reina"), Qt::CaseInsensitive);
        const QString actionPose = isRenji ? QStringLiteral("Katana Draw")
            : (isReina ? QStringLiteral("Pointing Accuse") : QStringLiteral("Dynamic Run"));
        const QString exprPreset = isRenji ? QStringLiteral("angry")
            : (isReina ? QStringLiteral("smirk") : QStringLiteral("determined"));

        const QString captions[3] = {
            firstName + QStringLiteral(" — FRONT"),
            firstName + QStringLiteral(" — 3/4 ACTION"),
            firstName + QStringLiteral(" — EXPRESSION")
        };
        const QString poses[3] = { QStringLiteral("Hero Confident"), actionPose, QStringLiteral("Thinking Chin") };
        const QString exprs[3] = { QStringLiteral("neutral"), QStringLiteral("determined"), exprPreset };
        const QString cams[3] = { QStringLiteral("Bust"), QStringLiteral("Three-Quarter"), QStringLiteral("Close-Up") };
        const double dists[3] = { 1.75, 2.30, 1.24 };
        const double yaws[3] = { 0.0, isReina ? -22.0 : 22.0, isReina ? -10.0 : 10.0 };

        for (int c = 0; c < 3; ++c) {
            PanelNode pn;
            pn.id = QStringLiteral("cs-r%1-c%2").arg(r).arg(c);
            pn.label = captions[c];
            pn.beat = QStringLiteral("solo, %1, %2").arg(card.name, captions[c]);
            pn.normalizedRect = QRectF(
                marginX + c * (cellW + gap),
                marginTop + r * (cellH + gap),
                cellW,
                cellH);
            pn.scene3d.enabled = true;
            pn.scene3d.renderState = PanelRenderState::Live;
            pn.scene3d.characters = {
                makeActor(card.id, card.name, card.vrmFilePath, poses[c], exprs[c], 0.88, 0.0, yaws[c])
            };
            if (isRenji && c == 1) {
                attachKatanaToActor(pn.scene3d, card.id, QStringLiteral("cs-kat-%1-%2").arg(r).arg(c));
            }
            pn.scene3d.camera = {cams[c], yaws[c] * 0.5, 2.0, dists[c], 35.0, 0.0, 0.0, 0.0, 0.0};
            applyMoodToPanel(pn.scene3d, QStringLiteral("Shonen Daylight"), 0, 0.12, true);

            SpeechBalloonNode cap;
            cap.id = QStringLiteral("cs-b-%1-%2").arg(r).arg(c);
            cap.text = captions[c];
            cap.styleName = QStringLiteral("Narration box");
            cap.normalizedRect = QRectF(
                pn.normalizedRect.left() + pn.normalizedRect.width() * 0.04,
                pn.normalizedRect.top() + pn.normalizedRect.height() * 0.03,
                pn.normalizedRect.width() * 0.92,
                pn.normalizedRect.height() * 0.13);
            cap.tailAnchor = cap.normalizedRect.center();
            cap.autoFitText = true;
            cap.textFontSizeOverride = 10;
            pn.balloons.append(cap);
            pg.panels.append(pn);
        }
    }
    doc.pages.append(pg);
    return doc;
}

bool MangaWorldEngine::recordCreativeFeedbackEvent(
    WorldStateGraph &ws,
    const QString &eventType,
    const QString &summary,
    const QStringList &changedFields)
{
    /* Privacy-first default: NEVER write telemetry or training events without explicit opt-in. */
    if (!ws.optInFeedbackEnabled) {
        return false;
    }
    const QString root = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(root);
    QFile f(root + QStringLiteral("/feedback_ledger.jsonl"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        return false;
    }
    const QJsonObject ev{
        {QStringLiteral("timestamp"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("eventType"), eventType},
        {QStringLiteral("summary"), summary},
        {QStringLiteral("changedFields"), QJsonArray::fromStringList(changedFields)}
    };
    f.write(QJsonDocument(ev).toJson(QJsonDocument::Compact) + '\n');
    f.close();
    ++ws.recordedFeedbackCount;
    return true;
}

} // namespace CrowAi
