#pragma once

#include <QDialog>
#include <QImage>
#include <QList>

class Panel3DManager;
class StudioSession;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;

/* Authentic 390px-wide vertical-scroll Smartphone Bezel Preview Simulator for Naver Webtoon / Tapas
 * episodes, complete with 1280px slice cut guides, pacing read-time estimator & smooth Auto-Scroll. */
class WebtoonPreviewDialog : public QDialog
{
    Q_OBJECT

public:
    explicit WebtoonPreviewDialog(
        StudioSession *session,
        Panel3DManager *panel3DManager,
        QWidget *parent = nullptr);
    ~WebtoonPreviewDialog() override;

    int stitchedHeightPx() const { return m_stitchedHeightPx; }
    int estimatedReadSeconds() const { return m_estimatedReadSeconds; }
    int sliceCount() const { return m_sliceCount; }
    QList<int> sliceCutEndPositions800() const { return m_sliceCutEndPositions800; }
    QImage stripImageWithGuides() const;

private Q_SLOTS:
    void rebuildMobileStrip();
    void toggleAutoScroll(bool enabled);
    void advanceAutoScroll();
    void exportSmartSlices();

private:
    void buildUi();

    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;

    QImage m_mobileStrip;
    QList<int> m_sliceCutYMobilePx;
    QList<int> m_sliceCutEndPositions800;
    int m_stitchedHeightPx = 0;
    int m_estimatedReadSeconds = 0;
    int m_sliceCount = 0;

    QScrollArea *m_phoneScroll = nullptr;
    QLabel *m_stripLabel = nullptr;
    QLabel *m_statsLabel = nullptr;
    QLabel *m_scrollProgressLabel = nullptr;
    QPushButton *m_autoScrollBtn = nullptr;
    QComboBox *m_speedCombo = nullptr;
    QCheckBox *m_cutGuidesCheck = nullptr;
    QTimer *m_scrollTimer = nullptr;
};
