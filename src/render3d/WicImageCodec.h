#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

namespace Render3D
{

/* Native Windows Imaging Component (WIC) PNG/image codec bypassing vcpkg QtGui's
 * QT_NO_IMAGEFORMAT_PNG restriction cleanly using already-linked windowscodecs.lib. */
class WicImageCodec
{
public:
    static bool savePng(const QImage &image, const QString &filePath, QString *errorOut = nullptr);
    static bool encodePng(const QImage &image, QByteArray *outBytes, QString *errorOut = nullptr);
    static bool saveJpeg(const QImage &image, const QString &filePath, int quality = 92, QString *errorOut = nullptr);
    static QImage loadFromMemory(const QByteArray &bytes);
    static QImage loadFromFile(const QString &filePath);
};

} // namespace Render3D
