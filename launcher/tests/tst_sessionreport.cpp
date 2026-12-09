// XSEmu Reloaded, plan 3: what larp, the game and the mods left about a session (SessionReport).
#include "AppSettings.h"
#include "DevFixtures.h"
#include "EmulatorController.h"
#include "GpuProcessMemory.h"
#include "Library.h"
#include "ProcessGate.h"
#include "Runner.h"
#include "RunnerManager.h"
#include "SessionReport.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QSignalSpy>
#include <functional>
#include <memory>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class TestSessionReport : public QObject {
    Q_OBJECT
private slots:
    void crashEntries();
    void crashesOnlySinceTheStart();
    void playLogFacts();
    void lastModMenuAction();
    void gpuMemoryAnswersQuickly();
    void gpuMemoryKeepsTheLastSamples();
    void buildReadsTheSessionOnly();
    void aModPluginIsNamed();
    void saveKeepsThePreviousReport();
    void aCrashedRunLeavesItsReport();
    void describeSaysWhatHappened();
};

namespace {
const char* kCrashes =
    "unix time 1700000000, process 4242\n"
    "larp: unhandled exception 0xc0000005 at larp-image-0123456789abcdef.dll+0x116f575 (read 0x9c: nothing mapped there)\n"
    "  rax 0x0 rbx 0x1\n"
    "  #0  larp-image-0123456789abcdef.dll+0x116f575\n"
    "  #1  KERNEL32.DLL+0x2dda7\n"
    "\n"
    "unix time 1700000100, process 5151\n"
    "larp: unhandled exception 0xc0000409 at shvi.dll+0x1a2b (stack buffer overrun)\n"
    "  title said: out of memory in streaming\n"
    "  #0  shvi.dll+0x1a2b\n"
    "\n"
    // two crashes at once: larp's own lines mixed
    "unix time unix time 17000002001700000200, process , process 66\n"
    "\n"
    "larp: unhandled exception 0xc0000005 at nvwgf2umx.dll+0x55836 (read 0x25cc71600: reserved, never committed)\n";
}

void TestSessionReport::crashEntries()
{
    const QList<SessionReport::CrashEntry> e = SessionReport::parseCrashes(QString::fromUtf8(kCrashes));
    QCOMPARE(e.size(), 3);
    QCOMPARE(e[0].unixTime, qint64(1700000000));
    QCOMPARE(e[0].pid, qint64(4242));
    QCOMPARE(e[0].code, quint32(0xC0000005u));
    QCOMPARE(e[0].module, QStringLiteral("larp-image-0123456789abcdef.dll"));
    QCOMPARE(e[0].offset, quint64(0x116f575));
    QCOMPARE(e[0].detail, QStringLiteral("read 0x9c: nothing mapped there"));
    QCOMPARE(e[0].stack.size(), 2);
    QCOMPARE(e[0].stack[1], QStringLiteral("KERNEL32.DLL+0x2dda7"));
    QCOMPARE(e[1].code, quint32(0xC0000409u));
    QCOMPARE(e[1].module, QStringLiteral("shvi.dll"));
    QCOMPARE(e[1].titleSaid, QStringLiteral("out of memory in streaming"));
    // the mixed one: its header is unreadable, its exception is not
    QCOMPARE(e[2].unixTime, qint64(-1));
    QCOMPARE(e[2].pid, qint64(-1));
    QCOMPARE(e[2].module, QStringLiteral("nvwgf2umx.dll"));
    QVERIFY(e[2].summary.startsWith(QStringLiteral("unhandled exception 0xc0000005")));
}

void TestSessionReport::crashesOnlySinceTheStart()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("crashes.log"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("unix time 1, process 1\nlarp: unhandled exception 0xc0000005 at old.dll+0x1\n\n");
    f.close();
    const qint64 from = QFileInfo(path).size();
    QVERIFY(f.open(QIODevice::Append));
    f.write("unix time 2, process 2\nlarp: unhandled exception 0xc0000005 at new.dll+0x2\n");
    f.close();
    const auto e = SessionReport::crashesSince(path, from);
    QCOMPARE(e.size(), 1);
    QCOMPARE(e[0].module, QStringLiteral("new.dll"));
    QVERIFY(SessionReport::crashesSince(dir.filePath(QStringLiteral("none.log")), 0).isEmpty());
    // a log that shrank (larp started it again) is read from its start
    QCOMPARE(SessionReport::crashesSince(path, 1 << 20).size(), 2);
}

void TestSessionReport::playLogFacts()
{
    const QString text = QStringLiteral(
        "console        Xbox Series S\n"
        "nv profile     shader heap: 512 MiB, the driver's default (`larp nv-profile` raises it)\n"
        "[asesor] El heap de shaders de NVIDIA está en 512 MiB por defecto (puede causar cierres 0x887A0005 Device Lost).\n"
        "[advisor] Desktop RAM is running at 4800 MT/s (rated 6000 MT/s: XMP/EXPO appears off in BIOS).\n"
        "gpu            host GPU device removed after a submission of 3 lists; device removed: DXGI_ERROR_DEVICE_HUNG\n");
    const SessionReport::PlayLogFacts p = SessionReport::playLogFacts(text);
    QCOMPARE(p.shaderHeapMiB, 512);
    QVERIFY(p.heapAtDefault);
    QCOMPARE(p.ramMts, 4800);
    QCOMPARE(p.ramRatedMts, 6000);
    QCOMPARE(p.advisor.size(), 2);
    QCOMPARE(p.deviceRemoved.size(), 1);
    QVERIFY(p.deviceRemoved[0].contains(QStringLiteral("DEVICE_HUNG")));

    const SessionReport::PlayLogFacts raised = SessionReport::playLogFacts(QStringLiteral("nv profile     shader heap: 2048 MiB\n"));
    QCOMPARE(raised.shaderHeapMiB, 2048);
    QVERIFY(!raised.heapAtDefault);
    const SessionReport::PlayLogFacts none = SessionReport::playLogFacts(QStringLiteral("in no profile, shader heap not set (the driver's 512 MiB)\n"));
    QCOMPARE(none.shaderHeapMiB, 512);
    QVERIFY(none.heapAtDefault);
    QCOMPARE(SessionReport::playLogFacts(QString()).shaderHeapMiB, -1);
}

void TestSessionReport::lastModMenuAction()
{
    const QString log = QStringLiteral(
        "[01:28:28.426] [plugin] alicuecanov6: rendimiento: 9.599 ms por frame de media\n"
        "[01:28:30.000] [plugin] alicuecanov6: accion: teletransporte waypoint\n"
        "[01:28:31.000] [plugin] alicuecanov6: accion: vehiculo crear id=12\n"
        "[01:28:32.000] other: line\n");
    QCOMPARE(SessionReport::lastAction(log), QStringLiteral("vehiculo crear id=12"));
    QVERIFY(SessionReport::lastAction(QStringLiteral("nothing\n")).isEmpty());
}

void TestSessionReport::gpuMemoryAnswersQuickly()
{
    // this test's own process holds no GPU device: the counter answers 0 bytes, or -1 where it is missing.
    // XSEMU_TEST_GPU_PID names a process that does (dwm.exe) to measure a real read.
    const qint64 pid = qEnvironmentVariableIsSet("XSEMU_TEST_GPU_PID") ? qEnvironmentVariable("XSEMU_TEST_GPU_PID").toLongLong()
                                                                       : QCoreApplication::applicationPid();
    GpuProcessMemory mine(pid);
    mine.sample(); // the first read opens the counter set
    QElapsedTimer t;
    t.start();
    const qint64 v = mine.sample();
    QVERIFY2(t.elapsed() < 50, qPrintable(QStringLiteral("a read took %1 ms").arg(t.elapsed())));
    QVERIFY(v >= -1);
#ifdef Q_OS_WIN
    // what a read costs in CPU, against the 2 s it runs every
    const qint64 cpu0 = []{ FILETIME c, e, k, u; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
        return (qint64(k.dwHighDateTime) << 32 | k.dwLowDateTime) + (qint64(u.dwHighDateTime) << 32 | u.dwLowDateTime); }();
    for (int i = 0; i < 400; ++i)
        mine.sample();
    const qint64 cpu1 = []{ FILETIME c, e, k, u; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
        return (qint64(k.dwHighDateTime) << 32 | k.dwLowDateTime) + (qint64(u.dwHighDateTime) << 32 | u.dwLowDateTime); }();
    const double msPerRead = (cpu1 - cpu0) / 10000.0 / 400;
    qInfo("a read costs %.3f ms of CPU (read %lld bytes)", msPerRead, mine.sample());
    QVERIFY2(msPerRead < 2.0, "a read every 2 s would cost more than a tenth of a percent of a core");
#endif
    GpuProcessMemory none(0);
    QCOMPARE(none.sample(), qint64(-1));
}

void TestSessionReport::gpuMemoryKeepsTheLastSamples()
{
    GpuProcessMemory none(0);
    for (int i = 0; i < GpuProcessMemory::kKept + 5; ++i)
        none.sample();
    QCOMPARE(none.samples().size(), GpuProcessMemory::kKept);
    const qint64 gib = 1024LL * 1024 * 1024;
    QVERIFY(GpuProcessMemory::nearLimit({-1, 7 * gib, qint64(7.7 * gib)}, 8 * gib));
    QVERIFY(!GpuProcessMemory::nearLimit({-1, 7 * gib}, 8 * gib));
    QVERIFY(!GpuProcessMemory::nearLimit({8 * gib}, 0));
    QVERIFY(!GpuProcessMemory::nearLimit({}, 8 * gib));
}

namespace {
void writeFile(const QString& path, const QByteArray& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(text);
}
}

void TestSessionReport::buildReadsTheSessionOnly()
{
    QTemporaryDir dir;
    SessionReport::Session s;
    s.titleId = QStringLiteral("1234ABCD");
    s.runnerId = QStringLiteral("larp");
    s.endedBy = QStringLiteral("crash");
    s.exitCode = 0xC0000005u;
    s.runSeconds = 900;
    s.startedAt = QDateTime::currentDateTime().addSecs(-900);
    s.at = QDateTime::currentDateTime();
    s.crashesLog = dir.filePath(QStringLiteral("crashes.log"));
    s.playLog = dir.filePath(QStringLiteral("play.log"));
    s.shviLog = dir.filePath(QStringLiteral("shvi.log"));
    // what was there before the session is not this session's
    writeFile(s.crashesLog, "unix time 1, process 1\nlarp: unhandled exception 0xc0000005 at larp.exe+0x10\n\n");
    writeFile(s.shviLog, "[01:00:00.000] [plugin] alicuecanov6: accion: old one\n");
    s.crashesFrom = QFileInfo(s.crashesLog).size();
    s.shviFrom = QFileInfo(s.shviLog).size();
    QFile c(s.crashesLog);
    QVERIFY(c.open(QIODevice::Append));
    c.write("unix time 2, process 2\nlarp: unhandled exception 0xc0000005 at larp-image-0123.dll+0x20 (read 0x0)\n  #0  larp-image-0123.dll+0x20\n");
    c.close();
    writeFile(s.playLog, "nv profile     shader heap: 1024 MiB\n");
    QFile v(s.shviLog);
    QVERIFY(v.open(QIODevice::Append));
    v.write("[01:10:00.000] [plugin] alicuecanov6: accion: tiempo poner 12\n");
    v.close();

    const QJsonObject r = SessionReport::build(s);
    const QJsonArray crashes = r.value(QStringLiteral("crashes")).toArray();
    QCOMPARE(crashes.size(), 1);
    QCOMPARE(crashes.first().toObject().value(QStringLiteral("module")).toString(), QStringLiteral("larp-image-0123.dll"));
    QCOMPARE(crashes.first().toObject().value(QStringLiteral("code")).toString(), QStringLiteral("0xC0000005"));
    QCOMPARE(r.value(QStringLiteral("exitCode")).toString(), QStringLiteral("0xC0000005"));
    QCOMPARE(r.value(QStringLiteral("playLog")).toObject().value(QStringLiteral("shaderHeapMiB")).toInt(), 1024);
    QCOMPARE(r.value(QStringLiteral("modMenuAction")).toString(), QStringLiteral("tiempo poner 12"));
    const QJsonObject d = r.value(QStringLiteral("diagnosis")).toObject();
    QCOMPARE(d.value(QStringLiteral("category")).toString(), QStringLiteral("gameCrash"));
    QCOMPARE(d.value(QStringLiteral("rule")).toString(), QStringLiteral("game-code"));

    // a play.log older than the session is another run's and is not read
    s.startedAt = QDateTime::currentDateTime().addSecs(3600);
    QCOMPARE(SessionReport::build(s).value(QStringLiteral("playLog")).toObject().value(QStringLiteral("shaderHeapMiB")).toInt(), -1);
}

void TestSessionReport::aModPluginIsNamed()
{
    SessionReport::Session s;
    s.endedBy = QStringLiteral("crash");
    s.loaded = {QStringLiteral("plugin FreeCam.dll"), QStringLiteral("winmm.dll beside larp.exe")};
    SessionReport::CrashEntry c;
    c.module = QStringLiteral("FreeCam.dll");
    QVERIFY(SessionReport::facts(s, {c}, {}, {}).value(QStringLiteral("crashModuleIsMod")).toBool());
    c.module = QStringLiteral("winmm.dll");
    QVERIFY(SessionReport::facts(s, {c}, {}, {}).value(QStringLiteral("crashModuleIsMod")).toBool());
    c.module = QStringLiteral("larp.exe");
    QVERIFY(!SessionReport::facts(s, {c}, {}, {}).value(QStringLiteral("crashModuleIsMod")).toBool());
}

void TestSessionReport::saveKeepsThePreviousReport()
{
    QTemporaryDir dir;
    QVERIFY(SessionReport::load(dir.path(), QStringLiteral("1234ABCD")).isEmpty());
    QVERIFY(SessionReport::save(dir.path(), QStringLiteral("1234ABCD"), {{QStringLiteral("n"), 1}}));
    QVERIFY(SessionReport::save(dir.path(), QStringLiteral("1234ABCD"), {{QStringLiteral("n"), 2}}));
    QCOMPARE(SessionReport::load(dir.path(), QStringLiteral("1234ABCD")).value(QStringLiteral("n")).toInt(), 2);
    QCOMPARE(SessionReport::load(dir.path(), QStringLiteral("1234ABCD"), true).value(QStringLiteral("n")).toInt(), 1);
    QVERIFY(SessionReport::reportPath(dir.path(), QStringLiteral("1234ABCD")).endsWith(QLatin1String("sessions/1234ABCD.report.json")));
}

// larp (a copy of fake-xsemu) crashes: the launcher reads the logs it left and saves the session's report
void TestSessionReport::aCrashedRunLeavesItsReport()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    QTemporaryDir root;
    qputenv("XSEMU_RUNNERS_DIR", root.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XSEMU_LAUNCHER_DATA", root.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XCL_DATA_ROOT", root.filePath(QStringLiteral("xcl")).toUtf8());
    qputenv("QT_QPA_PLATFORM", "windows");
    qputenv("FAKE_XSEMU_AWAY", "1");
    qputenv("FAKE_XSEMU_SCENARIO", "larp_crash");

    const RunnerSpec& spec = *Runners::find(QStringLiteral("larp"));
    const QString exe = QDir(spec.installDir()).filePath(spec.executable);
    QDir().mkpath(QFileInfo(exe).absolutePath());
    QVERIFY(QFile::copy(QStringLiteral(XSEMU_FAKE_EMULATOR_PATH), exe));
    writeFile(QDir(spec.dataDir()).filePath(QStringLiteral("runner.json")),
              QJsonDocument(QJsonObject{{QStringLiteral("id"), spec.id}, {QStringLiteral("version"), QStringLiteral("v1.2.6")},
                                        {QStringLiteral("executable"), spec.executable}}).toJson());
    const QString games = root.filePath(QStringLiteral("games"));
    QVERIFY(DevFixtures::materialize(QStringLiteral(XSEMU_FIXTURES_DIR "/games"), games));
    Game game;
    for (const Game& g : Library::scan({games}, 3, false)) {
        if (g.title() == QLatin1String("Signal Garden"))
            game = g;
    }
    QVERIFY(game.isValid());
    // an older crash of the title, from before this session
    const QString crashes = QDir(spec.homeDir()).filePath(QStringLiteral("data/%1/crashes.log").arg(game.xboxTitleId));
    writeFile(crashes, "unix time 1, process 1\nlarp: unhandled exception 0xc0000005 at old.dll+0x1\n\n");
    qputenv("FAKE_XSEMU_CRASHES_LOG", crashes.toUtf8());

    AppSettings settings(root.filePath(QStringLiteral("settings.ini")));
    settings.setLaunchNeedMb(0);
    settings.setGameOverride(game.titleId(), QStringLiteral("runner"), QStringLiteral("larp"));
    ProcessGate gate;
    RunnerManager runners;
    EmulatorController emu(settings, gate);
    emu.setRunners(&runners);
    QSignalSpy exited(&emu, &EmulatorController::exited);
    QString error;
    QVERIFY2(emu.start(game, 0, &error), qPrintable(error));
    QVERIFY(exited.wait(20000));
    const auto info = exited.first().first().value<EmulatorController::ExitInfo>();
    QCOMPARE(int(info.kind), int(EmulatorController::ExitInfo::Kind::Crash));

    const QJsonObject r = SessionReport::load(qEnvironmentVariable("XSEMU_LAUNCHER_DATA"), game.titleId());
    QCOMPARE(r, info.report);
    QCOMPARE(r.value(QStringLiteral("exitCode")).toString(), QStringLiteral("0xC0000005"));
    QCOMPARE(r.value(QStringLiteral("runnerVersion")).toString(), QStringLiteral("v1.2.6"));
    const QJsonArray list = r.value(QStringLiteral("crashes")).toArray();
    QCOMPARE(list.size(), 1); // this session's entry, not the older one
    QCOMPARE(list.first().toObject().value(QStringLiteral("module")).toString(), QStringLiteral("larp-image-0123456789abcdef.dll"));
    QVERIFY(r.value(QStringLiteral("playLog")).toObject().value(QStringLiteral("heapAtDefault")).toBool());
    QVERIFY(r.value(QStringLiteral("runSeconds")).toInteger() >= 0);
    QCOMPARE(r.value(QStringLiteral("diagnosis")).toObject().value(QStringLiteral("category")).toString(), QStringLiteral("gameCrash"));
#else
    QSKIP("needs fake-xsemu and Windows");
#endif
}

void TestSessionReport::describeSaysWhatHappened()
{
    QVERIFY(SessionReport::describe({}).ended.isEmpty());
    SessionReport::Session s;
    s.endedBy = QStringLiteral("crash");
    s.exitCode = 0xC0000005u;
    s.runSeconds = 900;
    s.loaded = {QStringLiteral("plugin FreeCam.dll")};
    s.riskyOn = {QStringLiteral("Preload (LARP_PRELOAD=1)")};
    s.vramSamples = {qint64(7) << 30};
    s.vramCardBytes = qint64(8) << 30;
    s.ramFreeMinMb = 2048;
    QTemporaryDir dir;
    s.crashesLog = dir.filePath(QStringLiteral("crashes.log"));
    writeFile(s.crashesLog, "unix time 2, process 2\nlarp: unhandled exception 0xc0000005 at FreeCam.dll+0x20\n");
    const SessionReport::Description d = SessionReport::describe(SessionReport::build(s));
    QVERIFY2(d.ended.contains(QLatin1String("0xC0000005")), qPrintable(d.ended));
    QCOMPARE(d.cause, QStringLiteral("A mod crashed"));
    QVERIFY(d.sure);
    QVERIFY(!d.source.isEmpty());
    QCOMPARE(d.offers, QStringList{QStringLiteral("disableMods")});
    QCOMPARE(d.tries.size(), 1);
    const QString evidence = d.evidence.join(QLatin1Char('\n'));
    QVERIFY2(evidence.contains(QLatin1String("FreeCam.dll")), qPrintable(evidence));
    QVERIFY2(evidence.contains(QLatin1String("Preload")), qPrintable(evidence));
    QVERIFY2(evidence.contains(QLatin1String("Video memory")), qPrintable(evidence));
}

QTEST_GUILESS_MAIN(TestSessionReport)
#include "tst_sessionreport.moc"
