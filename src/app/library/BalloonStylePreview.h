#pragma once

#include "../DocumentModel.h"

#include <QWidget>

class BalloonStylePreview : public QWidget
{
    Q_OBJECT
public:
    explicit BalloonStylePreview(QWidget *parent = nullptr);

    void setStyle(const BalloonStyle &style);
    void setSelected(bool selected);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    BalloonStyle m_style;
    bool m_selected = false;
};
