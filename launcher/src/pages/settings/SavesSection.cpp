#include "Sections.h"
#include "core/Language.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "widgets/InfoNote.h"
#include "widgets/Button.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

#include <QDir>
#include <QFileDialog>

// Automatic save sync between runners: AppSettings::saveSync, read by LaunchErrors::syncSaves before
// Play and when a game's Runs with choice changes (SaveSync, docs/launcher-saves.md).
QWidget* SettingsSections::saves(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        XT("Saves"), XT("How saves follow a game from one runner to another, and the copies kept of them."));
    sec.caps(XT("Between runners"));
    auto* sync = new Toggle;
    sync->setObjectName(QStringLiteral("saveSyncToggle"));
    sync->setChecked(s.settings.saveSync());
    QObject::connect(sync, &Toggle::toggled, &s.settings, &AppSettings::setSaveSync);
    sec.row(XT("Bring saves over at Play"),
            XT("Before a game plays, and when you change its Runs with, newer saves in any other runner's folder are converted into the "
                           "chosen runner's and put in place. If both sides changed since the last sync, you're asked which to keep."),
            sync);
    QObject::connect(&s.settings, &AppSettings::changed, sec.page, [&s, sync](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::SaveSync))
            sync->setChecked(s.settings.saveSync());
    });
    sec.add(new InfoNote(XT("Every slot a sync replaces is backed up first; restore it from the Saves page. Turned off, saves stay where "
                                        "each runner wrote them, and Transfer on the Saves page still copies them by hand.")),
            20);

    // XSEmu Reloaded: the save history (SaveSnapshots): how many copies it keeps, and a cloud folder
    sec.caps(XT("History"));
    const QList<int> counts{5, 10, 20, 50};
    auto* keep = new SegmentedControl({QStringLiteral("5"), QStringLiteral("10"), QStringLiteral("20"), QStringLiteral("50")});
    keep->setObjectName(QStringLiteral("saveHistoryKeep"));
    keep->setCurrentIndex(qMax(0, int(counts.indexOf(s.settings.saveHistoryKeep()))));
    QObject::connect(keep, &SegmentedControl::currentChanged, keep, [&s, counts](int i) {
        if (i >= 0 && i < counts.size())
            s.settings.setSaveHistoryKeep(counts.at(i));
    });
    sec.row(XT("Copies kept per game"),
            XT("A copy of a game's saves is made before each session. The newest are kept, and any copy you tag as kept on the Saves page besides."),
            keep);
    auto* folder = new Label(s.settings.saveCloudFolder().isEmpty() ? XT("None") : QDir::toNativeSeparators(s.settings.saveCloudFolder()),
                             Label::Style::Small, Theme::Role::Text2);
    folder->setWordWrap(true);
    auto* pick = new Button(XT("Choose"), Button::Variant::Secondary, Button::Size::Small);
    auto* clear = new Button(XT("Clear"), Button::Variant::Ghost, Button::Size::Small);
    clear->setVisible(!s.settings.saveCloudFolder().isEmpty());
    SettingsKit::Row* cloudRow = sec.row(XT("Cloud folder"),
                                         XT("Each copy also goes to this folder, such as one OneDrive or Dropbox keeps in sync: their app does the upload. "
                                            "On another PC, the Saves page gets the copies back from it."));
    cloudRow->addControl(pick);
    cloudRow->addControl(clear);
    sec.add(folder);
    QObject::connect(pick, &Button::clicked, pick, [&s, pick, folder, clear] {
        const QString dir = QFileDialog::getExistingDirectory(pick->window(), XT("Cloud folder"), s.settings.saveCloudFolder());
        if (dir.isEmpty())
            return;
        s.settings.setSaveCloudFolder(dir);
        folder->setText(QDir::toNativeSeparators(dir));
        clear->show();
    });
    QObject::connect(clear, &Button::clicked, clear, [&s, folder, clear] {
        s.settings.setSaveCloudFolder({});
        folder->setText(XT("None"));
        clear->hide();
    });
    sec.finish();
    return sec.page;
}
