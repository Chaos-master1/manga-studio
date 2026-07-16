#include "CastPreview.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>

CastPreview::CastPreview(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(140, 100);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
}

void CastPreview::setEntry(const CastLibraryEntry &entry)
{
    m_entry = entry;
    update();
}

void CastPreview::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.fillRect(rect(), QColor("#fbf6ec"));
    p.setPen(QColor("#3a2c20"));
    p.setBrush(Qt::NoBrush);

    const QRect silhouetteRect(width() / 2 - 22, 14, 44, 60);
    p.setBrush(QColor("#2a2018"));
    p.setPen(QPen(QColor("#1a1208"), 1.2));
    p.drawEllipse(silhouetteRect);

    p.setPen(QColor("#1a1208"));
    p.drawLine(silhouetteRect.center().x(), silhouetteRect.bottom(),
               silhouetteRect.center().x(), silhouetteRect.bottom() + 12);

    p.setPen(QPen(QColor("#1a1208"), 3, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(silhouetteRect.center().x() - 14, silhouetteRect.bottom() + 12,
               silhouetteRect.center().x() - 18, silhouetteRect.bottom() + 2);
    p.drawLine(silhouetteRect.center().x() + 14, silhouetteRect.bottom() + 12,
               silhouetteRect.center().x() + 18, silhouetteRect.bottom() + 2);

    p.setBrush(Qt::NoBrush);
    p.setPen(QColor("#3a2c20"));
    QFont nameFont = p.font();
    nameFont.setPointSize(9);
    nameFont.setBold(true);
    p.setFont(nameFont);
    const QRect nameRect(0, height() - 30, width(), 14);
    p.drawText(nameRect, Qt::AlignCenter, m_entry.name);

    QFont roleFont = p.font();
    roleFont.setPointSize(7);
    roleFont.setBold(false);
    p.setFont(roleFont);
    p.setPen(QColor("#7a6450"));
    const QRect roleRect(0, height() - 16, width(), 12);
    p.drawText(roleRect, Qt::AlignCenter, m_entry.role);

    p.setPen(QColor("#5a4030"));
    p.setBrush(QColor("#f3e6c4"));
    p.drawRect(0, 0, width() - 1, height() - 1);
}
