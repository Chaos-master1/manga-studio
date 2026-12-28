#include "SelfTestV11.h"

#include "DocumentModel.h"
#include "LocalAiDock.h"
#include "MainWindow.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "StudioSession.h"
#include "core/log/StudioLog.h"
#include "../ai/LocalDiffusionBridge.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QImage>
#include <QPainter>
#include <QPushButton>
#include <QTemporaryDir>

int runSelfTestV11(int &verifiedAssertions)
{
    /* #395: SDXL aspect bucket snapping & panel prompt synthesis */
    {
        const QSize sq = CrowAi::LocalDiffusionBridge::snapSdxlBucket(1024, 1024);
        const QSize wide = CrowAi::LocalDiffusionBridge::snapSdxlBucket(1600, 900);
        const QSize tall = CrowAi::LocalDiffusionBridge::snapSdxlBucket(600, 1100);
        const bool bucketsOk = (sq == QSize(1024, 1024) && wide == QSize(1344, 768) && tall == QSize(768, 1344));

        const ProjectDocument starter = makeCrowStudioStarterDocument();
        const QString promptP2 = CrowAi::LocalDiffusionBridge::buildMangaPromptForPanel(
            starter.pages[0].panels[1], starter, QStringLiteral("Shonen Jump B&W"));
        const bool promptOk = promptP2.contains(QLatin1String("katana"), Qt::CaseInsensitive)
            && promptP2.contains(QLatin1String("drawing sword"), Qt::CaseInsensitive)
            && promptP2.contains(QLatin1String("g-pen"), Qt::CaseInsensitive);

        if (!bucketsOk || !promptOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 395: buckets=%1 prompt=%2 text='%3'")
                    .arg(bucketsOk).arg(promptOk).arg(promptP2));
            return 172;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 395 [v11.0 EliteMangaPrompt+Buckets]: wide=1344x768 tall=768x1344 prompt=OK."));
        ++verifiedAssertions;
    }

    /* #396: Real Manga Lettering, Dialogue Oval resolution & starter Page 1 visual unity */
    {
        const ProjectDocument starter = makeCrowStudioStarterDocument();
        const bool unityOk = (starter.pages[0].panels.size() == 3
            && starter.pages[0].panels[0].scene3d.lt.styleMode == 0
            && starter.pages[0].panels[1].scene3d.lt.styleMode == 0
            && starter.pages[0].panels[2].scene3d.lt.styleMode == 0);

        SpeechBalloonNode bOval;
        bOval.id = QStringLiteral("b-oval");
        bOval.text = QStringLiteral("TEST");
        bOval.styleName = QStringLiteral("Dialogue oval");
        bOval.normalizedRect = QRectF(0.10, 0.10, 0.40, 0.30);
        bOval.tailAnchor = QPointF(0.30, 0.40);

        SpeechBalloonNode bRounded = bOval;
        bRounded.styleName = QStringLiteral("Rounded");

        PageRenderOptions opts;
        opts.burnText = false;
        const QRectF pageRect(0, 0, 400, 400);
        QImage imgOval(400, 400, QImage::Format_RGBA8888);
        imgOval.fill(Qt::transparent);
        { QPainter p(&imgOval); PageRenderer::renderBalloon(p, bOval, pageRect, opts, false); }
        QImage imgRound(400, 400, QImage::Format_RGBA8888);
        imgRound.fill(Qt::transparent);
        { QPainter p(&imgRound); PageRenderer::renderBalloon(p, bRounded, pageRect, opts, false); }

        int diffPx = 0;
        for (int y = 0; y < 400; ++y) {
            const uchar *r1 = imgOval.constScanLine(y);
            const uchar *r2 = imgRound.constScanLine(y);
            for (int x = 0; x < 400 * 4; ++x) {
                if (r1[x] != r2[x]) { ++diffPx; break; }
            }
        }
        const bool ovalDistinctOk = (diffPx > 10);

        if (!unityOk || !ovalDistinctOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 396: unity=%1 ovalDiffRows=%2")
                    .arg(unityOk).arg(diffPx));
            return 173;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 396 [v11.0 RealMangaLettering+Ovals]: unity=OK ovalDiffRows=%1.")
                .arg(diffPx));
        ++verifiedAssertions;
    }

    /* #397: Batch applyPageAiFinishes creates 3 provenance layers & undoes in 1 step */
    {
        QTemporaryDir tmp;
        Panel3DManager mgr;
        mgr.setProjectBlobsRoot(tmp.filePath(QStringLiteral("blobs")));

        StudioSession sess;
        sess.replaceDocument(makeCrowStudioStarterDocument(), 0, 0);
        const int layersBefore = static_cast<int>(sess.document().pages[0].layers.size());

        QImage pImg0(64, 64, QImage::Format_RGBA8888); pImg0.fill(QColor(220, 220, 220));
        QImage pImg1(64, 64, QImage::Format_RGBA8888); pImg1.fill(QColor(180, 180, 180));
        QImage pImg2(64, 64, QImage::Format_RGBA8888); pImg2.fill(QColor(140, 140, 140));
        QString err;
        const bool applied = sess.applyPageAiFinishes(
            &mgr,
            {{0, pImg0}, {1, pImg1}, {2, pImg2}},
            QStringLiteral("elite_neural_test"),
            &err);
        const int layersAfter = static_cast<int>(sess.document().pages[0].layers.size());
        const bool layersOk = applied && (layersAfter == layersBefore + 3);
        const bool canUndo = sess.canUndo();
        sess.undo();
        const int layersUndone = static_cast<int>(sess.document().pages[0].layers.size());

        if (!layersOk || !canUndo || layersUndone != layersBefore) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 397: applied=%1 before=%2 after=%3 canUndo=%4 final=%5 err=%6")
                    .arg(applied).arg(layersBefore).arg(layersAfter).arg(canUndo).arg(layersUndone).arg(err));
            return 174;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 397 [v11.0 BatchPageAiFinish+Undo]: layers=%1->%2->%3 OK.")
                .arg(layersBefore).arg(layersAfter).arg(layersUndone));
        ++verifiedAssertions;
    }

    return 0;
}

int runSelfTestGuiV11(int &guiVerified)
{
    /* G56: LocalAiDock Elite Neural Manga controls, presets & default protect-char unchecked */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        QApplication::processEvents();

        auto *dock = win.findChild<LocalAiDock *>();
        auto *eliteBtn = dock ? dock->findChild<QPushButton *>(QStringLiteral("aiRenderElitePageBtn")) : nullptr;
        auto *launchBtn = dock ? dock->findChild<QPushButton *>(QStringLiteral("aiLaunchSidecarBtn")) : nullptr;
        auto *styleCombo = dock ? dock->findChild<QComboBox *>(QStringLiteral("aiSdStyleCombo")) : nullptr;
        auto *protectChk = dock ? dock->findChild<QCheckBox *>(QStringLiteral("aiProtectCharCheck")) : nullptr;

        const bool hasPresets = styleCombo
            && styleCombo->findText(QStringLiteral("Shonen Jump B&W")) >= 0
            && styleCombo->findText(QStringLiteral("Webtoon Full Color")) >= 0;
        const bool defaultUnchecked = (protectChk != nullptr && !protectChk->isChecked());

        if (!dock || !eliteBtn || !launchBtn || !hasPresets || !defaultUnchecked) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G56: dock=%1 elite=%2 launch=%3 presets=%4 unchk=%5")
                    .arg(dock != nullptr).arg(eliteBtn != nullptr).arg(launchBtn != nullptr)
                    .arg(hasPresets).arg(defaultUnchecked));
            return 86;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G56 [v11.0 LocalAiDock EliteControls]: buttons=OK presets=OK unchk=OK."));
        ++guiVerified;
    }
    return 0;
}
