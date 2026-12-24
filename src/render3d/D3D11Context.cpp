#include "D3D11Context.h"
#include "D3D11Internal.h"

#include <dxgi.h>

namespace Render3D
{

struct D3D11Context::Impl
{
    NativeHandles handles;
    bool initialized = false;
    bool isWarp = false;
    bool externalOwned = false;
    QString adapterDesc;
    QString error;
};

D3D11Context::D3D11Context()
    : m_impl(std::make_unique<Impl>())
{
}

D3D11Context::~D3D11Context()
{
    shutdown();
}

bool D3D11Context::init(bool forceWarp)
{
    shutdown();

    const D3D_FEATURE_LEVEL featureLevels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0
    };

    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

    auto tryCreate = [&](D3D_DRIVER_TYPE driverType, const char *label) -> HRESULT {
        D3D_FEATURE_LEVEL obtained = D3D_FEATURE_LEVEL_11_0;
        const HRESULT hr = D3D11CreateDevice(
            nullptr,
            driverType,
            nullptr,
            flags,
            featureLevels,
            static_cast<UINT>(sizeof(featureLevels) / sizeof(featureLevels[0])),
            D3D11_SDK_VERSION,
            m_impl->handles.device.ReleaseAndGetAddressOf(),
            &obtained,
            m_impl->handles.context.ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            m_impl->error = QStringLiteral("D3D11CreateDevice(%1) failed: 0x%2")
                .arg(QLatin1String(label))
                .arg(static_cast<quint32>(hr), 8, 16, QChar('0'));
        }
        return hr;
    };

    HRESULT hr = E_FAIL;
    bool usedWarp = forceWarp;
    if (!forceWarp) {
        hr = tryCreate(D3D_DRIVER_TYPE_HARDWARE, "HARDWARE");
        if (FAILED(hr)) {
            usedWarp = true;
            hr = tryCreate(D3D_DRIVER_TYPE_WARP, "WARP");
        }
    } else {
        hr = tryCreate(D3D_DRIVER_TYPE_WARP, "WARP");
    }

    if (FAILED(hr) || !m_impl->handles.device || !m_impl->handles.context) {
        m_impl->initialized = false;
        return false;
    }

    m_impl->initialized = true;
    m_impl->isWarp = usedWarp;
    m_impl->externalOwned = false;
    m_impl->error.clear();

    QString adapterName = usedWarp ? QStringLiteral("Microsoft Basic Render Driver (WARP)") : QStringLiteral("Direct3D 11 Hardware");
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    if (SUCCEEDED(m_impl->handles.device.As(&dxgiDevice))) {
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) && adapter) {
            DXGI_ADAPTER_DESC desc{};
            if (SUCCEEDED(adapter->GetDesc(&desc))) {
                adapterName = QString::fromWCharArray(desc.Description).trimmed();
                if (usedWarp && !adapterName.contains(QLatin1String("WARP"), Qt::CaseInsensitive)) {
                    adapterName += QStringLiteral(" (WARP)");
                }
            }
        }
    }
    m_impl->adapterDesc = adapterName;
    return true;
}

bool D3D11Context::initFromExternal(void *d3d11Device, void *d3d11Context)
{
    shutdown();
    if (!d3d11Device || !d3d11Context) {
        m_impl->error = QStringLiteral("External D3D11 device or context is null.");
        return false;
    }

    m_impl->handles.device = static_cast<ID3D11Device *>(d3d11Device);
    m_impl->handles.context = static_cast<ID3D11DeviceContext *>(d3d11Context);
    m_impl->initialized = true;
    m_impl->externalOwned = true;
    m_impl->error.clear();

    QString adapterName = QStringLiteral("External QRhi D3D11");
    bool warp = false;
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    if (SUCCEEDED(m_impl->handles.device.As(&dxgiDevice))) {
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) && adapter) {
            DXGI_ADAPTER_DESC desc{};
            if (SUCCEEDED(adapter->GetDesc(&desc))) {
                adapterName = QString::fromWCharArray(desc.Description).trimmed();
                warp = adapterName.contains(QLatin1String("Basic Render"), Qt::CaseInsensitive)
                    || adapterName.contains(QLatin1String("WARP"), Qt::CaseInsensitive);
            }
        }
    }
    m_impl->isWarp = warp;
    m_impl->adapterDesc = adapterName;
    return true;
}

void D3D11Context::shutdown()
{
    if (!m_impl) {
        return;
    }
    if (m_impl->handles.context && !m_impl->externalOwned) {
        m_impl->handles.context->ClearState();
        m_impl->handles.context->Flush();
    }
    m_impl->handles.context.Reset();
    m_impl->handles.device.Reset();
    m_impl->initialized = false;
    m_impl->isWarp = false;
    m_impl->externalOwned = false;
}

bool D3D11Context::isInitialized() const
{
    return m_impl && m_impl->initialized;
}

bool D3D11Context::isSoftwareWarp() const
{
    return m_impl && m_impl->isWarp;
}

QString D3D11Context::adapterDescription() const
{
    return m_impl ? m_impl->adapterDesc : QString();
}

QString D3D11Context::lastError() const
{
    return m_impl ? m_impl->error : QString();
}

D3D11Context::NativeHandles *D3D11Context::native() const
{
    return m_impl ? &m_impl->handles : nullptr;
}

} // namespace Render3D
