#include "CommandPaletteDialog.h"

#include <QAction>
#include <QEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QVBoxLayout>
#include <algorithm>

namespace
{

QString cleanMenuTitle(const QString &raw)
{
    QString s = raw;
    s.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    s.remove(QLatin1Char('&'));
    s.replace(QStringLiteral("\x01"), QStringLiteral("&"));
    return s.trimmed();
}

} // namespace

CommandPaletteDialog::CommandPaletteDialog(QMainWindow *mainWindow, QWidget *parent)
    : QDialog(parent ? parent : mainWindow)
{
    setObjectName(QStringLiteral("studioCommandPalette"));
    setWindowTitle(QStringLiteral("Command Palette"));
    setModal(true);
    resize(560, 420);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setObjectName(QStringLiteral("commandPaletteFilterEdit"));
    m_filterEdit->setPlaceholderText(QStringLiteral("Type a command (e.g. Character Forge, Slant-Split, PDF, Symmetry)..."));
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->installEventFilter(this);
    root->addWidget(m_filterEdit);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("commandPaletteList"));
    m_list->setAlternatingRowColors(false);
    m_list->setUniformItemSizes(true);
    root->addWidget(m_list, 1);

    auto *hint = new QLabel(QStringLiteral("Enter: Run  ·  Up/Down: Navigate  ·  Esc: Close"), this);
    hint->setStyleSheet(QStringLiteral("color: #8f9ab0; font-size: 8pt;"));
    root->addWidget(hint);

    indexMenus(mainWindow);
    rebuildList(QString());

    connect(m_filterEdit, &QLineEdit::textChanged, this, &CommandPaletteDialog::rebuildList);
    connect(m_list, &QListWidget::itemActivated, this, [this]() { acceptCurrent(); });
    m_filterEdit->setFocus();
}

int CommandPaletteDialog::fuzzyScore(const QString &query, const QString &candidate)
{
    const QString q = query.trimmed().toLower();
    if (q.isEmpty()) {
        return 1;
    }
    const QString c = candidate.toLower();
    if (c.isEmpty()) {
        return -1;
    }

    int bonus = 0;
    if (c.startsWith(q)) {
        bonus += 200;
    } else if (c.contains(QStringLiteral(" ") + q) || c.contains(QStringLiteral("> ") + q)) {
        bonus += 120;
    } else if (c.contains(q)) {
        bonus += 80;
    }

    int qi = 0;
    int score = bonus;
    int lastMatch = -2;
    for (int ci = 0; ci < c.size() && qi < q.size(); ++ci) {
        if (c[ci] == q[qi]) {
            score += 10;
            if (ci == 0 || c[ci - 1] == QLatin1Char(' ') || c[ci - 1] == QLatin1Char('>')
                || c[ci - 1] == QLatin1Char('-') || c[ci - 1] == QLatin1Char('/')) {
                score += 40;
            }
            if (ci == lastMatch + 1) {
                score += 25;
            }
            lastMatch = ci;
            ++qi;
        }
    }
    if (qi < q.size()) {
        return -1;
    }
    // Slight preference for tighter matches
    score -= std::min(40, static_cast<int>(c.size() - q.size()) / 2);
    return score;
}

void CommandPaletteDialog::indexMenus(QMainWindow *mainWindow)
{
    m_entries.clear();
    if (!mainWindow || !mainWindow->menuBar()) {
        return;
    }

    std::function<void(const QString &, QMenu *)> walk = [&](const QString &prefix, QMenu *menu) {
        if (!menu) return;
        for (QAction *act : menu->actions()) {
            if (!act || act->isSeparator() || !act->isVisible()) {
                continue;
            }
            if (QMenu *sub = act->menu()) {
                const QString nextPrefix = prefix.isEmpty()
                    ? cleanMenuTitle(act->text())
                    : (prefix + QStringLiteral(" > ") + cleanMenuTitle(act->text()));
                walk(nextPrefix, sub);
            } else {
                const QString lbl = cleanMenuTitle(act->text());
                if (lbl.isEmpty()) continue;
                Entry e;
                e.categoryPath = prefix;
                e.label = lbl;
                e.shortcutText = act->shortcut().toString(QKeySequence::NativeText);
                e.searchKey = prefix + QStringLiteral(" > ") + lbl;
                e.action = act;
                m_entries.append(e);
            }
        }
    };

    for (QAction *topAct : mainWindow->menuBar()->actions()) {
        if (!topAct || !topAct->menu()) continue;
        walk(cleanMenuTitle(topAct->text()), topAct->menu());
    }
}

void CommandPaletteDialog::rebuildList(const QString &query)
{
    struct Ranked
    {
        int score = 0;
        int entryIdx = 0;
    };
    QList<Ranked> ranked;
    ranked.reserve(m_entries.size());
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry &e = m_entries[i];
        if (!e.action) continue;
        // Prefer matching label directly, then full path
        const int sLabel = fuzzyScore(query, e.label);
        const int sPath = fuzzyScore(query, e.searchKey);
        const int best = (sLabel >= 0) ? (sLabel + 50) : sPath;
        if (best >= 0) {
            ranked.append(Ranked{ best, i });
        }
    }
    std::stable_sort(ranked.begin(), ranked.end(), [&](const Ranked &a, const Ranked &b) {
        if (a.score != b.score) return a.score > b.score;
        return m_entries[a.entryIdx].searchKey.compare(m_entries[b.entryIdx].searchKey, Qt::CaseInsensitive) < 0;
    });

    m_list->clear();
    const int limit = std::min(static_cast<int>(ranked.size()), 120);
    for (int i = 0; i < limit; ++i) {
        const Entry &e = m_entries[ranked[i].entryIdx];
        QString txt = e.categoryPath.isEmpty()
            ? e.label
            : QStringLiteral("%1  —  %2").arg(e.label, e.categoryPath);
        if (!e.shortcutText.isEmpty()) {
            txt += QStringLiteral("   [%1]").arg(e.shortcutText);
        }
        auto *item = new QListWidgetItem(txt, m_list);
        item->setData(Qt::UserRole, ranked[i].entryIdx);
        if (!e.action->isEnabled()) {
            item->setForeground(QColor(QStringLiteral("#647084")));
        }
    }
    if (m_list->count() > 0) {
        m_list->setCurrentRow(0);
    }
}

void CommandPaletteDialog::acceptCurrent()
{
    QListWidgetItem *item = m_list->currentItem();
    if (!item) return;
    const int idx = item->data(Qt::UserRole).toInt();
    if (idx < 0 || idx >= m_entries.size()) return;
    QAction *act = m_entries[idx].action;
    if (!act || !act->isEnabled()) return;
    m_chosenAction = act;
    accept();
}

bool CommandPaletteDialog::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_filterEdit && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Down && m_list->count() > 0) {
            m_list->setCurrentRow(std::min(m_list->count() - 1, m_list->currentRow() + 1));
            return true;
        }
        if (ke->key() == Qt::Key_Up && m_list->count() > 0) {
            m_list->setCurrentRow(std::max(0, m_list->currentRow() - 1));
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            acceptCurrent();
            return true;
        }
    }
    return QDialog::eventFilter(obj, event);
}

int CommandPaletteDialog::indexedActionCount() const
{
    return static_cast<int>(m_entries.size());
}

void CommandPaletteDialog::setFilterText(const QString &text)
{
    m_filterEdit->setText(text);
}

QString CommandPaletteDialog::topMatchText() const
{
    return m_list->count() > 0 ? m_list->item(0)->text() : QString();
}

QAction *CommandPaletteDialog::selectedAction() const
{
    return m_chosenAction.data();
}
