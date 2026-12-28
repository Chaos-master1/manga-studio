#pragma once

#include "DocumentModel.h"

#include <QDialog>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QString>

class Panel3DManager;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSlider;
class QSpinBox;
class QTimer;

struct AnimaticClip
{
    int pageIndex = 0;
    int panelIndex = 0;
    QString label;
    int durationMs = 1500;
    qreal zoomStart = 1.00;
    qreal zoomEnd = 1.14;
    QPointF panStart = QPointF(0.0, 0.0);
    QPointF panEnd = QPointF(0.0, -0.02);
    qreal vrmaStartSec = 0.0;
    qreal vrmaEndSec = 0.8;
    bool easeInOut = true;
};

/* Wave 16C (Phase 5 §52): 2.5D / Animatic Motion-Comic Timeline & PNG Sequence Exporter. */
class AnimaticDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AnimaticDialog(const ProjectDocument &doc, Panel3DManager *panel3DManager, QWidget *parent = nullptr);

    static QList<AnimaticClip> buildDefaultClips(const ProjectDocument &doc);
    static QImage renderFrame(
        const ProjectDocument &doc,
        Panel3DManager *panel3DManager,
        const AnimaticClip &clip,
        qreal t01,
        int widthPx = 960,
        int heightPx = 540);
    static int exportFrameSequence(
        const ProjectDocument &doc,
        Panel3DManager *panel3DManager,
        const QList<AnimaticClip> &clips,
        const QString &outDir,
        int fps = 12,
        int widthPx = 960,
        int heightPx = 540,
        QString *errorOut = nullptr);
    static bool exportAnimatedGif(
        const ProjectDocument &doc,
        Panel3DManager *panel3DManager,
        const QList<AnimaticClip> &clips,
        const QString &gifFilePath,
        int fps = 10,
        int widthPx = 640,
        int heightPx = 360,
        int *outFrameCount = nullptr,
        QString *errorOut = nullptr);
    static bool exportMp4ViaFfmpeg(
        const ProjectDocument &doc,
        Panel3DManager *panel3DManager,
        const QList<AnimaticClip> &clips,
        const QString &mp4FilePath,
        int fps = 12,
        int widthPx = 960,
        int heightPx = 540,
        QString *errorOut = nullptr);

private Q_SLOTS:
    void handlePlayPause();
    void handleTick();
    void handleScrubChanged(int val);
    void handleClipSelected(int row);
    void handleDurationChanged(int ms);
    void handleExportSequence();
    void handleExportGif();
    void handleExportMp4();
    void handleMoveClipUp();
    void handleMoveClipDown();
    void handleClipMotionChanged();

private:
    void refreshCurrentFrame();
    void rebuildClipList();
    QSize selectedExportSize() const;
    int selectedExportFps() const;
    int totalDurationMs() const;

    ProjectDocument m_doc;
    Panel3DManager *m_panel3DManager = nullptr;
    QList<AnimaticClip> m_clips;
    QTimer *m_playTimer = nullptr;
    bool m_playing = false;
    int m_currentMs = 0;

    QLabel *m_previewLabel = nullptr;
    QLabel *m_timeLabel = nullptr;
    QSlider *m_scrubSlider = nullptr;
    QPushButton *m_playBtn = nullptr;
    QPushButton *m_exportBtn = nullptr;
    QPushButton *m_exportGifBtn = nullptr;
    QPushButton *m_exportMp4Btn = nullptr;
    QListWidget *m_clipList = nullptr;
    QSpinBox *m_durationSpin = nullptr;
    QDoubleSpinBox *m_zoomStartSpin = nullptr;
    QDoubleSpinBox *m_zoomEndSpin = nullptr;
    QCheckBox *m_easeCheck = nullptr;
    QComboBox *m_fpsCombo = nullptr;
    QComboBox *m_resCombo = nullptr;
};
