#pragma once

#include "../app/DocumentModel.h"

#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

class Panel3DManager;

namespace CrowAi
{

struct PanelCritique
{
    int panelIndex = 0;
    int score = 100;
    double inkRatio = 0.0;
    double topBorderDensity = 0.0;
    double balloonOverlapInk = 0.0;
    QStringList issues;
    QStringList suggestedDirectives;
};

struct PageCritiqueReport
{
    int overallScore = 100;
    bool passed = true;
    bool usedVisionLlm = false;
    QString backendName;
    QList<PanelCritique> panels;
    QString summary;
};

struct VisualRefineResult
{
    int scoreBefore = 0;
    int scoreAfter = 0;
    int iterationsRun = 0;
    int fixesApplied = 0;
    PageCritiqueReport finalReport;
};

/* Wave 28: Closed-Loop Multimodal VLM Visual Self-Critic.
 * Layer 1 (always offline): inspects rendered page pixels for empty/crushed ink,
 * top-border head clipping, balloon overlap / center occlusion, and shot monotony.
 * Layer 2 (optional local VLM): probes Ollama (Qwen2.5-VL / LLaVA / Gemma3) or
 * llama-server (:8080) to attach real art-director feedback. */
class MangaVisualCritic
{
public:
    static PageCritiqueReport critiqueRenderedPage(
        const PageNode &page,
        const QImage &renderedPageImg,
        const WorldStateGraph *ws = nullptr);

    static VisualRefineResult critiqueAndRefinePage(
        PageNode &page,
        WorldStateGraph *ws,
        Panel3DManager *mgr,
        int maxIterations = 2);
};

} // namespace CrowAi
