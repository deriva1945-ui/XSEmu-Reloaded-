#pragma once

#include "Game.h"
#include "ProcessTree.h"
#include "Protocol.h"
#include "Runner.h"

#include <functional>
#include <QLocalSocket>

#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QProcessEnvironment>
#include <QTimer>

#include "GpuProcessMemory.h"
#include "HardwareInfo.h"
#include "RunnerReports.h"
#include "SessionReport.h"

#include <memory>
#include <optional>

class AppSettings;
class DiscordPresence;
class SessionScripts;
class ProcessGate;
class QLocalServer;
class RunnerManager;

// Game runs: the one game process tree, XSEmu.exe "run" with its control pipe and what it reports, or
// a third-party runner (RunnerSpec) started hidden, whose own top-level window we find by process.
//
//   auto check = emu.checkLaunch(game);          // why it cannot start, if it cannot
//   if (check.ok()) emu.start(game, hostWidget->winId());
//   connect(&emu, &EmulatorController::stateChanged, ...);   // Idle/Booting/Running/Paused/Stopping
//   connect(&emu, &EmulatorController::statsChanged, ...);   // emu.stats()
//   connect(&emu, &EmulatorController::exited, ...);         // emu.lastExit()
//   connect(&emu, &EmulatorController::coreSettingsChanged, ...); // emu.coreSettingValues(), saved per game
class EmulatorController : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Booting, Running, Paused, Stopping };
    Q_ENUM(State)

    static constexpr qint64 kRamFloorMb = 1024;     // memwatch stops a run below this
    static constexpr int kStopGraceMs = 5000;

    struct Stats {
        std::optional<double> fps;
        std::optional<double> frameMs;
        std::optional<qint64> ramFreeMb;
        std::optional<qint64> vramUsedMb;
        std::optional<qint64> vramBudgetMb;
        std::optional<qint64> stalls;
        std::optional<double> worstMs;
        std::optional<qint64> pipelines;
        std::optional<qint64> compiling;
        qint64 heldBytes = -1; // private memory of the XSEmu tree (-1: unknown)
        quint64 sample = 0;    // which protocol stats message these are; grows across runs, 0: none yet
    };

    struct ExitInfo {
        enum class Kind { Stopped, TitleExit, Crash, DeviceRemoved, Error };
        Kind kind = Kind::Stopped;
        int exitCode = 0;
        QString message;     // the emulator's message (crash module, removal reason, boot error)
        bool killed = false; // the tree was killed after the stop grace period
        bool sawExitLine = false;
        Game game;
        qint64 playedSeconds = 0;
        QDateTime at;
        QString hint;        // what may help, known outside the run (a runner's setup step not set); said after the message
        // XSEmu Reloaded: a third-party runner's session, from its window title once a second and its
        // stalls.log (RunnerReports); -1 when nothing was measured
        double fpsAverage = -1;
        double fpsLow1 = -1;
        int dips = 0;
        double worstMs = -1;
        int stalls = -1;
        QString saveSnapshot; // the copy of the saves taken before the session, when one was
        QStringList loaded;   // XSEmu Reloaded: what larp loaded this session (ModDeploy::larpLoads)
        // XSEmu Reloaded, plan 3: the game's video memory in the session's last samples (bytes, -1 not
        // read) and the least free system memory seen while it played (MB, -1 unknown)
        QList<qint64> vramSamples;
        qint64 ramFreeMinMb = -1;
        // XSEmu Reloaded, plan 3: larp's session report (SessionReport::build), saved in
        // <launcher data>/sessions/<id>.report.json; empty for other runners
        QJsonObject report;
    };

    struct LaunchCheck {
        enum class Problem { None, NoRunner, EmulatorMissing, EmulatorTooOld, RunnerNotInstalled, RunnerMustUpdate, RunnerRuntimeMissing, GameFilesMissing, Busy, OtherEmulatorRunning, NotEnoughRam };
        Problem problem = Problem::None;
        QString reason;          // a human sentence, empty when ok
        QStringList processes;   // OtherEmulatorRunning: "name pid"
        QString marker;          // OtherEmulatorRunning: the busy marker file, when it exists
        qint64 needMb = 0;       // NotEnoughRam: launch need + floor
        qint64 freeMb = 0;
        bool ok() const { return problem == Problem::None; }
    };

    EmulatorController(AppSettings& settings, ProcessGate& gate, QObject* parent = nullptr);
    ~EmulatorController() override;

    // Runners come from here, custom ones included; without it only the curated list is known.
    void setRunners(RunnerManager* runners) { m_runners = runners; }
    // XSEmu Reloaded: the public address of a game's cover, for Discord's presence (CoverArtService).
    void setCoverUrl(std::function<QString(const QString& titleId)> coverUrl) { m_coverUrl = std::move(coverUrl); }
    // XSEmu Reloaded, plan 3: the PC's GPU as the launcher read it once (HardwareMonitor), for the
    // session report's video memory; without it the report has no card size.
    void setHardware(const HardwareMonitor* hardware) { m_hardware = hardware; }
    // The runner a game would start with now (RunnerManager::runnerFor); nullptr when there is none,
    // so the player has to pick one first. Without a RunnerManager: the game's choice, if curated.
    const RunnerSpec* runnerFor(const Game& game) const;
    // The runner of the current (or last) run; a nameless one that runs nothing before the first run.
    const RunnerSpec& runner() const;
    bool canPause() const { return runner().canPause; }
    bool canOverlay() const { return runner().canOverlay; }
    // A third-party runner's own game window once it is up (0 before, and always 0 for XSEmu).
    quintptr gameWindow() const { return m_gameWindow; }

    LaunchCheck checkLaunch(const Game& game) const;
    // Free RAM a launch needs: the 1 GB floor plus AppSettings::launchNeedMb() (0 unless set).
    qint64 launchNeedMb() const;

    // Start the game. hostWindow is the native handle of the in-game view's host widget (0: the
    // emulator opens its own window). Returns false with *error set when it cannot start.
    bool start(const Game& game, quintptr hostWindow = 0, QString* error = nullptr);
    void pause();
    void resume();
    void stop();
    // XSEmu Reloaded: the pause menu's "Force close": the runner's tree is ended now, without the grace.
    void forceStop();
    void setOverlay(bool on);
    void focusGame();

    State state() const { return m_state; }
    bool isActive() const { return m_state != State::Idle; }
    // XSEmu Reloaded: Discord's presence turned on during a run (the offer at Play): shown from now on.
    void refreshDiscordPresence();
    Game game() const { return m_game; }
    QString runnerId() const { return m_runnerId; } // the runner of the game running now (or last)
    Stats stats() const { return m_stats; }
    std::optional<Protocol::Hello> hello() const { return m_hello; }
    qint64 helloAfterMs() const { return m_helloAfterMs; } // from start() to the hello line, -1 before it
    bool overlayOn() const { return m_overlay; }
    bool pipeConnected() const { return m_socket != nullptr; }
    std::optional<ExitInfo> lastExit() const { return m_lastExit; }
    QString pipeName() const { return m_pipeName; }
    // The protocol Core's settings (v2): its schema and current values, empty until it sends them. Every
    // value it reports changed is saved to the game's Paths::coreSettingsToml, which the next run reads;
    // console.profile also becomes the game's Console choice (LaunchConfig::followCoreSetting), which
    // start() writes into that file before every run (LaunchConfig::prepareCoreSettings).
    QList<Protocol::SettingDef> coreSettingsSchema() const { return m_coreSchema; }
    QJsonObject coreSettingValues() const { return m_coreValues; }
    // Ask the Core to change a setting; it answers with coreSettingsChanged, or coreSettingError.
    void setCoreSetting(const QString& id, const QJsonValue& value);
    // Seconds since the game first reported running this session (pauses included), 0 before.
    qint64 sessionSeconds() const { return m_playClock.isValid() ? m_playClock.elapsed() / 1000 : 0; }

    // The command line and environment start() uses (tested).
    static QStringList runArguments(const QString& gameFolder, quintptr hostWindow, const QString& pipeName, const QString& settingsFile = {});
    static QString hwndToHex(quintptr hwnd);

    // Screenshot fixtures only: put the controller into a state without a process.
    void simulateForScreenshot(State state, const Game& game, const Stats& stats);

signals:
    void stateChanged(EmulatorController::State state);
    void statsChanged();
    void helloReceived();
    void gameWindowChanged();
    void keyPressed(const QString& key); // F1, F3, F11, Escape (from the game window)
    void exited(const EmulatorController::ExitInfo& info);
    void logLine(const QString& line);   // the emulator's stdout/stderr, for a log view
    void coreSettingsChanged();
    void coreSettingError(const QString& id, const QString& message); // a set the Core could not apply
    // XSEmu Reloaded: Back and Start held on a gamepad while a game runs (Settings → While playing)
    void gamepadMenuRequested();

private:
    void setState(State s);
    void onNewConnection();
    void onSocketReadyRead();
    void handle(const Protocol::Event& ev);
    void onFinished(int exitCode, int exitStatus);
    void send(const QByteArray& line);
    void pollMemory();
    bool startRunner(const RunnerSpec& spec, const Game& game, QString* error);
    void pollGameWindow();
    void onRunnerOutput(const QString& line);
    void note(const QString& line); // the log view and the game's launcher.log
    void saveCoreSetting(const QString& id, const QJsonValue& value);

    // XSEmu Reloaded: keep the PC awake, Discord's presence and the player's start and end scripts for the run
    void sessionExtras(bool on, int exitCode = 0);
    void syncDiscord(bool on);

    AppSettings& m_settings;
    ProcessGate& m_gate;
    DiscordPresence* m_discord = nullptr;
    SessionScripts* m_scripts = nullptr;
    class GamepadInput* m_pad = nullptr; // the pause menu's chord while a game runs
    std::function<QString(const QString&)> m_coverUrl;
    QStringList m_runMods; // the run's enabled mods, for the scripts' XSEMU_MODS
    QStringList m_runLoads; // XSEmu Reloaded: what larp loads this run (ModDeploy::larpLoads)
    // XSEmu Reloaded: the run's larp data folder and version, whose settings files are read back at its end (LarpSettingsSync)
    QString m_larpData;
    QString m_larpVersion;
    bool m_keptAwake = false;
    QPointer<ProcessTree> m_process;
    QLocalServer* m_server = nullptr;
    QPointer<QLocalSocket> m_socket;
    QByteArray m_buffer;
    QString m_pipeName;
    State m_state = State::Idle;
    Game m_game;
    Stats m_stats;
    std::optional<Protocol::Hello> m_hello;
    QList<Protocol::SettingDef> m_coreSchema;
    QJsonObject m_coreValues;
    std::optional<Protocol::Exit> m_exitLine;
    std::optional<ExitInfo> m_lastExit;
    bool m_overlay = false;
    bool m_stopRequested = false;
    bool m_killed = false;
    QTimer m_killTimer;
    QTimer m_memoryTimer;
    QElapsedTimer m_playClock;
    quint64 m_statsSamples = 0; // protocol stats messages received, never reset
    QElapsedTimer m_launchClock;
    qint64 m_helloAfterMs = -1;
    qint64 m_playedMs = 0;
    RunnerManager* m_runners = nullptr;
    QString m_runnerId;
    // the runner's spec as it was when the game started: a runner list fetched mid-run changes nothing
    // about how this run stops or when its window counts as ready
    std::optional<RunnerSpec> m_runnerSpec;
    quintptr m_gameWindow = 0;
    bool m_windowReady = false;
    QTimer m_windowTimer;
    QStringList m_recentOutput; // a runner's last output lines, for its exit message
    // XSEmu Reloaded: a runner's window title once a second (frame rate, pipeline loading), its
    // stalls.log from where it ended at the start, and the save copy taken before the session
    void pollTitle();
    QTimer m_titleTimer;
    RunnerReports::SessionPerf m_perf;
    QString m_stallsLog;
    qint64 m_stallsFrom = 0;
    QString m_saveSnapshot;
    // XSEmu Reloaded, plan 3: read in pollMemory (every 2 s), only while a runner plays
    std::unique_ptr<GpuProcessMemory> m_gpuMemory;
    qint64 m_ramFreeMinMb = -1;
    // what the report needs from the start of a larp session (the logs' paths and sizes); runnerId empty: none
    SessionReport::Session m_session;
    const HardwareMonitor* m_hardware = nullptr;
};

Q_DECLARE_METATYPE(EmulatorController::ExitInfo)
