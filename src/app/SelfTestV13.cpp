#include "SelfTestV13.h"

#include "DocumentModel.h"
#include "LocalAiDock.h"
#include "MainWindow.h"
#include "Panel3DManager.h"
#include "ProjectStore.h"
#include "core/log/StudioLog.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../ai/MangaWorldEngine.h"

#include <QApplication>
#include <QCheckBox>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QTemporaryDir>

int runSelfTestV13(int &verifiedAssertions)
{
    /* #402: 3D-Exact Character Head Projection & Face Detailer Target Synthesis */
    {
        CrowAi::OneShotSpec spec;
        spec.storyPreset = QStringLiteral("vermilion_watch");
        spec.targetPages = 6;
        const ProjectDocument doc = CrowAi::MangaWorldEngine::generateOneShotManga(spec);
        Panel3DManager mgr;

        const QList<ProjectedHeadBox> hP44 = Panel3DManager::projectCharacterHeadBoxes(
            doc.pages[3].panels[3].scene3d, 1080, 458, mgr);
        const QList<ProjectedHeadBox> hP12 = Panel3DManager::projectCharacterHeadBoxes(
            doc.pages[0].panels[1].scene3d, 648, 509, mgr);
        const QList<ProjectedHeadBox> hP14 = Panel3DManager::projectCharacterHeadBoxes(
            doc.pages[0].panels[3].scene3d, 1080, 509, mgr);
        const QList<ProjectedHeadBox> hP33 = Panel3DManager::projectCharacterHeadBoxes(
            doc.pages[2].panels[2].scene3d, 528, 509, mgr);

        const bool projCountsOk = hP44.isEmpty()
            && (hP12.size() == 1)
            && (hP14.size() == 2)
            && (hP14[0].centerX <= hP14[1].centerX)
            && (hP33.size() == 2)
            && (hP33[0].centerX <= hP33[1].centerX);

        const QList<CrowAi::FaceDetailRegion> targetsP33 =
            CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                doc.pages[2].panels[2], doc, QStringLiteral("Shonen Jump B&W"), mgr, 528, 509, 2402);

        /* Close-up panel check: P2.5 (or synthetic tight close-up where head fills > 28% height) is skipped */
        PanelNode closePanel = doc.pages[0].panels[1];
        closePanel.scene3d.camera.distance = 0.65;
        const QList<ProjectedHeadBox> hClose = Panel3DManager::projectCharacterHeadBoxes(
            closePanel.scene3d, 600, 600, mgr);
        const QList<CrowAi::FaceDetailRegion> targetsClose =
            CrowAi::LocalDiffusionBridge::buildFaceDetailerTargetsForPanel(
                closePanel, doc, QStringLiteral("Shonen Jump B&W"), mgr, 600, 600, 1000);

        bool p33SoloOk = (targetsP33.size() == 2);
        if (p33SoloOk) {
            for (const auto &fr : targetsP33) {
                if (!fr.prompt.contains(QLatin1String("solo"), Qt::CaseInsensitive)
                    || fr.normalizedCropBox.width() <= 0.05
                    || fr.normalizedCropBox.height() <= 0.05) {
                    p33SoloOk = false;
                }
            }
            /* Kaito left, Renji right — no cross-contamination */
            p33SoloOk = p33SoloOk
                && !targetsP33[0].prompt.contains(QLatin1String("ronin"), Qt::CaseInsensitive)
                && !targetsP33[1].prompt.contains(QLatin1String("wire-frame glasses"), Qt::CaseInsensitive);
        }

        const bool closeSkippedOk = hClose.isEmpty()
            || (hClose[0].normalizedRect.height() > 0.28 && targetsClose.isEmpty());

        if (!projCountsOk || !p33SoloOk || !closeSkippedOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 402: p44=%1 p12=%2 p14=%3 p33=%4 tP33=%5 solo=%6 closeH=%7 tClose=%8")
                    .arg(hP44.size()).arg(hP12.size()).arg(hP14.size()).arg(hP33.size())
                    .arg(targetsP33.size()).arg(p33SoloOk)
                    .arg(hClose.isEmpty() ? 0.0 : hClose[0].normalizedRect.height(), 0, 'f', 3)
                    .arg(targetsClose.size()));
            return 179;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 402 [v13.0 3DFaceDetailer]: p44=0 p12=1 p14=2 p33=2 tP33=2(solo) closeSkipped=OK."));
        ++verifiedAssertions;
    }

    /* #403: Structured Manga Script Director + .crow round-trip of per-panel AI director fields */
    {
        CrowAi::OneShotSpec sSpec;
        sSpec.storyPreset = QStringLiteral("custom");
        sSpec.title = QStringLiteral("SCRIPTED NOIR TEST");
        sSpec.targetPages = 4;
        sSpec.customScript = QStringLiteral(
            "[SCENE: detective_office]\n"
            "NARRATOR: Midnight fell across Shinjuku precinct.\n"
            "KAITO (whisper): Someone unlocked the archive before me...\n"
            "REINA (thought): He still hasn't checked the brass seal.\n"
            "[SCENE: rainy_alley]\n"
            "[SILENT: Pouring rain over stone lanterns.]\n"
            "RENJI (shout): Stop right there! Draw your blade!\n"
            "SFX: SHING!!\n"
            "Kaito confronts Renji across the wet alley stones.\n"
            "[SCENE: shrine_courtyard]\n"
            "KAITO (determined): The dawn bell tells the truth.\n");

        ProjectDocument sDoc = CrowAi::MangaWorldEngine::generateOneShotManga(sSpec);
        const CrowAi::ContinuityReport sRep = CrowAi::MangaWorldEngine::auditContinuity(sDoc);

        QSet<QString> balloonStyles;
        int silentPanels = 0;
        int sfxObjects = 0;
        QSet<QString> usedSets;
        for (const PageNode &pg : sDoc.pages) {
            for (const PanelNode &pn : pg.panels) {
                if (pn.balloons.isEmpty()) ++silentPanels;
                sfxObjects += static_cast<int>(pn.objects.size());
                for (const SpeechBalloonNode &bn : pn.balloons) balloonStyles.insert(bn.styleName);
                for (const auto &pr : pn.scene3d.props) {
                    const QString pk = pr.propKey.trimmed().toLower();
                    if (pk.startsWith(QLatin1String("set/")) || pk.startsWith(QLatin1String("builtin://set/"))) {
                        usedSets.insert(pk);
                    }
                }
            }
        }

        /* Verify ProjectStore round-trip of v13.0 per-panel AI director settings */
        PanelScene3D &ps = sDoc.pages[0].panels[0].scene3d;
        ps.aiRenderSeed = 4242;
        ps.aiPromptOverride = QStringLiteral("solo, 1boy, dramatic rim lighting, masterpiece");
        ps.aiEnableFaceDetailer = false;
        ps.aiEnableRegionalAttention = false;

        QTemporaryDir tmp;
        ProjectStore store(tmp.path());
        QString saveErr;
        const bool saved = store.saveStudioSession(sDoc, 0, 0, &saveErr);
        const StudioBootstrapState boot = saved ? store.ensureStudioSession(false) : StudioBootstrapState{};
        const ProjectDocument &loaded = boot.document;
        const bool loadedOk = saved && !boot.recoveredCorruptSession && !loaded.pages.isEmpty();
        const QString loadErr = boot.recoveredCorruptSession ? QStringLiteral("recoveredCorruptSession") : QString();
        const bool aiFieldsOk = loadedOk
            && !loaded.pages.isEmpty() && !loaded.pages[0].panels.isEmpty()
            && loaded.pages[0].panels[0].scene3d.aiRenderSeed == 4242
            && loaded.pages[0].panels[0].scene3d.aiPromptOverride == QStringLiteral("solo, 1boy, dramatic rim lighting, masterpiece")
            && loaded.pages[0].panels[0].scene3d.aiEnableFaceDetailer == false
            && loaded.pages[0].panels[0].scene3d.aiEnableRegionalAttention == false;

        const bool scriptOk = (sDoc.pages.size() == 4)
            && (balloonStyles.size() >= 4)
            && (silentPanels >= 1)
            && (sfxObjects >= 1)
            && (usedSets.size() >= 3)
            && sRep.passed;

        if (!scriptOk || !aiFieldsOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 403: pages=%1 styles=%2 silent=%3 sfx=%4 sets=%5 cont=%6(%7) aiRT=%8 saveErr=%9 loadErr=%10")
                    .arg(sDoc.pages.size()).arg(balloonStyles.size()).arg(silentPanels)
                    .arg(sfxObjects).arg(usedSets.size()).arg(sRep.passed).arg(sRep.issues.size())
                    .arg(aiFieldsOk).arg(saveErr, loadErr));
            return 180;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 403 [v13.0 ScriptDirector+AiRoundTrip]: styles=%1 silent=%2 sfx=%3 sets=%4 cont=PASS aiRT=OK.")
                .arg(balloonStyles.size()).arg(silentPanels).arg(sfxObjects).arg(usedSets.size()));
        ++verifiedAssertions;
    }

    /* #404: Visual Bible Cast Reference Sheet Generator (3x3 turnaround + solo anchors + 0 continuity issues) */
    {
        const ProjectDocument sheetDoc = CrowAi::MangaWorldEngine::generateCastReferenceSheetDoc(ProjectDocument{});
        const CrowAi::ContinuityReport rep = CrowAi::MangaWorldEngine::auditContinuity(sheetDoc);
        bool allSoloPrompts = (sheetDoc.pages.size() == 1) && (sheetDoc.pages[0].panels.size() == 9);
        if (allSoloPrompts) {
            for (const PanelNode &pn : sheetDoc.pages[0].panels) {
                const QString pr = CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(
                    pn, sheetDoc, QStringLiteral("Shonen Jump B&W"));
                if (pn.scene3d.characters.size() != 1 || !pr.contains(QLatin1String("solo"), Qt::CaseInsensitive)) {
                    allSoloPrompts = false;
                }
            }
        }
        if (!allSoloPrompts || !rep.passed) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 404: pages=%1 panels=%2 solo=%3 cont=%4(%5)")
                    .arg(sheetDoc.pages.size())
                    .arg(sheetDoc.pages.isEmpty() ? 0 : sheetDoc.pages[0].panels.size())
                    .arg(allSoloPrompts).arg(rep.passed).arg(rep.issues.size()));
            return 181;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 404 [v13.0 CastReferenceSheet]: 1p/9 panels, solo anchors=OK, cont=PASS."));
        ++verifiedAssertions;
    }

    return 0;
}

int runSelfTestGuiV13(int &guiVerified)
{
    /* G58: LocalAiDock v13.0 surgical AI director controls */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        QApplication::processEvents();

        auto *dock = win.findChild<LocalAiDock *>();
        auto *rerollBtn = dock ? dock->findChild<QPushButton *>(QStringLiteral("aiRerollPanelBtn")) : nullptr;
        auto *faceBtn = dock ? dock->findChild<QPushButton *>(QStringLiteral("aiFaceDetailBtn")) : nullptr;
        auto *fdCheck = dock ? dock->findChild<QCheckBox *>(QStringLiteral("aiFaceDetailerCheck")) : nullptr;
        auto *regCheck = dock ? dock->findChild<QCheckBox *>(QStringLiteral("aiRegionalAttnCheck")) : nullptr;
        auto *seedSpin = dock ? dock->findChild<QSpinBox *>(QStringLiteral("aiSeedSpin")) : nullptr;

        if (!dock || !rerollBtn || !faceBtn || !fdCheck || !regCheck || !seedSpin) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G58: dock=%1 reroll=%2 face=%3 fd=%4 reg=%5 seed=%6")
                    .arg(dock != nullptr).arg(rerollBtn != nullptr).arg(faceBtn != nullptr)
                    .arg(fdCheck != nullptr).arg(regCheck != nullptr).arg(seedSpin != nullptr));
            return 88;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G58 [v13.0 LocalAiDock SurgicalControls]: reroll/face/fd/reg/seed=OK."));
        ++guiVerified;
    }
    return 0;
}
