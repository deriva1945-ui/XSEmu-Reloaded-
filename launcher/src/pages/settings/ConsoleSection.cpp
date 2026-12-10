#include "Sections.h"
#include "core/Language.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "widgets/ChoiceCard.h"
#include "widgets/InfoNote.h"
#include "widgets/Toggle.h"

#include <QButtonGroup>
#include <QHBoxLayout>

// device_type: written into each title's xcl.toml and, as console.profile, its Core settings file at
// launch (LaunchConfig), unless the game has its own override; larp gets it as --console series-s or
// series-x. XSEmu Reloaded: XSEmu Core, made for Series S, is discontinued upstream; a Series X run gets
// larp's memory settings for this PC instead (GameTuning::balanceSeriesX), behind the switch below.
QWidget* SettingsSections::console(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        XT("Console"),
        XT("The Xbox Series model the runner reports to the game. It sets the title memory budget and the resolution targets the game picks."));
    sec.caps(XT("Device type"));
    auto* cards = new QWidget;
    auto* h = new QHBoxLayout(cards);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);
    auto* seriesS = new ChoiceCard(XT("Series S"), QStringLiteral("lockhart"),
                                   XT("Lower resolution targets and smaller allocations. Fits most PCs."),
                                   QStringLiteral("DEFAULT"));
    auto* seriesX = new ChoiceCard(XT("Series X"), QStringLiteral("anaconda"),
                                   XT("Higher resolution targets and bigger allocations. The launcher fits larp's resolution and texture memory to this PC."));
    auto* group = new QButtonGroup(cards);
    group->addButton(seriesS, 0);
    group->addButton(seriesX, 1);
    h->addWidget(seriesS, 1);
    h->addWidget(seriesX, 1);
    sec.add(cards);
    const auto sync = [&s, seriesS, seriesX] {
        const bool x = s.settings.defaultDeviceType() == QLatin1String("anaconda");
        seriesS->setChecked(!x);
        seriesX->setChecked(x);
    };
    sync();
    QObject::connect(group, &QButtonGroup::idClicked, cards, [&s](int id) {
        s.settings.setDefaultDeviceType(id == 1 ? QStringLiteral("anaconda") : QStringLiteral("lockhart"));
    });
    QObject::connect(&s.settings, &AppSettings::changed, cards, [sync](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::DefaultDeviceType))
            sync();
    });
    // XSEmu Reloaded: the Series X balance
    auto* balance = new Toggle;
    balance->setObjectName(QStringLiteral("seriesXBalance"));
    balance->setChecked(s.settings.seriesXBalance());
    QObject::connect(balance, &Toggle::toggled, &s.settings, &AppSettings::setSeriesXBalance);
    sec.row(XT("Fit Series X to this PC"),
            XT("Before each Series X run, by this PC's video memory and RAM: up to 2560x1440 and 512 MB for texture detail on cards with 12 GB or less, up to 1920x1080 and the lower stream budget with 8 GB, preload and keeping every pipeline off when memory is short. A value you choose for a game stays; Series S or this switch off takes them back."),
            balance);
    sec.add(new InfoNote(XT("Switching applies on the next launch. The shader cache is shared by both models, and a game's own setting in its details wins over this default.")), 20);
    sec.finish();
    return sec.page;
}
