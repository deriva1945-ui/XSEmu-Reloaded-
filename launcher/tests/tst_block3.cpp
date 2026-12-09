// XSEmu Reloaded, block 3: the gamepad, the adaptive memory budget and the warm-up estimate, the
// reversible session, the known problems search and signed presets.
#include "AppSettings.h"
#include "Game.h"
#include "GamepadInput.h"
#include "GameTuning.h"
#include "KnownIssues.h"
#include "Library.h"
#include "ModLibrary.h"
#include "PresetSigning.h"
#include "SaveSnapshots.h"
#include "SessionCheckpoint.h"
#include "SessionLearning.h"
#include "SettingsProfile.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

namespace {
const QString kTitle = QStringLiteral("1234ABCD");

void write(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(bytes);
}

QByteArray read(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
}

class TestBlock3 : public QObject {
    Q_OBJECT
private slots:
    void gamepadButtonsFromStick();
    void gamepadPressAndRepeat();
    void gamepadMenuChord();
    void gamepadEmptySlotsReadOnceASecond();
    void sessionVerdicts();
    void ladderSteps();
    void learnMovesTheStepAndTakesItBack();
    void warmupEstimate();
    void checkpointRoundTrip();
    void checkpointMissingSnapshot();
    void knownIssuesModel();
    void knownIssuesSearch();
    void knownIssuesParse();
    void presetSignAndCheck();
};

void TestBlock3::gamepadButtonsFromStick()
{
    QCOMPARE(GamepadInput::buttons(0x1000, 0, 0), quint32(GamepadInput::A));
    QCOMPARE(GamepadInput::buttons(0, 0, 20000), quint32(GamepadInput::Up));
    QCOMPARE(GamepadInput::buttons(0, 0, -20000), quint32(GamepadInput::Down));
    QCOMPARE(GamepadInput::buttons(0, -20000, 0), quint32(GamepadInput::Left));
    QCOMPARE(GamepadInput::buttons(0, 20000, 0), quint32(GamepadInput::Right));
    QCOMPARE(GamepadInput::buttons(0, 10000, -10000), quint32(0)); // inside the dead zone
}

void TestBlock3::gamepadEmptySlotsReadOnceASecond()
{
    // XInput is slow to answer for a slot with no pad: the empty ones are read on every tenth tick only
    const quint32 all = 0xF;
    QCOMPARE(GamepadInput::slotsToRead(0, 0), all);          // the first tick looks at every slot
    QCOMPARE(GamepadInput::slotsToRead(1, 0), quint32(0));   // no pad: nothing until the next rescan
    QCOMPARE(GamepadInput::slotsToRead(9, 0), quint32(0));
    QCOMPARE(GamepadInput::slotsToRead(10, 0), all);
    QCOMPARE(GamepadInput::slotsToRead(3, 0x2), quint32(0x2)); // a pad in slot 1: read on every tick
    QCOMPARE(GamepadInput::slotsToRead(20, 0x2), all);
}

void TestBlock3::gamepadPressAndRepeat()
{
    GamepadInput pad;
    QSignalSpy pressed(&pad, &GamepadInput::pressed);
    pad.feed(GamepadInput::A, 0);
    QCOMPARE(pressed.size(), 1);
    pad.feed(GamepadInput::A, 1000); // A does not repeat
    QCOMPARE(pressed.size(), 1);
    pad.feed(0, 1100);
    pad.feed(GamepadInput::A, 1200); // a new press
    QCOMPARE(pressed.size(), 2);
    pressed.clear();

    pad.feed(GamepadInput::Down, 2000);
    QCOMPARE(pressed.size(), 1);
    pad.feed(GamepadInput::Down, 2000 + GamepadInput::kRepeatDelayMs - 1);
    QCOMPARE(pressed.size(), 1);
    pad.feed(GamepadInput::Down, 2000 + GamepadInput::kRepeatDelayMs);
    QCOMPARE(pressed.size(), 2);
    pad.feed(GamepadInput::Down, 2000 + GamepadInput::kRepeatDelayMs + GamepadInput::kRepeatMs);
    QCOMPARE(pressed.size(), 3);
    QCOMPARE(pressed.last().first().value<GamepadInput::Button>(), GamepadInput::Down);
}

void TestBlock3::gamepadMenuChord()
{
    GamepadInput pad;
    QSignalSpy chord(&pad, &GamepadInput::menuChord);
    const quint32 both = GamepadInput::Back | GamepadInput::Start;
    pad.feed(both, 0);
    pad.feed(both, GamepadInput::kChordMs - 1);
    QCOMPARE(chord.size(), 0);
    pad.feed(both, GamepadInput::kChordMs);
    QCOMPARE(chord.size(), 1);
    pad.feed(both, GamepadInput::kChordMs * 3); // once a hold
    QCOMPARE(chord.size(), 1);
    pad.feed(0, 5000);
    pad.feed(both, 6000);
    pad.feed(both, 6000 + GamepadInput::kChordMs);
    QCOMPARE(chord.size(), 2);
    // Start alone never opens it
    pad.feed(GamepadInput::Start, 9000);
    pad.feed(GamepadInput::Start, 9000 + GamepadInput::kChordMs * 2);
    QCOMPARE(chord.size(), 2);
}

void TestBlock3::sessionVerdicts()
{
    using SessionLearning::Session;
    Session oom;
    oom.exitCode = int(0xC0000409);
    oom.minutes = 30;
    QVERIFY(oom.bad());
    QVERIFY(!oom.good());
    Session stalls{{}, 10, 30, 0, 0};
    QVERIFY(stalls.bad());
    Session fine{{}, 20, 2, 0, 0};
    QVERIFY(fine.good());
    QVERIFY(!fine.bad());
    Session shortRun{{}, 5, 0, 0, 0};
    QVERIFY(!shortRun.good());
    QVERIFY(!shortRun.bad());
}

void TestBlock3::ladderSteps()
{
    using SessionLearning::Session;
    QVERIFY(SessionLearning::changesFor(0, QStringLiteral("larp")).isEmpty());
    const auto one = SessionLearning::changesFor(1, QStringLiteral("larp"));
    QCOMPARE(one.size(), 1);
    QCOMPARE(one.first().value.toString(), QStringLiteral("1024"));
    const auto two = SessionLearning::changesFor(2, QStringLiteral("larp-amd"));
    QCOMPARE(two.size(), 2);
    QCOMPARE(two.at(0).value.toString(), QStringLiteral("512"));
    QCOMPARE(two.at(1).key, QStringLiteral("option/larp-amd/streamBudget"));
    QCOMPARE(SessionLearning::changesFor(3, QStringLiteral("larp")).size(), 3);

    const Session bad{{}, 10, 40, 0, 1};
    const Session good{{}, 20, 0, 0, 1};
    QCOMPARE(SessionLearning::nextLevel({}, 1), 1);
    QCOMPARE(SessionLearning::nextLevel({bad}, 1), 2);
    QCOMPARE(SessionLearning::nextLevel({bad}, 3), 3);
    QCOMPARE(SessionLearning::nextLevel({good, good}, 1), 1);
    QCOMPARE(SessionLearning::nextLevel({good, good, good}, 1), 0);
    QCOMPARE(SessionLearning::nextLevel({good, good, good}, 0), 0);
    Session earlier = good;
    earlier.level = 2; // run at another step: does not count
    QCOMPARE(SessionLearning::nextLevel({earlier, good, good}, 1), 1);
}

void TestBlock3::learnMovesTheStepAndTakesItBack()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    settings.setGameOverride(kTitle, QStringLiteral("keptMips"), QStringLiteral("2048")); // the player's own
    const QString data = dir.path();
    using SessionLearning::Session;

    bool changed = false;
    QCOMPARE(SessionLearning::learn(settings, data, kTitle, QStringLiteral("larp"), Session{QDateTime::currentDateTime(), 10, 40, 0, 0}, &changed), 1);
    QVERIFY(changed);
    QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("keptMips")).toString(), QStringLiteral("1024"));
    QCOMPARE(SessionLearning::currentLevel(settings, kTitle), 1);

    QCOMPARE(SessionLearning::learn(settings, data, kTitle, QStringLiteral("larp"), Session{QDateTime::currentDateTime(), 10, 40, 0, 0}, &changed), 2);
    QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("keptMips")).toString(), QStringLiteral("512"));
    QVERIFY(settings.gameOverrides(kTitle).value(QStringLiteral("option/larp/streamBudget")).toBool());

    for (int i = 0; i < 2; ++i) {
        QCOMPARE(SessionLearning::learn(settings, data, kTitle, QStringLiteral("larp"), Session{QDateTime::currentDateTime(), 30, 0, 0, 0}, &changed), 2);
        QVERIFY(!changed);
    }
    QCOMPARE(SessionLearning::learn(settings, data, kTitle, QStringLiteral("larp"), Session{QDateTime::currentDateTime(), 30, 0, 0, 0}, &changed), 1);
    QVERIFY(changed);
    QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("keptMips")).toString(), QStringLiteral("1024"));
    QVERIFY(!settings.gameOverrides(kTitle).contains(QStringLiteral("option/larp/streamBudget")));

    for (int i = 0; i < 3; ++i)
        SessionLearning::learn(settings, data, kTitle, QStringLiteral("larp"), Session{QDateTime::currentDateTime(), 30, 0, 0, 0});
    QCOMPARE(SessionLearning::currentLevel(settings, kTitle), 0);
    // back at the defaults: the player's own value is back
    QCOMPARE(settings.gameOverrides(kTitle).value(QStringLiteral("keptMips")).toString(), QStringLiteral("2048"));
    QVERIFY(!settings.gameOverrides(kTitle).contains(QStringLiteral("tuning/adaptiveLevel")));
    QCOMPARE(SessionLearning::history(data, kTitle).size(), 8);
}

void TestBlock3::warmupEstimate()
{
    QCOMPARE(SessionLearning::warmupSeconds({}, QStringLiteral("larp")), -1.0);
    WarmupRun a;
    a.runnerId = QStringLiteral("larp");
    a.done = 1000;
    a.total = 6000;
    a.tookS = 100; // 10 a second
    WarmupRun b = a;
    b.done = 3000;
    b.tookS = 100; // 30 a second
    WarmupRun c = a;
    c.done = 2000;
    c.tookS = 100; // 20 a second: the median
    WarmupRun other = a;
    other.runnerId = QStringLiteral("larp-amd");
    other.done = 1;
    WarmupRun tooShort = a;
    tooShort.tookS = 1;
    QCOMPARE(SessionLearning::warmupSeconds({a, b, c, other, tooShort}, QStringLiteral("larp")), 300.0);
    QCOMPARE(SessionLearning::durationText(300), QStringLiteral("about 5 minutes"));
    QCOMPARE(SessionLearning::durationText(30), QStringLiteral("about a minute"));
    QCOMPARE(SessionLearning::durationText(3 * 3600), QStringLiteral("about 3.0 hours"));
    QVERIFY(SessionLearning::durationText(-1).isEmpty());
}

void TestBlock3::checkpointRoundTrip()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    const QString data = dir.filePath(QStringLiteral("launcher-data"));

    // a game with two mods
    const QString gameFolder = dir.filePath(QStringLiteral("games/Coastline"));
    write(QDir(gameFolder).filePath(QStringLiteral("MicrosoftGame.config")),
          R"(<?xml version="1.0" encoding="utf-8"?>
<Game configVersion="1">
  <Identity Name="Fixture.Coastline" Publisher="CN=Fixture" Version="1.0.0.0"/>
  <ExecutableList><Executable Name="Coastline.exe" Id="Game"/></ExecutableList>
</Game>
)");
    write(QDir(gameFolder).filePath(QStringLiteral("Coastline.exe")), "MZ");
    write(QDir(gameFolder).filePath(QStringLiteral("world.pak")), "v1");
    const Game game = Library::readGame(gameFolder);
    const QString title = game.titleId();
    const ModLibrary mods(QDir(data).filePath(QStringLiteral("mods")));
    QString error;
    write(dir.filePath(QStringLiteral("src/A/world.pak")), "A");
    write(dir.filePath(QStringLiteral("src/B/world.pak")), "B");
    const auto a = mods.add(dir.filePath(QStringLiteral("src/A")), game, QStringLiteral("A"), {}, &error);
    const auto b = mods.add(dir.filePath(QStringLiteral("src/B")), game, QStringLiteral("B"), {}, &error);
    QVERIFY2(a && b, qPrintable(error));

    // its saves, and the copy taken before the session
    const QString saves = dir.filePath(QStringLiteral("runner-data/saves"));
    write(QDir(saves).filePath(QStringLiteral("slot1.sav")), "before");
    SaveSnapshots::Snapshot snap;
    QVERIFY2(SaveSnapshots::take(data, title, QStringLiteral("larp"), saves, QStringLiteral("session"), &error, &snap), qPrintable(error));

    settings.setGameOverride(title, QStringLiteral("keptMips"), QStringLiteral("1024"));
    const SessionCheckpoint::Checkpoint before = SessionCheckpoint::take(settings, mods, title, QStringLiteral("larp"), snap.path);
    QVERIFY(before.valid());
    QCOMPARE(before.mods.size(), 2);
    QVERIFY(SessionCheckpoint::save(data, title, before));
    const SessionCheckpoint::Checkpoint loaded = SessionCheckpoint::load(data, title);
    QCOMPARE(loaded.overrides, before.overrides);
    QCOMPARE(loaded.mods.first().id, a->id);
    QCOMPARE(loaded.saveSnapshot, snap.path);

    // the session changes all of it
    settings.setGameOverride(title, QStringLiteral("keptMips"), QStringLiteral("512"));
    settings.setGameOverride(title, QStringLiteral("device_type"), QStringLiteral("lockhart"));
    QVERIFY(mods.move(title, b->id, 0));
    QVERIFY(mods.setEnabled(title, a->id, false));
    write(QDir(saves).filePath(QStringLiteral("slot1.sav")), "after");

    SessionCheckpoint::Result result;
    QVERIFY2(SessionCheckpoint::restore(settings, mods, data, title, loaded, &result, &error), qPrintable(error));
    QCOMPARE(settings.gameOverrides(title).value(QStringLiteral("keptMips")).toString(), QStringLiteral("1024"));
    QVERIFY(!settings.gameOverrides(title).contains(QStringLiteral("device_type")));
    QCOMPARE(result.settings, 2);
    const auto order = mods.order(title);
    QCOMPARE(order.size(), 2);
    QCOMPARE(order.at(0).id, a->id);
    QVERIFY(order.at(0).enabled);
    QCOMPARE(order.at(1).id, b->id);
    QVERIFY(result.saves);
    QCOMPARE(read(QDir(saves).filePath(QStringLiteral("slot1.sav"))), QByteArray("before"));
    // what was there before the restore is kept as a snapshot of its own
    bool keptAfter = false;
    for (const auto& s : SaveSnapshots::list(data, title))
        keptAfter = keptAfter || read(QDir(s.path).filePath(QStringLiteral("saves/slot1.sav"))) == "after";
    QVERIFY(keptAfter);
}

void TestBlock3::checkpointMissingSnapshot()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath(QStringLiteral("settings.ini")));
    const QString data = dir.filePath(QStringLiteral("launcher-data"));
    const ModLibrary mods(QDir(data).filePath(QStringLiteral("mods")));
    SessionCheckpoint::Checkpoint c = SessionCheckpoint::take(settings, mods, kTitle, QStringLiteral("larp"), dir.filePath(QStringLiteral("gone")));
    settings.setGameOverride(kTitle, QStringLiteral("keptMips"), QStringLiteral("512"));
    QString error;
    SessionCheckpoint::Result result;
    QVERIFY(!SessionCheckpoint::restore(settings, mods, data, kTitle, c, &result, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!result.saves);
    QVERIFY(!settings.gameOverrides(kTitle).contains(QStringLiteral("keptMips"))); // the settings still went back
}

void TestBlock3::knownIssuesModel()
{
    QCOMPARE(KnownIssues::model(QStringLiteral("NVIDIA GeForce RTX 3060 Ti")), QStringLiteral("RTX 3060 Ti"));
    QCOMPARE(KnownIssues::model(QStringLiteral("NVIDIA GeForce RTX 4070 SUPER")), QStringLiteral("RTX 4070 SUPER"));
    QCOMPARE(KnownIssues::model(QStringLiteral("AMD Radeon RX 9070 XT")), QStringLiteral("RX 9070 XT"));
    QCOMPARE(KnownIssues::model(QStringLiteral("NVIDIA GeForce GTX 1660")), QStringLiteral("GTX 1660"));
    QCOMPARE(KnownIssues::model(QStringLiteral("Intel(R) Arc(TM) A770 Graphics")).isEmpty(), true); // "Arc(TM)" is not "Arc A770"
    QVERIFY(KnownIssues::model(QStringLiteral("AMD Radeon(TM) Graphics")).isEmpty());
}

void TestBlock3::knownIssuesSearch()
{
    qputenv("XSEMU_GITHUB_API", "http://127.0.0.1:1");
    const QUrl url = KnownIssues::searchUrl(QStringLiteral("larpcity/larp"), QStringLiteral("NVIDIA GeForce RTX 3060"), 0x10DE);
    QVERIFY(url.isValid());
    QCOMPARE(url.host(), QStringLiteral("127.0.0.1"));
    QVERIFY(url.path().endsWith(QLatin1String("/search/issues")));
    const QString q = QUrlQuery(url).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded);
    QVERIFY2(q.contains(QLatin1String("repo:larpcity/larp")), qPrintable(q));
    QVERIFY2(q.contains(QLatin1String("\"RTX 3060\"")), qPrintable(q));
    QVERIFY(!q.contains(QLatin1String("NVIDIA GeForce"))); // only the model leaves the PC

    const QUrl amd = KnownIssues::searchUrl(QStringLiteral("larpcity/larp"), QStringLiteral("AMD Radeon(TM) Graphics"), 0x1002);
    QVERIFY(QUrlQuery(amd).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded).contains(QLatin1String("label:amd")));
    QVERIFY(!KnownIssues::searchUrl(QStringLiteral("larpcity/larp"), QStringLiteral("Microsoft Basic Render Driver"), 0x1414).isValid());
    qunsetenv("XSEMU_GITHUB_API");
}

void TestBlock3::knownIssuesParse()
{
    const QByteArray json = R"({"total_count":3,"items":[
  {"number":12,"title":"Stutter on RTX 3060","html_url":"https://github.com/larpcity/larp/issues/12","updated_at":"2026-12-01T10:00:00Z","labels":[{"name":"nvidia"}]},
  {"number":13,"title":"A pull request","html_url":"https://github.com/larpcity/larp/pull/13","pull_request":{}},
  {"number":14,"title":"Elsewhere","html_url":"http://example.com/x"}
]})";
    QString error;
    const auto issues = KnownIssues::parse(json, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(issues.size(), 1); // no pull requests, no links off github.com
    QCOMPARE(issues.first().number, 12);
    QCOMPARE(issues.first().labels, QStringList{QStringLiteral("nvidia")});
    QCOMPARE(issues.first().updated, QStringLiteral("2026-12-01"));
    KnownIssues::parse("not json", &error);
    QVERIFY(!error.isEmpty());
}

void TestBlock3::presetSignAndCheck()
{
    const QString code = QStringLiteral("XSEMU1:eyJhIjoxfQ");
    QCOMPARE(PresetSigning::check(code, {}).state, PresetSigning::State::Unsigned);
#ifdef Q_OS_WIN
    QTemporaryDir dir;
    const QString keyFile = dir.filePath(QStringLiteral("signing/key.bin"));
    QString error;
    const PresetSigning::Key key = PresetSigning::loadOrCreate(keyFile, &error);
    QVERIFY2(key.valid(), qPrintable(error));
    QVERIFY(QFile::exists(keyFile));
    QCOMPARE(PresetSigning::loadOrCreate(keyFile).publicKey, key.publicKey); // kept

    const QString signedCode = PresetSigning::sign(code, key, &error);
    QVERIFY2(signedCode.contains(QLatin1String(PresetSigning::kPrefix)), qPrintable(error));
    const QString fp = PresetSigning::fingerprint(key.publicKey);
    QCOMPARE(fp.size(), 19); // "xxxx xxxx xxxx xxxx"

    PresetSigning::Check c = PresetSigning::check(signedCode, {});
    QCOMPARE(c.state, PresetSigning::State::Unknown);
    QCOMPARE(c.fingerprint, fp);
    c = PresetSigning::check(QStringLiteral("  ") + signedCode + QStringLiteral("\n"), {fp + QStringLiteral("=Friend")});
    QCOMPARE(c.state, PresetSigning::State::Trusted);
    QCOMPARE(c.name, QStringLiteral("Friend"));

    QString tampered = signedCode;
    tampered.replace(QStringLiteral("eyJhIjoxfQ"), QStringLiteral("eyJhIjoyfQ"));
    QCOMPARE(PresetSigning::check(tampered, {fp + QStringLiteral("=Friend")}).state, PresetSigning::State::Broken);

    // the signed code still imports: its signature line is not part of the code
    SettingsProfile::Profile profile;
    profile.name = QStringLiteral("Fixture");
    const QString real = SettingsProfile::toCode(profile);
    const QString realSigned = PresetSigning::sign(real, key, &error);
    QVERIFY2(SettingsProfile::parse(realSigned.toUtf8()).ok(), qPrintable(SettingsProfile::parse(realSigned.toUtf8()).error));
    QCOMPARE(SettingsProfile::parse(realSigned.toUtf8()).profile.name, QStringLiteral("Fixture"));
    QCOMPARE(PresetSigning::check(realSigned, {}).state, PresetSigning::State::Unknown);

    // signing again replaces the signature
    const QString twice = PresetSigning::sign(signedCode, key, &error);
    QCOMPARE(twice.count(QLatin1String(PresetSigning::kPrefix)), 1);
    QCOMPARE(PresetSigning::check(twice, {}).state, PresetSigning::State::Unknown);
#endif
}

QTEST_GUILESS_MAIN(TestBlock3)
#include "tst_block3.moc"
