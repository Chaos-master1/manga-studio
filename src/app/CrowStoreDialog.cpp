#include "CrowStoreDialog.h"

#include "io/CrowPackManager.h"
#include "../render3d/WicImageCodec.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMessageBox>
#include <QMetaObject>
#include <QPixmap>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>
#include <thread>

namespace
{

const QStringList kStoreCategories = {
    QStringLiteral("all"),
    QStringLiteral("template"),
    QStringLiteral("tone"),
    QStringLiteral("balloon"),
    QStringLiteral("sfx"),
    QStringLiteral("brush"),
    QStringLiteral("stylepack"),
    QStringLiteral("pose"),
    QStringLiteral("prop"),
    QStringLiteral("avatar"),
    QStringLiteral("stageset")
};

} // namespace

CrowStoreDialog::CrowStoreDialog(QWidget *parent, bool autoFetch)
    : QDialog(parent)
    , m_asyncState(std::make_shared<AsyncState>())
{
    setObjectName(QStringLiteral("studioCrowStoreDialog"));
    setWindowTitle(QStringLiteral("Crow Asset Store — Share & Install Signed .crowpack Bundles"));
    resize(1180, 760);
    setStyleSheet(QStringLiteral(
        "QDialog { background: #0f1219; color: #eef1f7; }"
        "QLabel { color: #d8dee9; }"
        "QLineEdit, QTextEdit, QComboBox { background: #181e2b; color: #eef1f7; border: 1px solid #2d364c; border-radius: 4px; padding: 5px 8px; }"
        "QListWidget { background: #141924; color: #eef1f7; border: 1px solid #2a3245; border-radius: 6px; padding: 4px; }"
        "QListWidget::item { padding: 8px; border-radius: 5px; margin: 2px 0; }"
        "QListWidget::item:selected { background: #263148; border: 1px solid #dc3d34; }"
        "QPushButton { background: #222938; color: #eef1f7; border: 1px solid #39445e; border-radius: 5px; padding: 6px 12px; font-weight: 600; }"
        "QPushButton:hover { background: #2c3549; }"
        "QPushButton#storeInstallBtn, QPushButton#storePublishPackBtn { background: #dc3d34; border-color: #dc3d34; color: #fff; }"
        "QPushButton:disabled { opacity: 0.5; color: #7c8599; }"
        "QTabWidget::pane { border: 1px solid #2a3245; border-radius: 6px; background: #121620; }"
        "QTabBar::tab { background: #181d29; color: #9ca6b8; padding: 8px 18px; border-top-left-radius: 6px; border-top-right-radius: 6px; margin-right: 4px; font-weight: 600; }"
        "QTabBar::tab:selected { background: #252c3e; color: #ffffff; border-bottom: 2px solid #dc3d34; }"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(10);

    // Header bar
    auto *hdr = new QHBoxLayout();
    auto *brandLbl = new QLabel(QStringLiteral("CROW ASSET STORE"), this);
    brandLbl->setStyleSheet(QStringLiteral("font-size: 13pt; font-weight: 800; letter-spacing: 1px; color: #f8fafc;"));
    hdr->addWidget(brandLbl);
    hdr->addSpacing(12);

    hdr->addWidget(new QLabel(QStringLiteral("Registry:"), this));
    m_urlEdit = new QLineEdit(CrowStoreClient::defaultStoreBaseUrl(), this);
    m_urlEdit->setObjectName(QStringLiteral("storeUrlEdit"));
    m_urlEdit->setMinimumWidth(240);
    hdr->addWidget(m_urlEdit, 1);

    auto *refreshBtn = new QPushButton(QStringLiteral("Refresh"), this);
    connect(refreshBtn, &QPushButton::clicked, this, &CrowStoreDialog::refreshCatalogAsync);
    hdr->addWidget(refreshBtn);

    m_authLabel = new QLabel(QStringLiteral("Guest"), this);
    m_authLabel->setStyleSheet(QStringLiteral("color: #9ca6b8; padding: 0 6px;"));
    hdr->addWidget(m_authLabel);

    m_authBtn = new QPushButton(QStringLiteral("Sign In / Register"), this);
    m_authBtn->setObjectName(QStringLiteral("storeAuthBtn"));
    connect(m_authBtn, &QPushButton::clicked, this, &CrowStoreDialog::handleAuthClicked);
    hdr->addWidget(m_authBtn);
    root->addLayout(hdr);

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("storeTabs"));
    buildBrowseTab();
    buildPublishTab();
    buildInstalledTab();
    root->addWidget(m_tabs, 1);

    auto *foot = new QHBoxLayout();
    m_statusLabel = new QLabel(QStringLiteral("Ready. Start local store with: python store/server.py"), this);
    m_statusLabel->setObjectName(QStringLiteral("storeStatusLabel"));
    m_statusLabel->setStyleSheet(QStringLiteral("color: #9ca6b8; font-size: 8.5pt;"));
    foot->addWidget(m_statusLabel, 1);

    auto *closeBtn = new QPushButton(QStringLiteral("Close"), this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    foot->addWidget(closeBtn);
    root->addLayout(foot);

    refreshInstalledList();
    if (autoFetch) {
        refreshCatalogAsync();
    }
}

CrowStoreDialog::~CrowStoreDialog()
{
    std::lock_guard<std::mutex> lk(m_asyncState->mutex);
    m_asyncState->destroyed = true;
}

void CrowStoreDialog::buildBrowseTab()
{
    auto *tab = new QWidget(this);
    auto *lay = new QVBoxLayout(tab);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);

    auto *filterRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(tab);
    m_searchEdit->setObjectName(QStringLiteral("storeSearchEdit"));
    m_searchEdit->setPlaceholderText(QStringLiteral("Search avatars, screentones, brushes, poses, templates..."));
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &CrowStoreDialog::refreshCatalogAsync);
    filterRow->addWidget(m_searchEdit, 2);

    m_catCombo = new QComboBox(tab);
    for (const QString &c : kStoreCategories) {
        m_catCombo->addItem(c == QLatin1String("all") ? QStringLiteral("All Categories") : c, c);
    }
    connect(m_catCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refreshCatalogAsync(); });
    filterRow->addWidget(m_catCombo);

    m_sortCombo = new QComboBox(tab);
    m_sortCombo->addItem(QStringLiteral("Trending"), QStringLiteral("trending"));
    m_sortCombo->addItem(QStringLiteral("Newest"), QStringLiteral("newest"));
    m_sortCombo->addItem(QStringLiteral("Most Downloaded"), QStringLiteral("downloads"));
    m_sortCombo->addItem(QStringLiteral("Top Rated"), QStringLiteral("rating"));
    connect(m_sortCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refreshCatalogAsync(); });
    filterRow->addWidget(m_sortCombo);

    m_cleanOnlyCheck = new QCheckBox(QStringLiteral("Clean-Room Only"), tab);
    connect(m_cleanOnlyCheck, &QCheckBox::toggled, this, [this](bool) { refreshCatalogAsync(); });
    filterRow->addWidget(m_cleanOnlyCheck);

    auto *searchBtn = new QPushButton(QStringLiteral("Search"), tab);
    connect(searchBtn, &QPushButton::clicked, this, &CrowStoreDialog::refreshCatalogAsync);
    filterRow->addWidget(searchBtn);
    lay->addLayout(filterRow);

    auto *splitter = new QSplitter(Qt::Horizontal, tab);
    m_catalogList = new QListWidget(splitter);
    m_catalogList->setObjectName(QStringLiteral("storeCatalogList"));
    m_catalogList->setIconSize(QSize(112, 70));
    connect(m_catalogList, &QListWidget::currentRowChanged, this, &CrowStoreDialog::updateDetailPanel);
    splitter->addWidget(m_catalogList);

    auto *detail = new QWidget(splitter);
    detail->setMinimumWidth(340);
    auto *dLay = new QVBoxLayout(detail);
    dLay->setContentsMargins(10, 4, 4, 4);
    dLay->setSpacing(8);

    m_detailThumb = new QLabel(detail);
    m_detailThumb->setFixedHeight(200);
    m_detailThumb->setAlignment(Qt::AlignCenter);
    m_detailThumb->setStyleSheet(QStringLiteral("background: #0b0e14; border: 1px solid #2a3245; border-radius: 6px; color: #7c8599;"));
    m_detailThumb->setText(QStringLiteral("Select a pack to inspect"));
    dLay->addWidget(m_detailThumb);

    m_detailTitle = new QLabel(QStringLiteral("—"), detail);
    m_detailTitle->setStyleSheet(QStringLiteral("font-size: 13pt; font-weight: 800; color: #ffffff;"));
    m_detailTitle->setWordWrap(true);
    dLay->addWidget(m_detailTitle);

    m_detailMeta = new QLabel(QStringLiteral(""), detail);
    m_detailMeta->setStyleSheet(QStringLiteral("color: #9ca6b8; font-size: 9pt;"));
    m_detailMeta->setWordWrap(true);
    dLay->addWidget(m_detailMeta);

    m_detailDesc = new QLabel(QStringLiteral(""), detail);
    m_detailDesc->setWordWrap(true);
    m_detailDesc->setStyleSheet(QStringLiteral("color: #dbe2f0; font-size: 9.5pt;"));
    dLay->addWidget(m_detailDesc);

    m_detailSha = new QLabel(QStringLiteral(""), detail);
    m_detailSha->setWordWrap(true);
    m_detailSha->setStyleSheet(QStringLiteral("font-family: Consolas, monospace; font-size: 7.5pt; color: #93c5fd;"));
    dLay->addWidget(m_detailSha);

    dLay->addStretch(1);

    auto *actRow = new QHBoxLayout();
    m_installBtn = new QPushButton(QStringLiteral("Download & Install (1-Click)"), detail);
    m_installBtn->setObjectName(QStringLiteral("storeInstallBtn"));
    m_installBtn->setEnabled(false);
    connect(m_installBtn, &QPushButton::clicked, this, &CrowStoreDialog::handleDownloadInstallClicked);
    actRow->addWidget(m_installBtn, 1);

    m_reviewBtn = new QPushButton(QStringLiteral("Rate / Review"), detail);
    m_reviewBtn->setEnabled(false);
    connect(m_reviewBtn, &QPushButton::clicked, this, &CrowStoreDialog::handleQuickReviewClicked);
    actRow->addWidget(m_reviewBtn);
    dLay->addLayout(actRow);

    splitter->addWidget(detail);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    lay->addWidget(splitter, 1);

    m_tabs->addTab(tab, QStringLiteral("Browse Store"));
}

void CrowStoreDialog::buildPublishTab()
{
    auto *tab = new QWidget(this);
    auto *lay = new QVBoxLayout(tab);
    lay->setContentsMargins(14, 12, 14, 12);
    lay->setSpacing(10);

    auto *form = new QFormLayout();
    m_pubIdEdit = new QLineEdit(QStringLiteral("my-custom-pack"), tab);
    m_pubNameEdit = new QLineEdit(QStringLiteral("My Custom Manga Pack"), tab);
    m_pubAuthorEdit = new QLineEdit(QStringLiteral("Crow Creator"), tab);
    m_pubVersionEdit = new QLineEdit(QStringLiteral("1.0.0"), tab);
    m_pubCatCombo = new QComboBox(tab);
    for (const QString &c : kStoreCategories) {
        if (c != QLatin1String("all")) m_pubCatCombo->addItem(c);
    }
    m_pubLicenseCombo = new QComboBox(tab);
    m_pubLicenseCombo->addItems({ QStringLiteral("CC0"), QStringLiteral("CC-BY-4.0"), QStringLiteral("Crow-Free"), QStringLiteral("Commercial") });
    m_pubProvCombo = new QComboBox(tab);
    m_pubProvCombo->addItems({ QStringLiteral("clean-room"), QStringLiteral("ai-assisted") });
    m_pubTagsEdit = new QLineEdit(QStringLiteral("manga,custom"), tab);
    m_pubDescEdit = new QTextEdit(tab);
    m_pubDescEdit->setMaximumHeight(80);
    m_pubDescEdit->setPlainText(QStringLiteral("Signed .crowpack asset bundle built inside Crow Studio."));

    form->addRow(QStringLiteral("Pack ID (slug):"), m_pubIdEdit);
    form->addRow(QStringLiteral("Display Name:"), m_pubNameEdit);
    form->addRow(QStringLiteral("Author:"), m_pubAuthorEdit);
    form->addRow(QStringLiteral("Version:"), m_pubVersionEdit);
    form->addRow(QStringLiteral("Category:"), m_pubCatCombo);
    form->addRow(QStringLiteral("License:"), m_pubLicenseCombo);
    form->addRow(QStringLiteral("Provenance:"), m_pubProvCombo);
    form->addRow(QStringLiteral("Tags:"), m_pubTagsEdit);
    form->addRow(QStringLiteral("Description:"), m_pubDescEdit);
    lay->addLayout(form);

    auto *filesHdr = new QHBoxLayout();
    filesHdr->addWidget(new QLabel(QStringLiteral("Bundled Asset Files (.vrm, .glb, .vrma, .myb, .png, .json):"), tab), 1);
    auto *addFilesBtn = new QPushButton(QStringLiteral("+ Add Asset Files..."), tab);
    connect(addFilesBtn, &QPushButton::clicked, this, &CrowStoreDialog::handleAddPublishFiles);
    auto *clearFilesBtn = new QPushButton(QStringLiteral("Clear"), tab);
    filesHdr->addWidget(addFilesBtn);
    filesHdr->addWidget(clearFilesBtn);
    lay->addLayout(filesHdr);

    m_pubFilesList = new QListWidget(tab);
    connect(clearFilesBtn, &QPushButton::clicked, m_pubFilesList, &QListWidget::clear);
    lay->addWidget(m_pubFilesList, 1);

    auto *prevRow = new QHBoxLayout();
    prevRow->addWidget(new QLabel(QStringLiteral("Preview Thumbnail:"), tab));
    m_pubPreviewEdit = new QLineEdit(tab);
    m_pubPreviewEdit->setPlaceholderText(QStringLiteral("Optional PNG/JPG cover image"));
    prevRow->addWidget(m_pubPreviewEdit, 1);
    auto *browsePrevBtn = new QPushButton(QStringLiteral("Browse..."), tab);
    connect(browsePrevBtn, &QPushButton::clicked, this, [this]() {
        const QString p = QFileDialog::getOpenFileName(this, QStringLiteral("Pick Thumbnail"), QString(), QStringLiteral("Images (*.png *.jpg *.jpeg *.webp)"));
        if (!p.isEmpty()) m_pubPreviewEdit->setText(p);
    });
    prevRow->addWidget(browsePrevBtn);
    lay->addLayout(prevRow);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    m_pubBuildLocalBtn = new QPushButton(QStringLiteral("Build Local .crowpack..."), tab);
    m_pubBuildLocalBtn->setObjectName(QStringLiteral("storeBuildLocalPackBtn"));
    connect(m_pubBuildLocalBtn, &QPushButton::clicked, this, &CrowStoreDialog::handleBuildLocalPackClicked);
    m_pubUploadBtn = new QPushButton(QStringLiteral("Publish to Connected Store"), tab);
    m_pubUploadBtn->setObjectName(QStringLiteral("storePublishPackBtn"));
    connect(m_pubUploadBtn, &QPushButton::clicked, this, &CrowStoreDialog::handlePublishToStoreClicked);
    btnRow->addWidget(m_pubBuildLocalBtn);
    btnRow->addWidget(m_pubUploadBtn);
    lay->addLayout(btnRow);

    m_tabs->addTab(tab, QStringLiteral("Publish Pack (Share)"));
}

void CrowStoreDialog::buildInstalledTab()
{
    auto *tab = new QWidget(this);
    auto *lay = new QVBoxLayout(tab);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);

    m_installedList = new QListWidget(tab);
    m_installedList->setObjectName(QStringLiteral("storeInstalledList"));
    lay->addWidget(m_installedList, 1);

    auto *row = new QHBoxLayout();
    auto *instLocalBtn = new QPushButton(QStringLiteral("Install Local .crowpack..."), tab);
    connect(instLocalBtn, &QPushButton::clicked, this, &CrowStoreDialog::handleInstallLocalFileClicked);
    auto *openDirBtn = new QPushButton(QStringLiteral("Open Store Packs Folder"), tab);
    connect(openDirBtn, &QPushButton::clicked, this, []() {
        const QString root = CrowStoreClient::storeInstallRoot();
        QDir().mkpath(root);
        QDesktopServices::openUrl(QUrl::fromLocalFile(root));
    });
    auto *uninstBtn = new QPushButton(QStringLiteral("Uninstall Selected"), tab);
    connect(uninstBtn, &QPushButton::clicked, this, &CrowStoreDialog::handleUninstallClicked);
    row->addWidget(instLocalBtn);
    row->addWidget(openDirBtn);
    row->addStretch(1);
    row->addWidget(uninstBtn);
    lay->addLayout(row);

    m_tabs->addTab(tab, QStringLiteral("My Installed Packs"));
}

int CrowStoreDialog::installedPackCount() const
{
    return static_cast<int>(m_installed.size());
}

void CrowStoreDialog::refreshInstalledList()
{
    m_installed = CrowStoreClient::listInstalledPacks();
    if (!m_installedList) return;
    m_installedList->clear();
    for (const InstalledStorePack &p : m_installed) {
        auto *item = new QListWidgetItem(
            QStringLiteral("%1  v%2  [%3]\nBy %4 · %5 file(s) · SHA-256: %6...")
                .arg(p.name, p.version, p.category, p.author)
                .arg(p.installedFiles.size())
                .arg(p.manifestDigestSha256.left(16)),
            m_installedList);
        item->setData(Qt::UserRole, p.packId);
    }
}

void CrowStoreDialog::refreshCatalogAsync()
{
    const QString baseUrl = m_urlEdit ? m_urlEdit->text().trimmed() : CrowStoreClient::defaultStoreBaseUrl();
    CrowStoreClient::saveStoreBaseUrl(baseUrl);
    const QString q = m_searchEdit ? m_searchEdit->text().trimmed() : QString();
    const QString cat = m_catCombo ? m_catCombo->currentData().toString() : QStringLiteral("all");
    const QString sort = m_sortCombo ? m_sortCombo->currentData().toString() : QStringLiteral("trending");
    const QString prov = (m_cleanOnlyCheck && m_cleanOnlyCheck->isChecked()) ? QStringLiteral("clean-room") : QStringLiteral("all");
    if (m_statusLabel) {
        m_statusLabel->setText(QStringLiteral("Connecting to %1 ...").arg(baseUrl));
    }

    auto state = m_asyncState;
    std::thread([this, state, baseUrl, q, cat, prov, sort]() {
        QList<StoreAssetSummary> items;
        int total = 0;
        QString err;
        const bool ok = CrowStoreClient::fetchCatalog(baseUrl, q, cat, prov, sort, &items, &total, &err, 2500);
        QHash<QString, QImage> thumbs;
        if (ok) {
            for (const StoreAssetSummary &a : items) {
                const QImage img = CrowStoreClient::fetchThumbnail(a.thumbnailUrl, 1500);
                if (!img.isNull()) thumbs.insert(a.packId, img);
            }
        }
        std::lock_guard<std::mutex> lk(state->mutex);
        if (state->destroyed) return;
        QMetaObject::invokeMethod(this, [this, state, ok, items, total, thumbs, err, baseUrl]() {
            std::lock_guard<std::mutex> lk2(state->mutex);
            if (state->destroyed) return;
            m_catalogList->clear();
            if (!ok) {
                m_catalog.clear();
                m_installBtn->setEnabled(false);
                m_reviewBtn->setEnabled(false);
                m_statusLabel->setText(QStringLiteral("Offline (%1). Run `python store/server.py` to browse live packs, or install local .crowpack files.").arg(err));
                return;
            }
            m_catalog = items;
            for (auto it = thumbs.cbegin(); it != thumbs.cend(); ++it) {
                m_thumbCache.insert(it.key(), it.value());
            }
            for (const StoreAssetSummary &a : m_catalog) {
                auto *li = new QListWidgetItem(
                    QStringLiteral("%1  (v%2)\n%3 · ★ %4 (%5) · %6 dl · [%7]")
                        .arg(a.name, a.version, a.author)
                        .arg(a.avgRating, 0, 'f', 1).arg(a.ratingCount)
                        .arg(a.downloads).arg(a.category),
                    m_catalogList);
                if (m_thumbCache.contains(a.packId)) {
                    li->setIcon(QIcon(QPixmap::fromImage(m_thumbCache.value(a.packId)).scaled(112, 70, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)));
                }
            }
            m_statusLabel->setText(QStringLiteral("Connected to %1 — %2 pack(s) available.").arg(baseUrl).arg(total));
            if (!m_catalog.isEmpty()) {
                m_catalogList->setCurrentRow(0);
            }
        }, Qt::QueuedConnection);
    }).detach();
}

void CrowStoreDialog::updateDetailPanel(int index)
{
    if (index < 0 || index >= m_catalog.size()) {
        m_installBtn->setEnabled(false);
        m_reviewBtn->setEnabled(false);
        return;
    }
    const StoreAssetSummary &a = m_catalog[index];
    m_detailTitle->setText(QStringLiteral("%1 v%2").arg(a.name, a.version));
    m_detailMeta->setText(QStringLiteral("By %1 · %2 · %3 · %4 · %5 KB · ★ %6 (%7) · %8 downloads")
        .arg(a.author, a.category, a.license, a.aiProvenanceTag)
        .arg(qMax<qint64>(1, a.byteSize / 1024))
        .arg(a.avgRating, 0, 'f', 1).arg(a.ratingCount).arg(a.downloads));
    m_detailDesc->setText(a.description);
    m_detailSha->setText(QStringLiteral("SHA-256: %1").arg(a.manifestDigestSha256));
    if (m_thumbCache.contains(a.packId)) {
        m_detailThumb->setPixmap(QPixmap::fromImage(m_thumbCache.value(a.packId)).scaled(m_detailThumb->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    } else {
        m_detailThumb->setText(a.category.toUpper());
    }
    m_installBtn->setEnabled(true);
    m_reviewBtn->setEnabled(true);
}

void CrowStoreDialog::syncAuthLabel()
{
    if (m_auth.isValid()) {
        m_authLabel->setText(QStringLiteral("@%1").arg(m_auth.username));
        m_authBtn->setText(QStringLiteral("Sign Out"));
    } else {
        m_authLabel->setText(QStringLiteral("Guest"));
        m_authBtn->setText(QStringLiteral("Sign In / Register"));
    }
}

void CrowStoreDialog::handleAuthClicked()
{
    if (m_auth.isValid()) {
        m_auth = StoreAuthSession{};
        syncAuthLabel();
        return;
    }
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Crow Store Account"));
    auto *fl = new QFormLayout(&dlg);
    auto *uEdit = new QLineEdit(&dlg);
    auto *dnEdit = new QLineEdit(&dlg);
    auto *pEdit = new QLineEdit(&dlg);
    pEdit->setEchoMode(QLineEdit::Password);
    fl->addRow(QStringLiteral("Username:"), uEdit);
    fl->addRow(QStringLiteral("Display Name (new):"), dnEdit);
    fl->addRow(QStringLiteral("Password:"), pEdit);
    auto *btnRow = new QHBoxLayout();
    auto *loginBtn = new QPushButton(QStringLiteral("Sign In"), &dlg);
    auto *regBtn = new QPushButton(QStringLiteral("Register"), &dlg);
    auto *cancelBtn = new QPushButton(QStringLiteral("Cancel"), &dlg);
    btnRow->addWidget(loginBtn);
    btnRow->addWidget(regBtn);
    btnRow->addWidget(cancelBtn);
    fl->addRow(btnRow);

    const QString baseUrl = m_urlEdit->text().trimmed();
    connect(loginBtn, &QPushButton::clicked, &dlg, [&]() {
        QString err;
        if (CrowStoreClient::loginAccount(baseUrl, uEdit->text(), pEdit->text(), &m_auth, &err)) {
            syncAuthLabel();
            dlg.accept();
        } else {
            QMessageBox::warning(&dlg, QStringLiteral("Sign In Failed"), err);
        }
    });
    connect(regBtn, &QPushButton::clicked, &dlg, [&]() {
        QString err;
        if (CrowStoreClient::registerAccount(baseUrl, uEdit->text(), dnEdit->text(), pEdit->text(), &m_auth, &err)) {
            syncAuthLabel();
            dlg.accept();
        } else {
            QMessageBox::warning(&dlg, QStringLiteral("Registration Failed"), err);
        }
    });
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    dlg.exec();
}

void CrowStoreDialog::handleDownloadInstallClicked()
{
    const int row = m_catalogList->currentRow();
    if (row < 0 || row >= m_catalog.size()) return;
    const StoreAssetSummary asset = m_catalog[row];
    m_installBtn->setEnabled(false);
    m_statusLabel->setText(QStringLiteral("Downloading & verifying %1 ...").arg(asset.name));

    auto state = m_asyncState;
    std::thread([this, state, asset]() {
        InstalledStorePack inst;
        QString err;
        const bool ok = CrowStoreClient::downloadAndInstallPack(asset, QString(), &inst, &err);
        std::lock_guard<std::mutex> lk(state->mutex);
        if (state->destroyed) return;
        QMetaObject::invokeMethod(this, [this, state, ok, inst, err]() {
            std::lock_guard<std::mutex> lk2(state->mutex);
            if (state->destroyed) return;
            m_installBtn->setEnabled(true);
            if (ok) {
                refreshInstalledList();
                m_statusLabel->setText(QStringLiteral("Installed %1 v%2 (%3 files, SHA-256 verified).").arg(inst.name, inst.version).arg(inst.installedFiles.size()));
                Q_EMIT packInstalled(inst);
            } else {
                QMessageBox::warning(this, QStringLiteral("Install Failed"), err);
                m_statusLabel->setText(QStringLiteral("Install failed: %1").arg(err));
            }
        }, Qt::QueuedConnection);
    }).detach();
}

void CrowStoreDialog::handleQuickReviewClicked()
{
    const int row = m_catalogList->currentRow();
    if (row < 0 || row >= m_catalog.size()) return;
    if (!m_auth.isValid()) {
        handleAuthClicked();
        if (!m_auth.isValid()) return;
    }
    bool okR = false;
    const int stars = QInputDialog::getInt(this, QStringLiteral("Rate Pack"), QStringLiteral("Stars (1-5):"), 5, 1, 5, 1, &okR);
    if (!okR) return;
    bool okC = false;
    const QString comment = QInputDialog::getText(this, QStringLiteral("Review"), QStringLiteral("Comment:"), QLineEdit::Normal, QStringLiteral("Clean manga pack!"), &okC);
    if (!okC) return;
    QString err;
    if (CrowStoreClient::submitReview(m_urlEdit->text().trimmed(), m_auth, m_catalog[row].packId, stars, comment, &err)) {
        m_statusLabel->setText(QStringLiteral("Review submitted for %1.").arg(m_catalog[row].name));
        refreshCatalogAsync();
    } else {
        QMessageBox::warning(this, QStringLiteral("Review Failed"), err);
    }
}

void CrowStoreDialog::handleAddPublishFiles()
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this,
        QStringLiteral("Add Assets to .crowpack"),
        QString(),
        QStringLiteral("Crow Assets (*.vrm *.glb *.vrma *.myb *.json *.png *.crowchar);;All Files (*)"));
    for (const QString &p : paths) {
        m_pubFilesList->addItem(p);
    }
}

bool CrowStoreDialog::buildLocalPackFromForm(const QString &outCrowPackPath, QString *errorOut)
{
    CrowPackManifest m;
    m.packId = m_pubIdEdit->text().trimmed().toLower();
    m.name = m_pubNameEdit->text().trimmed();
    m.author = m_pubAuthorEdit->text().trimmed();
    m.version = m_pubVersionEdit->text().trimmed();
    m.description = m_pubDescEdit->toPlainText().trimmed();
    m.aiProvenanceTag = m_pubProvCombo->currentText();

    QMap<QString, QByteArray> payloads;
    for (int i = 0; i < m_pubFilesList->count(); ++i) {
        const QString fp = m_pubFilesList->item(i)->text();
        QFile f(fp);
        if (!f.open(QIODevice::ReadOnly)) {
            if (errorOut) *errorOut = QStringLiteral("Cannot read file: %1").arg(fp);
            return false;
        }
        const QString rel = QStringLiteral("%1/%2").arg(m_pubCatCombo->currentText(), QFileInfo(fp).fileName());
        payloads.insert(rel, f.readAll());
        f.close();
    }
    if (payloads.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Add at least one asset file first.");
        return false;
    }
    QImage prevImg;
    if (!m_pubPreviewEdit->text().trimmed().isEmpty()) {
        prevImg = Render3D::WicImageCodec::loadFromFile(m_pubPreviewEdit->text().trimmed());
    }
    return CrowPackManager::createPack(outCrowPackPath, m, payloads, prevImg, errorOut);
}

void CrowStoreDialog::handleBuildLocalPackClicked()
{
    const QString outPath = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Save Signed .crowpack"),
        QStringLiteral("%1.crowpack").arg(m_pubIdEdit->text().trimmed()),
        QStringLiteral("CrowPack Bundle (*.crowpack)"));
    if (outPath.isEmpty()) return;
    QString err;
    if (buildLocalPackFromForm(outPath, &err)) {
        m_statusLabel->setText(QStringLiteral("Built signed .crowpack: %1").arg(outPath));
        QMessageBox::information(this, QStringLiteral("CrowPack Built"), QStringLiteral("Signed .crowpack saved to:\n%1").arg(outPath));
    } else {
        QMessageBox::warning(this, QStringLiteral("Build Failed"), err);
    }
}

void CrowStoreDialog::handlePublishToStoreClicked()
{
    if (!m_auth.isValid()) {
        handleAuthClicked();
        if (!m_auth.isValid()) return;
    }
    const QString tmpPack = QDir::temp().filePath(QStringLiteral("crow_pub_%1.crowpack").arg(m_pubIdEdit->text().trimmed()));
    QString err;
    if (!buildLocalPackFromForm(tmpPack, &err)) {
        QMessageBox::warning(this, QStringLiteral("Publish Failed"), err);
        return;
    }
    const bool ok = CrowStoreClient::publishPack(
        m_urlEdit->text().trimmed(), m_auth, tmpPack,
        m_pubCatCombo->currentText(), m_pubLicenseCombo->currentText(), m_pubTagsEdit->text(), &err);
    QFile::remove(tmpPack);
    if (ok) {
        m_statusLabel->setText(QStringLiteral("Published %1 to Crow Asset Store!").arg(m_pubIdEdit->text().trimmed()));
        m_tabs->setCurrentIndex(0);
        refreshCatalogAsync();
    } else {
        QMessageBox::warning(this, QStringLiteral("Publish Failed"), err);
    }
}

void CrowStoreDialog::handleInstallLocalFileClicked()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Install Local .crowpack"), QString(), QStringLiteral("CrowPack Bundle (*.crowpack)"));
    if (path.isEmpty()) return;
    InstalledStorePack inst;
    QString err;
    if (CrowStoreClient::installLocalPackToStudio(path, QString(), &inst, &err)) {
        refreshInstalledList();
        m_statusLabel->setText(QStringLiteral("Installed local pack %1 (%2 files).").arg(inst.name).arg(inst.installedFiles.size()));
        Q_EMIT packInstalled(inst);
    } else {
        QMessageBox::warning(this, QStringLiteral("Install Failed"), err);
    }
}

void CrowStoreDialog::handleUninstallClicked()
{
    QListWidgetItem *item = m_installedList->currentItem();
    if (!item) return;
    const QString pid = item->data(Qt::UserRole).toString();
    QString err;
    if (CrowStoreClient::uninstallPack(pid, QString(), &err)) {
        refreshInstalledList();
        m_statusLabel->setText(QStringLiteral("Uninstalled %1.").arg(pid));
    } else {
        QMessageBox::warning(this, QStringLiteral("Uninstall Failed"), err);
    }
}
