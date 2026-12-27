#include "PanelTemplateDialog.h"

#include "PanelTemplatePreview.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
constexpr int kPreviewColumnsTarget = 4;
constexpr int kPreviewWidth = 140;
constexpr int kPreviewHeight = 210;
constexpr int kPreviewSpacing = 12;
}

PanelTemplateDialog::PanelTemplateDialog(PanelTemplateLibrary *library, QWidget *parent)
    : QDialog(parent)
    , m_library(library)
{
    setObjectName("PanelTemplateDialog");
    setWindowTitle(QStringLiteral("Apply panel template"));
    setMinimumSize(720, 540);
    resize(820, 620);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(12, 12, 12, 12);
    rootLayout->setSpacing(8);

    auto *filterRow = new QHBoxLayout();
    filterRow->setSpacing(8);
    auto *searchLabel = new QLabel(QStringLiteral("Search:"), this);
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(QStringLiteral("name, tag, or category"));
    m_searchEdit->setClearButtonEnabled(true);
    auto *categoryLabel = new QLabel(QStringLiteral("Category:"), this);
    m_categoryFilter = new QComboBox(this);
    m_categoryFilter->addItem(QStringLiteral("All categories"), QString());
    for (const QString &category : m_library->categories()) {
        m_categoryFilter->addItem(category, category);
    }

    filterRow->addWidget(searchLabel);
    filterRow->addWidget(m_searchEdit, 1);
    filterRow->addWidget(categoryLabel);
    filterRow->addWidget(m_categoryFilter);
    rootLayout->addLayout(filterRow);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_gridWidget = new QWidget(m_scrollArea);
    m_gridWidget->setObjectName("PanelTemplateGrid");
    m_gridLayout = new QGridLayout(m_gridWidget);
    m_gridLayout->setContentsMargins(8, 8, 8, 8);
    m_gridLayout->setHorizontalSpacing(kPreviewSpacing);
    m_gridLayout->setVerticalSpacing(kPreviewSpacing);
    m_gridLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_scrollArea->setWidget(m_gridWidget);
    rootLayout->addWidget(m_scrollArea, 1);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto *applyButton = buttonBox->addButton(QStringLiteral("Apply"), QDialogButtonBox::AcceptRole);
    applyButton->setObjectName(QStringLiteral("panelTemplateApplyBtn"));
    auto *customizeButton = buttonBox->addButton(QStringLiteral("Customize..."), QDialogButtonBox::ActionRole);
    customizeButton->setObjectName(QStringLiteral("panelTemplateCustomizeBtn"));
    applyButton->setEnabled(false);
    customizeButton->setEnabled(false);
    rootLayout->addWidget(buttonBox);

    connect(applyButton, &QPushButton::clicked, this, &PanelTemplateDialog::applyClicked);
    connect(customizeButton, &QPushButton::clicked, this, &PanelTemplateDialog::customizeClicked);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &PanelTemplateDialog::reject);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &PanelTemplateDialog::rebuildGrid);
    connect(m_categoryFilter, qOverload<int>(&QComboBox::currentIndexChanged),
        this, &PanelTemplateDialog::rebuildGrid);
    connect(m_library, &PanelTemplateLibrary::libraryChanged, this, &PanelTemplateDialog::refresh);

    QShortcut *enterShortcut = new QShortcut(QKeySequence(Qt::Key_Return), this);
    connect(enterShortcut, &QShortcut::activated, this, &PanelTemplateDialog::applyClicked);
    QShortcut *enterKeypad = new QShortcut(QKeySequence(Qt::Key_Enter), this);
    connect(enterKeypad, &QShortcut::activated, this, &PanelTemplateDialog::applyClicked);

    rebuildGrid();
}

void PanelTemplateDialog::refresh()
{
    {
        const QSignalBlocker block(m_categoryFilter);
        const QString currentText = m_categoryFilter->currentText();
        m_categoryFilter->clear();
        m_categoryFilter->addItem(QStringLiteral("All categories"), QString());
        for (const QString &category : m_library->categories()) {
            m_categoryFilter->addItem(category, category);
        }
        const int matchIndex = m_categoryFilter->findText(currentText);
        if (matchIndex >= 0) {
            m_categoryFilter->setCurrentIndex(matchIndex);
        }
    }
    rebuildGrid();
}

void PanelTemplateDialog::rebuildGrid()
{
    for (PanelTemplatePreview *preview : m_previews) {
        m_gridLayout->removeWidget(preview);
        preview->deleteLater();
    }
    m_previews.clear();

    if (m_library == nullptr) {
        return;
    }

    const QString search = m_searchEdit->text().trimmed().toLower();
    const QString categoryFilter = m_categoryFilter->currentData().toString();

    QList<PanelTemplate> filtered;
    for (const PanelTemplate &entry : m_library->all()) {
        if (!categoryFilter.isEmpty() && entry.category != categoryFilter) {
            continue;
        }
        if (!search.isEmpty()) {
            const bool inName = entry.name.toLower().contains(search);
            const bool inCategory = entry.category.toLower().contains(search);
            const bool inTag = std::any_of(entry.tags.begin(), entry.tags.end(),
                [&search](const QString &tag) { return tag.toLower().contains(search); });
            if (!inName && !inCategory && !inTag) {
                continue;
            }
        }
        filtered.append(entry);
    }

    int row = 0;
    int column = 0;
    for (const PanelTemplate &entry : filtered) {
        auto *preview = new PanelTemplatePreview(m_gridWidget);
        preview->setTemplate(entry, entry.id == m_selectedId);
        connect(preview, &PanelTemplatePreview::clicked, this, [this, entry]() {
            m_selectedId = entry.id;
            if (auto *ab = findChild<QPushButton *>(QStringLiteral("panelTemplateApplyBtn"))) ab->setEnabled(true);
            if (auto *cb = findChild<QPushButton *>(QStringLiteral("panelTemplateCustomizeBtn"))) cb->setEnabled(true);
            for (PanelTemplatePreview *other : m_previews) {
                other->setSelected(other->templateEntry().id == m_selectedId);
            }
        });
        connect(preview, &PanelTemplatePreview::doubleClicked, this, [this, entry]() {
            m_selectedId = entry.id;
            accept();
        });
        m_gridLayout->addWidget(preview, row, column);
        m_previews.append(preview);
        ++column;
        if (column >= kPreviewColumnsTarget) {
            column = 0;
            ++row;
        }
    }
}

PanelTemplatePreview *PanelTemplateDialog::previewForId(const QString &id) const
{
    for (PanelTemplatePreview *preview : m_previews) {
        if (preview->templateEntry().id == id) {
            return preview;
        }
    }
    return nullptr;
}

PanelTemplate PanelTemplateDialog::selectedTemplate() const
{
    if (m_library == nullptr) {
        return PanelTemplate{};
    }
    if (const PanelTemplate *entry = m_library->byId(m_selectedId); entry != nullptr) {
        return *entry;
    }
    return PanelTemplate{};
}

void PanelTemplateDialog::applyClicked()
{
    m_wantsCustomize = false;
    accept();
}

void PanelTemplateDialog::customizeClicked()
{
    m_wantsCustomize = true;
    accept();
}
