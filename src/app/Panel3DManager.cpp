#include "Panel3DManager.h"
#include "../render3d/GlbVrmLoader.h"
#include "../render3d/StagePropFactory.h"
#include "../render3d/WicImageCodec.h"

#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <algorithm>

namespace
{

constexpr size_t kMaxModelCache = 8;
constexpr size_t kMaxRenderCache = 32;

} // namespace

Panel3DManager::Panel3DManager() = default;
Panel3DManager::~Panel3DManager() = default;

bool Panel3DManager::ensureInitialized(bool forceWarp)
{
    if (m_renderer.isReady() && (!forceWarp || m_d3d.isSoftwareWarp())) {
        return true;
    }
    if (m_initAttempted && !forceWarp) {
        return m_renderer.isReady();
    }
    m_initAttempted = true;
    if (!m_d3d.init(forceWarp)) {
        return false;
    }
    return m_renderer.initialize(&m_d3d);
}

bool Panel3DManager::isReady() const
{
    return m_renderer.isReady();
}

bool Panel3DManager::isSoftwareWarp() const
{
    return m_d3d.isSoftwareWarp();
}

QString Panel3DManager::backendDescription() const
{
    if (!m_d3d.isInitialized()) {
        return QStringLiteral("Uninitialized");
    }
    return m_d3d.isSoftwareWarp()
        ? QStringLiteral("WARP Software Fallback")
        : m_d3d.adapterDescription();
}

void Panel3DManager::setProjectBlobsRoot(const QString &blobsRootPath)
{
    m_blobsRoot = blobsRootPath;
}

QString Panel3DManager::projectBlobsRoot() const
{
    return m_blobsRoot;
}

const Render3D::VrmModel *Panel3DManager::loadOrGetModel(const QString &vrmFilePath)
{
    const QString trimmed = vrmFilePath.trimmed();
    if (trimmed.isEmpty() || trimmed.compare(QLatin1String("builtin://mannequin"), Qt::CaseInsensitive) == 0) {
        if (!m_mannequinReady) {
            m_builtinMannequin = Render3D::GlbVrmLoader::createProceduralMannequin();
            m_mannequinReady = true;
        }
        return &m_builtinMannequin;
    }

    if (trimmed.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
        const QString propKey = trimmed.mid(QStringLiteral("builtin://prop/").length()).trimmed().toLower();
        const QString cacheKey = QStringLiteral("builtin://prop/") + propKey;
        if (!m_modelCache.contains(cacheKey)) {
            Render3D::VrmModel prop = Render3D::StagePropFactory::createProp(propKey);
            m_modelCache.insert(cacheKey, std::move(prop));
        }
        return &m_modelCache[cacheKey];
    }

    const QString normKey = QFileInfo(trimmed).absoluteFilePath();
    if (m_modelCache.contains(normKey)) {
        auto it = std::find(m_modelLru.begin(), m_modelLru.end(), normKey);
        if (it != m_modelLru.end()) {
            m_modelLru.erase(it);
        }
        m_modelLru.push_back(normKey);
        return &m_modelCache[normKey];
    }

    Render3D::VrmModel loaded = Render3D::GlbVrmLoader::loadFromFile(trimmed);
    if (!loaded.valid) {
        if (!m_mannequinReady) {
            m_builtinMannequin = Render3D::GlbVrmLoader::createProceduralMannequin();
            m_mannequinReady = true;
        }
        return &m_builtinMannequin;
    }

    while (m_modelLru.size() >= kMaxModelCache) {
        const QString evictPath = m_modelLru.front();
        m_modelLru.pop_front();
        if (m_modelCache.contains(evictPath)) {
            m_renderer.evictModelFromGpuCache(m_modelCache[evictPath].contentSha256);
            m_modelCache.remove(evictPath);
        }
    }

    m_modelCache.insert(normKey, std::move(loaded));
    m_modelLru.push_back(normKey);
    return &m_modelCache[normKey];
}

const Render3D::VrmaClip *Panel3DManager::loadOrGetVrma(const QString &vrmaFilePath)
{
    const QString trimmed = vrmaFilePath.trimmed();
    if (trimmed.isEmpty()) {
        return nullptr;
    }
    if (trimmed.compare(QLatin1String("builtin://vrma/hero_slash"), Qt::CaseInsensitive) == 0) {
        if (!m_vrmaCache.contains(trimmed)) {
            Render3D::VrmaClip demo = Render3D::VrmaLoader::loadFromMemory(
                Render3D::VrmaLoader::buildProceduralDemoVrma(QStringLiteral("Hero Sword Slash")),
                QStringLiteral("Hero Sword Slash"));
            demo.sourcePath = trimmed;
            m_vrmaCache.insert(trimmed, std::move(demo));
            m_vrmaLru.push_back(trimmed);
        }
        return &m_vrmaCache[trimmed];
    }

    const QString normKey = QFileInfo(trimmed).absoluteFilePath();
    if (m_vrmaCache.contains(normKey)) {
        auto it = std::find(m_vrmaLru.begin(), m_vrmaLru.end(), normKey);
        if (it != m_vrmaLru.end()) {
            m_vrmaLru.erase(it);
        }
        m_vrmaLru.push_back(normKey);
        return &m_vrmaCache[normKey];
    }

    Render3D::VrmaClip loaded = Render3D::VrmaLoader::loadFromFile(trimmed);
    while (m_vrmaLru.size() >= kMaxModelCache) {
        const QString evict = m_vrmaLru.front();
        m_vrmaLru.pop_front();
        m_vrmaCache.remove(evict);
    }
    m_vrmaCache.insert(normKey, std::move(loaded));
    m_vrmaLru.push_back(normKey);
    return &m_vrmaCache[normKey];
}

void Panel3DManager::invalidateModel(const QString &vrmFilePath)
{
    const QString normKey = QFileInfo(vrmFilePath.trimmed()).absoluteFilePath();
    if (m_modelCache.contains(normKey)) {
        m_renderer.evictModelFromGpuCache(m_modelCache[normKey].contentSha256);
        m_modelCache.remove(normKey);
    }
    auto it = std::find(m_modelLru.begin(), m_modelLru.end(), normKey);
    if (it != m_modelLru.end()) {
        m_modelLru.erase(it);
    }
    clearRenderCache();
}

QString Panel3DManager::computeSceneHash(const PanelScene3D &scene)
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    auto feedStr = [&](const QString &s) {
        const QByteArray b = s.toUtf8();
        h.addData(QByteArrayView(b));
        h.addData(QByteArrayView("\x1F", 1));
    };
    auto feedNum = [&](double v) {
        const QByteArray b = QByteArray::number(v, 'f', 4);
        h.addData(QByteArrayView(b));
        h.addData(QByteArrayView("|", 1));
    };

    feedStr(scene.enabled ? QStringLiteral("1") : QStringLiteral("0"));
    feedStr(scene.camera.preset);
    feedNum(scene.camera.yawDeg);
    feedNum(scene.camera.pitchDeg);
    feedNum(scene.camera.distance);
    feedNum(scene.camera.fovDeg);
    feedNum(scene.camera.targetOffsetX);
    feedNum(scene.camera.targetOffsetY);
    feedNum(scene.camera.targetOffsetZ);

    feedNum(scene.lt.styleMode);
    feedNum(scene.lt.lightYawDeg);
    feedNum(scene.lt.lightPitchDeg);
    feedNum(scene.lt.lineThickness);
    feedNum(scene.lt.depthEdgeThreshold);
    feedNum(scene.lt.normalEdgeThreshold);
    feedNum(scene.lt.toneBands);
    feedNum(scene.lt.screentoneDensity);
    feedNum(scene.lt.screentonePitchPx);
    feedNum(scene.lt.screentoneAngleDeg);
    feedNum(scene.lt.invertHullOutline ? 1.0 : 0.0);
    feedNum(scene.lt.rimWhiteKnockout ? 1.0 : 0.0);
    feedNum(scene.lt.depthFogStrength);
    feedNum(scene.lt.crosshatchStrength);
    feedNum(scene.lt.shadowsEnabled ? 1.0 : 0.0);
    feedNum(scene.lt.foreshorteningStrength);
    feedNum(scene.lt.speedlinesMode);
    feedNum(scene.lt.speedlinesStrength);
    feedNum(scene.lt.enableFaceSdf ? 1.0 : 0.0);
    feedNum(scene.lt.enableHairAngelRing ? 1.0 : 0.0);
    feedNum(scene.lt.backdropMode);
    feedNum(scene.windEnabled ? 1.0 : 0.0);
    feedNum(scene.windStrength);
    feedNum(scene.windAzimuthDeg);
    feedNum(scene.windGustPhase);

    for (const Panel3DCharacter &ch : scene.characters) {
        feedStr(ch.id);
        feedStr(ch.vrmFilePath);
        feedStr(ch.posePreset);
        feedStr(ch.handPoseLeft);
        feedStr(ch.handPoseRight);
        feedStr(ch.expressionPreset);
        feedNum(ch.expressionWeight);
        feedNum(ch.posX);
        feedNum(ch.posY);
        feedNum(ch.posZ);
        feedNum(ch.yawDeg);
        feedNum(ch.scale);
        feedStr(ch.vrmaFilePath);
        feedNum(ch.vrmaTimeSec);
        feedStr(ch.crowCharPath);
        feedStr(ch.hairTintHex);
        feedNum(ch.hairTintStrength);
        feedStr(ch.clothTintHex);
        feedNum(ch.clothTintStrength);
        feedStr(ch.skinTintHex);
        feedNum(ch.skinTintStrength);
        feedNum(ch.outlineWidthScale);
        for (const Panel3DBoneRotation &br : ch.boneRotations) {
            feedStr(br.boneName);
            feedNum(br.pitchDeg);
            feedNum(br.yawDeg);
            feedNum(br.rollDeg);
        }
    }
    return QString::fromLatin1(h.result().toHex());
}

Render3D::Camera3DParams Panel3DManager::toRenderCamera(const Panel3DCamera &cam)
{
    Render3D::Camera3DParams c;
    c.preset = cam.preset;
    c.yawDeg = static_cast<float>(cam.yawDeg);
    c.pitchDeg = static_cast<float>(cam.pitchDeg);
    c.distance = static_cast<float>(cam.distance);
    c.fovDeg = static_cast<float>(cam.fovDeg);
    c.targetOffset = QVector3D(
        static_cast<float>(cam.targetOffsetX),
        static_cast<float>(cam.targetOffsetY),
        static_cast<float>(cam.targetOffsetZ));
    return c;
}

Render3D::LtRenderParams Panel3DManager::toRenderLt(const PanelLtSettings &lt, int w, int h, bool bluePencilDraft)
{
    Render3D::LtRenderParams p;
    p.styleMode = static_cast<Render3D::LtStyleMode>(std::clamp(lt.styleMode, 0, 2));
    p.width = std::clamp(w, 64, 2048);
    p.height = std::clamp(h, 64, 2048);
    p.lightYawDeg = static_cast<float>(lt.lightYawDeg);
    p.lightPitchDeg = static_cast<float>(lt.lightPitchDeg);
    p.lineThickness = static_cast<float>(lt.lineThickness);
    p.depthEdgeThreshold = static_cast<float>(lt.depthEdgeThreshold);
    p.normalEdgeThreshold = static_cast<float>(lt.normalEdgeThreshold);
    p.toneBands = std::clamp(lt.toneBands, 2, 6);
    p.screentoneDensity = static_cast<float>(lt.screentoneDensity);
    p.screentonePitchPx = static_cast<float>(lt.screentonePitchPx);
    p.screentoneAngleDeg = static_cast<float>(lt.screentoneAngleDeg);
    p.invertOutline = lt.invertHullOutline;
    p.rimWhiteKnockout = lt.rimWhiteKnockout;
    p.depthFogStrength = static_cast<float>(lt.depthFogStrength);
    p.crosshatchStrength = static_cast<float>(lt.crosshatchStrength);
    p.shadowsEnabled = lt.shadowsEnabled;
    p.foreshorteningStrength = static_cast<float>(lt.foreshorteningStrength);
    p.speedlinesMode = std::clamp(lt.speedlinesMode, 0, 3);
    p.speedlinesStrength = static_cast<float>(lt.speedlinesStrength);
    p.enableFaceSdf = lt.enableFaceSdf;
    p.enableHairAngelRing = lt.enableHairAngelRing;
    p.backdropMode = std::clamp(lt.backdropMode, 0, 4);
    p.bluePencilDraft = bluePencilDraft;
    return p;
}

std::vector<Render3D::PosedCharacterInstance> Panel3DManager::toRenderInstances(
    const PanelScene3D &scene,
    Panel3DManager &mgr)
{
    std::vector<Render3D::PosedCharacterInstance> out;
    if (scene.characters.isEmpty()) {
        Render3D::PosedCharacterInstance defInst;
        defInst.model = mgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
        out.push_back(std::move(defInst));
        return out;
    }
    out.reserve(static_cast<size_t>(scene.characters.size()));
    for (const Panel3DCharacter &ch : scene.characters) {
        Render3D::PosedCharacterInstance inst;
        inst.model = mgr.loadOrGetModel(ch.vrmFilePath);
        inst.position = QVector3D(
            static_cast<float>(ch.posX),
            static_cast<float>(ch.posY),
            static_cast<float>(ch.posZ));
        inst.yawDeg = static_cast<float>(ch.yawDeg);
        inst.scale = static_cast<float>(std::clamp(ch.scale, 0.25, 4.0));
        inst.posePreset = ch.posePreset;
        inst.handPoseLeft = ch.handPoseLeft;
        inst.handPoseRight = ch.handPoseRight;
        inst.windEnabled = scene.windEnabled;
        inst.windStrength = static_cast<float>(scene.windStrength);
        inst.windAzimuthDeg = static_cast<float>(scene.windAzimuthDeg);
        inst.windGustPhase = static_cast<float>(scene.windGustPhase);
        inst.expressionPreset = ch.expressionPreset;
        inst.expressionWeight = static_cast<float>(ch.expressionWeight);

        if (!ch.vrmaFilePath.trimmed().isEmpty()) {
            const Render3D::VrmaClip *clip = mgr.loadOrGetVrma(ch.vrmaFilePath);
            if (clip && clip->valid) {
                const Render3D::VrmaSampledFrame frame = Render3D::VrmaLoader::sampleAtTime(
                    *clip,
                    static_cast<float>(ch.vrmaTimeSec));
                inst.vrmaBoneRotations = frame.normalizedBoneRotations;
                if (inst.expressionPreset.compare(QLatin1String("Neutral"), Qt::CaseInsensitive) == 0
                    && !frame.dominantExpression.isEmpty()
                    && frame.dominantExpressionWeight > 0.01f) {
                    inst.expressionPreset = frame.dominantExpression;
                    inst.expressionWeight = frame.dominantExpressionWeight;
                }
            }
        }

        auto applyHexTint = [](const QString &hex, qreal str, float dst[4]) {
            const QColor col(hex);
            if (col.isValid() && str > 0.001) {
                dst[0] = static_cast<float>(col.redF());
                dst[1] = static_cast<float>(col.greenF());
                dst[2] = static_cast<float>(col.blueF());
                dst[3] = static_cast<float>(std::clamp(str, 0.0, 1.0));
            }
        };
        applyHexTint(ch.hairTintHex, ch.hairTintStrength, inst.lookOverrides.hairTint);
        applyHexTint(ch.clothTintHex, ch.clothTintStrength, inst.lookOverrides.clothTint);
        applyHexTint(ch.skinTintHex, ch.skinTintStrength, inst.lookOverrides.skinTint);
        inst.lookOverrides.outlineWidthScale = static_cast<float>(std::clamp(ch.outlineWidthScale, 0.4, 2.5));
        inst.lookOverrides.enabled = (ch.hairTintStrength > 0.001
            || ch.clothTintStrength > 0.001
            || ch.skinTintStrength > 0.001
            || std::abs(ch.outlineWidthScale - 1.0) > 0.01);

        for (const Panel3DBoneRotation &br : ch.boneRotations) {
            Render3D::PoseBoneRotation r;
            r.boneName = br.boneName;
            r.pitchDeg = static_cast<float>(br.pitchDeg);
            r.yawDeg = static_cast<float>(br.yawDeg);
            r.rollDeg = static_cast<float>(br.rollDeg);
            inst.boneOverrides.append(r);
        }
        out.push_back(std::move(inst));
    }
    return out;
}

Render3D::LtRenderOutput Panel3DManager::renderPanelScene(
    const PanelScene3D &scene,
    int widthPx,
    int heightPx,
    bool forExport)
{
    Render3D::LtRenderOutput out;
    if (!scene.enabled) {
        return out;
    }

    const int maxDim = forExport ? 2048 : 960;
    const int rw = std::clamp(widthPx, 64, maxDim);
    const int rh = std::clamp(heightPx, 64, maxDim);
    const bool useBluePencil = !forExport && scene.bluePencilDraftMode;

    if (scene.renderState == PanelRenderState::Baked && !scene.bakedCompositeBlobPath.isEmpty()) {
        const QImage comp = loadBlobImage(scene.bakedCompositeBlobPath);
        if (!comp.isNull()) {
            out.success = true;
            out.compositePreview = comp;
            out.inkLayer = loadBlobImage(scene.bakedInkBlobPath);
            out.toneLayer = loadBlobImage(scene.bakedToneBlobPath);
            return out;
        }
    }

    const QString cacheKey = QStringLiteral("%1|%2x%3|bp=%4")
                                 .arg(computeSceneHash(scene))
                                 .arg(rw)
                                 .arg(rh)
                                 .arg(useBluePencil ? 1 : 0);
    if (m_renderCache.contains(cacheKey)) {
        auto it = std::find(m_renderLru.begin(), m_renderLru.end(), cacheKey);
        if (it != m_renderLru.end()) {
            m_renderLru.erase(it);
        }
        m_renderLru.push_back(cacheKey);
        return m_renderCache[cacheKey];
    }

    if (!ensureInitialized(false)) {
        out.errorMessage = QStringLiteral("Direct3D 11 backend unavailable.");
        return out;
    }

    const std::vector<Render3D::PosedCharacterInstance> instances = toRenderInstances(scene, *this);
    const Render3D::Camera3DParams cam = Panel3DManager::toRenderCamera(scene.camera);
    const Render3D::LtRenderParams lt = Panel3DManager::toRenderLt(scene.lt, rw, rh, useBluePencil);
    out = m_renderer.renderScene(instances, cam, lt);

    if (out.success) {
        while (m_renderLru.size() >= kMaxRenderCache) {
            const QString evict = m_renderLru.front();
            m_renderLru.pop_front();
            m_renderCache.remove(evict);
        }
        m_renderLru.push_back(cacheKey);
        m_renderCache.insert(cacheKey, out);
    }
    return out;
}

bool Panel3DManager::bakePanelToBlobs(
    PanelScene3D &scene,
    int exportWidthPx,
    int exportHeightPx,
    QString *errorOut)
{
    if (!ensureInitialized(false)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Direct3D 11 device could not be initialized.");
        }
        return false;
    }

    PanelScene3D liveCopy = scene;
    liveCopy.renderState = PanelRenderState::Live;
    liveCopy.bluePencilDraftMode = false;

    const int bw = std::clamp(exportWidthPx, 256, 2048);
    const int bh = std::clamp(exportHeightPx, 256, 2048);
    const std::vector<Render3D::PosedCharacterInstance> instances = toRenderInstances(liveCopy, *this);
    const Render3D::LtRenderOutput rendered = m_renderer.renderScene(
        instances,
        Panel3DManager::toRenderCamera(liveCopy.camera),
        Panel3DManager::toRenderLt(liveCopy.lt, bw, bh, false));

    if (!rendered.success || rendered.compositePreview.isNull()) {
        if (errorOut) {
            *errorOut = rendered.errorMessage.isEmpty()
                ? QStringLiteral("Failed to render panel 3D LT layers for baking.")
                : rendered.errorMessage;
        }
        return false;
    }

    const QString blobsDir = m_blobsRoot.isEmpty() ? QDir::temp().filePath(QStringLiteral("crow_studio_blobs")) : m_blobsRoot;
    QDir().mkpath(blobsDir);

    const QString hash = computeSceneHash(liveCopy);
    const QString shortHash = hash.left(12);
    const QString inkName = QStringLiteral("lt_%1_ink.png").arg(shortHash);
    const QString toneName = QStringLiteral("lt_%1_tone.png").arg(shortHash);
    const QString compName = QStringLiteral("lt_%1_comp.png").arg(shortHash);

    const QString inkPath = QDir(blobsDir).filePath(inkName);
    const QString tonePath = QDir(blobsDir).filePath(toneName);
    const QString compPath = QDir(blobsDir).filePath(compName);

    if (!Render3D::WicImageCodec::savePng(rendered.inkLayer, inkPath, errorOut)
        || !Render3D::WicImageCodec::savePng(rendered.toneLayer, tonePath, errorOut)
        || !Render3D::WicImageCodec::savePng(rendered.compositePreview, compPath, errorOut)) {
        if (errorOut && errorOut->isEmpty()) {
            *errorOut = QStringLiteral("Failed to save baked LT PNG files into %1").arg(blobsDir);
        }
        return false;
    }

    scene.renderState = PanelRenderState::Baked;
    scene.bluePencilDraftMode = false;
    scene.bakedInkBlobPath = inkName;
    scene.bakedToneBlobPath = toneName;
    scene.bakedCompositeBlobPath = compName;
    scene.bakedSceneHash = hash;
    scene.aiProvenanceTag.clear();
    return true;
}

bool Panel3DManager::bakeCustomCompositeToBlobs(
    PanelScene3D &scene,
    const QImage &customComposite,
    const QString &aiProvenanceTag,
    QString *errorOut)
{
    if (!scene.enabled || customComposite.isNull()) {
        if (errorOut) *errorOut = QStringLiteral("Cannot bake AI composite into an inactive 3D panel or null image.");
        return false;
    }
    const QString blobsDir = m_blobsRoot.isEmpty() ? QDir::temp().filePath(QStringLiteral("crow_studio_blobs")) : m_blobsRoot;
    QDir().mkpath(blobsDir);

    const QString hash = computeSceneHash(scene);
    const QString compName = QStringLiteral("ai_%1_comp.png").arg(hash.left(12));
    const QString compPath = QDir(blobsDir).filePath(compName);
    if (!Render3D::WicImageCodec::savePng(customComposite, compPath, errorOut)) {
        return false;
    }
    scene.renderState = PanelRenderState::Baked;
    scene.bluePencilDraftMode = false;
    scene.bakedCompositeBlobPath = compName;
    scene.bakedSceneHash = hash;
    scene.aiProvenanceTag = aiProvenanceTag;
    return true;
}

QImage Panel3DManager::loadBlobImage(const QString &blobPath) const
{
    if (blobPath.trimmed().isEmpty()) {
        return {};
    }
    QFileInfo fi(blobPath);
    if (fi.isAbsolute() && fi.exists()) {
        return Render3D::WicImageCodec::loadFromFile(fi.absoluteFilePath());
    }
    if (!m_blobsRoot.isEmpty()) {
        const QString resolved = QDir(m_blobsRoot).filePath(blobPath);
        if (QFileInfo::exists(resolved)) {
            return Render3D::WicImageCodec::loadFromFile(resolved);
        }
    }
    return {};
}

bool Panel3DManager::returnPanelToLive(PanelScene3D &scene)
{
    if (!scene.enabled) {
        return false;
    }
    scene.renderState = PanelRenderState::Live;
    scene.aiProvenanceTag.clear();
    return true;
}

void Panel3DManager::clearRenderCache()
{
    m_renderCache.clear();
    m_renderLru.clear();
}
