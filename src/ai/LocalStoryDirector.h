#pragma once

#include "../app/DocumentModel.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace CrowAi
{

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
    PageNode generatedPage;
};

/* 100% Local AI Script-to-Manga Page Director:
 * Probes local Ollama (127.0.0.1:11434) and llama.cpp server (127.0.0.1:8080);
 * uses a live local LLM when running, or our built-in Multilingual Manga
 * Cinematography Engine (English/Arabic/Japanese cues) with zero cloud calls. */
class LocalStoryDirector
{
public:
    static LocalLlmProbe probeLocalLlms();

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
