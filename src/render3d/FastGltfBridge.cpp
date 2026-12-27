#include "FastGltfBridge.h"
#include "GlbVrmLoader.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <fastgltf/core.hpp>
#include <fastgltf/types.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QElapsedTimer>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string_view>

namespace Render3D
{

namespace
{

bool rawGlbContainsJsonKey(const QByteArray &glbBytes, std::string_view key)
{
    if (glbBytes.size() < 20) {
        return false;
    }
    const auto *ptr = reinterpret_cast<const unsigned char *>(glbBytes.constData());
    uint32_t magic = 0;
    std::memcpy(&magic, ptr, 4);
    if (magic != 0x46546C67u) { // "glTF"
        return false;
    }
    uint32_t chunkLen = 0;
    uint32_t chunkType = 0;
    std::memcpy(&chunkLen, ptr + 12, 4);
    std::memcpy(&chunkType, ptr + 16, 4);
    if (chunkType != 0x4E4F534Au || chunkLen > static_cast<uint64_t>(glbBytes.size() - 20)) { // "JSON"
        return false;
    }
    const std::string_view json(glbBytes.constData() + 20, chunkLen);
    return json.find(key) != std::string_view::npos;
}

} // namespace

FastGltfInspection FastGltfBridge::inspectGlbMemory(const QByteArray &glbBytes)
{
    FastGltfInspection out;
    if (glbBytes.size() < 20) {
        out.error = QStringLiteral("GLB buffer too small");
        return out;
    }

    QElapsedTimer timer;
    timer.start();

    auto buffer = fastgltf::GltfDataBuffer::FromBytes(
        reinterpret_cast<const std::byte *>(glbBytes.constData()),
        static_cast<std::size_t>(glbBytes.size()));
    if (buffer.error() != fastgltf::Error::None) {
        out.error = QString::fromStdString(std::string(fastgltf::getErrorMessage(buffer.error())));
        return out;
    }

    const auto kExts = fastgltf::Extensions::KHR_materials_unlit
        | fastgltf::Extensions::EXT_texture_webp
        | fastgltf::Extensions::KHR_mesh_quantization;
    fastgltf::Parser parser(kExts);
    auto asset = parser.loadGltfBinary(buffer.get(), {}, fastgltf::Options::None);
    out.parseMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;

    if (asset.error() != fastgltf::Error::None) {
        out.error = QString::fromStdString(std::string(fastgltf::getErrorMessage(asset.error())));
        return out;
    }

    const fastgltf::Asset &a = asset.get();
    out.valid = true;
    out.meshCount = static_cast<int>(a.meshes.size());
    out.nodeCount = static_cast<int>(a.nodes.size());
    out.skinCount = static_cast<int>(a.skins.size());
    out.materialCount = static_cast<int>(a.materials.size());
    out.textureCount = static_cast<int>(a.textures.size());

    for (const auto &mesh : a.meshes) {
        out.primitiveCount += static_cast<int>(mesh.primitives.size());
        for (const auto &prim : mesh.primitives) {
            if (auto it = prim.findAttribute("POSITION"); it != prim.attributes.end()) {
                if (it->accessorIndex < a.accessors.size()) {
                    out.totalVertices += a.accessors[it->accessorIndex].count;
                }
            }
            if (prim.indicesAccessor.has_value()) {
                const size_t idxAcc = prim.indicesAccessor.value();
                if (idxAcc < a.accessors.size()) {
                    out.totalIndices += a.accessors[idxAcc].count;
                }
            }
        }
    }

    out.hasVrm1Extension = rawGlbContainsJsonKey(glbBytes, "\"VRMC_vrm\"");
    out.hasVrm0Extension = rawGlbContainsJsonKey(glbBytes, "\"VRM\"");
    return out;
}

FastGltfBenchmarkResult FastGltfBridge::benchmarkAgainstLegacyLoader(const QByteArray &glbBytes, int iterations)
{
    FastGltfBenchmarkResult res;
    const int iters = std::max(1, iterations);
    const FastGltfInspection probe = inspectGlbMemory(glbBytes);
    if (!probe.valid) {
        return res;
    }
    res.glbBytes = static_cast<size_t>(glbBytes.size());
    res.vertices = probe.totalVertices;

    /* Warmup */
    (void)inspectGlbMemory(glbBytes);
    (void)GlbVrmLoader::loadFromMemory(glbBytes, QStringLiteral("bench_warm.vrm"));

    const auto kExts = fastgltf::Extensions::KHR_materials_unlit
        | fastgltf::Extensions::EXT_texture_webp
        | fastgltf::Extensions::KHR_mesh_quantization;
    fastgltf::Parser parser(kExts);
    QElapsedTimer tf;
    tf.start();
    for (int i = 0; i < iters; ++i) {
        auto buffer = fastgltf::GltfDataBuffer::FromBytes(
            reinterpret_cast<const std::byte *>(glbBytes.constData()),
            static_cast<std::size_t>(glbBytes.size()));
        if (buffer.error() == fastgltf::Error::None) {
            auto asset = parser.loadGltfBinary(buffer.get(), {}, fastgltf::Options::None);
            (void)asset;
        }
    }
    res.fastgltfMs = (static_cast<double>(tf.nsecsElapsed()) / 1.0e6) / static_cast<double>(iters);

    QElapsedTimer tl;
    tl.start();
    for (int i = 0; i < iters; ++i) {
        auto m = GlbVrmLoader::loadFromMemory(glbBytes, QStringLiteral("bench.vrm"));
        (void)m;
    }
    res.legacyQtJsonMs = (static_cast<double>(tl.nsecsElapsed()) / 1.0e6) / static_cast<double>(iters);

    res.speedupX = (res.fastgltfMs > 1e-4) ? (res.legacyQtJsonMs / res.fastgltfMs) : 1.0;
    const double mb = static_cast<double>(res.glbBytes) / (1024.0 * 1024.0);
    res.throughputMBs = (res.fastgltfMs > 1e-4) ? (mb / (res.fastgltfMs / 1000.0)) : 0.0;
    res.valid = true;
    return res;
}

} // namespace Render3D
