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

static LayerNode mkTestLayer(const QString &id, const QString &name)
{
    LayerNode l;
    l.id = id;
    l.name = name;
    l.visible = true;
    l.opacity = 1.0;
    l.blendMode = LayerBlendMode::Normal;
    return l;
}

static StrokeNode mkTestStroke(const QString &layerId, const QString &layerName, QPointF p0, QPointF p1, qreal wPx, QColor col)
{
    StrokeNode st;
    st.id = QStringLiteral("t-st-") + layerId;
    st.tool = QStringLiteral("Ink");
    st.layerId = layerId;
    st.layerName = layerName;
    st.coordSpace = QStringLiteral("panelNorm");
    st.baseWidth = wPx;
    st.widthMm = 0.0;
    st.color = col;
    st.points.append(StrokePoint(p0, 1.0));
    st.points.append(StrokePoint(p1, 1.0));
    st.normalizedRect = QRectF(p0, p1).normalized();
    return st;
}

static int runSelfTestPart1b_A(int &verifiedAssertions)
{
    /* 271: Wave 10 — Complete persistence round-trip (no silent field loss on save/load) */
    {
        ProjectDocument doc = makeCrowStudioStarterDocument();
        if (doc.pages.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 271: starter document has no pages.");
            return 71;
        }
        PageNode &pg = doc.pages[0];
        if (pg.layers.isEmpty()) {
            LayerNode seed;
            seed.name = QStringLiteral("Ink Layer");
            pg.layers.append(seed);
        }
        pg.layers[0].name = QStringLiteral("Hero Ink");
        pg.layers[0].visible = false;
        pg.layers[0].opacity = 0.37;
        pg.layers[0].blendMode = LayerBlendMode::Multiply;
        pg.layers[0].locked = true;
        pg.layers[0].groupName = QStringLiteral("Ink Group");
        pg.layers[0].sortOrder = 9;

        if (pg.panels.isEmpty() || pg.panels[0].strokes.isEmpty()) {
            StrokeNode seedStroke;
            seedStroke.id = QStringLiteral("s-roundtrip");
            seedStroke.tool = QStringLiteral("Ink");
            seedStroke.layerName = QStringLiteral("Hero Ink");
            seedStroke.baseWidth = 2.5;
            seedStroke.points.append(StrokePoint(QPointF(0.2, 0.3), 0.8));
            seedStroke.points.append(StrokePoint(QPointF(0.6, 0.5), 0.9));
            if (pg.panels.isEmpty()) {
                PanelNode p;
                p.id = QStringLiteral("p-rt");
                p.normalizedRect = QRectF(0.1, 0.1, 0.8, 0.4);
                pg.panels.append(p);
            }
            pg.panels[0].strokes.append(seedStroke);
        }
        StrokeNode &st = pg.panels[0].strokes[0];
        st.pressureCurve = 2.35;
        st.normalizedRect = QRectF(0.11, 0.12, 0.2, 0.1);

        doc.view.showGrid = true;
        doc.view.gridSpacing = 0.075;
        doc.view.snapToGrid = true;
        doc.view.snapToPanels = false;
        doc.view.snapToGuides = false;
        doc.view.canvasRotation = 42.0;
        doc.view.canvasFlippedH = true;
        doc.view.canvasFlippedV = true;

        BrushPreset customBrush;
        customBrush.id = QStringLiteral("custom-gpen");
        customBrush.name = QStringLiteral("Custom G-Pen Elite");
        customBrush.tool = QStringLiteral("Ink");
        customBrush.baseWidth = 4.5;
        customBrush.minWidth = 0.8;
        customBrush.maxWidth = 9.0;
        customBrush.opacity = 0.88;
        customBrush.pressureCurve = 1.8;
        customBrush.color = QColor("#123456");
        doc.toolState.brushPresets.append(customBrush);
        doc.toolState.activeBrushPresetIndex = static_cast<int>(doc.toolState.brushPresets.size()) - 1;
        doc.toolState.fillConfig.color = QColor("#ab12cd");
        doc.toolState.fillConfig.tolerance = 0.33;

        ExportProfile prof;
        prof.id = QStringLiteral("exp-elite");
        prof.name = QStringLiteral("Print 1200 CMYK");
        prof.format = ExportFormat::Tiff;
        prof.colorMode = ColorMode::Cmyk;
        prof.dpi = 1200;
        prof.colorProfile = QStringLiteral("JapanColor");
        prof.trimMarginMm = 4.0;
        prof.bleedMarginMm = 5.0;
        prof.safeMarginMm = 6.0;
        prof.exportAllPages = false;
        prof.selectedPageIndices = {1, 3};
        prof.outputDirectory = QStringLiteral("D:/tmp/exports");
        doc.exportProfiles = {prof};

        const ProjectDocument rtRestored = deserializeDocument(serializeDocument(doc));
        const PageNode &rpg = rtRestored.pages[0];
        LayerNode rl;
        bool foundHeroLayer = false;
        for (const LayerNode &candidate : rpg.layers) {
            if (candidate.name == QStringLiteral("Hero Ink")) { rl = candidate; foundHeroLayer = true; break; }
        }
        if (!foundHeroLayer || rl.name != QStringLiteral("Hero Ink") || rl.visible != false
            || qAbs(rl.opacity - 0.37) > 1e-6 || rl.blendMode != LayerBlendMode::Multiply
            || rl.locked != true || rl.groupName != QStringLiteral("Ink Group") || rl.sortOrder != 9) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 271a: Layer fields dropped on round-trip (opacity=%1 blend=%2 locked=%3 group=%4).")
                    .arg(rl.opacity).arg(static_cast<int>(rl.blendMode)).arg(rl.locked).arg(rl.groupName));
            return 71;
        }
        const StrokeNode &rst = rpg.panels[0].strokes[0];
        if (qAbs(rst.pressureCurve - 2.35) > 1e-6
            || qAbs(rst.normalizedRect.x() - 0.11) > 1e-6
            || qAbs(rst.normalizedRect.width() - 0.2) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 271b: Stroke pressureCurve/normalizedRect lost (pc=%1 rect.x=%2).")
                    .arg(rst.pressureCurve).arg(rst.normalizedRect.x()));
            return 71;
        }
        if (!rtRestored.view.showGrid || qAbs(rtRestored.view.gridSpacing - 0.075) > 1e-6
            || !rtRestored.view.snapToGrid || rtRestored.view.snapToPanels || rtRestored.view.snapToGuides
            || qAbs(rtRestored.view.canvasRotation - 42.0) > 1e-6
            || !rtRestored.view.canvasFlippedH || !rtRestored.view.canvasFlippedV) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 271c: ViewState grid/snap/rotation/flip lost on round-trip.");
            return 71;
        }
        if (rtRestored.toolState.brushPresets.size() != doc.toolState.brushPresets.size()
            || rtRestored.toolState.activeBrushPresetIndex != doc.toolState.activeBrushPresetIndex
            || rtRestored.toolState.brushPresets.last().name != QStringLiteral("Custom G-Pen Elite")
            || qAbs(rtRestored.toolState.brushPresets.last().opacity - 0.88) > 1e-6
            || rtRestored.toolState.brushPresets.last().color != QColor("#123456")
            || qAbs(rtRestored.toolState.fillConfig.tolerance - 0.33) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 271d: Brush presets / fill config lost on round-trip.");
            return 71;
        }
        if (rtRestored.exportProfiles.size() != 1
            || rtRestored.exportProfiles[0].id != QStringLiteral("exp-elite")
            || rtRestored.exportProfiles[0].format != ExportFormat::Tiff
            || rtRestored.exportProfiles[0].colorMode != ColorMode::Cmyk
            || rtRestored.exportProfiles[0].dpi != 1200
            || rtRestored.exportProfiles[0].exportAllPages != false
            || rtRestored.exportProfiles[0].selectedPageIndices != QList<int>({1, 3})) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 271e: exportProfiles lost or mismatched on round-trip.");
            return 71;
        }

        const QJsonObject j = serializeDocument(doc);
        const QJsonArray layersArr = j["pages"].toArray()[0].toObject()["layers"].toArray();
        if (j["schemaVersion"].toInt(0) != 2 || !j["pageSpec"].isObject()
            || layersArr[0].toObject()["id"].toString().isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 271f: schemaVersion=2, pageSpec, or layer.id missing from serialized JSON.");
            return 71;
        }
        ++verifiedAssertions;

    }

    /* 272: Wave 10 — Legacy v1 JSON migration (stroke coord space + layer IDs, no data destruction) */
    {
        QJsonObject panelObj{
            {QStringLiteral("id"), QStringLiteral("legacy-p1")},
            {QStringLiteral("label"), QStringLiteral("P1")},
            {QStringLiteral("x"), 0.2}, {QStringLiteral("y"), 0.2},
            {QStringLiteral("width"), 0.5}, {QStringLiteral("height"), 0.4}
        };
        QJsonObject s1{
            {QStringLiteral("id"), QStringLiteral("leg-s1")},
            {QStringLiteral("tool"), QStringLiteral("Ink")},
            {QStringLiteral("layerName"), QStringLiteral("Legacy Ink")},
            {QStringLiteral("color"), QStringLiteral("#ff101010")},
            {QStringLiteral("baseWidth"), 3.0},
            {QStringLiteral("points"), QJsonArray{QJsonObject{
                {QStringLiteral("x"), 0.3}, {QStringLiteral("y"), 0.4}, {QStringLiteral("pressure"), 0.7}
            }}}
        };
        panelObj[QStringLiteral("strokes")] = QJsonArray{s1};
        QJsonObject pageObj{
            {QStringLiteral("id"), QStringLiteral("legacy-page")},
            {QStringLiteral("title"), QStringLiteral("Legacy Page")},
            {QStringLiteral("panels"), QJsonArray{panelObj}},
            {QStringLiteral("layers"), QJsonArray{QJsonObject{
                {QStringLiteral("name"), QStringLiteral("Legacy Ink")}, {QStringLiteral("visible"), true}
            }}}
        };
        QJsonObject root{
            {QStringLiteral("title"), QStringLiteral("Legacy Migration")},
            {QStringLiteral("pages"), QJsonArray{pageObj}}
        };
        const ProjectDocument migrated = deserializeDocument(root);
        const QJsonObject outJson = serializeDocument(migrated);
        if (outJson["schemaVersion"].toInt(0) != 2) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 272a: migrated schemaVersion is not 2.");
            return 72;
        }
        const PanelNode &mp = migrated.pages[0].panels[0];
        if (mp.strokes.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 272b: legacy stroke missing after migration.");
            return 72;
        }
        /* Legacy point was page-normalized (0.30, 0.40); panel is x=0.2..0.7, y=0.2..0.6.
         * Canonical panel-local normalized point must be ((0.3-0.2)/0.5, (0.4-0.2)/0.4) = (0.2, 0.5). */
        const QPointF lp = mp.strokes[0].points[0].position;
        const QJsonObject outStroke = outJson["pages"].toArray()[0].toObject()["panels"].toArray()[0]
            .toObject()["strokes"].toArray()[0].toObject();
        if (qAbs(lp.x() - 0.2) > 1e-5 || qAbs(lp.y() - 0.5) > 1e-5
            || outStroke["coordSpace"].toString() != QStringLiteral("panelNorm")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 272c: legacy stroke not converted to panel-local norm (got %1,%2 space=%3).")
                    .arg(lp.x()).arg(lp.y()).arg(outStroke["coordSpace"].toString()));
            return 72;
        }
        if (outJson["pages"].toArray()[0].toObject()["layers"].toArray()[0].toObject()["id"].toString().isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 272d: migrated layer has empty id.");
            return 72;
        }
        ++verifiedAssertions;

    }

    /* 273: Wave 10 — Atomic overwrite via QSaveFile + corruption quarantine (never overwrite corrupt file with starter) */
    {
        QTemporaryDir tmpDir;
        if (!tmpDir.isValid()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 273: temporary dir creation failed.");
            return 73;
        }
        ProjectStore store273(tmpDir.path());
        ProjectDocument d1 = makeDefaultProjectDocument();
        d1.title = QStringLiteral("Atomic Title Long Value 1234567890");
        d1.pages[0].layers[0].opacity = 0.42;
        QString err;
        if (!store273.saveStudioSession(d1, 0, 0, &err)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 273a: initial save failed (%1).").arg(err));
            return 73;
        }
        ProjectDocument d2 = d1;
        d2.title = QStringLiteral("Short");
        d2.pages[0].layers[0].opacity = 0.77;
        if (!store273.saveStudioSession(d2, 0, 0, &err)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 273b: overwrite save failed (%1).").arg(err));
            return 73;
        }
        const StudioBootstrapState loaded = store273.ensureStudioSession();
        if (loaded.document.title != QStringLiteral("Short")
            || loaded.document.pages[0].layers[0].name != d2.pages[0].layers[0].name
            || qAbs(loaded.document.pages[0].layers[0].opacity - 0.77) > 1e-6
            || loaded.recoveredCorruptSession) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 273c: atomic overwrite round-trip mismatch (title=%1 opacity=%2).")
                    .arg(loaded.document.title).arg(loaded.document.pages[0].layers[0].opacity));
            return 73;
        }

        const QByteArray corruptBytes("{broken json not utf8 json object");
        QFile cf(store273.sessionPath());
        if (!cf.open(QIODevice::WriteOnly | QIODevice::Truncate) || cf.write(corruptBytes) != corruptBytes.size()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 273d: failed writing corrupt fixture.");
            return 73;
        }
        cf.close();

        const StudioBootstrapState recovered = store273.ensureStudioSession();
        QDir rootDir(tmpDir.path());
        const QStringList backups = rootDir.entryList(QStringList() << QStringLiteral("studio-session.corrupt-*"), QDir::Files);
        const bool originalNotOverwritten = !QFileInfo::exists(store273.sessionPath());
        bool backupMatches = false;
        for (const QString &bname : backups) {
            QFile bf(rootDir.filePath(bname));
            if (bf.open(QIODevice::ReadOnly) && bf.readAll() == corruptBytes) {
                backupMatches = true;
            }
        }
        if (!recovered.recoveredCorruptSession || backups.size() != 1 || !backupMatches || !originalNotOverwritten) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 273e: corrupt session not quarantined cleanly (flag=%1 backups=%2 originalGone=%3).")
                    .arg(recovered.recoveredCorruptSession).arg(backups.size()).arg(originalNotOverwritten));
            return 73;
        }
        ++verifiedAssertions;

    }

    /* 274: Wave 10 — Exhaustive mutation -> undo -> exact JSON state restoration property test */
    {
        auto compactDoc = [](const ProjectDocument &d) -> QByteArray {
            return QJsonDocument(serializeDocument(d)).toJson(QJsonDocument::Compact);
        };
        struct UndoCase {
            QString name;
            std::function<void(ProjectDocument &)> setupDoc;
            std::function<void(StudioSession &)> selectAfter;
            std::function<void(StudioSession &)> mutate;
        };
        const auto ensureObj = [](ProjectDocument &d) {
            PanelNode &p = d.pages[0].panels[0];
            SceneObjectNode o;
            o.id = QStringLiteral("undo-obj-") + QString::number(p.objects.size());
            o.label = QStringLiteral("UndoObj");
            o.category = QStringLiteral("Prop");
            o.normalizedRect = QRectF(0.15, 0.15, 0.18, 0.14);
            o.layerName = QStringLiteral("Drawing");
            p.objects.append(o);
            return p.objects.size() - 1;
        };
        const auto ensureBalloon = [](ProjectDocument &d) -> int {
            PanelNode &p = d.pages[0].panels[0];
            SpeechBalloonNode b;
            b.id = QStringLiteral("undo-b-") + QString::number(p.balloons.size());
            b.text = QStringLiteral("Before Undo");
            b.normalizedRect = QRectF(0.2, 0.15, 0.24, 0.16);
            b.tailAnchor = QPointF(0.3, 0.3);
            p.balloons.append(b);
            return p.balloons.size() - 1;
        };

        QList<UndoCase> cases{
            {QStringLiteral("addPage"), {}, {}, [](StudioSession &s) { s.addPage(); }},
            {QStringLiteral("duplicateActivePage"), {}, {}, [](StudioSession &s) { s.duplicateActivePage(); }},
            {QStringLiteral("addPanelToActivePage"), {}, {}, [](StudioSession &s) { s.addPanelToActivePage(QRectF(0.52, 0.62, 0.38, 0.25)); }},
            {QStringLiteral("addBalloonToActivePanel"), {}, {}, [](StudioSession &s) { s.addBalloonToActivePanel(QPointF(0.35, 0.28)); }},
            {QStringLiteral("cycleToneOnPanel"), {}, {}, [](StudioSession &s) { s.cycleToneOnPanel(0); }},
            {QStringLiteral("splitActivePanel"), [](ProjectDocument &d) { d.pages[0].panels[0].polygonCorners.clear(); }, [](StudioSession &s) { s.selectPanel(0); }, [](StudioSession &s) { s.splitActivePanel(); }},
            {QStringLiteral("slantSplitActivePanel"), {}, [](StudioSession &s) { s.selectPanel(0); }, [](StudioSession &s) { s.slantSplitActivePanel(0.09); }},
            {QStringLiteral("addLayer"), {}, {}, [](StudioSession &s) { s.addLayer(QStringLiteral("Extra Ink")); }},
            {QStringLiteral("removeLayer"), {}, {}, [](StudioSession &s) { s.removeLayer(0); }},
            {QStringLiteral("renameLayer"), {}, {}, [](StudioSession &s) { s.renameLayer(0, QStringLiteral("Renamed Ink Layer")); }},
            {QStringLiteral("setLayerVisibility"), {}, {}, [](StudioSession &s) { s.setLayerVisibility(0, false); }},
            {QStringLiteral("setLayerOpacity"), {}, {}, [](StudioSession &s) { s.setLayerOpacity(0, 0.31); }},
            {QStringLiteral("setLayerBlendMode"), {}, {}, [](StudioSession &s) { s.setLayerBlendMode(0, LayerBlendMode::Multiply); }},
            {QStringLiteral("setLayerLocked"), {}, {}, [](StudioSession &s) { s.setLayerLocked(0, true); }},
            {QStringLiteral("moveLayer"), {}, {}, [](StudioSession &s) { s.moveLayer(0, 3); }},
            {QStringLiteral("insertObjectAtPanel"), {}, {}, [](StudioSession &s) {
                SceneObjectNode o; o.id = QStringLiteral("ins-o"); o.label = QStringLiteral("Inserted"); o.normalizedRect = QRectF(0.2, 0.2, 0.2, 0.2);
                s.insertObjectAtPanel(0, o);
            }},
            {QStringLiteral("deleteSelection.object"), [ensureObj](ProjectDocument &d) { ensureObj(d); }, [](StudioSession &s) { s.selectObject(0, s.activePanel() ? static_cast<int>(s.activePanel()->objects.size()) - 1 : 0); }, [](StudioSession &s) { s.deleteSelection(); }},
            {QStringLiteral("deleteSelection.balloon"), [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); }, [](StudioSession &s) { s.selectBalloon(0, s.activePanel() ? static_cast<int>(s.activePanel()->balloons.size()) - 1 : 0); }, [](StudioSession &s) { s.deleteSelection(); }},
            {QStringLiteral("deleteSelection.panel"), {}, [](StudioSession &s) { s.selectPanel(0); }, [](StudioSession &s) { s.deleteSelection(); }},
            {QStringLiteral("resizeSelectedPanelTo"), {}, [](StudioSession &s) { s.selectPanel(0); }, [](StudioSession &s) { s.resizeSelectedPanelTo(QRectF(0.06, 0.07, 0.6, 0.34)); }},
            {QStringLiteral("resizeSelectedBalloonTo"), [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); }, [](StudioSession &s) { s.selectBalloon(0, static_cast<int>(s.activePanel()->balloons.size()) - 1); }, [](StudioSession &s) { s.resizeSelectedBalloonTo(QRectF(0.22, 0.22, 0.2, 0.15)); }},
            {QStringLiteral("resizeSelectedObjectTo"), [ensureObj](ProjectDocument &d) { ensureObj(d); }, [](StudioSession &s) { s.selectObject(0, static_cast<int>(s.activePanel()->objects.size()) - 1); }, [](StudioSession &s) { s.resizeSelectedObjectTo(QRectF(0.25, 0.22, 0.15, 0.12)); }},
            {QStringLiteral("moveSelectedObjectBy"), [ensureObj](ProjectDocument &d) { ensureObj(d); }, [](StudioSession &s) { s.selectObject(0, static_cast<int>(s.activePanel()->objects.size()) - 1); }, [](StudioSession &s) { s.moveSelectedObjectBy(QPointF(0.03, -0.02)); }},
            {QStringLiteral("moveSelectedBalloonBy"), [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); }, [](StudioSession &s) { s.selectBalloon(0, static_cast<int>(s.activePanel()->balloons.size()) - 1); }, [](StudioSession &s) { s.moveSelectedBalloonBy(QPointF(0.02, 0.03)); }},
            {QStringLiteral("moveSelectedBalloonTailTo"), [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); }, [](StudioSession &s) { s.selectBalloon(0, static_cast<int>(s.activePanel()->balloons.size()) - 1); }, [](StudioSession &s) { s.moveSelectedBalloonTailTo(QPointF(0.42, 0.44)); }},
            {QStringLiteral("bringSelectedObjectForward"), [ensureObj](ProjectDocument &d) { ensureObj(d); ensureObj(d); }, [](StudioSession &s) { s.selectObject(0, static_cast<int>(s.activePanel()->objects.size()) - 2); }, [](StudioSession &s) { s.bringSelectedObjectForward(); }},
            {QStringLiteral("sendSelectedObjectBackward"), [ensureObj](ProjectDocument &d) { ensureObj(d); ensureObj(d); }, [](StudioSession &s) { s.selectObject(0, static_cast<int>(s.activePanel()->objects.size()) - 1); }, [](StudioSession &s) { s.sendSelectedObjectBackward(); }},
            {QStringLiteral("nudgeSelection"), [ensureObj](ProjectDocument &d) { ensureObj(d); }, [](StudioSession &s) { s.selectObject(0, static_cast<int>(s.activePanel()->objects.size()) - 1); }, [](StudioSession &s) { s.nudgeSelection(QPointF(0.015, 0.02)); }},
            {QStringLiteral("updateSelectedText"), [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); }, [](StudioSession &s) { s.selectBalloon(0, static_cast<int>(s.activePanel()->balloons.size()) - 1); }, [](StudioSession &s) { s.updateSelectedText(QStringLiteral("After Undo Text")); }},
            {QStringLiteral("setActiveBalloonFontSize"), [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); }, [](StudioSession &s) { s.selectBalloon(0, static_cast<int>(s.activePanel()->balloons.size()) - 1); }, [](StudioSession &s) { s.setActiveBalloonTextSize(19); }},
            {QStringLiteral("setActiveBalloonRuby"), [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); }, [](StudioSession &s) { s.selectBalloon(0, static_cast<int>(s.activePanel()->balloons.size()) - 1); }, [](StudioSession &s) { s.setActiveBalloonRubyEnabled(true); }},
            {QStringLiteral("setActiveCharacterName"), {}, [](StudioSession &s) { s.selectCharacter(0); }, [](StudioSession &s) { s.setActiveCharacterName(QStringLiteral("Undo Cast Name")); }},
            {QStringLiteral("updateActivePanel3DScene"), {}, {}, [](StudioSession &s) {
                PanelScene3D sc = s.activePanel3DScene(); sc.enabled = true; sc.camera.yawDeg += 27.0; s.updateActivePanel3DScene(sc, true);
            }},
            {QStringLiteral("enable3DOnActivePanel"), {}, {}, [](StudioSession &s) { s.enable3DOnActivePanel(QStringLiteral("builtin://mannequin")); }},
            {QStringLiteral("deleteActiveTemplatePanel"), {}, [](StudioSession &s) { s.selectPanel(0); s.enterTemplateEditMode(); }, [](StudioSession &s) { s.deleteActiveTemplatePanel(); }},
            {QStringLiteral("setTemplateGutter"), {}, [](StudioSession &s) { s.enterTemplateEditMode(); }, [](StudioSession &s) { s.setTemplateGutter(0.065); }},
            {QStringLiteral("fillActivePanel"), {}, {}, [](StudioSession &s) { s.fillActivePanel(QColor("#234567")); }},
            {QStringLiteral("addGradientToActivePanel"), {}, {}, [](StudioSession &s) { s.addGradientToActivePanel(QPointF(0.1, 0.2), QPointF(0.4, 0.5), QColor("#cc3322")); }},
            {QStringLiteral("endStroke.ink"), {}, [](StudioSession &s) {
                s.selectPanel(0);
                s.setStrokeLayerName(QStringLiteral("Drawing"));
                s.beginStroke(QStringLiteral("Ink"), QColor("#151515"), 2.5, QStringLiteral("Drawing"), 1.3);
                s.appendStrokePoint(QPointF(0.2, 0.2), 0.8);
                s.appendStrokePoint(QPointF(0.45, 0.45), 0.9);
            }, [](StudioSession &s) { s.endStroke(); }}
        };

        BalloonStyleLibrary bLib;
        bLib.load();
        ScreentoneLibrary tLib;
        tLib.load();
        TextStyleLibrary xLib;
        xLib.load();
        PanelTemplateLibrary pLib;
        pLib.load();

        auto appendLibCases = [&]() {
            if (!bLib.all().isEmpty()) {
                const QString bid = bLib.all().first().id;
                cases.append({QStringLiteral("applyBalloonStyleFromLibrary"),
                    [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); },
                    [&bLib](StudioSession &s) { s.attachBalloonStyleLibrary(&bLib); s.selectBalloon(0, static_cast<int>(s.activePanel()->balloons.size()) - 1); },
                    [bid](StudioSession &s) { s.applyBalloonStyleFromLibrary(bid); }});
            }
            if (!tLib.all().isEmpty()) {
                const QString tid = tLib.all().first().id;
                cases.append({QStringLiteral("applyScreentoneFromLibrary"),
                    [](ProjectDocument &d) { d.pages[0].panels[0].toneStyleLibraryId.clear(); d.pages[0].panels[0].tonePreset = QStringLiteral("None"); },
                    [&tLib](StudioSession &s) { s.attachScreentoneLibrary(&tLib); s.selectPanel(0); },
                    [tid](StudioSession &s) { s.applyScreentoneFromLibrary(tid); }});
            }
            if (!xLib.all().isEmpty()) {
                const QString xid = xLib.all().first().id;
                cases.append({QStringLiteral("applyTextStyleFromLibrary"),
                    [ensureBalloon](ProjectDocument &d) { ensureBalloon(d); },
                    [&xLib](StudioSession &s) { s.attachTextStyleLibrary(&xLib); s.selectBalloon(0, static_cast<int>(s.activePanel()->balloons.size()) - 1); },
                    [xid](StudioSession &s) { s.applyTextStyleFromLibrary(xid); }});
            }
            if (!pLib.all().isEmpty()) {
                const QString pid = pLib.all().first().id;
                cases.append({QStringLiteral("applyPanelTemplateFromLibrary"),
                    [](ProjectDocument &d) { d.pages[0].templateLibraryId.clear(); },
                    [&pLib](StudioSession &s) { s.attachPanelTemplateLibrary(&pLib); s.selectPanel(0); },
                    [pid](StudioSession &s) { s.applyPanelTemplateFromLibrary(pid); }});
            }
            cases.append({QStringLiteral("simplifyActivePanelStrokes"),
                [](ProjectDocument &d) {
                    StrokeNode st; st.id = QStringLiteral("simp-stroke"); st.tool = QStringLiteral("Ink"); st.layerName = QStringLiteral("Drawing");
                    for (int k = 0; k < 25; ++k) {
                        st.points.append(StrokePoint(QPointF(0.05 + 0.02 * k, 0.2), 1.0));
                    }
                    d.pages[0].panels[0].strokes.append(st);
                }, {}, [](StudioSession &s) { s.simplifyActivePanelStrokes(0.01); }});
            cases.append({QStringLiteral("setActiveSfxScale"),
                [](ProjectDocument &d) {
                    MaterialCard mc; mc.id = QStringLiteral("sfx-card-1"); mc.name = QStringLiteral("Test SFX"); mc.category = QStringLiteral("SFX preset");
                    d.materials.append(mc);
                }, [](StudioSession &s) { s.selectSfx(static_cast<int>(s.document().materials.size()) - 1); }, [](StudioSession &s) { s.setActiveSfxScale(1.5); }});
        };
        appendLibCases();

        int caseIndex = 0;
        for (const UndoCase &uc : cases) {
            ++caseIndex;
            ProjectDocument seed = makeCrowStudioStarterDocument();
            if (seed.cast.isEmpty()) {
                seed.cast.append(CharacterCard{});
            }
            if (uc.setupDoc) uc.setupDoc(seed);
            StudioSession s;
            s.replaceDocument(seed, 0, 0);
            if (uc.selectAfter) uc.selectAfter(s);
            const QByteArray beforeJson = compactDoc(s.document());
            const int apBefore = s.activePageIndex();
            const int anBefore = s.activePanelIndex();
            uc.mutate(s);
            const QByteArray afterJson = compactDoc(s.document());
            if (afterJson == beforeJson) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 274: case '%1' (#%2) produced NO document change (fixture invalid).").arg(uc.name).arg(caseIndex));
                return 74;
            }
            s.undo();
            const QByteArray restoredJson = compactDoc(s.document());
            if (restoredJson != beforeJson || s.activePageIndex() != apBefore || s.activePanelIndex() != anBefore || !s.canRedo()) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 274: case '%1' (#%2) UNDO FAILED to restore exact pre-mutation state (canRedo=%3).")
                        .arg(uc.name).arg(caseIndex).arg(s.canRedo()));
                return 74;
            }
            s.redo();
            if (compactDoc(s.document()) != afterJson) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 274: case '%1' (#%2) REDO failed to restore post-mutation state.").arg(uc.name).arg(caseIndex));
                return 74;
            }
        }
        ++verifiedAssertions;

    }

    /* 275: Wave 10 — Gesture coalescing (one undo per drag) & undoable snapshot restore */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        ProjectDocument seed = s.document();
        if (seed.cast.isEmpty()) {
            seed.cast.append(CharacterCard{});
        }
        s.replaceDocument(seed, 0, 0);
        s.selectCharacter(0);
        const ProjectDocument before = s.document();

        s.beginUndoGesture();
        s.setActiveCharacterName(QStringLiteral("Gesture Step"));
        for (int i = 0; i < 20; ++i) {
            s.setActiveCharacterRole(QStringLiteral("Role %1").arg(i));
        }
        s.endUndoGesture();
        if (s.document().cast[0].role != QStringLiteral("Role 19")) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 275a: gesture mutations did not apply.");
            return 75;
        }
        s.undo();
        if (s.document().cast[0].name != before.cast[0].name
            || s.document().cast[0].role != before.cast[0].role
            || s.canUndo()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 275b: gesture produced more than 1 undo step (canUndo=%1).").arg(s.canUndo()));
            return 75;
        }

        ProjectDocument otherDoc = before;
        otherDoc.title = QStringLiteral("Restored Snapshot Title");
        s.restoreProjectDocumentUndoable(otherDoc);
        if (s.document().title != QStringLiteral("Restored Snapshot Title")) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 275c: restoreProjectDocumentUndoable did not apply document.");
            return 75;
        }
        s.undo();
        if (s.document().title != before.title) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 275d: restored snapshot was not undoable (replaceDocument wiped stack).");
            return 75;
        }
        ++verifiedAssertions;

    }

    /* 276: Wave 10 — Undo/history memory boundedness */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        s.replaceDocument(s.document(), 0, 0);
        for (int i = 0; i < 260; ++i) {
            s.cycleToneOnPanel(0);
        }
        int undoSteps = 0;
        while (s.canUndo() && undoSteps < 200) {
            s.undo();
            ++undoSteps;
        }
        if (s.canUndo() || undoSteps > 80) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 276b: undo stack depth unbounded (steps=%1 canUndo=%2).").arg(undoSteps).arg(s.canUndo()));
            return 76;
        }
        if (s.document().history.size() > 200) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 276: document.history unbounded (%1 > 200).").arg(s.document().history.size()));
            return 76;
        }
        ++verifiedAssertions;

    }

    /* 277: Wave 10 — Layer blend modes, non-beading layer opacity, and visibility */
    {
        PageNode pg;
        PanelNode p;
        p.id = QStringLiteral("lp");
        p.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        p.tonePreset = QStringLiteral("None");
        pg.panels = {p};

        LayerNode baseL = mkTestLayer(QStringLiteral("L0"), QStringLiteral("Base"));
        LayerNode topL = mkTestLayer(QStringLiteral("L1"), QStringLiteral("Top"));
        topL.blendMode = LayerBlendMode::Multiply;
        pg.layers = {baseL, topL};

        StrokeNode bStroke = mkTestStroke(QStringLiteral("L0"), QStringLiteral("Base"), QPointF(0.1, 0.5), QPointF(0.9, 0.5), 60.0, QColor(200, 100, 50));
        StrokeNode tStroke = mkTestStroke(QStringLiteral("L1"), QStringLiteral("Top"), QPointF(0.1, 0.5), QPointF(0.9, 0.5), 60.0, QColor(128, 128, 128));
        pg.panels[0].strokes = {bStroke, tStroke};

        PageRenderOptions opts;
        opts.forExport = true;
        opts.burnText = false;
        auto renderP = [&](const PageNode &page) {
            QImage img(400, 400, QImage::Format_ARGB32);
            img.fill(Qt::white);
            QPainter pt(&img);
            PageRenderer::renderPage(pt, page, QRectF(0, 0, 400, 400), opts);
            pt.end();
            return img;
        };

        const QImage blendImg = renderP(pg);
        const QRgb blendPx = blendImg.pixel(200, 200);
        /* Multiply of (200,100,50) under (128,128,128) = ~(100, 50, 25) */
        if (qAbs(qRed(blendPx) - 100) > 8 || qAbs(qGreen(blendPx) - 50) > 8 || qAbs(qBlue(blendPx) - 25) > 8) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 277a: Multiply blend mode not applied in PageRenderer (got %1,%2,%3 expected ~100,50,25).")
                    .arg(qRed(blendPx)).arg(qGreen(blendPx)).arg(qBlue(blendPx)));
            return 77;
        }

        PageNode pgDouble = pg;
        pgDouble.layers[1].blendMode = LayerBlendMode::Normal;
        pgDouble.layers[1].opacity = 0.5;
        StrokeNode tDark = mkTestStroke(QStringLiteral("L1"), QStringLiteral("Top"), QPointF(0.1, 0.5), QPointF(0.9, 0.5), 60.0, QColor(0, 0, 0));
        StrokeNode tDark2 = tDark;
        pgDouble.panels[0].strokes = {bStroke, tDark, tDark2};
        PageNode pgSingle = pgDouble;
        pgSingle.panels[0].strokes = {bStroke, tDark};
        const QRgb pDouble = renderP(pgDouble).pixel(200, 200);
        const QRgb pSingle = renderP(pgSingle).pixel(200, 200);
        if (qAbs(qRed(pDouble) - qRed(pSingle)) > 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 277b: layer opacity beading (two overlapping strokes at 0.5 opacity gave %1 vs single %2 — opacity applied per stroke).")
                    .arg(qRed(pDouble)).arg(qRed(pSingle)));
            return 77;
        }

        PageNode pgHidden = pg;
        pgHidden.layers[1].visible = false;
        const QRgb hiddenPx = renderP(pgHidden).pixel(200, 200);
        if (qAbs(qRed(hiddenPx) - 200) > 5 || qAbs(qGreen(hiddenPx) - 100) > 5) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 277c: hidden layer strokes still rendered.");
            return 77;
        }
        ++verifiedAssertions;

    }

    /* 278: Wave 10 — Clipping mask, non-destructive luminance mask, and layer group visibility */
    {
        PageNode pg;
        PanelNode p;
        p.id = QStringLiteral("lp2");
        p.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        p.tonePreset = QStringLiteral("None");
        LayerNode baseL = mkTestLayer(QStringLiteral("B"), QStringLiteral("Base"));
        LayerNode topL = mkTestLayer(QStringLiteral("C"), QStringLiteral("Top"));
        topL.clipped = true;
        pg.layers = {baseL, topL};
        pg.panels = {p};
        pg.panels[0].strokes = {
            mkTestStroke(QStringLiteral("B"), QStringLiteral("Base"), QPointF(0.2, 0.5), QPointF(0.5, 0.5), 50.0, QColor(0, 0, 0)),
            mkTestStroke(QStringLiteral("C"), QStringLiteral("Top"), QPointF(0.05, 0.5), QPointF(0.95, 0.5), 50.0, QColor(230, 20, 20))
        };
        PageRenderOptions opts;
        opts.forExport = true;
        opts.burnText = false;
        auto renderP = [&](const PageNode &page) {
            QImage img(400, 400, QImage::Format_ARGB32);
            img.fill(Qt::white);
            QPainter pt(&img);
            PageRenderer::renderPage(pt, page, QRectF(0, 0, 400, 400), opts);
            pt.end();
            return img;
        };
        const QImage clipImg = renderP(pg);
        const QRgb insideBase = clipImg.pixel(120, 200);
        const QRgb outsideBase = clipImg.pixel(300, 200);
        if (qRed(insideBase) < 200 || qGreen(insideBase) > 60) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 278a: clipped layer not drawn over base (px=%1,%2).").arg(qRed(insideBase)).arg(qGreen(insideBase)));
            return 78;
        }
        if (qRed(outsideBase) < 245 || qGreen(outsideBase) < 245 || qBlue(outsideBase) < 245) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 278b: clipped layer drew outside base alpha (px=%1,%2,%3 expected white).")
                    .arg(qRed(outsideBase)).arg(qGreen(outsideBase)).arg(qBlue(outsideBase)));
            return 78;
        }

        QTemporaryDir mdir;
        if (!mdir.isValid()) return 78;
        QImage mask(64, 64, QImage::Format_ARGB32);
        mask.fill(Qt::black);
        QPainter mp(&mask);
        mp.fillRect(QRect(0, 0, 32, 64), Qt::white);
        mp.end();
        const QString maskPath = mdir.filePath(QStringLiteral("layer_mask.png"));
        QString mErr;
        if (!Render3D::WicImageCodec::savePng(mask, maskPath, &mErr)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 278: mask save failed (%1).").arg(mErr));
            return 78;
        }
        PageNode pgMask = pg;
        pgMask.layers[1].clipped = false;
        pgMask.layers[1].maskBlobId = maskPath;
        const QImage maskedImg = renderP(pgMask);
        const QRgb mLeft = maskedImg.pixel(80, 200);
        const QRgb mRight = maskedImg.pixel(320, 200);
        if (qRed(mLeft) < 200 || qGreen(mLeft) > 60 || qRed(mRight) < 245 || qGreen(mRight) < 245) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 278c: luminance mask not applied (left=%1,%2 right=%3,%4).")
                    .arg(qRed(mLeft)).arg(qGreen(mLeft)).arg(qRed(mRight)).arg(qGreen(mRight)));
            return 78;
        }

        PageNode pgGroup = pg;
        pgGroup.layers[1].clipped = false;
        LayerGroup g;
        g.id = QStringLiteral("G1");
        g.name = QStringLiteral("Hidden Group");
        g.visible = false;
        pgGroup.layerGroups = {g};
        pgGroup.layers[1].layerGroupId = QStringLiteral("G1");
        const QImage gImg = renderP(pgGroup);
        const QRgb gp = gImg.pixel(200, 200);
        if (qRed(gp) < 245 || qGreen(gp) < 245) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 278d: invisible layer group did not hide its child layer.");
            return 78;
        }
        ++verifiedAssertions;

    }

    /* 279: Wave 10 — Layer locks enforced, active stroke layer honored, special layer visibility */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        s.setStrokeLayerName(QStringLiteral("Drawing"));
        int drawIdx = -1;
        const PageNode *pg0 = s.activePage();
        for (int i = 0; i < pg0->layers.size(); ++i) {
            if (pg0->layers[i].name == QStringLiteral("Drawing")) drawIdx = i;
        }
        if (drawIdx < 0) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 279: Drawing layer missing in starter page.");
            return 79;
        }
        s.setLayerLocked(drawIdx, true);
        const int strokeCountBefore = static_cast<int>(s.activePanel()->strokes.size());
        s.beginStroke(QStringLiteral("Ink"), QColor("#111111"), 2.5, QString(), 1.0);
        s.appendStrokePoint(QPointF(0.3, 0.3), 0.9);
        s.appendStrokePoint(QPointF(0.5, 0.5), 0.9);
        s.endStroke();
        if (static_cast<int>(s.activePanel()->strokes.size()) != strokeCountBefore) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 279a: stroke added onto locked layer (and/or empty layerName not resolved to active layer).");
            return 79;
        }
        s.setLayerLocked(drawIdx, false);
        s.beginStroke(QStringLiteral("Ink"), QColor("#111111"), 2.5, QString(), 1.0);
        const QString inProgLayer = s.inProgressStroke().layerName;
        s.cancelStroke();
        if (inProgLayer != QStringLiteral("Drawing")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 279b: beginStroke with empty layerName used '%1' instead of active layer 'Drawing'.").arg(inProgLayer));
            return 79;
        }

        s.addLayer(QStringLiteral("LockedLayer"));
        int llIdx = -1;
        QString llId;
        const PageNode *pg1 = s.activePage();
        for (int i = 0; i < pg1->layers.size(); ++i) {
            if (pg1->layers[i].name == QStringLiteral("LockedLayer")) { llIdx = i; llId = pg1->layers[i].id; }
        }
        SceneObjectNode obj;
        obj.id = QStringLiteral("locked-obj");
        obj.label = QStringLiteral("LockedObj");
        obj.layerName = QStringLiteral("LockedLayer");
        obj.layerId = llId;
        obj.normalizedRect = QRectF(0.2, 0.2, 0.2, 0.2);
        s.insertObjectAtPanel(0, obj);
        const int objIdx = static_cast<int>(s.activePanel()->objects.size()) - 1;
        s.selectObject(0, objIdx);
        s.setLayerLocked(llIdx, true);
        const int objCountBefore = static_cast<int>(s.activePanel()->objects.size());
        const QRectF rectBefore = s.activePanel()->objects[objIdx].normalizedRect;
        s.moveSelectedObjectBy(QPointF(0.05, 0.05));
        s.resizeSelectedObjectTo(QRectF(0.22, 0.22, 0.25, 0.25));
        s.deleteSelection();
        const PanelNode *pafter = s.activePanel();
        if (static_cast<int>(pafter->objects.size()) != objCountBefore
            || pafter->objects[objIdx].normalizedRect != rectBefore) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 279c: locked layer allowed object move/resize/delete.");
            return 79;
        }

        PageNode vpg;
        PanelNode vp;
        vp.id = QStringLiteral("vp1");
        vp.normalizedRect = QRectF(0.1, 0.1, 0.8, 0.8);
        vp.tonePreset = QStringLiteral("Light dots");
        SpeechBalloonNode vb;
        vb.id = QStringLiteral("vb1");
        vb.text = QStringLiteral("Hi");
        vb.normalizedRect = QRectF(0.3, 0.2, 0.3, 0.2);
        vb.tailAnchor = QPointF(0.45, 0.4);
        vp.balloons = {vb};
        vpg.panels = {vp};
        LayerNode lf = mkTestLayer(QStringLiteral("lf"), QStringLiteral("Panel frames")); lf.visible = false;
        LayerNode ld = mkTestLayer(QStringLiteral("ld"), QStringLiteral("Dialogue")); ld.visible = false;
        LayerNode lt = mkTestLayer(QStringLiteral("lt"), QStringLiteral("Tone")); lt.visible = false;
        vpg.layers = {lf, ld, lt, mkTestLayer(QStringLiteral("lw"), QStringLiteral("Drawing"))};

        PageRenderOptions vopts;
        vopts.forExport = true;
        vopts.burnText = false;
        auto renderV = [&](const PageNode &pgv) {
            QImage img(400, 400, QImage::Format_ARGB32);
            img.fill(Qt::white);
            QPainter pt(&img);
            PageRenderer::renderPage(pt, pgv, QRectF(0, 0, 400, 400), vopts);
            pt.end();
            return img;
        };
        const QImage hiddenAll = renderV(vpg);
        /* Balloon top border around (180,80) and panel left frame around (40,200) */
        bool darkBalloonBorder = false;
        for (int dy = -2; dy <= 2; ++dy) {
            if (qRed(hiddenAll.pixel(180, 80 + dy)) < 150) darkBalloonBorder = true;
        }
        bool darkFrame = false;
        for (int dx = -2; dx <= 2; ++dx) {
            if (qRed(hiddenAll.pixel(40 + dx, 200)) < 150) darkFrame = true;
        }
        bool darkTone = false;
        for (int yy = 305; yy <= 345; yy += 2) {
            for (int xx = 50; xx <= 100; xx += 2) {
                if (qRed(hiddenAll.pixel(xx, yy)) < 235) darkTone = true;
            }
        }
        if (darkBalloonBorder || darkFrame || darkTone) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 279d: hidden special layers still rendered on export (balloon=%1 frame=%2 tone=%3).")
                    .arg(darkBalloonBorder).arg(darkFrame).arg(darkTone));
            return 79;
        }

        PageNode vpgShown = vpg;
        vpgShown.layers[2].visible = true; /* Tone visible */
        const QImage toneShown = renderV(vpgShown);
        bool someTone = false;
        for (int yy = 305; yy <= 345; yy += 2) {
            for (int xx = 50; xx <= 100; xx += 2) {
                if (qRed(toneShown.pixel(xx, yy)) < 235) someTone = true;
            }
        }
        if (!someTone) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 279e: control Tone-visible render produced no tone dots in sample area (fixture invalid).");
            return 79;
        }
        ++verifiedAssertions;

    }

    /* 280: Wave 10 — Imported PNG materials & raster layers render actual pixels in canvas renderer and ExportPipeline */
    {
        QTemporaryDir tdir;
        if (!tdir.isValid()) return 80;
        QImage redTile(32, 32, QImage::Format_ARGB32);
        redTile.fill(QColor(220, 20, 20));
        const QString imgPath = tdir.filePath(QStringLiteral("red_material.png"));
        QString ioErr;
        if (!Render3D::WicImageCodec::savePng(redTile, imgPath, &ioErr)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 280: tile write failed (%1).").arg(ioErr));
            return 80;
        }

        ProjectDocument doc;
        doc.title = QStringLiteral("Raster Material Test");
        PageNode pg;
        pg.id = QStringLiteral("ras-pg");
        LayerNode dl = mkTestLayer(QStringLiteral("d-l"), QStringLiteral("Drawing"));
        pg.layers = {dl};
        PanelNode pn;
        pn.id = QStringLiteral("ras-pn");
        pn.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        pn.tonePreset = QStringLiteral("None");
        pg.panels = {pn};
        doc.pages = {pg};

        MaterialAsset ma;
        ma.id = QStringLiteral("asset-red");
        ma.name = QStringLiteral("Red Material");
        ma.category = QStringLiteral("Prop");
        ma.filePath = imgPath;
        doc.materialAssets = {ma};

        SceneObjectNode obj;
        obj.id = QStringLiteral("obj-red");
        obj.label = QStringLiteral("");
        obj.category = QStringLiteral("Prop");
        obj.materialAssetId = QStringLiteral("asset-red");
        obj.layerName = QStringLiteral("Drawing");
        obj.layerId = QStringLiteral("d-l");
        obj.normalizedRect = QRectF(0.2, 0.2, 0.4, 0.4);
        obj.opacity = 1.0;
        doc.pages[0].panels[0].objects = {obj};

        PageRenderOptions opts;
        opts.forExport = true;
        opts.burnText = false;
        opts.materialAssets = &doc.materialAssets;
        QImage directImg(400, 400, QImage::Format_ARGB32);
        directImg.fill(Qt::white);
        {
            QPainter dp(&directImg);
            PageRenderer::renderPage(dp, doc.pages[0], QRectF(0, 0, 400, 400), opts);
        }
        const QRgb dpPix = directImg.pixel(160, 160);
        if (qRed(dpPix) < 180 || qGreen(dpPix) > 60 || qBlue(dpPix) > 60) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 280a: imported PNG material rendered placeholder instead of red pixels (got %1,%2,%3).")
                    .arg(qRed(dpPix)).arg(qGreen(dpPix)).arg(qBlue(dpPix)));
            return 80;
        }

        StudioSession s;
        s.replaceDocument(doc, 0, 0);
        ExportPipeline ep(&s);
        const QImage pipeImg = ep.renderPage(0, 400, 400);
        const QRgb pipePix = pipeImg.pixel(160, 160);
        if (qRed(pipePix) < 180 || qGreen(pipePix) > 60) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 280b: ExportPipeline material image missing (got %1,%2).")
                    .arg(qRed(pipePix)).arg(qGreen(pipePix)));
            return 80;
        }

        /* Raster layer image rendering */
        LayerNode rasLayer = mkTestLayer(QStringLiteral("ras-l"), QStringLiteral("Paint Layer"));
        rasLayer.rasterImagePath = imgPath;
        ProjectDocument doc2 = doc;
        doc2.pages[0].panels[0].objects.clear();
        doc2.pages[0].layers.append(rasLayer);
        QImage rasImg(400, 400, QImage::Format_ARGB32);
        rasImg.fill(Qt::white);
        {
            QPainter rp(&rasImg);
            PageRenderOptions ro;
            ro.forExport = true;
            ro.burnText = false;
            PageRenderer::renderPage(rp, doc2.pages[0], QRectF(0, 0, 400, 400), ro);
        }
        const QRgb rasPix = rasImg.pixel(160, 160);
        if (qRed(rasPix) < 180 || qGreen(rasPix) > 60) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 280c: layer rasterImagePath did not render image pixels.");
            return 80;
        }
        ++verifiedAssertions;

    }

    /* 281: Wave 10 — Physical stroke width (mm) renders proportional thickness at canvas and 600-DPI scale */
    {
        PageNode pg;
        PanelNode p;
        p.id = QStringLiteral("w-p");
        p.normalizedRect = QRectF(0.1, 0.1, 0.8, 0.8);
        p.tonePreset = QStringLiteral("None");
        StrokeNode st;
        st.id = QStringLiteral("phys-st");
        st.tool = QStringLiteral("Ink");
        st.layerName = QStringLiteral("Drawing");
        st.layerId = QStringLiteral("d");
        st.coordSpace = QStringLiteral("panelNorm");
        st.baseWidth = 2.0;
        st.widthMm = 1.5;
        st.color = QColor(0, 0, 0);
        st.points.append(StrokePoint(QPointF(0.2, 0.5), 1.0));
        st.points.append(StrokePoint(QPointF(0.8, 0.5), 1.0));
        pg.panels = {p};
        pg.layers = {mkTestLayer(QStringLiteral("d"), QStringLiteral("Drawing"))};
        pg.panels[0].strokes = {st};

        PageRenderOptions opts;
        opts.forExport = true;
        opts.burnText = false;
        opts.pageWidthMm = 127.0;
        opts.pageHeightMm = 182.0;

        auto thicknessAt = [&](int wPx, int hPx) -> double {
            QImage img(wPx, hPx, QImage::Format_ARGB32);
            img.fill(Qt::white);
            QPainter pt(&img);
            PageRenderer::renderPage(pt, pg, QRectF(0, 0, wPx, hPx), opts);
            pt.end();
            const int cx = static_cast<int>(wPx * 0.55);
            int darkCount = 0;
            for (int y = static_cast<int>(hPx * 0.2); y < static_cast<int>(hPx * 0.8); ++y) {
                if (qRed(img.pixel(cx, y)) < 100) ++darkCount;
            }
            return static_cast<double>(darkCount) / static_cast<double>(wPx);
        };
        const double relSmall = thicknessAt(600, 860);
        const double relLarge = thicknessAt(3000, 4300);
        const double ratio = (relSmall > 1e-6) ? (relLarge / relSmall) : 999.0;
        if (ratio < 0.90 || ratio > 1.12 || relSmall < 0.008 || relSmall > 0.024) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 281: physical stroke width not DPI-invariant (relSmall=%1 relLarge=%2 ratio=%3).")
                    .arg(relSmall, 0, 'f', 5).arg(relLarge, 0, 'f', 5).arg(ratio, 0, 'f', 3));
            return 81;
        }
        ++verifiedAssertions;

    }

    /* 282: Wave 10 — Vector eraser ignores Fill/Gradient pseudo-strokes; eraser never makes paper transparent */
    {
        QList<StrokeNode> list;
        StrokeNode fill;
        fill.id = QStringLiteral("fill-pseudo");
        fill.tool = QStringLiteral("Fill");
        fill.color = QColor(220, 30, 30);
        fill.points = {StrokePoint(QPointF(0.2, 0.2), 1.0), StrokePoint(QPointF(0.8, 0.8), 1.0)};
        StrokeNode grad = fill;
        grad.id = QStringLiteral("grad-pseudo");
        grad.tool = QStringLiteral("Gradient");
        StrokeNode inkLine;
        inkLine.id = QStringLiteral("ink-cross");
        inkLine.tool = QStringLiteral("Ink");
        inkLine.color = QColor(0, 0, 0);
        inkLine.baseWidth = 3.0;
        inkLine.points = {StrokePoint(QPointF(0.1, 0.5), 1.0), StrokePoint(QPointF(0.9, 0.5), 1.0)};
        list = {fill, grad, inkLine};

        StrokeNode er;
        er.id = QStringLiteral("er-test");
        er.tool = QStringLiteral("Eraser");
        er.baseWidth = 8.0;
        er.points = {StrokePoint(QPointF(0.5, 0.1), 1.0), StrokePoint(QPointF(0.5, 0.9), 1.0)};

        const VectorEraseResult res = VectorEraser::eraseAtIntersection(list, er, 0.03);
        int fillCount = 0, gradCount = 0, inkCount = 0;
        bool fillsIntact = true;
        for (const StrokeNode &s : list) {
            if (s.tool == QStringLiteral("Fill")) { ++fillCount; if (s.points.size() != 2 || s.id != fill.id) fillsIntact = false; }
            if (s.tool == QStringLiteral("Gradient")) { ++gradCount; if (s.points.size() != 2 || s.id != grad.id) fillsIntact = false; }
            if (s.tool == QStringLiteral("Ink")) ++inkCount;
        }
        if (!res.modified() || fillCount != 1 || gradCount != 1 || !fillsIntact || inkCount < 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 282a: vector eraser must preserve Fill/Gradient and split erased line into >=2 kept pieces (fill=%1 grad=%2 intact=%3 inkSlices=%4).")
                    .arg(fillCount).arg(gradCount).arg(fillsIntact).arg(inkCount));
            return 82;
        }

        PageNode pg;
        PanelNode p;
        p.id = QStringLiteral("er-p");
        p.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        p.tonePreset = QStringLiteral("None");
        StrokeNode dark;
        dark.id = QStringLiteral("dline");
        dark.tool = QStringLiteral("Ink");
        dark.layerName = QStringLiteral("Drawing");
        dark.layerId = QStringLiteral("dl");
        dark.baseWidth = 40.0;
        dark.color = QColor(0, 0, 0);
        dark.points = {StrokePoint(QPointF(0.1, 0.5), 1.0), StrokePoint(QPointF(0.9, 0.5), 1.0)};
        StrokeNode rasterEr = er;
        rasterEr.layerName = QStringLiteral("Drawing");
        rasterEr.layerId = QStringLiteral("dl");
        rasterEr.baseWidth = 40.0;
        rasterEr.points = {StrokePoint(QPointF(0.4, 0.5), 1.0), StrokePoint(QPointF(0.6, 0.5), 1.0)};
        pg.panels = {p};
        pg.panels[0].strokes = {dark, rasterEr};
        pg.layers = {mkTestLayer(QStringLiteral("dl"), QStringLiteral("Drawing"))};

        QImage img(400, 400, QImage::Format_ARGB32);
        img.fill(Qt::white);
        PageRenderOptions ro;
        ro.forExport = true;
        ro.burnText = false;
        {
            QPainter rp(&img);
            PageRenderer::renderPage(rp, pg, QRectF(0, 0, 400, 400), ro);
        }
        int minAlpha = 255;
        for (int y = 0; y < 400; y += 4) {
            for (int x = 0; x < 400; x += 4) {
                minAlpha = qMin(minAlpha, qAlpha(img.pixel(x, y)));
            }
        }
        if (minAlpha < 255) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 282b: eraser punched transparent holes into paper (minAlpha=%1).").arg(minAlpha));
            return 82;
        }
        ++verifiedAssertions;

    }

    /* 283: Wave 10 — Panel-local endStroke bbox + loose-stroke conversion + physical unit conversions */
    {
        using namespace DocUnits;
        if (qAbs(mmToUnits(25.4) - 1200.0) > 1e-6 || qAbs(mmToPx(25.4, 600.0) - 600.0) > 1e-6
            || qAbs(pxToMm(600.0, 600.0) - 25.4) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 283a: DocUnits conversions incorrect.");
            return 83;
        }
        const PageSpec ps;
        const QSizeF px = PageGeometry::canvasSizePx(ps, 600);
        if (qRound(px.width()) != 3000 || qRound(px.height()) != 4299) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 283b: PageGeometry canvasSizePx wrong (%1x%2).").arg(px.width()).arg(px.height()));
            return 83;
        }

        StudioSession s;
        ProjectDocument d = makeDefaultProjectDocument();
        PanelNode customP;
        customP.id = QStringLiteral("shifted-panel");
        customP.normalizedRect = QRectF(0.3, 0.3, 0.5, 0.5);
        customP.label = QStringLiteral("Shifted");
        PanelNode secondP;
        secondP.id = QStringLiteral("second-panel");
        secondP.normalizedRect = QRectF(0.05, 0.85, 0.4, 0.12);
        secondP.label = QStringLiteral("Second");
        d.pages[0].panels = {customP, secondP};
        s.replaceDocument(d, 0, 0);
        s.selectPanel(0);
        s.beginStroke(QStringLiteral("Ink"), Qt::black, 2.0, QStringLiteral("Drawing"));
        s.appendStrokePoint(QPointF(0.05, 0.08), 1.0);
        s.appendStrokePoint(QPointF(0.4, 0.5), 1.0);
        const StrokeNode committed = s.endStroke();
        if (committed.coordSpace != QStringLiteral("panelNorm")
            || committed.normalizedRect.left() > 0.06 || committed.normalizedRect.top() > 0.09
            || committed.normalizedRect.right() < 0.39) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 283c: local stroke bbox wrongly intersected with page rect (L=%1 T=%2 R=%3).")
                    .arg(committed.normalizedRect.left()).arg(committed.normalizedRect.top()).arg(committed.normalizedRect.right()));
            return 83;
        }

        s.enterTemplateEditMode();
        s.deleteActiveTemplatePanel();
        const PageNode *pgAfter = s.activePage();
        bool foundConverted = false;
        for (const StrokeNode &ls : pgAfter->looseStrokes) {
            if (!ls.points.isEmpty()) {
                const QPointF q = ls.points.first().position;
                if (qAbs(q.x() - 0.325) < 0.01 && qAbs(q.y() - 0.34) < 0.01 && ls.coordSpace == QStringLiteral("pageNorm")) {
                    foundConverted = true;
                }
            }
        }
        if (!foundConverted) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 283d: panel-to-loose stroke points not converted to page-normalized coordinates.");
            return 83;
        }
        ++verifiedAssertions;

    }

    auto makeSelectionFixtureDoc = [&]() -> ProjectDocument {
        ProjectDocument d;
        d.title = QStringLiteral("Selection Fixture");
        LayerNode l1 = mkTestLayer(QStringLiteral("Ldraw"), QStringLiteral("Drawing"));
        LayerNode l2 = mkTestLayer(QStringLiteral("Llock"), QStringLiteral("LockedL"));
        l2.locked = true;
        PageNode pg;
        pg.id = QStringLiteral("sel-pg");
        pg.layers = {l1, l2};
        PanelNode pn;
        pn.id = QStringLiteral("sel-pn");
        pn.normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        pn.tonePreset = QStringLiteral("None");

        StrokeNode s1;
        s1.id = QStringLiteral("s1"); s1.tool = QStringLiteral("Ink");
        s1.layerId = QStringLiteral("Ldraw"); s1.layerName = QStringLiteral("Drawing");
        s1.color = QColor(10, 20, 30); s1.baseWidth = 4.0; s1.coordSpace = QStringLiteral("panelNorm");
        s1.points = {StrokePoint(QPointF(0.2, 0.2), 1.0), StrokePoint(QPointF(0.3, 0.3), 1.0)};

        StrokeNode s2 = s1;
        s2.id = QStringLiteral("s2"); s2.layerId = QStringLiteral("Llock"); s2.layerName = QStringLiteral("LockedL");
        s2.points = {StrokePoint(QPointF(0.35, 0.35), 1.0), StrokePoint(QPointF(0.45, 0.35), 1.0)};

        SceneObjectNode o1;
        o1.id = QStringLiteral("o1"); o1.label = QStringLiteral("ClipObj");
        o1.layerId = QStringLiteral("Ldraw"); o1.layerName = QStringLiteral("Drawing");
        o1.normalizedRect = QRectF(0.2, 0.2, 0.15, 0.15);

        SpeechBalloonNode b1;
        b1.id = QStringLiteral("b1"); b1.text = QStringLiteral("Move Me");
        b1.normalizedRect = QRectF(0.25, 0.3, 0.2, 0.15);
        b1.tailAnchor = QPointF(0.3, 0.45);

        pn.strokes = {s1, s2};
        pn.objects = {o1};
        pn.balloons = {b1};
        pg.panels = {pn};
        d.pages = {pg};
        return d;
    };

    /* 284: Wave 10 — Selection moves/deletes actual items, skips locked layers, one undo step */
    {
        StudioSession s;
        s.replaceDocument(makeSelectionFixtureDoc(), 0, 0);
        s.beginSelection(SelectionMode::Rect, QPointF(0.05, 0.05));
        s.updateSelection(QPointF(0.7, 0.7));
        s.endSelection();

        const SelectionState sel = s.selectionState();
        if (!s.hasSelection() || sel.selectedStrokeIds != QStringList({QStringLiteral("s1")})
            || sel.selectedObjectIds != QStringList({QStringLiteral("o1")})
            || sel.selectedBalloonIds != QStringList({QStringLiteral("b1")})) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 284a: endSelection did not select unlocked items (strokes=%1 objs=%2 bals=%3 active=%4 closed=%5 rect=%6,%7,%8,%9 pIdx=%10 pgStrokes=%11 selPanelIdx=%12).")
                    .arg(sel.selectedStrokeIds.join(QLatin1Char(',')))
                    .arg(sel.selectedObjectIds.join(QLatin1Char(',')))
                    .arg(sel.selectedBalloonIds.join(QLatin1Char(',')))
                    .arg(sel.active).arg(sel.closed)
                    .arg(sel.normalizedRect.x()).arg(sel.normalizedRect.y()).arg(sel.normalizedRect.width()).arg(sel.normalizedRect.height())
                    .arg(s.activePanelIndex()).arg(s.activePanel() ? s.activePanel()->strokes.size() : -1).arg(sel.selectionPanelIndex));
            return 84;
        }

        const QByteArray baseJson = QJsonDocument(serializeDocument(s.document())).toJson(QJsonDocument::Compact);
        s.moveSelection(QPointF(0.05, 0.04));
        const PanelNode *pn = s.activePanel();
        const SceneObjectNode *movedO = nullptr;
        const SpeechBalloonNode *movedB = nullptr;
        for (const SceneObjectNode &o : pn->objects) if (o.id == QStringLiteral("o1")) movedO = &o;
        for (const SpeechBalloonNode &b : pn->balloons) if (b.id == QStringLiteral("b1")) movedB = &b;
        QPointF s1First, s2First;
        for (const StrokeNode &st : pn->strokes) {
            if (st.id == QStringLiteral("s1")) s1First = st.points.first().position;
            if (st.id == QStringLiteral("s2")) s2First = st.points.first().position;
        }
        if (!movedO || !movedB || qAbs(movedO->normalizedRect.x() - 0.25) > 1e-5
            || qAbs(movedB->normalizedRect.x() - 0.30) > 1e-5
            || qAbs(s1First.x() - 0.25) > 1e-5
            || qAbs(s2First.x() - 0.35) > 1e-5) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 284b: moveSelection did not translate unlocked items (or moved locked S2) oX=%1 bX=%2 s1X=%3 s2X=%4.")
                    .arg(movedO ? movedO->normalizedRect.x() : -1.0)
                    .arg(movedB ? movedB->normalizedRect.x() : -1.0).arg(s1First.x()).arg(s2First.x()));
            return 84;
        }
        s.undo();
        if (QJsonDocument(serializeDocument(s.document())).toJson(QJsonDocument::Compact) != baseJson) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 284c: single undo after moveSelection did not restore baseline.");
            return 84;
        }

        s.deleteSelectedRegion();
        const PanelNode *afterDel = s.activePanel();
        bool hasS1 = false, hasS2 = false, hasO1 = false, hasB1 = false;
        for (const StrokeNode &st : afterDel->strokes) { if (st.id == "s1") hasS1 = true; if (st.id == "s2") hasS2 = true; }
        for (const SceneObjectNode &o : afterDel->objects) if (o.id == "o1") hasO1 = true;
        for (const SpeechBalloonNode &b : afterDel->balloons) if (b.id == "b1") hasB1 = true;
        if (hasS1 || !hasS2 || hasO1 || hasB1 || s.hasSelection()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 284d: deleteSelectedRegion removed wrong items or kept unlocked selection.");
            return 84;
        }
        s.undo();
        if (QJsonDocument(serializeDocument(s.document())).toJson(QJsonDocument::Compact) != baseJson) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 284e: single undo after deleteSelectedRegion failed to restore all items.");
            return 84;
        }
        ++verifiedAssertions;

    }

    /* 285: Wave 10 — Clipboard JSON payload & cross-session paste with fresh IDs in one undo step */
    {
        StudioSession s;
        s.replaceDocument(makeSelectionFixtureDoc(), 0, 0);
        s.beginSelection(SelectionMode::Rect, QPointF(0.05, 0.05));
        s.updateSelection(QPointF(0.32, 0.5));
        s.endSelection();
        const QJsonObject payload = s.serializeSelectionForClipboard();
        if (payload.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 285a: serializeSelectionForClipboard returned empty payload.");
            return 85;
        }

        StudioSession sb;
        sb.loadCrowStudioStarterChapter();
        const QByteArray beforeJson = QJsonDocument(serializeDocument(sb.document())).toJson(QJsonDocument::Compact);
        const int pastedCount = sb.pasteFromClipboardJson(payload);
        const QByteArray afterPasteJson = QJsonDocument(serializeDocument(sb.document())).toJson(QJsonDocument::Compact);
        if (pastedCount <= 0 || afterPasteJson == beforeJson) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 285b: pasteFromClipboardJson pasted nothing (count=%1).").arg(pastedCount));
            return 85;
        }
        const PanelNode *bp = sb.activePanel();
        bool foundText = false, freshIds = true;
        for (const SpeechBalloonNode &b : bp->balloons) {
            if (b.text == QStringLiteral("Move Me")) foundText = true;
            if (b.id == QStringLiteral("b1")) freshIds = false;
        }
        for (const StrokeNode &st : bp->strokes) if (st.id == QStringLiteral("s1")) freshIds = false;
        if (!foundText || !freshIds) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 285c: pasted items lost text or reused source IDs.");
            return 85;
        }
        sb.undo();
        if (QJsonDocument(serializeDocument(sb.document())).toJson(QJsonDocument::Compact) != beforeJson) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 285d: single undo after paste did not restore baseline.");
            return 85;
        }
        if (sb.pasteFromClipboardJson(QJsonObject{}) != 0
            || QJsonDocument(serializeDocument(sb.document())).toJson(QJsonDocument::Compact) != beforeJson) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 285e: invalid clipboard JSON pasted items or dirtied undo stack.");
            return 85;
        }
        ++verifiedAssertions;

    }

    /* 286: Wave 10 — Content-addressed immutable blobs & AI bake split-layer consistency */
    {
        QTemporaryDir blobsDir;
        if (!blobsDir.isValid()) return 86;
        Panel3DManager mgr;
        mgr.setProjectBlobsRoot(blobsDir.path());

        PanelScene3D sc;
        sc.enabled = true;
        sc.renderState = PanelRenderState::Live;
        Panel3DCharacter ch;
        ch.id = QStringLiteral("c-main");
        ch.vrmFilePath = QStringLiteral("builtin://mannequin");
        ch.posePreset = QStringLiteral("Hero Confident");
        sc.characters = {ch};
        QString err;
        if (!mgr.bakePanelToBlobs(sc, 256, 256, &err)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 286: base bake failed (%1).").arg(err));
            return 86;
        }

        QImage aiMagenta(128, 128, QImage::Format_ARGB32);
        aiMagenta.fill(QColor(240, 10, 220));
        QImage aiGreen(128, 128, QImage::Format_ARGB32);
        aiGreen.fill(QColor(10, 230, 40));

        if (!mgr.bakeCustomCompositeToBlobs(sc, aiMagenta, QStringLiteral("ai_mag"), &err)) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 286a: first AI bake failed.");
            return 86;
        }
        const QString pathA = sc.bakedCompositeBlobPath;
        if (!mgr.bakeCustomCompositeToBlobs(sc, aiMagenta, QStringLiteral("ai_mag"), &err)
            || sc.bakedCompositeBlobPath != pathA) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 286b: identical content bake did not dedup to same content-addressed filename.");
            return 86;
        }
        if (!mgr.bakeCustomCompositeToBlobs(sc, aiGreen, QStringLiteral("ai_grn"), &err)) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 286c: second AI bake failed.");
            return 86;
        }
        const QString pathB = sc.bakedCompositeBlobPath;
        const QImage loadedOld = mgr.loadBlobImage(pathA);
        if (pathB == pathA || loadedOld.isNull()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 286d: different AI content overwrote same scene-hash filename (pathA=%1 pathB=%2).").arg(pathA, pathB));
            return 86;
        }
        const QRgb oldPx = loadedOld.pixel(10, 10);
        if (qRed(oldPx) < 200 || qBlue(oldPx) < 200 || qGreen(oldPx) > 60) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 286e: immutable old AI blob pixels were mutated by later bake.");
            return 86;
        }

        const Render3D::LtRenderOutput bakedOut = mgr.renderPanelScene(sc, 128, 128, true);
        QImage checkTone = bakedOut.toneLayer.isNull() ? bakedOut.compositePreview : bakedOut.toneLayer;
        bool foundGreen = false;
        if (!checkTone.isNull()) {
            for (int y = 0; y < checkTone.height(); y += 4) {
                for (int x = 0; x < checkTone.width(); x += 4) {
                    const QRgb px = checkTone.pixel(x, y);
                    if (qGreen(px) > 200 && qRed(px) < 80) foundGreen = true;
                }
            }
        }
        if (!bakedOut.success || !foundGreen) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 286f: Baked render returned stale pre-AI split tone instead of AI composite image.");
            return 86;
        }
        ++verifiedAssertions;

    }
    return 0;
}

static int runSelfTestPart1b_B(int &verifiedAssertions)
{
    /* 287: Wave 10 — .crow portable blob folder beside DB & SHA-256 blob manifest verification on load */
    {
        QTemporaryDir baseDir;
        if (!baseDir.isValid()) return 87;
        const QString srcBlobs = baseDir.filePath(QStringLiteral("external_blobs"));
        const QString dirA = baseDir.filePath(QStringLiteral("projA"));
        QDir().mkpath(srcBlobs);
        QDir().mkpath(dirA);

        QImage srcImg(32, 32, QImage::Format_ARGB32);
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 32; ++x) {
                srcImg.setPixelColor(x, y, ((x + y) % 2 == 0) ? QColor(10, 200, 190) : QColor(220, 180, 30));
            }
        }
        QString err;
        if (!Render3D::WicImageCodec::savePng(srcImg, QDir(srcBlobs).filePath(QStringLiteral("blob_rel.png")), &err)) {
            return 87;
        }

        ProjectDocument doc = makeDefaultProjectDocument();
        PanelNode &pn = doc.pages[0].panels[0];
        pn.scene3d.enabled = true;
        pn.scene3d.renderState = PanelRenderState::Baked;
        pn.scene3d.bakedCompositeBlobPath = QStringLiteral("blob_rel.png");
        pn.scene3d.bakedToneBlobPath = QStringLiteral("blob_rel.png");
        pn.scene3d.bakedInkBlobPath.clear();

        const QString crowA = QDir(dirA).filePath(QStringLiteral("project.crow"));
        if (!CrowProjectDb::saveProject(crowA, doc, 0, 0, srcBlobs, &err)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 287a: saveProject failed (%1).").arg(err));
            return 87;
        }
        const QString portableBlobA = QDir(QDir(dirA).filePath(QStringLiteral("blobs"))).filePath(QStringLiteral("blob_rel.png"));
        if (!QFileInfo::exists(portableBlobA)) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 287b: referenced blob was not copied into blobs/ next to .crow for portability.");
            return 87;
        }

        /* Move project.crow + blobs/ to a different folder (original srcBlobs not consulted) */
        const QString dirB = baseDir.filePath(QStringLiteral("moved_portable"));
        QDir().mkpath(QDir(dirB).filePath(QStringLiteral("blobs")));
        const QString crowB = QDir(dirB).filePath(QStringLiteral("project.crow"));
        {
            QFile in(crowA), out(crowB);
            if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return 87;
            if (out.write(in.readAll()) <= 0) return 87;
        }
        const QString portableBlobB = QDir(QDir(dirB).filePath(QStringLiteral("blobs"))).filePath(QStringLiteral("blob_rel.png"));
        if (!QFileInfo::exists(portableBlobB)) {
            QFile in(portableBlobA), out(portableBlobB);
            if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return 87;
            if (out.write(in.readAll()) <= 0) return 87;
        }

        StudioBootstrapState loaded;
        if (!CrowProjectDb::loadProject(crowB, &loaded, &err)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 287c: loadProject failed (%1).").arg(err));
            return 87;
        }
        Panel3DManager mB;
        mB.setProjectBlobsRoot(QDir(loaded.projectRootPath).filePath(QStringLiteral("blobs")));
        const QImage loadedImg = mB.loadBlobImage(QStringLiteral("blob_rel.png"));
        if (!loaded.missingOrCorruptBlobs.isEmpty() || loadedImg.isNull() || loadedImg.pixelColor(0, 0) != srcImg.pixelColor(0, 0)) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 287d: moved portable project failed to load its local blob cleanly.");
            return 87;
        }

        /* Corrupt blob pixels -> hash mismatch must be reported in missingOrCorruptBlobs */
        QImage wrongImg(32, 32, QImage::Format_ARGB32);
        wrongImg.fill(Qt::black);
        Render3D::WicImageCodec::savePng(wrongImg, portableBlobB);
        StudioBootstrapState loaded2;
        if (!CrowProjectDb::loadProject(crowB, &loaded2, &err)) return 87;
        if (!loaded2.missingOrCorruptBlobs.contains(QStringLiteral("blob_rel.png"))) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 287e: corrupted blob hash mismatch not reported on loadProject.");
            return 87;
        }
        ++verifiedAssertions;

    }

    /* 288: Wave 10 — assist_jobs SQLite mirror, scene hash versionTag & missing Baked blob never falls back to Live */
    {
        QTemporaryDir tdir;
        if (!tdir.isValid()) return 88;
        const QString dbPath = tdir.filePath(QStringLiteral("jobs.crow"));
        ProjectDocument doc = makeDefaultProjectDocument();
        AssistJob j1;
        j1.id = QStringLiteral("aj-1"); j1.name = QStringLiteral("Job One"); j1.state = AssistJobState::Running;
        j1.idempotencyKey = QStringLiteral("idem-aj-1");
        AssistJob j2 = j1;
        j2.id = QStringLiteral("aj-2"); j2.state = AssistJobState::Refunded;
        j2.idempotencyKey = QStringLiteral("idem-aj-2");
        doc.assistJobs = {j1, j2};
        QString err;
        if (!CrowProjectDb::saveProject(dbPath, doc, 0, 0, QString(), &err)) return 88;
        const QString s1 = CrowProjectDb::assistJobStateInDb(dbPath, QStringLiteral("aj-1"));
        const int cnt = CrowProjectDb::assistJobCountInDb(dbPath);
        doc.assistJobs[0].state = AssistJobState::Accepted;
        if (!CrowProjectDb::saveProject(dbPath, doc, 0, 0, QString(), &err)) return 88;
        const QString s1After = CrowProjectDb::assistJobStateInDb(dbPath, QStringLiteral("aj-1"));
        const int cntAfter = CrowProjectDb::assistJobCountInDb(dbPath);
        if (s1 != QStringLiteral("Running") || cnt != 2 || s1After != QStringLiteral("Accepted") || cntAfter != 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 288a: assist_jobs mirror table missing or stale (s1=%1 cnt=%2 after=%3 cntAfter=%4).")
                    .arg(s1).arg(cnt).arg(s1After).arg(cntAfter));
            return 88;
        }

        PanelScene3D h1, h2;
        Panel3DCharacter c;
        c.id = QStringLiteral("cv1"); c.vrmFilePath = QStringLiteral("builtin://mannequin");
        c.characterVersionTag = QStringLiteral("look-v1");
        h1.characters = {c};
        h2 = h1;
        h2.characters[0].characterVersionTag = QStringLiteral("look-v2");
        if (Panel3DManager::computeSceneHash(h1) == Panel3DManager::computeSceneHash(h2)) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 288b: computeSceneHash ignores characterVersionTag.");
            return 88;
        }

        QTemporaryDir blobsDir;
        Panel3DManager mgr;
        mgr.setProjectBlobsRoot(blobsDir.path());
        PanelScene3D bakedMissing = h1;
        bakedMissing.enabled = true;
        bakedMissing.renderState = PanelRenderState::Baked;
        bakedMissing.bakedCompositeBlobPath = QStringLiteral("nonexistent_missing_blob_98765.png");
        bakedMissing.bakedToneBlobPath = QStringLiteral("nonexistent_missing_tone_98765.png");
        const Render3D::LtRenderOutput outMiss = mgr.renderPanelScene(bakedMissing, 160, 160, false);
        if (outMiss.success || outMiss.errorMessage.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error, "Self-test FAIL 288c: missing Baked blob silently fell back to live 3D render with success=true.");
            return 88;
        }
        ++verifiedAssertions;

    }

    /* 289: Wave 10 — PNG export carries exact pHYs DPI metadata and burns zero colored bleed guides */
    {
        QTemporaryDir tdir;
        if (!tdir.isValid()) return 89;
        ProjectDocument doc;
        doc.title = QStringLiteral("Clean PNG Export");
        PageNode pg;
        pg.id = QStringLiteral("png-pg");
        pg.layers = {mkTestLayer(QStringLiteral("d"), QStringLiteral("Drawing"))};
        PanelNode pn;
        pn.id = QStringLiteral("png-pn");
        pn.normalizedRect = QRectF(0.08, 0.08, 0.84, 0.84);
        pn.tonePreset = QStringLiteral("None");
        StrokeNode st = mkTestStroke(QStringLiteral("d"), QStringLiteral("Drawing"), QPointF(0.2, 0.5), QPointF(0.8, 0.5), 5.0, Qt::black);
        pn.strokes = {st};
        pg.panels = {pn};
        doc.pages = {pg};

        ExportPipeline pipe(DocumentSnapshot{doc});
        ExportProfile prof;
        prof.format = ExportFormat::Png;
        prof.colorMode = ColorMode::Grayscale;
        prof.dpi = 600;
        prof.exportAllPages = true;
        prof.outputDirectory = tdir.path();
        QString err;
        const bool expOk = pipe.exportAllPages(prof, &err);
        const QString pngPath = QDir(tdir.path()).filePath(QStringLiteral("page_001.png"));
        QFile pf(pngPath);
        const bool fileOk = pf.open(QIODevice::ReadOnly);
        const QByteArray bytes = fileOk ? pf.readAll() : QByteArray();
        if (fileOk) pf.close();

        bool foundPhys = false;
        quint32 ppuX = 0, ppuY = 0;
        int physUnit = -1;
        if (bytes.size() > 33) {
            qsizetype pos = 8;
            while (pos + 12 <= bytes.size()) {
                auto be32 = [&](qsizetype off) -> quint32 {
                    return (static_cast<quint32>(static_cast<quint8>(bytes[off])) << 24)
                        | (static_cast<quint32>(static_cast<quint8>(bytes[off+1])) << 16)
                        | (static_cast<quint32>(static_cast<quint8>(bytes[off+2])) << 8)
                        | static_cast<quint32>(static_cast<quint8>(bytes[off+3]));
                };
                const quint32 len = be32(pos);
                const QByteArray type = bytes.mid(pos + 4, 4);
                if (pos + 12 + static_cast<qsizetype>(len) > bytes.size()) break;
                if (type == "pHYs" && len == 9) {
                    foundPhys = true;
                    ppuX = be32(pos + 8);
                    ppuY = be32(pos + 12);
                    physUnit = static_cast<quint8>(bytes[pos + 16]);
                }
                pos += 12 + static_cast<qsizetype>(len);
            }
        }

        int reddishPixels = 0;
        int minAlpha = 255;
        if (QFileInfo::exists(pngPath)) {
            const QImage decoded = Render3D::WicImageCodec::loadFromFile(pngPath);
            if (!decoded.isNull()) {
                for (int y = 0; y < decoded.height(); y += 2) {
                    for (int x = 0; x < decoded.width(); x += 2) {
                        const QRgb px = decoded.pixel(x, y);
                        minAlpha = qMin(minAlpha, qAlpha(px));
                        if (qRed(px) > qGreen(px) + 30) ++reddishPixels;
                    }
                }
            }
        }
        if (!expOk || !foundPhys || qAbs(static_cast<int>(ppuX) - 23622) > 40 || ppuY != ppuX || physUnit != 1
            || reddishPixels != 0 || minAlpha < 255) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 289: PNG export metadata/guides wrong (expOk=%1 file=%2 pHYs=%3 ppuX=%4 unit=%5 redPx=%6 minAlpha=%7 err=%8).")
                    .arg(expOk).arg(fileOk).arg(foundPhys).arg(ppuX).arg(physUnit).arg(reddishPixels).arg(minAlpha).arg(err));
            return 89;
        }
        ++verifiedAssertions;

    }

    /* 290: Wave 10 — Spec-compliant TIFF writer (Gray/RGB/CMYK tags, rational DPI, Deflate strips, channel bytes) */
    {
        QTemporaryDir tdir;
        if (!tdir.isValid()) return 90;
        QImage pat(48, 32, QImage::Format_ARGB32);
        pat.fill(Qt::black);
        QPainter pp(&pat);
        pp.fillRect(QRect(0, 0, 24, 16), QColor(200, 30, 20));
        pp.fillRect(QRect(24, 0, 24, 16), QColor(20, 40, 200));
        pp.fillRect(QRect(0, 16, 48, 16), Qt::black);
        pp.end();

        auto parseAndCheckTiff = [&](const QString &path, ColorMode mode, int dpi, int expectedSpp, int expectedPhoto) -> QString {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return QStringLiteral("file missing");
            const QByteArray b = f.readAll();
            f.close();
            const int sz = static_cast<int>(b.size());
            if (sz < 16 || b[0] != 'I' || b[1] != 'I') return QStringLiteral("bad magic");
            auto u16 = [&](int off) -> quint16 {
                if (off < 0 || off + 2 > sz) return 0;
                return static_cast<quint8>(b[off]) | (static_cast<quint16>(static_cast<quint8>(b[off+1])) << 8);
            };
            auto u32 = [&](int off) -> quint32 {
                if (off < 0 || off + 4 > sz) return 0;
                return static_cast<quint32>(static_cast<quint8>(b[off]))
                    | (static_cast<quint32>(static_cast<quint8>(b[off+1])) << 8)
                    | (static_cast<quint32>(static_cast<quint8>(b[off+2])) << 16)
                    | (static_cast<quint32>(static_cast<quint8>(b[off+3])) << 24);
            };
            const quint32 ifdOff = u32(4);
            if (ifdOff < 8 || ifdOff >= static_cast<quint32>(sz)) return QStringLiteral("bad IFD offset");
            const int n = u16(static_cast<int>(ifdOff));
            QMap<int, QPair<quint16, QPair<quint32, quint32>>> tags; // tag -> (type, count, rawValue)
            int prevTag = 0;
            for (int i = 0; i < n; ++i) {
                const int e = static_cast<int>(ifdOff) + 2 + i * 12;
                if (e + 12 > sz) return QStringLiteral("IFD overrun");
                const int tag = u16(e);
                if (tag < prevTag) return QStringLiteral("tags not sorted ascending");
                prevTag = tag;
                tags[tag] = {u16(e + 2), {u32(e + 4), u32(e + 8)}};
            }
            auto scalar = [&](int tag) -> quint32 {
                if (!tags.contains(tag)) return 0xFFFFFFFFu;
                const auto &t = tags[tag];
                return t.first == 3 ? (t.second.second & 0xFFFFu) : t.second.second;
            };
            if (scalar(256) != 48 || scalar(257) != 32) return QStringLiteral("bad dimensions");
            if (static_cast<int>(scalar(277)) != expectedSpp) return QStringLiteral("SamplesPerPixel wrong");
            if (static_cast<int>(scalar(262)) != expectedPhoto) return QStringLiteral("Photometric wrong");
            if (!tags.contains(258) || tags[258].second.first != static_cast<quint32>(expectedSpp)) return QStringLiteral("BitsPerSample count wrong");
            if (expectedSpp > 1) {
                const int bpsOff = static_cast<int>(tags[258].second.second);
                for (int k = 0; k < expectedSpp; ++k) if (u16(bpsOff + k * 2) != 8) return QStringLiteral("BitsPerSample value != 8");
            }
            if (!tags.contains(282) || !tags.contains(283)) return QStringLiteral("missing X/YResolution");
            const int xro = static_cast<int>(tags[282].second.second);
            const int yro = static_cast<int>(tags[283].second.second);
            if (xro < 8 || xro + 8 > sz || yro < 8 || yro + 8 > sz) return QStringLiteral("Resolution offset out of file");
            if (u32(xro + 4) == 0 || u32(yro + 4) == 0) return QStringLiteral("Resolution denominator zero");
            if (u32(xro) != static_cast<quint32>(dpi) || u32(xro + 4) != 1 || u32(yro) != static_cast<quint32>(dpi) || u32(yro + 4) != 1)
                return QStringLiteral("Resolution rational != dpi/1");
            if (static_cast<int>(scalar(296)) != 2) return QStringLiteral("ResolutionUnit != 2 inches");

            const quint32 comp = scalar(259);
            if (comp != 1 && comp != 8) return QStringLiteral("unsupported compression tag");

            QByteArray raw;
            const quint32 soRaw = tags[273].second.second;
            const quint32 bcRaw = tags[279].second.second;
            const quint32 soCount = tags[273].second.first;
            const quint32 bcCount = tags[279].second.first;
            if (soCount != bcCount || soCount == 0) return QStringLiteral("Strip array count mismatch");
            for (quint32 i = 0; i < soCount; ++i) {
                const quint32 sOff = (soCount == 1) ? soRaw : u32(static_cast<int>(soRaw + i * 4));
                const quint32 bCnt = (bcCount == 1) ? bcRaw : u32(static_cast<int>(bcRaw + i * 4));
                if (sOff >= static_cast<quint32>(sz) || sOff + bCnt > static_cast<quint32>(sz)) return QStringLiteral("Strip offset/count out of file");
                if (comp == 8) {
                    uLongf destLen = static_cast<uLongf>(bCnt * 16 + 65536);
                    QByteArray tmp(static_cast<int>(destLen), Qt::Uninitialized);
                    int zrc = Z_BUF_ERROR;
                    for (int attempt = 0; attempt < 3 && zrc == Z_BUF_ERROR; ++attempt) {
                        destLen = static_cast<uLongf>(tmp.size());
                        zrc = uncompress(reinterpret_cast<Bytef *>(tmp.data()), &destLen,
                                         reinterpret_cast<const Bytef *>(b.constData() + sOff), static_cast<uLong>(bCnt));
                        if (zrc == Z_BUF_ERROR) tmp.resize(tmp.size() * 4);
                    }
                    if (zrc != Z_OK) return QStringLiteral("zlib uncompress failed on strip");
                    raw.append(tmp.constData(), static_cast<int>(destLen));
                } else {
                    raw.append(b.constData() + sOff, static_cast<int>(bCnt));
                }
            }
            const int expectedBytes = 48 * 32 * expectedSpp;
            if (raw.size() != expectedBytes) return QStringLiteral("decompressed byte size mismatch");
            if (mode == ColorMode::Rgb) {
                /* Pixel (4, 4) in red half should be R=200, G=30, B=20 in interleaved RGB bytes */
                const int idx = (4 * 48 + 4) * 3;
                if (qAbs(static_cast<quint8>(raw[idx]) - 200) > 3
                    || qAbs(static_cast<quint8>(raw[idx+1]) - 30) > 3
                    || qAbs(static_cast<quint8>(raw[idx+2]) - 20) > 3)
                    return QStringLiteral("RGB channel order/values wrong");
            }
            if (mode == ColorMode::Cmyk) {
                /* Black area (row 28, col 10) must be K-only (~0,0,0,255) */
                const int kIdx = (28 * 48 + 10) * 4;
                if (static_cast<quint8>(raw[kIdx]) > 8 || static_cast<quint8>(raw[kIdx+1]) > 8
                    || static_cast<quint8>(raw[kIdx+2]) > 8 || static_cast<quint8>(raw[kIdx+3]) < 248)
                    return QStringLiteral("CMYK black pixel not K-only separation");
            }
            return QString();
        };

        QString e1, e2, e3;
        ExportPipeline::saveTiff(pat, tdir.filePath(QStringLiteral("t_gray.tif")), ColorMode::Grayscale, 300);
        ExportPipeline::saveTiff(pat, tdir.filePath(QStringLiteral("t_rgb.tif")), ColorMode::Rgb, 300);
        ExportPipeline::saveTiff(pat, tdir.filePath(QStringLiteral("t_cmyk.tif")), ColorMode::Cmyk, 600);
        e1 = parseAndCheckTiff(tdir.filePath(QStringLiteral("t_gray.tif")), ColorMode::Grayscale, 300, 1, 1);
        e2 = parseAndCheckTiff(tdir.filePath(QStringLiteral("t_rgb.tif")), ColorMode::Rgb, 300, 3, 2);
        e3 = parseAndCheckTiff(tdir.filePath(QStringLiteral("t_cmyk.tif")), ColorMode::Cmyk, 600, 4, 5);
        if (!e1.isEmpty() || !e2.isEmpty() || !e3.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 290: TIFF checks failed -> Gray:[%1] RGB:[%2] CMYK:[%3]").arg(e1, e2, e3));
            return 90;
        }
        ++verifiedAssertions;

    }

    /* 291: Wave 10 — Single multi-page lossless PDF at exact path with TrimBox/BleedBox and R2L direction */
    {
        QTemporaryDir tdir;
        if (!tdir.isValid()) return 91;
        ProjectDocument doc;
        doc.title = QStringLiteral("Chapter PDF");
        doc.readingDirection = ReadingDirection::Rtl;
        for (int i = 0; i < 3; ++i) {
            PageNode pg;
            pg.id = QStringLiteral("pdf-pg-%1").arg(i);
            pg.layers = {mkTestLayer(QStringLiteral("d"), QStringLiteral("Drawing"))};
            PanelNode pn;
            pn.id = QStringLiteral("pdf-pn-%1").arg(i);
            pn.normalizedRect = QRectF(0.08, 0.08, 0.84, 0.84);
            pn.tonePreset = QStringLiteral("None");
            pn.strokes = {mkTestStroke(QStringLiteral("d"), QStringLiteral("Drawing"), QPointF(0.2, 0.3 + 0.1 * i), QPointF(0.8, 0.5), 4.0, Qt::black)};
            pg.panels = {pn};
            doc.pages.append(pg);
        }
        ExportPipeline pipe(DocumentSnapshot{doc});
        ExportProfile prof;
        prof.format = ExportFormat::Pdf;
        prof.colorMode = ColorMode::Grayscale;
        prof.dpi = 100;
        prof.exportAllPages = true;
        const QString pdfPath = tdir.filePath(QStringLiteral("chosen_chapter_name.pdf"));
        QString err;
        if (!pipe.exportPdfDocument(prof, pdfPath, &err)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 291: exportPdfDocument failed (%1).").arg(err));
            return 91;
        }
        QFile pf(pdfPath);
        if (!pf.open(QIODevice::ReadOnly)) return 91;
        const QByteArray pdf = pf.readAll();
        pf.close();
        const qsizetype lastXrefPos = pdf.lastIndexOf("\nxref\n");
        int updatedPages = 0;
        int updatedCatalogs = 0;
        bool xrefOffsetsValid = (lastXrefPos > 0);
        bool cleanBoxes = true;
        if (lastXrefPos > 0) {
            const qsizetype cursor = lastXrefPos + 6;
            const qsizetype trailerPos = pdf.indexOf("trailer", cursor);
            if (trailerPos < 0) {
                xrefOffsetsValid = false;
            } else {
                const QList<QByteArray> lines = pdf.mid(cursor, trailerPos - cursor).split('\n');
                int li = 0;
                while (li < lines.size()) {
                    QByteArray headerLine = lines[li];
                    while (headerLine.endsWith('\r') || headerLine.endsWith(' ')) headerLine.chop(1);
                    if (headerLine.isEmpty()) { ++li; continue; }
                    const QList<QByteArray> parts = headerLine.split(' ');
                    if (parts.size() < 2) { xrefOffsetsValid = false; break; }
                    const int startObj = parts[0].toInt();
                    const int countObjs = parts[1].toInt();
                    ++li;
                    for (int k = 0; k < countObjs; ++k) {
                        if (li >= lines.size()) { xrefOffsetsValid = false; break; }
                        QByteArray entry = lines[li++];
                        while (entry.endsWith('\r') || entry.endsWith(' ')) entry.chop(1);
                        if (entry.size() < 18 || entry.at(17) != 'n') { xrefOffsetsValid = false; continue; }
                        const qsizetype off = entry.left(10).toLongLong();
                        if (off <= 0 || off >= pdf.size()) { xrefOffsetsValid = false; continue; }
                        const int expectedNum = startObj + k;
                        const QByteArray head = pdf.mid(off, 40);
                        QRegularExpression headRe(QStringLiteral("\\A%1\\s+\\d+\\s+obj\\b").arg(expectedNum));
                        if (!headRe.match(QString::fromLatin1(head)).hasMatch()) {
                            xrefOffsetsValid = false;
                            continue;
                        }
                        const qsizetype objEnd = pdf.indexOf("endobj", off);
                        const QByteArray objBody = pdf.mid(off, objEnd - off);
                        if (objBody.contains("/Type /Page")) {
                            ++updatedPages;
                            if (!objBody.contains("/MediaBox [ 0.000 0.000 360.000 515.906 ]")
                                || !objBody.contains("/TrimBox [ ") || !objBody.contains("/BleedBox [ ")
                                || objBody.contains(QByteArray("\n/\n")) || objBody.contains(QByteArray("\n/\r\n"))) {
                                cleanBoxes = false;
                            }
                        } else if (objBody.contains("/Type /Catalog")) {
                            ++updatedCatalogs;
                        }
                    }
                }
            }
        }
        const QByteArray beforeInc = pdf.left(lastXrefPos > 0 ? lastXrefPos : pdf.size());
        const bool origExactMedia = beforeInc.contains("/MediaBox [0 0 360.000000 516.000000]");
        const bool hasCount3 = beforeInc.contains("/Count 3");
        const bool hasR2L = pdf.contains("/Direction /R2L") || pdf.contains("/Direction/R2L");
        const bool hasDct = pdf.contains("/DCTDecode");
        if (!xrefOffsetsValid || updatedPages != 3 || updatedCatalogs != 1 || !cleanBoxes
            || !origExactMedia || !hasCount3 || !hasR2L || hasDct) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 291b: PDF structure wrong (xrefOk=%1 updPages=%2 updCat=%3 clean=%4 origExact=%5 count3=%6 r2l=%7 dct=%8).")
                    .arg(xrefOffsetsValid).arg(updatedPages).arg(updatedCatalogs).arg(cleanBoxes)
                    .arg(origExactMedia).arg(hasCount3).arg(hasR2L).arg(hasDct));
            return 91;
        }
        ++verifiedAssertions;

    }

    /* #291c: PdfPageBoxPatch must locate objects via xref offsets, ignoring decoy obj/Page text inside streams */
    {
        QTemporaryDir tdir;
        const QString pdfPath = tdir.filePath(QStringLiteral("decoy_stream.pdf"));
        QByteArray body("%PDF-1.4\n");
        QMap<int, qint64> offs;
        auto appendObj = [&](int num, const QByteArray &content) {
            offs.insert(num, body.size());
            body.append(QByteArray::number(num) + " 0 obj\n" + content + "\nendobj\n");
        };
        const QByteArray streamData = QByteArray("q\n") + "\n88 0 obj\n<<\n/Type /Page\n>>\nendobj\n" + QByteArray("Q\n");
        appendObj(1, "<<\n/Type /Catalog\n/Pages 2 0 R\n>>");
        appendObj(2, "<<\n/Type /Pages\n/Kids [5 0 R]\n/Count 1\n>>");
        appendObj(3, "<<\n/Type /Font\n/Subtype /Type1\n/BaseFont /Helvetica\n>>");
        appendObj(4, "<<\n/Length " + QByteArray::number(streamData.size()) + " >>\nstream\n" + streamData + "\nendstream");
        appendObj(5, "<<\n/Type /Page\n/Parent 2 0 R\n/Resources << /Font << /F1 3 0 R >> >>\n/Contents 4 0 R\n/MediaBox [0 0 200 300]\n>>");
        const qint64 xrefPos = body.size();
        body.append("xref\n0 6\n0000000000 65535 f \n");
        for (int n = 1; n <= 5; ++n) {
            body.append(QByteArray::number(offs.value(n)).rightJustified(10, '0') + " 00000 n \n");
        }
        body.append("trailer\n<<\n/Size 6\n/Root 1 0 R\n>>\nstartxref\n" + QByteArray::number(xrefPos) + "\n%%EOF\n");
        {
            QFile wf(pdfPath);
            if (!wf.open(QIODevice::WriteOnly)) return 92;
            wf.write(body);
            wf.close();
        }
        const QList<QRectF> boxes{QRectF(0.0, 0.0, 360.0, 515.906)};
        QString perr;
        const bool ok = PdfPageBoxPatch::applyToFile(pdfPath, boxes, boxes, boxes, true, &perr);
        QFile rf(pdfPath);
        if (!rf.open(QIODevice::ReadOnly)) return 92;
        const QByteArray outRaw = rf.readAll();
        rf.close();
        const QByteArray appendedOnly = outRaw.mid(xrefPos);
        const bool decoyPreservedInOrigStream = outRaw.left(xrefPos) == body.left(xrefPos);
        const bool onlyRealObjsInIncremental = appendedOnly.contains("5 0 obj")
            && !appendedOnly.contains("88 0 obj") && !appendedOnly.contains("1 0 obj\n<<\n/Type /Page");
        if (!ok || !decoyPreservedInOrigStream || !onlyRealObjsInIncremental
            || !appendedOnly.contains("/Direction /R2L")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 291c: xref-based PDF patch failed (ok=%1 decoySafe=%2 cleanInc=%3 err=%4).")
                    .arg(ok).arg(decoyPreservedInOrigStream).arg(onlyRealObjsInIncremental).arg(perr));
            return 92;
        }
        ++verifiedAssertions;

    }

    /* #293: Wave 10 Task 8 — Preflight truth: 0 pages, invalid DPI, WebtoonColor monochrome advisory, honest warnings */
    {
        auto buildPanel293 = [&](const QString &id, bool withDialogue) {
            PanelNode pn;
            pn.id = id;
            pn.normalizedRect = QRectF(0.08, 0.08, 0.84, 0.36);
            pn.tonePreset = QStringLiteral("Dots 35");
            if (withDialogue) {
                pn.dialogue = QStringLiteral("Beat");
            }
            pn.scene3d.enabled = false;
            return pn;
        };
        ProjectDocument doc293;
        LayerNode lay293 = mkTestLayer(QStringLiteral("L-draw-293"), QStringLiteral("Drawing"));
        PageNode pg293a;
        pg293a.id = QStringLiteral("p293a");
        pg293a.layers = {lay293};
        pg293a.panels = {buildPanel293(QStringLiteral("pn293a"), false)};
        doc293.pages.append(pg293a);

        ExportProfile prof293;
        prof293.dpi = 600;
        prof293.colorMode = ColorMode::Grayscale;
        ExportPipeline emptyPipe293(DocumentSnapshot{ProjectDocument{}});
        const ExportPreflightResult pfEmpty293 = emptyPipe293.runPreflight(prof293);
        if (pfEmpty293.passed || pfEmpty293.errors.isEmpty() || pfEmpty293.totalPages != 0) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 293a: zero-page preflight should fail."));
            return 41;
        }

        ExportPipeline dpiPipe293(DocumentSnapshot{doc293});
        ExportProfile badDpi293 = prof293;
        badDpi293.dpi = 0;
        const ExportPreflightResult pfBadDpi293 = dpiPipe293.runPreflight(badDpi293);
        if (pfBadDpi293.passed || pfBadDpi293.errors.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 293b: dpi=0 preflight should be blocking error."));
            return 42;
        }

        const ExportPreflightResult pfBase293 = dpiPipe293.runPreflight(prof293);
        bool hasTargetSystemMsg293 = false;
        bool hasDialogueWarn293 = false;
        for (const QString &w : pfBase293.warnings) {
            if (w.contains(QStringLiteral("target system"), Qt::CaseInsensitive)) hasTargetSystemMsg293 = true;
            if (w.contains(QStringLiteral("no dialogue"), Qt::CaseInsensitive)) hasDialogueWarn293 = true;
        }
        if (!pfBase293.passed || hasTargetSystemMsg293 || !hasDialogueWarn293) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 293c: base preflight warnings wrong (pass=%1 targetSys=%2 dlgWarn=%3).")
                    .arg(pfBase293.passed).arg(hasTargetSystemMsg293).arg(hasDialogueWarn293));
            return 43;
        }

        ProjectDocument colorDoc293 = doc293;
        colorDoc293.pages[0].panels[0].scene3d.enabled = true;
        colorDoc293.pages[0].panels[0].scene3d.lt.styleMode = 2;
        ExportPipeline colorPipe293(DocumentSnapshot{colorDoc293});
        const ExportPreflightResult pfMono293 = colorPipe293.runPreflight(prof293);
        ExportProfile rgbProf293 = prof293;
        rgbProf293.colorMode = ColorMode::Rgb;
        const ExportPreflightResult pfRgb293 = colorPipe293.runPreflight(rgbProf293);
        auto hasGray3DAdvisory293 = [](const ExportPreflightResult &r) {
            for (const QString &w : r.warnings) {
                if (w.contains(QStringLiteral("grayscale"), Qt::CaseInsensitive)
                    && w.contains(QStringLiteral("3D"), Qt::CaseInsensitive)) return true;
            }
            return false;
        };
        if (!pfMono293.passed || !hasGray3DAdvisory293(pfMono293) || hasGray3DAdvisory293(pfRgb293)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 293d: WebtoonColor monochrome advisory wrong (mono=%1 rgb=%2 pass=%3).")
                    .arg(hasGray3DAdvisory293(pfMono293)).arg(hasGray3DAdvisory293(pfRgb293)).arg(pfMono293.passed));
            return 44;
        }

        PageRenderOptions popts293;
        const bool headlessOv = PageRenderer::balloonTextOverflows(pg293a.panels[0].balloons.value(0),
            QRectF(0, 0, 720, 1032), popts293);
        if (headlessOv) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 293e: headless balloonTextOverflows must return false safely."));
            return 45;
        }
        ++verifiedAssertions;

    }

    /* #294: Wave 10 Task 8 — Snapshot ExportPipeline render parity between main thread and QThread worker */
    {
        StudioSession s294;
        ProjectDocument doc294 = makeDefaultProjectDocument();
        doc294.pageSpec.trimWidthMm = 127.0;
        doc294.pageSpec.trimHeightMm = 182.0;
        doc294.pageSpec.bleedMm = 3.0;
        doc294.pages.resize(2);
        for (int i = 0; i < doc294.pages.size(); ++i) {
            PageNode &pg = doc294.pages[i];
            pg.layers = {mkTestLayer(QStringLiteral("L-d-%1").arg(i), QStringLiteral("Drawing"))};
            PanelNode pn;
            pn.id = QStringLiteral("pn294-%1").arg(i);
            pn.normalizedRect = QRectF(0.06, 0.06, 0.88, 0.85);
            pn.tonePreset = QStringLiteral("Dots 35");
            pn.scene3d.enabled = false;
            StrokeNode st1 = mkTestStroke(QStringLiteral("L-d-%1").arg(i), QStringLiteral("Drawing"),
                QPointF(0.12, 0.25 + 0.1 * i), QPointF(0.88, 0.65), 6.0, QColor(20, 20, 20));
            st1.widthMm = 1.4;
            pn.strokes = {st1};
            pg.panels = {pn};
        }

        ExportPipeline mainPipe294(DocumentSnapshot{doc294});
        mainPipe294.setScreentoneLibrary(s294.screentoneLibrary());
        mainPipe294.setBalloonStyleLibrary(s294.balloonStyleLibrary());
        mainPipe294.setTextStyleLibrary(s294.textStyleLibrary());
        mainPipe294.setProjectBlobsRoot(QStringLiteral("E:/nonexistent_blobs_294"));
        const QImage mainImg294 = mainPipe294.renderPage(0, 640, 920).convertToFormat(QImage::Format_ARGB32);

        QImage workerImg294;
        QImage workerExportLoaded294;
        bool exportOk294 = false;
        QString workerErr294;
        QTemporaryDir tdir294;
        ExportProfile pprof294;
        pprof294.format = ExportFormat::Png;
        pprof294.colorMode = ColorMode::Grayscale;
        pprof294.dpi = 150;
        pprof294.outputDirectory = tdir294.path();
        QThread *th294 = QThread::create([&]() {
            ExportPipeline wp294(DocumentSnapshot{doc294});
            wp294.setScreentoneLibrary(s294.screentoneLibrary());
            wp294.setBalloonStyleLibrary(s294.balloonStyleLibrary());
            wp294.setTextStyleLibrary(s294.textStyleLibrary());
            wp294.setProjectBlobsRoot(QStringLiteral("E:/nonexistent_blobs_294"));
            workerImg294 = wp294.renderPage(0, 640, 920).convertToFormat(QImage::Format_ARGB32);
            exportOk294 = wp294.exportPage(0, pprof294, &workerErr294);
            if (exportOk294) {
                workerExportLoaded294 = Render3D::WicImageCodec::loadFromFile(ExportPipeline::outputFilePathFor(pprof294, 0)).convertToFormat(QImage::Format_ARGB32);
            }
        });
        th294->start();
        const bool joined294 = th294->wait(60000);
        delete th294;

        qint64 diffCount294 = 0;
        qint64 totalCount294 = 0;
        for (int y = 0; y < mainImg294.height(); y += 2) {
            for (int x = 0; x < mainImg294.width(); x += 2) {
                ++totalCount294;
                if (mainImg294.pixel(x, y) != workerImg294.pixel(x, y)) ++diffCount294;
            }
        }
        const double diffRatio294 = totalCount294 > 0 ? (static_cast<double>(diffCount294) / totalCount294) : 1.0;
        if (!joined294 || workerImg294.isNull() || diffRatio294 >= 0.005 || !exportOk294 || workerExportLoaded294.isNull()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 294: worker render/export parity failed (joined=%1 diff=%2 exportOk=%3 err=%4).")
                    .arg(joined294).arg(diffRatio294, 0, 'f', 5).arg(exportOk294).arg(workerErr294));
            return 46;
        }
        QFile pf294(ExportPipeline::outputFilePathFor(pprof294, 0));
        QByteArray pb294;
        if (pf294.open(QIODevice::ReadOnly)) { pb294 = pf294.readAll(); pf294.close(); }
        const qsizetype physIdx294 = pb294.indexOf("pHYs");
        quint32 ppuX294 = 0;
        if (physIdx294 > 0 && physIdx294 + 13 <= pb294.size()) {
            ppuX294 = (static_cast<quint32>(static_cast<quint8>(pb294[physIdx294 + 4])) << 24)
                | (static_cast<quint32>(static_cast<quint8>(pb294[physIdx294 + 5])) << 16)
                | (static_cast<quint32>(static_cast<quint8>(pb294[physIdx294 + 6])) << 8)
                | static_cast<quint32>(static_cast<quint8>(pb294[physIdx294 + 7]));
        }
        const quint32 expectedPpu294 = static_cast<quint32>(qRound(150.0 / 0.0254));
        if (physIdx294 < 0 || qAbs(static_cast<int>(ppuX294) - static_cast<int>(expectedPpu294)) > 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 294b: worker PNG pHYs DPI wrong (ppuX=%1 expected~%2).")
                    .arg(ppuX294).arg(expectedPpu294));
            return 54;
        }
        ++verifiedAssertions;

    }

    /* #295: Wave 10 Task 8 — ExportWorker real QThread batch, single-PDF batch, cooperative cancel + safe teardown */
    {
        QTemporaryDir tdir295;
        if (!tdir295.isValid()) return 47;
        ProjectDocument doc295;
        LayerNode lay295 = mkTestLayer(QStringLiteral("L-d-295"), QStringLiteral("Drawing"));
        for (int i = 0; i < 8; ++i) {
            PageNode pg;
            pg.id = QStringLiteral("pg295-%1").arg(i);
            pg.layers = {lay295};
            PanelNode pn;
            pn.id = QStringLiteral("pn295-%1").arg(i);
            pn.normalizedRect = QRectF(0.06, 0.06, 0.88, 0.86);
            pn.tonePreset = QStringLiteral("Dots 30");
            pn.scene3d.enabled = false;
            pn.strokes = {mkTestStroke(QStringLiteral("L-d-295"), QStringLiteral("Drawing"),
                QPointF(0.1, 0.15 + 0.07 * (i % 6)), QPointF(0.9, 0.6), 5.0, Qt::black)};
            pg.panels = {pn};
            doc295.pages.append(pg);
        }

        /* A. 3-page PNG batch */
        {
            ExportProfile pngProf295;
            pngProf295.format = ExportFormat::Png;
            pngProf295.colorMode = ColorMode::Grayscale;
            pngProf295.dpi = 72;
            pngProf295.outputDirectory = tdir295.filePath(QStringLiteral("batch_png"));

            auto *worker295 = new ExportWorker(DocumentSnapshot{doc295});
            QObject receiver295;
            int succeeded295 = -1, totalRes295 = -1, progressDone295 = -1, progressTotal295 = -1;
            bool batchOk295 = false, gotBatch295 = false, threadFin295 = false;
            QStringList exportedPaths295;
            QList<int> exportedIndices295;
            QObject::connect(worker295, &ExportWorker::batchFinished, &receiver295,
                [&](bool ok, int succ, int tot) { gotBatch295 = true; batchOk295 = ok; succeeded295 = succ; totalRes295 = tot; });
            QObject::connect(worker295, &ExportWorker::progress, &receiver295,
                [&](int done, int tot) { progressDone295 = done; progressTotal295 = tot; });
            QObject::connect(worker295, &ExportWorker::pageExported, &receiver295,
                [&](int idx, const QString &fp) { exportedPaths295.append(fp); exportedIndices295.append(idx); });
            QObject::connect(worker295, &QThread::finished, &receiver295, [&]() { threadFin295 = true; });
            for (int i = 0; i < 3; ++i) {
                ExportJob job295;
                job295.pageIndex = i;
                job295.profile = pngProf295;
                worker295->enqueue(job295);
            }
            worker295->start();
            QElapsedTimer timer295;
            timer295.start();
            while ((!gotBatch295 || !threadFin295 || !worker295->wait(0)) && timer295.elapsed() < 30000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                worker295->wait(20);
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            int filesOnDisk295 = QDir(pngProf295.outputDirectory).entryList({QStringLiteral("*.png")}, QDir::Files).size();
            bool allPathsExist295 = exportedPaths295.size() == 3;
            for (const QString &fp : exportedPaths295) {
                if (!QFileInfo::exists(fp) || QFileInfo(fp).size() < 100) allPathsExist295 = false;
            }
            const bool ok295 = threadFin295 && gotBatch295 && batchOk295 && succeeded295 == 3 && totalRes295 == 3
                && progressDone295 == 3 && progressTotal295 == 3 && allPathsExist295 && filesOnDisk295 == 3
                && exportedIndices295.size() == 3 && !worker295->isRunning();
            delete worker295;
            if (!ok295) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 295a: PNG batch wrong (fin=%1 batch=%2 ok=%3 succ=%4 tot=%5 prog=%6/%7 files=%8 pathsOk=%9).")
                        .arg(threadFin295).arg(gotBatch295).arg(batchOk295).arg(succeeded295).arg(totalRes295)
                        .arg(progressDone295).arg(progressTotal295).arg(filesOnDisk295).arg(allPathsExist295));
                return 48;
            }
            ++verifiedAssertions;
        }

        /* B. 3 pages into ONE PDF document (must not overwrite per page) */
        {
            ExportProfile pdfProf295;
            pdfProf295.format = ExportFormat::Pdf;
            pdfProf295.colorMode = ColorMode::Grayscale;
            pdfProf295.dpi = 72;
            const QString pdfOut295 = tdir295.filePath(QStringLiteral("single_chapter.pdf"));
            pdfProf295.outputFileName = pdfOut295;

            auto *pdfWorker295 = new ExportWorker(DocumentSnapshot{doc295});
            pdfWorker295->setPdfDocumentTarget(pdfOut295);
            QObject receiverB295;
            bool gotBatchB295 = false, okB295 = false, finB295 = false;
            int succB295 = -1, totB295 = -1;
            QObject::connect(pdfWorker295, &ExportWorker::batchFinished, &receiverB295,
                [&](bool ok, int succ, int tot) { gotBatchB295 = true; okB295 = ok; succB295 = succ; totB295 = tot; });
            QObject::connect(pdfWorker295, &QThread::finished, &receiverB295, [&]() { finB295 = true; });
            for (int i = 0; i < 3; ++i) {
                ExportJob jobB295;
                jobB295.pageIndex = i;
                jobB295.profile = pdfProf295;
                pdfWorker295->enqueue(jobB295);
            }
            pdfWorker295->start();
            QElapsedTimer timerB295;
            timerB295.start();
            while ((!gotBatchB295 || !finB295 || !pdfWorker295->wait(0)) && timerB295.elapsed() < 30000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                pdfWorker295->wait(20);
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QFile fB295(pdfOut295);
            QByteArray rawB295;
            if (fB295.open(QIODevice::ReadOnly)) { rawB295 = fB295.readAll(); fB295.close(); }
            const int pdfFilesInDir295 = QDir(tdir295.path()).entryList({QStringLiteral("*.pdf")}, QDir::Files).size();
            const bool goodB295 = finB295 && gotBatchB295 && okB295 && succB295 == 3 && totB295 == 3
                && rawB295.contains("/Count 3") && rawB295.contains("/BleedBox") && rawB295.contains("/Direction /R2L")
                && pdfFilesInDir295 == 1;
            delete pdfWorker295;
            if (!goodB295) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 295b: single-PDF batch wrong (fin=%1 batch=%2 ok=%3 succ=%4 tot=%5 size=%6 pdfs=%7).")
                        .arg(finB295).arg(gotBatchB295).arg(okB295).arg(succB295).arg(totB295).arg(rawB295.size()).arg(pdfFilesInDir295));
                return 49;
            }
            ++verifiedAssertions;
        }

        /* C. Deterministic mid-batch cancel after first exported page; thread joins within 5s */
        {
            ExportProfile cancelProf295;
            cancelProf295.format = ExportFormat::Png;
            cancelProf295.dpi = 90;
            cancelProf295.outputDirectory = tdir295.filePath(QStringLiteral("cancel_batch"));

            auto *cw295 = new ExportWorker(DocumentSnapshot{doc295});
            for (int i = 0; i < 8; ++i) {
                ExportJob jobC295;
                jobC295.pageIndex = i;
                jobC295.profile = cancelProf295;
                cw295->enqueue(jobC295);
            }
            /* DirectConnection runs on worker thread immediately after page 1 finishes */
            QObject::connect(cw295, &ExportWorker::pageExported, cw295, [cw295](int, const QString &) { cw295->cancel(); }, Qt::DirectConnection);
            QObject recvC295;
            bool gotBC295 = false, okBC295 = true;
            int succC295 = -1, totC295 = -1;
            QObject::connect(cw295, &ExportWorker::batchFinished, &recvC295,
                [&](bool ok, int succ, int tot) { gotBC295 = true; okBC295 = ok; succC295 = succ; totC295 = tot; });
            QElapsedTimer tC295;
            tC295.start();
            cw295->start();
            const bool joinedC295 = cw295->wait(5000);
            QElapsedTimer pumpC295;
            pumpC295.start();
            while (!gotBC295 && pumpC295.elapsed() < 2000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            }
            const qint64 msC295 = tC295.elapsed();
            const bool okC295 = joinedC295 && msC295 < 5000 && gotBC295 && !okBC295 && succC295 >= 1 && succC295 < 8
                && totC295 == 8 && !cw295->isRunning();
            delete cw295;
            if (!okC295) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 295c: cancel failed (joined=%1 ms=%2 got=%3 ok=%4 succ=%5 tot=%6).")
                        .arg(joinedC295).arg(msC295).arg(gotBC295).arg(okBC295).arg(succC295).arg(totC295));
                return 50;
            }
            ++verifiedAssertions;
        }
    }

    /* #296: Wave 10 Task 8 — Webtoon PNG default, bounded streaming, exact cut parity, null page rejection */
    {
        QTemporaryDir wtDir296;
        if (!wtDir296.isValid()) return 51;
        StudioSession s296;
        ProjectDocument doc296;
        LayerNode lay296 = mkTestLayer(QStringLiteral("L-d-296"), QStringLiteral("Drawing"));
        for (int i = 0; i < 12; ++i) {
            PageNode pg;
            pg.id = QStringLiteral("wpg-%1").arg(i);
            pg.layers = {lay296};
            for (int k = 0; k < 2; ++k) {
                PanelNode pn;
                pn.id = QStringLiteral("wp-%1-%2").arg(i).arg(k);
                pn.normalizedRect = QRectF(0.06, k == 0 ? 0.04 : 0.53, 0.88, 0.42);
                pn.tonePreset = (k == 0) ? QStringLiteral("Dots 35") : QStringLiteral("Hatch");
                pn.scene3d.enabled = false;
                pn.strokes = {mkTestStroke(QStringLiteral("L-d-296"), QStringLiteral("Drawing"),
                    QPointF(0.1, 0.2 + 0.2 * k), QPointF(0.9, 0.35 + 0.2 * k), 7.0, Qt::black)};
                pg.panels.append(pn);
            }
            doc296.pages.append(pg);
        }

        WebtoonExportOptions wopts296;
        if (wopts296.useJpeg) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 296a: Webtoon default format must be PNG (useJpeg=false per §37)."));
            return 52;
        }

        const WebtoonExportResult res296 = WebtoonExporter::exportVerticalStrip(
            doc296, wtDir296.path(), nullptr, s296.screentoneLibrary(), s296.balloonStyleLibrary(), s296.textStyleLibrary(), wopts296);
        bool slicesValid296 = !res296.writtenFiles.isEmpty();
        for (int i = 0; i < res296.writtenFiles.size(); ++i) {
            const QString &fp = res296.writtenFiles[i];
            if (!fp.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) slicesValid296 = false;
            const QImage im = Render3D::WicImageCodec::loadFromFile(fp);
            if (im.isNull() || im.width() != 800 || im.height() <= 0 || im.height() > wopts296.maxSliceHeightPx) {
                slicesValid296 = false;
            }
        }
        int prevEnd296 = 0;
        bool cutsMonotonic296 = !res296.cutEndPositionsY.isEmpty();
        for (int c : res296.cutEndPositionsY) {
            const int h = c - prevEnd296;
            if (h <= 0 || h > wopts296.maxSliceHeightPx) cutsMonotonic296 = false;
            prevEnd296 = c;
        }
        if (!cutsMonotonic296 || prevEnd296 != res296.totalStitchedHeight
            || res296.sliceCount != res296.cutEndPositionsY.size()) {
            slicesValid296 = false;
        }
        const QImage refStrip296 = WebtoonExporter::renderReferenceStrip(
            doc296, nullptr, s296.screentoneLibrary(), s296.balloonStyleLibrary(), s296.textStyleLibrary(), 800, nullptr, nullptr, true);
        const QList<int> plannedCuts296 = WebtoonExporter::planCutPositionsForStrip(refStrip296, wopts296.maxSliceHeightPx);
        if (!res296.success || !slicesValid296 || refStrip296.isNull()
            || refStrip296.height() != res296.totalStitchedHeight || plannedCuts296 != res296.cutEndPositionsY) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 296b: Webtoon PNG streaming/cut parity failed (succ=%1 valid=%2 slices=%3 planned=%4 cuts=%5 h=%6 refH=%7).")
                    .arg(res296.success).arg(slicesValid296).arg(res296.sliceCount).arg(plannedCuts296.size())
                    .arg(res296.cutEndPositionsY.size()).arg(res296.totalStitchedHeight).arg(refStrip296.height()));
            return 53;
        }
        ++verifiedAssertions;

        QImage onePage296(800, 1500, QImage::Format_ARGB32);
        onePage296.fill(Qt::white);
        {
            QPainter p296(&onePage296);
            p296.fillRect(QRect(40, 420, 720, 160), Qt::black);
        }
        const QList<int> pageCuts296 = WebtoonExporter::planCutPositionsForPage(onePage296, 600);
        int lastC296 = 0;
        bool heightsOk296 = pageCuts296.size() >= 3 && pageCuts296.last() == 1500;
        for (int c : pageCuts296) {
            const int sh = c - lastC296;
            if (sh <= 0 || sh > 600) heightsOk296 = false;
            lastC296 = c;
        }
        const QImage validImg296 = res296.writtenFiles.isEmpty() ? QImage() : Render3D::WicImageCodec::loadFromFile(res296.writtenFiles.first());
        const QList<QImage> badList296 = {validImg296, QImage(), validImg296};
        const QString badDir296 = wtDir296.filePath(QStringLiteral("bad_null_pages"));
        const WebtoonExportResult badRes296 = WebtoonExporter::exportVerticalStripFromImages(badList296, badDir296, wopts296);
        const QString goodDir296 = wtDir296.filePath(QStringLiteral("good_images"));
        const WebtoonExportResult imgOkRes296 = WebtoonExporter::exportVerticalStripFromImages(
            {validImg296, validImg296, validImg296}, goodDir296, wopts296);
        if (!heightsOk296 || pageCuts296 != WebtoonExporter::planCutPositionsForStrip(onePage296, 600)
            || badRes296.success || badRes296.errorMessage.isEmpty() || !badRes296.writtenFiles.isEmpty()
            || QDir(badDir296).entryList({QStringLiteral("*.png"), QStringLiteral("*.jpg")}, QDir::Files).size() != 0
            || !imgOkRes296.success || imgOkRes296.sliceCount != imgOkRes296.cutEndPositionsY.size() || imgOkRes296.sliceCount < 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 296c: planCutPositions/null-image handling failed (hOk=%1 badSucc=%2 badFiles=%3 imgSucc=%4).")
                    .arg(heightsOk296).arg(badRes296.success).arg(badRes296.writtenFiles.size()).arg(imgOkRes296.success));
            return 54;
        }
        ++verifiedAssertions;

    }
    return 0;
}

static int runSelfTestPart1b_C(int &verifiedAssertions)
{
    /* #300: Wave 11 Task 1 — Pure #000 ink, lit paper-white calibration, per-instance ID edge,
     * isolated effectLayer speedlines + focus bone, depth-sorted Pass 1.5 BLEND, morph VB cache */
    {
        Render3D::D3D11Context ctx300;
        if (!ctx300.init(false)) return 71;
        Render3D::LtMangaRenderer ren300;
        if (!ren300.initialize(&ctx300)) return 71;

        const Render3D::VrmModel man300 = Render3D::GlbVrmLoader::createProceduralMannequin();
        Render3D::PosedCharacterInstance c300;
        c300.model = &man300;
        c300.posePreset = QStringLiteral("Hero Confident");

        Render3D::Camera3DParams cam300;
        cam300.preset = QStringLiteral("Bust");
        cam300.yawDeg = 8.0f;
        cam300.pitchDeg = 4.0f;
        cam300.distance = 1.45f;

        Render3D::LtRenderParams lt300;
        lt300.styleMode = Render3D::LtStyleMode::MangaScreentone;
        lt300.width = 256;
        lt300.height = 256;
        lt300.lightYawDeg = 20.0f;
        lt300.lightPitchDeg = 25.0f;
        lt300.speedlinesMode = 0;

        /* 300a: pure #000 ink & lit paper-white tone pixels inside character mask */
        const Render3D::LtRenderOutput out300a = ren300.renderScene({c300}, cam300, lt300);
        int strongInkPx = 0, impureInkPx = 0, pureWhiteLitPx = 0, maskPx = 0;
        if (out300a.success) {
            const QImage ink = out300a.inkLayer.convertToFormat(QImage::Format_RGBA8888);
            const QImage tone = out300a.toneLayer.convertToFormat(QImage::Format_RGBA8888);
            const QImage mask = out300a.maskLayer.convertToFormat(QImage::Format_RGBA8888);
            for (int y = 0; y < ink.height(); ++y) {
                const uchar *pi = ink.constScanLine(y);
                const uchar *pt = tone.constScanLine(y);
                const uchar *pm = mask.constScanLine(y);
                for (int x = 0; x < ink.width(); ++x) {
                    const int o = x * 4;
                    if (pi[o + 3] >= 220) {
                        ++strongInkPx;
                        if (pi[o] > 2 || pi[o + 1] > 2 || pi[o + 2] > 2) ++impureInkPx;
                    }
                    if (pm[o] > 200 && pi[o + 3] < 20) {
                        ++maskPx;
                        if (pt[o] == 255 && pt[o + 1] == 255 && pt[o + 2] == 255 && pt[o + 3] == 255) {
                            ++pureWhiteLitPx;
                        }
                    }
                }
            }
        }
        if (!out300a.success || strongInkPx < 200 || impureInkPx > 0 || maskPx < 500 || pureWhiteLitPx < maskPx / 4) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 300a: pure #000 ink or lit paper-white calibration failed (ok=%1 ink=%2 impure=%3 white=%4/%5).")
                    .arg(out300a.success).arg(strongInkPx).arg(impureInkPx).arg(pureWhiteLitPx).arg(maskPx));
            return 71;
        }

        /* 300b: per-instance ID seam edge between two identical overlapping quads at identical depth & normal */
        Render3D::VrmModel quadModel300;
        quadModel300.valid = true;
        quadModel300.contentSha256 = QStringLiteral("selftest-300b-quad");
        Render3D::VrmMaterial qMat300;
        qMat300.name = QStringLiteral("WhiteCloth");
        qMat300.baseColor[0] = 0.95f; qMat300.baseColor[1] = 0.95f; qMat300.baseColor[2] = 0.95f; qMat300.baseColor[3] = 1.0f;
        qMat300.shadeColor[0] = 0.95f; qMat300.shadeColor[1] = 0.95f; qMat300.shadeColor[2] = 0.95f; qMat300.shadeColor[3] = 1.0f;
        qMat300.doubleSided = true;
        quadModel300.materials.push_back(qMat300);
        Render3D::VrmPrimitive qPrim300;
        qPrim300.materialIndex = 0;
        const float qCoords[4][2] = {{-0.4f, 0.5f}, {0.4f, 0.5f}, {0.4f, 1.5f}, {-0.4f, 1.5f}};
        for (int k = 0; k < 4; ++k) {
            Render3D::VrmVertex v;
            v.pos[0] = qCoords[k][0]; v.pos[1] = qCoords[k][1]; v.pos[2] = 0.0f;
            v.normal[0] = 0.0f; v.normal[1] = 0.0f; v.normal[2] = 1.0f;
            qPrim300.vertices.push_back(v);
        }
        qPrim300.indices = {0, 1, 2, 0, 2, 3};
        Render3D::VrmMesh qMesh300;
        qMesh300.primitives.push_back(qPrim300);
        quadModel300.meshes.push_back(qMesh300);
        Render3D::VrmNode qNode300;
        qNode300.name = QStringLiteral("Quad");
        qNode300.meshIndex = 0;
        quadModel300.nodes.push_back(qNode300);
        quadModel300.sceneRootNodes = {0};
        quadModel300.boundsMin = QVector3D(-0.4f, 0.5f, -0.1f);
        quadModel300.boundsMax = QVector3D(0.4f, 1.5f, 0.1f);

        Render3D::PosedCharacterInstance qInstA, qInstB;
        qInstA.model = &quadModel300;
        qInstA.position = QVector3D(-0.22f, 0.0f, 0.0f);
        qInstB.model = &quadModel300;
        qInstB.position = QVector3D(0.22f, 0.0f, 0.004f); // tiny depth delta < threshold
        Render3D::Camera3DParams qCam300;
        qCam300.preset = QStringLiteral("Full Body");
        qCam300.yawDeg = 0.0f;
        qCam300.pitchDeg = 0.0f;
        qCam300.distance = 2.4f;
        Render3D::LtRenderParams qLt300 = lt300;
        qLt300.invertOutline = false;
        qLt300.depthEdgeThreshold = 0.50f;  // disable depth edges
        qLt300.normalEdgeThreshold = 5.0f;  // disable normal edges
        qLt300.shadowsEnabled = false;
        const Render3D::LtRenderOutput out300b = ren300.renderScene({qInstA, qInstB}, qCam300, qLt300);
        int seamInkPx = 0;
        if (out300b.success) {
            const QImage ink = out300b.inkLayer.convertToFormat(QImage::Format_RGBA8888);
            const QImage mask = out300b.maskLayer.convertToFormat(QImage::Format_RGBA8888);
            /* Count interior ink pixels (strictly surrounded by mask on left & right) along seam */
            for (int y = 60; y < 196; ++y) {
                const uchar *pi = ink.constScanLine(y);
                const uchar *pm = mask.constScanLine(y);
                for (int x = 60; x < 196; ++x) {
                    if (pm[x * 4] > 200 && pm[(x - 6) * 4] > 200 && pm[(x + 6) * 4] > 200 && pi[x * 4 + 3] > 180) {
                        ++seamInkPx;
                    }
                }
            }
        }
        if (!out300b.success || seamInkPx < 25) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 300b: per-instance ID seam edge missing between identical overlapping instances (seamInkPx=%1).")
                    .arg(seamInkPx));
            return 72;
        }

        /* 300c: speedlines isolated to effectLayer (NOT inkLayer) + bone-selectable focus */
        Render3D::LtRenderParams spHead300 = lt300;
        spHead300.speedlinesMode = 1;
        spHead300.speedlinesStrength = 0.92f;
        spHead300.speedlinesFocusBone = QStringLiteral("head");
        const Render3D::LtRenderOutput outSpHead = ren300.renderScene({c300}, cam300, spHead300);

        Render3D::LtRenderParams spHand300 = spHead300;
        spHand300.speedlinesFocusBone = QStringLiteral("rightHand");
        Render3D::PosedCharacterInstance cAction300 = c300;
        cAction300.posePreset = QStringLiteral("Action Punch");
        const Render3D::LtRenderOutput outSpHeadAct = ren300.renderScene({cAction300}, cam300, spHead300);
        const Render3D::LtRenderOutput outSpHandAct = ren300.renderScene({cAction300}, cam300, spHand300);

        int bgEffectPx = 0, inkSpeedBleedPx = 0, focusDiffPx = 0;
        if (outSpHead.success && !outSpHead.effectLayer.isNull()) {
            const QImage ef = outSpHead.effectLayer.convertToFormat(QImage::Format_RGBA8888);
            const QImage inkOn = outSpHead.inkLayer.convertToFormat(QImage::Format_RGBA8888);
            const QImage inkOff = out300a.inkLayer.convertToFormat(QImage::Format_RGBA8888);
            const QImage msk = outSpHead.maskLayer.convertToFormat(QImage::Format_RGBA8888);
            for (int y = 0; y < ef.height(); ++y) {
                const uchar *pe = ef.constScanLine(y);
                const uchar *piOn = inkOn.constScanLine(y);
                const uchar *piOff = inkOff.constScanLine(y);
                const uchar *pm = msk.constScanLine(y);
                for (int x = 0; x < ef.width(); ++x) {
                    const int o = x * 4;
                    if (pm[o] < 20 && pe[o + 3] > 100) ++bgEffectPx;
                    if (piOn[o] != piOff[o] || piOn[o + 1] != piOff[o + 1]
                        || piOn[o + 2] != piOff[o + 2] || piOn[o + 3] != piOff[o + 3]) {
                        ++inkSpeedBleedPx;
                    }
                }
            }
        }
        if (outSpHeadAct.success && outSpHandAct.success && !outSpHeadAct.effectLayer.isNull() && !outSpHandAct.effectLayer.isNull()) {
            const QImage eA = outSpHeadAct.effectLayer.convertToFormat(QImage::Format_RGBA8888);
            const QImage eB = outSpHandAct.effectLayer.convertToFormat(QImage::Format_RGBA8888);
            for (int y = 0; y < eA.height(); y += 2) {
                for (int x = 0; x < eA.width(); x += 2) {
                    if (qAbs(qAlpha(eA.pixel(x, y)) - qAlpha(eB.pixel(x, y))) > 30) ++focusDiffPx;
                }
            }
        }
        if (!outSpHead.success || outSpHead.effectLayer.isNull() || bgEffectPx < 200 || inkSpeedBleedPx > 0 || focusDiffPx < 40) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 300c: effectLayer speedlines isolation or focus bone failed (bgEff=%1 inkBleed=%2 focusDiff=%3).")
                    .arg(bgEffectPx).arg(inkSpeedBleedPx).arg(focusDiffPx));
            return 73;
        }

        /* 300d: Pass 1.5 back-to-front BLEND sorting + morph VB cache reuse */
        Render3D::VrmModel blendModel300;
        blendModel300.valid = true;
        blendModel300.contentSha256 = QStringLiteral("selftest-300d-blend-morph");
        Render3D::VrmMaterial opaqueBack, nearBlue, farRed;
        opaqueBack.name = QStringLiteral("Back");
        opaqueBack.baseColor[0] = 1.0f; opaqueBack.baseColor[1] = 1.0f; opaqueBack.baseColor[2] = 1.0f; opaqueBack.baseColor[3] = 1.0f;
        opaqueBack.shadeColor[0] = 1.0f; opaqueBack.shadeColor[1] = 1.0f; opaqueBack.shadeColor[2] = 1.0f; opaqueBack.shadeColor[3] = 1.0f;
        opaqueBack.doubleSided = true;
        nearBlue.name = QStringLiteral("NearBlue");
        nearBlue.alphaMode = Render3D::VrmAlphaMode::Blend;
        nearBlue.baseColor[0] = 0.05f; nearBlue.baseColor[1] = 0.15f; nearBlue.baseColor[2] = 0.95f; nearBlue.baseColor[3] = 0.72f;
        nearBlue.shadeColor[0] = 0.05f; nearBlue.shadeColor[1] = 0.15f; nearBlue.shadeColor[2] = 0.95f; nearBlue.shadeColor[3] = 0.72f;
        nearBlue.doubleSided = true;
        farRed.name = QStringLiteral("FarRed");
        farRed.alphaMode = Render3D::VrmAlphaMode::Blend;
        farRed.baseColor[0] = 0.95f; farRed.baseColor[1] = 0.10f; farRed.baseColor[2] = 0.08f; farRed.baseColor[3] = 0.72f;
        farRed.shadeColor[0] = 0.95f; farRed.shadeColor[1] = 0.10f; farRed.shadeColor[2] = 0.08f; farRed.shadeColor[3] = 0.72f;
        farRed.doubleSided = true;
        blendModel300.materials = {opaqueBack, nearBlue, farRed};

        auto mkQuadPrim = [](int matIdx, float zVal, bool withMorph) {
            Render3D::VrmPrimitive p;
            p.materialIndex = matIdx;
            const float c[4][2] = {{-0.5f, 0.5f}, {0.5f, 0.5f}, {0.5f, 1.5f}, {-0.5f, 1.5f}};
            for (int k = 0; k < 4; ++k) {
                Render3D::VrmVertex v;
                v.pos[0] = c[k][0]; v.pos[1] = c[k][1]; v.pos[2] = zVal;
                v.normal[0] = 0.0f; v.normal[1] = 0.0f; v.normal[2] = 1.0f;
                p.vertices.push_back(v);
            }
            p.indices = {0, 1, 2, 0, 2, 3};
            if (withMorph) {
                Render3D::VrmMorphTarget mt;
                mt.name = QStringLiteral("Shift");
                mt.positionDeltas = {QVector3D(0.02f, 0, 0), QVector3D(0.02f, 0, 0), QVector3D(0.02f, 0, 0), QVector3D(0.02f, 0, 0)};
                p.morphTargets.push_back(mt);
            }
            return p;
        };
        /* Deliberately place NEAR blue primitive BEFORE FAR red primitive so unsorted draw puts red on top! */
        Render3D::VrmMesh bMesh300;
        bMesh300.primitives.push_back(mkQuadPrim(0, -0.8f, true));
        bMesh300.primitives.push_back(mkQuadPrim(1, +0.25f, false)); // near blue
        bMesh300.primitives.push_back(mkQuadPrim(2, -0.25f, false)); // far red
        blendModel300.meshes.push_back(bMesh300);
        Render3D::VrmNode bNode300;
        bNode300.meshIndex = 0;
        blendModel300.nodes.push_back(bNode300);
        blendModel300.sceneRootNodes = {0};
        blendModel300.boundsMin = QVector3D(-0.5f, 0.5f, -0.8f);
        blendModel300.boundsMax = QVector3D(0.5f, 1.5f, 0.3f);
        Render3D::VrmExpressionPreset ep300;
        ep300.presetName = QStringLiteral("happy");
        ep300.binds.append({0, 0, 1.0f});
        blendModel300.expressions.append(ep300);

        Render3D::PosedCharacterInstance bInst300;
        bInst300.model = &blendModel300;
        bInst300.expressionPreset = QStringLiteral("happy");
        bInst300.expressionWeight = 0.8f;
        Render3D::LtRenderParams bLt300 = qLt300;
        bLt300.styleMode = Render3D::LtStyleMode::WebtoonColor;
        const quint64 hitsBefore300 = ren300.morphVbCacheHits();
        const Render3D::LtRenderOutput outB1 = ren300.renderScene({bInst300}, qCam300, bLt300);
        const Render3D::LtRenderOutput outB2 = ren300.renderScene({bInst300}, qCam300, bLt300);
        const quint64 hitsAfter300 = ren300.morphVbCacheHits();
        const QRgb centerB = outB2.success ? outB2.toneLayer.pixel(128, 128) : qRgb(0, 0, 0);
        /* Near blue (0.72 alpha) over far red (0.72 alpha) over white -> B channel must dominate R channel! */
        if (!outB1.success || !outB2.success || qBlue(centerB) <= qRed(centerB) + 40 || hitsAfter300 <= hitsBefore300) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 300d: Pass 1.5 depth sort or morph VB cache failed (centerRGB=%1,%2,%3 hits=%4->%5).")
                    .arg(qRed(centerB)).arg(qGreen(centerB)).arg(qBlue(centerB)).arg(hitsBefore300).arg(hitsAfter300));
            return 74;
        }
        ++verifiedAssertions;

    }

    /* #301: Wave 11 Task 2 — shared_ptr model cache safety, byte-budgeted render cache (<=256MB), 4096px export LT */
    {
        Panel3DManager mgr301;
        if (!mgr301.ensureInitialized(false)) return 75;
        if (mgr301.renderCacheBudgetBytes() != static_cast<qint64>(256) * 1024 * 1024) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 301a: default render cache budget %1 != 256MB.").arg(mgr301.renderCacheBudgetBytes()));
            return 75;
        }

        const std::shared_ptr<const Render3D::VrmModel> heldKatana = mgr301.loadOrGetModelShared(QStringLiteral("builtin://prop/katana"));
        const QString savedSha = heldKatana ? heldKatana->contentSha256 : QString();
        const QStringList otherProps = {
            QStringLiteral("builtin://prop/rooftop_fence"), QStringLiteral("builtin://prop/torii_gate"),
            QStringLiteral("builtin://prop/city_blocks"), QStringLiteral("builtin://prop/school_desk"),
            QStringLiteral("builtin://prop/sword"), QStringLiteral("builtin://prop/shrine_lantern"),
            QStringLiteral("builtin://prop/street_lamp"), QStringLiteral("builtin://prop/cafe_table"),
            QStringLiteral("builtin://prop/cyber_arch"), QStringLiteral("builtin://mannequin")
        };
        for (const QString &pk : otherProps) {
            (void)mgr301.loadOrGetModelShared(pk);
        }
        mgr301.invalidateModel(QStringLiteral("builtin://prop/katana"));
        if (!heldKatana || !heldKatana->valid || heldKatana->contentSha256 != savedSha || heldKatana->meshes.empty()) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 301b: shared_ptr model did not stay valid after eviction/rehash."));
            return 75;
        }

        /* Byte-budgeted render cache enforcement */
        mgr301.clearRenderCache();
        const qint64 smallBudget = static_cast<qint64>(4) * 1024 * 1024; // 4 MB
        mgr301.setRenderCacheBudgetBytes(smallBudget);
        PanelScene3D sc301;
        sc301.enabled = true;
        sc301.renderState = PanelRenderState::Live;
        Panel3DCharacter ch301;
        ch301.id = QStringLiteral("c301");
        ch301.vrmFilePath = QStringLiteral("builtin://mannequin");
        sc301.characters = {ch301};
        for (int k = 0; k < 6; ++k) {
            sc301.camera.yawDeg = 10.0 * k;
            const auto r = mgr301.renderPanelScene(sc301, 256, 256, false);
            if (!r.success) return 75;
        }
        if (mgr301.renderCacheBytes() <= 0 || mgr301.renderCacheBytes() > smallBudget) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 301c: render cache exceeded byte budget (%1 > %2).")
                    .arg(mgr301.renderCacheBytes()).arg(smallBudget));
            return 75;
        }

        /* Native export resolution > 2048 (up to 4096) */
        mgr301.setRenderCacheBudgetBytes(static_cast<qint64>(256) * 1024 * 1024);
        const auto hi301 = mgr301.renderPanelScene(sc301, 2304, 1536, true);
        if (!hi301.success || hi301.inkLayer.width() != 2304 || hi301.inkLayer.height() != 1536) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 301d: native export LT clamped below 2304x1536 (got %1x%2).")
                    .arg(hi301.inkLayer.width()).arg(hi301.inkLayer.height()));
            return 75;
        }
        ++verifiedAssertions;

    }

    /* #302: Wave 11 Task 2 — Baked stays Baked + stale detection, AI finish dedicated layer, StyleFormPack live binding */
    {
        QTemporaryDir tdir302;
        if (!tdir302.isValid()) return 76;
        Panel3DManager mgr302;
        if (!mgr302.ensureInitialized(false)) return 76;
        mgr302.setProjectBlobsRoot(tdir302.filePath(QStringLiteral("blobs")));

        StudioSession s302;
        s302.loadCrowStudioStarterChapter();
        QString bErr302;
        if (!s302.bakeActivePanel3D(&mgr302, &bErr302)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 302a: bake failed (%1).").arg(bErr302));
            return 76;
        }
        const PanelScene3D bakedBefore = s302.activePanel3DScene();
        if (bakedBefore.renderState != PanelRenderState::Baked || Panel3DManager::isBakeStale(bakedBefore)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 302b: freshly baked panel reports stale or non-Baked."));
            return 76;
        }

        /* Mutate bone rotations & camera on Baked panel: MUST stay Baked and report stale! */
        s302.applyActivePanelBoneRotations({Panel3DBoneRotation{QStringLiteral("head"), 18.0, -10.0, 0.0}}, QStringLiteral("Pose head"));
        PanelScene3D afterEdit = s302.activePanel3DScene();
        if (afterEdit.renderState != PanelRenderState::Baked || !Panel3DManager::isBakeStale(afterEdit)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 302c: editing baked panel silently unbaked or failed stale detection (state=%1 stale=%2).")
                    .arg(static_cast<int>(afterEdit.renderState)).arg(Panel3DManager::isBakeStale(afterEdit)));
            return 76;
        }

        /* AI finish must create provenance-tagged panel layer while preserving clean 3D LT blobs */
        const QString origInkBlob = afterEdit.bakedInkBlobPath;
        const QString origToneBlob = afterEdit.bakedToneBlobPath;
        QImage aiFinishImg(160, 160, QImage::Format_ARGB32);
        aiFinishImg.fill(QColor(210, 40, 160, 255));
        if (!s302.applyActivePanelAiFinish(&mgr302, aiFinishImg, QStringLiteral("onnx_manga_colorize_v2"), &bErr302)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 302d: applyActivePanelAiFinish failed (%1).").arg(bErr302));
            return 76;
        }
        const PageNode *pg302 = s302.activePage();
        const PanelNode *pn302 = s302.activePanel();
        int aiLayerIdx = -1;
        for (int li = 0; li < pg302->layers.size(); ++li) {
            if (pg302->layers[li].aiProvenanceTag == QLatin1String("onnx_manga_colorize_v2")
                && pg302->layers[li].rasterPanelId == pn302->id
                && !pg302->layers[li].rasterImagePath.isEmpty()) {
                aiLayerIdx = li;
                break;
            }
        }
        const bool blobsPreserved = (pn302->scene3d.bakedInkBlobPath == origInkBlob)
            && (pn302->scene3d.bakedToneBlobPath == origToneBlob);
        const CleanRoomCertificate certAi = CompliancePreflight::auditDocument(s302.document(), TargetPlatform::WebtoonCanvas);
        if (aiLayerIdx < 0 || !blobsPreserved || certAi.passed) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 302e: AI finish layer/provenance/blob preservation failed (layerIdx=%1 blobsOk=%2 certPass=%3).")
                    .arg(aiLayerIdx).arg(blobsPreserved).arg(certAi.passed));
            return 76;
        }

        /* StyleFormPack live binding: propagates to non-overridden panels, respects overrideStylePack, warns on divergence */
        PanelScene3D p1Scene = s302.document().pages[0].panels[1].scene3d;
        p1Scene.overrideStylePack = true;
        p1Scene.lt.lineThickness = 2.65;
        s302.selectPanel(1);
        s302.updateActivePanel3DScene(p1Scene, true);
        s302.selectPanel(0);

        StyleFormPack pack302;
        pack302.id = QStringLiteral("seinen-bold");
        pack302.name = QStringLiteral("Seinen Bold");
        pack302.locked = true;
        pack302.ltStyleMode = 0;
        pack302.lineThickness = 1.75;
        pack302.screentoneDensity = 0.62;
        pack302.screentonePitchPx = 4.5;
        pack302.screentoneAngleDeg = 45.0;
        pack302.toneBands = 4;
        s302.applyStyleFormPack(pack302, true);

        const PanelScene3D &bakedP0AfterPack = s302.document().pages[0].panels[0].scene3d;
        const PanelScene3D &overriddenP1 = s302.document().pages[0].panels[1].scene3d;
        const PanelScene3D &boundP2 = s302.document().pages[0].panels[2].scene3d;
        ExportPipeline pfPipe302(&s302);
        const ExportPreflightResult pf302 = pfPipe302.runPreflight();
        bool hasPackDivWarn = false;
        for (const QString &w : pf302.warnings) {
            if (w.contains(QStringLiteral("StyleFormPack"), Qt::CaseInsensitive)) hasPackDivWarn = true;
        }
        if (bakedP0AfterPack.renderState != PanelRenderState::Baked
            || qAbs(overriddenP1.lt.lineThickness - 2.65) > 0.01
            || qAbs(boundP2.lt.lineThickness - 1.75) > 0.01
            || !hasPackDivWarn) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 302f: StyleFormPack binding/override/preflight failed (p0State=%1 p1Line=%2 p2Line=%3 warn=%4).")
                    .arg(static_cast<int>(bakedP0AfterPack.renderState)).arg(overriddenP1.lt.lineThickness).arg(boundP2.lt.lineThickness).arg(hasPackDivWarn));
            return 76;
        }
        ++verifiedAssertions;

    }

    /* #303: Wave 11 Task 3 — 16-bit JOINTS_0 (>255), EXT_texture_webp, external uri + loud missing warning,
     * VRM1 expressions.custom, and weighted multi-morph expressionWeights */
    {
        QTemporaryDir tdir303;
        if (!tdir303.isValid()) return 77;
        QImage sidecarImg(16, 16, QImage::Format_ARGB32);
        sidecarImg.fill(QColor(220, 30, 40, 255));
        QString encErr303;
        const QString sidecarPath = tdir303.filePath(QStringLiteral("sidecar_tex.png"));
        if (!Render3D::WicImageCodec::savePng(sidecarImg, sidecarPath, &encErr303)) return 77;
        QByteArray embPngBytes;
        QImage embImg(8, 8, QImage::Format_ARGB32);
        embImg.fill(QColor(30, 190, 60, 255));
        if (!Render3D::WicImageCodec::encodePng(embImg, &embPngBytes, &encErr303)) return 77;

        /* Build minimal GLB with: 3 verts, JOINTS_0 U16={312,0,0,0}, 2 morph targets, EXT_texture_webp, external & missing uri, VRM1 custom expr */
        QByteArray bin;
        auto appendF32 = [&](float v) { bin.append(reinterpret_cast<const char *>(&v), 4); };
        auto appendU16 = [&](quint16 v) { bin.append(reinterpret_cast<const char *>(&v), 2); };
        auto appendU32 = [&](quint32 v) { bin.append(reinterpret_cast<const char *>(&v), 4); };
        auto pad4 = [&]() { while (bin.size() % 4 != 0) bin.append(char(0)); };

        const int bvPosOff = bin.size();
        const float pts[3][3] = {{0,0,0},{1,0,0},{0,1,0}};
        for (int i = 0; i < 3; ++i) { appendF32(pts[i][0]); appendF32(pts[i][1]); appendF32(pts[i][2]); }
        const int bvPosLen = bin.size() - bvPosOff;

        const int bvJntOff = bin.size();
        for (int i = 0; i < 3; ++i) { appendU16(312); appendU16(0); appendU16(0); appendU16(0); }
        const int bvJntLen = bin.size() - bvJntOff;

        const int bvWgtOff = bin.size();
        for (int i = 0; i < 3; ++i) { appendF32(1.0f); appendF32(0.0f); appendF32(0.0f); appendF32(0.0f); }
        const int bvWgtLen = bin.size() - bvWgtOff;

        const int bvIdxOff = bin.size();
        appendU32(0); appendU32(1); appendU32(2);
        const int bvIdxLen = bin.size() - bvIdxOff;

        const int bvM0Off = bin.size();
        for (int i = 0; i < 3; ++i) { appendF32(0.05f); appendF32(0.0f); appendF32(0.0f); }
        const int bvM0Len = bin.size() - bvM0Off;

        const int bvM1Off = bin.size();
        for (int i = 0; i < 3; ++i) { appendF32(0.0f); appendF32(0.08f); appendF32(0.0f); }
        const int bvM1Len = bin.size() - bvM1Off;

        const int bvImgOff = bin.size();
        bin.append(embPngBytes);
        const int bvImgLen = embPngBytes.size();
        pad4();

        QJsonObject root303;
        root303[QStringLiteral("asset")] = QJsonObject{{QStringLiteral("version"), QStringLiteral("2.0")}};
        root303[QStringLiteral("scene")] = 0;
        root303[QStringLiteral("scenes")] = QJsonArray{QJsonObject{{QStringLiteral("nodes"), QJsonArray{0}}}};
        root303[QStringLiteral("nodes")] = QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("HeadMesh")}, {QStringLiteral("mesh"), 0}}};
        root303[QStringLiteral("buffers")] = QJsonArray{QJsonObject{{QStringLiteral("byteLength"), bin.size()}}};

        QJsonArray bvs303;
        bvs303.append(QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), bvPosOff}, {QStringLiteral("byteLength"), bvPosLen}});
        bvs303.append(QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), bvJntOff}, {QStringLiteral("byteLength"), bvJntLen}});
        bvs303.append(QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), bvWgtOff}, {QStringLiteral("byteLength"), bvWgtLen}});
        bvs303.append(QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), bvIdxOff}, {QStringLiteral("byteLength"), bvIdxLen}});
        bvs303.append(QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), bvM0Off},  {QStringLiteral("byteLength"), bvM0Len}});
        bvs303.append(QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), bvM1Off},  {QStringLiteral("byteLength"), bvM1Len}});
        bvs303.append(QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), bvImgOff}, {QStringLiteral("byteLength"), bvImgLen}});
        root303[QStringLiteral("bufferViews")] = bvs303;

        QJsonArray acc303;
        acc303.append(QJsonObject{{QStringLiteral("bufferView"), 0}, {QStringLiteral("componentType"), 5126}, {QStringLiteral("count"), 3}, {QStringLiteral("type"), QStringLiteral("VEC3")}});
        acc303.append(QJsonObject{{QStringLiteral("bufferView"), 1}, {QStringLiteral("componentType"), 5123}, {QStringLiteral("count"), 3}, {QStringLiteral("type"), QStringLiteral("VEC4")}});
        acc303.append(QJsonObject{{QStringLiteral("bufferView"), 2}, {QStringLiteral("componentType"), 5126}, {QStringLiteral("count"), 3}, {QStringLiteral("type"), QStringLiteral("VEC4")}});
        acc303.append(QJsonObject{{QStringLiteral("bufferView"), 3}, {QStringLiteral("componentType"), 5125}, {QStringLiteral("count"), 3}, {QStringLiteral("type"), QStringLiteral("SCALAR")}});
        acc303.append(QJsonObject{{QStringLiteral("bufferView"), 4}, {QStringLiteral("componentType"), 5126}, {QStringLiteral("count"), 3}, {QStringLiteral("type"), QStringLiteral("VEC3")}});
        acc303.append(QJsonObject{{QStringLiteral("bufferView"), 5}, {QStringLiteral("componentType"), 5126}, {QStringLiteral("count"), 3}, {QStringLiteral("type"), QStringLiteral("VEC3")}});
        root303[QStringLiteral("accessors")] = acc303;

        QJsonArray imgs303;
        imgs303.append(QJsonObject{{QStringLiteral("bufferView"), 6}, {QStringLiteral("mimeType"), QStringLiteral("image/png")}});
        imgs303.append(QJsonObject{{QStringLiteral("uri"), QStringLiteral("sidecar_tex.png")}});
        imgs303.append(QJsonObject{{QStringLiteral("uri"), QStringLiteral("missing_tex_999.png")}});
        root303[QStringLiteral("images")] = imgs303;

        QJsonObject tex0Ext;
        tex0Ext[QStringLiteral("EXT_texture_webp")] = QJsonObject{{QStringLiteral("source"), 0}};
        QJsonArray tex303;
        tex303.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("webpExtTex")}, {QStringLiteral("extensions"), tex0Ext}});
        tex303.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("sidecarTex")}, {QStringLiteral("source"), 1}});
        tex303.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("missingTex")}, {QStringLiteral("source"), 2}});
        root303[QStringLiteral("textures")] = tex303;
        root303[QStringLiteral("materials")] = QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("Face")}}};

        QJsonObject attrs303;
        attrs303[QStringLiteral("POSITION")] = 0;
        attrs303[QStringLiteral("JOINTS_0")] = 1;
        attrs303[QStringLiteral("WEIGHTS_0")] = 2;
        QJsonArray targets303;
        targets303.append(QJsonObject{{QStringLiteral("POSITION"), 4}});
        targets303.append(QJsonObject{{QStringLiteral("POSITION"), 5}});
        QJsonObject prim303;
        prim303[QStringLiteral("attributes")] = attrs303;
        prim303[QStringLiteral("indices")] = 3;
        prim303[QStringLiteral("material")] = 0;
        prim303[QStringLiteral("targets")] = targets303;
        QJsonObject mesh303;
        mesh303[QStringLiteral("name")] = QStringLiteral("M0");
        mesh303[QStringLiteral("primitives")] = QJsonArray{prim303};
        root303[QStringLiteral("meshes")] = QJsonArray{mesh303};

        QJsonObject bindHappy;
        bindHappy[QStringLiteral("node")] = 0;
        bindHappy[QStringLiteral("index")] = 0;
        bindHappy[QStringLiteral("weight")] = 1.0;
        QJsonObject bindSmirk;
        bindSmirk[QStringLiteral("node")] = 0;
        bindSmirk[QStringLiteral("index")] = 1;
        bindSmirk[QStringLiteral("weight")] = 1.0;
        QJsonObject presetExprs;
        presetExprs[QStringLiteral("happy")] = QJsonObject{{QStringLiteral("morphTargetBinds"), QJsonArray{bindHappy}}};
        QJsonObject customExprs;
        customExprs[QStringLiteral("smirk_custom")] = QJsonObject{{QStringLiteral("morphTargetBinds"), QJsonArray{bindSmirk}}};
        QJsonObject exprs303;
        exprs303[QStringLiteral("preset")] = presetExprs;
        exprs303[QStringLiteral("custom")] = customExprs;
        QJsonObject humanoid303;
        humanoid303[QStringLiteral("humanBones")] = QJsonObject{{QStringLiteral("hips"), QJsonObject{{QStringLiteral("node"), 0}}}};
        QJsonObject vrmc303;
        vrmc303[QStringLiteral("specVersion")] = QStringLiteral("1.0");
        vrmc303[QStringLiteral("meta")] = QJsonObject{{QStringLiteral("name"), QStringLiteral("Vrm1CustomExprTest")}};
        vrmc303[QStringLiteral("humanoid")] = humanoid303;
        vrmc303[QStringLiteral("expressions")] = exprs303;
        QJsonObject exts303;
        exts303[QStringLiteral("VRMC_vrm")] = vrmc303;
        root303[QStringLiteral("extensions")] = exts303;
        QByteArray jsonBytes = QJsonDocument(root303).toJson(QJsonDocument::Compact);
        while (jsonBytes.size() % 4 != 0) jsonBytes.append(' ');
        QByteArray glb;
        auto glbU32 = [&](quint32 v) { glb.append(reinterpret_cast<const char *>(&v), 4); };
        const quint32 totalLen = 12u + 8u + static_cast<quint32>(jsonBytes.size()) + 8u + static_cast<quint32>(bin.size());
        glbU32(0x46546C67u); glbU32(2u); glbU32(totalLen);
        glbU32(static_cast<quint32>(jsonBytes.size())); glbU32(0x4E4F534Au); glb.append(jsonBytes);
        glbU32(static_cast<quint32>(bin.size())); glbU32(0x004E4942u); glb.append(bin);

        const QString glbPath303 = tdir303.filePath(QStringLiteral("test303.vrm"));
        {
            QFile gf(glbPath303);
            if (!gf.open(QIODevice::WriteOnly)) return 77;
            gf.write(glb);
            gf.close();
        }
        const Render3D::VrmModel mdl303 = Render3D::GlbVrmLoader::loadFromFile(glbPath303);
        const quint16 j0 = (mdl303.valid && !mdl303.meshes.empty() && !mdl303.meshes[0].primitives.empty() && !mdl303.meshes[0].primitives[0].vertices.empty())
            ? mdl303.meshes[0].primitives[0].vertices[0].joints[0] : 0;
        const bool webpOk = mdl303.textures.size() >= 1 && !mdl303.textures[0].imageRgba8.isNull()
            && qGreen(mdl303.textures[0].imageRgba8.pixel(2, 2)) > 150;
        const bool sidecarOk = mdl303.textures.size() >= 2 && !mdl303.textures[1].imageRgba8.isNull()
            && qRed(mdl303.textures[1].imageRgba8.pixel(4, 4)) > 180;
        bool hasMissingWarn = false;
        for (const QString &w : mdl303.loadWarnings) {
            if (w.contains(QStringLiteral("missing_tex_999.png"))) hasMissingWarn = true;
        }
        if (!mdl303.valid || j0 != 312 || !webpOk || !sidecarOk || !hasMissingWarn) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 303a: GLB loader checks failed (valid=%1 j0=%2 webp=%3 sidecar=%4 missWarn=%5).")
                    .arg(mdl303.valid).arg(j0).arg(webpOk).arg(sidecarOk).arg(hasMissingWarn));
            return 77;
        }

        /* Multi-morph weighted expression evaluation + ProjectStore/hash round-trip */
        Render3D::PosedCharacterInstance inst303;
        inst303.model = &mdl303;
        inst303.expressionWeights.insert(QStringLiteral("happy"), 0.60f);
        inst303.expressionWeights.insert(QStringLiteral("smirk_custom"), 0.85f);
        const Render3D::EvaluatedCharacter ev303 = Render3D::PoseEngine::evaluateCharacter(inst303);
        const float wHappy = ev303.activeMorphWeights.value(0ULL, 0.0f);
        const float wSmirk = ev303.activeMorphWeights.value(1ULL, 0.0f);

        ProjectDocument pdoc303 = makeDefaultProjectDocument();
        Panel3DCharacter ch303;
        ch303.id = QStringLiteral("c303");
        ch303.vrmFilePath = glbPath303;
        ch303.expressionWeights.insert(QStringLiteral("happy"), 0.60);
        ch303.expressionWeights.insert(QStringLiteral("smirk_custom"), 0.85);
        pdoc303.pages[0].panels[0].scene3d.enabled = true;
        pdoc303.pages[0].panels[0].scene3d.characters = {ch303};
        const QString hA303 = Panel3DManager::computeSceneHash(pdoc303.pages[0].panels[0].scene3d);
        const ProjectDocument pdec303 = deserializeDocument(serializeDocument(pdoc303));
        const auto &rtWeights = pdec303.pages[0].panels[0].scene3d.characters[0].expressionWeights;
        pdoc303.pages[0].panels[0].scene3d.characters[0].expressionWeights[QStringLiteral("smirk_custom")] = 0.25;
        const QString hB303 = Panel3DManager::computeSceneHash(pdoc303.pages[0].panels[0].scene3d);

        if (qAbs(wHappy - 0.60f) > 0.01f || qAbs(wSmirk - 0.85f) > 0.01f
            || qAbs(rtWeights.value(QStringLiteral("smirk_custom"), 0.0) - 0.85) > 0.01 || hA303 == hB303) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 303b: multi-morph or custom expression round-trip failed (wH=%1 wS=%2 rtS=%3 hashDiff=%4).")
                    .arg(wHappy).arg(wSmirk).arg(rtWeights.value(QStringLiteral("smirk_custom"), 0.0)).arg(hA303 != hB303));
            return 77;
        }
        ++verifiedAssertions;

    }

    return 0;
}

int runSelfTestPart1b(int &verifiedAssertions)
{
    if (const int rc = runSelfTestPart1b_A(verifiedAssertions); rc != 0) return rc;
    if (const int rc = runSelfTestPart1b_B(verifiedAssertions); rc != 0) return rc;
    return runSelfTestPart1b_C(verifiedAssertions);
}

#ifdef _MSC_VER
#pragma optimize("", on)
#endif

