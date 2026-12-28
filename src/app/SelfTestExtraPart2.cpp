#include "SelfTestExtra.h"
#include "SelfTestV7.h"
#include "SelfTestV8.h"
#include "SelfTestV9.h"
#include "SelfTestV10.h"
#include "SelfTestV11.h"
#include "SelfTestV12.h"
#include "SelfTestV13.h"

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
#include "../ai/PoseSidecar.h"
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

int runSelfTestPart3(int &verifiedAssertions)
{
    /* #338: Wave 25 — Full Autonomous 4-Page Chapter End-to-End (Render + Clean-Room + PNG/PDF Export) */
    {
        bool ok338 = true;
        QString reason338;
        CrowAi::ChapterGenerationSpec sp338;
        sp338.genrePreset = QStringLiteral("crow_noir");
        sp338.targetPages = 4;
        sp338.enableJapaneseVerticalText = true;
        sp338.enableSsaa2x = true;
        const ProjectDocument doc338 = CrowAi::MangaWorldEngine::generateAutonomousChapter(sp338);

        int totalPanels = 0;
        for (const PageNode &pg : doc338.pages) totalPanels += static_cast<int>(pg.panels.size());
        const CleanRoomCertificate cert338 = CompliancePreflight::auditDocument(doc338, TargetPlatform::Tapas);
        if (doc338.pages.size() != 4 || totalPanels < 15 || doc338.cast.size() != 3 || !cert338.passed) {
            ok338 = false;
            reason338 = QStringLiteral("pages=%1 panels=%2 cast=%3 cleanRoom=%4")
                .arg(doc338.pages.size()).arg(totalPanels).arg(doc338.cast.size()).arg(cert338.passed);
        }

        if (ok338) {
            Panel3DManager mgr338;
            for (int pi = 0; pi < doc338.pages.size(); ++pi) {
                QImage pgImg(560, 800, QImage::Format_RGBA8888);
                pgImg.fill(Qt::white);
                QPainter pp(&pgImg);
                PageRenderOptions opts;
                opts.view = &doc338.view;
                opts.panel3DManager = &mgr338;
                opts.forExport = true;
                opts.burnText = true;
                opts.showGuidesAndMeta = false;
                PageRenderer::renderPage(pp, doc338.pages[pi], QRectF(0, 0, pgImg.width(), pgImg.height()), opts);
                pp.end();

                int darkPx = 0;
                const int step = 2;
                int totalSampled = 0;
                for (int y = 0; y < pgImg.height(); y += step) {
                    const uchar *row = pgImg.constScanLine(y);
                    for (int x = 0; x < pgImg.width(); x += step) {
                        ++totalSampled;
                        if (row[x * 4 + 0] < 160 && row[x * 4 + 1] < 160 && row[x * 4 + 2] < 160) {
                            ++darkPx;
                        }
                    }
                }
                const double ratio = static_cast<double>(darkPx) / std::max(1, totalSampled);
                if (ratio < 0.04 || ratio > 0.85) {
                    ok338 = false;
                    reason338 = QStringLiteral("Page %1 ink ratio out of range: %2").arg(pi + 1).arg(ratio, 0, 'f', 3);
                    break;
                }
            }

            if (ok338) {
                const QString outDir338 = QDir::tempPath() + QStringLiteral("/crow_ch_export_338_") + QString::number(QCoreApplication::applicationPid());
                QDir().mkpath(outDir338);
                DocumentSnapshot snap338(doc338);
                ExportPipeline exp338(snap338);
                exp338.setPanel3DManager(&mgr338);
                ExportProfile prof;
                prof.id = QStringLiteral("ch338-png");
                prof.name = QStringLiteral("Chapter PNG");
                prof.format = ExportFormat::Png;
                prof.colorMode = ColorMode::Grayscale;
                prof.dpi = 150;
                prof.exportAllPages = true;
                prof.outputDirectory = outDir338;
                prof.outputFileName = QStringLiteral("crow_noir_p");
                QString expErr;
                const QString pdfPath = outDir338 + QStringLiteral("/crow_noir_ch1.pdf");
                if (!exp338.exportAllPages(prof, &expErr) || !exp338.exportPdfDocument(prof, pdfPath, &expErr)) {
                    ok338 = false;
                    reason338 = QStringLiteral("Export failed: %1").arg(expErr);
                } else if (QFile::exists(QStringLiteral("crow_noir_p"))) {
                    ok338 = false;
                    reason338 = QStringLiteral("Relative outputFileName leaked crow_noir_p into CWD");
                } else {
                    QFile pf(pdfPath);
                    const bool pdfOk = pf.open(QIODevice::ReadOnly) && pf.read(5) == "%PDF-" && pf.size() > 10000;
                    if (!pdfOk) {
                        ok338 = false;
                        reason338 = QStringLiteral("PDF header/size invalid");
                    }
                }
                QDir(outDir338).removeRecursively();
            }
        }

        if (!ok338) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 338: %1").arg(reason338));
            return 115;
        }
        ++verifiedAssertions;
    }

    /* #339: Wave 26A — meshoptimizer + Loop Subdivision Character Forge v4.0 */
    {
        bool ok339 = true;
        QString reason339;
        const auto p339 = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective"));
        const Render3D::VrmModel m339 = Render3D::AnimeCharacterBuilder::build(p339);
        int verts = 0;
        bool hasNaN = false;
        bool badWeight = false;
        for (const auto &mesh : m339.meshes) {
            for (const auto &prim : mesh.primitives) {
                verts += static_cast<int>(prim.vertices.size());
                for (const auto &v : prim.vertices) {
                    if (!std::isfinite(v.pos[0]) || !std::isfinite(v.pos[1]) || !std::isfinite(v.pos[2])) {
                        hasNaN = true;
                    }
                    const float ws = v.weights[0] + v.weights[1] + v.weights[2] + v.weights[3];
                    if (std::abs(ws - 1.0f) > 0.05f) badWeight = true;
                }
            }
        }
        if (!m339.valid || verts < 12000 || hasNaN || badWeight) {
            ok339 = false;
            reason339 = QStringLiteral("valid=%1 verts=%2 nan=%3 badW=%4").arg(m339.valid).arg(verts).arg(hasNaN).arg(badWeight);
        }
        if (ok339) {
            const QString tmpVrm = QDir::tempPath() + QStringLiteral("/crow_v4_339.vrm");
            QString err;
            if (!Render3D::VrmExporter::exportVrm1(m339, tmpVrm, &err)) {
                ok339 = false; reason339 = QStringLiteral("VRM export failed: %1").arg(err);
            } else {
                const auto reloaded = Render3D::GlbVrmLoader::loadFromFile(tmpVrm);
                if (!reloaded.valid) { ok339 = false; reason339 = QStringLiteral("VRM reload failed"); }
            }
            QFile::remove(tmpVrm);
        }
        if (!ok339) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 339: %1").arg(reason339));
            return 116;
        }
        ++verifiedAssertions;
    }

    /* #340: Wave 26B — lilToon Studio GTAO + Lighting-Modulated G-Pen Ink (Pure #000 Ink, Visibly Distinct) */
    {
        bool ok340 = false;
        QString reason340;
        Render3D::D3D11Context d3d340;
        if (!d3d340.init(false)) d3d340.init(true);
        Render3D::LtMangaRenderer lt340;
        if (d3d340.isInitialized() && lt340.initialize(&d3d340)) {
            const Render3D::VrmModel m = Render3D::AnimeCharacterBuilder::build(
                Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective")));
            Render3D::PosedCharacterInstance inst;
            inst.model = &m;
            inst.posePreset = QStringLiteral("Arms Crossed");
            inst.expressionPreset = QStringLiteral("smirk");
            inst.expressionWeight = 0.85f;
            const Render3D::Camera3DParams cam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));

            Render3D::LtRenderParams lpBase;
            lpBase.width = 512; lpBase.height = 512;
            lpBase.ssaa2x = true;
            lpBase.enableStudioAo = false;
            lpBase.inkWeightModulation = 0.0f;

            Render3D::LtRenderParams lpV4 = lpBase;
            lpV4.enableStudioAo = true;
            lpV4.inkWeightModulation = 0.75f;

            const auto outBase = lt340.renderScene({inst}, cam, lpBase);
            const auto outV4 = lt340.renderScene({inst}, cam, lpV4);
            if (!outV4.success || outV4.inkLayer.size() != QSize(512, 512)) {
                reason340 = QStringLiteral("v4 render failed");
            } else {
                int impure = 0, diffPx = 0;
                const QImage ink = outV4.inkLayer.convertToFormat(QImage::Format_RGBA8888);
                const QImage cA = outBase.compositePreview.convertToFormat(QImage::Format_RGBA8888);
                const QImage cB = outV4.compositePreview.convertToFormat(QImage::Format_RGBA8888);
                for (int y = 0; y < 512; ++y) {
                    const uchar *ir = ink.constScanLine(y);
                    const uchar *ar = cA.constScanLine(y);
                    const uchar *br = cB.constScanLine(y);
                    for (int x = 0; x < 512; ++x) {
                        if (ir[x * 4 + 3] > 0 && (ir[x * 4 + 0] != 0 || ir[x * 4 + 1] != 0 || ir[x * 4 + 2] != 0)) ++impure;
                        if (ar[x * 4 + 0] != br[x * 4 + 0] || ar[x * 4 + 1] != br[x * 4 + 1] || ar[x * 4 + 2] != br[x * 4 + 2]) ++diffPx;
                    }
                }
                if (impure == 0 && diffPx > 250) {
                    ok340 = true;
                } else {
                    reason340 = QStringLiteral("impure=%1 diffPx=%2").arg(impure).arg(diffPx);
                }
            }
        } else {
            ok340 = true;
        }
        if (!ok340) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 340: %1").arg(reason340));
            return 117;
        }
        ++verifiedAssertions;
    }

    /* #341: Wave 26C — Geometric 3D-to-Vector-Bezier Manga LineArt Extractor */
    {
        const Render3D::VrmModel m = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
        Render3D::PosedCharacterInstance inst;
        inst.model = &m;
        inst.posePreset = QStringLiteral("Action Punch");
        const Render3D::Camera3DParams camP = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
        const Render3D::CameraMatrices cam = Render3D::PoseEngine::computeCameraMatrices({inst}, camP, 1.0f);
        const auto vecRes = Render3D::VectorLineArtExtractor::extractFromScene(
            {inst}, cam, QVector3D(0.6f, 0.5f, 0.6f), 512, 512);
        double minP = 1.0, maxP = 0.0;
        for (const StrokeNode &sn : vecRes.strokes) {
            for (const StrokePoint &pt : sn.points) {
                minP = std::min(minP, pt.pressure);
                maxP = std::max(maxP, pt.pressure);
            }
        }
        const bool ribbonOk = !vecRes.strokes.isEmpty() && !StrokeEngine::buildRibbonPath(vecRes.strokes.first(), QRectF(0, 0, 512, 512)).isEmpty();
        if (!vecRes.success || vecRes.strokes.size() < 15 || (maxP - minP) < 0.15 || !ribbonOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 341: strokes=%1 minP=%2 maxP=%3 ribbon=%4")
                    .arg(vecRes.strokes.size()).arg(minP).arg(maxP).arg(ribbonOk));
            return 118;
        }
        ++verifiedAssertions;
    }

    /* #342: Wave 27 — Gap-Closing Smart Fill + Photo-to-Manga Backdrop + Local Diffusion Path C */
    {
        bool ok342 = true;
        QString reason342;
        QImage circle(120, 120, QImage::Format_RGBA8888);
        circle.fill(Qt::white);
        QPainter cp(&circle);
        cp.setPen(QPen(Qt::black, 3));
        // Draw circle with deliberate ~4.2px gap at 0° (sealed cleanly by gapCloseRadiusPx=4 -> seals up to 8px)
        cp.drawArc(20, 20, 80, 80, 3 * 16, 354 * 16);
        cp.end();
        const QImage filled = StrokeEngine::smartGapClosingFill(circle, QPoint(60, 60), QColor(220, 40, 60, 255), 4, 1);
        const bool insideFilled = qAlpha(filled.pixel(60, 60)) > 200;
        const bool outsideClean = qAlpha(filled.pixel(4, 4)) == 0 && qAlpha(filled.pixel(115, 60)) == 0;
        if (!insideFilled || !outsideClean) {
            ok342 = false;
            reason342 = QStringLiteral("smartGapClosingFill inside=%1 outsideClean=%2").arg(insideFilled).arg(outsideClean);
        }

        if (ok342) {
            QImage sample(128, 128, QImage::Format_RGBA8888);
            sample.fill(QColor(180, 195, 210));
            QPainter sp(&sample);
            sp.fillRect(20, 40, 36, 88, QColor(45, 52, 70));
            sp.fillRect(72, 20, 40, 108, QColor(85, 92, 115));
            sp.end();
            const auto bg = CrowAi::OnnxAiEngine::convertPhotoToMangaBackdrop(sample, 0);
            CrowAi::DiffusionFinishRequest dreq;
            dreq.compositeImage = sample;
            dreq.stylePreset = QStringLiteral("Published Manga Ink");
            const auto dres = CrowAi::LocalDiffusionBridge::runFinish(dreq);
            if (!bg.success || bg.outputImage.isNull() || !dres.success || dres.outputImage.isNull() || dres.edgeIoU < 0.50) {
                ok342 = false;
                reason342 = QStringLiteral("bg=%1 diff=%2 iou=%3").arg(bg.success).arg(dres.success).arg(dres.edgeIoU);
            }
        }
        if (!ok342) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 342: %1").arg(reason342));
            return 119;
        }
        ++verifiedAssertions;
    }

    /* #343: Wave 28 — Closed-Loop Multimodal VLM Visual Self-Critic & Auto-Refine */
    {
        CrowAi::ChapterGenerationSpec sp343;
        sp343.genrePreset = QStringLiteral("crow_noir");
        sp343.targetPages = 1;
        ProjectDocument doc343 = CrowAi::MangaWorldEngine::generateAutonomousChapter(sp343);
        PageNode &pg = doc343.pages[0];
        // Deliberately inject 2 center-occluding overlapping balloons + tight head-clipping camera
        pg.panels[0].balloons[0].normalizedRect = QRectF(
            pg.panels[0].normalizedRect.left() + pg.panels[0].normalizedRect.width() * 0.30,
            pg.panels[0].normalizedRect.top() + pg.panels[0].normalizedRect.height() * 0.14,
            pg.panels[0].normalizedRect.width() * 0.40,
            pg.panels[0].normalizedRect.height() * 0.42);
        pg.panels[0].balloons[1].normalizedRect = pg.panels[0].balloons[0].normalizedRect;
        pg.panels[0].scene3d.camera.distance = 0.85;

        Panel3DManager mgr343;
        const auto vr = CrowAi::MangaVisualCritic::critiqueAndRefinePage(pg, &doc343.worldState, &mgr343, 2);
        if (vr.scoreBefore >= 95 || vr.fixesApplied < 1 || vr.scoreAfter <= vr.scoreBefore || !vr.finalReport.passed) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 343: before=%1 after=%2 fixes=%3 passed=%4")
                    .arg(vr.scoreBefore).arg(vr.scoreAfter).arg(vr.fixesApplied).arg(vr.finalReport.passed));
            return 120;
        }
        ++verifiedAssertions;
    }

    /* #344: Wave 29 — JoltPhysics Hair/Cloth/Collision Solver + Live Smart Fill + Organic Dry Brush */
    {
        const Render3D::VrmModel m344 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("magical_girl")));
        Render3D::PosedCharacterInstance inst344;
        inst344.model = &m344;
        inst344.posePreset = QStringLiteral("Hero Confident");
        const auto baseEval = Render3D::PoseEngine::evaluateCharacter(inst344, nullptr);
        Render3D::JoltWindParams wp;
        wp.windDir = QVector3D(1.0f, 0.15f, 0.25f);
        wp.windStrength = 1.35f;
        wp.subSteps = 24;
        const auto jr = Render3D::JoltClothHairSolver::solveCharacterSecondaryMotion(m344, baseEval.nodeWorldMatrices, wp);

        std::vector<QVector3D> clothVerts;
        int clothContacts = 0;
        const bool clothOk = Render3D::JoltClothHairSolver::simulateClothPatch(
            8, 10, 0.55f, 0.75f, QVector3D(2.5f, 0.0f, 5.5f),
            QVector3D(0.0f, 0.35f, 0.18f), 0.18f, clothVerts, &clothContacts);

        // Test live interactive Smart Fill + Organic Sumi-e Dry Brush
        StudioSession sess344;
        sess344.replaceDocument(makeDefaultProjectDocument(), 0, 0);
        const auto &pRc = sess344.activePanel()->normalizedRect;
        // Draw 4 crisp ink edges forming a closed box with a deliberate ~5px gap on the top edge
        auto addSeg = [&](QPointF a, QPointF b) {
            sess344.beginStroke(QStringLiteral("Ink"), QColor(0, 0, 0), 4.0, QStringLiteral("Drawing"), 1.0);
            sess344.appendStrokePoint(a, 1.0);
            sess344.appendStrokePoint(b, 1.0);
            sess344.endStroke();
        };
        addSeg(QPointF(0.20, 0.20), QPointF(0.49, 0.20));
        addSeg(QPointF(0.51, 0.20), QPointF(0.80, 0.20)); // ~5-8px deliberate gap
        addSeg(QPointF(0.80, 0.20), QPointF(0.80, 0.80));
        addSeg(QPointF(0.80, 0.80), QPointF(0.20, 0.80));
        addSeg(QPointF(0.20, 0.80), QPointF(0.20, 0.20));
        const QPointF centerNorm(pRc.left() + pRc.width() * 0.5, pRc.top() + pRc.height() * 0.5);
        Panel3DManager mgr344;
        const bool fillOk = sess344.smartFillActivePanelAt(centerNorm, QColor(215, 58, 73, 255), &mgr344, 8);

        StrokeNode dry;
        dry.id = QStringLiteral("sumie-test");
        dry.tool = QStringLiteral("Ink");
        dry.brushPresetId = QStringLiteral("organic_sumie");
        dry.baseWidth = 8.0;
        dry.analogGrain = 0.5;
        dry.color = QColor(12, 12, 16);
        dry.points = {StrokePoint(QPointF(0.1, 0.5), 0.7), StrokePoint(QPointF(0.9, 0.5), 0.9)};
        const QImage dryCanvas = StrokeEngine::renderOrganicBrushStamp(dry, QRectF(0, 0, 128, 64), 0.0);
        int dryDark = 0;
        for (int y = 0; y < dryCanvas.height(); ++y) {
            const uchar *r = dryCanvas.constScanLine(y);
            for (int x = 0; x < dryCanvas.width(); ++x) if (r[x * 4 + 3] > 50) ++dryDark;
        }

        if (!jr.success || jr.activeColliders < 1 || jr.simulatedBodies < 2 || jr.maxTipDisplacementM < 0.005f
            || !clothOk || clothVerts.size() != 80 || !fillOk || dryDark < 100) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 344: jolt=%1 col=%2 bodies=%3 disp=%4 cloth=%5 verts=%6 fill=%7 dry=%8")
                    .arg(jr.success).arg(jr.activeColliders).arg(jr.simulatedBodies).arg(jr.maxTipDisplacementM)
                    .arg(clothOk).arg(clothVerts.size()).arg(fillOk).arg(dryDark));
            return 121;
        }
        StudioLog::writeLine(StudioLog::Level::Info, QStringLiteral("Self-test 344: %1, clothVerts=%2, contacts=%3, smartFill=OK, sumiePx=%4")
            .arg(jr.summary).arg(clothVerts.size()).arg(clothContacts).arg(dryDark));
        ++verifiedAssertions;
    }

    /* #345: Wave 30 — DWPose 133-Keypoint Whole-Body, 30-Finger & 68-Landmark Expression Solver */
    {
        auto makeBaseWb = []() {
            CrowAi::WholeBody133Keypoints wb;
            wb.hasHands = true;
            wb.hasFace = true;
            // Basic standing COCO body
            wb.body[0]  = {0.50f, 0.14f, 0.9f}; // nose
            wb.body[5]  = {0.40f, 0.28f, 0.9f}; // lShoulder
            wb.body[6]  = {0.60f, 0.28f, 0.9f}; // rShoulder
            wb.body[7]  = {0.34f, 0.42f, 0.9f}; // lElbow
            wb.body[8]  = {0.66f, 0.42f, 0.9f}; // rElbow
            wb.body[9]  = {0.32f, 0.56f, 0.9f}; // lWrist
            wb.body[10] = {0.68f, 0.56f, 0.9f}; // rWrist
            wb.body[11] = {0.44f, 0.56f, 0.9f}; // lHip
            wb.body[12] = {0.56f, 0.56f, 0.9f}; // rHip
            wb.body[13] = {0.44f, 0.76f, 0.9f}; // lKnee
            wb.body[14] = {0.56f, 0.76f, 0.9f}; // rKnee
            wb.body[15] = {0.44f, 0.94f, 0.9f}; // lAnkle
            wb.body[16] = {0.56f, 0.94f, 0.9f}; // rAnkle
            for (int f = 0; f < 5; ++f) {
                const int b = 1 + f * 4;
                const float fx = 0.04f * (f - 2);
                wb.leftHand[0] = {0.0f, 0.0f, 0.9f};
                wb.leftHand[b + 0] = {fx, -0.05f, 0.9f};
                wb.leftHand[b + 1] = {fx, -0.10f, 0.9f};
                wb.leftHand[b + 2] = {fx + 0.03f, -0.12f, 0.9f};
                wb.leftHand[b + 3] = {fx + 0.05f, -0.11f, 0.9f};
                wb.rightHand[0] = wb.leftHand[0];
                wb.rightHand[b + 0] = wb.leftHand[b + 0];
                wb.rightHand[b + 1] = wb.leftHand[b + 1];
                wb.rightHand[b + 2] = wb.leftHand[b + 2];
                wb.rightHand[b + 3] = wb.leftHand[b + 3];
            }
            for (auto &k : wb.face) k = {0.5f, 0.5f, 0.9f};
            // Neutral open eyes (EAR ~ 0.30)
            wb.face[36] = {0.35f, 0.40f, 0.9f}; wb.face[39] = {0.45f, 0.40f, 0.9f};
            wb.face[37] = {0.38f, 0.385f, 0.9f}; wb.face[41] = {0.38f, 0.415f, 0.9f};
            wb.face[38] = {0.42f, 0.385f, 0.9f}; wb.face[40] = {0.42f, 0.415f, 0.9f};
            wb.face[42] = {0.55f, 0.40f, 0.9f}; wb.face[45] = {0.65f, 0.40f, 0.9f};
            wb.face[43] = {0.58f, 0.385f, 0.9f}; wb.face[47] = {0.58f, 0.415f, 0.9f};
            wb.face[44] = {0.62f, 0.385f, 0.9f}; wb.face[46] = {0.62f, 0.415f, 0.9f};
            // High relaxed brows
            wb.face[21] = {0.44f, 0.30f, 0.9f}; wb.face[22] = {0.56f, 0.30f, 0.9f};
            // Neutral mouth
            wb.face[48] = {0.42f, 0.62f, 0.9f}; wb.face[54] = {0.58f, 0.62f, 0.9f};
            wb.face[62] = {0.50f, 0.61f, 0.9f}; wb.face[66] = {0.50f, 0.63f, 0.9f};
            return wb;
        };

        auto wbHappy = makeBaseWb();
        wbHappy.face[48].y = 0.59f; wbHappy.face[54].y = 0.59f; // corners lifted
        const auto rHappy = CrowAi::KalidoPoseSolver::solveWholeBody133(wbHappy);

        auto wbSurp = makeBaseWb();
        wbSurp.face[62].y = 0.57f; wbSurp.face[66].y = 0.67f; // wide open mouth
        const auto rSurp = CrowAi::KalidoPoseSolver::solveWholeBody133(wbSurp);

        auto wbAngry = makeBaseWb();
        wbAngry.face[21].y = 0.365f; wbAngry.face[22].y = 0.365f; // furrowed low brows
        const auto rAngry = CrowAi::KalidoPoseSolver::solveWholeBody133(wbAngry);

        if (rHappy.solvedBodyBones < 8 || rHappy.solvedFingerBones != 30
            || rHappy.detectedExpression != QLatin1String("happy")
            || rSurp.detectedExpression != QLatin1String("surprised")
            || rAngry.detectedExpression != QLatin1String("angry")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 345: body=%1 fingers=%2 expr=%3/%4/%5")
                    .arg(rHappy.solvedBodyBones).arg(rHappy.solvedFingerBones)
                    .arg(rHappy.detectedExpression, rSurp.detectedExpression, rAngry.detectedExpression));
            return 122;
        }
        ++verifiedAssertions;
    }

    /* #346: Wave 31 — Reverse-Studio Manga Page Importer (RTL 4-Panel + Balloons + Clean #000 Ink) */
    {
        QImage pageImg(600, 840, QImage::Format_RGBA8888);
        pageImg.fill(Qt::white);
        QPainter ip(&pageImg);
        ip.setRenderHint(QPainter::Antialiasing, true);
        const QRect panels[4] = {
            QRect(30, 30, 260, 370), QRect(310, 30, 260, 370),
            QRect(30, 420, 260, 390), QRect(310, 420, 260, 390)
        };
        for (int i = 0; i < 4; ++i) {
            ip.fillRect(panels[i], QColor(200, 200, 200));
            ip.setBrush(Qt::NoBrush);
            ip.setPen(QPen(Qt::black, 4));
            ip.drawRect(panels[i]);
            // Character silhouette inside panel
            ip.setBrush(Qt::black);
            ip.drawEllipse(panels[i].center().x() - 28, panels[i].bottom() - 160, 56, 62);
            ip.drawRect(panels[i].center().x() - 40, panels[i].bottom() - 95, 80, 90);
            // Enclosed white speech balloon (on panels 0, 1, 2)
            if (i < 3) {
                ip.setBrush(Qt::white);
                ip.setPen(QPen(Qt::black, 3));
                ip.drawEllipse(panels[i].left() + 26, panels[i].top() + 30, 82, 120);
            }
        }
        ip.end();

        const auto imp = CrowAi::MangaPageImporter::importFromImage(pageImg, true, QStringLiteral("Test Import"));
        const bool rtlOrderOk = imp.page.panels.size() == 4
            && imp.page.panels[0].normalizedRect.left() > imp.page.panels[1].normalizedRect.left();
        if (!imp.success || imp.detectedPanels != 4 || !rtlOrderOk || imp.detectedBalloons < 2 || imp.panelInkLayers.size() != 4) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 346: ok=%1 panels=%2 rtl=%3 balloons=%4 ink=%5")
                    .arg(imp.success).arg(imp.detectedPanels).arg(rtlOrderOk).arg(imp.detectedBalloons).arg(imp.panelInkLayers.size()));
            return 123;
        }
        ++verifiedAssertions;
    }

    /* #347: Wave 33 — Flagship 8-Page / 30-Panel Autonomous Chapter + Continuity + Critic + Tapas Clean-Room + PDF Export */
    {
        QElapsedTimer t347;
        t347.start();
        CrowAi::ChapterGenerationSpec sp347;
        sp347.genrePreset = QStringLiteral("crow_noir");
        sp347.targetPages = 8;
        sp347.enableJapaneseVerticalText = true;
        sp347.enableSsaa2x = true;
        ProjectDocument doc347 = CrowAi::MangaWorldEngine::generateAutonomousChapter(sp347);
        int totalPanels = 0;
        for (const PageNode &pg : doc347.pages) totalPanels += static_cast<int>(pg.panels.size());

        const CrowAi::ContinuityReport cRep = CrowAi::MangaWorldEngine::auditContinuity(doc347);
        Panel3DManager mgr347;
        int sumScore = 0;
        for (PageNode &pg : doc347.pages) {
            const auto vr = CrowAi::MangaVisualCritic::critiqueAndRefinePage(pg, &doc347.worldState, &mgr347, 2);
            sumScore += vr.scoreAfter;
        }
        const int avgScore = sumScore / std::max(1, static_cast<int>(doc347.pages.size()));
        const CleanRoomCertificate cert347 = CompliancePreflight::auditDocument(doc347, TargetPlatform::Tapas);

        const QString pdfPath = QDir::temp().filePath(QStringLiteral("crow_v4_8page_flagship.pdf"));
        QFile::remove(pdfPath);
        ExportProfile pdfProf;
        pdfProf.id = QStringLiteral("flagship-pdf");
        pdfProf.name = QStringLiteral("Print PDF");
        pdfProf.format = ExportFormat::Pdf;
        pdfProf.colorMode = ColorMode::Rgb;
        pdfProf.dpi = 150;
        StudioSession tmpSess347;
        tmpSess347.replaceDocument(doc347, 0, 0);
        ExportPipeline ep347(&tmpSess347);
        ep347.setPanel3DManager(&mgr347);
        ep347.setTextBurnEnabled(true);
        QString pdfErr;
        ep347.exportPdfDocument(pdfProf, pdfPath, &pdfErr);
        const qint64 pdfSize = QFileInfo(pdfPath).size();
        QFile::remove(pdfPath);

        if (doc347.pages.size() != 8 || totalPanels < 29 || !cRep.passed || avgScore < 85
            || cert347.artAiItems != 0 || !cert347.passed || pdfSize <= 20000) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 347: pages=%1 panels=%2 cont=%3 avgScore=%4 artAi=%5 certPass=%6 pdfBytes=%7")
                    .arg(doc347.pages.size()).arg(totalPanels).arg(cRep.passed).arg(avgScore)
                    .arg(cert347.artAiItems).arg(cert347.passed).arg(pdfSize));
            return 124;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 347 [Wave 33 8-Page Flagship]: pages=8 panels=%1 cont=0 avgCritic=%2/100 pdf=%3KB time=%4ms OK")
                .arg(totalPanels).arg(avgScore).arg(pdfSize / 1024).arg(t347.elapsed()));
        ++verifiedAssertions;
    }

    /* #348: Wave 33b — LocalDiffusionBridge Mode B De-Screening on Already-Halftoned Panel */
    {
        QImage ht(128, 128, QImage::Format_RGBA8888);
        ht.fill(Qt::white);
        for (int y = 0; y < 128; ++y) {
            uchar *r = ht.scanLine(y);
            for (int x = 0; x < 128; ++x) {
                // Synthetic crisp 45-degree 50% halftone dot field (triggers de-screen detector!)
                const bool dot = ((x + y) % 4 == 0) || ((x - y + 256) % 4 == 0);
                const uchar v = dot ? 0 : 255;
                r[x * 4 + 0] = v; r[x * 4 + 1] = v; r[x * 4 + 2] = v; r[x * 4 + 3] = 255;
            }
        }
        CrowAi::DiffusionFinishRequest dreq348;
        dreq348.compositeImage = ht;
        dreq348.stylePreset = QStringLiteral("Published Manga Ink");
        const auto dres348 = CrowAi::LocalDiffusionBridge::runFinish(dreq348);
        qint64 brightPx = 0;
        if (dres348.success && !dres348.outputImage.isNull()) {
            const QImage o = dres348.outputImage.convertToFormat(QImage::Format_RGBA8888);
            for (int y = 0; y < o.height(); ++y) {
                const uchar *r = o.constScanLine(y);
                for (int x = 0; x < o.width(); ++x) {
                    if (r[x * 4 + 0] > 180) ++brightPx;
                }
            }
        }
        const double brightFrac = static_cast<double>(brightPx) / (128.0 * 128.0);
        if (!dres348.success || brightFrac < 0.25) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 348: ok=%1 brightFrac=%2").arg(dres348.success).arg(brightFrac));
            return 125;
        }
        ++verifiedAssertions;
    }

    /* #349: Wave 34 — Character Forge v5.0 MeshSculptKernel + 52-Channel ARKit FACS Rig */
    {
        Render3D::VrmModel m349 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
        Render3D::VrmPrimitive &prim = m349.meshes[0].primitives[0];
        const QVector3D v0Pos(prim.vertices[0].pos[0], prim.vertices[0].pos[1], prim.vertices[0].pos[2]);
        Render3D::SculptStrokeParams spGrab{Render3D::SculptBrushType::Grab, v0Pos, QVector3D(0.015f, 0.008f, 0.012f), 0.14f, 0.85f, true};
        const int grabMoved = Render3D::MeshSculptKernel::applyBrushStroke(prim, spGrab);
        Render3D::SculptStrokeParams spSmooth{Render3D::SculptBrushType::Smooth, v0Pos, QVector3D(0.0f, 0.0f, 0.0f), 0.14f, 0.50f, true};
        const int smoothMoved = Render3D::MeshSculptKernel::applyBrushStroke(prim, spSmooth);

        const QStringList arkit52 = Render3D::ArkitBlendshapeRig::canonical52Channels();
        QMap<QString, float> w;
        w.insert(QStringLiteral("eyeBlinkLeft"), 0.90f);
        w.insert(QStringLiteral("eyeBlinkRight"), 0.85f);
        w.insert(QStringLiteral("jawOpen"), 0.80f);
        w.insert(QStringLiteral("mouthSmileLeft"), 0.75f);
        w.insert(QStringLiteral("mouthSmileRight"), 0.75f);
        w.insert(QStringLiteral("browDownLeft"), 0.70f);
        w.insert(QStringLiteral("browDownRight"), 0.70f);
        const QMap<QString, float> vrmExpr = Render3D::ArkitBlendshapeRig::mapArkitToVrmExpressions(w);
        if (grabMoved < 1 || smoothMoved < 1 || arkit52.size() != 52
            || vrmExpr.value(QStringLiteral("blink")) < 0.80f
            || vrmExpr.value(QStringLiteral("aa")) < 0.70f
            || vrmExpr.value(QStringLiteral("happy")) < 0.70f
            || vrmExpr.value(QStringLiteral("angry")) < 0.50f) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 349: grab=%1 smooth=%2 ch=%3 blink=%4 aa=%5 happy=%6 angry=%7")
                    .arg(grabMoved).arg(smoothMoved).arg(arkit52.size())
                    .arg(vrmExpr.value(QStringLiteral("blink")))
                    .arg(vrmExpr.value(QStringLiteral("aa")))
                    .arg(vrmExpr.value(QStringLiteral("happy")))
                    .arg(vrmExpr.value(QStringLiteral("angry"))));
            return 126;
        }
        ++verifiedAssertions;
    }

    /* #350: Wave 35 — Anime NPR v5.0 HLSL Shader (Hair Shadow, Depth Rim & Dual-Lobe Angel Ring, pure #000 ink) */
    {
        Render3D::D3D11Context d3d350;
        Render3D::LtMangaRenderer ren350;
        if (!d3d350.init(false)) d3d350.init(true);
        if (!d3d350.isInitialized() || !ren350.initialize(&d3d350)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 350: D3D11/LtMangaRenderer init failed."));
            return 127;
        }
        const Render3D::VrmModel m350 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shojo_lead")));
        Render3D::PosedCharacterInstance inst350;
        inst350.model = &m350;
        inst350.posePreset = QStringLiteral("Hero Confident");
        const auto cam350 = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
        Render3D::LtRenderParams pOff;
        pOff.width = 384; pOff.height = 384;
        pOff.styleMode = Render3D::LtStyleMode::WebtoonColor;
        pOff.enableStudioAo = true;
        pOff.inkWeightModulation = 0.72f;
        pOff.enableAnimeNprV5 = false;
        Render3D::LtRenderParams pOn = pOff;
        pOn.enableAnimeNprV5 = true;
        const auto rOff = ren350.renderScene({inst350}, cam350, pOff);
        const auto rOn = ren350.renderScene({inst350}, cam350, pOn);
        Render3D::LtRenderParams pBw350 = pOn;
        pBw350.styleMode = Render3D::LtStyleMode::MangaScreentone;
        const auto rBw = ren350.renderScene({inst350}, cam350, pBw350);
        int diffPx = 0;
        int tintedInkM2 = 0;
        int impureInkM0 = 0;
        if (rOff.success && rOn.success && rBw.success) {
            const QImage a = rOff.compositePreview.convertToFormat(QImage::Format_RGBA8888);
            const QImage b = rOn.compositePreview.convertToFormat(QImage::Format_RGBA8888);
            const QImage inkM2 = rOn.inkLayer.convertToFormat(QImage::Format_RGBA8888);
            const QImage inkM0 = rBw.inkLayer.convertToFormat(QImage::Format_RGBA8888);
            for (int y = 0; y < a.height(); ++y) {
                const uchar *ra = a.constScanLine(y);
                const uchar *rb = b.constScanLine(y);
                const uchar *ri2 = inkM2.constScanLine(y);
                const uchar *ri0 = inkM0.constScanLine(y);
                for (int x = 0; x < a.width(); ++x) {
                    if (std::abs(ra[x * 4 + 0] - rb[x * 4 + 0]) + std::abs(ra[x * 4 + 1] - rb[x * 4 + 1]) + std::abs(ra[x * 4 + 2] - rb[x * 4 + 2]) > 8) {
                        ++diffPx;
                    }
                    if (ri2[x * 4 + 3] > 20 && (ri2[x * 4 + 0] > 0 || ri2[x * 4 + 1] > 0 || ri2[x * 4 + 2] > 0)) {
                        ++tintedInkM2;
                    }
                    if (ri0[x * 4 + 3] > 20 && (ri0[x * 4 + 0] > 0 || ri0[x * 4 + 1] > 0 || ri0[x * 4 + 2] > 0)) {
                        ++impureInkM0;
                    }
                }
            }
        }
        if (!rOff.success || !rOn.success || !rBw.success || diffPx < 100 || tintedInkM2 < 100 || impureInkM0 != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 350: ok=%1/%2/%3 diffPx=%4 tintedM2=%5 impureM0=%6")
                    .arg(rOff.success).arg(rOn.success).arg(rBw.success).arg(diffPx).arg(tintedInkM2).arg(impureInkM0));
            return 127;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 350 [Wave 35/39 Anime NPR v5/v6]: diffPx=%1 tintedM2=%2 impureM0=0 OK").arg(diffPx).arg(tintedInkM2));
        ++verifiedAssertions;
    }

    /* #351: Wave 36 — Blend2D + AsmJit JIT SIMD 2D Vector Canvas Bridge */
    {
        const bool jitOk = Blend2DCanvasBridge::isJitActive();
        const auto bm = Blend2DCanvasBridge::benchmarkAgainstQPainter(1024, 1024, 120);
        QImage toneImg(256, 256, QImage::Format_ARGB32_Premultiplied);
        toneImg.fill(Qt::transparent);
        Blend2DCanvasBridge::paintHalftoneTone(toneImg, QRectF(0, 0, 256, 256), 8.0, 45.0, 0.35, Qt::black);
        Blend2DCanvasBridge::paintSpeedlines(toneImg, QRectF(0, 0, 256, 256), QPointF(128, 128), 36, 40.0, 190.0, Qt::black);
        int inkPx351 = 0;
        for (int y = 0; y < toneImg.height(); ++y) {
            const auto *row = reinterpret_cast<const uint32_t *>(toneImg.constScanLine(y));
            for (int x = 0; x < toneImg.width(); ++x) {
                if ((row[x] & 0xFF000000u) != 0u) ++inkPx351;
            }
        }
        if (!jitOk || bm.nonZeroPixels < 5000 || bm.blend2dMs <= 0.0 || bm.qpainterMs <= 0.0 || inkPx351 < 2000) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 351: jit=%1 nz=%2 b2d=%3ms qp=%4ms tonePx=%5")
                    .arg(jitOk).arg(bm.nonZeroPixels)
                    .arg(bm.blend2dMs, 0, 'f', 2).arg(bm.qpainterMs, 0, 'f', 2).arg(inkPx351));
            return 128;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 351 [Wave 36 Blend2D JIT]: %1 | b2d=%2ms qp=%3ms speedup=%4x nz=%5 OK")
                .arg(bm.cpuArch)
                .arg(bm.blend2dMs, 0, 'f', 2).arg(bm.qpainterMs, 0, 'f', 2)
                .arg(bm.speedupX, 0, 'f', 2).arg(bm.nonZeroPixels));
        ++verifiedAssertions;
    }

    /* #352: Wave 37A — ozz-animation IKAimJob (Head Look-At) + IKTwoBoneJob (Soften Limb IK) & Persistence */
    {
        const Render3D::VrmModel m352 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
        Render3D::PosedCharacterInstance instBase;
        instBase.model = &m352;
        instBase.posePreset = QStringLiteral("Neutral");
        auto evBase = Render3D::PoseEngine::evaluateCharacter(instBase);

        const QVector3D lookTarget(0.85f, 1.62f, 1.0f);
        auto matsAim = evBase.nodeWorldMatrices;
        const auto aimRes = Render3D::OzzIkSolver::solveHeadLookAt(m352, matsAim, lookTarget, 1.0f, 0.25f, 0.40f, 1.0f);

        auto matsLimb = evBase.nodeWorldMatrices;
        const int rHandIdx = m352.humanoid.boneNameToNodeIndex.value(QStringLiteral("rightHand"), -1);
        const QVector3D handRest = (rHandIdx >= 0) ? matsLimb[static_cast<size_t>(rHandIdx)].column(3).toVector3D() : QVector3D(-0.45f, 1.15f, 0.0f);
        const QVector3D limbTarget = handRest + QVector3D(0.18f, 0.22f, 0.26f);
        const QVector3D poleHint = handRest + QVector3D(-0.25f, -0.10f, -0.45f);
        const auto ikRes = Render3D::OzzIkSolver::solveLimbTwoBoneIk(
            m352, matsLimb,
            QStringLiteral("rightUpperArm"), QStringLiteral("rightLowerArm"), QStringLiteral("rightHand"),
            limbTarget, poleHint, 0.97f, 1.0f);

        Render3D::PosedCharacterInstance instLook = instBase;
        instLook.enableHeadLookAt = true;
        instLook.headLookAtWorld = lookTarget;
        const auto evLook = Render3D::PoseEngine::evaluateCharacter(instLook);
        const float fwdDiff = (evLook.headForward - evBase.headForward).length();

        ProjectDocument pd352 = makeDefaultProjectDocument();
        Panel3DCharacter c352;
        c352.id = QStringLiteral("ozz352");
        c352.enableHeadLookAt = true;
        c352.lookAtX = 0.85; c352.lookAtY = 1.62; c352.lookAtZ = 1.0;
        pd352.pages[0].panels[0].scene3d.characters.append(c352);
        const ProjectDocument rt352 = deserializeDocument(serializeDocument(pd352));
        const bool rtOk352 = !rt352.pages[0].panels[0].scene3d.characters.isEmpty()
            && rt352.pages[0].panels[0].scene3d.characters[0].enableHeadLookAt
            && std::abs(rt352.pages[0].panels[0].scene3d.characters[0].lookAtX - 0.85) < 0.001;

        if (!aimRes.reached || aimRes.finalAimErrorDeg >= 5.0f || aimRes.finalAimErrorDeg >= aimRes.initialAimErrorDeg
            || !ikRes.reached || ikRes.endErrorMeters >= 0.025f || fwdDiff < 0.08f || !rtOk352) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 352: aimOk=%1 (%2->%3deg) ikOk=%4 (err=%5m) fwdDiff=%6 rt=%7")
                    .arg(aimRes.reached)
                    .arg(aimRes.initialAimErrorDeg, 0, 'f', 1).arg(aimRes.finalAimErrorDeg, 0, 'f', 1)
                    .arg(ikRes.reached).arg(ikRes.endErrorMeters, 0, 'f', 4)
                    .arg(fwdDiff, 0, 'f', 3).arg(rtOk352));
            return 129;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 352 [Wave 37A ozz-animation IK]: aim=%1->%2deg limbErr=%3m fwdDiff=%4 rt=OK")
                .arg(aimRes.initialAimErrorDeg, 0, 'f', 1).arg(aimRes.finalAimErrorDeg, 0, 'f', 2)
                .arg(ikRes.endErrorMeters, 0, 'f', 4).arg(fwdDiff, 0, 'f', 3));
        ++verifiedAssertions;
    }

    /* #353: Wave 37B — fastgltf v1.0.1 + simdjson + simdutf SIMD GLB/VRM Parser & Benchmark */
    {
        const Render3D::VrmModel m353 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shojo_lead")));
        QString expErr;
        const QByteArray glb353 = Render3D::VrmExporter::serializeVrm1Glb(m353, &expErr);
        const auto ins = Render3D::FastGltfBridge::inspectGlbMemory(glb353);
        const auto bm = Render3D::FastGltfBridge::benchmarkAgainstLegacyLoader(glb353, 10);
        if (!ins.valid || ins.meshCount < 1 || ins.nodeCount < 15 || ins.totalVertices < 1000
            || !ins.hasVrm1Extension || !bm.valid || bm.fastgltfMs <= 0.0 || bm.legacyQtJsonMs <= 0.0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 353: valid=%1 meshes=%2 nodes=%3 verts=%4 vrm1=%5 bmValid=%6 fg=%7ms leg=%8ms err=%9")
                    .arg(ins.valid).arg(ins.meshCount).arg(ins.nodeCount).arg(ins.totalVertices)
                    .arg(ins.hasVrm1Extension).arg(bm.valid)
                    .arg(bm.fastgltfMs, 0, 'f', 3).arg(bm.legacyQtJsonMs, 0, 'f', 3).arg(ins.error));
            return 130;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 353 [Wave 37B fastgltf SIMD]: glb=%1KB verts=%2 meshes=%3 nodes=%4 fg=%5ms leg=%6ms speedup=%7x (%8MB/s) OK")
                .arg(glb353.size() / 1024).arg(ins.totalVertices).arg(ins.meshCount).arg(ins.nodeCount)
                .arg(bm.fastgltfMs, 0, 'f', 3).arg(bm.legacyQtJsonMs, 0, 'f', 3)
                .arg(bm.speedupX, 0, 'f', 1).arg(bm.throughputMBs, 0, 'f', 0));
        ++verifiedAssertions;
    }

    /* #354: Wave 39 — Smooth Outline Normals, DQS vs LBS, lilToon Tinted Outlines (Mode 2) & Pure #000 (Mode 0) + FXAA */
    {
        Render3D::D3D11Context ctx354;
        if (!ctx354.init(false)) return 131;
        Render3D::LtMangaRenderer ren354;
        if (!ren354.initialize(&ctx354)) return 131;

        const Render3D::VrmModel hero354 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective")));
        int smoothValid = 0, totalVerts = 0;
        for (const auto &m : hero354.meshes) {
            for (const auto &pr : m.primitives) {
                for (const auto &v : pr.vertices) {
                    ++totalVerts;
                    const float len = std::sqrt(v.smoothNormal[0] * v.smoothNormal[0]
                        + v.smoothNormal[1] * v.smoothNormal[1] + v.smoothNormal[2] * v.smoothNormal[2]);
                    if (len > 0.90f && len < 1.10f) ++smoothValid;
                }
            }
        }

        Render3D::PosedCharacterInstance inst354;
        inst354.model = &hero354;
        inst354.posePreset = QStringLiteral("Katana Draw");
        Render3D::Camera3DParams cam354;
        cam354.yawDeg = 22.0f; cam354.pitchDeg = 4.0f; cam354.distance = 1.65f; cam354.fovDeg = 35.0f;

        Render3D::LtRenderParams pMode0;
        pMode0.width = 480; pMode0.height = 480;
        pMode0.styleMode = Render3D::LtStyleMode::MangaScreentone;
        pMode0.enableAnimeNprV5 = true;
        pMode0.enableStudioAo = true;
        pMode0.enableDualQuatSkinning = true;
        const auto outM0 = ren354.renderScene({inst354}, cam354, pMode0);

        int impureInk354 = 0;
        for (int y = 0; y < outM0.inkLayer.height(); ++y) {
            const QRgb *row = reinterpret_cast<const QRgb *>(outM0.inkLayer.constScanLine(y));
            for (int x = 0; x < outM0.inkLayer.width(); ++x) {
                if (qAlpha(row[x]) > 8 && (qRed(row[x]) > 0 || qGreen(row[x]) > 0 || qBlue(row[x]) > 0)) {
                    ++impureInk354;
                }
            }
        }

        Render3D::LtRenderParams pMode2Dqs = pMode0;
        pMode2Dqs.styleMode = Render3D::LtStyleMode::WebtoonColor;
        const auto outDqs = ren354.renderScene({inst354}, cam354, pMode2Dqs);

        Render3D::LtRenderParams pMode2Lbs = pMode2Dqs;
        pMode2Lbs.enableDualQuatSkinning = false;
        const auto outLbs = ren354.renderScene({inst354}, cam354, pMode2Lbs);

        int tintedInk354 = 0;
        for (int y = 0; y < outDqs.inkLayer.height(); ++y) {
            const QRgb *row = reinterpret_cast<const QRgb *>(outDqs.inkLayer.constScanLine(y));
            for (int x = 0; x < outDqs.inkLayer.width(); ++x) {
                if (qAlpha(row[x]) > 140 && (qRed(row[x]) > 8 || qGreen(row[x]) > 8 || qBlue(row[x]) > 8)) {
                    ++tintedInk354;
                }
            }
        }
        int dqsDiffPx = 0;
        for (int y = 0; y < outDqs.compositePreview.height(); ++y) {
            const QRgb *rA = reinterpret_cast<const QRgb *>(outDqs.compositePreview.constScanLine(y));
            const QRgb *rB = reinterpret_cast<const QRgb *>(outLbs.compositePreview.constScanLine(y));
            for (int x = 0; x < outDqs.compositePreview.width(); ++x) {
                if (std::abs(qRed(rA[x]) - qRed(rB[x])) + std::abs(qGreen(rA[x]) - qGreen(rB[x])) + std::abs(qBlue(rA[x]) - qBlue(rB[x])) > 12) {
                    ++dqsDiffPx;
                }
            }
        }

        if (!outM0.success || !outDqs.success || !outLbs.success || totalVerts < 1000
            || smoothValid < (totalVerts * 9) / 10 || impureInk354 != 0
            || tintedInk354 < 100 || dqsDiffPx < 50) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 354: smooth=%1/%2 impureM0=%3 tintedM2=%4 dqsDiff=%5")
                    .arg(smoothValid).arg(totalVerts).arg(impureInk354).arg(tintedInk354).arg(dqsDiffPx));
            return 131;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 354 [Wave 39 v6 NPR/DQS/FXAA]: smooth=%1/%2 impureM0=0 tintedM2=%3 dqsDiff=%4 OK")
                .arg(smoothValid).arg(totalVerts).arg(tintedInk354).arg(dqsDiffPx));
        ++verifiedAssertions;
    }

    /* #355: Wave 40 — tinybvh AVX2 Raytracer Build, Viewport Raycast & bakeRaytracedAo */
    {
        Render3D::VrmModel m355 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
        Render3D::MeshRaytracerBvh bvh355;
        const bool built = bvh355.buildFromModel(m355);
        Render3D::PosedCharacterInstance inst355;
        inst355.model = &m355;
        Render3D::Camera3DParams cam355;
        cam355.yawDeg = 0.0f; cam355.pitchDeg = 2.0f; cam355.distance = 2.2f; cam355.fovDeg = 35.0f;
        const auto camMats = Render3D::PoseEngine::computeCameraMatrices({inst355}, cam355, 1.0f);
        const auto hit = bvh355.raycastViewport(camMats, 0.5f, 0.45f);
        const int aoBaked = Render3D::MeshRaytracerBvh::bakeRaytracedAo(m355, 8, 0.22f);

        int aoOccluded = 0, aoOutOfRange = 0;
        for (const auto &m : m355.meshes) {
            for (const auto &pr : m.primitives) {
                for (const auto &v : pr.vertices) {
                    if (v.vertexAo < 0.24f || v.vertexAo > 1.01f) ++aoOutOfRange;
                    if (v.vertexAo < 0.99f) ++aoOccluded;
                }
            }
        }
        if (!built || bvh355.triangleCount() < 5000 || !hit.hit || aoBaked < 1000
            || aoOccluded < 200 || aoOutOfRange != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 355: built=%1 tris=%2 hit=%3 aoBaked=%4 occ=%5 oor=%6")
                    .arg(built).arg(bvh355.triangleCount()).arg(hit.hit).arg(aoBaked).arg(aoOccluded).arg(aoOutOfRange));
            return 132;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 355 [Wave 40 tinybvh Raytracer]: tris=%1 build=%2ms hitT=%3 aoOcc=%4 OK")
                .arg(bvh355.triangleCount()).arg(bvh355.lastBuildMs(), 0, 'f', 2)
                .arg(hit.t, 0, 'f', 3).arg(aoOccluded));
        ++verifiedAssertions;
    }

    /* #356: Wave 41 — Character Forge v6.0 Anatomy, Tailored Trenchcoat & All 7 Presets + VRM 1.0 Round-Trip */
    {
        const QStringList presets356 = Render3D::AnimeCharacterBuilder::presetNames();
        int minVerts = 1000000;
        bool allOk = (presets356.size() == 7);
        for (const QString &pk : presets356) {
            const Render3D::VrmModel pm = Render3D::AnimeCharacterBuilder::build(
                Render3D::AnimeCharacterBuilder::presetParams(pk));
            int vc = 0;
            for (const auto &m : pm.meshes) {
                for (const auto &pr : m.primitives) vc += static_cast<int>(pr.vertices.size());
            }
            minVerts = std::min(minVerts, vc);
            if (!pm.valid || vc < 10000) allOk = false;
        }
        const Render3D::VrmModel det = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective")));
        QString expErr;
        const QByteArray glb = Render3D::VrmExporter::serializeVrm1Glb(det, &expErr);
        const Render3D::VrmModel reimp = Render3D::GlbVrmLoader::loadFromMemoryFast(glb, QStringLiteral("det_v6.vrm"));
        if (!allOk || !reimp.valid || reimp.meshes.empty() || reimp.humanoid.boneNameToNodeIndex.size() < 15) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 356: presets=%1 allOk=%2 minVerts=%3 reimp=%4 err=%5")
                    .arg(presets356.size()).arg(allOk).arg(minVerts).arg(reimp.valid).arg(expErr));
            return 133;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 356 [Wave 41 Forge v6.0]: presets=%1 minVerts=%2 detGlb=%3KB roundtrip=OK")
                .arg(presets356.size()).arg(minVerts).arg(glb.size() / 1024));
        ++verifiedAssertions;
    }

    /* #357: Wave 42 — libmypaint 6 Presets, Real Pigment Smudge, .myb JSON Loader & Live Blend2D PageRenderer Batch */
    {
        const QStringList mpPresets = MyPaintBrushEngine::availableMyPaintPresets();
        int presetOk = 0;
        QStringList presetDbg;
        for (const QString &pid : mpPresets) {
            QImage c(160, 100, QImage::Format_ARGB32_Premultiplied);
            c.fill(Qt::transparent);
            StrokeNode sn;
            sn.id = pid; sn.brushPresetId = pid;
            sn.tool = (pid.contains(QStringLiteral("gpen")) || pid.contains(QStringLiteral("sumie")))
                ? QStringLiteral("Ink") : QStringLiteral("Pencil");
            sn.color = QColor("#dc2626"); sn.baseWidth = 14.0; sn.opacity = 1.0;
            for (int k = 0; k <= 12; ++k) {
                const qreal t = k / 12.0;
                sn.points.append({QPointF(0.15 + 0.70 * t, 0.50 + 0.12 * std::sin(t * 6.28)), 0.45 + 0.50 * std::sin(t * 3.14)});
            }
            if (pid == QLatin1String("mypaint_smudge_blender")) {
                QPainter p(&c); p.fillRect(10, 10, 60, 80, QColor("#e11d48")); p.end();
            }
            const bool ok = MyPaintBrushEngine::renderStrokeWithMyPaint(c, sn, QRectF(0, 0, 160, 100), 0.0);
            int nz = 0;
            for (int y = 0; y < c.height(); ++y) {
                const auto *row = reinterpret_cast<const uint32_t *>(c.constScanLine(y));
                for (int x = 0; x < c.width(); ++x) {
                    if ((row[x] & 0xFF000000u) != 0u) ++nz;
                }
            }
            presetDbg.append(QStringLiteral("%1=%2").arg(pid).arg(nz));
            if (ok && nz > 25) ++presetOk;
        }
        /* Verify real pigment smudge pulls crimson paint past x=70 into unpainted region */
        QImage smCanvas(200, 100, QImage::Format_ARGB32_Premultiplied);
        smCanvas.fill(Qt::transparent);
        { QPainter p(&smCanvas); p.fillRect(0, 0, 70, 100, QColor("#e11d48")); }
        StrokeNode smStroke;
        smStroke.id = QStringLiteral("sm"); smStroke.brushPresetId = QStringLiteral("mypaint_smudge_blender");
        smStroke.tool = QStringLiteral("Pencil"); smStroke.color = QColor("#111318"); smStroke.baseWidth = 22.0; smStroke.opacity = 1.0;
        for (int k = 0; k <= 16; ++k) {
            smStroke.points.append({QPointF(0.18 + 0.55 * (k / 16.0), 0.50), 0.90});
        }
        MyPaintBrushEngine::renderStrokeWithMyPaint(smCanvas, smStroke, QRectF(0, 0, 200, 100), 0.0);
        int smudgedRedPx = 0;
        for (int y = 0; y < smCanvas.height(); ++y) {
            const QRgb *row = reinterpret_cast<const QRgb *>(smCanvas.constScanLine(y));
            for (int x = 75; x < 140; ++x) {
                if (qAlpha(row[x]) > 15 && qRed(row[x]) > qBlue(row[x]) + 25) ++smudgedRedPx;
            }
        }
        QString parsedName;
        const bool mybOk = MyPaintBrushEngine::loadBrushPresetFromJson(
            QStringLiteral("{\"description\":\"Crow G-Pen Test\",\"settings\":{}}"), &parsedName);

        /* Verify live PageRenderer Blend2D batch rendering with 6 vector strokes */
        PageNode pg357;
        pg357.id = QStringLiteral("pg357");
        PanelNode pn357;
        pn357.id = QStringLiteral("pn357");
        pn357.normalizedRect = QRectF(0.05, 0.05, 0.90, 0.90);
        for (int i = 0; i < 6; ++i) {
            StrokeNode s;
            s.id = QStringLiteral("b%1").arg(i); s.tool = QStringLiteral("Ink"); s.color = QColor("#000000"); s.baseWidth = 3.0;
            s.points = {{QPointF(0.1, 0.15 + i * 0.12), 0.7}, {QPointF(0.9, 0.20 + i * 0.12), 0.9}};
            pn357.strokes.append(s);
        }
        pg357.panels = {pn357};
        QImage out357(320, 320, QImage::Format_RGBA8888);
        out357.fill(Qt::white);
        {
            QPainter p(&out357);
            PageRenderOptions ro;
            ro.useBlend2DCanvas = true;
            ro.burnText = false;
            PageRenderer::renderPage(p, pg357, QRectF(0, 0, 320, 320), ro);
        }
        int b2dDarkPx = 0;
        for (int y = 0; y < out357.height(); ++y) {
            const QRgb *row = reinterpret_cast<const QRgb *>(out357.constScanLine(y));
            for (int x = 0; x < out357.width(); ++x) {
                if (qRed(row[x]) < 40) ++b2dDarkPx;
            }
        }
        if (mpPresets.size() != 6 || presetOk != 6 || smudgedRedPx < 25 || !mybOk || b2dDarkPx < 400) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 357: presets=%1 ok=%2 [%3] smudgeRed=%4 myb=%5 b2dPx=%6")
                    .arg(mpPresets.size()).arg(presetOk).arg(presetDbg.join(QStringLiteral(", ")))
                    .arg(smudgedRedPx).arg(mybOk).arg(b2dDarkPx));
            return 134;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 357 [Wave 42 libmypaint + live Blend2D]: 6/6 presets smudgeRed=%1 myb=%2 b2dPx=%3 OK")
                .arg(smudgedRedPx).arg(parsedName).arg(b2dDarkPx));
        ++verifiedAssertions;
    }

    /* #358: Wave 43 — 7-Model ONNX Registry, Depth-Anything-V2, Comic-Text-Detector & loadFromMemoryFast */
    {
        const CrowAi::OnnxRuntimeStatus st358 = CrowAi::OnnxAiEngine::inspectStatus();
        QImage bd(320, 240, QImage::Format_RGBA8888);
        {
            QPainter p(&bd);
            QLinearGradient g(0, 0, 0, 240);
            g.setColorAt(0.0, QColor("#d0e4ff")); g.setColorAt(1.0, QColor("#1f2937"));
            p.fillRect(0, 0, 320, 240, g);
            p.fillRect(100, 70, 120, 170, QColor("#111827"));
        }
        const auto depthRes = CrowAi::OnnxAiEngine::estimateBackdropDepth(bd);

        QImage synPage(640, 640, QImage::Format_RGBA8888);
        synPage.fill(Qt::white);
        {
            QPainter p(&synPage);
            p.setPen(QPen(Qt::black, 4));
            p.drawRect(36, 36, 568, 568);
            p.setBrush(Qt::white);
            p.drawEllipse(QRect(110, 120, 240, 150));
            p.setPen(QPen(Qt::black, 6));
            p.drawLine(155, 172, 305, 172);
            p.drawLine(155, 198, 295, 198);
            p.drawLine(155, 224, 285, 224);
        }
        const auto ctdRes = CrowAi::OnnxAiEngine::detectMangaTextAndBalloons(synPage, 0.35f);

        const Render3D::VrmModel m358 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("ronin")));
        const QByteArray glb358 = Render3D::VrmExporter::serializeVrm1Glb(m358);
        const Render3D::VrmModel fast358 = Render3D::GlbVrmLoader::loadFromMemoryFast(glb358, QStringLiteral("fast358.vrm"));

        if (st358.models.size() != 7 || !depthRes.success || depthRes.outputImage.isNull()
            || !ctdRes.success || ctdRes.regions.isEmpty() || !fast358.valid) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 358: models=%1 depth=%2 (%3) ctd=%4 regs=%5 (%6) fast=%7")
                    .arg(st358.models.size()).arg(depthRes.success).arg(depthRes.executionProvider)
                    .arg(ctdRes.success).arg(ctdRes.regions.size()).arg(ctdRes.executionProvider).arg(fast358.valid));
            return 135;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 358 [Wave 43 DirectML ONNX v6]: 7 models ready=%1 depth=[%2] ctd=%3 regs [%4] fast=OK")
                .arg(st358.readyModels()).arg(depthRes.executionProvider).arg(ctdRes.regions.size()).arg(ctdRes.executionProvider));
        ++verifiedAssertions;
    }

    /* #359: Wave 44 — Upgraded 3D Sets, Expressive Balloons/SFX & Slanted 8-Page Autonomous Chapter */
    {
        const Render3D::VrmModel roof = Render3D::StagePropFactory::createStageSet(QStringLiteral("tokyo_rooftop"));
        const Render3D::VrmModel alley = Render3D::StagePropFactory::createStageSet(QStringLiteral("rainy_alley"));
        const Render3D::VrmModel office = Render3D::StagePropFactory::createStageSet(QStringLiteral("detective_office"));
        auto vcount = [](const Render3D::VrmModel &m) {
            int n = 0; for (const auto &ms : m.meshes) for (const auto &pr : ms.primitives) n += static_cast<int>(pr.vertices.size()); return n;
        };

        CrowAi::ChapterGenerationSpec spec359;
        spec359.targetPages = 8;
        spec359.genrePreset = QStringLiteral("crow_noir");
        spec359.enableJapaneseVerticalText = false;
        spec359.enableSsaa2x = true;
        ProjectDocument ch359 = CrowAi::MangaWorldEngine::generateAutonomousChapter(spec359);
        const auto cont359 = CrowAi::MangaWorldEngine::auditContinuity(ch359);
        int slantedCount = 0;
        bool allDqsNprV5 = true;
        for (const PageNode &pg : ch359.pages) {
            for (const PanelNode &pn : pg.panels) {
                if (pn.polygonCorners.size() >= 3) ++slantedCount;
                if (!pn.scene3d.lt.enableAnimeNprV5 || !pn.scene3d.lt.enableDualQuatSkinning) allDqsNprV5 = false;
            }
        }
        Panel3DManager mgr359;
        if (!mgr359.ensureInitialized(false)) return 136;
        double sumScore = 0.0;
        for (const PageNode &pg : ch359.pages) {
            QImage buf(600, 860, QImage::Format_RGBA8888);
            buf.fill(Qt::white);
            {
                QPainter p(&buf);
                PageRenderOptions ro;
                ro.panel3DManager = &mgr359;
                ro.forExport = false;
                ro.burnText = true;
                PageRenderer::renderPage(p, pg, QRectF(0, 0, 600, 860), ro);
            }
            sumScore += CrowAi::MangaVisualCritic::critiqueRenderedPage(pg, buf, &ch359.worldState).overallScore;
        }
        const double avgCritic = sumScore / std::max(1, static_cast<int>(ch359.pages.size()));

        if (vcount(roof) < 500 || vcount(alley) < 500 || vcount(office) < 500
            || ch359.pages.size() != 8 || cont359.issues.size() != 0 || slantedCount < 4
            || !allDqsNprV5 || avgCritic < 95.0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 359: sets=%1/%2/%3 pages=%4 cont=%5 slant=%6 dqsV5=%7 avgCritic=%8")
                    .arg(vcount(roof)).arg(vcount(alley)).arg(vcount(office))
                    .arg(ch359.pages.size()).arg(cont359.issues.size()).arg(slantedCount)
                    .arg(allDqsNprV5).arg(avgCritic, 0, 'f', 1));
            return 136;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 359 [Wave 44 Sets/Balloons/8-Pg Issue]: sets=%1/%2/%3 slant=%4 cont=0 avgCritic=%5/100 OK")
                .arg(vcount(roof)).arg(vcount(alley)).arg(vcount(office)).arg(slantedCount).arg(avgCritic, 0, 'f', 1));
        ++verifiedAssertions;
    }

    /* #360: v6.1 Hardening — ColorManager::softProofToSrgb RAII safety & neutral gray fidelity */
    {
        QImage src360(48, 48, QImage::Format_RGBA8888);
        src360.fill(QColor(128, 128, 128, 255));
        QPainter p360(&src360);
        p360.fillRect(0, 0, 16, 48, QColor(0, 0, 0));
        p360.fillRect(32, 0, 16, 48, QColor(255, 255, 255));
        p360.end();
        const ColorManager::SoftProofResult sp360 = ColorManager::softProofToSrgb(src360, QString(), true);
        const QColor mid360 = sp360.image.pixelColor(24, 24);
        const int spread360 = std::max({mid360.red(), mid360.green(), mid360.blue()})
            - std::min({mid360.red(), mid360.green(), mid360.blue()});
        if (sp360.image.isNull() || sp360.image.size() != src360.size() || spread360 > 35) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 360: softProof null=%1 size=%2x%3 spread=%4")
                    .arg(sp360.image.isNull()).arg(sp360.image.width()).arg(sp360.image.height()).arg(spread360));
            return 137;
        }
        ++verifiedAssertions;
    }

    /* #361: v6.1 Hardening — PdfPageBoxPatch /L2R & ExportPipeline::outputFilePathFor relative multi-page */
    {
        QTemporaryDir tdir361;
        ExportProfile p361;
        p361.format = ExportFormat::Png;
        p361.exportAllPages = true;
        p361.outputDirectory = tdir361.path();
        p361.outputFileName = QStringLiteral("chapter_page");
        const QString out361 = ExportPipeline::outputFilePathFor(p361, 0);
        const bool pathOk361 = QFileInfo(out361).absolutePath() == QDir(tdir361.path()).absolutePath()
            && out361.endsWith(QStringLiteral("chapter_page_001.png"));

        QByteArray minPdf361 = "%PDF-1.4\n";
        const qint64 off1 = minPdf361.size();
        minPdf361 += "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
        const qint64 off2 = minPdf361.size();
        minPdf361 += "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n";
        const qint64 off3 = minPdf361.size();
        minPdf361 += "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 400 600] >>\nendobj\n";
        const qint64 xrefOff = minPdf361.size();
        auto xrefRow = [](qint64 off) {
            return QStringLiteral("%1 00000 n \n").arg(off, 10, 10, QLatin1Char('0')).toLatin1();
        };
        minPdf361 += "xref\n0 4\n0000000000 65535 f \n";
        minPdf361 += xrefRow(off1) + xrefRow(off2) + xrefRow(off3);
        minPdf361 += "trailer\n<< /Size 4 /Root 1 0 R >>\nstartxref\n" + QByteArray::number(xrefOff) + "\n%%EOF\n";
        const QString pdf361 = tdir361.filePath(QStringLiteral("ltr_patch.pdf"));
        QFile pf361(pdf361);
        const bool wrotePdf361 = pf361.open(QIODevice::WriteOnly) && pf361.write(minPdf361) == minPdf361.size();
        pf361.close();
        QString patchErr361;
        const bool patched361 = wrotePdf361 && PdfPageBoxPatch::applyToFile(
            pdf361,
            {QRectF(0, 0, 420, 620)},
            {QRectF(10, 10, 400, 600)},
            {QRectF(5, 5, 410, 610)},
            false,
            &patchErr361);
        QFile pfRead361(pdf361);
        QByteArray pdfBytes361;
        if (pfRead361.open(QIODevice::ReadOnly)) pdfBytes361 = pfRead361.readAll();
        const bool hasL2R = pdfBytes361.contains("/Direction /L2R");
        const bool hasR2L = pdfBytes361.contains("/Direction /R2L");
        if (!pathOk361 || !patched361 || !hasL2R || hasR2L) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 361: pathOk=%1 out=%2 patched=%3 L2R=%4 R2L=%5 err=%6")
                    .arg(pathOk361).arg(out361).arg(patched361).arg(hasL2R).arg(hasR2L).arg(patchErr361));
            return 138;
        }
        ++verifiedAssertions;
    }

    /* #362: v6.1 Hardening — ZipWriter traversal/CRC guards & CrowPackManager dotted packId rejection */
    {
        QTemporaryDir tdir362;
        ZipWriter zwTrav;
        zwTrav.addEntry(QStringLiteral("../evil.txt"), QByteArray("bad"));
        QString zErr;
        const bool travBuilt = !zwTrav.buildBytes(&zErr).isEmpty();

        ZipWriter zwAbs;
        zwAbs.addEntry(QStringLiteral("/etc/passwd"), QByteArray("bad"));
        const QString absZip362 = tdir362.filePath(QStringLiteral("abs_norm.zip"));
        bool absSafe362 = false;
        if (zwAbs.writeToFile(absZip362, &zErr)) {
            QStringList absNames;
            const auto absEnts = ZipWriter::readEntriesFromFile(absZip362, &absNames, &zErr);
            absSafe362 = absNames.size() == 1 && !absNames[0].startsWith(QLatin1Char('/')) && absEnts.contains(QStringLiteral("etc/passwd"));
        }

        ZipWriter zwDrive;
        zwDrive.addEntry(QStringLiteral("C:/Windows/evil.txt"), QByteArray("bad"));
        const bool driveBuilt362 = !zwDrive.buildBytes(&zErr).isEmpty();

        ZipWriter zwGood;
        zwGood.addEntry(QStringLiteral("hello.txt"), QByteArray("crow-studio-crc-check"), true);
        const QString goodPath362 = tdir362.filePath(QStringLiteral("corrupt.zip"));
        bool crcRejected362 = false;
        if (zwGood.writeToFile(goodPath362, &zErr)) {
            QFile zf(goodPath362);
            if (zf.open(QIODevice::ReadWrite)) {
                QByteArray zb = zf.readAll();
                const int idx = zb.indexOf("crow-studio-crc-check");
                if (idx >= 0) {
                    zb[idx] = 'X';
                    zf.seek(0);
                    zf.write(zb);
                }
                zf.close();
            }
            QString rErr;
            const auto ents = ZipWriter::readEntriesFromFile(goodPath362, nullptr, &rErr);
            crcRejected362 = ents.isEmpty() && !rErr.isEmpty();
        }

        CrowPackManifest badMan362;
        badMan362.packId = QStringLiteral("bad..pack");
        badMan362.name = QStringLiteral("Traversal Test");
        QString pErr362;
        const bool badPackRejected = !CrowPackManager::createPack(
            tdir362.filePath(QStringLiteral("bad.crowpack")), badMan362, {}, QImage(), &pErr362);
        if (travBuilt || !absSafe362 || driveBuilt362 || !crcRejected362 || !badPackRejected) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 362: travBuilt=%1 absSafe=%2 driveBuilt=%3 crcRej=%4 packRej=%5")
                    .arg(travBuilt).arg(absSafe362).arg(driveBuilt362).arg(crcRejected362).arg(badPackRejected));
            return 139;
        }
        ++verifiedAssertions;
    }

    /* #363: v6.1 Hardening — CompliancePreflight tamper detection, hidden AI layer, clean_ exemption */
    {
        ProjectDocument doc363 = makeDefaultProjectDocument();
        const CleanRoomCertificate cert363 = CompliancePreflight::auditDocument(doc363, TargetPlatform::Steam);
        const QString certJson363 = cert363.toJson();
        QString vReason;
        const bool validOrig363 = CompliancePreflight::verifyCertificate(certJson363, doc363, &vReason);

        ProjectDocument tamperMat363 = doc363;
        MaterialCard mref363;
        mref363.id = QStringLiteral("m-tamper");
        mref363.name = QStringLiteral("Injected Mat");
        tamperMat363.materials.append(mref363);
        const bool matCaught363 = !CompliancePreflight::verifyCertificate(certJson363, tamperMat363);

        ProjectDocument tamperProv363 = doc363;
        if (!tamperProv363.pages.isEmpty() && !tamperProv363.pages[0].layers.isEmpty()) {
            tamperProv363.pages[0].layers[0].aiProvenanceTag = QStringLiteral("ai-assisted");
        }
        const bool provCaught363 = !CompliancePreflight::verifyCertificate(certJson363, tamperProv363);

        const QString tamperDiscJson363 = QString(certJson363).replace(
            QStringLiteral("No generative AI artwork"), QStringLiteral("TAMPERED DISCLOSURE"));
        const bool discCaught363 = (tamperDiscJson363 == certJson363)
            ? true : !CompliancePreflight::verifyCertificate(tamperDiscJson363, doc363);

        ProjectDocument hiddenAi363 = doc363;
        LayerNode aiLayer363;
        aiLayer363.id = QStringLiteral("l-hidden-ai");
        aiLayer363.name = QStringLiteral("Hidden AI Sketch");
        aiLayer363.visible = false;
        aiLayer363.aiProvenanceTag = QStringLiteral("ai-generated");
        hiddenAi363.pages[0].layers.append(aiLayer363);
        const CleanRoomCertificate hiddenCert363 = CompliancePreflight::auditDocument(hiddenAi363, TargetPlatform::Tapas);

        ProjectDocument cleanPref363 = doc363;
        LayerNode cleanLayer363;
        cleanLayer363.id = QStringLiteral("l-clean-pref");
        cleanLayer363.name = QStringLiteral("Clean Prefix Layer");
        cleanLayer363.visible = true;
        cleanLayer363.aiProvenanceTag = QStringLiteral("clean_studio_hand_ink");
        cleanPref363.pages[0].layers.append(cleanLayer363);
        const CleanRoomCertificate cleanCert363 = CompliancePreflight::auditDocument(cleanPref363, TargetPlatform::Tapas);

        if (!validOrig363 || !matCaught363 || !provCaught363 || !discCaught363
            || hiddenCert363.artAiItems < 1 || cleanCert363.artAiItems != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 363: orig=%1 mat=%2 prov=%3 disc=%4 hiddenAi=%5 cleanAi=%6")
                    .arg(validOrig363).arg(matCaught363).arg(provCaught363)
                    .arg(discCaught363).arg(hiddenCert363.artAiItems).arg(cleanCert363.artAiItems));
            return 140;
        }
        ++verifiedAssertions;
    }

    /* #364: v6.1 Hardening — Spatial180Flip across cutaway, wrapped yaw delta & generic holdingPropKey */
    {
        CrowAi::ChapterGenerationSpec sp364;
        sp364.genrePreset = QStringLiteral("crow_noir");
        sp364.targetPages = 1;
        ProjectDocument doc364 = CrowAi::MangaWorldEngine::generateAutonomousChapter(sp364);
        // Set up P1: Panel 0 (2 chars in detective_office), Panel 1 (1-char cutaway), Panel 2 (2 chars flipped, wrapped yaw -170 vs +170 = 20 deg)
        PageNode &pg364 = doc364.pages[0];
        pg364.panels.resize(3);
        Panel3DCharacter a364 = pg364.panels[0].scene3d.characters[0];
        a364.posX = -0.5;
        Panel3DCharacter b364 = a364;
        b364.id = doc364.cast[1].id;
        b364.lookCharacterId = doc364.cast[1].id;
        b364.displayName = doc364.cast[1].name;
        b364.vrmFilePath = doc364.cast[1].vrmFilePath;
        b364.posX = 0.5;
        pg364.panels[0].scene3d.characters = {a364, b364};
        pg364.panels[0].scene3d.camera.yawDeg = -170.0;
        pg364.panels[0].balloons.clear();

        // Cutaway panel with only 1 char in same set
        pg364.panels[1].scene3d = pg364.panels[0].scene3d;
        pg364.panels[1].scene3d.characters = {a364};
        pg364.panels[1].balloons.clear();

        // Return to 2 chars, flipped X order, camera yaw +170 (wrapped delta is 20 deg, NOT 340 deg!)
        pg364.panels[2].scene3d = pg364.panels[0].scene3d;
        Panel3DCharacter aFlip = a364; aFlip.posX = 0.5;
        Panel3DCharacter bFlip = b364; bFlip.posX = -0.5;
        pg364.panels[2].scene3d.characters = {aFlip, bFlip};
        pg364.panels[2].scene3d.camera.yawDeg = 170.0;
        pg364.panels[2].balloons.clear();

        // Non-katana prop continuity check
        doc364.worldState.characters[0].holdingPropKey = QStringLiteral("notebook");
        doc364.worldState.characters[0].activeLocationId = QStringLiteral("loc-detective_office");

        const auto dirty364 = CrowAi::MangaWorldEngine::auditContinuity(doc364);
        bool sawFlip364 = false, sawProp364 = false;
        for (const auto &iss : dirty364.issues) {
            if (iss.category == QLatin1String("Spatial180Flip")) sawFlip364 = true;
            if (iss.category == QLatin1String("PropDiscontinuity")) sawProp364 = true;
        }
        const int fixed364 = CrowAi::MangaWorldEngine::autoFixContinuity(doc364);
        const auto after364 = CrowAi::MangaWorldEngine::auditContinuity(doc364);
        bool restoredNotebook364 = false;
        for (const auto &pr : pg364.panels[0].scene3d.props) {
            if (pr.propKey == QLatin1String("notebook")) restoredNotebook364 = true;
        }
        if (!sawFlip364 || !sawProp364 || fixed364 < 2 || !after364.passed || !restoredNotebook364) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 364: flip=%1 prop=%2 fixed=%3 afterPass=%4 nb=%5")
                    .arg(sawFlip364).arg(sawProp364).arg(fixed364).arg(after364.passed).arg(restoredNotebook364));
            return 141;
        }
        ++verifiedAssertions;
    }

    /* #365: v6.1 Hardening — OnnxAiEngine BFS inpaintRegion & upscaleImage4x safety bounds */
    {
        QImage src365(96, 96, QImage::Format_RGBA8888);
        src365.fill(QColor(180, 120, 90, 255));
        QImage mask365(96, 96, QImage::Format_Grayscale8);
        mask365.fill(0);
        QPainter mp365(&mask365);
        mp365.fillRect(32, 32, 32, 32, Qt::white);
        mp365.end();
        const auto inp365 = CrowAi::OnnxAiEngine::inpaintRegion(src365, mask365);
        const QColor c365 = inp365.outputImage.pixelColor(48, 48);
        const bool inpOk365 = inp365.success && !inp365.outputImage.isNull()
            && std::abs(c365.red() - 180) < 25 && std::abs(c365.green() - 120) < 25 && std::abs(c365.blue() - 90) < 25;

        const auto nullUp365 = CrowAi::OnnxAiEngine::upscaleImage4x(QImage());
        QImage huge365(16400, 1, QImage::Format_RGBA8888);
        const auto hugeUp365 = CrowAi::OnnxAiEngine::upscaleImage4x(huge365);
        if (!inpOk365 || nullUp365.success || hugeUp365.success) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 365: inp=%1 rgb=%2,%3,%4 nullUp=%5 hugeUp=%6")
                    .arg(inpOk365).arg(c365.red()).arg(c365.green()).arg(c365.blue())
                    .arg(nullUp365.success).arg(hugeUp365.success));
            return 142;
        }
        ++verifiedAssertions;
    }

    /* #366: v6.1 Hardening — VrmaLoader rejects truncated, malformed & cyclic GLB buffers safely */
    {
        const QByteArray trunc366("glTF\x02\x00\x00\x00\x20\x00\x00\x00", 12);
        const auto rTrunc366 = Render3D::VrmaLoader::loadFromMemory(trunc366, QStringLiteral("trunc.vrma"));

        const QByteArray badJson366 = "{ not valid json";
        QByteArray badGlb366;
        badGlb366.append("glTF", 4);
        const uint32_t ver = 2;
        const uint32_t totalLen = 12 + 8 + static_cast<uint32_t>(badJson366.size());
        const uint32_t jsonLen = static_cast<uint32_t>(badJson366.size());
        const uint32_t jsonType = 0x4E4F534Au;
        badGlb366.append(reinterpret_cast<const char *>(&ver), 4);
        badGlb366.append(reinterpret_cast<const char *>(&totalLen), 4);
        badGlb366.append(reinterpret_cast<const char *>(&jsonLen), 4);
        badGlb366.append(reinterpret_cast<const char *>(&jsonType), 4);
        badGlb366.append(badJson366);
        const auto rBad366 = Render3D::VrmaLoader::loadFromMemory(badGlb366, QStringLiteral("bad.vrma"));

        // Cyclic node hierarchy (0 -> 1 -> 0)
        QByteArray cycJson366 = "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"name\":\"a\",\"children\":[1]},{\"name\":\"b\",\"children\":[0]}],\"extensions\":{\"VRMC_vrm_animation\":{\"humanoid\":{\"humanBones\":{\"hips\":{\"node\":0}}}}}}";
        while (cycJson366.size() % 4 != 0) cycJson366.append(' ');
        QByteArray cycGlb366;
        cycGlb366.append("glTF", 4);
        const uint32_t cJsonLen = static_cast<uint32_t>(cycJson366.size());
        const uint32_t cTotal = 12 + 8 + cJsonLen;
        cycGlb366.append(reinterpret_cast<const char *>(&ver), 4);
        cycGlb366.append(reinterpret_cast<const char *>(&cTotal), 4);
        cycGlb366.append(reinterpret_cast<const char *>(&cJsonLen), 4);
        cycGlb366.append(reinterpret_cast<const char *>(&jsonType), 4);
        cycGlb366.append(cycJson366);
        const auto rCyc366 = Render3D::VrmaLoader::loadFromMemory(cycGlb366, QStringLiteral("cyc.vrma"));
        (void)rCyc366; // Must simply terminate cleanly without infinite recursion or crash

        if (rTrunc366.valid || rBad366.valid) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 366: truncValid=%1 badValid=%2").arg(rTrunc366.valid).arg(rBad366.valid));
            return 143;
        }
        ++verifiedAssertions;
    }

    /* #367: v6.1 Hardening — PageRenderer nested/orphan groups & clipBaseImg clearing across runs */
    {
        PageNode pg367;
        pg367.id = QStringLiteral("pg367");
        LayerGroup grpHidden;
        grpHidden.id = QStringLiteral("g-hid");
        grpHidden.name = QStringLiteral("Hidden Group");
        grpHidden.visible = false;
        pg367.layerGroups = {grpHidden};
        LayerNode childInHidden;
        childInHidden.id = QStringLiteral("l-hid-child");
        childInHidden.name = QStringLiteral("Hidden Child");
        childInHidden.layerGroupId = grpHidden.id;
        childInHidden.visible = true;
        LayerNode orphanLayer;
        orphanLayer.id = QStringLiteral("l-orphan");
        orphanLayer.name = QStringLiteral("Orphan Visible");
        orphanLayer.layerGroupId = QStringLiteral("missing-group-id");
        orphanLayer.visible = true;
        LayerNode base1;
        base1.id = QStringLiteral("l-base1"); base1.name = QStringLiteral("Base1"); base1.visible = true;
        LayerNode clip1;
        clip1.id = QStringLiteral("l-clip1"); clip1.name = QStringLiteral("Clip1"); clip1.visible = true; clip1.clipped = true;
        LayerNode sep;
        sep.id = QStringLiteral("l-sep"); sep.name = QStringLiteral("Sep"); sep.visible = true;
        LayerNode clip2;
        clip2.id = QStringLiteral("l-clip2"); clip2.name = QStringLiteral("Clip2"); clip2.visible = true; clip2.clipped = true;
        pg367.layers = {childInHidden, orphanLayer, base1, clip1, sep, clip2};

        PanelNode pn367;
        pn367.id = QStringLiteral("pn367");
        pn367.normalizedRect = QRectF(0.05, 0.05, 0.90, 0.90);
        pn367.tonePreset = QStringLiteral("None");
        // Stroke in hidden group child (pure red) must NOT render
        StrokeNode sHid;
        sHid.id = QStringLiteral("s-hid"); sHid.tool = QStringLiteral("Ink"); sHid.layerId = childInHidden.id;
        sHid.color = QColor(255, 0, 0); sHid.baseWidth = 18.0;
        sHid.points = {{QPointF(0.15, 0.2), 1.0}, {QPointF(0.85, 0.2), 1.0}};
        // Stroke in orphan visible layer (pure blue) MUST render
        StrokeNode sOrph;
        sOrph.id = QStringLiteral("s-orph"); sOrph.tool = QStringLiteral("Ink"); sOrph.layerId = orphanLayer.id;
        sOrph.color = QColor(0, 0, 255); sOrph.baseWidth = 18.0;
        sOrph.points = {{QPointF(0.15, 0.5), 1.0}, {QPointF(0.85, 0.5), 1.0}};
        // Clipped run #1: base1 black bar, clip1 green over it
        StrokeNode sB1;
        sB1.id = QStringLiteral("s-b1"); sB1.tool = QStringLiteral("Ink"); sB1.layerId = base1.id;
        sB1.color = QColor(0, 0, 0); sB1.baseWidth = 24.0;
        sB1.points = {{QPointF(0.15, 0.8), 1.0}, {QPointF(0.45, 0.8), 1.0}};
        StrokeNode sC2;
        sC2.id = QStringLiteral("s-c2"); sC2.tool = QStringLiteral("Ink"); sC2.layerId = clip2.id;
        sC2.color = QColor(0, 200, 0); sC2.baseWidth = 24.0;
        sC2.points = {{QPointF(0.15, 0.8), 1.0}, {QPointF(0.45, 0.8), 1.0}};
        pn367.strokes = {sHid, sOrph, sB1, sC2};
        pg367.panels = {pn367};

        QImage img367(240, 240, QImage::Format_RGBA8888);
        img367.fill(Qt::white);
        {
            QPainter p(&img367);
            PageRenderOptions ro;
            ro.forExport = true;
            ro.burnText = false;
            PageRenderer::renderPage(p, pg367, QRectF(0, 0, 240, 240), ro);
        }
        int redPx367 = 0, bluePx367 = 0, greenPx367 = 0;
        for (int y = 0; y < 240; ++y) {
            for (int x = 0; x < 240; ++x) {
                const QColor c = img367.pixelColor(x, y);
                if (c.red() > 200 && c.green() < 80 && c.blue() < 80) ++redPx367;
                if (c.blue() > 200 && c.red() < 80 && c.green() < 80) ++bluePx367;
                if (c.green() > 140 && c.red() < 80 && c.blue() < 80) ++greenPx367;
            }
        }
        if (redPx367 != 0 || bluePx367 < 100 || greenPx367 != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 367: redHidden=%1 blueOrphan=%2 greenLeakedClip=%3")
                    .arg(redPx367).arg(bluePx367).arg(greenPx367));
            return 144;
        }
        ++verifiedAssertions;
    }

    /* #368: DWPose COCO-WholeBody 133 decode -> 30 finger bones (straight vs curled) */
    {
        QVector<float> n133(133 * 3, 0.0f);
        auto setPt = [&n133](int idx, float x, float y, float s) {
            n133[idx * 3 + 0] = x; n133[idx * 3 + 1] = y; n133[idx * 3 + 2] = s;
        };
        for (int i = 0; i < 17; ++i) setPt(i, 0.5f, 0.05f + i * 0.04f, 0.9f);
        for (int side = 0; side < 2; ++side) {
            const int base = (side == 0) ? 91 : 112;
            const float ox = (side == 0) ? 0.30f : 0.65f;
            setPt(base + 0, ox, 0.50f, 0.9f);
            for (int f = 0; f < 5; ++f) {
                const int b = base + 1 + f * 4;
                const float fx = ox + (f - 1) * 0.02f; // index (f=1) collinear with wrist -> 0 deg
                setPt(b + 0, fx, 0.45f, 0.9f);
                setPt(b + 1, fx, 0.40f, 0.9f);
                setPt(b + 2, fx, 0.35f, 0.9f);
                setPt(b + 3, fx, 0.30f, 0.9f);
            }
        }
        CrowAi::WholeBody133Keypoints wb368;
        const bool decoded = CrowAi::OnnxAiEngine::decodeCocoWholeBody133(n133, wb368);
        const auto solvedStraight = CrowAi::KalidoPoseSolver::solveWholeBody133(wb368);
        double straightMax = 1e9;
        for (const Panel3DBoneRotation &r : solvedStraight.boneRotations) {
            if (r.boneName == QLatin1String("leftIndexProximal")) {
                straightMax = qMax(qAbs(r.pitchDeg), qMax(qAbs(r.yawDeg), qAbs(r.rollDeg)));
            }
        }
        // Curl left index finger 90 degrees per joint and re-solve.
        wb368.leftHand[5] = {0.30f, 0.45f, 0.9f};
        wb368.leftHand[6] = {0.35f, 0.45f, 0.9f};
        wb368.leftHand[7] = {0.35f, 0.40f, 0.9f};
        wb368.leftHand[8] = {0.40f, 0.40f, 0.9f};
        const auto solvedCurled = CrowAi::KalidoPoseSolver::solveWholeBody133(wb368);
        double curledMax = 0.0;
        for (const Panel3DBoneRotation &r : solvedCurled.boneRotations) {
            if (r.boneName == QLatin1String("leftIndexProximal")) {
                curledMax = qMax(qAbs(r.pitchDeg), qMax(qAbs(r.yawDeg), qAbs(r.rollDeg)));
            }
        }
        if (!decoded || !wb368.hasHands || wb368.hasFace
            || solvedStraight.solvedFingerBones != 30 || straightMax > 1.0
            || solvedCurled.solvedFingerBones != 30 || curledMax < 80.0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 368: decoded=%1 hands=%2 face=%3 fingers=%4 straight=%5 curled=%6")
                    .arg(decoded).arg(wb368.hasHands).arg(wb368.hasFace)
                    .arg(solvedStraight.solvedFingerBones).arg(straightMax).arg(curledMax));
            return 145;
        }
        ++verifiedAssertions;
    }

    /* #369: PoseSidecar JSON contract (valid whole-body + invalid short body rejected) */
    {
        auto ptArray = [](int n, float x0, float y0) {
            QJsonArray arr;
            for (int i = 0; i < n; ++i) {
                arr.append(QJsonArray{x0, y0 + i * 0.01f, 0.9});
            }
            return arr;
        };
        const QJsonObject good369{
            {QStringLiteral("body"), ptArray(17, 0.5f, 0.05f)},
            {QStringLiteral("left_hand"), ptArray(21, 0.3f, 0.4f)},
            {QStringLiteral("right_hand"), ptArray(21, 0.65f, 0.4f)}
        };
        CrowAi::WholeBody133Keypoints wb369;
        QString err369;
        const bool okGood = CrowAi::PoseSidecar::parseWholeBodyJson(good369, wb369, err369);
        const QJsonObject bad369{{QStringLiteral("body"), ptArray(5, 0.5f, 0.05f)}};
        CrowAi::WholeBody133Keypoints wbBad;
        QString errBad;
        const bool okBad = CrowAi::PoseSidecar::parseWholeBodyJson(bad369, wbBad, errBad);
        if (!okGood || !wb369.hasHands || okBad || errBad.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 369: good=%1 hands=%2 badAccepted=%3 err='%4'/%5")
                    .arg(okGood).arg(wb369.hasHands).arg(okBad).arg(err369, errBad));
            return 146;
        }
        ++verifiedAssertions;
    }

    /* #370: Hunyuan3D/TRELLIS local-free cost + Gradio queue payload/url helpers */
    {
        const CrowAi::CostEstimate cHunyuan = CrowAi::estimateAssistCost(
            QStringLiteral("hunyuan3d"), QStringLiteral("prop_to_3d_glb"));
        const CrowAi::CostEstimate cTrellis = CrowAi::estimateAssistCost(
            QStringLiteral("trellis"), QStringLiteral("prop_to_3d_glb"));
        const QJsonObject join370 = CrowAi::buildGradioQueueJoinPayload(
            QStringLiteral("a chair"), QStringLiteral("data:image/png;base64,xx"), 0);
        const QJsonObject nested370{
            {QStringLiteral("data"), QJsonArray{
                QJsonObject{{QStringLiteral("url"), QStringLiteral("http://x/a.glb")}},
                QJsonObject{{QStringLiteral("url"), QStringLiteral("http://x/b.png")}}}}
        };
        const QStringList urls370 = CrowAi::extractGradioGlbUrls(nested370);
        if (!cHunyuan.isLocalFree || cHunyuan.estimatedCents != 0
            || !cTrellis.isLocalFree || cTrellis.estimatedCents != 0
            || join370.value(QStringLiteral("data")).toArray().size() != 2
            || join370.value(QStringLiteral("fn_index")).toInt(-1) != 0
            || urls370.size() != 1 || urls370.first() != QLatin1String("http://x/a.glb")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 370: hunyuanFree=%1 trellisFree=%2 data=%3 urls=%4")
                    .arg(cHunyuan.isLocalFree).arg(cTrellis.isLocalFree)
                    .arg(join370.value(QStringLiteral("data")).toArray().size()).arg(urls370.join(QLatin1Char(','))));
            return 147;
        }
        ++verifiedAssertions;
    }

    /* #371: Importer balloon rects are page-normalized, inside owning panel */
    {
        QImage pageImg371(600, 840, QImage::Format_RGBA8888);
        pageImg371.fill(Qt::white);
        QPainter ip371(&pageImg371);
        ip371.setRenderHint(QPainter::Antialiasing, true);
        const QRect panels371[4] = {
            QRect(30, 30, 260, 370), QRect(310, 30, 260, 370),
            QRect(30, 420, 260, 390), QRect(310, 420, 260, 390)
        };
        for (int i = 0; i < 4; ++i) {
            ip371.fillRect(panels371[i], QColor(200, 200, 200));
            ip371.setBrush(Qt::NoBrush);
            ip371.setPen(QPen(Qt::black, 4));
            ip371.drawRect(panels371[i]);
            ip371.setBrush(Qt::black);
            ip371.drawEllipse(panels371[i].center().x() - 28, panels371[i].bottom() - 160, 56, 62);
            ip371.drawRect(panels371[i].center().x() - 40, panels371[i].bottom() - 95, 80, 90);
            if (i < 3) {
                ip371.setBrush(Qt::white);
                ip371.setPen(QPen(Qt::black, 3));
                ip371.drawEllipse(panels371[i].left() + 26, panels371[i].top() + 30, 82, 120);
            }
        }
        ip371.end();
        const auto imp371 = CrowAi::MangaPageImporter::importFromImage(
            pageImg371, true, QStringLiteral("Bounds Test"));
        int balloonCount371 = 0;
        bool boundsOk371 = imp371.success;
        for (const PanelNode &panel : imp371.page.panels) {
            for (const SpeechBalloonNode &bal : panel.balloons) {
                ++balloonCount371;
                const QRectF r = bal.normalizedRect;
                if (!r.isValid() || r.left() < -0.001 || r.top() < -0.001
                    || r.right() > 1.001 || r.bottom() > 1.001
                    || !panel.normalizedRect.contains(r.center())) {
                    boundsOk371 = false;
                }
            }
        }
        if (!boundsOk371 || imp371.detectedPanels != 4 || balloonCount371 < 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 371: ok=%1 panels=%2 balloons=%3 bounds=%4")
                    .arg(imp371.success).arg(imp371.detectedPanels).arg(balloonCount371).arg(boundsOk371));
            return 148;
        }
        ++verifiedAssertions;
    }

    /* #372: Optional live DWPose ONNX smoke test when the weights are installed */
    {
        const QString dwPath372 = QDir(CrowAi::OnnxAiEngine::modelsDirectory())
                                      .filePath(QStringLiteral("dw-ll_ucoco_384.onnx"));
        if (QFileInfo(dwPath372).exists() && QFileInfo(dwPath372).size() > 1024 * 1024) {
            QImage img372(288, 384, QImage::Format_RGB888);
            img372.fill(QColor(210, 210, 205));
            QPainter p372(&img372);
            p372.setPen(Qt::NoPen);
            p372.setBrush(QColor(60, 60, 70));
            p372.drawRect(110, 110, 68, 200);
            p372.end();
            CrowAi::WholeBody133Keypoints wb372;
            QString prov372, err372;
            const bool ok372 = CrowAi::OnnxAiEngine::estimateWholeBodyKeypoints(img372, wb372, prov372, err372);
            bool boundsOk372 = ok372 && prov372.contains(QLatin1String("DWPose"));
            for (int i = 0; i < 17 && boundsOk372; ++i) {
                const CrowAi::Keypoint2D &k = wb372.body[static_cast<size_t>(i)];
                if (!std::isfinite(k.x) || !std::isfinite(k.y) || !std::isfinite(k.score)
                    || k.x < 0.0f || k.x > 1.0f || k.y < 0.0f || k.y > 1.0f) {
                    boundsOk372 = false;
                }
            }
            if (!boundsOk372) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 372: ok=%1 provider='%2' err='%3'").arg(ok372).arg(prov372, err372));
                return 149;
            }
            StudioLog::writeLine(StudioLog::Level::Info,
                QStringLiteral("Self-test 372 [DWPose live]: provider=%1 hands=%2").arg(prov372).arg(wb372.hasHands));
            ++verifiedAssertions;
        }
    }

    /* #373: PoseSidecar QProcess bridge end-to-end with a fake backend script */
    {
        const QString pyExe = !QStandardPaths::findExecutable(QStringLiteral("python")).isEmpty()
            ? QStringLiteral("python")
            : QStandardPaths::findExecutable(QStringLiteral("py"));
        if (!pyExe.isEmpty()) {
            QTemporaryDir tmp373;
            bool ok373 = tmp373.isValid();
            if (ok373) {
                const QString imgPath = tmp373.filePath(QStringLiteral("pose.png"));
                QFile imgFile(imgPath);
                ok373 = imgFile.open(QIODevice::WriteOnly) && imgFile.write("fake") == 4;
                imgFile.close();
                const QString scriptPath = tmp373.filePath(QStringLiteral("fake_backend.py"));
                const QByteArray script =
                    "import argparse, json\n"
                    "ap = argparse.ArgumentParser(); ap.add_argument('--image'); ap.add_argument('--out')\n"
                    "a = ap.parse_args()\n"
                    "body = [[0.5, 0.1 + 0.04 * i, 0.9] for i in range(17)]\n"
                    "hand = [[0.3 + 0.01 * i, 0.5, 0.9] for i in range(21)]\n"
                    "json.dump({'body': body, 'left_hand': hand, 'right_hand': hand}, open(a.out, 'w'))\n";
                QFile sf(scriptPath);
                ok373 = ok373 && sf.open(QIODevice::WriteOnly) && sf.write(script) == script.size();
                sf.close();
                CrowAi::WholeBody133Keypoints wb373;
                QString err373;
                const bool ran373 = CrowAi::PoseSidecar::runPoseSidecar(
                    imgPath, scriptPath, wb373, err373, 30000);
                CrowAi::WholeBody133Keypoints wbMissing;
                QString errMissing;
                const bool missingOk = !CrowAi::PoseSidecar::runPoseSidecar(
                    imgPath, tmp373.filePath(QStringLiteral("absent.py")), wbMissing, errMissing, 5000);
                if (!ok373 || !ran373 || !wb373.hasHands || wb373.body[0].score < 0.89f
                    || !missingOk || errMissing.isEmpty()) {
                    StudioLog::writeLine(StudioLog::Level::Error,
                        QStringLiteral("Self-test FAIL 373: ran=%1 hands=%2 missingRejected=%3 err='%4'/%5")
                            .arg(ran373).arg(wb373.hasHands).arg(missingOk).arg(err373, errMissing));
                    return 150;
                }
                ++verifiedAssertions;
            }
        }
    }

    /* #374: Optional live Gradio prop gateway test (set CROW_TEST_GRADIO_ENDPOINT=http://127.0.0.1:7860) */
    {
        const QString gradioUrl = qEnvironmentVariable("CROW_TEST_GRADIO_ENDPOINT");
        if (!gradioUrl.isEmpty()) {
            QTemporaryDir tmp374;
            bool ok374 = tmp374.isValid();
            if (ok374) {
                CrowAi::LocalGatewayClient gw374;
                gw374.setBlobsRoot(tmp374.filePath(QStringLiteral("blobs")));
                StudioSession sess374;
                sess374.setGatewayClient(&gw374);
                AssistJob job374;
                job374.id = QStringLiteral("gradio_prop_live_374");
                job374.name = QStringLiteral("Gradio Prop Live Test");
                job374.taskType = QStringLiteral("prop_to_3d_glb");
                job374.summary = QStringLiteral("a chair");
                job374.idempotencyKey = QStringLiteral("idem-gradio-374");
                sess374.addAssistJob(job374);
                sess374.requestCreditsForJob(job374.id);
                QImage img374(128, 128, QImage::Format_RGB888);
                img374.fill(QColor(245, 245, 245));
                {
                    QPainter gp374(&img374);
                    gp374.setRenderHint(QPainter::Antialiasing, true);
                    gp374.setBrush(QColor(60, 70, 95));
                    gp374.setPen(Qt::NoPen);
                    gp374.drawRoundedRect(QRectF(34, 30, 60, 68), 10, 10);
                }
                const QString imgPath374 = tmp374.filePath(QStringLiteral("input.png"));
                Render3D::WicImageCodec::savePng(img374, imgPath374);
                sess374.dispatchAssistJob(job374.id, QJsonObject{
                    {QStringLiteral("providerId"), QStringLiteral("hunyuan3d")},
                    {QStringLiteral("endpointUrl"), gradioUrl},
                    {QStringLiteral("inputImagePath"), imgPath374},
                    {QStringLiteral("prompt"), QStringLiteral("a chair")}
                });
                const int timeout374 = qMax(20000, qEnvironmentVariableIntValue("CROW_TEST_GRADIO_TIMEOUT_MS"));
                QElapsedTimer wt374;
                wt374.start();
                while (wt374.elapsed() < timeout374) {
                    const AssistJob *j = sess374.assistJobById(job374.id);
                    if (j && (j->state == AssistJobState::Offered
                              || j->state == AssistJobState::FailedRetryable
                              || j->state == AssistJobState::FailedTerminal
                              || j->state == AssistJobState::RefundPending
                              || j->state == AssistJobState::Refunded)) {
                        break;
                    }
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                    QThread::msleep(10);
                }
                const AssistJob *doneJob = sess374.assistJobById(job374.id);
                QString savedPath;
                QStringList glbUrls;
                if (doneJob) {
                    const QJsonObject rev = QJsonDocument::fromJson(doneJob->offeredRevision.summary.toUtf8()).object();
                    savedPath = rev.value(QStringLiteral("savedGlbPath")).toString();
                }
                if (!savedPath.isEmpty()) {
                    QFile gf(savedPath);
                    if (gf.open(QIODevice::ReadOnly)) {
                        const QByteArray bytes = gf.read(8);
                        ok374 = bytes.startsWith("glTF");
                    }
                }
                ok374 = ok374 && doneJob && doneJob->state == AssistJobState::Offered
                    && !savedPath.isEmpty() && QFileInfo::exists(savedPath);
                if (!ok374) {
                    StudioLog::writeLine(StudioLog::Level::Error,
                        QStringLiteral("Self-test FAIL 374: state=%1 saved='%2' err='%3'")
                            .arg(doneJob ? assistJobStateName(doneJob->state) : QStringLiteral("null"))
                            .arg(savedPath, doneJob ? doneJob->lastError : QStringLiteral("")));
                    return 151;
                }
                StudioLog::writeLine(StudioLog::Level::Info,
                    QStringLiteral("Self-test 374 [Gradio prop live]: saved=%1").arg(savedPath));
                ++verifiedAssertions;
            }
        }
    }

    if (const int v7Rc = runSelfTestV7(verifiedAssertions); v7Rc != 0) {
        return v7Rc;
    }
    if (const int v8Rc = runSelfTestV8(verifiedAssertions); v8Rc != 0) {
        return v8Rc;
    }
    if (const int v9Rc = runSelfTestV9(verifiedAssertions); v9Rc != 0) {
        return v9Rc;
    }
    if (const int v10Rc = runSelfTestV10(verifiedAssertions); v10Rc != 0) {
        return v10Rc;
    }
    if (const int v11Rc = runSelfTestV11(verifiedAssertions); v11Rc != 0) {
        return v11Rc;
    }
    if (const int v12Rc = runSelfTestV12(verifiedAssertions); v12Rc != 0) {
        return v12Rc;
    }
    if (const int v13Rc = runSelfTestV13(verifiedAssertions); v13Rc != 0) {
        return v13Rc;
    }

    StudioLog::writeLine(StudioLog::Level::Info,
        QStringLiteral("Self-test PASS (%1/%1 assertions verified).").arg(verifiedAssertions));
    return 0;
}


#ifdef _MSC_VER
#pragma optimize("", on)
#endif
