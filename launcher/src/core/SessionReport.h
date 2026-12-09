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

#include <QList>
#include <QString>
#include <QStringList>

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

}
