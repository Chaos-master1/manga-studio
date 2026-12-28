#include "SelfTestV12.h"

#include "DocumentModel.h"
#include "LocalAiDock.h"
#include "MainWindow.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "core/log/StudioLog.h"
#include "core/text/JapaneseTextShaper.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../ai/MangaWorldEngine.h"
#include "../ai/OnnxAiEngine.h"

#include <QApplication>
#include <QComboBox>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSet>
#include <QTemporaryDir>

int runSelfTestV12(int &verifiedAssertions)
{
    /* #398: One-Shot Manga Engine — 6 distinct layouts, Visual Bible, 5 balloon shapes, silent ma beats, 0 continuity issues */
    {
        CrowAi::OneShotSpec spec;
        spec.storyPreset = QStringLiteral("vermilion_watch");
        spec.targetPages = 6;
        spec.enableJapaneseVerticalText = false;
        const ProjectDocument doc = CrowAi::MangaWorldEngine::generateOneShotManga(spec);
        const CrowAi::ContinuityReport rep = CrowAi::MangaWorldEngine::auditContinuity(doc);

        QSet<QString> layoutSigs;
        QSet<QString> balloonShapes;
        int silentPanels = 0;
        int sfxCount = 0;
        int totalPanels = 0;
        for (const PageNode &pg : doc.pages) {
            QStringList sigParts;
            for (const PanelNode &pn : pg.panels) {
                ++totalPanels;
                sigParts.append(QStringLiteral("%1,%2,%3,%4,%5")
                    .arg(qRound(pn.normalizedRect.x() * 100))
                    .arg(qRound(pn.normalizedRect.y() * 100))
                    .arg(qRound(pn.normalizedRect.width() * 100))
                    .arg(qRound(pn.normalizedRect.height() * 100))
                    .arg(pn.polygonCorners.size()));
                if (pn.balloons.isEmpty()) ++silentPanels;
                sfxCount += static_cast<int>(pn.objects.size());
                for (const SpeechBalloonNode &bn : pn.balloons) {
                    balloonShapes.insert(bn.styleName);
                }
            }
            layoutSigs.insert(sigParts.join(QLatin1Char('|')));
        }
        bool allHaveAnchors = (doc.cast.size() >= 3);
        for (const CharacterCard &cc : doc.cast) {
            if (cc.styleAnchors.isEmpty()) allHaveAnchors = false;
        }

        CrowAi::OneShotSpec cSpec;
        cSpec.storyPreset = QStringLiteral("custom");
        cSpec.customScript = QStringLiteral(
            "A courier dashes across the neon rain. The envelope glows with a crimson crest.\n"
            "An assassin blocks the rooftop stair. Draw your blade.\n"
            "Dawn breaks over the shrine as the truth is delivered.");
        cSpec.targetPages = 4;
        const ProjectDocument customDoc = CrowAi::MangaWorldEngine::generateOneShotManga(cSpec);
        const CrowAi::ContinuityReport customRep = CrowAi::MangaWorldEngine::auditContinuity(customDoc);

        const bool ok = (doc.pages.size() == 6)
            && (totalPanels >= 22)
            && (layoutSigs.size() == 6)
            && allHaveAnchors
            && (balloonShapes.size() >= 5)
            && (silentPanels >= 2)
            && (sfxCount >= 5)
            && rep.passed
            && (customDoc.pages.size() == 4)
            && customRep.passed;

        if (!ok) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 398: pages=%1 panels=%2 sigs=%3 anchors=%4 shapes=%5 silent=%6 sfx=%7 cont=%8(%9) custom=%10/%11")
                    .arg(doc.pages.size()).arg(totalPanels).arg(layoutSigs.size()).arg(allHaveAnchors)
                    .arg(balloonShapes.size()).arg(silentPanels).arg(sfxCount)
                    .arg(rep.passed).arg(rep.issues.size())
                    .arg(customDoc.pages.size()).arg(customRep.passed));
            return 175;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 398 [v12.0 OneShotEngine]: 6p/%1 panels, %2 layouts, %3 shapes, %4 silent, cont=PASS.")
                .arg(totalPanels).arg(layoutSigs.size()).arg(balloonShapes.size()).arg(silentPanels));
        ++verifiedAssertions;
    }

    /* #399: Visual Bible styleAnchors prompt synthesis (0/1/2 chars, CLIP budget) & shot-adaptive ControlNet */
    {
        CrowAi::OneShotSpec spec;
        spec.targetPages = 6;
        const ProjectDocument doc = CrowAi::MangaWorldEngine::generateOneShotManga(spec);

        const QString p0_0 = CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(
            doc.pages[0].panels[0], doc, QStringLiteral("Shonen Jump B&W"));
        const QString p1_2 = CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(
            doc.pages[1].panels[2], doc, QStringLiteral("Shonen Jump B&W"));
        const QString p0_3 = CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(
            doc.pages[0].panels[3], doc, QStringLiteral("Shonen Jump B&W"));
        const QString p5_2 = CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(
            doc.pages[5].panels[2], doc, QStringLiteral("Shonen Jump B&W"));

        const int p0_3Words = p0_3.split(QLatin1Char(' '), Qt::SkipEmptyParts).size();
        const bool anchorsOk = p0_0.contains(QLatin1String("wire-frame glasses"), Qt::CaseInsensitive)
            && p0_0.contains(QLatin1String("detective office"), Qt::CaseInsensitive)
            && p1_2.contains(QLatin1String("scenery"), Qt::CaseInsensitive)
            && p1_2.contains(QLatin1String("rainy alley"), Qt::CaseInsensitive)
            && p0_3.contains(QLatin1String("2people"), Qt::CaseInsensitive)
            && p0_3.contains(QLatin1String("on left"), Qt::CaseInsensitive)
            && p0_3.contains(QLatin1String("on right"), Qt::CaseInsensitive)
            && p5_2.contains(QLatin1String("torii gate"), Qt::CaseInsensitive)
            && p0_3Words <= 58;

        const auto tClose = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(doc.pages[0].panels[1]);
        const auto tWide = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(doc.pages[1].panels[2]);
        const auto tAct = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(doc.pages[2].panels[0]);
        const auto tMed = CrowAi::LocalDiffusionBridge::recommendControlNetTuning(doc.pages[0].panels[3]);
        const bool tuningOk = (tClose.shotClass == QLatin1String("closeup")
            && tWide.shotClass == QLatin1String("wide")
            && tAct.shotClass == QLatin1String("action")
            && tMed.shotClass == QLatin1String("medium")
            && tClose.depthEnd < tAct.depthEnd);

        if (!anchorsOk || !tuningOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 399: anchors=%1 words=%2 tuning=%3 [%4/%5/%6/%7] p0_3='%8'")
                    .arg(anchorsOk).arg(p0_3Words).arg(tuningOk)
                    .arg(tClose.shotClass, tWide.shotClass, tAct.shotClass, tMed.shotClass, p0_3));
            return 176;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 399 [v12.0 VisualBible+ShotControlNet]: anchors=OK words=%1 classes=close/wide/action/medium.")
                .arg(p0_3Words));
        ++verifiedAssertions;
    }

    /* #400: AI layer ordering strictly below Effects/Drawing + single-undo applyChapterAiFinishes */
    {
        QTemporaryDir tmp;
        Panel3DManager mgr;
        mgr.setProjectBlobsRoot(tmp.filePath(QStringLiteral("blobs")));

        CrowAi::OneShotSpec spec;
        spec.targetPages = 6;
        StudioSession sess;
        sess.replaceDocument(CrowAi::MangaWorldEngine::generateOneShotManga(spec), 0, 0);
        const int p0Before = static_cast<int>(sess.document().pages[0].layers.size());
        const int p1Before = static_cast<int>(sess.document().pages[1].layers.size());

        QImage imA(48, 48, QImage::Format_RGBA8888); imA.fill(QColor(210, 210, 210));
        QImage imB(48, 48, QImage::Format_RGBA8888); imB.fill(QColor(170, 170, 170));
        QString err;
        const bool okApply = sess.applyChapterAiFinishes(
            &mgr,
            {
                {0, {{0, imA}, {3, imB}}},
                {1, {{2, imA}, {4, imB}}}
            },
            QStringLiteral("oneshot_test"),
            &err);

        auto idxOf = [](const PageNode &pg, const QString &nameOrId, bool byId) -> int {
            for (int i = 0; i < pg.layers.size(); ++i) {
                if (byId ? (pg.layers[i].id == nameOrId)
                         : (pg.layers[i].name.compare(nameOrId, Qt::CaseInsensitive) == 0)) {
                    return i;
                }
            }
            return -1;
        };
        const PageNode &pg0 = sess.document().pages[0];
        const PageNode &pg1 = sess.document().pages[1];
        const int ai0 = idxOf(pg0, QStringLiteral("ai-finish-%1").arg(pg0.panels[0].id), true);
        const int eff0 = idxOf(pg0, QStringLiteral("Effects"), false);
        const int drw0 = idxOf(pg0, QStringLiteral("Drawing"), false);
        const int ai1 = idxOf(pg1, QStringLiteral("ai-finish-%1").arg(pg1.panels[2].id), true);
        const int eff1 = idxOf(pg1, QStringLiteral("Effects"), false);
        const bool orderOk = (ai0 >= 0 && eff0 >= 0 && drw0 >= 0 && ai0 < eff0 && ai0 < drw0
            && ai1 >= 0 && eff1 >= 0 && ai1 < eff1);
        const bool canUndo = sess.canUndo();
        sess.undo();
        const bool undoneOk = (sess.document().pages[0].layers.size() == p0Before
            && sess.document().pages[1].layers.size() == p1Before);

        if (!okApply || !orderOk || !canUndo || !undoneOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 400: ok=%1 ai0=%2 eff0=%3 drw0=%4 undo=%5/%6 err=%7")
                    .arg(okApply).arg(ai0).arg(eff0).arg(drw0).arg(canUndo).arg(undoneOk).arg(err));
            return 177;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 400 [v12.0 LayerOrder+ChapterBatchUndo]: aiIdx=%1 < Effects=%2 < Drawing=%3 undo=OK.")
                .arg(ai0).arg(eff0).arg(drw0));
        ++verifiedAssertions;
    }

    /* #401: v12.1 regression guards — path-text auto-fit, RGBA ink Edge IoU, regional prompt isolation */
    {
        /* (a) Narrow arc path auto-fits "THE VERMILION WATCH - FIN" without piling glyphs at t=1.0 */
        QPainterPath narrowArc;
        narrowArc.moveTo(10.0, 40.0);
        narrowArc.quadTo(160.0, 32.0, 310.0, 40.0);
        JapaneseTextShaper::VerticalLayoutOptions pOpts;
        pOpts.fontFamily = QStringLiteral("Segoe UI");
        pOpts.fontSizePx = 28.0;
        pOpts.bold = true;
        const JapaneseTextShaper::ShapedPathText pRes =
            JapaneseTextShaper::layoutTextOnPath(QStringLiteral("THE VERMILION WATCH - FIN"), narrowArc, pOpts);
        const bool pathFitOk = pRes.usedHarfBuzz
            && pRes.shapedGlyphCount >= 20
            && !pRes.glyphPath.isEmpty()
            && pRes.glyphPath.boundingRect().width() <= narrowArc.length() * 1.15;

        /* (b) Transparent RGBA inkLayer matches opaque white-bg inkLayer with Edge IoU >= 0.90 */
        QImage inkAlpha(128, 128, QImage::Format_RGBA8888);
        inkAlpha.fill(Qt::transparent);
        {
            QPainter pa(&inkAlpha);
            pa.setPen(QPen(Qt::black, 4));
            pa.drawRect(24, 20, 80, 88);
            pa.drawEllipse(44, 40, 40, 40);
        }
        QImage inkOpaque(128, 128, QImage::Format_RGBA8888);
        inkOpaque.fill(Qt::white);
        {
            QPainter po(&inkOpaque);
            po.drawImage(0, 0, inkAlpha);
        }
        const double alphaIou = CrowAi::OnnxAiEngine::computeStructuralEdgeIoU(inkAlpha, inkOpaque);
        const bool alphaOk = (alphaIou >= 0.90);

        /* (c) Regional prompt isolation on P1.4 (Kaito left, Reina right) */
        CrowAi::OneShotSpec spec;
        spec.targetPages = 6;
        const ProjectDocument doc = CrowAi::MangaWorldEngine::generateOneShotManga(spec);
        const QStringList regs = CrowAi::LocalDiffusionBridge::buildRegionalPromptsForPanel(
            doc.pages[0].panels[3], doc, QStringLiteral("Shonen Jump B&W"));
        const bool regOk = (regs.size() == 2)
            && regs[0].contains(QLatin1String("wire-frame glasses"), Qt::CaseInsensitive)
            && !regs[0].contains(QLatin1String("bob cut"), Qt::CaseInsensitive)
            && regs[1].contains(QLatin1String("bob cut"), Qt::CaseInsensitive)
            && !regs[1].contains(QLatin1String("wire-frame glasses"), Qt::CaseInsensitive);

        /* (d) Empty scenery establishing shot with stage set prop (P4.4) injects NO phantom mannequin */
        Panel3DManager p3dMgr;
        const auto p44Inst = Panel3DManager::toRenderInstances(doc.pages[3].panels[3].scene3d, p3dMgr);
        const bool noPhantomOk = (p44Inst.size() == 1);

        if (!pathFitOk || !alphaOk || !regOk || !noPhantomOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 401: pathFit=%1(n=%2 w=%3 len=%4) alphaIoU=%5 reg=%6 p44Inst=%7 [L='%8' R='%9']")
                    .arg(pathFitOk).arg(pRes.shapedGlyphCount)
                    .arg(pRes.glyphPath.boundingRect().width(), 0, 'f', 1)
                    .arg(narrowArc.length(), 0, 'f', 1)
                    .arg(alphaIou, 0, 'f', 3)
                    .arg(regOk)
                    .arg(p44Inst.size())
                    .arg(regs.value(0), regs.value(1)));
            return 178;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 401 [v12.1 PathFit+AlphaIoU+RegionalPrompts+NoPhantom]: glyphs=%1 w=%2 alphaIoU=%3 reg=OK p44Inst=%4.")
                .arg(pRes.shapedGlyphCount)
                .arg(pRes.glyphPath.boundingRect().width(), 0, 'f', 1)
                .arg(alphaIou, 0, 'f', 2)
                .arg(p44Inst.size()));
        ++verifiedAssertions;
    }

    return 0;
}

int runSelfTestGuiV12(int &guiVerified)
{
    /* G57: LocalAiDock One-Shot button and Vermilion Watch preset */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        QApplication::processEvents();

        auto *dock = win.findChild<LocalAiDock *>();
        auto *osBtn = dock ? dock->findChild<QPushButton *>(QStringLiteral("aiRenderOneShotBtn")) : nullptr;
        auto *presetCombo = dock ? dock->findChild<QComboBox *>(QStringLiteral("worldChapterPresetCombo")) : nullptr;
        const bool hasOneShotPreset = presetCombo
            && presetCombo->findData(QStringLiteral("vermilion_watch_oneshot")) >= 0;

        if (!dock || !osBtn || !hasOneShotPreset) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G57: dock=%1 osBtn=%2 preset=%3")
                    .arg(dock != nullptr).arg(osBtn != nullptr).arg(hasOneShotPreset));
            return 87;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G57 [v12.0 LocalAiDock OneShotControls]: osBtn=OK preset=OK."));
        ++guiVerified;
    }
    return 0;
}
