#include "NavigatorDock.h"
#include "PageCanvas.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "StudioSession.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>

class NavigatorDock::MinimapPreview : public QWidget
{
public:
    explicit MinimapPreview(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setMinimumSize(180, 150);
        setCursor(Qt::PointingHandCursor);
    }

    void setContext(StudioSession *session, PageCanvas *canvas, Panel3DManager *manager)
    {
        m_session = session;
        m_canvas = canvas;
        m_manager = manager;
        rebuildThumbnail();
    }

    void rebuildThumbnail()
    {
        QImage thumb(180, 250, QImage::Format_RGBA8888);
        thumb.fill(Qt::white);
        if (m_session && m_session->activePage()) {
            QPainter p(&thumb);
            p.setRenderHint(QPainter::Antialiasing, true);
            PageRenderOptions opts;
            opts.panel3DManager = m_manager;
            opts.screentoneLibrary = m_session->screentoneLibrary();
            opts.balloonStyleLibrary = m_session->balloonStyleLibrary();
            opts.textStyleLibrary = m_session->textStyleLibrary();
            opts.forExport = false;
            opts.burnText = false;
            opts.showGuidesAndMeta = false;
            PageRenderer::renderPage(p, *m_session->activePage(), QRectF(8, 8, 164, 234), opts);
            p.setPen(QPen(QColor(QStringLiteral("#3b4354")), 1.2));
            p.setBrush(Qt::NoBrush);
            p.drawRect(8, 8, 164, 234);
            p.end();
        }
        m_thumb = std::move(thumb);
        update();
    }

    QImage thumbnailImage() const { return m_thumb; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(QStringLiteral("#101319")));
        if (m_thumb.isNull()) {
            return;
        }
        const QSize fitSz = m_thumb.size().scaled(size() - QSize(12, 12), Qt::KeepAspectRatio);
        const QRect drawR(
            (width() - fitSz.width()) / 2,
            (height() - fitSz.height()) / 2,
            fitSz.width(),
            fitSz.height());
        p.drawImage(drawR, m_thumb);

        if (m_canvas) {
            const QRectF vis = m_canvas->visibleNormalizedPageRect();
            const QRectF clamped(
                std::clamp(vis.left(), 0.0, 1.0),
                std::clamp(vis.top(), 0.0, 1.0),
                std::max(0.06, std::clamp(vis.right(), 0.0, 1.0) - std::clamp(vis.left(), 0.0, 1.0)),
                std::max(0.06, std::clamp(vis.bottom(), 0.0, 1.0) - std::clamp(vis.top(), 0.0, 1.0)));
            const QRectF vpPx(
                drawR.left() + clamped.left() * drawR.width(),
                drawR.top() + clamped.top() * drawR.height(),
                clamped.width() * drawR.width(),
                clamped.height() * drawR.height());
            p.setPen(QPen(QColor(QStringLiteral("#dc3d34")), 1.8));
            p.setBrush(QColor(220, 61, 52, 40));
            p.drawRect(vpPx);
        }
        m_lastDrawRect = drawR;
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_dragging = true;
            panToWidgetPoint(event->position());
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_dragging && (event->buttons() & Qt::LeftButton)) {
            panToWidgetPoint(event->position());
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        Q_UNUSED(event);
        m_dragging = false;
    }

private:
    void panToWidgetPoint(const QPointF &pos)
    {
        if (!m_canvas || m_lastDrawRect.width() < 4 || m_lastDrawRect.height() < 4) {
            return;
        }
        const qreal nx = std::clamp((pos.x() - m_lastDrawRect.left()) / m_lastDrawRect.width(), 0.0, 1.0);
        const qreal ny = std::clamp((pos.y() - m_lastDrawRect.top()) / m_lastDrawRect.height(), 0.0, 1.0);
        const qreal z = std::max(0.25, m_canvas->zoom());
        const qreal cw = m_canvas->width();
        const qreal ch = m_canvas->height();
        const QPointF targetPan(cw * (0.5 - nx) * z, ch * (0.5 - ny) * z);
        m_canvas->setPanOffset(targetPan);
    }

    StudioSession *m_session = nullptr;
    PageCanvas *m_canvas = nullptr;
    Panel3DManager *m_manager = nullptr;
    QImage m_thumb;
    QRect m_lastDrawRect;
    bool m_dragging = false;
};

NavigatorDock::NavigatorDock(QWidget *parent)
    : QDockWidget(QStringLiteral("Navigator"), parent)
{
    setObjectName(QStringLiteral("navigatorDock"));
    buildUi();
}

void NavigatorDock::buildUi()
{
    auto *container = new QWidget(this);
    auto *lay = new QHBoxLayout(container);
    lay->setContentsMargins(8, 6, 8, 6);
    lay->setSpacing(10);

    m_preview = new MinimapPreview(container);
    lay->addWidget(m_preview, 1);

    auto *ctrlCol = new QVBoxLayout();
    ctrlCol->setSpacing(6);
    m_zoomReadout = new QLabel(QStringLiteral("Zoom: 100%"), container);
    m_zoomReadout->setStyleSheet(QStringLiteral("font-weight: 700; color: #eef1f6;"));
    m_zoomSlider = new QSlider(Qt::Horizontal, container);
    m_zoomSlider->setRange(25, 300);
    m_zoomSlider->setValue(100);

    auto *btnRow = new QHBoxLayout();
    auto *fitBtn = new QPushButton(QStringLiteral("Fit"), container);
    auto *oneBtn = new QPushButton(QStringLiteral("100%"), container);
    auto *twoBtn = new QPushButton(QStringLiteral("200%"), container);
    btnRow->addWidget(fitBtn);
    btnRow->addWidget(oneBtn);
    btnRow->addWidget(twoBtn);

    ctrlCol->addWidget(m_zoomReadout);
    ctrlCol->addWidget(m_zoomSlider);
    ctrlCol->addLayout(btnRow);
    ctrlCol->addStretch(1);
    lay->addLayout(ctrlCol, 1);

    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_canvas) {
            m_canvas->setZoom(val / 100.0, QPointF(m_canvas->width() * 0.5, m_canvas->height() * 0.5));
        }
        if (m_zoomReadout) {
            m_zoomReadout->setText(QStringLiteral("Zoom: %1%").arg(val));
        }
    });
    connect(fitBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvas) m_canvas->resetView();
    });
    connect(oneBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvas) m_canvas->setZoom(1.0, QPointF(m_canvas->width() * 0.5, m_canvas->height() * 0.5));
    });
    connect(twoBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvas) m_canvas->setZoom(2.0, QPointF(m_canvas->width() * 0.5, m_canvas->height() * 0.5));
    });

    setWidget(container);
}

void NavigatorDock::setContext(StudioSession *session, PageCanvas *canvas, Panel3DManager *manager)
{
    m_session = session;
    m_canvas = canvas;
    m_panel3DManager = manager;
    if (m_preview) {
        m_preview->setContext(session, canvas, manager);
    }
    if (m_canvas) {
        connect(m_canvas, &PageCanvas::zoomChanged, this, &NavigatorDock::syncZoomFromCanvas);
        connect(m_canvas, &PageCanvas::viewportChanged, this, [this]() {
            if (m_preview) m_preview->update();
        });
    }
    if (m_session) {
        connect(m_session, &StudioSession::documentChanged, this, &NavigatorDock::refreshMinimap);
        connect(m_session, &StudioSession::selectionChanged, this, &NavigatorDock::refreshMinimap);
    }
    syncZoomFromCanvas();
}

void NavigatorDock::refreshMinimap()
{
    if (m_preview) {
        m_preview->rebuildThumbnail();
    }
}

QImage NavigatorDock::minimapThumbnail() const
{
    return m_preview ? m_preview->thumbnailImage() : QImage();
}

void NavigatorDock::syncZoomFromCanvas()
{
    if (!m_canvas || !m_zoomSlider) {
        return;
    }
    const int pct = std::clamp(qRound(m_canvas->zoom() * 100.0), 25, 300);
    const QSignalBlocker b(m_zoomSlider);
    m_zoomSlider->setValue(pct);
    if (m_zoomReadout) {
        m_zoomReadout->setText(QStringLiteral("Zoom: %1%").arg(pct));
    }
    if (m_preview) {
        m_preview->update();
    }
}
