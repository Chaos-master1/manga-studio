#include "MangaPageImporter.h"
#include "OnnxAiEngine.h"

#include <QUuid>

#include <algorithm>
#include <cmath>
#include <queue>
#include <vector>

namespace CrowAi
{
namespace
{

bool isDarkPx(const QRgb px)
{
    const int lum = (qRed(px) * 299 + qGreen(px) * 587 + qBlue(px) * 114) / 1000;
    return lum < 175;
}

bool isWhitePx(const QRgb px)
{
    const int lum = (qRed(px) * 299 + qGreen(px) * 587 + qBlue(px) * 114) / 1000;
    return lum > 235;
}

void splitRecursive(
    const QImage &gray,
    const QRect &rc,
    int depth,
    int minW,
    int minH,
    std::vector<QRect> &out)
{
    if (depth >= 4 || rc.width() < minW * 2 || rc.height() < minH * 2) {
        out.push_back(rc);
        return;
    }

    // 1. Look for horizontal white gutters (rows with < 2.5% ink)
    struct Band { int start; int end; };
    auto findBestGutter = [&](bool horizontal) -> Band {
        const int outerLen = horizontal ? rc.height() : rc.width();
        const int innerLen = horizontal ? rc.width() : rc.height();
        std::vector<bool> empty(static_cast<size_t>(outerLen), true);
        for (int o = 0; o < outerLen; ++o) {
            int contentPx = 0;
            for (int i = 0; i < innerLen; ++i) {
                const int px = horizontal ? (rc.left() + i) : (rc.left() + o);
                const int py = horizontal ? (rc.top() + o) : (rc.top() + i);
                const QRgb c = gray.pixel(px, py);
                const int lum = (qRed(c) * 299 + qGreen(c) * 587 + qBlue(c) * 114) / 1000;
                if (lum < 228) ++contentPx;
            }
            empty[static_cast<size_t>(o)] = (static_cast<double>(contentPx) / std::max(1, innerLen)) < 0.012;
        }

        const int margin = horizontal ? minH : minW;
        Band best{0, 0};
        int cur = 0;
        while (cur < outerLen) {
            if (!empty[static_cast<size_t>(cur)]) { ++cur; continue; }
            int end = cur;
            while (end < outerLen && empty[static_cast<size_t>(end)]) ++end;
            const int span = end - cur;
            if (span >= 4 && cur >= margin && (outerLen - end) >= margin) {
                if (span > (best.end - best.start)) {
                    best = {cur, end};
                }
            }
            cur = end;
        }
        return best;
    };

    const Band hGutter = findBestGutter(true);
    const Band vGutter = findBestGutter(false);
    const int hSpan = hGutter.end - hGutter.start;
    const int vSpan = vGutter.end - vGutter.start;
    if (hSpan > 0 && hSpan >= vSpan) {
        const QRect top(rc.left(), rc.top(), rc.width(), hGutter.start);
        const QRect bot(rc.left(), rc.top() + hGutter.end, rc.width(), rc.height() - hGutter.end);
        splitRecursive(gray, top, depth + 1, minW, minH, out);
        splitRecursive(gray, bot, depth + 1, minW, minH, out);
        return;
    }
    if (vSpan > 0) {
        const QRect left(rc.left(), rc.top(), vGutter.start, rc.height());
        const QRect right(rc.left() + vGutter.end, rc.top(), rc.width() - vGutter.end, rc.height());
        splitRecursive(gray, left, depth + 1, minW, minH, out);
        splitRecursive(gray, right, depth + 1, minW, minH, out);
        return;
    }

    out.push_back(rc);
}

QRect tightenPanelBorder(const QImage &img, const QRect &rc)
{
    int minX = rc.right(), maxX = rc.left(), minY = rc.bottom(), maxY = rc.top();
    bool any = false;
    for (int y = rc.top(); y <= rc.bottom(); ++y) {
        for (int x = rc.left(); x <= rc.right(); ++x) {
            if (isDarkPx(img.pixel(x, y))) {
                any = true;
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (!any || (maxX - minX) < 12 || (maxY - minY) < 12) return rc;
    return QRect(QPoint(minX, minY), QPoint(maxX, maxY));
}

} // namespace

ImportedMangaPage MangaPageImporter::importFromImage(
    const QImage &pageImg,
    bool rtlReadingOrder,
    const QString &pageTitle)
{
    ImportedMangaPage out;
    if (pageImg.isNull() || pageImg.width() < 32 || pageImg.height() < 32) {
        out.summary = QStringLiteral("Input manga page image is empty or too small.");
        return out;
    }

    const QImage src = pageImg.convertToFormat(QImage::Format_RGBA8888);
    const int W = src.width();
    const int H = src.height();

    /* 1. Trim outer white page margins */
    int cTop = 0, cBot = H - 1, cLeft = 0, cRight = W - 1;
    auto rowInkFrac = [&](int y) {
        int d = 0;
        const uchar *row = src.constScanLine(y);
        for (int x = 0; x < W; ++x) {
            const int lum = (row[x * 4 + 0] * 299 + row[x * 4 + 1] * 587 + row[x * 4 + 2] * 114) / 1000;
            if (lum < 175) ++d;
        }
        return static_cast<double>(d) / std::max(1, W);
    };
    auto colInkFrac = [&](int x) {
        int d = 0;
        for (int y = 0; y < H; ++y) {
            const uchar *row = src.constScanLine(y) + x * 4;
            const int lum = (row[0] * 299 + row[1] * 587 + row[2] * 114) / 1000;
            if (lum < 175) ++d;
        }
        return static_cast<double>(d) / std::max(1, H);
    };
    while (cTop < cBot && rowInkFrac(cTop) < 0.015) ++cTop;
    while (cBot > cTop && rowInkFrac(cBot) < 0.015) --cBot;
    while (cLeft < cRight && colInkFrac(cLeft) < 0.015) ++cLeft;
    while (cRight > cLeft && colInkFrac(cRight) < 0.015) --cRight;
    if (cTop >= cBot || cLeft >= cRight || (rowInkFrac((cTop + cBot) / 2) < 0.001 && (cBot - cTop) <= 1)) {
        out.summary = QStringLiteral("Input manga page appears completely blank.");
        return out;
    }

    const QRect contentRc(QPoint(cLeft, cTop), QPoint(cRight, cBot));
    const int minW = std::max(16, static_cast<int>(contentRc.width() * 0.10));
    const int minH = std::max(16, static_cast<int>(contentRc.height() * 0.10));

    /* 2. Recursive horizontal/vertical gutter panel segmentation */
    std::vector<QRect> rawPanels;
    splitRecursive(src, contentRc, 0, minW, minH, rawPanels);

    std::vector<QRect> panels;
    panels.reserve(rawPanels.size());
    for (const QRect &rp : rawPanels) {
        const QRect t = tightenPanelBorder(src, rp);
        if (t.width() >= minW && t.height() >= minH) {
            panels.push_back(t);
        }
    }
    if (panels.empty()) {
        panels.push_back(contentRc);
    }

    /* 3. Reading order sort (strict weak ordering: sort by Y -> cluster rows -> sort each row by X) */
    const double rowTol = contentRc.height() * 0.12;
    std::sort(panels.begin(), panels.end(), [](const QRect &a, const QRect &b) {
        if (a.center().y() != b.center().y()) return a.center().y() < b.center().y();
        return a.center().x() < b.center().x();
    });
    std::vector<QRect> orderedPanels;
    orderedPanels.reserve(panels.size());
    size_t rowStart = 0;
    while (rowStart < panels.size()) {
        const double anchorY = panels[rowStart].center().y();
        size_t rowEnd = rowStart + 1;
        while (rowEnd < panels.size() && std::abs(panels[rowEnd].center().y() - anchorY) <= rowTol) {
            ++rowEnd;
        }
        std::sort(panels.begin() + static_cast<ptrdiff_t>(rowStart),
                  panels.begin() + static_cast<ptrdiff_t>(rowEnd),
                  [rtlReadingOrder](const QRect &a, const QRect &b) {
                      return rtlReadingOrder ? (a.center().x() > b.center().x()) : (a.center().x() < b.center().x());
                  });
        for (size_t k = rowStart; k < rowEnd; ++k) orderedPanels.push_back(panels[k]);
        rowStart = rowEnd;
    }
    panels.swap(orderedPanels);

    /* 4. Build PageNode, detect speech balloons (DirectML RT-DETR when available, else BFS), and extract pure #000 ink layers */
    const TextDetectionResult ctdRes = OnnxAiEngine::detectMangaTextAndBalloons(src, 0.40f);
    QList<DetectedMangaRegion> ctdBubbles;
    if (ctdRes.success) {
        QList<DetectedMangaRegion> outerBubbles;
        for (const DetectedMangaRegion &reg : ctdRes.regions) {
            if (reg.classId == 0) outerBubbles.append(reg);
        }
        for (const DetectedMangaRegion &reg : ctdRes.regions) {
            if (reg.classId == 0) {
                ctdBubbles.append(reg);
            } else if (reg.classId == 1) {
                bool insideOuter = false;
                const double area = std::max(1e-9, reg.normalizedRect.width() * reg.normalizedRect.height());
                for (const DetectedMangaRegion &ob : outerBubbles) {
                    const QRectF inter = ob.normalizedRect.intersected(reg.normalizedRect);
                    if (!inter.isEmpty() && (inter.width() * inter.height()) / area > 0.50) {
                        insideOuter = true;
                        break;
                    }
                }
                if (!insideOuter) ctdBubbles.append(reg);
            }
        }
    }
    const bool useCtdBubbles = !ctdBubbles.isEmpty();

    const QString tag = QUuid::createUuid().toString(QUuid::WithoutBraces).left(6);
    PageNode pg;
    pg.id = QStringLiteral("import-page-%1").arg(tag);
    pg.title = pageTitle.trimmed().isEmpty() ? QStringLiteral("Imported Page") : pageTitle;
    LayerNode paperLayer;
    paperLayer.id = QStringLiteral("layer-paper");
    paperLayer.name = QStringLiteral("Paper");
    paperLayer.visible = true;
    paperLayer.opacity = 1.0;
    paperLayer.blendMode = LayerBlendMode::Normal;
    LayerNode drawLayer;
    drawLayer.id = QStringLiteral("layer-drawing");
    drawLayer.name = QStringLiteral("Drawing");
    drawLayer.visible = true;
    drawLayer.opacity = 1.0;
    drawLayer.blendMode = LayerBlendMode::Normal;
    pg.layers.append(paperLayer);
    pg.layers.append(drawLayer);

    for (size_t pi = 0; pi < panels.size(); ++pi) {
        const QRect pr = panels[pi].intersected(src.rect());
        PanelNode pn;
        pn.id = QStringLiteral("imp-p-%1-%2").arg(tag).arg(pi + 1);
        pn.label = QStringLiteral("Panel %1").arg(pi + 1);
        pn.normalizedRect = QRectF(
            static_cast<qreal>(pr.left()) / W,
            static_cast<qreal>(pr.top()) / H,
            static_cast<qreal>(pr.width()) / W,
            static_cast<qreal>(pr.height()) / H);
        pn.tonePreset = QStringLiteral("None");

        /* Extract pure #000 transparent-background ink layer */
        QImage ink(pr.width(), pr.height(), QImage::Format_RGBA8888);
        ink.fill(Qt::transparent);
        for (int y = 0; y < pr.height(); ++y) {
            const uchar *sr = src.constScanLine(pr.top() + y);
            uchar *dr = ink.scanLine(y);
            for (int x = 0; x < pr.width(); ++x) {
                const int sx = pr.left() + x;
                const int lum = (sr[sx * 4 + 0] * 299 + sr[sx * 4 + 1] * 587 + sr[sx * 4 + 2] * 114) / 1000;
                if (lum < 185) {
                    const uchar a = static_cast<uchar>(std::clamp(static_cast<int>((200 - lum) * 2.2), 40, 255));
                    dr[x * 4 + 0] = 0;
                    dr[x * 4 + 1] = 0;
                    dr[x * 4 + 2] = 0;
                    dr[x * 4 + 3] = a;
                }
            }
        }
        out.panelInkLayers.append(ink);

        /* Detect speech balloons: prefer DirectML RT-DETR detections inside this panel, else BFS enclosed-white fallback */
        if (useCtdBubbles) {
            for (const DetectedMangaRegion &reg : ctdBubbles) {
                if (!pn.normalizedRect.contains(reg.normalizedRect.center())) continue;
                bool dup = false;
                for (const SpeechBalloonNode &ex : pn.balloons) {
                    const QRectF inter = ex.normalizedRect.intersected(reg.normalizedRect);
                    const double ia = inter.isEmpty() ? 0.0 : (inter.width() * inter.height());
                    const double ua = ex.normalizedRect.width() * ex.normalizedRect.height()
                        + reg.normalizedRect.width() * reg.normalizedRect.height() - ia;
                    if (ua > 1e-9 && (ia / ua) > 0.35) { dup = true; break; }
                }
                if (dup) continue;
                SpeechBalloonNode bn;
                bn.id = QStringLiteral("imp-b-%1-%2-%3").arg(tag).arg(pi + 1).arg(pn.balloons.size() + 1);
                bn.text = QStringLiteral("…");
                bn.styleName = QStringLiteral("Oval");
                bn.verticalText = rtlReadingOrder;
                bn.normalizedRect = reg.normalizedRect.intersected(QRectF(0.0, 0.0, 1.0, 1.0));
                pn.balloons.append(bn);
                ++out.detectedBalloons;
            }
        } else {
            const int pw = pr.width();
            const int ph = pr.height();
            const int pArea = std::max(1, pw * ph);
            std::vector<uchar> vis(static_cast<size_t>(pw) * static_cast<size_t>(ph), 0);
            std::queue<int> q;
            for (int sy = 1; sy < ph - 1; ++sy) {
                for (int sx = 1; sx < pw - 1; ++sx) {
                    const size_t idx0 = static_cast<size_t>(sy) * pw + sx;
                    if (vis[idx0] || !isWhitePx(src.pixel(pr.left() + sx, pr.top() + sy))) continue;
                    vis[idx0] = 1;
                    q.push(sy * pw + sx);
                    int cnt = 0;
                    int minX = sx, maxX = sx, minY = sy, maxY = sy;
                    bool touchesBorder = false;
                    while (!q.empty()) {
                        const int cur = q.front(); q.pop();
                        const int cx = cur % pw;
                        const int cy = cur / pw;
                        ++cnt;
                        minX = std::min(minX, cx); maxX = std::max(maxX, cx);
                        minY = std::min(minY, cy); maxY = std::max(maxY, cy);
                        if (cx <= 2 || cy <= 2 || cx >= pw - 3 || cy >= ph - 3) touchesBorder = true;
                        static constexpr int kDx[4] = {-1, 1, 0, 0};
                        static constexpr int kDy[4] = {0, 0, -1, 1};
                        for (int k = 0; k < 4; ++k) {
                            const int nx = cx + kDx[k];
                            const int ny = cy + kDy[k];
                            if (nx < 0 || ny < 0 || nx >= pw || ny >= ph) continue;
                            const size_t ni = static_cast<size_t>(ny) * pw + nx;
                            if (!vis[ni] && isWhitePx(src.pixel(pr.left() + nx, pr.top() + ny))) {
                                vis[ni] = 1;
                                q.push(ny * pw + nx);
                            }
                        }
                    }
                    if (touchesBorder) continue;
                    const double areaFrac = static_cast<double>(cnt) / pArea;
                    const int bw = maxX - minX + 1;
                    const int bh = maxY - minY + 1;
                    const double solidity = static_cast<double>(cnt) / std::max(1, bw * bh);
                    const double aspect = static_cast<double>(bw) / std::max(1, bh);
                    if (areaFrac >= 0.012 && areaFrac <= 0.30 && solidity > 0.50 && aspect >= 0.22 && aspect <= 4.5) {
                        SpeechBalloonNode bn;
                        bn.id = QStringLiteral("imp-b-%1-%2-%3").arg(tag).arg(pi + 1).arg(pn.balloons.size() + 1);
                        bn.text = QStringLiteral("…");
                        bn.styleName = QStringLiteral("Oval");
                        bn.verticalText = rtlReadingOrder;
                        bn.normalizedRect = QRectF(
                            static_cast<qreal>(pr.left() + minX) / W,
                            static_cast<qreal>(pr.top() + minY) / H,
                            static_cast<qreal>(bw) / W,
                            static_cast<qreal>(bh) / H);
                        pn.balloons.append(bn);
                        ++out.detectedBalloons;
                    }
                }
            }
        }

        pg.panels.append(pn);
        ++out.detectedPanels;
    }

    out.page = std::move(pg);
    out.success = (out.detectedPanels > 0);
    out.summary = QStringLiteral("Imported %1 panel(s), %2 balloon(s), %3 clean ink layer(s) [%4].")
        .arg(out.detectedPanels)
        .arg(out.detectedBalloons)
        .arg(out.panelInkLayers.size())
        .arg(rtlReadingOrder ? QStringLiteral("RTL") : QStringLiteral("LTR"));
    return out;
}

} // namespace CrowAi
