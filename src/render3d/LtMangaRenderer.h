#pragma once

#include "D3D11Context.h"
#include "VrmTypes.h"

#include <QString>
#include <memory>
#include <vector>

namespace Render3D
{

/* 4-pass HLSL Direct3D 11 3D -> 2D Manga LT Renderer:
 *   Pass 0: 2048x2048 directional PCF Shadow Map
 *   Pass 1: Opaque + MASK G-Buffer MRT (Albedo/Toon, View Normal+Depth, MatID/Rim) + Inverted-Hull Silhouette
 *   Pass 1.5: Depth-sorted BLEND pass onto Toon RT0 (eyelashes, highlights, glasses)
 *   Pass 2: Export-DPI HLSL LT Compositor -> inkLayer, toneLayer, maskLayer, compositePreview */
class LtMangaRenderer
{
public:
    LtMangaRenderer();
    ~LtMangaRenderer();

    LtMangaRenderer(const LtMangaRenderer &) = delete;
    LtMangaRenderer &operator=(const LtMangaRenderer &) = delete;

    bool initialize(D3D11Context *context);
    void shutdown();

    bool isReady() const;

    LtRenderOutput renderScene(
        const std::vector<PosedCharacterInstance> &characters,
        const Camera3DParams &camera,
        const LtRenderParams &params);

    bool renderSceneToTexture(
        const std::vector<PosedCharacterInstance> &characters,
        const Camera3DParams &camera,
        const LtRenderParams &params,
        void *dstId3d11Texture2D,
        qint64 *outRenderMs = nullptr);

    void evictModelFromGpuCache(const QString &contentSha256);
    void clearGpuCache();

private:
    bool renderGpuPasses(
        const std::vector<PosedCharacterInstance> &characters,
        const Camera3DParams &camera,
        const LtRenderParams &params,
        int width,
        int height,
        QString &errOut);

    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace Render3D
