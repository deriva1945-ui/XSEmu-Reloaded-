// XSEmu Reloaded: the game's pause by freezing its processes (GamePause): the states, the time left out
// of the time played, the thaw when it goes, and Close the game from a pause.
#include "AppSettings.h"
#include "DevFixtures.h"
#include "EmulatorController.h"
#include "GamePause.h"
#include "Library.h"
#include "ProcessGate.h"
#include "Runner.h"
#include "RunnerManager.h"
#include "shell/PauseMenu.h"
#include "widgets/Text.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

namespace {
// what the freezer was asked, in order ("s 10", "r 10"), and which pids it refuses
struct Log {
    QStringList calls;
    QList<qint64> refuse;
};
class FakeFreezer : public ProcessFreezer {
public:
    explicit FakeFreezer(std::shared_ptr<Log> log)
        : m_log(std::move(log))
    {
    }
    bool suspend(qint64 pid) override
    {
        if (m_log->refuse.contains(pid))
            return false;
        m_log->calls << QStringLiteral("s %1").arg(pid);
        return true;
    }
    bool resume(qint64 pid) override
    {
        m_log->calls << QStringLiteral("r %1").arg(pid);
        return true;
    }

private:
    std::shared_ptr<Log> m_log;
};
} // namespace

class TestGamePause : public QObject
{
    Q_OBJECT
    QTemporaryDir m_root;
    qint64 m_now = 0;
    GamePause::Clock clock()
    {
        return [this] { return m_now; };
    }

#ifdef XSEMU_FAKE_EMULATOR_PATH
    // larp v1.2.4 played by a copy of fake-xsemu (as in tst_quiet)
    Game installFakeLarp()
    {
        const RunnerSpec& spec = *Runners::find(QStringLiteral("larp"));
        const QString exe = QDir(spec.installDir()).filePath(spec.executable);
        QDir().mkpath(QFileInfo(exe).absolutePath());
        QFile::remove(exe);
        if (!QFile::copy(QStringLiteral(XSEMU_FAKE_EMULATOR_PATH), exe))
            return {};
        QFile rec(QDir(spec.dataDir()).filePath(QStringLiteral("runner.json")));
        if (!rec.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return {};
        rec.write(QJsonDocument(QJsonObject{{QStringLiteral("id"), spec.id}, {QStringLiteral("version"), QStringLiteral("v1.2.4")},
                                            {QStringLiteral("executable"), spec.executable}})
                      .toJson());
        rec.close();
        const QString games = m_root.filePath(QStringLiteral("games"));
        if (!QFileInfo::exists(games) && !DevFixtures::materialize(QStringLiteral(XSEMU_FIXTURES_DIR "/games"), games))
            return {};
        for (const Game& g : Library::scan({games}, 3, false)) {
            if (g.title() == QLatin1String("Signal Garden"))
                return g;
        }
        return {};
    }
    static bool waitFor(const std::function<bool()>& done, int ms)
    {
        QElapsedTimer t;
        t.start();
        while (!done() && t.elapsed() < ms)
            QTest::qWait(50);
        return done();
    }
    int m_settingsCount = 0;
    std::unique_ptr<AppSettings> settingsFor(const Game& game)
    {
        auto settings = std::make_unique<AppSettings>(m_root.filePath(QStringLiteral("settings-%1.ini").arg(++m_settingsCount)));
        settings->setLaunchNeedMb(0);
        settings->setGameOverride(game.titleId(), QStringLiteral("runner"), QStringLiteral("larp"));
        settings->setGamePause(true);
        return settings;
    }
#endif

private slots:
    void initTestCase();
    void pauseAndResume();
    void neverFreezesTheLauncher();
    void allOrNothing();
    void pausedTimeLeftOut();
    void limit();
    void destructorThaws();
    void resetThaws();
    void settingOffByDefault();
    void controllerFreezesOnlyWhenOn();
    void closeFromPauseThawsFirst();
    void controllerThawsWhenItGoes();
    void realFreezeOfTheRun();
    void menuOffersPause();
};

void TestGamePause::initTestCase()
{
    qputenv("XSEMU_RUNNERS_DIR", m_root.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XSEMU_LAUNCHER_DATA", m_root.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XCL_DATA_ROOT", m_root.filePath(QStringLiteral("xcl")).toUtf8());
    qputenv("FAKE_XSEMU_SCENARIO", "ok");
    // the fake game draws into a real window (found as larp's is), off every screen (as in tst_quiet)
    qputenv("QT_QPA_PLATFORM", "windows");
    qputenv("FAKE_XSEMU_AWAY", "1");
}

void TestGamePause::pauseAndResume()
{
    auto log = std::make_shared<Log>();
    GamePause p(std::make_unique<FakeFreezer>(log), clock());
    QVERIFY(!p.paused());
    QVERIFY(p.resume()); // nothing frozen: nothing to do
    QVERIFY(log->calls.isEmpty());
    QCOMPARE(p.pause({100, 101, 102}, 1), GamePause::Result::Paused);
    QVERIFY(p.paused());
    QCOMPARE(p.frozen(), (QList<qint64>{100, 101, 102}));
    QCOMPARE(p.pause({100, 101, 102}, 1), GamePause::Result::AlreadyPaused);
    QVERIFY(p.resume());
    QVERIFY(!p.paused());
    // frozen root first, thawed last frozen first
    QCOMPARE(log->calls, (QStringList{QStringLiteral("s 100"), QStringLiteral("s 101"), QStringLiteral("s 102"),
                                      QStringLiteral("r 102"), QStringLiteral("r 101"), QStringLiteral("r 100")}));
    QCOMPARE(p.pause({}, 1), GamePause::Result::NothingToPause);
    QVERIFY(!p.paused());
}

void TestGamePause::neverFreezesTheLauncher()
{
    auto log = std::make_shared<Log>();
    GamePause p(std::make_unique<FakeFreezer>(log), clock());
    // the launcher's own pid, and the system's (0, 4), are never asked for
    QCOMPARE(p.pause({0, 4, 777, 200}, 777), GamePause::Result::Paused);
    QCOMPARE(log->calls, QStringList{QStringLiteral("s 200")});
    p.resume();
    log->calls.clear();
    QCOMPARE(p.pause({777}, 777), GamePause::Result::NothingToPause);
    QVERIFY(log->calls.isEmpty());
    // the system freezer refuses the launcher too, whoever asks
    QVERIFY(!systemFreezer()->suspend(QCoreApplication::applicationPid()));
}

void TestGamePause::allOrNothing()
{
    auto log = std::make_shared<Log>();
    log->refuse = {102};
    GamePause p(std::make_unique<FakeFreezer>(log), clock());
    QCOMPARE(p.pause({100, 101, 102}, 1), GamePause::Result::Failed);
    QVERIFY(!p.paused());
    QCOMPARE(log->calls, (QStringList{QStringLiteral("s 100"), QStringLiteral("s 101"), QStringLiteral("r 101"), QStringLiteral("r 100")}));
    QCOMPARE(p.pausedMs(), 0);
}

void TestGamePause::pausedTimeLeftOut()
{
    auto log = std::make_shared<Log>();
    m_now = 1000;
    GamePause p(std::make_unique<FakeFreezer>(log), clock());
    QCOMPARE(p.playedMs(60000), 60000);
    QCOMPARE(p.pause({10}, 1), GamePause::Result::Paused);
    m_now += 30000;
    QCOMPARE(p.currentPauseMs(), 30000);
    QCOMPARE(p.pausedMs(), 30000);           // the pause now counts while it lasts
    QCOMPARE(p.playedMs(90000), 60000);
    p.resume();
    QCOMPARE(p.currentPauseMs(), 0);
    m_now += 10000;
    QCOMPARE(p.pausedMs(), 30000);           // the time after the pause is played time
    QCOMPARE(p.pause({10}, 1), GamePause::Result::Paused);
    m_now += 5000;
    p.resume();
    QCOMPARE(p.pausedMs(), 35000);           // pauses add up
    QCOMPARE(p.playedMs(20000), 0);          // never below zero
    // a pause that failed counts nothing
    log->refuse = {10};
    QCOMPARE(p.pause({10}, 1), GamePause::Result::Failed);
    m_now += 5000;
    QCOMPARE(p.pausedMs(), 35000);
}

void TestGamePause::limit()
{
    auto log = std::make_shared<Log>();
    GamePause p(std::make_unique<FakeFreezer>(log), clock());
    QCOMPARE(p.limitMs(), 0); // none by default
    p.pause({10}, 1);
    m_now += 24 * 3600 * 1000LL;
    QVERIFY(!p.overLimit());
    p.resume();
    p.setLimitMs(60000);
    QVERIFY(!p.overLimit()); // not paused
    p.pause({10}, 1);
    m_now += 59999;
    QVERIFY(!p.overLimit());
    m_now += 1;
    QVERIFY(p.overLimit());
    p.setLimitMs(-5);
    QCOMPARE(p.limitMs(), 0);
}

void TestGamePause::destructorThaws()
{
    auto log = std::make_shared<Log>();
    {
        GamePause p(std::make_unique<FakeFreezer>(log), clock());
        p.pause({10, 11}, 1);
    }
    QCOMPARE(log->calls, (QStringList{QStringLiteral("s 10"), QStringLiteral("s 11"), QStringLiteral("r 11"), QStringLiteral("r 10")}));
    log->calls.clear();
    {
        GamePause p(std::make_unique<FakeFreezer>(log), clock());
        p.pause({10}, 1);
        p.resume();
    }
    // thawed once, not twice
    QCOMPARE(log->calls, (QStringList{QStringLiteral("s 10"), QStringLiteral("r 10")}));
}

void TestGamePause::resetThaws()
{
    auto log = std::make_shared<Log>();
    GamePause p(std::make_unique<FakeFreezer>(log), clock());
    p.pause({10}, 1);
    m_now += 4000;
    p.reset();
    QVERIFY(!p.paused());
    QCOMPARE(p.pausedMs(), 0);
    QCOMPARE(log->calls.last(), QStringLiteral("r 10"));
}

void TestGamePause::settingOffByDefault()
{
    AppSettings s(m_root.filePath(QStringLiteral("defaults.ini")));
    QVERIFY(!s.gamePause());
    QCOMPARE(s.gamePauseLimitMinutes(), 0);
    s.setGamePause(true);
    s.setGamePauseLimitMinutes(30);
    QVERIFY(s.gamePause());
    QCOMPARE(s.gamePauseLimitMinutes(), 30);
    s.setGamePauseLimitMinutes(-3);
    QCOMPARE(s.gamePauseLimitMinutes(), 0);
}

void TestGamePause::controllerFreezesOnlyWhenOn()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    const Game game = installFakeLarp();
    QVERIFY(!game.folder.isEmpty());
    auto settings = settingsFor(game);
    settings->setGamePause(false);
    ProcessGate gate;
    RunnerManager runners;
    EmulatorController emu(*settings, gate);
    emu.setRunners(&runners);
    auto log = std::make_shared<Log>();
    emu.setFreezer(std::make_unique<FakeFreezer>(log));
    QVERIFY(!emu.canFreeze()); // nothing runs
    QString error;
    QVERIFY2(emu.start(game, 0, &error), qPrintable(error));
    QVERIFY(waitFor([&] { return emu.state() == EmulatorController::State::Running; }, 15000));
    QVERIFY(!emu.canFreeze()); // the setting is off
    QVERIFY(!emu.freeze());
    QVERIFY(log->calls.isEmpty());
    settings->setGamePause(true);
    QVERIFY(emu.canFreeze());
    QVERIFY(emu.freeze());
    QVERIFY(emu.frozen());
    QCOMPARE(emu.state(), EmulatorController::State::Paused);
    QVERIFY(emu.unfreeze());
    QVERIFY(!emu.frozen());
    QCOMPARE(emu.state(), EmulatorController::State::Running);
    emu.stop();
    QVERIFY(waitFor([&] { return emu.state() == EmulatorController::State::Idle; }, 15000));
#else
    QSKIP("needs fake-xsemu on Windows");
#endif
}

void TestGamePause::closeFromPauseThawsFirst()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    const Game game = installFakeLarp();
    QVERIFY(!game.folder.isEmpty());
    auto settings = settingsFor(game);
    ProcessGate gate;
    RunnerManager runners;
    EmulatorController emu(*settings, gate);
    emu.setRunners(&runners);
    auto log = std::make_shared<Log>();
    emu.setFreezer(std::make_unique<FakeFreezer>(log));
    QString error;
    QVERIFY2(emu.start(game, 0, &error), qPrintable(error));
    QVERIFY(waitFor([&] { return emu.state() == EmulatorController::State::Running; }, 15000));
    QVERIFY(emu.freeze());
    const QStringList frozen = log->calls;
    QVERIFY(!frozen.isEmpty());
    // the run is thawed the moment Close the game is asked, before its window is asked to close
    QStringList atStopping;
    connect(&emu, &EmulatorController::stateChanged, this, [&](EmulatorController::State s) {
        if (s == EmulatorController::State::Stopping)
            atStopping = log->calls;
    });
    std::optional<EmulatorController::ExitInfo> exit;
    connect(&emu, &EmulatorController::exited, this, [&](const EmulatorController::ExitInfo& e) { exit = e; });
    emu.stop();
    QCOMPARE(atStopping.size(), frozen.size() * 2);
    QVERIFY(atStopping.last().startsWith(QLatin1String("r ")));
    QVERIFY(!emu.frozen());
    QVERIFY(waitFor([&] { return exit.has_value(); }, 15000));
    QCOMPARE(exit->kind, EmulatorController::ExitInfo::Kind::Stopped);
#else
    QSKIP("needs fake-xsemu on Windows");
#endif
}

void TestGamePause::controllerThawsWhenItGoes()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    const Game game = installFakeLarp();
    QVERIFY(!game.folder.isEmpty());
    auto settings = settingsFor(game);
    auto log = std::make_shared<Log>();
    {
        ProcessGate gate;
        RunnerManager runners;
        EmulatorController emu(*settings, gate);
        emu.setRunners(&runners);
        emu.setFreezer(std::make_unique<FakeFreezer>(log));
        QString error;
        QVERIFY2(emu.start(game, 0, &error), qPrintable(error));
        QVERIFY(waitFor([&] { return emu.state() == EmulatorController::State::Running; }, 15000));
        QVERIFY(emu.freeze());
    }
    QVERIFY(!log->calls.isEmpty());
    QVERIFY(log->calls.last().startsWith(QLatin1String("r ")));
    QCOMPARE(log->calls.filter(QStringLiteral("r ")).size(), log->calls.filter(QStringLiteral("s ")).size());
#else
    QSKIP("needs fake-xsemu on Windows");
#endif
}

void TestGamePause::realFreezeOfTheRun()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    const Game game = installFakeLarp();
    QVERIFY(!game.folder.isEmpty());
    auto settings = settingsFor(game);
    ProcessGate gate;
    RunnerManager runners;
    EmulatorController emu(*settings, gate);
    emu.setRunners(&runners);
    QString error;
    QVERIFY2(emu.start(game, 0, &error), qPrintable(error));
    QVERIFY(waitFor([&] { return emu.state() == EmulatorController::State::Running; }, 15000));
    QElapsedTimer wall;
    wall.start();
    // ntdll's own suspend, on the fake runner's real process
    QVERIFY(emu.freeze());
    QTest::qWait(2200);
    QVERIFY(emu.pausedMs() >= 2000);
    QVERIFY(emu.unfreeze());
    std::optional<EmulatorController::ExitInfo> exit;
    connect(&emu, &EmulatorController::exited, this, [&](const EmulatorController::ExitInfo& e) { exit = e; });
    // frozen again and closed from there: it must thaw and close in order, not be killed
    QVERIFY(emu.freeze());
    emu.stop();
    QVERIFY(waitFor([&] { return exit.has_value(); }, 15000));
    QCOMPARE(exit->kind, EmulatorController::ExitInfo::Kind::Stopped);
    QVERIFY(!exit->killed);
    // the time frozen is not time played
    QVERIFY2(exit->playedSeconds <= (wall.elapsed() - 2000) / 1000, qPrintable(QString::number(exit->playedSeconds)));
#else
    QSKIP("needs fake-xsemu on Windows");
#endif
}

void TestGamePause::menuOffersPause()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    const Game game = installFakeLarp();
    QVERIFY(!game.folder.isEmpty());
    auto settings = settingsFor(game);
    settings->setGamePause(false);
    ProcessGate gate;
    RunnerManager runners;
    EmulatorController emu(*settings, gate);
    emu.setRunners(&runners);
    auto log = std::make_shared<Log>();
    emu.setFreezer(std::make_unique<FakeFreezer>(log));
    QString error;
    QVERIFY2(emu.start(game, 0, &error), qPrintable(error));
    QVERIFY(waitFor([&] { return emu.state() == EmulatorController::State::Running; }, 15000));
    PauseMenu menu(emu);
    const QStringList plain{QStringLiteral("back"), QStringLiteral("stop"), QStringLiteral("force")};
    // off: no Pause in the menu
    menu.open(game.title());
    QCOMPARE(menu.actions(), plain);
    menu.hide();
    settings->setGamePause(true);
    menu.open(game.title());
    QCOMPARE(menu.actions(), (QStringList{QStringLiteral("back"), QStringLiteral("pause"), QStringLiteral("stop"), QStringLiteral("force")}));
    // Pause asks first, in a line, without a dialog: the first A only says what it may do
    QTest::keyClick(&menu, Qt::Key_Down);
    QCOMPARE(menu.currentAction(), QStringLiteral("pause"));
    auto* confirm = menu.findChild<Label*>(QStringLiteral("pauseConfirm"));
    QVERIFY(confirm);
    QVERIFY(!confirm->isVisibleTo(&menu));
    QTest::keyClick(&menu, Qt::Key_Return);
    QVERIFY(!emu.frozen());
    QVERIFY(confirm->isVisibleTo(&menu));
    QVERIFY(menu.isVisible());
    // moving away takes the question back
    QTest::keyClick(&menu, Qt::Key_Down);
    QVERIFY(!confirm->isVisibleTo(&menu));
    QTest::keyClick(&menu, Qt::Key_Up);
    QTest::keyClick(&menu, Qt::Key_Return);
    QTest::keyClick(&menu, Qt::Key_Return);
    QVERIFY(emu.frozen());
    // paused: the menu stays, with Resume first and chosen
    QVERIFY(menu.isVisible());
    QCOMPARE(menu.actions(), (QStringList{QStringLiteral("resume"), QStringLiteral("stop"), QStringLiteral("force")}));
    QCOMPARE(menu.currentAction(), QStringLiteral("resume"));
    // B (Escape) goes back to the game, which resumes it
    QTest::keyClick(&menu, Qt::Key_Escape);
    QVERIFY(!emu.frozen());
    QVERIFY(!menu.isVisible());
    // Close the game from the pause: thawed first, then closed
    QVERIFY(emu.freeze());
    menu.open(game.title());
    QCOMPARE(menu.currentAction(), QStringLiteral("resume"));
    QTest::keyClick(&menu, Qt::Key_Down);
    QCOMPARE(menu.currentAction(), QStringLiteral("stop"));
    QTest::keyClick(&menu, Qt::Key_Return);
    QVERIFY(!emu.frozen());
    QCOMPARE(emu.state(), EmulatorController::State::Stopping);
    QVERIFY(waitFor([&] { return emu.state() == EmulatorController::State::Idle; }, 15000));
#else
    QSKIP("needs fake-xsemu on Windows");
#endif
}

QTEST_MAIN(TestGamePause)
#include "tst_gamepause.moc"
