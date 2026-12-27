#include "ReaderPreviewDialog.h"

#include "ExportPipeline.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "core/units/PageGeometry.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

ReaderPreviewDialog::ReaderPreviewDialog(
    StudioSession *session,
    Panel3DManager *panel3DManager,
    const QString &blobsRoot,
    QWidget *parent)
    : QDialog(parent)
    , m_session(session)
    , m_panel3DManager(panel3DManager)
    , m_blobsRoot(blobsRoot)
{
    setWindowTitle(QStringLiteral("Crow Studio — Reader Preview"));
    resize(1040, 760);

    if (m_session) {
        const ReadingDirection rd = m_session->readingDirection();
        if (rd == ReadingDirection::VerticalScroll) {
            m_mode = ViewMode::WebtoonScroll;
            m_rtl = false;
        } else {
            m_mode = ViewMode::TwoPageSpread;
            m_rtl = (rd == ReadingDirection::Rtl);
        }
        m_currentPage = qBound(0, m_session->activePageIndex(), qMax(0, pageCount() - 1));
    }

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    auto *bar = new QHBoxLayout();
    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItem(QStringLiteral("Single Page"), static_cast<int>(ViewMode::SinglePage));
    m_modeCombo->addItem(QStringLiteral("2-Page Book Spread"), static_cast<int>(ViewMode::TwoPageSpread));
    m_modeCombo->addItem(QStringLiteral("Webtoon Scroll"), static_cast<int>(ViewMode::WebtoonScroll));
    m_modeCombo->setCurrentIndex(static_cast<int>(m_mode));

    m_dirCombo = new QComboBox(this);
    m_dirCombo->addItem(QStringLiteral("RTL (Japanese Manga)"), true);
    m_dirCombo->addItem(QStringLiteral("LTR (Western Comic)"), false);
    m_dirCombo->setCurrentIndex(m_rtl ? 0 : 1);

    m_prevBtn = new QPushButton(QStringLiteral("◀ Prev"), this);
    m_nextBtn = new QPushButton(QStringLiteral("Next ▶"), this);

    m_pageSpin = new QSpinBox(this);
    m_pageSpin->setRange(1, qMax(1, pageCount()));
    m_pageSpin->setValue(m_currentPage + 1);
    m_pageSpin->setPrefix(QStringLiteral("Page "));

    m_statusLabel = new QLabel(this);
    m_statusLabel->setStyleSheet(QStringLiteral("color: #c8c4be; font-weight: 600;"));

    bar->addWidget(new QLabel(QStringLiteral("Layout:"), this));
    bar->addWidget(m_modeCombo);
    bar->addWidget(new QLabel(QStringLiteral("Binding:"), this));
    bar->addWidget(m_dirCombo);
    bar->addSpacing(12);
    bar->addWidget(m_prevBtn);
    bar->addWidget(m_pageSpin);
    bar->addWidget(m_nextBtn);
    bar->addStretch(1);
    bar->addWidget(m_statusLabel);
    root->addLayout(bar);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setAlignment(Qt::AlignCenter);
    m_scrollArea->setStyleSheet(QStringLiteral("QScrollArea { background: #1e1d1b; border: 1px solid #34312d; }"));

    m_pageViewLabel = new QLabel(this);
    m_pageViewLabel->setAlignment(Qt::AlignCenter);
    m_pageViewLabel->setStyleSheet(QStringLiteral("background: transparent; padding: 14px;"));
    m_scrollArea->setWidget(m_pageViewLabel);
    root->addWidget(m_scrollArea, 1);

    connect(m_modeCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        setViewMode(static_cast<ViewMode>(qBound(0, idx, 2)));
    });
    connect(m_dirCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        setRtl(idx == 0);
    });
    connect(m_prevBtn, &QPushButton::clicked, this, &ReaderPreviewDialog::stepPrev);
    connect(m_nextBtn, &QPushButton::clicked, this, &ReaderPreviewDialog::stepNext);
    connect(m_pageSpin, &QSpinBox::valueChanged, this, [this](int val) {
        goToPage(val - 1);
    });

    if (m_dirCombo) m_dirCombo->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_pageSpin) m_pageSpin->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_prevBtn) m_prevBtn->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_nextBtn) m_nextBtn->setEnabled(m_mode != ViewMode::WebtoonScroll);
    rebuildView();
}

int ReaderPreviewDialog::pageCount() const
{
    return m_session ? static_cast<int>(m_session->document().pages.size()) : 0;
}

void ReaderPreviewDialog::setViewMode(ViewMode mode)
{
    if (m_mode == mode) return;
    m_mode = mode;
    if (m_modeCombo && m_modeCombo->currentIndex() != static_cast<int>(mode)) {
        m_modeCombo->blockSignals(true);
        m_modeCombo->setCurrentIndex(static_cast<int>(mode));
        m_modeCombo->blockSignals(false);
    }
    if (m_dirCombo) m_dirCombo->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_pageSpin) m_pageSpin->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_prevBtn) m_prevBtn->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_nextBtn) m_nextBtn->setEnabled(m_mode != ViewMode::WebtoonScroll);
    rebuildView();
}

void ReaderPreviewDialog::setRtl(bool rtl)
{
    if (m_rtl == rtl) return;
    m_rtl = rtl;
    if (m_dirCombo) {
        m_dirCombo->blockSignals(true);
        m_dirCombo->setCurrentIndex(rtl ? 0 : 1);
        m_dirCombo->blockSignals(false);
    }
    if (m_dirCombo) m_dirCombo->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_pageSpin) m_pageSpin->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_prevBtn) m_prevBtn->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_nextBtn) m_nextBtn->setEnabled(m_mode != ViewMode::WebtoonScroll);
    rebuildView();
}

void ReaderPreviewDialog::goToPage(int pageIndex)
{
    const int n = pageCount();
    if (n <= 0) return;
    const int clamped = qBound(0, pageIndex, n - 1);
    if (clamped == m_currentPage && !m_pageViewLabel->pixmap().isNull()) return;
    m_currentPage = clamped;
    if (m_pageSpin && m_pageSpin->value() != m_currentPage + 1) {
        m_pageSpin->blockSignals(true);
        m_pageSpin->setValue(m_currentPage + 1);
        m_pageSpin->blockSignals(false);
    }
    if (m_dirCombo) m_dirCombo->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_pageSpin) m_pageSpin->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_prevBtn) m_prevBtn->setEnabled(m_mode != ViewMode::WebtoonScroll);
    if (m_nextBtn) m_nextBtn->setEnabled(m_mode != ViewMode::WebtoonScroll);
    rebuildView();
}

void ReaderPreviewDialog::stepNext()
{
    const int step = (m_mode == ViewMode::TwoPageSpread) ? 2 : 1;
    goToPage(m_currentPage + step);
}

void ReaderPreviewDialog::stepPrev()
{
    const int step = (m_mode == ViewMode::TwoPageSpread) ? 2 : 1;
    goToPage(m_currentPage - step);
}

void ReaderPreviewDialog::keyPressEvent(QKeyEvent *event)
{
    if (!event) return;
    if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
        if (m_mode == ViewMode::WebtoonScroll && m_scrollArea && m_scrollArea->verticalScrollBar()) {
            auto *sb = m_scrollArea->verticalScrollBar();
            sb->setValue(sb->value() + (event->key() == Qt::Key_Down ? 120 : -120));
            event->accept();
            return;
        }
    }
    if (event->key() == Qt::Key_Right) {
        if (m_rtl) stepPrev();
        else stepNext();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Left) {
        if (m_rtl) stepNext();
        else stepPrev();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_PageDown || event->key() == Qt::Key_Space) {
        stepNext();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_PageUp) {
        stepPrev();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Home) {
        goToPage(0);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_End) {
        goToPage(qMax(0, pageCount() - 1));
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

QImage ReaderPreviewDialog::renderCachedPage(int pageIndex, int targetWidthPx)
{
    if (!m_session || pageIndex < 0 || pageIndex >= pageCount()) {
        return QImage();
    }
    const quint64 key = (static_cast<quint64>(pageIndex) << 20) | static_cast<quint64>(targetWidthPx);
    if (m_pageCache.contains(key)) {
        return m_pageCache.value(key);
    }
    const PageSpec &spec = m_session->document().pageSpec;
    const QSizeF mm = PageGeometry::canvasSizeMm(spec);
    const double aspect = (mm.width() > 1.0) ? (mm.height() / mm.width()) : 1.432;
    const int w = qBound(180, targetWidthPx, 1200);
    const int h = qMax(200, static_cast<int>(std::lround(w * aspect)));

    ExportPipeline pipe(m_session);
    pipe.setPanel3DManager(m_panel3DManager);
    pipe.setScreentoneLibrary(m_session->screentoneLibrary());
    pipe.setBalloonStyleLibrary(m_session->balloonStyleLibrary());
    pipe.setTextStyleLibrary(m_session->textStyleLibrary());
    pipe.setProjectBlobsRoot(m_blobsRoot);

    const QImage img = pipe.renderPage(pageIndex, w, h);
    m_pageCache.insert(key, img);
    return img;
}

void ReaderPreviewDialog::rebuildView()
{
    const int n = pageCount();
    if (n <= 0 || !m_pageViewLabel) {
        if (m_pageViewLabel) m_pageViewLabel->setText(QStringLiteral("No pages in chapter."));
        updateNavLabels();
        return;
    }

    if (m_mode == ViewMode::SinglePage) {
        const QImage img = renderCachedPage(m_currentPage, 560);
        m_pageViewLabel->setPixmap(QPixmap::fromImage(img));
    } else if (m_mode == ViewMode::TwoPageSpread) {
        const int pA = m_currentPage;
        const int pB = (m_currentPage + 1 < n) ? (m_currentPage + 1) : -1;
        const QImage imgA = renderCachedPage(pA, 460);
        const QImage imgB = (pB >= 0) ? renderCachedPage(pB, 460) : QImage();
        if (imgA.isNull()) {
            m_pageViewLabel->setText(QStringLiteral("Page failed to render."));
            return;
        }
        const int pw = imgA.width();
        const int ph = imgA.height();
        const int gutter = 10;

        QImage spread(pw * 2 + gutter, ph, QImage::Format_ARGB32);
        spread.fill(QColor(24, 22, 20));
        QPainter sp(&spread);
        if (m_rtl) {
            /* Authentic manga RTL: first page (pA) on RIGHT, next page (pB) on LEFT */
            sp.drawImage(pw + gutter, 0, imgA);
            if (!imgB.isNull()) sp.drawImage(0, 0, imgB);
            else sp.fillRect(0, 0, pw, ph, QColor(34, 32, 30));
        } else {
            /* Western LTR: first page (pA) on LEFT, next page (pB) on RIGHT */
            sp.drawImage(0, 0, imgA);
            if (!imgB.isNull()) sp.drawImage(pw + gutter, 0, imgB);
            else sp.fillRect(pw + gutter, 0, pw, ph, QColor(34, 32, 30));
        }
        /* Subtle center book spine crease shading */
        QLinearGradient crease(pw - 12, 0, pw + gutter + 12, 0);
        crease.setColorAt(0.0, QColor(0, 0, 0, 0));
        crease.setColorAt(0.5, QColor(0, 0, 0, 90));
        crease.setColorAt(1.0, QColor(0, 0, 0, 0));
        sp.fillRect(pw - 12, 0, gutter + 24, ph, crease);
        sp.end();
        m_pageViewLabel->setPixmap(QPixmap::fromImage(spread));
    } else {
        /* Continuous vertical Webtoon strip (capped at 8 pages for instant preview) */
        const int maxPages = qMin(n, 8);
        QList<QImage> strips;
        int totalH = 0;
        const int w = 520;
        const int gap = 12;
        for (int i = 0; i < maxPages; ++i) {
            const QImage pImg = renderCachedPage(i, w);
            strips.append(pImg);
            totalH += pImg.height() + gap;
        }
        QImage stripCanvas(w, qMax(100, totalH), QImage::Format_ARGB32);
        stripCanvas.fill(QColor(22, 22, 22));
        QPainter vp(&stripCanvas);
        int y = 0;
        for (const QImage &pImg : strips) {
            vp.drawImage(0, y, pImg);
            y += pImg.height() + gap;
        }
        vp.end();
        m_pageViewLabel->setPixmap(QPixmap::fromImage(stripCanvas));
    }

    updateNavLabels();
}

void ReaderPreviewDialog::updateNavLabels()
{
    const int n = pageCount();
    const bool navEnabled = (m_mode != ViewMode::WebtoonScroll && n > 1);
    if (m_prevBtn) m_prevBtn->setEnabled(navEnabled && m_currentPage > 0);
    if (m_nextBtn) m_nextBtn->setEnabled(navEnabled && m_currentPage + ((m_mode == ViewMode::TwoPageSpread) ? 2 : 1) < n);
    if (m_statusLabel) {
        if (m_mode == ViewMode::WebtoonScroll) {
            m_statusLabel->setText(QStringLiteral("Webtoon Continuous Strip (%1 pages)").arg(n));
        } else if (m_mode == ViewMode::TwoPageSpread) {
            const int endP = qMin(n, m_currentPage + 2);
            m_statusLabel->setText(QStringLiteral("Pages %1–%2 of %3 (%4)")
                .arg(m_currentPage + 1).arg(endP).arg(n)
                .arg(m_rtl ? QStringLiteral("RTL") : QStringLiteral("LTR")));
        } else {
            m_statusLabel->setText(QStringLiteral("Page %1 of %2 (%3)")
                .arg(m_currentPage + 1).arg(n)
                .arg(m_rtl ? QStringLiteral("RTL") : QStringLiteral("LTR")));
        }
    }
}
