#pragma once

#include "../DocumentModel.h"

#include <QWidget>

class TextStylePreview : public QWidget
{
    Q_OBJECT
public:
    explicit TextStylePreview(QWidget *parent = nullptr);
    void setStyle(const TextStyle &style);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    TextStyle m_style;
};
