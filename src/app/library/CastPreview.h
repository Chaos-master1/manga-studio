#pragma once

#include "../DocumentModel.h"

#include <QWidget>

class CastPreview : public QWidget
{
    Q_OBJECT
public:
    explicit CastPreview(QWidget *parent = nullptr);
    void setEntry(const CastLibraryEntry &entry);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    CastLibraryEntry m_entry;
};
