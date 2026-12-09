// XSEmu Reloaded: the launcher steps aside while a game runs (QuietMode): a lower priority, no
// animations, no bar over the game unless asked, and a cost under half a core.
#include "AppSettings.h"
#include "app/Services.h"
#include "shell/FloatingBar.h"
#include "shell/MainWindow.h"
#include "theme/Theme.h"
#include "DevFixtures.h"
#include "EmulatorController.h"
#include "Library.h"
#include "ProcessGate.h"
#include "QuietMode.h"
#include "Runner.h"
#include "RunnerManager.h"
#include "widgets/Badge.h"
#include "widgets/QuietGate.h"

#include <QAbstractAnimation>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
#ifdef Q_OS_WIN
qint64 cpuMs()
{
    FILETIME created, exited, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        return -1;
    const auto ms = [](const FILETIME& f) { return qint64((quint64(f.dwHighDateTime) << 32 | f.dwLowDateTime) / 10000); };
    return ms(kernel) + ms(user);
}
#endif

// waits without a busy loop (QTest::qWait polls every few ms, which would be measured as the launcher's)
void idleFor(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

// which objects get timer events (and how many) while it watches: what the launcher still does
class TimerCensus : public QObject {
public:
    QHash<QString, int> counts;
    bool eventFilter(QObject* o, QEvent* e) override
    {
        if (e->type() == QEvent::Timer) {
            QString who = QString::fromLatin1(o->metaObject()->className());
            if (!o->objectName().isEmpty())
                who += QLatin1Char('#') + o->objectName();
            if (const auto* t = qobject_cast<QTimer*>(o))
                who += QStringLiteral("/%1ms").arg(t->interval());
            for (QObject* p = o->parent(); p; p = p->parent()) {
                who += QLatin1Char('<') + QString::fromLatin1(p->metaObject()->className());
                break;
            }
            ++counts[who];
        }
        return false;
    }
    QString text() const
    {
        QStringList lines;
        for (auto it = counts.cbegin(); it != counts.cend(); ++it)
            lines << QStringLiteral("%1 x%2").arg(it.key()).arg(it.value());
        lines.sort();
        return lines.join(QStringLiteral("; "));
    }
};

int runningAnimations(const QObject* root)
{
    int n = 0;
    for (const QAbstractAnimation* a : root->findChildren<QAbstractAnimation*>())
        n += a->state() == QAbstractAnimation::Running ? 1 : 0;
    return n;
}
} // namespace

class TestQuiet : public QObject
{
    Q_OBJECT
    QTemporaryDir m_root;
#ifdef XSEMU_FAKE_EMULATOR_PATH
    // larp v1.2.4 played by a copy of fake-xsemu, its window real but placed off every screen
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
    struct Run {
        ProcessGate gate;
        RunnerManager runners;
        EmulatorController emu;
        explicit Run(AppSettings& s)
            : emu(s, gate)
        {
            emu.setRunners(&runners);
        }
    };
    std::unique_ptr<AppSettings> settingsFor(const Game& game)
    {
        auto settings = std::make_unique<AppSettings>(m_root.filePath(QStringLiteral("settings-%1.ini").arg(++m_settingsCount)));
        settings->setLaunchNeedMb(0);
        settings->setGameOverride(game.titleId(), QStringLiteral("runner"), QStringLiteral("larp"));
        return settings;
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
#endif

private slots:
    void initTestCase();
    void cleanup();
    void enterLowersAndLeaveRestores();
    void leaveRestoresWhatWasThere();
    void enterTwiceLeaveOnce();
    void quietFollowsTheRun();
    void badgeStopsBreathing();
    void gateHoldsWhileAwayAndCatchesUp();
    void costStaysUnderHalfACore();
};

void TestQuiet::initTestCase()
{
    qputenv("XSEMU_RUNNERS_DIR", m_root.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XSEMU_LAUNCHER_DATA", m_root.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XCL_DATA_ROOT", m_root.filePath(QStringLiteral("xcl")).toUtf8());
    qputenv("FAKE_XSEMU_SCENARIO", "ok");
    // the fake game draws into a real window (the launcher finds it as it finds larp's), off every screen
    qputenv("QT_QPA_PLATFORM", "windows");
    qputenv("FAKE_XSEMU_AWAY", "1");
}

void TestQuiet::cleanup()
{
    QuietMode::leave();
    QuietMode::setInFront(true);
#ifdef Q_OS_WIN
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
#endif
}

void TestQuiet::enterLowersAndLeaveRestores()
{
    QVERIFY(!QuietMode::active());
    QuietMode::enter();
    QVERIFY(QuietMode::active());
#ifdef Q_OS_WIN
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(BELOW_NORMAL_PRIORITY_CLASS));
#endif
    QuietMode::leave();
    QVERIFY(!QuietMode::active());
#ifdef Q_OS_WIN
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(NORMAL_PRIORITY_CLASS));
#endif
}

void TestQuiet::leaveRestoresWhatWasThere()
{
#ifdef Q_OS_WIN
    QVERIFY(SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS));
    QuietMode::enter();
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(BELOW_NORMAL_PRIORITY_CLASS));
    QuietMode::leave();
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(ABOVE_NORMAL_PRIORITY_CLASS));
#else
    QSKIP("the process priority is Windows only");
#endif
}

void TestQuiet::enterTwiceLeaveOnce()
{
    QuietMode::enter();
    QuietMode::enter();
    QuietMode::leave();
    QVERIFY(!QuietMode::active());
#ifdef Q_OS_WIN
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(NORMAL_PRIORITY_CLASS));
#endif
}

void TestQuiet::quietFollowsTheRun()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    const Game game = installFakeLarp();
    QVERIFY(game.isValid());
    auto settings = settingsFor(game);
    Run run(*settings);
    QString error;
    QVERIFY2(run.emu.start(game, 0, &error), qPrintable(error));
    QVERIFY(waitFor([&] { return run.emu.state() == EmulatorController::State::Running; }, 15000));
    QVERIFY(QuietMode::active());
    run.emu.stop();
    QVERIFY(waitFor([&] { return run.emu.state() == EmulatorController::State::Idle; }, 15000));
    QVERIFY(!QuietMode::active());
#else
    QSKIP("needs fake-xsemu and Windows");
#endif
}

void TestQuiet::badgeStopsBreathing()
{
    Badge badge(QStringLiteral("Playing"));
    badge.setPulse(true);
    if (runningAnimations(&badge) == 0)
        QSKIP("animations are off on this PC (reduced motion)");
    QuietMode::enter();
    QCOMPARE(runningAnimations(&badge), 0);
    QuietMode::leave();
    QCOMPARE(runningAnimations(&badge), 1);
}

void TestQuiet::gateHoldsWhileAwayAndCatchesUp()
{
    QWidget page;
    int refreshed = 0;
    auto* gate = new QuietGate(&page, [&refreshed] { ++refreshed; });
    // no game: every request goes through at once
    gate->request();
    QCOMPARE(refreshed, 1);
    // a game runs and the player is in it: requests wait, and only one is owed
    QuietMode::setInFront(false);
    QuietMode::enter();
    gate->request();
    gate->request();
    QCOMPARE(refreshed, 1);
    // back in the launcher: one refresh for all of them
    QuietMode::setInFront(true);
    QCOMPARE(refreshed, 2);
    // in the launcher while the game runs: as before
    gate->request();
    QCOMPARE(refreshed, 3);
    // the game ends while the player was away: caught up as well
    QuietMode::setInFront(false);
    gate->request();
    QuietMode::leave();
    QCOMPARE(refreshed, 4);
}

// The whole launcher (its services and main window) while larp plays in its own window and the player
// is in the game: under half a percent of one core on average from second 2 to second 10, and none of
// its windows over the game. The target holds for Release builds (or XSEMU_QUIET_STRICT=1); a Debug
// build only reports the number, as unoptimised Qt says nothing about what ships.
void TestQuiet::costStaysUnderHalfACore()
{
#if defined(XSEMU_FAKE_EMULATOR_PATH) && defined(Q_OS_WIN)
    const Game game = installFakeLarp();
    QVERIFY(game.isValid());
    qputenv("FAKE_XSEMU_FPS_TITLE", "1");
    Theme::instance().install(*qApp);
    auto s = std::make_unique<Services>();
    s->settings.setLaunchNeedMb(0);
    s->settings.setFirstLaunchDone(true);
    s->settings.setGameFolders({m_root.filePath(QStringLiteral("games"))});
    s->settings.setGameOverride(game.titleId(), QStringLiteral("runner"), QStringLiteral("larp"));
    auto w = std::make_unique<MainWindow>(*s);
    w->resize(1280, 800);
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
    QString error;
    QVERIFY2(s->emulator.start(game, 0, &error), qPrintable(error));
    QVERIFY(waitFor([&] { return s->emulator.state() == EmulatorController::State::Running; }, 15000));
    QVERIFY(QuietMode::active());
    QuietMode::setInFront(false); // the player is in the game
    idleFor(2000);
    TimerCensus census;
    qApp->installEventFilter(&census);
    const qint64 cpu0 = cpuMs();
    QElapsedTimer wall;
    wall.start();
    idleFor(20000); // GetProcessTimes counts in 15.6 ms steps: 20 s makes one step 0.08%
    const qint64 cpu = cpuMs() - cpu0;
    const qint64 ms = wall.elapsed();
    qApp->removeEventFilter(&census);
    QCOMPARE(s->emulator.state(), EmulatorController::State::Running);
    // nothing of the launcher's over the game: the main window stays behind it, and the bar was not asked for
    QVERIFY(!w->floatingBar()->isVisible());
    for (QWidget* top : QApplication::topLevelWidgets())
        QVERIFY2(top == w.get() || !top->isVisible(), qPrintable(top->metaObject()->className()));
    s->emulator.stop();
    QVERIFY(waitFor([&] { return s->emulator.state() == EmulatorController::State::Idle; }, 15000));
    qunsetenv("FAKE_XSEMU_FPS_TITLE");
    const double share = 100.0 * double(cpu) / double(ms);
    qInfo("launcher while larp plays: %lld ms of CPU in %lld ms, %.3f%% of one core", cpu, ms, share);
    qInfo("timers while it played: %s", qPrintable(census.text()));
#ifdef QT_NO_DEBUG
    const bool strict = true;
#else
    const bool strict = qEnvironmentVariableIntValue("XSEMU_QUIET_STRICT") == 1;
#endif
    if (strict)
        QVERIFY2(share < 0.5, qPrintable(QStringLiteral("%1% of one core").arg(share, 0, 'f', 3)));
#else
    QSKIP("needs fake-xsemu and Windows");
#endif
}

QTEST_MAIN(TestQuiet)
#include "tst_quiet.moc"
