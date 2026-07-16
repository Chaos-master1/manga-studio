#pragma once

#include <QCursor>
#include <QHash>

/*
 * MangaStudio Custom Cursor Manager
 *
 * Provides per-tool cursors with hot/cold zones for precise drawing.
 * Cursors are rendered programmatically (no external assets needed).
 */

enum class CursorType
{
    Default,
    Crosshair,
    Pen,
    PenActive,
    IBeam,
    Eraser,
    Eyedropper,
    FillBucket,
    Lasso,
    RectSelect,
    Move,
    ResizeNWSE,
    ResizeNESW,
    ResizeHorizontal,
    ResizeVertical,
    Pan,
    Wait,
    NotAllowed
};

class CursorManager
{
public:
    CursorManager();

    QCursor cursorFor(CursorType type) const;
    QCursor cursorForTool(int toolIndex) const;

    void setCursorSize(int size);
    int cursorSize() const;

    static QCursor makeCrosshairCursor(int size);
    static QCursor makePenCursor(int size);
    static QCursor makePenActiveCursor(int size);
    static QCursor makeEraserCursor(int size);
    static QCursor makeEyedropperCursor(int size);
    static QCursor makeFillBucketCursor(int size);
    static QCursor makeLassoCursor(int size);
    static QCursor makeRectSelectCursor(int size);
    static QCursor makeMoveCursor(int size);
    static QCursor makePanCursor(int size);
    static QCursor makeWaitCursor(int size);
    static QCursor makeNotAllowedCursor(int size);

private:
    mutable QHash<CursorType, QCursor> m_cache;
    int m_cursorSize = 24;
};
