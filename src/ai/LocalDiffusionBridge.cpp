#include "LocalDiffusionBridge.h"
#include "LocalHttpClient.h"
#include "OnnxAiEngine.h"
#include "../app/DocumentModel.h"
#include "../app/Panel3DManager.h"
#include "../render3d/WicImageCodec.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <limits>

namespace CrowAi
{
namespace
{

QString findExecutable(const QStringList &names)
{
    for (const QString &name : names) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            return found;
        }
    }
    const QString modelsDir = OnnxAiEngine::modelsDirectory();
    const QString appDir = QDir(modelsDir).filePath(QStringLiteral("../bin"));
    for (const QString &name : names) {
        const QString cand = QDir(appDir).filePath(name);
        if (QFileInfo::exists(cand)) {
            return QFileInfo(cand).absoluteFilePath();
        }
    }
    return {};
}

QString findFirstCheckpoint(const QString &explicitPath)
{
    if (!explicitPath.isEmpty() && QFileInfo::exists(explicitPath)) {
        return explicitPath;
    }
    const QDir modelsDir(OnnxAiEngine::modelsDirectory());
    const QStringList patterns = {QStringLiteral("*.gguf"), QStringLiteral("*.safetensors")};
    const QFileInfoList hits = modelsDir.entryInfoList(patterns, QDir::Files);
    if (!hits.isEmpty()) {
        return hits.first().absoluteFilePath();
    }
    return {};
}

QString encodeImagePngBase64(const QImage &img)
{
    if (img.isNull()) return {};
    const QString tmp = QDir::temp().filePath(
        QStringLiteral("crow_b64_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(10)));
    if (!Render3D::WicImageCodec::savePng(img, tmp)) {
        return {};
    }
    QFile f(tmp);
    QByteArray bytes;
    if (f.open(QIODevice::ReadOnly)) {
        bytes = f.readAll();
        f.close();
    }
    QFile::remove(tmp);
    return QString::fromLatin1(bytes.toBase64());
}

} // namespace

QString LocalDiffusionBridge::defaultMangaSidecarUrl()
{
    const QByteArray env = qgetenv("CROW_MANGA_RENDERER_URL");
    QString url = env.isEmpty()
        ? QStringLiteral("http://127.0.0.1:8788")
        : QString::fromUtf8(env).trimmed();
    while (url.endsWith(QLatin1Char('/'))) url.chop(1);
    return url;
}

QSize LocalDiffusionBridge::snapSdxlBucket(int w, int h)
{
    static const QSize kBuckets[] = {
        QSize(1024, 1024),
        QSize(1152, 896),
        QSize(1216, 832),
        QSize(1344, 768),
        QSize(896, 1152),
        QSize(832, 1216),
        QSize(768, 1344),
    };
    const double target = static_cast<double>(qMax(64, w)) / static_cast<double>(qMax(64, h));
    QSize best = kBuckets[0];
    double bestDiff = std::numeric_limits<double>::max();
    for (const QSize &b : kBuckets) {
        const double diff = std::abs((static_cast<double>(b.width()) / static_cast<double>(b.height())) - target);
        if (diff < bestDiff) {
            bestDiff = diff;
            best = b;
        }
    }
    return best;
}

ControlNetShotTuning LocalDiffusionBridge::recommendControlNetTuning(const PanelNode &panel)
{
    const PanelScene3D &sc = panel.scene3d;
    const QString cam = sc.camera.preset.toLower();
    int realChars = 0;
    bool hasActionPose = false;
    for (const Panel3DCharacter &ch : sc.characters) {
        if (ch.vrmFilePath.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
            continue;
        }
        ++realChars;
        const QString p = ch.posePreset.toLower();
        if (p.contains(QLatin1String("katana")) || p.contains(QLatin1String("action"))
            || p.contains(QLatin1String("midair")) || p.contains(QLatin1String("dynamic"))) {
            hasActionPose = true;
        }
    }

    if (cam.contains(QLatin1String("close-up")) || cam.contains(QLatin1String("closeup"))
        || (sc.camera.distance > 0.01 && sc.camera.distance <= 1.35)) {
        return {0.38, 0.04, 0.60, 0.20, QStringLiteral("closeup")};
    }
    if (realChars == 0) {
        return {0.44, 0.24, 0.70, 0.48, QStringLiteral("wide")};
    }
    if (cam.contains(QLatin1String("wide"))) {
        return {0.42, 0.08, 0.68, 0.28, QStringLiteral("wide")};
    }
    if (hasActionPose || cam.contains(QLatin1String("low")) || cam.contains(QLatin1String("dutch"))
        || std::abs(sc.camera.rollDeg) >= 8.0 || sc.lt.speedlinesMode > 0) {
        if (realChars >= 2) {
            return {0.52, 0.34, 0.76, 0.58, QStringLiteral("action")};
        }
        return {0.48, 0.10, 0.74, 0.32, QStringLiteral("action")};
    }
    return {0.44, 0.06, 0.68, 0.25, QStringLiteral("medium")};
}

QString LocalDiffusionBridge::buildMangaPromptForPanel(
    const PanelNode &panel,
    const ProjectDocument &doc,
    const QString &stylePreset)
{
    auto findCastCard = [&](const Panel3DCharacter &ch) -> const CharacterCard * {
        const QString lookId = ch.lookCharacterId;
        for (const CharacterCard &card : doc.cast) {
            if (!lookId.isEmpty() && card.id == lookId) return &card;
            if (!ch.id.isEmpty() && card.id == ch.id) return &card;
            if (!ch.displayName.isEmpty() && card.name.compare(ch.displayName, Qt::CaseInsensitive) == 0) return &card;
        }
        return nullptr;
    };

    auto characterIdentityTags = [&](const Panel3DCharacter &ch, bool concise) -> QString {
        if (const CharacterCard *card = findCastCard(ch); card && !card->styleAnchors.isEmpty()) {
            if (concise && card->styleAnchors.size() > 4) {
                return card->styleAnchors.mid(0, 4).join(QStringLiteral(", "));
            }
            return card->styleAnchors.join(QStringLiteral(", "));
        }
        const QString vlow = ch.vrmFilePath.toLower();
        const QString nlow = ch.displayName.toLower();
        if (vlow.contains(QLatin1String("shojo")) || nlow.contains(QLatin1String("witness")) || nlow.contains(QLatin1String("girl"))) {
            return concise ? QStringLiteral("1girl, long hair, school uniform")
                           : QStringLiteral("1girl, expressive anime girl, long hair, school uniform");
        }
        if (vlow.contains(QLatin1String("ronin")) || nlow.contains(QLatin1String("ronin"))) {
            return concise ? QStringLiteral("1boy, ronin, dark haori")
                           : QStringLiteral("1boy, ronin swordsman, dark haori coat, samurai attire");
        }
        return concise ? QStringLiteral("1boy, black hair, dark coat")
                       : QStringLiteral("1boy, anime male protagonist, messy black hair, dark coat, scarf");
    };

    auto mapPoseTag = [](const QString &raw) -> QString {
        const QString p = raw.trimmed().toLower();
        if (p.isEmpty()) return {};
        if (p.contains(QLatin1String("katana"))) return QStringLiteral("drawing sword, dynamic action pose");
        if (p.contains(QLatin1String("pointing"))) return QStringLiteral("pointing forward, foreshortening");
        if (p.contains(QLatin1String("victory")) || p.contains(QLatin1String("peace"))) return QStringLiteral("peace sign, gentle breeze");
        if (p.contains(QLatin1String("confident"))) return QStringLiteral("standing, confident stance");
        if (p.contains(QLatin1String("kneel"))) return QStringLiteral("kneeling, despair");
        if (p.contains(QLatin1String("shoulder"))) return QStringLiteral("looking over shoulder");
        if (p.contains(QLatin1String("guard"))) return QStringLiteral("defensive guard stance");
        if (p.contains(QLatin1String("punch"))) return QStringLiteral("punching, dynamic impact");
        if (p.contains(QLatin1String("arms crossed"))) return QStringLiteral("arms crossed");
        if (p.contains(QLatin1String("seated"))) return QStringLiteral("sitting calmly");
        if (p.contains(QLatin1String("thinking"))) return QStringLiteral("hand on chin, thinking");
        if (p.contains(QLatin1String("run"))) return QStringLiteral("running, motion blur");
        if (p.contains(QLatin1String("leap"))) return QStringLiteral("midair leap, dynamic pose");
        return p;
    };

    auto mapExprTag = [](const QString &raw) -> QString {
        const QString e = raw.trimmed().toLower();
        if (e.isEmpty()) return {};
        if (e.contains(QLatin1String("angry"))) return QStringLiteral("angry, furrowed brows, sharp eyes");
        if (e.contains(QLatin1String("smirk"))) return QStringLiteral("smirk, confident eyes");
        if (e.contains(QLatin1String("shock")) || e.contains(QLatin1String("surpris"))) return QStringLiteral("shocked, wide eyes");
        if (e.contains(QLatin1String("disbelief"))) return QStringLiteral("stunned disbelief, wide eyes");
        if (e.contains(QLatin1String("grit"))) return QStringLiteral("clenched teeth, fierce glare");
        if (e.contains(QLatin1String("sorrow")) || e.contains(QLatin1String("sad"))) return QStringLiteral("somber, sorrowful eyes");
        if (e.contains(QLatin1String("determined"))) return QStringLiteral("determined gaze");
        if (e.contains(QLatin1String("happy")) || e.contains(QLatin1String("smile"))) return QStringLiteral("soft smile");
        return e;
    };

    QStringList tags;
    const PanelScene3D &sc = panel.scene3d;
    QList<Panel3DCharacter> realChars;
    for (const Panel3DCharacter &ch : sc.characters) {
        if (!ch.vrmFilePath.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
            realChars.append(ch);
        }
    }

    if (realChars.isEmpty()) {
        tags << QStringLiteral("scenery, atmospheric establishing shot, no humans");
    } else if (realChars.size() == 1) {
        const Panel3DCharacter &ch = realChars.first();
        tags << QStringLiteral("solo");
        tags << characterIdentityTags(ch, false);
        const QString pt = mapPoseTag(ch.posePreset);
        if (!pt.isEmpty()) tags << pt;
        const QString et = mapExprTag(ch.expressionPreset);
        if (!et.isEmpty()) tags << et;
    } else {
        std::sort(realChars.begin(), realChars.end(), [](const Panel3DCharacter &a, const Panel3DCharacter &b) {
            return a.posX < b.posX;
        });
        tags << QStringLiteral("2people, %1 on left, %2 on right, facing each other")
            .arg(characterIdentityTags(realChars[0], true), characterIdentityTags(realChars[1], true));
        const QString pt = mapPoseTag(realChars[0].posePreset);
        if (!pt.isEmpty()) tags << pt;
        const QString et = mapExprTag(realChars[0].expressionPreset);
        if (!et.isEmpty()) tags << et;
    }

    /* Architectural 3D Sets & Props */
    for (const StagePropItem &pr : sc.props) {
        const QString pk = pr.propKey.toLower();
        if (pk.contains(QLatin1String("set/detective_office"))) tags << QStringLiteral("detective office interior, venetian blinds, desk");
        else if (pk.contains(QLatin1String("set/rainy_alley"))) tags << QStringLiteral("japanese rainy alley, wet pavement, stone steps");
        else if (pk.contains(QLatin1String("set/tokyo_rooftop"))) tags << QStringLiteral("tokyo rooftop, chain-link fence, city skyline");
        else if (pk.contains(QLatin1String("set/shrine_courtyard"))) tags << QStringLiteral("shinto shrine courtyard, torii gate, stone steps");
        else if (pk.contains(QLatin1String("set/highschool_classroom"))) tags << QStringLiteral("japanese classroom, desks, windows");
        else if (pk.contains(QLatin1String("set/dojo_hall"))) tags << QStringLiteral("japanese dojo interior, wooden floor");
        else if (pk.contains(QLatin1String("katana"))) tags << QStringLiteral("katana, gleaming blade");
        else if (pk.contains(QLatin1String("rooftop_fence"))) tags << QStringLiteral("chain-link fence, rooftop");
        else if (pk.contains(QLatin1String("torii"))) tags << QStringLiteral("torii gate, lantern");
        else if (pk.contains(QLatin1String("shrine_lantern"))) tags << QStringLiteral("stone lantern");
        else if (pk.contains(QLatin1String("street_lamp"))) tags << QStringLiteral("street lamp");
        else if (pk.contains(QLatin1String("classroom_desk"))) tags << QStringLiteral("school desk");
        else if (pk.contains(QLatin1String("cafe_table"))) tags << QStringLiteral("cafe table");
        else if (pk.contains(QLatin1String("cyber_arch"))) tags << QStringLiteral("neon archway");
    }
    for (const Panel3DCharacter &ch : sc.characters) {
        if (ch.vrmFilePath.contains(QLatin1String("rooftop_fence"), Qt::CaseInsensitive)) {
            tags << QStringLiteral("school rooftop, chain-link fence, city skyline");
        } else if (ch.vrmFilePath.contains(QLatin1String("torii_gate"), Qt::CaseInsensitive)) {
            tags << QStringLiteral("shinto shrine, torii gate, lantern");
        }
    }

    /* Key story nouns from beat text */
    const QString beatLow = panel.beat.toLower();
    static const char *kBeatNouns[] = {
        "pocket watch", "ledger", "photograph", "doorway", "bell",
        "train", "dawn", "sunrise", "wind", "tears", "silhouette", "sheathed"
    };
    int addedNouns = 0;
    for (const char *noun : kBeatNouns) {
        if (addedNouns >= 3) break;
        if (beatLow.contains(QLatin1String(noun))) {
            tags << QString::fromLatin1(noun);
            ++addedNouns;
        }
    }

    /* Camera framing */
    const QString cam = sc.camera.preset.toLower();
    if (cam.contains(QLatin1String("low-angle")) || cam.contains(QLatin1String("dutch")) || std::abs(sc.camera.rollDeg) >= 8.0) {
        tags << QStringLiteral("from below, dutch angle");
    } else if (cam.contains(QLatin1String("close-up")) || cam.contains(QLatin1String("closeup")) || cam.contains(QLatin1String("bust"))) {
        tags << QStringLiteral("upper body, close-up");
    } else if (cam.contains(QLatin1String("wide"))) {
        tags << QStringLiteral("wide shot");
    } else if (cam.contains(QLatin1String("three-quarter"))) {
        tags << QStringLiteral("cowboy shot");
    }

    /* Weather / lighting / speedlines */
    switch (sc.lt.weatherMode) {
    case 1: tags << QStringLiteral("pouring rain"); break;
    case 2: tags << QStringLiteral("falling sakura petals"); break;
    case 3: tags << QStringLiteral("floating embers"); break;
    case 4: tags << QStringLiteral("venetian blind shadows"); break;
    default: break;
    }
    if (sc.lt.backdropMode == 1) tags << QStringLiteral("dramatic sunset clouds");
    else if (sc.lt.backdropMode == 3) tags << QStringLiteral("dramatic night");
    if (sc.lt.speedlinesMode == 1) tags << QStringLiteral("speed lines");
    else if (sc.lt.speedlinesMode == 2) tags << QStringLiteral("focus lines");

    const QString sLow = stylePreset.toLower();
    if (sLow.contains(QLatin1String("webtoon")) || sLow.contains(QLatin1String("color"))) {
        tags << QStringLiteral("vibrant rim light");
    } else if (sLow.contains(QLatin1String("seinen")) || sLow.contains(QLatin1String("gritty"))) {
        tags << QStringLiteral("heavy crosshatching");
    } else {
        tags << QStringLiteral("g-pen ink");
    }

    /* Hard-cap under ~52 words so combined with sidecar style prefix CLIP's 77-token cap never clips key tags */
    QStringList kept;
    int words = 0;
    for (const QString &seg : tags) {
        const int segWords = seg.split(QLatin1Char(' '), Qt::SkipEmptyParts).size();
        if (words > 0 && words + segWords > 52) {
            // Always preserve final style token ("g-pen ink" etc.) for #395 / style fidelity
            if (seg == tags.last()) {
                kept << seg;
            }
            continue;
        }
        kept << seg;
        words += segWords;
    }
    return kept.join(QStringLiteral(", "));
}

QStringList LocalDiffusionBridge::buildRegionalPromptsForPanel(
    const PanelNode &panel,
    const ProjectDocument &doc,
    const QString &stylePreset)
{
    const PanelScene3D &sc = panel.scene3d;
    QList<Panel3DCharacter> realChars;
    for (const Panel3DCharacter &ch : sc.characters) {
        if (!ch.vrmFilePath.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
            realChars.append(ch);
        }
    }
    if (realChars.size() < 2) {
        return {};
    }
    std::sort(realChars.begin(), realChars.end(), [](const Panel3DCharacter &a, const Panel3DCharacter &b) {
        return a.posX < b.posX;
    });

    auto makeSingleCharPanel = [&](const Panel3DCharacter &ch) -> PanelNode {
        PanelNode single = panel;
        single.scene3d.characters.clear();
        single.scene3d.characters.append(ch);
        /* Retain non-character stage prop entries encoded as builtin://prop/ */
        for (const Panel3DCharacter &orig : sc.characters) {
            if (orig.vrmFilePath.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
                single.scene3d.characters.append(orig);
            }
        }
        return single;
    };

    const QString leftPrompt = buildMangaPromptForPanel(makeSingleCharPanel(realChars[0]), doc, stylePreset);
    const QString rightPrompt = buildMangaPromptForPanel(makeSingleCharPanel(realChars[1]), doc, stylePreset);
    return {leftPrompt, rightPrompt};
}

QList<FaceDetailRegion> LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
    const PanelNode &panel,
    const ProjectDocument &doc,
    const QString &stylePreset,
    Panel3DManager &mgr,
    int targetW,
    int targetH,
    int baseSeed)
{
    QList<FaceDetailRegion> regions;
    if (targetW < 64 || targetH < 64 || !panel.scene3d.enabled) {
        return regions;
    }
    const QList<ProjectedHeadBox> heads =
        Panel3DManager::projectCharacterHeadBoxes(panel.scene3d, targetW, targetH, mgr);
    if (heads.isEmpty()) {
        return regions;
    }
    int realCharCount = 0;
    for (const Panel3DCharacter &ch : panel.scene3d.characters) {
        if (!ch.vrmFilePath.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
            ++realCharCount;
        }
    }

    auto findCastCard = [&](const Panel3DCharacter &ch) -> const CharacterCard * {
        for (const CharacterCard &card : doc.cast) {
            if (!ch.lookCharacterId.isEmpty() && card.id == ch.lookCharacterId) return &card;
            if (!ch.id.isEmpty() && card.id == ch.id) return &card;
            if (!ch.displayName.isEmpty() && card.name.compare(ch.displayName, Qt::CaseInsensitive) == 0) return &card;
        }
        return nullptr;
    };

    const QString sLow = stylePreset.toLower();
    const QString styleTag = (sLow.contains(QLatin1String("webtoon")) || sLow.contains(QLatin1String("color")))
        ? QStringLiteral("vibrant rim light")
        : ((sLow.contains(QLatin1String("seinen")) || sLow.contains(QLatin1String("gritty")))
               ? QStringLiteral("heavy crosshatching")
               : QStringLiteral("g-pen ink"));

    const double minSide = static_cast<double>(std::min(targetW, targetH));
    for (const ProjectedHeadBox &hb : heads) {
        if (!hb.visible || hb.characterIndex < 0 || hb.characterIndex >= panel.scene3d.characters.size()) {
            continue;
        }
        /* Only refine small/medium faces (leave already-crisp close-ups and solo busts untouched). */
        const double maxFaceHeight = (realCharCount >= 2) ? 0.26 : 0.20;
        if (hb.normalizedRect.height() < 0.04 || hb.normalizedRect.height() > maxFaceHeight) {
            continue;
        }
        const double headPxW = hb.normalizedRect.width() * targetW;
        const double headPxH = hb.normalizedRect.height() * targetH;
        const double sidePx = std::clamp(std::max(headPxW, headPxH) * 2.0, 0.20 * minSide, 0.40 * minSide);
        const double cx = hb.centerX * targetW;
        const double cy = hb.centerY * targetH;
        const double x0 = std::clamp(cx - sidePx * 0.5, 0.0, static_cast<double>(targetW) - sidePx);
        const double y0 = std::clamp(cy - sidePx * 0.5, 0.0, static_cast<double>(targetH) - sidePx);
        const double x1 = std::min(static_cast<double>(targetW), x0 + sidePx);
        const double y1 = std::min(static_cast<double>(targetH), y0 + sidePx);

        const Panel3DCharacter &ch = panel.scene3d.characters[hb.characterIndex];
        QStringList pTags;
        pTags << QStringLiteral("solo, close-up portrait, detailed anime face, expressive eyes");
        if (const CharacterCard *card = findCastCard(ch); card && !card->styleAnchors.isEmpty()) {
            pTags << card->styleAnchors.join(QStringLiteral(", "));
        } else {
            const QString nlow = ch.displayName.toLower();
            pTags << (nlow.contains(QLatin1String("reina")) || nlow.contains(QLatin1String("girl"))
                          ? QStringLiteral("1girl, white hair, short hair, bob cut")
                          : QStringLiteral("1boy, black hair"));
        }
        const QString expr = ch.expressionPreset.trimmed().toLower();
        if (!expr.isEmpty() && expr != QLatin1String("neutral")) {
            if (expr.contains(QLatin1String("angry"))) pTags << QStringLiteral("angry, furrowed brows");
            else if (expr.contains(QLatin1String("grit"))) pTags << QStringLiteral("clenched teeth, fierce glare");
            else if (expr.contains(QLatin1String("smirk"))) pTags << QStringLiteral("smirk, confident eyes");
            else if (expr.contains(QLatin1String("shock")) || expr.contains(QLatin1String("disbelief"))) pTags << QStringLiteral("shocked, wide eyes");
            else if (expr.contains(QLatin1String("sorrow")) || expr.contains(QLatin1String("sad"))) pTags << QStringLiteral("somber, sorrowful eyes");
            else if (expr.contains(QLatin1String("happy")) || expr.contains(QLatin1String("smile"))) pTags << QStringLiteral("soft smile");
            else pTags << QStringLiteral("determined gaze");
        }
        if (panel.scene3d.lt.weatherMode == 1) pTags << QStringLiteral("pouring rain");
        else if (panel.scene3d.lt.weatherMode == 2) pTags << QStringLiteral("falling sakura petals");
        else if (panel.scene3d.lt.weatherMode == 4) pTags << QStringLiteral("venetian blind shadows");
        pTags << styleTag;

        FaceDetailRegion reg;
        reg.characterId = ch.id;
        reg.displayName = ch.displayName;
        reg.normalizedCropBox = QRectF(x0 / targetW, y0 / targetH, (x1 - x0) / targetW, (y1 - y0) / targetH);
        reg.prompt = pTags.join(QStringLiteral(", "));
        reg.strength = (realCharCount >= 2 || hb.normalizedRect.height() < 0.13) ? 0.42 : 0.34;
        reg.seed = (baseSeed >= 0) ? (baseSeed + 700 + hb.characterIndex * 17) : -1;
        regions.append(reg);
    }
    return regions;
}

void LocalDiffusionBridge::preparePromptsForSidecar(const QList<QPair<QString, QString>> &promptStylePairs)
{
    if (promptStylePairs.isEmpty()) return;
    const QString url = defaultMangaSidecarUrl();
    const HttpResponse hr = LocalHttpClient::get(url + QStringLiteral("/health"), 350);
    if (!hr.ok) return;
    QJsonArray items;
    for (const auto &p : promptStylePairs) {
        items.append(QJsonObject{
            {QStringLiteral("prompt"), p.first},
            {QStringLiteral("style_preset"), p.second}
        });
    }
    (void)LocalHttpClient::postJson(
        url + QStringLiteral("/prepare-prompts"),
        QJsonObject{{QStringLiteral("items"), items}},
        60000);
}

DiffusionProbeStatus LocalDiffusionBridge::probeRuntime()
{
    DiffusionProbeStatus st;
    st.mangaSidecarUrl = defaultMangaSidecarUrl();
    const HttpResponse mr = LocalHttpClient::get(st.mangaSidecarUrl + QStringLiteral("/health"), 350);
    if (mr.ok) {
        const QJsonObject mj = QJsonDocument::fromJson(mr.body).object();
        if (mj.value(QStringLiteral("status")).toString() == QLatin1String("ok")) {
            st.mangaSidecarReachable = true;
            st.mangaSidecarDevice = mj.value(QStringLiteral("device")).toString();
        }
    }
    const HttpResponse r = LocalHttpClient::get(st.comfyUrl + QStringLiteral("/system_stats"), 450);
    st.comfyUiReachable = r.ok;
    st.sdCppExePath = findExecutable({QStringLiteral("sd-cli.exe"), QStringLiteral("sd.exe")});
    st.sdCppCliFound = !st.sdCppExePath.isEmpty();
    st.checkpointPath = findFirstCheckpoint(QString());
    st.hasLocalCheckpoint = !st.checkpointPath.isEmpty();

    if (st.mangaSidecarReachable) {
        st.summary = QStringLiteral("Neural Manga Sidecar Online (%1 · %2)")
            .arg(st.mangaSidecarUrl, st.mangaSidecarDevice.isEmpty() ? QStringLiteral("CUDA") : st.mangaSidecarDevice);
    } else if (st.comfyUiReachable) {
        st.summary = QStringLiteral("ComfyUI Local Server Connected (127.0.0.1:8188)");
    } else if (st.sdCppCliFound && st.hasLocalCheckpoint) {
        st.summary = QStringLiteral("stable-diffusion.cpp CLI + Local Weights Ready");
    } else if (st.sdCppCliFound) {
        st.summary = QStringLiteral("sd.exe Ready (Place .gguf/.safetensors checkpoint in models/)");
    } else {
        st.summary = QStringLiteral("ONNX Local Engine Active; RTX Manga Sidecar (:8788) / ComfyUI optional");
    }
    return st;
}

DiffusionFinishResult LocalDiffusionBridge::runFinish(const DiffusionFinishRequest &req)
{
    DiffusionFinishResult out;
    if (req.compositeImage.isNull() && req.inkLayer.isNull()) {
        out.errorMessage = QStringLiteral("No input panel image provided.");
        return out;
    }
    const QImage baseImg = req.compositeImage.isNull() ? req.inkLayer : req.compositeImage;
    const DiffusionProbeStatus st = probeRuntime();
    const QString ckpt = findFirstCheckpoint(req.checkpointPath);

    /* Path A0: Crow Neural Manga Renderer Sidecar (Animagine XL 4.0 + Dual ControlNet) */
    if (st.mangaSidecarReachable) {
        QJsonObject payload{
            {QStringLiteral("prompt"), req.prompt},
            {QStringLiteral("style_preset"), req.stylePreset},
            {QStringLiteral("depth_scale"), req.depthScale},
            {QStringLiteral("canny_scale"), req.cannyScale},
            {QStringLiteral("seed"), req.seed},
            {QStringLiteral("output_width"), req.targetWidth > 0 ? req.targetWidth : baseImg.width()},
            {QStringLiteral("output_height"), req.targetHeight > 0 ? req.targetHeight : baseImg.height()}
        };
        if (req.depthEnd > 0.0) payload.insert(QStringLiteral("depth_end"), req.depthEnd);
        if (req.cannyEnd > 0.0) payload.insert(QStringLiteral("canny_end"), req.cannyEnd);
        if (req.regionalPrompts.size() >= 2) {
            payload.insert(QStringLiteral("regional_prompts"),
                QJsonArray{req.regionalPrompts[0], req.regionalPrompts[1]});
            payload.insert(QStringLiteral("regional_split_x"), req.regionalSplitX);
        }
        if (!req.faceRegions.isEmpty()) {
            QJsonArray frArr;
            for (const FaceDetailRegion &fr : req.faceRegions) {
                const QRectF b = fr.normalizedCropBox;
                if (b.width() <= 0.03 || b.height() <= 0.03 || fr.prompt.trimmed().isEmpty()) continue;
                frArr.append(QJsonObject{
                    {QStringLiteral("box"), QJsonArray{b.left(), b.top(), b.right(), b.bottom()}},
                    {QStringLiteral("prompt"), fr.prompt},
                    {QStringLiteral("strength"), fr.strength},
                    {QStringLiteral("seed"), fr.seed}
                });
            }
            if (!frArr.isEmpty()) {
                payload.insert(QStringLiteral("face_regions"), frArr);
            }
        }
        const QString compB64 = encodeImagePngBase64(baseImg);
        if (!compB64.isEmpty()) payload.insert(QStringLiteral("composite_b64"), compB64);
        if (!req.depthMap.isNull()) {
            const QString db = encodeImagePngBase64(req.depthMap);
            if (!db.isEmpty()) payload.insert(QStringLiteral("depth_b64"), db);
        }
        if (!req.inkLayer.isNull()) {
            const QString ib = encodeImagePngBase64(req.inkLayer);
            if (!ib.isEmpty()) payload.insert(QStringLiteral("ink_b64"), ib);
        }
        if (!req.openPoseMap.isNull()) {
            const QString pb = encodeImagePngBase64(req.openPoseMap);
            if (!pb.isEmpty()) payload.insert(QStringLiteral("openpose_b64"), pb);
        }

        const HttpResponse mr = LocalHttpClient::postJson(
            st.mangaSidecarUrl + QStringLiteral("/render-panel"),
            payload,
            300000);
        if (!mr.ok) {
            out.errorMessage = QStringLiteral("Neural Manga Sidecar error: %1").arg(mr.error);
            out.backendUsed = QStringLiteral("Neural Manga Sidecar");
            return out;
        }
        const QJsonObject mj = QJsonDocument::fromJson(mr.body).object();
        const QByteArray imgBytes = QByteArray::fromBase64(mj.value(QStringLiteral("image_b64")).toString().toLatin1());
        const QImage loaded = Render3D::WicImageCodec::loadFromMemory(imgBytes);
        if (loaded.isNull()) {
            out.errorMessage = QStringLiteral("Neural Manga Sidecar returned invalid PNG image.");
            out.backendUsed = QStringLiteral("Neural Manga Sidecar");
            return out;
        }
        out.outputImage = (req.protectCharacterMask && !req.characterMask.isNull())
            ? OnnxAiEngine::compositeBackgroundOnly(baseImg, loaded, req.characterMask)
            : loaded;
        out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(
            req.inkLayer.isNull() ? baseImg : req.inkLayer,
            out.outputImage);
        out.facesRefined = mj.value(QStringLiteral("facesRefined")).toInt(0);
        out.regionalModeUsed = mj.value(QStringLiteral("regionalMode")).toBool(false);
        out.backendUsed = mj.value(QStringLiteral("backend")).toString(QStringLiteral("Animagine XL 4.0 + Dual ControlNet"));
        out.success = true;
        return out;
    }

    /* Path A: stable-diffusion.cpp CLI (pure C++/GGML, zero Python) */
    if (st.sdCppCliFound && !ckpt.isEmpty()) {
        const QString tmpBase = QDir::temp().filePath(
            QStringLiteral("crow_sd_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
        const QString inPath = tmpBase + QStringLiteral("_in.png");
        const QString outPath = tmpBase + QStringLiteral("_out.png");
        if (!Render3D::WicImageCodec::savePng(baseImg, inPath)) {
            out.errorMessage = QStringLiteral("Failed to stage temporary PNG for sd.cpp.");
            return out;
        }
        QProcess proc;
        QStringList args{
            QStringLiteral("-m"), ckpt,
            QStringLiteral("-i"), inPath,
            QStringLiteral("-p"), req.prompt,
            QStringLiteral("-n"), QStringLiteral("blurry, distorted anatomy, watermark, lowres"),
            QStringLiteral("--strength"), QString::number(req.strength, 'f', 2),
            QStringLiteral("--steps"), QStringLiteral("16"),
            QStringLiteral("-o"), outPath
        };
        QString cnImgPath;
        if (!req.controlNetPath.isEmpty() && QFileInfo::exists(req.controlNetPath)) {
            const QImage cnSrc = !req.depthMap.isNull() ? req.depthMap : (!req.openPoseMap.isNull() ? req.openPoseMap : req.inkLayer);
            if (!cnSrc.isNull()) {
                cnImgPath = tmpBase + QStringLiteral("_cn.png");
                if (Render3D::WicImageCodec::savePng(cnSrc, cnImgPath)) {
                    args << QStringLiteral("--control-net") << req.controlNetPath
                         << QStringLiteral("--control-image") << cnImgPath
                         << QStringLiteral("--control-strength") << QStringLiteral("0.85");
                }
            }
        }
        proc.setProcessChannelMode(QProcess::MergedChannels);
        proc.start(st.sdCppExePath, args);
        QByteArray procLog;
        QElapsedTimer procTimer;
        procTimer.start();
        bool timedOut = false;
        while (proc.state() != QProcess::NotRunning) {
            proc.waitForReadyRead(100);
            if (procLog.size() < 262144) {
                procLog.append(proc.readAll());
            } else {
                (void)proc.readAll();
            }
            if (procTimer.elapsed() > 180000) {
                timedOut = true;
                proc.kill();
                proc.waitForFinished(3000);
                break;
            }
        }
        if (procLog.size() < 262144) {
            procLog.append(proc.readAll());
        }
        const bool okExit = !timedOut && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
        const QImage loaded = okExit ? Render3D::WicImageCodec::loadFromFile(outPath) : QImage();
        QFile::remove(inPath);
        QFile::remove(outPath);
        if (!cnImgPath.isEmpty()) QFile::remove(cnImgPath);
        if (!loaded.isNull()) {
            out.outputImage = (req.protectCharacterMask && !req.characterMask.isNull())
                ? OnnxAiEngine::compositeBackgroundOnly(baseImg, loaded, req.characterMask)
                : loaded;
            out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(
                req.inkLayer.isNull() ? baseImg : req.inkLayer,
                out.outputImage);
            out.backendUsed = QStringLiteral("stable-diffusion.cpp");
            out.success = true;
            return out;
        }
        out.errorMessage = timedOut
            ? QStringLiteral("sd.cpp timed out after 180s.")
            : QStringLiteral("sd.cpp failed: %1").arg(QString::fromUtf8(procLog.right(512)));
        return out;
    }

    /* Path B: ComfyUI Local REST API (/upload/image -> /prompt -> /history -> /view) */
    if (st.comfyUiReachable) {
        const QString tmpIn = QDir::temp().filePath(
            QStringLiteral("crow_comfy_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
        if (!Render3D::WicImageCodec::savePng(baseImg, tmpIn)) {
            out.errorMessage = QStringLiteral("Failed to write temp image for ComfyUI.");
            return out;
        }
        QFile f(tmpIn);
        QByteArray pngBytes;
        if (f.open(QIODevice::ReadOnly)) {
            pngBytes = f.readAll();
            f.close();
        }
        QFile::remove(tmpIn);
        const QString boundary = QStringLiteral("----CrowBoundary7MA4YWxkTrZu0gW");
        QByteArray mp;
        mp.append("--" + boundary.toLatin1() + "\r\n");
        mp.append("Content-Disposition: form-data; name=\"image\"; filename=\"crow_panel.png\"\r\n");
        mp.append("Content-Type: image/png\r\n\r\n");
        mp.append(pngBytes);
        mp.append("\r\n--" + boundary.toLatin1() + "--\r\n");
        const HttpResponse up = LocalHttpClient::postRaw(
            st.comfyUrl + QStringLiteral("/upload/image"),
            mp,
            QStringLiteral("multipart/form-data; boundary=") + boundary,
            15000);
        if (!up.ok) {
            out.errorMessage = QStringLiteral("ComfyUI /upload/image failed: %1").arg(up.error);
            return out;
        }
        const QJsonObject upObj = QJsonDocument::fromJson(up.body).object();
        const QString uploadedName = upObj.value(QStringLiteral("name")).toString(QStringLiteral("crow_panel.png"));
        QString ckptName = !ckpt.isEmpty() ? QFileInfo(ckpt).fileName() : QString();
        if (ckptName.isEmpty()) {
            const HttpResponse oi = LocalHttpClient::get(st.comfyUrl + QStringLiteral("/object_info/CheckpointLoaderSimple"), 1500);
            if (oi.ok) {
                ckptName = selectBestAnimeCheckpoint(
                    parseComfyObjectInfoChoices(oi.body, QStringLiteral("CheckpointLoaderSimple"), QStringLiteral("ckpt_name")));
            }
            if (ckptName.isEmpty()) {
                ckptName = QStringLiteral("model.safetensors");
            }
        }

        /* Auto-discover installed ControlNets and chain Depth + OpenPose + Lineart when available */
        QList<QPair<QString, QString>> cnPairs;
        auto uploadCondImage = [&](const QImage &condImg, const QString &tag) -> QString {
            if (condImg.isNull()) return {};
            const QString tmpCond = QDir::temp().filePath(
                QStringLiteral("crow_comfy_%1_%2.png").arg(tag, QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
            if (!Render3D::WicImageCodec::savePng(condImg, tmpCond)) return {};
            QFile cf(tmpCond);
            QByteArray condBytes;
            if (cf.open(QIODevice::ReadOnly)) { condBytes = cf.readAll(); cf.close(); }
            QFile::remove(tmpCond);
            if (condBytes.isEmpty()) return {};
            QByteArray cmp;
            cmp.append("--" + boundary.toLatin1() + "\r\n");
            cmp.append("Content-Disposition: form-data; name=\"image\"; filename=\"crow_" + tag.toUtf8() + ".png\"\r\n");
            cmp.append("Content-Type: image/png\r\n\r\n");
            cmp.append(condBytes);
            cmp.append("\r\n--" + boundary.toLatin1() + "--\r\n");
            const HttpResponse cup = LocalHttpClient::postRaw(
                st.comfyUrl + QStringLiteral("/upload/image"),
                cmp,
                QStringLiteral("multipart/form-data; boundary=") + boundary,
                15000);
            if (!cup.ok) return {};
            return QJsonDocument::fromJson(cup.body).object().value(QStringLiteral("name")).toString();
        };

        if (!req.controlNetPath.isEmpty()) {
            const QImage condImg = !req.depthMap.isNull()
                ? req.depthMap
                : (!req.openPoseMap.isNull() ? req.openPoseMap : (!req.normalMap.isNull() ? req.normalMap : req.inkLayer));
            const QString cnName = uploadCondImage(condImg, QStringLiteral("cond"));
            if (!cnName.isEmpty()) {
                cnPairs.append({ QFileInfo(req.controlNetPath).fileName(), cnName });
            }
        } else {
            const HttpResponse cnInfo = LocalHttpClient::get(st.comfyUrl + QStringLiteral("/object_info/ControlNetLoader"), 1500);
            if (cnInfo.ok) {
                const QStringList cnChoices = parseComfyObjectInfoChoices(
                    cnInfo.body, QStringLiteral("ControlNetLoader"), QStringLiteral("control_net_name"));
                auto pickCn = [&](const QStringList &keys) -> QString {
                    for (const QString &c : cnChoices) {
                        for (const QString &k : keys) {
                            if (c.contains(k, Qt::CaseInsensitive)) return c;
                        }
                    }
                    return {};
                };
                if (!req.depthMap.isNull()) {
                    const QString m = pickCn({ QStringLiteral("depth") });
                    const QString n = m.isEmpty() ? QString() : uploadCondImage(req.depthMap, QStringLiteral("depth"));
                    if (!n.isEmpty()) cnPairs.append({ m, n });
                }
                if (!req.openPoseMap.isNull()) {
                    const QString m = pickCn({ QStringLiteral("openpose"), QStringLiteral("pose") });
                    const QString n = m.isEmpty() ? QString() : uploadCondImage(req.openPoseMap, QStringLiteral("pose"));
                    if (!n.isEmpty()) cnPairs.append({ m, n });
                }
                if (!req.inkLayer.isNull()) {
                    const QString m = pickCn({ QStringLiteral("lineart"), QStringLiteral("canny"), QStringLiteral("scribble") });
                    const QString n = m.isEmpty() ? QString() : uploadCondImage(req.inkLayer, QStringLiteral("lineart"));
                    if (!n.isEmpty()) cnPairs.append({ m, n });
                }
            }
        }

        const QJsonObject workflow = buildComfyMultiControlNetWorkflow(
            ckptName,
            uploadedName,
            req.prompt,
            QStringLiteral("blurry, distorted anatomy, watermark, lowres"),
            req.strength,
            cnPairs);
        const HttpResponse pr = LocalHttpClient::postJson(
            st.comfyUrl + QStringLiteral("/prompt"),
            QJsonObject{{QStringLiteral("prompt"), workflow}},
            15000);
        if (!pr.ok) {
            out.errorMessage = QStringLiteral("ComfyUI /prompt rejected workflow (%1). Ensure checkpoint '%2' is installed in ComfyUI.").arg(pr.error, ckptName);
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        const QString promptId = QJsonDocument::fromJson(pr.body).object().value(QStringLiteral("prompt_id")).toString();
        if (promptId.isEmpty()) {
            out.errorMessage = QStringLiteral("ComfyUI returned empty prompt_id.");
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        /* Poll /history/<promptId> up to 60s */
        QString outFilename;
        QString outSubfolder;
        bool comfyError = false;
        const QString histUrl = st.comfyUrl + QStringLiteral("/history/") + QString::fromUtf8(QUrl::toPercentEncoding(promptId));
        for (int attempt = 0; attempt < 120; ++attempt) {
            const HttpResponse hr = LocalHttpClient::get(histUrl, 3000);
            if (hr.ok) {
                const QJsonObject histRoot = QJsonDocument::fromJson(hr.body).object();
                if (histRoot.contains(promptId)) {
                    const QJsonObject entry = histRoot.value(promptId).toObject();
                    const QString statusStr = entry.value(QStringLiteral("status")).toObject().value(QStringLiteral("status_str")).toString();
                    if (statusStr.compare(QLatin1String("error"), Qt::CaseInsensitive) == 0) {
                        comfyError = true;
                        break;
                    }
                    const QJsonObject outputs = entry.value(QStringLiteral("outputs")).toObject();
                    for (auto it = outputs.begin(); it != outputs.end(); ++it) {
                        const QJsonArray imgs = it.value().toObject().value(QStringLiteral("images")).toArray();
                        if (!imgs.isEmpty()) {
                            outFilename = imgs.first().toObject().value(QStringLiteral("filename")).toString();
                            outSubfolder = imgs.first().toObject().value(QStringLiteral("subfolder")).toString();
                            break;
                        }
                    }
                    if (!outFilename.isEmpty()) break;
                }
            }
            QThread::msleep(500);
        }
        if (comfyError) {
            out.errorMessage = QStringLiteral("ComfyUI reported execution error for prompt %1.").arg(promptId);
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        if (outFilename.isEmpty()) {
            out.errorMessage = QStringLiteral("ComfyUI prompt %1 timed out before producing an output image.").arg(promptId);
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        QUrl viewQUrl(st.comfyUrl + QStringLiteral("/view"));
        QUrlQuery vq;
        vq.addQueryItem(QStringLiteral("filename"), outFilename);
        vq.addQueryItem(QStringLiteral("subfolder"), outSubfolder);
        vq.addQueryItem(QStringLiteral("type"), QStringLiteral("output"));
        viewQUrl.setQuery(vq);
        const HttpResponse vr = LocalHttpClient::get(viewQUrl.toString(QUrl::FullyEncoded), 15000);
        const QImage loaded = vr.ok ? Render3D::WicImageCodec::loadFromMemory(vr.body) : QImage();
        if (loaded.isNull()) {
            out.errorMessage = QStringLiteral("ComfyUI /view download failed for %1.").arg(outFilename);
            out.backendUsed = QStringLiteral("ComfyUI");
            return out;
        }
        out.outputImage = (req.protectCharacterMask && !req.characterMask.isNull())
            ? OnnxAiEngine::compositeBackgroundOnly(baseImg, loaded, req.characterMask)
            : loaded;
        out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(
            req.inkLayer.isNull() ? baseImg : req.inkLayer,
            out.outputImage);
        out.backendUsed = QStringLiteral("ComfyUI");
        out.success = true;
        return out;
    }

    /* Path C: Built-in local Mangaka Finishing Pass (zero external Python/server required) */
    const bool wantsColor = req.stylePreset.contains(QLatin1String("color"), Qt::CaseInsensitive)
                         || req.stylePreset.contains(QLatin1String("webtoon"), Qt::CaseInsensitive);
    if (wantsColor) {
        const NeuralImageResult colRes = OnnxAiEngine::colorizeMangaPanel(baseImg, true, 1.38);
        if (colRes.success && !colRes.outputImage.isNull()) {
            out.outputImage = (req.protectCharacterMask && !req.characterMask.isNull())
                ? OnnxAiEngine::compositeBackgroundOnly(baseImg, colRes.outputImage, req.characterMask)
                : colRes.outputImage;
            out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(req.inkLayer.isNull() ? baseImg : req.inkLayer, out.outputImage);
            out.backendUsed = QStringLiteral("Built-In ONNX Colorizer (%1)").arg(colRes.executionProvider);
            out.success = true;
            return out;
        }
    }

    /* Published Manga Ink local finish: adaptive contrast + crisp 45° halftone + pure #000 ink overlay.
     * Wave 33b: Detect already-halftoned binary B&W inputs and apply a 5x5 low-pass de-screen first so
     * midtone screentones are cleanly re-screened instead of crushed into solid black. */
    QImage inkFinishInput = baseImg;
    {
        const QImage probe = baseImg.convertToFormat(QImage::Format_RGBA8888);
        const int pw = probe.width();
        const int ph = probe.height();
        if (pw >= 16 && ph >= 16) {
            qint64 extremePx = 0;
            qint64 flipCnt = 0;
            qint64 sampleCnt = 0;
            qint64 edgePairs = 0;
            for (int y = 0; y < ph; y += 2) {
                const uchar *row = probe.constScanLine(y);
                int prevBin = -1;
                for (int x = 0; x < pw; x += 2) {
                    const int lum = (row[x * 4 + 0] * 299 + row[x * 4 + 1] * 587 + row[x * 4 + 2] * 114) / 1000;
                    ++sampleCnt;
                    if (lum < 15 || lum > 240) ++extremePx;
                    const int bin = (lum < 128) ? 0 : 1;
                    if (prevBin >= 0) {
                        ++edgePairs;
                        if (bin != prevBin) ++flipCnt;
                    }
                    prevBin = bin;
                }
            }
            const double extremeFrac = static_cast<double>(extremePx) / std::max<qint64>(1, sampleCnt);
            const double flipFrac = static_cast<double>(flipCnt) / std::max<qint64>(1, edgePairs);
            if (extremeFrac > 0.78 && flipFrac > 0.14) {
                QImage descreened(pw, ph, QImage::Format_RGBA8888);
                for (int y = 0; y < ph; ++y) {
                    uchar *dst = descreened.scanLine(y);
                    const int y0 = std::max(0, y - 2), y1 = std::min(ph - 1, y + 2);
                    for (int x = 0; x < pw; ++x) {
                        const int x0 = std::max(0, x - 2), x1 = std::min(pw - 1, x + 2);
                        int sumR = 0, sumG = 0, sumB = 0, cnt = 0;
                        for (int yy = y0; yy <= y1; ++yy) {
                            const uchar *sr = probe.constScanLine(yy);
                            for (int xx = x0; xx <= x1; ++xx) {
                                sumR += sr[xx * 4 + 0];
                                sumG += sr[xx * 4 + 1];
                                sumB += sr[xx * 4 + 2];
                                ++cnt;
                            }
                        }
                        dst[x * 4 + 0] = static_cast<uchar>(sumR / std::max(1, cnt));
                        dst[x * 4 + 1] = static_cast<uchar>(sumG / std::max(1, cnt));
                        dst[x * 4 + 2] = static_cast<uchar>(sumB / std::max(1, cnt));
                        dst[x * 4 + 3] = 255;
                    }
                }
                inkFinishInput = descreened;
            }
        }
    }

    const NeuralImageResult inkRes = OnnxAiEngine::convertPhotoToMangaBackdrop(inkFinishInput, 0);
    if (inkRes.success && !inkRes.outputImage.isNull()) {
        auto overlayInk = [&](QImage &target) {
            if (!req.inkLayer.isNull()) {
                const QImage inkScaled = (req.inkLayer.size() == target.size())
                    ? req.inkLayer.convertToFormat(QImage::Format_RGBA8888)
                    : req.inkLayer.scaled(target.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
                for (int y = 0; y < target.height(); ++y) {
                    const uchar *ir = inkScaled.constScanLine(y);
                    uchar *dr = target.scanLine(y);
                    for (int x = 0; x < target.width(); ++x) {
                        const float a = ir[x * 4 + 3] / 255.0f;
                        const float lum = 0.299f * ir[x * 4 + 0] + 0.587f * ir[x * 4 + 1] + 0.114f * ir[x * 4 + 2];
                        const float inkAlpha = a * std::clamp((200.0f - lum) / 200.0f, 0.0f, 1.0f);
                        if (inkAlpha > 0.08f) {
                            dr[x * 4 + 0] = static_cast<uchar>(std::round(dr[x * 4 + 0] * (1.0f - inkAlpha)));
                            dr[x * 4 + 1] = static_cast<uchar>(std::round(dr[x * 4 + 1] * (1.0f - inkAlpha)));
                            dr[x * 4 + 2] = static_cast<uchar>(std::round(dr[x * 4 + 2] * (1.0f - inkAlpha)));
                        }
                    }
                }
            }
        };

        QImage combined = inkRes.outputImage.convertToFormat(QImage::Format_RGBA8888);
        overlayInk(combined);
        const bool useCharMask = req.protectCharacterMask && !req.characterMask.isNull();
        out.outputImage = useCharMask
            ? OnnxAiEngine::compositeBackgroundOnly(baseImg, combined, req.characterMask)
            : combined;
        if (req.inkLayer.isNull() && !useCharMask) {
            out.edgeIoU = inkRes.edgeIoU;
        } else {
            QImage structuralEval = OnnxAiEngine::convertPhotoToMangaBackdrop(inkFinishInput, 1).outputImage.convertToFormat(QImage::Format_RGBA8888);
            overlayInk(structuralEval);
            if (useCharMask) {
                structuralEval = OnnxAiEngine::compositeBackgroundOnly(baseImg, structuralEval, req.characterMask);
            }
            out.edgeIoU = OnnxAiEngine::computeStructuralEdgeIoU(req.inkLayer.isNull() ? baseImg : req.inkLayer, structuralEval);
        }
        out.backendUsed = QStringLiteral("Built-In Mangaka Ink Finish");
        out.success = true;
        return out;
    }

    out.errorMessage = QStringLiteral("Local finishing pass failed.");
    return out;
}

QStringList LocalDiffusionBridge::parseComfyObjectInfoChoices(
    const QByteArray &objectInfoJson,
    const QString &nodeClass,
    const QString &inputKey)
{
    QStringList out;
    const QJsonDocument jd = QJsonDocument::fromJson(objectInfoJson);
    if (!jd.isObject()) return out;
    const QJsonObject clsObj = jd.object().value(nodeClass).toObject();
    const QJsonObject reqInputs = clsObj.value(QStringLiteral("input")).toObject().value(QStringLiteral("required")).toObject();
    const QJsonArray spec = reqInputs.value(inputKey).toArray();
    if (spec.isEmpty()) return out;
    const QJsonArray choices = spec.first().toArray();
    for (const QJsonValue &v : choices) {
        const QString s = v.toString().trimmed();
        if (!s.isEmpty()) out.append(s);
    }
    return out;
}

QString LocalDiffusionBridge::selectBestAnimeCheckpoint(const QStringList &choices)
{
    const QStringList prefs = {
        QStringLiteral("illustrious"), QStringLiteral("noob"), QStringLiteral("animagine"),
        QStringLiteral("pony"), QStringLiteral("manga"), QStringLiteral("anime"), QStringLiteral("sdxl")
    };
    for (const QString &pref : prefs) {
        for (const QString &c : choices) {
            if (c.contains(pref, Qt::CaseInsensitive)) return c;
        }
    }
    return choices.isEmpty() ? QString() : choices.first();
}

QJsonObject LocalDiffusionBridge::buildComfyMultiControlNetWorkflow(
    const QString &ckptName,
    const QString &baseImageName,
    const QString &prompt,
    const QString &negativePrompt,
    double denoiseStrength,
    const QList<QPair<QString, QString>> &controlNetPairs)
{
    QJsonObject wf{
        {QStringLiteral("1"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("CheckpointLoaderSimple")},
            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("ckpt_name"), ckptName}}}
        }},
        {QStringLiteral("2"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("LoadImage")},
            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("image"), baseImageName}}}
        }},
        {QStringLiteral("3"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("VAEEncode")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("pixels"), QJsonArray{QStringLiteral("2"), 0}},
                {QStringLiteral("vae"), QJsonArray{QStringLiteral("1"), 2}}
            }}
        }},
        {QStringLiteral("4"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("CLIPTextEncode")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("text"), prompt},
                {QStringLiteral("clip"), QJsonArray{QStringLiteral("1"), 1}}
            }}
        }},
        {QStringLiteral("5"), QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("CLIPTextEncode")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("text"), negativePrompt},
                {QStringLiteral("clip"), QJsonArray{QStringLiteral("1"), 1}}
            }}
        }}
    };

    QJsonValue positiveCondRef = QJsonArray{QStringLiteral("4"), 0};
    int nextId = 9;
    for (const auto &pair : controlNetPairs) {
        if (pair.first.isEmpty() || pair.second.isEmpty()) continue;
        const QString loaderId = QString::number(nextId++);
        const QString imgId = QString::number(nextId++);
        const QString applyId = QString::number(nextId++);
        wf.insert(loaderId, QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("ControlNetLoader")},
            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("control_net_name"), pair.first}}}
        });
        wf.insert(imgId, QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("LoadImage")},
            {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("image"), pair.second}}}
        });
        wf.insert(applyId, QJsonObject{
            {QStringLiteral("class_type"), QStringLiteral("ControlNetApply")},
            {QStringLiteral("inputs"), QJsonObject{
                {QStringLiteral("conditioning"), positiveCondRef},
                {QStringLiteral("control_net"), QJsonArray{loaderId, 0}},
                {QStringLiteral("image"), QJsonArray{imgId, 0}},
                {QStringLiteral("strength"), 0.80}
            }}
        });
        positiveCondRef = QJsonArray{applyId, 0};
    }

    wf.insert(QStringLiteral("6"), QJsonObject{
        {QStringLiteral("class_type"), QStringLiteral("KSampler")},
        {QStringLiteral("inputs"), QJsonObject{
            {QStringLiteral("model"), QJsonArray{QStringLiteral("1"), 0}},
            {QStringLiteral("positive"), positiveCondRef},
            {QStringLiteral("negative"), QJsonArray{QStringLiteral("5"), 0}},
            {QStringLiteral("latent_image"), QJsonArray{QStringLiteral("3"), 0}},
            {QStringLiteral("seed"), 42},
            {QStringLiteral("steps"), 22},
            {QStringLiteral("cfg"), 6.5},
            {QStringLiteral("sampler_name"), QStringLiteral("euler")},
            {QStringLiteral("scheduler"), QStringLiteral("normal")},
            {QStringLiteral("denoise"), denoiseStrength}
        }}
    });
    wf.insert(QStringLiteral("7"), QJsonObject{
        {QStringLiteral("class_type"), QStringLiteral("VAEDecode")},
        {QStringLiteral("inputs"), QJsonObject{
            {QStringLiteral("samples"), QJsonArray{QStringLiteral("6"), 0}},
            {QStringLiteral("vae"), QJsonArray{QStringLiteral("1"), 2}}
        }}
    });
    wf.insert(QStringLiteral("8"), QJsonObject{
        {QStringLiteral("class_type"), QStringLiteral("SaveImage")},
        {QStringLiteral("inputs"), QJsonObject{
            {QStringLiteral("images"), QJsonArray{QStringLiteral("7"), 0}},
            {QStringLiteral("filename_prefix"), QStringLiteral("crow_out")}
        }}
    });
    return wf;
}

} // namespace CrowAi
