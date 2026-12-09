#include "core/PerfLogGroup.h"
#include "core/Language.h"

#include <QPointer>

#ifdef Q_OS_WIN
#include <windows.h>
#include <lm.h>
#include <sddl.h>
#include <vector>
#endif

namespace PerfLogGroup {

#ifdef Q_OS_WIN
namespace {

struct LocalSid {
    PSID sid = nullptr;
    explicit LocalSid(const QString& text)
    {
        if (!ConvertStringSidToSidW(reinterpret_cast<LPCWSTR>(text.utf16()), &sid))
            sid = nullptr;
    }
    ~LocalSid()
    {
        if (sid)
            LocalFree(sid);
    }
    LocalSid(const LocalSid&) = delete;
    LocalSid& operator=(const LocalSid&) = delete;
};

QString sidText(PSID sid)
{
    LPWSTR text = nullptr;
    if (!sid || !ConvertSidToStringSidW(sid, &text))
        return {};
    const QString out = QString::fromWCharArray(text);
    LocalFree(text);
    return out;
}

// Whether the group lists this SID, as the account database says (not this sign-in). -1: not known.
int listed(const QString& sid)
{
    const QString group = groupName();
    if (group.isEmpty() || sid.isEmpty())
        return -1;
    LPBYTE buf = nullptr;
    DWORD read = 0, total = 0;
    DWORD_PTR resume = 0;
    int found = 0;
    NET_API_STATUS status;
    do {
        status = NetLocalGroupGetMembers(nullptr, reinterpret_cast<LPCWSTR>(group.utf16()), 0, &buf, MAX_PREFERRED_LENGTH, &read, &total, &resume);
        if (status != NERR_Success && status != ERROR_MORE_DATA)
            return -1;
        const auto* members = reinterpret_cast<LOCALGROUP_MEMBERS_INFO_0*>(buf);
        for (DWORD i = 0; i < read; ++i) {
            if (sidText(members[i].lgrmi0_sid).compare(sid, Qt::CaseInsensitive) == 0)
                found = 1;
        }
        NetApiBufferFree(buf);
        buf = nullptr;
    } while (status == ERROR_MORE_DATA && !found);
    return found;
}

bool tokenHasGroup()
{
    LocalSid group(QString::fromLatin1(kSid));
    BOOL member = FALSE;
    return group.sid && CheckTokenMembership(nullptr, group.sid, &member) && member;
}

bool elevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    TOKEN_ELEVATION e{};
    DWORD size = 0;
    const bool yes = GetTokenInformation(token, TokenElevation, &e, sizeof(e), &size) && e.TokenIsElevated;
    CloseHandle(token);
    return yes;
}

} // namespace

QString currentUserSid()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return {};
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buf(size ? size : 1);
    QString out;
    if (size && GetTokenInformation(token, TokenUser, buf.data(), size, &size))
        out = sidText(reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid);
    CloseHandle(token);
    return out;
}

QString groupName()
{
    LocalSid group(QString::fromLatin1(kSid));
    if (!group.sid)
        return {};
    wchar_t name[256];
    wchar_t domain[256];
    DWORD nameSize = 256, domainSize = 256;
    SID_NAME_USE use;
    if (!LookupAccountSidW(nullptr, group.sid, name, &nameSize, domain, &domainSize, &use))
        return {};
    return QString::fromWCharArray(name, int(nameSize));
}

Membership membership()
{
    if (tokenHasGroup())
        return Membership::Yes;
    const int inList = listed(currentUserSid());
    return inList < 0 ? Membership::Unknown : inList ? Membership::Pending : Membership::No;
}

bool canTrace()
{
    return elevated() || tokenHasGroup();
}

int runCommand(const QString& verb, const QString& sid)
{
    const QString group = groupName();
    LocalSid who(sid);
    if (group.isEmpty() || !who.sid)
        return 1;
    if (verb == QLatin1String("check")) {
        const int inList = listed(sid);
        return inList < 0 ? 1 : inList ? 0 : 4;
    }
    const bool add = verb == QLatin1String("add");
    if (!add && verb != QLatin1String("remove"))
        return 1;
    LOCALGROUP_MEMBERS_INFO_0 member{};
    member.lgrmi0_sid = who.sid;
    const NET_API_STATUS status = add ? NetLocalGroupAddMembers(nullptr, reinterpret_cast<LPCWSTR>(group.utf16()), 0, reinterpret_cast<LPBYTE>(&member), 1)
                                      : NetLocalGroupDelMembers(nullptr, reinterpret_cast<LPCWSTR>(group.utf16()), 0, reinterpret_cast<LPBYTE>(&member), 1);
    return exitCodeFor(add, status);
}
#else
QString currentUserSid() { return {}; }
QString groupName() { return {}; }
Membership membership() { return Membership::Unknown; }
bool canTrace() { return false; }
int runCommand(const QString&, const QString&) { return 3; }
#endif

int exitCodeFor(bool add, unsigned long status)
{
    constexpr unsigned long kSuccess = 0;            // NERR_Success
    constexpr unsigned long kAccessDenied = 5;       // ERROR_ACCESS_DENIED
    constexpr unsigned long kNotInGroup = 1377;      // ERROR_MEMBER_NOT_IN_ALIAS
    constexpr unsigned long kAlreadyInGroup = 1378;  // ERROR_MEMBER_IN_ALIAS
    if (status == kSuccess || (add && status == kAlreadyInGroup) || (!add && status == kNotInGroup))
        return 0;
    if (status == kAccessDenied)
        return 2;
    return 1;
}

void change(RunnerSetup::Elevator& elevator, const QString& program, bool add, const QString& sid, QObject* context,
            std::function<void(bool, const QString&)> done)
{
    if (sid.isEmpty()) {
        done(false, XT("Windows did not say which account this is."));
        return;
    }
    const QStringList args{QString::fromLatin1(kCommand), add ? QStringLiteral("add") : QStringLiteral("remove"), sid};
    QPointer<QObject> ctx(context);
    elevator.run(program, args, QString(), context, [done, ctx](int code, const QString& error) {
        if (!ctx)
            return;
        if (!error.isEmpty())
            done(false, error);
        else if (code == 0)
            done(true, QString());
        else if (code == 2)
            done(false, XT("Windows refused the change: it needs an administrator account."));
        else
            done(false, XT("Windows could not change the group (code %1).").arg(code));
    });
}

} // namespace PerfLogGroup
