#pragma once

#include <QDialog>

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

    void refreshStatus();
    int modelRowCount() const;

private Q_SLOTS:
    void handleDownloadAll();
    void handleOpenFolder();

private:
    QLabel *m_runtimeSummary = nullptr;
    QTableWidget *m_modelTable = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_downloadAllBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
};
