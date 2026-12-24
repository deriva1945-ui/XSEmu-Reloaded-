#include "EmulatorController.h"
#include "LarpSettingsSync.h"
#include "ControlsIni.h"
#include "SessionScripts.h"
#include "GamepadInput.h"
#include "SessionCheckpoint.h"
#include "SessionLearning.h"
#include "SessionReport.h"
#include "DeepDiagnosis.h"
#include "core/Language.h"

#include "AppSettings.h"
#include "EmulatorBuild.h"
#include "HardwareInfo.h"
#include "Paths.h"
#include "ProcessGate.h"
#include "ProcessTree.h"
#include "LaunchConfig.h"
#include "ModDeploy.h"
#include "ModMenu.h"
#include "NativeWindow.h"
#include "ProgressParsers.h"
#include "QuietMode.h"
#include "SaveSnapshots.h"
#include "RunnerInstall.h"
#include "RunnerManager.h"
#include "TranslatedMenu.h"
#include "TitleConfig.h"
#include "WineLauncher.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include "DiscordPresence.h"
#include "GameTuning.h"
#include "PcScan.h"
#include <QLocale>

#include <atomic>
#include <limits>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
std::atomic<int> g_pipeCounter{0};

bool GameManifestMissing(const Game& game)
{
    return !QFileInfo(game.configPath).isFile();
}
}

EmulatorController::EmulatorController(AppSettings& settings, ProcessGate& gate, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_gate(gate)
{
    qRegisterMetaType<EmulatorController::ExitInfo>();
    m_killTimer.setSingleShot(true);
    m_killTimer.setInterval(kStopGraceMs);
    connect(&m_killTimer, &QTimer::timeout, this, [this] {
        if (m_process && m_process->state() != QProcess::NotRunning) {
            m_killed = true;
            m_process->killTree();
        }
    });
    m_windowTimer.setInterval(250);
    connect(&m_windowTimer, &QTimer::timeout, this, &EmulatorController::pollGameWindow);
    m_memoryTimer.setInterval(kMemoryPollMs);
    connect(&m_memoryTimer, &QTimer::timeout, this, &EmulatorController::pollMemory);
    m_titleTimer.setInterval(1000);
    connect(&m_titleTimer, &QTimer::timeout, this, &EmulatorController::pollTitle);
    m_freezeLimit.setSingleShot(true);
    connect(&m_freezeLimit, &QTimer::timeout, this, [this] {
        if (frozen()) {
            note(XT("The pause reached its longest time: the game goes on."));
            unfreeze();
        }
    });
}

EmulatorController::~EmulatorController()
{
    // a frozen game is thawed before anything else, whatever ends the launcher
    if (m_freeze)
        m_freeze->resume();
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->disconnect(this);
        m_process->killTree();
        m_process->waitForFinished(2000);
    }
    if (m_state != State::Idle)
        QuietMode::leave();
}

qint64 EmulatorController::launchNeedMb() const
{
    return m_settings.launchNeedMb() + kRamFloorMb;
}

const RunnerSpec* EmulatorController::runnerFor(const Game& game) const
{
    if (!m_runners)
        return Runners::find(m_settings.runnerFor(game.titleId()));
    return m_runners->spec(m_runners->runnerFor(m_settings, game.titleId()));
}

const RunnerSpec& EmulatorController::runner() const
{
    static const RunnerSpec none = [] {
        RunnerSpec r;
        r.install = RunnerSpec::Install::ReleaseAsset;
        return r;
    }();
    if (m_runnerSpec)
        return *m_runnerSpec;
    const RunnerSpec* spec = m_runners ? m_runners->spec(m_runnerId) : Runners::find(m_runnerId);
    return spec ? *spec : none;
}

EmulatorController::LaunchCheck EmulatorController::checkLaunch(const Game& game) const
{
    LaunchCheck c;
    if (!m_gate.isFree()) {
        c.problem = LaunchCheck::Problem::Busy;
        c.reason = m_gate.blockedReason(ProcessGate::Action::LaunchGame);
        return c;
    }
    if (const ProcessGate::External other = m_gate.external(); other.busy()) {
        c.problem = LaunchCheck::Problem::OtherEmulatorRunning;
        c.processes = other.processes;
        c.marker = other.marker;
        c.reason = other.reason();
        return c;
    }
    const RunnerSpec* chosen = runnerFor(game);
    if (!chosen) {
        c.problem = LaunchCheck::Problem::NoRunner;
        c.reason = XT("No runner is installed to run %1. Pick and install one on the Runners page, or choose one for this game.").arg(game.title());
        return c;
    }
    const RunnerSpec& spec = *chosen;
    const QString emulator = m_settings.emulatorPath();
    if (spec.speaksCoreProtocol()) {
        // A protocol Core: the launcher's own protocol, found through the emulator path.
        if (!QFileInfo(emulator).isExecutable()) {
            c.problem = LaunchCheck::Problem::EmulatorMissing;
            c.reason = XT("%1 was not found at %2.").arg(spec.name, QDir::toNativeSeparators(emulator));
            return c;
        }
        if (const EmulatorBuild build = EmulatorBuild::probe(emulator); !build.capable) {
            c.problem = LaunchCheck::Problem::EmulatorTooOld;
            c.reason = build.problem();
            return c;
        }
    } else if (!m_runners || !m_runners->isRunnable(spec.id)) {
        c.problem = LaunchCheck::Problem::RunnerNotInstalled;
        c.reason = XT("%1 runs with %2, which is not installed. Install it on the Runners page, or pick another runner for this game.").arg(game.title(), spec.name);
        return c;
    } else if (const RunnerManager::Status st = m_runners->status(spec.id); st.mustUpdate) {
        c.problem = LaunchCheck::Problem::RunnerMustUpdate;
        c.reason = RunnerManager::mustUpdateReason(spec, st);
        return c;
    } else if (const QString why = spec.runtimeProblem(); !why.isEmpty()) {
        // a runner that needs a Direct3D 12 runtime Windows 10 does not have beside it is refused here,
        // not started to fail in its first frame; first put back what the kept rollback copy still has
        RunnerInstall::ensurePlacedRuntime(spec);
        if (const QString still = spec.runtimeProblem(); !still.isEmpty()) {
            c.problem = LaunchCheck::Problem::RunnerRuntimeMissing;
            c.reason = XT("%1 Nothing was started.").arg(still);
            return c;
        }
    }
#ifdef Q_OS_LINUX
    // a Windows program runs through Proton or Wine: without a tool for it, or the tools its prefix's
    // first setup needs, Play says what to install instead of failing in a log
    if (!spec.speaksCoreProtocol()) {
        if (const QString program = m_runners->status(spec.id).executable; WineLauncher::isWindowsProgram(program)) {
            if (const WineLauncher::Launch wine = WineLauncher::forRunner(spec, m_settings, QProcessEnvironment::systemEnvironment()); !wine.problem.isEmpty()) {
                c.problem = LaunchCheck::Problem::RunnerRuntimeMissing;
                c.reason = XT("%1 Nothing was started.").arg(wine.problem);
                return c;
            }
        }
    }
#endif
    if (!QFileInfo(game.folder).isDir() || GameManifestMissing(game)) {
        c.problem = LaunchCheck::Problem::GameFilesMissing;
        c.reason = XT("The game folder %1 is missing or has no MicrosoftGame.config.").arg(QDir::toNativeSeparators(game.folder));
        return c;
    }
    if (!game.exeExists) {
        c.problem = LaunchCheck::Problem::GameFilesMissing;
        c.reason = game.executables.isEmpty()
            ? XT("MicrosoftGame.config names no executable.")
            : XT("MicrosoftGame.config names %1, but there is no such file in the game folder.").arg(game.executables.join(QStringLiteral(", ")));
        return c;
    }
    // XSEmu Reloaded: LarpCity's list of crashes names one game file that must be a given size; a copy
    // of another size crashes the game at start (0x80000003). A game without the file is not checked.
    if (!spec.speaksCoreProtocol()) {
        if (const GameTuning::GraphicsFile f = GameTuning::graphicsFile(game.folder); f.state == GameTuning::GraphicsFile::State::WrongSize) {
            c.problem = LaunchCheck::Problem::GameFilesMissing;
            c.reason = XT("%1 is %2 bytes, and it must be exactly %3 bytes: the game would crash at start. Repair the game's files to put it back.")
                           .arg(QDir::toNativeSeparators(f.path), QLocale::c().toString(f.bytes), QLocale::c().toString(GameTuning::kGraphicsFileBytes));
            return c;
        }
    }
    const quint64 avail = HardwareInfo::availableRam();
    c.needMb = launchNeedMb();
    c.freeMb = static_cast<qint64>(avail / (1024 * 1024));
    if (avail > 0 && c.freeMb < c.needMb) {
        c.problem = LaunchCheck::Problem::NotEnoughRam;
        c.reason = XT("Not enough free memory to start: %1 needs about %2 GB free and this PC has %3 GB free.")
                       .arg(game.title(), QString::number(c.needMb / 1024.0, 'f', 1), QString::number(c.freeMb / 1024.0, 'f', 1));
    }
    return c;
}

QString EmulatorController::hwndToHex(quintptr hwnd)
{
    return QString::number(static_cast<qulonglong>(hwnd), 16);
}

QStringList EmulatorController::runArguments(const QString& gameFolder, quintptr hostWindow, const QString& pipeName, const QString& settingsFile)
{
    QStringList args{QStringLiteral("run")};
    if (hostWindow != 0)
        args << QStringLiteral("--host-hwnd") << hwndToHex(hostWindow);
    if (!pipeName.isEmpty())
        args << QStringLiteral("--control-pipe") << pipeName;
    if (!settingsFile.isEmpty())
        args << QStringLiteral("--settings") << QDir::toNativeSeparators(settingsFile);
    args << QDir::toNativeSeparators(gameFolder);
    return args;
}

bool EmulatorController::start(const Game& game, quintptr hostWindow, QString* error)
{
    const LaunchCheck check = checkLaunch(game);
    if (!check.ok()) {
        if (error)
            *error = check.reason;
        return false;
    }
    if (!m_gate.acquire(ProcessGate::Owner::Game, game.title(), [this] { stop(); })) {
        if (error)
            *error = m_gate.blockedReason(ProcessGate::Action::LaunchGame);
        return false;
    }

    const RunnerSpec& spec = *runnerFor(game);
    m_runnerId = spec.id;
    m_runnerSpec = spec;
    m_gameWindow = 0;
    m_windowReady = false;
    m_recentOutput.clear();
    m_game = game;
    // a runner that has one console preset: say so in the run log when the saved setting differs
    const QString console = LaunchConfig::deviceType(m_settings, game.titleId(), spec);
    const QString chosenConsole = LaunchConfig::chosenDeviceType(m_settings, game.titleId());
    if (!spec.consoleOnly.isEmpty() && console == spec.consoleOnly && chosenConsole != console) {
        note(XT("%1 runs as %2 only, so %3 starts as %2 instead of %4.").arg(
            spec.name, LaunchConfig::consoleLabel(console), game.title(), LaunchConfig::consoleLabel(chosenConsole)));
    }
    m_stats = {};
    m_hello.reset();
    m_coreSchema.clear();
    m_coreValues = {};
    m_helloAfterMs = -1;
    m_launchClock.start();
    m_exitLine.reset();
    m_buffer.clear();
    m_stopRequested = false;
    m_killed = false;
    m_playedMs = 0;
    m_playClock.invalidate();
    if (m_freeze)
        m_freeze->reset();
    m_freezeLimit.stop();
    m_perfFrom = 0;
    m_stallsAtFreeze = -1;
    m_stallsPaused = 0;
    m_overlay = spec.canOverlay && m_settings.gameOverrides(game.titleId()).value(QStringLiteral("overlay"), m_settings.overlayDefault()).toBool();
    if (!spec.speaksCoreProtocol())
        return startRunner(spec, game, error);
    LaunchConfig::prepareTitle(m_settings, game.titleId());
    if (!LaunchConfig::prepareCoreSettings(m_settings, game.titleId(), spec))
        note(XT("Could not write the console to %1; XSEmu Core starts with the console that file already names, or Series S without it.")
                 .arg(QDir::toNativeSeparators(Paths::coreSettingsToml(game.titleId()))));

    m_pipeName = QStringLiteral("xsemu-%1-%2").arg(QCoreApplication::applicationPid()).arg(++g_pipeCounter);
    delete m_server;
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(m_pipeName);
    if (!m_server->listen(m_pipeName)) {
        if (error)
            *error = XT("Could not open the control pipe: %1").arg(m_server->errorString());
        m_gate.release(ProcessGate::Owner::Game);
        return false;
    }
    connect(m_server, &QLocalServer::newConnection, this, &EmulatorController::onNewConnection);

    auto* p = new ProcessTree(this);
    m_process = p;
    p->setProcessEnvironment(LaunchConfig::runEnvironment(QProcessEnvironment::systemEnvironment(), m_settings, game.titleId()));
    p->setWorkingDirectory(QFileInfo(m_settings.emulatorPath()).absolutePath());
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::readyReadStandardOutput, this, [this, p] {
        while (p->canReadLine())
            emit logLine(QString::fromUtf8(p->readLine()).trimmed());
    });
    connect(p, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) { onFinished(code, static_cast<int>(status)); });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            onFinished(-1, static_cast<int>(QProcess::CrashExit));
        Q_UNUSED(p);
    });

    setState(State::Booting);
    const QString coreSettings = Paths::coreSettingsToml(game.titleId());
    p->startTree(m_settings.emulatorPath(), runArguments(game.folder, hostWindow, m_pipeName, QFileInfo(coreSettings).isFile() ? coreSettings : QString()));
    m_memoryTimer.start();
    return true;
}

void EmulatorController::send(const QByteArray& line)
{
    if (m_socket && m_socket->state() == QLocalSocket::ConnectedState)
        m_socket->write(line);
}

void EmulatorController::pause()
{
    if (m_state == State::Running || m_state == State::Booting)
        send(Protocol::Command::pause());
}

void EmulatorController::resume()
{
    if (m_state == State::Paused)
        send(Protocol::Command::resume());
}

void EmulatorController::setOverlay(bool on)
{
    m_overlay = on;
    send(Protocol::Command::overlay(on));
    emit statsChanged();
}

void EmulatorController::setCoreSetting(const QString& id, const QJsonValue& value)
{
    send(Protocol::Command::set(id, value));
}

void EmulatorController::focusGame()
{
    if (m_gameWindow)
        NativeWindow::activate(m_gameWindow);
    else
        send(Protocol::Command::focus());
}

bool EmulatorController::startRunner(const RunnerSpec& spec, const Game& game, QString* error)
{
    const QString program = m_runners->status(spec.id).executable;
    const QString device = LaunchConfig::deviceType(m_settings, game.titleId(), spec);
    // the game's enabled mods, the way this runner loads them: a linked folder becomes the game's
    const QString modsRoot = Paths::modsDir();
    const ModDeploy::Plan modPlan = ModDeploy::plan(ModLibrary(modsRoot), game.titleId());
    m_runMods = modPlan.mods;
    const ModDeploy::Applied mods = ModDeploy::apply(spec, modPlan, modsRoot, game,
                                                     spec.tokens(game.folder, QDir(game.folder).filePath(game.exe), game.titleId(), device, 0), program);
    const QString folder = mods.gameFolder;
    const auto tokens = spec.tokens(folder, QDir(folder).filePath(game.exe), game.titleId(), device, 0);
    QVariantMap overrides = m_settings.gameOverrides(game.titleId());
    QString why = mods.error;
    if (why.isEmpty())
        why = spec.clearCachesOfOtherVersions();
    if (why.isEmpty())
        why = spec.writeConfig(tokens);
    if (!why.isEmpty()) {
        ModDeploy::undo(modsRoot, game.titleId());
        if (error)
            *error = why;
        m_gate.release(ProcessGate::Owner::Game);
        return false;
    }
    if (mods.files > 0 || mods.plugins > 0)
        note(XT("Mods: %1 file(s) from a linked copy of the game's folder, %2 plugin(s).").arg(mods.files).arg(mods.plugins));
    if (mods.modMenu)
        note(XT("Mods: the mod menu is beside %1 for this run (F4 opens it).").arg(spec.name));
    for (const QString& line : mods.skipped + mods.notes)
        note(line);
    // XSEmu Reloaded: larp's own loader, against this run's mods (warnings only), and what it loads
    m_runLoads.clear();
    if (ModDeploy::isLarp(spec)) {
        ModDeploy::LarpLoader loader;
        loader.program = program;
        loader.version = m_runners->status(spec.id).installedVersion;
        const QHash<QString, bool> choices = m_settings.runnerOptions(spec.id, game.titleId());
        for (const RunnerSpec::Option& option : spec.options) {
            if (option.key == QLatin1String("mfgUnlocker"))
                loader.mfgUnlocker = RunnerSpec::optionOn(option, choices);
        }
        loader.localAppData = qEnvironmentVariable("LOCALAPPDATA");
        for (const QString& line : ModDeploy::loaderWarnings(spec, modPlan, loader))
            note(line);
        m_runLoads = ModDeploy::larpLoads(modPlan, mods.modMenu, loader);
    }
    // a copy of the saves before the session (a zip with the date and time), the newest kept as set (SaveSnapshots; Saves page restores)
    m_saveSnapshot.clear();
    const QString titleData = RunnerReports::titleDataDir(QDir(spec.homeDir()).filePath(QStringLiteral("data")), game.xboxTitleId);
    if (!titleData.isEmpty()) {
        QString snapWhy;
        SaveSnapshots::Snapshot made;
        if (SaveSnapshots::take(Paths::launcherDataDir(), game.titleId(), spec.id, QDir(titleData).filePath(QStringLiteral("saves")),
                                QStringLiteral("session"), &snapWhy, &made, m_settings.saveHistoryKeep(),
                                // XSEmu Reloaded: larp's settings files of the title go with the saves
                                {QDir(titleData).filePath(QStringLiteral("settings.ini")), QDir(titleData).filePath(QStringLiteral("menu_style.ini"))},
                                // the zip is named after the game, with the date and time
                                game.title())) {
            if (!made.path.isEmpty()) {
                m_saveSnapshot = made.path;
                note(XT("Saves: copied before the session to %1.").arg(QDir::toNativeSeparators(made.path)));
                // and to the cloud folder the player picked, if any (a few KB to MB: done here, before the start)
                if (const QString cloud = m_settings.saveCloudFolder(); !cloud.isEmpty()) {
                    QString cloudWhy;
                    if (!SaveSnapshots::toCloud(made, cloud, &cloudWhy))
                        note(XT("Saves: the copy could not go to the cloud folder: %1").arg(cloudWhy));
                }
            }
        } else {
            note(XT("Saves: the copy before the session could not be made: %1").arg(snapWhy));
        }
    }
    // how the game was set up before this session, for "Back to before the last session" (SessionCheckpoint)
    if (!SessionCheckpoint::save(Paths::launcherDataDir(), game.titleId(),
                                 SessionCheckpoint::take(m_settings, ModLibrary(modsRoot), game.titleId(), spec.id, m_saveSnapshot)))
        note(XT("The note of how the game was set up before the session could not be written."));
    m_perf.clear();
    m_stallsLog = QDir(spec.homeDir()).filePath(QStringLiteral("data/stalls.log"));
    m_stallsFrom = RunnerReports::sizeOf(m_stallsLog);
    // XSEmu Reloaded, plan 3: where larp's logs of this session will be, and how far they go now
    m_session = {};
    if (ModDeploy::isLarp(spec) && m_runners) {
        const QString exe = m_runners->status(spec.id).executable;
        const QDir bin = QFileInfo(exe).absoluteDir();
        m_session.runnerId = spec.id;
        m_session.runnerVersion = m_runners->status(spec.id).installedVersion;
        m_session.titleId = game.titleId();
        m_session.startedAt = QDateTime::currentDateTime();
        m_session.riskyOn = GameTuning::riskyOptionsOn(spec, m_settings.runnerOptions(spec.id, game.titleId()));
        if (!titleData.isEmpty()) {
            m_session.crashesLog = QDir(titleData).filePath(QStringLiteral("crashes.log"));
            m_session.crashesFrom = RunnerReports::sizeOf(m_session.crashesLog);
        }
        if (!exe.isEmpty()) {
            m_session.playLog = QDir::cleanPath(bin.filePath(QStringLiteral("../logs/play.log")));
            m_session.shviLog = bin.filePath(QStringLiteral("shvi/shvi.log"));
            m_session.shviFrom = RunnerReports::sizeOf(m_session.shviLog);
        }
    }
    // XSEmu Reloaded: a Series X run gets larp's memory settings for this PC (GameTuning::balanceSeriesX),
    // reversibly; a Series S run takes them back. Before larp's files are written, so they carry them.
    if (ModDeploy::isLarp(spec)) {
        GameTuning::SeriesXPc pc;
        if (m_hardware && m_hardware->ready()) {
            pc.vramBytes = m_hardware->info().dedicatedVramBytes;
            pc.ramBytes = m_hardware->info().totalRamBytes;
        }
        if (PcScan::Result scan; PcScan::load(Paths::launcherDataDir(), &scan)) {
            pc.displayWidth = scan.display.width;
            pc.displayHeight = scan.display.height;
            if (!pc.vramBytes)
                pc.vramBytes = scan.vramBytes;
            if (!pc.ramBytes)
                pc.ramBytes = scan.ramBytes;
        }
        if (const QString line = GameTuning::balanceSeriesX(m_settings, game.titleId(), spec, device, pc); !line.isEmpty())
            note(line);
    }
    // XSEmu Reloaded: the settings larp's own files hold go there, with the game closed, and not
    // through the environment (which would win over the file and the F10 menu); read back at the end
    QSet<QString> viaFile;
    m_larpData.clear();
    m_larpVersion.clear();
    const QString larpVersion = LarpSettingsSync::appliesTo(spec.id) ? m_runners->status(spec.id).installedVersion : QString();
    if (LarpSettingsSync::appliesTo(spec.id) && !titleData.isEmpty() && !LarpSettingsSync::declined(m_settings, spec.id, game.titleId())) {
        m_larpVersion = larpVersion;
        // the first time, what reached the game before becomes the launcher's choice (Undo on Game details)
        if (const LarpSettingsSync::Migration moved = LarpSettingsSync::migrateOnce(m_settings, spec, m_larpVersion, game.titleId(), titleData); moved.done)
            note(XT("larp's settings are kept in its own files from now on (copies: *.antes-sincronizar.bak). Changed in them: %1")
                     .arg(moved.changes.isEmpty() ? XT("nothing") : moved.changes.join(QStringLiteral(", "))));
        // what the F10 menu changed since the launcher last looked (a run outside it) comes next
        LarpSettingsSync::adopt(m_settings, spec, game.titleId(), LarpSettingsSync::readBack(spec, m_larpVersion, titleData));
        const LarpSettingsSync::Written written =
            LarpSettingsSync::writeBeforeLaunch(spec, m_larpVersion, titleData, m_settings.gameOverrides(game.titleId()),
                                                m_settings.runnerOptions(spec.id, game.titleId()), tokens);
        for (const QString& line : written.notes)
            note(line);
        viaFile = written.viaFile;
        LarpSettingsSync::remember(m_settings, spec, game.titleId(), LarpSettingsSync::readBack(spec, m_larpVersion, titleData));
        m_larpData = titleData;
    }
    overrides = m_settings.gameOverrides(game.titleId());
    const QHash<QString, bool> choices = m_settings.runnerOptions(spec.id, game.titleId());
    QProcessEnvironment environment = spec.processEnvironment(tokens, choices, true, overrides, viaFile);
    // the base variables larp's files took over, wherever the files do not hold them (declined, an unknown larp)
    for (const auto& [name, value] : LarpSettingsSync::environmentStillNeeded(m_settings, spec, larpVersion, game.titleId(), titleData, viaFile)) {
        if (!environment.contains(name))
            environment.insert(name, value);
    }
    // a game's own controls file (the controlsFile setting) starts as a copy of the shared one
    if (const QString controls = environment.value(QStringLiteral("LARP_CONTROLS_INI")); !controls.isEmpty()
        && QDir::cleanPath(QDir::fromNativeSeparators(controls)) != QDir::cleanPath(ControlsIni::sharedFile(spec.homeDir()))) {
        if (ControlsIni::ensureGameFile(QDir::fromNativeSeparators(controls), ControlsIni::sharedFile(spec.homeDir())))
            note(XT("Controls: this game's own file, %1.").arg(QDir::toNativeSeparators(controls)));
    }
    // XSEmu Reloaded, plan 6: the one session the player chose to diagnose; it is disarmed as it starts, so a
    // launcher that does not see its end does not diagnose the next one too
    m_deep = !m_session.runnerId.isEmpty() && DeepDiagnosis::armed(m_settings, game.titleId());
    if (m_deep) {
        DeepDiagnosis::prepare(environment);
        DeepDiagnosis::disarm(m_settings, game.titleId());
    }
#ifdef Q_OS_WIN
    // the mod menu keeps the player's settings, saved cars and places outside the runner (ModMenu)
    ModMenu::addEnvironment(spec.id, modsRoot, &environment);
#endif
    // XSEmu Reloaded: the same program with its F10 menu in the player's language, when that option is on
    const TranslatedMenu::Choice menu = TranslatedMenu::choose(spec, program, m_runners->status(spec.id).installedVersion, choices);
    TranslatedMenu::addEnvironment(menu, &environment);
    if (menu.translated)
        note(XT("%1 runs with its F10 menu translated: %2.").arg(spec.name, QDir::toNativeSeparators(menu.program)));
    else if (!menu.note.isEmpty())
        note(menu.note);
    QString start = menu.program;
    QStringList arguments = spec.runArguments(tokens, choices, overrides);
#ifdef Q_OS_LINUX
    if (WineLauncher::isWindowsProgram(program)) {
        const WineLauncher::Launch wine = WineLauncher::forRunner(spec, m_settings, environment);
        if (!wine.problem.isEmpty()) {
            ModDeploy::undo(modsRoot, game.titleId());
            if (error)
                *error = wine.problem;
            m_gate.release(ProcessGate::Owner::Game);
            return false;
        }
        note(XT("%1 runs through %2, in the prefix %3.").arg(spec.name, wine.choice.why, wine.prefix));
        // the runner is a Windows program: every path it is given is on Wine's Z: drive
        const WineLauncher::RunnerCall call = WineLauncher::windowsCall(spec, tokens, choices, overrides);
        const WineLauncher::Wrapped w = WineLauncher::wrap(wine.choice, spec, wine.prefix, start, call.arguments, call.environment, wine.gpuVendorId,
                                                           WineLauncher::sharedFolders(spec, folder), tokens, wine.found);
        environment = w.environment;
        start = w.program;
        arguments = w.arguments;
    }
#endif
    auto* p = new ProcessTree(this);
    m_process = p;
    p->setProcessEnvironment(environment);
    p->setWorkingDirectory(QFileInfo(program).absolutePath());
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::readyReadStandardOutput, this, [this, p] {
        while (p->canReadLine())
            onRunnerOutput(QString::fromUtf8(p->readLine()).trimmed());
    });
    connect(p, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) { onFinished(code, static_cast<int>(status)); });
    connect(p, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            onFinished(-1, static_cast<int>(QProcess::CrashExit));
    });
    m_windowReady = spec.windowReadyLine.isEmpty();
    m_killTimer.setInterval(spec.stopGraceMs);
    setState(State::Booting);
    p->startTree(start, arguments);
    m_ramFreeMinMb = -1;
    m_gpuMemory.reset();
    if (!spec.speaksCoreProtocol())
        m_gpuMemory = std::make_unique<GpuProcessMemory>(p->processId());
    m_present.reset();
    m_presentError.clear();
    m_presentStart = PresentWatch::Start::NotSupported;
    m_memoryTimer.setInterval(m_deep ? DeepDiagnosis::kPollMs : kMemoryPollMs);
    if (m_deep) {
        if (m_gpuMemory)
            m_gpuMemory->setKept(DeepDiagnosis::kVramKept);
        m_present = std::make_unique<PresentWatch>();
        m_presentStart = m_present->start(&m_presentError);
        if (m_presentStart != PresentWatch::Start::Started)
            m_present.reset();
        note(m_presentStart == PresentWatch::Start::Started ? XT("Deep diagnosis: on for this session, with the frames to the screen measured.")
                                                            : XT("Deep diagnosis: on for this session, without the frames to the screen."));
    }
    m_windowTimer.start();
    m_memoryTimer.start();
    m_titleTimer.start();
    pollMemory();
    sessionExtras(true);
    return true;
}

void EmulatorController::sessionExtras(bool on, int exitCode)
{
    // the player's own script for the start or the end of a run: beside the game, never holding it up
    const QString event = on ? QStringLiteral("start") : QStringLiteral("end");
    const QString script = SessionScripts::scriptFor(m_settings.gameOverrides(m_game.titleId()), event,
                                                     on ? m_settings.scriptStart() : m_settings.scriptEnd());
    if (!script.isEmpty()) {
        if (!m_scripts) {
            m_scripts = new SessionScripts(this);
            connect(m_scripts, &SessionScripts::output, this, &EmulatorController::note);
        }
        QProcessEnvironment vars;
        vars.insert(QStringLiteral("XSEMU_TITLE_ID"), m_game.titleId());
        vars.insert(QStringLiteral("XSEMU_GAME"), QDir::toNativeSeparators(m_game.folder));
        vars.insert(QStringLiteral("XSEMU_GAME_NAME"), m_game.title());
        vars.insert(QStringLiteral("XSEMU_RUNNER"), m_runnerId);
        vars.insert(QStringLiteral("XSEMU_PID"), m_process ? QString::number(m_process->processId()) : QString());
        vars.insert(QStringLiteral("XSEMU_MODS"), m_runMods.join(QLatin1Char(',')));
        if (!on)
            vars.insert(QStringLiteral("XSEMU_EXIT_CODE"), QString::number(exitCode));
        QString why;
        if (!m_scripts->run(script, event, vars, &why) && !why.isEmpty())
            note(why);
    }
    // the pause menu's chord (Back + Start held): the pads are read ten times a second, only while a game runs
    if (on && m_settings.gamepadMenu()) {
        if (!m_pad) {
            m_pad = new GamepadInput(this);
            connect(m_pad, &GamepadInput::menuChord, this, &EmulatorController::gamepadMenuRequested);
        }
        if (m_pad->available())
            m_pad->start(100);
    } else if (!on && m_pad) {
        m_pad->stop();
    }
#ifdef Q_OS_WIN
    // the display and the PC stay awake while the game runs: a gamepad does not count as input to Windows
    if (on && m_settings.keepAwake()) {
        SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
        m_keptAwake = true;
    } else if (!on && m_keptAwake) {
        SetThreadExecutionState(ES_CONTINUOUS);
        m_keptAwake = false;
    }
#endif
    syncDiscord(on);
}

void EmulatorController::refreshDiscordPresence()
{
    if (isActive() && !(m_discord && m_discord->active()))
        syncDiscord(true);
}

void EmulatorController::syncDiscord(bool on)
{
    // the game's own Discord application when it has one, else the general one; Advanced's own ID wins.
    // A start with another ID closes the pipe and opens it again (DiscordPresence::start), only at Play.
    const QString discordId = DiscordPresence::clientIdFor(m_settings.discordClientId(), DiscordPresence::appIdForGame(m_game.titleId()));
    if (on && m_settings.discordPresence() && !discordId.isEmpty()) {
        if (!m_discord)
            m_discord = new DiscordPresence(this);
        // the game's name and its cover only: nothing about the launcher
        const DiscordPresence::Art art = DiscordPresence::artFor(m_game.title(), m_coverUrl ? m_coverUrl(m_game.titleId()) : QString(),
                                                                 m_settings.discordCoverAsset());
        m_discord->start(discordId, m_game.title(), QDateTime::currentDateTime(), art, DiscordPresence::shapeFor(m_settings.discordStatusText()));
    } else if (!on && m_discord) {
        m_discord->stop();
    }
}

void EmulatorController::pollTitle()
{
    if (!m_process || !m_gameWindow || m_state != State::Running)
        return;
    const ProgressParsers::TitleStats t = ProgressParsers::windowTitle(NativeWindow::title(m_gameWindow));
    bool changed = false;
    if (t.fps >= 0) {
        m_stats.fps = t.fps;
        m_stats.frameMs = t.msPerFrame >= 0 ? std::optional<double>(t.msPerFrame) : std::nullopt;
        // while it loads pipelines the rate says nothing about play
        if (!t.loadingPipelines && m_playClock.elapsed() >= m_perfFrom)
            m_perf.add(t.fps, t.msPerFrame);
        changed = true;
    }
    if (t.pipelinesTotal > 0) {
        m_stats.pipelines = t.pipelinesTotal;
        m_stats.compiling = t.loadingPipelines ? std::optional<qint64>(qMax<qint64>(0, t.pipelinesTotal - t.pipelinesDone)) : std::optional<qint64>(0);
        changed = true;
    }
    if (changed) {
        m_stats.sample = ++m_statsSamples;
        emit statsChanged();
    }
}

void EmulatorController::onRunnerOutput(const QString& line)
{
    if (line.isEmpty())
        return;
    emit logLine(line);
    m_recentOutput << line;
    if (m_recentOutput.size() > 40)
        m_recentOutput.removeFirst();
    if (!m_windowReady && line.contains(runner().windowReadyLine))
        m_windowReady = true;
}

void EmulatorController::note(const QString& line)
{
    emit logLine(line);
    m_recentOutput << line;
    QDir().mkpath(Paths::logsDir(m_game.titleId()));
    QFile log(QDir(Paths::logsDir(m_game.titleId())).filePath(QStringLiteral("launcher.log")));
    if (log.open(QIODevice::WriteOnly | QIODevice::Append))
        log.write((QDateTime::currentDateTime().toString(Qt::ISODate) + QLatin1Char(' ') + line + QLatin1Char('\n')).toUtf8());
}

void EmulatorController::saveCoreSetting(const QString& id, const QJsonValue& value)
{
    const QString path = Paths::coreSettingsToml(m_game.titleId());
    if (id.isEmpty() || !(value.isBool() || value.isDouble() || value.isString())) {
        note(QStringLiteral("XSEmu Core reported setting \"%1\" with a value that cannot be saved.").arg(id));
        return;
    }
    if (!TitleConfig(path).set(id, value.toVariant()))
        note(XT("Could not save the XSEmu Core setting %1 to %2.").arg(id, QDir::toNativeSeparators(path)));
    LaunchConfig::followCoreSetting(m_settings, m_game.titleId(), id, value.toVariant());
}

void EmulatorController::pollGameWindow()
{
    if (!m_process || m_state == State::Stopping || !m_windowReady)
        return;
    if (m_gameWindow && NativeWindow::exists(m_gameWindow))
        return;
    // the window may also be replaced (a runner respawns its engine when the title relaunches)
    const quintptr w = NativeWindow::findTopLevel(m_process->pids());
    if (w == m_gameWindow)
        return;
    m_gameWindow = w;
    if (w && m_state == State::Booting) {
        m_playClock.start();
        setState(State::Running);
    }
    emit gameWindowChanged();
}

void EmulatorController::stop()
{
    if (!m_process || m_process->state() == QProcess::NotRunning || m_stopRequested)
        return;
    unfreeze(); // a frozen game cannot close itself: it is thawed first
    m_stopRequested = true;
    setState(State::Stopping);
    const RunnerSpec& spec = runner();
    if (m_socket && m_socket->state() == QLocalSocket::ConnectedState)
        send(Protocol::Command::stop());
    else if (m_gameWindow && (spec.stop == RunnerSpec::Stop::CloseWindow || spec.stop == RunnerSpec::Stop::SysCommandClose))
        NativeWindow::requestClose(m_gameWindow, spec.stop == RunnerSpec::Stop::SysCommandClose);
    else if (spec.stop == RunnerSpec::Stop::Kill)
        m_killTimer.setInterval(0);
    else
        m_process->terminateTree();
    m_killTimer.start();
}

void EmulatorController::forceStop()
{
    if (!m_process || m_process->state() == QProcess::NotRunning)
        return;
    unfreeze();
    m_stopRequested = true;
    setState(State::Stopping);
    note(XT("Force close: the runner is ended now."));
    m_killTimer.stop();
    m_killTimer.setInterval(0);
    m_killTimer.start();
}

void EmulatorController::onNewConnection()
{
    while (QLocalSocket* s = m_server->nextPendingConnection()) {
        if (m_socket) {
            s->disconnectFromServer();
            s->deleteLater();
            continue;
        }
        m_socket = s;
        connect(s, &QLocalSocket::readyRead, this, &EmulatorController::onSocketReadyRead);
        connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
        if (m_overlay)
            send(Protocol::Command::overlay(true));
        if (m_stopRequested)
            send(Protocol::Command::stop());
    }
}

void EmulatorController::onSocketReadyRead()
{
    if (!m_socket)
        return;
    m_buffer += m_socket->readAll();
    qsizetype nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(nl);
        m_buffer.remove(0, nl + 1);
        handle(Protocol::parse(line));
    }
}

void EmulatorController::handle(const Protocol::Event& ev)
{
    if (const auto* h = std::get_if<Protocol::Hello>(&ev)) {
        m_hello = *h;
        m_helloAfterMs = m_launchClock.isValid() ? m_launchClock.elapsed() : 0;
        const QString console = LaunchConfig::deviceType(m_settings, m_game.titleId(), runner());
        if (h->proto >= 2 && !h->deviceType.isEmpty() && h->deviceType != console)
            note(XT("XSEmu Core started as %1, not the %2 this game's Console choice asks for: check console.profile in %3.")
                     .arg(LaunchConfig::consoleLabel(h->deviceType), LaunchConfig::consoleLabel(console),
                          QDir::toNativeSeparators(Paths::coreSettingsToml(m_game.titleId()))));
        emit helloReceived();
    } else if (const auto* s = std::get_if<Protocol::State>(&ev)) {
        if (m_stopRequested)
            return;
        switch (s->state) {
        case Protocol::GameState::Booting: setState(State::Booting); break;
        case Protocol::GameState::Running:
            if (!m_playClock.isValid())
                m_playClock.start();
            setState(State::Running);
            break;
        case Protocol::GameState::Paused: setState(State::Paused); break;
        case Protocol::GameState::Stopping: setState(State::Stopping); break;
        case Protocol::GameState::Unknown: break;
        }
    } else if (const auto* st = std::get_if<Protocol::Stats>(&ev)) {
        const qint64 held = m_stats.heldBytes;
        m_stats = Stats{st->fps, st->frameMs, st->ramFreeMb, st->vramUsedMb, st->vramBudgetMb, st->stalls, st->worstMs, st->pipelines, st->compiling, held, ++m_statsSamples};
        emit statsChanged();
    } else if (const auto* k = std::get_if<Protocol::Key>(&ev)) {
        emit keyPressed(k->key);
    } else if (const auto* e = std::get_if<Protocol::Exit>(&ev)) {
        m_exitLine = *e;
    } else if (const auto* all = std::get_if<Protocol::Settings>(&ev)) {
        m_coreSchema = all->schema;
        m_coreValues = all->values;
        m_settings.setCoreSettingsSchema(all->schemaJson);
        emit coreSettingsChanged();
    } else if (const auto* changed = std::get_if<Protocol::Setting>(&ev)) {
        m_coreValues.insert(changed->id, changed->value);
        saveCoreSetting(changed->id, changed->value);
        emit coreSettingsChanged();
    } else if (const auto* refused = std::get_if<Protocol::SettingError>(&ev)) {
        note(XT("XSEmu Core did not apply setting %1: %2").arg(refused->id, refused->message));
        emit coreSettingError(refused->id, refused->message);
    }
}

void EmulatorController::pollMemory()
{
    if (!m_process)
        return;
    const qint64 held = m_process->heldBytes();
    bool changed = held != m_stats.heldBytes;
    m_stats.heldBytes = held;
    if (!runner().speaksCoreProtocol()) {
        // a runner reports nothing to us: show the free RAM we measure ourselves
        const qint64 freeMb = static_cast<qint64>(HardwareInfo::availableRam() / (1024 * 1024));
        changed = changed || m_stats.ramFreeMb != freeMb;
        m_stats.ramFreeMb = freeMb;
        if (freeMb > 0)
            m_ramFreeMinMb = m_ramFreeMinMb < 0 ? freeMb : qMin(m_ramFreeMinMb, freeMb);
        if (m_gpuMemory)
            m_gpuMemory->sample();
        if (m_present)
            m_present->notePids(m_process->pids());
    }
    if (changed)
        emit statsChanged();
}

void EmulatorController::onFinished(int exitCode, int exitStatus)
{
    if (m_state == State::Idle)
        return;
    // read whatever the pipe still holds (the exit line is the last thing written)
    if (m_socket) {
        m_socket->waitForReadyRead(50);
        onSocketReadyRead();
    }
    if (m_freeze)
        m_freeze->resume(); // whatever ended the run, nothing of it stays frozen
    m_freezeLimit.stop();
    m_killTimer.stop();
    m_killTimer.setInterval(kStopGraceMs);
    m_memoryTimer.stop();
    m_windowTimer.stop();
    m_titleTimer.stop();
    sessionExtras(false, exitCode);
    if (m_gameWindow) {
        m_gameWindow = 0;
        emit gameWindowChanged();
    }

    if (!runner().speaksCoreProtocol()) {
        QString why;
        if (!ModDeploy::undo(Paths::modsDir(), m_game.titleId(), &why))
            note(XT("The mods could not all be taken out after the run (the next Play tries again): %1").arg(why));
    }

    ExitInfo info;
    info.game = m_game;
    info.exitCode = exitCode;
    info.killed = m_killed;
    info.at = QDateTime::currentDateTime();
    if (m_playClock.isValid())
        info.playedSeconds = (m_freeze ? m_freeze->playedMs(m_playClock.elapsed()) : m_playClock.elapsed()) / 1000;
    if (!runner().speaksCoreProtocol()) {
        const RunnerReports::SessionPerf::Summary perf = m_perf.summary();
        if (perf.samples > 0) {
            info.fpsAverage = perf.average;
            info.fpsLow1 = perf.low1;
            info.dips = perf.dips;
            info.worstMs = perf.worstMs;
        }
        if (!m_stallsLog.isEmpty() && QFileInfo::exists(m_stallsLog))
            info.stalls = qMax(0, RunnerReports::stallsSince(m_stallsLog, m_stallsFrom) - m_stallsPaused);
        info.saveSnapshot = m_saveSnapshot;
        info.loaded = m_runLoads;
        info.ramFreeMinMb = m_ramFreeMinMb;
        if (m_gpuMemory)
            info.vramSamples = m_gpuMemory->samples();
        if (m_deep) {
            DeepDiagnosis::Measured measured;
            measured.present = m_presentStart;
            measured.presentError = m_presentError;
            if (m_present)
                measured.counts = m_present->stop();
            measured.vramSamples = info.vramSamples;
            m_session.deep = DeepDiagnosis::block(measured);
            // the classifier reads the usual last samples, as for any session
            info.vramSamples = info.vramSamples.mid(qMax<qsizetype>(0, info.vramSamples.size() - GpuProcessMemory::kKept));
        }
        m_present.reset();
        m_deep = false;
        m_memoryTimer.setInterval(kMemoryPollMs);
        m_gpuMemory.reset();
        // XSEmu Reloaded: what the F10 menu changed this session becomes the game's choice, so the
        // next Play writes the same; a launcher change made while it ran is kept for the next Play
        if (!m_larpData.isEmpty()) {
            const QStringList taken = LarpSettingsSync::adopt(m_settings, runner(), m_game.titleId(),
                                                              LarpSettingsSync::readBack(runner(), m_larpVersion, m_larpData));
            if (!taken.isEmpty())
                note(XT("Settings changed in the F10 menu, kept for the next Play: %1.").arg(taken.join(QStringLiteral(", "))));
            m_larpData.clear();
        }
        m_perf.clear();
    }
    if (m_exitLine) {
        info.sawExitLine = true;
        info.message = m_exitLine->message;
        switch (m_exitLine->reason) {
        case Protocol::ExitReason::Stopped: info.kind = ExitInfo::Kind::Stopped; break;
        case Protocol::ExitReason::TitleExit: info.kind = ExitInfo::Kind::TitleExit; break;
        case Protocol::ExitReason::Crash: info.kind = ExitInfo::Kind::Crash; break;
        case Protocol::ExitReason::DeviceRemoved: info.kind = ExitInfo::Kind::DeviceRemoved; break;
        case Protocol::ExitReason::Error: info.kind = ExitInfo::Kind::Error; break;
        case Protocol::ExitReason::Unknown: info.kind = ExitInfo::Kind::Crash; break;
        }
        if (m_exitLine->code != 0 && exitCode == 0)
            info.exitCode = m_exitLine->code;
    } else if (m_stopRequested) {
        info.kind = ExitInfo::Kind::Stopped;
    } else if (!runner().speaksCoreProtocol() && exitStatus == static_cast<int>(QProcess::NormalExit)) {
        // third-party runners: 0 normal, 1 a setup error, DXGI_ERROR_DEVICE_REMOVED, anything else a crash
        const quint32 code = static_cast<quint32>(exitCode);
        QString error;
        for (auto it = m_recentOutput.crbegin(); it != m_recentOutput.crend() && error.isEmpty(); ++it) {
            if (it->startsWith(QLatin1String("Error:")))
                error = it->mid(6).trimmed();
        }
        if (code == 0)
            info.kind = ExitInfo::Kind::TitleExit;
        else if (code == 0x887A0005u)
            info.kind = ExitInfo::Kind::DeviceRemoved;
        else if (code == 1)
            info.kind = ExitInfo::Kind::Error;
        else
            info.kind = ExitInfo::Kind::Crash;
        info.message = !error.isEmpty() ? error : (code == 0 ? QString() : m_recentOutput.mid(qMax(0, int(m_recentOutput.size()) - 3)).join(QLatin1Char('\n')));
    } else if (exitCode == -1 && exitStatus == static_cast<int>(QProcess::CrashExit) && m_process && m_process->error() == QProcess::FailedToStart) {
        info.kind = ExitInfo::Kind::Error;
        info.message = XT("XSEmu Core could not be started: %1").arg(m_process->errorString());
    } else {
        info.kind = ExitInfo::Kind::Crash;
    }

    // XSEmu Reloaded, plan 3: larp's session report, read from its logs now that the game is closed
    if (!m_session.runnerId.isEmpty()) {
        using K = ExitInfo::Kind;
        SessionReport::Session& r = m_session;
        r.endedBy = info.kind == K::Crash ? QStringLiteral("crash")
                  : info.kind == K::DeviceRemoved ? QStringLiteral("deviceRemoved")
                  : info.kind == K::TitleExit ? QStringLiteral("byItself")
                  : info.kind == K::Stopped ? QStringLiteral("stopped") : QStringLiteral("error");
        r.exitCode = static_cast<quint32>(info.exitCode);
        r.runSeconds = info.playedSeconds;
        r.at = info.at;
        r.loaded = info.loaded;
        r.vramSamples = info.vramSamples;
        r.ramFreeMinMb = info.ramFreeMinMb;
        r.stalls = info.stalls;
        r.fpsAverage = info.fpsAverage;
        r.fpsLow1 = info.fpsLow1;
        if (m_hardware && m_hardware->ready()) {
            r.vramCardBytes = static_cast<qint64>(m_hardware->info().dedicatedVramBytes);
            r.gpuVendor = m_hardware->info().gpuVendorId;
        }
        info.report = SessionReport::build(r);
        QString why;
        if (!SessionReport::save(Paths::launcherDataDir(), m_game.titleId(), info.report, &why))
            note(XT("The session's report could not be saved: %1").arg(why));
        m_session = {};
    }

    if (m_playClock.isValid())
        m_settings.addPlayTime(m_game.titleId(), info.playedSeconds, info.at);
    // the adaptive memory budget learns from the session (Settings → While playing, off by default)
    if (m_settings.adaptiveMemory() && m_runnerId.startsWith(QLatin1String("larp")) && m_playClock.isValid()) {
        SessionLearning::Session session;
        session.at = info.at;
        session.minutes = int(info.playedSeconds / 60);
        session.stalls = qMax(0, info.stalls);
        session.exitCode = info.exitCode;
        bool moved = false;
        const int level = SessionLearning::learn(m_settings, Paths::launcherDataDir(), m_game.titleId(), m_runnerId, session, &moved);
        if (moved)
            note(level == 0 ? XT("Adaptive memory: the game is back to its own memory settings.")
                            : XT("Adaptive memory: the game now runs at step %1 of %2 (Game details shows the changes).").arg(level).arg(SessionLearning::kLevels));
    }

    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    if (m_process) {
        m_process->disconnect(this);
        m_process->deleteLater();
        m_process = nullptr;
    }
    m_lastExit = info;
    m_gate.release(ProcessGate::Owner::Game);
    setState(State::Idle);
    emit exited(info);
}

void EmulatorController::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    m_gate.setPaused(s == State::Paused);
    // a runner in its own window has the PC to itself while it plays: the launcher steps aside
    // (a protocol Core draws inside the launcher's own view, which must stay live)
    if (s == State::Running && m_runnerSpec && !m_runnerSpec->speaksCoreProtocol())
        QuietMode::enter();
    else if (s == State::Idle)
        QuietMode::leave();
    emit stateChanged(s);
}

void EmulatorController::simulateForScreenshot(State state, const Game& game, const Stats& stats)
{
    m_game = game;
    const RunnerSpec* spec = runnerFor(game);
    m_runnerId = spec ? spec->id : QString();
    m_runnerSpec = spec ? std::optional<RunnerSpec>(*spec) : std::nullopt;
    m_stats = stats;
    if (state != State::Idle && m_gate.isFree())
        m_gate.acquire(ProcessGate::Owner::Game, game.title(), [this] { simulateForScreenshot(State::Idle, m_game, {}); });
    if (state == State::Idle)
        m_gate.release(ProcessGate::Owner::Game);
    setState(state);
    emit statsChanged();
}

// XSEmu Reloaded: Pause by freezing the run's processes (GamePause)
bool EmulatorController::canFreeze() const
{
    // the setting last: it is the one check that reads the settings store
    return m_state == State::Running && !m_stopRequested && m_process && m_process->state() != QProcess::NotRunning
        && m_runnerSpec && !m_runnerSpec->speaksCoreProtocol() && m_settings.gamePause();
}

void EmulatorController::setFreezer(std::unique_ptr<ProcessFreezer> freezer)
{
    if (m_freeze)
        m_freeze->resume();
    m_freeze = std::make_unique<GamePause>(std::move(freezer));
}

bool EmulatorController::freeze()
{
    if (!canFreeze())
        return false;
    if (!m_freeze)
        m_freeze = std::make_unique<GamePause>();
    // the runner itself first, then what it started; the launcher is never among them
    QList<qint64> pids{m_process->processId()};
    for (const qint64 pid : m_process->pids()) {
        if (!pids.contains(pid))
            pids << pid;
    }
    const GamePause::Result result = m_freeze->pause(pids, QCoreApplication::applicationPid());
    if (result != GamePause::Result::Paused) {
        if (result == GamePause::Result::Failed)
            note(XT("The game could not be paused: Windows did not let its processes be frozen. Nothing was changed."));
        return false;
    }
    if (!m_stallsLog.isEmpty() && QFileInfo::exists(m_stallsLog))
        m_stallsAtFreeze = RunnerReports::stallsSince(m_stallsLog, m_stallsFrom);
    const qint64 limitMs = qint64(m_settings.gamePauseLimitMinutes()) * 60 * 1000;
    m_freeze->setLimitMs(limitMs);
    if (limitMs > 0)
        m_freezeLimit.start(int(qMin<qint64>(limitMs, std::numeric_limits<int>::max())));
    note(XT("Game paused: its processes are frozen."));
    setState(State::Paused);
    emit frozenChanged(true);
    return true;
}

bool EmulatorController::unfreeze()
{
    if (!frozen())
        return true;
    m_freezeLimit.stop();
    const bool ok = m_freeze->resume();
    if (!ok)
        note(XT("Not every process of the game answered the resume; if it stays still, close it from the game menu."));
    else
        note(XT("Game resumed."));
    // the runner's frame counter still spans the pause for a moment, and larp may log the pause as a stall
    if (m_playClock.isValid())
        m_perfFrom = m_playClock.elapsed() + kThawSettleMs;
    if (m_stallsAtFreeze >= 0) {
        const int before = m_stallsAtFreeze;
        m_stallsAtFreeze = -1;
        QTimer::singleShot(kThawSettleMs, this, [this, before] {
            if (!m_stallsLog.isEmpty() && QFileInfo::exists(m_stallsLog) && m_state != State::Idle)
                m_stallsPaused += qMax(0, RunnerReports::stallsSince(m_stallsLog, m_stallsFrom) - before);
        });
    }
    if (m_state == State::Paused)
        setState(State::Running);
    emit frozenChanged(false);
    return ok;
}
