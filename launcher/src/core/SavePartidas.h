#pragma once

// XSEmu Reloaded: all of a game's saves (every runner) in one file, to carry to another PC or keep.
//
//   <Game> - partidas - <yyyy-MM-dd HH-mm>.xsemu-partidas    a plain zip (SaveZip)
//     manifest.json                                           schema "xsemu-partidas", version 1
//     partidas/<runner>/<titleId>/saves/<xuid>/<scid>/<container>/v<N>/...   the runner's own layout, as it is
//     ajustes/<runner>/<titleId>/settings.ini, menu_style.ini                  only when asked for
//
// The saves and the runner's settings are apart: settings travel only when the player asks. The manifest
// names each file with its size and SHA-256, and says nothing of this PC (no paths, no user name, no PC
// name). Writing only reads the sources; the zip is read back and checked before it counts (SaveZip).
// Opening unpacks into an empty scratch folder, and refuses the whole file, before anything is used,
// when a path is unsafe, a file is not in the manifest, or a size or hash does not match.

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace SavePartidas {

inline constexpr auto kSchema = "xsemu-partidas";
inline constexpr auto kExtension = ".xsemu-partidas";

struct Source {
    QString runner;   // its id ("larp", "vodka")
    QString origin;   // a label for people ("larp"), never a path
    QString format;   // "victory" or "core"
    QString titleDir; // <runner data>/<titleId>: holds saves/ and, beside it, the runner's settings files
};

struct Game {
    QString package;
    QString titleId;
    QString name;
};

// Writes the file. withSettings: also settings.ini and menu_style.ini of each source. False with *error,
// and nothing at zipPath. *files: how many files went in.
bool write(const QString& zipPath, const Game& game, const QString& launcherVersion, const QList<Source>& sources, bool withSettings,
           QString* error, int* files = nullptr);

struct Runner {
    QString runner;
    QString origin;
    QString format;
    QString saves;     // the unpacked saves folder (partidas/<runner>/<titleId>/saves), ready for SaveImport::read
    QString settings;  // the unpacked folder with the settings files; empty: the file has none
    bool dated = false; // the saves have the dates they had where they were exported (older files carry none)
};

struct Opened {
    Game game;
    bool includesSettings = false;
    QList<Runner> runners;
};

// Unpacks into emptyDir and checks everything. Nothing is written outside emptyDir.
bool open(const QString& zipPath, const QString& emptyDir, Opened* opened, QString* error);

// The name offered to save under: "<name> - partidas - <yyyy-MM-dd HH-mm>.xsemu-partidas".
QString suggestedName(const QString& gameName, const QDateTime& at);

}
