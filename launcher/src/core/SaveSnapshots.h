#pragma once

// XSEmu Reloaded: a copy of a game's saves before each session, kept in the launcher's data, so a
// session that spoils them (a crash while saving, a bad mod) can be undone from the Saves page.
//
//   <launcher data>/save-snapshots/<game>/<runner>/<yyyyMMdd-HHmmss>/saves/...   the copy (CopyVerify)
//   <launcher data>/save-snapshots/<game>/<runner>/<yyyyMMdd-HHmmss>/snapshot.json  where it came from
//
// The newest kKeep of each game and runner are kept. Restoring first copies the saves as they are now
// (so the restore itself can be undone), then puts the snapshot's copy in their place.

#include <QDateTime>
#include <QList>
#include <QString>

namespace SaveSnapshots {

inline constexpr int kKeep = 10;

struct Snapshot {
    QString path;   // the snapshot's folder
    QString game;
    QString runner;
    QString saves;  // the folder it is a copy of
    QDateTime at;
    QString reason; // "session" (before a session) or "restore" (before a restore)
    qint64 bytes = 0;
};

QString root(const QString& launcherData);
// The runner's saves folder for a title: <TitleId>/saves above SaveTransfer's target root
// (<data>/<TitleId>/saves/<xuid>/<scid>); empty when the root has no such shape.
QString savesFolder(const QString& targetRoot);

// Copies `saves` for the game and runner, then keeps the newest kKeep. True with nothing made when
// `saves` is missing or empty. *made: the snapshot.
bool take(const QString& launcherData, const QString& game, const QString& runner, const QString& saves,
          const QString& reason, QString* error, Snapshot* made = nullptr);
// Every snapshot of the game, newest first.
QList<Snapshot> list(const QString& launcherData, const QString& game);
// Puts the snapshot's copy back where it came from, after a "restore" snapshot of what is there now.
bool restore(const QString& launcherData, const Snapshot& snapshot, QString* error);

}
