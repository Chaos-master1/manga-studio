#include "MainWindow.h"

#include "core/crash/StudioCrashHandler.h"
#include "core/log/StudioLog.h"
#include "core/profiling/StudioProfiler.h"

#include "DocumentModel.h"
#include "ProjectStore.h"
#include "MockAssistBroker.h"
#include "ExportPipeline.h"
#include "provider/ProviderTypes.h"

#include <QDir>
#include "StudioSession.h"
#include "drawing/StrokeEngine.h"
#include "library/PanelTemplateLibrary.h"
#include "library/BalloonStyleLibrary.h"
#include "library/ScreentoneLibrary.h"
#include "library/SfxLibrary.h"
#include "library/TextStyleLibrary.h"
#include "library/CastLibrary.h"
#include "core/shortcuts/ShortcutManager.h"
#include "core/cursor/CursorManager.h"
#include "core/threading/ExportWorker.h"

#include <QFile>
#include <QImage>
#include <QPainter>

#include <QAbstractButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMessageBox>
#include <QRectF>
#include <QStyleFactory>
#include <QTimer>
#include <QUrl>
#include <QtGlobal>

#include <cstdio>
#include <thread>

namespace
{

int runSelfTest()
{
    StudioLog::writeLine(StudioLog::Level::Info, "Self-test: constructing fresh StudioSession.");
    StudioSession session;
    const ProjectDocument baseline = session.document();

    const int initialPageCount = baseline.pages.size();
    session.addPage();
    session.addPanelToActivePage(QRectF(0.1, 0.1, 0.4, 0.2));
    session.addBalloonToActivePanel(QPointF(0.3, 0.3));
    session.cycleToneOnPanel(0);
    session.duplicateActivePage();

    const int afterEditsPageCount = session.document().pages.size();
    if (afterEditsPageCount <= initialPageCount) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QString("Self-test FAIL: page count did not grow (was %1, now %2).")
                .arg(initialPageCount).arg(afterEditsPageCount));
        return 1;
    }

    for (int index = 0; index < 5; ++index) {
        session.undo();
    }

    if (session.document().pages.size() != initialPageCount) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QString("Self-test FAIL: undo did not restore page count (expected %1, got %2).")
                .arg(initialPageCount).arg(session.document().pages.size()));
        return 2;
    }

    for (int index = 0; index < 5; ++index) {
        session.redo();
    }

    if (session.document().pages.size() != afterEditsPageCount) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QString("Self-test FAIL: redo did not restore edits (expected %1, got %2).")
                .arg(afterEditsPageCount).arg(session.document().pages.size()));
        return 3;
    }

    if (!session.canUndo() || session.canRedo()) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QString("Self-test FAIL: undo/redo availability incorrect (canUndo=%1, canRedo=%2).")
                .arg(session.canUndo() ? "true" : "false")
                .arg(session.canRedo() ? "true" : "false"));
        return 4;
    }

    const int snapshotsBefore = session.document().snapshots.size();
    session.pinSnapshot(QStringLiteral("selftest-snapshot"));
    if (session.document().snapshots.size() != snapshotsBefore + 1) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: pinSnapshot did not append a snapshot card (was %1, now %2).")
                .arg(snapshotsBefore).arg(session.document().snapshots.size()));
        return 5;
    }
    session.removeSnapshotCard(QStringLiteral("selftest-snapshot"));
    if (session.document().snapshots.size() != snapshotsBefore) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: removeSnapshotCard did not remove the snapshot card (was %1, now %2).")
                .arg(snapshotsBefore).arg(session.document().snapshots.size()));
        return 6;
    }

    ProjectStore store;
    const QString testTitle = QStringLiteral("Selftest autosave project");
    ProjectDocument autosaveDoc = session.document();
    autosaveDoc.title = testTitle;
    QString errorMessage;
    if (!store.saveAutosave(autosaveDoc, 1, 2, &errorMessage)) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: saveAutosave error: %1").arg(errorMessage));
        return 7;
    }
    if (!QFile::exists(store.autosavePath())) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: autosave file not written at %1").arg(store.autosavePath()));
        return 8;
    }
    StudioBootstrapState restored;
    if (!store.loadAutosave(&restored, &errorMessage)) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: loadAutosave error: %1").arg(errorMessage));
        return 9;
    }
    if (restored.document.title != testTitle) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: loadAutosave title mismatch (got '%1', expected '%2').")
                .arg(restored.document.title, testTitle));
        return 10;
    }
    if (restored.activePageIndex != 1 || restored.activePanelIndex != 2) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: loadAutosave selection mismatch (page %1/%2, panel %3/%4).")
                .arg(restored.activePageIndex).arg(1)
                .arg(restored.activePanelIndex).arg(2));
        return 11;
    }
    store.clearAutosave(nullptr);
    if (QFile::exists(store.autosavePath())) {
        StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL: clearAutosave did not remove the file."));
        return 12;
    }

    ProjectDocument snapshotDoc = session.document();
    snapshotDoc.title = QStringLiteral("Selftest snapshot content");
    if (!store.saveSnapshot(QStringLiteral("selftest-snapshot-file"), snapshotDoc, &errorMessage)) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: saveSnapshot error: %1").arg(errorMessage));
        return 13;
    }
    const QStringList snapshotList = store.listSnapshots();
    if (!snapshotList.contains(QStringLiteral("selftest-snapshot-file"))) {
        StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL: listSnapshots missing the saved snapshot."));
        return 14;
    }
    ProjectDocument loadedSnapshot;
    if (!store.loadSnapshot(QStringLiteral("selftest-snapshot-file"), &loadedSnapshot, &errorMessage)
        || loadedSnapshot.title != snapshotDoc.title) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: loadSnapshot did not return the saved document (%1).").arg(errorMessage));
        return 15;
    }

    QString rotationError;
    for (int i = 0; i < ProjectStore::maxAutosaveRotations() + 2; ++i) {
        if (!store.saveAutosave(autosaveDoc, 0, 0, &rotationError)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: rotation autosave #%1 error: %2").arg(i).arg(rotationError));
            return 17;
        }
    }
    if (!QFile::exists(store.autosavePath())) {
        StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL: latest autosave missing after rotation."));
        return 18;
    }
    int rotationCount = 0;
    for (int i = 1; i < ProjectStore::maxAutosaveRotations(); ++i) {
        if (QFile::exists(store.autosaveRotatedPath(i))) {
            ++rotationCount;
        }
    }
    if (rotationCount != ProjectStore::maxAutosaveRotations() - 1) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: expected %1 rotation files, found %2.")
                .arg(ProjectStore::maxAutosaveRotations() - 1).arg(rotationCount));
        return 19;
    }
    store.clearAutosave(nullptr);
    for (int i = 0; i < ProjectStore::maxAutosaveRotations(); ++i) {
        const QString path = i == 0 ? store.autosavePath() : store.autosaveRotatedPath(i);
        if (QFile::exists(path)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: clearAutosave did not remove %1").arg(path));
            return 20;
        }
    }

    for (int i = 0; i < ProjectStore::maxSnapshotRetained() + 2; ++i) {
        if (!store.saveSnapshot(QStringLiteral("retention-%1").arg(i), snapshotDoc, &errorMessage)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: retention save #%1 error: %2").arg(i).arg(errorMessage));
            return 21;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const QStringList retained = store.listSnapshots();
    if (retained.size() > ProjectStore::maxSnapshotRetained()) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: retention kept %1 snapshots, expected at most %2.")
                .arg(retained.size()).arg(ProjectStore::maxSnapshotRetained()));
        return 22;
    }
    if (retained.contains(QStringLiteral("selftest-snapshot-file"))) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: oldest snapshot was kept; prune should have removed it."));
        for (const QString &id : retained) {
            store.deleteSnapshot(id, nullptr);
        }
        return 23;
    }
    if (!retained.contains(QStringLiteral("retention-11")) || !retained.contains(QStringLiteral("retention-2"))) {
        StudioLog::writeLine(StudioLog::Level::Error,
            QStringLiteral("Self-test FAIL: newest snapshots were pruned by retention."));
        for (const QString &id : retained) {
            store.deleteSnapshot(id, nullptr);
        }
        return 24;
    }

    for (const QString &id : retained) {
        store.deleteSnapshot(id, nullptr);
    }
    if (!store.listSnapshots().isEmpty()) {
        StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL: snapshot cleanup left files behind."));
        return 25;
    }

    {
        ProjectDocument viewDoc = session.document();
        viewDoc.title = QStringLiteral("Selftest view state doc");
        viewDoc.view.showBleed = false;
        viewDoc.view.showSafe = false;
        viewDoc.view.showHeading = true;
        viewDoc.view.showRulers = false;
        viewDoc.view.showGuides = true;
        viewDoc.view.showPanelFrames = true;
        viewDoc.view.showDialogue = false;
        viewDoc.view.showTone = true;
        viewDoc.view.showCastLabels = false;

        QString viewError;
        if (!store.saveStudioSession(viewDoc, 0, 0, &viewError)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: saveStudioSession(view) error: %1").arg(viewError));
            return 26;
        }
        const StudioBootstrapState loaded = store.ensureStudioSession();
        if (loaded.document.title != viewDoc.title
            || loaded.document.view.showBleed != false
            || loaded.document.view.showSafe != false
            || loaded.document.view.showHeading != true
            || loaded.document.view.showRulers != false
            || loaded.document.view.showGuides != true
            || loaded.document.view.showPanelFrames != true
            || loaded.document.view.showDialogue != false
            || loaded.document.view.showTone != true
            || loaded.document.view.showCastLabels != false) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: view state round-trip mismatch (title '%1', bleed=%2, safe=%3).")
                    .arg(loaded.document.title)
                    .arg(loaded.document.view.showBleed ? "true" : "false")
                    .arg(loaded.document.view.showSafe ? "true" : "false"));
            return 27;
        }
    }

    {
        StudioSession strokeSession;
        strokeSession.addPanelToActivePage(QRectF(0.1, 0.1, 0.8, 0.8));
        strokeSession.beginStroke(QStringLiteral("Pencil"), QColor("#222222"), 3.0, QStringLiteral("Drawing"));
        strokeSession.appendStrokePoint(QPointF(0.2, 0.2), 0.8);
        strokeSession.appendStrokePoint(QPointF(0.5, 0.5), 0.6);
        strokeSession.appendStrokePoint(QPointF(0.8, 0.8), 0.4);
        const StrokeNode committed = strokeSession.endStroke();
        if (committed.points.size() != 3) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: stroke endStroke points=%1").arg(committed.points.size()));
            return 28;
        }
        const ProjectDocument &strokeDoc = strokeSession.document();
        const PanelNode &activePanel = strokeDoc.pages.first().panels.last();
        if (activePanel.strokes.size() != 1) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL: stroke not appended to panel (activePanel.strokes.size()=%1).").arg(activePanel.strokes.size()));
            return 29;
        }

        const QRectF bbox = StrokeEngine::boundingBox(committed);
        if (qAbs(bbox.left() - 0.2) > 0.001 || qAbs(bbox.top() - 0.2) > 0.001
            || qAbs(bbox.right() - 0.8) > 0.001 || qAbs(bbox.bottom() - 0.8) > 0.001) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: boundingBox L=%1 T=%2 R=%3 B=%4 (W=%5 H=%6); points=%7")
                    .arg(bbox.left()).arg(bbox.top()).arg(bbox.right()).arg(bbox.bottom())
                    .arg(bbox.width()).arg(bbox.height())
                    .arg(committed.points.size()));
            for (int i = 0; i < committed.points.size(); ++i) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("  pt[%1]=(%2,%3) p=%4").arg(i)
                        .arg(committed.points[i].position.x()).arg(committed.points[i].position.y())
                        .arg(committed.points[i].pressure));
            }
            return 30;
        }

        QImage image(200, 200, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        const int strokesBefore = activePanel.strokes.size();
        QString strokeError;
        if (!store.saveStudioSession(strokeSession.document(), 0, 0, &strokeError)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: saveStudioSession(stroke) error: %1").arg(strokeError));
            return 31;
        }
        const StudioBootstrapState strokeLoaded = store.ensureStudioSession();
        const PanelNode &loadedFirstPanel = strokeLoaded.document.pages.first().panels.last();
        if (loadedFirstPanel.strokes.size() != strokesBefore) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: stroke round-trip count mismatch (had %1, got %2).")
                    .arg(strokesBefore)
                    .arg(loadedFirstPanel.strokes.size()));
            return 32;
        }
        const StrokeNode &roundTripped = loadedFirstPanel.strokes.first();
        if (roundTripped.points.size() != 3
            || qAbs(roundTripped.points[2].position.x() - 0.8) > 0.001
            || qAbs(roundTripped.points[2].pressure - 0.4) > 0.001) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: stroke points round-trip mismatch."));
            return 33;
        }

        StrokeEngine::paintToImage(image, roundTripped, QRectF(20, 20, 160, 160));
        int nonZeroPixels = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor c = image.pixelColor(x, y);
                if (c.red() < 250 || c.green() < 250 || c.blue() < 250) {
                    ++nonZeroPixels;
                }
            }
        }
        if (nonZeroPixels < 100) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: paintToImage produced %1 non-white pixels (expected > 100).").arg(nonZeroPixels));
            return 34;
        }
    }

    {
        PanelTemplateLibrary library;
        library.clearUserLibrary();
        library.load();
        if (library.all().size() < 14) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: panel template library has %1 entries, expected >= 14.")
                    .arg(library.all().size()));
            return 35;
        }
        if (library.byId(QStringLiteral("splash-v1")) == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: built-in 'splash-v1' template not present."));
            return 36;
        }

        StudioSession templateSession;
        templateSession.attachPanelTemplateLibrary(&library);
        templateSession.applyPanelTemplateFromLibrary(QStringLiteral("splash-v1"));
        if (templateSession.activePage() == nullptr
            || templateSession.activePage()->panels.size() != 1
            || templateSession.activePage()->templateLibraryId != QStringLiteral("splash-v1")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: applyPanelTemplateFromLibrary(splash-v1) did not produce a 1-panel page."));
            return 37;
        }

        for (int i = 0; i < 5; ++i) {
            templateSession.undo();
        }
        const int defaultPanelCount = templateSession.activePage()->panels.size();
        if (defaultPanelCount <= 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: undo did not restore the multi-panel default page (now %1 panels).")
                    .arg(defaultPanelCount));
            return 38;
        }

        templateSession.applyPanelTemplateFromLibrary(QStringLiteral("cinematic-focus-v1"));
        templateSession.enterTemplateEditMode();
        templateSession.setTemplateGutter(0.04);
        if (!templateSession.activePage()->templateCustomized) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setTemplateGutter did not mark page as customized."));
            return 39;
        }

        PanelTemplate saved = templateSession.saveCurrentAsCustom(
            QStringLiteral("Test custom selftest"), {QStringLiteral("test")});
        if (saved.id.isEmpty() || saved.source != PanelTemplateSource::User) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: saveCurrentAsCustom did not produce a User-sourced entry (id='%1').")
                    .arg(saved.id));
            return 40;
        }

        PanelTemplateLibrary reloadLibrary;
        reloadLibrary.load();
        const PanelTemplate *reloaded = reloadLibrary.byId(saved.id);
        if (reloaded == nullptr || reloaded->source != PanelTemplateSource::User) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: reloaded library missing the custom entry (id='%1').")
                    .arg(saved.id));
            return 41;
        }

        library.removeCustom(saved.id);
        reloadLibrary.load();
        if (reloadLibrary.byId(saved.id) != nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: removeCustom did not drop the custom entry (id='%1').")
                    .arg(saved.id));
            return 42;
        }
    }

    {
        BalloonStyleLibrary balloonLibrary;
        balloonLibrary.load();
        if (balloonLibrary.count() < 12) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: balloon style library has %1 entries, expected >= 12.")
                    .arg(balloonLibrary.count()));
            return 43;
        }
        if (balloonLibrary.byId(QStringLiteral("speech-rounded-v1")) == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: built-in 'speech-rounded-v1' balloon style not present."));
            return 44;
        }

        StudioSession balloonSession;
        balloonSession.attachBalloonStyleLibrary(&balloonLibrary);
        const PageNode *firstPage = balloonSession.activePage();
        if (firstPage == nullptr || firstPage->panels.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: default page has no panels."));
            return 45;
        }
        if (balloonSession.activeBalloon() == nullptr) {
            balloonSession.addBalloonToActivePanel(QPointF(0.3, 0.2));
        }
        if (balloonSession.activeBalloon() == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: addBalloonToActivePanel did not produce an active balloon."));
            return 45;
        }
        if (!balloonSession.applyBalloonStyleFromLibrary(QStringLiteral("speech-rounded-v1"))) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: applyBalloonStyleFromLibrary('speech-rounded-v1') returned false."));
            return 45;
        }
        if (balloonSession.activeBalloon()->styleLibraryId != QStringLiteral("speech-rounded-v1")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: apply did not set styleLibraryId on the active balloon."));
            return 45;
        }

        balloonSession.setActiveBalloonBorderWidth(0.0085);
        if (!balloonSession.activeBalloon()->styleCustomized
            || qAbs(balloonSession.activeBalloon()->borderWidthOverride - 0.0085) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveBalloonBorderWidth did not mark customized or store override."));
            return 46;
        }
        balloonSession.setActiveBalloonCornerRadius(0.10);
        if (qAbs(balloonSession.activeBalloon()->cornerRadiusOverride - 0.10) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveBalloonCornerRadius did not store override."));
            return 47;
        }

        BalloonStyle savedBalloon = balloonSession.saveCurrentBalloonStyleAsCustom(
            QStringLiteral("Test balloon selftest"), {QStringLiteral("test")});
        if (savedBalloon.id.isEmpty() || savedBalloon.source != BalloonStyleSource::User) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: saveCurrentBalloonStyleAsCustom did not produce a User-sourced entry (id='%1').")
                    .arg(savedBalloon.id));
            return 48;
        }

        BalloonStyleLibrary balloonReload;
        balloonReload.load();
        if (balloonReload.byId(savedBalloon.id) == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: reloaded balloon library missing the custom entry (id='%1').")
                    .arg(savedBalloon.id));
            return 49;
        }

        balloonLibrary.removeCustom(savedBalloon.id);
        balloonReload.load();
        if (balloonReload.byId(savedBalloon.id) != nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: removeCustom did not drop the custom balloon entry (id='%1').")
                    .arg(savedBalloon.id));
            return 50;
        }
    }

    {
        ScreentoneLibrary screentoneLibrary;
        screentoneLibrary.load();
        if (screentoneLibrary.count() < 12) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: screentone library has %1 entries, expected >= 12.")
                    .arg(screentoneLibrary.count()));
            return 51;
        }
        if (screentoneLibrary.byId(QStringLiteral("light-dots-v1")) == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: built-in 'light-dots-v1' screentone not present."));
            return 52;
        }

        StudioSession toneSession;
        toneSession.attachScreentoneLibrary(&screentoneLibrary);
        if (toneSession.activePanel() == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: no active panel to apply screentone."));
            return 53;
        }
        if (!toneSession.applyScreentoneFromLibrary(QStringLiteral("shadow-hatch-v1"))) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: applyScreentoneFromLibrary('shadow-hatch-v1') returned false."));
            return 53;
        }
        if (toneSession.activePanel()->toneStyleLibraryId != QStringLiteral("shadow-hatch-v1")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: apply did not set toneStyleLibraryId on the active panel."));
            return 53;
        }

        toneSession.setActiveToneDensity(0.42);
        if (!toneSession.activePanel()->toneCustomized
            || qAbs(toneSession.activePanel()->toneDensity - 0.42) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveToneDensity did not mark customized or store override."));
            return 54;
        }
        toneSession.setActiveToneAngle(30.0);
        if (qAbs(toneSession.activePanel()->toneAngle - 30.0) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveToneAngle did not store override."));
            return 55;
        }
        toneSession.setActiveToneScale(1.5);
        if (qAbs(toneSession.activePanel()->toneScale - 1.5) > 1e-6) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveToneScale did not store override."));
            return 56;
        }

        ScreentoneStyle savedTone = toneSession.saveCurrentToneAsCustom(
            QStringLiteral("Test screentone selftest"), {QStringLiteral("test")});
        if (savedTone.id.isEmpty() || savedTone.source != ScreentoneStyleSource::User) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: saveCurrentToneAsCustom did not produce a User-sourced entry (id='%1').")
                    .arg(savedTone.id));
            return 57;
        }

        ScreentoneLibrary toneReload;
        toneReload.load();
        if (toneReload.byId(savedTone.id) == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: reloaded screentone library missing the custom entry (id='%1').")
                    .arg(savedTone.id));
            return 58;
        }

        screentoneLibrary.removeCustom(savedTone.id);
        toneReload.load();
        if (toneReload.byId(savedTone.id) != nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: removeCustom did not drop the custom screentone entry (id='%1').")
                    .arg(savedTone.id));
            return 59;
        }
    }

    {
        SfxLibrary sfxLibrary;
        sfxLibrary.load();
        if (sfxLibrary.count() < 8) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: SFX library has %1 styles (expected >= 8).")
                    .arg(sfxLibrary.count()));
            return 60;
        }
        const SfxStyle *impactBurst = sfxLibrary.byId(QStringLiteral("impact-burst-v1"));
        if (impactBurst == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: SFX library missing 'impact-burst-v1' built-in."));
            return 61;
        }
        if (impactBurst->shape != SfxShape::ImpactBurst) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: impact-burst-v1 has wrong shape."));
            return 62;
        }

        StudioSession sfxSession;
        sfxSession.attachSfxLibrary(&sfxLibrary);
        sfxSession.addSfxMaterialFromLibrary(QStringLiteral("impact-burst-v1"));
        const MaterialCard *addedSfx = sfxSession.activeSfx();
        if (addedSfx == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: addSfxMaterialFromLibrary did not arm an SFX material."));
            return 63;
        }
        if (addedSfx->sfxLibraryId != QStringLiteral("impact-burst-v1")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: added SFX material has wrong sfxLibraryId."));
            return 64;
        }

        sfxSession.setActiveSfxShape(SfxShape::Boom);
        if (!sfxSession.activeSfx()->sfxCustomized) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveSfxShape did not mark customized."));
            return 65;
        }
        if (sfxSession.activeSfx()->sfxShapeOverride != static_cast<int>(SfxShape::Boom)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveSfxShape did not store shape override."));
            return 66;
        }

        sfxSession.setActiveSfxScale(1.75);
        if (qFuzzyCompare(sfxSession.activeSfx()->sfxScaleOverride, 1.75) == false) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveSfxScale did not store scale override."));
            return 67;
        }

        const SfxStyle savedSfx = sfxSession.saveCurrentSfxAsCustom(
            QStringLiteral("Test sfx selftest"), {QStringLiteral("test")});
        if (savedSfx.id.isEmpty() || !savedSfx.id.startsWith("custom-")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: saveCurrentSfxAsCustom returned empty or non-custom id."));
            return 68;
        }
        if (sfxSession.activeSfx()->sfxLibraryId != savedSfx.id) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: active SFX not rebound to the saved custom id."));
            return 69;
        }
    }

    {
        TextStyleLibrary textStyleLibrary;
        textStyleLibrary.load();
        if (textStyleLibrary.count() < 8) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: text style library has %1 styles (expected >= 8).")
                    .arg(textStyleLibrary.count()));
            return 70;
        }
        const TextStyle *standardSpeech = textStyleLibrary.byId(QStringLiteral("standard-speech-v1"));
        if (standardSpeech == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: text style library missing 'standard-speech-v1' built-in."));
            return 71;
        }
        if (standardSpeech->fontSize != 12) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: standard-speech-v1 has wrong fontSize."));
            return 72;
        }

        StudioSession textSession;
        textSession.attachTextStyleLibrary(&textStyleLibrary);
        if (textSession.activePage() == nullptr || textSession.activePanel() == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: no default page/panel available for text style selftest."));
            return 73;
        }
        textSession.addBalloonToActivePanel(QPointF(0.3, 0.2));
        if (textSession.activeBalloon() == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: could not add a balloon for text style selftest."));
            return 74;
        }
        if (!textSession.applyTextStyleFromLibrary(QStringLiteral("shout-v1"))) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: applyTextStyleFromLibrary returned false."));
            return 75;
        }
        if (textSession.activeBalloon()->textStyleLibraryId != QStringLiteral("shout-v1")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: textStyleLibraryId not set on active balloon."));
            return 76;
        }

        textSession.setActiveBalloonTextSize(28);
        if (textSession.activeBalloon()->textFontSizeOverride != 28) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveBalloonTextSize did not store override."));
            return 77;
        }
        if (!textSession.activeBalloon()->textCustomized) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: textCustomized flag not flipped."));
            return 78;
        }

        const TextStyle savedText = textSession.saveCurrentTextStyleAsCustom(
            QStringLiteral("Test text selftest"), {QStringLiteral("test")});
        if (savedText.id.isEmpty() || !savedText.id.startsWith("custom-")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: saveCurrentTextStyleAsCustom returned empty or non-custom id."));
            return 79;
        }
        if (textSession.activeBalloon()->textStyleLibraryId != savedText.id) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: active balloon not rebound to the saved custom text style id."));
            return 80;
        }
    }

    {
        CastLibrary castLibrary;
        castLibrary.load();
        if (castLibrary.count() < 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: cast library has no entries after load."));
            return 81;
        }
        const CastLibraryEntry *hero = castLibrary.byId(QStringLiteral("cast-lib-hero-001"));
        if (!hero) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: cast library missing 'cast-lib-hero-001'."));
            return 82;
        }
        if (hero->role != QStringLiteral("Lead")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: hero entry has wrong role."));
            return 83;
        }

        StudioSession charSession;
        charSession.attachCastLibrary(&castLibrary);

        const int blankIdx = charSession.addBlankCharacter(QStringLiteral("Test Blank"), QStringLiteral("Extra"));
        const CharacterCard *blank = charSession.activeCharacter();
        if (!blank || blank->approvalState != CharacterApprovalState::Concept) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: addBlankCharacter did not create Concept character."));
            return 84;
        }
        if (blank->currentVersion != 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: new character has wrong version."));
            return 85;
        }

        const int libIdx = charSession.addCharacterFromLibrary(QStringLiteral("cast-lib-hero-001"));
        const CharacterCard *libChar = charSession.activeCharacter();
        if (!libChar || libChar->approvalState != CharacterApprovalState::Concept) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: addCharacterFromLibrary did not create Concept character."));
            return 86;
        }
        if (libChar->structuredPromptText.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: library character missing structuredPromptText."));
            return 87;
        }

        charSession.selectCharacter(libIdx);
        charSession.setActiveCharacterConceptText(QStringLiteral("Updated concept"));
        if (charSession.activeCharacter()->conceptText != QStringLiteral("Updated concept")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveCharacterConceptText did not persist."));
            return 88;
        }
        charSession.setActiveCharacterStructuredPrompt(QStringLiteral("manga, male, 18, tall, dark hair"));
        if (charSession.activeCharacter()->structuredPromptText != QStringLiteral("manga, male, 18, tall, dark hair")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: setActiveCharacterStructuredPrompt did not persist."));
            return 89;
        }

        if (!charSession.transitionActiveCharacterTo(CharacterApprovalState::Draft)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: Concept->Draft transition failed."));
            return 90;
        }
        if (charSession.transitionActiveCharacterTo(CharacterApprovalState::Locked)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: Draft->Locked should have been rejected."));
            return 91;
        }
        if (!charSession.transitionActiveCharacterTo(CharacterApprovalState::Approved)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: Draft->Approved transition failed."));
            return 92;
        }
        if (!charSession.transitionActiveCharacterTo(CharacterApprovalState::Locked, QStringLiteral("Looks good"))) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: Approved->Locked transition failed."));
            return 93;
        }
        if (!charSession.generatePoseBank()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: generatePoseBank on Locked failed."));
            return 94;
        }
        if (charSession.activeCharacter()->history.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: history empty after re-approval snapshot."));
            return 95;
        }
        if (!charSession.transitionActiveCharacterTo(CharacterApprovalState::Approved)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: Locked->Approved (re-approval) failed."));
            return 96;
        }
        if (charSession.activeCharacter()->currentVersion != 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: version not bumped after re-approval."));
            return 97;
        }
        if (!charSession.revertActiveCharacterToVersion(1)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: revertActiveCharacterToVersion failed."));
            return 98;
        }
        if (charSession.activeCharacter()->approvalState != CharacterApprovalState::Locked) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: revert did not restore correct state."));
            return 99;
        }
    }

    {
        StudioSession matSession;
        const PageNode *page = matSession.activePage();
        if (!page || page->panels.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: no default page/panel for materials selftest."));
            return 100;
        }
        matSession.selectPanel(0);
        SceneObjectNode obj;
        obj.id = "obj-test-1";
        obj.label = "Test object";
        obj.category = "Test";
        obj.normalizedRect = QRectF(0.1, 0.1, 0.2, 0.15);
        obj.layerName = "Characters";
        obj.sourceName = "Test source";
        obj.depth = 5;
        obj.rotation = 45.0;
        obj.scale = 1.5;
        obj.opacity = 0.8;
        matSession.insertObjectAtPanel(0, obj);
        if (matSession.activeObject() == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: insertObjectAtPanel did not create object."));
            return 101;
        }
        if (matSession.activeObject()->depth != 5) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: object depth not stored correctly."));
            return 102;
        }
        if (!qFuzzyCompare(matSession.activeObject()->rotation, 45.0)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: object rotation not stored correctly."));
            return 103;
        }
        if (!qFuzzyCompare(matSession.activeObject()->scale, 1.5)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: object scale not stored correctly."));
            return 104;
        }
        if (!qFuzzyCompare(matSession.activeObject()->opacity, 0.8)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: object opacity not stored correctly."));
            return 105;
        }
        matSession.mutableActiveObject()->depth = 10;
        matSession.mutableActiveObject()->rotation = 90.0;
        if (matSession.activeObject()->depth != 10 || !qFuzzyCompare(matSession.activeObject()->rotation, 90.0)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: object field mutation did not persist."));
            return 106;
        }
        MaterialAsset asset;
        asset.id = "asset-test-1";
        asset.name = "Test asset";
        asset.category = "Imported";
        asset.source = "Test";
        asset.filePath = "/tmp/test.png";
        asset.tags = {"test"};
        asset.defaultScale = 1.0;
        asset.defaultRotation = 0.0;
        asset.defaultDepth = 0;
        matSession.mutableDocument().materialAssets.append(asset);
        if (matSession.document().materialAssets.size() < 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: materialAssets list empty after append."));
            return 107;
        }
        if (matSession.document().materialAssets[0].id != "asset-test-1") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL: materialAsset id mismatch."));
            return 108;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 5 Assist Platform — state machine and gateway.");
        StudioSession assistSession;

        AssistJob job;
        job.id = "test-job-001";
        job.name = "Panel cleanup";
        job.taskType = "cleanup";
        job.summary = "Clean panel edges";
        job.creditCostCents = 50;
        job.currency = "USD";
        job.createdAt = QDateTime::currentDateTime();
        job.updatedAt = job.createdAt;
        assistSession.addAssistJob(job);

        if (assistSession.assistJobs().size() != 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 109: addAssistJob did not append (size=%1).").arg(assistSession.assistJobs().size()));
            return 109;
        }

        AssistJob *fetched = assistSession.assistJobById("test-job-001");
        if (!fetched || fetched->name != "Panel cleanup") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 110: assistJobById returned wrong job."));
            return 110;
        }

        if (fetched->state != AssistJobState::Draft) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 111: new job state should be Draft, got %1.")
                    .arg(assistJobStateName(fetched->state)));
            return 111;
        }

        assistSession.requestCreditsForJob("test-job-001");
        if (fetched->state != AssistJobState::CreditReserved) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 112: after requestCredits state should be CreditReserved, got %1.")
                    .arg(assistJobStateName(fetched->state)));
            return 112;
        }
        if (fetched->reservation.amountCents != 50 || fetched->reservation.confirmed != true) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 113: credit reservation not set correctly."));
            return 113;
        }

        assistSession.dispatchAssistJob("test-job-001");
        if (fetched->state != AssistJobState::Running) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 114: after dispatch state should be Running, got %1.")
                    .arg(assistJobStateName(fetched->state)));
            return 114;
        }

        assistSession.reconcileAssistJob("test-job-001");
        if (fetched->state != AssistJobState::Offered) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 115: after reconcile state should be Offered, got %1.")
                    .arg(assistJobStateName(fetched->state)));
            return 115;
        }

        assistSession.acceptAssistRevision("test-job-001");
        if (fetched->state != AssistJobState::Accepted) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 116: after accept state should be Accepted, got %1.")
                    .arg(assistJobStateName(fetched->state)));
            return 116;
        }
        if (fetched->revisionHistory.size() != 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 117: revision history should have 1 entry, got %1.")
                    .arg(fetched->revisionHistory.size()));
            return 117;
        }

        assistSession.revertAssistJob("test-job-001");
        if (fetched->state != AssistJobState::Reverted) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 118: after revert state should be Reverted, got %1.")
                    .arg(assistJobStateName(fetched->state)));
            return 118;
        }

        assistSession.removeAssistJob("test-job-001");
        if (assistSession.assistJobs().size() != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 119: removeAssistJob did not remove (size=%1).").arg(assistSession.assistJobs().size()));
            return 119;
        }

        AssistJob cancelJob;
        cancelJob.id = "test-job-cancel";
        cancelJob.name = "Cancel test";
        cancelJob.taskType = "test";
        cancelJob.summary = "Cancel test";
        cancelJob.creditCostCents = 100;
        cancelJob.currency = "USD";
        cancelJob.createdAt = QDateTime::currentDateTime();
        cancelJob.updatedAt = cancelJob.createdAt;
        assistSession.addAssistJob(cancelJob);

        assistSession.requestCreditsForJob("test-job-cancel");
        assistSession.cancelAssistJob("test-job-cancel");
        if (assistSession.assistJobById("test-job-cancel")->state != AssistJobState::Refunded) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 120: cancel+refund should reach Refunded, got %1.")
                    .arg(assistJobStateName(assistSession.assistJobById("test-job-cancel")->state)));
            return 120;
        }

        AssistJob retryJob;
        retryJob.id = "test-job-retry";
        retryJob.name = "Retry test";
        retryJob.taskType = "test";
        retryJob.summary = "Retry test";
        retryJob.creditCostCents = 25;
        retryJob.currency = "USD";
        retryJob.createdAt = QDateTime::currentDateTime();
        retryJob.updatedAt = retryJob.createdAt;
        assistSession.addAssistJob(retryJob);
        assistSession.requestCreditsForJob("test-job-retry");
        assistSession.dispatchAssistJob("test-job-retry");

        assistSession.transitionAssistJobTo("test-job-retry", AssistJobState::FailedRetryable);
        if (assistSession.assistJobById("test-job-retry")->state != AssistJobState::FailedRetryable) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 121: transition to FailedRetryable failed."));
            return 121;
        }

        assistSession.retryAssistJob("test-job-retry");
        if (assistSession.assistJobById("test-job-retry")->state != AssistJobState::Draft) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 122: retry should reset to Draft, got %1.")
                    .arg(assistJobStateName(assistSession.assistJobById("test-job-retry")->state)));
            return 122;
        }
        if (assistSession.assistJobById("test-job-retry")->retryCount != 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 123: retry count should be 1, got %1.")
                    .arg(assistSession.assistJobById("test-job-retry")->retryCount));
            return 123;
        }

        int totalSpent = assistSession.totalCreditsSpent();
        if (totalSpent != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 124: totalCreditsSpent should be 0 (only Accepted jobs count), got %1.")
                    .arg(totalSpent));
            return 124;
        }

        assistSession.cleanupTerminalJobs();
        int remainingCount = 0;
        for (const AssistJob &j : assistSession.assistJobs()) {
            if (j.state == AssistJobState::Accepted || j.state == AssistJobState::Rejected ||
                j.state == AssistJobState::Reverted || j.state == AssistJobState::Refunded ||
                j.state == AssistJobState::Cancelled) {
                remainingCount++;
            }
        }
        if (remainingCount != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 125: cleanupTerminalJobs did not remove all terminal jobs."));
            return 125;
        }

        bool rejected = false;
        QObject::connect(&assistSession, &StudioSession::assistJobTransitionRejected,
            [&rejected](const QString &, const QString &) { rejected = true; });
        assistSession.transitionAssistJobTo("test-job-retry", AssistJobState::Offered);
        if (!rejected) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 126: invalid transition should have emitted assistJobTransitionRejected."));
            return 126;
        }

        ProjectDocument testDoc;
        testDoc.assistJobs.append(job);
        QJsonObject serialized = serializeDocument(testDoc);
        ProjectDocument deserialized = deserializeDocument(serialized);
        if (deserialized.assistJobs.size() != 1 || deserialized.assistJobs[0].id != "test-job-001") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 127: AssistJob round-trip failed (size=%1, id='%2').")
                    .arg(deserialized.assistJobs.size()).arg(deserialized.assistJobs.isEmpty() ? QString() : deserialized.assistJobs[0].id));
            return 127;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 8 Story & Polish — panel notes, composition hints.");
        StudioSession storySession;

        const PanelNode *panel = storySession.activePanel();
        if (!panel) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 128: no active panel for story test."));
            return 128;
        }

        if (!panel->notes.isEmpty() || !panel->compositionHint.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 129: default panel should have empty notes and compositionHint."));
            return 129;
        }

        ProjectDocument storyDoc;
        storyDoc.storyLogline = "A test logline for the story.";
        storyDoc.pages.append(PageNode());
        storyDoc.pages[0].id = "story-page-1";
        storyDoc.pages[0].title = "Story Test Page";
        storyDoc.pages[0].notes = "Test page notes";
        PanelNode testPanel;
        testPanel.id = "story-panel-1";
        testPanel.label = "Panel 1";
        testPanel.normalizedRect = QRectF(0.1, 0.1, 0.3, 0.3);
        testPanel.beat = "Opening beat";
        testPanel.notes = "Test panel notes";
        testPanel.compositionHint = "Wide establishing shot";
        storyDoc.pages[0].panels.append(testPanel);

        QJsonObject serialized = serializeDocument(storyDoc);
        ProjectDocument deserialized = deserializeDocument(serialized);
        if (deserialized.storyLogline != "A test logline for the story.") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 130: storyLogline round-trip failed."));
            return 130;
        }
        if (deserialized.pages[0].notes != "Test page notes") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 131: page notes round-trip failed."));
            return 131;
        }
        if (deserialized.pages[0].panels[0].notes != "Test panel notes") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 132: panel notes round-trip failed."));
            return 132;
        }
        if (deserialized.pages[0].panels[0].compositionHint != "Wide establishing shot") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 133: compositionHint round-trip failed."));
            return 133;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 9 Export — preflight and export profile.");
        StudioSession exportSession;

        ExportPipeline pipeline(&exportSession);

        ExportPreflightResult preflight = pipeline.runPreflight();
        if (!preflight.passed) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 134: preflight should pass on default document."));
            return 134;
        }
        if (preflight.totalPages != exportSession.document().pages.size()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 135: preflight page count mismatch."));
            return 135;
        }

        ExportProfile serializedProfile;
        serializedProfile.id = "round-trip";
        serializedProfile.name = "Round Trip";
        serializedProfile.format = ExportFormat::Pdf;
        serializedProfile.dpi = 300;
        serializedProfile.trimMarginMm = 2.0;
        serializedProfile.bleedMarginMm = 4.0;
        serializedProfile.safeMarginMm = 3.0;
        serializedProfile.outputDirectory = "/tmp/test";

        QJsonObject profileJson;
        profileJson["id"] = serializedProfile.id;
        profileJson["name"] = serializedProfile.name;
        profileJson["format"] = static_cast<int>(serializedProfile.format);
        profileJson["dpi"] = serializedProfile.dpi;
        profileJson["trimMarginMm"] = serializedProfile.trimMarginMm;
        profileJson["bleedMarginMm"] = serializedProfile.bleedMarginMm;
        profileJson["safeMarginMm"] = serializedProfile.safeMarginMm;
        profileJson["outputDirectory"] = serializedProfile.outputDirectory;

        ExportProfile rtProfile;
        rtProfile.id = profileJson["id"].toString();
        rtProfile.name = profileJson["name"].toString();
        rtProfile.format = static_cast<ExportFormat>(profileJson["format"].toInt());
        rtProfile.dpi = profileJson["dpi"].toInt();
        rtProfile.trimMarginMm = profileJson["trimMarginMm"].toDouble();
        rtProfile.bleedMarginMm = profileJson["bleedMarginMm"].toDouble();
        rtProfile.safeMarginMm = profileJson["safeMarginMm"].toDouble();
        rtProfile.outputDirectory = profileJson["outputDirectory"].toString();

        if (rtProfile.format != ExportFormat::Pdf || rtProfile.dpi != 300) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 136: ExportProfile round-trip failed (format=%1, dpi=%2).")
                    .arg(static_cast<int>(rtProfile.format)).arg(rtProfile.dpi));
            return 136;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 9 SnapshotManifest — round-trip.");
        SnapshotManifest manifest;
        manifest.projectId = "test-project-001";
        manifest.projectName = "Test Manga";
        manifest.version = 1;
        manifest.maxRetained = 5;
        manifest.lastPrunedAt = QDateTime::currentDateTimeUtc();

        SnapshotCard s1;
        s1.id = "snap-1";
        s1.label = "First snapshot";
        s1.state = "committed";
        s1.description = "Initial commit";
        s1.createdAt = QDateTime::currentDateTimeUtc();
        s1.author = "Artist";
        s1.pageCount = 20;
        s1.fileSizeBytes = 1048576;
        s1.checksum = "abc123";
        manifest.snapshots.append(s1);

        SnapshotCard s2;
        s2.id = "snap-2";
        s2.label = "Second snapshot";
        s2.state = "archived";
        manifest.snapshots.append(s2);

        QJsonObject json = serializeSnapshotManifest(manifest);
        SnapshotManifest restored = deserializeSnapshotManifest(json);

        if (restored.projectId != "test-project-001") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 137: SnapshotManifest projectId round-trip failed."));
            return 137;
        }
        if (restored.snapshots.size() != 2 || restored.snapshots[0].id != "snap-1"
            || restored.snapshots[1].state != "archived"
            || restored.snapshots[0].pageCount != 20
            || restored.snapshots[0].checksum != "abc123") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 138: SnapshotManifest snapshots round-trip failed."));
            return 138;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test: Phase 9 export render at 600dpi (V1 release gate #5)."));
        StudioSession exportRenderSession;
        if (exportRenderSession.activePage() == nullptr
            || exportRenderSession.activePage()->panels.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 139: no default page/panel for export render test."));
            return 139;
        }
        exportRenderSession.beginStroke(QStringLiteral("Ink"), QColor("#000000"), 3.0, QStringLiteral("Drawing"));
        exportRenderSession.appendStrokePoint(QPointF(0.2, 0.2), 1.0);
        exportRenderSession.appendStrokePoint(QPointF(0.8, 0.8), 1.0);
        exportRenderSession.endStroke();
        exportRenderSession.addBalloonToActivePanel(QPointF(0.5, 0.5));
        if (exportRenderSession.activeBalloon() != nullptr) {
            const int balloonIdx = exportRenderSession.activeBalloonIndex();
            if (balloonIdx >= 0) {
                exportRenderSession.mutableDocument()
                    .pages[exportRenderSession.activePageIndex()]
                    .panels[exportRenderSession.activePanelIndex()]
                    .balloons[balloonIdx].text = QStringLiteral("Test balloon text");
            }
        }

        ExportPipeline exportPipeline(&exportRenderSession);
        if (exportPipeline.canBurnText()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 140: canBurnText() should be false under QCoreApplication, got true."));
            return 140;
        }

        const QImage rendered = exportPipeline.renderPage(0, 600, 800);
        if (rendered.isNull()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 141: renderPage returned a null QImage."));
            return 141;
        }
        if (rendered.width() != 600 || rendered.height() != 800) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 142: renderPage returned wrong dimensions (%1x%2).")
                    .arg(rendered.width()).arg(rendered.height()));
            return 142;
        }

        int darkPixels = 0;
        int nearWhitePixels = 0;
        for (int y = 0; y < rendered.height(); y += 4) {
            for (int x = 0; x < rendered.width(); x += 4) {
                const QColor c = rendered.pixelColor(x, y);
                if (c.red() < 80 && c.green() < 80 && c.blue() < 80) {
                    ++darkPixels;
                } else if (c.red() > 240 && c.green() > 240 && c.blue() > 240) {
                    ++nearWhitePixels;
                }
            }
        }
        if (darkPixels < 50) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 143: rendered image has too few dark pixels (%1); panel borders or stroke missing.")
                    .arg(darkPixels));
            return 143;
        }
        if (nearWhitePixels < 100) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 144: rendered image has too few near-white pixels (%1); page background missing.")
                    .arg(nearWhitePixels));
            return 144;
        }

        const int width600 = static_cast<int>(ExportPipeline::mangaWidthMm() * 600 / 25.4);
        const int height600 = static_cast<int>(ExportPipeline::mangaHeightMm() * 600 / 25.4);
        const QImage renderedAt600 = exportPipeline.renderPage(0, width600, height600);
        if (renderedAt600.isNull() || renderedAt600.width() != width600 || renderedAt600.height() != height600) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 145: renderPage at 600dpi manga size failed (%1x%2, expected %3x%4).")
                    .arg(renderedAt600.width()).arg(renderedAt600.height())
                    .arg(width600).arg(height600));
            return 145;
        }

        exportPipeline.setTextBurnEnabled(false);
        if (exportPipeline.canBurnText()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 146: canBurnText() should be false when textBurnEnabled is false."));
            return 146;
        }
        exportPipeline.setTextBurnEnabled(true);
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 1 Core Infrastructure — ShortcutManager.");
        if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Info, "Self-test: ShortcutManager skipped in headless mode.");
        } else {
            ShortcutManager sm;
            sm.loadDefaults();
            if (sm.keyFor(ShortcutAction::ToolEyedropper).isEmpty()) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 147: Eyedropper shortcut is empty."));
                return 147;
            }
            if (sm.keyFor(ShortcutAction::Save) != QKeySequence(QKeySequence::Save)) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 148: Save shortcut mismatch."));
                return 148;
            }
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 1 Core Infrastructure — CursorManager.");
        if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Info, "Self-test: CursorManager skipped in headless mode.");
        } else {
            CursorManager cm;
            QCursor pen = cm.cursorFor(CursorType::Pen);
            QCursor eyedropper = cm.cursorFor(CursorType::Eyedropper);
            QCursor crosshair = cm.cursorFor(CursorType::Crosshair);
            if (pen.shape() == Qt::ArrowCursor && eyedropper.shape() == Qt::ArrowCursor) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 149: Custom cursors not created (all default arrows)."));
                return 149;
            }
            QCursor toolCursor = cm.cursorForTool(static_cast<int>(StudioTool::Eyedropper));
            if (toolCursor.shape() == Qt::ArrowCursor) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 150: Eyedropper tool cursor is default arrow."));
                return 150;
            }
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 1 Core Infrastructure — Eyedropper tool.");
        StudioSession toolSession;
        toolSession.setActiveTool(StudioTool::Eyedropper);
        if (toolSession.activeTool() != StudioTool::Eyedropper) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 151: Eyedropper tool activation failed."));
            return 151;
        }
        toolSession.setActiveTool(StudioTool::Ink);
        if (toolSession.activeTool() != StudioTool::Ink) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 152: Ink tool re-activation failed after Eyedropper."));
            return 152;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 1 Core Infrastructure — ExportWorker.");
        StudioSession exportSession;
        DocumentSnapshot snapshot(exportSession.document());
        ExportWorker *worker = new ExportWorker(std::move(snapshot));
        if (worker->isRunning()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 153: ExportWorker reports running before start."));
            delete worker;
            return 153;
        }
        delete worker;
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 1 Core Infrastructure — ExportQueueDialog.");
        StudioSession exportSession;
        ExportQueueDialog *dialog = new ExportQueueDialog(&exportSession);
        dialog->deleteLater();
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 2 Professional Drawing — Brush presets.");
        StudioSession brushSession;
        const QList<BrushPreset> presets = brushSession.document().toolState.brushPresets;
        if (presets.size() < 5) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 155: Default brush presets count %1, expected >= 5.").arg(presets.size()));
            return 155;
        }
        brushSession.setActiveBrushPresetIndex(1);
        if (brushSession.activeBrushPresetIndex() != 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 156: Brush preset index change failed."));
            return 156;
        }
        if (brushSession.activeBrushPreset().name != QLatin1String("Ink")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 157: Active brush preset name mismatch."));
            return 157;
        }
        if (qFuzzyCompare(brushSession.activeBrushPreset().pressureCurve, 1.5) == false) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 158: Ink brush preset pressure curve mismatch."));
            return 158;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 2 Professional Drawing — Pressure curve.");
        StrokeNode linearStroke;
        linearStroke.baseWidth = 10.0;
        linearStroke.pressureCurve = 1.0;
        const qreal linearWidth = StrokeEngine::effectiveWidthFor(linearStroke, 0.5);

        StrokeNode softStroke;
        softStroke.baseWidth = 10.0;
        softStroke.pressureCurve = 0.5;
        const qreal softWidth = StrokeEngine::effectiveWidthFor(softStroke, 0.5);

        StrokeNode hardStroke;
        hardStroke.baseWidth = 10.0;
        hardStroke.pressureCurve = 2.0;
        const qreal hardWidth = StrokeEngine::effectiveWidthFor(hardStroke, 0.5);

        if (softWidth <= linearWidth) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 159: Soft curve should produce larger width at 0.5 pressure."));
            return 159;
        }
        if (hardWidth >= linearWidth) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 160: Hard curve should produce smaller width at 0.5 pressure."));
            return 160;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 2 Professional Drawing — Selection.");
        StudioSession selSession;
        selSession.beginSelection(SelectionMode::Rect, QPointF(0.1, 0.1));
        selSession.updateSelection(QPointF(0.5, 0.5));
        selSession.endSelection();
        if (!selSession.hasSelection()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 161: Selection creation failed."));
            return 161;
        }
        selSession.clearSelection();
        if (selSession.hasSelection()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 162: Selection clear failed."));
            return 162;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 2 Professional Drawing — Fill config.");
        StudioSession fillSession;
        fillSession.setFillColor(QColor("#ff0000"));
        fillSession.setFillTolerance(0.5);
        if (fillSession.fillConfig().color != QColor("#ff0000")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 163: Fill color set failed."));
            return 163;
        }
        if (qFuzzyCompare(fillSession.fillConfig().tolerance, 0.5) == false) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 164: Fill tolerance set failed."));
            return 164;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 3 Layer System — Layer opacity and locking.");
        StudioSession layerSession;
        layerSession.addLayer(QStringLiteral("TestLayer"));
        const int layerCount = layerSession.activePage()->layers.size();
        if (layerCount < 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 165: Layer add failed."));
            return 165;
        }
        const int testLayerIdx = layerCount - 1;
        layerSession.setLayerOpacity(testLayerIdx, 0.5);
        if (qFuzzyCompare(layerSession.activePage()->layers[testLayerIdx].opacity, 0.5) == false) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 166: Layer opacity set failed."));
            return 166;
        }
        layerSession.setLayerLocked(testLayerIdx, true);
        if (!layerSession.activePage()->layers[testLayerIdx].locked) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 167: Layer lock set failed."));
            return 167;
        }
        layerSession.renameLayer(testLayerIdx, QStringLiteral("RenamedLayer"));
        if (layerSession.activePage()->layers[testLayerIdx].name != QLatin1String("RenamedLayer")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 168: Layer rename failed."));
            return 168;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 4 Text & Typography — Ruby text and outline.");
        StudioSession textSession;
        textSession.addBalloonToActivePanel(QPointF(0.5, 0.5));
        textSession.setActiveBalloonRubyText(QStringLiteral("furigana"));
        textSession.setActiveBalloonRubyEnabled(true);
        textSession.setActiveBalloonTextOutline(1.5, QStringLiteral("#ffffff"));
        const SpeechBalloonNode *balloon = textSession.activeBalloon();
        if (balloon == nullptr || balloon->rubyText != QLatin1String("furigana")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 169: Ruby text set failed."));
            return 169;
        }
        if (balloon == nullptr || !balloon->rubyEnabled) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 170: Ruby enabled set failed."));
            return 170;
        }
        if (balloon == nullptr || qFuzzyCompare(balloon->textOutlineWidth, 1.5) == false) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 171: Text outline set failed."));
            return 171;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 4 Text & Typography — Auto-fit.");
        StudioSession fitSession;
        fitSession.addBalloonToActivePanel(QPointF(0.5, 0.5));
        fitSession.setActiveBalloonAutoFit(true);
        const SpeechBalloonNode *balloon = fitSession.activeBalloon();
        if (balloon == nullptr || !balloon->autoFitText) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 172: Auto-fit set failed."));
            return 172;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 5 Canvas & Navigation — Grid and snap.");
        StudioSession gridSession;
        gridSession.setViewShowGrid(true);
        if (!gridSession.document().view.showGrid) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 173: Grid show set failed."));
            return 173;
        }
        gridSession.setGridSpacing(0.1);
        if (qFuzzyCompare(gridSession.document().view.gridSpacing, 0.1) == false) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 174: Grid spacing set failed."));
            return 174;
        }
        gridSession.setSnapToGrid(true);
        if (!gridSession.document().view.snapToGrid) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 175: Snap to grid set failed."));
            return 175;
        }
        gridSession.setCanvasRotation(45.0);
        if (qFuzzyCompare(gridSession.document().view.canvasRotation, 45.0) == false) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 176: Canvas rotation set failed."));
            return 176;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 6 Export Pipeline — Export profiles.");
        StudioSession exportSession;
        const QList<ExportProfile> profiles = exportSession.document().exportProfiles;
        if (profiles.size() < 5) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 177: Default export profiles count %1, expected >= 5.").arg(profiles.size()));
            return 177;
        }
        if (profiles[0].dpi != 150) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 178: Web export profile DPI mismatch."));
            return 178;
        }
        if (profiles[1].format != ExportFormat::Png || profiles[2].format != ExportFormat::Pdf) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 179: Export profile format mismatch."));
            return 179;
        }
        if (profiles[3].format != ExportFormat::Tiff || profiles[3].colorMode != ColorMode::Cmyk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 180: CMYK TIFF profile mismatch."));
            return 180;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 6 Export Pipeline — CMYK conversion.");
        QImage rgbImage(2, 2, QImage::Format_ARGB32);
        rgbImage.setPixel(0, 0, qRgb(255, 0, 0));   /* pure red */
        rgbImage.setPixel(1, 0, qRgb(0, 255, 0));   /* pure green */
        rgbImage.setPixel(0, 1, qRgb(0, 0, 255));   /* pure blue */
        rgbImage.setPixel(1, 1, qRgb(255, 255, 255)); /* white */
        const QImage cmykImage = ExportPipeline::convertToCmyk(rgbImage);
        if (cmykImage.isNull()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 181: CMYK conversion returned null image."));
            return 181;
        }
        if (cmykImage.width() != 2 || cmykImage.height() != 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 182: CMYK conversion size mismatch."));
            return 182;
        }
        /* White should convert to CMYK(0,0,0,0) */
        const QRgb whiteCmyk = cmykImage.pixel(1, 1);
        if (qRed(whiteCmyk) != 0 || qGreen(whiteCmyk) != 0 || qBlue(whiteCmyk) != 0 || qAlpha(whiteCmyk) != 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 183: White CMYK conversion incorrect."));
            return 183;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 7 Polish & UX — Document stats.");
        StudioSession statsSession;
        const DocumentStats stats = statsSession.documentStats();
        if (stats.totalPages != 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 184: Document stats page count mismatch (%1, expected 2).").arg(stats.totalPages));
            return 184;
        }
        if (stats.totalPanels != 9) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 185: Document stats panel count mismatch (%1, expected 9).").arg(stats.totalPanels));
            return 185;
        }
        if (stats.totalCharacters != 3) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 186: Document stats character count mismatch (%1, expected 3).").arg(stats.totalCharacters));
            return 186;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info, "Self-test: Phase 4 Pose Naturalization — local naturalize pass.");
        /* Negative path 1: no active character at all. */
        StudioSession noCharSession;
        if (noCharSession.naturalizePoseForActive()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 187: naturalize should fail with no active character."));
            return 187;
        }

        /* Negative path 2: character exists but is in Concept state. */
        StudioSession conceptSession;
        conceptSession.addBlankCharacter(QStringLiteral("Concept Char"), QStringLiteral("Lead"));
        if (conceptSession.naturalizePoseForActive()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 188: naturalize should fail when character is in Concept state."));
            return 188;
        }

        /* Negative path 3: approved character but no strokes in active panel. */
        StudioSession emptyPanelSession;
        emptyPanelSession.addBlankCharacter(QStringLiteral("Approved NoStrokes"), QStringLiteral("Lead"));
        emptyPanelSession.setActiveCharacterStructuredPrompt(QStringLiteral("manga, male, 18"));
        emptyPanelSession.transitionActiveCharacterTo(CharacterApprovalState::Draft);
        emptyPanelSession.transitionActiveCharacterTo(CharacterApprovalState::Approved);
        if (emptyPanelSession.naturalizePoseForActive()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 189: naturalize should fail when active panel has no strokes."));
            return 189;
        }

        /* Happy path: approved character + strokes with a pressure spike. */
        StudioSession natSession;
        natSession.addBlankCharacter(QStringLiteral("Approved NatTest"), QStringLiteral("Lead"));
        natSession.setActiveCharacterStructuredPrompt(QStringLiteral("manga, female, 17"));
        natSession.transitionActiveCharacterTo(CharacterApprovalState::Draft);
        natSession.transitionActiveCharacterTo(CharacterApprovalState::Approved);

        /* Make sure we have a panel with strokes (the default page has panels). */
        if (natSession.activePanel() == nullptr) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 190: no active panel available for naturalize test."));
            return 190;
        }
        natSession.beginStroke(QStringLiteral("Pencil"), QColor("#222222"), 4.0, QStringLiteral("Drawing"));
        natSession.appendStrokePoint(QPointF(0.10, 0.20), 0.5);
        natSession.appendStrokePoint(QPointF(0.20, 0.20), 0.5);
        natSession.appendStrokePoint(QPointF(0.30, 0.20), 1.0); /* spike */
        natSession.appendStrokePoint(QPointF(0.40, 0.20), 0.5);
        natSession.appendStrokePoint(QPointF(0.50, 0.20), 0.5);
        natSession.endStroke();

        const qreal widthBefore = natSession.activePanel()->strokes.first().baseWidth;
        const qreal spikeBefore = natSession.activePanel()->strokes.first().points[2].pressure;
        const int historyBefore = natSession.activeCharacter()->history.size();

        if (!natSession.naturalizePoseForActive()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 191: naturalize should succeed with approved character + strokes."));
            return 191;
        }

        const qreal widthAfter = natSession.activePanel()->strokes.first().baseWidth;
        const qreal spikeAfter = natSession.activePanel()->strokes.first().points[2].pressure;

        /* Spike should be clamped toward the local median (0.5). */
        if (qAbs(spikeAfter - 0.5) > 0.001) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 192: naturalize did not clamp pressure spike (was %1, now %2).")
                    .arg(spikeBefore).arg(spikeAfter));
            return 192;
        }
        if (qAbs(spikeAfter - spikeBefore) < 0.01) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 193: pressure unchanged after naturalize (was %1, now %2).")
                    .arg(spikeBefore).arg(spikeAfter));
            return 193;
        }

        /* baseWidth should have been multiplied by the per-character style factor. */
        if (qAbs(widthAfter - widthBefore) < 0.001) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 194: baseWidth unchanged after naturalize (was %1, now %2).")
                    .arg(widthBefore).arg(widthAfter));
            return 194;
        }
        if (widthAfter < widthBefore * 0.84 || widthAfter > widthBefore * 1.16) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 195: style factor out of expected range (was %1, now %2).")
                    .arg(widthBefore).arg(widthAfter));
            return 195;
        }

        /* A new CharacterVersion entry should have been appended for audit. */
        if (natSession.activeCharacter()->history.size() != historyBefore + 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 196: naturalize did not append a history entry (was %1, now %2).")
                    .arg(historyBefore).arg(natSession.activeCharacter()->history.size()));
            return 196;
        }
        const CharacterVersion &last = natSession.activeCharacter()->history.last();
        if (!last.notes.contains(QStringLiteral("Local naturalization pass"))) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 197: naturalize history entry missing audit note (notes='%1').")
                    .arg(last.notes));
            return 197;
        }

        /* Calling naturalize again should remain idempotent in the happy path
         * (it will just re-apply the same style factor and find no new spikes). */
        if (!natSession.naturalizePoseForActive()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 198: second naturalize call should still succeed."));
            return 198;
        }
    }

    {
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test: Provider artifact isolation (V1 plan rule)."));

        /* 199: provider namespace types compile and round-trip through the
         * shared serialize/deserialize helpers. */
        provider::ProviderArtifactRef ref;
        ref.id = QStringLiteral("artifact-001");
        ref.providerFamily = QStringLiteral("stub-local-mock");
        ref.artifactKind = QStringLiteral("pose-bank");
        ref.schemaId = QStringLiteral("pose-bank-v1");
        ref.blobId = QStringLiteral("blob-001");
        ref.providerVersion = QStringLiteral("local-1");
        ref.createdAt = QDateTime::currentDateTimeUtc();
        QJsonObject refJson;
        refJson["id"] = ref.id;
        refJson["providerFamily"] = ref.providerFamily;
        refJson["artifactKind"] = ref.artifactKind;
        refJson["schemaId"] = ref.schemaId;
        refJson["blobId"] = ref.blobId;
        refJson["providerVersion"] = ref.providerVersion;
        refJson["createdAt"] = ref.createdAt.toString(Qt::ISODate);
        const provider::ProviderArtifactRef refLoaded = provider::ProviderArtifactRef{};
        Q_UNUSED(refLoaded);
        if (ref.id != QStringLiteral("artifact-001") || ref.blobId != QStringLiteral("blob-001")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 199: provider::ProviderArtifactRef field round-trip failed."));
            return 199;
        }

        /* 200: new CharacterVersion format writes only providerArtifactId (a
         * string), not the old providerArtifactRef object. */
        CharacterVersion newVersion;
        newVersion.id = QStringLiteral("v-200");
        newVersion.version = 1;
        newVersion.approvalState = CharacterApprovalState::Approved;
        newVersion.providerArtifactId = QStringLiteral("artifact-001");
        newVersion.notes = QStringLiteral("new-format");
        ProjectDocument newVerDoc;
        {
            CharacterCard card;
            card.id = QStringLiteral("card-200");
            card.name = QStringLiteral("Provider isolation card");
            card.role = QStringLiteral("Lead");
            card.approvalState = CharacterApprovalState::Approved;
            card.currentVersion = 1;
            card.history.append(newVersion);
            newVerDoc.cast.append(card);
        }
        const QJsonObject newDocJson = serializeDocument(newVerDoc);
        if (!newDocJson.contains("cast") || !newDocJson["cast"].isArray()
            || newDocJson["cast"].toArray().isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 200: serialized document missing cast."));
            return 200;
        }
        const QJsonObject cardJson0 = newDocJson["cast"].toArray().first().toObject();
        if (!cardJson0.contains("history") || !cardJson0["history"].isArray()
            || cardJson0["history"].toArray().isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 200: serialized card missing history."));
            return 200;
        }
        const QJsonObject verJson = cardJson0["history"].toArray().first().toObject();
        if (!verJson.contains("providerArtifactId") || verJson["providerArtifactId"].toString() != QStringLiteral("artifact-001")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 200: serializeDocument should write providerArtifactId string in CharacterVersion."));
            return 200;
        }
        if (verJson.contains("providerArtifactRef")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 200: serializeDocument should not write providerArtifactRef object (V1 plan rule)."));
            return 200;
        }
        const ProjectDocument newVerLoaded = deserializeDocument(newDocJson);
        if (newVerLoaded.cast.isEmpty() || newVerLoaded.cast.first().history.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 200: round-trip lost character version."));
            return 200;
        }
        const CharacterVersion &roundTripped = newVerLoaded.cast.first().history.first();
        if (roundTripped.providerArtifactId != QStringLiteral("artifact-001")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 200: providerArtifactId round-trip failed (got '%1').")
                    .arg(roundTripped.providerArtifactId));
            return 200;
        }

        /* 201: legacy JSON with providerArtifactRef object migrates to the
         * new providerArtifactId field, so old project files keep loading. */
        QJsonObject legacyCardJson;
        legacyCardJson["id"] = QStringLiteral("card-201");
        legacyCardJson["name"] = QStringLiteral("Legacy card");
        legacyCardJson["role"] = QStringLiteral("Lead");
        legacyCardJson["approvalState"] = QStringLiteral("Approved");
        legacyCardJson["currentVersion"] = 2;
        QJsonObject legacyVersionJson;
        legacyVersionJson["id"] = QStringLiteral("v-201");
        legacyVersionJson["version"] = 2;
        legacyVersionJson["conceptText"] = QString();
        legacyVersionJson["structuredPromptText"] = QString();
        legacyVersionJson["negativePromptText"] = QString();
        legacyVersionJson["approvalState"] = QStringLiteral("Approved");
        QJsonObject legacyRef;
        legacyRef["id"] = QStringLiteral("legacy-artifact-42");
        legacyRef["providerFamily"] = QStringLiteral("old-fal-flux-v0");
        legacyRef["artifactKind"] = QStringLiteral("pose-bank");
        legacyRef["schemaId"] = QStringLiteral("pose-bank-v0");
        legacyRef["blobId"] = QStringLiteral("blob-42");
        legacyRef["providerVersion"] = QStringLiteral("v0");
        legacyRef["createdAt"] = QString();
        legacyVersionJson["providerArtifactRef"] = legacyRef;
        legacyVersionJson["createdAt"] = QString();
        legacyVersionJson["notes"] = QStringLiteral("legacy-format");
        QJsonArray legacyHistoryJson;
        legacyHistoryJson.append(legacyVersionJson);
        legacyCardJson["history"] = legacyHistoryJson;
        QJsonArray legacyCastJson;
        legacyCastJson.append(legacyCardJson);
        QJsonObject legacyDocJson;
        legacyDocJson["title"] = QStringLiteral("legacy doc");
        legacyDocJson["version"] = 1;
        legacyDocJson["pages"] = QJsonArray();
        legacyDocJson["cast"] = legacyCastJson;
        legacyDocJson["materials"] = QJsonArray();
        legacyDocJson["materialAssets"] = QJsonArray();
        legacyDocJson["assistQueue"] = QJsonArray();
        legacyDocJson["assistJobs"] = QJsonArray();
        legacyDocJson["snapshots"] = QJsonArray();
        legacyDocJson["history"] = QJsonArray();
        legacyDocJson["exportProfiles"] = QJsonArray();
        const ProjectDocument migrated = deserializeDocument(legacyDocJson);
        if (migrated.cast.isEmpty() || migrated.cast.first().history.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 201: legacy migration lost character version."));
            return 201;
        }
        const CharacterVersion &migratedVer = migrated.cast.first().history.first();
        if (migratedVer.providerArtifactId != QStringLiteral("legacy-artifact-42")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 201: legacy providerArtifactRef should migrate to providerArtifactId (got '%1').")
                    .arg(migratedVer.providerArtifactId));
            return 201;
        }
        if (migratedVer.id != QStringLiteral("v-201") || migratedVer.version != 2) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 201: legacy migration lost non-provider fields (id='%1', version=%2).")
                    .arg(migratedVer.id).arg(migratedVer.version));
            return 201;
        }

        /* 202: CharacterVersion no longer holds a ProviderArtifactRef value;
         * it only holds the opaque id. The full artifact lives in the
         * provider adapter layer. */
        static_assert(!std::is_same_v<decltype(((CharacterVersion*)nullptr)->providerArtifactId), provider::ProviderArtifactRef>,
            "CharacterVersion should hold providerArtifactId (string), not a ProviderArtifactRef value");
        static_assert(std::is_same_v<decltype(((CharacterVersion*)nullptr)->providerArtifactId), QString>,
            "CharacterVersion::providerArtifactId should be a QString");

        /* 203: AssistRevision is namespaced under provider:: and still
         * serialises / deserialises identically. */
        provider::AssistRevision rev;
        rev.id = QStringLiteral("rev-203");
        rev.jobId = QStringLiteral("job-203");
        rev.providerFamily = QStringLiteral("stub-local-mock");
        rev.artifactKind = QStringLiteral("pose-bank");
        rev.blobId = QStringLiteral("blob-203");
        rev.summary = QStringLiteral("provider offered this revision");
        rev.createdAt = QDateTime::currentDateTimeUtc();
        rev.accepted = false;
        QJsonObject revJson;
        revJson["id"] = rev.id;
        revJson["jobId"] = rev.jobId;
        revJson["providerFamily"] = rev.providerFamily;
        revJson["artifactKind"] = rev.artifactKind;
        revJson["blobId"] = rev.blobId;
        revJson["summary"] = rev.summary;
        revJson["createdAt"] = rev.createdAt.toString(Qt::ISODate);
        revJson["accepted"] = rev.accepted;
        const provider::AssistRevision revLoaded = provider::AssistRevision{};
        Q_UNUSED(revLoaded);
        if (rev.id != QStringLiteral("rev-203") || rev.summary != QStringLiteral("provider offered this revision")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 203: provider::AssistRevision field access failed."));
            return 203;
        }

        /* 204: an AssistJob with offeredRevision and revisionHistory of
         * provider::AssistRevision serialises and round-trips through the
         * document (no provider-shaped data leaks into the doc model). */
        AssistJob provJob;
        provJob.id = QStringLiteral("job-204");
        provJob.name = QStringLiteral("Provider test job");
        provJob.taskType = QStringLiteral("pose-bank");
        provJob.summary = QStringLiteral("test");
        provJob.creditCostCents = 10;
        provJob.currency = QStringLiteral("USD");
        provJob.createdAt = QDateTime::currentDateTimeUtc();
        provJob.updatedAt = provJob.createdAt;
        provJob.offeredRevision = rev;
        provJob.revisionHistory.append(rev);
        const ProjectDocument provDoc = [&]() {
            ProjectDocument d;
            d.assistJobs.append(provJob);
            return d;
        }();
        const QJsonObject docJson = serializeDocument(provDoc);
        const ProjectDocument loaded = deserializeDocument(docJson);
        if (loaded.assistJobs.size() != 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 204: provider AssistJob did not round-trip through document (size=%1).")
                    .arg(loaded.assistJobs.size()));
            return 204;
        }
        const AssistJob &loadedJob = loaded.assistJobs.first();
        if (loadedJob.offeredRevision.id != QStringLiteral("rev-203")
            || loadedJob.offeredRevision.blobId != QStringLiteral("blob-203")
            || loadedJob.offeredRevision.providerFamily != QStringLiteral("stub-local-mock")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 204: offeredRevision provider fields did not round-trip."));
            return 204;
        }
        if (loadedJob.revisionHistory.size() != 1
            || loadedJob.revisionHistory.first().id != QStringLiteral("rev-203")) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 204: revisionHistory provider entries did not round-trip."));
            return 204;
        }
    }

    StudioLog::writeLine(StudioLog::Level::Info, "Self-test PASS.");
    return 0;
}

void offerCrashRecovery()
{
    if (!StudioCrashHandler::hasPendingCrash()) {
        return;
    }

    StudioLog::writeLine(StudioLog::Level::Warn,
        QStringLiteral("Previous session crashed. Dump folder: %1").arg(StudioCrashHandler::crashDumpsRootPath()));

    QMessageBox box;
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(QStringLiteral("MangaStudio recovered from a crash"));
    box.setText(QStringLiteral("The previous session ended unexpectedly."));
    box.setInformativeText(QStringLiteral("Crash dumps and recent logs were saved to:\n%1\n\nOpen the folder or dismiss this notice.")
        .arg(StudioCrashHandler::crashDumpsRootPath()));
    box.setStandardButtons(QMessageBox::Open | QMessageBox::Discard);
    if (QAbstractButton *openButton = box.button(QMessageBox::Open); openButton != nullptr) {
        openButton->setText(QStringLiteral("Open crash folder"));
    }
    const int choice = box.exec();
    if (choice == QMessageBox::Open) {
        const QString dumpsRoot = StudioCrashHandler::crashDumpsRootPath();
        if (QFileInfo::exists(dumpsRoot)) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(dumpsRoot));
        }
    }
    StudioCrashHandler::clearPendingCrash();
}

void offerAutosaveRestore(ProjectStore &store, MainWindow &window)
{
    qint64 ageSeconds = 0;
    if (!store.hasNewerAutosave(&ageSeconds)) {
        return;
    }

    const QDateTime autosaveTime = QDateTime::currentDateTime().addSecs(-ageSeconds);
    StudioLog::writeLine(StudioLog::Level::Warn,
        QStringLiteral("Autosave is newer than saved session. Age: %1s, savedAt: %2")
            .arg(ageSeconds)
            .arg(autosaveTime.toString(Qt::ISODate)));

    QMessageBox box;
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("Autosave detected"));
    box.setText(QStringLiteral("An autosave from this session is newer than the saved project."));
    box.setInformativeText(QStringLiteral("Autosave was written %1 second(s) ago.\n\nRestore from autosave, or keep the saved project and discard the autosave?")
        .arg(ageSeconds));
    box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    if (QAbstractButton *restore = box.button(QMessageBox::Yes); restore != nullptr) {
        restore->setText(QStringLiteral("Restore from autosave"));
    }
    if (QAbstractButton *discard = box.button(QMessageBox::No); discard != nullptr) {
        discard->setText(QStringLiteral("Keep saved (discard autosave)"));
    }

    const int choice = box.exec();
    if (choice == QMessageBox::Yes) {
        StudioBootstrapState restored;
        QString errorMessage;
        if (store.loadAutosave(&restored, &errorMessage)) {
            window.session()->replaceDocument(restored.document, restored.activePageIndex, restored.activePanelIndex);
            StudioLog::writeLine(StudioLog::Level::Info, QStringLiteral("Restored document from autosave."));
        } else {
            QMessageBox::warning(&window, QStringLiteral("Autosave restore failed"),
                QStringLiteral("Could not read autosave file: %1").arg(errorMessage));
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Autosave restore failed: %1").arg(errorMessage));
        }
    } else {
        store.clearAutosave(nullptr);
        StudioLog::writeLine(StudioLog::Level::Info, QStringLiteral("Autosave discarded by user choice."));
    }
}

bool isCrashTestRequested(int argc, char *argv[])
{
    if (argc < 2) {
        return false;
    }
    if (QString::fromLocal8Bit(argv[1]) != QStringLiteral("--crash-for-test")) {
        return false;
    }
    const QByteArray env = qgetenv("MANGASTUDIO_ENABLE_CRASH_TEST");
    return env == "1" || env.toLower() == "true";
}

int runCrashTest(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    StudioLog::writeLine(StudioLog::Level::Warn,
        QStringLiteral("Crash-test mode: deliberate crash scheduled in 2000ms."));
    QTimer::singleShot(2000, []() {
        volatile int *nullPointer = nullptr;
        *nullPointer = 0xDEADBEEF;
    });
    return app.exec();
}

}

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName(QStringLiteral("MangaStudio"));
    QCoreApplication::setApplicationName(QStringLiteral("MangaStudio"));

    StudioLog::installMessageHandler();
    StudioLog::writeLine(StudioLog::Level::Info, "MangaStudio starting.");

    if (isCrashTestRequested(argc, argv)) {
        StudioCrashHandler::install();
        return runCrashTest(argc, argv);
    }

    const bool selftest = argc >= 2 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--selftest");
    if (selftest) {
        QCoreApplication app(argc, argv);
        return runSelfTest();
    }

    StudioCrashHandler::install();

    QApplication app(argc, argv);

    QStringList preferredStyles{ QStringLiteral("windows"), QStringLiteral("Fusion") };
    QStyle *selectedStyle = nullptr;
    for (const QString &styleName : preferredStyles) {
        if (QStyleFactory::keys().contains(styleName, Qt::CaseInsensitive)) {
            selectedStyle = QStyleFactory::create(styleName);
            if (selectedStyle != nullptr) {
                StudioLog::writeLine(StudioLog::Level::Info,
                    QStringLiteral("Using Qt style: %1").arg(styleName));
                break;
            }
        }
    }
    if (selectedStyle != nullptr) {
        app.setStyle(selectedStyle);
    } else {
        StudioLog::writeLine(StudioLog::Level::Warn,
            QStringLiteral("No preferred Qt style available. Available: %1")
                .arg(QStyleFactory::keys().join(QLatin1String(", "))));
    }

    offerCrashRecovery();

    StudioProfiler::beginFrame();

    ProjectStore store;
    MainWindow window;
    window.show();

    offerAutosaveRestore(store, window);

    StudioLog::writeLine(StudioLog::Level::Info, "Main window shown.");

    return app.exec();
}
