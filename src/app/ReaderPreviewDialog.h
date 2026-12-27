#pragma once

#include "DocumentModel.h"

#include <QDialog>
#include <QHash>
#include <QImage>

class QComboBox;
class QLabel;
class QPushButton;
class QScrollArea;
class QSpinBox;
class Panel3DManager;
class StudioSession;

/* Interactive Chapter Reader Preview supporting RTL/LTR single-page,
 * authentic 2-page facing spread binding, and Webtoon continuous scroll. */
class ReaderPreviewDialog : public QDialog
{
    Q_OBJECT
public:
    enum class ViewMode
    {
        SinglePage = 0,
        TwoPageSpread = 1,
        WebtoonScroll = 2
    };

    explicit ReaderPreviewDialog(
        StudioSession *session,
        Panel3DManager *panel3DManager = nullptr,
        const QString &blobsRoot = QString(),
        QWidget *parent = nullptr);

    int pageCount() const;
    int currentPageIndex() const { return m_currentPage; }
    ViewMode viewMode() const { return m_mode; }
    bool isRtl() const { return m_rtl; }

    void setViewMode(ViewMode mode);
    void setRtl(bool rtl);
    void goToPage(int pageIndex);
    void stepNext();
    void stepPrev();

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    QImage renderCachedPage(int pageIndex, int targetWidthPx);
    void rebuildView();
    void updateNavLabels();

    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;
    QString m_blobsRoot;
    ViewMode m_mode = ViewMode::TwoPageSpread;
    bool m_rtl = true;
    int m_currentPage = 0;

    QComboBox *m_modeCombo = nullptr;
    QComboBox *m_dirCombo = nullptr;
    QPushButton *m_prevBtn = nullptr;
    QPushButton *m_nextBtn = nullptr;
    QSpinBox *m_pageSpin = nullptr;
    QLabel *m_statusLabel = nullptr;
    QScrollArea *m_scrollArea = nullptr;
    QLabel *m_pageViewLabel = nullptr;
    QHash<quint64, QImage> m_pageCache;
};
