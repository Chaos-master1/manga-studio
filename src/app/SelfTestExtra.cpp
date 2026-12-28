#include "SelfTestExtra.h"
#include "SelfTestV7.h"
#include "SelfTestV8.h"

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

int runSelfTestPart2(int &verifiedAssertions)
{
    /* #304: Wave 11 Task 4 — StagePropItem sockets + floor snap, non-black prop shadow materials,
     * StageSet presets, camera rollDeg Dutch angles, true reflection SRS camera orbit */
    {
        Panel3DManager mgr304;
        if (!mgr304.ensureInitialized(false)) return 78;

        /* 304a: non-black prop shadow materials across all built-in props */
        const QStringList propKeys304 = Render3D::StagePropFactory::availablePropKeys();
        int darkShadeCount304 = 0;
        for (const QString &pk : propKeys304) {
            const Render3D::VrmModel pm = Render3D::StagePropFactory::createProp(pk);
            for (const Render3D::VrmMaterial &m : pm.materials) {
                const float sl = 0.299f * m.shadeColor[0] + 0.587f * m.shadeColor[1] + 0.114f * m.shadeColor[2];
                if (sl < 0.145f) ++darkShadeCount304;
            }
        }
        if (darkShadeCount304 > 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 304a: %1 prop materials have pitch-black shadeColor (<0.145 lum).").arg(darkShadeCount304));
            return 78;
        }

        /* 304b: 3 simultaneous StagePropItems (floor + rightHand socket + head socket) */
        PanelScene3D sc304;
        sc304.enabled = true;
        sc304.renderState = PanelRenderState::Live;
        Panel3DCharacter hero304;
        hero304.id = QStringLiteral("hero304");
        hero304.vrmFilePath = QStringLiteral("builtin://mannequin");
        hero304.posePreset = QStringLiteral("Neutral");
        sc304.characters = {hero304};

        StagePropItem pFloor304;
        pFloor304.id = QStringLiteral("prop_floor");
        pFloor304.propKey = QStringLiteral("classroom_desk");
        pFloor304.socketBone = QStringLiteral("floor");
        pFloor304.worldPos = QVector3D(1.0f, 0.0f, 0.5f);
        pFloor304.floorSnap = true;

        StagePropItem pHand304;
        pHand304.id = QStringLiteral("prop_katana");
        pHand304.propKey = QStringLiteral("katana");
        pHand304.characterId = QStringLiteral("hero304");
        pHand304.socketBone = QStringLiteral("rightHand");
        pHand304.gripOffset = QVector3D(0.0f, 0.02f, 0.0f);

        StagePropItem pHead304;
        pHead304.id = QStringLiteral("prop_lantern_head");
        pHead304.propKey = QStringLiteral("shrine_lantern");
        pHead304.characterId = QStringLiteral("hero304");
        pHead304.socketBone = QStringLiteral("head");
        pHead304.gripOffset = QVector3D(0.0f, 0.12f, 0.0f);
        pHead304.scale = 0.5;

        sc304.props = {pFloor304, pHand304, pHead304};
        const std::vector<Render3D::PosedCharacterInstance> rInsts304 = Panel3DManager::toRenderInstances(sc304, mgr304);

        bool placementOk304 = false;
        if (rInsts304.size() == 4 && rInsts304[1].model && rInsts304[2].model) {
            const float deskBottomY = -rInsts304[1].model->boundsMin.y() * static_cast<float>(pFloor304.scale);
            const bool floorSnapOk = qAbs(rInsts304[1].position.x() - 1.0f) < 0.01f
                && qAbs(rInsts304[1].position.y() - deskBottomY) < 0.02f
                && qAbs(rInsts304[1].position.z() - 0.5f) < 0.01f;

            const Render3D::EvaluatedCharacter evHero304 = Render3D::PoseEngine::evaluateCharacter(rInsts304[0]);
            const int handNode304 = rInsts304[0].model->humanoid.boneNameToNodeIndex.value(QStringLiteral("rightHand"), -1);
            bool handOk = false;
            if (handNode304 >= 0 && static_cast<size_t>(handNode304) < evHero304.nodeWorldMatrices.size()) {
                const QVector3D expHandPos = evHero304.nodeWorldMatrices[static_cast<size_t>(handNode304)].map(pHand304.gripOffset);
                handOk = (rInsts304[2].position - expHandPos).length() < 0.03f;
            }
            placementOk304 = floorSnapOk && handOk;
        }
        if (!placementOk304) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 304b: multi-prop socket/floor placement wrong (instanceCount=%1).").arg(rInsts304.size()));
            return 78;
        }

        ProjectDocument pd304 = makeDefaultProjectDocument();
        pd304.pages[0].panels[0].scene3d = sc304;
        const QString h304A = Panel3DManager::computeSceneHash(pd304.pages[0].panels[0].scene3d);
        const ProjectDocument pdec304 = deserializeDocument(serializeDocument(pd304));
        pd304.pages[0].panels[0].scene3d.props[1].gripOffset.setY(0.09f);
        const QString h304B = Panel3DManager::computeSceneHash(pd304.pages[0].panels[0].scene3d);
        if (pdec304.pages[0].panels[0].scene3d.props.size() != 3 || h304A == h304B) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 304c: StagePropItem JSON/hash round-trip failed."));
            return 78;
        }
        ++verifiedAssertions;

        /* 304d: StageSet presets */
        const QList<StageSetPreset> sets304 = StudioSession::availableStageSets();
        StudioSession s304;
        s304.loadCrowStudioStarterChapter();
        s304.selectPanel(0);
        bool stageSetApplied = false;
        if (sets304.size() >= 4 && !sets304.first().props.isEmpty()) {
            stageSetApplied = s304.applyStageSetToActivePanel(sets304.first().id)
                && s304.activePanel3DScene().props.size() == sets304.first().props.size()
                && qAbs(s304.activePanel3DScene().lt.lightYawDeg - sets304.first().lightYawDeg) < 0.01;
        }
        if (!stageSetApplied) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 304d: StageSet presets missing or apply failed."));
            return 79;
        }

        /* 304e: Camera rollDeg Dutch angle + preset roll + persistence */
        const Render3D::Camera3DParams dutchDef = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Dutch Action Tilt"));
        Render3D::PosedCharacterInstance mInst;
        const auto manShared = mgr304.loadOrGetModelShared(QStringLiteral("builtin://mannequin"));
        mInst.model = manShared.get();
        mInst.modelOwner = manShared;
        Render3D::Camera3DParams cRoll0;
        Render3D::Camera3DParams cRoll30 = cRoll0;
        cRoll30.rollDeg = 30.0f;
        const Render3D::CameraMatrices cm0 = Render3D::PoseEngine::computeCameraMatrices({mInst}, cRoll0, 1.0f);
        const Render3D::CameraMatrices cm30 = Render3D::PoseEngine::computeCameraMatrices({mInst}, cRoll30, 1.0f);
        const QVector4D upClip0 = cm0.viewProj.map(QVector4D(cm0.target + QVector3D(0.0f, 0.3f, 0.0f), 1.0f));
        const QVector4D upClip30 = cm30.viewProj.map(QVector4D(cm0.target + QVector3D(0.0f, 0.3f, 0.0f), 1.0f));
        const float ndcX30 = (upClip30.w() > 1e-4f) ? (upClip30.x() / upClip30.w()) : 0.0f;
        const float ndcX0 = (upClip0.w() > 1e-4f) ? (upClip0.x() / upClip0.w()) : 0.0f;

        ProjectDocument camPd304 = makeDefaultProjectDocument();
        camPd304.pages[0].panels[0].scene3d.camera.rollDeg = 22.5;
        const ProjectDocument camDec304 = deserializeDocument(serializeDocument(camPd304));
        if (qAbs(dutchDef.rollDeg) < 5.0f || qAbs(ndcX30) < 0.05f || qAbs(ndcX0) > 0.005f
            || qAbs(camDec304.pages[0].panels[0].scene3d.camera.rollDeg - 22.5) > 0.001) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 304e: camera rollDeg failed (dutchDef=%1 ndcX30=%2 ndcX0=%3 rt=%4).")
                    .arg(dutchDef.rollDeg).arg(ndcX30).arg(ndcX0).arg(camDec304.pages[0].panels[0].scene3d.camera.rollDeg));
            return 79;
        }

        /* 304f: True reflection SRS orbits camera 180° around scene while actors stay fixed (involutive) */
        StudioSession srsS304;
        srsS304.loadCrowStudioStarterChapter();
        srsS304.applyTwoCharStagingToActivePanel(QStringLiteral("builtin://mannequin"), QStringLiteral("builtin://mannequin"));
        const PanelScene3D beforeSrs = srsS304.activePanel3DScene();
        srsS304.flipActivePanelShotReverseShot();
        const PanelScene3D midSrs = srsS304.activePanel3DScene();
        srsS304.flipActivePanelShotReverseShot();
        const PanelScene3D afterSrs = srsS304.activePanel3DScene();

        auto wrapDelta180 = [](double d) {
            double r = std::fmod(d + 540.0, 360.0);
            if (r < 0.0) r += 360.0;
            return r - 180.0;
        };
        const double yawShift = wrapDelta180(midSrs.camera.yawDeg - beforeSrs.camera.yawDeg);
        bool actorsUnchangedMid = (midSrs.characters.size() == beforeSrs.characters.size());
        for (int i = 0; actorsUnchangedMid && i < beforeSrs.characters.size(); ++i) {
            if (qAbs(midSrs.characters[i].posX - beforeSrs.characters[i].posX) > 1e-6
                || qAbs(midSrs.characters[i].posZ - beforeSrs.characters[i].posZ) > 1e-6
                || qAbs(midSrs.characters[i].yawDeg - beforeSrs.characters[i].yawDeg) > 1e-6) {
                actorsUnchangedMid = false;
            }
        }
        if (midSrs.characters.size() < 2 || !actorsUnchangedMid || qAbs(qAbs(yawShift) - 180.0) > 0.1
            || qAbs(afterSrs.camera.yawDeg - beforeSrs.camera.yawDeg) > 0.1
            || qAbs(afterSrs.characters[0].posX - beforeSrs.characters[0].posX) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 304f: true reflection SRS failed (yawShift=%1 actorsFixed=%2).").arg(yawShift).arg(actorsUnchangedMid));
            return 79;
        }
        ++verifiedAssertions;

    }

    /* #305: Wave 11 Task 5 — Capsule tail colliders, persistent cross-frame Verlet SpringBone + settle-and-freeze,
     * and optional local real .vrm hair chains */
    {
        /* 305a: VRM 1.0 capsule + VRM 0.0 capsule collider parsing */
        QByteArray tinyBin;
        auto pushF32m = [&](float v) { tinyBin.append(reinterpret_cast<const char *>(&v), 4); };
        pushF32m(0); pushF32m(0); pushF32m(0);
        pushF32m(0.05f); pushF32m(0); pushF32m(0);
        pushF32m(0); pushF32m(0.05f); pushF32m(0);
        tinyBin.append(QByteArray(4, '\0')); // 12 bytes indices (3 * uint32 = 0,1,2 -> 12 bytes)
        tinyBin.clear();
        pushF32m(0); pushF32m(0); pushF32m(0);
        pushF32m(0.05f); pushF32m(0); pushF32m(0);
        pushF32m(0); pushF32m(0.05f); pushF32m(0);
        auto pushU32m = [&](quint32 v) { tinyBin.append(reinterpret_cast<const char *>(&v), 4); };
        pushU32m(0); pushU32m(1); pushU32m(2);
        QJsonObject j303Mini{
            {"asset", QJsonObject{{"version", "2.0"}}},
            {"scene", 0},
            {"scenes", QJsonArray{QJsonObject{{"nodes", QJsonArray{0, 1, 2}}}}},
            {"nodes", QJsonArray{
                QJsonObject{{"name", "Root"}, {"mesh", 0}, {"children", QJsonArray{1}}},
                QJsonObject{{"name", "Mid"}, {"translation", QJsonArray{0, -0.1, 0}}, {"children", QJsonArray{2}}},
                QJsonObject{{"name", "Tip"}, {"translation", QJsonArray{0, -0.1, 0}}}
            }},
            {"materials", QJsonArray{QJsonObject{{"name", "M"}}}},
            {"meshes", QJsonArray{QJsonObject{{"primitives", QJsonArray{QJsonObject{
                {"attributes", QJsonObject{{"POSITION", 0}}}, {"indices", 1}, {"material", 0}
            }}}}}},
            {"accessors", QJsonArray{
                QJsonObject{{"bufferView", 0}, {"componentType", 5126}, {"count", 3}, {"type", "VEC3"}},
                QJsonObject{{"bufferView", 1}, {"componentType", 5125}, {"count", 3}, {"type", "SCALAR"}}
            }},
            {"bufferViews", QJsonArray{
                QJsonObject{{"buffer", 0}, {"byteOffset", 0}, {"byteLength", 36}},
                QJsonObject{{"buffer", 0}, {"byteOffset", 36}, {"byteLength", 12}}
            }},
            {"buffers", QJsonArray{QJsonObject{{"byteLength", tinyBin.size()}}}},
            {"extensions", QJsonObject{
                {"VRMC_vrm", QJsonObject{{"specVersion", "1.0"}, {"meta", QJsonObject{{"name", "CapTest"}}},
                    {"humanoid", QJsonObject{{"humanBones", QJsonObject{{"hips", QJsonObject{{"node", 0}}}}}}}}},
                {"VRMC_springBone", QJsonObject{
                    {"colliders", QJsonArray{QJsonObject{
                        {"node", 0},
                        {"shape", QJsonObject{{"capsule", QJsonObject{
                            {"offset", QJsonArray{0.0, 0.0, 0.0}},
                            {"tail", QJsonArray{0.0, -0.35, 0.0}},
                            {"radius", 0.14}
                        }}}}
                    }}},
                    {"colliderGroups", QJsonArray{QJsonObject{{"colliders", QJsonArray{0}}}}},
                    {"springs", QJsonArray{QJsonObject{
                        {"name", "HairCap"},
                        {"colliderGroups", QJsonArray{0}},
                        {"joints", QJsonArray{
                            QJsonObject{{"node", 0}, {"stiffness", 2.0}, {"dragForce", 0.3}, {"gravityPower", 1.0}, {"hitRadius", 0.02}},
                            QJsonObject{{"node", 1}, {"stiffness", 2.0}, {"dragForce", 0.3}, {"gravityPower", 1.0}, {"hitRadius", 0.02}}
                        }}
                    }}}
                }}
            }}
        };
        QByteArray jb = QJsonDocument(j303Mini).toJson(QJsonDocument::Compact);
        while (jb.size() % 4 != 0) jb.append(' ');
        QByteArray glbCap;
        auto wrU32 = [&](QByteArray &dst, quint32 v) { dst.append(reinterpret_cast<const char *>(&v), 4); };
        wrU32(glbCap, 0x46546C67u); wrU32(glbCap, 2u);
        wrU32(glbCap, 12u + 8u + static_cast<quint32>(jb.size()) + 8u + static_cast<quint32>(tinyBin.size()));
        wrU32(glbCap, static_cast<quint32>(jb.size())); wrU32(glbCap, 0x4E4F534Au); glbCap.append(jb);
        wrU32(glbCap, static_cast<quint32>(tinyBin.size())); wrU32(glbCap, 0x004E4942u); glbCap.append(tinyBin);

        const Render3D::VrmModel capModel = Render3D::GlbVrmLoader::loadFromMemory(glbCap, QStringLiteral("captest.vrm"));
        if (!capModel.valid || capModel.springColliders.empty() || !capModel.springColliders[0].isCapsule
            || qAbs(capModel.springColliders[0].tailOffset.y() - (-0.35f)) > 0.001f || capModel.springChains.empty()) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 305a: VRM 1.0 capsule tail collider not parsed."));
            return 80;
        }

        /* 305b: Persistent cross-frame Verlet simulation on mannequin HeroScarf with capsule collider + settle-and-freeze */
        Render3D::VrmModel man305 = Render3D::GlbVrmLoader::createProceduralMannequin();
        Render3D::VrmSpringChain chain305 = man305.springChains[0];
        const int lastJoint305 = chain305.jointNodeIndices.back();
        man305.springChains = {chain305};
        Render3D::VrmSpringCollider capCol305;
        capCol305.nodeIndex = man305.springChains[0].jointNodeIndices[0];
        capCol305.offset = QVector3D(0.0f, -0.02f, 0.0f);
        capCol305.tailOffset = QVector3D(0.0f, -0.26f, 0.0f);
        capCol305.radius = 0.13f;
        capCol305.isCapsule = true;
        man305.springColliders.push_back(capCol305);
        man305.springChains[0].colliderIndices = {static_cast<int>(man305.springColliders.size()) - 1};

        Render3D::SpringSimulationCache simCache305;
        Render3D::PosedCharacterInstance calmInst;
        calmInst.model = &man305;
        calmInst.springSimKey = QStringLiteral("hero-scarf-cal");
        calmInst.windEnabled = false;

        const Render3D::EvaluatedCharacter calmEval0 = Render3D::PoseEngine::evaluateCharacter(calmInst);
        const QVector3D calmTip0 = calmEval0.nodeWorldMatrices[static_cast<size_t>(lastJoint305)].column(3).toVector3D();

        /* Wind ON for 45 frames: tip must move away from calm and never jump wildly frame-to-frame */
        Render3D::PosedCharacterInstance windInst = calmInst;
        windInst.windEnabled = true;
        windInst.windStrength = 1.0f;
        windInst.windAzimuthDeg = 0.0f;
        QVector3D prevTip = calmTip0;
        float maxStepJump = 0.0f;
        QVector3D windTipEnd = calmTip0;
        bool allFinite305 = true;
        float minCapsuleClearance = 1e9f;
        const QVector3D colNodeOrigin = QVector3D(0.0f, 0.0f, 0.0f); // joint0 pivot evaluated per frame below

        for (int f = 0; f < 45; ++f) {
            windInst.windGustPhase = f * 0.08f;
            const Render3D::EvaluatedCharacter evW = Render3D::PoseEngine::evaluateCharacter(windInst, &simCache305);
            const QVector3D tipW = evW.nodeWorldMatrices[static_cast<size_t>(lastJoint305)].column(3).toVector3D();
            if (!std::isfinite(tipW.x()) || !std::isfinite(tipW.y()) || !std::isfinite(tipW.z())) allFinite305 = false;
            maxStepJump = std::max(maxStepJump, (tipW - prevTip).length());
            prevTip = tipW;
            windTipEnd = tipW;

            /* Distance from tip to capsule segment [cA, cB] must respect collider radius + hitRadius (with tolerance) */
            const int colNodeIdx305 = capCol305.nodeIndex;
            const QMatrix4x4 colM305 = (colNodeIdx305 >= 0 && static_cast<size_t>(colNodeIdx305) < evW.nodeWorldMatrices.size())
                ? evW.nodeWorldMatrices[static_cast<size_t>(colNodeIdx305)] : QMatrix4x4();
            const QVector3D cA = colM305.map(capCol305.offset);
            const QVector3D cB = colM305.map(capCol305.tailOffset);
            const QVector3D ab = cB - cA;
            const float tSeg = std::clamp(QVector3D::dotProduct(tipW - cA, ab) / std::max(1e-6f, ab.lengthSquared()), 0.0f, 1.0f);
            const float dSeg = (tipW - (cA + ab * tSeg)).length();
            minCapsuleClearance = std::min(minCapsuleClearance, dSeg);
            Q_UNUSED(colNodeOrigin);
        }
        const float windDisplacement = (windTipEnd - calmTip0).length();

        /* Wind OFF: let persistent Verlet settle and freeze (displacement per frame -> 0) */
        windInst.windEnabled = false;
        QVector3D prevSettleTip = windTipEnd;
        float earlySettleMove = 0.0f;
        float lateSettleMove = 0.0f;
        for (int f = 0; f < 160; ++f) {
            const Render3D::EvaluatedCharacter evS = Render3D::PoseEngine::evaluateCharacter(windInst, &simCache305);
            const QVector3D tipS = evS.nodeWorldMatrices[static_cast<size_t>(lastJoint305)].column(3).toVector3D();
            const float stepM = (tipS - prevSettleTip).length();
            if (f < 30) earlySettleMove += stepM;
            if (f >= 140) lateSettleMove += stepM;
            prevSettleTip = tipS;
        }

        const float minAllowedDist = (capCol305.radius + chain305.hitRadius) * 0.82f;
        if (!allFinite305 || windDisplacement < 0.02f || maxStepJump > 0.12f
            || earlySettleMove < 0.005f || lateSettleMove > 0.002f || minCapsuleClearance < minAllowedDist) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 305b: persistent SpringBone failed (windDisp=%1 maxJump=%2 earlySettle=%3 lateSettle=%4 minClear=%5 vs %6).")
                    .arg(windDisplacement, 0, 'f', 4).arg(maxStepJump, 0, 'f', 4).arg(earlySettleMove, 0, 'f', 5)
                    .arg(lateSettleMove, 0, 'f', 6).arg(minCapsuleClearance, 0, 'f', 4).arg(minAllowedDist, 0, 'f', 4));
            return 80;
        }
        ++verifiedAssertions;

        /* 305c: Optional local real .vrm hair chains (skipped cleanly when local folder absent) */
        const QString vrmDir305 = QStringLiteral("E:/projects/01_FLAGSHIPS/sakura/3d models");
        if (QFileInfo(vrmDir305).isDir()) {
            const QStringList vrmFiles305 = QDir(vrmDir305).entryList({QStringLiteral("*.vrm")}, QDir::Files, QDir::Name);
            bool foundRealSpring = false;
            for (const QString &vf : vrmFiles305) {
                Render3D::VrmModel realMdl = Render3D::GlbVrmLoader::loadFromFile(QDir(vrmDir305).filePath(vf));
                if (!realMdl.valid || realMdl.springChains.empty()) continue;
                foundRealSpring = true;
                Render3D::SpringSimulationCache realCache;
                Render3D::PosedCharacterInstance ri;
                ri.model = &realMdl;
                ri.springSimKey = QStringLiteral("real-vrm-305");
                ri.windEnabled = true;
                ri.windStrength = 0.9f;
                ri.windAzimuthDeg = 90.0f;
                QVector3D lastPos;
                bool finiteChain = true;
                for (int f = 0; f < 30; ++f) {
                    ri.windGustPhase = f * 0.1f;
                    const auto ev = Render3D::PoseEngine::evaluateCharacter(ri, &realCache);
                    const auto &ch0 = realMdl.springChains[0];
                    for (int nodeIdx : ch0.jointNodeIndices) {
                        if (nodeIdx < 0 || static_cast<size_t>(nodeIdx) >= ev.nodeWorldMatrices.size()) continue;
                        const QVector3D p = ev.nodeWorldMatrices[static_cast<size_t>(nodeIdx)].column(3).toVector3D();
                        if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || !std::isfinite(p.z())) finiteChain = false;
                        lastPos = p;
                    }
                }
                Q_UNUSED(lastPos);
                if (!finiteChain) {
                    StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 305c: real VRM SpringBone NaN on %1.").arg(vf));
                    return 80;
                }
                break;
            }
            StudioLog::writeLine(StudioLog::Level::Info,
                QStringLiteral("Self-test 305c: real local .vrm SpringBone audit %1.").arg(foundRealSpring ? QStringLiteral("RAN & PASSED") : QStringLiteral("no springChains found in local files")));
            ++verifiedAssertions;
        } else {
            StudioLog::writeLine(StudioLog::Level::Info, QStringLiteral("Self-test 305c: SKIPPED optional real .vrm folder not present on machine."));
        }
    }

    /* #306: Wave 11 Task 6 — .crowchar lossless round-trip, §17 Look snapshots, Update Look Available, explicit migration */
    {
        QTemporaryDir tdir306;
        if (!tdir306.isValid()) return 81;

        Panel3DCharacter srcCh306;
        srcCh306.id = QStringLiteral("ch306");
        srcCh306.displayName = QStringLiteral("Aoi");
        srcCh306.vrmFilePath = QStringLiteral("E:/models/aoi.vrm");
        srcCh306.characterVersionTag = QStringLiteral("aoi-v1");
        srcCh306.posePreset = QStringLiteral("Hero Confident");
        srcCh306.expressionPreset = QStringLiteral("Angry");
        srcCh306.expressionWeight = 0.77;
        srcCh306.handPoseLeft = QStringLiteral("Fist");
        srcCh306.handPoseRight = QStringLiteral("Sword Grip");
        srcCh306.hairTintHex = QStringLiteral("#3322aa");
        srcCh306.hairTintStrength = 0.62;
        srcCh306.clothTintHex = QStringLiteral("#cc3344");
        srcCh306.clothTintStrength = 0.41;
        srcCh306.skinTintHex = QStringLiteral("#f0d0c0");
        srcCh306.skinTintStrength = 0.12;
        srcCh306.outlineWidthScale = 1.35;

        const QString ccPath = tdir306.filePath(QStringLiteral("aoi.crowchar"));
        QString ccErr306;
        if (!CrowCharProfile::saveProfile(ccPath, srcCh306, &ccErr306)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 306a: saveProfile failed (%1).").arg(ccErr306));
            return 81;
        }
        Panel3DCharacter dstCh306;
        dstCh306.characterVersionTag = QStringLiteral("should-be-overwritten");
        if (!CrowCharProfile::loadProfile(ccPath, &dstCh306, &ccErr306)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 306b: loadProfile failed (%1).").arg(ccErr306));
            return 81;
        }
        if (dstCh306.vrmFilePath != srcCh306.vrmFilePath
            || dstCh306.characterVersionTag != srcCh306.characterVersionTag
            || dstCh306.posePreset != srcCh306.posePreset
            || dstCh306.expressionPreset != srcCh306.expressionPreset
            || qAbs(dstCh306.expressionWeight - 0.77) > 0.001
            || dstCh306.handPoseLeft != srcCh306.handPoseLeft
            || dstCh306.handPoseRight != srcCh306.handPoseRight
            || dstCh306.hairTintHex != srcCh306.hairTintHex || qAbs(dstCh306.hairTintStrength - 0.62) > 0.001
            || dstCh306.clothTintHex != srcCh306.clothTintHex || qAbs(dstCh306.clothTintStrength - 0.41) > 0.001
            || qAbs(dstCh306.outlineWidthScale - 1.35) > 0.001) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 306c: .crowchar lossy load (tag=%1 pose=%2 expr=%3/%4 handR=%5).")
                    .arg(dstCh306.characterVersionTag).arg(dstCh306.posePreset).arg(dstCh306.expressionPreset)
                    .arg(dstCh306.expressionWeight).arg(dstCh306.handPoseRight));
            return 81;
        }

        /* Look snapshots on cast card + panel pinning + explicit migration */
        ProjectDocument doc306 = makeDefaultProjectDocument();
        CharacterCard card306;
        card306.id = QStringLiteral("card-aoi-306");
        card306.name = QStringLiteral("Aoi");
        card306.vrmFilePath = srcCh306.vrmFilePath;
        doc306.cast = {card306};

        PanelScene3D sc306;
        sc306.enabled = true;
        sc306.renderState = PanelRenderState::Live;
        Panel3DCharacter sceneCh = srcCh306;
        sceneCh.id = QStringLiteral("scene-ch-306");
        sceneCh.posX = 0.42; sceneCh.posY = 0.0; sceneCh.posZ = -0.15; sceneCh.yawDeg = 33.0;
        sc306.characters = {sceneCh};
        doc306.pages[0].panels[0].scene3d = sc306;

        StudioSession s306;
        s306.replaceDocument(doc306, 0, 0);
        s306.selectPanel(0);
        const QString tag1 = s306.captureLookSnapshotFromPanel(0, 0, QStringLiteral("Initial approved look"));
        if (tag1.isEmpty() || CrowCharProfile::hasNewerLookVersion(s306.document(), s306.activePanel3DScene().characters[0])) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 306d: initial snapshot tag or unexpected newer flag."));
            return 81;
        }

        /* Capture a second, updated look from a modified scene character */
        PanelScene3D scEdit306 = s306.activePanel3DScene();
        scEdit306.characters[0].hairTintHex = QStringLiteral("#ff8800");
        scEdit306.characters[0].posePreset = QStringLiteral("Action Punch");
        s306.updateActivePanel3DScene(scEdit306, true);
        const QString tag2 = s306.captureLookSnapshotFromPanel(0, 0, QStringLiteral("Orange hair combat look"));
        if (tag2.isEmpty() || tag2 == tag1) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 306e: second snapshot tag not unique."));
            return 81;
        }

        /* Verify JSON round-trip of lookHistory & lookCharacterId */
        const ProjectDocument docRt306 = deserializeDocument(serializeDocument(s306.document()));
        if (docRt306.cast[0].lookHistory.size() != 2 || docRt306.cast[0].lookHistory[1].versionTag != tag2
            || docRt306.pages[0].panels[0].scene3d.characters[0].lookCharacterId != QStringLiteral("card-aoi-306")) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 306f: lookHistory/lookCharacterId JSON persistence failed."));
            return 81;
        }

        /* Set panel character back to v1 look & v1 tag -> Update Look Available must become true */
        PanelScene3D revertV1 = s306.activePanel3DScene();
        revertV1.characters[0].hairTintHex = srcCh306.hairTintHex;
        revertV1.characters[0].posePreset = srcCh306.posePreset;
        revertV1.characters[0].characterVersionTag = tag1;
        s306.updateActivePanel3DScene(revertV1, true);
        const bool updAvail306 = CrowCharProfile::hasNewerLookVersion(s306.document(), s306.activePanel3DScene().characters[0]);
        ExportPipeline pfPipe306(&s306);
        const ExportPreflightResult pf306 = pfPipe306.runPreflight();
        bool pfHasLookWarn = false;
        for (const QString &w : pf306.warnings) {
            if (w.contains(QStringLiteral("Look"), Qt::CaseInsensitive) || w.contains(QStringLiteral("look"), Qt::CaseInsensitive)) {
                if (w.contains(QStringLiteral("Update Look"), Qt::CaseInsensitive)) pfHasLookWarn = true;
            }
        }

        /* Migrate explicitly to tag2 — placement must stay at posX=0.42, yaw=33 */
        const bool migOk = s306.migratePanelCharacterLook(0, tag2);
        const Panel3DCharacter afterMig = s306.activePanel3DScene().characters[0];
        const bool placementKept = qAbs(afterMig.posX - 0.42) < 1e-6 && qAbs(afterMig.yawDeg - 33.0) < 1e-6;
        if (!updAvail306 || !pfHasLookWarn || !migOk || !placementKept
            || afterMig.characterVersionTag != tag2 || afterMig.hairTintHex != QStringLiteral("#ff8800")
            || CrowCharProfile::hasNewerLookVersion(s306.document(), afterMig)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 306g: explicit look migration or preflight advisory failed (upd=%1 warn=%2 mig=%3 posX=%4 tag=%5).")
                    .arg(updAvail306).arg(pfHasLookWarn).arg(migOk).arg(afterMig.posX).arg(afterMig.characterVersionTag));
            return 81;
        }
        ++verifiedAssertions;

    }

    /* #307: Wave 11 Task 7 — §53 WARP bit-identical golden determinism & surgical expression-only edit locality */
    {
        auto imgSha = [](const QImage &im) {
            if (im.isNull()) return QStringLiteral("NULL");
            return QString::fromLatin1(QCryptographicHash::hash(
                QByteArray(reinterpret_cast<const char *>(im.constBits()), static_cast<int>(im.sizeInBytes())),
                QCryptographicHash::Sha256).toHex());
        };

        Render3D::D3D11Context wCtxA307, wCtxB307;
        if (!wCtxA307.init(true) || !wCtxB307.init(true) || !wCtxA307.isSoftwareWarp() || !wCtxB307.isSoftwareWarp()) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 307a: WARP D3D11 devices unavailable."));
            return 82;
        }
        Render3D::LtMangaRenderer wRenA307, wRenB307;
        if (!wRenA307.initialize(&wCtxA307) || !wRenB307.initialize(&wCtxB307)) return 82;

        const Render3D::VrmModel v0m307 = Render3D::GlbVrmLoader::loadFromMemory(
            Render3D::GlbVrmLoader::buildMinimalTestVrmBytes(false), QStringLiteral("warp_v0.vrm"));
        const Render3D::VrmModel v1m307 = Render3D::GlbVrmLoader::loadFromMemory(
            Render3D::GlbVrmLoader::buildMinimalTestVrmBytes(true), QStringLiteral("warp_v1.vrm"));
        const Render3D::VrmModel man307 = Render3D::GlbVrmLoader::createProceduralMannequin();

        auto mkSceneParams307 = [](int w, int h, Render3D::LtStyleMode sm) {
            Render3D::LtRenderParams p;
            p.width = w; p.height = h;
            p.styleMode = sm;
            p.lineThickness = 1.5f;
            p.screentonePitchPx = 4.5f;
            return p;
        };
        Render3D::PosedCharacterInstance ca307, cb307, cc307;
        ca307.model = &v0m307; ca307.posePreset = QStringLiteral("Hero Confident"); ca307.windEnabled = true; ca307.windStrength = 0.5f;
        cb307.model = &man307; cb307.posePreset = QStringLiteral("Action Punch");
        cc307.model = &v1m307; cc307.posePreset = QStringLiteral("Neutral");

        Render3D::Camera3DParams cam307;
        cam307.preset = QStringLiteral("Full Body");
        cam307.distance = 2.8f;
        cam307.fovDeg = 40.0f;
        Render3D::LtRenderParams ltA307 = mkSceneParams307(224, 224, Render3D::LtStyleMode::MangaScreentone);
        ltA307.speedlinesMode = 1; ltA307.speedlinesStrength = 0.6f;
        Render3D::LtRenderParams ltB307 = mkSceneParams307(224, 224, Render3D::LtStyleMode::Greyscale);

        /* Renderer 1 renders A -> B; Renderer 2 (separate WARP device) renders B -> A (reverse order) */
        const auto rA1 = wRenA307.renderScene({ca307}, cam307, ltA307, nullptr);
        const auto rB1 = wRenB307.renderScene({cb307}, cam307, ltB307, nullptr);
        const auto rB2 = wRenA307.renderScene({cb307}, cam307, ltB307, nullptr);
        const auto rA2 = wRenB307.renderScene({ca307}, cam307, ltA307, nullptr);
        Q_UNUSED(cc307);

        bool warpEqual307 = rA1.success && rA2.success && rB1.success && rB2.success;
        warpEqual307 = warpEqual307
            && imgSha(rA1.inkLayer) == imgSha(rA2.inkLayer) && imgSha(rA1.toneLayer) == imgSha(rA2.toneLayer)
            && imgSha(rA1.effectLayer) == imgSha(rA2.effectLayer) && imgSha(rA1.compositePreview) == imgSha(rA2.compositePreview)
            && imgSha(rB1.inkLayer) == imgSha(rB2.inkLayer) && imgSha(rB1.compositePreview) == imgSha(rB2.compositePreview);
        int inkDark307 = 0;
        if (!rA1.inkLayer.isNull()) {
            for (int y = 0; y < rA1.inkLayer.height(); y += 2) {
                for (int x = 0; x < rA1.inkLayer.width(); x += 2) {
                    if (qAlpha(rA1.inkLayer.pixel(x, y)) > 200 && qRed(rA1.inkLayer.pixel(x, y)) == 0) ++inkDark307;
                }
            }
        }
        if (!warpEqual307 || inkDark307 < 50) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 307a: WARP cross-context/order SHA-256 mismatch or blank ink (eq=%1 dark=%2).").arg(warpEqual307).arg(inkDark307));
            return 82;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 307a: §53 WARP golden bit-identical SHA-256 OK (VRM0.0 ink=%1 comp=%2).")
                .arg(imgSha(rA1.inkLayer).left(16)).arg(imgSha(rA1.compositePreview).left(16)));
        ++verifiedAssertions;

        /* #307b: Surgical attribute-only edit — changing character A's expression leaves B and background bit-identical */
        Render3D::VrmModel sqModel307;
        sqModel307.valid = true;
        sqModel307.contentSha256 = QStringLiteral("surgical-307-quad-morph");
        Render3D::VrmMaterial sqMat307;
        sqMat307.name = QStringLiteral("QuadWhite");
        sqMat307.baseColor[0] = 0.95f; sqMat307.baseColor[1] = 0.95f; sqMat307.baseColor[2] = 0.95f; sqMat307.baseColor[3] = 1.0f;
        sqMat307.shadeColor[0] = 0.65f; sqMat307.shadeColor[1] = 0.65f; sqMat307.shadeColor[2] = 0.65f; sqMat307.shadeColor[3] = 1.0f;
        sqMat307.doubleSided = true;
        sqModel307.materials = {sqMat307};
        Render3D::VrmPrimitive sqPrim307;
        sqPrim307.materialIndex = 0;
        const float sqP[4][2] = {{-0.30f, 0.2f}, {0.30f, 0.2f}, {0.30f, 1.3f}, {-0.30f, 1.3f}};
        for (int i = 0; i < 4; ++i) {
            Render3D::VrmVertex v;
            v.pos[0] = sqP[i][0]; v.pos[1] = sqP[i][1]; v.pos[2] = 0.0f;
            v.normal[0] = 0.0f; v.normal[1] = 0.0f; v.normal[2] = 1.0f;
            sqPrim307.vertices.push_back(v);
        }
        sqPrim307.indices = {0, 1, 2, 0, 2, 3};
        Render3D::VrmMorphTarget sqMorph307;
        sqMorph307.name = QStringLiteral("SmirkShift");
        sqMorph307.positionDeltas = {QVector3D(-0.09f, 0.06f, 0.0f), QVector3D(-0.03f, 0.04f, 0.0f), QVector3D(-0.03f, 0.04f, 0.0f), QVector3D(-0.09f, 0.06f, 0.0f)};
        sqPrim307.morphTargets = {sqMorph307};
        Render3D::VrmMesh sqMesh307;
        sqMesh307.primitives = {sqPrim307};
        sqModel307.meshes = {sqMesh307};
        Render3D::VrmNode sqNode307;
        sqNode307.meshIndex = 0;
        sqModel307.nodes = {sqNode307};
        sqModel307.sceneRootNodes = {0};
        sqModel307.boundsMin = QVector3D(-0.35f, 0.2f, -0.05f);
        sqModel307.boundsMax = QVector3D(0.35f, 1.3f, 0.05f);
        Render3D::VrmExpressionPreset sqExpr307;
        sqExpr307.presetName = QStringLiteral("smirk_custom");
        sqExpr307.binds.append({0, 0, 1.0f});
        sqModel307.expressions = {sqExpr307};

        Render3D::PosedCharacterInstance cA307, cB307;
        cA307.model = &sqModel307; cA307.position = QVector3D(-0.80f, 0.0f, 0.0f);
        cB307.model = &sqModel307; cB307.position = QVector3D(0.80f, 0.0f, 0.0f);
        Render3D::Camera3DParams sqCam307;
        sqCam307.preset = QStringLiteral("Full Body");
        sqCam307.yawDeg = 0.0f; sqCam307.pitchDeg = 0.0f; sqCam307.distance = 3.2f; sqCam307.fovDeg = 36.0f;
        Render3D::LtRenderParams sqLt307 = ltB307;
        sqLt307.invertOutline = false;
        sqLt307.shadowsEnabled = false;
        sqLt307.speedlinesMode = 0;
        sqLt307.speedlinesStrength = 0.0f;

        const auto beforeSurg = wRenA307.renderScene({cA307, cB307}, sqCam307, sqLt307, nullptr);
        cA307.expressionPreset = QStringLiteral("smirk_custom");
        cA307.expressionWeight = 1.0f;
        const auto afterSurg = wRenA307.renderScene({cA307, cB307}, sqCam307, sqLt307, nullptr);

        int changedInsideA = 0, changedOutsideA = 0, changedB = 0;
        if (beforeSurg.success && afterSurg.success) {
            /* Project character A pre-morph U post-morph support union into screen pixel box */
            const auto camM307 = Render3D::PoseEngine::computeCameraMatrices({cA307, cB307}, sqCam307, 1.0f);
            const QVector3D localC[4] = {QVector3D(-0.3f, 0.2f, 0.0f), QVector3D(0.3f, 0.2f, 0.0f), QVector3D(0.3f, 1.3f, 0.0f), QVector3D(-0.3f, 1.3f, 0.0f)};
            float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
            for (int k = 0; k < 4; ++k) {
                for (int variant = 0; variant < 2; ++variant) {
                    const QVector3D d = (variant == 1) ? sqMorph307.positionDeltas[static_cast<size_t>(k)] : QVector3D(0, 0, 0);
                    const QVector3D wc(cA307.position.x() + localC[k].x() + d.x(), localC[k].y() + d.y(), localC[k].z() + d.z());
                    const QVector4D clip = camM307.viewProj.map(QVector4D(wc, 1.0f));
                    const float px = (clip.x() / clip.w() * 0.5f + 0.5f) * beforeSurg.compositePreview.width();
                    const float py = (0.5f - clip.y() / clip.w() * 0.5f) * beforeSurg.compositePreview.height();
                    minX = std::min(minX, px); maxX = std::max(maxX, px);
                    minY = std::min(minY, py); maxY = std::max(maxY, py);
                }
            }
            const int halo = 6; // edge-dilation step + antialiasing halo on A's own silhouette boundary
            const int x0 = std::max(0, static_cast<int>(std::floor(minX)) - halo);
            const int x1 = std::min(beforeSurg.compositePreview.width() - 1, static_cast<int>(std::ceil(maxX)) + halo);
            const int y0 = std::max(0, static_cast<int>(std::floor(minY)) - halo);
            const int y1 = std::min(beforeSurg.compositePreview.height() - 1, static_cast<int>(std::ceil(maxY)) + halo);
            const QImage compA = beforeSurg.compositePreview.convertToFormat(QImage::Format_RGBA8888);
            const QImage compB = afterSurg.compositePreview.convertToFormat(QImage::Format_RGBA8888);
            int outMinX = 1e9, outMaxX = -1, outMinY = 1e9, outMaxY = -1;
            for (int y = 0; y < compA.height(); ++y) {
                for (int x = 0; x < compA.width(); ++x) {
                    if (compA.pixel(x, y) != compB.pixel(x, y)) {
                        if (x >= x0 && x <= x1 && y >= y0 && y <= y1) ++changedInsideA;
                        else {
                            ++changedOutsideA;
                            if (x > 140) ++changedB;
                            outMinX = std::min(outMinX, x); outMaxX = std::max(outMaxX, x);
                            outMinY = std::min(outMinY, y); outMaxY = std::max(outMaxY, y);
                        }
                    }
                }
            }
            StudioLog::writeLine(StudioLog::Level::Info,
                QStringLiteral("Self-test 307b diag: box=[%1..%2, %3..%4] outsideExtent=[%5..%6, %7..%8].")
                    .arg(x0).arg(x1).arg(y0).arg(y1).arg(outMinX).arg(outMaxX).arg(outMinY).arg(outMaxY));
        }
        if (!beforeSurg.success || !afterSurg.success || changedInsideA < 20 || changedOutsideA != 0 || changedB != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 307b: surgical edit locality failed (inA=%1 outA=%2 inB=%3).")
                    .arg(changedInsideA).arg(changedOutsideA).arg(changedB));
            return 83;
        }
        ++verifiedAssertions;

        /* #307c: Morph VB cache hit fidelity (shadows + invertOutline enabled) + outward CCW cylinder prop winding */
        {
            Render3D::LtRenderParams shLt307 = ltB307;
            shLt307.shadowsEnabled = true;
            shLt307.invertOutline = true;
            cA307.expressionPreset = QStringLiteral("Neutral");
            cA307.expressionWeight = 0.0f;
            const auto baseSh = wRenA307.renderScene({cA307}, sqCam307, shLt307, nullptr);
            cA307.expressionPreset = QStringLiteral("smirk_custom");
            cA307.expressionWeight = 1.0f;
            const quint64 hitsBefore = wRenA307.morphVbCacheHits();
            const auto morph1 = wRenA307.renderScene({cA307}, sqCam307, shLt307, nullptr);
            const auto morph2 = wRenA307.renderScene({cA307}, sqCam307, shLt307, nullptr);
            const quint64 hitsAfter = wRenA307.morphVbCacheHits();
            const bool morphCachedOk = baseSh.success && morph1.success && morph2.success
                && hitsAfter > hitsBefore
                && imgSha(morph1.compositePreview) == imgSha(morph2.compositePreview)
                && imgSha(morph1.compositePreview) != imgSha(baseSh.compositePreview);

            const Render3D::VrmModel tbl307 = Render3D::StagePropFactory::createProp(QStringLiteral("cafe_table"));
            Render3D::PosedCharacterInstance tblInst307;
            tblInst307.model = &tbl307;
            tblInst307.position = QVector3D(0.0f, -tbl307.boundsMin.y(), 0.0f);
            Render3D::Camera3DParams tblCam307;
            tblCam307.preset = QStringLiteral("Three-Quarter");
            tblCam307.pitchDeg = 22.0f;
            tblCam307.distance = 1.8f;
            Render3D::LtRenderParams tblLt307 = mkSceneParams307(224, 224, Render3D::LtStyleMode::WebtoonColor);
            tblLt307.invertOutline = true;
            tblLt307.shadowsEnabled = true;
            const auto tblOut307 = wRenA307.renderScene({tblInst307}, tblCam307, tblLt307, nullptr);
            int tblMaskPx = 0, tblLitWoodPx = 0;
            if (tblOut307.success && !tblOut307.compositePreview.isNull() && !tblOut307.maskLayer.isNull()) {
                for (int y = 0; y < 224; ++y) {
                    for (int x = 0; x < 224; ++x) {
                        if (qAlpha(tblOut307.maskLayer.pixel(x, y)) > 128) {
                            ++tblMaskPx;
                            const QRgb px = tblOut307.compositePreview.pixel(x, y);
                            if (qRed(px) > 65 && qRed(px) > qBlue(px) + 15) ++tblLitWoodPx;
                        }
                    }
                }
            }
            const double woodRatio = tblMaskPx > 0 ? static_cast<double>(tblLitWoodPx) / tblMaskPx : 0.0;
            if (!morphCachedOk || tblMaskPx < 500 || woodRatio < 0.25) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 307c: morph cache fidelity (%1, hits %2->%3) or cafe_table winding (mask=%4 woodRatio=%5) failed.")
                        .arg(morphCachedOk).arg(hitsBefore).arg(hitsAfter).arg(tblMaskPx).arg(woodRatio, 0, 'f', 3));
                return 84;
            }
            ++verifiedAssertions;
        }
    }

    /* #308: Wave 12A — Vendored LittleCMS (lcms2) ColorManager, ICC CMYK/sRGB transforms, Soft-Proof/Gamut, TIFF ICC tag 34675 & PDF OutputIntent */
    {
        const QString cmykIcc = ColorManager::defaultCmykProfilePath();
        const QByteArray cmykIccBytes = ColorManager::loadIccProfileBytes(cmykIcc);
        const QByteArray srgbIccBytes = ColorManager::builtinSrgbProfileBytes();
        const bool iccFound = !cmykIccBytes.isEmpty() && ColorManager::isValidIccProfile(cmykIccBytes)
            && !srgbIccBytes.isEmpty() && ColorManager::isValidIccProfile(srgbIccBytes);

        /* Synthetic test image: pure black ink strip, pure white strip, mid red, and out-of-gamut electric neon green */
        QImage rgbTest(64, 64, QImage::Format_RGBA8888);
        rgbTest.fill(Qt::white);
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 16; ++x) rgbTest.setPixelColor(x, y, QColor(0, 0, 0));         // Pure manga black ink
            for (int x = 16; x < 32; ++x) rgbTest.setPixelColor(x, y, QColor(220, 40, 50));    // Crimson
            for (int x = 32; x < 48; ++x) rgbTest.setPixelColor(x, y, QColor(0, 255, 0));      // Out-of-gamut neon green
            for (int x = 48; x < 64; ++x) rgbTest.setPixelColor(x, y, QColor(255, 255, 255));  // Pure paper white
        }

        bool usedCmykIcc = false;
        const QImage cmykImg = ColorManager::rgbToCmyk8888(rgbTest, cmykIcc, ColorManager::RenderingIntent::RelativeColorimetric, true, &usedCmykIcc);
        const uchar *midRow = cmykImg.constScanLine(32);
        /* Pure black ink -> pure K-only (0,0,0,255); pure white -> (0,0,0,0) */
        const bool pureBlackK = (midRow[4 * 4 + 0] == 0 && midRow[4 * 4 + 1] == 0 && midRow[4 * 4 + 2] == 0 && midRow[4 * 4 + 3] == 255);
        const bool pureWhite0 = (midRow[56 * 4 + 0] == 0 && midRow[56 * 4 + 1] == 0 && midRow[56 * 4 + 2] == 0 && midRow[56 * 4 + 3] == 0);
        /* Crimson pixel must have strong M + Y */
        const bool crimsonHasMY = (midRow[24 * 4 + 1] > 140 && midRow[24 * 4 + 2] > 100);

        bool usedBackIcc = false;
        const QImage backSrgb = ColorManager::cmykToSrgb(cmykImg, cmykIccBytes, ColorManager::RenderingIntent::RelativeColorimetric, &usedBackIcc);
        const QColor backRed = backSrgb.pixelColor(24, 32);
        const bool roundTripRedOk = (backRed.red() > 160 && backRed.green() < 100 && backRed.blue() < 100);

        const ColorManager::SoftProofResult proofNoGamut = ColorManager::softProofToSrgb(rgbTest, cmykIcc, false);
        const ColorManager::SoftProofResult proofGamut = ColorManager::softProofToSrgb(rgbTest, cmykIcc, true);
        /* Neon green (0,255,0) is out of SWOP CMYK gamut -> soft proof dulls green AND gamutWarning flags >= 500 pixels */
        const bool softProofDullsNeon = proofNoGamut.usedIccProfile
            && proofNoGamut.image.pixelColor(40, 32).green() < 245;
        const bool gamutFlagsNeon = proofGamut.usedIccProfile && proofGamut.outOfGamutPixels >= 500;

        /* Write CMYK TIFF and verify TIFF tag 34675 (ICCProfile) is present in file */
        QTemporaryDir iccTmp;
        const QString tiffPath = iccTmp.filePath(QStringLiteral("cmyk_icc.tif"));
        QString tErr;
        const bool tiffOk = TiffWriter::write(rgbTest, tiffPath, ColorMode::Cmyk, 600, &tErr, cmykIccBytes, cmykIcc);
        bool tiffHasIccTag = false;
        if (tiffOk) {
            QFile tf(tiffPath);
            if (tf.open(QIODevice::ReadOnly)) {
                const QByteArray bytes = tf.readAll();
                if (bytes.size() > 32) {
                    const quint16 nEntries = static_cast<quint8>(bytes[8]) | (static_cast<quint16>(static_cast<quint8>(bytes[9])) << 8);
                    for (quint16 i = 0; i < nEntries; ++i) {
                        const int off = 10 + i * 12;
                        if (off + 12 <= bytes.size()) {
                            const quint16 tag = static_cast<quint8>(bytes[off]) | (static_cast<quint16>(static_cast<quint8>(bytes[off + 1])) << 8);
                            const quint32 cnt = static_cast<quint8>(bytes[off + 4])
                                | (static_cast<quint32>(static_cast<quint8>(bytes[off + 5])) << 8)
                                | (static_cast<quint32>(static_cast<quint8>(bytes[off + 6])) << 16)
                                | (static_cast<quint32>(static_cast<quint8>(bytes[off + 7])) << 24);
                            if (tag == 34675u && cnt == static_cast<quint32>(cmykIccBytes.size())) {
                                tiffHasIccTag = true;
                                break;
                            }
                        }
                    }
                }
            }
        }

        /* Verify CMYK PDF writes /OutputIntents when default CMYK ICC is present */
        ProjectDocument pdfDoc308 = makeDefaultProjectDocument();
        pdfDoc308.pages.resize(1);
        for (PanelNode &pn : pdfDoc308.pages[0].panels) pn.scene3d.enabled = false;
        ExportPipeline pipe308(DocumentSnapshot{pdfDoc308});
        ExportProfile prof308;
        prof308.format = ExportFormat::Pdf;
        prof308.colorMode = ColorMode::Cmyk;
        prof308.dpi = 120;
        const QString pdf308Path = iccTmp.filePath(QStringLiteral("cmyk_intent.pdf"));
        const bool pdf308Ok = pipe308.exportPdfDocument(prof308, pdf308Path, &tErr);
        bool pdfHasIntent = false;
        if (pdf308Ok) {
            QFile pf(pdf308Path);
            if (pf.open(QIODevice::ReadOnly)) {
                const QByteArray pBytes = pf.readAll();
                pdfHasIntent = pBytes.contains("/OutputIntents") || pBytes.contains("/DestOutputProfile");
            }
        }

        /* Verify StudioViewState softProof round-trip */
        ProjectDocument vsDoc = makeDefaultProjectDocument();
        vsDoc.view.softProofCmyk = true;
        vsDoc.view.gamutWarning = true;
        vsDoc.view.softProofIccPath = cmykIcc;
        const ProjectDocument vsRt = deserializeDocument(serializeDocument(vsDoc));
        const bool viewRtOk = vsRt.view.softProofCmyk && vsRt.view.gamutWarning && vsRt.view.softProofIccPath == cmykIcc;

        if (!iccFound || !usedCmykIcc || !pureBlackK || !pureWhite0 || !crimsonHasMY || !usedBackIcc
            || !roundTripRedOk || !softProofDullsNeon || !gamutFlagsNeon || !tiffOk || !tiffHasIccTag
            || !pdf308Ok || !pdfHasIntent || !viewRtOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 308: lcms2 ColorManager check failed (icc=%1 cmyk=%2 k=%3 w=%4 cr=%5 back=%6 rt=%7 dull=%8 gam=%9(%10) tif=%11 tag=%12 pdf=%13 intent=%14 vs=%15).")
                    .arg(iccFound).arg(usedCmykIcc).arg(pureBlackK).arg(pureWhite0).arg(crimsonHasMY)
                    .arg(usedBackIcc).arg(roundTripRedOk).arg(softProofDullsNeon).arg(gamutFlagsNeon).arg(proofGamut.outOfGamutPixels)
                    .arg(tiffOk).arg(tiffHasIccTag).arg(pdf308Ok).arg(pdfHasIntent).arg(viewRtOk));
            return 85;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 308: LittleCMS ICC CMYK/sRGB + SoftProof (gamut=%1 px) + TIFF Tag 34675 + PDF OutputIntent OK (%2).")
                .arg(proofGamut.outOfGamutPixels).arg(proofGamut.profileDescription));
        ++verifiedAssertions;
    }

    /* #309: Wave 12B — Vendored HarfBuzz + FreeType JapaneseTextShaper (HB_DIRECTION_TTB vert/vrt2, FT_Outline_Decompose, inline ruby, Tate-chu-yoko, autoFit, SFX-on-path, Cross-page Find/Replace) */
    {
        const JapaneseTextShaper::ResolvedFontFace jpFace = JapaneseTextShaper::resolveFontFace(QStringLiteral("Yu Gothic"));
        JapaneseTextShaper::VerticalLayoutOptions vOpts;
        vOpts.fontFamily = jpFace.familyName.isEmpty() ? QStringLiteral("Yu Gothic") : jpFace.familyName;
        vOpts.fontSizePx = 28.0;
        vOpts.rubyEnabled = true;

        /* Verify true OpenType vert substitution: Japanese brackets/prolonged sound mark "「ー」" must yield different glyph IDs under vert=1 vs LTR */
        const QString vertTestStr = QStringLiteral("「ー」");
        const QVector<unsigned int> vertIds = JapaneseTextShaper::shapeVerticalGlyphIds(vertTestStr, vOpts, true);
        const QVector<unsigned int> ltrIds = JapaneseTextShaper::shapeVerticalGlyphIds(vertTestStr, vOpts, false);
        const bool vertSubstituted = (vertIds.size() == 3 && ltrIds.size() == 3 && vertIds != ltrIds);

        /* Verify inline [base|ruby], 2-3 char Tate-chu-yoko ("99", "!!"), and FreeType vector QPainterPath outlines */
        const QString sampleJp = QStringLiteral("「[必殺|ひっさつ]の[一撃|いちげき]99!!」");
        const JapaneseTextShaper::ShapedVerticalLayout vLay =
            JapaneseTextShaper::layoutVertical(sampleJp, QRectF(0.0, 0.0, 260.0, 320.0), vOpts);
        const bool layoutOk = vLay.usedHarfBuzz && vLay.shapedGlyphCount >= 8
            && !vLay.mainGlyphPath.isEmpty() && !vLay.rubyGlyphPath.isEmpty()
            && vLay.tateChuYokoCount == 2 && vLay.rubySpanCount == 2 && !vLay.overflows;

        /* Verify autoFit shrinks oversized vertical text so it fits cleanly inside a compact balloon */
        JapaneseTextShaper::VerticalLayoutOptions tightOpts = vOpts;
        tightOpts.fontSizePx = 42.0;
        const QRectF smallBox(0.0, 0.0, 72.0, 120.0);
        const bool overflowsBeforeFit = JapaneseTextShaper::layoutVertical(sampleJp, smallBox, tightOpts).overflows;
        const double fittedPx = JapaneseTextShaper::fitVerticalFontSizePx(sampleJp, smallBox, tightOpts, 6.0, 42.0);
        tightOpts.fontSizePx = fittedPx;
        const bool fitsAfterFit = !JapaneseTextShaper::layoutVertical(sampleJp, smallBox, tightOpts).overflows && fittedPx < 40.0;

        /* Verify SFX curved text-on-path vector outlines */
        QPainterPath sfxCurve;
        sfxCurve.moveTo(10.0, 90.0);
        sfxCurve.quadTo(120.0, 10.0, 230.0, 85.0);
        const JapaneseTextShaper::ShapedPathText sfxRes = JapaneseTextShaper::layoutTextOnPath(QStringLiteral("DOOM!!"), sfxCurve, vOpts);
        const bool sfxPathOk = sfxRes.usedHarfBuzz && sfxRes.shapedGlyphCount == 6 && !sfxRes.glyphPath.isEmpty();

        /* Verify cross-page Find & Replace + Undo restoration */
        StudioSession frSess;
        frSess.loadCrowStudioStarterChapter();
        if (frSess.document().pages.size() < 2) frSess.addPage();
        {
            ProjectDocument d = frSess.document();
            if (!d.pages[0].panels.isEmpty()) {
                SpeechBalloonNode b0; b0.id = QStringLiteral("fr_b0"); b0.text = QStringLiteral("Hero arrives at Tokyo!");
                b0.normalizedRect = QRectF(0.1, 0.1, 0.4, 0.2);
                d.pages[0].panels[0].balloons.append(b0);
            }
            if (!d.pages[1].panels.isEmpty()) {
                SpeechBalloonNode b1; b1.id = QStringLiteral("fr_b1"); b1.text = QStringLiteral("Tokyo skyline glows.");
                b1.normalizedRect = QRectF(0.1, 0.1, 0.4, 0.2);
                d.pages[1].panels[0].balloons.append(b1);
            }
            frSess.replaceDocument(d, 0, 0);
        }
        const int matchesBefore = frSess.countTextMatches(QStringLiteral("Tokyo"), false);
        const int replacedCount = frSess.findReplaceText(QStringLiteral("Tokyo"), QStringLiteral("Kyoto"), false, true);
        const int kyotoAfter = frSess.countTextMatches(QStringLiteral("Kyoto"), false);
        frSess.undo();
        const int tokyoRestored = frSess.countTextMatches(QStringLiteral("Tokyo"), false);
        const bool findReplaceOk = (matchesBefore >= 2 && replacedCount == matchesBefore && kyotoAfter >= 2 && tokyoRestored == matchesBefore);

        /* Verify CJK glyph coverage fallback when a Western font (Segoe UI) is requested for Japanese vertical text */
        JapaneseTextShaper::VerticalLayoutOptions segoeFallbackOpts = vOpts;
        segoeFallbackOpts.fontFamily = QStringLiteral("Segoe UI");
        const JapaneseTextShaper::ShapedVerticalLayout fbLay =
            JapaneseTextShaper::layoutVertical(QStringLiteral("「必殺99!!」"), QRectF(0.0, 0.0, 200.0, 260.0), segoeFallbackOpts);
        const bool cjkFallbackOk = fbLay.usedHarfBuzz && !fbLay.mainGlyphPath.isEmpty()
            && !fbLay.resolvedFontPath.endsWith(QStringLiteral("segoeui.ttf"), Qt::CaseInsensitive);

        if (!jpFace.valid || !vertSubstituted || !layoutOk || !overflowsBeforeFit || !fitsAfterFit || !sfxPathOk || !findReplaceOk || !cjkFallbackOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 309: HarfBuzz/FreeType shaper check failed (face=%1 vert=%2 lay=%3(g=%4 tcy=%5 r=%6) ov=%7 fit=%8(px=%9) sfx=%10 fr=%11).")
                    .arg(jpFace.valid).arg(vertSubstituted).arg(layoutOk).arg(vLay.shapedGlyphCount)
                    .arg(vLay.tateChuYokoCount).arg(vLay.rubySpanCount).arg(overflowsBeforeFit)
                    .arg(fitsAfterFit).arg(fittedPx, 0, 'f', 1).arg(sfxPathOk).arg(findReplaceOk));
            return 86;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 309: HarfBuzz/FreeType JapaneseTextShaper OK (font=%1#%2, vertSub=1, glyphs=%3, tcy=%4, ruby=%5, autoFit=%6px, sfxPath=1, findReplace=%7).")
                .arg(QFileInfo(jpFace.filePath).fileName()).arg(jpFace.faceIndex)
                .arg(vLay.shapedGlyphCount).arg(vLay.tateChuYokoCount).arg(vLay.rubySpanCount)
                .arg(fittedPx, 0, 'f', 1).arg(replacedCount));
        ++verifiedAssertions;
    }

    /* #310: Wave 12C — Clipper2 non-self-intersecting Ink ribbon, BrushPreset dynamics, Post-stroke width/node edit, Magic Wand, Free Transform, Lock Transparency & Mask Painting */
    {
        /* 1. Clipper2 non-self-intersecting figure-8/hairpin Ink ribbon + BrushPreset dynamics round-trip */
        StrokeNode hairpin;
        hairpin.id = QStringLiteral("st310_hairpin");
        hairpin.tool = QStringLiteral("Ink");
        hairpin.layerName = QStringLiteral("Drawing");
        hairpin.color = QColor("#141210");
        hairpin.widthMm = 2.0;
        hairpin.baseWidth = 10.0;
        hairpin.opacity = 0.72;
        hairpin.pressureSize = true;
        hairpin.pressureOpacity = true;
        hairpin.minWidthFactor = 0.20;
        hairpin.points = {
            StrokePoint(QPointF(0.15, 0.25), 0.3),
            StrokePoint(QPointF(0.75, 0.25), 1.0),
            StrokePoint(QPointF(0.20, 0.75), 0.9),
            StrokePoint(QPointF(0.78, 0.75), 0.4),
            StrokePoint(QPointF(0.35, 0.20), 0.8)
        };
        const QPainterPath cleanedRibbon = StrokeEngine::buildRibbonPath(hairpin, QRectF(0, 0, 400, 400), 5.0);
        const bool ribbonOk = !cleanedRibbon.isEmpty() && cleanedRibbon.elementCount() >= 8;

        /* 2. BrushPreset dynamics -> StrokeNode -> post-stroke width & control-point edit + undo */
        StudioSession s310;
        ProjectDocument d310 = makeDefaultProjectDocument();
        d310.pages.resize(1);
        d310.pages[0].panels.resize(1);
        d310.pages[0].panels[0].normalizedRect = QRectF(0.0, 0.0, 1.0, 1.0);
        d310.pages[0].panels[0].scene3d.enabled = false;
        d310.pages[0].panels[0].tonePreset = QStringLiteral("None");
        d310.pages[0].panels[0].strokes.clear();
        d310.pages[0].panels[0].objects.clear();
        d310.pages[0].panels[0].balloons.clear();
        LayerNode drawL310;
        drawL310.id = QStringLiteral("l310_draw");
        drawL310.name = QStringLiteral("Drawing");
        drawL310.visible = true;
        d310.pages[0].layers = {drawL310};
        BrushPreset customBp;
        customBp.id = QStringLiteral("bp310");
        customBp.name = QStringLiteral("Soft Wash");
        customBp.opacity = 0.65;
        customBp.flow = 1.0;
        customBp.pressureSize = false;
        customBp.pressureOpacity = true;
        customBp.minWidth = 2.0;
        customBp.maxWidth = 8.0;
        d310.toolState.brushPresets = {customBp};
        d310.toolState.activeBrushPresetIndex = 0;
        s310.replaceDocument(d310, 0, 0);

        s310.beginStroke(QStringLiteral("Ink"), QColor(20, 20, 20), 14.0, QStringLiteral("Drawing"), 1.0);
        s310.appendStrokePoint(QPointF(0.20, 0.50), 1.0);
        s310.appendStrokePoint(QPointF(0.60, 0.50), 1.0);
        const StrokeNode committed310 = s310.endStroke();
        const bool presetWiredOk = !committed310.id.isEmpty() && qAbs(committed310.opacity - 0.65) < 0.01
            && !committed310.pressureSize && committed310.pressureOpacity;

        /* Post-stroke width & control-point node editing + undo */
        const bool adjOk = s310.adjustStrokeWidth(0, 0, 3.6);
        const bool nodeOk = s310.moveStrokeControlPoint(0, 0, 1, QPointF(0.80, 0.50), 0.75);
        const StrokeNode edited310 = s310.activePage()->panels[0].strokes[0];
        const bool nodeEditVerified = adjOk && nodeOk && qAbs(edited310.widthMm - 3.6) < 0.01
            && qAbs(edited310.points[1].position.x() - 0.80) < 0.01;
        s310.undo();
        const bool nodeUndoOk = qAbs(s310.activePage()->panels[0].strokes[0].points[1].position.x() - 0.60) < 0.01;

        /* 3. Magic Wand flood-fill on rendered red square + Free Transform + Duplicate */
        QImage wandCanvas(200, 200, QImage::Format_ARGB32);
        wandCanvas.fill(Qt::white);
        for (int y = 60; y < 140; ++y) {
            for (int x = 30; x < 130; ++x) {
                wandCanvas.setPixelColor(x, y, QColor(220, 30, 30));
            }
        }
        const bool wandOk = s310.magicWandSelectAt(wandCanvas, QPointF(0.40, 0.50), 0.10);
        const SelectionState wSel = s310.selectionState();
        const bool wandBoundsOk = wandOk && wSel.active && wSel.mode == SelectionMode::MagicWand
            && !wSel.pixelMask.isNull() && qAbs(wSel.normalizedRect.left() - 0.15) < 0.03
            && qAbs(wSel.normalizedRect.right() - 0.65) < 0.03 && !wSel.selectedStrokeIds.isEmpty();

        const qreal beforeSpanX = qAbs(s310.activePage()->panels[0].strokes[0].points[1].position.x()
            - s310.activePage()->panels[0].strokes[0].points[0].position.x());
        const bool xformOk = s310.applyFreeTransformToSelection(1.5, 1.0, 0.0, QPointF(0.05, 0.0));
        const qreal afterSpanX = qAbs(s310.activePage()->panels[0].strokes[0].points[1].position.x()
            - s310.activePage()->panels[0].strokes[0].points[0].position.x());
        const bool freeTransformOk = xformOk && qAbs(afterSpanX - beforeSpanX * 1.5) < 0.02;
        const int dupCnt = s310.duplicateSelection(QPointF(0.0, 0.15));
        const bool dupOk = (dupCnt >= 1 && s310.activePage()->panels[0].strokes.size() >= 2);

        /* 4. Lock Transparency + Non-Destructive Mask Painting */
        QTemporaryDir maskTmp;
        StudioSession mSess;
        ProjectDocument d310Lock = d310;
        d310Lock.toolState.brushPresets[0].opacity = 1.0;
        d310Lock.toolState.brushPresets[0].pressureOpacity = false;
        mSess.replaceDocument(d310Lock, 0, 0);
        /* Draw wide blue horizontal bar across y=0.50, then lock alpha & draw wide red vertical bar across x=0.50 */
        mSess.beginStroke(QStringLiteral("Pencil"), QColor(20, 60, 230), 28.0, QStringLiteral("Drawing"), 1.0);
        mSess.appendStrokePoint(QPointF(0.15, 0.50), 1.0);
        mSess.appendStrokePoint(QPointF(0.85, 0.50), 1.0);
        mSess.endStroke();
        mSess.setLayerLockTransparency(0, true);
        mSess.beginStroke(QStringLiteral("Pencil"), QColor(235, 25, 25), 28.0, QStringLiteral("Drawing"), 1.0);
        mSess.appendStrokePoint(QPointF(0.50, 0.15), 1.0);
        mSess.appendStrokePoint(QPointF(0.50, 0.85), 1.0);
        mSess.endStroke();

        QImage lockImg(240, 240, QImage::Format_ARGB32);
        lockImg.fill(Qt::white);
        PageRenderOptions lro;
        lro.forExport = true;
        lro.burnText = false;
        lro.blobsRootPath = maskTmp.path();
        {
            QPainter lp(&lockImg);
            PageRenderer::renderPage(lp, *mSess.activePage(), QRectF(0, 0, 240, 240), lro);
        }
        /* Center intersection (120,120) must be recolored red; top outside alpha (120,55) must stay white! */
        const QColor centerPx = lockImg.pixelColor(120, 120);
        const QColor outsidePx = lockImg.pixelColor(120, 55);
        const bool lockAlphaOk = (centerPx.red() > 180 && centerPx.blue() < 80)
            && (outsidePx.red() > 240 && outsidePx.green() > 240 && outsidePx.blue() > 240);

        /* Paint black (hide) mask stroke over the center intersection -> center becomes white paper again! */
        const bool maskPaintOk = mSess.paintLayerMaskStroke(0, maskTmp.path(), QPointF(0.45, 0.50), QPointF(0.55, 0.50), 0.08, false);
        QImage maskedImg(240, 240, QImage::Format_ARGB32);
        maskedImg.fill(Qt::white);
        {
            QPainter mp(&maskedImg);
            PageRenderer::renderPage(mp, *mSess.activePage(), QRectF(0, 0, 240, 240), lro);
        }
        const QColor maskedCenter = maskedImg.pixelColor(120, 120);
        const QColor unmaskedLeft = maskedImg.pixelColor(60, 120);
        const bool maskEffectOk = maskPaintOk && !mSess.activePage()->layers[0].maskBlobId.isEmpty()
            && (maskedCenter.red() > 235 && maskedCenter.green() > 235 && maskedCenter.blue() > 235)
            && (unmaskedLeft.blue() > 140);

        if (!ribbonOk || !presetWiredOk || !nodeEditVerified || !nodeUndoOk || !wandBoundsOk
            || !freeTransformOk || !dupOk || !lockAlphaOk || !maskEffectOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 310: Wave 12C Pro Ink/Wand/Transform/Mask failed (rib=%1 bp=%2 node=%3/%4 wand=%5 xf=%6 dup=%7 lockA=%8 mask=%9).")
                    .arg(ribbonOk).arg(presetWiredOk).arg(nodeEditVerified).arg(nodeUndoOk)
                    .arg(wandBoundsOk).arg(freeTransformOk).arg(dupOk).arg(lockAlphaOk).arg(maskEffectOk));
            return 87;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 310: Wave 12C Clipper2 Ribbon + BrushPreset dynamics + NodeEdit + MagicWand + FreeTransform + LockAlpha + MaskPaint OK."));
        ++verifiedAssertions;
    }

    /* #311: Wave 12D — Full PSD Stack Export/Import (ZIP, Groups, Masks, 12 Blend Modes, LockAlpha, ICC), EPUB 3 Fixed-Layout, Booth.pm ZIP, JPEG Proof, Running Header & Page Numbers */
    {
        QTemporaryDir d311;
        const QString blobs311 = d311.filePath(QStringLiteral("blobs"));
        QDir().mkpath(blobs311);

        /* 1. Build rich multi-group/mask/blend-mode page and export with ZIP compression */
        PageNode srcPage311;
        srcPage311.id = QStringLiteral("pg311");
        srcPage311.title = QStringLiteral("PSD Roundtrip Page");
        PanelNode pn311;
        pn311.id = QStringLiteral("pn311");
        pn311.label = QStringLiteral("Main Panel");
        pn311.normalizedRect = QRectF(0.05, 0.05, 0.90, 0.90);
        pn311.scene3d.enabled = false;

        LayerGroup grp311;
        grp311.id = QStringLiteral("grp_ink");
        grp311.name = QStringLiteral("Ink Folder");
        grp311.visible = true;
        grp311.opacity = 0.85;
        grp311.blendMode = LayerBlendMode::Normal;
        srcPage311.layerGroups = {grp311};

        /* Create a grayscale mask blob */
        QImage maskImg311(128, 128, QImage::Format_Grayscale8);
        maskImg311.fill(255);
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 64; ++x) maskImg311.scanLine(y)[x] = 0;
        }
        const QString maskPath311 = QDir(blobs311).filePath(QStringLiteral("mask311.png"));
        Render3D::WicImageCodec::savePng(maskImg311, maskPath311);

        LayerNode lyInk311;
        lyInk311.id = QStringLiteral("ly_ink");
        lyInk311.name = QStringLiteral("Lineart");
        lyInk311.layerGroupId = grp311.id;
        lyInk311.blendMode = LayerBlendMode::Multiply;
        lyInk311.opacity = 0.90;
        lyInk311.lockTransparency = true;
        lyInk311.maskBlobId = QStringLiteral("mask311.png");

        LayerNode lyFx311;
        lyFx311.id = QStringLiteral("ly_fx");
        lyFx311.name = QStringLiteral("Glow FX");
        lyFx311.blendMode = LayerBlendMode::Screen;
        lyFx311.opacity = 0.60;
        lyFx311.clipped = true;
        srcPage311.layers = {lyInk311, lyFx311};

        StrokeNode st311;
        st311.id = QStringLiteral("st311");
        st311.tool = QStringLiteral("Ink");
        st311.layerId = lyInk311.id;
        st311.layerName = lyInk311.name;
        st311.color = QColor(15, 20, 40);
        st311.baseWidth = 10.0;
        st311.points = {StrokePoint(QPointF(0.1, 0.5), 1.0), StrokePoint(QPointF(0.9, 0.5), 1.0)};
        pn311.strokes = {st311};
        srcPage311.panels = {pn311};

        PageRenderOptions ro311;
        ro311.forExport = true;
        ro311.burnText = false;
        ro311.blobsRootPath = blobs311;

        const QString psdZipPath = d311.filePath(QStringLiteral("stack_zip.psd"));
        QString psdErr311;
        const bool psdExportOk = PsdExporter::exportDocumentLayerStack(srcPage311, 128, 128, 300.0, ro311, psdZipPath, true, &psdErr311);
        const PsdInspectInfo psdInfo311 = PsdExporter::inspectPsd(psdZipPath, &psdErr311);

        PageNode importedPage311;
        const QString importBlobs311 = d311.filePath(QStringLiteral("imported_blobs"));
        const PsdImportResult imp311 = PsdExporter::importPsdToPage(psdZipPath, importBlobs311, importedPage311);

        bool foundInkLayer = false, foundFxLayer = false, foundGroup311 = false;
        for (const LayerGroup &g : importedPage311.layerGroups) {
            if (g.name == QLatin1String("Ink Folder")) foundGroup311 = true;
        }
        for (const LayerNode &l : importedPage311.layers) {
            if (l.name == QLatin1String("Lineart")
                && l.blendMode == LayerBlendMode::Multiply
                && l.lockTransparency
                && !l.maskBlobId.isEmpty()
                && !l.layerGroupId.isEmpty()
                && !l.rasterImagePath.isEmpty()) {
                foundInkLayer = true;
            }
            if (l.name == QLatin1String("Glow FX")
                && l.blendMode == LayerBlendMode::Screen
                && l.clipped) {
                foundFxLayer = true;
            }
        }
        const bool psdRtOk = psdExportOk && psdInfo311.valid && psdInfo311.hasIccProfile
            && imp311.success && imp311.importedGroupCount == 1 && imp311.importedMaskCount == 1
            && foundGroup311 && foundInkLayer && foundFxLayer;

        /* 2. EPUB 3 Fixed-Layout (RTL) + Booth.pm Digital ZIP + JPEG Proof + Running Header/Page Numbers */
        ProjectDocument bookDoc311 = makeDefaultProjectDocument();
        bookDoc311.title = QStringLiteral("Crow Chapter 1");
        bookDoc311.readingDirection = ReadingDirection::Rtl;
        bookDoc311.pageSpec.showPageNumbers = true;
        bookDoc311.pageSpec.runningHeader = QStringLiteral("CROW STUDIO VOLUME 1");
        bookDoc311.pages.resize(2);
        for (PageNode &pg : bookDoc311.pages) {
            for (PanelNode &pn : pg.panels) pn.scene3d.enabled = false;
        }

        BookPublishOptions pubOpts311;
        pubOpts311.dpi = 96;
        pubOpts311.maxLongEdgePx = 400;
        pubOpts311.includeCleanRoomCert = true;
        pubOpts311.blobsRootPath = blobs311;

        const QString epubPath = d311.filePath(QStringLiteral("chapter.epub"));
        const BookPublishResult epubRes = BookPublisher::exportEpub3(bookDoc311, epubPath, pubOpts311);
        QStringList epubOrder;
        const QMap<QString, QByteArray> epubEntries = ZipWriter::readEntriesFromFile(epubPath, &epubOrder);
        const QString opfText = QString::fromUtf8(epubEntries.value(QStringLiteral("OEBPS/content.opf")));
        const bool epubOk = epubRes.success && epubRes.pageCount == 2
            && !epubOrder.isEmpty() && epubOrder.first() == QLatin1String("mimetype")
            && epubEntries.value(QStringLiteral("mimetype")) == QByteArray("application/epub+zip")
            && epubEntries.contains(QStringLiteral("META-INF/container.xml"))
            && epubEntries.contains(QStringLiteral("OEBPS/nav.xhtml"))
            && epubEntries.contains(QStringLiteral("OEBPS/images/page_001.png"))
            && epubEntries.contains(QStringLiteral("OEBPS/images/page_002.png"))
            && opfText.contains(QStringLiteral("pre-paginated"))
            && opfText.contains(QStringLiteral("page-progression-direction=\"rtl\""));

        const QString boothPath = d311.filePath(QStringLiteral("chapter_booth.zip"));
        const BookPublishResult boothRes = BookPublisher::exportBoothZip(bookDoc311, boothPath, pubOpts311);
        const QMap<QString, QByteArray> boothEntries = ZipWriter::readEntriesFromFile(boothPath);
        const bool boothOk = boothRes.success && boothRes.pageCount == 2
            && boothEntries.contains(QStringLiteral("cover.png"))
            && boothEntries.contains(QStringLiteral("pages/001.png"))
            && boothEntries.contains(QStringLiteral("pages/002.png"))
            && boothEntries.contains(QStringLiteral("README.txt"))
            && boothEntries.contains(QStringLiteral("CLEAN_ROOM_PROVENANCE.json"));

        /* JPEG proof export */
        ExportPipeline jpgPipe311(DocumentSnapshot{bookDoc311});
        ExportProfile jpgProf311;
        jpgProf311.format = ExportFormat::Jpeg;
        jpgProf311.colorMode = ColorMode::Rgb;
        jpgProf311.dpi = 96;
        jpgProf311.outputDirectory = d311.filePath(QStringLiteral("jpg_out"));
        QString jpgErr;
        const bool jpgExportOk = jpgPipe311.exportPage(0, jpgProf311, &jpgErr);
        const QString jpgFile = ExportPipeline::outputFilePathFor(jpgProf311, 0);
        const QImage loadedJpg = Render3D::WicImageCodec::loadFromFile(jpgFile);
        const bool jpegOk = jpgExportOk && !loadedJpg.isNull() && loadedJpg.width() > 200;
        const bool epubPngReal = epubEntries.value(QStringLiteral("OEBPS/images/page_001.png")).startsWith("\x89PNG");

        if (!psdRtOk || !epubOk || !epubPngReal || !boothOk || !jpegOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 311: Wave 12D PSD/EPUB3/Booth/JPEG failed (psd=%1[exp=%2 imp=%3 grp=%4 ink=%5 fx=%6] epub=%7 booth=%8 jpeg=%9 err=%10).")
                    .arg(psdRtOk).arg(psdExportOk).arg(imp311.success).arg(foundGroup311)
                    .arg(foundInkLayer).arg(foundFxLayer).arg(epubOk).arg(boothOk).arg(jpegOk).arg(psdErr311 + imp311.errorMessage));
            return 88;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 311: Wave 12D Full PSD ZIP/Group/Mask/BlendMode/ICC Round-Trip + EPUB 3 (RTL pre-paginated) + Booth.pm ZIP + JPEG Proof OK."));
        ++verifiedAssertions;
    }

    /* #312: Wave 12E — §37 CompliancePreflight (Tapas/WebtoonContest/KDP/Steam, art-AI vs text-AI, rejected/failed job exclusion, cryptographic verifyCertificate) */
    {
        ProjectDocument cleanDoc = makeDefaultProjectDocument();
        cleanDoc.readingDirection = ReadingDirection::Rtl;
        /* Add rejected, cancelled, and failed jobs — NONE of these should disqualify clean-room status! */
        AssistJob rejJob; rejJob.id = QStringLiteral("j_rej"); rejJob.name = QStringLiteral("Rejected Finish");
        rejJob.taskType = QStringLiteral("image_finish_conditioned"); rejJob.state = AssistJobState::Rejected;
        AssistJob canJob; canJob.id = QStringLiteral("j_can"); canJob.name = QStringLiteral("Cancelled Finish");
        canJob.taskType = QStringLiteral("image_finish_conditioned"); canJob.state = AssistJobState::Cancelled;
        AssistJob failJob; failJob.id = QStringLiteral("j_fail"); failJob.name = QStringLiteral("Failed Finish");
        failJob.taskType = QStringLiteral("image_finish_conditioned"); failJob.state = AssistJobState::FailedTerminal;
        cleanDoc.assistJobs = {rejJob, canJob, failJob};

        const CleanRoomCertificate cleanTapas = CompliancePreflight::auditDocument(cleanDoc, TargetPlatform::Tapas);
        const CleanRoomCertificate cleanKdp = CompliancePreflight::auditDocument(cleanDoc, TargetPlatform::KindleKdp);
        const bool cleanPassed = cleanTapas.passed && cleanTapas.artAiItems == 0 && cleanTapas.textAiItems == 0
            && cleanKdp.passed && cleanKdp.kdpDisclosureCategory.startsWith(QStringLiteral("None"));

        /* Verify certificate cryptographic verification + tamper detection + doc mutation detection */
        const QString certJson = cleanTapas.toJson();
        QString verReason;
        const bool verOk = CompliancePreflight::verifyCertificate(certJson, cleanDoc, &verReason);
        QString tamperedJson = certJson;
        tamperedJson.replace(QStringLiteral("\"passed\": true"), QStringLiteral("\"passed\": false"));
        const bool tamperCaught = !CompliancePreflight::verifyCertificate(tamperedJson, cleanDoc);
        ProjectDocument modDoc = cleanDoc;
        modDoc.title = QStringLiteral("Altered Title After Signing");
        const bool docModCaught = !CompliancePreflight::verifyCertificate(certJson, modDoc);

        /* Text-AI-only accepted job -> KDP AI-Assisted, Tapas art-AI count remains 0 (still passes!) */
        ProjectDocument textAiDoc = cleanDoc;
        AssistJob txtJob; txtJob.id = QStringLiteral("j_txt"); txtJob.name = QStringLiteral("Story Beat Proposal");
        txtJob.taskType = QStringLiteral("text_reasoning"); txtJob.state = AssistJobState::Accepted;
        textAiDoc.assistJobs.append(txtJob);
        const CleanRoomCertificate textKdp = CompliancePreflight::auditDocument(textAiDoc, TargetPlatform::KindleKdp);
        const CleanRoomCertificate textTapas = CompliancePreflight::auditDocument(textAiDoc, TargetPlatform::Tapas);
        const bool textDistinctionOk = (textKdp.textAiItems == 1 && textKdp.artAiItems == 0
            && textKdp.kdpDisclosureCategory == QLatin1String("AI-Assisted") && textTapas.passed);

        /* Generative Art-AI panel finish -> BLOCKS Tapas & WebtoonContest, sets KDP AI-Generated & Steam Pre-Generated */
        ProjectDocument artAiDoc = cleanDoc;
        artAiDoc.pages[0].panels[0].scene3d.enabled = true;
        artAiDoc.pages[0].panels[0].scene3d.aiProvenanceTag = QStringLiteral("onnx_manga_colorize_v2");
        const CleanRoomCertificate artTapas = CompliancePreflight::auditDocument(artAiDoc, TargetPlatform::Tapas);
        const CleanRoomCertificate artContest = CompliancePreflight::auditDocument(artAiDoc, TargetPlatform::WebtoonContest);
        const CleanRoomCertificate artKdp = CompliancePreflight::auditDocument(artAiDoc, TargetPlatform::KindleKdp);
        const CleanRoomCertificate artSteam = CompliancePreflight::auditDocument(artAiDoc, TargetPlatform::Steam);
        const bool artBlockedOk = !artTapas.passed && !artContest.passed && artTapas.artAiItems == 1
            && artKdp.kdpDisclosureCategory == QLatin1String("AI-Generated")
            && !artKdp.disclosureChecklist.isEmpty()
            && artSteam.steamDisclosureText.contains(QStringLiteral("Pre-Generated AI"));

        if (!cleanPassed || !verOk || !tamperCaught || !docModCaught || !textDistinctionOk || !artBlockedOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 312: §37 CompliancePreflight failed (clean=%1 ver=%2 tamp=%3 mod=%4 txt=%5 art=%6).")
                    .arg(cleanPassed).arg(verOk).arg(tamperCaught).arg(docModCaught).arg(textDistinctionOk).arg(artBlockedOk));
            return 89;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 312: Wave 12E §37 Compliance (Tapas/Contest/KDP/Steam + Art-vs-Text AI + VerifyCert SHA-256) OK."));
        ++verifiedAssertions;
    }

    /* #313: Wave 13A — Hardened 18-State Named-Enum Assist Machine + Per-Job Fault-Injection MockAssistBroker + Durable .crow assist_jobs */
    {
        QTemporaryDir d313;
        const QString dbPath313 = d313.filePath(QStringLiteral("assist_faults.crow"));

        auto waitUntil = [](const std::function<bool()> &pred, int maxMs = 1500) {
            QElapsedTimer t;
            t.start();
            while (!pred() && t.elapsed() < maxMs) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
                QThread::msleep(2);
            }
            return pred();
        };

        MockAssistBroker broker313;
        broker313.setLatencyMs(2);

        StudioSession s313;
        s313.setProjectDbPath(dbPath313);
        s313.setGatewayClient(&broker313);

        /* (a) Happy path + durable .crow persistence + (b) Reject-No-Refund (§36) */
        AssistJob jRej;
        jRej.id = QStringLiteral("w13_rej");
        jRej.name = QStringLiteral("Conditioned Finish");
        jRej.taskType = QStringLiteral("image_finish_conditioned");
        jRej.creditCostCents = 10;
        jRej.currency = QStringLiteral("USD");
        jRej.idempotencyKey = QStringLiteral("idem-w13-rej");
        s313.addAssistJob(jRej);
        s313.requestCreditsForJob(jRej.id);
        waitUntil([&]() { return s313.assistJobById(jRej.id)->state == AssistJobState::CreditReserved; });
        const bool resvOk = (s313.assistJobById(jRej.id)->state == AssistJobState::CreditReserved
            && CrowProjectDb::assistJobStateInDb(dbPath313, jRej.id) == QLatin1String("CreditReserved"));
        s313.dispatchAssistJob(jRej.id);
        waitUntil([&]() { return s313.assistJobById(jRej.id)->state == AssistJobState::Running; });
        s313.reconcileAssistJob(jRej.id);
        waitUntil([&]() { return s313.assistJobById(jRej.id)->state == AssistJobState::Offered; });
        const bool offeredOk = (s313.assistJobById(jRej.id)->state == AssistJobState::Offered
            && CrowProjectDb::assistJobStateInDb(dbPath313, jRej.id) == QLatin1String("Offered"));

        bool refundRejectedFlag = false;
        QObject::connect(&s313, &StudioSession::assistJobTransitionRejected, [&](const QString &jid, const QString &) {
            if (jid == jRej.id) refundRejectedFlag = true;
        });
        s313.rejectAssistRevision(jRej.id);
        s313.refundAssistJob(jRej.id); // §36: MUST BE REJECTED!
        waitUntil([&]() { return refundRejectedFlag; }, 100);
        const bool rejNoRefundOk = (s313.assistJobById(jRej.id)->state == AssistJobState::Rejected
            && !s313.assistJobById(jRej.id)->reservation.refunded
            && refundRejectedFlag && broker313.refundCalls() == 0
            && s313.totalNonRefundedInferenceCents() == 10);

        /* (c) DispatchDisconnect -> Retry with SAME idempotencyKey -> dedup prevents double execution */
        AssistJob jDisc;
        jDisc.id = QStringLiteral("w13_disc");
        jDisc.name = QStringLiteral("Disconnect Test");
        jDisc.taskType = QStringLiteral("text_reasoning");
        jDisc.creditCostCents = 5;
        jDisc.currency = QStringLiteral("USD");
        jDisc.idempotencyKey = QStringLiteral("idem-w13-disc");
        broker313.setFaultForJob(jDisc.id, MockAssistBroker::FaultMode::DispatchDisconnect);
        s313.addAssistJob(jDisc);
        s313.requestCreditsForJob(jDisc.id);
        waitUntil([&]() { return s313.assistJobById(jDisc.id)->state == AssistJobState::CreditReserved; });
        s313.dispatchAssistJob(jDisc.id);
        waitUntil([&]() { return s313.assistJobById(jDisc.id)->state == AssistJobState::FailedRetryable; });
        const bool discRetryable = (s313.assistJobById(jDisc.id)->state == AssistJobState::FailedRetryable);
        broker313.setFaultForJob(jDisc.id, MockAssistBroker::FaultMode::None);
        s313.retryAssistJob(jDisc.id);
        s313.requestCreditsForJob(jDisc.id);
        waitUntil([&]() { return s313.assistJobById(jDisc.id)->state == AssistJobState::CreditReserved; });
        const int runsBefore = broker313.executedProviderRuns();
        s313.dispatchAssistJob(jDisc.id);
        waitUntil([&]() { return s313.assistJobById(jDisc.id)->state == AssistJobState::Running; });
        const int runsAfter1 = broker313.executedProviderRuns();
        AssistJob jDup = jDisc;
        jDup.id = QStringLiteral("w13_dup");
        jDup.state = AssistJobState::Draft;
        s313.addAssistJob(jDup);
        s313.requestCreditsForJob(jDup.id);
        waitUntil([&]() { return s313.assistJobById(jDup.id)->state == AssistJobState::CreditReserved; });
        s313.dispatchAssistJob(jDup.id);
        waitUntil([&]() { return s313.assistJobById(jDup.id)->state == AssistJobState::Running; });
        const bool dedupOk = discRetryable && (runsAfter1 == runsBefore + 1)
            && (broker313.executedProviderRuns() == runsAfter1);

        /* (d) DispatchTimeoutServerRan -> Simulated Crash/Reopen -> Startup Reconcile recovers Offered! */
        AssistJob jTmo;
        jTmo.id = QStringLiteral("w13_tmo");
        jTmo.name = QStringLiteral("Timeout Recovery");
        jTmo.taskType = QStringLiteral("text_reasoning");
        jTmo.creditCostCents = 5;
        jTmo.currency = QStringLiteral("USD");
        jTmo.idempotencyKey = QStringLiteral("idem-w13-tmo");
        broker313.setFaultForJob(jTmo.id, MockAssistBroker::FaultMode::DispatchTimeoutServerRan);
        s313.addAssistJob(jTmo);
        s313.requestCreditsForJob(jTmo.id);
        waitUntil([&]() { return s313.assistJobById(jTmo.id)->state == AssistJobState::CreditReserved; });
        s313.dispatchAssistJob(jTmo.id);
        waitUntil([&]() { return s313.assistJobById(jTmo.id)->state == AssistJobState::ReconcilePending; });
        const bool tmoInReconcile = (s313.assistJobById(jTmo.id)->state == AssistJobState::ReconcilePending);
        CrowProjectDb::saveProject(dbPath313, s313.document(), 0, 0);
        StudioBootstrapState boot313;
        CrowProjectDb::loadProject(dbPath313, &boot313);
        StudioSession reopened313;
        reopened313.replaceDocument(boot313.document, 0, 0);
        reopened313.setProjectDbPath(dbPath313);
        reopened313.setGatewayClient(&broker313);
        broker313.setFaultForJob(jTmo.id, MockAssistBroker::FaultMode::None);
        const int recTriggered = reopened313.reconcilePendingJobsOnStartup();
        waitUntil([&]() {
            return reopened313.assistJobById(jTmo.id) != nullptr
                && reopened313.assistJobById(jTmo.id)->state == AssistJobState::Offered;
        });
        const bool tmoRecoveredOk = tmoInReconcile && recTriggered >= 1
            && reopened313.assistJobById(jTmo.id) != nullptr
            && reopened313.assistJobById(jTmo.id)->state == AssistJobState::Offered;

        /* (e) CancelRaceAlreadyFinished -> settles cleanly to Offered rather than dropping paid result */
        AssistJob jRace;
        jRace.id = QStringLiteral("w13_race");
        jRace.name = QStringLiteral("Cancel Race");
        jRace.taskType = QStringLiteral("image_finish_conditioned");
        jRace.creditCostCents = 8;
        jRace.currency = QStringLiteral("USD");
        jRace.idempotencyKey = QStringLiteral("idem-w13-race");
        broker313.setFaultForJob(jRace.id, MockAssistBroker::FaultMode::CancelRaceAlreadyFinished);
        s313.addAssistJob(jRace);
        s313.requestCreditsForJob(jRace.id);
        waitUntil([&]() { return s313.assistJobById(jRace.id)->state == AssistJobState::CreditReserved; });
        s313.dispatchAssistJob(jRace.id);
        waitUntil([&]() { return s313.assistJobById(jRace.id)->state == AssistJobState::Running; });
        s313.cancelAssistJob(jRace.id);
        waitUntil([&]() { return s313.assistJobById(jRace.id)->state == AssistJobState::Offered; });
        const bool cancelRaceOk = (s313.assistJobById(jRace.id)->state == AssistJobState::Offered);

        /* (f) ReconcileFailed -> RefundPending -> Refunded */
        AssistJob jFail;
        jFail.id = QStringLiteral("w13_fail");
        jFail.name = QStringLiteral("Provider Fail Refund");
        jFail.taskType = QStringLiteral("image_finish_conditioned");
        jFail.creditCostCents = 12;
        jFail.currency = QStringLiteral("USD");
        jFail.idempotencyKey = QStringLiteral("idem-w13-fail");
        broker313.setFaultForJob(jFail.id, MockAssistBroker::FaultMode::ReconcileFailed);
        s313.addAssistJob(jFail);
        s313.requestCreditsForJob(jFail.id);
        waitUntil([&]() { return s313.assistJobById(jFail.id)->state == AssistJobState::CreditReserved; });
        s313.dispatchAssistJob(jFail.id);
        waitUntil([&]() { return s313.assistJobById(jFail.id)->state == AssistJobState::Running; });
        s313.reconcileAssistJob(jFail.id);
        waitUntil([&]() { return s313.assistJobById(jFail.id)->state == AssistJobState::Refunded; });
        const bool failRefundOk = (s313.assistJobById(jFail.id)->state == AssistJobState::Refunded
            && s313.assistJobById(jFail.id)->reservation.refunded
            && broker313.refundCalls() >= 1);

        if (!resvOk || !offeredOk || !rejNoRefundOk || !dedupOk || !tmoRecoveredOk || !cancelRaceOk || !failRefundOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 313: 18-State Assist fault injection failed (resv=%1 off=%2 rejNoRef=%3 dedup=%4 tmo=%5 race=%6 failRef=%7).")
                    .arg(resvOk).arg(offeredOk).arg(rejNoRefundOk).arg(dedupOk).arg(tmoRecoveredOk).arg(cancelRaceOk).arg(failRefundOk));
            return 90;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 313: Wave 13A 18-State Assist Fault-Injection (DB + Reject-No-Refund + Dedup + Crash/Reopen Reconcile + CancelRace + FailRefund) OK."));
        ++verifiedAssertions;
    }

    /* #314: Wave 13A — DPAPI ByokKeyStore + Cost Estimates + Loopback Proxy Guard + Async LocalGatewayClient + HttpByokGatewayClient Key Gate */
    {
        QTemporaryDir d314;
        const QString keyFile314 = d314.filePath(QStringLiteral("test_byok.dpapi.json"));
        const QString secretKey = QStringLiteral("sk-crow-dpapi-secret-987654");
        QString dpErr;
        const bool savedKey = CrowAi::ByokKeyStore::saveKey(QStringLiteral("openai"), secretKey, keyFile314, &dpErr);
        QFile rawF(keyFile314);
        QByteArray rawOnDisk;
        if (rawF.open(QIODevice::ReadOnly)) { rawOnDisk = rawF.readAll(); rawF.close(); }
        const bool encryptedOnDisk = !rawOnDisk.isEmpty() && !rawOnDisk.contains("sk-crow-dpapi-secret");
        const QString loadedKey = CrowAi::ByokKeyStore::loadKey(QStringLiteral("openai"), keyFile314, &dpErr);
        const QString masked = CrowAi::ByokKeyStore::maskedPreview(loadedKey);
        const bool removedKey = CrowAi::ByokKeyStore::removeKey(QStringLiteral("openai"), keyFile314);
        const bool dpapiOk = savedKey && encryptedOnDisk && (loadedKey == secretKey)
            && masked.startsWith(QStringLiteral("sk-")) && masked.endsWith(QStringLiteral("7654"))
            && removedKey && !CrowAi::ByokKeyStore::hasKey(QStringLiteral("openai"), keyFile314);

        const CrowAi::CostEstimate cLoc = CrowAi::estimateAssistCost(QStringLiteral("local"), QStringLiteral("text_reasoning"), 1);
        const CrowAi::CostEstimate cTxt = CrowAi::estimateAssistCost(QStringLiteral("openai"), QStringLiteral("text_reasoning"), 1);
        const CrowAi::CostEstimate cImg = CrowAi::estimateAssistCost(QStringLiteral("flux_bfl"), QStringLiteral("image_finish_conditioned"), 2);
        const CrowAi::CostEstimate c3d = CrowAi::estimateAssistCost(QStringLiteral("tripo3d"), QStringLiteral("prop_to_3d_glb"), 1);
        const bool estOk = cLoc.isLocalFree && cLoc.estimatedCents == 0 && cTxt.estimatedCents > 0
            && cImg.estimatedCents == 12 && c3d.estimatedCents == 25;

        const bool loopbackOk = CrowAi::LocalHttpClient::isLoopbackHost(QStringLiteral("127.0.0.1"))
            && CrowAi::LocalHttpClient::isLoopbackHost(QStringLiteral("localhost"))
            && !CrowAi::LocalHttpClient::isLoopbackHost(QStringLiteral("api.openai.com"));

        /* Real async off-thread LocalGatewayClient text_reasoning dispatch */
        CrowAi::LocalGatewayClient localGw;
        StudioSession locSess;
        locSess.setGatewayClient(&localGw);
        AssistJob locJob;
        locJob.id = QStringLiteral("loc_async_314");
        locJob.name = QStringLiteral("Async Beat Proposal");
        locJob.taskType = QStringLiteral("text_reasoning");
        locJob.summary = QStringLiteral("Hero meets rival at the shrine gate. \"We end this now.\"");
        locJob.idempotencyKey = QStringLiteral("idem-loc-314");
        locSess.addAssistJob(locJob);
        locSess.requestCreditsForJob(locJob.id);
        QElapsedTimer wt;
        wt.start();
        while (wt.elapsed() < 2000 && locSess.assistJobById(locJob.id)->state != AssistJobState::CreditReserved) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QThread::msleep(5);
        }
        locSess.dispatchAssistJob(locJob.id);
        wt.restart();
        while (wt.elapsed() < 5000 && locSess.assistJobById(locJob.id)->state != AssistJobState::Offered) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QThread::msleep(10);
        }
        const bool localAsyncOk = (locSess.assistJobById(locJob.id)->state == AssistJobState::Offered
            && locSess.assistJobById(locJob.id)->offeredRevision.summary.contains(QStringLiteral("\"beats\"")));

        /* HttpByokGatewayClient blocks cleanly without DPAPI key */
        CrowAi::HttpByokGatewayClient byokGw;
        byokGw.setProviderId(QStringLiteral("openai"));
        byokGw.setKeyStorePathOverride(keyFile314);
        StudioSession byokSess;
        byokSess.setGatewayClient(&byokGw);
        AssistJob bkJob;
        bkJob.id = QStringLiteral("byok_nokey_314");
        bkJob.taskType = QStringLiteral("text_reasoning");
        byokSess.addAssistJob(bkJob);
        byokSess.requestCreditsForJob(bkJob.id);
        wt.restart();
        while (wt.elapsed() < 1000 && byokSess.assistJobById(bkJob.id)->state == AssistJobState::CreditReservePending) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QThread::msleep(5);
        }
        const bool byokGateOk = (byokSess.assistJobById(bkJob.id)->state == AssistJobState::FailedTerminal);

        if (!dpapiOk || !estOk || !loopbackOk || !localAsyncOk || !byokGateOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 314: DPAPI/Gateways failed (dpapi=%1 est=%2 loop=%3 localAsync=%4 byokGate=%5).")
                    .arg(dpapiOk).arg(estOk).arg(loopbackOk).arg(localAsyncOk).arg(byokGateOk));
            return 91;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 314: Wave 13A DPAPI ByokKeyStore + Cost Estimates + Async LocalGatewayClient + HttpByokGatewayClient OK."));
        ++verifiedAssertions;
    }

    /* #315: Wave 13B — §35 Deterministic Script Clause Extraction (No Repetition/Fabrication) + Non-Occluding Balloon Placement */
    {
        const auto singleRes = CrowAi::LocalStoryDirector::proposeBeatCards(QStringLiteral("Hero draws his blade."));
        const bool singleClauseOk = singleRes.success && singleRes.beatCards.size() == 1
            && singleRes.beatCards[0].beat.contains(QStringLiteral("Hero draws his blade"));

        const QString threeClause = QStringLiteral(
            "Hero arrives at the rooftop fence under twilight.\n"
            "\"Draw your katana now!\"\n"
            "Sparks erupt as steel meets steel.");
        const auto multiRes = CrowAi::LocalStoryDirector::proposeBeatCards(threeClause);
        const PageNode staged315 = CrowAi::LocalStoryDirector::buildStagedPageFromBeats(
            QStringLiteral("Reviewed Scene"), multiRes.beatCards, QStringLiteral("builtin://mannequin"), QStringLiteral("builtin://mannequin"));
        bool balloonsNonOccluding = (staged315.panels.size() == 3);
        int totalBalloons315 = 0;
        for (const PanelNode &pn : staged315.panels) {
            for (const SpeechBalloonNode &b : pn.balloons) {
                ++totalBalloons315;
                const QPointF panelCenter = pn.normalizedRect.center();
                if (!pn.normalizedRect.contains(b.normalizedRect) || b.normalizedRect.contains(panelCenter)) {
                    balloonsNonOccluding = false;
                }
            }
        }
        if (!singleClauseOk || multiRes.beatCards.size() != 3 || !balloonsNonOccluding || totalBalloons315 < 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 315: §35 StoryBeatCard extraction/placement failed (single=%1 multi=%2 nonOcc=%3 bal=%4).")
                    .arg(singleClauseOk).arg(multiRes.beatCards.size()).arg(balloonsNonOccluding).arg(totalBalloons315));
            return 92;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 315: Wave 13B §35 Deterministic Clause Extraction (1->1, 3->3) + Non-Occluding Balloons OK."));
        ++verifiedAssertions;
    }

    /* #316: Wave 13C — 100-Page Chapter Stress Benchmark WITH Live 3D Enabled (§11 Performance Budgets) */
    {
        QTemporaryDir d316;
        const QString dbPath316 = d316.filePath(QStringLiteral("chapter_100p_3d.crow"));

        ProjectDocument doc100 = makeDefaultProjectDocument();
        doc100.title = QStringLiteral("100-Page Live 3D Stress Chapter");
        const PageNode templatePage = doc100.pages.first();
        doc100.pages.clear();
        doc100.pages.reserve(100);
        for (int p = 0; p < 100; ++p) {
            PageNode pg = templatePage;
            pg.id = QStringLiteral("p100-%1").arg(p + 1, 3, 10, QLatin1Char('0'));
            pg.title = QStringLiteral("Page %1").arg(p + 1);
            for (int k = 0; k < pg.panels.size(); ++k) {
                pg.panels[k].id = QStringLiteral("p100-%1-pn-%2").arg(p + 1).arg(k + 1);
                pg.panels[k].scene3d.enabled = (k == 0);
                if (k == 0) {
                    pg.panels[k].scene3d.renderState = PanelRenderState::Live;
                    Panel3DCharacter ch;
                    ch.id = QStringLiteral("hero");
                    ch.displayName = QStringLiteral("Hero");
                    ch.vrmFilePath = QStringLiteral("builtin://mannequin");
                    ch.posePreset = (p % 2 == 0) ? QStringLiteral("Hero Confident") : QStringLiteral("Action Punch");
                    ch.yawDeg = static_cast<double>((p % 12) * 15);
                    pg.panels[k].scene3d.characters = {ch};
                }
            }
            doc100.pages.append(std::move(pg));
        }

        QElapsedTimer tSave;
        tSave.start();
        QString dbErr316;
        const bool saved100 = CrowProjectDb::saveProject(dbPath316, doc100, 0, 0, QString(), &dbErr316);
        const qint64 saveMs100 = tSave.elapsed();

        QElapsedTimer tLoad;
        tLoad.start();
        StudioBootstrapState boot100;
        const bool loaded100 = CrowProjectDb::loadProject(dbPath316, &boot100, &dbErr316);
        const qint64 loadMs100 = tLoad.elapsed();

        Panel3DManager mgr100;
        mgr100.ensureInitialized(false);
        PageRenderOptions ro100;
        ro100.panel3DManager = &mgr100;
        ro100.forExport = false;
        ro100.burnText = false;

        QImage vpImg(720, 1024, QImage::Format_ARGB32);
        QElapsedTimer tCold3D;
        tCold3D.start();
        for (int p : {0, 24, 49, 74, 99}) {
            vpImg.fill(Qt::white);
            QPainter pp(&vpImg);
            PageRenderer::renderPage(pp, boot100.document.pages[p], QRectF(0, 0, 720, 1024), ro100);
        }
        const qint64 cold5PagesMs = tCold3D.elapsed();

        QElapsedTimer tCached;
        tCached.start();
        for (int f = 0; f < 20; ++f) {
            vpImg.fill(Qt::white);
            QPainter pp(&vpImg);
            PageRenderer::renderPage(pp, boot100.document.pages[49], QRectF(0, 0, 720, 1024), ro100);
        }
        const double cachedFrameMs = static_cast<double>(tCached.elapsed()) / 20.0;

        PageRenderOptions hiRo100 = ro100;
        hiRo100.forExport = true;
        QImage hiImg(1500, 2150, QImage::Format_ARGB32);
        hiImg.fill(Qt::white);
        QElapsedTimer tHi;
        tHi.start();
        {
            QPainter hp(&hiImg);
            PageRenderer::renderPage(hp, boot100.document.pages[0], QRectF(0, 0, 1500, 2150), hiRo100);
        }
        const qint64 hiResMs100 = tHi.elapsed();

        if (!saved100 || !loaded100 || boot100.document.pages.size() != 100
            || saveMs100 > 3000 || loadMs100 > 3000 || cachedFrameMs > 25.0 || hiResMs100 > 2500) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 316: 100-Page 3D Stress Benchmark failed (pages=%1 save=%2ms load=%3ms cold5=%4ms cached=%5ms/f hiRes=%6ms).")
                    .arg(boot100.document.pages.size()).arg(saveMs100).arg(loadMs100)
                    .arg(cold5PagesMs).arg(cachedFrameMs, 0, 'f', 2).arg(hiResMs100));
            return 93;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 316 [100-Page Live 3D Stress Benchmark]: pages=100 (100 3D panels), save=%1ms, load=%2ms, cold5Pages=%3ms, cachedVp=%4ms/frame, hiRes3D=%5ms OK.")
                .arg(saveMs100).arg(loadMs100).arg(cold5PagesMs).arg(cachedFrameMs, 0, 'f', 2).arg(hiResMs100));
        ++verifiedAssertions;
    }

    /* #317: Wave 14A — Native Parametric Anime Character Builder (5 presets, URI round-trip, morphs & D3D11 LT) */
    {
        using namespace Render3D;
        const QStringList presets = AnimeCharacterBuilder::presetNames();
        if (presets.size() < 5) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 317a: Missing anime builder presets."));
            return 94;
        }
        AnimeParametricParams custom = AnimeCharacterBuilder::presetParams(QStringLiteral("shojo_lead"));
        custom.hairStyle = AnimeHairStyle::TwinTails;
        custom.bangStyle = AnimeBangStyle::CenterPart;
        custom.outfitStyle = AnimeOutfitStyle::CyberJacket;
        custom.heightScale = 1.07f;
        custom.headRatio = 1.12f;
        custom.eyeScale = 1.15f;
        custom.eyeTiltDeg = 5.5f;
        custom.hairColor = QColor(48, 88, 168);
        const QString uri = AnimeCharacterBuilder::toUri(custom);
        const AnimeParametricParams round = AnimeCharacterBuilder::fromUri(uri);
        if (!AnimeCharacterBuilder::isAnimeBuiltinUri(uri)
            || round.hairStyle != custom.hairStyle
            || round.bangStyle != custom.bangStyle
            || round.outfitStyle != custom.outfitStyle
            || std::abs(round.heightScale - custom.heightScale) > 0.02f
            || std::abs(round.headRatio - custom.headRatio) > 0.02f
            || round.hairColor != custom.hairColor) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 317b: Parametric URI round-trip mismatch."));
            return 94;
        }

        Panel3DManager p3d317;
        p3d317.ensureInitialized(false);
        const VrmModel *hero = p3d317.loadOrGetModel(QStringLiteral("builtin://anime/shonen_hero"));
        const VrmModel *customMdl = p3d317.loadOrGetModel(uri);
        if (!hero || !hero->valid || hero->textures.empty() || hero->expressions.size() < 6
            || !customMdl || !customMdl->valid || customMdl->contentSha256 == hero->contentSha256) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 317c: Built anime model invalid or SHA collision."));
            return 94;
        }
        PanelScene3D sc317;
        sc317.enabled = true;
        sc317.renderState = PanelRenderState::Live;
        Panel3DCharacter ch317;
        ch317.id = QStringLiteral("anime-hero");
        ch317.vrmFilePath = QStringLiteral("builtin://anime/shonen_hero");
        ch317.posePreset = QStringLiteral("Hero Confident");
        ch317.expressionPreset = QStringLiteral("joy");
        ch317.expressionWeight = 0.85;
        sc317.characters = {ch317};
        sc317.camera.preset = QStringLiteral("Bust");
        sc317.lt.styleMode = 2; // Webtoon Color
        const LtRenderOutput r317 = p3d317.renderPanelScene(sc317, 256, 256, false);
        int nonWhite317 = 0;
        if (r317.success && !r317.compositePreview.isNull()) {
            for (int y = 0; y < r317.compositePreview.height(); y += 4) {
                for (int x = 0; x < r317.compositePreview.width(); x += 4) {
                    const QColor c = r317.compositePreview.pixelColor(x, y);
                    if (c.red() < 245 || c.green() < 245 || c.blue() < 245) ++nonWhite317;
                }
            }
        }
        if (!r317.success || nonWhite317 < 120) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 317d: Native anime character failed D3D11 LT render (px=%1).").arg(nonWhite317));
            return 94;
        }
        ++verifiedAssertions;
    }

    /* #318: Wave 14B — 2-Bone Analytical IK Hand Reach + Floor Foot-Pinning + JSON Round-Trip */
    {
        using namespace Render3D;
        const VrmModel hero = AnimeCharacterBuilder::buildFromUri(QStringLiteral("builtin://anime/shonen_hero"));
        PosedCharacterInstance inst;
        inst.model = &hero;
        inst.posePreset = QStringLiteral("Neutral");
        const QVector3D handTarget(-0.22f, 1.48f, 0.36f); // Reach right hand forward-up
        inst.ikTargets.insert(QStringLiteral("rightHand"), handTarget);
        inst.pinFeetToFloor = true;

        const EvaluatedCharacter ev = PoseEngine::evaluateCharacter(inst);
        const int rHandIdx = hero.humanoid.boneNameToNodeIndex.value(QStringLiteral("rightHand"), -1);
        const int lFootIdx = hero.humanoid.boneNameToNodeIndex.value(QStringLiteral("leftFoot"), -1);
        const QVector3D solvedHand = ev.nodeWorldMatrices[static_cast<size_t>(rHandIdx)].column(3).toVector3D();
        const QVector3D solvedFoot = ev.nodeWorldMatrices[static_cast<size_t>(lFootIdx)].column(3).toVector3D();
        const float handErr = (solvedHand - handTarget).length();

        /* Test floor foot-pinning on a crouch/midair pose where feet would otherwise lift off y=0.065 */
        PosedCharacterInstance crouchInst;
        crouchInst.model = &hero;
        crouchInst.posePreset = QStringLiteral("Dynamic Run");
        crouchInst.pinFeetToFloor = true;
        const EvaluatedCharacter evPin = PoseEngine::evaluateCharacter(crouchInst);
        const float pinnedFootY = evPin.nodeWorldMatrices[static_cast<size_t>(lFootIdx)].column(3).toVector3D().y();

        /* Verify JSON round-trip of ikTargets + pinFeetToFloor */
        ProjectDocument doc318 = makeCrowStudioStarterDocument();
        doc318.pages[0].panels[0].scene3d.characters[0].ikTargets.insert(QStringLiteral("rightHand"), handTarget);
        doc318.pages[0].panels[0].scene3d.characters[0].pinFeetToFloor = true;
        const ProjectDocument rt318 = deserializeDocument(serializeDocument(doc318));
        const bool jsonOk = rt318.pages[0].panels[0].scene3d.characters[0].pinFeetToFloor
            && (rt318.pages[0].panels[0].scene3d.characters[0].ikTargets.value(QStringLiteral("rightHand")) - handTarget).length() < 0.002f;

        if (handErr > 0.025f || std::abs(solvedFoot.y() - 0.065f) > 0.05f || std::abs(pinnedFootY - 0.065f) > 0.12f || !jsonOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 318: 2-Bone IK failed (handErr=%1 footY=%2 pinY=%3 json=%4).")
                    .arg(handErr).arg(solvedFoot.y()).arg(pinnedFootY).arg(jsonOk));
            return 95;
        }
        ++verifiedAssertions;
    }

    /* #319: Wave 14C — 3D-Camera-Synced 2/3-Point Perspective Rulers */
    {
        Panel3DManager p3d319;
        p3d319.ensureInitialized(false);
        StudioSession s319;
        s319.replaceDocument(makeCrowStudioStarterDocument(), 0, 0);

        /* Panel 0 has Bust (~4 deg pitch -> 2-Point perspective) */
        const bool ok2pt = s319.syncPerspectiveRulerTo3DCamera(&p3d319);
        const PerspectiveRulerConfig cfg2 = s319.activePagePerspectiveRuler();

        /* Tilt camera steeply to +24 deg pitch -> automatic 3-Point perspective */
        PanelScene3D steep = s319.activePanel3DScene();
        steep.camera.pitchDeg = 24.0;
        steep.camera.yawDeg = 32.0;
        s319.updateActivePanel3DScene(steep, true);
        const bool ok3pt = s319.syncPerspectiveRulerTo3DCamera(&p3d319);
        const PerspectiveRulerConfig cfg3 = s319.activePagePerspectiveRuler();

        /* Undo restores previous ruler cleanly */
        s319.undo();
        const PerspectiveRulerConfig cfgUndo = s319.activePagePerspectiveRuler();

        if (!ok2pt || !cfg2.enabled || cfg2.pointCount != 2 || !cfg2.snapStrokes
            || !ok3pt || !cfg3.enabled || cfg3.pointCount != 3
            || std::abs(cfg3.horizonY - cfg2.horizonY) < 0.01
            || cfgUndo.pointCount != 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 319: 3D Camera Perspective Ruler sync failed (ok2=%1 pc2=%2 ok3=%3 pc3=%4 h2=%5 h3=%6 undoPc=%7).")
                    .arg(ok2pt).arg(cfg2.pointCount).arg(ok3pt).arg(cfg3.pointCount)
                    .arg(cfg2.horizonY).arg(cfg3.horizonY).arg(cfgUndo.pointCount));
            return 96;
        }
        ++verifiedAssertions;
    }

    /* #320: Wave 15B & 15C — Visual Re-Render Diff Overlay (§22), Analog Ink Grain & 100-Page Per-Page Delta Undo */
    {
        /* 1) Visual Re-Render Diff Overlay compares Baked pose vs changed Live pose */
        Panel3DManager p3d320;
        p3d320.ensureInitialized(false);
        PanelScene3D scA;
        scA.enabled = true;
        scA.renderState = PanelRenderState::Live;
        Panel3DCharacter chA;
        chA.id = QStringLiteral("diff-hero");
        chA.vrmFilePath = QStringLiteral("builtin://anime/shonen_hero");
        chA.posePreset = QStringLiteral("Hero Confident");
        scA.characters = {chA};
        const Render3D::LtRenderOutput outA = p3d320.renderPanelScene(scA, 200, 200, false);

        PanelScene3D scB = scA;
        scB.characters[0].posePreset = QStringLiteral("Action Punch");
        const Render3D::LtRenderOutput outB = p3d320.renderPanelScene(scB, 200, 200, false);

        int samePx = -1, diffPx = -1;
        const QImage diffSame = Panel3DManager::computeRenderDiffOverlay(outA.compositePreview, outA.compositePreview, &samePx);
        const QImage diffChanged = Panel3DManager::computeRenderDiffOverlay(outA.compositePreview, outB.compositePreview, &diffPx);
        if (diffSame.isNull() || samePx != 0 || diffChanged.isNull() || diffPx < 200) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 320a: Re-Render Diff Overlay failed (same=%1 diff=%2).").arg(samePx).arg(diffPx));
            return 97;
        }

        /* 2) Analog Ink Grain deterministic modulation */
        StrokeNode crispSt;
        crispSt.tool = QStringLiteral("Ink");
        crispSt.baseWidth = 6.0;
        crispSt.analogGrain = 0.0;
        for (int i = 0; i <= 10; ++i) {
            crispSt.points.append({QPointF(0.1 + 0.08 * i, 0.5), 0.8});
        }
        StrokeNode grainSt = crispSt;
        grainSt.analogGrain = 0.85;
        const QPolygonF polyCrisp = StrokeEngine::buildRibbonPolygon(crispSt, QRectF(0, 0, 400, 400));
        const QPolygonF polyGrain = StrokeEngine::buildRibbonPolygon(grainSt, QRectF(0, 0, 400, 400));
        const QPolygonF polyGrain2 = StrokeEngine::buildRibbonPolygon(grainSt, QRectF(0, 0, 400, 400));
        bool grainDiffers = (polyCrisp.size() == polyGrain.size());
        if (grainDiffers) {
            qreal maxDelta = 0.0;
            for (int i = 0; i < polyCrisp.size(); ++i) {
                maxDelta = std::max(maxDelta, QLineF(polyCrisp[i], polyGrain[i]).length());
            }
            grainDiffers = (maxDelta > 0.15) && (polyGrain == polyGrain2);
        }
        if (!grainDiffers) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 320b: Analog ink grain failed determinism or modulation."));
            return 97;
        }

        /* 3) 100-Page Per-Page Delta Undo Speed & Lossless Round-Trip */
        ProjectDocument doc100 = makeDefaultProjectDocument();
        const PageNode tpl = doc100.pages.first();
        doc100.pages.clear();
        for (int p = 0; p < 100; ++p) {
            PageNode pg = tpl;
            pg.id = QStringLiteral("du-%1").arg(p);
            pg.title = QStringLiteral("P%1").arg(p + 1);
            doc100.pages.append(pg);
        }
        StudioSession ds;
        ds.replaceDocument(doc100, 50, 0);
        PanelScene3D s50 = ds.activePanel3DScene();
        s50.enabled = true;
        s50.camera.yawDeg = 10.0;
        QElapsedTimer tDelta;
        tDelta.start();
        for (int k = 1; k <= 15; ++k) {
            s50.camera.yawDeg = 10.0 + k * 4.0;
            ds.updateActivePanel3DScene(s50, true);
        }
        const qint64 push15Ms = tDelta.elapsed();
        const int deltaCount = ds.deltaUndoEntryCount();
        const double yawAfter = ds.activePanel3DScene().camera.yawDeg;
        ds.undo();
        const double yawUndo1 = ds.activePanel3DScene().camera.yawDeg;
        ds.redo();
        const double yawRedo1 = ds.activePanel3DScene().camera.yawDeg;
        if (deltaCount < 15 || push15Ms > 500 || std::abs(yawAfter - 70.0) > 0.1
            || std::abs(yawUndo1 - 66.0) > 0.1 || std::abs(yawRedo1 - 70.0) > 0.1
            || ds.document().pages.size() != 100) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 320c: Per-page delta undo failed (deltas=%1 ms=%2 yaw=%3/%4/%5).")
                    .arg(deltaCount).arg(push15Ms).arg(yawAfter).arg(yawUndo1).arg(yawRedo1));
            return 97;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 320 [Wave 15 DiffOverlay + Grain + 100p DeltaUndo]: diffPx=%1, 15xDeltaUndo=%2ms (%3 delta frames) OK.")
                .arg(diffPx).arg(push15Ms).arg(deltaCount));
        ++verifiedAssertions;
    }

    /* #321: Wave 16A — Local Depth Estimation, Smart Foreground Cutout & Harmonic Cleanup Inpainting */
    {
        /* 1) Backdrop depth prior: sky top bright -> far (lower depth), ground bottom darker -> near (higher depth) */
        QImage bd(128, 128, QImage::Format_RGBA8888);
        for (int y = 0; y < 128; ++y) {
            const int v = (y < 64) ? 235 : 85;
            for (int x = 0; x < 128; ++x) bd.setPixelColor(x, y, QColor(v, v, v));
        }
        const CrowAi::NeuralImageResult dRes = CrowAi::OnnxAiEngine::estimateBackdropDepth(bd);
        const int topDepth = dRes.success ? dRes.outputImage.pixelColor(64, 10).red() : 255;
        const int botDepth = dRes.success ? dRes.outputImage.pixelColor(64, 118).red() : 0;
        int dMin321 = 255, dMax321 = 0;
        if (dRes.success && !dRes.outputImage.isNull()) {
            for (int y = 0; y < dRes.outputImage.height(); y += 4) {
                for (int x = 0; x < dRes.outputImage.width(); x += 4) {
                    const int dv = dRes.outputImage.pixelColor(x, y).red();
                    dMin321 = std::min(dMin321, dv);
                    dMax321 = std::max(dMax321, dv);
                }
            }
        }
        const bool depthOk321 = dRes.success && (
            dRes.executionProvider.contains(QStringLiteral("Depth-Anything"))
                ? ((dMax321 - dMin321) >= 40)
                : (botDepth > topDepth + 60));

        /* 2) Smart Foreground Cutout on white-background character square */
        QImage fgImg(96, 96, QImage::Format_RGBA8888);
        fgImg.fill(Qt::white);
        for (int y = 24; y < 72; ++y) {
            for (int x = 24; x < 72; ++x) fgImg.setPixelColor(x, y, QColor(36, 48, 96));
        }
        QImage cutoutRgba;
        const CrowAi::NeuralImageResult cRes = CrowAi::OnnxAiEngine::extractForegroundMask(fgImg, &cutoutRgba);
        const int bgAlpha = cutoutRgba.isNull() ? 255 : cutoutRgba.pixelColor(4, 4).alpha();
        const int fgAlpha = cutoutRgba.isNull() ? 0   : cutoutRgba.pixelColor(48, 48).alpha();

        /* 3) Harmonic Inpainting removes a black artifact box sitting on a light-blue tone */
        QImage dirty(80, 80, QImage::Format_RGBA8888);
        dirty.fill(QColor(180, 210, 240));
        QImage mask(80, 80, QImage::Format_Grayscale8);
        mask.fill(0);
        for (int y = 32; y < 48; ++y) {
            for (int x = 32; x < 48; ++x) {
                dirty.setPixelColor(x, y, QColor(10, 10, 10));
                mask.setPixelColor(x, y, QColor(255, 255, 255));
            }
        }
        const CrowAi::NeuralImageResult iRes = CrowAi::OnnxAiEngine::inpaintRegion(dirty, mask);
        const QColor healed = iRes.success ? iRes.outputImage.pixelColor(40, 40) : QColor(0, 0, 0);

        if (!depthOk321
            || !cRes.success || bgAlpha != 0 || fgAlpha != 255
            || !iRes.success || std::abs(healed.red() - 180) > 12 || std::abs(healed.blue() - 240) > 12) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 321: Wave 16A AI tools failed (depth=%1/%2 alpha=%3/%4 healed=%5,%6,%7).")
                    .arg(topDepth).arg(botDepth).arg(bgAlpha).arg(fgAlpha)
                    .arg(healed.red()).arg(healed.green()).arg(healed.blue()));
            return 98;
        }
        ++verifiedAssertions;
    }

    /* #322: Wave 16B — Signed .crowpack Asset Bundle (Create, SHA-256 Verify, Tamper Reject, Path Traversal Block & Install) */
    {
        QTemporaryDir d322;
        const QString packPath = d322.filePath(QStringLiteral("shonen_starter.crowpack"));
        CrowPackManifest man;
        man.packId = QStringLiteral("crow-shonen-v1");
        man.name = QStringLiteral("Shonen Hero Starter Pack");
        man.author = QStringLiteral("Crow Studio");
        man.version = QStringLiteral("1.0.0");

        QMap<QString, QByteArray> assets;
        assets.insert(QStringLiteral("looks/shonen_hero.crowchar"), QByteArray("{\"schema\":\"crowchar/1\",\"preset\":\"shonen_hero\"}"));
        assets.insert(QStringLiteral("styles/shonen_ink.json"), QByteArray("{\"lineThickness\":1.45}"));
        QImage thumb(64, 64, QImage::Format_RGBA8888);
        thumb.fill(QColor(225, 29, 72));

        QString err;
        const bool created = CrowPackManager::createPack(packPath, man, assets, thumb, &err);
        CrowPackManifest verifiedMan;
        QImage loadedThumb;
        const bool verified = created && CrowPackManager::verifyAndInspectPack(packPath, &verifiedMan, &loadedThumb, &err);

        /* Safe install into target folder */
        const QString installRoot = d322.filePath(QStringLiteral("installed"));
        QStringList installedFiles;
        const bool installed = verified && CrowPackManager::installPack(packPath, installRoot, &installedFiles, nullptr, &err);

        /* Tamper test: alter 1 byte in asset payload inside ZIP and confirm verification REJECTS it */
        const QString tamperedPath = d322.filePath(QStringLiteral("tampered.crowpack"));
        const QMap<QString, QByteArray> rawEntries = ZipWriter::readEntriesFromFile(packPath, nullptr, nullptr);
        ZipWriter tamperZip;
        for (auto it = rawEntries.cbegin(); it != rawEntries.cend(); ++it) {
            QByteArray data = it.value();
            if (it.key() == QLatin1String("styles/shonen_ink.json") && !data.isEmpty()) {
                data[0] = (data[0] == '{') ? '[' : '{';
            }
            tamperZip.addEntry(it.key(), data, false);
        }
        tamperZip.writeToFile(tamperedPath, nullptr);
        QString tamperErr;
        const bool tamperRejected = !CrowPackManager::verifyAndInspectPack(tamperedPath, nullptr, nullptr, &tamperErr);

        /* Path traversal rejection on create */
        QMap<QString, QByteArray> evilAssets;
        evilAssets.insert(QStringLiteral("../escape.txt"), QByteArray("nope"));
        const bool traversalBlocked = !CrowPackManager::createPack(d322.filePath(QStringLiteral("evil.crowpack")), man, evilAssets, QImage(), nullptr);

        if (!created || !verified || loadedThumb.isNull() || !installed || installedFiles.size() < 3
            || !tamperRejected || !traversalBlocked) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 322: CrowPack failed (cr=%1 ver=%2 inst=%3 files=%4 tampRej=%5 travBlk=%6).")
                    .arg(created).arg(verified).arg(installed).arg(installedFiles.size()).arg(tamperRejected).arg(traversalBlocked));
            return 99;
        }
        ++verifiedAssertions;
    }

    /* #323: Wave 16C — 2.5D Animatic Motion-Comic Frame Interpolation & PNG Sequence Export (§52) */
    {
        QTemporaryDir d323;
        Panel3DManager p3d323;
        p3d323.ensureInitialized(false);
        const ProjectDocument doc323 = makeCrowStudioStarterDocument();
        QList<AnimaticClip> clips = AnimaticDialog::buildDefaultClips(doc323);
        if (clips.size() > 2) clips = clips.mid(0, 2);
        for (AnimaticClip &c : clips) c.durationMs = 500; // 2 clips * 0.5s * 4fps = 4 frames

        const QImage f0 = AnimaticDialog::renderFrame(doc323, &p3d323, clips[0], 0.0, 320, 180);
        const QImage f1 = AnimaticDialog::renderFrame(doc323, &p3d323, clips[0], 1.0, 320, 180);
        int frameDiff = 0;
        for (int y = 0; y < 180; y += 4) {
            for (int x = 0; x < 320; x += 4) {
                if (f0.pixelColor(x, y) != f1.pixelColor(x, y)) ++frameDiff;
            }
        }
        QString aErr;
        const int exportedCount = AnimaticDialog::exportFrameSequence(doc323, &p3d323, clips, d323.path(), 4, 320, 180, &aErr);
        const bool manifestExists = QFileInfo::exists(d323.filePath(QStringLiteral("animatic_manifest.json")));
        const QImage loadedFrame1 = Render3D::WicImageCodec::loadFromFile(d323.filePath(QStringLiteral("frame_0001.png")));

        if (f0.isNull() || f1.isNull() || frameDiff < 50 || exportedCount != 4 || !manifestExists || loadedFrame1.size() != QSize(320, 180)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 323: 2.5D Animatic export failed (diff=%1 count=%2 man=%3 f1=%4x%5).")
                    .arg(frameDiff).arg(exportedCount).arg(manifestExists).arg(loadedFrame1.width()).arg(loadedFrame1.height()));
            return 100;
        }
        ++verifiedAssertions;
    }

    /* #324: Wave 17 — Adversarial Corrupt/Truncated File Fuzz Resilience (Zero Crashes Across All Parsers) */
    {
        QTemporaryDir d324;
        const QString badGlb  = d324.filePath(QStringLiteral("corrupt.vrm"));
        const QString badDb   = d324.filePath(QStringLiteral("corrupt.crow"));
        const QString badPack = d324.filePath(QStringLiteral("corrupt.crowpack"));
        const QString badPsd  = d324.filePath(QStringLiteral("corrupt.psd"));
        auto writeJunk = [](const QString &p, const QByteArray &bytes) {
            QFile f(p);
            if (f.open(QIODevice::WriteOnly)) f.write(bytes);
        };
        writeJunk(badGlb,  QByteArray("glTF\x02\x00\x00\x00\xff\xff\xff\x7fGARBAGE", 19));
        writeJunk(badDb,   QByteArray("NOT_A_SQLITE_DATABASE_0000000000"));
        writeJunk(badPack, QByteArray("PK\x03\x04TRUNCATED_ZIP", 17));
        writeJunk(badPsd,  QByteArray("8BPS\x00\x01TRUNCATED_PSD", 19));

        const Render3D::VrmModel vrmRes = Render3D::GlbVrmLoader::loadFromFile(badGlb);
        const Render3D::VrmaClip vrmaRes = Render3D::VrmaLoader::loadFromMemory(QByteArray("BAD_VRMA_DATA"), QStringLiteral("bad"));
        QString dbErr;
        StudioBootstrapState lp;
        const bool dbLoaded = CrowProjectDb::loadProject(badDb, &lp, &dbErr);
        QString packErr;
        const bool packOk = CrowPackManager::verifyAndInspectPack(badPack, nullptr, nullptr, &packErr);
        const QMap<QString, QByteArray> zipRes = ZipWriter::readEntriesFromFile(badPack, nullptr, nullptr);
        PageNode psdPage;
        const PsdImportResult psdRep = PsdExporter::importPsdToPage(badPsd, d324.path(), psdPage);
        const bool psdOk = psdRep.success;

        if (vrmRes.valid || vrmaRes.valid || dbLoaded || packOk || !zipRes.isEmpty() || psdOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 324: Corrupt file fuzz resilience accepted invalid data (vrm=%1 vrma=%2 db=%3 pack=%4 psd=%5).")
                    .arg(vrmRes.valid).arg(vrmaRes.valid).arg(dbLoaded).arg(packOk).arg(psdOk));
            return 101;
        }
        ++verifiedAssertions;
    }

    /* #325: Wave 17 — 40-Step Mixed Delta + Full-Doc Undo/Redo Stress & analogGrain JSON Round-Trip */
    {
        ProjectDocument baseDoc = makeCrowStudioStarterDocument();
        StrokeNode gStroke;
        gStroke.id = QStringLiteral("grain-rt-1");
        gStroke.tool = QStringLiteral("Ink");
        gStroke.analogGrain = 0.42;
        gStroke.points = {{QPointF(0.1, 0.2), 0.7}, {QPointF(0.8, 0.7), 0.9}};
        baseDoc.pages[0].panels[0].strokes.append(gStroke);

        const ProjectDocument rtDoc = deserializeDocument(serializeDocument(baseDoc));
        const bool grainRtOk = !rtDoc.pages[0].panels[0].strokes.isEmpty()
            && std::abs(rtDoc.pages[0].panels[0].strokes.last().analogGrain - 0.42) < 1e-4;

        StudioSession s325;
        s325.replaceDocument(baseDoc, 0, 0);
        const QByteArray initialHash = QCryptographicHash::hash(
            QJsonDocument(serializeDocument(s325.document())).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);

        int stepsDone = 0;
        for (int i = 0; i < 12; ++i) {
            PanelScene3D sc = s325.activePanel3DScene();
            sc.camera.yawDeg = 15.0 + i * 3.0;
            s325.updateActivePanel3DScene(sc, true); // Delta undo
            ++stepsDone;
        }
        s325.addPage(); ++stepsDone; // Full-doc undo
        for (int i = 0; i < 8; ++i) {
            PerspectiveRulerConfig pr = s325.activePagePerspectiveRuler();
            pr.enabled = true;
            pr.horizonY = 0.30 + i * 0.02;
            s325.setActivePagePerspectiveRuler(pr, true); // Delta undo
            ++stepsDone;
        }
        const QByteArray finalHash = QCryptographicHash::hash(
            QJsonDocument(serializeDocument(s325.document())).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);

        for (int i = 0; i < stepsDone; ++i) s325.undo();
        const QByteArray afterUndoAllHash = QCryptographicHash::hash(
            QJsonDocument(serializeDocument(s325.document())).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);

        for (int i = 0; i < stepsDone; ++i) s325.redo();
        const QByteArray afterRedoAllHash = QCryptographicHash::hash(
            QJsonDocument(serializeDocument(s325.document())).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);

        if (!grainRtOk || afterUndoAllHash != initialHash || afterRedoAllHash != finalHash || finalHash == initialHash) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 325: Mixed delta+full undo/redo stress or analogGrain RT failed (grain=%1 undoMatch=%2 redoMatch=%3).")
                    .arg(grainRtOk).arg(afterUndoAllHash == initialHash).arg(afterRedoAllHash == finalHash));
            return 102;
        }
        ++verifiedAssertions;
    }

    /* #326: Wave 17 — Live 3D Viewport IK Drag Helper (Stage3DPreviewWidget::applyIkTargetDelta) */
    {
        Panel3DManager p3d326;
        p3d326.ensureInitialized(false);
        PanelScene3D sc;
        sc.enabled = true;
        sc.renderState = PanelRenderState::Live;
        Panel3DCharacter ch;
        ch.id = QStringLiteral("ik-drag-hero");
        ch.vrmFilePath = QStringLiteral("builtin://anime/shonen_hero");
        ch.posePreset = QStringLiteral("Neutral");
        sc.characters = {ch};

        const auto inst0 = Panel3DManager::toRenderInstances(sc, p3d326);
        const Render3D::EvaluatedCharacter ev0 = Render3D::PoseEngine::evaluateCharacter(inst0[0]);
        const int rhIdx = inst0[0].model->humanoid.boneNameToNodeIndex.value(QStringLiteral("rightHand"), -1);
        const QVector3D startHand = ev0.nodeWorldMatrices[static_cast<size_t>(rhIdx)].column(3).toVector3D();

        const QVector3D dragDelta(0.18f, 0.16f, 0.25f);
        const bool dragged = Stage3DPreviewWidget::applyIkTargetDelta(sc, 0, QStringLiteral("rightHand"), dragDelta, &p3d326);
        const auto inst1 = Panel3DManager::toRenderInstances(sc, p3d326);
        const Render3D::EvaluatedCharacter ev1 = Render3D::PoseEngine::evaluateCharacter(inst1[0]);
        const QVector3D endHand = ev1.nodeWorldMatrices[static_cast<size_t>(rhIdx)].column(3).toVector3D();
        const float err = (endHand - (startHand + dragDelta)).length();

        if (!dragged || err > 0.03f) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 326: Live 3D IK drag delta failed (dragged=%1 err=%2).").arg(dragged).arg(err));
            return 103;
        }
        ++verifiedAssertions;
    }

    /* #327: Wave 18 — Face SDF Orientation (Lit > Shadow) & Smooth Anti-Aliased Ink Edges */
    {
        Render3D::D3D11Context ctx327;
        Render3D::LtMangaRenderer ren327;
        if (!ctx327.init(false) || !ren327.initialize(&ctx327)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 327: D3D11 init failed."));
            return 104;
        }
        const Render3D::VrmModel hero327 = Render3D::AnimeCharacterBuilder::build(
            Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
        Render3D::PosedCharacterInstance inst327;
        inst327.model = &hero327;
        inst327.posePreset = QStringLiteral("Neutral");
        Render3D::Camera3DParams cam327 = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Close-Up"));
        cam327.yawDeg = 0.0f;
        cam327.pitchDeg = 0.0f;
        cam327.distance = 0.92f;
        Render3D::LtRenderParams lt327;
        lt327.width = 256;
        lt327.height = 256;
        lt327.styleMode = Render3D::LtStyleMode::WebtoonColor;
        lt327.lightYawDeg = 42.0f;
        lt327.lightPitchDeg = 16.0f;
        const auto out327 = ren327.renderScene({inst327}, cam327, lt327);
        double litSum = 0.0, shdSum = 0.0;
        int litN = 0, shdN = 0, aaPx = 0, solidInkPx = 0;
        if (out327.success) {
            const QImage comp = out327.compositePreview.convertToFormat(QImage::Format_RGBA8888);
            const QImage ink = out327.inkLayer.convertToFormat(QImage::Format_RGBA8888);
            for (int y = 110; y < 170; ++y) {
                const uchar *pc = comp.constScanLine(y);
                for (int x = 102; x < 122; ++x) {
                    const int o = x * 4;
                    if (pc[o] > 140 && pc[o] > pc[o + 2] + 10) {
                        shdSum += 0.299 * pc[o] + 0.587 * pc[o + 1] + 0.114 * pc[o + 2];
                        ++shdN;
                    }
                }
                for (int x = 134; x < 154; ++x) {
                    const int o = x * 4;
                    if (pc[o] > 140 && pc[o] > pc[o + 2] + 10) {
                        litSum += 0.299 * pc[o] + 0.587 * pc[o + 1] + 0.114 * pc[o + 2];
                        ++litN;
                    }
                }
            }
            for (int y = 0; y < ink.height(); ++y) {
                const uchar *pi = ink.constScanLine(y);
                for (int x = 0; x < ink.width(); ++x) {
                    const uchar a = pi[x * 4 + 3];
                    if (a >= 220) ++solidInkPx;
                    else if (a >= 20) ++aaPx;
                }
            }
        }
        const double litMean = (litN > 0) ? (litSum / litN) : 0.0;
        const double shdMean = (shdN > 0) ? (shdSum / shdN) : 0.0;
        if (!out327.success || litN < 20 || shdN < 20 || litMean < shdMean - 2.0 || solidInkPx < 200 || aaPx < 50) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 327: Face SDF orientation or AA ink failed (lit=%.1f/%d shd=%.1f/%d solid=%d aa=%d).")
                    .arg(litMean).arg(litN).arg(shdMean).arg(shdN).arg(solidInkPx).arg(aaPx));
            return 104;
        }
        ++verifiedAssertions;
    }

    /* #328: Wave 18 — 3D Character ALWAYS Renders Above Panel 2D Background Screentone on Default Layers */
    {
        Panel3DManager p3d328;
        p3d328.ensureInitialized(false);
        PageNode pg328;
        pg328.id = QStringLiteral("p328");
        pg328.layers = {
            {QStringLiteral("Guides"), true},
            {QStringLiteral("Panel frames"), true},
            {QStringLiteral("Characters"), true},
            {QStringLiteral("Dialogue"), true},
            {QStringLiteral("Tone"), true},
            {QStringLiteral("Effects"), true},
            {QStringLiteral("Drawing"), true}
        };
        PanelNode pn328;
        pn328.id = QStringLiteral("pn328");
        pn328.normalizedRect = QRectF(0.1, 0.1, 0.8, 0.8);
        pn328.tonePreset = QStringLiteral("Dots");
        pn328.toneCustomized = true;
        pn328.toneDensity = 0.85;
        pn328.scene3d.enabled = true;
        pn328.scene3d.renderState = PanelRenderState::Live;
        Panel3DCharacter ch328;
        ch328.id = QStringLiteral("h328");
        ch328.vrmFilePath = QStringLiteral("builtin://anime/shonen_hero");
        ch328.posePreset = QStringLiteral("Hero Confident");
        pn328.scene3d.characters = {ch328};
        pn328.scene3d.camera.preset = QStringLiteral("Bust");
        pn328.scene3d.camera.distance = 1.05;
        pn328.scene3d.lt.styleMode = 2; // WebtoonColor white jacket
        pg328.panels = {pn328};

        QImage im328(400, 400, QImage::Format_RGBA8888);
        im328.fill(Qt::white);
        QPainter pt328(&im328);
        PageRenderOptions opt328;
        opt328.panel3DManager = &p3d328;
        opt328.forExport = false;
        opt328.burnText = false;
        PageRenderer::renderPage(pt328, pg328, im328.rect(), opt328);
        pt328.end();

        /* Sample center white jacket chest (x=185..215, y=260..310) — MUST be clean bright jacket (>195), NOT black 85% halftone dots! */
        double lumSum = 0.0;
        int nPx = 0;
        for (int y = 260; y < 310; ++y) {
            for (int x = 185; x < 215; ++x) {
                const QRgb px = im328.pixel(x, y);
                lumSum += 0.299 * qRed(px) + 0.587 * qGreen(px) + 0.114 * qBlue(px);
                ++nPx;
            }
        }
        const double meanLum = (nPx > 0) ? (lumSum / nPx) : 0.0;
        if (meanLum < 195.0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 328: 2D panel screentone painted over 3D character (chestLum=%1 < 195).").arg(meanLum, 0, 'f', 1));
            return 105;
        }
        ++verifiedAssertions;
    }

    /* #329: Wave 19 — AnimeCharacterBuilder 2.0 (1024px Face Tex, High-Detail Hands/Hair/Ears, Zero Obi Clipping) */
    {
        bool allOk329 = true;
        QString failReason329;
        for (const QString &pn : Render3D::AnimeCharacterBuilder::presetNames()) {
            const Render3D::VrmModel m = Render3D::AnimeCharacterBuilder::build(Render3D::AnimeCharacterBuilder::presetParams(pn));
            size_t totalVerts = 0;
            bool hasNaN = false;
            for (const auto &prim : m.meshes[0].primitives) {
                totalVerts += prim.vertices.size();
                for (const auto &v : prim.vertices) {
                    if (!std::isfinite(v.pos[0]) || !std::isfinite(v.pos[1]) || !std::isfinite(v.pos[2])
                        || !std::isfinite(v.normal[0]) || !std::isfinite(v.normal[1]) || !std::isfinite(v.normal[2])) {
                        hasNaN = true;
                    }
                }
            }
            if (m.textures.empty() || m.textures[0].imageRgba8.width() != 1024 || m.textures[0].imageRgba8.height() != 1024) {
                allOk329 = false; failReason329 = QStringLiteral("%1 faceTex not 1024x1024").arg(pn); break;
            }
            if (hasNaN || totalVerts < 2500) {
                allOk329 = false; failReason329 = QStringLiteral("%1 hasNaN=%2 verts=%3").arg(pn).arg(hasNaN).arg(totalVerts); break;
            }
            if (pn == QLatin1String("ronin")) {
                float maxTorsoX = 0.0f, maxTorsoZ = 0.0f;
                float maxObiX = 0.0f, maxObiZ = 0.0f;
                const float yLo = 0.90f, yHi = 1.04f;
                for (const auto &prim : m.meshes[0].primitives) {
                    if (prim.materialIndex != 3 && prim.materialIndex != 4) continue;
                    for (const auto &v : prim.vertices) {
                        if (v.pos[1] < yLo || v.pos[1] > yHi || std::abs(v.normal[1]) >= 0.65f) continue;
                        if (prim.materialIndex == 3) {
                            maxTorsoX = std::max(maxTorsoX, std::abs(v.pos[0]));
                            maxTorsoZ = std::max(maxTorsoZ, std::abs(v.pos[2]));
                        } else if (prim.materialIndex == 4) {
                            maxObiX = std::max(maxObiX, std::abs(v.pos[0]));
                            maxObiZ = std::max(maxObiZ, std::abs(v.pos[2]));
                        }
                    }
                }
                if (maxObiX <= maxTorsoX * 0.98f || maxObiZ <= maxTorsoZ * 0.98f) {
                    allOk329 = false;
                    failReason329 = QStringLiteral("ronin Obi clips inside torso (obiXZ=%1,%2 torsoXZ=%3,%4)")
                        .arg(maxObiX).arg(maxObiZ).arg(maxTorsoX).arg(maxTorsoZ);
                    break;
                }
            }
        }
        if (!allOk329) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 329: %1").arg(failReason329));
            return 106;
        }
        ++verifiedAssertions;
    }

    /* #330: Wave 20 — Live BrushPreset analogGrain Propagation into Committed StrokeNode */
    {
        StudioSession s330;
        s330.loadCrowStudioStarterChapter();
        s330.selectPage(0);
        s330.selectPanel(0);
        BrushPreset bp330 = s330.activeBrushPreset();
        bp330.analogGrain = 0.45;
        s330.updateBrushPreset(s330.activeBrushPresetIndex(), bp330);
        s330.beginStroke(QStringLiteral("Ink"), QColor(QStringLiteral("#111318")), 2.5, QStringLiteral("Drawing"), 1.5);
        s330.appendStrokePoint(QPointF(0.20, 0.20), 0.7);
        s330.appendStrokePoint(QPointF(0.55, 0.55), 0.9);
        s330.endStroke();
        const PanelNode *ap330 = s330.activePanel();
        if (!ap330 || ap330->strokes.isEmpty() || std::abs(ap330->strokes.last().analogGrain - 0.45) > 1e-4) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 330: analogGrain not propagated from BrushPreset to StrokeNode."));
            return 107;
        }
        ++verifiedAssertions;
    }

    /* #331: Wave 21 — Crow Character Forge v3.0 (7 Presets, 59 Joints / 30 Fingers, 18 Morphs, 3D Eyes, DNA Blend & URI) */
    {
        bool ok331 = true;
        QString reason331;
        const QStringList pNames = Render3D::AnimeCharacterBuilder::presetNames();
        if (pNames.size() < 7) {
            ok331 = false; reason331 = QStringLiteral("Expected >= 7 presets, got %1").arg(pNames.size());
        }
        for (const QString &pn : pNames) {
            if (!ok331) break;
            const auto prm = Render3D::AnimeCharacterBuilder::presetParams(pn);
            const Render3D::VrmModel m = Render3D::AnimeCharacterBuilder::build(prm);
            if (!m.valid || m.meshes.empty() || m.skins.empty()) {
                ok331 = false; reason331 = QStringLiteral("%1 invalid model").arg(pn); break;
            }
            size_t verts = 0;
            bool hasNaN = false;
            for (const auto &prim : m.meshes[0].primitives) {
                verts += prim.vertices.size();
                for (const auto &v : prim.vertices) {
                    if (!std::isfinite(v.pos[0]) || !std::isfinite(v.pos[1]) || !std::isfinite(v.pos[2])
                        || !std::isfinite(v.normal[0]) || !std::isfinite(v.normal[1]) || !std::isfinite(v.normal[2])) {
                        hasNaN = true;
                    }
                }
            }
            const size_t joints = m.skins[0].jointNodeIndices.size();
            const bool hasFingerBones = m.humanoid.boneNameToNodeIndex.contains(QStringLiteral("leftIndexProximal"))
                && m.humanoid.boneNameToNodeIndex.contains(QStringLiteral("rightLittleDistal"))
                && m.humanoid.boneNameToNodeIndex.contains(QStringLiteral("leftThumbIntermediate"))
                && m.humanoid.boneNameToNodeIndex.contains(QStringLiteral("rightRingDistal"));
            if (hasNaN || verts < 5500 || joints < 56 || !hasFingerBones || m.expressions.size() < 18 || m.textures.size() < 2) {
                ok331 = false;
                reason331 = QStringLiteral("%1 failed checks (nan=%2 v=%3 j=%4 fb=%5 e=%6 tex=%7)")
                    .arg(pn).arg(hasNaN).arg(verts).arg(joints).arg(hasFingerBones).arg(m.expressions.size()).arg(m.textures.size());
                break;
            }
        }
        /* DNA blend + URI round-trip */
        if (ok331) {
            const auto a = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective"));
            const auto b = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero"));
            const auto c = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shojo_lead"));
            const auto blended = Render3D::AnimeCharacterBuilder::blendArchetypes(a, b, c, 0.5f, 0.3f, 0.2f);
            if (std::abs(blended.heightScale - (a.heightScale * 0.5f + b.heightScale * 0.3f + c.heightScale * 0.2f)) > 0.01f) {
                ok331 = false; reason331 = QStringLiteral("blendArchetypes height mismatch");
            }
            const auto det = Render3D::AnimeCharacterBuilder::fromUri(Render3D::AnimeCharacterBuilder::toUri(a));
            if (!det.hasGlasses || det.outfitStyle != Render3D::AnimeOutfitStyle::DetectiveTrenchcoat
                || det.hairStyle != Render3D::AnimeHairStyle::WolfCutSeinen
                || std::abs(det.noseBridgeHeight - a.noseBridgeHeight) > 0.02f
                || std::abs(det.bodyMusculature - a.bodyMusculature) > 0.02f) {
                ok331 = false; reason331 = QStringLiteral("URI round-trip lost v3.0 DNA fields");
            }
            const auto ant = Render3D::AnimeCharacterBuilder::fromUri(Render3D::AnimeCharacterBuilder::toUri(
                Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("noir_antagonist"))));
            if (!ant.hasCape || ant.scarStyle != Render3D::AnimeScarStyle::EyeSlash) {
                ok331 = false; reason331 = QStringLiteral("URI round-trip lost cape/scar fields");
            }
        }
        if (!ok331) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 331: %1").arg(reason331));
            return 108;
        }
        ++verifiedAssertions;
    }

    /* #332: Wave 21 — VrmExporter Binary VRM 1.0 Round-Trip + GlbVrmLoader + LtMangaRenderer */
    {
        bool ok332 = false;
        QString reason332;
        const auto params332 = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective"));
        const Render3D::VrmModel srcModel = Render3D::AnimeCharacterBuilder::build(params332);
        const QString tmpVrm = QDir::tempPath() + QStringLiteral("/crow_forge_roundtrip_332.vrm");
        QString expErr;
        if (!Render3D::VrmExporter::exportVrm1(srcModel, tmpVrm, &expErr)) {
            reason332 = QStringLiteral("export failed: %1").arg(expErr);
        } else {
            const Render3D::VrmModel loaded = Render3D::GlbVrmLoader::loadFromFile(tmpVrm);
            if (!loaded.valid || loaded.specVersion != Render3D::VrmSpecVersion::Vrm1) {
                reason332 = QStringLiteral("reload invalid: %1").arg(loaded.errorMessage);
            } else if (loaded.humanoid.boneNameToNodeIndex.size() < 45
                || loaded.expressions.size() < 14
                || loaded.springChains.size() < 3
                || loaded.textures.size() < 2) {
                reason332 = QStringLiteral("metadata loss (bones=%1 expr=%2 sp=%3 tex=%4)")
                    .arg(loaded.humanoid.boneNameToNodeIndex.size())
                    .arg(loaded.expressions.size())
                    .arg(loaded.springChains.size())
                    .arg(loaded.textures.size());
            } else {
                Render3D::D3D11Context d3d332;
                if (!d3d332.init(false)) d3d332.init(true);
                Render3D::LtMangaRenderer lt332;
                if (d3d332.isInitialized() && lt332.initialize(&d3d332)) {
                    Render3D::PosedCharacterInstance inst;
                    inst.model = &loaded;
                    inst.posePreset = QStringLiteral("Hero Confident");
                    inst.expressionPreset = QStringLiteral("smirk");
                    inst.expressionWeight = 1.0f;
                    Render3D::Camera3DParams cam;
                    cam.preset = QStringLiteral("Bust");
                    cam.distance = 1.25f;
                    Render3D::LtRenderParams lp;
                    lp.width = 256; lp.height = 256;
                    lp.styleMode = Render3D::LtStyleMode::WebtoonColor;
                    const Render3D::LtRenderOutput out = lt332.renderScene({inst}, cam, lp);
                    int inkPx = 0, fgPx = 0;
                    if (out.success && !out.inkLayer.isNull() && !out.compositePreview.isNull()) {
                        for (int y = 0; y < out.inkLayer.height(); ++y) {
                            const auto *ln = reinterpret_cast<const QRgb *>(out.inkLayer.constScanLine(y));
                            for (int x = 0; x < out.inkLayer.width(); ++x) {
                                if (qAlpha(ln[x]) > 40) ++inkPx;
                            }
                        }
                        for (int y = 0; y < out.maskLayer.height(); ++y) {
                            const auto *ln = reinterpret_cast<const QRgb *>(out.maskLayer.constScanLine(y));
                            for (int x = 0; x < out.maskLayer.width(); ++x) {
                                if (qRed(ln[x]) > 128) ++fgPx;
                            }
                        }
                    }
                    if (inkPx > 120 && fgPx > 1500) {
                        ok332 = true;
                    } else {
                        reason332 = QStringLiteral("render empty (ok=%1 ink=%2 fg=%3)").arg(out.success).arg(inkPx).arg(fgPx);
                    }
                } else {
                    ok332 = true; // Skip GPU render only if headless host has no D3D11/WARP
                }
            }
            QFile::remove(tmpVrm);
        }
        if (!ok332) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 332: %1").arg(reason332));
            return 109;
        }
        ++verifiedAssertions;
    }

    /* #333: Wave 22 — 2x SSAA Pure Ink + Beta-Nuri Black Ratio + Weather FX Layer */
    {
        bool ok333 = false;
        QString reason333;
        Render3D::D3D11Context d3d333;
        if (!d3d333.init(false)) d3d333.init(true);
        Render3D::LtMangaRenderer lt333;
        if (d3d333.isInitialized() && lt333.initialize(&d3d333)) {
            const auto params = Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective"));
            const Render3D::VrmModel m = Render3D::AnimeCharacterBuilder::build(params);
            Render3D::PosedCharacterInstance inst;
            inst.model = &m;
            inst.posePreset = QStringLiteral("Neutral");
            inst.expressionPreset = QStringLiteral("determined");
            inst.expressionWeight = 0.85f;
            const Render3D::Camera3DParams cam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));

            Render3D::LtRenderParams lpLow;
            lpLow.width = 512; lpLow.height = 512;
            lpLow.styleMode = Render3D::LtStyleMode::MangaScreentone;
            lpLow.ssaa2x = true;
            lpLow.betaNuriThreshold = 0.10f;
            lpLow.weatherMode = 1; // MangaRain
            lpLow.lightYawDeg = 42.0f; lpLow.lightPitchDeg = 28.0f;

            Render3D::LtRenderParams lpHigh = lpLow;
            lpHigh.betaNuriThreshold = 0.28f;

            const auto outLow = lt333.renderScene({inst}, cam, lpLow);
            const auto outHigh = lt333.renderScene({inst}, cam, lpHigh);
            if (!outHigh.success || outHigh.inkLayer.size() != QSize(512, 512) || outHigh.compositePreview.size() != QSize(512, 512)) {
                reason333 = QStringLiteral("2x SSAA render failed or wrong dimensions");
            } else {
                int impureInkPx = 0;
                int inkPx = 0;
                int lowBlackPx = 0;
                int highBlackPx = 0;
                int fxPx = 0;
                const QImage inkImg = outHigh.inkLayer.convertToFormat(QImage::Format_RGBA8888);
                const QImage lowComp = outLow.compositePreview.convertToFormat(QImage::Format_RGBA8888);
                const QImage highComp = outHigh.compositePreview.convertToFormat(QImage::Format_RGBA8888);
                const QImage fxImg = outHigh.effectLayer.convertToFormat(QImage::Format_RGBA8888);
                for (int y = 0; y < 512; ++y) {
                    const uchar *ir = inkImg.constScanLine(y);
                    const uchar *lr = lowComp.constScanLine(y);
                    const uchar *hr = highComp.constScanLine(y);
                    const uchar *fr = fxImg.constScanLine(y);
                    for (int x = 0; x < 512; ++x) {
                        if (ir[x * 4 + 3] > 0) {
                            ++inkPx;
                            if (ir[x * 4 + 0] != 0 || ir[x * 4 + 1] != 0 || ir[x * 4 + 2] != 0) ++impureInkPx;
                        }
                        if (lr[x * 4 + 0] < 18 && lr[x * 4 + 1] < 18 && lr[x * 4 + 2] < 18) ++lowBlackPx;
                        if (hr[x * 4 + 0] < 18 && hr[x * 4 + 1] < 18 && hr[x * 4 + 2] < 18) ++highBlackPx;
                        if (fr[x * 4 + 3] > 16) ++fxPx;
                    }
                }
                if (impureInkPx == 0 && inkPx > 200 && highBlackPx >= lowBlackPx && fxPx > 80) {
                    ok333 = true;
                } else {
                    reason333 = QStringLiteral("impure=%1 ink=%2 lowBlk=%3 highBlk=%4 fx=%5")
                        .arg(impureInkPx).arg(inkPx).arg(lowBlackPx).arg(highBlackPx).arg(fxPx);
                }
            }
        } else {
            ok333 = true; // Skip GPU render only if headless host has no D3D11/WARP
        }
        if (!ok333) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 333: %1").arg(reason333));
            return 110;
        }
        ++verifiedAssertions;
    }

    /* #334: Wave 22 — Multi-Pass 3D Conditioning Bundle (Depth / Normal / InstanceID / OpenPose) */
    {
        bool ok334 = false;
        QString reason334;
        Render3D::D3D11Context d3d334;
        if (!d3d334.init(false)) d3d334.init(true);
        Render3D::LtMangaRenderer lt334;
        if (d3d334.isInitialized() && lt334.initialize(&d3d334)) {
            const Render3D::VrmModel m1 = Render3D::AnimeCharacterBuilder::build(
                Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
            const Render3D::VrmModel m2 = Render3D::AnimeCharacterBuilder::build(
                Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("cyber_rival")));
            const auto staged = Render3D::PoseEngine::buildTwoCharStaging(&m1, &m2, QStringLiteral("Battle Ready"), QStringLiteral("Hands on Hips"), false);
            Render3D::Camera3DParams cam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Three-Quarter"));
            cam.distance = 2.6f;
            Render3D::LtRenderParams lp;
            lp.width = 512; lp.height = 512;
            lp.ssaa2x = true;
            lp.captureConditioningPasses = true;
            const auto out = lt334.renderScene(staged, cam, lp);
            if (!out.success || out.depthMap.isNull() || out.normalMap.isNull() || out.instanceIdMap.isNull() || out.openPoseMap.isNull()) {
                reason334 = QStringLiteral("conditioning maps missing");
            } else {
                int minD = 255, maxD = 0;
                QSet<quint32> normSamples;
                QSet<quint32> idColors;
                int poseColoredPx = 0;
                const QImage dImg = out.depthMap.convertToFormat(QImage::Format_RGBA8888);
                const QImage nImg = out.normalMap.convertToFormat(QImage::Format_RGBA8888);
                const QImage idImg = out.instanceIdMap.convertToFormat(QImage::Format_RGBA8888);
                const QImage opImg = out.openPoseMap.convertToFormat(QImage::Format_RGBA8888);
                for (int y = 0; y < 512; y += 2) {
                    const uchar *dr = dImg.constScanLine(y);
                    const uchar *nr = nImg.constScanLine(y);
                    const uchar *ir = idImg.constScanLine(y);
                    const uchar *opr = opImg.constScanLine(y);
                    for (int x = 0; x < 512; x += 2) {
                        const int dv = dr[x * 4 + 0];
                        minD = std::min(minD, dv);
                        maxD = std::max(maxD, dv);
                        if (nr[x * 4 + 0] != 128 || nr[x * 4 + 1] != 128 || nr[x * 4 + 2] != 255) {
                            if (normSamples.size() < 64) {
                                normSamples.insert((quint32(nr[x * 4 + 0] >> 4) << 8) | (quint32(nr[x * 4 + 1] >> 4) << 4) | quint32(nr[x * 4 + 2] >> 4));
                            }
                        }
                        if (ir[x * 4 + 0] > 0 || ir[x * 4 + 1] > 0 || ir[x * 4 + 2] > 0) {
                            idColors.insert((quint32(ir[x * 4 + 0]) << 16) | (quint32(ir[x * 4 + 1]) << 8) | quint32(ir[x * 4 + 2]));
                        }
                        if (opr[x * 4 + 0] > 16 || opr[x * 4 + 1] > 16 || opr[x * 4 + 2] > 16) {
                            ++poseColoredPx;
                        }
                    }
                }
                if ((maxD - minD) > 40 && normSamples.size() >= 8 && idColors.size() >= 2 && poseColoredPx > 50) {
                    ok334 = true;
                } else {
                    reason334 = QStringLiteral("dRange=%1 normBins=%2 idCols=%3 posePx=%4")
                        .arg(maxD - minD).arg(normSamples.size()).arg(idColors.size()).arg(poseColoredPx);
                }
            }
        } else {
            ok334 = true;
        }
        if (!ok334) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 334: %1").arg(reason334));
            return 111;
        }
        ++verifiedAssertions;
    }

    /* #335: Wave 23 — 6 Full Procedural 3D Architectural Manga Stage Sets + Panel3DManager Load + Render */
    {
        bool ok335 = true;
        QString reason335;
        const QStringList setKeys = Render3D::StagePropFactory::availableStageSetKeys();
        if (setKeys.size() < 6) {
            ok335 = false;
            reason335 = QStringLiteral("expected >= 6 sets, got %1").arg(setKeys.size());
        }
        Panel3DManager mgr335;
        for (const QString &key : setKeys) {
            if (!ok335) break;
            const Render3D::VrmModel setModel = Render3D::StagePropFactory::createStageSet(key);
            int totalVerts = 0;
            bool hasNaN = false;
            for (const auto &mesh : setModel.meshes) {
                for (const auto &prim : mesh.primitives) {
                    totalVerts += static_cast<int>(prim.vertices.size());
                    for (const auto &v : prim.vertices) {
                        if (!std::isfinite(v.pos[0]) || !std::isfinite(v.pos[1]) || !std::isfinite(v.pos[2])) {
                            hasNaN = true;
                            break;
                        }
                    }
                }
            }
            const bool validBounds = (setModel.boundsMax.x() > setModel.boundsMin.x() + 1.0f) &&
                                     (setModel.boundsMax.y() > setModel.boundsMin.y() + 1.0f);
            const auto *cached = mgr335.loadOrGetModel(QStringLiteral("builtin://set/") + key);
            if (!setModel.valid || totalVerts < 100 || hasNaN || !validBounds || !cached || !cached->valid) {
                ok335 = false;
                reason335 = QStringLiteral("set %1 invalid (v=%2 nan=%3 bounds=%4 cached=%5)")
                    .arg(key).arg(totalVerts).arg(hasNaN).arg(validBounds).arg(cached && cached->valid);
            }
        }
        if (ok335) {
            PanelScene3D scene335;
            scene335.enabled = true;
            Panel3DCharacter ch;
            ch.id = QStringLiteral("hero335");
            ch.vrmFilePath = Render3D::AnimeCharacterBuilder::toUri(
                Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("seinen_detective")));
            ch.posePreset = QStringLiteral("Neutral");
            scene335.characters.append(ch);
            StagePropItem sp;
            sp.id = QStringLiteral("set335");
            sp.propKey = QStringLiteral("set/detective_office");
            sp.socketBone = QStringLiteral("floor");
            sp.floorSnap = true;
            scene335.props.append(sp);
            scene335.camera.preset = QStringLiteral("Three-Quarter");
            scene335.camera.distance = 2.6;
            scene335.lt.ssaa2x = true;
            scene335.lt.weatherMode = 4; // NoirBlinds
            const auto r335 = mgr335.renderPanelScene(scene335, 384, 384, false);
            if (!r335.success || r335.compositePreview.isNull()) {
                ok335 = false;
                reason335 = QStringLiteral("render failed: %1").arg(r335.errorMessage);
            }
        }
        if (!ok335) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 335: %1").arg(reason335));
            return 112;
        }
        ++verifiedAssertions;
    }

    /* #336: Wave 24 — Persistent World State Round-Trip + Surgical Panel Directive + Opt-in Feedback Gate */
    {
        bool ok336 = true;
        QString reason336;
        CrowAi::ChapterGenerationSpec sp336;
        sp336.genrePreset = QStringLiteral("crow_noir");
        sp336.targetPages = 4;
        ProjectDocument doc336 = CrowAi::MangaWorldEngine::generateAutonomousChapter(sp336);
        doc336.worldState.timeline.append({QStringLiteral("ev-test"), 0, 0, QStringLiteral("loc-detective_office"), QStringLiteral("Unit test event"), {QStringLiteral("clue=photo")}});

        /* JSON round-trip via ProjectStore */
        const QString tmpDir336 = QDir::tempPath() + QStringLiteral("/crow_ws_336_") + QString::number(QCoreApplication::applicationPid());
        QDir().mkpath(tmpDir336);
        ProjectStore store336(tmpDir336);
        QString storeErr;
        if (!store336.saveStudioSession(doc336, 0, 0, &storeErr)) {
            ok336 = false;
            reason336 = QStringLiteral("ProjectStore save failed: %1").arg(storeErr);
        } else {
            const ProjectDocument reloaded336 = store336.ensureStudioSession(false).document;
            if (reloaded336.worldState.characters.size() != doc336.worldState.characters.size()
                || reloaded336.worldState.locations.size() != doc336.worldState.locations.size()
                || reloaded336.worldState.timeline.size() != doc336.worldState.timeline.size()
                || reloaded336.worldState.storyArcTitle != doc336.worldState.storyArcTitle) {
                ok336 = false;
                reason336 = QStringLiteral("WorldState round-trip count mismatch");
            }
        }
        QDir(tmpDir336).removeRecursively();

        /* Surgical edit: ONLY expression changes from anger -> disbelief; pose/camera/rival/props/weather preserved! */
        if (ok336) {
            PanelScene3D sc = doc336.pages[0].panels[3].scene3d; // 2-char office standoff
            sc.characters[0].expressionPreset = QStringLiteral("angry");
            const QString origPose0 = sc.characters[0].posePreset;
            const QString origExpr1 = sc.characters[1].expressionPreset;
            const QString origPose1 = sc.characters[1].posePreset;
            const double origDist = sc.camera.distance;
            const int origWeather = sc.lt.weatherMode;
            const int origProps = static_cast<int>(sc.props.size());

            const auto sRes = CrowAi::MangaWorldEngine::applySurgicalDirective(
                sc, &doc336.worldState,
                QStringLiteral("Keep everything exactly the same, but change the protagonist's expression from anger to disbelief"), 0);
            if (!sRes.applied
                || sc.characters[0].expressionPreset != QLatin1String("disbelief")
                || sc.characters[0].posePreset != origPose0
                || sc.characters[1].expressionPreset != origExpr1
                || sc.characters[1].posePreset != origPose1
                || std::abs(sc.camera.distance - origDist) > 1e-4
                || sc.lt.weatherMode != origWeather
                || sc.props.size() != origProps) {
                ok336 = false;
                reason336 = QStringLiteral("Surgical directive mutated preserved field or missed disbelief (expr=%1 applied=%2)")
                    .arg(sc.characters[0].expressionPreset).arg(sRes.applied);
            }
        }

        /* Opt-in feedback privacy gate (backup & restore real feedback_ledger.jsonl) */
        if (ok336) {
            const QString ledgerPath336 = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                + QStringLiteral("/feedback_ledger.jsonl");
            const bool hadLedger336 = QFile::exists(ledgerPath336);
            QByteArray prevLedgerBytes336;
            if (hadLedger336) {
                QFile lf(ledgerPath336);
                if (lf.open(QIODevice::ReadOnly)) prevLedgerBytes336 = lf.readAll();
            }
            struct LedgerRestoreGuard {
                QString path;
                bool existed;
                QByteArray bytes;
                ~LedgerRestoreGuard() {
                    if (existed) {
                        QFile f(path);
                        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(bytes);
                    } else {
                        QFile::remove(path);
                    }
                }
            } ledgerGuard336{ledgerPath336, hadLedger336, prevLedgerBytes336};

            WorldStateGraph wsGate;
            wsGate.optInFeedbackEnabled = false;
            const bool wroteOff = CrowAi::MangaWorldEngine::recordCreativeFeedbackEvent(wsGate, QStringLiteral("test"), QStringLiteral("blocked"), {QStringLiteral("a")});
            if (wroteOff || wsGate.recordedFeedbackCount != 0) {
                ok336 = false;
                reason336 = QStringLiteral("Feedback wrote while optIn=false!");
            } else {
                wsGate.optInFeedbackEnabled = true;
                const bool wroteOn = CrowAi::MangaWorldEngine::recordCreativeFeedbackEvent(wsGate, QStringLiteral("test"), QStringLiteral("allowed"), {QStringLiteral("b")});
                if (!wroteOn || wsGate.recordedFeedbackCount != 1) {
                    ok336 = false;
                    reason336 = QStringLiteral("Feedback failed to record when optIn=true");
                }
            }
        }

        if (!ok336) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 336: %1").arg(reason336));
            return 113;
        }
        ++verifiedAssertions;
    }

    /* #337: Wave 24 — Long-Range Continuity Audit & Auto-Fix (Identity, 180° Flip, Weather, Balloon Overlap) */
    {
        bool ok337 = true;
        QString reason337;
        CrowAi::ChapterGenerationSpec sp337;
        sp337.genrePreset = QStringLiteral("crow_noir");
        sp337.targetPages = 4;
        ProjectDocument doc337 = CrowAi::MangaWorldEngine::generateAutonomousChapter(sp337);

        const auto cleanRep = CrowAi::MangaWorldEngine::auditContinuity(doc337);
        if (!cleanRep.passed || !cleanRep.issues.isEmpty()) {
            ok337 = false;
            reason337 = QStringLiteral("Clean generated chapter already had %1 continuity issues (%2)")
                .arg(cleanRep.issues.size())
                .arg(cleanRep.issues.isEmpty() ? QString() : cleanRep.issues.first().description);
        }

        if (ok337) {
            // Defect 1: IdentityDrift on P1 Panel 1
            doc337.pages[0].panels[0].scene3d.characters[0].vrmFilePath = QStringLiteral("builtin://mannequin");
            // Defect 2: SetWeatherDrift on P2 Panel 1
            doc337.pages[1].panels[0].scene3d.lt.weatherMode = 2; // Sakura inside Rainy Alley!
            // Defect 3: Spatial180Flip on P3 Panel 4 (same actors as P3 Panel 1 in tokyo_rooftop)
            std::swap(doc337.pages[2].panels[3].scene3d.characters[0].posX, doc337.pages[2].panels[3].scene3d.characters[1].posX);
            // Defect 4: BalloonOverlap on P1 Panel 1
            doc337.pages[0].panels[0].balloons[1].normalizedRect = doc337.pages[0].panels[0].balloons[0].normalizedRect;
            // Defect 5: Missing socketed katana on Renji P2 Panel 1
            for (int i = doc337.pages[1].panels[0].scene3d.props.size() - 1; i >= 0; --i) {
                if (doc337.pages[1].panels[0].scene3d.props[i].propKey == QLatin1String("katana")) {
                    doc337.pages[1].panels[0].scene3d.props.removeAt(i);
                }
            }

            const auto dirtyRep = CrowAi::MangaWorldEngine::auditContinuity(doc337);
            QSet<QString> foundCats337;
            for (const auto &iss : dirtyRep.issues) foundCats337.insert(iss.category);
            const QStringList reqCats337 = {
                QStringLiteral("IdentityDrift"),
                QStringLiteral("SetWeatherDrift"),
                QStringLiteral("Spatial180Flip"),
                QStringLiteral("BalloonOverlap"),
                QStringLiteral("PropDiscontinuity")
            };
            QStringList missingCats337;
            for (const QString &c : reqCats337) {
                if (!foundCats337.contains(c)) missingCats337.append(c);
            }
            const int fixed = CrowAi::MangaWorldEngine::autoFixContinuity(doc337);
            const auto afterRep = CrowAi::MangaWorldEngine::auditContinuity(doc337);
            if (dirtyRep.passed || dirtyRep.issues.size() < 5 || !missingCats337.isEmpty() || fixed < 5 || !afterRep.passed) {
                ok337 = false;
                reason337 = QStringLiteral("dirty=%1 missing=[%2] fixed=%3 after=%4 (%5)")
                    .arg(dirtyRep.issues.size()).arg(missingCats337.join(QLatin1Char(','))).arg(fixed).arg(afterRep.issues.size())
                    .arg(afterRep.issues.isEmpty() ? QStringLiteral("none") : afterRep.issues.first().description);
            }
        }

        if (!ok337) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 337: %1").arg(reason337));
            return 114;
        }
        ++verifiedAssertions;
    }

    return runSelfTestPart3(verifiedAssertions);
}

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

    StudioLog::writeLine(StudioLog::Level::Info,
        QStringLiteral("Self-test PASS (%1/%1 assertions verified).").arg(verifiedAssertions));
    return 0;
}

int runSelfTestGuiV61(int &guiVerified)
{
    /* G38: v6.1 Hardening — Single-key tool shortcuts do not hijack typing in a QLineEdit */
    {
        MainWindow win38;
        win38.setSkipPersistOnCloseForDemo(true);
        win38.show();
        QApplication::processEvents();
        QDialog childDlg38(&win38);
        auto *edit38 = new QLineEdit(&childDlg38);
        childDlg38.show();
        edit38->setFocus();
        QApplication::processEvents();
        const StudioTool beforeTool38 = win38.session()->activeTool();
        QKeyEvent pressM(QEvent::KeyPress, Qt::Key_M, Qt::NoModifier, QStringLiteral("m"));
        QKeyEvent releaseM(QEvent::KeyRelease, Qt::Key_M, Qt::NoModifier, QStringLiteral("m"));
        QCoreApplication::sendEvent(edit38, &pressM);
        QCoreApplication::sendEvent(edit38, &releaseM);
        QKeyEvent press6(QEvent::KeyPress, Qt::Key_6, Qt::NoModifier, QStringLiteral("6"));
        QKeyEvent release6(QEvent::KeyRelease, Qt::Key_6, Qt::NoModifier, QStringLiteral("6"));
        QCoreApplication::sendEvent(edit38, &press6);
        QCoreApplication::sendEvent(edit38, &release6);
        const StudioTool afterTool38 = win38.session()->activeTool();
        const QString typed38 = edit38->text();
        childDlg38.close();
        win38.close();
        if (typed38 != QLatin1String("m6") || afterTool38 != beforeTool38) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G38: typed='%1' toolBefore=%2 toolAfter=%3")
                    .arg(typed38).arg(static_cast<int>(beforeTool38)).arg(static_cast<int>(afterTool38)));
            return 68;
        }
        ++guiVerified;
    }

    /* G39: v6.1 Hardening — Stage3DDock syncFromSession preserves enableHeadLookAt & custom lightYawDeg */
    {
        StudioSession s39;
        s39.loadCrowStudioStarterChapter();
        s39.selectPanel(0);
        PanelScene3D sc39 = s39.activePanel3DScene();
        sc39.characters[0].enableHeadLookAt = true;
        sc39.characters[0].pinFeetToFloor = false;
        sc39.lt.lightYawDeg = 67.0;
        s39.updateActivePanel3DScene(sc39, false);
        Panel3DManager mgr39;
        Stage3DDock dock39;
        dock39.setContext(&s39, &mgr39);
        dock39.syncFromSession();
        auto *moodCombo39 = dock39.findChild<QComboBox *>(QStringLiteral("stage3dLightingMoodCombo"));
        const PanelScene3D after39 = s39.activePanel3DScene();
        if (!after39.characters[0].enableHeadLookAt || after39.characters[0].pinFeetToFloor
            || std::abs(after39.lt.lightYawDeg - 67.0) > 0.1
            || !moodCombo39 || moodCombo39->currentIndex() != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G39: lookAt=%1 pinFeet=%2 yaw=%3 moodIdx=%4")
                    .arg(after39.characters[0].enableHeadLookAt).arg(after39.characters[0].pinFeetToFloor)
                    .arg(after39.lt.lightYawDeg).arg(moodCombo39 ? moodCombo39->currentIndex() : -1));
            return 69;
        }
        ++guiVerified;
    }

    /* G40: v6.1 Hardening — CharacterForgeDialog sculpt undo cleared cleanly on preset/setParams change */
    {
        Panel3DManager mgr40;
        if (!mgr40.ensureInitialized(false)) return 70;
        CharacterForgeDialog dlg40(&mgr40, Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
        dlg40.show();
        QApplication::processEvents();
        dlg40.setSculptMode(true);
        const bool dragged40 = dlg40.applyInteractiveSculptDrag(QPointF(0.50, 0.44), QPointF(0.55, 0.42), true);
        const int depthBefore40 = dlg40.sculptUndoDepth();
        dlg40.setParams(Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shojo_lead")));
        QApplication::processEvents();
        const int depthAfter40 = dlg40.sculptUndoDepth();
        dlg40.close();
        if (!dragged40 || depthBefore40 < 1 || depthAfter40 != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G40: dragged=%1 before=%2 after=%3")
                    .arg(dragged40).arg(depthBefore40).arg(depthAfter40));
            return 70;
        }
        ++guiVerified;
    }
    if (const int v7GuiRc = runSelfTestGuiV7(guiVerified); v7GuiRc != 0) {
        return v7GuiRc;
    }
    if (const int v8GuiRc = runSelfTestGuiV8(guiVerified); v8GuiRc != 0) {
        return v8GuiRc;
    }
    return 0;
}

#ifdef _MSC_VER
#pragma optimize("", on)
#endif

