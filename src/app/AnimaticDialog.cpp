#include "AnimaticDialog.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "../render3d/WicImageCodec.h"

#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace
{

qreal smoothEase(qreal t, bool easeInOut)
{
    const qreal c = std::clamp<qreal>(t, 0.0, 1.0);
    return easeInOut ? (c * c * (3.0 - 2.0 * c)) : c;
}

} // namespace

AnimaticDialog::AnimaticDialog(const ProjectDocument &doc, Panel3DManager *panel3DManager, QWidget *parent)
    : QDialog(parent)
    , m_doc(doc)
    , m_panel3DManager(panel3DManager)
    , m_clips(buildDefaultClips(doc))
{
    setWindowTitle(QStringLiteral("Crow Studio — 2.5D Animatic Motion-Comic Timeline (§52)"));
    resize(980, 680);

    auto *root = new QVBoxLayout(this);

    m_previewLabel = new QLabel(this);
    m_previewLabel->setAlignment(Qt::AlignCenter);
    m_previewLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_previewLabel->setMinimumSize(640, 360);
    m_previewLabel->setStyleSheet(QStringLiteral("background:#0f1117; border:1px solid #2b3040;"));
    root->addWidget(m_previewLabel, 1);

    auto *ctrlRow = new QHBoxLayout();
    m_playBtn = new QPushButton(QStringLiteral("Play"), this);
    m_scrubSlider = new QSlider(Qt::Horizontal, this);
    m_scrubSlider->setRange(0, std::max(100, totalDurationMs()));
    m_timeLabel = new QLabel(QStringLiteral("0.00s / 0.00s"), this);
    m_exportBtn = new QPushButton(QStringLiteral("Export PNG Sequence..."), this);
    ctrlRow->addWidget(m_playBtn);
    ctrlRow->addWidget(m_scrubSlider, 1);
    ctrlRow->addWidget(m_timeLabel);
    ctrlRow->addWidget(m_exportBtn);
    root->addLayout(ctrlRow);

    auto *botRow = new QHBoxLayout();
    m_clipList = new QListWidget(this);
    m_clipList->setMaximumHeight(140);
    for (int i = 0; i < m_clips.size(); ++i) {
        m_clipList->addItem(QStringLiteral("#%1  %2  (%3 ms)").arg(i + 1).arg(m_clips[i].label).arg(m_clips[i].durationMs));
    }
    auto *durBox = new QVBoxLayout();
    durBox->addWidget(new QLabel(QStringLiteral("Cut Duration (ms):"), this));
    m_durationSpin = new QSpinBox(this);
    m_durationSpin->setRange(250, 12000);
    m_durationSpin->setSingleStep(100);
    m_durationSpin->setValue(m_clips.isEmpty() ? 1500 : m_clips[0].durationMs);
    durBox->addWidget(m_durationSpin);
    durBox->addStretch(1);

    botRow->addWidget(m_clipList, 1);
    botRow->addLayout(durBox);
    root->addLayout(botRow);

    m_playTimer = new QTimer(this);
    m_playTimer->setInterval(83); // ~12 fps interactive animatic preview
    connect(m_playTimer, &QTimer::timeout, this, &AnimaticDialog::handleTick);
    connect(m_playBtn, &QPushButton::clicked, this, &AnimaticDialog::handlePlayPause);
    connect(m_scrubSlider, &QSlider::valueChanged, this, &AnimaticDialog::handleScrubChanged);
    connect(m_clipList, &QListWidget::currentRowChanged, this, &AnimaticDialog::handleClipSelected);
    connect(m_durationSpin, qOverload<int>(&QSpinBox::valueChanged), this, &AnimaticDialog::handleDurationChanged);
    connect(m_exportBtn, &QPushButton::clicked, this, &AnimaticDialog::handleExportSequence);

    if (!m_clips.isEmpty()) m_clipList->setCurrentRow(0);
    refreshCurrentFrame();
}

QList<AnimaticClip> AnimaticDialog::buildDefaultClips(const ProjectDocument &doc)
{
    QList<AnimaticClip> out;
    for (int pg = 0; pg < doc.pages.size(); ++pg) {
        const PageNode &page = doc.pages[pg];
        for (int pn = 0; pn < page.panels.size(); ++pn) {
            AnimaticClip c;
            c.pageIndex = pg;
            c.panelIndex = pn;
            c.label = QStringLiteral("P%1 · %2").arg(pg + 1).arg(page.panels[pn].label);
            c.durationMs = 1400;
            c.zoomStart = 1.00;
            c.zoomEnd = (pn % 2 == 0) ? 1.12 : 1.06;
            c.panStart = QPointF((pn % 2 == 0) ? -0.02 : 0.02, 0.01);
            c.panEnd = QPointF((pn % 2 == 0) ? 0.02 : -0.02, -0.01);
            out.append(c);
        }
    }
    return out;
}

QImage AnimaticDialog::renderFrame(
    const ProjectDocument &doc,
    Panel3DManager *panel3DManager,
    const AnimaticClip &clip,
    qreal t01,
    int widthPx,
    int heightPx)
{
    const int W = std::clamp(widthPx, 160, 3840);
    const int H = std::clamp(heightPx, 90, 2160);
    QImage frame(W, H, QImage::Format_RGBA8888);
    frame.fill(QColor(14, 16, 22));

    if (clip.pageIndex < 0 || clip.pageIndex >= doc.pages.size()) return frame;
    PageNode page = doc.pages[clip.pageIndex];
    if (clip.panelIndex < 0 || clip.panelIndex >= page.panels.size()) return frame;

    const qreal e = smoothEase(t01, clip.easeInOut);
    PanelNode &panel = page.panels[clip.panelIndex];

    /* 2.5D VRMA / subtle camera parallax interpolation on live 3D panels */
    if (panel.scene3d.enabled && panel.scene3d.renderState == PanelRenderState::Live) {
        panel.scene3d.camera.yawDeg += (e - 0.5) * 8.0;
        for (Panel3DCharacter &ch : panel.scene3d.characters) {
            if (!ch.vrmaFilePath.isEmpty()) {
                ch.vrmaTimeSec = clip.vrmaStartSec + e * (clip.vrmaEndSec - clip.vrmaStartSec);
            }
        }
    }

    /* Render full page offscreen at high crisp resolution, crop active panel, and apply Ken Burns zoom/pan */
    const QSize pagePx(std::max(W, 900), std::max(H, 1260));
    QImage pageImg(pagePx, QImage::Format_RGBA8888);
    pageImg.fill(Qt::white);
    {
        QPainter pp(&pageImg);
        pp.setRenderHint(QPainter::Antialiasing, true);
        PageRenderOptions ro;
        ro.forExport = true;
        ro.burnText = true;
        ro.showGuidesAndMeta = false;
        ro.panel3DManager = panel3DManager;
        PageRenderer::renderPage(pp, page, QRectF(0, 0, pagePx.width(), pagePx.height()), ro);
    }

    const QRectF pr = panel.normalizedRect;
    const QRectF srcBase(
        pr.left() * pagePx.width(),
        pr.top() * pagePx.height(),
        std::max<qreal>(8.0, pr.width() * pagePx.width()),
        std::max<qreal>(8.0, pr.height() * pagePx.height()));

    const qreal zoom = clip.zoomStart + e * (clip.zoomEnd - clip.zoomStart);
    const QPointF pan = clip.panStart + e * (clip.panEnd - clip.panStart);
    const qreal cropW = srcBase.width() / std::max<qreal>(0.5, zoom);
    const qreal cropH = srcBase.height() / std::max<qreal>(0.5, zoom);
    const QPointF cropCenter = srcBase.center() + QPointF(pan.x() * srcBase.width(), pan.y() * srcBase.height());
    const QRectF srcCrop(cropCenter.x() - cropW * 0.5, cropCenter.y() - cropH * 0.5, cropW, cropH);

    /* Fit cleanly inside 16:9 cinema letterbox */
    const qreal srcAspect = srcCrop.width() / std::max<qreal>(1.0, srcCrop.height());
    const qreal dstAspect = static_cast<qreal>(W) / static_cast<qreal>(H);
    QRectF dstRect;
    if (srcAspect > dstAspect) {
        const qreal dh = W / srcAspect;
        dstRect = QRectF(0.0, (H - dh) * 0.5, W, dh);
    } else {
        const qreal dw = H * srcAspect;
        dstRect = QRectF((W - dw) * 0.5, 0.0, dw, H);
    }

    QPainter fp(&frame);
    fp.setRenderHint(QPainter::SmoothPixmapTransform, true);
    fp.drawImage(dstRect, pageImg, srcCrop);
    fp.setPen(QPen(QColor(245, 245, 250, 90), 2.0));
    fp.drawRect(dstRect);
    fp.end();
    return frame;
}

int AnimaticDialog::exportFrameSequence(
    const ProjectDocument &doc,
    Panel3DManager *panel3DManager,
    const QList<AnimaticClip> &clips,
    const QString &outDir,
    int fps,
    int widthPx,
    int heightPx,
    QString *errorOut)
{
    if (clips.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No animatic clips to export.");
        return 0;
    }
    if (!QDir().mkpath(outDir)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to create output directory: %1").arg(outDir);
        return 0;
    }

    const int clampedFps = std::clamp(fps, 1, 60);
    int frameNumber = 0;
    QJsonArray clipManifest;
    for (const AnimaticClip &clip : clips) {
        const int nFrames = std::max(1, static_cast<int>(std::round((clip.durationMs / 1000.0) * clampedFps)));
        for (int f = 0; f < nFrames; ++f) {
            const qreal t01 = (nFrames > 1) ? (static_cast<qreal>(f) / static_cast<qreal>(nFrames - 1)) : 0.0;
            const QImage img = renderFrame(doc, panel3DManager, clip, t01, widthPx, heightPx);
            ++frameNumber;
            const QString filePath = QDir(outDir).filePath(QStringLiteral("frame_%1.png").arg(frameNumber, 4, 10, QLatin1Char('0')));
            if (!Render3D::WicImageCodec::savePng(img, filePath)) {
                if (errorOut) *errorOut = QStringLiteral("Failed saving frame: %1").arg(filePath);
                return 0;
            }
        }
        QJsonObject co;
        co[QStringLiteral("label")] = clip.label;
        co[QStringLiteral("pageIndex")] = clip.pageIndex;
        co[QStringLiteral("panelIndex")] = clip.panelIndex;
        co[QStringLiteral("durationMs")] = clip.durationMs;
        co[QStringLiteral("frames")] = nFrames;
        clipManifest.append(co);
    }

    QJsonObject man;
    man[QStringLiteral("schema")] = QStringLiteral("crow-animatic/1");
    man[QStringLiteral("fps")] = clampedFps;
    man[QStringLiteral("width")] = widthPx;
    man[QStringLiteral("height")] = heightPx;
    man[QStringLiteral("totalFrames")] = frameNumber;
    man[QStringLiteral("clips")] = clipManifest;
    QSaveFile mf(QDir(outDir).filePath(QStringLiteral("animatic_manifest.json")));
    if (mf.open(QIODevice::WriteOnly)) {
        mf.write(QJsonDocument(man).toJson(QJsonDocument::Indented));
        mf.commit();
    }
    return frameNumber;
}

int AnimaticDialog::totalDurationMs() const
{
    int total = 0;
    for (const AnimaticClip &c : m_clips) total += std::max(100, c.durationMs);
    return total;
}

void AnimaticDialog::handlePlayPause()
{
    m_playing = !m_playing;
    m_playBtn->setText(m_playing ? QStringLiteral("Pause") : QStringLiteral("Play"));
    if (m_playing) m_playTimer->start();
    else m_playTimer->stop();
}

void AnimaticDialog::handleTick()
{
    const int tot = std::max(100, totalDurationMs());
    m_currentMs = (m_currentMs + 83) % tot;
    m_scrubSlider->blockSignals(true);
    m_scrubSlider->setValue(m_currentMs);
    m_scrubSlider->blockSignals(false);
    refreshCurrentFrame();
}

void AnimaticDialog::handleScrubChanged(int val)
{
    m_currentMs = val;
    refreshCurrentFrame();
}

void AnimaticDialog::handleClipSelected(int row)
{
    if (row < 0 || row >= m_clips.size()) return;
    m_durationSpin->blockSignals(true);
    m_durationSpin->setValue(m_clips[row].durationMs);
    m_durationSpin->blockSignals(false);
    int acc = 0;
    for (int i = 0; i < row; ++i) acc += m_clips[i].durationMs;
    m_currentMs = acc;
    m_scrubSlider->blockSignals(true);
    m_scrubSlider->setValue(m_currentMs);
    m_scrubSlider->blockSignals(false);
    refreshCurrentFrame();
}

void AnimaticDialog::handleDurationChanged(int ms)
{
    const int row = m_clipList->currentRow();
    if (row < 0 || row >= m_clips.size()) return;
    m_clips[row].durationMs = ms;
    m_clipList->item(row)->setText(QStringLiteral("#%1  %2  (%3 ms)").arg(row + 1).arg(m_clips[row].label).arg(ms));
    m_scrubSlider->blockSignals(true);
    m_scrubSlider->setRange(0, std::max(100, totalDurationMs()));
    m_scrubSlider->blockSignals(false);
    refreshCurrentFrame();
}

void AnimaticDialog::handleExportSequence()
{
    const bool wasPlaying = m_playing;
    if (wasPlaying) {
        m_playTimer->stop();
    }
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Select Folder for Animatic PNG Sequence"));
    if (dir.isEmpty()) {
        if (wasPlaying) m_playTimer->start();
        return;
    }
    QString err;
    const int frames = exportFrameSequence(m_doc, m_panel3DManager, m_clips, dir, 12, 960, 540, &err);
    if (wasPlaying) m_playTimer->start();
    if (frames > 0) {
        QMessageBox::information(this, QStringLiteral("Animatic Exported"),
            QStringLiteral("Exported %1 PNG frames + animatic_manifest.json to:\n%2").arg(frames).arg(dir));
    } else {
        QMessageBox::warning(this, QStringLiteral("Animatic Export Failed"), err);
    }
}

void AnimaticDialog::refreshCurrentFrame()
{
    const int tot = std::max(1, totalDurationMs());
    m_timeLabel->setText(QStringLiteral("%1s / %2s")
        .arg(m_currentMs / 1000.0, 0, 'f', 2).arg(tot / 1000.0, 0, 'f', 2));
    if (m_clips.isEmpty()) return;

    int acc = 0;
    int clipIdx = m_clips.size() - 1;
    qreal t01 = 0.0;
    for (int i = 0; i < m_clips.size(); ++i) {
        const int d = std::max(100, m_clips[i].durationMs);
        if (m_currentMs < acc + d || i == m_clips.size() - 1) {
            clipIdx = i;
            t01 = static_cast<qreal>(m_currentMs - acc) / static_cast<qreal>(d);
            break;
        }
        acc += d;
    }

    const QImage frame = renderFrame(m_doc, m_panel3DManager, m_clips[clipIdx], t01, 640, 360);
    const QSize box = m_previewLabel->contentsRect().size();
    if (box.isEmpty()) return;
    m_previewLabel->setPixmap(QPixmap::fromImage(frame).scaled(
        box, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
