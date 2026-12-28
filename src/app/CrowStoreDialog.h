#pragma once

#include "CrowStoreClient.h"

#include <QDialog>
#include <QHash>
#include <QImage>
#include <QList>
#include <atomic>
#include <memory>
#include <mutex>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTabWidget;
class QTextEdit;

class CrowStoreDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CrowStoreDialog(QWidget *parent = nullptr, bool autoFetch = true);
    ~CrowStoreDialog() override;

    QTabWidget *tabWidget() const { return m_tabs; }
    int installedPackCount() const;
    void refreshInstalledList();
    bool buildLocalPackFromForm(const QString &outCrowPackPath, QString *errorOut = nullptr);

Q_SIGNALS:
    void packInstalled(const InstalledStorePack &pack);

private:
    struct AsyncState
    {
        std::mutex mutex;
        bool destroyed = false;
    };

    void buildBrowseTab();
    void buildPublishTab();
    void buildInstalledTab();
    void refreshCatalogAsync();
    void updateDetailPanel(int index);
    void handleAuthClicked();
    void handleDownloadInstallClicked();
    void handleQuickReviewClicked();
    void handleAddPublishFiles();
    void handleBuildLocalPackClicked();
    void handlePublishToStoreClicked();
    void handleInstallLocalFileClicked();
    void handleUninstallClicked();
    void syncAuthLabel();

    std::shared_ptr<AsyncState> m_asyncState;
    StoreAuthSession m_auth;
    QList<StoreAssetSummary> m_catalog;
    QList<InstalledStorePack> m_installed;
    QHash<QString, QImage> m_thumbCache;

    QLineEdit *m_urlEdit = nullptr;
    QPushButton *m_authBtn = nullptr;
    QLabel *m_authLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QTabWidget *m_tabs = nullptr;

    // Browse tab
    QLineEdit *m_searchEdit = nullptr;
    QComboBox *m_catCombo = nullptr;
    QComboBox *m_sortCombo = nullptr;
    QCheckBox *m_cleanOnlyCheck = nullptr;
    QListWidget *m_catalogList = nullptr;
    QLabel *m_detailThumb = nullptr;
    QLabel *m_detailTitle = nullptr;
    QLabel *m_detailMeta = nullptr;
    QLabel *m_detailDesc = nullptr;
    QLabel *m_detailSha = nullptr;
    QPushButton *m_installBtn = nullptr;
    QPushButton *m_reviewBtn = nullptr;

    // Publish tab
    QLineEdit *m_pubIdEdit = nullptr;
    QLineEdit *m_pubNameEdit = nullptr;
    QLineEdit *m_pubAuthorEdit = nullptr;
    QLineEdit *m_pubVersionEdit = nullptr;
    QComboBox *m_pubCatCombo = nullptr;
    QComboBox *m_pubLicenseCombo = nullptr;
    QComboBox *m_pubProvCombo = nullptr;
    QLineEdit *m_pubTagsEdit = nullptr;
    QTextEdit *m_pubDescEdit = nullptr;
    QListWidget *m_pubFilesList = nullptr;
    QLineEdit *m_pubPreviewEdit = nullptr;
    QPushButton *m_pubBuildLocalBtn = nullptr;
    QPushButton *m_pubUploadBtn = nullptr;

    // Installed tab
    QListWidget *m_installedList = nullptr;
};
