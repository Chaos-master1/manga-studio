#pragma once

#include <QDialog>
#include <QList>
#include <QPointer>
#include <QString>

class QAction;
class QLineEdit;
class QListWidget;
class QMainWindow;

/* Crow Studio v8.0: Keyboard-first fuzzy Command Palette (Ctrl+K) indexing all
 * visible menu actions across the workstation. */
class CommandPaletteDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CommandPaletteDialog(QMainWindow *mainWindow, QWidget *parent = nullptr);

    static int fuzzyScore(const QString &query, const QString &candidate);

    int indexedActionCount() const;
    void setFilterText(const QString &text);
    QString topMatchText() const;
    QAction *selectedAction() const;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    struct Entry
    {
        QString categoryPath;
        QString label;
        QString shortcutText;
        QString searchKey;
        QPointer<QAction> action;
    };

    void indexMenus(QMainWindow *mainWindow);
    void rebuildList(const QString &query);
    void acceptCurrent();

    QList<Entry> m_entries;
    QLineEdit *m_filterEdit = nullptr;
    QListWidget *m_list = nullptr;
    QPointer<QAction> m_chosenAction;
};
