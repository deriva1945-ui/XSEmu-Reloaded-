#pragma once

#include <QList>
#include <QString>

struct HardwareInfo;
namespace PcScan {
struct Result;
}

// XSEmu Reloaded: the first launch's look at this PC, one line a check: Windows, the GPU and which
// larp build suits it, its driver, video memory (with the memory assistant's advice), RAM and a
// gamepad. Nothing here changes anything; the lines only say what was found.
namespace PcCheck {

struct Item {
    enum class Level { Ok, Note, Warn } level = Level::Ok;
    QString title;  // "Windows 11 (build 26100)"
    QString detail; // what it means for the games; may be empty
};

struct Input {
    bool windows = true;
    int windowsMajor = 0;  // 10 for both Windows 10 and 11
    int windowsBuild = 0;  // 22000 and up is Windows 11
    int gamepads = -1;     // connected XInput pads; -1 unknown
};

QList<Item> check(const HardwareInfo& hw, const Input& in);
// Plan 4: the lines the scan adds (PcScan): the monitor, the CPU, the RAM's speed, the disks, the power
// plan, Game Mode, HAGS and larp's NVIDIA profile. A value the scan could not read gives no line.
QList<Item> scanItems(const PcScan::Result& scan);

// This PC's Windows and the pads XInput sees now (xinput1_4.dll from System32, loaded only for this).
Input current();
int connectedGamepads();
// Tests: the pad count connectedGamepads() answers (-1, the default, reads XInput)
void setGamepadsForTests(int count);

// The runner the GPU's vendor suits: "larp" (NVIDIA), "larp-amd" (AMD), empty when neither.
QString runnerForVendor(quint32 vendorId);

// XSEmu Reloaded: Intel Arc. larp's Intel Arc build (larp-arc) is made for the B-series (Battlemage:
// "Arc B580", B570); it refuses A-series cards (Alchemist: A310 to A770) when it starts, as they lack the
// SV_Barycentrics shader feature it needs. Read from the GPU's name, for Intel's vendor id only.
enum class IntelArc { None, BSeries, ASeries };
IntelArc intelArc(quint32 vendorId, const QString& gpuName);
// runnerForVendor, and "larp-arc" for an Arc B-series card
QString runnerForGpu(quint32 vendorId, const QString& gpuName);
// what the PC check, and larp-arc's install, say about an Arc A-series card
QString arcASeriesWarning();

}
