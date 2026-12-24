#include "PoseEngine.h"
#include "NormalizedBoneRig.h"

#include <QtMath>
#include <QMatrix3x3>
#include <algorithm>
#include <cmath>

namespace Render3D
{
namespace
{

QQuaternion eulerDeg(float pitchDeg, float yawDeg, float rollDeg)
{
    /* Intrinsic Pitch(X), Yaw(Y), Roll(Z) normalized bone space rotation. */
    const QQuaternion qx = QQuaternion::fromAxisAndAngle(QVector3D(1.0f, 0.0f, 0.0f), pitchDeg);
    const QQuaternion qy = QQuaternion::fromAxisAndAngle(QVector3D(0.0f, 1.0f, 0.0f), yawDeg);
    const QQuaternion qz = QQuaternion::fromAxisAndAngle(QVector3D(0.0f, 0.0f, 1.0f), rollDeg);
    return (qy * qx * qz).normalized();
}

void setBone(QMap<QString, QQuaternion> &map, const char *name, float pitch, float yaw, float roll)
{
    map.insert(QString::fromLatin1(name), eulerDeg(pitch, yaw, roll));
}

QString canonicalExpressionName(const QString &name)
{
    const QString low = name.trimmed().toLower();
    if (low == QLatin1String("happy") || low == QLatin1String("joy") || low == QLatin1String("smile")) {
        return QStringLiteral("happy");
    }
    if (low == QLatin1String("angry") || low == QLatin1String("rage")) {
        return QStringLiteral("angry");
    }
    if (low == QLatin1String("sad") || low == QLatin1String("sorrow")) {
        return QStringLiteral("sad");
    }
    if (low == QLatin1String("surprised") || low == QLatin1String("surprise") || low == QLatin1String("fun")) {
        return QStringLiteral("surprised");
    }
    if (low == QLatin1String("blink") || low == QLatin1String("blink_r") || low == QLatin1String("blink_l")) {
        return QStringLiteral("blink");
    }
    return QStringLiteral("neutral");
}

void computeSceneBounds(
    const std::vector<PosedCharacterInstance> &characters,
    QVector3D &outMin,
    QVector3D &outMax,
    bool includeStaticProps = true)
{
    bool hasHumanoids = false;
    if (!includeStaticProps) {
        for (const PosedCharacterInstance &ch : characters) {
            if (ch.model && !ch.model->humanoid.boneNameToNodeIndex.isEmpty()) {
                hasHumanoids = true;
                break;
            }
        }
    }

    bool any = false;
    QVector3D bmin(1e6f, 1e6f, 1e6f);
    QVector3D bmax(-1e6f, -1e6f, -1e6f);

    for (const PosedCharacterInstance &ch : characters) {
        if (!ch.model) {
            continue;
        }
        if (hasHumanoids && ch.model->humanoid.boneNameToNodeIndex.isEmpty()) {
            continue;
        }
        const QVector3D mmin = ch.model->boundsMin * ch.scale;
        const QVector3D mmax = ch.model->boundsMax * ch.scale;
        /* Conservative XZ rotation expansion around ch.position */
        const float maxXz = std::max({std::abs(mmin.x()), std::abs(mmax.x()), std::abs(mmin.z()), std::abs(mmax.z())});
        const QVector3D lo(ch.position.x() - maxXz, ch.position.y() + mmin.y(), ch.position.z() - maxXz);
        const QVector3D hi(ch.position.x() + maxXz, ch.position.y() + mmax.y(), ch.position.z() + maxXz);
        bmin.setX(std::min(bmin.x(), lo.x()));
        bmin.setY(std::min(bmin.y(), lo.y()));
        bmin.setZ(std::min(bmin.z(), lo.z()));
        bmax.setX(std::max(bmax.x(), hi.x()));
        bmax.setY(std::max(bmax.y(), hi.y()));
        bmax.setZ(std::max(bmax.z(), hi.z()));
        any = true;
    }

    if (!any) {
        outMin = QVector3D(-0.45f, 0.0f, -0.45f);
        outMax = QVector3D(0.45f, 1.65f, 0.45f);
    } else {
        outMin = bmin;
        outMax = bmax;
    }
}

} // namespace

QStringList PoseEngine::availablePosePresets()
{
    return {
        QStringLiteral("Neutral"),
        QStringLiteral("Hero Confident"),
        QStringLiteral("Action Punch"),
        QStringLiteral("Dramatic Guard"),
        QStringLiteral("Over Shoulder"),
        QStringLiteral("Seated Calm"),
        QStringLiteral("Katana Draw"),
        QStringLiteral("Dynamic Run"),
        QStringLiteral("Midair Leap"),
        QStringLiteral("Pointing Accuse"),
        QStringLiteral("Kneeling Despair"),
        QStringLiteral("Arms Crossed"),
        QStringLiteral("Victory Peace"),
        QStringLiteral("Whisper Lean")
    };
}

QStringList PoseEngine::availableHandPosePresets()
{
    return {
        QStringLiteral("Relaxed"),
        QStringLiteral("Open Palm"),
        QStringLiteral("Closed Fist"),
        QStringLiteral("Pointing"),
        QStringLiteral("Peace V"),
        QStringLiteral("Sword Grip"),
        QStringLiteral("Gun Finger"),
        QStringLiteral("Dramatic Claw")
    };
}

QMap<QString, QQuaternion> PoseEngine::buildHandPoseRotations(
    const QString &leftHandPose,
    const QString &rightHandPose)
{
    QMap<QString, QQuaternion> map;
    auto applySide = [&map](bool isLeft, const QString &presetRaw) {
        const QString p = presetRaw.trimmed().toLower();
        const QString side = isLeft ? QStringLiteral("left") : QStringLiteral("right");
        /* In VRM T-pose (+X left, -X right, +Y up): curl bends fingertips inward toward palm (-Y).
         * Left fingers extend +X so negative Z roll (-deg) curls inward; right fingers extend -X so positive Z roll (+deg) curls inward. */
        const float curlSign = isLeft ? -1.0f : 1.0f;

        auto curlFinger = [&](const char *finger, float prox, float inter, float dist, float spreadYaw = 0.0f) {
            setBone(map, (side + QString::fromLatin1(finger) + QStringLiteral("Proximal")).toLatin1().constData(),
                    0.0f, spreadYaw * curlSign, prox * curlSign);
            setBone(map, (side + QString::fromLatin1(finger) + QStringLiteral("Intermediate")).toLatin1().constData(),
                    0.0f, 0.0f, inter * curlSign);
            setBone(map, (side + QString::fromLatin1(finger) + QStringLiteral("Distal")).toLatin1().constData(),
                    0.0f, 0.0f, dist * curlSign);
        };

        if (p == QLatin1String("open palm")) {
            curlFinger("Thumb", -14.0f, -6.0f, -4.0f, 18.0f);
            curlFinger("Index", -4.0f, -2.0f, 0.0f, 8.0f);
            curlFinger("Middle", -3.0f, -2.0f, 0.0f, 2.0f);
            curlFinger("Ring", -4.0f, -2.0f, 0.0f, -5.0f);
            curlFinger("Little", -5.0f, -3.0f, 0.0f, -12.0f);
        } else if (p == QLatin1String("closed fist")) {
            curlFinger("Thumb", 38.0f, 45.0f, 32.0f, 28.0f);
            curlFinger("Index", 78.0f, 88.0f, 64.0f);
            curlFinger("Middle", 82.0f, 90.0f, 68.0f);
            curlFinger("Ring", 84.0f, 92.0f, 70.0f);
            curlFinger("Little", 85.0f, 90.0f, 68.0f);
        } else if (p == QLatin1String("pointing")) {
            curlFinger("Thumb", 34.0f, 38.0f, 22.0f, 24.0f);
            curlFinger("Index", 2.0f, 4.0f, 2.0f);
            curlFinger("Middle", 76.0f, 88.0f, 62.0f);
            curlFinger("Ring", 82.0f, 90.0f, 66.0f);
            curlFinger("Little", 84.0f, 90.0f, 68.0f);
        } else if (p == QLatin1String("peace v")) {
            curlFinger("Thumb", 38.0f, 44.0f, 26.0f, 30.0f);
            curlFinger("Index", 4.0f, 4.0f, 2.0f, 12.0f);
            curlFinger("Middle", 4.0f, 4.0f, 2.0f, -12.0f);
            curlFinger("Ring", 82.0f, 90.0f, 66.0f);
            curlFinger("Little", 84.0f, 90.0f, 68.0f);
        } else if (p == QLatin1String("sword grip")) {
            curlFinger("Thumb", 28.0f, 36.0f, 22.0f, 24.0f);
            curlFinger("Index", 56.0f, 68.0f, 48.0f);
            curlFinger("Middle", 62.0f, 72.0f, 52.0f);
            curlFinger("Ring", 66.0f, 76.0f, 56.0f);
            curlFinger("Little", 70.0f, 78.0f, 58.0f);
        } else if (p == QLatin1String("gun finger")) {
            curlFinger("Thumb", -18.0f, -8.0f, -4.0f, 22.0f);
            curlFinger("Index", 0.0f, 2.0f, 0.0f);
            curlFinger("Middle", 78.0f, 88.0f, 62.0f);
            curlFinger("Ring", 82.0f, 90.0f, 64.0f);
            curlFinger("Little", 84.0f, 90.0f, 66.0f);
        } else if (p == QLatin1String("dramatic claw")) {
            curlFinger("Thumb", 22.0f, 34.0f, 36.0f, 20.0f);
            curlFinger("Index", 32.0f, 58.0f, 52.0f, 10.0f);
            curlFinger("Middle", 36.0f, 62.0f, 56.0f, 2.0f);
            curlFinger("Ring", 38.0f, 64.0f, 58.0f, -6.0f);
            curlFinger("Little", 40.0f, 66.0f, 60.0f, -14.0f);
        } else {
            /* Relaxed natural anime hand */
            curlFinger("Thumb", 12.0f, 16.0f, 10.0f, 14.0f);
            curlFinger("Index", 18.0f, 22.0f, 14.0f);
            curlFinger("Middle", 24.0f, 28.0f, 18.0f);
            curlFinger("Ring", 30.0f, 34.0f, 22.0f);
            curlFinger("Little", 36.0f, 40.0f, 26.0f);
        }
    };
    applySide(true, leftHandPose);
    applySide(false, rightHandPose);
    return map;
}

QStringList PoseEngine::availableCameraPresets()
{
    return {
        QStringLiteral("Bust"),
        QStringLiteral("Full Body"),
        QStringLiteral("Close-Up"),
        QStringLiteral("Hero Low-Angle"),
        QStringLiteral("High Dramatic"),
        QStringLiteral("Three-Quarter"),
        QStringLiteral("Dutch Action Tilt"),
        QStringLiteral("Extreme Eyes Close-Up"),
        QStringLiteral("Wide Establishing"),
        QStringLiteral("Dutch Villain Low")
    };
}

QStringList PoseEngine::availableExpressionPresets()
{
    return {
        QStringLiteral("Neutral"),
        QStringLiteral("Happy"),
        QStringLiteral("Angry"),
        QStringLiteral("Sad"),
        QStringLiteral("Surprised"),
        QStringLiteral("Blink")
    };
}

QMap<QString, QQuaternion> PoseEngine::buildPoseRotations(
    const QString &posePreset,
    const QList<PoseBoneRotation> &overrides)
{
    QMap<QString, QQuaternion> map;
    const QString p = posePreset.trimmed();

    /* Natural standing baseline (skipped for pure rest "T-Pose" used by absolute pose solvers):
     * bring T-pose horizontal arms smoothly down at sides.
     * In +Z forward space: left arm points +X (down = roll -Z), right arm points -X (down = roll +Z). */
    if (p.compare(QLatin1String("T-Pose"), Qt::CaseInsensitive) != 0) {
        setBone(map, "leftShoulder", 0.0f, 0.0f, -6.0f);
        setBone(map, "rightShoulder", 0.0f, 0.0f, 6.0f);
        setBone(map, "leftUpperArm", 3.0f, -4.0f, -66.0f);
        setBone(map, "rightUpperArm", 3.0f, 4.0f, 66.0f);
        setBone(map, "leftLowerArm", 0.0f, -18.0f, 0.0f);
        setBone(map, "rightLowerArm", 0.0f, 18.0f, 0.0f);
    }

    if (p.compare(QLatin1String("Hero Confident"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 0.0f, -12.0f, 0.0f);
        setBone(map, "spine", -3.0f, 6.0f, 0.0f);
        setBone(map, "chest", -5.0f, 10.0f, 0.0f);
        setBone(map, "neck", 4.0f, -4.0f, 0.0f);
        setBone(map, "head", 4.0f, -6.0f, 0.0f);

        /* Right hand tucked near waist/hip, left arm relaxed with slight elbow bend */
        setBone(map, "rightUpperArm", 6.0f, -18.0f, 52.0f);
        setBone(map, "rightLowerArm", 12.0f, 82.0f, 0.0f);
        setBone(map, "leftUpperArm", 6.0f, -8.0f, -64.0f);
        setBone(map, "leftLowerArm", 0.0f, -24.0f, 0.0f);

        setBone(map, "leftUpperLeg", -6.0f, 6.0f, 7.0f);
        setBone(map, "rightUpperLeg", 8.0f, -8.0f, -6.0f);
        setBone(map, "rightLowerLeg", 12.0f, 0.0f, 0.0f);
    } else if (p.compare(QLatin1String("Action Punch"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 6.0f, -24.0f, 0.0f);
        setBone(map, "spine", 8.0f, 12.0f, 0.0f);
        setBone(map, "chest", 10.0f, 18.0f, 0.0f);
        setBone(map, "neck", -6.0f, -10.0f, 0.0f);
        setBone(map, "head", -4.0f, 8.0f, -3.0f);

        /* Right arm thrust forward (+Z) at shoulder height in punch, left arm tucked in chest guard */
        setBone(map, "rightUpperArm", 0.0f, 84.0f, -6.0f);
        setBone(map, "rightLowerArm", 0.0f, 10.0f, 0.0f);
        setBone(map, "leftUpperArm", 8.0f, -28.0f, -56.0f);
        setBone(map, "leftLowerArm", 0.0f, -96.0f, 0.0f);

        setBone(map, "leftUpperLeg", -32.0f, 12.0f, 8.0f);
        setBone(map, "leftLowerLeg", 42.0f, 0.0f, 0.0f);
        setBone(map, "rightUpperLeg", 24.0f, -14.0f, -10.0f);
        setBone(map, "rightLowerLeg", 18.0f, 0.0f, 0.0f);
    } else if (p.compare(QLatin1String("Dramatic Guard"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 6.0f, 24.0f, 0.0f);
        setBone(map, "spine", 8.0f, -10.0f, 0.0f);
        setBone(map, "chest", 10.0f, -16.0f, 0.0f);
        setBone(map, "head", 6.0f, 8.0f, 0.0f);

        /* Both forearms raised across upper chest in cross-guard */
        setBone(map, "leftUpperArm", -18.0f, -58.0f, -24.0f);
        setBone(map, "leftLowerArm", 0.0f, -96.0f, 0.0f);
        setBone(map, "rightUpperArm", -14.0f, 52.0f, 28.0f);
        setBone(map, "rightLowerArm", 0.0f, 92.0f, 0.0f);

        setBone(map, "leftUpperLeg", -16.0f, 8.0f, 8.0f);
        setBone(map, "leftLowerLeg", 26.0f, 0.0f, 0.0f);
        setBone(map, "rightUpperLeg", 14.0f, -6.0f, -8.0f);
        setBone(map, "rightLowerLeg", 22.0f, 0.0f, 0.0f);
    } else if (p.compare(QLatin1String("Over Shoulder"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 0.0f, 34.0f, 0.0f);
        setBone(map, "spine", 0.0f, -14.0f, 0.0f);
        setBone(map, "chest", -3.0f, -18.0f, 0.0f);
        setBone(map, "neck", 2.0f, -22.0f, 0.0f);
        setBone(map, "head", 3.0f, -28.0f, 3.0f);

        setBone(map, "leftUpperArm", 6.0f, -10.0f, -66.0f);
        setBone(map, "rightUpperArm", 4.0f, 16.0f, 62.0f);
        setBone(map, "rightLowerArm", 0.0f, 34.0f, 0.0f);
    } else if (p.compare(QLatin1String("Seated Calm"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", -6.0f, 0.0f, 0.0f);
        setBone(map, "spine", 5.0f, 0.0f, 0.0f);
        setBone(map, "chest", 4.0f, 0.0f, 0.0f);
        setBone(map, "head", 6.0f, 4.0f, -2.0f);

        setBone(map, "leftUpperLeg", -84.0f, 4.0f, 5.0f);
        setBone(map, "rightUpperLeg", -84.0f, -4.0f, -5.0f);
        setBone(map, "leftLowerLeg", 88.0f, 0.0f, 0.0f);
        setBone(map, "rightLowerLeg", 88.0f, 0.0f, 0.0f);

        /* Hands resting near lap */
        setBone(map, "leftUpperArm", 4.0f, -24.0f, -56.0f);
        setBone(map, "leftLowerArm", 0.0f, -58.0f, 0.0f);
        setBone(map, "rightUpperArm", 4.0f, 24.0f, 56.0f);
        setBone(map, "rightLowerArm", 0.0f, 58.0f, 0.0f);
    } else if (p.compare(QLatin1String("Katana Draw"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 8.0f, 22.0f, 0.0f);
        setBone(map, "spine", 10.0f, -14.0f, 0.0f);
        setBone(map, "chest", 12.0f, -18.0f, 0.0f);
        setBone(map, "head", -10.0f, 14.0f, 0.0f);
        setBone(map, "leftUpperArm", 12.0f, -44.0f, -48.0f);
        setBone(map, "leftLowerArm", 0.0f, -92.0f, 0.0f);
        setBone(map, "rightUpperArm", -18.0f, 76.0f, 18.0f);
        setBone(map, "rightLowerArm", 14.0f, 88.0f, 0.0f);
        setBone(map, "leftUpperLeg", -26.0f, 10.0f, 10.0f);
        setBone(map, "leftLowerLeg", 38.0f, 0.0f, 0.0f);
        setBone(map, "rightUpperLeg", 20.0f, -12.0f, -10.0f);
        setBone(map, "rightLowerLeg", 18.0f, 0.0f, 0.0f);
    } else if (p.compare(QLatin1String("Dynamic Run"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 16.0f, 0.0f, 0.0f);
        setBone(map, "spine", 12.0f, -8.0f, 0.0f);
        setBone(map, "chest", 8.0f, -12.0f, 0.0f);
        setBone(map, "head", -14.0f, 6.0f, 0.0f);
        setBone(map, "leftUpperArm", -34.0f, -18.0f, -52.0f);
        setBone(map, "leftLowerArm", 0.0f, -92.0f, 0.0f);
        setBone(map, "rightUpperArm", 32.0f, 18.0f, 52.0f);
        setBone(map, "rightLowerArm", 0.0f, 88.0f, 0.0f);
        setBone(map, "leftUpperLeg", 36.0f, 0.0f, 4.0f);
        setBone(map, "leftLowerLeg", 62.0f, 0.0f, 0.0f);
        setBone(map, "rightUpperLeg", -44.0f, 0.0f, -4.0f);
        setBone(map, "rightLowerLeg", 48.0f, 0.0f, 0.0f);
    } else if (p.compare(QLatin1String("Midair Leap"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", -10.0f, -18.0f, 8.0f);
        setBone(map, "spine", -6.0f, 12.0f, 0.0f);
        setBone(map, "chest", 8.0f, 14.0f, 0.0f);
        setBone(map, "head", 6.0f, -12.0f, -4.0f);
        setBone(map, "leftUpperArm", -28.0f, -32.0f, -22.0f);
        setBone(map, "leftLowerArm", 0.0f, -62.0f, 0.0f);
        setBone(map, "rightUpperArm", -36.0f, 48.0f, 26.0f);
        setBone(map, "rightLowerArm", 0.0f, 54.0f, 0.0f);
        setBone(map, "leftUpperLeg", -68.0f, 8.0f, 10.0f);
        setBone(map, "leftLowerLeg", 88.0f, 0.0f, 0.0f);
        setBone(map, "rightUpperLeg", 18.0f, -10.0f, -8.0f);
        setBone(map, "rightLowerLeg", 42.0f, 0.0f, 0.0f);
    } else if (p.compare(QLatin1String("Pointing Accuse"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 0.0f, -16.0f, 0.0f);
        setBone(map, "spine", 4.0f, 8.0f, 0.0f);
        setBone(map, "chest", 4.0f, 12.0f, 0.0f);
        setBone(map, "head", 0.0f, -6.0f, 0.0f);
        setBone(map, "rightUpperArm", -4.0f, 88.0f, -4.0f);
        setBone(map, "rightLowerArm", 0.0f, 8.0f, 0.0f);
        setBone(map, "leftUpperArm", 6.0f, -12.0f, -64.0f);
        setBone(map, "leftLowerArm", 0.0f, -52.0f, 0.0f);
    } else if (p.compare(QLatin1String("Kneeling Despair"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 12.0f, 0.0f, 0.0f);
        setBone(map, "spine", 18.0f, 0.0f, 0.0f);
        setBone(map, "chest", 20.0f, 0.0f, 0.0f);
        setBone(map, "head", 28.0f, 0.0f, 0.0f);
        setBone(map, "leftUpperArm", -10.0f, -20.0f, -54.0f);
        setBone(map, "rightUpperArm", -10.0f, 20.0f, 54.0f);
        setBone(map, "leftUpperLeg", -42.0f, 6.0f, 8.0f);
        setBone(map, "leftLowerLeg", 104.0f, 0.0f, 0.0f);
        setBone(map, "rightUpperLeg", -42.0f, -6.0f, -8.0f);
        setBone(map, "rightLowerLeg", 104.0f, 0.0f, 0.0f);
    } else if (p.compare(QLatin1String("Arms Crossed"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 0.0f, 10.0f, 0.0f);
        setBone(map, "head", 4.0f, -8.0f, -2.0f);
        setBone(map, "leftUpperArm", -12.0f, -52.0f, -44.0f);
        setBone(map, "leftLowerArm", 0.0f, -104.0f, 0.0f);
        setBone(map, "rightUpperArm", -12.0f, 52.0f, 44.0f);
        setBone(map, "rightLowerArm", 0.0f, 104.0f, 0.0f);
    } else if (p.compare(QLatin1String("Victory Peace"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 0.0f, -10.0f, -4.0f);
        setBone(map, "chest", -4.0f, 8.0f, 3.0f);
        setBone(map, "head", 2.0f, 4.0f, 8.0f);
        setBone(map, "rightUpperArm", -14.0f, 56.0f, 16.0f);
        setBone(map, "rightLowerArm", 12.0f, 94.0f, 0.0f);
        setBone(map, "leftUpperArm", 6.0f, -16.0f, -64.0f);
    } else if (p.compare(QLatin1String("Whisper Lean"), Qt::CaseInsensitive) == 0) {
        setBone(map, "hips", 4.0f, 12.0f, 0.0f);
        setBone(map, "spine", 10.0f, -8.0f, 4.0f);
        setBone(map, "chest", 12.0f, -10.0f, 4.0f);
        setBone(map, "head", -10.0f, 12.0f, -8.0f);
        setBone(map, "rightUpperArm", -12.0f, 46.0f, 42.0f);
        setBone(map, "rightLowerArm", 16.0f, 98.0f, 0.0f);
    }

    for (const PoseBoneRotation &ov : overrides) {
        const QString canon = NormalizedBoneRig::canonicalBoneName(ov.boneName);
        if (!canon.isEmpty()) {
            const QQuaternion q = eulerDeg(ov.pitchDeg, ov.yawDeg, ov.rollDeg);
            if (map.contains(canon)) {
                map[canon] = (map.value(canon) * q).normalized();
            } else {
                map.insert(canon, q);
            }
        }
    }
    return map;
}

Camera3DParams PoseEngine::presetCameraDefaults(const QString &presetName)
{
    Camera3DParams c;
    c.preset = presetName;
    const QString p = presetName.trimmed();
    if (p.compare(QLatin1String("Full Body"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("Full Body");
        c.yawDeg = 14.0f;
        c.pitchDeg = 4.0f;
        c.distance = 2.85f;
        c.fovDeg = 35.0f;
    } else if (p.compare(QLatin1String("Close-Up"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("Close-Up");
        c.yawDeg = 8.0f;
        c.pitchDeg = 2.0f;
        c.distance = 0.85f;
        c.fovDeg = 32.0f;
    } else if (p.compare(QLatin1String("Hero Low-Angle"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("Hero Low-Angle");
        c.yawDeg = -22.0f;
        c.pitchDeg = -14.0f;
        c.distance = 1.95f;
        c.fovDeg = 42.0f;
    } else if (p.compare(QLatin1String("High Dramatic"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("High Dramatic");
        c.yawDeg = 28.0f;
        c.pitchDeg = 22.0f;
        c.distance = 2.15f;
        c.fovDeg = 38.0f;
    } else if (p.compare(QLatin1String("Three-Quarter"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("Three-Quarter");
        c.yawDeg = -34.0f;
        c.pitchDeg = 6.0f;
        c.distance = 1.85f;
        c.fovDeg = 35.0f;
    } else if (p.compare(QLatin1String("Dutch Action Tilt"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("Dutch Action Tilt");
        c.yawDeg = -38.0f;
        c.pitchDeg = -18.0f;
        c.distance = 1.65f;
        c.fovDeg = 46.0f;
    } else if (p.compare(QLatin1String("Extreme Eyes Close-Up"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("Extreme Eyes Close-Up");
        c.yawDeg = 5.0f;
        c.pitchDeg = 1.0f;
        c.distance = 0.56f;
        c.fovDeg = 28.0f;
    } else if (p.compare(QLatin1String("Wide Establishing"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("Wide Establishing");
        c.yawDeg = 22.0f;
        c.pitchDeg = 10.0f;
        c.distance = 3.80f;
        c.fovDeg = 42.0f;
    } else if (p.compare(QLatin1String("Dutch Villain Low"), Qt::CaseInsensitive) == 0) {
        c.preset = QStringLiteral("Dutch Villain Low");
        c.yawDeg = 26.0f;
        c.pitchDeg = -22.0f;
        c.distance = 1.55f;
        c.fovDeg = 45.0f;
    } else {
        c.preset = QStringLiteral("Bust");
        c.yawDeg = 12.0f;
        c.pitchDeg = 3.0f;
        c.distance = 1.32f;
        c.fovDeg = 34.0f;
    }
    return c;
}

CameraMatrices PoseEngine::computeCameraMatrices(
    const std::vector<PosedCharacterInstance> &characters,
    const Camera3DParams &camera,
    float aspectRatio)
{
    CameraMatrices out;
    QVector3D bmin;
    QVector3D bmax;
    computeSceneBounds(characters, bmin, bmax, false);

    const float h = std::max(0.4f, bmax.y() - bmin.y());
    const float cx = 0.5f * (bmin.x() + bmax.x());
    const float cz = 0.5f * (bmin.z() + bmax.z());

    float heightRatio = 0.77f; // Bust default (chest -> top of head)
    const QString preset = camera.preset.trimmed();
    if (preset.compare(QLatin1String("Full Body"), Qt::CaseInsensitive) == 0) {
        heightRatio = 0.50f;
    } else if (preset.compare(QLatin1String("Close-Up"), Qt::CaseInsensitive) == 0) {
        heightRatio = 0.87f;
    } else if (preset.compare(QLatin1String("Hero Low-Angle"), Qt::CaseInsensitive) == 0) {
        heightRatio = 0.62f;
    } else if (preset.compare(QLatin1String("High Dramatic"), Qt::CaseInsensitive) == 0) {
        heightRatio = 0.66f;
    } else if (preset.compare(QLatin1String("Three-Quarter"), Qt::CaseInsensitive) == 0) {
        heightRatio = 0.72f;
    } else if (preset.compare(QLatin1String("Extreme Eyes Close-Up"), Qt::CaseInsensitive) == 0) {
        heightRatio = 0.90f;
    } else if (preset.compare(QLatin1String("Wide Establishing"), Qt::CaseInsensitive) == 0) {
        heightRatio = 0.50f;
    } else if (preset.compare(QLatin1String("Dutch Action Tilt"), Qt::CaseInsensitive) == 0
               || preset.compare(QLatin1String("Dutch Villain Low"), Qt::CaseInsensitive) == 0) {
        heightRatio = 0.64f;
    }

    QVector3D target(cx, bmin.y() + h * heightRatio, cz);
    target += camera.targetOffset;

    const float dist = std::clamp(camera.distance, 0.35f, 18.0f);
    const float yawRad = qDegreesToRadians(camera.yawDeg);
    const float pitchRad = qDegreesToRadians(std::clamp(camera.pitchDeg, -75.0f, 75.0f));
    const float cosPitch = std::cos(pitchRad);

    /* Orbit around +Z front vector so yaw=0 looks straight at character's +Z face. */
    const QVector3D offset(
        dist * cosPitch * std::sin(yawRad),
        dist * std::sin(pitchRad),
        dist * cosPitch * std::cos(yawRad));
    const QVector3D eye = target + offset;

    QMatrix4x4 view;
    view.lookAt(eye, target, QVector3D(0.0f, 1.0f, 0.0f));

    const float safeAspect = std::max(0.1f, aspectRatio);
    const float safeFov = std::clamp(camera.fovDeg, 12.0f, 85.0f);
    const float nearP = std::max(0.02f, dist * 0.04f);
    const float farP = std::max(30.0f, dist * 20.0f);

    /* Convert OpenGL NDC z [-1, 1] to Direct3D 11 NDC z [0, 1] with z_d3d = 0.5*z_gl + 0.5*w. */
    QMatrix4x4 glProj;
    glProj.perspective(safeFov, safeAspect, nearP, farP);
    QMatrix4x4 d3dClipFix;
    d3dClipFix.setToIdentity();
    d3dClipFix(2, 2) = 0.5f;
    d3dClipFix(2, 3) = 0.5f;

    out.view = view;
    out.proj = d3dClipFix * glProj;
    out.viewProj = out.proj * out.view;
    out.eye = eye;
    out.target = target;
    out.nearPlane = nearP;
    out.farPlane = farP;
    return out;
}

EvaluatedCharacter PoseEngine::evaluateCharacter(const PosedCharacterInstance &instance)
{
    EvaluatedCharacter eval;
    eval.model = instance.model;
    if (!instance.model || !instance.model->valid) {
        return eval;
    }

    QMatrix4x4 instWorld;
    instWorld.translate(instance.position);
    instWorld.rotate(instance.yawDeg, 0.0f, 1.0f, 0.0f);
    instWorld.scale(instance.scale);
    eval.instanceWorld = instWorld;

    QMap<QString, QQuaternion> normRotations = !instance.vrmaBoneRotations.isEmpty()
        ? buildPoseRotations(QStringLiteral("Neutral"), {})
        : buildPoseRotations(instance.posePreset, {});

    const QMap<QString, QQuaternion> handRotations = buildHandPoseRotations(instance.handPoseLeft, instance.handPoseRight);
    for (auto it = handRotations.constBegin(); it != handRotations.constEnd(); ++it) {
        normRotations.insert(it.key(), it.value());
    }

    if (!instance.vrmaBoneRotations.isEmpty()) {
        for (auto it = instance.vrmaBoneRotations.constBegin(); it != instance.vrmaBoneRotations.constEnd(); ++it) {
            normRotations.insert(NormalizedBoneRig::canonicalBoneName(it.key()), it.value().normalized());
        }
    }
    for (const PoseBoneRotation &ov : instance.boneOverrides) {
        const QString canon = NormalizedBoneRig::canonicalBoneName(ov.boneName);
        if (!canon.isEmpty()) {
            const QQuaternion q = eulerDeg(ov.pitchDeg, ov.yawDeg, ov.rollDeg);
            normRotations[canon] = normRotations.contains(canon)
                ? (normRotations.value(canon) * q).normalized()
                : q;
        }
    }
    NormalizedBoneRig::evaluateWorldMatrices(*instance.model, instWorld, normRotations, eval.nodeWorldMatrices);

    /* VRM SpringBone Verlet Integration (Hair, Ribbons, Skirts & Hero Scarf Wind Physics) */
    if (!instance.model->springChains.empty() && eval.nodeWorldMatrices.size() == instance.model->nodes.size()) {
        const VrmModel &mdl = *instance.model;
        auto applyPivotDeltaRecursive = [&](auto &self, int nodeIdx, const QMatrix4x4 &pivotDelta) -> void {
            if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= eval.nodeWorldMatrices.size()) {
                return;
            }
            eval.nodeWorldMatrices[static_cast<size_t>(nodeIdx)] = pivotDelta * eval.nodeWorldMatrices[static_cast<size_t>(nodeIdx)];
            for (int child : mdl.nodes[static_cast<size_t>(nodeIdx)].children) {
                self(self, child, pivotDelta);
            }
        };

        const float azRad = qDegreesToRadians(instance.windAzimuthDeg);
        const float gustBase = instance.windEnabled ? instance.windStrength : 0.0f;
        constexpr float dt = 1.0f / 60.0f;

        for (size_t cIdx = 0; cIdx < mdl.springChains.size(); ++cIdx) {
            const VrmSpringChain &chain = mdl.springChains[cIdx];
            for (size_t j = 0; j < chain.jointNodeIndices.size(); ++j) {
                const int nodeIdx = chain.jointNodeIndices[j];
                if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= eval.nodeWorldMatrices.size()) {
                    continue;
                }
                const QVector3D jointPos = eval.nodeWorldMatrices[static_cast<size_t>(nodeIdx)].column(3).toVector3D();

                QVector3D restTipPos;
                if (j + 1 < chain.jointNodeIndices.size()) {
                    const int nextIdx = chain.jointNodeIndices[j + 1];
                    if (nextIdx >= 0 && static_cast<size_t>(nextIdx) < eval.nodeWorldMatrices.size()) {
                        restTipPos = eval.nodeWorldMatrices[static_cast<size_t>(nextIdx)].column(3).toVector3D();
                    }
                } else if (!mdl.nodes[static_cast<size_t>(nodeIdx)].children.empty()) {
                    const int childIdx = mdl.nodes[static_cast<size_t>(nodeIdx)].children[0];
                    if (childIdx >= 0 && static_cast<size_t>(childIdx) < eval.nodeWorldMatrices.size()) {
                        restTipPos = eval.nodeWorldMatrices[static_cast<size_t>(childIdx)].column(3).toVector3D();
                    }
                } else {
                    const int pIdx = mdl.nodes[static_cast<size_t>(nodeIdx)].parentIndex;
                    QVector3D dir(0.0f, -1.0f, 0.0f);
                    if (pIdx >= 0 && static_cast<size_t>(pIdx) < eval.nodeWorldMatrices.size()) {
                        const QVector3D pPos = eval.nodeWorldMatrices[static_cast<size_t>(pIdx)].column(3).toVector3D();
                        if ((jointPos - pPos).length() > 1e-4f) {
                            dir = (jointPos - pPos).normalized();
                        }
                    }
                    restTipPos = jointPos + dir * 0.09f;
                }

                const float boneLen = (restTipPos - jointPos).length();
                if (boneLen < 1.0e-4f || !std::isfinite(boneLen)) {
                    continue;
                }
                const QVector3D restDir = (restTipPos - jointPos) / boneLen;
                const float gustWave = 1.0f + 0.25f * std::sin(instance.windGustPhase + static_cast<float>(j) * 0.7f + static_cast<float>(cIdx));
                const QVector3D windAccel = instance.windEnabled
                    ? QVector3D(
                        std::cos(azRad),
                        0.16f * std::sin(instance.windGustPhase * 1.3f + static_cast<float>(j) * 0.5f),
                        std::sin(azRad)) * (gustBase * gustWave * 14.0f)
                    : QVector3D(0.0f, 0.0f, 0.0f);
                const QVector3D gravDirNorm = (chain.gravityDir.lengthSquared() > 1e-6f)
                    ? chain.gravityDir.normalized()
                    : QVector3D(0.0f, -1.0f, 0.0f);
                const QVector3D extAccel = gravDirNorm * (chain.gravityPower * 4.5f) + windAccel;

                QVector3D curPos = restTipPos;
                QVector3D prevPos = restTipPos;
                const float keepVel = std::clamp(1.0f - chain.dragForce, 0.10f, 0.94f);
                const float stiffPull = std::clamp(chain.stiffness * 0.28f, 0.04f, 0.85f);

                for (int step = 0; step < 12; ++step) {
                    const QVector3D vel = (curPos - prevPos) * keepVel;
                    QVector3D nextPos = curPos + vel + extAccel * (dt * dt);
                    nextPos += (restTipPos - nextPos) * stiffPull;

                    QVector3D delta = nextPos - jointPos;
                    const float dLen = delta.length();
                    if (dLen > 1.0e-5f) {
                        nextPos = jointPos + (delta / dLen) * boneLen;
                    }

                    for (int colIdx : chain.colliderIndices) {
                        if (colIdx >= 0 && static_cast<size_t>(colIdx) < mdl.springColliders.size()) {
                            const VrmSpringCollider &col = mdl.springColliders[static_cast<size_t>(colIdx)];
                            if (col.nodeIndex >= 0 && static_cast<size_t>(col.nodeIndex) < eval.nodeWorldMatrices.size()) {
                                const QVector3D cPos = eval.nodeWorldMatrices[static_cast<size_t>(col.nodeIndex)].map(col.offset);
                                const QVector3D r = nextPos - cPos;
                                const float minDist = col.radius + chain.hitRadius;
                                const float rLen = r.length();
                                if (rLen < minDist) {
                                    const QVector3D n = (rLen > 1.0e-5f) ? (r / rLen) : QVector3D(0.0f, 0.0f, 1.0f);
                                    nextPos = cPos + n * minDist;
                                    delta = nextPos - jointPos;
                                    if (delta.length() > 1.0e-5f) {
                                        nextPos = jointPos + delta.normalized() * boneLen;
                                    }
                                }
                            }
                        }
                    }

                    prevPos = curPos;
                    curPos = nextPos;
                }

                const QVector3D solvedDir = (curPos - jointPos).normalized();
                if (solvedDir.lengthSquared() > 0.5f) {
                    const QQuaternion deltaRot = QQuaternion::rotationTo(restDir, solvedDir);
                    QMatrix4x4 pivotDelta;
                    pivotDelta.translate(jointPos);
                    pivotDelta.rotate(deltaRot);
                    pivotDelta.translate(-jointPos);
                    applyPivotDeltaRecursive(applyPivotDeltaRecursive, nodeIdx, pivotDelta);
                }
            }
        }
    }

    /* Build per-skin joint matrices (jointWorld * inverseBindMatrix), capped/padded up to 1024 joints */
    eval.skinJointMatrices.resize(instance.model->skins.size());
    for (size_t s = 0; s < instance.model->skins.size(); ++s) {
        const VrmSkin &skin = instance.model->skins[s];
        const size_t jointCount = std::min<size_t>(skin.jointNodeIndices.size(), 1024);
        eval.skinJointMatrices[s].resize(jointCount);
        for (size_t j = 0; j < jointCount; ++j) {
            const int nodeIdx = skin.jointNodeIndices[j];
            QMatrix4x4 worldM;
            if (nodeIdx >= 0 && static_cast<size_t>(nodeIdx) < eval.nodeWorldMatrices.size()) {
                worldM = eval.nodeWorldMatrices[static_cast<size_t>(nodeIdx)];
            }
            QMatrix4x4 ibm;
            if (j < skin.inverseBindMatrices.size()) {
                ibm = skin.inverseBindMatrices[j];
            }
            eval.skinJointMatrices[s][j] = worldM * ibm;
        }
    }

    /* Extract posed head position and canonical (+Z forward / -X right) head basis for Anime Face SDF */
    int headNodeIdx = instance.model->humanoid.boneNameToNodeIndex.value(QStringLiteral("head"), -1);
    if (headNodeIdx < 0) headNodeIdx = instance.model->humanoid.boneNameToNodeIndex.value(QStringLiteral("neck"), -1);
    if (headNodeIdx < 0) headNodeIdx = instance.model->humanoid.boneNameToNodeIndex.value(QStringLiteral("chest"), -1);
    if (headNodeIdx >= 0 && static_cast<size_t>(headNodeIdx) < eval.nodeWorldMatrices.size()) {
        const QMatrix4x4 &hm = eval.nodeWorldMatrices[static_cast<size_t>(headNodeIdx)];
        eval.headWorldPos = hm.map(QVector3D(0.0f, 0.0f, 0.0f));
        const QVector3D c0 = hm.column(0).toVector3D().normalized();
        const QVector3D c1 = hm.column(1).toVector3D().normalized();
        const QVector3D c2 = hm.column(2).toVector3D().normalized();
        QMatrix3x3 r3;
        r3(0, 0) = c0.x(); r3(1, 0) = c0.y(); r3(2, 0) = c0.z();
        r3(0, 1) = c1.x(); r3(1, 1) = c1.y(); r3(2, 1) = c1.z();
        r3(0, 2) = c2.x(); r3(1, 2) = c2.y(); r3(2, 2) = c2.z();
        const QQuaternion worldQ = QQuaternion::fromRotationMatrix(r3).normalized();
        const QQuaternion restQ = instance.model->nodes[static_cast<size_t>(headNodeIdx)].restWorldRotation;
        const QQuaternion deltaQ = (worldQ * restQ.conjugated()).normalized();
        eval.headForward = deltaQ.rotatedVector(QVector3D(0.0f, 0.0f, 1.0f)).normalized();
        eval.headRight = deltaQ.rotatedVector(QVector3D(-1.0f, 0.0f, 0.0f)).normalized();
    } else {
        const float h = std::max(0.4f, instance.model->boundsMax.y() - instance.model->boundsMin.y());
        eval.headWorldPos = instWorld.map(QVector3D(0.0f, instance.model->boundsMin.y() + h * 0.85f, 0.0f));
        eval.headForward = instWorld.mapVector(QVector3D(0.0f, 0.0f, 1.0f)).normalized();
        eval.headRight = instWorld.mapVector(QVector3D(-1.0f, 0.0f, 0.0f)).normalized();
    }

    /* Collect visible drawable mesh nodes */
    for (size_t n = 0; n < instance.model->nodes.size(); ++n) {
        const VrmNode &node = instance.model->nodes[n];
        if (node.meshIndex >= 0 && static_cast<size_t>(node.meshIndex) < instance.model->meshes.size()) {
            EvaluatedMeshDraw draw;
            draw.meshIndex = node.meshIndex;
            draw.skinIndex = node.skinIndex;
            if (n < eval.nodeWorldMatrices.size()) {
                draw.nodeWorld = eval.nodeWorldMatrices[n];
            }
            eval.draws.push_back(draw);
        }
    }

    /* Expression morph weights */
    const QString exprKey = canonicalExpressionName(instance.expressionPreset);
    if (exprKey != QLatin1String("neutral") && instance.expressionWeight > 0.001f) {
        const float w = std::clamp(instance.expressionWeight, 0.0f, 1.0f);
        for (const VrmExpressionPreset &ep : instance.model->expressions) {
            if (canonicalExpressionName(ep.presetName) == exprKey) {
                for (const VrmMorphBind &bind : ep.binds) {
                    if (bind.meshIndex >= 0 && bind.targetIndex >= 0) {
                        const quint64 key = (static_cast<quint64>(static_cast<quint32>(bind.meshIndex)) << 32)
                            | static_cast<quint64>(static_cast<quint32>(bind.targetIndex));
                        eval.activeMorphWeights[key] = std::clamp(bind.weight * w, 0.0f, 1.0f);
                    }
                }
            }
        }
    }

    return eval;
}

std::vector<PosedCharacterInstance> PoseEngine::buildTwoCharStaging(
    const VrmModel *primaryModel,
    const VrmModel *secondaryModel,
    const QString &primaryPose,
    const QString &secondaryPose,
    bool reverseShot)
{
    std::vector<PosedCharacterInstance> result;
    if (!primaryModel) {
        return result;
    }

    PosedCharacterInstance c1;
    c1.model = primaryModel;
    c1.posePreset = primaryPose.isEmpty() ? QStringLiteral("Hero Confident") : primaryPose;

    const VrmModel *second = secondaryModel ? secondaryModel : primaryModel;
    PosedCharacterInstance c2;
    c2.model = second;
    c2.posePreset = secondaryPose.isEmpty() ? QStringLiteral("Over Shoulder") : secondaryPose;

    if (!reverseShot) {
        c1.position = QVector3D(-0.42f, 0.0f, 0.08f);
        c1.yawDeg = 32.0f;
        c2.position = QVector3D(0.42f, 0.0f, -0.10f);
        c2.yawDeg = -36.0f;
    } else {
        /* Shot-Reverse-Shot swap: B turns toward camera, A in near foreground shoulder */
        c1.position = QVector3D(0.44f, 0.0f, 0.34f);
        c1.yawDeg = -142.0f;
        c2.position = QVector3D(-0.28f, 0.0f, -0.35f);
        c2.yawDeg = 18.0f;
    }

    result.push_back(c1);
    result.push_back(c2);
    return result;
}

QMatrix4x4 PoseEngine::computeShadowViewProj(
    const std::vector<PosedCharacterInstance> &characters,
    float lightYawDeg,
    float lightPitchDeg)
{
    QVector3D bmin;
    QVector3D bmax;
    computeSceneBounds(characters, bmin, bmax, false);

    const QVector3D center = 0.5f * (bmin + bmax);
    const float radius = std::max(1.2f, 0.5f * (bmax - bmin).length() + 0.6f);

    const float yawRad = qDegreesToRadians(lightYawDeg);
    const float pitchRad = qDegreesToRadians(std::clamp(lightPitchDeg, 5.0f, 82.0f));
    const QVector3D lightDir(
        std::cos(pitchRad) * std::sin(yawRad),
        std::sin(pitchRad),
        std::cos(pitchRad) * std::cos(yawRad));

    const QVector3D lightEye = center + lightDir.normalized() * (radius * 2.2f);
    QMatrix4x4 view;
    view.lookAt(lightEye, center, QVector3D(0.0f, 1.0f, 0.0f));

    QMatrix4x4 glOrtho;
    glOrtho.ortho(-radius, radius, -radius, radius, 0.1f, radius * 5.0f);
    QMatrix4x4 d3dClipFix;
    d3dClipFix.setToIdentity();
    d3dClipFix(2, 2) = 0.5f;
    d3dClipFix(2, 3) = 0.5f;

    return (d3dClipFix * glOrtho) * view;
}

} // namespace Render3D
