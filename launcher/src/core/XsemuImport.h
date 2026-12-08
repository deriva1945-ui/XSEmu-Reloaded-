#pragma once

// XSEmu Reloaded: bringing over what the original XSEmu launcher kept (%LOCALAPPDATA%\XSEmu), for a
// player who used it before. Nothing in XSEmu's folders is changed or moved: everything is copied, and
// every copy is proven by SHA-256 (CopyVerify).
//
//   runners\<id>\data, app\data           -> <runners>\<id>\data    saves, larp's crash record, stalls
//   runners\<id>\cache, app\cache         -> <runners>\<id>\cache   compiled pipelines (copied, never moved)
//   runners\<id>\controls.ini, app\...    -> <runners>\<id>\controls.ini
//   the mod menu's settings in the runner -> <mods>\data\AlicuecanoV6 (ModMenu::takeSettings)
//   XSEmuLauncher\settings.ini            -> play time and last run (the larger and the later), per-game
//                                            overrides and runner switches this launcher has not set
//   XSEmuLauncher\save-sync\*.json        -> <launcher data>\save-sync (those not here)
//
// A file that is in both places and differs: the newer one wins, and the one it replaces is first
// copied to <launcher data>\import-backups\<yyyyMMdd-HHmmss>\, beside a copy of settings.ini. Before
// anything, the saves of every title in this launcher's runners get a copy (SaveSnapshots, "import").
// Crash dumps (*.dmp) and partial files (*.part) stay behind.

#include "CopyVerify.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>

class QSettings;

namespace XsemuImport {

// %XSEMU_IMPORT_FROM% when set (tests), else %LOCALAPPDATA%\XSEmu on Windows (empty elsewhere).
QString defaultRoot();

struct Item {
    enum class Kind { Tree, File, ModMenu, Settings, SaveSync };
    Kind kind = Kind::Tree;
    QString what; // for people: "larp: saves and data"
    QString from;
    QString to;
    qint64 bytes = 0;
};
struct Plan {
    QString root;
    QList<Item> items;
    qint64 bytes = 0;
    bool empty() const { return items.isEmpty(); }
};
// What `root` holds to bring over; empty when it is not an XSEmu folder. runnersDir: this launcher's
// runners folder; launcherData: its data folder; modsDir: its mods folder.
Plan plan(const QString& root, const QString& runnersDir, const QString& launcherData, const QString& modsDir);

struct Report {
    int copied = 0;    // files copied (new here, or newer there)
    int same = 0;      // already here, the same
    int keptHere = 0;  // here and newer than XSEmu's: left as they are
    qint64 bytes = 0;  // copied
    int snapshots = 0; // save copies taken first
    QString backup;    // import-backups\<stamp>, when anything was replaced
    QStringList notes;
};
// Copies the plan. settings: this launcher's settings (a QSettings on its file). packages: a title's
// <TitleId> (upper case) to its library key (Game::titleId()), so the save copies show on the Saves page.
bool run(const Plan& plan, const QString& launcherData, QSettings& settings, const QHash<QString, QString>& packages,
         const CopyVerify::Progress& progress, const std::atomic_bool* cancel, Report* report, QString* error);

// The settings part on its own: XSEmu's settings.ini into `to`. *notes: what changed.
void mergeSettings(const QString& fromIni, QSettings& to, QStringList* notes);

}
