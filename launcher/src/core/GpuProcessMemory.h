#pragma once

// XSEmu Reloaded, plan 3: the video memory a game holds, from Windows' own counter
// \GPU Process Memory(pid_<pid>*)\Dedicated Usage (PDH, part of Windows; no driver tool). Read by
// EmulatorController's 2 s memory timer while a runner plays, never per frame; the last 15 samples
// go to the session's report, where the classifier asks whether the game was near the card's limit.
// Elsewhere than Windows, and when the counter is not there, every sample is -1 ("unknown").

#include <QList>
#include <QtGlobal>

class GpuProcessMemory {
public:
    static constexpr int kKept = 15;

    explicit GpuProcessMemory(qint64 pid);
    ~GpuProcessMemory();
    GpuProcessMemory(const GpuProcessMemory&) = delete;
    GpuProcessMemory& operator=(const GpuProcessMemory&) = delete;

    // Reads the counter now: the bytes of dedicated video memory the process holds, or -1. Kept.
    qint64 sample();
    // The last samples, oldest first (at most kKept); -1 for one that could not be read.
    QList<qint64> samples() const { return m_samples; }
    qint64 peak() const;
    // How many samples are kept (kKept; the deep diagnosis keeps more, DeepDiagnosis::kVramKept).
    void setKept(int n) { m_kept = qMax(1, n); }

    // Whether any of `samples` reached `share` of `cardBytes` (false with no card size or no samples).
    static bool nearLimit(const QList<qint64>& samples, qint64 cardBytes, double share = 0.95);

private:
    void keep(qint64 v);
    qint64 m_pid;
    void* m_query = nullptr;
    void* m_counter = nullptr;
    QList<qint64> m_samples;
    int m_kept = kKept;
};
