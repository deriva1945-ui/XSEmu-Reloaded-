#include "PcCheck.h"

#include "Format.h"
#include "GameTuning.h"
#include "HardwareInfo.h"
#include "Language.h"
#include "PcScan.h"

#include <QDir>
#include <QOperatingSystemVersion>
#include <QRegularExpression>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace PcCheck {

QString runnerForVendor(quint32 vendorId)
{
    if (vendorId == 0x10DE)
        return QStringLiteral("larp");
    if (vendorId == 0x1002)
        return QStringLiteral("larp-amd");
    return {};
}

IntelArc intelArc(quint32 vendorId, const QString& gpuName)
{
    if (vendorId != 0x8086 || gpuName.isEmpty())
        return IntelArc::None;
    // "Intel(R) Arc(TM) B580 Graphics", "Intel Arc B570"; "Intel(R) Arc(TM) A770 Graphics", "Arc A380"
    static const QRegularExpression b(QStringLiteral("\\bArc(?:\\(TM\\)|\u2122)?\\s*B\\d|\\bB5[78]0\\b"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression a(QStringLiteral("\\bArc(?:\\(TM\\)|\u2122)?\\s*A\\d|\\bA[357]\\d\\d[A-Z]?\\b"), QRegularExpression::CaseInsensitiveOption);
    if (b.match(gpuName).hasMatch())
        return IntelArc::BSeries;
    if (a.match(gpuName).hasMatch())
        return IntelArc::ASeries;
    return IntelArc::None;
}

QString runnerForGpu(quint32 vendorId, const QString& gpuName)
{
    if (intelArc(vendorId, gpuName) == IntelArc::BSeries)
        return QStringLiteral("larp-arc");
    return runnerForVendor(vendorId);
}

QString arcASeriesWarning()
{
    return XT("An Intel Arc A-series card: larp's Intel Arc build (larp-arc) is made for the B-series and refuses A-series cards when it starts, "
              "as they lack a shader feature it needs (SV_Barycentrics). Games may not start on this card.");
}

QList<Item> check(const HardwareInfo& hw, const Input& in)
{
    using L = Item::Level;
    QList<Item> out;

    if (!in.windows) {
        out.append({L::Note, XT("Not Windows"), XT("larp is a Windows program: on this system it runs through Wine or Proton, where it is untested.")});
    } else if (in.windowsMajor >= 10 && in.windowsBuild >= 22000) {
        out.append({L::Ok, XT("Windows 11 (build %1)").arg(in.windowsBuild), QString()});
    } else if (in.windowsMajor >= 10 && in.windowsBuild >= 19045) {
        out.append({L::Ok, XT("Windows 10 (build %1)").arg(in.windowsBuild), QString()});
    } else {
        out.append({L::Warn, in.windowsBuild > 0 ? XT("Windows (build %1)").arg(in.windowsBuild) : XT("Windows"),
                    XT("An older Windows than Windows 10 22H2: larp needs a current Direct3D 12, so update Windows first.")});
    }

    const QString runner = runnerForGpu(hw.gpuVendorId, hw.gpuName);
    if (hw.gpuName.isEmpty()) {
        out.append({L::Warn, XT("GPU not read"), XT("The launcher could not read the graphics card, so it cannot suggest a runner.")});
    } else if (runner == QLatin1String("larp-arc")) {
        out.append({L::Ok, hw.gpuName, XT("An Intel Arc B-series card: larp-arc, larp's Intel Arc build, is the runner for it.")});
    } else if (intelArc(hw.gpuVendorId, hw.gpuName) == IntelArc::ASeries) {
        out.append({L::Warn, hw.gpuName, arcASeriesWarning()});
    } else if (runner == QLatin1String("larp")) {
        out.append({L::Ok, hw.gpuName, XT("An NVIDIA card: larp is the runner for it.")});
    } else if (runner == QLatin1String("larp-amd")) {
        out.append({L::Ok, hw.gpuName, XT("An AMD card: larp-amd is the runner for it.")});
    } else {
        out.append({L::Warn, hw.gpuName, XT("Neither NVIDIA nor AMD: larp is not made for this card, and games may not start.")});
    }

    if (!hw.gpuName.isEmpty())
        out.append(hw.driverVersion.isEmpty()
                       ? Item{L::Note, XT("Driver version not read"), XT("Keep the graphics driver current; a new driver means warming the shaders again.")}
                       : Item{L::Ok, XT("Driver %1").arg(hw.driverVersion), XT("A new driver means warming the shaders again; the launcher notices and says so.")});

    if (hw.dedicatedVramBytes > 0) {
        const GameTuning::VramAdvice advice = GameTuning::vramAdvice(hw.dedicatedVramBytes, runner.isEmpty() ? QStringLiteral("larp") : runner);
        const QString vram = XT("%1 of video memory").arg(Format::gigabytes(qint64(hw.dedicatedVramBytes), 0));
        if (advice.any())
            out.append({L::Note, vram, advice.summary + QLatin1Char(' ') + XT("Game details offers these changes for each game, and can take them back.")});
        else
            out.append({L::Ok, vram, QString()});
    }

    if (hw.totalRamBytes > 0) {
        const qint64 ramGb = qint64((hw.totalRamBytes + (512ULL << 20)) >> 30);
        if (ramGb < 16)
            out.append({L::Warn, XT("%1 GB of RAM").arg(ramGb), XT("Less than 16 GB: close other programs before playing.")});
        else
            out.append({L::Ok, XT("%1 GB of RAM").arg(ramGb), QString()});
    }

    if (in.gamepads > 0)
        out.append({L::Ok, in.gamepads == 1 ? XT("1 gamepad connected") : XT("%1 gamepads connected").arg(in.gamepads), QString()});
    else if (in.gamepads == 0)
        out.append({L::Note, XT("No gamepad connected"), XT("Keyboard and mouse work too. A gamepad plugged in later is found when the game starts.")});
    return out;
}

namespace {
const char* const kPowerSaver = "a1841308-3542-4fcb-a0c1-bf6a7d4f0e5b";
constexpr qint64 kLowFreeBytes = 30LL << 30;

void addDisk(QList<Item>& out, const PcScan::Disk& d, const QString& what)
{
    using L = Item::Level;
    using PcScan::Tri;
    if (d.freeBytes < 0 || d.root.isEmpty())
        return;
    const QString drive = QDir::toNativeSeparators(d.root);
    const QString free = XT("%1: %2 free on %3").arg(what, Format::gigabytes(d.freeBytes, 0), drive);
    if (d.ssd == Tri::No)
        out.append({L::Warn, free, XT("A hard drive: loading and streaming the world are much slower than from an SSD.")});
    else if (d.freeBytes < kLowFreeBytes)
        out.append({L::Warn, free, XT("Little space left: the shader cache and the save copies need room to grow.")});
    else
        out.append({L::Ok, free, d.ssd == Tri::Yes ? XT("An SSD.") : QString()});
}
}

QList<Item> scanItems(const PcScan::Result& scan)
{
    using L = Item::Level;
    using PcScan::Tri;
    QList<Item> out;

    const PcScan::Display& d = scan.display;
    if (d.width > 0) {
        const QString title = d.refreshHz > 0 ? XT("Monitor: %1 × %2 at %3 Hz").arg(d.width).arg(d.height).arg(d.refreshHz)
                                              : XT("Monitor: %1 × %2").arg(d.width).arg(d.height);
        const QString hdr = d.hdr == Tri::Yes ? XT("HDR is on.") : d.hdr == Tri::No ? XT("HDR is off.") : QString();
        out.append({L::Ok, title, hdr});
    }

    if (!scan.cpuName.isEmpty())
        out.append({L::Ok, scan.cpuName,
                    scan.cpuCores > 0 ? XT("%1 cores, %2 threads").arg(scan.cpuCores).arg(scan.cpuThreads) : QString()});

    const PcScan::RamSpeed& ram = scan.ram;
    if (ram.configuredMts > 0 && ram.ratedMts > 0 && ram.configuredMts * 10 < ram.ratedMts * 9)
        out.append({L::Note, XT("Memory runs at %1 MT/s, below its rated %2").arg(ram.configuredMts).arg(ram.ratedMts),
                    XT("XMP or EXPO in the PC's firmware (BIOS) sets the rated speed. The launcher does not change it.")});
    else if (ram.configuredMts > 0)
        out.append({L::Ok, XT("Memory runs at %1 MT/s").arg(ram.configuredMts), QString()});

    addDisk(out, scan.gameDisk, XT("Game"));
    if (scan.cacheDisk.root != scan.gameDisk.root)
        addDisk(out, scan.cacheDisk, XT("Cache"));

    if (!scan.powerPlanGuid.isEmpty()) {
        const QString name = scan.powerPlanName.isEmpty() ? scan.powerPlanGuid : scan.powerPlanName;
        if (scan.powerPlanGuid == QLatin1String(kPowerSaver))
            out.append({L::Warn, XT("Power plan: %1").arg(name),
                        XT("A power saving plan slows the CPU and the GPU down: pick Balanced or High performance in Windows' power settings.")});
        else
            out.append({L::Ok, XT("Power plan: %1").arg(name), QString()});
    }

    if (scan.gameMode == Tri::Yes)
        out.append({L::Ok, XT("Game Mode is on"), QString()});
    else if (scan.gameMode == Tri::No)
        out.append({L::Note, XT("Game Mode is off"), XT("Windows' Game Mode puts the game first. It is in Windows' Settings, under Gaming.")});

    if (scan.hags == Tri::Yes)
        out.append({L::Ok, XT("Hardware-accelerated GPU scheduling is on"), QString()});
    else if (scan.hags == Tri::No)
        out.append({L::Note, XT("Hardware-accelerated GPU scheduling is off"),
                    XT("Frame generation needs it. It is in Windows' Settings, under System, Display, Graphics.")});

    if (scan.nvidiaProfile == Tri::Yes)
        out.append({L::Ok, scan.nvidiaShaderHeapMiB > 0 ? XT("larp's NVIDIA profile is set: shader heap %1 MiB").arg(scan.nvidiaShaderHeapMiB)
                                                        : XT("larp's NVIDIA profile is set"),
                    QString()});
    else if (scan.nvidiaProfile == Tri::No)
        out.append({L::Warn, XT("larp's NVIDIA profile is not set"),
                    XT("Without it the shader heap stays at the driver's 512 MiB. The Runners page sets it, with Windows' administrator prompt.")});
    return out;
}

namespace {
int s_gamepadsForTests = -1;
}

void setGamepadsForTests(int count) { s_gamepadsForTests = count; }

int connectedGamepads()
{
    if (s_gamepadsForTests >= 0)
        return s_gamepadsForTests;
#ifdef Q_OS_WIN
    // XINPUT_STATE is 16 bytes; XInputGetState answers ERROR_SUCCESS for a connected pad
    struct State {
        DWORD packet;
        WORD buttons;
        BYTE lt, rt;
        SHORT lx, ly, rx, ry;
    };
    using GetState = DWORD(WINAPI*)(DWORD, State*);
    HMODULE dll = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll)
        return -1;
    int n = -1;
    if (auto get = reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(dll, "XInputGetState")))) {
        n = 0;
        for (DWORD i = 0; i < 4; ++i) {
            State s{};
            if (get(i, &s) == ERROR_SUCCESS)
                ++n;
        }
    }
    FreeLibrary(dll);
    return n;
#else
    return -1;
#endif
}

Input current()
{
    Input in;
#ifdef Q_OS_WIN
    const QOperatingSystemVersion os = QOperatingSystemVersion::current();
    in.windows = true;
    in.windowsMajor = os.majorVersion();
    in.windowsBuild = os.microVersion();
#else
    in.windows = false;
#endif
    in.gamepads = connectedGamepads();
    return in;
}

}
