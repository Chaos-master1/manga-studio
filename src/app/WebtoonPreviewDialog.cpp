#include "WebtoonPreviewDialog.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "WebtoonExporter.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace
{

constexpr int kMobileWidthPx = 390;
constexpr int kWebtoonRefWidthPx = 800;
constexpr int kMaxExportSliceHeightPx = 1280;

} // namespace

WebtoonPreviewDialog::WebtoonPreviewDialog(
    StudioSession *session,
    Panel3DManager *panel3DManager,
    QWidget *parent)
    : QDialog(parent)
    , m_session(session)
    , m_panel3DManager(panel3DManager)
    , m_scrollTimer(new QTimer(this))
{
    setWindowTitle(QStringLiteral("Webtoon Smartphone Pacing Simulator (390px Naver / Tapas Viewport)"));
    resize(560, 860);
    buildUi();

    m_scrollTimer->setInterval(33);
    connect(m_scrollTimer, &QTimer::timeout, this, &WebtoonPreviewDialog::advanceAutoScroll);

    rebuildMobileStrip();
}

WebtoonPreviewDialog::~WebtoonPreviewDialog() = default;

void WebtoonPreviewDialog::buildUi()
{
    auto *rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(12, 12, 12, 12);
    rootLay->setSpacing(10);

    /* Top Pacing Controls & Slice Info */
    auto *ctrlBar = new QHBoxLayout();
    m_autoScrollBtn = new QPushButton(QStringLiteral("Play Auto-Scroll"), this);
    m_autoScrollBtn->setCheckable(true);
    m_autoScrollBtn->setProperty("accent", true);
    m_speedCombo = new QComboBox(this);
    m_speedCombo->addItem(QStringLiteral("Slow (Reader)"), 3);
    m_speedCombo->addItem(QStringLiteral("Normal (Pacing)"), 6);
    m_speedCombo->addItem(QStringLiteral("Fast (Skim)"), 11);
    m_speedCombo->setCurrentIndex(1);
    m_cutGuidesCheck = new QCheckBox(QStringLiteral("Show 1280px Slice Cut Guides"), this);
    m_cutGuidesCheck->setChecked(true);
    auto *exportBtn = new QPushButton(QStringLiteral("Export Slices..."), this);

    ctrlBar->addWidget(m_autoScrollBtn);
    ctrlBar->addWidget(m_speedCombo);
    ctrlBar->addWidget(m_cutGuidesCheck, 1);
    ctrlBar->addWidget(exportBtn);
    rootLay->addLayout(ctrlBar);

    m_statsLabel = new QLabel(QStringLiteral("Preparing mobile strip..."), this);
    m_statsLabel->setStyleSheet(QStringLiteral(
        "QLabel { background: #141821; border: 1px solid #2b3242; border-radius: 6px; padding: 6px 10px; color: #e4e8f0; font-weight: 600; }"));
    rootLay->addWidget(m_statsLabel);

    /* Centered Dark Smartphone Bezel */
    auto *centerWrap = new QHBoxLayout();
    centerWrap->addStretch(1);

    auto *phoneChassis = new QFrame(this);
    phoneChassis->setObjectName(QStringLiteral("WebtoonPhoneChassis"));
    phoneChassis->setFixedWidth(kMobileWidthPx + 28);
    phoneChassis->setStyleSheet(QStringLiteral(
        "#WebtoonPhoneChassis { background: #0b0d12; border: 3px solid #2b3344; border-radius: 30px; }"));
    auto *phoneLay = new QVBoxLayout(phoneChassis);
    phoneLay->setContentsMargins(10, 12, 10, 12);
    phoneLay->setSpacing(6);

    /* Smartphone Top Notch & Status Bar */
    auto *statusBar = new QHBoxLayout();
    auto *timeLbl = new QLabel(QStringLiteral("9:41"), phoneChassis);
    timeLbl->setStyleSheet(QStringLiteral("color: #eef1f6; font-weight: 700; font-size: 8.5pt;"));
    auto *notch = new QFrame(phoneChassis);
    notch->setFixedSize(96, 16);
    notch->setStyleSheet(QStringLiteral("background: #171b24; border-radius: 8px; border: 1px solid #2c3547;"));
    m_scrollProgressLabel = new QLabel(QStringLiteral("0%"), phoneChassis);
    m_scrollProgressLabel->setStyleSheet(QStringLiteral("color: #38bdf8; font-weight: 700; font-size: 8.5pt;"));
    statusBar->addWidget(timeLbl);
    statusBar->addStretch(1);
    statusBar->addWidget(notch);
    statusBar->addStretch(1);
    statusBar->addWidget(m_scrollProgressLabel);
    phoneLay->addLayout(statusBar);

    m_phoneScroll = new QScrollArea(phoneChassis);
    m_phoneScroll->setWidgetResizable(false);
    m_phoneScroll->setFixedSize(kMobileWidthPx, 650);
    m_phoneScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_phoneScroll->setStyleSheet(QStringLiteral("QScrollArea { background: #ffffff; border: 1px solid #222836; border-radius: 8px; }"));
    m_stripLabel = new QLabel(m_phoneScroll);
    m_stripLabel->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    m_phoneScroll->setWidget(m_stripLabel);
    phoneLay->addWidget(m_phoneScroll);

    auto *homeBar = new QFrame(phoneChassis);
    homeBar->setFixedSize(110, 4);
    homeBar->setStyleSheet(QStringLiteral("background: #3d465a; border-radius: 2px;"));
    auto *homeRow = new QHBoxLayout();
    homeRow->addStretch(1);
    homeRow->addWidget(homeBar);
    homeRow->addStretch(1);
    phoneLay->addLayout(homeRow);

    centerWrap->addWidget(phoneChassis);
    centerWrap->addStretch(1);
    rootLay->addLayout(centerWrap, 1);

    connect(m_autoScrollBtn, &QPushButton::toggled, this, &WebtoonPreviewDialog::toggleAutoScroll);
    connect(m_cutGuidesCheck, &QCheckBox::toggled, this, [this](bool) {
        if (m_stripLabel && !m_mobileStrip.isNull()) {
            m_stripLabel->setPixmap(QPixmap::fromImage(stripImageWithGuides()));
        }
    });
    connect(exportBtn, &QPushButton::clicked, this, &WebtoonPreviewDialog::exportSmartSlices);
    connect(m_phoneScroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        const int maxV = m_phoneScroll->verticalScrollBar()->maximum();
        const int pct = (maxV > 0) ? qRound((static_cast<double>(val) / maxV) * 100.0) : 100;
        if (m_scrollProgressLabel) {
            m_scrollProgressLabel->setText(QStringLiteral("%1%").arg(pct));
        }
    });
}

void WebtoonPreviewDialog::rebuildMobileStrip()
{
    if (!m_session) {
        return;
    }
    const ProjectDocument &doc = m_session->document();
    const int pageGapMobile = 16;
    const int pageHeightMobile = qRound(kMobileWidthPx * (364.0 / 257.0));
    const int pageCount = std::max<int>(1, static_cast<int>(doc.pages.size()));
    const int totalMobileH = pageCount * pageHeightMobile + (pageCount - 1) * pageGapMobile;

    QImage strip(kMobileWidthPx, std::max(200, totalMobileH), QImage::Format_RGBA8888);
    strip.fill(Qt::white);

    int wordCount = 0;
    QPainter p(&strip);
    p.setRenderHint(QPainter::Antialiasing, true);
    PageRenderOptions opts;
    opts.panel3DManager = m_panel3DManager;
    opts.screentoneLibrary = m_session->screentoneLibrary();
    opts.balloonStyleLibrary = m_session->balloonStyleLibrary();
    opts.textStyleLibrary = m_session->textStyleLibrary();
    opts.forExport = true;
    opts.burnText = true;
    opts.showGuidesAndMeta = false;

    int y = 0;
    for (int i = 0; i < doc.pages.size(); ++i) {
        const PageNode &pg = doc.pages[i];
        PageRenderer::renderPage(p, pg, QRectF(0.0, y, kMobileWidthPx, pageHeightMobile), opts);
        for (const PanelNode &pn : pg.panels) {
            for (const SpeechBalloonNode &bn : pn.balloons) {
                if (!bn.text.trimmed().isEmpty()) {
                    wordCount += bn.text.split(QLatin1Char(' '), Qt::SkipEmptyParts).size();
                }
            }
        }
        y += pageHeightMobile + pageGapMobile;
    }
    p.end();

    m_mobileStrip = std::move(strip);
    const double toExportScale = static_cast<double>(kWebtoonRefWidthPx) / static_cast<double>(kMobileWidthPx);
    m_stitchedHeightPx = qRound(m_mobileStrip.height() * toExportScale);
    m_sliceCount = std::max(1, static_cast<int>(std::ceil(static_cast<double>(m_stitchedHeightPx) / kMaxExportSliceHeightPx)));

    const int cutMobileStep = std::max(120, qRound(kMaxExportSliceHeightPx / toExportScale));
    m_sliceCutYMobilePx.clear();
    for (int cutY = cutMobileStep; cutY < m_mobileStrip.height(); cutY += cutMobileStep) {
        m_sliceCutYMobilePx.append(cutY);
    }

    /* Pacing read-time estimate: ~0.011s per 800px vertical scroll pixel + 0.28s per dialogue word */
    m_estimatedReadSeconds = std::max(4, qRound(m_stitchedHeightPx * 0.011 + wordCount * 0.28));

    if (m_statsLabel) {
        m_statsLabel->setText(QStringLiteral("Pages: %1  |  800px Height: %2px  |  Slices: %3 (max 1280px)  |  Est. Read Time: ~%4s (%5 words)")
            .arg(doc.pages.size())
            .arg(m_stitchedHeightPx)
            .arg(m_sliceCount)
            .arg(m_estimatedReadSeconds)
            .arg(wordCount));
    }

    if (m_stripLabel) {
        const QImage display = stripImageWithGuides();
        m_stripLabel->setFixedSize(display.size());
        m_stripLabel->setPixmap(QPixmap::fromImage(display));
    }
}

QImage WebtoonPreviewDialog::stripImageWithGuides() const
{
    if (m_mobileStrip.isNull()) {
        return {};
    }
    if (!m_cutGuidesCheck || !m_cutGuidesCheck->isChecked()) {
        return m_mobileStrip;
    }
    QImage out = m_mobileStrip.copy();
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen cutPen(QColor(220, 61, 52, 235), 2.0, Qt::DashLine);
    QFont tagFont = p.font();
    tagFont.setPointSize(7);
    tagFont.setBold(true);
    p.setFont(tagFont);

    int sliceIdx = 1;
    for (int cutY : m_sliceCutYMobilePx) {
        p.setPen(cutPen);
        p.drawLine(0, cutY, out.width(), cutY);
        const QRectF badge(out.width() - 122, cutY - 18, 116, 16);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(220, 61, 52, 225));
        p.drawRoundedRect(badge, 4.0, 4.0);
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, QStringLiteral("SLICE %1 CUT").arg(sliceIdx++));
    }
    p.end();
    return out;
}

void WebtoonPreviewDialog::toggleAutoScroll(bool enabled)
{
    if (enabled) {
        m_scrollTimer->start();
        if (m_autoScrollBtn) m_autoScrollBtn->setText(QStringLiteral("Pause Scroll"));
    } else {
        m_scrollTimer->stop();
        if (m_autoScrollBtn) m_autoScrollBtn->setText(QStringLiteral("Play Auto-Scroll"));
    }
}

void WebtoonPreviewDialog::advanceAutoScroll()
{
    if (!m_phoneScroll) return;
    QScrollBar *sb = m_phoneScroll->verticalScrollBar();
    const int step = m_speedCombo ? m_speedCombo->currentData().toInt() : 6;
    if (sb->value() + step >= sb->maximum()) {
        sb->setValue(sb->maximum());
        if (m_autoScrollBtn) m_autoScrollBtn->setChecked(false);
        return;
    }
    sb->setValue(sb->value() + step);
}

void WebtoonPreviewDialog::exportSmartSlices()
{
    if (!m_session) return;
    const QString outDir = QFileDialog::getExistingDirectory(
        this,
        QStringLiteral("Export Webtoon 800px Smart Slices"),
        QString());
    if (outDir.isEmpty()) {
        return;
    }
    const WebtoonExportResult res = WebtoonExporter::exportVerticalStrip(m_session, m_panel3DManager, outDir);
    if (res.success) {
        QMessageBox::information(
            this,
            QStringLiteral("Webtoon Export"),
            QStringLiteral("Exported %1 smart-cut JPEG slice(s) (%2px height) to:\n%3")
                .arg(res.sliceCount)
                .arg(res.totalStitchedHeight)
                .arg(outDir));
    } else {
        QMessageBox::warning(this, QStringLiteral("Webtoon Export"), res.errorMessage);
    }
}
