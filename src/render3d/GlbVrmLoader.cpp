#include "GlbVrmLoader.h"
#include "FastGltfBridge.h"
#include "MeshSculptKernel.h"
#include "meshoptimizer.h"
#include "AnimeCharacterBuilder.h"
#include "NormalizedBoneRig.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace Render3D
{

namespace
{

template <typename T>
T readLe(const char *ptr)
{
    T val{};
    std::memcpy(&val, ptr, sizeof(T));
    return val;
}

int componentByteSize(int componentType)
{
    switch (componentType) {
    case 5120: // BYTE
    case 5121: // UNSIGNED_BYTE
        return 1;
    case 5122: // SHORT
    case 5123: // UNSIGNED_SHORT
        return 2;
    case 5125: // UNSIGNED_INT
    case 5126: // FLOAT
        return 4;
    default:
        return 0;
    }
}

int accessorComponentCount(const QString &type)
{
    if (type == QLatin1String("SCALAR")) return 1;
    if (type == QLatin1String("VEC2"))   return 2;
    if (type == QLatin1String("VEC3"))   return 3;
    if (type == QLatin1String("VEC4"))   return 4;
    if (type == QLatin1String("MAT4"))   return 16;
    return 0;
}

float decodeComponentAsFloat(const char *src, int componentType, bool normalized)
{
    switch (componentType) {
    case 5126: // FLOAT
        return readLe<float>(src);
    case 5120: { // BYTE
        const std::int8_t v = readLe<std::int8_t>(src);
        return normalized ? std::max(static_cast<float>(v) / 127.0f, -1.0f) : static_cast<float>(v);
    }
    case 5121: { // UNSIGNED_BYTE
        const std::uint8_t v = readLe<std::uint8_t>(src);
        return normalized ? static_cast<float>(v) / 255.0f : static_cast<float>(v);
    }
    case 5122: { // SHORT
        const std::int16_t v = readLe<std::int16_t>(src);
        return normalized ? std::max(static_cast<float>(v) / 32767.0f, -1.0f) : static_cast<float>(v);
    }
    case 5123: { // UNSIGNED_SHORT
        const std::uint16_t v = readLe<std::uint16_t>(src);
        return normalized ? static_cast<float>(v) / 65535.0f : static_cast<float>(v);
    }
    case 5125: { // UNSIGNED_INT
        const std::uint32_t v = readLe<std::uint32_t>(src);
        return static_cast<float>(v);
    }
    default:
        return 0.0f;
    }
}

std::uint32_t decodeComponentAsUInt(const char *src, int componentType)
{
    switch (componentType) {
    case 5121: return readLe<std::uint8_t>(src);
    case 5123: return readLe<std::uint16_t>(src);
    case 5125: return readLe<std::uint32_t>(src);
    case 5126: return static_cast<std::uint32_t>(std::max(0.0f, readLe<float>(src)));
    default:   return 0;
    }
}

struct AccessorView
{
    bool valid = false;
    int count = 0;
    int components = 0;
    int componentType = 0;
    bool normalized = false;
    const char *base = nullptr;
    int stride = 0;

    /* Sparse overrides mapped cleanly into memory on demand if present */
    std::vector<float> denseFloatStorage;
    bool usesDenseStorage = false;

    float getFloat(int index, int comp) const
    {
        if (!valid || index < 0 || index >= count || comp < 0 || comp >= components) {
            return 0.0f;
        }
        if (usesDenseStorage) {
            return denseFloatStorage[static_cast<size_t>(index) * static_cast<size_t>(components) + static_cast<size_t>(comp)];
        }
        const int compSize = componentByteSize(componentType);
        return decodeComponentAsFloat(
            base + static_cast<size_t>(index) * static_cast<size_t>(stride) + static_cast<size_t>(comp) * static_cast<size_t>(compSize),
            componentType,
            normalized);
    }

    std::uint32_t getUInt(int index, int comp) const
    {
        if (!valid || index < 0 || index >= count || comp < 0 || comp >= components) {
            return 0;
        }
        if (usesDenseStorage) {
            const float f = denseFloatStorage[static_cast<size_t>(index) * static_cast<size_t>(components) + static_cast<size_t>(comp)];
            return (f > 0.0f && std::isfinite(f)) ? static_cast<std::uint32_t>(f) : 0u;
        }
        const int compSize = componentByteSize(componentType);
        return decodeComponentAsUInt(
            base + static_cast<size_t>(index) * static_cast<size_t>(stride) + static_cast<size_t>(comp) * static_cast<size_t>(compSize),
            componentType);
    }
};

AccessorView resolveAccessor(
    int accessorIndex,
    const QJsonArray &accessors,
    const QJsonArray &bufferViews,
    const QByteArray &binData)
{
    AccessorView out;
    if (accessorIndex < 0 || accessorIndex >= accessors.size()) {
        return out;
    }
    const QJsonObject acc = accessors[accessorIndex].toObject();
    const int count = acc[QLatin1String("count")].toInt(-1);
    const int compType = acc[QLatin1String("componentType")].toInt(0);
    const int comps = accessorComponentCount(acc[QLatin1String("type")].toString());
    const int compBytes = componentByteSize(compType);
    if (count < 0 || comps == 0 || compBytes == 0) {
        return out;
    }
    out.count = count;
    out.components = comps;
    out.componentType = compType;
    out.normalized = acc[QLatin1String("normalized")].toBool(false);

    const int elemBytes = comps * compBytes;
    const int bvIndex = acc[QLatin1String("bufferView")].toInt(-1);

    if (bvIndex >= 0) {
        if (bvIndex >= bufferViews.size()) {
            return {};
        }
        const QJsonObject bv = bufferViews[bvIndex].toObject();
        const qint64 bvOffset = bv[QLatin1String("byteOffset")].toInteger(0);
        const qint64 bvLength = bv[QLatin1String("byteLength")].toInteger(-1);
        const qint64 accOffset = acc[QLatin1String("byteOffset")].toInteger(0);
        const int stride = bv[QLatin1String("byteStride")].toInt(elemBytes);
        if (bvOffset < 0 || bvLength <= 0 || accOffset < 0 || stride < elemBytes) {
            return {};
        }
        const qint64 start = bvOffset + accOffset;
        const qint64 needed = count == 0 ? 0 : (static_cast<qint64>(count - 1) * stride + elemBytes);
        if (start + needed > bvOffset + bvLength || start + needed > binData.size()) {
            return {};
        }
        out.base = binData.constData() + start;
        out.stride = stride;
        out.valid = true;
    } else if (acc.contains(QLatin1String("sparse"))) {
        out.usesDenseStorage = true;
        out.denseFloatStorage.assign(static_cast<size_t>(count) * static_cast<size_t>(comps), 0.0f);
        out.valid = true;
    } else {
        return {};
    }

    /* Apply glTF sparse accessor overrides if present */
    if (acc.contains(QLatin1String("sparse"))) {
        const QJsonObject sp = acc[QLatin1String("sparse")].toObject();
        const int spCount = sp[QLatin1String("count")].toInt(0);
        if (spCount > 0) {
            if (!out.usesDenseStorage) {
                out.denseFloatStorage.resize(static_cast<size_t>(count) * static_cast<size_t>(comps));
                for (int i = 0; i < count; ++i) {
                    for (int c = 0; c < comps; ++c) {
                        out.denseFloatStorage[static_cast<size_t>(i) * static_cast<size_t>(comps) + static_cast<size_t>(c)] =
                            decodeComponentAsFloat(out.base + static_cast<size_t>(i) * static_cast<size_t>(out.stride) + static_cast<size_t>(c) * static_cast<size_t>(compBytes), compType, out.normalized);
                    }
                }
                out.usesDenseStorage = true;
            }
            const QJsonObject spIdxObj = sp[QLatin1String("indices")].toObject();
            const QJsonObject spValObj = sp[QLatin1String("values")].toObject();
            const int idxBvIdx = spIdxObj[QLatin1String("bufferView")].toInt(-1);
            const int idxCompType = spIdxObj[QLatin1String("componentType")].toInt(0);
            const int idxCompBytes = componentByteSize(idxCompType);
            const int valBvIdx = spValObj[QLatin1String("bufferView")].toInt(-1);
            if (idxBvIdx >= 0 && idxBvIdx < bufferViews.size() && valBvIdx >= 0 && valBvIdx < bufferViews.size() && idxCompBytes > 0) {
                const QJsonObject idxBv = bufferViews[idxBvIdx].toObject();
                const QJsonObject valBv = bufferViews[valBvIdx].toObject();
                const qint64 idxStart = idxBv[QLatin1String("byteOffset")].toInteger(0) + spIdxObj[QLatin1String("byteOffset")].toInteger(0);
                const qint64 valStart = valBv[QLatin1String("byteOffset")].toInteger(0) + spValObj[QLatin1String("byteOffset")].toInteger(0);
                const int valStride = valBv[QLatin1String("byteStride")].toInt(elemBytes);
                if (idxStart >= 0 && valStart >= 0 &&
                    idxStart + static_cast<qint64>(spCount) * idxCompBytes <= binData.size() &&
                    valStart + static_cast<qint64>(spCount - 1) * valStride + elemBytes <= binData.size()) {
                    for (int s = 0; s < spCount; ++s) {
                        const std::uint32_t targetVert = decodeComponentAsUInt(binData.constData() + idxStart + static_cast<size_t>(s) * static_cast<size_t>(idxCompBytes), idxCompType);
                        if (targetVert < static_cast<std::uint32_t>(count)) {
                            for (int c = 0; c < comps; ++c) {
                                out.denseFloatStorage[static_cast<size_t>(targetVert) * static_cast<size_t>(comps) + static_cast<size_t>(c)] =
                                    decodeComponentAsFloat(binData.constData() + valStart + static_cast<size_t>(s) * static_cast<size_t>(valStride) + static_cast<size_t>(c) * static_cast<size_t>(compBytes), compType, out.normalized);
                            }
                        }
                    }
                }
            }
        }
    }
    return out;
}

QImage decodeImageWithWic(const QByteArray &rawBytes)
{
    if (rawBytes.isEmpty()) {
        return {};
    }
    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool didInitCom = (coHr == S_OK || coHr == S_FALSE);

    QImage result;
    {
        Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
        HRESULT hr = CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(factory.GetAddressOf()));

        if (SUCCEEDED(hr) && factory) {
            Microsoft::WRL::ComPtr<IWICStream> stream;
            if (SUCCEEDED(factory->CreateStream(stream.GetAddressOf())) && stream) {
                hr = stream->InitializeFromMemory(
                    reinterpret_cast<WICInProcPointer>(const_cast<char *>(rawBytes.constData())),
                    static_cast<DWORD>(rawBytes.size()));
                if (SUCCEEDED(hr)) {
                    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
                    hr = factory->CreateDecoderFromStream(
                        stream.Get(),
                        nullptr,
                        WICDecodeMetadataCacheOnLoad,
                        decoder.GetAddressOf());
                    if (SUCCEEDED(hr) && decoder) {
                        Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
                        if (SUCCEEDED(decoder->GetFrame(0, frame.GetAddressOf())) && frame) {
                            UINT w = 0, h = 0;
                            if (SUCCEEDED(frame->GetSize(&w, &h)) && w > 0 && h > 0 && w <= 16384 && h <= 16384) {
                                Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
                                if (SUCCEEDED(factory->CreateFormatConverter(converter.GetAddressOf())) && converter) {
                                    hr = converter->Initialize(
                                        frame.Get(),
                                        GUID_WICPixelFormat32bppRGBA,
                                        WICBitmapDitherTypeNone,
                                        nullptr,
                                        0.0,
                                        WICBitmapPaletteTypeCustom);
                                    if (SUCCEEDED(hr)) {
                                        result = QImage(static_cast<int>(w), static_cast<int>(h), QImage::Format_RGBA8888);
                                        if (!result.isNull()) {
                                            hr = converter->CopyPixels(
                                                nullptr,
                                                static_cast<UINT>(result.bytesPerLine()),
                                                static_cast<UINT>(result.bytesPerLine()) * h,
                                                result.bits());
                                            if (FAILED(hr)) {
                                                result = QImage();
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (didInitCom) {
        CoUninitialize();
    }
    return result;
}

QImage decodeEmbeddedImage(const QByteArray &bytes)
{
    QImage img = QImage::fromData(bytes);
    if (img.isNull()) {
        img = decodeImageWithWic(bytes);
    }
    if (img.isNull()) {
        return {};
    }
    if (img.format() != QImage::Format_RGBA8888) {
        img = img.convertToFormat(QImage::Format_RGBA8888);
    }
    /* Cap giant 4K character textures to 1024px max side to stay well within <40MB cast budget. */
    constexpr int kMaxTextureDim = 1024;
    if (img.width() > kMaxTextureDim || img.height() > kMaxTextureDim) {
        img = img.scaled(kMaxTextureDim, kMaxTextureDim, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                 .convertToFormat(QImage::Format_RGBA8888);
    }
    return img;
}

QQuaternion readQuatArray(const QJsonArray &arr)
{
    if (arr.size() < 4) {
        return QQuaternion();
    }
    /* glTF stores quaternion as [x, y, z, w], QQuaternion constructor is (w, x, y, z) */
    const float x = static_cast<float>(arr[0].toDouble(0.0));
    const float y = static_cast<float>(arr[1].toDouble(0.0));
    const float z = static_cast<float>(arr[2].toDouble(0.0));
    const float w = static_cast<float>(arr[3].toDouble(1.0));
    return QQuaternion(w, x, y, z).normalized();
}

QVector3D readVec3Array(const QJsonArray &arr, const QVector3D &fallback)
{
    if (arr.size() < 3) {
        return fallback;
    }
    return QVector3D(
        static_cast<float>(arr[0].toDouble(fallback.x())),
        static_cast<float>(arr[1].toDouble(fallback.y())),
        static_cast<float>(arr[2].toDouble(fallback.z())));
}

void computeModelBounds(VrmModel &model)
{
    std::vector<QMatrix4x4> restWorld;
    QMatrix4x4 identity;
    NormalizedBoneRig::evaluateWorldMatrices(model, identity, {}, restWorld);

    QVector3D bmin(std::numeric_limits<float>::max(),
                   std::numeric_limits<float>::max(),
                   std::numeric_limits<float>::max());
    QVector3D bmax(-std::numeric_limits<float>::max(),
                   -std::numeric_limits<float>::max(),
                   -std::numeric_limits<float>::max());
    bool anyVertex = false;

    for (size_t nodeIdx = 0; nodeIdx < model.nodes.size(); ++nodeIdx) {
        const VrmNode &node = model.nodes[nodeIdx];
        if (node.meshIndex < 0 || static_cast<size_t>(node.meshIndex) >= model.meshes.size()) {
            continue;
        }
        const VrmMesh &mesh = model.meshes[static_cast<size_t>(node.meshIndex)];
        const bool hasSkin = node.skinIndex >= 0 && static_cast<size_t>(node.skinIndex) < model.skins.size();
        std::vector<QMatrix4x4> skinMatrices;
        if (hasSkin) {
            const VrmSkin &skin = model.skins[static_cast<size_t>(node.skinIndex)];
            skinMatrices.resize(skin.jointNodeIndices.size());
            for (size_t j = 0; j < skin.jointNodeIndices.size(); ++j) {
                const int jNode = skin.jointNodeIndices[j];
                QMatrix4x4 worldM;
                if (jNode >= 0 && static_cast<size_t>(jNode) < restWorld.size()) {
                    worldM = restWorld[static_cast<size_t>(jNode)];
                }
                const QMatrix4x4 ibm = j < skin.inverseBindMatrices.size() ? skin.inverseBindMatrices[j] : QMatrix4x4();
                skinMatrices[j] = worldM * ibm;
            }
        }
        const QMatrix4x4 &rigidM = restWorld[nodeIdx];

        for (const VrmPrimitive &prim : mesh.primitives) {
            for (const VrmVertex &v : prim.vertices) {
                const QVector3D p(v.pos[0], v.pos[1], v.pos[2]);
                QVector3D wp;
                if (hasSkin && !skinMatrices.empty()) {
                    wp = QVector3D(0.0f, 0.0f, 0.0f);
                    float wSum = 0.0f;
                    for (int k = 0; k < 4; ++k) {
                        const float w = v.weights[k];
                        const std::uint16_t jIdx = v.joints[k];
                        if (w > 0.0f && static_cast<size_t>(jIdx) < skinMatrices.size()) {
                            wp += skinMatrices[static_cast<size_t>(jIdx)].map(p) * w;
                            wSum += w;
                        }
                    }
                    if (wSum < 1.0e-4f) {
                        wp = rigidM.map(p);
                    }
                } else {
                    wp = rigidM.map(p);
                }
                bmin.setX(std::min(bmin.x(), wp.x()));
                bmin.setY(std::min(bmin.y(), wp.y()));
                bmin.setZ(std::min(bmin.z(), wp.z()));
                bmax.setX(std::max(bmax.x(), wp.x()));
                bmax.setY(std::max(bmax.y(), wp.y()));
                bmax.setZ(std::max(bmax.z(), wp.z()));
                anyVertex = true;
            }
        }
    }

    if (anyVertex) {
        model.boundsMin = bmin;
        model.boundsMax = bmax;
    }
}

void computeFlatNormalsIfMissing(std::vector<VrmVertex> &verts, const std::vector<std::uint32_t> &indices)
{
    std::vector<QVector3D> acc(verts.size(), QVector3D(0.0f, 0.0f, 0.0f));
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const std::uint32_t i0 = indices[i];
        const std::uint32_t i1 = indices[i + 1];
        const std::uint32_t i2 = indices[i + 2];
        if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) {
            continue;
        }
        const QVector3D p0(verts[i0].pos[0], verts[i0].pos[1], verts[i0].pos[2]);
        const QVector3D p1(verts[i1].pos[0], verts[i1].pos[1], verts[i1].pos[2]);
        const QVector3D p2(verts[i2].pos[0], verts[i2].pos[1], verts[i2].pos[2]);
        const QVector3D fn = QVector3D::crossProduct(p1 - p0, p2 - p0);
        acc[i0] += fn;
        acc[i1] += fn;
        acc[i2] += fn;
    }
    for (size_t i = 0; i < verts.size(); ++i) {
        QVector3D n = acc[i].normalized();
        if (n.lengthSquared() < 1.0e-6f) {
            n = QVector3D(0.0f, 1.0f, 0.0f);
        }
        verts[i].normal[0] = n.x();
        verts[i].normal[1] = n.y();
        verts[i].normal[2] = n.z();
    }
}

void appendBoxPrimitive(
    VrmPrimitive &prim,
    const QVector3D &center,
    const QVector3D &halfExtents,
    std::uint16_t jointIndex,
    std::uint32_t materialId)
{
    struct FaceSpec
    {
        QVector3D normal;
        QVector3D corners[4];
    };
    const float hx = halfExtents.x();
    const float hy = halfExtents.y();
    const float hz = halfExtents.z();
    const FaceSpec faces[6] = {
        {QVector3D(0, 0, 1),  {{-hx, -hy, hz}, {hx, -hy, hz}, {hx, hy, hz}, {-hx, hy, hz}}},
        {QVector3D(0, 0, -1), {{hx, -hy, -hz}, {-hx, -hy, -hz}, {-hx, hy, -hz}, {hx, hy, -hz}}},
        {QVector3D(1, 0, 0),  {{hx, -hy, hz}, {hx, -hy, -hz}, {hx, hy, -hz}, {hx, hy, hz}}},
        {QVector3D(-1, 0, 0), {{-hx, -hy, -hz}, {-hx, -hy, hz}, {-hx, hy, hz}, {-hx, hy, -hz}}},
        {QVector3D(0, 1, 0),  {{-hx, hy, hz}, {hx, hy, hz}, {hx, hy, -hz}, {-hx, hy, -hz}}},
        {QVector3D(0, -1, 0), {{-hx, -hy, -hz}, {hx, -hy, -hz}, {hx, -hy, hz}, {-hx, -hy, hz}}},
    };
    const float uvs[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
    for (int f = 0; f < 6; ++f) {
        const std::uint32_t baseIdx = static_cast<std::uint32_t>(prim.vertices.size());
        for (int c = 0; c < 4; ++c) {
            VrmVertex v;
            const QVector3D p = center + faces[f].corners[c];
            v.pos[0] = p.x(); v.pos[1] = p.y(); v.pos[2] = p.z();
            v.normal[0] = faces[f].normal.x(); v.normal[1] = faces[f].normal.y(); v.normal[2] = faces[f].normal.z();
            v.uv[0] = uvs[c][0]; v.uv[1] = uvs[c][1];
            v.joints[0] = jointIndex; v.weights[0] = 1.0f;
            v.materialId = materialId;
            prim.vertices.push_back(v);
        }
        prim.indices.push_back(baseIdx + 0);
        prim.indices.push_back(baseIdx + 1);
        prim.indices.push_back(baseIdx + 2);
        prim.indices.push_back(baseIdx + 0);
        prim.indices.push_back(baseIdx + 2);
        prim.indices.push_back(baseIdx + 3);
    }
}

void appendCapsuleSegment(
    VrmPrimitive &prim,
    const QVector3D &pA,
    const QVector3D &pB,
    float radiusA,
    float radiusB,
    int slices,
    std::uint16_t jointIndex,
    std::uint32_t materialId)
{
    QVector3D axis = pB - pA;
    const float len = axis.length();
    if (len < 1.0e-5f) {
        return;
    }
    axis /= len;
    QVector3D upRef = std::abs(axis.y()) < 0.9f ? QVector3D(0.0f, 1.0f, 0.0f) : QVector3D(1.0f, 0.0f, 0.0f);
    const QVector3D sideA = QVector3D::crossProduct(upRef, axis).normalized();
    const QVector3D sideB = QVector3D::crossProduct(axis, sideA).normalized();

    const std::uint32_t ringStart = static_cast<std::uint32_t>(prim.vertices.size());
    for (int ring = 0; ring < 2; ++ring) {
        const QVector3D center = (ring == 0) ? pA : pB;
        const float r = (ring == 0) ? radiusA : radiusB;
        for (int s = 0; s <= slices; ++s) {
            const float theta = static_cast<float>(s) / static_cast<float>(slices) * 6.28318530718f;
            const QVector3D n = (sideA * std::cos(theta) + sideB * std::sin(theta)).normalized();
            const QVector3D pos = center + n * r;
            VrmVertex v;
            v.pos[0] = pos.x(); v.pos[1] = pos.y(); v.pos[2] = pos.z();
            v.normal[0] = n.x(); v.normal[1] = n.y(); v.normal[2] = n.z();
            v.uv[0] = static_cast<float>(s) / static_cast<float>(slices);
            v.uv[1] = (ring == 0) ? 0.0f : 1.0f;
            v.joints[0] = jointIndex;
            v.weights[0] = 1.0f;
            v.materialId = materialId;
            prim.vertices.push_back(v);
        }
    }

    const int stride = slices + 1;
    for (int s = 0; s < slices; ++s) {
        const std::uint32_t a0 = ringStart + static_cast<std::uint32_t>(s);
        const std::uint32_t a1 = a0 + 1;
        const std::uint32_t b0 = ringStart + static_cast<std::uint32_t>(stride + s);
        const std::uint32_t b1 = b0 + 1;
        prim.indices.push_back(a0);
        prim.indices.push_back(a1);
        prim.indices.push_back(b1);
        prim.indices.push_back(a0);
        prim.indices.push_back(b1);
        prim.indices.push_back(b0);
    }

    /* End caps for solid silhouettes and closed inverted hulls */
    auto addCap = [&](const QVector3D &center, const QVector3D &capNormal, float radius, bool flipWinding) {
        const std::uint32_t centerIdx = static_cast<std::uint32_t>(prim.vertices.size());
        VrmVertex cv;
        cv.pos[0] = center.x(); cv.pos[1] = center.y(); cv.pos[2] = center.z();
        cv.normal[0] = capNormal.x(); cv.normal[1] = capNormal.y(); cv.normal[2] = capNormal.z();
        cv.uv[0] = 0.5f; cv.uv[1] = 0.5f;
        cv.joints[0] = jointIndex; cv.weights[0] = 1.0f;
        cv.materialId = materialId;
        prim.vertices.push_back(cv);

        const std::uint32_t edgeStart = static_cast<std::uint32_t>(prim.vertices.size());
        for (int s = 0; s <= slices; ++s) {
            const float theta = static_cast<float>(s) / static_cast<float>(slices) * 6.28318530718f;
            const QVector3D radial = (sideA * std::cos(theta) + sideB * std::sin(theta)).normalized();
            const QVector3D pos = center + radial * radius;
            VrmVertex v = cv;
            v.pos[0] = pos.x(); v.pos[1] = pos.y(); v.pos[2] = pos.z();
            prim.vertices.push_back(v);
        }
        for (int s = 0; s < slices; ++s) {
            if (flipWinding) {
                prim.indices.push_back(centerIdx);
                prim.indices.push_back(edgeStart + static_cast<std::uint32_t>(s + 1));
                prim.indices.push_back(edgeStart + static_cast<std::uint32_t>(s));
            } else {
                prim.indices.push_back(centerIdx);
                prim.indices.push_back(edgeStart + static_cast<std::uint32_t>(s));
                prim.indices.push_back(edgeStart + static_cast<std::uint32_t>(s + 1));
            }
        }
    };
    addCap(pA, -axis, radiusA, true);
    addCap(pB, axis, radiusB, false);
}

void appendUvSphere(
    VrmPrimitive &prim,
    const QVector3D &center,
    float rx,
    float ry,
    float rz,
    int stacks,
    int slices,
    std::uint16_t jointIndex,
    std::uint32_t materialId)
{
    const std::uint32_t start = static_cast<std::uint32_t>(prim.vertices.size());
    for (int st = 0; st <= stacks; ++st) {
        const float v = static_cast<float>(st) / static_cast<float>(stacks);
        const float phi = v * 3.14159265359f;
        const float sinPhi = std::sin(phi);
        const float cosPhi = std::cos(phi);
        for (int sl = 0; sl <= slices; ++sl) {
            const float u = static_cast<float>(sl) / static_cast<float>(slices);
            const float theta = u * 6.28318530718f;
            const float nx = sinPhi * std::sin(theta);
            const float ny = cosPhi;
            const float nz = sinPhi * std::cos(theta);
            QVector3D n(nx / std::max(rx, 0.01f), ny / std::max(ry, 0.01f), nz / std::max(rz, 0.01f));
            n.normalize();

            VrmVertex vert;
            vert.pos[0] = center.x() + nx * rx;
            vert.pos[1] = center.y() + ny * ry;
            vert.pos[2] = center.z() + nz * rz;
            vert.normal[0] = n.x();
            vert.normal[1] = n.y();
            vert.normal[2] = n.z();
            vert.uv[0] = u;
            vert.uv[1] = v;
            vert.joints[0] = jointIndex;
            vert.weights[0] = 1.0f;
            vert.materialId = materialId;
            prim.vertices.push_back(vert);
        }
    }
    const int stride = slices + 1;
    for (int st = 0; st < stacks; ++st) {
        for (int sl = 0; sl < slices; ++sl) {
            const std::uint32_t a = start + static_cast<std::uint32_t>(st * stride + sl);
            const std::uint32_t b = a + static_cast<std::uint32_t>(stride);
            const std::uint32_t c = b + 1;
            const std::uint32_t d = a + 1;
            if (st != 0) {
                prim.indices.push_back(a);
                prim.indices.push_back(b);
                prim.indices.push_back(d);
            }
            if (st != stacks - 1) {
                prim.indices.push_back(b);
                prim.indices.push_back(c);
                prim.indices.push_back(d);
            }
        }
    }
}

void writeLeU32(QByteArray &out, std::uint32_t v)
{
    out.append(reinterpret_cast<const char *>(&v), sizeof(v));
}

void writeLeF32(QByteArray &out, float v)
{
    out.append(reinterpret_cast<const char *>(&v), sizeof(v));
}

void writeLeU16(QByteArray &out, std::uint16_t v)
{
    out.append(reinterpret_cast<const char *>(&v), sizeof(v));
}

} // namespace

VrmModel GlbVrmLoader::loadFromFile(const QString &filePath)
{
    if (filePath.trimmed().compare(QLatin1String("builtin://mannequin"), Qt::CaseInsensitive) == 0) {
        return createProceduralMannequin();
    }
    if (AnimeCharacterBuilder::isAnimeBuiltinUri(filePath)) {
        return AnimeCharacterBuilder::buildFromUri(filePath);
    }
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        VrmModel err;
        err.errorMessage = QStringLiteral("Failed to open VRM/GLB file: %1").arg(filePath);
        return err;
    }
    const QByteArray data = file.readAll();
    file.close();
    const QFileInfo fi(filePath);
    VrmModel model = loadFromMemory(data, fi.fileName(), fi.absolutePath());
    model.sourcePath = filePath;
    return model;
}

VrmModel GlbVrmLoader::loadFromMemoryFast(const QByteArray &glbBytes, const QString &virtualName, const QString &baseDir)
{
    const FastGltfInspection probe = FastGltfBridge::inspectGlbMemory(glbBytes);
    if (!probe.valid) {
        VrmModel bad;
        bad.sourcePath = virtualName;
        bad.errorMessage = probe.error.isEmpty() ? QStringLiteral("fastgltf validation failed") : probe.error;
        return bad;
    }
    return loadFromMemory(glbBytes, virtualName, baseDir);
}

VrmModel GlbVrmLoader::loadFromMemory(const QByteArray &glbBytes, const QString &virtualName, const QString &baseDir)
{
    VrmModel model;
    model.sourcePath = virtualName;

    if (glbBytes.size() < 20) {
        model.errorMessage = QStringLiteral("File too small to be a valid GLB/VRM binary (%1 bytes).").arg(glbBytes.size());
        return model;
    }

    const char *raw = glbBytes.constData();
    const std::uint32_t magic = readLe<std::uint32_t>(raw + 0);
    const std::uint32_t version = readLe<std::uint32_t>(raw + 4);
    const std::uint32_t declaredLength = readLe<std::uint32_t>(raw + 8);
    if (magic != 0x46546C67u) { // "glTF"
        model.errorMessage = QStringLiteral("Invalid GLB magic header (expected glTF).");
        return model;
    }
    if (version != 2u) {
        model.errorMessage = QStringLiteral("Unsupported GLB version %1 (expected 2).").arg(version);
        return model;
    }
    if (declaredLength < 20u || static_cast<qint64>(declaredLength) > glbBytes.size()) {
        model.errorMessage = QStringLiteral("Corrupt GLB declared length (%1 vs buffer %2).").arg(declaredLength).arg(glbBytes.size());
        return model;
    }

    qint64 offset = 12;
    QByteArray jsonChunk;
    QByteArray binChunk;
    while (offset + 8 <= static_cast<qint64>(declaredLength)) {
        const std::uint32_t chunkLen = readLe<std::uint32_t>(raw + offset);
        const std::uint32_t chunkType = readLe<std::uint32_t>(raw + offset + 4);
        offset += 8;
        if (chunkLen == 0 || offset + static_cast<qint64>(chunkLen) > static_cast<qint64>(declaredLength)) {
            model.errorMessage = QStringLiteral("Corrupt GLB chunk length (%1) exceeds container bounds.").arg(chunkLen);
            return model;
        }
        if (chunkType == 0x4E4F534Au && jsonChunk.isEmpty()) { // JSON
            jsonChunk = QByteArray(raw + offset, static_cast<int>(chunkLen));
        } else if (chunkType == 0x004E4942u && binChunk.isEmpty()) { // BIN
            binChunk = QByteArray(raw + offset, static_cast<int>(chunkLen));
        }
        offset += static_cast<qint64>(chunkLen);
    }

    if (jsonChunk.isEmpty()) {
        model.errorMessage = QStringLiteral("GLB missing JSON chunk.");
        return model;
    }

    QJsonParseError jsonErr{};
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(jsonChunk, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !jsonDoc.isObject()) {
        model.errorMessage = QStringLiteral("Invalid glTF JSON chunk: %1").arg(jsonErr.errorString());
        return model;
    }

    model.contentSha256 = QString::fromLatin1(
        QCryptographicHash::hash(glbBytes, QCryptographicHash::Sha256).toHex());

    const QJsonObject root = jsonDoc.object();
    const QJsonObject extensions = root[QLatin1String("extensions")].toObject();
    const bool hasVrm1 = extensions.contains(QLatin1String("VRMC_vrm"));
    const bool hasVrm0 = extensions.contains(QLatin1String("VRM"));

    if (hasVrm1) {
        model.specVersion = VrmSpecVersion::Vrm1;
        model.normalizeFacingRotateY180 = false; // VRM 1.0 faces +Z
        model.title = extensions[QLatin1String("VRMC_vrm")].toObject()
            [QLatin1String("meta")].toObject()[QLatin1String("name")].toString();
    } else if (hasVrm0) {
        model.specVersion = VrmSpecVersion::Vrm0;
        model.normalizeFacingRotateY180 = true; // VRM 0.0 faces -Z -> rotate 180° around Y into +Z
        model.title = extensions[QLatin1String("VRM")].toObject()
            [QLatin1String("meta")].toObject()[QLatin1String("title")].toString();
    } else {
        model.specVersion = VrmSpecVersion::Gltf2;
        model.normalizeFacingRotateY180 = false;
        model.title = virtualName;
    }
    if (model.title.trimmed().isEmpty()) {
        model.title = virtualName;
    }

    const QJsonArray accessors = root[QLatin1String("accessors")].toArray();
    const QJsonArray bufferViews = root[QLatin1String("bufferViews")].toArray();
    const QJsonArray imagesJson = root[QLatin1String("images")].toArray();
    const QJsonArray texturesJson = root[QLatin1String("textures")].toArray();
    const QJsonArray materialsJson = root[QLatin1String("materials")].toArray();
    const QJsonArray meshesJson = root[QLatin1String("meshes")].toArray();
    const QJsonArray nodesJson = root[QLatin1String("nodes")].toArray();
    const QJsonArray skinsJson = root[QLatin1String("skins")].toArray();
    const QJsonArray scenesJson = root[QLatin1String("scenes")].toArray();

    /* Decode images referenced by textures (bufferView, data: base64 URI, or external relative URI) */
    std::vector<QImage> decodedImages(static_cast<size_t>(imagesJson.size()));
    for (int i = 0; i < imagesJson.size(); ++i) {
        const QJsonObject imgObj = imagesJson[i].toObject();
        const int bvIdx = imgObj[QLatin1String("bufferView")].toInt(-1);
        const QString uri = imgObj[QLatin1String("uri")].toString().trimmed();
        if (bvIdx >= 0 && bvIdx < bufferViews.size()) {
            const QJsonObject bv = bufferViews[bvIdx].toObject();
            const qint64 bvOff = bv[QLatin1String("byteOffset")].toInteger(0);
            const qint64 bvLen = bv[QLatin1String("byteLength")].toInteger(0);
            if (bvOff >= 0 && bvLen > 0 && bvOff + bvLen <= binChunk.size()) {
                const QByteArray slice = binChunk.mid(static_cast<int>(bvOff), static_cast<int>(bvLen));
                decodedImages[static_cast<size_t>(i)] = decodeEmbeddedImage(slice);
                if (decodedImages[static_cast<size_t>(i)].isNull()) {
                    model.loadWarnings.append(QStringLiteral("Image[%1] embedded bufferView %2 failed to decode.").arg(i).arg(bvIdx));
                }
            } else {
                model.loadWarnings.append(QStringLiteral("Image[%1] bufferView %2 out of BIN chunk bounds.").arg(i).arg(bvIdx));
            }
        } else if (!uri.isEmpty()) {
            if (uri.startsWith(QLatin1String("data:"), Qt::CaseInsensitive)) {
                const qsizetype comma = uri.indexOf(QLatin1Char(','));
                if (comma > 0) {
                    const QByteArray rawImg = QByteArray::fromBase64(uri.mid(comma + 1).toLatin1());
                    decodedImages[static_cast<size_t>(i)] = decodeEmbeddedImage(rawImg);
                }
                if (decodedImages[static_cast<size_t>(i)].isNull()) {
                    model.loadWarnings.append(QStringLiteral("Image[%1] data URI failed to decode.").arg(i));
                }
            } else {
                const QString relDecoded = QUrl::fromPercentEncoding(uri.toUtf8());
                if (baseDir.isEmpty() || !QFileInfo(relDecoded).isRelative()) {
                    model.loadWarnings.append(QStringLiteral("Image[%1] blocked external texture URI outside model directory: %2").arg(i).arg(uri));
                    continue;
                }
                const QString canonBase = QFileInfo(baseDir).canonicalFilePath();
                const QString resolvedPath = QDir(baseDir).filePath(relDecoded);
                const QString canonResolved = QFileInfo(resolvedPath).canonicalFilePath();
                const QString basePrefix = canonBase.endsWith(QLatin1Char('/')) ? canonBase : (canonBase + QLatin1Char('/'));
                if (canonBase.isEmpty() || canonResolved.isEmpty() || !canonResolved.startsWith(basePrefix, Qt::CaseInsensitive)) {
                    model.loadWarnings.append(QStringLiteral("Image[%1] external texture URI missing or escaped base directory: %2").arg(i).arg(uri));
                    continue;
                }
                QFile extFile(canonResolved);
                if (!extFile.exists() || !extFile.open(QIODevice::ReadOnly)) {
                    model.loadWarnings.append(QStringLiteral("Image[%1] external texture URI missing or unreadable: %2").arg(i).arg(uri));
                } else {
                    const QByteArray extBytes = extFile.readAll();
                    extFile.close();
                    decodedImages[static_cast<size_t>(i)] = decodeEmbeddedImage(extBytes);
                    if (decodedImages[static_cast<size_t>(i)].isNull()) {
                        model.loadWarnings.append(QStringLiteral("Image[%1] external texture URI failed to decode: %2").arg(i).arg(uri));
                    }
                }
            }
        }
    }

    /* Map glTF textures array -> VrmTexture entries (supporting EXT_texture_webp) */
    model.textures.resize(static_cast<size_t>(texturesJson.size()));
    for (int i = 0; i < texturesJson.size(); ++i) {
        const QJsonObject tObj = texturesJson[i].toObject();
        int srcIdx = tObj[QLatin1String("source")].toInt(-1);
        if (srcIdx < 0) {
            const QJsonObject texExt = tObj[QLatin1String("extensions")].toObject();
            if (texExt.contains(QLatin1String("EXT_texture_webp"))) {
                srcIdx = texExt[QLatin1String("EXT_texture_webp")].toObject()[QLatin1String("source")].toInt(-1);
            }
        }
        model.textures[static_cast<size_t>(i)].name = tObj[QLatin1String("name")].toString();
        if (srcIdx >= 0 && static_cast<size_t>(srcIdx) < decodedImages.size()) {
            model.textures[static_cast<size_t>(i)].imageRgba8 = decodedImages[static_cast<size_t>(srcIdx)];
        }
    }

    /* Parse glTF materials + MToon VRM 0.0 & VRM 1.0 overrides */
    QJsonArray vrm0MatProps;
    if (hasVrm0) {
        vrm0MatProps = extensions[QLatin1String("VRM")].toObject()[QLatin1String("materialProperties")].toArray();
    }
    const int matCount = std::max<int>(1, materialsJson.size());
    model.materials.resize(static_cast<size_t>(matCount));
    for (int i = 0; i < materialsJson.size(); ++i) {
        const QJsonObject mObj = materialsJson[i].toObject();
        VrmMaterial &mat = model.materials[static_cast<size_t>(i)];
        mat.name = mObj[QLatin1String("name")].toString(QStringLiteral("Material %1").arg(i));
        mat.doubleSided = mObj[QLatin1String("doubleSided")].toBool(false);
        mat.alphaCutoff = static_cast<float>(mObj[QLatin1String("alphaCutoff")].toDouble(0.5));

        const QString alphaStr = mObj[QLatin1String("alphaMode")].toString(QLatin1String("OPAQUE")).toUpper();
        if (alphaStr == QLatin1String("MASK")) mat.alphaMode = VrmAlphaMode::Mask;
        else if (alphaStr == QLatin1String("BLEND")) mat.alphaMode = VrmAlphaMode::Blend;
        else mat.alphaMode = VrmAlphaMode::Opaque;

        const QJsonObject pbr = mObj[QLatin1String("pbrMetallicRoughness")].toObject();
        const QJsonArray bc = pbr[QLatin1String("baseColorFactor")].toArray();
        if (bc.size() >= 4) {
            for (int c = 0; c < 4; ++c) mat.baseColor[c] = static_cast<float>(bc[c].toDouble(1.0));
        }
        if (pbr.contains(QLatin1String("baseColorTexture"))) {
            mat.baseColorTextureIndex = pbr[QLatin1String("baseColorTexture")].toObject()[QLatin1String("index")].toInt(-1);
        }
        mat.shadeColor[0] = mat.baseColor[0] * 0.72f;
        mat.shadeColor[1] = mat.baseColor[1] * 0.70f;
        mat.shadeColor[2] = mat.baseColor[2] * 0.76f;
        mat.shadeColor[3] = mat.baseColor[3];

        /* VRM 1.0 MToon extension */
        const QJsonObject matExt = mObj[QLatin1String("extensions")].toObject();
        if (matExt.contains(QLatin1String("VRMC_materials_mtoon"))) {
            mat.isMToon = true;
            const QJsonObject mtoon = matExt[QLatin1String("VRMC_materials_mtoon")].toObject();
            const QJsonArray sc = mtoon[QLatin1String("shadeColorFactor")].toArray();
            if (sc.size() >= 3) {
                mat.shadeColor[0] = static_cast<float>(sc[0].toDouble(0.7));
                mat.shadeColor[1] = static_cast<float>(sc[1].toDouble(0.7));
                mat.shadeColor[2] = static_cast<float>(sc[2].toDouble(0.75));
            }
            const QString outlineMode = mtoon[QLatin1String("outlineWidthMode")].toString();
            if (outlineMode == QLatin1String("none")) {
                mat.outlineWidthFactor = 0.0f;
            } else {
                const float owf = static_cast<float>(mtoon[QLatin1String("outlineWidthFactor")].toDouble(1.0));
                if (owf <= 0.0f) {
                    mat.outlineWidthFactor = 0.0f;
                } else if (owf < 0.05f) {
                    /* VRM 1.0 worldCoordinates outlineWidthFactor is in meters (typical 0.001..0.005) */
                    mat.outlineWidthFactor = std::clamp(owf / 0.002f, 0.25f, 2.0f);
                } else {
                    mat.outlineWidthFactor = std::min(owf, 2.0f);
                }
            }
        }

        /* VRM 0.0 materialProperties (crucial: overrides glTF OPAQUE on Aiko/VRoid eyes & brows!) */
        if (hasVrm0 && i < vrm0MatProps.size()) {
            const QJsonObject mp = vrm0MatProps[i].toObject();
            if (mp[QLatin1String("shader")].toString().contains(QLatin1String("MToon"), Qt::CaseInsensitive)) {
                mat.isMToon = true;
            }
            const QJsonObject fp = mp[QLatin1String("floatProperties")].toObject();
            const QJsonObject vp = mp[QLatin1String("vectorProperties")].toObject();
            const QJsonObject tp = mp[QLatin1String("textureProperties")].toObject();
            const QJsonObject kw = mp[QLatin1String("keywordMap")].toObject();

            if (fp.contains(QLatin1String("_BlendMode"))) {
                const int bm = static_cast<int>(std::lround(fp[QLatin1String("_BlendMode")].toDouble(0.0)));
                if (bm == 1) mat.alphaMode = VrmAlphaMode::Mask;
                else if (bm >= 2) mat.alphaMode = VrmAlphaMode::Blend;
            }
            if (kw.value(QLatin1String("_ALPHATEST_ON")).toBool(false) && mat.alphaMode == VrmAlphaMode::Opaque) {
                mat.alphaMode = VrmAlphaMode::Mask;
            }
            if (kw.value(QLatin1String("_ALPHABLEND_ON")).toBool(false)) {
                mat.alphaMode = VrmAlphaMode::Blend;
            }
            if (fp.contains(QLatin1String("_Cutoff"))) {
                mat.alphaCutoff = static_cast<float>(fp[QLatin1String("_Cutoff")].toDouble(0.5));
            }
            if (mat.baseColorTextureIndex < 0 && tp.contains(QLatin1String("_MainTex"))) {
                mat.baseColorTextureIndex = tp[QLatin1String("_MainTex")].toInt(-1);
            }
            const QJsonArray cArr = vp[QLatin1String("_Color")].toArray();
            if (cArr.size() >= 4) {
                for (int c = 0; c < 4; ++c) mat.baseColor[c] = static_cast<float>(cArr[c].toDouble(1.0));
            }
            const QJsonArray sArr = vp[QLatin1String("_ShadeColor")].toArray();
            if (sArr.size() >= 3) {
                for (int c = 0; c < 3; ++c) mat.shadeColor[c] = static_cast<float>(sArr[c].toDouble(0.7));
            }
            if (kw.value(QLatin1String("MTOON_OUTLINE_NONE")).toBool(false)) {
                mat.outlineWidthFactor = 0.0f;
            } else if (fp.contains(QLatin1String("_OutlineWidth"))) {
                const float ow = static_cast<float>(fp[QLatin1String("_OutlineWidth")].toDouble(0.5));
                mat.outlineWidthFactor = (ow <= 0.001f) ? 0.0f : std::clamp(ow, 0.25f, 1.5f);
            }
        }

        const QString lowerName = mat.name.toLower();
        const bool isEyeOrDetail = lowerName.contains(QLatin1String("eyeline"))
            || lowerName.contains(QLatin1String("eyelash"))
            || lowerName.contains(QLatin1String("brow"))
            || lowerName.contains(QLatin1String("highlight"))
            || lowerName.contains(QLatin1String("eyeextra"))
            || lowerName.contains(QLatin1String("eyeiris"))
            || lowerName.contains(QLatin1String("eyewhite"))
            || lowerName.contains(QLatin1String("facemouth"))
            || lowerName.contains(QLatin1String("_eye"));

        const bool isNonFaceWord = lowerName.contains(QLatin1String("surface"))
            || lowerName.contains(QLatin1String("interface"))
            || lowerName.contains(QLatin1String("headband"))
            || lowerName.contains(QLatin1String("headphones"))
            || lowerName.contains(QLatin1String("arrowhead"));
        const bool isFaceLike = !isNonFaceWord && (lowerName.contains(QLatin1String("face")) || lowerName.contains(QLatin1String("head")));

        mat.isFaceMaterial = isEyeOrDetail || isFaceLike;

        if (isEyeOrDetail) {
            mat.role = VrmMaterialRole::EyeFeature;
        } else if (isFaceLike) {
            mat.role = VrmMaterialRole::FaceSkin;
        } else if (lowerName.contains(QLatin1String("hair"))) {
            mat.role = VrmMaterialRole::Hair;
        } else {
            mat.role = VrmMaterialRole::BodyCloth;
        }

        mat.suppressOutline = (mat.outlineWidthFactor <= 0.001f)
            || (mat.alphaMode == VrmAlphaMode::Blend)
            || isEyeOrDetail;
    }

    /* Parse meshes & primitives (with attributes + morph targets) */
    model.meshes.resize(static_cast<size_t>(meshesJson.size()));
    for (int mIdx = 0; mIdx < meshesJson.size(); ++mIdx) {
        const QJsonObject meshObj = meshesJson[mIdx].toObject();
        VrmMesh &mesh = model.meshes[static_cast<size_t>(mIdx)];
        mesh.name = meshObj[QLatin1String("name")].toString();
        const QJsonArray primsJson = meshObj[QLatin1String("primitives")].toArray();
        const QJsonArray targetNamesJson = meshObj[QLatin1String("extras")].toObject()[QLatin1String("targetNames")].toArray();

        for (const QJsonValue &pv : primsJson) {
            const QJsonObject primObj = pv.toObject();
            const int mode = primObj[QLatin1String("mode")].toInt(4);
            if (mode != 4) { // TRIANGLES only
                continue;
            }
            const QJsonObject attrs = primObj[QLatin1String("attributes")].toObject();
            const AccessorView posView = resolveAccessor(attrs[QLatin1String("POSITION")].toInt(-1), accessors, bufferViews, binChunk);
            if (!posView.valid || posView.count == 0) {
                continue;
            }
            const AccessorView nrmView = resolveAccessor(attrs[QLatin1String("NORMAL")].toInt(-1), accessors, bufferViews, binChunk);
            const AccessorView uvView = resolveAccessor(attrs[QLatin1String("TEXCOORD_0")].toInt(-1), accessors, bufferViews, binChunk);
            const AccessorView jntView = resolveAccessor(attrs[QLatin1String("JOINTS_0")].toInt(-1), accessors, bufferViews, binChunk);
            const AccessorView wgtView = resolveAccessor(attrs[QLatin1String("WEIGHTS_0")].toInt(-1), accessors, bufferViews, binChunk);

            VrmPrimitive prim;
            prim.materialIndex = std::clamp(primObj[QLatin1String("material")].toInt(0), 0, static_cast<int>(model.materials.size()) - 1);
            prim.vertices.resize(static_cast<size_t>(posView.count));
            for (int vIdx = 0; vIdx < posView.count; ++vIdx) {
                VrmVertex &v = prim.vertices[static_cast<size_t>(vIdx)];
                v.pos[0] = posView.getFloat(vIdx, 0);
                v.pos[1] = posView.getFloat(vIdx, 1);
                v.pos[2] = posView.getFloat(vIdx, 2);
                if (nrmView.valid && vIdx < nrmView.count) {
                    v.normal[0] = nrmView.getFloat(vIdx, 0);
                    v.normal[1] = nrmView.getFloat(vIdx, 1);
                    v.normal[2] = nrmView.getFloat(vIdx, 2);
                }
                if (uvView.valid && vIdx < uvView.count) {
                    v.uv[0] = uvView.getFloat(vIdx, 0);
                    v.uv[1] = uvView.getFloat(vIdx, 1);
                }
                if (jntView.valid && vIdx < jntView.count) {
                    for (int k = 0; k < 4; ++k) {
                        const std::uint32_t j = jntView.getUInt(vIdx, k);
                        v.joints[k] = static_cast<std::uint16_t>(std::min<std::uint32_t>(j, 1023u));
                    }
                }
                if (wgtView.valid && vIdx < wgtView.count) {
                    float sum = 0.0f;
                    for (int k = 0; k < 4; ++k) {
                        v.weights[k] = std::max(0.0f, wgtView.getFloat(vIdx, k));
                        sum += v.weights[k];
                    }
                    if (sum > 1.0e-5f) {
                        const float inv = 1.0f / sum;
                        for (int k = 0; k < 4; ++k) v.weights[k] *= inv;
                    } else {
                        v.weights[0] = 1.0f; v.weights[1] = 0.0f; v.weights[2] = 0.0f; v.weights[3] = 0.0f;
                    }
                }
                v.materialId = static_cast<std::uint32_t>(prim.materialIndex);
            }

            if (primObj.contains(QLatin1String("indices"))) {
                const AccessorView idxView = resolveAccessor(primObj[QLatin1String("indices")].toInt(-1), accessors, bufferViews, binChunk);
                if (idxView.valid) {
                    prim.indices.resize(static_cast<size_t>(idxView.count));
                    for (int i = 0; i < idxView.count; ++i) {
                        const std::uint32_t ind = idxView.getUInt(i, 0);
                        prim.indices[static_cast<size_t>(i)] = ind < static_cast<std::uint32_t>(posView.count) ? ind : 0u;
                    }
                }
            }
            if (prim.indices.empty()) {
                prim.indices.resize(static_cast<size_t>(posView.count));
                for (int i = 0; i < posView.count; ++i) {
                    prim.indices[static_cast<size_t>(i)] = static_cast<std::uint32_t>(i);
                }
            }
            if (!nrmView.valid) {
                computeFlatNormalsIfMissing(prim.vertices, prim.indices);
            }

            /* Morph targets (POSITION deltas for VRM facial expressions) */
            const QJsonArray targetsJson = primObj[QLatin1String("targets")].toArray();
            for (int tIdx = 0; tIdx < targetsJson.size(); ++tIdx) {
                const QJsonObject tObj = targetsJson[tIdx].toObject();
                const AccessorView dPos = resolveAccessor(tObj[QLatin1String("POSITION")].toInt(-1), accessors, bufferViews, binChunk);
                VrmMorphTarget mt;
                if (tIdx < targetNamesJson.size()) {
                    mt.name = targetNamesJson[tIdx].toString();
                }
                if (dPos.valid && dPos.count == posView.count) {
                    mt.positionDeltas.resize(static_cast<size_t>(posView.count));
                    for (int vIdx = 0; vIdx < posView.count; ++vIdx) {
                        mt.positionDeltas[static_cast<size_t>(vIdx)] = QVector3D(
                            dPos.getFloat(vIdx, 0),
                            dPos.getFloat(vIdx, 1),
                            dPos.getFloat(vIdx, 2));
                    }
                }
                prim.morphTargets.push_back(std::move(mt));
            }
            if (prim.indices.size() >= 3 && !prim.vertices.empty()) {
                meshopt_optimizeVertexCache(prim.indices.data(), prim.indices.data(), prim.indices.size(), prim.vertices.size());
                MeshSculptKernel::computeSmoothOutlineNormals(prim);
            }
            mesh.primitives.push_back(std::move(prim));
        }
    }

    /* Parse nodes & parent hierarchy */
    model.nodes.resize(static_cast<size_t>(nodesJson.size()));
    for (int i = 0; i < nodesJson.size(); ++i) {
        const QJsonObject nObj = nodesJson[i].toObject();
        VrmNode &node = model.nodes[static_cast<size_t>(i)];
        node.name = nObj[QLatin1String("name")].toString();
        node.meshIndex = nObj[QLatin1String("mesh")].toInt(-1);
        node.skinIndex = nObj[QLatin1String("skin")].toInt(-1);
        const QJsonArray matArr = nObj[QLatin1String("matrix")].toArray();
        if (matArr.size() == 16) {
            float colM[16];
            for (int mi = 0; mi < 16; ++mi) colM[mi] = static_cast<float>(matArr[mi].toDouble(0.0));
            const QVector3D tx(colM[12], colM[13], colM[14]);
            const QVector3D cx(colM[0], colM[1], colM[2]);
            const QVector3D cy(colM[4], colM[5], colM[6]);
            const QVector3D cz(colM[8], colM[9], colM[10]);
            const float sx = std::max(cx.length(), 1e-6f);
            const float sy = std::max(cy.length(), 1e-6f);
            const float sz = std::max(cz.length(), 1e-6f);
            float r3[9] = {
                cx.x() / sx, cy.x() / sy, cz.x() / sz,
                cx.y() / sx, cy.y() / sy, cz.y() / sz,
                cx.z() / sx, cy.z() / sy, cz.z() / sz
            };
            node.restTranslation = tx;
            node.restScale = QVector3D(sx, sy, sz);
            node.restRotation = QQuaternion::fromRotationMatrix(QMatrix3x3(r3)).normalized();
        } else {
            node.restTranslation = readVec3Array(nObj[QLatin1String("translation")].toArray(), QVector3D(0.0f, 0.0f, 0.0f));
            node.restRotation = readQuatArray(nObj[QLatin1String("rotation")].toArray());
            node.restScale = readVec3Array(nObj[QLatin1String("scale")].toArray(), QVector3D(1.0f, 1.0f, 1.0f));
        }
        const QJsonArray ch = nObj[QLatin1String("children")].toArray();
        for (const QJsonValue &cv : ch) {
            const int childIdx = cv.toInt(-1);
            if (childIdx >= 0 && childIdx < nodesJson.size()) {
                node.children.push_back(childIdx);
            }
        }
    }
    for (int pIdx = 0; pIdx < static_cast<int>(model.nodes.size()); ++pIdx) {
        for (int cIdx : model.nodes[static_cast<size_t>(pIdx)].children) {
            model.nodes[static_cast<size_t>(cIdx)].parentIndex = pIdx;
        }
    }

    /* Scene root nodes */
    const int sceneIdx = root[QLatin1String("scene")].toInt(0);
    if (sceneIdx >= 0 && sceneIdx < scenesJson.size()) {
        const QJsonArray rn = scenesJson[sceneIdx].toObject()[QLatin1String("nodes")].toArray();
        for (const QJsonValue &rv : rn) {
            const int rIdx = rv.toInt(-1);
            if (rIdx >= 0 && rIdx < static_cast<int>(model.nodes.size())) {
                model.sceneRootNodes.push_back(rIdx);
            }
        }
    } else {
        for (int i = 0; i < static_cast<int>(model.nodes.size()); ++i) {
            if (model.nodes[static_cast<size_t>(i)].parentIndex < 0) {
                model.sceneRootNodes.push_back(i);
            }
        }
    }

    /* Parse skins (up to 256+ joints) & inverseBindMatrices */
    model.skins.resize(static_cast<size_t>(skinsJson.size()));
    for (int sIdx = 0; sIdx < skinsJson.size(); ++sIdx) {
        const QJsonObject sObj = skinsJson[sIdx].toObject();
        VrmSkin &skin = model.skins[static_cast<size_t>(sIdx)];
        skin.name = sObj[QLatin1String("name")].toString();
        skin.skeletonRootNode = sObj[QLatin1String("skeleton")].toInt(-1);
        const QJsonArray jointsArr = sObj[QLatin1String("joints")].toArray();
        for (const QJsonValue &jv : jointsArr) {
            skin.jointNodeIndices.push_back(jv.toInt(-1));
        }
        const AccessorView ibmView = resolveAccessor(sObj[QLatin1String("inverseBindMatrices")].toInt(-1), accessors, bufferViews, binChunk);
        skin.inverseBindMatrices.resize(skin.jointNodeIndices.size());
        if (ibmView.valid) {
            const size_t lim = std::min(skin.jointNodeIndices.size(), static_cast<size_t>(ibmView.count));
            for (size_t j = 0; j < lim; ++j) {
                float col[16]{};
                for (int k = 0; k < 16; ++k) {
                    col[k] = ibmView.getFloat(static_cast<int>(j), k);
                }
                /* glTF stores 4x4 matrices column-major: m(row, col) = col[col * 4 + row] */
                QMatrix4x4 m;
                float *dst = m.data();
                std::memcpy(dst, col, sizeof(col));
                skin.inverseBindMatrices[j] = m;
            }
        }
    }

    /* Parse VRM 0.0 / 1.0 humanoid bones */
    if (hasVrm1) {
        const QJsonObject hbObj = extensions[QLatin1String("VRMC_vrm")].toObject()
            [QLatin1String("humanoid")].toObject()[QLatin1String("humanBones")].toObject();
        for (auto it = hbObj.constBegin(); it != hbObj.constEnd(); ++it) {
            const int nodeIdx = it.value().toObject()[QLatin1String("node")].toInt(-1);
            if (nodeIdx >= 0 && nodeIdx < static_cast<int>(model.nodes.size())) {
                model.humanoid.boneNameToNodeIndex.insert(NormalizedBoneRig::canonicalBoneName(it.key()), nodeIdx);
            }
        }
        const QJsonObject exprRootObj = extensions[QLatin1String("VRMC_vrm")].toObject()
            [QLatin1String("expressions")].toObject();
        auto parseVrm1ExprMap = [&](const QJsonObject &mapObj) {
            for (auto it = mapObj.constBegin(); it != mapObj.constEnd(); ++it) {
                VrmExpressionPreset ep;
                ep.presetName = it.key();
                const QJsonArray binds = it.value().toObject()[QLatin1String("morphTargetBinds")].toArray();
                for (const QJsonValue &bv : binds) {
                    const QJsonObject bObj = bv.toObject();
                    const int nodeIdx = bObj[QLatin1String("node")].toInt(-1);
                    const int idx = bObj[QLatin1String("index")].toInt(-1);
                    const float w = static_cast<float>(bObj[QLatin1String("weight")].toDouble(1.0));
                    if (nodeIdx >= 0 && nodeIdx < static_cast<int>(model.nodes.size()) && idx >= 0) {
                        const int mIdx = model.nodes[static_cast<size_t>(nodeIdx)].meshIndex;
                        if (mIdx >= 0) {
                            ep.binds.append({mIdx, idx, w});
                        }
                    }
                }
                if (!ep.binds.isEmpty()) {
                    model.expressions.append(ep);
                }
            }
        };
        parseVrm1ExprMap(exprRootObj[QLatin1String("preset")].toObject());
        parseVrm1ExprMap(exprRootObj[QLatin1String("custom")].toObject());
    } else if (hasVrm0) {
        const QJsonArray hbArr = extensions[QLatin1String("VRM")].toObject()
            [QLatin1String("humanoid")].toObject()[QLatin1String("humanBones")].toArray();
        for (const QJsonValue &hv : hbArr) {
            const QJsonObject hObj = hv.toObject();
            const QString bone = NormalizedBoneRig::canonicalBoneName(hObj[QLatin1String("bone")].toString());
            const int nodeIdx = hObj[QLatin1String("node")].toInt(-1);
            if (!bone.isEmpty() && nodeIdx >= 0 && nodeIdx < static_cast<int>(model.nodes.size())) {
                model.humanoid.boneNameToNodeIndex.insert(bone, nodeIdx);
            }
        }
        const QJsonArray bsGroups = extensions[QLatin1String("VRM")].toObject()
            [QLatin1String("blendShapeMaster")].toObject()[QLatin1String("blendShapeGroups")].toArray();
        for (const QJsonValue &gv : bsGroups) {
            const QJsonObject gObj = gv.toObject();
            VrmExpressionPreset ep;
            const QString preset = gObj[QLatin1String("presetName")].toString();
            const QString name = gObj[QLatin1String("name")].toString();
            ep.presetName = (!preset.isEmpty() && preset.toLower() != QLatin1String("unknown")) ? preset : name;
            const QJsonArray binds = gObj[QLatin1String("binds")].toArray();
            for (const QJsonValue &bv : binds) {
                const QJsonObject bObj = bv.toObject();
                const int mIdx = bObj[QLatin1String("mesh")].toInt(-1);
                const int idx = bObj[QLatin1String("index")].toInt(-1);
                const float w = static_cast<float>(bObj[QLatin1String("weight")].toDouble(100.0)) / 100.0f;
                if (mIdx >= 0 && idx >= 0) {
                    ep.binds.append({mIdx, idx, std::clamp(w, 0.0f, 1.0f)});
                }
            }
            if (!ep.binds.isEmpty()) {
                model.expressions.append(ep);
            }
        }
    }

    /* Parse VRM 1.0 VRMC_springBone or VRM 0.0 secondaryAnimation chains & colliders */
    const int nNodes = static_cast<int>(model.nodes.size());
    if (extensions.contains(QLatin1String("VRMC_springBone"))) {
        const QJsonObject sbObj = extensions[QLatin1String("VRMC_springBone")].toObject();
        const QJsonArray colArr = sbObj[QLatin1String("colliders")].toArray();
        for (const QJsonValue &cv : colArr) {
            const QJsonObject co = cv.toObject();
            VrmSpringCollider col;
            col.nodeIndex = co[QLatin1String("node")].toInt(-1);
            const QJsonObject shapeObj = co[QLatin1String("shape")].toObject();
            if (shapeObj.contains(QLatin1String("sphere"))) {
                const QJsonObject sph = shapeObj[QLatin1String("sphere")].toObject();
                col.offset = readVec3Array(sph[QLatin1String("offset")].toArray(), QVector3D(0.0f, 0.0f, 0.0f));
                col.radius = static_cast<float>(sph[QLatin1String("radius")].toDouble(0.08));
                col.isCapsule = false;
            } else {
                const QJsonObject cap = shapeObj[QLatin1String("capsule")].toObject();
                col.offset = readVec3Array(cap[QLatin1String("offset")].toArray(), QVector3D(0.0f, 0.0f, 0.0f));
                col.tailOffset = readVec3Array(cap[QLatin1String("tail")].toArray(), QVector3D(0.0f, 0.0f, 0.0f));
                col.radius = static_cast<float>(cap[QLatin1String("radius")].toDouble(0.08));
                col.isCapsule = true;
            }
            model.springColliders.push_back(col);
        }
        const QJsonArray cgArr = sbObj[QLatin1String("colliderGroups")].toArray();
        const QJsonArray springsArr = sbObj[QLatin1String("springs")].toArray();
        for (const QJsonValue &sv : springsArr) {
            const QJsonObject so = sv.toObject();
            VrmSpringChain chain;
            chain.name = so[QLatin1String("name")].toString();
            const QJsonArray joints = so[QLatin1String("joints")].toArray();
            float avgStiff = 0.0f, avgDrag = 0.0f, avgGrav = 0.0f, avgRad = 0.0f;
            QVector3D gravDir(0.0f, -1.0f, 0.0f);
            for (const QJsonValue &jv : joints) {
                const QJsonObject jo = jv.toObject();
                const int nodeIdx = jo[QLatin1String("node")].toInt(-1);
                if (nodeIdx >= 0 && nodeIdx < nNodes) {
                    chain.jointNodeIndices.push_back(nodeIdx);
                    avgStiff += static_cast<float>(jo[QLatin1String("stiffness")].toDouble(1.0));
                    avgDrag += static_cast<float>(jo[QLatin1String("dragForce")].toDouble(0.45));
                    avgGrav += static_cast<float>(jo[QLatin1String("gravityPower")].toDouble(0.25));
                    avgRad += static_cast<float>(jo[QLatin1String("hitRadius")].toDouble(0.025));
                    if (jo.contains(QLatin1String("gravityDir"))) {
                        gravDir = readVec3Array(jo[QLatin1String("gravityDir")].toArray(), gravDir);
                    }
                }
            }
            if (!chain.jointNodeIndices.empty()) {
                const float cnt = static_cast<float>(chain.jointNodeIndices.size());
                chain.stiffness = avgStiff / cnt;
                chain.dragForce = avgDrag / cnt;
                chain.gravityPower = avgGrav / cnt;
                chain.hitRadius = avgRad / cnt;
                chain.gravityDir = gravDir;
                const QJsonArray cgIdxArr = so[QLatin1String("colliderGroups")].toArray();
                for (const QJsonValue &cgv : cgIdxArr) {
                    const int cgIdx = cgv.toInt(-1);
                    if (cgIdx >= 0 && cgIdx < cgArr.size()) {
                        const QJsonArray cids = cgArr[cgIdx].toObject()[QLatin1String("colliders")].toArray();
                        for (const QJsonValue &cidv : cids) {
                            const int cid = cidv.toInt(-1);
                            if (cid >= 0 && cid < static_cast<int>(model.springColliders.size())) {
                                chain.colliderIndices.push_back(cid);
                            }
                        }
                    }
                }
                model.springChains.push_back(std::move(chain));
            }
        }
    } else if (hasVrm0) {
        const QJsonObject secObj = extensions[QLatin1String("VRM")].toObject()[QLatin1String("secondaryAnimation")].toObject();
        const QJsonArray cgArr = secObj[QLatin1String("colliderGroups")].toArray();
        QList<std::vector<int>> cgToColliderIndices;
        for (const QJsonValue &cgv : cgArr) {
            const QJsonObject cgo = cgv.toObject();
            const int nodeIdx = cgo[QLatin1String("node")].toInt(-1);
            std::vector<int> indices;
            const QJsonArray cols = cgo[QLatin1String("colliders")].toArray();
            for (const QJsonValue &cv : cols) {
                const QJsonObject co = cv.toObject();
                const QJsonObject off = co[QLatin1String("offset")].toObject();
                VrmSpringCollider col;
                col.nodeIndex = nodeIdx;
                col.offset = QVector3D(
                    static_cast<float>(off[QLatin1String("x")].toDouble(0.0)),
                    static_cast<float>(off[QLatin1String("y")].toDouble(0.0)),
                    static_cast<float>(off[QLatin1String("z")].toDouble(0.0)));
                col.radius = static_cast<float>(co[QLatin1String("radius")].toDouble(0.08));
                if (co[QLatin1String("shapeType")].toString().compare(QLatin1String("capsule"), Qt::CaseInsensitive) == 0) {
                    const QJsonObject tl = co[QLatin1String("tail")].toObject();
                    col.tailOffset = QVector3D(
                        static_cast<float>(tl[QLatin1String("x")].toDouble(0.0)),
                        static_cast<float>(tl[QLatin1String("y")].toDouble(0.0)),
                        static_cast<float>(tl[QLatin1String("z")].toDouble(0.0)));
                    col.isCapsule = true;
                }
                indices.push_back(static_cast<int>(model.springColliders.size()));
                model.springColliders.push_back(col);
            }
            cgToColliderIndices.append(indices);
        }

        const QJsonArray bgArr = secObj[QLatin1String("boneGroups")].toArray();
        for (const QJsonValue &bgv : bgArr) {
            const QJsonObject bgo = bgv.toObject();
            const float stiff = static_cast<float>(bgo[QLatin1String("stiffiness")].toDouble(bgo[QLatin1String("stiffness")].toDouble(1.0)));
            const float drag = static_cast<float>(bgo[QLatin1String("dragForce")].toDouble(0.4));
            const float gPow = static_cast<float>(bgo[QLatin1String("gravityPower")].toDouble(0.25));
            const float hitR = static_cast<float>(bgo[QLatin1String("hitRadius")].toDouble(0.025));
            const QJsonObject gDirObj = bgo[QLatin1String("gravityDir")].toObject();
            const QVector3D gDir(
                static_cast<float>(gDirObj[QLatin1String("x")].toDouble(0.0)),
                static_cast<float>(gDirObj[QLatin1String("y")].toDouble(-1.0)),
                static_cast<float>(gDirObj[QLatin1String("z")].toDouble(0.0)));

            std::vector<int> groupCols;
            for (const QJsonValue &cgIdv : bgo[QLatin1String("colliderGroups")].toArray()) {
                const int cgIdx = cgIdv.toInt(-1);
                if (cgIdx >= 0 && cgIdx < cgToColliderIndices.size()) {
                    const auto &list = cgToColliderIndices[cgIdx];
                    groupCols.insert(groupCols.end(), list.begin(), list.end());
                }
            }

            for (const QJsonValue &rv : bgo[QLatin1String("bones")].toArray()) {
                const int rootNode = rv.toInt(-1);
                if (rootNode < 0 || rootNode >= nNodes) {
                    continue;
                }
                VrmSpringChain chain;
                chain.name = bgo[QLatin1String("comment")].toString(model.nodes[static_cast<size_t>(rootNode)].name);
                chain.stiffness = stiff;
                chain.dragForce = drag;
                chain.gravityPower = gPow;
                chain.gravityDir = gDir;
                chain.hitRadius = hitR;
                chain.colliderIndices = groupCols;
                int cur = rootNode;
                for (int depth = 0; depth < 16 && cur >= 0 && cur < nNodes; ++depth) {
                    chain.jointNodeIndices.push_back(cur);
                    if (model.nodes[static_cast<size_t>(cur)].children.empty()) {
                        break;
                    }
                    cur = model.nodes[static_cast<size_t>(cur)].children[0];
                }
                if (chain.jointNodeIndices.size() >= 2) {
                    model.springChains.push_back(std::move(chain));
                }
            }
        }
    }

    /* Fallback secondary motion chain detection for unannotated hair/skirt/ribbon chains */
    if (model.springChains.empty()) {
        auto isSecondaryName = [](const QString &name) -> bool {
            const QString lo = name.toLower();
            return lo.contains(QLatin1String("hair")) || lo.contains(QLatin1String("skirt"))
                || lo.contains(QLatin1String("ribbon")) || lo.contains(QLatin1String("cape"))
                || lo.contains(QLatin1String("scarf")) || lo.contains(QLatin1String("tail"));
        };
        std::vector<bool> used(static_cast<size_t>(nNodes), false);
        for (int i = 0; i < nNodes; ++i) {
            if (used[static_cast<size_t>(i)] || !isSecondaryName(model.nodes[static_cast<size_t>(i)].name)) {
                continue;
            }
            const int pIdx = model.nodes[static_cast<size_t>(i)].parentIndex;
            if (pIdx >= 0 && isSecondaryName(model.nodes[static_cast<size_t>(pIdx)].name)) {
                continue;
            }
            VrmSpringChain chain;
            chain.name = model.nodes[static_cast<size_t>(i)].name;
            int cur = i;
            for (int depth = 0; depth < 12 && cur >= 0 && cur < nNodes; ++depth) {
                used[static_cast<size_t>(cur)] = true;
                chain.jointNodeIndices.push_back(cur);
                if (model.nodes[static_cast<size_t>(cur)].children.empty()) {
                    break;
                }
                cur = model.nodes[static_cast<size_t>(cur)].children[0];
            }
            if (chain.jointNodeIndices.size() >= 2) {
                model.springChains.push_back(std::move(chain));
            }
        }
    }

    /* Proxy-Sphere Face Normal Smoothing: eliminate jagged polygonal cheek/nose shadow artifacts */
    for (VrmMesh &mesh : model.meshes) {
        QVector3D faceSum(0.0f, 0.0f, 0.0f);
        size_t faceCount = 0;
        for (const VrmPrimitive &prim : mesh.primitives) {
            if (prim.materialIndex >= 0 && static_cast<size_t>(prim.materialIndex) < model.materials.size()
                && model.materials[static_cast<size_t>(prim.materialIndex)].role == VrmMaterialRole::FaceSkin) {
                for (const VrmVertex &v : prim.vertices) {
                    faceSum += QVector3D(v.pos[0], v.pos[1], v.pos[2]);
                    ++faceCount;
                }
            }
        }
        if (faceCount >= 12) {
            const float backZ = (model.specVersion == VrmSpecVersion::Vrm0) ? 0.055f : -0.055f;
            const QVector3D sphereCenter = (faceSum / static_cast<float>(faceCount)) + QVector3D(0.0f, 0.01f, backZ);
            for (VrmPrimitive &prim : mesh.primitives) {
                if (prim.materialIndex >= 0 && static_cast<size_t>(prim.materialIndex) < model.materials.size()
                    && model.materials[static_cast<size_t>(prim.materialIndex)].role == VrmMaterialRole::FaceSkin) {
                    for (VrmVertex &v : prim.vertices) {
                        const QVector3D p(v.pos[0], v.pos[1], v.pos[2]);
                        const QVector3D sphereDir = (p - sphereCenter).normalized();
                        const QVector3D geomN(v.normal[0], v.normal[1], v.normal[2]);
                        const QVector3D blended = (sphereDir * 0.78f + geomN * 0.22f).normalized();
                        v.normal[0] = blended.x();
                        v.normal[1] = blended.y();
                        v.normal[2] = blended.z();
                    }
                }
            }
        }
    }

    NormalizedBoneRig::captureRestPose(model);
    computeModelBounds(model);
    model.valid = !model.meshes.empty();
    if (!model.valid) {
        model.errorMessage = QStringLiteral("No renderable triangle meshes found in GLB/VRM.");
    }
    return model;
}

VrmModel GlbVrmLoader::createProceduralMannequin()
{
    VrmModel model;
    model.valid = true;
    model.specVersion = VrmSpecVersion::Vrm1;
    model.title = QStringLiteral("Crow Studio Articulated Mannequin");
    model.sourcePath = QStringLiteral("builtin://mannequin");
    model.contentSha256 = QStringLiteral("builtin-mannequin-v1");
    model.normalizeFacingRotateY180 = false;

    /* 6 Materials: 0=Skin, 1=Hair/Cap, 2=Shirt/Jacket, 3=Pants, 4=Boots, 5=EyeFeature */
    VrmMaterial skin;
    skin.name = QStringLiteral("Mannequin_Skin_Face");
    skin.baseColor[0] = 0.98f; skin.baseColor[1] = 0.90f; skin.baseColor[2] = 0.86f; skin.baseColor[3] = 1.0f;
    skin.shadeColor[0] = 0.80f; skin.shadeColor[1] = 0.68f; skin.shadeColor[2] = 0.67f; skin.shadeColor[3] = 1.0f;
    skin.isFaceMaterial = true;
    skin.role = VrmMaterialRole::FaceSkin;

    VrmMaterial hair;
    hair.name = QStringLiteral("Mannequin_Hair");
    hair.baseColor[0] = 0.22f; hair.baseColor[1] = 0.24f; hair.baseColor[2] = 0.30f; hair.baseColor[3] = 1.0f;
    hair.shadeColor[0] = 0.12f; hair.shadeColor[1] = 0.13f; hair.shadeColor[2] = 0.18f; hair.shadeColor[3] = 1.0f;
    hair.role = VrmMaterialRole::Hair;

    VrmMaterial shirt;
    shirt.name = QStringLiteral("Mannequin_Jacket");
    shirt.baseColor[0] = 0.88f; shirt.baseColor[1] = 0.89f; shirt.baseColor[2] = 0.92f; shirt.baseColor[3] = 1.0f;
    shirt.shadeColor[0] = 0.62f; shirt.shadeColor[1] = 0.64f; shirt.shadeColor[2] = 0.72f; shirt.shadeColor[3] = 1.0f;
    shirt.role = VrmMaterialRole::BodyCloth;

    VrmMaterial pants;
    pants.name = QStringLiteral("Mannequin_Pants");
    pants.baseColor[0] = 0.35f; pants.baseColor[1] = 0.38f; pants.baseColor[2] = 0.45f; pants.baseColor[3] = 1.0f;
    pants.shadeColor[0] = 0.18f; pants.shadeColor[1] = 0.20f; pants.shadeColor[2] = 0.27f; pants.shadeColor[3] = 1.0f;
    pants.role = VrmMaterialRole::BodyCloth;

    VrmMaterial boots;
    boots.name = QStringLiteral("Mannequin_Boots");
    boots.baseColor[0] = 0.16f; boots.baseColor[1] = 0.16f; boots.baseColor[2] = 0.19f; boots.baseColor[3] = 1.0f;
    boots.shadeColor[0] = 0.08f; boots.shadeColor[1] = 0.08f; boots.shadeColor[2] = 0.10f; boots.shadeColor[3] = 1.0f;
    boots.role = VrmMaterialRole::BodyCloth;

    VrmMaterial visor;
    visor.name = QStringLiteral("Mannequin_EyeFeature_EYE");
    visor.baseColor[0] = 0.14f; visor.baseColor[1] = 0.14f; visor.baseColor[2] = 0.18f; visor.baseColor[3] = 1.0f;
    visor.shadeColor[0] = 0.08f; visor.shadeColor[1] = 0.08f; visor.shadeColor[2] = 0.12f; visor.shadeColor[3] = 1.0f;
    visor.isFaceMaterial = true;
    visor.suppressOutline = true;
    visor.role = VrmMaterialRole::EyeFeature;

    model.materials = {skin, hair, shirt, pants, boots, visor};

    /* 17-joint VRM Humanoid Skeleton (+Z forward, +Y up, feet on y = 0) + 3-joint Hero Scarf Spring Chain */
    struct BoneDef { const char *name; int parent; QVector3D restWorldPos; };
    const BoneDef bones[20] = {
        {"hips",          -1, QVector3D( 0.00f, 0.90f,  0.00f)}, // 0
        {"spine",          0, QVector3D( 0.00f, 1.04f,  0.00f)}, // 1
        {"chest",          1, QVector3D( 0.00f, 1.22f,  0.00f)}, // 2
        {"neck",           2, QVector3D( 0.00f, 1.38f,  0.00f)}, // 3
        {"head",           3, QVector3D( 0.00f, 1.46f,  0.00f)}, // 4
        {"leftUpperArm",   2, QVector3D( 0.17f, 1.35f,  0.00f)}, // 5
        {"leftLowerArm",   5, QVector3D( 0.42f, 1.35f,  0.00f)}, // 6
        {"leftHand",       6, QVector3D( 0.64f, 1.35f,  0.00f)}, // 7
        {"rightUpperArm",  2, QVector3D(-0.17f, 1.35f,  0.00f)}, // 8
        {"rightLowerArm",  8, QVector3D(-0.42f, 1.35f,  0.00f)}, // 9
        {"rightHand",      9, QVector3D(-0.64f, 1.35f,  0.00f)}, // 10
        {"leftUpperLeg",   0, QVector3D( 0.10f, 0.86f,  0.00f)}, // 11
        {"leftLowerLeg",  11, QVector3D( 0.10f, 0.46f,  0.00f)}, // 12
        {"leftFoot",      12, QVector3D( 0.10f, 0.07f,  0.00f)}, // 13
        {"rightUpperLeg",  0, QVector3D(-0.10f, 0.86f,  0.00f)}, // 14
        {"rightLowerLeg", 14, QVector3D(-0.10f, 0.46f,  0.00f)}, // 15
        {"rightFoot",     15, QVector3D(-0.10f, 0.07f,  0.00f)}, // 16
        {"scarfBone0",     3, QVector3D( 0.04f, 1.36f, -0.09f)}, // 17
        {"scarfBone1",    17, QVector3D( 0.05f, 1.24f, -0.22f)}, // 18
        {"scarfBone2",    18, QVector3D( 0.06f, 1.12f, -0.36f)}  // 19
    };

    model.nodes.resize(21); // 0..19 joints + node 20 = skinned mesh holder
    VrmSkin skinObj;
    skinObj.name = QStringLiteral("MannequinSkin");
    skinObj.skeletonRootNode = 0;

    for (int i = 0; i < 20; ++i) {
        VrmNode &node = model.nodes[static_cast<size_t>(i)];
        node.name = QString::fromLatin1(bones[i].name);
        node.parentIndex = bones[i].parent;
        if (node.parentIndex >= 0) {
            node.restTranslation = bones[i].restWorldPos - bones[node.parentIndex].restWorldPos;
            model.nodes[static_cast<size_t>(node.parentIndex)].children.push_back(i);
        } else {
            node.restTranslation = bones[i].restWorldPos;
            model.sceneRootNodes.push_back(i);
        }
        if (i < 17) {
            model.humanoid.boneNameToNodeIndex.insert(node.name, i);
        }
        skinObj.jointNodeIndices.push_back(i);
        QMatrix4x4 ibm;
        ibm.translate(-bones[i].restWorldPos);
        skinObj.inverseBindMatrices.push_back(ibm);
    }

    /* Mesh holder node */
    VrmNode &meshNode = model.nodes[20];
    meshNode.name = QStringLiteral("MannequinBody");
    meshNode.meshIndex = 0;
    meshNode.skinIndex = 0;
    model.sceneRootNodes.push_back(20);

    VrmSpringCollider chestCollider;
    chestCollider.nodeIndex = 2;
    chestCollider.offset = QVector3D(0.0f, 0.04f, 0.0f);
    chestCollider.radius = 0.16f;
    model.springColliders.push_back(chestCollider);

    VrmSpringChain scarfChain;
    scarfChain.name = QStringLiteral("HeroScarf");
    scarfChain.jointNodeIndices = {17, 18, 19};
    scarfChain.stiffness = 0.65f;
    scarfChain.dragForce = 0.30f;
    scarfChain.gravityPower = 0.42f;
    scarfChain.hitRadius = 0.028f;
    scarfChain.colliderIndices = {0};
    model.springChains.push_back(std::move(scarfChain));

    model.skins.push_back(skinObj);
    model.meshes.resize(1);
    VrmMesh &mesh = model.meshes[0];
    mesh.name = QStringLiteral("MannequinMesh");

    /* Partition primitives cleanly by material index */
    std::vector<VrmPrimitive> primsByMat(6);
    for (int m = 0; m < 6; ++m) {
        primsByMat[static_cast<size_t>(m)].materialIndex = m;
    }

    // Pelvis (joint 0, pants mat 3)
    appendUvSphere(primsByMat[3], QVector3D(0.0f, 0.90f, 0.0f), 0.135f, 0.10f, 0.095f, 10, 14, 0, 3);
    // Abdomen & Ribcage (joints 1 & 2, shirt mat 2)
    appendCapsuleSegment(primsByMat[2], QVector3D(0.0f, 0.96f, 0.0f), QVector3D(0.0f, 1.18f, 0.0f), 0.11f, 0.13f, 14, 1, 2);
    appendCapsuleSegment(primsByMat[2], QVector3D(0.0f, 1.16f, 0.0f), QVector3D(0.0f, 1.38f, 0.0f), 0.135f, 0.155f, 14, 2, 2);
    // Collar + Shoulders (joint 2, shirt mat 2)
    appendUvSphere(primsByMat[2], QVector3D( 0.15f, 1.34f, 0.0f), 0.06f, 0.06f, 0.06f, 8, 10, 2, 2);
    appendUvSphere(primsByMat[2], QVector3D(-0.15f, 1.34f, 0.0f), 0.06f, 0.06f, 0.06f, 8, 10, 2, 2);
    // Neck (joint 3, skin mat 0)
    appendCapsuleSegment(primsByMat[0], QVector3D(0.0f, 1.36f, 0.0f), QVector3D(0.0f, 1.48f, 0.0f), 0.042f, 0.040f, 10, 3, 0);
    // Head + Nose bridge + Stylized Anime Eyes & Hair Silhouette (joint 4)
    appendUvSphere(primsByMat[0], QVector3D(0.0f, 1.56f, 0.01f), 0.092f, 0.112f, 0.098f, 14, 18, 4, 0);
    // Anime hair crown + back hair
    appendUvSphere(primsByMat[1], QVector3D(0.0f, 1.60f, -0.02f), 0.104f, 0.108f, 0.106f, 12, 16, 4, 1);
    appendBoxPrimitive(primsByMat[1], QVector3D(0.0f, 1.52f, -0.075f), QVector3D(0.075f, 0.11f, 0.04f), 4, 1);
    // Bangs strands (front left/center/right hair silhouettes so LT outlines look unmistakably anime)
    appendBoxPrimitive(primsByMat[1], QVector3D(-0.048f, 1.61f, 0.082f), QVector3D(0.026f, 0.045f, 0.018f), 4, 1);
    appendBoxPrimitive(primsByMat[1], QVector3D( 0.000f, 1.62f, 0.088f), QVector3D(0.022f, 0.040f, 0.016f), 4, 1);
    appendBoxPrimitive(primsByMat[1], QVector3D( 0.048f, 1.61f, 0.082f), QVector3D(0.026f, 0.045f, 0.018f), 4, 1);
    // Stylized eye strips (+Z forward) + subtle nose dot for instant facing readability
    appendBoxPrimitive(primsByMat[5], QVector3D(-0.036f, 1.555f, 0.102f), QVector3D(0.017f, 0.012f, 0.006f), 4, 5);
    appendBoxPrimitive(primsByMat[5], QVector3D( 0.036f, 1.555f, 0.102f), QVector3D(0.017f, 0.012f, 0.006f), 4, 5);
    appendUvSphere(primsByMat[0], QVector3D(0.0f, 1.535f, 0.108f), 0.012f, 0.016f, 0.016f, 6, 8, 4, 0);

    // Left Arm: upper(5, mat 2), lower(6, mat 0), hand(7, mat 0)
    appendCapsuleSegment(primsByMat[2], bones[5].restWorldPos, bones[6].restWorldPos, 0.048f, 0.040f, 10, 5, 2);
    appendCapsuleSegment(primsByMat[0], bones[6].restWorldPos, bones[7].restWorldPos, 0.038f, 0.030f, 10, 6, 0);
    appendBoxPrimitive(primsByMat[0], bones[7].restWorldPos + QVector3D(0.055f, 0.0f, 0.0f), QVector3D(0.055f, 0.025f, 0.038f), 7, 0);
    // Right Arm: upper(8, mat 2), lower(9, mat 0), hand(10, mat 0)
    appendCapsuleSegment(primsByMat[2], bones[8].restWorldPos, bones[9].restWorldPos, 0.048f, 0.040f, 10, 8, 2);
    appendCapsuleSegment(primsByMat[0], bones[9].restWorldPos, bones[10].restWorldPos, 0.038f, 0.030f, 10, 9, 0);
    appendBoxPrimitive(primsByMat[0], bones[10].restWorldPos + QVector3D(-0.055f, 0.0f, 0.0f), QVector3D(0.055f, 0.025f, 0.038f), 10, 0);

    // Left Leg: upper(11, mat 3), lower(12, mat 3), boot(13, mat 4)
    appendCapsuleSegment(primsByMat[3], bones[11].restWorldPos, bones[12].restWorldPos, 0.068f, 0.050f, 10, 11, 3);
    appendCapsuleSegment(primsByMat[3], bones[12].restWorldPos, bones[13].restWorldPos, 0.048f, 0.038f, 10, 12, 3);
    appendBoxPrimitive(primsByMat[4], bones[13].restWorldPos + QVector3D(0.0f, -0.035f, 0.045f), QVector3D(0.048f, 0.035f, 0.105f), 13, 4);
    // Right Leg: upper(14, mat 3), lower(15, mat 3), boot(16, mat 4)
    appendCapsuleSegment(primsByMat[3], bones[14].restWorldPos, bones[15].restWorldPos, 0.068f, 0.050f, 10, 14, 3);
    appendCapsuleSegment(primsByMat[3], bones[15].restWorldPos, bones[16].restWorldPos, 0.048f, 0.038f, 10, 15, 3);
    appendBoxPrimitive(primsByMat[4], bones[16].restWorldPos + QVector3D(0.0f, -0.035f, 0.045f), QVector3D(0.048f, 0.035f, 0.105f), 16, 4);

    // Flowing Hero Scarf / Ribbon Tails (SpringBone joints 17, 18, 19, hair/ribbon mat 1)
    appendCapsuleSegment(primsByMat[1], bones[3].restWorldPos + QVector3D(0.0f, -0.02f, -0.04f), bones[17].restWorldPos, 0.036f, 0.034f, 8, 17, 1);
    appendCapsuleSegment(primsByMat[1], bones[17].restWorldPos, bones[18].restWorldPos, 0.034f, 0.030f, 8, 18, 1);
    appendCapsuleSegment(primsByMat[1], bones[18].restWorldPos, bones[19].restWorldPos, 0.030f, 0.020f, 8, 19, 1);

    for (VrmPrimitive &p : primsByMat) {
        if (!p.vertices.empty()) {
            mesh.primitives.push_back(std::move(p));
        }
    }

    NormalizedBoneRig::captureRestPose(model);
    computeModelBounds(model);
    return model;
}

QByteArray GlbVrmLoader::buildMinimalTestVrmBytes(bool vrm1)
{
    /* Constructs a minimal, spec-valid binary GLB v2 containing a 2-joint humanoid arm
     * ("hips" + "rightUpperArm") + triangle prism.
     * - When vrm1 == false (VRM 0.0): facing -Z, identity rest rotations.
     * - When vrm1 == true  (VRM 1.0): facing +Z, non-identity 35-deg rest rotation on rightUpperArm
     *   so NormalizedBoneRig unit tests can prove identical arm-raise world delta across VRM 0.0 & 1.0! */
    QByteArray bin;

    // Buffer layout:
    // 0: 8 vertices (pos vec3 = 96 B)
    // 96: 8 normals (vec3 = 96 B)
    // 192: 8 joints (u16x4 = 64 B)
    // 256: 8 weights (f32x4 = 128 B)
    // 384: 12 indices (u16x12 = 24 B)
    // 408: 2 inverseBindMatrices (mat4 = 128 B)
    // Total bin = 536 bytes

    const float px[8] = {-0.2f, 0.2f, 0.2f, -0.2f,  -0.6f, -0.2f, -0.2f, -0.6f};
    const float py[8] = { 0.8f, 0.8f, 1.3f,  1.3f,   1.2f,  1.2f,  1.35f, 1.35f};
    const float pz[8] = { 0.1f, 0.1f, 0.1f,  0.1f,   0.05f, 0.05f, 0.05f, 0.05f};
    for (int i = 0; i < 8; ++i) {
        writeLeF32(bin, px[i]);
        writeLeF32(bin, py[i]);
        writeLeF32(bin, vrm1 ? pz[i] : -pz[i]);
    }
    for (int i = 0; i < 8; ++i) {
        writeLeF32(bin, 0.0f);
        writeLeF32(bin, 0.0f);
        writeLeF32(bin, vrm1 ? 1.0f : -1.0f);
    }
    for (int i = 0; i < 8; ++i) {
        const std::uint16_t j = (i < 4) ? 0u : 1u;
        writeLeU16(bin, j); writeLeU16(bin, 0); writeLeU16(bin, 0); writeLeU16(bin, 0);
    }
    for (int i = 0; i < 8; ++i) {
        writeLeF32(bin, 1.0f); writeLeF32(bin, 0.0f); writeLeF32(bin, 0.0f); writeLeF32(bin, 0.0f);
    }
    const std::uint16_t idxs[12] = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
    for (std::uint16_t idx : idxs) writeLeU16(bin, idx);

    // Joint 0 rest world: T(0, 0.9, 0), R=I => IBM = T(0, -0.9, 0)
    // Joint 1 rest world: parent * T(-0.2, 0.4, 0) * R
    const QQuaternion j1LocalRot = vrm1
        ? QQuaternion::fromAxisAndAngle(QVector3D(0.0f, 0.0f, 1.0f), 35.0f)
        : QQuaternion();
    QMatrix4x4 j0World;
    j0World.translate(0.0f, 0.9f, 0.0f);
    QMatrix4x4 j1Local;
    j1Local.translate(-0.2f, 0.4f, 0.0f);
    j1Local.rotate(j1LocalRot);
    const QMatrix4x4 j1World = j0World * j1Local;

    const QMatrix4x4 ibms[2] = { j0World.inverted(), j1World.inverted() };
    for (int m = 0; m < 2; ++m) {
        const float *d = ibms[m].constData();
        for (int k = 0; k < 16; ++k) writeLeF32(bin, d[k]);
    }
    while (bin.size() % 4 != 0) bin.append('\0');

    QJsonObject root;
    root[QLatin1String("asset")] = QJsonObject{{QLatin1String("version"), QLatin1String("2.0")}};
    root[QLatin1String("scene")] = 0;
    root[QLatin1String("scenes")] = QJsonArray{
        QJsonObject{{QLatin1String("nodes"), QJsonArray{0, 2}}}
    };

    QJsonArray j1RotJson{
        j1LocalRot.x(), j1LocalRot.y(), j1LocalRot.z(), j1LocalRot.scalar()
    };
    root[QLatin1String("nodes")] = QJsonArray{
        QJsonObject{
            {QLatin1String("name"), QLatin1String("hips")},
            {QLatin1String("translation"), QJsonArray{0.0, 0.9, 0.0}},
            {QLatin1String("children"), QJsonArray{1}}
        },
        QJsonObject{
            {QLatin1String("name"), QLatin1String("rightUpperArm")},
            {QLatin1String("translation"), QJsonArray{-0.2, 0.4, 0.0}},
            {QLatin1String("rotation"), j1RotJson}
        },
        QJsonObject{
            {QLatin1String("name"), QLatin1String("bodyMesh")},
            {QLatin1String("mesh"), 0},
            {QLatin1String("skin"), 0}
        }
    };
    root[QLatin1String("skins")] = QJsonArray{
        QJsonObject{
            {QLatin1String("joints"), QJsonArray{0, 1}},
            {QLatin1String("inverseBindMatrices"), 5}
        }
    };
    root[QLatin1String("meshes")] = QJsonArray{
        QJsonObject{{QLatin1String("primitives"), QJsonArray{
            QJsonObject{
                {QLatin1String("attributes"), QJsonObject{
                    {QLatin1String("POSITION"), 0},
                    {QLatin1String("NORMAL"), 1},
                    {QLatin1String("JOINTS_0"), 2},
                    {QLatin1String("WEIGHTS_0"), 3}
                }},
                {QLatin1String("indices"), 4},
                {QLatin1String("material"), 0}
            }
        }}}
    };
    root[QLatin1String("materials")] = QJsonArray{
        QJsonObject{
            {QLatin1String("name"), QLatin1String("TestMat")},
            {QLatin1String("doubleSided"), true}
        }
    };
    root[QLatin1String("bufferViews")] = QJsonArray{
        QJsonObject{{QLatin1String("buffer"), 0}, {QLatin1String("byteOffset"), 0},   {QLatin1String("byteLength"), 96}},
        QJsonObject{{QLatin1String("buffer"), 0}, {QLatin1String("byteOffset"), 96},  {QLatin1String("byteLength"), 96}},
        QJsonObject{{QLatin1String("buffer"), 0}, {QLatin1String("byteOffset"), 192}, {QLatin1String("byteLength"), 64}},
        QJsonObject{{QLatin1String("buffer"), 0}, {QLatin1String("byteOffset"), 256}, {QLatin1String("byteLength"), 128}},
        QJsonObject{{QLatin1String("buffer"), 0}, {QLatin1String("byteOffset"), 384}, {QLatin1String("byteLength"), 24}},
        QJsonObject{{QLatin1String("buffer"), 0}, {QLatin1String("byteOffset"), 408}, {QLatin1String("byteLength"), 128}}
    };
    root[QLatin1String("accessors")] = QJsonArray{
        QJsonObject{{QLatin1String("bufferView"), 0}, {QLatin1String("componentType"), 5126}, {QLatin1String("count"), 8}, {QLatin1String("type"), QLatin1String("VEC3")}},
        QJsonObject{{QLatin1String("bufferView"), 1}, {QLatin1String("componentType"), 5126}, {QLatin1String("count"), 8}, {QLatin1String("type"), QLatin1String("VEC3")}},
        QJsonObject{{QLatin1String("bufferView"), 2}, {QLatin1String("componentType"), 5123}, {QLatin1String("count"), 8}, {QLatin1String("type"), QLatin1String("VEC4")}},
        QJsonObject{{QLatin1String("bufferView"), 3}, {QLatin1String("componentType"), 5126}, {QLatin1String("count"), 8}, {QLatin1String("type"), QLatin1String("VEC4")}},
        QJsonObject{{QLatin1String("bufferView"), 4}, {QLatin1String("componentType"), 5123}, {QLatin1String("count"), 12}, {QLatin1String("type"), QLatin1String("SCALAR")}},
        QJsonObject{{QLatin1String("bufferView"), 5}, {QLatin1String("componentType"), 5126}, {QLatin1String("count"), 2}, {QLatin1String("type"), QLatin1String("MAT4")}}
    };
    root[QLatin1String("buffers")] = QJsonArray{
        QJsonObject{{QLatin1String("byteLength"), bin.size()}}
    };

    if (vrm1) {
        root[QLatin1String("extensions")] = QJsonObject{
            {QLatin1String("VRMC_vrm"), QJsonObject{
                {QLatin1String("specVersion"), QLatin1String("1.0")},
                {QLatin1String("meta"), QJsonObject{{QLatin1String("name"), QLatin1String("Synthetic VRM 1.0")}}},
                {QLatin1String("humanoid"), QJsonObject{
                    {QLatin1String("humanBones"), QJsonObject{
                        {QLatin1String("hips"), QJsonObject{{QLatin1String("node"), 0}}},
                        {QLatin1String("rightUpperArm"), QJsonObject{{QLatin1String("node"), 1}}}
                    }}
                }}
            }}
        };
    } else {
        root[QLatin1String("extensions")] = QJsonObject{
            {QLatin1String("VRM"), QJsonObject{
                {QLatin1String("meta"), QJsonObject{{QLatin1String("title"), QLatin1String("Synthetic VRM 0.0")}}},
                {QLatin1String("humanoid"), QJsonObject{
                    {QLatin1String("humanBones"), QJsonArray{
                        QJsonObject{{QLatin1String("bone"), QLatin1String("hips")}, {QLatin1String("node"), 0}},
                        QJsonObject{{QLatin1String("bone"), QLatin1String("rightUpperArm")}, {QLatin1String("node"), 1}}
                    }}
                }}
            }}
        };
    }

    QByteArray jsonBytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    while (jsonBytes.size() % 4 != 0) jsonBytes.append(' ');

    QByteArray glb;
    const std::uint32_t totalBytes = static_cast<std::uint32_t>(12 + 8 + jsonBytes.size() + 8 + bin.size());
    writeLeU32(glb, 0x46546C67u);
    writeLeU32(glb, 2u);
    writeLeU32(glb, totalBytes);
    writeLeU32(glb, static_cast<std::uint32_t>(jsonBytes.size()));
    writeLeU32(glb, 0x4E4F534Au);
    glb.append(jsonBytes);
    writeLeU32(glb, static_cast<std::uint32_t>(bin.size()));
    writeLeU32(glb, 0x004E4942u);
    glb.append(bin);
    return glb;
}

} // namespace Render3D
