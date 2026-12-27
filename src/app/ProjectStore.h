#pragma once

#include "DocumentModel.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

struct StudioBootstrapState
{
    ProjectDocument document;
    int activePageIndex = 0;
    int activePanelIndex = 0;
    QString projectRootPath;
    int sessionVersion = 0;
    QString savedAt;
    bool recoveredCorruptSession = false;
    QStringList missingOrCorruptBlobs;
};

QJsonObject serializeDocument(const ProjectDocument &document);
ProjectDocument deserializeDocument(const QJsonObject &json);
QJsonObject serializeSnapshotManifest(const SnapshotManifest &manifest);
SnapshotManifest deserializeSnapshotManifest(const QJsonObject &json);

class ProjectStore
{
public:
    explicit ProjectStore(const QString &projectRootDir = QString());

    StudioBootstrapState ensureStudioSession(bool prefer3DStarter = false) const;
    QString blobsRootPath() const;
    bool saveStudioSession(
        const ProjectDocument &document,
        int activePageIndex,
        int activePanelIndex,
        QString *errorMessage = nullptr) const;

    bool saveAutosave(
        const ProjectDocument &document,
        int activePageIndex,
        int activePanelIndex,
        QString *errorMessage = nullptr) const;
    bool loadAutosave(StudioBootstrapState *outState, QString *errorMessage = nullptr) const;
    bool hasNewerAutosave(qint64 *ageSeconds = nullptr) const;
    bool clearAutosave(QString *errorMessage = nullptr) const;

    bool saveSnapshot(
        const QString &snapshotId,
        const ProjectDocument &document,
        QString *errorMessage = nullptr) const;
    bool loadSnapshot(
        const QString &snapshotId,
        ProjectDocument *outDocument,
        QString *errorMessage = nullptr) const;
    bool deleteSnapshot(const QString &snapshotId, QString *errorMessage = nullptr) const;
    QStringList listSnapshots() const;
    int pruneOldSnapshots(int keepCount, QString *errorMessage = nullptr) const;

    QString sessionPath() const;
    QString autosavePath() const;
    QString autosaveRotatedPath(int rotation) const;
    QString snapshotRootPath() const;
    QString exportsRootPath() const;
    QString backupsRootPath() const;

    bool saveSnapshotManifest(const SnapshotManifest &manifest, QString *errorMessage = nullptr) const;
    bool loadSnapshotManifest(SnapshotManifest *outManifest, QString *errorMessage = nullptr) const;
    bool hasNewerAutosave(qint64 *ageSeconds, const QString &referenceFilePath) const;

    static constexpr int currentSessionVersion() { return 2; }
    static constexpr int maxSnapshotRetained() { return 10; }
    static constexpr int maxAutosaveRotations() { return 5; }

private:
    QString m_projectRootOverride;
    QString appProjectsRootPath() const;
    QString defaultProjectRootPath() const;
    bool ensureProjectFolders(QString *errorMessage = nullptr) const;
    bool writeAtomic(const QString &finalPath, const QByteArray &payload, QString *errorMessage) const;
    StudioBootstrapState deserializeSessionRoot(const QJsonObject &root) const;
};
