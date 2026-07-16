#include "ExportWorker.h"
#include "../../ExportPipeline.h"
#include "../../StudioSession.h"
#include <QWidget>

ExportWorker::ExportWorker(DocumentSnapshot snapshot, QObject *parent)
    : QThread(parent)
    , m_snapshot(std::move(snapshot))
{
}

void ExportWorker::enqueue(const ExportJob &job)
{
    QMutexLocker locker(&m_mutex);
    m_queue.append(job);
    m_condition.wakeOne();
}

void ExportWorker::cancel()
{
    QMutexLocker locker(&m_mutex);
    m_cancelled = true;
    m_condition.wakeAll();
}

bool ExportWorker::isRunning() const
{
    QMutexLocker locker(&m_mutex);
    return m_running;
}

void ExportWorker::run()
{
    QMutexLocker locker(&m_mutex);
    m_running = true;
    m_cancelled = false;
    locker.unlock();

    ExportPipeline pipeline(m_snapshot);
    int completed = 0;
    int total = 0;

    {
        QMutexLocker qLocker(&m_mutex);
        total = m_queue.size();
    }

    while (true) {
        ExportJob job;
        {
            QMutexLocker qLocker(&m_mutex);
            if (m_cancelled) {
                break;
            }
            if (m_queue.isEmpty()) {
                break;
            }
            job = m_queue.takeFirst();
        }

        QString errorMessage;
        bool success = pipeline.exportPage(job.pageIndex, job.profile, &errorMessage);

        if (success) {
            completed++;
            Q_EMIT progress(completed, total);
            Q_EMIT pageExported(job.pageIndex, QStringLiteral("Page %1 exported").arg(job.pageIndex + 1));
        } else {
            Q_EMIT exportError(job.pageIndex, errorMessage);
        }
    }

    QMutexLocker qLocker(&m_mutex);
    m_running = false;
    Q_EMIT finished(!m_cancelled);
}

ExportQueueDialog::ExportQueueDialog(StudioSession *session, QWidget *parentWidget)
    : QObject(parentWidget)
    , m_session(session)
    , m_parentWidget(parentWidget)
    , m_worker(nullptr)
{
}

void ExportQueueDialog::startBatch(const QList<int> &pageIndices, const ExportProfile &profile)
{
    if (!m_session) return;

    /* Capture an immutable snapshot on the main thread so the worker
       thread can render safely while the user continues editing. */
    DocumentSnapshot snapshot(m_session->document());

    m_worker = new ExportWorker(std::move(snapshot), this);
    connect(m_worker, &ExportWorker::progress, this, [](int completed, int total) {
        qDebug() << "Export progress:" << completed << "/" << total;
    });
    connect(m_worker, &ExportWorker::finished, this, [this](bool success) {
        Q_EMIT batchFinished(success);
    });

    for (int pageIndex : pageIndices) {
        ExportJob job;
        job.pageIndex = pageIndex;
        job.profile = profile;
        m_worker->enqueue(job);
    }
    m_worker->start();
}

void ExportQueueDialog::cancel()
{
    if (m_worker) {
        m_worker->cancel();
    }
}
