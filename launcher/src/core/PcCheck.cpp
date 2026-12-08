#include "PcCheck.h"

#include "Format.h"
#include "GameTuning.h"
#include "HardwareInfo.h"
#include "Language.h"

#include <QOperatingSystemVersion>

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

    const QString runner = runnerForVendor(hw.gpuVendorId);
    if (hw.gpuName.isEmpty()) {
        out.append({L::Warn, XT("GPU not read"), XT("The launcher could not read the graphics card, so it cannot suggest a runner.")});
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

int connectedGamepads()
{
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
