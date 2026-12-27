#include "ReferenceWindow.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "../render3d/WicImageCodec.h"

#include <QCheckBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QUrl>
#include <QVBoxLayout>

ReferenceWindow::ReferenceWindow(
    StudioSession *session,
    Panel3DManager *panel3DManager,
    QWidget *parent)
    : QDialog(parent)
    , m_session(session)
    , m_panel3DManager(panel3DManager)
{
    setObjectName(QStringLiteral("ReferenceImageWindow"));
    setWindowTitle(QStringLiteral("Crow Studio — Floating Reference Board"));
    setWindowFlags(windowFlags() | Qt::WindowStaysOnTopHint);
    setAcceptDrops(true);
    resize(380, 480);
    buildUi();
}

void ReferenceWindow::buildUi()
{
    auto *rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(10, 10, 10, 10);
    rootLay->setSpacing(8);

    auto *topRow = new QHBoxLayout();
    auto *openBtn = new QPushButton(QStringLiteral("Open Image..."), this);
    auto *snapBtn = new QPushButton(QStringLiteral("Grab 3D Panel"), this);
    snapBtn->setProperty("accent", true);
    topRow->addWidget(openBtn);
    topRow->addWidget(snapBtn);
    rootLay->addLayout(topRow);

    auto *optRow = new QHBoxLayout();
    m_topMostCheck = new QCheckBox(QStringLiteral("Always Top"), this);
    m_topMostCheck->setChecked(true);
    m_flipCheck = new QCheckBox(QStringLiteral("Flip H"), this);
    m_grayCheck = new QCheckBox(QStringLiteral("Value Check (Gray)"), this);
    optRow->addWidget(m_topMostCheck);
    optRow->addWidget(m_flipCheck);
    optRow->addWidget(m_grayCheck);
    rootLay->addLayout(optRow);

    auto *opRow = new QHBoxLayout();
    opRow->addWidget(new QLabel(QStringLiteral("Opacity"), this));
    m_opacitySlider = new QSlider(Qt::Horizontal, this);
    m_opacitySlider->setRange(30, 100);
    m_opacitySlider->setValue(100);
    opRow->addWidget(m_opacitySlider, 1);
    rootLay->addLayout(opRow);

    m_imageLabel = new QLabel(
        QStringLiteral("Drop any PNG / JPEG / WebP reference sheet here\nor click Grab 3D Panel"), this);
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_imageLabel->setMinimumSize(280, 320);
    m_imageLabel->setStyleSheet(QStringLiteral(
        "QLabel { background: #101319; border: 1px dashed #394357; border-radius: 6px; color: #9ca6b8; padding: 10px; }"));
    rootLay->addWidget(m_imageLabel, 1);

    connect(openBtn, &QPushButton::clicked, this, &ReferenceWindow::openImageFile);
    connect(snapBtn, &QPushButton::clicked, this, &ReferenceWindow::captureActive3DStage);
    connect(m_flipCheck, &QCheckBox::toggled, this, &ReferenceWindow::updatePreview);
    connect(m_grayCheck, &QCheckBox::toggled, this, &ReferenceWindow::updatePreview);
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int val) {
        setWindowOpacity(val / 100.0);
    });
    connect(m_topMostCheck, &QCheckBox::toggled, this, [this](bool on) {
        const bool wasVis = isVisible();
        setWindowFlag(Qt::WindowStaysOnTopHint, on);
        if (wasVis) show();
    });
}

void ReferenceWindow::loadReferenceImage(const QImage &image)
{
    m_sourceImage = image;
    updatePreview();
}

QImage ReferenceWindow::processedPreview() const
{
    if (m_sourceImage.isNull()) {
        return {};
    }
    QImage img = m_sourceImage.convertToFormat(QImage::Format_RGBA8888);
    if (m_flipCheck && m_flipCheck->isChecked()) {
        img = img.flipped(Qt::Horizontal);
    }
    if (m_grayCheck && m_grayCheck->isChecked()) {
        for (int y = 0; y < img.height(); ++y) {
            uchar *row = img.scanLine(y);
            for (int x = 0; x < img.width(); ++x) {
                const int lum = qRound(0.299 * row[x * 4 + 0] + 0.587 * row[x * 4 + 1] + 0.114 * row[x * 4 + 2]);
                const uchar u = static_cast<uchar>(std::clamp(lum, 0, 255));
                row[x * 4 + 0] = u;
                row[x * 4 + 1] = u;
                row[x * 4 + 2] = u;
            }
        }
    }
    return img;
}

void ReferenceWindow::updatePreview()
{
    if (!m_imageLabel) return;
    const QImage proc = processedPreview();
    if (proc.isNull()) return;
    const QSize box = m_imageLabel->contentsRect().size().boundedTo(QSize(720, 920));
    if (box.isEmpty()) return;
    const QPixmap pm = QPixmap::fromImage(proc).scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_imageLabel->setPixmap(pm);
}

void ReferenceWindow::openImageFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Open Reference Image"),
        QString(),
        QStringLiteral("Images (*.png *.jpg *.jpeg *.webp *.bmp);;All Files (*.*)"));
    if (path.isEmpty()) return;
    QImage img = Render3D::WicImageCodec::loadFromFile(path);
    if (img.isNull()) {
        img.load(path);
    }
    if (!img.isNull()) {
        loadReferenceImage(img);
    }
}

void ReferenceWindow::captureActive3DStage()
{
    if (!m_session || !m_panel3DManager) return;
    const PanelScene3D s = m_session->activePanel3DScene();
    if (!s.enabled) return;
    const Render3D::LtRenderOutput out = m_panel3DManager->renderPanelScene(s, 480, 560, false);
    if (out.success && !out.compositePreview.isNull()) {
        loadReferenceImage(out.compositePreview);
    }
}

void ReferenceWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void ReferenceWindow::dropEvent(QDropEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;
    const QString path = urls.first().toLocalFile();
    if (path.isEmpty()) return;
    QImage img = Render3D::WicImageCodec::loadFromFile(path);
    if (img.isNull()) img.load(path);
    if (!img.isNull()) {
        loadReferenceImage(img);
        event->acceptProposedAction();
    }
}
