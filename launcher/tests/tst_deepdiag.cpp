// XSEmu Reloaded, plan 6: the deep diagnosis (DeepDiagnosis), how the frames reach the screen
// (PresentWatch) and Performance Log Users (PerfLogGroup). The group is never changed for real here: a
// stand-in elevator answers for Windows.
#include "AppSettings.h"
#include "DeepDiagnosis.h"
#include "DevFixtures.h"
#include "EmulatorController.h"
#include "Library.h"
#include "PerfLogGroup.h"
#include "PresentWatch.h"
#include "ProcessGate.h"
#include "Runner.h"
#include "RunnerManager.h"
#include "SessionReport.h"
#include "TuningLog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <cstring>
#include <vector>

namespace {

// a payload with a 32-bit value at `at`
std::vector<unsigned char> payload(quint32 size, quint32 at, quint32 value)
{
    std::vector<unsigned char> b(size, 0);
    if (at + 4 <= size)
        std::memcpy(b.data() + at, &value, 4);
    return b;
}

void present(PresentWatch::Counts& c, quint32 model, int times, bool pointer64 = true)
{
    const quint32 ptr = pointer64 ? 8 : 4;
    const auto b = payload(2 * ptr + 16, 2 * ptr, model);
    for (int i = 0; i < times; ++i)
        PresentWatch::count(c, 215, b.data(), quint32(b.size()), pointer64);
}

class FakeElevator : public RunnerSetup::Elevator {
public:
    int answer = 0;
    QString error;
    QString program;
    QStringList args;
    int runs = 0;
    void run(const QString& p, const QStringList& a, const QString&, QObject* context,
             std::function<void(int, const QString&)> done) override
    {
        program = p;
        args = a;
        ++runs;
        const int code = answer;
        const QString why = error;
        QTimer::singleShot(0, context, [done, code, why] { done(code, why); });
    }
};

[[maybe_unused]] void writeFile(const QString& path, const QByteArray& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(text);
}

QJsonObject report(const QString& endedBy, bool sure, int stalls, const QString& at = QStringLiteral("2026-12-09T20:00:00Z"))
{
    return QJsonObject{
        {QStringLiteral("runner"), QStringLiteral("larp")},
        {QStringLiteral("endedBy"), endedBy},
        {QStringLiteral("stalls"), stalls},
        {QStringLiteral("at"), at},
        {QStringLiteral("diagnosis"), QJsonObject{{QStringLiteral("sure"), sure}, {QStringLiteral("category"), sure ? QStringLiteral("outOfVram") : QStringLiteral("unknown")}}},
    };
}

} // namespace

class TestDeepDiag : public QObject {
    Q_OBJECT
private slots:
    void presentEventsAreCounted();
    void theModeIsTheMajority();
    void modeKeysRoundTrip();
    void groupExitCodes();
    void offeredAfterAnUnclearCrashOrRepeatedStalls();
    void armedForOneSession();
    void theDeepBlockInWords();
    void theChangeLogKeepsAWindowsChange();
    void joiningAndLeavingGoThroughWindowsPrompt();
    void membershipIsOnlyRead();
    void presentWatchStartsOrSaysWhyNot();
    void aDiagnosedSessionHasDredAndItsDetail();
};

void TestDeepDiag::presentEventsAreCounted()
{
    PresentWatch::Counts c;
    present(c, 2, 3);  // redirected flip: DWM composes
    present(c, 3, 1);  // redirected blit
    present(c, 4, 1);  // vista blit
    present(c, 9, 2);  // flip manager
    present(c, 1, 5);  // GDI: not a present of interest
    QCOMPARE(c.composedFlip, quint64(3));
    QCOMPARE(c.composedCopy, quint64(2));
    QCOMPARE(c.flipManager, quint64(2));
    // 32-bit payloads have their Model nearer
    present(c, 2, 1, false);
    QCOMPARE(c.composedFlip, quint64(4));
    // Blit: counted only when it goes into DWM's surface (bRedirectedPresent, after bSubmit)
    const auto redirected = payload(64, 4 * 8 + 12, 1);
    const auto direct = payload(64, 4 * 8 + 12, 0);
    PresentWatch::count(c, 166, redirected.data(), 64, true);
    PresentWatch::count(c, 166, direct.data(), 64, true);
    QCOMPARE(c.composedCopy, quint64(3));
    PresentWatch::count(c, 168, nullptr, 0, true);
    PresentWatch::count(c, 266, nullptr, 0, true);
    QCOMPARE(c.exclusiveFlip, quint64(1));
    QCOMPARE(c.independentFlip, quint64(1));
    // a payload too short for its field, and events of no interest, change nothing
    const PresentWatch::Counts before = c;
    const auto shortOne = payload(12, 0, 2);
    PresentWatch::count(c, 215, shortOne.data(), 12, true);
    PresentWatch::count(c, 166, shortOne.data(), 12, true);
    PresentWatch::count(c, 184, shortOne.data(), 12, true);
    PresentWatch::count(c, 215, nullptr, 100, true);
    QCOMPARE(c.presents(), before.presents());
}

void TestDeepDiag::theModeIsTheMajority()
{
    using M = PresentWatch::Mode;
    PresentWatch::Counts c;
    c.composedFlip = 20;
    QCOMPARE(PresentWatch::classify(c), M::Unknown); // too few frames
    c.composedFlip = 600;
    QCOMPARE(PresentWatch::classify(c), M::ComposedFlip);
    c.independentFlip = 400; // DWM let a window flip by itself about as often as the game presented
    QCOMPARE(PresentWatch::classify(c), M::IndependentFlip);
    PresentWatch::Counts e;
    e.exclusiveFlip = 500;
    e.composedFlip = 10;
    QCOMPARE(PresentWatch::classify(e), M::ExclusiveFlip);
    PresentWatch::Counts f;
    f.flipManager = 300;
    QCOMPARE(PresentWatch::classify(f), M::FlipManager);
    PresentWatch::Counts copy;
    copy.composedCopy = 100;
    copy.composedFlip = 30;
    QCOMPARE(PresentWatch::classify(copy), M::ComposedCopy);
    // no mode has half: the biggest
    PresentWatch::Counts mixed;
    mixed.composedFlip = 40;
    mixed.composedCopy = 35;
    mixed.flipManager = 30;
    QCOMPARE(PresentWatch::classify(mixed), M::ComposedFlip);
}

void TestDeepDiag::modeKeysRoundTrip()
{
    using M = PresentWatch::Mode;
    for (M m : {M::Unknown, M::ExclusiveFlip, M::IndependentFlip, M::ComposedFlip, M::ComposedCopy, M::FlipManager}) {
        QCOMPARE(PresentWatch::fromKey(PresentWatch::key(m)), m);
        QVERIFY(!PresentWatch::describe(m).isEmpty());
    }
    QCOMPARE(PresentWatch::fromKey(QStringLiteral("nonsense")), M::Unknown);
    PresentWatch::Counts c;
    c.composedFlip = 50;
    const QJsonObject j = PresentWatch::toJson(M::ComposedFlip, c);
    QCOMPARE(j.value(QStringLiteral("mode")).toString(), QStringLiteral("composedFlip"));
    QCOMPARE(j.value(QStringLiteral("presents")).toInt(), 50);
}

void TestDeepDiag::groupExitCodes()
{
    QCOMPARE(PerfLogGroup::exitCodeFor(true, 0), 0);
    QCOMPARE(PerfLogGroup::exitCodeFor(true, 1378), 0);  // already in: nothing to do
    QCOMPARE(PerfLogGroup::exitCodeFor(false, 1377), 0); // not in: nothing to take back
    QCOMPARE(PerfLogGroup::exitCodeFor(false, 1378), 1);
    QCOMPARE(PerfLogGroup::exitCodeFor(true, 1377), 1);
    QCOMPARE(PerfLogGroup::exitCodeFor(true, 5), 2);     // needs an administrator
    QCOMPARE(PerfLogGroup::exitCodeFor(false, 5), 2);
    QCOMPARE(PerfLogGroup::exitCodeFor(true, 2220), 1);
    // an unknown verb changes nothing
#ifdef Q_OS_WIN
    QCOMPARE(PerfLogGroup::runCommand(QStringLiteral("drop"), QStringLiteral("S-1-5-21-1-2-3-1001")), 1);
#else
    QCOMPARE(PerfLogGroup::runCommand(QStringLiteral("add"), QStringLiteral("S-1-5-21-1-2-3-1001")), 3);
#endif
}

void TestDeepDiag::offeredAfterAnUnclearCrashOrRepeatedStalls()
{
    using O = DeepDiagnosis::Offer;
    QCOMPARE(DeepDiagnosis::offerFor(report(QStringLiteral("crash"), false, 0), {}), O::UnclearCrash);
    QCOMPARE(DeepDiagnosis::offerFor(report(QStringLiteral("deviceRemoved"), false, 0), {}), O::UnclearCrash);
    QCOMPARE(DeepDiagnosis::offerFor(report(QStringLiteral("crash"), true, 0), {}), O::None); // the cause is known
    QCOMPARE(DeepDiagnosis::offerFor(report(QStringLiteral("byItself"), false, 0), {}), O::None);
    QCOMPARE(DeepDiagnosis::offerFor(report(QStringLiteral("stopped"), false, 5), report(QStringLiteral("stopped"), false, 4)), O::RepeatedStalls);
    QCOMPARE(DeepDiagnosis::offerFor(report(QStringLiteral("stopped"), false, 5), report(QStringLiteral("stopped"), false, 1)), O::None);
    QCOMPARE(DeepDiagnosis::offerFor(report(QStringLiteral("stopped"), false, 5), {}), O::None);
    QCOMPARE(DeepDiagnosis::offerFor({}, {}), O::None);
    QJsonObject other = report(QStringLiteral("crash"), false, 0);
    other.insert(QStringLiteral("runner"), QStringLiteral("xsemu-core"));
    QCOMPARE(DeepDiagnosis::offerFor(other, {}), O::None); // larp's sessions only

    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    const QString id = QStringLiteral("1234ABCD");
    const QJsonObject crash = report(QStringLiteral("crash"), false, 0);
    QCOMPARE(DeepDiagnosis::pending(settings, id, crash, {}), O::UnclearCrash);
    // Not now: not again for this report, but for the next one
    DeepDiagnosis::decline(settings, id, crash);
    QCOMPARE(DeepDiagnosis::pending(settings, id, crash, {}), O::None);
    QCOMPARE(DeepDiagnosis::pending(settings, id, report(QStringLiteral("crash"), false, 0, QStringLiteral("2026-12-10T20:00:00Z")), {}), O::UnclearCrash);
    // armed already, or a report that was a diagnosed session itself: no offer
    QJsonObject deep = report(QStringLiteral("crash"), false, 0, QStringLiteral("2026-12-11T20:00:00Z"));
    QCOMPARE(DeepDiagnosis::pending(settings, id, deep, {}), O::UnclearCrash);
    deep.insert(QStringLiteral("deep"), QJsonObject{{QStringLiteral("version"), 1}});
    QCOMPARE(DeepDiagnosis::pending(settings, id, deep, {}), O::None);
    DeepDiagnosis::arm(settings, id);
    QCOMPARE(DeepDiagnosis::pending(settings, id, report(QStringLiteral("crash"), false, 0, QStringLiteral("2026-12-12T20:00:00Z")), {}), O::None);
    QVERIFY(!DeepDiagnosis::offerText(O::UnclearCrash).isEmpty());
    QVERIFY(!DeepDiagnosis::offerText(O::RepeatedStalls).isEmpty());
    QVERIFY(DeepDiagnosis::offerText(O::None).isEmpty());
    QVERIFY(DeepDiagnosis::costText().contains(QLatin1String("1 %")));
}

void TestDeepDiag::armedForOneSession()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    const QString id = QStringLiteral("1234ABCD");
    QVERIFY(!DeepDiagnosis::armed(settings, id));
    DeepDiagnosis::arm(settings, id);
    QVERIFY(DeepDiagnosis::armed(settings, id));
    QVERIFY(!DeepDiagnosis::armed(settings, QStringLiteral("5678ABCD")));
    DeepDiagnosis::disarm(settings, id);
    QVERIFY(!DeepDiagnosis::armed(settings, id));
    QVERIFY(!settings.gameOverrides(id).contains(QString::fromLatin1(DeepDiagnosis::kArmedKey)));
    // its environment: DRED over whatever the game had
    QProcessEnvironment env;
    env.insert(QStringLiteral("LARP_D3D12_DRED"), QStringLiteral("0"));
    DeepDiagnosis::prepare(env);
    QCOMPARE(env.value(QStringLiteral("LARP_D3D12_DRED")), QStringLiteral("1"));
    QVERIFY(!env.contains(QStringLiteral("LARP_LOG")));
}

void TestDeepDiag::theDeepBlockInWords()
{
    DeepDiagnosis::Measured m;
    m.present = PresentWatch::Start::Started;
    m.counts.composedFlip = 900;
    m.vramSamples = {1000, 3000, 7000, 6000};
    const QJsonObject deep = DeepDiagnosis::block(m);
    const QJsonObject present = deep.value(QStringLiteral("present")).toObject();
    QCOMPARE(present.value(QStringLiteral("state")).toString(), QStringLiteral("measured"));
    QCOMPARE(present.value(QStringLiteral("mode")).toString(), QStringLiteral("composedFlip"));
    const QJsonObject vram = deep.value(QStringLiteral("vram")).toObject();
    QCOMPARE(vram.value(QStringLiteral("everyMs")).toInt(), DeepDiagnosis::kPollMs);
    QCOMPARE(vram.value(QStringLiteral("samples")).toArray().size(), 4);
    QCOMPARE(vram.value(QStringLiteral("peak")).toInteger(), 7000);
    QCOMPARE(vram.value(QStringLiteral("peakAtSeconds")).toDouble(), 2.0);
    const QStringList lines = DeepDiagnosis::describe(deep, 8000);
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).contains(PresentWatch::describe(PresentWatch::Mode::ComposedFlip)));
    QVERIFY(lines.at(1).contains(QLatin1String("88%")));
    QVERIFY(lines.at(2).contains(QLatin1String("DRED")));

    DeepDiagnosis::Measured denied;
    denied.present = PresentWatch::Start::NoPermission;
    const QJsonObject noPresent = DeepDiagnosis::block(denied);
    QCOMPARE(noPresent.value(QStringLiteral("present")).toObject().value(QStringLiteral("state")).toString(), QStringLiteral("noPermission"));
    QVERIFY(!noPresent.value(QStringLiteral("present")).toObject().contains(QStringLiteral("mode")));
    QVERIFY(DeepDiagnosis::describe(noPresent, 0).first().contains(QLatin1String("Performance Log Users")));
    QVERIFY(DeepDiagnosis::describe({}, 0).isEmpty());

    // the "What happened" card gets the lines through the report
    QJsonObject r = report(QStringLiteral("crash"), false, 0);
    r.insert(QStringLiteral("runSeconds"), 60);
    r.insert(QStringLiteral("exitCode"), QStringLiteral("0xC0000005"));
    r.insert(QStringLiteral("vram"), QJsonObject{{QStringLiteral("cardBytes"), 8000}});
    QVERIFY(SessionReport::describe(r).deep.isEmpty());
    r.insert(QStringLiteral("deep"), deep);
    QCOMPARE(SessionReport::describe(r).deep, lines);
}

void TestDeepDiag::theChangeLogKeepsAWindowsChange()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    const QString path = dir.filePath(QStringLiteral("tuning-log.json"));
    QString id;
    {
        TuningLog::Log log(path);
        QVERIFY(log.openSystem(QStringLiteral("perfLogGroup")).id.isEmpty());
        id = log.recordSystem(QStringLiteral("1234ABCD"), QStringLiteral("perfLogGroup"), QStringLiteral("Windows group"), QStringLiteral("No"), QStringLiteral("Yes"));
        QVERIFY(!id.isEmpty());
    }
    TuningLog::Log log(path); // kept on disk
    const TuningLog::Entry e = log.openSystem(QStringLiteral("perfLogGroup"));
    QCOMPARE(e.id, id);
    QCOMPARE(e.kind, QStringLiteral("system"));
    QCOMPARE(log.entries(QStringLiteral("1234ABCD")).size(), 1);
    // its way back is the caller's (Windows' prompt): the log only asks for it
    QCOMPARE(log.undo(settings, id), TuningLog::Result::NeedsStep);
    QVERIFY(!log.openSystem(QStringLiteral("perfLogGroup")).id.isEmpty());
    log.markUndone(id);
    QVERIFY(log.openSystem(QStringLiteral("perfLogGroup")).id.isEmpty());
    QCOMPARE(log.undo(settings, id), TuningLog::Result::AlreadyUndone);
}

void TestDeepDiag::joiningAndLeavingGoThroughWindowsPrompt()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    TuningLog::Log log(dir.filePath(QStringLiteral("tuning-log.json")));
    FakeElevator elevator;
    QObject context;

    QVERIFY(DeepDiagnosis::offerPermission(settings, PerfLogGroup::Membership::No));
    QVERIFY(!DeepDiagnosis::offerPermission(settings, PerfLogGroup::Membership::Yes));
    QVERIFY(!DeepDiagnosis::offerPermission(settings, PerfLogGroup::Membership::Pending));
    QVERIFY(!DeepDiagnosis::offerPermission(settings, PerfLogGroup::Membership::Unknown));
    settings.setPerfLogOffered(true);
    QVERIFY(!DeepDiagnosis::offerPermission(settings, PerfLogGroup::Membership::No)); // asked once only

#ifdef Q_OS_WIN
    // Windows refuses: nothing recorded
    elevator.answer = 2;
    bool done = false, ok = true;
    QString error;
    DeepDiagnosis::joinPerfLog(elevator, QStringLiteral("C:/launcher.exe"), log, QStringLiteral("1234ABCD"), &context,
                               [&](bool o, const QString& e) { done = true; ok = o; error = e; });
    QTRY_VERIFY(done);
    QVERIFY(!ok);
    QVERIFY(error.contains(QLatin1String("administrator")));
    QVERIFY(log.openSystem(QString::fromLatin1(DeepDiagnosis::kPerfLogEntryKey)).id.isEmpty());

    // the prompt was declined (the elevator's error)
    elevator.answer = -1;
    elevator.error = QStringLiteral("The operation was canceled by the user.");
    done = false;
    DeepDiagnosis::joinPerfLog(elevator, QStringLiteral("C:/launcher.exe"), log, QStringLiteral("1234ABCD"), &context,
                               [&](bool o, const QString& e) { done = true; ok = o; error = e; });
    QTRY_VERIFY(done);
    QVERIFY(!ok);
    QCOMPARE(error, elevator.error);

    // done: the launcher's own command with the player's SID, and the change log has it
    elevator.answer = 0;
    elevator.error.clear();
    done = false;
    DeepDiagnosis::joinPerfLog(elevator, QStringLiteral("C:/launcher.exe"), log, QStringLiteral("1234ABCD"), &context,
                               [&](bool o, const QString& e) { done = true; ok = o; error = e; });
    QTRY_VERIFY(done);
    QVERIFY2(ok, qPrintable(error));
    QCOMPARE(elevator.program, QStringLiteral("C:/launcher.exe"));
    QCOMPARE(elevator.args.size(), 3);
    QCOMPARE(elevator.args.at(0), QString::fromLatin1(PerfLogGroup::kCommand));
    QCOMPARE(elevator.args.at(1), QStringLiteral("add"));
    QVERIFY(elevator.args.at(2).startsWith(QLatin1String("S-1-5-")));
    const TuningLog::Entry e = log.openSystem(QString::fromLatin1(DeepDiagnosis::kPerfLogEntryKey));
    QVERIFY(!e.id.isEmpty());
    // a second join does not record it twice
    done = false;
    DeepDiagnosis::joinPerfLog(elevator, QStringLiteral("C:/launcher.exe"), log, QStringLiteral("1234ABCD"), &context,
                               [&](bool o, const QString&) { done = true; ok = o; });
    QTRY_VERIFY(done);
    QCOMPARE(log.entries(QStringLiteral("1234ABCD")).size(), 1);

    // the way back
    done = false;
    DeepDiagnosis::leavePerfLog(elevator, QStringLiteral("C:/launcher.exe"), log, e.id, &context,
                                [&](bool o, const QString& err) { done = true; ok = o; error = err; });
    QTRY_VERIFY(done);
    QVERIFY(ok);
    QCOMPARE(elevator.args.at(1), QStringLiteral("remove"));
    QVERIFY(log.openSystem(QString::fromLatin1(DeepDiagnosis::kPerfLogEntryKey)).id.isEmpty());
#else
    QSKIP("Windows only");
#endif
}

void TestDeepDiag::membershipIsOnlyRead()
{
#ifdef Q_OS_WIN
    QVERIFY(PerfLogGroup::currentUserSid().startsWith(QLatin1String("S-1-5-")));
    QVERIFY(!PerfLogGroup::groupName().isEmpty());
    const PerfLogGroup::Membership before = PerfLogGroup::membership();
    QVERIFY(before != PerfLogGroup::Membership::Unknown);
    // "check" answers in or not, and changes nothing
    const int check = PerfLogGroup::runCommand(QStringLiteral("check"), PerfLogGroup::currentUserSid());
    QVERIFY(check == 0 || check == 4);
    QCOMPARE(check == 0, before != PerfLogGroup::Membership::No);
    QCOMPARE(PerfLogGroup::membership(), before);
#else
    QCOMPARE(PerfLogGroup::membership(), PerfLogGroup::Membership::Unknown);
    QVERIFY(!PerfLogGroup::canTrace());
#endif
}

void TestDeepDiag::presentWatchStartsOrSaysWhyNot()
{
    PresentWatch::stopLeftover(); // harmless with none
    PresentWatch w;
    QString error;
    const PresentWatch::Start s = w.start(&error);
#ifdef Q_OS_WIN
    if (!PerfLogGroup::canTrace()) {
        QCOMPARE(s, PresentWatch::Start::NoPermission);
        QVERIFY(!w.running());
    } else {
        QVERIFY2(s == PresentWatch::Start::Started, qPrintable(error));
        QVERIFY(w.running());
        w.notePids({QCoreApplication::applicationPid()});
        QTest::qWait(300);
        const PresentWatch::Counts c = w.stop(); // nothing presented by this program
        QVERIFY(!w.running());
        QCOMPARE(c.exclusiveFlip, quint64(0));
    }
#else
    QCOMPARE(s, PresentWatch::Start::NotSupported);
#endif
    QCOMPARE(w.stop().presents(), quint64(0)); // stopping twice is harmless
}

// larp (a copy of fake-xsemu) plays an armed session: DRED reaches it, the report has the detail, and the
// next session is a usual one
void TestDeepDiag::aDiagnosedSessionHasDredAndItsDetail()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    QTemporaryDir root;
    qputenv("XSEMU_RUNNERS_DIR", root.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XSEMU_LAUNCHER_DATA", root.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XCL_DATA_ROOT", root.filePath(QStringLiteral("xcl")).toUtf8());
    qputenv("QT_QPA_PLATFORM", "windows");
    qputenv("FAKE_XSEMU_AWAY", "1");
    qputenv("FAKE_XSEMU_SCENARIO", "larp_crash");
    const QString dump = root.filePath(QStringLiteral("env"));
    QDir().mkpath(dump);
    qputenv("FAKE_XSEMU_ENV_DUMP", dump.toUtf8());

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
    qputenv("FAKE_XSEMU_CRASHES_LOG", QDir(spec.homeDir()).filePath(QStringLiteral("data/%1/crashes.log").arg(game.xboxTitleId)).toUtf8());

    AppSettings settings(root.filePath(QStringLiteral("settings.ini")));
    settings.setLaunchNeedMb(0);
    settings.setGameOverride(game.titleId(), QStringLiteral("runner"), QStringLiteral("larp"));
    ProcessGate gate;
    RunnerManager runners;
    EmulatorController emu(settings, gate);
    emu.setRunners(&runners);
    const auto play = [&]() -> QJsonObject {
        QSignalSpy exited(&emu, &EmulatorController::exited);
        QString error;
        if (!emu.start(game, 0, &error)) {
            qWarning() << error;
            return {};
        }
        if (!exited.wait(20000))
            return {};
        return exited.first().first().value<EmulatorController::ExitInfo>().report;
    };
    const QString envFile = QDir(dump).filePath(QStringLiteral("larp.env"));
    const auto larpEnv = [&] {
        QFile f(envFile);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split(QLatin1Char('\n')) : QStringList{};
    };

    DeepDiagnosis::arm(settings, game.titleId());
    const QJsonObject r = play();
    QVERIFY(!r.isEmpty());
    QVERIFY(!DeepDiagnosis::armed(settings, game.titleId())); // one session
    QVERIFY(larpEnv().contains(QStringLiteral("LARP_D3D12_DRED=1")));
    const QJsonObject deep = r.value(QStringLiteral("deep")).toObject();
    QVERIFY(!deep.isEmpty());
    QVERIFY(deep.value(QStringLiteral("dred")).toBool());
    QCOMPARE(deep.value(QStringLiteral("vram")).toObject().value(QStringLiteral("everyMs")).toInt(), DeepDiagnosis::kPollMs);
    const QString state = deep.value(QStringLiteral("present")).toObject().value(QStringLiteral("state")).toString();
    QVERIFY2(PerfLogGroup::canTrace() ? state == QLatin1String("measured") : state == QLatin1String("noPermission"), qPrintable(state));
    QCOMPARE(SessionReport::load(qEnvironmentVariable("XSEMU_LAUNCHER_DATA"), game.titleId()), r);
    // the report of a diagnosed session does not offer another
    QCOMPARE(DeepDiagnosis::pending(settings, game.titleId(), r, {}), DeepDiagnosis::Offer::None);

    QFile::remove(envFile);
    const QJsonObject usual = play();
    QVERIFY(!usual.isEmpty());
    QVERIFY(!usual.contains(QStringLiteral("deep")));
    QVERIFY(!larpEnv().contains(QStringLiteral("LARP_D3D12_DRED=1")));
#else
    QSKIP("needs fake-xsemu and Windows");
#endif
}

QTEST_MAIN(TestDeepDiag)
#include "tst_deepdiag.moc"
