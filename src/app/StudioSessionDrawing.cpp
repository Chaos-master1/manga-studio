#include "StudioSession.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "drawing/StrokeEngine.h"
#include "drawing/StrokeGeometry.h"
#include "drawing/VectorEraser.h"

#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QQueue>
#include <QTransform>
#include <QUuid>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace
{

void renumberPanels(PageNode &page)
{
    QHash<QString, QString> oldToNew;
    for (int index = 0; index < page.panels.size(); ++index) {
        const QString oldId = page.panels[index].id;
        const QString newId = QString("panel-%1").arg(index + 1);
        if (!oldId.isEmpty() && oldId != newId) {
            oldToNew.insert(oldId, newId);
        }
        page.panels[index].id = newId;
        page.panels[index].label = QString("Panel %1").arg(index + 1);
    }
    if (!oldToNew.isEmpty()) {
        for (LayerNode &layer : page.layers) {
            if (!layer.rasterPanelId.isEmpty() && oldToNew.contains(layer.rasterPanelId)) {
                layer.rasterPanelId = oldToNew.value(layer.rasterPanelId);
            }
            if (layer.id.startsWith(QLatin1String("ai-finish-"))) {
                const QString oldPid = layer.id.mid(10);
                if (oldToNew.contains(oldPid)) {
                    layer.id = QStringLiteral("ai-finish-") + oldToNew.value(oldPid);
                }
            }
        }
    }
}

void renumberBalloons(PanelNode &panel)
{
    for (int index = 0; index < panel.balloons.size(); ++index) {
        panel.balloons[index].id = QString("balloon-%1").arg(index + 1);
        panel.balloons[index].label = QString("Balloon %1").arg(index + 1);
    }
}

bool isLayerLockedForItem(const PageNode &page, const QString &layerId, const QString &layerName)
{
    if (!layerId.isEmpty()) {
        for (const LayerNode &l : page.layers) {
            if (l.id == layerId) return l.locked;
        }
    }
    if (!layerName.isEmpty()) {
        for (const LayerNode &l : page.layers) {
            if (l.name.compare(layerName, Qt::CaseInsensitive) == 0) return l.locked;
        }
    }
    return false;
}

} // namespace

int StudioSession::knifeSplitPanelsAlongLine(const QPointF &p0PageNorm, const QPointF &p1PageNorm, qreal gutterNorm)
{
    const PageNode *pageCheck = activePage();
    if (!pageCheck || pageCheck->panels.isEmpty()) {
        return 0;
    }
    if (QLineF(p0PageNorm, p1PageNorm).length() < 0.03) {
        return 0;
    }

    const qreal trimW = (m_document.pageSpec.trimWidthMm > 1.0) ? m_document.pageSpec.trimWidthMm : 127.0;
    const qreal trimH = (m_document.pageSpec.trimHeightMm > 1.0) ? m_document.pageSpec.trimHeightMm : 182.0;
    const qreal ax = trimW / trimH;
    auto toPhys = [ax](const QPointF &p) -> QPointF { return QPointF(p.x() * ax, p.y()); };
    auto fromPhys = [ax](const QPointF &q) -> QPointF { return QPointF(q.x() / ax, q.y()); };

    const QPointF p0Phys = toPhys(p0PageNorm);
    const QPointF p1Phys = toPhys(p1PageNorm);
    const QPointF segVec = p1Phys - p0Phys;
    const qreal segLen = std::hypot(segVec.x(), segVec.y());
    if (segLen < 1.0e-4) {
        return 0;
    }
    const QPointF d = segVec / segLen;
    const QPointF n(-d.y(), d.x());
    const qreal halfG = std::clamp(gutterNorm, 0.004, 0.06) * 0.5;

    auto signedDist = [&](const QPointF &ptPhys) -> qreal {
        return QPointF::dotProduct(ptPhys - p0Phys, n);
    };

    auto clipHalfPlane = [&](const QList<QPointF> &poly, qreal sign, qreal offset) -> QList<QPointF> {
        QList<QPointF> out;
        const int m = static_cast<int>(poly.size());
        if (m < 3) {
            return out;
        }
        auto eval = [&](const QPointF &pt) -> qreal {
            return sign * (signedDist(pt) - offset);
        };
        for (int i = 0; i < m; ++i) {
            const QPointF &cur = poly[i];
            const QPointF &prev = poly[(i + m - 1) % m];
            const qreal fCur = eval(cur);
            const qreal fPrev = eval(prev);
            const bool curIn = (fCur >= 0.0);
            const bool prevIn = (fPrev >= 0.0);
            if (curIn != prevIn) {
                const qreal denom = fPrev - fCur;
                if (std::abs(denom) > 1.0e-9) {
                    const qreal t = std::clamp(fPrev / denom, 0.0, 1.0);
                    out.append(prev + t * (cur - prev));
                }
            }
            if (curIn) {
                out.append(cur);
            }
        }
        return out;
    };

    auto polygonAreaNorm = [](const QList<QPointF> &poly) -> qreal {
        const int m = static_cast<int>(poly.size());
        if (m < 3) {
            return 0.0;
        }
        qreal sum = 0.0;
        for (int i = 0; i < m; ++i) {
            const QPointF &a = poly[i];
            const QPointF &b = poly[(i + 1) % m];
            sum += (a.x() * b.y() - b.x() * a.y());
        }
        return std::abs(sum) * 0.5;
    };

    auto isAxisAlignedRect = [](const QList<QPointF> &poly, const QRectF &bbox) -> bool {
        if (poly.size() != 4) {
            return false;
        }
        for (const QPointF &pt : poly) {
            const bool onX = (std::abs(pt.x() - bbox.left()) < 1.0e-4) || (std::abs(pt.x() - bbox.right()) < 1.0e-4);
            const bool onY = (std::abs(pt.y() - bbox.top()) < 1.0e-4) || (std::abs(pt.y() - bbox.bottom()) < 1.0e-4);
            if (!onX || !onY) {
                return false;
            }
        }
        return true;
    };

    QList<PanelNode> nextPanels;
    int splitCount = 0;
    int firstSplitIdx = -1;

    for (const PanelNode &original : pageCheck->panels) {
        QList<QPointF> ringNorm = original.polygonCorners;
        if (ringNorm.size() < 3) {
            const QRectF &r = original.normalizedRect;
            ringNorm = { r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft() };
        }

        QList<QPointF> ringPhys;
        ringPhys.reserve(ringNorm.size());
        qreal minDist = 1.0e9;
        qreal maxDist = -1.0e9;
        for (const QPointF &v : ringNorm) {
            const QPointF vp = toPhys(v);
            ringPhys.append(vp);
            const qreal sd = signedDist(vp);
            minDist = std::min(minDist, sd);
            maxDist = std::max(maxDist, sd);
        }

        const bool crossesPlane = (minDist < -halfG) && (maxDist > halfG);
        if (!crossesPlane) {
            nextPanels.append(original);
            continue;
        }
        // Exact intersection interval of the cut line (signedDist == 0) with the polygon edges
        qreal hitMinProj = 1.0e9;
        qreal hitMaxProj = -1.0e9;
        const int rn = static_cast<int>(ringPhys.size());
        for (int i = 0; i < rn; ++i) {
            const QPointF &a = ringPhys[i];
            const QPointF &b = ringPhys[(i + 1) % rn];
            const qreal da = signedDist(a);
            const qreal db = signedDist(b);
            if ((da <= 0.0 && db >= 0.0) || (da >= 0.0 && db <= 0.0)) {
                const qreal denom = db - da;
                const QPointF hit = (std::abs(denom) > 1.0e-9)
                    ? (a + (std::clamp(-da / denom, 0.0, 1.0)) * (b - a))
                    : a;
                const qreal pj = QPointF::dotProduct(hit - p0Phys, d);
                hitMinProj = std::min(hitMinProj, pj);
                hitMaxProj = std::max(hitMaxProj, pj);
            }
        }
        const bool overlapsSeg = (hitMaxProj >= -0.005) && (hitMinProj <= segLen + 0.005);
        if (!overlapsSeg) {
            nextPanels.append(original);
            continue;
        }

        const QList<QPointF> polyAPhys = clipHalfPlane(ringPhys, -1.0, -halfG); // sd <= -halfG
        const QList<QPointF> polyBPhys = clipHalfPlane(ringPhys, +1.0, +halfG); // sd >= +halfG
        if (polyAPhys.size() < 3 || polyBPhys.size() < 3) {
            nextPanels.append(original);
            continue;
        }

        QList<QPointF> polyANorm;
        QList<QPointF> polyBNorm;
        for (const QPointF &vp : polyAPhys) {
            const QPointF vn = fromPhys(vp);
            polyANorm.append(QPointF(std::clamp(vn.x(), 0.0, 1.0), std::clamp(vn.y(), 0.0, 1.0)));
        }
        for (const QPointF &vp : polyBPhys) {
            const QPointF vn = fromPhys(vp);
            polyBNorm.append(QPointF(std::clamp(vn.x(), 0.0, 1.0), std::clamp(vn.y(), 0.0, 1.0)));
        }

        if (polygonAreaNorm(polyANorm) < 0.0025 || polygonAreaNorm(polyBNorm) < 0.0025) {
            nextPanels.append(original);
            continue;
        }

        const QRectF bboxA = QPolygonF(polyANorm).boundingRect();
        const QRectF bboxB = QPolygonF(polyBNorm).boundingRect();
        if (bboxA.width() < 0.02 || bboxA.height() < 0.02 || bboxB.width() < 0.02 || bboxB.height() < 0.02) {
            nextPanels.append(original);
            continue;
        }

        PanelNode childA = original;
        PanelNode childB = original;
        childA.id = QStringLiteral("panel-knife-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
        childB.id = QStringLiteral("panel-knife-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
        childA.normalizedRect = bboxA;
        childB.normalizedRect = bboxB;
        childA.polygonCorners = isAxisAlignedRect(polyANorm, bboxA) ? QList<QPointF>{} : polyANorm;
        childB.polygonCorners = isAxisAlignedRect(polyBNorm, bboxB) ? QList<QPointF>{} : polyBNorm;
        childB.beat = original.beat + QStringLiteral(" (cut B)");
        childB.scene3d.bakedInkBlobPath.clear();
        childB.scene3d.bakedToneBlobPath.clear();
        childB.scene3d.bakedCompositeBlobPath.clear();
        childB.scene3d.bakedSceneHash.clear();
        if (childB.scene3d.enabled && childB.scene3d.renderState == PanelRenderState::Baked) {
            childB.scene3d.renderState = PanelRenderState::Live;
        }

        childA.balloons.clear();
        childB.balloons.clear();
        for (const SpeechBalloonNode &bn : original.balloons) {
            if (signedDist(toPhys(bn.normalizedRect.center())) < 0.0) {
                childA.balloons.append(bn);
            } else {
                childB.balloons.append(bn);
            }
        }
        childA.objects.clear();
        childB.objects.clear();
        for (const SceneObjectNode &ob : original.objects) {
            if (signedDist(toPhys(ob.normalizedRect.center())) < 0.0) {
                childA.objects.append(ob);
            } else {
                childB.objects.append(ob);
            }
        }
        childA.strokes.clear();
        childB.strokes.clear();
        for (const StrokeNode &st : original.strokes) {
            QPointF centroid(0.0, 0.0);
            if (!st.points.isEmpty()) {
                for (const StrokePoint &sp : st.points) {
                    centroid += StrokeGeometry::panelLocalToPageNorm(sp.position, original.normalizedRect);
                }
                centroid /= static_cast<qreal>(st.points.size());
            } else {
                centroid = StrokeGeometry::panelLocalToPageNorm(st.normalizedRect.center(), original.normalizedRect);
            }
            const bool toA = (signedDist(toPhys(centroid)) < 0.0);
            PanelNode &dst = toA ? childA : childB;
            StrokeNode remapped = st;
            for (StrokePoint &sp : remapped.points) {
                const QPointF pgPt = StrokeGeometry::panelLocalToPageNorm(sp.position, original.normalizedRect);
                sp.position = StrokeGeometry::pageNormToPanelLocal(pgPt, dst.normalizedRect);
            }
            remapped.normalizedRect = StrokeGeometry::localBBoxFromPoints(remapped.points, 0.005, 0.005);
            dst.strokes.append(remapped);
        }

        renumberBalloons(childA);
        renumberBalloons(childB);
        if (firstSplitIdx < 0) {
            firstSplitIdx = static_cast<int>(nextPanels.size());
        }
        nextPanels.append(childA);
        nextPanels.append(childB);
        ++splitCount;
    }

    if (splitCount == 0) {
        return 0;
    }

    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        pg.panels = nextPanels;
        renumberPanels(pg);
    });
    m_activePanelIndex = firstSplitIdx >= 0 ? firstSplitIdx : 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return splitCount;
}

SymmetryRulerConfig StudioSession::activePageSymmetryRuler() const
{
    const PageNode *p = activePage();
    return p ? p->symmetryRuler : SymmetryRulerConfig{};
}

void StudioSession::setActivePageSymmetryRuler(const SymmetryRulerConfig &cfg, bool recordUndo)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    SymmetryRulerConfig clean = cfg;
    clean.mode = std::clamp(clean.mode, 1, 5);
    clean.center = QPointF(std::clamp(clean.center.x(), 0.0, 1.0), std::clamp(clean.center.y(), 0.0, 1.0));
    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        pg.symmetryRuler = clean;
    }, recordUndo);
    Q_EMIT documentChanged();
}

void StudioSession::toggleSymmetryRuler(int mode)
{
    SymmetryRulerConfig cur = activePageSymmetryRuler();
    const int m = std::clamp(mode, 1, 5);
    if (cur.enabled && cur.mode == m) {
        cur.enabled = false;
    } else {
        if (!cur.enabled) {
            if (const PanelNode *pn = activePanel()) {
                cur.center = pn->normalizedRect.center();
            }
        }
        cur.enabled = true;
        cur.mode = m;
    }
    setActivePageSymmetryRuler(cur, true);
}

QList<QList<StrokePoint>> StudioSession::buildSymmetryStrokes(
    const QList<StrokePoint> &panelLocalPts,
    const QRectF &panelRectNorm,
    const SymmetryRulerConfig &cfg,
    qreal pageAspect)
{
    QList<QList<StrokePoint>> out;
    if (!cfg.enabled || panelLocalPts.isEmpty()) {
        return out;
    }
    const qreal ax = (pageAspect > 0.05) ? pageAspect : (127.0 / 182.0);
    const qreal angRad = qDegreesToRadians(cfg.axisAngleDeg);
    const qreal cA = std::cos(angRad);
    const qreal sA = std::sin(angRad);

    auto reflectLine = [&](const QPointF &dv, qreal ux, qreal uy) -> QPointF {
        const qreal proj = dv.x() * ux + dv.y() * uy;
        return QPointF(2.0 * proj * ux - dv.x(), 2.0 * proj * uy - dv.y());
    };
    auto rotateVec = [&](const QPointF &dv, qreal theta) -> QPointF {
        const qreal ct = std::cos(theta);
        const qreal st = std::sin(theta);
        return QPointF(dv.x() * ct - dv.y() * st, dv.x() * st + dv.y() * ct);
    };

    auto pushTransformed = [&](const std::function<QPointF(const QPointF &)> &fn) {
        QList<StrokePoint> copy;
        copy.reserve(panelLocalPts.size());
        for (const StrokePoint &sp : panelLocalPts) {
            const QPointF pgPt = StrokeGeometry::panelLocalToPageNorm(sp.position, panelRectNorm);
            const QPointF dv((pgPt.x() - cfg.center.x()) * ax, pgPt.y() - cfg.center.y());
            const QPointF rv = fn(dv);
            const QPointF outPg(cfg.center.x() + rv.x() / ax, cfg.center.y() + rv.y());
            copy.append(StrokePoint(StrokeGeometry::pageNormToPanelLocal(outPg, panelRectNorm), sp.pressure));
        }
        out.append(copy);
    };

    switch (std::clamp(cfg.mode, 1, 5)) {
    case 1:
        pushTransformed([&](const QPointF &dv) { return reflectLine(dv, -sA, cA); });
        break;
    case 2:
        pushTransformed([&](const QPointF &dv) { return reflectLine(dv, cA, sA); });
        break;
    case 3:
        pushTransformed([&](const QPointF &dv) { return reflectLine(dv, -sA, cA); });
        pushTransformed([&](const QPointF &dv) { return reflectLine(dv, cA, sA); });
        pushTransformed([&](const QPointF &dv) { return QPointF(-dv.x(), -dv.y()); });
        break;
    case 4:
        for (int k = 1; k < 6; ++k) {
            const qreal theta = (2.0 * M_PI * k) / 6.0;
            pushTransformed([&](const QPointF &dv) { return rotateVec(dv, theta); });
        }
        break;
    case 5:
        for (int k = 1; k < 8; ++k) {
            const qreal theta = (2.0 * M_PI * k) / 8.0;
            pushTransformed([&](const QPointF &dv) { return rotateVec(dv, theta); });
        }
        break;
    }
    return out;
}

void StudioSession::beginStroke(const QString &tool, const QColor &color, qreal baseWidth, const QString &layerName, qreal pressureCurve)
{
    const PageNode *pg = activePage();
    const QString effectiveLayer = layerName.isEmpty() ? m_strokeLayerName : layerName;
    if (pg && isLayerLockedForItem(*pg, QString(), effectiveLayer)) {
        m_inProgressStroke = StrokeNode{};
        return;
    }
    m_inProgressStroke = StrokeNode{};
    m_inProgressStroke.id = QStringLiteral("stroke-%1").arg(QDateTime::currentMSecsSinceEpoch());
    m_inProgressStroke.tool = tool;
    m_inProgressStroke.color = color;
    m_inProgressStroke.baseWidth = qMax(0.5, baseWidth);
    m_inProgressStroke.widthMm = StrokeGeometry::legacyPxToMm(baseWidth);
    m_inProgressStroke.pressureCurve = qMax(0.1, qMin(5.0, pressureCurve));
    if (!m_document.toolState.brushPresets.isEmpty()
        && m_document.toolState.activeBrushPresetIndex >= 0
        && m_document.toolState.activeBrushPresetIndex < m_document.toolState.brushPresets.size()) {
        const BrushPreset &bp = m_document.toolState.brushPresets[m_document.toolState.activeBrushPresetIndex];
        m_inProgressStroke.opacity = qBound(0.05, bp.opacity * bp.flow, 1.0);
        m_inProgressStroke.pressureSize = bp.pressureSize;
        m_inProgressStroke.pressureOpacity = bp.pressureOpacity || bp.pressureFlow;
        if (bp.maxWidth > 0.05) {
            m_inProgressStroke.minWidthFactor = qBound(0.05, bp.minWidth / bp.maxWidth, 1.0);
        }
        m_inProgressStroke.analogGrain = qBound(0.0, bp.analogGrain, 1.0);
        m_inProgressStroke.brushPresetId = bp.id;
    }
    m_inProgressStroke.layerName = effectiveLayer;
    m_inProgressStroke.coordSpace = QStringLiteral("panelNorm");
    if (pg) {
        for (const LayerNode &l : pg->layers) {
            if (l.name.compare(effectiveLayer, Qt::CaseInsensitive) == 0) {
                m_inProgressStroke.layerId = l.id;
                m_inProgressStroke.layerName = l.name;
                break;
            }
        }
    }
}

void StudioSession::appendStrokePoint(const QPointF &normalizedPoint, qreal pressure)
{
    if (m_inProgressStroke.id.isEmpty()) {
        return;
    }
    const qreal clampedPressure = qBound(0.05, pressure, 1.0);
    m_inProgressStroke.points.append(StrokePoint(normalizedPoint, clampedPressure));
    if (m_inProgressStroke.points.size() == 1) {
        m_inProgressStroke.normalizedRect = QRectF(normalizedPoint, normalizedPoint);
    } else {
        const QPointF &p = normalizedPoint;
        if (p.x() < m_inProgressStroke.normalizedRect.left()) {
            m_inProgressStroke.normalizedRect.setLeft(p.x());
        }
        if (p.x() > m_inProgressStroke.normalizedRect.right()) {
            m_inProgressStroke.normalizedRect.setRight(p.x());
        }
        if (p.y() < m_inProgressStroke.normalizedRect.top()) {
            m_inProgressStroke.normalizedRect.setTop(p.y());
        }
        if (p.y() > m_inProgressStroke.normalizedRect.bottom()) {
            m_inProgressStroke.normalizedRect.setBottom(p.y());
        }
    }
}

StrokeNode StudioSession::endStroke()
{
    if (m_inProgressStroke.id.isEmpty() || m_inProgressStroke.points.isEmpty()) {
        m_inProgressStroke = StrokeNode{};
        return m_inProgressStroke;
    }
    const PageNode *pageCheck = activePage();
    if (!pageCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pageCheck->panels.size()) {
        m_inProgressStroke = StrokeNode{};
        return m_inProgressStroke;
    }

    StrokeNode working = m_inProgressStroke;
    working.coordSpace = QStringLiteral("panelNorm");
    const PanelNode &panelConst = pageCheck->panels[m_activePanelIndex];

    if (working.tool == QLatin1String("Eraser") && m_vectorEraseMode) {
        const qreal radius = std::clamp(working.baseWidth * 0.0022, 0.006, 0.035);
        /* Partition panel strokes so Vector Eraser NEVER modifies locked, hidden, or other-layer strokes */
        const LayerNode *activeLayer = nullptr;
        for (const LayerNode &ln : pageCheck->layers) {
            if (ln.name == working.layerName) { activeLayer = &ln; break; }
        }
        const bool activeLayerEditable = !activeLayer || (activeLayer->visible && !activeLayer->locked);
        VectorEraseResult panelRes;
        QList<StrokeNode> mergedPanel;
        if (activeLayerEditable) {
            QList<StrokeNode> editable;
            QList<StrokeNode> untouched;
            for (const StrokeNode &s : panelConst.strokes) {
                if (s.layerName == working.layerName) {
                    editable.append(s);
                } else {
                    untouched.append(s);
                }
            }
            panelRes = VectorEraser::eraseAtIntersection(editable, working, radius);
            if (panelRes.modified()) {
                mergedPanel = untouched;
                mergedPanel.append(editable);
            }
        }
        /* Always check loose strokes independently with page-normalized radius */
        StrokeNode eraserPage = working;
        for (StrokePoint &pt : eraserPage.points) {
            pt.position = StrokeGeometry::panelLocalToPageNorm(pt.position, panelConst.normalizedRect);
        }
        const qreal prScale = qMax(panelConst.normalizedRect.width(), panelConst.normalizedRect.height());
        const qreal looseRadius = std::clamp(radius * (prScale > 0.05 ? prScale : 0.5), 0.004, 0.025);
        QList<StrokeNode> editableLoose;
        QList<StrokeNode> untouchedLoose;
        for (const StrokeNode &s : pageCheck->looseStrokes) {
            if (activeLayerEditable && s.layerName == working.layerName) {
                editableLoose.append(s);
            } else {
                untouchedLoose.append(s);
            }
        }
        const VectorEraseResult looseRes = activeLayerEditable
            ? VectorEraser::eraseAtIntersection(editableLoose, eraserPage, looseRadius)
            : VectorEraseResult{};
        if (panelRes.modified() || looseRes.modified()) {
            mutateWithUndo([&](ProjectDocument &doc) {
                if (panelRes.modified()) {
                    PanelNode &target = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
                    target.strokes = mergedPanel;
                }
                if (looseRes.modified()) {
                    QList<StrokeNode> mergedLoose = untouchedLoose;
                    mergedLoose.append(editableLoose);
                    doc.pages[m_activePageIndex].looseStrokes = mergedLoose;
                }
                doc.history.append(QStringLiteral("Vector erase on %1 (removed=%2 trimmed=%3 split=%4)")
                    .arg(panelConst.label)
                    .arg(panelRes.strokesRemoved + looseRes.strokesRemoved)
                    .arg(panelRes.strokesTrimmed + looseRes.strokesTrimmed)
                    .arg(panelRes.strokesSplit + looseRes.strokesSplit));
            });
        }
        m_inProgressStroke = StrokeNode{};
        Q_EMIT documentChanged();
        return working;
    }

    const qreal trimW = (m_document.pageSpec.trimWidthMm > 1.0) ? m_document.pageSpec.trimWidthMm : 127.0;
    const qreal trimH = (m_document.pageSpec.trimHeightMm > 1.0) ? m_document.pageSpec.trimHeightMm : 182.0;
    const qreal pageAspect = trimW / trimH;
    const SymmetryRulerConfig symCfg = pageCheck->symmetryRuler;
    const QList<QList<StrokePoint>> mirrorPtLists = (symCfg.enabled && working.tool != QLatin1String("Eraser"))
        ? buildSymmetryStrokes(working.points, panelConst.normalizedRect, symCfg, pageAspect)
        : QList<QList<StrokePoint>>{};

    mutateActivePageWithDeltaUndo([&](PageNode &page) {
        bool layerExists = false;
        QString foundLayerId;
        for (const LayerNode &layer : page.layers) {
            if (layer.name == working.layerName) {
                layerExists = true;
                foundLayerId = layer.id;
                break;
            }
        }
        if (!layerExists) {
            LayerNode nl;
            nl.name = working.layerName;
            nl.visible = true;
            nl.id = QStringLiteral("layer-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
            foundLayerId = nl.id;
            page.layers.append(nl);
        }
        PanelNode &panel = page.panels[m_activePanelIndex];
        StrokeNode toAdd = working;
        toAdd.layerId = foundLayerId;
        toAdd.coordSpace = QStringLiteral("panelNorm");
        const qreal panelMmW = panel.normalizedRect.width() * trimW;
        const qreal panelMmH = panel.normalizedRect.height() * trimH;
        const qreal padX = (toAdd.widthMm > 0.0 && panelMmW > 1e-4) ? (0.5 * toAdd.widthMm / panelMmW) : 0.005;
        const qreal padY = (toAdd.widthMm > 0.0 && panelMmH > 1e-4) ? (0.5 * toAdd.widthMm / panelMmH) : 0.005;
        toAdd.normalizedRect = StrokeGeometry::localBBoxFromPoints(toAdd.points, padX, padY);
        panel.strokes.append(toAdd);
        for (const QList<StrokePoint> &mPts : mirrorPtLists) {
            StrokeNode mirror = toAdd;
            mirror.id = QStringLiteral("stroke-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
            mirror.points = mPts;
            mirror.normalizedRect = StrokeGeometry::localBBoxFromPoints(mirror.points, padX, padY);
            panel.strokes.append(mirror);
        }
    });
    m_inProgressStroke = StrokeNode{};
    Q_EMIT documentChanged();
    return working;
}

void StudioSession::cancelStroke()
{
    m_inProgressStroke = StrokeNode{};
}

bool StudioSession::deleteStrokeAt(int pageIndex, int panelIndex, int strokeIndex)
{
    if (pageIndex < 0 || pageIndex >= m_document.pages.size()) {
        return false;
    }
    const PageNode &page = m_document.pages[pageIndex];
    if (panelIndex < 0 || panelIndex >= page.panels.size()) {
        return false;
    }
    const PanelNode &panel = page.panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= panel.strokes.size()) {
        return false;
    }
    captureUndoPoint();
    PanelNode &detachedPanel = m_document.pages[pageIndex].panels[panelIndex];
    const StrokeNode removed = detachedPanel.strokes.takeAt(strokeIndex);
    m_document.history.append(QString("Erased %1 stroke on %2 (%3 pts)")
        .arg(removed.tool, detachedPanel.label)
        .arg(removed.points.size()));
    Q_EMIT documentChanged();
    return true;
}

int StudioSession::simplifyStroke(int pageIndex, int panelIndex, int strokeIndex, qreal tolerance)
{
    if (pageIndex < 0 || pageIndex >= m_document.pages.size() || tolerance <= 0.0) return 0;
    const PageNode &page = m_document.pages[pageIndex];
    if (panelIndex < 0 || panelIndex >= page.panels.size()) return 0;
    const PanelNode &panel = page.panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= panel.strokes.size() || panel.strokes[strokeIndex].points.size() < 3) return 0;
    const StrokeNode original = panel.strokes[strokeIndex];
    const StrokeNode reduced = StrokeEngine::simplifyStroke(original, tolerance);
    const int removed = original.points.size() - reduced.points.size();
    if (removed <= 0) return 0;
    if (pageIndex == m_activePageIndex) {
        mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
            pgRef.panels[panelIndex].strokes[strokeIndex] = reduced;
        });
    } else {
        mutateWithUndo([&](ProjectDocument &doc) {
            doc.pages[pageIndex].panels[panelIndex].strokes[strokeIndex] = reduced;
        });
    }
    Q_EMIT documentChanged();
    return removed;
}

int StudioSession::simplifyActivePanelStrokes(qreal tolerance)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size() || tolerance <= 0.0) return 0;
    const PageNode &pc = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= pc.panels.size()) return 0;
    int totalRemoved = 0;
    int affectedStrokes = 0;
    QVector<QPair<int, int>> candidates;
    const int pi = m_activePanelIndex;
    for (int si = 0; si < pc.panels[pi].strokes.size(); ++si) {
        const StrokeNode &st = pc.panels[pi].strokes[si];
        if (st.points.size() < 3) continue;
        const QList<StrokePoint> reduced = StrokeEngine::simplify(st.points, tolerance);
        if (st.points.size() - reduced.size() > 0) {
            totalRemoved += (st.points.size() - reduced.size());
            ++affectedStrokes;
            candidates.append({pi, si});
        }
    }
    if (totalRemoved == 0) return 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[m_activePageIndex];
        for (const auto &c : candidates) {
            StrokeNode &st = page.panels[c.first].strokes[c.second];
            st = StrokeEngine::simplifyStroke(st, tolerance);
        }
        doc.history.append(QString("Simplified %1 stroke(s) on page %2, removed %3 point(s) (tol=%4)")
            .arg(affectedStrokes).arg(m_activePageIndex + 1).arg(totalRemoved).arg(tolerance, 0, 'f', 4));
    });
    Q_EMIT documentChanged();
    return totalRemoved;
}

const StrokeNode &StudioSession::inProgressStroke() const
{
    return m_inProgressStroke;
}

void StudioSession::setStrokeTool(StudioTool tool)
{
    QString strokeToolName;
    switch (tool) {
    case StudioTool::Pencil:
        strokeToolName = QStringLiteral("Pencil");
        break;
    case StudioTool::Ink:
        strokeToolName = QStringLiteral("Ink");
        break;
    case StudioTool::Eraser:
        strokeToolName = QStringLiteral("Eraser");
        break;
    default:
        return;
    }
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.tool = strokeToolName;
    }
}

void StudioSession::setStrokeColor(const QColor &color)
{
    if (!color.isValid()) {
        return;
    }
    m_strokeColor = color;
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.color = color;
    }
}

void StudioSession::setStrokeWidth(qreal width)
{
    m_strokeWidth = qMax(0.5, width);
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.baseWidth = m_strokeWidth;
    }
}

void StudioSession::setStrokeLayerName(const QString &layerName)
{
    if (layerName.isEmpty()) {
        return;
    }
    m_strokeLayerName = layerName;
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.layerName = layerName;
    }
}

// Brush presets
QList<BrushPreset> StudioSession::brushPresets() const
{
    return m_document.toolState.brushPresets;
}

int StudioSession::activeBrushPresetIndex() const
{
    return m_document.toolState.activeBrushPresetIndex;
}

void StudioSession::setActiveBrushPresetIndex(int index)
{
    if (index < 0 || index >= m_document.toolState.brushPresets.size()) {
        return;
    }
    m_document.toolState.activeBrushPresetIndex = index;
    const BrushPreset &preset = m_document.toolState.brushPresets[index];
    m_strokeColor = preset.color;
    m_strokeWidth = preset.baseWidth;
    if (!m_inProgressStroke.id.isEmpty()) {
        m_inProgressStroke.tool = preset.tool;
        m_inProgressStroke.color = preset.color;
        m_inProgressStroke.baseWidth = preset.baseWidth;
        m_inProgressStroke.pressureCurve = preset.pressureCurve;
    }
}

void StudioSession::addBrushPreset(const BrushPreset &preset)
{
    m_document.toolState.brushPresets.append(preset);
}

void StudioSession::removeBrushPreset(int index)
{
    if (index < 0 || index >= m_document.toolState.brushPresets.size()) {
        return;
    }
    m_document.toolState.brushPresets.removeAt(index);
    if (m_document.toolState.activeBrushPresetIndex >= m_document.toolState.brushPresets.size()) {
        m_document.toolState.activeBrushPresetIndex = qMax(0, m_document.toolState.brushPresets.size() - 1);
    }
}

void StudioSession::updateBrushPreset(int index, const BrushPreset &preset)
{
    if (index < 0 || index >= m_document.toolState.brushPresets.size()) {
        return;
    }
    m_document.toolState.brushPresets[index] = preset;
}

BrushPreset StudioSession::activeBrushPreset() const
{
    const int index = m_document.toolState.activeBrushPresetIndex;
    if (index >= 0 && index < m_document.toolState.brushPresets.size()) {
        return m_document.toolState.brushPresets[index];
    }
    return BrushPreset{};
}

// Selection
namespace
{

QJsonObject clipRectToJson(const QRectF &r)
{
    return QJsonObject{{"x", r.x()}, {"y", r.y()}, {"width", r.width()}, {"height", r.height()}};
}

QRectF clipRectFromJson(const QJsonObject &o)
{
    return QRectF(o["x"].toDouble(), o["y"].toDouble(), o["width"].toDouble(), o["height"].toDouble());
}

bool clipItemInSelection(const SelectionState &sel, const QRectF &itemRect)
{
    const QRectF r = sel.normalizedRect.normalized();
    if (sel.mode == SelectionMode::Lasso && sel.normalizedPath.size() >= 3) {
        QPainterPath path;
        path.moveTo(sel.normalizedPath.first());
        for (int i = 1; i < sel.normalizedPath.size(); ++i) {
            path.lineTo(sel.normalizedPath[i]);
        }
        path.closeSubpath();
        return path.intersects(itemRect) || path.contains(itemRect.center());
    }
    return r.intersects(itemRect);
}

QRectF strokePageNormBBox(const StrokeNode &st, const QRectF &panelNormRect)
{
    QRectF local = st.normalizedRect.isValid() && !st.normalizedRect.isEmpty()
        ? st.normalizedRect
        : StrokeGeometry::localBBoxFromPoints(st.points, 0.005, 0.005);
    if (local.width() < 0.004 || local.height() < 0.004) {
        local.adjust(-0.005, -0.005, 0.005, 0.005);
    }
    return StrokeGeometry::panelBBoxToPageNorm(local, panelNormRect);
}

void collectTargetItemIds(
    const ProjectDocument &doc,
    int pageIdx,
    int defaultPanelIdx,
    const SelectionState &sel,
    int activeObjIdx,
    int activeBalloonIdx,
    bool skipLocked,
    int &outPanelIdx,
    QStringList &sIds,
    QStringList &oIds,
    QStringList &bIds)
{
    sIds.clear(); oIds.clear(); bIds.clear();
    outPanelIdx = defaultPanelIdx;
    if (pageIdx < 0 || pageIdx >= doc.pages.size()) return;
    const PageNode &page = doc.pages[pageIdx];
    int panelIdx = (sel.active && sel.selectionPanelIndex >= 0 && sel.selectionPanelIndex < page.panels.size())
        ? sel.selectionPanelIndex : defaultPanelIdx;
    if (panelIdx < 0 || panelIdx >= page.panels.size()) return;
    const PanelNode &panel = page.panels[panelIdx];

    if (sel.active && sel.closed) {
        for (const StrokeNode &st : panel.strokes) {
            if (skipLocked && isLayerLockedForItem(page, st.layerId, st.layerName)) continue;
            if (clipItemInSelection(sel, strokePageNormBBox(st, panel.normalizedRect))) sIds.append(st.id);
        }
        for (const SceneObjectNode &o : panel.objects) {
            if (skipLocked && isLayerLockedForItem(page, o.layerId, o.layerName)) continue;
            if (clipItemInSelection(sel, o.normalizedRect)) oIds.append(o.id);
        }
        for (const SpeechBalloonNode &b : panel.balloons) {
            if (skipLocked && isLayerLockedForItem(page, b.layerId, QString())) continue;
            if (clipItemInSelection(sel, b.normalizedRect)) bIds.append(b.id);
        }
        if (!sIds.isEmpty() || !oIds.isEmpty() || !bIds.isEmpty()) {
            outPanelIdx = panelIdx;
            return;
        }
    }

    /* Single-item fallback when user has clicked an object/balloon rather than marquee-selected */
    if (activeObjIdx >= 0 && activeObjIdx < panel.objects.size()) {
        const SceneObjectNode &o = panel.objects[activeObjIdx];
        if (!skipLocked || !isLayerLockedForItem(page, o.layerId, o.layerName)) oIds.append(o.id);
    } else if (activeBalloonIdx >= 0 && activeBalloonIdx < panel.balloons.size()) {
        const SpeechBalloonNode &b = panel.balloons[activeBalloonIdx];
        if (!skipLocked || !isLayerLockedForItem(page, b.layerId, QString())) bIds.append(b.id);
    }
    outPanelIdx = panelIdx;
}

QJsonObject strokeClipToJson(const StrokeNode &s)
{
    QJsonArray pts;
    for (const StrokePoint &p : s.points) {
        pts.append(QJsonObject{{"x", p.position.x()}, {"y", p.position.y()}, {"pressure", p.pressure}});
    }
    return QJsonObject{
        {"tool", s.tool}, {"brushPresetId", s.brushPresetId}, {"layerName", s.layerName}, {"color", s.color.name(QColor::HexArgb)},
        {"baseWidth", s.baseWidth}, {"widthMm", s.widthMm}, {"pressureCurve", s.pressureCurve},
        {"opacity", s.opacity}, {"pressureSize", s.pressureSize},
        {"pressureOpacity", s.pressureOpacity}, {"minWidthFactor", s.minWidthFactor},
        {"analogGrain", s.analogGrain},
        {"points", pts}
    };
}

StrokeNode strokeClipFromJson(const QJsonObject &o)
{
    StrokeNode s;
    s.tool = o["tool"].toString(QStringLiteral("Ink"));
    s.brushPresetId = o["brushPresetId"].toString();
    s.layerName = o["layerName"].toString(QStringLiteral("Drawing"));
    s.color = QColor(o["color"].toString(QStringLiteral("#1a1410")));
    s.baseWidth = o["baseWidth"].toDouble(2.0);
    s.widthMm = o["widthMm"].toDouble(0.0);
    s.pressureCurve = o["pressureCurve"].toDouble(1.0);
    s.opacity = o["opacity"].toDouble(1.0);
    s.pressureSize = o["pressureSize"].toBool(true);
    s.pressureOpacity = o["pressureOpacity"].toBool(false);
    s.minWidthFactor = o["minWidthFactor"].toDouble(0.25);
    s.analogGrain = qBound(0.0, o["analogGrain"].toDouble(0.0), 1.0);
    for (const QJsonValue &v : o["points"].toArray()) {
        const QJsonObject p = v.toObject();
        s.points.append(StrokePoint(QPointF(p["x"].toDouble(), p["y"].toDouble()), p["pressure"].toDouble(1.0)));
    }
    s.coordSpace = QStringLiteral("panelNorm");
    s.normalizedRect = StrokeGeometry::localBBoxFromPoints(s.points, 0.01, 0.01);
    return s;
}

QJsonObject objectClipToJson(const SceneObjectNode &o)
{
    QJsonObject j = clipRectToJson(o.normalizedRect);
    j["label"] = o.label; j["category"] = o.category; j["layerName"] = o.layerName;
    j["sourceName"] = o.sourceName; j["depth"] = o.depth; j["rotation"] = o.rotation;
    j["scale"] = o.scale; j["opacity"] = o.opacity; j["materialAssetId"] = o.materialAssetId;
    return j;
}

SceneObjectNode objectClipFromJson(const QJsonObject &j)
{
    SceneObjectNode o;
    o.label = j["label"].toString(); o.category = j["category"].toString();
    o.layerName = j["layerName"].toString(QStringLiteral("Drawing"));
    o.normalizedRect = clipRectFromJson(j);
    o.sourceName = j["sourceName"].toString(); o.depth = j["depth"].toInt();
    o.rotation = j["rotation"].toDouble(); o.scale = j["scale"].toDouble(1.0);
    o.opacity = j["opacity"].toDouble(1.0); o.materialAssetId = j["materialAssetId"].toString();
    return o;
}

QJsonObject balloonClipToJson(const SpeechBalloonNode &b)
{
    QJsonObject j = clipRectToJson(b.normalizedRect);
    j["label"] = b.label; j["text"] = b.text; j["tailX"] = b.tailAnchor.x(); j["tailY"] = b.tailAnchor.y();
    j["styleName"] = b.styleName; j["styleLibraryId"] = b.styleLibraryId; j["styleCustomized"] = b.styleCustomized;
    j["borderWidthOverride"] = b.borderWidthOverride; j["cornerRadiusOverride"] = b.cornerRadiusOverride;
    j["shapeOverride"] = b.shapeOverride; j["tailPositionOverride"] = b.tailPositionOverride;
    j["tailSizeOverride"] = b.tailSizeOverride; j["dashedOverride"] = b.dashedOverride; j["dashedOverrideSet"] = b.dashedOverrideSet;
    j["fillColorOverride"] = b.fillColorOverride; j["borderColorOverride"] = b.borderColorOverride;
    j["textStyleLibraryId"] = b.textStyleLibraryId; j["textCustomized"] = b.textCustomized;
    j["textFontFamilyOverride"] = b.textFontFamilyOverride; j["textFontSizeOverride"] = b.textFontSizeOverride;
    j["textBoldOverride"] = b.textBoldOverride; j["textBoldOverrideSet"] = b.textBoldOverrideSet;
    j["textItalicOverride"] = b.textItalicOverride; j["textItalicOverrideSet"] = b.textItalicOverrideSet;
    j["textColorOverride"] = b.textColorOverride; j["textLetterSpacingOverride"] = b.textLetterSpacingOverride;
    j["rubyEnabled"] = b.rubyEnabled; j["rubyText"] = b.rubyText;
    j["textOutlineWidth"] = b.textOutlineWidth; j["textOutlineColor"] = b.textOutlineColor;
    j["autoFitText"] = b.autoFitText; j["verticalText"] = b.verticalText;
    return j;
}

SpeechBalloonNode balloonClipFromJson(const QJsonObject &j)
{
    SpeechBalloonNode b;
    b.label = j["label"].toString(); b.text = j["text"].toString();
    b.normalizedRect = clipRectFromJson(j); b.tailAnchor = QPointF(j["tailX"].toDouble(), j["tailY"].toDouble());
    b.styleName = j["styleName"].toString(); b.styleLibraryId = j["styleLibraryId"].toString();
    b.styleCustomized = j["styleCustomized"].toBool(false);
    b.borderWidthOverride = j["borderWidthOverride"].toDouble(-1.0); b.cornerRadiusOverride = j["cornerRadiusOverride"].toDouble(-1.0);
    b.shapeOverride = j["shapeOverride"].toInt(-1); b.tailPositionOverride = j["tailPositionOverride"].toInt(-1);
    b.tailSizeOverride = j["tailSizeOverride"].toDouble(-1.0); b.dashedOverride = j["dashedOverride"].toBool(false);
    b.dashedOverrideSet = j["dashedOverrideSet"].toBool(false);
    b.fillColorOverride = j["fillColorOverride"].toString(); b.borderColorOverride = j["borderColorOverride"].toString();
    b.textStyleLibraryId = j["textStyleLibraryId"].toString(); b.textCustomized = j["textCustomized"].toBool(false);
    b.textFontFamilyOverride = j["textFontFamilyOverride"].toString(); b.textFontSizeOverride = j["textFontSizeOverride"].toInt(-1);
    b.textBoldOverride = j["textBoldOverride"].toBool(false); b.textBoldOverrideSet = j["textBoldOverrideSet"].toBool(false);
    b.textItalicOverride = j["textItalicOverride"].toBool(false); b.textItalicOverrideSet = j["textItalicOverrideSet"].toBool(false);
    b.textColorOverride = j["textColorOverride"].toString(); b.textLetterSpacingOverride = j["textLetterSpacingOverride"].toDouble(-999.0);
    b.rubyEnabled = j["rubyEnabled"].toBool(false); b.rubyText = j["rubyText"].toString();
    b.textOutlineWidth = j["textOutlineWidth"].toDouble(0.0); b.textOutlineColor = j["textOutlineColor"].toString();
    b.autoFitText = j["autoFitText"].toBool(false); b.verticalText = j["verticalText"].toBool(false);
    return b;
}

int deleteItemsByIdLists(ProjectDocument &doc, int pageIdx, int panelIdx,
                         const QStringList &sIds, const QStringList &oIds, const QStringList &bIds)
{
    if (pageIdx < 0 || pageIdx >= doc.pages.size()) return 0;
    PageNode &page = doc.pages[pageIdx];
    if (panelIdx < 0 || panelIdx >= page.panels.size()) return 0;
    PanelNode &panel = page.panels[panelIdx];
    int removed = 0;
    for (int i = panel.strokes.size() - 1; i >= 0; --i) {
        if (sIds.contains(panel.strokes[i].id)
            && !isLayerLockedForItem(page, panel.strokes[i].layerId, panel.strokes[i].layerName)) {
            panel.strokes.removeAt(i);
            ++removed;
        }
    }
    for (int i = panel.objects.size() - 1; i >= 0; --i) {
        if (oIds.contains(panel.objects[i].id)
            && !isLayerLockedForItem(page, panel.objects[i].layerId, panel.objects[i].layerName)) {
            panel.objects.removeAt(i);
            ++removed;
        }
    }
    for (int i = panel.balloons.size() - 1; i >= 0; --i) {
        if (bIds.contains(panel.balloons[i].id)
            && !isLayerLockedForItem(page, panel.balloons[i].layerId, QString())) {
            panel.balloons.removeAt(i);
            ++removed;
        }
    }
    return removed;
}

} // namespace

void StudioSession::beginSelection(SelectionMode mode, const QPointF &normalizedPoint)
{
    m_document.toolState.selectionState = SelectionState{};
    m_document.toolState.selectionState.active = true;
    m_document.toolState.selectionState.mode = mode;
    m_document.toolState.selectionState.normalizedPath.append(normalizedPoint);
    m_document.toolState.selectionState.normalizedRect = QRectF(normalizedPoint, QSizeF(0, 0));
}

void StudioSession::updateSelection(const QPointF &normalizedPoint)
{
    if (!m_document.toolState.selectionState.active) {
        return;
    }
    m_document.toolState.selectionState.normalizedPath.append(normalizedPoint);
    m_document.toolState.selectionState.normalizedRect = QPolygonF(m_document.toolState.selectionState.normalizedPath).boundingRect();
}

void StudioSession::endSelection()
{
    if (!m_document.toolState.selectionState.active) {
        return;
    }
    SelectionState sel = m_document.toolState.selectionState;
    sel.closed = true;
    sel.normalizedRect = QPolygonF(sel.normalizedPath).boundingRect();
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, sel, -1, -1, true,
                         targetPanel, sIds, oIds, bIds);
    sel.selectionPanelIndex = targetPanel;
    sel.selectedStrokeIds = sIds;
    sel.selectedObjectIds = oIds;
    sel.selectedBalloonIds = bIds;
    m_document.toolState.selectionState = sel;
    Q_EMIT selectionChanged();
}

void StudioSession::clearSelection()
{
    m_document.toolState.selectionState = SelectionState{};
    Q_EMIT selectionChanged();
}

bool StudioSession::hasSelection() const
{
    return m_document.toolState.selectionState.active && m_document.toolState.selectionState.closed;
}

SelectionState StudioSession::selectionState() const
{
    return m_document.toolState.selectionState;
}

void StudioSession::moveSelection(const QPointF &normalizedOffset)
{
    const SelectionState sel = m_document.toolState.selectionState;
    if (!hasSelection()) return;
    const qreal dx = normalizedOffset.x();
    const qreal dy = normalizedOffset.y();
    if (qAbs(dx) < 1e-9 && qAbs(dy) < 1e-9) return;

    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, sel, -1, -1, false,
                         targetPanel, sIds, oIds, bIds);
    if (sIds.isEmpty() && oIds.isEmpty() && bIds.isEmpty()) return;

    const int pageIdx = m_activePageIndex;
    mutateWithUndo([&](ProjectDocument &doc) {
        if (pageIdx < 0 || pageIdx >= doc.pages.size() || targetPanel < 0 || targetPanel >= doc.pages[pageIdx].panels.size()) return;
        PageNode &page = doc.pages[pageIdx];
        PanelNode &panel = page.panels[targetPanel];
        const qreal pw = qMax(1e-6, panel.normalizedRect.width());
        const qreal ph = qMax(1e-6, panel.normalizedRect.height());
        for (StrokeNode &st : panel.strokes) {
            if (sIds.contains(st.id) && !isLayerLockedForItem(page, st.layerId, st.layerName)) {
                for (StrokePoint &pt : st.points) {
                    pt.position.rx() += dx / pw;
                    pt.position.ry() += dy / ph;
                }
                st.normalizedRect.translate(dx / pw, dy / ph);
            }
        }
        for (SceneObjectNode &o : panel.objects) {
            if (oIds.contains(o.id) && !isLayerLockedForItem(page, o.layerId, o.layerName)) {
                o.normalizedRect.translate(dx, dy);
            }
        }
        for (SpeechBalloonNode &b : panel.balloons) {
            if (bIds.contains(b.id) && !isLayerLockedForItem(page, b.layerId, QString())) {
                b.normalizedRect.translate(dx, dy);
                b.tailAnchor += QPointF(dx, dy);
            }
        }
        SelectionState &tsel = doc.toolState.selectionState;
        tsel.normalizedRect.translate(dx, dy);
        for (int i = 0; i < tsel.normalizedPath.size(); ++i) {
            tsel.normalizedPath[i] += QPointF(dx, dy);
        }
    });
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::deleteSelectedRegion()
{
    if (!hasSelection()) return;
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, m_document.toolState.selectionState, -1, -1, false,
                         targetPanel, sIds, oIds, bIds);
    if (sIds.isEmpty() && oIds.isEmpty() && bIds.isEmpty()) return;
    const int pageIdx = m_activePageIndex;
    int removed = 0;
    const int undoBefore = static_cast<int>(m_undoStack.size());
    mutateWithUndo([&](ProjectDocument &doc) {
        removed = deleteItemsByIdLists(doc, pageIdx, targetPanel, sIds, oIds, bIds);
        doc.toolState.selectionState = SelectionState{};
    });
    if (removed == 0) {
        while (m_undoStack.size() > undoBefore) m_undoStack.removeLast();
        return;
    }
    m_activeObjectIndex = -1;
    m_activeBalloonIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

QJsonObject StudioSession::serializeSelectionForClipboard() const
{
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, m_document.toolState.selectionState,
                         m_activeObjectIndex, m_activeBalloonIndex, false,
                         targetPanel, sIds, oIds, bIds);
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()
        || targetPanel < 0 || targetPanel >= m_document.pages[m_activePageIndex].panels.size()) {
        return QJsonObject();
    }
    const PanelNode &panel = m_document.pages[m_activePageIndex].panels[targetPanel];
    QJsonArray stArr, obArr, baArr;
    for (const StrokeNode &st : panel.strokes) if (sIds.contains(st.id)) stArr.append(strokeClipToJson(st));
    for (const SceneObjectNode &o : panel.objects) if (oIds.contains(o.id)) obArr.append(objectClipToJson(o));
    for (const SpeechBalloonNode &b : panel.balloons) if (bIds.contains(b.id)) baArr.append(balloonClipToJson(b));
    if (stArr.isEmpty() && obArr.isEmpty() && baArr.isEmpty()) return QJsonObject();
    return QJsonObject{
        {"type", QStringLiteral("crow-studio-selection/1")},
        {"sourcePanelRect", clipRectToJson(panel.normalizedRect)},
        {"strokes", stArr},
        {"objects", obArr},
        {"balloons", baArr}
    };
}

int StudioSession::pasteFromClipboardJson(const QJsonObject &payload)
{
    if (payload["type"].toString() != QLatin1String("crow-studio-selection/1")) return 0;
    if (!activePanel() || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) return 0;

    QList<StrokeNode> strokes;
    QList<SceneObjectNode> objects;
    QList<SpeechBalloonNode> balloons;
    for (const QJsonValue &v : payload["strokes"].toArray()) strokes.append(strokeClipFromJson(v.toObject()));
    for (const QJsonValue &v : payload["objects"].toArray()) objects.append(objectClipFromJson(v.toObject()));
    for (const QJsonValue &v : payload["balloons"].toArray()) balloons.append(balloonClipFromJson(v.toObject()));
    if (strokes.isEmpty() && objects.isEmpty() && balloons.isEmpty()) return 0;

    const int pageIdx = m_activePageIndex;
    const int panelIdx = m_activePanelIndex;
    SelectionState pastedSel;
    pastedSel.active = true;
    pastedSel.closed = true;
    pastedSel.mode = SelectionMode::Rect;
    pastedSel.selectionPanelIndex = panelIdx;
    bool bboxInit = false;
    QRectF unionRect;

    auto newUuid = []() { return QUuid::createUuid().toString(QUuid::WithoutBraces); };

    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &page = doc.pages[pageIdx];
        PanelNode &panel = page.panels[panelIdx];
        auto layerIdForName = [&](const QString &lname) -> QString {
            for (const LayerNode &l : page.layers) {
                if (l.name.compare(lname, Qt::CaseInsensitive) == 0) return l.id;
            }
            return QString();
        };

        for (StrokeNode st : strokes) {
            for (StrokePoint &pt : st.points) pt.position += QPointF(0.035, 0.035);
            st.id = newUuid();
            st.layerId = layerIdForName(st.layerName);
            st.coordSpace = QStringLiteral("panelNorm");
            st.normalizedRect = StrokeGeometry::localBBoxFromPoints(st.points, 0.01, 0.01);
            panel.strokes.append(st);
            pastedSel.selectedStrokeIds.append(st.id);
            const QRectF pnRect = StrokeGeometry::panelBBoxToPageNorm(st.normalizedRect, panel.normalizedRect);
            unionRect = bboxInit ? unionRect.united(pnRect) : pnRect;
            bboxInit = true;
        }
        for (SceneObjectNode o : objects) {
            o.id = newUuid();
            o.layerId = layerIdForName(o.layerName);
            o.normalizedRect.translate(0.035, 0.035);
            panel.objects.append(o);
            pastedSel.selectedObjectIds.append(o.id);
            unionRect = bboxInit ? unionRect.united(o.normalizedRect) : o.normalizedRect;
            bboxInit = true;
        }
        for (SpeechBalloonNode b : balloons) {
            b.id = newUuid();
            b.layerId = layerIdForName(b.layerId.isEmpty() ? QStringLiteral("Dialogue") : b.layerId);
            b.normalizedRect.translate(0.03, 0.03);
            b.tailAnchor += QPointF(0.03, 0.03);
            panel.balloons.append(b);
            pastedSel.selectedBalloonIds.append(b.id);
            unionRect = bboxInit ? unionRect.united(b.normalizedRect) : b.normalizedRect;
            bboxInit = true;
        }
        pastedSel.normalizedRect = unionRect.normalized();
        pastedSel.normalizedPath = {unionRect.topLeft(), unionRect.bottomRight()};
        doc.toolState.selectionState = pastedSel;
        doc.history.append(QStringLiteral("Pasted %1 clipboard item(s)").arg(strokes.size() + objects.size() + balloons.size()));
    });

    m_activeObjectIndex = -1;
    m_activeBalloonIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return static_cast<int>(strokes.size() + objects.size() + balloons.size());
}

bool StudioSession::copySelectionToClipboard(QString *errorOut) const
{
    const QJsonObject payload = serializeSelectionForClipboard();
    if (payload.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Nothing selected to copy.");
        return false;
    }
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        if (errorOut) *errorOut = QStringLiteral("Clipboard requires a QGuiApplication instance.");
        return false;
    }
    auto *mime = new QMimeData();
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    mime->setData(QStringLiteral("application/x-crow-studio-selection"), bytes);

    /* Also attach a rendered PNG preview so pasting into external apps yields the visual selection. */
    PageNode previewPage;
    PanelNode previewPanel;
    previewPanel.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
    previewPanel.strokes.clear();
    for (const QJsonValue &v : payload["strokes"].toArray()) previewPanel.strokes.append(strokeClipFromJson(v.toObject()));
    for (const QJsonValue &v : payload["objects"].toArray()) previewPanel.objects.append(objectClipFromJson(v.toObject()));
    for (const QJsonValue &v : payload["balloons"].toArray()) previewPanel.balloons.append(balloonClipFromJson(v.toObject()));
    previewPage.panels = {previewPanel};
    QImage preview(512, 512, QImage::Format_ARGB32);
    preview.fill(Qt::white);
    PageRenderOptions ro;
    ro.burnText = false;
    {
        QPainter p(&preview);
        if (previewPage.panels[0].balloons.isEmpty() || !qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
            ro.burnText = false;
        }
        ro.layerMask = PageLayerManualArt;
        PageRenderer::renderPage(p, previewPage, QRectF(0, 0, 512, 512), ro);
    }
    if (!preview.isNull()) {
        mime->setImageData(preview);
    }
    QGuiApplication::clipboard()->setMimeData(mime);
    return true;
}

bool StudioSession::cutSelectionToClipboard(QString *errorOut)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) return false;
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, m_document.toolState.selectionState,
                         m_activeObjectIndex, m_activeBalloonIndex, false,
                         targetPanel, sIds, oIds, bIds);
    if (sIds.isEmpty() && oIds.isEmpty() && bIds.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Nothing selected to cut.");
        return false;
    }
    if (!copySelectionToClipboard(errorOut)) {
        return false;
    }
    const int pageIdx = m_activePageIndex;
    int removed = 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        removed = deleteItemsByIdLists(doc, pageIdx, targetPanel, sIds, oIds, bIds);
        doc.toolState.selectionState = SelectionState{};
    });
    m_activeObjectIndex = -1;
    m_activeBalloonIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return removed > 0;
}

bool StudioSession::adjustStrokeWidth(int panelIndex, int strokeIndex, qreal newWidthMm)
{
    const PageNode *pg = activePage();
    if (!pg || panelIndex < 0 || panelIndex >= pg->panels.size()) return false;
    const PanelNode &pn = pg->panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= pn.strokes.size()) return false;
    if (isLayerLockedForItem(*pg, pn.strokes[strokeIndex].layerId, pn.strokes[strokeIndex].layerName)) return false;
    const qreal clampedMm = qBound(0.05, newWidthMm, 25.0);
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        StrokeNode &st = pgRef.panels[panelIndex].strokes[strokeIndex];
        st.widthMm = clampedMm;
        st.baseWidth = qMax(0.5, clampedMm * 5.0);
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::moveStrokeControlPoint(int panelIndex, int strokeIndex, int pointIndex, const QPointF &newPanelNormPos, qreal newPressure)
{
    const PageNode *pg = activePage();
    if (!pg || panelIndex < 0 || panelIndex >= pg->panels.size()) return false;
    const PanelNode &pn = pg->panels[panelIndex];
    if (strokeIndex < 0 || strokeIndex >= pn.strokes.size()) return false;
    if (pointIndex < 0 || pointIndex >= pn.strokes[strokeIndex].points.size()) return false;
    if (isLayerLockedForItem(*pg, pn.strokes[strokeIndex].layerId, pn.strokes[strokeIndex].layerName)) return false;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        StrokeNode &st = pgRef.panels[panelIndex].strokes[strokeIndex];
        st.points[pointIndex].position = newPanelNormPos;
        if (newPressure >= 0.0) {
            st.points[pointIndex].pressure = qBound(0.05, newPressure, 1.0);
        }
        st.normalizedRect = StrokeGeometry::localBBoxFromPoints(st.points, 0.005, 0.005);
    });
    Q_EMIT documentChanged();
    return true;
}

int StudioSession::duplicateSelection(const QPointF &offset)
{
    const QJsonObject payload = serializeSelectionForClipboard();
    if (payload.isEmpty()) return 0;
    beginUndoGesture();
    const int n = pasteFromClipboardJson(payload);
    if (n > 0 && (qAbs(offset.x()) > 1e-6 || qAbs(offset.y()) > 1e-6)) {
        moveSelection(offset);
    }
    endUndoGesture();
    return n;
}

bool StudioSession::magicWandSelectAt(const QImage &renderedPage, const QPointF &pageNormPoint, qreal tolerance)
{
    if (renderedPage.isNull() || renderedPage.width() < 4 || renderedPage.height() < 4) return false;
    const QImage img = (renderedPage.format() == QImage::Format_ARGB32)
        ? renderedPage : renderedPage.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width();
    const int h = img.height();
    const int sx = qBound(0, qRound(pageNormPoint.x() * (w - 1)), w - 1);
    const int sy = qBound(0, qRound(pageNormPoint.y() * (h - 1)), h - 1);
    const QRgb seed = img.pixel(sx, sy);
    const int sr = qRed(seed), sg = qGreen(seed), sb = qBlue(seed);
    const int tol255 = qBound(1, qRound(qBound(0.01, tolerance, 1.0) * 255.0), 255);

    QImage mask(w, h, QImage::Format_Grayscale8);
    mask.fill(0);
    QVector<uchar> visited(static_cast<qsizetype>(w) * h, 0);
    QQueue<QPoint> q;
    q.enqueue(QPoint(sx, sy));
    visited[sy * w + sx] = 1;

    int minX = sx, maxX = sx, minY = sy, maxY = sy;
    int filledCount = 0;
    const int dx4[4] = {-1, 1, 0, 0};
    const int dy4[4] = {0, 0, -1, 1};
    while (!q.isEmpty()) {
        const QPoint p = q.dequeue();
        mask.scanLine(p.y())[p.x()] = 255;
        ++filledCount;
        minX = qMin(minX, p.x()); maxX = qMax(maxX, p.x());
        minY = qMin(minY, p.y()); maxY = qMax(maxY, p.y());
        for (int k = 0; k < 4; ++k) {
            const int nx = p.x() + dx4[k];
            const int ny = p.y() + dy4[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const int idx = ny * w + nx;
            if (visited[idx]) continue;
            const QRgb c = img.pixel(nx, ny);
            if (qAbs(qRed(c) - sr) <= tol255 && qAbs(qGreen(c) - sg) <= tol255 && qAbs(qBlue(c) - sb) <= tol255) {
                visited[idx] = 1;
                q.enqueue(QPoint(nx, ny));
            }
        }
    }
    if (filledCount <= 0) return false;

    const QRectF normRect(
        static_cast<qreal>(minX) / w,
        static_cast<qreal>(minY) / h,
        qMax(1.0 / w, static_cast<qreal>(maxX - minX + 1) / w),
        qMax(1.0 / h, static_cast<qreal>(maxY - minY + 1) / h));
    SelectionState sel;
    sel.active = true;
    sel.closed = true;
    sel.mode = SelectionMode::MagicWand;
    sel.normalizedRect = normRect;
    sel.normalizedPath = {normRect.topLeft(), normRect.topRight(), normRect.bottomRight(), normRect.bottomLeft()};
    sel.pixelMask = mask;
    int targetPanel = -1;
    QStringList sIds, oIds, bIds;
    collectTargetItemIds(m_document, m_activePageIndex, m_activePanelIndex, sel, -1, -1, true,
                         targetPanel, sIds, oIds, bIds);
    sel.selectionPanelIndex = targetPanel;
    sel.selectedStrokeIds = sIds;
    sel.selectedObjectIds = oIds;
    sel.selectedBalloonIds = bIds;
    m_document.toolState.selectionState = sel;
    Q_EMIT selectionChanged();
    return true;
}

bool StudioSession::applyFreeTransformToSelection(qreal scaleX, qreal scaleY, qreal rotationDeg, const QPointF &translateNorm)
{
    if (!hasSelection() || !activePage()) return false;
    const SelectionState sel = m_document.toolState.selectionState;
    const QPointF pivot = sel.normalizedRect.center();
    QTransform xf;
    xf.translate(pivot.x() + translateNorm.x(), pivot.y() + translateNorm.y());
    xf.rotate(rotationDeg);
    xf.scale(qBound(0.05, scaleX, 20.0), qBound(0.05, scaleY, 20.0));
    xf.translate(-pivot.x(), -pivot.y());

    int touched = 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &pg = doc.pages[m_activePageIndex];
        for (PanelNode &pn : pg.panels) {
            const QRectF pr = pn.normalizedRect;
            const qreal pw = qMax(1e-6, pr.width());
            const qreal ph = qMax(1e-6, pr.height());
            for (StrokeNode &st : pn.strokes) {
                if (!sel.selectedStrokeIds.contains(st.id)) continue;
                if (isLayerLockedForItem(pg, st.layerId, st.layerName)) continue;
                const bool panelLocal = (st.coordSpace == QLatin1String("panelNorm"));
                for (StrokePoint &pt : st.points) {
                    const QPointF pagePt = panelLocal
                        ? QPointF(pr.left() + pt.position.x() * pw, pr.top() + pt.position.y() * ph)
                        : pt.position;
                    const QPointF xPt = xf.map(pagePt);
                    pt.position = panelLocal
                        ? QPointF((xPt.x() - pr.left()) / pw, (xPt.y() - pr.top()) / ph)
                        : xPt;
                }
                st.normalizedRect = StrokeGeometry::localBBoxFromPoints(st.points, 0.005, 0.005);
                ++touched;
            }
            for (SceneObjectNode &o : pn.objects) {
                if (!sel.selectedObjectIds.contains(o.id)) continue;
                if (isLayerLockedForItem(pg, o.layerId, o.layerName)) continue;
                const QPointF nc = xf.map(o.normalizedRect.center());
                const qreal nw = o.normalizedRect.width() * qAbs(scaleX);
                const qreal nh = o.normalizedRect.height() * qAbs(scaleY);
                o.normalizedRect = QRectF(nc.x() - nw * 0.5, nc.y() - nh * 0.5, nw, nh);
                o.rotation += rotationDeg;
                ++touched;
            }
            for (SpeechBalloonNode &b : pn.balloons) {
                if (!sel.selectedBalloonIds.contains(b.id)) continue;
                if (isLayerLockedForItem(pg, b.layerId, QStringLiteral("Dialogue"))) continue;
                const QPointF nc = xf.map(b.normalizedRect.center());
                const qreal nw = b.normalizedRect.width() * qAbs(scaleX);
                const qreal nh = b.normalizedRect.height() * qAbs(scaleY);
                b.normalizedRect = QRectF(nc.x() - nw * 0.5, nc.y() - nh * 0.5, nw, nh);
                b.tailAnchor = xf.map(b.tailAnchor);
                ++touched;
            }
        }
        for (QPointF &p : doc.toolState.selectionState.normalizedPath) {
            p = xf.map(p);
        }
        doc.toolState.selectionState.normalizedRect = QPolygonF(doc.toolState.selectionState.normalizedPath).boundingRect();
    });
    if (touched > 0) {
        Q_EMIT selectionChanged();
        Q_EMIT documentChanged();
    }
    return touched > 0;
}

int StudioSession::pasteFromClipboard()
{
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance())) return 0;
    const QMimeData *md = QGuiApplication::clipboard()->mimeData();
    if (!md || !md->hasFormat(QStringLiteral("application/x-crow-studio-selection"))) return 0;
    const QJsonDocument doc = QJsonDocument::fromJson(md->data(QStringLiteral("application/x-crow-studio-selection")));
    if (!doc.isObject()) return 0;
    return pasteFromClipboardJson(doc.object());
}

bool StudioSession::convertActivePanelToPolygon()
{
    const PageNode *pgCheck = activePage();
    if (!pgCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pgCheck->panels.size()) {
        return false;
    }
    if (pgCheck->panels[m_activePanelIndex].polygonCorners.size() >= 3) {
        return true;
    }
    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        PanelNode &panel = pg.panels[m_activePanelIndex];
        const QRectF r = panel.normalizedRect.normalized();
        panel.polygonCorners = {
            QPointF(r.left(), r.top()),
            QPointF(r.right(), r.top()),
            QPointF(r.right(), r.bottom()),
            QPointF(r.left(), r.bottom())
        };
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::moveActivePanelPolygonCorner(int cornerIndex, const QPointF &normalizedPos)
{
    const PageNode *pgCheck = activePage();
    if (!pgCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pgCheck->panels.size()) {
        return false;
    }
    const PanelNode &panelCheck = pgCheck->panels[m_activePanelIndex];
    if (cornerIndex < 0 || cornerIndex >= panelCheck.polygonCorners.size()) {
        return false;
    }
    const QPointF clamped(
        std::clamp(normalizedPos.x(), -0.08, 1.08),
        std::clamp(normalizedPos.y(), -0.08, 1.08));
    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        PanelNode &panel = pg.panels[m_activePanelIndex];
        panel.polygonCorners[cornerIndex] = clamped;
        panel.normalizedRect = QPolygonF(panel.polygonCorners).boundingRect();
    });
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::setActivePanelBorderless(bool borderless)
{
    const PageNode *pgCheck = activePage();
    if (!pgCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pgCheck->panels.size()) {
        return;
    }
    if (pgCheck->panels[m_activePanelIndex].borderless == borderless) {
        return;
    }
    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        pg.panels[m_activePanelIndex].borderless = borderless;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActivePanelBorderWidthScale(qreal scale)
{
    const PageNode *pgCheck = activePage();
    if (!pgCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pgCheck->panels.size()) {
        return;
    }
    const qreal clamped = std::clamp(scale, 0.25, 4.0);
    if (std::abs(pgCheck->panels[m_activePanelIndex].borderWidthScale - clamped) < 1.0e-6) {
        return;
    }
    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        pg.panels[m_activePanelIndex].borderWidthScale = clamped;
    });
    Q_EMIT documentChanged();
}

void StudioSession::toggleActivePanelFullBleed()
{
    const PageNode *pgCheck = activePage();
    if (!pgCheck || m_activePanelIndex < 0 || m_activePanelIndex >= pgCheck->panels.size()) {
        return;
    }
    const PanelNode &p = pgCheck->panels[m_activePanelIndex];
    const bool alreadyFullBleed = p.borderless
        && std::abs(p.normalizedRect.left()) < 1.0e-4
        && std::abs(p.normalizedRect.top()) < 1.0e-4
        && std::abs(p.normalizedRect.width() - 1.0) < 1.0e-4
        && std::abs(p.normalizedRect.height() - 1.0) < 1.0e-4;
    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        PanelNode &panel = pg.panels[m_activePanelIndex];
        panel.polygonCorners.clear();
        if (!alreadyFullBleed) {
            panel.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
            panel.borderless = true;
        } else {
            panel.normalizedRect = QRectF(0.06, 0.06, 0.88, 0.88);
            panel.borderless = false;
        }
    });
    Q_EMIT documentChanged();
}

int StudioSession::applyChapterScriptEdits(const QList<ScriptBalloonEdit> &edits)
{
    if (edits.isEmpty()) {
        return 0;
    }
    int changedCount = 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        for (const ScriptBalloonEdit &edit : edits) {
            SpeechBalloonNode *target = nullptr;
            if (edit.pageIndex >= 0 && edit.pageIndex < doc.pages.size()) {
                PageNode &pg = doc.pages[edit.pageIndex];
                if (edit.panelIndex >= 0 && edit.panelIndex < pg.panels.size()) {
                    PanelNode &pn = pg.panels[edit.panelIndex];
                    if (edit.balloonIndex >= 0 && edit.balloonIndex < pn.balloons.size()) {
                        SpeechBalloonNode &cand = pn.balloons[edit.balloonIndex];
                        if (edit.balloonId.isEmpty() || cand.id == edit.balloonId) {
                            target = &cand;
                        }
                    }
                }
            }
            if (!target && !edit.balloonId.isEmpty()) {
                for (PageNode &pg : doc.pages) {
                    for (PanelNode &pn : pg.panels) {
                        for (SpeechBalloonNode &b : pn.balloons) {
                            if (b.id == edit.balloonId) {
                                target = &b;
                                break;
                            }
                        }
                        if (target) break;
                    }
                    if (target) break;
                }
            }
            if (!target) continue;
            bool modified = false;
            if (target->text != edit.text && !((edit.updateStyle || edit.updateVertical) && edit.text.isEmpty())) {
                target->text = edit.text;
                modified = true;
            }
            if (edit.updateStyle && target->styleName != edit.styleName) {
                target->styleName = edit.styleName;
                modified = true;
            }
            if (edit.updateVertical && target->verticalText != edit.verticalText) {
                target->verticalText = edit.verticalText;
                modified = true;
            }
            if (modified) {
                ++changedCount;
            }
        }
        if (changedCount > 0) {
            doc.history.append(QStringLiteral("Edited %1 balloon(s) via Chapter Script Editor").arg(changedCount));
        }
    });
    if (changedCount > 0) {
        Q_EMIT documentChanged();
    }
    return changedCount;
}
