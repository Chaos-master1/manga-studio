#pragma once

#include "core/shortcuts/ShortcutManager.h"

#include <QDialog>
#include <QString>

class QLineEdit;
class QTableWidget;

/* Crow Studio v8.0: Searchable Keyboard Shortcuts Editor backed by ShortcutManager
 * with live conflict detection and reset controls. */
class ShortcutEditorDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ShortcutEditorDialog(ShortcutManager *manager, const QString &storagePath, QWidget *parent = nullptr);

    int rowCount() const;
    void setSearchText(const QString &text);

private:
    void populateTable();
    void updateConflictHighlights();
    void applyChangesAndAccept();

    ShortcutManager *m_manager = nullptr;
    ShortcutManager m_working;
    QString m_storagePath;
    QLineEdit *m_searchEdit = nullptr;
    QTableWidget *m_table = nullptr;
};
