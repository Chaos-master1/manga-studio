#include "ColorManager.h"

#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QtMath>
#include <cstring>

#include <lcms2.h>

namespace ColorManager
{
namespace
{

cmsUInt32Number toLcmsIntent(RenderingIntent intent)
{
    switch (intent) {
    case RenderingIntent::Perceptual:           return INTENT_PERCEPTUAL;
    case RenderingIntent::RelativeColorimetric: return INTENT_RELATIVE_COLORIMETRIC;
    case RenderingIntent::Saturation:           return INTENT_SATURATION;
    case RenderingIntent::AbsoluteColorimetric: return INTENT_ABSOLUTE_COLORIMETRIC;
    }
    return INTENT_RELATIVE_COLORIMETRIC;
}

struct ScopedProfile
{
    cmsHPROFILE h = nullptr;
    explicit ScopedProfile(cmsHPROFILE p = nullptr) : h(p) {}
    ~ScopedProfile() { if (h) cmsCloseProfile(h); }
    ScopedProfile(const ScopedProfile &) = delete;
    ScopedProfile &operator=(const ScopedProfile &) = delete;
};

struct ScopedTransform
{
    cmsHTRANSFORM h = nullptr;
    explicit ScopedTransform(cmsHTRANSFORM t = nullptr) : h(t) {}
    ~ScopedTransform() { if (h) cmsDeleteTransform(h); }
    ScopedTransform(const ScopedTransform &) = delete;
    ScopedTransform &operator=(const ScopedTransform &) = delete;
};

QByteArray readFileBytes(const QString &path)
{
    if (path.trimmed().isEmpty() || !QFileInfo::exists(path)) {
        return QByteArray();
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return f.readAll();
}

cmsHPROFILE openProfileFromBytesOrPath(const QByteArray &bytes, const QString &fallbackPath)
{
    if (!bytes.isEmpty()) {
        cmsHPROFILE p = cmsOpenProfileFromMem(bytes.constData(), static_cast<cmsUInt32Number>(bytes.size()));
        if (p) return p;
    }
    const QByteArray disk = readFileBytes(fallbackPath);
    if (!disk.isEmpty()) {
        return cmsOpenProfileFromMem(disk.constData(), static_cast<cmsUInt32Number>(disk.size()));
    }
    return nullptr;
}

QImage fallbackRgbToCmyk8888(const QImage &src)
{
    QImage out(src.width(), src.height(), QImage::Format_CMYK8888);
    for (int y = 0; y < src.height(); ++y) {
        const QRgb *sl = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        uchar *dst = out.scanLine(y);
        for (int x = 0; x < src.width(); ++x) {
            const QRgb px = sl[x];
            const int r = qRed(px), g = qGreen(px), b = qBlue(px);
            int cb = 0, mb = 0, yb = 0, kb = 0;
            if (r == g && g == b) {
                kb = 255 - r;
            } else {
                const qreal rf = r / 255.0, gf = g / 255.0, bf = b / 255.0;
                const qreal k = 1.0 - qMax(rf, qMax(gf, bf));
                if (k < 0.999999) {
                    cb = qBound(0, qRound((1.0 - rf - k) / (1.0 - k) * 255.0), 255);
                    mb = qBound(0, qRound((1.0 - gf - k) / (1.0 - k) * 255.0), 255);
                    yb = qBound(0, qRound((1.0 - bf - k) / (1.0 - k) * 255.0), 255);
                }
                kb = qBound(0, qRound(k * 255.0), 255);
            }
            dst[x * 4 + 0] = static_cast<uchar>(cb);
            dst[x * 4 + 1] = static_cast<uchar>(mb);
            dst[x * 4 + 2] = static_cast<uchar>(yb);
            dst[x * 4 + 3] = static_cast<uchar>(kb);
        }
    }
    return out;
}

QImage fallbackCmykBufferToSrgb(const uchar *cmykBytes, int width, int height)
{
    QImage out(width, height, QImage::Format_RGBA8888);
    for (int y = 0; y < height; ++y) {
        const uchar *src = cmykBytes + static_cast<qsizetype>(y) * width * 4;
        uchar *dst = out.scanLine(y);
        for (int x = 0; x < width; ++x) {
            const qreal c = src[x * 4 + 0] / 255.0;
            const qreal m = src[x * 4 + 1] / 255.0;
            const qreal yv = src[x * 4 + 2] / 255.0;
            const qreal k = src[x * 4 + 3] / 255.0;
            dst[x * 4 + 0] = static_cast<uchar>(qBound(0, qRound((1.0 - c) * (1.0 - k) * 255.0), 255));
            dst[x * 4 + 1] = static_cast<uchar>(qBound(0, qRound((1.0 - m) * (1.0 - k) * 255.0), 255));
            dst[x * 4 + 2] = static_cast<uchar>(qBound(0, qRound((1.0 - yv) * (1.0 - k) * 255.0), 255));
            dst[x * 4 + 3] = 255;
        }
    }
    return out;
}

} // namespace

QString defaultSrgbProfilePath()
{
    const QStringList candidates = {
        QStringLiteral("C:/Windows/System32/spool/drivers/color/sRGB Color Space Profile.icm"),
        QStringLiteral("C:/Windows/System32/spool/drivers/color/sRGB2014.icc")
    };
    for (const QString &p : candidates) {
        if (QFileInfo::exists(p)) return p;
    }
    return QString();
}

QString defaultCmykProfilePath()
{
    const QStringList candidates = {
        QStringLiteral("C:/Windows/System32/spool/drivers/color/RSWOP.icm"),
        QStringLiteral("C:/Windows/System32/spool/drivers/color/USWebCoatedSWOP.icc"),
        QStringLiteral("C:/Windows/System32/spool/drivers/color/JapanColor2001Coated.icc")
    };
    for (const QString &p : candidates) {
        if (QFileInfo::exists(p)) return p;
    }
    return QString();
}

QByteArray builtinSrgbProfileBytes()
{
    static QMutex s_mu;
    static QByteArray s_cached;
    QMutexLocker lk(&s_mu);
    if (!s_cached.isEmpty()) return s_cached;

    ScopedProfile p(cmsCreate_sRGBProfile());
    if (!p.h) return QByteArray();
    cmsUInt32Number needed = 0;
    if (!cmsSaveProfileToMem(p.h, nullptr, &needed) || needed == 0) return QByteArray();
    QByteArray out(static_cast<int>(needed), 0);
    if (!cmsSaveProfileToMem(p.h, out.data(), &needed)) return QByteArray();
    out.resize(static_cast<int>(needed));
    s_cached = out;
    return s_cached;
}

QByteArray loadIccProfileBytes(const QString &profilePath)
{
    const QByteArray bytes = readFileBytes(profilePath);
    if (!bytes.isEmpty() && isValidIccProfile(bytes)) {
        return bytes;
    }
    return QByteArray();
}

bool isValidIccProfile(const QByteArray &iccBytes)
{
    if (iccBytes.size() < 128) return false;
    ScopedProfile p(cmsOpenProfileFromMem(iccBytes.constData(), static_cast<cmsUInt32Number>(iccBytes.size())));
    return p.h != nullptr;
}

QString describeIccProfile(const QByteArray &iccBytes)
{
    if (iccBytes.size() < 128) return QString();
    ScopedProfile p(cmsOpenProfileFromMem(iccBytes.constData(), static_cast<cmsUInt32Number>(iccBytes.size())));
    if (!p.h) return QString();
    char buf[256] = {};
    const cmsUInt32Number len = cmsGetProfileInfoASCII(p.h, cmsInfoDescription, "en", "US", buf, sizeof(buf) - 1);
    if (len == 0) return QString();
    return QString::fromLatin1(buf).trimmed();
}

QImage rgbToCmyk8888(
    const QImage &rgbImage,
    const QString &cmykProfilePath,
    RenderingIntent intent,
    bool preservePureBlackK,
    bool *usedIccOut)
{
    if (usedIccOut) *usedIccOut = false;
    if (rgbImage.isNull() || rgbImage.width() <= 0 || rgbImage.height() <= 0) {
        return QImage();
    }

    const QString targetCmyk = (!cmykProfilePath.trimmed().isEmpty() && QFileInfo::exists(cmykProfilePath))
        ? cmykProfilePath
        : defaultCmykProfilePath();
    ScopedProfile cmykProf(openProfileFromBytesOrPath(QByteArray(), targetCmyk));
    if (!cmykProf.h || cmsGetColorSpace(cmykProf.h) != cmsSigCmykData) {
        return fallbackRgbToCmyk8888(rgbImage.format() == QImage::Format_ARGB32
            ? rgbImage : rgbImage.convertToFormat(QImage::Format_ARGB32));
    }

    ScopedProfile srgbProf(cmsCreate_sRGBProfile());
    if (!srgbProf.h) {
        return fallbackRgbToCmyk8888(rgbImage.format() == QImage::Format_ARGB32
            ? rgbImage : rgbImage.convertToFormat(QImage::Format_ARGB32));
    }

    const QImage src = (rgbImage.format() == QImage::Format_RGBA8888)
        ? rgbImage
        : rgbImage.convertToFormat(QImage::Format_RGBA8888);

    ScopedTransform xform(cmsCreateTransform(
        srgbProf.h, TYPE_RGBA_8,
        cmykProf.h, TYPE_CMYK_8,
        toLcmsIntent(intent),
        cmsFLAGS_BLACKPOINTCOMPENSATION));
    if (!xform.h) {
        return fallbackRgbToCmyk8888(rgbImage.convertToFormat(QImage::Format_ARGB32));
    }

    const int w = src.width();
    const int h = src.height();
    QImage out(w, h, QImage::Format_CMYK8888);
    for (int y = 0; y < h; ++y) {
        const uchar *sLine = src.constScanLine(y);
        uchar *dLine = out.scanLine(y);
        cmsDoTransform(xform.h, sLine, dLine, static_cast<cmsUInt32Number>(w));
        if (preservePureBlackK) {
            for (int x = 0; x < w; ++x) {
                const uchar r = sLine[x * 4 + 0];
                const uchar g = sLine[x * 4 + 1];
                const uchar b = sLine[x * 4 + 2];
                /* Keep pure neutral ink blacks and pure paper whites clean on K plate only */
                if (r == g && g == b) {
                    if (r <= 12 || r >= 252) {
                        dLine[x * 4 + 0] = 0;
                        dLine[x * 4 + 1] = 0;
                        dLine[x * 4 + 2] = 0;
                        dLine[x * 4 + 3] = static_cast<uchar>(255 - r);
                    }
                }
            }
        }
    }
    if (usedIccOut) *usedIccOut = true;
    return out;
}

QImage cmykBufferToSrgb(
    const uchar *cmykBytes,
    int width,
    int height,
    const QByteArray &sourceCmykIcc,
    RenderingIntent intent,
    bool *usedIccOut)
{
    if (usedIccOut) *usedIccOut = false;
    if (!cmykBytes || width <= 0 || height <= 0) return QImage();

    ScopedProfile cmykProf(openProfileFromBytesOrPath(sourceCmykIcc, defaultCmykProfilePath()));
    ScopedProfile srgbProf(cmsCreate_sRGBProfile());
    if (!cmykProf.h || !srgbProf.h || cmsGetColorSpace(cmykProf.h) != cmsSigCmykData) {
        return fallbackCmykBufferToSrgb(cmykBytes, width, height);
    }

    ScopedTransform xform(cmsCreateTransform(
        cmykProf.h, TYPE_CMYK_8,
        srgbProf.h, TYPE_RGBA_8,
        toLcmsIntent(intent),
        cmsFLAGS_BLACKPOINTCOMPENSATION));
    if (!xform.h) {
        return fallbackCmykBufferToSrgb(cmykBytes, width, height);
    }

    QImage out(width, height, QImage::Format_RGBA8888);
    for (int y = 0; y < height; ++y) {
        const uchar *sLine = cmykBytes + static_cast<qsizetype>(y) * width * 4;
        uchar *dLine = out.scanLine(y);
        cmsDoTransform(xform.h, sLine, dLine, static_cast<cmsUInt32Number>(width));
        for (int x = 0; x < width; ++x) {
            dLine[x * 4 + 3] = 255;
        }
    }
    if (usedIccOut) *usedIccOut = true;
    return out;
}

QImage cmykToSrgb(
    const QImage &cmykImage,
    const QByteArray &sourceCmykIcc,
    RenderingIntent intent,
    bool *usedIccOut)
{
    if (usedIccOut) *usedIccOut = false;
    if (cmykImage.isNull() || cmykImage.width() <= 0 || cmykImage.height() <= 0) return QImage();
    const QImage src = (cmykImage.format() == QImage::Format_CMYK8888)
        ? cmykImage
        : cmykImage.convertToFormat(QImage::Format_CMYK8888);
    QByteArray contiguous;
    const int rowBytes = src.width() * 4;
    contiguous.resize(rowBytes * src.height());
    for (int y = 0; y < src.height(); ++y) {
        std::memcpy(contiguous.data() + static_cast<qsizetype>(y) * rowBytes, src.constScanLine(y), static_cast<size_t>(rowBytes));
    }
    return cmykBufferToSrgb(reinterpret_cast<const uchar *>(contiguous.constData()),
                            src.width(), src.height(), sourceCmykIcc, intent, usedIccOut);
}

SoftProofResult softProofToSrgb(
    const QImage &rgbImage,
    const QString &cmykProfilePath,
    bool gamutWarning,
    const QColor &gamutHighlight,
    RenderingIntent intent)
{
    SoftProofResult res;
    if (rgbImage.isNull() || rgbImage.width() <= 0 || rgbImage.height() <= 0) {
        return res;
    }

    const QString targetCmyk = (!cmykProfilePath.trimmed().isEmpty() && QFileInfo::exists(cmykProfilePath))
        ? cmykProfilePath
        : defaultCmykProfilePath();
    const QByteArray cmykBytes = readFileBytes(targetCmyk);
    ScopedProfile cmykProf(openProfileFromBytesOrPath(cmykBytes, QString()));
    ScopedProfile srgbProf(cmsCreate_sRGBProfile());
    if (!cmykProf.h || !srgbProf.h || cmsGetColorSpace(cmykProf.h) != cmsSigCmykData) {
        res.image = rgbImage;
        return res;
    }

    res.profileDescription = describeIccProfile(cmykBytes);
    const QImage src = (rgbImage.format() == QImage::Format_RGBA8888)
        ? rgbImage
        : rgbImage.convertToFormat(QImage::Format_RGBA8888);

    /* Use a per-call lcms2 context with RAII lifetime strictly outliving transforms. */
    struct ScopedContext
    {
        cmsContext h = nullptr;
        explicit ScopedContext(cmsContext ctx) : h(ctx) {}
        ~ScopedContext()
        {
            if (h) {
                cmsDeleteContext(h);
            }
        }
        ScopedContext(const ScopedContext &) = delete;
        ScopedContext &operator=(const ScopedContext &) = delete;
    };
    ScopedContext ctx(cmsCreateContext(nullptr, nullptr));
    if (!ctx.h) {
        res.image = rgbImage;
        return res;
    }

    cmsUInt16Number alarm[cmsMAXCHANNELS] = {};
    /* Unique sentinel alarm color (magenta-green high-contrast) for counting & painting gamut warnings */
    const uchar hiR = static_cast<uchar>(gamutHighlight.red());
    const uchar hiG = static_cast<uchar>(gamutHighlight.green());
    const uchar hiB = static_cast<uchar>(gamutHighlight.blue());
    alarm[0] = static_cast<cmsUInt16Number>(hiR * 257u);
    alarm[1] = static_cast<cmsUInt16Number>(hiG * 257u);
    alarm[2] = static_cast<cmsUInt16Number>(hiB * 257u);
    cmsSetAlarmCodesTHR(ctx.h, alarm);

    cmsUInt32Number flags = cmsFLAGS_SOFTPROOFING | cmsFLAGS_BLACKPOINTCOMPENSATION;
    if (gamutWarning) {
        flags |= cmsFLAGS_GAMUTCHECK;
    }

    ScopedTransform proofXform(cmsCreateProofingTransformTHR(
        ctx.h,
        srgbProf.h, TYPE_RGBA_8,
        srgbProf.h, TYPE_RGBA_8,
        cmykProf.h,
        toLcmsIntent(intent),
        INTENT_RELATIVE_COLORIMETRIC,
        flags));

    /* Separate non-gamut-checked transform when gamutWarning is enabled so we count genuine gamut alarms cleanly */
    ScopedTransform plainXform;
    if (gamutWarning) {
        plainXform.h = cmsCreateProofingTransformTHR(
            ctx.h,
            srgbProf.h, TYPE_RGBA_8,
            srgbProf.h, TYPE_RGBA_8,
            cmykProf.h,
            toLcmsIntent(intent),
            INTENT_RELATIVE_COLORIMETRIC,
            cmsFLAGS_SOFTPROOFING | cmsFLAGS_BLACKPOINTCOMPENSATION);
    }

    if (!proofXform.h) {
        res.image = rgbImage;
        return res;
    }

    const int w = src.width();
    const int h = src.height();
    QImage out(w, h, QImage::Format_RGBA8888);
    QByteArray plainRow;
    if (gamutWarning && plainXform.h) {
        plainRow.resize(w * 4);
    }

    for (int y = 0; y < h; ++y) {
        const uchar *sLine = src.constScanLine(y);
        uchar *dLine = out.scanLine(y);
        cmsDoTransform(proofXform.h, sLine, dLine, static_cast<cmsUInt32Number>(w));
        if (gamutWarning && plainXform.h) {
            uchar *pLine = reinterpret_cast<uchar *>(plainRow.data());
            cmsDoTransform(plainXform.h, sLine, pLine, static_cast<cmsUInt32Number>(w));
            for (int x = 0; x < w; ++x) {
                dLine[x * 4 + 3] = sLine[x * 4 + 3];
                if (dLine[x * 4 + 0] != pLine[x * 4 + 0]
                    || dLine[x * 4 + 1] != pLine[x * 4 + 1]
                    || dLine[x * 4 + 2] != pLine[x * 4 + 2]) {
                    ++res.outOfGamutPixels;
                }
            }
        } else {
            for (int x = 0; x < w; ++x) {
                dLine[x * 4 + 3] = sLine[x * 4 + 3];
            }
        }
    }

    res.image = out;
    res.usedIccProfile = true;
    return res;
}

} // namespace ColorManager
