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
        return 4;
    }
    if (containsAny(lower, {QStringLiteral("noir"), QStringLiteral("dark"), QStringLiteral("shadow"),
                            QStringLiteral("rain"), QStringLiteral("alley"), QStringLiteral("ظلام"), QStringLiteral("ليل")})) {
        return 3;
    }
    if (containsAny(lower, {QStringLiteral("sakura"), QStringLiteral("cherry"), QStringLiteral("bloom"),
                            QStringLiteral("confess"), QStringLiteral("romance"), QStringLiteral("ساكورا"), QStringLiteral("زهر")})) {
        return 2;
    }
    if (containsAny(lower, {QStringLiteral("sky"), QStringLiteral("sunset"), QStringLiteral("roof"),
                            QStringLiteral("shrine"), QStringLiteral("torii"), QStringLiteral("wind"),
                            QStringLiteral("سماء"), QStringLiteral("غروب"), QStringLiteral("سطح"), QStringLiteral("معبد")})) {
        return 1;
    }
    return 0;
}

QString backdropName(int mode)
{
    switch (mode) {
    case 1: return QStringLiteral("Sunset Sky");
    case 2: return QStringLiteral("Shojo Sakura");
    case 3: return QStringLiteral("Noir Vignette");
    case 4: return QStringLiteral("Cyber Horizon");
    default: return QStringLiteral("Clean Manga Paper");
    }
}

QString inferMood(const QString &lower, bool isAction)
{
    if (isAction) return QStringLiteral("High-Tension Action");
    if (containsAny(lower, {QStringLiteral("sakura"), QStringLiteral("confess"), QStringLiteral("smile"), QStringLiteral("love")})) {
        return QStringLiteral("Warm / Emotional");
    }
    if (containsAny(lower, {QStringLiteral("noir"), QStringLiteral("dark"), QStringLiteral("rain"), QStringLiteral("shadow")})) {
        return QStringLiteral("Moody / Noir");
    }
    return QStringLiteral("Dramatic");
}

/* Deterministic clause extractor: strictly follows actual user script clauses (1..4),
 * NEVER repeats lines across panels and NEVER fabricates unsolicited plotlines! */
QList<StoryBeatCard> buildDeterministicBeatCards(const QString &scriptText, int forcedStyle)
{
    const QString cleanText = scriptText.trimmed();
    if (cleanText.isEmpty()) {
        return {};
    }
    const QString lower = cleanText.toLower();

    /* Split on newlines or terminal sentence punctuation (including optional closing quote) */
    const QStringList rawClauses = cleanText.split(
        QRegularExpression(QStringLiteral("[\\r\\n]+|(?<=[.!?؟。][\"»」]?)\\s+")),
        Qt::SkipEmptyParts);
    QStringList clauses;
    for (const QString &c : rawClauses) {
        const QString t = c.trimmed();
        if (!t.isEmpty()) {
            clauses.append(t);
        }
    }
    if (clauses.isEmpty()) {
        clauses.append(cleanText);
    }
    /* Cap at 4 beats per page by merging overflow clauses into the 4th card rather than dropping them */
    while (clauses.size() > 4) {
        const QString tail = clauses.takeLast();
        clauses.last() += QLatin1Char(' ') + tail;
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

    const QRegularExpression quoteRe(QStringLiteral("\"([^\"]+)\"|«([^»]+)»|「([^」]+)」"));
    QList<StoryBeatCard> cards;
    const int panelCount = static_cast<int>(clauses.size());

    for (int i = 0; i < panelCount; ++i) {
        const QString clause = clauses[i];
        const QString clauseLower = clause.toLower();
        const QString localProp = extractPrimaryProp(clauseLower);
        const QString effectiveProp = !localProp.isEmpty() ? localProp : (i == 0 ? sceneProp : QString());

        StoryBeatCard card;
        card.id = QStringLiteral("beat-%1").arg(i + 1);
        card.beat = clause;
        card.ltStyleMode = baseStyle;
        card.backdropMode = (i == 1 && isAction) ? 0 : sceneBackdrop;
        card.requiredBackground = backdropName(card.backdropMode);
        card.mood = inferMood(clauseLower, isAction);
        card.rigState = QStringLiteral("Live 3D Stage");

        /* Extract dialogue strictly from THIS clause (quotes or "Speaker: line") */
        auto qIt = quoteRe.globalMatch(clause);
        while (qIt.hasNext()) {
            const auto m = qIt.next();
            for (int g = 1; g <= 3; ++g) {
                if (!m.captured(g).trimmed().isEmpty()) {
                    card.dialogue.append(m.captured(g).trimmed());
                    break;
                }
            }
        }
        if (card.dialogue.isEmpty() && clause.contains(QLatin1Char(':'))) {
            const int colon = clause.indexOf(QLatin1Char(':'));
            const QString spk = clause.left(colon).trimmed();
            const QString spoken = clause.mid(colon + 1).trimmed();
            static const QRegularExpression kSpeakerRe(QStringLiteral("^[^\\d\\s:;,()\\[\\]{}]{1,28}(?:\\s+[^\\d\\s:;,()\\[\\]{}]{1,20}){0,2}$"));
            if (kSpeakerRe.match(spk).hasMatch() && !spoken.isEmpty()) {
                card.speaker = spk;
                card.dialogue.append(spoken);
            }
        }

        const bool hasTwo = containsAny(clauseLower, {QStringLiteral("rival"), QStringLiteral("together"),
                                                      QStringLiteral("face"), QStringLiteral("vs"),
                                                      QStringLiteral("غريم"), QStringLiteral("مواجهة")});
        card.twoChar = hasTwo;
        card.cast = {card.speaker.isEmpty() ? QStringLiteral("Hero Lead") : card.speaker};
        if (hasTwo) {
            card.cast.append(QStringLiteral("Rival"));
            card.secondaryPose = QStringLiteral("Dramatic Guard");
        }
        if (!effectiveProp.isEmpty()) {
            card.requiredProps.append(effectiveProp);
        }

        if (i == 0) {
            card.camera = QStringLiteral("Wide Establishing");
            card.poseHint = isAction ? QStringLiteral("Over Shoulder") : QStringLiteral("Hero Confident");
            card.expressionPreset = QStringLiteral("Determined");
        } else if (i == 1) {
            card.camera = isAction ? QStringLiteral("Hero Low-Angle") : QStringLiteral("Three-Quarter");
            card.poseHint = containsAny(clauseLower, {QStringLiteral("katana"), QStringLiteral("sword"), QStringLiteral("سيف")})
                ? QStringLiteral("Katana Draw")
                : (isAction ? QStringLiteral("Action Punch") : QStringLiteral("Pointing Accuse"));
            card.expressionPreset = isAction ? QStringLiteral("Angry") : QStringLiteral("Surprised");
            card.speedlinesMode = isAction ? 1 : 0;
            card.sfxText = containsAny(clauseLower, {QStringLiteral("katana"), QStringLiteral("sword"), QStringLiteral("سيف")})
                ? QStringLiteral("SHING!!")
                : (isAction ? QStringLiteral("BOOM!!") : QString());
        } else if (i == 2) {
            card.camera = QStringLiteral("Close-Up");
            card.poseHint = isAction ? QStringLiteral("Dramatic Guard") : QStringLiteral("Thinking Chin");
            card.expressionPreset = isAction ? QStringLiteral("Grin") : QStringLiteral("Happy");
            card.speedlinesMode = isAction ? 2 : 0;
            card.sfxText = isAction ? QStringLiteral("DOOM!!") : QString();
        } else {
            card.camera = QStringLiteral("Low Dutch");
            card.poseHint = QStringLiteral("Power Stance");
            card.expressionPreset = QStringLiteral("Serious");
            card.speedlinesMode = isAction ? 1 : 0;
        }
        cards.append(card);
    }
    return cards;
}

QList<StoryBeatCard> parseLlmBeatJson(const QByteArray &rawBody, int forcedStyle)
{
    QList<StoryBeatCard> cards;
    const QString text = QString::fromUtf8(rawBody);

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
        return cards;
    }
    const QJsonDocument arrDoc = QJsonDocument::fromJson(jsonPayload.mid(startArr, endArr - startArr + 1).toUtf8());
    if (!arrDoc.isArray()) {
        return cards;
    }
    const QJsonArray arr = arrDoc.array();
    for (int i = 0; i < arr.size() && i < 4; ++i) {
        const QJsonObject o = arr[i].toObject();
        StoryBeatCard c;
        c.id = QStringLiteral("beat-%1").arg(i + 1);
        c.beat = o.value(QStringLiteral("beat")).toString();
        const QString dlg = o.value(QStringLiteral("dialogue")).toString().trimmed();
        if (!dlg.isEmpty()) c.dialogue.append(dlg);
        c.speaker = o.value(QStringLiteral("speaker")).toString();
        c.poseHint = o.value(QStringLiteral("posePreset")).toString(QStringLiteral("Hero Confident"));
        c.expressionPreset = o.value(QStringLiteral("expressionPreset")).toString(QStringLiteral("Neutral"));
        c.camera = o.value(QStringLiteral("cameraPreset")).toString(QStringLiteral("Three-Quarter"));
        const QString pk = o.value(QStringLiteral("propKey")).toString().trimmed();
        if (!pk.isEmpty()) c.requiredProps.append(pk);
        c.backdropMode = std::clamp(o.value(QStringLiteral("backdropMode")).toInt(0), 0, 4);
        c.requiredBackground = backdropName(c.backdropMode);
        c.ltStyleMode = (forcedStyle >= 0 && forcedStyle <= 2)
            ? forcedStyle
            : std::clamp(o.value(QStringLiteral("ltStyleMode")).toInt(0), 0, 2);
        c.speedlinesMode = std::clamp(o.value(QStringLiteral("speedlinesMode")).toInt(0), 0, 3);
        c.sfxText = o.value(QStringLiteral("sfxText")).toString();
        c.twoChar = o.value(QStringLiteral("twoChar")).toBool(false);
        c.cast = {c.speaker.isEmpty() ? QStringLiteral("Hero Lead") : c.speaker};
        if (c.twoChar) c.cast.append(QStringLiteral("Rival"));
        if (!c.beat.isEmpty() || !c.dialogue.isEmpty()) {
            cards.append(c);
        }
    }
    return cards;
}

DirectedPanelSpec beatCardToPanelSpec(const StoryBeatCard &c)
{
    DirectedPanelSpec sp;
    sp.beat = c.beat;
    sp.dialogue = c.dialogue.join(QStringLiteral("\n"));
    sp.speaker = c.speaker;
    sp.posePreset = c.poseHint;
    sp.expressionPreset = c.expressionPreset;
    sp.cameraPreset = c.camera;
    sp.propKey = c.requiredProps.isEmpty() ? QString() : c.requiredProps.first();
    sp.backdropMode = c.backdropMode;
    sp.ltStyleMode = c.ltStyleMode;
    sp.speedlinesMode = c.speedlinesMode;
    sp.sfxText = c.sfxText;
    sp.twoChar = c.twoChar;
    sp.secondaryPose = c.secondaryPose;
    return sp;
}

StoryBeatCard panelSpecToBeatCard(const DirectedPanelSpec &sp, int idx)
{
    StoryBeatCard c;
    c.id = QStringLiteral("beat-%1").arg(idx + 1);
    c.beat = sp.beat;
    if (!sp.dialogue.trimmed().isEmpty()) c.dialogue.append(sp.dialogue.trimmed());
    c.speaker = sp.speaker;
    c.poseHint = sp.posePreset;
    c.expressionPreset = sp.expressionPreset;
    c.camera = sp.cameraPreset;
    if (!sp.propKey.trimmed().isEmpty()) c.requiredProps.append(sp.propKey.trimmed());
    c.backdropMode = sp.backdropMode;
    c.requiredBackground = backdropName(sp.backdropMode);
    c.ltStyleMode = sp.ltStyleMode;
    c.speedlinesMode = sp.speedlinesMode;
    c.sfxText = sp.sfxText;
    c.twoChar = sp.twoChar;
    c.secondaryPose = sp.secondaryPose;
    c.cast = {sp.speaker.isEmpty() ? QStringLiteral("Hero Lead") : sp.speaker};
    if (sp.twoChar) c.cast.append(QStringLiteral("Rival"));
    return c;
}

/* Compute non-occluding balloon rect in panel upper-outer corner, clear of central character face/head zone */
QRectF nonOccludingBalloonRect(const QRectF &panelRect, int balloonIdx, bool rtlCorner)
{
    const bool narrowPanel = (panelRect.width() < 0.50);
    const qreal maxW = std::max(0.05, panelRect.width() - 0.02);
    const qreal maxH = std::max(0.05, panelRect.height() - 0.02);
    const qreal bw = std::clamp(panelRect.width() * (narrowPanel ? 0.44 : 0.32), std::min(0.14, maxW), std::min(0.26, maxW));
    const qreal bh = std::clamp(panelRect.height() * (narrowPanel ? 0.19 : 0.24), std::min(0.075, maxH), std::min(0.125, maxH));
    const qreal padX = 0.015;
    const qreal padY = 0.015;
    const bool placeRight = (balloonIdx % 2 == 0) ? rtlCorner : !rtlCorner;
    const qreal bx = placeRight
        ? (panelRect.right() - bw - padX)
        : (panelRect.left() + padX);
    const qreal by = panelRect.top() + padY + (balloonIdx / 2) * (bh + 0.012);
    return QRectF(
        std::clamp(bx, panelRect.left() + 0.008, panelRect.right() - bw - 0.008),
        std::clamp(by, panelRect.top() + 0.008, panelRect.bottom() - bh - 0.008),
        bw,
        bh);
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

StoryDirectionResult LocalStoryDirector::proposeBeatCards(
    const QString &scriptText,
    const QString &preferredModel,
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
            "You are a manga storyboard director. Break the following script into 1 to 4 manga panel beat cards. "
            "Do NOT invent plotlines or repeat lines not in the script. "
            "Reply strictly with a JSON array of objects with keys: beat, dialogue, speaker, posePreset "
            "(Hero Confident, Katana Draw, Action Punch, Action Kick, Dramatic Guard, Over Shoulder, Pointing Accuse, Power Stance), "
            "cameraPreset (Wide Establishing, Hero Low-Angle, Three-Quarter, Close-Up, Low Dutch), "
            "propKey (empty or: katana, torii_gate, rooftop_fence, shrine_lantern, street_lamp, cafe_table, cyber_arch), "
            "backdropMode (0=White,1=Sky,2=Sakura,3=Noir,4=Cyber), speedlinesMode (0..2), sfxText, twoChar (bool).\nScript:\n")
            + cleanScript;
        const QJsonObject payload{
            {QStringLiteral("model"), modelName},
            {QStringLiteral("prompt"), prompt},
            {QStringLiteral("stream"), false}
        };
        const HttpResponse r = LocalHttpClient::postJson(QStringLiteral("http://127.0.0.1:11434/api/generate"), payload, 35000);
        if (r.ok) {
            const QList<StoryBeatCard> parsed = parseLlmBeatJson(r.body, forcedLtStyleMode);
            if (!parsed.isEmpty()) {
                res.beatCards = parsed;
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
                    {QStringLiteral("content"), QStringLiteral("Output strict JSON array of manga panel beat cards (beat,dialogue,posePreset,cameraPreset,propKey,backdropMode,speedlinesMode,sfxText) without inventing plotlines for: ") + cleanScript}
                }
            }}
        };
        const HttpResponse r = LocalHttpClient::postJson(QStringLiteral("http://127.0.0.1:8080/v1/chat/completions"), payload, 35000);
        if (r.ok) {
            const QList<StoryBeatCard> parsed = parseLlmBeatJson(r.body, forcedLtStyleMode);
            if (!parsed.isEmpty()) {
                res.beatCards = parsed;
                res.usedLocalLlm = true;
                res.backendName = QStringLiteral("llama.cpp (%1)").arg(modelName);
            }
        }
    }

    if (res.beatCards.isEmpty()) {
        res.beatCards = buildDeterministicBeatCards(cleanScript, forcedLtStyleMode);
        res.usedLocalLlm = false;
        res.backendName = QStringLiteral("Built-In Deterministic Clause Director (Offline)");
    }

    for (const StoryBeatCard &c : res.beatCards) {
        res.specs.append(beatCardToPanelSpec(c));
    }
    res.success = !res.beatCards.isEmpty();
    return res;
}

PageNode LocalStoryDirector::buildStagedPageFromBeats(
    const QString &pageTitle,
    const QList<StoryBeatCard> &cards,
    const QString &primaryVrmPath,
    const QString &secondaryVrmPath)
{
    QList<StoryBeatCard> acceptedCards;
    for (const StoryBeatCard &c : cards) {
        if (c.accepted) acceptedCards.append(c);
    }

    PageNode page;
    page.id = QStringLiteral("ai-page-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    page.title = pageTitle.isEmpty() ? QStringLiteral("Directed Scene") : pageTitle;
    page.templateLabel = QStringLiteral("Story Beat Workspace");
    page.notes = QStringLiteral("Built from user-reviewed §35 StoryBeatCards + deterministic Live 3D LT Stage.");
    page.layers = {
        {QStringLiteral("Guides"), true},
        {QStringLiteral("Panel frames"), true},
        {QStringLiteral("Characters"), true},
        {QStringLiteral("Dialogue"), true},
        {QStringLiteral("Tone"), true},
        {QStringLiteral("Effects"), true},
        {QStringLiteral("Drawing"), true}
    };

    const QList<QRectF> layout1 = { QRectF(0.08, 0.08, 0.84, 0.84) };
    const QList<QRectF> layout2 = {
        QRectF(0.08, 0.06, 0.84, 0.42),
        QRectF(0.08, 0.51, 0.84, 0.42)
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
    const QList<QRectF> &rects = (acceptedCards.size() >= 4) ? layout4
        : (acceptedCards.size() == 3 ? layout3 : (acceptedCards.size() == 2 ? layout2 : layout1));

    const QString leadPath = primaryVrmPath.isEmpty() ? QStringLiteral("builtin://anime/shonen_hero") : primaryVrmPath;
    const QString rivalPath = secondaryVrmPath.isEmpty() ? QStringLiteral("builtin://anime/cyber_rival") : secondaryVrmPath;

    const int n = std::min(static_cast<int>(acceptedCards.size()), static_cast<int>(rects.size()));
    for (int i = 0; i < n; ++i) {
        const StoryBeatCard &card = acceptedCards[i];
        PanelNode pn;
        pn.id = QStringLiteral("ai-panel-%1").arg(i + 1);
        pn.label = QStringLiteral("Panel %1").arg(i + 1);
        pn.normalizedRect = rects[i];
        pn.beat = card.beat;
        pn.camera = card.camera;
        pn.dialogue = card.dialogue.join(QStringLiteral("\n"));
        pn.finishHint = QStringLiteral("Live 3D Stage — %1 (%2).").arg(card.mood, card.requiredBackground);

        pn.scene3d.enabled = true;
        pn.scene3d.renderState = PanelRenderState::Live;
        pn.scene3d.camera.preset = (card.twoChar && card.camera == QLatin1String("Close-Up"))
            ? QStringLiteral("Three-Quarter")
            : card.camera;
        pn.scene3d.camera.yawDeg = (i % 2 == 0) ? 18.0 : -22.0;
        pn.scene3d.camera.pitchDeg = (card.camera == QLatin1String("Hero Low-Angle")) ? -8.0 : 5.0;
        pn.scene3d.camera.distance = (card.camera == QLatin1String("Wide Establishing"))
            ? 2.85 : (card.twoChar ? 2.45 : ((card.camera == QLatin1String("Close-Up")) ? 1.25 : 2.15));
        pn.scene3d.camera.targetOffsetY = (!card.dialogue.isEmpty() && !card.twoChar && rects[i].width() < 0.50) ? 0.12 : 0.0;
        pn.scene3d.lt.styleMode = std::clamp(card.ltStyleMode, 0, 2);
        pn.scene3d.lt.backdropMode = std::clamp(card.backdropMode, 0, 4);
        pn.scene3d.lt.speedlinesMode = std::clamp(card.speedlinesMode, 0, 3);
        pn.scene3d.lt.speedlinesStrength = (card.speedlinesMode > 0) ? 0.72 : 0.0;

        Panel3DCharacter lead;
        lead.id = QStringLiteral("char-lead");
        lead.displayName = !card.cast.isEmpty() ? card.cast.first() : QStringLiteral("Hero Lead");
        lead.vrmFilePath = leadPath;
        lead.posePreset = card.poseHint;
        lead.expressionPreset = card.expressionPreset;
        lead.expressionWeight = 0.75;
        lead.posX = card.twoChar ? -0.32 : ((!card.dialogue.isEmpty() && rects[i].width() < 0.50) ? -0.14 : 0.0);
        lead.yawDeg = card.twoChar ? 28.0 : 12.0;
        pn.scene3d.characters.append(lead);

        if (card.twoChar) {
            Panel3DCharacter rival;
            rival.id = QStringLiteral("char-rival");
            rival.displayName = (card.cast.size() >= 2) ? card.cast[1] : QStringLiteral("Rival");
            rival.vrmFilePath = rivalPath;
            rival.posePreset = card.secondaryPose;
            rival.posX = 0.38;
            rival.posZ = 0.24;
            rival.yawDeg = -138.0;
            rival.clothTintHex = QStringLiteral("#8ea4c2");
            rival.clothTintStrength = 0.65;
            pn.scene3d.characters.append(rival);
        }

        for (int pk = 0; pk < card.requiredProps.size(); ++pk) {
            const QString &propKey = card.requiredProps[pk];
            if (propKey.trimmed().isEmpty()) continue;
            StagePropItem prop;
            prop.id = QStringLiteral("prop-%1-%2").arg(i + 1).arg(pk + 1);
            prop.propKey = propKey;
            if (propKey == QLatin1String("katana")) {
                prop.socketBone = QStringLiteral("rightHand");
                prop.characterId = lead.id;
                prop.gripOffset = QVector3D(0.0f, 0.02f, 0.0f);
            } else {
                prop.socketBone = QStringLiteral("floor");
                prop.worldPos = QVector3D(0.0f, 0.0f, -0.85f);
            }
            pn.scene3d.props.append(prop);
        }

        /* Non-occluding balloon placement clear of center character head/face silhouette */
        for (int bi = 0; bi < card.dialogue.size(); ++bi) {
            const QString line = card.dialogue[bi].trimmed();
            if (line.isEmpty()) continue;
            const QRectF bRect = nonOccludingBalloonRect(rects[i], bi, true);
            const QPointF panelCenter = rects[i].center();
            const QPointF tail(
                bRect.center().x() + (panelCenter.x() - bRect.center().x()) * 0.45,
                bRect.bottom() + 0.025);
            SpeechBalloonNode bn{
                QStringLiteral("balloon-ai-%1-%2").arg(i + 1).arg(bi + 1),
                QStringLiteral("Balloon %1").arg(bi + 1),
                line,
                bRect,
                tail,
                (card.speedlinesMode > 0) ? QStringLiteral("SFX burst") : QStringLiteral("Dialogue oval")
            };
            pn.balloons.append(bn);
        }

        if (!card.sfxText.isEmpty()) {
            SceneObjectNode sfx;
            sfx.id = QStringLiteral("sfx-ai-%1").arg(i + 1);
            sfx.label = card.sfxText;
            sfx.category = QStringLiteral("SFX");
            sfx.normalizedRect = QRectF(
                rects[i].right() - std::min(0.28, rects[i].width() * 0.65),
                rects[i].bottom() - std::min(0.14, rects[i].height() * 0.30),
                std::min(0.26, rects[i].width() * 0.60),
                std::min(0.12, rects[i].height() * 0.26));
            sfx.layerName = QStringLiteral("Effects");
            sfx.sourceName = card.sfxText;
            pn.objects.append(sfx);
        }

        page.panels.append(pn);
    }
    return page;
}

PageNode LocalStoryDirector::buildStagedPageFromPlan(
    const QString &pageTitle,
    const QList<DirectedPanelSpec> &specs,
    const QString &primaryVrmPath,
    const QString &secondaryVrmPath)
{
    QList<StoryBeatCard> cards;
    cards.reserve(specs.size());
    for (int i = 0; i < specs.size(); ++i) {
        cards.append(panelSpecToBeatCard(specs[i], i));
    }
    return buildStagedPageFromBeats(pageTitle, cards, primaryVrmPath, secondaryVrmPath);
}

StoryDirectionResult LocalStoryDirector::directMangaPage(
    const QString &scriptText,
    const QString &preferredModel,
    const QString &primaryVrmPath,
    const QString &secondaryVrmPath,
    int forcedLtStyleMode)
{
    StoryDirectionResult res = proposeBeatCards(scriptText, preferredModel, forcedLtStyleMode);
    if (!res.success) {
        return res;
    }
    res.generatedPage = buildStagedPageFromBeats(
        QStringLiteral("Directed Scene"),
        res.beatCards,
        primaryVrmPath,
        secondaryVrmPath);
    res.success = !res.generatedPage.panels.isEmpty();
    return res;
}

} // namespace CrowAi
