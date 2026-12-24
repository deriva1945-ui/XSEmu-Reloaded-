#include "SettingsIndex.h"

#include "Language.h"

#include <QHash>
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
    // a row knows its title in the language in use
    for (const Entry& entry : entries()) {
        if (entry.section == section && XTs(entry.title) == title)
            return &entry;
    }
    return nullptr;
}

bool matches(const Entry& entry, const QString& query, const QString& translatedTitle, const QString& sectionTitles)
{
    const QString haystack = entry.title + QLatin1Char(' ') + translatedTitle + QLatin1Char(' ') + sectionTitles + QLatin1Char(' ') + searchWords(entry.title);
    const QStringList words = query.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    return !words.isEmpty() && std::all_of(words.begin(), words.end(), [&](const QString& word) { return haystack.contains(word, Qt::CaseInsensitive); });
}

QVariant defaultOf(const QString& key)
{
    // the fallbacks AppSettings reads with, and what the pages show for an xcl.toml key nobody chose
    static const QHash<QString, QVariant> all{
        {QStringLiteral("console/seriesXBalance"), true},
        {QStringLiteral("network/offline"), true},
        {QStringLiteral("network/storeOfflineError"), true},
        {QStringLiteral("warmup/xsemu"), true},
        {QStringLiteral("overlay/default"), false},
        {QStringLiteral("covers/lookups"), true},
        {QStringLiteral("xcl/keyboard_mouse"), true},
        {QStringLiteral("xcl/mouse_sensitivity"), 1.0},
        {QStringLiteral("ui/theme"), QStringLiteral("system")},
        {QStringLiteral("ingame/windowBarAutoHide"), false},
        {QStringLiteral("xcl/display_mode"), QStringLiteral("auto")},
        {QStringLiteral("xcl/present"), QStringLiteral("auto")},
        {QStringLiteral("xcl/d3d12_adapter"), QStringLiteral("auto")},
        {QStringLiteral("xcl/raytracing"), QStringLiteral("auto")},
        {QStringLiteral("xcl/log_level"), QStringLiteral("info")},
        {QStringLiteral("logs/crashDumps"), true},
        {QStringLiteral("update/automatic"), false},
        {QStringLiteral("update/prereleases"), QStringLiteral(XSEMU_VERSION).contains(QLatin1Char('-'))},
        {QStringLiteral("saves/autoSync"), true},
        {QStringLiteral("saves/historyKeep"), 10},
        {QStringLiteral("ui/language"), QString()},
        {QStringLiteral("play/keepAwake"), true},
        {QStringLiteral("play/discordPresence"), false},
        {QStringLiteral("play/discordStatusText"), QStringLiteral("title")},
        {QStringLiteral("play/gamepadMenu"), true},
        {QStringLiteral("play/gamePause"), false},
        {QStringLiteral("play/gamePauseLimitMinutes"), 0},
        {QStringLiteral("play/adaptiveMemory"), false},
        {QStringLiteral("app/textScale"), 100},
        {QStringLiteral("app/reduceMotion"), false},
        {QStringLiteral("app/highContrast"), false},
        {QStringLiteral("app/tvModeAtStart"), false},
        {QStringLiteral("linux/tool"), QStringLiteral("auto")},
    };
    return all.value(key);
}

bool isChanged(const QString& key, const QVariant& stored)
{
    const QVariant def = defaultOf(key);
    if (!def.isValid() || !stored.isValid())
        return false;
    if (def.typeId() == QMetaType::Bool)
        return stored.toBool() != def.toBool();
    if (def.typeId() == QMetaType::Double || def.typeId() == QMetaType::Int)
        return stored.toDouble() != def.toDouble();
    return stored.toString() != def.toString();
}

QString searchWords(const QString& title)
{
    static const QHash<QString, QString> all{
        {QStringLiteral("Device type"), QStringLiteral("xbox consola konsole model modelo modèle series s series x 机型 機種")},
        {QStringLiteral("Fit Series X to this PC"), QStringLiteral("vram ram memory memoria mémoire speicher 1440p resolution resolución 内存 メモリ память")},
        {QStringLiteral("Offline mode"), QStringLiteral("internet online connection conexión connexion verbindung conexão connessione интернет 联网 接続")},
        {QStringLiteral("Offer a warm-up at Play"), QStringLiteral("stutter tirones saccades ruckler engasgos scatti compile compilar shader pso 卡顿 カクつき тормозит")},
        {QStringLiteral("Cache"), QStringLiteral("folder disk space carpeta disco espacio dossier ordner pasta cartella 缓存 キャッシュ кэш")},
        {QStringLiteral("Cache size"), QStringLiteral("disk space disco espacio espace speicherplatz clear vaciar borrar 缓存 キャッシュ кэш")},
        {QStringLiteral("Stall and performance overlay"), QStringLiteral("fps hud osd frame rate contador rendimiento bilder leistung 帧率 フレームレート кадры")},
        {QStringLiteral("Folders"), QStringLiteral("library games path ruta biblioteca juegos jeux spiele jogos giochi 目录 フォルダ папка")},
        {QStringLiteral("Download game art"), QStringLiteral("cover banner logo image steamgriddb carátula portada imagen jaquette titelbild capa copertina 封面 カバー обложка")},
        {QStringLiteral("Keyboard and mouse as gamepad"), QStringLiteral("wasd teclado ratón clavier souris tastatur maus mouse tastiera 键盘 キーボード клавиатура")},
        {QStringLiteral("Mouse sensitivity"), QStringLiteral("speed aim camera velocidad cámara apuntar vitesse geschwindigkeit velocità 灵敏度 感度 скорость")},
        {QStringLiteral("Controller"), QStringLiteral("gamepad pad xinput xbox mando manette joystick 手柄 コントローラー геймпад")},
        {QStringLiteral("Theme"), QStringLiteral("dark light oscuro claro sombre clair dunkel hell escuro scuro 深色 ダーク тёмная")},
        {QStringLiteral("Display mode"), QStringLiteral("resolution hz refresh 1080p 1440p 4k 120 resolución pantalla écran bildschirm tela schermo 分辨率 解像度 разрешение")},
        {QStringLiteral("D3D12 adapter"), QStringLiteral("gpu graphics card gráfica tarjeta carte grafikkarte placa scheda nvidia amd intel 显卡 グラフィック видеокарта")},
        {QStringLiteral("Graphics card"), QStringLiteral("gpu vram nvidia amd intel gráfica tarjeta 显卡 видеокарта")},
        {QStringLiteral("Raytracing"), QStringLiteral("rt dxr ray tracing trazado rayos lancer rayons strahlen 光线追踪 レイトレーシング трассировка")},
        {QStringLiteral("Log detail"), QStringLiteral("debug verbose registro depuración journal protokoll 日志 ログ журнал")},
        {QStringLiteral("Write a crash report when a game crashes"), QStringLiteral("dump crash error fallo cierre plantage absturz falha 崩溃 クラッシュ сбой")},
        {QStringLiteral("Check for updates automatically"), QStringLiteral("version upgrade actualizar versión mise à jour aktualisieren atualizar aggiornare 更新 アップデート обновление")},
        {QStringLiteral("Bring saves over at Play"), QStringLiteral("sync transfer runner sincronizar partidas synchroniser übertragen salvataggi 同步 同期 синхронизация")},
        {QStringLiteral("Copies kept per game"), QStringLiteral("backup history copia respaldo historial sauvegarde sicherung cópia 备份 バックアップ копия")},
        {QStringLiteral("Cloud folder"), QStringLiteral("onedrive dropbox google drive backup nube nuage wolke nuvem 云 クラウド облако")},
        {QStringLiteral("Language"), QStringLiteral("english español français deutsch italiano português polski русский 日本語 한국어 中文 idioma langue sprache lingua język язык")},
        {QStringLiteral("Keep the screen on"), QStringLiteral("sleep screensaver suspender suspensión reposo veille ruhezustand 休眠 スリープ сон")},
        {QStringLiteral("Show what you play on Discord"), QStringLiteral("rich presence status estado amigos friends statut 状态 ステータス статус")},
        {QStringLiteral("Pause the game"), QStringLiteral("freeze congelar parar pausa anhalten 暂停 一時停止 пауза")},
        {QStringLiteral("Learn each game's memory budget"), QStringLiteral("vram ram adaptive memoria mémoire speicher 显存 メモリ память")},
        {QStringLiteral("When a game starts"), QStringLiteral("script ps1 bat command comando")},
        {QStringLiteral("When a game ends"), QStringLiteral("script ps1 bat command comando")},
        {QStringLiteral("Text size"), QStringLiteral("font bigger letra grande fuente zoom scale police schrift fonte carattere 字体 文字 шрифт")},
        {QStringLiteral("Fewer animations"), QStringLiteral("motion movement movimiento animaciones mouvement bewegung 动画 アニメーション анимация")},
        {QStringLiteral("High contrast"), QStringLiteral("vision legibility visión legible contraste kontrast 对比度 コントラスト контраст")},
        {QStringLiteral("Start in TV mode"), QStringLiteral("big picture couch sofa salón sofá televisor fernseher 电视 テレビ телевизор")},
    };
    return all.value(title);
}

}
