#include "LocalStoryDirector.h"
#include "LocalHttpClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>

#include <algorithm>

namespace CrowAi
{
namespace
{

bool containsAny(const QString &haystack, const QStringList &needles)
{
    for (const QString &n : needles) {
        if (haystack.contains(n, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

QString extractPrimaryProp(const QString &lower)
{
    if (containsAny(lower, {QStringLiteral("katana"), QStringLiteral("sword"), QStringLiteral("blade"),
                            QStringLiteral("slash"), QStringLiteral("duel"),
                            QStringLiteral("سيف"), QStringLiteral("كاتانا"), QStringLiteral("刀")})) {
        return QStringLiteral("katana");
    }
    if (containsAny(lower, {QStringLiteral("torii"), QStringLiteral("shrine"), QStringLiteral("temple"),
                            QStringLiteral("معبد"), QStringLiteral("توري"), QStringLiteral("神社"), QStringLiteral("鳥居")})) {
        return QStringLiteral("torii_gate");
    }
    if (containsAny(lower, {QStringLiteral("lantern"), QStringLiteral("stone"), QStringLiteral("فانوس"), QStringLiteral("灯籠")})) {
        return QStringLiteral("shrine_lantern");
    }
    if (containsAny(lower, {QStringLiteral("roof"), QStringLiteral("fence"), QStringLiteral("school"),
                            QStringLiteral("سطح"), QStringLiteral("سياج"), QStringLiteral("مدرسة"), QStringLiteral("屋上")})) {
        return QStringLiteral("rooftop_fence");
    }
    if (containsAny(lower, {QStringLiteral("cyber"), QStringLiteral("neon"), QStringLiteral("sci-fi"), QStringLiteral("gate"),
                            QStringLiteral("سايبر"), QStringLiteral("مستقبل")})) {
        return QStringLiteral("cyber_arch");
    }
    if (containsAny(lower, {QStringLiteral("cafe"), QStringLiteral("coffee"), QStringLiteral("tea"), QStringLiteral("bistro"),
                            QStringLiteral("مقهى"), QStringLiteral("قهوة")})) {
        return QStringLiteral("cafe_table");
    }
    if (containsAny(lower, {QStringLiteral("street"), QStringLiteral("alley"), QStringLiteral("lamp"), QStringLiteral("night"),
                            QStringLiteral("شارع"), QStringLiteral("زقاق"), QStringLiteral("ليل")})) {
        return QStringLiteral("street_lamp");
    }
    if (containsAny(lower, {QStringLiteral("classroom"), QStringLiteral("desk"), QStringLiteral("class"),
                            QStringLiteral("فصل"), QStringLiteral("مقعد"), QStringLiteral("教室")})) {
        return QStringLiteral("classroom_desk");
    }
    if (containsAny(lower, {QStringLiteral("city"), QStringLiteral("tokyo"), QStringLiteral("skyline"), QStringLiteral("building"),
                            QStringLiteral("مدينة"), QStringLiteral("طوكيو"), QStringLiteral("街")})) {
        return QStringLiteral("city_blocks");
    }
    return QString();
}

int inferBackdropMode(const QString &lower)
{
    if (containsAny(lower, {QStringLiteral("cyber"), QStringLiteral("neon"), QStringLiteral("grid"),
                            QStringLiteral("hologram"), QStringLiteral("سايبر")})) {
        return 4; // Cyber Horizon
    }
    if (containsAny(lower, {QStringLiteral("noir"), QStringLiteral("dark"), QStringLiteral("shadow"),
                            QStringLiteral("rain"), QStringLiteral("alley"), QStringLiteral("ظلام"), QStringLiteral("ليل")})) {
        return 3; // Noir Vignette
    }
    if (containsAny(lower, {QStringLiteral("sakura"), QStringLiteral("cherry"), QStringLiteral("bloom"),
                            QStringLiteral("confess"), QStringLiteral("romance"), QStringLiteral("ساكورا"), QStringLiteral("زهر")})) {
        return 2; // Shojo Sakura
    }
    if (containsAny(lower, {QStringLiteral("sky"), QStringLiteral("sunset"), QStringLiteral("roof"),
                            QStringLiteral("shrine"), QStringLiteral("torii"), QStringLiteral("wind"),
                            QStringLiteral("سماء"), QStringLiteral("غروب"), QStringLiteral("سطح"), QStringLiteral("معبد")})) {
        return 1; // Manga Sky / Sunset
    }
    return 0;
}

QList<DirectedPanelSpec> buildHeuristicSpecs(const QString &scriptText, int forcedStyle)
{
    const QString cleanText = scriptText.trimmed().isEmpty()
        ? QStringLiteral("Hero stands on the school rooftop facing the rival with a drawn katana under sunset clouds. \"We settle this right here!\" Clash of blades sparks across the gate.")
        : scriptText.trimmed();
    const QString lower = cleanText.toLower();

    /* Split input into sentence / newline story beats + extract quoted dialogue */
    QStringList lines = cleanText.split(QRegularExpression(QStringLiteral("[\\r\\n]+|[.!?؟。]+")), Qt::SkipEmptyParts);
    if (lines.isEmpty()) {
        lines << cleanText;
    }

    QStringList extractedQuotes;
    const QRegularExpression quoteRe(QStringLiteral("\"([^\"]+)\"|«([^»]+)»|「([^」]+)」"));
    auto qIt = quoteRe.globalMatch(cleanText);
    while (qIt.hasNext()) {
        const auto m = qIt.next();
        for (int g = 1; g <= 3; ++g) {
            if (!m.captured(g).trimmed().isEmpty()) {
                extractedQuotes.append(m.captured(g).trimmed());
                break;
            }
        }
    }

    const QString sceneProp = extractPrimaryProp(lower);
    const int sceneBackdrop = inferBackdropMode(lower);
    const bool isAction = containsAny(lower, {QStringLiteral("fight"), QStringLiteral("clash"), QStringLiteral("punch"),
                                              QStringLiteral("kick"), QStringLiteral("duel"), QStringLiteral("attack"),
                                              QStringLiteral("katana"), QStringLiteral("sword"), QStringLiteral("chase"),
                                              QStringLiteral("قتال"), QStringLiteral("ضربة"), QStringLiteral("مواجهة"), QStringLiteral("سيف")});
    const int baseStyle = (forcedStyle >= 0 && forcedStyle <= 2)
        ? forcedStyle
        : (containsAny(lower, {QStringLiteral("webtoon"), QStringLiteral("color"), QStringLiteral("neon"),
                                QStringLiteral("ملون"), QStringLiteral("ويبتون")}) ? 2 : 0);

    const int panelCount = std::clamp(static_cast<int>(lines.size()), 3, 4);
    QList<DirectedPanelSpec> specs;

    for (int i = 0; i < panelCount; ++i) {
        DirectedPanelSpec sp;
        const QString line = lines[i % lines.size()].trimmed();
        sp.beat = line;
        sp.ltStyleMode = baseStyle;
        sp.backdropMode = (i == 1 && isAction) ? 0 : sceneBackdrop;

        QString dlg;
        if (!extractedQuotes.isEmpty() && i < extractedQuotes.size()) {
            dlg = extractedQuotes[i];
        } else if (line.contains(QLatin1Char(':'))) {
            const int colon = line.indexOf(QLatin1Char(':'));
            sp.speaker = line.left(colon).trimmed();
            dlg = line.mid(colon + 1).trimmed();
        } else {
            dlg = line.left(64);
        }
        dlg.remove(QLatin1Char('"'));
        dlg.remove(QChar(0x201C));
        dlg.remove(QChar(0x201D));
        sp.dialogue = dlg.trimmed();

        if (i == 0) {
            /* Establishing shot with primary prop/set */
            sp.cameraPreset = QStringLiteral("Wide Establishing");
            sp.posePreset = isAction ? QStringLiteral("Over Shoulder") : QStringLiteral("Hero Confident");
            sp.expressionPreset = QStringLiteral("Determined");
            sp.propKey = sceneProp.isEmpty() ? QStringLiteral("rooftop_fence") : sceneProp;
            sp.twoChar = containsAny(lower, {QStringLiteral("rival"), QStringLiteral("together"), QStringLiteral("face"),
                                             QStringLiteral("vs"), QStringLiteral("غريم"), QStringLiteral("مواجهة")});
            sp.secondaryPose = QStringLiteral("Dramatic Guard");
        } else if (i == 1) {
            /* Dynamic Action or Intense Reaction Cut */
            sp.cameraPreset = isAction ? QStringLiteral("Hero Low-Angle") : QStringLiteral("Three-Quarter");
            sp.posePreset = containsAny(lower, {QStringLiteral("katana"), QStringLiteral("sword"), QStringLiteral("سيف")})
                ? QStringLiteral("Katana Draw")
                : (isAction ? QStringLiteral("Action Punch") : QStringLiteral("Pointing Accuse"));
            sp.expressionPreset = isAction ? QStringLiteral("Angry") : QStringLiteral("Surprised");
            sp.speedlinesMode = isAction ? 1 : 0;
            sp.sfxText = containsAny(lower, {QStringLiteral("katana"), QStringLiteral("sword"), QStringLiteral("سيف")})
                ? QStringLiteral("SHING!!")
                : (isAction ? QStringLiteral("BOOM!!") : QString());
            sp.propKey = (sceneProp == QLatin1String("katana")) ? QStringLiteral("katana") : QString();
        } else if (i == 2) {
            /* Counter / Reverse-Shot Clash or Emotional Close-up */
            sp.cameraPreset = QStringLiteral("Close-Up");
            sp.posePreset = isAction ? QStringLiteral("Dramatic Guard") : QStringLiteral("Thinking Chin");
            sp.expressionPreset = isAction ? QStringLiteral("Grin") : QStringLiteral("Happy");
            sp.twoChar = isAction;
            sp.secondaryPose = QStringLiteral("Action Kick");
            sp.speedlinesMode = isAction ? 2 : 0;
            sp.sfxText = isAction ? QStringLiteral("DOOM!!") : QString();
        } else {
            /* Dramatic Finale / Cliffhanger Cut */
            sp.cameraPreset = QStringLiteral("Low Dutch");
            sp.posePreset = QStringLiteral("Power Stance");
            sp.expressionPreset = QStringLiteral("Serious");
            sp.propKey = sceneProp;
            sp.speedlinesMode = isAction ? 1 : 0;
        }
        specs.append(sp);
    }
    return specs;
}

QList<DirectedPanelSpec> parseLlmPanelJson(const QByteArray &rawBody, int forcedStyle)
{
    QList<DirectedPanelSpec> specs;
    const QString text = QString::fromUtf8(rawBody);

    /* Extract either direct JSON or Ollama {"response": "..."} wrapper */
    QString jsonPayload = text;
    const QJsonDocument outerDoc = QJsonDocument::fromJson(rawBody);
    if (outerDoc.isObject()) {
        const QJsonObject obj = outerDoc.object();
        if (obj.contains(QStringLiteral("response"))) {
            jsonPayload = obj.value(QStringLiteral("response")).toString();
        } else if (obj.contains(QStringLiteral("choices"))) {
            const QJsonArray ch = obj.value(QStringLiteral("choices")).toArray();
            if (!ch.isEmpty()) {
                jsonPayload = ch.first().toObject().value(QStringLiteral("message")).toObject().value(QStringLiteral("content")).toString();
            }
        }
    }

    const int startArr = jsonPayload.indexOf(QLatin1Char('['));
    const int endArr = jsonPayload.lastIndexOf(QLatin1Char(']'));
    if (startArr < 0 || endArr <= startArr) {
        return specs;
    }
    const QJsonDocument arrDoc = QJsonDocument::fromJson(jsonPayload.mid(startArr, endArr - startArr + 1).toUtf8());
    if (!arrDoc.isArray()) {
        return specs;
    }
    const QJsonArray arr = arrDoc.array();
    for (int i = 0; i < arr.size() && i < 4; ++i) {
        const QJsonObject o = arr[i].toObject();
        DirectedPanelSpec sp;
        sp.beat = o.value(QStringLiteral("beat")).toString();
        sp.dialogue = o.value(QStringLiteral("dialogue")).toString();
        sp.speaker = o.value(QStringLiteral("speaker")).toString();
        sp.posePreset = o.value(QStringLiteral("posePreset")).toString(QStringLiteral("Hero Confident"));
        sp.expressionPreset = o.value(QStringLiteral("expressionPreset")).toString(QStringLiteral("Neutral"));
        sp.cameraPreset = o.value(QStringLiteral("cameraPreset")).toString(QStringLiteral("Three-Quarter"));
        sp.propKey = o.value(QStringLiteral("propKey")).toString();
        sp.backdropMode = std::clamp(o.value(QStringLiteral("backdropMode")).toInt(0), 0, 4);
        sp.ltStyleMode = (forcedStyle >= 0 && forcedStyle <= 2)
            ? forcedStyle
            : std::clamp(o.value(QStringLiteral("ltStyleMode")).toInt(0), 0, 2);
        sp.speedlinesMode = std::clamp(o.value(QStringLiteral("speedlinesMode")).toInt(0), 0, 3);
        sp.sfxText = o.value(QStringLiteral("sfxText")).toString();
        sp.twoChar = o.value(QStringLiteral("twoChar")).toBool(false);
        if (!sp.beat.isEmpty() || !sp.dialogue.isEmpty()) {
            specs.append(sp);
        }
    }
    return specs;
}

} // namespace

LocalLlmProbe LocalStoryDirector::probeLocalLlms()
{
    LocalLlmProbe res;
    const HttpResponse ol = LocalHttpClient::get(QStringLiteral("http://127.0.0.1:11434/api/tags"), 450);
    if (ol.ok) {
        const QJsonDocument doc = QJsonDocument::fromJson(ol.body);
        const QJsonArray models = doc.object().value(QStringLiteral("models")).toArray();
        res.ollamaReachable = true;
        for (const QJsonValue &v : models) {
            const QString name = v.toObject().value(QStringLiteral("name")).toString();
            if (!name.isEmpty()) {
                res.ollamaModels.append(name);
            }
        }
    }

    const HttpResponse lc = LocalHttpClient::get(QStringLiteral("http://127.0.0.1:8080/v1/models"), 450);
    if (lc.ok) {
        const QJsonDocument doc = QJsonDocument::fromJson(lc.body);
        const QJsonArray models = doc.object().value(QStringLiteral("data")).toArray();
        res.llamaCppReachable = true;
        for (const QJsonValue &v : models) {
            const QString id = v.toObject().value(QStringLiteral("id")).toString();
            if (!id.isEmpty()) {
                res.llamaCppModels.append(id);
            }
        }
    }
    return res;
}

PageNode LocalStoryDirector::buildStagedPageFromPlan(
    const QString &pageTitle,
    const QList<DirectedPanelSpec> &specs,
    const QString &primaryVrmPath,
    const QString &secondaryVrmPath)
{
    PageNode page;
    page.id = QStringLiteral("ai-page-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    page.title = pageTitle.isEmpty() ? QStringLiteral("AI Directed Scene") : pageTitle;
    page.templateLabel = QStringLiteral("AI Story Director");
    page.notes = QStringLiteral("Generated 100% locally via Crow Studio Local Story Director + Live 3D LT Stage.");
    page.layers = {
        {QStringLiteral("Guides"), true},
        {QStringLiteral("Panel frames"), true},
        {QStringLiteral("Characters"), true},
        {QStringLiteral("Dialogue"), true},
        {QStringLiteral("Tone"), true},
        {QStringLiteral("Effects"), true},
        {QStringLiteral("Drawing"), true}
    };

    const QList<QRectF> layout3 = {
        QRectF(0.08, 0.06, 0.84, 0.28),
        QRectF(0.08, 0.37, 0.40, 0.56),
        QRectF(0.51, 0.37, 0.41, 0.56)
    };
    const QList<QRectF> layout4 = {
        QRectF(0.08, 0.06, 0.84, 0.25),
        QRectF(0.08, 0.34, 0.40, 0.28),
        QRectF(0.51, 0.34, 0.41, 0.28),
        QRectF(0.08, 0.65, 0.84, 0.28)
    };
    const QList<QRectF> &rects = (specs.size() >= 4) ? layout4 : layout3;
    const QString leadPath = primaryVrmPath.isEmpty() ? QStringLiteral("builtin://mannequin") : primaryVrmPath;
    const QString rivalPath = secondaryVrmPath.isEmpty() ? QStringLiteral("builtin://mannequin") : secondaryVrmPath;

    const int n = std::min(static_cast<int>(specs.size()), static_cast<int>(rects.size()));
    for (int i = 0; i < n; ++i) {
        const DirectedPanelSpec &sp = specs[i];
        PanelNode pn;
        pn.id = QStringLiteral("ai-panel-%1").arg(i + 1);
        pn.label = QStringLiteral("Panel %1").arg(i + 1);
        pn.normalizedRect = rects[i];
        pn.beat = sp.beat;
        pn.camera = sp.cameraPreset;
        pn.dialogue = sp.dialogue;
        pn.finishHint = QStringLiteral("Live 3D Stage — adjust camera/pose or run Local Neural AI Finish.");

        pn.scene3d.enabled = true;
        pn.scene3d.renderState = PanelRenderState::Live;
        pn.scene3d.camera.preset = sp.twoChar && sp.cameraPreset == QLatin1String("Close-Up")
            ? QStringLiteral("Three-Quarter")
            : sp.cameraPreset;
        pn.scene3d.camera.yawDeg = (i % 2 == 0) ? 18.0 : -22.0;
        pn.scene3d.camera.pitchDeg = (sp.cameraPreset == QLatin1String("Hero Low-Angle")) ? -8.0 : 5.0;
        pn.scene3d.camera.distance = (sp.cameraPreset == QLatin1String("Wide Establishing"))
            ? 2.85 : (sp.twoChar ? 2.45 : ((sp.cameraPreset == QLatin1String("Close-Up")) ? 1.15 : 1.95));
        pn.scene3d.lt.styleMode = std::clamp(sp.ltStyleMode, 0, 2);
        pn.scene3d.lt.backdropMode = std::clamp(sp.backdropMode, 0, 4);
        pn.scene3d.lt.speedlinesMode = std::clamp(sp.speedlinesMode, 0, 3);
        pn.scene3d.lt.speedlinesStrength = (sp.speedlinesMode > 0) ? 0.72 : 0.0;

        Panel3DCharacter lead;
        lead.id = QStringLiteral("char-lead");
        lead.displayName = sp.speaker.isEmpty() ? QStringLiteral("Hero Lead") : sp.speaker;
        lead.vrmFilePath = leadPath;
        lead.posePreset = sp.posePreset;
        lead.expressionPreset = sp.expressionPreset;
        lead.expressionWeight = 0.75;
        lead.posX = sp.twoChar ? -0.28 : 0.0;
        lead.yawDeg = sp.twoChar ? 28.0 : 12.0;
        pn.scene3d.characters.append(lead);

        if (sp.twoChar) {
            Panel3DCharacter rival;
            rival.id = QStringLiteral("char-rival");
            rival.displayName = QStringLiteral("Rival");
            rival.vrmFilePath = rivalPath;
            rival.posePreset = sp.secondaryPose;
            rival.posX = 0.30;
            rival.posZ = 0.22;
            rival.yawDeg = -138.0;
            rival.clothTintHex = QStringLiteral("#2a3548");
            rival.clothTintStrength = 0.65;
            pn.scene3d.characters.append(rival);
        }

        if (!sp.propKey.isEmpty()) {
            Panel3DCharacter prop;
            prop.id = QStringLiteral("prop-%1").arg(i + 1);
            prop.displayName = sp.propKey;
            prop.vrmFilePath = QStringLiteral("builtin://prop/") + sp.propKey;
            if (sp.propKey == QLatin1String("katana")) {
                prop.posX = 0.36;
                prop.posY = 0.74;
                prop.posZ = 0.26;
                prop.yawDeg = -22.0;
            } else {
                prop.posZ = -0.85;
            }
            pn.scene3d.characters.append(prop);
        }

        if (!sp.dialogue.isEmpty()) {
            const QRectF bRect(
                rects[i].left() + 0.03,
                rects[i].top() + 0.025,
                std::min(0.26, rects[i].width() * 0.56),
                std::min(0.13, rects[i].height() * 0.42));
            const QPointF tail(bRect.right() + 0.03, bRect.bottom() + 0.03);
            SpeechBalloonNode bn{
                QStringLiteral("balloon-ai-%1").arg(i + 1),
                QStringLiteral("Balloon 1"),
                sp.dialogue,
                bRect,
                tail,
                (sp.speedlinesMode > 0) ? QStringLiteral("SFX burst") : QStringLiteral("Dialogue oval")
            };
            pn.balloons.append(bn);
        }

        if (!sp.sfxText.isEmpty()) {
            SceneObjectNode sfx;
            sfx.id = QStringLiteral("sfx-ai-%1").arg(i + 1);
            sfx.label = sp.sfxText;
            sfx.category = QStringLiteral("SFX");
            sfx.normalizedRect = QRectF(
                rects[i].right() - std::min(0.28, rects[i].width() * 0.65),
                rects[i].bottom() - std::min(0.14, rects[i].height() * 0.30),
                std::min(0.26, rects[i].width() * 0.60),
                std::min(0.12, rects[i].height() * 0.26));
            sfx.layerName = QStringLiteral("Effects");
            sfx.sourceName = sp.sfxText;
            pn.objects.append(sfx);
        }

        page.panels.append(pn);
    }
    return page;
}

StoryDirectionResult LocalStoryDirector::directMangaPage(
    const QString &scriptText,
    const QString &preferredModel,
    const QString &primaryVrmPath,
    const QString &secondaryVrmPath,
    int forcedLtStyleMode)
{
    StoryDirectionResult res;
    const QString cleanScript = scriptText.trimmed();
    if (cleanScript.isEmpty()) {
        res.errorMessage = QStringLiteral("Please enter a scene script or dialogue lines.");
        return res;
    }

    const LocalLlmProbe probe = probeLocalLlms();
    if (probe.ollamaReachable && !probe.ollamaModels.isEmpty()) {
        const QString modelName = (!preferredModel.isEmpty() && probe.ollamaModels.contains(preferredModel))
            ? preferredModel
            : probe.ollamaModels.first();
        const QString prompt = QStringLiteral(
            "You are a manga storyboard director. Break the following script into 3 or 4 manga panels. "
            "Reply strictly with a JSON array of objects with keys: beat, dialogue, speaker, posePreset "
            "(one of: Hero Confident, Katana Draw, Action Punch, Action Kick, Dramatic Guard, Over Shoulder, Pointing Accuse, Power Stance), "
            "cameraPreset (Wide Establishing, Hero Low-Angle, Three-Quarter, Close-Up, Low Dutch), "
            "propKey (empty or one of: katana, torii_gate, rooftop_fence, shrine_lantern, street_lamp, cafe_table, cyber_arch), "
            "backdropMode (0=White,1=Sky,2=Sakura,3=Noir,4=Cyber), speedlinesMode (0..2), sfxText, twoChar (bool).\nScript:\n")
            + cleanScript;
        const QJsonObject payload{
            {QStringLiteral("model"), modelName},
            {QStringLiteral("prompt"), prompt},
            {QStringLiteral("stream"), false}
        };
        const HttpResponse r = LocalHttpClient::postJson(QStringLiteral("http://127.0.0.1:11434/api/generate"), payload, 35000);
        if (r.ok) {
            const QList<DirectedPanelSpec> parsed = parseLlmPanelJson(r.body, forcedLtStyleMode);
            if (!parsed.isEmpty()) {
                res.specs = parsed;
                res.usedLocalLlm = true;
                res.backendName = QStringLiteral("Ollama (%1)").arg(modelName);
            }
        }
    } else if (probe.llamaCppReachable && !probe.llamaCppModels.isEmpty()) {
        const QString modelName = probe.llamaCppModels.first();
        const QJsonObject payload{
            {QStringLiteral("model"), modelName},
            {QStringLiteral("messages"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("role"), QStringLiteral("user")},
                    {QStringLiteral("content"), QStringLiteral("Output strict JSON array of 3 manga panel objects (beat,dialogue,posePreset,cameraPreset,propKey,backdropMode,speedlinesMode,sfxText) for: ") + cleanScript}
                }
            }}
        };
        const HttpResponse r = LocalHttpClient::postJson(QStringLiteral("http://127.0.0.1:8080/v1/chat/completions"), payload, 35000);
        if (r.ok) {
            const QList<DirectedPanelSpec> parsed = parseLlmPanelJson(r.body, forcedLtStyleMode);
            if (!parsed.isEmpty()) {
                res.specs = parsed;
                res.usedLocalLlm = true;
                res.backendName = QStringLiteral("llama.cpp (%1)").arg(modelName);
            }
        }
    }

    if (res.specs.isEmpty()) {
        res.specs = buildHeuristicSpecs(cleanScript, forcedLtStyleMode);
        res.usedLocalLlm = false;
        res.backendName = QStringLiteral("Built-In Manga Cinematography Engine (Offline)");
    }

    res.generatedPage = buildStagedPageFromPlan(
        QStringLiteral("AI Directed Page"),
        res.specs,
        primaryVrmPath,
        secondaryVrmPath);
    res.success = !res.generatedPage.panels.isEmpty();
    return res;
}

} // namespace CrowAi
