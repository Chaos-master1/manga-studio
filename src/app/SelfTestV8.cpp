#include "SelfTestV8.h"

#include "AnimaticDialog.h"
#include "CommandPaletteDialog.h"
#include "DocumentModel.h"
#include "MainWindow.h"
#include "PageCanvas.h"
#include "ProjectStore.h"
#include "ShortcutEditorDialog.h"
#include "StoryboardWallWidget.h"
#include "StudioSession.h"
#include "core/log/StudioLog.h"
#include "core/shortcuts/ShortcutManager.h"
#include "drawing/StrokeGeometry.h"
#include "io/GifEncoder.h"
#include "../render3d/WicImageCodec.h"

#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QTemporaryDir>
#include <cmath>

namespace
{

QByteArray docSha256(const ProjectDocument &doc)
{
    return QCryptographicHash::hash(
        QJsonDocument(serializeDocument(doc)).toJson(QJsonDocument::Compact),
        QCryptographicHash::Sha256);
}

QPointF pagePtToCanvasWidget(PageCanvas &canvas, const QPointF &normPt)
{
    return canvas.mapPageNormalizedToWidget(normPt);
}

} // namespace

int runSelfTestV8(int &verifiedAssertions)
{
    /* #383: PanelKnife free-angle diagonal split, recursive child split, content partitioning & delta-undo SHA-256 */
    {
        ProjectDocument doc = makeCrowStudioStarterDocument();
        PageNode singlePage = doc.pages[0];
        singlePage.panels.clear();
        PanelNode big;
        big.id = QStringLiteral("p-big-383");
        big.label = QStringLiteral("Panel 1");
        big.normalizedRect = QRectF(0.08, 0.08, 0.84, 0.84);
        SpeechBalloonNode bTop;
        bTop.id = QStringLiteral("b-top");
        bTop.text = QStringLiteral("Upper");
        bTop.normalizedRect = QRectF(0.15, 0.15, 0.16, 0.08);
        SpeechBalloonNode bBot;
        bBot.id = QStringLiteral("b-bot");
        bBot.text = QStringLiteral("Lower");
        bBot.normalizedRect = QRectF(0.65, 0.72, 0.16, 0.08);
        big.balloons = { bTop, bBot };

        StrokeNode stTop;
        stTop.id = QStringLiteral("s-top");
        stTop.points = { StrokePoint(QPointF(0.20, 0.18), 1.0), StrokePoint(QPointF(0.30, 0.22), 1.0) };
        stTop.normalizedRect = StrokeGeometry::localBBoxFromPoints(stTop.points, 0.005, 0.005);
        big.strokes.append(stTop);
        singlePage.panels.append(big);
        doc.pages = { singlePage };

        StudioSession s;
        s.replaceDocument(doc, 0, 0);
        const QByteArray h0 = docSha256(s.document());
        const int d0 = s.deltaUndoEntryCount();

        // Diagonal cut separating top-left from bottom-right
        const int split1 = s.knifeSplitPanelsAlongLine(QPointF(0.02, 0.72), QPointF(0.98, 0.28), 0.016);
        const int count1 = static_cast<int>(s.activePage()->panels.size());
        const bool polyOk = (count1 == 2)
            && (s.activePage()->panels[0].polygonCorners.size() >= 3)
            && (s.activePage()->panels[1].polygonCorners.size() >= 3);
        const int bSum = static_cast<int>(s.activePage()->panels[0].balloons.size()
                                        + s.activePage()->panels[1].balloons.size());
        const bool partitioned = (bSum == 2)
            && (s.activePage()->panels[0].balloons.size() == 1)
            && (s.activePage()->panels[1].balloons.size() == 1)
            && ((s.activePage()->panels[0].strokes.size() + s.activePage()->panels[1].strokes.size()) == 1);
        const QByteArray h1 = docSha256(s.document());
        const int d1 = s.deltaUndoEntryCount();

        // Recursive 2nd cut splitting only upper child polygon -> 3 panels total
        const int split2 = s.knifeSplitPanelsAlongLine(QPointF(0.28, 0.02), QPointF(0.28, 0.45), 0.016);
        const int count2 = static_cast<int>(s.activePage()->panels.size());

        // Undo 2x -> exact h0, redo 1x -> exact h1
        s.undo();
        s.undo();
        const QByteArray hUndo = docSha256(s.document());
        s.redo();
        const QByteArray hRedo = docSha256(s.document());

        if (split1 != 1 || !polyOk || !partitioned || split2 != 1 || count2 != 3
            || d1 != d0 + 1 || hUndo != h0 || hRedo != h1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 383: s1=%1 c1=%2 poly=%3 part=%4 s2=%5 c2=%6 d=%7->%8 undo=%9 redo=%10")
                    .arg(split1).arg(count1).arg(polyOk).arg(partitioned)
                    .arg(split2).arg(count2).arg(d0).arg(d1)
                    .arg(hUndo == h0).arg(hRedo == h1));
            return 160;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 383 [v8.0 PanelKnife]: diag 1->2->3 poly=OK part=OK deltaUndo=1 SHA256=OK."));
        ++verifiedAssertions;
    }

    /* #384: SymmetryRuler 5 modes, physical radial circularity, single delta-undo & JSON round-trip */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        s.selectPanel(0);
        const PanelNode *ap = s.activePanel();
        const QRectF pr = ap->normalizedRect;
        const qreal ax = s.document().pageSpec.trimWidthMm / s.document().pageSpec.trimHeightMm;

        SymmetryRulerConfig cfg;
        cfg.enabled = true;
        cfg.center = pr.center();
        const QList<StrokePoint> samplePts = {
            StrokePoint(QPointF(0.25, 0.25), 0.9),
            StrokePoint(QPointF(0.35, 0.30), 1.0)
        };
        const int expectedCopies[5] = { 1, 1, 3, 5, 7 };
        bool modesOk = true;
        bool radialCircularOk = true;
        for (int m = 1; m <= 5; ++m) {
            cfg.mode = m;
            const auto mirrors = StudioSession::buildSymmetryStrokes(samplePts, pr, cfg, ax);
            if (mirrors.size() != expectedCopies[m - 1]) {
                modesOk = false;
            }
            if (m == 4 || m == 5) {
                const QPointF p0 = StrokeGeometry::panelLocalToPageNorm(samplePts[0].position, pr);
                const qreal r0 = std::hypot((p0.x() - cfg.center.x()) * ax, p0.y() - cfg.center.y());
                for (const auto &ml : mirrors) {
                    const QPointF pm = StrokeGeometry::panelLocalToPageNorm(ml[0].position, pr);
                    const qreal rm = std::hypot((pm.x() - cfg.center.x()) * ax, pm.y() - cfg.center.y());
                    if (std::abs(rm - r0) > 1.0e-4) {
                        radialCircularOk = false;
                    }
                }
            }
        }

        // End-to-end stroke commit under Radial 6-fold = 6 strokes in 1 delta-undo step
        cfg.mode = 4;
        s.setActivePageSymmetryRuler(cfg, true);
        const int baseStrokes = static_cast<int>(s.activePanel()->strokes.size());
        const int d0 = s.deltaUndoEntryCount();
        s.beginStroke(QStringLiteral("Ink"), QColor("#000000"), 2.0, QStringLiteral("Drawing"));
        s.appendStrokePoint(QPointF(0.25, 0.25), 1.0);
        s.appendStrokePoint(QPointF(0.40, 0.32), 1.0);
        s.endStroke();
        const int afterStrokes = static_cast<int>(s.activePanel()->strokes.size());
        const int d1 = s.deltaUndoEntryCount();
        s.undo();
        const int undoneStrokes = static_cast<int>(s.activePanel()->strokes.size());

        // JSON round-trip
        const QJsonObject jDoc = serializeDocument(s.document());
        const ProjectDocument rt = deserializeDocument(jDoc);
        const bool jsonOk = rt.pages[0].symmetryRuler.enabled
            && rt.pages[0].symmetryRuler.mode == 4
            && std::abs(rt.pages[0].symmetryRuler.center.x() - cfg.center.x()) < 1.0e-5;

        if (!modesOk || !radialCircularOk || afterStrokes != baseStrokes + 6
            || d1 != d0 + 1 || undoneStrokes != baseStrokes || !jsonOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 384: modes=%1 circ=%2 strokes=%3->%4->%5 d=%6->%7 json=%8")
                    .arg(modesOk).arg(radialCircularOk)
                    .arg(baseStrokes).arg(afterStrokes).arg(undoneStrokes)
                    .arg(d0).arg(d1).arg(jsonOk));
            return 161;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 384 [v8.0 SymmetryRuler]: 5/5 modes radialCirc=OK commit=1+5 undo=1 json=OK."));
        ++verifiedAssertions;
    }

    /* #385: Pure-C++ GifEncoder + AnimaticDialog::exportAnimatedGif() decoded via QImageReader */
    {
        QTemporaryDir tmp;
        const QString gifPath = tmp.filePath(QStringLiteral("anim_385.gif"));
        ProjectDocument doc = makeCrowStudioStarterDocument();
        QList<AnimaticClip> clips;
        AnimaticClip c0;
        c0.pageIndex = 0;
        c0.panelIndex = 0;
        c0.durationMs = 400;
        c0.zoomStart = 1.0;
        c0.zoomEnd = 1.15;
        clips.append(c0);

        int frameCount = 0;
        QString err;
        const bool exported = AnimaticDialog::exportAnimatedGif(doc, nullptr, clips, gifPath, 10, 320, 180, &frameCount, &err);

        QFile f(gifPath);
        QByteArray raw;
        if (f.open(QIODevice::ReadOnly)) {
            raw = f.readAll();
            f.close();
        }
        const bool headerOk = raw.startsWith("GIF89a")
            && raw.contains("NETSCAPE2.0")
            && !raw.isEmpty()
            && static_cast<unsigned char>(raw.back()) == 0x3Bu;

        QImageReader reader(gifPath);
        const bool canRead = reader.canRead();
        const int decodedCount = reader.imageCount();
        const QImage frame0 = reader.read();
        bool nonBlank = false;
        if (!frame0.isNull()) {
            const QImage rgba = frame0.convertToFormat(QImage::Format_RGBA8888);
            int darkPx = 0;
            for (int y = 0; y < rgba.height(); y += 2) {
                const uchar *row = rgba.constScanLine(y);
                for (int x = 0; x < rgba.width(); x += 2) {
                    if (row[x * 4] < 180 || row[x * 4 + 1] < 180 || row[x * 4 + 2] < 180) {
                        ++darkPx;
                    }
                }
            }
            nonBlank = (darkPx > 20);
        }

        if (!exported || frameCount < 4 || !headerOk || !canRead || decodedCount < 4
            || frame0.size() != QSize(320, 180) || !nonBlank) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 385: exp=%1 fc=%2 hdr=%3 canRead=%4 dec=%5 size=%6x%7 nonBlank=%8 err=%9")
                    .arg(exported).arg(frameCount).arg(headerOk).arg(canRead).arg(decodedCount)
                    .arg(frame0.width()).arg(frame0.height()).arg(nonBlank).arg(err));
            return 162;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 385 [v8.0 GifEncoder]: GIF89a %1B frames=%2 decoded=%3 size=320x180 OK.")
                .arg(raw.size()).arg(frameCount).arg(decodedCount));
        ++verifiedAssertions;
    }

    /* #386: CommandPalette fuzzyScore ranking (headless-safe; ShortcutManager QKeySequence tested in G48 under QApplication) */
    {
        const int exactScore = CommandPaletteDialog::fuzzyScore(QStringLiteral("Character Forge"), QStringLiteral("Character Forge..."));
        const int subseqScore = CommandPaletteDialog::fuzzyScore(QStringLiteral("cf"), QStringLiteral("Character Forge..."));
        const int unrelatedScore = CommandPaletteDialog::fuzzyScore(QStringLiteral("zzz"), QStringLiteral("Character Forge..."));
        const bool rankOk = (exactScore > subseqScore) && (subseqScore > 0) && (unrelatedScore == -1);

        if (!rankOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 386: rank=%1 (%2>%3>%4)")
                    .arg(rankOk).arg(exactScore).arg(subseqScore).arg(unrelatedScore));
            return 163;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 386 [v8.0 Palette]: fuzzy=%1>%2>%3 OK.")
                .arg(exactScore).arg(subseqScore).arg(unrelatedScore));
        ++verifiedAssertions;
    }

    /* #387: PanelKnife multi-panel swipe (2 -> 4 panels) + uniform physical gutter width */
    {
        ProjectDocument doc = makeCrowStudioStarterDocument();
        PageNode pg = doc.pages[0];
        pg.panels.clear();
        PanelNode left;
        left.id = QStringLiteral("p-left");
        left.label = QStringLiteral("Panel 1");
        left.normalizedRect = QRectF(0.06, 0.10, 0.42, 0.80);
        PanelNode right;
        right.id = QStringLiteral("p-right");
        right.label = QStringLiteral("Panel 2");
        right.normalizedRect = QRectF(0.52, 0.10, 0.42, 0.80);
        pg.panels = { left, right };
        doc.pages = { pg };

        StudioSession s;
        s.replaceDocument(doc, 0, 0);
        const qreal g = 0.020;
        const int splits = s.knifeSplitPanelsAlongLine(QPointF(0.02, 0.50), QPointF(0.98, 0.50), g);
        const int nPanels = static_cast<int>(s.activePage()->panels.size());
        const qreal measuredGutter = (nPanels == 4)
            ? (s.activePage()->panels[1].normalizedRect.top() - s.activePage()->panels[0].normalizedRect.bottom())
            : -1.0;

        // Now verify vertical cut physical gutter matches horizontal cut physical gutter
        const qreal trimW = s.document().pageSpec.trimWidthMm;
        const qreal trimH = s.document().pageSpec.trimHeightMm;
        const qreal ax = trimW / trimH;
        s.replaceDocument(doc, 0, 0);
        const int vSplits = s.knifeSplitPanelsAlongLine(QPointF(0.27, 0.02), QPointF(0.27, 0.98), g);
        qreal vGutterPhys = -1.0;
        if (vSplits == 1) {
            const QRectF r0 = s.activePage()->panels[0].normalizedRect;
            const QRectF r1 = s.activePage()->panels[1].normalizedRect;
            vGutterPhys = std::max(r1.left() - r0.right(), r0.left() - r1.right()) * ax;
        }

        if (splits != 2 || nPanels != 4 || std::abs(measuredGutter - g) > 1.0e-3
            || vSplits != 1 || std::abs(vGutterPhys - g) > 1.0e-3) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 387: splits=%1 n=%2 hG=%3 vSplits=%4 vG=%5")
                    .arg(splits).arg(nPanels).arg(measuredGutter, 0, 'f', 4).arg(vSplits).arg(vGutterPhys, 0, 'f', 4));
            return 164;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 387 [v8.0 KnifeMulti]: swipe 2->4 hG=%1 vG=%2 OK.")
                .arg(measuredGutter, 0, 'f', 4).arg(vGutterPhys, 0, 'f', 4));
        ++verifiedAssertions;
    }

    return 0;
}

int runSelfTestGuiV8(int &guiVerified)
{
    /* G47: CommandPaletteDialog indexes >=60 actions, ranks queries #1, and Generate Missing Asset is wired */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();

        auto *genAct = win.findChild<QAction *>(QStringLiteral("actionGenerateMissingAsset"));
        CommandPaletteDialog pal(&win);
        const int indexed = pal.indexedActionCount();
        pal.setFilterText(QStringLiteral("Character Forge"));
        const bool cfTop = pal.topMatchText().contains(QLatin1String("Character Forge"), Qt::CaseInsensitive);
        pal.setFilterText(QStringLiteral("Slant-Split"));
        const bool ssTop = pal.topMatchText().contains(QLatin1String("Slant-Split"), Qt::CaseInsensitive);

        if (!genAct || indexed < 60 || !cfTop || !ssTop) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G47: genAct=%1 indexed=%2 cfTop=%3 ssTop=%4")
                    .arg(genAct != nullptr).arg(indexed).arg(cfTop).arg(ssTop));
            return 77;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G47 [v8.0 Palette]: indexed=%1 cfTop=1 ssTop=1 genAsset=wired OK.").arg(indexed));
        ++guiVerified;
    }

    /* G48: Workspace presets, ShortcutEditorDialog row count & Recent Projects MRU */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        for (int i = 0; i < 3; ++i) QApplication::processEvents();

        win.applyWorkspacePreset(QStringLiteral("inking"));
        win.applyWorkspacePreset(QStringLiteral("staging3d"));
        win.applyWorkspacePreset(QStringLiteral("storyboard"));
        win.applyWorkspacePreset(QStringLiteral("full"));

        ShortcutManager sm;
        QTemporaryDir scTmp;
        const QString scPath = scTmp.filePath(QStringLiteral("shortcuts_g48.json"));
        const QKeySequence customKey(QStringLiteral("Ctrl+Alt+P"));
        sm.setKeyFor(ShortcutAction::ToolPencil, customKey);
        const bool scSaved = sm.saveToFile(scPath);
        ShortcutManager sm2;
        const bool scLoaded = sm2.loadFromFile(scPath);
        const bool scKeyMatch = (sm2.keyFor(ShortcutAction::ToolPencil) == customKey);
        sm2.setKeyFor(ShortcutAction::ToolInk, customKey);
        const bool scConflict = sm2.isConflicting(ShortcutAction::ToolPencil, customKey);

        ShortcutEditorDialog scDlg(&sm, QString());
        const bool scRowsOk = (scDlg.rowCount() == static_cast<int>(ShortcutAction::Count))
            && scSaved && scLoaded && scKeyMatch && scConflict;

        const QString dummyPath = QDir::temp().filePath(QStringLiteral("crow_v8_mru_test.crow"));
        win.recordRecentProject(dummyPath);
        const bool mruOk = win.recentProjects().contains(QFileInfo(dummyPath).absoluteFilePath());
        // Clean test MRU entry so user settings stay tidy
        {
            QSettings st(QStringLiteral("CrowStudio"), QStringLiteral("MangaStudio"));
            QStringList list = st.value(QStringLiteral("recentProjects")).toStringList();
            list.removeAll(QFileInfo(dummyPath).absoluteFilePath());
            st.setValue(QStringLiteral("recentProjects"), list);
        }

        if (!scRowsOk || !mruOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G48: scRows=%1/%2 mru=%3")
                    .arg(scDlg.rowCount()).arg(static_cast<int>(ShortcutAction::Count)).arg(mruOk));
            return 78;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G48 [v8.0 Presets+Shortcuts+MRU]: 4 presets scRows=%1 mru=OK.").arg(scDlg.rowCount()));
        ++guiVerified;
    }

    /* G49: PageCanvas live mouse drag with PanelKnife + SymmetryRuler Radial6 live stroke */
    {
        ProjectDocument doc = makeCrowStudioStarterDocument();
        PageNode pg = doc.pages[0];
        pg.panels.clear();
        PanelNode full;
        full.id = QStringLiteral("p-g49");
        full.label = QStringLiteral("Panel 1");
        full.normalizedRect = QRectF(0.10, 0.10, 0.80, 0.80);
        pg.panels.append(full);
        doc.pages = { pg };

        StudioSession sess;
        sess.replaceDocument(doc, 0, 0);
        PageCanvas canvas;
        canvas.resize(800, 1100);
        canvas.setSession(&sess);
        canvas.show();
        QApplication::processEvents();

        sess.setActiveTool(StudioTool::PanelKnife);
        const QPointF pStart = pagePtToCanvasWidget(canvas, QPointF(0.05, 0.35));
        const QPointF pEnd = pagePtToCanvasWidget(canvas, QPointF(0.95, 0.65));
        QMouseEvent press(QEvent::MouseButtonPress, pStart, pStart, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, pEnd, pEnd, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent rel(QEvent::MouseButtonRelease, pEnd, pEnd, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &press);
        QApplication::sendEvent(&canvas, &move);
        QApplication::sendEvent(&canvas, &rel);
        QApplication::processEvents();
        const int knifePanels = static_cast<int>(sess.activePage()->panels.size());

        // Symmetry Radial6 stroke via canvas
        sess.undo();
        sess.selectPanel(0);
        SymmetryRulerConfig sr;
        sr.enabled = true;
        sr.mode = 4;
        sr.center = QPointF(0.50, 0.50);
        sess.setActivePageSymmetryRuler(sr, true);
        sess.setActiveTool(StudioTool::Ink);
        const QPointF s0 = pagePtToCanvasWidget(canvas, QPointF(0.32, 0.32));
        const QPointF s1 = pagePtToCanvasWidget(canvas, QPointF(0.42, 0.36));
        QMouseEvent sp(QEvent::MouseButtonPress, s0, s0, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent sm(QEvent::MouseMove, s1, s1, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent srel(QEvent::MouseButtonRelease, s1, s1, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &sp);
        QApplication::sendEvent(&canvas, &sm);
        QApplication::sendEvent(&canvas, &srel);
        QApplication::processEvents();
        const int symStrokes = static_cast<int>(sess.activePanel()->strokes.size());
        sess.undo();
        const int undoneSymStrokes = static_cast<int>(sess.activePanel()->strokes.size());

        if (knifePanels != 2 || symStrokes != 6 || undoneSymStrokes != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G49: knifePanels=%1 symStrokes=%2 undone=%3")
                    .arg(knifePanels).arg(symStrokes).arg(undoneSymStrokes));
            return 79;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G49 [v8.0 Canvas Knife+Symmetry]: knife=1->2 radial6=6 undo=0 OK."));
        ++guiVerified;
    }

    /* G50: StoryboardWallWidget 2.0 thumbnail caching & page reorder */
    {
        StudioSession sess;
        sess.loadCrowStudioStarterChapter();
        while (sess.document().pages.size() < 4) {
            sess.addPage();
        }
        const int nPages = static_cast<int>(sess.document().pages.size());

        StoryboardWallWidget wall;
        wall.resize(1200, 800);
        wall.setContext(&sess, nullptr);
        const int cached1 = wall.cachedThumbnailCount();
        wall.rebuildThumbnails();
        const int hits2 = wall.lastCacheHits();

        const QString firstTitle = sess.document().pages[0].title;
        const bool moved = sess.movePage(0, 2);
        wall.rebuildThumbnails();
        const bool reorderedOk = moved && (sess.document().pages[2].title == firstTitle);

        if (cached1 != nPages || hits2 != nPages || !reorderedOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G50: pages=%1 cached=%2 hits=%3 reorder=%4")
                    .arg(nPages).arg(cached1).arg(hits2).arg(reorderedOk));
            return 80;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G50 [v8.0 Storyboard2.0]: cached=%1 hits=%2 reorder=OK.")
                .arg(cached1).arg(hits2));
        ++guiVerified;
    }

    return 0;
}
