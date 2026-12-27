#pragma once

#include "DocumentModel.h"

#include <QObject>
#include <QImage>
#include <memory>
#include <atomic>
#include <QString>

class Panel3DManager;
class ScreentoneLibrary;
class BalloonStyleLibrary;
class TextStyleLibrary;
class StudioSession;

class ExportPipeline : public QObject
{
    Q_OBJECT
public:
    explicit ExportPipeline(StudioSession *session, QObject *parent = nullptr);
    explicit ExportPipeline(const DocumentSnapshot &snapshot, QObject *parent = nullptr);
    ~ExportPipeline();

    void setPanel3DManager(Panel3DManager *manager);
    void setScreentoneLibrary(const ScreentoneLibrary *library);
    void setBalloonStyleLibrary(const BalloonStyleLibrary *library);
    void setTextStyleLibrary(const TextStyleLibrary *library);

    void setProjectBlobsRoot(const QString &path);
    void setCancelFlag(const std::atomic<bool> *flag);

    ExportPreflightResult runPreflight(const ExportProfile &profile = ExportProfile()) const;
    bool exportPage(int pageIndex, const ExportProfile &profile, QString *errorMessage = nullptr);
    bool exportAllPages(const ExportProfile &profile, QString *errorMessage = nullptr);
    bool exportPdfDocument(const ExportProfile &profile, const QString &pdfFilePath, QString *errorMessage = nullptr);
    QImage renderPage(int pageIndex, int widthPx, int heightPx) const;

    void setTextBurnEnabled(bool enabled) { m_textBurnEnabled = enabled; }
    bool textBurnEnabled() const { return m_textBurnEnabled; }
    bool canBurnText() const;

    static constexpr int defaultDpi() { return 600; }
    static constexpr int mangaWidthMm() { return 127; }
    static constexpr int mangaHeightMm() { return 182; }

    /* Color conversion helpers */
    static QImage convertToCmyk(const QImage &rgbImage);
    static QImage convertToGrayscale(const QImage &rgbImage);
    static bool saveTiff(const QImage &image, const QString &filePath, ColorMode colorMode, int dpi = 600);
    static QString outputFilePathFor(const ExportProfile &profile, int pageIndex);

Q_SIGNALS:
    void exportProgress(int current, int total, const QString &pageName);
    void exportFinished(bool success, const QString &outputPath);

private:
    QImage renderPageContent(int pageIndex, int widthPx, int heightPx, int dpi = 0, bool forceGrayscaleLt = false) const;
    void drawCropMarksIfEnabled(QImage &image) const;
    bool exportPdfPages(const QList<int> &pageIndices, const ExportProfile &profile, const QString &filePath, QString *errorMessage);
    const ProjectDocument &document() const;

    StudioSession *m_session = nullptr;
    Panel3DManager *m_panel3DManager = nullptr;
    const ScreentoneLibrary *m_screentoneLibrary = nullptr;
    const BalloonStyleLibrary *m_balloonStyleLibrary = nullptr;
    const TextStyleLibrary *m_textStyleLibrary = nullptr;
    mutable std::unique_ptr<Panel3DManager> m_ownedRenderManager;
    QString m_projectBlobsRoot;
    const std::atomic<bool> *m_cancelFlag = nullptr;
    DocumentSnapshot m_snapshot;
    bool m_hasSnapshot = false;
    bool m_textBurnEnabled = true;
};
