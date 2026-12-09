#pragma once
// XSEmu Reloaded, plan 4: the scan of this PC that the settings proposals (plan 5) read. It adds to
// HardwareInfo the main monitor (resolution, refresh rate, HDR), the CPU, the RAM's rated and
// configured speed (SMBIOS), the game's and the cache's disks (SSD or not, free space), the power
// plan, Windows' Game Mode, hardware-accelerated GPU scheduling (HAGS) and larp's NVIDIA profile.
//
// Everything comes from Windows' own functions, never PowerShell; each value is read with a time
// limit, and one that could not be read stays unknown (0, empty or Tri::Unknown): nothing is guessed.
// read() blocks; PcScanner (the UI's) runs it on a worker thread and never while a game runs.
#include "HardwareInfo.h"

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include <functional>

namespace PcScan {

enum class Tri { Unknown, No, Yes };

struct Display {
    int width = 0, height = 0, refreshHz = 0; // the main monitor's current mode; 0: unknown
    Tri hdr = Tri::Unknown;                    // Windows' HDR on for it
};

struct Disk {
    QString path;       // the folder asked about (the game's, the cache's)
    QString root;       // its volume, "C:/"
    Tri ssd = Tri::Unknown; // no seek penalty
    qint64 freeBytes = -1;  // -1: unknown
};

struct RamSpeed {
    int modules = 0;       // installed memory devices (SMBIOS type 17 with a size)
    int ratedMts = 0;      // the modules' own speed, MT/s (the highest)
    int configuredMts = 0; // the speed they run at, MT/s (the lowest); 0: unknown
};

struct Result {
    QDateTime scannedAt;
    // from HardwareInfo
    QString gpuName;
    quint32 gpuVendorId = 0;
    QString driverVersion;
    quint64 vramBytes = 0;
    quint64 ramBytes = 0;
    // the scan's own
    Display display;
    QString cpuName;
    int cpuCores = 0, cpuThreads = 0;
    RamSpeed ram;
    Disk gameDisk, cacheDisk;
    QString powerPlanGuid; // lower case, without braces
    QString powerPlanName;
    Tri gameMode = Tri::Unknown;
    Tri hags = Tri::Unknown;
    Tri nvidiaProfile = Tri::Unknown; // larp's profile set for every application (NVIDIA only)
    int nvidiaShaderHeapMiB = 0;      // the lowest heap size among them; 0: unknown

    QJsonObject toJson() const;
    static Result fromJson(const QJsonObject& o);
};

struct Where {
    QString gameDir;  // empty: not asked
    QString cacheDir; // empty: not asked
};

// The whole scan, each value with its own time limit (limitMs). Blocks.
Result read(const HardwareInfo& hw, const Where& where, int limitMs = 1500);

// The pieces, each on its own (used by read(); public for the tests).
Display readDisplay(bool withHdr = true); // withHdr false: the mode only (no DXGI), for the fingerprint
RamSpeed decodeSmbios(const QByteArray& table); // the structures after RawSMBIOSData's 8-byte header
RamSpeed readRam();
Disk readDisk(const QString& path);

// What, when it changes, calls for a new scan: the GPU, its driver, the RAM and the monitor.
QString fingerprint(const QString& gpuName, const QString& driverVersion, quint64 ramBytes, const Display& d);
QString fingerprint(const Result& r);

// <launcher data>/pcscan.json
QString savedPath(const QString& dataDir);
bool save(const QString& dataDir, const Result& r, QString* error = nullptr);
bool load(const QString& dataDir, Result* out); // false: none saved or unreadable

// A new scan is due: asked by hand, none saved yet, or the PC changed since.
bool due(bool hasSaved, const QString& savedFingerprint, const QString& currentFingerprint, bool asked);

QString triText(Tri t); // "yes", "no", "unknown" for the JSON
Tri triFrom(const QString& s);
}

// The scan for the UI: on a worker thread, never while busy() (a game or a warm-up running), one at a
// time. Start it only once HardwareMonitor is ready. Without asked it scans only when due: none saved
// yet, or the GPU, its driver, the RAM or the monitor changed since; otherwise it hands back the saved
// one. Each new scan is saved in <launcher data>/pcscan.json. Asked by hand while one runs, it scans
// again right after (the click is never lost).
class PcScanner : public QObject {
    Q_OBJECT
public:
    explicit PcScanner(const QString& dataDir, QObject* parent = nullptr);
    void setBusy(std::function<bool()> busy) { m_busy = std::move(busy); }
    bool start(const HardwareInfo& hw, const PcScan::Where& where, bool asked);
    bool scanning() const { return m_scanning; }
    bool hasResult() const { return m_has; }
    const PcScan::Result& result() const { return m_result; }

signals:
    void started();
    void finished(bool scannedNow); // false: nothing changed, the saved scan stands

private:
    QString m_dataDir;
    std::function<bool()> m_busy;
    bool m_scanning = false;
    bool m_has = false;
    PcScan::Result m_result;
    bool m_askedNext = false;
    HardwareInfo m_nextHw;
    PcScan::Where m_nextWhere;
};
