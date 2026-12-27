#include "CastDialog.h"
#include "CastPreview.h"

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
class CastCard : public QFrame
{
public:
    CastCard(const CastLibraryEntry &entry, QWidget *parent = nullptr) : QFrame(parent), m_entry(entry) {
        setFrameShape(QFrame::StyledPanel);
        setFixedSize(168, 150);
        setStyleSheet("QFrame { background: #1c202a; border: 1px solid #2b3242; border-radius: 6px; } QFrame:hover { border: 2px solid #dc3d34; }");
        m_preview = new CastPreview(this);
        m_preview->setEntry(entry);
        m_preview->setGeometry(8, 8, 152, 100);
        m_label = new QLabel(this);
        m_label->setGeometry(8, 112, 152, 18);
        m_label->setAlignment(Qt::AlignCenter);
        m_label->setStyleSheet("color: #eef1f6; background: transparent; border: none;");
        QFont f = m_label->font();
        f.setPointSize(9);
        f.setBold(true);
        m_label->setFont(f);
        m_label->setText(QFontMetrics(f).elidedText(entry.name, Qt::ElideRight, 148));
        m_label->setToolTip(entry.name);
        m_category = new QLabel(entry.category, this);
        m_category->setGeometry(8, 130, 152, 16);
        m_category->setAlignment(Qt::AlignCenter);
        m_category->setStyleSheet("color: #9ca6b8; background: transparent; border: none;");
        QFont fc = m_category->font();
        fc.setPointSize(8);
        m_category->setFont(fc);
    }
    const CastLibraryEntry &entry() const { return m_entry; }
    void setSelected(bool sel) {
        setStyleSheet(sel
            ? "QFrame { background: #361b1c; border: 2px solid #dc3d34; border-radius: 6px; }"
            : "QFrame { background: #1c202a; border: 1px solid #2b3242; border-radius: 6px; } QFrame:hover { border: 2px solid #dc3d34; }");
    }
private:
    CastLibraryEntry m_entry;
    CastPreview *m_preview = nullptr;
    QLabel *m_label = nullptr;
    QLabel *m_category = nullptr;
};
}

CastDialog::CastDialog(CastLibrary *library, QWidget *parent)
    : QDialog(parent), m_library(library)
{
    setWindowTitle("Cast Library");
    resize(820, 600);

    auto *root = new QVBoxLayout(this);
    auto *topRow = new QHBoxLayout;
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Search characters by name, role, or id…");
    m_search->setClearButtonEnabled(true);
    m_category = new QComboBox(this);
    m_category->addItem("All roles");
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
    auto *applyBtn = new QPushButton("Add to Cast", this);
    applyBtn->setDefault(true);
    auto *cancelBtn = new QPushButton("Cancel", this);
    bottomRow->addStretch(1);
    bottomRow->addWidget(applyBtn);
    bottomRow->addWidget(cancelBtn);
    root->addLayout(bottomRow);

    connect(applyBtn, &QPushButton::clicked, this, [this]{
        if (m_hasSelection) accept();
    });
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_search, &QLineEdit::textChanged, this, &CastDialog::onSearchChanged);
    connect(m_category, qOverload<const QString &>(&QComboBox::currentTextChanged),
            this, &CastDialog::onCategoryChanged);

    rebuildGrid();
}

const CastLibraryEntry *CastDialog::selectedEntry() const
{
    if (!m_hasSelection || !m_library) return nullptr;
    return m_library->byId(m_selectedId);
}

void CastDialog::onSearchChanged(const QString &) { rebuildGrid(); }
void CastDialog::onCategoryChanged(const QString &) { rebuildGrid(); }

void CastDialog::rebuildGrid()
{
    while (m_grid->count() > 0) {
        auto *it = m_grid->takeAt(0);
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    m_cards.clear();
    if (!m_library) return;
    const QString cat = m_category->currentIndex() == 0 ? QString() : m_category->currentText();
    const auto entries = m_library->search(m_search->text(), cat);
    int row = 0, col = 0;
    const int cols = 4;
    for (const auto &e : entries) {
        auto *card = new CastCard(e, m_cardHost);
        card->installEventFilter(this);
        m_grid->addWidget(card, row, col);
        m_cards.append(card);
        if (m_hasSelection && e.id == m_selectedId) card->setSelected(true);
        ++col;
        if (col >= cols) { col = 0; ++row; }
    }
    m_grid->setRowStretch(row + 1, 1);
    m_grid->setColumnStretch(cols, 1);
}

bool CastDialog::eventFilter(QObject *obj, QEvent *event)
{
    auto *card = dynamic_cast<CastCard *>(obj);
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

void CastDialog::onCardClicked(QWidget *card)
{
    auto *typedCard = static_cast<CastCard *>(card);
    for (auto *c : m_cards) static_cast<CastCard *>(c)->setSelected(c == typedCard);
    m_selectedId = typedCard->entry().id;
    m_hasSelection = true;
}

void CastDialog::onCardDoubleClicked(QWidget *card)
{
    onCardClicked(card);
    if (m_hasSelection) accept();
}
