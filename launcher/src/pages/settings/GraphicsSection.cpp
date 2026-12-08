#include "Sections.h"
#include "core/Language.h"
#include "SettingsKit.h"

#include "app/Services.h"
#include "core/Format.h"
#include "core/HardwareInfo.h"
#include "core/LaunchConfig.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

namespace {

// A drop-down bound to a launcher default for an xcl.toml key ("Default" leaves the title's value).
QComboBox* xclDropdown(Services& s, const QString& key, const QList<QPair<QString, QVariant>>& items, QWidget* owner, int width = 220)
{
    const QVariant stored = s.settings.xclDefault(key);
    auto* box = SettingsKit::dropdown(items, stored.isValid() ? stored : items.first().second, width);
    QObject::connect(box, &QComboBox::activated, owner, [&s, key, box] { s.settings.setXclDefault(key, box->currentData()); });
    return box;
}

}

// Theme and the in-game bar are launcher settings. display_mode, raytracing, present and
// d3d12_adapter are launcher defaults written into each title's xcl.toml at launch (LaunchConfig); the
// display mode, adapter and raytracing rows say so when the run profile or the environment sets the
// variable XSEmu reads instead.
QWidget* SettingsSections::graphics(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        XT("Graphics"), XT("How the launcher looks and how the game image reaches the screen. XSEmu Core renders with Direct3D 12."));
    sec.caps(XT("Launcher"));
    auto* theme = new SegmentedControl({XT("System"), XT("Light"), XT("Dark")});
    theme->setCurrentIndex(int(s.settings.theme()));
    QObject::connect(theme, &SegmentedControl::currentChanged, sec.page, [&s](int i) { s.settings.setTheme(AppSettings::ThemeMode(i)); });
    sec.row(XT("Theme"), XT("System follows the Windows app mode."), theme);

    sec.caps(XT("Window"));
    auto* start = new SegmentedControl({XT("Window"), XT("Fullscreen")});
    sec.row(XT("Start games in"), {}, start)->setUnavailable(XT("Games start in a window; F11 switches. Choosing is not in this launcher build yet."));
    auto* bar = SettingsKit::dropdown({{XT("Always shown"), false}, {XT("Auto-hide"), true}}, s.settings.windowGameBarAutoHide(), 160);
    QObject::connect(bar, &QComboBox::activated, sec.page, [&s, bar] { s.settings.setWindowGameBarAutoHide(bar->currentData().toBool()); });
    sec.row(XT("Game bar in a window"), XT("The bar is also the window's title bar, so it stays by default."), bar);

    sec.caps(XT("Image"));
    auto* scaling = new SegmentedControl({XT("Letterbox"), XT("Stretch")});
    sec.row(XT("Scaling"), XT("Keep the 16:9 image and fill the rest with black, or stretch it to the window."), scaling)
        ->setUnavailable(XT("XSEmu Core always keeps 16:9 with black bars. Stretching is not in this XSEmu Core build yet."));
    auto* mode = xclDropdown(s, QStringLiteral("display_mode"),
                             {{XT("Auto"), QStringLiteral("auto")},
                              {XT("This display"), QStringLiteral("host")},
                              {XT("1920×1080 · 60 Hz"), QStringLiteral("1920x1080@60")},
                              {XT("2560×1440 · 60 Hz"), QStringLiteral("2560x1440@60")},
                              {XT("3840×2160 · 60 Hz"), QStringLiteral("3840x2160@60")},
                              {XT("1920×1080 · 120 Hz"), QStringLiteral("1920x1080@120")},
                              {XT("2560×1440 · 120 Hz"), QStringLiteral("2560x1440@120")}},
                             sec.page);
    SettingsKit::Row* modeRow = sec.row(XT("Display mode"),
                                        XT("The output mode the game is told about. Auto: 1280×720 at 60 Hz on Series S, this display on Series X."), mode);

    sec.caps(XT("Presentation"));
    auto* lowLatency = new Toggle;
    sec.row(XT("Low-latency present"), XT("One frame in flight. Lowers input lag, costs a little frame rate."), lowLatency)->setUnavailable();
    auto* present = new Toggle;
    const QVariant presentValue = s.settings.xclDefault(QStringLiteral("present"));
    present->setChecked(!presentValue.isValid() || presentValue.toString() != QLatin1String("off"));
    QObject::connect(present, &Toggle::toggled, sec.page, [&s](bool on) { s.settings.setXclDefault(QStringLiteral("present"), on ? QStringLiteral("auto") : QStringLiteral("off")); });
    sec.row(XT("Show the game image"), XT("Off runs the game without showing its frames, for testing."), present);

    sec.caps(QStringLiteral("GPU"));
    auto* gpu = SettingsKit::status({}, Theme::Role::Text);
    gpu->setWordWrap(true);
    SettingsKit::Row* gpuRow = sec.row(XT("Graphics card"), {}, gpu);
    QList<QPair<QString, QVariant>> adapters{{XT("Auto (high-performance GPU)"), QStringLiteral("auto")},
                                             {XT("WARP (software, very slow)"), QStringLiteral("warp")}};
    const QVariant storedAdapter = s.settings.xclDefault(QStringLiteral("d3d12_adapter"));
    if (storedAdapter.isValid() && std::none_of(adapters.cbegin(), adapters.cend(), [&](const auto& a) { return a.second == storedAdapter; }))
        adapters.append({storedAdapter.toString(), storedAdapter});
    auto* adapter = xclDropdown(s, QStringLiteral("d3d12_adapter"), adapters, sec.page, 260);
    SettingsKit::Row* adapterRow = sec.row(XT("D3D12 adapter"), XT("The GPU XSEmu Core renders on."), adapter);
    // the hardware is read in the background when the launcher starts; fill it in when it lands
    const auto showHardware = [&s, gpu, gpuRow, adapter] {
        const HardwareInfo& hw = s.hardware.info();
        const QString vram = hw.dedicatedVramBytes > 0 ? XT(" · %1 VRAM").arg(Format::gigabytes(qint64(hw.dedicatedVramBytes), 0)) : QString();
        gpu->setText(s.hardware.ready() ? hw.gpuNameOrUnknown() + vram : s.hardware.gpuLabel());
        gpuRow->setHelp(hw.totalRamBytes > 0 ? XT("What Windows reports for this PC. RAM: %1.").arg(Format::gigabytes(qint64(hw.totalRamBytes), 0))
                                             : XT("What Windows reports for this PC."));
        if (!hw.gpuName.isEmpty() && adapter->findData(hw.gpuName) < 0)
            adapter->insertItem(1, hw.gpuName, hw.gpuName);
    };
    showHardware();
    QObject::connect(&s.hardware, &HardwareMonitor::changed, sec.page, showHardware);
    auto* rt = xclDropdown(s, QStringLiteral("raytracing"),
                           {{XT("Auto (this GPU)"), QStringLiteral("auto")},
                            {XT("Tier 1.1"), QStringLiteral("tier1_1")},
                            {XT("Tier 1.0"), QStringLiteral("tier1_0")},
                            {XT("Off"), QStringLiteral("off")}},
                           sec.page, 180);
    SettingsKit::Row* rtRow = sec.row(XT("Raytracing"), XT("The raytracing tier the game is told the GPU has."), rt);
    // XSEmu reads these variables over xcl.toml: a run profile or environment that sets one wins
    const QList<QPair<SettingsKit::Row*, QString>> overridable{
        {modeRow, QStringLiteral("XCL_DISPLAY_MODE")}, {adapterRow, QStringLiteral("XCL_ADAPTER")}, {rtRow, QStringLiteral("XCL_RAYTRACING")}};
    const auto followOverrides = [&s, overridable] {
        for (const auto& [row, variable] : overridable) {
            if (const QString why = LaunchConfig::environmentOverride(s.settings, variable); why.isEmpty())
                row->setAvailable();
            else
                row->setUnavailable(why);
        }
    };
    followOverrides();

    QObject::connect(&s.settings, &AppSettings::changed, sec.page, [&s, theme, bar, followOverrides](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::Theme))
            theme->setCurrentIndex(int(s.settings.theme()));
        else if (key == QLatin1String(AppSettings::Key::WindowGameBarAutoHide))
            bar->setCurrentIndex(s.settings.windowGameBarAutoHide() ? 1 : 0);
        else if (key == QLatin1String(AppSettings::Key::RunProfile))
            followOverrides();
    });
    sec.finish();
    return sec.page;
}
