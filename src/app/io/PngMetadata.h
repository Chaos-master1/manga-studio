#pragma once

class QImage;
class QString;

namespace PngMetadata
{
bool writePngWithDpi(const QImage &image, const QString &filePath, int dpi, QString *errorOut = nullptr);
}
