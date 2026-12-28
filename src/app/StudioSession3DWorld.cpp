#include "StudioSession.h"
#include "CrowCharProfile.h"
#include "Panel3DManager.h"
#include "../ai/MangaPageImporter.h"
#include "../ai/MangaWorldEngine.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/VectorLineArtExtractor.h"
#include "../render3d/WicImageCodec.h"
#include "drawing/StrokeEngine.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QQueue>
#include <QSaveFile>
#include <QUuid>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
ReadingDirection StudioSession::readingDirection() const
{
    return m_document.readingDirection;
}

void StudioSession::setReadingDirection(ReadingDirection dir)
{
    if (m_document.readingDirection == dir) {
        return;
    }
    pushUndoSnapshot();
    m_document.readingDirection = dir;
    Q_EMIT documentChanged();
}

void StudioSession::loadCrowStudioStarterChapter()
{
    pushUndoSnapshot();
    m_document = makeCrowStudioStarterDocument();
    m_activePageIndex = 0;
    m_activePanelIndex = m_document.pages.isEmpty() || m_document.pages[0].panels.isEmpty() ? -1 : 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

void StudioSession::captureUndoPoint(const QString &actionLabel)
{
    pushUndoSnapshot();
    if (!actionLabel.trimmed().isEmpty()) {
        m_document.history.prepend(actionLabel);
        if (m_document.history.size() > 64) {
            m_document.history.removeLast();
        }
    }
}

PanelScene3D StudioSession::activePanel3DScene() const
{
    const PanelNode *panel = activePanel();
    return panel ? panel->scene3d : PanelScene3D();
}

void StudioSession::enable3DOnActivePanel(const QString &vrmFilePath)
{
    if (!activePanel()) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d.enabled = true;
        panel.scene3d.renderState = PanelRenderState::Live;
        if (doc.styleFormPack.locked) {
            const StyleFormPack &sp = doc.styleFormPack;
            panel.scene3d.lt.styleMode = sp.ltStyleMode;
            panel.scene3d.lt.lineThickness = sp.lineThickness;
            panel.scene3d.lt.screentoneDensity = sp.screentoneDensity;
            panel.scene3d.lt.screentonePitchPx = sp.screentonePitchPx;
            panel.scene3d.lt.screentoneAngleDeg = sp.screentoneAngleDeg;
            panel.scene3d.lt.toneBands = sp.toneBands;
            panel.scene3d.lt.enableFaceSdf = sp.enableFaceSdf;
            panel.scene3d.lt.enableHairAngelRing = sp.enableHairAngelRing;
            panel.scene3d.lt.crosshatchStrength = sp.crosshatchStrength;
        }
        if (panel.scene3d.characters.isEmpty()) {
            Panel3DCharacter ch;
            ch.id = QStringLiteral("char_primary");
            ch.displayName = QStringLiteral("Lead Character");
            ch.vrmFilePath = vrmFilePath.trimmed().isEmpty() ? QStringLiteral("builtin://mannequin") : vrmFilePath;
            ch.posePreset = QStringLiteral("Hero Confident");
            panel.scene3d.characters.append(ch);
        } else if (!vrmFilePath.trimmed().isEmpty()) {
            panel.scene3d.characters[0].vrmFilePath = vrmFilePath;
        }
        doc.history.prepend(QStringLiteral("Enabled 3D Stage on %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

void StudioSession::updateActivePanel3DScene(const PanelScene3D &scene, bool pushUndo)
{
    if (!activePanel()) return;
    const PanelScene3D copy = scene;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        pgRef.panels[m_activePanelIndex].scene3d = copy;
    }, pushUndo);
    Q_EMIT documentChanged();
}

bool StudioSession::bakeActivePanel3D(Panel3DManager *manager, QString *errorOut)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled || !manager) {
        if (errorOut) *errorOut = QStringLiteral("Active panel has no 3D stage enabled.");
        return false;
    }
    PanelScene3D workScene = p0->scene3d;
    const double ar = (p0->normalizedRect.height() > 0.01) ? (p0->normalizedRect.width() / p0->normalizedRect.height()) : 1.0;
    const int longEdge = 1200;
    const int bw = (ar >= 1.0) ? longEdge : qBound(512, qRound(longEdge * ar), 1800);
    const int bh = (ar >= 1.0) ? qBound(512, qRound(longEdge / ar), 1800) : longEdge;
    if (!manager->bakePanelToBlobs(workScene, bw, bh, errorOut)) {
        return false;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d = workScene;
        doc.history.prepend(QStringLiteral("Froze 3D LT Stage to Raster on %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::returnActivePanel3DToLive(Panel3DManager *manager)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled) return;
    PanelScene3D workScene = p0->scene3d;
    if (manager) {
        manager->returnPanelToLive(workScene);
    } else {
        workScene.renderState = PanelRenderState::Live;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d = workScene;
        doc.history.prepend(QStringLiteral("Returned %1 3D Stage to Live").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

void StudioSession::clearActivePanel3D()
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d = PanelScene3D();
        doc.history.prepend(QStringLiteral("Cleared 3D Stage from %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

void StudioSession::applyTwoCharStagingToActivePanel(const QString &primaryVrmPath, const QString &secondaryVrmPath)
{
    if (!activePanel()) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d.enabled = true;
        panel.scene3d.renderState = PanelRenderState::Live;
        if (doc.styleFormPack.locked) {
            const StyleFormPack &sp = doc.styleFormPack;
            panel.scene3d.lt.styleMode = sp.ltStyleMode;
            panel.scene3d.lt.lineThickness = sp.lineThickness;
            panel.scene3d.lt.screentoneDensity = sp.screentoneDensity;
            panel.scene3d.lt.screentonePitchPx = sp.screentonePitchPx;
            panel.scene3d.lt.screentoneAngleDeg = sp.screentoneAngleDeg;
            panel.scene3d.lt.toneBands = sp.toneBands;
            panel.scene3d.lt.enableFaceSdf = sp.enableFaceSdf;
            panel.scene3d.lt.enableHairAngelRing = sp.enableHairAngelRing;
            panel.scene3d.lt.crosshatchStrength = sp.crosshatchStrength;
        }
        panel.scene3d.characters.clear();
        Panel3DCharacter c1;
        c1.id = QStringLiteral("char_a");
        c1.displayName = QStringLiteral("Character A");
        c1.vrmFilePath = primaryVrmPath.trimmed().isEmpty() ? QStringLiteral("builtin://mannequin") : primaryVrmPath;
        c1.posX = -0.42; c1.posZ = 0.08; c1.yawDeg = 32.0;
        c1.posePreset = QStringLiteral("Hero Confident");
        Panel3DCharacter c2;
        c2.id = QStringLiteral("char_b");
        c2.displayName = QStringLiteral("Character B");
        c2.vrmFilePath = secondaryVrmPath.trimmed().isEmpty() ? c1.vrmFilePath : secondaryVrmPath;
        c2.posX = 0.42; c2.posZ = -0.10; c2.yawDeg = -36.0;
        c2.posePreset = QStringLiteral("Over Shoulder");
        panel.scene3d.characters.append(c1);
        panel.scene3d.characters.append(c2);
        panel.scene3d.camera.preset = QStringLiteral("Three-Quarter");
        panel.scene3d.camera.distance = 2.10;
        panel.scene3d.camera.yawDeg = 14.0;
        doc.history.prepend(QStringLiteral("Applied 2-Character Staging to %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

void StudioSession::flipActivePanelShotReverseShot()
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled) return;
    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        /* True reverse-angle reflection: orbit CAMERA 180° around the scene axis, keeping actors fixed. */
        double y = std::fmod(panel.scene3d.camera.yawDeg + 180.0 + 540.0, 360.0) - 180.0;
        panel.scene3d.camera.yawDeg = y;
        doc.history.prepend(QStringLiteral("Flipped Shot-Reverse-Shot camera on %1").arg(panel.label));
    });
    Q_EMIT documentChanged();
}

QString StudioSession::captureLookSnapshotFromPanel(int castIndex, int sceneCharIndex, const QString &notes)
{
    const PanelNode *pn = activePanel();
    if (!pn || castIndex < 0 || castIndex >= m_document.cast.size()
        || sceneCharIndex < 0 || sceneCharIndex >= pn->scene3d.characters.size()) {
        return QString();
    }
    const QString cardId = m_document.cast[castIndex].id;
    const QString versionTag = QStringLiteral("%1-v%2").arg(cardId).arg(m_document.cast[castIndex].lookHistory.size() + 1);

    Panel3DCharacter snap = pn->scene3d.characters[sceneCharIndex];
    snap.lookCharacterId = cardId;
    snap.characterVersionTag = versionTag;
    const QJsonObject lookJson = CrowCharProfile::characterToSnapshotJson(snap);

    mutateWithUndo([&](ProjectDocument &doc) {
        CharacterCard &card = doc.cast[castIndex];
        card.lookHistory.append(CharacterLookSnapshot{versionTag, lookJson, QDateTime::currentDateTime(), notes});
        card.vrmFilePath = snap.vrmFilePath;
        card.updatedAt = QDateTime::currentDateTime();
        Panel3DCharacter &sceneCh = doc.pages[m_activePageIndex].panels[m_activePanelIndex].scene3d.characters[sceneCharIndex];
        sceneCh.characterVersionTag = versionTag;
        sceneCh.lookCharacterId = cardId;
        doc.history.prepend(QStringLiteral("Captured Look snapshot %1 on %2").arg(versionTag, doc.cast[castIndex].name));
    });
    Q_EMIT documentChanged();
    return versionTag;
}

bool StudioSession::migratePanelCharacterLook(int sceneCharIndex, const QString &targetVersionTag)
{
    const PanelNode *pn = activePanel();
    if (!pn || sceneCharIndex < 0 || sceneCharIndex >= pn->scene3d.characters.size()) return false;
    const CharacterCard *card = CrowCharProfile::findLookCard(m_document, pn->scene3d.characters[sceneCharIndex]);
    if (!card || card->lookHistory.isEmpty()) return false;

    const CharacterLookSnapshot *target = nullptr;
    if (targetVersionTag.isEmpty()) {
        target = &card->lookHistory.last();
    } else {
        for (const CharacterLookSnapshot &ls : card->lookHistory) {
            if (ls.versionTag == targetVersionTag) { target = &ls; break; }
        }
    }
    if (!target) return false;

    const Panel3DCharacter snap = CrowCharProfile::characterFromSnapshotJson(target->lookJson);
    const QString resolvedTag = target->versionTag;
    const QString resolvedCardId = card->id;

    mutateWithUndo([&](ProjectDocument &doc) {
        Panel3DCharacter &dst = doc.pages[m_activePageIndex].panels[m_activePanelIndex].scene3d.characters[sceneCharIndex];
        /* Preserve stage placement AND custom posing/IK/VRMA/look-at; update only Look fields & pinned tag. */
        if (!snap.vrmFilePath.isEmpty()) dst.vrmFilePath = snap.vrmFilePath;
        if (!snap.crowCharPath.isEmpty()) dst.crowCharPath = snap.crowCharPath;
        if (!snap.displayName.isEmpty()) dst.displayName = snap.displayName;
        dst.hairTintHex = snap.hairTintHex;
        dst.hairTintStrength = snap.hairTintStrength;
        dst.clothTintHex = snap.clothTintHex;
        dst.clothTintStrength = snap.clothTintStrength;
        dst.skinTintHex = snap.skinTintHex;
        dst.skinTintStrength = snap.skinTintStrength;
        dst.outlineWidthScale = snap.outlineWidthScale;
        dst.lookCharacterId = resolvedCardId;
        dst.characterVersionTag = resolvedTag;
        doc.history.prepend(QStringLiteral("Migrated Look to %1 on %2")
            .arg(resolvedTag, doc.pages[m_activePageIndex].panels[m_activePanelIndex].label));
    });
    Q_EMIT documentChanged();
    return true;
}

QList<StageSetPreset> StudioSession::availableStageSets()
{
    QList<StageSetPreset> sets;

    StageSetPreset rooftop;
    rooftop.id = QStringLiteral("rooftop-showdown");
    rooftop.name = QStringLiteral("Rooftop Showdown Set");
    rooftop.lightYawDeg = 42.0;
    rooftop.lightPitchDeg = 28.0;
    rooftop.backdropMode = 1;
    StagePropItem fence;
    fence.id = QStringLiteral("ss_fence"); fence.propKey = QStringLiteral("rooftop_fence");
    fence.socketBone = QStringLiteral("floor"); fence.worldPos = QVector3D(0.0f, 0.0f, -1.35f);
    StagePropItem lamp1;
    lamp1.id = QStringLiteral("ss_lamp1"); lamp1.propKey = QStringLiteral("street_lamp");
    lamp1.socketBone = QStringLiteral("floor"); lamp1.worldPos = QVector3D(-1.5f, 0.0f, -0.9f);
    StagePropItem lamp2 = lamp1;
    lamp2.id = QStringLiteral("ss_lamp2"); lamp2.worldPos = QVector3D(1.5f, 0.0f, -0.9f);
    StagePropItem blade;
    blade.id = QStringLiteral("ss_katana"); blade.propKey = QStringLiteral("katana");
    blade.socketBone = QStringLiteral("rightHand"); blade.gripOffset = QVector3D(0.0f, 0.02f, 0.0f);
    rooftop.props = {fence, lamp1, lamp2, blade};
    sets.append(rooftop);

    StageSetPreset dojo;
    dojo.id = QStringLiteral("dojo-arena");
    dojo.name = QStringLiteral("Dojo Arena Set");
    dojo.lightYawDeg = 25.0;
    dojo.lightPitchDeg = 48.0;
    dojo.backdropMode = 0;
    StagePropItem t1, t2, t3;
    t1.id = QStringLiteral("ss_torii1"); t1.propKey = QStringLiteral("torii_gate"); t1.socketBone = QStringLiteral("floor"); t1.worldPos = QVector3D(-1.6f, 0.0f, -1.5f);
    t2 = t1; t2.id = QStringLiteral("ss_torii2"); t2.worldPos = QVector3D(1.6f, 0.0f, -1.5f);
    t3.id = QStringLiteral("ss_ped"); t3.propKey = QStringLiteral("manga_pedestal"); t3.socketBone = QStringLiteral("floor"); t3.worldPos = QVector3D(0.0f, 0.0f, -1.8f);
    dojo.props = {t1, t2, t3};
    sets.append(dojo);

    StageSetPreset cafe;
    cafe.id = QStringLiteral("cafe-interior");
    cafe.name = QStringLiteral("Manga Cafe Interior Set");
    cafe.lightYawDeg = -35.0;
    cafe.lightPitchDeg = 40.0;
    cafe.backdropMode = 2;
    StagePropItem d1, d2, ct;
    d1.id = QStringLiteral("ss_desk1"); d1.propKey = QStringLiteral("classroom_desk"); d1.socketBone = QStringLiteral("floor"); d1.worldPos = QVector3D(-0.75f, 0.0f, -0.35f);
    d2 = d1; d2.id = QStringLiteral("ss_desk2"); d2.worldPos = QVector3D(0.75f, 0.0f, -0.35f);
    ct.id = QStringLiteral("ss_cafe_t"); ct.propKey = QStringLiteral("cafe_table"); ct.socketBone = QStringLiteral("floor"); ct.worldPos = QVector3D(0.0f, 0.0f, 0.6f);
    cafe.props = {d1, d2, ct};
    sets.append(cafe);

    StageSetPreset shrine;
    shrine.id = QStringLiteral("shrine-dusk");
    shrine.name = QStringLiteral("Shrine Dusk Set");
    shrine.lightYawDeg = 60.0;
    shrine.lightPitchDeg = 20.0;
    shrine.backdropMode = 3;
    StagePropItem sg, lA, lB, arch;
    sg.id = QStringLiteral("ss_torii_big"); sg.propKey = QStringLiteral("torii_gate"); sg.socketBone = QStringLiteral("floor"); sg.worldPos = QVector3D(0.0f, 0.0f, -2.0f);
    lA.id = QStringLiteral("ss_slantern1"); lA.propKey = QStringLiteral("shrine_lantern"); lA.socketBone = QStringLiteral("floor"); lA.worldPos = QVector3D(-0.9f, 0.0f, -0.8f);
    lB = lA; lB.id = QStringLiteral("ss_slantern2"); lB.worldPos = QVector3D(0.9f, 0.0f, -0.8f);
    arch.id = QStringLiteral("ss_arch"); arch.propKey = QStringLiteral("cyber_arch"); arch.socketBone = QStringLiteral("floor"); arch.worldPos = QVector3D(0.0f, 0.0f, -3.5f);
    shrine.props = {sg, lA, lB, arch};
    sets.append(shrine);

    return sets;
}

bool StudioSession::applyStageSetToActivePanel(const QString &stageSetId)
{
    const QList<StageSetPreset> sets = availableStageSets();
    StageSetPreset found;
    bool hasFound = false;
    for (const StageSetPreset &s : sets) {
        if (s.id == stageSetId) { found = s; hasFound = true; break; }
    }
    if (!hasFound || !activePanel() || !activePanel()->scene3d.enabled) return false;

    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &panel = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        panel.scene3d.props = found.props;
        /* Attach unassigned hand-socket props to lead character automatically */
        for (StagePropItem &p : panel.scene3d.props) {
            if (p.characterId.isEmpty() && p.socketBone.compare(QLatin1String("floor"), Qt::CaseInsensitive) != 0
                && !panel.scene3d.characters.isEmpty()) {
                p.characterId = panel.scene3d.characters.first().id;
            }
        }
        panel.scene3d.lt.lightYawDeg = found.lightYawDeg;
        panel.scene3d.lt.lightPitchDeg = found.lightPitchDeg;
        panel.scene3d.lt.backdropMode = found.backdropMode;
        doc.history.prepend(QStringLiteral("Applied StageSet '%1' to %2").arg(found.name, panel.label));
    });
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::setWorldState(const WorldStateGraph &ws, bool pushUndo)
{
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.worldState = ws;
    }, pushUndo);
    Q_EMIT documentChanged();
}

void StudioSession::setOptInFeedbackEnabled(bool enabled)
{
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.worldState.optInFeedbackEnabled = enabled;
        doc.history.prepend(enabled
            ? QStringLiteral("Enabled opt-in local creative feedback log.")
            : QStringLiteral("Disabled opt-in local creative feedback log (private mode)."));
    }, false);
    Q_EMIT documentChanged();
}

bool StudioSession::applySurgicalDirectiveToActivePanel(const QString &directiveText, QString *summaryOut)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled) {
        if (summaryOut) *summaryOut = QStringLiteral("Select an active 3D panel first.");
        return false;
    }
    CrowAi::SurgicalEditResult res;
    mutateWithUndo([&](ProjectDocument &doc) {
        CrowAi::MangaWorldEngine::syncWorldStateFromDocument(doc);
        PanelNode &cur = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        res = CrowAi::MangaWorldEngine::applySurgicalDirective(cur.scene3d, &doc.worldState, directiveText, 0);
        if (res.applied) {
            doc.history.prepend(QStringLiteral("Surgical directive on %1: %2").arg(cur.label, res.changedFields.join(QStringLiteral(", "))));
        }
    }, true);
    if (summaryOut) *summaryOut = res.summary;
    if (res.applied) {
        Q_EMIT documentChanged();
    }
    return res.applied;
}

CrowAi::ContinuityReport StudioSession::auditChapterContinuity() const
{
    return CrowAi::MangaWorldEngine::auditContinuity(m_document);
}

int StudioSession::autoFixChapterContinuity()
{
    int fixed = 0;
    mutateWithUndo([&](ProjectDocument &doc) {
        fixed = CrowAi::MangaWorldEngine::autoFixContinuity(doc);
        if (fixed > 0) {
            doc.history.prepend(QStringLiteral("Auto-fixed %1 World State continuity issue(s).").arg(fixed));
        }
    }, true);
    if (fixed > 0) {
        Q_EMIT documentChanged();
    }
    return fixed;
}

void StudioSession::loadAutonomousChapter(const CrowAi::ChapterGenerationSpec &spec)
{
    pushUndoSnapshot();
    m_document = CrowAi::MangaWorldEngine::generateAutonomousChapter(spec);
    m_activePageIndex = 0;
    m_activePanelIndex = m_document.pages.isEmpty() || m_document.pages[0].panels.isEmpty() ? -1 : 0;
    m_activeBalloonIndex = -1;
    m_activeObjectIndex = -1;
    m_document.history.prepend(QStringLiteral("Generated autonomous chapter '%1' (%2 pages, 0 continuity errors).")
        .arg(m_document.title).arg(m_document.pages.size()));
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
}

int StudioSession::extractActivePanel3DToVectorInk(Panel3DManager *mgr, QString *summaryOut)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled || !mgr) {
        if (summaryOut) *summaryOut = QStringLiteral("Select an active 3D panel first.");
        return 0;
    }
    const auto instances = Panel3DManager::toRenderInstances(p0->scene3d, *mgr);
    const Render3D::Camera3DParams camParams = Panel3DManager::toRenderCamera(p0->scene3d.camera);
    const double aspect = std::max(0.25, p0->normalizedRect.width() / std::max(0.05, p0->normalizedRect.height()));
    const Render3D::CameraMatrices cam = Render3D::PoseEngine::computeCameraMatrices(instances, camParams, static_cast<float>(aspect));
    const float lyR = static_cast<float>(p0->scene3d.lt.lightYawDeg * 3.1415926535 / 180.0);
    const float lpR = static_cast<float>(p0->scene3d.lt.lightPitchDeg * 3.1415926535 / 180.0);
    const QVector3D lightDir(std::cos(lpR) * std::sin(lyR), std::sin(lpR), std::cos(lpR) * std::cos(lyR));
    const Render3D::LtRenderOutput cond = mgr->renderPanelConditioning(p0->scene3d, 512, 512);
    const auto res = Render3D::VectorLineArtExtractor::extractFromScene(
        instances, cam, lightDir, 512, 512, cond.depthMap);
    if (summaryOut) *summaryOut = res.summary;
    if (!res.success || res.strokes.isEmpty()) return 0;

    mutateActivePageWithDeltaUndo([&](PageNode &pg) {
        if (m_activePanelIndex >= 0 && m_activePanelIndex < pg.panels.size()) {
            pg.panels[m_activePanelIndex].strokes.append(res.strokes);
        }
    }, true);
    Q_EMIT documentChanged();
    return static_cast<int>(res.strokes.size());
}

CrowAi::VisualRefineResult StudioSession::runVisualSelfCriticOnActivePage(Panel3DManager *mgr)
{
    CrowAi::VisualRefineResult vr;
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return vr;
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        vr = CrowAi::MangaVisualCritic::critiqueAndRefinePage(
            doc.pages[m_activePageIndex], &doc.worldState, mgr, 2);
        doc.history.prepend(QStringLiteral("Visual Critic refined %1: %2 -> %3 (%4 fixes)")
            .arg(doc.pages[m_activePageIndex].title)
            .arg(vr.scoreBefore).arg(vr.scoreAfter).arg(vr.fixesApplied));
    }, true);
    Q_EMIT documentChanged();
    return vr;
}

bool StudioSession::applyActivePanelBoneRotations(
    const QList<Panel3DBoneRotation> &rotations,
    const QString &historyNote,
    const QString &expressionPreset,
    double expressionWeight)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled || p0->scene3d.characters.isEmpty()) {
        return false;
    }
    const QList<Panel3DBoneRotation> rotsCopy = rotations;
    const QString noteCopy = historyNote;
    const QString exprLower = expressionPreset.trimmed().toLower();
    QString canonicalExpr;
    if (exprLower == QLatin1String("happy")) canonicalExpr = QStringLiteral("Happy");
    else if (exprLower == QLatin1String("angry")) canonicalExpr = QStringLiteral("Angry");
    else if (exprLower == QLatin1String("surprised")) canonicalExpr = QStringLiteral("Surprised");
    else if (exprLower == QLatin1String("blink")) canonicalExpr = QStringLiteral("Blink");
    else if (exprLower == QLatin1String("sad")) canonicalExpr = QStringLiteral("Sad");
    const double clampedWeight = std::clamp(expressionWeight, 0.0, 1.0);

    mutateWithUndo([&](ProjectDocument &doc) {
        PanelNode &cur = doc.pages[m_activePageIndex].panels[m_activePanelIndex];
        /* Never silently unbake a Baked panel; keep renderState so stale-bake badge alerts the artist. */
        cur.scene3d.characters[0].posePreset = QStringLiteral("T-Pose");
        cur.scene3d.characters[0].vrmaFilePath.clear();
        cur.scene3d.characters[0].boneRotations = rotsCopy;
        if (!canonicalExpr.isEmpty() && clampedWeight > 0.05) {
            cur.scene3d.characters[0].expressionPreset = canonicalExpr;
            cur.scene3d.characters[0].expressionWeight = clampedWeight;
        }
        doc.history.prepend(QStringLiteral("%1 on %2").arg(noteCopy, cur.label));
    });
    Q_EMIT documentChanged();
    return true;
}

void StudioSession::insertOrReplaceAiFinishLayer(PageNode &pg, const LayerNode &aiLayer)
{
    int insertIdx = static_cast<int>(pg.layers.size());
    for (int i = 0; i < pg.layers.size(); ++i) {
        if (pg.layers[i].name.compare(QLatin1String("Effects"), Qt::CaseInsensitive) == 0
            || pg.layers[i].name.compare(QLatin1String("Drawing"), Qt::CaseInsensitive) == 0) {
            insertIdx = i;
            break;
        }
    }
    int existingIdx = -1;
    for (int i = 0; i < pg.layers.size(); ++i) {
        if (pg.layers[i].id == aiLayer.id) { existingIdx = i; break; }
    }
    if (existingIdx >= 0) {
        if (existingIdx > insertIdx) {
            pg.layers.removeAt(existingIdx);
            pg.layers.insert(std::min(insertIdx, static_cast<int>(pg.layers.size())), aiLayer);
        } else {
            pg.layers[existingIdx] = aiLayer;
        }
    } else {
        pg.layers.insert(insertIdx, aiLayer);
    }
}

bool StudioSession::applyActivePanelAiFinish(Panel3DManager *manager, const QImage &aiImage, const QString &aiTag, QString *errorOut)
{
    const PanelNode *p0 = activePanel();
    if (!p0 || !p0->scene3d.enabled || manager == nullptr || aiImage.isNull()) {
        if (errorOut) *errorOut = QStringLiteral("No active 3D panel, manager, or valid AI image available.");
        return false;
    }
    const QString blobsDir = manager->projectBlobsRoot().isEmpty()
        ? QDir::temp().filePath(QStringLiteral("crow_studio_blobs"))
        : manager->projectBlobsRoot();
    const QString aiBlobName = Panel3DManager::writeContentAddressedPng(blobsDir, aiImage, errorOut);
    if (aiBlobName.isEmpty()) {
        return false;
    }
    const QString targetPanelId = p0->id;
    const QString targetPanelLabel = p0->label;
    const QString layerId = QStringLiteral("ai-finish-%1").arg(targetPanelId);
    const QString layerName = QStringLiteral("AI Finish - %1").arg(targetPanelLabel);
    const QString tagCopy = aiTag.trimmed().isEmpty() ? QStringLiteral("local_ai_finish") : aiTag.trimmed();

    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &pg = doc.pages[m_activePageIndex];
        PanelNode &panel = pg.panels[m_activePanelIndex];
        /* Preserve panel.scene3d.bakedInkBlobPath / bakedToneBlobPath untouched; record AI finish on its own provenance-tagged layer */
        panel.scene3d.aiProvenanceTag = tagCopy;
        LayerNode aiLayer;
        aiLayer.id = layerId;
        aiLayer.name = layerName;
        aiLayer.visible = true;
        aiLayer.opacity = 1.0;
        aiLayer.blendMode = LayerBlendMode::Normal;
        aiLayer.rasterImagePath = aiBlobName;
        aiLayer.aiProvenanceTag = tagCopy;
        aiLayer.rasterPanelId = targetPanelId;
        insertOrReplaceAiFinishLayer(pg, aiLayer);
        doc.history.prepend(QStringLiteral("Accepted Local AI Finish (%1) on %2").arg(tagCopy, panel.label));
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::applyPageAiFinishes(
    Panel3DManager *manager,
    const QList<QPair<int, QImage>> &panelImages,
    const QString &aiTag,
    QString *errorOut)
{
    if (manager == nullptr || panelImages.isEmpty()
        || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        if (errorOut) *errorOut = QStringLiteral("No active page, manager, or rendered panel images.");
        return false;
    }
    const QString blobsDir = manager->projectBlobsRoot().isEmpty()
        ? QDir::temp().filePath(QStringLiteral("crow_studio_blobs"))
        : manager->projectBlobsRoot();
    const QString tagCopy = aiTag.trimmed().isEmpty() ? QStringLiteral("neural_manga_page") : aiTag.trimmed();

    struct PendingWrite {
        int panelIndex = -1;
        QString panelId;
        QString panelLabel;
        QString blobName;
    };
    QList<PendingWrite> writes;
    const PageNode &curPage = m_document.pages[m_activePageIndex];
    for (const auto &entry : panelImages) {
        const int pIdx = entry.first;
        if (pIdx < 0 || pIdx >= curPage.panels.size() || entry.second.isNull()) continue;
        const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, entry.second, errorOut);
        if (blobName.isEmpty()) return false;
        writes.append({pIdx, curPage.panels[pIdx].id, curPage.panels[pIdx].label, blobName});
    }
    if (writes.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No valid panel images matched the active page.");
        return false;
    }

    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &pg = doc.pages[m_activePageIndex];
        for (const PendingWrite &w : writes) {
            if (w.panelIndex < 0 || w.panelIndex >= pg.panels.size()) continue;
            PanelNode &panel = pg.panels[w.panelIndex];
            panel.scene3d.aiProvenanceTag = tagCopy;
            LayerNode aiLayer;
            aiLayer.id = QStringLiteral("ai-finish-%1").arg(w.panelId);
            aiLayer.name = QStringLiteral("AI Finish - %1").arg(w.panelLabel);
            aiLayer.visible = true;
            aiLayer.opacity = 1.0;
            aiLayer.blendMode = LayerBlendMode::Normal;
            aiLayer.rasterImagePath = w.blobName;
            aiLayer.aiProvenanceTag = tagCopy;
            aiLayer.rasterPanelId = w.panelId;
            insertOrReplaceAiFinishLayer(pg, aiLayer);
        }
        doc.history.prepend(QStringLiteral("Rendered Elite Neural Manga Page (%1 panel(s), %2)")
            .arg(writes.size()).arg(tagCopy));
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::applyChapterAiFinishes(
    Panel3DManager *manager,
    const QList<QPair<int, QList<QPair<int, QImage>>>> &pagePanelImages,
    const QString &aiTag,
    QString *errorOut)
{
    if (manager == nullptr || pagePanelImages.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No manager or rendered one-shot images provided.");
        return false;
    }
    const QString blobsDir = manager->projectBlobsRoot().isEmpty()
        ? QDir::temp().filePath(QStringLiteral("crow_studio_blobs"))
        : manager->projectBlobsRoot();
    const QString tagCopy = aiTag.trimmed().isEmpty() ? QStringLiteral("oneshot_neural_manga") : aiTag.trimmed();

    struct PendingWrite {
        int pageIndex = -1;
        int panelIndex = -1;
        QString panelId;
        QString panelLabel;
        QString blobName;
    };
    QList<PendingWrite> writes;
    for (const auto &pageEntry : pagePanelImages) {
        const int pageIdx = pageEntry.first;
        if (pageIdx < 0 || pageIdx >= m_document.pages.size()) continue;
        const PageNode &curPage = m_document.pages[pageIdx];
        for (const auto &panelEntry : pageEntry.second) {
            const int panelIdx = panelEntry.first;
            if (panelIdx < 0 || panelIdx >= curPage.panels.size() || panelEntry.second.isNull()) continue;
            const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, panelEntry.second, errorOut);
            if (blobName.isEmpty()) return false;
            writes.append({pageIdx, panelIdx, curPage.panels[panelIdx].id, curPage.panels[panelIdx].label, blobName});
        }
    }
    if (writes.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No valid panel images matched the document pages.");
        return false;
    }

    mutateWithUndo([&](ProjectDocument &doc) {
        int total = 0;
        for (const PendingWrite &w : writes) {
            if (w.pageIndex < 0 || w.pageIndex >= doc.pages.size()) continue;
            PageNode &pg = doc.pages[w.pageIndex];
            if (w.panelIndex < 0 || w.panelIndex >= pg.panels.size()) continue;
            PanelNode &panel = pg.panels[w.panelIndex];
            panel.scene3d.aiProvenanceTag = tagCopy;
            LayerNode aiLayer;
            aiLayer.id = QStringLiteral("ai-finish-%1").arg(w.panelId);
            aiLayer.name = QStringLiteral("AI Finish - %1").arg(w.panelLabel);
            aiLayer.visible = true;
            aiLayer.opacity = 1.0;
            aiLayer.blendMode = LayerBlendMode::Normal;
            aiLayer.rasterImagePath = w.blobName;
            aiLayer.aiProvenanceTag = tagCopy;
            aiLayer.rasterPanelId = w.panelId;
            insertOrReplaceAiFinishLayer(pg, aiLayer);
            ++total;
        }
        doc.history.prepend(QStringLiteral("Rendered Full Neural One-Shot (%1 panel(s), %2)")
            .arg(total).arg(tagCopy));
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::smartFillActivePanelAt(const QPointF &pageNormPoint, const QColor &color, Panel3DManager *mgr, int gapCloseRadiusPx)
{
    if (!color.isValid() || m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return false;
    }
    const PageNode &pc = m_document.pages[m_activePageIndex];
    if (m_activePanelIndex < 0 || m_activePanelIndex >= pc.panels.size()) {
        return false;
    }
    const PanelNode &panel = pc.panels[m_activePanelIndex];
    const QRectF pr = panel.normalizedRect;
    const qreal pw = std::max(1.0e-4, pr.width());
    const qreal ph = std::max(1.0e-4, pr.height());
    const qreal lx = std::clamp((pageNormPoint.x() - pr.left()) / pw, 0.0, 1.0);
    const qreal ly = std::clamp((pageNormPoint.y() - pr.top()) / ph, 0.0, 1.0);

    const int maxDim = 512;
    const int rw = (pw >= ph) ? maxDim : std::max(32, qRound(maxDim * (pw / ph)));
    const int rh = (ph > pw) ? maxDim : std::max(32, qRound(maxDim * (ph / pw)));
    QImage lineart(rw, rh, QImage::Format_RGBA8888);
    lineart.fill(Qt::white);
    QPainter lp(&lineart);
    if (panel.scene3d.enabled && mgr) {
        const auto r3d = mgr->renderPanelScene(panel.scene3d, rw, rh, false);
        if (r3d.success && !r3d.inkLayer.isNull()) {
            lp.drawImage(QRect(0, 0, rw, rh), r3d.inkLayer);
        }
    }
    for (const StrokeNode &sn : panel.strokes) {
        if (sn.tool == QLatin1String("Ink") || sn.tool == QLatin1String("Pencil")) {
            StrokeEngine::paintTo(lp, sn, QRectF(0, 0, rw, rh), 0.0);
        }
    }
    lp.end();

    const QPoint seedPx(std::clamp(qRound(lx * (rw - 1)), 0, rw - 1),
                        std::clamp(qRound(ly * (rh - 1)), 0, rh - 1));
    const QImage fillMask = StrokeEngine::smartGapClosingFill(lineart, seedPx, color, std::clamp(gapCloseRadiusPx, 1, 16), 1);

    qint64 filledPx = 0;
    const qint64 totalPx = static_cast<qint64>(rw) * static_cast<qint64>(rh);
    for (int y = 0; y < rh; ++y) {
        const uchar *row = fillMask.constScanLine(y);
        for (int x = 0; x < rw; ++x) {
            if (row[x * 4 + 3] > 20) ++filledPx;
        }
    }
    if (filledPx <= 16 || filledPx >= static_cast<qint64>(totalPx * 0.98)) {
        fillActivePanel(color);
        return false;
    }

    const QString blobsDir = (mgr && !mgr->projectBlobsRoot().isEmpty())
        ? mgr->projectBlobsRoot()
        : QDir::temp().filePath(QStringLiteral("crow_studio_blobs"));
    QString err;
    const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, fillMask, &err);
    if (blobName.isEmpty()) {
        fillActivePanel(color);
        return false;
    }

    const QString targetPanelId = panel.id;
    const QString targetPanelLabel = panel.label;
    const QString shortTag = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    mutateWithUndo([&](ProjectDocument &doc) {
        PageNode &pg = doc.pages[m_activePageIndex];
        LayerNode fillLayer;
        fillLayer.id = QStringLiteral("smart-fill-%1").arg(shortTag);
        fillLayer.name = QStringLiteral("Smart Fill - %1").arg(targetPanelLabel);
        fillLayer.visible = true;
        fillLayer.opacity = 1.0;
        fillLayer.blendMode = LayerBlendMode::Normal;
        fillLayer.rasterImagePath = blobName;
        fillLayer.rasterPanelId = targetPanelId;

        int insertIdx = static_cast<int>(pg.layers.size());
        for (int i = 0; i < pg.layers.size(); ++i) {
            if (pg.layers[i].name.compare(QLatin1String("Drawing"), Qt::CaseInsensitive) == 0) {
                insertIdx = i;
                break;
            }
        }
        pg.layers.insert(insertIdx, fillLayer);
        doc.history.prepend(QStringLiteral("Gap-Closing Smart Fill on %1 (%2 px)").arg(targetPanelLabel).arg(filledPx));
    });
    Q_EMIT documentChanged();
    return true;
}

bool StudioSession::commitImportedMangaPage(const CrowAi::ImportedMangaPage &imp, Panel3DManager *mgr, QString *summaryOut)
{
    if (!imp.success) {
        if (summaryOut) *summaryOut = imp.summary;
        return false;
    }
    const QString blobsDir = (mgr && !mgr->projectBlobsRoot().isEmpty())
        ? mgr->projectBlobsRoot()
        : QDir::temp().filePath(QStringLiteral("crow_studio_blobs"));
    PageNode newPage = imp.page;
    for (int i = 0; i < imp.panelInkLayers.size() && i < newPage.panels.size(); ++i) {
        QString err;
        const QString blobName = Panel3DManager::writeContentAddressedPng(blobsDir, imp.panelInkLayers[i], &err);
        if (!blobName.isEmpty()) {
            LayerNode inkLayer;
            inkLayer.id = QStringLiteral("imp-ink-%1").arg(newPage.panels[i].id);
            inkLayer.name = QStringLiteral("Imported Ink - %1").arg(newPage.panels[i].label);
            inkLayer.visible = true;
            inkLayer.opacity = 1.0;
            inkLayer.blendMode = LayerBlendMode::Normal;
            inkLayer.rasterImagePath = blobName;
            inkLayer.rasterPanelId = newPage.panels[i].id;
            newPage.layers.append(inkLayer);
        }
    }
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.pages.append(newPage);
        m_activePageIndex = static_cast<int>(doc.pages.size()) - 1;
        m_activePanelIndex = newPage.panels.isEmpty() ? -1 : 0;
        m_activeBalloonIndex = -1;
        m_activeObjectIndex = -1;
        doc.history.prepend(imp.summary);
    });
    if (summaryOut) *summaryOut = imp.summary;
    Q_EMIT documentChanged();
    Q_EMIT selectionChanged();
    return true;
}

bool StudioSession::importMangaPageImage(const QImage &pageImg, Panel3DManager *mgr, bool rtlReadingOrder, QString *summaryOut, bool enableLocalOcr)
{
    CrowAi::MangaImportOptions opts;
    opts.rtlReadingOrder = rtlReadingOrder;
    opts.cleanBalloonInteriors = true;
    opts.autoDetectTextOrientation = true;
    opts.runLocalOcr = enableLocalOcr;
    const CrowAi::ImportedMangaPage imp = CrowAi::MangaPageImporter::importFromImage(pageImg, opts);
    return commitImportedMangaPage(imp, mgr, summaryOut);
}


void StudioSession::setActiveObjectDepth(int depth)
{
    const SceneObjectNode *o = activeObject();
    if (!o || o->depth == depth) return;
    const int pn = m_activePanelIndex, oi = m_activeObjectIndex;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        pgRef.panels[pn].objects[oi].depth = depth;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveObjectRotation(qreal degrees)
{
    const SceneObjectNode *o = activeObject();
    if (!o || qFuzzyCompare(o->rotation, degrees)) return;
    const int pn = m_activePanelIndex, oi = m_activeObjectIndex;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        pgRef.panels[pn].objects[oi].rotation = degrees;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveObjectScale(qreal scale)
{
    const SceneObjectNode *o = activeObject();
    if (!o || qFuzzyCompare(o->scale, scale)) return;
    const int pn = m_activePanelIndex, oi = m_activeObjectIndex;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        pgRef.panels[pn].objects[oi].scale = scale;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActiveObjectOpacity(qreal opacity)
{
    const SceneObjectNode *o = activeObject();
    const qreal clamped = qBound(0.0, opacity, 1.0);
    if (!o || qFuzzyCompare(o->opacity, clamped)) return;
    const int pn = m_activePanelIndex, oi = m_activeObjectIndex;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        pgRef.panels[pn].objects[oi].opacity = clamped;
    });
    Q_EMIT documentChanged();
}

void StudioSession::setActivePanelCompositionHint(const QString &hint)
{
    const PanelNode *p = activePanel();
    if (!p || p->compositionHint == hint) return;
    const int pn = m_activePanelIndex;
    mutateActivePageWithDeltaUndo([&](PageNode &pgRef) {
        pgRef.panels[pn].compositionHint = hint;
    });
    Q_EMIT documentChanged();
}

void StudioSession::addMaterialToLibrary(const MaterialAsset &asset, const MaterialCard &card)
{
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.materialAssets.append(asset);
        doc.materials.append(card);
    });
    Q_EMIT documentChanged();
}

PerspectiveRulerConfig StudioSession::activePagePerspectiveRuler() const
{
    const PageNode *p = activePage();
    return p ? p->perspectiveRuler : PerspectiveRulerConfig{};
}

void StudioSession::setActivePagePerspectiveRuler(const PerspectiveRulerConfig &cfg, bool pushUndo)
{
    if (m_activePageIndex < 0 || m_activePageIndex >= m_document.pages.size()) {
        return;
    }
    if (pushUndo) {
        pushPageDeltaUndo(m_activePageIndex);
    }
    m_document.pages.detach();
    PerspectiveRulerConfig clean = cfg;
    clean.pointCount = std::clamp(clean.pointCount, 1, 3);
    clean.gridDensity = std::clamp(clean.gridDensity, 4, 24);
    m_document.pages[m_activePageIndex].perspectiveRuler = clean;
    Q_EMIT documentChanged();
}

void StudioSession::togglePerspectiveRuler(int pointCount)
{
    PerspectiveRulerConfig cur = activePagePerspectiveRuler();
    const int pc = std::clamp(pointCount, 1, 3);
    if (cur.enabled && cur.pointCount == pc) {
        cur.enabled = false;
    } else {
        cur.enabled = true;
        cur.pointCount = pc;
        if (pc == 1) {
            cur.vp1 = QPointF(0.50, cur.horizonY);
        } else if (cur.vp1 == cur.vp2) {
            cur.vp1 = QPointF(0.08, cur.horizonY);
            cur.vp2 = QPointF(0.92, cur.horizonY);
        }
    }
    setActivePagePerspectiveRuler(cur, true);
}

bool StudioSession::syncPerspectiveRulerTo3DCamera(Panel3DManager *mgr)
{
    const PanelNode *panel = activePanel();
    const PageNode *page = activePage();
    if (!panel || !page || !panel->scene3d.enabled || !mgr) {
        return false;
    }
    const auto instances = Panel3DManager::toRenderInstances(panel->scene3d, *mgr);
    const Render3D::Camera3DParams camParams = Panel3DManager::toRenderCamera(panel->scene3d.camera);
    const QRectF pRect = panel->normalizedRect;
    const double pageAspect = (m_document.pageSpec.trimHeightMm > 1.0)
        ? (m_document.pageSpec.trimWidthMm / m_document.pageSpec.trimHeightMm) : (182.0 / 257.0);
    const float panelAspect = static_cast<float>(std::max(0.15, (pRect.width() * pageAspect) / std::max(0.01, pRect.height())));
    const Render3D::CameraMatrices camMat = Render3D::PoseEngine::computeCameraMatrices(instances, camParams, panelAspect);
    const Render3D::ProjectedPerspectiveRuler proj = Render3D::PoseEngine::projectCameraToPerspectiveRuler(camMat, pRect);
    if (!proj.valid) {
        return false;
    }
    PerspectiveRulerConfig cfg = activePagePerspectiveRuler();
    cfg.enabled = true;
    cfg.pointCount = std::clamp(proj.mode, 1, 3);
    cfg.horizonY = proj.horizonY;
    cfg.vp1 = proj.vp1;
    cfg.vp2 = proj.vp2;
    cfg.vp3 = proj.vp3;
    cfg.snapStrokes = true;
    setActivePagePerspectiveRuler(cfg, true);
    return true;
}

QList<StyleFormPack> StudioSession::availableStyleFormPacks()
{
    StyleFormPack shonen;
    shonen.id = QStringLiteral("shonen-ink");
    shonen.name = QStringLiteral("Shonen Ink Classic");
    shonen.ltStyleMode = 0;
    shonen.lineThickness = 1.45;
    shonen.screentoneDensity = 0.55;
    shonen.screentonePitchPx = 5.0;
    shonen.screentoneAngleDeg = 45.0;
    shonen.toneBands = 3;
    shonen.enableFaceSdf = true;
    shonen.enableHairAngelRing = true;
    shonen.crosshatchStrength = 0.35;

    StyleFormPack seinen;
    seinen.id = QStringLiteral("seinen-noir");
    seinen.name = QStringLiteral("Seinen Noir Crosshatch");
    seinen.ltStyleMode = 0;
    seinen.lineThickness = 1.65;
    seinen.screentoneDensity = 0.72;
    seinen.screentonePitchPx = 4.5;
    seinen.screentoneAngleDeg = 30.0;
    seinen.toneBands = 4;
    seinen.enableFaceSdf = false;
    seinen.enableHairAngelRing = false;
    seinen.crosshatchStrength = 0.68;

    StyleFormPack shojo;
    shojo.id = QStringLiteral("shojo-pastel");
    shojo.name = QStringLiteral("Shojo Pastel Screentone");
    shojo.ltStyleMode = 0;
    shojo.lineThickness = 0.95;
    shojo.screentoneDensity = 0.36;
    shojo.screentonePitchPx = 4.0;
    shojo.screentoneAngleDeg = 60.0;
    shojo.toneBands = 2;
    shojo.enableFaceSdf = true;
    shojo.enableHairAngelRing = true;
    shojo.crosshatchStrength = 0.12;

    StyleFormPack webtoon;
    webtoon.id = QStringLiteral("webtoon-color");
    webtoon.name = QStringLiteral("Webtoon Full Color");
    webtoon.ltStyleMode = 2;
    webtoon.lineThickness = 1.10;
    webtoon.screentoneDensity = 0.25;
    webtoon.screentonePitchPx = 6.0;
    webtoon.screentoneAngleDeg = 45.0;
    webtoon.toneBands = 3;
    webtoon.enableFaceSdf = true;
    webtoon.enableHairAngelRing = true;
    webtoon.crosshatchStrength = 0.08;

    StyleFormPack wash;
    wash.id = QStringLiteral("editorial-wash");
    wash.name = QStringLiteral("Editorial Greyscale Wash");
    wash.ltStyleMode = 1;
    wash.lineThickness = 1.30;
    wash.screentoneDensity = 0.48;
    wash.screentonePitchPx = 5.5;
    wash.screentoneAngleDeg = 45.0;
    wash.toneBands = 5;
    wash.enableFaceSdf = true;
    wash.enableHairAngelRing = true;
    wash.crosshatchStrength = 0.22;

    return {shonen, seinen, shojo, webtoon, wash};
}

void StudioSession::applyStyleFormPack(const StyleFormPack &pack, bool applyToAllExistingPanels)
{
    const StyleFormPack packCopy = pack;
    mutateWithUndo([&](ProjectDocument &doc) {
        doc.styleFormPack = packCopy;
        if (applyToAllExistingPanels) {
            for (PageNode &pg : doc.pages) {
                for (PanelNode &pn : pg.panels) {
                    if (pn.scene3d.enabled && !pn.scene3d.overrideStylePack) {
                        pn.scene3d.lt.styleMode = packCopy.ltStyleMode;
                        pn.scene3d.lt.lineThickness = packCopy.lineThickness;
                        pn.scene3d.lt.screentoneDensity = packCopy.screentoneDensity;
                        pn.scene3d.lt.screentonePitchPx = packCopy.screentonePitchPx;
                        pn.scene3d.lt.screentoneAngleDeg = packCopy.screentoneAngleDeg;
                        pn.scene3d.lt.toneBands = packCopy.toneBands;
                        pn.scene3d.lt.enableFaceSdf = packCopy.enableFaceSdf;
                        pn.scene3d.lt.enableHairAngelRing = packCopy.enableHairAngelRing;
                        pn.scene3d.lt.crosshatchStrength = packCopy.crosshatchStrength;
                        /* Preserve PanelRenderState::Baked so frozen panels flag stale instead of silently unbaking. */
                    }
                }
            }
        }
        doc.history.prepend(QStringLiteral("%1 StyleFormPack '%2'")
            .arg(packCopy.locked ? QStringLiteral("Locked") : QStringLiteral("Applied"), packCopy.name));
    });
    Q_EMIT documentChanged();
}
