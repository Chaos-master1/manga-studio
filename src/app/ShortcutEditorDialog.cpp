#include "ShortcutEditorDialog.h"

#include <QAbstractItemView>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

ShortcutEditorDialog::ShortcutEditorDialog(ShortcutManager *manager, const QString &storagePath, QWidget *parent)
    : QDialog(parent)
    , m_manager(manager)
    , m_working(manager ? *manager : ShortcutManager())
    , m_storagePath(storagePath)
{
    setObjectName(QStringLiteral("studioShortcutEditorDialog"));
    setWindowTitle(QStringLiteral("Keyboard Shortcuts"));
    resize(740, 520);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    auto *topRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setObjectName(QStringLiteral("shortcutSearchEdit"));
    m_searchEdit->setPlaceholderText(QStringLiteral("Search actions or descriptions..."));
    m_searchEdit->setClearButtonEnabled(true);
    auto *resetOneBtn = new QPushButton(QStringLiteral("Reset Selected"), this);
    auto *resetAllBtn = new QPushButton(QStringLiteral("Reset All Defaults"), this);
    topRow->addWidget(m_searchEdit, 1);
    topRow->addWidget(resetOneBtn);
    topRow->addWidget(resetAllBtn);
    root->addLayout(topRow);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("shortcutTable"));
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({ QStringLiteral("Action"), QStringLiteral("Description"), QStringLiteral("Shortcut") });
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    m_table->setColumnWidth(2, 180);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    root->addWidget(m_table, 1);

    auto *hint = new QLabel(QStringLiteral("Red rows indicate conflicting keybindings. Changes save to %1.").arg(m_storagePath), this);
    hint->setStyleSheet(QStringLiteral("color: #8f9ab0; font-size: 8pt;"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    root->addWidget(btns);

    populateTable();

    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString &q) {
        const QString needle = q.trimmed().toLower();
        for (int r = 0; r < m_table->rowCount(); ++r) {
            const QString a = m_table->item(r, 0) ? m_table->item(r, 0)->text().toLower() : QString();
            const QString d = m_table->item(r, 1) ? m_table->item(r, 1)->text().toLower() : QString();
            const bool match = needle.isEmpty() || a.contains(needle) || d.contains(needle);
            m_table->setRowHidden(r, !match);
        }
    });
    connect(resetOneBtn, &QPushButton::clicked, this, [this]() {
        const int r = m_table->currentRow();
        if (r < 0 || r >= static_cast<int>(ShortcutAction::Count)) return;
        const auto act = static_cast<ShortcutAction>(r);
        m_working.resetToDefault(act);
        if (auto *ed = qobject_cast<QKeySequenceEdit *>(m_table->cellWidget(r, 2))) {
            ed->setKeySequence(m_working.keyFor(act));
        }
        updateConflictHighlights();
    });
    connect(resetAllBtn, &QPushButton::clicked, this, [this]() {
        m_working.resetAllToDefaults();
        for (int r = 0; r < m_table->rowCount(); ++r) {
            if (auto *ed = qobject_cast<QKeySequenceEdit *>(m_table->cellWidget(r, 2))) {
                ed->setKeySequence(m_working.keyFor(static_cast<ShortcutAction>(r)));
            }
        }
        updateConflictHighlights();
    });
    connect(btns, &QDialogButtonBox::accepted, this, &ShortcutEditorDialog::applyChangesAndAccept);
    connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void ShortcutEditorDialog::populateTable()
{
    const int count = static_cast<int>(ShortcutAction::Count);
    m_table->setRowCount(count);
    for (int i = 0; i < count; ++i) {
        const auto act = static_cast<ShortcutAction>(i);
        auto *nameItem = new QTableWidgetItem(shortcutActionName(act));
        nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
        auto *descItem = new QTableWidgetItem(shortcutActionDescription(act));
        descItem->setFlags(descItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(i, 0, nameItem);
        m_table->setItem(i, 1, descItem);

        auto *ed = new QKeySequenceEdit(m_working.keyFor(act), m_table);
        connect(ed, &QKeySequenceEdit::keySequenceChanged, this, [this, act](const QKeySequence &seq) {
            m_working.setKeyFor(act, seq);
            updateConflictHighlights();
        });
        m_table->setCellWidget(i, 2, ed);
    }
    updateConflictHighlights();
}

void ShortcutEditorDialog::updateConflictHighlights()
{
    const int count = m_table->rowCount();
    for (int i = 0; i < count; ++i) {
        const auto act = static_cast<ShortcutAction>(i);
        const QKeySequence seq = m_working.keyFor(act);
        const bool conflict = !seq.isEmpty() && m_working.isConflicting(act, seq);
        const QColor bg = conflict ? QColor(140, 38, 42, 95) : QColor(Qt::transparent);
        for (int c = 0; c < 2; ++c) {
            if (QTableWidgetItem *it = m_table->item(i, c)) {
                it->setBackground(bg);
            }
        }
    }
}

void ShortcutEditorDialog::applyChangesAndAccept()
{
    if (m_manager) {
        *m_manager = m_working;
        if (!m_storagePath.isEmpty()) {
            m_manager->saveToFile(m_storagePath);
        }
    }
    accept();
}

int ShortcutEditorDialog::rowCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

void ShortcutEditorDialog::setSearchText(const QString &text)
{
    if (m_searchEdit) {
        m_searchEdit->setText(text);
    }
}
