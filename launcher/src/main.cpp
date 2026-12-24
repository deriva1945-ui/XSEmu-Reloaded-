#include "app/DevLever.h"
#include "core/AppSettings.h"
#include "core/Language.h"
#include "core/ModLibrary.h"
#include "core/ModMenu.h"
#include "core/NvidiaProfile.h"
#include "core/Paths.h"
#include "core/PerfLogGroup.h"
#include "core/SteamShortcuts.h"
#include "app/Services.h"
#include "shell/MainWindow.h"
#include "theme/Theme.h"
#include "widgets/SmoothScroll.h"
#include "widgets/TouchScroll.h"
#include "widgets/Icon.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QTimer>
#include <memory>

int main(int argc, char** argv)
{
    // XSEmu Reloaded: "--nvidia-profile check|apply|remove" answers the NVIDIA driver profile step
    // (NvidiaProfile.h) and exits, without a window: RunnerSetup runs it as the player, and as
    // administrator through Windows' prompt once the player agreed.
    for (int i = 1; i + 1 < argc; ++i) {
        if (qstrcmp(argv[i], NvidiaProfile::kCommand) == 0) {
            QCoreApplication core(argc, argv);
            return NvidiaProfile::runCommand(QString::fromLocal8Bit(argv[i + 1]));
        }
        // plan 6: "--perf-log-group check|add|remove <SID>", Performance Log Users (PerfLogGroup.h)
        if (qstrcmp(argv[i], PerfLogGroup::kCommand) == 0) {
            QCoreApplication core(argc, argv);
            return PerfLogGroup::runCommand(QString::fromLocal8Bit(argv[i + 1]),
                                            i + 2 < argc ? QString::fromLocal8Bit(argv[i + 2]) : QString());
        }
    }
    // The game host is a native widget; its siblings stay alien so only the host gets a window.
    QApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
    QApplication app(argc, argv);
    // XSEmu Reloaded (2026-12-07): its own names, so its settings, runners and saves live in
    // %LOCALAPPDATA%\XSEmuReloaded and never mix with an XSEmu install on the same PC.
    QApplication::setApplicationName(QStringLiteral("Launcher"));
    QApplication::setOrganizationName(QStringLiteral("XSEmuReloaded"));
    QApplication::setApplicationDisplayName(QStringLiteral("XSEmu Reloaded"));
    QApplication::setApplicationVersion(QStringLiteral(XSEMU_VERSION));

#ifdef XSEMU_DEV_TOOLS
    DevLever::Options lever;
    QString leverError;
    const bool useLever = DevLever::parse(QApplication::arguments(), &lever, &leverError);
    if (!leverError.isEmpty()) {
        QTextStream(stderr) << leverError << Qt::endl;
        return 2;
    }
    if (lever.listStates) {
        QTextStream(stdout) << DevLever::states().join(QLatin1Char('\n')) << Qt::endl;
        return 0;
    }
    if (useLever)
        Language::install(app, {}); // the lever reads the runner list, which is translated as it is read
    if (useLever && !DevLever::prepare(lever, &leverError)) {
        QTextStream(stderr) << leverError << Qt::endl;
        return 2;
    }
#endif

    // XSEmu Reloaded: the language goes in before any widget exists, so every text is created in it
    {
        const AppSettings boot(Paths::settingsFile());
        Language::install(app, boot.language());
        // XSEmu Reloaded: Settings → Accessibility, read before the first widget
        Theme::setTextScale(boot.textScale() / 100.0);
        if (boot.reduceMotion())
            qputenv("XSEMU_REDUCED_MOTION", "1");
    }
    Theme::instance().install(app);
    SmoothScroll::install(app);
    TouchScroll::install(app);
    QApplication::setWindowIcon(Icon::appIcon());
    Services services;
    // XSEmu Reloaded (2026-12-10), once: the preinstalled mod menu now starts off in a new install; one that
    // already used it (its data folder, or a game's saved order naming it) keeps it on
    if (services.settings.takeMigration("migrations/modMenuOffByDefault") && services.settings.firstLaunchDone()) {
        const ModLibrary mods(Paths::modsDir());
        bool used = QFileInfo::exists(ModMenu::dataDir(Paths::modsDir()));
        for (const QFileInfo& f : QDir(QDir(Paths::modsDir()).filePath(QStringLiteral("order"))).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
            QFile file(f.absoluteFilePath());
            if (!used && file.open(QIODevice::ReadOnly) && file.readAll().contains(ModLibrary::modMenuId().toUtf8()))
                used = true;
        }
        if (used)
            mods.setPreinstalledOn(true);
    }
    MainWindow window(services);

#ifdef XSEMU_DEV_TOOLS
    if (useLever) {
        DevLever::apply(lever, services, window);
        return QApplication::exec();
    }
#endif

    // A test lever for the released build, off unless XSEMU_UPDATE_TEST names one. It is what lets the
    // release's self-update be tested on a machine nobody is clicking at.
    const QString testLever = qEnvironmentVariable("XSEMU_UPDATE_TEST");
    services.updates.armTestLever(testLever);

    window.resize(Metrics::WindowWidth, 800);
    window.show();
    // XSEmu Reloaded: TV mode at start (Settings → Accessibility)
    if (services.settings.tvModeAtStart() && SteamShortcuts::playArgument(QApplication::arguments()).isEmpty())
        QTimer::singleShot(0, &window, [&window] { window.openTvMode(); });

    // XSEmu Reloaded: "--play <title id>" (a Steam shortcut, SteamShortcuts.h) plays that game as soon
    // as the library has found it; a title the library does not have leaves the launcher open.
    if (const QString play = SteamShortcuts::playArgument(QApplication::arguments()); !play.isEmpty()) {
        auto* once = new QObject(&app);
        auto played = std::make_shared<bool>(false);
        const auto tryPlay = [&services, &window, play, once, played] {
            if (*played)
                return;
            for (const Game& g : services.library.games()) {
                if (g.titleId().compare(play, Qt::CaseInsensitive) == 0 || g.xboxTitleId.compare(play, Qt::CaseInsensitive) == 0) {
                    *played = true;
                    QObject::disconnect(&services.library, nullptr, once, nullptr);
                    once->deleteLater();
                    QTimer::singleShot(0, &window, [&window, g] { window.play(g); });
                    return;
                }
            }
        };
        QObject::connect(&services.library, &Library::gamesChanged, once, tryPlay);
        QTimer::singleShot(0, once, tryPlay);
    }

    // The update check runs a few seconds in, so the library is usable at once, and nothing is ever
    // installed without the user asking for it. The test lever checks whether or not the user's
    // settings ask for checks: the point of the lever is to run the whole path in a scratch folder
    // with a settings file it wrote itself.
    // XSEmu Reloaded: the automatic check is off by default and also waits while [network] offline is on;
    // Check now in Settings > Updates still asks when the player presses it.
    if (testLever == QLatin1String("install")
        || (services.settings.checkForUpdates() && services.settings.firstLaunchDone() && !services.settings.offline()))
        QTimer::singleShot(6000, &services.updates, [&services] { services.updates.check(false); });
    // The runner list from main (runners/catalog.json), once per start: a runner added there or a pin
    // moved there reaches this launcher without a release of it. The saved or built-in list is in use
    // until the answer comes, and stays when there is none.
    if (services.settings.checkForUpdates())
        services.runners.refreshCatalog();
    // What a source build needs from this PC, asked at start so the Runners page can say so before
    // anyone starts a download (its Check again asks it again). Runs off the UI thread; a --version
    // per tool is the whole cost.
    {
        QStringList tools;
        for (const RunnerSpec* runner : services.runners.specs()) {
            for (const QString& tool : runner->requiredTools()) {
                if (!tools.contains(tool))
                    tools << tool;
            }
        }
        services.toolchains.check(tools);
    }
    // Each installed runner's own repository, once per start, so the Runners page can offer what its
    // author published since. One request per installed runner, cached; nothing is installed by it.
    if (services.settings.checkForUpdates() && services.settings.firstLaunchDone())
        QTimer::singleShot(8000, &services.runners, [&services] { services.runners.checkForUpdates(); });
    // The launcher's files are staged and its updater script runs: quit so it can replace them.
    QObject::connect(&services.updates, &UpdateService::launcherUpdateReady, &app, &QCoreApplication::quit);
    return QApplication::exec();
}
