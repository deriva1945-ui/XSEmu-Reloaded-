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
#include <QJsonArray>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <thread>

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

    void copyKeepsTheModifiedTime()
    {
        QTemporaryDir dir;
        const QString a = dir.filePath(QStringLiteral("from/a.txt"));
        put(a, "alpha");
        const QDateTime old = QDateTime(QDate(2020, 5, 17), QTime(10, 20, 30));
        {
            QFile f(a);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.setFileTime(old, QFileDevice::FileModificationTime));
        }
        QString error;
        QVERIFY2(CopyVerify::copyTree(dir.filePath(QStringLiteral("from")), dir.filePath(QStringLiteral("to")), {}, {}, nullptr, &error), qPrintable(error));
        QCOMPARE(QFileInfo(dir.filePath(QStringLiteral("to/a.txt"))).lastModified(), old);
        QVERIFY2(CopyVerify::copyFile(a, dir.filePath(QStringLiteral("one.txt")), &error), qPrintable(error));
        QCOMPARE(QFileInfo(dir.filePath(QStringLiteral("one.txt"))).lastModified(), old);
        QVERIFY2(CopyVerify::copyFast(a, dir.filePath(QStringLiteral("fast/one.txt")), &error), qPrintable(error));
        QCOMPARE(QFileInfo(dir.filePath(QStringLiteral("fast/one.txt"))).lastModified(), old);
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("fast/one.txt.part"))));
    }

    void parallelCopyMatchesSerialByteForByte()
    {
        QTemporaryDir dir;
        QList<CopyVerify::Job> serial, parallel;
        for (int i = 0; i < 300; ++i) {
            const QString rel = QStringLiteral("d%1/f%2.bin").arg(i % 7).arg(i);
            put(dir.filePath(QStringLiteral("from/") + rel), QByteArray(i * 37 % 5000 + 1, char('a' + i % 26)));
            const qint64 size = i * 37 % 5000 + 1;
            serial.append({dir.filePath(QStringLiteral("from/") + rel), dir.filePath(QStringLiteral("one/") + rel), size});
            parallel.append({dir.filePath(QStringLiteral("from/") + rel), dir.filePath(QStringLiteral("many/") + rel), size});
        }
        qint64 counted = 0;
        int calls = 0;
        QString error;
        QVERIFY2(CopyVerify::copyMany(serial, 1, {}, nullptr, &error), qPrintable(error));
        QVERIFY2(CopyVerify::copyMany(parallel, 8, [&](qint64 b) { counted += b; ++calls; }, nullptr, &error), qPrintable(error));
        QCOMPARE(calls, 300);
        qint64 expected = 0;
        for (int i = 0; i < serial.size(); ++i) {
            expected += serial[i].size;
            const QByteArray want = CopyVerify::sha256(serial[i].from);
            QCOMPARE(CopyVerify::sha256(serial[i].to), want);
            QCOMPARE(CopyVerify::sha256(parallel[i].to), want);
            QVERIFY(!QFileInfo::exists(parallel[i].to + QStringLiteral(".part")));
        }
        QCOMPARE(counted, expected);
    }

    void cancelMidCopyLeavesOnlyWholeFiles()
    {
        QTemporaryDir dir;
        QList<CopyVerify::Job> jobs;
        for (int i = 0; i < 200; ++i) {
            put(dir.filePath(QStringLiteral("from/f%1.bin").arg(i)), QByteArray(2000 + i, 'z'));
            jobs.append({dir.filePath(QStringLiteral("from/f%1.bin").arg(i)), dir.filePath(QStringLiteral("to/f%1.bin").arg(i)), 2000 + i});
        }
        std::atomic_bool stop{false};
        int done = 0;
        QString error = QStringLiteral("x");
        QVERIFY(!CopyVerify::copyMany(jobs, 4, [&](qint64) { if (++done == 20) stop = true; }, &stop, &error));
        QVERIFY(error.isEmpty()); // cancelled, not failed
        QVERIFY(done < 200);
        const QStringList left = QDir(dir.filePath(QStringLiteral("to"))).entryList(QDir::Files);
        int whole = 0;
        for (const QString& name : left) {
            QVERIFY2(!name.endsWith(QLatin1String(".part")), qPrintable(name));
            QCOMPARE(CopyVerify::sha256(dir.filePath(QStringLiteral("to/") + name)), CopyVerify::sha256(dir.filePath(QStringLiteral("from/") + name)));
            ++whole;
        }
        QVERIFY(whole >= 20);
        // the source is untouched
        QCOMPARE(QDir(dir.filePath(QStringLiteral("from"))).entryList(QDir::Files).size(), 200);
    }

    void replaceIsAtomic()
    {
        QTemporaryDir dir;
        const QString src = dir.filePath(QStringLiteral("src.bin"));
        const QString dst = dir.filePath(QStringLiteral("dst.bin"));
        put(src, QByteArray(300000, 's'));
        put(dst, QByteArray(10, 'd'));
        std::atomic_bool stop{false};
        std::atomic_int missing{0};
        std::thread watcher([&] {
            while (!stop.load()) {
                if (!QFileInfo::exists(dst))
                    ++missing;
            }
        });
        QString error;
        bool allOk = true;
        for (int i = 0; i < 100 && allOk; ++i)
            allOk = CopyVerify::copyFile(src, dst, &error);
        stop = true;
        watcher.join();
        QVERIFY2(allOk, qPrintable(error));
        QCOMPARE(missing.load(), 0);
        QCOMPARE(CopyVerify::sha256(dst), CopyVerify::sha256(src));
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
        QCOMPARE(SaveSnapshots::readFile(all.first(), QStringLiteral("saves/slot1.sav")), QByteArray("later 10"));
        // every copy is a zip named with the game and the date and time it was taken
        QVERIFY(all.first().path.endsWith(QLatin1String(".zip")));
        QVERIFY2(QFileInfo(all.first().path).fileName().startsWith(QStringLiteral("Game.Pkg - ") + all.first().at.toString(QStringLiteral("yyyy-MM-dd HH-mm"))),
                 qPrintable(all.first().path));
        // restore the oldest kept: the saves become it, and what was there is a "restore" copy
        const SaveSnapshots::Snapshot oldest = all.last();
        const QByteArray want = SaveSnapshots::readFile(oldest, QStringLiteral("saves/slot1.sav"));
        QVERIFY2(SaveSnapshots::restore(data, oldest, &error), qPrintable(error));
        QCOMPARE(slurp(saves + QStringLiteral("/slot1.sav")), want);
        all = SaveSnapshots::list(data, QStringLiteral("Game.Pkg"));
        QCOMPARE(all.first().reason, QStringLiteral("restore"));
        QCOMPARE(SaveSnapshots::readFile(all.first(), QStringLiteral("saves/slot1.sav")), QByteArray("later 10"));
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
        QCOMPARE(SaveSnapshots::readFile(made, QStringLiteral("extra/settings.ini")), slurp(QStringLiteral(XSEMU_FIXTURES_DIR "/larp/settings.ini")));
        QCOMPARE(SaveSnapshots::readFile(made, QStringLiteral("extra/menu_style.ini")), slurp(QStringLiteral(XSEMU_FIXTURES_DIR "/larp/menu_style.ini")));
        QCOMPARE(made.extra, (QStringList{QStringLiteral("settings.ini"), QStringLiteral("menu_style.ini")}));
        const QJsonObject meta = QJsonDocument::fromJson(slurp(made.path.chopped(4) + QStringLiteral(".json"))).object();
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
        QCOMPARE(SaveSnapshots::readFile(before, QStringLiteral("extra/settings.ini")), QByteArray("[picture]\nframe_rate = 30\n"));
    }

    void restoreSavesOnlyLeavesSettingsAsTheyAre()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString title = dir.filePath(QStringLiteral("runners/larp/data/1234ABCD"));
        const QString saves = title + QStringLiteral("/saves");
        put(saves + QStringLiteral("/slot1.sav"), "save");
        put(title + QStringLiteral("/settings.ini"), "[picture]\nframe_rate = 60\n");
        QString error;
        QVERIFY(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, nullptr,
                                    SaveSnapshots::kKeep, {title + QStringLiteral("/settings.ini")}));
        put(saves + QStringLiteral("/slot1.sav"), "spoiled");
        put(title + QStringLiteral("/settings.ini"), "[picture]\nframe_rate = 30\n");
        error.clear();
        QVERIFY2(SaveSnapshots::restore(data, SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).first(), &error, false), qPrintable(error));
        QCOMPARE(slurp(saves + QStringLiteral("/slot1.sav")), QByteArray("save"));
        QCOMPARE(slurp(title + QStringLiteral("/settings.ini")), QByteArray("[picture]\nframe_rate = 30\n"));
        // the copy of the settings is still in the history: nothing was lost
        const auto all = SaveSnapshots::list(data, QStringLiteral("Game.Pkg"));
        bool kept = false;
        for (const auto& s : all)
            kept = kept || SaveSnapshots::readFile(s, QStringLiteral("extra/settings.ini")) == QByteArray("[picture]\nframe_rate = 60\n");
        QVERIFY(kept);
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
        QVERIFY(SaveSnapshots::readFile(made, QStringLiteral("extra/settings.ini")).isEmpty());
        QVERIFY(!QJsonDocument::fromJson(slurp(made.path.chopped(4) + QStringLiteral(".json"))).object().contains(QStringLiteral("extra")));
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

    static const XsemuImport::Item* itemOf(const XsemuImport::Plan& plan, const QString& id)
    {
        for (const XsemuImport::Item& item : plan.items) {
            if (item.id == id)
                return &item;
        }
        return nullptr;
    }

    // XSEmu Reloaded: the import never overwrites; XSEmu's saves become zips with the time they were saved
    void xsemuImportNeverOverwrites()
    {
        QTemporaryDir dir;
        const QString xsemu = dir.filePath(QStringLiteral("XSEmu"));
        const QString runners = dir.filePath(QStringLiteral("Reloaded/runners"));
        const QString data = dir.filePath(QStringLiteral("Reloaded/Launcher"));
        const QString mods = data + QStringLiteral("/mods");
        const QDateTime savedAt(QDate(2026, 12, 10), QTime(23, 41, 5));
        const QDateTime otherAt(QDate(2026, 12, 9), QTime(8, 5, 0));
        const QString scid = QStringLiteral("/runners/larp/data/1234ABCD/saves/0009000000000001/00000000-0000-0000-0000-00001234abcd");
        // XSEmu: one save also here (different), one only there, the game's settings, a dump, the cache, controls, the mod menu
        put(xsemu + scid + QStringLiteral("/SARC1~aa/v1/0"), "xsemu one", otherAt);
        put(xsemu + scid + QStringLiteral("/SARC1~aa/v1/manifest"), "m1", otherAt);
        put(xsemu + scid + QStringLiteral("/SARC2~bb/v1/0"), "xsemu two", savedAt);
        put(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/settings.ini"), "[picture]\nframe_rate = 60\n");
        put(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/temp/x.dmp"), "dump");
        put(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/crashes.log"), "log");
        put(xsemu + QStringLiteral("/runners/larp/cache/shaders/00/s"), "shader");
        put(xsemu + QStringLiteral("/runners/larp/controls.ini"), "[keys]\n");
        put(xsemu + QStringLiteral("/runners/larp/app/bin/shvi/alicuecanov6/ajustes.ini"), "[menu]\nx=1\n");
        put(xsemu + QStringLiteral("/runners/other/data/z"), "not a runner here");
        put(xsemu + QStringLiteral("/XSEmuLauncher/save-sync/Pkg.json"), "{}");
        {
            QSettings x(xsemu + QStringLiteral("/XSEmuLauncher/settings.ini"), QSettings::IniFormat);
            x.setValue(QStringLiteral("games/overrides"), QStringLiteral(R"({"Pkg":{"runner":"larp","resolution":"1920x1080"}})"));
            x.setValue(QStringLiteral("ui/theme"), QStringLiteral("dark"));
            x.setValue(QStringLiteral("update/automatic"), false);
        }
        // Reloaded: its own SARC1 and settings.ini of the game
        put(runners + scid.mid(8) + QStringLiteral("/SARC1~aa/v1/0"), "reloaded one");
        put(runners + scid.mid(8) + QStringLiteral("/SARC1~aa/v1/manifest"), "m1 here");
        put(runners + QStringLiteral("/larp/data/1234ABCD/settings.ini"), "[picture]\nframe_rate = 30\n");
        QSettings mine(data + QStringLiteral("/settings.ini"), QSettings::IniFormat);
        mine.setValue(QStringLiteral("games/overrides"), QStringLiteral(R"({"Pkg":{"resolution":"2560x1440"}})"));
        mine.sync();

        const QHash<QString, QString> packages{{QStringLiteral("1234ABCD"), QStringLiteral("Pkg")}};
        const QHash<QString, QString> names{{QStringLiteral("Pkg"), QStringLiteral("My Game")}};
        XsemuImport::Plan plan = XsemuImport::plan(xsemu, runners, data, mods, packages, names);
        QVERIFY(!plan.empty());
        for (const XsemuImport::Item& item : plan.items)
            QVERIFY2(!item.from.contains(QLatin1String("/other")), qPrintable(item.from));
        const XsemuImport::Item* saves = itemOf(plan, QStringLiteral("saves/larp/data/1234ABCD"));
        QVERIFY(saves);
        QCOMPARE(saves->parts.size(), 2);
        QCOMPARE(saves->conflicts, 1);
        QCOMPARE(saves->group, QStringLiteral("My Game"));
        QVERIFY(itemOf(plan, QStringLiteral("titlesettings/larp/data/1234ABCD")));
        QVERIFY(itemOf(plan, QStringLiteral("titledata/larp/data/1234ABCD")));
        QVERIFY(itemOf(plan, QStringLiteral("cache/larp/")));
        QVERIFY(itemOf(plan, QStringLiteral("controls/larp/")));
        QVERIFY(itemOf(plan, QStringLiteral("modmenu/larp")));
        QVERIFY(itemOf(plan, QStringLiteral("savesync")));
        QVERIFY(itemOf(plan, QStringLiteral("overrides/Pkg")));
        const XsemuImport::Item* general = itemOf(plan, QStringLiteral("general"));
        QVERIFY(general);
        QCOMPARE(general->files, QStringList{QStringLiteral("ui/theme")}); // never update/*
        // the player leaves the cache out
        for (XsemuImport::Item& item : plan.items) {
            if (item.id.startsWith(QLatin1String("cache/")))
                item.checked = false;
        }
        XsemuImport::Report report;
        QString error;
        QVERIFY2(XsemuImport::run(plan, data, mine, packages, {}, nullptr, &report, &error), qPrintable(error));
        const QString here = runners + scid.mid(8);
        // the save here stays as it is; the one only in XSEmu is put in
        QCOMPARE(slurp(here + QStringLiteral("/SARC1~aa/v1/0")), QByteArray("reloaded one"));
        QCOMPARE(slurp(here + QStringLiteral("/SARC2~bb/v1/0")), QByteArray("xsemu two"));
        QCOMPARE(slurp(runners + QStringLiteral("/larp/data/1234ABCD/settings.ini")), QByteArray("[picture]\nframe_rate = 30\n"));
        QVERIFY(!QFileInfo::exists(runners + QStringLiteral("/larp/data/1234ABCD/temp/x.dmp")));
        QCOMPARE(slurp(runners + QStringLiteral("/larp/data/1234ABCD/crashes.log")), QByteArray("log"));
        QVERIFY(!QFileInfo::exists(runners + QStringLiteral("/larp/cache/shaders/00/s"))); // left out
        QCOMPARE(slurp(runners + QStringLiteral("/larp/controls.ini")), QByteArray("[keys]\n"));
        QCOMPARE(slurp(ModMenu::dataDir(mods) + QStringLiteral("/ajustes.ini")), QByteArray("[menu]\nx=1\n"));
        QVERIFY(QFileInfo::exists(data + QStringLiteral("/save-sync/Pkg.json")));
        // XSEmu's differing file kept aside, settings.ini as it was too
        QVERIFY(!report.aside.isEmpty());
        QCOMPARE(slurp(report.aside + QStringLiteral("/XSEmu/runners/larp/data/1234ABCD/settings.ini")), QByteArray("[picture]\nframe_rate = 60\n"));
        QVERIFY(QFileInfo::exists(report.aside + QStringLiteral("/before/settings.ini")));
        // XSEmu's folders untouched
        QCOMPARE(slurp(xsemu + scid + QStringLiteral("/SARC1~aa/v1/0")), QByteArray("xsemu one"));
        QVERIFY(QFileInfo::exists(xsemu + QStringLiteral("/runners/larp/data/1234ABCD/temp/x.dmp")));
        // settings: only what was not set here
        const QJsonObject over = XsemuImport::jsonValue(mine, QStringLiteral("games/overrides")).value(QStringLiteral("Pkg")).toObject();
        QCOMPARE(over.value(QStringLiteral("resolution")).toString(), QStringLiteral("2560x1440"));
        QCOMPARE(over.value(QStringLiteral("runner")).toString(), QStringLiteral("larp"));
        QCOMPARE(mine.value(QStringLiteral("ui/theme")).toString(), QStringLiteral("dark"));
        QVERIFY(!mine.contains(QStringLiteral("update/automatic")));
        // the saves here were copied first; each of XSEmu's is a zip named with the time it was saved
        QCOMPARE(report.snapshots, 1);
        QCOMPARE(report.originals, 2);
        const QList<SaveSnapshots::Snapshot> list = SaveSnapshots::list(data, QStringLiteral("Pkg"));
        QStringList names2;
        SaveSnapshots::Snapshot two;
        for (const SaveSnapshots::Snapshot& s : list) {
            names2 << QFileInfo(s.path).fileName();
            if (s.reason == QLatin1String("xsemu") && s.part.endsWith(QLatin1String("SARC2~bb")))
                two = s;
        }
        QVERIFY2(names2.contains(QStringLiteral("My Game - 2026-12-10 23-41.zip")), qPrintable(names2.join(QLatin1Char('|'))));
        QVERIFY2(names2.contains(QStringLiteral("My Game - 2026-12-09 08-05.zip")), qPrintable(names2.join(QLatin1Char('|'))));
        QVERIFY(QFileInfo(two.path).absolutePath().endsWith(QLatin1String("/XSEmu original")));
        QVERIFY(two.pinned);
        QCOMPARE(two.at, savedAt);
        QCOMPARE(SaveSnapshots::readFile(two, QStringLiteral("saves/") + two.part + QStringLiteral("/v1/0")), QByteArray("xsemu two"));

        // XSEmu's SARC1 restored from its zip: only that save changes, and what was there is a copy first
        SaveSnapshots::Snapshot one;
        for (const SaveSnapshots::Snapshot& s : list) {
            if (s.reason == QLatin1String("xsemu") && s.part.endsWith(QLatin1String("SARC1~aa")))
                one = s;
        }
        QVERIFY(!one.path.isEmpty());
        QVERIFY2(SaveSnapshots::restore(data, one, &error), qPrintable(error));
        QCOMPARE(slurp(here + QStringLiteral("/SARC1~aa/v1/0")), QByteArray("xsemu one"));
        QCOMPARE(slurp(here + QStringLiteral("/SARC2~bb/v1/0")), QByteArray("xsemu two"));
        const SaveSnapshots::Snapshot before = SaveSnapshots::list(data, QStringLiteral("Pkg")).first();
        QCOMPARE(before.reason, QStringLiteral("restore"));
        QCOMPARE(SaveSnapshots::readFile(before, QStringLiteral("saves/0009000000000001/00000000-0000-0000-0000-00001234abcd/SARC1~aa/v1/0")),
                 QByteArray("reloaded one"));
        QVERIFY(!QFileInfo::exists(here + QStringLiteral("/SARC1~aa.replaced")));

        // a second import: the same zips are not made twice, nothing is copied over anything
        const XsemuImport::Plan again = XsemuImport::plan(xsemu, runners, data, mods, packages, names);
        XsemuImport::Report second;
        QVERIFY2(XsemuImport::run(again, data, mine, packages, {}, nullptr, &second, &error), qPrintable(error));
        QCOMPARE(second.originals, 0);
        QCOMPARE(slurp(runners + QStringLiteral("/larp/data/1234ABCD/settings.ini")), QByteArray("[picture]\nframe_rate = 30\n"));
        QVERIFY(XsemuImport::plan(dir.filePath(QStringLiteral("nothing")), runners, data, mods).empty());
    }

    // XSEmu Reloaded: XSEmu's play time is added to the one here, once, even when the file has it unquoted
    void xsemuImportBringsPlayTime()
    {
        QTemporaryDir dir;
        const QString xsemu = dir.filePath(QStringLiteral("XSEmu"));
        const QString runners = dir.filePath(QStringLiteral("Reloaded/runners"));
        const QString data = dir.filePath(QStringLiteral("Reloaded/Launcher"));
        const QString ini = xsemu + QStringLiteral("/XSEmuLauncher/settings.ini");
        // as a copy made by hand held it: a JSON object without quotes around it, which QSettings splits at the commas
        put(ini, R"([games]
play={\"Pkg\":{\"seconds\":36897,\"last\":\"2026-12-08T00:29:50Z\"},\"Only\":{\"seconds\":600,\"last\":\"2026-01-01T00:00:00Z\"}}
)");
        {
            const QSettings x(ini, QSettings::IniFormat);
            QCOMPARE(XsemuImport::jsonValue(x, QStringLiteral("games/play")).value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("seconds")).toInteger(),
                     36897);
        }
        QSettings mine(data + QStringLiteral("/settings.ini"), QSettings::IniFormat);
        mine.setValue(QStringLiteral("games/play"), QStringLiteral(R"({"Pkg":{"seconds":9000,"last":"2026-12-10T10:00:00Z"}})"));
        mine.sync();
        XsemuImport::Plan plan = XsemuImport::plan(xsemu, runners, data, {});
        const XsemuImport::Item* pkg = itemOf(plan, QStringLiteral("play/Pkg"));
        const XsemuImport::Item* only = itemOf(plan, QStringLiteral("play/Only"));
        QVERIFY(pkg && only);
        QVERIFY(!pkg->checked); // both have hours: the player chooses
        QVERIFY(only->checked); // none here: nothing to step on
        for (XsemuImport::Item& item : plan.items)
            item.checked = true;
        XsemuImport::Report report;
        QString error;
        QVERIFY2(XsemuImport::run(plan, data, mine, {}, {}, nullptr, &report, &error), qPrintable(error));
        QJsonObject play = XsemuImport::jsonValue(mine, QStringLiteral("games/play"));
        QCOMPARE(play.value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("seconds")).toInteger(), 9000 + 36897);
        QCOMPARE(play.value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("xsemuSeconds")).toInteger(), 36897);
        QCOMPARE(play.value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("last")).toString(), QStringLiteral("2026-12-10T10:00:00Z"));
        QCOMPARE(play.value(QStringLiteral("Only")).toObject().value(QStringLiteral("seconds")).toInteger(), 600);
        QCOMPARE(play.value(QStringLiteral("Only")).toObject().value(QStringLiteral("last")).toString(), QStringLiteral("2026-01-01T00:00:00Z"));
        // imported again: nothing to add, never counted twice
        QVERIFY(!itemOf(XsemuImport::plan(xsemu, runners, data, {}), QStringLiteral("play/Pkg")));
        // played more in XSEmu since: only that is added, marked at first
        put(ini, "[games]\nplay=\"{\\\"Pkg\\\":{\\\"seconds\\\":40000,\\\"last\\\":\\\"2026-12-11T00:00:00Z\\\"}}\"\n");
        plan = XsemuImport::plan(xsemu, runners, data, {});
        pkg = itemOf(plan, QStringLiteral("play/Pkg"));
        QVERIFY(pkg);
        QVERIFY(pkg->checked);
        QVERIFY(XsemuImport::run(plan, data, mine, {}, {}, nullptr, &report, &error));
        play = XsemuImport::jsonValue(mine, QStringLiteral("games/play"));
        QCOMPARE(play.value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("seconds")).toInteger(), 9000 + 40000);
        QCOMPARE(play.value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("last")).toString(), QStringLiteral("2026-12-11T00:00:00Z"));
        // a failed or left-out item does not stop the hours: they come first
        QSettings fresh(dir.filePath(QStringLiteral("other.ini")), QSettings::IniFormat);
        XsemuImport::mergeSettings(ini, fresh, nullptr);
        QCOMPARE(XsemuImport::jsonValue(fresh, QStringLiteral("games/play")).value(QStringLiteral("Pkg")).toObject().value(QStringLiteral("seconds")).toInteger(),
                 40000);
    }

    // XSEmu Reloaded: the copies from before (folders) get a zip each; the folders are not touched
    void oldSnapshotFoldersBecomeZips()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString title = dir.filePath(QStringLiteral("runners/larp/data/1234ABCD"));
        const QString saves = title + QStringLiteral("/saves");
        put(saves + QStringLiteral("/slot1.sav"), "now");
        const QString old = SaveSnapshots::root(data) + QStringLiteral("/Game.Pkg/larp/20261201-101010");
        put(old + QStringLiteral("/saves/slot1.sav"), "from before");
        put(old + QStringLiteral("/extra/settings.ini"), "[picture]\nframe_rate = 50\n");
        put(old + QStringLiteral("/snapshot.json"),
            QJsonDocument(QJsonObject{{QStringLiteral("saves"), saves},
                                      {QStringLiteral("reason"), QStringLiteral("session")},
                                      {QStringLiteral("extra"), QJsonArray{QStringLiteral("settings.ini")}},
                                      {QStringLiteral("tag"), QStringLiteral("Good one")}})
                .toJson());
        // one with no files: nothing to zip, it stays listed as it is
        const QString empty = SaveSnapshots::root(data) + QStringLiteral("/Game.Pkg/larp/20261130-090000");
        QVERIFY(QDir().mkpath(empty + QStringLiteral("/saves")));
        put(empty + QStringLiteral("/snapshot.json"), "{\"reason\":\"session\"}");
        int made = 0;
        QString error;
        QVERIFY2(SaveSnapshots::migrateLegacy(data, QStringLiteral("Game.Pkg"), &made, &error), qPrintable(error));
        QCOMPARE(made, 1);
        QVERIFY(QFileInfo::exists(old + QStringLiteral("/saves/slot1.sav"))); // never removed
        QList<SaveSnapshots::Snapshot> list = SaveSnapshots::list(data, QStringLiteral("Game.Pkg"));
        QCOMPARE(list.size(), 2);
        const SaveSnapshots::Snapshot zip = list.first();
        QVERIFY(!zip.legacy);
        QCOMPARE(QFileInfo(zip.path).fileName(), QStringLiteral("Game.Pkg - 2026-12-01 10-10.zip"));
        QCOMPARE(zip.at, QDateTime(QDate(2026, 12, 1), QTime(10, 10, 10)));
        QCOMPARE(zip.tag, QStringLiteral("Good one"));
        QVERIFY(list.last().legacy);
        QVERIFY(SaveSnapshots::isCopy(zip, old)); // a session checkpoint that named the folder still finds it
        QCOMPARE(SaveSnapshots::readFile(zip, QStringLiteral("saves/slot1.sav")), QByteArray("from before"));
        // once only
        QVERIFY(SaveSnapshots::migrateLegacy(data, QStringLiteral("Game.Pkg"), &made, &error));
        QCOMPARE(made, 0);
        QCOMPARE(SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).size(), 2);
        // it restores, settings included, after a copy of what is there
        QVERIFY2(SaveSnapshots::restore(data, zip, &error), qPrintable(error));
        QCOMPARE(slurp(saves + QStringLiteral("/slot1.sav")), QByteArray("from before"));
        QCOMPARE(slurp(title + QStringLiteral("/settings.ini")), QByteArray("[picture]\nframe_rate = 50\n"));
        QCOMPARE(SaveSnapshots::readFile(SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).first(), QStringLiteral("saves/slot1.sav")), QByteArray("now"));
    }

    // XSEmu Reloaded: a damaged zip is never restored; the only copy is never removed
    void damagedCopyIsRefusedAndTheOnlyCopyStays()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString saves = dir.filePath(QStringLiteral("runners/larp/data/1234ABCD/saves"));
        put(saves + QStringLiteral("/slot1.sav"), "good");
        QString error;
        SaveSnapshots::Snapshot made;
        QVERIFY(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &made, 0, {},
                                    QStringLiteral("My: Game?")));
        QCOMPARE(SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).size(), 1); // keep 0 still keeps one
        QVERIFY2(QFileInfo(made.path).fileName().startsWith(QStringLiteral("My Game - ")), qPrintable(made.path));
        put(saves + QStringLiteral("/slot1.sav"), "newer");
        QVERIFY(SaveSnapshots::take(data, QStringLiteral("Game.Pkg"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &made, 0));
        QCOMPARE(SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).size(), 1);
        QFile f(made.path);
        QVERIFY(f.open(QIODevice::ReadWrite));
        f.seek(f.size() / 2);
        f.write("XXXX");
        f.close();
        put(saves + QStringLiteral("/slot1.sav"), "current");
        QVERIFY(!SaveSnapshots::restore(data, SaveSnapshots::list(data, QStringLiteral("Game.Pkg")).first(), &error));
        QCOMPARE(slurp(saves + QStringLiteral("/slot1.sav")), QByteArray("current"));
        QVERIFY(!QFileInfo::exists(saves + QStringLiteral(".restoring")));
    }
};

QTEST_GUILESS_MAIN(TestReloaded)
#include "tst_reloaded.moc"
