#pragma once

#include <QObject>
#include <QProcessEnvironment>
#include <QStringList>

// XSEmu Reloaded: the player's own program or script when a game starts and when it ends (Settings →
// While playing, or a game's own). It runs beside the game and never holds it up: started after the
// game's process is up (or after it ended), given what the run is in XSEMU_* variables, its output
// written to the game's launcher.log, and stopped after kTimeoutMs.
//   XSEMU_EVENT      start or end
//   XSEMU_TITLE_ID   the game's id in the library
//   XSEMU_GAME       its folder;  XSEMU_GAME_NAME  its name
//   XSEMU_RUNNER     the runner it runs with
//   XSEMU_PID        the runner's process id
//   XSEMU_MODS       the mods enabled for the run, by id, comma separated
//   XSEMU_EXIT_CODE  at end: the runner's exit code
class SessionScripts : public QObject {
    Q_OBJECT
public:
    static constexpr int kTimeoutMs = 120000;

    struct Command {
        QString program;
        QStringList arguments;
        bool valid() const { return !program.isEmpty(); }
    };
    // .ps1 through PowerShell, .cmd and .bat through cmd, .sh through sh, anything else as a program.
    static Command command(const QString& script);
    // A game's own script for the event ("start", "end"), else the one for every game.
    static QString scriptFor(const QVariantMap& overrides, const QString& event, const QString& global);

    explicit SessionScripts(QObject* parent = nullptr);
    // Starts it; false (and *error) when there is nothing to run.
    bool run(const QString& script, const QString& event, const QProcessEnvironment& variables, QString* error = nullptr,
             int timeoutMs = kTimeoutMs);
    int running() const { return m_running; }

signals:
    void output(const QString& line); // a line for the log ("Script start: ...")
    void done(const QString& event, int exitCode, bool timedOut);

private:
    int m_running = 0;
};
