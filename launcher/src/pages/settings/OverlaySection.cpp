#include "Sections.h"
#include "core/Language.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Toggle.h"

// On at start: AppSettings::overlayDefault, sent to the game as {"cmd":"overlay","on":true} when its
// control pipe connects (EmulatorController). Position, size and the metrics shown are fixed in the
// emulator (a frame-time graph in the top-left corner), so they are shown unavailable.
QWidget* SettingsSections::overlay(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        XT("Overlay"), XT("XSEmu Core draws the overlay inside the game image, so it shows up in captures and costs no extra window."));
    sec.caps(XT("Display"));
    auto* on = new Toggle;
    on->setChecked(s.settings.overlayDefault());
    QObject::connect(on, &Toggle::toggled, &s.settings, &AppSettings::setOverlayDefault);
    sec.row(XT("Stall and performance overlay"), XT("Shown when a game starts. Toggle it in game with F3 or from the game bar."), on);
    auto* position = new SegmentedControl({XT("Top left"), XT("Top right"), XT("Bottom left"), XT("Bottom right")});
    sec.row(XT("Position"), {}, position)->setUnavailable(XT("XSEmu Core draws it in the top-left corner. Moving it is not in this XSEmu Core build yet."));
    auto* size = new SegmentedControl({XT("Small"), XT("Medium"), XT("Large")});
    size->setCurrentIndex(1);
    sec.row(XT("Size"), {}, size)->setUnavailable();

    sec.caps(XT("Show"));
    struct Metric {
        QString label, help;
        bool drawn;
    };
    const QList<Metric> metrics = {
        {XT("Frame time graph"), XT("The last 120 frame times: green to 60 fps, amber to 30, red slower, with a 16.7 ms line."), true},
        {XT("Shader stalls"), XT("Stall count and the worst frame since the last reset."), false},
        {XT("Pipelines"), XT("Cached pipelines and compiles in flight."), false},
        {XT("VRAM and free RAM"), XT("Free RAM turns amber below 2 GB."), false},
    };
    for (const Metric& m : metrics) {
        auto* t = new Toggle;
        t->setChecked(m.drawn);
        sec.row(m.label, m.help, t)->setUnavailable(m.drawn ? XT("Always drawn. Choosing what the overlay shows is not in this XSEmu Core build yet.")
                                                            : XT("The game bar shows this; the in-frame overlay doesn't yet."));
    }
    QObject::connect(&s.settings, &AppSettings::changed, sec.page, [&s, on](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::OverlayDefault))
            on->setChecked(s.settings.overlayDefault());
    });
    sec.finish();
    return sec.page;
}
