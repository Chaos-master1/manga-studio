#pragma once

#include "../DocumentModel.h"

#include <QWidget>

class PanelTemplatePreview : public QWidget
{
    Q_OBJECT

public:
    explicit PanelTemplatePreview(QWidget *parent = nullptr);

    void setTemplate(const PanelTemplate &templateEntry, bool selected = false);
    const PanelTemplate &templateEntry() const { return m_template; }
    void setSelected(bool selected);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

Q_SIGNALS:
    void clicked();
    void doubleClicked();
    void hoverChanged(bool hovered);

private:
    PanelTemplate m_template;
    bool m_selected = false;
    bool m_hovered = false;
};
