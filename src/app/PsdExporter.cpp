#include "PsdExporter.h"
#include "core/color/ColorManager.h"
#include "../render3d/WicImageCodec.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define MINIPSD_IMPLEMENTATION
#include "minipsd.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <QBuffer>
#include <QByteArray>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <cstring>
#include <vector>
#include <zlib.h>

namespace
{

int psdWriteToQFile(void *user, const void *data, size_t size)
{
    auto *dev = static_cast<QIODevice *>(user);
    if (!dev || !data) {
        return 0;
    }
    const qint64 written = dev->write(static_cast<const char *>(data), static_cast<qint64>(size));
    return (written == static_cast<qint64>(size)) ? 1 : 0;
}

int psdZlibDeflate(void * /*user*/, const uint8_t *src, size_t src_size, uint8_t *dst, size_t *dst_size)
{
    if (!src || !dst || !dst_size) {
        return 1;
    }
    uLongf destLen = static_cast<uLongf>(*dst_size);
    const int rc = compress2(dst, &destLen, src, static_cast<uLong>(src_size), 6);
    if (rc != Z_OK) {
        return 1;
    }
    *dst_size = static_cast<size_t>(destLen);
    return 0;
}

int psdZlibInflate(void * /*user*/, const uint8_t *src, size_t src_size, uint8_t *dst, size_t dst_size)
{
    if (!src || !dst) {
        return 1;
    }
    uLongf destLen = static_cast<uLongf>(dst_size);
    const int rc = uncompress(dst, &destLen, src, static_cast<uLong>(src_size));
    return (rc == Z_OK && static_cast<size_t>(destLen) == dst_size) ? 0 : 1;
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

std::vector<uint8_t> toTightGray8(const QImage &src, int widthPx, int heightPx)
{
    std::vector<uint8_t> tight(static_cast<size_t>(widthPx) * static_cast<size_t>(heightPx), 255u);
    if (src.isNull()) {
        return tight;
    }
    QImage working = src;
    if (working.width() != widthPx || working.height() != heightPx) {
        working = working.scaled(widthPx, heightPx, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (working.format() != QImage::Format_Grayscale8) {
        working = working.convertToFormat(QImage::Format_Grayscale8);
    }
    for (int y = 0; y < heightPx; ++y) {
        std::memcpy(
            tight.data() + static_cast<size_t>(y) * static_cast<size_t>(widthPx),
            working.constScanLine(y),
            static_cast<size_t>(widthPx));
    }
    return tight;
}

QString saveImageToBlob(const QImage &img, const QString &blobsRoot, const QString &prefix)
{
    if (img.isNull() || blobsRoot.isEmpty()) {
        return QString();
    }
    QByteArray pngBytes;
    if (!Render3D::WicImageCodec::encodePng(img, &pngBytes) || pngBytes.isEmpty()) {
        return QString();
    }
    const QString sha = QString::fromLatin1(QCryptographicHash::hash(pngBytes, QCryptographicHash::Sha256).toHex()).left(20);
    const QString relName = QStringLiteral("%1_%2.png").arg(prefix, sha);
    QDir().mkpath(blobsRoot);
    const QString absPath = QDir(blobsRoot).filePath(relName);
    if (!QFileInfo::exists(absPath)) {
        QSaveFile f(absPath);
        if (!f.open(QIODevice::WriteOnly)
            || f.write(pngBytes) != pngBytes.size()
            || !f.commit()) {
            return QString();
        }
    }
    return relName;
}

QString colorModeDisplayName(uint16_t mode)
{
    switch (mode) {
    case MINIPSD_MODE_BITMAP:       return QStringLiteral("Bitmap");
    case MINIPSD_MODE_GREY:         return QStringLiteral("Grayscale");
    case MINIPSD_MODE_INDEXED:      return QStringLiteral("Indexed");
    case MINIPSD_MODE_RGB:          return QStringLiteral("RGB");
    case MINIPSD_MODE_CMYK:         return QStringLiteral("CMYK");
    case MINIPSD_MODE_MULTICHANNEL: return QStringLiteral("Multichannel");
    case MINIPSD_MODE_DUOTONE:      return QStringLiteral("Duotone");
    case MINIPSD_MODE_LAB:          return QStringLiteral("Lab");
    default:                        return QStringLiteral("Mode(%1)").arg(mode);
    }
}

QImage convertDecodedToRgbaImage(
    const uint8_t *rawData,
    int w,
    int h,
    uint16_t colorMode,
    uint16_t depth,
    unsigned planes,
    const QByteArray &iccBytes)
{
    if (!rawData || w <= 0 || h <= 0) {
        return QImage();
    }
    const bool is16 = (depth == 16);
    const uint16_t *raw16 = reinterpret_cast<const uint16_t *>(rawData);
    auto readCh8 = [&](size_t pixelIdx, unsigned ch) -> uint8_t {
        if (is16) {
            return static_cast<uint8_t>(raw16[pixelIdx * planes + ch] >> 8);
        }
        return rawData[pixelIdx * planes + ch];
    };

    if (colorMode == MINIPSD_MODE_CMYK && planes >= 4) {
        /* PSD stores CMYK channels inverted (255 = no ink, 0 = full ink). Invert before LittleCMS! */
        QImage cmykImg(w, h, QImage::Format_CMYK8888);
        QVector<uint8_t> alphaPlane(static_cast<qsizetype>(w) * h, 255u);
        for (int y = 0; y < h; ++y) {
            uchar *dst = cmykImg.scanLine(y);
            for (int x = 0; x < w; ++x) {
                const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                dst[x * 4 + 0] = static_cast<uchar>(255u - readCh8(idx, 0));
                dst[x * 4 + 1] = static_cast<uchar>(255u - readCh8(idx, 1));
                dst[x * 4 + 2] = static_cast<uchar>(255u - readCh8(idx, 2));
                dst[x * 4 + 3] = static_cast<uchar>(255u - readCh8(idx, 3));
                if (planes >= 5) {
                    alphaPlane[static_cast<qsizetype>(idx)] = readCh8(idx, 4);
                }
            }
        }
        QImage srgb = ColorManager::cmykToSrgb(cmykImg, iccBytes);
        if (srgb.format() != QImage::Format_RGBA8888) {
            srgb = srgb.convertToFormat(QImage::Format_RGBA8888);
        }
        if (planes >= 5) {
            for (int y = 0; y < h; ++y) {
                uchar *row = srgb.scanLine(y);
                for (int x = 0; x < w; ++x) {
                    row[x * 4 + 3] = alphaPlane[static_cast<qsizetype>(y) * w + x];
                }
            }
        }
        return srgb;
    }

    QImage out(w, h, QImage::Format_RGBA8888);
    for (int y = 0; y < h; ++y) {
        uchar *dst = out.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (colorMode == MINIPSD_MODE_GREY || colorMode == MINIPSD_MODE_DUOTONE) {
                const uint8_t g = readCh8(idx, 0);
                const uint8_t a = (planes >= 2) ? readCh8(idx, 1) : 255u;
                dst[x * 4 + 0] = g;
                dst[x * 4 + 1] = g;
                dst[x * 4 + 2] = g;
                dst[x * 4 + 3] = a;
            } else {
                dst[x * 4 + 0] = (planes >= 1) ? readCh8(idx, 0) : 0u;
                dst[x * 4 + 1] = (planes >= 2) ? readCh8(idx, 1) : dst[x * 4 + 0];
                dst[x * 4 + 2] = (planes >= 3) ? readCh8(idx, 2) : dst[x * 4 + 0];
                dst[x * 4 + 3] = (planes >= 4) ? readCh8(idx, 3) : 255u;
            }
        }
    }
    return out;
}

QImage placeSubImageOnCanvas(const QImage &sub, int canvasW, int canvasH, int left, int top)
{
    if (sub.isNull()) {
        QImage blank(canvasW, canvasH, QImage::Format_RGBA8888);
        blank.fill(Qt::transparent);
        return blank;
    }
    if (left == 0 && top == 0 && sub.width() == canvasW && sub.height() == canvasH) {
        return sub;
    }
    QImage canvas(canvasW, canvasH, QImage::Format_RGBA8888);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(left, top, sub);
    p.end();
    return canvas;
}

QImage renderSingleLayerIsolated(
    const PageNode &page,
    int layerIndex,
    int widthPx,
    int heightPx,
    const PageRenderOptions &baseOpts)
{
    PageNode isolated = page;
    isolated.layerGroups.clear();
    isolated.looseStrokes.clear();
    isolated.looseBalloons.clear();
    if (layerIndex < 0 || layerIndex >= isolated.layers.size()) {
        QImage empty(widthPx, heightPx, QImage::Format_ARGB32);
        empty.fill(Qt::transparent);
        return empty;
    }
    const QString targetId = isolated.layers[layerIndex].id;
    const QString targetName = isolated.layers[layerIndex].name;
    const bool isDialogueLayer = targetName.compare(QLatin1String("Dialogue"), Qt::CaseInsensitive) == 0
        || targetName.compare(QLatin1String("Balloons"), Qt::CaseInsensitive) == 0;
    const bool isToneLayer = targetName.compare(QLatin1String("Tone"), Qt::CaseInsensitive) == 0
        || targetName.compare(QLatin1String("Screentone"), Qt::CaseInsensitive) == 0;
    const bool is3DStageLayer = targetName.compare(QLatin1String("3D Stage"), Qt::CaseInsensitive) == 0
        || targetName.compare(QLatin1String("3D"), Qt::CaseInsensitive) == 0;
    const bool is3DToneLayer = targetName.compare(QLatin1String("3D Tone"), Qt::CaseInsensitive) == 0;
    const bool is3DInkLayer = targetName.compare(QLatin1String("3D Ink"), Qt::CaseInsensitive) == 0;

    for (PanelNode &pn : isolated.panels) {
        QList<SpeechBalloonNode> keepBalloons;
        for (const SpeechBalloonNode &bal : pn.balloons) {
            const bool belongsHere = (!bal.layerId.isEmpty() && bal.layerId == targetId)
                || (bal.layerId.isEmpty() && isDialogueLayer);
            if (belongsHere) {
                keepBalloons.append(bal);
            }
        }
        pn.balloons = std::move(keepBalloons);
    }

    for (int i = 0; i < isolated.layers.size(); ++i) {
        isolated.layers[i].layerGroupId.clear();
        isolated.layers[i].visible = (i == layerIndex);
        if (i == layerIndex) {
            isolated.layers[i].opacity = 1.0;
            isolated.layers[i].blendMode = LayerBlendMode::Normal;
            isolated.layers[i].clipped = false;
            isolated.layers[i].maskBlobId.clear(); // mask exported separately in PSD mask channel!
        }
    }

    QImage img(widthPx, heightPx, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    PageRenderOptions opts = baseOpts;
    unsigned int mask = PageLayerManualArt;
    if (isDialogueLayer || !isolated.panels.isEmpty()) {
        bool anyBalloonKept = false;
        for (const PanelNode &pn : isolated.panels) {
            if (!pn.balloons.isEmpty()) { anyBalloonKept = true; break; }
        }
        if (anyBalloonKept) mask |= PageLayerBalloons;
    }
    if (isToneLayer || is3DStageLayer || is3DToneLayer) {
        mask |= PageLayerToneAnd3D;
    }
    if (is3DStageLayer || is3DInkLayer) {
        mask |= PageLayer3DInk;
    }
    opts.layerMask = mask;
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    PageRenderer::renderPage(painter, isolated, QRectF(0.0, 0.0, widthPx, heightPx), opts);
    painter.end();
    return img;
}

} // namespace

void PsdExporter::blendModeToPsdKey(LayerBlendMode mode, char outKey[4])
{
    const char *k = "norm";
    switch (mode) {
    case LayerBlendMode::Normal:     k = "norm"; break;
    case LayerBlendMode::Multiply:   k = "mul "; break;
    case LayerBlendMode::Screen:     k = "scrn"; break;
    case LayerBlendMode::Overlay:    k = "over"; break;
    case LayerBlendMode::Darken:     k = "dark"; break;
    case LayerBlendMode::Lighten:    k = "lite"; break;
    case LayerBlendMode::ColorDodge: k = "div "; break;
    case LayerBlendMode::ColorBurn:  k = "idiv"; break;
    case LayerBlendMode::HardLight:  k = "hLit"; break;
    case LayerBlendMode::SoftLight:  k = "sLit"; break;
    case LayerBlendMode::Difference: k = "diff"; break;
    case LayerBlendMode::Exclusion:  k = "smud"; break;
    }
    std::memcpy(outKey, k, 4);
}

LayerBlendMode PsdExporter::psdKeyToBlendMode(const char key[4], bool *exactMatchOut)
{
    if (exactMatchOut) *exactMatchOut = true;
    auto eq = [&](const char *tag) { return std::memcmp(key, tag, 4) == 0; };
    if (eq("norm") || eq("pass") || (key[0] == 0 && key[1] == 0 && key[2] == 0 && key[3] == 0)) return LayerBlendMode::Normal;
    if (eq("mul ")) return LayerBlendMode::Multiply;
    if (eq("scrn")) return LayerBlendMode::Screen;
    if (eq("over")) return LayerBlendMode::Overlay;
    if (eq("dark")) return LayerBlendMode::Darken;
    if (eq("lite")) return LayerBlendMode::Lighten;
    if (eq("div ")) return LayerBlendMode::ColorDodge;
    if (eq("idiv")) return LayerBlendMode::ColorBurn;
    if (eq("hLit")) return LayerBlendMode::HardLight;
    if (eq("sLit")) return LayerBlendMode::SoftLight;
    if (eq("diff")) return LayerBlendMode::Difference;
    if (eq("smud")) return LayerBlendMode::Exclusion;
    if (exactMatchOut) *exactMatchOut = false;
    return LayerBlendMode::Normal;
}

bool PsdExporter::writeLayeredPsd(
    int widthPx,
    int heightPx,
    double dpi,
    const QList<PsdLayerInput> &layersBottomFirst,
    const QString &filePath,
    QString *errorOut,
    bool useZipCompression,
    const QImage &compositeOverride,
    const QByteArray &iccProfile)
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

    const QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to open PSD for writing: %1").arg(filePath);
        }
        return false;
    }

    const size_t layerCnt = static_cast<size_t>(layersBottomFirst.size());
    std::vector<QByteArray> utf8Names(layerCnt);
    std::vector<std::vector<uint8_t>> pixelStorage(layerCnt);
    std::vector<std::vector<uint8_t>> maskStorage(layerCnt);
    std::vector<minipsd_mask> cMasks(layerCnt);
    std::vector<minipsd_layer> cLayers(layerCnt);

    const int comp = useZipCompression ? MINIPSD_ZIP : MINIPSD_RLE;

    for (size_t i = 0; i < layerCnt; ++i) {
        const PsdLayerInput &in = layersBottomFirst[static_cast<int>(i)];
        utf8Names[i] = in.name.toUtf8();

        minipsd_layer &cl = cLayers[i];
        cl = {};
        cl.name = utf8Names[i].constData();
        cl.opacity = in.opacity;
        cl.hidden = in.hidden ? 1 : 0;
        cl.clipping = in.clipped ? 1 : 0;
        cl.section_divider_type = in.sectionDividerType;
        std::memcpy(cl.blend_mode, in.blendMode, 4);
        cl.compression = comp;

        if (in.sectionDividerType != MINIPSD_SECTION_LAYER) {
            /* Group header or group end marker has empty rectangle and no pixel payload */
            cl.pixels = nullptr;
            cl.top = cl.left = cl.bottom = cl.right = 0;
            cl.flags = 0x18; // pixel data irrelevant
        } else {
            pixelStorage[i] = toTightStraightRgba(in.image, widthPx, heightPx);
            cl.pixels = pixelStorage[i].data();
            cl.top = 0;
            cl.left = 0;
            cl.bottom = heightPx;
            cl.right = widthPx;
            cl.flags = in.lockTransparency ? 0x01 : 0x00;
        }

        if (!in.maskImage.isNull() && in.sectionDividerType == MINIPSD_SECTION_LAYER) {
            maskStorage[i] = toTightGray8(in.maskImage, widthPx, heightPx);
            minipsd_mask &m = cMasks[i];
            m = {};
            m.top = 0;
            m.left = 0;
            m.bottom = heightPx;
            m.right = widthPx;
            m.default_color = 255;
            m.flags = 0;
            m.pixels = maskStorage[i].data();
            cl.mask = &cMasks[i];
        }
    }

    std::vector<uint8_t> compStorage;
    minipsd_doc doc = {};
    doc.width = static_cast<uint32_t>(widthPx);
    doc.height = static_cast<uint32_t>(heightPx);
    doc.dpi = std::clamp(dpi, 72.0, 2400.0);
    doc.layers = cLayers.data();
    doc.layer_count = layerCnt;
    doc.compression = comp;
    doc.depth = 8;
    doc.format = MINIPSD_PSD;
    doc.color_mode = MINIPSD_MODE_RGB;

    if (!compositeOverride.isNull()) {
        compStorage = toTightStraightRgba(compositeOverride, widthPx, heightPx);
        doc.composite = compStorage.data();
        doc.composite_alpha = 1;
    }

    const QByteArray iccToUse = iccProfile.isEmpty() ? ColorManager::builtinSrgbProfileBytes() : iccProfile;
    if (!iccToUse.isEmpty()) {
        doc.icc = reinterpret_cast<const uint8_t *>(iccToUse.constData());
        doc.icc_size = static_cast<size_t>(iccToUse.size());
    }

    minipsd_write_opts wopts = {};
    if (useZipCompression) {
        wopts.deflate = &psdZlibDeflate;
    }

    const int rc = minipsd_write(&doc, useZipCompression ? &wopts : nullptr, &psdWriteToQFile, &file);

    if (rc != MINIPSD_OK) {
        file.cancelWriting();
        if (errorOut) {
            *errorOut = QStringLiteral("minipsd_write failed (%1): %2")
                            .arg(rc)
                            .arg(QString::fromLatin1(minipsd_error_string(rc)));
        }
        return false;
    }
    if (!file.commit()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to commit PSD file: %1").arg(filePath);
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

    QImage compImg(widthPx, heightPx, QImage::Format_ARGB32);
    compImg.fill(Qt::white);
    {
        QPainter cp(&compImg);
        cp.setRenderHint(QPainter::Antialiasing, true);
        PageRenderer::renderPage(cp, page, pageRect, baseOpts);
    }

    return writeLayeredPsd(widthPx, heightPx, dpi, layers, filePath, errorOut, false, compImg);
}

bool PsdExporter::exportDocumentLayerStack(
    const PageNode &page,
    int widthPx,
    int heightPx,
    double dpi,
    const PageRenderOptions &baseOpts,
    const QString &filePath,
    bool useZipCompression,
    QString *errorOut)
{
    if (page.layers.isEmpty()) {
        return exportLayeredPage(page, widthPx, heightPx, dpi, baseOpts, filePath, errorOut);
    }

    QList<PsdLayerInput> out;
    const QRectF pageRect(0.0, 0.0, static_cast<qreal>(widthPx), static_cast<qreal>(heightPx));

    /* Bottom paper base */
    {
        QImage paperImg(widthPx, heightPx, QImage::Format_ARGB32);
        paperImg.fill(Qt::white);
        PsdLayerInput paper;
        paper.name = QStringLiteral("Paper");
        paper.image = std::move(paperImg);
        out.append(std::move(paper));
    }

    auto makeLayerInput = [&](int layerIdx) -> PsdLayerInput {
        const LayerNode &L = page.layers[layerIdx];
        PsdLayerInput item;
        item.name = L.name.isEmpty() ? QStringLiteral("Layer %1").arg(layerIdx + 1) : L.name;
        item.image = renderSingleLayerIsolated(page, layerIdx, widthPx, heightPx, baseOpts);
        item.opacity = static_cast<quint8>(qBound(0, qRound(L.opacity * 255.0), 255));
        item.hidden = !L.visible;
        item.clipped = L.clipped;
        item.lockTransparency = L.lockTransparency;
        blendModeToPsdKey(L.blendMode, item.blendMode);
        if (!L.maskBlobId.trimmed().isEmpty()) {
            QString maskPath = L.maskBlobId;
            if (!QFileInfo::exists(maskPath) && !baseOpts.blobsRootPath.isEmpty()) {
                maskPath = QDir(baseOpts.blobsRootPath).filePath(L.maskBlobId);
            }
            if (QFileInfo::exists(maskPath)) {
                item.maskImage = Render3D::WicImageCodec::loadFromFile(maskPath);
            }
        }
        return item;
    };

    /* Recursively emit groups (bottom-first PSD convention: GROUP_END -> children -> GROUP top record) */
    QSet<QString> emittedGroups;
    std::function<void(const QString &)> emitGroupRecursive = [&](const QString &groupId) {
        if (emittedGroups.contains(groupId)) return;
        emittedGroups.insert(groupId);
        const LayerGroup *grp = nullptr;
        for (const LayerGroup &g : page.layerGroups) {
            if (g.id == groupId) { grp = &g; break; }
        }
        if (!grp) return;

        PsdLayerInput endRec;
        endRec.name = QStringLiteral("</Layer group>");
        endRec.sectionDividerType = MINIPSD_SECTION_GROUP_END;
        endRec.opacity = 255;
        out.append(std::move(endRec));

        /* Nested child groups first if any */
        for (const LayerGroup &cg : page.layerGroups) {
            if (cg.parentGroupId == groupId) {
                emitGroupRecursive(cg.id);
            }
        }
        /* Child layers belonging to this group */
        for (int li = 0; li < page.layers.size(); ++li) {
            if (page.layers[li].layerGroupId == groupId) {
                out.append(makeLayerInput(li));
            }
        }

        PsdLayerInput topRec;
        topRec.name = grp->name.isEmpty() ? QStringLiteral("Group") : grp->name;
        topRec.sectionDividerType = grp->collapsed ? MINIPSD_SECTION_GROUP_CLOSED : MINIPSD_SECTION_GROUP;
        topRec.opacity = static_cast<quint8>(qBound(0, qRound(grp->opacity * 255.0), 255));
        topRec.hidden = !grp->visible;
        if (grp->blendMode == LayerBlendMode::Normal) {
            std::memcpy(topRec.blendMode, "pass", 4);
        } else {
            blendModeToPsdKey(grp->blendMode, topRec.blendMode);
        }
        out.append(std::move(topRec));
    };

    for (int li = 0; li < page.layers.size(); ++li) {
        const LayerNode &L = page.layers[li];
        if (L.layerGroupId.isEmpty()) {
            out.append(makeLayerInput(li));
        } else {
            /* Walk up to outermost ancestor group; if missing/orphan, emit layer at root */
            QString topGroup = L.layerGroupId;
            bool foundTop = false;
            int guard = 0;
            while (guard++ < 32) {
                const LayerGroup *curG = nullptr;
                for (const LayerGroup &g : page.layerGroups) {
                    if (g.id == topGroup) { curG = &g; break; }
                }
                if (!curG) {
                    foundTop = false;
                    break;
                }
                foundTop = true;
                if (curG->parentGroupId.isEmpty()) break;
                topGroup = curG->parentGroupId;
            }
            if (!foundTop) {
                out.append(makeLayerInput(li));
            } else {
                emitGroupRecursive(topGroup);
            }
        }
    }

    /* Also emit any empty groups */
    for (const LayerGroup &g : page.layerGroups) {
        if (g.parentGroupId.isEmpty() && !emittedGroups.contains(g.id)) {
            emitGroupRecursive(g.id);
        }
    }

    /* Panel frames overlay layer on top */
    {
        QImage frameImg(widthPx, heightPx, QImage::Format_ARGB32);
        frameImg.fill(Qt::transparent);
        PageRenderOptions fOpts = baseOpts;
        fOpts.layerMask = PageLayerPanelFrames;
        QPainter fp(&frameImg);
        fp.setRenderHint(QPainter::Antialiasing, true);
        PageRenderer::renderPage(fp, page, pageRect, fOpts);
        fp.end();
        PsdLayerInput frames;
        frames.name = QStringLiteral("Panel Frames");
        frames.image = std::move(frameImg);
        out.append(std::move(frames));
    }

    QImage compImg(widthPx, heightPx, QImage::Format_ARGB32);
    compImg.fill(Qt::white);
    {
        QPainter cp(&compImg);
        cp.setRenderHint(QPainter::Antialiasing, true);
        PageRenderer::renderPage(cp, page, pageRect, baseOpts);
    }

    return writeLayeredPsd(widthPx, heightPx, dpi, out, filePath, errorOut, useZipCompression, compImg);
}

PsdImportResult PsdExporter::importPsdToPage(
    const QString &filePath,
    const QString &blobsRoot,
    PageNode &outPage)
{
    PsdImportResult res;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        res.errorMessage = QStringLiteral("Cannot open PSD file: %1").arg(filePath);
        return res;
    }
    const QByteArray bytes = file.readAll();
    file.close();

    size_t wsSize = 0;
    if (minipsd_reader_workspace_size(&wsSize) != MINIPSD_OK) {
        res.errorMessage = QStringLiteral("minipsd_reader_workspace_size failed.");
        return res;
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
        res.errorMessage = QStringLiteral("Invalid PSD (%1): %2")
            .arg(initRc).arg(QString::fromLatin1(minipsd_error_string(initRc)));
        return res;
    }

    res.width = static_cast<int>(info.width);
    res.height = static_cast<int>(info.height);
    res.dpi = info.dpi > 1.0 ? info.dpi : 300.0;
    res.bitDepth = static_cast<int>(info.depth);
    res.colorModeName = colorModeDisplayName(info.color_mode);

    QByteArray iccBytes;
    if (info.icc.data && info.icc.size > 0) {
        iccBytes = QByteArray(reinterpret_cast<const char *>(info.icc.data), static_cast<qsizetype>(info.icc.size));
    }
    if (info.color_mode == MINIPSD_MODE_CMYK) {
        res.report.append(QStringLiteral("Converted CMYK PSD (%1-bit) to sRGB via LittleCMS (%2).")
            .arg(info.depth)
            .arg(iccBytes.isEmpty() ? QStringLiteral("default SWOP ICC") : ColorManager::describeIccProfile(iccBytes)));
    } else if (info.depth == 16) {
        res.report.append(QStringLiteral("Imported 16-bit %1 PSD (tonemapped to 8-bit sRGB working layers).").arg(res.colorModeName));
    }

    /* Collect all layer records bottom-first */
    std::vector<minipsd_layer_view> views;
    std::vector<QString> viewNames;
    while (true) {
        minipsd_layer_view lv = {};
        const int nextRc = minipsd_reader_next_layer(reader, &lv);
        if (nextRc == MINIPSD_MORE) {
            char nameBuf[512] = {};
            QString nm;
            if (minipsd_layer_name(&lv, nameBuf, sizeof(nameBuf), nullptr) == MINIPSD_OK) {
                nm = QString::fromUtf8(nameBuf);
            }
            views.push_back(lv);
            viewNames.push_back(nm);
        } else if (nextRc == MINIPSD_OK) {
            break;
        } else {
            res.errorMessage = QStringLiteral("Failed reading PSD layer records (%1).").arg(nextRc);
            return res;
        }
    }

    const bool depthSupportedForLayers = (info.depth == 8 || info.depth == 16)
        && (info.color_mode == MINIPSD_MODE_RGB || info.color_mode == MINIPSD_MODE_GREY || info.color_mode == MINIPSD_MODE_CMYK);
    const unsigned sampleBytes = (info.depth == 16) ? 2u : 1u;
    const unsigned planes = std::min<unsigned>(MINIPSD_PLANES, static_cast<unsigned>(info.color_channels + 1));

    outPage.layers.clear();
    outPage.layerGroups.clear();
    if (outPage.panels.isEmpty()) {
        PanelNode fullPanel;
        fullPanel.id = QStringLiteral("psd-panel-1");
        fullPanel.label = QStringLiteral("Imported PSD");
        fullPanel.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        outPage.panels.append(fullPanel);
    }

    /* Walk top-to-bottom to match PSD group hierarchy cleanly (GROUP top opens a group, GROUP_END closes it) */
    QStringList groupStack;
    struct PendingLayer
    {
        LayerNode node;
    };
    QList<PendingLayer> topDownLayers;
    QList<LayerGroup> discoveredGroups;

    if (depthSupportedForLayers && !views.empty()) {
        for (int vi = static_cast<int>(views.size()) - 1; vi >= 0; --vi) {
            const minipsd_layer_view &lv = views[static_cast<size_t>(vi)];
            const QString &nm = viewNames[static_cast<size_t>(vi)];

            if (lv.section_divider_type == MINIPSD_SECTION_GROUP
                || lv.section_divider_type == MINIPSD_SECTION_GROUP_CLOSED) {
                LayerGroup g;
                g.id = QStringLiteral("psd-grp-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
                g.name = nm.isEmpty() ? QStringLiteral("Group %1").arg(discoveredGroups.size() + 1) : nm;
                g.visible = (lv.hidden == 0);
                g.opacity = static_cast<qreal>(lv.opacity) / 255.0;
                g.collapsed = (lv.section_divider_type == MINIPSD_SECTION_GROUP_CLOSED);
                g.blendMode = psdKeyToBlendMode(lv.blend_mode);
                /* Recover group blend mode from 'lsct'/'luni' additional block when present */
                {
                    size_t gbpos = 0;
                    minipsd_block gblk = {};
                    while (minipsd_layer_next_block(&lv, &gbpos, &gblk) == MINIPSD_MORE) {
                        if (std::memcmp(gblk.key, "lsct", 4) == 0 && gblk.data.data && gblk.data.size >= 12) {
                            const uint8_t *bd = gblk.data.data;
                            if (std::memcmp(bd + 4, "8BIM", 4) == 0) {
                                char lsctMode[4];
                                std::memcpy(lsctMode, bd + 8, 4);
                                g.blendMode = psdKeyToBlendMode(lsctMode);
                            }
                        }
                    }
                }
                g.parentGroupId = groupStack.isEmpty() ? QString() : groupStack.last();
                discoveredGroups.append(g);
                groupStack.append(g.id);
                ++res.importedGroupCount;
                continue;
            }
            if (lv.section_divider_type == MINIPSD_SECTION_GROUP_END) {
                if (!groupStack.isEmpty()) {
                    groupStack.removeLast();
                }
                continue;
            }

            /* Scan additional blocks for unsupported Photoshop features */
            size_t bpos = 0;
            minipsd_block blk = {};
            while (minipsd_layer_next_block(&lv, &bpos, &blk) == MINIPSD_MORE) {
                const QString k = QString::fromLatin1(blk.key, 4);
                if (k == QLatin1String("TySh") || k == QLatin1String("lfx2") || k == QLatin1String("SoLd")
                    || k == QLatin1String("curv") || k == QLatin1String("levl") || k == QLatin1String("hue2")) {
                    res.report.append(QStringLiteral("Layer '%1': Photoshop block '%2' imported as raster pixels (live edit unsupported).")
                        .arg(nm, k));
                }
            }

            const int lw = static_cast<int>(lv.right - lv.left);
            const int lh = static_cast<int>(lv.bottom - lv.top);
            QImage fullCanvasImg(res.width, res.height, QImage::Format_RGBA8888);
            fullCanvasImg.fill(Qt::transparent);

            if (lw > 0 && lh > 0) {
                const size_t rowStride = static_cast<size_t>(lw) * planes * sampleBytes;
                std::vector<uint8_t> decoded(rowStride * static_cast<size_t>(lh), 0);
                std::vector<uint8_t> scratch(static_cast<size_t>(lw) * static_cast<size_t>(lh) * sampleBytes, 0);

                minipsd_target tgt = {};
                minipsd_target_interleaved(&tgt, decoded.data(), rowStride, planes, static_cast<int>(info.depth));
                minipsd_decode_opts dopts = {};
                dopts.depth = static_cast<int>(info.depth);
                dopts.inflate = &psdZlibInflate;
                dopts.scratch = scratch.data();
                dopts.scratch_size = scratch.size();

                const int drc = minipsd_decode_layer(reader, &lv, &tgt, &dopts);
                if (drc == MINIPSD_OK) {
                    const QImage sub = convertDecodedToRgbaImage(decoded.data(), lw, lh, info.color_mode, info.depth, planes, iccBytes);
                    fullCanvasImg = placeSubImageOnCanvas(sub, res.width, res.height, lv.left, lv.top);
                } else {
                    res.report.append(QStringLiteral("Layer '%1': decode warning (%2).")
                        .arg(nm, QString::fromLatin1(minipsd_error_string(drc))));
                }
            }

            LayerNode ln;
            ln.id = QStringLiteral("psd-layer-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(10);
            ln.name = nm.isEmpty() ? QStringLiteral("Layer %1").arg(vi + 1) : nm;
            ln.visible = (lv.hidden == 0);
            ln.opacity = static_cast<qreal>(lv.opacity) / 255.0;
            bool exactBlend = true;
            ln.blendMode = psdKeyToBlendMode(lv.blend_mode, &exactBlend);
            if (!exactBlend) {
                res.report.append(QStringLiteral("Layer '%1': blend mode '%2' mapped to Normal.")
                    .arg(ln.name, QString::fromLatin1(lv.blend_mode, 4)));
            }
            ln.clipped = (lv.clipping != 0);
            ln.lockTransparency = ((lv.flags & 0x01) != 0);
            ln.layerGroupId = groupStack.isEmpty() ? QString() : groupStack.last();
            ln.rasterImagePath = saveImageToBlob(fullCanvasImg, blobsRoot, QStringLiteral("psd_layer"));

            /* Decode optional non-destructive layer mask (respect flags 0x01 relative, 0x02 disabled, 0x04 invert) */
            if (lv.has_mask && ((lv.mask.flags & 0x02) == 0)) {
                const bool relToLayer = ((lv.mask.flags & 0x01) != 0);
                const bool invertMask = ((lv.mask.flags & 0x04) != 0);
                const int mLeft = relToLayer ? (lv.left + lv.mask.left) : lv.mask.left;
                const int mTop = relToLayer ? (lv.top + lv.mask.top) : lv.mask.top;
                const int mw = static_cast<int>(lv.mask.right - lv.mask.left);
                const int mh = static_cast<int>(lv.mask.bottom - lv.mask.top);
                const uchar defCol = invertMask ? static_cast<uchar>(255 - lv.mask.default_color) : lv.mask.default_color;
                QImage maskFull(res.width, res.height, QImage::Format_Grayscale8);
                maskFull.fill(defCol);
                if (mw > 0 && mh > 0) {
                    std::vector<uint8_t> mRaw(static_cast<size_t>(mw) * static_cast<size_t>(mh) * sampleBytes, 255u);
                    std::vector<uint8_t> mScratch(mRaw.size(), 0);
                    minipsd_plane mp = {};
                    mp.data = mRaw.data();
                    mp.pixel_step = static_cast<ptrdiff_t>(sampleBytes);
                    mp.row_step = static_cast<ptrdiff_t>(static_cast<size_t>(mw) * sampleBytes);
                    minipsd_decode_opts mopts = {};
                    mopts.depth = static_cast<int>(info.depth);
                    mopts.inflate = &psdZlibInflate;
                    mopts.scratch = mScratch.data();
                    mopts.scratch_size = mScratch.size();
                    if (minipsd_decode_mask(reader, &lv, &mp, &mopts) == MINIPSD_OK) {
                        QImage mSub(mw, mh, QImage::Format_Grayscale8);
                        const uint16_t *m16 = reinterpret_cast<const uint16_t *>(mRaw.data());
                        for (int y = 0; y < mh; ++y) {
                            uchar *dst = mSub.scanLine(y);
                            for (int x = 0; x < mw; ++x) {
                                const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(mw) + static_cast<size_t>(x);
                                uchar v = (info.depth == 16) ? static_cast<uchar>(m16[idx] >> 8) : mRaw[idx];
                                dst[x] = invertMask ? static_cast<uchar>(255 - v) : v;
                            }
                        }
                        QPainter mpainter(&maskFull);
                        mpainter.drawImage(mLeft, mTop, mSub);
                        mpainter.end();
                    }
                }
                ln.maskBlobId = saveImageToBlob(maskFull, blobsRoot, QStringLiteral("psd_mask"));
                ++res.importedMaskCount;
            }

            topDownLayers.append(PendingLayer{ln});
            ++res.importedLayerCount;
        }
    }

    /* Reverse top-down list into bottom-first PageNode::layers order */
    for (int i = static_cast<int>(topDownLayers.size()) - 1; i >= 0; --i) {
        topDownLayers[i].node.sortOrder = static_cast<int>(outPage.layers.size());
        outPage.layers.append(topDownLayers[i].node);
    }
    outPage.layerGroups = discoveredGroups;

    /* Composite fallback for flat PSDs or unsupported layer modes */
    if (outPage.layers.isEmpty() && depthSupportedForLayers) {
        const size_t rowStride = static_cast<size_t>(res.width) * planes * sampleBytes;
        std::vector<uint8_t> compBuf(rowStride * static_cast<size_t>(res.height), 0);
        minipsd_target tgt = {};
        minipsd_target_interleaved(&tgt, compBuf.data(), rowStride, planes, static_cast<int>(info.depth));
        minipsd_decode_opts copts = {};
        copts.depth = static_cast<int>(info.depth);
        if (minipsd_decode_composite(reader, &tgt, &copts) == MINIPSD_OK) {
            const QImage compImg = convertDecodedToRgbaImage(compBuf.data(), res.width, res.height, info.color_mode, info.depth, planes, iccBytes);
            LayerNode compLayer;
            compLayer.id = QStringLiteral("psd-composite");
            compLayer.name = QStringLiteral("Composite");
            compLayer.visible = true;
            compLayer.rasterImagePath = saveImageToBlob(compImg, blobsRoot, QStringLiteral("psd_comp"));
            outPage.layers.append(compLayer);
            res.importedLayerCount = 1;
            res.usedCompositeFallback = true;
            res.report.append(QStringLiteral("Flat PSD imported via composite image fallback."));
        }
    }

    res.success = (res.width > 0 && res.height > 0 && res.importedLayerCount > 0);
    if (!res.success && res.errorMessage.isEmpty()) {
        res.errorMessage = QStringLiteral("PSD contained no decodable layers (%1, %2-bit).").arg(res.colorModeName).arg(res.bitDepth);
    }
    return res;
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
    out.bitDepth = static_cast<int>(info.depth);
    out.colorMode = static_cast<int>(info.color_mode);
    out.hasIccProfile = (info.icc.data != nullptr && info.icc.size > 0);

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
