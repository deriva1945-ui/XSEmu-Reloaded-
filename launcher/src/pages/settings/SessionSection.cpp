#include "Sections.h"
#include "core/Language.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "core/DiscordPresence.h"
#include "widgets/Button.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>

// XSEmu Reloaded: what the launcher does while a game runs. Keep awake: AppSettings::keepAwake, read by
// EmulatorController at each start (SetThreadExecutionState). Discord: AppSettings::discordPresence and
// discordClientId, read the same way (DiscordPresence).
QWidget* SettingsSections::session(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(XT("While playing"), XT("What XSEmu Reloaded does while a game runs."));
    sec.caps(XT("Screen"));
    auto* awake = new Toggle;
    awake->setChecked(s.settings.keepAwake());
    QObject::connect(awake, &Toggle::toggled, &s.settings, &AppSettings::setKeepAwake);
    sec.row(XT("Keep the screen on"),
            XT("On by default. While a game runs, the screen does not turn off and the PC does not sleep: Windows does not count a gamepad as use. Back to normal when the game ends."),
            awake);

    sec.caps(XT("Discord"));
    auto* discord = new Toggle;
    discord->setChecked(s.settings.discordPresence());
    QObject::connect(discord, &Toggle::toggled, &s.settings, &AppSettings::setDiscordPresence);
    sec.row(XT("Show what you play on Discord"),
            XT("Off by default. Discord on this PC shows the game's name and how long you have played, through the Discord app itself: nothing is sent anywhere else, and nothing happens when Discord is closed."),
            discord);
    auto* id = new QLineEdit(s.settings.discordClientId());
    id->setProperty("framed", true);
    id->setPlaceholderText(XT("Application ID"));
    id->setFixedWidth(200);
    SettingsKit::Row* idRow = sec.row(XT("Discord application ID"),
                                      XT("The ID of a Discord application of your own (Discord Developer Portal, New Application): its name is what friends see as \"Playing\"."));
    idRow->addControl(id);
    auto* problem = new Label({}, Label::Style::Caption, Theme::Role::Danger);
    problem->setWordWrap(true);
    problem->hide();
    sec.add(problem);
    QObject::connect(id, &QLineEdit::editingFinished, id, [&s, id, problem] {
        const QString text = id->text().trimmed();
        const bool ok = text.isEmpty() || DiscordPresence::validClientId(text);
        problem->setText(ok ? QString() : XT("An application ID is a number of 17 to 20 digits."));
        problem->setVisible(!ok);
        if (ok)
            s.settings.setDiscordClientId(text);
    });
    // the pictures: art assets of the player's application (Rich Presence → Art Assets)
    const auto assetRow = [&sec](const QString& title, const QString& what, const QString& value, auto set) {
        auto* edit = new QLineEdit(value);
        edit->setProperty("framed", true);
        edit->setFixedWidth(140);
        edit->setMaxLength(64);
        edit->setAccessibleName(title);
        SettingsKit::Row* row = sec.row(title, what);
        row->addControl(edit);
        QObject::connect(edit, &QLineEdit::editingFinished, edit, [edit, set] {
            const QString name = edit->text().trimmed();
            const QString key = DiscordPresence::imageKey(name);
            if (!name.isEmpty() && key.isEmpty())
                return; // not a name Discord could have
            set(key);
            edit->setText(key);
        });
    };
    assetRow(XT("Cover picture"),
             XT("The name of the art asset shown when the game's cover has no public address (a cover you chose yourself, or none found). The cover from SteamGridDB is shown by its own address and needs nothing here."),
             s.settings.discordCoverAsset(), [&s](const QString& v) { s.settings.setDiscordCoverAsset(v); });
    assetRow(XT("Logo picture"), XT("The name of the art asset shown small, with \"XSEmu Reloaded\" beside it."),
             s.settings.discordLogoAsset(), [&s](const QString& v) { s.settings.setDiscordLogoAsset(v); });
    auto* help = new Label(XT("To show the pictures: in the Discord Developer Portal, open your application, then Rich Presence → Art Assets. "
                              "Upload the launcher's logo (Save logo… below, a 512 × 512 PNG) with the name logo, and any square cover image with the name cover. "
                              "Discord can take a few minutes to show new assets. Without them the presence still works, without those pictures."),
                           Label::Style::Caption, Theme::Role::Text3);
    help->setWordWrap(true);
    sec.add(help);
    auto* saveLogo = new Button(XT("Save logo…"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("download"));
    saveLogo->setObjectName(QStringLiteral("saveDiscordLogo"));
    SettingsKit::Row* logoRow = sec.row(XT("Logo for Discord"), XT("The launcher's mark as a 512 × 512 PNG, to upload as the logo asset."));
    logoRow->addControl(saveLogo);
    QObject::connect(saveLogo, &Button::clicked, saveLogo, [saveLogo] {
        const QString path = QFileDialog::getSaveFileName(saveLogo->window(), XT("Save logo"),
                                                          QDir::home().filePath(QStringLiteral("logo.png")), QStringLiteral("PNG (*.png)"));
        if (path.isEmpty())
            return;
        QFile::remove(path);
        QFile::copy(QStringLiteral(":/branding/discord-logo.png"), path);
        QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::WriteOwner);
    });

    // XSEmu Reloaded, block 3: the gamepad's menu during a game, and the memory budget that learns
    sec.caps(XT("Gamepad"));
    auto* padMenu = new Toggle;
    padMenu->setObjectName(QStringLiteral("gamepadMenu"));
    padMenu->setChecked(s.settings.gamepadMenu());
    QObject::connect(padMenu, &Toggle::toggled, &s.settings, &AppSettings::setGamepadMenu);
    sec.row(XT("Game menu on the gamepad"),
            XT("On by default. Hold View and Menu (Back and Start) together for a second during a game: a menu over the game offers to go back to it, close it, or force it closed when it no longer answers. The pads are read ten times a second while a game runs, nothing more."),
            padMenu);
    // Pause by freezing the game (GamePause): off by default; the longest pause sits under Advanced
    auto* pause = new Toggle;
    pause->setObjectName(QStringLiteral("gamePause"));
    pause->setChecked(s.settings.gamePause());
    QObject::connect(pause, &Toggle::toggled, &s.settings, &AppSettings::setGamePause);
    sec.row(XT("Pause the game"),
            XT("Off by default. Adds Pause to the game menu and to the game bar: the game's processes are frozen until you resume, "
               "with the same buttons or Resume. The time paused does not count as played, nor in the session's frame rate. "
               "A pause can cut the sound or drop online play."),
            pause);
    static const QList<int> limits{0, 15, 30, 60, 120};
    auto* limit = new SegmentedControl({XT("None"), XT("15 min"), XT("30 min"), XT("1 h"), XT("2 h")});
    limit->setObjectName(QStringLiteral("gamePauseLimit"));
    limit->setCurrentIndex(qMax(0, int(limits.indexOf(s.settings.gamePauseLimitMinutes()))));
    QObject::connect(limit, &SegmentedControl::currentChanged, &s.settings, [&s](int index) {
        s.settings.setGamePauseLimitMinutes(limits.value(index));
    });
    SettingsKit::Row* limitRow = sec.row(XT("Longest pause (Advanced)"),
                                         XT("None by default. After this long the game resumes by itself."), limit);
    limitRow->setVisible(pause->isChecked());
    QObject::connect(pause, &Toggle::toggled, limitRow, &QWidget::setVisible);

    sec.caps(XT("Memory"));
    auto* adaptive = new Toggle;
    adaptive->setObjectName(QStringLiteral("adaptiveMemory"));
    adaptive->setChecked(s.settings.adaptiveMemory());
    QObject::connect(adaptive, &Toggle::toggled, &s.settings, &AppSettings::setAdaptiveMemory);
    sec.row(XT("Learn each game's memory budget"),
            XT("Off by default. After each session with LarpCity's larp, a game that stalled a lot or ran out of video memory gets a tighter memory budget, one step at a time; three good sessions in a row take a step back. Each step shows on Game details and can be taken back."),
            adaptive);

    // the player's own scripts (SessionScripts): a game's own, set from Game details, goes first
    sec.caps(XT("Scripts"));
    const auto scriptRow = [&s, &sec](const QString& title, const QString& what, auto get, auto set) {
        auto* file = new Label(get().isEmpty() ? XT("None") : QDir::toNativeSeparators(get()), Label::Style::Small, Theme::Role::Text2);
        file->setWordWrap(true);
        auto* pick = new Button(XT("Choose"), Button::Variant::Secondary, Button::Size::Small);
        auto* clear = new Button(XT("Clear"), Button::Variant::Ghost, Button::Size::Small);
        clear->setVisible(!get().isEmpty());
        SettingsKit::Row* row = sec.row(title, what);
        row->addControl(pick);
        row->addControl(clear);
        sec.add(file);
        QObject::connect(pick, &Button::clicked, pick, [&s, pick, file, clear, title, get, set] {
            const QString path = QFileDialog::getOpenFileName(pick->window(), title, get(),
                                                              XT("Scripts and programs (*.ps1 *.cmd *.bat *.exe *.sh);;All files (*)"));
            if (path.isEmpty())
                return;
            set(path);
            file->setText(QDir::toNativeSeparators(path));
            clear->show();
        });
        QObject::connect(clear, &Button::clicked, clear, [file, clear, set] {
            set(QString());
            file->setText(XT("None"));
            clear->hide();
        });
    };
    scriptRow(XT("When a game starts"),
              XT("Runs beside the game once it has started, without holding it up. It gets XSEMU_EVENT, XSEMU_TITLE_ID, XSEMU_GAME, XSEMU_GAME_NAME, XSEMU_RUNNER, XSEMU_PID and XSEMU_MODS; its output goes to the game's log, and it is stopped after two minutes."),
              [&s] { return s.settings.scriptStart(); }, [&s](const QString& p) { s.settings.setScriptStart(p); });
    scriptRow(XT("When a game ends"),
              XT("Runs after the game has closed, with the same variables and XSEMU_EXIT_CODE."),
              [&s] { return s.settings.scriptEnd(); }, [&s](const QString& p) { s.settings.setScriptEnd(p); });
    sec.finish();
    return sec.page;
}
