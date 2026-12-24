#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

#include <memory>
#include <optional>

// One finished warm-up, as the Warm-up page's "Recent runs" table shows it.
struct WarmupRun {
    // NothingToBuild: a runner's pre-cache ended cleanly with no work, and message says why
    enum class Result { Finished, Cancelled, StoppedPartWay, Failed, NothingToBuild };

    QString titleId;    // the game the user started it for (the cache itself is machine-wide)
    QString titleName;
    QString runnerId;   // empty: XSEmu's warm-up; else the runner whose pre-cache this was
    qint64 done = 0;    // pipelines built (built + failed)
    qint64 total = 0;
    qint64 failed = 0;
    qint64 left = -1;   // pipelines this pass did not build (-1: the emulator did not say)
    double tookS = 0;
    Result result = Result::Finished;
    int exitCode = 0;
    bool full = false;
    bool stoppedForRam = false; // ended part way while waiting at the RAM floor
    QString message;            // error text for Failed; why for NothingToBuild; a note for Finished
    QString profile;            // XSEmu's warm-up: LaunchConfig::profileIdentity it ran with; empty: not recorded
    QDateTime finishedAt;

    QVariantMap toMap() const;
    static WarmupRun fromMap(const QVariantMap& m);
};

Q_DECLARE_METATYPE(WarmupRun)

// The warm-up the launcher is running now, kept in AppSettings (Key::WarmupInFlight) while it runs and
// dropped when its result lands. A launcher that closes or dies mid-pass leaves it behind, so the next
// start knows which pass it was and how far it got and offers Continue instead of a fresh pass.
struct WarmupCheckpoint {
    QString titleId;
    QString titleName;
    QString runnerId;  // empty: XSEmu Core's warm-up
    QString profile;   // the run profile the pass started with; empty: not recorded
    bool full = false; // the pass was started with --full
    QString phase;     // the phase it had reached; empty: none reported yet
    QDateTime startedAt;

    bool isValid() const { return startedAt.isValid(); }
    QVariantMap toMap() const;
    static WarmupCheckpoint fromMap(const QVariantMap& m);
};

// Launcher preferences (QSettings ini at Paths::settingsFile()). Every setter writes at once and
// emits changed(key) with one of the AppSettings::Key constants, so a page can follow one setting:
//
//   connect(&settings, &AppSettings::changed, this, [this](const QString& key) {
//       if (key == AppSettings::Key::Offline) refresh();
//   });
//
// Per-title emulator settings do not live here: they are the title's xcl.toml (TitleConfig).
class AppSettings : public QObject {
    Q_OBJECT
public:
    enum class ThemeMode { System, Light, Dark };

    struct Key {
        static constexpr const char* Theme = "ui/theme";
        static constexpr const char* Language = "ui/language"; // XSEmu Reloaded: Language::Info::code; "" = the system's
        static constexpr const char* GameFolders = "library/folders";
        static constexpr const char* FirstLaunchDone = "app/firstLaunchDone";
        static constexpr const char* QuickStartStep = "app/quickStartStep";      // XSEmu Reloaded
        static constexpr const char* DefaultDeviceType = "console/defaultDeviceType";
        static constexpr const char* SeriesXBalance = "console/seriesXBalance";
        static constexpr const char* Offline = "network/offline";
        static constexpr const char* OverlayDefault = "overlay/default";
        static constexpr const char* KeepAwake = "play/keepAwake";               // XSEmu Reloaded
        static constexpr const char* RunnerChannels = "runners/channels";        // XSEmu Reloaded
        static constexpr const char* SaveHistoryKeep = "saves/historyKeep";      // XSEmu Reloaded
        static constexpr const char* SaveCloudFolder = "saves/cloudFolder";      // XSEmu Reloaded
        static constexpr const char* DiscordPresence = "play/discordPresence";   // XSEmu Reloaded
        static constexpr const char* DiscordClientId = "play/discordClientId";   // XSEmu Reloaded
        static constexpr const char* DiscordCoverAsset = "play/discordCoverAsset"; // XSEmu Reloaded
        static constexpr const char* DiscordStatusText = "play/discordStatusText"; // XSEmu Reloaded
        static constexpr const char* DiscordOffered = "play/discordOffered";     // XSEmu Reloaded
        static constexpr const char* PerfLogOffered = "diagnosis/perfLogOffered"; // XSEmu Reloaded, plan 6
        static constexpr const char* ScriptStart = "play/scriptStart";           // XSEmu Reloaded
        static constexpr const char* ScriptEnd = "play/scriptEnd";               // XSEmu Reloaded
        static constexpr const char* AdaptiveMemory = "play/adaptiveMemory";     // XSEmu Reloaded
        static constexpr const char* GamepadMenu = "play/gamepadMenu";           // XSEmu Reloaded
        static constexpr const char* GamePause = "play/gamePause";               // XSEmu Reloaded
        static constexpr const char* GamePauseLimit = "play/gamePauseLimitMinutes"; // XSEmu Reloaded
        static constexpr const char* TvModeAtStart = "app/tvModeAtStart";        // XSEmu Reloaded
        static constexpr const char* TextScale = "app/textScale";                // XSEmu Reloaded
        static constexpr const char* ReduceMotion = "app/reduceMotion";          // XSEmu Reloaded
        static constexpr const char* HighContrast = "app/highContrast";          // XSEmu Reloaded
        static constexpr const char* SettingsAdvanced = "ui/settingsAdvanced";   // XSEmu Reloaded, block 6: a view choice, not shared
        static constexpr const char* SettingsSection = "ui/settingsSection";     // XSEmu Reloaded, block 6: SettingsIndex::sectionIds()
        static constexpr const char* TrustedPresetKeys = "presets/trustedKeys";  // XSEmu Reloaded
        static constexpr const char* LinuxTool = "linux/tool";
        static constexpr const char* LinuxUmuRun = "linux/umuRun";
        static constexpr const char* LinuxProton = "linux/proton";
        static constexpr const char* LinuxWine = "linux/wine";
        static constexpr const char* SteamGridDbKey = "covers/steamGridDbKey";
        static constexpr const char* ArtLookups = "covers/lookups";
        static constexpr const char* WindowGameBarAutoHide = "ingame/windowBarAutoHide";
        static constexpr const char* DefaultRunner = "runners/default";
        static constexpr const char* RunnersFolder = "runners/folder";
        static constexpr const char* RunnerLocations = "runners/locations";
        static constexpr const char* CustomRunners = "runners/custom";
        static constexpr const char* FoundSaves = "saves/found";
        static constexpr const char* RunnerOptions = "runners/options";
        static constexpr const char* RunnerSetup = "runners/setup";
        static constexpr const char* RunnerTerms = "runners/terms";
        static constexpr const char* CoreSettingsSchema = "core/settingsSchema";
        static constexpr const char* RunnerCatalogUrl = "runners/catalogUrl";
        static constexpr const char* StoreOfflineError = "network/storeOfflineError";
        static constexpr const char* CrashDumps = "logs/crashDumps";
        static constexpr const char* ShaderCacheDir = "shaders/cacheDir";
        static constexpr const char* XclDefaultsPrefix = "xcl/"; // + an xcl.toml key
        static constexpr const char* EmulatorPath = "emulator/path";
        static constexpr const char* BusyMarker = "emulator/busyMarker";
        static constexpr const char* LaunchNeedMb = "memory/launchNeedMb";
        static constexpr const char* GameOverrides = "games/overrides";
        static constexpr const char* RecentWarmups = "warmup/recentRuns";
        static constexpr const char* WarmupInFlight = "warmup/inFlight";
        static constexpr const char* PlayStats = "games/play";
        static constexpr const char* LibrarySort = "library/sort";
        static constexpr const char* LibraryView = "library/view";
        static constexpr const char* RunnersExpanded = "runners/expanded";
        static constexpr const char* RunProfile = "emulator/runProfile";
        static constexpr const char* XsemuWarmup = "warmup/xsemu";
        static constexpr const char* SaveSync = "saves/autoSync";
        static constexpr const char* CheckForUpdates = "update/automatic";
        static constexpr const char* PrereleaseUpdates = "update/prereleases";
        static constexpr const char* LastUpdateCheck = "update/lastChecked";
        static constexpr const char* AnnouncedUpdate = "update/announcedVersion";
    };

    static constexpr int kRecentWarmupLimit = 20;
    // No fixed run floor: a launch only needs the 1 GB floor free (EmulatorController::kRamFloorMb)
    // plus whatever the user configures here.
    static constexpr int kDefaultLaunchNeedMb = 0;

    // Opens Paths::settingsFile(), or the given ini file.
    explicit AppSettings(QObject* parent = nullptr);
    explicit AppSettings(const QString& iniPath, QObject* parent = nullptr);
    ~AppSettings() override;

    QString fileName() const;
    // True the first time it is asked for name (a [migrations] key), then false: a one-time step.
    bool takeMigration(const char* name);
    // Reads the file again: another QSettings on it wrote (XsemuImport); what this one set is kept.
    void reload();

    ThemeMode theme() const;
    void setTheme(ThemeMode mode);
    // XSEmu Reloaded: the launcher's language (Language.h), applied at the next start; "" = the system's.
    QString language() const;
    void setLanguage(const QString& code);
    static QString toString(ThemeMode mode);
    static ThemeMode themeFromString(const QString& s);

    QStringList gameFolders() const;
    void setGameFolders(const QStringList& folders);
    // Data folders of runner installs set up before the launcher (RunnerDetect::SaveHome): label ->
    // folder. The save sync reads them as sources (SaveTransfer::retiredTargets) and never writes them.
    QMap<QString, QString> foundSaves() const;
    void addFoundSaves(const QMap<QString, QString>& byLabel);

    bool firstLaunchDone() const;
    void setFirstLaunchDone(bool done);
    // the Quick Start step it was left on, to open there again (0 once it is done)
    int quickStartStep() const;
    void setQuickStartStep(int step);

    // "lockhart" (Series S, the default) or "anaconda" (Series X): written into a title's xcl.toml
    // before its first launch when the file has no device_type yet.
    QString defaultDeviceType() const;
    void setDefaultDeviceType(const QString& deviceType);
    // XSEmu Reloaded, on by default: a game that runs as a Series X gets larp's memory settings for this
    // PC before each run (GameTuning::balanceSeriesX), reversibly; off takes them back at the next run.
    bool seriesXBalance() const;
    void setSeriesXBalance(bool on);

    // On by default: games start with XCL_NETWORK=0.
    bool offline() const;
    void setOffline(bool offline);

    bool overlayDefault() const;
    void setOverlayDefault(bool on);

    // XSEmu Reloaded: the screen and the PC stay awake while a game runs (on by default).
    // XSEmu Reloaded: a runner's update channel (RunnerSpec::Channel::key); "" is its default.
    QString runnerChannel(const QString& id) const;
    void setRunnerChannel(const QString& id, const QString& key);
    // XSEmu Reloaded: how many copies of a game's saves the history keeps (5 to 100, 10 by default),
    // and the folder each copy also goes to (empty: none).
    int saveHistoryKeep() const;
    void setSaveHistoryKeep(int keep);
    QString saveCloudFolder() const;
    void setSaveCloudFolder(const QString& folder);
    bool keepAwake() const;
    void setKeepAwake(bool on);
    // XSEmu Reloaded: Discord Rich Presence (DiscordPresence), off by default, with the built-in
    // application or one of the player's own (Advanced; empty: the built-in one).
    bool discordPresence() const;
    void setDiscordPresence(bool on);
    QString discordClientId() const;
    void setDiscordClientId(const QString& id);
    // Advanced: the art asset of the player's own application shown when the game's cover has no
    // public address. Empty: no picture then.
    QString discordCoverAsset() const;
    void setDiscordCoverAsset(const QString& name);
    // Advanced: what shows next to the player's name, "title" (the game's, the default) or "app" (the
    // application's own name); read through DiscordPresence::shapeFor.
    QString discordStatusText() const;
    void setDiscordStatusText(const QString& mode);
    // Whether the one-time offer at Play was shown (DiscordPresence::takeOffer): never asked again.
    // XSEmu Reloaded: a feature offered once in its own line (OfferLine), by name ("tvMode", "saveCloud"):
    // never offered again once it was shown
    bool offered(const QString& name) const;
    void setOffered(const QString& name);
    bool discordOffered() const;
    void setDiscordOffered(bool shown);
    // Plan 6: whether the deep diagnosis offered Performance Log Users once (DeepDiagnosis): never asked again.
    bool perfLogOffered() const;
    void setPerfLogOffered(bool shown);
    // XSEmu Reloaded: a program or script run when a game starts and when it ends (SessionScripts),
    // for every game; a game's own (its overrides' "script/start" and "script/end") goes first.
    QString scriptStart() const;
    void setScriptStart(const QString& path);
    QString scriptEnd() const;
    void setScriptEnd(const QString& path);
    // XSEmu Reloaded, block 3: the memory budget learned from sessions (SessionLearning, off by
    // default); the gamepad menu while a game runs (Back + Start held, on by default); TV mode when the
    // launcher opens; text size (100, 125 or 150 %) and less motion; the preset keys the player trusts
    // ("fingerprint=name", PresetSigning).
    bool adaptiveMemory() const;
    void setAdaptiveMemory(bool on);
    bool gamepadMenu() const;
    void setGamepadMenu(bool on);
    // XSEmu Reloaded: Pause, freezing the game's processes (GamePause), off by default; and the longest a
    // pause may last in minutes (Advanced), 0: no limit
    bool gamePause() const;
    void setGamePause(bool on);
    int gamePauseLimitMinutes() const;
    void setGamePauseLimitMinutes(int minutes);
    bool tvModeAtStart() const;
    void setTvModeAtStart(bool on);
    int textScale() const;
    void setTextScale(int percent);
    // Block 6: Settings shows the advanced rows (off by default; a view choice, so never shared) and
    // reopens on the section last open (its id, not its place in the list).
    bool settingsAdvanced() const;
    void setSettingsAdvanced(bool on);
    QString settingsSection() const;
    void setSettingsSection(const QString& id);
    bool reduceMotion() const;
    void setReduceMotion(bool on);
    bool highContrast() const;
    void setHighContrast(bool on);
    QStringList trustedPresetKeys() const;
    void setTrustedPresetKeys(const QStringList& keys);

    // Linux: what runs a runner's Windows program (WineLauncher). The tool is "auto" (the default:
    // umu-run, else Proton, else Wine), "umu", "proton" or "wine"; each path empty means found on
    // its own (umu-run and wine on PATH, the Proton build by WineLauncher::pickProton).
    QString linuxTool() const;
    void setLinuxTool(const QString& tool);
    QString linuxUmuRun() const;
    void setLinuxUmuRun(const QString& path);
    QString linuxProton() const;
    void setLinuxProton(const QString& folder);
    QString linuxWine() const;
    void setLinuxWine(const QString& path);

    // A personal SteamGridDB key (advanced, empty by default): art then comes from SteamGridDB
    // directly instead of through XSEmu's proxy.
    QString steamGridDbKey() const;
    void setSteamGridDbKey(const QString& key);
    bool artLookups() const; // on by default: the launcher downloads game art from SteamGridDB
    void setArtLookups(bool on);

    // The in-game bar while the game plays in a window: always shown (false, the default) or
    // auto-hidden until the mouse reaches the top edge (true). Launcher-side only.
    bool windowGameBarAutoHide() const;
    void setWindowGameBarAutoHide(bool on);

    // The runner a game uses unless its "runner" override names another, as stored: empty when none
    // was chosen, and possibly an id no runner has any more (a removed Core). RunnerManager::runnerFor
    // resolves what actually runs.
    QString defaultRunner() const;
    void setDefaultRunner(const QString& id);
    // The runner this game asks for: its override, else the default, as stored (see defaultRunner).
    QString runnerFor(const QString& titleId) const;
    // Where runners are kept (empty: %LOCALAPPDATA%\XSEmu\runners; XSEMU_RUNNERS_DIR wins over it).
    QString runnersFolder() const;
    void setRunnersFolder(const QString& dir);
    // Where the runner list is fetched from, in order: RunnerCatalog::defaultUrls() (runners/catalog.json
    // on this repository's main, then its mirror) unless the settings file names one address, for
    // testing a catalog before it lands. No page sets it. RunnerCatalog::urlProblem still applies:
    // https, or http to this PC.
    QList<QUrl> runnerCatalogUrls() const;
    void setRunnerCatalogUrl(const QString& url);
    // Runners moved somewhere else: id -> the folder that holds <id>. An empty folder clears it.
    QHash<QString, QString> runnerLocations() const;
    QVariantMap customRunners() const;
    void setCustomRunner(const QString& repo, const QVariantMap& source);
    // It has been installed at least once: from now on a folder that is gone makes it "Not found"
    // rather than never installed, so the card offers Locate/Remove instead of Install.
    void markCustomRunnerInstalled(const QString& repo);
    // Change one field of a user-added runner's stored entry (its settings key
    // in any letter case); false when no entry has that key.
    bool setCustomRunnerValue(const QString& key, const QString& field, const QVariant& value);
    // Drop a user-added runner's stored entry only (its settings key in any letter case),
    // leaving locations, switches, defaults and game overrides alone; false when absent.
    // A replacement that never installed uses it to roll back to no entry.
    bool unsetCustomRunner(const QString& key);
    // Forget a user-added runner (the entry whose repo matches, in any letter case): its entry, its
    // location, its switches, a default that named it (which becomes fallbackRunner) and every game's
    // "runner" override naming it. Files on disk are left alone.
    void removeCustomRunner(const QString& repo, const QString& runnerId, const QString& fallbackRunner);
    void setRunnerLocation(const QString& id, const QString& folder);
    // A runner's switches (RunnerSpec::options) the user turned on or off; one not set keeps its default.
    QHash<QString, bool> runnerOptions(const QString& id) const;
    void setRunnerOption(const QString& id, const QString& key, bool on);
    // The switches one game's runs get: the runner's (above) with the game's own on top, which
    // gameOverrides keeps under gameOptionKey and its details page sets.
    QHash<QString, bool> runnerOptions(const QString& id, const QString& titleId) const;
    static QString gameOptionKey(const QString& runnerId, const QString& key); // "option/larp/skipIntro"
    // What a runner's setup steps (RunnerSpec::setup) last answered on this PC, by step key: RunnerSetup
    // keeps {"outcome", "at", "line"} for each.
    QVariantMap runnerSetup(const QString& id) const;
    void setRunnerSetup(const QString& id, const QString& key, const QVariantMap& state);
    // The terms the player accepted for a runner, as RunnerSpec::termsKey was then; empty: none yet.
    QString acceptedRunnerTerms(const QString& id) const;
    void setAcceptedRunnerTerms(const QString& id, const QString& key);

    // The schema the protocol Core sent last (its v2 "settings" line), kept so Game details can offer
    // its settings per game between runs; empty until a Core has sent one.
    QJsonArray coreSettingsSchema() const;
    void setCoreSettingsSchema(const QJsonArray& schema);

    // On by default: games start with XCL_STORE=offline-error (store context opens, every store
    // query fails with the store network error). Off: the store API is refused as unavailable.
    bool storeOfflineError() const;
    void setStoreOfflineError(bool on);

    // On by default: games start with XCL_FULL_DUMP=<title>\logs\dumps (LaunchConfig::crashDumpDir).
    bool crashDumps() const;
    void setCrashDumps(bool on);

    // The user's shader cache folder (empty: XSEmu's default); LaunchConfig applies it as XCL_DXIL_CACHE.
    QString shaderCacheDirOverride() const;
    void setShaderCacheDirOverride(const QString& dir);

    // Launcher-wide defaults for xcl.toml keys, written into each title's xcl.toml at launch
    // (LaunchConfig::titleValues). Invalid when the user never set one: the title keeps its own value.
    // changed() carries Key::XclDefaultsPrefix + the key.
    QVariant xclDefault(const QString& tomlKey) const;
    void setXclDefault(const QString& tomlKey, const QVariant& value);
    void clearXclDefault(const QString& tomlKey);
    // XSEmu Reloaded, the Settings page's Reset: what is stored under a key (invalid when nothing is), and
    // forgetting it, which leaves the setting as it comes. A key of its own only, never a map of games.
    QVariant stored(const QString& key) const;
    void forget(const QString& key);

    // The user's override of the emulator executable (empty: none).
    QString emulatorPathOverride() const;
    void setEmulatorPathOverride(const QString& path);
    // The executable used: env XSEMU_EMULATOR, else the override, else Paths::defaultEmulatorPath().
    QString emulatorPath() const;
    static bool emulatorPathFromEnvironment(); // XSEMU_EMULATOR is set, so the override is not used
    // A file whose existence means another job holds the emulator (Play and Warm-up wait): env
    // XSEMU_BUSY_MARKER, else the setting; empty: none.
    QString busyMarker() const;
    void setBusyMarker(const QString& path);

    // Free RAM a game launch asks for on top of the 1 GB floor.
    int launchNeedMb() const;
    void setLaunchNeedMb(int mb);

    // The environment XSEmu runs with for Play and the warm-up, one KEY=VALUE per line (LaunchConfig::
    // runEnvironment). defaultRunProfile() until the user edits it; reset forgets the edit.
    static const QStringList& defaultRunProfile();
    QStringList runProfile() const;
    void setRunProfile(const QStringList& lines);
    void resetRunProfile();
    // A game's own run profile (the "runProfile" game override), replacing the global one; empty when it has none.
    std::optional<QStringList> gameRunProfile(const QString& titleId) const;

    // Launcher-side per-game choices (not xcl.toml): an open map per title id.
    QVariantMap gameOverrides(const QString& titleId) const;
    // XSEmu Reloaded: the one-time move of larp's settings into its own files, per runner and game
    // (LarpSettingsSync::migrateOnce), kept at "runners/larpFileSync/<runnerId>/<titleId>": empty until it ran.
    QVariantMap larpFileSync(const QString& runnerId, const QString& titleId) const;
    void setLarpFileSync(const QString& runnerId, const QString& titleId, const QVariantMap& state);
    void clearLarpFileSync(const QString& runnerId, const QString& titleId);
    void setGameOverride(const QString& titleId, const QString& key, const QVariant& value);
    void clearGameOverride(const QString& titleId, const QString& key);

    // XSEmu Core's own warm-up (xsemu-core warm-up): on by default, turned off with Settings > Shaders >
    // Offer a warm-up at Play. Off hides it everywhere: Warm-up page, Game details, the warm-up prompt
    // before Play and the shader-state badges. Runner pre-caches are not affected.
    bool xsemuWarmup() const;
    void setXsemuWarmup(bool on);

    // Automatic save conversion between runners (SaveSync): on by default, turned off with Settings >
    // Saves > Bring saves over at Play. Off, Play and a new Runs with choice leave every save folder as
    // it is; the Saves page's transfer, import and export still work.
    bool saveSync() const;
    void setSaveSync(bool on);

    QList<WarmupRun> recentWarmups() const; // newest first
    void addRecentWarmup(const WarmupRun& run);
    void clearRecentWarmups();

    // The pass running now (WarmupCheckpoint); invalid when none is, so a pass that ended cleanly is
    // never offered as one to continue.
    std::optional<WarmupCheckpoint> warmupInFlight() const;
    void setWarmupInFlight(const std::optional<WarmupCheckpoint>& pass);

    qint64 playSeconds(const QString& titleId) const;
    QDateTime lastPlayed(const QString& titleId) const;
    void addPlayTime(const QString& titleId, qint64 seconds, const QDateTime& endedAt);
    // The title's last run as the Game details page shows it: an open map (result, exitCode, at,
    // seconds, fpsAverage, stalls, worstMs, heldPeakBytes, freeMinMb), empty when it never ran.
    QVariantMap lastRun(const QString& titleId) const;
    void setLastRun(const QString& titleId, const QVariantMap& run);

    // Updates of the launcher and of the bundled XSEmu Core, from the GitHub releases of XSEmu Reloaded's
    // repository (UpdateService), and the runners' lists. XSEmu Reloaded: off by default, and off means no
    // request at all; the automatic launcher check also waits while offline(). An install from before
    // keeps its old default (migrations/updatesOffByDefault).
    bool checkForUpdates() const;
    void setCheckForUpdates(bool on);
    // Offer pre-release versions (0.1.0-pre.2) as well as releases. On by default for a pre-release
    // build, which is what a test build is: the channel follows the build until the user chooses.
    bool prereleaseUpdates() const;
    void setPrereleaseUpdates(bool on);
    QDateTime lastUpdateCheck() const;
    void setLastUpdateCheck(const QDateTime& at);
    // The version the startup notice already named, so an available update is said once, not every start.
    QString announcedUpdate() const;
    void setAnnouncedUpdate(const QString& version);

    // The library's sort: "recent" (default), "name" or "size".
    QString librarySort() const;
    void setLibrarySort(const QString& sort);
    // XSEmu Reloaded: the library's view, "list" (the list with the game's card, the default) or "grid".
    QString libraryView() const;
    void setLibraryView(const QString& view);
    // The runners whose cards are open on the Runners page; every other card shows as its one-line row.
    // An empty list is kept too: the player shut them all. XSEmu Reloaded: with no list stored yet the
    // page opens the installed runners and the recommended one (hasExpandedRunners() says which).
    QStringList expandedRunners() const;
    void setExpandedRunners(const QStringList& ids);
    void setRunnerExpanded(const QString& id, bool expanded);
    bool hasExpandedRunners() const;
    void forgetExpandedRunners();

signals:
    void changed(const QString& key);

private:
    void write(const char* key, const QVariant& value);
    QVariant read(const char* key, const QVariant& fallback = {}) const;
    QVariantMap readMap(const char* key) const;

    std::unique_ptr<QSettings> m_settings;
};
