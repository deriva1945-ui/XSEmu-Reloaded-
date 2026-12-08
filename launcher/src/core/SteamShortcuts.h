#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// XSEmu Reloaded: Export to Steam. A game becomes a non-Steam shortcut in the Steam user's
// userdata\<id>\config\shortcuts.vdf (Valve's binary KeyValues) that starts this launcher with
// "--play <title id>", with the game's artwork in config\grid. The file is written only while Steam
// is closed (Steam rewrites it from memory when it quits), after the player confirmed, and the file
// before the change is kept beside it as shortcuts.vdf.xsemu.bak.
namespace SteamShortcuts {

// One node of a binary KeyValues tree: a map (children), a string or a 32-bit integer.
struct Node {
    enum class Type : quint8 { Map = 0x00, String = 0x01, Int = 0x02 };
    Type type = Type::Map;
    QString key;
    QString text;
    qint32 number = 0;
    QList<Node> children;

    const Node* child(const QString& name) const; // case-insensitive, as Steam reads it
    Node* child(const QString& name);
    QString string(const QString& name) const;
    qint32 integer(const QString& name) const;
    void set(const QString& name, const QString& value);
    void set(const QString& name, qint32 value);
};

// Parses a binary KeyValues file (shortcuts.vdf). False on anything malformed: nothing is guessed.
bool parse(const QByteArray& bytes, Node* root);
QByteArray serialize(const Node& root);

// The id Steam gives a non-Steam shortcut, and names its grid art by: crc32(exe + name) | 0x80000000.
quint32 appId(const QString& quotedExe, const QString& appName);

struct Shortcut {
    QString appName;
    QString exe;           // quoted: "\"C:\\...\\XSEmuReloaded.exe\""
    QString startDir;      // quoted
    QString icon;          // a path, may be empty
    QString launchOptions; // "--play 1234ABCD"
};
// Adds the shortcut, or updates the one with the same launch options and exe. Returns its app id.
quint32 upsert(Node* root, const Shortcut& shortcut);
// The shortcut for these launch options, or nullptr.
const Node* find(const Node& root, const QString& launchOptions);

// Steam on this PC: its folder (registry HKCU\Software\Valve\Steam\SteamPath), else empty.
QString steamDir();
// The userdata\<id> folders that have a config folder, the one used last first.
QStringList users(const QString& steamDir);
bool steamRunning();

// "--play <title id>": the launcher opens and plays that game once the library has found it.
constexpr const char* kPlay = "--play";
QString playArgument(const QStringList& arguments);

struct Export {
    QString file;     // shortcuts.vdf
    QString backup;   // the copy of the file before the change; empty when there was none
    quint32 appId = 0;
    int art = 0;      // artwork files copied into config\grid
};
struct Art {
    QString grid, hero, logo; // local files, each may be empty
};
// Writes the shortcut into userDir\config\shortcuts.vdf and the art into userDir\config\grid. Refuses
// while Steam runs (unless checkSteam is false, for the tests).
bool exportGame(const QString& userDir, const Shortcut& shortcut, const Art& art, Export* done, QString* error, bool checkSteam = true);

}
