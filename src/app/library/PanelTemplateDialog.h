#pragma once

#include "PanelTemplateLibrary.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QComboBox;
class QGridLayout;
class QLineEdit;
class QScrollArea;
class PanelTemplatePreview;

class PanelTemplateDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PanelTemplateDialog(PanelTemplateLibrary *library, QWidget *parent = nullptr);
    PanelTemplate selectedTemplate() const;
    bool wantsCustomize() const { return m_wantsCustomize; }

public Q_SLOTS:
    void refresh();

private Q_SLOTS:
    void applyClicked();
    void customizeClicked();

private:
    void rebuildGrid();
    PanelTemplatePreview *previewForId(const QString &id) const;

    PanelTemplateLibrary *m_library = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QComboBox *m_categoryFilter = nullptr;
    QScrollArea *m_scrollArea = nullptr;
    QWidget *m_gridWidget = nullptr;
    QGridLayout *m_gridLayout = nullptr;
    QList<PanelTemplatePreview *> m_previews;

    QString m_selectedId;
    bool m_wantsCustomize = false;
};
