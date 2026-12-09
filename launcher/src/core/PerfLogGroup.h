#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

#include "core/RunnerSetup.h"

// XSEmu Reloaded, plan 6: Windows' "Performance Log Users" group (BUILTIN, S-1-5-32-559), whose members
// may read the system's performance events: the deep diagnosis needs it to see how the game's frames
// reach the screen (PresentWatch). Being in it is permanent and lets that Windows account read the
// system's performance data, so the launcher only ever adds the player after they agreed, through
// Windows' own administrator prompt, and the change goes in the change log with its way back.
//
// The change runs as "<launcher> --perf-log-group add|remove <SID>": the player's SID is passed, as the
// administrator Windows asks for may be another account. Its exit codes:
//   check: 0 in the group, 4 not in it, 3 not applicable here
//   add/remove: 0 done, 1 failed, 2 needs administrator, 3 not applicable here
// The group takes effect at the account's next sign-in: until then the group lists the player but the
// running session cannot read the events yet (Membership::Pending).
namespace PerfLogGroup {

constexpr const char* kCommand = "--perf-log-group";
constexpr const char* kSid = "S-1-5-32-559";

enum class Membership {
    Unknown, // not on Windows, or Windows did not answer
    No,      // not in the group
    Pending, // in the group, effective at the next sign-in
    Yes      // in the group, and this session has it
};

// The player's own Windows account SID ("S-1-5-21-…"); empty when not known.
QString currentUserSid();
// The group's name in Windows' language ("Performance Log Users", "Usuarios del registro de rendimiento").
QString groupName();
// Where the player stands now. Reads only.
Membership membership();
// Whether this launcher may start a performance event session now: an administrator running elevated, or
// a member whose sign-in already has the group.
bool canTrace();

// What "--perf-log-group <verb> <sid>" does (main.cpp); returns its exit code.
int runCommand(const QString& verb, const QString& sid);
// The pure part of runCommand: Windows' answer (a NET_API_STATUS) to an add or a remove, as an exit code.
int exitCodeFor(bool add, unsigned long status);

// Adds the player (add) or takes them out (!add) through the elevator, which asks Windows' prompt.
// done(ok, error) on context's thread. program is the launcher's own executable.
void change(RunnerSetup::Elevator& elevator, const QString& program, bool add, const QString& sid, QObject* context,
            std::function<void(bool ok, const QString& error)> done);

} // namespace PerfLogGroup
