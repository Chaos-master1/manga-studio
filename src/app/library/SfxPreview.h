#pragma once

#include "../DocumentModel.h"

#include <QWidget>

class SfxPreview : public QWidget
{
    Q_OBJECT
public:
    explicit SfxPreview(QWidget *parent = nullptr);
    void setStyle(const SfxStyle &style);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    SfxStyle m_style;
};
