#pragma once

#include "SfxLibrary.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QLineEdit;
class QComboBox;
class QScrollArea;
class QGridLayout;

class SfxDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SfxDialog(SfxLibrary *library, QWidget *parent = nullptr);
    const SfxStyle *selectedStyle() const;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private Q_SLOTS:
    void onSearchChanged(const QString &q);
    void onCategoryChanged(const QString &c);
    void rebuildGrid();
    void onCardClicked(QObject *card);
    void onCardDoubleClicked(QObject *card);

private:
    SfxLibrary *m_library;
    QLineEdit *m_search = nullptr;
    QComboBox *m_category = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_cardHost = nullptr;
    QGridLayout *m_grid = nullptr;
    QList<QObject *> m_cards;
    SfxStyle m_selected;
    bool m_hasSelection = false;
};
