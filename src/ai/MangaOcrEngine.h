#pragma once

#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace CrowAi
{

struct BalloonOcrResult
{
    bool success = false;
    QString text;
    QString backendUsed;
    double confidence = 0.0;
};

struct BatchOcrResult
{
    bool usedOcr = false;
    QString backendUsed;
    QStringList texts;
    int populatedCount = 0;
    QString errorMessage;
};

/* Crow Studio v7.0 Manga OCR Engine (local-first, zero cloud required):
 * - Tier 1: Local Ollama Vision LLM (qwen2.5vl / llava / minicpm-v / gemma3 / moondream / etc.)
 * - Tier 2: External Python OCR sidecar (scripts/manga_ocr_sidecar.py wrapping manga-ocr or custom cmd)
 * - Tier 3: Clean offline fallback returning usedOcr=false with zero UI stall. */
class MangaOcrEngine
{
public:
    static QString detectOllamaVisionModel();

    static BalloonOcrResult recognizeCropWithOllama(
        const QImage &crop,
        const QString &modelName,
        bool preferVerticalHint = true,
        int timeoutMs = 15000);

    /* Strict JSON contract parser for OCR sidecar: {"texts": ["...", ...]} */
    static bool parseSidecarOcrJson(
        const QJsonObject &json,
        int expectedCount,
        QStringList &textsOut,
        QString &errorOut);

    static bool runOcrSidecar(
        const QStringList &cropImagePaths,
        const QString &scriptPath,
        QStringList &textsOut,
        QString &errorOut,
        int timeoutMs = 60000);

    static BatchOcrResult recognizeBalloons(
        const QList<QImage> &balloonCrops,
        bool preferVerticalHint = true,
        const QString &optionalSidecarScript = QString());
};

} // namespace CrowAi
