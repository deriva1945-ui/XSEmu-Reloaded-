#pragma once

#include "GameTuning.h"

#include <QDateTime>
#include <QList>
#include <QString>

class AppSettings;
struct WarmupRun;

// XSEmu Reloaded: what the launcher learns from a game's own sessions and warm-ups.
//
// Adaptive memory budget (Settings → While playing, off by default): after each session the launcher
// looks at how it went (its stalls a minute in larp's stalls.log, and whether it ended the way running
// out of video memory ends) and moves the game one step along a ladder of memory budgets; a step back
// comes after three good sessions in a row. Each step is a GameTuning change under "tuning/adaptive",
// so it can be seen and taken back like the memory assistant's.
//
// Warm-up time: how long a full shader warm-up takes on this PC, from the warm-ups it has run (built
// pipelines a second), for the update window to say what a release that rebuilds the cache costs.
namespace SessionLearning {

constexpr const char* kSource = "adaptive";
constexpr int kLevels = 3;            // 0 the defaults; 1..3 tighter
constexpr int kKeep = 10;             // sessions remembered per game
constexpr double kBadStallsPerMin = 3.0;
constexpr double kGoodStallsPerMin = 0.5;
constexpr int kGoodMinutes = 10;      // a session shorter than this says nothing good
constexpr int kGoodRun = 3;           // good sessions in a row before a step back

struct Session {
    QDateTime at;
    int minutes = 0;
    int stalls = 0;
    int exitCode = 0;
    int level = 0; // the step it ran at
    bool bad() const;
    bool good() const;
};

QString historyFile(const QString& launcherData, const QString& titleId);
QList<Session> history(const QString& launcherData, const QString& titleId); // oldest first
bool record(const QString& launcherData, const QString& titleId, const Session& session);

// The changes of a step, for a runner ("larp", "larp-amd").
QList<GameTuning::Change> changesFor(int level, const QString& runnerId);
// The step after the sessions (the last one decides; good ones count back).
int nextLevel(const QList<Session>& sessions, int current);
int currentLevel(const AppSettings& settings, const QString& titleId);
// Records the session and moves the step. Returns the new step; *changed when it moved.
int learn(AppSettings& settings, const QString& launcherData, const QString& titleId, const QString& runnerId, Session session,
          bool* changed = nullptr);

// Seconds a full warm-up takes with this runner: the most pipelines a run counted, at the median
// rate of its runs. -1 when no run says.
double warmupSeconds(const QList<WarmupRun>& runs, const QString& runnerId);
QString durationText(double seconds); // "about 12 minutes"

}
