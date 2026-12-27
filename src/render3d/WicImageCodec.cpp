#include "WicImageCodec.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <string>

using Microsoft::WRL::ComPtr;

namespace Render3D
{
namespace
{

struct ScopedComInit
{
    bool shouldUninit = false;
    ScopedComInit()
    {
        const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        shouldUninit = (coHr == S_OK || coHr == S_FALSE);
    }
    ~ScopedComInit()
    {
        if (shouldUninit) {
            CoUninitialize();
        }
    }
    ScopedComInit(const ScopedComInit &) = delete;
    ScopedComInit &operator=(const ScopedComInit &) = delete;
};

bool createWicFactory(ComPtr<IWICImagingFactory> &outFactory)
{
    const HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&outFactory));
    return SUCCEEDED(hr) && outFactory != nullptr;
}

QImage flattenWhiteBgr888(const QImage &image)
{
    if (!image.hasAlphaChannel()) {
        return image.convertToFormat(QImage::Format_BGR888);
    }
    const QImage src = image.convertToFormat(QImage::Format_ARGB32);
    const int w = src.width();
    const int h = src.height();
    QImage out(w, h, QImage::Format_BGR888);
    for (int y = 0; y < h; ++y) {
        const QRgb *inRow = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        uchar *outRow = out.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const QRgb px = inRow[x];
            const int a = qAlpha(px);
            const int invA = 255 - a;
            const int b = (qBlue(px) * a + 255 * invA) / 255;
            const int g = (qGreen(px) * a + 255 * invA) / 255;
            const int r = (qRed(px) * a + 255 * invA) / 255;
            outRow[x * 3 + 0] = static_cast<uchar>(b);
            outRow[x * 3 + 1] = static_cast<uchar>(g);
            outRow[x * 3 + 2] = static_cast<uchar>(r);
        }
    }
    return out;
}

bool encodeWicImage(
    const QImage &prepared,
    const GUID &containerGuid,
    WICPixelFormatGUID pixFmt,
    const QString &filePath,
    const QString &formatLabel,
    int jpegQualityOrNeg1,
    QString *errorOut)
{
    if (prepared.isNull() || prepared.width() <= 0 || prepared.height() <= 0) {
        if (errorOut) *errorOut = QStringLiteral("Cannot save null or empty QImage.");
        return false;
    }

    const QFileInfo fi(filePath);
    if (!fi.absolutePath().isEmpty()) {
        QDir().mkpath(fi.absolutePath());
    }

    ScopedComInit comScope;
    ComPtr<IWICImagingFactory> factory;
    if (!createWicFactory(factory)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to initialize Windows WIC factory.");
        return false;
    }

    const UINT w = static_cast<UINT>(prepared.width());
    const UINT h = static_cast<UINT>(prepared.height());
    const UINT stride = static_cast<UINT>(prepared.bytesPerLine());
    const UINT bufferSize = stride * h;

    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream))) {
        if (errorOut) *errorOut = QStringLiteral("WIC CreateStream failed.");
        return false;
    }

    const std::wstring wPath = QDir::toNativeSeparators(fi.absoluteFilePath()).toStdWString();
    if (FAILED(stream->InitializeFromFilename(wPath.c_str(), GENERIC_WRITE))) {
        if (errorOut) *errorOut = QStringLiteral("WIC failed to open output %1 file: %2").arg(formatLabel, filePath);
        return false;
    }

    ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(factory->CreateEncoder(containerGuid, nullptr, &encoder))
        || FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) {
        if (errorOut) *errorOut = QStringLiteral("WIC %1 encoder initialization failed.").arg(formatLabel);
        return false;
    }

    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> props;
    if (FAILED(encoder->CreateNewFrame(&frame, &props))) {
        if (errorOut) *errorOut = QStringLiteral("WIC %1 frame creation failed.").arg(formatLabel);
        return false;
    }

    if (jpegQualityOrNeg1 >= 0 && props) {
        PROPBAG2 opt = {};
        opt.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT varQuality = {};
        varQuality.vt = VT_R4;
        varQuality.fltVal = std::clamp(static_cast<float>(jpegQualityOrNeg1) / 100.0f, 0.10f, 1.00f);
        props->Write(1, &opt, &varQuality);
    }

    if (FAILED(frame->Initialize(props.Get()))
        || FAILED(frame->SetSize(w, h))) {
        if (errorOut) *errorOut = QStringLiteral("WIC %1 frame initialization failed.").arg(formatLabel);
        return false;
    }

    const WICPixelFormatGUID requestedFmt = pixFmt;
    if (FAILED(frame->SetPixelFormat(&pixFmt)) || !IsEqualGUID(pixFmt, requestedFmt)) {
        if (errorOut) *errorOut = QStringLiteral("WIC %1 SetPixelFormat failed.").arg(formatLabel);
        return false;
    }

    if (FAILED(frame->WritePixels(h, stride, bufferSize, const_cast<BYTE *>(reinterpret_cast<const BYTE *>(prepared.constBits()))))) {
        if (errorOut) *errorOut = QStringLiteral("WIC %1 WritePixels failed.").arg(formatLabel);
        return false;
    }

    if (FAILED(frame->Commit()) || FAILED(encoder->Commit())) {
        if (errorOut) *errorOut = QStringLiteral("WIC %1 Commit failed.").arg(formatLabel);
        return false;
    }
    return true;
}

} // namespace

bool WicImageCodec::savePng(const QImage &image, const QString &filePath, QString *errorOut)
{
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
        if (errorOut) *errorOut = QStringLiteral("Cannot save null or empty QImage.");
        return false;
    }
    const QImage bgra = image.convertToFormat(QImage::Format_ARGB32);
    return encodeWicImage(bgra, GUID_ContainerFormatPng, GUID_WICPixelFormat32bppBGRA, filePath, QStringLiteral("PNG"), -1, errorOut);
}


bool WicImageCodec::encodePng(const QImage &image, QByteArray *outBytes, QString *errorOut)
{
    if (!outBytes || image.isNull() || image.width() <= 0 || image.height() <= 0) {
        if (errorOut) *errorOut = QStringLiteral("Cannot encode null or empty QImage.");
        return false;
    }
    outBytes->clear();
    const QImage bgra = image.convertToFormat(QImage::Format_ARGB32);

    ScopedComInit comScope;
    ComPtr<IWICImagingFactory> factory;
    if (!createWicFactory(factory)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to initialize Windows WIC factory.");
        return false;
    }

    ComPtr<IStream> stream;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || !stream) {
        if (errorOut) *errorOut = QStringLiteral("CreateStreamOnHGlobal failed for PNG encode.");
        return false;
    }
    ComPtr<IWICStream> wicStream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> props;

    bool ok = SUCCEEDED(factory->CreateStream(&wicStream))
        && SUCCEEDED(wicStream->InitializeFromIStream(stream.Get()))
        && SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))
        && SUCCEEDED(encoder->Initialize(wicStream.Get(), WICBitmapEncoderNoCache))
        && SUCCEEDED(encoder->CreateNewFrame(&frame, &props))
        && SUCCEEDED(frame->Initialize(props.Get()));
    if (!ok) {
        if (errorOut) *errorOut = QStringLiteral("WIC in-memory PNG encoder initialization failed.");
        return false;
    }

    const UINT w = static_cast<UINT>(bgra.width());
    const UINT h = static_cast<UINT>(bgra.height());
    const UINT stride = static_cast<UINT>(bgra.bytesPerLine());
    const UINT bufferSize = stride * h;
    GUID pixFmt = GUID_WICPixelFormat32bppBGRA;
    const GUID reqFmt = pixFmt;
    if (FAILED(frame->SetSize(w, h)) || FAILED(frame->SetPixelFormat(&pixFmt)) || !IsEqualGUID(pixFmt, reqFmt)
        || FAILED(frame->WritePixels(h, stride, bufferSize, const_cast<BYTE *>(reinterpret_cast<const BYTE *>(bgra.constBits()))))
        || FAILED(frame->Commit()) || FAILED(encoder->Commit())) {
        if (errorOut) *errorOut = QStringLiteral("WIC in-memory PNG pixel write failed.");
        return false;
    }

    STATSTG stat = {};
    if (FAILED(stream->Stat(&stat, STATFLAG_NONAME))) {
        if (errorOut) *errorOut = QStringLiteral("Failed querying encoded PNG stream size.");
        return false;
    }
    const ULONGLONG byteLen = stat.cbSize.QuadPart;
    if (byteLen == 0 || byteLen > 512ULL * 1024ULL * 1024ULL) {
        if (errorOut) *errorOut = QStringLiteral("Invalid encoded PNG stream size.");
        return false;
    }
    LARGE_INTEGER zero = {};
    if (FAILED(stream->Seek(zero, STREAM_SEEK_SET, nullptr))) {
        if (errorOut) *errorOut = QStringLiteral("Failed rewinding encoded PNG stream.");
        return false;
    }
    outBytes->resize(static_cast<int>(byteLen));
    ULONG readBytes = 0;
    if (FAILED(stream->Read(outBytes->data(), static_cast<ULONG>(byteLen), &readBytes)) || readBytes != byteLen) {
        outBytes->clear();
        if (errorOut) *errorOut = QStringLiteral("Failed reading back encoded PNG bytes.");
        return false;
    }
    return true;
}

bool WicImageCodec::saveJpeg(const QImage &image, const QString &filePath, int quality, QString *errorOut)
{
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
        if (errorOut) *errorOut = QStringLiteral("Cannot save null or empty QImage.");
        return false;
    }
    const QImage bgr = flattenWhiteBgr888(image);
    const int q = std::clamp(quality, 10, 100);
    return encodeWicImage(bgr, GUID_ContainerFormatJpeg, GUID_WICPixelFormat24bppBGR, filePath, QStringLiteral("JPEG"), q, errorOut);
}

QImage WicImageCodec::loadFromMemory(const QByteArray &bytes)
{
    if (bytes.isEmpty()) {
        return {};
    }
    ScopedComInit comScope;
    ComPtr<IWICImagingFactory> factory;
    if (!createWicFactory(factory)) {
        return {};
    }

    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream))) {
        return {};
    }
    if (FAILED(stream->InitializeFromMemory(
            reinterpret_cast<WICInProcPointer>(const_cast<char *>(bytes.constData())),
            static_cast<DWORD>(bytes.size())))) {
        return {};
    }

    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) {
        return {};
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) {
        return {};
    }

    UINT w = 0;
    UINT h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 16384 || h > 16384) {
        return {};
    }

    ComPtr<IWICFormatConverter> conv;
    if (FAILED(factory->CreateFormatConverter(&conv))) {
        return {};
    }
    if (FAILED(conv->Initialize(
            frame.Get(),
            GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom))) {
        return {};
    }

    QImage out(static_cast<int>(w), static_cast<int>(h), QImage::Format_ARGB32);
    if (out.isNull()) {
        return {};
    }
    const UINT stride = static_cast<UINT>(out.bytesPerLine());
    if (FAILED(conv->CopyPixels(nullptr, stride, stride * h, out.bits()))) {
        return {};
    }
    return out;
}

QImage WicImageCodec::loadFromFile(const QString &filePath)
{
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray bytes = f.readAll();
    QImage wicImg = loadFromMemory(bytes);
    if (!wicImg.isNull()) {
        return wicImg;
    }
    QImage qtFallback;
    qtFallback.loadFromData(bytes);
    return qtFallback;
}

} // namespace Render3D
