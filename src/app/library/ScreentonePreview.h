#pragma once

#include "../DocumentModel.h"

#include <QWidget>

class ScreentonePreview : public QWidget
{
    Q_OBJECT
public:
    explicit ScreentonePreview(QWidget *parent = nullptr);

    void setStyle(const ScreentoneStyle &style);
    void setSelected(bool selected);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    ScreentoneStyle m_style;
    bool m_selected = false;
};
