#include "Sections.h"
#include "core/Language.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

// XSEmu Reloaded: Accessibility. Text size (AppSettings::textScale, Theme::setTextScale at start),
// high contrast (AppSettings::highContrast, Theme::setHighContrast at once), fewer animations (AppSettings::reduceMotion, XSEMU_REDUCED_MOTION for Motion::reduced at start) and
// TV mode at start (AppSettings::tvModeAtStart, MainWindow::openTvMode). The first two take effect the
// next time the launcher starts: the pages are built with their sizes then.
QWidget* SettingsSections::accessibility(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(XT("Accessibility"), XT("Bigger text, less movement and a mode for the TV."));
    sec.caps(XT("Reading"));
    const QList<int> scales{100, 125, 150};
    auto* size = new SegmentedControl({QStringLiteral("100%"), QStringLiteral("125%"), QStringLiteral("150%")});
    size->setObjectName(QStringLiteral("textScale"));
    size->setAccessibleName(XT("Text size"));
    size->setCurrentIndex(qMax(0, int(scales.indexOf(s.settings.textScale()))));
    QObject::connect(size, &SegmentedControl::currentChanged, &s.settings, [&s, scales](int index) {
        if (index >= 0 && index < scales.size())
            s.settings.setTextScale(scales.at(index));
    });
    sec.row(XT("Text size"), XT("Makes every text in the launcher bigger. Takes effect the next time XSEmu Reloaded starts."), size);

    auto* motion = new Toggle;
    motion->setObjectName(QStringLiteral("reduceMotion"));
    motion->setAccessibleName(XT("Fewer animations"));
    motion->setChecked(s.settings.reduceMotion());
    QObject::connect(motion, &Toggle::toggled, &s.settings, &AppSettings::setReduceMotion);
    sec.row(XT("Fewer animations"),
            XT("Pages, dialogs and progress change at once instead of sliding and fading. Windows' own \"Animation effects\" setting does the same. Takes effect the next time XSEmu Reloaded starts."),
            motion);

    auto* contrast = new Toggle;
    contrast->setObjectName(QStringLiteral("highContrast"));
    contrast->setAccessibleName(XT("High contrast"));
    contrast->setChecked(s.settings.highContrast());
    QObject::connect(contrast, &Toggle::toggled, &s.settings, &AppSettings::setHighContrast);
    sec.row(XT("High contrast"),
            XT("Darker text on light, brighter text on dark, firmer borders and a thicker focus ring. Takes effect at once."),
            contrast);

    sec.caps(XT("TV and gamepad"));
    auto* tv = new Toggle;
    tv->setObjectName(QStringLiteral("tvModeAtStart"));
    tv->setAccessibleName(XT("Start in TV mode"));
    tv->setChecked(s.settings.tvModeAtStart());
    QObject::connect(tv, &Toggle::toggled, &s.settings, &AppSettings::setTvModeAtStart);
    sec.row(XT("Start in TV mode"),
            XT("The launcher opens with the library's covers on the whole screen, to choose with a gamepad: the D-pad moves, A plays, B leaves. TV mode is also in the sidebar."),
            tv);
    sec.finish();
    return sec.page;
}
