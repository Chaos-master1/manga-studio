#include "StoryboardWallWidget.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "StudioSession.h"

#include <QCryptographicHash>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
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
#include <functional>

namespace
{

constexpr const char *kPageIndexMime = "application/x-crow-page-index";

QString computePageThumbnailKey(const PageNode &pg, const StudioViewState &view)
{
    QCryptographicHash h(QCryptographicHash::Sha1);
    auto feedInt = [&h](qint64 v) {
        h.addData(QByteArrayView(reinterpret_cast<const char *>(&v), sizeof(v)));
    };
    auto feedReal = [&h](qreal v) {
        h.addData(QByteArrayView(reinterpret_cast<const char *>(&v), sizeof(v)));
    };

    h.addData(pg.id.toUtf8());
    h.addData(pg.title.toUtf8());
    h.addData(pg.templateLabel.toUtf8());
    feedInt(pg.panels.size());
    feedInt(pg.layers.size());
    feedInt(pg.looseStrokes.size());
    feedInt(pg.looseBalloons.size());
    feedInt(view.showTone ? 1 : 0);
    feedInt(view.showDialogue ? 1 : 0);
    feedInt(view.showPanelFrames ? 1 : 0);
    for (const LayerNode &ly : pg.layers) {
        feedInt(ly.visible ? 1 : 0);
        feedReal(ly.opacity);
        h.addData(ly.rasterImagePath.toUtf8());
    }
    for (const PanelNode &pn : pg.panels) {
        h.addData(pn.id.toUtf8());
        h.addData(pn.tonePreset.toUtf8());
        feedReal(pn.normalizedRect.x());
        feedReal(pn.normalizedRect.y());
        feedReal(pn.normalizedRect.width());
        feedReal(pn.normalizedRect.height());
        feedInt(pn.polygonCorners.size());
        for (const QPointF &pt : pn.polygonCorners) {
            feedReal(pt.x());
            feedReal(pt.y());
        }
        feedInt(pn.balloons.size());
        for (const SpeechBalloonNode &bn : pn.balloons) {
            h.addData(bn.text.toUtf8());
            feedReal(bn.normalizedRect.x());
            feedReal(bn.normalizedRect.y());
        }
        feedInt(pn.strokes.size());
        for (const StrokeNode &st : pn.strokes) {
            feedInt(st.points.size());
        }
        feedInt(pn.scene3d.enabled ? 1 : 0);
        feedInt(static_cast<int>(pn.scene3d.renderState));
        h.addData(pn.scene3d.bakedSceneHash.toUtf8());
        h.addData(pn.scene3d.bakedCompositeBlobPath.toUtf8());
        feedInt(pn.scene3d.characters.size());
        feedReal(pn.scene3d.camera.yawDeg);
        feedReal(pn.scene3d.camera.pitchDeg);
        feedReal(pn.scene3d.camera.distance);
        feedInt(pn.scene3d.lt.styleMode);
    }
    return QString::fromLatin1(h.result().toHex());
}

class StoryboardPageCard : public QFrame
{
public:
    StoryboardPageCard(
        int pageIndex,
        QWidget *parent,
        std::function<void(int fromIdx, int toIdx)> onDropMove,
        std::function<void(int idx)> onDoubleClick)
        : QFrame(parent)
        , m_pageIndex(pageIndex)
        , m_onDropMove(std::move(onDropMove))
        , m_onDoubleClick(std::move(onDoubleClick))
    {
        setAcceptDrops(true);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_dragStart = event->position().toPoint();
        }
        QFrame::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if ((event->buttons() & Qt::LeftButton)
            && (event->position().toPoint() - m_dragStart).manhattanLength() >= 12) {
            auto *drag = new QDrag(this);
            auto *mime = new QMimeData();
            mime->setData(QLatin1String(kPageIndexMime), QByteArray::number(m_pageIndex));
            drag->setMimeData(mime);
            drag->setPixmap(grab().scaled(118, 169, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            drag->exec(Qt::MoveAction);
            return;
        }
        QFrame::mouseMoveEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (m_onDoubleClick) {
            m_onDoubleClick(m_pageIndex);
            event->accept();
            return;
        }
        QFrame::mouseDoubleClickEvent(event);
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasFormat(QLatin1String(kPageIndexMime))) {
            event->acceptProposedAction();
            return;
        }
        QFrame::dragEnterEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        if (event->mimeData()->hasFormat(QLatin1String(kPageIndexMime))) {
            bool ok = false;
            const int fromIdx = event->mimeData()->data(QLatin1String(kPageIndexMime)).toInt(&ok);
            if (ok && fromIdx != m_pageIndex && m_onDropMove) {
                m_onDropMove(fromIdx, m_pageIndex);
            }
            event->acceptProposedAction();
            return;
        }
        QFrame::dropEvent(event);
    }

private:
    int m_pageIndex = 0;
    QPoint m_dragStart;
    std::function<void(int fromIdx, int toIdx)> m_onDropMove;
    std::function<void(int idx)> m_onDoubleClick;
};

} // namespace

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

    m_statsLabel = new QLabel(this);
    m_statsLabel->setObjectName(QStringLiteral("storyboardStatsLabel"));
    m_statsLabel->setStyleSheet(QStringLiteral("QLabel { color: #9aa5bb; font-size: 8.5pt; padding-left: 10px; }"));

    auto *addBtn = new QPushButton(QStringLiteral("+ Add Page"), this);
    auto *dupBtn = new QPushButton(QStringLiteral("Duplicate Page"), this);
    m_deleteBtn = new QPushButton(QStringLiteral("Delete Page"), this);
    m_deleteBtn->setObjectName(QStringLiteral("storyboardDeletePageBtn"));
    auto *earlierBtn = new QPushButton(QStringLiteral("Move Earlier"), this);
    auto *laterBtn = new QPushButton(QStringLiteral("Move Later"), this);
    auto *openBtn = new QPushButton(QStringLiteral("Open Selected in Editor"), this);
    openBtn->setProperty("accent", true);

    bar->addWidget(titleLbl);
    bar->addWidget(m_statsLabel);
    bar->addStretch(1);
    bar->addWidget(addBtn);
    bar->addWidget(dupBtn);
    bar->addWidget(m_deleteBtn);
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
    connect(m_deleteBtn, &QPushButton::clicked, this, [this]() {
        if (m_session && m_session->deleteActivePage()) {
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
    m_thumbCache.clear();
    m_lastCacheHits = 0;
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

    int totalPanels = 0;
    int totalLive3D = 0;
    int cacheHits = 0;
    QSet<QString> liveKeys;

    for (int i = 0; i < doc.pages.size(); ++i) {
        const PageNode &pg = doc.pages[i];
        bool has3D = false;
        totalPanels += static_cast<int>(pg.panels.size());
        for (const PanelNode &pn : pg.panels) {
            if (pn.scene3d.enabled) {
                has3D = true;
                if (pn.scene3d.renderState == PanelRenderState::Live) {
                    ++totalLive3D;
                }
            }
        }

        const QString key = computePageThumbnailKey(pg, doc.view);
        liveKeys.insert(key);
        QPixmap thumbPm;
        if (m_thumbCache.contains(key)) {
            thumbPm = m_thumbCache.value(key);
            ++cacheHits;
        } else {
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
            thumbPm = QPixmap::fromImage(img);
            m_thumbCache.insert(key, thumbPm);
        }

        auto *card = new StoryboardPageCard(
            i,
            m_gridHost,
            [this](int fromIdx, int toIdx) {
                if (m_session && m_session->movePage(fromIdx, toIdx)) {
                    rebuildThumbnails();
                }
            },
            [this](int idx) {
                Q_EMIT openPageRequested(idx);
            });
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
        thumbBtn->setIcon(QIcon(thumbPm));
        thumbBtn->setIconSize(QSize(kThumbW, kThumbH));
        thumbBtn->setAutoRaise(true);
        thumbBtn->setToolTip(QStringLiteral("Click to select · Click again or double-click card to edit · Drag card to reorder"));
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

    // Prune stale cache entries so memory stays bounded across edits
    for (auto it = m_thumbCache.begin(); it != m_thumbCache.end(); ) {
        if (!liveKeys.contains(it.key())) {
            it = m_thumbCache.erase(it);
        } else {
            ++it;
        }
    }

    m_lastCacheHits = cacheHits;
    if (m_deleteBtn) {
        m_deleteBtn->setEnabled(doc.pages.size() > 1);
    }
    if (m_statsLabel) {
        const QString dirStr = (doc.readingDirection == ReadingDirection::Rtl)
            ? QStringLiteral("RTL")
            : (doc.readingDirection == ReadingDirection::VerticalScroll ? QStringLiteral("Webtoon") : QStringLiteral("LTR"));
        m_statsLabel->setText(QStringLiteral("%1 pages · %2 panels · %3 live 3D · %4")
            .arg(doc.pages.size()).arg(totalPanels).arg(totalLive3D).arg(dirStr));
    }

    m_grid->setColumnStretch(kCols, 1);
    m_grid->setRowStretch(static_cast<int>((doc.pages.size() + kCols - 1) / kCols) + 1, 1);
}
