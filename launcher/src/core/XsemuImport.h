#pragma once

// XSEmu Reloaded: bringing over what the original XSEmu launcher kept (%LOCALAPPDATA%\XSEmu), thing by
// thing, the player choosing each. Nothing in XSEmu's folders is changed or moved: everything is
// copied, and every copy is proven by SHA-256 (CopyVerify, SaveZip).
//
// What it offers (plan), one entry each:
//   per game and runner   its saves: each save of XSEmu packed into a zip named with the time it was
//                         saved (SaveSnapshots::packOriginal, "XSEmu original" on the Saves page); a save
//                         this launcher does not have is also put in its saves folder
//                         the runner's settings files of the game (settings.ini, menu_style.ini), and
//                         its other data (records, storage)
//                         play time (settings.ini "games/play"), and the per-game settings
//   per runner            the shader cache, the controls, the mod menu's settings, its records
//   once                  the runner switches, the general settings, the save sync's records
//
// Nothing here is ever overwritten. A file that is here and differs stays as it is, and XSEmu's is kept
// aside in <launcher data>\xsemu-import\<yyyyMMdd-HHmmss>\XSEmu\..., where the report says. Settings only
// fill what is not set here. Play time is added: XSEmu's hours are summed to the ones here, and how many
// were brought is kept ("xsemuSeconds"), so a second import adds only what was played in XSEmu since.
// Before a save is put in, the saves here get a copy (SaveSnapshots, "import"), and settings.ini is
// copied to xsemu-import\<stamp>\before\ before it is changed. Crash dumps (*.dmp), partial files
// (*.part) and temp\ stay behind.

#include "CopyVerify.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>

class QSettings;

namespace XsemuImport {

// %XSEMU_IMPORT_FROM% when set (tests), else %LOCALAPPDATA%\XSEmu on Windows (empty elsewhere).
QString defaultRoot();

struct Item {
    enum class Kind { Saves, Files, Tree, PlayTime, GameSettings, RunnerOptions, General };
    Kind kind = Kind::Tree;
    QString id;       // stable, unique in the plan: "saves/larp/data/<title id>", "play/<game>"
    QString group;    // for people: the game's name, "Runner larp", or "General"
    QString what;     // for people: "Saves", "Play time"
    QString detail;   // what will happen, in a sentence
    QString from;     // a folder (a file for General)
    QString to;       // a folder
    QString key;      // PlayTime, GameSettings: the game's key; Saves: the game's key
    QString runner;   // Saves: the runner
    QString label;    // Saves: the start of the zips' names (the game's name)
    QStringList files; // Files: the names in `from` to bring
    QStringList skip;  // Tree: first-level names left out
    QStringList parts; // Saves: each save, as its path under `from` ("" for the whole folder)
    qint64 bytes = 0;
    int conflicts = 0;    // things here that differ from XSEmu's (kept as they are)
    bool fast = false;    // Tree: what can be made again (the shader cache): copied several at a time, checked by size and time
    bool checked = true;  // marked at first: it steps on nothing and needs no choice
};
struct Plan {
    QString root;
    QList<Item> items;
    qint64 bytes = 0; // of the marked items
    bool empty() const { return items.isEmpty(); }
};
// What `root` holds to bring over; empty when it is not an XSEmu folder. runnersDir: this launcher's
// runners folder; launcherData: its data folder (with its settings.ini); modsDir: its mods folder.
// packages: a title's <TitleId> (upper case) to its library key (Game::titleId()); names: a library
// key to the game's name.
Plan plan(const QString& root, const QString& runnersDir, const QString& launcherData, const QString& modsDir,
          const QHash<QString, QString>& packages = {}, const QHash<QString, QString>& names = {});

struct Report {
    int copied = 0;     // files copied (not here before)
    int same = 0;       // already here, the same
    int keptHere = 0;   // here and different: left as they are (XSEmu's kept aside, or in a zip)
    qint64 bytes = 0;   // copied
    int snapshots = 0;  // copies of the saves here taken first
    int originals = 0;  // XSEmu's saves packed into zips
    QString aside;      // xsemu-import\<stamp>, when anything was put there
    QStringList notes;
    QStringList failed; // "<what>: <why>" of each entry that could not be brought; the others were
};
// Brings the marked items of the plan. settings: this launcher's settings (a QSettings on its file).
// packages: as for plan. An entry that fails is named in report->failed and the others go on; false
// then (and when cancelled), with *error.
bool run(const Plan& plan, const QString& launcherData, QSettings& settings, const QHash<QString, QString>& packages,
         const CopyVerify::Progress& progress, const std::atomic_bool* cancel, Report* report, QString* error);

// A JSON object kept in a settings value, read whatever way the file holds it (quoted, or written by
// hand without quotes so that QSettings splits it at its commas).
QJsonObject jsonValue(const QSettings& settings, const QString& key);
// Play time of one game from XSEmu's `theirs` ({"seconds", "last", "lastRun"}) into `mine`: XSEmu's
// seconds not brought before are added, the later last play kept. Returns the seconds added.
qint64 addPlayTime(const QJsonObject& theirs, QJsonObject& mine);
// Every setting at once (play time, per-game settings, runner switches, general): XSEmu's settings.ini
// into `to`. *notes: what changed.
void mergeSettings(const QString& fromIni, QSettings& to, QStringList* notes);

}
