#pragma once

#include "D3D11Context.h"
#include "LtMangaRenderer.h"

#include <QRhiWidget>
#include <QString>
#include <functional>

/* Hardware zero-copy Direct3D 11 Qt 6 QRhiWidget viewport rendering directly into
 * QRhi colorTexture() via D3D11 CopyResource without CPU readback round-trips. */
class Stage3DRhiViewport : public QRhiWidget
{
    Q_OBJECT
public:
    using RenderCallback = std::function<bool(Render3D::LtMangaRenderer &renderer, int widthPx, int heightPx, void *dstD3D11Tex, qint64 *outRenderMs)>;

    explicit Stage3DRhiViewport(QWidget *parent = nullptr);
    ~Stage3DRhiViewport() override;

    void setRenderCallback(RenderCallback callback);

    bool isZeroCopyActive() const;
    qint64 lastGpuRenderMs() const { return m_lastGpuMs; }
    QString adapterDescription() const;

protected:
    void initialize(QRhiCommandBuffer *cb) override;
    void render(QRhiCommandBuffer *cb) override;
    void releaseResources() override;

private:
    Render3D::D3D11Context m_ctx;
    Render3D::LtMangaRenderer m_renderer;
    RenderCallback m_renderCb;
    qint64 m_lastGpuMs = 0;
};
