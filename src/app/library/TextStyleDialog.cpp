#include "TextStyleDialog.h"
#include "TextStylePreview.h"

#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHBoxLayout>

namespace
{
class TextStyleCard : public QFrame
{
public:
    TextStyleCard(const TextStyle &style, QWidget *parent = nullptr) : QFrame(parent), m_style(style) {
        setFrameShape(QFrame::StyledPanel);
        setFixedSize(168, 130);
        setStyleSheet("QFrame { background: #1c202a; border: 1px solid #2b3242; border-radius: 6px; } QFrame:hover { border: 2px solid #dc3d34; }");
        m_preview = new TextStylePreview(this);
        m_preview->setStyle(style);
        m_preview->setGeometry(8, 8, 152, 80);
        m_label = new QLabel(style.name, this);
        m_label->setGeometry(8, 92, 152, 18);
        m_label->setAlignment(Qt::AlignCenter);
        m_label->setStyleSheet("color: #eef1f6; background: transparent; border: none;");
        QFont f = m_label->font();
        f.setPointSize(9);
        m_label->setFont(f);
        m_category = new QLabel(style.category, this);
        m_category->setGeometry(8, 110, 152, 16);
        m_category->setAlignment(Qt::AlignCenter);
        m_category->setStyleSheet("color: #9ca6b8; background: transparent; border: none;");
        QFont fc = m_category->font();
        fc.setPointSize(8);
        m_category->setFont(fc);
    }
    const TextStyle &style() const { return m_style; }
    void setSelected(bool sel) {
        setStyleSheet(sel
            ? "QFrame { background: #361b1c; border: 2px solid #dc3d34; border-radius: 6px; }"
            : "QFrame { background: #1c202a; border: 1px solid #2b3242; border-radius: 6px; } QFrame:hover { border: 2px solid #dc3d34; }");
    }
private:
    TextStyle m_style;
    TextStylePreview *m_preview = nullptr;
    QLabel *m_label = nullptr;
    QLabel *m_category = nullptr;
};
}

TextStyleDialog::TextStyleDialog(TextStyleLibrary *library, QWidget *parent)
    : QDialog(parent), m_library(library)
{
    setWindowTitle("Text Style Library");
    resize(820, 540);

    auto *root = new QVBoxLayout(this);
    auto *topRow = new QHBoxLayout;
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Search text styles…");
    m_search->setClearButtonEnabled(true);
    m_category = new QComboBox(this);
    m_category->addItem("All categories");
    if (m_library) {
        for (const auto &c : m_library->categories()) m_category->addItem(c);
    }

    topRow->addWidget(m_search, 1);
    topRow->addWidget(m_category);
    root->addLayout(topRow);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_cardHost = new QWidget;
    m_cardHost->setStyleSheet("background: #14171e;");
    m_grid = new QGridLayout(m_cardHost);
    m_grid->setSpacing(10);
    m_grid->setContentsMargins(12, 12, 12, 12);
    m_scroll->setWidget(m_cardHost);
    root->addWidget(m_scroll, 1);

    auto *bottomRow = new QHBoxLayout;
    auto *applyBtn = new QPushButton("Apply", this);
    auto *cancelBtn = new QPushButton("Cancel", this);
    bottomRow->addStretch(1);
    bottomRow->addWidget(applyBtn);
    bottomRow->addWidget(cancelBtn);
    root->addLayout(bottomRow);

    connect(applyBtn, &QPushButton::clicked, this, [this]{
        if (m_hasSelection) accept();
    });
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_search, &QLineEdit::textChanged, this, &TextStyleDialog::onSearchChanged);
    connect(m_category, qOverload<const QString &>(&QComboBox::currentTextChanged),
            this, &TextStyleDialog::onCategoryChanged);

    rebuildGrid();
}

const TextStyle *TextStyleDialog::selectedStyle() const
{
    if (!m_hasSelection || !m_library) return nullptr;
    return m_library->byId(m_selected.id);
}

void TextStyleDialog::onSearchChanged(const QString &) { rebuildGrid(); }
void TextStyleDialog::onCategoryChanged(const QString &) { rebuildGrid(); }

void TextStyleDialog::rebuildGrid()
{
    while (m_grid->count() > 0) {
        auto *it = m_grid->takeAt(0);
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    m_cards.clear();
    if (!m_library) return;
    const QString cat = m_category->currentIndex() == 0 ? QString() : m_category->currentText();
    const auto styles = m_library->search(m_search->text(), cat);
    int row = 0, col = 0;
    const int cols = 4;
    for (const auto &s : styles) {
        auto *card = new TextStyleCard(s, m_cardHost);
        card->installEventFilter(this);
        m_grid->addWidget(card, row, col);
        m_cards.append(card);
        if (m_hasSelection && s.id == m_selected.id) card->setSelected(true);
        ++col;
        if (col >= cols) { col = 0; ++row; }
    }
    m_grid->setRowStretch(row + 1, 1);
    m_grid->setColumnStretch(cols, 1);
}

bool TextStyleDialog::eventFilter(QObject *obj, QEvent *event)
{
    auto *card = dynamic_cast<TextStyleCard *>(obj);
    if (!card) return QDialog::eventFilter(obj, event);
    if (event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) onCardClicked(card);
        return true;
    }
    if (event->type() == QEvent::MouseButtonDblClick) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) onCardDoubleClicked(card);
        return true;
    }
    return QDialog::eventFilter(obj, event);
}

void TextStyleDialog::onCardClicked(QWidget *card)
{
    auto *typedCard = static_cast<TextStyleCard *>(card);
    for (auto *c : m_cards) static_cast<TextStyleCard *>(c)->setSelected(c == typedCard);
    m_selected = typedCard->style();
    m_hasSelection = true;
}

void TextStyleDialog::onCardDoubleClicked(QWidget *card)
{
    onCardClicked(card);
    if (m_hasSelection) accept();
}
