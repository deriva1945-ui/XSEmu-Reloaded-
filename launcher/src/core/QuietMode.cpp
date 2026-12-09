#include "QuietMode.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace QuietMode {
namespace {
bool g_active = false;
bool g_inFront = true;
#ifdef Q_OS_WIN
DWORD g_priority = NORMAL_PRIORITY_CLASS;

void setEfficiency(bool on)
{
    // EcoQoS: Windows may run the launcher's threads on efficient cores at a lower clock
    PROCESS_POWER_THROTTLING_STATE state{};
    state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    state.StateMask = on ? PROCESS_POWER_THROTTLING_EXECUTION_SPEED : 0;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state));
}
#endif
} // namespace

void enter()
{
    if (g_active)
        return;
    g_active = true;
#ifdef Q_OS_WIN
    const HANDLE self = GetCurrentProcess();
    const DWORD now = GetPriorityClass(self);
    g_priority = now ? now : NORMAL_PRIORITY_CLASS;
    SetPriorityClass(self, BELOW_NORMAL_PRIORITY_CLASS);
    setEfficiency(true);
    // the pages the player will not look at until the game ends go to the page file first
    SetProcessWorkingSetSize(self, static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
#endif
    emit notifier()->changed(true);
}

void leave()
{
    if (!g_active)
        return;
    g_active = false;
#ifdef Q_OS_WIN
    setEfficiency(false);
    SetPriorityClass(GetCurrentProcess(), g_priority);
#endif
    emit notifier()->changed(false);
}

bool active()
{
    return g_active;
}

Notifier* notifier()
{
    static Notifier n;
    return &n;
}

bool inFront()
{
    return g_inFront;
}

void setInFront(bool inFront)
{
    if (g_inFront == inFront)
        return;
    g_inFront = inFront;
    emit notifier()->inFrontChanged(inFront);
}

} // namespace QuietMode
