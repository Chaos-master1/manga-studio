#include "PsdExporter.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define MINIPSD_IMPLEMENTATION
#include "minipsd.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <algorithm>
#include <cstring>
#include <vector>

namespace
{

int psdWriteToQFile(void *user, const void *data, size_t size)
{
    auto *file = static_cast<QFile *>(user);
    if (!file || !data) {
        return 0;
    }
    const qint64 written = file->write(static_cast<const char *>(data), static_cast<qint64>(size));
    return (written == static_cast<qint64>(size)) ? 1 : 0;
}

std::vector<uint8_t> toTightStraightRgba(const QImage &src, int widthPx, int heightPx)
{
    std::vector<uint8_t> tight(static_cast<size_t>(widthPx) * static_cast<size_t>(heightPx) * 4u, 0);
    if (src.isNull()) {
        return tight;
    }

    QImage working = src;
    if (working.width() != widthPx || working.height() != heightPx) {
        working = working.scaled(widthPx, heightPx, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (working.format() != QImage::Format_RGBA8888) {
        working = working.convertToFormat(QImage::Format_RGBA8888);
    }

    const size_t rowBytes = static_cast<size_t>(widthPx) * 4u;
    for (int y = 0; y < heightPx; ++y) {
        std::memcpy(
            tight.data() + static_cast<size_t>(y) * rowBytes,
            working.constScanLine(y),
            rowBytes);
    }
    return tight;
}

} // namespace

bool PsdExporter::writeLayeredPsd(
    int widthPx,
    int heightPx,
    double dpi,
    const QList<PsdLayerInput> &layersBottomFirst,
    const QString &filePath,
    QString *errorOut)
{
    if (widthPx <= 0 || heightPx <= 0 || widthPx > MINIPSD_MAX_SIDE || heightPx > MINIPSD_MAX_SIDE) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid PSD canvas dimensions (%1x%2).").arg(widthPx).arg(heightPx);
        }
        return false;
    }
    if (layersBottomFirst.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cannot write PSD with zero layers.");
        }
        return false;
    }

    QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to open PSD for writing: %1").arg(filePath);
        }
        return false;
    }

    const size_t layerCnt = static_cast<size_t>(layersBottomFirst.size());
    std::vector<QByteArray> utf8Names(layerCnt);
    std::vector<std::vector<uint8_t>> pixelStorage(layerCnt);
    std::vector<minipsd_layer> cLayers(layerCnt);

    for (size_t i = 0; i < layerCnt; ++i) {
        const PsdLayerInput &in = layersBottomFirst[static_cast<int>(i)];
        utf8Names[i] = in.name.toUtf8();
        pixelStorage[i] = toTightStraightRgba(in.image, widthPx, heightPx);

        minipsd_layer &cl = cLayers[i];
        cl = {};
        cl.name = utf8Names[i].constData();
        cl.pixels = pixelStorage[i].data();
        cl.opacity = in.opacity;
        cl.hidden = in.hidden ? 1 : 0;
        cl.top = 0;
        cl.left = 0;
        cl.bottom = heightPx;
        cl.right = widthPx;
        std::memcpy(cl.blend_mode, in.blendMode, 4);
        cl.compression = MINIPSD_RLE;
    }

    minipsd_doc doc = {};
    doc.width = static_cast<uint32_t>(widthPx);
    doc.height = static_cast<uint32_t>(heightPx);
    doc.dpi = std::clamp(dpi, 72.0, 2400.0);
    doc.layers = cLayers.data();
    doc.layer_count = layerCnt;
    doc.compression = MINIPSD_RLE;
    doc.depth = 8;
    doc.format = MINIPSD_PSD;
    doc.color_mode = MINIPSD_MODE_RGB;

    const int rc = minipsd_write(&doc, nullptr, &psdWriteToQFile, &file);
    file.close();

    if (rc != MINIPSD_OK) {
        if (errorOut) {
            *errorOut = QStringLiteral("minipsd_write failed (%1): %2")
                            .arg(rc)
                            .arg(QString::fromLatin1(minipsd_error_string(rc)));
        }
        return false;
    }
    return true;
}

bool PsdExporter::exportLayeredPage(
    const PageNode &page,
    int widthPx,
    int heightPx,
    double dpi,
    const PageRenderOptions &baseOpts,
    const QString &filePath,
    QString *errorOut)
{
    struct LayerDef
    {
        const char *name;
        unsigned int mask;
        bool fillOpaqueWhite;
        char blend[4];
    };
    static const LayerDef kDefs[] = {
        {"Paper",              PageLayerPaper,       true,  {0, 0, 0, 0}},
        {"3D LT Tone & Color", PageLayerToneAnd3D,   false, {0, 0, 0, 0}},
        {"3D LT Ink Lineart",  PageLayer3DInk,       false, {'m', 'u', 'l', ' '}},
        {"Manual Drawing",     PageLayerManualArt,   false, {0, 0, 0, 0}},
        {"Panel Frames",       PageLayerPanelFrames, false, {0, 0, 0, 0}},
        {"Dialogue Balloons",  PageLayerBalloons,    false, {0, 0, 0, 0}}
    };

    QList<PsdLayerInput> layers;
    layers.reserve(6);
    const QRectF pageRect(0.0, 0.0, static_cast<qreal>(widthPx), static_cast<qreal>(heightPx));

    for (const LayerDef &def : kDefs) {
        QImage layerImg(widthPx, heightPx, QImage::Format_ARGB32);
        layerImg.fill(def.fillOpaqueWhite ? Qt::white : Qt::transparent);

        PageRenderOptions opts = baseOpts;
        opts.layerMask = def.mask;

        QPainter painter(&layerImg);
        painter.setRenderHint(QPainter::Antialiasing, true);
        PageRenderer::renderPage(painter, page, pageRect, opts);
        painter.end();

        PsdLayerInput item;
        item.name = QString::fromUtf8(def.name);
        item.image = std::move(layerImg);
        item.opacity = 255;
        item.hidden = false;
        std::memcpy(item.blendMode, def.blend, 4);
        layers.append(std::move(item));
    }

    return writeLayeredPsd(widthPx, heightPx, dpi, layers, filePath, errorOut);
}

PsdInspectInfo PsdExporter::inspectPsd(const QString &filePath, QString *errorOut)
{
    PsdInspectInfo out;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cannot open PSD: %1").arg(filePath);
        }
        return out;
    }
    const QByteArray bytes = file.readAll();
    file.close();

    size_t wsSize = 0;
    if (minipsd_reader_workspace_size(&wsSize) != MINIPSD_OK) {
        if (errorOut) {
            *errorOut = QStringLiteral("minipsd_reader_workspace_size failed.");
        }
        return out;
    }
    std::vector<uint64_t> ws((wsSize + 7u) / 8u, 0);

    minipsd_reader *reader = nullptr;
    minipsd_info info = {};
    const int initRc = minipsd_reader_init(
        &reader,
        bytes.constData(),
        static_cast<size_t>(bytes.size()),
        ws.data(),
        wsSize,
        nullptr,
        &info);
    if (initRc != MINIPSD_OK || !reader) {
        if (errorOut) {
            *errorOut = QStringLiteral("minipsd_reader_init failed (%1): %2")
                            .arg(initRc)
                            .arg(QString::fromLatin1(minipsd_error_string(initRc)));
        }
        return out;
    }

    out.width = static_cast<int>(info.width);
    out.height = static_cast<int>(info.height);
    out.layerCount = static_cast<int>(info.layer_count);
    out.dpi = info.dpi;

    minipsd_layer_view lv = {};
    while (true) {
        const int nextRc = minipsd_reader_next_layer(reader, &lv);
        if (nextRc == MINIPSD_MORE) {
            char nameBuf[512] = {};
            if (minipsd_layer_name(&lv, nameBuf, sizeof(nameBuf), nullptr) == MINIPSD_OK) {
                out.layerNames.append(QString::fromUtf8(nameBuf));
            } else {
                out.layerNames.append(QString());
            }
        } else if (nextRc == MINIPSD_OK) {
            break;
        } else {
            if (errorOut) {
                *errorOut = QStringLiteral("minipsd_reader_next_layer failed (%1).").arg(nextRc);
            }
            return out;
        }
    }

    out.valid = (out.width > 0 && out.height > 0);
    return out;
}
