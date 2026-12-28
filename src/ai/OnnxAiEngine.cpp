#include "OnnxAiEngine.h"
#include "LocalHttpClient.h"

#ifdef CROW_HAS_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>
#ifdef CROW_HAS_DIRECTML
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <dml_provider_factory.h>
#endif
#endif

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QQueue>
#include <QStandardPaths>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <vector>

namespace CrowAi
{
namespace
{

struct ModelSpec
{
    const char *key;
    const char *displayName;
    const char *fileName;
    const char *url;
};

const ModelSpec kModelSpecs[] = {
    {
        "movenet",
        "MoveNet SinglePose Thunder (Pose-to-3D)",
        "movenet_singlepose_thunder.onnx",
        "https://huggingface.co/Xenova/movenet-singlepose-thunder/resolve/main/onnx/model.onnx"
    },
    {
        "colorize",
        "MangaColorizationV2 (B&W -> Color)",
        "manga-colorize-fp16.onnx",
        "https://huggingface.co/Faridzar/manga-colorization-v2-onnx/resolve/main/manga-colorize-fp16.onnx"
    },
    {
        "upscale",
        "Real-ESRGAN General x4v3 (4x Anime Upscale)",
        "realesr-general-x4v3.onnx",
        "https://huggingface.co/Heliosoph/realesrgan-onnx/resolve/main/realesr-general-x4v3.onnx"
    },
    {
        "anime2sketch",
        "Anime2Sketch / Manga Line Extraction (ONNX)",
        "anime2sketch.onnx",
        "https://huggingface.co/brijesh/anime2sketch-onnx/resolve/main/anime2sketch.onnx"
    },
    {
        "depth_anything_v2",
        "Depth-Anything-V2 Small (Backdrop 2.5D Depth)",
        "depth_anything_v2_vits.onnx",
        "https://huggingface.co/onnx-community/depth-anything-v2-small/resolve/main/onnx/model.onnx"
    },
    {
        "dwpose_wholebody",
        "DWPose Whole-Body 133-pt (Body + 30 Fingers + Face)",
        "dw-ll_ucoco_384.onnx",
        "https://huggingface.co/yzd-v/DWPose/resolve/main/dw-ll_ucoco_384.onnx"
    },
    {
        "comic_text_detector",
        "Comic Text & Balloon Detector (RT-DETR ONNX)",
        "comic_text_detector.onnx",
        "https://huggingface.co/ogkalu/comic-text-and-bubble-detector/resolve/main/detector.onnx"
    }
};

const ModelSpec *findModelSpec(const char *key)
{
    for (const ModelSpec &spec : kModelSpecs) {
        if (QString::fromLatin1(spec.key) == QLatin1String(key)) {
            return &spec;
        }
    }
    return nullptr;
}

#ifdef CROW_HAS_ONNXRUNTIME
struct CachedSession
{
    std::unique_ptr<Ort::Session> session;
    QString loadedPath;
    qint64 loadedMtimeMs = -1;
    qint64 loadedSizeBytes = -1;
    bool usingDirectMl = false;
};

struct EngineRuntime
{
    QMutex mutex;
    std::unique_ptr<Ort::Env> env;
    bool directMlProbed = false;
    bool directMlSupported = false;
    CachedSession moveNet;
    CachedSession colorize;
    CachedSession upscale;
    CachedSession depthAnything;
    CachedSession comicTextDetector;
    CachedSession dwpose;
    CachedSession anime2sketch;

    void ensureEnv()
    {
        if (!env) {
            env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "CrowStudioAI");
        }
    }

    void resetAll()
    {
        moveNet = CachedSession{};
        colorize = CachedSession{};
        upscale = CachedSession{};
        depthAnything = CachedSession{};
        comicTextDetector = CachedSession{};
        dwpose = CachedSession{};
        anime2sketch = CachedSession{};
        env.reset();
        directMlProbed = false;
        directMlSupported = false;
    }

    bool loadSession(const QString &modelPath, CachedSession &slot, QString &errOut)
    {
        const QFileInfo fi(modelPath);
        const QString absPath = fi.absoluteFilePath();
        const qint64 mtimeMs = fi.lastModified().toMSecsSinceEpoch();
        const qint64 sizeBytes = fi.size();
        if (slot.session
            && slot.loadedPath == absPath
            && slot.loadedMtimeMs == mtimeMs
            && slot.loadedSizeBytes == sizeBytes) {
            return true;
        }
        slot.session.reset();
        slot.usingDirectMl = false;
        ensureEnv();
        const std::wstring wPath = QDir::toNativeSeparators(absPath).toStdWString();

#ifdef CROW_HAS_DIRECTML
        try {
            Ort::SessionOptions dmlOpts;
            dmlOpts.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
            dmlOpts.DisableMemPattern();
            dmlOpts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
            const OrtDmlApi *dmlApi = nullptr;
            OrtStatus *apiStatus = Ort::GetApi().GetExecutionProviderApi(
                "DML", ORT_API_VERSION, reinterpret_cast<const void **>(&dmlApi));
            if (apiStatus == nullptr && dmlApi != nullptr) {
                OrtStatus *epStatus = dmlApi->SessionOptionsAppendExecutionProvider_DML(dmlOpts, 0);
                if (epStatus == nullptr) {
                    slot.session = std::make_unique<Ort::Session>(*env, wPath.c_str(), dmlOpts);
                    slot.loadedPath = absPath;
                    slot.loadedMtimeMs = mtimeMs;
                    slot.loadedSizeBytes = sizeBytes;
                    slot.usingDirectMl = true;
                    directMlProbed = true;
                    directMlSupported = true;
                    return true;
                } else {
                    Ort::GetApi().ReleaseStatus(epStatus);
                }
            } else if (apiStatus != nullptr) {
                Ort::GetApi().ReleaseStatus(apiStatus);
            }
        } catch (const Ort::Exception &) {
            slot.session.reset();
        }
#endif
        directMlProbed = true;
        try {
            Ort::SessionOptions cpuOpts;
            cpuOpts.SetIntraOpNumThreads(4);
            cpuOpts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
            slot.session = std::make_unique<Ort::Session>(*env, wPath.c_str(), cpuOpts);
            slot.loadedPath = absPath;
            slot.loadedMtimeMs = mtimeMs;
            slot.loadedSizeBytes = sizeBytes;
            slot.usingDirectMl = false;
            return true;
        } catch (const Ort::Exception &e) {
            errOut = QString::fromUtf8(e.what());
            slot.session.reset();
            return false;
        }
    }
};

EngineRuntime &runtime()
{
    static EngineRuntime instance;
    return instance;
}

float halfToFloat(std::uint16_t h)
{
    const std::uint32_t sign = (static_cast<std::uint32_t>(h) & 0x8000u) << 16;
    std::uint32_t exp = (h >> 10) & 0x1Fu;
    std::uint32_t mant = h & 0x03FFu;
    std::uint32_t bits = 0;
    if (exp == 0) {
        if (mant == 0) {
            bits = sign;
        } else {
            exp = 127 - 15 + 1;
            while ((mant & 0x0400u) == 0) {
                mant <<= 1;
                --exp;
            }
            mant &= 0x03FFu;
            bits = sign | (exp << 23) | (mant << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (mant << 13);
    } else {
        bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
    }
    float f = 0.0f;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

std::uint16_t floatToHalf(float f)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    const std::uint16_t sign = static_cast<std::uint16_t>((bits >> 16) & 0x8000u);
    const std::int32_t exp = static_cast<std::int32_t>((bits >> 23) & 0xFFu) - 127 + 15;
    const std::uint32_t mant = bits & 0x007FFFFFu;
    if (exp <= 0) {
        return sign;
    }
    if (exp >= 31) {
        return static_cast<std::uint16_t>(sign | 0x7C00u);
    }
    return static_cast<std::uint16_t>(sign | (static_cast<std::uint32_t>(exp) << 10) | (mant >> 13));
}
#endif // CROW_HAS_ONNXRUNTIME

} // namespace

int OnnxRuntimeStatus::readyModels() const
{
    int count = 0;
    for (const OnnxModelInfo &m : models) {
        if (m.present && m.fileSizeBytes > 1000000) {
            ++count;
        }
    }
    return count;
}

QString OnnxAiEngine::modelsDirectory()
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QString dir;
    if (!appData.isEmpty()) {
        dir = QDir(appData).filePath(QStringLiteral("models"));
    } else {
        dir = QDir::current().filePath(QStringLiteral("models"));
    }
    QDir().mkpath(dir);
    return dir;
}

void OnnxAiEngine::shutdown()
{
#ifdef CROW_HAS_ONNXRUNTIME
    auto &rt = runtime();
    QMutexLocker lock(&rt.mutex);
    rt.resetAll();
#endif
}

OnnxRuntimeStatus OnnxAiEngine::inspectStatus()
{
    OnnxRuntimeStatus st;
    const QString baseDir = modelsDirectory();
    for (const ModelSpec &spec : kModelSpecs) {
        OnnxModelInfo info;
        info.key = QString::fromLatin1(spec.key);
        info.displayName = QString::fromLatin1(spec.displayName);
        info.fileName = QString::fromLatin1(spec.fileName);
        info.url = QString::fromLatin1(spec.url);
        info.fullPath = QDir(baseDir).filePath(info.fileName);
        const QFileInfo fi(info.fullPath);
        info.present = fi.exists() && fi.isFile();
        info.fileSizeBytes = info.present ? fi.size() : 0;
        st.models.append(info);
    }

#ifdef CROW_HAS_ONNXRUNTIME
    st.onnxRuntimeAvailable = true;
#ifdef CROW_HAS_DIRECTML
    st.directMlCompiled = true;
    auto &rt = runtime();
    QMutexLocker lock(&rt.mutex);
    st.directMlActive = rt.moveNet.usingDirectMl || rt.colorize.usingDirectMl || rt.upscale.usingDirectMl
        || rt.depthAnything.usingDirectMl || rt.comicTextDetector.usingDirectMl || rt.dwpose.usingDirectMl
        || rt.directMlSupported;
    st.executionProviderName = st.directMlActive
        ? QStringLiteral("ONNX Runtime DirectML GPU")
        : (rt.directMlProbed ? QStringLiteral("ONNX Runtime CPU") : QStringLiteral("ONNX Runtime (DirectML unprobed)"));
#else
    st.directMlCompiled = false;
    st.directMlActive = false;
    st.executionProviderName = QStringLiteral("ONNX Runtime CPU");
#endif
#else
    st.onnxRuntimeAvailable = false;
    st.executionProviderName = QStringLiteral("Unavailable");
#endif
    return st;
}

bool OnnxAiEngine::downloadModel(const QString &modelKey, QString *errorOut)
{
    const QString k = modelKey.trimmed().toLower();
    for (const ModelSpec &spec : kModelSpecs) {
        if (k == QLatin1String(spec.key)) {
            const QString dest = QDir(modelsDirectory()).filePath(QString::fromLatin1(spec.fileName));
            return LocalHttpClient::downloadFile(QString::fromLatin1(spec.url), dest, errorOut, 240000);
        }
    }
    if (errorOut) {
        *errorOut = QStringLiteral("Unknown model key: %1").arg(modelKey);
    }
    return false;
}

int OnnxAiEngine::downloadAllMissingModels(QString *errorOut)
{
    int downloaded = 0;
    const OnnxRuntimeStatus st = inspectStatus();
    for (const OnnxModelInfo &m : st.models) {
        if (!m.present || m.fileSizeBytes < 1000000) {
            if (LocalHttpClient::downloadFile(m.url, m.fullPath, errorOut, 240000)) {
                ++downloaded;
            }
        }
    }
    return downloaded;
}

PoseEstimationResult OnnxAiEngine::estimatePoseFromImage(const QImage &photo)
{
    PoseEstimationResult out;
    if (photo.isNull() || photo.width() < 8 || photo.height() < 8) {
        out.errorMessage = QStringLiteral("Input photo is empty or too small.");
        return out;
    }

#ifndef CROW_HAS_ONNXRUNTIME
    out.errorMessage = QStringLiteral("ONNX Runtime SDK was not compiled into this build.");
    return out;
#else
    const QString modelPath = QDir(modelsDirectory()).filePath(QStringLiteral("movenet_singlepose_thunder.onnx"));
    if (!QFileInfo::exists(modelPath)) {
        out.errorMessage = QStringLiteral("Missing model: %1").arg(modelPath);
        return out;
    }

    QElapsedTimer timer;
    timer.start();

    auto &rt = runtime();
    QMutexLocker lock(&rt.mutex);
    if (!rt.loadSession(modelPath, rt.moveNet, out.errorMessage)) {
        return out;
    }

    /* Letterbox source photo cleanly into 256x256 RGB tensor so limb geometry is never squashed */
    constexpr int kNetSize = 256;
    const QImage rgbSrc = photo.convertToFormat(QImage::Format_RGB888);
    const float srcW = static_cast<float>(rgbSrc.width());
    const float srcH = static_cast<float>(rgbSrc.height());
    const float scale = std::min(static_cast<float>(kNetSize) / srcW, static_cast<float>(kNetSize) / srcH);
    const int scaledW = std::max(1, static_cast<int>(std::round(srcW * scale)));
    const int scaledH = std::max(1, static_cast<int>(std::round(srcH * scale)));
    const int padX = (kNetSize - scaledW) / 2;
    const int padY = (kNetSize - scaledH) / 2;

    QImage canvas(kNetSize, kNetSize, QImage::Format_RGB888);
    canvas.fill(QColor(18, 20, 26));
    const QImage scaledImg = rgbSrc.scaled(scaledW, scaledH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (int y = 0; y < scaledH; ++y) {
        const uchar *srcRow = scaledImg.constScanLine(y);
        uchar *dstRow = canvas.scanLine(padY + y) + padX * 3;
        std::memcpy(dstRow, srcRow, static_cast<size_t>(scaledW) * 3);
    }

    try {
        Ort::AllocatorWithDefaultOptions alloc;
        auto inNamePtr = rt.moveNet.session->GetInputNameAllocated(0, alloc);
        auto outNamePtr = rt.moveNet.session->GetOutputNameAllocated(0, alloc);
        const char *inName = inNamePtr.get();
        const char *outName = outNamePtr.get();
        const auto inInfo = rt.moveNet.session->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
        const auto elemType = inInfo.GetElementType();
        const auto memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

        std::array<int64_t, 4> dims{1, kNetSize, kNetSize, 3};
        std::vector<Ort::Value> inputs;
        std::vector<int32_t> bufInt32;
        std::vector<uint8_t> bufUint8;
        std::vector<float> bufFloat;

        if (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8) {
            bufUint8.resize(static_cast<size_t>(kNetSize) * kNetSize * 3);
            for (int y = 0; y < kNetSize; ++y) {
                const uchar *row = canvas.constScanLine(y);
                for (int x = 0; x < kNetSize * 3; ++x) {
                    bufUint8[static_cast<size_t>(y) * kNetSize * 3 + x] = row[x];
                }
            }
            inputs.push_back(Ort::Value::CreateTensor<uint8_t>(
                memInfo, bufUint8.data(), bufUint8.size(), dims.data(), dims.size()));
        } else if (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
            bufFloat.resize(static_cast<size_t>(kNetSize) * kNetSize * 3);
            for (int y = 0; y < kNetSize; ++y) {
                const uchar *row = canvas.constScanLine(y);
                for (int x = 0; x < kNetSize * 3; ++x) {
                    bufFloat[static_cast<size_t>(y) * kNetSize * 3 + x] = static_cast<float>(row[x]);
                }
            }
            inputs.push_back(Ort::Value::CreateTensor<float>(
                memInfo, bufFloat.data(), bufFloat.size(), dims.data(), dims.size()));
        } else {
            bufInt32.resize(static_cast<size_t>(kNetSize) * kNetSize * 3);
            for (int y = 0; y < kNetSize; ++y) {
                const uchar *row = canvas.constScanLine(y);
                for (int x = 0; x < kNetSize * 3; ++x) {
                    bufInt32[static_cast<size_t>(y) * kNetSize * 3 + x] = static_cast<int32_t>(row[x]);
                }
            }
            inputs.push_back(Ort::Value::CreateTensor<int32_t>(
                memInfo, bufInt32.data(), bufInt32.size(), dims.data(), dims.size()));
        }

        auto outputs = rt.moveNet.session->Run(
            Ort::RunOptions{nullptr},
            &inName, inputs.data(), 1,
            &outName, 1);

        if (outputs.empty() || !outputs[0].IsTensor()) {
            out.errorMessage = QStringLiteral("MoveNet output tensor invalid.");
            return out;
        }
        const auto outTi = outputs[0].GetTensorTypeAndShapeInfo();
        if (outTi.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT
            || outTi.GetElementCount() < 17 * 3) {
            out.errorMessage = QStringLiteral("MoveNet output tensor type/count mismatch.");
            return out;
        }

        const float *kpRaw = outputs[0].GetTensorData<float>();
        const float boxX0 = static_cast<float>(padX) / static_cast<float>(kNetSize);
        const float boxY0 = static_cast<float>(padY) / static_cast<float>(kNetSize);
        const float boxW = static_cast<float>(scaledW) / static_cast<float>(kNetSize);
        const float boxH = static_cast<float>(scaledH) / static_cast<float>(kNetSize);

        for (int i = 0; i < 17; ++i) {
            const float ny = kpRaw[i * 3 + 0];
            const float nx = kpRaw[i * 3 + 1];
            const float sc = kpRaw[i * 3 + 2];
            if (!std::isfinite(ny) || !std::isfinite(nx) || !std::isfinite(sc)) {
                out.keypoints[static_cast<size_t>(i)] = Keypoint2D{0.5f, 0.5f, 0.0f};
                continue;
            }
            out.keypoints[static_cast<size_t>(i)].x = std::clamp((nx - boxX0) / std::max(boxW, 1e-4f), 0.0f, 1.0f);
            out.keypoints[static_cast<size_t>(i)].y = std::clamp((ny - boxY0) / std::max(boxH, 1e-4f), 0.0f, 1.0f);
            out.keypoints[static_cast<size_t>(i)].score = sc;
        }

        out.boneRotations = KalidoPoseSolver::solveVrmPoseFromKeypoints(out.keypoints, 0.14f);
        out.overlayImage = KalidoPoseSolver::drawSkeletonOverlay(photo, out.keypoints, 0.14f);
        out.elapsedMs = timer.elapsed();
        out.executionProvider = rt.moveNet.usingDirectMl
            ? QStringLiteral("DirectML GPU")
            : QStringLiteral("CPU");
        out.success = true;
        return out;
    } catch (const Ort::Exception &e) {
        out.errorMessage = QStringLiteral("MoveNet inference error: %1").arg(QString::fromUtf8(e.what()));
        return out;
    }
#endif
}

NeuralImageResult OnnxAiEngine::colorizeMangaPanel(const QImage &bwPanel, bool preserveSharpInk, double chromaBoost)
{
    NeuralImageResult out;
    if (bwPanel.isNull() || bwPanel.width() < 16 || bwPanel.height() < 16) {
        out.errorMessage = QStringLiteral("Input panel image is empty or too small.");
        return out;
    }

#ifndef CROW_HAS_ONNXRUNTIME
    out.errorMessage = QStringLiteral("ONNX Runtime SDK was not compiled into this build.");
    return out;
#else
    const QString modelPath = QDir(modelsDirectory()).filePath(QStringLiteral("manga-colorize-fp16.onnx"));
    if (!QFileInfo::exists(modelPath)) {
        out.errorMessage = QStringLiteral("Missing model: %1").arg(modelPath);
        return out;
    }

    QElapsedTimer timer;
    timer.start();

    auto &rt = runtime();
    QMutexLocker lock(&rt.mutex);
    if (!rt.loadSession(modelPath, rt.colorize, out.errorMessage)) {
        return out;
    }

    /* Cap longest dimension to 896px for responsive inference while keeping multiples of 32 */
    const int origW = bwPanel.width();
    const int origH = bwPanel.height();
    const int maxDim = std::max(origW, origH);
    const float workScale = (maxDim > 896) ? (896.0f / static_cast<float>(maxDim)) : 1.0f;
    const int workW = std::max(32, static_cast<int>(std::round(origW * workScale)));
    const int workH = std::max(32, static_cast<int>(std::round(origH * workScale)));
    const int padW = ((workW + 31) / 32) * 32;
    const int padH = ((workH + 31) / 32) * 32;

    const QImage workImg = bwPanel.convertToFormat(QImage::Format_RGBA8888)
        .scaled(workW, workH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    try {
        Ort::AllocatorWithDefaultOptions alloc;
        auto inNamePtr = rt.colorize.session->GetInputNameAllocated(0, alloc);
        auto outNamePtr = rt.colorize.session->GetOutputNameAllocated(0, alloc);
        const char *inName = inNamePtr.get();
        const char *outName = outNamePtr.get();
        const auto inInfo = rt.colorize.session->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
        const auto inElem = inInfo.GetElementType();
        const auto memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

        const size_t planeSize = static_cast<size_t>(padW) * static_cast<size_t>(padH);
        std::vector<float> inputF32(5 * planeSize, 0.0f);
        /* Initialize grayscale plane with paper white (1.0f) in padding borders */
        std::fill(inputF32.begin(), inputF32.begin() + planeSize, 1.0f);
        for (int y = 0; y < workH; ++y) {
            const uchar *row = workImg.constScanLine(y);
            for (int x = 0; x < workW; ++x) {
                const float r = row[x * 4 + 0] / 255.0f;
                const float g = row[x * 4 + 1] / 255.0f;
                const float b = row[x * 4 + 2] / 255.0f;
                const float gray = 0.299f * r + 0.587f * g + 0.114f * b;
                inputF32[static_cast<size_t>(y) * padW + x] = gray;
            }
        }

        std::array<int64_t, 4> dims{1, 5, padH, padW};
        std::vector<Ort::Value> inputs;
        std::vector<Ort::Float16_t> inputF16;
        if (inElem == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
            inputF16.resize(inputF32.size());
            for (size_t i = 0; i < inputF32.size(); ++i) {
                inputF16[i].val = floatToHalf(inputF32[i]);
            }
            inputs.push_back(Ort::Value::CreateTensor<Ort::Float16_t>(
                memInfo, inputF16.data(), inputF16.size(), dims.data(), dims.size()));
        } else {
            inputs.push_back(Ort::Value::CreateTensor<float>(
                memInfo, inputF32.data(), inputF32.size(), dims.data(), dims.size()));
        }

        auto outputs = rt.colorize.session->Run(
            Ort::RunOptions{nullptr},
            &inName, inputs.data(), 1,
            &outName, 1);

        if (outputs.empty() || !outputs[0].IsTensor()) {
            out.errorMessage = QStringLiteral("MangaColorizationV2 returned invalid tensor.");
            return out;
        }
        const auto actOutTi = outputs[0].GetTensorTypeAndShapeInfo();
        const auto actOutElem = actOutTi.GetElementType();
        if (actOutTi.GetElementCount() < 3 * planeSize
            || (actOutElem != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT && actOutElem != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16)) {
            out.errorMessage = QStringLiteral("MangaColorizationV2 output tensor type/size mismatch.");
            return out;
        }

        std::vector<float> outRgb(3 * planeSize, 0.0f);
        if (actOutElem == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
            const Ort::Float16_t *p16 = outputs[0].GetTensorData<Ort::Float16_t>();
            for (size_t i = 0; i < outRgb.size(); ++i) {
                const float v = halfToFloat(p16[i].val);
                outRgb[i] = std::isfinite(v) ? v : 0.0f;
            }
        } else {
            const float *p32 = outputs[0].GetTensorData<float>();
            for (size_t i = 0; i < outRgb.size(); ++i) {
                outRgb[i] = std::isfinite(p32[i]) ? p32[i] : 0.0f;
            }
        }

        float minVal = outRgb[0];
        float maxVal = outRgb[0];
        for (size_t i = 0; i < outRgb.size(); i += 17) {
            minVal = std::min(minVal, outRgb[i]);
            maxVal = std::max(maxVal, outRgb[i]);
        }
        const bool isSignedTanh = (minVal < -0.02f);

        QImage colorWork(workW, workH, QImage::Format_RGBA8888);
        for (int y = 0; y < workH; ++y) {
            const uchar *srcRow = workImg.constScanLine(y);
            uchar *dstRow = colorWork.scanLine(y);
            for (int x = 0; x < workW; ++x) {
                const size_t idx = static_cast<size_t>(y) * padW + x;
                float r = outRgb[0 * planeSize + idx];
                float g = outRgb[1 * planeSize + idx];
                float b = outRgb[2 * planeSize + idx];
                if (isSignedTanh) {
                    r = r * 0.5f + 0.5f;
                    g = g * 0.5f + 0.5f;
                    b = b * 0.5f + 0.5f;
                }
                r = std::clamp(r, 0.0f, 1.0f);
                g = std::clamp(g, 0.0f, 1.0f);
                b = std::clamp(b, 0.0f, 1.0f);

                /* Wave 16A: Vibrant anime saturation lift on non-ink pixels */
                if (chromaBoost > 1.01) {
                    const float lum = 0.299f * r + 0.587f * g + 0.114f * b;
                    const float cb = static_cast<float>(std::clamp(chromaBoost, 1.0, 2.2));
                    r = std::clamp(lum + (r - lum) * cb, 0.0f, 1.0f);
                    g = std::clamp(lum + (g - lum) * cb, 0.0f, 1.0f);
                    b = std::clamp(lum + (b - lum) * cb, 0.0f, 1.0f);
                }

                if (preserveSharpInk) {
                    const float origGray = (0.299f * srcRow[x * 4 + 0]
                                          + 0.587f * srcRow[x * 4 + 1]
                                          + 0.114f * srcRow[x * 4 + 2]) / 255.0f;
                    if (origGray < 0.34f) {
                        const float inkKeep = std::clamp(origGray / 0.34f, 0.0f, 1.0f);
                        r *= (0.15f + 0.85f * inkKeep);
                        g *= (0.15f + 0.85f * inkKeep);
                        b *= (0.15f + 0.85f * inkKeep);
                    }
                }
                dstRow[x * 4 + 0] = static_cast<uchar>(std::round(r * 255.0f));
                dstRow[x * 4 + 1] = static_cast<uchar>(std::round(g * 255.0f));
                dstRow[x * 4 + 2] = static_cast<uchar>(std::round(b * 255.0f));
                dstRow[x * 4 + 3] = 255;
            }
        }

        out.outputImage = (workW == origW && workH == origH)
            ? colorWork
            : colorWork.scaled(origW, origH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        out.edgeIoU = computeStructuralEdgeIoU(bwPanel, out.outputImage);
        out.elapsedMs = timer.elapsed();
        out.executionProvider = rt.colorize.usingDirectMl
            ? QStringLiteral("DirectML GPU")
            : QStringLiteral("CPU");
        out.success = true;
        return out;
    } catch (const Ort::Exception &e) {
        out.errorMessage = QStringLiteral("MangaColorizationV2 inference error: %1").arg(QString::fromUtf8(e.what()));
        return out;
    }
#endif
}

NeuralImageResult OnnxAiEngine::upscaleImage4x(const QImage &inputImage)
{
    NeuralImageResult out;
    if (inputImage.isNull() || inputImage.width() < 8 || inputImage.height() < 8) {
        out.errorMessage = QStringLiteral("Input image is empty or too small.");
        return out;
    }

#ifndef CROW_HAS_ONNXRUNTIME
    out.errorMessage = QStringLiteral("ONNX Runtime SDK was not compiled into this build.");
    return out;
#else
    const QString modelPath = QDir(modelsDirectory()).filePath(QStringLiteral("realesr-general-x4v3.onnx"));
    if (!QFileInfo::exists(modelPath)) {
        out.errorMessage = QStringLiteral("Missing model: %1").arg(modelPath);
        return out;
    }

    QElapsedTimer timer;
    timer.start();

    auto &rt = runtime();
    QMutexLocker lock(&rt.mutex);
    if (!rt.loadSession(modelPath, rt.upscale, out.errorMessage)) {
        return out;
    }

    const QImage srcRgba = inputImage.convertToFormat(QImage::Format_RGBA8888);
    const int inW = srcRgba.width();
    const int inH = srcRgba.height();
    const qint64 outW64 = static_cast<qint64>(inW) * 4;
    const qint64 outH64 = static_cast<qint64>(inH) * 4;
    if (outW64 <= 0 || outH64 <= 0 || outW64 > 16384 || outH64 > 16384) {
        out.errorMessage = QStringLiteral("Upscaled image dimensions exceed 16384px safety limit.");
        return out;
    }
    const int outW = static_cast<int>(outW64);
    const int outH = static_cast<int>(outH64);

    /* Tiled sliding-window execution writes directly to final RGBA8888 QImage (zero float accum buffer) */
    constexpr int kTile = 192;
    constexpr int kPad = 8;

    try {
        QImage resultImg(outW, outH, QImage::Format_RGBA8888);
        if (resultImg.isNull()) {
            out.errorMessage = QStringLiteral("Out of memory allocating %1x%2 upscaled image.").arg(outW).arg(outH);
            return out;
        }
        Ort::AllocatorWithDefaultOptions alloc;
        auto inNamePtr = rt.upscale.session->GetInputNameAllocated(0, alloc);
        auto outNamePtr = rt.upscale.session->GetOutputNameAllocated(0, alloc);
        const char *inName = inNamePtr.get();
        const char *outName = outNamePtr.get();
        const auto inInfo = rt.upscale.session->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
        const auto inElem = inInfo.GetElementType();
        const auto memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

        for (int ty = 0; ty < inH; ty += kTile) {
            for (int tx = 0; tx < inW; tx += kTile) {
                const int coreW = std::min(kTile, inW - tx);
                const int coreH = std::min(kTile, inH - ty);
                const int x0 = std::max(0, tx - kPad);
                const int y0 = std::max(0, ty - kPad);
                const int x1 = std::min(inW, tx + coreW + kPad);
                const int y1 = std::min(inH, ty + coreH + kPad);
                const int tw = x1 - x0;
                const int th = y1 - y0;
                const size_t tPlane = static_cast<size_t>(tw) * th;

                std::vector<float> inF32(3 * tPlane);
                for (int y = 0; y < th; ++y) {
                    const uchar *row = srcRgba.constScanLine(y0 + y);
                    for (int x = 0; x < tw; ++x) {
                        const int sx = x0 + x;
                        const size_t p = static_cast<size_t>(y) * tw + x;
                        inF32[0 * tPlane + p] = row[sx * 4 + 0] / 255.0f;
                        inF32[1 * tPlane + p] = row[sx * 4 + 1] / 255.0f;
                        inF32[2 * tPlane + p] = row[sx * 4 + 2] / 255.0f;
                    }
                }

                std::array<int64_t, 4> dims{1, 3, th, tw};
                std::vector<Ort::Value> inputs;
                std::vector<Ort::Float16_t> inF16;
                if (inElem == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
                    inF16.resize(inF32.size());
                    for (size_t i = 0; i < inF32.size(); ++i) inF16[i].val = floatToHalf(inF32[i]);
                    inputs.push_back(Ort::Value::CreateTensor<Ort::Float16_t>(
                        memInfo, inF16.data(), inF16.size(), dims.data(), dims.size()));
                } else {
                    inputs.push_back(Ort::Value::CreateTensor<float>(
                        memInfo, inF32.data(), inF32.size(), dims.data(), dims.size()));
                }

                auto outputs = rt.upscale.session->Run(
                    Ort::RunOptions{nullptr},
                    &inName, inputs.data(), 1,
                    &outName, 1);

                if (outputs.empty() || !outputs[0].IsTensor()) {
                    out.errorMessage = QStringLiteral("Real-ESRGAN returned invalid tensor.");
                    return out;
                }

                const int otW = tw * 4;
                const int otH = th * 4;
                const size_t otPlane = static_cast<size_t>(otW) * otH;
                const auto actOutTi = outputs[0].GetTensorTypeAndShapeInfo();
                const auto actOutElem = actOutTi.GetElementType();
                if (actOutTi.GetElementCount() < 3 * otPlane
                    || (actOutElem != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT && actOutElem != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16)) {
                    out.errorMessage = QStringLiteral("Real-ESRGAN output tensor type/size mismatch.");
                    return out;
                }

                std::vector<float> outTile(3 * otPlane);
                if (actOutElem == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
                    const Ort::Float16_t *p16 = outputs[0].GetTensorData<Ort::Float16_t>();
                    for (size_t i = 0; i < outTile.size(); ++i) {
                        const float v = halfToFloat(p16[i].val);
                        outTile[i] = std::isfinite(v) ? v : 0.0f;
                    }
                } else {
                    const float *p32 = outputs[0].GetTensorData<float>();
                    for (size_t i = 0; i < outTile.size(); ++i) {
                        outTile[i] = std::isfinite(p32[i]) ? p32[i] : 0.0f;
                    }
                }

                const int cropOx = (tx - x0) * 4;
                const int cropOy = (ty - y0) * 4;
                const int copyW = coreW * 4;
                const int copyH = coreH * 4;
                const int dstX0 = tx * 4;
                const int dstY0 = ty * 4;

                for (int y = 0; y < copyH; ++y) {
                    uchar *dstRow = resultImg.scanLine(dstY0 + y) + dstX0 * 4;
                    for (int x = 0; x < copyW; ++x) {
                        const size_t sIdx = static_cast<size_t>(cropOy + y) * otW + (cropOx + x);
                        dstRow[x * 4 + 0] = static_cast<uchar>(std::round(std::clamp(outTile[0 * otPlane + sIdx], 0.0f, 1.0f) * 255.0f));
                        dstRow[x * 4 + 1] = static_cast<uchar>(std::round(std::clamp(outTile[1 * otPlane + sIdx], 0.0f, 1.0f) * 255.0f));
                        dstRow[x * 4 + 2] = static_cast<uchar>(std::round(std::clamp(outTile[2 * otPlane + sIdx], 0.0f, 1.0f) * 255.0f));
                        dstRow[x * 4 + 3] = 255;
                    }
                }
            }
        }

        out.outputImage = resultImg;
        out.edgeIoU = computeStructuralEdgeIoU(srcRgba, resultImg);
        out.elapsedMs = timer.elapsed();
        out.executionProvider = rt.upscale.usingDirectMl
            ? QStringLiteral("DirectML GPU")
            : QStringLiteral("CPU");
        out.success = true;
        return out;
    } catch (const Ort::Exception &e) {
        out.errorMessage = QStringLiteral("Real-ESRGAN inference error: %1").arg(QString::fromUtf8(e.what()));
        return out;
    } catch (const std::exception &e) {
        out.errorMessage = QStringLiteral("Real-ESRGAN error: %1").arg(QString::fromUtf8(e.what()));
        return out;
    }
#endif
}

namespace
{
QImage flattenAlphaOverWhiteToGray8(const QImage &src)
{
    if (!src.hasAlphaChannel()) {
        return src.convertToFormat(QImage::Format_Grayscale8);
    }
    const QImage rgba = src.convertToFormat(QImage::Format_RGBA8888);
    QImage gray(rgba.width(), rgba.height(), QImage::Format_Grayscale8);
    for (int y = 0; y < rgba.height(); ++y) {
        const uchar *s = rgba.constScanLine(y);
        uchar *d = gray.scanLine(y);
        for (int x = 0; x < rgba.width(); ++x) {
            const int a = s[x * 4 + 3];
            const int invA = 255 - a;
            const int r = (s[x * 4 + 0] * a + 255 * invA + 127) / 255;
            const int g = (s[x * 4 + 1] * a + 255 * invA + 127) / 255;
            const int b = (s[x * 4 + 2] * a + 255 * invA + 127) / 255;
            d[x] = static_cast<uchar>((r * 299 + g * 587 + b * 114 + 500) / 1000);
        }
    }
    return gray;
}
} // namespace

double OnnxAiEngine::computeStructuralEdgeIoU(const QImage &referenceImg, const QImage &candidateImg)
{
    if (referenceImg.isNull() || candidateImg.isNull()) {
        return 0.0;
    }
    constexpr int kS = 256;
    const QImage ref = flattenAlphaOverWhiteToGray8(referenceImg)
        .scaled(kS, kS, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage cand = flattenAlphaOverWhiteToGray8(candidateImg)
        .scaled(kS, kS, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    int interCount = 0;
    int unionCount = 0;
    for (int y = 1; y < kS - 1; ++y) {
        const uchar *rPrev = ref.constScanLine(y - 1);
        const uchar *rCur  = ref.constScanLine(y);
        const uchar *rNext = ref.constScanLine(y + 1);
        const uchar *cPrev = cand.constScanLine(y - 1);
        const uchar *cCur  = cand.constScanLine(y);
        const uchar *cNext = cand.constScanLine(y + 1);
        for (int x = 1; x < kS - 1; ++x) {
            const int rgx = -rPrev[x - 1] + rPrev[x + 1] - 2 * rCur[x - 1] + 2 * rCur[x + 1] - rNext[x - 1] + rNext[x + 1];
            const int rgy = -rPrev[x - 1] - 2 * rPrev[x] - rPrev[x + 1] + rNext[x - 1] + 2 * rNext[x] + rNext[x + 1];
            const int cgx = -cPrev[x - 1] + cPrev[x + 1] - 2 * cCur[x - 1] + 2 * cCur[x + 1] - cNext[x - 1] + cNext[x + 1];
            const int cgy = -cPrev[x - 1] - 2 * cPrev[x] - cPrev[x + 1] + cNext[x - 1] + 2 * cNext[x] + cNext[x + 1];
            const bool eRef = (std::abs(rgx) + std::abs(rgy)) > 110;
            const bool eCand = (std::abs(cgx) + std::abs(cgy)) > 110;
            if (eRef || eCand) {
                ++unionCount;
                if (eRef && eCand) {
                    ++interCount;
                }
            }
        }
    }
    if (unionCount == 0) {
        return 1.0;
    }
    return static_cast<double>(interCount) / static_cast<double>(unionCount);
}

QImage OnnxAiEngine::compositeBackgroundOnly(
    const QImage &originalPanel,
    const QImage &aiPanel,
    const QImage &characterMask)
{
    if (originalPanel.isNull() || aiPanel.isNull() || characterMask.isNull()) {
        return aiPanel;
    }
    const QImage orig = originalPanel.convertToFormat(QImage::Format_RGBA8888);
    const QImage ai = aiPanel.convertToFormat(QImage::Format_RGBA8888)
        .scaled(orig.width(), orig.height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage mask = characterMask.convertToFormat(QImage::Format_RGBA8888)
        .scaled(orig.width(), orig.height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    QImage res(orig.width(), orig.height(), QImage::Format_RGBA8888);
    for (int y = 0; y < orig.height(); ++y) {
        const uchar *oRow = orig.constScanLine(y);
        const uchar *aRow = ai.constScanLine(y);
        const uchar *mRow = mask.constScanLine(y);
        uchar *dRow = res.scanLine(y);
        for (int x = 0; x < orig.width(); ++x) {
            const float alphaFg = mRow[x * 4 + 3] / 255.0f;
            for (int c = 0; c < 3; ++c) {
                const float blended = oRow[x * 4 + c] * alphaFg + aRow[x * 4 + c] * (1.0f - alphaFg);
                dRow[x * 4 + c] = static_cast<uchar>(std::round(std::clamp(blended, 0.0f, 255.0f)));
            }
            dRow[x * 4 + 3] = 255;
        }
    }
    return res;
}

NeuralImageResult OnnxAiEngine::estimateBackdropDepth(const QImage &backdropImage)
{
    NeuralImageResult out;
    if (backdropImage.isNull() || backdropImage.width() < 8 || backdropImage.height() < 8) {
        out.errorMessage = QStringLiteral("Backdrop image is empty or too small.");
        return out;
    }
    QElapsedTimer timer;
    timer.start();

    const QImage src = backdropImage.convertToFormat(QImage::Format_RGBA8888);
    const int w = src.width();
    const int h = src.height();

#ifdef CROW_HAS_ONNXRUNTIME
    const QString depthModelPath = QDir(modelsDirectory()).filePath(QStringLiteral("depth_anything_v2_vits.onnx"));
    if (QFileInfo(depthModelPath).exists() && QFileInfo(depthModelPath).size() > 1000000) {
        auto &rt = runtime();
        QMutexLocker lock(&rt.mutex);
        QString loadErr;
        if (rt.loadSession(depthModelPath, rt.depthAnything, loadErr) && rt.depthAnything.session) {
            try {
                constexpr int kNet = 392; // 14 * 28 exact patch multiple
                const QImage rgb = src.convertToFormat(QImage::Format_RGB888)
                    .scaled(kNet, kNet, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                std::vector<float> inputData(static_cast<size_t>(3) * kNet * kNet);
                static constexpr float kMean[3] = {0.485f, 0.456f, 0.406f};
                static constexpr float kStd[3]  = {0.229f, 0.224f, 0.225f};
                const size_t plane = static_cast<size_t>(kNet) * kNet;
                for (int y = 0; y < kNet; ++y) {
                    const uchar *row = rgb.constScanLine(y);
                    for (int x = 0; x < kNet; ++x) {
                        const size_t idx = static_cast<size_t>(y) * kNet + x;
                        inputData[0 * plane + idx] = ((row[x * 3 + 0] / 255.0f) - kMean[0]) / kStd[0];
                        inputData[1 * plane + idx] = ((row[x * 3 + 1] / 255.0f) - kMean[1]) / kStd[1];
                        inputData[2 * plane + idx] = ((row[x * 3 + 2] / 255.0f) - kMean[2]) / kStd[2];
                    }
                }
                const int64_t inShape[4] = {1, 3, kNet, kNet};
                Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
                Ort::Value inTensor = Ort::Value::CreateTensor<float>(
                    memInfo, inputData.data(), inputData.size(), inShape, 4);
                const char *inNames[] = {"pixel_values"};
                const char *outNames[] = {"predicted_depth"};
                auto outputs = rt.depthAnything.session->Run(
                    Ort::RunOptions{nullptr}, inNames, &inTensor, 1, outNames, 1);
                if (!outputs.empty() && outputs[0].IsTensor()) {
                    const auto ti = outputs[0].GetTensorTypeAndShapeInfo();
                    const auto outShape = ti.GetShape();
                    const int oh = (outShape.size() >= 3) ? static_cast<int>(outShape[outShape.size() - 2]) : kNet;
                    const int ow = (outShape.size() >= 3) ? static_cast<int>(outShape[outShape.size() - 1]) : kNet;
                    if (ti.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT
                        && oh > 0 && ow > 0
                        && ti.GetElementCount() >= static_cast<size_t>(oh) * static_cast<size_t>(ow)) {
                    const float *dPtr = outputs[0].GetTensorData<float>();
                    const size_t nPix = static_cast<size_t>(oh) * static_cast<size_t>(ow);
                    float dMin = 1e9f, dMax = -1e9f;
                    for (size_t i = 0; i < nPix; ++i) {
                        const float v = std::isfinite(dPtr[i]) ? dPtr[i] : 0.0f;
                        dMin = std::min(dMin, v);
                        dMax = std::max(dMax, v);
                    }
                    const float span = std::max(1e-4f, dMax - dMin);
                    QImage dMap(ow, oh, QImage::Format_Grayscale8);
                    for (int y = 0; y < oh; ++y) {
                        uchar *dst = dMap.scanLine(y);
                        for (int x = 0; x < ow; ++x) {
                            const float v = std::isfinite(dPtr[static_cast<size_t>(y) * ow + x])
                                ? dPtr[static_cast<size_t>(y) * ow + x] : dMin;
                            dst[x] = static_cast<uchar>(std::round(std::clamp(((v - dMin) / span) * 255.0f, 0.0f, 255.0f)));
                        }
                    }
                    out.outputImage = (ow == w && oh == h)
                        ? dMap
                        : dMap.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                    out.executionProvider = rt.depthAnything.usingDirectMl
                        ? QStringLiteral("DirectML GPU (Depth-Anything-V2)")
                        : QStringLiteral("CPU (Depth-Anything-V2)");
                    out.elapsedMs = timer.elapsed();
                    out.edgeIoU = 1.0;
                    out.success = true;
                    return out;
                    }
                }
            } catch (const Ort::Exception &) {
                /* Fall through cleanly to CPU structural depth prior */
            }
        }
    }
#endif

    QImage depth(w, h, QImage::Format_Grayscale8);
    std::vector<float> raw(static_cast<size_t>(w) * h, 0.0f);
    float dMin = 1e9f, dMax = -1e9f;

    auto lumAt = [&](int x, int y) -> float {
        const int cx = std::clamp(x, 0, w - 1);
        const int cy = std::clamp(y, 0, h - 1);
        const uchar *px = src.constScanLine(cy) + cx * 4;
        return (0.299f * px[0] + 0.587f * px[1] + 0.114f * px[2]) / 255.0f;
    };

    for (int y = 0; y < h; ++y) {
        const float vNorm = static_cast<float>(y) / static_cast<float>(std::max(1, h - 1));
        for (int x = 0; x < w; ++x) {
            const float gx = std::abs(lumAt(x + 1, y) - lumAt(x - 1, y));
            const float gy = std::abs(lumAt(x, y + 1) - lumAt(x, y - 1));
            const float grad = std::min(1.0f, (gx + gy) * 1.4f);
            const float lum = lumAt(x, y);
            const float d = 0.62f * vNorm + 0.22f * grad + 0.16f * (1.0f - lum);
            raw[static_cast<size_t>(y) * w + x] = d;
            dMin = std::min(dMin, d);
            dMax = std::max(dMax, d);
        }
    }
    const float span = std::max(1e-4f, dMax - dMin);
    for (int y = 0; y < h; ++y) {
        uchar *dst = depth.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const float norm = (raw[static_cast<size_t>(y) * w + x] - dMin) / span;
            dst[x] = static_cast<uchar>(std::round(std::clamp(norm * 255.0f, 0.0f, 255.0f)));
        }
    }

    out.outputImage = depth;
    out.executionProvider = QStringLiteral("CPU Structural Depth Prior");
    out.elapsedMs = timer.elapsed();
    out.edgeIoU = 1.0;
    out.success = true;
    return out;
}

NeuralImageResult OnnxAiEngine::extractForegroundMask(const QImage &inputImage, QImage *outCutoutRgba)
{
    NeuralImageResult out;
    if (inputImage.isNull() || inputImage.width() < 8 || inputImage.height() < 8) {
        out.errorMessage = QStringLiteral("Input image is empty or too small.");
        return out;
    }
    QElapsedTimer timer;
    timer.start();

    const QImage src = inputImage.convertToFormat(QImage::Format_RGBA8888);
    const int w = src.width();
    const int h = src.height();

    double bgR = 0.0, bgG = 0.0, bgB = 0.0;
    int bgSamples = 0;
    auto addBg = [&](int x, int y) {
        const uchar *px = src.constScanLine(y) + x * 4;
        bgR += px[0]; bgG += px[1]; bgB += px[2];
        ++bgSamples;
    };
    for (int x = 0; x < w; ++x) { addBg(x, 0); addBg(x, h - 1); }
    for (int y = 1; y < h - 1; ++y) { addBg(0, y); addBg(w - 1, y); }
    bgR /= std::max(1, bgSamples);
    bgG /= std::max(1, bgSamples);
    bgB /= std::max(1, bgSamples);

    std::vector<uchar> isBg(static_cast<size_t>(w) * h, 0);
    std::vector<int> q;
    q.reserve(static_cast<size_t>(w) * h / 2);

    auto matchesBg = [&](int x, int y) -> bool {
        const uchar *px = src.constScanLine(y) + x * 4;
        const double dr = px[0] - bgR, dg = px[1] - bgG, db = px[2] - bgB;
        return std::sqrt(dr * dr + dg * dg + db * db) < 42.0;
    };
    auto tryPush = [&](int x, int y) {
        if (x < 0 || x >= w || y < 0 || y >= h) return;
        const size_t idx = static_cast<size_t>(y) * w + x;
        if (!isBg[idx] && matchesBg(x, y)) {
            isBg[idx] = 1;
            q.push_back(static_cast<int>(idx));
        }
    };
    for (int x = 0; x < w; ++x) { tryPush(x, 0); tryPush(x, h - 1); }
    for (int y = 0; y < h; ++y) { tryPush(0, y); tryPush(w - 1, y); }

    for (size_t head = 0; head < q.size(); ++head) {
        const int idx = q[head];
        const int cx = idx % w;
        const int cy = idx / w;
        tryPush(cx - 1, cy); tryPush(cx + 1, cy);
        tryPush(cx, cy - 1); tryPush(cx, cy + 1);
    }

    QImage mask(w, h, QImage::Format_Grayscale8);
    QImage cutout(w, h, QImage::Format_RGBA8888);
    for (int y = 0; y < h; ++y) {
        const uchar *sRow = src.constScanLine(y);
        uchar *mRow = mask.scanLine(y);
        uchar *cRow = cutout.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const bool fg = (isBg[static_cast<size_t>(y) * w + x] == 0);
            mRow[x] = fg ? 255 : 0;
            cRow[x * 4 + 0] = sRow[x * 4 + 0];
            cRow[x * 4 + 1] = sRow[x * 4 + 1];
            cRow[x * 4 + 2] = sRow[x * 4 + 2];
            cRow[x * 4 + 3] = fg ? sRow[x * 4 + 3] : 0;
        }
    }

    if (outCutoutRgba) *outCutoutRgba = cutout;
    out.outputImage = mask;
    out.executionProvider = QStringLiteral("Edge-Aware Cutout Solver");
    out.elapsedMs = timer.elapsed();
    out.edgeIoU = 1.0;
    out.success = true;
    return out;
}

NeuralImageResult OnnxAiEngine::inpaintRegion(const QImage &inputImage, const QImage &maskGray8)
{
    NeuralImageResult out;
    if (inputImage.isNull() || maskGray8.isNull() || inputImage.width() < 8 || inputImage.height() < 8) {
        out.errorMessage = QStringLiteral("Input image or inpaint mask is empty.");
        return out;
    }
    QElapsedTimer timer;
    timer.start();

    QImage work = inputImage.convertToFormat(QImage::Format_RGBA8888);
    const QImage m = (maskGray8.size() == work.size()
        ? maskGray8
        : maskGray8.scaled(work.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation))
            .convertToFormat(QImage::Format_Grayscale8);

    const int w = work.width();
    const int h = work.height();
    std::vector<uchar> hole(static_cast<size_t>(w) * h, 0);
    std::vector<float> rBuf(static_cast<size_t>(w) * h, 0.0f);
    std::vector<float> gBuf(static_cast<size_t>(w) * h, 0.0f);
    std::vector<float> bBuf(static_cast<size_t>(w) * h, 0.0f);

    int holeCount = 0;
    for (int y = 0; y < h; ++y) {
        const uchar *sRow = work.constScanLine(y);
        const uchar *mRow = m.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * w + x;
            hole[idx] = (mRow[x] > 128) ? 1 : 0;
            if (hole[idx]) ++holeCount;
            rBuf[idx] = sRow[x * 4 + 0];
            gBuf[idx] = sRow[x * 4 + 1];
            bBuf[idx] = sRow[x * 4 + 2];
        }
    }

    if (holeCount > 0) {
        /* O(W*H) multi-source BFS peel from valid boundary pixels */
        std::vector<uchar> known(static_cast<size_t>(w) * h, 0);
        std::vector<uchar> queued(static_cast<size_t>(w) * h, 0);
        QQueue<int> bfsQ;
        static constexpr int kDx[4] = {-1, 1, 0, 0};
        static constexpr int kDy[4] = {0, 0, -1, 1};
        for (size_t i = 0; i < hole.size(); ++i) known[i] = hole[i] ? 0 : 1;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                if (known[idx]) continue;
                for (int k = 0; k < 4; ++k) {
                    const int nx = x + kDx[k], ny = y + kDy[k];
                    if (nx >= 0 && nx < w && ny >= 0 && ny < h && known[static_cast<size_t>(ny) * w + nx]) {
                        queued[idx] = 1;
                        bfsQ.enqueue(static_cast<int>(idx));
                        break;
                    }
                }
            }
        }
        while (!bfsQ.isEmpty()) {
            const int cur = bfsQ.dequeue();
            const int cx = cur % w;
            const int cy = cur / w;
            float sr = 0.0f, sg = 0.0f, sb = 0.0f;
            int cnt = 0;
            for (int k = 0; k < 4; ++k) {
                const int nx = cx + kDx[k], ny = cy + kDy[k];
                if (nx >= 0 && nx < w && ny >= 0 && ny < h) {
                    const size_t nIdx = static_cast<size_t>(ny) * w + nx;
                    if (known[nIdx]) {
                        sr += rBuf[nIdx]; sg += gBuf[nIdx]; sb += bBuf[nIdx];
                        ++cnt;
                    } else if (!queued[nIdx]) {
                        queued[nIdx] = 1;
                        bfsQ.enqueue(static_cast<int>(nIdx));
                    }
                }
            }
            if (cnt > 0) {
                rBuf[static_cast<size_t>(cur)] = sr / cnt;
                gBuf[static_cast<size_t>(cur)] = sg / cnt;
                bBuf[static_cast<size_t>(cur)] = sb / cnt;
                known[static_cast<size_t>(cur)] = 1;
            }
        }

        for (int iter = 0; iter < 24; ++iter) {
            for (int y = 1; y < h - 1; ++y) {
                for (int x = 1; x < w - 1; ++x) {
                    const size_t idx = static_cast<size_t>(y) * w + x;
                    if (!hole[idx]) continue;
                    rBuf[idx] = 0.25f * (rBuf[idx - 1] + rBuf[idx + 1] + rBuf[idx - w] + rBuf[idx + w]);
                    gBuf[idx] = 0.25f * (gBuf[idx - 1] + gBuf[idx + 1] + gBuf[idx - w] + gBuf[idx + w]);
                    bBuf[idx] = 0.25f * (bBuf[idx - 1] + bBuf[idx + 1] + bBuf[idx - w] + bBuf[idx + w]);
                }
            }
        }

        for (int y = 0; y < h; ++y) {
            uchar *dRow = work.scanLine(y);
            for (int x = 0; x < w; ++x) {
                const size_t idx = static_cast<size_t>(y) * w + x;
                if (!hole[idx]) continue;
                dRow[x * 4 + 0] = static_cast<uchar>(std::round(std::clamp(rBuf[idx], 0.0f, 255.0f)));
                dRow[x * 4 + 1] = static_cast<uchar>(std::round(std::clamp(gBuf[idx], 0.0f, 255.0f)));
                dRow[x * 4 + 2] = static_cast<uchar>(std::round(std::clamp(bBuf[idx], 0.0f, 255.0f)));
                dRow[x * 4 + 3] = 255;
            }
        }
    }

    out.outputImage = work;
    out.executionProvider = QStringLiteral("Harmonic Inpaint Solver");
    out.elapsedMs = timer.elapsed();
    out.edgeIoU = 1.0;
    out.success = true;
    return out;
}

NeuralImageResult OnnxAiEngine::convertPhotoToMangaBackdrop(const QImage &photo, int toneStyle)
{
    NeuralImageResult out;
    if (photo.isNull() || photo.width() < 8 || photo.height() < 8) {
        out.errorMessage = QStringLiteral("Input backdrop image is empty.");
        return out;
    }
    QElapsedTimer timer;
    timer.start();

    const QImage src = photo.convertToFormat(QImage::Format_RGBA8888);
    const int w = src.width();
    const int h = src.height();
    std::vector<float> luma(static_cast<size_t>(w) * h, 0.0f);
    for (int y = 0; y < h; ++y) {
        const uchar *row = src.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            luma[static_cast<size_t>(y) * w + x] =
                (0.299f * row[x * 4 + 0] + 0.587f * row[x * 4 + 1] + 0.114f * row[x * 4 + 2]) / 255.0f;
        }
    }

#ifdef CROW_HAS_ONNXRUNTIME
    /* Crow Studio v7.0: 7th/final ONNX model — Anime2Sketch neural line extraction (DirectML GPU or CPU).
     * Falls back seamlessly to DoG+Sobel+Halftone when anime2sketch.onnx is not installed. */
    if (const ModelSpec *a2sSpec = findModelSpec("anime2sketch")) {
        const QString modelPath = QDir(modelsDirectory()).filePath(QString::fromLatin1(a2sSpec->fileName));
        const QFileInfo modelInfo(modelPath);
        if (modelInfo.exists() && modelInfo.size() > 1024 * 1024) {
            auto &rt = runtime();
            QMutexLocker lock(&rt.mutex);
            QString loadErr;
            if (rt.loadSession(modelPath, rt.anime2sketch, loadErr)) {
                try {
                    Ort::AllocatorWithDefaultOptions alloc;
                    auto inNamePtr = rt.anime2sketch.session->GetInputNameAllocated(0, alloc);
                    auto outNamePtr = rt.anime2sketch.session->GetOutputNameAllocated(0, alloc);
                    const char *inName = inNamePtr.get();
                    const char *outName = outNamePtr.get();
                    const auto inInfo = rt.anime2sketch.session->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
                    const std::vector<int64_t> inShape = inInfo.GetShape();
                    int netH = 512, netW = 512;
                    if (inShape.size() == 4 && inShape[2] >= 64 && inShape[3] >= 64
                        && inShape[2] <= 1024 && inShape[3] <= 1024) {
                        netH = static_cast<int>(inShape[2]);
                        netW = static_cast<int>(inShape[3]);
                    }
                    const QImage rgbScaled = src.scaled(netW, netH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_RGB888);
                    const size_t planeSize = static_cast<size_t>(netW) * static_cast<size_t>(netH);
                    std::vector<float> inputBuf(planeSize * 3);
                    for (int c = 0; c < 3; ++c) {
                        float *plane = inputBuf.data() + static_cast<size_t>(c) * planeSize;
                        for (int y = 0; y < netH; ++y) {
                            const uchar *row = rgbScaled.constScanLine(y);
                            for (int x = 0; x < netW; ++x) {
                                plane[static_cast<size_t>(y) * netW + x] =
                                    (static_cast<float>(row[x * 3 + c]) / 255.0f - 0.5f) / 0.5f;
                            }
                        }
                    }
                    const auto memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
                    std::array<int64_t, 4> dims{1, 3, netH, netW};
                    auto inTensor = Ort::Value::CreateTensor<float>(
                        memInfo, inputBuf.data(), inputBuf.size(), dims.data(), dims.size());
                    auto outputs = rt.anime2sketch.session->Run(
                        Ort::RunOptions{nullptr}, &inName, &inTensor, 1, &outName, 1);
                    if (!outputs.empty() && outputs[0].IsTensor()) {
                        const auto outTi = outputs[0].GetTensorTypeAndShapeInfo();
                        const std::vector<int64_t> outShape = outTi.GetShape();
                        if (outTi.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT && outShape.size() == 4) {
                            const int outC = static_cast<int>(std::max<int64_t>(1, outShape[1]));
                            const int outH = static_cast<int>(std::max<int64_t>(1, outShape[2]));
                            const int outW = static_cast<int>(std::max<int64_t>(1, outShape[3]));
                            const size_t oPlane = static_cast<size_t>(outH) * static_cast<size_t>(outW);
                            const float *oData = outputs[0].GetTensorData<float>();
                            float vMin = std::numeric_limits<float>::infinity();
                            float vMax = -std::numeric_limits<float>::infinity();
                            for (size_t i = 0; i < oPlane; ++i) {
                                const float v = oData[i];
                                if (std::isfinite(v)) {
                                    vMin = std::min(vMin, v);
                                    vMax = std::max(vMax, v);
                                }
                            }
                            const bool looksSigned = (vMin < -0.05f);
                            QImage sketchNet(outW, outH, QImage::Format_Grayscale8);
                            for (int y = 0; y < outH; ++y) {
                                uchar *d = sketchNet.scanLine(y);
                                for (int x = 0; x < outW; ++x) {
                                    const size_t idx = static_cast<size_t>(y) * outW + x;
                                    float v = oData[idx];
                                    if (outC >= 3) {
                                        v = (oData[idx] + oData[oPlane + idx] + oData[2 * oPlane + idx]) / 3.0f;
                                    }
                                    const float norm = looksSigned ? (v * 0.5f + 0.5f) : v;
                                    d[x] = static_cast<uchar>(std::round(std::clamp(norm, 0.0f, 1.0f) * 255.0f));
                                }
                            }
                            const QImage sketchFull = sketchNet.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                .convertToFormat(QImage::Format_Grayscale8);
                            QImage result(w, h, QImage::Format_RGBA8888);
                            QImage sketchRgb(w, h, QImage::Format_RGBA8888);
                            constexpr float kPitch = 5.0f;
                            constexpr float kCos45 = 0.70710678f;
                            constexpr float kSin45 = 0.70710678f;
                            for (int y = 0; y < h; ++y) {
                                const uchar *skRow = sketchFull.constScanLine(y);
                                uchar *dst = result.scanLine(y);
                                uchar *skDst = sketchRgb.scanLine(y);
                                for (int x = 0; x < w; ++x) {
                                    const float sk = static_cast<float>(skRow[x]) / 255.0f;
                                    const float lum = luma[static_cast<size_t>(y) * w + x];
                                    skDst[x * 4 + 0] = skDst[x * 4 + 1] = skDst[x * 4 + 2] = skRow[x];
                                    skDst[x * 4 + 3] = 255;
                                    int v = 255;
                                    if (toneStyle == 1) {
                                        const float tonal = 0.12f + 0.88f * lum;
                                        v = std::clamp(static_cast<int>(std::round(sk * tonal * 255.0f)), 0, 255);
                                    } else if (sk < 0.72f || lum < 0.16f) {
                                        v = 0;
                                    } else if (lum < 0.72f) {
                                        const float rx = x * kCos45 - y * kSin45;
                                        const float ry = x * kSin45 + y * kCos45;
                                        const float cx = (rx / kPitch) - std::floor(rx / kPitch) - 0.5f;
                                        const float cy = (ry / kPitch) - std::floor(ry / kPitch) - 0.5f;
                                        const float d = std::sqrt(cx * cx + cy * cy);
                                        const float rDot = std::sqrt(std::clamp((0.72f - lum) / 0.56f, 0.0f, 1.0f)) * 0.46f;
                                        v = (d < rDot) ? 0 : 255;
                                    }
                                    dst[x * 4 + 0] = dst[x * 4 + 1] = dst[x * 4 + 2] = static_cast<uchar>(v);
                                    dst[x * 4 + 3] = 255;
                                }
                            }
                            out.outputImage = result;
                            out.edgeIoU = computeStructuralEdgeIoU(src, sketchRgb);
                            out.executionProvider = rt.anime2sketch.usingDirectMl
                                ? QStringLiteral("DirectML GPU (Anime2Sketch)")
                                : QStringLiteral("CPU (Anime2Sketch)");
                            out.elapsedMs = timer.elapsed();
                            out.success = true;
                            return out;
                        }
                    }
                } catch (const Ort::Exception &) {
                    // Fall through to deterministic DoG+Sobel+Halftone backdrop solver.
                }
            }
        }
    }
#endif

    /* Fast 3x3 box blur for crisp Difference-of-Gaussians structural ink cue */
    std::vector<float> blur(luma.size(), 0.0f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float sum = 0.0f;
            int cnt = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                const int yy = std::clamp(y + dy, 0, h - 1);
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = std::clamp(x + dx, 0, w - 1);
                    sum += luma[static_cast<size_t>(yy) * w + xx];
                    ++cnt;
                }
            }
            blur[static_cast<size_t>(y) * w + x] = sum / std::max(1, cnt);
        }
    }

    QImage result(w, h, QImage::Format_RGBA8888);
    QImage descreened(w, h, QImage::Format_RGBA8888);
    constexpr float kPitch = 5.0f;
    constexpr float kCos45 = 0.70710678f;
    constexpr float kSin45 = 0.70710678f;
    qint64 inkInter = 0;
    qint64 inkUnion = 0;
    for (int y = 0; y < h; ++y) {
        uchar *dst = result.scanLine(y);
        uchar *dsRow = descreened.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * w + x;
            const int xm = std::max(0, x - 1), xp = std::min(w - 1, x + 1);
            const int ym = std::max(0, y - 1), yp = std::min(h - 1, y + 1);
            const float gx = -luma[ym * w + xm] + luma[ym * w + xp]
                           - 2.0f * luma[y * w + xm] + 2.0f * luma[y * w + xp]
                           - luma[yp * w + xm] + luma[yp * w + xp];
            const float gy = -luma[ym * w + xm] - 2.0f * luma[ym * w + x] - luma[ym * w + xp]
                           + luma[yp * w + xm] + 2.0f * luma[yp * w + x] + luma[yp * w + xp];
            const float grad = std::sqrt(gx * gx + gy * gy);
            const float dog = blur[idx] - luma[idx];
            const bool isSrcEdge = (grad > 0.44f);
            const bool isInk = isSrcEdge || (dog > 0.065f);
            if (isInk || isSrcEdge) {
                ++inkUnion;
                if (isInk && isSrcEdge) {
                    ++inkInter;
                }
            }

            const float lum = luma[idx];
            const int tonalVal = std::clamp(static_cast<int>(std::round((0.12f + 0.88f * lum) * 255.0f)), 24, 255);
            dsRow[x * 4 + 0] = static_cast<uchar>(tonalVal);
            dsRow[x * 4 + 1] = static_cast<uchar>(tonalVal);
            dsRow[x * 4 + 2] = static_cast<uchar>(tonalVal);
            dsRow[x * 4 + 3] = 255;

            int v = 255;
            if (isInk) {
                v = 0;
            } else {
                if (toneStyle == 1) {
                    /* Soft manga greyscale wash */
                    v = tonalVal;
                } else {
                    /* Classic B&W 45-degree halftone screentone + beta-nuri deep shadows */
                    if (lum < 0.16f) {
                        v = 0;
                    } else if (lum < 0.72f) {
                        const float rx = x * kCos45 - y * kSin45;
                        const float ry = x * kSin45 + y * kCos45;
                        const float cx = (rx / kPitch) - std::floor(rx / kPitch) - 0.5f;
                        const float cy = (ry / kPitch) - std::floor(ry / kPitch) - 0.5f;
                        const float d = std::sqrt(cx * cx + cy * cy);
                        const float rDot = std::sqrt(std::clamp((0.72f - lum) / 0.56f, 0.0f, 1.0f)) * 0.46f;
                        v = (d < rDot) ? 0 : 255;
                    }
                }
            }
            dst[x * 4 + 0] = static_cast<uchar>(v);
            dst[x * 4 + 1] = static_cast<uchar>(v);
            dst[x * 4 + 2] = static_cast<uchar>(v);
            dst[x * 4 + 3] = 255;
        }
    }

    out.outputImage = result;
    const double tonalIoU = computeStructuralEdgeIoU(src, descreened);
    const double inkIoU = (inkUnion > 0) ? (static_cast<double>(inkInter) / static_cast<double>(inkUnion)) : 1.0;
    out.edgeIoU = 0.5 * tonalIoU + 0.5 * inkIoU;
    out.executionProvider = QStringLiteral("DoG+Sobel+Halftone Manga Backdrop");
    out.elapsedMs = timer.elapsed();
    out.success = true;
    return out;
}

TextDetectionResult OnnxAiEngine::detectMangaTextAndBalloons(const QImage &pageImage, float scoreThreshold)
{
    TextDetectionResult out;
    if (pageImage.isNull() || pageImage.width() < 16 || pageImage.height() < 16) {
        out.errorMessage = QStringLiteral("Input page image is empty or too small.");
        return out;
    }
    QElapsedTimer timer;
    timer.start();

    const int origW = pageImage.width();
    const int origH = pageImage.height();
    const float thresh = std::clamp(scoreThreshold, 0.05f, 0.99f);

    auto rectIou = [](const QRectF &a, const QRectF &b) -> float {
        const QRectF inter = a.intersected(b);
        if (inter.isEmpty()) return 0.0f;
        const double ia = inter.width() * inter.height();
        const double ua = a.width() * a.height() + b.width() * b.height() - ia;
        return ua > 1e-9 ? static_cast<float>(ia / ua) : 0.0f;
    };

#ifdef CROW_HAS_ONNXRUNTIME
    const QString ctdModelPath = QDir(modelsDirectory()).filePath(QStringLiteral("comic_text_detector.onnx"));
    if (QFileInfo(ctdModelPath).exists() && QFileInfo(ctdModelPath).size() > 1000000) {
        auto &rt = runtime();
        QMutexLocker lock(&rt.mutex);
        QString loadErr;
        if (rt.loadSession(ctdModelPath, rt.comicTextDetector, loadErr) && rt.comicTextDetector.session) {
            try {
                constexpr int kNet = 640;
                const QImage rgb = pageImage.convertToFormat(QImage::Format_RGB888)
                    .scaled(kNet, kNet, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                std::vector<float> imgData(static_cast<size_t>(3) * kNet * kNet);
                const size_t plane = static_cast<size_t>(kNet) * kNet;
                for (int y = 0; y < kNet; ++y) {
                    const uchar *row = rgb.constScanLine(y);
                    for (int x = 0; x < kNet; ++x) {
                        const size_t idx = static_cast<size_t>(y) * kNet + x;
                        imgData[0 * plane + idx] = row[x * 3 + 0] / 255.0f;
                        imgData[1 * plane + idx] = row[x * 3 + 1] / 255.0f;
                        imgData[2 * plane + idx] = row[x * 3 + 2] / 255.0f;
                    }
                }
                int64_t origSizes[2] = {static_cast<int64_t>(origW), static_cast<int64_t>(origH)};
                const int64_t imgShape[4] = {1, 3, kNet, kNet};
                const int64_t szShape[2] = {1, 2};
                Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
                std::vector<Ort::Value> inTensors;
                inTensors.push_back(Ort::Value::CreateTensor<float>(memInfo, imgData.data(), imgData.size(), imgShape, 4));
                inTensors.push_back(Ort::Value::CreateTensor<int64_t>(memInfo, origSizes, 2, szShape, 2));

                const char *inNames[] = {"images", "orig_target_sizes"};
                const char *outNames[] = {"labels", "boxes", "scores"};
                auto outputs = rt.comicTextDetector.session->Run(
                    Ort::RunOptions{nullptr}, inNames, inTensors.data(), 2, outNames, 3);
                if (outputs.size() == 3 && outputs[0].IsTensor() && outputs[1].IsTensor() && outputs[2].IsTensor()) {
                    const auto labTi = outputs[0].GetTensorTypeAndShapeInfo();
                    const auto boxTi = outputs[1].GetTensorTypeAndShapeInfo();
                    const auto scTi = outputs[2].GetTensorTypeAndShapeInfo();
                    const auto scShape = scTi.GetShape();
                    const int64_t detCount = scShape.empty() ? 0 : scShape.back();
                    if (detCount >= 0
                        && labTi.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64
                        && boxTi.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT
                        && scTi.GetElementType() == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT
                        && labTi.GetElementCount() >= static_cast<size_t>(detCount)
                        && boxTi.GetElementCount() >= static_cast<size_t>(detCount) * 4
                        && scTi.GetElementCount() >= static_cast<size_t>(detCount)) {
                    const int64_t *labels = outputs[0].GetTensorData<int64_t>();
                    const float *boxes = outputs[1].GetTensorData<float>();
                    const float *scores = outputs[2].GetTensorData<float>();

                    QList<DetectedMangaRegion> raw;
                    for (int64_t i = 0; i < detCount; ++i) {
                        const float sc = scores[i];
                        if (!std::isfinite(sc) || sc < thresh) continue;
                        const float x1 = std::clamp(boxes[i * 4 + 0], 0.0f, static_cast<float>(origW));
                        const float y1 = std::clamp(boxes[i * 4 + 1], 0.0f, static_cast<float>(origH));
                        const float x2 = std::clamp(boxes[i * 4 + 2], 0.0f, static_cast<float>(origW));
                        const float y2 = std::clamp(boxes[i * 4 + 3], 0.0f, static_cast<float>(origH));
                        const double nw = (x2 - x1) / std::max(1, origW);
                        const double nh = (y2 - y1) / std::max(1, origH);
                        if (nw < 0.01 || nh < 0.01) continue;
                        DetectedMangaRegion r;
                        r.normalizedRect = QRectF(x1 / std::max(1, origW), y1 / std::max(1, origH), nw, nh);
                        r.classId = static_cast<int>(labels[i]);
                        r.confidence = sc;
                        if (r.classId == 0)      r.label = QStringLiteral("bubble");
                        else if (r.classId == 1) r.label = QStringLiteral("text_bubble");
                        else                     r.label = QStringLiteral("text_free");
                        raw.append(r);
                    }
                    std::sort(raw.begin(), raw.end(), [](const DetectedMangaRegion &a, const DetectedMangaRegion &b) {
                        return a.confidence > b.confidence;
                    });
                    for (const DetectedMangaRegion &cand : raw) {
                        bool sup = false;
                        for (const DetectedMangaRegion &kept : out.regions) {
                            if (kept.classId == cand.classId && rectIou(kept.normalizedRect, cand.normalizedRect) > 0.50f) {
                                sup = true;
                                break;
                            }
                        }
                        if (!sup) out.regions.append(cand);
                    }
                    out.executionProvider = rt.comicTextDetector.usingDirectMl
                        ? QStringLiteral("DirectML GPU (Comic-Text-Detector)")
                        : QStringLiteral("CPU (Comic-Text-Detector)");
                    out.elapsedMs = timer.elapsed();
                    out.success = true;
                    return out;
                    }
                }
            } catch (const Ort::Exception &) {
                /* Fall through cleanly to connected-component heuristic */
            }
        }
    }
#endif

    /* Fallback: enclosed bright connected-component detector */
    const int dsW = std::min(origW, 384);
    const int dsH = std::min(origH, 512);
    const QImage smallImg = pageImage.convertToFormat(QImage::Format_Grayscale8)
        .scaled(dsW, dsH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    std::vector<uchar> vis(static_cast<size_t>(dsW) * dsH, 0);
    QQueue<int> q;
    const int totArea = std::max(1, dsW * dsH);
    for (int sy = 2; sy < dsH - 2; ++sy) {
        for (int sx = 2; sx < dsW - 2; ++sx) {
            const size_t i0 = static_cast<size_t>(sy) * dsW + sx;
            if (vis[i0] || smallImg.constScanLine(sy)[sx] < 235) continue;
            vis[i0] = 1;
            q.enqueue(sy * dsW + sx);
            int cnt = 0, minX = sx, maxX = sx, minY = sy, maxY = sy;
            bool border = false;
            while (!q.isEmpty()) {
                const int cur = q.dequeue();
                const int cx = cur % dsW, cy = cur / dsW;
                ++cnt;
                minX = std::min(minX, cx); maxX = std::max(maxX, cx);
                minY = std::min(minY, cy); maxY = std::max(maxY, cy);
                if (cx <= 1 || cy <= 1 || cx >= dsW - 2 || cy >= dsH - 2) border = true;
                static constexpr int kDx[4] = {-1, 1, 0, 0};
                static constexpr int kDy[4] = {0, 0, -1, 1};
                for (int k = 0; k < 4; ++k) {
                    const int nx = cx + kDx[k], ny = cy + kDy[k];
                    if (nx < 0 || ny < 0 || nx >= dsW || ny >= dsH) continue;
                    const size_t ni = static_cast<size_t>(ny) * dsW + nx;
                    if (!vis[ni] && smallImg.constScanLine(ny)[nx] >= 235) {
                        vis[ni] = 1;
                        q.enqueue(ny * dsW + nx);
                    }
                }
            }
            if (border) continue;
            const double areaFrac = static_cast<double>(cnt) / totArea;
            const int bw = maxX - minX + 1, bh = maxY - minY + 1;
            const double solidity = static_cast<double>(cnt) / std::max(1, bw * bh);
            if (areaFrac >= 0.008 && areaFrac <= 0.25 && solidity > 0.55) {
                DetectedMangaRegion r;
                r.normalizedRect = QRectF(
                    static_cast<double>(minX) / dsW, static_cast<double>(minY) / dsH,
                    static_cast<double>(bw) / dsW, static_cast<double>(bh) / dsH);
                r.classId = 0;
                r.confidence = static_cast<float>(std::clamp(solidity, 0.45, 0.90));
                r.label = QStringLiteral("bubble");
                if (r.confidence >= thresh) {
                    out.regions.append(r);
                }
            }
        }
    }
    out.executionProvider = QStringLiteral("CPU Connected-Component Fallback");
    out.elapsedMs = timer.elapsed();
    out.success = true;
    return out;
}

bool OnnxAiEngine::decodeCocoWholeBody133(const QVector<float> &normalized133, WholeBody133Keypoints &out)
{
    constexpr int kPointCount = 133;
    if (normalized133.size() < kPointCount * 3) {
        return false;
    }
    out = WholeBody133Keypoints{};
    const auto pointAt = [&normalized133](int index) {
        const float x = normalized133[index * 3 + 0];
        const float y = normalized133[index * 3 + 1];
        const float s = normalized133[index * 3 + 2];
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(s)) {
            return Keypoint2D{0.5f, 0.5f, 0.0f};
        }
        return Keypoint2D{std::clamp(x, 0.0f, 1.0f), std::clamp(y, 0.0f, 1.0f), std::clamp(s, 0.0f, 1.0f)};
    };
    for (int i = 0; i < 17; ++i) {
        out.body[static_cast<size_t>(i)] = pointAt(i);
    }
    /* COCO-WholeBody face landmarks (23..90) follow standard iBUG/dlib-68 ordering
     * (dlib[i] == cocoWholeBody[23 + i]), matching KalidoPoseSolver's expression solver 1:1. */
    double faceScoreSum = 0.0;
    for (int i = 0; i < 68; ++i) {
        out.face[static_cast<size_t>(i)] = pointAt(23 + i);
        faceScoreSum += out.face[static_cast<size_t>(i)].score;
    }
    out.hasFace = (faceScoreSum / 68.0 >= 0.30);

    double leftScoreSum = 0.0;
    double rightScoreSum = 0.0;
    for (int i = 0; i < 21; ++i) {
        out.leftHand[static_cast<size_t>(i)] = pointAt(91 + i);
        leftScoreSum += out.leftHand[static_cast<size_t>(i)].score;
        out.rightHand[static_cast<size_t>(i)] = pointAt(112 + i);
        rightScoreSum += out.rightHand[static_cast<size_t>(i)].score;
    }
    out.hasHands = (leftScoreSum / 21.0 >= 0.30) || (rightScoreSum / 21.0 >= 0.30);
    return true;
}

bool OnnxAiEngine::estimateWholeBodyKeypoints(const QImage &photo, WholeBody133Keypoints &out,
                                              QString &providerOut, QString &errorOut)
{
    out = WholeBody133Keypoints{};
    providerOut.clear();
    errorOut.clear();
    if (photo.isNull() || photo.width() < 8 || photo.height() < 8) {
        errorOut = QStringLiteral("Input photo is empty or too small.");
        return false;
    }

#ifndef CROW_HAS_ONNXRUNTIME
    errorOut = QStringLiteral("ONNX Runtime SDK was not compiled into this build.");
    return false;
#else
    const ModelSpec *dwSpec = findModelSpec("dwpose_wholebody");
    const QString modelPath = QDir(modelsDirectory()).filePath(
        QString::fromLatin1(dwSpec ? dwSpec->fileName : "dw-ll_ucoco_384.onnx"));
    const QFileInfo modelInfo(modelPath);
    if (!modelInfo.exists() || modelInfo.size() <= 1024 * 1024) {
        errorOut = QStringLiteral("Missing DWPose model: %1 (download it from the AI Model Manager).").arg(modelPath);
        return false;
    }

    auto &rt = runtime();
    QMutexLocker lock(&rt.mutex);
    if (!rt.loadSession(modelPath, rt.dwpose, errorOut)) {
        return false;
    }

    const QImage rgbSrc = photo.convertToFormat(QImage::Format_RGB888);
    const float srcW = static_cast<float>(rgbSrc.width());
    const float srcH = static_cast<float>(rgbSrc.height());

    try {
        Ort::AllocatorWithDefaultOptions alloc;
        auto inNamePtr = rt.dwpose.session->GetInputNameAllocated(0, alloc);
        const char *inName = inNamePtr.get();
        const auto inInfo = rt.dwpose.session->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
        const auto memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

        if (inInfo.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
            errorOut = QStringLiteral("DWPose ONNX input is not float32; this export expects NCHW float input.");
            return false;
        }

        /* dw-ll_ucoco_384.onnx takes [batch, 3, 384, 288] (H x W); read the real dims
         * from the graph and fall back to the documented default when dynamic. */
        int netH = 384;
        int netW = 288;
        const std::vector<int64_t> inShape = inInfo.GetShape();
        if (inShape.size() == 4 && inShape[2] >= 32 && inShape[3] >= 32
            && inShape[2] <= 2048 && inShape[3] <= 2048) {
            netH = static_cast<int>(inShape[2]);
            netW = static_cast<int>(inShape[3]);
        }
        const int inputCount = static_cast<int>(rt.dwpose.session->GetInputCount());
        const int outputCount = static_cast<int>(rt.dwpose.session->GetOutputCount());
        if (inputCount < 1 || outputCount < 1 || outputCount > 8) {
            errorOut = QStringLiteral("DWPose ONNX model has an unexpected input/output count (%1/%2).")
                           .arg(inputCount).arg(outputCount);
            return false;
        }

        /* Letterbox preserving aspect ratio; DWPose preprocess is /255 + ImageNet mean/std. */
        const float scale = std::min(static_cast<float>(netW) / srcW, static_cast<float>(netH) / srcH);
        const int scaledW = std::max(1, static_cast<int>(std::round(srcW * scale)));
        const int scaledH = std::max(1, static_cast<int>(std::round(srcH * scale)));
        const int padX = (netW - scaledW) / 2;
        const int padY = (netH - scaledH) / 2;

        QImage canvas(netW, netH, QImage::Format_RGB888);
        canvas.fill(QColor(18, 20, 26));
        const QImage scaledImg = rgbSrc.scaled(scaledW, scaledH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        for (int y = 0; y < scaledH; ++y) {
            const uchar *srcRow = scaledImg.constScanLine(y);
            uchar *dstRow = canvas.scanLine(padY + y) + padX * 3;
            std::memcpy(dstRow, srcRow, static_cast<size_t>(scaledW) * 3);
        }

        constexpr float kMean[3] = {0.485f, 0.456f, 0.406f};
        constexpr float kStd[3] = {0.229f, 0.224f, 0.225f};
        const size_t planeSize = static_cast<size_t>(netW) * static_cast<size_t>(netH);
        std::vector<float> bufFloat(planeSize * 3);
        for (int c = 0; c < 3; ++c) {
            float *plane = bufFloat.data() + static_cast<size_t>(c) * planeSize;
            for (int y = 0; y < netH; ++y) {
                const uchar *row = canvas.constScanLine(y);
                for (int x = 0; x < netW; ++x) {
                    const float v = static_cast<float>(row[x * 3 + c]) / 255.0f;
                    plane[static_cast<size_t>(y) * static_cast<size_t>(netW) + static_cast<size_t>(x)] =
                        (v - kMean[c]) / kStd[c];
                }
            }
        }
        std::array<int64_t, 4> dims{1, 3, netH, netW};
        std::vector<Ort::Value> inputs;
        inputs.push_back(Ort::Value::CreateTensor<float>(
            memInfo, bufFloat.data(), bufFloat.size(), dims.data(), dims.size()));

        std::vector<Ort::AllocatedStringPtr> outNameStorage;
        outNameStorage.reserve(static_cast<size_t>(outputCount));
        std::vector<const char *> outNames;
        outNames.reserve(static_cast<size_t>(outputCount));
        for (int i = 0; i < outputCount; ++i) {
            outNameStorage.push_back(rt.dwpose.session->GetOutputNameAllocated(i, alloc));
            outNames.push_back(outNameStorage.back().get());
        }

        auto outputs = rt.dwpose.session->Run(
            Ort::RunOptions{nullptr},
            &inName, inputs.data(), 1,
            outNames.data(), static_cast<size_t>(outputCount));

        const float boxX0 = static_cast<float>(padX) / static_cast<float>(netW);
        const float boxY0 = static_cast<float>(padY) / static_cast<float>(netH);
        const float boxW = static_cast<float>(scaledW) / static_cast<float>(netW);
        const float boxH = static_cast<float>(scaledH) / static_cast<float>(netH);
        QVector<float> normalized133;
        normalized133.reserve(133 * 3);

        /* Native DWPose export (dw-ll_ucoco_384): two SimCC tensors simcc_x [1,133,W*2]
         * and simcc_y [1,133,H*2]. Coordinate = argmax / split_ratio(2.0); confidence = min
         * of the two peak logits (same convention as mmpose get_simcc_maximum). */
        const bool simccLayout = outputs.size() >= 2
            && outputs[0].IsTensor() && outputs[1].IsTensor();
        if (simccLayout) {
            const auto xTi = outputs[0].GetTensorTypeAndShapeInfo();
            const auto yTi = outputs[1].GetTensorTypeAndShapeInfo();
            if (xTi.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT
                || yTi.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
                errorOut = QStringLiteral("DWPose SimCC outputs are not float32.");
                return false;
            }
            const size_t xCount = xTi.GetElementCount();
            const size_t yCount = yTi.GetElementCount();
            if (xCount < 133u * 8u || yCount < 133u * 8u || xCount % 133u != 0 || yCount % 133u != 0) {
                errorOut = QStringLiteral("DWPose SimCC output size mismatch (%1 / %2).")
                               .arg(static_cast<qulonglong>(xCount)).arg(static_cast<qulonglong>(yCount));
                return false;
            }
            const size_t xBins = xCount / 133u;
            const size_t yBins = yCount / 133u;
            const float *simccX = outputs[0].GetTensorData<float>();
            const float *simccY = outputs[1].GetTensorData<float>();
            constexpr float kSplitRatio = 2.0f;
            for (int i = 0; i < 133; ++i) {
                size_t bestX = 0;
                size_t bestY = 0;
                float bestXVal = -std::numeric_limits<float>::infinity();
                float bestYVal = -std::numeric_limits<float>::infinity();
                const float *rowX = simccX + static_cast<size_t>(i) * xBins;
                const float *rowY = simccY + static_cast<size_t>(i) * yBins;
                for (size_t b = 0; b < xBins; ++b) {
                    if (rowX[b] > bestXVal) { bestXVal = rowX[b]; bestX = b; }
                }
                for (size_t b = 0; b < yBins; ++b) {
                    if (rowY[b] > bestYVal) { bestYVal = rowY[b]; bestY = b; }
                }
                const float nx = static_cast<float>(bestX) / kSplitRatio / static_cast<float>(netW);
                const float ny = static_cast<float>(bestY) / kSplitRatio / static_cast<float>(netH);
                const float sc = std::min(bestXVal, bestYVal);
                if (!std::isfinite(nx) || !std::isfinite(ny) || !std::isfinite(sc)) {
                    normalized133.append(0.5f);
                    normalized133.append(0.5f);
                    normalized133.append(0.0f);
                    continue;
                }
                normalized133.append(std::clamp((nx - boxX0) / std::max(boxW, 1e-4f), 0.0f, 1.0f));
                normalized133.append(std::clamp((ny - boxY0) / std::max(boxH, 1e-4f), 0.0f, 1.0f));
                normalized133.append(std::clamp(sc, 0.0f, 1.0f));
            }
        } else {
            /* Decoded single-tensor layouts ([1,133,3] or [1,3,133]) kept for other exports
             * such as future RTMW3D drops that emit x,y,score directly. */
            if (!outputs[0].IsTensor()) {
                errorOut = QStringLiteral("DWPose output tensor invalid.");
                return false;
            }
            const auto outTi = outputs[0].GetTensorTypeAndShapeInfo();
            if (outTi.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT
                || outTi.GetElementCount() < 133 * 3) {
                errorOut = QStringLiteral("DWPose output tensor type/count mismatch.");
                return false;
            }
            const float *raw = outputs[0].GetTensorData<float>();
            const std::vector<int64_t> shape = outTi.GetShape();
            bool channelMajor = false;
            if (shape.size() >= 2 && shape[shape.size() - 2] == 3 && shape[shape.size() - 1] == 133) {
                channelMajor = true;
            }
            const auto rawAt = [raw, channelMajor](int point, int channel) {
                return channelMajor ? raw[channel * 133 + point] : raw[point * 3 + channel];
            };
            float maxAbsCoord = 0.0f;
            for (int i = 0; i < 133; ++i) {
                maxAbsCoord = std::max({maxAbsCoord, std::fabs(rawAt(i, 0)), std::fabs(rawAt(i, 1))});
            }
            /* Defensive: some exports emit input-space pixel coords instead of normalized ones. */
            const float absMax = static_cast<float>(std::max(netW, netH));
            const float coordScale = maxAbsCoord > 2.0f ? 1.0f / absMax : 1.0f;
            for (int i = 0; i < 133; ++i) {
                const float nx = rawAt(i, 0) * coordScale;
                const float ny = rawAt(i, 1) * coordScale;
                const float sc = rawAt(i, 2);
                if (!std::isfinite(nx) || !std::isfinite(ny) || !std::isfinite(sc)) {
                    normalized133.append(0.5f);
                    normalized133.append(0.5f);
                    normalized133.append(0.0f);
                    continue;
                }
                normalized133.append(std::clamp((nx - boxX0) / std::max(boxW, 1e-4f), 0.0f, 1.0f));
                normalized133.append(std::clamp((ny - boxY0) / std::max(boxH, 1e-4f), 0.0f, 1.0f));
                normalized133.append(std::clamp(sc, 0.0f, 1.0f));
            }
        }

        if (!decodeCocoWholeBody133(normalized133, out)) {
            errorOut = QStringLiteral("DWPose keypoint decode failed.");
            return false;
        }
        providerOut = rt.dwpose.usingDirectMl
            ? QStringLiteral("DirectML GPU (DWPose)")
            : QStringLiteral("CPU (DWPose)");
        return true;
    } catch (const Ort::Exception &e) {
        errorOut = QStringLiteral("DWPose inference error: %1").arg(QString::fromUtf8(e.what()));
        return false;
    }
#endif
}

WholeBodySolveResult OnnxAiEngine::estimateWholeBodyPose(const QImage &photo)
{
    /* Prefer DWPose COCO-WholeBody (body + both 21-point hands) when its weights are installed;
     * fall back to the proven MoveNet 17-point path so pose estimation never regresses. */
    WholeBody133Keypoints wb;
    QString provider;
    QString error;
    if (estimateWholeBodyKeypoints(photo, wb, provider, error)) {
        return KalidoPoseSolver::solveWholeBody133(wb, 0.18f);
    }
    const PoseEstimationResult base = estimatePoseFromImage(photo);
    wb = WholeBody133Keypoints{};
    wb.body = base.keypoints;
    wb.hasHands = false;
    wb.hasFace = false;
    return KalidoPoseSolver::solveWholeBody133(wb, 0.18f);
}

} // namespace CrowAi
