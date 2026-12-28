#include "CliCommands.h"
#include "MainWindow.h"
#include "ProjectStore.h"
#include "StudioSession.h"
#include "StudioTheme.h"
#include "core/crash/StudioCrashHandler.h"
#include "core/log/StudioLog.h"
#include "core/profiling/StudioProfiler.h"
#include "../ai/OnnxAiEngine.h"
#include "../render3d/WicImageCodec.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QMessageBox>
#include <QPixmap>
#include <QStringList>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>
#include <QUrl>

namespace
{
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

} // namespace

int main(int argc, char *argv[])
{
    struct OnnxShutdownGuard {
        ~OnnxShutdownGuard() { CrowAi::OnnxAiEngine::shutdown(); }
    } onnxShutdownGuard;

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
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--export-verify-samples")) {
        QApplication app(argc, argv);
        return runExportVerifySamples(QString::fromLocal8Bit(argv[2]));
    }
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--gold-set")) {
        QApplication app(argc, argv);
        return runGoldSet(QString::fromLocal8Bit(argv[2]));
    }
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--render-elite-page")) {
        QApplication app(argc, argv);
        const QString preset = (argc >= 4) ? QString::fromLocal8Bit(argv[3]) : QStringLiteral("Shonen Jump B&W");
        return runRenderElitePage(QString::fromLocal8Bit(argv[2]), preset);
    }
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--render-oneshot")) {
        QApplication app(argc, argv);
        const QString preset = (argc >= 4) ? QString::fromLocal8Bit(argv[3]) : QStringLiteral("Shonen Jump B&W");
        const int pages = (argc >= 5) ? qBound(4, QString::fromLocal8Bit(argv[4]).toInt(), 6) : 6;
        const QString storyArg = (argc >= 6) ? QString::fromLocal8Bit(argv[5]) : QStringLiteral("vermilion_watch");
        return runRenderOneShot(QString::fromLocal8Bit(argv[2]), preset, pages, storyArg);
    }
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--generate-cast-sheet")) {
        QApplication app(argc, argv);
        const QString preset = (argc >= 4) ? QString::fromLocal8Bit(argv[3]) : QStringLiteral("Shonen Jump B&W");
        return runGenerateCastSheet(QString::fromLocal8Bit(argv[2]), preset);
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
