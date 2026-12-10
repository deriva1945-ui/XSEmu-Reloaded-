#pragma once

// XSEmu Reloaded: changes to a game's per-game overrides that the launcher proposes and can take back,
// and what it reads to propose them.
//
//   Reversible changes  apply() stores a game's overrides (AppSettings::gameOverrides) and keeps, under
//                       "tuning/<source>", what each key held before; undo() puts those back, but only
//                       where the key still holds what apply() wrote (a choice the player made since is
//                       left alone). One journal per source ("crash", "vram"): applying a source again
//                       first takes back its last change.
//   Crash doctor        diagnose(): the exit codes LarpCity's README lists for larp, the likely cause and
//                       its remedy, by the GPU's vendor and video memory.
//   Memory assistant    vramAdvice(): the console and memory budgets for a card's video memory.
//   Graphics file       graphicsFile(): the game's ttdb_graphics.ttpf, which must be 34,411,776 bytes.
//   Cache cost          cacheCost(): the "Cache: NONE / PARTIAL / FULL" line LarpCity's release notes carry.
//
// Nothing here is per frame; graphicsFile() walks at most a few folders of the game's directory.

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

class AppSettings;
struct RunnerSpec;

namespace GameTuning {

constexpr quint32 kVendorNvidia = 0x10DE;
constexpr quint32 kVendorAmd = 0x1002;
constexpr quint32 kVendorIntel = 0x8086;

struct Change {
    QString key;    // a gameOverrides key: "device_type", "option/larp/streamBudget", "keptMips"
    QVariant value; // what it is set to; invalid takes the choice away
    bool operator==(const Change& o) const { return key == o.key && value == o.value; }
};

QString journalKey(const QString& source); // "tuning/crash"
bool applied(const AppSettings& settings, const QString& titleId, const QString& source);
// The changes the journal holds (what apply() wrote), for the page to say what is in effect.
QList<Change> appliedChanges(const AppSettings& settings, const QString& titleId, const QString& source);
void apply(AppSettings& settings, const QString& titleId, const QString& source, const QList<Change>& changes);
// False when the source has nothing applied. *kept: keys left alone because the player changed them since.
bool undo(AppSettings& settings, const QString& titleId, const QString& source, QStringList* kept = nullptr);
// Whether every change already holds its value (nothing to apply).
bool inEffect(const AppSettings& settings, const QString& titleId, const QList<Change>& changes);

// --- crash doctor ---------------------------------------------------------------------------------

enum class Cause {
    Unknown,
    DeviceRemoved,       // 0x887A0005 (-2005270523)
    AccessViolation,     // 0xC0000005 (-1073741819); on AMD, the driver's shader compiler (amdxc64.dll)
    StackBuffer,         // 0xC0000409 (-1073740791): the wrong GPU or video memory ran out
    MissingGraphicsFile, // 0x80000003 (-2147483645): ttdb_graphics.ttpf missing
    RiskyOptions,        // no code of its own: a crash or a run that ended by itself at once, with
                         // experimental switches on (riskyOptions)
};

struct Diagnosis {
    Cause cause = Cause::Unknown;
    int exitCode = 0;
    QString title;       // one line: "The graphics device was removed"
    QString explanation; // what it means and what the remedy does
    QList<Change> changes;           // the per-game remedy, reversible
    bool nvidiaProfile = false;      // also offer the runner's NVIDIA driver profile step
    bool clearCache = false;         // also offer to clear the runner's cache (after a backup)
    bool checkGraphicsFile = false;  // look at ttdb_graphics.ttpf
    QString otherRunner;             // a runner the remedy suggests instead ("larp-amd"); empty: none
    QStringList riskyOptions;        // the experimental switches that were on, by their labels
    bool known() const { return cause != Cause::Unknown; }
};

// runnerId: the runner the game ran with ("larp", "larp-amd"); vram: dedicated video memory, 0 unknown.
Diagnosis diagnose(int exitCode, const QString& runnerId, quint32 vendorId, quint64 vramBytes);

// XSEmu Reloaded: a runner's switches that can close the game at its start on some PCs (larp's MFG
// unlocker, its preload, keeping every pipeline). Empty: the switch is not one of them; otherwise one
// sentence of why, for the switch's row and the crash doctor.
QString riskyOptionWhy(const QString& runnerId, const QString& key);
// A run that ended by itself this soon (seconds) is read like a crash when risky switches were on.
inline constexpr qint64 kShortRunSeconds = 120;
// The switches of `spec` that riskyOptionWhy() names and `choices` (AppSettings::runnerOptions for the
// game) has on. When `suspicious` (a crash, or a run that ended by itself within kShortRunSeconds) and
// any is on, the diagnosis names them as a possible cause and its remedy turns them off for the game,
// reversibly; a diagnosis with a cause of its own keeps it and gains them.
void addRiskyOptions(Diagnosis& d, const RunnerSpec& spec, const QHash<QString, bool>& choices, bool suspicious);
// The switches riskyOptionWhy() names that are on, as "Label (VARIABLE=1)" (English, for a bug report).
QStringList riskyOptionsOn(const RunnerSpec& spec, const QHash<QString, bool>& choices);
// A game's last run (AppSettings::lastRun) that addRiskyOptions reads as suspicious: a crash code, or
// "ended": "byItself" within kShortRunSeconds.
bool suspiciousRun(const QVariantMap& lastRun);

// --- memory assistant -----------------------------------------------------------------------------

struct VramAdvice {
    quint64 vramBytes = 0;
    QString summary;       // one line for the card; empty when the defaults fit
    QList<Change> changes;
    bool any() const { return !changes.isEmpty(); }
};
VramAdvice vramAdvice(quint64 vramBytes, const QString& runnerId);

// --- Series X balance (XSEmu Reloaded) ------------------------------------------------------------
//
// XSEmu Core was made for Series S (core/crates/memory/src/profile.rs: its Series X profile only grows
// the memory, 10,208 MiB against 7,998, and keeps Lockhart's GPU; ARCHITECTURE.md: "The default console
// profile is Series S"), and upstream discontinued it on 2026-12-07. With larp the console is its own
// `--console series-x`, and the title asks for more video memory as a Series X (its streaming budget is
// 6236 MB against 3977 MB, runners/catalog.json). The Series X balance is what brings a Series X run
// within this PC with larp's own settings only, the ones its catalog entry names:
//   video memory <= 12.5 GB  keptMips 512 (LARP_KEPT_MIPS_MB) and a resolution (LARP_RESOLUTION) of at
//                            most 2560x1440 ("below 3840x2160 a Series X needs less video memory")
//   video memory <= 8.5 GB   also at most 1920x1080 and the lower stream budget (--stream-budget 2000)
//   memory < 17 GB           preload off (LARP_PRELOAD costs memory)
//   memory < 60 GB           keep every pipeline off (LARP_KEEP_GRAPHICS_PIPELINES wants 64 GB)
// A resolution is never above the monitor's when Analyze my PC knows it. Nothing for a value 0 (unknown).
inline constexpr char kSeriesXSource[] = "seriesx"; // the journal: gameOverrides "tuning/seriesx"

// The largest of `choices` ("2560x1440", ...) the video memory allows a Series X, within the monitor
// when its size is known (0: unknown); empty when the card needs no cap (more than 12.5 GB) or none fits.
QString seriesXResolution(quint64 vramBytes, int displayWidth, int displayHeight, const QStringList& choices);

struct SeriesXPc {
    quint64 vramBytes = 0, ramBytes = 0; // 0: unknown
    int displayWidth = 0, displayHeight = 0;
};
// The balance for one game's runner: only the settings and switches `spec` has; `choices` is
// AppSettings::runnerOptions(spec.id, titleId), for the switches it turns off only when they are on.
VramAdvice seriesXBalance(const RunnerSpec& spec, const SeriesXPc& pc, const QHash<QString, bool>& choices);

// Before a run: when the game runs as a Series X (deviceType "anaconda"), applies the balance for the
// game, reversibly, under kSeriesXSource, leaving alone every key the player chose himself; when it
// runs as a Series S, takes the balance back. Returns one line for the run's log, empty when nothing
// changed.
QString balanceSeriesX(AppSettings& settings, const QString& titleId, const RunnerSpec& spec, const QString& deviceType,
                       const SeriesXPc& pc);

// --- graphics file --------------------------------------------------------------------------------

constexpr qint64 kGraphicsFileBytes = 34411776;
constexpr const char* kGraphicsFileName = "ttdb_graphics.ttpf";

struct GraphicsFile {
    enum class State { NotFound, Right, WrongSize } state = State::NotFound;
    QString path;
    qint64 bytes = 0;
};
// Looks for it in gameDir and its folders up to `depth` levels down (the first found wins).
GraphicsFile graphicsFile(const QString& gameDir, int depth = 3);

// --- cache cost -----------------------------------------------------------------------------------

enum class CacheCost { Unknown, None, Partial, Full };
// From release notes: "Cache: NONE", "cache: full", "Cache: PARTIAL" (the first one found).
CacheCost cacheCost(const QString& releaseNotes);
QString cacheCostText(CacheCost cost); // a sentence for the update's notes; empty for Unknown

}
