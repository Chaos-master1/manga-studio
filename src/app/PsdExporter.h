#pragma once

#include "PageRenderer.h"

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

struct PsdLayerInput
{
    QString name;
    QImage image;
    quint8 opacity = 255;
    bool hidden = false;
    char blendMode[4] = {0, 0, 0, 0}; // zero => "norm", or 4-char Photoshop key
    quint8 sectionDividerType = 0;    // 0=layer, 1=open group, 2=closed group, 3=group end
    bool clipped = false;
    bool lockTransparency = false;
    QImage maskImage;                 // Optional 8-bit grayscale mask (255=reveal, 0=hide)
};

struct PsdInspectInfo
{
    bool valid = false;
    int width = 0;
    int height = 0;
    int layerCount = 0;
    double dpi = 0.0;
    int bitDepth = 8;
    int colorMode = 3; // MINIPSD_MODE_RGB
    bool hasIccProfile = false;
    QStringList layerNames;
};

struct PsdImportResult
{
    bool success = false;
    int width = 0;
    int height = 0;
    double dpi = 300.0;
    int bitDepth = 8;
    QString colorModeName;
    int importedLayerCount = 0;
    int importedGroupCount = 0;
    int importedMaskCount = 0;
    bool usedCompositeFallback = false;
    QStringList report;
    QString errorMessage;
};

class PsdExporter
{
public:
    static void blendModeToPsdKey(LayerBlendMode mode, char outKey[4]);
    static LayerBlendMode psdKeyToBlendMode(const char key[4], bool *exactMatchOut = nullptr);

    static bool writeLayeredPsd(
        int widthPx,
        int heightPx,
        double dpi,
        const QList<PsdLayerInput> &layersBottomFirst,
        const QString &filePath,
        QString *errorOut = nullptr,
        bool useZipCompression = false,
        const QImage &compositeOverride = QImage(),
        const QByteArray &iccProfile = QByteArray());

    static bool exportLayeredPage(
        const PageNode &page,
        int widthPx,
        int heightPx,
        double dpi,
        const PageRenderOptions &baseOpts,
        const QString &filePath,
        QString *errorOut = nullptr);

    /* Full document layer stack exporter: preserves page.layers, nested page.layerGroups,
     * all 12 blend modes, opacity, visibility, clipping, lockTransparency, layer masks,
     * embedded sRGB ICC profile, ZIP/RLE compression, and flattened composite preview. */
    static bool exportDocumentLayerStack(
        const PageNode &page,
        int widthPx,
        int heightPx,
        double dpi,
        const PageRenderOptions &baseOpts,
        const QString &filePath,
        bool useZipCompression = true,
        QString *errorOut = nullptr);

    /* Full PSD importer: reads RAW/RLE/ZIP/ZIP_PREDICTED, 8/16-bit RGB/Gray/CMYK
     * (converting CMYK via LittleCMS + embedded ICC), nested LayerGroups, blend modes,
     * opacity, visibility, clipping, lockTransparency, non-destructive layer masks,
     * composite fallback, and unsupported feature report. */
    static PsdImportResult importPsdToPage(
        const QString &filePath,
        const QString &blobsRoot,
        PageNode &outPage);

    static PsdInspectInfo inspectPsd(const QString &filePath, QString *errorOut = nullptr);
};
