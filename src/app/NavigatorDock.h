#pragma once

#include <QDockWidget>
#include <QImage>

class PageCanvas;
class Panel3DManager;
class StudioSession;
class QLabel;
class QPushButton;
class QSlider;

/* Real-time Page Navigator Minimap Dock: shows cached page layout + panels + strokes with
 * a live crimson viewport rectangle, click/drag panning, and 25%..300% zoom presets. */
class NavigatorDock : public QDockWidget
{
    Q_OBJECT

public:
    explicit NavigatorDock(QWidget *parent = nullptr);

    void setContext(StudioSession *session, PageCanvas *canvas, Panel3DManager *manager);
    void refreshMinimap();
    QImage minimapThumbnail() const;
    QSlider *zoomSlider() const { return m_zoomSlider; }

private Q_SLOTS:
    void syncZoomFromCanvas();

private:
    class MinimapPreview;

    void buildUi();

    StudioSession *m_session = nullptr;
    PageCanvas *m_canvas = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;

    MinimapPreview *m_preview = nullptr;
    QSlider *m_zoomSlider = nullptr;
    QLabel *m_zoomReadout = nullptr;
};
