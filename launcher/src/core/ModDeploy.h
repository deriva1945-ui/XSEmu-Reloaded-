#pragma once

#include "ModLibrary.h"
#include "Runner.h"

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

struct Game;

// A game's enabled mods, put in place for one run the way its runner can load them (RunnerSpec::mods,
// docs/launcher-mods.md), and taken away after it. The game's own folder is never written.
//   Game files  a linked folder, <game's parent>/.xsemu-mods/<game>: a hard link to each of the
//               game's files, the mods' files in place of the ones they replace. The run gets it as
//               the game's folder. It is deleted after the run.
//   Plugins     each copied, by file name, into the folder the runner loads plugins from; a file of
//               that name already there is moved aside to <mods>/applied/<game>-backup first.
// <mods>/applied/<game>.json records each step before it is taken, so undo() puts everything back
// after the run, before the game plays again (with this runner or another), and at the next start
// after the launcher stopped mid-run.
//
//   const ModDeploy::Plan plan = ModDeploy::plan(library, game.titleId());
//   const ModDeploy::Applied a = ModDeploy::apply(spec, plan, library.root(), game, tokens);
//   ... run with a.gameFolder as the game's folder ...
//   ModDeploy::undo(library.root(), game.titleId());
namespace ModDeploy {

// Two or more enabled mods carry the same file: the one last in load order wins it.
struct Conflict {
    QString file;     // as the winner spells it (a plugin: its file name)
    QStringList mods; // their ids in load order; last() is the winner
};

struct Plan {
    QList<QPair<QString, QString>> files;   // {path in the game, the winning mod's copy}, by path
    QList<QPair<QString, QString>> plugins; // {file name, the winning mod's copy}, by name
    QList<Conflict> conflicts;
    QStringList mods;                       // the enabled mods' ids, in load order
    QStringList pluginMods;                 // those of them that are plugins
    bool modMenu = false;                   // the preinstalled mod menu (ModMenu) is on
    // XSEmu Reloaded: the runners the menu has not been tried with (ModMenu::untestedOn) that the
    // player said yes to (ModLibrary::menuAllowedWith); on any other such runner it stays out
    QStringList menuAllowedOn;
    bool isEmpty() const { return files.isEmpty() && plugins.isEmpty() && !modMenu; }
};

// The game's enabled mods (ModLibrary::order), each file to the last mod in load order that has it.
// Paths and names are compared case-insensitively, as Windows opens them.
Plan plan(const ModLibrary& library, const QString& game);

struct Applied {
    QString gameFolder;  // what the run uses as the game's folder: the linked folder, else the game's
    int files = 0;       // mod files in the linked folder
    int plugins = 0;     // plugins put where the runner loads them
    bool modMenu = false; // the mod menu is beside the runner's program for this run
    QStringList notes;   // what the run's log should say beside the counts (the mod menu's set-aside xinput)
    QStringList skipped; // what the runner cannot load, one line each, for the run's log
    QString error;       // why they could not be put in place; nothing is left applied
    bool ok() const { return error.isEmpty(); }
};

// Puts the plan in place for spec (runnerTokens: RunnerSpec::tokens, for {runnerDir}/{installDir}).
// runnerProgram: the runner's executable; the mod menu goes in its folder (larp and larp-amd only). A mod
// menu someone put there by hand is left as it is and plays (Runners offers to move it to the launcher).
// A mod menu the launcher's earlier Install button left there goes while the mod menu is off.
// Undoes what any earlier run left first, for every game, and refuses while that cannot be done or
// another launcher that is still running put it there. A runner that loads no mods, or an empty plan, applies
// nothing and plays the game's own folder.
Applied apply(const RunnerSpec& spec, const Plan& plan, const QString& modsRoot, const Game& game,
              const QList<QPair<QString, QString>>& runnerTokens, const QString& runnerProgram = {});

// Undoes what a run put in place for the game (nothing to undo: true). On false the record stays for
// the next try, and error says what could not be put back; it never touches what another launcher
// that is still running put in place (ownerRunning).
// XSEmu Reloaded: menuOnly (when given) is set when the mod menu beside a runner was all that could not
// be taken away (a locked xinput1_4.dll); everything else was, and the record keeps only the menu, as
// <game>.menu, so the next start tries it again.
bool undo(const QString& modsRoot, const QString& game, QString* error = nullptr, bool* menuOnly = nullptr);
// undo() for every game a run left something for, except what a launcher still running put in place
// (its game may be playing from it); the games it left.
QStringList undoAll(const QString& modsRoot);
// The launcher that put the game's mods in place is another process that is still running: the record's
// pid runs and started when the record says (a pid reused by another program does not count).
bool ownerRunning(const QString& modsRoot, const QString& game);
// When a running process started, as an opaque number (GetProcessTimes on Windows, /proc/<pid>/stat
// elsewhere); 0 when it is not running or cannot be read.
qint64 processStartedAt(qint64 pid);
// The runner the game's mods are in place for, while they are; empty when none are.
QString appliedFor(const QString& modsRoot, const QString& game);

// <game's parent>/.xsemu-mods/<game>: on the game's drive, so its files can be hard links.
QString linkedFolder(const Game& game);
// A hard link to an existing file (CreateHardLinkW on Windows, link(2) elsewhere); false when the
// drive has none or the two are on different drives.
bool hardLink(const QString& existing, const QString& link);

// How the runner plays mods, for Game details and the Mods page: "This runner doesn't load mods." for
// one that cannot.
QString describe(const RunnerSpec& spec);

// --- XSEmu Reloaded: larp's own mod loader --------------------------------------------------------
// larp (apps/larp/src/mods.rs, v1.2.4 to v1.3.0-rc.1) loads every .dll and .asi of <Larp>\mods, then
// <Larp>\bin\mods, then %LOCALAPPDATA%\larp\mods, a file name already loaded from an earlier folder
// skipped; from v1.2.6 an .asi beside ViceHook.dll is left to ViceHook. A winmm.dll beside larp.exe is
// loaded as a proxy before anything else, and LARP_MFG_UNLOCKER=1 looks for one (or MFGUnlocker.dll).
struct LarpLoader {
    QString program;       // larp.exe; its folder is <Larp>\bin
    QString version;       // the installed tag ("v1.2.4"); empty: unknown
    bool mfgUnlocker = false;
    QString localAppData;  // %LOCALAPPDATA%; empty: none
};
// Whether the runner is larp (its mod loader is the one above).
bool isLarp(const RunnerSpec& spec);
// What the player should know about a run's mods against larp's loader; empty when nothing. Never a
// reason not to play: each line goes to the run's log and the game's Mods card.
QStringList loaderWarnings(const RunnerSpec& spec, const Plan& plan, const LarpLoader& loader);
// What larp loads for a run, one line each, for the session's record (crash doctor, bug report): the
// mod menu, the plugins put in place, a winmm.dll beside larp.exe, and the global folder's files.
QStringList larpLoads(const Plan& plan, bool modMenu, const LarpLoader& loader);

}
