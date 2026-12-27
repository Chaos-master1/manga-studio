#pragma once

#include "../app/DocumentModel.h"

#include <QImage>
#include <QList>
#include <QString>

namespace CrowAi
{

struct ImportedMangaPage
{
    bool success = false;
    PageNode page;
    QList<QImage> panelInkLayers;
    int detectedPanels = 0;
    int detectedBalloons = 0;
    QString summary;
};

/* Wave 31: Reverse-Studio Manga Page Importer.
 * Accepts any existing manga/sketch PNG page, trims margins, recursively splits horizontal
 * and vertical white gutters into editable PanelNodes (Japanese RTL or LTR order), detects
 * enclosed speech balloons, and extracts pure #000 transparent-background ink layers. */
class MangaPageImporter
{
public:
    static ImportedMangaPage importFromImage(
        const QImage &pageImg,
        bool rtlReadingOrder = true,
        const QString &pageTitle = QStringLiteral("Imported Page"));
};

} // namespace CrowAi
