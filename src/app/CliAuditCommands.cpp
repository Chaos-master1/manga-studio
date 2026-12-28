#include "CliCommands.h"
#include "SelfTestExtra.h"
#include "MainWindow.h"

#include "core/crash/StudioCrashHandler.h"
#include "core/log/StudioLog.h"
#include "core/profiling/StudioProfiler.h"

#include "DocumentModel.h"
#include "core/units/PageGeometry.h"
#include "core/color/ColorManager.h"
#include "core/text/JapaneseTextShaper.h"
#include "io/TiffWriter.h"
#include "ProjectStore.h"
#include "MockAssistBroker.h"
#include "../ai/AssistGateways.h"
#include "../ai/ByokKeyStore.h"
#include "../ai/LocalHttpClient.h"
#include "../ai/LocalStoryDirector.h"
#include "ExportPipeline.h"
#include "io/PdfPageBoxPatch.h"
#include "CompliancePreflight.h"
#include "CrowCharProfile.h"
#include "CrowProjectDb.h"
#include "PsdExporter.h"
#include "ReaderPreviewDialog.h"
#include "io/BookPublisher.h"
#include "io/CrowPackManager.h"
#include "io/ZipWriter.h"
#include "AnimaticDialog.h"
#include "PageCanvas.h"
#include "Stage3DDock.h"
#include "StoryboardWallWidget.h"
#include "StudioIcons.h"
#include "StudioTheme.h"
#include "WebtoonExporter.h"
#include "WebtoonPreviewDialog.h"
#include "NavigatorDock.h"
#include "ReferenceWindow.h"
#include "drawing/VectorEraser.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "provider/ProviderTypes.h"

#include "../render3d/AnimeCharacterBuilder.h"
#include "../render3d/VrmExporter.h"
#include "CharacterForgeDialog.h"
#include "../render3d/D3D11Context.h"
#include "../render3d/D3D11Internal.h"
#include "../render3d/GizmoController.h"
#include "../render3d/GlbVrmLoader.h"
#include "../render3d/LtMangaRenderer.h"
#include "../render3d/NormalizedBoneRig.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/Stage3DRhiViewport.h"
#include "../render3d/StagePropFactory.h"
#include "../render3d/VrmaLoader.h"
#include "../render3d/WicImageCodec.h"

#include <QDir>
#include <QDirIterator>
#include <QLabel>
#include <QSet>
#include <QVBoxLayout>
#include <QVector2D>
#include <QVector3D>
#include "StudioSession.h"
#include "LocalAiDock.h"
#include "ModelManagerDialog.h"
#include "../ai/MangaWorldEngine.h"
#include "../ai/MangaVisualCritic.h"
#include "../ai/MangaPageImporter.h"
#include "../render3d/JoltClothHairSolver.h"
#include "../render3d/MeshSculptKernel.h"
#include "../render3d/MeshRaytracerBvh.h"
#include "../render3d/OzzIkSolver.h"
#include "../render3d/FastGltfBridge.h"
#include "drawing/Blend2DCanvasBridge.h"
#include "drawing/MyPaintBrushEngine.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../render3d/VectorLineArtExtractor.h"
#include "../ai/KalidoPoseSolver.h"
#include "../ai/OnnxAiEngine.h"
#include "drawing/StrokeEngine.h"
#include "library/PanelTemplateLibrary.h"
#include "library/PanelTemplateDialog.h"
#include "library/BalloonStyleLibrary.h"
#include "library/ScreentoneLibrary.h"
#include "library/ScreentoneDialog.h"
#include "library/SfxLibrary.h"
#include "library/SfxDialog.h"
#include "library/TextStyleLibrary.h"
#include "library/CastLibrary.h"
#include "library/CastDialog.h"
#include "library/CastPreview.h"
#include "core/shortcuts/ShortcutManager.h"
#include "core/cursor/CursorManager.h"
#include "core/threading/ExportWorker.h"

#include <QFile>
#include <QRegularExpression>
#include <QEventLoop>
#include <QThread>
#include <QElapsedTimer>
#include <QProgressBar>
#include <QDoubleSpinBox>
#include <QMenuBar>
#include <QFontDatabase>
#include <QCryptographicHash>
#include <QLineEdit>
#include <QStandardPaths>
#include <QImage>
#include <QPainter>
#include <QSlider>

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMessageBox>
#include <QMouseEvent>
#include <QClipboard>
#include <QMap>
#include <QMimeData>
#include <QPushButton>
#include <QRectF>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <zlib.h>
#include <cstring>
#include <functional>
#include <thread>

int runVrmDemo(const QString &vrmPath, const QString &outDir)
{
    QDir().mkpath(outDir);
    Panel3DManager mgr;
    if (!mgr.ensureInitialized(false)) {
        std::fprintf(stderr, "ERROR: Failed to initialize D3D11 backend.\n");
        return 1;
    }

    const Render3D::VrmModel *model = mgr.loadOrGetModel(vrmPath);
    if (!model || !model->valid) {
        std::fprintf(stderr, "ERROR: Failed to load VRM model: %s\n", qPrintable(vrmPath));
        return 2;
    }

    std::printf("=== Crow Studio VRM Demo ===\n");
    std::printf("Adapter: %s (WARP=%s)\n",
        qPrintable(mgr.backendDescription()),
        mgr.isSoftwareWarp() ? "yes" : "no");
    std::printf("VRM: %s | Version=%s | RotateY180=%s | Nodes=%zu Meshes=%zu Materials=%zu Skins=%zu HumanBones=%lld\n",
        qPrintable(model->title),
        model->specVersion == Render3D::VrmSpecVersion::Vrm0 ? "VRM0"
            : (model->specVersion == Render3D::VrmSpecVersion::Vrm1 ? "VRM1" : "GLTF2"),
        model->normalizeFacingRotateY180 ? "true" : "false",
        model->nodes.size(),
        model->meshes.size(),
        model->materials.size(),
        model->skins.size(),
        static_cast<long long>(model->humanoid.boneNameToNodeIndex.size()));

    auto makeScene = [&](const QString &pose, const QString &camPreset, int styleMode,
                         const QString &expr = QStringLiteral("Neutral"), double exprW = 0.0,
                         bool bluePencil = false, bool twoChar = false,
                         int speedlinesMode = 0, double foreshorten = 0.35) {
        PanelScene3D s;
        s.enabled = true;
        s.renderState = PanelRenderState::Live;
        s.bluePencilDraftMode = bluePencil;
        s.lt.styleMode = styleMode;
        s.lt.speedlinesMode = speedlinesMode;
        s.lt.foreshorteningStrength = foreshorten;
        const Render3D::Camera3DParams defCam = Render3D::PoseEngine::presetCameraDefaults(camPreset);
        s.camera.preset = defCam.preset;
        s.camera.yawDeg = defCam.yawDeg;
        s.camera.pitchDeg = defCam.pitchDeg;
        s.camera.distance = defCam.distance;
        s.camera.fovDeg = defCam.fovDeg;

        if (twoChar) {
            Panel3DCharacter a, b;
            a.id = QStringLiteral("demo_a");
            a.vrmFilePath = vrmPath;
            a.posX = -0.38; a.posZ = 0.22; a.yawDeg = -135.0;
            a.posePreset = pose;
            b.id = QStringLiteral("demo_b");
            b.vrmFilePath = vrmPath;
            b.posX = 0.25; b.posZ = -0.35; b.yawDeg = 18.0;
            b.posePreset = QStringLiteral("Hero Confident");
            s.characters.append(a);
            s.characters.append(b);
            s.camera.distance = 2.05;
            s.camera.yawDeg = 12.0;
        } else {
            Panel3DCharacter ch;
            ch.id = QStringLiteral("demo_lead");
            ch.vrmFilePath = vrmPath;
            ch.posePreset = pose;
            ch.expressionPreset = expr;
            ch.expressionWeight = exprW;
            s.characters.append(ch);
        }
        return s;
    };

    auto saveRender = [&](const char *fileName, const PanelScene3D &s, int w = 768, int h = 768, bool saveLayersToo = false) {
        const Render3D::LtRenderOutput out = mgr.renderPanelScene(s, w, h, false);
        const QString fullPath = QDir(outDir).filePath(QString::fromLatin1(fileName));
        QString saveErr;
        if (!out.success || !Render3D::WicImageCodec::savePng(out.compositePreview, fullPath, &saveErr)) {
            std::fprintf(stderr, "Failed saving %s (%s %s)\n", fileName, qPrintable(out.errorMessage), qPrintable(saveErr));
            return false;
        }
        std::printf("Saved %-26s (%lld ms)\n", fileName, static_cast<long long>(out.renderTimeMs));
        if (saveLayersToo) {
            Render3D::WicImageCodec::savePng(out.inkLayer, QDir(outDir).filePath(QStringLiteral("07_ink_layer_only.png")));
            Render3D::WicImageCodec::savePng(out.toneLayer, QDir(outDir).filePath(QStringLiteral("08_tone_layer_only.png")));
        }
        return true;
    };

    const PanelScene3D s1 = makeScene(QStringLiteral("Neutral"), QStringLiteral("Bust"), 0);
    saveRender("01_screentone_bust.png", s1, 768, 768, true);
    saveRender("02_screentone_action.png", makeScene(QStringLiteral("Action Punch"), QStringLiteral("Full Body"), 0, QStringLiteral("Neutral"), 0.0, false, false, 1, 0.55), 768, 768);
    saveRender("03_greyscale_hero.png", makeScene(QStringLiteral("Hero Confident"), QStringLiteral("Hero Low-Angle"), 1), 768, 768);
    saveRender("04_webtoon_color.png", makeScene(QStringLiteral("Hero Confident"), QStringLiteral("Bust"), 2, QStringLiteral("Happy"), 0.85), 768, 768);
    saveRender("05_two_char_srs.png", makeScene(QStringLiteral("Over Shoulder"), QStringLiteral("Three-Quarter"), 0, QStringLiteral("Neutral"), 0.0, false, true), 768, 768);
    saveRender("06_blue_pencil_draft.png", makeScene(QStringLiteral("Dramatic Guard"), QStringLiteral("Bust"), 0, QStringLiteral("Neutral"), 0.0, true), 768, 768);

    /* 09: Full 3-panel Crow Studio manga page rendered via unified ExportPipeline */
    ProjectDocument pageDoc = makeCrowStudioStarterDocument();
    for (PanelNode &p : pageDoc.pages[0].panels) {
        for (Panel3DCharacter &ch : p.scene3d.characters) {
            ch.vrmFilePath = vrmPath;
        }
    }
    ExportPipeline pipe(DocumentSnapshot{pageDoc});
    pipe.setPanel3DManager(&mgr);
    const QImage fullPage = pipe.renderPage(0, 1200, 1720);
    const QString pagePath = QDir(outDir).filePath(QStringLiteral("09_manga_page_export.png"));
    QString pageErr;
    if (!Render3D::WicImageCodec::savePng(fullPage, pagePath, &pageErr)) {
        std::fprintf(stderr, "Failed saving 09_manga_page_export.png (%s)\n", qPrintable(pageErr));
        return 3;
    }
    std::printf("Saved 09_manga_page_export.png (1200x1720)\n");
    std::fflush(stdout);
    return 0;
}

int runAuditVrmDir(const QString &rootDir, const QString &outContactPng)
{
    QDirIterator it(rootDir, QStringList() << QStringLiteral("*.vrm"), QDir::Files, QDirIterator::Subdirectories);
    QStringList allVrms;
    while (it.hasNext()) {
        allVrms.append(it.next());
    }
    allVrms.sort(Qt::CaseInsensitive);
    if (allVrms.isEmpty()) {
        std::fprintf(stderr, "No .vrm files found under: %s\n", qPrintable(rootDir));
        return 1;
    }

    Panel3DManager mgr;
    if (!mgr.ensureInitialized(false)) {
        std::fprintf(stderr, "ERROR: Failed to initialize D3D11 backend for VRM audit.\n");
        return 2;
    }

    struct AuditEntry {
        QString fileName;
        size_t maxJoints = 0;
        size_t matCount = 0;
        QImage toneImg;
        QImage colorImg;
        bool ok = false;
    };
    std::vector<AuditEntry> entries;
    QSet<QString> seenHashes;
    int failCount = 0;

    for (const QString &path : allVrms) {
        const Render3D::VrmModel *m = mgr.loadOrGetModel(path);
        const QString base = QFileInfo(path).fileName();
        if (!m || !m->valid || m->sourcePath == QLatin1String("builtin://mannequin")) {
            std::printf("[FAIL] %s -> failed load\n", qPrintable(base));
            ++failCount;
            continue;
        }
        if (seenHashes.contains(m->contentSha256)) {
            continue;
        }
        seenHashes.insert(m->contentSha256);

        size_t maxJ = 0;
        for (const Render3D::VrmSkin &sk : m->skins) {
            maxJ = std::max(maxJ, sk.jointNodeIndices.size());
        }
        int faceMats = 0, eyeMats = 0, hairMats = 0;
        for (const Render3D::VrmMaterial &mat : m->materials) {
            if (mat.role == Render3D::VrmMaterialRole::FaceSkin) ++faceMats;
            else if (mat.role == Render3D::VrmMaterialRole::EyeFeature) ++eyeMats;
            else if (mat.role == Render3D::VrmMaterialRole::Hair) ++hairMats;
        }

        auto makeAuditScene = [&](int styleMode) {
            PanelScene3D s;
            s.enabled = true;
            s.renderState = PanelRenderState::Live;
            s.lt.styleMode = styleMode;
            const Render3D::Camera3DParams defCam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
            s.camera.preset = defCam.preset;
            s.camera.yawDeg = defCam.yawDeg;
            s.camera.pitchDeg = defCam.pitchDeg;
            s.camera.distance = defCam.distance;
            s.camera.fovDeg = defCam.fovDeg;
            Panel3DCharacter ch;
            ch.id = QStringLiteral("audit_char");
            ch.vrmFilePath = path;
            ch.posePreset = QStringLiteral("Hero Confident");
            s.characters.append(ch);
            return s;
        };

        const Render3D::LtRenderOutput outTone = mgr.renderPanelScene(makeAuditScene(0), 280, 280, false);
        const Render3D::LtRenderOutput outColor = mgr.renderPanelScene(makeAuditScene(2), 280, 280, false);
        AuditEntry entry;
        entry.fileName = base;
        entry.maxJoints = maxJ;
        entry.matCount = m->materials.size();
        entry.toneImg = outTone.compositePreview;
        entry.colorImg = outColor.compositePreview;
        entry.ok = outTone.success && outColor.success;
        if (!entry.ok) {
            ++failCount;
        }
        std::printf("[%s] %-16s joints=%3zu mats=%2zu (face=%d eye=%d hair=%d) tex=%zu\n",
            entry.ok ? "PASS" : "FAIL",
            qPrintable(base),
            maxJ,
            m->materials.size(),
            faceMats,
            eyeMats,
            hairMats,
            m->textures.size());
        entries.push_back(std::move(entry));
    }

    if (!entries.empty()) {
        const int cols = 4;
        const int tileW = 560;
        const int tileH = 316;
        const int rows = static_cast<int>((entries.size() + cols - 1) / cols);
        QImage sheet(cols * tileW, rows * tileH, QImage::Format_RGBA8888);
        sheet.fill(QColor(24, 24, 28));
        QPainter p(&sheet);
        p.setFont(QFont(QStringLiteral("Consolas"), 11, QFont::Bold));

        for (size_t i = 0; i < entries.size(); ++i) {
            const int r = static_cast<int>(i) / cols;
            const int c = static_cast<int>(i) % cols;
            const int x0 = c * tileW;
            const int y0 = r * tileH;
            const AuditEntry &e = entries[i];
            if (!e.toneImg.isNull()) {
                p.drawImage(QRect(x0 + 4, y0 + 4, 272, 272), e.toneImg);
            }
            if (!e.colorImg.isNull()) {
                p.drawImage(QRect(x0 + 284, y0 + 4, 272, 272), e.colorImg);
            }
            p.fillRect(QRect(x0 + 4, y0 + 278, tileW - 8, 34), QColor(36, 36, 42));
            p.setPen(e.ok ? QColor(220, 235, 220) : QColor(255, 120, 120));
            p.drawText(
                QRect(x0 + 10, y0 + 280, tileW - 20, 30),
                Qt::AlignVCenter | Qt::AlignLeft,
                QStringLiteral("%1 | %2 joints | %3 mats")
                    .arg(e.fileName)
                    .arg(e.maxJoints)
                    .arg(e.matCount));
        }
        p.end();

        QFileInfo outInfo(outContactPng);
        QDir().mkpath(outInfo.absolutePath());
        QString saveErr;
        if (!Render3D::WicImageCodec::savePng(sheet, outContactPng, &saveErr)) {
            std::fprintf(stderr, "Failed to save contact sheet %s: %s\n", qPrintable(outContactPng), qPrintable(saveErr));
            return 3;
        }
        std::printf("Saved %zu unique VRM audit contact sheet -> %s (failures=%d)\n",
            entries.size(), qPrintable(outContactPng), failCount);
    }

    std::fflush(stdout);
    return (failCount == 0) ? 0 : 4;
}

int runExportVerifySamples(const QString &outDir)
{
    const QString absOut = QDir(outDir).absolutePath();
    QDir().mkpath(absOut);
    ProjectDocument doc = makeDefaultProjectDocument();
    doc.title = QStringLiteral("Export Verification Chapter");
    doc.readingDirection = ReadingDirection::Rtl;
    /* Exactly 3 pages (pad if default template has 2), strip 3D for deterministic verification */
    while (doc.pages.size() < 3 && !doc.pages.isEmpty()) {
        PageNode extra = doc.pages.last();
        extra.id = QStringLiteral("verify-pg-%1").arg(doc.pages.size() + 1);
        doc.pages.append(extra);
    }
    while (doc.pages.size() > 3) doc.pages.removeLast();
    for (int i = 0; i < doc.pages.size(); ++i) {
        for (PanelNode &pn : doc.pages[i].panels) {
            pn.scene3d.enabled = false;
            pn.objects.clear(); /* pure B&W ink + halftone so colored-guide detection is exact */
        }
    }

    StudioSession s;
    s.replaceDocument(doc, 0, 0);
    ExportPipeline pipe(&s);

    ExportProfile pRgb;
    pRgb.format = ExportFormat::Png;
    pRgb.colorMode = ColorMode::Rgb;
    pRgb.dpi = 600;
    pRgb.exportAllPages = false;
    pRgb.outputDirectory = absOut;
    QString err;
    ExportProfile pRgbSingle = pRgb;
    pRgbSingle.outputFileName = QStringLiteral("rgb_page.png");
    if (!pipe.exportPage(0, pRgbSingle, &err)) { std::fprintf(stderr, "rgb png failed: %s\n", qPrintable(err)); return 2; }

    ExportProfile pGrayPng = pRgb;
    pGrayPng.colorMode = ColorMode::Grayscale;
    pGrayPng.outputFileName = QStringLiteral("gray_page.png");
    if (!pipe.exportPage(0, pGrayPng, &err)) { std::fprintf(stderr, "gray png failed: %s\n", qPrintable(err)); return 3; }

    const QStringList tifNames{QStringLiteral("gray_600.tif"), QStringLiteral("rgb_600.tif"), QStringLiteral("cmyk_600.tif")};
    const ColorMode modes[3] = {ColorMode::Grayscale, ColorMode::Rgb, ColorMode::Cmyk};
    for (int k = 0; k < 3; ++k) {
        ExportProfile tp;
        tp.format = ExportFormat::Tiff;
        tp.colorMode = modes[k];
        tp.dpi = 600;
        tp.exportAllPages = false;
        tp.outputDirectory = absOut;
        tp.outputFileName = tifNames[k];
        if (!pipe.exportPage(0, tp, &err)) {
            std::fprintf(stderr, "tiff failed (%s): %s\n", tifNames[k].toUtf8().constData(), qPrintable(err));
            return 4;
        }
    }

    ExportProfile pdfGray;
    pdfGray.format = ExportFormat::Pdf;
    pdfGray.colorMode = ColorMode::Grayscale;
    pdfGray.dpi = 120;
    pdfGray.exportAllPages = true;
    if (!pipe.exportPdfDocument(pdfGray, QDir(absOut).filePath(QStringLiteral("multi_rtl.pdf")), &err)) {
        std::fprintf(stderr, "multi_rtl.pdf failed: %s\n", qPrintable(err)); return 5;
    }

    ProjectDocument ltrDoc = doc;
    ltrDoc.readingDirection = ReadingDirection::Ltr;
    ExportPipeline ltrPipe(DocumentSnapshot{ltrDoc});
    if (!ltrPipe.exportPdfDocument(pdfGray, QDir(absOut).filePath(QStringLiteral("multi_ltr.pdf")), &err)) {
        std::fprintf(stderr, "multi_ltr.pdf failed: %s\n", qPrintable(err)); return 6;
    }

    ExportProfile pdfCmyk = pdfGray;
    pdfCmyk.colorMode = ColorMode::Cmyk;
    if (!pipe.exportPdfDocument(pdfCmyk, QDir(absOut).filePath(QStringLiteral("cmyk_3page.pdf")), &err)) {
        std::fprintf(stderr, "cmyk_3page.pdf failed: %s\n", qPrintable(err)); return 7;
    }

    std::fprintf(stderr, "export-verify-samples written to %s\n", absOut.toUtf8().constData());
    return 0;
}

int runGoldSet(const QString &outDir)
{
    QDir().mkpath(outDir);
    Panel3DManager mgr;
    if (!mgr.ensureInitialized(false)) {
        std::fprintf(stderr, "gold-set: 3D backend init failed\n");
        return 2;
    }

    auto composeSheet = [](const QString &title, const QStringList &colHeaders, const QStringList &rowHeaders,
                           const QList<QList<QImage>> &tiles, int cellW, int cellH) -> QImage {
        const int headerH = 56, labelW = 150, labelColH = 36, pad = 10;
        const int cols = colHeaders.size();
        const int rows = rowHeaders.size();
        const int W = labelW + cols * (cellW + pad) + pad;
        const int H = headerH + labelColH + rows * (cellH + pad) + pad;
        QImage sheet(W, H, QImage::Format_ARGB32);
        sheet.fill(QColor(14, 17, 24));
        QPainter p(&sheet);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.fillRect(QRect(0, 0, W, headerH), QColor(20, 24, 33));
        p.fillRect(QRect(0, headerH - 3, W, 3), QColor(220, 61, 52));
        QFont fTitle(QStringLiteral("Segoe UI"), 13, QFont::Bold);
        p.setFont(fTitle);
        p.setPen(QColor(240, 243, 250));
        p.drawText(QRect(18, 8, W - 36, 40), Qt::AlignVCenter | Qt::AlignLeft, title);

        QFont fCol(QStringLiteral("Segoe UI"), 10, QFont::Bold);
        p.setFont(fCol);
        for (int c = 0; c < cols; ++c) {
            p.setPen(QColor(125, 211, 252));
            p.drawText(QRect(labelW + c * (cellW + pad), headerH, cellW, labelColH), Qt::AlignCenter, colHeaders[c]);
        }
        QFont fRow(QStringLiteral("Segoe UI"), 10, QFont::Bold);
        p.setFont(fRow);
        for (int r = 0; r < rows; ++r) {
            const int y = headerH + labelColH + r * (cellH + pad);
            p.setPen(QColor(226, 232, 240));
            p.drawText(QRect(12, y, labelW - 20, cellH), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, rowHeaders[r]);
            for (int c = 0; c < cols; ++c) {
                const int x = labelW + c * (cellW + pad);
                p.fillRect(QRect(x - 2, y - 2, cellW + 4, cellH + 4), QColor(38, 45, 60));
                if (r < tiles.size() && c < tiles[r].size() && !tiles[r][c].isNull()) {
                    p.drawImage(QRect(x, y, cellW, cellH), tiles[r][c]);
                }
            }
        }
        p.end();
        return sheet;
    };

    auto renderSceneToTile = [&](const PanelScene3D &sc, int w, int h) -> QImage {
        const Render3D::LtRenderOutput out = mgr.renderPanelScene(sc, w, h, true);
        return out.success ? out.compositePreview : QImage();
    };

    /* Sheet 1: Mannequin pose x LT mode matrix */
    const QStringList poses1{QStringLiteral("Hero Confident"), QStringLiteral("Action Punch"),
                             QStringLiteral("Over Shoulder"), QStringLiteral("Neutral")};
    const QStringList ltNames1{QStringLiteral("Manga Screentone (LT0)"), QStringLiteral("Greyscale (LT1)"), QStringLiteral("Webtoon Color (LT2)")};
    QList<QList<QImage>> t1;
    for (const QString &pose : poses1) {
        QList<QImage> row;
        for (int m = 0; m < 3; ++m) {
            PanelScene3D sc;
            sc.enabled = true; sc.renderState = PanelRenderState::Live;
            Panel3DCharacter ch;
            ch.id = QStringLiteral("gs1_%1_%2").arg(pose).arg(m);
            ch.vrmFilePath = QStringLiteral("builtin://mannequin");
            ch.posePreset = pose;
            ch.expressionPreset = (pose == QLatin1String("Action Punch")) ? QStringLiteral("Angry") : QStringLiteral("Neutral");
            ch.expressionWeight = 0.8;
            sc.characters = {ch};
            sc.camera.preset = QStringLiteral("Three-Quarter");
            sc.camera.yawDeg = -22.0;
            sc.lt.styleMode = m;
            sc.lt.screentonePitchPx = 4.5;
            row.append(renderSceneToTile(sc, 250, 310));
        }
        t1.append(row);
    }
    const QString sheet1Path = QDir(outDir).filePath(QStringLiteral("01_pose_lt_matrix.png"));
    QString gsErr;
    if (!Render3D::WicImageCodec::savePng(composeSheet(QStringLiteral("Crow Studio VRM Gold Set — Pose x LT Matrix (Built-in Mannequin)"), ltNames1, poses1, t1, 250, 310), sheet1Path, &gsErr)) {
        std::fprintf(stderr, "gold-set sheet1 save failed: %s\n", gsErr.toUtf8().constData());
        return 3;
    }

    /* Sheet 2: Optional local real .vrm expression x LT matrix */
    const QString localVrmPath = QStringLiteral("E:/projects/01_FLAGSHIPS/sakura/3d models/8.vrm");
    if (QFileInfo::exists(localVrmPath)) {
        PanelScene3D probeSc;
        probeSc.enabled = true;
        Panel3DCharacter pc;
        pc.vrmFilePath = localVrmPath;
        probeSc.characters = {pc};
        std::vector<Render3D::PosedCharacterInstance> pInsts = Panel3DManager::toRenderInstances(probeSc, mgr);
        const Render3D::VrmModel *vrmM = pInsts.empty() ? nullptr : pInsts[0].model;
        if (vrmM && !vrmM->expressions.isEmpty()) {
            QList<QPair<QString, QString>> exprPairs;
            const QStringList preferred{
                QStringLiteral("joy"), QStringLiteral("happy"),
                QStringLiteral("angry"), QStringLiteral("sorrow"), QStringLiteral("sad"),
                QStringLiteral("fun"), QStringLiteral("surprised"),
                QStringLiteral("blink"), QStringLiteral("a"), QStringLiteral("o")
            };
            QSet<QString> picked;
            for (const QString &want : preferred) {
                for (const Render3D::VrmExpressionPreset &ep : vrmM->expressions) {
                    const QString low = ep.presetName.toLower();
                    if (low == want && !picked.contains(low)) {
                        exprPairs.append({ep.presetName, ep.presetName});
                        picked.insert(low);
                        break;
                    }
                }
                if (exprPairs.size() >= 6) break;
            }
            for (const Render3D::VrmExpressionPreset &ep : vrmM->expressions) {
                if (exprPairs.size() >= 6) break;
                const QString low = ep.presetName.toLower();
                if (low == QLatin1String("neutral") || picked.contains(low)) continue;
                exprPairs.append({ep.presetName, ep.presetName});
                picked.insert(low);
            }
            QStringList rowLabels;
            rowLabels.append(QStringLiteral("Neutral (0 weight)"));
            QList<QList<QImage>> t2;
            QList<QImage> row0;
            for (int m = 0; m < 3; ++m) {
                PanelScene3D sc = probeSc;
                sc.camera.preset = QStringLiteral("Close-Up");
                sc.camera.distance = 1.05;
                sc.lt.styleMode = m;
                sc.lt.screentonePitchPx = 4.5;
                row0.append(renderSceneToTile(sc, 230, 285));
            }
            t2.append(row0);
            for (const auto &pair : exprPairs) {
                rowLabels.append(pair.first);
                QList<QImage> row;
                for (int m = 0; m < 3; ++m) {
                    PanelScene3D sc = probeSc;
                    sc.characters[0].expressionPreset = pair.second;
                    sc.characters[0].expressionWeight = 0.85;
                    sc.characters[0].id = QStringLiteral("gs2_%1_%2").arg(pair.first).arg(m);
                    sc.camera.preset = QStringLiteral("Close-Up");
                    sc.camera.distance = 1.05;
                    sc.lt.styleMode = m;
                    sc.lt.screentonePitchPx = 4.5;
                    row.append(renderSceneToTile(sc, 230, 285));
                }
                t2.append(row);
            }
            Render3D::WicImageCodec::savePng(composeSheet(QStringLiteral("Crow Studio Local VRM Expression Gold Set (local-only audit — never committed)"),
                         ltNames1, rowLabels, t2, 230, 285), QDir(outDir).filePath(QStringLiteral("02_local_vrm_expressions.png")), &gsErr);
        }
    }

    /* Sheet 3: Multi-prop sockets, StageSet, Dutch roll, True SRS */
    QStringList col3{QStringLiteral("Render (LT)")};
    QStringList row3{QStringLiteral("Katana hand socket + floor props"), QStringLiteral("StageSet Rooftop Showdown"),
                     QStringLiteral("Dutch roll 26°"), QStringLiteral("True SRS camera orbit 180°")};
    QList<QList<QImage>> t3;

    {
        PanelScene3D sc;
        sc.enabled = true; sc.renderState = PanelRenderState::Live;
        Panel3DCharacter ch;
        ch.id = QStringLiteral("gs3_hero"); ch.vrmFilePath = QStringLiteral("builtin://mannequin"); ch.posePreset = QStringLiteral("Hero Confident");
        sc.characters = {ch};
        StagePropItem pKat; pKat.id = QStringLiteral("k"); pKat.propKey = QStringLiteral("katana"); pKat.socketBone = QStringLiteral("rightHand"); pKat.characterId = ch.id;
        StagePropItem pTbl; pTbl.id = QStringLiteral("t"); pTbl.propKey = QStringLiteral("cafe_table"); pTbl.socketBone = QStringLiteral("floor"); pTbl.worldPos = QVector3D(0.7f, 0.0f, -0.2f);
        StagePropItem pLamp; pLamp.id = QStringLiteral("l"); pLamp.propKey = QStringLiteral("street_lamp"); pLamp.socketBone = QStringLiteral("floor"); pLamp.worldPos = QVector3D(-0.85f, 0.0f, -0.55f);
        sc.props = {pKat, pTbl, pLamp};
        sc.camera.preset = QStringLiteral("Three-Quarter"); sc.camera.yawDeg = -28; sc.camera.distance = 2.65;
        sc.lt.styleMode = 2;
        t3.append({renderSceneToTile(sc, 520, 340)});
    }
    {
        StudioSession ss;
        ss.loadCrowStudioStarterChapter();
        ss.selectPanel(0);
        ss.applyStageSetToActivePanel(QStringLiteral("rooftop-showdown"));
        PanelScene3D sc = ss.activePanel3DScene();
        sc.lt.styleMode = 0;
        t3.append({renderSceneToTile(sc, 520, 340)});
    }
    {
        PanelScene3D sc;
        sc.enabled = true; sc.renderState = PanelRenderState::Live;
        Panel3DCharacter ch;
        ch.id = QStringLiteral("gs3_dutch"); ch.vrmFilePath = QStringLiteral("builtin://mannequin"); ch.posePreset = QStringLiteral("Action Punch");
        sc.characters = {ch};
        sc.camera.preset = QStringLiteral("Dutch Action Tilt");
        sc.camera.rollDeg = 26.0;
        sc.camera.distance = 2.0;
        sc.lt.styleMode = 0;
        t3.append({renderSceneToTile(sc, 520, 340)});
    }
    {
        StudioSession ss;
        ss.loadCrowStudioStarterChapter();
        ss.applyTwoCharStagingToActivePanel(QStringLiteral("builtin://mannequin"), QStringLiteral("builtin://mannequin"));
        ss.flipActivePanelShotReverseShot();
        PanelScene3D sc = ss.activePanel3DScene();
        sc.camera.preset = QStringLiteral("Full Body");
        sc.camera.distance = 3.0;
        sc.lt.styleMode = 2;
        t3.append({renderSceneToTile(sc, 520, 340)});
    }
    Render3D::WicImageCodec::savePng(composeSheet(QStringLiteral("Crow Studio Stage 3D Gold Set — Sockets, StageSets, Dutch Roll & SRS"),
                 col3, row3, t3, 520, 340), QDir(outDir).filePath(QStringLiteral("03_props_dutch_srs_matrix.png")), &gsErr);

    /* WARP golden hash manifest */
    Render3D::D3D11Context wc;
    if (wc.init(true)) {
        Render3D::LtMangaRenderer wr;
        if (wr.initialize(&wc)) {
            Render3D::VrmModel v0 = Render3D::GlbVrmLoader::loadFromMemory(Render3D::GlbVrmLoader::buildMinimalTestVrmBytes(false), "v0.vrm");
            Render3D::VrmModel v1 = Render3D::GlbVrmLoader::loadFromMemory(Render3D::GlbVrmLoader::buildMinimalTestVrmBytes(true), "v1.vrm");
            Render3D::PosedCharacterInstance i0, i1;
            i0.model = &v0; i1.model = &v1;
            Render3D::Camera3DParams c; c.preset = QStringLiteral("Full Body"); c.distance = 2.5f;
            Render3D::LtRenderParams p; p.width = 256; p.height = 256; p.styleMode = Render3D::LtStyleMode::MangaScreentone;
            const auto o0 = wr.renderScene({i0}, c, p, nullptr);
            const auto o1 = wr.renderScene({i1}, c, p, nullptr);
            auto sha = [](const QImage &im) {
                return QString::fromLatin1(QCryptographicHash::hash(
                    QByteArray(reinterpret_cast<const char *>(im.constBits()), static_cast<int>(im.sizeInBytes())),
                    QCryptographicHash::Sha256).toHex());
            };
            QJsonObject manifest{
                {"backend", "Direct3D 11 WARP"},
                {"date", QDate::currentDate().toString(Qt::ISODate)},
                {"vrm0_ink_sha256", sha(o0.inkLayer)},
                {"vrm0_comp_sha256", sha(o0.compositePreview)},
                {"vrm1_ink_sha256", sha(o1.inkLayer)},
                {"vrm1_comp_sha256", sha(o1.compositePreview)}
            };
            QFile mf(QDir(outDir).filePath(QStringLiteral("warp_golden_manifest.json")));
            if (mf.open(QIODevice::WriteOnly)) {
                mf.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
                mf.close();
            }
        }
    }

    std::fprintf(stderr, "gold-set written to %s\n", outDir.toUtf8().constData());
    return 0;
}

int runRenderElitePage(const QString &outDir, const QString &stylePreset)
{
    QDir().mkpath(outDir);
    ProjectDocument doc = makeCrowStudioStarterDocument();

    const QByteArray envVrm = qgetenv("CROW_ELITE_VRM");
    if (!envVrm.isEmpty()) {
        const QString vrmPath = QString::fromUtf8(envVrm).trimmed();
        if (QFileInfo::exists(vrmPath) && !doc.pages.isEmpty()) {
            for (PanelNode &pn : doc.pages[0].panels) {
                for (Panel3DCharacter &ch : pn.scene3d.characters) {
                    if (!ch.vrmFilePath.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
                        ch.vrmFilePath = vrmPath;
                    }
                }
            }
        }
    }

    Panel3DManager mgr;
    const QString blobsDir = QDir(outDir).filePath(QStringLiteral("blobs"));
    QDir().mkpath(blobsDir);
    mgr.setProjectBlobsRoot(blobsDir);

    const int pageW = 1200;
    const int pageH = 1697;
    const QRectF pageRect(0.0, 0.0, pageW, pageH);

    PageRenderOptions opts;
    opts.panel3DManager = &mgr;
    opts.blobsRootPath = blobsDir;
    opts.forExport = true;
    opts.showGuidesAndMeta = false;
    opts.burnText = true;

    auto renderFullPage = [&](const PageNode &pg) -> QImage {
        QImage img(pageW, pageH, QImage::Format_RGBA8888);
        img.fill(Qt::white);
        QPainter p(&img);
        PageRenderer::renderPage(p, pg, pageRect, opts);
        return img;
    };

    const QImage beforePage = renderFullPage(doc.pages[0]);
    Render3D::WicImageCodec::savePng(beforePage, QDir(outDir).filePath(QStringLiteral("before_page.png")));

    const CrowAi::DiffusionProbeStatus st = CrowAi::LocalDiffusionBridge::probeRuntime();
    std::fprintf(stderr, "render-elite-page: preset='%s' probe='%s'\n",
        stylePreset.toUtf8().constData(), st.summary.toUtf8().constData());

    PageNode &pg = doc.pages[0];
    QList<QPair<QString, QString>> prepPairs;
    for (int i = 0; i < pg.panels.size(); ++i) {
        const PanelNode &panel = pg.panels[i];
        if (!panel.scene3d.enabled) continue;
        const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
        const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
        const QString pPrompt = !panel.scene3d.aiPromptOverride.trimmed().isEmpty()
            ? panel.scene3d.aiPromptOverride.trimmed()
            : CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
        prepPairs.append({pPrompt, stylePreset});
        if (panel.scene3d.aiEnableRegionalAttention) {
            for (const QString &rp : CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(panel, doc, stylePreset)) {
                prepPairs.append({rp, stylePreset});
            }
        }
        if (panel.scene3d.aiEnableFaceDetailer) {
            const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
            const int pSeed = (panel.scene3d.aiRenderSeed >= 0) ? panel.scene3d.aiRenderSeed : (1100 + i);
            for (const auto &fr : CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                     panel, doc, stylePreset, mgr, bucket.width(), bucket.height(), pSeed)) {
                prepPairs.append({fr.prompt, stylePreset});
            }
        }
    }
    CrowAi::LocalDiffusionBridge::preparePromptsForSidecar(prepPairs);

    for (int i = 0; i < pg.panels.size(); ++i) {
        PanelNode &panel = pg.panels[i];
        if (!panel.scene3d.enabled) continue;
        const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
        const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
        const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
        const Render3D::LtRenderOutput cond = mgr.renderPanelConditioning(panel.scene3d, bucket.width(), bucket.height());
        if (!cond.success) {
            std::fprintf(stderr, "render-elite-page: panel %d conditioning failed: %s\n",
                i, cond.errorMessage.toUtf8().constData());
            return 2;
        }
        CrowAi::DiffusionFinishRequest req;
        const CrowAi::ControlNetShotTuning tune = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(panel);
        req.compositeImage = cond.compositePreview;
        req.inkLayer = cond.inkLayer;
        req.depthMap = cond.depthMap;
        req.normalMap = cond.normalMap;
        req.instanceIdMap = cond.instanceIdMap;
        req.openPoseMap = cond.openPoseMap;
        req.stylePreset = stylePreset;
        req.prompt = !panel.scene3d.aiPromptOverride.trimmed().isEmpty()
            ? panel.scene3d.aiPromptOverride.trimmed()
            : CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
        if (panel.scene3d.aiEnableRegionalAttention) {
            req.regionalPrompts = CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(panel, doc, stylePreset);
        }
        req.protectCharacterMask = false;
        req.targetWidth = pw;
        req.targetHeight = ph;
        req.depthScale = tune.depthScale;
        req.cannyScale = tune.cannyScale;
        req.depthEnd = tune.depthEnd;
        req.cannyEnd = tune.cannyEnd;
        req.seed = (panel.scene3d.aiRenderSeed >= 0) ? panel.scene3d.aiRenderSeed : (1100 + i);
        if (panel.scene3d.aiEnableFaceDetailer) {
            req.faceRegions = CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                panel, doc, stylePreset, mgr, bucket.width(), bucket.height(), req.seed);
        }

        std::fprintf(stderr, "render-elite-page: panel %d [%s] (%dx%d -> bucket %dx%d) prompt='%s'\n",
            i, tune.shotClass.toUtf8().constData(), pw, ph, bucket.width(), bucket.height(), req.prompt.toUtf8().constData());

        QElapsedTimer et;
        et.start();
        const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(req);
        if (!res.success || res.outputImage.isNull()) {
            std::fprintf(stderr, "render-elite-page: panel %d failed: %s\n",
                i, res.errorMessage.toUtf8().constData());
            return 3;
        }
        std::fprintf(stderr, "render-elite-page: panel %d done in %lldms via %s (IoU=%.2f faces=%d reg=%d)\n",
            i, static_cast<long long>(et.elapsed()), res.backendUsed.toUtf8().constData(),
            res.edgeIoU, res.facesRefined, res.regionalModeUsed ? 1 : 0);

        const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, res.outputImage);
        if (blobName.isEmpty()) {
            std::fprintf(stderr, "render-elite-page: panel %d blob write failed\n", i);
            return 4;
        }
        LayerNode aiLayer;
        aiLayer.id = QStringLiteral("ai-finish-%1").arg(panel.id);
        aiLayer.name = QStringLiteral("AI Finish - %1").arg(panel.label);
        aiLayer.visible = true;
        aiLayer.opacity = 1.0;
        aiLayer.blendMode = LayerBlendMode::Normal;
        aiLayer.rasterImagePath = blobName;
        aiLayer.aiProvenanceTag = QStringLiteral("elite_neural_%1").arg(stylePreset);
        aiLayer.rasterPanelId = panel.id;
        StudioSession::insertOrReplaceAiFinishLayer(pg, aiLayer);
        panel.scene3d.aiProvenanceTag = aiLayer.aiProvenanceTag;
    }

    const QImage afterPage = renderFullPage(pg);
    Render3D::WicImageCodec::savePng(afterPage, QDir(outDir).filePath(QStringLiteral("after_page.png")));

    const int gap = 24;
    const int headerH = 56;
    QImage sideBySide(pageW * 2 + gap * 3, pageH + headerH + gap * 2, QImage::Format_RGBA8888);
    sideBySide.fill(QColor(QStringLiteral("#14161c")));
    QPainter sp(&sideBySide);
    sp.setRenderHint(QPainter::Antialiasing, true);
    QFont hf(QStringLiteral("Segoe UI"), 18, QFont::Bold);
    sp.setFont(hf);
    sp.setPen(QColor(QStringLiteral("#e5e9f0")));
    sp.drawText(QRect(gap, 12, pageW, headerH - 12), Qt::AlignCenter,
        QStringLiteral("BEFORE — Raw 3D LT Viewport (v10 Baseline)"));
    sp.drawText(QRect(gap * 2 + pageW, 12, pageW, headerH - 12), Qt::AlignCenter,
        QStringLiteral("AFTER — Crow Studio v13.0 (%1)").arg(stylePreset));
    sp.drawImage(gap, headerH + gap, beforePage);
    sp.drawImage(gap * 2 + pageW, headerH + gap, afterPage);
    Render3D::WicImageCodec::savePng(sideBySide, QDir(outDir).filePath(QStringLiteral("before_after.png")));

    std::fprintf(stderr, "render-elite-page written to %s\n", outDir.toUtf8().constData());
    return 0;
}

int runRenderOneShot(
    const QString &outDir,
    const QString &stylePreset,
    int targetPages,
    const QString &storyOrScriptPath)
{
    QElapsedTimer totalTimer;
    totalTimer.start();
    QDir().mkpath(outDir);
    const QString projectRoot = QDir(outDir).filePath(QStringLiteral("project"));
    const QString blobsDir = QDir(projectRoot).filePath(QStringLiteral("blobs"));
    QDir().mkpath(blobsDir);

    CrowAi::OneShotSpec spec;
    spec.targetPages = qBound(4, targetPages, 6);
    spec.enableJapaneseVerticalText = false;
    spec.enableSsaa2x = true;

    const QFileInfo storyFi(storyOrScriptPath);
    if (storyFi.exists() && storyFi.isFile()) {
        QFile sf(storyFi.absoluteFilePath());
        if (sf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            spec.storyPreset = QStringLiteral("custom");
            spec.customScript = QString::fromUtf8(sf.readAll());
            spec.title = storyFi.completeBaseName().replace(QLatin1Char('_'), QLatin1Char(' ')).toUpper();
            sf.close();
        }
    } else if (!storyOrScriptPath.trimmed().isEmpty()
               && storyOrScriptPath.compare(QLatin1String("vermilion_watch"), Qt::CaseInsensitive) != 0) {
        spec.storyPreset = QStringLiteral("custom");
        spec.customScript = storyOrScriptPath.trimmed();
    } else {
        spec.storyPreset = QStringLiteral("vermilion_watch");
    }

    const QByteArray envVrm = qgetenv("CROW_ELITE_VRM");
    if (!envVrm.isEmpty()) {
        const QString vp = QString::fromUtf8(envVrm).trimmed();
        if (QFileInfo::exists(vp)) spec.castVrmOverrides = {vp};
    }

    ProjectDocument doc = CrowAi::MangaWorldEngine::generateOneShotManga(spec);
    CrowAi::ContinuityReport preAudit = CrowAi::MangaWorldEngine::auditContinuity(doc);
    int autoFixed = 0;
    if (!preAudit.passed) {
        autoFixed = CrowAi::MangaWorldEngine::autoFixContinuity(doc);
        preAudit = CrowAi::MangaWorldEngine::auditContinuity(doc);
    }
    std::fprintf(stderr, "render-oneshot: title='%s' pages=%d preset='%s' continuity=%s (issues=%d autofixed=%d)\n",
        doc.title.toUtf8().constData(), static_cast<int>(doc.pages.size()),
        stylePreset.toUtf8().constData(), preAudit.passed ? "PASS" : "FAIL",
        static_cast<int>(preAudit.issues.size()), autoFixed);

    Panel3DManager mgr;
    mgr.setProjectBlobsRoot(blobsDir);

    const int pageW = 1200;
    const int pageH = 1697;
    const QRectF pageRect(0.0, 0.0, pageW, pageH);

    auto renderPageImg = [&](const PageNode &pg, int pageNum) -> QImage {
        QImage img(pageW, pageH, QImage::Format_RGBA8888);
        img.fill(Qt::white);
        QPainter p(&img);
        PageRenderOptions opts;
        opts.panel3DManager = &mgr;
        opts.blobsRootPath = blobsDir;
        opts.forExport = true;
        opts.showGuidesAndMeta = false;
        opts.burnText = true;
        opts.showPageNumbers = true;
        opts.pageNumber = pageNum;
        opts.runningHeader = doc.title;
        PageRenderer::renderPage(p, pg, pageRect, opts);
        return img;
    };

    if (!doc.pages.isEmpty()) {
        Render3D::WicImageCodec::savePng(
            renderPageImg(doc.pages[0], 1),
            QDir(outDir).filePath(QStringLiteral("before_page_01.png")));
    }

    /* Stage A: Collect ALL prompts across ALL pages in ONE batch CLIP encode call */
    QList<QPair<QString, QString>> allPrepPairs;
    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        const PageNode &pg = doc.pages[pi];
        for (int ni = 0; ni < pg.panels.size(); ++ni) {
            const PanelNode &panel = pg.panels[ni];
            if (!panel.scene3d.enabled) continue;
            const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
            const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
            const QString pPrompt = !panel.scene3d.aiPromptOverride.trimmed().isEmpty()
                ? panel.scene3d.aiPromptOverride.trimmed()
                : CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
            allPrepPairs.append({pPrompt, stylePreset});
            if (panel.scene3d.aiEnableRegionalAttention) {
                for (const QString &rp : CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(panel, doc, stylePreset)) {
                    allPrepPairs.append({rp, stylePreset});
                }
            }
            if (panel.scene3d.aiEnableFaceDetailer) {
                const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
                const int pSeed = (panel.scene3d.aiRenderSeed >= 0) ? panel.scene3d.aiRenderSeed : (2200 + pi * 100 + ni);
                for (const auto &fr : CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                         panel, doc, stylePreset, mgr, bucket.width(), bucket.height(), pSeed)) {
                    allPrepPairs.append({fr.prompt, stylePreset});
                }
            }
        }
    }
    const CrowAi::DiffusionProbeStatus probe = CrowAi::LocalDiffusionBridge::probeRuntime();
    std::fprintf(stderr, "render-oneshot: probe='%s' totalPrompts=%d\n",
        probe.summary.toUtf8().constData(), static_cast<int>(allPrepPairs.size()));
    CrowAi::LocalDiffusionBridge::preparePromptsForSidecar(allPrepPairs);

    /* Stage B: Render every panel across every page with shot-adaptive ControlNet tuning */
    QJsonArray pagesManifest;
    QList<QImage> renderedPages;
    QStringList pageFileNames;
    int totalPanelsRendered = 0;
    int totalFacesRefined = 0;

    for (int pi = 0; pi < doc.pages.size(); ++pi) {
        PageNode &pg = doc.pages[pi];
        QJsonArray panelsManifest;
        for (int ni = 0; ni < pg.panels.size(); ++ni) {
            PanelNode &panel = pg.panels[ni];
            if (!panel.scene3d.enabled) continue;
            const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
            const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
            const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
            const Render3D::LtRenderOutput cond = mgr.renderPanelConditioning(panel.scene3d, bucket.width(), bucket.height());
            if (!cond.success) {
                std::fprintf(stderr, "render-oneshot: P%d.%d conditioning failed: %s\n",
                    pi + 1, ni + 1, cond.errorMessage.toUtf8().constData());
                return 2;
            }
            const CrowAi::ControlNetShotTuning tune = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(panel);
            CrowAi::DiffusionFinishRequest req;
            req.compositeImage = cond.compositePreview;
            req.inkLayer = cond.inkLayer;
            req.depthMap = cond.depthMap;
            req.normalMap = cond.normalMap;
            req.instanceIdMap = cond.instanceIdMap;
            req.openPoseMap = cond.openPoseMap;
            req.stylePreset = stylePreset;
            req.prompt = !panel.scene3d.aiPromptOverride.trimmed().isEmpty()
                ? panel.scene3d.aiPromptOverride.trimmed()
                : CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
            if (panel.scene3d.aiEnableRegionalAttention) {
                req.regionalPrompts = CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(panel, doc, stylePreset);
            }
            req.protectCharacterMask = false;
            req.targetWidth = pw;
            req.targetHeight = ph;
            req.depthScale = tune.depthScale;
            req.cannyScale = tune.cannyScale;
            req.depthEnd = tune.depthEnd;
            req.cannyEnd = tune.cannyEnd;
            req.seed = (panel.scene3d.aiRenderSeed >= 0) ? panel.scene3d.aiRenderSeed : (2200 + pi * 100 + ni);
            if (panel.scene3d.aiEnableFaceDetailer) {
                req.faceRegions = CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                    panel, doc, stylePreset, mgr, bucket.width(), bucket.height(), req.seed);
            }

            std::fprintf(stderr, "render-oneshot: P%d.%d [%s] %dx%d->%dx%d prompt='%s'\n",
                pi + 1, ni + 1, tune.shotClass.toUtf8().constData(), pw, ph,
                bucket.width(), bucket.height(), req.prompt.toUtf8().constData());

            QElapsedTimer pt;
            pt.start();
            const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(req);
            if (!res.success || res.outputImage.isNull()) {
                std::fprintf(stderr, "render-oneshot: P%d.%d failed: %s\n",
                    pi + 1, ni + 1, res.errorMessage.toUtf8().constData());
                return 3;
            }
            const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, res.outputImage);
            if (blobName.isEmpty()) {
                std::fprintf(stderr, "render-oneshot: P%d.%d blob write failed\n", pi + 1, ni + 1);
                return 4;
            }
            LayerNode aiLayer;
            aiLayer.id = QStringLiteral("ai-finish-%1").arg(panel.id);
            aiLayer.name = QStringLiteral("AI Finish - %1").arg(panel.label);
            aiLayer.visible = true;
            aiLayer.opacity = 1.0;
            aiLayer.blendMode = LayerBlendMode::Normal;
            aiLayer.rasterImagePath = blobName;
            aiLayer.aiProvenanceTag = QStringLiteral("oneshot_neural_%1").arg(stylePreset);
            aiLayer.rasterPanelId = panel.id;
            StudioSession::insertOrReplaceAiFinishLayer(pg, aiLayer);
            panel.scene3d.aiProvenanceTag = aiLayer.aiProvenanceTag;
            ++totalPanelsRendered;
            totalFacesRefined += res.facesRefined;

            panelsManifest.append(QJsonObject{
                {QStringLiteral("panelIndex"), ni},
                {QStringLiteral("shotClass"), tune.shotClass},
                {QStringLiteral("bucket"), QStringLiteral("%1x%2").arg(bucket.width()).arg(bucket.height())},
                {QStringLiteral("seed"), req.seed},
                {QStringLiteral("prompt"), req.prompt},
                {QStringLiteral("beat"), panel.beat},
                {QStringLiteral("backend"), res.backendUsed},
                {QStringLiteral("edgeIoU"), res.edgeIoU},
                {QStringLiteral("facesRefined"), res.facesRefined},
                {QStringLiteral("regionalMode"), res.regionalModeUsed},
                {QStringLiteral("elapsedMs"), static_cast<qint64>(pt.elapsed())},
                {QStringLiteral("balloonCount"), static_cast<int>(panel.balloons.size())},
                {QStringLiteral("sfxCount"), static_cast<int>(panel.objects.size())}
            });
            std::fprintf(stderr, "render-oneshot: P%d.%d done in %lldms (IoU=%.2f faces=%d reg=%d)\n",
                pi + 1, ni + 1, static_cast<long long>(pt.elapsed()),
                res.edgeIoU, res.facesRefined, res.regionalModeUsed ? 1 : 0);
        }

        const QImage pgImg = renderPageImg(pg, pi + 1);
        const QString fileName = QStringLiteral("page_%1.png").arg(pi + 1, 2, 10, QLatin1Char('0'));
        Render3D::WicImageCodec::savePng(pgImg, QDir(outDir).filePath(fileName));
        const CrowAi::PageCritiqueReport crit = CrowAi::MangaVisualCritic::critiqueRenderedPage(pg, pgImg, &doc.worldState);
        renderedPages.append(pgImg);
        pageFileNames.append(fileName);

        pagesManifest.append(QJsonObject{
            {QStringLiteral("page"), pi + 1},
            {QStringLiteral("title"), pg.title},
            {QStringLiteral("layout"), pg.templateLabel},
            {QStringLiteral("file"), fileName},
            {QStringLiteral("criticScore"), crit.overallScore},
            {QStringLiteral("criticIssues"), crit.summary},
            {QStringLiteral("panels"), panelsManifest}
        });
    }

    /* Full-Issue Contact Sheet: oneshot_overview.png (3x2 grid) */
    if (!renderedPages.isEmpty()) {
        const int cols = 3;
        const int rows = (static_cast<int>(renderedPages.size()) + cols - 1) / cols;
        const int thumbW = 600;
        const int thumbH = 848;
        const int gap = 24;
        const int bannerH = 92;
        const int capH = 38;
        QImage sheet(cols * thumbW + (cols + 1) * gap,
                     bannerH + rows * (thumbH + capH + gap) + gap,
                     QImage::Format_RGBA8888);
        sheet.fill(QColor(QStringLiteral("#111319")));
        QPainter sp(&sheet);
        sp.setRenderHint(QPainter::Antialiasing, true);
        sp.setRenderHint(QPainter::SmoothPixmapTransform, true);
        sp.setFont(QFont(QStringLiteral("Segoe UI"), 24, QFont::Bold));
        sp.setPen(QColor(QStringLiteral("#f1f5f9")));
        sp.drawText(QRect(gap, 16, sheet.width() - gap * 2, 40), Qt::AlignCenter,
            QStringLiteral("%1 — FULL %2-PAGE ONE-SHOT (%3)").arg(doc.title).arg(renderedPages.size()).arg(stylePreset));
        sp.setFont(QFont(QStringLiteral("Segoe UI"), 13));
        sp.setPen(QColor(QStringLiteral("#94a3b8")));
        sp.drawText(QRect(gap, 56, sheet.width() - gap * 2, 26), Qt::AlignCenter,
            QStringLiteral("Crow Studio v13.0 · %1 Panels · %2 Faces Refined · Continuity: %3 · 100% Local RTX Neural Pipeline")
                .arg(totalPanelsRendered).arg(totalFacesRefined)
                .arg(preAudit.passed ? QStringLiteral("PASS (0 issues)") : QStringLiteral("WARN")));

        for (int i = 0; i < renderedPages.size(); ++i) {
            const int c = i % cols;
            const int r = i / cols;
            const int x = gap + c * (thumbW + gap);
            const int y = bannerH + gap + r * (thumbH + capH + gap);
            sp.fillRect(QRect(x - 2, y - 2, thumbW + 4, thumbH + 4), QColor(QStringLiteral("#262b38")));
            sp.drawImage(QRect(x, y, thumbW, thumbH), renderedPages[i]);
            sp.setFont(QFont(QStringLiteral("Segoe UI"), 12, QFont::Bold));
            sp.setPen(QColor(QStringLiteral("#cbd5e1")));
            sp.drawText(QRect(x, y + thumbH + 6, thumbW, capH - 6), Qt::AlignCenter,
                QStringLiteral("P%1 — %2").arg(i + 1).arg(doc.pages[i].title));
        }
        Render3D::WicImageCodec::savePng(sheet, QDir(outDir).filePath(QStringLiteral("oneshot_overview.png")));
    }

    /* Save editable Crow Studio project */
    ProjectStore store(projectRoot);
    QString saveErr;
    const bool projectSaved = store.saveStudioSession(doc, 0, 0, &saveErr);

    /* Export PDF + CBZ */
    StudioSession sess;
    sess.replaceDocument(doc, 0, 0);
    ExportPipeline exp(&sess);
    exp.setPanel3DManager(&mgr);
    exp.setProjectBlobsRoot(blobsDir);
    ExportProfile pdfProf;
    pdfProf.dpi = 200;
    pdfProf.colorMode = ColorMode::Grayscale;
    const QString pdfPath = QDir(outDir).filePath(QStringLiteral("oneshot.pdf"));
    QString pdfErr;
    const bool pdfOk = exp.exportPdfDocument(pdfProf, pdfPath, &pdfErr);

    BookPublishOptions cbzOpts;
    cbzOpts.dpi = 200;
    cbzOpts.maxLongEdgePx = 1800;
    cbzOpts.panel3DManager = &mgr;
    cbzOpts.blobsRootPath = blobsDir;
    const QString cbzPath = QDir(outDir).filePath(QStringLiteral("oneshot.cbz"));
    const BookPublishResult cbzRes = BookPublisher::exportCbz(doc, cbzPath, cbzOpts);

    /* Self-contained interactive HTML reader (Single / Spread / Vertical Strip + arrow keys) */
    QStringList jsPages;
    for (int i = 0; i < pageFileNames.size(); ++i) {
        QString titleEsc = doc.pages[i].title;
        titleEsc.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
        jsPages.append(QStringLiteral("{\"src\":\"%1\",\"title\":\"%2\"}").arg(pageFileNames[i], titleEsc));
    }
    const QString docTitleEsc = doc.title.toHtmlEscaped();
    const QString html = QStringLiteral(
        "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>%1 — Crow Studio Reader</title>"
        "<style>"
        "body{margin:0;background:#0e1015;color:#e5e7eb;font-family:'Segoe UI',system-ui,sans-serif;}"
        "header{position:sticky;top:0;z-index:10;display:flex;gap:12px;align-items:center;justify-content:space-between;padding:12px 20px;background:#161922;border-bottom:1px solid #262b38;}"
        "h1{font-size:15px;margin:0;letter-spacing:.04em;}"
        ".controls{display:flex;gap:8px;align-items:center;flex-wrap:wrap;}"
        "button{background:#232836;color:#e5e7eb;border:1px solid #353c4f;border-radius:6px;padding:6px 12px;cursor:pointer;font-size:12px;}"
        "button.active,button:hover{background:#c2410c;border-color:#ea580c;color:#fff;}"
        "main{display:flex;justify-content:center;align-items:flex-start;padding:24px;min-height:calc(100vh - 60px);}"
        ".single img{max-height:86vh;max-width:94vw;box-shadow:0 16px 48px rgba(0,0,0,.6);background:#fff;}"
        ".spread{display:flex;gap:10px;justify-content:center;flex-wrap:nowrap;}"
        ".spread img{max-height:86vh;max-width:46vw;box-shadow:0 16px 48px rgba(0,0,0,.6);background:#fff;}"
        ".strip{display:flex;flex-direction:column;gap:18px;align-items:center;}"
        ".strip img{max-width:860px;width:94vw;box-shadow:0 12px 36px rgba(0,0,0,.5);background:#fff;}"
        "#info{font-size:12px;color:#94a3b8;min-width:110px;text-align:center;}"
        "</style></head><body>"
        "<header><h1>%1</h1>"
        "<div class=\"controls\">"
        "<button id=\"btnSingle\" class=\"active\">Single Page</button>"
        "<button id=\"btnSpread\">Two-Page Spread</button>"
        "<button id=\"btnStrip\">Vertical Strip</button>"
        "<button id=\"btnPrev\">◀ Prev</button><span id=\"info\"></span><button id=\"btnNext\">Next ▶</button>"
        "</div></header>"
        "<main id=\"stage\" class=\"single\"></main>"
        "<script>"
        "const PAGES=[%2];let idx=0,mode='single';"
        "const stage=document.getElementById('stage'),info=document.getElementById('info');"
        "function render(){stage.className=mode;stage.innerHTML='';"
        "if(mode==='strip'){PAGES.forEach(p=>{const im=document.createElement('img');im.src=p.src;im.alt=p.title;stage.appendChild(im);});info.textContent=PAGES.length+' pages';}"
        "else if(mode==='spread'){const a=PAGES[idx];if(a){const im=document.createElement('img');im.src=a.src;im.alt=a.title;stage.appendChild(im);}const b=PAGES[idx+1];if(b){const im2=document.createElement('img');im2.src=b.src;im2.alt=b.title;stage.appendChild(im2);}info.textContent=(idx+1)+'-'+Math.min(idx+2,PAGES.length)+' / '+PAGES.length;}"
        "else{const p=PAGES[idx];const im=document.createElement('img');im.src=p.src;im.alt=p.title;stage.appendChild(im);info.textContent='Page '+(idx+1)+' / '+PAGES.length;}"
        "['Single','Spread','Strip'].forEach(m=>document.getElementById('btn'+m).classList.toggle('active',mode===m.toLowerCase()));}"
        "function step(d){const s=(mode==='spread')?2:1;idx=Math.max(0,Math.min(PAGES.length-1,idx+d*s));render();}"
        "document.getElementById('btnSingle').onclick=()=>{mode='single';render();};"
        "document.getElementById('btnSpread').onclick=()=>{mode='spread';idx=idx-(idx%2);render();};"
        "document.getElementById('btnStrip').onclick=()=>{mode='strip';render();};"
        "document.getElementById('btnPrev').onclick=()=>step(-1);"
        "document.getElementById('btnNext').onclick=()=>step(1);"
        "window.addEventListener('keydown',e=>{if(e.key==='ArrowLeft')step(-1);if(e.key==='ArrowRight')step(1);});"
        "render();</script></body></html>").arg(docTitleEsc, jsPages.join(QLatin1Char(',')));
    QFile rf(QDir(outDir).filePath(QStringLiteral("reader.html")));
    if (rf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        rf.write(html.toUtf8());
        rf.close();
    }

    const QJsonObject manifest{
        {QStringLiteral("title"), doc.title},
        {QStringLiteral("logline"), doc.storyLogline},
        {QStringLiteral("stylePreset"), stylePreset},
        {QStringLiteral("pageCount"), static_cast<int>(doc.pages.size())},
        {QStringLiteral("totalPanels"), totalPanelsRendered},
        {QStringLiteral("totalFacesRefined"), totalFacesRefined},
        {QStringLiteral("continuityPassed"), preAudit.passed},
        {QStringLiteral("continuityIssues"), static_cast<int>(preAudit.issues.size())},
        {QStringLiteral("autoFixed"), autoFixed},
        {QStringLiteral("projectSaved"), projectSaved},
        {QStringLiteral("pdfExported"), pdfOk},
        {QStringLiteral("pdfError"), pdfErr},
        {QStringLiteral("cbzExported"), cbzRes.success},
        {QStringLiteral("cbzError"), cbzRes.errorMessage},
        {QStringLiteral("totalElapsedMs"), static_cast<qint64>(totalTimer.elapsed())},
        {QStringLiteral("pages"), pagesManifest}
    };
    QFile mf(QDir(outDir).filePath(QStringLiteral("oneshot_manifest.json")));
    if (mf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        mf.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
        mf.close();
    }

    std::fprintf(stderr, "render-oneshot COMPLETE in %.1fs -> %s (pdf=%d cbz=%d project=%d facesRefined=%d)\n",
        totalTimer.elapsed() / 1000.0, outDir.toUtf8().constData(),
        pdfOk ? 1 : 0, cbzRes.success ? 1 : 0, projectSaved ? 1 : 0, totalFacesRefined);
    return (pdfOk && cbzRes.success && projectSaved) ? 0 : 5;
}

int runGenerateCastSheet(
    const QString &outDir,
    const QString &stylePreset)
{
    QElapsedTimer totalTimer;
    totalTimer.start();
    QDir().mkpath(outDir);
    const QString blobsDir = QDir(outDir).filePath(QStringLiteral("blobs"));
    QDir().mkpath(blobsDir);

    ProjectDocument doc = CrowAi::MangaWorldEngine::generateCastReferenceSheetDoc(ProjectDocument{});
    if (doc.pages.isEmpty()) {
        std::fprintf(stderr, "generate-cast-sheet: empty sheet document\n");
        return 1;
    }

    Panel3DManager mgr;
    mgr.setProjectBlobsRoot(blobsDir);
    const int pageW = 1200;
    const int pageH = 1697;
    const QRectF pageRect(0.0, 0.0, pageW, pageH);

    PageNode &pg = doc.pages[0];
    QList<QPair<QString, QString>> prepPairs;
    for (int ni = 0; ni < pg.panels.size(); ++ni) {
        const PanelNode &panel = pg.panels[ni];
        if (!panel.scene3d.enabled) continue;
        prepPairs.append({CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset), stylePreset});
        const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
        const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
        const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
        for (const auto &fr : CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                 panel, doc, stylePreset, mgr, bucket.width(), bucket.height(), 5300 + ni)) {
            prepPairs.append({fr.prompt, stylePreset});
        }
    }
    const CrowAi::DiffusionProbeStatus probe = CrowAi::LocalDiffusionBridge::probeRuntime();
    std::fprintf(stderr, "generate-cast-sheet: preset='%s' panels=%d probe='%s'\n",
        stylePreset.toUtf8().constData(), static_cast<int>(pg.panels.size()), probe.summary.toUtf8().constData());
    CrowAi::LocalDiffusionBridge::preparePromptsForSidecar(prepPairs);

    QJsonArray cellsManifest;
    int facesRefined = 0;
    for (int ni = 0; ni < pg.panels.size(); ++ni) {
        PanelNode &panel = pg.panels[ni];
        if (!panel.scene3d.enabled) continue;
        const int pw = qMax(256, qRound(panel.normalizedRect.width() * pageW));
        const int ph = qMax(256, qRound(panel.normalizedRect.height() * pageH));
        const QSize bucket = CrowAi::LocalDiffusionBridge::snapSdxlBucket(pw, ph);
        const Render3D::LtRenderOutput cond = mgr.renderPanelConditioning(panel.scene3d, bucket.width(), bucket.height());
        if (!cond.success) {
            std::fprintf(stderr, "generate-cast-sheet: cell %d conditioning failed: %s\n",
                ni, cond.errorMessage.toUtf8().constData());
            return 2;
        }
        const CrowAi::ControlNetShotTuning tune = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(panel);
        CrowAi::DiffusionFinishRequest req;
        req.compositeImage = cond.compositePreview;
        req.inkLayer = cond.inkLayer;
        req.depthMap = cond.depthMap;
        req.normalMap = cond.normalMap;
        req.instanceIdMap = cond.instanceIdMap;
        req.openPoseMap = cond.openPoseMap;
        req.stylePreset = stylePreset;
        req.prompt = CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(panel, doc, stylePreset);
        req.protectCharacterMask = false;
        req.targetWidth = pw;
        req.targetHeight = ph;
        req.depthScale = tune.depthScale;
        req.cannyScale = tune.cannyScale;
        req.depthEnd = tune.depthEnd;
        req.cannyEnd = tune.cannyEnd;
        req.seed = 5300 + ni;
        req.faceRegions = CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
            panel, doc, stylePreset, mgr, bucket.width(), bucket.height(), req.seed);

        QElapsedTimer pt;
        pt.start();
        const CrowAi::DiffusionFinishResult res = CrowAi::LocalDiffusionBridge::runFinish(req);
        if (!res.success || res.outputImage.isNull()) {
            std::fprintf(stderr, "generate-cast-sheet: cell %d failed: %s\n",
                ni, res.errorMessage.toUtf8().constData());
            return 3;
        }
        const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, res.outputImage);
        if (blobName.isEmpty()) {
            std::fprintf(stderr, "generate-cast-sheet: cell %d blob write failed\n", ni);
            return 4;
        }
        LayerNode aiLayer;
        aiLayer.id = QStringLiteral("ai-finish-%1").arg(panel.id);
        aiLayer.name = QStringLiteral("AI Finish - %1").arg(panel.label);
        aiLayer.visible = true;
        aiLayer.opacity = 1.0;
        aiLayer.blendMode = LayerBlendMode::Normal;
        aiLayer.rasterImagePath = blobName;
        aiLayer.aiProvenanceTag = QStringLiteral("cast_sheet_v13_%1").arg(stylePreset);
        aiLayer.rasterPanelId = panel.id;
        StudioSession::insertOrReplaceAiFinishLayer(pg, aiLayer);
        panel.scene3d.aiProvenanceTag = aiLayer.aiProvenanceTag;
        facesRefined += res.facesRefined;
        cellsManifest.append(QJsonObject{
            {QStringLiteral("cell"), ni},
            {QStringLiteral("label"), panel.label},
            {QStringLiteral("seed"), req.seed},
            {QStringLiteral("prompt"), req.prompt},
            {QStringLiteral("edgeIoU"), res.edgeIoU},
            {QStringLiteral("facesRefined"), res.facesRefined},
            {QStringLiteral("elapsedMs"), static_cast<qint64>(pt.elapsed())}
        });
        std::fprintf(stderr, "generate-cast-sheet: cell %d '%s' done in %lldms (IoU=%.2f faces=%d)\n",
            ni, panel.label.toUtf8().constData(), static_cast<long long>(pt.elapsed()),
            res.edgeIoU, res.facesRefined);
    }

    QImage sheetImg(pageW, pageH, QImage::Format_RGBA8888);
    sheetImg.fill(Qt::white);
    {
        QPainter sp(&sheetImg);
        PageRenderOptions opts;
        opts.panel3DManager = &mgr;
        opts.blobsRootPath = blobsDir;
        opts.forExport = true;
        opts.showGuidesAndMeta = false;
        opts.burnText = true;
        opts.showPageNumbers = false;
        opts.runningHeader = doc.title;
        PageRenderer::renderPage(sp, pg, pageRect, opts);
    }
    const QString outPng = QDir(outDir).filePath(QStringLiteral("cast_reference_sheet.png"));
    Render3D::WicImageCodec::savePng(sheetImg, outPng);

    QFile mf(QDir(outDir).filePath(QStringLiteral("cast_sheet_manifest.json")));
    if (mf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QJsonObject manifest{
            {QStringLiteral("title"), doc.title},
            {QStringLiteral("stylePreset"), stylePreset},
            {QStringLiteral("castCount"), static_cast<int>(doc.cast.size())},
            {QStringLiteral("panelCount"), static_cast<int>(pg.panels.size())},
            {QStringLiteral("totalFacesRefined"), facesRefined},
            {QStringLiteral("elapsedMs"), static_cast<qint64>(totalTimer.elapsed())},
            {QStringLiteral("cells"), cellsManifest}
        };
        mf.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
        mf.close();
    }
    std::fprintf(stderr, "generate-cast-sheet COMPLETE in %.1fs -> %s (facesRefined=%d)\n",
        totalTimer.elapsed() / 1000.0, outPng.toUtf8().constData(), facesRefined);
    return 0;
}
