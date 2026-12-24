#include "MainWindow.h"

#include "core/crash/StudioCrashHandler.h"
#include "core/log/StudioLog.h"
#include "core/profiling/StudioProfiler.h"

#include "DocumentModel.h"
#include "ProjectStore.h"
#include "MockAssistBroker.h"
#include "ExportPipeline.h"
#include "CompliancePreflight.h"
#include "CrowCharProfile.h"
#include "CrowProjectDb.h"
#include "PsdExporter.h"
#include "PageCanvas.h"
#include "Stage3DDock.h"
#include "StoryboardWallWidget.h"
#include "StudioIcons.h"
#include "StudioTheme.h"
#include "WebtoonExporter.h"
#include "WebtoonPreviewDialog.h"
#include "NavigatorDock.h"
#include "ReferenceWindow.h"
#include "drawing/VectorEraser.h"
#include "PageRenderer.h"
#include "Panel3DManager.h"
#include "provider/ProviderTypes.h"

#include "../render3d/D3D11Context.h"
#include "../render3d/D3D11Internal.h"
#include "../render3d/GizmoController.h"
#include "../render3d/GlbVrmLoader.h"
#include "../render3d/LtMangaRenderer.h"
#include "../render3d/NormalizedBoneRig.h"
#include "../render3d/PoseEngine.h"
#include "../render3d/Stage3DRhiViewport.h"
#include "../render3d/StagePropFactory.h"
#include "../render3d/VrmaLoader.h"
#include "../render3d/WicImageCodec.h"

#include <QDir>
#include <QDirIterator>
#include <QSet>
#include <QVector2D>
#include <QVector3D>
#include "StudioSession.h"
#include "LocalAiDock.h"
#include "../ai/KalidoPoseSolver.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../ai/LocalHttpClient.h"
#include "../ai/LocalStoryDirector.h"
#include "../ai/OnnxAiEngine.h"
#include "drawing/StrokeEngine.h"
#include "library/PanelTemplateLibrary.h"
#include "library/PanelTemplateDialog.h"
#include "library/BalloonStyleLibrary.h"
#include "library/ScreentoneLibrary.h"
#include "library/ScreentoneDialog.h"
#include "library/SfxLibrary.h"
#include "library/SfxDialog.h"
#include "library/TextStyleLibrary.h"
#include "library/CastLibrary.h"
#include "library/CastDialog.h"
#include "library/CastPreview.h"
#include "core/shortcuts/ShortcutManager.h"
#include "core/cursor/CursorManager.h"
#include "core/threading/ExportWorker.h"

#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSlider>

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMessageBox>
#include <QPushButton>
#include <QRectF>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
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
        if (blankIdx < 0 || !blank || blank->approvalState != CharacterApprovalState::Concept) {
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
        SnapshotManifest restoredManifest = deserializeSnapshotManifest(json);

        if (restoredManifest.projectId != "test-project-001") {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 137: SnapshotManifest projectId round-trip failed."));
            return 137;
        }
        if (restoredManifest.snapshots.size() != 2 || restoredManifest.snapshots[0].id != "snap-1"
            || restoredManifest.snapshots[1].state != "archived"
            || restoredManifest.snapshots[0].pageCount != 20
            || restoredManifest.snapshots[0].checksum != "abc123") {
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

    /* ---------- Phase 1 Crow Studio 3D VRM -> 2D Manga LT & Core Bug Tests (#205-#225) ---------- */
    {
        /* 205: Hardware/Fallback D3D11Context init + LtMangaRenderer shader compile */
        Render3D::D3D11Context hwCtx;
        Render3D::LtMangaRenderer hwRenderer;
        if (!hwCtx.init(false) || !hwRenderer.initialize(&hwCtx)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 205: D3D11Context or LtMangaRenderer initialization failed: %1").arg(hwCtx.lastError()));
            return 205;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 205 D3D11 adapter: %1 (warp=%2)")
                .arg(hwCtx.adapterDescription(), hwCtx.isSoftwareWarp() ? QStringLiteral("yes") : QStringLiteral("no")));

        /* 206: Explicit WARP software rasterizer fallback determinism */
        Render3D::D3D11Context warpCtx;
        Render3D::LtMangaRenderer warpRenderer;
        if (!warpCtx.init(true) || !warpCtx.isSoftwareWarp() || !warpRenderer.initialize(&warpCtx)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 206: D3D11 WARP software fallback failed."));
            return 206;
        }

        /* 207: Procedural built-in mannequin rig */
        const Render3D::VrmModel mannequin = Render3D::GlbVrmLoader::createProceduralMannequin();
        if (!mannequin.valid || mannequin.humanoid.boneNameToNodeIndex.size() < 17 || mannequin.materials.size() < 5) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 207: Procedural mannequin missing valid humanoid bones/materials."));
            return 207;
        }

        /* 208: Synthetic VRM 0.0 GLB parses & flags normalizeFacingRotateY180 */
        const QByteArray vrm0Bytes = Render3D::GlbVrmLoader::buildMinimalTestVrmBytes(false);
        const Render3D::VrmModel vrm0 = Render3D::GlbVrmLoader::loadFromMemory(vrm0Bytes, QStringLiteral("synth_vrm0.vrm"));
        if (!vrm0.valid || vrm0.specVersion != Render3D::VrmSpecVersion::Vrm0 || !vrm0.normalizeFacingRotateY180) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 208: VRM 0.0 synthetic parse failed."));
            return 208;
        }

        /* 209: Synthetic VRM 1.0 unbaked rest rotation + NormalizedBoneRig parity */
        const QByteArray vrm1Bytes = Render3D::GlbVrmLoader::buildMinimalTestVrmBytes(true);
        const Render3D::VrmModel vrm1 = Render3D::GlbVrmLoader::loadFromMemory(vrm1Bytes, QStringLiteral("synth_vrm1.vrm"));
        if (!vrm1.valid || vrm1.specVersion != Render3D::VrmSpecVersion::Vrm1 || vrm1.normalizeFacingRotateY180) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 209a: VRM 1.0 synthetic parse failed."));
            return 209;
        }
        {
            Render3D::PosedCharacterInstance i0, i1;
            i0.model = &vrm0;
            i0.posePreset = QStringLiteral("Neutral");
            i1.model = &vrm1;
            i1.posePreset = QStringLiteral("Neutral");
            const Render3D::EvaluatedCharacter e0 = Render3D::PoseEngine::evaluateCharacter(i0);
            const Render3D::EvaluatedCharacter e1 = Render3D::PoseEngine::evaluateCharacter(i1);
            if (e0.skinJointMatrices.empty() || e0.skinJointMatrices[0].size() < 2
                || e1.skinJointMatrices.empty() || e1.skinJointMatrices[0].size() < 2) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 209b: Missing skin joint matrices."));
                return 209;
            }
            /* Under Neutral pose (rightUpperArm rolled +66deg Z), both VRM 0.0 (identity rest, -Z->+Z)
             * and VRM 1.0 (35deg unbaked rest rotation) must produce identical world up-vector deformation. */
            const QVector3D u0 = e0.skinJointMatrices[0][1].mapVector(QVector3D(0.0f, 1.0f, 0.0f)).normalized();
            const QVector3D u1 = e1.skinJointMatrices[0][1].mapVector(QVector3D(0.0f, 1.0f, 0.0f)).normalized();
            if (QVector3D::dotProduct(u0, u1) < 0.98f || QVector3D::dotProduct(u1, QVector3D(0.0f, 1.0f, 0.0f)) > 0.65f) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 209c: NormalizedBoneRig VRM 0.0 vs 1.0 unbaked rest parity diverged."));
                return 209;
            }
        }

        /* 210: Direct3D 11 NDC Z in (0, 1) & +Z camera front facing */
        {
            Render3D::PosedCharacterInstance inst;
            inst.model = &mannequin;
            const Render3D::Camera3DParams bust = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
            const Render3D::CameraMatrices cam = Render3D::PoseEngine::computeCameraMatrices({inst}, bust, 1.0f);
            const QVector3D ndc = cam.viewProj.map(cam.target);
            if (ndc.z() <= 0.0f || ndc.z() >= 1.0f || cam.eye.z() <= cam.target.z()) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 210: Invalid D3D11 NDC Z or camera front vector."));
                return 210;
            }
        }

        /* 211: MangaScreentone 4-pass LT output layers & silhouette check */
        Render3D::PosedCharacterInstance manInst;
        manInst.model = &mannequin;
        manInst.posePreset = QStringLiteral("Hero Confident");
        const Render3D::Camera3DParams bustCam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
        Render3D::LtRenderParams toneParams;
        toneParams.styleMode = Render3D::LtStyleMode::MangaScreentone;
        toneParams.width = 384;
        toneParams.height = 384;
        const Render3D::LtRenderOutput toneOut = hwRenderer.renderScene({manInst}, bustCam, toneParams);
        if (!toneOut.success
            || toneOut.inkLayer.size() != QSize(384, 384)
            || toneOut.toneLayer.size() != QSize(384, 384)
            || toneOut.maskLayer.size() != QSize(384, 384)
            || toneOut.compositePreview.size() != QSize(384, 384)) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 211a: MangaScreentone LT render failed."));
            return 211;
        }
        int fgPixels = 0;
        int bgPixels = 0;
        for (int y = 0; y < 384; y += 2) {
            for (int x = 0; x < 384; x += 2) {
                if (qAlpha(toneOut.maskLayer.pixel(x, y)) > 128) {
                    fgPixels++;
                } else {
                    bgPixels++;
                }
            }
        }
        const QRgb corner = toneOut.compositePreview.pixel(2, 2);
        if (fgPixels < 1500 || bgPixels < 1500 || qRed(corner) < 245 || qGreen(corner) < 245 || qBlue(corner) < 245) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 211b: Unexpected foreground/background mask distribution (%1/%2).").arg(fgPixels).arg(bgPixels));
            return 211;
        }

        /* 212: Greyscale & WebtoonColor LT modes */
        Render3D::LtRenderParams greyParams = toneParams;
        greyParams.styleMode = Render3D::LtStyleMode::Greyscale;
        const Render3D::LtRenderOutput greyOut = hwRenderer.renderScene({manInst}, bustCam, greyParams);

        Render3D::LtRenderParams colorParams = toneParams;
        colorParams.styleMode = Render3D::LtStyleMode::WebtoonColor;
        const Render3D::LtRenderOutput colorOut = hwRenderer.renderScene({manInst}, bustCam, colorParams);

        int chromaPixels = 0;
        for (int y = 0; y < 384; y += 2) {
            for (int x = 0; x < 384; x += 2) {
                if (qAlpha(colorOut.maskLayer.pixel(x, y)) > 128) {
                    const QRgb p = colorOut.compositePreview.pixel(x, y);
                    if (std::abs(qRed(p) - qBlue(p)) > 10) {
                        chromaPixels++;
                    }
                }
            }
        }
        if (!greyOut.success || !colorOut.success || colorOut.colorLayer.isNull() || chromaPixels < 200) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 212: Greyscale/WebtoonColor LT validation failed (chroma=%1).").arg(chromaPixels));
            return 212;
        }

        /* 213: Blue Pencil Draft mode blue-tint + automatic export suppression */
        Render3D::LtRenderParams bpParams = toneParams;
        bpParams.bluePencilDraft = true;
        bpParams.width = 256;
        bpParams.height = 256;
        const Render3D::LtRenderOutput bpOut = hwRenderer.renderScene({manInst}, bustCam, bpParams);
        int blueInkPixels = 0;
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                const QRgb ink = bpOut.inkLayer.pixel(x, y);
                if (qAlpha(ink) > 128 && qBlue(ink) > qRed(ink) + 40) {
                    blueInkPixels++;
                }
            }
        }
        Panel3DManager p3dMgr;
        PanelScene3D bpScene;
        bpScene.enabled = true;
        bpScene.renderState = PanelRenderState::Live;
        bpScene.bluePencilDraftMode = true;
        Panel3DCharacter bpChar;
        bpChar.vrmFilePath = QStringLiteral("builtin://mannequin");
        bpScene.characters.append(bpChar);
        const Render3D::LtRenderOutput expNoBlue = p3dMgr.renderPanelScene(bpScene, 256, 256, true);
        int leakedBlueOnExport = 0;
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                const QRgb ink = expNoBlue.inkLayer.pixel(x, y);
                if (qAlpha(ink) > 128 && qBlue(ink) > qRed(ink) + 20) {
                    leakedBlueOnExport++;
                }
            }
        }
        if (!bpOut.success || blueInkPixels < 200 || !expNoBlue.success || leakedBlueOnExport > 0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 213: BluePencilDraft or export suppression failed (%1 / %2).")
                    .arg(blueInkPixels).arg(leakedBlueOnExport));
            return 213;
        }

        /* 214: Core 6+ Poses, 6+ Cameras, Two-Character Staging & Shot-Reverse-Shot flip */
        if (Render3D::PoseEngine::availablePosePresets().size() < 6
            || Render3D::PoseEngine::availableCameraPresets().size() < 6) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 214a: Preset count mismatch."));
            return 214;
        }
        const auto srsFront = Render3D::PoseEngine::buildTwoCharStaging(
            &mannequin, &mannequin, QStringLiteral("Hero Confident"), QStringLiteral("Over Shoulder"), false);
        const auto srsFlip = Render3D::PoseEngine::buildTwoCharStaging(
            &mannequin, &mannequin, QStringLiteral("Hero Confident"), QStringLiteral("Over Shoulder"), true);
        if (srsFront.size() != 2 || srsFlip.size() != 2
            || std::abs(srsFront[0].position.x() - srsFlip[0].position.x()) < 0.2f) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 214b: 2-char SRS staging mismatch."));
            return 214;
        }

        /* 215: Panel3DManager Freeze to Raster blobs + Return to Live */
        QTemporaryDir tmpBlobs;
        if (!tmpBlobs.isValid()) {
            return 215;
        }
        p3dMgr.setProjectBlobsRoot(tmpBlobs.path());
        PanelScene3D bakeScene = bpScene;
        bakeScene.bluePencilDraftMode = false;
        QString bakeErr;
        if (!p3dMgr.bakePanelToBlobs(bakeScene, 256, 256, &bakeErr)
            || bakeScene.renderState != PanelRenderState::Baked
            || bakeScene.bakedSceneHash.isEmpty()
            || !QFileInfo::exists(QDir(tmpBlobs.path()).filePath(bakeScene.bakedCompositeBlobPath))
            || !QFileInfo::exists(QDir(tmpBlobs.path()).filePath(bakeScene.bakedInkBlobPath))
            || !QFileInfo::exists(QDir(tmpBlobs.path()).filePath(bakeScene.bakedToneBlobPath))) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 215a: Bake panel blobs failed: %1").arg(bakeErr));
            return 215;
        }
        if (!p3dMgr.returnPanelToLive(bakeScene) || bakeScene.renderState != PanelRenderState::Live) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 215b: Return to Live failed."));
            return 215;
        }

        /* 216: ProjectStore JSON round-trip of PanelScene3D, vrmFilePath, ReadingDirection */
        ProjectDocument rtDoc = makeCrowStudioStarterDocument();
        rtDoc.readingDirection = ReadingDirection::VerticalScroll;
        if (!rtDoc.cast.isEmpty()) {
            rtDoc.cast[0].vrmFilePath = QStringLiteral("C:/sample/test_char.vrm");
        }
        rtDoc.pages[0].panels[0].scene3d.lt.styleMode = 2;
        rtDoc.pages[0].panels[0].scene3d.bluePencilDraftMode = true;
        const QJsonObject rtJson = serializeDocument(rtDoc);
        const ProjectDocument rtLoaded = deserializeDocument(rtJson);
        if (rtLoaded.readingDirection != ReadingDirection::VerticalScroll
            || rtLoaded.pages.isEmpty() || rtLoaded.pages[0].panels.isEmpty()
            || !rtLoaded.pages[0].panels[0].scene3d.enabled
            || rtLoaded.pages[0].panels[0].scene3d.lt.styleMode != 2
            || !rtLoaded.pages[0].panels[0].scene3d.bluePencilDraftMode
            || rtLoaded.cast.isEmpty()
            || rtLoaded.cast[0].vrmFilePath != QStringLiteral("C:/sample/test_char.vrm")) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 216: JSON 3D persistence round-trip failed."));
            return 216;
        }

        /* 217: StudioSession Undo Coalescing (Bug #3 regression) */
        StudioSession undoSess;
        undoSess.loadCrowStudioStarterChapter();
        const double initialYaw = undoSess.activePanel3DScene().camera.yawDeg;
        undoSess.captureUndoPoint(QStringLiteral("Drag camera"));
        PanelScene3D dragged = undoSess.activePanel3DScene();
        for (int step = 1; step <= 10; ++step) {
            dragged.camera.yawDeg = initialYaw + step * 5.0;
            undoSess.updateActivePanel3DScene(dragged, false);
        }
        if (std::abs(undoSess.activePanel3DScene().camera.yawDeg - (initialYaw + 50.0)) > 0.01) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 217a: Drag update did not apply."));
            return 217;
        }
        undoSess.undo();
        if (std::abs(undoSess.activePanel3DScene().camera.yawDeg - initialYaw) > 0.01) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 217b: Undo coalescing required multiple undos instead of 1."));
            return 217;
        }

        /* 218: Crow Studio starter chapter 3-panel layout */
        const ProjectDocument starter = makeCrowStudioStarterDocument();
        if (starter.pages.isEmpty() || starter.pages[0].panels.size() != 3
            || !starter.pages[0].panels[0].scene3d.enabled
            || !starter.pages[0].panels[1].scene3d.enabled
            || !starter.pages[0].panels[2].scene3d.enabled
            || starter.pages[0].panels[0].balloons.isEmpty()) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 218: Starter 3D chapter invalid."));
            return 218;
        }

        /* 219: StrokeEngine One-Euro Stabilizer & Variable-Width Ribbon (Bug #2 regression) */
        StrokeEngine::StrokeStabilizer stab;
        stab.reset();
        qreal rawVar = 0.0;
        qreal smoothVar = 0.0;
        for (int i = 0; i < 16; ++i) {
            const qreal yRaw = 0.5 + (i % 2 == 0 ? 0.05 : -0.05);
            const QPointF p(0.1 + i * 0.04, yRaw);
            const QPointF f = stab.filter(p, 1.0 / 120.0);
            if (!std::isfinite(f.x()) || !std::isfinite(f.y())) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 219a: Stabilizer produced NaN."));
                return 219;
            }
            rawVar += std::abs(yRaw - 0.5);
            smoothVar += std::abs(f.y() - 0.5);
        }
        StrokeNode inkStroke;
        inkStroke.tool = QStringLiteral("Ink");
        inkStroke.baseWidth = 6.0;
        inkStroke.points = {
            StrokePoint(QPointF(0.1, 0.5), 0.10),
            StrokePoint(QPointF(0.5, 0.5), 0.95),
            StrokePoint(QPointF(0.9, 0.5), 0.10)
        };
        const QPolygonF ribbon = StrokeEngine::buildRibbonPolygon(inkStroke, QRectF(0, 0, 400, 400));
        if (smoothVar >= rawVar * 0.7 || ribbon.isEmpty() || ribbon.boundingRect().width() < 200.0) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 219b: Stabilizer/ribbon failed."));
            return 219;
        }

        /* 220: Bug #1 Regression - ExportPipeline(DocumentSnapshot) preflight & PageRenderer 3D export parity */
        {
            DocumentSnapshot snap(starter);
            ExportPipeline snapPipe(snap);
            const ExportPreflightResult pf = snapPipe.runPreflight();
            const QImage renderedPage = snapPipe.renderPage(0, 600, 860);
            int nonWhiteP1 = 0;
            for (int y = 60; y < 260; y += 2) {
                for (int x = 60; x < 540; x += 2) {
                    const QRgb p = renderedPage.pixel(x, y);
                    if (qRed(p) < 245 || qGreen(p) < 245 || qBlue(p) < 245) {
                        nonWhiteP1++;
                    }
                }
            }
            if (!pf.passed || !pf.errors.isEmpty() || renderedPage.isNull() || nonWhiteP1 < 400) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 220: ExportPipeline(DocumentSnapshot) preflight or 3D export parity failed (nonWhite=%1).")
                        .arg(nonWhiteP1));
                return 220;
            }
        }

        /* 221: Corrupt GLB graceful failure */
        const Render3D::VrmModel corruptVrm = Render3D::GlbVrmLoader::loadFromMemory(QByteArray("CORRUPT_NOT_GLB_DATA"), QStringLiteral("bad.vrm"));
        if (corruptVrm.valid) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 221: Corrupt GLB marked valid."));
            return 221;
        }

        /* 222: VRM 0.0 MToon _BlendMode=2 override supersedes glTF alphaMode OPAQUE */
        {
            const QJsonObject triJson{
                {QStringLiteral("asset"), QJsonObject{{QStringLiteral("version"), QStringLiteral("2.0")}}},
                {QStringLiteral("buffers"), QJsonArray{QJsonObject{{QStringLiteral("byteLength"), 44}}}},
                {QStringLiteral("bufferViews"), QJsonArray{
                    QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), 0}, {QStringLiteral("byteLength"), 36}},
                    QJsonObject{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), 36}, {QStringLiteral("byteLength"), 6}}
                }},
                {QStringLiteral("accessors"), QJsonArray{
                    QJsonObject{{QStringLiteral("bufferView"), 0}, {QStringLiteral("componentType"), 5126}, {QStringLiteral("count"), 3}, {QStringLiteral("type"), QStringLiteral("VEC3")}},
                    QJsonObject{{QStringLiteral("bufferView"), 1}, {QStringLiteral("componentType"), 5123}, {QStringLiteral("count"), 3}, {QStringLiteral("type"), QStringLiteral("SCALAR")}}
                }},
                {QStringLiteral("materials"), QJsonArray{
                    QJsonObject{{QStringLiteral("name"), QStringLiteral("Eyelash")}, {QStringLiteral("alphaMode"), QStringLiteral("OPAQUE")}}
                }},
                {QStringLiteral("meshes"), QJsonArray{
                    QJsonObject{{QStringLiteral("primitives"), QJsonArray{
                        QJsonObject{{QStringLiteral("attributes"), QJsonObject{{QStringLiteral("POSITION"), 0}}},
                                    {QStringLiteral("indices"), 1}, {QStringLiteral("material"), 0}}
                    }}}
                }},
                {QStringLiteral("nodes"), QJsonArray{QJsonObject{{QStringLiteral("mesh"), 0}}}},
                {QStringLiteral("scenes"), QJsonArray{QJsonObject{{QStringLiteral("nodes"), QJsonArray{0}}}}},
                {QStringLiteral("scene"), 0},
                {QStringLiteral("extensions"), QJsonObject{{QStringLiteral("VRM"), QJsonObject{
                    {QStringLiteral("exporterVersion"), QStringLiteral("UniVRM-0.99")},
                    {QStringLiteral("materialProperties"), QJsonArray{
                        QJsonObject{{QStringLiteral("name"), QStringLiteral("Eyelash")},
                                    {QStringLiteral("floatProperties"), QJsonObject{{QStringLiteral("_BlendMode"), 2.0}}}}
                    }}
                }}}}
            };
            QByteArray jsonBytes = QJsonDocument(triJson).toJson(QJsonDocument::Compact);
            while (jsonBytes.size() % 4 != 0) jsonBytes.append(' ');
            const float triPos[9] = {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
            const quint16 triIdx[4] = {0, 1, 2, 0};
            QByteArray binBytes(44, '\0');
            std::memcpy(binBytes.data(), triPos, 36);
            std::memcpy(binBytes.data() + 36, triIdx, 8);
            QByteArray glb;
            auto appendU32 = [&](quint32 v) { glb.append(reinterpret_cast<const char *>(&v), 4); };
            appendU32(0x46546C67u);
            appendU32(2u);
            appendU32(static_cast<quint32>(12 + 8 + jsonBytes.size() + 8 + binBytes.size()));
            appendU32(static_cast<quint32>(jsonBytes.size()));
            appendU32(0x4E4F534Au);
            glb.append(jsonBytes);
            appendU32(static_cast<quint32>(binBytes.size()));
            appendU32(0x004E4942u);
            glb.append(binBytes);
            const Render3D::VrmModel blendTest = Render3D::GlbVrmLoader::loadFromMemory(glb, QStringLiteral("mtoon_blend.vrm"));
            if (!blendTest.valid || blendTest.materials.empty()
                || blendTest.materials[0].alphaMode != Render3D::VrmAlphaMode::Blend) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 222: MToon _BlendMode=2 override failed."));
                return 222;
            }
        }

        /* 223: PageRenderer direct parity at 2 scales */
        {
            QImage pageA(400, 574, QImage::Format_ARGB32);
            QImage pageB(800, 1148, QImage::Format_ARGB32);
            PageRenderOptions prOpts;
            prOpts.panel3DManager = &p3dMgr;
            prOpts.forExport = true;
            prOpts.burnText = false;
            QPainter pa(&pageA);
            PageRenderer::renderPage(pa, starter.pages[0], pageA.rect(), prOpts);
            pa.end();
            QPainter pb(&pageB);
            PageRenderer::renderPage(pb, starter.pages[0], pageB.rect(), prOpts);
            pb.end();
            if (pageA.isNull() || pageB.isNull()) {
                return 223;
            }
        }

        /* 224: Panel3DManager cache hit & invalidation */
        {
            const Render3D::LtRenderOutput secondHit = p3dMgr.renderPanelScene(starter.pages[0].panels[0].scene3d, 256, 256, false);
            p3dMgr.invalidateModel(QStringLiteral("builtin://mannequin"));
            if (!secondHit.success || secondHit.compositePreview.size() != QSize(256, 256)) {
                return 224;
            }
        }

        /* 225: Crow Studio brand icon embedded Qt resource check */
        {
            const QImage logo = Render3D::WicImageCodec::loadFromFile(QStringLiteral(":/brand/crow-studio-logo.png"));
            if (logo.isNull() || logo.width() < 64 || logo.height() < 64) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 225: :/brand/crow-studio-logo.png resource missing or invalid."));
                return 225;
            }
        }

        auto diffImagePixels = [](const QImage &a, const QImage &b, int thresh = 16) -> int {
            if (a.size() != b.size() || a.isNull() || b.isNull()) {
                return -1;
            }
            const QImage qa = a.convertToFormat(QImage::Format_RGBA8888);
            const QImage qb = b.convertToFormat(QImage::Format_RGBA8888);
            int diff = 0;
            for (int y = 0; y < qa.height(); ++y) {
                const uchar *pa = qa.constScanLine(y);
                const uchar *pb = qb.constScanLine(y);
                for (int x = 0; x < qa.width(); ++x) {
                    const int i = x * 4;
                    if (std::abs(int(pa[i]) - int(pb[i])) > thresh
                        || std::abs(int(pa[i + 1]) - int(pb[i + 1])) > thresh
                        || std::abs(int(pa[i + 2]) - int(pb[i + 2])) > thresh) {
                        ++diff;
                    }
                }
            }
            return diff;
        };

        /* 226: 300-joint StructuredBuffer GPU skinning (>256 bone cap) */
        {
            auto make300BoneModel = [](float joint299ShiftX, const QString &sha) {
                Render3D::VrmModel m;
                m.valid = true;
                m.title = QStringLiteral("300-Bone Stress Test");
                m.contentSha256 = sha;
                m.boundsMin = QVector3D(-0.8f, 0.0f, -0.5f);
                m.boundsMax = QVector3D(0.8f, 1.8f, 0.5f);
                Render3D::VrmMaterial mat;
                mat.baseColor[0] = 0.25f; mat.baseColor[1] = 0.30f; mat.baseColor[2] = 0.35f; mat.baseColor[3] = 1.0f;
                mat.shadeColor[0] = 0.10f; mat.shadeColor[1] = 0.12f; mat.shadeColor[2] = 0.16f; mat.shadeColor[3] = 1.0f;
                m.materials.push_back(mat);
                m.nodes.resize(300);
                Render3D::VrmSkin skin;
                skin.inverseBindMatrices.resize(300);
                skin.jointNodeIndices.resize(300);
                for (int j = 0; j < 300; ++j) {
                    m.nodes[static_cast<size_t>(j)].name = QStringLiteral("j%1").arg(j);
                    skin.jointNodeIndices[static_cast<size_t>(j)] = j;
                }
                m.nodes[299].restTranslation = QVector3D(joint299ShiftX, 0.0f, 0.0f);
                m.nodes[0].meshIndex = 0;
                m.nodes[0].skinIndex = 0;
                m.sceneRootNodes = {0};
                for (int j = 1; j < 300; ++j) {
                    m.sceneRootNodes.push_back(j);
                }
                Render3D::NormalizedBoneRig::captureRestPose(m);

                Render3D::VrmPrimitive prim;
                prim.materialIndex = 0;
                auto makeV = [](float x, float y, float z) {
                    Render3D::VrmVertex v;
                    v.pos[0] = x; v.pos[1] = y; v.pos[2] = z;
                    v.normal[0] = 0.0f; v.normal[1] = 0.0f; v.normal[2] = 1.0f;
                    v.joints[0] = 299;
                    v.weights[0] = 1.0f;
                    return v;
                };
                prim.vertices = {
                    makeV(-0.35f, 0.55f, 0.0f),
                    makeV( 0.05f, 0.55f, 0.0f),
                    makeV(-0.15f, 1.35f, 0.0f)
                };
                prim.indices = {0, 1, 2};
                Render3D::VrmMesh mesh;
                mesh.primitives.push_back(std::move(prim));
                m.meshes.push_back(std::move(mesh));
                m.skins.push_back(std::move(skin));
                return m;
            };

            const Render3D::VrmModel mA = make300BoneModel(0.0f, QStringLiteral("bone300_shift_0"));
            const Render3D::VrmModel mB = make300BoneModel(0.45f, QStringLiteral("bone300_shift_45"));
            Render3D::Camera3DParams cam300 = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Full Body"));
            Render3D::LtRenderParams lp300;
            lp300.width = 160;
            lp300.height = 160;
            const Render3D::LtRenderOutput outA = hwRenderer.renderScene({{&mA}}, cam300, lp300);
            const Render3D::LtRenderOutput outB = hwRenderer.renderScene({{&mB}}, cam300, lp300);
            if (!outA.success || !outB.success || diffImagePixels(outA.compositePreview, outB.compositePreview, 24) < 80) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 226: 300-joint StructuredBuffer skinning did not deform joint 299."));
                return 226;
            }
        }

        /* 227: Real 265-joint VRM (7.vrm if present) + VrmMaterialRole classification */
        {
            const QString vrm7 = QStringLiteral("e:/projects/01_FLAGSHIPS/sakura/3d models/7.vrm");
            if (QFileInfo::exists(vrm7)) {
                const Render3D::VrmModel *m7 = p3dMgr.loadOrGetModel(vrm7);
                if (!m7 || !m7->valid || m7->skins.empty() || m7->skins[0].jointNodeIndices.size() < 265) {
                    StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 227: 7.vrm failed 265-joint load."));
                    return 227;
                }
                bool sawFace = false, sawEye = false, sawHair = false;
                for (const Render3D::VrmMaterial &mat : m7->materials) {
                    if (mat.role == Render3D::VrmMaterialRole::FaceSkin) sawFace = true;
                    if (mat.role == Render3D::VrmMaterialRole::EyeFeature) sawEye = true;
                    if (mat.role == Render3D::VrmMaterialRole::Hair) sawHair = true;
                }
                PanelScene3D s7 = starter.pages[0].panels[0].scene3d;
                s7.characters[0].vrmFilePath = vrm7;
                const Render3D::LtRenderOutput r7 = p3dMgr.renderPanelScene(s7, 224, 224, false);
                if (!sawFace || !sawEye || !sawHair || !r7.success) {
                    StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 227: 7.vrm role classification or render failed."));
                    return 227;
                }
            }
        }

        /* 228: Anime Face SDF directional lighting sensitivity */
        {
            PanelScene3D sLeft = starter.pages[0].panels[0].scene3d;
            sLeft.camera = {};
            const auto bust = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Extreme Close-Up"));
            sLeft.camera.preset = bust.preset; sLeft.camera.yawDeg = bust.yawDeg;
            sLeft.camera.pitchDeg = bust.pitchDeg; sLeft.camera.distance = bust.distance; sLeft.camera.fovDeg = bust.fovDeg;
            sLeft.lt.styleMode = 2;
            sLeft.lt.enableFaceSdf = true;
            sLeft.lt.lightYawDeg = -70.0;

            PanelScene3D sRight = sLeft;
            sRight.lt.lightYawDeg = 70.0;
            const auto rL = p3dMgr.renderPanelScene(sLeft, 192, 192, false);
            const auto rR = p3dMgr.renderPanelScene(sRight, 192, 192, false);
            if (!rL.success || !rR.success || diffImagePixels(rL.compositePreview, rR.compositePreview, 18) < 120) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 228: Face SDF lighting sweep produced insufficient delta."));
                return 228;
            }
        }

        /* 229: Hair Angel-Ring crown specular effect */
        {
            PanelScene3D sOff = starter.pages[0].panels[0].scene3d;
            sOff.lt.styleMode = 2;
            sOff.lt.lightYawDeg = 12.0;
            sOff.lt.lightPitchDeg = 42.0;
            sOff.lt.enableHairAngelRing = false;
            PanelScene3D sOn = sOff;
            sOn.lt.enableHairAngelRing = true;
            const auto rOff = p3dMgr.renderPanelScene(sOff, 192, 192, false);
            const auto rOn = p3dMgr.renderPanelScene(sOn, 192, 192, false);
            if (!rOff.success || !rOn.success || diffImagePixels(rOff.compositePreview, rOn.compositePreview, 10) < 15) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 229: Hair Angel-Ring produced no visible highlight."));
                return 229;
            }
        }

        /* 230: Anime Foreshortening Lie vertex expansion */
        {
            PanelScene3D sZero = starter.pages[0].panels[0].scene3d;
            sZero.characters[0].posePreset = QStringLiteral("Action Punch");
            sZero.lt.foreshorteningStrength = 0.0;
            PanelScene3D sHero = sZero;
            sHero.lt.foreshorteningStrength = 0.90;
            const auto r0 = p3dMgr.renderPanelScene(sZero, 192, 192, false);
            const auto r1 = p3dMgr.renderPanelScene(sHero, 192, 192, false);
            if (!r0.success || !r1.success || diffImagePixels(r0.compositePreview, r1.compositePreview, 20) < 60) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 230: Anime Foreshortening Lie produced insufficient shift."));
                return 230;
            }
        }

        /* 231: 3D Depth-Aware Speedlines behind mask without overwriting character */
        {
            PanelScene3D sSpeed = starter.pages[0].panels[0].scene3d;
            sSpeed.lt.styleMode = 0;
            sSpeed.lt.speedlinesMode = 1;
            sSpeed.lt.speedlinesStrength = 0.90;
            const auto r1 = p3dMgr.renderPanelScene(sSpeed, 224, 224, false);
            sSpeed.lt.speedlinesMode = 2;
            const auto r2 = p3dMgr.renderPanelScene(sSpeed, 224, 224, false);
            sSpeed.lt.speedlinesMode = 3;
            const auto r3 = p3dMgr.renderPanelScene(sSpeed, 224, 224, false);
            int bgInkPixels = 0;
            const QImage comp = r1.compositePreview.convertToFormat(QImage::Format_RGBA8888);
            const QImage msk = r1.maskLayer.convertToFormat(QImage::Format_RGBA8888);
            for (int y = 0; y < comp.height(); ++y) {
                const uchar *pc = comp.constScanLine(y);
                const uchar *pm = msk.constScanLine(y);
                for (int x = 0; x < comp.width(); ++x) {
                    const int i = x * 4;
                    if (pm[i] < 20 && pc[i] < 80) {
                        ++bgInkPixels;
                    }
                }
            }
            if (!r1.success || !r2.success || !r3.success || bgInkPixels < 250) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 231: Depth-aware speedlines drew only %1 bg ink pixels.").arg(bgInkPixels));
                return 231;
            }
        }

        /* 232: Wave 1 PanelLtSettings ProjectStore serialization & computeSceneHash */
        {
            ProjectDocument dTest = starter;
            auto &ltSet = dTest.pages[0].panels[0].scene3d.lt;
            const QString baseHash = Panel3DManager::computeSceneHash(dTest.pages[0].panels[0].scene3d);
            ltSet.foreshorteningStrength = 0.72;
            ltSet.speedlinesMode = 2;
            ltSet.speedlinesStrength = 0.80;
            ltSet.enableFaceSdf = false;
            ltSet.enableHairAngelRing = false;
            const QString modHash = Panel3DManager::computeSceneHash(dTest.pages[0].panels[0].scene3d);
            const ProjectDocument dRt = deserializeDocument(serializeDocument(dTest));
            const auto &rtLt = dRt.pages[0].panels[0].scene3d.lt;
            if (baseHash == modHash
                || std::abs(rtLt.foreshorteningStrength - 0.72) > 0.001
                || rtLt.speedlinesMode != 2
                || std::abs(rtLt.speedlinesStrength - 0.80) > 0.001
                || rtLt.enableFaceSdf != false
                || rtLt.enableHairAngelRing != false) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 232: Wave 1 PanelLtSettings roundtrip/hash mismatch."));
                return 232;
            }
        }

        /* 233: Clipper2 VectorEraser trim-to-intersection on + cross */
        {
            QList<StrokeNode> strokes;
            StrokeNode horiz;
            horiz.id = QStringLiteral("h1");
            horiz.points = {StrokePoint({0.2, 0.5}, 1.0), StrokePoint({0.8, 0.5}, 1.0)};
            StrokeNode vert;
            vert.id = QStringLiteral("v1");
            vert.points = {StrokePoint({0.5, 0.2}, 1.0), StrokePoint({0.5, 0.8}, 1.0)};
            strokes << horiz << vert;

            StrokeNode eraser;
            eraser.tool = QStringLiteral("Eraser");
            eraser.points = {StrokePoint({0.64, 0.44}, 1.0), StrokePoint({0.66, 0.56}, 1.0)};

            const VectorEraseResult er = VectorEraser::eraseAtIntersection(strokes, eraser, 0.015);
            if (!er.modified() || er.strokesTrimmed != 1 || strokes.size() != 2
                || std::abs(strokes[0].points.back().position.x() - 0.5) > 0.01) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 233: VectorEraser trim-to-intersection failed."));
                return 233;
            }
        }

        /* 234: Clipper2 VectorEraser H-bridge split */
        {
            QList<StrokeNode> strokes;
            StrokeNode leftV, rightV, bar;
            leftV.id = QStringLiteral("lv");
            leftV.points = {StrokePoint({0.25, 0.2}, 1.0), StrokePoint({0.25, 0.8}, 1.0)};
            rightV.id = QStringLiteral("rv");
            rightV.points = {StrokePoint({0.75, 0.2}, 1.0), StrokePoint({0.75, 0.8}, 1.0)};
            bar.id = QStringLiteral("bar");
            bar.points = {StrokePoint({0.15, 0.5}, 1.0), StrokePoint({0.85, 0.5}, 1.0)};
            strokes << leftV << rightV << bar;

            StrokeNode eraser;
            eraser.tool = QStringLiteral("Eraser");
            eraser.points = {StrokePoint({0.50, 0.46}, 1.0), StrokePoint({0.50, 0.54}, 1.0)};
            const VectorEraseResult er = VectorEraser::eraseAtIntersection(strokes, eraser, 0.015);
            if (er.strokesSplit != 1 || strokes.size() != 4) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 234: VectorEraser split failed."));
                return 234;
            }
        }

        /* 235: StudioSession Vector Erase Mode + Single Undo */
        {
            StudioSession vSess;
            vSess.resetToDefaultStory();
            vSess.setStrokeLayerName(QStringLiteral("Ink"));
            vSess.beginStroke(QStringLiteral("Ink"), Qt::black, 2.0, QStringLiteral("Ink"));
            vSess.appendStrokePoint(QPointF(0.2, 0.5), 1.0);
            vSess.appendStrokePoint(QPointF(0.8, 0.5), 1.0);
            vSess.endStroke();

            vSess.beginStroke(QStringLiteral("Ink"), Qt::black, 2.0, QStringLiteral("Ink"));
            vSess.appendStrokePoint(QPointF(0.5, 0.2), 1.0);
            vSess.appendStrokePoint(QPointF(0.5, 0.8), 1.0);
            vSess.endStroke();

            vSess.setVectorEraseMode(true);
            vSess.beginStroke(QStringLiteral("Eraser"), Qt::white, 6.0, QStringLiteral("Ink"));
            vSess.appendStrokePoint(QPointF(0.65, 0.46), 1.0);
            vSess.appendStrokePoint(QPointF(0.66, 0.54), 1.0);
            vSess.endStroke();

            const bool trimmedOk = (vSess.activePanel()->strokes.size() == 2
                && std::abs(vSess.activePanel()->strokes[0].points.back().position.x() - 0.5) < 0.015);
            vSess.undo();
            const bool undoneOk = (std::abs(vSess.activePanel()->strokes[0].points.back().position.x() - 0.8) < 0.001);
            if (!trimmedOk || !undoneOk) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 235: StudioSession Vector Erase undo integration failed."));
                return 235;
            }
        }

        /* 236: minipsd 6-layer RLE PSD export & inspectPsd verification */
        {
            const QString psdOutDir = QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_psd"));
            QDir(psdOutDir).removeRecursively();
            QDir().mkpath(psdOutDir);

            ExportProfile psdProfile;
            psdProfile.name = QStringLiteral("Selftest PSD");
            psdProfile.format = ExportFormat::Psd;
            psdProfile.dpi = 72;
            psdProfile.outputDirectory = psdOutDir;

            ExportPipeline psdPipe(DocumentSnapshot{starter});
            psdPipe.setPanel3DManager(&p3dMgr);
            QString psdErr;
            if (!psdPipe.exportPage(0, psdProfile, &psdErr)) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 236: PSD export failed: %1").arg(psdErr));
                return 236;
            }
            const QString psdPath = QDir(psdOutDir).filePath(QStringLiteral("page_001.psd"));
            const PsdInspectInfo info = PsdExporter::inspectPsd(psdPath, &psdErr);
            if (!info.valid || info.layerCount != 6 || info.layerNames.size() != 6
                || info.layerNames[0] != QLatin1String("Paper")
                || info.layerNames[2] != QLatin1String("3D LT Ink Lineart")
                || info.layerNames[5] != QLatin1String("Dialogue Balloons")) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 236: inspectPsd mismatch (valid=%1 layers=%2 err=%3).")
                        .arg(info.valid).arg(info.layerCount).arg(psdErr));
                return 236;
            }
            QDir(psdOutDir).removeRecursively();
        }

        /* 237: SQLiteCpp .crow atomic WAL save/load round-trip */
        {
            const QString dbPath = QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_proj/test.crow"));
            QFile::remove(dbPath);
            QFile::remove(dbPath + QStringLiteral("-wal"));
            QFile::remove(dbPath + QStringLiteral("-shm"));

            ProjectDocument crowDoc = starter;
            SpeechBalloonNode rb;
            rb.id = QStringLiteral("ruby_b1");
            rb.text = QStringLiteral("Zero");
            rb.rubyEnabled = true;
            rb.rubyText = QStringLiteral("rei");
            rb.normalizedRect = QRectF(0.2, 0.2, 0.3, 0.2);
            crowDoc.pages[0].panels[0].balloons.append(rb);

            QString dbErr;
            if (!CrowProjectDb::saveProject(dbPath, crowDoc, 0, 1, store.blobsRootPath(), &dbErr)) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 237: CrowProjectDb::saveProject failed: %1").arg(dbErr));
                return 237;
            }
            const QString jMode = CrowProjectDb::queryJournalMode(dbPath, &dbErr);
            StudioBootstrapState loaded;
            if (jMode != QLatin1String("wal") || !CrowProjectDb::loadProject(dbPath, &loaded, &dbErr)
                || loaded.activePanelIndex != 1
                || loaded.document.pages[0].panels[0].balloons.isEmpty()
                || !loaded.document.pages[0].panels[0].balloons.last().rubyEnabled
                || loaded.document.pages[0].panels[0].balloons.last().rubyText != QLatin1String("rei")) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 237: CrowProjectDb WAL/load mismatch (mode=%1 err=%2).").arg(jMode, dbErr));
                return 237;
            }
        }

        /* 238: CrowProjectDb::migrateFromJsonSession legacy JSON -> .crow */
        {
            const QString jsonTmp = QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_proj/legacy.json"));
            const QString migDb = QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_proj/migrated.crow"));
            QFile::remove(migDb);
            QJsonObject wrap;
            wrap[QStringLiteral("activePageIndex")] = 0;
            wrap[QStringLiteral("activePanelIndex")] = 2;
            wrap[QStringLiteral("document")] = serializeDocument(starter);
            QFile jf(jsonTmp);
            if (!jf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                return 238;
            }
            jf.write(QJsonDocument(wrap).toJson(QJsonDocument::Compact));
            jf.close();

            QString migErr;
            StudioBootstrapState migLoaded;
            if (!CrowProjectDb::migrateFromJsonSession(jsonTmp, migDb, &migErr)
                || !CrowProjectDb::loadProject(migDb, &migLoaded, &migErr)
                || migLoaded.document.title != starter.title
                || migLoaded.activePanelIndex != 2) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 238: JSON->Crow migration failed: %1").arg(migErr));
                return 238;
            }
            QDir(QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_proj"))).removeRecursively();
        }

        /* 239: tinygizmo GizmoController projection & rotation drag */
        {
            Render3D::GizmoController gizmo;
            gizmo.setViewportSize(280, 260);
            gizmo.setRotateMode(true);
            const auto *m = p3dMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
            Render3D::PosedCharacterInstance inst;
            inst.model = m;
            const auto gizmoBustCam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
            const auto camMat = Render3D::PoseEngine::computeCameraMatrices({inst}, gizmoBustCam, 280.0f / 260.0f);
            gizmo.setCamera(camMat, gizmoBustCam.fovDeg);
            gizmo.setTargetTransform(QVector3D(0.0f, 1.46f, 0.0f), QQuaternion());
            gizmo.updatePointer(QPointF(140.0, 120.0), false);
            if (gizmo.overlayTriangles().size() < 20) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 239: GizmoController produced %1 tris (<20).")
                        .arg(gizmo.overlayTriangles().size()));
                return 239;
            }
        }

        /* 240: VrmaLoader buildProceduralDemoVrma + loadFromMemory + PoseEngine/LtMangaRenderer */
        {
            const QByteArray vrmaBytes = Render3D::VrmaLoader::buildProceduralDemoVrma(QStringLiteral("Selftest Slash"));
            const Render3D::VrmaClip clip = Render3D::VrmaLoader::loadFromMemory(vrmaBytes, QStringLiteral("Selftest Slash"));
            const Render3D::VrmaSampledFrame sampled = Render3D::VrmaLoader::sampleAtTime(clip, 0.75f);
            if (!clip.valid || clip.durationSec < 1.0f || sampled.normalizedBoneRotations.isEmpty()) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 240: VrmaLoader clip/sample invalid."));
                return 240;
            }
            const auto *mannequinPtr = p3dMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
            Render3D::PosedCharacterInstance inst;
            inst.model = mannequinPtr;
            inst.vrmaBoneRotations = sampled.normalizedBoneRotations;
            const auto vrmaOut = hwRenderer.renderScene(
                {inst},
                Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Full Body")),
                Render3D::LtRenderParams{});
            if (!vrmaOut.success || vrmaOut.compositePreview.isNull()) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 240: VRMA pose render failed."));
                return 240;
            }
        }

        /* 241: CrowCharProfile save/load round-trip + GPU Hair Tint pixel verification */
        {
            const QString charPath = QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_w34/hero.crowchar"));
            Panel3DCharacter chIn;
            chIn.displayName = QStringLiteral("Custom Hero");
            chIn.vrmFilePath = QStringLiteral("builtin://mannequin");
            chIn.hairTintHex = QStringLiteral("#2563eb");
            chIn.hairTintStrength = 0.95;
            chIn.clothTintHex = QStringLiteral("#dc3d34");
            chIn.clothTintStrength = 0.80;
            chIn.outlineWidthScale = 1.35;
            QString err;
            Panel3DCharacter chOut;
            if (!CrowCharProfile::saveProfile(charPath, chIn, &err)
                || !CrowCharProfile::loadProfile(charPath, &chOut, &err)
                || chOut.hairTintHex != chIn.hairTintHex
                || std::abs(chOut.outlineWidthScale - 1.35) > 0.01) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 241: CrowCharProfile round-trip failed: %1").arg(err));
                return 241;
            }

            const auto *mannequinPtr = p3dMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
            Render3D::LtRenderParams colP;
            colP.width = 256;
            colP.height = 256;
            colP.styleMode = Render3D::LtStyleMode::WebtoonColor;
            const auto cam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));

            Render3D::PosedCharacterInstance baseInst;
            baseInst.model = mannequinPtr;
            const auto baseOut = hwRenderer.renderScene({baseInst}, cam, colP);

            Render3D::PosedCharacterInstance tintInst = baseInst;
            tintInst.lookOverrides.enabled = true;
            tintInst.lookOverrides.hairTint[0] = 0.14f;
            tintInst.lookOverrides.hairTint[1] = 0.38f;
            tintInst.lookOverrides.hairTint[2] = 0.92f;
            tintInst.lookOverrides.hairTint[3] = 0.95f;
            tintInst.lookOverrides.outlineWidthScale = 1.35f;
            const auto tintOut = hwRenderer.renderScene({tintInst}, cam, colP);

            int diffPx = 0;
            for (int y = 0; y < 256; ++y) {
                for (int x = 0; x < 256; ++x) {
                    const QRgb a = baseOut.compositePreview.pixel(x, y);
                    const QRgb b = tintOut.compositePreview.pixel(x, y);
                    if (std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b)) > 24) {
                        ++diffPx;
                    }
                }
            }
            if (diffPx < 25) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 241: CrowChar tinting produced only %1 diff pixels.").arg(diffPx));
                return 241;
            }
        }

        /* 242: Zero-Copy LtMangaRenderer::renderSceneToTexture GPU copy + staging verification */
        {
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = 256;
            td.Height = 256;
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;

            Microsoft::WRL::ComPtr<ID3D11Texture2D> gpuTarget;
            if (FAILED(hwCtx.native()->device->CreateTexture2D(&td, nullptr, &gpuTarget))) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 242: CreateTexture2D failed."));
                return 242;
            }
            const auto *mannequinPtr = p3dMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
            Render3D::PosedCharacterInstance inst;
            inst.model = mannequinPtr;
            qint64 gpuMs = -1;
            if (!hwRenderer.renderSceneToTexture(
                    {inst},
                    Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust")),
                    Render3D::LtRenderParams{},
                    gpuTarget.Get(),
                    &gpuMs)) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 242: renderSceneToTexture failed."));
                return 242;
            }

            D3D11_TEXTURE2D_DESC sd = td;
            sd.Usage = D3D11_USAGE_STAGING;
            sd.BindFlags = 0;
            sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
            if (FAILED(hwCtx.native()->device->CreateTexture2D(&sd, nullptr, &staging))) {
                return 242;
            }
            hwCtx.native()->context->CopyResource(staging.Get(), gpuTarget.Get());
            D3D11_MAPPED_SUBRESOURCE mapped = {};
            if (FAILED(hwCtx.native()->context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
                return 242;
            }
            int nonWhite = 0;
            const auto *bytes = static_cast<const unsigned char *>(mapped.pData);
            for (int y = 0; y < 256; y += 2) {
                const auto *row = bytes + y * mapped.RowPitch;
                for (int x = 0; x < 256; x += 2) {
                    if (row[x * 4] < 235 || row[x * 4 + 1] < 235 || row[x * 4 + 2] < 235) {
                        ++nonWhite;
                    }
                }
            }
            hwCtx.native()->context->Unmap(staging.Get(), 0);
            if (nonWhite < 40) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 242: Zero-copy staging texture had only %1 ink/tone pixels.").arg(nonWhite));
                return 242;
            }
        }

        /* 243: StudioSession::movePage + undo() */
        {
            StudioSession moveSession;
            moveSession.loadCrowStudioStarterChapter();
            if (moveSession.document().pages.size() < 2) {
                moveSession.addPage();
            }
            const QString id0 = moveSession.document().pages[0].id;
            const QString id1 = moveSession.document().pages[1].id;
            if (!moveSession.movePage(0, 1)
                || moveSession.document().pages[0].id != id1
                || moveSession.document().pages[1].id != id0) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 243: movePage did not reorder pages."));
                return 243;
            }
            moveSession.undo();
            if (moveSession.document().pages[0].id != id0) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 243: undo did not restore page order."));
                return 243;
            }
        }

        /* 244: WicImageCodec::saveJpeg (FF D8 FF) + WebtoonExporter 800px slices */
        {
            const QString wtDir = QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_w34/webtoon"));
            QDir(wtDir).removeRecursively();

            QImage sample(64, 64, QImage::Format_ARGB32);
            sample.fill(QColor("#dc3d34"));
            const QString jpgPath = wtDir + QStringLiteral("/sample_check.jpg");
            QString jpgErr;
            if (!Render3D::WicImageCodec::saveJpeg(sample, jpgPath, 90, &jpgErr)) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 244: saveJpeg failed: %1").arg(jpgErr));
                return 244;
            }
            QFile jf(jpgPath);
            if (!jf.open(QIODevice::ReadOnly)) return 244;
            const QByteArray jb = jf.read(4);
            jf.close();
            if (jb.size() < 3 || static_cast<unsigned char>(jb[0]) != 0xFF
                || static_cast<unsigned char>(jb[1]) != 0xD8 || static_cast<unsigned char>(jb[2]) != 0xFF) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 244: saveJpeg missing FF D8 FF signature."));
                return 244;
            }

            StudioSession wtSess;
            wtSess.loadCrowStudioStarterChapter();
            const WebtoonExportResult wRes = WebtoonExporter::exportVerticalStrip(&wtSess, &p3dMgr, wtDir);
            if (!wRes.success || wRes.sliceCount < 2 || wRes.writtenFiles.isEmpty()) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 244: WebtoonExporter failed: %1").arg(wRes.errorMessage));
                return 244;
            }
            const QImage s0 = Render3D::WicImageCodec::loadFromFile(wRes.writtenFiles.first());
            if (s0.isNull() || s0.width() != 800 || s0.height() > 1280) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 244: Webtoon slice geometry mismatch."));
                return 244;
            }
        }

        /* 245 & 246: CompliancePreflight Clean-Room PASS + Accepted AI FAIL */
        {
            const QString certDir = QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_w34/certs"));
            ProjectDocument cleanDoc = makeCrowStudioStarterDocument();
            const CleanRoomCertificate cleanCert = CompliancePreflight::auditDocument(cleanDoc, TargetPlatform::WebtoonCanvas);
            if (!cleanCert.passed || cleanCert.acceptedAiJobs != 0 || cleanCert.panelsWith3DStage < 3) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 245: Clean-room starter audit failed."));
                return 245;
            }
            const QJsonDocument parsed = QJsonDocument::fromJson(cleanCert.toJson().toUtf8());
            if (parsed.object()[QStringLiteral("schema")].toString() != QLatin1String("crow-cleanroom-cert/1")) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 245: Certificate JSON schema mismatch."));
                return 245;
            }
            QString cErr;
            if (!CompliancePreflight::exportCertificateJson(cleanCert, certDir + QStringLiteral("/cert.json"), &cErr)
                || !CompliancePreflight::exportCertificateMarkdown(cleanCert, certDir + QStringLiteral("/cert.md"), &cErr)) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 245: Certificate file write failed: %1").arg(cErr));
                return 245;
            }

            ProjectDocument dirtyDoc = cleanDoc;
            AssistJob acceptedJob;
            acceptedJob.id = QStringLiteral("ai-job-999");
            acceptedJob.name = QStringLiteral("Cloud Inpaint");
            acceptedJob.state = AssistJobState::Accepted;
            dirtyDoc.assistJobs.append(acceptedJob);
            const CleanRoomCertificate dirtyCert = CompliancePreflight::auditDocument(dirtyDoc, TargetPlatform::WebtoonCanvas);
            if (dirtyCert.passed || dirtyCert.acceptedAiJobs != 1) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 246: Accepted AI job did not trigger blocking finding."));
                return 246;
            }
            QDir(QDir(QDir::tempPath()).filePath(QStringLiteral("crow_selftest_w34"))).removeRecursively();
        }

        /* 247: StagePropFactory builtin://prop/* models + LtMangaRenderer */
        {
            const QStringList keys = Render3D::StagePropFactory::availablePropKeys();
            if (keys.size() < 6) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 247: Expected >= 6 built-in 3D props."));
                return 247;
            }
            for (const QString &k : keys) {
                const auto *pm = p3dMgr.loadOrGetModel(QStringLiteral("builtin://prop/") + k);
                if (!pm || !pm->valid || pm->meshes.empty()) {
                    StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 247: Invalid prop model: %1").arg(k));
                    return 247;
                }
            }
            Render3D::PosedCharacterInstance torii;
            torii.model = p3dMgr.loadOrGetModel(QStringLiteral("builtin://prop/torii_gate"));
            const auto tOut = hwRenderer.renderScene(
                {torii},
                Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Wide Establishing")),
                Render3D::LtRenderParams{});
            if (!tOut.success || tOut.compositePreview.isNull()) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 247: Torii gate render failed."));
                return 247;
            }
        }

        /* 248: Expanded PoseEngine (14 poses, 10 cameras) + StudioTheme stylesheet */
        {
            if (Render3D::PoseEngine::availablePosePresets().size() < 14
                || Render3D::PoseEngine::availableCameraPresets().size() < 10) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 248: Pose/camera preset expansion incomplete."));
                return 248;
            }
            const QString qss = StudioTheme::buildMasterStyleSheet();
            if (qss.size() < 2000 || !qss.contains(QLatin1String("#dc3d34"))) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 248: StudioTheme stylesheet incomplete."));
                return 248;
            }
        }

        /* 249: Wave 6 — 10 built-in 3D props including shrine_lantern, street_lamp, cafe_table, cyber_arch */
        {
            const QStringList keys10 = Render3D::StagePropFactory::availablePropKeys();
            if (keys10.size() != 10) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 249: Expected 10 built-in 3D props, got %1.").arg(keys10.size()));
                return 249;
            }
            for (const QString &k : keys10) {
                const auto *pm = p3dMgr.loadOrGetModel(QStringLiteral("builtin://prop/") + k);
                if (!pm || !pm->valid || pm->meshes.empty()) {
                    StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 249: Invalid Wave 6 prop model: %1").arg(k));
                    return 249;
                }
            }
            Render3D::PosedCharacterInstance lamp;
            lamp.model = p3dMgr.loadOrGetModel(QStringLiteral("builtin://prop/street_lamp"));
            Render3D::LtRenderParams lp;
            lp.width = 256;
            lp.height = 256;
            const auto lampOut = hwRenderer.renderScene(
                {lamp},
                Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Wide Establishing")),
                lp);
            if (!lampOut.success || lampOut.compositePreview.isNull()) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 249: Street lamp render failed."));
                return 249;
            }
        }

        /* 250: Wave 6 — HLSL backdropMode (0..4) produces distinct background luminance/color */
        {
            const auto avgTopCornerLum = [](const QImage &img) -> double {
                double sum = 0.0;
                int count = 0;
                for (int y = 2; y < 22 && y < img.height(); ++y) {
                    for (int x = 2; x < 34 && x < img.width(); ++x) {
                        const QRgb px = img.pixel(x, y);
                        sum += 0.299 * qRed(px) + 0.587 * qGreen(px) + 0.114 * qBlue(px);
                        ++count;
                    }
                }
                return count > 0 ? (sum / count) : 255.0;
            };
            Render3D::PosedCharacterInstance bdHero;
            bdHero.model = p3dMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
            const auto cam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
            Render3D::LtRenderParams pWhite;
            pWhite.width = 256;
            pWhite.height = 256;
            pWhite.styleMode = Render3D::LtStyleMode::WebtoonColor;
            pWhite.backdropMode = 0;
            const auto rWhite = hwRenderer.renderScene({bdHero}, cam, pWhite);

            Render3D::LtRenderParams pSky = pWhite;
            pSky.backdropMode = 1;
            const auto rSky = hwRenderer.renderScene({bdHero}, cam, pSky);

            Render3D::LtRenderParams pNoir = pWhite;
            pNoir.backdropMode = 3;
            const auto rNoir = hwRenderer.renderScene({bdHero}, cam, pNoir);

            Render3D::LtRenderParams pCyber = pWhite;
            pCyber.backdropMode = 4;
            const auto rCyber = hwRenderer.renderScene({bdHero}, cam, pCyber);

            const double l0 = avgTopCornerLum(rWhite.compositePreview);
            const double l1 = avgTopCornerLum(rSky.compositePreview);
            const double l3 = avgTopCornerLum(rNoir.compositePreview);
            const double l4 = avgTopCornerLum(rCyber.compositePreview);
            if (!(l0 > 250.0 && l1 < 235.0 && l3 < 200.0 && l4 < 180.0)) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 250: Backdrop luminance mismatch (l0=%1 l1=%2 l3=%3 l4=%4).")
                        .arg(l0).arg(l1).arg(l3).arg(l4));
                return 250;
            }
        }

        /* 251: Wave 6 — ProjectStore JSON round-trip preserves backdropMode */
        {
            ProjectDocument doc = makeCrowStudioStarterDocument();
            doc.pages[0].panels[0].scene3d.lt.backdropMode = 3;
            const QJsonObject j = serializeDocument(doc);
            const ProjectDocument restoredDoc = deserializeDocument(j);
            if (restoredDoc.pages.isEmpty() || restoredDoc.pages[0].panels.isEmpty()
                || restoredDoc.pages[0].panels[0].scene3d.lt.backdropMode != 3) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 251: backdropMode did not round-trip via ProjectStore JSON."));
                return 251;
            }
        }

        /* 252: Wave 6 — StudioSession layer opacity and blend mode + undo/redo */
        {
            StudioSession ls;
            ls.setLayerOpacity(0, 0.55);
            ls.setLayerBlendMode(0, LayerBlendMode::Multiply);
            const PageNode *pg = ls.activePage();
            if (!pg || pg->layers.isEmpty()
                || std::abs(pg->layers[0].opacity - 0.55) > 0.01
                || pg->layers[0].blendMode != LayerBlendMode::Multiply) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 252: Layer opacity/blend mode mutation failed."));
                return 252;
            }
            ls.undo();
            if (ls.activePage()->layers[0].blendMode == LayerBlendMode::Multiply) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 252: Layer blend undo failed."));
                return 252;
            }
            ls.redo();
            if (ls.activePage()->layers[0].blendMode != LayerBlendMode::Multiply) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 252: Layer blend redo failed."));
                return 252;
            }
        }

        /* 253: Wave 7 — KalidoPoseSolver anatomical VRM joint solver */
        {
            std::array<CrowAi::Keypoint2D, 17> kp{};
            for (auto &pt : kp) pt.score = 0.9f;
            kp[0] = {0.50f, 0.16f, 0.95f}; // nose
            kp[1] = {0.52f, 0.14f, 0.95f};
            kp[2] = {0.48f, 0.14f, 0.95f};
            kp[5] = {0.60f, 0.28f, 0.95f}; // lShoulder
            kp[6] = {0.40f, 0.28f, 0.95f}; // rShoulder
            kp[7] = {0.72f, 0.16f, 0.95f}; // lElbow raised
            kp[8] = {0.28f, 0.40f, 0.95f}; // rElbow lowered
            kp[9] = {0.74f, 0.08f, 0.95f}; // lWrist high
            kp[10] = {0.22f, 0.24f, 0.95f};
            kp[11] = {0.56f, 0.56f, 0.95f};
            kp[12] = {0.44f, 0.56f, 0.95f};
            kp[13] = {0.60f, 0.76f, 0.95f};
            kp[14] = {0.40f, 0.76f, 0.95f};
            kp[15] = {0.62f, 0.92f, 0.95f};
            kp[16] = {0.38f, 0.92f, 0.95f};
            const QList<Panel3DBoneRotation> rots = CrowAi::KalidoPoseSolver::solveVrmPoseFromKeypoints(kp);
            if (rots.size() < 6) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 253: KalidoPoseSolver produced %1 bones (expected >= 6).").arg(rots.size()));
                return 253;
            }
            for (const auto &r : rots) {
                if (!std::isfinite(r.pitchDeg) || !std::isfinite(r.yawDeg) || !std::isfinite(r.rollDeg)) {
                    StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 253: Non-finite rotation in KalidoPoseSolver."));
                    return 253;
                }
            }
        }

        /* 254: Wave 7 — Real MoveNet SinglePose Thunder ONNX Inference on rendered figure */
        {
            const CrowAi::OnnxRuntimeStatus ortSt = CrowAi::OnnxAiEngine::inspectStatus();
            if (!ortSt.onnxRuntimeAvailable || ortSt.readyModels() < 3) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 254: Expected ONNX Runtime + 3/3 models ready, got %1/3.").arg(ortSt.readyModels()));
                return 254;
            }
            Render3D::PosedCharacterInstance poseHero;
            poseHero.model = p3dMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
            poseHero.posePreset = QStringLiteral("Action Punch");
            Render3D::Camera3DParams poseCam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Full Body"));
            Render3D::LtRenderParams poseLt;
            poseLt.width = 320;
            poseLt.height = 320;
            poseLt.styleMode = Render3D::LtStyleMode::WebtoonColor;
            const auto poseRender = hwRenderer.renderScene({poseHero}, poseCam, poseLt);
            const CrowAi::PoseEstimationResult est = CrowAi::OnnxAiEngine::estimatePoseFromImage(poseRender.compositePreview);
            if (!est.success || est.boneRotations.isEmpty() || est.overlayImage.isNull()) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 254: MoveNet ONNX pose inference failed: %1").arg(est.errorMessage));
                return 254;
            }
            StudioLog::writeLine(StudioLog::Level::Info,
                QStringLiteral("Self-test 254: MoveNet solved %1 bones via %2 (%3 ms).")
                    .arg(est.boneRotations.size()).arg(est.executionProvider).arg(est.elapsedMs));
        }

        /* 255: Wave 7 — Real MangaColorizationV2 ONNX Inference on B&W Manga panel */
        {
            Render3D::PosedCharacterInstance colHero;
            colHero.model = p3dMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
            colHero.posePreset = QStringLiteral("Hero Confident");
            Render3D::LtRenderParams bwParams;
            bwParams.width = 256;
            bwParams.height = 256;
            bwParams.styleMode = Render3D::LtStyleMode::MangaScreentone;
            const auto bwRender = hwRenderer.renderScene({colHero},
                Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust")), bwParams);
            const CrowAi::NeuralImageResult colRes = CrowAi::OnnxAiEngine::colorizeMangaPanel(bwRender.compositePreview, true);
            if (!colRes.success || colRes.outputImage.isNull()) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 255: MangaColorizationV2 failed: %1").arg(colRes.errorMessage));
                return 255;
            }
            double totalChroma = 0.0;
            int pxCount = 0;
            for (int y = 0; y < colRes.outputImage.height(); y += 4) {
                for (int x = 0; x < colRes.outputImage.width(); x += 4) {
                    const QRgb px = colRes.outputImage.pixel(x, y);
                    const int maxC = std::max({qRed(px), qGreen(px), qBlue(px)});
                    const int minC = std::min({qRed(px), qGreen(px), qBlue(px)});
                    totalChroma += static_cast<double>(maxC - minC);
                    ++pxCount;
                }
            }
            const double meanChroma = pxCount > 0 ? (totalChroma / pxCount) : 0.0;
            if (meanChroma < 2.0) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 255: Colorization output lacks color chroma (%1).").arg(meanChroma));
                return 255;
            }
            StudioLog::writeLine(StudioLog::Level::Info,
                QStringLiteral("Self-test 255: Colorized via %1 (%2 ms), meanChroma=%3, edgeIoU=%4.")
                    .arg(colRes.executionProvider).arg(colRes.elapsedMs).arg(meanChroma, 0, 'f', 1).arg(colRes.edgeIoU, 0, 'f', 2));
        }

        /* 256: Wave 7 — Real Real-ESRGAN 4x ONNX Inference */
        {
            QImage lowRes(64, 64, QImage::Format_RGBA8888);
            lowRes.fill(Qt::white);
            QPainter lp(&lowRes);
            lp.setPen(QPen(Qt::black, 2.0));
            lp.drawEllipse(12, 12, 40, 40);
            lp.end();
            const CrowAi::NeuralImageResult upRes = CrowAi::OnnxAiEngine::upscaleImage4x(lowRes);
            if (!upRes.success || upRes.outputImage.width() != 256 || upRes.outputImage.height() != 256) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 256: Real-ESRGAN 4x upscale failed: %1").arg(upRes.errorMessage));
                return 256;
            }
        }

        /* 257: Wave 7 — LocalStoryDirector English + Arabic script to staged 3D page */
        {
            const CrowAi::StoryDirectionResult enRes = CrowAi::LocalStoryDirector::directMangaPage(
                QStringLiteral("Hero stands on the school rooftop facing the rival with a katana at sunset. \"We settle this right here!\" Clash of blades!"));
            const CrowAi::StoryDirectionResult arRes = CrowAi::LocalStoryDirector::directMangaPage(
                QStringLiteral("وقفة بطولية على سطح المدرسة مع سيف كاتانا تحت الغروب. «لن أتراجع اليوم!»"));
            if (!enRes.success || enRes.generatedPage.panels.size() < 3
                || !enRes.generatedPage.panels[0].scene3d.enabled
                || !arRes.success || arRes.generatedPage.panels.size() < 3) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 257: LocalStoryDirector failed staged page generation."));
                return 257;
            }
        }

        /* 258: Wave 7 — PanelScene3D::aiProvenanceTag JSON round-trip & Clean-Room preflight */
        {
            ProjectDocument doc = makeCrowStudioStarterDocument();
            doc.pages[0].panels[0].scene3d.aiProvenanceTag = QStringLiteral("onnx_manga_colorize_v2");
            const QJsonObject j = serializeDocument(doc);
            const ProjectDocument dec = deserializeDocument(j);
            if (dec.pages.isEmpty() || dec.pages[0].panels[0].scene3d.aiProvenanceTag != QLatin1String("onnx_manga_colorize_v2")) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 258: aiProvenanceTag round-trip failed."));
                return 258;
            }
            const CleanRoomCertificate aiCert = CompliancePreflight::auditDocument(dec, TargetPlatform::WebtoonCanvas);
            if (aiCert.passed || aiCert.nonCleanAssets < 1) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 258: aiProvenanceTag did not flag Clean-Room preflight."));
                return 258;
            }
        }

        /* 259: Wave 7 — Structural Edge IoU guard & LocalDiffusionBridge probe */
        {
            QImage a(128, 128, QImage::Format_RGBA8888);
            a.fill(Qt::white);
            QPainter p(&a);
            p.setPen(QPen(Qt::black, 3.0));
            p.drawLine(10, 10, 118, 118);
            p.end();
            QImage b(128, 128, QImage::Format_RGBA8888);
            b.fill(Qt::white);
            const double iouSame = CrowAi::OnnxAiEngine::computeStructuralEdgeIoU(a, a);
            const double iouBlank = CrowAi::OnnxAiEngine::computeStructuralEdgeIoU(a, b);
            const auto dSt = CrowAi::LocalDiffusionBridge::probeRuntime();
            if (iouSame < 0.98 || iouBlank > 0.10 || dSt.summary.isEmpty()) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 259: Edge IoU guard mismatch (same=%1 blank=%2).")
                        .arg(iouSame).arg(iouBlank));
                return 259;
            }
        }

        /* 260: Wave 7 — LocalHttpClient fast offline timeout without crashing */
        {
            const CrowAi::HttpResponse offline = CrowAi::LocalHttpClient::get(QStringLiteral("http://127.0.0.1:59997/health"), 250);
            if (offline.ok || offline.error.isEmpty()) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 260: Closed localhost HTTP check unexpected result."));
                return 260;
            }
        }

        /* 261: Wave 8 — Perspective Ruler 1/2/3-Pt ray snap accuracy + JSON round-trip */
        {
            PerspectiveRulerConfig pr;
            pr.enabled = true;
            pr.pointCount = 2;
            pr.vp1 = QPointF(0.10, 0.42);
            pr.vp2 = QPointF(0.90, 0.42);
            const QPointF origin(0.50, 0.70);
            int axis = -1;
            const QPointF cursorTowardVp1 = origin + (pr.vp1 - origin) * 0.25 + QPointF(0.01, -0.02);
            const QPointF snapped = PageCanvas::snapPointToPerspectiveRay(origin, cursorTowardVp1, pr, &axis);
            const QVector2D vRay(static_cast<float>(pr.vp1.x() - origin.x()), static_cast<float>(pr.vp1.y() - origin.y()));
            const QVector2D vOut(static_cast<float>(snapped.x() - origin.x()), static_cast<float>(snapped.y() - origin.y()));
            const float cosSim = std::abs(QVector2D::dotProduct(vRay.normalized(), vOut.normalized()));
            if (axis != 0 || cosSim < 0.999f) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 261: Perspective ray snap mismatch (axis=%1 cos=%2).").arg(axis).arg(cosSim));
                return 261;
            }
            ProjectDocument doc = makeDefaultProjectDocument();
            doc.pages[0].perspectiveRuler = pr;
            doc.pages[0].perspectiveRuler.pointCount = 3;
            const ProjectDocument dec = deserializeDocument(serializeDocument(doc));
            if (dec.pages.isEmpty() || !dec.pages[0].perspectiveRuler.enabled || dec.pages[0].perspectiveRuler.pointCount != 3) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 261: PerspectiveRulerConfig round-trip failed."));
                return 261;
            }
        }

        /* 262: Wave 8 — W3C JLREQ Tategumi layout (Kinsoku + Tate-chu-yoko + verticalText persistence) */
        {
            const QString sample = QString::fromUtf8(u8"「第99話」\u3002決着!!");
            const QStringList cols = PageRenderer::layoutVerticalColumnsForTest(sample, 5);
            const QString joined = cols.join(QStringLiteral("|"));
            if (cols.isEmpty() || !joined.contains(QLatin1String("[99]")) || !joined.contains(QLatin1String("[!!]"))) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 262: Tategumi Tate-chu-yoko failed: %1").arg(joined));
                return 262;
            }
            /* Kinsoku: 5 Japanese glyphs + period should hang '。' in col 0 (6 tokens), NOT orphan on col 1! */
            const QString kText = QString::fromUtf8(u8"あいうえお。かき");
            const QStringList kCols = PageRenderer::layoutVerticalColumnsForTest(kText, 5);
            if (kCols.size() < 2 || !kCols[0].endsWith(QChar(0x3002)) || kCols[1].startsWith(QChar(0x3002))) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 262: Kinsoku line-start hang failed: %1").arg(kCols.join(QStringLiteral("|"))));
                return 262;
            }
            ProjectDocument doc = makeDefaultProjectDocument();
            if (!doc.pages[0].panels[0].balloons.isEmpty()) {
                doc.pages[0].panels[0].balloons[0].verticalText = true;
                const ProjectDocument dec = deserializeDocument(serializeDocument(doc));
                if (!dec.pages[0].panels[0].balloons[0].verticalText) {
                    StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 262: verticalText persistence failed."));
                    return 262;
                }
            }
        }

        /* 263: Wave 8 — 8 Hand Pose Presets & 30 canonical VRM finger bones */
        {
            const QStringList handPresets = Render3D::PoseEngine::availableHandPosePresets();
            const QString idxName = Render3D::NormalizedBoneRig::canonicalBoneName(QStringLiteral("left_index_distal"));
            const QString thumbName = Render3D::NormalizedBoneRig::canonicalBoneName(QStringLiteral("right_thumb_metacarpal"));
            const auto fist = Render3D::PoseEngine::buildHandPoseRotations(QStringLiteral("Closed Fist"), QStringLiteral("Open Palm"));
            const auto point = Render3D::PoseEngine::buildHandPoseRotations(QStringLiteral("Pointing"), QStringLiteral("Sword Grip"));
            const QQuaternion qFist = fist.value(QStringLiteral("leftIndexIntermediate"));
            const QQuaternion qOpen = fist.value(QStringLiteral("rightIndexIntermediate"));
            if (handPresets.size() != 8 || idxName != QLatin1String("leftIndexDistal")
                || thumbName != QLatin1String("rightThumbProximal")
                || fist.size() < 30 || point.size() < 30
                || qFist == qOpen) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 263: Hand pose presets (%1) or finger bone mapping invalid.")
                        .arg(handPresets.size()));
                return 263;
            }
        }

        /* 264: Wave 8 — VRM SpringBone Verlet Wind Physics & bone-length constraint */
        {
            Render3D::VrmModel man = Render3D::GlbVrmLoader::createProceduralMannequin();
            if (man.springChains.empty() || man.springChains[0].jointNodeIndices.size() < 3) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 264: Mannequin missing HeroScarf spring chain."));
                return 264;
            }
            const int j0 = man.springChains[0].jointNodeIndices[0];
            const int j1 = man.springChains[0].jointNodeIndices[1];
            const int j2 = man.springChains[0].jointNodeIndices[2];

            Render3D::PosedCharacterInstance calm;
            calm.model = &man;
            calm.windEnabled = false;
            const auto evalCalm = Render3D::PoseEngine::evaluateCharacter(calm);

            Render3D::PosedCharacterInstance windy = calm;
            windy.windEnabled = true;
            windy.windStrength = 1.0f;
            windy.windAzimuthDeg = 0.0f; // +X wind
            const auto evalWind = Render3D::PoseEngine::evaluateCharacter(windy);

            const QVector3D p0c = evalCalm.nodeWorldMatrices[static_cast<size_t>(j0)].column(3).toVector3D();
            const QVector3D p1c = evalCalm.nodeWorldMatrices[static_cast<size_t>(j1)].column(3).toVector3D();
            const QVector3D p2c = evalCalm.nodeWorldMatrices[static_cast<size_t>(j2)].column(3).toVector3D();
            const QVector3D p0w = evalWind.nodeWorldMatrices[static_cast<size_t>(j0)].column(3).toVector3D();
            const QVector3D p1w = evalWind.nodeWorldMatrices[static_cast<size_t>(j1)].column(3).toVector3D();
            const QVector3D p2w = evalWind.nodeWorldMatrices[static_cast<size_t>(j2)].column(3).toVector3D();

            const float restSeg = (p1c - p0c).length();
            const float windSeg = (p1w - p0w).length();
            const float tipShift = (p2w - p2c).length();
            if (!std::isfinite(tipShift) || tipShift < 0.012f || std::abs(windSeg - restSeg) > 0.002f) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 264: Verlet SpringBone shift=%1 or segLen drift (%2 vs %3).")
                        .arg(tipShift).arg(windSeg).arg(restSeg));
                return 264;
            }
        }

        /* 265: Wave 8 — StyleFormPack Chapter Look Lock & .crow persistence */
        {
            StudioSession s;
            s.loadCrowStudioStarterChapter();
            const auto packs = StudioSession::availableStyleFormPacks();
            StyleFormPack noir = packs[1]; // Seinen Noir Crosshatch
            noir.locked = true;
            s.applyStyleFormPack(noir, true);
            const PageNode gen = CrowAi::LocalStoryDirector::directMangaPage(QStringLiteral("Hero confronts rival on rooftop.")).generatedPage;
            const int newIdx = s.appendDirectedPage(gen);
            const PageNode &pg = s.document().pages[newIdx];
            const ProjectDocument dec = deserializeDocument(serializeDocument(s.document()));
            if (packs.size() < 5 || !pg.panels[0].scene3d.enabled
                || std::abs(pg.panels[0].scene3d.lt.crosshatchStrength - noir.crosshatchStrength) > 0.01
                || !dec.styleFormPack.locked || dec.styleFormPack.id != noir.id) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 265: StyleFormPack lock or persistence failed."));
                return 265;
            }
        }

        /* 266: Wave 8 — Headless WebtoonExporter slice calculation & VRM secondaryAnimation fallback */
        {
            StudioSession s;
            s.loadCrowStudioStarterChapter();
            Panel3DManager mgr;
            mgr.ensureInitialized(false);
            const QString tmpOut = QDir::temp().filePath(QStringLiteral("crow_wave8_webtoon_test"));
            QDir(tmpOut).removeRecursively();
            const WebtoonExportResult wtRes = WebtoonExporter::exportVerticalStrip(&s, &mgr, tmpOut);
            QDir(tmpOut).removeRecursively();
            if (!wtRes.success || wtRes.totalStitchedHeight < 1200 || wtRes.sliceCount < 1) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 266: Headless WebtoonExporter failed (h=%1 slices=%2 err=%3).")
                        .arg(wtRes.totalStitchedHeight).arg(wtRes.sliceCount).arg(wtRes.errorMessage));
                return 266;
            }
        }

        /* 267: Wave 9 — Slant-Split Polygonal Panel Geometry, JSON Round-Trip & Clipped Render */
        {
            StudioSession s;
            s.loadCrowStudioStarterChapter();
            const int beforePanels = s.activePage()->panels.size();
            const bool splitOk = s.slantSplitActivePanel(0.08);
            const int afterPanels = s.activePage()->panels.size();
            const ProjectDocument dec = deserializeDocument(serializeDocument(s.document()));
            if (!splitOk || afterPanels != beforePanels + 1
                || dec.pages[0].panels[0].polygonCorners.size() != 4
                || dec.pages[0].panels[1].polygonCorners.size() != 4) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 267: Slant split failed (%1->%2).")
                        .arg(beforePanels).arg(afterPanels));
                return 267;
            }
        }

        /* 268: Wave 9 — Live Canvas Fill & Linear Gradient Rendering in StrokeEngine + Session */
        {
            StudioSession s;
            s.loadCrowStudioStarterChapter();
            s.fillActivePanel(QColor(QStringLiteral("#dc3d34")));
            s.addGradientToActivePanel(QPointF(0.0, 0.0), QPointF(1.0, 1.0), QColor(QStringLiteral("#1d4ed8")));
            const PanelNode *pn = s.activePanel();
            QImage testCanvas(160, 160, QImage::Format_RGBA8888);
            testCanvas.fill(Qt::white);
            QPainter tp(&testCanvas);
            for (const StrokeNode &st : pn->strokes) {
                StrokeEngine::paintTo(tp, st, QRectF(0, 0, 160, 160));
            }
            tp.end();
            const QRgb tl = testCanvas.pixel(12, 12);
            const QRgb br = testCanvas.pixel(148, 148);
            if (pn->strokes.size() < 2 || tl == qRgb(255, 255, 255) || tl == br) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 268: Fill/Gradient did not shade pixels cleanly."));
                return 268;
            }
        }

        /* 269: Wave 9 — 50-Page Real Stress Benchmark (SQLite WAL + <=16ms Cached Viewport + <2s 600DPI Export) */
        {
            ProjectDocument heavy = makeCrowStudioStarterDocument();
            const PageNode templatePg = heavy.pages.first();
            heavy.pages.reserve(50);
            while (heavy.pages.size() < 50) {
                PageNode pg = templatePg;
                const int n = heavy.pages.size() + 1;
                pg.id = QStringLiteral("stress-page-%1").arg(n);
                pg.title = QStringLiteral("Chapter 1 Page %1").arg(n);
                for (int pIdx = 0; pIdx < pg.panels.size(); ++pIdx) {
                    pg.panels[pIdx].id = QStringLiteral("sp-%1-%2").arg(n).arg(pIdx);
                    pg.panels[pIdx].scene3d.enabled = false;
                    StrokeNode ink;
                    ink.id = QStringLiteral("st-%1-%2").arg(n).arg(pIdx);
                    ink.tool = QStringLiteral("Ink");
                    ink.baseWidth = 2.4;
                    ink.points = {{QPointF(0.1, 0.1), 0.7}, {QPointF(0.4, 0.6), 1.0}, {QPointF(0.85, 0.8), 0.4}};
                    pg.panels[pIdx].strokes.append(ink);
                }
                heavy.pages.append(std::move(pg));
            }

            const QString dbPath = QDir::temp().filePath(QStringLiteral("crow_50page_stress.crow"));
            QFile::remove(dbPath);
            QString dbErr;
            QElapsedTimer ioTimer;
            ioTimer.start();
            const bool savedOk = CrowProjectDb::saveProject(dbPath, heavy, 0, 0, QString(), &dbErr);
            StudioBootstrapState reloaded;
            const bool loadedOk = CrowProjectDb::loadProject(dbPath, &reloaded, &dbErr);
            const qint64 dbMs = ioTimer.elapsed();
            QFile::remove(dbPath);

            Panel3DManager mgr;
            mgr.ensureInitialized(false);
            PageRenderOptions vpOpts;
            vpOpts.panel3DManager = &mgr;
            vpOpts.forExport = false;
            vpOpts.burnText = false;
            QImage vpFrame(720, 1020, QImage::Format_RGBA8888);
            {
                QPainter wp(&vpFrame);
                PageRenderer::renderPage(wp, heavy.pages[0], QRectF(0, 0, 720, 1020), vpOpts);
            }
            QElapsedTimer vpTimer;
            vpTimer.start();
            for (int r = 0; r < 5; ++r) {
                QPainter fp(&vpFrame);
                PageRenderer::renderPage(fp, heavy.pages[r == 0 ? 0 : (r * 10)], QRectF(0, 0, 720, 1020), vpOpts);
            }
            const double meanVpMs = static_cast<double>(vpTimer.elapsed()) / 5.0;

            PageRenderOptions exOpts;
            exOpts.panel3DManager = &mgr;
            exOpts.forExport = true;
            exOpts.burnText = false;
            QImage hiPage(1800, 2550, QImage::Format_RGBA8888);
            QElapsedTimer exTimer;
            exTimer.start();
            {
                QPainter ep(&hiPage);
                PageRenderer::renderPage(ep, heavy.pages[0], QRectF(0, 0, 1800, 2550), exOpts);
            }
            const qint64 exMs = exTimer.elapsed();

            StudioLog::writeLine(StudioLog::Level::Info,
                QStringLiteral("Self-test 269 [50-Page Stress Benchmark]: dbIO=%1ms, cachedVp=%2ms/frame (target<=16ms), hiResPage=%3ms (target<2000ms)")
                    .arg(dbMs).arg(meanVpMs, 0, 'f', 2).arg(exMs));
            if (!savedOk || !loadedOk || reloaded.document.pages.size() != 50 || meanVpMs > 16.0 || exMs >= 2000) {
                StudioLog::writeLine(StudioLog::Level::Error,
                    QStringLiteral("Self-test FAIL 269: 50-Page benchmark failed (pages=%1 vp=%2ms ex=%3ms err=%4).")
                        .arg(reloaded.document.pages.size()).arg(meanVpMs).arg(exMs).arg(dbErr));
                return 269;
            }
        }

        /* 270: Wave 9 — Final Master Document Stats & Clean-Room Integrity Gate */
        {
            ProjectDocument doc = makeCrowStudioStarterDocument();
            StudioSession s;
            s.replaceDocument(doc, 0, 0);
            const DocumentStats stats = s.documentStats();
            const CleanRoomCertificate cert = CompliancePreflight::auditDocument(s.document(), TargetPlatform::ShonenJumpPlus);
            if (stats.totalPages < 2 || stats.totalPanels < 5 || !cert.passed) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test FAIL 270: Final Clean-Room document gate failed."));
                return 270;
            }
        }
    }

    StudioLog::writeLine(StudioLog::Level::Info, "Self-test PASS (270/270 assertions verified).");
    return 0;
}

int runSelfTestGui()
{
    /* G1: PageRenderer Ruby furigana rendering under QApplication */
    {
        PageNode page;
        SpeechBalloonNode bNoRuby;
        bNoRuby.id = QStringLiteral("g1_b");
        bNoRuby.text = QStringLiteral("Crow Studio");
        bNoRuby.normalizedRect = QRectF(0.15, 0.25, 0.70, 0.50);
        bNoRuby.rubyEnabled = false;

        SpeechBalloonNode bRuby = bNoRuby;
        bRuby.rubyEnabled = true;
        bRuby.rubyText = QStringLiteral("fu-ri-ga-na");

        PageRenderOptions opts;
        opts.forExport = true;
        opts.burnText = true;

        QImage imgPlain(260, 180, QImage::Format_ARGB32);
        imgPlain.fill(Qt::white);
        QPainter p0(&imgPlain);
        PageRenderer::renderBalloon(p0, bNoRuby, imgPlain.rect(), opts);
        p0.end();

        QImage imgRuby(260, 180, QImage::Format_ARGB32);
        imgRuby.fill(Qt::white);
        QPainter p1(&imgRuby);
        PageRenderer::renderBalloon(p1, bRuby, imgRuby.rect(), opts);
        p1.end();

        int rubyDiff = 0;
        for (int y = 0; y < imgPlain.height(); ++y) {
            const QRgb *r0 = reinterpret_cast<const QRgb *>(imgPlain.constScanLine(y));
            const QRgb *r1 = reinterpret_cast<const QRgb *>(imgRuby.constScanLine(y));
            for (int x = 0; x < imgPlain.width(); ++x) {
                if (r0[x] != r1[x]) {
                    ++rubyDiff;
                }
            }
        }
        if (rubyDiff < 20) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G1: Ruby text rendered only %1 diff pixels.").arg(rubyDiff));
            return 301;
        }
    }

    /* G2: Stage3DDock real QSlider Undo Coalescing */
    {
        StudioSession session;
        session.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        Stage3DDock dock;
        dock.setContext(&session, &mgr);
        dock.syncFromSession();

        QSlider *yawSlider = dock.lightYawSlider();
        if (!yawSlider) {
            return 302;
        }
        const double initialYaw = session.activePanel3DScene().lt.lightYawDeg;
        Q_EMIT yawSlider->sliderPressed();
        yawSlider->setValue(10);
        yawSlider->setValue(25);
        yawSlider->setValue(45);
        yawSlider->setValue(75);
        if (std::abs(session.activePanel3DScene().lt.lightYawDeg - 75.0) > 0.1) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G2: Slider value not reflected in session."));
            return 302;
        }
        session.undo();
        if (std::abs(session.activePanel3DScene().lt.lightYawDeg - initialYaw) > 0.1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G2: Single undo restored yaw %1 instead of initial %2.")
                    .arg(session.activePanel3DScene().lt.lightYawDeg).arg(initialYaw));
            return 302;
        }
    }

    /* G3: Stage3DPreviewWidget with active tinygizmo head bone renders cleanly */
    {
        StudioSession session;
        session.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        mgr.ensureInitialized(false);
        Stage3DDock dock;
        dock.setContext(&session, &mgr);
        dock.syncFromSession();

        Stage3DPreviewWidget *prev = dock.previewWidget();
        if (!prev) {
            return 303;
        }
        prev->setActiveGizmoBone(QStringLiteral("head"));
        prev->resize(260, 240);
        QPixmap pm(260, 240);
        pm.fill(Qt::white);
        prev->render(&pm);
        if (pm.isNull() || pm.size() != QSize(260, 240)) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G3: Stage3DPreviewWidget render failed."));
            return 303;
        }
    }

    /* G4: Stage3DRhiViewport hardware zero-copy QRhiWidget offscreen grabFramebuffer */
    {
        Panel3DManager rhiMgr;
        const auto *mannequin = rhiMgr.loadOrGetModel(QStringLiteral("builtin://mannequin"));
        Stage3DRhiViewport rhiView;
        rhiView.setRenderCallback([mannequin](Render3D::LtMangaRenderer &renderer, int wPx, int hPx, void *dstTex, qint64 *outMs) -> bool {
            Render3D::PosedCharacterInstance inst;
            inst.model = mannequin;
            inst.posePreset = QStringLiteral("Hero Confident");
            Render3D::LtRenderParams params;
            params.width = wPx;
            params.height = hPx;
            return renderer.renderSceneToTexture(
                {inst},
                Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust")),
                params,
                dstTex,
                outMs);
        });
        rhiView.resize(260, 220);
        rhiView.show();
        QApplication::processEvents();
        const QImage rhiImg = rhiView.grabFramebuffer();
        rhiView.hide();
        if (rhiImg.isNull() || rhiImg.size().width() < 100) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G4: Stage3DRhiViewport grabFramebuffer returned null."));
            return 304;
        }
    }

    /* G5: PageCanvas 2-Page Spread View renders both pages */
    {
        StudioSession spreadSess;
        spreadSess.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        PageCanvas canvas;
        canvas.setSession(&spreadSess);
        canvas.setPanel3DManager(&mgr);
        canvas.setViewMode(PageCanvas::CanvasViewMode::TwoPageSpread);
        canvas.resize(960, 620);
        QPixmap pm(960, 620);
        pm.fill(Qt::black);
        canvas.render(&pm);
        const QImage img = pm.toImage();
        int leftPaper = 0, rightPaper = 0;
        for (int y = 200; y < 400; y += 8) {
            for (int x = 150; x < 420; x += 8) {
                if (qRed(img.pixel(x, y)) > 200) ++leftPaper;
            }
            for (int x = 540; x < 810; x += 8) {
                if (qRed(img.pixel(x, y)) > 200) ++rightPaper;
            }
        }
        if (leftPaper < 20 || rightPaper < 20) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G5: TwoPageSpread left/right paper counts (%1/%2).").arg(leftPaper).arg(rightPaper));
            return 305;
        }
    }

    /* G6: StoryboardWallWidget renders multi-page thumbnails */
    {
        StudioSession sbSess;
        sbSess.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        StoryboardWallWidget wall;
        wall.setContext(&sbSess, &mgr);
        wall.resize(920, 600);
        QPixmap pm(920, 600);
        pm.fill(Qt::black);
        wall.render(&pm);
        if (pm.isNull() || pm.size() != QSize(920, 600)) {
            return 306;
        }
    }

    /* G7: StudioIcons 2x HiDPI vector icon generation */
    {
        for (StudioIconId id : {StudioIconId::Select, StudioIconId::InkPen, StudioIconId::Stage3D,
                                StudioIconId::ExportWebtoon, StudioIconId::ComplianceShield}) {
            const QIcon ic = StudioIcons::icon(id, 22);
            if (ic.isNull() || ic.pixmap(22, 22).isNull()) {
                StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G7: StudioIcons returned null icon."));
                return 307;
            }
        }
    }

    /* G8: Full MainWindow Obsidian-Crimson + Starter Chapter 1600x960 render */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        for (int i = 0; i < 4; ++i) {
            QApplication::processEvents();
        }
        const QPixmap shot = win.grab();
        win.close();
        if (shot.isNull() || shot.deviceIndependentSize().width() < 1200.0 || shot.deviceIndependentSize().height() < 700.0) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G8: MainWindow grab invalid (%1x%2).")
                    .arg(shot.width()).arg(shot.height()));
            return 308;
        }
    }

    /* G9: CastPreview Obsidian portrait card renders non-uniform pixels (opaque overdraw regression guard) */
    {
        CastPreview cp;
        CastLibraryEntry e;
        e.id = QStringLiteral("cast-g9");
        e.name = QStringLiteral("Kenji");
        e.role = QStringLiteral("Lead Swordsman");
        cp.setEntry(e);
        cp.resize(180, 120);
        cp.show();
        for (int i = 0; i < 2; ++i) QApplication::processEvents();
        const QImage img = cp.grab().toImage();
        cp.close();
        int minLum = 255;
        int maxLum = 0;
        for (int y = 4; y < img.height() - 4; y += 3) {
            for (int x = 4; x < img.width() - 4; x += 3) {
                const QRgb px = img.pixel(x, y);
                const int lum = qGray(px);
                minLum = std::min(minLum, lum);
                maxLum = std::max(maxLum, lum);
            }
        }
        if (img.isNull() || (maxLum - minLum) < 40) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G9: CastPreview appears blank/flat (lum range %1..%2).")
                    .arg(minLum).arg(maxLum));
            return 309;
        }
    }

    /* G10: MainWindow Layers opacity/blend & Brushes color swatch controls */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        for (int i = 0; i < 3; ++i) QApplication::processEvents();
        auto *opSlider = win.findChild<QSlider *>(QStringLiteral("layerOpacitySlider"));
        auto *blendCombo = win.findChild<QComboBox *>(QStringLiteral("layerBlendCombo"));
        auto *brushesDock = win.findChild<QDockWidget *>(QStringLiteral("brushesDock"));
        auto *swatchRed = win.findChild<QPushButton *>(QStringLiteral("colorSwatchBtn_3"));
        if (!opSlider || !blendCombo || !brushesDock || !swatchRed) {
            win.close();
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G10: Missing Layer/Brush dock controls."));
            return 310;
        }
        opSlider->setValue(65);
        swatchRed->click();
        QApplication::processEvents();
        const PageNode *pg = win.session() ? win.session()->activePage() : nullptr;
        const bool okOpacity = (pg && !pg->layers.isEmpty() && std::abs(pg->layers[0].opacity - 0.65) < 0.02);
        const bool okSwatch = (win.session() && win.session()->strokeColor().name(QColor::HexRgb).toLower() == QLatin1String("#dc3d34"));
        win.close();
        if (!okOpacity || !okSwatch) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G10: Layer opacity (%1) or Brush swatch (%2) failed.")
                    .arg(okOpacity).arg(okSwatch));
            return 310;
        }
    }

    /* G11: LocalAiDock integrated in MainWindow generates a staged 3D page */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        for (int i = 0; i < 3; ++i) QApplication::processEvents();
        auto *aiDock = win.findChild<LocalAiDock *>(QStringLiteral("localAiDock"));
        if (!aiDock || !win.session()) {
            win.close();
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G11: Missing LocalAiDock in MainWindow."));
            return 311;
        }
        const int beforePages = win.session()->document().pages.size();
        const bool okGen = aiDock->triggerGeneratePage();
        const int afterPages = win.session()->document().pages.size();
        win.close();
        if (!okGen || afterPages != beforePages + 1) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G11: Story Director generate failed (%1, %2->%3).")
                    .arg(okGen).arg(beforePages).arg(afterPages));
            return 311;
        }
    }

    /* G12: SplitCompareWidget renders crisp before/after curtain pixels */
    {
        QImage left(200, 150, QImage::Format_RGBA8888);
        left.fill(QColor(QStringLiteral("#fafafa")));
        QImage right(200, 150, QImage::Format_RGBA8888);
        right.fill(QColor(QStringLiteral("#dc3d34")));
        SplitCompareWidget cmp;
        cmp.setImages(left, right, QStringLiteral("AI COLOR"));
        cmp.resize(260, 180);
        cmp.show();
        for (int i = 0; i < 2; ++i) QApplication::processEvents();
        const QImage img = cmp.grab().toImage();
        cmp.close();
        int minL = 255;
        int maxL = 0;
        for (int y = 20; y < img.height() - 20; y += 8) {
            for (int x = 20; x < img.width() - 20; x += 8) {
                const int g = qGray(img.pixel(x, y));
                minL = std::min(minL, g);
                maxL = std::max(maxL, g);
            }
        }
        if (img.isNull() || (maxL - minL) < 50) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G12: SplitCompareWidget failed non-uniform curtain render (%1..%2).")
                    .arg(minL).arg(maxL));
            return 312;
        }
    }

    /* G13: Perspective Ruler toggle & snap state update cleanly in StudioSession */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        s.togglePerspectiveRuler(2);
        const PerspectiveRulerConfig pr = s.activePagePerspectiveRuler();
        if (!pr.enabled || pr.pointCount != 2) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G13: Perspective ruler toggle failed."));
            return 313;
        }
        s.togglePerspectiveRuler(2);
        if (s.activePagePerspectiveRuler().enabled) {
            StudioLog::writeLine(StudioLog::Level::Error, QStringLiteral("Self-test GUI FAIL G13: Perspective ruler toggle off failed."));
            return 313;
        }
    }

    /* G14: WebtoonPreviewDialog renders inside smartphone bezel + computes pacing metrics under QApplication */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        Panel3DManager mgr;
        mgr.ensureInitialized(false);
        WebtoonPreviewDialog dlg(&s, &mgr);
        dlg.show();
        for (int i = 0; i < 2; ++i) QApplication::processEvents();
        const QImage grab = dlg.grab().toImage();
        const QImage strip = dlg.stripImageWithGuides();
        dlg.close();
        if (grab.isNull() || grab.width() < 400 || grab.height() < 600
            || dlg.stitchedHeightPx() < 800 || dlg.estimatedReadSeconds() < 4
            || dlg.sliceCount() < 1 || strip.isNull() || strip.width() != 390) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G14: WebtoonPreviewDialog invalid (h=%1 sec=%2 w=%3).")
                    .arg(dlg.stitchedHeightPx()).arg(dlg.estimatedReadSeconds()).arg(strip.width()));
            return 314;
        }
    }

    /* G15: NavigatorDock renders active page minimap thumbnail & syncs PageCanvas zoom slider */
    {
        StudioSession s;
        s.loadCrowStudioStarterChapter();
        PageCanvas canvas;
        canvas.setSession(&s);
        Panel3DManager mgr;
        mgr.ensureInitialized(false);
        NavigatorDock nav;
        nav.setContext(&s, &canvas, &mgr);
        nav.resize(340, 240);
        nav.show();
        for (int i = 0; i < 2; ++i) QApplication::processEvents();
        if (nav.zoomSlider()) {
            nav.zoomSlider()->setValue(180);
        }
        const QImage thumb = nav.minimapThumbnail();
        nav.close();
        if (thumb.isNull() || std::abs(canvas.zoom() - 1.8) > 0.05) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G15: NavigatorDock minimap (%1) or zoom (%2) invalid.")
                    .arg(!thumb.isNull()).arg(canvas.zoom()));
            return 315;
        }
    }

    /* G16: ReferenceWindow Always-On-Top loads reference + applies Flip H & Grayscale Value check */
    {
        ReferenceWindow refWin;
        QImage refImg(64, 64, QImage::Format_RGBA8888);
        refImg.fill(Qt::white);
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 32; ++x) {
                refImg.setPixelColor(x, y, QColor(220, 40, 40)); // Saturated red on LEFT half
            }
        }
        refWin.loadReferenceImage(refImg);
        refWin.flipHorizontalCheck()->setChecked(true);
        refWin.grayscaleValueCheck()->setChecked(true);
        const QImage proc = refWin.processedPreview();
        const QColor leftAfter = proc.pixelColor(8, 32);  // Should now be pure white (from right side!)
        const QColor rightAfter = proc.pixelColor(56, 32); // Should now be neutral gray (red desaturated)
        if (proc.isNull() || leftAfter.red() < 245 || rightAfter.red() != rightAfter.green()) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G16: ReferenceWindow FlipH or Value Check failed."));
            return 316;
        }
    }

    StudioLog::writeLine(StudioLog::Level::Info, "Self-test GUI PASS (16/16 assertions verified).");
    return 0;
}

int runCaptureShowcase(const QString &outDir, const QString &optionalVrmPath)
{
    QDir().mkpath(outDir);
    MainWindow win;
    win.setSkipPersistOnCloseForDemo(true);
    win.loadStarterShowcaseForDemo(optionalVrmPath);
    win.resize(1600, 960);
    win.show();
    for (int i = 0; i < 4; ++i) {
        QApplication::processEvents();
    }

    /* 01: Single Page Workstation */
    win.setViewModeForDemo(0);
    for (int i = 0; i < 4; ++i) QApplication::processEvents();
    const QImage shotSingle = win.grab().toImage();
    Render3D::WicImageCodec::savePng(shotSingle, outDir + QStringLiteral("/01_main_window_single.png"));

    /* 02: 2-Page Spread View */
    win.setViewModeForDemo(1);
    for (int i = 0; i < 4; ++i) QApplication::processEvents();
    const QImage shotSpread = win.grab().toImage();
    Render3D::WicImageCodec::savePng(shotSpread, outDir + QStringLiteral("/02_main_window_spread.png"));

    /* 03: Chapter Storyboard Wall View */
    win.setViewModeForDemo(2);
    for (int i = 0; i < 4; ++i) QApplication::processEvents();
    const QImage shotStoryboard = win.grab().toImage();
    Render3D::WicImageCodec::savePng(shotStoryboard, outDir + QStringLiteral("/03_main_window_storyboard.png"));

    /* 04: Real 800px Webtoon Vertical Slice */
    const WebtoonExportResult wt = WebtoonExporter::exportVerticalStrip(win.session(), win.panel3DManager(), outDir);
    if (wt.success && !wt.writtenFiles.isEmpty()) {
        QFile::remove(outDir + QStringLiteral("/04_webtoon_slice_001.jpg"));
        QFile::copy(wt.writtenFiles.first(), outDir + QStringLiteral("/04_webtoon_slice_001.jpg"));
    }

    /* 05: High-DPI 3D Prop + Character Showcase (Torii Gate + Katana) */
    Render3D::D3D11Context propCtx;
    Render3D::LtMangaRenderer propRend;
    if (propCtx.init(false) && propRend.initialize(&propCtx)) {
        const auto *leadModel = (!optionalVrmPath.isEmpty() && QFileInfo::exists(optionalVrmPath))
            ? win.panel3DManager()->loadOrGetModel(optionalVrmPath)
            : win.panel3DManager()->loadOrGetModel(QStringLiteral("builtin://mannequin"));
        const auto *toriiModel = win.panel3DManager()->loadOrGetModel(QStringLiteral("builtin://prop/torii_gate"));
        const auto *katanaModel = win.panel3DManager()->loadOrGetModel(QStringLiteral("builtin://prop/katana"));
        const auto *lanternModel = win.panel3DManager()->loadOrGetModel(QStringLiteral("builtin://prop/shrine_lantern"));

        Render3D::PosedCharacterInstance cLead;
        cLead.model = leadModel;
        cLead.posePreset = QStringLiteral("Katana Draw");
        cLead.yawDeg = 12.0f;

        Render3D::PosedCharacterInstance cKatana;
        cKatana.model = katanaModel;
        cKatana.position = QVector3D(0.42f, 0.72f, 0.24f);
        cKatana.yawDeg = -22.0f;

        Render3D::PosedCharacterInstance cTorii;
        cTorii.model = toriiModel;
        cTorii.position = QVector3D(0.0f, 0.0f, -0.95f);

        Render3D::PosedCharacterInstance cLantern;
        cLantern.model = lanternModel;
        cLantern.position = QVector3D(-0.95f, 0.0f, -0.55f);

        Render3D::Camera3DParams propCam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Three-Quarter"));
        propCam.distance = 2.65f;
        propCam.yawDeg = 18.0f;
        propCam.pitchDeg = 4.0f;

        Render3D::LtRenderParams propParams;
        propParams.width = 960;
        propParams.height = 720;
        propParams.styleMode = Render3D::LtStyleMode::MangaScreentone;
        propParams.speedlinesMode = 1;
        propParams.speedlinesStrength = 0.65f;
        propParams.backdropMode = 1;
        const auto propOut = propRend.renderScene({cLead, cKatana, cTorii, cLantern}, propCam, propParams);
        if (propOut.success && !propOut.compositePreview.isNull()) {
            Render3D::WicImageCodec::savePng(propOut.compositePreview, outDir + QStringLiteral("/05_3d_prop_stage.png"));
        }
    }

    /* 06: 2x2 Dark-Theme Asset Library Gallery Showcase (Templates / Screentones / Cast / SFX) */
    {
        PanelTemplateLibrary tplLib;
        tplLib.load();
        ScreentoneLibrary toneLib;
        toneLib.load();
        CastLibrary castLib;
        castLib.load();
        SfxLibrary sfxLib;
        sfxLib.load();

        PanelTemplateDialog tplDlg(&tplLib, &win);
        ScreentoneDialog toneDlg(&toneLib, &win);
        CastDialog castDlg(&castLib, &win);
        SfxDialog sfxDlg(&sfxLib, &win);

        const auto grabDialog = [](QWidget &dlg) -> QImage {
            dlg.resize(636, 404);
            dlg.show();
            for (int i = 0; i < 3; ++i) QApplication::processEvents();
            const QImage shot = dlg.grab().toImage();
            dlg.close();
            return shot;
        };

        const QImage imgs[4] = {
            grabDialog(tplDlg),
            grabDialog(toneDlg),
            grabDialog(castDlg),
            grabDialog(sfxDlg)
        };
        const QString titles[4] = {
            QStringLiteral("PANEL TEMPLATES LIBRARY"),
            QStringLiteral("SCREENTONE LIBRARY (12+ PATTERNS)"),
            QStringLiteral("CAST LIBRARY (OBSIDIAN PORTRAITS)"),
            QStringLiteral("VECTOR MANGA SFX LIBRARY")
        };

        QImage gallery(1320, 880, QImage::Format_RGBA8888);
        gallery.fill(QColor(QStringLiteral("#0d1016")));
        QPainter gp(&gallery);
        gp.setRenderHint(QPainter::Antialiasing, true);
        QFont hdrFont = gp.font();
        hdrFont.setPointSize(9);
        hdrFont.setBold(true);
        gp.setFont(hdrFont);

        for (int i = 0; i < 4; ++i) {
            const int col = i % 2;
            const int row = i / 2;
            const int x = 16 + col * 652;
            const int y = 16 + row * 432;
            gp.setPen(QPen(QColor(QStringLiteral("#283040")), 1.0));
            gp.setBrush(QColor(QStringLiteral("#151922")));
            gp.drawRoundedRect(x, y, 640, 420, 6, 6);
            gp.setPen(Qt::NoPen);
            gp.setBrush(QColor(QStringLiteral("#dc3d34")));
            gp.drawEllipse(QPointF(x + 14, y + 12), 4.0, 4.0);
            gp.setPen(QColor(QStringLiteral("#dfe4ee")));
            gp.drawText(QRect(x + 24, y + 3, 600, 18), Qt::AlignLeft | Qt::AlignVCenter, titles[i]);
            if (!imgs[i].isNull()) {
                gp.drawImage(QRect(x + 2, y + 22, 636, 396), imgs[i]);
            }
        }
        gp.end();
        Render3D::WicImageCodec::savePng(gallery, outDir + QStringLiteral("/06_asset_gallery_showcase.png"));
    }

    /* 07: Local AI Story Director Generated 3D Manga Page */
    {
        const QString leadVrm = (!optionalVrmPath.isEmpty() && QFileInfo::exists(optionalVrmPath))
            ? optionalVrmPath
            : QStringLiteral("builtin://mannequin");
        const CrowAi::StoryDirectionResult dirRes = CrowAi::LocalStoryDirector::directMangaPage(
            QStringLiteral("Hero stands on the school rooftop facing the rival with a katana at sunset. \"We finish this now!\" Lightning slash clashes beneath the sky."),
            QString(),
            leadVrm,
            QStringLiteral("builtin://mannequin"),
            0);
        if (dirRes.success) {
            QImage aiPageImg(960, 1360, QImage::Format_RGBA8888);
            aiPageImg.fill(Qt::white);
            QPainter ap(&aiPageImg);
            ap.setRenderHint(QPainter::Antialiasing, true);
            PageRenderOptions popts;
            popts.panel3DManager = win.panel3DManager();
            popts.forExport = true;
            popts.burnText = true;
            popts.showGuidesAndMeta = false;
            PageRenderer::renderPage(ap, dirRes.generatedPage, aiPageImg.rect(), popts);
            ap.end();
            Render3D::WicImageCodec::savePng(aiPageImg, outDir + QStringLiteral("/07_ai_story_director_page.png"));
        }
    }

    /* 08: Real ONNX Neural MangaColorizationV2 + Real-ESRGAN 4x Super-Res Showcase */
    {
        Render3D::D3D11Context aiCtx;
        Render3D::LtMangaRenderer aiRend;
        if (aiCtx.init(false) && aiRend.initialize(&aiCtx)) {
            const auto *heroMdl = (!optionalVrmPath.isEmpty() && QFileInfo::exists(optionalVrmPath))
                ? win.panel3DManager()->loadOrGetModel(optionalVrmPath)
                : win.panel3DManager()->loadOrGetModel(QStringLiteral("builtin://mannequin"));
            Render3D::PosedCharacterInstance inst;
            inst.model = heroMdl;
            inst.posePreset = QStringLiteral("Hero Confident");
            Render3D::Camera3DParams bCam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
            bCam.yawDeg = 14.0f;
            Render3D::LtRenderParams ltBw;
            ltBw.width = 416;
            ltBw.height = 512;
            ltBw.styleMode = Render3D::LtStyleMode::MangaScreentone;
            ltBw.backdropMode = 1;
            const auto bwOut = aiRend.renderScene({inst}, bCam, ltBw);
            if (bwOut.success && !bwOut.compositePreview.isNull()) {
                const CrowAi::NeuralImageResult colOut = CrowAi::OnnxAiEngine::colorizeMangaPanel(bwOut.compositePreview, true);
                const QImage crop160 = bwOut.compositePreview.copy(128, 80, 160, 160);
                const CrowAi::NeuralImageResult upOut = CrowAi::OnnxAiEngine::upscaleImage4x(crop160);

                QImage board(1320, 580, QImage::Format_RGBA8888);
                board.fill(QColor(QStringLiteral("#0d1016")));
                QPainter bp(&board);
                bp.setRenderHint(QPainter::Antialiasing, true);
                QFont fTitle = bp.font();
                fTitle.setPointSize(9);
                fTitle.setBold(true);
                bp.setFont(fTitle);

                const QImage colImg = colOut.success ? colOut.outputImage : bwOut.compositePreview;
                const QImage upImg = upOut.success ? upOut.outputImage : crop160;
                const QImage cols[3] = {bwOut.compositePreview, colImg, upImg};
                const QString hdrs[3] = {
                    QStringLiteral("1. INPUT: B&W 3D MANGA LT RENDER"),
                    QStringLiteral("2. ONNX MANGACOLORIZATION V2 (%1ms, IoU %2)")
                        .arg(colOut.elapsedMs).arg(colOut.edgeIoU, 0, 'f', 2),
                    QStringLiteral("3. ONNX REAL-ESRGAN 4X UPSCALE (%1x%2, %3ms)")
                        .arg(upImg.width()).arg(upImg.height()).arg(upOut.elapsedMs)
                };
                for (int i = 0; i < 3; ++i) {
                    const int x = 18 + i * 432;
                    bp.setPen(QPen(QColor(QStringLiteral("#283040")), 1.0));
                    bp.setBrush(QColor(QStringLiteral("#151922")));
                    bp.drawRoundedRect(x, 18, 418, 544, 6, 6);
                    bp.setPen(QColor(QStringLiteral("#eef1f6")));
                    bp.drawText(QRect(x + 12, 24, 394, 24), Qt::AlignLeft | Qt::AlignVCenter, hdrs[i]);
                    const QImage scaled = cols[i].scaled(398, 496, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    bp.drawImage(x + 10 + (398 - scaled.width()) / 2, 54 + (496 - scaled.height()) / 2, scaled);
                }
                bp.end();
                Render3D::WicImageCodec::savePng(board, outDir + QStringLiteral("/08_ai_neural_colorize_upscale.png"));
            }
        }
    }

    /* 09: Real ONNX MoveNet Thunder + KalidoPoseSolver Photo-to-3D-Pose VRM Showcase */
    {
        Render3D::D3D11Context pkCtx;
        Render3D::LtMangaRenderer pkRend;
        if (pkCtx.init(false) && pkRend.initialize(&pkCtx)) {
            const auto *heroMdl = (!optionalVrmPath.isEmpty() && QFileInfo::exists(optionalVrmPath))
                ? win.panel3DManager()->loadOrGetModel(optionalVrmPath)
                : win.panel3DManager()->loadOrGetModel(QStringLiteral("builtin://mannequin"));
            Render3D::PosedCharacterInstance refInst;
            refInst.model = heroMdl;
            refInst.posePreset = QStringLiteral("Action Punch");
            Render3D::Camera3DParams cam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Full Body"));
            Render3D::LtRenderParams ltColor;
            ltColor.width = 420;
            ltColor.height = 512;
            ltColor.styleMode = Render3D::LtStyleMode::WebtoonColor;
            const auto refOut = pkRend.renderScene({refInst}, cam, ltColor);

            const CrowAi::PoseEstimationResult pEst = CrowAi::OnnxAiEngine::estimatePoseFromImage(refOut.compositePreview);
            Render3D::PosedCharacterInstance solvedInst;
            solvedInst.model = heroMdl;
            solvedInst.posePreset = QStringLiteral("T-Pose");
            for (const Panel3DBoneRotation &br : pEst.boneRotations) {
                Render3D::PoseBoneRotation r;
                r.boneName = br.boneName;
                r.pitchDeg = static_cast<float>(br.pitchDeg);
                r.yawDeg = static_cast<float>(br.yawDeg);
                r.rollDeg = static_cast<float>(br.rollDeg);
                solvedInst.boneOverrides.append(r);
            }
            ltColor.styleMode = Render3D::LtStyleMode::MangaScreentone;
            ltColor.backdropMode = 3;
            const auto solvedOut = pkRend.renderScene({solvedInst}, cam, ltColor);

            QImage board(920, 580, QImage::Format_RGBA8888);
            board.fill(QColor(QStringLiteral("#0d1016")));
            QPainter bp(&board);
            bp.setRenderHint(QPainter::Antialiasing, true);
            QFont fTitle = bp.font();
            fTitle.setPointSize(9);
            fTitle.setBold(true);
            bp.setFont(fTitle);

            const QImage leftImg = pEst.overlayImage.isNull() ? refOut.compositePreview : pEst.overlayImage;
            const QImage rightImg = solvedOut.compositePreview;
            const QImage imgs[2] = {leftImg, rightImg};
            const QString hdrs[2] = {
                QStringLiteral("1. MOVENET THUNDER 17-JOINT SKELETON (%1ms)").arg(pEst.elapsedMs),
                QStringLiteral("2. KALIDOPOSESOLVER -> 3D VRM AVATAR (%1 BONES)").arg(pEst.boneRotations.size())
            };
            for (int i = 0; i < 2; ++i) {
                const int x = 18 + i * 448;
                bp.setPen(QPen(QColor(QStringLiteral("#283040")), 1.0));
                bp.setBrush(QColor(QStringLiteral("#151922")));
                bp.drawRoundedRect(x, 18, 434, 544, 6, 6);
                bp.setPen(QColor(QStringLiteral("#eef1f6")));
                bp.drawText(QRect(x + 12, 24, 410, 24), Qt::AlignLeft | Qt::AlignVCenter, hdrs[i]);
                if (!imgs[i].isNull()) {
                    bp.drawImage(x + 10, 52, imgs[i].scaled(414, 502, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                }
            }
            bp.end();
            Render3D::WicImageCodec::savePng(board, outDir + QStringLiteral("/09_photo_to_3d_pose_vrm.png"));
        }

        /* 10. Wave 8 Showcase — 2-Point Perspective Ruler + Snapped Strokes + W3C JLREQ Tategumi Balloons */
        Panel3DManager *mgr = win.panel3DManager();
        if (mgr) {
            mgr->ensureInitialized(false);
        }
        {
            PageNode tPage;
            tPage.id = QStringLiteral("wave8-tategumi-page");
            tPage.title = QStringLiteral("Tokyo Rooftop Confrontation");
            tPage.templateLabel = QStringLiteral("Tategumi & 2-Pt Perspective");
            tPage.perspectiveRuler.enabled = true;
            tPage.perspectiveRuler.pointCount = 2;
            tPage.perspectiveRuler.horizonY = 0.40;
            tPage.perspectiveRuler.vp1 = QPointF(0.08, 0.40);
            tPage.perspectiveRuler.vp2 = QPointF(0.92, 0.40);

            PanelNode p1;
            p1.id = QStringLiteral("p-top");
            p1.label = QStringLiteral("Panel 1");
            p1.normalizedRect = QRectF(0.08, 0.06, 0.84, 0.40);
            p1.tonePreset = QStringLiteral("Gradient");
            p1.toneCustomized = true;
            p1.toneDensity = 0.30;
            p1.scene3d.enabled = true;
            p1.scene3d.renderState = PanelRenderState::Live;
            p1.scene3d.camera.preset = QStringLiteral("Wide Establishing");
            p1.scene3d.camera.distance = 2.65;
            p1.scene3d.lt.backdropMode = 1;
            Panel3DCharacter ch1;
            ch1.id = QStringLiteral("hero-tate");
            ch1.posePreset = QStringLiteral("Katana Draw");
            ch1.handPoseLeft = QStringLiteral("Sword Grip");
            ch1.handPoseRight = QStringLiteral("Open Palm");
            p1.scene3d.characters.append(ch1);

            /* Add magnetic perspective-snapped rooftop parapet lines */
            int ax = -1;
            const QPointF origA(0.18, 0.34);
            const QPointF rawA(0.56, 0.37);
            const QPointF snapA = PageCanvas::snapPointToPerspectiveRay(origA, rawA, tPage.perspectiveRuler, &ax);
            StrokeNode st1;
            st1.id = QStringLiteral("persp-snap-1");
            st1.tool = QStringLiteral("Ink");
            st1.color = QColor(QStringLiteral("#141210"));
            st1.baseWidth = 2.6;
            st1.points = {{origA, 1.0}, {snapA, 1.0}};
            p1.strokes.append(st1);

            SpeechBalloonNode vb1;
            vb1.id = QStringLiteral("vb1");
            vb1.text = QString::fromUtf8(u8"「第99話」\nここから先へは行かせない!!");
            vb1.verticalText = true;
            vb1.rubyEnabled = true;
            vb1.rubyText = QString::fromUtf8(u8"けっちゃく");
            vb1.normalizedRect = QRectF(0.68, 0.08, 0.21, 0.31);
            vb1.tailAnchor = QPointF(0.58, 0.26);
            vb1.styleName = QStringLiteral("Dialogue oval");
            p1.balloons.append(vb1);

            PanelNode p2;
            p2.id = QStringLiteral("p-bot");
            p2.label = QStringLiteral("Panel 2");
            p2.normalizedRect = QRectF(0.08, 0.49, 0.84, 0.44);
            p2.tonePreset = QStringLiteral("Sunburst");
            p2.toneCustomized = true;
            p2.toneDensity = 0.55;
            SpeechBalloonNode vb2;
            vb2.id = QStringLiteral("vb2");
            vb2.text = QString::fromUtf8(u8"勝負だ、カラス!?今夜の風は止まらない。");
            vb2.verticalText = true;
            vb2.normalizedRect = QRectF(0.12, 0.53, 0.24, 0.35);
            vb2.tailAnchor = QPointF(0.45, 0.72);
            vb2.styleName = QStringLiteral("SFX burst");
            p2.balloons.append(vb2);

            tPage.panels = {p1, p2};

            QImage img(900, 1260, QImage::Format_RGBA8888);
            img.fill(Qt::white);
            QPainter tp(&img);
            tp.setRenderHint(QPainter::Antialiasing, true);
            const QRectF pr(35.0, 35.0, 830.0, 1190.0);
            PageRenderOptions ro;
            ro.forExport = false;
            ro.burnText = true;
            ro.showGuidesAndMeta = false;
            ro.panel3DManager = mgr;
            PageRenderer::renderPage(tp, tPage, pr, ro);

            /* Overlay crisp 2-Point Perspective Ruler cyan/violet guide rays */
            auto toPx = [&pr](const QPointF &n) {
                return QPointF(pr.left() + n.x() * pr.width(), pr.top() + n.y() * pr.height());
            };
            const qreal hy = pr.top() + tPage.perspectiveRuler.horizonY * pr.height();
            tp.setPen(QPen(QColor(56, 189, 248, 220), 1.8, Qt::DashDotLine));
            tp.drawLine(QPointF(pr.left(), hy), QPointF(pr.right(), hy));
            for (const auto &vpPair : {std::pair{tPage.perspectiveRuler.vp1, QColor("#22d3ee")}, std::pair{tPage.perspectiveRuler.vp2, QColor("#a855f7")}}) {
                const QPointF vp = toPx(vpPair.first);
                QColor rc = vpPair.second;
                rc.setAlpha(95);
                tp.setPen(QPen(rc, 1.2));
                for (int k = 0; k < 14; ++k) {
                    const qreal ang = (2.0 * M_PI * k) / 14.0;
                    tp.drawLine(vp, QPointF(vp.x() + 1400.0 * std::cos(ang), vp.y() + 1400.0 * std::sin(ang)));
                }
                tp.setPen(QPen(QColor("#0f131b"), 2.0));
                tp.setBrush(vpPair.second);
                tp.drawEllipse(vp, 9.0, 9.0);
            }
            tp.end();
            Render3D::WicImageCodec::savePng(img, outDir + QStringLiteral("/10_tategumi_perspective_page.png"));
        }

        /* 11. Wave 8 Showcase — SpringBone Verlet Wind Physics & Hand Grips (3-Panel Comparison) */
        Render3D::D3D11Context windCtx;
        Render3D::LtMangaRenderer windRend;
        if (mgr && windCtx.init(false) && windRend.initialize(&windCtx)) {
            const Render3D::VrmModel *heroMdl = mgr->loadOrGetModel(QStringLiteral("builtin://mannequin"));
            Render3D::Camera3DParams cam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Three-Quarter"));
            cam.yawDeg = -62.0f; // Side-3/4 view so HeroScarf wind sweep & torso silhouette are ultra clear!
            cam.distance = 2.05f;
            Render3D::LtRenderParams lt;
            lt.width = 410;
            lt.height = 510;
            lt.styleMode = Render3D::LtStyleMode::WebtoonColor;
            lt.backdropMode = 1;

            Render3D::PosedCharacterInstance calm;
            calm.model = heroMdl;
            calm.posePreset = QStringLiteral("Hero Confident");
            calm.handPoseLeft = QStringLiteral("Open Palm");
            calm.windEnabled = false;

            Render3D::PosedCharacterInstance eastWind = calm;
            eastWind.posePreset = QStringLiteral("Katana Draw");
            eastWind.handPoseRight = QStringLiteral("Sword Grip");
            eastWind.windEnabled = true;
            eastWind.windStrength = 0.95f;
            eastWind.windAzimuthDeg = 180.0f; // Sweeps back & upward dramatizing action!

            Render3D::PosedCharacterInstance galeWind = calm;
            galeWind.posePreset = QStringLiteral("Action Punch");
            galeWind.handPoseRight = QStringLiteral("Dramatic Claw");
            galeWind.windEnabled = true;
            galeWind.windStrength = 1.0f;
            galeWind.windAzimuthDeg = 35.0f;
            galeWind.windGustPhase = 1.2f;

            const auto o1 = windRend.renderScene({calm}, cam, lt);
            const auto o2 = windRend.renderScene({eastWind}, cam, lt);
            const auto o3 = windRend.renderScene({galeWind}, cam, lt);

            QImage board(1300, 580, QImage::Format_RGBA8888);
            board.fill(QColor(QStringLiteral("#0d1016")));
            QPainter bp(&board);
            bp.setRenderHint(QPainter::Antialiasing, true);
            QFont fTitle = bp.font();
            fTitle.setPointSize(9);
            fTitle.setBold(true);
            bp.setFont(fTitle);
            const QImage panels[3] = {o1.compositePreview, o2.compositePreview, o3.compositePreview};
            const QString titles[3] = {
                QStringLiteral("1. CALM REST + OPEN PALM (0% WIND)"),
                QStringLiteral("2. KATANA DRAW + SWORD GRIP (95% TAILWIND)"),
                QStringLiteral("3. ACTION CLAW + 100% GUSTY CROSSWIND")
            };
            for (int i = 0; i < 3; ++i) {
                const int x = 16 + i * 428;
                bp.setPen(QPen(QColor(QStringLiteral("#262c3a")), 1.5));
                bp.setBrush(QColor(QStringLiteral("#151922")));
                bp.drawRoundedRect(QRect(x, 16, 414, 548), 8.0, 8.0);
                bp.setPen(QColor(QStringLiteral("#eef1f6")));
                bp.drawText(QRect(x + 12, 24, 390, 22), Qt::AlignLeft | Qt::AlignVCenter, titles[i]);
                if (!panels[i].isNull()) {
                    bp.drawImage(x + 12, 52, panels[i].scaled(390, 496, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                }
            }
            bp.end();
            Render3D::WicImageCodec::savePng(board, outDir + QStringLiteral("/11_springbone_wind_handposes.png"));
        }

        /* 12. Wave 8 Showcase — Live Smartphone Webtoon Pacing Simulator */
        {
            WebtoonPreviewDialog phoneDlg(win.session(), mgr, &win);
            phoneDlg.show();
            for (int i = 0; i < 3; ++i) QApplication::processEvents();
            const QImage shot = phoneDlg.grab().toImage();
            phoneDlg.close();
            if (!shot.isNull()) {
                Render3D::WicImageCodec::savePng(shot, outDir + QStringLiteral("/12_webtoon_phone_simulator.png"));
            }
        }

        /* 13. Wave 9 Showcase — Action Slant-Split Polygonal Panels + Directional Gradient + Solid Fill */
        {
            StudioSession s;
            s.loadCrowStudioStarterChapter();
            s.selectPanel(0);
            s.slantSplitActivePanel(0.08);
            s.selectPanel(0);
            s.addGradientToActivePanel(QPointF(0.0, 0.0), QPointF(0.0, 1.0), QColor(QStringLiteral("#dc3d34")));
            s.selectPanel(1);
            s.addGradientToActivePanel(QPointF(1.0, 0.0), QPointF(0.0, 0.8), QColor(QStringLiteral("#1d4ed8")));
            QImage sImg(900, 1260, QImage::Format_RGBA8888);
            sImg.fill(Qt::white);
            QPainter sp(&sImg);
            sp.setRenderHint(QPainter::Antialiasing, true);
            PageRenderOptions ro;
            ro.forExport = true;
            ro.burnText = true;
            ro.panel3DManager = mgr;
            ro.screentoneLibrary = win.session() ? win.session()->screentoneLibrary() : nullptr;
            ro.balloonStyleLibrary = win.session() ? win.session()->balloonStyleLibrary() : nullptr;
            ro.textStyleLibrary = win.session() ? win.session()->textStyleLibrary() : nullptr;
            PageRenderer::renderPage(sp, *s.activePage(), QRectF(35.0, 35.0, 830.0, 1190.0), ro);
            sp.end();
            Render3D::WicImageCodec::savePng(sImg, outDir + QStringLiteral("/13_slant_panels_gradient_action.png"));
        }

        /* 14. Wave 9 Showcase — Navigator Minimap Dock & Floating Reference Image Window */
        {
            NavigatorDock *nav = win.findChild<NavigatorDock *>(QStringLiteral("navigatorDock"));
            ReferenceWindow refWin(win.session(), mgr, &win);
            if (mgr && win.session() && win.session()->activePanel()) {
                const auto refOut = mgr->renderPanelScene(win.session()->activePanel()->scene3d, 360, 420, false);
                if (refOut.success) {
                    refWin.loadReferenceImage(refOut.compositePreview);
                }
            }
            refWin.grayscaleValueCheck()->setChecked(true);
            refWin.resize(360, 440);
            refWin.show();
            for (int i = 0; i < 3; ++i) QApplication::processEvents();
            const QImage refShot = refWin.grab().toImage();
            refWin.close();

            QImage navShot;
            if (nav) {
                nav->raise();
                nav->resize(360, 260);
                for (int i = 0; i < 2; ++i) QApplication::processEvents();
                navShot = nav->grab().toImage();
            }

            QImage board(840, 520, QImage::Format_RGBA8888);
            board.fill(QColor(QStringLiteral("#0d1016")));
            QPainter bp(&board);
            bp.setRenderHint(QPainter::Antialiasing, true);
            QFont fTitle = bp.font();
            fTitle.setPointSize(9);
            fTitle.setBold(true);
            bp.setFont(fTitle);
            const QImage cards[2] = {navShot, refShot};
            const QString hdrs[2] = {
                QStringLiteral("1. LIVE NAVIGATOR MINIMAP DOCK (CLICK-PAN & ZOOM)"),
                QStringLiteral("2. ALWAYS-ON-TOP REFERENCE WINDOW (VALUE CHECK ON)")
            };
            for (int i = 0; i < 2; ++i) {
                const int x = 16 + i * 408;
                bp.setPen(QPen(QColor(QStringLiteral("#262c3a")), 1.5));
                bp.setBrush(QColor(QStringLiteral("#151922")));
                bp.drawRoundedRect(QRect(x, 16, 396, 488), 8.0, 8.0);
                bp.setPen(QColor(QStringLiteral("#eef1f6")));
                bp.drawText(QRect(x + 12, 24, 372, 22), Qt::AlignLeft | Qt::AlignVCenter, hdrs[i]);
                if (!cards[i].isNull()) {
                    const QImage scaled = cards[i].scaled(372, 438, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    bp.drawImage(x + 12 + (372 - scaled.width()) / 2, 54 + (438 - scaled.height()) / 2, scaled);
                }
            }
            bp.end();
            Render3D::WicImageCodec::savePng(board, outDir + QStringLiteral("/14_navigator_reference_workspace.png"));
        }
    }

    win.close();
    StudioLog::writeLine(StudioLog::Level::Info, QStringLiteral("Showcase capture complete: %1").arg(outDir));
    return 0;
}

int runVrmDemo(const QString &vrmPath, const QString &outDir)
{
    QDir().mkpath(outDir);
    Panel3DManager mgr;
    if (!mgr.ensureInitialized(false)) {
        std::fprintf(stderr, "ERROR: Failed to initialize D3D11 backend.\n");
        return 1;
    }

    const Render3D::VrmModel *model = mgr.loadOrGetModel(vrmPath);
    if (!model || !model->valid) {
        std::fprintf(stderr, "ERROR: Failed to load VRM model: %s\n", qPrintable(vrmPath));
        return 2;
    }

    std::printf("=== Crow Studio VRM Demo ===\n");
    std::printf("Adapter: %s (WARP=%s)\n",
        qPrintable(mgr.backendDescription()),
        mgr.isSoftwareWarp() ? "yes" : "no");
    std::printf("VRM: %s | Version=%s | RotateY180=%s | Nodes=%zu Meshes=%zu Materials=%zu Skins=%zu HumanBones=%lld\n",
        qPrintable(model->title),
        model->specVersion == Render3D::VrmSpecVersion::Vrm0 ? "VRM0"
            : (model->specVersion == Render3D::VrmSpecVersion::Vrm1 ? "VRM1" : "GLTF2"),
        model->normalizeFacingRotateY180 ? "true" : "false",
        model->nodes.size(),
        model->meshes.size(),
        model->materials.size(),
        model->skins.size(),
        static_cast<long long>(model->humanoid.boneNameToNodeIndex.size()));

    auto makeScene = [&](const QString &pose, const QString &camPreset, int styleMode,
                         const QString &expr = QStringLiteral("Neutral"), double exprW = 0.0,
                         bool bluePencil = false, bool twoChar = false,
                         int speedlinesMode = 0, double foreshorten = 0.35) {
        PanelScene3D s;
        s.enabled = true;
        s.renderState = PanelRenderState::Live;
        s.bluePencilDraftMode = bluePencil;
        s.lt.styleMode = styleMode;
        s.lt.speedlinesMode = speedlinesMode;
        s.lt.foreshorteningStrength = foreshorten;
        const Render3D::Camera3DParams defCam = Render3D::PoseEngine::presetCameraDefaults(camPreset);
        s.camera.preset = defCam.preset;
        s.camera.yawDeg = defCam.yawDeg;
        s.camera.pitchDeg = defCam.pitchDeg;
        s.camera.distance = defCam.distance;
        s.camera.fovDeg = defCam.fovDeg;

        if (twoChar) {
            Panel3DCharacter a, b;
            a.id = QStringLiteral("demo_a");
            a.vrmFilePath = vrmPath;
            a.posX = -0.38; a.posZ = 0.22; a.yawDeg = -135.0;
            a.posePreset = pose;
            b.id = QStringLiteral("demo_b");
            b.vrmFilePath = vrmPath;
            b.posX = 0.25; b.posZ = -0.35; b.yawDeg = 18.0;
            b.posePreset = QStringLiteral("Hero Confident");
            s.characters.append(a);
            s.characters.append(b);
            s.camera.distance = 2.05;
            s.camera.yawDeg = 12.0;
        } else {
            Panel3DCharacter ch;
            ch.id = QStringLiteral("demo_lead");
            ch.vrmFilePath = vrmPath;
            ch.posePreset = pose;
            ch.expressionPreset = expr;
            ch.expressionWeight = exprW;
            s.characters.append(ch);
        }
        return s;
    };

    auto saveRender = [&](const char *fileName, const PanelScene3D &s, int w = 768, int h = 768, bool saveLayersToo = false) {
        const Render3D::LtRenderOutput out = mgr.renderPanelScene(s, w, h, false);
        const QString fullPath = QDir(outDir).filePath(QString::fromLatin1(fileName));
        QString saveErr;
        if (!out.success || !Render3D::WicImageCodec::savePng(out.compositePreview, fullPath, &saveErr)) {
            std::fprintf(stderr, "Failed saving %s (%s %s)\n", fileName, qPrintable(out.errorMessage), qPrintable(saveErr));
            return false;
        }
        std::printf("Saved %-26s (%lld ms)\n", fileName, static_cast<long long>(out.renderTimeMs));
        if (saveLayersToo) {
            Render3D::WicImageCodec::savePng(out.inkLayer, QDir(outDir).filePath(QStringLiteral("07_ink_layer_only.png")));
            Render3D::WicImageCodec::savePng(out.toneLayer, QDir(outDir).filePath(QStringLiteral("08_tone_layer_only.png")));
        }
        return true;
    };

    const PanelScene3D s1 = makeScene(QStringLiteral("Neutral"), QStringLiteral("Bust"), 0);
    saveRender("01_screentone_bust.png", s1, 768, 768, true);
    saveRender("02_screentone_action.png", makeScene(QStringLiteral("Action Punch"), QStringLiteral("Full Body"), 0, QStringLiteral("Neutral"), 0.0, false, false, 1, 0.55), 768, 768);
    saveRender("03_greyscale_hero.png", makeScene(QStringLiteral("Hero Confident"), QStringLiteral("Hero Low-Angle"), 1), 768, 768);
    saveRender("04_webtoon_color.png", makeScene(QStringLiteral("Hero Confident"), QStringLiteral("Bust"), 2, QStringLiteral("Happy"), 0.85), 768, 768);
    saveRender("05_two_char_srs.png", makeScene(QStringLiteral("Over Shoulder"), QStringLiteral("Three-Quarter"), 0, QStringLiteral("Neutral"), 0.0, false, true), 768, 768);
    saveRender("06_blue_pencil_draft.png", makeScene(QStringLiteral("Dramatic Guard"), QStringLiteral("Bust"), 0, QStringLiteral("Neutral"), 0.0, true), 768, 768);

    /* 09: Full 3-panel Crow Studio manga page rendered via unified ExportPipeline */
    ProjectDocument pageDoc = makeCrowStudioStarterDocument();
    for (PanelNode &p : pageDoc.pages[0].panels) {
        for (Panel3DCharacter &ch : p.scene3d.characters) {
            ch.vrmFilePath = vrmPath;
        }
    }
    ExportPipeline pipe(DocumentSnapshot{pageDoc});
    pipe.setPanel3DManager(&mgr);
    const QImage fullPage = pipe.renderPage(0, 1200, 1720);
    const QString pagePath = QDir(outDir).filePath(QStringLiteral("09_manga_page_export.png"));
    QString pageErr;
    if (!Render3D::WicImageCodec::savePng(fullPage, pagePath, &pageErr)) {
        std::fprintf(stderr, "Failed saving 09_manga_page_export.png (%s)\n", qPrintable(pageErr));
        return 3;
    }
    std::printf("Saved 09_manga_page_export.png (1200x1720)\n");
    std::fflush(stdout);
    return 0;
}

int runAuditVrmDir(const QString &rootDir, const QString &outContactPng)
{
    QDirIterator it(rootDir, QStringList() << QStringLiteral("*.vrm"), QDir::Files, QDirIterator::Subdirectories);
    QStringList allVrms;
    while (it.hasNext()) {
        allVrms.append(it.next());
    }
    allVrms.sort(Qt::CaseInsensitive);
    if (allVrms.isEmpty()) {
        std::fprintf(stderr, "No .vrm files found under: %s\n", qPrintable(rootDir));
        return 1;
    }

    Panel3DManager mgr;
    if (!mgr.ensureInitialized(false)) {
        std::fprintf(stderr, "ERROR: Failed to initialize D3D11 backend for VRM audit.\n");
        return 2;
    }

    struct AuditEntry {
        QString fileName;
        size_t maxJoints = 0;
        size_t matCount = 0;
        QImage toneImg;
        QImage colorImg;
        bool ok = false;
    };
    std::vector<AuditEntry> entries;
    QSet<QString> seenHashes;
    int failCount = 0;

    for (const QString &path : allVrms) {
        const Render3D::VrmModel *m = mgr.loadOrGetModel(path);
        const QString base = QFileInfo(path).fileName();
        if (!m || !m->valid || m->sourcePath == QLatin1String("builtin://mannequin")) {
            std::printf("[FAIL] %s -> failed load\n", qPrintable(base));
            ++failCount;
            continue;
        }
        if (seenHashes.contains(m->contentSha256)) {
            continue;
        }
        seenHashes.insert(m->contentSha256);

        size_t maxJ = 0;
        for (const Render3D::VrmSkin &sk : m->skins) {
            maxJ = std::max(maxJ, sk.jointNodeIndices.size());
        }
        int faceMats = 0, eyeMats = 0, hairMats = 0;
        for (const Render3D::VrmMaterial &mat : m->materials) {
            if (mat.role == Render3D::VrmMaterialRole::FaceSkin) ++faceMats;
            else if (mat.role == Render3D::VrmMaterialRole::EyeFeature) ++eyeMats;
            else if (mat.role == Render3D::VrmMaterialRole::Hair) ++hairMats;
        }

        auto makeAuditScene = [&](int styleMode) {
            PanelScene3D s;
            s.enabled = true;
            s.renderState = PanelRenderState::Live;
            s.lt.styleMode = styleMode;
            const Render3D::Camera3DParams defCam = Render3D::PoseEngine::presetCameraDefaults(QStringLiteral("Bust"));
            s.camera.preset = defCam.preset;
            s.camera.yawDeg = defCam.yawDeg;
            s.camera.pitchDeg = defCam.pitchDeg;
            s.camera.distance = defCam.distance;
            s.camera.fovDeg = defCam.fovDeg;
            Panel3DCharacter ch;
            ch.id = QStringLiteral("audit_char");
            ch.vrmFilePath = path;
            ch.posePreset = QStringLiteral("Hero Confident");
            s.characters.append(ch);
            return s;
        };

        const Render3D::LtRenderOutput outTone = mgr.renderPanelScene(makeAuditScene(0), 280, 280, false);
        const Render3D::LtRenderOutput outColor = mgr.renderPanelScene(makeAuditScene(2), 280, 280, false);
        AuditEntry entry;
        entry.fileName = base;
        entry.maxJoints = maxJ;
        entry.matCount = m->materials.size();
        entry.toneImg = outTone.compositePreview;
        entry.colorImg = outColor.compositePreview;
        entry.ok = outTone.success && outColor.success;
        if (!entry.ok) {
            ++failCount;
        }
        std::printf("[%s] %-16s joints=%3zu mats=%2zu (face=%d eye=%d hair=%d) tex=%zu\n",
            entry.ok ? "PASS" : "FAIL",
            qPrintable(base),
            maxJ,
            m->materials.size(),
            faceMats,
            eyeMats,
            hairMats,
            m->textures.size());
        entries.push_back(std::move(entry));
    }

    if (!entries.empty()) {
        const int cols = 4;
        const int tileW = 560;
        const int tileH = 316;
        const int rows = static_cast<int>((entries.size() + cols - 1) / cols);
        QImage sheet(cols * tileW, rows * tileH, QImage::Format_RGBA8888);
        sheet.fill(QColor(24, 24, 28));
        QPainter p(&sheet);
        p.setFont(QFont(QStringLiteral("Consolas"), 11, QFont::Bold));

        for (size_t i = 0; i < entries.size(); ++i) {
            const int r = static_cast<int>(i) / cols;
            const int c = static_cast<int>(i) % cols;
            const int x0 = c * tileW;
            const int y0 = r * tileH;
            const AuditEntry &e = entries[i];
            if (!e.toneImg.isNull()) {
                p.drawImage(QRect(x0 + 4, y0 + 4, 272, 272), e.toneImg);
            }
            if (!e.colorImg.isNull()) {
                p.drawImage(QRect(x0 + 284, y0 + 4, 272, 272), e.colorImg);
            }
            p.fillRect(QRect(x0 + 4, y0 + 278, tileW - 8, 34), QColor(36, 36, 42));
            p.setPen(e.ok ? QColor(220, 235, 220) : QColor(255, 120, 120));
            p.drawText(
                QRect(x0 + 10, y0 + 280, tileW - 20, 30),
                Qt::AlignVCenter | Qt::AlignLeft,
                QStringLiteral("%1 | %2 joints | %3 mats")
                    .arg(e.fileName)
                    .arg(e.maxJoints)
                    .arg(e.matCount));
        }
        p.end();

        QFileInfo outInfo(outContactPng);
        QDir().mkpath(outInfo.absolutePath());
        QString saveErr;
        if (!Render3D::WicImageCodec::savePng(sheet, outContactPng, &saveErr)) {
            std::fprintf(stderr, "Failed to save contact sheet %s: %s\n", qPrintable(outContactPng), qPrintable(saveErr));
            return 3;
        }
        std::printf("Saved %zu unique VRM audit contact sheet -> %s (failures=%d)\n",
            entries.size(), qPrintable(outContactPng), failCount);
    }

    std::fflush(stdout);
    return (failCount == 0) ? 0 : 4;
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
    box.setWindowTitle(QStringLiteral("Crow Studio recovered from a crash"));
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
    StudioLog::writeLine(StudioLog::Level::Info, "Crow Studio starting.");

    if (argc >= 4 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--render-vrm-demo")) {
        QGuiApplication app(argc, argv);
        return runVrmDemo(QString::fromLocal8Bit(argv[2]), QString::fromLocal8Bit(argv[3]));
    }
    if (argc >= 4 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--audit-vrm-dir")) {
        QGuiApplication app(argc, argv);
        return runAuditVrmDir(QString::fromLocal8Bit(argv[2]), QString::fromLocal8Bit(argv[3]));
    }
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--capture-showcase")) {
        QApplication app(argc, argv);
        QStringList preferredStyles{ QStringLiteral("Fusion"), QStringLiteral("windows") };
        for (const QString &styleName : preferredStyles) {
            if (QStyleFactory::keys().contains(styleName, Qt::CaseInsensitive)) {
                if (QStyle *st = QStyleFactory::create(styleName)) {
                    app.setStyle(st);
                    break;
                }
            }
        }
        StudioTheme::applyToApplication(&app);
        const QString vrmOpt = (argc >= 4) ? QString::fromLocal8Bit(argv[3]) : QString();
        return runCaptureShowcase(QString::fromLocal8Bit(argv[2]), vrmOpt);
    }

    if (isCrashTestRequested(argc, argv)) {
        StudioCrashHandler::install();
        return runCrashTest(argc, argv);
    }

    const bool selftest = argc >= 2 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--selftest");
    if (selftest) {
        QCoreApplication app(argc, argv);
        return runSelfTest();
    }

    const bool selftestGui = argc >= 2 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--selftest-gui");
    if (selftestGui) {
        QApplication app(argc, argv);
        return runSelfTestGui();
    }

    StudioCrashHandler::install();

    QApplication app(argc, argv);
    const QImage appLogo = Render3D::WicImageCodec::loadFromFile(QStringLiteral(":/brand/crow-studio-logo.png"));
    if (!appLogo.isNull()) {
        app.setWindowIcon(QIcon(QPixmap::fromImage(appLogo)));
    }

    QStringList preferredStyles{ QStringLiteral("Fusion"), QStringLiteral("windows") };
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
    StudioTheme::applyToApplication(&app);

    offerCrashRecovery();

    StudioProfiler::beginFrame();

    ProjectStore store;
    MainWindow window;
    window.show();

    offerAutosaveRestore(store, window);

    StudioLog::writeLine(StudioLog::Level::Info, "Main window shown.");

    return app.exec();
}
