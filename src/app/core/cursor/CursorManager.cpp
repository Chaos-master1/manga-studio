#include "CursorManager.h"

#include <QPainter>
#include <QPixmap>

CursorManager::CursorManager()
{
}

QCursor CursorManager::cursorFor(CursorType type) const
{
    if (m_cache.contains(type)) {
        return m_cache[type];
    }

    QCursor cursor;
    switch (type) {
    case CursorType::Crosshair:
        cursor = makeCrosshairCursor(m_cursorSize);
        break;
    case CursorType::Pen:
        cursor = makePenCursor(m_cursorSize);
        break;
    case CursorType::PenActive:
        cursor = makePenActiveCursor(m_cursorSize);
        break;
    case CursorType::IBeam:
        cursor = Qt::IBeamCursor;
        break;
    case CursorType::Eraser:
        cursor = makeEraserCursor(m_cursorSize);
        break;
    case CursorType::Eyedropper:
        cursor = makeEyedropperCursor(m_cursorSize);
        break;
    case CursorType::FillBucket:
        cursor = makeFillBucketCursor(m_cursorSize);
        break;
    case CursorType::Lasso:
        cursor = makeLassoCursor(m_cursorSize);
        break;
    case CursorType::RectSelect:
        cursor = makeRectSelectCursor(m_cursorSize);
        break;
    case CursorType::Move:
        cursor = makeMoveCursor(m_cursorSize);
        break;
    case CursorType::ResizeNWSE:
        cursor = Qt::SizeFDiagCursor;
        break;
    case CursorType::ResizeNESW:
        cursor = Qt::SizeBDiagCursor;
        break;
    case CursorType::ResizeHorizontal:
        cursor = Qt::SizeHorCursor;
        break;
    case CursorType::ResizeVertical:
        cursor = Qt::SizeVerCursor;
        break;
    case CursorType::Pan:
        cursor = makePanCursor(m_cursorSize);
        break;
    case CursorType::Wait:
        cursor = makeWaitCursor(m_cursorSize);
        break;
    case CursorType::NotAllowed:
        cursor = makeNotAllowedCursor(m_cursorSize);
        break;
    default:
        cursor = Qt::ArrowCursor;
        break;
    }

    m_cache[type] = cursor;
    return cursor;
}

QCursor CursorManager::cursorForTool(int toolIndex) const
{
    switch (toolIndex) {
    case 0: return cursorFor(CursorType::Default);        // Select
    case 1: return cursorFor(CursorType::Crosshair);      // Panel
    case 2: return cursorFor(CursorType::IBeam);          // Balloon
    case 3: return cursorFor(CursorType::IBeam);           // Text
    case 4: return cursorFor(CursorType::Crosshair);       // Tone
    case 5: return cursorFor(CursorType::Pen);            // Pencil
    case 6: return cursorFor(CursorType::Pen);             // Ink
    case 7: return cursorFor(CursorType::Eraser);          // Eraser
    case 8: return cursorFor(CursorType::Eyedropper);      // Eyedropper
    case 9: return cursorFor(CursorType::FillBucket);      // Fill
    case 10: return cursorFor(CursorType::FillBucket);     // Gradient
    case 11: return cursorFor(CursorType::Lasso);          // Lasso
    case 12: return cursorFor(CursorType::RectSelect);     // RectSelect
    default: return cursorFor(CursorType::Default);
    }
}

void CursorManager::setCursorSize(int size)
{
    if (size < 8) size = 8;
    if (size > 64) size = 64;
    m_cursorSize = size;
    m_cache.clear();
}

int CursorManager::cursorSize() const
{
    return m_cursorSize;
}

QCursor CursorManager::makeCrosshairCursor(int size)
{
    const int hs = size / 2;
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(Qt::white, 2));
    painter.drawLine(hs, 2, hs, size - 2);
    painter.drawLine(2, hs, size - 2, hs);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawLine(hs, 2, hs, size - 2);
    painter.drawLine(2, hs, size - 2, hs);
    painter.end();
    return QCursor(pixmap, hs, hs);
}

QCursor CursorManager::makePenCursor(int size)
{
    const int tip = size / 4;
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(Qt::white, 2));
    painter.drawLine(tip, tip, size - 4, size - 4);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawLine(tip, tip, size - 4, size - 4);
    painter.end();
    return QCursor(pixmap, tip, tip);
}

QCursor CursorManager::makePenActiveCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(0, 150, 255), 2));
    const int pad = 2;
    painter.drawEllipse(pad, pad, size - pad * 2, size - pad * 2);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawEllipse(pad, pad, size - pad * 2, size - pad * 2);
    painter.end();
    return QCursor(pixmap, size / 2, size / 2);
}

QCursor CursorManager::makeEraserCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(Qt::white, 2));
    painter.drawRect(2, 2, size - 4, size - 4);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawRect(2, 2, size - 4, size - 4);
    painter.end();
    return QCursor(pixmap, size / 2, size / 2);
}

QCursor CursorManager::makeEyedropperCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    // Draw eyedropper shape
    painter.setPen(QPen(Qt::white, 2));
    painter.drawLine(size / 2, 2, size - 2, size - 2);
    painter.drawEllipse(2, 2, size / 2, size / 2);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawLine(size / 2, 2, size - 2, size - 2);
    painter.drawEllipse(2, 2, size / 2, size / 2);
    painter.end();
    return QCursor(pixmap, size - 2, size - 2);
}

QCursor CursorManager::makeFillBucketCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(Qt::white, 2));
    painter.drawRect(4, 4, size - 8, size - 8);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawRect(4, 4, size - 8, size - 8);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawLine(8, size - 8, size - 8, 8);
    painter.end();
    return QCursor(pixmap, size / 2, size / 2);
}

QCursor CursorManager::makeLassoCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(Qt::white, 2));
    painter.drawArc(2, 2, size - 4, size - 4, 0, 270 * 16);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawArc(2, 2, size - 4, size - 4, 0, 270 * 16);
    painter.end();
    return QCursor(pixmap, size / 2, size / 2);
}

QCursor CursorManager::makeRectSelectCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(Qt::white, 2));
    painter.drawRect(2, 2, size - 4, size - 4);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawRect(2, 2, size - 4, size - 4);
    painter.end();
    return QCursor(pixmap, size / 2, size / 2);
}

QCursor CursorManager::makeMoveCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const int c = size / 2;
    const int len = size / 3;
    painter.setPen(QPen(Qt::white, 2));
    painter.drawLine(c, c - len, c, c + len);
    painter.drawLine(c - len, c, c + len, c);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawLine(c, c - len, c, c + len);
    painter.drawLine(c - len, c, c + len, c);
    painter.end();
    return QCursor(pixmap, c, c);
}

QCursor CursorManager::makePanCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const int c = size / 2;
    const int len = size / 3;
    painter.setPen(QPen(QColor(0, 150, 255), 2));
    painter.drawLine(c, c - len, c, c + len);
    painter.drawLine(c - len, c, c + len, c);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawLine(c, c - len, c, c + len);
    painter.drawLine(c - len, c, c + len, c);
    painter.end();
    return QCursor(pixmap, c, c);
}

QCursor CursorManager::makeWaitCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(Qt::black, 2));
    painter.drawEllipse(2, 2, size - 4, size - 4);
    painter.setPen(QPen(Qt::white, 1));
    painter.drawEllipse(2, 2, size - 4, size - 4);
    painter.end();
    return QCursor(pixmap, size / 2, size / 2);
}

QCursor CursorManager::makeNotAllowedCursor(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(Qt::red, 2));
    painter.drawLine(2, 2, size - 2, size - 2);
    painter.drawEllipse(2, 2, size - 4, size - 4);
    painter.setPen(QPen(Qt::black, 1));
    painter.drawLine(2, 2, size - 2, size - 2);
    painter.drawEllipse(2, 2, size - 4, size - 4);
    painter.end();
    return QCursor(pixmap, size / 2, size / 2);
}
