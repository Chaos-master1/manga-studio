#include "StoryboardWallWidget.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "StudioSession.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShowEvent>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

StoryboardWallWidget::StoryboardWallWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 14);
    root->setSpacing(10);

    setStyleSheet(QStringLiteral("StoryboardWallWidget { background: #14171e; }"));

    auto *bar = new QHBoxLayout();
    auto *titleLbl = new QLabel(QStringLiteral("CHAPTER STORYBOARD WALL"), this);
    titleLbl->setStyleSheet(QStringLiteral("QLabel { color: #eef1f6; font-weight: 700; font-size: 11pt; letter-spacing: 0.6px; }"));

    auto *addBtn = new QPushButton(QStringLiteral("+ Add Page"), this);
    auto *dupBtn = new QPushButton(QStringLiteral("Duplicate Page"), this);
    auto *earlierBtn = new QPushButton(QStringLiteral("Move Earlier"), this);
    auto *laterBtn = new QPushButton(QStringLiteral("Move Later"), this);
    auto *openBtn = new QPushButton(QStringLiteral("Open Selected in Editor"), this);
    openBtn->setProperty("accent", true);

    bar->addWidget(titleLbl);
    bar->addStretch(1);
    bar->addWidget(addBtn);
    bar->addWidget(dupBtn);
    bar->addWidget(earlierBtn);
    bar->addWidget(laterBtn);
    bar->addWidget(openBtn);
    root->addLayout(bar);

    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_gridHost = new QWidget(m_scroll);
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(6, 6, 6, 6);
    m_grid->setSpacing(14);
    m_scroll->setWidget(m_gridHost);
    root->addWidget(m_scroll, 1);

    connect(addBtn, &QPushButton::clicked, this, [this]() {
        if (m_session) {
            m_session->addPage();
            rebuildThumbnails();
        }
    });
    connect(dupBtn, &QPushButton::clicked, this, [this]() {
        if (m_session) {
            m_session->duplicateActivePage();
            rebuildThumbnails();
        }
    });
    connect(earlierBtn, &QPushButton::clicked, this, [this]() {
        if (m_session) {
            const int cur = m_session->activePageIndex();
            if (m_session->movePage(cur, cur - 1)) {
                rebuildThumbnails();
            }
        }
    });
    connect(laterBtn, &QPushButton::clicked, this, [this]() {
        if (m_session) {
            const int cur = m_session->activePageIndex();
            if (m_session->movePage(cur, cur + 1)) {
                rebuildThumbnails();
            }
        }
    });
    connect(openBtn, &QPushButton::clicked, this, [this]() {
        if (m_session) {
            Q_EMIT openPageRequested(m_session->activePageIndex());
        }
    });
}

void StoryboardWallWidget::setContext(StudioSession *session, Panel3DManager *manager)
{
    m_session = session;
    m_panel3DManager = manager;
    rebuildThumbnails();
}

void StoryboardWallWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    constexpr int kCardW = 236;
    const int availW = std::max(
        kCardW + 32,
        std::max(width(), m_scroll && m_scroll->viewport() ? m_scroll->viewport()->width() : 0));
    const int cols = std::clamp((availW - 24) / (kCardW + 16), 1, 5);
    if (cols != m_lastColumnCount) {
        rebuildThumbnails();
    }
}

void StoryboardWallWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, &StoryboardWallWidget::rebuildThumbnails);
}

void StoryboardWallWidget::rebuildThumbnails()
{
    if (!m_grid) {
        return;
    }
    while (QLayoutItem *item = m_grid->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    if (!m_session) {
        return;
    }

    const ProjectDocument &doc = m_session->document();
    const int activeIdx = m_session->activePageIndex();
    constexpr int kThumbW = 192;
    constexpr int kThumbH = 276;
    constexpr int kCardW = 236;
    constexpr int kCardH = 338;
    const int availW = std::max(
        kCardW + 32,
        std::max(width(), m_scroll && m_scroll->viewport() ? m_scroll->viewport()->width() : 0));
    const int kCols = std::clamp((availW - 24) / (kCardW + 16), 1, 5);
    m_lastColumnCount = kCols;
    for (int c = 0; c <= 6; ++c) {
        m_grid->setColumnStretch(c, 0);
    }

    for (int i = 0; i < doc.pages.size(); ++i) {
        const PageNode &pg = doc.pages[i];
        bool has3D = false;
        for (const PanelNode &pn : pg.panels) {
            if (pn.scene3d.enabled) {
                has3D = true;
                break;
            }
        }

        QImage img(kThumbW, kThumbH, QImage::Format_ARGB32);
        img.fill(Qt::white);
        PageRenderOptions opts;
        opts.view = &doc.view;
        opts.screentoneLibrary = m_session->screentoneLibrary();
        opts.balloonStyleLibrary = m_session->balloonStyleLibrary();
        opts.textStyleLibrary = m_session->textStyleLibrary();
        opts.panel3DManager = m_panel3DManager;
        opts.forExport = true;
        opts.burnText = true;
        opts.showGuidesAndMeta = false;
        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing, true);
        PageRenderer::renderPage(painter, pg, img.rect(), opts);
        painter.end();

        auto *card = new QFrame(m_gridHost);
        card->setFixedSize(kCardW, kCardH);
        const bool isActive = (i == activeIdx);
        card->setFrameShape(QFrame::Box);
        card->setLineWidth(isActive ? 2 : 1);
        card->setStyleSheet(isActive
            ? QStringLiteral("QFrame { border: 2px solid #dc3d34; background: #261a1d; border-radius: 6px; }")
            : QStringLiteral("QFrame { border: 1px solid #2b3242; background: #1c202a; border-radius: 6px; } QFrame:hover { border: 1px solid #525d78; }"));

        auto *cardLay = new QVBoxLayout(card);
        cardLay->setContentsMargins(8, 8, 8, 8);
        cardLay->setSpacing(6);

        auto *thumbBtn = new QToolButton(card);
        thumbBtn->setIcon(QIcon(QPixmap::fromImage(img)));
        thumbBtn->setIconSize(QSize(kThumbW, kThumbH));
        thumbBtn->setAutoRaise(true);
        connect(thumbBtn, &QToolButton::clicked, this, [this, i]() {
            if (!m_session) return;
            if (m_session->activePageIndex() == i) {
                Q_EMIT openPageRequested(i);
            } else {
                m_session->selectPage(i);
                rebuildThumbnails();
            }
        });

        const QString elidedTitle = card->fontMetrics().elidedText(
            QStringLiteral("#%1 %2").arg(i + 1).arg(pg.title), Qt::ElideRight, kCardW - 22);
        auto *cap = new QLabel(
            QStringLiteral("%1\n%2 panels%3")
                .arg(elidedTitle)
                .arg(pg.panels.size())
                .arg(has3D ? QStringLiteral(" · 3D") : QString()),
            card);
        cap->setAlignment(Qt::AlignCenter);
        cap->setStyleSheet(QStringLiteral("QLabel { border: none; background: transparent; color: #dfe4ee; font-weight: 600; font-size: 8.5pt; }"));

        cardLay->addWidget(thumbBtn, 0, Qt::AlignCenter);
        cardLay->addWidget(cap);

        m_grid->addWidget(card, i / kCols, i % kCols, Qt::AlignTop | Qt::AlignHCenter);
    }
    m_grid->setColumnStretch(kCols, 1);
    m_grid->setRowStretch(static_cast<int>((doc.pages.size() + kCols - 1) / kCols) + 1, 1);
}
