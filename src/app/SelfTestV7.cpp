#include "SelfTestV7.h"

#include "DocumentModel.h"
#include "LocalAiDock.h"
#include "MainWindow.h"
#include "ModelManagerDialog.h"
#include "PageCanvas.h"
#include "Panel3DManager.h"
#include "ProjectStore.h"
#include "Stage3DDock.h"
#include "StudioSession.h"
#include "core/log/StudioLog.h"
#include "../ai/AssistGateways.h"
#include "../ai/KalidoPoseSolver.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../ai/MangaOcrEngine.h"
#include "../ai/MangaPageImporter.h"
#include "../ai/OnnxAiEngine.h"
#include "../ai/PoseSidecar.h"
#include "../render3d/AnimeCharacterBuilder.h"
#include "../render3d/GlbVrmLoader.h"
#include "../render3d/StagePropFactory.h"
#include "../render3d/VrmExporter.h"
#include "../render3d/WicImageCodec.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{

/* Write a minimal, spec-valid glTF 2.0 static GLB cube with no VRM extensions or skinning. */
QByteArray makeStaticBoxGlbBytes(float halfExtent = 0.5f)
{
    const float h = halfExtent;
    const float positions[24][3] = {
        {-h, -h,  h}, { h, -h,  h}, { h,  h,  h}, {-h,  h,  h},
        { h, -h, -h}, {-h, -h, -h}, {-h,  h, -h}, { h,  h, -h},
        {-h,  h,  h}, { h,  h,  h}, { h,  h, -h}, {-h,  h, -h},
        {-h, -h, -h}, { h, -h, -h}, { h, -h,  h}, {-h, -h,  h},
        { h, -h,  h}, { h, -h, -h}, { h,  h, -h}, { h,  h,  h},
        {-h, -h, -h}, {-h, -h,  h}, {-h,  h,  h}, {-h,  h, -h}
    };
    const uint16_t indices[36] = {
        0,1,2, 0,2,3,
        4,5,6, 4,6,7,
        8,9,10, 8,10,11,
        12,13,14, 12,14,15,
        16,17,18, 16,18,19,
        20,21,22, 20,22,23
    };
    QByteArray bin;
    bin.append(reinterpret_cast<const char *>(positions), sizeof(positions));
    const int idxOffset = static_cast<int>(bin.size());
    bin.append(reinterpret_cast<const char *>(indices), sizeof(indices));
    while (bin.size() % 4 != 0) bin.append('\0');

    const QJsonObject gltf{
        {QStringLiteral("asset"), QJsonObject{{QStringLiteral("version"), QStringLiteral("2.0")}}},
        {QStringLiteral("scene"), 0},
        {QStringLiteral("scenes"), QJsonArray{QJsonObject{{QStringLiteral("nodes"), QJsonArray{0}}}}},
        {QStringLiteral("nodes"), QJsonArray{QJsonObject{{QStringLiteral("mesh"), 0}, {QStringLiteral("name"), QStringLiteral("PropBox")}}}},
        {QStringLiteral("materials"), QJsonArray{QJsonObject{
            {QStringLiteral("name"), QStringLiteral("PropMat")},
            {QStringLiteral("pbrMetallicRoughness"), QJsonObject{
                {QStringLiteral("baseColorFactor"), QJsonArray{0.75, 0.35, 0.25, 1.0}}
            }}
        }}},
        {QStringLiteral("meshes"), QJsonArray{QJsonObject{
            {QStringLiteral("primitives"), QJsonArray{QJsonObject{
                {QStringLiteral("attributes"), QJsonObject{{QStringLiteral("POSITION"), 0}}},
                {QStringLiteral("indices"), 1},
                {QStringLiteral("material"), 0}
            }}}
        }}},
        {QStringLiteral("buffers"), QJsonArray{QJsonObject{{QStringLiteral("byteLength"), static_cast<int>(bin.size())}}}},
        {QStringLiteral("bufferViews"), QJsonArray{
            QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), 0}, {QStringLiteral("byteLength"), static_cast<int>(sizeof(positions))}},
            QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), idxOffset}, {QStringLiteral("byteLength"), static_cast<int>(sizeof(indices))}}
        }},
        {QStringLiteral("accessors"), QJsonArray{
            QJsonObject{
                {QStringLiteral("bufferView"), 0}, {QStringLiteral("componentType"), 5126},
                {QStringLiteral("count"), 24}, {QStringLiteral("type"), QStringLiteral("VEC3")},
                {QStringLiteral("min"), QJsonArray{-h, -h, -h}},
                {QStringLiteral("max"), QJsonArray{h, h, h}}
            },
            QJsonObject{
                {QStringLiteral("bufferView"), 1}, {QStringLiteral("componentType"), 5123},
                {QStringLiteral("count"), 36}, {QStringLiteral("type"), QStringLiteral("SCALAR")}
            }
        }}
    };
    QByteArray json = QJsonDocument(gltf).toJson(QJsonDocument::Compact);
    while (json.size() % 4 != 0) json.append(' ');

    auto appendU32 = [](QByteArray &out, uint32_t v) {
        out.append(reinterpret_cast<const char *>(&v), 4);
    };
    const uint32_t totalLen = static_cast<uint32_t>(12 + 8 + json.size() + 8 + bin.size());
    QByteArray glb;
    appendU32(glb, 0x46546C67u); // "glTF"
    appendU32(glb, 2u);
    appendU32(glb, totalLen);
    appendU32(glb, static_cast<uint32_t>(json.size()));
    appendU32(glb, 0x4E4F534Au); // "JSON"
    glb.append(json);
    appendU32(glb, static_cast<uint32_t>(bin.size()));
    appendU32(glb, 0x004E4942u); // "BIN\0"
    glb.append(bin);
    return glb;
}

int countDarkPixelsInRect(const QImage &rgba, const QRect &rc)
{
    const QRect c = rc.intersected(rgba.rect());
    int cnt = 0;
    for (int y = c.top(); y <= c.bottom(); ++y) {
        const uchar *row = rgba.constScanLine(y);
        for (int x = c.left(); x <= c.right(); ++x) {
            if (row[x * 4 + 3] > 20) ++cnt;
        }
    }
    return cnt;
}

} // namespace

int runSelfTestV7(int &verifiedAssertions)
{
    /* #375: DWPose 133-pt face expression decoding + whole-body overlay + live anime render check */
    {
        QVector<float> n133(133 * 3, 0.0f);
        auto setPt = [&n133](int idx, float x, float y, float s) {
            n133[idx * 3 + 0] = x;
            n133[idx * 3 + 1] = y;
            n133[idx * 3 + 2] = s;
        };
        for (int i = 0; i < 17; ++i) setPt(i, 0.5f, 0.08f + i * 0.04f, 0.9f);
        for (int i = 0; i < 21; ++i) {
            setPt(91 + i, 0.25f + (i % 5) * 0.01f, 0.45f - (i / 5) * 0.03f, 0.9f);
            setPt(112 + i, 0.72f + (i % 5) * 0.01f, 0.45f - (i / 5) * 0.03f, 0.9f);
        }
        // Populate all 68 dlib-ordered face points at COCO-WholeBody indices 23..90
        for (int i = 0; i < 68; ++i) setPt(23 + i, 0.5f, 0.16f, 0.9f);
        // Eyes open (EAR > 0.25)
        setPt(23 + 36, 0.42f, 0.14f, 0.9f); setPt(23 + 39, 0.46f, 0.14f, 0.9f);
        setPt(23 + 37, 0.43f, 0.125f, 0.9f); setPt(23 + 38, 0.45f, 0.125f, 0.9f);
        setPt(23 + 40, 0.45f, 0.155f, 0.9f); setPt(23 + 41, 0.43f, 0.155f, 0.9f);
        setPt(23 + 42, 0.54f, 0.14f, 0.9f); setPt(23 + 45, 0.58f, 0.14f, 0.9f);
        setPt(23 + 43, 0.55f, 0.125f, 0.9f); setPt(23 + 44, 0.57f, 0.125f, 0.9f);
        setPt(23 + 46, 0.57f, 0.155f, 0.9f); setPt(23 + 47, 0.55f, 0.155f, 0.9f);
        // Brows high enough not to furrow
        setPt(23 + 21, 0.46f, 0.09f, 0.9f); setPt(23 + 22, 0.54f, 0.09f, 0.9f);
        // Clear smile (corners higher than center: mouthCenterY - mouthCornerY > 0.08 * mouthW)
        setPt(23 + 48, 0.45f, 0.20f, 0.9f);
        setPt(23 + 54, 0.55f, 0.20f, 0.9f);
        setPt(23 + 62, 0.50f, 0.215f, 0.9f);
        setPt(23 + 66, 0.50f, 0.220f, 0.9f);

        CrowAi::WholeBody133Keypoints wbSmile;
        const bool decSmile = CrowAi::OnnxAiEngine::decodeCocoWholeBody133(n133, wbSmile);
        const auto solSmile = CrowAi::KalidoPoseSolver::solveWholeBody133(wbSmile);

        // Now open mouth wide for surprised (MAR > 0.42)
        setPt(23 + 62, 0.50f, 0.18f, 0.9f);
        setPt(23 + 66, 0.50f, 0.24f, 0.9f);
        CrowAi::WholeBody133Keypoints wbSurp;
        const bool decSurp = CrowAi::OnnxAiEngine::decodeCocoWholeBody133(n133, wbSurp);
        const auto solSurp = CrowAi::KalidoPoseSolver::solveWholeBody133(wbSurp);

        // Verify whole-body overlay differs from body-only skeleton overlay
        QImage blank(256, 256, QImage::Format_RGBA8888);
        blank.fill(QColor(30, 34, 42));
        const QImage bodyOnly = CrowAi::KalidoPoseSolver::drawSkeletonOverlay(blank, wbSmile.body);
        const QImage wholeOv = CrowAi::KalidoPoseSolver::drawWholeBodyOverlay(blank, wbSmile);
        int diffPx = 0;
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                if (bodyOnly.pixel(x, y) != wholeOv.pixel(x, y)) ++diffPx;
            }
        }

        // Optional live DWPose test against a rendered AnimeCharacterBuilder hero
        bool liveOk = true;
        QString liveInfo = QStringLiteral("skipped");
        const QString dwPath = QDir(CrowAi::OnnxAiEngine::modelsDirectory())
            .filePath(QStringLiteral("dw-ll_ucoco_384.onnx"));
        if (QFileInfo(dwPath).exists() && QFileInfo(dwPath).size() > 1024 * 1024) {
            Panel3DManager mgr;
            if (mgr.ensureInitialized(false)) {
                PanelScene3D sc;
                sc.enabled = true;
                Panel3DCharacter ch;
                ch.vrmFilePath = Render3D::AnimeCharacterBuilder::toUri(
                    Render3D::AnimeCharacterBuilder::presetParams(QStringLiteral("shonen_hero")));
                ch.posePreset = QStringLiteral("Hero Confident");
                sc.characters.append(ch);
                sc.lt.styleMode = 2; // WebtoonColor
                const auto ro = mgr.renderPanelScene(sc, 384, 512, false);
                if (ro.success && !ro.compositePreview.isNull()) {
                    CrowAi::WholeBody133Keypoints wbLive;
                    QString prov, err;
                    liveOk = CrowAi::OnnxAiEngine::estimateWholeBodyKeypoints(ro.compositePreview, wbLive, prov, err)
                        && prov.contains(QLatin1String("DWPose"));
                    for (int i = 0; i < 17 && liveOk; ++i) {
                        const auto &k = wbLive.body[static_cast<size_t>(i)];
                        if (!std::isfinite(k.x) || !std::isfinite(k.y) || !std::isfinite(k.score)) {
                            liveOk = false;
                        }
                    }
                    liveInfo = QStringLiteral("%1 hands=%2 face=%3").arg(prov).arg(wbLive.hasHands).arg(wbLive.hasFace);
                }
            }
        }

        if (!decSmile || !wbSmile.hasFace || solSmile.detectedExpression != QLatin1String("happy")
            || solSmile.expressionWeight < 0.45f
            || !decSurp || !wbSurp.hasFace || solSurp.detectedExpression != QLatin1String("surprised")
            || solSurp.expressionWeight < 0.45f
            || diffPx < 40 || !liveOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 375: smile=%1(%2) surp=%3(%4) hasFace=%5/%6 diffPx=%7 liveOk=%8 (%9)")
                    .arg(solSmile.detectedExpression).arg(solSmile.expressionWeight)
                    .arg(solSurp.detectedExpression).arg(solSurp.expressionWeight)
                    .arg(wbSmile.hasFace).arg(wbSurp.hasFace).arg(diffPx).arg(liveOk).arg(liveInfo));
            return 152;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 375 [DWPose 133-pt]: face=happy/surprised overlayDiff=%1 live=[%2].")
                .arg(diffPx).arg(liveInfo));
        ++verifiedAssertions;
    }

    /* #376: External .glb StagePropItem staging, D3D11 rendering & .crow persistence */
    {
        QTemporaryDir tmp376;
        const QString blobsDir = tmp376.filePath(QStringLiteral("blobs"));
        QDir().mkpath(blobsDir);
        const QByteArray glbBytes = makeStaticBoxGlbBytes(0.5f);
        const QString expectedSha = QString::fromLatin1(
            QCryptographicHash::hash(glbBytes, QCryptographicHash::Sha256).toHex());
        const QString glbPath = QDir(blobsDir).filePath(QStringLiteral("ai_prop_v7test.glb"));
        {
            QFile gf(glbPath);
            if (!gf.open(QIODevice::WriteOnly) || gf.write(glbBytes) != glbBytes.size()) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 376: failed writing temp GLB."));
                return 153;
            }
        }

        const QString resolvedRel = Panel3DManager::resolvePropModelUri(QStringLiteral("blobs/ai_prop_v7test.glb"), blobsDir);
        const Render3D::VrmModel probeModel = Render3D::GlbVrmLoader::loadFromFile(glbPath);
        const double recScale = Panel3DManager::recommendedPropScaleForModel(probeModel, 0.65);

        Panel3DManager mgr376;
        mgr376.setProjectBlobsRoot(blobsDir);
        PanelScene3D sc;
        sc.enabled = true;
        Panel3DCharacter ch;
        ch.id = QStringLiteral("hero_376");
        ch.vrmFilePath = QStringLiteral("builtin://mannequin");
        sc.characters.append(ch);

        StagePropItem floorProp;
        floorProp.id = QStringLiteral("ext_floor_376");
        floorProp.propKey = QStringLiteral("blobs/ai_prop_v7test.glb");
        floorProp.socketBone = QStringLiteral("floor");
        floorProp.floorSnap = true;
        floorProp.scale = recScale;
        floorProp.worldPos = QVector3D(0.55f, 0.0f, 0.2f);
        sc.props.append(floorProp);

        StagePropItem handProp;
        handProp.id = QStringLiteral("ext_hand_376");
        handProp.propKey = QStringLiteral("blobs/ai_prop_v7test.glb");
        handProp.socketBone = QStringLiteral("rightHand");
        handProp.characterId = ch.id;
        handProp.floorSnap = false;
        handProp.scale = 0.22;
        sc.props.append(handProp);

        const auto instances = Panel3DManager::toRenderInstances(sc, mgr376);
        const bool loadedRealGlb = (instances.size() == 3)
            && instances[1].model && instances[1].model->contentSha256 == expectedSha
            && instances[2].model && instances[2].model->contentSha256 == expectedSha;

        const bool gpuOk = mgr376.ensureInitialized(false);
        const auto ro = gpuOk ? mgr376.renderPanelScene(sc, 320, 320, false) : Render3D::LtRenderOutput{};
        int maskPx = 0;
        if (ro.success && !ro.maskLayer.isNull()) {
            for (int y = 0; y < ro.maskLayer.height(); ++y) {
                for (int x = 0; x < ro.maskLayer.width(); ++x) {
                    if (qAlpha(ro.maskLayer.pixel(x, y)) > 128) ++maskPx;
                }
            }
        }

        // Verify .crow JSON round-trip preserves propKey verbatim
        ProjectDocument doc = makeDefaultProjectDocument();
        doc.pages.resize(1);
        doc.pages[0].panels.resize(1);
        doc.pages[0].panels[0].scene3d = sc;
        const ProjectDocument rt = deserializeDocument(serializeDocument(doc));
        const bool rtOk = rt.pages[0].panels[0].scene3d.props.size() == 2
            && rt.pages[0].panels[0].scene3d.props[0].propKey == QLatin1String("blobs/ai_prop_v7test.glb")
            && rt.pages[0].panels[0].scene3d.props[1].socketBone == QLatin1String("rightHand");

        if (!probeModel.valid || QFileInfo(resolvedRel).canonicalFilePath() != QFileInfo(glbPath).canonicalFilePath()
            || !std::isfinite(recScale) || std::abs(recScale - 0.65) > 0.05
            || !loadedRealGlb || !ro.success || maskPx < 200 || !rtOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 376: valid=%1 resolved='%2' scale=%3 loaded=%4 count=%5 render=%6 maskPx=%7 rt=%8")
                    .arg(probeModel.valid).arg(resolvedRel).arg(recScale).arg(loadedRealGlb)
                    .arg(instances.size()).arg(ro.success).arg(maskPx).arg(rtOk));
            return 153;
        }
        ++verifiedAssertions;
    }

    /* #377: Gradio Windows path URL resolution + pose_sidecar.py safe quoting with spaces */
    {
        const QString uWin = CrowAi::resolveGradioDownloadUrl(
            QStringLiteral("http://127.0.0.1:7860/"), QStringLiteral("C:\\Users\\My User\\prop_123.glb"));
        const QString uPosix = CrowAi::resolveGradioDownloadUrl(
            QStringLiteral("http://127.0.0.1:7860"), QStringLiteral("/tmp/prop.glb"));
        const QString uApi = CrowAi::resolveGradioDownloadUrl(
            QStringLiteral("http://127.0.0.1:7860"), QStringLiteral("/gradio_api/file=/tmp/a.glb"));
        const QString uHttp = CrowAi::resolveGradioDownloadUrl(
            QStringLiteral("http://127.0.0.1:7860"), QStringLiteral("http://127.0.0.1:7860/file.glb"));

        const bool urlsOk = (uWin == QLatin1String("http://127.0.0.1:7860/gradio_api/file=C:/Users/My%20User/prop_123.glb"))
            && (uPosix == QLatin1String("http://127.0.0.1:7860/gradio_api/file=/tmp/prop.glb"))
            && (uApi == QLatin1String("http://127.0.0.1:7860/gradio_api/file=/tmp/a.glb"))
            && (uHttp == QLatin1String("http://127.0.0.1:7860/file.glb"));

        bool quoteOk = true;
        const QString pyExe = !QStandardPaths::findExecutable(QStringLiteral("python")).isEmpty()
            ? QStringLiteral("python")
            : QStandardPaths::findExecutable(QStringLiteral("py"));
        const QString sidecarScript = QDir::current().filePath(QStringLiteral("scripts/pose_sidecar.py"));
        if (!pyExe.isEmpty() && QFileInfo::exists(sidecarScript)) {
            QTemporaryDir tmp377;
            const QString spacedDir = tmp377.filePath(QStringLiteral("pose test dir"));
            QDir().mkpath(spacedDir);
            const QString imgPath = QDir(spacedDir).filePath(QStringLiteral("my pose.png"));
            QImage tiny(8, 8, QImage::Format_RGB888);
            tiny.fill(Qt::white);
            Render3D::WicImageCodec::savePng(tiny, imgPath);
            const QString backendPy = QDir(spacedDir).filePath(QStringLiteral("echo_pose.py"));
            {
                QFile bf(backendPy);
                if (bf.open(QIODevice::WriteOnly)) {
                    bf.write(
                        "import argparse, json\n"
                        "ap = argparse.ArgumentParser(); ap.add_argument('--image'); ap.add_argument('--out')\n"
                        "a = ap.parse_args()\n"
                        "body = [[0.5, 0.1 + 0.04 * i, 0.9] for i in range(17)]\n"
                        "json.dump({'body': body}, open(a.out, 'w'))\n");
                }
            }
            const QString outJson = QDir(spacedDir).filePath(QStringLiteral("pose out.json"));
            QProcess p;
            QStringList args;
            if (pyExe.endsWith(QLatin1String("py"), Qt::CaseInsensitive)) args << QStringLiteral("-3");
            args << sidecarScript
                 << QStringLiteral("--image") << imgPath
                 << QStringLiteral("--out") << outJson
                 << QStringLiteral("--backend-cmd")
                 << QStringLiteral("python \"%1\" --image {image} --out {out}").arg(backendPy);
            p.start(pyExe, args);
            quoteOk = p.waitForFinished(20000) && p.exitCode() == 0 && QFileInfo::exists(outJson);
        }

        if (!urlsOk || !quoteOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 377: urlsOk=%1 uWin='%2' quoteOk=%3")
                    .arg(urlsOk).arg(uWin).arg(quoteOk));
            return 154;
        }
        ++verifiedAssertions;
    }

    /* #378: Manga Page Importer 2.0 — bubble-interior text erasure, border preservation & orientation */
    {
        QImage pageImg(640, 820, QImage::Format_RGBA8888);
        pageImg.fill(Qt::white);
        QPainter p(&pageImg);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRect p1(25, 25, 280, 770);
        const QRect p2(335, 25, 280, 770);
        for (const QRect &pr : {p1, p2}) {
            p.fillRect(pr, QColor(195, 195, 195));
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Qt::black, 4));
            p.drawRect(pr);
        }

        // Panel 1: Tall vertical oval speech balloon with 3 columns of dark interior "text"
        const QRect vertBubble(p1.left() + 80, p1.top() + 80, 96, 190);
        p.setBrush(Qt::white);
        p.setPen(QPen(Qt::black, 4));
        p.drawEllipse(vertBubble);
        p.setPen(QPen(Qt::black, 3));
        for (int col = 0; col < 3; ++col) {
            const int x = vertBubble.left() + 26 + col * 20;
            p.drawLine(x, vertBubble.top() + 45, x, vertBubble.bottom() - 45);
        }

        // Panel 2: Wide horizontal narration box with 2 horizontal rows of dark interior "text"
        const QRect horizBox(p2.left() + 30, p2.top() + 120, 220, 76);
        p.setBrush(Qt::white);
        p.setPen(QPen(Qt::black, 4));
        p.drawRect(horizBox);
        p.setPen(QPen(Qt::black, 3));
        p.drawLine(horizBox.left() + 30, horizBox.top() + 26, horizBox.right() - 30, horizBox.top() + 26);
        p.drawLine(horizBox.left() + 30, horizBox.top() + 48, horizBox.right() - 30, horizBox.top() + 48);
        p.end();

        CrowAi::MangaImportOptions optsNoClean;
        optsNoClean.rtlReadingOrder = true;
        optsNoClean.cleanBalloonInteriors = false;
        optsNoClean.autoDetectTextOrientation = true;
        optsNoClean.runLocalOcr = false;
        const auto impRaw = CrowAi::MangaPageImporter::importFromImage(pageImg, optsNoClean, QStringLiteral("Raw"));

        CrowAi::MangaImportOptions optsClean = optsNoClean;
        optsClean.cleanBalloonInteriors = true;
        const auto impClean = CrowAi::MangaPageImporter::importFromImage(pageImg, optsClean, QStringLiteral("Clean"));

        bool foundVert = false, foundHoriz = false;
        int rawInnerInk = 0, cleanInnerInk = 0, borderInkAfter = 0;
        for (int pi = 0; pi < impClean.page.panels.size(); ++pi) {
            const PanelNode &pn = impClean.page.panels[pi];
            const QRect panelPx(
                qRound(pn.normalizedRect.left() * pageImg.width()),
                qRound(pn.normalizedRect.top() * pageImg.height()),
                qRound(pn.normalizedRect.width() * pageImg.width()),
                qRound(pn.normalizedRect.height() * pageImg.height()));
            for (const SpeechBalloonNode &b : pn.balloons) {
                if (b.verticalText) foundVert = true;
                else foundHoriz = true;
                const QRect bPagePx(
                    qRound(b.normalizedRect.left() * pageImg.width()),
                    qRound(b.normalizedRect.top() * pageImg.height()),
                    qRound(b.normalizedRect.width() * pageImg.width()),
                    qRound(b.normalizedRect.height() * pageImg.height()));
                const QRect bLocal = bPagePx.translated(-panelPx.left(), -panelPx.top());
                // Inset to the safe text core (avoiding curved oval border arcs)
                const int padX = std::max(14, bLocal.width() / 5);
                const int padY = std::max(14, bLocal.height() / 5);
                const QRect inner = bLocal.adjusted(padX, padY, -padX, -padY);
                if (pi < impRaw.panelInkLayers.size() && pi < impClean.panelInkLayers.size()) {
                    rawInnerInk += countDarkPixelsInRect(impRaw.panelInkLayers[pi], inner);
                    cleanInnerInk += countDarkPixelsInRect(impClean.panelInkLayers[pi], inner);
                    borderInkAfter += countDarkPixelsInRect(impClean.panelInkLayers[pi], bLocal.adjusted(-4, -4, 4, 4))
                        - countDarkPixelsInRect(impClean.panelInkLayers[pi], inner);
                }
            }
        }

        const bool cleanedMost = (rawInnerInk > 100) && (cleanInnerInk < rawInnerInk / 10);
        if (!impClean.success || impClean.detectedPanels != 2 || impClean.detectedBalloons < 2
            || impClean.cleanedBalloons < 2 || !foundVert || !foundHoriz
            || !cleanedMost || borderInkAfter < 100) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 378: panels=%1 bal=%2 clean=%3 V=%4 H=%5 inner=%6->%7 border=%8")
                    .arg(impClean.detectedPanels).arg(impClean.detectedBalloons).arg(impClean.cleanedBalloons)
                    .arg(foundVert).arg(foundHoriz).arg(rawInnerInk).arg(cleanInnerInk).arg(borderInkAfter));
            return 155;
        }
        ++verifiedAssertions;
    }

    /* #379: MangaOcrEngine JSON contract & Python sidecar end-to-end inside MangaPageImporter */
    {
        QStringList parsed;
        QString pErr;
        const bool okValid = CrowAi::MangaOcrEngine::parseSidecarOcrJson(
            QJsonObject{{QStringLiteral("texts"), QJsonArray{QStringLiteral("覚悟しろ!"), QStringLiteral("Let's go!")}}},
            2, parsed, pErr);
        QStringList badParsed;
        QString badErr;
        const bool okBad = CrowAi::MangaOcrEngine::parseSidecarOcrJson(
            QJsonObject{{QStringLiteral("texts"), QJsonArray{QStringLiteral("only_one")}}},
            2, badParsed, badErr);

        bool sidecarOk = true;
        const QString pyExe = !QStandardPaths::findExecutable(QStringLiteral("python")).isEmpty()
            ? QStringLiteral("python")
            : QStandardPaths::findExecutable(QStringLiteral("py"));
        if (!pyExe.isEmpty()) {
            QTemporaryDir tmp379;
            const QString fakeOcr = tmp379.filePath(QStringLiteral("fake_ocr.py"));
            {
                QFile sf(fakeOcr);
                if (sf.open(QIODevice::WriteOnly)) {
                    sf.write(
                        "import argparse, json\n"
                        "ap = argparse.ArgumentParser(); ap.add_argument('--manifest'); ap.add_argument('--out')\n"
                        "a = ap.parse_args()\n"
                        "n = len(json.load(open(a.manifest, encoding='utf-8')).get('crops', []))\n"
                        "json.dump({'texts': [f'OCR_LINE_{i+1}' for i in range(n)]}, open(a.out, 'w', encoding='utf-8'))\n");
                }
            }
            QImage page(400, 500, QImage::Format_RGBA8888);
            page.fill(Qt::white);
            QPainter pp(&page);
            pp.fillRect(QRect(30, 30, 340, 440), QColor(180, 180, 180));
            pp.setBrush(Qt::NoBrush);
            pp.setPen(QPen(Qt::black, 4));
            pp.drawRect(QRect(30, 30, 340, 440));
            pp.setBrush(Qt::white);
            pp.drawEllipse(QRect(80, 80, 120, 150));
            pp.end();

            CrowAi::MangaImportOptions opts;
            opts.runLocalOcr = true;
            opts.ocrSidecarScript = fakeOcr;
            opts.cleanBalloonInteriors = true;
            const auto imp = CrowAi::MangaPageImporter::importFromImage(page, opts, QStringLiteral("OCR Test"));
            sidecarOk = imp.success && imp.ocrPopulatedBalloons >= 1
                && !imp.page.panels.isEmpty() && !imp.page.panels[0].balloons.isEmpty()
                && imp.page.panels[0].balloons[0].text == QLatin1String("OCR_LINE_1");
        }

        if (!okValid || parsed.size() != 2 || parsed[0] != QStringLiteral("覚悟しろ!")
            || okBad || badErr.isEmpty() || !sidecarOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 379: okValid=%1 okBad=%2 sidecarOk=%3")
                    .arg(okValid).arg(okBad).arg(sidecarOk));
            return 156;
        }
        ++verifiedAssertions;
    }

    /* #380: convertPhotoToMangaBackdrop (anime2sketch + fallback) & conditioned LocalDiffusionBridge */
    {
        QImage photo(160, 160, QImage::Format_RGBA8888);
        photo.fill(QColor(220, 220, 220));
        QPainter pp(&photo);
        pp.fillRect(QRect(30, 30, 100, 100), QColor(90, 90, 100));
        pp.setPen(QPen(Qt::black, 4));
        pp.drawEllipse(QRect(50, 50, 60, 60));
        pp.end();

        const auto bw = CrowAi::OnnxAiEngine::convertPhotoToMangaBackdrop(photo, 0);
        const auto wash = CrowAi::OnnxAiEngine::convertPhotoToMangaBackdrop(photo, 1);
        bool pureBw = bw.success && !bw.outputImage.isNull();
        if (pureBw) {
            const QImage img = bw.outputImage.convertToFormat(QImage::Format_RGBA8888);
            for (int y = 0; y < img.height() && pureBw; ++y) {
                const uchar *row = img.constScanLine(y);
                for (int x = 0; x < img.width(); ++x) {
                    const uchar r = row[x * 4 + 0], g = row[x * 4 + 1], b = row[x * 4 + 2];
                    if (!((r == 0 && g == 0 && b == 0) || (r == 255 && g == 255 && b == 255))) {
                        pureBw = false;
                        break;
                    }
                }
            }
        }

        CrowAi::DiffusionFinishRequest req;
        req.compositeImage = photo;
        req.inkLayer = bw.outputImage;
        req.depthMap = QImage(160, 160, QImage::Format_Grayscale8);
        req.depthMap.fill(128);
        req.normalMap = photo;
        req.openPoseMap = photo;
        req.characterMask = QImage(160, 160, QImage::Format_Grayscale8);
        req.characterMask.fill(0);
        const auto diffRes = CrowAi::LocalDiffusionBridge::runFinish(req);

        if (!pureBw || !wash.success || wash.outputImage.isNull() || !diffRes.success || diffRes.outputImage.isNull()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 380: pureBw=%1 wash=%2 diff=%3 (%4)")
                    .arg(pureBw).arg(wash.success).arg(diffRes.success).arg(diffRes.errorMessage));
            return 157;
        }
        ++verifiedAssertions;
    }

    /* #381: v7.1 commitImportedMangaPage() undo/redo + WicImageCodec::loadFromFile() round-trip */
    {
        QTemporaryDir tmp381;
        const QString blobsDir = tmp381.filePath(QStringLiteral("blobs"));
        QDir().mkpath(blobsDir);
        const QString pngPath = tmp381.filePath(QStringLiteral("wic_rt_381.png"));
        QImage ink(128, 128, QImage::Format_ARGB32);
        ink.fill(Qt::transparent);
        {
            QPainter pp(&ink);
            pp.setPen(QPen(Qt::black, 4));
            pp.drawLine(10, 10, 118, 118);
        }
        const bool wicSaved = Render3D::WicImageCodec::savePng(ink, pngPath);
        const QImage wicLoaded = Render3D::WicImageCodec::loadFromFile(pngPath);

        StudioSession s381;
        s381.loadCrowStudioStarterChapter();
        const int beforePages = static_cast<int>(s381.document().pages.size());
        Panel3DManager mgr381;
        mgr381.setProjectBlobsRoot(blobsDir);

        CrowAi::ImportedMangaPage imp;
        imp.success = true;
        imp.summary = QStringLiteral("Test Imported Page 381");
        imp.page.id = QStringLiteral("imp-pg-381");
        imp.page.title = QStringLiteral("Imported 381");
        PanelNode pn;
        pn.id = QStringLiteral("imp-pn-381");
        pn.label = QStringLiteral("Panel 1");
        pn.normalizedRect = QRectF(0.1, 0.1, 0.8, 0.8);
        imp.page.panels.append(pn);
        imp.panelInkLayers.append(ink);

        QString summary;
        const bool committed = s381.commitImportedMangaPage(imp, &mgr381, &summary);
        const int afterCommit = static_cast<int>(s381.document().pages.size());
        const bool hasBlobLayer = committed && !s381.document().pages.last().layers.isEmpty()
            && !s381.document().pages.last().layers.first().rasterImagePath.isEmpty();
        s381.undo();
        const int afterUndo = static_cast<int>(s381.document().pages.size());
        s381.redo();
        const int afterRedo = static_cast<int>(s381.document().pages.size());

        if (!wicSaved || wicLoaded.isNull() || wicLoaded.size() != ink.size()
            || !committed || afterCommit != beforePages + 1 || !hasBlobLayer
            || afterUndo != beforePages || afterRedo != beforePages + 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 381: wic=%1/%2 commit=%3 pages=%4->%5->%6->%7 blob=%8")
                    .arg(wicSaved).arg(!wicLoaded.isNull()).arg(committed)
                    .arg(beforePages).arg(afterCommit).arg(afterUndo).arg(afterRedo).arg(hasBlobLayer));
            return 158;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 381 [v7.1 Commit+WIC]: pages=%1->%2 undo=%3 redo=%4 OK.")
                .arg(beforePages).arg(afterCommit).arg(afterUndo).arg(afterRedo));
        ++verifiedAssertions;
    }

    /* #382: v7.2 Gesture Delta-Undo Corruption Fix, Cross-Type Upgrade & Expanded O(1-Page) Delta Undo */
    {
        ProjectDocument base = makeCrowStudioStarterDocument();
        // Ensure active panel has a balloon and a 2D object so we test all delta-undo sites
        if (base.pages[0].panels[0].balloons.isEmpty()) {
            SpeechBalloonNode bn;
            bn.id = QStringLiteral("b-382");
            bn.text = QStringLiteral("Test");
            bn.normalizedRect = QRectF(0.12, 0.12, 0.15, 0.08);
            base.pages[0].panels[0].balloons.append(bn);
        }
        SceneObjectNode obj382;
        obj382.id = QStringLiteral("obj-382");
        obj382.category = QStringLiteral("Prop");
        obj382.sourceName = QStringLiteral("Box");
        obj382.normalizedRect = QRectF(0.15, 0.15, 0.10, 0.10);
        base.pages[0].panels[0].objects.append(obj382);
        base.pages[0].panels[0].scene3d.enabled = true;
        base.pages[0].panels[0].scene3d.camera.yawDeg = 10.0;

        // Expand to 100 pages
        while (base.pages.size() < 100) {
            PageNode dup = base.pages[1];
            dup.id = QStringLiteral("pg-382-%1").arg(base.pages.size() + 1);
            base.pages.append(dup);
        }

        StudioSession s382;
        s382.replaceDocument(base, 0, 0);
        s382.selectBalloon(0, 0);

        // 1) Pure 20-frame delta gesture stays O(1-page) and preserves pre-gesture yaw=10.0 (not Frame-1 yaw=15.0)
        s382.beginUndoGesture();
        for (int i = 1; i <= 20; ++i) {
            PanelScene3D sc = s382.activePanel3DScene();
            sc.camera.yawDeg = 10.0 + i * 5.0;
            s382.updateActivePanel3DScene(sc, true);
        }
        s382.endUndoGesture();
        const int gestureDeltas = s382.deltaUndoEntryCount();
        const double yawAfterDrag = s382.activePanel3DScene().camera.yawDeg;
        s382.undo();
        const double yawAfterUndo = s382.activePanel3DScene().camera.yawDeg;
        if (gestureDeltas != 1 || std::abs(yawAfterDrag - 110.0) > 1e-4 || std::abs(yawAfterUndo - 10.0) > 1e-4) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 382a: deltas=%1 yawDrag=%2 yawUndo=%3 (expected 1 / 110 / 10)")
                    .arg(gestureDeltas).arg(yawAfterDrag).arg(yawAfterUndo));
            return 159;
        }

        // 2) Cross-type gesture upgrade: delta edit first, then doc-level addPage() -> single undo restores BOTH
        s382.beginUndoGesture();
        {
            PanelScene3D sc = s382.activePanel3DScene();
            sc.camera.yawDeg = 55.0;
            s382.updateActivePanel3DScene(sc, true);
        }
        s382.addPage();
        s382.endUndoGesture();
        const int pagesMid = static_cast<int>(s382.document().pages.size());
        s382.undo();
        const int pagesRestored = static_cast<int>(s382.document().pages.size());
        const double yawRestored = s382.activePanel3DScene().camera.yawDeg;
        if (pagesMid != 101 || pagesRestored != 100 || std::abs(yawRestored - 10.0) > 1e-4) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 382b: pages=%1->%2 yaw=%3 (expected 101->100 / 10)")
                    .arg(pagesMid).arg(pagesRestored).arg(yawRestored));
            return 159;
        }

        // 3) Verify expanded single-page mutations push delta undo entries & exact SHA-256 round-trip
        auto docHash = [](const ProjectDocument &d) {
            return QCryptographicHash::hash(
                QJsonDocument(serializeDocument(d)).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
        };
        s382.replaceDocument(base, 0, 0);
        const QByteArray hStart = docHash(s382.document());
        const int d0 = s382.deltaUndoEntryCount();

        const QRectF pr0 = s382.activePanel()->normalizedRect;
        s382.resizeSelectedPanelTo(pr0.adjusted(0.0, 0.0, -0.02, 0.0));
        const int d1 = s382.deltaUndoEntryCount();

        s382.selectBalloon(0, 0);
        s382.moveSelectedBalloonBy(QPointF(0.01, 0.01));
        const int d2 = s382.deltaUndoEntryCount();

        s382.setLayerOpacity(0, 0.55);
        const int d3 = s382.deltaUndoEntryCount();

        s382.setLayerVisibility(0, !s382.activePage()->layers[0].visible);
        const int d4 = s382.deltaUndoEntryCount();

        s382.selectObject(0, 0);
        s382.setActiveObjectRotation(23.5);
        const int d5 = s382.deltaUndoEntryCount();

        const QByteArray hEnd = docHash(s382.document());
        for (int i = 0; i < 5; ++i) s382.undo();
        const QByteArray hUndo = docHash(s382.document());
        for (int i = 0; i < 5; ++i) s382.redo();
        const QByteArray hRedo = docHash(s382.document());

        const bool deltasOk = (d1 == d0 + 1) && (d2 == d1 + 1) && (d3 == d2 + 1)
            && (d4 == d3 + 1) && (d5 == d4 + 1);
        if (!deltasOk || hStart == hEnd || hUndo != hStart || hRedo != hEnd) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 382c: deltas=%1/%2/%3/%4/%5/%6 undoMatch=%7 redoMatch=%8")
                    .arg(d0).arg(d1).arg(d2).arg(d3).arg(d4).arg(d5)
                    .arg(hUndo == hStart).arg(hRedo == hEnd));
            return 159;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 382 [v7.2 Delta-Undo]: gesture=1(10deg) upgrade=OK expanded=5/5 SHA256=OK."));
        ++verifiedAssertions;
    }

    return 0;
}

int runSelfTestGuiV7(int &guiVerified)
{
    /* G41: Stage3DDock Staged Props Inspector (stage built-in + external .glb, edit socket/scale/pos, remove) */
    {
        QTemporaryDir tmp41;
        const QString blobsDir = tmp41.filePath(QStringLiteral("blobs"));
        QDir().mkpath(blobsDir);
        const QString glbPath = QDir(blobsDir).filePath(QStringLiteral("gui_prop_g41.glb"));
        {
            QFile gf(glbPath);
            if (gf.open(QIODevice::WriteOnly)) {
                gf.write(makeStaticBoxGlbBytes(0.4f));
            }
        }
        StudioSession s41;
        s41.loadCrowStudioStarterChapter();
        s41.selectPanel(0);
        Panel3DManager mgr41;
        mgr41.setProjectBlobsRoot(blobsDir);
        Stage3DDock dock41;
        dock41.setContext(&s41, &mgr41);
        dock41.syncFromSession();

        auto *stageBtn = dock41.findChild<QPushButton *>(QStringLiteral("stage3dStagePropBtn"));
        auto *stagedCombo = dock41.findChild<QComboBox *>(QStringLiteral("stage3dStagedPropsCombo"));
        auto *scaleSpin = dock41.findChild<QDoubleSpinBox *>(QStringLiteral("stage3dPropScaleSpin"));
        auto *removeBtn = dock41.findChild<QPushButton *>(QStringLiteral("stage3dRemovePropBtn"));
        auto *importBtn = dock41.findChild<QPushButton *>(QStringLiteral("stage3dImportGlbPropBtn"));

        bool ok41 = stageBtn && stagedCombo && scaleSpin && removeBtn && importBtn;
        if (ok41) {
            const int beforeCount = static_cast<int>(s41.activePanel3DScene().props.size());
            stageBtn->click();
            // Also append an external GLB prop via scene update to test inspector switching
            PanelScene3D sc = s41.activePanel3DScene();
            StagePropItem extProp;
            extProp.id = QStringLiteral("ext-g41");
            extProp.propKey = QStringLiteral("blobs/gui_prop_g41.glb");
            extProp.socketBone = QStringLiteral("floor");
            extProp.scale = 0.8;
            sc.props.append(extProp);
            s41.updateActivePanel3DScene(sc, true);
            dock41.syncFromSession();

            const int midCount = static_cast<int>(s41.activePanel3DScene().props.size());
            ok41 = (midCount == beforeCount + 2) && (stagedCombo->count() == midCount);
            if (ok41) {
                stagedCombo->setCurrentIndex(midCount - 1);
                QApplication::processEvents();
                scaleSpin->setValue(1.35);
                QApplication::processEvents();
                ok41 = std::abs(s41.activePanel3DScene().props.last().scale - 1.35) < 0.01;
            }
            if (ok41) {
                removeBtn->click();
                QApplication::processEvents();
                ok41 = (static_cast<int>(s41.activePanel3DScene().props.size()) == midCount - 1);
            }
        }
        if (!ok41) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G41: Stage3DDock prop inspector failed."));
            return 71;
        }
        ++guiVerified;
    }

    /* G42: LocalAiDock Pose AI tab exposes PoseSidecar UI controls */
    {
        StudioSession s42;
        s42.loadCrowStudioStarterChapter();
        s42.selectPanel(0);
        Panel3DManager mgr42;
        LocalAiDock dock42;
        dock42.setContext(&s42, &mgr42);
        auto *scriptEdit = dock42.findChild<QLineEdit *>(QStringLiteral("aiPoseSidecarScriptEdit"));
        auto *runBtn = dock42.findChild<QPushButton *>(QStringLiteral("aiRunPoseSidecarBtn"));
        if (!scriptEdit || !runBtn) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G42: missing PoseSidecar controls."));
            return 72;
        }
        ++guiVerified;
    }

    /* G43: LocalAiDock Neural FX tab exposes SD Finish controls */
    {
        StudioSession s43;
        s43.loadCrowStudioStarterChapter();
        s43.selectPanel(0);
        Panel3DManager mgr43;
        LocalAiDock dock43;
        dock43.setContext(&s43, &mgr43);
        auto *promptEdit = dock43.findChild<QLineEdit *>(QStringLiteral("aiSdPromptEdit"));
        auto *styleCombo = dock43.findChild<QComboBox *>(QStringLiteral("aiSdStyleCombo"));
        auto *strSpin = dock43.findChild<QDoubleSpinBox *>(QStringLiteral("aiSdStrengthSpin"));
        auto *condCheck = dock43.findChild<QCheckBox *>(QStringLiteral("aiSdCondition3dCheck"));
        if (!promptEdit || !styleCombo || !strSpin || !condCheck || !condCheck->isChecked()) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G43: missing SD Finish controls."));
            return 73;
        }
        ++guiVerified;
    }

    /* G44: v7.1 Concurrency lifecycle stress — rapid create/refresh/destroy of ModelManagerDialog & LocalAiDock */
    {
        for (int iter = 0; iter < 5; ++iter) {
            {
                ModelManagerDialog dlg;
                dlg.refreshStatus();
                if (dlg.modelRowCount() != 7) {
                    StudioLog::writeLine(StudioLog::Level::Error,
                        QStringLiteral("Self-test GUI FAIL G44: expected 7 models on iter %1, got %2.")
                            .arg(iter).arg(dlg.modelRowCount()));
                    return 74;
                }
            }
            {
                LocalAiDock dock;
                dock.refreshRuntimeStatus();
            }
            QApplication::processEvents();
        }
        QApplication::processEvents();
        ++guiVerified;
    }

    /* G45: v7.1 Stage3DDock prop row unclipped + real Preferences dialog + Parse Story Scene wired */
    {
        MainWindow win45;
        win45.setSkipPersistOnCloseForDemo(true);
        win45.loadStarterShowcaseForDemo();
        win45.resize(1600, 960);
        win45.show();
        for (int i = 0; i < 4; ++i) QApplication::processEvents();

        bool unclipped = false;
        if (auto *stageDock = win45.findChild<Stage3DDock *>()) {
            stageDock->show();
            stageDock->raise();
            for (int i = 0; i < 3; ++i) QApplication::processEvents();
            auto *stageBtn = stageDock->findChild<QPushButton *>(QStringLiteral("stage3dStagePropBtn"));
            auto *importBtn = stageDock->findChild<QPushButton *>(QStringLiteral("stage3dImportGlbPropBtn"));
            auto *removeBtn = stageDock->findChild<QPushButton *>(QStringLiteral("stage3dRemovePropBtn"));
            if (stageBtn && importBtn && removeBtn) {
                QWidget *scrollVp = nullptr;
                for (QWidget *p = stageBtn->parentWidget(); p && p != stageDock; p = p->parentWidget()) {
                    if (auto *sa = qobject_cast<QScrollArea *>(p)) {
                        scrollVp = sa->viewport();
                        break;
                    }
                }
                if (scrollVp && scrollVp->width() > 50) {
                    const int vpW = scrollVp->width();
                    const int r1 = stageBtn->mapTo(scrollVp, QPoint(stageBtn->width(), 0)).x();
                    const int r2 = importBtn->mapTo(scrollVp, QPoint(importBtn->width(), 0)).x();
                    const int r3 = removeBtn->mapTo(scrollVp, QPoint(removeBtn->width(), 0)).x();
                    unclipped = (r1 <= vpW + 2) && (r2 <= vpW + 2) && (r3 <= vpW + 2);
                    if (!unclipped) {
                        StudioLog::writeLine(StudioLog::Level::Error,
                            QStringLiteral("Self-test GUI FAIL G45: Stage3DDock clip vpW=%1 stage=%2 import=%3 remove=%4")
                                .arg(vpW).arg(r1).arg(r2).arg(r3));
                    }
                }
            }
        }

        auto *prefAct = win45.findChild<QAction *>(QStringLiteral("actionPreferences"));
        auto *parseAct = win45.findChild<QAction *>(QStringLiteral("actionParseStoryScene"));
        bool prefOk = false;
        if (QDialog *pdlg = win45.createPreferencesDialog(&win45)) {
            prefOk = (pdlg->objectName() == QLatin1String("studioPreferencesDialog"))
                && pdlg->findChild<QCheckBox *>(QStringLiteral("prefBlend2DCheck"))
                && pdlg->findChild<QCheckBox *>(QStringLiteral("prefSoftProofCheck"))
                && pdlg->findChild<QCheckBox *>(QStringLiteral("prefGamutWarningCheck"))
                && pdlg->findChild<QComboBox *>(QStringLiteral("prefReadingDirCombo"))
                && pdlg->findChild<QCheckBox *>(QStringLiteral("prefOptInFeedbackCheck"))
                && pdlg->findChild<QPushButton *>(QStringLiteral("prefModelHubBtn"));
            for (QLabel *lbl : pdlg->findChildren<QLabel *>()) {
                if (lbl->text().contains(QLatin1String("coming soon"), Qt::CaseInsensitive)) {
                    prefOk = false;
                }
            }
            delete pdlg;
        }

        bool parseOk = false;
        if (auto *aiDock = win45.findChild<LocalAiDock *>()) {
            const bool proposed = aiDock->loadScriptAndProposeBeats(
                QStringLiteral("Hero stands on the rooftop.\n\"We settle this tonight!\""));
            parseOk = proposed && aiDock->pendingBeatCardCount() >= 1
                && !aiDock->pendingAssistJobId().isEmpty();
            aiDock->discardProposedBeatCards();
        }

        if (!unclipped || !prefAct || !parseAct || !prefOk || !parseOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G45: unclipped=%1 prefAct=%2 parseAct=%3 prefOk=%4 parseOk=%5")
                    .arg(unclipped).arg(prefAct != nullptr).arg(parseAct != nullptr).arg(prefOk).arg(parseOk));
            return 75;
        }
        ++guiVerified;
    }

    /* G46: v7.2 Demand-driven PageCanvas marching-ants timer + LocalAiDock async probe completion */
    {
        StudioSession s46;
        s46.loadCrowStudioStarterChapter();
        PageCanvas canvas46;
        canvas46.setSession(&s46);
        const bool idleOff = !canvas46.isMarchingAntsTimerActive();

        s46.beginSelection(SelectionMode::Rect, QPointF(0.1, 0.1));
        s46.updateSelection(QPointF(0.4, 0.4));
        s46.endSelection();
        QApplication::processEvents();
        const bool activeOn = canvas46.isMarchingAntsTimerActive();

        s46.clearSelection();
        QApplication::processEvents();
        const bool clearedOff = !canvas46.isMarchingAntsTimerActive();

        LocalAiDock dock46;
        QElapsedTimer wt;
        wt.start();
        while (dock46.isRuntimeProbePending() && wt.elapsed() < 2000) {
            QApplication::processEvents();
            QThread::msleep(15);
        }
        const bool probeDone = !dock46.isRuntimeProbePending();
        if (!idleOff || !activeOn || !clearedOff || !probeDone) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G46: idleOff=%1 activeOn=%2 clearedOff=%3 probeDone=%4 (%5ms)")
                    .arg(idleOff).arg(activeOn).arg(clearedOff).arg(probeDone).arg(wt.elapsed()));
            return 76;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G46 [v7.2 IdleTimer+FastProbe]: idleOff=1 activeOn=1 clearedOff=1 probeMs=%1 OK.")
                .arg(wt.elapsed()));
        ++guiVerified;
    }

    return 0;
}
