#include "SettingsIndex.h"

#include <QRegularExpression>

#include <algorithm>

namespace SettingsIndex {

QStringList sectionIds()
{
    return {QStringLiteral("console"), QStringLiteral("network"), QStringLiteral("shaders"), QStringLiteral("runProfile"),
            QStringLiteral("overlay"), QStringLiteral("gameFolders"), QStringLiteral("input"), QStringLiteral("graphics"),
            QStringLiteral("logs"), QStringLiteral("updates"), QStringLiteral("about"), QStringLiteral("saves"),
            QStringLiteral("language"), QStringLiteral("session"), QStringLiteral("accessibility"), QStringLiteral("linux")};
}

QList<Group> groups()
{
    return {
        {QStringLiteral("play"), {QStringLiteral("console"), QStringLiteral("graphics"), QStringLiteral("input"), QStringLiteral("overlay"), QStringLiteral("session")}},
        {QStringLiteral("library"), {QStringLiteral("saves"), QStringLiteral("gameFolders")}},
        {QStringLiteral("emulation"), {QStringLiteral("shaders"), QStringLiteral("runProfile"), QStringLiteral("linux")}},
        {QStringLiteral("connection"), {QStringLiteral("network"), QStringLiteral("updates")}},
        {QStringLiteral("appearance"), {QStringLiteral("language"), QStringLiteral("accessibility")}},
        {QStringLiteral("launcher"), {QStringLiteral("logs"), QStringLiteral("about")}},
    };
}

const QList<Entry>& entries()
{
    static const QList<Entry> all = [] {
        const auto e = [](const char* section, const char* title, const char* key = "", bool advanced = false, bool own = false) {
            return Entry{QLatin1String(section), QLatin1String(title), QLatin1String(key), advanced, own, false};
        };
        const auto nb = [](const char* section, const char* title) {
            return Entry{QLatin1String(section), QLatin1String(title), QString(), false, false, true};
        };
        return QList<Entry>{
            e("console", "Device type", "console/defaultDeviceType"),
            e("console", "Fit Series X to this PC", "console/seriesXBalance"),

            e("network", "Offline mode", "network/offline"),
            e("network", "Store behaviour", "network/storeOfflineError"),
            e("network", "Store context"),
            e("network", "Store queries"),

            e("shaders", "Offer a warm-up at Play", "warmup/xsemu"),
            nb("shaders", "Warm up when the translator changes"),
            e("shaders", "RAM floor"),
            e("shaders", "Cache", "shaders/cacheDir", true),
            e("shaders", "Cache size"),

            e("runProfile", "Run profile", "emulator/runProfile", true),
            e("runProfile", "Launcher defaults", "", true),

            e("overlay", "Stall and performance overlay", "overlay/default"),
            nb("overlay", "Position"),
            nb("overlay", "Size"),
            nb("overlay", "Frame time graph"),
            nb("overlay", "Shader stalls"),
            nb("overlay", "Pipelines"),
            nb("overlay", "VRAM and free RAM"),

            e("gameFolders", "Folders", "library/folders"),
            nb("gameFolders", "Rescan when XSEmu Reloaded starts"),
            nb("gameFolders", "Watch folders for changes"),
            e("gameFolders", "Runners", "runners/folder", true),
            e("gameFolders", "Download game art", "covers/lookups"),
            e("gameFolders", "Downloaded art"),
            e("gameFolders", "Personal SteamGridDB key", "covers/steamGridDbKey", true),

            e("input", "Pause and open the menu"),
            e("input", "Performance overlay"),
            e("input", "Fullscreen"),
            e("input", "Leave fullscreen"),
            e("input", "Controller"),
            e("input", "Keyboard and mouse as gamepad", "xcl/keyboard_mouse"),
            e("input", "Mouse sensitivity", "xcl/mouse_sensitivity"),
            nb("input", "Pause when XSEmu Core loses focus"),

            e("graphics", "Theme", "ui/theme"),
            nb("graphics", "Start games in"),
            e("graphics", "Game bar in a window", "ingame/windowBarAutoHide"),
            nb("graphics", "Scaling"),
            e("graphics", "Display mode", "xcl/display_mode"),
            nb("graphics", "Low-latency present"),
            e("graphics", "Show the game image", "xcl/present"),
            e("graphics", "Graphics card", "", true),
            e("graphics", "D3D12 adapter", "xcl/d3d12_adapter", true),
            e("graphics", "Raytracing", "xcl/raytracing", true),

            e("logs", "Log detail", "xcl/log_level"),
            e("logs", "Write a crash report when a game crashes", "logs/crashDumps"),

            e("updates", "This build"),
            e("updates", "Launcher update"),
            e("updates", "Installed version"),
            e("updates", "Mod menu update"),
            e("updates", "Earlier version"),
            e("updates", "Check for updates automatically", "update/automatic"),
            e("updates", "Include pre-release versions", "update/prereleases"),
            e("updates", "Last checked", "update/lastChecked"),

            e("about", "Emulator"),
            e("about", "Launcher"),
            e("about", "Share settings"),
            e("about", "Import settings"),

            e("saves", "Bring saves over at Play", "saves/autoSync"),
            e("saves", "Copies kept per game", "saves/historyKeep"),
            e("saves", "Cloud folder", "saves/cloudFolder"),

            e("language", "Language", "ui/language"),
            e("language", "Restart the launcher"),
            e("language", "F10 menu"),

            e("session", "Keep the screen on", "play/keepAwake"),
            e("session", "Show what you play on Discord", "play/discordPresence"),
            e("session", "Discord application ID", "play/discordClientId", true, true),
            e("session", "Cover picture", "play/discordCoverAsset", true, true),
            e("session", "Text next to your name", "play/discordStatusText", true, true),
            e("session", "Game menu on the gamepad", "play/gamepadMenu"),
            e("session", "Pause the game", "play/gamePause"),
            e("session", "Longest pause (Advanced)", "play/gamePauseLimitMinutes", true, true),
            e("session", "Learn each game's memory budget", "play/adaptiveMemory", true),
            e("session", "When a game starts", "play/scriptStart", true),
            e("session", "When a game ends", "play/scriptEnd", true),

            e("accessibility", "Text size", "app/textScale"),
            e("accessibility", "Fewer animations", "app/reduceMotion"),
            e("accessibility", "High contrast", "app/highContrast"),
            e("accessibility", "Start in TV mode", "app/tvModeAtStart"),

            e("linux", "Runs Windows runners with", "linux/tool"),
            e("linux", "Proton build", "linux/proton"),
            e("linux", "umu-run", "linux/umuRun", true),
            e("linux", "Wine", "linux/wine", true),
            e("linux", "Runs with"),
            e("linux", "Wine prefixes"),
        };
    }();
    return all;
}

QList<Entry> entriesOf(const QString& section)
{
    QList<Entry> out;
    for (const Entry& entry : entries()) {
        if (entry.section == section)
            out << entry;
    }
    return out;
}

const Entry* find(const QString& section, const QString& title)
{
    for (const Entry& entry : entries()) {
        if (entry.section == section && entry.title == title)
            return &entry;
    }
    return nullptr;
}

bool matches(const Entry& entry, const QString& query, const QString& translatedTitle, const QString& sectionTitles)
{
    const QString haystack = entry.title + QLatin1Char(' ') + translatedTitle + QLatin1Char(' ') + sectionTitles;
    const QStringList words = query.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    return !words.isEmpty() && std::all_of(words.begin(), words.end(), [&](const QString& word) { return haystack.contains(word, Qt::CaseInsensitive); });
}

}
