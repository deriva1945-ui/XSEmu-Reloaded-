#include "Sections.h"
#include "core/Language.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "core/DiscordPresence.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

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
    sec.finish();
    return sec.page;
}
