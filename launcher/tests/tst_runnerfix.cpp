// XSEmu Reloaded: larp's experimental switches as a possible cause in the crash doctor and the bug
// report; an uninstall takes only the program and keeps the player's data, its opt-in "delete the
// data too" copies the saves first, and an update over an installed larp (the release's UPDATE archive,
// else its FULL one) lands, with the real catalog's larp entry.

#include "AppSettings.h"
#include "BugReport.h"
#include "GameTuning.h"
#include "Paths.h"
#include "Runner.h"
#include "RunnerManager.h"
#include "RunnerUpdate.h"
#include "SaveSnapshots.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

namespace {
const QString kId = QStringLiteral("larp");
const QString kTitle = QStringLiteral("1234ABCD");

void put(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(bytes);
}

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString sha256(const QString& path)
{
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !h.addData(&f))
        return {};
    return QString::fromLatin1(h.result().toHex());
}

// a zip of `folder`'s entries `names`, made with the system's tar (Windows 10 and later) or python3
bool zip(const QString& folder, const QStringList& names, const QString& out)
{
    QProcess p;
    p.setWorkingDirectory(folder);
#ifdef Q_OS_WIN
    p.start(QStringLiteral("tar"), QStringList{QStringLiteral("-a"), QStringLiteral("-c"), QStringLiteral("-f"), out} + names);
#else
    p.start(QStringLiteral("python3"), {QStringLiteral("-c"),
                                        QStringLiteral("import sys,zipfile,os\n"
                                                       "z=zipfile.ZipFile(sys.argv[1],'w')\n"
                                                       "for n in sys.argv[2:]:\n"
                                                       "  for r,d,fs in os.walk(n):\n"
                                                       "    for f in fs: z.write(os.path.join(r,f))\n"),
                                        out}
                                        + names);
#endif
    return p.waitForFinished(60000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}
}

class TestRunnerFix : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    const RunnerSpec& larp() const { return *Runners::find(kId); }
    QString runnerDir() const { return Paths::runnerDir(kId); }
    QString saves() const { return QDir(runnerDir()).filePath(QStringLiteral("data/%1/saves").arg(kTitle)); }

    // an installed larp as the launcher leaves one after a few sessions: the program and the copy kept
    // from before its last update, the install record, and the player's data beside them
    void installedWithData(const QString& version = QStringLiteral("v1.3.1"))
    {
        QDir(runnerDir()).removeRecursively();
        put(QDir(larp().installDir()).filePath(larp().executable), "larp " + version.toUtf8());
        put(QDir(larp().installDir()).filePath(QStringLiteral("Larp/bin/xinput1_4.dll")), "mod menu");
        // NVIDIA Streamline, fetched beside larp.exe when the player asked for it (Streamline.h)
        put(QDir(larp().installDir()).filePath(QStringLiteral("Larp/bin/streamline/sl.interposer.dll")), "streamline");
        put(QDir(larp().installDir() + QStringLiteral(".old")).filePath(larp().executable), "larp older");
        put(QDir(runnerDir()).filePath(QStringLiteral("runner.json")),
            QJsonDocument(QJsonObject{{QStringLiteral("id"), kId},
                                      {QStringLiteral("version"), version},
                                      {QStringLiteral("previousVersion"), QStringLiteral("v1.2.2")},
                                      {QStringLiteral("executable"), larp().executable}})
                .toJson());
        put(QDir(saves()).filePath(QStringLiteral("0123/4567/slot1.dat")), "my game");
        put(QDir(runnerDir()).filePath(QStringLiteral("data/%1/settings.ini").arg(kTitle)), "fov=90");
        put(QDir(runnerDir()).filePath(QStringLiteral("cache/pipelines/blobs.bin")), "hours of compiling");
        put(QDir(runnerDir()).filePath(QStringLiteral("controls.ini")), "[keys]\njump=space\n");
        put(QDir(runnerDir()).filePath(QStringLiteral("controls-%1.ini").arg(kTitle)), "[keys]\njump=x\n");
        put(QDir(runnerDir()).filePath(QStringLiteral("stalls.log")), "none");
    }

    bool uninstallAndWait(RunnerManager& m, RunnerManager::UninstallData how, QString* why)
    {
        QSignalSpy gone(&m, &RunnerManager::uninstalled);
        if (!m.uninstall(kId, why, how))
            return false;
        if (!gone.wait(15000))
            return false;
        if (why)
            *why = gone.first().at(2).toString();
        return gone.first().at(1).toBool();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("XSEMU_RUNNERS_DIR", m_dir.filePath(QStringLiteral("runners")).toUtf8());
        qputenv("XSEMU_LAUNCHER_DATA", m_dir.filePath(QStringLiteral("launcher")).toUtf8());
        qputenv("XCL_DATA_ROOT", m_dir.filePath(QStringLiteral("xcl")).toUtf8());
        QVERIFY(Runners::find(kId));
    }

    void experimentalSwitchesAreAPossibleCause()
    {
        const RunnerSpec& spec = larp();
        // the switches that can close the game say so; the others do not
        QVERIFY(!GameTuning::riskyOptionWhy(kId, QStringLiteral("mfgUnlocker")).isEmpty());
        QVERIFY(!GameTuning::riskyOptionWhy(kId, QStringLiteral("preload")).isEmpty());
        QVERIFY(GameTuning::riskyOptionWhy(kId, QStringLiteral("skipIntro")).isEmpty());
        QVERIFY(GameTuning::riskyOptionWhy(QStringLiteral("other"), QStringLiteral("preload")).isEmpty());

        // the player's choices of the night it closed: runner-wide MFG unlocker and preload on
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        settings.setRunnerOption(kId, QStringLiteral("keyboard"), false);
        settings.setRunnerOption(kId, QStringLiteral("mfgUnlocker"), true);
        settings.setRunnerOption(kId, QStringLiteral("preload"), true);
        const QHash<QString, bool> choices = settings.runnerOptions(kId, kTitle);

        // a run the game ended by itself after 17 s is suspicious; one of an hour, or one stopped, is not
        const QVariantMap shortRun{{QStringLiteral("ended"), QStringLiteral("byItself")}, {QStringLiteral("seconds"), 17}};
        QVERIFY(GameTuning::suspiciousRun(shortRun));
        QVERIFY(!GameTuning::suspiciousRun({{QStringLiteral("ended"), QStringLiteral("byItself")}, {QStringLiteral("seconds"), 3600}}));
        QVERIFY(!GameTuning::suspiciousRun({{QStringLiteral("seconds"), 17}}));
        QVERIFY(GameTuning::suspiciousRun({{QStringLiteral("exitCode"), int(0xC0000005u)}, {QStringLiteral("seconds"), 3600}}));

        GameTuning::Diagnosis d;
        GameTuning::addRiskyOptions(d, spec, choices, false);
        QVERIFY(!d.known());
        GameTuning::addRiskyOptions(d, spec, choices, true);
        QCOMPARE(d.cause, GameTuning::Cause::RiskyOptions);
        QCOMPARE(d.riskyOptions.size(), 2);
        QVERIFY(d.explanation.contains(QStringLiteral("Multi frame generation unlocker")));
        QVERIFY(d.explanation.contains(QStringLiteral("Preload")));
        // the remedy turns them off for this game, reversibly, and leaves the runner-wide choice alone
        QVERIFY(d.changes.contains(GameTuning::Change{AppSettings::gameOptionKey(kId, QStringLiteral("mfgUnlocker")), false}));
        QVERIFY(d.changes.contains(GameTuning::Change{AppSettings::gameOptionKey(kId, QStringLiteral("preload")), false}));
        GameTuning::apply(settings, kTitle, QStringLiteral("crash"), d.changes);
        QVERIFY(!settings.runnerOptions(kId, kTitle).value(QStringLiteral("mfgUnlocker")));
        QVERIFY(settings.runnerOptions(kId).value(QStringLiteral("mfgUnlocker")));
        QVERIFY(GameTuning::undo(settings, kTitle, QStringLiteral("crash")));
        QVERIFY(settings.runnerOptions(kId, kTitle).value(QStringLiteral("mfgUnlocker")));

        // a crash with a cause of its own keeps it and names the switches too
        GameTuning::Diagnosis removed = GameTuning::diagnose(int(0x887A0005u), kId, GameTuning::kVendorNvidia, 8ull << 30);
        GameTuning::addRiskyOptions(removed, spec, choices, true);
        QCOMPARE(removed.cause, GameTuning::Cause::DeviceRemoved);
        QVERIFY(removed.explanation.contains(QStringLiteral("Preload")));
        QCOMPARE(removed.changes.first(), (GameTuning::Change{QStringLiteral("device_type"), QStringLiteral("lockhart")}));

        // nothing risky on: nothing said
        GameTuning::Diagnosis none;
        GameTuning::addRiskyOptions(none, spec, {}, true);
        QVERIFY(!none.known() && none.changes.isEmpty());

        // the bug report shows them with their variables, and a run that ended by itself
        BugReport::Info info;
        info.runnerName = spec.name;
        info.experimental = GameTuning::riskyOptionsOn(spec, choices);
        QCOMPARE(info.experimental.size(), 2);
        info.endedBySelfAfter = 17;
        const QString md = BugReport::markdown(info);
        QVERIFY2(md.contains(QStringLiteral("### Experimental switches on")), qPrintable(md));
        QVERIFY2(md.contains(QStringLiteral("LARP_MFG_UNLOCKER=1")), qPrintable(md));
        QVERIFY2(md.contains(QStringLiteral("LARP_PRELOAD=1")), qPrintable(md));
        QVERIFY2(md.contains(QStringLiteral("ended by itself after 17 s")), qPrintable(md));
    }

    void uninstallKeepsThePlayersData()
    {
        installedWithData();
        RunnerManager m;
        QCOMPARE(m.status(kId).state, RunnerManager::State::Installed);
        QString why;
        QVERIFY2(uninstallAndWait(m, RunnerManager::UninstallData::Keep, &why), qPrintable(why));

        // the program, the copy kept for a rollback and the install record are gone...
        QVERIFY(!QFileInfo::exists(larp().installDir()));
        QVERIFY(!QFileInfo::exists(larp().installDir() + QStringLiteral(".old")));
        QVERIFY(!QFileInfo::exists(QDir(runnerDir()).filePath(QStringLiteral("runner.json"))));
        // ...and every file of the player's is where it was
        QCOMPARE(readAll(QDir(saves()).filePath(QStringLiteral("0123/4567/slot1.dat"))), QByteArray("my game"));
        QCOMPARE(readAll(QDir(runnerDir()).filePath(QStringLiteral("data/%1/settings.ini").arg(kTitle))), QByteArray("fov=90"));
        QCOMPARE(readAll(QDir(runnerDir()).filePath(QStringLiteral("cache/pipelines/blobs.bin"))), QByteArray("hours of compiling"));
        QCOMPARE(readAll(QDir(runnerDir()).filePath(QStringLiteral("controls.ini"))), QByteArray("[keys]\njump=space\n"));
        QCOMPARE(readAll(QDir(runnerDir()).filePath(QStringLiteral("controls-%1.ini").arg(kTitle))), QByteArray("[keys]\njump=x\n"));
        QCOMPARE(readAll(QDir(runnerDir()).filePath(QStringLiteral("stalls.log"))), QByteArray("none"));

        // and the card offers Install again, in this launcher and in the next one started
        QCOMPARE(m.status(kId).state, RunnerManager::State::NotInstalled);
        QVERIFY(m.status(kId).error.isEmpty());
        RunnerManager next;
        QCOMPARE(next.status(kId).state, RunnerManager::State::NotInstalled);
    }

    void uninstallAfterAFailedUpdateStillOffersInstall()
    {
        installedWithData();
        put(QDir(runnerDir()).filePath(QStringLiteral("install-failed.json")),
            QJsonDocument(QJsonObject{{QStringLiteral("error"), QStringLiteral("The installed larp is in use; stop it and try again.")}}).toJson());
        put(QDir(runnerDir()).filePath(QStringLiteral("staging/Larp/bin/larp.exe")), "half");
        put(QDir(runnerDir()).filePath(QStringLiteral("download/larp-v1.2.4-windows-FULL.zip")), "part");
        put(QDir(runnerDir()).filePath(QStringLiteral("install.log")), "log");
        RunnerManager m;
        QString why;
        QVERIFY2(uninstallAndWait(m, RunnerManager::UninstallData::Keep, &why), qPrintable(why));
        // what the failed install left is the program's too, and it does not hold the card at Failed
        for (const QString& gone : {QStringLiteral("install-failed.json"), QStringLiteral("install.log"), QStringLiteral("staging"), QStringLiteral("download")})
            QVERIFY2(!QFileInfo::exists(QDir(runnerDir()).filePath(gone)), qPrintable(gone));
        QCOMPARE(m.status(kId).state, RunnerManager::State::NotInstalled);
        QVERIFY(QFileInfo::exists(QDir(saves()).filePath(QStringLiteral("0123/4567/slot1.dat"))));
    }

    void deletingTheDataCopiesTheSavesFirst()
    {
        installedWithData();
        RunnerManager m;
        m.setGameForTitle([](const QString& titleId) { return titleId == kTitle ? QStringLiteral("Example.Game_1") : QString(); });
        QString why;
        QVERIFY2(uninstallAndWait(m, RunnerManager::UninstallData::Delete, &why), qPrintable(why));
        QVERIFY(!QFileInfo::exists(runnerDir()));
        const QList<SaveSnapshots::Snapshot> kept = SaveSnapshots::list(Paths::launcherDataDir(), QStringLiteral("Example.Game_1"));
        QCOMPARE(kept.size(), 1);
        QCOMPARE(kept.first().runner, kId);
        QCOMPARE(kept.first().reason, QStringLiteral("uninstall"));
        QCOMPARE(SaveSnapshots::readFile(kept.first(), QStringLiteral("saves/0123/4567/slot1.dat")), QByteArray("my game"));
        QCOMPARE(m.status(kId).state, RunnerManager::State::NotInstalled);
    }

    void deletingTheDataStopsWhenTheSavesCannotBeCopied()
    {
        installedWithData();
        RunnerManager m;
        // the save history's folder is a file: no copy can be made there, so nothing is deleted
        const QString history = SaveSnapshots::root(Paths::launcherDataDir());
        QDir(history).removeRecursively();
        put(history, "not a folder");
        QString why;
        QVERIFY(!m.uninstall(kId, &why, RunnerManager::UninstallData::Delete));
        QVERIFY(!why.isEmpty());
        QCOMPARE(readAll(QDir(saves()).filePath(QStringLiteral("0123/4567/slot1.dat"))), QByteArray("my game"));
        QCOMPARE(m.status(kId).state, RunnerManager::State::Installed);
        QFile::remove(history);
    }

    // the update the Runners card or the version picker starts over larp v1.3.1, with the release's
    // UPDATE archive laid out as `prefix` (Larp/bin/larp.exe, or bin/larp.exe) and its FULL archive
    void anUpdateOverTheInstalledLarpLands_data()
    {
        QTest::addColumn<QString>("prefix");
        QTest::addColumn<bool>("updateUsable");
        QTest::addColumn<QString>("tag");
        QTest::newRow("update archive with Larp/") << QStringLiteral("Larp/") << true << QStringLiteral("v1.3.2");
        QTest::newRow("update archive with bin/ at the top") << QString() << true << QStringLiteral("v1.3.2");
        QTest::newRow("update archive without the program") << QStringLiteral("none") << false << QStringLiteral("v1.3.2");
        // LarpCity's newer releases: the same layout (Larp\ at the top), extracted over the install
        QTest::newRow("v1.3.3") << QStringLiteral("Larp/") << true << QStringLiteral("v1.3.3");
        QTest::newRow("v1.3.4-rc.2") << QStringLiteral("Larp/") << true << QStringLiteral("v1.3.4-rc.2");
        QTest::newRow("v1.4-rc.1") << QStringLiteral("Larp/") << true << QStringLiteral("v1.4-rc.1");
    }

    void anUpdateOverTheInstalledLarpLands()
    {
        QFETCH(QString, prefix);
        QFETCH(bool, updateUsable);
        QFETCH(QString, tag);
        installedWithData();
        const QString pkg = m_dir.filePath(QStringLiteral("pkg-%1").arg(QTest::currentDataTag()).replace(QLatin1Char(' '), QLatin1Char('-')));
        QDir(pkg).removeRecursively();
        put(QDir(pkg).filePath(QStringLiteral("full/Larp/bin/larp.exe")), QStringLiteral("larp %1 full").arg(tag).toUtf8());
        put(QDir(pkg).filePath(QStringLiteral("full/Larp/README.txt")), "readme");
        if (prefix == QLatin1String("none"))
            put(QDir(pkg).filePath(QStringLiteral("update/Larp/shader-replace/a.bin")), "shader");
        else
            put(QDir(pkg).filePath(QStringLiteral("update/%1bin/larp.exe").arg(prefix)), QStringLiteral("larp %1 update").arg(tag).toUtf8());
        const QString full = QDir(pkg).filePath(QStringLiteral("larp-%1-windows-FULL.zip").arg(tag));
        const QString update = QDir(pkg).filePath(QStringLiteral("larp-%1-windows-UPDATE.zip").arg(tag));
        QVERIFY(zip(QDir(pkg).filePath(QStringLiteral("full")), {QStringLiteral("Larp")}, full));
        QVERIFY(zip(QDir(pkg).filePath(QStringLiteral("update")), QDir(QDir(pkg).filePath(QStringLiteral("update"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot), update));

        RunnerUpdate::Entry entry;
        entry.kind = RunnerUpdate::Kind::Release;
        entry.tag = tag;
        entry.assetName = QFileInfo(full).fileName();
        entry.assetUrl = QUrl::fromLocalFile(full).toString();
        entry.sha256 = sha256(full);
        entry.updateAssetName = QFileInfo(update).fileName();
        entry.updateAssetUrl = QUrl::fromLocalFile(update).toString();
        entry.updateSha256 = sha256(update);

        RunnerManager m;
        QSignalSpy done(&m, &RunnerManager::installFinished);
        QString why;
        // upstream v0.7.3: nothing installs before the player accepts the terms its files come under
        QVERIFY(m.acceptTerms(kId, m.spec(kId)->termsKey()));
        QVERIFY2(m.installChosen(kId, entry, &why), qPrintable(why));
        QVERIFY(done.wait(60000));
        const QString log = QString::fromUtf8(readAll(m.installLogPath(kId)));
        QVERIFY2(done.first().at(1).toBool(), qPrintable(done.first().at(2).toString() + QStringLiteral("\n") + log));
        const RunnerManager::Status st = m.status(kId);
        QCOMPARE(st.state, RunnerManager::State::Installed);
        QCOMPARE(st.installedVersion, tag);
        QCOMPARE(st.previousVersion, QStringLiteral("v1.3.1"));
        const QString exe = QDir(larp().installDir()).filePath(larp().executable);
        QCOMPARE(readAll(exe), updateUsable ? QByteArray(QStringLiteral("larp %1 update").arg(tag).toUtf8()) : QByteArray(QStringLiteral("larp %1 full").arg(tag).toUtf8()));
        // the update archive carries only what changed: what it lacks comes from the installed copy
        if (updateUsable)
            QCOMPARE(readAll(QDir(larp().installDir()).filePath(QStringLiteral("Larp/bin/xinput1_4.dll"))), QByteArray("mod menu"));
        QCOMPARE(readAll(QDir(saves()).filePath(QStringLiteral("0123/4567/slot1.dat"))), QByteArray("my game"));
        QCOMPARE(readAll(QDir(runnerDir()).filePath(QStringLiteral("cache/pipelines/blobs.bin"))), QByteArray("hours of compiling"));
        // Streamline is in no larp package: it follows larp.exe into the new copy, whichever archive landed
        QCOMPARE(readAll(QDir(larp().installDir()).filePath(QStringLiteral("Larp/bin/streamline/sl.interposer.dll"))), QByteArray("streamline"));
    }

    // XSEmu Reloaded: larp requires a SHA-256. A version the picker lists without one (or with only a
    // mirror's) is refused before anything is downloaded; the pinned release installs with the catalog's
    // own digest and mirrors, whatever the listing carried.
    void aChosenVersionWithoutASha256IsRefused()
    {
        installedWithData();
        RunnerManager m;
        QVERIFY(m.acceptTerms(kId, m.spec(kId)->termsKey()));
        RunnerUpdate::Entry entry;
        entry.kind = RunnerUpdate::Kind::Release;
        entry.tag = QStringLiteral("v1.3.3");
        entry.assetName = QStringLiteral("larp-v1.3.3-windows-FULL.zip");
        entry.assetUrl = QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("nowhere/larp-v1.3.3-windows-FULL.zip"))).toString();
        entry.sumsUrl = QStringLiteral("https://git.larpcity.xyz/larpcity/larp/releases/download/v1.3.3/SHA256SUMS.txt");
        QVERIFY(!entry.verified());
        QString why;
        QVERIFY(!m.installChosen(kId, entry, &why));
        QVERIFY2(why.contains(QStringLiteral("v1.3.3")), qPrintable(why));
        QVERIFY(m.busyId().isEmpty());
        QCOMPARE(m.status(kId).installedVersion, QStringLiteral("v1.3.1"));
        // a mirror's digest does not count
        entry.sha256 = QString(64, QLatin1Char('a'));
        entry.from = QStringLiteral("git.gtahub.st");
        QVERIFY(!m.installChosen(kId, entry, &why));
        QVERIFY(m.busyId().isEmpty());

        // the pinned tag, listed with no digest: the catalog's digest, per-file hashes and mirrors
        RunnerUpdate::Entry pinned;
        pinned.kind = RunnerUpdate::Kind::Release;
        pinned.tag = larp().releaseTag;
        pinned.assetName = larp().assetName;
        pinned.assetUrl = QStringLiteral("https://example.invalid/") + larp().assetName;
        QVERIFY(!pinned.verified());
        QVERIFY(RunnerManager::unverifiedRefusal(larp(), pinned).isEmpty());
        const RunnerSpec chosen = RunnerManager::specForEntry(larp(), pinned);
        QCOMPARE(chosen.assetSha256, larp().assetSha256);
        QCOMPARE(chosen.assetSha256.size(), 64);
        QCOMPARE(chosen.assetUrl, larp().assetUrl);
        QCOMPARE(chosen.mirrors.size(), larp().mirrors.size());
        QVERIFY(!chosen.mirrors.isEmpty());
        // a verified version other than the pin installs as listed
        RunnerUpdate::Entry other = entry;
        other.from.clear();
        QVERIFY(RunnerManager::unverifiedRefusal(larp(), other).isEmpty());
        QCOMPARE(RunnerManager::specForEntry(larp(), other).assetSha256, other.sha256);
    }

    // XSEmu Reloaded: VODKA is withdrawn (its home is gone), so even with a newer release remembered from
    // before nothing is installed or offered, and a copy already installed stays installed and runs as it
    // is. larp takes the newest.
    void aWithdrawnVodkaIsKeptAndNeverInstalled()
    {
        const RunnerSpec* vodka = Runners::find(QStringLiteral("vodka"));
        QVERIFY(vodka && !vodka->fetches.isEmpty());
        QVERIFY(larp().fetches.isEmpty());
        const auto release = [](const QString& tag, const QString& asset) {
            return QJsonObject{{QStringLiteral("kind"), QStringLiteral("release")},
                               {QStringLiteral("tag"), tag},
                               {QStringLiteral("asset"), asset},
                               {QStringLiteral("url"), QStringLiteral("https://example.invalid/") + asset},
                               {QStringLiteral("sha256"), QString(64, QLatin1Char('a'))}};
        };
        const QString cache = QDir(Paths::launcherDataDir()).filePath(QStringLiteral("runner-updates.json"));
        put(cache, QJsonDocument(QJsonObject{{QStringLiteral("runners"),
                                              QJsonObject{{QStringLiteral("vodka"), release(QStringLiteral("v0.9.0"), vodka->assetName)},
                                                          {kId, release(QStringLiteral("v1.3.9"), QStringLiteral("larp-v1.3.9-windows-FULL.zip"))}}}})
                       .toJson());
        QDir(Paths::runnerDir(vodka->id)).removeRecursively();
        {
            RunnerManager m;
            QVERIFY(m.updates().entry(vodka->id).verified());
            QVERIFY(vodka->retired());
            QCOMPARE(m.freshInstallVersion(vodka->id), QString());
            QCOMPARE(m.status(vodka->id).state, RunnerManager::State::Unavailable);
            QString why;
            QVERIFY(!m.install(vodka->id, &why));
            QVERIFY2(why.contains(vodka->withdrawn), qPrintable(why));
            QCOMPARE(m.freshInstallVersion(kId), QStringLiteral("v1.3.9"));
        }
        // installed at its pin: it stays as it is, with no update offered
        put(QDir(vodka->installDir()).filePath(vodka->executable), "vodka");
        put(QDir(Paths::runnerDir(vodka->id)).filePath(QStringLiteral("runner.json")),
            QJsonDocument(QJsonObject{{QStringLiteral("id"), vodka->id}, {QStringLiteral("version"), vodka->pinnedVersion()}, {QStringLiteral("executable"), vodka->executable}}).toJson());
        {
            RunnerManager m;
            QCOMPARE(m.status(vodka->id).updateVersion, QString());
            QCOMPARE(m.status(vodka->id).state, RunnerManager::State::Installed);
            QVERIFY(m.isRunnable(vodka->id));
        }
        QDir(Paths::runnerDir(vodka->id)).removeRecursively();
        QFile::remove(cache);
    }

    // LarpCity's releases after v1.2.4: their order, and that a prerelease is offered only on a channel
    // the player picked (the real catalog's larp entry)
    void newerLarpVersionsAndChannels()
    {
        QVERIFY(RunnerUpdate::isNewerTag(QStringLiteral("v1.2.5"), QStringLiteral("v1.2.4")));
        QVERIFY(RunnerUpdate::isNewerTag(QStringLiteral("v1.2.6-rc.2"), QStringLiteral("v1.2.5")));
        QVERIFY(RunnerUpdate::isNewerTag(QStringLiteral("v1.2.6-rc.2"), QStringLiteral("v1.2.6-rc.1")));
        QVERIFY(!RunnerUpdate::isNewerTag(QStringLiteral("v1.2.6-rc.2"), QStringLiteral("v1.2.6")));
        QVERIFY(RunnerUpdate::isNewerTag(QStringLiteral("v1.3.0-rc.1"), QStringLiteral("v1.2.6-rc.2")));
        QVERIFY(!RunnerUpdate::isNewerTag(QStringLiteral("v1.2.4"), QStringLiteral("v1.3.0-rc.1")));
        const RunnerSpec& spec = larp();
        QVERIFY(spec.requireSha256);
        const RunnerSpec stable = spec.forChannel(QString());
        QVERIFY(stable.ownsTag(QStringLiteral("v1.2.5")));
        QVERIFY(!stable.ownsTag(QStringLiteral("v1.2.6-rc.2")));
        QVERIFY(!stable.ownsTag(QStringLiteral("v1.3.0-rc.1")));
        QVERIFY(!stable.prereleaseVersions); // v1.2.5 is published as a prerelease: not offered on stable
        const RunnerSpec rc = spec.forChannel(QStringLiteral("rc"));
        QVERIFY(rc.ownsTag(QStringLiteral("v1.2.6-rc.2")));
        QVERIFY(rc.ownsTag(QStringLiteral("v1.3.0-rc.1")));
        QVERIFY(rc.ownsTag(QStringLiteral("v1.2.5")));
        QVERIFY(rc.prereleaseVersions);
    }

    // the shader cache line of each release's notes, in LarpCity's words
    void cacheImpactOfTheNewerReleases()
    {
        QCOMPARE(GameTuning::cacheCost(QStringLiteral("> - **Shader cache impact: NONE vs v1.2.4 and rc.1.** Translated shaders are reused.")),
                 GameTuning::CacheCost::None);
        QCOMPARE(GameTuning::cacheCost(QStringLiteral("> - **Shader cache impact: NONE vs v1.2.6-rc.1, v1.2.5 and v1.2.4.**\nrc.1 plus 13 reviewed Cache: NONE changes")),
                 GameTuning::CacheCost::None);
        // v1.3.0-rc.1: a section of its own, the translation FULL once, then a partial pipeline rebuild;
        // an earlier line mentions v1.2.5's "Cache: NONE" fixes, which is not this release's cost
        const QString v130 = QStringLiteral("v1.2.4 plus the reviewed Cache: NONE fixes.\n### Shader cache impact\n"
                                            "- **Shader translation: FULL, once** (about 5 minutes on an RTX 3070 Ti).\n"
                                            "- **Pipelines:** rebuilt for the programs whose translated output changed.");
        QCOMPARE(GameTuning::cacheCost(v130), GameTuning::CacheCost::Full);
        QCOMPARE(GameTuning::cacheCost(QStringLiteral("Cache: PARTIAL")), GameTuning::CacheCost::Partial);
        QCOMPARE(GameTuning::cacheCost(QStringLiteral("Cache: shader-change")), GameTuning::CacheCost::Full);
        QCOMPARE(GameTuning::cacheCost(QStringLiteral("Bug fixes.")), GameTuning::CacheCost::Unknown);
        QVERIFY(!GameTuning::cacheCostText(GameTuning::CacheCost::Full).isEmpty());
    }
};

QTEST_MAIN(TestRunnerFix)
#include "tst_runnerfix.moc"
