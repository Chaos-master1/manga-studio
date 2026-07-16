#include "TextStylePreview.h"

#include <QPainter>
#include <QColor>
#include <QFont>

TextStylePreview::TextStylePreview(QWidget *parent) : QWidget(parent) {
    setMinimumSize(140, 100);
    setAutoFillBackground(false);
}

void TextStylePreview::setStyle(const TextStyle &style) {
    m_style = style;
    update();
}

void TextStylePreview::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor(245, 240, 230));

    QFont f(m_style.fontFamily);
    f.setPointSize(qMax(8, qMin(m_style.fontSize * 2, 28)));
    f.setBold(m_style.bold);
    f.setItalic(m_style.italic);
    f.setLetterSpacing(QFont::AbsoluteSpacing, m_style.letterSpacing);
    p.setFont(f);
    p.setPen(QColor(m_style.color));
    p.drawText(rect().adjusted(6, 4, -6, -4), Qt::AlignCenter, "AaBb 123");
}
