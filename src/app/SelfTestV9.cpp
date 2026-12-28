#include "SelfTestV9.h"

#include "CommandPaletteDialog.h"
#include "DocumentModel.h"
#include "MainWindow.h"
#include "PageCanvas.h"
#include "PageRenderer.h"
#include "ProjectStore.h"
#include "ScriptEditorDialog.h"
#include "StudioSession.h"
#include "core/log/StudioLog.h"
#include "io/BookPublisher.h"
#include "io/ZipWriter.h"
#include "../render3d/WicImageCodec.h"

#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <cmath>

namespace
{

QByteArray docSha256V9(const ProjectDocument &doc)
{
    return QCryptographicHash::hash(
        QJsonDocument(serializeDocument(doc)).toJson(QJsonDocument::Compact),
        QCryptographicHash::Sha256);
}

} // namespace

int runSelfTestV9(int &verifiedAssertions)
{
    /* #388: Slanted/polygon panel vertex editing, borderless (Tachikiri) export & borderWidthScale */
    {
        ProjectDocument doc = makeCrowStudioStarterDocument();
        PageNode pg = doc.pages[0];
        pg.panels.clear();
        PanelNode p;
        p.id = QStringLiteral("p-v9-388");
        p.label = QStringLiteral("Panel 1");
        p.normalizedRect = QRectF(0.10, 0.10, 0.80, 0.80);
        pg.panels.append(p);
        doc.pages = { pg };

        StudioSession s;
        s.replaceDocument(doc, 0, 0);
        const QByteArray h0 = docSha256V9(s.document());
        const bool convOk = s.convertActivePanelToPolygon();
        const int corners = static_cast<int>(s.activePanel()->polygonCorners.size());
        const bool movedOk = s.moveActivePanelPolygonCorner(0, QPointF(0.20, 0.05));
        const QRectF rAfter = s.activePanel()->normalizedRect;
        s.undo();
        s.undo();
        const QByteArray hUndo = docSha256V9(s.document());

        s.setActivePanelBorderless(true);
        s.setActivePanelBorderWidthScale(2.2);
        const QJsonObject jDoc = serializeDocument(s.document());
        const ProjectDocument rt = deserializeDocument(jDoc);
        const bool jsonOk = rt.pages[0].panels[0].borderless
            && std::abs(rt.pages[0].panels[0].borderWidthScale - 2.2) < 1.0e-5;

        // Render borderless export (showGuidesAndMeta=false) vs bordered export
        QImage imgBorderless(400, 600, QImage::Format_ARGB32);
        imgBorderless.fill(Qt::white);
        PageRenderOptions opts;
        opts.forExport = true;
        opts.showGuidesAndMeta = false;
        opts.pageWidthMm = rt.pageSpec.trimWidthMm;
        opts.pageHeightMm = rt.pageSpec.trimHeightMm;
        {
            QPainter ptr(&imgBorderless);
            PageRenderer::renderPage(ptr, rt.pages[0], QRectF(0, 0, 400, 600), opts);
        }
        int darkEdgeBorderless = 0;
        for (int x = 60; x <= 340; x += 4) {
            if (qGray(imgBorderless.pixel(x, 60)) < 120) ++darkEdgeBorderless;
        }

        // Toggle full-bleed
        s.toggleActivePanelFullBleed();
        const QRectF fbRect = s.activePanel()->normalizedRect;
        const bool fbOn = s.activePanel()->borderless
            && std::abs(fbRect.width() - 1.0) < 1.0e-4
            && std::abs(fbRect.height() - 1.0) < 1.0e-4;
        s.toggleActivePanelFullBleed();
        const bool fbOff = !s.activePanel()->borderless;

        if (!convOk || corners != 4 || !movedOk || std::abs(rAfter.top() - 0.05) > 1.0e-4
            || hUndo != h0 || !jsonOk || darkEdgeBorderless > 0 || !fbOn || !fbOff) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 388: conv=%1 c=%2 mov=%3 top=%4 undo=%5 json=%6 edge=%7 fb=%8/%9")
                    .arg(convOk).arg(corners).arg(movedOk).arg(rAfter.top())
                    .arg(hUndo == h0).arg(jsonOk).arg(darkEdgeBorderless).arg(fbOn).arg(fbOff));
            return 165;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 388 [v9.0 PanelPolygon+Borderless]: corners=4 undo=SHA256 borderlessEdge=0 fullBleed=OK."));
        ++verifiedAssertions;
    }

    /* #389: ScriptEditorDialog pure script export/import + single-step multi-page undo */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        const QByteArray h0 = docSha256V9(s.document());
        const QString txt = ScriptEditorDialog::exportChapterScriptText(s.document());
        QJsonObject json = ScriptEditorDialog::exportChapterScriptJson(s.document());
        QJsonArray arr = json.value(QStringLiteral("balloons")).toArray();
        int modifiedTarget = 0;
        for (int i = 0; i < arr.size() && modifiedTarget < 2; ++i) {
            QJsonObject o = arr[i].toObject();
            o.insert(QStringLiteral("text"), QStringLiteral("V9 Script Line %1").arg(i + 1));
            o.insert(QStringLiteral("verticalText"), true);
            arr[i] = o;
            ++modifiedTarget;
        }
        json.insert(QStringLiteral("balloons"), arr);
        const int applied = ScriptEditorDialog::applyChapterScriptJson(s, json);
        const QByteArray h1 = docSha256V9(s.document());
        s.undo();
        const QByteArray hUndo = docSha256V9(s.document());
        s.redo();
        const QByteArray hRedo = docSha256V9(s.document());

        if (txt.isEmpty() || !txt.contains(QLatin1String("[Page 1")) || modifiedTarget < 2
            || applied != modifiedTarget || hUndo != h0 || hRedo != h1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 389: txtLen=%1 target=%2 applied=%3 undo=%4 redo=%5")
                    .arg(txt.size()).arg(modifiedTarget).arg(applied).arg(hUndo == h0).arg(hRedo == h1));
            return 166;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 389 [v9.0 ScriptEditorIO]: text=%1B batch=%2 undo/redo=SHA256 OK.")
                .arg(txt.size()).arg(applied));
        ++verifiedAssertions;
    }

    /* #390: Universal .cbz Comic Archive exporter + ComicInfo.xml validation */
    {
        QTemporaryDir tmp;
        ProjectDocument doc = makeCrowStudioStarterDocument();
        doc.readingDirection = ReadingDirection::Rtl;
        BookPublishOptions opts;
        opts.dpi = 96;
        opts.maxLongEdgePx = 512;
        opts.includeCleanRoomCert = true;

        const QString cbzRtl = tmp.filePath(QStringLiteral("issue_rtl.cbz"));
        const BookPublishResult resRtl = BookPublisher::exportCbz(doc, cbzRtl, opts);
        QStringList names;
        QString zipErr;
        const auto entries = ZipWriter::readEntriesFromFile(cbzRtl, &names, &zipErr);

        const bool hasXml = entries.contains(QStringLiteral("ComicInfo.xml"));
        const bool hasP1 = entries.contains(QStringLiteral("001.png"));
        const bool hasCert = entries.contains(QStringLiteral("CLEAN_ROOM_PROVENANCE.json"));

        bool xmlValid = false;
        bool hasRtlTag = false;
        bool hasFrontCover = false;
        bool hasPageCount = false;
        if (hasXml) {
            QXmlStreamReader xr(entries.value(QStringLiteral("ComicInfo.xml")));
            QString curElem;
            while (!xr.atEnd()) {
                xr.readNext();
                if (xr.isStartElement()) {
                    curElem = xr.name().toString();
                    if (curElem == QLatin1String("Page")
                        && xr.attributes().value(QLatin1String("Type")) == QLatin1String("FrontCover")) {
                        hasFrontCover = true;
                    }
                } else if (xr.isCharacters() && !xr.isWhitespace()) {
                    const QString txt = xr.text().toString().trimmed();
                    if (curElem == QLatin1String("Manga") && txt == QLatin1String("YesAndRightToLeft")) hasRtlTag = true;
                    if (curElem == QLatin1String("PageCount") && txt == QString::number(doc.pages.size())) hasPageCount = true;
                }
            }
            xmlValid = !xr.hasError();
        }

        const QImage p1 = hasP1 ? Render3D::WicImageCodec::loadFromMemory(entries.value(QStringLiteral("001.png"))) : QImage();

        doc.readingDirection = ReadingDirection::Ltr;
        const QString cbzLtr = tmp.filePath(QStringLiteral("issue_ltr.cbz"));
        const BookPublishResult resLtr = BookPublisher::exportCbz(doc, cbzLtr, opts);
        const auto entriesLtr = ZipWriter::readEntriesFromFile(cbzLtr);
        const bool ltrTagOk = entriesLtr.value(QStringLiteral("ComicInfo.xml")).contains("<Manga>No</Manga>");

        if (!resRtl.success || !resLtr.success || !hasXml || !hasP1 || !hasCert
            || !xmlValid || !hasRtlTag || !hasFrontCover || !hasPageCount
            || p1.isNull() || !ltrTagOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 390: rtl=%1 ltr=%2 xml=%3/%4/%5/%6/%7 p1=%8 cert=%9 ltrTag=%10 err=%11")
                    .arg(resRtl.success).arg(resLtr.success).arg(hasXml).arg(xmlValid)
                    .arg(hasRtlTag).arg(hasFrontCover).arg(hasPageCount)
                    .arg(!p1.isNull()).arg(hasCert).arg(ltrTagOk).arg(resRtl.errorMessage + zipErr));
            return 167;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 390 [v9.0 CBZ+ComicInfo]: pages=%1 entries=%2 xml=OK p1=%3x%4 RTL/LTR=OK.")
                .arg(resRtl.pageCount).arg(entries.size()).arg(p1.width()).arg(p1.height()));
        ++verifiedAssertions;
    }

    /* #391: Canvas View Rotation & Flip round-trip + resetViewState */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        s.setCanvasRotation(30.0);
        s.setCanvasFlippedH(true);
        s.setCanvasFlippedV(true);
        const ProjectDocument rt = deserializeDocument(serializeDocument(s.document()));
        const bool rtOk = std::abs(rt.view.canvasRotation - 30.0) < 1.0e-5
            && rt.view.canvasFlippedH && rt.view.canvasFlippedV;
        s.resetViewState();
        const bool resetOk = std::abs(s.document().view.canvasRotation) < 1.0e-5
            && !s.document().view.canvasFlippedH && !s.document().view.canvasFlippedV;

        if (!rtOk || !resetOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 391: rt=%1 reset=%2").arg(rtOk).arg(resetOk));
            return 168;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 391 [v9.0 CanvasTransform]: rot=30 flipHV=1 json=OK reset=OK."));
        ++verifiedAssertions;
    }

    return 0;
}

int runSelfTestGuiV9(int &guiVerified)
{
    /* G51: Direct on-canvas inline balloon lettering (double-click -> edit -> commit -> undo) */
    {
        StudioSession sess;
        sess.loadCrowStudioStarterChapter();
        PageCanvas canvas;
        canvas.resize(800, 1100);
        canvas.setSession(&sess);
        canvas.show();
        QApplication::processEvents();

        int targetPanel = -1;
        int targetBalloon = -1;
        for (int i = 0; i < sess.activePage()->panels.size(); ++i) {
            if (!sess.activePage()->panels[i].balloons.isEmpty()) {
                targetPanel = i;
                targetBalloon = 0;
                break;
            }
        }
        if (targetPanel < 0) return 81;
        const QString origText = sess.activePage()->panels[targetPanel].balloons[targetBalloon].text;
        const QPointF centerNorm = sess.activePage()->panels[targetPanel].balloons[targetBalloon].normalizedRect.center();
        const QPointF wPt = canvas.mapPageNormalizedToWidget(centerNorm);

        sess.setActiveTool(StudioTool::Select);
        QMouseEvent dbl(QEvent::MouseButtonDblClick, wPt, wPt, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &dbl);
        QApplication::processEvents();

        const bool opened = canvas.isInlineBalloonEditing() && canvas.inlineBalloonEditor() != nullptr;
        if (opened) {
            canvas.inlineBalloonEditor()->setPlainText(QStringLiteral("Inline V9 Lettering!"));
            canvas.commitInlineBalloonEdit();
            QApplication::processEvents();
        }
        const QString updatedText = sess.activePage()->panels[targetPanel].balloons[targetBalloon].text;
        sess.undo();
        const QString undoneText = sess.activePage()->panels[targetPanel].balloons[targetBalloon].text;

        if (!opened || updatedText != QLatin1String("Inline V9 Lettering!") || undoneText != origText) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G51: opened=%1 updated='%2' undone='%3' orig='%4'")
                    .arg(opened).arg(updatedText, undoneText, origText));
            return 81;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G51 [v9.0 InlineBalloonEdit]: dblClick=OK commit=OK undo=OK."));
        ++guiVerified;
    }

    /* G52: Interactive slanted polygon panel corner handle drag + undo */
    {
        StudioSession sess;
        sess.loadCrowStudioStarterChapter();
        sess.selectPanel(0);
        sess.convertActivePanelToPolygon();
        const QPointF origCorner = sess.activePanel()->polygonCorners[0];

        PageCanvas canvas;
        canvas.resize(800, 1100);
        canvas.setSession(&sess);
        canvas.show();
        QApplication::processEvents();

        sess.setActiveTool(StudioTool::Select);
        const QPointF p0 = canvas.mapPageNormalizedToWidget(origCorner);
        const QPointF p1 = canvas.mapPageNormalizedToWidget(origCorner + QPointF(0.06, 0.04));
        QMouseEvent press(QEvent::MouseButtonPress, p0, p0, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, p1, p1, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent rel(QEvent::MouseButtonRelease, p1, p1, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&canvas, &press);
        QApplication::sendEvent(&canvas, &move);
        QApplication::sendEvent(&canvas, &rel);
        QApplication::processEvents();

        const QPointF movedCorner = sess.activePanel()->polygonCorners[0];
        const bool cornerMoved = (QLineF(movedCorner, origCorner).length() > 0.03);
        sess.undo();
        const QPointF undoneCorner = sess.activePanel()->polygonCorners[0];
        const bool cornerRestored = (QLineF(undoneCorner, origCorner).length() < 1.0e-3);

        if (!cornerMoved || !cornerRestored) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G52: moved=%1 restored=%2 orig=(%3,%4) after=(%5,%6)")
                    .arg(cornerMoved).arg(cornerRestored)
                    .arg(origCorner.x()).arg(origCorner.y()).arg(movedCorner.x()).arg(movedCorner.y()));
            return 82;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G52 [v9.0 PolygonVertexDrag]: drag=OK undo=OK."));
        ++guiVerified;
    }

    /* G53: ScriptEditorDialog row count, filter, inline dialogue edit & vertical toggle */
    {
        StudioSession sess;
        sess.loadCrowStudioStarterChapter();
        int totalBalloons = 0;
        for (const PageNode &pg : sess.document().pages) {
            for (const PanelNode &pn : pg.panels) totalBalloons += static_cast<int>(pn.balloons.size());
        }

        ScriptEditorDialog dlg(&sess);
        dlg.show();
        QApplication::processEvents();
        const int rows = dlg.totalRowCount();
        dlg.setFilterText(QStringLiteral("zzzz_no_match_v9"));
        const int hiddenVis = dlg.visibleRowCount();
        dlg.setFilterText(QString());
        const int allVis = dlg.visibleRowCount();

        QTableWidget *tbl = dlg.tableWidget();
        const QString beforeDlg = tbl && tbl->rowCount() > 0 ? tbl->item(0, 4)->text() : QString();
        if (tbl && tbl->rowCount() > 0) {
            tbl->item(0, 4)->setText(QStringLiteral("Edited via Script Editor V9"));
            tbl->item(0, 3)->setCheckState(Qt::Checked);
            QApplication::processEvents();
        }
        const bool editApplied = (beforeDlg != QLatin1String("Edited via Script Editor V9"))
            && ScriptEditorDialog::exportChapterScriptText(sess.document()).contains(QLatin1String("Edited via Script Editor V9"));
        sess.undo();
        sess.undo();

        if (rows != totalBalloons || rows < 2 || hiddenVis != 0 || allVis != rows || !editApplied) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G53: rows=%1/%2 hidVis=%3 allVis=%4 edit=%5")
                    .arg(rows).arg(totalBalloons).arg(hiddenVis).arg(allVis).arg(editApplied));
            return 83;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G53 [v9.0 ScriptEditorDialog]: rows=%1 filter=OK edit=OK.").arg(rows));
        ++guiVerified;
    }

    /* G54: Canvas Transform menu/HUD, CBZ/Script/Polygon actions & CommandPalette indexing */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        QApplication::processEvents();

        auto *flipH = win.findChild<QAction *>(QStringLiteral("actionFlipCanvasH"));
        auto *flipV = win.findChild<QAction *>(QStringLiteral("actionFlipCanvasV"));
        auto *rotL = win.findChild<QAction *>(QStringLiteral("actionRotateCanvasLeft"));
        auto *rotR = win.findChild<QAction *>(QStringLiteral("actionRotateCanvasRight"));
        auto *rst = win.findChild<QAction *>(QStringLiteral("actionResetCanvasTransform"));
        auto *scriptAct = win.findChild<QAction *>(QStringLiteral("actionScriptEditor"));
        auto *cbzAct = win.findChild<QAction *>(QStringLiteral("actionExportCbz"));
        auto *polyAct = win.findChild<QAction *>(QStringLiteral("actionConvertPanelPolygon"));
        auto *blAct = win.findChild<QAction *>(QStringLiteral("actionTogglePanelBorderless"));
        auto *hudBtn = win.findChild<QPushButton *>(QStringLiteral("statusCanvasTransformBtn"));
        auto *swapBtn = win.findChild<QPushButton *>(QStringLiteral("brushSwapColorBtn"));

        const bool allPresent = flipH && flipV && rotL && rotR && rst && scriptAct && cbzAct && polyAct && blAct && hudBtn && swapBtn;
        bool hudActiveOk = false;
        bool hudResetOk = false;
        if (allPresent) {
            rotR->trigger();
            flipH->trigger();
            QApplication::processEvents();
            hudActiveOk = hudBtn->text().contains(QLatin1String("15")) && hudBtn->text().contains(QLatin1String("FlipH"));
            hudBtn->click();
            QApplication::processEvents();
            hudResetOk = hudBtn->text().contains(QLatin1String("0")) && !hudBtn->text().contains(QLatin1String("FlipH"));
        }

        CommandPaletteDialog pal(&win);
        pal.setFilterText(QStringLiteral("CBZ"));
        const bool cbzPal = pal.topMatchText().contains(QLatin1String("CBZ"), Qt::CaseInsensitive);
        pal.setFilterText(QStringLiteral("Chapter Script"));
        const bool scrPal = pal.topMatchText().contains(QLatin1String("Chapter Script"), Qt::CaseInsensitive);

        if (!allPresent || !hudActiveOk || !hudResetOk || !cbzPal || !scrPal) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G54: present=%1 active=%2 reset=%3 cbz=%4 scr=%5")
                    .arg(allPresent).arg(hudActiveOk).arg(hudResetOk).arg(cbzPal).arg(scrPal));
            return 84;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G54 [v9.0 Transform+CBZ+Palette]: hud=OK reset=OK palette=CBZ/Script OK."));
        ++guiVerified;
    }

    return 0;
}
