#include "ExportWorker.h"
#include "../../ExportPipeline.h"
#include "../../StudioSession.h"
#include "../../library/BalloonStyleLibrary.h"
#include "../../library/ScreentoneLibrary.h"
#include "../../library/TextStyleLibrary.h"

#include <QFileInfo>
#include <QDir>
#include <QWidget>

ExportWorker::ExportWorker(DocumentSnapshot snapshot, QObject *parent)
    : QThread(parent)
    , m_snapshot(std::move(snapshot))
{
}

ExportWorker::~ExportWorker()
{
    if (QThread::isRunning()) {
        cancel();
        wait();
    }
}

void ExportWorker::enqueue(const ExportJob &job)
{
    QMutexLocker locker(&m_mutex);
    m_queue.append(job);
    ++m_totalJobs;
}

void ExportWorker::cancel()
{
    m_cancelAtomic.store(true, std::memory_order_release);
    QMutexLocker locker(&m_mutex);
    m_cancelled = true;
}

void ExportWorker::setScreentoneLibrary(const ScreentoneLibrary *library)
{
    std::unique_ptr<ScreentoneLibrary> snap;
    if (library) {
        snap = std::make_unique<ScreentoneLibrary>(nullptr);
        snap->copyStylesFrom(*library);
    }
    QMutexLocker locker(&m_mutex);
    m_ownedScreentoneLib = std::move(snap);
}

void ExportWorker::setBalloonStyleLibrary(const BalloonStyleLibrary *library)
{
    std::unique_ptr<BalloonStyleLibrary> snap;
    if (library) {
        snap = std::make_unique<BalloonStyleLibrary>(nullptr);
        snap->copyStylesFrom(*library);
    }
    QMutexLocker locker(&m_mutex);
    m_ownedBalloonLib = std::move(snap);
}

void ExportWorker::setTextStyleLibrary(const TextStyleLibrary *library)
{
    std::unique_ptr<TextStyleLibrary> snap;
    if (library) {
        snap = std::make_unique<TextStyleLibrary>(nullptr);
        snap->copyStylesFrom(*library);
    }
    QMutexLocker locker(&m_mutex);
    m_ownedTextLib = std::move(snap);
}

void ExportWorker::setProjectBlobsRoot(const QString &path)
{
    QMutexLocker locker(&m_mutex);
    m_projectBlobsRoot = path;
}

void ExportWorker::setPdfDocumentTarget(const QString &pdfFilePath)
{
    QMutexLocker locker(&m_mutex);
    m_pdfDocumentTarget = pdfFilePath;
}

QString ExportWorker::lastError() const
{
    QMutexLocker locker(&m_mutex);
    return m_lastError;
}

void ExportWorker::run()
{
    const ScreentoneLibrary *toneLib = nullptr;
    const BalloonStyleLibrary *balloonLib = nullptr;
    const TextStyleLibrary *textLib = nullptr;
    QString blobsRoot;
    QString pdfTarget;
    QList<ExportJob> initialJobs;
    int totalJobsAtStart = 0;
    bool cancelledAtStart = false;
    {
        QMutexLocker locker(&m_mutex);
        toneLib = m_ownedScreentoneLib.get();
        balloonLib = m_ownedBalloonLib.get();
        textLib = m_ownedTextLib.get();
        blobsRoot = m_projectBlobsRoot;
        pdfTarget = m_pdfDocumentTarget;
        initialJobs = m_queue;
        totalJobsAtStart = m_totalJobs;
        cancelledAtStart = m_cancelled;
        if (!pdfTarget.isEmpty()) m_queue.clear();
    }

    ExportPipeline pipeline(m_snapshot);
    pipeline.setScreentoneLibrary(toneLib);
    pipeline.setBalloonStyleLibrary(balloonLib);
    pipeline.setTextStyleLibrary(textLib);
    pipeline.setProjectBlobsRoot(blobsRoot);
    pipeline.setCancelFlag(&m_cancelAtomic);

    if (!pdfTarget.isEmpty()) {
        QList<int> pageIndices;
        for (const ExportJob &j : initialJobs) pageIndices.append(j.pageIndex);
        const int total = qMax(pageIndices.size(), initialJobs.size());

        if (cancelledAtStart || pageIndices.isEmpty()) {
            Q_EMIT batchFinished(false, 0, total);
            return;
        }

        ExportProfile pdfProf = initialJobs.first().profile;
        pdfProf.format = ExportFormat::Pdf;
        pdfProf.exportAllPages = false;
        pdfProf.selectedPageIndices = pageIndices;
        pdfProf.outputFileName = pdfTarget;

        int pagesDrawn = 0;
        connect(&pipeline, &ExportPipeline::exportProgress, this,
            [this, &pagesDrawn, total](int, int, const QString &) {
                ++pagesDrawn;
                Q_EMIT progress(qMin(pagesDrawn, total), total);
            }, Qt::DirectConnection);

        QString err;
        const bool ok = pipeline.exportPdfDocument(pdfProf, pdfTarget, &err);
        const bool cancelledNow = m_cancelAtomic.load(std::memory_order_acquire);
        if (!ok && !cancelledNow) {
            {
                QMutexLocker locker(&m_mutex);
                m_lastError = err;
            }
            Q_EMIT exportError(pageIndices.value(0, -1), err);
        }
        const int succCount = ok ? total : qBound(0, pagesDrawn, total);
        Q_EMIT progress(succCount, total);
        Q_EMIT batchFinished(ok && !cancelledNow, succCount, total);
        return;
    }

    /* Per-page batch: one warm ExportPipeline reused across all jobs (one worker-local Panel3DManager). */
    int processed = 0;
    int succeeded = 0;
    int failed = 0;
    while (true) {
        ExportJob job;
        int totalNow = 0;
        bool multiJob = false;
        {
            QMutexLocker locker(&m_mutex);
            if (m_cancelled || m_cancelAtomic.load(std::memory_order_acquire)) break;
            if (m_queue.isEmpty()) break;
            job = m_queue.takeFirst();
            totalNow = qMax(m_totalJobs, processed + 1);
            multiJob = totalNow > 1;
        }

        if (job.profile.dpi <= 0) {
            ++failed;
            ++processed;
            const QString errMsg = QStringLiteral("Invalid export DPI (%1).").arg(job.profile.dpi);
            {
                QMutexLocker locker(&m_mutex);
                if (m_lastError.isEmpty()) m_lastError = errMsg;
            }
            Q_EMIT exportError(job.pageIndex, errMsg);
            Q_EMIT progress(processed, totalNow);
            continue;
        }

        ExportProfile p = job.profile;
        if (!job.outputFilePath.isEmpty()) {
            p.outputFileName = job.outputFilePath;
        } else if (multiJob) {
            p.outputFileName.clear();
        }

        QString err;
        const bool ok = pipeline.exportPage(job.pageIndex, p, &err);
        ++processed;
        if (ok) {
            ++succeeded;
        } else {
            ++failed;
            {
                QMutexLocker locker(&m_mutex);
                if (m_lastError.isEmpty()) m_lastError = err;
            }
        }

        {
            QMutexLocker locker(&m_mutex);
            totalNow = qMax(m_totalJobs, processed);
        }
        Q_EMIT progress(processed, totalNow);
        if (ok) {
            Q_EMIT pageExported(job.pageIndex, ExportPipeline::outputFilePathFor(p, job.pageIndex));
        } else {
            Q_EMIT exportError(job.pageIndex, err);
        }
    }

    int finalTotal = 0;
    bool cancelledFinal = false;
    {
        QMutexLocker locker(&m_mutex);
        finalTotal = qMax(m_totalJobs, processed);
        cancelledFinal = m_cancelled || m_cancelAtomic.load(std::memory_order_acquire);
    }
    if (processed > 0 && !cancelledFinal) {
        Q_EMIT progress(processed, finalTotal);
    }
    const bool allOk = !cancelledFinal && failed == 0 && finalTotal > 0 && processed == finalTotal;
    Q_EMIT batchFinished(allOk, succeeded, finalTotal);
}

ExportQueueDialog::ExportQueueDialog(StudioSession *session, QWidget *parentWidget)
    : QObject(parentWidget)
    , m_session(session)
    , m_parentWidget(parentWidget)
{
}

ExportQueueDialog::~ExportQueueDialog()
{
    cancel();
    if (m_worker) {
        m_worker->wait(15000);
    }
}

bool ExportQueueDialog::isBatchRunning() const
{
    return m_worker && m_worker->isRunning();
}

void ExportQueueDialog::setProjectBlobsRoot(const QString &path)
{
    m_projectBlobsRoot = path;
}

void ExportQueueDialog::startBatch(const QList<int> &pageIndices, const ExportProfile &profile)
{
    if (!m_session) return;

    if (m_worker) {
        m_worker->cancel();
        m_worker->wait(15000);
        m_worker = nullptr;
    }

    DocumentSnapshot snapshot(m_session->document());
    auto *w = new ExportWorker(std::move(snapshot), this);
    m_worker = w;
    w->setScreentoneLibrary(m_session->screentoneLibrary());
    w->setBalloonStyleLibrary(m_session->balloonStyleLibrary());
    w->setTextStyleLibrary(m_session->textStyleLibrary());
    if (!m_projectBlobsRoot.isEmpty()) {
        w->setProjectBlobsRoot(m_projectBlobsRoot);
    }

    ExportProfile baseProfile = profile;
    if (profile.format == ExportFormat::Pdf && pageIndices.size() > 1) {
        const QString dir = profile.outputDirectory.isEmpty() ? QDir::currentPath() : profile.outputDirectory;
        const QString pdfPath = !profile.outputFileName.isEmpty()
            ? (QFileInfo(profile.outputFileName).isAbsolute()
                ? profile.outputFileName
                : QDir(dir).filePath(profile.outputFileName))
            : QDir(dir).filePath(QStringLiteral("chapter.pdf"));
        w->setPdfDocumentTarget(pdfPath);
    }

    for (int pageIndex : pageIndices) {
        ExportJob job;
        job.pageIndex = pageIndex;
        job.profile = baseProfile;
        if (pageIndices.size() > 1) job.profile.outputFileName.clear();
        w->enqueue(job);
    }

    connect(w, &ExportWorker::progress, this, &ExportQueueDialog::progressChanged);
    connect(w, &ExportWorker::batchFinished, this, [this](bool allOk, int, int) {
        Q_EMIT batchFinished(allOk);
    });
    connect(w, &QThread::finished, this, [this, w]() {
        if (m_worker == w) m_worker = nullptr;
        w->deleteLater();
    });
    w->start();
}

void ExportQueueDialog::cancel()
{
    if (m_worker) {
        m_worker->cancel();
    }
}
