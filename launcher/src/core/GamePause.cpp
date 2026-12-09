#include "GamePause.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHash>

#include <atomic>
#include <exception>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <csignal>
#include <sys/types.h>
#endif

namespace {

// Every process frozen now, by any GamePause of this launcher: what resumeAllNow thaws while the
// launcher fails. Fixed slots and atomics only, so the crash handlers neither allocate nor lock.
constexpr int kSlots = 64;
std::atomic<quintptr> g_slots[kSlots];

int takeSlot(quintptr value)
{
    for (int i = 0; i < kSlots; ++i) {
        quintptr empty = 0;
        if (g_slots[i].compare_exchange_strong(empty, value))
            return i;
    }
    return -1;
}

bool ownPid(qint64 pid)
{
    return pid < 5 || pid == QCoreApplication::applicationPid();
}

#ifdef Q_OS_WIN
using NtProcessCall = LONG(NTAPI*)(HANDLE);
NtProcessCall ntCall(const char* name)
{
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll ? reinterpret_cast<NtProcessCall>(reinterpret_cast<void*>(GetProcAddress(ntdll, name))) : nullptr;
}
NtProcessCall ntSuspend()
{
    static const NtProcessCall f = ntCall("NtSuspendProcess");
    return f;
}
// read once at the first freeze, before any crash could need it
std::atomic<NtProcessCall> g_ntResume{nullptr};

void thaw(quintptr value)
{
    const auto h = reinterpret_cast<HANDLE>(value);
    if (const NtProcessCall resume = g_ntResume.load())
        resume(h);
    CloseHandle(h);
}
#else
void thaw(quintptr value)
{
    ::kill(pid_t(value), SIGCONT);
}
#endif

// the launcher failing: thaw the game before the process goes (its job then ends the run as before)
std::terminate_handler g_previousTerminate = nullptr;
void onTerminate()
{
    GamePause::resumeAllNow();
    if (g_previousTerminate)
        g_previousTerminate();
    std::abort();
}
#ifdef Q_OS_WIN
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;
LONG WINAPI onUnhandled(EXCEPTION_POINTERS* info)
{
    GamePause::resumeAllNow();
    return g_previousFilter ? g_previousFilter(info) : EXCEPTION_CONTINUE_SEARCH;
}
#endif
void installCrashThaw()
{
    static std::atomic<bool> installed{false};
    if (installed.exchange(true))
        return;
    g_previousTerminate = std::set_terminate(onTerminate);
#ifdef Q_OS_WIN
    g_previousFilter = SetUnhandledExceptionFilter(onUnhandled);
#endif
}

class SystemFreezer : public ProcessFreezer {
public:
    ~SystemFreezer() override
    {
        for (auto it = m_slot.cbegin(); it != m_slot.cend(); ++it)
            release(it.value());
    }
    bool suspend(qint64 pid) override
    {
        if (ownPid(pid) || m_slot.contains(pid))
            return false;
#ifdef Q_OS_WIN
        const NtProcessCall suspendCall = ntSuspend();
        if (!g_ntResume.load())
            g_ntResume.store(ntCall("NtResumeProcess"));
        if (!suspendCall || !g_ntResume.load())
            return false;
        // the handle is held until the thaw, so the pid cannot name another process meanwhile
        HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, DWORD(pid));
        if (!h)
            return false;
        installCrashThaw();
        const int slot = takeSlot(reinterpret_cast<quintptr>(h));
        if (slot < 0) {
            CloseHandle(h);
            return false;
        }
        if (suspendCall(h) < 0) {
            g_slots[slot].store(0);
            CloseHandle(h);
            return false;
        }
#else
        installCrashThaw();
        const int slot = takeSlot(quintptr(pid));
        if (slot < 0)
            return false;
        if (::kill(pid_t(pid), SIGSTOP) != 0) {
            g_slots[slot].store(0);
            return false;
        }
#endif
        m_slot.insert(pid, slot);
        return true;
    }
    bool resume(qint64 pid) override
    {
        const auto it = m_slot.constFind(pid);
        if (it == m_slot.cend())
            return false;
        const int slot = it.value();
        m_slot.erase(it);
        return release(slot);
    }

private:
    static bool release(int slot)
    {
        const quintptr value = g_slots[slot].exchange(0);
        if (!value)
            return false; // the crash handler had it
#ifdef Q_OS_WIN
        const auto h = reinterpret_cast<HANDLE>(value);
        const NtProcessCall resume = g_ntResume.load();
        const bool ok = resume && resume(h) >= 0;
        CloseHandle(h);
        return ok;
#else
        return ::kill(pid_t(value), SIGCONT) == 0;
#endif
    }
    QHash<qint64, int> m_slot;
};

} // namespace

std::unique_ptr<ProcessFreezer> systemFreezer()
{
    return std::make_unique<SystemFreezer>();
}

void GamePause::resumeAllNow()
{
    for (auto& slot : g_slots) {
        if (const quintptr value = slot.exchange(0))
            thaw(value);
    }
}

GamePause::GamePause(std::unique_ptr<ProcessFreezer> freezer, Clock clock)
    : m_freezer(std::move(freezer))
    , m_clock(std::move(clock))
{
    if (!m_clock) {
        auto timer = std::make_shared<QElapsedTimer>();
        timer->start();
        m_clock = [timer] { return timer->elapsed(); };
    }
}

GamePause::~GamePause()
{
    resume();
}

GamePause::Result GamePause::pause(const QList<qint64>& pids, qint64 selfPid)
{
    if (paused())
        return Result::AlreadyPaused;
    QList<qint64> done;
    bool any = false;
    for (const qint64 pid : pids) {
        if (pid < 5 || pid == selfPid || done.contains(pid))
            continue;
        any = true;
        if (!m_freezer || !m_freezer->suspend(pid)) {
            for (auto it = done.crbegin(); it != done.crend(); ++it)
                m_freezer->resume(*it);
            return Result::Failed;
        }
        done << pid;
    }
    if (!any)
        return Result::NothingToPause;
    m_frozen = done;
    m_pausedSince = m_clock();
    return Result::Paused;
}

bool GamePause::resume()
{
    if (!paused())
        return true;
    bool ok = true;
    for (auto it = m_frozen.crbegin(); it != m_frozen.crend(); ++it)
        ok = m_freezer->resume(*it) && ok;
    m_frozen.clear();
    m_pausedTotal += qMax<qint64>(0, m_clock() - m_pausedSince);
    m_pausedSince = -1;
    return ok;
}

void GamePause::reset()
{
    resume();
    m_pausedTotal = 0;
}

qint64 GamePause::currentPauseMs() const
{
    return paused() ? qMax<qint64>(0, m_clock() - m_pausedSince) : 0;
}

qint64 GamePause::pausedMs() const
{
    return m_pausedTotal + currentPauseMs();
}
