// XSEmu Reloaded's own pieces without a UI: what the game bar reads in larp's window title, the
// session summary and crash record (RunnerReports), checked copies (CopyVerify), the save copies before
// each session (SaveSnapshots), the cache tools and driver watch (CacheTools), the driver version text
// and the import from XSEmu (XsemuImport).
#include "CacheTools.h"
#include "CopyVerify.h"
#include "HardwareInfo.h"
#include "ModMenu.h"
#include "ProgressParsers.h"
#include "RunnerReports.h"
#include "SaveSnapshots.h"
#include "XsemuImport.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

namespace {

void put(const QString& path, const QByteArray& bytes, const QDateTime& modified = {})
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(bytes);
    if (modified.isValid())
        f.setFileTime(modified, QFileDevice::FileModificationTime);
    f.close();
}

QByteArray slurp(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

}

class TestReloaded : public QObject {
    Q_OBJECT

private slots:
    void windowTitleGivesTheFrameRate()
    {
        const auto t = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4 59 fps 17.1 ms/frame"));
        QCOMPARE(t.fps, 59.0);
        QCOMPARE(t.msPerFrame, 17.1);
        QVERIFY(!t.loadingPipelines);
        const auto comma = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4 59,5 FPS 16,8 ms / frame"));
        QCOMPARE(comma.fps, 59.5);
        QCOMPARE(comma.msPerFrame, 16.8);
    }

    void windowTitleGivesThePipelines()
    {
        const auto count = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4 Loading cached pipelines 1200/4800"));
        QVERIFY(count.loadingPipelines);
        QCOMPARE(count.pipelinesDone, 1200);
        QCOMPARE(count.pipelinesTotal, 4800);
        QCOMPARE(count.fps, -1.0);
        const auto pct = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4 Compiling pipelines 37%"));
        QCOMPARE(pct.pipelinesDone, 37);
        QCOMPARE(pct.pipelinesTotal, 100);
        const auto bare = ProgressParsers::windowTitle(QStringLiteral("Loading pipeline cache"));
        QVERIFY(bare.loadingPipelines);
        QCOMPARE(bare.pipelinesTotal, -1);
    }

    void aTitleWithoutStatsSaysNothing()
    {
        const auto t = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4"));
        QCOMPARE(t.fps, -1.0);
        QCOMPARE(t.msPerFrame, -1.0);
        QVERIFY(!t.loadingPipelines);
        QVERIFY(!ProgressParsers::windowTitle({}).loadingPipelines);
    }

    void sessionPerfSummarises()
    {
        RunnerReports::SessionPerf perf;
        QCOMPARE(perf.summary().samples, 0);
        for (int i = 0; i < 98; ++i)
            perf.add(60, 16.6);
        perf.add(20, 50);
        perf.add(60, 16.6);
        perf.add(25, 40); // a second dip
        const auto s = perf.summary();
        QCOMPARE(s.samples, 101);
        QCOMPARE(s.low1, 20.0);
        QCOMPARE(s.dips, 2);
        QCOMPARE(s.worstMs, 50.0);
        QVERIFY(s.average > 58 && s.average < 60);
        perf.clear();
        QCOMPARE(perf.summary().samples, 0);
    }

    void stallsAreCountedFromWhereTheSessionStarted()
    {
        QTemporaryDir dir;
        const QString log = dir.filePath(QStringLiteral("stalls.log"));
        put(log, "stall: 120 ms\nother\n");
        const qint64 from = RunnerReports::sizeOf(log);
        QFile f(log);
        QVERIFY(f.open(QIODevice::Append));
        f.write("stall: 300 ms\nstall: 150 ms\nnoise\n");
        f.close();
        QCOMPARE(RunnerReports::stallsSince(log, from), 2);
        QCOMPARE(RunnerReports::stallsSince(log, 0), 3);
        QCOMPARE(RunnerReports::stallsSince(log, 1 << 20), 3); // a file started again
        QCOMPARE(RunnerReports::sizeOf(dir.filePath(QStringLiteral("none"))), 0);
    }

    void crashReportReadsLarpsRecordAndTheGamesLogs()
    {
        QTemporaryDir dir;
        put(dir.filePath(QStringLiteral("1234ABCD/crashes.log")),
            "larp: unhandled exception 0xC0000005 at game+0x10\n  frame 1\nlarp: unhandled exception 0xC0000005 at game+0x10\nlarp: stack overflow\n");
        put(dir.filePath(QStringLiteral("1234ABCD/temp/game_scarlett_master-20261207-162237-9316.crash.log")), "Header\nGame Running Time: 00:12:01\n");
        put(dir.filePath(QStringLiteral("1234ABCD/temp/game_scarlett_master-20261207-232343-11872.crash.log")), "nothing\n");
        put(dir.filePath(QStringLiteral("1234ABCD/temp/a.dmp")), QByteArray(10, 'a'), QDateTime::currentDateTime().addDays(-2));
        put(dir.filePath(QStringLiteral("1234ABCD/temp/b.dmp")), QByteArray(20, 'b'), QDateTime::currentDateTime().addDays(-1));
        const QString title = RunnerReports::titleDataDir(dir.path(), QStringLiteral("1234abcd"));
        QVERIFY(title.endsWith(QLatin1String("1234ABCD")));
        QVERIFY(RunnerReports::titleDataDir(dir.path(), QStringLiteral("00000000")).isEmpty());
        const auto r = RunnerReports::crashes(title);
        QCOMPARE(r.total, 3);
        QCOMPARE(r.kinds.size(), 2);
        QCOMPARE(r.kinds.first().count, 2);
        QCOMPARE(r.kinds.first().summary, QStringLiteral("unhandled exception 0xC0000005 at game+0x10"));
        QCOMPARE(r.gameLogs.size(), 2);
        QCOMPARE(r.gameLogs.first().at, QDateTime(QDate(2026, 12, 7), QTime(23, 23, 43)));
        QCOMPARE(r.gameLogs.last().runningTime, QStringLiteral("00:12:01"));
        QCOMPARE(r.dumps.size(), 2);
        QCOMPARE(r.dumpBytes, 30);
        QVERIFY(r.dumps.first().path.endsWith(QLatin1String("b.dmp")));
        // keeping as many as there are moves nothing
        qint64 freed = -1;
        QVERIFY(RunnerReports::deleteOldDumps(title, 2, &freed, nullptr));
        QCOMPARE(freed, 0);
        QCOMPARE(RunnerReports::crashes(title).dumps.size(), 2);
    }

    void copyTreeIsAllOrNothing()
    {
        QTemporaryDir dir;
        put(dir.filePath(QStringLiteral("from/a.txt")), "alpha");
        put(dir.filePath(QStringLiteral("from/sub/b.bin")), QByteArray(4096, 'b'));
        put(dir.filePath(QStringLiteral("from/skip/c.txt")), "skip me");
        qint64 last = 0;
        QString error;
        QVERIFY2(CopyVerify::copyTree(dir.filePath(QStringLiteral("from")), dir.filePath(QStringLiteral("to")), {QStringLiteral("skip")},
                                      [&last](qint64 done, qint64) { last = done; }, nullptr, &error),
                 qPrintable(error));
        QCOMPARE(slurp(dir.filePath(QStringLiteral("to/a.txt"))), QByteArray("alpha"));
        QCOMPARE(slurp(dir.filePath(QStringLiteral("to/sub/b.bin"))).size(), 4096);
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("to/skip"))));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("to.part"))));
        QCOMPARE(last, 4096 + 5);
        QCOMPARE(CopyVerify::treeBytes(dir.filePath(QStringLiteral("to"))), 4096 + 5);
        // the target exists: refused, nothing changed
        QVERIFY(!CopyVerify::copyTree(dir.filePath(QStringLiteral("from")), dir.filePath(QStringLiteral("to")), {}, {}, nullptr, &error));
        // cancelled: nothing at the target
        std::atomic_bool stop{true};
        QVERIFY(!CopyVerify::copyTree(dir.filePath(QStringLiteral("from")), dir.filePath(QStringLiteral("other")), {}, {}, &stop, &error));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("other"))));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("other.part"))));
        QCOMPARE(CopyVerify::sha256(dir.filePath(QStringLiteral("to/a.txt"))), CopyVerify::sha256(dir.filePath(QStringLiteral("from/a.txt"))));
    }

    void saveSnapshotsKeepTheNewestTenAndRestore()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString saves = dir.filePath(QStringLiteral("runners/larp/data/1234ABCD/saves"));
        QCOMPARE(SaveSnapshots::savesFolder(saves + QStringLiteral("/0009000000000001/scid")), QDir::cleanPath(saves));
        QVERIFY(SaveSnapshots::savesFolder(dir.filePath(QStringLiteral("a/b/c"))).isEmpty());
        QString error;
        SaveSnapshots::Snapshot made;
        // nothing to copy yet
        QVERIFY(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &made));
        QVERIFY(made.path.isEmpty());
        put(saves + QStringLiteral("/slot1.sav"), "first");
        QVERIFY(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &made));
        const SaveSnapshots::Snapshot firstOne = made;
        QVERIFY(!firstOne.path.isEmpty());
        for (int i = 0; i < 11; ++i) {
            put(saves + QStringLiteral("/slot1.sav"), "later " + QByteArray::number(i));
            QVERIFY(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &made));
        }
        QList<SaveSnapshots::Snapshot> all = SaveSnapshots::list(data, QStringLiteral("Game.Pkg"));
        QCOMPARE(all.size(), SaveSnapshots::kKeep);
        QVERIFY(!QFileInfo::exists(firstOne.path));
        QCOMPARE(slurp(all.first().path + QStringLiteral("/saves/slot1.sav")), QByteArray("later 10"));
        // restore the oldest kept: the saves become it, and what was there is a "restore" copy
        const SaveSnapshots::Snapshot oldest = all.last();
        const QByteArray want = slurp(oldest.path + QStringLiteral("/saves/slot1.sav"));
        QVERIFY2(SaveSnapshots::restore(data, oldest, &error), qPrintable(error));
        QCOMPARE(slurp(saves + QStringLiteral("/slot1.sav")), want);
        all = SaveSnapshots::list(data, QStringLiteral("Game.Pkg"));
        QCOMPARE(all.first().reason, QStringLiteral("restore"));
        QCOMPARE(slurp(all.first().path + QStringLiteral("/saves/slot1.sav")), QByteArray("later 10"));
        QVERIFY(!QFileInfo::exists(saves + QStringLiteral(".restoring")));
        QVERIFY(!QFileInfo::exists(saves + QStringLiteral(".replaced")));
        QVERIFY(!SaveSnapshots::take(data, QStringLiteral("../x"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error));
    }

    // XSEmu Reloaded: the copies of the saves keep larp's settings files of the title too
    void snapshotKeepsLarpSettings()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString title = dir.filePath(QStringLiteral("runners/larp/data/1234ABCD"));
        const QString saves = title + QStringLiteral("/saves");
        put(saves + QStringLiteral("/slot1.sav"), "save");
        QVERIFY(QFile::copy(QStringLiteral(XSEMU_FIXTURES_DIR "/larp/settings.ini"), title + QStringLiteral("/settings.ini")));
        QVERIFY(QFile::copy(QStringLiteral(XSEMU_FIXTURES_DIR "/larp/menu_style.ini"), title + QStringLiteral("/menu_style.ini")));
        QString error;
        SaveSnapshots::Snapshot made;
        QVERIFY2(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &made, SaveSnapshots::kKeep,
                                     {title + QStringLiteral("/settings.ini"), title + QStringLiteral("/menu_style.ini"), title + QStringLiteral("/none.ini")}),
                 qPrintable(error));
        QCOMPARE(slurp(made.path + QStringLiteral("/extra/settings.ini")), slurp(QStringLiteral(XSEMU_FIXTURES_DIR "/larp/settings.ini")));
        QCOMPARE(slurp(made.path + QStringLiteral("/extra/menu_style.ini")), slurp(QStringLiteral(XSEMU_FIXTURES_DIR "/larp/menu_style.ini")));
        QCOMPARE(made.extra, (QStringList{QStringLiteral("settings.ini"), QStringLiteral("menu_style.ini")}));
        const QJsonObject meta = QJsonDocument::fromJson(slurp(made.path + QStringLiteral("/snapshot.json"))).object();
        QCOMPARE(meta.value(QStringLiteral("extra")).toVariant().toStringList(), made.extra);
        QCOMPARE(SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).first().extra, made.extra);
    }

    void restorePutsSettingsBack()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString title = dir.filePath(QStringLiteral("runners/larp/data/1234ABCD"));
        const QString saves = title + QStringLiteral("/saves");
        put(saves + QStringLiteral("/slot1.sav"), "save");
        put(title + QStringLiteral("/settings.ini"), "[picture]\nframe_rate = 60\n");
        put(title + QStringLiteral("/menu_style.ini"), "display_mode = borderless\n");
        QString error;
        SaveSnapshots::Snapshot made;
        QVERIFY(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &made, SaveSnapshots::kKeep,
                                    {title + QStringLiteral("/settings.ini"), title + QStringLiteral("/menu_style.ini")}));
        put(saves + QStringLiteral("/slot1.sav"), "spoiled");
        put(title + QStringLiteral("/settings.ini"), "[picture]\nframe_rate = 30\n");
        QVERIFY(QFile::remove(title + QStringLiteral("/menu_style.ini")));
        error.clear();
        QVERIFY2(SaveSnapshots::restore(data, SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).first(), &error), qPrintable(error));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(slurp(saves + QStringLiteral("/slot1.sav")), QByteArray("save"));
        QCOMPARE(slurp(title + QStringLiteral("/settings.ini")), QByteArray("[picture]\nframe_rate = 60\n"));
        QCOMPARE(slurp(title + QStringLiteral("/menu_style.ini")), QByteArray("display_mode = borderless\n"));
        // what was there before the restore is a "restore" copy, settings included
        const SaveSnapshots::Snapshot before = SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).first();
        QCOMPARE(before.reason, QStringLiteral("restore"));
        QCOMPARE(slurp(before.path + QStringLiteral("/extra/settings.ini")), QByteArray("[picture]\nframe_rate = 30\n"));
    }

    void oldSnapshotsStillRestore()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString title = dir.filePath(QStringLiteral("runners/larp/data/1234ABCD"));
        const QString saves = title + QStringLiteral("/saves");
        put(saves + QStringLiteral("/slot1.sav"), "save");
        put(title + QStringLiteral("/settings.ini"), "[picture]\nframe_rate = 40\n");
        QString error;
        SaveSnapshots::Snapshot made;
        QVERIFY(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &made)); // as before: no extra
        QVERIFY(!QFileInfo::exists(made.path + QStringLiteral("/extra")));
        QVERIFY(!QJsonDocument::fromJson(slurp(made.path + QStringLiteral("/snapshot.json"))).object().contains(QStringLiteral("extra")));
        put(saves + QStringLiteral("/slot1.sav"), "spoiled");
        QVERIFY2(SaveSnapshots::restore(data, SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).first(), &error), qPrintable(error));
        QCOMPARE(slurp(saves + QStringLiteral("/slot1.sav")), QByteArray("save"));
        QCOMPARE(slurp(title + QStringLiteral("/settings.ini")), QByteArray("[picture]\nframe_rate = 40\n")); // left alone
    }

    void cacheBackupRestoreAndClear()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString cache = CacheTools::cacheDir(dir.filePath(QStringLiteral("runners/larp")));
        put(cache + QStringLiteral("/pipelines/created-pipelines.bin"), QByteArray(1000, 'p'));
        put(cache + QStringLiteral("/shaders/00/a"), "shader");
        QCOMPARE(CacheTools::size(cache).files, 2);
        QCOMPARE(CacheTools::size(cache).bytes, 1006);
        QString error;
        CacheTools::Backup made;
        QVERIFY2(CacheTools::backup(data, QStringLiteral("larp"), cache, QStringLiteral("GPU A"), QStringLiteral("566.36"), {}, nullptr, &error, &made),
                 qPrintable(error));
        QCOMPARE(made.bytes, 1006);
        QCOMPARE(CacheTools::backups(data, QStringLiteral("larp")).size(), 1);
        QCOMPARE(CacheTools::backups(data, QStringLiteral("larp")).first().driver, QStringLiteral("566.36"));
        QVERIFY(CacheTools::fits(made, QStringLiteral("GPU A"), QStringLiteral("566.36")));
        QVERIFY(!CacheTools::fits(made, QStringLiteral("GPU A"), QStringLiteral("572.16")));
        QVERIFY(CacheTools::fits(made, QStringLiteral("GPU A"), {}));
        // a second backup replaces the first
        QTest::qWait(1100);
        QVERIFY(CacheTools::backup(data, QStringLiteral("larp"), cache, QStringLiteral("GPU A"), QStringLiteral("566.36"), {}, nullptr, &error));
        QCOMPARE(CacheTools::backups(data, QStringLiteral("larp")).size(), 1);
        // clear keeps the folder, empty
        QVERIFY2(CacheTools::clear(cache, &error), qPrintable(error));
        QVERIFY(QFileInfo(cache).isDir());
        QCOMPARE(CacheTools::size(cache).files, 0);
        QVERIFY(!CacheTools::clear(dir.filePath(QStringLiteral("runners/larp")), &error)); // not a cache folder
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("runners/larp/cache"))));
        // restore brings the files back
        QVERIFY2(CacheTools::restore(CacheTools::backups(data, QStringLiteral("larp")).first(), cache, {}, nullptr, &error), qPrintable(error));
        QCOMPARE(slurp(cache + QStringLiteral("/shaders/00/a")), QByteArray("shader"));
        QVERIFY(!QFileInfo::exists(cache + QStringLiteral(".restoring")));
        QVERIFY(!QFileInfo::exists(cache + QStringLiteral(".replaced")));
    }

    void driverWatchNotesAChange()
    {
        QTemporaryDir dir;
        QString before;
        QVERIFY(!CacheTools::driverChanged(dir.path(), QStringLiteral("GPU A"), QStringLiteral("566.36"), &before)); // first record
        QVERIFY(CacheTools::driverNotice(dir.path()).isEmpty());
        QVERIFY(!CacheTools::driverChanged(dir.path(), QStringLiteral("GPU A"), QStringLiteral("566.36")));
        QVERIFY(!CacheTools::driverChanged(dir.path(), QStringLiteral("GPU A"), {})); // unknown says nothing
        QVERIFY(CacheTools::driverChanged(dir.path(), QStringLiteral("GPU A"), QStringLiteral("572.16"), &before));
        QCOMPARE(before, QStringLiteral("566.36"));
        QCOMPARE(CacheTools::driverNotice(dir.path()), QStringLiteral("566.36"));
        QVERIFY(!CacheTools::driverChanged(dir.path(), QStringLiteral("GPU A"), QStringLiteral("572.16")));
        QCOMPARE(CacheTools::driverNotice(dir.path()), QStringLiteral("566.36")); // until dismissed
        CacheTools::dismissDriverNotice(dir.path());
        QVERIFY(CacheTools::driverNotice(dir.path()).isEmpty());
    }

    void driverVersionText()
    {
        // 32.0.15.6636 is NVIDIA 566.36
        const quint64 umd = (quint64(32) << 48) | (quint64(0) << 32) | (quint64(15) << 16) | quint64(6636);
        QCOMPARE(::driverVersionText(0x10DE, umd), QStringLiteral("566.36"));
        QCOMPARE(::driverVersionText(0x1002, umd), QStringLiteral("32.0.15.6636"));
        QVERIFY(::driverVersionText(0x10DE, 0).isEmpty());
        const quint64 tens = (quint64(32) << 48) | (quint64(16) << 16) | quint64(1005);
        QCOMPARE(::driverVersionText(0x10DE, tens), QStringLiteral("610.05"));
    }

    void xsemuImportCopiesAndKeepsTheNewer()
    {
        QTemporaryDir dir;
        const QString xsemu = dir.filePath(QStringLiteral("XSEmu"));
        const QString runners = dir.filePath(QStringLiteral("Reloaded/runners"));
        const QString data = dir.filePath(QStringLiteral("Reloaded/Launcher"));
        const QString mods = data + QStringLiteral("/mods");
        const QDateTime old = QDateTime::currentDateTime().addDays(-3);
        const QDateTime recent = QDateTime::currentDateTime().addDays(-1);
        // XSEmu: a save newer than Reloaded's, one older, one only there, a dump, the cache, controls
        put(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/saves/a.sav"), "xsemu newer", recent);
        put(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/saves/b.sav"), "xsemu older", old);
        put(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/saves/c.sav"), "only xsemu", old);
        put(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/temp/x.dmp"), "dump");
        put(xsemu + QStringLiteral("/runners/larp/cache/shaders/00/s"), "shader", old);
        put(xsemu + QStringLiteral("/runners/larp/controls.ini"), "[keys]\n", old);
        put(xsemu + QStringLiteral("/runners/larp/app/bin/shvi/alicuecanov6/ajustes.ini"), "[menu]\nx=1\n");
        put(xsemu + QStringLiteral("/runners/other/data/z"), "not a runner here");
        put(xsemu + QStringLiteral("/XSEmuLauncher/save-sync/Pkg.json"), "{}");
        {
            QSettings x(xsemu + QStringLiteral("/XSEmuLauncher/settings.ini"), QSettings::IniFormat);
            x.setValue(QStringLiteral("games/play"), QStringLiteral(R"({"Pkg":{"seconds":5000,"last":"2026-12-08T00:00:00Z"},"Only":{"seconds":10,"last":"2026-01-01T00:00:00Z"}})"));
            x.setValue(QStringLiteral("games/overrides"), QStringLiteral(R"({"Pkg":{"runner":"larp","resolution":"1920x1080"}})"));
        }
        // Reloaded: a.sav older, b.sav newer
        put(runners + QStringLiteral("/larp/data/1234ABCD/saves/a.sav"), "reloaded older", old);
        put(runners + QStringLiteral("/larp/data/1234ABCD/saves/b.sav"), "reloaded newer", recent);
        QSettings mine(data + QStringLiteral("/settings.ini"), QSettings::IniFormat);
        mine.setValue(QStringLiteral("games/play"), QStringLiteral(R"({"Pkg":{"seconds":4000,"last":"2026-12-08T10:00:00Z"}})"));
        mine.setValue(QStringLiteral("games/overrides"), QStringLiteral(R"({"Pkg":{"resolution":"2560x1440"}})"));
        mine.sync();

        const XsemuImport::Plan plan = XsemuImport::plan(xsemu, runners, data, mods);
        QVERIFY(!plan.empty());
        for (const XsemuImport::Item& item : plan.items)
            QVERIFY2(!item.from.contains(QLatin1String("/other")), qPrintable(item.from));
        XsemuImport::Report report;
        QString error;
        QVERIFY2(XsemuImport::run(plan, data, mine, {{QStringLiteral("1234ABCD"), QStringLiteral("Pkg")}}, {}, nullptr, &report, &error), qPrintable(error));
        const QString saves = runners + QStringLiteral("/larp/data/1234ABCD/saves");
        QCOMPARE(slurp(saves + QStringLiteral("/a.sav")), QByteArray("xsemu newer"));
        QCOMPARE(slurp(saves + QStringLiteral("/b.sav")), QByteArray("reloaded newer"));
        QCOMPARE(slurp(saves + QStringLiteral("/c.sav")), QByteArray("only xsemu"));
        QVERIFY(!QFileInfo::exists(runners + QStringLiteral("/larp/data/1234ABCD/temp/x.dmp")));
        QCOMPARE(slurp(runners + QStringLiteral("/larp/cache/shaders/00/s")), QByteArray("shader"));
        QCOMPARE(slurp(runners + QStringLiteral("/larp/controls.ini")), QByteArray("[keys]\n"));
        QCOMPARE(slurp(ModMenu::dataDir(mods) + QStringLiteral("/ajustes.ini")), QByteArray("[menu]\nx=1\n"));
        QVERIFY(QFileInfo::exists(data + QStringLiteral("/save-sync/Pkg.json")));
        // XSEmu's folders untouched
        QCOMPARE(slurp(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/saves/b.sav")), QByteArray("xsemu older"));
        QVERIFY(QFileInfo::exists(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/temp/x.dmp")));
        // the replaced file and settings.ini backed up; the saves copied before anything
        QVERIFY(!report.backup.isEmpty());
        QCOMPARE(slurp(report.backup + QStringLiteral("/runners/larp/data/1234ABCD/saves/a.sav")), QByteArray("reloaded older"));
        QVERIFY(QFileInfo::exists(report.backup + QStringLiteral("/settings.ini")));
        QCOMPARE(report.snapshots, 1);
        QCOMPARE(SaveSnapshots::list(data, QStringLiteral("Pkg")).first().reason, QStringLiteral("import"));
        QCOMPARE(slurp(SaveSnapshots::list(data, QStringLiteral("Pkg")).first().path + QStringLiteral("/saves/a.sav")), QByteArray("reloaded older"));
        QVERIFY(report.keptHere >= 1);
        // settings: the larger play time, the later last play kept, overrides added only where unset
        const QJsonObject play = QJsonDocument::fromJson(mine.value(QStringLiteral("games/play")).toString().toUtf8()).object();
        QCOMPARE(play.value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("seconds")).toInteger(), 5000);
        QCOMPARE(play.value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("last")).toString(), QStringLiteral("2026-12-08T10:00:00Z"));
        QCOMPARE(play.value(QStringLiteral("Only")).toObject().value(QStringLiteral("seconds")).toInteger(), 10);
        const QJsonObject over = QJsonDocument::fromJson(mine.value(QStringLiteral("games/overrides")).toString().toUtf8()).object().value(QStringLiteral("Pkg")).toObject();
        QCOMPARE(over.value(QStringLiteral("resolution")).toString(), QStringLiteral("2560x1440"));
        QCOMPARE(over.value(QStringLiteral("runner")).toString(), QStringLiteral("larp"));

        // a second import finds everything the same
        const XsemuImport::Plan again = XsemuImport::plan(xsemu, runners, data, mods);
        XsemuImport::Report second;
        QVERIFY(XsemuImport::run(again, data, mine, {}, {}, nullptr, &second, &error));
        QCOMPARE(second.copied, 0);
        QVERIFY(second.backup.isEmpty() || QFileInfo::exists(second.backup + QStringLiteral("/settings.ini")));
        QVERIFY(XsemuImport::plan(dir.filePath(QStringLiteral("nothing")), runners, data, mods).empty());
    }
};

QTEST_GUILESS_MAIN(TestReloaded)
#include "tst_reloaded.moc"
