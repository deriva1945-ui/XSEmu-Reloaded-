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

// The setting and option keys larp's files hold for this version: Game details says these are also
// changed in the F10 menu.
QSet<QString> covered(const RunnerSpec& spec, const QString& version);

}
