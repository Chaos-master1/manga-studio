#pragma once

#include "../../DocumentModel.h"
#include "../../ExportPipeline.h"

#include <QObject>
#include <QPointer>
#include <QThread>
#include <QMutex>
#include <QList>
#include <atomic>
#include <memory>

class StudioSession;
class QWidget;

/*
 * Background batch export on a worker QThread using an immutable DocumentSnapshot.
 * One ExportWorker instance represents one batch; create a fresh instance per batch.
 */

struct ExportJob
{
    int pageIndex = 0;
    ExportProfile profile;
    QString outputFilePath;
};

class ScreentoneLibrary;
class BalloonStyleLibrary;
class TextStyleLibrary;

class ExportWorker : public QThread
{
    Q_OBJECT

public:
    explicit ExportWorker(DocumentSnapshot snapshot, QObject *parent = nullptr);
    ~ExportWorker() override;

    void enqueue(const ExportJob &job);
    void cancel();

    void setScreentoneLibrary(const ScreentoneLibrary *library);
    void setBalloonStyleLibrary(const BalloonStyleLibrary *library);
    void setTextStyleLibrary(const TextStyleLibrary *library);
    void setProjectBlobsRoot(const QString &path);
    void setPdfDocumentTarget(const QString &pdfFilePath);

    QString lastError() const;

Q_SIGNALS:
    void progress(int completed, int total);
    void pageExported(int pageIndex, const QString &filePath);
    void exportError(int pageIndex, const QString &errorMessage);
    void batchFinished(bool allSucceeded, int succeededCount, int totalCount);

protected:
    void run() override;

private:
    DocumentSnapshot m_snapshot;
    QList<ExportJob> m_queue;
    mutable QMutex m_mutex;
    int m_totalJobs = 0;
    bool m_cancelled = false;
    std::atomic<bool> m_cancelAtomic{false};
    QString m_pdfDocumentTarget;
    QString m_projectBlobsRoot;
    QString m_lastError;
    std::unique_ptr<ScreentoneLibrary> m_ownedScreentoneLib;
    std::unique_ptr<BalloonStyleLibrary> m_ownedBalloonLib;
    std::unique_ptr<TextStyleLibrary> m_ownedTextLib;
};

/*
 * ExportQueueDialog — session-scoped batch controller with safe thread teardown.
 * For MainWindow's bottom Queue dock progress UI use MainWindow::startAsyncExport directly.
 */
class ExportQueueDialog : public QObject
{
    Q_OBJECT

public:
    explicit ExportQueueDialog(StudioSession *session, QWidget *parentWidget = nullptr);
    ~ExportQueueDialog() override;

    void startBatch(const QList<int> &pageIndices, const ExportProfile &profile);
    void setProjectBlobsRoot(const QString &path);
    void cancel();
    bool isBatchRunning() const;

Q_SIGNALS:
    void progressChanged(int done, int total);
    void batchFinished(bool success);

private:
    StudioSession *m_session = nullptr;
    QWidget *m_parentWidget = nullptr;
    QString m_projectBlobsRoot;
    QPointer<ExportWorker> m_worker;
};
