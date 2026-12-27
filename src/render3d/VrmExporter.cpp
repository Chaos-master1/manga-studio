#include "VrmExporter.h"
#include "WicImageCodec.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace Render3D
{
namespace
{

constexpr std::uint32_t kGlbMagic = 0x46546C67u;     // "glTF"
constexpr std::uint32_t kGlbVersion = 2u;
constexpr std::uint32_t kChunkJson = 0x4E4F534Au;    // "JSON"
constexpr std::uint32_t kChunkBin = 0x004E4942u;     // "BIN\0"

constexpr int kComponentUnsignedShort = 5123;
constexpr int kComponentUnsignedInt = 5125;
constexpr int kComponentFloat = 5126;

constexpr int kTargetArrayBuffer = 34962;
constexpr int kTargetElementArrayBuffer = 34963;

void appendU32LE(QByteArray &buf, std::uint32_t v)
{
    buf.append(reinterpret_cast<const char *>(&v), 4);
}

void align4(QByteArray &buf, char padByte)
{
    while ((buf.size() % 4) != 0) {
        buf.append(padByte);
    }
}

struct GlbBuilder
{
    QByteArray bin;
    QJsonArray bufferViews;
    QJsonArray accessors;

    int addBufferView(const void *data, size_t byteLen, int target = 0)
    {
        align4(bin, '\0');
        const int offset = static_cast<int>(bin.size());
        if (byteLen > 0 && data) {
            bin.append(reinterpret_cast<const char *>(data), static_cast<qsizetype>(byteLen));
        }
        align4(bin, '\0');
        QJsonObject bv;
        bv.insert(QStringLiteral("buffer"), 0);
        bv.insert(QStringLiteral("byteOffset"), offset);
        bv.insert(QStringLiteral("byteLength"), static_cast<int>(byteLen));
        if (target != 0) {
            bv.insert(QStringLiteral("target"), target);
        }
        const int idx = static_cast<int>(bufferViews.size());
        bufferViews.append(bv);
        return idx;
    }

    int addAccessor(
        int bvIdx,
        int componentType,
        int count,
        const QString &typeStr,
        const QJsonArray &minArr = QJsonArray(),
        const QJsonArray &maxArr = QJsonArray())
    {
        QJsonObject acc;
        acc.insert(QStringLiteral("bufferView"), bvIdx);
        acc.insert(QStringLiteral("byteOffset"), 0);
        acc.insert(QStringLiteral("componentType"), componentType);
        acc.insert(QStringLiteral("count"), count);
        acc.insert(QStringLiteral("type"), typeStr);
        if (!minArr.isEmpty()) acc.insert(QStringLiteral("min"), minArr);
        if (!maxArr.isEmpty()) acc.insert(QStringLiteral("max"), maxArr);
        const int idx = static_cast<int>(accessors.size());
        accessors.append(acc);
        return idx;
    }
};

QString alphaModeToString(VrmAlphaMode mode)
{
    switch (mode) {
    case VrmAlphaMode::Mask:  return QStringLiteral("MASK");
    case VrmAlphaMode::Blend: return QStringLiteral("BLEND");
    case VrmAlphaMode::Opaque:
    default:                  return QStringLiteral("OPAQUE");
    }
}

bool isVrm1StandardPresetName(const QString &name)
{
    static const QSet<QString> kPresets = {
        QStringLiteral("happy"), QStringLiteral("angry"), QStringLiteral("sad"),
        QStringLiteral("relaxed"), QStringLiteral("surprised"),
        QStringLiteral("aa"), QStringLiteral("ih"), QStringLiteral("ou"),
        QStringLiteral("ee"), QStringLiteral("oh"),
        QStringLiteral("blink"), QStringLiteral("blinkLeft"), QStringLiteral("blinkRight"),
        QStringLiteral("lookUp"), QStringLiteral("lookDown"),
        QStringLiteral("lookLeft"), QStringLiteral("lookRight"),
        QStringLiteral("neutral")
    };
    return kPresets.contains(name);
}

} // namespace

QByteArray VrmExporter::serializeVrm1Glb(const VrmModel &model, QString *errorOut)
{
    if (!model.valid || model.meshes.empty() || model.nodes.empty()) {
        if (errorOut) *errorOut = QStringLiteral("Invalid or empty VrmModel cannot be exported.");
        return {};
    }

    GlbBuilder gb;

    /* 1. Encode textures -> PNG images + textures arrays */
    QJsonArray imagesArr;
    QJsonArray texturesArr;
    QJsonArray samplersArr;
    samplersArr.append(QJsonObject{
        {QStringLiteral("magFilter"), 9729}, // LINEAR
        {QStringLiteral("minFilter"), 9987}, // LINEAR_MIPMAP_LINEAR
        {QStringLiteral("wrapS"), 10497},    // REPEAT (glTF 2.0 default)
        {QStringLiteral("wrapT"), 10497}
    });

    for (size_t ti = 0; ti < model.textures.size(); ++ti) {
        const VrmTexture &tex = model.textures[ti];
        QByteArray pngBytes;
        QString encErr;
        if (!WicImageCodec::encodePng(tex.imageRgba8, &pngBytes, &encErr)) {
            if (errorOut) {
                *errorOut = QStringLiteral("Failed to encode texture %1: %2").arg(tex.name, encErr);
            }
            return {};
        }
        const int bvIdx = gb.addBufferView(pngBytes.constData(), static_cast<size_t>(pngBytes.size()));
        const int imgIdx = static_cast<int>(imagesArr.size());
        imagesArr.append(QJsonObject{
            {QStringLiteral("name"), tex.name},
            {QStringLiteral("bufferView"), bvIdx},
            {QStringLiteral("mimeType"), QStringLiteral("image/png")}
        });
        texturesArr.append(QJsonObject{
            {QStringLiteral("name"), tex.name},
            {QStringLiteral("source"), imgIdx},
            {QStringLiteral("sampler"), 0}
        });
    }

    /* 2. Materials (+ VRMC_materials_mtoon) */
    QJsonArray materialsArr;
    for (const VrmMaterial &m : model.materials) {
        QJsonObject pbr;
        pbr.insert(QStringLiteral("baseColorFactor"), QJsonArray{m.baseColor[0], m.baseColor[1], m.baseColor[2], m.baseColor[3]});
        pbr.insert(QStringLiteral("metallicFactor"), 0.0);
        pbr.insert(QStringLiteral("roughnessFactor"), 1.0);
        if (m.baseColorTextureIndex >= 0 && m.baseColorTextureIndex < texturesArr.size()) {
            pbr.insert(QStringLiteral("baseColorTexture"), QJsonObject{{QStringLiteral("index"), m.baseColorTextureIndex}});
        }

        QJsonObject mObj;
        mObj.insert(QStringLiteral("name"), m.name);
        mObj.insert(QStringLiteral("pbrMetallicRoughness"), pbr);
        mObj.insert(QStringLiteral("alphaMode"), alphaModeToString(m.alphaMode));
        if (m.alphaMode == VrmAlphaMode::Mask) {
            mObj.insert(QStringLiteral("alphaCutoff"), static_cast<double>(m.alphaCutoff));
        }
        mObj.insert(QStringLiteral("doubleSided"), m.doubleSided);

        if (m.isMToon) {
            const bool hasOutline = (!m.suppressOutline && m.outlineWidthFactor > 0.01f);
            mObj.insert(QStringLiteral("extensions"), QJsonObject{
                {QStringLiteral("VRMC_materials_mtoon"), QJsonObject{
                    {QStringLiteral("specVersion"), QStringLiteral("1.0")},
                    {QStringLiteral("shadeColorFactor"), QJsonArray{m.shadeColor[0], m.shadeColor[1], m.shadeColor[2]}},
                    {QStringLiteral("outlineWidthMode"), hasOutline ? QStringLiteral("worldCoordinates") : QStringLiteral("none")},
                    {QStringLiteral("outlineWidthFactor"), hasOutline ? static_cast<double>(m.outlineWidthFactor * 0.002f) : 0.0}
                }}
            });
        }
        materialsArr.append(mObj);
    }

    /* 3. Meshes & Primitives (+ morph targets) */
    QJsonArray meshesArr;
    for (const VrmMesh &mesh : model.meshes) {
        QJsonArray primsArr;
        QJsonArray meshTargetNames;
        bool targetNamesRecorded = false;

        for (const VrmPrimitive &pr : mesh.primitives) {
            if (pr.vertices.empty() || pr.indices.empty()) continue;

            const size_t vc = pr.vertices.size();
            std::vector<float> posBuf(vc * 3);
            std::vector<float> nrmBuf(vc * 3);
            std::vector<float> uvBuf(vc * 2);
            std::vector<std::uint16_t> jntBuf(vc * 4);
            std::vector<float> wgtBuf(vc * 4);

            float minX = 1e9f, minY = 1e9f, minZ = 1e9f;
            float maxX = -1e9f, maxY = -1e9f, maxZ = -1e9f;

            for (size_t i = 0; i < vc; ++i) {
                const VrmVertex &v = pr.vertices[i];
                posBuf[i * 3 + 0] = v.pos[0];
                posBuf[i * 3 + 1] = v.pos[1];
                posBuf[i * 3 + 2] = v.pos[2];
                minX = std::min(minX, v.pos[0]); maxX = std::max(maxX, v.pos[0]);
                minY = std::min(minY, v.pos[1]); maxY = std::max(maxY, v.pos[1]);
                minZ = std::min(minZ, v.pos[2]); maxZ = std::max(maxZ, v.pos[2]);

                nrmBuf[i * 3 + 0] = v.normal[0];
                nrmBuf[i * 3 + 1] = v.normal[1];
                nrmBuf[i * 3 + 2] = v.normal[2];
                uvBuf[i * 2 + 0] = v.uv[0];
                uvBuf[i * 2 + 1] = v.uv[1];
                for (int k = 0; k < 4; ++k) {
                    jntBuf[i * 4 + k] = v.joints[k];
                    wgtBuf[i * 4 + k] = v.weights[k];
                }
            }

            const int posAcc = gb.addAccessor(
                gb.addBufferView(posBuf.data(), posBuf.size() * sizeof(float), kTargetArrayBuffer),
                kComponentFloat, static_cast<int>(vc), QStringLiteral("VEC3"),
                QJsonArray{minX, minY, minZ}, QJsonArray{maxX, maxY, maxZ});
            const int nrmAcc = gb.addAccessor(
                gb.addBufferView(nrmBuf.data(), nrmBuf.size() * sizeof(float), kTargetArrayBuffer),
                kComponentFloat, static_cast<int>(vc), QStringLiteral("VEC3"));
            const int uvAcc = gb.addAccessor(
                gb.addBufferView(uvBuf.data(), uvBuf.size() * sizeof(float), kTargetArrayBuffer),
                kComponentFloat, static_cast<int>(vc), QStringLiteral("VEC2"));
            const int jntAcc = gb.addAccessor(
                gb.addBufferView(jntBuf.data(), jntBuf.size() * sizeof(std::uint16_t), kTargetArrayBuffer),
                kComponentUnsignedShort, static_cast<int>(vc), QStringLiteral("VEC4"));
            const int wgtAcc = gb.addAccessor(
                gb.addBufferView(wgtBuf.data(), wgtBuf.size() * sizeof(float), kTargetArrayBuffer),
                kComponentFloat, static_cast<int>(vc), QStringLiteral("VEC4"));
            const int idxAcc = gb.addAccessor(
                gb.addBufferView(pr.indices.data(), pr.indices.size() * sizeof(std::uint32_t), kTargetElementArrayBuffer),
                kComponentUnsignedInt, static_cast<int>(pr.indices.size()), QStringLiteral("SCALAR"));

            QJsonObject attrs{
                {QStringLiteral("POSITION"), posAcc},
                {QStringLiteral("NORMAL"), nrmAcc},
                {QStringLiteral("TEXCOORD_0"), uvAcc}
            };
            if (!model.skins.empty()) {
                attrs.insert(QStringLiteral("JOINTS_0"), jntAcc);
                attrs.insert(QStringLiteral("WEIGHTS_0"), wgtAcc);
            }
            QJsonObject primObj{
                {QStringLiteral("attributes"), attrs},
                {QStringLiteral("indices"), idxAcc}
            };
            if (pr.materialIndex >= 0 && pr.materialIndex < materialsArr.size()) {
                primObj.insert(QStringLiteral("material"), pr.materialIndex);
            }

            if (!pr.morphTargets.empty()) {
                QJsonArray targetsArr;
                for (size_t mtIdx = 0; mtIdx < pr.morphTargets.size(); ++mtIdx) {
                    const VrmMorphTarget &mt = pr.morphTargets[mtIdx];
                    std::vector<float> dPos(vc * 3, 0.0f);
                    float dMinX = 0.0f, dMinY = 0.0f, dMinZ = 0.0f;
                    float dMaxX = 0.0f, dMaxY = 0.0f, dMaxZ = 0.0f;
                    const size_t lim = std::min(vc, mt.positionDeltas.size());
                    for (size_t i = 0; i < lim; ++i) {
                        const QVector3D &dp = mt.positionDeltas[i];
                        dPos[i * 3 + 0] = dp.x();
                        dPos[i * 3 + 1] = dp.y();
                        dPos[i * 3 + 2] = dp.z();
                        dMinX = std::min(dMinX, dp.x()); dMaxX = std::max(dMaxX, dp.x());
                        dMinY = std::min(dMinY, dp.y()); dMaxY = std::max(dMaxY, dp.y());
                        dMinZ = std::min(dMinZ, dp.z()); dMaxZ = std::max(dMaxZ, dp.z());
                    }
                    const int dAcc = gb.addAccessor(
                        gb.addBufferView(dPos.data(), dPos.size() * sizeof(float), kTargetArrayBuffer),
                        kComponentFloat, static_cast<int>(vc), QStringLiteral("VEC3"),
                        QJsonArray{dMinX, dMinY, dMinZ}, QJsonArray{dMaxX, dMaxY, dMaxZ});
                    targetsArr.append(QJsonObject{{QStringLiteral("POSITION"), dAcc}});
                    if (!targetNamesRecorded) {
                        meshTargetNames.append(mt.name);
                    }
                }
                targetNamesRecorded = true;
                primObj.insert(QStringLiteral("targets"), targetsArr);
            }

            primsArr.append(primObj);
        }

        QJsonObject meshObj{
            {QStringLiteral("name"), mesh.name},
            {QStringLiteral("primitives"), primsArr}
        };
        if (!meshTargetNames.isEmpty()) {
            meshObj.insert(QStringLiteral("extras"), QJsonObject{{QStringLiteral("targetNames"), meshTargetNames}});
        }
        meshesArr.append(meshObj);
    }

    /* 4. Skins */
    QJsonArray skinsArr;
    for (const VrmSkin &sk : model.skins) {
        QJsonArray jointsArr;
        for (int j : sk.jointNodeIndices) jointsArr.append(j);

        std::vector<float> ibmBuf(sk.jointNodeIndices.size() * 16, 0.0f);
        for (size_t j = 0; j < sk.jointNodeIndices.size(); ++j) {
            const QMatrix4x4 m = (j < sk.inverseBindMatrices.size()) ? sk.inverseBindMatrices[j] : QMatrix4x4();
            std::memcpy(ibmBuf.data() + j * 16, m.constData(), 16 * sizeof(float));
        }
        const int ibmAcc = gb.addAccessor(
            gb.addBufferView(ibmBuf.data(), ibmBuf.size() * sizeof(float)),
            kComponentFloat, static_cast<int>(sk.jointNodeIndices.size()), QStringLiteral("MAT4"));
        QJsonObject skObj{
            {QStringLiteral("name"), sk.name},
            {QStringLiteral("joints"), jointsArr},
            {QStringLiteral("inverseBindMatrices"), ibmAcc}
        };
        if (sk.skeletonRootNode >= 0) {
            skObj.insert(QStringLiteral("skeleton"), sk.skeletonRootNode);
        }
        skinsArr.append(skObj);
    }

    /* 5. Nodes */
    QJsonArray nodesArr;
    QHash<int, int> meshToNodeIdx;
    for (size_t ni = 0; ni < model.nodes.size(); ++ni) {
        const VrmNode &n = model.nodes[ni];
        QJsonObject nObj;
        nObj.insert(QStringLiteral("name"), n.name);
        nObj.insert(QStringLiteral("translation"), QJsonArray{n.restTranslation.x(), n.restTranslation.y(), n.restTranslation.z()});
        nObj.insert(QStringLiteral("rotation"), QJsonArray{n.restRotation.x(), n.restRotation.y(), n.restRotation.z(), n.restRotation.scalar()});
        nObj.insert(QStringLiteral("scale"), QJsonArray{n.restScale.x(), n.restScale.y(), n.restScale.z()});
        if (!n.children.empty()) {
            QJsonArray ch;
            for (int c : n.children) ch.append(c);
            nObj.insert(QStringLiteral("children"), ch);
        }
        if (n.meshIndex >= 0) {
            nObj.insert(QStringLiteral("mesh"), n.meshIndex);
            meshToNodeIdx.insert(n.meshIndex, static_cast<int>(ni));
        }
        if (n.skinIndex >= 0) {
            nObj.insert(QStringLiteral("skin"), n.skinIndex);
        }
        nodesArr.append(nObj);
    }

    /* 6. Scene */
    QJsonArray rootNodesArr;
    for (int r : model.sceneRootNodes) rootNodesArr.append(r);

    /* 7. VRM 1.0 Extension (VRMC_vrm + VRMC_springBone) */
    QJsonObject humanBonesObj;
    for (auto it = model.humanoid.boneNameToNodeIndex.constBegin(); it != model.humanoid.boneNameToNodeIndex.constEnd(); ++it) {
        humanBonesObj.insert(it.key(), QJsonObject{{QStringLiteral("node"), it.value()}});
    }

    QJsonObject exprPresetObj;
    QJsonObject exprCustomObj;
    for (const VrmExpressionPreset &ep : model.expressions) {
        QJsonArray bindsArr;
        for (const VrmMorphBind &b : ep.binds) {
            const int nodeIdx = meshToNodeIdx.value(b.meshIndex, -1);
            if (nodeIdx < 0) continue;
            bindsArr.append(QJsonObject{
                {QStringLiteral("node"), nodeIdx},
                {QStringLiteral("index"), b.targetIndex},
                {QStringLiteral("weight"), static_cast<double>(b.weight)}
            });
        }
        if (bindsArr.isEmpty()) continue;
        const QJsonObject entry{{QStringLiteral("morphTargetBinds"), bindsArr}};
        if (isVrm1StandardPresetName(ep.presetName)) {
            exprPresetObj.insert(ep.presetName, entry);
        } else {
            exprCustomObj.insert(ep.presetName, entry);
        }
    }

    QJsonObject vrmcVrm{
        {QStringLiteral("specVersion"), QStringLiteral("1.0")},
        {QStringLiteral("meta"), QJsonObject{
            {QStringLiteral("name"), model.title.isEmpty() ? QStringLiteral("Crow Studio Character") : model.title},
            {QStringLiteral("authors"), QJsonArray{QStringLiteral("Crow Studio Character Forge")}},
            {QStringLiteral("licenseUrl"), QStringLiteral("https://vrm.dev/licenses/1.0/")}
        }},
        {QStringLiteral("humanoid"), QJsonObject{{QStringLiteral("humanBones"), humanBonesObj}}},
        {QStringLiteral("expressions"), QJsonObject{
            {QStringLiteral("preset"), exprPresetObj},
            {QStringLiteral("custom"), exprCustomObj}
        }}
    };

    QJsonArray collidersArr;
    for (const VrmSpringCollider &col : model.springColliders) {
        QJsonObject shapeObj;
        if (col.isCapsule) {
            shapeObj.insert(QStringLiteral("capsule"), QJsonObject{
                {QStringLiteral("offset"), QJsonArray{col.offset.x(), col.offset.y(), col.offset.z()}},
                {QStringLiteral("tail"), QJsonArray{col.tailOffset.x(), col.tailOffset.y(), col.tailOffset.z()}},
                {QStringLiteral("radius"), static_cast<double>(col.radius)}
            });
        } else {
            shapeObj.insert(QStringLiteral("sphere"), QJsonObject{
                {QStringLiteral("offset"), QJsonArray{col.offset.x(), col.offset.y(), col.offset.z()}},
                {QStringLiteral("radius"), static_cast<double>(col.radius)}
            });
        }
        collidersArr.append(QJsonObject{
            {QStringLiteral("node"), col.nodeIndex},
            {QStringLiteral("shape"), shapeObj}
        });
    }

    QJsonArray colliderGroupsArr;
    for (int ci = 0; ci < collidersArr.size(); ++ci) {
        colliderGroupsArr.append(QJsonObject{{QStringLiteral("colliders"), QJsonArray{ci}}});
    }

    QJsonArray springsArr;
    for (const VrmSpringChain &sc : model.springChains) {
        QJsonArray jointsArr;
        for (int jNode : sc.jointNodeIndices) {
            jointsArr.append(QJsonObject{
                {QStringLiteral("node"), jNode},
                {QStringLiteral("stiffness"), static_cast<double>(sc.stiffness)},
                {QStringLiteral("dragForce"), static_cast<double>(sc.dragForce)},
                {QStringLiteral("gravityPower"), static_cast<double>(sc.gravityPower)},
                {QStringLiteral("gravityDir"), QJsonArray{sc.gravityDir.x(), sc.gravityDir.y(), sc.gravityDir.z()}},
                {QStringLiteral("hitRadius"), static_cast<double>(sc.hitRadius)}
            });
        }
        QJsonArray cgIdxArr;
        for (int cIdx : sc.colliderIndices) {
            if (cIdx >= 0 && cIdx < collidersArr.size()) {
                cgIdxArr.append(cIdx);
            }
        }
        springsArr.append(QJsonObject{
            {QStringLiteral("name"), sc.name},
            {QStringLiteral("joints"), jointsArr},
            {QStringLiteral("colliderGroups"), cgIdxArr}
        });
    }

    QJsonObject vrmcSpringBone{
        {QStringLiteral("specVersion"), QStringLiteral("1.0")},
        {QStringLiteral("colliders"), collidersArr},
        {QStringLiteral("colliderGroups"), colliderGroupsArr},
        {QStringLiteral("springs"), springsArr}
    };

    /* 8. Root glTF 2.0 JSON */
    align4(gb.bin, '\0');
    QJsonObject root{
        {QStringLiteral("asset"), QJsonObject{
            {QStringLiteral("version"), QStringLiteral("2.0")},
            {QStringLiteral("generator"), QStringLiteral("Crow Studio VrmExporter 1.0")}
        }},
        {QStringLiteral("extensionsUsed"), QJsonArray{
            QStringLiteral("VRMC_vrm"),
            QStringLiteral("VRMC_materials_mtoon"),
            QStringLiteral("VRMC_springBone")
        }},
        {QStringLiteral("scene"), 0},
        {QStringLiteral("scenes"), QJsonArray{QJsonObject{{QStringLiteral("nodes"), rootNodesArr}}}},
        {QStringLiteral("nodes"), nodesArr},
        {QStringLiteral("meshes"), meshesArr},
        {QStringLiteral("bufferViews"), gb.bufferViews},
        {QStringLiteral("accessors"), gb.accessors},
        {QStringLiteral("buffers"), QJsonArray{QJsonObject{{QStringLiteral("byteLength"), static_cast<int>(gb.bin.size())}}}},
        {QStringLiteral("extensions"), QJsonObject{
            {QStringLiteral("VRMC_vrm"), vrmcVrm},
            {QStringLiteral("VRMC_springBone"), vrmcSpringBone}
        }}
    };
    if (!skinsArr.isEmpty()) root.insert(QStringLiteral("skins"), skinsArr);
    if (!materialsArr.isEmpty()) root.insert(QStringLiteral("materials"), materialsArr);
    if (!texturesArr.isEmpty()) root.insert(QStringLiteral("textures"), texturesArr);
    if (!imagesArr.isEmpty()) root.insert(QStringLiteral("images"), imagesArr);
    if (!texturesArr.isEmpty()) root.insert(QStringLiteral("samplers"), samplersArr);

    QByteArray jsonBytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    align4(jsonBytes, ' ');

    const std::uint32_t totalLen = static_cast<std::uint32_t>(
        12 + 8 + jsonBytes.size() + 8 + gb.bin.size());

    QByteArray glb;
    glb.reserve(static_cast<qsizetype>(totalLen));
    appendU32LE(glb, kGlbMagic);
    appendU32LE(glb, kGlbVersion);
    appendU32LE(glb, totalLen);

    appendU32LE(glb, static_cast<std::uint32_t>(jsonBytes.size()));
    appendU32LE(glb, kChunkJson);
    glb.append(jsonBytes);

    appendU32LE(glb, static_cast<std::uint32_t>(gb.bin.size()));
    appendU32LE(glb, kChunkBin);
    glb.append(gb.bin);

    return glb;
}

bool VrmExporter::exportVrm1(const VrmModel &model, const QString &filePath, QString *errorOut)
{
    const QByteArray glb = serializeVrm1Glb(model, errorOut);
    if (glb.isEmpty()) {
        return false;
    }
    const QFileInfo fi(filePath);
    if (!fi.dir().exists()) {
        QDir().mkpath(fi.dir().absolutePath());
    }
    QSaveFile f(filePath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open output file: %1").arg(f.errorString());
        return false;
    }
    if (f.write(glb) != glb.size() || !f.commit()) {
        if (errorOut) *errorOut = QStringLiteral("Failed to commit VRM file: %1").arg(f.errorString());
        return false;
    }
    return true;
}

} // namespace Render3D
