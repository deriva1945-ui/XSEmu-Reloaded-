#pragma once

// XSEmu Reloaded: what a third-party runner (larp) leaves about a session, read for the player.
//
//   Performance  sampled once a second from the frame rate the runner's window title shows
//                (ProgressParsers::windowTitle), summarised when the session ends: the average, the
//                1% low, how many times it dipped well under the usual rate, the worst frame time.
//   Stalls       the lines larp appended to <runner data>/stalls.log during the session.
//   Crashes      <runner data>/<TitleId>/crashes.log (larp's own record, one entry per crash, each
//                starting "larp: "), the game's own crash logs in <TitleId>/temp/*.crash.log and the
//                crash dumps (*.dmp, about 36 MB each) beside them.

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace RunnerReports {

class SessionPerf {
public:
    struct Summary {
        int samples = 0;
        double average = -1;
        double low1 = -1;    // the average of the slowest 1% of the samples (at least one)
        int dips = 0;        // times the rate fell under 60% of the median (each dip counted once)
        double worstMs = -1;
    };
    void add(double fps, double msPerFrame = -1);
    void clear();
    Summary summary() const;
    int samples() const { return int(m_fps.size()); }

private:
    QList<double> m_fps;
    double m_worstMs = -1;
};

// The size of a file now (0 when missing): where a session's new lines will start.
qint64 sizeOf(const QString& path);
// The lines starting with "stall:" written to path after `from` bytes.
int stallsSince(const QString& path, qint64 from);

// <runner data>/<TitleId>, matched case-insensitively (larp writes the id in capitals); empty when none.
QString titleDataDir(const QString& runnerData, const QString& titleId);

struct CrashKind {
    QString summary; // what follows "larp: " on the entry's first line
    int count = 0;
};
struct GameLog {
    QString path;
    QDateTime at;        // from its name (<name>-YYYYMMDD-HHMMSS-<pid>.crash.log), else its time
    QString runningTime; // its "Game Running Time:" line, when it has one
};
struct Dump {
    QString path;
    qint64 bytes = 0;
    QDateTime modified;
};
struct CrashReport {
    int total = 0;              // entries in crashes.log
    QList<CrashKind> kinds;     // the same first line together, most frequent first
    QDateTime lastLogged;       // crashes.log's time
    QList<GameLog> gameLogs;    // newest first
    QList<Dump> dumps;          // newest first
    qint64 dumpBytes = 0;
};
CrashReport crashes(const QString& titleDataDir);

// Moves the crash dumps but the `keep` newest to the Recycle Bin. *freed: bytes. False when one could not be moved.
bool deleteOldDumps(const QString& titleDataDir, int keep, qint64* freed, QString* error);

}
