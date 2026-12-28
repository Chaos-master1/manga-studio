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
