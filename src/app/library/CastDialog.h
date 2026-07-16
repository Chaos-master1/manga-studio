#pragma once

#include "CastLibrary.h"

#include <QDialog>
#include <QList>

class QLineEdit;
class QComboBox;
class QScrollArea;
class QGridLayout;

class CastDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CastDialog(CastLibrary *library, QWidget *parent = nullptr);
    const CastLibraryEntry *selectedEntry() const;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private Q_SLOTS:
    void onSearchChanged(const QString &q);
    void onCategoryChanged(const QString &c);
    void rebuildGrid();

private:
    void onCardClicked(QWidget *card);
    void onCardDoubleClicked(QWidget *card);

    CastLibrary *m_library;
    QLineEdit *m_search = nullptr;
    QComboBox *m_category = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_cardHost = nullptr;
    QGridLayout *m_grid = nullptr;
    QList<QWidget *> m_cards;
    QString m_selectedId;
    bool m_hasSelection = false;
};
