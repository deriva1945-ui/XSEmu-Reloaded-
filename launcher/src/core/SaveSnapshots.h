#pragma once

// XSEmu Reloaded: copies of a game's saves, kept in the launcher's data, so a session that spoils them
// (a crash while saving, a bad mod) can be undone from the Saves page. Each copy is one .zip whose name
// says when it is from, with a .json beside it saying where it came from:
//
//   <launcher data>/save-snapshots/<game>/<runner>/<label> - <yyyy-MM-dd HH-mm>.zip     the copy (SaveZip)
//   <launcher data>/save-snapshots/<game>/<runner>/<label> - <yyyy-MM-dd HH-mm>.json    where it came from
//   <launcher data>/save-snapshots/<game>/<runner>/XSEmu original/<label> - <time>.zip  a save of the
//        original XSEmu, one zip per save, named with the time it was saved (XsemuImport; kept always)
//
// Two in the same minute are "<name> (2)", "(3)"... A copy is read back and checked file by file
// (SHA-256) before it counts, and the .json keeps the zip's own SHA-256, checked again before a restore.
// The newest `keep` of each game and runner are kept (Settings, Saves; kKeep by default), besides the
// ones the player tagged as kept and the XSEmu originals; the only copy is never removed. Restoring
// first copies the saves as they are now (so the restore itself can be undone), then puts the copy back.
//
// The copies from before (a folder <yyyyMMdd-HHmmss>/ with saves/ and snapshot.json) are still listed and
// restored as they are. migrateLegacy() makes a zip of each, with its time; the folder is left where it
// is, untouched, and from then on the zip stands for it in the list (migrated.json names the folders).
//
// A cloud folder (any folder the player picks, such as one OneDrive or Dropbox syncs) gets a copy of
// each copy under <cloud>/XSEmu Reloaded/save-history/<game>/<runner>/, and the copies made on another
// PC come back from it (pullFromCloud). The launcher only copies files: the sync is the cloud app's.

#include <QDateTime>
#include <QList>
#include <QStringList>
#include <QString>

namespace SaveSnapshots {

inline constexpr int kKeep = 10;

struct Snapshot {
    QString path;   // the .zip (a folder for a copy from before)
    QString game;
    QString runner;
    QString saves;  // the folder it is a copy of (where a restore puts it back)
    QDateTime at;   // when the saves were as in the copy
    QString reason; // "session", "restore", "manual", "import", "uninstall", "xsemu" (an original of XSEmu)
    qint64 bytes = 0;
    QString tag;          // the player's name for it; empty: none
    bool pinned = false;  // kept whatever the limit
    QStringList extra;    // files beside the saves copied with them (larp's settings.ini, menu_style.ini): names in extra/
    QString host;         // the PC that took it
    bool fromCloud = false;  // brought from the cloud folder: taken on another PC
    bool legacy = false;     // a folder from before the zips
    QString part;            // only one save of the folder (its path under saves); empty: the whole folder
};

QString root(const QString& launcherData);
// The runner's saves folder for a title: <TitleId>/saves above SaveTransfer's target root
// (<data>/<TitleId>/saves/<xuid>/<scid>); empty when the root has no such shape.
QString savesFolder(const QString& targetRoot);
// A name fit for a file: what Windows refuses in file names taken out, at most 60 characters.
QString fileLabel(const QString& text);

// Copies `saves` for the game and runner into a zip, then keeps the newest `keep`. True with nothing
// made when `saves` is missing or empty. *made: the copy. extraFiles: files kept with the saves (each
// one there goes in as extra/<name>), put back into the folder holding `saves` by restore. label: the
// start of the zip's name (the game's name); empty: `game`.
bool take(const QString& launcherData, const QString& game, const QString& runner, const QString& saves,
          const QString& reason, QString* error, Snapshot* made = nullptr, int keep = kKeep, const QStringList& extraFiles = {},
          const QString& label = {});
// One save of the original XSEmu into "XSEmu original": `part` is its folder under `originalSaves`
// (empty: the whole folder), named and dated with the newest of its files. targetSaves: where a restore
// puts it (this launcher's saves folder of the title). Kept whatever the limit. The same files packed
// before are not packed again: true with *made empty and *same set.
bool packOriginal(const QString& launcherData, const QString& game, const QString& runner, const QString& label,
                  const QString& originalSaves, const QString& part, const QString& targetSaves, QString* error, Snapshot* made = nullptr,
                  bool* same = nullptr);
// The player's tag and whether it is kept whatever the limit.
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
// A zip of each copy from before of the game (all games when empty) that has none yet. The folders
// stay as they are. *made: how many zips were made.
bool migrateLegacy(const QString& launcherData, const QString& game, int* made, QString* error);
// One file of a copy ("saves/slot1.sav", "extra/settings.ini"); empty when it has no such file.
QByteArray readFile(const Snapshot& snapshot, const QString& name);
// Whether `path` (a copy's path as it was kept, maybe a folder from before that now has its zip) is
// this copy.
bool isCopy(const Snapshot& snapshot, const QString& path);
// Puts the snapshot's copy back where it came from, after a "restore" snapshot of what is there now
// (with the same extra files). A copy of one save replaces only that save. Its extra files go back
// beside the saves; one that cannot is named in *error, and the saves are restored all the same (true).
// withSettings false: the saves only. The files kept with them stay as they are now (the "restore" copy
// taken first still keeps them); the Saves page restores like this unless the player asks for them.
bool restore(const QString& launcherData, const Snapshot& snapshot, QString* error, bool withSettings = true);

}
