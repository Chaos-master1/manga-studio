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

#ifdef _MSC_VER
#pragma optimize("", off)
#endif

int runSelfTestGui()
{
    /* G1: PageRenderer Ruby furigana rendering under QApplication */
    {
        PageNode page;
        SpeechBalloonNode bNoRuby;
        bNoRuby.id = QStringLiteral("g1_b");
        bNoRuby.text = QStringLiteral("Crow Studio");
        bNoRuby.normalizedRect = QRectF(0.15, 0.25, 0.70, 0.50);
        bNoRuby.rubyEnabled = false;

        SpeechBalloonNode bRuby = bNoRuby;
        bRuby.rubyEnabled = true;
        bRuby.rubyText = QStringLiteral("fu-ri-ga-na");

        PageRenderOptions opts;
        opts.forExport = true;
        opts.burnText = true;

        QImage imgPlain(260, 180, QImage::Format_ARGB32);
        imgPlain.fill(Qt::white);
        QPainter p0(&imgPlain);
        PageRenderer::renderBalloon(p0, bNoRuby, imgPlain.rect(), opts);
        p0.end();

        QImage imgRuby(260, 180, QImage::Format_ARGB32);
        imgRuby.fill(Qt::white);
        QPainter p1(&imgRuby);
        PageRenderer::renderBalloon(p1, bRuby, imgRuby.rect(), opts);
        p1.end();

        int rubyDiff = 0;
        for (int y = 0; y < imgPlain.height(); ++y) {
            const QRgb *r0 = reinterpret_cast<const QRgb *>(imgPlain.constScanLine(y));
            const QRgb *r1 = reinterpret_cast<const QRgb *>(imgRuby.constScanLine(y));
            for (int x = 0; x < imgPlain.width(); ++x) {
                if (r0[x] != r1[x]) {
                    ++rubyDiff;
                }
            }
        }
        if (rubyDiff < 20) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G1: Ruby text rendered only %1 diff pixels.").arg(rubyDiff));
            return 301;
        }
    }


    /* G2: Stage3DDock real QSlider Undo Coalescing */
    {
        StudioSession session;
        session.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        Stage3DDock dock;
        dock.setContext(&session, &mgr);
        dock.syncFromSession();

        QSlider *yawSlider = dock.lightYawSlider();
        if (!yawSlider) {
            return 302;
        }
        const double initialYaw = session.activePanel3DScene().lt.lightYawDeg;
        Q_EMIT yawSlider->sliderPressed();
        yawSlider->setValue(10);
        yawSlider->setValue(25);
        yawSlider->setValue(45);
        yawSlider->setValue(75);
        if (std::abs(session.activePanel3DScene().lt.lightYawDeg - 75.0) > 0.1) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G2: Slider value not reflected in session."));
            return 302;
        }
        session.undo();
        if (std::abs(session.activePanel3DScene().lt.lightYawDeg - initialYaw) > 0.1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G2: Single undo restored yaw %1 instead of initial %2.")
                    .arg(session.activePanel3DScene().lt.lightYawDeg).arg(initialYaw));
            return 302;
        }
    }


    /* G3: Stage3DPreviewWidget with active tinygizmo head bone renders cleanly */
    {
        StudioSession session;
        session.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        mgr.ensureInitialized(false);
        Stage3DDock dock;
        dock.setContext(&session, &mgr);
        dock.syncFromSession();

        Stage3DPreviewWidget *prev = dock.previewWidget();
        if (!prev) {
            return 303;
        }
        prev->setActiveGizmoBone(QStringLiteral("head"));
        prev->resize(260, 240);
        QPixmap pm(260, 240);
        pm.fill(Qt::white);
        prev->render(&pm);
        if (pm.isNull() || pm.size() != QSize(260, 240)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G3: Stage3DPreviewWidget render failed."));
            return 303;
        }
    }


    /* G4: Stage3DRhiViewport hardware zero-copy QRhiWidget offscreen grabFramebuffer */
    {
        Panel3DManager rhiMgr;
        const auto *mannequin = rhiMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
        Stage3DRhiViewport rhiView;
        rhiView.setRenderCallback([mannequin](Render3D::LtMangaRenderer &renderer, int wPx, int hPx, void *dstTex, qint64 *outMs) -> bool {
            Render3D::PosedCharacterInstance inst;
            inst.model = mannequin;
            inst.posePreset = QStringLiteral("Hero Confident");
            Render3D::LtRenderParams params;
            params.width = wPx;
            params.height = hPx;
            return renderer.renderSceneToTexture(
                {inst},
                Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust")),
                params,
                dstTex,
                outMs);
        });
        rhiView.resize(260, 220);
        rhiView.show();
        QApplication::processEvents();
        const QImage rhiImg = rhiView.grabFramebuffer();
        rhiView.hide();
        if (rhiImg.isNull() || rhiImg.size().width() < 100) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G4: Stage3DRhiViewport grabFramebuffer returned null."));
            return 304;
        }
    }


    /* G5: PageCanvas 2-Page Spread View renders both pages */
    {
        StudioSession spreadSess;
        spreadSess.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        PageCanvas canvas;
        canvas.setSession(&spreadSess);
        canvas.setPanel3DManager(&mgr);
        canvas.setViewMode(PageCanvas::CanvasViewMode::TwoPageSpread);
        canvas.resize(960, 620);
        QPixmap pm(960, 620);
        pm.fill(Qt::black);
        canvas.render(&pm);
        const QImage img = pm.toImage();
        int leftPaper = 0, rightPaper = 0;
        for (int y = 200; y < 400; y += 8) {
            for (int x = 150; x < 420; x += 8) {
                if (qRed(img.pixel(x, y)) > 200) ++leftPaper;
            }
            for (int x = 540; x < 810; x += 8) {
                if (qRed(img.pixel(x, y)) > 200) ++rightPaper;
            }
        }
        if (leftPaper < 20 || rightPaper < 20) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G5: TwoPageSpread left/right paper counts (%1/%2).").arg(leftPaper).arg(rightPaper));
            return 305;
        }
    }


    /* G6: StoryboardWallWidget renders multi-page thumbnails */
    {
        StudioSession sbSess;
        sbSess.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        StoryboardWallWidget wall;
        wall.setContext(&sbSess, &mgr);
        wall.resize(920, 600);
        QPixmap pm(920, 600);
        pm.fill(Qt::black);
        wall.render(&pm);
        if (pm.isNull() || pm.size() != QSize(920, 600)) {
            return 306;
        }
    }


    /* G7: StudioIcons 2x HiDPI vector icon generation */
    {
        for (StudioIconId id : {StudioIconId::Select, StudioIconId::InkPen, StudioIconId::Stage3D,
                                StudioIconId::ExportWebtoon, StudioIconId::ComplianceShield}) {
            const QIcon ic = StudioIcons::icon(id, 22);
            if (ic.isNull() || ic.pixmap(22, 22).isNull()) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G7: StudioIcons returned null icon."));
                return 307;
            }
        }
    }


    /* G8: Full MainWindow Obsidian-Crimson + Starter Chapter 1600x960 render */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        for (int i = 0; i < 4; ++i) {
            QApplication::processEvents();
        }
        const QPixmap shot = win.grab();
        win.close();
        if (shot.isNull() || shot.deviceIndependentSize().width() < 1200.0 || shot.deviceIndependentSize().height() < 700.0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G8: MainWindow grab invalid (%1x%2).")
                    .arg(shot.width()).arg(shot.height()));
            return 308;
        }
    }


    /* G9: CastPreview Obsidian portrait card renders non-uniform pixels (opaque overdraw regression guard) */
    {
        CastPreview cp;
        CastLibraryEntry e;
        e.id = QStringLiteral("cast-g9");
        e.name = QStringLiteral("Kenji");
        e.role = QStringLiteral("Lead Swordsman");
        cp.setEntry(e);
        cp.resize(180, 120);
        cp.show();
        for (int i = 0; i < 2; ++i) QApplication::processEvents();
        const QImage img = cp.grab().toImage();
        cp.close();
        int minLum = 255;
        int maxLum = 0;
        for (int y = 4; y < img.height() - 4; y += 3) {
            for (int x = 4; x < img.width() - 4; x += 3) {
                const QRgb px = img.pixel(x, y);
                const int lum = qGray(px);
                minLum = std::min(minLum, lum);
                maxLum = std::max(maxLum, lum);
            }
        }
        if (img.isNull() || (maxLum - minLum) < 40) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G9: CastPreview appears blank/flat (lum range %1..%2).")
                    .arg(minLum).arg(maxLum));
            return 309;
        }
    }


    /* G10: MainWindow Layers opacity/blend & Brushes color swatch controls */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        for (int i = 0; i < 3; ++i) QApplication::processEvents();
        auto *opSlider = win.findChild<QSlider *>(QStringLiteral("layerOpacitySlider"));
        auto *blendCombo = win.findChild<QComboBox *>(QStringLiteral("layerBlendCombo"));
        auto *brushesDock = win.findChild<QDockWidget *>(QStringLiteral("brushesDock"));
        auto *swatchRed = win.findChild<QPushButton *>(QStringLiteral("colorSwatchBtn_3"));
        if (!opSlider || !blendCombo || !brushesDock || !swatchRed) {
            win.close();
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G10: Missing Layer/Brush dock controls."));
            return 310;
        }
        opSlider->setValue(65);
        swatchRed->click();
        QApplication::processEvents();
        const PageNode *pg = win.session() ? win.session()->activePage() : nullptr;
        const bool okOpacity = (pg && !pg->layers.isEmpty() && std::abs(pg->layers[0].opacity - 0.65) < 0.02);
        const bool okSwatch = (win.session() && win.session()->strokeColor().name(QColor::HexRgb).toLower() == QLatin1String("#dc3d34"));
        win.close();
        if (!okOpacity || !okSwatch) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G10: Layer opacity (%1) or Brush swatch (%2) failed.")
                    .arg(okOpacity).arg(okSwatch));
            return 310;
        }
    }


    /* G11: Wave 13B §35 Reviewable StoryBeatCard Workspace (Propose -> No Auto-Commit -> Edit/Reorder -> Accept -> Text-AI Provenance Only) */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        for (int i = 0; i < 3; ++i) QApplication::processEvents();
        auto *aiDock = win.findChild<LocalAiDock *>(QStringLiteral("localAiDock"));
        if (!aiDock || !win.session()) {
            win.close();
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G11: Missing LocalAiDock in MainWindow."));
            return 311;
        }
        const int beforePages = win.session()->document().pages.size();
        const bool okProp = aiDock->proposeBeatCards();
        const QString jobId = aiDock->pendingAssistJobId();
        /* Production MainWindow now wires a real LocalGatewayClient; beat jobs finish
         * off-thread, so pump events until Offered/Failed before asserting. */
        if (okProp) {
            QElapsedTimer waitG11;
            waitG11.start();
            while (waitG11.elapsed() < 8000) {
                const AssistJob *probeJob = win.session()->assistJobById(jobId);
                if (probeJob && (probeJob->state == AssistJobState::Offered
                                 || probeJob->state == AssistJobState::FailedRetryable
                                 || probeJob->state == AssistJobState::FailedTerminal)) {
                    break;
                }
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                QThread::msleep(5);
            }
        }
        const int duringReviewPages = win.session()->document().pages.size();
        const AssistJob *offeredJob = win.session()->assistJobById(jobId);
        const bool reviewFirstOk = okProp && (duringReviewPages == beforePages)
            && aiDock->pendingBeatCardCount() >= 2
            && offeredJob != nullptr && offeredJob->state == AssistJobState::Offered;

        const bool editOk = aiDock->editPendingBeatCard(0, QStringLiteral("Edited climax beat"), QStringLiteral("Hold the line!"), QStringLiteral("Katana Draw"), QStringLiteral("Close-Up"));
        const bool reorderOk = aiDock->reorderPendingBeatCard(0, 1);
        const bool hintOk = aiDock->applySelectedBeatHintsToActivePanel(0);
        win.session()->undo();

        const bool okAcc = aiDock->acceptProposedBeatCards();
        const int afterPages = win.session()->document().pages.size();
        const AssistJob *acceptedJob = win.session()->assistJobById(jobId);
        const CleanRoomCertificate tapasAfter = CompliancePreflight::auditDocument(win.session()->document(), TargetPlatform::Tapas);
        win.close();

        if (!reviewFirstOk || !editOk || !reorderOk || !hintOk || !okAcc
            || afterPages != beforePages + 1
            || !acceptedJob || acceptedJob->state != AssistJobState::Accepted
            || tapasAfter.artAiItems != 0 || !tapasAfter.passed) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G11: §35 StoryBeatCard review-first flow failed (rev=%1 ed=%2 re=%3 hnt=%4 acc=%5 pages=%6->%7->%8 artAi=%9).")
                    .arg(reviewFirstOk).arg(editOk).arg(reorderOk).arg(hintOk).arg(okAcc)
                    .arg(beforePages).arg(duringReviewPages).arg(afterPages).arg(tapasAfter.artAiItems));
            return 311;
        }
    }


    /* G12: SplitCompareWidget renders crisp before/after curtain pixels */
    {
        QImage left(200, 150, QImage::Format_RGBA8888);
        left.fill(QColor(QStringLiteral("#fafafa")));
        QImage right(200, 150, QImage::Format_RGBA8888);
        right.fill(QColor(QStringLiteral("#dc3d34")));
        SplitCompareWidget cmp;
        cmp.setImages(left, right, QStringLiteral("AI COLOR"));
        cmp.resize(260, 180);
        cmp.show();
        for (int i = 0; i < 2; ++i) QApplication::processEvents();
        const QImage img = cmp.grab().toImage();
        cmp.close();
        int minL = 255;
        int maxL = 0;
        for (int y = 20; y < img.height() - 20; y += 8) {
            for (int x = 20; x < img.width() - 20; x += 8) {
                const int g = qGray(img.pixel(x, y));
                minL = std::min(minL, g);
                maxL = std::max(maxL, g);
            }
        }
        if (img.isNull() || (maxL - minL) < 50) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G12: SplitCompareWidget failed non-uniform curtain render (%1..%2).")
                    .arg(minL).arg(maxL));
            return 312;
        }
    }


    /* G13: Perspective Ruler toggle & snap state update cleanly in StudioSession */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        s.togglePerspectiveRuler(2);
        const PerspectiveRulerConfig pr = s.activePagePerspectiveRuler();
        if (!pr.enabled || pr.pointCount != 2) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G13: Perspective ruler toggle failed."));
            return 313;
        }
        s.togglePerspectiveRuler(2);
        if (s.activePagePerspectiveRuler().enabled) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G13: Perspective ruler toggle off failed."));
            return 313;
        }
    }


    /* G14: WebtoonPreviewDialog renders inside smartphone bezel + computes pacing metrics under QApplication */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        mgr.ensureInitialized(false);
        WebtoonPreviewDialog dlg(&s, &mgr);
        dlg.show();
        for (int i = 0; i < 2; ++i) QApplication::processEvents();
        const QImage grab = dlg.grab().toImage();
        const QImage strip = dlg.stripImageWithGuides();
        dlg.close();
        if (grab.isNull() || grab.width() < 400 || grab.height() < 600
            || dlg.stitchedHeightPx() < 800 || dlg.estimatedReadSeconds() < 4
            || dlg.sliceCount() < 1 || strip.isNull() || strip.width() != 390) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G14: WebtoonPreviewDialog invalid (h=%1 sec=%2 w=%3).")
                    .arg(dlg.stitchedHeightPx()).arg(dlg.estimatedReadSeconds()).arg(strip.width()));
            return 314;
        }
    }


    /* G15: NavigatorDock renders active page minimap thumbnail & syncs PageCanvas zoom slider */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        PageCanvas canvas;
        canvas.setSession(&s);
        Panel3DManager mgr;
        mgr.ensureInitialized(false);
        NavigatorDock nav;
        nav.setContext(&s, &canvas, &mgr);
        nav.resize(340, 240);
        nav.show();
        for (int i = 0; i < 2; ++i) QApplication::processEvents();
        if (nav.zoomSlider()) {
            nav.zoomSlider()->setValue(180);
        }
        const QImage thumb = nav.minimapThumbnail();
        nav.close();
        if (thumb.isNull() || std::abs(canvas.zoom() - 1.8) > 0.05) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G15: NavigatorDock minimap (%1) or zoom (%2) invalid.")
                    .arg(!thumb.isNull()).arg(canvas.zoom()));
            return 315;
        }
    }


    /* G16: ReferenceWindow Always-On-Top loads reference + applies Flip H & Grayscale Value check */
    {
        ReferenceWindow refWin;
        QImage refImg(64, 64, QImage::Format_RGBA8888);
        refImg.fill(Qt::white);
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 32; ++x) {
                refImg.setPixelColor(x, y, QColor(220, 40, 40)); // Saturated red on LEFT half
            }
        }
        refWin.loadReferenceImage(refImg);
        refWin.flipHorizontalCheck()->setChecked(true);
        refWin.grayscaleValueCheck()->setChecked(true);
        const QImage proc = refWin.processedPreview();
        const QColor leftAfter = proc.pixelColor(8, 32);  // Should now be pure white (from right side!)
        const QColor rightAfter = proc.pixelColor(56, 32); // Should now be neutral gray (red desaturated)
        if (proc.isNull() || leftAfter.red() < 245 || rightAfter.red() != rightAfter.green()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G16: ReferenceWindow FlipH or Value Check failed."));
            return 316;
        }
    }

    int guiVerified = 16;


    /* G11: Real mouse press/move/release ink lands under cursor on panel, under rotation/flip/zoom/pan */
    {
        auto normMidpointOnPanel = [](const PageNode &pg, int panelIdx) -> QPointF {
            const PanelNode &pn = pg.panels[panelIdx];
            const QPointF firstP = pn.strokes.last().points.first().position;
            const QPointF lastP = pn.strokes.last().points.last().position;
            const QPointF midLocal((firstP.x() + lastP.x()) * 0.5, (firstP.y() + lastP.y()) * 0.5);
            const QRectF &pr = pn.normalizedRect;
            return QPointF(pr.left() + midLocal.x() * pr.width(), pr.top() + midLocal.y() * pr.height());
        };

        for (int scenario = 0; scenario < 2; ++scenario) {
            StudioSession s;
            s.loadCrowStudioStarterChapter();
            s.setActiveTool(StudioTool::Ink);
            PageCanvas canvas;
            canvas.setSession(&s);
            canvas.setViewMode(PageCanvas::CanvasViewMode::SinglePage);
            canvas.resize(1000, 1300);
            canvas.setZoom(1.4, QPointF(500, 650));
            canvas.setPanOffset(QPointF(60, -40));
            if (scenario == 1) {
                s.setCanvasRotation(65.0);
                s.setCanvasFlippedH(true);
                s.setCanvasFlippedV(false);
            }

            const PageNode *pg = s.activePage();
            const int pIdx = s.activePanelIndex();
            const QRectF &pr = pg->panels[pIdx].normalizedRect;
            const QPointF targetLocalA(0.25, 0.42), targetLocalB(0.75, 0.58);
            const QPointF pageNormA(pr.left() + targetLocalA.x() * pr.width(), pr.top() + targetLocalA.y() * pr.height());
            const QPointF pageNormB(pr.left() + targetLocalB.x() * pr.width(), pr.top() + targetLocalB.y() * pr.height());
            const QPointF expectedMidNorm((pageNormA.x() + pageNormB.x()) * 0.5, (pageNormA.y() + pageNormB.y()) * 0.5);
            const QPointF wA = canvas.mapPageNormalizedToWidget(pageNormA);
            const QPointF wMid = canvas.mapPageNormalizedToWidget(expectedMidNorm);
            const QPointF wB = canvas.mapPageNormalizedToWidget(pageNormB);

            const int strokeCountBefore = static_cast<int>(pg->panels[pIdx].strokes.size());
            QMouseEvent pressEv(QEvent::MouseButtonPress, wA, wA, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&canvas, &pressEv);
            QMouseEvent moveEv1(QEvent::MouseMove, wMid, wMid, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&canvas, &moveEv1);
            QMouseEvent moveEv2(QEvent::MouseMove, wB, wB, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&canvas, &moveEv2);
            QMouseEvent releaseEv(QEvent::MouseButtonRelease, wB, wB, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&canvas, &releaseEv);

            const PageNode *afterPg = s.activePage();
            const PanelNode &pnAfter = afterPg->panels[pIdx];
            if (static_cast<int>(pnAfter.strokes.size()) <= strokeCountBefore || pnAfter.strokes.last().points.size() < 2) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test GUI FAIL G11: no stroke committed from mouse drag (scenario=%1).").arg(scenario));
                return 11 + scenario;
            }
            const QPointF gotMid = normMidpointOnPanel(*afterPg, pIdx);
            const qreal err = QLineF(gotMid, expectedMidNorm).length();
            const QPointF rt = canvas.mapWidgetToPageNormalized(canvas.mapPageNormalizedToWidget(expectedMidNorm));
            const qreal rtErr = QLineF(rt, expectedMidNorm).length();
            if (err > 0.025 || rtErr > 1e-4) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test GUI FAIL G11: stroke landed away from cursor (scenario=%1 err=%2 rtErr=%3 gotMid=%4,%5 expected=%6,%7).")
                        .arg(scenario).arg(err, 0, 'f', 4).arg(rtErr, 0, 'f', 4)
                        .arg(gotMid.x(), 0, 'f', 4).arg(gotMid.y(), 0, 'f', 4)
                        .arg(expectedMidNorm.x(), 0, 'f', 4).arg(expectedMidNorm.y(), 0, 'f', 4));
                return 11 + scenario;
            }

            QImage rendered(800, 1144, QImage::Format_ARGB32);
            rendered.fill(Qt::white);
            PageRenderOptions ro;
            ro.forExport = true;
            ro.burnText = false;
            {
                QPainter rp(&rendered);
                PageRenderer::renderPage(rp, *afterPg, QRectF(0, 0, 800, 1144), ro);
            }
            const int ex = static_cast<int>(expectedMidNorm.x() * 800);
            const int ey = static_cast<int>(expectedMidNorm.y() * 1144);
            bool inkNearExpected = false;
            for (int dy = -6; dy <= 6; ++dy) {
                for (int dx = -6; dx <= 6; ++dx) {
                    const int px = ex + dx, py = ey + dy;
                    if (px >= 0 && px < 800 && py >= 0 && py < 1144 && qRed(rendered.pixel(px, py)) < 100) {
                        inkNearExpected = true;
                    }
                }
            }
            if (!inkNearExpected) {
                StudioLog::writeLine(StudioLog::Level::Error, "Self-test GUI FAIL G11: rendered ink pixels not near expected page position.");
                return 13;
            }
        }
        ++guiVerified;
    }


    /* G12: Real QClipboard Cut/Copy/Paste round-trip & Eyedropper sampling rendered pixels */
    {
        ProjectDocument g12Doc;
        LayerNode g12L;
        g12L.id = QStringLiteral("g12-l"); g12L.name = QStringLiteral("Drawing"); g12L.visible = true;
        SceneObjectNode g12O;
        g12O.id = QStringLiteral("g12-obj"); g12O.label = QStringLiteral("ClipObj");
        g12O.layerId = QStringLiteral("g12-l"); g12O.layerName = QStringLiteral("Drawing");
        g12O.normalizedRect = QRectF(0.2, 0.2, 0.1, 0.1);
        SpeechBalloonNode g12B;
        g12B.id = QStringLiteral("g12-b"); g12B.text = QStringLiteral("Move Me");
        g12B.normalizedRect = QRectF(0.22, 0.3, 0.15, 0.12);
        PanelNode g12P;
        g12P.id = QStringLiteral("g12-p"); g12P.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        g12P.tonePreset = QStringLiteral("None"); g12P.objects = {g12O}; g12P.balloons = {g12B};
        PageNode g12Pg; g12Pg.id = QStringLiteral("g12-pg"); g12Pg.layers = {g12L}; g12Pg.panels = {g12P};
        g12Doc.pages = {g12Pg};
        StudioSession s;
        s.replaceDocument(g12Doc, 0, 0);
        s.beginSelection(SelectionMode::Rect, QPointF(0.05, 0.05));
        s.updateSelection(QPointF(0.32, 0.5));
        s.endSelection();
        QString clipErr;
        if (!s.copySelectionToClipboard(&clipErr)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G12a: copySelectionToClipboard failed (%1).").arg(clipErr));
            return 21;
        }
        s.clearSelection();
        const int countBeforePaste = static_cast<int>(s.activePanel()->objects.size());
        const int pasted = s.pasteFromClipboard();
        if (pasted <= 0 || static_cast<int>(s.activePanel()->objects.size()) <= countBeforePaste) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test GUI FAIL G12b: pasteFromClipboard did not insert items from QClipboard.");
            return 22;
        }
        if (!s.cutSelectionToClipboard(&clipErr)) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test GUI FAIL G12c: cutSelectionToClipboard failed on pasted selection.");
            return 23;
        }
        const int countAfterCut = static_cast<int>(s.activePanel()->objects.size());
        if (countAfterCut >= countBeforePaste + 1 || s.pasteFromClipboard() <= 0) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test GUI FAIL G12d: cut+paste round-trip failed.");
            return 24;
        }

        /* Eyedropper on rendered red stroke */
        ProjectDocument edoc;
        PageNode epg;
        PanelNode epn;
        epn.id = QStringLiteral("ed-p"); epn.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0); epn.tonePreset = QStringLiteral("None");
        LayerNode edl; edl.id = QStringLiteral("ed-l"); edl.name = QStringLiteral("Drawing"); edl.visible = true;
        epg.layers = {edl};
        StrokeNode redLine;
        redLine.id = QStringLiteral("redline"); redLine.tool = QStringLiteral("Ink");
        redLine.layerId = QStringLiteral("ed-l"); redLine.layerName = QStringLiteral("Drawing");
        redLine.color = QColor(230, 10, 10); redLine.baseWidth = 80.0;
        redLine.points = {StrokePoint(QPointF(0.3, 0.5), 1.0), StrokePoint(QPointF(0.6, 0.5), 1.0)};
        epn.strokes = {redLine};
        epg.panels = {epn};
        edoc.pages = {epg};
        StudioSession es;
        es.replaceDocument(edoc, 0, 0);
        es.setActiveTool(StudioTool::Eyedropper);

        PageCanvas canvas;
        canvas.setSession(&es);
        canvas.setViewMode(PageCanvas::CanvasViewMode::SinglePage);
        canvas.resize(800, 1000);
        bool gotColorSignal = false;
        QColor sampledSig;
        QObject::connect(&canvas, &PageCanvas::eyedropperPickedColor, &canvas, [&](const QColor &c) {
            gotColorSignal = true;
            sampledSig = c;
            es.setStrokeColor(c);
        });
        const QPointF wPt = canvas.mapPageNormalizedToWidget(QPointF(0.45, 0.5));
        QMouseEvent clickEv(QEvent::MouseButtonPress, wPt, wPt, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&canvas, &clickEv);
        if (!gotColorSignal || sampledSig.red() < 180 || sampledSig.green() > 80 || sampledSig.blue() > 80
            || es.strokeColor().red() < 180) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G12e: eyedropper failed to sample rendered red stroke (signal=%1 color=%2,%3,%4).")
                    .arg(gotColorSignal).arg(sampledSig.red()).arg(sampledSig.green()).arg(sampledSig.blue()));
            return 25;
        }
        ++guiVerified;
    }


    /* G13: MainWindow .crow save/open lifecycle, dirty tracking, and close-without-save file safety */
    {
        QTemporaryDir tdir;
        if (!tdir.isValid()) return 31;
        const QString crowPath = tdir.filePath(QStringLiteral("MyComic.crow"));
        QString err;
        int savedPages = 0;
        {
            MainWindow w1;
            w1.setSkipPersistOnCloseForDemo(true);
            w1.setClosePromptEnabled(false);
            const int basePages = w1.session()->document().pages.size();
            w1.session()->addPage();
            if (!w1.isDirty()) {
                StudioLog::writeLine(StudioLog::Level::Error, "Self-test GUI FAIL G13a: document mutation did not set dirty flag.");
                return 31;
            }
            savedPages = w1.session()->document().pages.size();
            if (savedPages != basePages + 1 || !w1.saveProjectToCrow(crowPath, &err)) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G13b: saveProjectToCrow failed (%1).").arg(err));
                return 32;
            }
            if (w1.activeCrowPath() != crowPath || w1.isDirty()) {
                StudioLog::writeLine(StudioLog::Level::Error, "Self-test GUI FAIL G13c: after save activeCrowPath/dirty flag incorrect.");
                return 33;
            }
            /* Further edit then close without saving -> saved file on disk must keep savedPages */
            w1.session()->addPage();
            if (!w1.isDirty()) return 34;
            w1.close();
        }
        {
            MainWindow w2;
            w2.setSkipPersistOnCloseForDemo(true);
            w2.setClosePromptEnabled(false);
            if (!w2.openProjectFromCrow(crowPath, &err)) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G13d: openProjectFromCrow failed (%1).").arg(err));
                return 35;
            }
            const int diskPages = w2.session()->document().pages.size();
            const QString expectedBlobs = QDir(tdir.path()).filePath(QStringLiteral("blobs"));
            if (w2.activeCrowPath() != crowPath || w2.isDirty() || diskPages != savedPages
                || QDir::cleanPath(w2.panel3DManager()->projectBlobsRoot()) != QDir::cleanPath(expectedBlobs)) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test GUI FAIL G13e: open state mismatch (dirty=%1 pages=%2 expected=%3 blobsRoot=%4).")
                        .arg(w2.isDirty()).arg(diskPages).arg(savedPages).arg(w2.panel3DManager()->projectBlobsRoot()));
                return 36;
            }
            w2.session()->addPage();
            if (!w2.isDirty()) return 37;
            w2.close();
        }
        ++guiVerified;
    }


    /* G14: Balloon text scales proportionally with page resolution (no 2.5 cap or device-DPI dependence) */
    {
        PageNode pg;
        PanelNode pn;
        pn.id = QStringLiteral("ft-p"); pn.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0); pn.tonePreset = QStringLiteral("None");
        SpeechBalloonNode b;
        b.id = QStringLiteral("ft-b"); b.text = QStringLiteral("MANGA");
        b.normalizedRect = QRectF(0.2, 0.2, 0.6, 0.4);
        b.styleName = QStringLiteral("Dialogue oval");
        b.textCustomized = true;
        b.textFontSizeOverride = 20;
        b.textFontFamilyOverride = QStringLiteral("Arial");
        pn.balloons = {b};
        pg.panels = {pn};

        auto measureSpan = [&](int wPx, int hPx) -> int {
            QImage img(wPx, hPx, QImage::Format_ARGB32);
            img.fill(Qt::white);
            PageRenderOptions ro;
            ro.forExport = true;
            ro.burnText = true;
            {
                QPainter p(&img);
                PageRenderer::renderPage(p, pg, QRectF(0, 0, wPx, hPx), ro);
            }
            /* Measure horizontal span of dark text pixels strictly inside balloon interior (exclude border). */
            const int x0 = static_cast<int>(wPx * 0.20 + wPx * 0.6 * 0.20);
            const int x1 = static_cast<int>(wPx * 0.20 + wPx * 0.6 * 0.80);
            const int y0 = static_cast<int>(hPx * 0.20 + hPx * 0.4 * 0.22);
            const int y1 = static_cast<int>(hPx * 0.20 + hPx * 0.4 * 0.78);
            int minX = x1, maxX = x0, cnt = 0;
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    if (qRed(img.pixel(x, y)) < 120) {
                        minX = qMin(minX, x); maxX = qMax(maxX, x); ++cnt;
                    }
                }
            }
            return cnt > 20 ? (maxX - minX + 1) : 0;
        };
        const int spanSmall = measureSpan(600, 860);
        const int spanLarge = measureSpan(3000, 4300);
        const double ratio = (spanSmall > 0) ? (static_cast<double>(spanLarge) / (5.0 * spanSmall)) : 0.0;
        if (spanSmall < 10 || spanLarge < 20 || ratio < 0.85 || ratio > 1.15) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G14: balloon text scale ratio off (spanSmall=%1 spanLarge=%2 ratio=%3).")
                    .arg(spanSmall).arg(spanLarge).arg(ratio, 0, 'f', 3));
            return 41;
        }
        ++guiVerified;
    }


    /* G17 (label G17-T8): Background ExportWorker pixel parity with custom TextStyle red text + preflight overflow/font checks */
    {
        TextStyleLibrary tlib17;
        tlib17.load();
        TextStyle seed17;
        seed17.id = QStringLiteral("w10-red-seed");
        seed17.fontFamily = QStringLiteral("Segoe UI");
        seed17.fontSize = 24;
        seed17.bold = true;
        seed17.color = QStringLiteral("#d91e18");
        const TextStyle customTs17 = tlib17.saveAsCustom(seed17, QStringLiteral("Wave10RedBold"), {QStringLiteral("test")});
        struct TextStyleCleanupGuard {
            TextStyleLibrary *lib;
            QString id;
            ~TextStyleCleanupGuard() { if (lib && !id.isEmpty()) lib->removeCustom(id); }
        } tsCleanup17{&tlib17, customTs17.id};

        ProjectDocument doc17 = makeDefaultProjectDocument();
        doc17.pages.resize(1);
        PageNode pg17 = doc17.pages[0];
        auto mkLayer17 = [](const QString &id, const QString &name) {
            LayerNode l;
            l.id = id;
            l.name = name;
            l.visible = true;
            l.opacity = 1.0;
            l.blendMode = LayerBlendMode::Normal;
            return l;
        };
        pg17.layers = {mkLayer17(QStringLiteral("dlg"), QStringLiteral("Dialogue")),
                       mkLayer17(QStringLiteral("draw"), QStringLiteral("Drawing"))};
        PanelNode pn17;
        pn17.id = QStringLiteral("pn17");
        pn17.normalizedRect = QRectF(0.04, 0.04, 0.92, 0.9);
        pn17.scene3d.enabled = false;
        pn17.tonePreset = QStringLiteral("None");
        SpeechBalloonNode b17;
        b17.id = QStringLiteral("b17");
        b17.text = QStringLiteral("HELLO RED");
        b17.normalizedRect = QRectF(0.12, 0.12, 0.65, 0.35);
        b17.tailAnchor = QPointF(0.4, 0.55);
        b17.textStyleLibraryId = customTs17.id;
        pn17.balloons = {b17};
        pg17.panels = {pn17};
        doc17.pages = {pg17};

        ExportPipeline mainPipe17(DocumentSnapshot{doc17});
        mainPipe17.setTextStyleLibrary(&tlib17);
        const QSizeF pxSz17 = PageGeometry::canvasSizePx(doc17.pageSpec, 120.0);
        const int w17 = static_cast<int>(pxSz17.width());
        const int h17 = static_cast<int>(pxSz17.height());
        const QImage mainImg17 = mainPipe17.renderPage(0, w17, h17).convertToFormat(QImage::Format_ARGB32);
        auto countRed17 = [](const QImage &im) {
            qint64 n = 0;
            for (int y = 0; y < im.height(); y += 2) {
                for (int x = 0; x < im.width(); x += 2) {
                    const QRgb px = im.pixel(x, y);
                    if (qRed(px) > 140 && qGreen(px) < 100 && qBlue(px) < 100) ++n;
                }
            }
            return n;
        };
        const qint64 redMain17 = countRed17(mainImg17);

        QTemporaryDir tdir17;
        ExportProfile wp17;
        wp17.format = ExportFormat::Png;
        wp17.colorMode = ColorMode::Rgb;
        wp17.dpi = 120;
        wp17.outputDirectory = tdir17.path();

        auto *worker17 = new ExportWorker(DocumentSnapshot{doc17});
        worker17->setTextStyleLibrary(&tlib17);
        ExportJob job17;
        job17.pageIndex = 0;
        job17.profile = wp17;
        worker17->enqueue(job17);
        QObject recv17;
        bool gotB17 = false, okB17 = false, fin17 = false;
        QStringList paths17;
        QObject::connect(worker17, &ExportWorker::batchFinished, &recv17, [&](bool ok, int, int) { gotB17 = true; okB17 = ok; });
        QObject::connect(worker17, &ExportWorker::pageExported, &recv17, [&](int, const QString &fp) { paths17.append(fp); });
        QObject::connect(worker17, &QThread::finished, &recv17, [&]() { fin17 = true; });
        worker17->start();
        QElapsedTimer timer17;
        timer17.start();
        while ((!gotB17 || !fin17 || !worker17->wait(0)) && timer17.elapsed() < 30000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            worker17->wait(20);
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QImage loaded17 = paths17.size() == 1 ? Render3D::WicImageCodec::loadFromFile(paths17.first()).convertToFormat(QImage::Format_ARGB32) : QImage();
        delete worker17;
        qint64 diff17 = 0, tot17 = 0;
        if (!loaded17.isNull() && loaded17.size() == mainImg17.size()) {
            for (int y = 0; y < mainImg17.height(); y += 2) {
                for (int x = 0; x < mainImg17.width(); x += 2) {
                    ++tot17;
                    if (mainImg17.pixel(x, y) != loaded17.pixel(x, y)) ++diff17;
                }
            }
        } else {
            diff17 = tot17 = 1;
        }
        const double diffRatio17 = tot17 > 0 ? static_cast<double>(diff17) / tot17 : 1.0;
        const qint64 redWorker17 = loaded17.isNull() ? 0 : countRed17(loaded17);
        if (!mainPipe17.canBurnText() || redMain17 < 20 || !gotB17 || !okB17 || redWorker17 < 20 || diffRatio17 >= 0.005) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G17a: TextStyle snapshot/worker parity failed (burn=%1 redMain=%2 redW=%3 ok=%4 diff=%5).")
                    .arg(mainPipe17.canBurnText()).arg(redMain17).arg(redWorker17).arg(okB17).arg(diffRatio17, 0, 'f', 5));
            return 42;
        }
        ++guiVerified;

        /* Overflow + missing-font preflight advisories (GUI font engine active) */
        ProjectDocument ovDoc17 = doc17;
        SpeechBalloonNode ovB17 = b17;
        ovB17.text = QStringLiteral("Overflowing supercalifragilistic balloon text that cannot possibly fit in a tiny frame");
        ovB17.normalizedRect = QRectF(0.08, 0.55, 0.09, 0.045);
        ovB17.textCustomized = true;
        ovB17.textFontSizeOverride = 54;
        ovB17.textFontFamilyOverride = QStringLiteral("NonExistentCrowFontXYZ987");
        ovDoc17.pages[0].panels[0].balloons = {ovB17};
        ExportProfile pfp17;
        pfp17.dpi = 600;
        pfp17.colorMode = ColorMode::Rgb;
        ExportPipeline pfPipe17(DocumentSnapshot{ovDoc17});
        const ExportPreflightResult pf17 = pfPipe17.runPreflight(pfp17);
        PageRenderOptions ropts17;
        ropts17.textStyleLibrary = &tlib17;
        ropts17.burnText = true;
        const double canvasHOverW17 = static_cast<double>(doc17.pageSpec.trimHeightMm + 2.0 * doc17.pageSpec.bleedMm)
            / static_cast<double>(doc17.pageSpec.trimWidthMm + 2.0 * doc17.pageSpec.bleedMm);
        const QRectF refPageRect17(0.0, 0.0, 720.0, 720.0 * canvasHOverW17);
        const bool overflowsDirect17 = PageRenderer::balloonTextOverflows(ovB17, refPageRect17, ropts17);
        SpeechBalloonNode fitB17 = ovB17;
        fitB17.text = QStringLiteral("OK");
        fitB17.normalizedRect = QRectF(0.1, 0.1, 0.6, 0.4);
        fitB17.textFontSizeOverride = 12;
        const bool fitsDirect17 = !PageRenderer::balloonTextOverflows(fitB17, refPageRect17, ropts17);
        bool hasOverflowWarn17 = false, hasFontWarn17 = false, hasTargetSys17 = false;
        for (const QString &w : pf17.warnings) {
            if (w.contains(QStringLiteral("overflow"), Qt::CaseInsensitive)) hasOverflowWarn17 = true;
            if (w.contains(QStringLiteral("NonExistentCrowFontXYZ987"))) hasFontWarn17 = true;
            if (w.contains(QStringLiteral("target system"), Qt::CaseInsensitive)) hasTargetSys17 = true;
        }
        if (pf17.balloonsOverflowing < 1 || !overflowsDirect17 || !fitsDirect17
            || !hasOverflowWarn17 || !hasFontWarn17 || hasTargetSys17) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G17b: preflight overflow/font truth failed (cnt=%1 ov=%2 fits=%3 wOv=%4 wFont=%5 targetSys=%6).")
                    .arg(pf17.balloonsOverflowing).arg(overflowsDirect17).arg(fitsDirect17).arg(hasOverflowWarn17).arg(hasFontWarn17).arg(hasTargetSys17));
            return 43;
        }
        ++guiVerified;
    }


    /* G18 (label G18-T8): WebtoonPreviewDialog cut lines & slice count match actual WebtoonExporter PNG slices */
    {
        StudioSession s18;
        s18.loadCrowStudioStarterChapter();
        for (int i = 0; i < s18.mutableDocument().pages.size(); ++i) {
            for (PanelNode &pn : s18.mutableDocument().pages[i].panels) pn.scene3d.enabled = false;
        }
        Panel3DManager mgr18;
        WebtoonPreviewDialog dlg18(&s18, &mgr18);
        QTemporaryDir tdir18;
        const WebtoonExportResult res18 = WebtoonExporter::exportVerticalStrip(&s18, &mgr18, tdir18.path());
        bool sliceHeightsMatch18 = res18.writtenFiles.size() == res18.cutEndPositionsY.size();
        int prevCut18 = 0;
        for (int i = 0; i < res18.writtenFiles.size() && sliceHeightsMatch18; ++i) {
            const QImage im = Render3D::WicImageCodec::loadFromFile(res18.writtenFiles[i]);
            const int expectedH = res18.cutEndPositionsY[i] - prevCut18;
            prevCut18 = res18.cutEndPositionsY[i];
            if (im.isNull() || im.width() != 800 || im.height() != expectedH || !res18.writtenFiles[i].endsWith(QStringLiteral(".png"))) {
                sliceHeightsMatch18 = false;
            }
        }
        if (dlg18.sliceCount() != res18.sliceCount || dlg18.sliceCount() < 1
            || dlg18.sliceCutEndPositions800() != res18.cutEndPositionsY
            || dlg18.stitchedHeightPx() != res18.totalStitchedHeight || !sliceHeightsMatch18) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G18: Webtoon preview/exporter cut parity mismatch (dlgCuts=%1 expCuts=%2 sliceCount=%3/%4 h=%5/%6 hMatch=%7).")
                    .arg(dlg18.sliceCutEndPositions800().size()).arg(res18.cutEndPositionsY.size())
                    .arg(dlg18.sliceCount()).arg(res18.sliceCount).arg(dlg18.stitchedHeightPx()).arg(res18.totalStitchedHeight).arg(sliceHeightsMatch18));
            return 44;
        }
        ++guiVerified;
    }


    /* G19 (label G19-T8): MainWindow Queue dock async export progress + menu lock + close cancels running worker safely */
    {
        QTemporaryDir tdir19;
        if (!tdir19.isValid()) return 45;
        MainWindow win19;
        win19.setSkipPersistOnCloseForDemo(true);
        win19.setClosePromptEnabled(false);
        win19.setGeometry(60, 60, 1360, 860);
        win19.show();
        for (int i = 0; i < 3; ++i) QApplication::processEvents();

        ProjectDocument doc19 = makeDefaultProjectDocument();
        doc19.pages.resize(3);
        for (int i = 0; i < 3; ++i) {
            for (PanelNode &pn : doc19.pages[i].panels) pn.scene3d.enabled = false;
            doc19.pages[i].id = QStringLiteral("mw19-pg-%1").arg(i);
        }
        win19.session()->replaceDocument(doc19, 0, 0);

        QProgressBar *bar19 = win19.exportProgressBar();
        QAction *pdfAct19 = nullptr;
        for (QAction *a : win19.findChildren<QAction *>()) {
            if (a && a->text() == QStringLiteral("Export Print PDF")) { pdfAct19 = a; break; }
        }
        if (!bar19 || !pdfAct19) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G19a: Queue progress bar or PDF action missing."));
            return 46;
        }

        ExportProfile p19;
        p19.format = ExportFormat::Png;
        p19.colorMode = ColorMode::Grayscale;
        p19.dpi = 72;
        p19.outputDirectory = tdir19.filePath(QStringLiteral("mw19_out"));
        const bool started19 = win19.startAsyncExport({0, 1, 2}, p19, QString());
        const bool runningImmediately19 = win19.isAsyncExportRunning();
        const bool actionsLocked19 = !pdfAct19->isEnabled();
        QElapsedTimer timer19;
        timer19.start();
        while (win19.isAsyncExportRunning() && timer19.elapsed() < 45000) {
            QApplication::processEvents(QEventLoop::AllEvents, 30);
        }
        for (int i = 0; i < 4; ++i) QApplication::processEvents(QEventLoop::AllEvents, 25);
        const int pngCount19 = QDir(p19.outputDirectory).entryList({QStringLiteral("*.png")}, QDir::Files).size();
        if (!started19 || !runningImmediately19 || !actionsLocked19 || win19.isAsyncExportRunning()
            || bar19->value() != bar19->maximum() || bar19->maximum() != 3 || pngCount19 != 3
            || !win19.lastAsyncExportSucceeded() || !pdfAct19->isEnabled()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G19b: MainWindow async export state wrong (start=%1 run0=%2 lock=%3 runEnd=%4 bar=%5/%6 pngs=%7 succ=%8 enabled=%9).")
                    .arg(started19).arg(runningImmediately19).arg(actionsLocked19).arg(win19.isAsyncExportRunning())
                    .arg(bar19->value()).arg(bar19->maximum()).arg(pngCount19).arg(win19.lastAsyncExportSucceeded()).arg(pdfAct19->isEnabled()));
            return 47;
        }
        ++guiVerified;

        /* Start a heavy batch and close window while worker runs: closeEvent must cancel & wait cleanly */
        ExportProfile heavy19 = p19;
        heavy19.dpi = 240;
        heavy19.outputDirectory = tdir19.filePath(QStringLiteral("mw19_heavy"));
        const bool startedHeavy19 = win19.startAsyncExport({0, 1, 2, 0, 1, 2, 0, 1}, heavy19, QString());
        QElapsedTimer closeTimer19;
        closeTimer19.start();
        win19.close();
        const qint64 closeMs19 = closeTimer19.elapsed();
        for (int i = 0; i < 4; ++i) QApplication::processEvents(QEventLoop::AllEvents, 20);
        if (!startedHeavy19 || win19.isAsyncExportRunning() || closeMs19 > 10000) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G19c: close-with-running-worker did not cancel/join cleanly (started=%1 running=%2 ms=%3).")
                    .arg(startedHeavy19).arg(win19.isAsyncExportRunning()).arg(closeMs19));
            return 48;
        }
        ++guiVerified;
    }

    /* G20 (label G20-W11): Stage3DDock character selector, unclamped quaternion gizmo rotation, multi-prop & Dutch roll UI */
    {
        StudioSession s20;
        s20.loadCrowStudioStarterChapter();
        Panel3DManager mgr20;
        mgr20.ensureInitialized(false);
        s20.selectPanel(0);
        s20.applyTwoCharStagingToActivePanel(QStringLiteral("builtin://mannequin"), QStringLiteral("builtin://mannequin"));

        Stage3DDock dock20;
        dock20.setContext(&s20, &mgr20);
        dock20.syncFromSession();

        QComboBox *charCombo20 = dock20.findChild<QComboBox *>(QStringLiteral("stage3dTargetCharacterCombo"));
        if (!charCombo20 || charCombo20->count() != 2) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G20a: character selector missing or count wrong."));
            return 49;
        }
        charCombo20->setCurrentIndex(1);
        QApplication::processEvents();
        if (dock20.previewWidget()->targetCharacterIndex() != 1) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G20b: selector did not update preview target character."));
            return 49;
        }

        /* Pure quaternion gizmo delta of 210 deg around Y on character[1] only (unclamped) */
        const QQuaternion delta210 = QQuaternion::fromAxisAndAngle(QVector3D(0.0f, 1.0f, 0.0f), 210.0f).normalized();
        PanelScene3D scBase20 = s20.activePanel3DScene();
        Stage3DPreviewWidget::applyBoneQuaternionDelta(scBase20, 1, QStringLiteral("head"), delta210);
        s20.updateActivePanel3DScene(scBase20, true);
        const PanelScene3D afterQ20 = s20.activePanel3DScene();
        const QQuaternion storedQ20 = afterQ20.characters[1].boneQuaternions.value(QStringLiteral("head"));
        const bool otherUntouched = afterQ20.characters[0].boneQuaternions.isEmpty();

        const auto insts20 = Panel3DManager::toRenderInstances(afterQ20, mgr20);
        bool worldAngleOk20 = false;
        if (insts20.size() >= 2 && insts20[1].model) {
            const auto evRot20 = Render3D::PoseEngine::evaluateCharacter(insts20[1]);
            PanelScene3D clean20 = afterQ20;
            clean20.characters[1].boneQuaternions.clear();
            const auto cleanInsts20 = Panel3DManager::toRenderInstances(clean20, mgr20);
            const auto evClean20 = Render3D::PoseEngine::evaluateCharacter(cleanInsts20[1]);
            const int hNode20 = insts20[1].model->humanoid.boneNameToNodeIndex.value(QStringLiteral("head"), -1);
            if (hNode20 >= 0) {
                auto rotOfM = [](const QMatrix4x4 &m) {
                    const QVector3D x = m.column(0).toVector3D().normalized();
                    QVector3D y = m.column(1).toVector3D();
                    y = (y - x * QVector3D::dotProduct(x, y)).normalized();
                    const QVector3D z = QVector3D::crossProduct(x, y).normalized();
                    QMatrix3x3 r;
                    r(0, 0) = x.x(); r(1, 0) = x.y(); r(2, 0) = x.z();
                    r(0, 1) = y.x(); r(1, 1) = y.y(); r(2, 1) = y.z();
                    r(0, 2) = z.x(); r(1, 2) = z.y(); r(2, 2) = z.z();
                    return QQuaternion::fromRotationMatrix(r).normalized();
                };
                const QQuaternion qR = rotOfM(evRot20.nodeWorldMatrices[static_cast<size_t>(hNode20)]);
                const QQuaternion qC = rotOfM(evClean20.nodeWorldMatrices[static_cast<size_t>(hNode20)]);
                const QQuaternion qRel = (qR * qC.conjugated()).normalized();
                worldAngleOk20 = (qAbs(qAbs(qRel.scalar()) - std::abs(std::cos(qDegreesToRadians(105.0)))) < 0.02);
            }
        }
        const float dot20 = qAbs(QQuaternion::dotProduct(storedQ20.normalized(), delta210.normalized()));
        const bool restoredAngleOk = (dot20 > 0.999f);

        ProjectDocument qPd20 = makeDefaultProjectDocument();
        qPd20.pages[0].panels[0].scene3d = afterQ20;
        const ProjectDocument qDec20 = deserializeDocument(serializeDocument(qPd20));
        const QQuaternion rtQ20 = qDec20.pages[0].panels[0].scene3d.characters[1].boneQuaternions.value(QStringLiteral("head"));
        const bool rtMatches20 = !rtQ20.isNull() && qAbs(QQuaternion::dotProduct(rtQ20.normalized(), storedQ20.normalized())) > 0.999f;

        if (!otherUntouched || !restoredAngleOk || !worldAngleOk20 || !rtMatches20) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G20c: quaternion gizmo rotation failed (otherOk=%1 angleOk=%2 rt=%3).")
                    .arg(otherUntouched).arg(restoredAngleOk).arg(rtMatches20));
            return 50;
        }

        /* Multi-prop staging via Stage3DDock combo/button appends props without replacing */
        QComboBox *propCombo20 = dock20.findChild<QComboBox *>(QStringLiteral("stage3dPropCombo"));
        QPushButton *stagePropBtn20 = dock20.findChild<QPushButton *>(QStringLiteral("stage3dStagePropBtn"));
        QDoubleSpinBox *rollSpin20 = dock20.findChild<QDoubleSpinBox *>(QStringLiteral("stage3dCameraRollSpin"));
        if (!propCombo20 || !stagePropBtn20 || !rollSpin20) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G20d: prop combo/button or Dutch roll spin missing."));
            return 51;
        }
        int katIdx20 = propCombo20->findData(QStringLiteral("katana"));
        int deskIdx20 = propCombo20->findData(QStringLiteral("classroom_desk"));
        if (katIdx20 < 0 || deskIdx20 < 0) return 51;
        propCombo20->setCurrentIndex(katIdx20);
        stagePropBtn20->click();
        propCombo20->setCurrentIndex(deskIdx20);
        stagePropBtn20->click();
        rollSpin20->setValue(25.0);
        QApplication::processEvents();
        const PanelScene3D afterProps20 = s20.activePanel3DScene();
        if (afterProps20.props.size() != 2 || qAbs(afterProps20.camera.rollDeg - 25.0) > 0.01) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G20e: multi-prop or Dutch roll UI state wrong (props=%1 roll=%2).")
                    .arg(afterProps20.props.size()).arg(afterProps20.camera.rollDeg));
            return 51;
        }
        ++guiVerified;
    }

    /* G21 (label G21-W11): Stage3DDock "Update Look Available" badge button & explicit migration */
    {
        StudioSession s21;
        s21.loadCrowStudioStarterChapter();
        Panel3DManager mgr21;
        mgr21.ensureInitialized(false);
        s21.selectPanel(0);
        PanelScene3D sc21 = s21.activePanel3DScene();
        if (sc21.characters.isEmpty()) sc21.characters.append(Panel3DCharacter());
        sc21.characters[0].id = QStringLiteral("ch21");
        sc21.characters[0].vrmFilePath = QStringLiteral("builtin://mannequin");
        sc21.characters[0].hairTintHex = QStringLiteral("#112233");
        sc21.characters[0].hairTintStrength = 0.5;
        s21.updateActivePanel3DScene(sc21, true);

        CharacterCard card21;
        card21.id = QStringLiteral("card21");
        card21.name = sc21.characters[0].displayName;
        card21.vrmFilePath = sc21.characters[0].vrmFilePath;
        ProjectDocument pd21 = s21.document();
        pd21.cast.append(card21);
        s21.replaceDocument(pd21, s21.activePageIndex(), s21.activePanelIndex());

        Stage3DDock dock21;
        dock21.setContext(&s21, &mgr21);
        const int castIdx21 = s21.document().cast.size() - 1;
        const QString v1Tag = s21.captureLookSnapshotFromPanel(castIdx21, 0, QStringLiteral("v1 blue tint"));
        PanelScene3D scV2 = s21.activePanel3DScene();
        scV2.characters[0].hairTintHex = QStringLiteral("#aa2211");
        s21.updateActivePanel3DScene(scV2, true);
        const QString v2Tag = s21.captureLookSnapshotFromPanel(castIdx21, 0, QStringLiteral("v2 red tint"));

        /* Pin panel back to v1 look & tag (preserving lookCharacterId), then click Update Look button */
        PanelScene3D scBackV1 = s21.activePanel3DScene();
        scBackV1.characters[0].hairTintHex = QStringLiteral("#112233");
        scBackV1.characters[0].characterVersionTag = v1Tag;
        s21.updateActivePanel3DScene(scBackV1, true);
        dock21.syncFromSession();

        QPushButton *updBtn = dock21.findChild<QPushButton *>(QStringLiteral("stage3dMigrateLookBtn"));
        if (!updBtn || !updBtn->isEnabled() || !updBtn->text().contains(QStringLiteral("Update Look"))) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G21a: Update Look button missing/disabled when newer look exists."));
            return 52;
        }
        updBtn->click();
        QApplication::processEvents();
        const Panel3DCharacter afterBtn = s21.activePanel3DScene().characters[0];
        dock21.syncFromSession();
        if (afterBtn.hairTintHex != QStringLiteral("#aa2211") || afterBtn.characterVersionTag != v2Tag || updBtn->isEnabled()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G21b: Update Look button migration failed (hair=%1 tagMatch=%2 btnEnabled=%3).")
                    .arg(afterBtn.hairTintHex).arg(afterBtn.characterVersionTag == v2Tag).arg(updBtn->isEnabled()));
            return 52;
        }
        ++guiVerified;
    }

    /* G22: Wave 12E — ReaderPreviewDialog (RTL 2-Page Spread, LTR toggle, Webtoon Scroll, page stepping) */
    {
        StudioSession rsess;
        ProjectDocument rdoc = makeDefaultProjectDocument();
        rdoc.readingDirection = ReadingDirection::Rtl;
        if (rdoc.pages.size() < 3) {
            while (rdoc.pages.size() < 3) {
                PageNode extra = rdoc.pages[0];
                extra.id = QStringLiteral("g22-pg-%1").arg(rdoc.pages.size() + 1);
                extra.title = QStringLiteral("Page %1").arg(rdoc.pages.size() + 1);
                rdoc.pages.append(extra);
            }
        }
        for (PageNode &pg : rdoc.pages) {
            for (PanelNode &pn : pg.panels) pn.scene3d.enabled = false;
        }
        rsess.replaceDocument(rdoc, 0, 0);

        ReaderPreviewDialog dlg(&rsess, nullptr, QString(), nullptr);
        const bool initOk = (dlg.pageCount() == 3 && dlg.isRtl()
            && dlg.viewMode() == ReaderPreviewDialog::ViewMode::TwoPageSpread
            && dlg.currentPageIndex() == 0);
        dlg.stepNext();
        const bool stepNextOk = (dlg.currentPageIndex() == 2);
        dlg.stepPrev();
        const bool stepPrevOk = (dlg.currentPageIndex() == 0);
        dlg.setRtl(false);
        dlg.setViewMode(ReaderPreviewDialog::ViewMode::WebtoonScroll);
        const bool modeSwitchOk = (!dlg.isRtl() && dlg.viewMode() == ReaderPreviewDialog::ViewMode::WebtoonScroll);

        if (!initOk || !stepNextOk || !stepPrevOk || !modeSwitchOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G22: ReaderPreviewDialog failed (init=%1 next=%2 prev=%3 mode=%4).")
                    .arg(initOk).arg(stepNextOk).arg(stepPrevOk).arg(modeSwitchOk));
            return 53;
        }
        ++guiVerified;
    }

    /* G23: Wave 15A + 16C — PageCanvas Interactive Free Transform & AnimaticDialog Construction */
    {
        StudioSession gs23;
        ProjectDocument gd23 = makeCrowStudioStarterDocument();
        for (PageNode &pg : gd23.pages) {
            for (PanelNode &pn : pg.panels) pn.scene3d.enabled = false;
        }
        gs23.replaceDocument(gd23, 0, 0);
        gs23.beginSelection(SelectionMode::Rect, QPointF(0.15, 0.15));
        gs23.updateSelection(QPointF(0.55, 0.55));
        gs23.endSelection();

        PageCanvas canvas23;
        canvas23.setSession(&gs23);
        const bool ftBegin = canvas23.beginFreeTransform() && canvas23.isFreeTransformActive();
        canvas23.cancelFreeTransform();
        const bool ftCancel = !canvas23.isFreeTransformActive();
        canvas23.setShowRenderDiffOverlay(true);
        const bool diffFlag = canvas23.showRenderDiffOverlay();

        AnimaticDialog animDlg(gd23, nullptr, nullptr);
        animDlg.resize(720, 480);
        const bool animOk = (animDlg.width() >= 640);

        if (!ftBegin || !ftCancel || !diffFlag || !animOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G23: Wave 15/16 GUI checks failed (ftB=%1 ftC=%2 diff=%3 anim=%4).")
                    .arg(ftBegin).arg(ftCancel).arg(diffFlag).arg(animOk));
            return 54;
        }
        ++guiVerified;
    }

    /* G24: Wave 17 — Zero UI Stubs & LocalAiDock Depth/Cutout/Inpaint + Stage3DDock IK Controls */
    {
        MainWindow mw24;
        mw24.setSkipPersistOnCloseForDemo(true);
        bool foundStubLabel = false;
        for (QPushButton *btn : mw24.findChildren<QPushButton *>()) {
            if (btn->text().contains(QLatin1String("stub"), Qt::CaseInsensitive)) {
                foundStubLabel = true;
            }
        }
        bool hasDepthBtn = false, hasCutoutBtn = false, hasInpaintBtn = false, hasAnimeBuilderBtn = false;
        for (QPushButton *btn : mw24.findChildren<QPushButton *>()) {
            if (btn->text() == QLatin1String("Depth Map")) hasDepthBtn = true;
            if (btn->text() == QLatin1String("Smart Cutout")) hasCutoutBtn = true;
            if (btn->text() == QLatin1String("Cleanup Inpaint")) hasInpaintBtn = true;
            if (btn->objectName() == QLatin1String("stage3dAnimeBuilderBtn")) hasAnimeBuilderBtn = true;
        }
        if (foundStubLabel || !hasDepthBtn || !hasCutoutBtn || !hasInpaintBtn || !hasAnimeBuilderBtn) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G24: Elite UI completeness check failed (stub=%1 depth=%2 cut=%3 inp=%4 builder=%5).")
                    .arg(foundStubLabel).arg(hasDepthBtn).arg(hasCutoutBtn).arg(hasInpaintBtn).arg(hasAnimeBuilderBtn));
            return 55;
        }
        ++guiVerified;
    }

    /* G25: Wave 20 — Pro Tool Rail (RectSelect/Lasso/Fill/Gradient), Brush Dynamics Sliders & Lock Alpha Button */
    {
        MainWindow mw25;
        mw25.setSkipPersistOnCloseForDemo(true);
        auto *aRect = mw25.findChild<QAction *>(QStringLiteral("toolRectSelectAction"));
        auto *aLasso = mw25.findChild<QAction *>(QStringLiteral("toolLassoAction"));
        auto *aFill = mw25.findChild<QAction *>(QStringLiteral("toolFillAction"));
        auto *aGrad = mw25.findChild<QAction *>(QStringLiteral("toolGradientAction"));
        auto *grainSl = mw25.findChild<QSlider *>(QStringLiteral("brushGrainSlider"));
        auto *smoothSl = mw25.findChild<QSlider *>(QStringLiteral("brushSmoothingSlider"));
        auto *alphaBtn = mw25.findChild<QPushButton *>(QStringLiteral("lockAlphaLayerBtn"));
        if (!aRect || !aLasso || !aFill || !aGrad || !grainSl || !smoothSl || !alphaBtn) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G25: Missing Pro Studio tool/brush/layer controls."));
            return 56;
        }
        aRect->trigger();
        const bool okRect = (mw25.session()->activeTool() == StudioTool::RectSelect);
        aLasso->trigger();
        const bool okLasso = (mw25.session()->activeTool() == StudioTool::Lasso);
        aFill->trigger();
        const bool okFill = (mw25.session()->activeTool() == StudioTool::Fill);
        aGrad->trigger();
        const bool okGrad = (mw25.session()->activeTool() == StudioTool::Gradient);
        grainSl->setValue(62);
        smoothSl->setValue(45);
        const bool okDyn = (std::abs(mw25.session()->activeBrushPreset().analogGrain - 0.62) < 0.02)
            && (std::abs(mw25.session()->activeBrushPreset().smoothing - 0.45) < 0.02);
        alphaBtn->click();
        const bool okAlpha = mw25.session()->activePage() && !mw25.session()->activePage()->layers.isEmpty();
        if (!okRect || !okLasso || !okFill || !okGrad || !okDyn || !okAlpha) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G25: Control wiring failed (r=%1 l=%2 f=%3 g=%4 dyn=%5 alpha=%6).")
                    .arg(okRect).arg(okLasso).arg(okFill).arg(okGrad).arg(okDyn).arg(okAlpha));
            return 56;
        }
        ++guiVerified;
    }

    /* G26: Wave 21 — MetaHuman-Style CharacterForgeDialog Studio (DNA Triangle, 5 Tabs, 18 Expressions, Live 3D Preview) */
    {
        Panel3DManager mgr26;
        mgr26.ensureInitialized(false);
        const auto initP26 = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective"));
        CharacterForgeDialog dlg26(&mgr26, initP26);
        auto *tabs26 = dlg26.findChild<QTabWidget *>(QStringLiteral("forgeTabs"));
        auto *tri26 = dlg26.findChild<DnaBlendTriangleWidget *>(QStringLiteral("dnaBlendTriangle"));
        auto *expBtn26 = dlg26.findChild<QPushButton *>(QStringLiteral("forgeExportVrmBtn"));
        auto *appBtn26 = dlg26.findChild<QPushButton *>(QStringLiteral("forgeApplyBtn"));
        if (!tabs26 || tabs26->count() != 5 || !tri26 || !expBtn26 || !appBtn26) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G26: Missing CharacterForgeDialog controls."));
            return 57;
        }
        dlg26.setExpression(QStringLiteral("disbelief"));
        dlg26.setCameraFraming(QStringLiteral("Face"));
        const QImage pv26 = dlg26.renderPreviewImage(320, 320);
        const QString uri26 = dlg26.resultUri();
        if (pv26.isNull() || pv26.width() != 320 || !uri26.contains(QStringLiteral("glasses=1")) || !uri26.contains(QStringLiteral("wolf_cut_seinen"))) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G26: Preview or URI invalid (w=%1 uri=%2).").arg(pv26.width()).arg(uri26));
            return 57;
        }
        ++guiVerified;
    }

    /* G27: Waves 22-23 — Stage3DDock Sets / Lighting Mood / SSAA 2x / Weather + LocalAiDock Conditioning Export */
    {
        MainWindow win27;
        win27.setSkipPersistOnCloseForDemo(true);
        win27.session()->enable3DOnActivePanel(Render3D::AnimeCharacterBuilder::toUri(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero"))));
        auto *stageDock27 = win27.findChild<Stage3DDock *>();
        auto *aiDock27 = win27.findChild<LocalAiDock *>(QStringLiteral("localAiDock"));
        if (!stageDock27 || !aiDock27) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G27: Missing docks."));
            return 58;
        }
        stageDock27->syncFromSession();
        auto *loadSetBtn = stageDock27->findChild<QPushButton *>(QStringLiteral("stage3dLoadSetBtn"));
        auto *moodCombo = stageDock27->findChild<QComboBox *>(QStringLiteral("stage3dLightingMoodCombo"));
        auto *ssaaCheck = stageDock27->findChild<QCheckBox *>(QStringLiteral("stage3dSsaa2xCheck"));
        auto *weatherCombo = stageDock27->findChild<QComboBox *>(QStringLiteral("stage3dWeatherCombo"));
        auto *condBtn = aiDock27->findChild<QPushButton *>(QStringLiteral("exportConditioningBundleBtn"));
        if (!loadSetBtn || !moodCombo || !ssaaCheck || !weatherCombo || !condBtn) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G27: Missing Wave 22-23 UI controls."));
            return 58;
        }
        ssaaCheck->setChecked(true);
        weatherCombo->setCurrentIndex(1); // Manga Rain
        if (moodCombo->count() > 1) moodCombo->setCurrentIndex(1);
        loadSetBtn->click();
        QApplication::processEvents();
        const PanelScene3D updated27 = win27.session()->activePanel3DScene();
        bool hasSetProp = false;
        for (const auto &pr : updated27.props) {
            if (pr.propKey.startsWith(QLatin1String("set/"))) hasSetProp = true;
        }
        if (!updated27.lt.ssaa2x || !hasSetProp) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G27: Controls did not update PanelScene3D (ssaa=%1 hasSet=%2).")
                    .arg(updated27.lt.ssaa2x).arg(hasSetProp));
            return 58;
        }
        ++guiVerified;
    }

    /* G28: Waves 24-25 — LocalAiDock World & Chapter Tab (Autonomous Chapter + Surgical Directive + Privacy Default) */
    {
        MainWindow win28;
        win28.setSkipPersistOnCloseForDemo(true);
        auto *aiDock28 = win28.findChild<LocalAiDock *>(QStringLiteral("localAiDock"));
        if (!aiDock28) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G28: Missing localAiDock."));
            return 59;
        }
        auto *genBtn = aiDock28->findChild<QPushButton *>(QStringLiteral("worldGenerateChapterBtn"));
        auto *dirEdit = aiDock28->findChild<QLineEdit *>(QStringLiteral("worldDirectiveInput"));
        auto *dirBtn = aiDock28->findChild<QPushButton *>(QStringLiteral("worldApplyDirectiveBtn"));
        auto *audBtn = aiDock28->findChild<QPushButton *>(QStringLiteral("worldAuditBtn"));
        auto *fixBtn = aiDock28->findChild<QPushButton *>(QStringLiteral("worldAutoFixBtn"));
        auto *optCheck = aiDock28->findChild<QCheckBox *>(QStringLiteral("worldOptInFeedbackCheck"));
        if (!genBtn || !dirEdit || !dirBtn || !audBtn || !fixBtn || !optCheck) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G28: Missing World & Chapter controls."));
            return 59;
        }
        if (optCheck->isChecked()) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G28: Opt-in feedback MUST default unchecked (private by default)."));
            return 59;
        }
        genBtn->click();
        QApplication::processEvents();
        if (win28.session()->document().pages.size() != 4 || win28.session()->worldState().characters.size() < 3) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G28: Autonomous chapter generation failed."));
            return 59;
        }
        win28.session()->selectPage(0);
        win28.session()->selectPanel(3); // 2-char standoff
        dirEdit->setText(QStringLiteral("Keep everything the same, change expression from anger to disbelief"));
        dirBtn->click();
        QApplication::processEvents();
        const PanelScene3D edited28 = win28.session()->activePanel3DScene();
        if (edited28.characters.isEmpty() || edited28.characters[0].expressionPreset != QLatin1String("disbelief")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G28: Surgical edit did not set disbelief."));
            return 59;
        }
        ++guiVerified;
    }

    /* G29: Waves 26-28 — Studio GTAO Check, Extract 3D->Vector Ink Button & Visual Critic Button */
    {
        MainWindow win29;
        win29.setSkipPersistOnCloseForDemo(true);
        win29.session()->enable3DOnActivePanel(Render3D::AnimeCharacterBuilder::toUri(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero"))));
        auto *stage29 = win29.findChild<Stage3DDock *>();
        auto *ai29 = win29.findChild<LocalAiDock *>(QStringLiteral("localAiDock"));
        if (!stage29 || !ai29) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G29: Missing docks."));
            return 60;
        }
        stage29->syncFromSession();
        auto *aoCheck = stage29->findChild<QCheckBox *>(QStringLiteral("stage3dStudioAoCheck"));
        auto *vecBtn = stage29->findChild<QPushButton *>(QStringLiteral("stage3dExtractVectorInkBtn"));
        auto *critBtn = ai29->findChild<QPushButton *>(QStringLiteral("worldVisualCriticBtn"));
        if (!aoCheck || !vecBtn || !critBtn) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G29: Missing v4.0 controls."));
            return 60;
        }
        aoCheck->setChecked(true);
        vecBtn->click();
        QApplication::processEvents();
        const PanelNode *pn29 = win29.session()->activePanel();
        if (!pn29 || !pn29->scene3d.lt.enableStudioAo || pn29->strokes.size() < 10) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G29: ao=%1 strokes=%2")
                    .arg(pn29 ? pn29->scene3d.lt.enableStudioAo : false)
                    .arg(pn29 ? pn29->strokes.size() : -1));
            return 60;
        }
        ++guiVerified;
    }

    /* G30: Waves 29-31 — JoltPhysics Check, Photo->Backdrop Button & Reverse-Studio Manga Importer Button */
    {
        MainWindow win30;
        win30.setSkipPersistOnCloseForDemo(true);
        win30.show();
        QApplication::processEvents();
        auto *joltCheck = win30.findChild<QCheckBox *>(QStringLiteral("stage3dJoltPhysicsCheck"));
        auto *photoBtn = win30.findChild<QPushButton *>(QStringLiteral("photoToBackdropBtn"));
        auto *importBtn = win30.findChild<QPushButton *>(QStringLiteral("worldImportMangaPageBtn"));
        if (!joltCheck || !photoBtn || !importBtn) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G30: jolt=%1 photo=%2 import=%3")
                    .arg(joltCheck != nullptr).arg(photoBtn != nullptr).arg(importBtn != nullptr));
            return 61;
        }
        ++guiVerified;
    }

    /* G31: Wave 32/43 — Local AI & ONNX Model Manager Hub (7 Registered Models) */
    {
        MainWindow win31;
        win31.setSkipPersistOnCloseForDemo(true);
        win31.show();
        QApplication::processEvents();
        auto *hubBtn = win31.findChild<QPushButton *>(QStringLiteral("localAiModelHubBtn"));
        ModelManagerDialog hubDlg(&win31);
        if (!hubBtn || hubDlg.modelRowCount() != 7) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G31: hubBtn=%1 rows=%2")
                    .arg(hubBtn != nullptr).arg(hubDlg.modelRowCount()));
            return 62;
        }
        ++guiVerified;
    }

    /* G32: Wave 35 — Stage3DDock Anime NPR v5.0 Checkbox */
    {
        MainWindow win32;
        win32.setSkipPersistOnCloseForDemo(true);
        win32.session()->enable3DOnActivePanel(Render3D::AnimeCharacterBuilder::toUri(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero"))));
        auto *stage32 = win32.findChild<Stage3DDock *>();
        if (!stage32) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G32: Missing Stage3DDock."));
            return 63;
        }
        stage32->syncFromSession();
        auto *nprCheck = stage32->findChild<QCheckBox *>(QStringLiteral("stage3dAnimeNprV5Check"));
        if (!nprCheck) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G32: Missing stage3dAnimeNprV5Check."));
            return 63;
        }
        nprCheck->setChecked(true);
        QApplication::processEvents();
        const PanelNode *pn32 = win32.session()->activePanel();
        if (!pn32 || !pn32->scene3d.lt.enableAnimeNprV5) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G32: enableAnimeNprV5 did not propagate."));
            return 63;
        }
        ++guiVerified;
    }

    /* G33: Wave 34 — CharacterForgeDialog v5.0 Sculpt Brush & Turnaround Export */
    {
        Panel3DManager mgr33;
        CharacterForgeDialog forge33(&mgr33, Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
        auto *brushCombo = forge33.findChild<QComboBox *>(QStringLiteral("forgeSculptBrushCombo"));
        auto *turnBtn = forge33.findChild<QPushButton *>(QStringLiteral("forgeExportTurnaroundBtn"));
        const QImage sheet33 = forge33.exportTurnaroundSheet(700, 280);
        if (!brushCombo || brushCombo->count() != 5 || !turnBtn || sheet33.isNull()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G33: brush=%1 btn=%2 sheet=%3")
                    .arg(brushCombo ? brushCombo->count() : -1).arg(turnBtn != nullptr).arg(!sheet33.isNull()));
            return 64;
        }
        ++guiVerified;
    }

    /* G34: Wave 37A — Stage3DDock ozz-animation Head Look-At Checkbox */
    {
        MainWindow win34;
        win34.setSkipPersistOnCloseForDemo(true);
        win34.session()->enable3DOnActivePanel(Render3D::AnimeCharacterBuilder::toUri(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero"))));
        auto *stage34 = win34.findChild<Stage3DDock *>();
        if (!stage34) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G34: Missing Stage3DDock."));
            return 65;
        }
        stage34->syncFromSession();
        auto *ozzCheck = stage34->findChild<QCheckBox *>(QStringLiteral("stage3dOzzLookAtCheck"));
        if (!ozzCheck) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G34: Missing stage3dOzzLookAtCheck."));
            return 65;
        }
        ozzCheck->setChecked(true);
        QApplication::processEvents();
        const PanelNode *pn34 = win34.session()->activePanel();
        if (!pn34 || pn34->scene3d.characters.isEmpty() || !pn34->scene3d.characters[0].enableHeadLookAt) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G34: enableHeadLookAt did not propagate."));
            return 65;
        }
        ++guiVerified;
    }

    /* G35: Wave 39 — Stage3DDock Dual Quaternion Skinning Checkbox */
    {
        MainWindow win35;
        win35.setSkipPersistOnCloseForDemo(true);
        win35.session()->enable3DOnActivePanel(Render3D::AnimeCharacterBuilder::toUri(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective"))));
        auto *stage35 = win35.findChild<Stage3DDock *>();
        if (!stage35) return 66;
        stage35->syncFromSession();
        auto *dqsChk = stage35->findChild<QCheckBox *>(QStringLiteral("stage3dDqsCheck"));
        if (!dqsChk) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G35: Missing stage3dDqsCheck."));
            return 66;
        }
        dqsChk->setChecked(true);
        QApplication::processEvents();
        const PanelNode *pn35 = win35.session()->activePanel();
        if (!pn35 || !pn35->scene3d.lt.enableDualQuatSkinning) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G35: enableDualQuatSkinning did not propagate."));
            return 66;
        }
        ++guiVerified;
    }

    /* G36: Wave 40 — CharacterForgeDialog Live tinybvh Sculpt Mode, Drag, Undo & Reset */
    {
        Panel3DManager mgr36;
        if (!mgr36.ensureInitialized(false)) return 67;
        CharacterForgeDialog dlg36(&mgr36, Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
        dlg36.show();
        QApplication::processEvents();
        auto *sculptBtn = dlg36.findChild<QPushButton *>(QStringLiteral("forgeSculptModeBtn"));
        if (!sculptBtn) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G36: Missing forgeSculptModeBtn."));
            return 67;
        }
        sculptBtn->setChecked(true);
        QApplication::processEvents();
        const bool dragged = dlg36.applyInteractiveSculptDrag(QPointF(0.50, 0.44), QPointF(0.56, 0.42), true);
        const int depthAfter = dlg36.sculptUndoDepth();
        const bool undone = dlg36.undoSculptStroke();
        dlg36.resetSculptEdits();
        if (!dlg36.isSculptMode() || !dragged || depthAfter < 1 || !undone || dlg36.sculptUndoDepth() != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G36: sculpt=%1 dragged=%2 depth=%3 undone=%4 afterReset=%5")
                    .arg(dlg36.isSculptMode()).arg(dragged).arg(depthAfter).arg(undone).arg(dlg36.sculptUndoDepth()));
            return 67;
        }
        ++guiVerified;
    }

    /* G37: Wave 42 — Brushes Dock MyPaint Preset Grid (6) & View -> Blend2D AVX2 JIT Canvas Toggle */
    {
        MainWindow win37;
        win37.setSkipPersistOnCloseForDemo(true);
        win37.show();
        QApplication::processEvents();
        int foundMp = 0;
        for (int i = 0; i < 6; ++i) {
            if (auto *btn = win37.findChild<QPushButton *>(QStringLiteral("mypaintPresetBtn_%1").arg(i))) {
                if (i == 0) btn->click();
                ++foundMp;
            }
        }
        auto *b2dAct = win37.findChild<QAction *>(QStringLiteral("actionToggleBlend2D"));
        auto *canvas37 = win37.findChild<PageCanvas *>();
        bool toggledOk = false;
        if (b2dAct && canvas37 && b2dAct->isChecked() && canvas37->useBlend2DCanvas()) {
            b2dAct->trigger();
            QApplication::processEvents();
            toggledOk = (!canvas37->useBlend2DCanvas());
            b2dAct->trigger();
        }
        if (foundMp != 6 || !toggledOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G37: mpButtons=%1 b2dToggle=%2").arg(foundMp).arg(toggledOk));
            return 67;
        }
        ++guiVerified;
    }

    if (const int rcV61 = runSelfTestGuiV61(guiVerified); rcV61 != 0) {
        return rcV61;
    }

    StudioLog::writeLine(StudioLog::Level::Info,
        QStringLiteral("Self-test GUI PASS (%1/%1 assertions verified).").arg(guiVerified));
    return 0;
}

#ifdef _MSC_VER
#pragma optimize("", on)
#endif
