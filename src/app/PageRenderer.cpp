#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "drawing/StrokeEngine.h"
#include "library/BalloonStyleLibrary.h"
#include "library/ScreentoneLibrary.h"
#include "library/TextStyleLibrary.h"

#include <QCoreApplication>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace
{

const LayerNode *findLayer(const PageNode &page, const QString &layerName)
{
    for (const LayerNode &layer : page.layers) {
        if (layer.name.compare(layerName, Qt::CaseInsensitive) == 0) {
            return &layer;
        }
    }
    return nullptr;
}

bool isLayerVisible(const PageNode &page, const QString &layerName, qreal *outOpacity = nullptr)
{
    if (const LayerNode *layer = findLayer(page, layerName)) {
        if (outOpacity) {
            *outOpacity = qBound(0.0, layer->opacity, 1.0);
        }
        return layer->visible && layer->opacity > 0.005;
    }
    if (outOpacity) {
        *outOpacity = 1.0;
    }
    return true;
}

QPainterPath buildCloudBalloonPath(const QRectF &r)
{
    QPainterPath path;
    const QPointF c = r.center();
    const qreal rx = r.width() * 0.48;
    const qreal ry = r.height() * 0.46;
    const int bumps = 12;
    for (int i = 0; i < bumps; ++i) {
        const qreal a0 = (2.0 * M_PI * i) / bumps;
        const qreal a1 = (2.0 * M_PI * (i + 0.5)) / bumps;
        const qreal a2 = (2.0 * M_PI * (i + 1)) / bumps;
        const QPointF p0(c.x() + rx * std::cos(a0), c.y() + ry * std::sin(a0));
        const QPointF pc(c.x() + rx * 1.18 * std::cos(a1), c.y() + ry * 1.18 * std::sin(a1));
        const QPointF p2(c.x() + rx * std::cos(a2), c.y() + ry * std::sin(a2));
        if (i == 0) {
            path.moveTo(p0);
        }
        path.quadTo(pc, p2);
    }
    path.closeSubpath();
    return path;
}

QPolygonF buildStarBalloonPolygon(const QRectF &r, int pointsCount, qreal innerScale)
{
    QPolygonF poly;
    const QPointF c = r.center();
    const qreal rx = r.width() * 0.52;
    const qreal ry = r.height() * 0.52;
    const int n = pointsCount * 2;
    for (int i = 0; i < n; ++i) {
        const qreal a = (2.0 * M_PI * i) / n - M_PI * 0.5;
        const qreal s = (i % 2 == 0) ? 1.06 : innerScale;
        poly << QPointF(c.x() + rx * s * std::cos(a), c.y() + ry * s * std::sin(a));
    }
    return poly;
}

QPainterPath buildWavyBalloonPath(const QRectF &r)
{
    QPainterPath path;
    const QPointF c = r.center();
    const qreal rx = r.width() * 0.48;
    const qreal ry = r.height() * 0.46;
    const int steps = 48;
    for (int i = 0; i <= steps; ++i) {
        const qreal t = (2.0 * M_PI * i) / steps;
        const qreal wave = 1.0 + 0.055 * std::sin(t * 10.0);
        const QPointF pt(c.x() + rx * wave * std::cos(t), c.y() + ry * wave * std::sin(t));
        if (i == 0) {
            path.moveTo(pt);
        } else {
            path.lineTo(pt);
        }
    }
    path.closeSubpath();
    return path;
}

QPolygonF buildHeartBalloonPolygon(const QRectF &r)
{
    QPolygonF poly;
    const QPointF c = r.center();
    const qreal sx = r.width() / 34.0;
    const qreal sy = r.height() / 32.0;
    const int steps = 48;
    for (int i = 0; i < steps; ++i) {
        const qreal t = (2.0 * M_PI * i) / steps;
        const qreal x = 16.0 * std::pow(std::sin(t), 3);
        const qreal y = -(13.0 * std::cos(t) - 5.0 * std::cos(2.0 * t) - 2.0 * std::cos(3.0 * t) - std::cos(4.0 * t));
        poly << QPointF(c.x() + x * sx, c.y() + y * sy);
    }
    return poly;
}

struct VerticalToken
{
    QString text;
    bool isTateChuYoko = false;
    bool isNewline = false;
};

bool isKinsokuLineStartProhibited(QChar ch)
{
    static const QString kNoStart = QStringLiteral("。、.,」』）】！？っゃゅょぁぃぅぇぉッャュョァィゥェォー…・");
    return kNoStart.contains(ch);
}

bool isKinsokuLineEndProhibited(QChar ch)
{
    static const QString kNoEnd = QStringLiteral("「『（【(");
    return kNoEnd.contains(ch);
}

bool isRotateClockwiseGlyph(QChar ch)
{
    static const QString kRot90 = QStringLiteral("「」『』（）【】()[]—―…ー〜～=-");
    return kRot90.contains(ch);
}

bool isJapanesePunctShift(QChar ch)
{
    return ch == QChar(0x3002) || ch == QChar(0x3001); // 。 、
}

bool isSmallKanaShift(QChar ch)
{
    static const QString kSmallKana = QStringLiteral("っゃゅょぁぃぅぇぉッャュョァィゥェォ");
    return kSmallKana.contains(ch);
}

bool isExclamationChar(QChar ch)
{
    return ch == QLatin1Char('!') || ch == QLatin1Char('?') || ch == QChar(0xFF01) || ch == QChar(0xFF1F);
}

QList<VerticalToken> tokenizeVerticalCells(const QString &text)
{
    QList<VerticalToken> tokens;
    const int n = static_cast<int>(text.size());
    for (int i = 0; i < n; ++i) {
        const QChar c = text[i];
        if (c == QLatin1Char('\r')) {
            continue;
        }
        if (c == QLatin1Char('\n')) {
            tokens.append({QString(), false, true});
            continue;
        }
        if (i + 1 < n) {
            const QChar nextC = text[i + 1];
            const bool twoDigitRun = c.isDigit() && nextC.isDigit()
                && (i == 0 || !text[i - 1].isDigit())
                && (i + 2 >= n || !text[i + 2].isDigit());
            const bool twoExclRun = isExclamationChar(c) && isExclamationChar(nextC);
            if (twoDigitRun || twoExclRun) {
                tokens.append({QString(c) + QString(nextC), true, false});
                ++i;
                continue;
            }
        }
        tokens.append({QString(c), false, false});
    }
    return tokens;
}

QList<QList<VerticalToken>> buildVerticalColumns(const QString &text, int maxCellsPerCol)
{
    const int cap = std::max(2, maxCellsPerCol);
    const QList<VerticalToken> tokens = tokenizeVerticalCells(text);
    QList<QList<VerticalToken>> cols;
    QList<VerticalToken> cur;

    for (int i = 0; i < tokens.size(); ++i) {
        const VerticalToken &tok = tokens[i];
        if (tok.isNewline) {
            cols.append(cur);
            cur.clear();
            continue;
        }
        if (cur.size() >= cap) {
            /* Kinsoku: hang 1 closing/punctuation glyph at bottom of full column instead of stranding it at top of next column */
            if (!tok.isTateChuYoko && tok.text.size() == 1
                && isKinsokuLineStartProhibited(tok.text.at(0))
                && cur.size() == cap) {
                cur.append(tok);
                cols.append(cur);
                cur.clear();
                continue;
            }
            cols.append(cur);
            cur.clear();
        } else if (cur.size() == cap - 1 && i + 1 < tokens.size() && !tokens[i + 1].isNewline) {
            /* Kinsoku line-end prohibited opening bracket: break before placing '(' / '「' at foot of column */
            if (!tok.isTateChuYoko && tok.text.size() == 1 && isKinsokuLineEndProhibited(tok.text.at(0))) {
                cols.append(cur);
                cur.clear();
            }
        }
        cur.append(tok);
    }
    if (!cur.isEmpty() || cols.isEmpty()) {
        cols.append(cur);
    }
    return cols;
}

void drawVerticalMangaText(
    QPainter &painter,
    const QRectF &rect,
    const QString &text,
    bool rubyEnabled = false,
    const QString &rubyText = QString())
{
    if (text.isEmpty() || rect.width() < 8.0 || rect.height() < 8.0) {
        return;
    }
    const QFont mainFont = painter.font();
    const QFontMetricsF fm(mainFont);
    const qreal cellH = std::max(10.0, fm.height() * 0.94);
    const qreal colW = std::max(11.0, std::max(fm.horizontalAdvance(QStringLiteral("あ")), fm.maxWidth() * 0.72));
    const int maxCellsPerCol = std::max(2, static_cast<int>(std::floor(rect.height() / cellH)));

    const QList<QList<VerticalToken>> cols = buildVerticalColumns(text, maxCellsPerCol);
    const int numCols = static_cast<int>(cols.size());
    const qreal rubyExtraW = (rubyEnabled && !rubyText.trimmed().isEmpty()) ? (colW * 0.56) : 0.0;
    const qreal totalW = numCols * colW + rubyExtraW;
    const qreal startRightX = rect.center().x() + totalW * 0.5 - rubyExtraW;

    int longestCol = 1;
    for (const auto &c : cols) {
        longestCol = std::max(longestCol, static_cast<int>(c.size()));
    }
    const qreal blockH = std::min(rect.height(), longestCol * cellH);
    const qreal startTopY = rect.center().y() - blockH * 0.5;

    for (int colIdx = 0; colIdx < numCols; ++colIdx) {
        const qreal colRight = startRightX - colIdx * colW;
        const qreal colCenterX = colRight - colW * 0.5;
        const QList<VerticalToken> &col = cols[colIdx];
        for (int rowIdx = 0; rowIdx < col.size(); ++rowIdx) {
            const VerticalToken &tok = col[rowIdx];
            const qreal cellTop = startTopY + rowIdx * cellH;
            const QRectF cellRect(colRight - colW, cellTop, colW, cellH);

            if (tok.isTateChuYoko) {
                QFont tcyFont = mainFont;
                tcyFont.setPointSizeF(std::max(5.5, mainFont.pointSizeF() * 0.80));
                painter.save();
                painter.setFont(tcyFont);
                painter.drawText(cellRect, Qt::AlignCenter, tok.text);
                painter.restore();
                continue;
            }

            const QChar ch = tok.text.isEmpty() ? QLatin1Char(' ') : tok.text.at(0);
            if (isRotateClockwiseGlyph(ch)) {
                painter.save();
                painter.translate(cellRect.center());
                painter.rotate(90.0);
                painter.drawText(QRectF(-cellH * 0.5, -colW * 0.5, cellH, colW), Qt::AlignCenter, tok.text);
                painter.restore();
            } else {
                QRectF shifted = cellRect;
                if (isJapanesePunctShift(ch)) {
                    shifted.translate(colW * 0.28, -cellH * 0.26);
                } else if (isSmallKanaShift(ch)) {
                    shifted.translate(colW * 0.10, -cellH * 0.08);
                }
                painter.drawText(shifted, Qt::AlignCenter, tok.text);
            }
        }
        Q_UNUSED(colCenterX);
    }

    /* Optional Vertical Furigana (Ruby) along the right shoulder of the first (rightmost) column */
    if (rubyEnabled && !rubyText.trimmed().isEmpty()) {
        QFont rubyFont = mainFont;
        rubyFont.setPointSizeF(std::max(5.0, mainFont.pointSizeF() * 0.52));
        const QFontMetricsF rfm(rubyFont);
        const qreal rCellH = std::max(6.0, rfm.height() * 0.88);
        const qreal rx = startRightX;
        qreal ry = startTopY;
        painter.save();
        painter.setFont(rubyFont);
        for (const QChar rch : rubyText.trimmed()) {
            if (ry + rCellH > rect.bottom()) {
                break;
            }
            painter.drawText(QRectF(rx, ry, colW * 0.55, rCellH), Qt::AlignCenter, QString(rch));
            ry += rCellH;
        }
        painter.restore();
    }
}

void drawPanelObjects(
    QPainter &painter,
    const PageNode &page,
    const PanelNode &panel,
    const QRectF &pageRect)
{
    QList<SceneObjectNode> sorted = panel.objects;
    std::stable_sort(sorted.begin(), sorted.end(), [](const SceneObjectNode &a, const SceneObjectNode &b) {
        return a.depth < b.depth;
    });

    for (const SceneObjectNode &obj : sorted) {
        qreal layerOpacity = 1.0;
        if (!isLayerVisible(page, obj.layerName, &layerOpacity)) {
            continue;
        }
        const QRectF objRect(
            pageRect.x() + obj.normalizedRect.x() * pageRect.width(),
            pageRect.y() + obj.normalizedRect.y() * pageRect.height(),
            std::max(4.0, obj.normalizedRect.width() * pageRect.width()),
            std::max(4.0, obj.normalizedRect.height() * pageRect.height()));

        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setOpacity(qBound(0.05, obj.opacity * layerOpacity, 1.0));
        if (std::abs(obj.rotation) > 0.01 || std::abs(obj.scale - 1.0) > 0.01) {
            painter.translate(objRect.center());
            painter.rotate(obj.rotation);
            painter.scale(obj.scale, obj.scale);
            painter.translate(-objRect.center());
        }

        const bool isSfx = (obj.category.compare(QLatin1String("SFX"), Qt::CaseInsensitive) == 0)
            || obj.label.contains(QLatin1String("!!"))
            || obj.label.contains(QLatin1String("SHING"), Qt::CaseInsensitive)
            || obj.label.contains(QLatin1String("DOOM"), Qt::CaseInsensitive);
        const bool isGuiApp = (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr);

        if (isSfx) {
            const QString key = obj.label.toLower() + QLatin1Char(' ') + obj.sourceName.toLower();
            const QPointF c = objRect.center();
            const qreal rx = objRect.width() * 0.48;
            const qreal ry = objRect.height() * 0.46;
            const qreal inkW = std::max(1.4, pageRect.width() * 0.0028);

            if (key.contains(QLatin1String("slash")) || key.contains(QLatin1String("shing"))) {
                /* Expressive tapered curved sword gleam */
                QPainterPath swoosh;
                swoosh.moveTo(objRect.left() + objRect.width() * 0.05, objRect.bottom() - objRect.height() * 0.16);
                swoosh.quadTo(QPointF(c.x() - rx * 0.15, objRect.top() + objRect.height() * 0.10),
                              QPointF(objRect.right() - objRect.width() * 0.04, objRect.top() + objRect.height() * 0.18));
                swoosh.quadTo(QPointF(c.x() + rx * 0.08, objRect.top() + objRect.height() * 0.34),
                              QPointF(objRect.left() + objRect.width() * 0.05, objRect.bottom() - objRect.height() * 0.16));
                painter.setPen(QPen(QColor("#141210"), inkW * 1.15, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.setBrush(QColor("#fff3a8"));
                painter.drawPath(swoosh);
            } else if (key.contains(QLatin1String("sparkle")) || key.contains(QLatin1String("star"))) {
                auto draw4PtStar = [&](const QPointF &sc, qreal rad) {
                    QPainterPath st;
                    st.moveTo(sc.x(), sc.y() - rad);
                    st.quadTo(sc.x(), sc.y(), sc.x() + rad, sc.y());
                    st.quadTo(sc.x(), sc.y(), sc.x(), sc.y() + rad);
                    st.quadTo(sc.x(), sc.y(), sc.x() - rad, sc.y());
                    st.quadTo(sc.x(), sc.y(), sc.x(), sc.y() - rad);
                    painter.drawPath(st);
                };
                painter.setPen(QPen(QColor("#141210"), inkW));
                painter.setBrush(QColor("#fef08a"));
                draw4PtStar(c, std::min(rx, ry) * 0.88);
                draw4PtStar(QPointF(c.x() - rx * 0.65, c.y() - ry * 0.45), std::min(rx, ry) * 0.38);
                draw4PtStar(QPointF(c.x() + rx * 0.68, c.y() + ry * 0.42), std::min(rx, ry) * 0.34);
            } else {
                /* Multi-layered jagged impact starburst */
                QPolygonF burst;
                const int pts = 16;
                for (int k = 0; k < pts; ++k) {
                    const qreal a = (2.0 * M_PI * k) / pts;
                    const qreal s = (k % 2 == 0) ? 1.02 : 0.60;
                    burst << QPointF(c.x() + rx * s * std::cos(a), c.y() + ry * s * std::sin(a));
                }
                painter.setPen(QPen(QColor("#141210"), inkW * 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.setBrush(QColor("#ffe066"));
                painter.drawPolygon(burst);
            }

            if (isGuiApp && !obj.label.isEmpty() && objRect.width() > 14.0 && objRect.height() > 10.0) {
                QFont f(QStringLiteral("Impact"));
                f.setBold(true);
                f.setItalic(true);
                f.setPointSizeF(std::clamp(objRect.height() * 0.30, 8.0, 28.0));
                painter.setFont(f);
                painter.save();
                painter.translate(c);
                painter.rotate(-6.0);
                painter.translate(-c);
                /* White rim + crimson/ink punch fill */
                painter.setPen(QColor(Qt::white));
                for (int dx = -1; dx <= 1; ++dx) {
                    for (int dy = -1; dy <= 1; ++dy) {
                        if (dx != 0 || dy != 0) {
                            painter.drawText(objRect.translated(dx * 1.6, dy * 1.6), Qt::AlignCenter, obj.label);
                        }
                    }
                }
                painter.setPen(obj.label.contains(QLatin1String("DOOM"), Qt::CaseInsensitive) ? QColor("#dc3d34") : QColor("#141210"));
                painter.drawText(objRect, Qt::AlignCenter, obj.label);
                painter.restore();
            }
        } else {
            const QColor fillColor = (obj.category == QLatin1String("Cast"))
                ? QColor(235, 238, 245, 225)
                : QColor(230, 226, 220, 215);
            const QColor borderColor = QColor(45, 42, 38, 210);
            painter.setPen(QPen(borderColor, std::max(1.0, pageRect.width() * 0.0025)));
            painter.setBrush(fillColor);
            painter.drawRoundedRect(objRect, 5.0, 5.0);

            if (obj.category == QLatin1String("Background")) {
                painter.save();
                painter.setClipRect(objRect.adjusted(2, 2, -2, -2));
                painter.setPen(QPen(QColor(45, 42, 38, 55), 1.0));
                for (qreal gx = objRect.left() + 8.0; gx < objRect.right(); gx += 12.0) {
                    painter.drawLine(QPointF(gx, objRect.top()), QPointF(gx - 8.0, objRect.bottom()));
                }
                painter.restore();
            }

            if (isGuiApp && !obj.label.isEmpty() && objRect.width() > 16.0 && objRect.height() > 12.0) {
                QFont f = painter.font();
                f.setPointSizeF(std::max(6.5, std::min(12.0, objRect.height() * 0.18)));
                painter.setFont(f);
                painter.setPen(QColor("#1f1b17"));
                painter.drawText(objRect.adjusted(3.0, 2.0, -3.0, -2.0), Qt::AlignCenter | Qt::TextWordWrap, obj.label);
            }
        }
        painter.restore();
    }
}

void drawPanelStrokes(
    QPainter &painter,
    const PageNode &page,
    const QList<StrokeNode> &strokes,
    const QRectF &targetRect)
{
    for (const StrokeNode &stroke : strokes) {
        qreal layerOpacity = 1.0;
        if (!isLayerVisible(page, stroke.layerName, &layerOpacity)) {
            continue;
        }
        if (stroke.tool.compare(QLatin1String("Eraser"), Qt::CaseInsensitive) == 0) {
            StrokeEngine::paintEraserTo(painter, stroke, targetRect);
        } else {
            StrokeEngine::paintToWithOpacity(painter, stroke, targetRect, layerOpacity);
        }
    }
}

} // namespace

QRectF PageRenderer::panelRectInPage(const QRectF &pageRect, const PanelNode &panel)
{
    return QRectF(
        pageRect.x() + panel.normalizedRect.x() * pageRect.width(),
        pageRect.y() + panel.normalizedRect.y() * pageRect.height(),
        panel.normalizedRect.width() * pageRect.width(),
        panel.normalizedRect.height() * pageRect.height());
}

QPainterPath PageRenderer::panelClipPathInPage(const QRectF &pageRect, const PanelNode &panel)
{
    QPainterPath path;
    if (panel.polygonCorners.size() >= 3) {
        QPolygonF poly;
        poly.reserve(panel.polygonCorners.size());
        for (const QPointF &pt : panel.polygonCorners) {
            poly << QPointF(pageRect.x() + pt.x() * pageRect.width(),
                            pageRect.y() + pt.y() * pageRect.height());
        }
        path.addPolygon(poly);
        path.closeSubpath();
    } else {
        path.addRect(panelRectInPage(pageRect, panel));
    }
    return path;
}

QStringList PageRenderer::layoutVerticalColumnsForTest(const QString &text, int maxCellsPerColumn)
{
    const auto cols = buildVerticalColumns(text, maxCellsPerColumn);
    QStringList result;
    for (const auto &col : cols) {
        QStringList parts;
        for (const auto &tok : col) {
            parts.append(tok.isTateChuYoko ? (QStringLiteral("[") + tok.text + QStringLiteral("]")) : tok.text);
        }
        result.append(parts.join(QString()));
    }
    return result;
}

void PageRenderer::renderTonePattern(
    QPainter &painter,
    const QRectF &rect,
    const PanelNode &panel,
    const ScreentoneLibrary *library)
{
    if (panel.tonePreset.isEmpty() || panel.tonePreset.compare(QLatin1String("None"), Qt::CaseInsensitive) == 0) {
        return;
    }

    ScreentonePattern pat = ScreentonePattern::Dots;
    qreal density = 0.35;
    qreal angle = 45.0;
    qreal scale = 1.0;
    QColor color(24, 22, 20, 145);

    if (library && !panel.toneStyleLibraryId.isEmpty()) {
        if (const ScreentoneStyle *style = library->byId(panel.toneStyleLibraryId)) {
            pat = style->pattern;
            density = style->density;
            angle = style->angle;
            scale = style->scale;
            if (!style->color.isEmpty()) {
                color = QColor(style->color);
            }
        }
    } else if (panel.tonePreset.compare(QLatin1String("Diagonal"), Qt::CaseInsensitive) == 0
               || panel.tonePreset.compare(QLatin1String("Hatch"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Hatch;
    } else if (panel.tonePreset.compare(QLatin1String("CrossHatch"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::CrossHatch;
    } else if (panel.tonePreset.compare(QLatin1String("Gradient"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Gradient;
    } else if (panel.tonePreset.compare(QLatin1String("Speedlines"), Qt::CaseInsensitive) == 0
               || panel.tonePreset.compare(QLatin1String("Lines"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Lines;
    } else if (panel.tonePreset.compare(QLatin1String("Sunburst"), Qt::CaseInsensitive) == 0
               || panel.tonePreset.compare(QLatin1String("Focus"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Sunburst;
    } else if (panel.tonePreset.compare(QLatin1String("Stars"), Qt::CaseInsensitive) == 0
               || panel.tonePreset.compare(QLatin1String("Sparkles"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Stars;
    } else if (panel.tonePreset.compare(QLatin1String("Bricks"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Bricks;
    } else if (panel.tonePreset.compare(QLatin1String("Mesh"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Mesh;
    } else if (panel.tonePreset.compare(QLatin1String("Wave"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Wave;
    } else if (panel.tonePreset.compare(QLatin1String("Noise"), Qt::CaseInsensitive) == 0
               || panel.tonePreset.compare(QLatin1String("Stipple"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Stipple;
    } else if (panel.tonePreset.compare(QLatin1String("Zip"), Qt::CaseInsensitive) == 0) {
        pat = ScreentonePattern::Zip;
    }

    if (panel.toneCustomized) {
        if (panel.toneDensity >= 0.0) density = panel.toneDensity;
        if (panel.toneAngle >= 0.0) angle = panel.toneAngle;
        if (panel.toneScale > 0.0) scale = panel.toneScale;
        if (!panel.toneColor.isEmpty()) color = QColor(panel.toneColor);
    }

    density = qBound(0.05, density, 0.95);
    scale = qBound(0.4, scale, 4.0);
    const qreal spacing = std::max(5.0, rect.width() * 0.022 * scale);

    painter.save();
    painter.setClipRect(rect);

    if (pat == ScreentonePattern::Gradient) {
        QLinearGradient grad(rect.topLeft(), rect.bottomLeft());
        QColor topC = color;
        topC.setAlpha(qRound(175 * density));
        QColor botC = color;
        botC.setAlpha(8);
        grad.setColorAt(0.0, topC);
        grad.setColorAt(1.0, botC);
        painter.fillRect(rect, grad);
    } else if (pat == ScreentonePattern::Hatch || pat == ScreentonePattern::CrossHatch || pat == ScreentonePattern::Lines) {
        QColor lineCol = color;
        lineCol.setAlpha(qRound(110 + 95 * density));
        painter.setPen(QPen(lineCol, std::max(0.8, spacing * 0.14)));
        const QPointF c = rect.center();
        const qreal diag = std::hypot(rect.width(), rect.height()) * 0.65;
        auto drawAngleLines = [&](qreal deg) {
            painter.save();
            painter.translate(c);
            painter.rotate(deg);
            for (qreal x = -diag; x <= diag; x += spacing) {
                painter.drawLine(QPointF(x, -diag), QPointF(x, diag));
            }
            painter.restore();
        };
        drawAngleLines(angle);
        if (pat == ScreentonePattern::CrossHatch) {
            drawAngleLines(angle + 90.0);
        }
    } else if (pat == ScreentonePattern::Bricks) {
        QColor ink = color;
        ink.setAlpha(qRound(120 + 80 * density));
        painter.setPen(QPen(ink, std::max(0.8, spacing * 0.12)));
        const qreal rowH = spacing * 1.4;
        const qreal brickW = spacing * 2.8;
        int row = 0;
        for (qreal y = rect.top(); y <= rect.bottom() + rowH; y += rowH, ++row) {
            painter.drawLine(QPointF(rect.left(), y), QPointF(rect.right(), y));
            const qreal offset = (row % 2 == 0) ? 0.0 : brickW * 0.5;
            for (qreal x = rect.left() - brickW + offset; x <= rect.right(); x += brickW) {
                painter.drawLine(QPointF(x, y), QPointF(x, y + rowH));
            }
        }
    } else if (pat == ScreentonePattern::Mesh) {
        QColor ink = color;
        ink.setAlpha(qRound(110 + 90 * density));
        painter.setPen(QPen(ink, std::max(0.7, spacing * 0.10)));
        for (qreal x = rect.left(); x <= rect.right(); x += spacing * 1.3) {
            painter.drawLine(QPointF(x, rect.top()), QPointF(x, rect.bottom()));
        }
        for (qreal y = rect.top(); y <= rect.bottom(); y += spacing * 1.3) {
            painter.drawLine(QPointF(rect.left(), y), QPointF(rect.right(), y));
        }
    } else if (pat == ScreentonePattern::Wave) {
        QColor ink = color;
        ink.setAlpha(qRound(115 + 90 * density));
        painter.setPen(QPen(ink, std::max(0.9, spacing * 0.13)));
        for (qreal y = rect.top(); y <= rect.bottom() + spacing; y += spacing * 1.4) {
            QPainterPath wp;
            wp.moveTo(rect.left(), y);
            for (qreal x = rect.left(); x <= rect.right(); x += 8.0) {
                wp.lineTo(x, y + std::sin(x * 0.12) * spacing * 0.35);
            }
            painter.drawPath(wp);
        }
    } else if (pat == ScreentonePattern::Sunburst) {
        /* Radial Focus Speedlines (Shuchusen) with open focal breathing zone */
        QColor ink = color;
        ink.setAlpha(qRound(145 + 95 * density));
        painter.setPen(Qt::NoPen);
        painter.setBrush(ink);
        const QPointF c = rect.center();
        const qreal outerR = std::hypot(rect.width(), rect.height()) * 0.65;
        const qreal innerBase = std::min(rect.width(), rect.height()) * 0.24;
        constexpr int kRays = 54;
        for (int r = 0; r < kRays; ++r) {
            const qreal theta = (2.0 * M_PI * r) / kRays;
            const qreal jitter = ((r * 37) % 11) * 0.015;
            const qreal rIn = innerBase * (0.92 + jitter * 4.0);
            const qreal halfSpread = (0.012 + (r % 3) * 0.006) * std::max(0.7, density + 0.35);
            QPolygonF ray;
            ray << QPointF(c.x() + rIn * std::cos(theta), c.y() + rIn * std::sin(theta))
                << QPointF(c.x() + outerR * std::cos(theta - halfSpread), c.y() + outerR * std::sin(theta - halfSpread))
                << QPointF(c.x() + outerR * std::cos(theta + halfSpread), c.y() + outerR * std::sin(theta + halfSpread));
            painter.drawPolygon(ray);
        }
    } else if (pat == ScreentonePattern::Stars) {
        /* Shojo Sparkles & Petal Highlights */
        QColor ink = color;
        ink.setAlpha(qRound(120 + 100 * density));
        painter.setPen(QPen(ink, std::max(0.8, spacing * 0.10)));
        painter.setBrush(QColor(255, 255, 255, 190));
        const qreal cell = spacing * 3.2;
        int row = 0;
        for (qreal y = rect.top() + cell * 0.4; y < rect.bottom(); y += cell, ++row) {
            for (qreal x = rect.left() + cell * ((row % 2 == 0) ? 0.4 : 0.9); x < rect.right(); x += cell) {
                const quint32 h = static_cast<quint32>(qRound(x) * 73856093u ^ qRound(y) * 19349663u);
                const qreal rad = spacing * (0.55 + (h % 5) * 0.14);
                QPainterPath star;
                star.moveTo(x, y - rad);
                star.quadTo(x, y, x + rad, y);
                star.quadTo(x, y, x, y + rad);
                star.quadTo(x, y, x - rad, y);
                star.quadTo(x, y, x, y - rad);
                painter.drawPath(star);
            }
        }
    } else if (pat == ScreentonePattern::Noise || pat == ScreentonePattern::Stipple) {
        QColor dotCol = color;
        dotCol.setAlpha(qRound(125 + 105 * density));
        painter.setPen(Qt::NoPen);
        painter.setBrush(dotCol);
        const qreal step = std::max(4.0, spacing * 0.9);
        for (qreal y = rect.top(); y < rect.bottom(); y += step) {
            for (qreal x = rect.left(); x < rect.right(); x += step) {
                const quint32 h = static_cast<quint32>(qRound(x) * 83492791u ^ qRound(y) * 2971215073u);
                if ((h % 100u) < static_cast<quint32>(qRound(density * 75.0))) {
                    const qreal jx = ((h >> 8) % 5) - 2.0;
                    const qreal jy = ((h >> 12) % 5) - 2.0;
                    const qreal rad = 0.7 + ((h >> 16) % 3) * 0.35;
                    painter.drawEllipse(QPointF(x + jx, y + jy), rad, rad);
                }
            }
        }
    } else if (pat == ScreentonePattern::Zip) {
        QColor ink = color;
        ink.setAlpha(qRound(135 + 95 * density));
        painter.setPen(QPen(ink, std::max(0.8, spacing * 0.14)));
        for (qreal y = rect.top(); y <= rect.bottom(); y += spacing * 0.95) {
            const quint32 h = static_cast<quint32>(qRound(y) * 2654435761u);
            const qreal segStart = rect.left() + (h % 20);
            painter.drawLine(QPointF(segStart, y), QPointF(rect.right(), y));
        }
    } else {
        /* Classic ordered manga halftone dot matrix */
        QColor dotCol = color;
        dotCol.setAlpha(qRound(135 + 100 * density));
        painter.setPen(Qt::NoPen);
        painter.setBrush(dotCol);
        const qreal r = std::max(0.8, spacing * 0.24 * std::sqrt(density));
        const QPointF c = rect.center();
        const qreal diag = std::hypot(rect.width(), rect.height()) * 0.58;
        painter.translate(c);
        painter.rotate(angle);
        for (qreal y = -diag; y <= diag; y += spacing) {
            for (qreal x = -diag; x <= diag; x += spacing) {
                painter.drawEllipse(QPointF(x, y), r, r);
            }
        }
    }

    painter.restore();
}

void PageRenderer::renderBalloon(
    QPainter &painter,
    const SpeechBalloonNode &balloon,
    const QRectF &pageRect,
    const PageRenderOptions &options,
    bool isSelected)
{
    const QRectF br(
        pageRect.x() + balloon.normalizedRect.x() * pageRect.width(),
        pageRect.y() + balloon.normalizedRect.y() * pageRect.height(),
        std::max(18.0, balloon.normalizedRect.width() * pageRect.width()),
        std::max(14.0, balloon.normalizedRect.height() * pageRect.height()));

    BalloonShape shape = BalloonShape::Rounded;
    qreal borderWidthNorm = 0.004;
    qreal cornerRadiusNorm = 0.03;
    BalloonTailPosition tailPos = BalloonTailPosition::Auto;
    bool dashed = false;
    QColor fillCol(Qt::white);
    QColor borderCol(QStringLiteral("#1a1410"));

    if (options.balloonStyleLibrary && !balloon.styleLibraryId.isEmpty()) {
        if (const BalloonStyle *style = options.balloonStyleLibrary->byId(balloon.styleLibraryId)) {
            shape = style->shape;
            borderWidthNorm = style->borderWidth;
            cornerRadiusNorm = style->cornerRadius;
            tailPos = style->tailPosition;
            dashed = style->dashed;
            if (!style->fillColor.isEmpty()) fillCol = QColor(style->fillColor);
            if (!style->borderColor.isEmpty()) borderCol = QColor(style->borderColor);
        }
    } else if (balloon.styleName.contains(QLatin1String("Shout"), Qt::CaseInsensitive)
               || balloon.styleName.contains(QLatin1String("Burst"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Burst;
    } else if (balloon.styleName.contains(QLatin1String("Thought"), Qt::CaseInsensitive)
               || balloon.styleName.contains(QLatin1String("Cloud"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Cloud;
    } else if (balloon.styleName.contains(QLatin1String("Whisper"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Whisper;
        dashed = true;
    } else if (balloon.styleName.contains(QLatin1String("Caption"), Qt::CaseInsensitive)
               || balloon.styleName.contains(QLatin1String("Narration"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Caption;
        tailPos = BalloonTailPosition::None;
    }

    if (balloon.styleCustomized) {
        if (balloon.shapeOverride >= 0) shape = static_cast<BalloonShape>(balloon.shapeOverride);
        if (balloon.borderWidthOverride > 0.0) borderWidthNorm = balloon.borderWidthOverride;
        if (balloon.cornerRadiusOverride >= 0.0) cornerRadiusNorm = balloon.cornerRadiusOverride;
        if (balloon.tailPositionOverride >= 0) tailPos = static_cast<BalloonTailPosition>(balloon.tailPositionOverride);
        if (balloon.dashedOverrideSet) dashed = balloon.dashedOverride;
        if (!balloon.fillColorOverride.isEmpty()) fillCol = QColor(balloon.fillColorOverride);
        if (!balloon.borderColorOverride.isEmpty()) borderCol = QColor(balloon.borderColorOverride);
    }

    const qreal penWidth = std::max(1.1, borderWidthNorm * std::max(pageRect.width(), pageRect.height()) * 0.55);
    QPen pen(isSelected ? QColor("#c2410c") : borderCol, isSelected ? penWidth + 1.0 : penWidth);
    if (dashed || shape == BalloonShape::Whisper) {
        pen.setStyle(Qt::DashLine);
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(pen);
    painter.setBrush(fillCol);

    const qreal cornerR = std::max(4.0, cornerRadiusNorm * std::min(br.width(), br.height()) * 5.0);
    QPainterPath bodyPath;
    switch (shape) {
    case BalloonShape::Rect:
    case BalloonShape::Caption:
        bodyPath.addRect(br);
        break;
    case BalloonShape::Oval:
        bodyPath.addEllipse(br);
        break;
    case BalloonShape::Cloud:
        bodyPath = buildCloudBalloonPath(br);
        break;
    case BalloonShape::Jagged:
    case BalloonShape::Spike:
    case BalloonShape::Spiked:
        bodyPath.addPolygon(buildStarBalloonPolygon(br, 12, 0.78));
        bodyPath.closeSubpath();
        break;
    case BalloonShape::Burst:
        bodyPath.addPolygon(buildStarBalloonPolygon(br, 16, 0.68));
        bodyPath.closeSubpath();
        break;
    case BalloonShape::Wavy:
        bodyPath = buildWavyBalloonPath(br);
        break;
    case BalloonShape::Heart:
        bodyPath.addPolygon(buildHeartBalloonPolygon(br));
        bodyPath.closeSubpath();
        break;
    case BalloonShape::Whisper:
    case BalloonShape::Rounded:
    default:
        bodyPath.addRoundedRect(br, cornerR, cornerR);
        break;
    }

    /* Curved quadratic Bezier tail unioned seamlessly into balloon ink silhouette */
    if (tailPos != BalloonTailPosition::None && shape != BalloonShape::Caption) {
        const QPointF tailTip(
            pageRect.x() + balloon.tailAnchor.x() * pageRect.width(),
            pageRect.y() + balloon.tailAnchor.y() * pageRect.height());
        if ((tailTip - br.center()).manhattanLength() > std::min(br.width(), br.height()) * 0.25) {
            if (shape == BalloonShape::Cloud || shape == BalloonShape::Whisper) {
                const QPointF mid1 = br.center() * 0.45 + tailTip * 0.55;
                const QPointF mid2 = br.center() * 0.20 + tailTip * 0.80;
                const qreal r1 = std::max(3.0, penWidth * 2.2);
                const qreal r2 = std::max(2.0, penWidth * 1.4);
                painter.drawEllipse(mid1, r1, r1);
                painter.drawEllipse(mid2, r2, r2);
            } else {
                const QPointF dir = tailTip - br.center();
                const QPointF perp(-dir.y(), dir.x());
                const qreal len = std::max(1.0, std::hypot(perp.x(), perp.y()));
                const QPointF perpUnit = perp / len;
                const QPointF offset = perpUnit * std::min(br.width(), br.height()) * 0.14;
                const QPointF ctrlBias = perpUnit * std::min(br.width(), br.height()) * 0.08;
                const QPointF baseA = br.center() + offset;
                const QPointF baseB = br.center() - offset;
                const QPointF ctrlA = (baseA + tailTip) * 0.5 + ctrlBias;
                const QPointF ctrlB = (baseB + tailTip) * 0.5 + ctrlBias;
                QPainterPath tailPath;
                tailPath.moveTo(baseA);
                tailPath.quadTo(ctrlA, tailTip);
                tailPath.quadTo(ctrlB, baseB);
                tailPath.closeSubpath();
                bodyPath = bodyPath.united(tailPath);
            }
        }
    }

    painter.drawPath(bodyPath);

    if (options.burnText
        && qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr
        && !balloon.text.trimmed().isEmpty()) {
        QString fontFamily = QStringLiteral("Segoe UI");
        const qreal scaleFactor = std::max(0.5, pageRect.width() / 720.0);
        qreal fontSizePt = std::clamp(br.height() * 0.105 / scaleFactor, 7.5, 13.0);
        bool bold = false;
        bool italic = false;
        QColor textColor(QStringLiteral("#1a1410"));

        if (options.textStyleLibrary && !balloon.textStyleLibraryId.isEmpty()) {
            if (const TextStyle *ts = options.textStyleLibrary->byId(balloon.textStyleLibraryId)) {
                fontFamily = ts->fontFamily;
                fontSizePt = std::max(7.0, static_cast<qreal>(ts->fontSize));
                bold = ts->bold;
                italic = ts->italic;
                if (!ts->color.isEmpty()) textColor = QColor(ts->color);
            }
        }
        if (balloon.textCustomized) {
            if (!balloon.textFontFamilyOverride.isEmpty()) fontFamily = balloon.textFontFamilyOverride;
            if (balloon.textFontSizeOverride > 0) fontSizePt = balloon.textFontSizeOverride;
            if (balloon.textBoldOverrideSet) bold = balloon.textBoldOverride;
            if (balloon.textItalicOverrideSet) italic = balloon.textItalicOverride;
            if (!balloon.textColorOverride.isEmpty()) textColor = QColor(balloon.textColorOverride);
        }

        QFont font(fontFamily);
        font.setPointSizeF(std::max(6.5, fontSizePt * std::min(scaleFactor, 2.5)));
        font.setBold(bold);
        font.setItalic(italic);
        painter.setFont(font);

        const bool isSpikyShape = (shape == BalloonShape::Burst || shape == BalloonShape::Jagged
            || shape == BalloonShape::Spike || shape == BalloonShape::Spiked);
        const qreal insetFactor = isSpikyShape ? 0.21 : 0.10;
        const QRectF textRect = br.adjusted(
            br.width() * insetFactor,
            br.height() * insetFactor,
            -br.width() * insetFactor,
            -br.height() * insetFactor);

        const bool useVertical = balloon.verticalText || balloon.styleName.contains(QLatin1String("Vertical"), Qt::CaseInsensitive);
        if (balloon.textOutlineWidth > 0.1) {
            QColor outCol = balloon.textOutlineColor.isEmpty() ? QColor(Qt::white) : QColor(balloon.textOutlineColor);
            painter.setPen(outCol);
            const qreal o = std::max(1.0, balloon.textOutlineWidth);
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    if (dx == 0 && dy == 0) continue;
                    const QRectF shifted = textRect.translated(dx * o, dy * o);
                    if (useVertical) drawVerticalMangaText(painter, shifted, balloon.text, false, QString());
                    else painter.drawText(shifted, Qt::AlignCenter | Qt::TextWordWrap, balloon.text);
                }
            }
        }

        painter.setPen(textColor);
        if (useVertical) {
            drawVerticalMangaText(painter, textRect, balloon.text, balloon.rubyEnabled, balloon.rubyText);
        } else if (balloon.rubyEnabled && !balloon.rubyText.isEmpty()) {
            const QFont mainFont = painter.font();
            QFont rubyFont = mainFont;
            rubyFont.setPointSizeF(std::max(5.5, mainFont.pointSizeF() * 0.58));
            const QFontMetricsF mainFm(mainFont);
            const QFontMetricsF rubyFm(rubyFont);
            const QRectF mainMeasure = mainFm.boundingRect(textRect, Qt::AlignCenter | Qt::TextWordWrap, balloon.text);
            const qreal spacing = std::max(1.5, mainFm.height() * 0.10);
            const qreal totalH = rubyFm.height() + spacing + mainMeasure.height();
            qreal ry = std::max(textRect.top(), textRect.center().y() - totalH * 0.5);
            painter.setFont(rubyFont);
            painter.drawText(QRectF(textRect.left(), ry, textRect.width(), rubyFm.height() + 1.0), Qt::AlignCenter, balloon.rubyText);
            ry += rubyFm.height() + spacing;
            painter.setFont(mainFont);
            painter.drawText(QRectF(textRect.left(), ry, textRect.width(), std::max(mainFm.height(), textRect.bottom() - ry)),
                             Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, balloon.text);
        } else {
            painter.drawText(textRect, Qt::AlignCenter | Qt::TextWordWrap, balloon.text);
        }
    }

    painter.restore();
}

void PageRenderer::renderPage(
    QPainter &painter,
    const PageNode &page,
    const QRectF &pageRect,
    const PageRenderOptions &options)
{
    if (pageRect.isEmpty()) {
        return;
    }

    const bool showTone = options.forExport || !options.view || options.view->showTone;
    const bool showFrames = options.forExport || !options.view || options.view->showPanelFrames;
    const bool showDialogue = options.forExport || !options.view || options.view->showDialogue;

    const bool drawPaper = (options.layerMask & PageLayerPaper) != 0;
    const bool drawToneAnd3D = (options.layerMask & PageLayerToneAnd3D) != 0;
    const bool draw3DInk = (options.layerMask & PageLayer3DInk) != 0;
    const bool drawManual = (options.layerMask & PageLayerManualArt) != 0;
    const bool drawFrames = showFrames && ((options.layerMask & PageLayerPanelFrames) != 0);
    const bool drawBalloons = showDialogue && ((options.layerMask & PageLayerBalloons) != 0);

    if (drawPaper) {
        /* Clean manga white sheet background */
        painter.fillRect(pageRect, Qt::white);
    }

    /* Render each panel: background -> tone -> 3D LT stage (if enabled) -> objects -> panel strokes -> frame border -> balloons */
    for (int i = 0; i < page.panels.size(); ++i) {
        const PanelNode &panel = page.panels[i];
        const QRectF pr = panelRectInPage(pageRect, panel);
        if (pr.width() < 2.0 || pr.height() < 2.0) {
            continue;
        }
        const QPainterPath panelPath = panelClipPathInPage(pageRect, panel);

        painter.save();
        painter.setClipPath(panelPath);

        if (drawPaper) {
            painter.fillRect(pr, Qt::white);
        }

        if (showTone && drawToneAnd3D) {
            renderTonePattern(painter, pr.adjusted(2.0, 2.0, -2.0, -2.0), panel, options.screentoneLibrary);
        }

        if (panel.scene3d.enabled && options.panel3DManager && (drawToneAnd3D || draw3DInk)) {
            const int targetW = std::clamp(qRound(pr.width()), 128, options.forExport ? 2048 : 960);
            const int targetH = std::clamp(qRound(pr.height()), 128, options.forExport ? 2048 : 960);
            const Render3D::LtRenderOutput ltOut =
                options.panel3DManager->renderPanelScene(panel.scene3d, targetW, targetH, options.forExport);
            if (ltOut.success) {
                if (drawToneAnd3D && draw3DInk && !ltOut.compositePreview.isNull()) {
                    painter.drawImage(pr, ltOut.compositePreview);
                } else if (drawToneAnd3D && !ltOut.toneLayer.isNull()) {
                    painter.drawImage(pr, ltOut.toneLayer);
                } else if (draw3DInk && !ltOut.inkLayer.isNull()) {
                    painter.drawImage(pr, ltOut.inkLayer);
                }
            }
        }

        if (drawManual) {
            drawPanelObjects(painter, page, panel, pageRect);
            drawPanelStrokes(painter, page, panel.strokes, pr);
        }

        painter.restore();

        if (drawFrames) {
            const qreal borderPx = std::max(1.5, pageRect.width() * 0.0032);
            const bool active = options.showGuidesAndMeta && (i == options.activePanelIndex);
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing, panel.polygonCorners.size() >= 3);
            painter.setPen(QPen(active ? QColor("#dc3d34") : QColor("#141210"), active ? borderPx + 1.0 : borderPx));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(panelPath);
            painter.restore();
        }

        if (drawBalloons) {
            for (int b = 0; b < panel.balloons.size(); ++b) {
                const bool bSel = options.showGuidesAndMeta && (i == options.activePanelIndex) && (b == options.activeBalloonIndex);
                renderBalloon(painter, panel.balloons[b], pageRect, options, bSel);
            }
        }
    }

    /* Loose page-level strokes & balloons outside individual panel frames */
    if (drawManual) {
        drawPanelStrokes(painter, page, page.looseStrokes, pageRect);
    }
    if (drawBalloons) {
        for (int b = 0; b < page.looseBalloons.size(); ++b) {
            renderBalloon(painter, page.looseBalloons[b], pageRect, options, false);
        }
    }
}
