#pragma once

#include <QImage>
#include <QString>
#include <memory>

namespace Render3D
{

/* Encapsulates Direct3D 11 device creation (Hardware RTX-first with automatic
 * D3D_DRIVER_TYPE_WARP software fallback), HLSL compilation helpers, and
 * staging readback to QImage. Strictly keeps all D3D11 headers inside .cpp! */
class D3D11Context
{
public:
    D3D11Context();
    ~D3D11Context();

    D3D11Context(const D3D11Context &) = delete;
    D3D11Context &operator=(const D3D11Context &) = delete;

    bool init(bool forceWarp = false);
    bool initFromExternal(void *d3d11Device, void *d3d11Context);
    void shutdown();

    bool isInitialized() const;
    bool isSoftwareWarp() const;
    QString adapterDescription() const;
    QString lastError() const;

    /* Internal opaque handle accessor implemented in .cpp files inside src/render3d/. */
    struct NativeHandles;
    NativeHandles *native() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace Render3D
