#pragma once

#include "ProjectStore.h"

#include <QString>

class CrowProjectDb
{
public:
    static bool saveProject(
        const QString &crowDbPath,
        const ProjectDocument &doc,
        int activePageIndex,
        int activePanelIndex,
        const QString &blobsRootDir = QString(),
        QString *errorOut = nullptr);

    static bool loadProject(
        const QString &crowDbPath,
        StudioBootstrapState *outState,
        QString *errorOut = nullptr);

    static bool saveSnapshot(
        const QString &crowDbPath,
        const QString &snapshotId,
        const ProjectDocument &doc,
        QString *errorOut = nullptr);

    static bool migrateFromJsonSession(
        const QString &sessionJsonPath,
        const QString &crowDbPath,
        QString *errorOut = nullptr);

    static QString queryJournalMode(
        const QString &crowDbPath,
        QString *errorOut = nullptr);

    static QString assistJobStateInDb(const QString &crowDbPath, const QString &jobId);
    static int assistJobCountInDb(const QString &crowDbPath);
    static bool upsertAssistJob(const QString &crowDbPath, const AssistJob &job, QString *errorOut = nullptr);
};
