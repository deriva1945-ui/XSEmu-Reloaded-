#pragma once

// XSEmu Reloaded: the F10 menu of VODKA and VODKA for AMD in the player's language.
//
// Their own programs show the menu in English (and VODKA for AMD in Simplified Chinese too). The launcher
// can carry a build of the same version's published source whose only change is the menu's texts, in 13
// languages, in <launcher folder>\f10\<runner id>: the program (vodka-f10.exe), paquete.json (the version
// it is of, its size and SHA-256), the licence (GPL-3.0-or-later) and its full source.
//
// It is an option of the runner (kOption, off by default). While it is on and the installed version is the
// one the build is of, a run and a pre-cache start vodka-f10.exe, put beside the runner's vodka.exe because
// it reads the folders beside itself (shader-replace, mods, dlss). The runner's own vodka.exe is never
// changed, moved or renamed: with the option off, or another version installed, it is what runs, and
// vodka-f10.exe is taken away.

#include <QByteArray>
#include <QHash>
#include <QProcessEnvironment>
#include <QString>

struct RunnerSpec;

namespace TranslatedMenu {

constexpr const char* kOption = "translatedMenu";
constexpr const char* kProgram = "vodka-f10.exe";

struct Package {
    QString dir;
    QString version;   // the runner's version the build is of: "v0.9.2"
    qint64 bytes = -1;
    QByteArray sha256; // lowercase hex
    bool valid() const { return !version.isEmpty() && bytes > 0 && sha256.size() == 64; }
    QString program() const;
};

// The build the launcher carries for this runner; not valid() when there is none.
// XSEMU_F10_DIR names another folder than <launcher folder>\f10 (tests).
Package carried(const QString& runnerId);
// Whether `optionKey` is this option and the launcher has no build for the runner, so it is not listed.
bool hides(const QString& runnerId, const QString& optionKey);
// Why the option does nothing with the installed version; empty when it works with it.
QString unavailable(const QString& runnerId, const QString& installedVersion);

struct Choice {
    QString program;         // what to start
    bool translated = false; // it is vodka-f10.exe
    QString note;            // for the log: why the runner's own is used although the option is on
};
// What to start for a runner installed at `program`: puts vodka-f10.exe beside it, checked against its
// SHA-256, or takes it away. Any problem falls back to `program`, with the reason in note.
Choice choose(const RunnerSpec& spec, const QString& program, const QString& installedVersion, const QHash<QString, bool>& choices);

// The menu's language, the launcher's, unless the environment names one already (LARP_OVERLAY_LANG).
void addEnvironment(const Choice& choice, QProcessEnvironment* environment);

// vodka-f10.exe is beside a runner's program right now (NvidiaProfile asks for it only then).
bool placed();

}
