#include "BalloonStyleDialog.h"
#include "BalloonStyleLibrary.h"
#include "BalloonStylePreview.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QMouseEvent>
#include <QSignalBlocker>

BalloonStyleDialog::BalloonStyleDialog(BalloonStyleLibrary *library, QWidget *parent)
    : QDialog(parent)
    , m_library(library)
{
    setWindowTitle(tr("Apply balloon style"));
    resize(720, 540);
    setModal(true);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    QHBoxLayout *filters = new QHBoxLayout();
    QLabel *searchLabel = new QLabel(tr("Search"), this);
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(tr("name, id, tag…"));
    QLabel *catLabel = new QLabel(tr("Category"), this);
    m_categoryCombo = new QComboBox(this);
    m_categoryCombo->addItem(tr("All"), QStringLiteral("All"));
    if (m_library) {
        const QStringList cats = m_library->categories();
        for (const QString &c : cats) {
            m_categoryCombo->addItem(c, c);
        }
    }
    filters->addWidget(searchLabel);
    filters->addWidget(m_searchEdit, 1);
    filters->addWidget(catLabel);
    filters->addWidget(m_categoryCombo, 0);
    root->addLayout(filters);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_gridContainer = new QWidget(m_scroll);
    m_gridContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_grid = new QGridLayout(m_gridContainer);
    m_grid->setContentsMargins(8, 8, 8, 8);
    m_grid->setSpacing(8);
    m_scroll->setWidget(m_gridContainer);
    root->addWidget(m_scroll, 1);

    QHBoxLayout *buttons = new QHBoxLayout();
    buttons->addStretch(1);
    m_applyButton = new QPushButton(tr("Apply"), this);
    m_applyButton->setDefault(true);
    m_customizeButton = new QPushButton(tr("Customize…"), this);
    m_cancelButton = new QPushButton(tr("Cancel"), this);
    buttons->addWidget(m_applyButton);
    buttons->addWidget(m_customizeButton);
    buttons->addWidget(m_cancelButton);
    root->addLayout(buttons);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &BalloonStyleDialog::onSearchChanged);
    connect(m_categoryCombo, qOverload<const QString &>(&QComboBox::currentTextChanged),
            this, &BalloonStyleDialog::onCategoryChanged);
    connect(m_applyButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_customizeButton, &QPushButton::clicked, this, &BalloonStyleDialog::onCustomizeClicked);
    connect(m_cancelButton, &QPushButton::clicked, this, &QDialog::reject);

    m_applyButton->setEnabled(false);
    m_customizeButton->setEnabled(false);

    refreshList();
}

BalloonStyleDialog::~BalloonStyleDialog() = default;

void BalloonStyleDialog::refreshList()
{
    clearGrid();
    if (!m_library) {
        return;
    }
    const QString query = m_searchEdit ? m_searchEdit->text() : QString();
    const QString category = m_categoryCombo ? m_categoryCombo->currentData().toString() : QStringLiteral("All");
    const QList<BalloonStyle> matches = m_library->search(query, category);
    int row = 0;
    int col = 0;
    constexpr int kCols = 4;
    for (const BalloonStyle &s : matches) {
        BalloonStylePreview *card = new BalloonStylePreview(m_gridContainer);
        card->setStyle(s);
        m_grid->addWidget(card, row, col);
        m_cards.append(card);
        m_cardById.insert(s.id, card);
        card->setProperty("styleId", s.id);
        card->installEventFilter(this);
        ++col;
        if (col >= kCols) {
            col = 0;
            ++row;
        }
    }
    if (!m_selectedId.isEmpty()) {
        selectById(m_selectedId);
    }
}

void BalloonStyleDialog::clearGrid()
{
    for (BalloonStylePreview *c : std::as_const(m_cards)) {
        m_grid->removeWidget(c);
        c->deleteLater();
    }
    m_cards.clear();
    m_cardById.clear();
}

void BalloonStyleDialog::onSearchChanged(const QString &text)
{
    Q_UNUSED(text);
    refreshList();
}

void BalloonStyleDialog::onCategoryChanged(const QString &category)
{
    Q_UNUSED(category);
    refreshList();
}

void BalloonStyleDialog::selectById(const QString &id)
{
    m_selectedId = id;
    for (auto it = m_cardById.begin(); it != m_cardById.end(); ++it) {
        it.value()->setSelected(it.key() == id);
    }
    const bool has = !id.isEmpty() && m_library && m_library->byId(id) != nullptr;
    m_applyButton->setEnabled(has);
    m_customizeButton->setEnabled(has);
}

void BalloonStyleDialog::onCardClicked(const QString &id)
{
    selectById(id);
}

void BalloonStyleDialog::onCardDoubleClicked(const QString &id)
{
    selectById(id);
    QDialog::accept();
}

void BalloonStyleDialog::onCustomizeClicked()
{
    if (m_selectedId.isEmpty()) {
        return;
    }
    m_customizeRequested = true;
    QDialog::accept();
}

const BalloonStyle *BalloonStyleDialog::selectedStyle() const
{
    if (!m_library || m_selectedId.isEmpty()) {
        return nullptr;
    }
    return m_library->byId(m_selectedId);
}

void BalloonStyleDialog::accept()
{
    if (m_selectedId.isEmpty()) {
        return;
    }
    QDialog::accept();
}

bool BalloonStyleDialog::eventFilter(QObject *obj, QEvent *ev)
{
    if (ev->type() == QEvent::MouseButtonPress) {
        const QString id = obj->property("styleId").toString();
        if (!id.isEmpty()) {
            onCardClicked(id);
            return true;
        }
    } else if (ev->type() == QEvent::MouseButtonDblClick) {
        const QString id = obj->property("styleId").toString();
        if (!id.isEmpty()) {
            onCardDoubleClicked(id);
            return true;
        }
    }
    return QDialog::eventFilter(obj, ev);
}
