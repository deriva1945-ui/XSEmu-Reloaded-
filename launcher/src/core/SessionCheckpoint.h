#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QVariantMap>

class AppSettings;
class ModLibrary;

// XSEmu Reloaded: a reversible session. Before each Play the launcher notes how the game was set up:
// its per-game settings, its mods' order and which are on, and the copy of its saves SaveSnapshots
// takes then. After a crash, or whenever the player wants, "Back to before the last session" puts the
// settings and the mods back as they were, and the saves back from that copy (SaveSnapshots::restore,
// which first copies what is there now, so nothing is lost). The NVIDIA driver profile is the runner's
// own setup step and is left alone.
namespace SessionCheckpoint {

struct Checkpoint {
    QDateTime at;
    QString runner;
    QVariantMap overrides;
    struct Mod {
        QString id;
        bool enabled = true;
    };
    QList<Mod> mods;      // in load order
    QString saveSnapshot; // the snapshot folder taken for this session; empty: none
    bool valid() const { return at.isValid(); }
};

QString file(const QString& launcherData, const QString& titleId);
bool save(const QString& launcherData, const QString& titleId, const Checkpoint& checkpoint);
Checkpoint load(const QString& launcherData, const QString& titleId);

// What the launcher has for the game now.
Checkpoint take(const AppSettings& settings, const ModLibrary& mods, const QString& titleId, const QString& runner, const QString& saveSnapshot);

struct Result {
    int settings = 0; // keys put back or taken away
    int mods = 0;     // mods moved or switched
    bool saves = false;
};
// Puts it back. False and *error when something could not be (what could, stays put back).
bool restore(AppSettings& settings, const ModLibrary& mods, const QString& launcherData, const QString& titleId, const Checkpoint& checkpoint,
             Result* result, QString* error);

}
