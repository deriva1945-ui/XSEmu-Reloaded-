#include "PcScan.h"

#include "NvidiaProfile.h"

#include <QCoreApplication>
#include <QDir>
#include <QPointer>
#include <QThreadPool>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThread>

#include <algorithm>
#include <chrono>
#include <future>
#include <memory>
#include <thread>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dxgi1_6.h>
#include <powrprof.h>
#include <winioctl.h>
#endif

namespace PcScan {

namespace {

// f() on a thread of its own, waited for until the deadline; past it the answer is fallback and the
// thread is left to finish on its own (a stuck driver call must not hold the scan, nor the launcher's
// exit, so it is detached rather than pooled).
template <class T>
class Limited {
public:
    template <class F>
    explicit Limited(F f)
    {
        auto promise = std::make_shared<std::promise<T>>();
        m_future = promise->get_future();
        std::thread([promise, f]() mutable { promise->set_value(f()); }).detach();
    }
    T get(std::chrono::steady_clock::time_point deadline, T fallback)
    {
        if (m_future.wait_until(deadline) != std::future_status::ready)
            return fallback;
        return m_future.get();
    }

private:
    std::future<T> m_future;
};

quint16 u16(const QByteArray& b, qsizetype at)
{
    return quint16(quint8(b[at])) | quint16(quint16(quint8(b[at + 1])) << 8);
}

quint32 u32(const QByteArray& b, qsizetype at)
{
    return quint32(u16(b, at)) | (quint32(u16(b, at + 2)) << 16);
}

QString existingAncestor(const QString& path)
{
    QFileInfo fi(path);
    while (!fi.exists()) {
        const QString parent = fi.absolutePath();
        if (parent == fi.absoluteFilePath() || parent.isEmpty())
            return {};
        fi = QFileInfo(parent);
    }
    return fi.absoluteFilePath();
}

#ifdef Q_OS_WIN
bool regDword(HKEY root, const wchar_t* key, const wchar_t* name, DWORD* out)
{
    DWORD size = sizeof(DWORD);
    return RegGetValueW(root, key, name, RRF_RT_REG_DWORD, nullptr, out, &size) == ERROR_SUCCESS;
}

QString cpuName()
{
    wchar_t buf[256] = {};
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
        return {};
    return QString::fromWCharArray(buf).simplified();
}

int cpuCores()
{
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    if (len == 0)
        return 0;
    QByteArray buf(qsizetype(len), '\0');
    auto* info = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data());
    if (!GetLogicalProcessorInformationEx(RelationProcessorCore, info, &len))
        return 0;
    int cores = 0;
    for (DWORD at = 0; at < len;) {
        auto* item = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data() + at);
        if (item->Size == 0)
            break;
        if (item->Relationship == RelationProcessorCore)
            ++cores;
        at += item->Size;
    }
    return cores;
}

Tri hdrOnPrimary()
{
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))))
        return Tri::Unknown;
    const HMONITOR primary = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    Tri result = Tri::Unknown;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT a = 0; result == Tri::Unknown && factory->EnumAdapters1(a, &adapter) != DXGI_ERROR_NOT_FOUND; ++a) {
        IDXGIOutput* output = nullptr;
        for (UINT o = 0; result == Tri::Unknown && adapter->EnumOutputs(o, &output) != DXGI_ERROR_NOT_FOUND; ++o) {
            IDXGIOutput6* output6 = nullptr;
            if (SUCCEEDED(output->QueryInterface(__uuidof(IDXGIOutput6), reinterpret_cast<void**>(&output6)))) {
                DXGI_OUTPUT_DESC1 desc{};
                if (SUCCEEDED(output6->GetDesc1(&desc)) && desc.Monitor == primary)
                    result = desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 ? Tri::Yes : Tri::No;
                output6->Release();
            }
            output->Release();
        }
        adapter->Release();
    }
    factory->Release();
    return result;
}

struct PowerPlan {
    QString guid, name;
};

PowerPlan powerPlan()
{
    GUID* active = nullptr;
    if (PowerGetActiveScheme(nullptr, &active) != ERROR_SUCCESS || !active)
        return {};
    PowerPlan plan;
    wchar_t text[64] = {};
    StringFromGUID2(*active, text, 64);
    plan.guid = QString::fromWCharArray(text).toLower().remove(QLatin1Char('{')).remove(QLatin1Char('}'));
    DWORD size = 0;
    if (PowerReadFriendlyName(nullptr, active, nullptr, nullptr, nullptr, &size) == ERROR_SUCCESS && size > 0) {
        QByteArray buf(qsizetype(size) + 2, '\0');
        if (PowerReadFriendlyName(nullptr, active, nullptr, nullptr, reinterpret_cast<UCHAR*>(buf.data()), &size) == ERROR_SUCCESS)
            plan.name = QString::fromWCharArray(reinterpret_cast<const wchar_t*>(buf.constData())).trimmed();
    }
    LocalFree(active);
    return plan;
}

Tri seekPenaltyFree(QChar drive)
{
    const std::wstring device = L"\\\\.\\" + std::wstring(1, wchar_t(drive.unicode())) + L":";
    const HANDLE h = CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return Tri::Unknown;
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceSeekPenaltyProperty;
    query.QueryType = PropertyStandardQuery;
    DEVICE_SEEK_PENALTY_DESCRIPTOR desc{};
    DWORD returned = 0;
    const BOOL ok = DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), &desc, sizeof(desc), &returned, nullptr);
    CloseHandle(h);
    if (!ok || returned < sizeof(desc))
        return Tri::Unknown;
    return desc.IncursSeekPenalty ? Tri::No : Tri::Yes;
}
#endif

struct Settings {
    Tri gameMode = Tri::Unknown, hags = Tri::Unknown;
};

Settings windowsSettings()
{
    Settings s;
#ifdef Q_OS_WIN
    DWORD v = 0;
    // Game Mode: on unless the player turned it off (Windows' default since 10 1703 is on, and the
    // value is written only once the switch is moved)
    if (regDword(HKEY_CURRENT_USER, L"Software\\Microsoft\\GameBar", L"AutoGameModeEnabled", &v))
        s.gameMode = v ? Tri::Yes : Tri::No;
    else
        s.gameMode = Tri::Yes;
    if (regDword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers", L"HwSchMode", &v))
        s.hags = v == 2 ? Tri::Yes : v == 1 ? Tri::No : Tri::Unknown;
#endif
    return s;
}

struct Nvidia {
    Tri profile = Tri::Unknown;
    int heapMiB = 0;
};

Nvidia nvidia()
{
    Nvidia n;
    const NvidiaProfile::Status st = NvidiaProfile::query();
    if (st.outcome != NvidiaProfile::Outcome::Done && st.outcome != NvidiaProfile::Outcome::NotDone)
        return n;
    n.profile = st.outcome == NvidiaProfile::Outcome::Done ? Tri::Yes : Tri::No;
    quint32 lowest = 0;
    bool all = !st.apps.isEmpty();
    for (const NvidiaProfile::AppState& app : st.apps) {
        if (!app.hasSetting) {
            all = false;
            break;
        }
        lowest = lowest == 0 ? app.value : std::min(lowest, app.value);
    }
    if (all)
        n.heapMiB = int(lowest >> 20);
    return n;
}

QJsonObject diskJson(const Disk& d)
{
    return {{QStringLiteral("path"), d.path},
            {QStringLiteral("root"), d.root},
            {QStringLiteral("ssd"), triText(d.ssd)},
            {QStringLiteral("free"), double(d.freeBytes)}};
}

Disk diskFrom(const QJsonObject& o)
{
    Disk d;
    d.path = o.value(QStringLiteral("path")).toString();
    d.root = o.value(QStringLiteral("root")).toString();
    d.ssd = triFrom(o.value(QStringLiteral("ssd")).toString());
    d.freeBytes = qint64(o.value(QStringLiteral("free")).toDouble(-1));
    return d;
}

} // namespace

QString triText(Tri t)
{
    return t == Tri::Yes ? QStringLiteral("yes") : t == Tri::No ? QStringLiteral("no") : QStringLiteral("unknown");
}

Tri triFrom(const QString& s)
{
    return s == QLatin1String("yes") ? Tri::Yes : s == QLatin1String("no") ? Tri::No : Tri::Unknown;
}

RamSpeed decodeSmbios(const QByteArray& table)
{
    RamSpeed r;
    const qsizetype size = table.size();
    qsizetype pos = 0;
    while (pos + 4 <= size) {
        const quint8 type = quint8(table[pos]);
        const quint8 len = quint8(table[pos + 1]);
        if (len < 4 || pos + len > size)
            break;
        if (type == 127)
            break;
        if (type == 17 && len >= 0x17) {
            const quint16 sizeField = u16(table, pos + 0x0C);
            if (sizeField != 0) {
                ++r.modules;
                quint32 speed = u16(table, pos + 0x15);
                if (speed == 0xFFFF && len >= 0x58)
                    speed = u32(table, pos + 0x54);
                if (speed != 0xFFFF)
                    r.ratedMts = std::max(r.ratedMts, int(speed));
                if (len >= 0x22) {
                    quint32 configured = u16(table, pos + 0x20);
                    if (configured == 0xFFFF && len >= 0x5C)
                        configured = u32(table, pos + 0x58);
                    if (configured != 0 && configured != 0xFFFF)
                        r.configuredMts = r.configuredMts == 0 ? int(configured) : std::min(r.configuredMts, int(configured));
                }
            }
        }
        // the strings after the formatted part end with two NULs
        qsizetype end = pos + len;
        while (end + 1 < size && !(table[end] == '\0' && table[end + 1] == '\0'))
            ++end;
        if (end + 1 >= size)
            break;
        pos = end + 2;
    }
    return r;
}

RamSpeed readRam()
{
#ifdef Q_OS_WIN
    const DWORD sig = 0x52534D42; // 'RSMB'
    const UINT need = GetSystemFirmwareTable(sig, 0, nullptr, 0);
    if (need <= 8)
        return {};
    QByteArray raw(qsizetype(need), '\0');
    if (GetSystemFirmwareTable(sig, 0, raw.data(), need) != need)
        return {};
    const quint32 length = u32(raw, 4);
    return decodeSmbios(raw.mid(8, qsizetype(std::min<quint32>(length, need - 8))));
#else
    return {};
#endif
}

Display readDisplay([[maybe_unused]] bool withHdr)
{
    Display d;
#ifdef Q_OS_WIN
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) && mode.dmPelsWidth > 0 && mode.dmPelsHeight > 0) {
        d.width = int(mode.dmPelsWidth);
        d.height = int(mode.dmPelsHeight);
        if (mode.dmDisplayFrequency > 1) // 0 and 1 mean the hardware's default
            d.refreshHz = int(mode.dmDisplayFrequency);
    }
    if (withHdr)
        d.hdr = hdrOnPrimary();
#endif
    return d;
}

Disk readDisk(const QString& path)
{
    Disk d;
    d.path = QDir::fromNativeSeparators(path);
    if (path.isEmpty())
        return d;
    const QString existing = existingAncestor(path);
    if (existing.isEmpty())
        return d;
    const QStorageInfo info(existing);
    if (!info.isValid() || !info.isReady())
        return d;
    d.root = QDir::fromNativeSeparators(info.rootPath());
    d.freeBytes = info.bytesAvailable();
#ifdef Q_OS_WIN
    if (d.root.size() >= 2 && d.root.at(1) == QLatin1Char(':') && d.root.at(0).isLetter())
        d.ssd = seekPenaltyFree(d.root.at(0).toUpper());
#endif
    return d;
}

Result read(const HardwareInfo& hw, const Where& where, int limitMs)
{
    using Clock = std::chrono::steady_clock;
    Result r;
    r.gpuName = hw.gpuName;
    r.gpuVendorId = hw.gpuVendorId;
    r.driverVersion = hw.driverVersion;
    r.vramBytes = hw.dedicatedVramBytes;
    r.ramBytes = hw.totalRamBytes;
    r.cpuThreads = QThread::idealThreadCount();

    // every piece starts at once; each is waited for until the same deadline
    Limited<Display> display([] { return readDisplay(); });
    Limited<RamSpeed> ram([] { return readRam(); });
    Limited<Disk> gameDisk([p = where.gameDir] { return readDisk(p); });
    Limited<Disk> cacheDisk([p = where.cacheDir] { return readDisk(p); });
    Limited<Settings> settings([] { return windowsSettings(); });
#ifdef Q_OS_WIN
    Limited<QString> cpu([] { return cpuName(); });
    Limited<int> cores([] { return cpuCores(); });
    Limited<PowerPlan> plan([] { return powerPlan(); });
#endif
    const bool isNvidia = hw.gpuVendorId == 0x10DE;
    std::unique_ptr<Limited<Nvidia>> nv;
    if (isNvidia)
        nv = std::make_unique<Limited<Nvidia>>([] { return nvidia(); });

    const auto deadline = Clock::now() + std::chrono::milliseconds(std::max(1, limitMs));
    r.display = display.get(deadline, {});
    r.ram = ram.get(deadline, {});
    Disk unknownGame;
    unknownGame.path = QDir::fromNativeSeparators(where.gameDir);
    Disk unknownCache;
    unknownCache.path = QDir::fromNativeSeparators(where.cacheDir);
    r.gameDisk = gameDisk.get(deadline, unknownGame);
    r.cacheDisk = cacheDisk.get(deadline, unknownCache);
    const Settings s = settings.get(deadline, {});
    r.gameMode = s.gameMode;
    r.hags = s.hags;
#ifdef Q_OS_WIN
    r.cpuName = cpu.get(deadline, {});
    r.cpuCores = cores.get(deadline, 0);
    const PowerPlan p = plan.get(deadline, {});
    r.powerPlanGuid = p.guid;
    r.powerPlanName = p.name;
#endif
    if (nv) {
        const Nvidia n = nv->get(deadline, {});
        r.nvidiaProfile = n.profile;
        r.nvidiaShaderHeapMiB = n.heapMiB;
    }
    r.scannedAt = QDateTime::currentDateTimeUtc();
    return r;
}

QJsonObject Result::toJson() const
{
    return {
        {QStringLiteral("version"), 1},
        {QStringLiteral("scannedAt"), scannedAt.isValid() ? scannedAt.toUTC().toString(Qt::ISODateWithMs) : QString()},
        {QStringLiteral("gpuName"), gpuName},
        {QStringLiteral("gpuVendorId"), double(gpuVendorId)},
        {QStringLiteral("driverVersion"), driverVersion},
        {QStringLiteral("vramBytes"), double(vramBytes)},
        {QStringLiteral("ramBytes"), double(ramBytes)},
        {QStringLiteral("display"), QJsonObject{{QStringLiteral("width"), display.width},
                                                {QStringLiteral("height"), display.height},
                                                {QStringLiteral("refreshHz"), display.refreshHz},
                                                {QStringLiteral("hdr"), triText(display.hdr)}}},
        {QStringLiteral("cpuName"), cpuName},
        {QStringLiteral("cpuCores"), cpuCores},
        {QStringLiteral("cpuThreads"), cpuThreads},
        {QStringLiteral("ram"), QJsonObject{{QStringLiteral("modules"), ram.modules},
                                            {QStringLiteral("ratedMts"), ram.ratedMts},
                                            {QStringLiteral("configuredMts"), ram.configuredMts}}},
        {QStringLiteral("gameDisk"), diskJson(gameDisk)},
        {QStringLiteral("cacheDisk"), diskJson(cacheDisk)},
        {QStringLiteral("powerPlanGuid"), powerPlanGuid},
        {QStringLiteral("powerPlanName"), powerPlanName},
        {QStringLiteral("gameMode"), triText(gameMode)},
        {QStringLiteral("hags"), triText(hags)},
        {QStringLiteral("nvidiaProfile"), triText(nvidiaProfile)},
        {QStringLiteral("nvidiaShaderHeapMiB"), nvidiaShaderHeapMiB},
    };
}

Result Result::fromJson(const QJsonObject& o)
{
    Result r;
    const QString at = o.value(QStringLiteral("scannedAt")).toString();
    if (!at.isEmpty())
        r.scannedAt = QDateTime::fromString(at, Qt::ISODateWithMs);
    r.gpuName = o.value(QStringLiteral("gpuName")).toString();
    r.gpuVendorId = quint32(o.value(QStringLiteral("gpuVendorId")).toDouble());
    r.driverVersion = o.value(QStringLiteral("driverVersion")).toString();
    r.vramBytes = quint64(o.value(QStringLiteral("vramBytes")).toDouble());
    r.ramBytes = quint64(o.value(QStringLiteral("ramBytes")).toDouble());
    const QJsonObject d = o.value(QStringLiteral("display")).toObject();
    r.display.width = d.value(QStringLiteral("width")).toInt();
    r.display.height = d.value(QStringLiteral("height")).toInt();
    r.display.refreshHz = d.value(QStringLiteral("refreshHz")).toInt();
    r.display.hdr = triFrom(d.value(QStringLiteral("hdr")).toString());
    r.cpuName = o.value(QStringLiteral("cpuName")).toString();
    r.cpuCores = o.value(QStringLiteral("cpuCores")).toInt();
    r.cpuThreads = o.value(QStringLiteral("cpuThreads")).toInt();
    const QJsonObject m = o.value(QStringLiteral("ram")).toObject();
    r.ram.modules = m.value(QStringLiteral("modules")).toInt();
    r.ram.ratedMts = m.value(QStringLiteral("ratedMts")).toInt();
    r.ram.configuredMts = m.value(QStringLiteral("configuredMts")).toInt();
    r.gameDisk = diskFrom(o.value(QStringLiteral("gameDisk")).toObject());
    r.cacheDisk = diskFrom(o.value(QStringLiteral("cacheDisk")).toObject());
    r.powerPlanGuid = o.value(QStringLiteral("powerPlanGuid")).toString();
    r.powerPlanName = o.value(QStringLiteral("powerPlanName")).toString();
    r.gameMode = triFrom(o.value(QStringLiteral("gameMode")).toString());
    r.hags = triFrom(o.value(QStringLiteral("hags")).toString());
    r.nvidiaProfile = triFrom(o.value(QStringLiteral("nvidiaProfile")).toString());
    r.nvidiaShaderHeapMiB = o.value(QStringLiteral("nvidiaShaderHeapMiB")).toInt();
    return r;
}

QString fingerprint(const QString& gpuName, const QString& driverVersion, quint64 ramBytes, const Display& d)
{
    return QStringLiteral("%1|%2|%3|%4x%5@%6")
        .arg(gpuName, driverVersion)
        .arg(ramBytes >> 20)
        .arg(d.width)
        .arg(d.height)
        .arg(d.refreshHz);
}

QString fingerprint(const Result& r)
{
    return fingerprint(r.gpuName, r.driverVersion, r.ramBytes, r.display);
}

QString savedPath(const QString& dataDir)
{
    return QDir(dataDir).filePath(QStringLiteral("pcscan.json"));
}

bool save(const QString& dataDir, const Result& r, QString* error)
{
    QDir().mkpath(dataDir);
    QSaveFile f(savedPath(dataDir));
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(r.toJson()).toJson()) < 0 || !f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

bool load(const QString& dataDir, Result* out)
{
    QFile f(savedPath(dataDir));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.read(1 << 20), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    if (out)
        *out = Result::fromJson(doc.object());
    return true;
}

bool due(bool hasSaved, const QString& savedFingerprint, const QString& currentFingerprint, bool asked)
{
    return asked || !hasSaved || savedFingerprint != currentFingerprint;
}

} // namespace PcScan

PcScanner::PcScanner(const QString& dataDir, QObject* parent)
    : QObject(parent)
    , m_dataDir(dataDir)
{
}

bool PcScanner::start(const HardwareInfo& hw, const PcScan::Where& where, bool asked)
{
    if (m_busy && m_busy())
        return false;
    if (m_scanning) {
        if (!asked)
            return false;
        m_askedNext = true;
        m_nextHw = hw;
        m_nextWhere = where;
        return true;
    }
    m_scanning = true;
    emit started();
    const QPointer<PcScanner> self = this;
    const QString dataDir = m_dataDir;
    QThreadPool::globalInstance()->start([self, dataDir, hw, where, asked] {
        PcScan::Result saved;
        const bool hasSaved = PcScan::load(dataDir, &saved);
        const QString now = PcScan::fingerprint(hw.gpuName, hw.driverVersion, hw.totalRamBytes, PcScan::readDisplay(false));
        PcScan::Result r;
        bool scanned = false;
        if (PcScan::due(hasSaved, hasSaved ? PcScan::fingerprint(saved) : QString(), now, asked)) {
            r = PcScan::read(hw, where);
            PcScan::save(dataDir, r);
            scanned = true;
        } else {
            r = saved;
        }
        QMetaObject::invokeMethod(qApp, [self, r, scanned] {
            if (!self)
                return;
            self->m_scanning = false;
            self->m_result = r;
            self->m_has = true;
            emit self->finished(scanned);
            if (self && self->m_askedNext && !self->m_scanning) {
                self->m_askedNext = false;
                self->start(self->m_nextHw, self->m_nextWhere, true);
            }
        });
    });
    return true;
}
