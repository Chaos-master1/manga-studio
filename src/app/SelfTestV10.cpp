#include "SelfTestV10.h"

#include "CommandPaletteDialog.h"
#include "CrowStoreClient.h"
#include "CrowStoreDialog.h"
#include "DocumentModel.h"
#include "MainWindow.h"
#include "core/log/StudioLog.h"
#include "io/CrowPackManager.h"
#include "../ai/LocalDiffusionBridge.h"
#include "../ai/MangaWorldEngine.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTabWidget>
#include <QTemporaryDir>
#include <cmath>

int runSelfTestV10(int &verifiedAssertions)
{
    /* #392: CrowStoreClient catalog parsing, verified local install, listing & uninstall */
    {
        const QByteArray sampleJson = QByteArray(
            R"({"total":1,"items":[{"packId":"demo-tone-pack","name":"Demo Tone Pack","author":"Crow Artist","version":"1.2.0","category":"tone","license":"CC0","aiProvenanceTag":"clean-room","description":"Fine tones","tags":["tone","print"],"downloads":42,"avgRating":4.9,"ratingCount":10,"byteSize":2048,"manifestDigestSha256":"abc123","thumbnailUrl":"/api/v1/assets/demo-tone-pack/thumbnail","downloadUrl":"/api/v1/assets/demo-tone-pack/download"}]})");
        int total = 0;
        const auto items = CrowStoreClient::parseCatalogJson(sampleJson, QStringLiteral("http://127.0.0.1:8787"), &total);
        const bool parseOk = (total == 1 && items.size() == 1
            && items[0].packId == QLatin1String("demo-tone-pack")
            && items[0].downloadUrl == QLatin1String("http://127.0.0.1:8787/api/v1/assets/demo-tone-pack/download"));

        QTemporaryDir tmp;
        const QString packPath = tmp.filePath(QStringLiteral("demo-tone-pack.crowpack"));
        const QString instRoot = tmp.filePath(QStringLiteral("store_packs"));
        CrowPackManifest man;
        man.packId = QStringLiteral("demo-tone-pack");
        man.name = QStringLiteral("Demo Tone Pack");
        man.author = QStringLiteral("Crow Artist");
        man.version = QStringLiteral("1.2.0");
        QMap<QString, QByteArray> payloads;
        payloads.insert(QStringLiteral("tones/demo.json"), QByteArray("{\"density\":0.25}"));
        const bool created = CrowPackManager::createPack(packPath, man, payloads);

        InstalledStorePack inst;
        QString err;
        const bool installed = created && CrowStoreClient::installLocalPackToStudio(packPath, instRoot, &inst, &err);
        const auto listed = CrowStoreClient::listInstalledPacks(instRoot);
        const bool listedOk = (listed.size() == 1 && listed[0].packId == QLatin1String("demo-tone-pack")
            && listed[0].manifestDigestSha256 == inst.manifestDigestSha256);
        const bool uninstalled = CrowStoreClient::uninstallPack(QStringLiteral("demo-tone-pack"), instRoot, &err);
        const bool emptyAfter = CrowStoreClient::listInstalledPacks(instRoot).isEmpty();

        if (!parseOk || !installed || !listedOk || !uninstalled || !emptyAfter) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 392: parse=%1 inst=%2 list=%3 uninst=%4 empty=%5 err=%6")
                    .arg(parseOk).arg(installed).arg(listedOk).arg(uninstalled).arg(emptyAfter).arg(err));
            return 169;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 392 [v10.0 CrowStoreClient]: parse=OK install=OK list=OK uninstall=OK."));
        ++verifiedAssertions;
    }

    /* #393: ComfyUI Multi-ControlNet chaining, anime checkpoint auto-pick, fine LT starter & castVrmOverrides */
    {
        const QByteArray oiJson = QByteArray(
            R"({"CheckpointLoaderSimple":{"input":{"required":{"ckpt_name":[["realisticVision.safetensors","illustriousXL_v20.safetensors","other.safetensors"]]}}}})");
        const QStringList choices = CrowAi::LocalDiffusionBridge::parseComfyObjectInfoChoices(
            oiJson, QStringLiteral("CheckpointLoaderSimple"), QStringLiteral("ckpt_name"));
        const QString picked = CrowAi::LocalDiffusionBridge::selectBestAnimeCheckpoint(choices);
        const bool pickOk = (picked == QLatin1String("illustriousXL_v20.safetensors"));

        const QJsonObject wf = CrowAi::LocalDiffusionBridge::buildComfyMultiControlNetWorkflow(
            picked,
            QStringLiteral("crow_panel.png"),
            QStringLiteral("masterpiece manga"),
            QStringLiteral("lowres"),
            0.55,
            {
                { QStringLiteral("cn_depth.safetensors"), QStringLiteral("depth.png") },
                { QStringLiteral("cn_openpose.safetensors"), QStringLiteral("pose.png") }
            });
        const QJsonArray posRef = wf.value(QStringLiteral("6")).toObject()
            .value(QStringLiteral("inputs")).toObject()
            .value(QStringLiteral("positive")).toArray();
        const bool chainedOk = (wf.size() >= 14 && !posRef.isEmpty() && posRef.first().toString() != QLatin1String("4"));

        const ProjectDocument starter = makeCrowStudioStarterDocument();
        const bool fineStarterOk = (starter.pages[0].panels[0].scene3d.lt.screentonePitchPx <= 3.5)
            && (starter.pages[0].panels[1].scene3d.lt.speedlinesStrength <= 0.50);

        CrowAi::ChapterGenerationSpec spec;
        spec.targetPages = 2;
        spec.castVrmOverrides = { QStringLiteral("C:/custom/hero.vrm"), QStringLiteral("C:/custom/rival.vrm") };
        const ProjectDocument gen = CrowAi::MangaWorldEngine::generateAutonomousChapter(spec);
        const bool overrideOk = (gen.cast.size() >= 2
            && gen.cast[0].vrmFilePath == QLatin1String("C:/custom/hero.vrm")
            && gen.cast[1].vrmFilePath == QLatin1String("C:/custom/rival.vrm"));

        if (!pickOk || !chainedOk || !fineStarterOk || !overrideOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 393: pick=%1(%2) chain=%3(%4) fine=%5 ovr=%6")
                    .arg(pickOk).arg(picked).arg(chainedOk).arg(wf.size()).arg(fineStarterOk).arg(overrideOk));
            return 170;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 393 [v10.0 ComfyMultiCN+FineLT]: ckpt=%1 nodes=%2 fineLT=OK vrmOverride=OK.")
                .arg(picked).arg(wf.size()));
        ++verifiedAssertions;
    }

    /* #394: CrowStoreClient rejects tampered .crowpack on install */
    {
        QTemporaryDir tmp;
        const QString goodPath = tmp.filePath(QStringLiteral("good.crowpack"));
        const QString badPath = tmp.filePath(QStringLiteral("tampered.crowpack"));
        const QString instRoot = tmp.filePath(QStringLiteral("inst"));
        CrowPackManifest man;
        man.packId = QStringLiteral("tamper-check-pack");
        man.name = QStringLiteral("Tamper Check");
        man.author = QStringLiteral("Tester");
        QMap<QString, QByteArray> payloads;
        payloads.insert(QStringLiteral("tones/t.json"), QByteArray("{\"k\":1234567890}"));
        const bool created = CrowPackManager::createPack(goodPath, man, payloads);
        QFile gf(goodPath);
        QByteArray bytes;
        if (gf.open(QIODevice::ReadOnly)) { bytes = gf.readAll(); gf.close(); }
        if (bytes.size() > 16) bytes[bytes.size() / 2] = static_cast<char>(bytes[bytes.size() / 2] ^ 0x55);
        QFile bf(badPath);
        if (bf.open(QIODevice::WriteOnly)) { bf.write(bytes); bf.close(); }
        QString err;
        const bool rejected = created && !CrowStoreClient::installLocalPackToStudio(badPath, instRoot, nullptr, &err);
        if (!rejected) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test FAIL 394: tampered pack was not rejected."));
            return 171;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test 394 [v10.0 StoreTamperGuard]: tampered pack rejected OK."));
        ++verifiedAssertions;
    }

    return 0;
}

int runSelfTestGuiV10(int &guiVerified)
{
    /* G55: MainWindow Crow Store action, CommandPalette ranking & CrowStoreDialog 3-tab UI */
    {
        MainWindow win;
        win.setSkipPersistOnCloseForDemo(true);
        win.loadStarterShowcaseForDemo();
        win.resize(1600, 960);
        win.show();
        QApplication::processEvents();

        auto *storeAct = win.findChild<QAction *>(QStringLiteral("actionCrowStore"));
        CommandPaletteDialog pal(&win);
        pal.setFilterText(QStringLiteral("Crow Asset Store"));
        const bool palOk = pal.topMatchText().contains(QLatin1String("Crow Asset Store"), Qt::CaseInsensitive);

        CrowStoreDialog dlg(&win, false);
        dlg.show();
        QApplication::processEvents();
        auto *tabs = dlg.tabWidget();
        const bool tabsOk = (tabs != nullptr && tabs->count() == 3);
        dlg.close();

        if (!storeAct || !palOk || !tabsOk) {
            StudioLog::writeLine(StudioLog::Level::Error,
                QStringLiteral("Self-test GUI FAIL G55: act=%1 pal=%2 tabs=%3")
                    .arg(storeAct != nullptr).arg(palOk).arg(tabsOk));
            return 85;
        }
        StudioLog::writeLine(StudioLog::Level::Info,
            QStringLiteral("Self-test GUI G55 [v10.0 CrowStoreDialog]: action=OK palette=OK tabs=3 OK."));
        ++guiVerified;
    }
    return 0;
}
