#pragma once

// XSEmu Reloaded: a copy of a game's saves before each session, kept in the launcher's data, so a
// session that spoils them (a crash while saving, a bad mod) can be undone from the Saves page.
//
//   <launcher data>/save-snapshots/<game>/<runner>/<yyyyMMdd-HHmmss>/saves/...   the copy (CopyVerify)
//   <launcher data>/save-snapshots/<game>/<runner>/<yyyyMMdd-HHmmss>/snapshot.json  where it came from
//
// The newest `keep` of each game and runner are kept (Settings, Saves; kKeep by default), and any the
// player tagged as kept besides. Restoring first copies the saves as they are now (so the restore itself
// can be undone), then puts the snapshot's copy in their place.
//
// A cloud folder (any folder the player picks, such as one OneDrive or Dropbox syncs) gets a copy of
// each snapshot under <cloud>/XSEmu Reloaded/save-history/<game>/<runner>/<stamp>, and the copies made
// on another PC come back from it (pullFromCloud). The launcher only copies files: the sync is the
// cloud app's. A snapshot of the same stamp on both sides is the same snapshot and is not copied again.

#include <QDateTime>
#include <QList>
#include <QStringList>
#include <QString>

namespace SaveSnapshots {

inline constexpr int kKeep = 10;

struct Snapshot {
    QString path;   // the snapshot's folder
    QString game;
    QString runner;
    QString saves;  // the folder it is a copy of
    QDateTime at;
    QString reason; // "session" (before a session), "restore" (before a restore), "manual", "import"
    qint64 bytes = 0;
    QString tag;          // the player's name for it; empty: none
    bool pinned = false;  // kept whatever the limit
    QStringList extra;    // files beside the saves copied with them (larp's settings.ini, menu_style.ini): names in extra/
    QString host;         // the PC that took it
    bool fromCloud = false;  // brought from the cloud folder: taken on another PC
};

QString root(const QString& launcherData);
// The runner's saves folder for a title: <TitleId>/saves above SaveTransfer's target root
// (<data>/<TitleId>/saves/<xuid>/<scid>); empty when the root has no such shape.
QString savesFolder(const QString& targetRoot);

// Copies `saves` for the game and runner, then keeps the newest kKeep. True with nothing made when
// `saves` is missing or empty. *made: the snapshot. extraFiles: files kept with the saves (each one
// there is copied to <snapshot>/extra/<name> and named in snapshot.json's "extra"), put back into the
// folder holding `saves` by restore.
bool take(const QString& launcherData, const QString& game, const QString& runner, const QString& saves,
          const QString& reason, QString* error, Snapshot* made = nullptr, int keep = kKeep, const QStringList& extraFiles = {});
// The player's tag and whether it is kept whatever the limit, written to its snapshot.json.
bool setTag(const Snapshot& snapshot, const QString& tag, bool pinned, QString* error);
// Copies the snapshot to the cloud folder (nothing when it is there already). False with *error.
bool toCloud(const Snapshot& snapshot, const QString& cloudFolder, QString* error);
// Copies the game's snapshots the cloud folder has and this PC does not. *copied: how many.
bool pullFromCloud(const QString& launcherData, const QString& cloudFolder, const QString& game, int* copied, QString* error);
QString cloudRoot(const QString& cloudFolder); // <cloud>/XSEmu Reloaded/save-history
// Another PC whose newest session copy (brought from the cloud folder) is newer than this PC's newest
// session: it played after this one, so its saves may be ahead. A conflict when that PC had also
// played before this PC's newest session: the two took turns, and neither PC's saves have every session.
struct CloudNotice {
    QString runner;
    QString host;
    QDateTime theirs; // that PC's newest session copy
    QDateTime mine;   // this PC's newest (invalid: none)
    bool conflict = false;
};
QList<CloudNotice> cloudNotices(const QString& launcherData, const QString& game);
// Every snapshot of the game, newest first.
QList<Snapshot> list(const QString& launcherData, const QString& game);
// Puts the snapshot's copy back where it came from, after a "restore" snapshot of what is there now
// (with the same extra files). Its extra files go back beside the saves; one that cannot is named in
// *error, and the saves are restored all the same (true).
bool restore(const QString& launcherData, const Snapshot& snapshot, QString* error);

}
