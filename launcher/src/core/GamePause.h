#pragma once

#include <QList>
#include <QtGlobal>

#include <functional>
#include <memory>

// XSEmu Reloaded: the game's pause by freezing its processes (Settings → While playing, off by default;
// the idea comes from Playnite's PlayState). A runner in its own window has no pause of its own, so the
// launcher suspends every process of the run's tree and resumes them later; the time spent frozen is
// left out of the time played and of the session's frame-rate summary.
//
// Safety first: the launcher's own process is never frozen; a pause is all or nothing (a process that
// cannot be frozen thaws the ones already frozen); and whatever is frozen is resumed when the GamePause
// goes (destructor), when a new session starts (reset) and, best effort, when the launcher itself fails
// (an unhandled exception or std::terminate: GamePause::resumeAllNow).

// Freezes and thaws one process. The system's (systemFreezer) is ntdll's NtSuspendProcess and
// NtResumeProcess, found with GetProcAddress, on a handle held from suspend to resume, so the pid cannot
// be reused meanwhile; elsewhere SIGSTOP and SIGCONT. Tests use their own.
class ProcessFreezer {
public:
    virtual ~ProcessFreezer() = default;
    virtual bool suspend(qint64 pid) = 0;
    virtual bool resume(qint64 pid) = 0;
};
std::unique_ptr<ProcessFreezer> systemFreezer();

class GamePause {
public:
    using Clock = std::function<qint64()>; // milliseconds, never going back

    enum class Result { Paused, AlreadyPaused, NothingToPause, Failed };

    // without a clock, a monotonic one
    explicit GamePause(std::unique_ptr<ProcessFreezer> freezer = systemFreezer(), Clock clock = {});
    ~GamePause();
    GamePause(const GamePause&) = delete;
    GamePause& operator=(const GamePause&) = delete;

    // Freezes these processes (the run's tree, root first), never selfPid nor any pid under 5. All or
    // nothing: when one cannot be frozen, the ones already frozen are thawed again and Failed is returned.
    Result pause(const QList<qint64>& pids, qint64 selfPid);
    // Thaws what pause froze, last frozen first; true when every one was thawed (or nothing was frozen).
    // The pause ends either way: a process that could not be thawed is not tried again.
    bool resume();
    // A new session: thaws what is still frozen and forgets the time paused.
    void reset();

    bool paused() const { return !m_frozen.isEmpty(); }
    QList<qint64> frozen() const { return m_frozen; }
    // Time paused this session, the pause now included.
    qint64 pausedMs() const;
    // How long the pause now has lasted (0 when not paused).
    qint64 currentPauseMs() const;
    // The time played out of a session's elapsed time: what was not spent paused.
    qint64 playedMs(qint64 elapsedMs) const { return qMax<qint64>(0, elapsedMs - pausedMs()); }

    // The longest a pause may last (Settings → While playing → Advanced), 0: no limit.
    void setLimitMs(qint64 ms) { m_limitMs = qMax<qint64>(0, ms); }
    qint64 limitMs() const { return m_limitMs; }
    bool overLimit() const { return paused() && m_limitMs > 0 && currentPauseMs() >= m_limitMs; }

    // Thaws every process any GamePause of this launcher holds frozen now. Safe to call while the
    // launcher is failing: no allocation, no lock (it is what the crash handlers call).
    static void resumeAllNow();

private:
    std::unique_ptr<ProcessFreezer> m_freezer;
    Clock m_clock;
    QList<qint64> m_frozen;
    qint64 m_pausedSince = -1;
    qint64 m_pausedTotal = 0;
    qint64 m_limitMs = 0;
};
