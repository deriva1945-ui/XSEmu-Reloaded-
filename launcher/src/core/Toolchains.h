#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>

#include <functional>

// What a runner's source build needs from this PC, and whether it is there. The tools are probed by
// running them with the environment RunnerInstall hands a build, so a rustup shim with no toolchain
// reads as such instead of as a working cargo: the launcher builds with its own CARGO_HOME and
// RUSTUP_HOME (RunnerInstall::ensureRust), where a system shim finds no default toolchain and stops
// with "run 'rustup default stable'".
struct ToolCheck {
    enum class State {
        Ready,              // the tool runs here
        Missing,            // no such tool on this PC
        NoDefaultToolchain, // Rust: rustup is there, no toolchain is installed or defaulted
        MissingWindowsSdk,  // the C++ tools are installed, their Windows SDK is not: linking would fail
    };
    QString tool;   // "rust", "msvc", "git", "cmake", "ninja"
    QString name;   // "Rust", "the Visual Studio C++ build tools"
    State state = State::Missing;
    QString detail; // what was found, in a sentence (empty when ready)
};

struct ToolchainReport {
    bool checked = false; // false: never probed, so nothing is claimed about this PC
    QDateTime at;
    bool winget = false; // winget is installed, so the launcher can install Git and the C++ build tools itself
    QList<ToolCheck> tools;

    const ToolCheck* find(const QString& tool) const;
    bool ready(const QString& tool) const;
};

// One runner as the notice sees it: what it is called and the tools its build needs.
struct RunnerTools {
    QString id;
    QString name;
    QStringList tools;
};

// The notice for the top of the Runners page: what a build here will do, and which runners cannot be
// built until the user fixes something. Empty text: every tool a runner needs is ready.
struct ToolchainNotice {
    QString text;
    QStringList blockedIds; // runners whose Install waits for the fix (the launcher cannot supply it)
    QStringList actions;    // "Label|url" pairs: the official pages that fix what is missing
};

ToolchainNotice noticeFor(const ToolchainReport& report, const QList<RunnerTools>& runners);

// The plain-language sentence for a build failure that is really a missing toolchain. Raw stderr
// lines such as "help: run 'rustup default stable'" or "link.exe not found" reach the user as stderr
// otherwise. Empty: the failure is not one of those.
QString explainBuildFailure(const QString& output);

// A tool as the probe runs it: the outcome of one process, without Qt's process machinery, so tests
// can answer for a machine that has none of these tools.
struct ProbeRun {
    bool started = false;
    int exitCode = -1;
    QString out;
    QString err;
};

struct ProbeMachine {
    // Whether the launcher's own Rust (runners/_toolchains/cargo/bin/cargo) is in place.
    bool managedRust = false;
    // Runs a program with the environment a build gets: the launcher's cargo bin first on PATH, its
    // CARGO_HOME and RUSTUP_HOME set.
    std::function<ProbeRun(const QString& program, const QStringList& args)> run;
    // Runs vswhere for the C++ build tools, or returns a failed ProbeRun when it is not installed.
    std::function<ProbeRun(const QStringList& args)> vswhere;
    // The Windows SDK versions under Windows Kits\10\Include ("10.0.26100.0", ...); empty when none.
    std::function<QStringList()> windowsSdks;
    // Whether winget is on this PC: the launcher installs Git and the C++ build tools with it.
    std::function<bool()> hasWinget;
};

// Probes every tool in `needed` on `machine`. Slow by nature (it starts programs), so call it off the
// UI thread.
ToolchainReport probeToolchains(const QList<QString>& needed, const ProbeMachine& machine);

// The machine this launcher runs on, as the probe sees it.
ProbeMachine localProbeMachine();

// Keeps one probe result for the launcher, taken in the background at start and on "Check again".
class Toolchains : public QObject {
    Q_OBJECT
public:
    explicit Toolchains(QObject* parent = nullptr);

    ToolchainReport report() const { return m_report; }
    bool checking() const { return m_checking; }
    // Probes `needed` on `machine` in the background and emits changed() with the result; a check
    // already running is not started twice.
    void check(const QList<QString>& needed, ProbeMachine machine = localProbeMachine());
    void simulateForScreenshot(const ToolchainReport& report); // fixtures, like UpdateService's

signals:
    void changed();

private:
    ToolchainReport m_report;
    bool m_checking = false;
};
