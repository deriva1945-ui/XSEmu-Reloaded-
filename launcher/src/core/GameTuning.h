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

#include <QList>
#include <QString>
#include <QVariant>

class AppSettings;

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
    bool known() const { return cause != Cause::Unknown; }
};

// runnerId: the runner the game ran with ("larp", "larp-amd"); vram: dedicated video memory, 0 unknown.
Diagnosis diagnose(int exitCode, const QString& runnerId, quint32 vendorId, quint64 vramBytes);

// --- memory assistant -----------------------------------------------------------------------------

struct VramAdvice {
    quint64 vramBytes = 0;
    QString summary;       // one line for the card; empty when the defaults fit
    QList<Change> changes;
    bool any() const { return !changes.isEmpty(); }
};
VramAdvice vramAdvice(quint64 vramBytes, const QString& runnerId);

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
