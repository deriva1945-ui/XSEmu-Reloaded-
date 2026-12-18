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
#include <QFileDialog>
#include <QLineEdit>

// XSEmu Reloaded: what the launcher does while a game runs. Keep awake: AppSettings::keepAwake, read by
// EmulatorController at each start (SetThreadExecutionState). Discord: AppSettings::discordPresence, read
// the same way (DiscordPresence), with the built-in application; an ID of the player's own and a cover
// picture sit folded under Advanced.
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
    discord->setObjectName(QStringLiteral("discordPresence"));
    discord->setChecked(s.settings.discordPresence());
    QObject::connect(discord, &Toggle::toggled, &s.settings, &AppSettings::setDiscordPresence);
    const QString shown = XT("Off by default. Friends on Discord see the game's name, its cover and how long you have played, through the Discord app on this PC: nothing is sent anywhere else.");
    const QString missing = XT("Not set up in this build yet: it needs a Discord application ID, under Advanced.");
    SettingsKit::Row* discordRow = sec.row(XT("Show what you play on Discord"), shown, discord);
    const auto syncHelp = [&s, discordRow, shown, missing] {
        discordRow->setHelp(DiscordPresence::clientIdFor(s.settings.discordClientId()).isEmpty() ? missing : shown);
    };
    syncHelp();

    // Advanced, folded: an application of the player's own and its cover picture
    auto* more = new Button(XT("Advanced"), Button::Variant::Link, Button::Size::Small, QStringLiteral("chevron-down"));
    more->setObjectName(QStringLiteral("discordAdvanced"));
    sec.add(more);
    QList<QWidget*> advanced;
    auto* id = new QLineEdit(s.settings.discordClientId());
    id->setProperty("framed", true);
    id->setPlaceholderText(XT("Application ID"));
    id->setFixedWidth(200);
    id->setAccessibleName(XT("Discord application ID"));
    SettingsKit::Row* idRow = sec.row(XT("Discord application ID"),
                                      XT("Optional: the ID of a Discord application of your own (Discord Developer Portal, New Application). Its name is what friends see as \"Playing\". Empty: the built-in one."));
    idRow->addControl(id);
    advanced << idRow;
    auto* problem = new Label({}, Label::Style::Caption, Theme::Role::Danger);
    problem->setWordWrap(true);
    problem->hide();
    sec.add(problem);
    QObject::connect(id, &QLineEdit::editingFinished, id, [&s, id, problem, syncHelp] {
        const QString text = id->text().trimmed();
        const bool ok = text.isEmpty() || DiscordPresence::validClientId(text);
        problem->setText(ok ? QString() : XT("An application ID is a number of 17 to 20 digits."));
        problem->setVisible(!ok);
        if (ok)
            s.settings.setDiscordClientId(text);
        syncHelp();
    });
    // the cover's picture when it has no public address: an art asset of the player's own application
    auto* cover = new QLineEdit(s.settings.discordCoverAsset());
    cover->setProperty("framed", true);
    cover->setFixedWidth(140);
    cover->setMaxLength(64);
    cover->setAccessibleName(XT("Cover picture"));
    SettingsKit::Row* coverRow = sec.row(XT("Cover picture"),
                                         XT("The name of an art asset of your own application (Rich Presence → Art Assets), shown when the game's cover has no public address. The cover from SteamGridDB needs nothing here."));
    coverRow->addControl(cover);
    advanced << coverRow;
    QObject::connect(cover, &QLineEdit::editingFinished, cover, [&s, cover] {
        const QString name = cover->text().trimmed();
        const QString key = DiscordPresence::imageKey(name);
        if (!name.isEmpty() && key.isEmpty())
            return; // not a name Discord could have
        s.settings.setDiscordCoverAsset(key);
        cover->setText(key);
    });
    // what Discord shows next to the player's name: the game's title, or only the application's name
    auto* statusText = new SegmentedControl({XT("Game title"), XT("Application name")});
    statusText->setObjectName(QStringLiteral("discordStatusText"));
    statusText->setAccessibleName(XT("Text next to your name"));
    statusText->setCurrentIndex(DiscordPresence::shapeFor(s.settings.discordStatusText()) == DiscordPresence::Shape::AppName ? 1 : 0);
    QObject::connect(statusText, &SegmentedControl::currentChanged, &s.settings, [&s](int index) {
        s.settings.setDiscordStatusText(index == 1 ? QStringLiteral("app") : QStringLiteral("title"));
    });
    SettingsKit::Row* textRow = sec.row(XT("Text next to your name"),
                                        XT("Game title: friends read \"Playing\" and the game's title next to your name, also in public servers. Application name: only the application's name; the title stays on your profile. The small icon is the application's, and Discord decides it. Takes effect at the next game."),
                                        statusText);
    advanced << textRow;
    for (QWidget* w : advanced)
        w->hide();
    QObject::connect(more, &Button::clicked, more, [more, advanced] {
        const bool open = !advanced.first()->isVisible();
        for (QWidget* w : advanced)
            w->setVisible(open);
        more->setIconName(open ? QStringLiteral("chevron-up") : QStringLiteral("chevron-down"));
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
