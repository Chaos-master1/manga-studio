#pragma once

#include "../DocumentModel.h"

#include <QByteArray>
#include <QString>

class QImage;

namespace TiffWriter
{
bool write(
    const QImage &image,
    const QString &filePath,
    ColorMode mode,
    int dpi,
    QString *errorOut = nullptr,
    const QByteArray &iccProfileBytes = QByteArray(),
    const QString &cmykProfilePath = QString());
}
