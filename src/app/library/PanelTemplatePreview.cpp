#include "PanelTemplatePreview.h"

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPen>

PanelTemplatePreview::PanelTemplatePreview(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("PanelTemplatePreview");
    setMouseTracking(true);
    setMinimumSize(140, 200);
    setFixedSize(140, 210);
    setAttribute(Qt::WA_Hover, true);
}

QSize PanelTemplatePreview::sizeHint() const
{
    return QSize(140, 210);
}

void PanelTemplatePreview::setTemplate(const PanelTemplate &templateEntry, bool selected)
{
    m_template = templateEntry;
    m_selected = selected;
    setToolTip(QStringLiteral("%1\n%2 panels\n%3\n%4")
        .arg(templateEntry.name,
             QString::number(templateEntry.panels.size()),
             templateEntry.category,
             templateEntry.tags.isEmpty() ? QStringLiteral("(no tags)") : templateEntry.tags.join(", ")));
    update();
}

void PanelTemplatePreview::setSelected(bool selected)
{
    if (m_selected == selected) {
        return;
    }
    m_selected = selected;
    update();
}

void PanelTemplatePreview::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QColor background = m_selected ? QColor("#361b1c") : QColor("#1c202a");
    QColor border = m_hovered ? QColor("#ef534a") : QColor("#2b3242");
    int borderWidth = m_hovered ? 2 : 1;
    if (m_selected) {
        border = QColor("#dc3d34");
        borderWidth = 2;
    }

    painter.fillRect(rect(), background);
    QPen borderPen(border, borderWidth);
    painter.setPen(borderPen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(rect().adjusted(0, 0, -1, -1));

    constexpr qreal padding = 8.0;
    const QRectF pageRect = rect().adjusted(padding, padding + 16, -padding, -padding - 14);
    painter.fillRect(pageRect, QColor("#fcfbf7"));
    QPen pagePen(QColor("#2f241c"), 2);
    painter.setPen(pagePen);
    painter.drawRect(pageRect);

    if (m_template.panels.isEmpty()) {
        QFont font = painter.font();
        font.setPointSize(8);
        painter.setFont(font);
        painter.setPen(QColor("#7f6b56"));
        painter.drawText(pageRect, Qt::AlignCenter, "(empty)");
        return;
    }

    QPen panelPen(QColor("#2f241c"), 1);
    painter.setPen(panelPen);
    painter.setBrush(Qt::NoBrush);
    for (const PanelTemplatePanel &panel : m_template.panels) {
        const QRectF panelRect(
            pageRect.left() + panel.normalizedRect.left() * pageRect.width(),
            pageRect.top() + panel.normalizedRect.top() * pageRect.height(),
            panel.normalizedRect.width() * pageRect.width(),
            panel.normalizedRect.height() * pageRect.height());
        painter.drawRect(panelRect);
    }

    QFont titleFont = painter.font();
    titleFont.setPointSize(9);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor("#fff6dd"));
    painter.drawText(QRectF(0, 0, width(), 18), Qt::AlignCenter, m_template.name);

    QFont captionFont = painter.font();
    captionFont.setPointSize(7);
    captionFont.setBold(false);
    painter.setFont(captionFont);
    painter.setPen(QColor("#a3a3a3"));
    const QString caption = QStringLiteral("%1  -  %2 panels")
        .arg(m_template.category)
        .arg(m_template.panels.size());
    painter.drawText(QRectF(0, height() - 14, width(), 14), Qt::AlignCenter, caption);
}

void PanelTemplatePreview::mousePressEvent(QMouseEvent *event)
{
    QWidget::mousePressEvent(event);
    if (event->button() == Qt::LeftButton) {
        Q_EMIT clicked();
        event->accept();
    }
}

void PanelTemplatePreview::mouseDoubleClickEvent(QMouseEvent *event)
{
    QWidget::mouseDoubleClickEvent(event);
    if (event->button() == Qt::LeftButton) {
        Q_EMIT doubleClicked();
        event->accept();
    }
}

void PanelTemplatePreview::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    if (!m_hovered) {
        m_hovered = true;
        Q_EMIT hoverChanged(true);
        update();
    }
}

void PanelTemplatePreview::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    if (m_hovered) {
        m_hovered = false;
        Q_EMIT hoverChanged(false);
        update();
    }
}
