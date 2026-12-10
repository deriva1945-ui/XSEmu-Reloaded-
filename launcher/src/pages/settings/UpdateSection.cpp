#include "Sections.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "core/Paths.h"
#include "core/UpdateService.h"
#include "core/ModMenuUpdate.h"
#include "core/Language.h"
#include "widgets/Button.h"
#include "widgets/Dialog.h"
#include "widgets/ReleaseNotes.h"
#include "widgets/InfoNote.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

#include <QHBoxLayout>
#include <QPointer>

// Updates: XSEmu Reloaded, from the releases of its own repository (UpdateService::repository()).
// The switch is honoured by the startup check; Check now asks anyway. XSEmu Reloaded (2026-12-08):
// nothing installs from the button alone: a dialog shows the release's notes and asks first.
QWidget* SettingsSections::updates(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        XT("Updates"),
        XT("The launcher updates itself from this project's GitHub releases."));

    sec.caps(XT("XSEmu Reloaded"));
    auto* launcher = SettingsKit::status({});
    auto* check = new Button(XT("Check now"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("refresh"));
    check->setObjectName(QStringLiteral("checkForUpdates"));
    SettingsKit::Row* launcherRow = sec.row(XT("This build"), {}, launcher);
    launcherRow->addControl(check);
    auto* updateLauncher = new Button(XT("Update launcher"), Button::Variant::Primary, Button::Size::Small, QStringLiteral("download"));
    updateLauncher->setObjectName(QStringLiteral("updateLauncher"));
    sec.row(XT("Launcher update"), XT("Replaces the launcher's own files, then starts it again. A game or a warm-up must be stopped first."), updateLauncher);

    auto* note = new InfoNote({}, Theme::Tone::Neutral);
    sec.add(note, 16);

    // XSEmu Reloaded (2026-12-10): the mod menu updates apart from the launcher, from its own repository,
    // only when asked (no automatic check). It lands in the launcher's data, so a launcher update keeps it.
    sec.caps(XT("AlicuecanoV6 mod menu"));
    auto* menuVersion = SettingsKit::status({});
    auto* menuCheck = new Button(XT("Check for an update"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("refresh"));
    menuCheck->setObjectName(QStringLiteral("checkModMenuUpdate"));
    SettingsKit::Row* menuRow = sec.row(XT("Installed version"), {}, menuVersion);
    menuRow->addControl(menuCheck);
    auto* menuInstall = new Button(XT("Install"), Button::Variant::Primary, Button::Size::Small, QStringLiteral("download"));
    menuInstall->setObjectName(QStringLiteral("installModMenuUpdate"));
    sec.row(XT("Mod menu update"),
            XT("Downloads the package from the mod menu's GitHub releases, checks its SHA-256 and every file, and keeps the earlier one. Used from the next Play; the game must be closed."),
            menuInstall);
    auto* menuBack = new Button(XT("Go back to the earlier version"), Button::Variant::Ghost, Button::Size::Small, QStringLiteral("refresh"));
    menuBack->setObjectName(QStringLiteral("restoreModMenu"));
    SettingsKit::Row* backRow = sec.row(XT("Earlier version"), {}, menuBack);
    auto* menuNote = new InfoNote({}, Theme::Tone::Neutral);
    sec.add(menuNote, 16);
    const auto syncMenu = [&s, menuVersion, menuCheck, menuInstall, menuBack, menuNote, backRow] {
        s.modMenuUpdates.refresh();
        const ModMenuUpdater::Status st = s.modMenuUpdates.status();
        menuVersion->setText(st.installed.isEmpty() ? XT("Not included") : st.installed);
        menuCheck->setEnabled(!st.busy());
        menuInstall->setEnabled(!st.busy() && st.offer.valid() && s.modMenuUpdates.canChange());
        menuBack->setEnabled(!st.busy() && !st.previous.isEmpty() && s.modMenuUpdates.canChange());
        backRow->setVisible(!st.previous.isEmpty());
        menuBack->setText(st.previous.isEmpty() ? XT("Go back to the earlier version") : XT("Go back to %1").arg(st.previous));
        QString message = st.message;
        if (message.isEmpty())
            message = ModMenuUpdate::repository().isEmpty()
                          ? XT("This build has no repository for the mod menu's releases yet.")
                          : XT("Nothing is asked of GitHub until you press Check for an update.");
        if (st.busy() && st.total > 0 && st.done >= 0)
            message += QStringLiteral(" %1%").arg(qRound(100.0 * double(st.done) / double(st.total)));
        menuNote->setText(message);
        menuNote->setTone(st.state == ModMenuUpdater::State::Failed
                              ? Theme::Tone::Danger
                              : (st.state == ModMenuUpdater::State::Available ? Theme::Tone::Accent : Theme::Tone::Neutral));
    };
    syncMenu();
    QObject::connect(&s.modMenuUpdates, &ModMenuUpdater::changed, sec.page, syncMenu);
    QObject::connect(&s.gate, &ProcessGate::changed, sec.page, syncMenu);
    QObject::connect(menuCheck, &Button::clicked, menuCheck, [&s] { s.modMenuUpdates.check(); });
    QObject::connect(menuInstall, &Button::clicked, menuInstall, [&s] { s.modMenuUpdates.install(); });
    QObject::connect(menuBack, &Button::clicked, menuBack, [&s] { s.modMenuUpdates.restorePrevious(); });
    SettingsKit::onShow(sec.page, syncMenu);

    sec.caps(XT("Checking"));
    auto* automatic = new Toggle;
    automatic->setChecked(s.settings.checkForUpdates());
    QObject::connect(automatic, &Toggle::toggled, &s.settings, &AppSettings::setCheckForUpdates);
    sec.row(XT("Check for updates automatically"),
            XT("Off by default. Asks GitHub for the newest launcher release a few seconds after it starts (not while the network is set offline) and lets runner lists refresh. Nothing is installed without you."),
            automatic);
    auto* prereleases = new Toggle;
    prereleases->setChecked(s.settings.prereleaseUpdates());
    QObject::connect(prereleases, &Toggle::toggled, &s.settings, &AppSettings::setPrereleaseUpdates);
    sec.row(XT("Include pre-release versions"),
            XT("Test builds are published as pre-releases (0.1.0-pre.2). Off keeps this launcher on finished releases only."),
            prereleases);
    auto* checked = SettingsKit::status({});
    sec.row(XT("Last checked"), {}, checked);

    const auto sync = [&s, launcher, checked, check, updateLauncher, note, automatic, prereleases] {
        s.updates.refresh();
        const UpdateService::Status st = s.updates.status();
        const bool busy = st.busy();
        if (st.launcherUpdate)
            launcher->setText(XT("%1 · %2 available").arg(st.launcherVersion, st.release.launcher.version));
        else
            launcher->setText(st.launcherVersion);
        launcher->setRole(st.launcherUpdate ? Theme::Role::AccentText : Theme::Role::Text2);

        checked->setText(st.checkedAt.isValid() ? st.checkedAt.toLocalTime().toString(QStringLiteral("d MMM yyyy, HH:mm")) : XT("Never"));
        check->setEnabled(!busy);
        updateLauncher->setEnabled(s.updates.canInstall());

        QString message = st.message;
        if (st.error.isEmpty() && message.isEmpty())
            message = s.settings.checkForUpdates() ? XT("Updates are checked a few seconds after the launcher starts.")
                                                   : XT("Nothing is asked of GitHub until you press Check now.");
        if (st.busy() && st.total > 0 && st.done >= 0)
            message += QStringLiteral(" %1%").arg(qRound(100.0 * double(st.done) / double(st.total)));
        note->setText(message);
        note->setTone(st.error.isEmpty() ? (st.updateAvailable() ? Theme::Tone::Accent : Theme::Tone::Neutral) : Theme::Tone::Danger);
        automatic->setChecked(s.settings.checkForUpdates());
        prereleases->setChecked(s.settings.prereleaseUpdates());
    };
    sync();

    QObject::connect(&s.updates, &UpdateService::changed, sec.page, sync);
    QObject::connect(&s.gate, &ProcessGate::changed, sec.page, sync);
    QObject::connect(&s.settings, &AppSettings::changed, sec.page, [sync](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::CheckForUpdates) || key == QLatin1String(AppSettings::Key::PrereleaseUpdates))
            sync();
    });
    QObject::connect(check, &Button::clicked, check, [&s] { s.updates.check(true); });
    QObject::connect(updateLauncher, &Button::clicked, updateLauncher, [&s, updateLauncher] {
        const UpdateService::Status st = s.updates.status();
        if (!st.launcherUpdate)
            return;
        auto* d = new Dialog(updateLauncher->window(), 560);
        d->setObjectName(QStringLiteral("launcherUpdateDialog"));
        d->setIcon(QStringLiteral("download"), int(Theme::Tone::Accent));
        d->setTitle(XT("Update XSEmu Reloaded to %1?").arg(st.release.launcher.version));
        auto* lead = new Label(XT("You have %1. The update is checked against its SHA-256, replaces the launcher's files and starts it again; your settings, runners and saves stay.")
                                   .arg(st.launcherVersion),
                               Label::Style::Small, Theme::Role::Text2);
        lead->setWordWrap(true);
        d->body()->addWidget(lead);
        d->body()->addSpacing(12);
        d->body()->addWidget(ReleaseNotes::make(st.release.notes, st.release.url));
        auto* later = new Button(XT("Not now"), Button::Variant::Ghost);
        QObject::connect(later, &Button::clicked, d, &Dialog::dismiss);
        d->addButton(later);
        auto* go = new Button(XT("Install update"), Button::Variant::Primary, Button::Size::Large, QStringLiteral("download"));
        go->setObjectName(QStringLiteral("confirmLauncherUpdate"));
        QObject::connect(go, &Button::clicked, d, [&s, d] {
            d->dismiss();
            s.updates.install();
        });
        d->addButton(go);
        d->open();
    });
    SettingsKit::onShow(sec.page, sync);

    sec.finish();
    return sec.page;
}
