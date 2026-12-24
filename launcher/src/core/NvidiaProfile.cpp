#include "NvidiaProfile.h"
#include "TranslatedMenu.h"

// XSEmu Reloaded (2026-12-07). See NvidiaProfile.h. NVAPI's headers (MIT, NVIDIA) are vendored in
// launcher/third_party/nvapi; no NVIDIA library is linked: nvapi64.dll comes with the driver.

#include <QTextStream>

#ifdef Q_OS_WIN
#include <windows.h>
#include <nvapi.h>
#endif

#include <cstring>
#include <memory>

namespace NvidiaProfile {

QStringList executables()
{
    return {QStringLiteral("game_scarlett_master.exe"), QStringLiteral("larp.exe"), QStringLiteral("vodka.exe"),
            QString::fromLatin1(TranslatedMenu::kProgram)};
}

int exitCode(Outcome outcome)
{
    switch (outcome) {
    case Outcome::Done: return 0;
    case Outcome::Failed: return 1;
    case Outcome::NeedsAdmin: return 2;
    case Outcome::NotNvidia: return 3;
    case Outcome::NotDone: return 4;
    }
    return 1;
}

#ifndef Q_OS_WIN

Status query() { return {Outcome::NotNvidia, QStringLiteral("NVIDIA driver profiles are only written on Windows."), {}, false}; }
Result apply() { return {Outcome::NotNvidia, QStringLiteral("NVIDIA driver profiles are only written on Windows."), {}}; }
Result remove() { return apply(); }

#else

namespace {

// nvapi_interface.h's ids (NVIDIA/nvapi at 51e5aae, 2026-11-10).
enum : quint32 {
    kInitialize = 0x0150E828,
    kUnload = 0xD22BDD7E,
    kGetErrorMessage = 0x6C2D048C,
    kCreateSession = 0x0694D52E,
    kDestroySession = 0xDAD9CFF8,
    kLoadSettings = 0x375DBD6B,
    kSaveSettings = 0xFCBC7E14,
    kCreateProfile = 0xCC176068,
    kDeleteProfile = 0x17093206,
    kGetProfileInfo = 0x61CD6FD6,
    kFindProfileByName = 0x7E4A9A0B,
    kCreateApplication = 0x4347A9DE,
    kFindApplicationByName = 0xEEE566B2,
    kSetSetting = 0x577DD202,
    kGetSetting = 0x73BF8338,
};

// Version 1 of the application struct: every driver with DRS takes it, and we fill none of the later
// fields (launcher, file in folder, command line).
using App = NVDRS_APPLICATION_V1;
constexpr NvU32 kAppVersion = NVDRS_APPLICATION_VER_V1;

using QueryInterface = void*(__cdecl*)(NvU32);
using FnVoid = NvAPI_Status(__cdecl*)();
using FnErr = NvAPI_Status(__cdecl*)(NvAPI_Status, NvAPI_ShortString);
using FnSessionOut = NvAPI_Status(__cdecl*)(NvDRSSessionHandle*);
using FnSession = NvAPI_Status(__cdecl*)(NvDRSSessionHandle);
using FnCreateProfile = NvAPI_Status(__cdecl*)(NvDRSSessionHandle, NVDRS_PROFILE*, NvDRSProfileHandle*);
using FnProfile = NvAPI_Status(__cdecl*)(NvDRSSessionHandle, NvDRSProfileHandle);
using FnProfileInfo = NvAPI_Status(__cdecl*)(NvDRSSessionHandle, NvDRSProfileHandle, NVDRS_PROFILE*);
using FnFindProfile = NvAPI_Status(__cdecl*)(NvDRSSessionHandle, NvAPI_UnicodeString, NvDRSProfileHandle*);
using FnCreateApp = NvAPI_Status(__cdecl*)(NvDRSSessionHandle, NvDRSProfileHandle, App*);
using FnFindApp = NvAPI_Status(__cdecl*)(NvDRSSessionHandle, NvAPI_UnicodeString, NvDRSProfileHandle*, App*);
using FnSetSetting = NvAPI_Status(__cdecl*)(NvDRSSessionHandle, NvDRSProfileHandle, NVDRS_SETTING*);
using FnGetSetting = NvAPI_Status(__cdecl*)(NvDRSSessionHandle, NvDRSProfileHandle, NvU32, NVDRS_SETTING*);

void toUnicode(const QString& text, NvAPI_UnicodeString out)
{
    std::memset(out, 0, sizeof(NvAPI_UnicodeString));
    const int n = qMin<int>(text.size(), NVAPI_UNICODE_STRING_MAX - 1);
    std::memcpy(out, text.utf16(), size_t(n) * sizeof(NvU16));
}

QString fromUnicode(const NvAPI_UnicodeString in)
{
    int n = 0;
    while (n < NVAPI_UNICODE_STRING_MAX && in[n] != 0)
        ++n;
    return QString::fromUtf16(reinterpret_cast<const char16_t*>(in), n);
}

// One loaded nvapi64.dll and one DRS session; everything is released in the destructor.
class Drs {
public:
    Drs() = default;
    Drs(const Drs&) = delete;
    Drs& operator=(const Drs&) = delete;
    ~Drs()
    {
        if (m_session && destroySession)
            destroySession(m_session);
        if (m_initialized && unload)
            unload();
        if (m_module)
            FreeLibrary(m_module);
    }

    // NotNvidia when there is no NVIDIA driver or GPU; Failed with message otherwise.
    Outcome open(QString* message)
    {
        // LOAD_LIBRARY_SEARCH_SYSTEM32: only the driver's copy in System32, never one beside the launcher.
        m_module = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!m_module) {
            *message = QStringLiteral("No NVIDIA driver on this PC (nvapi64.dll is not installed).");
            return Outcome::NotNvidia;
        }
        auto query = reinterpret_cast<QueryInterface>(GetProcAddress(m_module, "nvapi_QueryInterface"));
        if (!query) {
            *message = QStringLiteral("nvapi64.dll has no nvapi_QueryInterface.");
            return Outcome::Failed;
        }
        const auto get = [query](quint32 id) { return query(id); };
        auto initialize = reinterpret_cast<FnVoid>(get(kInitialize));
        unload = reinterpret_cast<FnVoid>(get(kUnload));
        errorMessage = reinterpret_cast<FnErr>(get(kGetErrorMessage));
        auto createSession = reinterpret_cast<FnSessionOut>(get(kCreateSession));
        destroySession = reinterpret_cast<FnSession>(get(kDestroySession));
        auto loadSettings = reinterpret_cast<FnSession>(get(kLoadSettings));
        saveSettings = reinterpret_cast<FnSession>(get(kSaveSettings));
        createProfile = reinterpret_cast<FnCreateProfile>(get(kCreateProfile));
        deleteProfile = reinterpret_cast<FnProfile>(get(kDeleteProfile));
        profileInfo = reinterpret_cast<FnProfileInfo>(get(kGetProfileInfo));
        findProfile = reinterpret_cast<FnFindProfile>(get(kFindProfileByName));
        createApp = reinterpret_cast<FnCreateApp>(get(kCreateApplication));
        findApp = reinterpret_cast<FnFindApp>(get(kFindApplicationByName));
        setSetting = reinterpret_cast<FnSetSetting>(get(kSetSetting));
        getSetting = reinterpret_cast<FnGetSetting>(get(kGetSetting));
        if (!initialize || !unload || !createSession || !destroySession || !loadSettings || !saveSettings || !createProfile
            || !deleteProfile || !profileInfo || !findProfile || !createApp || !findApp || !setSetting || !getSetting) {
            *message = QStringLiteral("This NVIDIA driver does not offer the driver settings API (NvAPI_DRS).");
            return Outcome::Failed;
        }
        NvAPI_Status s = initialize();
        if (s == NVAPI_NVIDIA_DEVICE_NOT_FOUND || s == NVAPI_LIBRARY_NOT_FOUND) {
            *message = QStringLiteral("No NVIDIA GPU on this PC.");
            return Outcome::NotNvidia;
        }
        if (s != NVAPI_OK) {
            *message = describe("NvAPI_Initialize", s);
            return Outcome::Failed;
        }
        m_initialized = true;
        if ((s = createSession(&m_session)) != NVAPI_OK) {
            m_session = nullptr;
            *message = describe("NvAPI_DRS_CreateSession", s);
            return Outcome::Failed;
        }
        if ((s = loadSettings(m_session)) != NVAPI_OK) {
            *message = describe("NvAPI_DRS_LoadSettings", s);
            return Outcome::Failed;
        }
        return Outcome::Done;
    }

    QString describe(const char* call, NvAPI_Status status) const
    {
        NvAPI_ShortString text{};
        if (errorMessage)
            errorMessage(status, text);
        const QString words = QString::fromLatin1(text).trimmed();
        return QStringLiteral("%1 failed: %2 (%3)").arg(QLatin1String(call), words.isEmpty() ? QStringLiteral("error") : words).arg(int(status));
    }

    NvDRSSessionHandle session() const { return m_session; }

    QString profileName(NvDRSProfileHandle profile) const
    {
        NVDRS_PROFILE info{};
        info.version = NVDRS_PROFILE_VER;
        if (profileInfo(m_session, profile, &info) != NVAPI_OK)
            return QStringLiteral("(unnamed profile)");
        return fromUnicode(info.profileName);
    }

    // The profile an application belongs to; nullptr when none.
    NvDRSProfileHandle profileOf(const QString& exe, NvAPI_Status* status) const
    {
        NvAPI_UnicodeString name;
        toUnicode(exe, name);
        auto app = std::make_unique<App>();
        std::memset(app.get(), 0, sizeof(App));
        app->version = kAppVersion;
        NvDRSProfileHandle profile = nullptr;
        *status = findApp(m_session, name, &profile, app.get());
        return *status == NVAPI_OK ? profile : nullptr;
    }

    NvDRSProfileHandle profileNamed(const QString& wanted, NvAPI_Status* status) const
    {
        NvAPI_UnicodeString name;
        toUnicode(wanted, name);
        NvDRSProfileHandle profile = nullptr;
        *status = findProfile(m_session, name, &profile);
        return *status == NVAPI_OK ? profile : nullptr;
    }

    // The setting's DWORD in the profile; false when the profile does not set it.
    bool value(NvDRSProfileHandle profile, quint32* out) const
    {
        auto setting = std::make_unique<NVDRS_SETTING>();
        std::memset(setting.get(), 0, sizeof(NVDRS_SETTING));
        setting->version = NVDRS_SETTING_VER;
        if (getSetting(m_session, profile, kSettingId, setting.get()) != NVAPI_OK)
            return false;
        if (setting->settingType != NVDRS_DWORD_TYPE)
            return false;
        // a value the profile inherits from the global profile is not this profile's own setting
        if (setting->settingLocation != NVDRS_CURRENT_PROFILE_LOCATION)
            return false;
        *out = setting->u32CurrentValue;
        return true;
    }

    NvAPI_Status write(NvDRSProfileHandle profile, quint32 v) const
    {
        auto setting = std::make_unique<NVDRS_SETTING>();
        std::memset(setting.get(), 0, sizeof(NVDRS_SETTING));
        setting->version = NVDRS_SETTING_VER;
        setting->settingId = kSettingId;
        setting->settingType = NVDRS_DWORD_TYPE;
        setting->u32CurrentValue = v;
        return setSetting(m_session, profile, setting.get());
    }

    NvAPI_Status addApp(NvDRSProfileHandle profile, const QString& exe) const
    {
        auto app = std::make_unique<App>();
        std::memset(app.get(), 0, sizeof(App));
        app->version = kAppVersion;
        toUnicode(exe, app->appName);
        toUnicode(exe, app->userFriendlyName);
        return createApp(m_session, profile, app.get());
    }

    NvAPI_Status newProfile(const QString& wanted, NvDRSProfileHandle* out) const
    {
        NVDRS_PROFILE info{};
        info.version = NVDRS_PROFILE_VER;
        toUnicode(wanted, info.profileName);
        return createProfile(m_session, &info, out);
    }

    FnSession saveSettings = nullptr;
    FnProfile deleteProfile = nullptr;

private:
    HMODULE m_module = nullptr;
    bool m_initialized = false;
    NvDRSSessionHandle m_session = nullptr;
    FnVoid unload = nullptr;
    FnErr errorMessage = nullptr;
    FnSession destroySession = nullptr;
    FnCreateProfile createProfile = nullptr;
    FnProfileInfo profileInfo = nullptr;
    FnFindProfile findProfile = nullptr;
    FnCreateApp createApp = nullptr;
    FnFindApp findApp = nullptr;
    FnSetSetting setSetting = nullptr;
    FnGetSetting getSetting = nullptr;
};

QString hex(quint32 v) { return QStringLiteral("0x%1").arg(v, 8, 16, QLatin1Char('0')).toUpper().replace(QLatin1String("0X"), QLatin1String("0x")); }

Outcome failureOf(NvAPI_Status s) { return s == NVAPI_INVALID_USER_PRIVILEGE ? Outcome::NeedsAdmin : Outcome::Failed; }

}

Status query()
{
    Status st;
    Drs drs;
    const Outcome opened = drs.open(&st.message);
    if (opened != Outcome::Done) {
        st.outcome = opened;
        return st;
    }
    NvAPI_Status s = NVAPI_OK;
    st.ourProfile = drs.profileNamed(QString::fromLatin1(kProfileName), &s) != nullptr;
    bool all = true;
    QStringList missing;
    for (const QString& exe : executables()) {
        // written with the others, but asked for only while a runner has it (TranslatedMenu.h)
        if (exe == QLatin1String(TranslatedMenu::kProgram) && !TranslatedMenu::placed())
            continue;
        AppState app;
        app.exe = exe;
        if (NvDRSProfileHandle p = drs.profileOf(exe, &s)) {
            app.profile = drs.profileName(p);
            app.hasSetting = drs.value(p, &app.value);
        } else if (s != NVAPI_EXECUTABLE_NOT_FOUND && s != NVAPI_PROFILE_NOT_FOUND) {
            st.outcome = Outcome::Failed;
            st.message = drs.describe("NvAPI_DRS_FindApplicationByName", s);
            return st;
        }
        if (!app.ok()) {
            all = false;
            missing << exe;
        }
        st.apps << app;
    }
    st.outcome = all ? Outcome::Done : Outcome::NotDone;
    st.message = all ? QStringLiteral("Set: %1 = %2 for %3.").arg(hex(kSettingId), hex(kValue), executables().join(QStringLiteral(", ")))
                     : QStringLiteral("Not set for %1.").arg(missing.join(QStringLiteral(", ")));
    return st;
}

Result apply()
{
    Result r;
    Drs drs;
    const Outcome opened = drs.open(&r.message);
    if (opened != Outcome::Done) {
        r.outcome = opened;
        return r;
    }
    const QString ourName = QString::fromLatin1(kProfileName);
    NvAPI_Status s = NVAPI_OK;
    NvDRSProfileHandle ours = drs.profileNamed(ourName, &s);
    const auto ensureOurs = [&]() -> bool {
        if (ours)
            return true;
        s = drs.newProfile(ourName, &ours);
        if (s != NVAPI_OK) {
            ours = nullptr;
            r.outcome = failureOf(s);
            r.message = drs.describe("NvAPI_DRS_CreateProfile", s);
            return false;
        }
        r.changes << QStringLiteral("Created profile \"%1\"").arg(ourName);
        return true;
    };
    const auto raise = [&](NvDRSProfileHandle profile, const QString& name) -> bool {
        quint32 current = 0;
        if (drs.value(profile, &current) && current >= kValue)
            return true; // never lower a larger heap the player chose
        s = drs.write(profile, kValue);
        if (s != NVAPI_OK) {
            r.outcome = failureOf(s);
            r.message = drs.describe("NvAPI_DRS_SetSetting", s);
            return false;
        }
        r.changes << QStringLiteral("Set %1 = %2 in profile \"%3\"").arg(hex(kSettingId), hex(kValue), name);
        return true;
    };

    for (const QString& exe : executables()) {
        NvDRSProfileHandle p = drs.profileOf(exe, &s);
        if (p) {
            if (!raise(p, drs.profileName(p)))
                return r;
            continue;
        }
        if (s != NVAPI_EXECUTABLE_NOT_FOUND && s != NVAPI_PROFILE_NOT_FOUND) {
            r.outcome = failureOf(s);
            r.message = drs.describe("NvAPI_DRS_FindApplicationByName", s);
            return r;
        }
        if (!ensureOurs())
            return r;
        s = drs.addApp(ours, exe);
        if (s != NVAPI_OK) {
            r.outcome = failureOf(s);
            r.message = drs.describe("NvAPI_DRS_CreateApplication", s);
            return r;
        }
        r.changes << QStringLiteral("Added %1 to profile \"%2\"").arg(exe, ourName);
    }
    if (ours && !raise(ours, ourName))
        return r;
    if (r.changes.isEmpty()) {
        r.outcome = Outcome::Done;
        r.message = QStringLiteral("Already set; nothing changed.");
        return r;
    }
    s = drs.saveSettings(drs.session());
    if (s != NVAPI_OK) {
        r.outcome = failureOf(s);
        r.message = drs.describe("NvAPI_DRS_SaveSettings", s);
        r.changes.clear(); // nothing was saved
        return r;
    }
    r.outcome = Outcome::Done;
    r.message = r.changes.join(QStringLiteral("; ")) + QLatin1Char('.');
    return r;
}

Result remove()
{
    Result r;
    Drs drs;
    const Outcome opened = drs.open(&r.message);
    if (opened != Outcome::Done) {
        r.outcome = opened;
        return r;
    }
    const QString ourName = QString::fromLatin1(kProfileName);
    NvAPI_Status s = NVAPI_OK;
    NvDRSProfileHandle ours = drs.profileNamed(ourName, &s);
    if (!ours) {
        r.outcome = Outcome::Done;
        r.message = QStringLiteral("There is no profile \"%1\"; nothing to remove.").arg(ourName);
        return r;
    }
    if ((s = drs.deleteProfile(drs.session(), ours)) != NVAPI_OK || (s = drs.saveSettings(drs.session())) != NVAPI_OK) {
        r.outcome = failureOf(s);
        r.message = drs.describe("NvAPI_DRS_DeleteProfile", s);
        return r;
    }
    r.outcome = Outcome::Done;
    r.changes << QStringLiteral("Deleted profile \"%1\"").arg(ourName);
    r.message = r.changes.first() + QLatin1Char('.');
    return r;
}

#endif

int runCommand(const QString& verb)
{
    QTextStream out(stdout);
    Outcome outcome = Outcome::Failed;
    QString line;
    if (verb == QLatin1String("check")) {
        const Status st = query();
        outcome = st.outcome;
        line = st.message;
    } else if (verb == QLatin1String("apply")) {
        const Result r = apply();
        outcome = r.outcome;
        line = r.message;
    } else if (verb == QLatin1String("remove")) {
        const Result r = remove();
        outcome = r.outcome;
        line = r.message;
    } else {
        line = QStringLiteral("usage: %1 check|apply|remove").arg(QLatin1String(kCommand));
    }
    out << line << Qt::endl;
    return exitCode(outcome);
}

}
