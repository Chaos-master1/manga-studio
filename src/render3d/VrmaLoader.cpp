#include "VrmaLoader.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Render3D
{

namespace
{

quint32 readU32Le(const QByteArray &b, int off)
{
    quint32 v = 0;
    if (off >= 0 && off + 4 <= b.size()) {
        std::memcpy(&v, b.constData() + off, 4);
    }
    return v;
}

void writeU32Le(QByteArray &b, quint32 v)
{
    b.append(reinterpret_cast<const char *>(&v), 4);
}

QQuaternion quatFromGltfArray(const QJsonArray &arr)
{
    if (arr.size() < 4) {
        return QQuaternion();
    }
    const float x = static_cast<float>(arr[0].toDouble(0.0));
    const float y = static_cast<float>(arr[1].toDouble(0.0));
    const float z = static_cast<float>(arr[2].toDouble(0.0));
    const float w = static_cast<float>(arr[3].toDouble(1.0));
    const QQuaternion q(w, x, y, z);
    return q.isNull() ? QQuaternion() : q.normalized();
}

int accessorComponentCount(const QString &typeStr)
{
    if (typeStr == QLatin1String("SCALAR")) return 1;
    if (typeStr == QLatin1String("VEC2"))   return 2;
    if (typeStr == QLatin1String("VEC3"))   return 3;
    if (typeStr == QLatin1String("VEC4"))   return 4;
    if (typeStr == QLatin1String("MAT4"))   return 16;
    return 0;
}

bool readAccessorFloats(
    const QJsonObject &root,
    const QByteArray &binChunk,
    int accessorIndex,
    std::vector<float> &outFloats,
    int &outCompCount)
{
    outFloats.clear();
    outCompCount = 0;

    const QJsonArray accessors = root[QStringLiteral("accessors")].toArray();
    const QJsonArray bufferViews = root[QStringLiteral("bufferViews")].toArray();
    if (accessorIndex < 0 || accessorIndex >= accessors.size()) {
        return false;
    }

    const QJsonObject acc = accessors[accessorIndex].toObject();
    const int componentType = acc[QStringLiteral("componentType")].toInt(0);
    if (componentType != 5126) { // GL_FLOAT
        return false;
    }
    outCompCount = accessorComponentCount(acc[QStringLiteral("type")].toString());
    const int count = acc[QStringLiteral("count")].toInt(0);
    const int bvIdx = acc[QStringLiteral("bufferView")].toInt(-1);
    if (outCompCount <= 0 || count <= 0 || bvIdx < 0 || bvIdx >= bufferViews.size()) {
        return false;
    }

    const QJsonObject bv = bufferViews[bvIdx].toObject();
    const qint64 bvOffset = bv[QStringLiteral("byteOffset")].toInteger(0);
    const qint64 accOffset = acc[QStringLiteral("byteOffset")].toInteger(0);
    const qint64 elemBytes = static_cast<qint64>(outCompCount) * static_cast<qint64>(sizeof(float));
    const qint64 stride = std::max(elemBytes, bv[QStringLiteral("byteStride")].toInteger(elemBytes));
    const qint64 baseOff = bvOffset + accOffset;
    const qint64 binLen = static_cast<qint64>(binChunk.size());

    if (bvOffset < 0 || accOffset < 0 || baseOff < 0 || stride < elemBytes || count <= 0) {
        return false;
    }
    const qint64 lastSpan = static_cast<qint64>(count - 1) * stride + elemBytes;
    if (lastSpan < 0 || baseOff > binLen || lastSpan > binLen - baseOff) {
        return false;
    }

    outFloats.resize(static_cast<size_t>(count) * static_cast<size_t>(outCompCount));
    for (int i = 0; i < count; ++i) {
        const char *src = binChunk.constData() + baseOff + static_cast<qint64>(i) * stride;
        std::memcpy(outFloats.data() + static_cast<size_t>(i) * static_cast<size_t>(outCompCount), src, static_cast<size_t>(elemBytes));
    }
    return true;
}

template <typename T, typename InterpFn>
T sampleKeyframeArray(const std::vector<float> &times, const std::vector<T> &values, float tSec, InterpFn &&interp)
{
    if (times.empty() || values.empty()) {
        return T();
    }
    const size_t n = std::min(times.size(), values.size());
    if (n == 1 || tSec <= times.front()) {
        return values.front();
    }
    if (tSec >= times[n - 1]) {
        return values[n - 1];
    }
    auto it = std::upper_bound(times.begin(), times.begin() + static_cast<std::ptrdiff_t>(n), tSec);
    size_t i1 = static_cast<size_t>(std::distance(times.begin(), it));
    i1 = std::clamp<size_t>(i1, 1, n - 1);
    const size_t i0 = i1 - 1;
    const float dt = times[i1] - times[i0];
    const float alpha = (dt > 1e-6f) ? std::clamp((tSec - times[i0]) / dt, 0.0f, 1.0f) : 0.0f;
    return interp(values[i0], values[i1], alpha);
}

QString canonicalHumanBoneName(const QString &raw)
{
    static const QStringList kCanon = {
        QStringLiteral("hips"), QStringLiteral("spine"), QStringLiteral("chest"),
        QStringLiteral("upperChest"), QStringLiteral("neck"), QStringLiteral("head"),
        QStringLiteral("leftShoulder"), QStringLiteral("leftUpperArm"),
        QStringLiteral("leftLowerArm"), QStringLiteral("leftHand"),
        QStringLiteral("rightShoulder"), QStringLiteral("rightUpperArm"),
        QStringLiteral("rightLowerArm"), QStringLiteral("rightHand"),
        QStringLiteral("leftUpperLeg"), QStringLiteral("leftLowerLeg"), QStringLiteral("leftFoot"),
        QStringLiteral("rightUpperLeg"), QStringLiteral("rightLowerLeg"), QStringLiteral("rightFoot")
    };
    const QString low = raw.trimmed().toLower();
    for (const QString &c : kCanon) {
        if (c.toLower() == low) {
            return c;
        }
    }
    return raw.trimmed();
}

} // namespace

VrmaClip VrmaLoader::loadFromFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        VrmaClip err;
        err.sourcePath = filePath;
        err.errorMessage = QStringLiteral("Failed to open VRMA file: %1").arg(filePath);
        return err;
    }
    const QByteArray bytes = file.readAll();
    file.close();
    VrmaClip clip = loadFromMemory(bytes, QFileInfo(filePath).completeBaseName());
    clip.sourcePath = filePath;
    return clip;
}

VrmaClip VrmaLoader::loadFromMemory(const QByteArray &glbBytes, const QString &virtualName)
{
    VrmaClip clip;
    clip.title = virtualName.isEmpty() ? QStringLiteral("VRM Animation") : virtualName;
    clip.contentSha256 = QString::fromLatin1(QCryptographicHash::hash(glbBytes, QCryptographicHash::Sha256).toHex());

    if (glbBytes.size() < 20) {
        clip.errorMessage = QStringLiteral("VRMA buffer too short.");
        return clip;
    }
    const quint32 magic = readU32Le(glbBytes, 0);
    const quint32 version = readU32Le(glbBytes, 4);
    const quint32 totalLen = readU32Le(glbBytes, 8);
    if (magic != 0x46546C67u || version != 2u || totalLen > static_cast<quint32>(glbBytes.size())) {
        clip.errorMessage = QStringLiteral("Invalid GLB/VRMA binary header.");
        return clip;
    }

    QByteArray jsonChunk;
    QByteArray binChunk;
    quint64 offset = 12;
    const quint64 totalBytes = static_cast<quint64>(glbBytes.size());
    while (offset + 8 <= totalBytes) {
        const quint32 chunkLen = readU32Le(glbBytes, static_cast<int>(offset));
        const quint32 chunkType = readU32Le(glbBytes, static_cast<int>(offset + 4));
        offset += 8;
        if (static_cast<quint64>(chunkLen) > totalBytes - offset) {
            break;
        }
        if (chunkType == 0x4E4F534Au && jsonChunk.isEmpty()) {
            jsonChunk = glbBytes.mid(static_cast<qsizetype>(offset), static_cast<qsizetype>(chunkLen));
        } else if (chunkType == 0x004E4942u && binChunk.isEmpty()) {
            binChunk = glbBytes.mid(static_cast<qsizetype>(offset), static_cast<qsizetype>(chunkLen));
        }
        offset += static_cast<quint64>(chunkLen);
    }

    QJsonParseError jsonErr;
    const QJsonDocument jdoc = QJsonDocument::fromJson(jsonChunk, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !jdoc.isObject()) {
        clip.errorMessage = QStringLiteral("Invalid VRMA JSON chunk: %1").arg(jsonErr.errorString());
        return clip;
    }
    const QJsonObject root = jdoc.object();

    /* Build node hierarchy & rest rotations */
    const QJsonArray nodesArr = root[QStringLiteral("nodes")].toArray();
    const int nodeCount = nodesArr.size();
    std::vector<int> parentOf(static_cast<size_t>(nodeCount), -1);
    std::vector<QQuaternion> restLocal(static_cast<size_t>(nodeCount));
    std::vector<QQuaternion> restWorld(static_cast<size_t>(nodeCount));
    std::vector<bool> worldComputed(static_cast<size_t>(nodeCount), false);
    std::vector<bool> worldVisiting(static_cast<size_t>(nodeCount), false);
    std::vector<QVector3D> restTranslation(static_cast<size_t>(nodeCount));

    for (int i = 0; i < nodeCount; ++i) {
        const QJsonObject no = nodesArr[i].toObject();
        if (no.contains(QStringLiteral("rotation"))) {
            restLocal[static_cast<size_t>(i)] = quatFromGltfArray(no[QStringLiteral("rotation")].toArray());
        }
        if (no.contains(QStringLiteral("translation"))) {
            const QJsonArray ta = no[QStringLiteral("translation")].toArray();
            if (ta.size() >= 3) {
                restTranslation[static_cast<size_t>(i)] = QVector3D(
                    static_cast<float>(ta[0].toDouble(0.0)),
                    static_cast<float>(ta[1].toDouble(0.0)),
                    static_cast<float>(ta[2].toDouble(0.0)));
            }
        }
        const QJsonArray children = no[QStringLiteral("children")].toArray();
        for (const QJsonValue &cv : children) {
            const int ci = cv.toInt(-1);
            if (ci >= 0 && ci < nodeCount) {
                parentOf[static_cast<size_t>(ci)] = i;
            }
        }
    }

    auto computeWorldRot = [&](auto &self, int idx) -> QQuaternion {
        if (idx < 0 || idx >= nodeCount) {
            return QQuaternion();
        }
        if (worldComputed[static_cast<size_t>(idx)]) {
            return restWorld[static_cast<size_t>(idx)];
        }
        if (worldVisiting[static_cast<size_t>(idx)]) {
            return restLocal[static_cast<size_t>(idx)];
        }
        worldVisiting[static_cast<size_t>(idx)] = true;
        const int p = parentOf[static_cast<size_t>(idx)];
        const QQuaternion pw = (p >= 0) ? self(self, p) : QQuaternion();
        restWorld[static_cast<size_t>(idx)] = (pw * restLocal[static_cast<size_t>(idx)]).normalized();
        worldVisiting[static_cast<size_t>(idx)] = false;
        worldComputed[static_cast<size_t>(idx)] = true;
        return restWorld[static_cast<size_t>(idx)];
    };
    for (int i = 0; i < nodeCount; ++i) {
        computeWorldRot(computeWorldRot, i);
    }

    /* Map node index -> canonical boneName & expression preset */
    QMap<int, QString> nodeToBone;
    QMap<int, QString> nodeToExpr;
    const QJsonObject vrmaExt = root[QStringLiteral("extensions")].toObject()[QStringLiteral("VRMC_vrm_animation")].toObject();
    const QJsonObject humanBones = vrmaExt[QStringLiteral("humanoid")].toObject()[QStringLiteral("humanBones")].toObject();
    for (auto it = humanBones.constBegin(); it != humanBones.constEnd(); ++it) {
        const int nIdx = it.value().toObject()[QStringLiteral("node")].toInt(-1);
        if (nIdx >= 0 && nIdx < nodeCount) {
            const QString bName = canonicalHumanBoneName(it.key());
            nodeToBone.insert(nIdx, bName);
            clip.restBoneLocalRot.insert(bName, restLocal[static_cast<size_t>(nIdx)]);
            const int p = parentOf[static_cast<size_t>(nIdx)];
            clip.restBoneParentWorldRot.insert(bName, (p >= 0) ? restWorld[static_cast<size_t>(p)] : QQuaternion());
        }
    }
    const QJsonObject exprPresets = vrmaExt[QStringLiteral("expressions")].toObject()[QStringLiteral("preset")].toObject();
    for (auto it = exprPresets.constBegin(); it != exprPresets.constEnd(); ++it) {
        const int nIdx = it.value().toObject()[QStringLiteral("node")].toInt(-1);
        if (nIdx >= 0 && nIdx < nodeCount) {
            nodeToExpr.insert(nIdx, it.key().trimmed().toLower());
        }
    }

    /* Fallback to node names when VRMC_vrm_animation extension is omitted */
    if (nodeToBone.isEmpty()) {
        static const QStringList kKnownBones = {
            QStringLiteral("hips"), QStringLiteral("spine"), QStringLiteral("chest"),
            QStringLiteral("upperChest"), QStringLiteral("neck"), QStringLiteral("head"),
            QStringLiteral("leftShoulder"), QStringLiteral("leftUpperArm"),
            QStringLiteral("leftLowerArm"), QStringLiteral("leftHand"),
            QStringLiteral("rightShoulder"), QStringLiteral("rightUpperArm"),
            QStringLiteral("rightLowerArm"), QStringLiteral("rightHand"),
            QStringLiteral("leftUpperLeg"), QStringLiteral("leftLowerLeg"), QStringLiteral("leftFoot"),
            QStringLiteral("rightUpperLeg"), QStringLiteral("rightLowerLeg"), QStringLiteral("rightFoot")
        };
        for (int i = 0; i < nodeCount; ++i) {
            const QString nName = nodesArr[i].toObject()[QStringLiteral("name")].toString();
            const QString canon = canonicalHumanBoneName(nName);
            if (kKnownBones.contains(canon)) {
                nodeToBone.insert(i, canon);
                clip.restBoneLocalRot.insert(canon, restLocal[static_cast<size_t>(i)]);
                const int p = parentOf[static_cast<size_t>(i)];
                clip.restBoneParentWorldRot.insert(canon, (p >= 0) ? restWorld[static_cast<size_t>(p)] : QQuaternion());
            }
        }
    }

    const QJsonArray anims = root[QStringLiteral("animations")].toArray();
    if (anims.isEmpty()) {
        clip.errorMessage = QStringLiteral("No animations array in VRMA.");
        return clip;
    }

    const QJsonObject anim0 = anims[0].toObject();
    if (anim0.contains(QStringLiteral("name")) && !anim0[QStringLiteral("name")].toString().isEmpty()) {
        clip.title = anim0[QStringLiteral("name")].toString();
    }
    const QJsonArray samplers = anim0[QStringLiteral("samplers")].toArray();
    const QJsonArray channels = anim0[QStringLiteral("channels")].toArray();

    for (const QJsonValue &cv : channels) {
        const QJsonObject ch = cv.toObject();
        const int sampIdx = ch[QStringLiteral("sampler")].toInt(-1);
        const QJsonObject target = ch[QStringLiteral("target")].toObject();
        const int targetNode = target[QStringLiteral("node")].toInt(-1);
        const QString path = target[QStringLiteral("path")].toString();

        if (sampIdx < 0 || sampIdx >= samplers.size() || targetNode < 0) {
            continue;
        }
        const QJsonObject samp = samplers[sampIdx].toObject();
        std::vector<float> times;
        std::vector<float> outVals;
        int inComp = 0;
        int outComp = 0;
        if (!readAccessorFloats(root, binChunk, samp[QStringLiteral("input")].toInt(-1), times, inComp)
            || inComp != 1
            || !readAccessorFloats(root, binChunk, samp[QStringLiteral("output")].toInt(-1), outVals, outComp)) {
            continue;
        }
        if (!times.empty()) {
            clip.durationSec = std::max(clip.durationSec, times.back());
        }

        const bool isCubic = (samp[QStringLiteral("interpolation")].toString() == QLatin1String("CUBICSPLINE"));
        const size_t valStride = isCubic ? 3u : 1u;
        const size_t valOffset = isCubic ? 1u : 0u;

        if (nodeToBone.contains(targetNode)) {
            const QString boneName = nodeToBone.value(targetNode);
            if (path == QLatin1String("rotation") && outComp == 4 && outVals.size() >= times.size() * 4u * valStride) {
                VrmaRotationTrack tr;
                tr.boneName = boneName;
                tr.times = times;
                tr.values.resize(times.size());
                for (size_t k = 0; k < times.size(); ++k) {
                    const float *p = outVals.data() + (k * valStride + valOffset) * 4u;
                    const QQuaternion q(p[3], p[0], p[1], p[2]);
                    tr.values[k] = q.isNull() ? QQuaternion() : q.normalized();
                }
                clip.boneTracks.push_back(std::move(tr));
            } else if (path == QLatin1String("translation") && outComp == 3 && outVals.size() >= times.size() * 3u * valStride) {
                VrmaTranslationTrack tr;
                tr.boneName = boneName;
                tr.times = times;
                tr.values.resize(times.size());
                const QVector3D restT = (boneName == QLatin1String("hips")) ? restTranslation[static_cast<size_t>(targetNode)] : QVector3D();
                for (size_t k = 0; k < times.size(); ++k) {
                    const float *p = outVals.data() + (k * valStride + valOffset) * 3u;
                    tr.values[k] = QVector3D(p[0], p[1], p[2]) - restT;
                }
                clip.translationTracks.push_back(std::move(tr));
            }
        } else if (nodeToExpr.contains(targetNode) && path == QLatin1String("translation") && outComp == 3 && outVals.size() >= times.size() * 3u * valStride) {
            VrmaExpressionTrack et;
            et.expressionName = nodeToExpr.value(targetNode);
            et.times = times;
            et.weights.resize(times.size());
            for (size_t k = 0; k < times.size(); ++k) {
                et.weights[k] = std::clamp(outVals[(k * valStride + valOffset) * 3u], 0.0f, 1.0f);
            }
            clip.expressionTracks.push_back(std::move(et));
        }
    }

    clip.valid = !clip.boneTracks.empty();
    if (!clip.valid && clip.errorMessage.isEmpty()) {
        clip.errorMessage = QStringLiteral("No humanoid bone tracks found in VRMA.");
    }
    return clip;
}

VrmaSampledFrame VrmaLoader::sampleAtTime(const VrmaClip &clip, float timeSec)
{
    VrmaSampledFrame out;
    if (!clip.valid) {
        return out;
    }

    const float t = (clip.durationSec > 1e-5f) ? std::clamp(timeSec, 0.0f, clip.durationSec) : 0.0f;

    for (const VrmaRotationTrack &tr : clip.boneTracks) {
        const QQuaternion animLocal = sampleKeyframeArray(
            tr.times,
            tr.values,
            t,
            [](const QQuaternion &a, const QQuaternion &b, float alpha) {
                return QQuaternion::slerp(a, b, alpha).normalized();
            });
        const QQuaternion restLocal = clip.restBoneLocalRot.value(tr.boneName);
        const QQuaternion restParentW = clip.restBoneParentWorldRot.value(tr.boneName);
        const QQuaternion localDelta = (animLocal * restLocal.conjugated()).normalized();
        const QQuaternion normRot = (restParentW * localDelta * restParentW.conjugated()).normalized();
        out.normalizedBoneRotations.insert(tr.boneName, normRot);
    }

    for (const VrmaTranslationTrack &tr : clip.translationTracks) {
        if (tr.boneName == QLatin1String("hips")) {
            out.hipsDelta = sampleKeyframeArray(
                tr.times,
                tr.values,
                t,
                [](const QVector3D &a, const QVector3D &b, float alpha) {
                    return a + (b - a) * alpha;
                });
            break;
        }
    }

    float bestW = 0.0f;
    for (const VrmaExpressionTrack &et : clip.expressionTracks) {
        const float w = sampleKeyframeArray(
            et.times,
            et.weights,
            t,
            [](float a, float b, float alpha) {
                return a + (b - a) * alpha;
            });
        if (w > bestW) {
            bestW = w;
            out.dominantExpression = et.expressionName;
            out.dominantExpressionWeight = w;
        }
    }

    return out;
}

QByteArray VrmaLoader::buildProceduralDemoVrma(const QString &clipName)
{
    struct TrackSpec
    {
        const char *bone;
        float euler0[3];
        float euler1[3];
        float euler2[3];
        float euler3[3];
    };
    static const TrackSpec kTracks[] = {
        {"hips",          { 0.f,  -8.f,  0.f}, { 4.f,  -20.f,  3.f}, { -4.f,  26.f, -4.f}, { 0.f,  18.f, -2.f}},
        {"spine",         { 4.f,  -6.f,  0.f}, { 8.f,  -14.f,  4.f}, {-10.f,  18.f, -5.f}, {-4.f,  12.f, -3.f}},
        {"chest",         { 4.f,  -6.f,  0.f}, { 8.f,  -12.f,  4.f}, {-10.f,  16.f, -4.f}, {-4.f,  10.f, -2.f}},
        {"head",          {-4.f,   8.f,  0.f}, {-6.f,   16.f, -4.f}, {  6.f, -18.f,  3.f}, { 2.f, -10.f,  0.f}},
        {"rightUpperArm", { 0.f,  15.f, -55.f}, {-65.f, 20.f, -25.f}, {55.f, -45.f,  30.f}, {30.f, -30.f, 15.f}},
        {"rightLowerArm", {15.f,   0.f, -15.f}, {85.f,  10.f,   0.f}, {20.f, -10.f,   0.f}, {12.f, -10.f,  0.f}},
        {"leftUpperArm",  { 0.f, -15.f,  55.f}, {20.f, -25.f,  45.f}, {-25.f, 25.f,  55.f}, {-15.f, 20.f, 45.f}}
    };

    const float keyTimes[4] = {0.0f, 0.45f, 1.00f, 1.50f};
    QByteArray bin;
    QJsonArray bufferViews;
    QJsonArray accessors;
    QJsonArray nodes;
    QJsonObject humanBones;
    QJsonObject exprPresets;
    QJsonArray samplers;
    QJsonArray channels;

    auto addBufferView = [&](const QByteArray &chunkBytes) -> int {
        while (bin.size() % 4 != 0) bin.append('\0');
        const int off = bin.size();
        bin.append(chunkBytes);
        const int bvIdx = bufferViews.size();
        bufferViews.append(QJsonObject{
            {QStringLiteral("buffer"), 0},
            {QStringLiteral("byteOffset"), off},
            {QStringLiteral("byteLength"), chunkBytes.size()}
        });
        return bvIdx;
    };

    auto addFloatScalarAccessor = [&](const float *vals, int cnt) -> int {
        QByteArray bytes(reinterpret_cast<const char *>(vals), cnt * static_cast<int>(sizeof(float)));
        const int bv = addBufferView(bytes);
        const int accIdx = accessors.size();
        accessors.append(QJsonObject{
            {QStringLiteral("bufferView"), bv},
            {QStringLiteral("componentType"), 5126},
            {QStringLiteral("count"), cnt},
            {QStringLiteral("type"), QStringLiteral("SCALAR")},
            {QStringLiteral("min"), QJsonArray{static_cast<double>(vals[0])}},
            {QStringLiteral("max"), QJsonArray{static_cast<double>(vals[cnt - 1])}}
        });
        return accIdx;
    };

    const int timeAcc = addFloatScalarAccessor(keyTimes, 4);

    int nodeIdx = 0;
    for (const TrackSpec &ts : kTracks) {
        const QString bName = QString::fromLatin1(ts.bone);
        QJsonObject no{{QStringLiteral("name"), bName}};
        if (nodeIdx > 0) {
            QJsonObject prev = nodes[0].toObject();
            QJsonArray ch = prev[QStringLiteral("children")].toArray();
            ch.append(nodeIdx);
            prev[QStringLiteral("children")] = ch;
            nodes[0] = prev;
        }
        nodes.append(no);
        humanBones[bName] = QJsonObject{{QStringLiteral("node"), nodeIdx}};

        float quats[16];
        const float *eulers[4] = {ts.euler0, ts.euler1, ts.euler2, ts.euler3};
        for (int k = 0; k < 4; ++k) {
            const QQuaternion q = QQuaternion::fromEulerAngles(eulers[k][0], eulers[k][1], eulers[k][2]).normalized();
            quats[k * 4 + 0] = q.x();
            quats[k * 4 + 1] = q.y();
            quats[k * 4 + 2] = q.z();
            quats[k * 4 + 3] = q.scalar();
        }
        const int bv = addBufferView(QByteArray(reinterpret_cast<const char *>(quats), sizeof(quats)));
        const int rotAcc = accessors.size();
        accessors.append(QJsonObject{
            {QStringLiteral("bufferView"), bv},
            {QStringLiteral("componentType"), 5126},
            {QStringLiteral("count"), 4},
            {QStringLiteral("type"), QStringLiteral("VEC4")}
        });

        const int sampIdx = samplers.size();
        samplers.append(QJsonObject{
            {QStringLiteral("input"), timeAcc},
            {QStringLiteral("interpolation"), QStringLiteral("LINEAR")},
            {QStringLiteral("output"), rotAcc}
        });
        channels.append(QJsonObject{
            {QStringLiteral("sampler"), sampIdx},
            {QStringLiteral("target"), QJsonObject{
                {QStringLiteral("node"), nodeIdx},
                {QStringLiteral("path"), QStringLiteral("rotation")}
            }}
        });
        ++nodeIdx;
    }

    /* Expression preset node ("happy") */
    nodes.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("expr_happy")}});
    exprPresets[QStringLiteral("happy")] = QJsonObject{{QStringLiteral("node"), nodeIdx}};
    const float exprVec3[12] = {
        0.0f, 0.0f, 0.0f,
        0.25f, 0.0f, 0.0f,
        0.85f, 0.0f, 0.0f,
        0.70f, 0.0f, 0.0f
    };
    const int eBv = addBufferView(QByteArray(reinterpret_cast<const char *>(exprVec3), sizeof(exprVec3)));
    const int eAcc = accessors.size();
    accessors.append(QJsonObject{
        {QStringLiteral("bufferView"), eBv},
        {QStringLiteral("componentType"), 5126},
        {QStringLiteral("count"), 4},
        {QStringLiteral("type"), QStringLiteral("VEC3")}
    });
    const int eSamp = samplers.size();
    samplers.append(QJsonObject{
        {QStringLiteral("input"), timeAcc},
        {QStringLiteral("interpolation"), QStringLiteral("LINEAR")},
        {QStringLiteral("output"), eAcc}
    });
    channels.append(QJsonObject{
        {QStringLiteral("sampler"), eSamp},
        {QStringLiteral("target"), QJsonObject{
            {QStringLiteral("node"), nodeIdx},
            {QStringLiteral("path"), QStringLiteral("translation")}
        }}
    });

    while (bin.size() % 4 != 0) bin.append('\0');

    const QJsonObject gltfJson{
        {QStringLiteral("asset"), QJsonObject{{QStringLiteral("version"), QStringLiteral("2.0")}}},
        {QStringLiteral("extensionsUsed"), QJsonArray{QStringLiteral("VRMC_vrm_animation")}},
        {QStringLiteral("extensions"), QJsonObject{
            {QStringLiteral("VRMC_vrm_animation"), QJsonObject{
                {QStringLiteral("specVersion"), QStringLiteral("1.0")},
                {QStringLiteral("humanoid"), QJsonObject{{QStringLiteral("humanBones"), humanBones}}},
                {QStringLiteral("expressions"), QJsonObject{{QStringLiteral("preset"), exprPresets}}}
            }}
        }},
        {QStringLiteral("nodes"), nodes},
        {QStringLiteral("animations"), QJsonArray{
            QJsonObject{
                {QStringLiteral("name"), clipName},
                {QStringLiteral("samplers"), samplers},
                {QStringLiteral("channels"), channels}
            }
        }},
        {QStringLiteral("bufferViews"), bufferViews},
        {QStringLiteral("accessors"), accessors},
        {QStringLiteral("buffers"), QJsonArray{QJsonObject{{QStringLiteral("byteLength"), bin.size()}}}}
    };

    QByteArray jsonBytes = QJsonDocument(gltfJson).toJson(QJsonDocument::Compact);
    while (jsonBytes.size() % 4 != 0) jsonBytes.append(' ');

    QByteArray glb;
    const quint32 totalBytes = 12u + 8u + static_cast<quint32>(jsonBytes.size()) + 8u + static_cast<quint32>(bin.size());
    writeU32Le(glb, 0x46546C67u);
    writeU32Le(glb, 2u);
    writeU32Le(glb, totalBytes);
    writeU32Le(glb, static_cast<quint32>(jsonBytes.size()));
    writeU32Le(glb, 0x4E4F534Au);
    glb.append(jsonBytes);
    writeU32Le(glb, static_cast<quint32>(bin.size()));
    writeU32Le(glb, 0x004E4942u);
    glb.append(bin);
    return glb;
}

} // namespace Render3D
