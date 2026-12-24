#include "NormalizedBoneRig.h"

namespace Render3D
{

QString NormalizedBoneRig::canonicalBoneName(const QString &rawName)
{
    const QString trimmed = rawName.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    /* Map common snake_case / PascalCase variants to standard VRM camelCase bone names. */
    const QString lower = trimmed.toLower();
    if (lower == QLatin1String("hips")) return QStringLiteral("hips");
    if (lower == QLatin1String("spine")) return QStringLiteral("spine");
    if (lower == QLatin1String("chest")) return QStringLiteral("chest");
    if (lower == QLatin1String("upperchest") || lower == QLatin1String("upper_chest")) return QStringLiteral("upperChest");
    if (lower == QLatin1String("neck")) return QStringLiteral("neck");
    if (lower == QLatin1String("head")) return QStringLiteral("head");
    if (lower == QLatin1String("leftshoulder") || lower == QLatin1String("left_shoulder")) return QStringLiteral("leftShoulder");
    if (lower == QLatin1String("rightshoulder") || lower == QLatin1String("right_shoulder")) return QStringLiteral("rightShoulder");
    if (lower == QLatin1String("leftupperarm") || lower == QLatin1String("left_upper_arm")) return QStringLiteral("leftUpperArm");
    if (lower == QLatin1String("rightupperarm") || lower == QLatin1String("right_upper_arm")) return QStringLiteral("rightUpperArm");
    if (lower == QLatin1String("leftlowerarm") || lower == QLatin1String("left_lower_arm")) return QStringLiteral("leftLowerArm");
    if (lower == QLatin1String("rightlowerarm") || lower == QLatin1String("right_lower_arm")) return QStringLiteral("rightLowerArm");
    if (lower == QLatin1String("lefthand") || lower == QLatin1String("left_hand")) return QStringLiteral("leftHand");
    if (lower == QLatin1String("righthand") || lower == QLatin1String("right_hand")) return QStringLiteral("rightHand");
    if (lower == QLatin1String("leftupperleg") || lower == QLatin1String("left_upper_leg")) return QStringLiteral("leftUpperLeg");
    if (lower == QLatin1String("rightupperleg") || lower == QLatin1String("right_upper_leg")) return QStringLiteral("rightUpperLeg");
    if (lower == QLatin1String("leftlowerleg") || lower == QLatin1String("left_lower_leg")) return QStringLiteral("leftLowerLeg");
    if (lower == QLatin1String("rightlowerleg") || lower == QLatin1String("right_lower_leg")) return QStringLiteral("rightLowerLeg");
    if (lower == QLatin1String("leftfoot") || lower == QLatin1String("left_foot")) return QStringLiteral("leftFoot");
    if (lower == QLatin1String("rightfoot") || lower == QLatin1String("right_foot")) return QStringLiteral("rightFoot");

    /* Map all 30 VRM 0.0 & VRM 1.0 Humanoid Finger Bones */
    static const char *kSide[2] = {"left", "right"};
    static const char *kFinger[5] = {"Thumb", "Index", "Middle", "Ring", "Little"};
    static const char *kSeg[3] = {"Proximal", "Intermediate", "Distal"};
    for (int s = 0; s < 2; ++s) {
        for (int f = 0; f < 5; ++f) {
            for (int g = 0; g < 3; ++g) {
                const QString camel = QString::fromLatin1(kSide[s])
                    + QString::fromLatin1(kFinger[f])
                    + QString::fromLatin1(kSeg[g]);
                const QString snake = (QString::fromLatin1(kSide[s]) + QLatin1Char('_')
                    + QString::fromLatin1(kFinger[f]) + QLatin1Char('_')
                    + QString::fromLatin1(kSeg[g])).toLower();
                if (lower == camel.toLower() || lower == snake) {
                    return camel;
                }
                if (f == 0 && g == 0) {
                    const QString meta = QString::fromLatin1(kSide[s]) + QStringLiteral("ThumbMetacarpal");
                    const QString metaSnake = QString::fromLatin1(kSide[s]) + QStringLiteral("_thumb_metacarpal");
                    if (lower == meta.toLower() || lower == metaSnake) {
                        return QString::fromLatin1(kSide[s]) + QStringLiteral("ThumbProximal");
                    }
                }
            }
        }
    }
    return trimmed;
}

void NormalizedBoneRig::captureRestPose(VrmModel &model)
{
    const size_t n = model.nodes.size();
    model.humanoid.nodeRestWorldRotations.assign(n, QQuaternion());
    if (n == 0) {
        return;
    }

    QQuaternion facingFix;
    if (model.normalizeFacingRotateY180) {
        facingFix = QQuaternion::fromAxisAndAngle(QVector3D(0.0f, 1.0f, 0.0f), 180.0f);
    }

    std::vector<bool> visited(n, false);
    auto computeNode = [&](auto &self, int idx) -> void {
        if (idx < 0 || static_cast<size_t>(idx) >= n || visited[static_cast<size_t>(idx)]) {
            return;
        }
        visited[static_cast<size_t>(idx)] = true;
        VrmNode &node = model.nodes[static_cast<size_t>(idx)];
        QQuaternion parentWorld;
        if (node.parentIndex >= 0 && static_cast<size_t>(node.parentIndex) < n) {
            self(self, node.parentIndex);
            parentWorld = model.humanoid.nodeRestWorldRotations[static_cast<size_t>(node.parentIndex)];
        } else {
            parentWorld = facingFix;
        }
        const QQuaternion worldRot = (parentWorld * node.restRotation).normalized();
        node.restWorldRotation = worldRot;
        model.humanoid.nodeRestWorldRotations[static_cast<size_t>(idx)] = worldRot;
    };

    for (int i = 0; i < static_cast<int>(n); ++i) {
        computeNode(computeNode, i);
    }
}

QQuaternion NormalizedBoneRig::normalizedToRawLocalRotation(
    const VrmModel &model,
    int nodeIndex,
    const QQuaternion &normalizedLocalRotation)
{
    if (nodeIndex < 0 || static_cast<size_t>(nodeIndex) >= model.nodes.size()) {
        return normalizedLocalRotation;
    }
    const VrmNode &node = model.nodes[static_cast<size_t>(nodeIndex)];
    QQuaternion parentRestWorld;
    if (node.parentIndex >= 0 && static_cast<size_t>(node.parentIndex) < model.nodes.size()) {
        parentRestWorld = model.nodes[static_cast<size_t>(node.parentIndex)].restWorldRotation;
    } else if (model.normalizeFacingRotateY180) {
        parentRestWorld = QQuaternion::fromAxisAndAngle(QVector3D(0.0f, 1.0f, 0.0f), 180.0f);
    }
    /* Formula from VRM 1.0 spec / three-vrm:
     * R_world_target = R_parent_rest_world * R_normalized_local ... when mapping to bone's unbaked local frame:
     * local_rot = conjugate(R_parent_rest) * R_norm_local * R_bone_rest_world */
    return (parentRestWorld.conjugated() * normalizedLocalRotation * node.restWorldRotation).normalized();
}

void NormalizedBoneRig::evaluateWorldMatrices(
    const VrmModel &model,
    const QMatrix4x4 &instanceWorldTransform,
    const QMap<QString, QQuaternion> &normalizedBoneRotations,
    std::vector<QMatrix4x4> &outWorldMatrices)
{
    const size_t n = model.nodes.size();
    outWorldMatrices.resize(n);
    if (n == 0) {
        return;
    }

    /* Reverse map node -> canonical bone name if one exists and has a normalized rotation override. */
    std::vector<QQuaternion> localOverrides(n);
    std::vector<bool> hasOverride(n, false);
    for (auto it = normalizedBoneRotations.constBegin(); it != normalizedBoneRotations.constEnd(); ++it) {
        const QString canon = canonicalBoneName(it.key());
        const auto nodeIt = model.humanoid.boneNameToNodeIndex.constFind(canon);
        if (nodeIt != model.humanoid.boneNameToNodeIndex.constEnd()) {
            const int nodeIdx = nodeIt.value();
            if (nodeIdx >= 0 && static_cast<size_t>(nodeIdx) < n) {
                localOverrides[static_cast<size_t>(nodeIdx)] =
                    normalizedToRawLocalRotation(model, nodeIdx, it.value());
                hasOverride[static_cast<size_t>(nodeIdx)] = true;
            }
        }
    }

    QMatrix4x4 rootWorld = instanceWorldTransform;
    if (model.normalizeFacingRotateY180) {
        rootWorld.rotate(180.0f, 0.0f, 1.0f, 0.0f);
    }

    std::vector<bool> visited(n, false);
    auto evalNode = [&](auto &self, int idx) -> void {
        if (idx < 0 || static_cast<size_t>(idx) >= n || visited[static_cast<size_t>(idx)]) {
            return;
        }
        visited[static_cast<size_t>(idx)] = true;
        const VrmNode &node = model.nodes[static_cast<size_t>(idx)];
        QMatrix4x4 localMat;
        localMat.translate(node.restTranslation);
        localMat.rotate(hasOverride[static_cast<size_t>(idx)]
            ? localOverrides[static_cast<size_t>(idx)]
            : node.restRotation);
        localMat.scale(node.restScale);

        if (node.parentIndex >= 0 && static_cast<size_t>(node.parentIndex) < n) {
            self(self, node.parentIndex);
            outWorldMatrices[static_cast<size_t>(idx)] =
                outWorldMatrices[static_cast<size_t>(node.parentIndex)] * localMat;
        } else {
            outWorldMatrices[static_cast<size_t>(idx)] = rootWorld * localMat;
        }
    };

    for (int i = 0; i < static_cast<int>(n); ++i) {
        evalNode(evalNode, i);
    }
}

} // namespace Render3D
