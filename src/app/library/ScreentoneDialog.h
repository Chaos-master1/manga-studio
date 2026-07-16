#pragma once

#include "../DocumentModel.h"

#include <QDialog>
#include <QList>
#include <QHash>

class QLineEdit;
class QComboBox;
class QScrollArea;
class QGridLayout;
class QPushButton;
class ScreentoneLibrary;
class ScreentonePreview;

class ScreentoneDialog : public QDialog
{
    Q_OBJECT
public:
    ScreentoneDialog(ScreentoneLibrary *library, QWidget *parent = nullptr);
    ~ScreentoneDialog() override;

    const ScreentoneStyle *selectedStyle() const;
    bool isCustomizeRequested() const { return m_customizeRequested; }

public Q_SLOTS:
    void accept() override;

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private Q_SLOTS:
    void refreshList();
    void onSearchChanged(const QString &text);
    void onCategoryChanged(const QString &category);
    void onCardClicked(const QString &id);
    void onCardDoubleClicked(const QString &id);
    void onCustomizeClicked();

private:
    void clearGrid();
    void selectById(const QString &id);

    ScreentoneLibrary *m_library = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QComboBox *m_categoryCombo = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_gridContainer = nullptr;
    QGridLayout *m_grid = nullptr;
    QPushButton *m_applyButton = nullptr;
    QPushButton *m_customizeButton = nullptr;
    QPushButton *m_cancelButton = nullptr;

    QString m_selectedId;
    bool m_customizeRequested = false;

    QList<ScreentonePreview *> m_cards;
    QHash<QString, ScreentonePreview *> m_cardById;
};
