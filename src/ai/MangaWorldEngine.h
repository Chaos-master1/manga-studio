#pragma once

#include "../app/DocumentModel.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace CrowAi
{

/* Wave 24B: MangaMind Surgical Edit Result — reports exact delta vs preserved state. */
struct SurgicalEditResult
{
    bool applied = false;
    QString summary;
    QStringList changedFields;
    QStringList preservedFields;
};

/* Wave 24B: Long-Range Continuity Issue across pages, scenes, cast, props, and lettering. */
struct ContinuityIssue
{
    QString id;
    QString severity; // "error" | "warning"
    QString category; // "IdentityDrift" | "Spatial180Flip" | "PropDiscontinuity" | "SetWeatherDrift" | "BalloonOverlap"
    int pageIndex = 0;
    int panelIndex = 0;
    QString description;
    QString fixHint;
    bool autoFixable = true;
};

struct ContinuityReport
{
    bool passed = true;
    int pagesScanned = 0;
    int panelsScanned = 0;
    QList<ContinuityIssue> issues;
};

/* Wave 25: Autonomous multi-page manga chapter generation specification. */
struct ChapterGenerationSpec
{
    QString title;
    QString genrePreset = QStringLiteral("crow_noir"); // "crow_noir" | "shonen_rooftop_duel" | "shrine_mystery"
    QString customScript;
    int targetPages = 4;
    bool enableJapaneseVerticalText = true;
    bool enableSsaa2x = true;
    QStringList castVrmOverrides; // Optional artist-sculpted .vrm paths for [lead, rival, ally]
};

/* Crow Studio v12.0: Full Kishotenketsu One-Shot Manga specification. */
struct OneShotSpec
{
    QString title;
    QString storyPreset = QStringLiteral("vermilion_watch"); // "vermilion_watch" | "custom"
    QString customScript;
    int targetPages = 6; // 4..6
    bool enableJapaneseVerticalText = false; // default Western LTR readable English
    bool enableSsaa2x = true;
    QStringList castVrmOverrides;
};

/* MangaMind Intelligence Engine — Persistent World State, Surgical Natural-Language
 * Panel Directives, Long-Range Continuity Audit/Auto-Fix, Autonomous Multi-Page
 * Manga Chapter Synthesis, and Opt-In Private-by-Default Creative Feedback Ledger. */
class MangaWorldEngine
{
public:
    static void syncWorldStateFromDocument(ProjectDocument &doc);

    static SurgicalEditResult applySurgicalDirective(
        PanelScene3D &scene,
        WorldStateGraph *worldState,
        const QString &directiveText,
        int targetCharIndex = 0);

    static ContinuityReport auditContinuity(const ProjectDocument &doc);
    static int autoFixContinuity(ProjectDocument &doc);

    static ProjectDocument generateAutonomousChapter(const ChapterGenerationSpec &spec);
    static ProjectDocument generateOneShotManga(const OneShotSpec &spec);
    static ProjectDocument generateCastReferenceSheetDoc(const ProjectDocument &sourceDoc);

    static bool recordCreativeFeedbackEvent(
        WorldStateGraph &ws,
        const QString &eventType,
        const QString &summary,
        const QStringList &changedFields);
};

} // namespace CrowAi
