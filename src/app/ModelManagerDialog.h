#pragma once

#include <QDialog>
#include <atomic>
#include <memory>
#include <mutex>

class QLabel;
class QPushButton;
class QTableWidget;

/* Wave 32: Local AI & ONNX Model Manager Hub.
 * Displays DirectML/ONNX Runtime, Local Ollama, and ComfyUI/sd.cpp runtime status,
 * lists all registered ONNX models, and lets users download missing models or open the models folder. */
class ModelManagerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ModelManagerDialog(QWidget *parent = nullptr);
    ~ModelManagerDialog() override;

    void refreshStatus();
    int modelRowCount() const;

private Q_SLOTS:
    void handleDownloadAll();
    void handleOpenFolder();

private:
    struct SharedState
    {
        std::mutex mu;
        bool alive = true;
        ModelManagerDialog *owner = nullptr;
        std::atomic<uint64_t> probeSeq{0};
    };

    void updateRuntimeSummary(
        const QString &onnxHtml,
        const QString &ollamaHtml,
        const QString &diffHtml,
        const QString &modelsDir,
        int readyCount,
        int totalCount);

    std::shared_ptr<SharedState> m_shared;
    QLabel *m_runtimeSummary = nullptr;
    QTableWidget *m_modelTable = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_downloadAllBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
};
