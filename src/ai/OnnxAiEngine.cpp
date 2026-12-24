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
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <cstdint>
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
    }
};

#ifdef CROW_HAS_ONNXRUNTIME
struct CachedSession
{
    std::unique_ptr<Ort::Session> session;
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

    void ensureEnv()
    {
        if (!env) {
            env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "CrowStudioAI");
        }
    }

    bool loadSession(const QString &modelPath, CachedSession &slot, QString &errOut)
    {
        ensureEnv();
        if (slot.session) {
            return true;
        }
        const std::wstring wPath = QDir::toNativeSeparators(modelPath).toStdWString();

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
    st.directMlActive = rt.moveNet.usingDirectMl || rt.colorize.usingDirectMl || rt.upscale.usingDirectMl || !rt.directMlProbed;
    st.executionProviderName = st.directMlActive
        ? QStringLiteral("ONNX Runtime DirectML GPU")
        : QStringLiteral("ONNX Runtime CPU");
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

        const float *kpRaw = outputs[0].GetTensorData<float>();
        const float boxX0 = static_cast<float>(padX) / static_cast<float>(kNetSize);
        const float boxY0 = static_cast<float>(padY) / static_cast<float>(kNetSize);
        const float boxW = static_cast<float>(scaledW) / static_cast<float>(kNetSize);
        const float boxH = static_cast<float>(scaledH) / static_cast<float>(kNetSize);

        for (int i = 0; i < 17; ++i) {
            const float ny = kpRaw[i * 3 + 0];
            const float nx = kpRaw[i * 3 + 1];
            const float sc = kpRaw[i * 3 + 2];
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

NeuralImageResult OnnxAiEngine::colorizeMangaPanel(const QImage &bwPanel, bool preserveSharpInk)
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
        const auto outInfo = rt.colorize.session->GetOutputTypeInfo(0).GetTensorTypeAndShapeInfo();
        const auto inElem = inInfo.GetElementType();
        const auto outElem = outInfo.GetElementType();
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

        std::vector<float> outRgb(3 * planeSize, 0.0f);
        if (outElem == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
            const Ort::Float16_t *p16 = outputs[0].GetTensorData<Ort::Float16_t>();
            for (size_t i = 0; i < outRgb.size(); ++i) {
                outRgb[i] = halfToFloat(p16[i].val);
            }
        } else {
            const float *p32 = outputs[0].GetTensorData<float>();
            std::memcpy(outRgb.data(), p32, outRgb.size() * sizeof(float));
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
    const int outW = inW * 4;
    const int outH = inH * 4;

    /* Tiled sliding-window execution keeps VRAM flat and handles arbitrary sizes safely */
    constexpr int kTile = 192;
    constexpr int kPad = 8;
    std::vector<float> accum(static_cast<size_t>(outW) * outH * 4, 0.0f);

    try {
        Ort::AllocatorWithDefaultOptions alloc;
        auto inNamePtr = rt.upscale.session->GetInputNameAllocated(0, alloc);
        auto outNamePtr = rt.upscale.session->GetOutputNameAllocated(0, alloc);
        const char *inName = inNamePtr.get();
        const char *outName = outNamePtr.get();
        const auto inInfo = rt.upscale.session->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo();
        const auto outInfo = rt.upscale.session->GetOutputTypeInfo(0).GetTensorTypeAndShapeInfo();
        const auto inElem = inInfo.GetElementType();
        const auto outElem = outInfo.GetElementType();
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
                std::vector<float> outTile(3 * otPlane);
                if (outElem == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
                    const Ort::Float16_t *p16 = outputs[0].GetTensorData<Ort::Float16_t>();
                    for (size_t i = 0; i < outTile.size(); ++i) outTile[i] = halfToFloat(p16[i].val);
                } else {
                    const float *p32 = outputs[0].GetTensorData<float>();
                    std::memcpy(outTile.data(), p32, outTile.size() * sizeof(float));
                }

                const int cropOx = (tx - x0) * 4;
                const int cropOy = (ty - y0) * 4;
                const int copyW = coreW * 4;
                const int copyH = coreH * 4;
                const int dstX0 = tx * 4;
                const int dstY0 = ty * 4;

                for (int y = 0; y < copyH; ++y) {
                    for (int x = 0; x < copyW; ++x) {
                        const size_t sIdx = static_cast<size_t>(cropOy + y) * otW + (cropOx + x);
                        const size_t dIdx = (static_cast<size_t>(dstY0 + y) * outW + (dstX0 + x)) * 4;
                        accum[dIdx + 0] += std::clamp(outTile[0 * otPlane + sIdx], 0.0f, 1.0f);
                        accum[dIdx + 1] += std::clamp(outTile[1 * otPlane + sIdx], 0.0f, 1.0f);
                        accum[dIdx + 2] += std::clamp(outTile[2 * otPlane + sIdx], 0.0f, 1.0f);
                        accum[dIdx + 3] += 1.0f;
                    }
                }
            }
        }

        QImage resultImg(outW, outH, QImage::Format_RGBA8888);
        for (int y = 0; y < outH; ++y) {
            uchar *dst = resultImg.scanLine(y);
            for (int x = 0; x < outW; ++x) {
                const size_t dIdx = (static_cast<size_t>(y) * outW + x) * 4;
                const float w = std::max(1.0f, accum[dIdx + 3]);
                dst[x * 4 + 0] = static_cast<uchar>(std::round(std::clamp(accum[dIdx + 0] / w, 0.0f, 1.0f) * 255.0f));
                dst[x * 4 + 1] = static_cast<uchar>(std::round(std::clamp(accum[dIdx + 1] / w, 0.0f, 1.0f) * 255.0f));
                dst[x * 4 + 2] = static_cast<uchar>(std::round(std::clamp(accum[dIdx + 2] / w, 0.0f, 1.0f) * 255.0f));
                dst[x * 4 + 3] = 255;
            }
        }

        out.outputImage = resultImg;
        out.edgeIoU = computeStructuralEdgeIoU(
            srcRgba.scaled(outW, outH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation),
            resultImg);
        out.elapsedMs = timer.elapsed();
        out.executionProvider = rt.upscale.usingDirectMl
            ? QStringLiteral("DirectML GPU")
            : QStringLiteral("CPU");
        out.success = true;
        return out;
    } catch (const Ort::Exception &e) {
        out.errorMessage = QStringLiteral("Real-ESRGAN inference error: %1").arg(QString::fromUtf8(e.what()));
        return out;
    }
#endif
}

double OnnxAiEngine::computeStructuralEdgeIoU(const QImage &referenceImg, const QImage &candidateImg)
{
    if (referenceImg.isNull() || candidateImg.isNull()) {
        return 0.0;
    }
    constexpr int kS = 256;
    const QImage ref = referenceImg.convertToFormat(QImage::Format_Grayscale8)
        .scaled(kS, kS, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage cand = candidateImg.convertToFormat(QImage::Format_Grayscale8)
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

} // namespace CrowAi
