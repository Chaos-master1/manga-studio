#pragma once

#include "PageRenderer.h"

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
    char blendMode[4] = {0, 0, 0, 0}; // zero => "norm", or "mul "
};

struct PsdInspectInfo
{
    bool valid = false;
    int width = 0;
    int height = 0;
    int layerCount = 0;
    double dpi = 0.0;
    QStringList layerNames;
};

class PsdExporter
{
public:
    static bool writeLayeredPsd(
        int widthPx,
        int heightPx,
        double dpi,
        const QList<PsdLayerInput> &layersBottomFirst,
        const QString &filePath,
        QString *errorOut = nullptr);

    static bool exportLayeredPage(
        const PageNode &page,
        int widthPx,
        int heightPx,
        double dpi,
        const PageRenderOptions &baseOpts,
        const QString &filePath,
        QString *errorOut = nullptr);

    static PsdInspectInfo inspectPsd(const QString &filePath, QString *errorOut = nullptr);
};
