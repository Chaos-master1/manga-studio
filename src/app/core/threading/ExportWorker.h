#pragma once

#include "../../DocumentModel.h"
#include "../../ExportPipeline.h"

#include <QObject>
#include <QThread>
#include <QMutex>
#include <QWaitCondition>
#include <QList>

class StudioSession;
class QWidget;

/*
 * MangaStudio Background Export Worker
 *
 * Runs page export in a background thread using an immutable DocumentSnapshot
 * captured on the main thread.  This guarantees thread-safety without locks
 * inside the document model.
 */

struct ExportJob
{
    int pageIndex;
    ExportProfile profile;
};

class ExportWorker : public QThread
{
    Q_OBJECT

public:
    explicit ExportWorker(DocumentSnapshot snapshot, QObject *parent = nullptr);

    void enqueue(const ExportJob &job);
    void cancel();
    bool isRunning() const;

Q_SIGNALS:
    void progress(int completed, int total);
    void pageExported(int pageIndex, const QString &filePath);
    void exportError(int pageIndex, const QString &errorMessage);
    void finished(bool success);

protected:
    void run() override;

private:
    DocumentSnapshot m_snapshot;
    QList<ExportJob> m_queue;
    mutable QMutex m_mutex;
    mutable QWaitCondition m_condition;
    bool m_cancelled = false;
    bool m_running = false;
};

/*
 * ExportQueueDialog — simple progress dialog for batch exports
 */

class ExportQueueDialog : public QObject
{
    Q_OBJECT

public:
    explicit ExportQueueDialog(StudioSession *session, QWidget *parentWidget = nullptr);

    void startBatch(const QList<int> &pageIndices, const ExportProfile &profile);
    void cancel();

Q_SIGNALS:
    void batchFinished(bool success);

private:
    StudioSession *m_session = nullptr;
    QWidget *m_parentWidget = nullptr;
    ExportWorker *m_worker = nullptr;
};
