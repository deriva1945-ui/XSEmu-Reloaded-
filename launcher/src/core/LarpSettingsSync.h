#pragma once

// XSEmu Reloaded: one source for the settings the launcher and larp's F10 menu share. A setting that
// has a key in larp's per-title settings.ini or menu_style.ini (LarpSettingsMap, by larp version) is
// written there before Play, with the game closed, and not passed as an environment variable (which
// would win over the file and over what the F10 menu changed); after the session, what the files say is
// read back into the launcher. A larp version not in the map, a file that is not there (larp makes it
// at its first start) or one that cannot be written keeps those settings on the environment, as before.

#include "Runner.h"

class AppSettings;

#include <QHash>
#include <QList>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace LarpSettingsSync {

// "larp" or "larp-amd"
bool appliesTo(const QString& runnerId);

struct Written {
    QSet<QString> viaFile; // the variables the files now hold: not passed through the environment
    QStringList notes;     // for the run's log: what stays on the environment, and why
};
// Writes what the launcher decides (settings with a value, options that set a variable) into the files
// of titleData (<runnerDir>/data/<TitleId>). Only with the game closed. A variable without a key in the
// map, without its file or whose write failed stays out of viaFile. tokens fill in an option's value
// ({larpLanguage}).
Written writeBeforeLaunch(const RunnerSpec& spec, const QString& version, const QString& titleData, const QVariantMap& overrides,
                          const QHash<QString, bool>& choices, const QList<QPair<QString, QString>>& tokens = {});

// What the files say now, as the launcher's own choices: settings (key → value, "" for larp's default)
// and on/off options (key → on). Only what the launcher can show: a value the catalog does not offer
// is left out.
struct ReadBack {
    QVariantMap settings;
    QHash<QString, bool> options;
};
ReadBack readBack(const RunnerSpec& spec, const QString& version, const QString& titleData);

// What the files said when the launcher last wrote or read them, kept with the game's overrides
// (seenKey) so that only a change made in the files since (larp's F10 menu, a run outside the
// launcher) is taken, never one the launcher made while the game was closed or running.
QString seenKey(const QString& runnerId); // "larpFiles/larp"
void remember(AppSettings& settings, const RunnerSpec& spec, const QString& titleId, const ReadBack& files);
// Takes into this game's choices what changed in the files since remember; a value never seen is
// taken only where the launcher has no choice of its own (its default). Remembers files. Returns the
// keys changed (setting keys, option keys).
QStringList adopt(AppSettings& settings, const RunnerSpec& spec, const QString& titleId, const ReadBack& files);

// The first time for a runner and game (AppSettings::larpFileSync empty): what reached the game
// before becomes the launcher's own choice, so the first writeBeforeLaunch writes what the game really
// applied. A variable the environment set won over the file (the base environment's LARP_FRAME_RATE=60,
// taken out of the catalog, included); where nothing was set, the file's value stays and is taken as
// the game's choice. Both files are copied first as *.antes-sincronizar.bak. Nothing is done (done
// false) without a known version or with neither file there yet: it is tried again at the next Play.
struct Migration {
    bool done = false;
    QStringList changes; // what the first write changes in the files: "frame_rate: default → 60"
};
Migration migrateOnce(AppSettings& settings, const RunnerSpec& spec, const QString& version, const QString& titleId, const QString& titleData);
// Puts back both files from their *.antes-sincronizar.bak and the game's choices the move changed, and
// marks the game as declined: it is not moved again, and its settings go through the environment as
// before, until Game details takes it up again (reactivate).
bool undoMigration(AppSettings& settings, const QString& runnerId, const QString& titleId, const QString& titleData, QString* error);
bool declined(const AppSettings& settings, const QString& runnerId, const QString& titleId);
// Takes the "declined" mark away: the next Play moves the settings into larp's files again.
void reactivate(AppSettings& settings, const QString& runnerId, const QString& titleId);
// True when this game's settings live in larp's files: moved, not declined, a version the map knows.
bool inEffect(const AppSettings& settings, const RunnerSpec& spec, const QString& version, const QString& titleId);
// The variables larp's catalog entry set for every run before the move (LARP_FRAME_RATE=60,
// LARP_PROMPTS=auto, LARP_DS_TRIGGERS=1), whose value now goes to the files.
QList<QPair<QString, QString>> retiredEnvironment();
// Of those, the ones a run still gets through the environment: all of them while the files do not hold
// them (not moved yet, declined, a larp the map does not know, the file not there), none once they do.
// viaFile: what writeBeforeLaunch put in the files this time.
QList<QPair<QString, QString>> environmentStillNeeded(const AppSettings& settings, const RunnerSpec& spec, const QString& version,
                                                      const QString& titleId, const QString& titleData, const QSet<QString>& viaFile);

// The setting and option keys larp's files hold for this version: Game details says these are also
// changed in the F10 menu.
QSet<QString> covered(const RunnerSpec& spec, const QString& version);

}
