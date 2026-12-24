#include "Stage3DRhiViewport.h"

#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>

Stage3DRhiViewport::Stage3DRhiViewport(QWidget *parent)
    : QRhiWidget(parent)
{
    setApi(QRhiWidget::Api::Direct3D11);
    setColorBufferFormat(QRhiWidget::TextureFormat::RGBA8);
}

Stage3DRhiViewport::~Stage3DRhiViewport()
{
    m_renderer.shutdown();
    m_ctx.shutdown();
}

void Stage3DRhiViewport::setRenderCallback(RenderCallback callback)
{
    m_renderCb = std::move(callback);
    update();
}

bool Stage3DRhiViewport::isZeroCopyActive() const
{
    return m_ctx.isInitialized() && m_renderer.isReady();
}

QString Stage3DRhiViewport::adapterDescription() const
{
    return m_ctx.adapterDescription();
}

void Stage3DRhiViewport::initialize(QRhiCommandBuffer *cb)
{
    Q_UNUSED(cb);
    if (!rhi() || rhi()->backend() != QRhi::D3D11) {
        return;
    }
    if (m_renderer.isReady()) {
        return;
    }
    const auto *nh = static_cast<const QRhiD3D11NativeHandles *>(rhi()->nativeHandles());
    if (!nh || !nh->dev || !nh->context) {
        return;
    }
    if (m_ctx.initFromExternal(nh->dev, nh->context)) {
        m_renderer.initialize(&m_ctx);
    }
}

void Stage3DRhiViewport::render(QRhiCommandBuffer *cb)
{
    if (!cb || !colorTexture()) {
        return;
    }

    bool renderedZeroCopy = false;
    if (m_renderer.isReady() && m_renderCb) {
        const QSize pxSize = colorTexture()->pixelSize();
        void *dstTex = reinterpret_cast<void *>(static_cast<quintptr>(colorTexture()->nativeTexture().object));
        if (dstTex && pxSize.width() >= 1 && pxSize.height() >= 1) {
            cb->beginExternal();
            renderedZeroCopy = m_renderCb(m_renderer, pxSize.width(), pxSize.height(), dstTex, &m_lastGpuMs);
            cb->endExternal();
        }
    }

    if (!renderedZeroCopy && renderTarget()) {
        cb->beginPass(renderTarget(), QColor(246, 245, 242), {1.0f, 0});
        cb->endPass();
    }
}

void Stage3DRhiViewport::releaseResources()
{
    m_renderer.shutdown();
    m_ctx.shutdown();
}
