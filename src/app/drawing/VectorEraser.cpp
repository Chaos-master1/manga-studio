#include "VectorEraser.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <clipper2/clipper.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{

constexpr double kClipperScale = 100000.0;

Clipper2Lib::Point64 toClipPt(const QPointF &p)
{
    return Clipper2Lib::Point64(
        static_cast<int64_t>(std::llround(p.x() * kClipperScale)),
        static_cast<int64_t>(std::llround(p.y() * kClipperScale)));
}

double cross2(const QPointF &a, const QPointF &b)
{
    return a.x() * b.y() - a.y() * b.x();
}

double dist2D(const QPointF &a, const QPointF &b)
{
    const double dx = b.x() - a.x();
    const double dy = b.y() - a.y();
    return std::hypot(dx, dy);
}

QRectF strokeBounds(const StrokeNode &s)
{
    if (s.points.isEmpty()) {
        return s.normalizedRect;
    }
    qreal minX = s.points[0].position.x();
    qreal maxX = minX;
    qreal minY = s.points[0].position.y();
    qreal maxY = minY;
    for (int i = 1; i < s.points.size(); ++i) {
        const QPointF &p = s.points[i].position;
        minX = std::min(minX, p.x());
        maxX = std::max(maxX, p.x());
        minY = std::min(minY, p.y());
        maxY = std::max(maxY, p.y());
    }
    const qreal pad = 0.005;
    return QRectF(minX - pad, minY - pad, (maxX - minX) + pad * 2.0, (maxY - minY) + pad * 2.0);
}

bool pointInClipperPolys(const QPointF &p, const Clipper2Lib::Paths64 &polys)
{
    const Clipper2Lib::Point64 cp = toClipPt(p);
    for (const Clipper2Lib::Path64 &poly : polys) {
        if (poly.size() < 3) {
            continue;
        }
        if (Clipper2Lib::PointInPolygon(cp, poly) != Clipper2Lib::PointInPolygonResult::IsOutside) {
            return true;
        }
    }
    return false;
}

bool segmentIntersectsSegment(
    const QPointF &a0,
    const QPointF &a1,
    const QPointF &b0,
    const QPointF &b1,
    double &outT,
    double &outS)
{
    const QPointF da = a1 - a0;
    const QPointF db = b1 - b0;
    const double denom = cross2(da, db);
    if (std::abs(denom) < 1e-11) {
        return false;
    }
    const QPointF diff = b0 - a0;
    const double t = cross2(diff, db) / denom;
    const double s = cross2(diff, da) / denom;
    if (t >= -1e-4 && t <= 1.0 + 1e-4 && s >= -1e-4 && s <= 1.0 + 1e-4) {
        outT = std::clamp(t, 0.0, 1.0);
        outS = std::clamp(s, 0.0, 1.0);
        return true;
    }
    return false;
}

bool segmentHitsPolys(
    const QPointF &a,
    const QPointF &b,
    const Clipper2Lib::Paths64 &polys)
{
    constexpr int kSamples = 6;
    for (int k = 0; k <= kSamples; ++k) {
        const double u = static_cast<double>(k) / static_cast<double>(kSamples);
        const QPointF q(a.x() + (b.x() - a.x()) * u, a.y() + (b.y() - a.y()) * u);
        if (pointInClipperPolys(q, polys)) {
            return true;
        }
    }
    for (const Clipper2Lib::Path64 &poly : polys) {
        if (poly.size() < 3) {
            continue;
        }
        for (size_t i = 0; i < poly.size(); ++i) {
            const Clipper2Lib::Point64 &cp0 = poly[i];
            const Clipper2Lib::Point64 &cp1 = poly[(i + 1) % poly.size()];
            const QPointF p0(static_cast<double>(cp0.x) / kClipperScale, static_cast<double>(cp0.y) / kClipperScale);
            const QPointF p1(static_cast<double>(cp1.x) / kClipperScale, static_cast<double>(cp1.y) / kClipperScale);
            double t = 0.0;
            double s = 0.0;
            if (segmentIntersectsSegment(a, b, p0, p1, t, s)) {
                return true;
            }
        }
    }
    return false;
}

bool polylineHitsPolys(const QList<StrokePoint> &pts, const Clipper2Lib::Paths64 &polys)
{
    if (pts.isEmpty()) {
        return false;
    }
    if (pts.size() == 1) {
        return pointInClipperPolys(pts[0].position, polys);
    }
    for (int i = 0; i + 1 < pts.size(); ++i) {
        if (segmentHitsPolys(pts[i].position, pts[i + 1].position, polys)) {
            return true;
        }
    }
    return false;
}

StrokePoint sampleAtArcLength(
    const QList<StrokePoint> &pts,
    const std::vector<double> &cumLen,
    double arcU)
{
    if (pts.isEmpty()) {
        return {};
    }
    if (arcU <= cumLen.front()) {
        return pts.front();
    }
    if (arcU >= cumLen.back()) {
        return pts.back();
    }
    auto it = std::upper_bound(cumLen.begin(), cumLen.end(), arcU);
    size_t idx1 = static_cast<size_t>(std::distance(cumLen.begin(), it));
    idx1 = std::clamp<size_t>(idx1, 1, static_cast<size_t>(pts.size() - 1));
    const size_t idx0 = idx1 - 1;
    const double segLen = std::max(1e-12, cumLen[idx1] - cumLen[idx0]);
    const double alpha = std::clamp((arcU - cumLen[idx0]) / segLen, 0.0, 1.0);
    const QPointF &p0 = pts[static_cast<int>(idx0)].position;
    const QPointF &p1 = pts[static_cast<int>(idx1)].position;
    const qreal pr0 = pts[static_cast<int>(idx0)].pressure;
    const qreal pr1 = pts[static_cast<int>(idx1)].pressure;
    return StrokePoint(
        QPointF(p0.x() + (p1.x() - p0.x()) * alpha, p0.y() + (p1.y() - p0.y()) * alpha),
        pr0 + (pr1 - pr0) * alpha);
}

QList<StrokePoint> extractSlice(
    const QList<StrokePoint> &pts,
    const std::vector<double> &cumLen,
    double uStart,
    double uEnd)
{
    QList<StrokePoint> out;
    out.append(sampleAtArcLength(pts, cumLen, uStart));
    for (int i = 1; i + 1 < pts.size(); ++i) {
        const double u = cumLen[static_cast<size_t>(i)];
        if (u > uStart + 1e-6 && u < uEnd - 1e-6) {
            out.append(pts[i]);
        }
    }
    out.append(sampleAtArcLength(pts, cumLen, uEnd));
    return out;
}

} // namespace

VectorEraseResult VectorEraser::eraseAtIntersection(
    QList<StrokeNode> &strokes,
    const StrokeNode &eraserStroke,
    qreal hitRadius)
{
    VectorEraseResult result;
    if (strokes.isEmpty() || eraserStroke.points.isEmpty()) {
        return result;
    }

    Clipper2Lib::Path64 eraserPath;
    for (const StrokePoint &pt : eraserStroke.points) {
        eraserPath.push_back(toClipPt(pt.position));
    }
    if (eraserPath.size() == 1) {
        const Clipper2Lib::Point64 p0 = eraserPath[0];
        eraserPath.push_back(Clipper2Lib::Point64(p0.x + 2, p0.y + 2));
    }

    const qreal effectiveRadius = std::clamp(hitRadius, 0.002, 0.10);
    Clipper2Lib::Paths64 openPaths;
    openPaths.push_back(std::move(eraserPath));
    const Clipper2Lib::Paths64 eraserPolys = Clipper2Lib::InflatePaths(
        openPaths,
        effectiveRadius * kClipperScale,
        Clipper2Lib::JoinType::Round,
        Clipper2Lib::EndType::Round);
    if (eraserPolys.empty()) {
        return result;
    }
    QList<QVector<QPointF>> eraserBoundaryVerts;
    for (const Clipper2Lib::Path64 &poly : eraserPolys) {
        QVector<QPointF> vs;
        for (const Clipper2Lib::Point64 &p64 : poly) {
            vs.append(QPointF(static_cast<double>(p64.x) / kClipperScale,
                              static_cast<double>(p64.y) / kClipperScale));
        }
        if (vs.size() >= 3) {
            eraserBoundaryVerts.append(vs);
        }
    }


    std::vector<QRectF> allBounds(static_cast<size_t>(strokes.size()));
    for (int i = 0; i < strokes.size(); ++i) {
        allBounds[static_cast<size_t>(i)] = strokeBounds(strokes[i]);
    }

    QList<StrokeNode> updated;
    updated.reserve(strokes.size() + 4);

    for (int idx = 0; idx < strokes.size(); ++idx) {
        const StrokeNode &s = strokes[idx];
        if (s.tool == QLatin1String("Eraser") || s.tool == QLatin1String("Fill") || s.tool == QLatin1String("Gradient") || s.points.isEmpty()) {
            updated.append(s);
            continue;
        }
        if (!polylineHitsPolys(s.points, eraserPolys)) {
            updated.append(s);
            continue;
        }
        if (s.points.size() < 2) {
            ++result.strokesRemoved;
            continue;
        }

        const int nPts = s.points.size();
        std::vector<double> cumLen(static_cast<size_t>(nPts), 0.0);
        for (int i = 1; i < nPts; ++i) {
            cumLen[static_cast<size_t>(i)] =
                cumLen[static_cast<size_t>(i - 1)] + dist2D(s.points[i - 1].position, s.points[i].position);
        }
        const double totalLen = cumLen.back();
        if (totalLen < 1e-6) {
            ++result.strokesRemoved;
            continue;
        }

        std::vector<double> cutParams;
        cutParams.push_back(0.0);
        cutParams.push_back(totalLen);

        const QRectF &sb = allBounds[static_cast<size_t>(idx)];
        for (int otherIdx = 0; otherIdx < strokes.size(); ++otherIdx) {
            if (otherIdx == idx) {
                continue;
            }
            const StrokeNode &other = strokes[otherIdx];
            if (other.tool == QLatin1String("Eraser") || other.tool == QLatin1String("Fill") || other.tool == QLatin1String("Gradient") || other.points.size() < 2) {
                continue;
            }
            if (!sb.adjusted(-1e-3, -1e-3, 1e-3, 1e-3).intersects(allBounds[static_cast<size_t>(otherIdx)])) {
                continue;
            }
            for (int a = 0; a + 1 < nPts; ++a) {
                const QPointF &a0 = s.points[a].position;
                const QPointF &a1 = s.points[a + 1].position;
                const double segLen = cumLen[static_cast<size_t>(a + 1)] - cumLen[static_cast<size_t>(a)];
                for (int b = 0; b + 1 < other.points.size(); ++b) {
                    double t = 0.0;
                    double sParam = 0.0;
                    if (segmentIntersectsSegment(a0, a1, other.points[b].position, other.points[b + 1].position, t, sParam)) {
                        const double cutU = cumLen[static_cast<size_t>(a)] + t * segLen;
                        cutParams.push_back(std::clamp(cutU, 0.0, totalLen));
                    }
                }
            }
        }

        /* On isolated uncrossed strokes (no intersection brackets in cutParams yet), cut at
         * eraser boundary crossings so erasing a middle span leaves the outside pieces instead
         * of deleting the entire line. On crossed lines, keep trim-to-intersection semantics. */
        const bool isolatedStroke = (cutParams.size() <= 2);
        if (isolatedStroke) {
        for (int a = 0; a + 1 < nPts; ++a) {
            const QPointF &sa0 = s.points[a].position;
            const QPointF &sa1 = s.points[a + 1].position;
            const double segLenA = cumLen[static_cast<size_t>(a + 1)] - cumLen[static_cast<size_t>(a)];
            for (const QVector<QPointF> &verts : eraserBoundaryVerts) {
                const int vn = static_cast<int>(verts.size());
                for (int e = 0; e < vn; ++e) {
                    double t = 0.0, sp = 0.0;
                    if (segmentIntersectsSegment(sa0, sa1, verts[e], verts[(e + 1) % vn], t, sp)) {
                        cutParams.push_back(std::clamp(
                            cumLen[static_cast<size_t>(a)] + t * segLenA, 0.0, totalLen));
                    }
                }
            }
        }
        }

        std::sort(cutParams.begin(), cutParams.end());
        std::vector<double> uniqueCuts;
        uniqueCuts.reserve(cutParams.size());
        for (double c : cutParams) {
            if (uniqueCuts.empty() || (c - uniqueCuts.back()) > 1e-4) {
                uniqueCuts.push_back(c);
            }
        }
        if (uniqueCuts.size() >= 2 && (totalLen - uniqueCuts.back()) <= 1e-4) {
            uniqueCuts.back() = totalLen;
        } else if (uniqueCuts.back() < totalLen) {
            uniqueCuts.push_back(totalLen);
        }

        QList<StrokeNode> keptSlices;
        for (size_t k = 0; k + 1 < uniqueCuts.size(); ++k) {
            const double u0 = uniqueCuts[k];
            const double u1 = uniqueCuts[k + 1];
            if (u1 - u0 <= 1e-4) {
                continue;
            }
            QList<StrokePoint> slicePts = extractSlice(s.points, cumLen, u0, u1);
            bool keepSlice = false;
            if (isolatedStroke) {
                const StrokePoint midPt = sampleAtArcLength(s.points, cumLen, 0.5 * (u0 + u1));
                keepSlice = !pointInClipperPolys(midPt.position, eraserPolys);
            } else {
                keepSlice = !polylineHitsPolys(slicePts, eraserPolys);
            }
            if (keepSlice) {
                StrokeNode piece = s;
                piece.points = std::move(slicePts);
                piece.normalizedRect = strokeBounds(piece);
                keptSlices.append(std::move(piece));
            }
        }

        if (keptSlices.isEmpty()) {
            ++result.strokesRemoved;
        } else if (keptSlices.size() == 1) {
            ++result.strokesTrimmed;
            updated.append(std::move(keptSlices[0]));
        } else {
            ++result.strokesSplit;
            for (int k = 0; k < keptSlices.size(); ++k) {
                keptSlices[k].id = QStringLiteral("%1_s%2").arg(s.id).arg(k);
                updated.append(std::move(keptSlices[k]));
            }
        }
    }

    if (result.modified()) {
        strokes = std::move(updated);
    }
    return result;
}
