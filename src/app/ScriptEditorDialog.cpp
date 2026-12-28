#include "ScriptEditorDialog.h"

#include "StudioSession.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace
{

const QStringList kBalloonStyles = {
    QStringLiteral("Speech"),
    QStringLiteral("Shout"),
    QStringLiteral("Whisper"),
    QStringLiteral("Thought"),
    QStringLiteral("Caption"),
    QStringLiteral("Burst"),
    QStringLiteral("Cloud")
};

constexpr int kColPage = 0;
constexpr int kColPanel = 1;
constexpr int kColStyle = 2;
constexpr int kColVert = 3;
constexpr int kColDialogue = 4;
constexpr int kColChars = 5;

} // namespace

QString ScriptEditorDialog::exportChapterScriptText(const ProjectDocument &doc)
{
    QString out;
    out += QStringLiteral("# %1\n\n").arg(doc.title.isEmpty() ? QStringLiteral("Untitled Chapter") : doc.title);
    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        const PageNode &pg = doc.pages[pi];
        for (int ki = 0; ki < pg.panels.size(); ++ki) {
            const PanelNode &panel = pg.panels[ki];
            for (const SpeechBalloonNode &b : panel.balloons) {
                const QString style = b.styleName.isEmpty() ? QStringLiteral("Speech") : b.styleName;
                const QString orient = b.verticalText ? QStringLiteral("V") : QStringLiteral("H");
                out += QStringLiteral("[Page %1 / Panel %2 | %3 | %4]\n%5\n\n")
                    .arg(pi + 1).arg(ki + 1).arg(style, orient, b.text);
            }
        }
    }
    return out;
}

QJsonObject ScriptEditorDialog::exportChapterScriptJson(const ProjectDocument &doc)
{
    QJsonArray arr;
    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        const PageNode &pg = doc.pages[pi];
        for (int ki = 0; ki < pg.panels.size(); ++ki) {
            const PanelNode &panel = pg.panels[ki];
            for (int bi = 0; bi < panel.balloons.size(); ++bi) {
                const SpeechBalloonNode &b = panel.balloons[bi];
                arr.append(QJsonObject{
                    { QStringLiteral("id"), b.id },
                    { QStringLiteral("pageIndex"), pi },
                    { QStringLiteral("panelIndex"), ki },
                    { QStringLiteral("balloonIndex"), bi },
                    { QStringLiteral("styleName"), b.styleName },
                    { QStringLiteral("verticalText"), b.verticalText },
                    { QStringLiteral("text"), b.text }
                });
            }
        }
    }
    return QJsonObject{
        { QStringLiteral("title"), doc.title },
        { QStringLiteral("balloons"), arr }
    };
}

int ScriptEditorDialog::applyChapterScriptJson(StudioSession &session, const QJsonObject &scriptJson)
{
    const QJsonArray arr = scriptJson.value(QStringLiteral("balloons")).toArray();
    if (arr.isEmpty()) {
        return 0;
    }
    QList<StudioSession::ScriptBalloonEdit> edits;
    edits.reserve(arr.size());
    for (const QJsonValue &v : arr) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        StudioSession::ScriptBalloonEdit e;
        e.balloonId = o.value(QStringLiteral("id")).toString();
        e.pageIndex = o.value(QStringLiteral("pageIndex")).toInt(-1);
        e.panelIndex = o.value(QStringLiteral("panelIndex")).toInt(-1);
        e.balloonIndex = o.value(QStringLiteral("balloonIndex")).toInt(-1);
        e.text = o.value(QStringLiteral("text")).toString();
        if (o.contains(QStringLiteral("styleName"))) {
            e.styleName = o.value(QStringLiteral("styleName")).toString();
            e.updateStyle = true;
        }
        if (o.contains(QStringLiteral("verticalText"))) {
            e.verticalText = o.value(QStringLiteral("verticalText")).toBool();
            e.updateVertical = true;
        }
        edits.append(e);
    }
    return session.applyChapterScriptEdits(edits);
}

ScriptEditorDialog::ScriptEditorDialog(StudioSession *session, QWidget *parent)
    : QDialog(parent)
    , m_session(session)
{
    setObjectName(QStringLiteral("studioScriptEditorDialog"));
    setWindowTitle(QStringLiteral("Chapter Script & Lettering Editor"));
    resize(980, 640);
    setStyleSheet(QStringLiteral(
        "QDialog { background: #14171f; color: #e6eaf2; }"
        "QLabel { color: #d8dee9; }"
        "QLineEdit, QComboBox { background: #1b202b; color: #e6eaf2; border: 1px solid #353c4d; border-radius: 4px; padding: 4px 8px; }"
        "QTableWidget { background: #10131a; color: #f1f5f9; gridline-color: #252b3a; border: 1px solid #2b3242; border-radius: 4px; }"
        "QHeaderView::section { background: #1b202b; color: #c7d0df; padding: 5px; border: 1px solid #2b3242; font-weight: 600; }"
        "QPushButton { background: #252b38; color: #e6eaf2; border: 1px solid #3d465c; border-radius: 4px; padding: 6px 12px; }"
        "QPushButton:hover { background: #30384a; }"
        "QPushButton:pressed { background: #dc3d34; border-color: #dc3d34; }"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    auto *topRow = new QHBoxLayout();
    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setObjectName(QStringLiteral("scriptFilterEdit"));
    m_filterEdit->setPlaceholderText(QStringLiteral("Filter dialogue text..."));
    connect(m_filterEdit, &QLineEdit::textChanged, this, [this](const QString &) { applyFilters(); });
    topRow->addWidget(m_filterEdit, 2);

    m_styleFilterCombo = new QComboBox(this);
    m_styleFilterCombo->setObjectName(QStringLiteral("scriptStyleFilterCombo"));
    m_styleFilterCombo->addItem(QStringLiteral("All Styles"));
    for (const QString &s : kBalloonStyles) {
        m_styleFilterCombo->addItem(s);
    }
    connect(m_styleFilterCombo, &QComboBox::currentTextChanged, this, [this](const QString &) { applyFilters(); });
    topRow->addWidget(m_styleFilterCombo, 0);

    m_statsLabel = new QLabel(QStringLiteral("0 balloons · 0 chars · 0 vertical"), this);
    m_statsLabel->setObjectName(QStringLiteral("scriptStatsLabel"));
    m_statsLabel->setStyleSheet(QStringLiteral("color: #9ca6b8; font-weight: 600; padding-left: 8px;"));
    topRow->addWidget(m_statsLabel, 1);
    root->addLayout(topRow);

    m_table = new QTableWidget(0, 6, this);
    m_table->setObjectName(QStringLiteral("scriptTable"));
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("Page"),
        QStringLiteral("Panel"),
        QStringLiteral("Style"),
        QStringLiteral("Vert"),
        QStringLiteral("Dialogue"),
        QStringLiteral("Chars")
    });
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setSectionResizeMode(kColPage, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(kColPanel, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(kColStyle, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(kColVert, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(kColDialogue, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(kColChars, QHeaderView::ResizeToContents);
    root->addWidget(m_table, 1);

    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_populating || !m_session || !item) return;
        const int row = item->row();
        QTableWidgetItem *pageItem = m_table->item(row, kColPage);
        if (!pageItem) return;

        StudioSession::ScriptBalloonEdit edit;
        edit.balloonId = pageItem->data(Qt::UserRole + 3).toString();
        edit.pageIndex = pageItem->data(Qt::UserRole).toInt();
        edit.panelIndex = pageItem->data(Qt::UserRole + 1).toInt();
        edit.balloonIndex = pageItem->data(Qt::UserRole + 2).toInt();

        QTableWidgetItem *dlgItem = m_table->item(row, kColDialogue);
        edit.text = dlgItem ? dlgItem->text() : QString();
        if (item->column() == kColVert) {
            edit.updateVertical = true;
            edit.verticalText = (item->checkState() == Qt::Checked);
        } else if (item->column() != kColDialogue) {
            return;
        }
        m_session->applyChapterScriptEdits({ edit });
        if (item->column() == kColDialogue) {
            QSignalBlocker blk(m_table);
            if (QTableWidgetItem *cItem = m_table->item(row, kColChars)) {
                cItem->setText(QString::number(edit.text.size()));
            }
        }
        updateStatsLabel();
        applyFilters();
    });

    auto *btnRow = new QHBoxLayout();
    auto *jumpBtn = new QPushButton(QStringLiteral("Jump to Canvas"), this);
    auto *allVertBtn = new QPushButton(QStringLiteral("All Vertical (Active Page)"), this);
    auto *allHorizBtn = new QPushButton(QStringLiteral("All Horizontal (Active Page)"), this);
    auto *exportBtn = new QPushButton(QStringLiteral("Export Script (.txt/.json)..."), this);
    auto *importBtn = new QPushButton(QStringLiteral("Import Script (.json)..."), this);
    auto *closeBtn = new QPushButton(QStringLiteral("Close"), this);

    connect(jumpBtn, &QPushButton::clicked, this, &ScriptEditorDialog::handleJumpToCanvas);
    connect(allVertBtn, &QPushButton::clicked, this, [this]() { setActivePageVertical(true); });
    connect(allHorizBtn, &QPushButton::clicked, this, [this]() { setActivePageVertical(false); });
    connect(exportBtn, &QPushButton::clicked, this, &ScriptEditorDialog::handleExportScript);
    connect(importBtn, &QPushButton::clicked, this, &ScriptEditorDialog::handleImportScript);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    btnRow->addWidget(jumpBtn);
    btnRow->addWidget(allVertBtn);
    btnRow->addWidget(allHorizBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(exportBtn);
    btnRow->addWidget(importBtn);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);

    rebuildTable();
}

void ScriptEditorDialog::rebuildTable()
{
    if (!m_table) return;
    m_populating = true;
    m_table->setRowCount(0);
    if (!m_session) {
        m_populating = false;
        updateStatsLabel();
        return;
    }

    const ProjectDocument &doc = m_session->document();
    int row = 0;
    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        const PageNode &pg = doc.pages[pi];
        for (int ki = 0; ki < pg.panels.size(); ++ki) {
            const PanelNode &panel = pg.panels[ki];
            for (int bi = 0; bi < panel.balloons.size(); ++bi) {
                const SpeechBalloonNode &b = panel.balloons[bi];
                m_table->insertRow(row);

                auto *pageItem = new QTableWidgetItem(QString::number(pi + 1));
                pageItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                pageItem->setData(Qt::UserRole, pi);
                pageItem->setData(Qt::UserRole + 1, ki);
                pageItem->setData(Qt::UserRole + 2, bi);
                pageItem->setData(Qt::UserRole + 3, b.id);
                m_table->setItem(row, kColPage, pageItem);

                auto *panelItem = new QTableWidgetItem(QString::number(ki + 1));
                panelItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                m_table->setItem(row, kColPanel, panelItem);

                auto *styleCombo = new QComboBox(m_table);
                for (const QString &s : kBalloonStyles) {
                    styleCombo->addItem(s);
                }
                const QString curStyle = b.styleName.isEmpty() ? QStringLiteral("Speech") : b.styleName;
                if (styleCombo->findText(curStyle) < 0) {
                    styleCombo->addItem(curStyle);
                }
                styleCombo->setCurrentText(curStyle);
                const QString bid = b.id;
                connect(styleCombo, &QComboBox::currentTextChanged, this, [this, bid, pi, ki, bi](const QString &newStyle) {
                    if (m_populating || !m_session) return;
                    StudioSession::ScriptBalloonEdit edit;
                    edit.balloonId = bid;
                    edit.pageIndex = pi;
                    edit.panelIndex = ki;
                    edit.balloonIndex = bi;
                    edit.styleName = newStyle;
                    edit.updateStyle = true;
                    const PageNode *curPg = (pi >= 0 && pi < m_session->document().pages.size())
                        ? &m_session->document().pages[pi] : nullptr;
                    if (curPg && ki >= 0 && ki < curPg->panels.size()
                        && bi >= 0 && bi < curPg->panels[ki].balloons.size()) {
                        edit.text = curPg->panels[ki].balloons[bi].text;
                    }
                    m_session->applyChapterScriptEdits({ edit });
                    applyFilters();
                });
                m_table->setCellWidget(row, kColStyle, styleCombo);

                auto *vertItem = new QTableWidgetItem();
                vertItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                vertItem->setCheckState(b.verticalText ? Qt::Checked : Qt::Unchecked);
                m_table->setItem(row, kColVert, vertItem);

                auto *dlgItem = new QTableWidgetItem(b.text);
                dlgItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
                m_table->setItem(row, kColDialogue, dlgItem);

                auto *charsItem = new QTableWidgetItem(QString::number(b.text.size()));
                charsItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                charsItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                m_table->setItem(row, kColChars, charsItem);

                ++row;
            }
        }
    }
    m_populating = false;
    updateStatsLabel();
    applyFilters();
}

void ScriptEditorDialog::applyFilters()
{
    if (!m_table) return;
    const QString needle = m_filterEdit ? m_filterEdit->text().trimmed() : QString();
    const QString styleFilter = m_styleFilterCombo ? m_styleFilterCombo->currentText() : QStringLiteral("All Styles");
    const bool filterByStyle = (styleFilter != QLatin1String("All Styles"));

    for (int r = 0; r < m_table->rowCount(); ++r) {
        const QTableWidgetItem *dlgItem = m_table->item(r, kColDialogue);
        const QString text = dlgItem ? dlgItem->text() : QString();
        bool matchText = needle.isEmpty() || text.contains(needle, Qt::CaseInsensitive);
        bool matchStyle = true;
        if (filterByStyle) {
            auto *cb = qobject_cast<QComboBox *>(m_table->cellWidget(r, kColStyle));
            matchStyle = (cb != nullptr && cb->currentText().compare(styleFilter, Qt::CaseInsensitive) == 0);
        }
        m_table->setRowHidden(r, !(matchText && matchStyle));
    }
}

void ScriptEditorDialog::updateStatsLabel()
{
    if (!m_statsLabel || !m_table) return;
    int balloons = m_table->rowCount();
    int chars = 0;
    int vertical = 0;
    for (int r = 0; r < balloons; ++r) {
        if (const QTableWidgetItem *dlg = m_table->item(r, kColDialogue)) {
            chars += dlg->text().size();
        }
        if (const QTableWidgetItem *vi = m_table->item(r, kColVert)) {
            if (vi->checkState() == Qt::Checked) ++vertical;
        }
    }
    m_statsLabel->setText(QStringLiteral("%1 balloons · %2 chars · %3 vertical")
        .arg(balloons).arg(chars).arg(vertical));
}

int ScriptEditorDialog::totalRowCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

int ScriptEditorDialog::visibleRowCount() const
{
    if (!m_table) return 0;
    int count = 0;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (!m_table->isRowHidden(r)) ++count;
    }
    return count;
}

void ScriptEditorDialog::setFilterText(const QString &text)
{
    if (m_filterEdit) {
        m_filterEdit->setText(text);
    }
    applyFilters();
}

void ScriptEditorDialog::setActivePageVertical(bool vertical)
{
    if (!m_session) return;
    const int activePi = m_session->activePageIndex();
    const PageNode *pg = m_session->activePage();
    if (!pg) return;

    QList<StudioSession::ScriptBalloonEdit> edits;
    for (int ki = 0; ki < pg->panels.size(); ++ki) {
        const PanelNode &panel = pg->panels[ki];
        for (int bi = 0; bi < panel.balloons.size(); ++bi) {
            const SpeechBalloonNode &b = panel.balloons[bi];
            StudioSession::ScriptBalloonEdit e;
            e.balloonId = b.id;
            e.pageIndex = activePi;
            e.panelIndex = ki;
            e.balloonIndex = bi;
            e.text = b.text;
            e.updateVertical = true;
            e.verticalText = vertical;
            edits.append(e);
        }
    }
    if (!edits.isEmpty()) {
        m_session->applyChapterScriptEdits(edits);
        rebuildTable();
    }
}

void ScriptEditorDialog::handleJumpToCanvas()
{
    if (!m_session || !m_table) return;
    const int row = m_table->currentRow();
    if (row < 0) return;
    QTableWidgetItem *pageItem = m_table->item(row, kColPage);
    if (!pageItem) return;
    const int pi = pageItem->data(Qt::UserRole).toInt();
    const int ki = pageItem->data(Qt::UserRole + 1).toInt();
    const int bi = pageItem->data(Qt::UserRole + 2).toInt();
    m_session->selectPage(pi);
    m_session->selectBalloon(ki, bi);
    accept();
}

void ScriptEditorDialog::handleExportScript()
{
    if (!m_session) return;
    const QString path = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Export Chapter Script"),
        QStringLiteral("chapter_script.txt"),
        QStringLiteral("Text Script (*.txt);;JSON Script (*.json)"));
    if (path.isEmpty()) return;

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("Export Script"), f.errorString());
        return;
    }
    if (path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        f.write(QJsonDocument(exportChapterScriptJson(m_session->document())).toJson(QJsonDocument::Indented));
    } else {
        f.write(exportChapterScriptText(m_session->document()).toUtf8());
    }
    if (!f.commit()) {
        QMessageBox::warning(this, QStringLiteral("Export Script"), f.errorString());
    }
}

void ScriptEditorDialog::handleImportScript()
{
    if (!m_session) return;
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Import Chapter Script JSON"),
        QString(),
        QStringLiteral("JSON Script (*.json)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("Import Script"), f.errorString());
        return;
    }
    const QJsonDocument jd = QJsonDocument::fromJson(f.readAll());
    if (!jd.isObject()) {
        QMessageBox::warning(this, QStringLiteral("Import Script"), QStringLiteral("Invalid script JSON file."));
        return;
    }
    applyChapterScriptJson(*m_session, jd.object());
    rebuildTable();
}
