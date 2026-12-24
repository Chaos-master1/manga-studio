#pragma once

#include <QDialog>
#include <QImage>

class Panel3DManager;
class StudioSession;
class QCheckBox;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QSlider;

/* Always-On-Top Floating Reference Image Board with Horizontal Flip, Grayscale Value Check
 * (manga tonal value study), Opacity slider, Active 3D Stage Snapshot & Drag-Drop loading. */
class ReferenceWindow : public QDialog
{
    Q_OBJECT

public:
    explicit ReferenceWindow(
        StudioSession *session = nullptr,
        Panel3DManager *panel3DManager = nullptr,
        QWidget *parent = nullptr);

    void loadReferenceImage(const QImage &image);
    QImage processedPreview() const;
    QCheckBox *flipHorizontalCheck() const { return m_flipCheck; }
    QCheckBox *grayscaleValueCheck() const { return m_grayCheck; }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private Q_SLOTS:
    void openImageFile();
    void captureActive3DStage();
    void updatePreview();

private:
    void buildUi();

    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;
    QImage m_sourceImage;

    QLabel *m_imageLabel = nullptr;
    QCheckBox *m_topMostCheck = nullptr;
    QCheckBox *m_flipCheck = nullptr;
    QCheckBox *m_grayCheck = nullptr;
    QSlider *m_opacitySlider = nullptr;
};
