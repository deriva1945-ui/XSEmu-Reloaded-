#include "GpuProcessMemory.h"

#ifdef Q_OS_WIN
#include <QVarLengthArray>
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <string>
#endif

GpuProcessMemory::GpuProcessMemory(qint64 pid) : m_pid(pid)
{
#ifdef Q_OS_WIN
    if (pid <= 0)
        return;
    PDH_HQUERY query = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS)
        return;
    // one instance per adapter the process uses ("pid_1234_luid_..._phys_0"): summed in sample()
    const std::wstring path = L"\\GPU Process Memory(pid_" + std::to_wstring(pid) + L"_*)\\Dedicated Usage";
    PDH_HCOUNTER counter = nullptr;
    if (PdhAddEnglishCounterW(query, path.c_str(), 0, &counter) != ERROR_SUCCESS) {
        PdhCloseQuery(query);
        return;
    }
    m_query = query;
    m_counter = counter;
#endif
}

GpuProcessMemory::~GpuProcessMemory()
{
#ifdef Q_OS_WIN
    if (m_query)
        PdhCloseQuery(static_cast<PDH_HQUERY>(m_query));
#endif
}

void GpuProcessMemory::keep(qint64 v)
{
    m_samples.append(v);
    while (m_samples.size() > m_kept)
        m_samples.removeFirst();
}

qint64 GpuProcessMemory::sample()
{
    qint64 bytes = -1;
#ifdef Q_OS_WIN
    if (m_query && PdhCollectQueryData(static_cast<PDH_HQUERY>(m_query)) == ERROR_SUCCESS) {
        DWORD size = 0;
        DWORD count = 0;
        PDH_STATUS s = PdhGetFormattedCounterArrayW(static_cast<PDH_HCOUNTER>(m_counter), PDH_FMT_LARGE, &size, &count, nullptr);
        if (s == PDH_MORE_DATA && size > 0) {
            QVarLengthArray<char, 1024> buffer(static_cast<qsizetype>(size));
            auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
            if (PdhGetFormattedCounterArrayW(static_cast<PDH_HCOUNTER>(m_counter), PDH_FMT_LARGE, &size, &count, items) == ERROR_SUCCESS) {
                bytes = 0;
                for (DWORD i = 0; i < count; ++i) {
                    if (items[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || items[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA)
                        bytes += items[i].FmtValue.largeValue;
                }
            }
        } else if (s == ERROR_SUCCESS || s == PDH_NO_DATA) {
            bytes = 0; // the counter is there, the process holds no video memory (yet)
        }
    }
#endif
    keep(bytes);
    return bytes;
}

qint64 GpuProcessMemory::peak() const
{
    qint64 p = -1;
    for (qint64 v : m_samples)
        p = qMax(p, v);
    return p;
}

bool GpuProcessMemory::nearLimit(const QList<qint64>& samples, qint64 cardBytes, double share)
{
    if (cardBytes <= 0)
        return false;
    for (qint64 v : samples) {
        if (v >= 0 && static_cast<double>(v) >= share * static_cast<double>(cardBytes))
            return true;
    }
    return false;
}
