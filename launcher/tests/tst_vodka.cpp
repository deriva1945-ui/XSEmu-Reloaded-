// XSEmu Reloaded: VODKA by version. Which of its settings.ini keys the launcher shares with the F10 menu,
// whether a version change keeps the shader cache, the copies of the settings kept before a change, and
// the runtimes list another version is held to (runners/vodka-versions.json, scripts/gen_vodka_versions.py).

#include "AppSettings.h"
#include "LarpIni.h"
#include "LarpSettingsSync.h"
#include "Runner.h"
#include "RunnerManager.h"
#include "RunnerUpdate.h"
#include "VodkaSettingsFile.h"
#include "VodkaVersions.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

const QString kIni = QStringLiteral("settings.ini");

const RunnerSpec& vodka() { return *Runners::find(QStringLiteral("vodka")); }

void write(const QString& path, const QByteArray& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(text);
}

QByteArray read(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString frameRateIn(const QString& data)
{
    const auto ini = LarpIni::load(QDir(data).filePath(kIni), nullptr);
    return ini ? ini->value(QStringLiteral("picture"), QStringLiteral("frame_rate")) : QString();
}

const QByteArray kTemplate = "; VODKA settings\r\n[picture]\r\n; Frame-rate cap.\r\nframe_rate = default\r\nhdr = default\r\n";

}

class TestVodka : public QObject {
    Q_OBJECT
private slots:
    void settingsKeysFromTheFirstCoveredVersion()
    {
        QString mapped;
        const auto keys = VodkaVersions::settingsFor(QStringLiteral("v0.7.6"), &mapped);
        QVERIFY(keys);
        QCOMPARE(mapped, QStringLiteral("v0.7.2"));
        QCOMPARE(keys->size(), 1);
        QCOMPARE(keys->first().variable, QStringLiteral("LARP_FRAME_RATE"));
        QCOMPARE(keys->first().key, QStringLiteral("frame_rate"));
        QCOMPARE(keys->first().section, QStringLiteral("picture"));
        QVERIFY(VodkaVersions::settingsFor(QStringLiteral("0.7.2")));
        QVERIFY(VodkaVersions::settingsFor(QStringLiteral("v0.9.0"))); // newer than the list: it takes the list
        QVERIFY(!VodkaVersions::settingsFor(QStringLiteral("v0.7.1")));
        QVERIFY(!VodkaVersions::settingsFor(QStringLiteral("0f331e0abc"))); // a build's commit is not a version
        QVERIFY(!VodkaVersions::settingsFor(QString()));
        QCOMPARE(VodkaVersions::minVersion(), QStringLiteral("0.4.15"));
    }

    void keepsTheLastThreeDownloads()
    {
        QTemporaryDir dir;
        const QString root = dir.path();
        const QString asset = QStringLiteral("vodka-win64.zip");
        const auto keep = [&](const char* version) {
            write(root + "/download/" + asset, version);
            return VodkaVersions::keepDownload(root, QString::fromLatin1(version), root + "/download/" + asset);
        };
        QVERIFY(!keep("v0.4.14")); // older than the oldest VODKA itself offers
        QVERIFY(!keep("deadbeef"));
        for (const char* v : {"v0.7.2", "v0.7.10", "v0.7.6", "v0.7.9"})
            QVERIFY(keep(v));
        QVERIFY(!QFileInfo::exists(root + "/download/" + asset));
        QVERIFY(VodkaVersions::keptDownload(root, QStringLiteral("v0.7.2"), asset).isEmpty());
        for (const char* v : {"v0.7.6", "v0.7.9", "v0.7.10"})
            QCOMPARE(read(VodkaVersions::keptDownload(root, QString::fromLatin1(v), asset)), QByteArray(v));
        // going back to an old one keeps it, and the oldest of the rest goes
        QVERIFY(keep("v0.5.0"));
        QVERIFY(!VodkaVersions::keptDownload(root, QStringLiteral("0.5.0"), asset).isEmpty());
        QVERIFY(VodkaVersions::keptDownload(root, QStringLiteral("v0.7.6"), asset).isEmpty());
        QVERIFY(VodkaVersions::keptDownload(root, QStringLiteral("v0.5.0"), QStringLiteral("../x")).isEmpty());
    }

    void cacheFollowsTheRebuildPoints()
    {
        using C = VodkaVersions::Cache;
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.7.2"), QStringLiteral("v0.7.6")), C::Same);
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.7.6"), QStringLiteral("0.7.3")), C::Same);
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.7.6"), QStringLiteral("v0.7.6")), C::Same);
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.7.1"), QStringLiteral("v0.7.2")), C::Rebuilds);
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.7.6"), QStringLiteral("v0.9.1")), C::Rebuilds); // v0.7.7 translates everything
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.7.7"), QStringLiteral("v0.9.1")), C::Same);
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.7.6"), QStringLiteral("v0.7.0")), C::Rebuilds); // going back too
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.5.5"), QStringLiteral("v0.6.9")), C::Same);
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.5.4"), QStringLiteral("v0.5.5")), C::Rebuilds);
        QCOMPARE(VodkaVersions::cache(QStringLiteral("v0.4.15"), QStringLiteral("v0.5.0")), C::Rebuilds);
        QCOMPARE(VodkaVersions::cache(QStringLiteral("deadbeef"), QStringLiteral("v0.7.6")), C::Unknown);
        QCOMPARE(VodkaVersions::cache(QString(), QStringLiteral("v0.7.6")), C::Unknown);
    }

    void keepsFiveCopiesOfEverySettingsFile()
    {
        QTemporaryDir dir;
        const QString root = dir.path();
        write(root + "/bindings.ini", "bindings");
        write(root + "/data/T1/settings.ini", "one");
        write(root + "/data/T2/settings.ini", "two");
        write(root + "/data/T2/storage/save.bin", "save");
        QCOMPARE(VodkaVersions::keepSettings(root, QStringLiteral("v0.7.1")).size(), 3);
        QCOMPARE(read(root + "/data/T1/settings.ini.v0.7.1.bak"), QByteArray("one"));
        QCOMPARE(read(root + "/bindings.ini.v0.7.1.bak"), QByteArray("bindings"));
        for (int i = 2; i <= 7; ++i)
            VodkaVersions::keepSettings(root, QStringLiteral("v0.7.%1").arg(i));
        QCOMPARE(QDir(root + "/data/T1").entryList({"settings.ini.v*.bak"}).size(), 5);
        QCOMPARE(QDir(root).entryList({"bindings.ini.v*.bak"}).size(), 5);
        QVERIFY(QFile::exists(root + "/data/T1/settings.ini.v0.7.7.bak")); // the one just made is never the one dropped
        // what the player has is untouched, saves included
        QCOMPARE(read(root + "/data/T1/settings.ini"), QByteArray("one"));
        QCOMPARE(read(root + "/data/T2/storage/save.bin"), QByteArray("save"));
        // a version name cannot leave the folder
        QVERIFY(VodkaVersions::keepSettings(root, QStringLiteral("../..")).size() == 3);
        QVERIFY(!QFile::exists(QDir(root).filePath("../settings.ini.v....bak")));
        QVERIFY(VodkaVersions::keepSettings(QString(), QStringLiteral("v1")).isEmpty());
        QVERIFY(VodkaVersions::keepSettings(root, QString()).isEmpty());
    }

    void frameRateGoesThroughTheFileForVodka()
    {
        QVERIFY(LarpSettingsSync::appliesTo(QStringLiteral("vodka")));
        QTemporaryDir dir;
        write(dir.filePath(kIni), kTemplate);
        const QVariantMap choice{{QStringLiteral("frameRate"), QStringLiteral("40")}};
        const auto w = LarpSettingsSync::writeBeforeLaunch(vodka(), QStringLiteral("v0.7.6"), dir.path(), choice, {});
        QVERIFY(w.viaFile.contains(QStringLiteral("LARP_FRAME_RATE")));
        QCOMPARE(frameRateIn(dir.path()), QStringLiteral("40"));
        // only that line changed: the comments, the other keys and the CRLF stay
        QCOMPARE(read(dir.filePath(kIni)), QByteArray(kTemplate).replace("frame_rate = default", "frame_rate = 40"));
    }

    void anOlderVodkaKeepsTheEnvironment()
    {
        QTemporaryDir dir;
        write(dir.filePath(kIni), kTemplate);
        const QVariantMap choice{{QStringLiteral("frameRate"), QStringLiteral("40")}};
        const auto w = LarpSettingsSync::writeBeforeLaunch(vodka(), QStringLiteral("v0.7.1"), dir.path(), choice, {});
        QVERIFY(w.viaFile.isEmpty());
        QCOMPARE(frameRateIn(dir.path()), QStringLiteral("default"));
    }

    void noFileNoWrite()
    {
        QTemporaryDir dir; // VODKA makes the file at its first start: nothing is invented
        const QVariantMap choice{{QStringLiteral("frameRate"), QStringLiteral("30")}};
        const auto w = LarpSettingsSync::writeBeforeLaunch(vodka(), QStringLiteral("v0.7.6"), dir.path(), choice, {});
        QVERIFY(w.viaFile.isEmpty());
        QVERIFY(!QFile::exists(dir.filePath(kIni)));
    }

    void whatTheF10MenuChangedIsReadBack()
    {
        QTemporaryDir dir;
        write(dir.filePath(kIni), QByteArray(kTemplate).replace("frame_rate = default", "frame_rate = 20"));
        const auto back = LarpSettingsSync::readBack(vodka(), QStringLiteral("v0.7.6"), dir.path());
        QCOMPARE(back.settings.value(QStringLiteral("frameRate")).toString(), QStringLiteral("20"));
        const auto covered = LarpSettingsSync::covered(vodka(), QStringLiteral("v0.7.6"));
        QVERIFY(covered.contains(QStringLiteral("frameRate")));
    }

    void vodkaHasNoRetiredEnvironment()
    {
        // larp's catalog entry used to set LARP_FRAME_RATE=60 for every run; VODKA's never did, so the file's
        // value must not be replaced by one nobody chose
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        write(dir.filePath(kIni), kTemplate);
        const auto still = LarpSettingsSync::environmentStillNeeded(settings, vodka(), QStringLiteral("v0.7.6"), QStringLiteral("T1"), dir.path(), {});
        QVERIFY(still.isEmpty());
    }

    void keysComeFromVodkasOwnFile()
    {
        const auto& keys = VodkaVersions::keys();
        QVERIFY(keys.size() > 100);
        int picture = 0, untested = 0;
        for (const auto& k : keys) {
            (k.section == QLatin1String("picture") ? picture : untested) += 1;
            if (k.section == QLatin1String("picture"))
                QVERIFY2(!k.label.isEmpty(), qPrintable(k.key));
            else
                QVERIFY2(k.label.isEmpty(), qPrintable(k.key)); // nothing is made up for the experimental ones
            if (!k.values.isEmpty())
                QCOMPARE(k.values.first(), QStringLiteral("default"));
        }
        QVERIFY(picture >= 25);
        QVERIFY(untested >= 70);
    }

    void setChangesOneKeyAndKeepsTheRest()
    {
        QTemporaryDir dir;
        write(dir.filePath(kIni), kTemplate);
        QString error;
        QVERIFY(VodkaSettingsFile::set(dir.filePath(kIni), QStringLiteral("picture"), QStringLiteral("hdr"), QStringLiteral("on"), &error));
        QCOMPARE(read(dir.filePath(kIni)), QByteArray(kTemplate).replace("hdr = default", "hdr = on"));
        QCOMPARE(VodkaSettingsFile::value(dir.filePath(kIni), QStringLiteral("hdr")), QStringLiteral("on"));
        // a key the file lacks goes at the end of its section
        QVERIFY(VodkaSettingsFile::set(dir.filePath(kIni), QStringLiteral("picture"), QStringLiteral("gamma"), QStringLiteral("20"), &error));
        QCOMPARE(VodkaSettingsFile::value(dir.filePath(kIni), QStringLiteral("gamma")), QStringLiteral("20"));
        QCOMPARE(VodkaSettingsFile::value(dir.filePath(kIni), QStringLiteral("hdr")), QStringLiteral("on"));
    }

    void setNeverMakesTheFile()
    {
        QTemporaryDir dir;
        QString error;
        QVERIFY(!VodkaSettingsFile::set(dir.filePath(kIni), QStringLiteral("picture"), QStringLiteral("hdr"), QStringLiteral("on"), &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!QFile::exists(dir.filePath(kIni)));
    }

    void whatAnotherWriterChangedSurvivesOurWrite()
    {
        // the F10 menu changes frame_rate between our two writes: both keys are in the file at the end
        QTemporaryDir dir;
        write(dir.filePath(kIni), kTemplate);
        QString error;
        QVERIFY(VodkaSettingsFile::set(dir.filePath(kIni), QStringLiteral("picture"), QStringLiteral("hdr"), QStringLiteral("on"), &error));
        write(dir.filePath(kIni), read(dir.filePath(kIni)).replace("frame_rate = default", "frame_rate = 30"));
        QVERIFY(VodkaSettingsFile::set(dir.filePath(kIni), QStringLiteral("picture"), QStringLiteral("hdr"), QStringLiteral("off"), &error));
        QCOMPARE(VodkaSettingsFile::value(dir.filePath(kIni), QStringLiteral("frame_rate")), QStringLiteral("30"));
        QCOMPARE(VodkaSettingsFile::value(dir.filePath(kIni), QStringLiteral("hdr")), QStringLiteral("off"));
    }

    void watcherSeesAnAtomicReplaceOnceAndKeepsWatching()
    {
        QTemporaryDir dir;
        write(dir.filePath(kIni), kTemplate);
        VodkaSettingsWatcher watcher;
        watcher.watch(dir.filePath(kIni));
        QVERIFY(watcher.watching(dir.filePath(kIni)));
        QSignalSpy spy(&watcher, &VodkaSettingsWatcher::changed);
        QString error;
        // two writes in a burst are one signal
        QVERIFY(VodkaSettingsFile::set(dir.filePath(kIni), QStringLiteral("picture"), QStringLiteral("hdr"), QStringLiteral("on"), &error));
        QVERIFY(VodkaSettingsFile::set(dir.filePath(kIni), QStringLiteral("picture"), QStringLiteral("gamma"), QStringLiteral("5"), &error));
        QVERIFY(spy.wait(3000));
        QTest::qWait(500);
        QCOMPARE(spy.size(), 1);
        // the rename ended the watch on the file: it is added again, so the next change is seen too
        QVERIFY(watcher.watching(dir.filePath(kIni)));
        QVERIFY(VodkaSettingsFile::set(dir.filePath(kIni), QStringLiteral("picture"), QStringLiteral("hdr"), QStringLiteral("off"), &error));
        QVERIFY(spy.wait(3000));
    }

    void cacheIsCopiedWholeBeforeAnEpochAndTheTwoNewestStay()
    {
        QTemporaryDir dir;
        const QString runner = dir.filePath(QStringLiteral("runner"));
        const QString data = dir.filePath(QStringLiteral("launcher"));
        QVERIFY(!VodkaVersions::hasCache(runner));
        QString error;
        QVERIFY(VodkaVersions::keepCache(runner, data, QStringLiteral("v0.5.5"), {}, nullptr, &error)); // no cache: nothing to copy
        QVERIFY(!QDir(data).exists(QStringLiteral("cache-backups")));
        QDir().mkpath(runner + QStringLiteral("/cache/sub"));
        write(runner + QStringLiteral("/cache/a.bin"), "AAAA");
        write(runner + QStringLiteral("/cache/sub/b.bin"), "BB");
        QVERIFY(VodkaVersions::hasCache(runner));
        qint64 seen = 0;
        for (const char* v : {"v0.5.5", "v0.7.0", "v0.7.1"}) {
            QVERIFY2(VodkaVersions::keepCache(runner, data, QString::fromLatin1(v), [&](qint64 done, qint64) { seen = std::max(seen, done); }, nullptr, &error, 0),
                     qPrintable(error));
            QTest::qWait(1100); // the folders are told apart by their time
        }
        QVERIFY(seen > 0);
        const QString root = data + QStringLiteral("/cache-backups/vodka-epochs/");
        QVERIFY(!QDir(root + QStringLiteral("v0.5.5")).exists()); // the oldest went
        QCOMPARE(read(root + QStringLiteral("v0.7.1/cache/sub/b.bin")), QByteArray("BB"));
        QVERIFY(QDir(root + QStringLiteral("v0.7.0")).exists());
        QCOMPARE(read(runner + QStringLiteral("/cache/a.bin")), QByteArray("AAAA")); // the cache itself is untouched
        QVERIFY(QDir(root).entryList({QStringLiteral("*.new")}, QDir::Dirs).isEmpty());
    }

    void cacheCopyThatCannotBeWholeLeavesNothing()
    {
        QTemporaryDir dir;
        const QString runner = dir.filePath(QStringLiteral("runner"));
        const QString data = dir.filePath(QStringLiteral("launcher"));
        QDir().mkpath(runner + QStringLiteral("/cache"));
        write(runner + QStringLiteral("/cache/a.bin"), "AAAA");
        QString error;
        // not enough disk: asked for more spare room than any disk has
        QVERIFY(!VodkaVersions::keepCache(runner, data, QStringLiteral("v0.5.5"), {}, nullptr, &error, Q_INT64_C(1) << 60));
        QVERIFY(error.contains(QStringLiteral("disk")));
        // cancelled
        std::atomic_bool stop(true);
        QVERIFY(!VodkaVersions::keepCache(runner, data, QStringLiteral("v0.5.5"), {}, &stop, &error, 0));
        QVERIFY(QDir(data + QStringLiteral("/cache-backups/vodka-epochs")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
        QCOMPARE(read(runner + QStringLiteral("/cache/a.bin")), QByteArray("AAAA"));
    }

    void anotherVersionIsHeldToTheRuntimesList()
    {
        const RunnerSpec& spec = vodka();
        QCOMPARE(spec.fetchLists, QStringList{QStringLiteral("scripts/get-runtimes.ps1")});
        QVERIFY(!spec.fileSha256.isEmpty());
        RunnerUpdate::Entry other;
        other.kind = RunnerUpdate::Kind::Release;
        other.tag = QStringLiteral("v0.7.5");
        other.assetName = QStringLiteral("vodka-win64.zip");
        other.assetUrl = QStringLiteral("https://example.test/vodka-win64.zip");
        other.sha256 = QString(64, QLatin1Char('a'));
        const RunnerSpec chosen = RunnerManager::specForEntry(spec, other);
        QCOMPARE(chosen.releaseTag, QStringLiteral("v0.7.5"));
        QCOMPARE(chosen.fileSha256, spec.fileSha256); // the list's hash is kept: a release that changes it is refused
        QCOMPARE(chosen.fetches.size(), spec.fetches.size());
        // a runner with no list of fetches still drops the pin's per-file hashes
        RunnerSpec plain = spec;
        plain.fetches.clear();
        QVERIFY(RunnerManager::specForEntry(plain, other).fileSha256.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestVodka)
#include "tst_vodka.moc"
