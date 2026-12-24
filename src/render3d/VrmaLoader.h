#pragma once

#include <QByteArray>
#include <QMap>
#include <QQuaternion>
#include <QString>
#include <QVector3D>
#include <vector>

namespace Render3D
{

struct VrmaRotationTrack
{
    QString boneName;
    std::vector<float> times;
    std::vector<QQuaternion> values;
};

struct VrmaTranslationTrack
{
    QString boneName;
    std::vector<float> times;
    std::vector<QVector3D> values;
};

struct VrmaExpressionTrack
{
    QString expressionName;
    std::vector<float> times;
    std::vector<float> weights;
};

struct VrmaClip
{
    bool valid = false;
    QString title;
    QString sourcePath;
    QString contentSha256;
    float durationSec = 0.0f;
    std::vector<VrmaRotationTrack> boneTracks;
    std::vector<VrmaTranslationTrack> translationTracks;
    std::vector<VrmaExpressionTrack> expressionTracks;
    QMap<QString, QQuaternion> restBoneLocalRot;
    QMap<QString, QQuaternion> restBoneParentWorldRot;
    QString errorMessage;
};

struct VrmaSampledFrame
{
    QMap<QString, QQuaternion> normalizedBoneRotations;
    QVector3D hipsDelta;
    QString dominantExpression;
    float dominantExpressionWeight = 0.0f;
};

/* Parses VRM Animation 1.0 (.vrma / glTF 2.0 + VRMC_vrm_animation) clips and
 * retargets keyframes onto NormalizedBoneRig normalized humanoid bone space. */
class VrmaLoader
{
public:
    static VrmaClip loadFromFile(const QString &filePath);
    static VrmaClip loadFromMemory(const QByteArray &glbBytes, const QString &virtualName = QString());
    static VrmaSampledFrame sampleAtTime(const VrmaClip &clip, float timeSec);
    static QByteArray buildProceduralDemoVrma(const QString &clipName = QStringLiteral("Hero Sword Slash"));
};

} // namespace Render3D
