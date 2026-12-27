#pragma once

#include <QWidget>

class Panel3DManager;
class QGridLayout;
class QScrollArea;
class QShowEvent;
class StudioSession;

/* Chapter Storyboard Wall showing responsive rendered page thumbnails for rapid
 * chapter pacing overview, page reordering, and double-click/open navigation. */
class StoryboardWallWidget : public QWidget
{
    Q_OBJECT
public:
    explicit StoryboardWallWidget(QWidget *parent = nullptr);

    void setContext(StudioSession *session, Panel3DManager *manager);
    void rebuildThumbnails();

Q_SIGNALS:
    void openPageRequested(int pageIndex);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_gridHost = nullptr;
    QGridLayout *m_grid = nullptr;
    int m_lastColumnCount = -1;
};
