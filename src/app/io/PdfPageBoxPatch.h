#pragma once

#include <QByteArray>
#include <QList>
#include <QRectF>
#include <QString>

namespace PdfPageBoxPatch
{
/* Appends an ISO-32000 incremental update replacing /MediaBox, /TrimBox, /BleedBox on every page,
 * setting /ViewerPreferences /Direction (/R2L or /L2R), and optionally embedding a Flate-compressed
 * ICC /OutputIntents profile (/GTS_PDFX) for CMYK/RGB print workflows. QRectF uses PDF bottom-left points. */
bool applyToFile(const QString &pdfPath,
                 const QList<QRectF> &mediaBoxesPt,
                 const QList<QRectF> &trimBoxesPt,
                 const QList<QRectF> &bleedBoxesPt,
                 bool rightToLeft,
                 QString *errorOut = nullptr,
                 const QByteArray &outputIntentIcc = QByteArray(),
                 const QString &outputIntentName = QString(),
                 int outputIntentChannels = 4);
}
