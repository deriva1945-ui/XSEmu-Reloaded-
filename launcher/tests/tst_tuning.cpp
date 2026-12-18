// XSEmu Reloaded: the crash doctor, the memory assistant, reversible per-game changes, the graphics
// file check, the cache cost of a release, the advanced variables of larp's catalog entry, and Discord's
// local presence protocol against a stand-in pipe.

#include "AppSettings.h"
#include "BugReport.h"
#include "CoverArtService.h"
#include "DiscordPresence.h"
#include "GameOverrides.h"
#include "ControlsIni.h"
#include "GameTuning.h"
#include "HardwareInfo.h"
#include "PcCheck.h"
#include "Runner.h"
#include "RunnerInstall.h"
#include "SaveSnapshots.h"
#include "SessionScripts.h"
#include "SteamShortcuts.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcessEnvironment>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QCryptographicHash>
#include <QSettings>
#include <QTest>
#include <QUuid>

using namespace GameTuning;

namespace {
const QString kTitle = QStringLiteral("1234ABCD");

// One whole frame from the stand-in Discord's side of the pipe, waiting up to 5 s for it.
bool nextFrame(QLocalSocket* client, QByteArray& in, quint32* op, QJsonObject* body)
{
    for (int i = 0; i < 100; ++i) {
        in += client->readAll();
        if (DiscordPresence::takeFrame(in, op, body))
            return true;
        QTest::qWait(50);
    }
    return false;
}
constexpr quint64 kGiB = 1024ull * 1024 * 1024;
}

class TestTuning : public QObject {
    Q_OBJECT

private slots:
    void applyAndUndoPutBackWhatWasThere()
    {
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setGameOverride(kTitle, QStringLiteral("device_type"), QStringLiteral("anaconda"));
        const QList<Change> changes{{QStringLiteral("device_type"), QStringLiteral("lockhart")},
                                    {QStringLiteral("keptMips"), QStringLiteral("512")},
                                    {QStringLiteral("option/larp/streamBudget"), true}};
        QVERIFY(!applied(settings, kTitle, QStringLiteral("vram")));
        QVERIFY(!inEffect(settings, kTitle, changes));
        apply(settings, kTitle, QStringLiteral("vram"), changes);
        QVERIFY(applied(settings, kTitle, QStringLiteral("vram")));
        QVERIFY(inEffect(settings, kTitle, changes));
        QCOMPARE(appliedChanges(settings, kTitle, QStringLiteral("vram")).size(), 3);
        QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("device_type")).toString(), QStringLiteral("lockhart"));
        QCOMPARE(settings.runnerOptions(QStringLiteral("larp")).size(), 0); // runner-wide switches untouched

        QStringList kept;
        QVERIFY(undo(settings, kTitle, QStringLiteral("vram"), &kept));
        QVERIFY(kept.isEmpty());
        const QVariantMap after = settings.gameOverrides(kTitle);
        QCOMPARE(after.value(QStringLiteral("device_type")).toString(), QStringLiteral("anaconda"));
        QVERIFY(!after.contains(QStringLiteral("keptMips")));
        QVERIFY(!after.contains(QStringLiteral("option/larp/streamBudget")));
        QVERIFY(!after.contains(journalKey(QStringLiteral("vram"))));
        QVERIFY(!undo(settings, kTitle, QStringLiteral("vram")));
    }

    void undoLeavesWhatThePlayerChangedSince()
    {
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        apply(settings, kTitle, QStringLiteral("crash"), {{QStringLiteral("device_type"), QStringLiteral("lockhart")}, {QStringLiteral("keptMips"), QStringLiteral("512")}});
        settings.setGameOverride(kTitle, QStringLiteral("keptMips"), QStringLiteral("1024"));
        QStringList kept;
        QVERIFY(undo(settings, kTitle, QStringLiteral("crash"), &kept));
        QCOMPARE(kept, QStringList{QStringLiteral("keptMips")});
        QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("keptMips")).toString(), QStringLiteral("1024"));
        QVERIFY(!settings.gameOverrides(kTitle).contains(QStringLiteral("device_type")));
    }

    void applyingAgainReplacesTheLastChange()
    {
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        apply(settings, kTitle, QStringLiteral("crash"), {{QStringLiteral("keptMips"), QStringLiteral("512")}});
        apply(settings, kTitle, QStringLiteral("crash"), {{QStringLiteral("device_type"), QStringLiteral("lockhart")}});
        QVERIFY(!settings.gameOverrides(kTitle).contains(QStringLiteral("keptMips")));
        undo(settings, kTitle, QStringLiteral("crash"));
        QVERIFY(!settings.gameOverrides(kTitle).contains(QStringLiteral("device_type")));
        // two sources keep their own journals
        apply(settings, kTitle, QStringLiteral("crash"), {{QStringLiteral("option/larp/streamBudget"), true}});
        apply(settings, kTitle, QStringLiteral("vram"), {{QStringLiteral("keptMips"), QStringLiteral("512")}});
        undo(settings, kTitle, QStringLiteral("crash"));
        QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("keptMips")).toString(), QStringLiteral("512"));
    }

    void diagnosesLarpCitysExitCodes()
    {
        Diagnosis d = diagnose(-2005270523, QStringLiteral("larp"), kVendorNvidia, 8 * kGiB);
        QCOMPARE(d.cause, Cause::DeviceRemoved);
        QVERIFY(d.nvidiaProfile);
        QVERIFY(d.changes.contains(Change{QStringLiteral("device_type"), QStringLiteral("lockhart")}));
        d = diagnose(-2005270523, QStringLiteral("larp"), kVendorNvidia, 24 * kGiB);
        QVERIFY(d.changes.isEmpty()); // a big card: the driver profile only
        QVERIFY(d.nvidiaProfile);

        d = diagnose(-1073741819, QStringLiteral("larp"), kVendorAmd, 16 * kGiB);
        QCOMPARE(d.cause, Cause::AccessViolation);
        QVERIFY(d.clearCache);
        QCOMPARE(d.otherRunner, QStringLiteral("larp-amd"));
        d = diagnose(-1073741819, QStringLiteral("larp-amd"), kVendorAmd, 16 * kGiB);
        QVERIFY(d.otherRunner.isEmpty());
        QVERIFY(d.changes.contains(Change{QStringLiteral("option/larp-amd/compilerGuard"), true}));
        d = diagnose(-1073741819, QStringLiteral("larp"), kVendorNvidia, 16 * kGiB);
        QVERIFY(d.changes.isEmpty());
        QVERIFY(!d.clearCache);

        d = diagnose(-1073740791, QStringLiteral("larp"), kVendorNvidia, 10 * kGiB);
        QCOMPARE(d.cause, Cause::StackBuffer);
        QVERIFY(d.changes.contains(Change{QStringLiteral("option/larp/streamBudget"), true}));
        QVERIFY(d.changes.contains(Change{QStringLiteral("keptMips"), QStringLiteral("512")}));

        d = diagnose(-2147483645, QStringLiteral("larp"), kVendorNvidia, 10 * kGiB);
        QCOMPARE(d.cause, Cause::MissingGraphicsFile);
        QVERIFY(d.checkGraphicsFile);
        QVERIFY(!d.title.isEmpty() && !d.explanation.isEmpty());

        QVERIFY(!diagnose(1, QStringLiteral("larp"), kVendorNvidia, 10 * kGiB).known());
    }

    void adviceFollowsVideoMemory()
    {
        QVERIFY(!vramAdvice(0, QStringLiteral("larp")).any());
        QVERIFY(!vramAdvice(16 * kGiB, QStringLiteral("larp")).any());
        const VramAdvice eight = vramAdvice(8 * kGiB, QStringLiteral("larp"));
        QCOMPARE(eight.changes.size(), 3);
        QVERIFY(eight.summary.contains(QStringLiteral("8 GB")));
        const VramAdvice twelve = vramAdvice(12 * kGiB, QStringLiteral("larp-amd"));
        QCOMPARE(twelve.changes.size(), 2);
        QVERIFY(twelve.changes.contains(Change{QStringLiteral("device_type"), QStringLiteral("lockhart")}));
    }

    // XSEmu Reloaded: the Series X balance, with larp's own settings only
    void fitsSeriesXToTheCard()
    {
        const QStringList sizes{QString(), QStringLiteral("3840x2160"), QStringLiteral("2560x1440"), QStringLiteral("1920x1080"),
                                QStringLiteral("1664x936"), QStringLiteral("1280x720")};
        QVERIFY(seriesXResolution(0, 0, 0, sizes).isEmpty());
        QVERIFY(seriesXResolution(16 * kGiB, 0, 0, sizes).isEmpty());
        QCOMPARE(seriesXResolution(12 * kGiB, 0, 0, sizes), QStringLiteral("2560x1440"));
        QCOMPARE(seriesXResolution(12 * kGiB, 1920, 1080, sizes), QStringLiteral("1920x1080")); // never above the monitor
        QCOMPARE(seriesXResolution(8 * kGiB, 3840, 2160, sizes), QStringLiteral("1920x1080"));
        QCOMPARE(seriesXResolution(8 * kGiB, 1600, 900, sizes), QStringLiteral("1280x720"));

        const RunnerSpec* larp = Runners::find(QStringLiteral("larp"));
        QVERIFY(larp);
        const QString preload = AppSettings::gameOptionKey(larp->id, QStringLiteral("preload"));
        const QString stream = AppSettings::gameOptionKey(larp->id, QStringLiteral("streamBudget"));
        QVERIFY(!seriesXBalance(*larp, {24 * kGiB, 64 * kGiB, 3840, 2160}, {}).any()); // a big PC keeps the title's own
        const VramAdvice twelve = seriesXBalance(*larp, {12 * kGiB, 32 * kGiB, 0, 0}, {});
        QVERIFY(twelve.changes.contains(Change{QStringLiteral("keptMips"), QStringLiteral("512")}));
        QVERIFY(twelve.changes.contains(Change{QStringLiteral("resolution"), QStringLiteral("2560x1440")}));
        for (const Change& c : twelve.changes)
            QVERIFY2(c.key != QLatin1String("device_type") && c.key != stream, qPrintable(c.key)); // it stays a Series X
        const VramAdvice eight = seriesXBalance(*larp, {8 * kGiB, 16 * kGiB, 0, 0}, {{QStringLiteral("preload"), true}});
        QVERIFY(eight.changes.contains(Change{QStringLiteral("resolution"), QStringLiteral("1920x1080")}));
        QVERIFY(eight.changes.contains(Change{stream, true}));
        QVERIFY(eight.changes.contains(Change{preload, false}));
        QVERIFY(!eight.summary.isEmpty());

        // applied before a Series X run, a choice of the player's own left alone, taken back for a Series S
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setGameOverride(kTitle, QStringLiteral("keptMips"), QStringLiteral("1024"));
        const SeriesXPc pc{12 * kGiB, 32 * kGiB, 0, 0};
        QVERIFY(!balanceSeriesX(settings, kTitle, *larp, QStringLiteral("anaconda"), pc).isEmpty());
        QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("resolution")).toString(), QStringLiteral("2560x1440"));
        QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("keptMips")).toString(), QStringLiteral("1024"));
        QVERIFY(balanceSeriesX(settings, kTitle, *larp, QStringLiteral("anaconda"), pc).isEmpty()); // nothing new
        QVERIFY(!balanceSeriesX(settings, kTitle, *larp, QStringLiteral("lockhart"), pc).isEmpty());
        QVERIFY(!settings.gameOverrides(kTitle).contains(QStringLiteral("resolution")));
        QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("keptMips")).toString(), QStringLiteral("1024"));
        // the switch off takes it back too
        balanceSeriesX(settings, kTitle, *larp, QStringLiteral("anaconda"), pc);
        QVERIFY(applied(settings, kTitle, QString::fromLatin1(kSeriesXSource)));
        settings.setSeriesXBalance(false);
        QVERIFY(!balanceSeriesX(settings, kTitle, *larp, QStringLiteral("anaconda"), pc).isEmpty());
        QVERIFY(!applied(settings, kTitle, QString::fromLatin1(kSeriesXSource)));
    }

    void findsAndSizesTheGraphicsFile()
    {
        QTemporaryDir dir;
        QCOMPARE(graphicsFile(dir.path()).state, GraphicsFile::State::NotFound);
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("data/graphics")));
        QFile f(dir.filePath(QStringLiteral("data/graphics/ttdb_graphics.ttpf")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        QVERIFY(f.resize(1000));
        f.close();
        GraphicsFile g = graphicsFile(dir.path());
        QCOMPARE(g.state, GraphicsFile::State::WrongSize);
        QCOMPARE(g.bytes, qint64(1000));
        QVERIFY(f.resize(kGraphicsFileBytes));
        QCOMPARE(graphicsFile(dir.path()).state, GraphicsFile::State::Right);
        QCOMPARE(graphicsFile(dir.path(), 1).state, GraphicsFile::State::NotFound); // deeper than asked
    }

    void readsTheCacheCostOfARelease()
    {
        QCOMPARE(cacheCost(QStringLiteral("## v1.1.9\nPerf & Stability, Cache: NONE")), CacheCost::None);
        QCOMPARE(cacheCost(QStringLiteral("Shader & Visuals, **Cache: FULL**")), CacheCost::Full);
        QCOMPARE(cacheCost(QStringLiteral("cache: partial rebuild")), CacheCost::Partial);
        QCOMPARE(cacheCost(QStringLiteral("label cache:shader-change")), CacheCost::Full);
        QCOMPARE(cacheCost(QStringLiteral("Fixes a crash in the cache folder")), CacheCost::Unknown);
        QVERIFY(cacheCostText(CacheCost::Unknown).isEmpty());
        QVERIFY(!cacheCostText(CacheCost::Full).isEmpty());
    }

    // Game settings: larp's advanced variables are rows marked advanced, which wait for Show advanced
    void larpsAdvancedVariablesAreMarked()
    {
        const RunnerSpec* larp = Runners::find(QStringLiteral("larp"));
        QVERIFY(larp);
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        const QList<GameOverrides::Row> rows = GameOverrides::rows(settings, kTitle, larp);
        int advanced = 0;
        QStringList keys;
        for (const GameOverrides::Row& row : rows) {
            keys << row.key;
            advanced += row.advanced ? 1 : 0;
            QCOMPARE(row.group.contains(QStringLiteral("advanced")), false); // no group of their own
            QCOMPARE(GameOverrides::listed(row, false, false), !row.advanced);
        }
        QVERIFY(advanced > 0 && advanced < rows.size());
        QVERIFY(keys.contains(QStringLiteral("keptMips")));
        QVERIFY(keys.contains(QStringLiteral("controls")));
        QVERIFY(keys.contains(AppSettings::gameOptionKey(QStringLiteral("larp"), QStringLiteral("preload"))));
        // a choice reaches the run's environment as its variable
        bool found = false;
        for (const RunnerSpec::Setting& s : larp->settings)
            found = found || (s.key == QLatin1String("keptMips") && s.variable == QLatin1String("LARP_KEPT_MIPS_MB") && s.values.contains(QStringLiteral("512")) && s.advanced);
        QVERIFY(found);
    }

    void anUpdateArchiveGoesWhereTheProgramIs()
    {
        QTemporaryDir dir;
        const auto put = [&dir](const QString& rel) {
            QVERIFY(QDir().mkpath(QFileInfo(dir.filePath(rel)).absolutePath()));
            QFile f(dir.filePath(rel));
            QVERIFY(f.open(QIODevice::WriteOnly));
        };
        put(QStringLiteral("a/Larp/bin/larp.exe"));
        QCOMPARE(RunnerInstall::updateTarget(dir.filePath(QStringLiteral("a")), QStringLiteral("Larp/bin/larp.exe")), QStringLiteral("."));
        put(QStringLiteral("b/bin/larp.exe"));
        QCOMPARE(RunnerInstall::updateTarget(dir.filePath(QStringLiteral("b")), QStringLiteral("Larp/bin/larp.exe")), QStringLiteral("Larp"));
        put(QStringLiteral("c/other.exe"));
        QVERIFY(RunnerInstall::updateTarget(dir.filePath(QStringLiteral("c")), QStringLiteral("Larp/bin/larp.exe")).isEmpty());
        // larp's channels in the real catalog
        const RunnerSpec* larp = Runners::find(QStringLiteral("larp"));
        QVERIFY(larp && larp->requireSha256 && !larp->channels.isEmpty());
        QVERIFY(!larp->ownsTag(QStringLiteral("v1.2.6-rc.1")));
        QVERIFY(larp->forChannel(QStringLiteral("rc")).ownsTag(QStringLiteral("v1.2.6-rc.1")));
        QVERIFY(!larp->forChannel(QStringLiteral("rc")).ownsTag(QStringLiteral("v1.2.6-amd")));
        const RunnerSpec* amd = Runners::find(QStringLiteral("larp-amd"));
        QVERIFY(amd && amd->forChannel(QStringLiteral("rc")).ownsTag(QStringLiteral("v1.3.2-amd-rc.1")));
    }

    void saveHistoryTagsKeepsAndTheCloudFolder()
    {
        QTemporaryDir dir;
        const QString data = dir.filePath(QStringLiteral("launcher"));
        const QString saves = dir.filePath(QStringLiteral("runner/data/1234ABCD/saves"));
        QVERIFY(QDir().mkpath(saves + QStringLiteral("/slot")));
        const auto write = [&saves](const QByteArray& bytes) {
            QFile f(saves + QStringLiteral("/slot/save.dat"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(bytes);
        };
        write("first");
        SaveSnapshots::Snapshot firstCopy;
        QString error;
        QVERIFY(SaveSnapshots::take(data, QStringLiteral("game"), QStringLiteral("larp"), saves, QStringLiteral("manual"), &error, &firstCopy, 5));
        QVERIFY(SaveSnapshots::setTag(firstCopy, QStringLiteral("  Before the boss  "), true, &error));
        for (int i = 0; i < 7; ++i) {
            write("more");
            QVERIFY(SaveSnapshots::take(data, QStringLiteral("game"), QStringLiteral("larp"), saves, QStringLiteral("session"), &error, nullptr, 5));
        }
        QList<SaveSnapshots::Snapshot> all = SaveSnapshots::list(data, QStringLiteral("game"));
        QCOMPARE(all.size(), 6); // five kept, and the tagged one besides
        QCOMPARE(all.last().tag, QStringLiteral("Before the boss"));
        QVERIFY(all.last().pinned);

        // the cloud folder gets a copy; another PC gets it back, pointed at its own saves folder
        const QString cloud = dir.filePath(QStringLiteral("cloud"));
        QVERIFY(QDir().mkpath(cloud));
        QVERIFY(SaveSnapshots::toCloud(all.last(), cloud, &error));
        QVERIFY(SaveSnapshots::toCloud(all.last(), cloud, &error)); // there already: nothing to do
        // the copy in the cloud folder was taken on another PC
        const QString cloudMeta = SaveSnapshots::cloudRoot(cloud) + QStringLiteral("/game/larp/") + QFileInfo(all.last().path).completeBaseName() + QStringLiteral(".json");
        {
            QFile f(cloudMeta);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            f.close();
            QVERIFY(o.contains(QStringLiteral("host")));
            o.insert(QStringLiteral("host"), QStringLiteral("OTHER-PC"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(QJsonDocument(o).toJson());
        }
        const QString other = dir.filePath(QStringLiteral("other-pc"));
        const QString otherSaves = dir.filePath(QStringLiteral("other-runner/saves"));
        QVERIFY(QDir().mkpath(otherSaves));
        { QFile f(otherSaves + QStringLiteral("/x")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        int copied = -1;
        QVERIFY(SaveSnapshots::pullFromCloud(other, cloud, QStringLiteral("game"), &copied, &error));
        QCOMPARE(copied, 0); // this PC never copied larp's saves: it does not know where they go
        QVERIFY(SaveSnapshots::take(other, QStringLiteral("game"), QStringLiteral("larp"), otherSaves, QStringLiteral("session"), &error));
        QVERIFY(SaveSnapshots::pullFromCloud(other, cloud, QStringLiteral("game"), &copied, &error));
        QCOMPARE(copied, 1);
        const QList<SaveSnapshots::Snapshot> there = SaveSnapshots::list(other, QStringLiteral("game"));
        QCOMPARE(there.size(), 2);
        bool found = false;
        for (const SaveSnapshots::Snapshot& s : there) {
            if (s.tag == QLatin1String("Before the boss")) {
                found = true;
                QCOMPARE(QDir::cleanPath(s.saves), QDir::cleanPath(otherSaves));
            }
        }
        QVERIFY(found);
        QVERIFY(SaveSnapshots::pullFromCloud(other, cloud, QStringLiteral("game"), &copied, &error));
        QCOMPARE(copied, 0);
    }

    // Another PC that played after this one is named; when the two PCs took turns, neither one's saves
    // have both sessions, and that is a conflict.
    void aCloudConflictIsNamed()
    {
        QTemporaryDir dir;
        const QString data = dir.path();
        auto copy = [&](const QString& stamp, const QString& host, bool fromCloud, const QString& reason) {
            const QString folder = SaveSnapshots::root(data) + QStringLiteral("/game/larp/") + stamp;
            QVERIFY(QDir().mkpath(folder));
            QJsonObject o{{QStringLiteral("reason"), reason}, {QStringLiteral("host"), host}};
            if (fromCloud)
                o.insert(QStringLiteral("fromCloud"), true);
            QFile f(folder + QStringLiteral("/snapshot.json"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(o).toJson());
        };
        const QString session = QStringLiteral("session");
        QVERIFY(SaveSnapshots::cloudNotices(data, QStringLiteral("game")).isEmpty());
        copy(QStringLiteral("20261201-100000"), QStringLiteral("HERE"), false, session);
        copy(QStringLiteral("20261130-100000"), QStringLiteral("OTHER-PC"), true, session); // older: nothing to say
        QVERIFY(SaveSnapshots::cloudNotices(data, QStringLiteral("game")).isEmpty());

        copy(QStringLiteral("20261205-100000"), QStringLiteral("OTHER-PC"), true, session);
        QList<SaveSnapshots::CloudNotice> n = SaveSnapshots::cloudNotices(data, QStringLiteral("game"));
        QCOMPARE(n.size(), 1);
        QCOMPARE(n[0].runner, QStringLiteral("larp"));
        QCOMPARE(n[0].host, QStringLiteral("OTHER-PC"));
        QCOMPARE(n[0].theirs, QDateTime::fromString(QStringLiteral("20261205-100000"), QStringLiteral("yyyyMMdd-HHmmss")));
        QCOMPARE(n[0].mine, QDateTime::fromString(QStringLiteral("20261201-100000"), QStringLiteral("yyyyMMdd-HHmmss")));
        QVERIFY(n[0].conflict); // it played on the 30th, this PC on the 1st, it again on the 5th

        // only the other PC played after this one's last session: newer there, no conflict
        QTemporaryDir dir2;
        const QString data2 = dir2.path();
        auto copy2 = [&](const QString& stamp, const QString& host, bool fromCloud, const QString& reason) {
            const QString folder = SaveSnapshots::root(data2) + QStringLiteral("/game/larp/") + stamp;
            QVERIFY(QDir().mkpath(folder));
            QJsonObject o{{QStringLiteral("reason"), reason}, {QStringLiteral("host"), host}};
            if (fromCloud)
                o.insert(QStringLiteral("fromCloud"), true);
            QFile f(folder + QStringLiteral("/snapshot.json"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(o).toJson());
        };
        copy2(QStringLiteral("20261201-100000"), QStringLiteral("HERE"), false, session);
        copy2(QStringLiteral("20261203-100000"), QStringLiteral("HERE"), false, QStringLiteral("manual")); // not a session
        copy2(QStringLiteral("20261204-100000"), QStringLiteral("OTHER-PC"), true, session);
        n = SaveSnapshots::cloudNotices(data2, QStringLiteral("game"));
        QCOMPARE(n.size(), 1);
        QVERIFY(!n[0].conflict);
        // this PC's own copies never count as another PC's, whatever their host says
        copy2(QStringLiteral("20261206-100000"), QStringLiteral("OTHER-PC"), false, session);
        QVERIFY(SaveSnapshots::cloudNotices(data2, QStringLiteral("game")).isEmpty());
    }

    void thePcCheckSaysWhatItFound()
    {
        HardwareInfo hw;
        hw.gpuName = QStringLiteral("NVIDIA GeForce RTX 3060 Ti");
        hw.gpuVendorId = 0x10DE;
        hw.dedicatedVramBytes = 8ULL << 30;
        hw.totalRamBytes = 32ULL << 30;
        hw.driverVersion = QStringLiteral("566.36");
        PcCheck::Input in;
        in.windowsMajor = 10;
        in.windowsBuild = 26100;
        in.gamepads = 0;
        const QList<PcCheck::Item> items = PcCheck::check(hw, in);
        QCOMPARE(items.size(), 6);
        QCOMPARE(items[0].title, QStringLiteral("Windows 11 (build 26100)"));
        QVERIFY(items[1].detail.contains(QStringLiteral("larp")));
        QCOMPARE(items[2].title, QStringLiteral("Driver 566.36"));
        QCOMPARE(items[3].level, PcCheck::Item::Level::Note); // 8 GB: the memory assistant has advice
        QCOMPARE(items[4].level, PcCheck::Item::Level::Ok);
        QCOMPARE(items[5].title, QStringLiteral("No gamepad connected"));

        hw.gpuVendorId = 0x8086;
        hw.totalRamBytes = 8ULL << 30;
        hw.dedicatedVramBytes = 16ULL << 30;
        in.windowsBuild = 17763;
        in.gamepads = 2;
        const QList<PcCheck::Item> old = PcCheck::check(hw, in);
        QCOMPARE(old[0].level, PcCheck::Item::Level::Warn);
        QCOMPARE(old[1].level, PcCheck::Item::Level::Warn);
        QCOMPARE(old[3].level, PcCheck::Item::Level::Ok);
        QCOMPARE(old[4].level, PcCheck::Item::Level::Warn);
        QCOMPARE(old[5].title, QStringLiteral("2 gamepads connected"));
        QCOMPARE(PcCheck::runnerForVendor(0x1002), QStringLiteral("larp-amd"));
        QVERIFY(PcCheck::connectedGamepads() >= -1);
    }

    // XSEmu Reloaded: Intel Arc. The B-series has larp's own build (larp-arc); the A-series is refused by it
    void thePcCheckKnowsIntelArc()
    {
        using PcCheck::IntelArc;
        const quint32 intel = 0x8086;
        QCOMPARE(PcCheck::intelArc(intel, QStringLiteral("Intel(R) Arc(TM) B580 Graphics")), IntelArc::BSeries);
        QCOMPARE(PcCheck::intelArc(intel, QStringLiteral("Intel Arc B570")), IntelArc::BSeries);
        QCOMPARE(PcCheck::intelArc(intel, QStringLiteral("Intel(R) Graphics B580")), IntelArc::BSeries);
        QCOMPARE(PcCheck::intelArc(intel, QStringLiteral("Intel(R) Arc(TM) A770 Graphics")), IntelArc::ASeries);
        QCOMPARE(PcCheck::intelArc(intel, QStringLiteral("Intel(R) Arc(TM) A380 Graphics")), IntelArc::ASeries);
        QCOMPARE(PcCheck::intelArc(intel, QStringLiteral("Intel Arc A580")), IntelArc::ASeries);
        QCOMPARE(PcCheck::intelArc(intel, QStringLiteral("Intel(R) UHD Graphics 770")), IntelArc::None);
        QCOMPARE(PcCheck::intelArc(0x10DE, QStringLiteral("NVIDIA RTX A5000")), IntelArc::None); // the name alone is not Intel
        QCOMPARE(PcCheck::runnerForGpu(intel, QStringLiteral("Intel(R) Arc(TM) B580 Graphics")), QStringLiteral("larp-arc"));
        QVERIFY(PcCheck::runnerForGpu(intel, QStringLiteral("Intel(R) Arc(TM) A770 Graphics")).isEmpty());
        QCOMPARE(PcCheck::runnerForGpu(0x10DE, QStringLiteral("NVIDIA GeForce RTX 4070")), QStringLiteral("larp"));

        HardwareInfo hw;
        hw.gpuVendorId = intel;
        hw.gpuName = QStringLiteral("Intel(R) Arc(TM) B580 Graphics");
        PcCheck::Input in;
        in.windowsMajor = 10;
        in.windowsBuild = 26100;
        const QList<PcCheck::Item> b = PcCheck::check(hw, in);
        QCOMPARE(b[1].title, hw.gpuName);
        QCOMPARE(b[1].level, PcCheck::Item::Level::Ok);
        QVERIFY(b[1].detail.contains(QStringLiteral("larp-arc")));

        hw.gpuName = QStringLiteral("Intel(R) Arc(TM) A770 Graphics");
        const QList<PcCheck::Item> a = PcCheck::check(hw, in);
        QCOMPARE(a[1].level, PcCheck::Item::Level::Warn);
        QCOMPARE(a[1].detail, PcCheck::arcASeriesWarning());
        QVERIFY(a[1].detail.contains(QStringLiteral("A-series")));
        QVERIFY(a[1].detail.contains(QStringLiteral("SV_Barycentrics")));

        hw.gpuName = QStringLiteral("Intel(R) UHD Graphics 770");
        const QList<PcCheck::Item> other = PcCheck::check(hw, in);
        QCOMPARE(other[1].level, PcCheck::Item::Level::Warn);
        QVERIFY(other[1].detail.contains(QStringLiteral("Neither NVIDIA nor AMD")));
    }

    void theControlsFileIsEditedInPlace()
    {
        QTemporaryDir dir;
        const QString example = QStringLiteral("; Movement\n; Add keys with commas\nmove_up = W\nmove_down = S\n\n; Actions\ncover = Q, MOUSE3\nsensitivity = 1.0\n");
        const QList<ControlsIni::Entry> entries = ControlsIni::describe(example);
        QCOMPARE(entries.size(), 4);
        QCOMPARE(entries[0].key, QStringLiteral("move_up"));
        QCOMPARE(entries[0].help, QStringLiteral("Movement Add keys with commas"));
        QCOMPARE(entries[1].help, QString());
        QCOMPARE(entries[2].value, QStringLiteral("Q, MOUSE3"));

        ControlsIni ini = ControlsIni::parse(QStringLiteral("# larp's controls\nenabled = 0\nsensitivity = 1.15   ; mouse\n"));
        QCOMPARE(ini.value(QStringLiteral("sensitivity")), QStringLiteral("1.15"));
        ini.set(QStringLiteral("sensitivity"), QStringLiteral("1.3"));
        ini.set(QStringLiteral("move_up"), QStringLiteral("W, UP"));
        ini.set(QStringLiteral("enabled"), QString());
        QCOMPARE(ini.text(), QStringLiteral("# larp's controls\nsensitivity = 1.3   ; mouse\nmove_up = W, UP\n"));
        QVERIFY(ControlsIni::validValue(QStringLiteral("W, UP")));
        QVERIFY(ControlsIni::validValue(QStringLiteral("none")));
        QVERIFY(ControlsIni::validValue(QStringLiteral("-0.5")));
        QVERIFY(!ControlsIni::validValue(QStringLiteral("W UP")));
        QVERIFY(!ControlsIni::validValue(QStringLiteral("W,")));

        const QString shared = ControlsIni::sharedFile(dir.path());
        QString error;
        QVERIFY(ini.save(shared, &error));
        QVERIFY(!QFileInfo::exists(shared + QStringLiteral(".bak")));
        ini.set(QStringLiteral("jump"), QStringLiteral("B"));
        QVERIFY(ini.save(shared, &error));
        QCOMPARE(ControlsIni::read(shared + QStringLiteral(".bak")).value(QStringLiteral("jump")), QString());
        QCOMPARE(ControlsIni::read(shared).value(QStringLiteral("jump")), QStringLiteral("B"));

        const QString own = ControlsIni::gameFile(dir.path(), QStringLiteral("1234ABCD"));
        QVERIFY(own.endsWith(QStringLiteral("controls-1234ABCD.ini")));
        QVERIFY(ControlsIni::ensureGameFile(own, shared));
        QCOMPARE(ControlsIni::read(own).value(QStringLiteral("jump")), QStringLiteral("B"));
        QVERIFY(!ControlsIni::ensureGameFile(dir.filePath(QStringLiteral("x/controls-x.ini")), dir.filePath(QStringLiteral("none.ini"))));

        // larp's controlsFile setting points LARP_CONTROLS_INI at the game's own file
        const RunnerSpec* larp = Runners::find(QStringLiteral("larp"));
        QVERIFY(larp);
        QString value;
        for (const RunnerSpec::Setting& st : larp->settings) {
            if (st.key == QLatin1String("controlsFile"))
                value = st.values.value(1);
        }
        QVERIFY(!value.isEmpty());
        const auto tokens = larp->tokens(dir.path(), dir.filePath(QStringLiteral("game.exe")), QStringLiteral("1234ABCD"), QStringLiteral("lockhart"), 0);
        const QProcessEnvironment env = larp->processEnvironment(tokens, {}, false, {{QStringLiteral("controlsFile"), value}});
        QVERIFY2(QDir::fromNativeSeparators(env.value(QStringLiteral("LARP_CONTROLS_INI"))).endsWith(QStringLiteral("/controls-1234ABCD.ini")),
                 qPrintable(env.value(QStringLiteral("LARP_CONTROLS_INI"))));
        const QProcessEnvironment shared2 = larp->processEnvironment(tokens, {}, false, {});
        QVERIFY(QDir::fromNativeSeparators(shared2.value(QStringLiteral("LARP_CONTROLS_INI"))).endsWith(QStringLiteral("/controls.ini")));
    }

    void aGameBecomesASteamShortcut()
    {
        using namespace SteamShortcuts;
        QCOMPARE(appId(QStringLiteral("\"C:\\X\\XSEmuReloaded.exe\""), QStringLiteral("Game")), 0xc66f721cu);
        QCOMPARE(playArgument({QStringLiteral("XSEmuReloaded.exe"), QStringLiteral("--play"), QStringLiteral("1234ABCD")}), QStringLiteral("1234ABCD"));
        QVERIFY(playArgument({QStringLiteral("XSEmuReloaded.exe"), QStringLiteral("--play")}).isEmpty());

        // a file as Steam writes it: one shortcut already there
        QByteArray bytes;
        const auto str = [&bytes](const char* k, const char* v) { bytes.append('\x01').append(k).append('\0').append(v).append('\0'); };
        bytes.append('\0').append("shortcuts").append('\0');
        bytes.append('\0').append("0").append('\0');
        bytes.append('\x02').append("appid").append('\0').append("\x01\x02\x03\x84", 4);
        str("AppName", "Other");
        str("Exe", "\"C:\\Other.exe\"");
        bytes.append('\0').append("tags").append('\0').append('\x08');
        bytes.append('\x08').append('\x08').append('\x08');
        Node root;
        QVERIFY(parse(bytes, &root));
        QCOMPARE(root.children.size(), 1);
        QCOMPARE(root.children[0].string(QStringLiteral("appname")), QStringLiteral("Other"));
        QCOMPARE(quint32(root.children[0].integer(QStringLiteral("appid"))), 0x84030201u);
        QCOMPARE(serialize(root), bytes); // written back byte for byte
        QVERIFY(!parse(bytes.left(bytes.size() - 1), &root));

        QTemporaryDir dir;
        const QString user = dir.filePath(QStringLiteral("userdata/123/"));
        QVERIFY(QDir().mkpath(user + QStringLiteral("config")));
        { QFile f(user + QStringLiteral("config/shortcuts.vdf")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(bytes); }
        const QString cover = dir.filePath(QStringLiteral("grid.jpg"));
        { QFile f(cover); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("jpg"); }
        Shortcut sc{QStringLiteral("Game"), QStringLiteral("\"C:\\X\\XSEmuReloaded.exe\""), QStringLiteral("\"C:\\X\""), QString(), QStringLiteral("--play 1234ABCD")};
        Export done;
        QString error;
        QVERIFY2(exportGame(user, sc, {cover, QString(), QString()}, &done, &error, false), qPrintable(error));
        QCOMPARE(done.appId, 0xc66f721cu);
        QCOMPARE(done.art, 1);
        QVERIFY(QFileInfo::exists(user + QStringLiteral("config/grid/3329192476p.jpg")));
        QVERIFY(QFileInfo::exists(user + QStringLiteral("config/shortcuts.vdf.xsemu.bak")));
        QVERIFY(exportGame(user, sc, {}, &done, &error, false)); // again: the same shortcut, updated
        QFile f(user + QStringLiteral("config/shortcuts.vdf"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(parse(f.readAll(), &root));
        QCOMPARE(root.children.size(), 2);
        const Node* mine = find(root, QStringLiteral("--play 1234ABCD"));
        QVERIFY(mine);
        QCOMPARE(mine->key, QStringLiteral("1"));
        QCOMPARE(quint32(mine->integer(QStringLiteral("appid"))), 0xc66f721cu);
        QCOMPARE(mine->string(QStringLiteral("StartDir")), QStringLiteral("\"C:\\X\""));
        QCOMPARE(users(dir.path()), QStringList{dir.filePath(QStringLiteral("userdata/123"))});

        // a file not in Steam's format is left alone
        f.close();
        { QFile g(user + QStringLiteral("config/shortcuts.vdf")); QVERIFY(g.open(QIODevice::WriteOnly)); g.write("not vdf"); }
        QVERIFY(!exportGame(user, sc, {}, &done, &error, false));
        QVERIFY(error.contains(QStringLiteral("not in the format")));
    }

    void scriptsRunBesideTheGame()
    {
        QCOMPARE(SessionScripts::command(QStringLiteral("C:/x/a.ps1")).program, QStringLiteral("powershell.exe"));
        QCOMPARE(SessionScripts::command(QStringLiteral("C:/x/a.CMD")).program, QStringLiteral("cmd.exe"));
        QVERIFY(!SessionScripts::command(QString()).valid());
        QCOMPARE(SessionScripts::scriptFor({{QStringLiteral("script/start"), QStringLiteral("own.cmd")}}, QStringLiteral("start"), QStringLiteral("all.cmd")), QStringLiteral("own.cmd"));
        QCOMPARE(SessionScripts::scriptFor({}, QStringLiteral("end"), QStringLiteral("all.cmd")), QStringLiteral("all.cmd"));
#ifdef Q_OS_WIN
        QTemporaryDir dir;
        const QString script = dir.filePath(QStringLiteral("hook.cmd"));
        {
            QFile f(script);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("@echo %XSEMU_EVENT% %XSEMU_TITLE_ID%\r\n@exit /b 3\r\n");
        }
        SessionScripts scripts;
        QStringList lines;
        connect(&scripts, &SessionScripts::output, this, [&lines](const QString& l) { lines << l; });
        QSignalSpy done(&scripts, &SessionScripts::done);
        QProcessEnvironment vars;
        vars.insert(QStringLiteral("XSEMU_TITLE_ID"), QStringLiteral("1234ABCD"));
        QVERIFY(scripts.run(script, QStringLiteral("start"), vars));
        QVERIFY(done.wait(15000));
        QCOMPARE(done.first().at(1).toInt(), 3);
        QVERIFY2(lines.contains(QStringLiteral("Script start: start 1234ABCD")), qPrintable(lines.join(QLatin1Char('|'))));

        const QString slow = dir.filePath(QStringLiteral("slow.cmd"));
        {
            QFile f(slow);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("@ping -n 20 127.0.0.1 >nul\r\n");
        }
        QVERIFY(scripts.run(slow, QStringLiteral("end"), {}, nullptr, 300));
        QVERIFY(done.wait(15000));
        QVERIFY(done.last().at(2).toBool());
        QString error;
        QVERIFY(!scripts.run(dir.filePath(QStringLiteral("missing.cmd")), QStringLiteral("end"), {}, &error));
        QVERIFY(!error.isEmpty());
#endif
    }

    void aReportForLarpCity()
    {
        BugReport::Info info;
        info.launcherVersion = QStringLiteral("0.9.0");
        info.runnerName = QStringLiteral("LarpCity larp");
        info.runnerVersion = QStringLiteral("v1.2.4");
        info.gpu = QStringLiteral("NVIDIA GeForce RTX 3060 Ti");
        info.driver = QStringLiteral("566.36");
        info.vramBytes = 8ULL << 30;
        info.cpu = QStringLiteral("AMD Ryzen 5 5600X 6-Core Processor");
        info.os = QStringLiteral("Windows 11");
        info.exited = true;
        info.exitCode = int(0x887A0005u);
        info.cause = QStringLiteral("The graphics device was removed");
        info.variables = {QStringLiteral("LARP_HDR=1")};
        const QString md = BugReport::markdown(info);
        QVERIFY(md.contains(QStringLiteral("- Runner: LarpCity larp v1.2.4")));
        QVERIFY(md.contains(QStringLiteral("- Driver: 566.36")));
        QVERIFY(md.contains(QStringLiteral("(0x887a0005): The graphics device was removed")));
        QVERIFY(md.contains(QStringLiteral("`LARP_HDR=1`")));
        QVERIFY(md.contains(QStringLiteral("- Mods:")) || md.contains(QStringLiteral("### Mods\n- none")));

        QCOMPARE(BugReport::sanitize(QStringLiteral("C:\\Users\\jugador\\AppData and C:/Users/jugador/x, user jugador"), QStringLiteral("C:/Users/jugador"), QStringLiteral("jugador")),
                 QStringLiteral("%USERPROFILE%\\AppData and %USERPROFILE%/x, user <user>"));
        QCOMPARE(BugReport::sanitize(QStringLiteral("{\"p\":\"C:\\\\Users\\\\jugador\\\\a\"}"), QStringLiteral("C:/Users/jugador"), QString()),
                 QStringLiteral("{\"p\":\"%USERPROFILE%\\\\a\"}"));
        QCOMPARE(BugReport::reportedVariables({QStringLiteral("LARP_HDR=1"), QStringLiteral("LARP_DATA_DIR=C:\\x"), QStringLiteral("PATH=a"), QStringLiteral("LARP_EMPTY=")}),
                 QStringList{QStringLiteral("LARP_HDR=1")});

        QTemporaryDir dir;
        const QString log = dir.filePath(QStringLiteral("launcher.log"));
        {
            QFile f(log);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(BugReport::kMaxFileBytes, 'a'));
            f.write("\nstarted C:/Users/jugador/game\n");
        }
        const QString dump = dir.filePath(QStringLiteral("x.dmp"));
        { QFile f(dump); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("MDMP"); }
        int added = 0;
        QString error;
        const QString zip = dir.filePath(QStringLiteral("out/report.zip"));
        QVERIFY(BugReport::writeZip(zip, {{QStringLiteral("launcher.log"), log}, {QStringLiteral("x.dmp"), dump}, {QStringLiteral("none.log"), dir.filePath(QStringLiteral("none"))}},
                                    QStringLiteral("C:/Users/jugador"), QStringLiteral("jugador"), &added, &error));
        QCOMPARE(added, 1);
        QFile z(zip);
        QVERIFY(z.open(QIODevice::ReadOnly));
        QVERIFY(z.size() > BugReport::kMaxFileBytes && z.size() < BugReport::kMaxFileBytes + 1024);
        const QByteArray bytes = z.readAll();
        QVERIFY(bytes.startsWith("PK"));
        if (const QString keep = qEnvironmentVariable("XSEMU_TEST_KEEP_ZIP"); !keep.isEmpty())
            QFile::copy(zip, keep);
        QVERIFY(bytes.contains("started %USERPROFILE%/game"));
    }

    void discordFramesRoundTrip()
    {
        QByteArray buffer = DiscordPresence::frame(DiscordPresence::Handshake, DiscordPresence::handshake(QStringLiteral("123456789012345678")));
        buffer += DiscordPresence::frame(DiscordPresence::Frame, QJsonObject{{QStringLiteral("evt"), QStringLiteral("READY")}}).left(5);
        quint32 op = 9;
        QJsonObject body;
        QVERIFY(DiscordPresence::takeFrame(buffer, &op, &body));
        QCOMPARE(op, quint32(0));
        QCOMPARE(body.value(QStringLiteral("client_id")).toString(), QStringLiteral("123456789012345678"));
        QCOMPARE(body.value(QStringLiteral("v")).toInt(), 1);
        QVERIFY(!DiscordPresence::takeFrame(buffer, &op, &body)); // half a frame waits
        QVERIFY(DiscordPresence::validClientId(QStringLiteral("123456789012345678")));
        QVERIFY(!DiscordPresence::validClientId(QStringLiteral("12345")));
        QVERIFY(!DiscordPresence::validClientId(QStringLiteral("12345678901234567x")));
        const QJsonObject clear = DiscordPresence::setActivity(42, {}, {}, QStringLiteral("1"));
        QVERIFY(clear.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).isNull());
    }

    void discordGetsTheActivityThenItsClearing()
    {
        const QString name = QStringLiteral("xsemu-test-discord-") + QUuid::createUuid().toString(QUuid::Id128);
        QLocalServer server;
        QVERIFY(server.listen(name));
        DiscordPresence presence;
        presence.setPipeNames({QStringLiteral("xsemu-test-no-such-pipe-") + QUuid::createUuid().toString(QUuid::Id128), name});
        QSignalSpy ready(&presence, &DiscordPresence::ready);
        const DiscordPresence::Art art = DiscordPresence::artFor(QStringLiteral("A Game"), QStringLiteral("https://cdn2.steamgriddb.com/grid/abc123.png"), {});
        presence.start(QStringLiteral("123456789012345678"), QStringLiteral("A Game"), QDateTime::fromSecsSinceEpoch(1700000000), art);
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(), 5000); // after the first name fails
        QLocalSocket* client = server.nextPendingConnection();
        QByteArray in;
        quint32 op = 9;
        QJsonObject body;
        QVERIFY(nextFrame(client, in, &op, &body));
        QCOMPARE(op, quint32(DiscordPresence::Handshake));
        client->write(DiscordPresence::frame(DiscordPresence::Frame, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("DISPATCH")}, {QStringLiteral("evt"), QStringLiteral("READY")}}));
        client->flush();
        QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 5000);
        QVERIFY(presence.connected());
        QVERIFY(nextFrame(client, in, &op, &body));
        QCOMPARE(op, quint32(DiscordPresence::Frame));
        QCOMPARE(body.value(QStringLiteral("cmd")).toString(), QStringLiteral("SET_ACTIVITY"));
        const QJsonObject activity = body.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject();
        QCOMPARE(activity.value(QStringLiteral("details")).toString(), QStringLiteral("A Game"));
        QCOMPARE(activity.value(QStringLiteral("timestamps")).toObject().value(QStringLiteral("start")).toInteger(), qint64(1700000000));
        // the cover alone: no small picture, nothing about the launcher
        const QJsonObject assets = activity.value(QStringLiteral("assets")).toObject();
        QCOMPARE(assets, (QJsonObject{{QStringLiteral("large_image"), QStringLiteral("https://cdn2.steamgriddb.com/grid/abc123.png")},
                                      {QStringLiteral("large_text"), QStringLiteral("A Game")}}));
        presence.stop();
        QVERIFY(nextFrame(client, in, &op, &body));
        QVERIFY(body.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).isNull());
        QVERIFY(!presence.connected());
    }

    void discordActivityPlaysAndShowsTheTitle()
    {
        const QJsonObject a = DiscordPresence::setActivity(42, QStringLiteral("A Game"), {}, QStringLiteral("1")).value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject();
        QCOMPARE(a.value(QStringLiteral("type")).toInt(-1), 0);
        QCOMPARE(a.value(QStringLiteral("status_display_type")).toInt(-1), 2);
        QCOMPARE(a.value(QStringLiteral("details")).toString(), QStringLiteral("A Game"));
    }

    void discordActivityCanShowTheAppName()
    {
        const QJsonObject a = DiscordPresence::setActivity(42, QStringLiteral("A Game"), {}, QStringLiteral("1"), {}, DiscordPresence::Shape::AppName)
                                  .value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject();
        QCOMPARE(a.value(QStringLiteral("status_display_type")).toInt(-1), 0);
        QCOMPARE(a.value(QStringLiteral("type")).toInt(-1), 0);
        const QJsonObject c = DiscordPresence::setActivity(42, QStringLiteral("A Game"), {}, QStringLiteral("1"), {}, DiscordPresence::Shape::Classic)
                                  .value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject();
        QCOMPARE(c.keys(), (QStringList{QStringLiteral("details"), QStringLiteral("instance")})); // today's shape
    }

    void discordTextModeIsStoredAndOffByDefault()
    {
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        QVERIFY(!settings.discordPresence()); // the rule that does not change: off by default
        QCOMPARE(settings.discordStatusText(), QStringLiteral("title"));
        settings.setDiscordStatusText(QStringLiteral("app"));
        QCOMPARE(settings.discordStatusText(), QStringLiteral("app"));
        QCOMPARE(DiscordPresence::shapeFor(settings.discordStatusText()), DiscordPresence::Shape::AppName);
        settings.setDiscordStatusText(QStringLiteral("nonsense"));
        QCOMPARE(DiscordPresence::shapeFor(settings.discordStatusText()), DiscordPresence::Shape::Title);
    }

    void discordFallsBackToTheClassicShapeOnError()
    {
        const QString name = QStringLiteral("xsemu-test-discord-") + QUuid::createUuid().toString(QUuid::Id128);
        QLocalServer server;
        QVERIFY(server.listen(name));
        DiscordPresence presence;
        presence.setPipeNames({name});
        presence.start(QStringLiteral("123456789012345678"), QStringLiteral("A Game"), QDateTime::fromSecsSinceEpoch(1700000000));
        QTRY_VERIFY_WITH_TIMEOUT(server.hasPendingConnections(), 5000);
        QLocalSocket* client = server.nextPendingConnection();
        QByteArray in;
        quint32 op = 9;
        QJsonObject body;
        QVERIFY(nextFrame(client, in, &op, &body));
        client->write(DiscordPresence::frame(DiscordPresence::Frame, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("DISPATCH")}, {QStringLiteral("evt"), QStringLiteral("READY")}}));
        client->flush();
        QVERIFY(nextFrame(client, in, &op, &body));
        const QString nonce = body.value(QStringLiteral("nonce")).toString();
        QVERIFY(body.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject().contains(QStringLiteral("status_display_type")));
        // an error for another nonce changes nothing
        client->write(DiscordPresence::frame(DiscordPresence::Frame, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY")}, {QStringLiteral("evt"), QStringLiteral("ERROR")}, {QStringLiteral("nonce"), QStringLiteral("999")}}));
        client->flush();
        QTest::qWait(150);
        QCOMPARE(presence.shape(), DiscordPresence::Shape::Title);
        // the error for the activity itself: the classic shape follows, once
        client->write(DiscordPresence::frame(DiscordPresence::Frame, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY")}, {QStringLiteral("evt"), QStringLiteral("ERROR")}, {QStringLiteral("nonce"), nonce}}));
        client->flush();
        QVERIFY(nextFrame(client, in, &op, &body));
        const QJsonObject classic = body.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject();
        QCOMPARE(classic.value(QStringLiteral("details")).toString(), QStringLiteral("A Game"));
        QVERIFY(!classic.contains(QStringLiteral("status_display_type")));
        QVERIFY(!classic.contains(QStringLiteral("type")));
        QCOMPARE(presence.shape(), DiscordPresence::Shape::Classic);
        client->write(DiscordPresence::frame(DiscordPresence::Frame, QJsonObject{{QStringLiteral("evt"), QStringLiteral("ERROR")}, {QStringLiteral("nonce"), body.value(QStringLiteral("nonce"))}}));
        client->flush();
        QTest::qWait(200);
        QVERIFY(!client->bytesAvailable()); // no second try
        presence.stop();
    }

    void discordPicturesAreOnlyNamesOrPublicAddresses()
    {
        QCOMPARE(DiscordPresence::imageKey(QStringLiteral(" Cover ")), QStringLiteral("cover"));
        QCOMPARE(DiscordPresence::imageKey(QStringLiteral("my_logo-2")), QStringLiteral("my_logo-2"));
        QVERIFY(DiscordPresence::imageKey(QStringLiteral("http://example.com/a.png")).isEmpty());
        QVERIFY(DiscordPresence::imageKey(QStringLiteral("https://user:pw@example.com/a.png")).isEmpty());
        QVERIFY(DiscordPresence::imageKey(QStringLiteral(R"(C:\Users\me\cover.png)")).isEmpty());
        QVERIFY(DiscordPresence::imageKey(QStringLiteral("two words")).isEmpty());
        // no pictures: no assets field at all
        const QJsonObject plain = DiscordPresence::setActivity(42, QStringLiteral("A Game"), {}, QStringLiteral("1"));
        QVERIFY(!plain.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject().contains(QStringLiteral("assets")));
        // a cover's address goes out bare: https, no query, no user info
        QCOMPARE(CoverArtService::publicUrl(QStringLiteral("https://cdn2.steamgriddb.com/grid/abc.png")), QStringLiteral("https://cdn2.steamgriddb.com/grid/abc.png"));
        QVERIFY(CoverArtService::publicUrl(QStringLiteral("https://cdn2.steamgriddb.com/grid/abc.png?key=1")).isEmpty());
        QVERIFY(CoverArtService::publicUrl(QStringLiteral("https://a:b@cdn2.steamgriddb.com/grid/abc.png")).isEmpty());
        QVERIFY(CoverArtService::publicUrl(QStringLiteral("http://cdn2.steamgriddb.com/grid/abc.png")).isEmpty());
        QVERIFY(CoverArtService::publicUrl(QStringLiteral("file:///C:/cover.png")).isEmpty());
        // the cover cache keeps each fetched image's address, and drops it with the image
        QTemporaryDir dir;
        {
            CoverCache cache(dir.path());
            CoverCache::Entry e;
            e.file(CoverCache::Kind::Grid) = QStringLiteral("1234ABCD-grid.png");
            e.urls[size_t(CoverCache::Kind::Grid)] = QStringLiteral("https://cdn2.steamgriddb.com/grid/abc.png");
            e.urls[size_t(CoverCache::Kind::Hero)] = QStringLiteral("https://cdn2.steamgriddb.com/hero/x.png"); // no file: not kept
            cache.put(QStringLiteral("1234ABCD"), e);
        }
        const CoverCache again(dir.path());
        QCOMPARE(again.entry(QStringLiteral("1234ABCD")).urls[size_t(CoverCache::Kind::Grid)], QStringLiteral("https://cdn2.steamgriddb.com/grid/abc.png"));
        QVERIFY(again.entry(QStringLiteral("1234ABCD")).urls[size_t(CoverCache::Kind::Hero)].isEmpty());
    }

    void discordActivityIsDiscreet()
    {
        // the game's name, since when and its cover: nothing else goes out
        const DiscordPresence::Art art = DiscordPresence::artFor(QStringLiteral("A Game"), QStringLiteral("https://cdn2.steamgriddb.com/grid/abc.png"), QStringLiteral("cover"));
        const QJsonObject body = DiscordPresence::setActivity(42, QStringLiteral("A Game"), QDateTime::fromSecsSinceEpoch(1700000000), QStringLiteral("1"), art);
        const QJsonObject activity = body.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject();
        // Playing, the title as the status text, instance false: no state, no buttons
        QCOMPARE(activity.keys(), (QStringList{QStringLiteral("assets"), QStringLiteral("details"), QStringLiteral("instance"), QStringLiteral("status_display_type"),
                                               QStringLiteral("timestamps"), QStringLiteral("type")}));
        QCOMPARE(activity.value(QStringLiteral("instance")), QJsonValue(false));
        QCOMPARE(activity.value(QStringLiteral("timestamps")).toObject().value(QStringLiteral("start")).toInteger(), 1700000000); // seconds
        QCOMPARE(activity.value(QStringLiteral("assets")).toObject().keys(), (QStringList{QStringLiteral("large_image"), QStringLiteral("large_text")}));
        const QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact).toLower();
        for (const char* word : {"small_image", "small_text", "buttons", "xsemu", "reloaded", "larp", "emulat", "runner", "launcher"})
            QVERIFY2(!json.contains(word), word);
        // the cover's own address first; the asset named in Advanced only without one; else no picture
        QCOMPARE(DiscordPresence::artFor(QStringLiteral("A Game"), {}, QStringLiteral("Cover")).largeImage, QStringLiteral("cover"));
        const DiscordPresence::Art none = DiscordPresence::artFor(QStringLiteral("A Game"), {}, {});
        QVERIFY(none.largeImage.isEmpty());
        const QJsonObject bare = DiscordPresence::setActivity(42, QStringLiteral("A Game"), {}, QStringLiteral("1"), none);
        QVERIFY(!bare.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject().contains(QStringLiteral("assets")));
        // the cover picture's setting starts empty: an application without that asset shows no broken picture
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        QVERIFY(settings.discordCoverAsset().isEmpty());
    }

    void discordUsesTheBuiltInIdOrTheirOwn()
    {
        const QString builtIn = QStringLiteral("111111111111111111");
        const QString own = QStringLiteral("222222222222222222");
        QCOMPARE(DiscordPresence::clientIdFor({}, builtIn), builtIn);
        QCOMPARE(DiscordPresence::clientIdFor(own, builtIn), own);       // Advanced's own ID wins
        QCOMPARE(DiscordPresence::clientIdFor(QStringLiteral("12"), builtIn), builtIn); // not an ID: the built-in one
        QVERIFY(DiscordPresence::clientIdFor({}, {}).isEmpty());          // neither: nothing to connect with
        QCOMPARE(DiscordPresence::clientIdFor(own, {}), own);
        // the built-in one, when this build has one, is a real ID
        const QString shipped = QString::fromLatin1(DiscordPresence::kBuiltInClientId);
        QVERIFY(shipped.isEmpty() || DiscordPresence::validClientId(shipped));
        QCOMPARE(DiscordPresence::clientIdFor({}), shipped.isEmpty() ? QString() : shipped);
    }

    // XSEmu Reloaded: a game with its own Discord application connects with it, any other with the
    // general one, and the player's own ID under Advanced wins over both
    void discordPicksTheGamesApplication()
    {
        const QString general = QString::fromLatin1(DiscordPresence::kBuiltInClientId);
        const QString own = QStringLiteral("222222222222222222");
        QCOMPARE(DiscordPresence::titleKey(QStringLiteral(" Contoso.Game ")),
                 QCryptographicHash::hash("contoso.game", QCryptographicHash::Sha256).toHex());
        // the shipped entry, by its key: the game's own application
        const QByteArray shipped("6b8e98f1a05eff44ddf7d86cdb6e420ba99f7bc496a0e20d5ddde4d47cbb8207");
        const QString gameApp = DiscordPresence::appIdForKey(shipped);
        QCOMPARE(gameApp, QStringLiteral("1580380360829698162"));
        QVERIFY(DiscordPresence::validClientId(gameApp));
        QVERIFY(gameApp != general);
        QCOMPARE(DiscordPresence::clientIdFor({}, gameApp), gameApp);
        QCOMPARE(DiscordPresence::clientIdFor(own, gameApp), own);
        // any other game, or none: the general one
        QCOMPARE(DiscordPresence::appIdForGame(QStringLiteral("ContosoStudios.SaveFixture")), general);
        QCOMPARE(DiscordPresence::appIdForGame({}), general);
        QCOMPARE(DiscordPresence::clientIdFor({}, DiscordPresence::appIdForGame(QStringLiteral("ContosoStudios.SaveFixture"))), general);
        QCOMPARE(DiscordPresence::clientIdFor(own, DiscordPresence::appIdForGame(QStringLiteral("ContosoStudios.SaveFixture"))), own);
        // an "own" ID that is one this launcher ships counts as none: the game's application still wins
        QCOMPARE(DiscordPresence::clientIdFor(general, gameApp), gameApp);
        QCOMPARE(DiscordPresence::clientIdFor(QStringLiteral(" ") + gameApp, general), general);
    }

    // the general application's ID, typed in by hand under Advanced before it was built in, is cleared
    // once when the settings open; any other own ID stays
    void discordOwnIdEqualToTheGeneralOneIsCleared()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("settings.ini"));
        {
            QSettings raw(ini, QSettings::IniFormat);
            raw.setValue(QStringLiteral("play/discordClientId"), QString::fromLatin1(DiscordPresence::kBuiltInClientId));
        }
        {
            AppSettings settings(ini);
            QVERIFY(settings.discordClientId().isEmpty());
            settings.setDiscordClientId(QStringLiteral("222222222222222222"));
        }
        AppSettings again(ini);
        QCOMPARE(again.discordClientId(), QStringLiteral("222222222222222222"));
    }

    // another game at the next Play is another application: the pipe is closed and opened again with the
    // new client_id
    void discordReconnectsForAnotherGamesApplication()
    {
        const QString name = QStringLiteral("xsemu-test-discord-") + QUuid::createUuid().toString(QUuid::Id128);
        QLocalServer server;
        QVERIFY(server.listen(name));
        DiscordPresence presence;
        presence.setPipeNames({name});
        QSignalSpy ready(&presence, &DiscordPresence::ready);
        const auto session = [&](const QString& clientId, const QString& title, QLocalSocket** client) {
            presence.start(clientId, title, QDateTime::currentDateTime());
            if (!QTest::qWaitFor([&server] { return server.hasPendingConnections(); }, 5000))
                return false;
            *client = server.nextPendingConnection();
            QByteArray in;
            quint32 op = 9;
            QJsonObject body;
            if (!nextFrame(*client, in, &op, &body) || op != DiscordPresence::Handshake)
                return false;
            if (body.value(QStringLiteral("client_id")).toString() != clientId)
                return false;
            (*client)->write(DiscordPresence::frame(DiscordPresence::Frame, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("DISPATCH")}, {QStringLiteral("evt"), QStringLiteral("READY")}}));
            (*client)->flush();
            return QTest::qWaitFor([&presence] { return presence.connected(); }, 5000);
        };
        QLocalSocket* first = nullptr;
        QVERIFY(session(QStringLiteral("111111111111111111"), QStringLiteral("A Game"), &first));
        presence.stop(); // the session ends
        QTRY_VERIFY_WITH_TIMEOUT(first->state() != QLocalSocket::ConnectedState, 5000);
        QLocalSocket* second = nullptr;
        QVERIFY(session(QStringLiteral("333333333333333333"), QStringLiteral("Another Game"), &second));
        QVERIFY(second != first);
    }

    void discordWithoutAnIdNeverConnects()
    {
        // Discord is there, but with no ID nothing knocks on its pipe
        const QString name = QStringLiteral("xsemu-test-discord-") + QUuid::createUuid().toString(QUuid::Id128);
        QLocalServer server;
        QVERIFY(server.listen(name));
        DiscordPresence presence;
        presence.setPipeNames({name});
        presence.start(DiscordPresence::clientIdFor({}, {}), QStringLiteral("A Game"), QDateTime::currentDateTime());
        QTest::qWait(300);
        QVERIFY(!server.hasPendingConnections());
        QVERIFY(!presence.connected());
    }

    void discordReconnectsQuietly()
    {
        // Discord opens after Play, then restarts mid-session: the presence comes back each time
        const QString name = QStringLiteral("xsemu-test-discord-") + QUuid::createUuid().toString(QUuid::Id128);
        DiscordPresence presence;
        presence.setPipeNames({name});
        presence.setRetryInterval(100);
        QSignalSpy ready(&presence, &DiscordPresence::ready);
        presence.start(QStringLiteral("123456789012345678"), QStringLiteral("A Game"), QDateTime::currentDateTime());
        QVERIFY(presence.active());
        QTest::qWait(150);
        QVERIFY(!presence.connected()); // no Discord yet
        QLocalServer server;
        QVERIFY(server.listen(name));
        const auto answer = [&server](QLocalSocket** client) {
            if (!QTest::qWaitFor([&server] { return server.hasPendingConnections(); }, 5000))
                return false;
            *client = server.nextPendingConnection();
            QByteArray in;
            quint32 op = 9;
            QJsonObject body;
            if (!nextFrame(*client, in, &op, &body) || op != DiscordPresence::Handshake)
                return false;
            (*client)->write(DiscordPresence::frame(DiscordPresence::Frame, QJsonObject{{QStringLiteral("evt"), QStringLiteral("READY")}}));
            (*client)->flush();
            return nextFrame(*client, in, &op, &body) && body.value(QStringLiteral("cmd")).toString() == QLatin1String("SET_ACTIVITY");
        };
        QLocalSocket* first = nullptr;
        QVERIFY(answer(&first)); // Discord opened: picked up at the next try
        QCOMPARE(ready.count(), 1);
        QVERIFY(presence.connected());
        first->abort();          // Discord went away
        QTRY_VERIFY_WITH_TIMEOUT(!presence.connected(), 5000);
        QLocalSocket* second = nullptr;
        QVERIFY(answer(&second)); // and came back
        QCOMPARE(ready.count(), 2);
        // a Close from Discord is the same: tried again later, quietly
        second->write(DiscordPresence::frame(DiscordPresence::Close, QJsonObject{{QStringLiteral("code"), 4000}}));
        second->flush();
        QTRY_VERIFY_WITH_TIMEOUT(!presence.connected(), 5000);
        QLocalSocket* third = nullptr;
        QVERIFY(answer(&third));
        QCOMPARE(ready.count(), 3);
        // at the end: cleared, closed, and no more tries
        presence.stop();
        QVERIFY(!presence.active());
        QTest::qWait(400);
        QVERIFY(!server.hasPendingConnections());
    }

    void discordStopsTryingAtTheEnd()
    {
        DiscordPresence presence;
        presence.setPipeNames({QStringLiteral("xsemu-test-no-such-pipe-") + QUuid::createUuid().toString(QUuid::Id128)});
        presence.setRetryInterval(50);
        QCOMPARE(DiscordPresence::kRetryMs, 45000); // one try every 45 s by default, nothing per frame
        presence.start(QStringLiteral("123456789012345678"), QStringLiteral("A Game"), QDateTime::currentDateTime());
        QVERIFY(presence.active());
        QTest::qWait(200);
        presence.stop();
        QVERIFY(!presence.active());
        presence.start(QStringLiteral("not-an-id"), QStringLiteral("A Game"), QDateTime::currentDateTime());
        QVERIFY(!presence.active()); // no ID: nothing to retry
    }

    void discordIsOfferedOnceWhenItIsOpen()
    {
        const QString name = QStringLiteral("xsemu-test-discord-") + QUuid::createUuid().toString(QUuid::Id128);
        const QStringList pipes{QStringLiteral("xsemu-test-no-such-pipe-") + QUuid::createUuid().toString(QUuid::Id128), name};
        const QString builtIn = QStringLiteral("111111111111111111");
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        QVERIFY(!settings.discordPresence()); // still off by default
        QVERIFY(!DiscordPresence::running(pipes));
        // Discord closed: not asked, and not used up
        QVERIFY(!DiscordPresence::takeOffer(settings, pipes, builtIn));
        QVERIFY(!settings.discordOffered());
        QLocalServer server;
        QVERIFY(server.listen(name));
        QVERIFY(DiscordPresence::running(pipes));
        // no ID anywhere: nothing to offer
        QVERIFY(!DiscordPresence::takeOffer(settings, pipes, QString()));
        QVERIFY(!settings.discordOffered());
        // the first Play with Discord open asks, once; never again, whatever the answer
        QVERIFY(DiscordPresence::takeOffer(settings, pipes, builtIn));
        QVERIFY(settings.discordOffered());
        QVERIFY(!settings.discordPresence()); // asking changes nothing by itself
        QVERIFY(!DiscordPresence::takeOffer(settings, pipes, builtIn));
        QVERIFY(!server.hasPendingConnections()); // looking for Discord does not connect to it
        // already on: nothing to offer either
        QTemporaryDir dir2;
        AppSettings on(dir2.filePath(QStringLiteral("settings.ini")));
        on.setDiscordPresence(true);
        QVERIFY(!DiscordPresence::takeOffer(on, pipes, builtIn));
        // the offer survives a restart of the launcher
        AppSettings again(dir.filePath(QStringLiteral("settings.ini")));
        QVERIFY(!DiscordPresence::takeOffer(again, pipes, builtIn));
    }

    void discordNeedsAnIdAndDiscord()
    {
        DiscordPresence presence;
        presence.setPipeNames({QStringLiteral("xsemu-test-no-such-pipe-") + QUuid::createUuid().toString(QUuid::Id128)});
        presence.start(QStringLiteral("not-an-id"), QStringLiteral("A Game"), QDateTime::currentDateTime());
        QVERIFY(!presence.connected());
        presence.start(QStringLiteral("123456789012345678"), QStringLiteral("A Game"), QDateTime::currentDateTime());
        QTest::qWait(200);
        QVERIFY(!presence.connected()); // nothing listens: nothing happens
        presence.stop();
    }
};

QTEST_GUILESS_MAIN(TestTuning)
#include "tst_tuning.moc"
