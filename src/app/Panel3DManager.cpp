#include "Panel3DManager.h"
#include <QSaveFile>
#include "../render3d/AnimeCharacterBuilder.h"
#include "../render3d/GlbVrmLoader.h"
#include "../render3d/NormalizedBoneRig.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/StagePropFactory.h"
#include "../render3d/WicImageCodec.h"

#include <QMatrix3x3>

#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QUrl>
#include <algorithm>

namespace
{

constexpr size_t kMaxModelCache = 12;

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

std::shared_ptr<const Render3D::VrmModel> Panel3DManager::loadOrGetModelShared(const QString &vrmFilePath)
{
    auto ensureMannequin = [this]() -> std::shared_ptr<const Render3D::VrmModel> {
        if (!m_builtinMannequin) {
            m_builtinMannequin = std::make_shared<Render3D::VrmModel>(Render3D::GlbVrmLoader::createProceduralMannequin());
        }
        return m_builtinMannequin;
    };

    const QString trimmed = vrmFilePath.trimmed();
    if (trimmed.isEmpty() || trimmed.compare(QLatin1String("builtin://mannequin"), Qt::CaseInsensitive) == 0) {
        return ensureMannequin();
    }

    if (trimmed.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
        const QString propKey = trimmed.mid(QStringLiteral("builtin://prop/").length()).trimmed().toLower();
        const QString cacheKey = QStringLiteral("builtin://prop/") + propKey;
        if (!m_modelCache.contains(cacheKey)) {
            auto prop = std::make_shared<Render3D::VrmModel>(Render3D::StagePropFactory::createProp(propKey));
            m_modelCache.insert(cacheKey, prop);
        }
        return m_modelCache.value(cacheKey);
    }

    if (trimmed.startsWith(QLatin1String("builtin://set/"), Qt::CaseInsensitive)) {
        const QString setKey = trimmed.mid(QStringLiteral("builtin://set/").length()).trimmed().toLower();
        const QString cacheKey = QStringLiteral("builtin://set/") + setKey;
        if (!m_modelCache.contains(cacheKey)) {
            auto setModel = std::make_shared<Render3D::VrmModel>(Render3D::StagePropFactory::createStageSet(setKey));
            m_modelCache.insert(cacheKey, setModel);
        }
        return m_modelCache.value(cacheKey);
    }

    if (Render3D::AnimeCharacterBuilder::isAnimeBuiltinUri(trimmed)) {
        const QString cacheKey = trimmed;
        if (m_modelCache.contains(cacheKey)) {
            auto it = std::find(m_modelLru.begin(), m_modelLru.end(), cacheKey);
            if (it != m_modelLru.end()) m_modelLru.erase(it);
            m_modelLru.push_back(cacheKey);
            return m_modelCache.value(cacheKey);
        }
        auto built = std::make_shared<Render3D::VrmModel>(Render3D::AnimeCharacterBuilder::buildFromUri(trimmed));
        while (m_modelLru.size() >= kMaxModelCache) {
            const QString evictPath = m_modelLru.front();
            m_modelLru.pop_front();
            if (auto oldPtr = m_modelCache.take(evictPath)) {
                m_renderer.evictModelFromGpuCache(oldPtr->contentSha256);
            }
        }
        m_modelCache.insert(cacheKey, built);
        m_modelLru.push_back(cacheKey);
        return built;
    }

    const QString normKey = QFileInfo(trimmed).absoluteFilePath();
    if (m_modelCache.contains(normKey)) {
        auto it = std::find(m_modelLru.begin(), m_modelLru.end(), normKey);
        if (it != m_modelLru.end()) {
            m_modelLru.erase(it);
        }
        m_modelLru.push_back(normKey);
        return m_modelCache.value(normKey);
    }

    auto loaded = std::make_shared<Render3D::VrmModel>(Render3D::GlbVrmLoader::loadFromFile(trimmed));
    if (!loaded->valid) {
        return ensureMannequin();
    }

    while (m_modelLru.size() >= kMaxModelCache) {
        const QString evictPath = m_modelLru.front();
        m_modelLru.pop_front();
        if (auto oldPtr = m_modelCache.take(evictPath)) {
            m_renderer.evictModelFromGpuCache(oldPtr->contentSha256);
        }
    }

    m_modelCache.insert(normKey, loaded);
    m_modelLru.push_back(normKey);
    return loaded;
}

const Render3D::VrmModel *Panel3DManager::loadOrGetModel(const QString &vrmFilePath)
{
    return loadOrGetModelShared(vrmFilePath).get();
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
    const QString trimmed = vrmFilePath.trimmed();
    QString key = trimmed.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)
        ? (QStringLiteral("builtin://prop/") + trimmed.mid(QStringLiteral("builtin://prop/").length()).trimmed().toLower())
        : (trimmed.startsWith(QLatin1String("builtin://set/"), Qt::CaseInsensitive)
            ? (QStringLiteral("builtin://set/") + trimmed.mid(QStringLiteral("builtin://set/").length()).trimmed().toLower())
            : (trimmed.startsWith(QLatin1String("builtin://anime/"), Qt::CaseInsensitive)
                ? trimmed
                : QFileInfo(trimmed).absoluteFilePath()));
    if (auto oldPtr = m_modelCache.take(key)) {
        m_renderer.evictModelFromGpuCache(oldPtr->contentSha256);
    }
    auto it = std::find(m_modelLru.begin(), m_modelLru.end(), key);
    if (it != m_modelLru.end()) {
        m_modelLru.erase(it);
    }
    clearRenderCache();
}

bool Panel3DManager::isBakeStale(const PanelScene3D &scene)
{
    return scene.enabled
        && scene.renderState == PanelRenderState::Baked
        && !scene.bakedSceneHash.isEmpty()
        && scene.bakedSceneHash != computeSceneHash(scene);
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
    feedNum(scene.camera.rollDeg);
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
    feedStr(scene.lt.speedlinesFocusBone);
    feedNum(scene.lt.ssaa2x ? 1.0 : 0.0);
    feedNum(scene.lt.betaNuriThreshold);
    feedNum(scene.lt.weatherMode);
    feedNum(scene.lt.enableStudioAo ? 1.0 : 0.0);
    feedNum(scene.lt.inkWeightModulation);
    feedNum(scene.lt.enableJoltPhysics ? 1.0 : 0.0);
    feedNum(scene.lt.enableAnimeNprV5 ? 1.0 : 0.0);
    feedNum(scene.lt.enableDualQuatSkinning ? 1.0 : 0.0);
    feedNum(scene.windEnabled ? 1.0 : 0.0);
    feedNum(scene.windStrength);
    feedNum(scene.windAzimuthDeg);
    feedNum(scene.windGustPhase);

    for (const Panel3DCharacter &ch : scene.characters) {
        feedStr(ch.id);
        feedStr(ch.vrmFilePath);
        feedStr(ch.characterVersionTag);
        feedStr(ch.posePreset);
        feedStr(ch.handPoseLeft);
        feedStr(ch.handPoseRight);
        feedStr(ch.expressionPreset);
        feedNum(ch.expressionWeight);
        for (auto it = ch.expressionWeights.cbegin(); it != ch.expressionWeights.cend(); ++it) {
            feedStr(it.key());
            feedNum(it.value());
        }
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
        for (auto it = ch.boneQuaternions.cbegin(); it != ch.boneQuaternions.cend(); ++it) {
            const QQuaternion q = it.value().normalized();
            feedStr(it.key());
            feedNum(q.scalar()); feedNum(q.x()); feedNum(q.y()); feedNum(q.z());
        }
        for (auto it = ch.ikTargets.cbegin(); it != ch.ikTargets.cend(); ++it) {
            feedStr(it.key());
            feedNum(it.value().x()); feedNum(it.value().y()); feedNum(it.value().z());
        }
        feedNum(ch.pinFeetToFloor ? 1.0 : 0.0);
        feedNum(ch.enableHeadLookAt ? 1.0 : 0.0);
        if (ch.enableHeadLookAt) {
            feedNum(ch.lookAtX);
            feedNum(ch.lookAtY);
            feedNum(ch.lookAtZ);
        }
    }

    for (const StagePropItem &p : scene.props) {
        feedStr(p.id);
        feedStr(p.propKey);
        feedStr(p.characterId);
        feedStr(p.socketBone);
        feedNum(p.gripOffset.x()); feedNum(p.gripOffset.y()); feedNum(p.gripOffset.z());
        feedNum(p.worldPos.x()); feedNum(p.worldPos.y()); feedNum(p.worldPos.z());
        feedNum(p.yawDeg); feedNum(p.pitchDeg); feedNum(p.rollDeg);
        feedNum(p.scale);
        feedNum(p.floorSnap ? 1.0 : 0.0);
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
    c.rollDeg = static_cast<float>(cam.rollDeg);
    return c;
}

Render3D::LtRenderParams Panel3DManager::toRenderLt(const PanelLtSettings &lt, int w, int h, bool bluePencilDraft)
{
    Render3D::LtRenderParams p;
    p.styleMode = static_cast<Render3D::LtStyleMode>(std::clamp(lt.styleMode, 0, 2));
    p.width = std::clamp(w, 64, 4096);
    p.height = std::clamp(h, 64, 4096);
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
    p.speedlinesFocusBone = lt.speedlinesFocusBone.isEmpty() ? QStringLiteral("head") : lt.speedlinesFocusBone;
    p.enableFaceSdf = lt.enableFaceSdf;
    p.enableHairAngelRing = lt.enableHairAngelRing;
    p.backdropMode = std::clamp(lt.backdropMode, 0, 4);
    p.ssaa2x = lt.ssaa2x;
    p.betaNuriThreshold = static_cast<float>(std::clamp(lt.betaNuriThreshold, 0.08, 0.42));
    p.weatherMode = std::clamp(lt.weatherMode, 0, 4);
    p.enableStudioAo = lt.enableStudioAo;
    p.inkWeightModulation = static_cast<float>(std::clamp(lt.inkWeightModulation, 0.0, 1.0));
    p.enableAnimeNprV5 = lt.enableAnimeNprV5;
    p.enableDualQuatSkinning = lt.enableDualQuatSkinning;
    p.bluePencilDraft = bluePencilDraft;
    return p;
}

QString Panel3DManager::resolvePropModelUri(const QString &propKey, const QString &blobsRoot)
{
    const QString trimmed = propKey.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QString lower = trimmed.toLower();
    if (lower.startsWith(QLatin1String("builtin://prop/"))) {
        return QStringLiteral("builtin://prop/") + lower.mid(QStringLiteral("builtin://prop/").length());
    }
    if (lower.startsWith(QLatin1String("builtin://set/"))) {
        return QStringLiteral("builtin://set/") + lower.mid(QStringLiteral("builtin://set/").length());
    }
    if (lower.startsWith(QLatin1String("builtin://anime/"))
        || lower == QLatin1String("builtin://mannequin")) {
        return trimmed;
    }
    if (lower.startsWith(QLatin1String("set/"))) {
        return QStringLiteral("builtin://set/") + lower.mid(4);
    }
    if (lower.startsWith(QLatin1String("file://"))) {
        const QString local = QUrl(trimmed).toLocalFile();
        return local.isEmpty() ? trimmed : QFileInfo(local).absoluteFilePath();
    }
    if ((lower.startsWith(QLatin1String("blobs/")) || lower.startsWith(QLatin1String("blobs\\")))
        && !blobsRoot.isEmpty()) {
        const QString relTail = trimmed.mid(6);
        const QString cand1 = QDir(blobsRoot).filePath(relTail);
        if (QFileInfo::exists(cand1)) {
            return QFileInfo(cand1).absoluteFilePath();
        }
        const QString cand2 = QDir(blobsRoot).filePath(trimmed);
        if (QFileInfo::exists(cand2)) {
            return QFileInfo(cand2).absoluteFilePath();
        }
        return QFileInfo(cand1).absoluteFilePath();
    }
    const bool hasModelExt = lower.endsWith(QLatin1String(".glb"))
        || lower.endsWith(QLatin1String(".gltf"))
        || lower.endsWith(QLatin1String(".vrm"));
    const QFileInfo fi(trimmed);
    if (hasModelExt || fi.isAbsolute() || fi.exists()) {
        return fi.absoluteFilePath();
    }
    return QStringLiteral("builtin://prop/") + lower;
}

double Panel3DManager::recommendedPropScaleForModel(const Render3D::VrmModel &model, double targetMaxExtentMeters)
{
    const QVector3D ext = model.boundsMax - model.boundsMin;
    const double maxExtent = static_cast<double>(std::max({ext.x(), ext.y(), ext.z()}));
    if (!std::isfinite(maxExtent) || maxExtent <= 1.0e-4) {
        return 1.0;
    }
    const double target = std::max(0.05, targetMaxExtentMeters);
    return std::clamp(target / maxExtent, 0.05, 10.0);
}

std::vector<Render3D::PosedCharacterInstance> Panel3DManager::toRenderInstances(
    const PanelScene3D &scene,
    Panel3DManager &mgr)
{
    std::vector<Render3D::PosedCharacterInstance> out;
    if (scene.characters.isEmpty() && scene.props.isEmpty()) {
        Render3D::PosedCharacterInstance defInst;
        defInst.modelOwner = mgr.loadOrGetModelShared(QStringLiteral("builtin://mannequin"));
        defInst.model = defInst.modelOwner.get();
        out.push_back(std::move(defInst));
    }
    out.reserve(static_cast<size_t>(out.size() + scene.characters.size()));
    int charIdxCounter = 0;
    for (const Panel3DCharacter &ch : scene.characters) {
        Render3D::PosedCharacterInstance inst;
        const QString baseSimId = ch.id.isEmpty() ? QStringLiteral("char-slot-%1").arg(charIdxCounter) : ch.id;
        inst.springSimKey = QStringLiteral("%1|%2").arg(scene.bakedCompositeBlobPath, baseSimId);
        ++charIdxCounter;
        inst.modelOwner = mgr.loadOrGetModelShared(ch.vrmFilePath);
        inst.model = inst.modelOwner.get();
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
        inst.enableJoltPhysics = scene.lt.enableJoltPhysics;
        inst.expressionPreset = ch.expressionPreset;
        inst.expressionWeight = static_cast<float>(ch.expressionWeight);
        inst.ikTargets = ch.ikTargets;
        inst.pinFeetToFloor = ch.pinFeetToFloor;
        inst.enableHeadLookAt = ch.enableHeadLookAt;
        inst.headLookAtWorld = QVector3D(
            static_cast<float>(ch.lookAtX),
            static_cast<float>(ch.lookAtY),
            static_cast<float>(ch.lookAtZ));
        for (auto it = ch.expressionWeights.cbegin(); it != ch.expressionWeights.cend(); ++it) {
            inst.expressionWeights.insert(it.key(), static_cast<float>(it.value()));
        }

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
        inst.quatBoneOverrides = ch.boneQuaternions;
        out.push_back(std::move(inst));
    }

    /* Append structured multi-prop StagePropItem instances (floor-snapped or bone-socket attached). */
    if (!scene.props.isEmpty()) {
        const size_t characterCount = out.size();
        std::vector<Render3D::EvaluatedCharacter> charEvals(characterCount);
        std::vector<bool> charEvalReady(characterCount, false);
        auto evalForChar = [&](size_t idx) -> const Render3D::EvaluatedCharacter & {
            if (!charEvalReady[idx]) {
                charEvals[idx] = Render3D::PoseEngine::evaluateCharacter(out[idx]);
                charEvalReady[idx] = true;
            }
            return charEvals[idx];
        };
        auto matToQuat = [](const QMatrix4x4 &m) -> QQuaternion {
            QVector3D x = m.column(0).toVector3D().normalized();
            QVector3D y = m.column(1).toVector3D();
            y = (y - x * QVector3D::dotProduct(x, y)).normalized();
            const QVector3D z = QVector3D::crossProduct(x, y).normalized();
            QMatrix3x3 r;
            r(0, 0) = x.x(); r(1, 0) = x.y(); r(2, 0) = x.z(); r(0, 1) = y.x(); r(1, 1) = y.y(); r(2, 1) = y.z();
            r(0, 2) = z.x(); r(1, 2) = z.y(); r(2, 2) = z.z();
            return QQuaternion::fromRotationMatrix(r).normalized();
        };

        for (const StagePropItem &p : scene.props) {
            const QString rawKey = p.propKey.trimmed();
            if (rawKey.isEmpty()) continue;
            const QString keyLower = rawKey.toLower();
            const QString uri = Panel3DManager::resolvePropModelUri(rawKey, mgr.projectBlobsRoot());
            if (uri.isEmpty()) continue;
            const bool isBuiltinUri = uri.startsWith(QLatin1String("builtin://"), Qt::CaseInsensitive);
            if (!isBuiltinUri && !QFileInfo::exists(uri)) {
                continue;
            }
            Render3D::PosedCharacterInstance inst;
            inst.modelOwner = mgr.loadOrGetModelShared(uri);
            inst.model = inst.modelOwner.get();
            if (!inst.model || !inst.model->valid) continue;
            const float sc = static_cast<float>(std::clamp(p.scale, 0.05, 20.0));
            inst.scale = sc;

            const QString socket = p.socketBone.trimmed().toLower();
            if (socket.isEmpty() || socket == QLatin1String("floor")) {
                const bool isArchSet = keyLower.startsWith(QLatin1String("set/"))
                    || keyLower.startsWith(QLatin1String("builtin://set/"));
                const float baseY = static_cast<float>(p.worldPos.y());
                /* Architectural stage sets author their walking deck at y=0 (sub-deck slabs & distant towers dip below y=0). */
                const float yPos = (p.floorSnap && !isArchSet) ? (baseY - inst.model->boundsMin.y() * sc) : baseY;
                inst.position = QVector3D(static_cast<float>(p.worldPos.x()), yPos, static_cast<float>(p.worldPos.z()));
                inst.yawDeg = static_cast<float>(p.yawDeg);
                inst.localRotationOffset = QQuaternion::fromEulerAngles(
                    static_cast<float>(p.pitchDeg), 0.0f, static_cast<float>(p.rollDeg));
            } else {
                size_t targetIdx = 0;
                if (!p.characterId.isEmpty()) {
                    for (size_t i = 0; i < characterCount; ++i) {
                        const int sIdx = static_cast<int>(i) < scene.characters.size() ? static_cast<int>(i) : -1;
                        if (sIdx >= 0 && scene.characters[sIdx].id == p.characterId) {
                            targetIdx = i;
                            break;
                        }
                    }
                }
                if (characterCount == 0) continue;

                QString boneCanon = Render3D::NormalizedBoneRig::canonicalBoneName(p.socketBone);
                int nodeIdx = -1;
                const Render3D::EvaluatedCharacter &ev = evalForChar(targetIdx);
                const auto &map = inst.model && out[targetIdx].model
                    ? out[targetIdx].model->humanoid.boneNameToNodeIndex : QMap<QString, int>{};
                if (boneCanon == QLatin1String("back")) {
                    for (const char *cand : {"upperChest", "chest", "spine"}) {
                        nodeIdx = map.value(QString::fromLatin1(cand), -1);
                        if (nodeIdx >= 0) { boneCanon = QString::fromLatin1(cand); break; }
                    }
                } else {
                    nodeIdx = map.value(boneCanon, -1);
                }

                QVector3D grip = p.gripOffset;
                if (p.gripOffset.isNull()) {
                    if (socket == QLatin1String("back")) grip = QVector3D(0.0f, 0.0f, -0.14f);
                    else if (socket == QLatin1String("head")) grip = QVector3D(0.0f, 0.16f, 0.0f);
                }

                const QQuaternion propLocalEuler = QQuaternion::fromEulerAngles(
                    static_cast<float>(p.pitchDeg), static_cast<float>(p.yawDeg), static_cast<float>(p.rollDeg));
                if (nodeIdx >= 0 && static_cast<size_t>(nodeIdx) < ev.nodeWorldMatrices.size()) {
                    const QMatrix4x4 &bm = ev.nodeWorldMatrices[static_cast<size_t>(nodeIdx)];
                    inst.position = bm.map(grip);
                    inst.localRotationOffset = (matToQuat(bm) * propLocalEuler).normalized();
                } else {
                    const QVector3D baseP = out[targetIdx].position;
                    inst.position = baseP + grip;
                    inst.localRotationOffset = QQuaternion::fromAxisAndAngle(QVector3D(0, 1, 0), out[targetIdx].yawDeg) * propLocalEuler;
                }
            }
            out.push_back(std::move(inst));
        }
    }
    return out;
}

QList<ProjectedHeadBox> Panel3DManager::projectCharacterHeadBoxes(
    const PanelScene3D &scene,
    int widthPx,
    int heightPx,
    Panel3DManager &mgr)
{
    QList<ProjectedHeadBox> boxes;
    if (!scene.enabled || scene.characters.isEmpty()) {
        return boxes;
    }
    const std::vector<Render3D::PosedCharacterInstance> instances = toRenderInstances(scene, mgr);
    if (instances.empty()) {
        return boxes;
    }
    const Render3D::Camera3DParams cam = toRenderCamera(scene.camera);
    const float aspect = static_cast<float>(qMax(1, widthPx)) / static_cast<float>(qMax(1, heightPx));
    const Render3D::CameraMatrices camMat = Render3D::PoseEngine::computeCameraMatrices(instances, cam, aspect);

    auto projectUv = [&](const QVector3D &wp, double &outU, double &outV) -> bool {
        const QVector4D clip = camMat.viewProj * QVector4D(wp, 1.0f);
        if (clip.w() <= 1e-4f) return false;
        const float ndcX = clip.x() / clip.w();
        const float ndcY = clip.y() / clip.w();
        outU = static_cast<double>(ndcX * 0.5f + 0.5f);
        outV = static_cast<double>(0.5f - ndcY * 0.5f);
        return true;
    };

    const int charCount = std::min(static_cast<int>(scene.characters.size()), static_cast<int>(instances.size()));
    for (int ci = 0; ci < charCount; ++ci) {
        const Panel3DCharacter &ch = scene.characters[ci];
        if (ch.vrmFilePath.startsWith(QLatin1String("builtin://prop/"), Qt::CaseInsensitive)) {
            continue;
        }
        const Render3D::PosedCharacterInstance &inst = instances[static_cast<size_t>(ci)];
        if (!inst.model || !inst.model->valid) {
            continue;
        }
        const Render3D::EvaluatedCharacter ev = Render3D::PoseEngine::evaluateCharacter(inst, nullptr);
        const float s = std::clamp(inst.scale, 0.25f, 4.0f);
        const float r = 0.12f * s;
        const QVector3D h = ev.headWorldPos + QVector3D(0.0f, 0.10f * s, 0.0f);
        const QVector3D pts[7] = {
            h,
            h + QVector3D(-r, 0.0f, 0.0f),
            h + QVector3D( r, 0.0f, 0.0f),
            h + QVector3D(0.0f, -0.13f * s, 0.0f),
            h + QVector3D(0.0f,  0.13f * s, 0.0f),
            h + QVector3D(0.0f, 0.0f, -r),
            h + QVector3D(0.0f, 0.0f,  r)
        };
        double uMin = 1e9, uMax = -1e9, vMin = 1e9, vMax = -1e9;
        int validPts = 0;
        for (const QVector3D &wp : pts) {
            double u = 0.0, v = 0.0;
            if (projectUv(wp, u, v)) {
                uMin = std::min(uMin, u);
                uMax = std::max(uMax, u);
                vMin = std::min(vMin, v);
                vMax = std::max(vMax, v);
                ++validPts;
            }
        }
        if (validPts < 4) continue;
        const double cu = (uMin + uMax) * 0.5;
        const double cv = (vMin + vMax) * 0.5;
        const double bw = uMax - uMin;
        const double bh = vMax - vMin;
        const bool isVisible = (cu >= 0.03 && cu <= 0.97 && cv >= 0.03 && cv <= 0.97 && bw > 0.01 && bh > 0.01);
        if (!isVisible) continue;

        ProjectedHeadBox hb;
        hb.characterId = ch.id;
        hb.displayName = ch.displayName;
        hb.characterIndex = ci;
        hb.normalizedRect = QRectF(
            std::clamp(uMin, 0.0, 1.0),
            std::clamp(vMin, 0.0, 1.0),
            std::clamp(uMax, 0.0, 1.0) - std::clamp(uMin, 0.0, 1.0),
            std::clamp(vMax, 0.0, 1.0) - std::clamp(vMin, 0.0, 1.0));
        hb.centerX = cu;
        hb.centerY = cv;
        hb.visible = true;
        boxes.append(hb);
    }
    std::sort(boxes.begin(), boxes.end(), [](const ProjectedHeadBox &a, const ProjectedHeadBox &b) {
        return a.centerX < b.centerX;
    });
    return boxes;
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

    const int maxDim = forExport ? 4096 : 960;
    const int rw = std::clamp(widthPx, 64, maxDim);
    const int rh = std::clamp(heightPx, 64, maxDim);
    const bool useBluePencil = !forExport && scene.bluePencilDraftMode;

    if (scene.renderState == PanelRenderState::Baked) {
        const QImage comp = !scene.bakedCompositeBlobPath.isEmpty() ? loadBlobImage(scene.bakedCompositeBlobPath) : QImage();
        const QImage ink = !scene.bakedInkBlobPath.isEmpty() ? loadBlobImage(scene.bakedInkBlobPath) : QImage();
        const QImage tone = !scene.bakedToneBlobPath.isEmpty() ? loadBlobImage(scene.bakedToneBlobPath) : QImage();
        const bool compOk = scene.bakedCompositeBlobPath.isEmpty() || !comp.isNull();
        const bool inkOk = scene.bakedInkBlobPath.isEmpty() || !ink.isNull();
        const bool toneOk = scene.bakedToneBlobPath.isEmpty() || !tone.isNull();
        if (!compOk || !inkOk || !toneOk || (comp.isNull() && ink.isNull() && tone.isNull())) {
            out.success = false;
            out.errorMessage = QStringLiteral("Baked blob missing, unreadable, or unset; refusing silent live-3D substitution.");
            return out;
        }
        out.success = true;
        out.compositePreview = comp.isNull() ? (tone.isNull() ? ink : tone) : comp;
        out.inkLayer = ink;
        out.toneLayer = tone.isNull() ? (ink.isNull() ? comp : QImage()) : tone;
        return out;
    }

    /* Interactive wind-enabled Live scenes must step persistent SpringBone every frame, never serve stale image cache. */
    const bool bypassImageCache = (!forExport && scene.windEnabled);
    const QString cacheKey = QStringLiteral("%1|%2x%3|bp=%4")
                                 .arg(computeSceneHash(scene))
                                 .arg(rw)
                                 .arg(rh)
                                 .arg(useBluePencil ? 1 : 0);
    if (!bypassImageCache && m_renderCache.contains(cacheKey)) {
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
    out = m_renderer.renderScene(instances, cam, lt, forExport ? nullptr : &m_liveSpringCache);

    if (out.success && !bypassImageCache) {
        const qint64 entryBytes = estimateRenderOutputBytes(out);
        if (entryBytes <= m_renderCacheBudgetBytes) {
            if (m_renderCache.contains(cacheKey)) {
                m_renderCacheBytes -= m_renderEntryBytes.take(cacheKey);
                auto it = std::find(m_renderLru.begin(), m_renderLru.end(), cacheKey);
                if (it != m_renderLru.end()) m_renderLru.erase(it);
            }
            m_renderLru.push_back(cacheKey);
            m_renderCache.insert(cacheKey, out);
            m_renderEntryBytes.insert(cacheKey, entryBytes);
            m_renderCacheBytes += entryBytes;
            enforceRenderCacheBudget();
        }
    }
    return out;
}

Render3D::LtRenderOutput Panel3DManager::renderPanelConditioning(
    const PanelScene3D &scene,
    int widthPx,
    int heightPx)
{
    Render3D::LtRenderOutput out;
    if (!scene.enabled) {
        out.errorMessage = QStringLiteral("3D stage is not enabled on this panel.");
        return out;
    }
    if (!ensureInitialized(false)) {
        out.errorMessage = QStringLiteral("Direct3D 11 backend unavailable.");
        return out;
    }
    const int rw = std::clamp(widthPx, 64, 2048);
    const int rh = std::clamp(heightPx, 64, 2048);
    const std::vector<Render3D::PosedCharacterInstance> instances = toRenderInstances(scene, *this);
    const Render3D::Camera3DParams cam = Panel3DManager::toRenderCamera(scene.camera);
    Render3D::LtRenderParams lt = Panel3DManager::toRenderLt(scene.lt, rw, rh, false);
    lt.ssaa2x = true;
    lt.captureConditioningPasses = true;
    return m_renderer.renderScene(instances, cam, lt, nullptr);
}

QString Panel3DManager::writeContentAddressedPng(const QString &blobsDir, const QImage &image, QString *errorOut)
{
    QByteArray pngBytes;
    if (!Render3D::WicImageCodec::encodePng(image, &pngBytes, errorOut)) {
        return QString();
    }
    const QString hex = QString::fromLatin1(QCryptographicHash::hash(pngBytes, QCryptographicHash::Sha256).toHex());
    const QString name = hex + QStringLiteral(".png");
    QDir().mkpath(blobsDir);
    const QString fullPath = QDir(blobsDir).filePath(name);
    if (!QFileInfo::exists(fullPath)) {
        QSaveFile out(fullPath);
        if (!out.open(QIODevice::WriteOnly) || out.write(pngBytes) != pngBytes.size() || !out.commit()) {
            if (errorOut) *errorOut = QStringLiteral("Failed writing content-addressed blob %1.").arg(fullPath);
            return QString();
        }
    }
    return name;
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

    const int bw = std::clamp(exportWidthPx, 256, 4096);
    const int bh = std::clamp(exportHeightPx, 256, 4096);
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

    QImage toneToBake = rendered.toneLayer;
    if (!rendered.effectLayer.isNull() && !toneToBake.isNull()) {
        QImage merged = toneToBake.convertToFormat(QImage::Format_ARGB32);
        QPainter mp(&merged);
        mp.drawImage(0, 0, rendered.effectLayer);
        mp.end();
        toneToBake = merged;
    }

    const QString blobsDir = m_blobsRoot.isEmpty() ? QDir::temp().filePath(QStringLiteral("crow_studio_blobs")) : m_blobsRoot;
    const QString inkName = writeContentAddressedPng(blobsDir, rendered.inkLayer, errorOut);
    const QString toneName = writeContentAddressedPng(blobsDir, toneToBake, errorOut);
    const QString compName = writeContentAddressedPng(blobsDir, rendered.compositePreview, errorOut);
    if (inkName.isEmpty() || toneName.isEmpty() || compName.isEmpty()) {
        if (errorOut && errorOut->isEmpty()) {
            *errorOut = QStringLiteral("Failed to save content-addressed LT blobs into %1").arg(blobsDir);
        }
        return false;
    }

    const QString hash = computeSceneHash(liveCopy);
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
    const QString compName = writeContentAddressedPng(blobsDir, customComposite, errorOut);
    if (compName.isEmpty()) {
        if (errorOut && errorOut->isEmpty()) *errorOut = QStringLiteral("Failed saving content-addressed AI blob.");
        return false;
    }
    const QString hash = computeSceneHash(scene);
    scene.renderState = PanelRenderState::Baked;
    scene.bluePencilDraftMode = false;
    scene.bakedCompositeBlobPath = compName;
    /* Keep Baked split-tone render consistent with AI composite (no stale pre-AI ink/tone). */
    scene.bakedToneBlobPath = compName;
    scene.bakedInkBlobPath.clear();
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

QImage Panel3DManager::computeRenderDiffOverlay(
    const QImage &oldBaked,
    const QImage &newLive,
    int *changedPixelsOut)
{
    if (changedPixelsOut) *changedPixelsOut = 0;
    if (oldBaked.isNull() || newLive.isNull()) {
        return QImage();
    }
    const QImage a = oldBaked.convertToFormat(QImage::Format_RGBA8888);
    const QImage b = (newLive.size() == a.size()
        ? newLive
        : newLive.scaled(a.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation))
            .convertToFormat(QImage::Format_RGBA8888);

    const int w = a.width();
    const int h = a.height();
    QImage out(w, h, QImage::Format_RGBA8888);
    out.fill(Qt::transparent);

    int changed = 0;
    for (int y = 0; y < h; ++y) {
        const uchar *pa = a.constScanLine(y);
        const uchar *pb = b.constScanLine(y);
        uchar *po = out.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const int o = x * 4;
            const int lumA = (pa[o] * 77 + pa[o + 1] * 150 + pa[o + 2] * 29) >> 8;
            const int lumB = (pb[o] * 77 + pb[o + 1] * 150 + pb[o + 2] * 29) >> 8;
            const int dr = std::abs(int(pa[o]) - int(pb[o]));
            const int dg = std::abs(int(pa[o + 1]) - int(pb[o + 1]));
            const int db = std::abs(int(pa[o + 2]) - int(pb[o + 2]));
            const int da = std::abs(int(pa[o + 3]) - int(pb[o + 3]));
            const int diff = std::max({dr, dg, db, da});
            if (diff > 24) {
                ++changed;
                const int alpha = std::clamp(115 + diff / 2, 125, 225);
                if (lumA < lumB) {
                    /* Old baked had darker ink/silhouette here -> Cyan (#22d3ee) */
                    po[o + 0] = 34; po[o + 1] = 211; po[o + 2] = 238; po[o + 3] = static_cast<uchar>(alpha);
                } else {
                    /* New live render adds darker ink/silhouette here -> Crimson/Magenta (#f43f5e) */
                    po[o + 0] = 244; po[o + 1] = 63; po[o + 2] = 94; po[o + 3] = static_cast<uchar>(alpha);
                }
            }
        }
    }
    if (changedPixelsOut) *changedPixelsOut = changed;
    return out;
}

void Panel3DManager::clearRenderCache()
{
    m_renderCache.clear();
    m_renderEntryBytes.clear();
    m_renderLru.clear();
    m_renderCacheBytes = 0;
}

qint64 Panel3DManager::estimateRenderOutputBytes(const Render3D::LtRenderOutput &out)
{
    qint64 bytes = 0;
    auto addImg = [&](const QImage &im) {
        if (!im.isNull()) bytes += static_cast<qint64>(im.sizeInBytes());
    };
    addImg(out.inkLayer);
    addImg(out.toneLayer);
    if (!out.colorLayer.isNull() && out.colorLayer.constBits() != out.toneLayer.constBits()) {
        addImg(out.colorLayer);
    }
    addImg(out.maskLayer);
    addImg(out.effectLayer);
    addImg(out.compositePreview);
    return bytes;
}

void Panel3DManager::setRenderCacheBudgetBytes(qint64 budgetBytes)
{
    m_renderCacheBudgetBytes = qMax<qint64>(1024 * 1024, budgetBytes);
    enforceRenderCacheBudget();
}

void Panel3DManager::enforceRenderCacheBudget()
{
    while (m_renderCacheBytes > m_renderCacheBudgetBytes && !m_renderLru.empty()) {
        const QString evict = m_renderLru.front();
        m_renderLru.pop_front();
        m_renderCache.remove(evict);
        m_renderCacheBytes -= m_renderEntryBytes.take(evict);
    }
    if (m_renderCacheBytes < 0) m_renderCacheBytes = 0;
}
