#include "KalidoPoseSolver.h"

#include <QPainter>
#include <QVector2D>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace CrowAi
{
namespace
{

constexpr float kRadToDeg = 57.2957795f;

float clampDeg(float v, float lo, float hi)
{
    if (!std::isfinite(v)) {
        return 0.0f;
    }
    return std::clamp(v, lo, hi);
}

QVector2D dir2(const Keypoint2D &a, const Keypoint2D &b)
{
    QVector2D d(b.x - a.x, b.y - a.y);
    const float len = d.length();
    if (len < 1e-4f) {
        return QVector2D(0.0f, 1.0f);
    }
    return d / len;
}

float signedAngleDeg(const QVector2D &from, const QVector2D &to)
{
    const float dot = std::clamp(QVector2D::dotProduct(from, to), -1.0f, 1.0f);
    const float det = from.x() * to.y() - from.y() * to.x();
    return std::atan2(det, dot) * kRadToDeg;
}

bool validKp(const Keypoint2D &k, float minConf)
{
    return k.score >= minConf && std::isfinite(k.x) && std::isfinite(k.y);
}

void pushRot(QList<Panel3DBoneRotation> &out, const QString &bone, float pitch, float yaw, float roll)
{
    Panel3DBoneRotation br;
    br.boneName = bone;
    br.pitchDeg = clampDeg(pitch, -135.0f, 135.0f);
    br.yawDeg = clampDeg(yaw, -110.0f, 110.0f);
    br.rollDeg = clampDeg(roll, -155.0f, 155.0f);
    out.append(br);
}

} // namespace

QList<Panel3DBoneRotation> KalidoPoseSolver::solveVrmPoseFromKeypoints(
    const std::array<Keypoint2D, 17> &kp,
    float minConfidence)
{
    QList<Panel3DBoneRotation> rots;

    /* MoveNet indices:
     * 0=nose, 1=lEye, 2=rEye, 3=lEar, 4=rEar,
     * 5=lShoulder, 6=rShoulder, 7=lElbow, 8=rElbow, 9=lWrist, 10=rWrist,
     * 11=lHip, 12=rHip, 13=lKnee, 14=rKnee, 15=lAnkle, 16=rAnkle.
     * Note: MoveNet image X runs left->right, Y runs top->bottom. In viewer space,
     * character left (+X viewer right when facing camera) corresponds to kp[5/7/9/11/13/15]. */
    const bool hasShoulders = validKp(kp[5], minConfidence) && validKp(kp[6], minConfidence);
    const bool hasHips = validKp(kp[11], minConfidence) && validKp(kp[12], minConfidence);

    /* Spine & Chest lateral tilt / lean */
    float spineRoll = 0.0f;
    float spinePitch = 0.0f;
    float spineYaw = 0.0f;
    if (hasShoulders && hasHips) {
        const Keypoint2D midShoulder{
            0.5f * (kp[5].x + kp[6].x),
            0.5f * (kp[5].y + kp[6].y),
            1.0f
        };
        const Keypoint2D midHip{
            0.5f * (kp[11].x + kp[12].x),
            0.5f * (kp[11].y + kp[12].y),
            1.0f
        };
        const QVector2D torsoUp = dir2(midHip, midShoulder); // normally (0, -1)
        const float leanAngle = signedAngleDeg(QVector2D(0.0f, -1.0f), torsoUp);
        spineRoll = clampDeg(-leanAngle * 0.65f, -32.0f, 32.0f);

        const float shoulderSpanX = kp[5].x - kp[6].x;
        const float torsoH = std::max(0.08f, std::abs(midHip.y - midShoulder.y));
        const float depthRatio = std::clamp(std::abs(shoulderSpanX) / (torsoH * 0.85f), 0.15f, 1.25f);
        spineYaw = clampDeg((1.0f - std::min(depthRatio, 1.0f)) * 28.0f * (kp[5].y < kp[6].y ? -1.0f : 1.0f), -35.0f, 35.0f);
        spinePitch = clampDeg((1.0f - std::clamp(torsoH / 0.34f, 0.45f, 1.0f)) * 22.0f, 0.0f, 22.0f);
        pushRot(rots, QStringLiteral("spine"), spinePitch * 0.55f, spineYaw * 0.55f, spineRoll * 0.55f);
        pushRot(rots, QStringLiteral("chest"), spinePitch * 0.45f, spineYaw * 0.45f, spineRoll * 0.45f);
    }

    /* Head tilt & gaze toward nose vs shoulders/eyes */
    if (validKp(kp[0], minConfidence) && hasShoulders) {
        const float midShX = 0.5f * (kp[5].x + kp[6].x);
        const float shW = std::max(0.06f, std::abs(kp[5].x - kp[6].x));
        const float noseOffset = (kp[0].x - midShX) / shW;
        const float headYaw = clampDeg(noseOffset * -42.0f, -45.0f, 45.0f);

        float headRoll = 0.0f;
        if (validKp(kp[1], minConfidence) && validKp(kp[2], minConfidence)) {
            const float eyeDy = kp[1].y - kp[2].y;
            const float eyeDx = std::max(0.01f, std::abs(kp[1].x - kp[2].x));
            headRoll = clampDeg(std::atan2(eyeDy, eyeDx) * kRadToDeg * -0.75f, -28.0f, 28.0f);
        }
        const float headNeckDist = (0.5f * (kp[5].y + kp[6].y) - kp[0].y) / shW;
        const float headPitch = clampDeg((0.68f - headNeckDist) * 32.0f, -24.0f, 26.0f);
        pushRot(rots, QStringLiteral("head"), headPitch, headYaw, headRoll);
    }

    /* Normalized shoulder span lets us recover forward (+Z) foreshortening cleanly. */
    const float shWidth = hasShoulders
        ? std::max(0.08f, std::hypot(kp[5].x - kp[6].x, kp[5].y - kp[6].y))
        : 0.18f;

    /* Left Arm: MoveNet indices 5 (leftShoulder) -> 7 (leftElbow) -> 9 (leftWrist)
     * VRM NormalizedBoneRig (+Z forward, +X character-left, +Y up):
     *   - roll around +Z: negative drops left (+X) arm down, positive raises up.
     *   - yaw  around +Y: NEGATIVE swings left (+X) arm & elbow FORWARD (+Z)! */
    if (validKp(kp[5], minConfidence) && validKp(kp[7], minConfidence)) {
        const QVector2D vUpper = dir2(kp[5], kp[7]);
        const float len2D = std::hypot(kp[7].x - kp[5].x, kp[7].y - kp[5].y);
        const float armRatio = len2D / shWidth;
        const float fwdRatio = std::clamp((0.88f - armRatio) / 0.50f, 0.0f, 1.0f);

        const float armAngle = signedAngleDeg(QVector2D(1.0f, 0.0f), vUpper);
        const float upperRoll = clampDeg(-armAngle * (1.0f - 0.78f * fwdRatio), -105.0f, 125.0f);
        const float upperYaw = clampDeg(-16.0f - fwdRatio * 68.0f, -88.0f, -8.0f);
        pushRot(rots, QStringLiteral("leftUpperArm"), 4.0f, upperYaw, upperRoll);

        if (validKp(kp[9], minConfidence)) {
            const QVector2D vFore = dir2(kp[7], kp[9]);
            const float bend = std::abs(signedAngleDeg(vUpper, vFore));
            const float foreLen = std::hypot(kp[9].x - kp[7].x, kp[9].y - kp[7].y);
            const float foreFwd = std::clamp((0.82f - foreLen / shWidth) * 65.0f, 0.0f, 45.0f);
            const float lowerYaw = clampDeg(-(bend * 0.85f + foreFwd), -128.0f, -8.0f);
            const float lowerRoll = clampDeg(vFore.x() < 0.0f ? -12.0f : 6.0f, -30.0f, 30.0f);
            pushRot(rots, QStringLiteral("leftLowerArm"), 0.0f, lowerYaw, lowerRoll);
        }
    }

    /* Right Arm: MoveNet indices 6 (rightShoulder) -> 8 (rightElbow) -> 10 (rightWrist)
     * VRM NormalizedBoneRig (+Z forward, -X character-right, +Y up):
     *   - roll around +Z: positive drops right (-X) arm down, negative raises up.
     *   - yaw  around +Y: POSITIVE swings right (-X) arm & elbow FORWARD (+Z)! */
    if (validKp(kp[6], minConfidence) && validKp(kp[8], minConfidence)) {
        const QVector2D vUpper = dir2(kp[6], kp[8]);
        const float len2D = std::hypot(kp[8].x - kp[6].x, kp[8].y - kp[6].y);
        const float armRatio = len2D / shWidth;
        const float fwdRatio = std::clamp((0.88f - armRatio) / 0.50f, 0.0f, 1.0f);

        const float armAngle = signedAngleDeg(QVector2D(-1.0f, 0.0f), vUpper);
        const float upperRoll = clampDeg(-armAngle * (1.0f - 0.78f * fwdRatio), -125.0f, 105.0f);
        const float upperYaw = clampDeg(16.0f + fwdRatio * 68.0f, 8.0f, 88.0f);
        pushRot(rots, QStringLiteral("rightUpperArm"), 4.0f, upperYaw, upperRoll);

        if (validKp(kp[10], minConfidence)) {
            const QVector2D vFore = dir2(kp[8], kp[10]);
            const float bend = std::abs(signedAngleDeg(vUpper, vFore));
            const float foreLen = std::hypot(kp[10].x - kp[8].x, kp[10].y - kp[8].y);
            const float foreFwd = std::clamp((0.82f - foreLen / shWidth) * 65.0f, 0.0f, 45.0f);
            const float lowerYaw = clampDeg(bend * 0.85f + foreFwd, 8.0f, 128.0f);
            const float lowerRoll = clampDeg(vFore.x() > 0.0f ? 12.0f : -6.0f, -30.0f, 30.0f);
            pushRot(rots, QStringLiteral("rightLowerArm"), 0.0f, lowerYaw, lowerRoll);
        }
    }

    /* Left Leg: 11 (leftHip) -> 13 (leftKnee) -> 15 (leftAnkle) */
    if (validKp(kp[11], minConfidence) && validKp(kp[13], minConfidence)) {
        const QVector2D vThigh = dir2(kp[11], kp[13]);
        const float legAngle = signedAngleDeg(QVector2D(0.0f, 1.0f), vThigh);
        const float hipRoll = clampDeg(-legAngle * 0.72f, -45.0f, 55.0f);
        const float thighLen = std::hypot(kp[13].x - kp[11].x, kp[13].y - kp[11].y);
        const float hipPitch = clampDeg((0.24f - std::min(thighLen, 0.24f)) * -210.0f, -72.0f, 15.0f);
        pushRot(rots, QStringLiteral("leftUpperLeg"), hipPitch, 0.0f, hipRoll);

        if (validKp(kp[15], minConfidence)) {
            const QVector2D vShin = dir2(kp[13], kp[15]);
            const float kneeBend = std::abs(signedAngleDeg(vThigh, vShin));
            pushRot(rots, QStringLiteral("leftLowerLeg"), clampDeg(kneeBend * 0.9f, 0.0f, 120.0f), 0.0f, 0.0f);
        }
    }

    /* Right Leg: 12 (rightHip) -> 14 (rightKnee) -> 16 (rightAnkle) */
    if (validKp(kp[12], minConfidence) && validKp(kp[14], minConfidence)) {
        const QVector2D vThigh = dir2(kp[12], kp[14]);
        const float legAngle = signedAngleDeg(QVector2D(0.0f, 1.0f), vThigh);
        const float hipRoll = clampDeg(-legAngle * 0.72f, -55.0f, 45.0f);
        const float thighLen = std::hypot(kp[14].x - kp[12].x, kp[14].y - kp[12].y);
        const float hipPitch = clampDeg((0.24f - std::min(thighLen, 0.24f)) * -210.0f, -72.0f, 15.0f);
        pushRot(rots, QStringLiteral("rightUpperLeg"), hipPitch, 0.0f, hipRoll);

        if (validKp(kp[16], minConfidence)) {
            const QVector2D vShin = dir2(kp[14], kp[16]);
            const float kneeBend = std::abs(signedAngleDeg(vThigh, vShin));
            pushRot(rots, QStringLiteral("rightLowerLeg"), clampDeg(kneeBend * 0.9f, 0.0f, 120.0f), 0.0f, 0.0f);
        }
    }

    return rots;
}

QImage KalidoPoseSolver::drawSkeletonOverlay(
    const QImage &sourceImage,
    const std::array<Keypoint2D, 17> &kp,
    float minConfidence)
{
    if (sourceImage.isNull()) {
        return {};
    }
    QImage out = sourceImage.convertToFormat(QImage::Format_RGBA8888);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);

    const float w = static_cast<float>(out.width());
    const float h = static_cast<float>(out.height());

    struct Edge { int a; int b; bool isRight; };
    const Edge edges[] = {
        {0, 1, false}, {0, 2, true}, {1, 3, false}, {2, 4, true},
        {5, 6, false}, {5, 7, false}, {7, 9, false},
        {6, 8, true}, {8, 10, true},
        {5, 11, false}, {6, 12, true}, {11, 12, false},
        {11, 13, false}, {13, 15, false},
        {12, 14, true}, {14, 16, true}
    };

    const float lineThick = std::clamp(w / 110.0f, 2.2f, 5.5f);
    for (const Edge &e : edges) {
        if (!validKp(kp[e.a], minConfidence) || !validKp(kp[e.b], minConfidence)) {
            continue;
        }
        const QPointF p1(kp[e.a].x * w, kp[e.a].y * h);
        const QPointF p2(kp[e.b].x * w, kp[e.b].y * h);
        p.setPen(QPen(QColor(16, 20, 28, 220), lineThick + 2.0f, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(p1, p2);
        p.setPen(QPen(e.isRight ? QColor(QStringLiteral("#38bdf8")) : QColor(QStringLiteral("#dc3d34")),
                      lineThick, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(p1, p2);
    }

    const float ptR = std::clamp(w / 95.0f, 3.0f, 6.5f);
    for (int i = 0; i < 17; ++i) {
        if (!validKp(kp[i], minConfidence)) {
            continue;
        }
        const QPointF pt(kp[i].x * w, kp[i].y * h);
        p.setPen(QPen(QColor(QStringLiteral("#10131a")), 1.5));
        p.setBrush(QColor(QStringLiteral("#eef1f6")));
        p.drawEllipse(pt, ptR, ptR);
    }
    p.end();
    return out;
}

QImage KalidoPoseSolver::drawWholeBodyOverlay(
    const QImage &sourceImage,
    const WholeBody133Keypoints &wb,
    float minConfidence)
{
    QImage out = drawSkeletonOverlay(sourceImage, wb.body, minConfidence);
    if (out.isNull()) {
        return {};
    }
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    const float w = static_cast<float>(out.width());
    const float h = static_cast<float>(out.height());

    if (wb.hasHands) {
        static constexpr int kHandEdges[20][2] = {
            {0, 1}, {1, 2}, {2, 3}, {3, 4},
            {0, 5}, {5, 6}, {6, 7}, {7, 8},
            {0, 9}, {9, 10}, {10, 11}, {11, 12},
            {0, 13}, {13, 14}, {14, 15}, {15, 16},
            {0, 17}, {17, 18}, {18, 19}, {19, 20}
        };
        const float handThick = std::clamp(w / 210.0f, 1.3f, 3.0f);
        const float handR = std::clamp(w / 180.0f, 1.8f, 3.5f);
        auto drawHand = [&](const std::array<Keypoint2D, 21> &hand, const QColor &col) {
            p.setPen(QPen(col, handThick, Qt::SolidLine, Qt::RoundCap));
            for (const auto &e : kHandEdges) {
                const Keypoint2D &a = hand[static_cast<size_t>(e[0])];
                const Keypoint2D &b = hand[static_cast<size_t>(e[1])];
                if (validKp(a, minConfidence) && validKp(b, minConfidence)) {
                    p.drawLine(QPointF(a.x * w, a.y * h), QPointF(b.x * w, b.y * h));
                }
            }
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            for (int i = 0; i < 21; ++i) {
                const Keypoint2D &pt = hand[static_cast<size_t>(i)];
                if (validKp(pt, minConfidence)) {
                    p.drawEllipse(QPointF(pt.x * w, pt.y * h), handR, handR);
                }
            }
        };
        drawHand(wb.leftHand, QColor(QStringLiteral("#f97316")));
        drawHand(wb.rightHand, QColor(QStringLiteral("#22d3ee")));
    }

    if (wb.hasFace) {
        const float faceThick = std::clamp(w / 260.0f, 1.1f, 2.2f);
        const QColor faceCol(QStringLiteral("#facc15"));
        p.setPen(QPen(faceCol, faceThick, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        auto drawPolyline = [&](int start, int end, bool closed) {
            for (int i = start; i < end; ++i) {
                const Keypoint2D &a = wb.face[static_cast<size_t>(i)];
                const Keypoint2D &b = wb.face[static_cast<size_t>(i + 1)];
                if (validKp(a, minConfidence) && validKp(b, minConfidence)) {
                    p.drawLine(QPointF(a.x * w, a.y * h), QPointF(b.x * w, b.y * h));
                }
            }
            if (closed) {
                const Keypoint2D &a = wb.face[static_cast<size_t>(end)];
                const Keypoint2D &b = wb.face[static_cast<size_t>(start)];
                if (validKp(a, minConfidence) && validKp(b, minConfidence)) {
                    p.drawLine(QPointF(a.x * w, a.y * h), QPointF(b.x * w, b.y * h));
                }
            }
        };
        drawPolyline(17, 21, false); // right/left brow
        drawPolyline(22, 26, false); // other brow
        drawPolyline(36, 41, true);  // eye loop 1
        drawPolyline(42, 47, true);  // eye loop 2
        drawPolyline(48, 59, true);  // outer mouth loop
    }

    p.end();
    return out;
}

WholeBodySolveResult KalidoPoseSolver::solveWholeBody133(
    const WholeBody133Keypoints &wb,
    float minConfidence)
{
    WholeBodySolveResult res;
    res.boneRotations = solveVrmPoseFromKeypoints(wb.body, minConfidence);
    res.solvedBodyBones = static_cast<int>(res.boneRotations.size());

    /* 30-Finger VRM 1.0 Anatomical Curl Solver (matches PoseEngine::buildHandPoseRotations bone names) */
    auto jointBendDeg = [&](const Keypoint2D &a, const Keypoint2D &b, const Keypoint2D &c) -> float {
        if (!validKp(a, minConfidence) || !validKp(b, minConfidence) || !validKp(c, minConfidence)) {
            return 0.0f;
        }
        const QVector2D v1 = dir2(a, b);
        const QVector2D v2 = dir2(b, c);
        const float dot = std::clamp(QVector2D::dotProduct(v1, v2), -1.0f, 1.0f);
        return clampDeg(std::acos(dot) * kRadToDeg, -15.0f, 95.0f);
    };

    auto solveHand = [&](bool isLeft, const std::array<Keypoint2D, 21> &hand) {
        const QString side = isLeft ? QStringLiteral("left") : QStringLiteral("right");
        const float curlSign = isLeft ? -1.0f : 1.0f;
        struct FingerMap { const char *name; int a; int b; int c; int d; };
        static constexpr FingerMap kFingers[5] = {
            {"Thumb",  1,  2,  3,  4},
            {"Index",  5,  6,  7,  8},
            {"Middle", 9, 10, 11, 12},
            {"Ring",  13, 14, 15, 16},
            {"Little",17, 18, 19, 20}
        };
        for (const FingerMap &f : kFingers) {
            const float prox = wb.hasHands ? jointBendDeg(hand[0], hand[f.a], hand[f.b]) : 8.0f;
            const float inter = wb.hasHands ? jointBendDeg(hand[f.a], hand[f.b], hand[f.c]) : 12.0f;
            const float dist = wb.hasHands ? jointBendDeg(hand[f.b], hand[f.c], hand[f.d]) : 8.0f;
            const QString prefix = side + QString::fromLatin1(f.name);
            pushRot(res.boneRotations, prefix + QStringLiteral("Proximal"), 0.0f, 0.0f, clampDeg(prox, -12.0f, 88.0f) * curlSign);
            pushRot(res.boneRotations, prefix + QStringLiteral("Intermediate"), 0.0f, 0.0f, clampDeg(inter, -8.0f, 92.0f) * curlSign);
            pushRot(res.boneRotations, prefix + QStringLiteral("Distal"), 0.0f, 0.0f, clampDeg(dist, -6.0f, 75.0f) * curlSign);
            res.solvedFingerBones += 3;
        }
    };
    if (wb.hasHands) {
        solveHand(true, wb.leftHand);
        solveHand(false, wb.rightHand);
    }

    /* 68-Landmark Facial Expression Solver (EAR blink, MAR surprised, smile corner lift, brow furrow) */
    auto faceValid = [&](std::initializer_list<int> idxs) -> bool {
        for (int idx : idxs) {
            if (!validKp(wb.face[static_cast<size_t>(idx)], minConfidence)) return false;
        }
        return true;
    };
    if (wb.hasFace && faceValid({21, 22, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 54, 62, 66})) {
        auto dist2 = [](const Keypoint2D &a, const Keypoint2D &b) {
            return std::hypot(b.x - a.x, b.y - a.y);
        };
        const float lEyeW = std::max(1e-4f, dist2(wb.face[36], wb.face[39]));
        const float lEyeH = 0.5f * (dist2(wb.face[37], wb.face[41]) + dist2(wb.face[38], wb.face[40]));
        const float rEyeW = std::max(1e-4f, dist2(wb.face[42], wb.face[45]));
        const float rEyeH = 0.5f * (dist2(wb.face[43], wb.face[47]) + dist2(wb.face[44], wb.face[46]));
        const float ear = 0.5f * ((lEyeH / lEyeW) + (rEyeH / rEyeW));

        const float mouthW = std::max(1e-4f, dist2(wb.face[48], wb.face[54]));
        const float mouthH = dist2(wb.face[62], wb.face[66]);
        const float mar = mouthH / mouthW;

        const float mouthCornerY = 0.5f * (wb.face[48].y + wb.face[54].y);
        const float mouthCenterY = 0.5f * (wb.face[62].y + wb.face[66].y);
        const float smileLift = (mouthCenterY - mouthCornerY) / mouthW; // positive = corners higher than center

        const float browInnerY = 0.5f * (wb.face[21].y + wb.face[22].y);
        const float eyeCenterY = 0.5f * (wb.face[37].y + wb.face[44].y);
        const float browGap = (eyeCenterY - browInnerY) / std::max(1e-4f, lEyeW + rEyeW);

        if (ear < 0.16f) {
            res.detectedExpression = QStringLiteral("blink");
            res.expressionWeight = std::clamp((0.24f - ear) / 0.14f, 0.45f, 1.0f);
        } else if (mar > 0.42f) {
            res.detectedExpression = QStringLiteral("surprised");
            res.expressionWeight = std::clamp((mar - 0.30f) / 0.45f, 0.45f, 1.0f);
        } else if (smileLift > 0.08f) {
            res.detectedExpression = QStringLiteral("happy");
            res.expressionWeight = std::clamp(smileLift / 0.22f, 0.45f, 1.0f);
        } else if (browGap < 0.24f) {
            res.detectedExpression = QStringLiteral("angry");
            res.expressionWeight = std::clamp((0.36f - browGap) / 0.22f, 0.45f, 1.0f);
        }
    }

    return res;
}

} // namespace CrowAi
