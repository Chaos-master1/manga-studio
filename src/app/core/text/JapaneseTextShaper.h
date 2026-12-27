#pragma once

#include <QPainterPath>
#include <QRectF>
#include <QString>
#include <QVector>

namespace JapaneseTextShaper
{

struct ResolvedFontFace
{
    QString filePath;
    int faceIndex = 0;
    QString familyName;
    bool valid = false;
};

struct VerticalLayoutOptions
{
    QString fontFamily;
    QString fontFileOverride;
    double fontSizePx = 20.0;
    bool bold = false;
    bool italic = false;
    bool rubyEnabled = false;
    QString rubyText; // Balloon-level ruby (applied to first column if no inline [base|ruby] spans exist)
    double columnPitchFactor = 1.18;
    double lineHeightFactor = 1.04;
    bool justifyColumns = false;
};

struct ShapedVerticalLayout
{
    QPainterPath mainGlyphPath;
    QPainterPath rubyGlyphPath;
    QRectF boundingRect;
    int columnCount = 0;
    int shapedGlyphCount = 0;
    int tateChuYokoCount = 0;
    int rubySpanCount = 0;
    bool usedHarfBuzz = false;
    bool overflows = false;
    QString resolvedFontPath;
    int resolvedFaceIndex = 0;
};

struct ShapedPathText
{
    QPainterPath glyphPath;
    int shapedGlyphCount = 0;
    bool usedHarfBuzz = false;
    QString resolvedFontPath;
};

/* Resolve a font family (or explicit file path) via Windows Registry Fonts + FreeType .ttc enumeration */
ResolvedFontFace resolveFontFace(const QString &requestedFamily, bool bold = false, bool italic = false, const QString &fileOverride = QString());

/* Shape vertical Japanese text using HarfBuzz (HB_DIRECTION_TTB + vert/vrt2/vhal/halt/kern),
   jlreq Kinsoku Shori, 2-3 char Tate-chu-yoko, inline [base|ruby] or balloon ruby,
   and decompose exact FreeType glyph outlines into vector QPainterPaths. */
ShapedVerticalLayout layoutVertical(const QString &text, const QRectF &targetRect, const VerticalLayoutOptions &options);

/* Compute optimal font size (in px) so vertical text fits cleanly inside targetRect (for autoFit) */
double fitVerticalFontSizePx(const QString &text, const QRectF &targetRect, const VerticalLayoutOptions &options, double minPx = 8.0, double maxPx = 96.0);

/* Shape horizontal text via HarfBuzz + FreeType outlines and warp glyphs along a curved QPainterPath (manga SFX) */
ShapedPathText layoutTextOnPath(const QString &text, const QPainterPath &baselinePath, const VerticalLayoutOptions &options);

/* Diagnostic / test helper: shape a single run with vert/vrt2 and return the HarfBuzz glyph IDs */
QVector<unsigned int> shapeVerticalGlyphIds(const QString &text, const VerticalLayoutOptions &options, bool enableVertFeatures = true);

} // namespace JapaneseTextShaper
