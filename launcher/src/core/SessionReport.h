#pragma once

// XSEmu Reloaded: what larp, the game and the mods left about one session, read once it ended
// (nothing is read while the game runs). Design: the analyser's sections 7.3 and 7.4.
//
//   crashes.log  <runner data>/<TitleId>/crashes.log: larp's record, one entry per crash. An entry is
//                "unix time <t>, process <pid>", then "larp: <summary>" (for an exception:
//                "unhandled exception 0x<code> at <module>+0x<offset> (<detail>)"), registers, the
//                stack ("#n <module>+0x<offset>") and what the title said, when it said something.
//                Two crashes at once mix their lines: such an entry keeps what can be read.
//   play.log     larp's log of the run, written anew each run: the NVIDIA shader heap it sees, its
//                advisor (in the player's language; read by its marks: 0x887A0005 and 512 MiB, MT/s and
//                XMP/EXPO) and a lost device ("device removed").
//   shvi.log     the mod menu's log: its last "accion: <what>" line is the last thing the player used.

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace SessionReport {

struct CrashEntry {
    qint64 unixTime = -1; // -1: unreadable
    qint64 pid = -1;
    QString summary;      // what follows "larp: "
    quint32 code = 0;     // the exception code, 0 when the summary names none
    QString module;       // where it happened ("larp-image-<hash>.dll", "shvi.dll"); empty: unknown
    quint64 offset = 0;
    QString detail;       // inside the parentheses after the address
    QStringList stack;    // "<module>+0x<offset>", innermost first
    QString titleSaid;
};
QList<CrashEntry> parseCrashes(const QString& text);
// The entries written to path after `from` bytes (from its start when it is now shorter than that).
QList<CrashEntry> crashesSince(const QString& path, qint64 from);

struct PlayLogFacts {
    int shaderHeapMiB = -1;      // the NVIDIA shader heap larp sees; -1 unknown
    bool heapAtDefault = false;  // at the driver's default 512 MiB
    int ramMts = -1;             // the RAM's speed the advisor read, and its rated speed
    int ramRatedMts = -1;
    QStringList advisor;         // the advisor's lines, as written
    QStringList deviceRemoved;   // the lines that tell of a lost device
};
PlayLogFacts playLogFacts(const QString& text);

// What follows "accion:" on the last line that has it; empty when none.
QString lastAction(const QString& text);

// The text appended to path after `from` bytes (from its start when it is now shorter), at most
// maxBytes of its end; empty when the file is missing.
QString readSince(const QString& path, qint64 from, qint64 maxBytes = 1 << 20);

// The session as the launcher saw it (EmulatorController, at the end of a larp run).
struct Session {
    QString titleId;
    QString runnerId;
    QString runnerVersion;
    QString endedBy;          // "crash", "deviceRemoved", "byItself", "stopped", "error"
    qint64 exitCode = 0;      // as the process gave it (0xC0000005 is 3221225477)
    qint64 runSeconds = 0;
    QDateTime startedAt;
    QDateTime at;             // when it ended
    QStringList loaded;       // what larp loaded (ModDeploy::larpLoads)
    QStringList riskyOn;      // the experimental switches that were on, by their labels
    QList<qint64> vramSamples;
    qint64 vramCardBytes = 0;
    quint32 gpuVendor = 0;
    qint64 ramFreeMinMb = -1;
    int stalls = -1;
    double fpsAverage = -1;
    double fpsLow1 = -1;
    QString crashesLog;       // <runner data>/<TitleId>/crashes.log, and its size at the start
    qint64 crashesFrom = 0;
    QString playLog;          // read only when written since startedAt
    QString shviLog;          // the mod menu's log, and its size at the start
    qint64 shviFrom = 0;
    QJsonObject deep;         // plan 6: what a deep diagnosis measured (DeepDiagnosis::block); empty otherwise
};

// The classifier's facts (Diagnosis.h) for a session and what its logs said.
QVariantMap facts(const Session& s, const QList<CrashEntry>& crashes, const PlayLogFacts& play, const QString& action);
// The session's report: it reads the logs, takes the facts and classifies them with the built-in rules.
QJsonObject build(const Session& s);
// <launcher data>/sessions/<id>.report.json, or the one before it (.report.prev.json)
QString reportPath(const QString& launcherData, const QString& titleId, bool previous = false);
// Writes the report; the one there before becomes the previous one.
bool save(const QString& launcherData, const QString& titleId, const QJsonObject& report, QString* why = nullptr);
// The saved report; empty when there is none or it does not read.
QJsonObject load(const QString& launcherData, const QString& titleId, bool previous = false);

// What Game details' "What happened" card says about a saved report, in the player's language:
// how the session ended, the cause the classifier gave (and whether it is sure), the evidence it
// read, and what to try (the rules' offers in words). Empty when the report is empty.
struct Description {
    QString ended;          // "Crashed after 15 min (0xC0000005, access violation)"
    QString cause;          // "The game's own code" ; empty when the classifier found nothing
    bool sure = false;
    QString source;         // where the rule comes from
    QStringList evidence;   // one line each
    QStringList tries;      // one line each
    QStringList offers;     // the rules' offer ids, for the buttons
    QStringList deep;       // plan 6: what the deep diagnosis measured, one line each (empty: not diagnosed)
};
Description describe(const QJsonObject& report);

}
