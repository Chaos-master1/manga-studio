#include "PageRenderer.h"
#include "core/text/JapaneseTextShaper.h"
#include "Panel3DManager.h"
#include "drawing/Blend2DCanvasBridge.h"
#include "drawing/MyPaintBrushEngine.h"
#include "drawing/StrokeEngine.h"
#include "library/BalloonStyleLibrary.h"
#include "library/ScreentoneLibrary.h"
#include "library/TextStyleLibrary.h"
#include "../render3d/WicImageCodec.h"

#include <QCache>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <functional>

#include <QCoreApplication>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QTextLayout>
#include <QTextOption>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <mutex>

namespace
{

bool containsCjkChar(const QString &s)
{
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if ((u >= 0x3040 && u <= 0x30FF) || (u >= 0x4E00 && u <= 0x9FFF)
            || (u >= 0x3400 && u <= 0x4DBF) || (u >= 0xAC00 && u <= 0xD7AF)) {
            return true;
        }
    }
    return false;
}

void ensureMangaFontsLoaded(QString *outDialogueFamily, QString *outSfxFamily)
{
    static std::once_flag s_once;
    static QString s_dialogueFamily = QStringLiteral("Comic Sans MS");
    static QString s_sfxFamily = QStringLiteral("Impact");

    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr) {
        std::call_once(s_once, []() {
            const int dId = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/ComicNeue-Bold.ttf"));
            if (dId >= 0) {
                const QStringList fams = QFontDatabase::applicationFontFamilies(dId);
                if (!fams.isEmpty()) s_dialogueFamily = fams.first();
            }
            const int sId = QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/Bangers-Regular.ttf"));
            if (sId >= 0) {
                const QStringList fams = QFontDatabase::applicationFontFamilies(sId);
                if (!fams.isEmpty()) s_sfxFamily = fams.first();
            }
        });
    }
    if (outDialogueFamily) *outDialogueFamily = s_dialogueFamily;
    if (outSfxFamily) *outSfxFamily = s_sfxFamily;
}

QString mangaDialogueFontFamily()
{
    QString fam;
    ensureMangaFontsLoaded(&fam, nullptr);
    return fam;
}

QString mangaSfxFontFamily()
{
    QString fam;
    ensureMangaFontsLoaded(nullptr, &fam);
    return fam;
}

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
        if (c.isHighSurrogate() && i + 1 < n && text[i + 1].isLowSurrogate()) {
            tokens.append({text.mid(i, 2), false, false});
            ++i;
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
                tcyFont.setPixelSize(qMax(4, qRound(mainFont.pixelSize() * 0.80)));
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
        rubyFont.setPixelSize(qMax(4, qRound(mainFont.pixelSize() * 0.52)));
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


QImage loadImageCached(const QString &rawPath, const QString &blobsRoot);

int defaultManualLayerIndex(const PageNode &page)
{
    for (int i = 0; i < page.layers.size(); ++i) {
        if (page.layers[i].name.compare(QStringLiteral("Drawing"), Qt::CaseInsensitive) == 0) return i;
    }
    return page.layers.isEmpty() ? -1 : 0;
}

int resolveItemLayerIndex(const PageNode &page, const QString &layerId, const QString &layerName)
{
    if (!layerId.isEmpty()) {
        for (int i = 0; i < page.layers.size(); ++i) {
            if (page.layers[i].id == layerId) return i;
        }
    }
    if (!layerName.isEmpty()) {
        for (int i = 0; i < page.layers.size(); ++i) {
            if (page.layers[i].name.compare(layerName, Qt::CaseInsensitive) == 0) return i;
        }
    }
    return defaultManualLayerIndex(page);
}

void drawPanelObjects(
    QPainter &painter,
    const PageNode &page,
    const PanelNode &panel,
    const QRectF &pageRect,
    const PageRenderOptions &options,
    int filterLayerIndex,
    bool filterByLayer)
{
    QList<SceneObjectNode> sorted = panel.objects;
    std::stable_sort(sorted.begin(), sorted.end(), [](const SceneObjectNode &a, const SceneObjectNode &b) {
        return a.depth < b.depth;
    });

    for (const SceneObjectNode &obj : sorted) {
        qreal layerOpacity = 1.0;
        if (filterByLayer) {
            if (resolveItemLayerIndex(page, obj.layerId, obj.layerName) != filterLayerIndex) {
                continue;
            }
        } else {
            if (!isLayerVisible(page, obj.layerName, &layerOpacity)) {
                continue;
            }
        }
        const QRectF objRect(
            pageRect.x() + obj.normalizedRect.x() * pageRect.width(),
            pageRect.y() + obj.normalizedRect.y() * pageRect.height(),
            std::max(4.0, obj.normalizedRect.width() * pageRect.width()),
            std::max(4.0, obj.normalizedRect.height() * pageRect.height()));

        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setOpacity(qBound(0.0, obj.opacity * layerOpacity, 1.0));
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

        QImage materialImage;
        if (!obj.materialAssetId.isEmpty() && options.materialAssets) {
            for (const MaterialAsset &ma : *options.materialAssets) {
                if (ma.id == obj.materialAssetId && !ma.filePath.isEmpty()) {
                    materialImage = loadImageCached(ma.filePath, options.blobsRootPath);
                    break;
                }
            }
        }

        if (isSfx) {
            const QString key = obj.label.toLower() + QLatin1Char(' ') + obj.sourceName.toLower();
            const bool ambientSfx =
                key.contains(QLatin1String("ambient:")) || key.contains(QLatin1String("clean:"))
                || key.contains(QLatin1String("shaaa")) || key.contains(QLatin1String("klick"))
                || key.contains(QLatin1String("tick")) || key.contains(QLatin1String("gooon"))
                || key.contains(QLatin1String("fin")) || key.contains(QLatin1String("end"))
                || key.contains(QLatin1String("one-shot")) || key.contains(QStringLiteral("ゴゴゴ"))
                || key.contains(QStringLiteral("ザアァァ")) || key.contains(QStringLiteral("完"));
            const QPointF c = objRect.center();
            const qreal rx = objRect.width() * 0.48;
            const qreal ry = objRect.height() * 0.46;
            const qreal inkW = std::max(1.4, pageRect.width() * 0.0028);

            if (key.contains(QLatin1String("slash")) || key.contains(QLatin1String("shing")) || key.contains(QLatin1String("zash"))) {
                // Authentic B&W manga sword-slash: crisp white knockout + razor black ink + kinetic streaks
                QPainterPath swoosh;
                swoosh.moveTo(objRect.left() + objRect.width() * 0.04, objRect.bottom() - objRect.height() * 0.14);
                swoosh.quadTo(QPointF(c.x() - rx * 0.12, objRect.top() + objRect.height() * 0.08),
                              QPointF(objRect.right() - objRect.width() * 0.03, objRect.top() + objRect.height() * 0.16));
                swoosh.quadTo(QPointF(c.x() + rx * 0.08, objRect.top() + objRect.height() * 0.34),
                              QPointF(objRect.left() + objRect.width() * 0.04, objRect.bottom() - objRect.height() * 0.14));
                painter.setPen(QPen(QColor("#111111"), inkW * 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.setBrush(QColor("#ffffff"));
                painter.drawPath(swoosh);
                painter.setPen(QPen(QColor("#111111"), std::max(0.9, inkW * 0.60), Qt::SolidLine, Qt::RoundCap));
                painter.drawLine(QPointF(objRect.left() + objRect.width() * 0.10, objRect.bottom() - objRect.height() * 0.04),
                                 QPointF(objRect.right() - objRect.width() * 0.12, objRect.top() + objRect.height() * 0.28));
            } else if (key.contains(QLatin1String("sparkle")) || key.contains(QLatin1String("star"))) {
                auto draw4PtStar = [&](const QPointF &sc, qreal rad) {
                    QPainterPath st;
                    st.moveTo(sc.x(), sc.y() - rad);
                    st.quadTo(sc.x(), sc.y(), sc.x() + rad, sc.y());
                    st.quadTo(sc.x(), sc.y(), sc.x() - rad, sc.y());
                    st.quadTo(sc.x(), sc.y(), sc.x(), sc.y() + rad);
                    st.quadTo(sc.x(), sc.y(), sc.x(), sc.y() - rad);
                    painter.drawPath(st);
                };
                painter.setPen(QPen(QColor("#111111"), inkW));
                painter.setBrush(QColor("#ffffff"));
                draw4PtStar(c, std::min(rx, ry) * 0.88);
                draw4PtStar(QPointF(c.x() - rx * 0.65, c.y() - ry * 0.45), std::min(rx, ry) * 0.38);
                draw4PtStar(QPointF(c.x() + rx * 0.68, c.y() + ry * 0.42), std::min(rx, ry) * 0.34);
            } else if (!ambientSfx) {
                QPolygonF burst;
                const int pts = 20;
                for (int k = 0; k < pts; ++k) {
                    const qreal a = (2.0 * M_PI * k) / pts;
                    const qreal s = (k % 2 == 0) ? 1.04 : 0.66;
                    burst << QPointF(c.x() + rx * s * std::cos(a), c.y() + ry * s * std::sin(a));
                }
                painter.setPen(QPen(QColor("#111111"), inkW * 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.setBrush(QColor("#ffffff"));
                painter.drawPolygon(burst);
            }

            QString sfxDisplay = obj.label;
            for (const QString &pfx : {QStringLiteral("ambient:"), QStringLiteral("clean:"), QStringLiteral("slash:")}) {
                if (sfxDisplay.startsWith(pfx, Qt::CaseInsensitive)) {
                    sfxDisplay = sfxDisplay.mid(pfx.size()).trimmed();
                    break;
                }
            }
            if (isGuiApp && !sfxDisplay.isEmpty() && objRect.width() > 14.0 && objRect.height() > 10.0) {
                const bool isTitleBadge = key.contains(QLatin1String("fin"))
                    || key.contains(QLatin1String("end"))
                    || key.contains(QLatin1String("one-shot"));
                /* Render curved vector SFX lettering via HarfBuzz + FreeType outlines along an arc path */
                QPainterPath sfxArc;
                if (isTitleBadge) {
                    sfxArc.moveTo(objRect.left() + objRect.width() * 0.04, objRect.center().y() + objRect.height() * 0.04);
                    sfxArc.quadTo(
                        QPointF(objRect.center().x(), objRect.center().y() - objRect.height() * 0.04),
                        QPointF(objRect.right() - objRect.width() * 0.04, objRect.center().y() + objRect.height() * 0.04));
                } else {
                    sfxArc.moveTo(objRect.left() + objRect.width() * 0.08, objRect.center().y() + objRect.height() * 0.14);
                    sfxArc.quadTo(
                        QPointF(objRect.center().x(), objRect.center().y() - objRect.height() * 0.14),
                        QPointF(objRect.right() - objRect.width() * 0.08, objRect.center().y() + objRect.height() * 0.06));
                }
                JapaneseTextShaper::VerticalLayoutOptions sfxOpts;
                sfxOpts.fontFamily = mangaSfxFontFamily();
                sfxOpts.bold = true;
                sfxOpts.italic = !isTitleBadge;
                const qreal maxByWidth = (objRect.width() * (isTitleBadge ? 0.90 : 0.84))
                    / std::max(3.5, static_cast<qreal>(sfxDisplay.size()) * 0.68);
                sfxOpts.fontSizePx = qMax(8.0, std::min(objRect.height() * 0.36, maxByWidth));
                const JapaneseTextShaper::ShapedPathText shapedSfx =
                    JapaneseTextShaper::layoutTextOnPath(sfxDisplay, sfxArc, sfxOpts);
                const QColor fillInk = sfxDisplay.contains(QLatin1String("DOOM"), Qt::CaseInsensitive)
                    ? QColor("#dc3d34") : QColor("#141210");
                if (shapedSfx.usedHarfBuzz && !shapedSfx.glyphPath.isEmpty()) {
                    painter.save();
                    painter.setRenderHint(QPainter::Antialiasing, true);
                    const qreal strokeRef = std::min(objRect.height(), sfxOpts.fontSizePx * 2.4);
                    const qreal whiteW = qMax(2.2, strokeRef * 0.056);
                    const qreal outerInkW = whiteW + qMax(1.4, strokeRef * 0.032);
                    /* Wave 44: Bold double-stroked SFX (outer dark ink -> white halo -> solid fill) */
                    painter.setPen(QPen(QColor("#0a0a0c"), outerInkW, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawPath(shapedSfx.glyphPath);
                    painter.setPen(QPen(QColor(Qt::white), whiteW, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawPath(shapedSfx.glyphPath);
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(fillInk);
                    painter.drawPath(shapedSfx.glyphPath);
                    painter.restore();
                } else {
                    QFont f(mangaSfxFontFamily());
                    f.setBold(true);
                    f.setItalic(true);
                    f.setPixelSize(qMax(6, qRound(std::min(objRect.height() * 0.34, maxByWidth))));
                    painter.setFont(f);
                    painter.save();
                    painter.translate(c);
                    painter.rotate(-6.0);
                    painter.translate(-c);
                    const qreal dOut = qMax(1.8, objRect.height() * 0.024);
                    const qreal dWht = qMax(1.0, objRect.height() * 0.013);
                    painter.setPen(QColor("#0a0a0c"));
                    for (int dx = -1; dx <= 1; ++dx) {
                        for (int dy = -1; dy <= 1; ++dy) {
                            if (dx != 0 || dy != 0) {
                                painter.drawText(objRect.translated(dx * dOut, dy * dOut), Qt::AlignCenter, sfxDisplay);
                            }
                        }
                    }
                    painter.setPen(QColor(Qt::white));
                    for (int dx = -1; dx <= 1; ++dx) {
                        for (int dy = -1; dy <= 1; ++dy) {
                            if (dx != 0 || dy != 0) {
                                painter.drawText(objRect.translated(dx * dWht, dy * dWht), Qt::AlignCenter, sfxDisplay);
                            }
                        }
                    }
                    painter.setPen(fillInk);
                    painter.drawText(objRect, Qt::AlignCenter, sfxDisplay);
                    painter.restore();
                }
            }
        } else if (!materialImage.isNull()) {
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            QSizeF fitSize = materialImage.size();
            fitSize.scale(objRect.size(), Qt::KeepAspectRatio);
            const QRectF dst(
                QPointF(objRect.center().x() - fitSize.width() * 0.5, objRect.center().y() - fitSize.height() * 0.5),
                fitSize);
            painter.drawImage(dst, materialImage);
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
                f.setPixelSize(qMax(5, qRound(objRect.height() * 0.18)));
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
    const QRectF &targetRect,
    int filterLayerIndex,
    bool filterByLayer,
    qreal pxPerMm = 0.0,
    bool useBlend2D = true)
{
    const bool lockAlpha = filterByLayer && filterLayerIndex >= 0
        && filterLayerIndex < page.layers.size()
        && page.layers[filterLayerIndex].lockTransparency;
    bool drewAlphaBase = false;
    if (lockAlpha && !page.layers[filterLayerIndex].rasterImagePath.trimmed().isEmpty()) {
        drewAlphaBase = true;
    }

    const int tw = qRound(targetRect.width());
    const int th = qRound(targetRect.height());
    const bool canBuffer = (tw >= 4 && th >= 4 && tw <= 4096 && th <= 4096);

    QList<StrokeNode> visibleStrokes;
    QList<qreal> visibleOpacities;
    visibleStrokes.reserve(strokes.size());
    visibleOpacities.reserve(strokes.size());
    for (const StrokeNode &stroke : strokes) {
        qreal layerOpacity = 1.0;
        if (filterByLayer) {
            if (resolveItemLayerIndex(page, stroke.layerId, stroke.layerName) != filterLayerIndex) {
                continue;
            }
        } else {
            if (!isLayerVisible(page, stroke.layerName, &layerOpacity)) {
                continue;
            }
        }
        visibleStrokes.append(stroke);
        visibleOpacities.append(layerOpacity);
    }

    int idx = 0;
    while (idx < visibleStrokes.size()) {
        const StrokeNode &cur = visibleStrokes[idx];
        const qreal layerOpacity = visibleOpacities[idx];

        if (cur.tool.compare(QLatin1String("Eraser"), Qt::CaseInsensitive) == 0) {
            if (!lockAlpha) {
                StrokeEngine::paintEraserTo(painter, cur, targetRect, pxPerMm);
            }
            ++idx;
            continue;
        }

        /* Wave 42: Batch contiguous MyPaint strokes onto one shared premultiplied canvas so smudging interacts! */
        if (canBuffer && MyPaintBrushEngine::isMyPaintPreset(cur.brushPresetId)) {
            QImage mpBuf(tw, th, QImage::Format_ARGB32_Premultiplied);
            mpBuf.fill(Qt::transparent);
            const QRectF localRect(0.0, 0.0, tw, th);
            while (idx < visibleStrokes.size()
                   && visibleStrokes[idx].tool.compare(QLatin1String("Eraser"), Qt::CaseInsensitive) != 0
                   && MyPaintBrushEngine::isMyPaintPreset(visibleStrokes[idx].brushPresetId)) {
                StrokeNode sc = visibleStrokes[idx];
                sc.opacity = qBound(0.0, sc.opacity * visibleOpacities[idx], 1.0);
                MyPaintBrushEngine::renderStrokeWithMyPaint(mpBuf, sc, localRect, pxPerMm);
                ++idx;
            }
            painter.save();
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            if (lockAlpha && drewAlphaBase) {
                painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
            }
            painter.drawImage(targetRect, mpBuf);
            painter.restore();
            drewAlphaBase = true;
            continue;
        }

        /* Wave 42: Route contiguous runs of >= 4 standard vector strokes through Blend2D AVX2 JIT! */
        auto isB2dEligible = [](const StrokeNode &s) {
            return s.points.size() >= 2
                && s.tool.compare(QLatin1String("Eraser"), Qt::CaseInsensitive) != 0
                && s.tool.compare(QLatin1String("Fill"), Qt::CaseInsensitive) != 0
                && s.tool.compare(QLatin1String("Gradient"), Qt::CaseInsensitive) != 0
                && !MyPaintBrushEngine::isMyPaintPreset(s.brushPresetId)
                && s.brushPresetId != QLatin1String("organic_sumie")
                && s.brushPresetId != QLatin1String("dry_brush");
        };
        if (useBlend2D && !lockAlpha && canBuffer && isB2dEligible(cur)) {
            int endIdx = idx;
            while (endIdx < visibleStrokes.size() && isB2dEligible(visibleStrokes[endIdx])) {
                ++endIdx;
            }
            if ((endIdx - idx) >= 4) {
                QList<StrokeNode> batch;
                batch.reserve(endIdx - idx);
                for (int k = idx; k < endIdx; ++k) {
                    StrokeNode sc = visibleStrokes[k];
                    sc.opacity = qBound(0.0, sc.opacity * visibleOpacities[k], 1.0);
                    batch.append(std::move(sc));
                }
                QImage b2dBuf(tw, th, QImage::Format_ARGB32_Premultiplied);
                b2dBuf.fill(Qt::transparent);
                if (Blend2DCanvasBridge::renderStrokesToImage(b2dBuf, batch, QRectF(0.0, 0.0, tw, th), pxPerMm)) {
                    painter.save();
                    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                    painter.drawImage(targetRect, b2dBuf);
                    painter.restore();
                    drewAlphaBase = true;
                    idx = endIdx;
                    continue;
                }
            }
        }

        painter.save();
        if (lockAlpha && drewAlphaBase) {
            painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        }
        StrokeEngine::paintToWithOpacity(painter, cur, targetRect, layerOpacity * qBound(0.0, cur.opacity, 1.0), pxPerMm);
        painter.restore();
        drewAlphaBase = true;
        ++idx;
    }
}

bool hasEraserOnLayer(const QList<StrokeNode> &strokes, const PageNode &page, int layerIndex, bool filterByLayer)
{
    for (const StrokeNode &s : strokes) {
        if (s.tool.compare(QLatin1String("Eraser"), Qt::CaseInsensitive) != 0) continue;
        if (!filterByLayer) return true;
        if (resolveItemLayerIndex(page, s.layerId, s.layerName) == layerIndex) return true;
    }
    return false;
}

QImage loadImageCached(const QString &rawPath, const QString &blobsRoot)
{
    if (rawPath.trimmed().isEmpty()) {
        return QImage();
    }
    QString resolved = rawPath;
    if (!QFileInfo::exists(resolved) && !blobsRoot.isEmpty()) {
        const QString candidate = QDir(blobsRoot).filePath(rawPath);
        if (QFileInfo::exists(candidate)) resolved = candidate;
    }
    const QFileInfo fi(resolved);
    if (!fi.exists() || !fi.isFile()) {
        return QImage();
    }
    const QString absPath = fi.absoluteFilePath();
    const QString key = absPath + QLatin1Char('|') + QString::number(fi.lastModified().toMSecsSinceEpoch());
    static QMutex s_imgCacheMutex;
    static QCache<QString, QImage> s_imgCache(64);
    {
        QMutexLocker lock(&s_imgCacheMutex);
        if (const QImage *hit = s_imgCache.object(key)) {
            return *hit;
        }
    }
    QImage img = Render3D::WicImageCodec::loadFromFile(absPath);
    if (img.isNull()) {
        img = QImage(absPath);
    }
    if (img.isNull()) {
        return QImage();
    }
    if (static_cast<qint64>(img.width()) * img.height() <= 40000000LL) {
        QMutexLocker lock(&s_imgCacheMutex);
        s_imgCache.insert(key, new QImage(img));
    }
    return img;
}

QImage buildAlphaMaskFromLuminance(const QImage &src, int w, int h)
{
    QImage out(w, h, QImage::Format_Alpha8);
    if (src.isNull()) {
        out.fill(255);
        return out;
    }
    const QImage scaled = src.convertToFormat(QImage::Format_RGB32).scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (int y = 0; y < h; ++y) {
        uchar *dst = out.scanLine(y);
        const QRgb *srcLine = reinterpret_cast<const QRgb *>(scaled.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            dst[x] = static_cast<uchar>(qGray(srcLine[x]));
        }
    }
    return out;
}

QImage tintedInkImage(const QImage &ink, const QColor &color, qreal alphaScale)
{
    if (ink.isNull()) return QImage();
    QImage out = ink.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    QColor c = color;
    c.setAlphaF(qBound(0.0, alphaScale, 1.0));
    p.fillRect(out.rect(), c);
    p.end();
    return out;
}

struct LayerBatchItem
{
    int layerIndex = -1;
    const LayerNode *layer = nullptr;
    bool forceSurface = false;
    std::function<void(QPainter &)> draw;
};

struct ScopeEntry
{
    bool isGroup = false;
    int groupIndex = -1;
    int batchIndex = -1;
};

const LayerGroup *findGroupById(const PageNode &page, const QString &groupId)
{
    for (const LayerGroup &g : page.layerGroups) {
        if (g.id == groupId) return &g;
    }
    return nullptr;
}

int indexOfGroup(const PageNode &page, const QString &groupId)
{
    for (int i = 0; i < page.layerGroups.size(); ++i) {
        if (page.layerGroups[i].id == groupId) return i;
    }
    return -1;
}

QList<ScopeEntry> buildScopeEntries(const PageNode &page, const QList<LayerBatchItem> &batches, const QString &parentGroupId)
{
    QList<ScopeEntry> out;
    QSet<QString> emittedGroups;
    auto bubbleTopAncestorInScope = [&](const QString &groupId) -> int {
        QString cur = groupId;
        QSet<QString> seen;
        while (!cur.isEmpty() && !seen.contains(cur)) {
            seen.insert(cur);
            const LayerGroup *g = findGroupById(page, cur);
            if (!g) {
                return -1;
            }
            if (g->parentGroupId == parentGroupId) {
                return indexOfGroup(page, g->id);
            }
            cur = g->parentGroupId;
        }
        return -1;
    };
    for (int bi = 0; bi < batches.size(); ++bi) {
        const LayerBatchItem &b = batches[bi];
        const QString lg = b.layer ? b.layer->layerGroupId : QString();
        if (lg == parentGroupId) {
            ScopeEntry e;
            e.batchIndex = bi;
            out.append(e);
        } else if (!lg.isEmpty()) {
            const int topGroupIdx = bubbleTopAncestorInScope(lg);
            if (topGroupIdx >= 0 && topGroupIdx < page.layerGroups.size()) {
                const QString &topId = page.layerGroups[topGroupIdx].id;
                if (!emittedGroups.contains(topId)) {
                    emittedGroups.insert(topId);
                    ScopeEntry ge;
                    ge.isGroup = true;
                    ge.groupIndex = topGroupIdx;
                    out.append(ge);
                }
            } else if (parentGroupId.isEmpty() && !findGroupById(page, lg)) {
                /* Orphan layer referencing a deleted/missing group still renders at root scope */
                ScopeEntry e;
                e.batchIndex = bi;
                out.append(e);
            }
        }
    }
    return out;
}

bool entriesContainClipped(const QList<ScopeEntry> &entries, const QList<LayerBatchItem> &batches, const PageNode &page, int depth = 0)
{
    if (depth > 32) return false;
    for (const ScopeEntry &e : entries) {
        if (!e.isGroup) {
            const LayerNode *l = batches[e.batchIndex].layer;
            if (l && l->clipped) return true;
        } else if (e.groupIndex >= 0 && e.groupIndex < page.layerGroups.size()) {
            const QList<ScopeEntry> child = buildScopeEntries(page, batches, page.layerGroups[e.groupIndex].id);
            if (entriesContainClipped(child, batches, page, depth + 1)) return true;
        }
    }
    return false;
}

void setupSurfacePainter(QPainter &p, const QRectF &pageRect, int imgW, int imgH)
{
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setWindow(QRect(0, 0, imgW, imgH));
    p.setViewport(QRect(0, 0, imgW, imgH));
    p.translate(-pageRect.left(), -pageRect.top());
}

void renderScopeEntries(
    QPainter &outPainter,
    const QList<ScopeEntry> &entries,
    const QList<LayerBatchItem> &batches,
    const PageNode &page,
    const QRectF &pageRect,
    int imgW,
    int imgH,
    const PageRenderOptions &options);

void renderLayerBatchToSurface(
    QImage &layerImg,
    const LayerBatchItem &b,
    const PageNode &page,
    const QRectF &pageRect,
    const PageRenderOptions &options,
    int imgW,
    int imgH)
{
    Q_UNUSED(page);
    {
        QPainter lp(&layerImg);
        setupSurfacePainter(lp, pageRect, imgW, imgH);
        b.draw(lp);
        lp.end();
    }
    const LayerNode *L = b.layer;
    if (L && !L->maskBlobId.isEmpty()) {
        const QImage msrc = loadImageCached(L->maskBlobId, options.blobsRootPath);
        if (!msrc.isNull()) {
            const QImage alphaMask = buildAlphaMaskFromLuminance(msrc, imgW, imgH);
            QPainter mp(&layerImg);
            mp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            mp.drawImage(0, 0, alphaMask);
            mp.end();
        }
    }
}

void compositeLayerSurface(
    QPainter &outPainter,
    const QImage &surface,
    const QRectF &pageRect,
    LayerBlendMode blendMode,
    qreal opacity)
{
    outPainter.save();
    outPainter.setCompositionMode(PageRenderer::layerBlendCompositionMode(blendMode));
    outPainter.setOpacity(qBound(0.0, opacity, 1.0));
    outPainter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    outPainter.drawImage(pageRect, surface);
    outPainter.restore();
}

void renderScopeEntries(
    QPainter &outPainter,
    const QList<ScopeEntry> &entries,
    const QList<LayerBatchItem> &batches,
    const PageNode &page,
    const QRectF &pageRect,
    int imgW,
    int imgH,
    const PageRenderOptions &options)
{
    QVector<bool> hasClippedAfter(entries.size(), false);
    auto isDirectClippedEntry = [&](const ScopeEntry &e) -> bool {
        if (e.isGroup) return false;
        const LayerNode *l = batches[e.batchIndex].layer;
        return l && l->clipped;
    };
    for (int i = 0; i < entries.size(); ++i) {
        if (isDirectClippedEntry(entries[i])) {
            continue;
        }
        bool clippedInRun = false;
        for (int j = i + 1; j < entries.size(); ++j) {
            if (!isDirectClippedEntry(entries[j])) {
                break;
            }
            clippedInRun = true;
        }
        hasClippedAfter[i] = clippedInRun;
    }

    QImage clipBaseImg;
    for (int idx = 0; idx < entries.size(); ++idx) {
        const ScopeEntry &e = entries[idx];
        if (e.isGroup) {
            if (e.groupIndex < 0 || e.groupIndex >= page.layerGroups.size()) continue;
            const LayerGroup &g = page.layerGroups[e.groupIndex];
            if (!g.visible) {
                clipBaseImg = QImage();
                continue;
            }
            const QList<ScopeEntry> child = buildScopeEntries(page, batches, g.id);
            if (child.isEmpty()) {
                clipBaseImg = QImage();
                continue;
            }

            const bool childClipped = entriesContainClipped(child, batches, page);
            const bool needGroupSurface = (g.blendMode != LayerBlendMode::Normal || g.opacity < 0.999
                || hasClippedAfter[idx] || childClipped);
            if (!needGroupSurface) {
                renderScopeEntries(outPainter, child, batches, page, pageRect, imgW, imgH, options);
                clipBaseImg = QImage();
                continue;
            }
            QImage groupImg(imgW, imgH, QImage::Format_ARGB32_Premultiplied);
            groupImg.fill(Qt::transparent);
            {
                QPainter gp(&groupImg);
                setupSurfacePainter(gp, pageRect, imgW, imgH);
                renderScopeEntries(gp, child, batches, page, pageRect, imgW, imgH, options);
                gp.end();
            }
            compositeLayerSurface(outPainter, groupImg, pageRect, g.blendMode, g.opacity);
            if (hasClippedAfter[idx]) {
                clipBaseImg = groupImg;
            } else {
                clipBaseImg = QImage();
            }
        } else {
            const LayerBatchItem &b = batches[e.batchIndex];
            const LayerNode *L = b.layer;
            if (L && !PageRenderer::isLayerAndGroupVisible(page, L)) {
                if (!L->clipped) {
                    clipBaseImg = QImage();
                }
                continue;
            }

            const bool needSurface = b.forceSurface
                || (L && (L->blendMode != LayerBlendMode::Normal || L->opacity < 0.999
                          || L->clipped || L->lockTransparency || !L->maskBlobId.isEmpty()))
                || hasClippedAfter[idx];

            if (!needSurface) {
                outPainter.save();
                if (L) {
                    outPainter.setOpacity(qBound(0.0, L->opacity, 1.0));
                    outPainter.setCompositionMode(PageRenderer::layerBlendCompositionMode(L->blendMode));
                }
                b.draw(outPainter);
                outPainter.restore();
            } else {
                QImage layerImg(imgW, imgH, QImage::Format_ARGB32_Premultiplied);
                layerImg.fill(Qt::transparent);
                renderLayerBatchToSurface(layerImg, b, page, pageRect, options, imgW, imgH);

                if (L && L->clipped) {
                    if (clipBaseImg.isNull()) {
                        layerImg.fill(Qt::transparent);
                    } else {
                        QPainter clp(&layerImg);
                        clp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
                        clp.drawImage(0, 0, clipBaseImg);
                        clp.end();
                    }
                }

                compositeLayerSurface(
                    outPainter,
                    layerImg,
                    pageRect,
                    L ? L->blendMode : LayerBlendMode::Normal,
                    L ? L->opacity : 1.0);

                if (hasClippedAfter[idx] && !(L && L->clipped)) {
                    clipBaseImg = layerImg;
                }
            }
        }
    }
}

QImage renderIsolatedStrokes(
    const PageNode &page,
    const QList<StrokeNode> &strokes,
    const QRectF &pageRect,
    const QRectF &strokeTargetRect,
    int imgW,
    int imgH,
    bool applyEraserClear,
    qreal pxPerMm = 0.0,
    bool useBlend2D = true)
{
    QImage img(imgW, imgH, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    setupSurfacePainter(p, pageRect, imgW, imgH);
    drawPanelStrokes(p, page, strokes, strokeTargetRect, -1, false, pxPerMm, useBlend2D);
    p.end();
    Q_UNUSED(applyEraserClear);
    return img;
}
} // namespace

QPainter::CompositionMode PageRenderer::layerBlendCompositionMode(LayerBlendMode mode)
{
    switch (mode) {
    case LayerBlendMode::Normal:     return QPainter::CompositionMode_SourceOver;
    case LayerBlendMode::Multiply:   return QPainter::CompositionMode_Multiply;
    case LayerBlendMode::Screen:     return QPainter::CompositionMode_Screen;
    case LayerBlendMode::Overlay:    return QPainter::CompositionMode_Overlay;
    case LayerBlendMode::Darken:     return QPainter::CompositionMode_Darken;
    case LayerBlendMode::Lighten:    return QPainter::CompositionMode_Lighten;
    case LayerBlendMode::ColorDodge: return QPainter::CompositionMode_ColorDodge;
    case LayerBlendMode::ColorBurn:  return QPainter::CompositionMode_ColorBurn;
    case LayerBlendMode::HardLight:  return QPainter::CompositionMode_HardLight;
    case LayerBlendMode::SoftLight:  return QPainter::CompositionMode_SoftLight;
    case LayerBlendMode::Difference: return QPainter::CompositionMode_Difference;
    case LayerBlendMode::Exclusion:  return QPainter::CompositionMode_Exclusion;
    }
    return QPainter::CompositionMode_SourceOver;
}

const LayerNode *PageRenderer::findLayerForItem(const PageNode &page, const QString &layerId, const QString &layerName)
{
    if (!layerId.isEmpty()) {
        for (const LayerNode &l : page.layers) {
            if (l.id == layerId) return &l;
        }
    }
    if (!layerName.isEmpty()) {
        for (const LayerNode &l : page.layers) {
            if (l.name.compare(layerName, Qt::CaseInsensitive) == 0) return &l;
        }
    }
    return nullptr;
}

bool PageRenderer::isLayerAndGroupVisible(const PageNode &page, const LayerNode *layer)
{
    if (!layer || !layer->visible || layer->opacity <= 0.005) {
        return false;
    }
    QString gid = layer->layerGroupId;
    int guard = 0;
    while (!gid.isEmpty() && guard++ < 32) {
        const LayerGroup *g = findGroupById(page, gid);
        if (!g) break;
        if (!g->visible) return false;
        gid = g->parentGroupId;
    }
    return true;
}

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
    const ScreentoneLibrary *library,
    qreal pagePxPerMm)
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
    const qreal spacing = pagePxPerMm > 0.0
        ? qMax(3.0, 1.1 * pagePxPerMm * scale)
        : std::max(5.0, rect.width() * 0.022 * scale);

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
        /* Classic ordered manga halftone screen: exact integer lattice anchored to page origin,
         * physical LPI pitch (pagePxPerMm), opaque dots with area-correct radius (pi*r^2/s^2 = density).
         * Rendered via a cached supersampled periodic tile brush so viewport & 600 DPI stay sub-millisecond. */
        const QColor dotCol(color.red(), color.green(), color.blue(), 255);
        const qreal r = qMax(0.4, spacing * std::sqrt(qBound(0.01, density, 0.95) / M_PI) * 0.92);
        const int cellPx = qBound(16, qRound(spacing * 2.0), 128);
        const qreal relR = r / spacing;
        const QString tileKey = QStringLiteral("%1|%2|%3")
            .arg(cellPx)
            .arg(qRound(relR * 1000.0))
            .arg(static_cast<quint32>(dotCol.rgb()), 8, 16, QLatin1Char('0'));

        static QMutex s_toneTileMutex;
        static QCache<QString, QImage> s_toneTileCache(128);
        QImage tile;
        {
            QMutexLocker lock(&s_toneTileMutex);
            if (const QImage *hit = s_toneTileCache.object(tileKey)) {
                tile = *hit;
            }
        }
        if (tile.isNull()) {
            tile = QImage(cellPx, cellPx, QImage::Format_ARGB32_Premultiplied);
            tile.fill(Qt::transparent);
            QPainter tp(&tile);
            tp.setRenderHint(QPainter::Antialiasing, true);
            tp.setPen(Qt::NoPen);
            tp.setBrush(dotCol);
            const qreal tileR = relR * cellPx;
            const qreal half = cellPx * 0.5;
            tp.drawEllipse(QPointF(half, half), tileR, tileR);
            if (tileR > half - 0.5) {
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) continue;
                        tp.drawEllipse(QPointF(half + dx * cellPx, half + dy * cellPx), tileR, tileR);
                    }
                }
            }
            tp.end();
            QMutexLocker lock(&s_toneTileMutex);
            s_toneTileCache.insert(tileKey, new QImage(tile));
        }

        const qreal rad = qDegreesToRadians(angle);
        const QPointF uVec(std::cos(rad), std::sin(rad));
        const QPointF vVec(-std::sin(rad), std::cos(rad));
        const QPointF corners[4] = {rect.topLeft(), rect.topRight(), rect.bottomLeft(), rect.bottomRight()};
        qreal uMin = 1e18, uMax = -1e18, vMin = 1e18, vMax = -1e18;
        for (const QPointF &cpt : corners) {
            const qreal u = cpt.x() * uVec.x() + cpt.y() * uVec.y();
            const qreal v = cpt.x() * vVec.x() + cpt.y() * vVec.y();
            uMin = qMin(uMin, u); uMax = qMax(uMax, u);
            vMin = qMin(vMin, v); vMax = qMax(vMax, v);
        }

        QBrush brush(tile);
        QTransform bt;
        bt.translate(-0.5 * spacing, -0.5 * spacing);
        bt.scale(spacing / static_cast<qreal>(cellPx), spacing / static_cast<qreal>(cellPx));
        brush.setTransform(bt);

        painter.save();
        painter.rotate(angle);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.fillRect(
            QRectF(uMin - spacing, vMin - spacing, (uMax - uMin) + 2.0 * spacing, (vMax - vMin) + 2.0 * spacing),
            brush);
        painter.restore();
    }

    painter.restore();
}

namespace
{

QRectF balloonBodyRectPx(const SpeechBalloonNode &balloon, const QRectF &pageRect)
{
    return QRectF(
        pageRect.x() + balloon.normalizedRect.x() * pageRect.width(),
        pageRect.y() + balloon.normalizedRect.y() * pageRect.height(),
        std::max(18.0, balloon.normalizedRect.width() * pageRect.width()),
        std::max(14.0, balloon.normalizedRect.height() * pageRect.height()));
}

BalloonShape resolveBalloonShapeOnly(const SpeechBalloonNode &balloon, const BalloonStyleLibrary *lib)
{
    BalloonShape shape = BalloonShape::Rounded;
    if (lib && !balloon.styleLibraryId.isEmpty()) {
        if (const BalloonStyle *style = lib->byId(balloon.styleLibraryId)) {
            shape = style->shape;
        }
    } else if (balloon.styleName.contains(QLatin1String("Shout"), Qt::CaseInsensitive)
               || balloon.styleName.contains(QLatin1String("Burst"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Burst;
    } else if (balloon.styleName.contains(QLatin1String("Thought"), Qt::CaseInsensitive)
               || balloon.styleName.contains(QLatin1String("Cloud"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Cloud;
    } else if (balloon.styleName.contains(QLatin1String("Whisper"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Whisper;
    } else if (balloon.styleName.contains(QLatin1String("Caption"), Qt::CaseInsensitive)
               || balloon.styleName.contains(QLatin1String("Narration"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Caption;
    } else if (balloon.styleName.contains(QLatin1String("Rounded"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Rounded;
    } else if (balloon.styleName.contains(QLatin1String("Oval"), Qt::CaseInsensitive)
               || balloon.styleName.contains(QLatin1String("Dialogue"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Oval;
    }
    if (balloon.styleCustomized && balloon.shapeOverride >= 0) {
        shape = static_cast<BalloonShape>(balloon.shapeOverride);
    }
    return shape;
}

QString effectiveBalloonFontFamilyImpl(const SpeechBalloonNode &balloon, const TextStyleLibrary *lib)
{
    const bool western = !balloon.verticalText && !containsCjkChar(balloon.text);
    QString fontFamily = western ? mangaDialogueFontFamily() : QStringLiteral("Segoe UI");
    if (lib && !balloon.textStyleLibraryId.isEmpty()) {
        if (const TextStyle *ts = lib->byId(balloon.textStyleLibraryId)) {
            fontFamily = ts->fontFamily;
        }
    }
    if (balloon.textCustomized && !balloon.textFontFamilyOverride.isEmpty()) {
        fontFamily = balloon.textFontFamilyOverride;
    }
    return fontFamily;
}

struct BalloonTextLayoutInfo
{
    QFont font;
    QRectF textRect;
    QColor textColor = QColor(0x11, 0x11, 0x11);
    qreal scaleFactor = 1.0;
    bool useVertical = false;
    bool uppercaseWestern = false;
};

BalloonTextLayoutInfo computeBalloonTextLayout(
    const SpeechBalloonNode &balloon,
    const QRectF &pageRect,
    const PageRenderOptions &options,
    BalloonShape shape)
{
    const QRectF br = balloonBodyRectPx(balloon, pageRect);
    const bool useVertical = balloon.verticalText || balloon.styleName.contains(QLatin1String("Vertical"), Qt::CaseInsensitive);
    const bool isWestern = !useVertical && !containsCjkChar(balloon.text);
    QString fontFamily = isWestern ? mangaDialogueFontFamily() : QStringLiteral("Segoe UI");
    const qreal scaleFactor = std::max(0.05, pageRect.width() / 720.0);
    qreal fontSizePt = std::clamp(br.height() * 0.145 / scaleFactor, 8.5, 16.0);
    bool bold = isWestern;
    bool italic = false;
    qreal letterSpacing = isWestern ? 0.35 : 0.0;
    bool hasLetterSpacing = isWestern;
    QColor textColor(QStringLiteral("#111111"));

    if (options.textStyleLibrary && !balloon.textStyleLibraryId.isEmpty()) {
        if (const TextStyle *ts = options.textStyleLibrary->byId(balloon.textStyleLibraryId)) {
            fontFamily = ts->fontFamily;
            fontSizePt = std::max(7.0, static_cast<qreal>(ts->fontSize));
            bold = ts->bold;
            italic = ts->italic;
            if (std::abs(ts->letterSpacing) > 1e-4) {
                letterSpacing = ts->letterSpacing;
                hasLetterSpacing = true;
            }
            if (!ts->color.isEmpty()) textColor = QColor(ts->color);
        }
    }
    if (balloon.textCustomized) {
        if (!balloon.textFontFamilyOverride.isEmpty()) fontFamily = balloon.textFontFamilyOverride;
        if (balloon.textFontSizeOverride > 0) fontSizePt = balloon.textFontSizeOverride;
        if (balloon.textBoldOverrideSet) bold = balloon.textBoldOverride;
        if (balloon.textItalicOverrideSet) italic = balloon.textItalicOverride;
        if (balloon.textLetterSpacingOverride > -900.0) {
            letterSpacing = balloon.textLetterSpacingOverride;
            hasLetterSpacing = true;
        }
        if (!balloon.textColorOverride.isEmpty()) textColor = QColor(balloon.textColorOverride);
    }

    BalloonTextLayoutInfo info;
    info.scaleFactor = scaleFactor;
    info.textColor = textColor;
    info.font = QFont(fontFamily);
    info.font.setPixelSize(qMax(4, qRound(fontSizePt * (96.0 / 72.0) * scaleFactor)));
    info.font.setBold(bold);
    info.font.setItalic(italic);
    if (hasLetterSpacing) {
        info.font.setLetterSpacing(QFont::AbsoluteSpacing, letterSpacing * scaleFactor);
    }

    const bool isSpikyShape = (shape == BalloonShape::Burst || shape == BalloonShape::Jagged
        || shape == BalloonShape::Spike || shape == BalloonShape::Spiked);
    const qreal insetX = isSpikyShape ? 0.27
        : (shape == BalloonShape::Cloud ? 0.17
        : (shape == BalloonShape::Oval ? 0.14
        : (shape == BalloonShape::Whisper ? 0.12 : 0.10)));
    const qreal insetY = isSpikyShape ? 0.26
        : (shape == BalloonShape::Cloud ? 0.18
        : (shape == BalloonShape::Oval ? 0.15
        : (shape == BalloonShape::Whisper ? 0.13 : 0.10)));
    info.textRect = br.adjusted(
        br.width() * insetX,
        br.height() * insetY,
        -br.width() * insetX,
        -br.height() * insetY);
    info.useVertical = useVertical;
    info.uppercaseWestern = isWestern && !balloon.textCustomized
        && (shape == BalloonShape::Oval || shape == BalloonShape::Burst);
    return info;
}

QImage desaturateLtPreserveAlpha(const QImage &src)
{
    if (src.isNull()) return src;
    const QImage c = src.convertToFormat(QImage::Format_ARGB32);
    QImage out(c.size(), QImage::Format_ARGB32);
    for (int y = 0; y < c.height(); ++y) {
        const QRgb *s = reinterpret_cast<const QRgb *>(c.constScanLine(y));
        QRgb *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < c.width(); ++x) {
            const int l = (qRed(s[x]) * 299 + qGreen(s[x]) * 587 + qBlue(s[x]) * 114 + 500) / 1000;
            d[x] = qRgba(l, l, l, qAlpha(s[x]));
        }
    }
    return out;
}

} // namespace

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
    qreal tailSizeNorm = 0.08;
    bool dashed = false;
    QColor fillCol(Qt::white);
    QColor borderCol(QStringLiteral("#111111"));

    if (options.balloonStyleLibrary && !balloon.styleLibraryId.isEmpty()) {
        if (const BalloonStyle *style = options.balloonStyleLibrary->byId(balloon.styleLibraryId)) {
            shape = style->shape;
            borderWidthNorm = style->borderWidth;
            cornerRadiusNorm = style->cornerRadius;
            tailPos = style->tailPosition;
            tailSizeNorm = style->tailSize > 0.0 ? style->tailSize : 0.08;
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
    } else if (balloon.styleName.contains(QLatin1String("Rounded"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Rounded;
    } else if (balloon.styleName.contains(QLatin1String("Oval"), Qt::CaseInsensitive)
               || balloon.styleName.contains(QLatin1String("Dialogue"), Qt::CaseInsensitive)) {
        shape = BalloonShape::Oval;
    }

    if (balloon.styleCustomized) {
        if (balloon.shapeOverride >= 0) shape = static_cast<BalloonShape>(balloon.shapeOverride);
        if (balloon.borderWidthOverride > 0.0) borderWidthNorm = balloon.borderWidthOverride;
        if (balloon.cornerRadiusOverride >= 0.0) cornerRadiusNorm = balloon.cornerRadiusOverride;
        if (balloon.tailPositionOverride >= 0) tailPos = static_cast<BalloonTailPosition>(balloon.tailPositionOverride);
        if (balloon.tailSizeOverride > 0.0) tailSizeNorm = balloon.tailSizeOverride;
        if (balloon.dashedOverrideSet) dashed = balloon.dashedOverride;
        if (!balloon.fillColorOverride.isEmpty()) fillCol = QColor(balloon.fillColorOverride);
        if (!balloon.borderColorOverride.isEmpty()) borderCol = QColor(balloon.borderColorOverride);
    }

    const qreal penWidth = std::max(1.8, borderWidthNorm * std::max(pageRect.width(), pageRect.height()) * 0.55);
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
        bodyPath.addPolygon(buildStarBalloonPolygon(br, 20, 0.62));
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

    /* Curved quadratic Bezier tail unioned seamlessly into balloon ink silhouette, honoring tailPos & tailSize */
    if (tailPos != BalloonTailPosition::None && shape != BalloonShape::Caption) {
        const qreal tailLenPx = std::max(10.0, tailSizeNorm * std::max(pageRect.width(), pageRect.height()));
        QPointF tailTip(
            pageRect.x() + balloon.tailAnchor.x() * pageRect.width(),
            pageRect.y() + balloon.tailAnchor.y() * pageRect.height());
        if (tailPos != BalloonTailPosition::Auto) {
            QPointF dir(0.0, 1.0);
            switch (tailPos) {
            case BalloonTailPosition::Top:         dir = QPointF( 0.0, -1.0); break;
            case BalloonTailPosition::Bottom:      dir = QPointF( 0.0,  1.0); break;
            case BalloonTailPosition::Left:        dir = QPointF(-1.0,  0.0); break;
            case BalloonTailPosition::Right:       dir = QPointF( 1.0,  0.0); break;
            case BalloonTailPosition::TopLeft:     dir = QPointF(-0.707, -0.707); break;
            case BalloonTailPosition::TopRight:    dir = QPointF( 0.707, -0.707); break;
            case BalloonTailPosition::BottomLeft:  dir = QPointF(-0.707,  0.707); break;
            case BalloonTailPosition::BottomRight: dir = QPointF( 0.707,  0.707); break;
            default: break;
            }
            const QPointF edgePt(br.center().x() + dir.x() * br.width() * 0.5,
                                 br.center().y() + dir.y() * br.height() * 0.5);
            tailTip = edgePt + dir * tailLenPx;
        } else {
            const QPointF rawDelta = tailTip - br.center();
            const qreal rawLen = std::hypot(rawDelta.x(), rawDelta.y());
            if (rawLen > 1e-3) {
                const qreal rx = std::max(1.0, br.width() * 0.5);
                const qreal ry = std::max(1.0, br.height() * 0.5);
                const qreal tx = (std::abs(rawDelta.x()) > 1e-4) ? (rx / std::abs(rawDelta.x())) : 1e9;
                const qreal ty = (std::abs(rawDelta.y()) > 1e-4) ? (ry / std::abs(rawDelta.y())) : 1e9;
                const qreal edgeDist = std::min(tx, ty) * rawLen;
                const qreal maxTipDist = std::min(
                    edgeDist + std::min(br.width(), br.height()) * 0.55,
                    0.75 * std::max(br.width(), br.height()));
                if (rawLen > maxTipDist) {
                    tailTip = br.center() + rawDelta * (maxTipDist / rawLen);
                }
            }
        }
        if ((tailTip - br.center()).manhattanLength() > std::min(br.width(), br.height()) * 0.25) {
            if (shape == BalloonShape::Cloud || shape == BalloonShape::Whisper) {
                const QPointF mid1 = br.center() * 0.42 + tailTip * 0.58;
                const QPointF mid2 = br.center() * 0.24 + tailTip * 0.76;
                const QPointF mid3 = br.center() * 0.08 + tailTip * 0.92;
                const qreal r1 = std::max(3.6, penWidth * 2.5);
                const qreal r2 = std::max(2.6, penWidth * 1.8);
                const qreal r3 = std::max(1.8, penWidth * 1.2);
                painter.drawEllipse(mid1, r1, r1);
                painter.drawEllipse(mid2, r2, r2);
                painter.drawEllipse(mid3, r3, r3);
            } else {
                const QPointF dir = tailTip - br.center();
                const QPointF perp(-dir.y(), dir.x());
                const qreal len = std::max(1.0, std::hypot(perp.x(), perp.y()));
                const QPointF perpUnit = perp / len;
                const qreal widthScale = std::clamp(tailSizeNorm / 0.08, 0.55, 1.8);
                const QPointF offset = perpUnit * std::min(br.width(), br.height()) * 0.14 * widthScale;
                const QPointF ctrlBias = perpUnit * std::min(br.width(), br.height()) * 0.08 * widthScale;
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

    /* Wave 44: Published accent details for Shout/Burst & Narration Caption boxes */
    if (shape == BalloonShape::Caption) {
        painter.save();
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(isSelected ? QColor("#c2410c") : borderCol, std::max(0.7, penWidth * 0.38)));
        const qreal inset = std::max(2.5, std::min(br.width(), br.height()) * 0.045);
        painter.drawRect(br.adjusted(inset, inset, -inset, -inset));
        painter.restore();
    } else if (shape == BalloonShape::Burst) {
        painter.save();
        painter.setBrush(Qt::NoBrush);
        QColor accentCol = isSelected ? QColor("#c2410c") : borderCol;
        accentCol.setAlpha(170);
        painter.setPen(QPen(accentCol, std::max(0.8, penWidth * 0.42)));
        const QRectF innerBr = br.adjusted(br.width() * 0.08, br.height() * 0.08, -br.width() * 0.08, -br.height() * 0.08);
        painter.drawPolygon(buildStarBalloonPolygon(innerBr, 20, 0.74));
        painter.restore();
    }

    if (options.burnText
        && qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr
        && !balloon.text.trimmed().isEmpty()) {
        const BalloonTextLayoutInfo tl = computeBalloonTextLayout(balloon, pageRect, options, shape);
        const qreal scaleFactor = tl.scaleFactor;
        painter.setFont(tl.font);
        const QRectF textRect = tl.textRect;
        const bool useVertical = tl.useVertical;

        if (useVertical) {
            JapaneseTextShaper::VerticalLayoutOptions vOpts;
            vOpts.fontFamily = tl.font.family();
            vOpts.fontSizePx = static_cast<double>(qMax(6, tl.font.pixelSize()));
            vOpts.bold = tl.font.bold();
            vOpts.italic = tl.font.italic();
            vOpts.rubyEnabled = balloon.rubyEnabled;
            vOpts.rubyText = balloon.rubyText;
            if (balloon.autoFitText) {
                vOpts.fontSizePx = JapaneseTextShaper::fitVerticalFontSizePx(balloon.text, textRect, vOpts, 6.0, vOpts.fontSizePx);
            }
            const JapaneseTextShaper::ShapedVerticalLayout vLay =
                JapaneseTextShaper::layoutVertical(balloon.text, textRect, vOpts);
            if (vLay.usedHarfBuzz && !vLay.mainGlyphPath.isEmpty()) {
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing, true);
                if (balloon.textOutlineWidth > 0.1) {
                    const QColor outCol = balloon.textOutlineColor.isEmpty() ? QColor(Qt::white) : QColor(balloon.textOutlineColor);
                    const qreal ow = std::max(1.2, balloon.textOutlineWidth * scaleFactor * 2.0);
                    painter.setPen(QPen(outCol, ow, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawPath(vLay.mainGlyphPath);
                    if (!vLay.rubyGlyphPath.isEmpty()) {
                        painter.drawPath(vLay.rubyGlyphPath);
                    }
                }
                painter.setPen(Qt::NoPen);
                painter.setBrush(tl.textColor);
                painter.drawPath(vLay.mainGlyphPath);
                if (!vLay.rubyGlyphPath.isEmpty()) {
                    painter.drawPath(vLay.rubyGlyphPath);
                }
                painter.restore();
            } else {
                if (balloon.textOutlineWidth > 0.1) {
                    QColor outCol = balloon.textOutlineColor.isEmpty() ? QColor(Qt::white) : QColor(balloon.textOutlineColor);
                    painter.setPen(outCol);
                    const qreal o = std::max(0.8, balloon.textOutlineWidth * scaleFactor);
                    for (int dx = -1; dx <= 1; ++dx) {
                        for (int dy = -1; dy <= 1; ++dy) {
                            if (dx != 0 || dy != 0) drawVerticalMangaText(painter, textRect.translated(dx * o, dy * o), balloon.text, false, QString());
                        }
                    }
                }
                painter.setPen(tl.textColor);
                drawVerticalMangaText(painter, textRect, balloon.text, balloon.rubyEnabled, balloon.rubyText);
            }
        } else {
            const QString displayText = tl.uppercaseWestern ? balloon.text.toUpper() : balloon.text;
            auto measureWrappedBox = [](const QFont &f, const QString &txt, qreal maxW) -> QSizeF {
                QTextOption opt(Qt::AlignHCenter);
                opt.setWrapMode(QTextOption::WordWrap);
                qreal maxLineW = 0.0;
                qreal totalH = 0.0;
                const QStringList paras = txt.split(QLatin1Char('\n'));
                for (const QString &para : paras) {
                    QTextLayout lay(para.isEmpty() ? QStringLiteral(" ") : para, f);
                    lay.setTextOption(opt);
                    lay.beginLayout();
                    while (true) {
                        QTextLine line = lay.createLine();
                        if (!line.isValid()) break;
                        line.setLineWidth(maxW);
                        line.setPosition(QPointF(0.0, totalH));
                        maxLineW = std::max(maxLineW, line.naturalTextWidth());
                        totalH += line.height();
                    }
                    lay.endLayout();
                }
                return QSizeF(maxLineW, totalH);
            };
            const bool hasRuby = (balloon.rubyEnabled && !balloon.rubyText.isEmpty());
            QFont mainFont = tl.font;
            if (balloon.autoFitText) {
                int lo = 6, hi = qMax(6, mainFont.pixelSize()), best = lo;
                const qreal availW = std::max(8.0, textRect.width() - 4.0);
                const qreal availH = std::max(8.0, textRect.height() - 4.0);
                for (int it = 0; it < 12 && lo <= hi; ++it) {
                    const int mid = (lo + hi) / 2;
                    QFont testF = mainFont;
                    testF.setPixelSize(mid);
                    const QSizeF need = measureWrappedBox(testF, displayText, availW);
                    qreal totalNeedH = need.height();
                    if (hasRuby) {
                        QFont rf = testF;
                        rf.setPixelSize(qMax(4, qRound(mid * 0.54)));
                        const QFontMetricsF rfm(rf);
                        const QFontMetricsF tm(testF);
                        totalNeedH += rfm.height() + std::max(1.5, tm.height() * 0.08);
                    }
                    if (need.width() <= availW + 0.5 && totalNeedH <= availH + 0.5) {
                        best = mid;
                        lo = mid + 1;
                    } else {
                        hi = mid - 1;
                    }
                }
                mainFont.setPixelSize(best);
                painter.setFont(mainFont);
            }
            if (balloon.textOutlineWidth > 0.1) {
                QColor outCol = balloon.textOutlineColor.isEmpty() ? QColor(Qt::white) : QColor(balloon.textOutlineColor);
                painter.setPen(outCol);
                const qreal o = std::max(0.8, balloon.textOutlineWidth * scaleFactor);
                for (int dx = -1; dx <= 1; ++dx) {
                    for (int dy = -1; dy <= 1; ++dy) {
                        if (dx == 0 && dy == 0) continue;
                        painter.drawText(textRect.translated(dx * o, dy * o), Qt::AlignCenter | Qt::TextWordWrap, displayText);
                    }
                }
            }

            painter.setPen(tl.textColor);
            if (hasRuby) {
                QFont rubyFont = mainFont;
                rubyFont.setPixelSize(qMax(4, qRound(mainFont.pixelSize() * 0.54)));
                const QFontMetricsF mainFm(mainFont);
                const QFontMetricsF rubyFm(rubyFont);
                const QSizeF mainMeasure = measureWrappedBox(mainFont, displayText, std::max(8.0, textRect.width() - 2.0));
                const qreal spacing = std::max(1.5, mainFm.height() * 0.08);
                const qreal totalH = rubyFm.height() + spacing + mainMeasure.height();
                qreal ry = std::max(textRect.top(), textRect.center().y() - totalH * 0.5);
                painter.setFont(rubyFont);
                painter.drawText(QRectF(textRect.left(), ry, textRect.width(), rubyFm.height() + 2.0), Qt::AlignCenter, balloon.rubyText);
                ry += rubyFm.height() + spacing;
                painter.setFont(mainFont);
                painter.drawText(QRectF(textRect.left(), ry, textRect.width(), std::max(mainMeasure.height() + 4.0, textRect.bottom() - ry)),
                                 Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, displayText);
            } else {
                const QSizeF mainMeasure = measureWrappedBox(mainFont, displayText, std::max(8.0, textRect.width() - 2.0));
                const QRectF drawBox(textRect.left(),
                                     textRect.center().y() - mainMeasure.height() * 0.5 - 1.0,
                                     textRect.width(),
                                     mainMeasure.height() + 4.0);
                painter.drawText(drawBox, Qt::AlignCenter | Qt::TextWordWrap, displayText);
            }
        }
    }

    painter.restore();
}

QString PageRenderer::balloonEffectiveFontFamily(const SpeechBalloonNode &balloon, const PageRenderOptions &options)
{
    return effectiveBalloonFontFamilyImpl(balloon, options.textStyleLibrary);
}

bool PageRenderer::balloonTextOverflows(const SpeechBalloonNode &balloon, const QRectF &pageRect, const PageRenderOptions &options)
{
    if (balloon.text.trimmed().isEmpty()) return false;
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance())) return false;
    if (pageRect.width() <= 1.0 || pageRect.height() <= 1.0) return false;

    const QRectF br = balloonBodyRectPx(balloon, pageRect);
    if (br.width() <= 2.0 || br.height() <= 2.0) return true;
    const BalloonShape shape = resolveBalloonShapeOnly(balloon, options.balloonStyleLibrary);
    const BalloonTextLayoutInfo tl = computeBalloonTextLayout(balloon, pageRect, options, shape);
    const QFontMetricsF fm(tl.font);

    if (tl.useVertical) {
        if (balloon.autoFitText) return false;
        JapaneseTextShaper::VerticalLayoutOptions vOpts;
        vOpts.fontFamily = tl.font.family();
        vOpts.fontSizePx = static_cast<double>(qMax(6, tl.font.pixelSize()));
        vOpts.bold = tl.font.bold();
        vOpts.italic = tl.font.italic();
        vOpts.rubyEnabled = balloon.rubyEnabled;
        vOpts.rubyText = balloon.rubyText;
        const JapaneseTextShaper::ShapedVerticalLayout vLay =
            JapaneseTextShaper::layoutVertical(balloon.text, tl.textRect, vOpts);
        if (vLay.usedHarfBuzz) {
            return vLay.overflows;
        }
        const qreal cellH = std::max(10.0, fm.height() * 0.94);
        const qreal colW = std::max(11.0, std::max(fm.horizontalAdvance(QStringLiteral("あ")), fm.maxWidth() * 0.72));
        const int maxCellsPerCol = std::max(2, static_cast<int>(std::floor(tl.textRect.height() / cellH)));
        const QList<QList<VerticalToken>> cols = buildVerticalColumns(balloon.text, maxCellsPerCol);
        const qreal rubyExtraW = (balloon.rubyEnabled && !balloon.rubyText.trimmed().isEmpty()) ? (colW * 0.56) : 0.0;
        const qreal totalW = static_cast<qreal>(cols.size()) * colW + rubyExtraW;
        return totalW > tl.textRect.width() + 1.0;
    }

    const QRectF needed = fm.boundingRect(tl.textRect, Qt::AlignCenter | Qt::TextWordWrap, balloon.text);
    if (needed.height() > tl.textRect.height() + 1.0 || needed.width() > tl.textRect.width() + 1.0) {
        return true;
    }
    if (balloon.rubyEnabled && !balloon.rubyText.isEmpty()) {
        QFont rubyFont = tl.font;
        rubyFont.setPixelSize(qMax(4, qRound(tl.font.pixelSize() * 0.58)));
        const QFontMetricsF rubyFm(rubyFont);
        const qreal spacing = std::max(1.5, fm.height() * 0.10);
        const qreal totalH = rubyFm.height() + spacing + needed.height();
        if (totalH > tl.textRect.height() + 1.0) return true;
    }
    return false;
}


namespace
{
bool specialLayerVisible(const PageNode &page, std::initializer_list<const char *> names, bool defaultVisible)
{
    for (const char *nm : names) {
        const QString target = QString::fromLatin1(nm);
        for (const LayerNode &l : page.layers) {
            if (l.name.compare(target, Qt::CaseInsensitive) == 0) {
                return PageRenderer::isLayerAndGroupVisible(page, &l);
            }
        }
    }
    return defaultVisible;
}

int layerIndexByNames(const PageNode &page, std::initializer_list<const char *> names)
{
    for (const char *nm : names) {
        const QString target = QString::fromLatin1(nm);
        for (int i = 0; i < page.layers.size(); ++i) {
            if (page.layers[i].name.compare(target, Qt::CaseInsensitive) == 0) return i;
        }
    }
    return -1;
}
}

void PageRenderer::renderPage(
    QPainter &painter,
    const PageNode &page,
    const QRectF &pageRect,
    const PageRenderOptions &rawOptions)
{
    if (pageRect.isEmpty()) {
        return;
    }
    PageRenderOptions options = rawOptions;
    if (options.blobsRootPath.isEmpty() && options.panel3DManager) {
        options.blobsRootPath = options.panel3DManager->projectBlobsRoot();
    }

    const bool viewShowTone = options.forExport || !options.view || options.view->showTone;
    const bool viewShowFrames = options.forExport || !options.view || options.view->showPanelFrames;
    const bool viewShowDialogue = options.forExport || !options.view || options.view->showDialogue;

    const bool effShowTone = specialLayerVisible(page, {"Tone", "Screentone"}, viewShowTone);
    const bool effShowFrames = specialLayerVisible(page, {"Panel frames"}, viewShowFrames);
    const bool effShowDialogue = specialLayerVisible(page, {"Dialogue", "Balloons"}, viewShowDialogue);
    const bool effShow3D = specialLayerVisible(page, {"3D Stage", "3D"}, true);

    const bool drawPaper = (options.layerMask & PageLayerPaper) != 0;
    const bool drawToneAnd3D = (options.layerMask & PageLayerToneAnd3D) != 0;
    const bool draw3DInk = (options.layerMask & PageLayer3DInk) != 0;
    const bool drawManual = (options.layerMask & PageLayerManualArt) != 0;
    const bool drawFrames = effShowFrames && ((options.layerMask & PageLayerPanelFrames) != 0);
    const bool drawBalloonsCategory = (options.layerMask & PageLayerBalloons) != 0;

    if (drawPaper) {
        painter.fillRect(pageRect, Qt::white);
    }

    const int imgW = qMax(2, qRound(pageRect.width()));
    const int imgH = qMax(2, qRound(pageRect.height()));
    const qreal pagePxPerMm = options.pageWidthMm > 0.0 ? (pageRect.width() / options.pageWidthMm) : 0.0;

    const int toneLayerIdx = layerIndexByNames(page, {"Tone", "Screentone"});
    const int group3DLayerIdx = layerIndexByNames(page, {"3D Stage", "3D"});
    int ltToneTargetIdx = layerIndexByNames(page, {"3D Tone"});
    if (ltToneTargetIdx < 0) ltToneTargetIdx = group3DLayerIdx;
    int ltInkTargetIdx = layerIndexByNames(page, {"3D Ink"});
    if (ltInkTargetIdx < 0) ltInkTargetIdx = group3DLayerIdx;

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

        const bool blueDraft = panel.scene3d.bluePencilDraftMode;
        const bool blueOnExport = blueDraft && options.forExport;
        const bool want3D = panel.scene3d.enabled && options.panel3DManager && effShow3D
            && (drawToneAnd3D || draw3DInk) && !blueOnExport;
        Render3D::LtRenderOutput ltOut;
        if (want3D) {
            const int targetW = std::clamp(qRound(pr.width()), 128, options.forExport ? 4096 : 960);
            const int targetH = std::clamp(qRound(pr.height()), 128, options.forExport ? 4096 : 960);
            if (options.forceGrayscaleLt && panel.scene3d.lt.styleMode == 2
                && panel.scene3d.renderState != PanelRenderState::Baked) {
                PanelScene3D monoScene = panel.scene3d;
                monoScene.lt.styleMode = 1;
                ltOut = options.panel3DManager->renderPanelScene(monoScene, targetW, targetH, options.forExport);
            } else {
                ltOut = options.panel3DManager->renderPanelScene(panel.scene3d, targetW, targetH, options.forExport);
            }
            if (options.forceGrayscaleLt && ltOut.success) {
                ltOut.toneLayer = desaturateLtPreserveAlpha(ltOut.toneLayer);
                ltOut.colorLayer = desaturateLtPreserveAlpha(ltOut.colorLayer);
                ltOut.effectLayer = desaturateLtPreserveAlpha(ltOut.effectLayer);
                ltOut.compositePreview = desaturateLtPreserveAlpha(ltOut.compositePreview);
                ltOut.inkLayer = desaturateLtPreserveAlpha(ltOut.inkLayer);
            }
        }
        const bool ltOk = want3D && ltOut.success;
        const bool useSplit = ltOk && (!ltOut.toneLayer.isNull() || !ltOut.inkLayer.isNull());

        auto drawTonePatternPart = [&](QPainter &p) {
            if (effShowTone && drawToneAnd3D) {
                renderTonePattern(p, pr.adjusted(2.0, 2.0, -2.0, -2.0), panel, options.screentoneLibrary, pagePxPerMm);
            }
        };
        auto drawLtTonePart = [&](QPainter &p) {
            if (!ltOk || blueDraft) return;
            if (useSplit) {
                if (drawToneAnd3D && !ltOut.toneLayer.isNull()) {
                    p.drawImage(pr, ltOut.toneLayer);
                }
                if (drawToneAnd3D && !ltOut.effectLayer.isNull()) {
                    p.drawImage(pr, ltOut.effectLayer);
                }
            } else if (drawToneAnd3D && !ltOut.compositePreview.isNull()) {
                p.drawImage(pr, ltOut.compositePreview);
            }
        };
        auto drawLtInkPart = [&](QPainter &p) {
            if (!ltOk || !draw3DInk) return;
            if (blueDraft) {
                if (!options.forExport && !ltOut.inkLayer.isNull()) {
                    const QImage bpInk = tintedInkImage(ltOut.inkLayer, QColor(0x4D, 0xA6, 0xFF), 0.42);
                    p.drawImage(pr, bpInk);
                }
                return;
            }
            if (useSplit) {
                if (!ltOut.inkLayer.isNull()) {
                    p.drawImage(pr, ltOut.inkLayer);
                }
            }
        };

        if (panel.scene3d.enabled && !ltOk && panel.scene3d.renderState == PanelRenderState::Baked) {
            painter.save();
            painter.fillRect(pr.adjusted(3.0, 3.0, -3.0, -3.0), QColor(240, 240, 244));
            painter.setPen(QPen(QColor(200, 60, 60), 2.0, Qt::DashLine));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(pr.adjusted(3.0, 3.0, -3.0, -3.0));
            painter.restore();
        }

        if (page.layers.isEmpty()) {
            drawTonePatternPart(painter);
            drawLtTonePart(painter);
            drawLtInkPart(painter);
            if (drawManual) {
                drawPanelObjects(painter, page, panel, pageRect, options, -1, false);
                if (hasEraserOnLayer(panel.strokes, page, -1, false)) {
                    const QImage sImg = renderIsolatedStrokes(page, panel.strokes, pageRect, pr, imgW, imgH, true, pagePxPerMm, options.useBlend2DCanvas);
                    painter.save();
                    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
                    painter.drawImage(pageRect, sImg);
                    painter.restore();
                } else {
                    drawPanelStrokes(painter, page, panel.strokes, pr, -1, false, pagePxPerMm, options.useBlend2DCanvas);
                }
            }
        } else {
            QList<LayerBatchItem> batches;
            QVector<int> layerToBatch(page.layers.size(), -1);

            auto attachLtParts = [&](int targetLayer, std::function<void(QPainter &)> &toneJob, std::function<void(QPainter &)> &inkJob) {
                Q_UNUSED(targetLayer);
                Q_UNUSED(toneJob);
                Q_UNUSED(inkJob);
            };
            Q_UNUSED(attachLtParts);

            if (toneLayerIdx < 0 && effShowTone && drawToneAnd3D) {
                LayerBatchItem b;
                b.layerIndex = -1;
                b.layer = nullptr;
                b.draw = [drawTonePatternPart](QPainter &p) { drawTonePatternPart(p); };
                batches.append(b);
            }

            const bool combineLtSameBatch = (ltToneTargetIdx == ltInkTargetIdx);
            const bool deferImplicit3DAfterTone = (toneLayerIdx >= 0);
            auto appendImplicit3DBatches = [&]() {
                if (combineLtSameBatch && ltToneTargetIdx < 0 && ltOk) {
                    LayerBatchItem b;
                    b.layerIndex = -1;
                    b.draw = [drawLtTonePart, drawLtInkPart](QPainter &p) {
                        drawLtTonePart(p);
                        drawLtInkPart(p);
                    };
                    batches.append(b);
                } else if (!combineLtSameBatch) {
                    if (ltToneTargetIdx < 0 && ltOk && !blueDraft) {
                        LayerBatchItem b;
                        b.layerIndex = -1;
                        b.draw = [drawLtTonePart](QPainter &p) { drawLtTonePart(p); };
                        batches.append(b);
                    }
                    if (ltInkTargetIdx < 0 && ltOk) {
                        LayerBatchItem b;
                        b.layerIndex = -1;
                        b.draw = [drawLtInkPart](QPainter &p) { drawLtInkPart(p); };
                        batches.append(b);
                    }
                }
            };

            if (!deferImplicit3DAfterTone) {
                appendImplicit3DBatches();
            }

            for (int li = 0; li < page.layers.size(); ++li) {
                const LayerNode *L = &page.layers[li];
                LayerBatchItem b;
                b.layerIndex = li;
                b.layer = L;
                b.forceSurface = hasEraserOnLayer(panel.strokes, page, li, true);
                const bool doTonePat = (li == toneLayerIdx);
                const bool doLtTone = (ltToneTargetIdx == li);
                const bool doLtInk = (ltInkTargetIdx == li);
                const bool doRaster = !L->rasterImagePath.isEmpty()
                    && (L->rasterPanelId.isEmpty() || L->rasterPanelId == panel.id);
                b.draw = [=, &drawTonePatternPart, &drawLtTonePart, &drawLtInkPart](QPainter &p) mutable {
                    if (doTonePat) drawTonePatternPart(p);
                    if (doLtTone) drawLtTonePart(p);
                    if (doLtInk) drawLtInkPart(p);
                    if (doRaster && (options.layerMask & PageLayerManualArt)) {
                        const QImage rimg = loadImageCached(L->rasterImagePath, options.blobsRootPath);
                        if (!rimg.isNull()) {
                            p.drawImage(pr, rimg);
                        }
                    }
                    if (drawManual) {
                        drawPanelObjects(p, page, panel, pageRect, options, li, true);
                        drawPanelStrokes(p, page, panel.strokes, pr, li, true, pagePxPerMm, options.useBlend2DCanvas);
                    }
                };
                layerToBatch[li] = static_cast<int>(batches.size());
                batches.append(b);
                if (deferImplicit3DAfterTone && li == toneLayerIdx) {
                    appendImplicit3DBatches();
                }
            }

            Q_UNUSED(layerToBatch);
            const QList<ScopeEntry> rootEntries = buildScopeEntries(page, batches, QString());
            renderScopeEntries(painter, rootEntries, batches, page, pageRect, imgW, imgH, options);
        }

        painter.restore();

        if (drawFrames) {
            const qreal widthScale = std::clamp(panel.borderWidthScale, 0.25, 4.0);
            const qreal borderPx = std::max(1.5, pageRect.width() * 0.0032) * widthScale;
            const bool active = options.showGuidesAndMeta && (i == options.activePanelIndex);
            if (panel.borderless) {
                if (options.showGuidesAndMeta) {
                    painter.save();
                    painter.setRenderHint(QPainter::Antialiasing, panel.polygonCorners.size() >= 3);
                    QPen guidePen(active ? QColor("#dc3d34") : QColor("#556078"), 1.2, Qt::DashLine);
                    painter.setPen(guidePen);
                    painter.setBrush(Qt::NoBrush);
                    painter.drawPath(panelPath);
                    painter.restore();
                }
            } else {
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing, panel.polygonCorners.size() >= 3);
                painter.setPen(QPen(active ? QColor("#dc3d34") : QColor("#141210"), active ? borderPx + 1.0 : borderPx));
                painter.setBrush(Qt::NoBrush);
                painter.drawPath(panelPath);
                painter.restore();
            }
        }

        if (drawBalloonsCategory) {
            for (int b = 0; b < panel.balloons.size(); ++b) {
                const SpeechBalloonNode &bal = panel.balloons[b];
                const LayerNode *bl = bal.layerId.isEmpty() ? nullptr : PageRenderer::findLayerForItem(page, bal.layerId, QString());
                if (bl) {
                    if (!PageRenderer::isLayerAndGroupVisible(page, bl)) continue;
                } else if (!effShowDialogue) {
                    continue;
                }
                const bool bSel = options.showGuidesAndMeta && (i == options.activePanelIndex) && (b == options.activeBalloonIndex);
                painter.save();
                if (bl) {
                    painter.setOpacity(qBound(0.0, bl->opacity, 1.0));
                    painter.setCompositionMode(layerBlendCompositionMode(bl->blendMode));
                }
                renderBalloon(painter, bal, pageRect, options, bSel);
                painter.restore();
            }
        }
    }

    if (drawManual && !page.looseStrokes.isEmpty()) {
        if (hasEraserOnLayer(page.looseStrokes, page, -1, false)) {
            const QImage looseImg = renderIsolatedStrokes(page, page.looseStrokes, pageRect, pageRect, imgW, imgH, true, pagePxPerMm);
            painter.save();
            painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
            painter.drawImage(pageRect, looseImg);
            painter.restore();
        } else {
            drawPanelStrokes(painter, page, page.looseStrokes, pageRect, -1, false, pagePxPerMm, options.useBlend2DCanvas);
        }
    }
    if (drawBalloonsCategory) {
        for (const SpeechBalloonNode &bal : page.looseBalloons) {
            const LayerNode *bl = bal.layerId.isEmpty() ? nullptr : PageRenderer::findLayerForItem(page, bal.layerId, QString());
            if (bl && !PageRenderer::isLayerAndGroupVisible(page, bl)) continue;
            if (!bl && !effShowDialogue) continue;
            painter.save();
            if (bl) {
                painter.setOpacity(qBound(0.0, bl->opacity, 1.0));
                painter.setCompositionMode(layerBlendCompositionMode(bl->blendMode));
            }
            renderBalloon(painter, bal, pageRect, options, false);
            painter.restore();
        }
    }

    /* Optional running header & page number (drawn cleanly in top/bottom safe margin outside panel frames) */
    if ((options.showPageNumbers && options.pageNumber > 0) || !options.runningHeader.trimmed().isEmpty()) {
        if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr) {
            painter.save();
            QFont metaFont(QStringLiteral("Segoe UI"));
            metaFont.setPixelSize(qMax(7, qRound(pageRect.height() * 0.013)));
            painter.setFont(metaFont);
            painter.setPen(QColor(60, 58, 56, 210));
            const qreal marginH = qMax(12.0, pageRect.height() * 0.024);
            const qreal sidePad = qMax(12.0, pageRect.width() * 0.04);
            if (!options.runningHeader.trimmed().isEmpty()) {
                const QRectF hdrRect(pageRect.left() + sidePad, pageRect.top() + 2.0,
                                     pageRect.width() - sidePad * 2.0, marginH);
                painter.drawText(hdrRect, Qt::AlignHCenter | Qt::AlignVCenter, options.runningHeader.trimmed());
            }
            if (options.showPageNumbers && options.pageNumber > 0) {
                const QRectF numRect(pageRect.left() + sidePad, pageRect.bottom() - marginH - 2.0,
                                     pageRect.width() - sidePad * 2.0, marginH);
                painter.drawText(numRect, Qt::AlignHCenter | Qt::AlignVCenter, QString::number(options.pageNumber));
            }
            painter.restore();
        }
    }
}

