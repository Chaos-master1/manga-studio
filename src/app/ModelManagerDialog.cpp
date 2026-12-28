#include "ModelManagerDialog.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../ai/LocalHttpClient.h"
#include "../ai/OnnxAiEngine.h"

#include <QDesktopServices>
#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMetaObject>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>
#include <QVBoxLayout>
#include <thread>

ModelManagerDialog::ModelManagerDialog(QWidget *parent)
    : QDialog(parent)
    , m_shared(std::make_shared<SharedState>())
{
    m_shared->owner = this;
    setObjectName(QStringLiteral("modelManagerDialog"));
    setWindowTitle(QStringLiteral("Crow Studio — Local AI & ONNX Model Manager Hub"));
    resize(780, 520);
    setStyleSheet(QStringLiteral(
        "QDialog { background: #14171f; color: #e6eaf2; }"
        "QLabel { color: #d8dee9; }"
        "QTableWidget { background: #1b202b; color: #e6eaf2; gridline-color: #2e3440; border: 1px solid #353c4d; }"
        "QHeaderView::section { background: #232834; color: #cfd6e6; padding: 6px; border: 1px solid #353c4d; font-weight: 600; }"
        "QPushButton { background: #252b38; color: #e6eaf2; border: 1px solid #3d465c; border-radius: 4px; padding: 6px 12px; }"
        "QPushButton:hover { background: #31394a; }"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 14, 14, 14);
    root->setSpacing(10);

    auto *header = new QLabel(QStringLiteral("<b>Local AI & DirectML ONNX Model Hub</b> — Zero cloud lock-in. All models run locally in Crow Studio."), this);
    root->addWidget(header);

    m_runtimeSummary = new QLabel(this);
    m_runtimeSummary->setWordWrap(true);
    m_runtimeSummary->setStyleSheet(QStringLiteral("QLabel { background: #1b202b; border: 1px solid #353c4d; border-radius: 4px; padding: 8px; }"));
    root->addWidget(m_runtimeSummary);

    m_modelTable = new QTableWidget(0, 5, this);
    m_modelTable->setObjectName(QStringLiteral("modelManagerTable"));
    m_modelTable->setHorizontalHeaderLabels({
        QStringLiteral("Key"),
        QStringLiteral("Model Name"),
        QStringLiteral("Status"),
        QStringLiteral("Size (MB)"),
        QStringLiteral("File")
    });
    m_modelTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_modelTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_modelTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_modelTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_modelTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_modelTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_modelTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(m_modelTable, 1);

    m_statusLabel = new QLabel(QStringLiteral("Ready."), this);
    m_statusLabel->setStyleSheet(QStringLiteral("QLabel { color: #aeb8cc; font-size: 9pt; }"));
    root->addWidget(m_statusLabel);

    auto *btnRow = new QHBoxLayout();
    m_downloadAllBtn = new QPushButton(QStringLiteral("Download All Missing Models"), this);
    m_downloadAllBtn->setObjectName(QStringLiteral("modelHubDownloadAllBtn"));
    m_refreshBtn = new QPushButton(QStringLiteral("Refresh Runtimes"), this);
    m_refreshBtn->setObjectName(QStringLiteral("modelHubRefreshBtn"));
    auto *openFolderBtn = new QPushButton(QStringLiteral("Open Models Folder"), this);
    auto *closeBtn = new QPushButton(QStringLiteral("Close"), this);

    btnRow->addWidget(m_downloadAllBtn);
    btnRow->addWidget(m_refreshBtn);
    btnRow->addWidget(openFolderBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);

    connect(m_downloadAllBtn, &QPushButton::clicked, this, &ModelManagerDialog::handleDownloadAll);
    connect(m_refreshBtn, &QPushButton::clicked, this, &ModelManagerDialog::refreshStatus);
    connect(openFolderBtn, &QPushButton::clicked, this, &ModelManagerDialog::handleOpenFolder);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    refreshStatus();
}

ModelManagerDialog::~ModelManagerDialog()
{
    if (m_shared) {
        std::lock_guard<std::mutex> lock(m_shared->mu);
        m_shared->alive = false;
        m_shared->owner = nullptr;
    }
}

void ModelManagerDialog::updateRuntimeSummary(
    const QString &onnxHtml,
    const QString &ollamaHtml,
    const QString &diffHtml,
    const QString &modelsDir,
    int readyCount,
    int totalCount)
{
    if (!m_runtimeSummary) return;
    m_runtimeSummary->setText(QStringLiteral(
        "<b>ONNX Runtime:</b> %1 &nbsp;&nbsp;|&nbsp;&nbsp; "
        "<b>Ollama:</b> %2 &nbsp;&nbsp;|&nbsp;&nbsp; "
        "<b>Diffusion:</b> %3<br>"
        "<b>Models Directory:</b> %4 (%5 / %6 ready)")
        .arg(onnxHtml, ollamaHtml, diffHtml, modelsDir)
        .arg(readyCount)
        .arg(totalCount));
}

void ModelManagerDialog::refreshStatus()
{
    const CrowAi::OnnxRuntimeStatus onnx = CrowAi::OnnxAiEngine::inspectStatus();
    const QString modelsDir = CrowAi::OnnxAiEngine::modelsDirectory();
    const int readyCount = onnx.readyModels();
    const int totalCount = static_cast<int>(onnx.models.size());

    const QString onnxStr = onnx.onnxRuntimeAvailable
        ? QStringLiteral("<span style='color:#4ade80;'>%1</span>").arg(onnx.executionProviderName.toHtmlEscaped())
        : QStringLiteral("<span style='color:#f87171;'>Unavailable</span>");
    updateRuntimeSummary(
        onnxStr,
        QStringLiteral("<span style='color:#93c5fd;'>Probing...</span>"),
        QStringLiteral("<span style='color:#93c5fd;'>Probing...</span>"),
        modelsDir.toHtmlEscaped(),
        readyCount,
        totalCount);

    m_modelTable->setRowCount(totalCount);
    for (int i = 0; i < totalCount; ++i) {
        const CrowAi::OnnxModelInfo &mi = onnx.models[i];
        const bool isValid = mi.present && mi.fileSizeBytes > 1000000;
        m_modelTable->setItem(i, 0, new QTableWidgetItem(mi.key));
        m_modelTable->setItem(i, 1, new QTableWidgetItem(mi.displayName));
        auto *stItem = new QTableWidgetItem(isValid ? QStringLiteral("Ready") : (mi.present ? QStringLiteral("Truncated") : QStringLiteral("Missing")));
        stItem->setForeground(isValid ? QColor(QStringLiteral("#4ade80")) : QColor(QStringLiteral("#fbbf24")));
        m_modelTable->setItem(i, 2, stItem);
        const QString mb = mi.present ? QString::number(mi.fileSizeBytes / (1024.0 * 1024.0), 'f', 1) : QStringLiteral("—");
        m_modelTable->setItem(i, 3, new QTableWidgetItem(mb));
        m_modelTable->setItem(i, 4, new QTableWidgetItem(mi.fileName));
    }

    const std::shared_ptr<SharedState> st = m_shared;
    const uint64_t seq = st->probeSeq.fetch_add(1) + 1;
    std::thread([st, seq, onnxStr, modelsDir, readyCount, totalCount]() {
        const CrowAi::HttpResponse ollamaResp = CrowAi::LocalHttpClient::get(QStringLiteral("http://127.0.0.1:11434/api/tags"), 250);
        const CrowAi::DiffusionProbeStatus diff = CrowAi::LocalDiffusionBridge::probeRuntime();
        const QString ollamaStr = ollamaResp.ok
            ? QStringLiteral("<span style='color:#4ade80;'>Online (127.0.0.1:11434)</span>")
            : QStringLiteral("<span style='color:#fbbf24;'>Offline (Optional VLM/LLM)</span>");
        const QString diffStr = (diff.comfyUiReachable || diff.sdCppCliFound)
            ? QStringLiteral("<span style='color:#4ade80;'>Ready (%1)</span>").arg(diff.comfyUiReachable ? QStringLiteral("ComfyUI") : QStringLiteral("sd.cpp"))
            : QStringLiteral("<span style='color:#93c5fd;'>Built-In Mangaka Finish</span>");
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner || st->probeSeq.load() != seq) {
            return;
        }
        QMetaObject::invokeMethod(st->owner, [st, seq, onnxStr, ollamaStr, diffStr, modelsDir, readyCount, totalCount]() {
            if (!st->alive || !st->owner || st->probeSeq.load() != seq) {
                return;
            }
            st->owner->updateRuntimeSummary(onnxStr, ollamaStr, diffStr, modelsDir.toHtmlEscaped(), readyCount, totalCount);
        }, Qt::QueuedConnection);
    }).detach();
}

int ModelManagerDialog::modelRowCount() const
{
    return m_modelTable ? m_modelTable->rowCount() : 0;
}

void ModelManagerDialog::handleDownloadAll()
{
    if (m_downloadAllBtn) m_downloadAllBtn->setEnabled(false);
    if (m_refreshBtn) m_refreshBtn->setEnabled(false);
    if (m_statusLabel) m_statusLabel->setText(QStringLiteral("Downloading missing models in background..."));
    const std::shared_ptr<SharedState> st = m_shared;
    std::thread([st]() {
        QString err;
        const int downloaded = CrowAi::OnnxAiEngine::downloadAllMissingModels(&err);
        std::lock_guard<std::mutex> lock(st->mu);
        if (!st->alive || !st->owner) return;
        QMetaObject::invokeMethod(st->owner, [st, downloaded, err]() {
            if (!st->alive || !st->owner) return;
            ModelManagerDialog *dlg = st->owner;
            if (dlg->m_downloadAllBtn) dlg->m_downloadAllBtn->setEnabled(true);
            if (dlg->m_refreshBtn) dlg->m_refreshBtn->setEnabled(true);
            if (downloaded > 0) {
                dlg->m_statusLabel->setText(QStringLiteral("Downloaded %1 model(s) successfully.").arg(downloaded));
            } else if (!err.isEmpty()) {
                dlg->m_statusLabel->setText(QStringLiteral("Download note: %1").arg(err));
            } else {
                dlg->m_statusLabel->setText(QStringLiteral("All registered models are already present."));
            }
            dlg->refreshStatus();
        }, Qt::QueuedConnection);
    }).detach();
}

void ModelManagerDialog::handleOpenFolder()
{
    const QString dir = CrowAi::OnnxAiEngine::modelsDirectory();
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}
