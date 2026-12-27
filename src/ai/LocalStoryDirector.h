#pragma once

#include "../app/DocumentModel.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace CrowAi
{

/* §35 Reviewable Story Beat Card — editable, reorderable, and explicitly
 * accepted before any staged page or panel mutation is committed. */
struct StoryBeatCard
{
    QString id;
    QString beat;
    QString camera = QStringLiteral("Three-Quarter");
    QStringList cast;
    QString poseHint = QStringLiteral("Hero Confident");
    QString expressionPreset = QStringLiteral("Neutral");
    QString rigState = QStringLiteral("Live 3D Stage");
    QStringList dialogue;
    QString speaker;
    QString mood = QStringLiteral("Tense");
    QStringList requiredProps;
    QString requiredBackground;
    int backdropMode = 0;
    int ltStyleMode = 0;
    int speedlinesMode = 0;
    QString sfxText;
    bool twoChar = false;
    QString secondaryPose = QStringLiteral("Dramatic Guard");
    bool accepted = true;
};

struct DirectedPanelSpec
{
    QString beat;
    QString dialogue;
    QString speaker;
    QString posePreset = QStringLiteral("Hero Confident");
    QString expressionPreset = QStringLiteral("Neutral");
    QString cameraPreset = QStringLiteral("Three-Quarter");
    QString propKey;
    int backdropMode = 0;
    int ltStyleMode = 0;
    int speedlinesMode = 0;
    QString sfxText;
    bool twoChar = false;
    QString secondaryPose = QStringLiteral("Dramatic Guard");
};

struct LocalLlmProbe
{
    bool ollamaReachable = false;
    QStringList ollamaModels;
    bool llamaCppReachable = false;
    QStringList llamaCppModels;
};

struct StoryDirectionResult
{
    bool success = false;
    bool usedLocalLlm = false;
    QString backendName;
    QString errorMessage;
    QList<DirectedPanelSpec> specs;
    QList<StoryBeatCard> beatCards;
    PageNode generatedPage;
};

/* §35 Local AI Story Director & Reviewable Beat Card Engine:
 * Probes local Ollama (127.0.0.1:11434) and llama.cpp server (127.0.0.1:8080);
 * extracts deterministic script clauses without repeating lines or fabricating
 * unsolicited plotlines, and builds non-occluding staged 3D pages ONLY after
 * explicit user review & acceptance. */
class LocalStoryDirector
{
public:
    static LocalLlmProbe probeLocalLlms();

    /* §35 Step 1: Propose reviewable StoryBeatCards without mutating any project page. */
    static StoryDirectionResult proposeBeatCards(
        const QString &scriptText,
        const QString &preferredModel = QString(),
        int forcedLtStyleMode = -1);

    /* §35 Step 2: Build a staged Live 3D PageNode from user-reviewed StoryBeatCards
     * with non-occluding balloon placement. */
    static PageNode buildStagedPageFromBeats(
        const QString &pageTitle,
        const QList<StoryBeatCard> &cards,
        const QString &primaryVrmPath,
        const QString &secondaryVrmPath);

    static StoryDirectionResult directMangaPage(
        const QString &scriptText,
        const QString &preferredModel = QString(),
        const QString &primaryVrmPath = QStringLiteral("builtin://mannequin"),
        const QString &secondaryVrmPath = QStringLiteral("builtin://mannequin"),
        int forcedLtStyleMode = -1);

    static PageNode buildStagedPageFromPlan(
        const QString &pageTitle,
        const QList<DirectedPanelSpec> &specs,
        const QString &primaryVrmPath,
        const QString &secondaryVrmPath);
};

} // namespace CrowAi
