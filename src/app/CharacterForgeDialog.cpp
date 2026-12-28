#include "CharacterForgeDialog.h"
#include "Panel3DManager.h"
#include "../render3d/MeshSculptKernel.h"
#include "../render3d/VrmExporter.h"
#include "../render3d/WicImageCodec.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QSlider>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

/* ───────────────────────────────────────────────────────────────────────────
 * DnaBlendTriangleWidget
 * ─────────────────────────────────────────────────────────────────────────── */
DnaBlendTriangleWidget::DnaBlendTriangleWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("dnaBlendTriangle"));
    setMinimumSize(280, 210);
    setCursor(Qt::CrossCursor);
}

void DnaBlendTriangleWidget::setWeights(float wa, float wb, float wc)
{
    const float sum = std::max(1e-5f, std::max(0.0f, wa) + std::max(0.0f, wb) + std::max(0.0f, wc));
    m_wa = std::max(0.0f, wa) / sum;
    m_wb = std::max(0.0f, wb) / sum;
    m_wc = std::max(0.0f, wc) / sum;
    update();
}

void DnaBlendTriangleWidget::weights(float &wa, float &wb, float &wc) const
{
    wa = m_wa;
    wb = m_wb;
    wc = m_wc;
}

QPolygonF DnaBlendTriangleWidget::trianglePolygon() const
{
    const double w = width();
    const double h = height();
    const double padX = 48.0;
    const double padTop = 30.0;
    const double padBot = 32.0;
    return QPolygonF{
        QPointF(w * 0.5, padTop),
        QPointF(padX, h - padBot),
        QPointF(w - padX, h - padBot)
    };
}

void DnaBlendTriangleWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    p.fillRect(rect(), QColor(20, 22, 28));

    const QPolygonF tri = trianglePolygon();
    const QPointF pA = tri[0];
    const QPointF pB = tri[1];
    const QPointF pC = tri[2];

    QLinearGradient bg(pA, (pB + pC) * 0.5);
    bg.setColorAt(0.0, QColor(42, 48, 66));
    bg.setColorAt(1.0, QColor(28, 30, 38));
    p.setBrush(bg);
    p.setPen(QPen(QColor(86, 94, 114), 1.6));
    p.drawPolygon(tri);

    /* Subtle internal barycentric grid lines */
    p.setPen(QPen(QColor(255, 255, 255, 26), 1.0, Qt::DashLine));
    for (double t : {0.25, 0.50, 0.75}) {
        p.drawLine(pA * (1.0 - t) + pB * t, pA * (1.0 - t) + pC * t);
        p.drawLine(pB * (1.0 - t) + pA * t, pB * (1.0 - t) + pC * t);
        p.drawLine(pC * (1.0 - t) + pA * t, pC * (1.0 - t) + pB * t);
    }

    /* Vertex labels */
    QFont lf = font();
    lf.setBold(true);
    lf.setPointSize(9);
    p.setFont(lf);
    p.setPen(QColor(232, 236, 245));
    p.drawText(QRectF(pA.x() - 75, pA.y() - 24, 150, 20), Qt::AlignCenter, QStringLiteral("Seinen Sharp"));
    p.drawText(QRectF(pB.x() - 48, pB.y() + 6, 110, 20), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Shonen Hero"));
    p.drawText(QRectF(pC.x() - 62, pC.y() + 6, 110, 20), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("Shojo Delicate"));

    /* Active glowing crimson DNA puck */
    const QPointF puck = pA * static_cast<double>(m_wa)
                       + pB * static_cast<double>(m_wb)
                       + pC * static_cast<double>(m_wc);
    p.setPen(QPen(QColor(224, 62, 82, 120), 1.2));
    p.drawLine(pA, puck);
    p.drawLine(pB, puck);
    p.drawLine(pC, puck);

    QRadialGradient glow(puck, 18.0);
    glow.setColorAt(0.0, QColor(236, 68, 92, 210));
    glow.setColorAt(1.0, QColor(236, 68, 92, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(puck, 18.0, 18.0);

    p.setBrush(QColor(224, 52, 74));
    p.setPen(QPen(QColor(255, 245, 246), 2.0));
    p.drawEllipse(puck, 7.5, 7.5);
}

void DnaBlendTriangleWidget::updateFromPoint(const QPointF &pos)
{
    const QPolygonF tri = trianglePolygon();
    const QPointF pA = tri[0], pB = tri[1], pC = tri[2];
    const double det = (pB.y() - pC.y()) * (pA.x() - pC.x()) + (pC.x() - pB.x()) * (pA.y() - pC.y());
    if (std::abs(det) < 1e-6) return;
    float wa = static_cast<float>(((pB.y() - pC.y()) * (pos.x() - pC.x()) + (pC.x() - pB.x()) * (pos.y() - pC.y())) / det);
    float wb = static_cast<float>(((pC.y() - pA.y()) * (pos.x() - pC.x()) + (pA.x() - pC.x()) * (pos.y() - pC.y())) / det);
    float wc = 1.0f - wa - wb;
    wa = std::max(0.0f, wa);
    wb = std::max(0.0f, wb);
    wc = std::max(0.0f, wc);
    const float sum = std::max(1e-5f, wa + wb + wc);
    m_wa = wa / sum;
    m_wb = wb / sum;
    m_wc = wc / sum;
    update();
    Q_EMIT weightsChanged(m_wa, m_wb, m_wc);
}

void DnaBlendTriangleWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        updateFromPoint(event->position());
    }
}

void DnaBlendTriangleWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        updateFromPoint(event->position());
    }
}

void DnaBlendTriangleWidget::mouseReleaseEvent(QMouseEvent *)
{
    m_dragging = false;
}

/* ───────────────────────────────────────────────────────────────────────────
 * ForgeViewportWidget
 * ─────────────────────────────────────────────────────────────────────────── */
ForgeViewportWidget::ForgeViewportWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("forgeViewport"));
    setMinimumSize(460, 560);
    setMouseTracking(true);
    setCursor(Qt::OpenHandCursor);
}

void ForgeViewportWidget::setImage(const QImage &img)
{
    m_image = img;
    update();
}

void ForgeViewportWidget::setCameraAngles(float yawDeg, float pitchDeg, float distance)
{
    m_yawDeg = yawDeg;
    m_pitchDeg = pitchDeg;
    m_distance = distance;
}

void ForgeViewportWidget::setSculptMode(bool enabled)
{
    m_sculptMode = enabled;
    setCursor(enabled ? Qt::CrossCursor : Qt::OpenHandCursor);
    update();
}

void ForgeViewportWidget::setSculptBrushRadiusPx(float r)
{
    m_sculptRadiusPx = std::clamp(r, 12.0f, 120.0f);
    update();
}

QRect ForgeViewportWidget::imageTargetRect() const
{
    if (m_image.isNull()) return rect().adjusted(6, 6, -6, -6);
    const QSize fitted = m_image.size().scaled(size() - QSize(12, 12), Qt::KeepAspectRatio);
    return QRect((width() - fitted.width()) / 2, (height() - fitted.height()) / 2, fitted.width(), fitted.height());
}

void ForgeViewportWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.fillRect(rect(), QColor(18, 20, 26));

    if (m_image.isNull()) {
        p.setPen(QColor(170, 178, 194));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Initializing 3D Character Forge Viewport..."));
        return;
    }
    const QRect target = imageTargetRect();
    p.drawImage(target, m_image);
    p.setPen(QPen(m_sculptMode ? QColor(235, 75, 95) : QColor(68, 76, 94), m_sculptMode ? 1.8 : 1.0));
    p.drawRect(target.adjusted(0, 0, -1, -1));

    if (m_sculptMode) {
        p.fillRect(QRect(target.left() + 8, target.top() + 8, 210, 22), QColor(18, 20, 28, 220));
        p.setPen(QColor(255, 130, 145));
        p.drawText(QRect(target.left() + 14, target.top() + 8, 200, 22), Qt::AlignVCenter,
            QStringLiteral("SCULPT MODE · L-Drag / R-Orbit"));
        if (m_hoverActive && target.contains(m_hoverPos.toPoint())) {
            p.setPen(QPen(QColor(64, 220, 255, 220), 1.6));
            p.setBrush(QColor(64, 220, 255, 28));
            p.drawEllipse(m_hoverPos, m_sculptRadiusPx, m_sculptRadiusPx);
        }
    }
}

void ForgeViewportWidget::mousePressEvent(QMouseEvent *event)
{
    m_hoverPos = event->position();
    m_hoverActive = true;
    if (m_sculptMode && event->button() == Qt::LeftButton) {
        m_sculptDragging = true;
        m_lastPos = event->position();
        const QRect t = imageTargetRect();
        if (t.width() > 4 && t.height() > 4) {
            const QPointF n((event->position().x() - t.left()) / t.width(),
                            (event->position().y() - t.top()) / t.height());
            Q_EMIT sculptStrokeAt(n, n, true);
        }
        return;
    }
    if (event->button() == Qt::LeftButton || event->button() == Qt::RightButton) {
        m_dragging = true;
        m_lastPos = event->position();
        setCursor(Qt::ClosedHandCursor);
    }
}

void ForgeViewportWidget::mouseMoveEvent(QMouseEvent *event)
{
    m_hoverPos = event->position();
    m_hoverActive = true;
    if (m_sculptDragging) {
        const QRect t = imageTargetRect();
        if (t.width() > 4 && t.height() > 4) {
            const QPointF n0((m_lastPos.x() - t.left()) / t.width(),
                             (m_lastPos.y() - t.top()) / t.height());
            const QPointF n1((event->position().x() - t.left()) / t.width(),
                             (event->position().y() - t.top()) / t.height());
            m_lastPos = event->position();
            if ((n1 - n0).manhattanLength() > 0.002) {
                Q_EMIT sculptStrokeAt(n0, n1, false);
            }
        }
        update();
        return;
    }
    if (!m_dragging) {
        if (m_sculptMode) update();
        return;
    }
    const QPointF delta = event->position() - m_lastPos;
    m_lastPos = event->position();
    m_yawDeg = std::clamp(m_yawDeg + static_cast<float>(delta.x()) * 0.65f, -180.0f, 180.0f);
    m_pitchDeg = std::clamp(m_pitchDeg + static_cast<float>(delta.y()) * 0.45f, -45.0f, 45.0f);
    Q_EMIT cameraDragged(m_yawDeg, m_pitchDeg, m_distance);
}

void ForgeViewportWidget::mouseReleaseEvent(QMouseEvent *)
{
    if (m_sculptDragging) {
        m_sculptDragging = false;
        Q_EMIT sculptStrokeEnded();
    }
    m_dragging = false;
    setCursor(m_sculptMode ? Qt::CrossCursor : Qt::OpenHandCursor);
}

void ForgeViewportWidget::leaveEvent(QEvent *)
{
    m_hoverActive = false;
    if (m_sculptMode) update();
}

void ForgeViewportWidget::wheelEvent(QWheelEvent *event)
{
    const float delta = static_cast<float>(event->angleDelta().y()) / 120.0f;
    m_distance = std::clamp(m_distance - delta * 0.14f, 0.55f, 3.4f);
    Q_EMIT cameraDragged(m_yawDeg, m_pitchDeg, m_distance);
}

/* ───────────────────────────────────────────────────────────────────────────
 * CharacterForgeDialog
 * ─────────────────────────────────────────────────────────────────────────── */
CharacterForgeDialog::CharacterForgeDialog(
    Panel3DManager *mgr,
    const Render3D::AnimeParametricParams &initialParams,
    QWidget *parent)
    : QDialog(parent)
    , m_panel3DManager(mgr)
    , m_params(initialParams)
    , m_basePresetParams(Render3D::AnimeCharacterBuilder::presetParams(initialParams.presetName))
{
    setObjectName(QStringLiteral("characterForgeDialog"));
    setWindowTitle(QStringLiteral("Crow Character Forge — Parametric 3D Anime Studio"));
    resize(1380, 860);
    setStyleSheet(QStringLiteral(
        "QDialog { background: #14161c; color: #eef1f6; }"
        "QTabWidget::pane { border: 1px solid #2c313d; background: #1a1d26; }"
        "QTabBar::tab { background: #222632; color: #b8c2d4; padding: 7px 14px; border: 1px solid #2c313d; border-bottom: none; }"
        "QTabBar::tab:selected { background: #1a1d26; color: #ffffff; border-top: 2px solid #dc354a; font-weight: bold; }"
        "QGroupBox { border: 1px solid #2d3340; border-radius: 5px; margin-top: 10px; padding-top: 8px; color: #cfd8e8; font-weight: bold; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }"
        "QPushButton { background: #262b38; color: #edf1f7; border: 1px solid #384052; border-radius: 4px; padding: 5px 10px; }"
        "QPushButton:hover { background: #31384a; border-color: #dc354a; }"
        "QPushButton:checked { background: #b8293d; border-color: #f05a6e; color: #ffffff; font-weight: bold; }"
        "QComboBox { background: #222632; color: #eef1f6; border: 1px solid #384052; border-radius: 4px; padding: 4px 8px; }"
        "QLabel { color: #d6dde8; }"
        "QCheckBox { color: #dde3ee; spacing: 6px; }"
        "QScrollArea { border: none; background: transparent; }"
    ));

    m_debounceTimer = new QTimer(this);
    m_debounceTimer->setSingleShot(true);
    m_debounceTimer->setInterval(30);
    connect(m_debounceTimer, &QTimer::timeout, this, &CharacterForgeDialog::rebuildAndRender);

    buildUi();
    syncWidgetsFromParams();
    rebuildAndRender();
}

CharacterForgeDialog::~CharacterForgeDialog()
{
    m_renderer.shutdown();
    m_d3d.shutdown();
}

QString CharacterForgeDialog::resultUri() const
{
    return Render3D::AnimeCharacterBuilder::toUri(m_params);
}

void CharacterForgeDialog::setParams(const Render3D::AnimeParametricParams &params)
{
    m_params = params;
    m_hasSculptEdits = false;
    m_sculptUndoStack.clear();
    m_basePresetParams = Render3D::AnimeCharacterBuilder::presetParams(params.presetName);
    syncWidgetsFromParams();
    rebuildAndRender();
}

void CharacterForgeDialog::setExpression(const QString &exprName)
{
    m_activeExpression = exprName;
    if (m_exprCombo) {
        const int idx = m_exprCombo->findText(exprName, Qt::MatchFixedString);
        if (idx >= 0) m_exprCombo->setCurrentIndex(idx);
    }
    rebuildAndRender();
}

void CharacterForgeDialog::setRenderStyle(Render3D::LtStyleMode mode, bool clay)
{
    m_styleMode = mode;
    m_clayPreview = clay;
    rebuildAndRender();
}

void CharacterForgeDialog::setCameraFraming(const QString &framing)
{
    m_cameraFraming = framing;
    if (framing == QLatin1String("Face")) {
        m_camYawDeg = 8.0f; m_camPitchDeg = 2.0f; m_camDist = 0.78f;
        m_camTargetOffset = QVector3D(0.0f, 0.02f, 0.0f);
    } else if (framing == QLatin1String("Bust")) {
        m_camYawDeg = 14.0f; m_camPitchDeg = 2.0f; m_camDist = 1.42f;
        m_camTargetOffset = QVector3D(0.0f, 0.07f, 0.0f);
    } else if (framing == QLatin1String("3/4")) {
        m_camYawDeg = 32.0f; m_camPitchDeg = 6.0f; m_camDist = 1.95f;
        m_camTargetOffset = QVector3D(0.0f, -0.10f, 0.0f);
    } else if (framing == QLatin1String("Full Body")) {
        m_camYawDeg = 14.0f; m_camPitchDeg = 4.0f; m_camDist = 2.85f;
        m_camTargetOffset = QVector3D(0.0f, 0.0f, 0.0f);
    } else if (framing == QLatin1String("Profile")) {
        m_camYawDeg = 82.0f; m_camPitchDeg = 2.0f; m_camDist = 0.90f;
        m_camTargetOffset = QVector3D(0.0f, 0.02f, 0.0f);
    }
    if (m_viewport) m_viewport->setCameraAngles(m_camYawDeg, m_camPitchDeg, m_camDist);
    rebuildAndRender();
}

QWidget *CharacterForgeDialog::makeSliderRow(
    const QString &label,
    float *target,
    float minVal,
    float maxVal,
    int steps,
    QList<std::function<void()>> &syncList,
    const QString &suffix)
{
    auto *row = new QWidget(this);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 1, 0, 1);
    auto *lbl = new QLabel(label, row);
    lbl->setFixedWidth(136);
    auto *sl = new QSlider(Qt::Horizontal, row);
    sl->setRange(0, steps);
    auto *valLbl = new QLabel(row);
    valLbl->setFixedWidth(48);
    valLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    h->addWidget(lbl);
    h->addWidget(sl, 1);
    h->addWidget(valLbl);

    auto updateLabel = [valLbl, suffix](float v) {
        valLbl->setText(QString::number(v, 'f', suffix.isEmpty() ? 2 : 1) + suffix);
    };

    syncList.append([this, sl, target, minVal, maxVal, steps, updateLabel]() {
        const float t = std::clamp((*target - minVal) / std::max(1e-5f, maxVal - minVal), 0.0f, 1.0f);
        sl->blockSignals(true);
        sl->setValue(qRound(t * steps));
        sl->blockSignals(false);
        updateLabel(*target);
    });

    connect(sl, &QSlider::valueChanged, this, [this, target, minVal, maxVal, steps, updateLabel](int iv) {
        if (m_syncing) return;
        const float v = minVal + (maxVal - minVal) * (static_cast<float>(iv) / static_cast<float>(steps));
        *target = v;
        updateLabel(v);
        scheduleRebuild();
    });
    return row;
}

QWidget *CharacterForgeDialog::makeColorRow(
    const QString &label,
    QColor *target,
    QList<std::function<void()>> &syncList)
{
    auto *row = new QWidget(this);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 2, 0, 2);
    auto *lbl = new QLabel(label, row);
    lbl->setFixedWidth(136);
    auto *btn = new QPushButton(target->name(QColor::HexRgb), row);
    h->addWidget(lbl);
    h->addWidget(btn, 1);

    auto paintBtn = [btn](const QColor &c) {
        const QString fg = (c.lightness() > 135) ? QStringLiteral("#111318") : QStringLiteral("#f6f8fc");
        btn->setText(c.name(QColor::HexRgb));
        btn->setStyleSheet(QStringLiteral("background: %1; color: %2; border: 1px solid #556078; font-weight: bold;")
            .arg(c.name(QColor::HexRgb), fg));
    };

    syncList.append([target, paintBtn]() { paintBtn(*target); });

    connect(btn, &QPushButton::clicked, this, [this, target, paintBtn]() {
        const QColor c = QColorDialog::getColor(*target, this);
        if (c.isValid()) {
            *target = c;
            paintBtn(c);
            scheduleRebuild();
        }
    });
    return row;
}

QWidget *CharacterForgeDialog::buildDnaTab()
{
    auto *w = new QWidget(this);
    auto *lay = new QVBoxLayout(w);

    auto *dnaBox = new QGroupBox(QStringLiteral("Interactive Archetype DNA Blender"), w);
    auto *dnaLay = new QVBoxLayout(dnaBox);
    m_dnaTriangle = new DnaBlendTriangleWidget(dnaBox);
    dnaLay->addWidget(m_dnaTriangle);
    auto *randBtn = new QPushButton(QStringLiteral("Randomize DNA"), dnaBox);
    connect(randBtn, &QPushButton::clicked, this, &CharacterForgeDialog::handleRandomizeDna);
    dnaLay->addWidget(randBtn);
    connect(m_dnaTriangle, &DnaBlendTriangleWidget::weightsChanged, this, &CharacterForgeDialog::handleDnaBlend);
    lay->addWidget(dnaBox);

    auto *presetBox = new QGroupBox(QStringLiteral("Flagship Archetype Presets (7)"), w);
    auto *grid = new QGridLayout(presetBox);
    const QStringList names = Render3D::AnimeCharacterBuilder::presetNames();
    const QStringList labels = {
        QStringLiteral("Shonen Hero"),
        QStringLiteral("Shojo Lead"),
        QStringLiteral("Ronin"),
        QStringLiteral("Cyber Rival"),
        QStringLiteral("Chibi Mascot"),
        QStringLiteral("Seinen Detective"),
        QStringLiteral("Noir Antagonist")
    };
    for (int i = 0; i < names.size(); ++i) {
        const QString pName = names[i];
        const QString lbl = (i < labels.size()) ? labels[i] : pName;
        auto *btn = new QPushButton(lbl, presetBox);
        btn->setMinimumHeight(34);
        connect(btn, &QPushButton::clicked, this, [this, pName]() {
            m_params = Render3D::AnimeCharacterBuilder::presetParams(pName);
            m_basePresetParams = m_params;
            syncWidgetsFromParams();
            rebuildAndRender();
        });
        grid->addWidget(btn, i / 2, i % 2);
    }
    lay->addWidget(presetBox);
    lay->addStretch(1);
    return w;
}

QWidget *CharacterForgeDialog::buildFaceTab()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    auto *w = new QWidget(scroll);
    auto *lay = new QVBoxLayout(w);

    auto *cranBox = new QGroupBox(QStringLiteral("Cranium, Jaw && Features"), w);
    auto *cl = new QVBoxLayout(cranBox);
    cl->addWidget(makeSliderRow(QStringLiteral("Head Width"), &m_params.headWidth, 0.85f, 1.18f, 66, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Head Length"), &m_params.headLength, 0.85f, 1.18f, 66, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Jaw Sharpness"), &m_params.jawSharpness, 0.20f, 0.90f, 70, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Chin Length"), &m_params.chinLength, 0.0f, 1.0f, 100, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Cheekbone Fullness"), &m_params.cheekboneFullness, 0.0f, 1.0f, 100, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Forehead Height"), &m_params.foreheadHeight, 0.0f, 1.0f, 100, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Nose Bridge"), &m_params.noseBridgeHeight, 0.0f, 1.0f, 100, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Nose Tip Length"), &m_params.noseTipLength, 0.0f, 1.0f, 100, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Mouth Width"), &m_params.mouthWidth, 0.2f, 1.0f, 80, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Lip Fullness"), &m_params.lipFullness, 0.0f, 1.0f, 100, m_syncCallbacks));
    cl->addWidget(makeSliderRow(QStringLiteral("Ear Size"), &m_params.earSize, 0.70f, 1.45f, 75, m_syncCallbacks));
    lay->addWidget(cranBox);

    auto *eyeBox = new QGroupBox(QStringLiteral("3D Layered Eyes, Brows && Marks"), w);
    auto *el = new QVBoxLayout(eyeBox);
    el->addWidget(makeSliderRow(QStringLiteral("Eye Scale"), &m_params.eyeScale, 0.72f, 1.38f, 66, m_syncCallbacks));
    el->addWidget(makeSliderRow(QStringLiteral("Eye Tilt"), &m_params.eyeTiltDeg, -14.0f, 14.0f, 56, m_syncCallbacks, QStringLiteral("°")));
    el->addWidget(makeSliderRow(QStringLiteral("Eye Spacing"), &m_params.eyeSpacing, 0.82f, 1.22f, 80, m_syncCallbacks));
    el->addWidget(makeSliderRow(QStringLiteral("Eye Height"), &m_params.eyeHeight, 0.0f, 1.0f, 100, m_syncCallbacks));
    el->addWidget(makeSliderRow(QStringLiteral("Iris Scale"), &m_params.irisScale, 0.70f, 1.32f, 62, m_syncCallbacks));
    el->addWidget(makeSliderRow(QStringLiteral("Brow Thickness"), &m_params.browThickness, 0.2f, 1.0f, 80, m_syncCallbacks));
    el->addWidget(makeSliderRow(QStringLiteral("Brow Angle"), &m_params.browAngleDeg, -14.0f, 14.0f, 56, m_syncCallbacks, QStringLiteral("°")));
    el->addWidget(makeSliderRow(QStringLiteral("Under-Eye Fatigue"), &m_params.underEyeFatigue, 0.0f, 1.0f, 100, m_syncCallbacks));

    auto *scarRow = new QWidget(eyeBox);
    auto *sh = new QHBoxLayout(scarRow);
    sh->setContentsMargins(0, 2, 0, 2);
    auto *slbl = new QLabel(QStringLiteral("Scar / Mark"), scarRow);
    slbl->setFixedWidth(136);
    m_scarCombo = new QComboBox(scarRow);
    m_scarCombo->addItem(QStringLiteral("None"), static_cast<int>(Render3D::AnimeScarStyle::None));
    m_scarCombo->addItem(QStringLiteral("Cheek Cross"), static_cast<int>(Render3D::AnimeScarStyle::CheekCross));
    m_scarCombo->addItem(QStringLiteral("Eye Slash"), static_cast<int>(Render3D::AnimeScarStyle::EyeSlash));
    m_scarCombo->addItem(QStringLiteral("Bridge Bandage"), static_cast<int>(Render3D::AnimeScarStyle::BridgeBandage));
    sh->addWidget(slbl); sh->addWidget(m_scarCombo, 1);
    el->addWidget(scarRow);
    connect(m_scarCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_syncing) return;
        m_params.scarStyle = static_cast<Render3D::AnimeScarStyle>(m_scarCombo->currentData().toInt());
        scheduleRebuild();
    });

    el->addWidget(makeColorRow(QStringLiteral("Skin Tone"), &m_params.skinColor, m_syncCallbacks));
    el->addWidget(makeColorRow(QStringLiteral("Eye Iris Color"), &m_params.eyeColor, m_syncCallbacks));
    lay->addWidget(eyeBox);
    lay->addStretch(1);
    scroll->setWidget(w);
    return scroll;
}

QWidget *CharacterForgeDialog::buildBodyTab()
{
    auto *w = new QWidget(this);
    auto *lay = new QVBoxLayout(w);
    auto *box = new QGroupBox(QStringLiteral("Proportions && Anatomy DNA"), w);
    auto *bl = new QVBoxLayout(box);
    bl->addWidget(makeSliderRow(QStringLiteral("Height Scale"), &m_params.heightScale, 0.72f, 1.18f, 92, m_syncCallbacks));
    bl->addWidget(makeSliderRow(QStringLiteral("Head Ratio (Chibi)"), &m_params.headRatio, 0.86f, 1.48f, 62, m_syncCallbacks));
    bl->addWidget(makeSliderRow(QStringLiteral("Shoulder Width"), &m_params.shoulderWidth, 0.80f, 1.25f, 90, m_syncCallbacks));
    bl->addWidget(makeSliderRow(QStringLiteral("Limb Length"), &m_params.limbLength, 0.80f, 1.20f, 80, m_syncCallbacks));
    bl->addWidget(makeSliderRow(QStringLiteral("Musculature"), &m_params.bodyMusculature, 0.0f, 1.0f, 100, m_syncCallbacks));
    bl->addWidget(makeSliderRow(QStringLiteral("Waist Taper"), &m_params.waistTaper, 0.0f, 1.0f, 100, m_syncCallbacks));
    bl->addWidget(makeSliderRow(QStringLiteral("Chest Depth"), &m_params.chestDepth, 0.2f, 1.0f, 80, m_syncCallbacks));
    bl->addWidget(makeSliderRow(QStringLiteral("Hip Width"), &m_params.hipWidth, 0.82f, 1.24f, 84, m_syncCallbacks));
    lay->addWidget(box);
    lay->addStretch(1);
    return w;
}

QWidget *CharacterForgeDialog::buildHairTab()
{
    auto *w = new QWidget(this);
    auto *lay = new QVBoxLayout(w);
    auto *box = new QGroupBox(QStringLiteral("Anime Hair Salon"), w);
    auto *bl = new QVBoxLayout(box);

    auto *form = new QFormLayout();
    m_hairStyleCombo = new QComboBox(box);
    m_hairStyleCombo->addItem(QStringLiteral("Spiky Shonen"), static_cast<int>(Render3D::AnimeHairStyle::SpikyShonen));
    m_hairStyleCombo->addItem(QStringLiteral("Long Straight"), static_cast<int>(Render3D::AnimeHairStyle::LongStraight));
    m_hairStyleCombo->addItem(QStringLiteral("Bob Cut"), static_cast<int>(Render3D::AnimeHairStyle::BobCut));
    m_hairStyleCombo->addItem(QStringLiteral("Twin Tails"), static_cast<int>(Render3D::AnimeHairStyle::TwinTails));
    m_hairStyleCombo->addItem(QStringLiteral("Ponytail"), static_cast<int>(Render3D::AnimeHairStyle::Ponytail));
    m_hairStyleCombo->addItem(QStringLiteral("Wolf Cut Seinen"), static_cast<int>(Render3D::AnimeHairStyle::WolfCutSeinen));
    m_hairStyleCombo->addItem(QStringLiteral("Samurai Topknot"), static_cast<int>(Render3D::AnimeHairStyle::SamuraiTopknot));
    m_hairStyleCombo->addItem(QStringLiteral("Short Crop"), static_cast<int>(Render3D::AnimeHairStyle::ShortCrop));

    m_bangStyleCombo = new QComboBox(box);
    m_bangStyleCombo->addItem(QStringLiteral("Swept"), static_cast<int>(Render3D::AnimeBangStyle::Swept));
    m_bangStyleCombo->addItem(QStringLiteral("Full Fringe"), static_cast<int>(Render3D::AnimeBangStyle::FullFringe));
    m_bangStyleCombo->addItem(QStringLiteral("Center Part"), static_cast<int>(Render3D::AnimeBangStyle::CenterPart));
    m_bangStyleCombo->addItem(QStringLiteral("Curtain Bangs"), static_cast<int>(Render3D::AnimeBangStyle::CurtainBangs));
    m_bangStyleCombo->addItem(QStringLiteral("Hime Cut"), static_cast<int>(Render3D::AnimeBangStyle::HimeCut));

    form->addRow(QStringLiteral("Hair Style"), m_hairStyleCombo);
    form->addRow(QStringLiteral("Bang Style"), m_bangStyleCombo);
    bl->addLayout(form);

    connect(m_hairStyleCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_syncing) return;
        m_params.hairStyle = static_cast<Render3D::AnimeHairStyle>(m_hairStyleCombo->currentData().toInt());
        scheduleRebuild();
    });
    connect(m_bangStyleCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_syncing) return;
        m_params.bangStyle = static_cast<Render3D::AnimeBangStyle>(m_bangStyleCombo->currentData().toInt());
        scheduleRebuild();
    });

    bl->addWidget(makeSliderRow(QStringLiteral("Hair Length"), &m_params.hairLength, 0.65f, 1.45f, 80, m_syncCallbacks));
    bl->addWidget(makeSliderRow(QStringLiteral("Hair Volume"), &m_params.hairVolume, 0.75f, 1.40f, 65, m_syncCallbacks));
    m_ahogeCheck = new QCheckBox(QStringLiteral("Ahoge (Cowlick Tuft)"), box);
    bl->addWidget(m_ahogeCheck);
    connect(m_ahogeCheck, &QCheckBox::toggled, this, [this](bool v) {
        if (m_syncing) return;
        m_params.hasAhoge = v;
        scheduleRebuild();
    });
    bl->addWidget(makeColorRow(QStringLiteral("Base Hair Color"), &m_params.hairColor, m_syncCallbacks));
    bl->addWidget(makeColorRow(QStringLiteral("Highlight Color"), &m_params.hairHighlightColor, m_syncCallbacks));
    lay->addWidget(box);
    lay->addStretch(1);
    return w;
}

QWidget *CharacterForgeDialog::buildWardrobeTab()
{
    auto *w = new QWidget(this);
    auto *lay = new QVBoxLayout(w);
    auto *box = new QGroupBox(QStringLiteral("Wardrobe && Accessories"), w);
    auto *bl = new QVBoxLayout(box);

    auto *form = new QFormLayout();
    m_outfitCombo = new QComboBox(box);
    m_outfitCombo->addItem(QStringLiteral("School Blazer"), static_cast<int>(Render3D::AnimeOutfitStyle::SchoolBlazer));
    m_outfitCombo->addItem(QStringLiteral("Action Hoodie"), static_cast<int>(Render3D::AnimeOutfitStyle::ActionHoodie));
    m_outfitCombo->addItem(QStringLiteral("Samurai Haori"), static_cast<int>(Render3D::AnimeOutfitStyle::SamuraiHaori));
    m_outfitCombo->addItem(QStringLiteral("Cyber Jacket"), static_cast<int>(Render3D::AnimeOutfitStyle::CyberJacket));
    m_outfitCombo->addItem(QStringLiteral("Detective Trenchcoat"), static_cast<int>(Render3D::AnimeOutfitStyle::DetectiveTrenchcoat));
    m_outfitCombo->addItem(QStringLiteral("Tactical Armor"), static_cast<int>(Render3D::AnimeOutfitStyle::TacticalArmor));
    form->addRow(QStringLiteral("Outfit"), m_outfitCombo);
    bl->addLayout(form);
    connect(m_outfitCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_syncing) return;
        m_params.outfitStyle = static_cast<Render3D::AnimeOutfitStyle>(m_outfitCombo->currentData().toInt());
        scheduleRebuild();
    });

    auto *accGrid = new QGridLayout();
    m_skirtCheck = new QCheckBox(QStringLiteral("Pleated Skirt"), box);
    m_glassesCheck = new QCheckBox(QStringLiteral("3D Glasses"), box);
    m_scarfCheck = new QCheckBox(QStringLiteral("Flowing Scarf"), box);
    m_headbandCheck = new QCheckBox(QStringLiteral("Headband"), box);
    m_earringsCheck = new QCheckBox(QStringLiteral("Earrings"), box);
    m_capeCheck = new QCheckBox(QStringLiteral("SpringBone Cape"), box);
    accGrid->addWidget(m_skirtCheck, 0, 0);
    accGrid->addWidget(m_glassesCheck, 0, 1);
    accGrid->addWidget(m_scarfCheck, 1, 0);
    accGrid->addWidget(m_headbandCheck, 1, 1);
    accGrid->addWidget(m_earringsCheck, 2, 0);
    accGrid->addWidget(m_capeCheck, 2, 1);
    bl->addLayout(accGrid);

    auto wireChk = [this](QCheckBox *chk, bool *dst) {
        connect(chk, &QCheckBox::toggled, this, [this, dst](bool v) {
            if (m_syncing) return;
            *dst = v;
            scheduleRebuild();
        });
    };
    wireChk(m_skirtCheck, &m_params.useSkirt);
    wireChk(m_glassesCheck, &m_params.hasGlasses);
    wireChk(m_scarfCheck, &m_params.hasScarf);
    wireChk(m_headbandCheck, &m_params.hasHeadband);
    wireChk(m_earringsCheck, &m_params.hasEarrings);
    wireChk(m_capeCheck, &m_params.hasCape);

    bl->addWidget(makeColorRow(QStringLiteral("Primary Color"), &m_params.outfitPrimaryColor, m_syncCallbacks));
    bl->addWidget(makeColorRow(QStringLiteral("Secondary / Accent"), &m_params.outfitSecondaryColor, m_syncCallbacks));
    bl->addWidget(makeColorRow(QStringLiteral("Bottom / Pants"), &m_params.outfitBottomColor, m_syncCallbacks));
    lay->addWidget(box);
    lay->addStretch(1);
    return w;
}

void CharacterForgeDialog::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);

    auto *split = new QHBoxLayout();

    /* Left Pane (~58%): Live 3D Turntable Studio */
    auto *leftPane = new QVBoxLayout();
    auto *vpBar = new QHBoxLayout();
    for (const QString &fr : {QStringLiteral("Face"), QStringLiteral("Bust"), QStringLiteral("3/4"), QStringLiteral("Full Body"), QStringLiteral("Profile")}) {
        auto *b = new QPushButton(fr, this);
        connect(b, &QPushButton::clicked, this, [this, fr]() { setCameraFraming(fr); });
        vpBar->addWidget(b);
    }
    vpBar->addSpacing(8);
    auto *modeBg = new QButtonGroup(this);
    modeBg->setExclusive(true);
    auto addModeBtn = [&](const QString &label, Render3D::LtStyleMode mode, bool clay, bool checked) {
        auto *b = new QPushButton(label, this);
        b->setCheckable(true);
        b->setChecked(checked);
        modeBg->addButton(b);
        connect(b, &QPushButton::clicked, this, [this, mode, clay]() { setRenderStyle(mode, clay); });
        vpBar->addWidget(b);
    };
    addModeBtn(QStringLiteral("Webtoon"), Render3D::LtStyleMode::WebtoonColor, false, true);
    addModeBtn(QStringLiteral("Manga LT"), Render3D::LtStyleMode::MangaScreentone, false, false);
    addModeBtn(QStringLiteral("Grey"), Render3D::LtStyleMode::Greyscale, false, false);
    addModeBtn(QStringLiteral("Clay"), Render3D::LtStyleMode::Greyscale, true, false);
    leftPane->addLayout(vpBar);

    auto *vpSubBar = new QHBoxLayout();
    vpSubBar->addWidget(new QLabel(QStringLiteral("Expression:"), this));
    m_exprCombo = new QComboBox(this);
    m_exprCombo->addItems(Render3D::AnimeCharacterBuilder::supportedExpressions());
    connect(m_exprCombo, &QComboBox::currentTextChanged, this, [this](const QString &t) {
        if (m_syncing) return;
        m_activeExpression = t;
        rebuildAndRender();
    });
    vpSubBar->addWidget(m_exprCombo, 1);

    vpSubBar->addWidget(new QLabel(QStringLiteral("Hand Pose:"), this));
    m_handPoseCombo = new QComboBox(this);
    m_handPoseCombo->addItems({QStringLiteral("Relaxed"), QStringLiteral("Peace V"), QStringLiteral("Sword Grip"), QStringLiteral("Open Palm"), QStringLiteral("Pointing")});
    connect(m_handPoseCombo, &QComboBox::currentTextChanged, this, [this](const QString &t) {
        if (m_syncing) return;
        m_activeHandPose = t;
        rebuildAndRender();
    });
    vpSubBar->addWidget(m_handPoseCombo, 1);
    leftPane->addLayout(vpSubBar);

    m_viewport = new ForgeViewportWidget(this);
    connect(m_viewport, &ForgeViewportWidget::cameraDragged, this, [this](float yaw, float pitch, float dist) {
        m_camYawDeg = yaw;
        m_camPitchDeg = pitch;
        m_camDist = dist;
        scheduleRebuild();
    });
    connect(m_viewport, &ForgeViewportWidget::sculptStrokeAt, this, [this](QPointF n0, QPointF n1, bool isStart) {
        if (!isStart) {
            applyInteractiveSculptDrag(n0, n1, false);
        } else {
            if (!m_sculptedModel) {
                m_sculptedModel = std::make_shared<Render3D::VrmModel>(Render3D::AnimeCharacterBuilder::build(m_params));
                m_sculptBvh.buildFromModel(*m_sculptedModel);
            }
            std::vector<std::vector<QVector3D>> snap;
            if (!m_sculptedModel->meshes.empty()) {
                for (const auto &pr : m_sculptedModel->meshes[0].primitives) {
                    std::vector<QVector3D> pts;
                    pts.reserve(pr.vertices.size());
                    for (const auto &v : pr.vertices) pts.emplace_back(v.pos[0], v.pos[1], v.pos[2]);
                    snap.push_back(std::move(pts));
                }
            }
            if (m_sculptUndoStack.size() >= 20) m_sculptUndoStack.removeFirst();
            m_sculptUndoStack.append(std::move(snap));
            if (m_sculptUndoBtn) m_sculptUndoBtn->setEnabled(true);
        }
    });
    leftPane->addWidget(m_viewport, 1);

    m_statsLabel = new QLabel(QStringLiteral("Ready"), this);
    m_statsLabel->setStyleSheet(QStringLiteral("color: #9aa7bd; font-size: 11px; padding: 2px 4px;"));
    leftPane->addWidget(m_statsLabel);

    split->addLayout(leftPane, 58);

    /* Right Pane (~42%): Categorized MetaHuman Tabs */
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("forgeTabs"));
    m_tabs->addTab(buildDnaTab(), QStringLiteral("DNA && Presets"));
    m_tabs->addTab(buildFaceTab(), QStringLiteral("Face && Eyes"));
    m_tabs->addTab(buildBodyTab(), QStringLiteral("Body"));
    m_tabs->addTab(buildHairTab(), QStringLiteral("Hair Salon"));
    m_tabs->addTab(buildWardrobeTab(), QStringLiteral("Wardrobe"));
    split->addWidget(m_tabs, 42);

    root->addLayout(split, 1);

    /* Bottom Action Bar — Wave 40 Live tinybvh 3D Sculpt Toolbar */
    auto *sculptRow = new QHBoxLayout();
    m_sculptModeBtn = new QPushButton(QStringLiteral("Sculpt Mode (Live 3D)"), this);
    m_sculptModeBtn->setObjectName(QStringLiteral("forgeSculptModeBtn"));
    m_sculptModeBtn->setCheckable(true);
    connect(m_sculptModeBtn, &QPushButton::toggled, this, &CharacterForgeDialog::setSculptMode);
    m_sculptBrushCombo = new QComboBox(this);
    m_sculptBrushCombo->setObjectName(QStringLiteral("forgeSculptBrushCombo"));
    m_sculptBrushCombo->addItems({
        QStringLiteral("Grab"), QStringLiteral("Smooth"),
        QStringLiteral("Inflate"), QStringLiteral("Pinch"), QStringLiteral("Crease")
    });
    m_sculptSymmetryCheck = new QCheckBox(QStringLiteral("Mirror X"), this);
    m_sculptSymmetryCheck->setChecked(true);
    m_sculptRadiusSlider = new QSlider(Qt::Horizontal, this);
    m_sculptRadiusSlider->setRange(4, 20);
    m_sculptRadiusSlider->setValue(9);
    m_sculptRadiusSlider->setFixedWidth(74);
    connect(m_sculptRadiusSlider, &QSlider::valueChanged, this, [this](int val) {
        m_sculptRadiusM = val * 0.01f;
        if (m_viewport) m_viewport->setSculptBrushRadiusPx(val * 4.2f);
    });
    m_sculptStrengthSlider = new QSlider(Qt::Horizontal, this);
    m_sculptStrengthSlider->setRange(10, 90);
    m_sculptStrengthSlider->setValue(45);
    m_sculptStrengthSlider->setFixedWidth(74);
    connect(m_sculptStrengthSlider, &QSlider::valueChanged, this, [this](int val) {
        m_sculptStrength = val * 0.01f;
    });
    m_sculptUndoBtn = new QPushButton(QStringLiteral("Undo Sculpt"), this);
    m_sculptUndoBtn->setEnabled(false);
    connect(m_sculptUndoBtn, &QPushButton::clicked, this, [this]() { undoSculptStroke(); });
    m_sculptResetBtn = new QPushButton(QStringLiteral("Reset Sculpt"), this);
    connect(m_sculptResetBtn, &QPushButton::clicked, this, [this]() { resetSculptEdits(); });
    m_exportTurnaroundBtn = new QPushButton(QStringLiteral("Export 4-View Turnaround..."), this);
    m_exportTurnaroundBtn->setObjectName(QStringLiteral("forgeExportTurnaroundBtn"));
    sculptRow->addWidget(m_sculptModeBtn);
    sculptRow->addWidget(m_sculptBrushCombo);
    sculptRow->addWidget(m_sculptSymmetryCheck);
    sculptRow->addWidget(new QLabel(QStringLiteral("R:"), this));
    sculptRow->addWidget(m_sculptRadiusSlider);
    sculptRow->addWidget(new QLabel(QStringLiteral("S:"), this));
    sculptRow->addWidget(m_sculptStrengthSlider);
    sculptRow->addWidget(m_sculptUndoBtn);
    sculptRow->addWidget(m_sculptResetBtn);
    sculptRow->addStretch(1);
    sculptRow->addWidget(m_exportTurnaroundBtn);
    root->addLayout(sculptRow);

    auto *btnRow = new QHBoxLayout();
    auto *exportBtn = new QPushButton(QStringLiteral("Export .vrm 1.0..."), this);
    exportBtn->setObjectName(QStringLiteral("forgeExportVrmBtn"));
    auto *resetBtn = new QPushButton(QStringLiteral("Reset Preset"), this);
    auto *cancelBtn = new QPushButton(QStringLiteral("Cancel"), this);
    auto *applyBtn = new QPushButton(QStringLiteral("Apply to Active Panel"), this);
    applyBtn->setObjectName(QStringLiteral("forgeApplyBtn"));
    applyBtn->setStyleSheet(QStringLiteral("background: #c42d42; color: #ffffff; font-weight: bold; padding: 7px 18px; border-radius: 4px;"));

    connect(m_exportTurnaroundBtn, &QPushButton::clicked, this, &CharacterForgeDialog::handleExportTurnaround);
    connect(exportBtn, &QPushButton::clicked, this, &CharacterForgeDialog::handleExportVrm);
    connect(resetBtn, &QPushButton::clicked, this, &CharacterForgeDialog::handleResetPreset);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(applyBtn, &QPushButton::clicked, this, &QDialog::accept);

    btnRow->addWidget(exportBtn);
    btnRow->addWidget(resetBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(applyBtn);
    root->addLayout(btnRow);
}

void CharacterForgeDialog::syncWidgetsFromParams()
{
    m_syncing = true;
    for (const auto &fn : m_syncCallbacks) fn();
    if (m_scarCombo) m_scarCombo->setCurrentIndex(static_cast<int>(m_params.scarStyle));
    if (m_hairStyleCombo) m_hairStyleCombo->setCurrentIndex(static_cast<int>(m_params.hairStyle));
    if (m_bangStyleCombo) m_bangStyleCombo->setCurrentIndex(static_cast<int>(m_params.bangStyle));
    if (m_outfitCombo) m_outfitCombo->setCurrentIndex(static_cast<int>(m_params.outfitStyle));
    if (m_ahogeCheck) m_ahogeCheck->setChecked(m_params.hasAhoge);
    if (m_skirtCheck) m_skirtCheck->setChecked(m_params.useSkirt);
    if (m_glassesCheck) m_glassesCheck->setChecked(m_params.hasGlasses);
    if (m_scarfCheck) m_scarfCheck->setChecked(m_params.hasScarf);
    if (m_headbandCheck) m_headbandCheck->setChecked(m_params.hasHeadband);
    if (m_earringsCheck) m_earringsCheck->setChecked(m_params.hasEarrings);
    if (m_capeCheck) m_capeCheck->setChecked(m_params.hasCape);
    m_syncing = false;
}

void CharacterForgeDialog::scheduleRebuild()
{
    if (m_debounceTimer) m_debounceTimer->start();
}

void CharacterForgeDialog::handleDnaBlend(float wa, float wb, float wc)
{
    m_hasSculptEdits = false;
    m_sculptUndoStack.clear();
    if (m_sculptUndoBtn) m_sculptUndoBtn->setEnabled(false);
    const auto seinen = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective"));
    const auto shonen = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero"));
    const auto shojo  = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shojo_lead"));
    m_params = Render3D::AnimeCharacterBuilder::blendArchetypes(seinen, shonen, shojo, wa, wb, wc);
    syncWidgetsFromParams();
    scheduleRebuild();
}

void CharacterForgeDialog::handleRandomizeDna()
{
    auto *rng = QRandomGenerator::global();
    const float wa = static_cast<float>(rng->generateDouble());
    const float wb = static_cast<float>(rng->generateDouble());
    const float wc = static_cast<float>(rng->generateDouble());
    if (m_dnaTriangle) m_dnaTriangle->setWeights(wa, wb, wc);
    handleDnaBlend(wa, wb, wc);
    m_params.hairStyle = static_cast<Render3D::AnimeHairStyle>(rng->bounded(8));
    m_params.bangStyle = static_cast<Render3D::AnimeBangStyle>(rng->bounded(5));
    m_params.outfitStyle = static_cast<Render3D::AnimeOutfitStyle>(rng->bounded(6));
    m_params.scarStyle = static_cast<Render3D::AnimeScarStyle>(rng->bounded(4));
    m_params.hasGlasses = (rng->bounded(3) == 0);
    m_params.hasCape = (rng->bounded(4) == 0);
    m_params.hasAhoge = (rng->bounded(2) == 0);
    syncWidgetsFromParams();
    rebuildAndRender();
}

void CharacterForgeDialog::handleResetPreset()
{
    m_hasSculptEdits = false;
    m_sculptUndoStack.clear();
    if (m_sculptUndoBtn) m_sculptUndoBtn->setEnabled(false);
    m_params = m_basePresetParams;
    syncWidgetsFromParams();
    rebuildAndRender();
}

void CharacterForgeDialog::handleExportVrm()
{
    const QString path = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Export VRM 1.0 Character (.vrm)"),
        QStringLiteral("%1.vrm").arg(m_params.presetName.isEmpty() ? QStringLiteral("character") : m_params.presetName),
        QStringLiteral("VRM 1.0 Avatar (*.vrm *.glb);;All Files (*.*)"));
    if (path.isEmpty()) return;

    const Render3D::VrmModel model = (m_hasSculptEdits && m_sculptedModel)
        ? *m_sculptedModel
        : Render3D::AnimeCharacterBuilder::build(m_params);
    QString err;
    if (!Render3D::VrmExporter::exportVrm1(model, path, &err)) {
        QMessageBox::warning(this, QStringLiteral("Export VRM 1.0 Failed"), err);
        return;
    }
    QMessageBox::information(this, QStringLiteral("Export Complete"),
        QStringLiteral("Exported VRM 1.0 character (%1 bones, %2 expressions) to:\n%3")
            .arg(model.skins.empty() ? 0 : model.skins[0].jointNodeIndices.size())
            .arg(model.expressions.size())
            .arg(path));
}

QImage CharacterForgeDialog::renderPreviewImage(int w, int h)
{
    if (!m_rendererInitAttempted) {
        m_rendererInitAttempted = true;
        if (!m_d3d.init(false)) {
            m_d3d.init(true);
        }
        if (m_d3d.isInitialized()) {
            m_renderer.initialize(&m_d3d);
        }
    }
    if (!m_renderer.isReady()) {
        return {};
    }

    if (!m_lastModelSha.isEmpty()) {
        m_renderer.evictModelFromGpuCache(m_lastModelSha);
    }
    if (m_hasSculptEdits && m_sculptedModel) {
        m_currentModel = m_sculptedModel;
    } else {
        m_sculptedModel = std::make_shared<Render3D::VrmModel>(Render3D::AnimeCharacterBuilder::build(m_params));
        m_baseModelSha = m_sculptedModel->contentSha256;
        m_currentModel = m_sculptedModel;
    }
    m_lastModelSha = m_currentModel->contentSha256;

    Render3D::PosedCharacterInstance inst;
    inst.model = m_currentModel.get();
    inst.modelOwner = m_currentModel;
    inst.posePreset = (m_activeHandPose == QLatin1String("Relaxed")) ? QStringLiteral("Neutral") : QStringLiteral("Hero Confident");
    inst.handPoseLeft = m_activeHandPose;
    inst.handPoseRight = m_activeHandPose;
    inst.expressionPreset = m_activeExpression;
    inst.expressionWeight = (m_activeExpression.compare(QLatin1String("neutral"), Qt::CaseInsensitive) == 0) ? 0.0f : 1.0f;

    Render3D::Camera3DParams cam;
    cam.preset = (m_cameraFraming == QLatin1String("Face") || m_cameraFraming == QLatin1String("Profile"))
        ? QStringLiteral("Close-Up")
        : ((m_cameraFraming == QLatin1String("3/4")) ? QStringLiteral("Three-Quarter") : m_cameraFraming);
    cam.yawDeg = m_camYawDeg;
    cam.pitchDeg = m_camPitchDeg;
    cam.distance = m_camDist;
    cam.targetOffset = m_camTargetOffset;
    cam.fovDeg = 32.0f;

    Render3D::LtRenderParams lt;
    lt.width = w;
    lt.height = h;
    lt.styleMode = m_styleMode;
    lt.showClayPreview = m_clayPreview;
    lt.lightYawDeg = 28.0f;
    lt.lightPitchDeg = 22.0f;
    lt.lineThickness = 1.25f;
    lt.screentoneDensity = 0.55f;
    lt.backdropMode = (m_styleMode == Render3D::LtStyleMode::WebtoonColor && !m_clayPreview) ? 1 : 0;
    lt.rimWhiteKnockout = true;
    lt.shadowsEnabled = true;
    lt.ssaa2x = true;
    lt.enableStudioAo = true;
    lt.inkWeightModulation = 0.72f;
    lt.enableAnimeNprV5 = true;
    lt.enableDualQuatSkinning = true;

    const Render3D::LtRenderOutput out = m_renderer.renderScene({inst}, cam, lt);
    if (m_statsLabel && m_currentModel && !m_currentModel->meshes.empty()) {
        size_t verts = 0;
        for (const auto &pr : m_currentModel->meshes[0].primitives) verts += pr.vertices.size();
        const size_t bones = m_currentModel->skins.empty() ? 0 : m_currentModel->skins[0].jointNodeIndices.size();
        m_statsLabel->setText(QStringLiteral("%1 | %2 verts | %3 bones (30 fingers) | %4 expressions | %5 ms")
            .arg(m_params.presetName)
            .arg(verts)
            .arg(bones)
            .arg(m_currentModel->expressions.size())
            .arg(out.renderTimeMs));
    }
    return out.compositePreview;
}

void CharacterForgeDialog::rebuildAndRender()
{
    if (m_debounceTimer) m_debounceTimer->stop();
    const QImage img = renderPreviewImage(680, 720);
    if (m_viewport) m_viewport->setImage(img);
}

QImage CharacterForgeDialog::exportTurnaroundSheet(int width, int height)
{
    if (!m_rendererInitAttempted) {
        m_rendererInitAttempted = true;
        if (!m_d3d.init(false)) {
            m_d3d.init(true);
        }
        if (m_d3d.isInitialized()) {
            m_renderer.initialize(&m_d3d);
        }
    }
    QImage sheet(width, height, QImage::Format_RGBA8888);
    sheet.fill(QColor(18, 22, 30));
    if (!m_renderer.isReady()) {
        return sheet;
    }

    if (!m_lastModelSha.isEmpty()) {
        m_renderer.evictModelFromGpuCache(m_lastModelSha);
    }
    if (!m_hasSculptEdits || !m_currentModel) {
        m_currentModel = std::make_shared<const Render3D::VrmModel>(Render3D::AnimeCharacterBuilder::build(m_params));
        m_baseModelSha = m_currentModel->contentSha256;
    }
    m_lastModelSha = m_currentModel->contentSha256;

    QPainter p(&sheet);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QFont hf = p.font(); hf.setPointSize(11); hf.setBold(true); p.setFont(hf);
    p.setPen(QColor(238, 242, 248));
    p.drawText(QRect(16, 8, width - 32, 24), Qt::AlignLeft | Qt::AlignVCenter,
        QStringLiteral("CROW CHARACTER FORGE v5.0 TURNAROUND — %1 · 52-CH ARKIT · LOOP SUBDIV").arg(m_params.presetName.toUpper()));

    const int pad = 12;
    const int topY = 38;
    const int exprH = std::clamp(height / 4, 96, 148);
    const int viewH = std::max(120, height - topY - exprH - pad * 2);
    const int viewW = (width - pad * 5) / 4;

    const float yaws[4] = {0.0f, 35.0f, 90.0f, 180.0f};
    const QString labels[4] = {
        QStringLiteral("FRONT (0°)"), QStringLiteral("3/4 (35°)"),
        QStringLiteral("SIDE (90°)"), QStringLiteral("BACK (180°)")
    };
    QFont lf = p.font(); lf.setPointSize(8); lf.setBold(true);
    for (int i = 0; i < 4; ++i) {
        Render3D::PosedCharacterInstance inst;
        inst.model = m_currentModel.get();
        inst.modelOwner = m_currentModel;
        inst.posePreset = QStringLiteral("Neutral");
        Render3D::Camera3DParams cam;
        cam.preset = QStringLiteral("Full Body");
        cam.yawDeg = yaws[i];
        cam.pitchDeg = 2.0f;
        cam.distance = 3.25f;
        cam.fovDeg = 34.0f;
        cam.targetOffset = QVector3D(0.0f, 0.02f, 0.0f);
        Render3D::LtRenderParams lt;
        lt.width = std::max(128, viewW);
        lt.height = std::max(128, viewH);
        lt.styleMode = Render3D::LtStyleMode::WebtoonColor;
        lt.backdropMode = 1;
        lt.enableStudioAo = true;
        lt.inkWeightModulation = 0.72f;
        lt.enableAnimeNprV5 = true;
        lt.enableDualQuatSkinning = true;
        const auto ro = m_renderer.renderScene({inst}, cam, lt);
        const QRect rc(pad + i * (viewW + pad), topY, viewW, viewH);
        p.fillRect(rc, QColor(28, 32, 42));
        if (ro.success) p.drawImage(rc, ro.compositePreview.scaled(rc.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        p.setPen(QPen(QColor(82, 92, 114), 1.0)); p.setBrush(Qt::NoBrush); p.drawRect(rc);
        p.setFont(lf); p.setPen(QColor(235, 240, 248));
        p.fillRect(QRect(rc.left() + 4, rc.top() + 4, 88, 18), QColor(14, 17, 24, 210));
        p.drawText(QRect(rc.left() + 8, rc.top() + 4, 80, 18), Qt::AlignVCenter, labels[i]);
    }

    // Bottom 6-expression thumbnail bar
    const QString exprs[6] = {
        QStringLiteral("neutral"), QStringLiteral("happy"), QStringLiteral("angry"),
        QStringLiteral("sad"), QStringLiteral("surprised"), QStringLiteral("smirk")
    };
    const int ew = (width - pad * 7) / 6;
    const int ey = topY + viewH + pad;
    for (int i = 0; i < 6; ++i) {
        Render3D::PosedCharacterInstance inst;
        inst.model = m_currentModel.get();
        inst.modelOwner = m_currentModel;
        inst.posePreset = QStringLiteral("Neutral");
        inst.expressionPreset = exprs[i];
        inst.expressionWeight = (i == 0) ? 0.0f : 0.95f;
        Render3D::Camera3DParams cam;
        cam.preset = QStringLiteral("Close-Up");
        cam.yawDeg = 8.0f;
        cam.pitchDeg = 3.0f;
        cam.distance = 0.84f;
        cam.fovDeg = 30.0f;
        cam.targetOffset = QVector3D(0.0f, 0.02f, 0.0f);
        Render3D::LtRenderParams lt;
        lt.width = std::max(96, ew);
        lt.height = std::max(96, exprH);
        lt.styleMode = Render3D::LtStyleMode::WebtoonColor;
        lt.backdropMode = 0;
        lt.enableStudioAo = true;
        lt.enableAnimeNprV5 = true;
        const auto ro = m_renderer.renderScene({inst}, cam, lt);
        const QRect rc(pad + i * (ew + pad), ey, ew, exprH);
        p.fillRect(rc, QColor(28, 32, 42));
        if (ro.success) p.drawImage(rc, ro.compositePreview.scaled(rc.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        p.setPen(QPen(QColor(82, 92, 114), 1.0)); p.setBrush(Qt::NoBrush); p.drawRect(rc);
        p.fillRect(QRect(rc.left(), rc.bottom() - 18, rc.width(), 18), QColor(14, 17, 24, 210));
        p.setFont(lf); p.setPen(QColor(225, 232, 244));
        p.drawText(QRect(rc.left(), rc.bottom() - 18, rc.width(), 18), Qt::AlignCenter, exprs[i].toUpper());
    }
    p.end();
    return sheet;
}

void CharacterForgeDialog::handleExportTurnaround()
{
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export 4-View Character Turnaround Sheet"),
        QStringLiteral("%1_turnaround.png").arg(m_params.presetName),
        QStringLiteral("PNG Image (*.png)"));
    if (path.isEmpty()) return;
    const QImage sheet = exportTurnaroundSheet(1400, 560);
    if (!Render3D::WicImageCodec::savePng(sheet, path)) {
        QMessageBox::warning(this, QStringLiteral("Export Failed"), QStringLiteral("Could not save turnaround PNG."));
    }
}

void CharacterForgeDialog::setSculptMode(bool enabled)
{
    if (enabled) {
        if (!m_sculptedModel) {
            m_sculptedModel = std::make_shared<Render3D::VrmModel>(Render3D::AnimeCharacterBuilder::build(m_params));
        }
        m_sculptBvh.buildFromModel(*m_sculptedModel);
    }
    if (m_sculptModeBtn && m_sculptModeBtn->isChecked() != enabled) {
        m_sculptModeBtn->blockSignals(true);
        m_sculptModeBtn->setChecked(enabled);
        m_sculptModeBtn->blockSignals(false);
    }
    if (m_viewport) {
        m_viewport->setSculptMode(enabled);
    }
}

bool CharacterForgeDialog::applyInteractiveSculptDrag(QPointF startNorm, QPointF endNorm, bool pushUndo)
{
    if (!m_sculptedModel) {
        m_sculptedModel = std::make_shared<Render3D::VrmModel>(Render3D::AnimeCharacterBuilder::build(m_params));
    }
    if (!m_sculptBvh.isValid()) {
        m_sculptBvh.buildFromModel(*m_sculptedModel);
    }

    Render3D::PosedCharacterInstance inst;
    inst.model = m_sculptedModel.get();
    inst.modelOwner = m_sculptedModel;
    Render3D::Camera3DParams cam;
    cam.preset = (m_cameraFraming == QLatin1String("Face") || m_cameraFraming == QLatin1String("Profile"))
        ? QStringLiteral("Close-Up")
        : ((m_cameraFraming == QLatin1String("3/4")) ? QStringLiteral("Three-Quarter") : m_cameraFraming);
    cam.yawDeg = m_camYawDeg;
    cam.pitchDeg = m_camPitchDeg;
    cam.distance = m_camDist;
    cam.targetOffset = m_camTargetOffset;
    cam.fovDeg = 32.0f;

    const Render3D::CameraMatrices cm = Render3D::PoseEngine::computeCameraMatrices({inst}, cam, 680.0f / 720.0f);
    const Render3D::RayHitResult hit = m_sculptBvh.raycastViewport(
        cm,
        static_cast<float>(std::clamp(startNorm.x(), 0.0, 1.0)),
        static_cast<float>(std::clamp(startNorm.y(), 0.0, 1.0)));
    if (!hit.hit || m_sculptedModel->meshes.empty()) {
        return false;
    }

    std::vector<std::vector<QVector3D>> pendingUndoSnap;
    if (pushUndo) {
        for (const auto &pr : m_sculptedModel->meshes[0].primitives) {
            std::vector<QVector3D> pts;
            pts.reserve(pr.vertices.size());
            for (const auto &v : pr.vertices) pts.emplace_back(v.pos[0], v.pos[1], v.pos[2]);
            pendingUndoSnap.push_back(std::move(pts));
        }
    }

    const QVector3D camRight = cm.view.row(0).toVector3D().normalized();
    const QVector3D camUp = cm.view.row(1).toVector3D().normalized();
    const float dx = static_cast<float>(endNorm.x() - startNorm.x());
    const float dy = static_cast<float>(endNorm.y() - startNorm.y());
    const float scale = std::max(0.25f, hit.t * 0.65f);
    const QVector3D deltaWorld = (camRight * dx - camUp * dy) * scale;

    Render3D::SculptStrokeParams sp;
    sp.brush = static_cast<Render3D::SculptBrushType>(
        m_sculptBrushCombo ? std::clamp(m_sculptBrushCombo->currentIndex(), 0, 4) : 0);
    sp.center = hit.worldPos;
    sp.delta = (deltaWorld.lengthSquared() > 1e-8f) ? deltaWorld : (hit.worldNormal * 0.015f);
    sp.radiusM = m_sculptRadiusM;
    sp.strength = m_sculptStrength;
    sp.symmetryX = !m_sculptSymmetryCheck || m_sculptSymmetryCheck->isChecked();

    int totalMoved = 0;
    for (auto &pr : m_sculptedModel->meshes[0].primitives) {
        totalMoved += Render3D::MeshSculptKernel::applyBrushStroke(pr, sp);
    }
    if (totalMoved > 0) {
        if (pushUndo && !pendingUndoSnap.empty()) {
            if (m_sculptUndoStack.size() >= 20) m_sculptUndoStack.removeFirst();
            m_sculptUndoStack.append(std::move(pendingUndoSnap));
            if (m_sculptUndoBtn) m_sculptUndoBtn->setEnabled(true);
        }
        m_hasSculptEdits = true;
        if (m_baseModelSha.isEmpty()) m_baseModelSha = m_sculptedModel->contentSha256;
        m_sculptedModel->contentSha256 = QStringLiteral("%1_r%2").arg(m_baseModelSha).arg(++m_sculptRev);
        m_sculptBvh.buildFromModel(*m_sculptedModel);
        rebuildAndRender();
        return true;
    }
    return false;
}

bool CharacterForgeDialog::undoSculptStroke()
{
    if (m_sculptUndoStack.isEmpty() || !m_sculptedModel || m_sculptedModel->meshes.empty()) {
        return false;
    }
    const auto snap = m_sculptUndoStack.takeLast();
    auto &prims = m_sculptedModel->meshes[0].primitives;
    for (size_t pi = 0; pi < prims.size() && pi < snap.size(); ++pi) {
        auto &verts = prims[pi].vertices;
        const auto &pts = snap[pi];
        for (size_t vi = 0; vi < verts.size() && vi < pts.size(); ++vi) {
            verts[vi].pos[0] = pts[vi].x();
            verts[vi].pos[1] = pts[vi].y();
            verts[vi].pos[2] = pts[vi].z();
        }
        Render3D::MeshSculptKernel::computeSmoothOutlineNormals(prims[pi]);
    }
    if (m_baseModelSha.isEmpty()) m_baseModelSha = m_sculptedModel->contentSha256;
    m_hasSculptEdits = !m_sculptUndoStack.isEmpty();
    m_sculptedModel->contentSha256 = QStringLiteral("%1_r%2").arg(m_baseModelSha).arg(++m_sculptRev);
    m_sculptBvh.buildFromModel(*m_sculptedModel);
    if (m_sculptUndoBtn) m_sculptUndoBtn->setEnabled(!m_sculptUndoStack.isEmpty());
    rebuildAndRender();
    return true;
}

void CharacterForgeDialog::resetSculptEdits()
{
    m_hasSculptEdits = false;
    m_sculptUndoStack.clear();
    if (m_sculptUndoBtn) m_sculptUndoBtn->setEnabled(false);
    m_sculptedModel = std::make_shared<Render3D::VrmModel>(Render3D::AnimeCharacterBuilder::build(m_params));
    m_sculptBvh.buildFromModel(*m_sculptedModel);
    rebuildAndRender();
}
