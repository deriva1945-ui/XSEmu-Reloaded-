#include "Toolchains.h"

#include "Paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QPointer>
#include <QProcessEnvironment>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>

namespace {

// How long one tool gets to say what it is: these are --version answers, not builds.
constexpr int kProbeTimeoutMs = 20000;

QString toolName(const QString& tool)
{
    if (tool == QLatin1String("rust"))
        return QStringLiteral("Rust");
    if (tool == QLatin1String("msvc"))
        return QStringLiteral("the Visual Studio C++ build tools");
    if (tool == QLatin1String("git"))
        return QStringLiteral("Git");
    if (tool == QLatin1String("cmake"))
        return QStringLiteral("CMake");
    if (tool == QLatin1String("ninja"))
        return QStringLiteral("Ninja");
    return tool;
}

// What each tool's official page is, for the notice's links.
QString toolUrl(const QString& tool)
{
    if (tool == QLatin1String("rust"))
        return QStringLiteral("https://rustup.rs");
    if (tool == QLatin1String("msvc"))
        return QStringLiteral("https://visualstudio.microsoft.com/visual-cpp-build-tools/");
    if (tool == QLatin1String("git"))
        return QStringLiteral("https://git-scm.com/downloads");
    if (tool == QLatin1String("cmake"))
        return QStringLiteral("https://cmake.org/download/");
    if (tool == QLatin1String("ninja"))
        return QStringLiteral("https://github.com/ninja-build/ninja/releases");
    return {};
}

// "the Visual Studio C++ build tools" is plural, everything else the notice names is singular, so a
// verb that follows a tool name agrees with it.
bool pluralTool(const QString& tool) { return tool == QLatin1String("msvc"); }

QString sentenceCase(QString s)
{
    if (!s.isEmpty())
        s[0] = s.at(0).toUpper();
    return s;
}

// The tools the launcher installs on the way to a build (RunnerInstall.cpp): Git and the C++ build
// tools through winget, Rust through rustup-init. Everything else has to be on the PC already.
bool theLauncherCanInstall(const QString& tool) { return tool == QLatin1String("rust") || tool == QLatin1String("msvc") || tool == QLatin1String("git"); }

QString rustStateDetail(const ProbeRun& cargo, const ProbeRun& rustc)
{
    const QString all = cargo.out + cargo.err + rustc.out + rustc.err;
    if (all.contains(QLatin1String("rustup default"), Qt::CaseInsensitive) || all.contains(QLatin1String("no default"), Qt::CaseInsensitive)
        || all.contains(QLatin1String("could not choose a version of cargo"), Qt::CaseInsensitive))
        return QStringLiteral("rustup is installed but no Rust toolchain is set as the default");
    return {};
}

} // namespace

const ToolCheck* ToolchainReport::find(const QString& tool) const
{
    for (const ToolCheck& t : tools) {
        if (t.tool == tool)
            return &t;
    }
    return nullptr;
}

bool ToolchainReport::ready(const QString& tool) const
{
    const ToolCheck* t = find(tool);
    return !t || t->state == ToolCheck::State::Ready;
}

ToolchainReport probeToolchains(const QList<QString>& needed, const ProbeMachine& machine)
{
    ToolchainReport r;
    r.checked = true;
    r.at = QDateTime::currentDateTimeUtc();
    r.winget = machine.hasWinget && machine.hasWinget();
    const auto run = [&machine](const QString& program, const QStringList& args) {
        if (!machine.run)
            return ProbeRun{};
        return machine.run(program, args);
    };
    const auto check = [&r](const QString& tool) { return r.find(tool) != nullptr; };
    for (const QString& tool : needed) {
        if (tool.isEmpty() || check(tool))
            continue;
        ToolCheck c;
        c.tool = tool;
        c.name = toolName(tool);
        if (tool == QLatin1String("rust")) {
            if (machine.managedRust) {
                c.state = ToolCheck::State::Ready;
                c.detail = QStringLiteral("the launcher's own Rust is set up");
            } else {
                const ProbeRun cargo = run(QStringLiteral("cargo"), {QStringLiteral("--version")});
                const ProbeRun rustc = run(QStringLiteral("rustc"), {QStringLiteral("--version")});
                if (!cargo.started) {
                    c.state = ToolCheck::State::Missing;
                    c.detail = QStringLiteral("no cargo on PATH");
                } else if (cargo.exitCode == 0 && rustc.started && rustc.exitCode == 0) {
                    c.state = ToolCheck::State::Ready;
                } else {
                    const QString rustup = rustStateDetail(cargo, rustc);
                    c.state = rustup.isEmpty() ? ToolCheck::State::Missing : ToolCheck::State::NoDefaultToolchain;
                    c.detail = rustup.isEmpty() ? QStringLiteral("cargo does not run here") : rustup;
                }
            }
        } else if (tool == QLatin1String("msvc")) {
            ProbeRun found;
            if (machine.vswhere)
                found = machine.vswhere({QStringLiteral("-products"), QStringLiteral("*"), QStringLiteral("-requires"),
                                         QStringLiteral("Microsoft.VisualStudio.Component.VC.Tools.x86.x64"), QStringLiteral("-property"),
                                         QStringLiteral("installationPath"), QStringLiteral("-latest")});
            if (!found.started || found.exitCode != 0 || found.out.trimmed().isEmpty()) {
                c.state = ToolCheck::State::Missing;
                c.detail = QStringLiteral("the C++ build tools are not installed");
            } else if (machine.windowsSdks && machine.windowsSdks().isEmpty()) {
                // the workload is there but linking would still fail: its own remedy, not the build tools'
                c.state = ToolCheck::State::MissingWindowsSdk;
                c.detail = QStringLiteral("the build tools are installed, but the Windows SDK is not");
            } else {
                c.state = ToolCheck::State::Ready;
            }
        } else {
            const QString program = tool;
            const ProbeRun p = run(program, {QStringLiteral("--version")});
            c.state = p.started && p.exitCode == 0 ? ToolCheck::State::Ready : ToolCheck::State::Missing;
            if (c.state == ToolCheck::State::Missing)
                c.detail = QStringLiteral("%1 does not run here").arg(program);
        }
        r.tools << c;
    }
    return r;
}

ToolchainNotice noticeFor(const ToolchainReport& report, const QList<RunnerTools>& runners)
{
    ToolchainNotice n;
    if (!report.checked)
        return n;
    // Which runners need each tool that is not ready, so the notice names them per tool.
    QList<QPair<QString, QStringList>> missing; // {tool, runner names}
    for (const ToolCheck& t : report.tools) {
        if (t.state == ToolCheck::State::Ready)
            continue;
        QStringList names;
        for (const RunnerTools& runner : runners) {
            if (runner.tools.contains(t.tool))
                names << runner.name;
        }
        if (!names.isEmpty())
            missing.append({t.tool, names});
    }
    if (missing.isEmpty())
        return n;

    QStringList sentences;
    QStringList installLinks;
    bool anyBlocked = false;
    for (const auto& [tool, names] : missing) {
        const ToolCheck* t = report.find(tool);
        const QString list = names.join(QStringLiteral(", "));
        const QString url = toolUrl(tool);
        // the launcher cannot add a Windows SDK to an existing install (ensureMsvc only installs the
        // whole build tools), so that one is the user's move whatever winget can do
        const bool blocked = t->state == ToolCheck::State::MissingWindowsSdk || !theLauncherCanInstall(tool)
                             || (!report.winget && tool != QLatin1String("rust"));
        if (blocked) {
            for (const RunnerTools& runner : runners) {
                if (runner.tools.contains(tool) && !n.blockedIds.contains(runner.id))
                    n.blockedIds << runner.id;
            }
        }
        anyBlocked = anyBlocked || blocked;
        if (t->state == ToolCheck::State::MissingWindowsSdk) {
            // the build tools themselves are fine: the page that fixes this adds the SDK component
            if (!url.isEmpty() && !installLinks.contains(QStringLiteral("the Windows SDK|%1").arg(url)))
                installLinks << QStringLiteral("the Windows SDK|%1").arg(url);
            sentences << sentenceCase(QStringLiteral("%1 are installed, but their Windows SDK isn't, so %2 can't be built on this PC until it is added.")
                                          .arg(t->name, list));
            continue;
        }
        if (!url.isEmpty() && !installLinks.contains(QStringLiteral("%1|%2").arg(t->name, url)))
            installLinks << QStringLiteral("%1|%2").arg(t->name, url);
        if (tool == QLatin1String("rust")) {
            // The launcher builds with its own Rust (RunnerInstall::ensureRust downloads rustup when
            // its copy is not there), so this never stops a build; it explains what the build will do.
            sentences << (t->state == ToolCheck::State::NoDefaultToolchain
                              ? QStringLiteral("%1 is installed but no Rust toolchain is set as the default — run \"rustup default stable\" if you want to use it "
                                               "yourself. XSEmu Launcher sets up its own copy of Rust for these builds, so %2 can still be installed.")
                                    .arg(t->name, list)
                              : QStringLiteral("%1 isn't installed. XSEmu Launcher downloads its own copy of Rust the first time it builds a runner, so %2 can "
                                               "still be installed; it takes a few minutes longer.")
                                    .arg(t->name, list));
            continue;
        }
        const bool plural = pluralTool(tool);
        const QString state = t->state == ToolCheck::State::NoDefaultToolchain
                                  ? QStringLiteral("has no default toolchain")
                                  : plural ? QStringLiteral("aren't installed") : QStringLiteral("isn't installed");
        if (blocked) {
            sentences << sentenceCase(QStringLiteral("%1 %2, so %3 can't be built on this PC until %4.")
                                          .arg(t->name, state, list, plural ? QStringLiteral("they are installed") : QStringLiteral("it is installed")));
        } else {
            sentences << sentenceCase(QStringLiteral("%1 %2. XSEmu Launcher installs %3 with winget on the first build of %4 (Windows asks once).")
                                          .arg(t->name, state, plural ? QStringLiteral("them") : QStringLiteral("it"), list));
        }
    }
    if (anyBlocked) {
        QStringList fixes;
        for (const QString& link : installLinks) {
            const QString label = link.section(QLatin1Char('|'), 0, 0);
            if (!fixes.contains(label))
                fixes << label;
        }
        if (!fixes.isEmpty())
            sentences << QStringLiteral("Install %1, then Check again.").arg(fixes.join(QStringLiteral(", ")));
    }
    n.text = sentences.join(QLatin1Char(' '));
    n.actions = installLinks;
    return n;
}

QString explainBuildFailure(const QString& output)
{
    const QString o = output.toLower();
    if (o.contains(QLatin1String("rustup default stable")) || o.contains(QLatin1String("no default toolchain"))
        || o.contains(QLatin1String("could not choose a version of cargo")))
        return QStringLiteral("Rust is installed but no toolchain is set as its default (run \"rustup default stable\"), so the build stopped before it compiled anything.");
    if (o.contains(QLatin1String("link.exe")) || o.contains(QLatin1String("lnk1181")) || o.contains(QLatin1String("windows sdk")))
        return QStringLiteral("The build stopped because the Visual Studio C++ build tools (or their Windows SDK) are missing. Install \"Desktop development with C++\", then try again.");
    if (o.contains(QLatin1String("'cargo' is not recognized")) || o.contains(QLatin1String("cargo: command not found")))
        return QStringLiteral("The build stopped because Rust isn't installed. Install Rust from rustup.rs, then try again.");
    if (o.contains(QLatin1String("'cmake' is not recognized")) || o.contains(QLatin1String("cmake: command not found")))
        return QStringLiteral("The build stopped because CMake isn't installed. Install CMake, then try again.");
    if (o.contains(QLatin1String("'ninja' is not recognized")) || o.contains(QLatin1String("ninja: command not found")))
        return QStringLiteral("The build stopped because Ninja isn't installed. Install Ninja, then try again.");
    return {};
}

namespace {

QProcessEnvironment buildEnvironment()
{
    const QString home = Paths::toolchainsDir();
    const QString bin = QDir(QDir(home).filePath(QStringLiteral("cargo"))).filePath(QStringLiteral("bin"));
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("CARGO_HOME"), QDir::toNativeSeparators(QDir(home).filePath(QStringLiteral("cargo"))));
    env.insert(QStringLiteral("RUSTUP_HOME"), QDir::toNativeSeparators(QDir(home).filePath(QStringLiteral("rustup"))));
    env.insert(QStringLiteral("PATH"), QDir::toNativeSeparators(bin) + QDir::listSeparator() + env.value(QStringLiteral("PATH")));
    return env;
}

// One process as the probe runs it, with a build's environment: this is what makes a system cargo
// answer honestly about the launcher's own CARGO_HOME and RUSTUP_HOME.
ProbeRun runWithBuildEnv(const QString& program, const QStringList& args)
{
    QProcess p;
    const QProcessEnvironment env = buildEnvironment();
    const QString exe = QStandardPaths::findExecutable(program, env.value(QStringLiteral("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts));
    p.setProcessEnvironment(env);
    p.start(exe.isEmpty() ? program : exe, args);
    ProbeRun r;
    if (!p.waitForStarted(kProbeTimeoutMs))
        return r;
    r.started = true;
    if (!p.waitForFinished(kProbeTimeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        r.exitCode = -1;
        return r;
    }
    r.exitCode = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    r.out = QString::fromLocal8Bit(p.readAllStandardOutput());
    r.err = QString::fromLocal8Bit(p.readAllStandardError());
    return r;
}

} // namespace

ProbeMachine localProbeMachine()
{
    ProbeMachine m;
    m.managedRust = QFileInfo::exists(QDir(QDir(QDir(Paths::toolchainsDir()).filePath(QStringLiteral("cargo"))).filePath(QStringLiteral("bin")))
                                          .filePath(QStringLiteral("cargo")));
    m.run = [](const QString& program, const QStringList& args) { return runWithBuildEnv(program, args); };
    m.vswhere = [](const QStringList& args) {
        const QString programsX86 = qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"));
        const QString vswhere = QDir(programsX86).filePath(QStringLiteral("Microsoft Visual Studio/Installer/vswhere.exe"));
        if (!QFileInfo::exists(vswhere))
            return ProbeRun{};
        return runWithBuildEnv(vswhere, args);
    };
    m.windowsSdks = [] {
        // An SDK can live on another drive, and MSBuild finds it through the registry rather than a
        // default path, so the launcher asks the same place: KitsRoot10, in both registry views,
        // then the usual Program Files default. A version counts only with um\Windows.h, which is
        // what a link needs.
        QStringList roots;
        for (const QString& key : {QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots"),
                                   QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows Kits\\Installed Roots")}) {
            const QString root = QSettings(key, QSettings::NativeFormat).value(QStringLiteral("KitsRoot10")).toString();
            if (!root.isEmpty() && !roots.contains(root))
                roots << root;
        }
        const QString programsX86 = qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"));
        roots << QDir(programsX86).filePath(QStringLiteral("Windows Kits/10"));
        QStringList versions;
        for (const QString& root : std::as_const(roots)) {
            const QDir include(QDir(root).filePath(QStringLiteral("Include")));
            for (const QString& v : include.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (!versions.contains(v) && QFileInfo::exists(include.filePath(v + QStringLiteral("/um/Windows.h"))))
                    versions << v;
            }
        }
        return versions;
    };
    m.hasWinget = [] { return !QStandardPaths::findExecutable(QStringLiteral("winget")).isEmpty(); };
    return m;
}

Toolchains::Toolchains(QObject* parent)
    : QObject(parent)
{
}

void Toolchains::check(const QList<QString>& needed, ProbeMachine machine)
{
    if (m_checking)
        return;
    m_checking = true;
    const QPointer<Toolchains> self = this;
    QThreadPool::globalInstance()->start([self, needed, machine] {
        const ToolchainReport report = probeToolchains(needed, machine);
        QMetaObject::invokeMethod(qApp, [self, report] {
            if (!self)
                return;
            self->m_checking = false;
            self->m_report = report;
            emit self->changed();
        });
    });
}

void Toolchains::simulateForScreenshot(const ToolchainReport& report)
{
    m_report = report;
    emit changed();
}
