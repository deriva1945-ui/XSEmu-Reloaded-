#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

// XSEmu Reloaded: a problem report for LarpCity, made with one click from Game details. LarpCity's
// issue form asks for larp's version, the card, its driver, the CPU and the logs (its README:
// "bin\larp.exe zip-logs" and the ZIP from logs\). The launcher makes:
//   - a block of text for the issue (markdown) with those, the console, the LARP_* variables the run
//     sets, the enabled mods and the last exit, copied to the clipboard for the player to paste;
//   - a ZIP of the text logs (launcher.log, stalls.log, crashes.log and the newest crash logs, the
//     crash report), each with the player's own folder and name taken out and cut to its last part;
//     never a crash dump;
//   - larp's own package, from "larp.exe zip-logs", when the player asks for it.
// Nothing is sent: the player opens the issue page (no data in its address) and attaches the files.
namespace BugReport {

constexpr const char* kIssuePage = "https://git.larpcity.xyz/larpcity/larp/issues/new/choose";
constexpr qint64 kMaxFileBytes = 512 * 1024; // each log's last 512 KB

struct Info {
    QString launcherVersion;
    QString runnerName;    // "LarpCity larp"
    QString runnerVersion; // "v1.2.4"
    QString gpu;
    QString driver;
    quint64 vramBytes = 0;
    quint64 ramBytes = 0;
    QString cpu;
    QString os;
    QString console;       // "Series S"
    QStringList variables; // "LARP_HDR=1", the run's own (paths left out)
    QStringList mods;
    bool exited = false;   // there is a last run
    int exitCode = 0;
    QString cause;         // the crash doctor's title for the exit code; may be empty
    // XSEmu Reloaded: the experimental switches on ("Label (LARP_X=1)"), and how long a last run that
    // the game ended by itself lasted (-1: it did not)
    QStringList experimental;
    qint64 endedBySelfAfter = -1;
    QStringList loaded;    // what larp loaded in the last run (ModDeploy::larpLoads)
};

QString markdown(const Info& info);

// The player's own folder (C:\Users\<name>) and name taken out of text: %USERPROFILE% and <user>.
QString sanitize(const QString& text, const QString& home, const QString& user);

// The LARP_* names and values of an environment worth reporting: not paths, not empty.
QStringList reportedVariables(const QStringList& environment);

struct File {
    QString name;   // in the ZIP
    QString source; // on disk
};
// The ZIP of the text files: each one's last kMaxFileBytes, sanitized; dumps (.dmp) and files that
// are not there are left out. *added: the files that went in.
bool writeZip(const QString& zipPath, const QList<File>& files, const QString& home, const QString& user, int* added, QString* error);

QString cpuName(); // this PC's processor, as Windows names it; empty when unknown

}
