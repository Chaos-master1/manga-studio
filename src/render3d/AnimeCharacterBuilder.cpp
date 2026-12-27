#include "AnimeCharacterBuilder.h"
#include "MeshRaytracerBvh.h"
#include "MeshSculptKernel.h"
#include "meshoptimizer.h"

#include <QCryptographicHash>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QUrl>
#include <QUrlQuery>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>

namespace Render3D
{
namespace
{

constexpr float kPi = 3.14159265358979323846f;
constexpr int kExprCount = 18;

const char *kExprNames[kExprCount] = {
    "neutral",
    "joy",
    "angry",
    "sorrow",
    "fun",
    "surprised",
    "blink",
    "blinkLeft",
    "blinkRight",
    "smirk",
    "gritTeeth",
    "shock",
    "disbelief",
    "determined",
    "aa",
    "ih",
    "ou",
    "oh"
};

float clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}

float lerpf(float a, float b, float t)
{
    return a + (b - a) * t;
}

QColor blendColor(const QColor &a, const QColor &b, const QColor &c, float wa, float wb, float wc)
{
    const float r = static_cast<float>(a.red()) * wa + static_cast<float>(b.red()) * wb + static_cast<float>(c.red()) * wc;
    const float g = static_cast<float>(a.green()) * wa + static_cast<float>(b.green()) * wb + static_cast<float>(c.green()) * wc;
    const float bl = static_cast<float>(a.blue()) * wa + static_cast<float>(b.blue()) * wb + static_cast<float>(c.blue()) * wc;
    return QColor(std::clamp(qRound(r), 0, 255), std::clamp(qRound(g), 0, 255), std::clamp(qRound(bl), 0, 255));
}

void setMatColors(VrmMaterial &mat, const QColor &base, float shadeDarken = 0.72f, float shadeCoolShift = 0.06f)
{
    const float r = static_cast<float>(base.redF());
    const float g = static_cast<float>(base.greenF());
    const float b = static_cast<float>(base.blueF());
    mat.baseColor[0] = r;
    mat.baseColor[1] = g;
    mat.baseColor[2] = b;
    mat.baseColor[3] = 1.0f;
    mat.shadeColor[0] = std::clamp(r * shadeDarken - shadeCoolShift * 0.35f, 0.03f, 1.0f);
    mat.shadeColor[1] = std::clamp(g * shadeDarken - shadeCoolShift * 0.25f, 0.03f, 1.0f);
    mat.shadeColor[2] = std::clamp(b * shadeDarken + shadeCoolShift * 0.45f, 0.03f, 1.0f);
    mat.shadeColor[3] = 1.0f;
}

VrmVertex makeVert(
    const QVector3D &p,
    const QVector3D &n,
    float u,
    float v,
    std::uint16_t j0,
    std::uint32_t matId,
    std::uint16_t j1 = 0,
    float w0 = 1.0f,
    float w1 = 0.0f)
{
    VrmVertex out;
    out.pos[0] = p.x();
    out.pos[1] = p.y();
    out.pos[2] = p.z();
    const QVector3D nn = n.lengthSquared() > 1e-8f ? n.normalized() : QVector3D(0.0f, 1.0f, 0.0f);
    out.normal[0] = nn.x();
    out.normal[1] = nn.y();
    out.normal[2] = nn.z();
    out.uv[0] = u;
    out.uv[1] = v;
    out.joints[0] = j0;
    out.joints[1] = j1;
    out.weights[0] = w0;
    out.weights[1] = w1;
    out.materialId = matId;
    return out;
}

void ensureMorphTargets(VrmPrimitive &prim)
{
    if (prim.morphTargets.size() == kExprCount) return;
    prim.morphTargets.clear();
    prim.morphTargets.reserve(kExprCount);
    for (int i = 0; i < kExprCount; ++i) {
        VrmMorphTarget mt;
        mt.name = QString::fromLatin1(kExprNames[i]);
        prim.morphTargets.push_back(std::move(mt));
    }
}

/* Smooth lofted tube with stable axis frames for vertical torso/legs AND horizontal arms/fingers */
void appendLoftedTube(
    VrmPrimitive &prim,
    const std::vector<QVector3D> &centers,
    const std::vector<float> &radiiX,
    const std::vector<float> &radiiZ,
    const std::vector<std::uint16_t> &j0s,
    const std::vector<std::uint16_t> &j1s,
    const std::vector<float> &w0s,
    int slices,
    std::uint32_t matId,
    bool capStart = true,
    bool capEnd = true,
    float radialPleatAmp = 0.0f,
    int radialPleatCount = 0)
{
    const int rings = static_cast<int>(centers.size());
    if (rings < 2 || slices < 5) return;

    const std::uint32_t baseIdx = static_cast<std::uint32_t>(prim.vertices.size());
    for (int r = 0; r < rings; ++r) {
        QVector3D tangent;
        if (r == 0) {
            tangent = centers[1] - centers[0];
        } else if (r == rings - 1) {
            tangent = centers[static_cast<size_t>(r)] - centers[static_cast<size_t>(r - 1)];
        } else {
            tangent = centers[static_cast<size_t>(r + 1)] - centers[static_cast<size_t>(r - 1)];
        }
        if (tangent.lengthSquared() < 1e-8f) tangent = QVector3D(0.0f, 1.0f, 0.0f);
        tangent.normalize();

        QVector3D sideX;
        QVector3D sideZ;
        if (std::abs(tangent.y()) > 0.85f) {
            sideX = QVector3D(1.0f, 0.0f, 0.0f);
            sideZ = QVector3D::crossProduct(sideX, tangent).normalized();
            if (sideZ.z() < 0.0f) sideZ = -sideZ;
        } else if (std::abs(tangent.x()) > 0.70f) {
            sideX = QVector3D(0.0f, 1.0f, 0.0f);
            sideZ = QVector3D::crossProduct(tangent, sideX);
            if (sideZ.lengthSquared() < 1e-6f) sideZ = QVector3D(0.0f, 0.0f, 1.0f);
            sideZ.normalize();
            if (sideZ.z() < 0.0f) sideZ = -sideZ;
            sideX = QVector3D::crossProduct(sideZ, tangent).normalized();
            if (sideX.y() < 0.0f) sideX = -sideX;
        } else {
            const QVector3D upRef = (std::abs(tangent.y()) > 0.92f) ? QVector3D(0.0f, 0.0f, 1.0f) : QVector3D(0.0f, 1.0f, 0.0f);
            sideX = QVector3D::crossProduct(upRef, tangent).normalized();
            sideZ = QVector3D::crossProduct(tangent, sideX).normalized();
        }

        const float rxBase = std::max(0.0012f, radiiX[static_cast<size_t>(r)]);
        const float rzBase = std::max(0.0012f, radiiZ[static_cast<size_t>(r)]);
        const float vCoord = static_cast<float>(r) / static_cast<float>(rings - 1);
        const std::uint16_t j0 = j0s[static_cast<size_t>(r)];
        const std::uint16_t j1 = j1s[static_cast<size_t>(r)];
        const float w0 = w0s[static_cast<size_t>(r)];
        const float w1 = 1.0f - w0;

        for (int s = 0; s <= slices; ++s) {
            const float phi = (2.0f * kPi * static_cast<float>(s)) / static_cast<float>(slices);
            const float pleat = (radialPleatAmp > 0.0f && radialPleatCount > 0)
                ? (1.0f + radialPleatAmp * std::cos(phi * static_cast<float>(radialPleatCount)) * (0.25f + 0.75f * vCoord))
                : 1.0f;
            const float rx = rxBase * pleat;
            const float rz = rzBase * pleat;
            const float c = std::cos(phi);
            const float sn = std::sin(phi);
            const QVector3D offset = sideX * (rx * c) + sideZ * (rz * sn);
            QVector3D normal = (sideX * (c / rx) + sideZ * (sn / rz));
            if (radialPleatAmp > 0.0f && radialPleatCount > 0) {
                const float slope = -radialPleatAmp * static_cast<float>(radialPleatCount)
                    * std::sin(phi * static_cast<float>(radialPleatCount)) * (0.25f + 0.75f * vCoord);
                const QVector3D tangPhi = (-sideX * sn + sideZ * c).normalized();
                normal += tangPhi * (slope * 0.45f);
            }
            if (normal.lengthSquared() < 1e-8f) normal = QVector3D(0.0f, 1.0f, 0.0f);
            normal.normalize();

            prim.vertices.push_back(makeVert(
                centers[static_cast<size_t>(r)] + offset,
                normal,
                static_cast<float>(s) / static_cast<float>(slices),
                vCoord,
                j0, matId, j1, w0, w1));
        }
    }

    const int stride = slices + 1;
    for (int r = 0; r < rings - 1; ++r) {
        for (int s = 0; s < slices; ++s) {
            const std::uint32_t a = baseIdx + static_cast<std::uint32_t>(r * stride + s);
            const std::uint32_t b = a + 1u;
            const std::uint32_t c = a + static_cast<std::uint32_t>(stride);
            const std::uint32_t d = c + 1u;
            const QVector3D pa(prim.vertices[a].pos[0], prim.vertices[a].pos[1], prim.vertices[a].pos[2]);
            const QVector3D pb(prim.vertices[b].pos[0], prim.vertices[b].pos[1], prim.vertices[b].pos[2]);
            const QVector3D pc(prim.vertices[c].pos[0], prim.vertices[c].pos[1], prim.vertices[c].pos[2]);
            const QVector3D triN = QVector3D::crossProduct(pb - pa, pc - pa);
            const QVector3D refN(prim.vertices[a].normal[0], prim.vertices[a].normal[1], prim.vertices[a].normal[2]);
            if (QVector3D::dotProduct(triN, refN) >= 0.0f) {
                prim.indices.push_back(a); prim.indices.push_back(b); prim.indices.push_back(c);
                prim.indices.push_back(b); prim.indices.push_back(d); prim.indices.push_back(c);
            } else {
                prim.indices.push_back(a); prim.indices.push_back(c); prim.indices.push_back(b);
                prim.indices.push_back(b); prim.indices.push_back(c); prim.indices.push_back(d);
            }
        }
    }

    if (capStart) {
        QVector3D capN = (centers[0] - centers[1]).normalized();
        const std::uint32_t ci = static_cast<std::uint32_t>(prim.vertices.size());
        prim.vertices.push_back(makeVert(centers[0], capN, 0.5f, 0.0f, j0s[0], matId, j1s[0], w0s[0], 1.0f - w0s[0]));
        for (int s = 0; s < slices; ++s) {
            const std::uint32_t a = baseIdx + static_cast<std::uint32_t>(s);
            const std::uint32_t b = a + 1u;
            const QVector3D pa(prim.vertices[a].pos[0], prim.vertices[a].pos[1], prim.vertices[a].pos[2]);
            const QVector3D pb(prim.vertices[b].pos[0], prim.vertices[b].pos[1], prim.vertices[b].pos[2]);
            if (QVector3D::dotProduct(QVector3D::crossProduct(pa - centers[0], pb - centers[0]), capN) >= 0.0f) {
                prim.indices.push_back(ci); prim.indices.push_back(a); prim.indices.push_back(b);
            } else {
                prim.indices.push_back(ci); prim.indices.push_back(b); prim.indices.push_back(a);
            }
        }
    }
    if (capEnd) {
        const size_t last = static_cast<size_t>(rings - 1);
        QVector3D capN = (centers[last] - centers[last - 1]).normalized();
        const std::uint32_t ci = static_cast<std::uint32_t>(prim.vertices.size());
        prim.vertices.push_back(makeVert(centers[last], capN, 0.5f, 1.0f, j0s[last], matId, j1s[last], w0s[last], 1.0f - w0s[last]));
        const std::uint32_t ringStart = baseIdx + static_cast<std::uint32_t>((rings - 1) * stride);
        for (int s = 0; s < slices; ++s) {
            const std::uint32_t a = ringStart + static_cast<std::uint32_t>(s);
            const std::uint32_t b = a + 1u;
            const QVector3D pa(prim.vertices[a].pos[0], prim.vertices[a].pos[1], prim.vertices[a].pos[2]);
            const QVector3D pb(prim.vertices[b].pos[0], prim.vertices[b].pos[1], prim.vertices[b].pos[2]);
            if (QVector3D::dotProduct(QVector3D::crossProduct(pa - centers[last], pb - centers[last]), capN) >= 0.0f) {
                prim.indices.push_back(ci); prim.indices.push_back(a); prim.indices.push_back(b);
            } else {
                prim.indices.push_back(ci); prim.indices.push_back(b); prim.indices.push_back(a);
            }
        }
    }
}

void appendBox(
    VrmPrimitive &prim,
    const QVector3D &center,
    const QVector3D &halfExtents,
    std::uint16_t joint,
    std::uint32_t matId)
{
    const QVector3D corners[8] = {
        {-halfExtents.x(), -halfExtents.y(), -halfExtents.z()},
        { halfExtents.x(), -halfExtents.y(), -halfExtents.z()},
        { halfExtents.x(),  halfExtents.y(), -halfExtents.z()},
        {-halfExtents.x(),  halfExtents.y(), -halfExtents.z()},
        {-halfExtents.x(), -halfExtents.y(),  halfExtents.z()},
        { halfExtents.x(), -halfExtents.y(),  halfExtents.z()},
        { halfExtents.x(),  halfExtents.y(),  halfExtents.z()},
        {-halfExtents.x(),  halfExtents.y(),  halfExtents.z()}
    };
    struct Face { int idx[4]; QVector3D n; };
    const Face faces[6] = {
        {{4, 5, 6, 7}, { 0,  0,  1}},
        {{1, 0, 3, 2}, { 0,  0, -1}},
        {{5, 1, 2, 6}, { 1,  0,  0}},
        {{0, 4, 7, 3}, {-1,  0,  0}},
        {{7, 6, 2, 3}, { 0,  1,  0}},
        {{0, 1, 5, 4}, { 0, -1,  0}}
    };
    const float uvs[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
    for (const Face &f : faces) {
        const std::uint32_t base = static_cast<std::uint32_t>(prim.vertices.size());
        for (int k = 0; k < 4; ++k) {
            prim.vertices.push_back(makeVert(center + corners[f.idx[k]], f.n, uvs[k][0], uvs[k][1], joint, matId));
        }
        prim.indices.push_back(base + 0); prim.indices.push_back(base + 1); prim.indices.push_back(base + 2);
        prim.indices.push_back(base + 0); prim.indices.push_back(base + 2); prim.indices.push_back(base + 3);
    }
}

/* Fully articulated 5-finger anime hand weighted cleanly to all 15 finger bones per side */
void appendArticulatedAnimeHand(
    VrmPrimitive &skinPrim,
    const QVector3D &pWr,
    int side,
    float H,
    std::uint16_t jLower,
    std::uint16_t jHand,
    std::uint16_t fingerBaseJoint,
    std::uint32_t skinMatId)
{
    const float s = static_cast<float>(side);
    /* Closed wrist collar + anatomical tapered palm */
    const QVector3D pInWrist = pWr + QVector3D(-s * 0.020f * H, 0.0f, 0.0f);
    const QVector3D pPalmMid = pWr + QVector3D(s * 0.028f * H, -0.002f * H, 0.001f * H);
    const QVector3D pKnuckle = pWr + QVector3D(s * 0.058f * H, -0.004f * H, 0.002f * H);
    appendLoftedTube(
        skinPrim,
        {pInWrist, pWr, pPalmMid, pKnuckle},
        {0.023f * H, 0.022f * H, 0.015f * H, 0.013f * H},
        {0.025f * H, 0.026f * H, 0.036f * H, 0.039f * H},
        {jLower, jLower, jHand, jHand},
        {jLower, jHand,  jHand, jHand},
        {0.80f,  0.30f,  1.0f,  1.0f},
        12, skinMatId, true, true);

    /* 5 individual 3-segment fingers matching bone layout:
     * +0..2 Thumb, +3..5 Index, +6..8 Middle, +9..11 Ring, +12..14 Little */
    struct FingerSpec {
        float baseZ;
        float baseY;
        float len0, len1, len2;
        float rad0, rad1, rad2;
        float dirZ;
        float dirY;
    };
    const FingerSpec fingers[5] = {
        { 0.028f, -0.006f, 0.022f, 0.020f, 0.016f, 0.0092f, 0.0076f, 0.0056f,  0.52f, -0.22f}, // Thumb
        { 0.026f, -0.004f, 0.026f, 0.019f, 0.014f, 0.0074f, 0.0062f, 0.0046f,  0.04f, -0.06f}, // Index
        { 0.008f, -0.003f, 0.029f, 0.021f, 0.015f, 0.0076f, 0.0064f, 0.0047f,  0.00f, -0.05f}, // Middle
        {-0.010f, -0.004f, 0.027f, 0.019f, 0.014f, 0.0070f, 0.0058f, 0.0044f, -0.03f, -0.07f}, // Ring
        {-0.027f, -0.006f, 0.021f, 0.015f, 0.012f, 0.0060f, 0.0050f, 0.0038f, -0.07f, -0.10f}  // Little
    };

    for (int f = 0; f < 5; ++f) {
        const FingerSpec &fs = fingers[f];
        const std::uint16_t jP = static_cast<std::uint16_t>(fingerBaseJoint + f * 3);
        const std::uint16_t jI = static_cast<std::uint16_t>(jP + 1);
        const std::uint16_t jD = static_cast<std::uint16_t>(jP + 2);
        const QVector3D fDir = QVector3D(s * 1.0f, fs.dirY, fs.dirZ).normalized();
        const float rootX = (f == 0) ? (s * 0.024f * H) : (s * 0.056f * H);
        const QVector3D p0 = pWr + QVector3D(rootX, fs.baseY * H, fs.baseZ * H);
        const QVector3D p1 = p0 + fDir * (fs.len0 * H);
        const QVector3D p2 = p1 + fDir * (fs.len1 * H);
        const QVector3D p3 = p2 + fDir * (fs.len2 * H);
        appendLoftedTube(
            skinPrim,
            {p0, (p0 + p1) * 0.5f, p1, p2, p3},
            {fs.rad0 * H, fs.rad0 * 0.96f * H, fs.rad1 * H, fs.rad2 * H, fs.rad2 * 0.72f * H},
            {fs.rad0 * H, fs.rad0 * 0.96f * H, fs.rad1 * H, fs.rad2 * H, fs.rad2 * 0.72f * H},
            {jHand, jP, jP, jI, jD},
            {jP,    jP, jI, jD, jD},
            {0.35f, 1.0f, 0.50f, 0.50f, 1.0f},
            12, skinMatId, true, true);
    }
}

/* Dedicated pleated anime skirt lifted cleanly inside jacket/blazer hem with wide bell */
void appendPleatedSkirt(
    VrmPrimitive &prim,
    float hipY,
    float waistRx,
    float hipRx,
    float H,
    std::uint32_t matId)
{
    appendLoftedTube(
        prim,
        {
            QVector3D(0.0f, hipY + 0.055f * H, 0.0f),
            QVector3D(0.0f, hipY - 0.08f * H, 0.0f),
            QVector3D(0.0f, hipY - 0.20f * H, 0.0f),
            QVector3D(0.0f, hipY - 0.31f * H, 0.0f)
        },
        {waistRx * 1.18f, hipRx * 1.44f, hipRx * 1.70f, hipRx * 2.00f},
        {0.098f * H,      0.134f * H,    0.160f * H,    0.188f * H},
        {0, 0, 0, 0}, {1, 0, 0, 0}, {0.75f, 1.0f, 1.0f, 1.0f},
        56, matId, true, false,
        0.048f, 14);
}

/* Smooth 6-sided crescent anime hair ribbon lock */
void appendHairLock(
    VrmPrimitive &prim,
    const std::vector<QVector3D> &spine,
    float baseWidth,
    float baseDepth,
    const QVector3D &outwardHint,
    std::uint16_t rootJoint,
    std::uint16_t midJoint,
    std::uint16_t tipJoint,
    std::uint32_t matId,
    bool tipClosed = true)
{
    const int n = static_cast<int>(spine.size());
    if (n < 2) return;

    const std::uint32_t baseIdx = static_cast<std::uint32_t>(prim.vertices.size());
    constexpr int kSides = 8;
    constexpr float kAngles[kSides] = {0.0f, 0.65f, 1.48f, 2.38f, kPi, 3.90f, 4.80f, 5.63f};

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n - 1);
        const float widthScale = (t < 0.22f)
            ? (0.86f + 0.14f * (t / 0.22f))
            : std::max(tipClosed ? 0.02f : 0.16f, std::pow(1.0f - (t - 0.22f) / 0.78f, 1.15f));
        const float depthScale = std::max(tipClosed ? 0.03f : 0.18f, 1.0f - 0.80f * t);

        QVector3D tang = (i == 0)
            ? (spine[1] - spine[0])
            : ((i == n - 1) ? (spine[static_cast<size_t>(i)] - spine[static_cast<size_t>(i - 1)])
                            : (spine[static_cast<size_t>(i + 1)] - spine[static_cast<size_t>(i - 1)]));
        if (tang.lengthSquared() < 1e-8f) tang = QVector3D(0.0f, -1.0f, 0.0f);
        tang.normalize();

        QVector3D outDir = outwardHint - tang * QVector3D::dotProduct(outwardHint, tang);
        if (outDir.lengthSquared() < 1e-6f) outDir = QVector3D(0.0f, 0.0f, 1.0f);
        outDir.normalize();
        QVector3D sideDir = QVector3D::crossProduct(tang, outDir).normalized();

        std::uint16_t j0 = rootJoint, j1 = midJoint;
        float w0 = 1.0f;
        if (t < 0.5f) {
            j0 = rootJoint; j1 = midJoint; w0 = 1.0f - (t * 2.0f);
        } else {
            j0 = midJoint; j1 = tipJoint; w0 = 1.0f - ((t - 0.5f) * 2.0f);
        }

        const float hw = baseWidth * 0.5f * widthScale;
        const float hd = baseDepth * 0.5f * depthScale;
        /* Wave 41: Subtle flowing S-curve wave along interior spine points */
        const float sWave = std::sin(t * kPi * 1.65f) * baseWidth * 0.11f * t * (1.0f - 0.2f * t);
        const QVector3D spinePt = spine[static_cast<size_t>(i)] + outDir * sWave;
        for (int s = 0; s < kSides; ++s) {
            const float ca = std::cos(kAngles[s]);
            const float sa = std::sin(kAngles[s]);
            const float arch = (1.0f - sa * sa) * hd * 0.30f;
            const QVector3D off = outDir * (ca * hd + arch) + sideDir * (sa * hw);
            const QVector3D nrm = (outDir * (ca * 1.1f + 0.22f) + sideDir * (sa * 0.85f)).normalized();
            prim.vertices.push_back(makeVert(
                spinePt + off,
                nrm,
                static_cast<float>(s) / static_cast<float>(kSides),
                t,
                j0, matId, j1, w0, 1.0f - w0));
        }
    }

    for (int i = 0; i < n - 1; ++i) {
        for (int s = 0; s < kSides; ++s) {
            const int sNext = (s + 1) % kSides;
            const std::uint32_t a = baseIdx + static_cast<std::uint32_t>(i * kSides + s);
            const std::uint32_t b = baseIdx + static_cast<std::uint32_t>(i * kSides + sNext);
            const std::uint32_t c = baseIdx + static_cast<std::uint32_t>((i + 1) * kSides + s);
            const std::uint32_t d = baseIdx + static_cast<std::uint32_t>((i + 1) * kSides + sNext);
            const QVector3D pa(prim.vertices[a].pos[0], prim.vertices[a].pos[1], prim.vertices[a].pos[2]);
            const QVector3D pb(prim.vertices[b].pos[0], prim.vertices[b].pos[1], prim.vertices[b].pos[2]);
            const QVector3D pc(prim.vertices[c].pos[0], prim.vertices[c].pos[1], prim.vertices[c].pos[2]);
            const QVector3D triN = QVector3D::crossProduct(pb - pa, pc - pa);
            const QVector3D refN(prim.vertices[a].normal[0], prim.vertices[a].normal[1], prim.vertices[a].normal[2]);
            if (QVector3D::dotProduct(triN, refN) >= 0.0f) {
                prim.indices.push_back(a); prim.indices.push_back(b); prim.indices.push_back(c);
                prim.indices.push_back(b); prim.indices.push_back(d); prim.indices.push_back(c);
            } else {
                prim.indices.push_back(a); prim.indices.push_back(c); prim.indices.push_back(b);
                prim.indices.push_back(b); prim.indices.push_back(c); prim.indices.push_back(d);
            }
        }
    }
}

/* 1024x1024 studio anime face skin atlas (blush, under-eye fatigue, scars, subtle nose bridge shadow)
 * Note: Eyes, lashes, brows, and mouth are real 3D layered meshes so expressions animate in 3D cleanly! */
QImage generateAnimeFaceSkinAtlas(const AnimeParametricParams &params)
{
    constexpr int W = 1024;
    constexpr int H = 1024;
    QImage img(W, H, QImage::Format_RGBA8888);
    img.fill(params.skinColor);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const double cx = W * 0.50;
    const double eyeY = H * (0.535 - (params.eyeHeight - 0.5) * 0.06);
    const double eyeSep = W * 0.073 * std::clamp(params.eyeSpacing, 0.82f, 1.22f);
    const double es = std::clamp<double>(params.eyeScale, 0.72, 1.38);

    /* Subtle rosy cheek blush + cute blush ticks */
    for (int side : {-1, 1}) {
        const double bx = cx + side * (eyeSep * 1.15);
        const double by = eyeY + H * 0.072 * es;
        QRadialGradient blush(bx, by, W * 0.062);
        blush.setColorAt(0.0, QColor(246, 134, 144, 78));
        blush.setColorAt(0.6, QColor(246, 146, 152, 32));
        blush.setColorAt(1.0, QColor(246, 146, 152, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(blush);
        p.drawEllipse(QPointF(bx, by), W * 0.056, H * 0.026);
        if (es >= 1.15) {
            p.setPen(QPen(QColor(232, 112, 124, 90), 2.4, Qt::SolidLine, Qt::RoundCap));
            for (int k = -1; k <= 1; ++k) {
                const double lx = bx + k * 14.0;
                p.drawLine(QPointF(lx - 4.0, by + 6.0), QPointF(lx + 4.0, by - 6.0));
            }
        }
    }

    /* Seinen under-eye fatigue shading */
    if (params.underEyeFatigue > 0.02f) {
        const int alpha = std::clamp(qRound(params.underEyeFatigue * 115.0f), 0, 120);
        for (int side : {-1, 1}) {
            const double ex = cx + side * eyeSep;
            const double fy = eyeY + H * 0.036 * es;
            QRadialGradient bag(ex, fy, W * 0.044 * es);
            bag.setColorAt(0.0, QColor(112, 92, 116, alpha));
            bag.setColorAt(1.0, QColor(112, 92, 116, 0));
            p.setPen(Qt::NoPen);
            p.setBrush(bag);
            p.drawEllipse(QPointF(ex, fy), W * 0.044 * es, H * 0.016 * es);
        }
    }

    /* Subtle anime nose-tip under-shadow tick */
    const double noseY = H * 0.635;
    QRadialGradient nShadow(cx, noseY, W * 0.016);
    nShadow.setColorAt(0.0, QColor(126, 84, 76, 85));
    nShadow.setColorAt(1.0, QColor(126, 84, 76, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(nShadow);
    p.drawEllipse(QPointF(cx, noseY), W * 0.015, H * 0.008);

    /* Character marks / scars */
    if (params.scarStyle == AnimeScarStyle::CheekCross) {
        const double sx = cx + eyeSep * 1.15;
        const double sy = eyeY + H * 0.088;
        p.setPen(QPen(QColor(156, 78, 76, 200), 6.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(sx - 24, sy - 16), QPointF(sx + 24, sy + 16));
        p.drawLine(QPointF(sx - 18, sy + 20), QPointF(sx + 18, sy - 20));
    } else if (params.scarStyle == AnimeScarStyle::EyeSlash) {
        const double sx = cx - eyeSep * 1.02;
        p.setPen(QPen(QColor(148, 62, 66, 220), 6.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(sx - 14, eyeY - H * 0.075), QPointF(sx + 18, eyeY + H * 0.088));
        p.setPen(QPen(QColor(246, 212, 204, 150), 2.5, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(sx - 10, eyeY - H * 0.075), QPointF(sx + 22, eyeY + H * 0.088));
    } else if (params.scarStyle == AnimeScarStyle::BridgeBandage) {
        p.save();
        p.translate(cx, noseY - H * 0.022);
        p.rotate(-6.0);
        p.setBrush(QColor(248, 244, 236));
        p.setPen(QPen(QColor(175, 162, 148), 3.0));
        p.drawRoundedRect(QRectF(-W * 0.048, -H * 0.015, W * 0.096, H * 0.030), 6.0, 6.0);
        p.setBrush(QColor(232, 222, 208));
        p.setPen(Qt::NoPen);
        p.drawRect(QRectF(-W * 0.018, -H * 0.012, W * 0.036, H * 0.024));
        p.restore();
    }

    p.end();
    return img;
}

/* 512x512 ultra-crisp multi-stop jewel anime iris texture (with transparent margin for Mask cutout) */
QImage generateAnimeIrisTexture(const QColor &eyeColor)
{
    constexpr int S = 512;
    QImage img(S, S, QImage::Format_RGBA8888);
    img.fill(QColor(0, 0, 0, 0));

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const double cx = S * 0.5;
    const double cy = S * 0.5;
    const double rx = S * 0.44;
    const double ry = S * 0.47;

    QPainterPath clipIris;
    clipIris.addEllipse(QPointF(cx, cy), rx, ry);
    p.save();
    p.setClipPath(clipIris);

    /* Deep multi-stop jewel gradient */
    QLinearGradient irisGrad(cx, cy - ry, cx, cy + ry);
    irisGrad.setColorAt(0.00, eyeColor.darker(320));
    irisGrad.setColorAt(0.28, eyeColor.darker(165));
    irisGrad.setColorAt(0.58, eyeColor);
    irisGrad.setColorAt(0.86, eyeColor.lighter(170));
    irisGrad.setColorAt(1.00, eyeColor.lighter(198));
    p.setPen(Qt::NoPen);
    p.setBrush(irisGrad);
    p.drawEllipse(QPointF(cx, cy), rx, ry);

    /* Radial crystalline iris striations */
    p.setPen(QPen(eyeColor.lighter(185), 2.0));
    for (int k = 0; k < 28; ++k) {
        const double ang = (2.0 * kPi * k) / 28.0;
        const double r0 = (k % 2 == 0) ? 0.42 : 0.52;
        const double r1 = 0.90;
        p.drawLine(QPointF(cx + std::cos(ang) * rx * r0, cy + std::sin(ang) * ry * r0),
                   QPointF(cx + std::cos(ang) * rx * r1, cy + std::sin(ang) * ry * r1));
    }

    /* Luminous lower crescent glow */
    QRadialGradient glow(cx, cy + ry * 0.48, rx * 0.72);
    QColor gCol = eyeColor.lighter(215);
    gCol.setAlpha(210);
    glow.setColorAt(0.0, gCol);
    gCol.setAlpha(0);
    glow.setColorAt(1.0, gCol);
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(QPointF(cx, cy + ry * 0.36), rx * 0.76, ry * 0.50);

    /* Crisp vertical-oval anime pupil */
    p.setBrush(QColor(14, 12, 22));
    p.drawEllipse(QPointF(cx, cy - ry * 0.02), rx * 0.33, ry * 0.36);

    /* Soft upper lash cast shadow */
    p.setBrush(QColor(18, 20, 38, 115));
    p.drawEllipse(QPointF(cx, cy - ry * 0.72), rx * 1.15, ry * 0.56);

    /* Primary & secondary bright anime catchlights + subtle star-sparkle glint */
    p.setBrush(QColor(255, 255, 255, 255));
    p.drawEllipse(QPointF(cx - rx * 0.34, cy - ry * 0.30), rx * 0.24, ry * 0.20);
    p.setBrush(QColor(255, 255, 255, 235));
    p.drawEllipse(QPointF(cx + rx * 0.32, cy + ry * 0.36), rx * 0.13, ry * 0.11);
    p.setPen(QPen(QColor(255, 255, 255, 225), 3.0));
    const double sx = cx + rx * 0.34;
    const double sy = cy - ry * 0.24;
    p.drawLine(QPointF(sx - 10, sy), QPointF(sx + 10, sy));
    p.drawLine(QPointF(sx, sy - 10), QPointF(sx, sy + 10));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 165));
    p.drawEllipse(QPointF(cx - rx * 0.10, cy + ry * 0.56), rx * 0.09, ry * 0.06);

    p.restore();

    /* Crisp deep outer limbal ring */
    p.setPen(QPen(eyeColor.darker(320), 18.0));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(cx, cy), rx - 6.0, ry - 6.0);

    p.end();
    return img;
}

struct HeadFrame
{
    QVector3D center;
    float rx;
    float ry;
    float rz;
    float H;
    float eyeCenterV;
    float eyeCenterPhi;
    float jawSharpness;
    float chinLength;
    float cheekFull;
    float foreheadH;
    float noseBridgeH;
    float noseTipL;
    float mouthW;
    float lipFull;
    float eyeScale;
    float eyeTiltRad;
    float irisScale;
    float browThick;
    float browAngleRad;
};

QVector3D evalHeadPoint(const HeadFrame &hf, float u, float v, QVector3D *outGeomNorm = nullptr)
{
    const float theta = v * kPi;
    const float sinT = std::sin(theta);
    const float cosT = std::cos(theta);
    const float phi = (u - 0.5f) * 2.0f * kPi;
    const float sinP = std::sin(phi);
    const float cosP = std::cos(phi);

    const float lowerT = clamp01((v - 0.48f) / 0.52f);
    const float upperT = clamp01((0.40f - v) / 0.40f);
    const float jawTaper = 1.0f - lowerT * lowerT * (0.28f + 0.28f * hf.jawSharpness);
    const float chinPullY = lowerT * lowerT * ((0.008f + 0.016f * hf.chinLength + 0.010f * hf.jawSharpness) * hf.H);
    const float chinForwardZ = (v > 0.72f && v < 0.96f)
        ? ((0.007f + 0.006f * hf.chinLength) * hf.H * std::sin((v - 0.72f) / 0.24f * kPi))
        : 0.0f;
    const float foreheadBulge = upperT * (0.008f * (hf.foreheadH - 0.5f) * hf.H);

    float lx = hf.rx * sinT * sinP * jawTaper;
    float ly = hf.ry * cosT - chinPullY;
    float lz = hf.rz * sinT * cosP * (1.0f - 0.14f * lowerT) + chinForwardZ * std::max(0.0f, cosP) + foreheadBulge * std::max(0.0f, cosP);

    if (cosP > 0.35f) {
        /* Cheekbone volume planes */
        const float cheekEnv = std::exp(-std::pow((std::abs(phi) - 0.55f) / 0.25f, 2.0f))
            * std::exp(-std::pow((v - (hf.eyeCenterV + 0.10f)) / 0.08f, 2.0f));
        const float cheekAmt = (hf.cheekFull - 0.45f) * 0.014f * hf.H * cheekEnv;
        lx += ((phi >= 0.0f) ? 1.0f : -1.0f) * cheekAmt * 0.65f;
        lz += cheekAmt;

        /* Soft concave orbital eye sockets for 3D depth under brow ridge */
        const float dPhi = std::abs(phi) - hf.eyeCenterPhi;
        const float dV = v - hf.eyeCenterV;
        const float socketEnv = std::exp(-(dPhi * dPhi) / (0.19f * 0.19f * hf.eyeScale) - (dV * dV) / (0.055f * 0.055f * hf.eyeScale));
        lz -= 0.0065f * hf.H * socketEnv;

        /* Subtle 3D brow ridge above eyes */
        const float browV = hf.eyeCenterV - 0.072f * hf.eyeScale;
        const float browEnv = std::exp(-(dPhi * dPhi) / (0.24f * 0.24f) - std::pow((v - browV) / 0.030f, 2.0f));
        lz += 0.0062f * hf.H * browEnv;

        /* Wave 41: Sculpted 3D anime nose bridge & crisp nasal tip (visible in 3/4 and profile!) */
        const float noseVLo = hf.eyeCenterV - 0.015f;
        const float noseVHi = hf.eyeCenterV + 0.135f;
        if (cosP > 0.78f && v > noseVLo && v < noseVHi) {
            const float nt = clamp01((v - noseVLo) / (noseVHi - noseVLo));
            const float noseProfile = std::pow(nt, 1.25f) * std::sin(nt * kPi);
            const float tipBoost = std::exp(-std::pow((nt - 0.78f) / 0.16f, 2.0f)) * 0.45f;
            const float lateral = std::exp(-std::pow(phi / 0.092f, 2.0f));
            lz += (0.008f + 0.014f * hf.noseBridgeH + 0.016f * hf.noseTipL) * hf.H * (noseProfile + tipBoost) * lateral;
        }

        /* Delicate upper & lower lip contour */
        const float lipV = hf.eyeCenterV + 0.205f;
        if (cosP > 0.80f && std::abs(v - lipV) < 0.045f) {
            const float lipLat = std::exp(-std::pow(phi / 0.16f, 2.0f));
            const float lipRidge = std::exp(-std::pow((v - (lipV - 0.010f)) / 0.014f, 2.0f)) * 0.0042f
                + std::exp(-std::pow((v - (lipV + 0.014f)) / 0.015f, 2.0f)) * 0.0034f;
            lz += lipRidge * hf.H * lipLat;
        }

        /* Subtle sculpted upper/lower lip cushion */
        const float mouthV = hf.eyeCenterV + 0.195f;
        const float mouthLat = std::exp(-std::pow(phi / (0.20f * hf.mouthW + 0.06f), 2.0f));
        const float mouthVert = std::exp(-std::pow((v - mouthV) / 0.022f, 2.0f));
        lz += (0.0045f * hf.lipFull) * hf.H * mouthLat * mouthVert;
    }

    const QVector3D worldPos = hf.center + QVector3D(lx, ly, lz);
    if (outGeomNorm) {
        const QVector3D proxyCenter = hf.center + QVector3D(0.0f, 0.006f * hf.H, -0.020f * hf.H);
        *outGeomNorm = (worldPos - proxyCenter).normalized();
    }
    return worldPos;
}

/* Compute expression delta for a given morph target (0..17) and facial part kind:
 * partKind: 0=headSkin, 1=sclera, 2=iris, 3=upperLash, 4=lowerLash, 5=eyelidCrease, 6=eyebrow, 7=mouthLine */
QVector3D exprDeltaForPart(
    int exprIdx,
    int partKind,
    float sideSign,     // -1 right, +1 left, 0 center
    float tAlong,       // 0..1 inner->outer for eye/brow, -1..1 left->right for mouth
    float vNorm,        // 0..1 top->bottom within part or face
    float H,
    float eyeScale)
{
    const float eh = 0.020f * H * eyeScale;
    const float mh = 0.012f * H;

    auto eyeClose = [&](bool closeThis) -> QVector3D {
        if (!closeThis) return QVector3D(0, 0, 0);
        if (partKind == 1) return QVector3D(0.0f, (0.5f - vNorm) * eh * 0.90f, -0.002f * H);
        if (partKind == 2) return QVector3D(0.0f, -eh * 0.12f, -0.0065f * H);
        if (partKind == 3) return QVector3D(0.0f, -eh * 0.85f, -0.0010f * H);
        if (partKind == 4) return QVector3D(0.0f,  eh * 0.15f, -0.0005f * H);
        if (partKind == 5) return QVector3D(0.0f, -eh * 0.65f, -0.0008f * H);
        return QVector3D(0, 0, 0);
    };

    switch (exprIdx) {
    case 0: // neutral
        return QVector3D(0, 0, 0);
    case 1: // joy (smiling happy eyes + bright upward mouth arc)
    case 4: { // fun (slightly softer joy)
        const float k = (exprIdx == 4) ? 0.78f : 1.0f;
        if (partKind == 3) return QVector3D(0.0f,  eh * 0.18f * k * std::sin(tAlong * kPi), 0.001f * H);
        if (partKind == 4) return QVector3D(0.0f,  eh * 0.42f * k * std::sin(tAlong * kPi), 0.001f * H);
        if (partKind == 6) return QVector3D(0.0f,  eh * 0.28f * k, 0.0f);
        if (partKind == 7) return QVector3D(0.0f, (std::abs(tAlong) * mh * 0.75f - mh * 0.20f) * k, 0.002f * H);
        if (partKind == 0 && vNorm > 0.64f) return QVector3D(0.0f, 0.005f * H * k, 0.003f * H * k);
        return QVector3D(0, 0, 0);
    }
    case 2: { // angry (sharp downward inner brows + tight narrowed eyes + stern mouth)
        if (partKind == 6) return QVector3D(0.0f, lerpf(-eh * 0.56f, eh * 0.16f, tAlong), 0.002f * H);
        if (partKind == 3) return QVector3D(0.0f, -eh * 0.22f * (1.0f - tAlong * 0.4f), 0.0f);
        if (partKind == 5) return QVector3D(0.0f, -eh * 0.26f, 0.0f);
        if (partKind == 7) return QVector3D(0.0f, -std::abs(tAlong) * mh * 0.55f + mh * 0.10f, 0.001f * H);
        return QVector3D(0, 0, 0);
    }
    case 3: { // sorrow (droopy outer brows + inner brows raised + downturned mouth)
        if (partKind == 6) return QVector3D(0.0f, lerpf(eh * 0.42f, -eh * 0.46f, tAlong), 0.0f);
        if (partKind == 3) return QVector3D(0.0f, -eh * 0.12f * tAlong, 0.0f);
        if (partKind == 7) return QVector3D(0.0f, -std::abs(tAlong) * mh * 0.65f, 0.0f);
        return QVector3D(0, 0, 0);
    }
    case 5: { // surprised (high brows + wide eyes + open O mouth)
        if (partKind == 6) return QVector3D(0.0f, eh * 0.62f, 0.002f * H);
        if (partKind == 3) return QVector3D(0.0f, eh * 0.24f, 0.0f);
        if (partKind == 4) return QVector3D(0.0f, -eh * 0.18f, 0.0f);
        if (partKind == 7) return QVector3D(0.0f, -mh * 0.90f * (1.0f - tAlong * tAlong * 0.7f), 0.002f * H);
        if (partKind == 0 && vNorm > 0.68f && vNorm < 0.85f) return QVector3D(0.0f, -0.010f * H, 0.003f * H);
        return QVector3D(0, 0, 0);
    }
    case 6: // blink
        return eyeClose(true);
    case 7: // blinkLeft
        return eyeClose(sideSign > 0.0f);
    case 8: // blinkRight
        return eyeClose(sideSign < 0.0f);
    case 9: { // smirk (asymmetric confident grin + slight right brow lift)
        if (partKind == 6) return QVector3D(0.0f, (sideSign > 0.0f) ? eh * 0.24f : -eh * 0.18f, 0.0f);
        if (partKind == 3) return QVector3D(0.0f, -eh * 0.14f, 0.0f);
        if (partKind == 7) return QVector3D(0.002f * H, (tAlong > 0.0f ? tAlong * mh * 0.85f : -tAlong * mh * 0.12f), 0.002f * H);
        return QVector3D(0, 0, 0);
    }
    case 10: { // gritTeeth (tense wide mouth + fierce brows)
        if (partKind == 6) return QVector3D(0.0f, lerpf(-eh * 0.45f, eh * 0.10f, tAlong), 0.001f * H);
        if (partKind == 3) return QVector3D(0.0f, -eh * 0.16f, 0.0f);
        if (partKind == 7) return QVector3D(tAlong * 0.007f * H, -mh * 0.20f, 0.002f * H);
        return QVector3D(0, 0, 0);
    }
    case 11: { // shock (extreme brows + shrunken iris pulled inward slightly + dramatic open mouth)
        if (partKind == 6) return QVector3D(0.0f, eh * 0.78f, 0.003f * H);
        if (partKind == 3) return QVector3D(0.0f, eh * 0.30f, 0.0f);
        if (partKind == 4) return QVector3D(0.0f, -eh * 0.24f, 0.0f);
        if (partKind == 2) return QVector3D(0.0f, 0.0f, -0.0005f * H);
        if (partKind == 7) return QVector3D(0.0f, -mh * 1.15f * (1.0f - tAlong * tAlong * 0.8f), 0.002f * H);
        return QVector3D(0, 0, 0);
    }
    case 12: { // disbelief (one brow arched high, one low, flat skeptical mouth)
        if (partKind == 6) return QVector3D(0.0f, (sideSign < 0.0f) ? eh * 0.52f : -eh * 0.34f, 0.001f * H);
        if (partKind == 3) return QVector3D(0.0f, (sideSign > 0.0f) ? -eh * 0.24f : eh * 0.06f, 0.0f);
        if (partKind == 7) return QVector3D(-0.002f * H, -mh * 0.28f * (1.0f - tAlong * 0.4f), 0.0f);
        return QVector3D(0, 0, 0);
    }
    case 13: { // determined (focused slightly lowered brows, steady mouth)
        if (partKind == 6) return QVector3D(0.0f, lerpf(-eh * 0.36f, eh * 0.06f, tAlong), 0.001f * H);
        if (partKind == 3) return QVector3D(0.0f, -eh * 0.14f, 0.0f);
        if (partKind == 7) return QVector3D(0.0f, mh * 0.12f * std::abs(tAlong), 0.001f * H);
        return QVector3D(0, 0, 0);
    }
    case 14: // aa
        if (partKind == 7) return QVector3D(0.0f, -mh * 1.05f * (1.0f - tAlong * tAlong * 0.65f), 0.002f * H);
        if (partKind == 0 && vNorm > 0.68f && vNorm < 0.85f) return QVector3D(0.0f, -0.011f * H, 0.003f * H);
        return QVector3D(0, 0, 0);
    case 15: // ih
        if (partKind == 7) return QVector3D(tAlong * 0.006f * H, 0.0f, 0.001f * H);
        return QVector3D(0, 0, 0);
    case 16: // ou
        if (partKind == 7) return QVector3D(-tAlong * 0.006f * H, -mh * 0.55f * (1.0f - tAlong * tAlong), 0.003f * H);
        return QVector3D(0, 0, 0);
    case 17: // oh
        if (partKind == 7) return QVector3D(-tAlong * 0.004f * H, -mh * 0.90f * (1.0f - tAlong * tAlong * 0.7f), 0.003f * H);
        return QVector3D(0, 0, 0);
    default:
        return QVector3D(0, 0, 0);
    }
}

void appendRibbonStripWithMorphs(
    VrmPrimitive &prim,
    const std::vector<QVector3D> &centers,
    const std::vector<float> &halfWidths,
    const QVector3D &outNormal,
    const QVector3D &upAxis,
    std::uint16_t headJoint,
    std::uint32_t matId,
    int partKind,
    float sideSign,
    float H,
    float eyeScale)
{
    const int n = static_cast<int>(centers.size());
    if (n < 2) return;
    ensureMorphTargets(prim);
    const std::uint32_t baseIdx = static_cast<std::uint32_t>(prim.vertices.size());
    const QVector3D fN = outNormal.normalized();

    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n - 1);
        const float hw = halfWidths[static_cast<size_t>(i)];
        const QVector3D pTop = centers[static_cast<size_t>(i)] + upAxis * hw;
        const QVector3D pBot = centers[static_cast<size_t>(i)] - upAxis * hw;
        prim.vertices.push_back(makeVert(pTop, fN, t, 0.0f, headJoint, matId));
        prim.vertices.push_back(makeVert(pBot, fN, t, 1.0f, headJoint, matId));
        const float tArg = (partKind == 7) ? (t * 2.0f - 1.0f) : t;
        for (int e = 0; e < kExprCount; ++e) {
            const QVector3D d = exprDeltaForPart(e, partKind, sideSign, tArg, 0.5f, H, eyeScale);
            prim.morphTargets[static_cast<size_t>(e)].positionDeltas.push_back(d);
            prim.morphTargets[static_cast<size_t>(e)].positionDeltas.push_back(d);
        }
    }

    for (int i = 0; i < n - 1; ++i) {
        const std::uint32_t a = baseIdx + static_cast<std::uint32_t>(i * 2);
        const std::uint32_t b = a + 1u;
        const std::uint32_t c = a + 2u;
        const std::uint32_t d = a + 3u;
        const QVector3D pa(prim.vertices[a].pos[0], prim.vertices[a].pos[1], prim.vertices[a].pos[2]);
        const QVector3D pb(prim.vertices[b].pos[0], prim.vertices[b].pos[1], prim.vertices[b].pos[2]);
        const QVector3D pc(prim.vertices[c].pos[0], prim.vertices[c].pos[1], prim.vertices[c].pos[2]);
        if (QVector3D::dotProduct(QVector3D::crossProduct(pb - pa, pc - pa), fN) >= 0.0f) {
            prim.indices.push_back(a); prim.indices.push_back(b); prim.indices.push_back(c);
            prim.indices.push_back(b); prim.indices.push_back(d); prim.indices.push_back(c);
        } else {
            prim.indices.push_back(a); prim.indices.push_back(c); prim.indices.push_back(b);
            prim.indices.push_back(b); prim.indices.push_back(c); prim.indices.push_back(d);
        }
    }
}

/* Sculpted high-density anime head + 3D layered sclera/iris/lashes/brows/mouth + 18 morphs */
void appendSculptedHeadAndFace3D(
    VrmPrimitive &facePrim,
    VrmPrimitive &scleraPrim,
    VrmPrimitive &irisPrim,
    VrmPrimitive &lashBrowPrim,
    const HeadFrame &hf,
    std::uint16_t headJoint,
    QList<VrmExpressionPreset> &expressionsOut,
    int meshIdx)
{
    /* Higher-resolution sculpted anime head (48x40) + 3D layered eyes */
    constexpr int stacks = 48;
    constexpr int slices = 40;
    const std::uint32_t baseIdx = static_cast<std::uint32_t>(facePrim.vertices.size());
    ensureMorphTargets(facePrim);
    ensureMorphTargets(scleraPrim);
    ensureMorphTargets(irisPrim);
    ensureMorphTargets(lashBrowPrim);

    for (int st = 0; st <= stacks; ++st) {
        const float v = static_cast<float>(st) / static_cast<float>(stacks);
        for (int sl = 0; sl <= slices; ++sl) {
            const float u = static_cast<float>(sl) / static_cast<float>(slices);
            QVector3D nrm;
            const QVector3D worldPos = evalHeadPoint(hf, u, v, &nrm);
            facePrim.vertices.push_back(makeVert(worldPos, nrm, u, v, headJoint, 0));

            const float phi = (u - 0.5f) * 2.0f * kPi;
            const bool isFront = (std::cos(phi) > 0.45f);
            for (int e = 0; e < kExprCount; ++e) {
                const QVector3D d = isFront
                    ? exprDeltaForPart(e, 0, (phi >= 0.0f ? 1.0f : -1.0f), 0.5f, v, hf.H, hf.eyeScale)
                    : QVector3D(0.0f, 0.0f, 0.0f);
                facePrim.morphTargets[static_cast<size_t>(e)].positionDeltas.push_back(d);
            }
        }
    }

    const int stride = slices + 1;
    for (int st = 0; st < stacks; ++st) {
        for (int sl = 0; sl < slices; ++sl) {
            const std::uint32_t a = baseIdx + static_cast<std::uint32_t>(st * stride + sl);
            const std::uint32_t b = a + 1u;
            const std::uint32_t c = a + static_cast<std::uint32_t>(stride);
            const std::uint32_t d = c + 1u;
            const QVector3D pa(facePrim.vertices[a].pos[0], facePrim.vertices[a].pos[1], facePrim.vertices[a].pos[2]);
            const QVector3D pb(facePrim.vertices[b].pos[0], facePrim.vertices[b].pos[1], facePrim.vertices[b].pos[2]);
            const QVector3D pc(facePrim.vertices[c].pos[0], facePrim.vertices[c].pos[1], facePrim.vertices[c].pos[2]);
            const QVector3D refN(facePrim.vertices[a].normal[0], facePrim.vertices[a].normal[1], facePrim.vertices[a].normal[2]);
            if (st == 0) {
                const QVector3D pd(facePrim.vertices[d].pos[0], facePrim.vertices[d].pos[1], facePrim.vertices[d].pos[2]);
                if (QVector3D::dotProduct(QVector3D::crossProduct(pc - pa, pd - pa), refN) >= 0.0f) {
                    facePrim.indices.push_back(a); facePrim.indices.push_back(c); facePrim.indices.push_back(d);
                } else {
                    facePrim.indices.push_back(a); facePrim.indices.push_back(d); facePrim.indices.push_back(c);
                }
            } else {
                if (QVector3D::dotProduct(QVector3D::crossProduct(pb - pa, pc - pa), refN) >= 0.0f) {
                    facePrim.indices.push_back(a); facePrim.indices.push_back(b); facePrim.indices.push_back(c);
                    facePrim.indices.push_back(b); facePrim.indices.push_back(d); facePrim.indices.push_back(c);
                } else {
                    facePrim.indices.push_back(a); facePrim.indices.push_back(c); facePrim.indices.push_back(b);
                    facePrim.indices.push_back(b); facePrim.indices.push_back(c); facePrim.indices.push_back(d);
                }
            }
        }
    }

    /* 3D Layered Eyes (Sclera patch + Jewel Iris disc + Winged Upper Lash + Lower Lash + Crease + Brow) */
    for (int side : {-1, 1}) {
        const float s = static_cast<float>(side);
        const float uEyeCenter = 0.5f + s * (hf.eyeCenterPhi / (2.0f * kPi));
        const float vEyeCenter = hf.eyeCenterV;
        QVector3D eyeN;
        const QVector3D eyeOrigin = evalHeadPoint(hf, uEyeCenter, vEyeCenter, &eyeN);
        eyeN = QVector3D(eyeN.x() * 0.90f, eyeN.y() * 0.30f, std::max(0.55f, eyeN.z())).normalized();
        QVector3D rightVec = QVector3D::crossProduct(QVector3D(0.0f, 1.0f, 0.0f), eyeN).normalized();
        if (rightVec.x() < 0.0f) rightVec = -rightVec;
        QVector3D upVec = QVector3D::crossProduct(eyeN, rightVec).normalized();
        if (upVec.y() < 0.0f) upVec = -upVec;

        /* Apply character eye tilt around outward eye normal */
        const float tilt = s * (-hf.eyeTiltRad);
        const float ct = std::cos(tilt);
        const float st = std::sin(tilt);
        const QVector3D eRight = rightVec * ct + upVec * st;
        const QVector3D eUp = -rightVec * st + upVec * ct;

        const float eyeHW = 0.0175f * hf.H * hf.eyeScale;
        const float eyeHH = 0.0165f * hf.H * hf.eyeScale;

        /* 1. Curved 3D sclera patch hugging orbital socket (+0.0040*H outward) */
        constexpr int sCols = 8;
        constexpr int sRows = 6;
        const std::uint32_t sclBase = static_cast<std::uint32_t>(scleraPrim.vertices.size());
        for (int r = 0; r <= sRows; ++r) {
            const float vr = static_cast<float>(r) / static_cast<float>(sRows); // 0=top, 1=bottom
            const float ny = (0.5f - vr) * 2.0f; // +1 top .. -1 bottom
            for (int c = 0; c <= sCols; ++c) {
                const float uc = static_cast<float>(c) / static_cast<float>(sCols); // 0..1 left..right
                const float nx = (uc - 0.5f) * 2.0f; // -1..+1
                const float archScale = std::sqrt(std::max(0.06f, 1.0f - nx * nx * 0.72f));
                const QVector3D pt = eyeOrigin
                    + eRight * (nx * eyeHW)
                    + eUp * (ny * eyeHH * archScale)
                    + eyeN * ((0.0048f + 0.0018f * (1.0f - nx * nx)) * hf.H);
                scleraPrim.vertices.push_back(makeVert(pt, eyeN, uc, vr, headJoint, 7));
                for (int e = 0; e < kExprCount; ++e) {
                    scleraPrim.morphTargets[static_cast<size_t>(e)].positionDeltas.push_back(
                        exprDeltaForPart(e, 1, s, (side > 0 ? uc : 1.0f - uc), vr, hf.H, hf.eyeScale));
                }
            }
        }
        const int sclStride = sCols + 1;
        for (int r = 0; r < sRows; ++r) {
            for (int c = 0; c < sCols; ++c) {
                const std::uint32_t a = sclBase + static_cast<std::uint32_t>(r * sclStride + c);
                const std::uint32_t b = a + 1u;
                const std::uint32_t cc = a + static_cast<std::uint32_t>(sclStride);
                const std::uint32_t d = cc + 1u;
                const QVector3D pa(scleraPrim.vertices[a].pos[0], scleraPrim.vertices[a].pos[1], scleraPrim.vertices[a].pos[2]);
                const QVector3D pb(scleraPrim.vertices[b].pos[0], scleraPrim.vertices[b].pos[1], scleraPrim.vertices[b].pos[2]);
                const QVector3D pc(scleraPrim.vertices[cc].pos[0], scleraPrim.vertices[cc].pos[1], scleraPrim.vertices[cc].pos[2]);
                if (QVector3D::dotProduct(QVector3D::crossProduct(pb - pa, pc - pa), eyeN) >= 0.0f) {
                    scleraPrim.indices.push_back(a); scleraPrim.indices.push_back(b); scleraPrim.indices.push_back(cc);
                    scleraPrim.indices.push_back(b); scleraPrim.indices.push_back(d); scleraPrim.indices.push_back(cc);
                } else {
                    scleraPrim.indices.push_back(a); scleraPrim.indices.push_back(cc); scleraPrim.indices.push_back(b);
                    scleraPrim.indices.push_back(b); scleraPrim.indices.push_back(cc); scleraPrim.indices.push_back(d);
                }
            }
        }

        /* 2. Crisp curved 3D oval iris disc (+0.0068*H outward, full 0..1 UV onto textures[1]) */
        const float irisRX = eyeHW * 0.56f * hf.irisScale;
        const float irisRY = eyeHH * 0.78f * hf.irisScale;
        const QVector3D irisCenter = eyeOrigin + eyeN * (0.0076f * hf.H) - eRight * (s * eyeHW * 0.04f);
        constexpr int iSegs = 20;
        const std::uint32_t icIdx = static_cast<std::uint32_t>(irisPrim.vertices.size());
        irisPrim.vertices.push_back(makeVert(irisCenter, eyeN, 0.5f, 0.5f, headJoint, 8));
        for (int e = 0; e < kExprCount; ++e) {
            irisPrim.morphTargets[static_cast<size_t>(e)].positionDeltas.push_back(
                exprDeltaForPart(e, 2, s, 0.5f, 0.5f, hf.H, hf.eyeScale));
        }
        for (int k = 0; k <= iSegs; ++k) {
            const float ang = (2.0f * kPi * static_cast<float>(k)) / static_cast<float>(iSegs);
            const float ca = std::cos(ang);
            const float sa = std::sin(ang);
            const QVector3D pt = irisCenter + eRight * (ca * irisRX) + eUp * (sa * irisRY) - eyeN * (0.0005f * hf.H);
            irisPrim.vertices.push_back(makeVert(pt, eyeN, 0.5f + ca * 0.45f, 0.5f - sa * 0.47f, headJoint, 8));
            for (int e = 0; e < kExprCount; ++e) {
                irisPrim.morphTargets[static_cast<size_t>(e)].positionDeltas.push_back(
                    exprDeltaForPart(e, 2, s, 0.5f, 0.5f - sa * 0.5f, hf.H, hf.eyeScale));
            }
        }
        for (int k = 0; k < iSegs; ++k) {
            const std::uint32_t a = icIdx + 1u + static_cast<std::uint32_t>(k);
            const std::uint32_t b = a + 1u;
            const QVector3D pa(irisPrim.vertices[a].pos[0], irisPrim.vertices[a].pos[1], irisPrim.vertices[a].pos[2]);
            const QVector3D pb(irisPrim.vertices[b].pos[0], irisPrim.vertices[b].pos[1], irisPrim.vertices[b].pos[2]);
            if (QVector3D::dotProduct(QVector3D::crossProduct(pa - irisCenter, pb - irisCenter), eyeN) >= 0.0f) {
                irisPrim.indices.push_back(icIdx); irisPrim.indices.push_back(a); irisPrim.indices.push_back(b);
            } else {
                irisPrim.indices.push_back(icIdx); irisPrim.indices.push_back(b); irisPrim.indices.push_back(a);
            }
        }

        /* 3. Sculpted 3D winged upper eyelash arch ribbon (+0.0086*H) — t=0 inner -> t=1 outer */
        std::vector<QVector3D> upPts, loPts, crPts, brPts;
        std::vector<float> upW, loW, crW, brW;
        constexpr int nSeg = 9;
        for (int i = 0; i < nSeg; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(nSeg - 1); // 0 inner -> 1 outer
            const float nx = s * (t * 2.0f - 1.0f);
            const float arch = std::sqrt(std::max(0.05f, 1.0f - nx * nx * 0.72f));
            const float wing = (t > 0.78f) ? ((t - 0.78f) * 0.42f) : 0.0f;
            upPts.push_back(eyeOrigin
                + eRight * (nx * (eyeHW * (1.06f + wing)))
                + eUp * (eyeHH * arch + 0.0005f * hf.H)
                + eyeN * ((0.0084f + 0.0018f * (1.0f - nx * nx)) * hf.H));
            upW.push_back((0.0029f + 0.0028f * std::sin(t * kPi * 0.85f)) * hf.H * (0.85f + 0.25f * hf.eyeScale));

            loPts.push_back(eyeOrigin
                + eRight * (nx * eyeHW * 0.88f)
                - eUp * (eyeHH * arch * 0.94f)
                + eyeN * ((0.0076f + 0.0016f * (1.0f - nx * nx)) * hf.H));
            loW.push_back(0.0009f * hf.H);

            crPts.push_back(eyeOrigin
                + eRight * (nx * eyeHW * 0.90f)
                + eUp * (eyeHH * arch + 0.0052f * hf.H * hf.eyeScale)
                + eyeN * ((0.0080f + 0.0014f * (1.0f - nx * nx)) * hf.H));
            crW.push_back(0.00065f * hf.H);

            const float browDip = std::tan(hf.browAngleRad) * (t - 0.5f) * eyeHW * 1.4f;
            brPts.push_back(eyeOrigin
                + eRight * (nx * eyeHW * 1.04f)
                + eUp * (eyeHH * 1.46f + 0.0068f * hf.H + browDip)
                + eyeN * ((0.0096f + 0.0014f * (1.0f - nx * nx)) * hf.H));
            brW.push_back((0.0012f + 0.0020f * hf.browThick) * hf.H * (1.05f - 0.35f * t));
        }

        appendRibbonStripWithMorphs(lashBrowPrim, upPts, upW, eyeN, eUp, headJoint, 9, 3, s, hf.H, hf.eyeScale);
        appendRibbonStripWithMorphs(lashBrowPrim, loPts, loW, eyeN, eUp, headJoint, 9, 4, s, hf.H, hf.eyeScale);
        appendRibbonStripWithMorphs(lashBrowPrim, crPts, crW, eyeN, eUp, headJoint, 9, 5, s, hf.H, hf.eyeScale);
        appendRibbonStripWithMorphs(lashBrowPrim, brPts, brW, eyeN, eUp, headJoint, 9, 6, s, hf.H, hf.eyeScale);
    }

    /* 4. Sculpted 3D Anime Mouth Line driven by all 18 morph targets */
    {
        const float vMouth = hf.eyeCenterV + 0.195f;
        QVector3D mNorm;
        const QVector3D mCenter = evalHeadPoint(hf, 0.5f, vMouth, &mNorm);
        const QVector3D mOut = QVector3D(0.0f, 0.0f, 1.0f);
        std::vector<QVector3D> mPts;
        std::vector<float> mW;
        const float halfMouth = (0.011f + 0.013f * hf.mouthW) * hf.H;
        constexpr int mSeg = 7;
        for (int i = 0; i < mSeg; ++i) {
            const float t = (static_cast<float>(i) / static_cast<float>(mSeg - 1)) * 2.0f - 1.0f;
            const float smile = (1.0f - t * t) * (-0.0018f * hf.H);
            mPts.push_back(mCenter + QVector3D(t * halfMouth, smile, (0.0038f + 0.0016f * (1.0f - t * t)) * hf.H));
            mW.push_back((0.00095f + 0.00055f * hf.lipFull) * hf.H * (1.0f - 0.3f * std::abs(t)));
        }
        appendRibbonStripWithMorphs(lashBrowPrim, mPts, mW, mOut, QVector3D(0.0f, 1.0f, 0.0f), headJoint, 9, 7, 0.0f, hf.H, hf.eyeScale);
    }

    for (int ti = 0; ti < kExprCount; ++ti) {
        VrmExpressionPreset ep;
        ep.presetName = QString::fromLatin1(kExprNames[ti]);
        ep.binds.append(VrmMorphBind{meshIdx, ti, 1.0f});
        expressionsOut.append(ep);
    }
}

/* Full rounded anime hair volume shell with clear forehead hairline and clean crown pole winding */
void appendHairVolumeShell(
    VrmPrimitive &hairPrim,
    const QVector3D &headCenter,
    float rx,
    float ry,
    float rz,
    float hairVol,
    std::uint16_t headJoint,
    std::uint32_t hairMatId)
{
    const int stacks = 28;
    const int slices = 38;
    const std::uint32_t baseIdx = static_cast<std::uint32_t>(hairPrim.vertices.size());
    const float vScale = 1.08f + 0.08f * hairVol;

    for (int st = 0; st <= stacks; ++st) {
        const float v = static_cast<float>(st) / static_cast<float>(stacks);
        for (int sl = 0; sl <= slices; ++sl) {
            const float u = static_cast<float>(sl) / static_cast<float>(slices);
            const float phi = (u - 0.5f) * 2.0f * kPi;
            const float sinP = std::sin(phi);
            const float cosP = std::cos(phi);

            const float frontFactor = std::max(0.0f, cosP);
            /* Sit cleanly at upper forehead (0.40*PI = 72°) above eyes/brows while wrapping full nape (0.86*PI) */
            const float maxTheta = kPi * (0.86f - 0.46f * frontFactor);
            const float theta = v * maxTheta;
            const float sinT = std::sin(theta);
            const float cosT = std::cos(theta);

            const QVector3D p = headCenter + QVector3D(
                rx * vScale * sinT * sinP,
                ry * (vScale - 0.02f) * cosT + 0.012f,
                rz * vScale * sinT * cosP - 0.010f);
            const QVector3D n = (p - headCenter).normalized();
            hairPrim.vertices.push_back(makeVert(p, n, u, v, headJoint, hairMatId));
        }
    }
    const int stride = slices + 1;
    for (int st = 0; st < stacks; ++st) {
        for (int sl = 0; sl < slices; ++sl) {
            const std::uint32_t a = baseIdx + static_cast<std::uint32_t>(st * stride + sl);
            const std::uint32_t b = a + 1u;
            const std::uint32_t c = a + static_cast<std::uint32_t>(stride);
            const std::uint32_t d = c + 1u;
            const QVector3D pa(hairPrim.vertices[a].pos[0], hairPrim.vertices[a].pos[1], hairPrim.vertices[a].pos[2]);
            const QVector3D pb(hairPrim.vertices[b].pos[0], hairPrim.vertices[b].pos[1], hairPrim.vertices[b].pos[2]);
            const QVector3D pc(hairPrim.vertices[c].pos[0], hairPrim.vertices[c].pos[1], hairPrim.vertices[c].pos[2]);
            const QVector3D refN(hairPrim.vertices[a].normal[0], hairPrim.vertices[a].normal[1], hairPrim.vertices[a].normal[2]);
            if (st == 0) {
                const QVector3D pd(hairPrim.vertices[d].pos[0], hairPrim.vertices[d].pos[1], hairPrim.vertices[d].pos[2]);
                const QVector3D triN = QVector3D::crossProduct(pc - pa, pd - pa);
                if (QVector3D::dotProduct(triN, refN) >= 0.0f) {
                    hairPrim.indices.push_back(a); hairPrim.indices.push_back(c); hairPrim.indices.push_back(d);
                } else {
                    hairPrim.indices.push_back(a); hairPrim.indices.push_back(d); hairPrim.indices.push_back(c);
                }
            } else {
                const QVector3D triN = QVector3D::crossProduct(pb - pa, pc - pa);
                if (QVector3D::dotProduct(triN, refN) >= 0.0f) {
                    hairPrim.indices.push_back(a); hairPrim.indices.push_back(b); hairPrim.indices.push_back(c);
                    hairPrim.indices.push_back(b); hairPrim.indices.push_back(d); hairPrim.indices.push_back(c);
                } else {
                    hairPrim.indices.push_back(a); hairPrim.indices.push_back(c); hairPrim.indices.push_back(b);
                    hairPrim.indices.push_back(b); hairPrim.indices.push_back(c); hairPrim.indices.push_back(d);
                }
            }
        }
    }
}

} // namespace

bool AnimeCharacterBuilder::isAnimeBuiltinUri(const QString &uri)
{
    return uri.trimmed().startsWith(QLatin1String("builtin://anime"), Qt::CaseInsensitive);
}

QStringList AnimeCharacterBuilder::presetNames()
{
    return {
        QStringLiteral("shonen_hero"),
        QStringLiteral("shojo_lead"),
        QStringLiteral("ronin"),
        QStringLiteral("cyber_rival"),
        QStringLiteral("chibi_mascot"),
        QStringLiteral("seinen_detective"),
        QStringLiteral("noir_antagonist")
    };
}

QStringList AnimeCharacterBuilder::supportedExpressions()
{
    QStringList out;
    out.reserve(kExprCount);
    for (int i = 0; i < kExprCount; ++i) {
        out.append(QString::fromLatin1(kExprNames[i]));
    }
    return out;
}

QString AnimeCharacterBuilder::hairStyleId(AnimeHairStyle s)
{
    switch (s) {
    case AnimeHairStyle::SpikyShonen:   return QStringLiteral("spiky_shonen");
    case AnimeHairStyle::LongStraight:  return QStringLiteral("long_straight");
    case AnimeHairStyle::BobCut:        return QStringLiteral("bob_cut");
    case AnimeHairStyle::TwinTails:     return QStringLiteral("twin_tails");
    case AnimeHairStyle::Ponytail:      return QStringLiteral("ponytail");
    case AnimeHairStyle::WolfCutSeinen: return QStringLiteral("wolf_cut_seinen");
    case AnimeHairStyle::SamuraiTopknot:return QStringLiteral("samurai_topknot");
    case AnimeHairStyle::ShortCrop:     return QStringLiteral("short_crop");
    }
    return QStringLiteral("spiky_shonen");
}

AnimeHairStyle AnimeCharacterBuilder::parseHairStyle(const QString &id)
{
    const QString k = id.trimmed().toLower();
    if (k.contains(QLatin1String("long"))) return AnimeHairStyle::LongStraight;
    if (k.contains(QLatin1String("bob"))) return AnimeHairStyle::BobCut;
    if (k.contains(QLatin1String("twin"))) return AnimeHairStyle::TwinTails;
    if (k.contains(QLatin1String("pony"))) return AnimeHairStyle::Ponytail;
    if (k.contains(QLatin1String("wolf"))) return AnimeHairStyle::WolfCutSeinen;
    if (k.contains(QLatin1String("topknot")) || k.contains(QLatin1String("knot"))) return AnimeHairStyle::SamuraiTopknot;
    if (k.contains(QLatin1String("short")) || k.contains(QLatin1String("crop"))) return AnimeHairStyle::ShortCrop;
    return AnimeHairStyle::SpikyShonen;
}

QString AnimeCharacterBuilder::bangStyleId(AnimeBangStyle s)
{
    switch (s) {
    case AnimeBangStyle::Swept:        return QStringLiteral("swept");
    case AnimeBangStyle::FullFringe:   return QStringLiteral("full_fringe");
    case AnimeBangStyle::CenterPart:   return QStringLiteral("center_part");
    case AnimeBangStyle::CurtainBangs: return QStringLiteral("curtain_bangs");
    case AnimeBangStyle::HimeCut:      return QStringLiteral("hime_cut");
    }
    return QStringLiteral("swept");
}

AnimeBangStyle AnimeCharacterBuilder::parseBangStyle(const QString &id)
{
    const QString k = id.trimmed().toLower();
    if (k.contains(QLatin1String("full")) || k.contains(QLatin1String("fringe"))) return AnimeBangStyle::FullFringe;
    if (k.contains(QLatin1String("center")) || k.contains(QLatin1String("part"))) return AnimeBangStyle::CenterPart;
    if (k.contains(QLatin1String("curtain"))) return AnimeBangStyle::CurtainBangs;
    if (k.contains(QLatin1String("hime"))) return AnimeBangStyle::HimeCut;
    return AnimeBangStyle::Swept;
}

QString AnimeCharacterBuilder::outfitStyleId(AnimeOutfitStyle s)
{
    switch (s) {
    case AnimeOutfitStyle::SchoolBlazer:        return QStringLiteral("school_blazer");
    case AnimeOutfitStyle::ActionHoodie:        return QStringLiteral("action_hoodie");
    case AnimeOutfitStyle::SamuraiHaori:        return QStringLiteral("samurai_haori");
    case AnimeOutfitStyle::CyberJacket:         return QStringLiteral("cyber_jacket");
    case AnimeOutfitStyle::DetectiveTrenchcoat: return QStringLiteral("detective_trenchcoat");
    case AnimeOutfitStyle::TacticalArmor:       return QStringLiteral("tactical_armor");
    }
    return QStringLiteral("action_hoodie");
}

AnimeOutfitStyle AnimeCharacterBuilder::parseOutfitStyle(const QString &id)
{
    const QString k = id.trimmed().toLower();
    if (k.contains(QLatin1String("school")) || k.contains(QLatin1String("blazer"))) return AnimeOutfitStyle::SchoolBlazer;
    if (k.contains(QLatin1String("samurai")) || k.contains(QLatin1String("haori"))) return AnimeOutfitStyle::SamuraiHaori;
    if (k.contains(QLatin1String("cyber"))) return AnimeOutfitStyle::CyberJacket;
    if (k.contains(QLatin1String("trench")) || k.contains(QLatin1String("detective"))) return AnimeOutfitStyle::DetectiveTrenchcoat;
    if (k.contains(QLatin1String("tactical")) || k.contains(QLatin1String("armor"))) return AnimeOutfitStyle::TacticalArmor;
    return AnimeOutfitStyle::ActionHoodie;
}

QString AnimeCharacterBuilder::scarStyleId(AnimeScarStyle s)
{
    switch (s) {
    case AnimeScarStyle::None:           return QStringLiteral("none");
    case AnimeScarStyle::CheekCross:     return QStringLiteral("cheek_cross");
    case AnimeScarStyle::EyeSlash:       return QStringLiteral("eye_slash");
    case AnimeScarStyle::BridgeBandage:  return QStringLiteral("bridge_bandage");
    }
    return QStringLiteral("none");
}

AnimeScarStyle AnimeCharacterBuilder::parseScarStyle(const QString &id)
{
    const QString k = id.trimmed().toLower();
    if (k.contains(QLatin1String("cross")) || k.contains(QLatin1String("cheek"))) return AnimeScarStyle::CheekCross;
    if (k.contains(QLatin1String("slash")) || k.contains(QLatin1String("eye"))) return AnimeScarStyle::EyeSlash;
    if (k.contains(QLatin1String("band"))) return AnimeScarStyle::BridgeBandage;
    return AnimeScarStyle::None;
}

AnimeParametricParams AnimeCharacterBuilder::presetParams(const QString &presetName)
{
    const QString k = presetName.trimmed().toLower();
    AnimeParametricParams p;
    if (k == QLatin1String("shojo_lead")) {
        p.presetName = QStringLiteral("shojo_lead");
        p.heightScale = 0.96f;
        p.headRatio = 1.04f;
        p.shoulderWidth = 0.88f;
        p.waistTaper = 0.72f;
        p.hipWidth = 1.08f;
        p.eyeScale = 1.18f;
        p.eyeTiltDeg = -4.0f;
        p.irisScale = 1.08f;
        p.jawSharpness = 0.62f;
        p.browThickness = 0.35f;
        p.hairStyle = AnimeHairStyle::LongStraight;
        p.bangStyle = AnimeBangStyle::FullFringe;
        p.hairLength = 1.18f;
        p.outfitStyle = AnimeOutfitStyle::SchoolBlazer;
        p.useSkirt = true;
        p.hasEarrings = true;
        p.skinColor = QColor(255, 237, 228);
        p.hairColor = QColor(112, 68, 64);
        p.hairHighlightColor = QColor(168, 114, 102);
        p.eyeColor = QColor(56, 128, 228);
        p.outfitPrimaryColor = QColor(42, 56, 88);
        p.outfitSecondaryColor = QColor(220, 62, 88);
        p.outfitBottomColor = QColor(56, 68, 104);
        return p;
    }
    if (k == QLatin1String("ronin")) {
        p.presetName = QStringLiteral("ronin");
        p.heightScale = 1.06f;
        p.headRatio = 0.94f;
        p.shoulderWidth = 1.10f;
        p.bodyMusculature = 0.68f;
        p.eyeScale = 0.88f;
        p.eyeTiltDeg = 7.5f;
        p.jawSharpness = 0.78f;
        p.browThickness = 0.72f;
        p.hairStyle = AnimeHairStyle::Ponytail;
        p.bangStyle = AnimeBangStyle::CenterPart;
        p.hairLength = 1.12f;
        p.outfitStyle = AnimeOutfitStyle::SamuraiHaori;
        p.useSkirt = false;
        p.hasHeadband = true;
        p.scarStyle = AnimeScarStyle::CheekCross;
        p.skinColor = QColor(248, 224, 206);
        p.hairColor = QColor(26, 28, 36);
        p.hairHighlightColor = QColor(68, 76, 98);
        p.eyeColor = QColor(112, 148, 168);
        p.outfitPrimaryColor = QColor(48, 62, 78);
        p.outfitSecondaryColor = QColor(186, 148, 68);
        p.outfitBottomColor = QColor(26, 32, 44);
        return p;
    }
    if (k == QLatin1String("cyber_rival")) {
        p.presetName = QStringLiteral("cyber_rival");
        p.heightScale = 1.02f;
        p.headRatio = 0.98f;
        p.shoulderWidth = 1.02f;
        p.eyeScale = 1.02f;
        p.eyeTiltDeg = 6.0f;
        p.jawSharpness = 0.70f;
        p.hairStyle = AnimeHairStyle::BobCut;
        p.bangStyle = AnimeBangStyle::Swept;
        p.hairLength = 0.92f;
        p.outfitStyle = AnimeOutfitStyle::CyberJacket;
        p.useSkirt = false;
        p.skinColor = QColor(250, 232, 224);
        p.hairColor = QColor(178, 184, 212);
        p.hairHighlightColor = QColor(220, 228, 248);
        p.eyeColor = QColor(34, 197, 148);
        p.outfitPrimaryColor = QColor(50, 60, 82);
        p.outfitSecondaryColor = QColor(56, 189, 248);
        p.outfitBottomColor = QColor(28, 32, 44);
        return p;
    }
    if (k == QLatin1String("chibi_mascot")) {
        p.presetName = QStringLiteral("chibi_mascot");
        p.heightScale = 0.78f;
        p.headRatio = 1.40f;
        p.shoulderWidth = 0.86f;
        p.limbLength = 0.84f;
        p.eyeScale = 1.30f;
        p.eyeTiltDeg = -5.0f;
        p.irisScale = 1.14f;
        p.jawSharpness = 0.30f;
        p.hairStyle = AnimeHairStyle::TwinTails;
        p.bangStyle = AnimeBangStyle::FullFringe;
        p.hairLength = 1.05f;
        p.hasAhoge = true;
        p.outfitStyle = AnimeOutfitStyle::SchoolBlazer;
        p.useSkirt = true;
        p.skinColor = QColor(255, 238, 226);
        p.hairColor = QColor(226, 118, 96);
        p.hairHighlightColor = QColor(250, 178, 152);
        p.eyeColor = QColor(236, 168, 42);
        p.outfitPrimaryColor = QColor(62, 76, 116);
        p.outfitSecondaryColor = QColor(244, 184, 62);
        p.outfitBottomColor = QColor(44, 56, 88);
        return p;
    }
    if (k == QLatin1String("seinen_detective")) {
        p.presetName = QStringLiteral("seinen_detective");
        p.heightScale = 1.07f;
        p.headRatio = 0.92f;
        p.shoulderWidth = 1.04f;
        p.bodyMusculature = 0.56f;
        p.jawSharpness = 0.82f;
        p.chinLength = 0.65f;
        p.noseBridgeHeight = 0.78f;
        p.noseTipLength = 0.72f;
        p.eyeScale = 0.86f;
        p.eyeTiltDeg = 5.5f;
        p.irisScale = 0.92f;
        p.browThickness = 0.62f;
        p.browAngleDeg = 4.0f;
        p.underEyeFatigue = 0.48f;
        p.hairStyle = AnimeHairStyle::WolfCutSeinen;
        p.bangStyle = AnimeBangStyle::CurtainBangs;
        p.hairLength = 1.08f;
        p.outfitStyle = AnimeOutfitStyle::DetectiveTrenchcoat;
        p.hasGlasses = true;
        p.skinColor = QColor(248, 228, 214);
        p.hairColor = QColor(29, 34, 48);
        p.hairHighlightColor = QColor(88, 98, 126);
        p.eyeColor = QColor(92, 118, 148);
        p.outfitPrimaryColor = QColor(66, 76, 98);
        p.outfitSecondaryColor = QColor(172, 46, 62);
        p.outfitBottomColor = QColor(36, 40, 52);
        return p;
    }
    if (k == QLatin1String("noir_antagonist")) {
        p.presetName = QStringLiteral("noir_antagonist");
        p.heightScale = 1.10f;
        p.headRatio = 0.91f;
        p.shoulderWidth = 1.12f;
        p.bodyMusculature = 0.74f;
        p.jawSharpness = 0.85f;
        p.chinLength = 0.68f;
        p.noseBridgeHeight = 0.82f;
        p.eyeScale = 0.84f;
        p.eyeTiltDeg = 8.5f;
        p.irisScale = 0.88f;
        p.browThickness = 0.68f;
        p.browAngleDeg = 7.0f;
        p.scarStyle = AnimeScarStyle::EyeSlash;
        p.hairStyle = AnimeHairStyle::LongStraight;
        p.bangStyle = AnimeBangStyle::CenterPart;
        p.hairLength = 1.24f;
        p.outfitStyle = AnimeOutfitStyle::TacticalArmor;
        p.hasCape = true;
        p.skinColor = QColor(244, 226, 220);
        p.hairColor = QColor(210, 216, 228);
        p.hairHighlightColor = QColor(246, 248, 255);
        p.eyeColor = QColor(204, 42, 58);
        p.outfitPrimaryColor = QColor(72, 82, 104);
        p.outfitSecondaryColor = QColor(202, 158, 68);
        p.outfitBottomColor = QColor(32, 36, 48);
        return p;
    }

    p.presetName = QStringLiteral("shonen_hero");
    p.heightScale = 1.02f;
    p.headRatio = 1.0f;
    p.shoulderWidth = 1.05f;
    p.bodyMusculature = 0.52f;
    p.eyeScale = 1.08f;
    p.eyeTiltDeg = 4.5f;
    p.jawSharpness = 0.68f;
    p.hairStyle = AnimeHairStyle::SpikyShonen;
    p.bangStyle = AnimeBangStyle::Swept;
    p.hairLength = 1.0f;
    p.hasAhoge = true;
    p.hasScarf = true;
    p.outfitStyle = AnimeOutfitStyle::ActionHoodie;
    p.useSkirt = false;
    p.skinColor = QColor(253, 232, 220);
    p.hairColor = QColor(34, 42, 74);
    p.hairHighlightColor = QColor(86, 108, 168);
    p.eyeColor = QColor(218, 64, 64);
    p.outfitPrimaryColor = QColor(228, 233, 242);
    p.outfitSecondaryColor = QColor(216, 48, 64);
    p.outfitBottomColor = QColor(34, 40, 56);
    return p;
}

AnimeParametricParams AnimeCharacterBuilder::blendArchetypes(
    const AnimeParametricParams &a,
    const AnimeParametricParams &b,
    const AnimeParametricParams &c,
    float wa,
    float wb,
    float wc)
{
    const float sum = std::max(1e-5f, std::max(0.0f, wa) + std::max(0.0f, wb) + std::max(0.0f, wc));
    const float na = std::max(0.0f, wa) / sum;
    const float nb = std::max(0.0f, wb) / sum;
    const float nc = std::max(0.0f, wc) / sum;
    auto mix = [na, nb, nc](float va, float vb, float vc) { return va * na + vb * nb + vc * nc; };

    const AnimeParametricParams &dom = (na >= nb && na >= nc) ? a : ((nb >= nc) ? b : c);
    AnimeParametricParams out = dom;
    out.presetName = QStringLiteral("custom_dna");
    out.heightScale = mix(a.heightScale, b.heightScale, c.heightScale);
    out.headRatio = mix(a.headRatio, b.headRatio, c.headRatio);
    out.shoulderWidth = mix(a.shoulderWidth, b.shoulderWidth, c.shoulderWidth);
    out.limbLength = mix(a.limbLength, b.limbLength, c.limbLength);
    out.bodyMusculature = mix(a.bodyMusculature, b.bodyMusculature, c.bodyMusculature);
    out.waistTaper = mix(a.waistTaper, b.waistTaper, c.waistTaper);
    out.chestDepth = mix(a.chestDepth, b.chestDepth, c.chestDepth);
    out.hipWidth = mix(a.hipWidth, b.hipWidth, c.hipWidth);
    out.headWidth = mix(a.headWidth, b.headWidth, c.headWidth);
    out.headLength = mix(a.headLength, b.headLength, c.headLength);
    out.chinLength = mix(a.chinLength, b.chinLength, c.chinLength);
    out.cheekboneFullness = mix(a.cheekboneFullness, b.cheekboneFullness, c.cheekboneFullness);
    out.foreheadHeight = mix(a.foreheadHeight, b.foreheadHeight, c.foreheadHeight);
    out.noseBridgeHeight = mix(a.noseBridgeHeight, b.noseBridgeHeight, c.noseBridgeHeight);
    out.noseTipLength = mix(a.noseTipLength, b.noseTipLength, c.noseTipLength);
    out.mouthWidth = mix(a.mouthWidth, b.mouthWidth, c.mouthWidth);
    out.lipFullness = mix(a.lipFullness, b.lipFullness, c.lipFullness);
    out.earSize = mix(a.earSize, b.earSize, c.earSize);
    out.jawSharpness = mix(a.jawSharpness, b.jawSharpness, c.jawSharpness);
    out.eyeScale = mix(a.eyeScale, b.eyeScale, c.eyeScale);
    out.eyeTiltDeg = mix(a.eyeTiltDeg, b.eyeTiltDeg, c.eyeTiltDeg);
    out.eyeSpacing = mix(a.eyeSpacing, b.eyeSpacing, c.eyeSpacing);
    out.eyeHeight = mix(a.eyeHeight, b.eyeHeight, c.eyeHeight);
    out.irisScale = mix(a.irisScale, b.irisScale, c.irisScale);
    out.browThickness = mix(a.browThickness, b.browThickness, c.browThickness);
    out.browAngleDeg = mix(a.browAngleDeg, b.browAngleDeg, c.browAngleDeg);
    out.underEyeFatigue = mix(a.underEyeFatigue, b.underEyeFatigue, c.underEyeFatigue);
    out.hairLength = mix(a.hairLength, b.hairLength, c.hairLength);
    out.hairVolume = mix(a.hairVolume, b.hairVolume, c.hairVolume);
    out.skinColor = blendColor(a.skinColor, b.skinColor, c.skinColor, na, nb, nc);
    out.hairColor = blendColor(a.hairColor, b.hairColor, c.hairColor, na, nb, nc);
    out.hairHighlightColor = blendColor(a.hairHighlightColor, b.hairHighlightColor, c.hairHighlightColor, na, nb, nc);
    out.eyeColor = blendColor(a.eyeColor, b.eyeColor, c.eyeColor, na, nb, nc);
    out.outfitPrimaryColor = blendColor(a.outfitPrimaryColor, b.outfitPrimaryColor, c.outfitPrimaryColor, na, nb, nc);
    out.outfitSecondaryColor = blendColor(a.outfitSecondaryColor, b.outfitSecondaryColor, c.outfitSecondaryColor, na, nb, nc);
    out.outfitBottomColor = blendColor(a.outfitBottomColor, b.outfitBottomColor, c.outfitBottomColor, na, nb, nc);
    return out;
}

AnimeParametricParams AnimeCharacterBuilder::fromUri(const QString &uri)
{
    const QUrl url(uri.trimmed());
    QString pathPart = url.path();
    if (pathPart.startsWith(QLatin1Char('/'))) pathPart.remove(0, 1);
    const QString preset = pathPart.isEmpty() ? QStringLiteral("shonen_hero") : pathPart;
    AnimeParametricParams p = presetParams(preset);
    if (!pathPart.isEmpty()) p.presetName = pathPart;

    const QUrlQuery q(url);
    auto readFloat = [&](const QString &key, float &dst, float lo, float hi) {
        if (q.hasQueryItem(key)) {
            bool ok = false;
            const float v = q.queryItemValue(key).toFloat(&ok);
            if (ok) dst = std::clamp(v, lo, hi);
        }
    };
    auto readBool = [&](const QString &key, bool &dst) {
        if (q.hasQueryItem(key)) dst = (q.queryItemValue(key) == QLatin1String("1"));
    };
    auto readColor = [&](const QString &key, QColor &dst) {
        if (q.hasQueryItem(key)) {
            const QColor c(q.queryItemValue(key));
            if (c.isValid()) dst = c;
        }
    };

    readFloat(QStringLiteral("height"), p.heightScale, 0.72f, 1.18f);
    readFloat(QStringLiteral("headRatio"), p.headRatio, 0.86f, 1.48f);
    readFloat(QStringLiteral("shoulder"), p.shoulderWidth, 0.80f, 1.25f);
    readFloat(QStringLiteral("limb"), p.limbLength, 0.80f, 1.20f);
    readFloat(QStringLiteral("muscle"), p.bodyMusculature, 0.0f, 1.0f);
    readFloat(QStringLiteral("waist"), p.waistTaper, 0.0f, 1.0f);
    readFloat(QStringLiteral("chestD"), p.chestDepth, 0.2f, 1.0f);
    readFloat(QStringLiteral("hipW"), p.hipWidth, 0.82f, 1.24f);
    readFloat(QStringLiteral("headW"), p.headWidth, 0.85f, 1.18f);
    readFloat(QStringLiteral("headL"), p.headLength, 0.85f, 1.18f);
    readFloat(QStringLiteral("chinL"), p.chinLength, 0.0f, 1.0f);
    readFloat(QStringLiteral("cheek"), p.cheekboneFullness, 0.0f, 1.0f);
    readFloat(QStringLiteral("forehead"), p.foreheadHeight, 0.0f, 1.0f);
    readFloat(QStringLiteral("noseB"), p.noseBridgeHeight, 0.0f, 1.0f);
    readFloat(QStringLiteral("noseT"), p.noseTipLength, 0.0f, 1.0f);
    readFloat(QStringLiteral("mouthW"), p.mouthWidth, 0.2f, 1.0f);
    readFloat(QStringLiteral("lipF"), p.lipFullness, 0.0f, 1.0f);
    readFloat(QStringLiteral("earS"), p.earSize, 0.70f, 1.45f);
    readFloat(QStringLiteral("eyeScale"), p.eyeScale, 0.72f, 1.38f);
    readFloat(QStringLiteral("eyeTilt"), p.eyeTiltDeg, -14.0f, 14.0f);
    readFloat(QStringLiteral("eyeSep"), p.eyeSpacing, 0.82f, 1.22f);
    readFloat(QStringLiteral("eyeH"), p.eyeHeight, 0.0f, 1.0f);
    readFloat(QStringLiteral("irisS"), p.irisScale, 0.70f, 1.32f);
    readFloat(QStringLiteral("browT"), p.browThickness, 0.2f, 1.0f);
    readFloat(QStringLiteral("browA"), p.browAngleDeg, -14.0f, 14.0f);
    readFloat(QStringLiteral("fatigue"), p.underEyeFatigue, 0.0f, 1.0f);
    readFloat(QStringLiteral("jaw"), p.jawSharpness, 0.20f, 0.90f);
    readFloat(QStringLiteral("hairLen"), p.hairLength, 0.65f, 1.45f);
    readFloat(QStringLiteral("hairVol"), p.hairVolume, 0.75f, 1.40f);
    if (q.hasQueryItem(QStringLiteral("hairStyle"))) p.hairStyle = parseHairStyle(q.queryItemValue(QStringLiteral("hairStyle")));
    if (q.hasQueryItem(QStringLiteral("bangStyle"))) p.bangStyle = parseBangStyle(q.queryItemValue(QStringLiteral("bangStyle")));
    if (q.hasQueryItem(QStringLiteral("outfit"))) p.outfitStyle = parseOutfitStyle(q.queryItemValue(QStringLiteral("outfit")));
    if (q.hasQueryItem(QStringLiteral("scar"))) p.scarStyle = parseScarStyle(q.queryItemValue(QStringLiteral("scar")));
    readBool(QStringLiteral("skirt"), p.useSkirt);
    readBool(QStringLiteral("ahoge"), p.hasAhoge);
    readBool(QStringLiteral("glasses"), p.hasGlasses);
    readBool(QStringLiteral("scarf"), p.hasScarf);
    readBool(QStringLiteral("headband"), p.hasHeadband);
    readBool(QStringLiteral("earrings"), p.hasEarrings);
    readBool(QStringLiteral("cape"), p.hasCape);
    readColor(QStringLiteral("skin"), p.skinColor);
    readColor(QStringLiteral("hair"), p.hairColor);
    readColor(QStringLiteral("hairHi"), p.hairHighlightColor);
    readColor(QStringLiteral("eye"), p.eyeColor);
    readColor(QStringLiteral("primary"), p.outfitPrimaryColor);
    readColor(QStringLiteral("secondary"), p.outfitSecondaryColor);
    readColor(QStringLiteral("bottom"), p.outfitBottomColor);
    return p;
}

QString AnimeCharacterBuilder::toUri(const AnimeParametricParams &p)
{
    QUrl url;
    url.setScheme(QStringLiteral("builtin"));
    url.setHost(QStringLiteral("anime"));
    url.setPath(QStringLiteral("/") + (p.presetName.isEmpty() ? QStringLiteral("custom") : p.presetName));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("height"), QString::number(p.heightScale, 'f', 2));
    q.addQueryItem(QStringLiteral("headRatio"), QString::number(p.headRatio, 'f', 2));
    q.addQueryItem(QStringLiteral("shoulder"), QString::number(p.shoulderWidth, 'f', 2));
    q.addQueryItem(QStringLiteral("limb"), QString::number(p.limbLength, 'f', 2));
    q.addQueryItem(QStringLiteral("muscle"), QString::number(p.bodyMusculature, 'f', 2));
    q.addQueryItem(QStringLiteral("waist"), QString::number(p.waistTaper, 'f', 2));
    q.addQueryItem(QStringLiteral("chestD"), QString::number(p.chestDepth, 'f', 2));
    q.addQueryItem(QStringLiteral("hipW"), QString::number(p.hipWidth, 'f', 2));
    q.addQueryItem(QStringLiteral("headW"), QString::number(p.headWidth, 'f', 2));
    q.addQueryItem(QStringLiteral("headL"), QString::number(p.headLength, 'f', 2));
    q.addQueryItem(QStringLiteral("chinL"), QString::number(p.chinLength, 'f', 2));
    q.addQueryItem(QStringLiteral("cheek"), QString::number(p.cheekboneFullness, 'f', 2));
    q.addQueryItem(QStringLiteral("forehead"), QString::number(p.foreheadHeight, 'f', 2));
    q.addQueryItem(QStringLiteral("noseB"), QString::number(p.noseBridgeHeight, 'f', 2));
    q.addQueryItem(QStringLiteral("noseT"), QString::number(p.noseTipLength, 'f', 2));
    q.addQueryItem(QStringLiteral("mouthW"), QString::number(p.mouthWidth, 'f', 2));
    q.addQueryItem(QStringLiteral("lipF"), QString::number(p.lipFullness, 'f', 2));
    q.addQueryItem(QStringLiteral("earS"), QString::number(p.earSize, 'f', 2));
    q.addQueryItem(QStringLiteral("eyeScale"), QString::number(p.eyeScale, 'f', 2));
    q.addQueryItem(QStringLiteral("eyeTilt"), QString::number(p.eyeTiltDeg, 'f', 1));
    q.addQueryItem(QStringLiteral("eyeSep"), QString::number(p.eyeSpacing, 'f', 2));
    q.addQueryItem(QStringLiteral("eyeH"), QString::number(p.eyeHeight, 'f', 2));
    q.addQueryItem(QStringLiteral("irisS"), QString::number(p.irisScale, 'f', 2));
    q.addQueryItem(QStringLiteral("browT"), QString::number(p.browThickness, 'f', 2));
    q.addQueryItem(QStringLiteral("browA"), QString::number(p.browAngleDeg, 'f', 1));
    q.addQueryItem(QStringLiteral("fatigue"), QString::number(p.underEyeFatigue, 'f', 2));
    q.addQueryItem(QStringLiteral("jaw"), QString::number(p.jawSharpness, 'f', 2));
    q.addQueryItem(QStringLiteral("hairStyle"), hairStyleId(p.hairStyle));
    q.addQueryItem(QStringLiteral("bangStyle"), bangStyleId(p.bangStyle));
    q.addQueryItem(QStringLiteral("hairLen"), QString::number(p.hairLength, 'f', 2));
    q.addQueryItem(QStringLiteral("hairVol"), QString::number(p.hairVolume, 'f', 2));
    q.addQueryItem(QStringLiteral("outfit"), outfitStyleId(p.outfitStyle));
    q.addQueryItem(QStringLiteral("scar"), scarStyleId(p.scarStyle));
    q.addQueryItem(QStringLiteral("skirt"), p.useSkirt ? QStringLiteral("1") : QStringLiteral("0"));
    q.addQueryItem(QStringLiteral("ahoge"), p.hasAhoge ? QStringLiteral("1") : QStringLiteral("0"));
    q.addQueryItem(QStringLiteral("glasses"), p.hasGlasses ? QStringLiteral("1") : QStringLiteral("0"));
    q.addQueryItem(QStringLiteral("scarf"), p.hasScarf ? QStringLiteral("1") : QStringLiteral("0"));
    q.addQueryItem(QStringLiteral("headband"), p.hasHeadband ? QStringLiteral("1") : QStringLiteral("0"));
    q.addQueryItem(QStringLiteral("earrings"), p.hasEarrings ? QStringLiteral("1") : QStringLiteral("0"));
    q.addQueryItem(QStringLiteral("cape"), p.hasCape ? QStringLiteral("1") : QStringLiteral("0"));
    q.addQueryItem(QStringLiteral("skin"), p.skinColor.name(QColor::HexRgb));
    q.addQueryItem(QStringLiteral("hair"), p.hairColor.name(QColor::HexRgb));
    q.addQueryItem(QStringLiteral("hairHi"), p.hairHighlightColor.name(QColor::HexRgb));
    q.addQueryItem(QStringLiteral("eye"), p.eyeColor.name(QColor::HexRgb));
    q.addQueryItem(QStringLiteral("primary"), p.outfitPrimaryColor.name(QColor::HexRgb));
    q.addQueryItem(QStringLiteral("secondary"), p.outfitSecondaryColor.name(QColor::HexRgb));
    q.addQueryItem(QStringLiteral("bottom"), p.outfitBottomColor.name(QColor::HexRgb));
    url.setQuery(q);
    return url.toString();
}

VrmModel AnimeCharacterBuilder::buildFromUri(const QString &uri)
{
    return build(fromUri(uri));
}

VrmModel AnimeCharacterBuilder::build(const AnimeParametricParams &params)
{
    VrmModel model;
    model.valid = true;
    model.specVersion = VrmSpecVersion::Vrm1;
    model.sourcePath = toUri(params);
    model.title = QStringLiteral("Crow Character Forge (%1)").arg(params.presetName);
    model.contentSha256 = QString::fromLatin1(
        QCryptographicHash::hash(QStringLiteral("anime-v3|").toUtf8() + model.sourcePath.toUtf8(),
                                 QCryptographicHash::Sha256).toHex());
    model.normalizeFacingRotateY180 = false;

    /* Texture 0: 1024x1024 studio anime face skin atlas */
    VrmTexture faceTex;
    faceTex.name = QStringLiteral("AnimeFaceSkinAtlas");
    faceTex.imageRgba8 = generateAnimeFaceSkinAtlas(params);
    model.textures.push_back(std::move(faceTex));

    /* Texture 1: 512x512 ultra-crisp multi-stop jewel anime iris texture */
    VrmTexture irisTex;
    irisTex.name = QStringLiteral("AnimeJewelIrisTex");
    irisTex.imageRgba8 = generateAnimeIrisTexture(params.eyeColor);
    model.textures.push_back(std::move(irisTex));

    /* Materials 0..10 */
    VrmMaterial faceMat;
    faceMat.name = QStringLiteral("Anime_Face_Skin");
    faceMat.baseColor[0] = 1.0f; faceMat.baseColor[1] = 1.0f; faceMat.baseColor[2] = 1.0f; faceMat.baseColor[3] = 1.0f;
    faceMat.shadeColor[0] = 0.88f; faceMat.shadeColor[1] = 0.78f; faceMat.shadeColor[2] = 0.78f; faceMat.shadeColor[3] = 1.0f;
    faceMat.baseColorTextureIndex = 0;
    faceMat.isFaceMaterial = true;
    faceMat.isMToon = true;
    faceMat.role = VrmMaterialRole::FaceSkin;
    faceMat.outlineWidthFactor = 0.82f;

    VrmMaterial bodySkin;
    bodySkin.name = QStringLiteral("Anime_Body_Skin");
    setMatColors(bodySkin, params.skinColor, 0.82f, 0.04f);
    bodySkin.isMToon = true;
    bodySkin.role = VrmMaterialRole::BodySkin;
    bodySkin.outlineWidthFactor = 0.82f;

    VrmMaterial hairMat;
    hairMat.name = QStringLiteral("Anime_Hair");
    setMatColors(hairMat, params.hairColor, 0.64f, 0.08f);
    hairMat.isMToon = true;
    hairMat.role = VrmMaterialRole::Hair;
    hairMat.outlineWidthFactor = 0.90f;

    VrmMaterial outfitPrimMat;
    outfitPrimMat.name = QStringLiteral("Anime_Outfit_Primary");
    setMatColors(outfitPrimMat, params.outfitPrimaryColor, 0.68f, 0.06f);
    outfitPrimMat.isMToon = true;
    outfitPrimMat.role = VrmMaterialRole::BodyCloth;

    VrmMaterial outfitSecMat;
    outfitSecMat.name = QStringLiteral("Anime_Outfit_Secondary");
    setMatColors(outfitSecMat, params.outfitSecondaryColor, 0.72f, 0.05f);
    outfitSecMat.isMToon = true;
    outfitSecMat.role = VrmMaterialRole::BodyCloth;

    VrmMaterial outfitBotMat;
    outfitBotMat.name = QStringLiteral("Anime_Outfit_Bottom");
    setMatColors(outfitBotMat, params.outfitBottomColor, 0.65f, 0.06f);
    outfitBotMat.isMToon = true;
    outfitBotMat.role = VrmMaterialRole::BodyCloth;

    VrmMaterial shoesMat;
    shoesMat.name = QStringLiteral("Anime_Shoes");
    setMatColors(shoesMat, QColor(34, 34, 42), 0.60f, 0.04f);
    shoesMat.isMToon = true;
    shoesMat.role = VrmMaterialRole::BodyCloth;

    VrmMaterial scleraMat;
    scleraMat.name = QStringLiteral("Anime_Eye_Sclera");
    setMatColors(scleraMat, QColor(253, 253, 255), 0.88f, 0.04f);
    scleraMat.isMToon = true;
    scleraMat.role = VrmMaterialRole::EyeFeature;
    scleraMat.suppressOutline = true;
    scleraMat.outlineWidthFactor = 0.0f;
    scleraMat.doubleSided = true;

    VrmMaterial irisMat;
    irisMat.name = QStringLiteral("Anime_Eye_Iris");
    irisMat.baseColor[0] = 1.0f; irisMat.baseColor[1] = 1.0f; irisMat.baseColor[2] = 1.0f; irisMat.baseColor[3] = 1.0f;
    irisMat.shadeColor[0] = 0.90f; irisMat.shadeColor[1] = 0.92f; irisMat.shadeColor[2] = 0.98f; irisMat.shadeColor[3] = 1.0f;
    irisMat.baseColorTextureIndex = 1;
    irisMat.alphaMode = VrmAlphaMode::Mask;
    irisMat.alphaCutoff = 0.45f;
    irisMat.isMToon = true;
    irisMat.role = VrmMaterialRole::EyeFeature;
    irisMat.suppressOutline = true;
    irisMat.outlineWidthFactor = 0.0f;
    irisMat.doubleSided = true;

    VrmMaterial lashBrowMat;
    lashBrowMat.name = QStringLiteral("Anime_Lash_Brow");
    setMatColors(lashBrowMat, QColor(20, 18, 28), 0.90f, 0.02f);
    lashBrowMat.isMToon = true;
    lashBrowMat.role = VrmMaterialRole::EyeFeature;
    lashBrowMat.suppressOutline = true;
    lashBrowMat.outlineWidthFactor = 0.0f;
    lashBrowMat.doubleSided = true;

    VrmMaterial metalMat;
    metalMat.name = QStringLiteral("Anime_Accessory_Metal");
    setMatColors(metalMat, QColor(58, 64, 78), 0.60f, 0.06f);
    metalMat.isMToon = true;
    metalMat.role = VrmMaterialRole::BodyCloth;
    metalMat.outlineWidthFactor = 0.55f;

    VrmMaterial shirtMat;
    shirtMat.name = QStringLiteral("Anime_Dress_Shirt");
    setMatColors(shirtMat, QColor(246, 245, 242), 0.84f, 0.04f);
    shirtMat.isMToon = true;
    shirtMat.role = VrmMaterialRole::BodyCloth;
    shirtMat.outlineWidthFactor = 0.72f;

    model.materials = {
        faceMat, bodySkin, hairMat, outfitPrimMat, outfitSecMat,
        outfitBotMat, shoesMat, scleraMat, irisMat, lashBrowMat, metalMat, shirtMat
    };

    const float H = std::clamp(params.heightScale, 0.72f, 1.18f);
    const float L = std::clamp(params.limbLength, 0.80f, 1.20f);
    const float S = std::clamp(params.shoulderWidth, 0.80f, 1.25f) * (0.94f + 0.14f * params.bodyMusculature);
    const float HR = std::clamp(params.headRatio, 0.86f, 1.48f);

    const float hipY = 0.86f * H * (0.5f + 0.5f * L);
    const float spineY = hipY + 0.14f * H;
    const float chestY = spineY + 0.18f * H;
    const float neckY = chestY + 0.15f * H;
    const float headY = neckY + 0.06f * H;

    const float shoulderX = 0.155f * H * S;
    const float shoulderY = chestY + 0.11f * H;
    const float upperArmLen = 0.24f * H * L;
    const float lowerArmLen = 0.22f * H * L;

    const float hipX = 0.088f * H * (0.7f + 0.3f * S) * params.hipWidth;
    const float kneeY = hipY * 0.50f;
    const float footY = 0.065f * H;

    /* 59-joint VRM 1.0 skeleton: 0..16 body, 17..19 scarf, 20..25 hair, 26..28 cape, 29..58 30 finger bones */
    struct BoneDef { QString name; int parent; QVector3D restWorldPos; };
    std::vector<BoneDef> bones;
    bones.reserve(59);
    auto addBone = [&](const QString &name, int parent, const QVector3D &pos) {
        bones.push_back({name, parent, pos});
    };

    addBone(QStringLiteral("hips"),          -1, QVector3D(0.0f, hipY, 0.0f));                                          // 0
    addBone(QStringLiteral("spine"),          0, QVector3D(0.0f, spineY, 0.0f));                                        // 1
    addBone(QStringLiteral("chest"),          1, QVector3D(0.0f, chestY, 0.0f));                                        // 2
    addBone(QStringLiteral("neck"),           2, QVector3D(0.0f, neckY, 0.0f));                                         // 3
    addBone(QStringLiteral("head"),           3, QVector3D(0.0f, headY, 0.0f));                                         // 4
    addBone(QStringLiteral("leftUpperArm"),   2, QVector3D( shoulderX, shoulderY, 0.0f));                               // 5
    addBone(QStringLiteral("leftLowerArm"),   5, QVector3D( shoulderX + upperArmLen, shoulderY, 0.0f));                 // 6
    addBone(QStringLiteral("leftHand"),       6, QVector3D( shoulderX + upperArmLen + lowerArmLen, shoulderY, 0.0f));   // 7
    addBone(QStringLiteral("rightUpperArm"),  2, QVector3D(-shoulderX, shoulderY, 0.0f));                               // 8
    addBone(QStringLiteral("rightLowerArm"),  8, QVector3D(-shoulderX - upperArmLen, shoulderY, 0.0f));                 // 9
    addBone(QStringLiteral("rightHand"),      9, QVector3D(-shoulderX - upperArmLen - lowerArmLen, shoulderY, 0.0f));   // 10
    addBone(QStringLiteral("leftUpperLeg"),   0, QVector3D( hipX, hipY - 0.03f * H, 0.0f));                             // 11
    addBone(QStringLiteral("leftLowerLeg"),  11, QVector3D( hipX, kneeY, 0.0f));                                        // 12
    addBone(QStringLiteral("leftFoot"),      12, QVector3D( hipX, footY, 0.0f));                                        // 13
    addBone(QStringLiteral("rightUpperLeg"),  0, QVector3D(-hipX, hipY - 0.03f * H, 0.0f));                             // 14
    addBone(QStringLiteral("rightLowerLeg"), 14, QVector3D(-hipX, kneeY, 0.0f));                                        // 15
    addBone(QStringLiteral("rightFoot"),     15, QVector3D(-hipX, footY, 0.0f));                                        // 16
    addBone(QStringLiteral("scarfBone0"),     3, QVector3D(0.03f * H, neckY - 0.02f * H, -0.085f * H));                 // 17
    addBone(QStringLiteral("scarfBone1"),    17, QVector3D(0.04f * H, neckY - 0.14f * H, -0.20f * H));                  // 18
    addBone(QStringLiteral("scarfBone2"),    18, QVector3D(0.05f * H, neckY - 0.27f * H, -0.32f * H));                  // 19
    addBone(QStringLiteral("hairSpringA0"),   4, QVector3D( 0.04f * H, headY + 0.05f * H, -0.09f * H));                 // 20
    addBone(QStringLiteral("hairSpringA1"),  20, QVector3D( 0.06f * H, headY - 0.10f * H, -0.14f * H));                 // 21
    addBone(QStringLiteral("hairSpringA2"),  21, QVector3D( 0.08f * H, headY - 0.26f * H, -0.17f * H));                 // 22
    addBone(QStringLiteral("hairSpringB0"),   4, QVector3D(-0.04f * H, headY + 0.05f * H, -0.09f * H));                 // 23
    addBone(QStringLiteral("hairSpringB1"),  23, QVector3D(-0.06f * H, headY - 0.10f * H, -0.14f * H));                 // 24
    addBone(QStringLiteral("hairSpringB2"),  24, QVector3D(-0.08f * H, headY - 0.26f * H, -0.17f * H));                 // 25
    addBone(QStringLiteral("capeBone0"),      2, QVector3D(0.0f, shoulderY - 0.04f * H, -0.11f * H));                   // 26
    addBone(QStringLiteral("capeBone1"),     26, QVector3D(0.0f, spineY - 0.04f * H, -0.19f * H));                      // 27
    addBone(QStringLiteral("capeBone2"),     27, QVector3D(0.0f, hipY - 0.24f * H, -0.25f * H));                        // 28

    static const char *kFNames[5] = {"Thumb", "Index", "Middle", "Ring", "Little"};
    static const float kFZ[5] = {0.028f, 0.026f, 0.008f, -0.010f, -0.027f};
    static const float kFY[5] = {-0.006f, -0.004f, -0.003f, -0.004f, -0.006f};
    static const float kFL0[5] = {0.022f, 0.026f, 0.029f, 0.027f, 0.021f};
    static const float kFL1[5] = {0.020f, 0.019f, 0.021f, 0.019f, 0.015f};
    for (int side : {1, -1}) {
        const bool isLeft = (side > 0);
        const int handIdx = isLeft ? 7 : 10;
        const QString prefix = isLeft ? QStringLiteral("left") : QStringLiteral("right");
        const QVector3D hPos = bones[static_cast<size_t>(handIdx)].restWorldPos;
        const float s = static_cast<float>(side);
        for (int f = 0; f < 5; ++f) {
            const float rootX = (f == 0) ? (s * 0.024f * H) : (s * 0.056f * H);
            const QVector3D p0 = hPos + QVector3D(rootX, kFY[f] * H, kFZ[f] * H);
            const QVector3D p1 = p0 + QVector3D(s * kFL0[f] * H, 0.0f, (f == 0 ? 0.012f * H : 0.0f));
            const QVector3D p2 = p1 + QVector3D(s * kFL1[f] * H, 0.0f, (f == 0 ? 0.008f * H : 0.0f));
            const int jP = static_cast<int>(bones.size());
            addBone(prefix + QString::fromLatin1(kFNames[f]) + QStringLiteral("Proximal"),     handIdx, p0);
            addBone(prefix + QString::fromLatin1(kFNames[f]) + QStringLiteral("Intermediate"), jP,      p1);
            addBone(prefix + QString::fromLatin1(kFNames[f]) + QStringLiteral("Distal"),       jP + 1,  p2);
        }
    }

    const int nBones = static_cast<int>(bones.size()); // 59
    model.nodes.resize(static_cast<size_t>(nBones + 1));
    VrmSkin skinObj;
    skinObj.name = QStringLiteral("AnimeForgeSkin");
    skinObj.skeletonRootNode = 0;

    for (int i = 0; i < nBones; ++i) {
        VrmNode &node = model.nodes[static_cast<size_t>(i)];
        node.name = bones[static_cast<size_t>(i)].name;
        node.parentIndex = bones[static_cast<size_t>(i)].parent;
        if (node.parentIndex >= 0) {
            node.restTranslation = bones[static_cast<size_t>(i)].restWorldPos - bones[static_cast<size_t>(node.parentIndex)].restWorldPos;
            model.nodes[static_cast<size_t>(node.parentIndex)].children.push_back(i);
        } else {
            node.restTranslation = bones[static_cast<size_t>(i)].restWorldPos;
            model.sceneRootNodes.push_back(i);
        }
        if (i < 17 || i >= 29) {
            model.humanoid.boneNameToNodeIndex.insert(node.name, i);
        }
        skinObj.jointNodeIndices.push_back(i);
        QMatrix4x4 ibm;
        ibm.translate(-bones[static_cast<size_t>(i)].restWorldPos);
        skinObj.inverseBindMatrices.push_back(ibm);
    }

    VrmNode &meshNode = model.nodes[static_cast<size_t>(nBones)];
    meshNode.name = QStringLiteral("AnimeCharacterMesh");
    meshNode.meshIndex = 0;
    meshNode.skinIndex = 0;
    model.sceneRootNodes.push_back(nBones);

    /* SpringBone Colliders & 4 Chains */
    VrmSpringCollider chestCol;
    chestCol.nodeIndex = 2;
    chestCol.offset = QVector3D(0.0f, 0.04f * H, 0.0f);
    chestCol.tailOffset = QVector3D(0.0f, -0.16f * H, 0.0f);
    chestCol.radius = 0.135f * H;
    chestCol.isCapsule = true;
    model.springColliders.push_back(chestCol);

    VrmSpringCollider headCol;
    headCol.nodeIndex = 4;
    headCol.offset = QVector3D(0.0f, 0.10f * H * HR, 0.0f);
    headCol.radius = 0.095f * H * HR;
    model.springColliders.push_back(headCol);

    auto addSpring = [&](const char *nm, std::vector<int> js, float stiff, float drag, float grav, float rad, std::vector<int> cols) {
        VrmSpringChain sc;
        sc.name = QString::fromLatin1(nm);
        sc.jointNodeIndices = std::move(js);
        sc.stiffness = stiff;
        sc.dragForce = drag;
        sc.gravityPower = grav;
        sc.hitRadius = rad;
        sc.colliderIndices = std::move(cols);
        model.springChains.push_back(std::move(sc));
    };
    addSpring("HeroScarf",   {17, 18, 19}, 0.60f, 0.32f, 0.40f, 0.025f, {0});
    addSpring("HairSpringA", {20, 21, 22}, 0.72f, 0.36f, 0.38f, 0.022f, {0, 1});
    addSpring("HairSpringB", {23, 24, 25}, 0.72f, 0.36f, 0.38f, 0.022f, {0, 1});
    addSpring("HeroCape",    {26, 27, 28}, 0.52f, 0.38f, 0.48f, 0.030f, {0});

    model.skins.push_back(skinObj);
    model.meshes.resize(1);
    VrmMesh &mesh = model.meshes[0];
    mesh.name = QStringLiteral("AnimeForgeBodyMesh");

    std::vector<VrmPrimitive> prims(12);
    for (int m = 0; m < 12; ++m) prims[static_cast<size_t>(m)].materialIndex = m;

    /* 1. Sculpted 40x32 Head + 3D Layered Eyes/Lashes/Brows/Mouth + 18 Morphs */
    const float headRx = 0.090f * H * HR * params.headWidth;
    const float headRy = 0.112f * H * HR;
    const float headRz = 0.095f * H * HR * params.headLength;
    const QVector3D headCenter(0.0f, headY + headRy * 0.88f, 0.008f * H);
    HeadFrame hf;
    hf.center = headCenter;
    hf.rx = headRx; hf.ry = headRy; hf.rz = headRz; hf.H = H;
    hf.eyeCenterV = 0.535f - (params.eyeHeight - 0.5f) * 0.06f;
    hf.eyeCenterPhi = 0.145f * kPi * std::clamp(params.eyeSpacing, 0.82f, 1.22f);
    hf.jawSharpness = params.jawSharpness;
    hf.chinLength = params.chinLength;
    hf.cheekFull = params.cheekboneFullness;
    hf.foreheadH = params.foreheadHeight;
    hf.noseBridgeH = params.noseBridgeHeight;
    hf.noseTipL = params.noseTipLength;
    hf.mouthW = params.mouthWidth;
    hf.lipFull = params.lipFullness;
    hf.eyeScale = params.eyeScale;
    hf.eyeTiltRad = qDegreesToRadians(params.eyeTiltDeg);
    hf.irisScale = params.irisScale;
    hf.browThick = params.browThickness;
    hf.browAngleRad = qDegreesToRadians(params.browAngleDeg);

    appendSculptedHeadAndFace3D(prims[0], prims[7], prims[8], prims[9], hf, 4, model.expressions, 0);

    /* Sculpted 3D cupped ears + optional earrings */
    for (int side : {-1, 1}) {
        const float s = static_cast<float>(side);
        const float es = params.earSize;
        appendLoftedTube(
            prims[1],
            {
                headCenter + QVector3D(s * headRx * 0.89f, -headRy * 0.24f, -headRz * 0.05f),
                headCenter + QVector3D(s * headRx * (0.98f + 0.06f * es), -headRy * 0.12f, -headRz * 0.04f),
                headCenter + QVector3D(s * headRx * (0.95f + 0.04f * es),  headRy * 0.01f, -headRz * 0.08f)
            },
            {0.011f * H * HR * es, 0.015f * H * HR * es, 0.010f * H * HR * es},
            {0.014f * H * HR * es, 0.020f * H * HR * es, 0.013f * H * HR * es},
            {4, 4, 4}, {4, 4, 4}, {1.0f, 1.0f, 1.0f}, 10, 1);
        if (params.hasEarrings) {
            const QVector3D ep = headCenter + QVector3D(s * headRx * (0.96f + 0.04f * es), -headRy * 0.30f, -headRz * 0.04f);
            appendLoftedTube(
                prims[10],
                {ep, ep + QVector3D(0.0f, -0.024f * H, 0.0f)},
                {0.004f * H, 0.006f * H}, {0.004f * H, 0.006f * H},
                {4, 4}, {4, 4}, {1.0f, 1.0f}, 8, 10);
        }
    }

    /* Optional 3D anime glasses frames (mat 10) aligned cleanly around eye sockets */
    if (params.hasGlasses) {
        const float gz = headCenter.z() + headRz * 1.15f;
        const float gy = headCenter.y() - headRy * 0.14f + (params.eyeHeight - 0.5f) * headRy * 0.18f;
        const float gxOff = headRx * 0.45f * std::clamp(params.eyeSpacing, 0.82f, 1.22f);
        const float gw = 0.028f * H * hf.eyeScale;
        const float gh = 0.017f * H * hf.eyeScale;
        const float t = 0.0020f * H;
        for (int side : {-1, 1}) {
            const float gx = static_cast<float>(side) * gxOff;
            appendBox(prims[10], QVector3D(gx, gy + gh, gz), QVector3D(gw, t, t), 4, 10);
            appendBox(prims[10], QVector3D(gx, gy - gh, gz), QVector3D(gw, t, t), 4, 10);
            appendBox(prims[10], QVector3D(gx - gw, gy, gz), QVector3D(t, gh, t), 4, 10);
            appendBox(prims[10], QVector3D(gx + gw, gy, gz), QVector3D(t, gh, t), 4, 10);
            /* Temple arms sweeping cleanly back to ears */
            const float sideX = gx + static_cast<float>(side) * gw;
            appendLoftedTube(
                prims[10],
                {QVector3D(sideX, gy + gh * 0.2f, gz),
                 QVector3D(static_cast<float>(side) * headRx * 1.06f, gy + gh * 0.1f, headCenter.z() - headRz * 0.08f)},
                {t, t}, {t, t}, {4, 4}, {4, 4}, {1.0f, 1.0f}, 6, 10);
        }
        appendBox(prims[10], QVector3D(0.0f, gy + gh * 0.2f, gz), QVector3D(gxOff - gw, t, t), 4, 10);
    }

    /* Neck */
    appendLoftedTube(
        prims[1],
        {QVector3D(0.0f, neckY - 0.03f * H, 0.0f), QVector3D(0.0f, neckY + 0.04f * H, 0.0f), QVector3D(0.0f, headY + 0.04f * H, 0.0f)},
        {0.044f * H, 0.038f * H, 0.042f * H},
        {0.042f * H, 0.037f * H, 0.040f * H},
        {2, 3, 4}, {3, 4, 4}, {0.5f, 0.8f, 1.0f}, 14, 1);

    /* 2. Cohesive Layered Sculpted Anime Hair v3.0 (8 Hair Styles + 5 Bang Styles + Ahoge) */
    appendHairVolumeShell(prims[2], headCenter, headRx, headRy, headRz, params.hairVolume, 4, 2);

    const float hl = std::clamp(params.hairLength, 0.65f, 1.45f);
    if (params.bangStyle == AnimeBangStyle::FullFringe) {
        const int nBangs = 7;
        for (int b = 0; b < nBangs; ++b) {
            const float u = (static_cast<float>(b) / static_cast<float>(nBangs - 1)) * 2.0f - 1.0f;
            const float bx = u * headRx * 0.90f;
            const float bz = std::sqrt(std::max(0.04f, 1.0f - u * u * 0.62f)) * headRz * 1.15f;
            const float drop = headRy * (0.28f + 0.06f * std::cos(u * 2.5f));
            appendHairLock(
                prims[2],
                {headCenter + QVector3D(bx * 0.55f, headRy * 0.98f, bz * 0.52f),
                 headCenter + QVector3D(bx * 0.94f, headRy * 0.66f, bz * 1.02f),
                 headCenter + QVector3D(bx * 1.03f, headRy * 0.54f - drop * 0.55f, bz * 1.08f),
                 headCenter + QVector3D(bx * 1.00f, headRy * 0.52f - drop, bz * 1.02f)},
                headRx * 0.48f, headRz * 0.26f, QVector3D(bx, 0.25f, bz).normalized(), 4, 4, 4, 2);
        }
    } else if (params.bangStyle == AnimeBangStyle::CenterPart || params.bangStyle == AnimeBangStyle::CurtainBangs) {
        const float partSpread = (params.bangStyle == AnimeBangStyle::CurtainBangs) ? 0.22f : 0.14f;
        for (int side : {-1, 1}) {
            for (int k = 0; k < 3; ++k) {
                const float fk = static_cast<float>(k) / 2.0f;
                const float sx = side * headRx * (0.44f + 0.52f * fk);
                const float sz = headRz * (1.14f - 0.34f * fk);
                appendHairLock(
                    prims[2],
                    {headCenter + QVector3D(side * headRx * partSpread, headRy * 0.98f, headRz * 0.58f),
                     headCenter + QVector3D(sx * 0.88f, headRy * 0.64f, sz * 1.04f),
                     headCenter + QVector3D(sx * 1.14f, headRy * 0.16f, sz * 0.98f),
                     headCenter + QVector3D(sx * 1.08f, -headRy * (0.28f + 0.22f * fk), sz * 0.82f)},
                    headRx * 0.46f, headRz * 0.26f, QVector3D(sx, 0.2f, sz).normalized(), 4, 4, 4, 2);
            }
        }
    } else if (params.bangStyle == AnimeBangStyle::HimeCut) {
        for (int b = 0; b < 7; ++b) {
            const float u = (static_cast<float>(b) / 6.0f) * 2.0f - 1.0f;
            const float bx = u * headRx * 0.84f;
            const float bz = std::sqrt(std::max(0.05f, 1.0f - u * u * 0.60f)) * headRz * 1.16f;
            appendHairLock(
                prims[2],
                {headCenter + QVector3D(bx * 0.60f, headRy * 0.98f, bz * 0.52f),
                 headCenter + QVector3D(bx * 0.96f, headRy * 0.66f, bz * 1.04f),
                 headCenter + QVector3D(bx * 1.02f, headRy * 0.34f, bz * 1.06f)},
                headRx * 0.52f, headRz * 0.24f, QVector3D(bx, 0.2f, bz).normalized(), 4, 4, 4, 2, false);
        }
        for (int side : {-1, 1}) {
            appendHairLock(
                prims[2],
                {headCenter + QVector3D(side * headRx * 0.86f, headRy * 0.62f, headRz * 0.42f),
                 headCenter + QVector3D(side * headRx * 1.16f, -headRy * 0.15f, headRz * 0.52f),
                 headCenter + QVector3D(side * headRx * 1.08f, -headRy * 0.92f, headRz * 0.46f)},
                headRx * 0.60f, headRz * 0.34f, QVector3D(static_cast<float>(side), 0.1f, 0.5f).normalized(), 4, 4, 4, 2, false);
        }
    } else {
        const float sweepX[6] = {-0.84f, -0.48f, -0.10f, 0.26f, 0.60f, 0.88f};
        for (int b = 0; b < 6; ++b) {
            const float u = sweepX[b];
            const float bx = u * headRx;
            const float bz = std::sqrt(std::max(0.05f, 1.0f - u * u * 0.58f)) * headRz * 1.15f;
            const float edgeBoost = (b == 0 || b == 5) ? 0.16f : 0.0f;
            const float drop = headRy * (0.27f + 0.07f * (b % 2) + edgeBoost);
            appendHairLock(
                prims[2],
                {headCenter + QVector3D(-headRx * 0.18f, headRy * 1.00f, headRz * 0.54f),
                 headCenter + QVector3D(bx * 0.88f, headRy * 0.66f, bz * 1.03f),
                 headCenter + QVector3D(bx * 1.05f + headRx * 0.08f, headRy * 0.54f - drop * 0.55f, bz * 1.08f),
                 headCenter + QVector3D(bx * 1.10f + headRx * 0.14f, headRy * 0.50f - drop, bz * 1.00f)},
                headRx * 0.48f, headRz * 0.26f, QVector3D(bx, 0.25f, bz).normalized(), 4, 4, 4, 2);
        }
    }

    /* Optional ahoge cowlick tuft */
    if (params.hasAhoge) {
        const QVector3D r = headCenter + QVector3D(0.0f, headRy * 1.06f, 0.01f * H);
        appendHairLock(
            prims[2],
            {r, r + QVector3D(0.012f * H, 0.058f * H, 0.012f * H), r + QVector3D(0.052f * H, 0.036f * H, -0.008f * H)},
            0.022f * H, 0.012f * H, QVector3D(0.2f, 1.0f, 0.3f).normalized(), 4, 4, 4, 2);
    }

    /* Optional forehead headband */
    if (params.hasHeadband) {
        appendLoftedTube(
            prims[4],
            {headCenter + QVector3D(0.0f, headRy * 0.58f, -0.004f * H),
             headCenter + QVector3D(0.0f, headRy * 0.72f, -0.006f * H)},
            {headRx * 1.16f, headRx * 1.13f}, {headRz * 1.16f, headRz * 1.13f},
            {4, 4}, {4, 4}, {1.0f, 1.0f}, 24, 4, false, false);
    }

    /* Cheek-hugging anime side locks */
    for (int side : {-1, 1}) {
        const float sideLen = headRy * (1.18f + 0.36f * hl);
        const float inwardCurve = (params.hairStyle == AnimeHairStyle::BobCut || params.hairStyle == AnimeHairStyle::LongStraight) ? 0.78f : 0.90f;
        appendHairLock(
            prims[2],
            {headCenter + QVector3D(side * headRx * 0.86f, headRy * 0.62f, headRz * 0.30f),
             headCenter + QVector3D(side * headRx * 1.16f, headRy * 0.04f, headRz * 0.48f),
             headCenter + QVector3D(side * headRx * 1.08f, -sideLen * 0.48f, headRz * 0.42f),
             headCenter + QVector3D(side * headRx * inwardCurve, -sideLen, headRz * 0.28f)},
            headRx * 0.48f, headRz * 0.30f, QVector3D(static_cast<float>(side), 0.1f, 0.4f).normalized(), 4, 4, 4, 2);
    }

    if (params.hairStyle == AnimeHairStyle::SpikyShonen || params.hairStyle == AnimeHairStyle::WolfCutSeinen) {
        const bool isWolf = (params.hairStyle == AnimeHairStyle::WolfCutSeinen);
        const int nClumps = isWolf ? 16 : 14;
        for (int s = 0; s < nClumps; ++s) {
            const float u = (static_cast<float>(s) / static_cast<float>(nClumps - 1)) * 2.0f - 1.0f;
            const float ang = u * (kPi * (isWolf ? 0.72f : 0.74f));
            const float sx = std::sin(ang);
            const float cz = -std::cos(ang);
            const float layerAlt = (s % 2 == 0) ? 0.68f : 0.36f;
            const float flare = (s % 2 == 0) ? 1.24f : (isWolf ? 1.22f : 1.18f);
            const float dropLen = headRy * ((s % 2 == 0 ? 1.10f : (isWolf ? 1.65f : 1.38f)) * (0.85f + 0.15f * hl));
            const QVector3D root = headCenter + QVector3D(sx * headRx * 0.88f, headRy * layerAlt, cz * headRz * 0.88f);
            const QVector3D mid  = headCenter + QVector3D(sx * headRx * flare, headRy * (layerAlt - 0.56f), cz * headRz * flare);
            const QVector3D tip  = headCenter + QVector3D(sx * headRx * (flare + 0.10f * (s % 2)), -dropLen + headRy * 0.22f, cz * headRz * (flare + 0.10f));
            const std::uint16_t jMid = (u >= 0.0f) ? 20 : 23;
            const std::uint16_t jTip = (u >= 0.0f) ? 21 : 24;
            appendHairLock(
                prims[2],
                {root, (root + mid) * 0.5f + QVector3D(sx * 0.014f * H, 0.0f, cz * 0.014f * H), mid, tip},
                headRx * 0.68f, headRz * 0.42f, QVector3D(sx, 0.20f, cz).normalized(), 4, jMid, jTip, 2);
        }
        if (!isWolf) {
            for (int k = 0; k < 3; ++k) {
                const float fk = static_cast<float>(k - 1);
                const QVector3D r = headCenter + QVector3D(fk * headRx * 0.28f, headRy * 0.96f, -headRz * 0.15f);
                appendHairLock(
                    prims[2],
                    {r, r + QVector3D(fk * 0.016f * H, 0.036f * H, -0.025f * H), r + QVector3D(fk * 0.030f * H, 0.024f * H, -0.068f * H)},
                    headRx * 0.46f, headRz * 0.28f, QVector3D(fk * 0.3f, 0.85f, -0.45f).normalized(), 4, 4, 4, 2);
            }
        }
    } else if (params.hairStyle == AnimeHairStyle::LongStraight) {
        const int nLocks = 13;
        for (int s = 0; s < nLocks; ++s) {
            const float u = (static_cast<float>(s) / static_cast<float>(nLocks - 1)) * 2.0f - 1.0f;
            const float ang = u * (kPi * 0.62f);
            const float bx = std::sin(ang) * headRx * 1.15f;
            const float bz = -std::cos(ang) * headRz * 1.15f;
            const float drop = (0.34f + 0.14f * hl) * H;
            appendHairLock(
                prims[2],
                {headCenter + QVector3D(bx * 0.84f, headRy * 0.56f, bz * 0.84f),
                 headCenter + QVector3D(bx * 1.08f, -headRy * 0.30f, bz * 1.08f),
                 headCenter + QVector3D(bx * 1.15f, -drop * 0.62f, bz * 1.16f - 0.02f * H),
                 headCenter + QVector3D(bx * 1.10f, -drop, bz * 1.10f - 0.03f * H)},
                headRx * 0.66f, headRz * 0.34f, QVector3D(bx, 0.0f, bz).normalized(), 4, (u >= 0 ? 21 : 24), (u >= 0 ? 22 : 25), 2);
        }
    } else if (params.hairStyle == AnimeHairStyle::BobCut || params.hairStyle == AnimeHairStyle::ShortCrop) {
        const bool isShort = (params.hairStyle == AnimeHairStyle::ShortCrop);
        const int nLocks = isShort ? 10 : 12;
        for (int s = 0; s < nLocks; ++s) {
            const float u = (static_cast<float>(s) / static_cast<float>(nLocks - 1)) * 2.0f - 1.0f;
            const float ang = u * (kPi * 0.68f);
            const float bx = std::sin(ang) * headRx * 1.15f;
            const float bz = -std::cos(ang) * headRz * 1.15f;
            const float drop = headRy * (isShort ? 0.68f : (1.06f + 0.18f * hl));
            appendHairLock(
                prims[2],
                {headCenter + QVector3D(bx * 0.84f, headRy * 0.60f, bz * 0.84f),
                 headCenter + QVector3D(bx * 1.14f, 0.02f * H, bz * 1.14f),
                 headCenter + QVector3D(bx * 1.06f, -drop * 0.65f, bz * 1.06f),
                 headCenter + QVector3D(bx * 0.82f, -drop, bz * 0.86f)},
                headRx * 0.66f, headRz * 0.34f, QVector3D(bx, 0.0f, bz).normalized(), 4, 4, 4, 2);
        }
    } else if (params.hairStyle == AnimeHairStyle::TwinTails) {
        for (int s = 0; s < 8; ++s) {
            const float u = (static_cast<float>(s) / 7.0f) * 2.0f - 1.0f;
            const float ang = u * (kPi * 0.58f);
            const float bx = std::sin(ang) * headRx * 1.12f;
            const float bz = -std::cos(ang) * headRz * 1.12f;
            appendHairLock(
                prims[2],
                {headCenter + QVector3D(bx * 0.85f, headRy * 0.45f, bz * 0.85f),
                 headCenter + QVector3D(bx * 1.06f, -headRy * 0.25f, bz * 1.06f),
                 headCenter + QVector3D(bx * 0.92f, -headRy * 0.82f, bz * 0.92f)},
                headRx * 0.58f, headRz * 0.30f, QVector3D(bx, 0.0f, bz).normalized(), 4, 4, 4, 2);
        }
        for (int side : {-1, 1}) {
            const std::uint16_t j0 = (side > 0) ? 20 : 23;
            const std::uint16_t j1 = (side > 0) ? 21 : 24;
            const std::uint16_t j2 = (side > 0) ? 22 : 25;
            const QVector3D tiePos = headCenter + QVector3D(side * headRx * 1.04f, headRy * 0.56f, -headRz * 0.34f);
            appendLoftedTube(
                prims[4],
                {tiePos + QVector3D(-side * 0.015f * H, 0.0f, 0.0f), tiePos + QVector3D(side * 0.018f * H, 0.0f, 0.0f)},
                {0.028f * H, 0.028f * H}, {0.028f * H, 0.028f * H},
                {4, 4}, {j0, j0}, {0.6f, 0.4f}, 10, 4);
            const float tailDrop = (0.34f + 0.14f * hl) * H;
            for (int k = 0; k < 5; ++k) {
                const float fk = (static_cast<float>(k) / 4.0f) - 0.5f;
                const float spread = fk * 0.056f * H;
                appendHairLock(
                    prims[2],
                    {tiePos,
                     headCenter + QVector3D(side * headRx * 1.62f + spread * 0.4f, headRy * 0.42f, -headRz * 0.60f + spread),
                     headCenter + QVector3D(side * headRx * 1.96f + spread, -tailDrop * 0.45f, -headRz * 0.86f + spread),
                     headCenter + QVector3D(side * headRx * 1.78f + spread * 0.7f, -tailDrop, -headRz * 0.80f + spread)},
                    headRx * 0.66f, headRz * 0.46f, QVector3D(static_cast<float>(side), 0.15f, -0.5f).normalized(), j0, j1, j2, 2);
            }
        }
    } else if (params.hairStyle == AnimeHairStyle::SamuraiTopknot) {
        const QVector3D knotPos = headCenter + QVector3D(0.0f, headRy * 1.12f, -headRz * 0.45f);
        appendLoftedTube(
            prims[4],
            {knotPos + QVector3D(0.0f, -0.02f * H, 0.0f), knotPos + QVector3D(0.0f, 0.01f * H, 0.0f)},
            {0.032f * H, 0.030f * H}, {0.032f * H, 0.030f * H}, {4, 4}, {4, 4}, {1.0f, 1.0f}, 12, 4);
        appendHairLock(
            prims[2],
            {knotPos, knotPos + QVector3D(0.0f, 0.045f * H, -0.055f * H), knotPos + QVector3D(0.0f, 0.018f * H, -0.14f * H)},
            0.058f * H, 0.042f * H, QVector3D(0.0f, 0.8f, -0.6f).normalized(), 4, 20, 21, 2);
    } else {
        const QVector3D tieCenter = headCenter + QVector3D(0.0f, headRy * 0.56f, -headRz * 1.08f);
        appendLoftedTube(
            prims[4],
            {tieCenter + QVector3D(0.0f, 0.01f * H, 0.02f * H), tieCenter + QVector3D(0.0f, -0.01f * H, -0.02f * H)},
            {0.032f * H, 0.030f * H}, {0.030f * H, 0.028f * H},
            {4, 20}, {20, 20}, {0.5f, 0.5f}, 12, 4);
        const float tailDrop = (0.34f + 0.15f * hl) * H;
        for (int k = 0; k < 6; ++k) {
            const float fk = (static_cast<float>(k) / 5.0f) - 0.5f;
            const float spread = fk * 0.068f * H;
            appendHairLock(
                prims[2],
                {tieCenter,
                 headCenter + QVector3D(spread * 0.7f, headRy * 0.50f, -headRz * 1.72f),
                 headCenter + QVector3D(spread * 1.05f, -tailDrop * 0.38f, -headRz * 2.02f),
                 headCenter + QVector3D(spread * 0.85f, -tailDrop, -headRz * 1.78f)},
                headRx * 0.68f, headRz * 0.48f, QVector3D(spread * 2.0f, 0.25f, -1.0f).normalized(), 20, 21, 22, 2);
        }
    }

    /* 3. Anatomical Sculpted Torso (28 slices) + 6 Outfits */
    const float torsoRx = 0.132f * H * S;
    const float waistRx = 0.098f * H * (0.78f + 0.22f * S) * (1.0f - 0.16f * (params.waistTaper - 0.5f));
    const float hipRx = 0.122f * H * (0.85f + 0.15f * S) * params.hipWidth;
    const float depthMul = 0.86f + 0.28f * params.chestDepth;
    const float haoriFlare = (params.outfitStyle == AnimeOutfitStyle::SamuraiHaori) ? 1.24f : 1.0f;
    const float hemY = (params.outfitStyle == AnimeOutfitStyle::DetectiveTrenchcoat) ? (hipY - 0.34f * H) : (hipY - 0.115f * H);
    const float hemFlare = (params.outfitStyle == AnimeOutfitStyle::DetectiveTrenchcoat) ? 1.38f : 1.0f;

    appendLoftedTube(
        prims[3],
        {
            QVector3D(0.0f, hemY, 0.0f),
            QVector3D(0.0f, hipY - 0.015f * H, 0.0f),
            QVector3D(0.0f, spineY, 0.0f),
            QVector3D(0.0f, chestY, 0.008f * H),
            QVector3D(0.0f, shoulderY, 0.004f * H),
            QVector3D(0.0f, neckY - 0.005f * H, 0.0f)
        },
        {hipRx * haoriFlare * hemFlare + 0.020f * H, hipRx * haoriFlare + 0.012f * H, waistRx * haoriFlare, torsoRx * haoriFlare, shoulderX * 0.98f * haoriFlare, 0.095f * H * S},
        {(0.098f * H * haoriFlare * hemFlare + 0.018f * H) * depthMul, (0.094f * H * haoriFlare + 0.012f * H) * depthMul, 0.074f * H * haoriFlare * depthMul, 0.096f * H * haoriFlare * depthMul, 0.084f * H * haoriFlare * depthMul, 0.074f * H},
        {0, 0, 1, 2, 2, 2}, {0, 1, 2, 2, 2, 3}, {1.0f, 0.80f, 0.70f, 1.0f, 1.0f, 0.85f}, 38, 3);

    if (params.outfitStyle == AnimeOutfitStyle::ActionHoodie || params.hasScarf) {
        appendLoftedTube(
            prims[4],
            {QVector3D(0.0f, neckY - 0.062f * H, 0.010f * H),
             QVector3D(0.0f, neckY - 0.025f * H, 0.008f * H),
             QVector3D(0.0f, neckY + 0.012f * H, 0.005f * H),
             QVector3D(0.0f, neckY + 0.040f * H, 0.002f * H)},
            {0.114f * H, 0.110f * H, 0.098f * H, 0.086f * H},
            {0.110f * H, 0.106f * H, 0.096f * H, 0.086f * H},
            {2, 2, 3, 3}, {2, 3, 3, 3}, {0.80f, 0.45f, 0.90f, 1.0f}, 20, 4);
        appendHairLock(
            prims[4],
            {bones[17].restWorldPos, bones[18].restWorldPos, bones[19].restWorldPos,
             bones[19].restWorldPos + QVector3D(0.02f * H, -0.10f * H, -0.09f * H)},
            0.108f * H, 0.032f * H, QVector3D(0.0f, 0.4f, -1.0f).normalized(), 17, 18, 19, 4, false);
    }

    if (params.outfitStyle == AnimeOutfitStyle::SchoolBlazer) {
        appendLoftedTube(
            prims[4],
            {QVector3D(0.0f, chestY - 0.09f * H, 0.104f * H * depthMul),
             QVector3D(0.0f, chestY + 0.02f * H, 0.104f * H * depthMul),
             QVector3D(0.0f, neckY - 0.02f * H, 0.078f * H)},
            {0.028f * H, 0.024f * H, 0.062f * H}, {0.014f * H, 0.014f * H, 0.026f * H},
            {2, 2, 2}, {2, 2, 3}, {1.0f, 1.0f, 0.8f}, 12, 4);
    } else if (params.outfitStyle == AnimeOutfitStyle::SamuraiHaori) {
        /* Wide Obi sash wrapped strictly OUTSIDE haori waist (passes #329 zero clipping!) */
        const float obiBotRx = hipRx * haoriFlare + 0.022f * H;
        const float obiMidRx = (waistRx * 0.5f + hipRx * 0.5f) * haoriFlare + 0.020f * H;
        const float obiTopRx = waistRx * haoriFlare + 0.020f * H;
        const float obiBotRz = (0.096f * H * haoriFlare + 0.020f * H) * depthMul;
        const float obiMidRz = (0.090f * H * haoriFlare + 0.019f * H) * depthMul;
        const float obiTopRz = (0.088f * H * haoriFlare + 0.019f * H) * depthMul;
        appendLoftedTube(
            prims[4],
            {QVector3D(0.0f, hipY + 0.01f * H, 0.0f),
             QVector3D(0.0f, (hipY + spineY) * 0.5f + 0.025f * H, 0.0f),
             QVector3D(0.0f, spineY + 0.04f * H, 0.0f)},
            {obiBotRx, obiMidRx, obiTopRx}, {obiBotRz, obiMidRz, obiTopRz},
            {0, 1, 1}, {1, 1, 1}, {0.5f, 0.9f, 1.0f}, 24, 4);
        appendLoftedTube(
            prims[4],
            {QVector3D(0.0f, neckY - 0.032f * H, 0.004f * H),
             QVector3D(0.0f, neckY + 0.018f * H, 0.004f * H)},
            {0.096f * H * S, 0.078f * H}, {0.082f * H, 0.072f * H},
            {2, 3}, {3, 3}, {0.5f, 1.0f}, 18, 4);
    } else if (params.outfitStyle == AnimeOutfitStyle::DetectiveTrenchcoat) {
        /* Wave 41: Tailored 3D dress shirt V-insert, angled notched coat lapels, diamond tie knot & metallic buckle */
        appendLoftedTube(
            prims[3],
            {QVector3D(0.0f, neckY - 0.032f * H, 0.002f * H), QVector3D(0.0f, neckY + 0.018f * H, 0.002f * H)},
            {0.104f * H * S, 0.084f * H}, {0.088f * H, 0.076f * H}, {2, 3}, {3, 3}, {0.5f, 1.0f}, 24, 3);
        /* Crisp recessed off-white dress shirt V-front */
        appendLoftedTube(
            prims[11],
            {QVector3D(0.0f, chestY - 0.015f * H, 0.089f * H * depthMul),
             QVector3D(0.0f, neckY - 0.018f * H, 0.074f * H * depthMul)},
            {0.028f * H, 0.056f * H}, {0.006f * H, 0.010f * H},
            {2, 2}, {2, 3}, {1.0f, 0.8f}, 14, 11);
        /* Sculpted 3D left & right notched coat lapels (dark navy lapel trim) */
        for (int side : {-1, 1}) {
            const float sd = static_cast<float>(side);
            appendLoftedTube(
                prims[5],
                {QVector3D(sd * 0.018f * H, chestY - 0.022f * H, 0.095f * H * depthMul),
                 QVector3D(sd * 0.054f * H, chestY + 0.052f * H, 0.096f * H * depthMul),
                 QVector3D(sd * 0.068f * H, neckY - 0.016f * H, 0.078f * H * depthMul)},
                {0.018f * H, 0.028f * H, 0.022f * H},
                {0.010f * H, 0.012f * H, 0.010f * H},
                {2, 2, 2}, {2, 2, 3}, {1.0f, 1.0f, 0.8f}, 10, 5);
        }
        /* 3D knotted tie blade + distinct triangular knot tucked under collar */
        appendLoftedTube(
            prims[4],
            {QVector3D(0.0f, spineY + 0.052f * H, 0.096f * H * depthMul),
             QVector3D(0.0f, chestY + 0.002f * H, 0.105f * H * depthMul),
             QVector3D(0.0f, neckY - 0.036f * H, 0.088f * H * depthMul)},
            {0.022f * H, 0.016f * H, 0.011f * H},
            {0.0045f * H, 0.005f * H, 0.006f * H},
            {1, 2, 2}, {2, 2, 3}, {0.8f, 1.0f, 0.8f}, 12, 4);
        appendLoftedTube(
            prims[4],
            {QVector3D(0.0f, neckY - 0.044f * H, 0.091f * H * depthMul),
             QVector3D(0.0f, neckY - 0.020f * H, 0.086f * H * depthMul)},
            {0.012f * H, 0.017f * H}, {0.010f * H, 0.012f * H},
            {2, 3}, {3, 3}, {0.8f, 0.8f}, 10, 4);
        /* Waist belt + metallic front buckle */
        appendLoftedTube(
            prims[10],
            {QVector3D(0.0f, spineY - 0.016f * H, 0.0f), QVector3D(0.0f, spineY + 0.026f * H, 0.0f)},
            {waistRx + 0.016f * H, waistRx + 0.016f * H}, {(0.074f * H + 0.016f * H) * depthMul, (0.074f * H + 0.016f * H) * depthMul},
            {1, 1}, {1, 1}, {1.0f, 1.0f}, 28, 10);
        appendLoftedTube(
            prims[10],
            {QVector3D(-0.024f * H, spineY + 0.005f * H, (0.074f * H + 0.020f * H) * depthMul),
             QVector3D( 0.024f * H, spineY + 0.005f * H, (0.074f * H + 0.020f * H) * depthMul)},
            {0.022f * H, 0.022f * H}, {0.009f * H, 0.009f * H},
            {1, 1}, {1, 1}, {1.0f, 1.0f}, 8, 10);
    } else if (params.outfitStyle == AnimeOutfitStyle::TacticalArmor) {
        /* Contoured rounded shoulder pauldrons + sleek wrap-around chest cuirass hugging torso + belt */
        for (int side : {-1, 1}) {
            const float s = static_cast<float>(side);
            const std::uint16_t jU = (side > 0) ? 5 : 8;
            appendLoftedTube(
                prims[4],
                {QVector3D(s * (shoulderX - 0.032f * H), shoulderY + 0.028f * H, 0.0f),
                 QVector3D(s * (shoulderX + 0.016f * H), shoulderY + 0.020f * H, 0.0f),
                 QVector3D(s * (shoulderX + 0.062f * H), shoulderY - 0.002f * H, 0.0f)},
                {0.044f * H, 0.056f * H, 0.038f * H},
                {0.064f * H, 0.078f * H, 0.060f * H},
                {2, jU, jU}, {jU, jU, jU}, {0.6f, 0.8f, 1.0f}, 18, 4);
        }
        appendLoftedTube(
            prims[10],
            {QVector3D(0.0f, spineY + 0.07f * H, 0.0f),
             QVector3D(0.0f, chestY + 0.01f * H, 0.008f * H),
             QVector3D(0.0f, shoulderY - 0.02f * H, 0.004f * H)},
            {waistRx * 1.12f + 0.010f * H, torsoRx + 0.010f * H, shoulderX * 0.92f},
            {(0.084f * H + 0.010f * H) * depthMul, (0.098f * H + 0.010f * H) * depthMul, (0.086f * H + 0.008f * H) * depthMul},
            {1, 2, 2}, {2, 2, 2}, {0.6f, 1.0f, 1.0f}, 28, 10);
        appendLoftedTube(
            prims[10],
            {QVector3D(0.0f, spineY - 0.016f * H, 0.0f), QVector3D(0.0f, spineY + 0.026f * H, 0.0f)},
            {waistRx + 0.020f * H, waistRx + 0.020f * H}, {(0.074f * H + 0.020f * H) * depthMul, (0.074f * H + 0.020f * H) * depthMul},
            {1, 1}, {1, 1}, {1.0f, 1.0f}, 28, 10);
    } else if (params.outfitStyle == AnimeOutfitStyle::CyberJacket) {
        appendLoftedTube(
            prims[4],
            {QVector3D(0.0f, neckY - 0.025f * H, -0.004f * H), QVector3D(0.0f, neckY + 0.060f * H, -0.006f * H)},
            {0.102f * H, 0.096f * H}, {0.098f * H, 0.094f * H}, {2, 3}, {3, 3}, {0.4f, 1.0f}, 18, 4);
        appendLoftedTube(
            prims[4],
            {QVector3D(-0.078f * H * S, chestY + 0.04f * H, 0.098f * H * depthMul),
             QVector3D( 0.078f * H * S, chestY + 0.04f * H, 0.098f * H * depthMul)},
            {0.011f * H, 0.011f * H}, {0.011f * H, 0.011f * H}, {2, 2}, {2, 2}, {1.0f, 1.0f}, 8, 4);
    }

    /* Optional SpringBone Flowing Cape */
    if (params.hasCape) {
        appendHairLock(
            prims[4],
            {bones[26].restWorldPos, bones[27].restWorldPos, bones[28].restWorldPos,
             bones[28].restWorldPos + QVector3D(0.0f, -0.26f * H, -0.06f * H)},
            0.34f * H * S, 0.028f * H, QVector3D(0.0f, 0.15f, -1.0f).normalized(), 26, 27, 28, 4, false);
    }

    /* 4. Blended Deltoid Shoulders, Tapered Arms & 5-Finger Articulated Hands */
    const float sleeveFlare = (params.outfitStyle == AnimeOutfitStyle::SamuraiHaori) ? 1.42f : 1.0f;
    for (int side : {1, -1}) {
        const float s = static_cast<float>(side);
        const std::uint16_t jUpper = (side > 0) ? 5 : 8;
        const std::uint16_t jLower = (side > 0) ? 6 : 9;
        const std::uint16_t jHand  = (side > 0) ? 7 : 10;
        const std::uint16_t fBase  = (side > 0) ? 29 : 44;
        const QVector3D pSh = bones[jUpper].restWorldPos;
        const QVector3D pIn = pSh - QVector3D(s * 0.055f * H, 0.010f * H, 0.0f);
        const QVector3D pDeltoid = pSh - QVector3D(s * 0.022f * H, 0.002f * H, 0.0f);
        const QVector3D pEl = bones[jLower].restWorldPos;
        const QVector3D pWr = bones[jHand].restWorldPos;

        appendLoftedTube(
            prims[3],
            {pIn, pDeltoid, pSh, (pSh + pEl) * 0.5f, pEl, (pEl + pWr) * 0.5f, pWr - QVector3D(s * 0.010f * H, 0.0f, 0.0f), pWr},
            {0.068f * H, 0.062f * H, 0.054f * H, 0.045f * H * sleeveFlare, 0.041f * H * sleeveFlare, 0.036f * H * sleeveFlare, 0.034f * H, 0.031f * H},
            {0.068f * H, 0.062f * H, 0.054f * H, 0.045f * H * sleeveFlare, 0.041f * H * sleeveFlare, 0.036f * H * sleeveFlare, 0.034f * H, 0.031f * H},
            {2, 2, 2, jUpper, jUpper, jLower, jLower, jLower},
            {2, jUpper, jUpper, jUpper, jLower, jLower, jLower, jHand},
            {0.92f, 0.65f, 0.35f, 1.0f, 0.50f, 1.0f, 0.90f, 0.85f},
            22, 3);

        appendArticulatedAnimeHand(prims[1], pWr, side, H, jLower, jHand, fBase, 1);
    }

    /* 5. Pleated Skirt (optional) OR Pelvis + Legs + Boots */
    if (params.useSkirt) {
        appendPleatedSkirt(prims[5], hipY, waistRx, hipRx, H, 5);
    } else {
        appendLoftedTube(
            prims[5],
            {QVector3D(0.0f, hipY + 0.04f * H, 0.0f),
             QVector3D(0.0f, hipY - 0.02f * H, 0.0f),
             QVector3D(0.0f, hipY - 0.095f * H, 0.0f)},
            {waistRx * 0.96f, hipRx * 0.94f, hipRx * 0.82f},
            {0.078f * H, 0.082f * H, 0.074f * H},
            {0, 0, 0}, {1, 0, 0}, {0.75f, 1.0f, 1.0f}, 20, 5);
    }

    for (int side : {1, -1}) {
        const std::uint16_t jUp = (side > 0) ? 11 : 14;
        const std::uint16_t jLo = (side > 0) ? 12 : 15;
        const std::uint16_t jFt = (side > 0) ? 13 : 16;
        const QVector3D pHip = bones[jUp].restWorldPos;
        const QVector3D pKne = bones[jLo].restWorldPos;
        const QVector3D pAnk = bones[jFt].restWorldPos;

        const std::uint32_t legMat = params.useSkirt ? 1u : 5u;
        const float legWide = (params.outfitStyle == AnimeOutfitStyle::SamuraiHaori && !params.useSkirt) ? 1.38f : 1.0f;
        const QVector3D pThighStart = params.useSkirt ? (pHip - QVector3D(0.0f, 0.070f * H, 0.0f)) : pHip;
        const float topThighRx = params.useSkirt ? 0.058f * H : 0.068f * H * legWide;
        const float topThighRz = params.useSkirt ? 0.060f * H : 0.072f * H * legWide;
        appendLoftedTube(
            prims[legMat],
            {pThighStart, (pThighStart + pKne) * 0.5f, pKne, (pKne + pAnk) * 0.5f, pAnk},
            {topThighRx, 0.058f * H * legWide, 0.048f * H * legWide, 0.044f * H * legWide, 0.034f * H},
            {topThighRz, 0.060f * H * legWide, 0.048f * H * legWide, 0.046f * H * legWide, 0.036f * H},
            {0, jUp, jUp, jLo, jLo},
            {jUp, jUp, jLo, jLo, jFt},
            {0.35f, 1.0f, 0.5f, 1.0f, 0.85f}, 20, legMat);

        appendLoftedTube(
            prims[6],
            {pAnk + QVector3D(0.0f, 0.03f * H, -0.02f * H),
             QVector3D(pAnk.x(), 0.028f * H, 0.03f * H),
             QVector3D(pAnk.x(), 0.024f * H, 0.135f * H)},
            {0.040f * H, 0.046f * H, 0.028f * H},
            {0.036f * H, 0.032f * H, 0.020f * H},
            {jFt, jFt, jFt}, {jFt, jFt, jFt}, {1.0f, 1.0f, 1.0f}, 10, 6);
    }

    /* Wave 26A: Real 1-Pass Smooth Loop-Style Subdivision + zeux/meshoptimizer GPU Optimization */
    auto blendVertices = [](const VrmVertex &a, const VrmVertex &b) -> VrmVertex {
        VrmVertex m;
        for (int k = 0; k < 3; ++k) {
            m.pos[k] = 0.5f * (a.pos[k] + b.pos[k]);
            m.normal[k] = 0.5f * (a.normal[k] + b.normal[k]);
        }
        const float nLen = std::sqrt(m.normal[0] * m.normal[0] + m.normal[1] * m.normal[1] + m.normal[2] * m.normal[2]);
        if (nLen > 1e-6f) {
            m.normal[0] /= nLen; m.normal[1] /= nLen; m.normal[2] /= nLen;
        } else {
            m.normal[0] = 0.0f; m.normal[1] = 1.0f; m.normal[2] = 0.0f;
        }
        m.uv[0] = 0.5f * (a.uv[0] + b.uv[0]);
        m.uv[1] = 0.5f * (a.uv[1] + b.uv[1]);
        m.materialId = a.materialId;

        /* Merge skinning weights cleanly by joint index and renormalize top-4 */
        struct JW { std::uint16_t j = 0; float w = 0.0f; };
        JW pool[8];
        int poolCount = 0;
        auto accum = [&](std::uint16_t j, float w) {
            if (w <= 1e-5f) return;
            for (int t = 0; t < poolCount; ++t) {
                if (pool[t].j == j) { pool[t].w += w; return; }
            }
            if (poolCount < 8) { pool[poolCount++] = {j, w}; }
        };
        for (int k = 0; k < 4; ++k) accum(a.joints[k], 0.5f * a.weights[k]);
        for (int k = 0; k < 4; ++k) accum(b.joints[k], 0.5f * b.weights[k]);
        std::sort(pool, pool + poolCount, [](const JW &x, const JW &y) { return x.w > y.w; });
        const int keep = std::min(4, poolCount);
        float wSum = 0.0f;
        for (int k = 0; k < keep; ++k) wSum += pool[k].w;
        for (int k = 0; k < 4; ++k) {
            if (k < keep && wSum > 1e-6f) {
                m.joints[k] = pool[k].j;
                m.weights[k] = pool[k].w / wSum;
            } else {
                m.joints[k] = 0;
                m.weights[k] = (k == 0 && wSum <= 1e-6f) ? 1.0f : 0.0f;
            }
        }
        return m;
    };

    auto subdividePrimitiveLoop = [&](VrmPrimitive &pr) {
        if (pr.indices.size() < 12 || pr.vertices.size() >= 4500) return;
        const size_t origVertCount = pr.vertices.size();
        const size_t origTriCount = pr.indices.size() / 3;
        const size_t morphCount = pr.morphTargets.size();
        for (auto &mt : pr.morphTargets) {
            if (mt.positionDeltas.size() != origVertCount) {
                mt.positionDeltas.resize(origVertCount, QVector3D(0.0f, 0.0f, 0.0f));
            }
        }

        std::vector<VrmVertex> newVerts = pr.vertices;
        newVerts.reserve(origVertCount + origTriCount * 2);
        std::vector<std::uint32_t> newIndices;
        newIndices.reserve(origTriCount * 12);
        QHash<quint64, std::uint32_t> edgeMidCache;
        edgeMidCache.reserve(static_cast<qsizetype>(origTriCount * 2));

        auto getMid = [&](std::uint32_t ia, std::uint32_t ib) -> std::uint32_t {
            const std::uint32_t lo = std::min(ia, ib);
            const std::uint32_t hi = std::max(ia, ib);
            const quint64 key = (static_cast<quint64>(lo) << 32) | static_cast<quint64>(hi);
            const auto it = edgeMidCache.constFind(key);
            if (it != edgeMidCache.constEnd()) return *it;
            const std::uint32_t midIdx = static_cast<std::uint32_t>(newVerts.size());
            newVerts.push_back(blendVertices(pr.vertices[lo], pr.vertices[hi]));
            for (size_t mi = 0; mi < morphCount; ++mi) {
                const QVector3D dAvg = (pr.morphTargets[mi].positionDeltas[lo] + pr.morphTargets[mi].positionDeltas[hi]) * 0.5f;
                pr.morphTargets[mi].positionDeltas.push_back(dAvg);
            }
            edgeMidCache.insert(key, midIdx);
            return midIdx;
        };

        /* Track interior neighbor sums for gentle Loop-style smoothing pass */
        std::vector<QVector3D> nSum(origVertCount, QVector3D(0.0f, 0.0f, 0.0f));
        std::vector<int> nCnt(origVertCount, 0);
        for (size_t t = 0; t + 2 < pr.indices.size(); t += 3) {
            const std::uint32_t i0 = pr.indices[t + 0];
            const std::uint32_t i1 = pr.indices[t + 1];
            const std::uint32_t i2 = pr.indices[t + 2];
            if (i0 >= origVertCount || i1 >= origVertCount || i2 >= origVertCount) continue;
            const QVector3D p0(pr.vertices[i0].pos[0], pr.vertices[i0].pos[1], pr.vertices[i0].pos[2]);
            const QVector3D p1(pr.vertices[i1].pos[0], pr.vertices[i1].pos[1], pr.vertices[i1].pos[2]);
            const QVector3D p2(pr.vertices[i2].pos[0], pr.vertices[i2].pos[1], pr.vertices[i2].pos[2]);
            nSum[i0] += p1 + p2; nCnt[i0] += 2;
            nSum[i1] += p0 + p2; nCnt[i1] += 2;
            nSum[i2] += p0 + p1; nCnt[i2] += 2;

            const std::uint32_t m01 = getMid(i0, i1);
            const std::uint32_t m12 = getMid(i1, i2);
            const std::uint32_t m20 = getMid(i2, i0);
            newIndices.insert(newIndices.end(), {i0, m01, m20,  i1, m12, m01,  i2, m20, m12,  m01, m12, m20});
        }

        /* Relax original vertices softly, welding UV-seam duplicates by quantized position */
        struct PosKey3 { qint32 x, y, z; };
        auto packPos = [](const VrmVertex &v) -> quint64 {
            const qint64 qx = std::llround(v.pos[0] * 10000.0f) & 0x1FFFFFLL;
            const qint64 qy = std::llround(v.pos[1] * 10000.0f) & 0x1FFFFFLL;
            const qint64 qz = std::llround(v.pos[2] * 10000.0f) & 0x1FFFFFLL;
            return static_cast<quint64>((qx << 42) | (qy << 21) | qz);
        };
        QHash<quint64, int> posDupCount;
        for (size_t vi = 0; vi < origVertCount; ++vi) {
            posDupCount[packPos(pr.vertices[vi])] += 1;
        }
        const float smoothAlpha = (morphCount > 0) ? 0.14f : 0.20f;
        const bool isRadialCloth = (pr.materialIndex == 3 || pr.materialIndex == 5 || pr.materialIndex == 6);
        for (size_t vi = 0; vi < origVertCount; ++vi) {
            /* Pin UV-seam duplicate vertices so cylinder seams never pull apart */
            if (posDupCount.value(packPos(pr.vertices[vi]), 1) > 1) continue;
            if (nCnt[vi] >= 6) {
                const QVector3D orig(newVerts[vi].pos[0], newVerts[vi].pos[1], newVerts[vi].pos[2]);
                const QVector3D avg = nSum[vi] / static_cast<float>(nCnt[vi]);
                QVector3D next = orig * (1.0f - smoothAlpha) + avg * smoothAlpha;
                /* Preserve radial distance from Y-axis strictly on torso/skirt/obi cloth shells */
                if (morphCount == 0 && isRadialCloth) {
                    const float rOrig = std::hypot(orig.x(), orig.z());
                    const float rNext = std::hypot(next.x(), next.z());
                    if (rOrig > 1e-4f && rNext > 1e-4f && rNext < rOrig) {
                        const float k = rOrig / rNext;
                        next.setX(next.x() * k);
                        next.setZ(next.z() * k);
                    }
                }
                newVerts[vi].pos[0] = next.x();
                newVerts[vi].pos[1] = next.y();
                newVerts[vi].pos[2] = next.z();
            }
        }
        pr.vertices = std::move(newVerts);
        pr.indices = std::move(newIndices);
        /* Recompute smooth vertex normals after subdivision relaxation */
        if (morphCount == 0) {
            std::vector<QVector3D> accN(pr.vertices.size(), QVector3D(0.0f, 0.0f, 0.0f));
            for (size_t t = 0; t + 2 < pr.indices.size(); t += 3) {
                const std::uint32_t i0 = pr.indices[t + 0];
                const std::uint32_t i1 = pr.indices[t + 1];
                const std::uint32_t i2 = pr.indices[t + 2];
                if (i0 >= pr.vertices.size() || i1 >= pr.vertices.size() || i2 >= pr.vertices.size()) continue;
                const QVector3D p0(pr.vertices[i0].pos[0], pr.vertices[i0].pos[1], pr.vertices[i0].pos[2]);
                const QVector3D p1(pr.vertices[i1].pos[0], pr.vertices[i1].pos[1], pr.vertices[i1].pos[2]);
                const QVector3D p2(pr.vertices[i2].pos[0], pr.vertices[i2].pos[1], pr.vertices[i2].pos[2]);
                const QVector3D fn = QVector3D::crossProduct(p1 - p0, p2 - p0);
                if (std::isfinite(fn.x()) && std::isfinite(fn.y()) && std::isfinite(fn.z())) {
                    accN[i0] += fn; accN[i1] += fn; accN[i2] += fn;
                }
            }
            for (size_t vi = 0; vi < pr.vertices.size(); ++vi) {
                if (accN[vi].lengthSquared() > 1e-12f) {
                    const QVector3D n = accN[vi].normalized();
                    pr.vertices[vi].normal[0] = n.x();
                    pr.vertices[vi].normal[1] = n.y();
                    pr.vertices[vi].normal[2] = n.z();
                }
            }
        }
    };

    QVector3D bMin( 1e9f,  1e9f,  1e9f);
    QVector3D bMax(-1e9f, -1e9f, -1e9f);
    for (size_t pIdx = 0; pIdx < prims.size(); ++pIdx) {
        VrmPrimitive &pr = prims[pIdx];
        if (pr.vertices.empty() || pr.indices.empty()) continue;
        if (!pr.morphTargets.empty()) {
            /* Guarantee every morph target matches vertex count cleanly */
            for (auto &mt : pr.morphTargets) {
                if (mt.positionDeltas.size() != pr.vertices.size()) {
                    mt.positionDeltas.resize(pr.vertices.size(), QVector3D(0.0f, 0.0f, 0.0f));
                }
            }
        }
        /* Subdivide organic hero surfaces (skin/head, hair, inner/outer cloth, boots, accessories) */
        if (pIdx == 1 || pIdx == 3 || pIdx == 4 || pIdx == 5 || pIdx == 6 || pIdx == 10) {
            subdividePrimitiveLoop(pr);
        }

        /* Optimize GPU vertex cache, overdraw, and fetch locality via zeux/meshoptimizer */
        if (pr.indices.size() >= 3 && !pr.vertices.empty()) {
            meshopt_optimizeVertexCache(pr.indices.data(), pr.indices.data(), pr.indices.size(), pr.vertices.size());
            meshopt_optimizeOverdraw(pr.indices.data(), pr.indices.data(), pr.indices.size(),
                                     &pr.vertices[0].pos[0], pr.vertices.size(), sizeof(VrmVertex), 1.05f);
            std::vector<unsigned int> remap(pr.vertices.size());
            const size_t usedVerts = meshopt_optimizeVertexFetchRemap(remap.data(), pr.indices.data(), pr.indices.size(), pr.vertices.size());
            std::vector<VrmVertex> optVerts(usedVerts);
            meshopt_remapVertexBuffer(optVerts.data(), pr.vertices.data(), pr.vertices.size(), sizeof(VrmVertex), remap.data());
            meshopt_remapIndexBuffer(pr.indices.data(), pr.indices.data(), pr.indices.size(), remap.data());
            for (auto &mt : pr.morphTargets) {
                std::vector<QVector3D> optDeltas(usedVerts, QVector3D(0.0f, 0.0f, 0.0f));
                for (size_t ov = 0; ov < pr.vertices.size(); ++ov) {
                    const unsigned int nv = remap[ov];
                    if (nv < usedVerts && ov < mt.positionDeltas.size()) {
                        optDeltas[nv] = mt.positionDeltas[ov];
                    }
                }
                mt.positionDeltas = std::move(optDeltas);
            }
            pr.vertices = std::move(optVerts);
        }

        /* Wave 39: Bake seam-welded angle-weighted smooth outline normals for crack-free hulls */
        MeshSculptKernel::computeSmoothOutlineNormals(pr);

        for (const VrmVertex &v : pr.vertices) {
            bMin.setX(std::min(bMin.x(), v.pos[0]));
            bMin.setY(std::min(bMin.y(), v.pos[1]));
            bMin.setZ(std::min(bMin.z(), v.pos[2]));
            bMax.setX(std::max(bMax.x(), v.pos[0]));
            bMax.setY(std::max(bMax.y(), v.pos[1]));
            bMax.setZ(std::max(bMax.z(), v.pos[2]));
        }
        mesh.primitives.push_back(std::move(pr));
    }
    model.boundsMin = bMin;
    model.boundsMax = bMax;

    /* Wave 40: Fast AVX2 tinybvh raytraced cavity AO bake (8 hemisphere rays/vertex) */
    MeshRaytracerBvh::bakeRaytracedAo(model, 8, 0.20f);

    model.humanoid.nodeRestWorldRotations.resize(model.nodes.size(), QQuaternion());
    for (VrmNode &n : model.nodes) {
        n.restWorldRotation = QQuaternion();
    }

    return model;
}

} // namespace Render3D
