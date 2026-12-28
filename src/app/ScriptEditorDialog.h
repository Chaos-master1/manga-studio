#pragma once

#include "DocumentModel.h"

#include <QDialog>
#include <QJsonObject>
#include <QString>

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;
class StudioSession;

class ScriptEditorDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ScriptEditorDialog(StudioSession *session, QWidget *parent = nullptr);

    /* Pure helpers (headless-safe for --selftest) */
    static QString exportChapterScriptText(const ProjectDocument &doc);
    static QJsonObject exportChapterScriptJson(const ProjectDocument &doc);
    static int applyChapterScriptJson(StudioSession &session, const QJsonObject &scriptJson);

    /* Test/UI accessors */
    int totalRowCount() const;
    int visibleRowCount() const;
    void setFilterText(const QString &text);
    QTableWidget *tableWidget() const { return m_table; }

private:
    void rebuildTable();
    void applyFilters();
    void updateStatsLabel();
    void setActivePageVertical(bool vertical);
    void handleJumpToCanvas();
    void handleExportScript();
    void handleImportScript();

    StudioSession *m_session = nullptr;
    QLineEdit *m_filterEdit = nullptr;
    QComboBox *m_styleFilterCombo = nullptr;
    QLabel *m_statsLabel = nullptr;
    QTableWidget *m_table = nullptr;
    bool m_populating = false;
};
