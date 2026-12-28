#pragma once

#include "../app/DocumentModel.h"

#include <QImage>
#include <QList>
#include <QString>

namespace CrowAi
{

struct MangaImportOptions
{
    bool rtlReadingOrder = true;
    bool cleanBalloonInteriors = true;
    bool autoDetectTextOrientation = true;
    bool runLocalOcr = true;
    QString ocrSidecarScript;
};

struct ImportedMangaPage
{
    bool success = false;
    PageNode page;
    QList<QImage> panelInkLayers;
    int detectedPanels = 0;
    int detectedBalloons = 0;
    int cleanedBalloons = 0;
    int ocrPopulatedBalloons = 0;
    int verticalBalloons = 0;
    int horizontalBalloons = 0;
    QString ocrBackendUsed;
    QString summary;
};

/* Wave 31 + v7.0 Importer 2.0: Reverse-Studio Manga Page Importer.
 * Accepts any existing manga/sketch PNG page, trims margins, recursively splits horizontal
 * and vertical white gutters into editable PanelNodes (Japanese RTL or LTR order), detects
 * enclosed speech balloons, auto-detects vertical/horizontal orientation & narration box style,
 * erases interior text while preserving crisp bubble outlines, optionally runs local OCR
 * (Ollama Vision LLM or scripts/manga_ocr_sidecar.py), and extracts pure #000 ink layers. */
class MangaPageImporter
{
public:
    static ImportedMangaPage importFromImage(
        const QImage &pageImg,
        bool rtlReadingOrder = true,
        const QString &pageTitle = QStringLiteral("Imported Page"));

    static ImportedMangaPage importFromImage(
        const QImage &pageImg,
        const MangaImportOptions &options,
        const QString &pageTitle = QStringLiteral("Imported Page"));
};

} // namespace CrowAi
