// XSEmu Reloaded, plan 3: Game details' "What happened" card, from the last larp session's report
// (SessionReport): the cause, the evidence and what to try; the crash doctor's remedy applied and
// taken back through GameTuning; "Save report" making the ZIP with the session's report in it.
// Plan 4: the overrides card's This PC row, its background scan and the Analyze my PC dialog.
#include "AppSettings.h"
#include "app/Services.h"
#include "shell/MainWindow.h"
#include "theme/Theme.h"
#include "DevFixtures.h"
#include "GameTuning.h"
#include "Library.h"
#include "Paths.h"
#include "Runner.h"
#include "RunnerManager.h"
#include "SessionReport.h"
#include "DeepDiagnosis.h"
#include "PerfLogGroup.h"
#include "RunnerSetup.h"
#include "TuningLog.h"
#include "PcScan.h"
#include "pages/GameDetailsPage.h"
#include "widgets/Button.h"
#include "widgets/Toggle.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

// file:// addresses the page opens (the ZIP's folder) land here instead of in Explorer
class UrlCatcher : public QObject {
    Q_OBJECT
public:
    QList<QUrl> opened;
public slots:
    void open(const QUrl& url) { opened << url; }
};

class TestWhatHappened : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void theCardSaysWhatHappened();
    void analyzeMyPc();
    void deepDiagnosisFromTheCard();
    void streamlineOfferedOnNvidiaOnly();

private:
    QTemporaryDir m_dir;
};

namespace {
QString shownText(QWidget* root)
{
    QStringList out;
    for (QLabel* l : root->findChildren<QLabel*>()) {
        if (l->isVisibleTo(root) && !l->text().isEmpty())
            out << l->text();
    }
    return out.join(QLatin1Char('\n'));
}

template <typename T> T* find(QWidget* root, const QString& name)
{
    for (T* w : root->findChildren<T*>(name)) {
        if (w->isVisibleTo(root))
            return w;
    }
    return nullptr;
}
}

void TestWhatHappened::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    qputenv("XSEMU_RUNNERS_DIR", m_dir.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XSEMU_LAUNCHER_DATA", m_dir.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XCL_DATA_ROOT", m_dir.filePath(QStringLiteral("xcl")).toUtf8());
    QVERIFY(DevFixtures::materialize(QStringLiteral(XSEMU_FIXTURES_DIR "/games"), m_dir.filePath(QStringLiteral("games"))));
    Theme::instance().install(*qApp);
}

void TestWhatHappened::theCardSaysWhatHappened()
{
    UrlCatcher catcher;
    QDesktopServices::setUrlHandler(QStringLiteral("file"), &catcher, "open");

    Services s;
    s.settings.setFirstLaunchDone(true);
    s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
    s.library.rescanNow();
    Game game;
    for (const Game& g : s.library.games()) {
        if (g.title() == QLatin1String("Signal Garden"))
            game = g;
    }
    QVERIFY(game.isValid());
    const QString larp = QStringLiteral("larp");
    const QString exe = m_dir.filePath(QStringLiteral("larp/bin/larp.exe"));
    QVERIFY(QDir().mkpath(QFileInfo(exe).absolutePath()));
    QFile program(exe);
    QVERIFY(program.open(QIODevice::WriteOnly));
    program.write("MZ");
    program.close();
    RunnerManager::Status installed;
    installed.state = RunnerManager::State::Installed;
    installed.installedVersion = Runners::find(larp)->pinnedVersion();
    installed.pinnedVersion = installed.installedVersion;
    installed.executable = exe;
    s.runners.simulateForScreenshot(larp, installed);
    s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), larp);

    // the last session: a crash in the game's code with an experimental switch on, which the rules name first
    SessionReport::Session session;
    session.titleId = game.titleId();
    session.runnerId = larp;
    session.endedBy = QStringLiteral("crash");
    session.exitCode = 0xC0000409u;
    session.runSeconds = 600;
    session.at = QDateTime::currentDateTime();
    session.loaded = {QStringLiteral("plugin FreeCam.dll")};
    session.riskyOn = {QStringLiteral("Preload (LARP_PRELOAD=1)")};
    session.crashesLog = m_dir.filePath(QStringLiteral("crashes.log"));
    QFile crashes(session.crashesLog);
    QVERIFY(crashes.open(QIODevice::WriteOnly));
    crashes.write("unix time 2, process 2\nlarp: unhandled exception 0xc0000409 at larp-image-0123.dll+0x20\n");
    crashes.close();
    QVERIFY(SessionReport::save(Paths::launcherDataDir(), game.titleId(), SessionReport::build(session)));
    // the crash doctor reads the same exit from the last run
    s.settings.setLastRun(game.titleId(), {{QStringLiteral("exitCode"), int(0xC0000409u)}, {QStringLiteral("runner"), larp}});

    MainWindow w(s);
    w.resize(1280, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showGameDetails(game);
    QApplication::processEvents();
    QWidget* card = w.gameDetailsPage()->findChild<QWidget*>(QStringLiteral("crashCard"));
    QVERIFY(card);
    QTRY_VERIFY(card->isVisibleTo(w.gameDetailsPage()));
    const QString text = shownText(card);
    QVERIFY2(text.contains(QStringLiteral("What happened")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("An experimental switch was on (possible)")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("larp-image-0123.dll")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("Preload")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("Turn off the experimental switches")), qPrintable(text));

    // the remedy goes through GameTuning, and comes back off the same way
    auto* apply = find<Button>(card, QStringLiteral("applyRemedy"));
    QVERIFY(apply);
    apply->click();
    QTRY_VERIFY(GameTuning::applied(s.settings, game.titleId(), QStringLiteral("crash")));
    QTRY_VERIFY(find<Button>(card, QStringLiteral("undoRemedy")));
    find<Button>(card, QStringLiteral("undoRemedy"))->click();
    QTRY_VERIFY(!GameTuning::applied(s.settings, game.titleId(), QStringLiteral("crash")));

    // "Save report": the ZIP of the logs, with the session's report in it; larp's own package is left out
    auto* save = find<Button>(card, QStringLiteral("saveReport"));
    QVERIFY(save);
    save->click();
    QWidget* dialog = nullptr;
    QTRY_VERIFY((dialog = w.findChild<QWidget*>(QStringLiteral("reportProblemDialog"))));
    for (Toggle* t : dialog->findChildren<Toggle*>())
        t->setChecked(false);
    auto* make = dialog->findChild<Button*>(QStringLiteral("makeReport"));
    QVERIFY(make);
    make->click();
    QString zip;
    QTRY_VERIFY(!(zip = [&] {
        const QFileInfoList list = QDir(Paths::logsDir(game.titleId())).entryInfoList({QStringLiteral("report-*.zip")}, QDir::Files);
        return list.isEmpty() ? QString() : list.first().absoluteFilePath();
    }()).isEmpty());
    QFile z(zip);
    QVERIFY(z.open(QIODevice::ReadOnly));
    QVERIFY(z.readAll().contains("session-report.json"));
    QVERIFY(!catcher.opened.isEmpty()); // the folder was "opened", into the catcher
    QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
    QTRY_VERIFY_WITH_TIMEOUT(!s.pcScanner.scanning(), 15000); // the details' background scan, done before the next test
}

void TestWhatHappened::analyzeMyPc()
{
    QFile::remove(PcScan::savedPath(Paths::launcherDataDir()));
    Services s;
    s.settings.setFirstLaunchDone(true);
    s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
    s.library.rescanNow();
    Game game;
    for (const Game& g : s.library.games()) {
        if (g.title() == QLatin1String("Signal Garden"))
            game = g;
    }
    QVERIFY(game.isValid());
    const QString larp = QStringLiteral("larp");
    RunnerManager::Status installed;
    installed.state = RunnerManager::State::Installed;
    installed.installedVersion = Runners::find(larp)->pinnedVersion();
    installed.pinnedVersion = installed.installedVersion;
    installed.executable = m_dir.filePath(QStringLiteral("larp/bin/larp.exe"));
    s.runners.simulateForScreenshot(larp, installed);
    s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), larp);
    QTRY_VERIFY_WITH_TIMEOUT(s.hardware.ready(), 15000);

    QSignalSpy done(&s.pcScanner, &PcScanner::finished);
    MainWindow w(s);
    w.resize(1280, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showGameDetails(game);
    // opening the launcher and the details checks in the background; with no scan saved, one scans and saves
    QTRY_VERIFY_WITH_TIMEOUT(!done.isEmpty() && !s.pcScanner.scanning(), 15000);
    QCOMPARE(done.at(0).at(0).toBool(), true);
    QVERIFY(QFile::exists(PcScan::savedPath(Paths::launcherDataDir())));
    QLabel* note = find<QLabel>(w.gameDetailsPage(), QStringLiteral("pcScanNote"));
    QVERIFY(note);
    QTRY_VERIFY2(note->text().startsWith(QStringLiteral("Analyzed")), qPrintable(note->text()));
    QCOMPARE(s.pcScanner.result().scannedAt.isValid(), true);

    Button* analyze = find<Button>(w.gameDetailsPage(), QStringLiteral("analyzePc"));
    QVERIFY(analyze);
    QTRY_VERIFY_WITH_TIMEOUT(!s.pcScanner.scanning(), 15000); // Quick Start's own check, if any
    done.clear();
    analyze->click();
    QWidget* dialog = nullptr;
    QTRY_VERIFY((dialog = w.findChild<QWidget*>(QStringLiteral("pcScanDialog"))) != nullptr);
    QVERIFY(done.wait(15000)); // asked by hand: a new scan
    QCOMPARE(done.takeFirst().at(0).toBool(), true);
    QApplication::processEvents();
    const QString text = shownText(dialog);
#ifdef Q_OS_WIN
    QVERIFY2(text.contains(QStringLiteral("Monitor:")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("Power plan:")), qPrintable(text));
#endif
    QVERIFY2(!text.contains(QStringLiteral("Analyzing this PC")), qPrintable(text));
}

// XSEmu Reloaded, plan 6: a crash with no clear cause offers a deep diagnosis of the next session, with
// its cost; armed, it can be called off; Not now is kept for that report. The first time, Performance Log
// Users is explained and asked through Windows' prompt (a stand-in here), and the change log keeps it.
namespace {
class StandInElevator : public RunnerSetup::Elevator {
public:
    QStringList* args;
    explicit StandInElevator(QStringList* a) : args(a) {}
    void run(const QString&, const QStringList& a, const QString&, QObject* context, std::function<void(int, const QString&)> done) override
    {
        *args = a;
        QTimer::singleShot(0, context, [done] { done(0, QString()); });
    }
};
}

void TestWhatHappened::deepDiagnosisFromTheCard()
{
    Services s;
    s.settings.setFirstLaunchDone(true);
    s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
    s.library.rescanNow();
    Game game;
    for (const Game& g : s.library.games()) {
        if (g.title() == QLatin1String("Signal Garden"))
            game = g;
    }
    QVERIFY(game.isValid());
    const QString larp = QStringLiteral("larp");
    const QString exe = m_dir.filePath(QStringLiteral("larp/bin/larp.exe"));
    QVERIFY(QDir().mkpath(QFileInfo(exe).absolutePath()));
    QFile program(exe);
    QVERIFY(program.open(QIODevice::WriteOnly));
    program.write("MZ");
    program.close();
    RunnerManager::Status installed;
    installed.state = RunnerManager::State::Installed;
    installed.installedVersion = Runners::find(larp)->pinnedVersion();
    installed.pinnedVersion = installed.installedVersion;
    installed.executable = exe;
    s.runners.simulateForScreenshot(larp, installed);
    s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), larp);
    s.settings.setPerfLogOffered(true);
    QStringList asked;
    s.runnerSetup.setElevator(std::make_unique<StandInElevator>(&asked));

    // a crash that left nothing to go on
    SessionReport::Session session;
    session.titleId = game.titleId();
    session.runnerId = larp;
    session.endedBy = QStringLiteral("crash");
    session.exitCode = 0xC0000005u;
    session.runSeconds = 300;
    session.at = QDateTime::currentDateTime();
    const QJsonObject report = SessionReport::build(session);
    QVERIFY(!report.value(QStringLiteral("diagnosis")).toObject().value(QStringLiteral("sure")).toBool());
    QVERIFY(SessionReport::save(Paths::launcherDataDir(), game.titleId(), report));

    MainWindow w(s);
    w.resize(1280, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showGameDetails(game);
    QApplication::processEvents();
    QWidget* card = w.gameDetailsPage()->findChild<QWidget*>(QStringLiteral("crashCard"));
    QVERIFY(card);
    QTRY_VERIFY(find<Button>(card, QStringLiteral("deepDiagnosisOn")));
    QVERIFY2(shownText(card).contains(QStringLiteral("about 1 %")), qPrintable(shownText(card)));

    find<Button>(card, QStringLiteral("deepDiagnosisOn"))->click();
    QTRY_VERIFY(find<Button>(card, QStringLiteral("deepDiagnosisOff")));
    QVERIFY(DeepDiagnosis::armed(s.settings, game.titleId()));
    QVERIFY(!w.findChild<QWidget*>(QStringLiteral("perfLogDialog"))); // asked before already
    find<Button>(card, QStringLiteral("deepDiagnosisOff"))->click();
    QTRY_VERIFY(find<Button>(card, QStringLiteral("deepDiagnosisOn")));
    QVERIFY(!DeepDiagnosis::armed(s.settings, game.titleId()));

    find<Button>(card, QStringLiteral("deepDiagnosisLater"))->click();
    QTRY_VERIFY(!find<Button>(card, QStringLiteral("deepDiagnosisOn")));
    QVERIFY(!DeepDiagnosis::armed(s.settings, game.titleId()));

    // the first time, with the account not in the group: explained, then asked through the prompt
    if (PerfLogGroup::membership() != PerfLogGroup::Membership::No) {
        DeepDiagnosis::disarm(s.settings, game.titleId());
        QSKIP("this account is in Performance Log Users already");
    }
    s.settings.clearGameOverride(game.titleId(), QString::fromLatin1(DeepDiagnosis::kDeclinedKey));
    s.settings.setPerfLogOffered(false);
    w.showGameDetails(game);
    QTRY_VERIFY(find<Button>(card, QStringLiteral("deepDiagnosisOn")));
    find<Button>(card, QStringLiteral("deepDiagnosisOn"))->click();
    QWidget* dialog = nullptr;
    QTRY_VERIFY((dialog = w.findChild<QWidget*>(QStringLiteral("perfLogDialog"))));
    QVERIFY(shownText(dialog).contains(QStringLiteral("Performance Log Users")));
    QVERIFY(s.settings.perfLogOffered());
    find<Button>(dialog, QStringLiteral("perfLogAdd"))->click();
    QTRY_VERIFY(!asked.isEmpty());
    QCOMPARE(asked.value(1), QStringLiteral("add"));
    QTRY_VERIFY(!TuningLog::Log(TuningLog::defaultPath()).openSystem(QString::fromLatin1(DeepDiagnosis::kPerfLogEntryKey)).id.isEmpty());
    DeepDiagnosis::disarm(s.settings, game.titleId());
}

// XSEmu Reloaded: NVIDIA Streamline (Streamline.h). Offered in one line, with its size, only while this
// game's choices need it, larp lacks it and the GPU is NVIDIA's; "Not now" takes the line away; nothing
// is downloaded here (the button that would is never pressed).
void TestWhatHappened::streamlineOfferedOnNvidiaOnly()
{
    Services s;
    s.settings.setFirstLaunchDone(true);
    s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
    s.library.rescanNow();
    Game game;
    for (const Game& g : s.library.games()) {
        if (g.title() == QLatin1String("Signal Garden"))
            game = g;
    }
    QVERIFY(game.isValid());
    const QString larp = QStringLiteral("larp");
    RunnerManager::Status installed;
    installed.state = RunnerManager::State::Installed;
    installed.installedVersion = Runners::find(larp)->pinnedVersion();
    installed.pinnedVersion = installed.installedVersion;
    installed.executable = m_dir.filePath(QStringLiteral("streamline-larp/Larp/bin/larp.exe"));
    s.runners.simulateForScreenshot(larp, installed);
    s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), larp);
    s.settings.setGameOverride(game.titleId(), QStringLiteral("fgBackend"), QStringLiteral("streamline"));
    QTRY_VERIFY_WITH_TIMEOUT(s.hardware.ready(), 15000);
    HardwareInfo amd;
    amd.gpuVendorId = 0x1002;
    s.hardware.simulate(amd);

    MainWindow w(s);
    w.resize(1280, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showGameDetails(game);
    QApplication::processEvents();
    QVERIFY(!find<QWidget>(w.gameDetailsPage(), QStringLiteral("streamlineOffer")));

    HardwareInfo nvidia;
    nvidia.gpuVendorId = 0x10DE;
    s.hardware.simulate(nvidia);
    w.showGameDetails(game);
    QWidget* offer = nullptr;
    QTRY_VERIFY((offer = find<QWidget>(w.gameDetailsPage(), QStringLiteral("streamlineOffer"))) != nullptr);
    QVERIFY2(shownText(offer).contains(QStringLiteral("263 MB")), qPrintable(shownText(offer)));
    QVERIFY2(shownText(offer).contains(QStringLiteral("NVIDIA")), qPrintable(shownText(offer)));

    // the choice that needs it gone: no line
    s.settings.setGameOverride(game.titleId(), QStringLiteral("fgBackend"), QVariant());
    w.showGameDetails(game);
    QTRY_VERIFY(!find<QWidget>(w.gameDetailsPage(), QStringLiteral("streamlineOffer")));
    // Not now takes the line away for this game
    s.settings.setGameOverride(game.titleId(), QStringLiteral("fgBackend"), QStringLiteral("streamline"));
    w.showGameDetails(game);
    QTRY_VERIFY((offer = find<QWidget>(w.gameDetailsPage(), QStringLiteral("streamlineOffer"))) != nullptr);
    Button* no = offer->findChild<Button*>(QStringLiteral("offerNo"));
    QVERIFY(no);
    no->click();
    QTRY_VERIFY(!find<QWidget>(w.gameDetailsPage(), QStringLiteral("streamlineOffer")));
    QVERIFY(!QFileInfo::exists(m_dir.filePath(QStringLiteral("streamline-larp/Larp/bin/streamline"))));
}

QTEST_MAIN(TestWhatHappened)
#include "tst_whathappened.moc"
