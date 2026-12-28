#pragma once

#include <QHash>
#include <QPixmap>
#include <QString>
#include <QWidget>

class Panel3DManager;
class QGridLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QShowEvent;
class StudioSession;

/* Chapter Storyboard Wall 2.0 showing content-cached responsive rendered page thumbnails
 * for rapid chapter pacing overview, drag-and-drop page reordering, delete page,
 * chapter stats, and double-click/open navigation. */
class StoryboardWallWidget : public QWidget
{
    Q_OBJECT
public:
    explicit StoryboardWallWidget(QWidget *parent = nullptr);

    void setContext(StudioSession *session, Panel3DManager *manager);
    void rebuildThumbnails();

    int cachedThumbnailCount() const { return static_cast<int>(m_thumbCache.size()); }
    int lastCacheHits() const { return m_lastCacheHits; }
    void clearThumbnailCache() { m_thumbCache.clear(); }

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
    QLabel *m_statsLabel = nullptr;
    QPushButton *m_deleteBtn = nullptr;
    QHash<QString, QPixmap> m_thumbCache;
    int m_lastCacheHits = 0;
    int m_lastColumnCount = -1;
};
