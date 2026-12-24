#pragma once

// XSEmu Reloaded (2026-12-07): the NVIDIA driver profile larp needs, written with NVIDIA's own
// driver settings API (NVAPI DRS, NvAPI_DRS_*), loaded from the driver's nvapi64.dll at run time.
//
// What it writes, and only after the player said yes (RunnerSetup's prompt before Play, or the
// button on the runner's card): a profile named kProfileName with setting 0x001ABC0F (the shader heap
// size) at kValue (0x80000000, 2048 MiB, as larp 1.3.0 asks: larp.exe nv-profile --mb 2048), and the applications game_scarlett_master.exe and larp.exe in
// it. An application that already belongs to another profile stays there: that profile gets the
// setting instead (only raised, never lowered). It is what was otherwise done by hand with NVIDIA
// Profile Inspector.
//
// It never touches anything on a PC without an NVIDIA driver: query() says NotNvidia and apply()
// writes nothing. Writing usually needs administrator rights: apply() then answers NeedsAdmin and the
// launcher runs itself once more as administrator (--nvidia-profile apply), through Windows' prompt.
//
// The command line (main.cpp) answers with exit codes, as RunnerSetup steps read them:
//   XSEmuReloaded.exe --nvidia-profile check|apply|remove
//   0 done (set / removed), 1 failed, 2 needs administrator rights, 3 not an NVIDIA PC, 4 not set yet

#include <QList>
#include <QString>
#include <QStringList>

namespace NvidiaProfile {

constexpr quint32 kSettingId = 0x001ABC0F; // the D3D12 shader heap size, in bytes
constexpr quint32 kValue = 0x80000000;     // 2048 MiB
constexpr const char* kProfileName = "XSEmu Reloaded (larp)";
constexpr const char* kCommand = "--nvidia-profile";

QStringList executables(); // game_scarlett_master.exe, larp.exe, vodka.exe (VODKA, larp's fork), vodka-f10.exe (TranslatedMenu.h)

enum class Outcome { Done, Failed, NeedsAdmin, NotNvidia, NotDone };
int exitCode(Outcome outcome);

struct AppState {
    QString exe;
    QString profile;        // the profile it belongs to; empty: none
    bool hasSetting = false;
    quint32 value = 0;      // the setting's value in that profile
    bool ok() const { return !profile.isEmpty() && hasSetting && value >= kValue; }
};

struct Status {
    Outcome outcome = Outcome::Failed; // Done: every application is set; NotDone: something is missing
    QString message;                   // one line, for a log or the setup step's state
    QList<AppState> apps;
    bool ourProfile = false;           // kProfileName exists
};

struct Result {
    Outcome outcome = Outcome::Failed;
    QString message;
    QStringList changes; // what was written, one line each
};

// Read only: needs no administrator rights.
Status query();
// Writes the profile, the setting and the applications; SaveSettings once at the end.
Result apply();
// Deletes kProfileName (applications in other profiles keep what they had).
Result remove();

// main.cpp: "check", "apply" or "remove"; prints one line and returns the exit code.
int runCommand(const QString& verb);

}
