#pragma once

// XSEmu Reloaded (2026-12-08): AlicuecanoV6, the mod menu for larp, installed beside larp.exe at the
// player's request.
//
// The launcher carries the package in <launcher folder>\mods\AlicuecanoV6 (CMake copies it there from
// XSEMU_MODMENU_DIR at build time). The package is a folder with paquete.json, which names every file
// with its size and SHA-256:
//
//   xinput1_4.dll              the ScriptHook VI proxy, which loads shvi\shvi_core.dll
//   shvi\...                   the core, the natives, plugins\alicuecanov6.asi, the menu's languages, images
//   licencias\...              the licences (GPL-3.0) of both
//
// install() checks every file against paquete.json, copies them beside larp.exe (staged, then swapped
// in, so a failure leaves the folder as it was) and writes the package's paquete.json, with what it
// set aside, to shvi\alicuecanov6\paquete.json: that record says which version is installed. An
// xinput1_4.dll there before that is not a ScriptHook VI proxy is kept as xinput1_4.dll.bak and comes
// back on remove(). remove() deletes only the files on the record's list (the bundled list when an
// install by hand left none) and the folders that list made, once they are empty: anything else in the
// folder (settings the menu wrote, logs, the player's own files) stays.

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QProcessEnvironment>
#include <QString>

namespace ModMenu {

struct File {
    QString path;       // relative, with forward slashes, never leaving the package
    qint64 bytes = -1;
    QByteArray sha256;  // lowercase hex
};

struct Package {
    QString dir;        // the folder it was read from
    QString name;       // "AlicuecanoV6"
    QString version;    // "2026.12.08.0336"
    QString license;
    QList<File> files;
    QJsonObject json;   // paquete.json as it was read
};

// The package in use: XSEMU_MODMENU_PACKAGE when set (tests); else the newer (ModMenuUpdate::compareVersions)
// of shippedDir() and updatesDir() that reads, the shipped one when they are the same version.
QString bundledDir();
// XSEmu Reloaded (2026-12-10): the package the launcher carries, <application folder>\mods\AlicuecanoV6.
QString shippedDir();
// Where the mod menu's own updates go (ModMenuUpdate): <mods>\paquetes\AlicuecanoV6, in the launcher's
// data, so neither a launcher update nor a rebuild touches it.
QString updatesDir();
// Reads <dir>\paquete.json (a UTF-8 BOM is allowed). False with *error when it is missing, unreadable or
// names a file outside the package.
bool readPackage(const QString& dir, Package* out, QString* error);
// Every file of the package is there with its size and SHA-256. *error names the first that is not.
bool verifyPackage(const Package& package, QString* error);

// Whether this runner takes the mod menu: larp (NVIDIA), larp-amd, larp-arc (Intel Arc) and VODKA, all
// builds of larp's family, which load ScriptHook VI's xinput1_4.dll proxy from beside the program. larp
// (NVIDIA and AMD) is known to, and the player has confirmed that VODKA loads it too: both follow the mod
// menu's global switch alone. NOT VERIFIED for larp-arc: that its program imports xinput1_4.dll so
// Windows loads the proxy from its folder, that the proxy then works inside it, and that it passes
// ALICUECANOV6_DATOS on. The menu most likely just does not show up there, with no error;
// untestedOn()/untestedNotice() say so wherever the player turns it on.
bool appliesTo(const QString& runnerId);
// Whether the menu has not been tried on this runner yet (larp for Intel Arc only): it needs the player's
// own yes for that runner, and its run says so.
bool untestedOn(const QString& runnerId);
// The words for that, with the runner's name.
QString untestedNotice(const QString& runnerName);
// Names the menu's data folder in kDataEnv, for a runner that takes the menu (nothing for the others).
void addEnvironment(const QString& runnerId, const QString& modsRoot, QProcessEnvironment* environment);

enum class State {
    NotInstalled,  // no record and no proxy of ours
    Installed,     // the record names the bundled version
    Outdated,      // the record names another version, or the proxy is there with no record (installed by hand)
};
struct Status {
    State state = State::NotInstalled;
    QString version;        // the installed version, from the record; empty when unknown
    bool byHand = false;    // ScriptHook VI's proxy is there without the launcher's record
    bool foreignXinput = false; // an xinput1_4.dll that is not a ScriptHook VI proxy (install sets it aside)
};
// What is in programDir (the folder with larp.exe), against the bundled package (may be null).
Status status(const QString& programDir, const Package* bundled);

// Install or update. *note says what was set aside (the foreign xinput1_4.dll), empty when nothing.
bool install(const Package& package, const QString& programDir, QString* error, QString* note = nullptr);
// Remove the package's files from programDir and put back what install() set aside. *note as install's.
bool remove(const QString& programDir, const Package* bundled, QString* error, QString* note = nullptr);

// Whether a file is a ScriptHook VI proxy: it names shvi_core.dll inside.
bool isShviProxy(const QString& path);
// shvi\alicuecanov6\paquete.json, relative to the program folder.
QString recordPath();

// --- Preinstalled (Mods page) ---------------------------------------------------------------------
// The mod menu is a preinstalled mod: ModDeploy puts it beside larp.exe for each run and takes it away
// after, so a runner update never loses it. The player's own files the menu writes (its settings, saved
// cars and places) live outside the runner, in dataDir(), which the run names in kDataEnv.

// The environment variable the menu reads its data folder from.
inline constexpr const char* kDataEnv = "ALICUECANOV6_DATOS";
// <modsRoot>/data/AlicuecanoV6
QString dataDir(const QString& modsRoot);
// The player's files the menu keeps in its data folder: ajustes.ini, garaje.txt, lugares.txt.
QStringList settingsFiles();
// Which of settingsFiles() a program folder holds in shvi\alicuecanov6\.
QStringList settingsIn(const QString& programDir);
// Copies settingsIn(programDir) to dataDir; one already there is kept first as <name>.antes-<stamp>.
// Nothing in programDir is changed. *taken: the names copied.
bool takeSettings(const QString& programDir, const QString& dataDir, QStringList* taken, QString* error);
// settingsIn(programDir) that dataDir has neither as it is now nor took from anywhere before
// (takeSettings keeps each copied file's SHA-256 in <dataDir>/taken.json).
QStringList pendingSettings(const QString& programDir, const QString& dataDir);
// Moves a mod menu installed in programDir (by hand, or by the earlier Install button) into `into`, in
// the same layout: the package's files (bundled's list, or the record's) and the proxy. Nothing is
// deleted; anything else in programDir stays. *moved: how many files.
bool setAside(const QString& programDir, const Package* bundled, const QString& into, int* moved, QString* error);

}
