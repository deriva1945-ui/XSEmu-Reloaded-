// XSEmu Reloaded: the crash doctor, the memory assistant, reversible per-game changes, the graphics
// file check, the cache cost of a release, the advanced variables of larp's catalog entry, and Discord's
// local presence protocol against a stand-in pipe.

#include "AppSettings.h"
#include "DiscordPresence.h"
#include "GameOverrides.h"
#include "GameTuning.h"
#include "Runner.h"

#include <QDir>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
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

    void larpsAdvancedVariablesComeLast()
    {
        const RunnerSpec* larp = Runners::find(QStringLiteral("larp"));
        QVERIFY(larp);
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
        const QList<GameOverrides::Row> rows = GameOverrides::rows(settings, kTitle, larp);
        int firstAdvanced = -1;
        QStringList keys;
        for (int i = 0; i < rows.size(); ++i) {
            keys << rows[i].key;
            if (rows[i].group.contains(QStringLiteral("advanced")) && firstAdvanced < 0)
                firstAdvanced = i;
            if (firstAdvanced >= 0)
                QVERIFY2(rows[i].group.contains(QStringLiteral("advanced")), qPrintable(rows[i].key));
        }
        QVERIFY(firstAdvanced > 0);
        QVERIFY(keys.contains(QStringLiteral("keptMips")));
        QVERIFY(keys.contains(QStringLiteral("controls")));
        QVERIFY(keys.contains(AppSettings::gameOptionKey(QStringLiteral("larp"), QStringLiteral("preload"))));
        // a choice reaches the run's environment as its variable
        bool found = false;
        for (const RunnerSpec::Setting& s : larp->settings)
            found = found || (s.key == QLatin1String("keptMips") && s.variable == QLatin1String("LARP_KEPT_MIPS_MB") && s.values.contains(QStringLiteral("512")) && s.advanced);
        QVERIFY(found);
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
        presence.start(QStringLiteral("123456789012345678"), QStringLiteral("A Game"), QDateTime::fromSecsSinceEpoch(1700000000));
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
        presence.stop();
        QVERIFY(nextFrame(client, in, &op, &body));
        QVERIFY(body.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).isNull());
        QVERIFY(!presence.connected());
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
