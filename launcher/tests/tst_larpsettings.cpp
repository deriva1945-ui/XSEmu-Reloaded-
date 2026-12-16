// XSEmu Reloaded: one source for larp's settings. The map of which LARP_* variable is which key of
// larp's per-title settings.ini or menu_style.ini, by larp version (runners/larp-settings-map.json,
// made by scripts/gen_larp_settings_map.py from larp's source).

#include "AppSettings.h"
#include "DevFixtures.h"
#include "EmulatorController.h"
#include "GameOverrides.h"
#include "Language.h"
#include "LarpIni.h"
#include "LarpSettingsMap.h"
#include "LarpSettingsSync.h"
#include "Library.h"
#include "ProcessGate.h"
#include "Runner.h"
#include "RunnerManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QElapsedTimer>

#include <memory>

namespace {
const QString kFixtures = QStringLiteral(XSEMU_FIXTURES_DIR "/larp");

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// a copy of a fixture in dir, to change
QString copied(const QTemporaryDir& dir, const QString& name, const QString& as = {})
{
    const QString to = dir.filePath(as.isEmpty() ? name : as);
    QFile::remove(to);
    QFile::copy(QDir(kFixtures).filePath(name), to);
    QFile::setPermissions(to, QFile::permissions(to) | QFile::WriteOwner | QFile::WriteUser);
    return to;
}

const RunnerSpec& larp() { return *Runners::find(QStringLiteral("larp")); }

// a title's data folder with copies of both fixtures
QString titleData(const QTemporaryDir& dir)
{
    copied(dir, QStringLiteral("settings.ini"));
    copied(dir, QStringLiteral("menu_style.ini"));
    return dir.path();
}

QVariantMap frameRate(const QString& value) { return {{QStringLiteral("frameRate"), value}}; }
// "F10 in the launcher's language" off: the file's language stays the player's
const QHash<QString, bool> kOwnLanguage{{QStringLiteral("launcherLanguage"), false}};

QString frameRateIn(const QString& data)
{
    const auto ini = LarpIni::load(QDir(data).filePath(QStringLiteral("settings.ini")), nullptr);
    return ini ? ini->value(QStringLiteral("picture"), QStringLiteral("frame_rate")) : QString();
}

void setFrameRateIn(const QString& data, const QString& value) // what the F10 menu does
{
    const QString path = QDir(data).filePath(QStringLiteral("settings.ini"));
    auto ini = LarpIni::load(path, nullptr);
    QVERIFY(ini);
    ini->set(QStringLiteral("picture"), QStringLiteral("frame_rate"), value);
    QVERIFY(ini->save(path, nullptr));
}

// the row Game details shows for a runner setting: the value it has chosen
QString shownSetting(const AppSettings& settings, const QString& titleId, const QString& key)
{
    for (const GameOverrides::Row& row : GameOverrides::rows(settings, titleId, &larp())) {
        if (row.kind == GameOverrides::Kind::RunnerSetting && row.key == key)
            return row.values.value(row.current).toString();
    }
    return QStringLiteral("(no row)");
}
}

class TestLarpSettings : public QObject {
    Q_OBJECT
    QTemporaryDir m_root;
#ifdef XSEMU_FAKE_EMULATOR_PATH
    // larp v1.2.4 played by a copy of fake-xsemu, with the fixtures as the game's data folder
    Game installFakeLarp(QString* data)
    {
        const RunnerSpec& spec = larp();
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
        Game found;
        for (const Game& g : Library::scan({games}, 3, false)) {
            if (g.title() == QLatin1String("Signal Garden"))
                found = g;
        }
        *data = QDir(spec.homeDir()).filePath(QStringLiteral("data/") + found.xboxTitleId);
        QDir().mkpath(*data);
        for (const QString& name : {QStringLiteral("settings.ini"), QStringLiteral("menu_style.ini")}) {
            QFile::remove(QDir(*data).filePath(name));
            QFile::copy(QDir(kFixtures).filePath(name), QDir(*data).filePath(name));
            QFile::setPermissions(QDir(*data).filePath(name), QFile::permissions(QDir(*data).filePath(name)) | QFile::WriteOwner | QFile::WriteUser);
        }
        return found;
    }
    // a run of game with larp until stopped: what the process got in its environment (LARP_*)
    struct Run {
        AppSettings& settings;
        ProcessGate gate;
        RunnerManager runners;
        EmulatorController emu;
        explicit Run(AppSettings& s)
            : settings(s)
            , emu(s, gate)
        {
            emu.setRunners(&runners);
        }
    };
    QJsonObject startAndRecord(Run& run, const Game& game)
    {
        const QString record = m_root.filePath(QStringLiteral("record.jsonl"));
        QFile::remove(record);
        qputenv("FAKE_XSEMU_RECORD", record.toUtf8());
        QString error;
        if (!run.emu.start(game, 0, &error)) {
            qWarning() << error;
            return {};
        }
        QElapsedTimer t;
        t.start();
        while (!QFileInfo::exists(record) && t.elapsed() < 10000)
            QTest::qWait(50);
        QFile f(record);
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return QJsonDocument::fromJson(f.readAll().split('\n').first()).object().value(QStringLiteral("env")).toObject();
    }
    static bool stop(Run& run)
    {
        run.emu.stop();
        QElapsedTimer t;
        t.start();
        while (run.emu.state() != EmulatorController::State::Idle && t.elapsed() < 15000)
            QTest::qWait(50);
        return run.emu.state() == EmulatorController::State::Idle;
    }
    std::unique_ptr<AppSettings> freshSettings(const Game& game)
    {
        auto settings = std::make_unique<AppSettings>(m_root.filePath(QStringLiteral("settings-%1.ini").arg(++m_settingsCount)));
        settings->setLaunchNeedMb(0);
        settings->setGameOverride(game.titleId(), QStringLiteral("runner"), QStringLiteral("larp"));
        settings->setGameOverride(game.titleId(), AppSettings::gameOptionKey(QStringLiteral("larp"), QStringLiteral("launcherLanguage")), false);
        return settings;
    }
    int m_settingsCount = 0;
#endif
private slots:
    void initTestCase()
    {
        // the runners' and the launcher's folders are the test's own (read before the runner list is first used)
        qputenv("XSEMU_RUNNERS_DIR", m_root.filePath(QStringLiteral("runners")).toUtf8());
        qputenv("XSEMU_LAUNCHER_DATA", m_root.filePath(QStringLiteral("launcher")).toUtf8());
        qputenv("XCL_DATA_ROOT", m_root.filePath(QStringLiteral("xcl")).toUtf8());
        qputenv("FAKE_XSEMU_SCENARIO", "ok");
        qputenv("FAKE_XSEMU_TICK_MS", "5");
    }
    void mapKnowsVersion124()
    {
        const auto keys = LarpSettingsMap::forVersion(QStringLiteral("v1.2.4"));
        QVERIFY(keys.has_value());
        const auto mfg = LarpSettingsMap::find(*keys, QStringLiteral("LARP_MFG_UNLOCKER"));
        QVERIFY(mfg.has_value());
        QCOMPARE(mfg->file, QStringLiteral("menu_style.ini"));
        QCOMPARE(mfg->key, QStringLiteral("mfg_unlocker"));
        QVERIFY(mfg->section.isEmpty());
        // larp's own values, the first its default (off)
        QCOMPARE(mfg->values, (QStringList{QStringLiteral("0"), QStringLiteral("1")}));
        const auto fps = LarpSettingsMap::find(*keys, QStringLiteral("LARP_FRAME_RATE"));
        QVERIFY(fps.has_value());
        QCOMPARE(fps->file, QStringLiteral("settings.ini"));
        QCOMPARE(fps->section, QStringLiteral("picture"));
        QCOMPARE(fps->key, QStringLiteral("frame_rate"));
        QVERIFY(fps->values.contains(QStringLiteral("60")));
        const auto display = LarpSettingsMap::find(*keys, QStringLiteral("LARP_DISPLAY_MODE"));
        QVERIFY(display.has_value());
        QCOMPARE(display->key, QStringLiteral("display_mode"));
        const auto resolution = LarpSettingsMap::find(*keys, QStringLiteral("LARP_RESOLUTION"));
        QVERIFY(resolution.has_value());
        QCOMPARE(resolution->key, QStringLiteral("resolution"));
        QVERIFY(!LarpSettingsMap::find(*keys, QStringLiteral("LARP_CACHE_DIR")).has_value());
    }

    // XSEmu Reloaded: larp's own server's releases, v1.3.1 (the pin) among them
    void mapKnowsVersion131()
    {
        QString mapped;
        const auto keys = LarpSettingsMap::forVersion(QStringLiteral("v1.3.1"), &mapped);
        QVERIFY(keys.has_value());
        QCOMPARE(mapped, QStringLiteral("v1.3.1"));
        const auto fps = LarpSettingsMap::find(*keys, QStringLiteral("LARP_FRAME_RATE"));
        QVERIFY(fps.has_value());
        QCOMPARE(fps->key, QStringLiteral("frame_rate"));
        QVERIFY(LarpSettingsMap::find(*keys, QStringLiteral("LARP_MFG_UNLOCKER")).has_value());
        const auto hdr = LarpSettingsMap::find(*keys, QStringLiteral("LARP_HDR")); // new in v1.3.1
        QVERIFY(hdr.has_value());
        QCOMPARE(hdr->section, QStringLiteral("picture"));
        QVERIFY(!LarpSettingsMap::find(*LarpSettingsMap::forVersion(QStringLiteral("v1.3.0")), QStringLiteral("LARP_HDR")).has_value());
    }

    // a version the map does not list takes the nearest one before it; none before it, or no version to
    // compare (a build's commit), keeps the environment
    void mapTakesTheNearestEarlierVersion()
    {
        QString mapped;
        QVERIFY(LarpSettingsMap::forVersion(QStringLiteral("v1.3.2"), &mapped).has_value());
        QCOMPARE(mapped, QStringLiteral("v1.3.1"));
        QVERIFY(LarpSettingsMap::forVersion(QStringLiteral("v1.3.1-rc.4"), &mapped).has_value());
        QCOMPARE(mapped, QStringLiteral("v1.3.0"));
        QVERIFY(LarpSettingsMap::forVersion(QStringLiteral("v9.9.9"), &mapped).has_value());
        QCOMPARE(mapped, QStringLiteral("v1.4-rc.1"));
        QVERIFY(!LarpSettingsMap::forVersion(QStringLiteral("v1.1.12"), &mapped).has_value());
        QVERIFY(mapped.isEmpty());
        QVERIFY(!LarpSettingsMap::forVersion(QStringLiteral("a1b2c3d"), &mapped).has_value());
    }

    void mapAcceptsNoPrefix()
    {
        QVERIFY(LarpSettingsMap::forVersion(QStringLiteral("1.2.4")).has_value());
        QVERIFY(LarpSettingsMap::forVersion(QStringLiteral("v1.3.0-rc.1")).has_value());
        QVERIFY(!LarpSettingsMap::forVersion(QString()).has_value());
    }
    // --- LarpIni: larp's own file format, kept line for line ---------------------------------------

    void iniRoundTripKeepsText()
    {
        QTemporaryDir dir;
        const QString path = copied(dir, QStringLiteral("settings.ini"));
        QString error;
        const auto ini = LarpIni::load(path, &error);
        QVERIFY2(ini.has_value(), qPrintable(error));
        QVERIFY2(ini->save(path, &error), qPrintable(error));
        QCOMPARE(readAll(path), readAll(QDir(kFixtures).filePath(QStringLiteral("settings.ini"))));
    }

    void iniSetReplacesOneLine()
    {
        QTemporaryDir dir;
        const QString path = copied(dir, QStringLiteral("settings.ini"));
        QString error;
        auto ini = LarpIni::load(path, &error);
        QVERIFY(ini.has_value());
        QCOMPARE(ini->value(QStringLiteral("picture"), QStringLiteral("frame_rate")), QStringLiteral("default"));
        ini->set(QStringLiteral("picture"), QStringLiteral("frame_rate"), QStringLiteral("60"));
        QVERIFY2(ini->save(path, &error), qPrintable(error));
        const QList<QByteArray> before = readAll(QDir(kFixtures).filePath(QStringLiteral("settings.ini"))).split('\n');
        const QList<QByteArray> after = readAll(path).split('\n');
        QCOMPARE(after.size(), before.size());
        int changed = 0;
        for (int i = 0; i < before.size(); ++i) {
            if (before[i] != after[i]) {
                ++changed;
                QCOMPARE(before[i], QByteArray("frame_rate = default"));
                QCOMPARE(after[i], QByteArray("frame_rate = 60"));
            }
        }
        QCOMPARE(changed, 1);
        QCOMPARE(LarpIni::load(path, &error)->value(QStringLiteral("picture"), QStringLiteral("frame_rate")), QStringLiteral("60"));
    }

    void iniKeepsAnInlineComment()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("s.ini"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[picture]\nupscaler = fsr ; best on my card\nreflex = on # boost stutters\n");
        f.close();
        QString error;
        auto ini = LarpIni::load(path, &error);
        QCOMPARE(ini->value(QStringLiteral("picture"), QStringLiteral("upscaler")), QStringLiteral("fsr"));
        ini->set(QStringLiteral("picture"), QStringLiteral("upscaler"), QStringLiteral("dlss"));
        ini->set(QStringLiteral("picture"), QStringLiteral("reflex"), QStringLiteral("off"));
        QVERIFY(ini->save(path, &error));
        QCOMPARE(readAll(path), QByteArray("[picture]\nupscaler = dlss ; best on my card\nreflex = off # boost stutters\n"));
    }

    void iniReadsUtf16()
    {
        QTemporaryDir dir;
        const QString path = copied(dir, QStringLiteral("settings-utf16.ini"));
        QString error;
        auto ini = LarpIni::load(path, &error);
        QVERIFY2(ini.has_value(), qPrintable(error));
        QCOMPARE(ini->value(QStringLiteral("picture"), QStringLiteral("language")), QStringLiteral("es"));
        QVERIFY2(ini->save(path, &error), qPrintable(error));
        const QByteArray saved = readAll(path);
        QVERIFY(!saved.startsWith("\xff\xfe"));
        QCOMPARE(saved, readAll(QDir(kFixtures).filePath(QStringLiteral("settings.ini")))); // the same text, now UTF-8
        QCOMPARE(LarpIni::load(path, &error)->value(QStringLiteral("picture"), QStringLiteral("language")), QStringLiteral("es"));
    }

    void iniMenuStyleNoSection()
    {
        QTemporaryDir dir;
        const QString path = copied(dir, QStringLiteral("menu_style.ini"));
        QString error;
        const auto ini = LarpIni::load(path, &error);
        QVERIFY(ini.has_value());
        QCOMPARE(ini->value(QString(), QStringLiteral("display_mode")), QStringLiteral("borderless"));
        QCOMPARE(ini->value(QString(), QStringLiteral("mfg_unlocker")), QString());
    }

    void iniSetAddsMissingKey()
    {
        QTemporaryDir dir;
        const QString path = copied(dir, QStringLiteral("menu_style.ini"));
        QString error;
        auto ini = LarpIni::load(path, &error);
        ini->set(QString(), QStringLiteral("mfg_unlocker"), QStringLiteral("off"));
        QVERIFY(ini->save(path, &error));
        QCOMPARE(readAll(path), QByteArray("display_mode = borderless\nmfg_unlocker = off\n"));
        // a key a section lacks goes after the section's last entry, before the next section
        const QString settings = copied(dir, QStringLiteral("settings.ini"));
        auto s = LarpIni::load(settings, &error);
        s->set(QStringLiteral("picture"), QStringLiteral("resolution"), QStringLiteral("1920x1080"));
        QVERIFY(s->save(settings, &error));
        const QByteArray text = readAll(settings);
        QVERIFY(text.contains("first_person = off\nresolution = 1920x1080\n"));
        QVERIFY(text.indexOf("resolution = 1920x1080") < text.indexOf("[untested]"));
    }

    void iniSaveMakesBackup()
    {
        QTemporaryDir dir;
        const QString path = copied(dir, QStringLiteral("menu_style.ini"));
        QString error;
        auto ini = LarpIni::load(path, &error);
        ini->set(QString(), QStringLiteral("display_mode"), QStringLiteral("windowed"));
        QVERIFY(ini->save(path, &error));
        QCOMPARE(readAll(path + QStringLiteral(".bak")), readAll(QDir(kFixtures).filePath(QStringLiteral("menu_style.ini"))));
        QCOMPARE(readAll(path), QByteArray("display_mode = windowed\n"));
    }

    void iniMissingFile()
    {
        QTemporaryDir dir;
        QString error;
        QVERIFY(!LarpIni::load(dir.filePath(QStringLiteral("none.ini")), &error).has_value());
        QVERIFY(!error.isEmpty());
    }
    // --- LarpSettingsSync: the settings larp's files have go there, not to the environment ----------

    void syncAppliesToLarpOnly()
    {
        QVERIFY(LarpSettingsSync::appliesTo(QStringLiteral("larp")));
        QVERIFY(LarpSettingsSync::appliesTo(QStringLiteral("larp-amd")));
        QVERIFY(LarpSettingsSync::appliesTo(QStringLiteral("larp-arc")));
        QVERIFY(!LarpSettingsSync::appliesTo(QStringLiteral("sandbar")));
    }

    void syncWritesFrameRate()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, frameRate(QStringLiteral("60")), kOwnLanguage);
        QVERIFY(w.viaFile.contains(QStringLiteral("LARP_FRAME_RATE")));
        QVERIFY(!w.viaFile.contains(QStringLiteral("LARP_LANGUAGE")));
        QString error;
        const auto ini = LarpIni::load(QDir(data).filePath(QStringLiteral("settings.ini")), &error);
        QCOMPARE(ini->value(QStringLiteral("picture"), QStringLiteral("frame_rate")), QStringLiteral("60"));
        QVERIFY(readAll(QDir(data).filePath(QStringLiteral("settings.ini"))).contains("\nframe_rate = 60\n"));
        QCOMPARE(ini->value(QStringLiteral("picture"), QStringLiteral("language")), QStringLiteral("es")); // the rest as it was
        // on (its default), the F10 menu's language is the launcher's, written to the file
        const auto on = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, frameRate(QStringLiteral("60")), {});
        QVERIFY(on.viaFile.contains(QStringLiteral("LARP_LANGUAGE")));
        QCOMPARE(LarpIni::load(QDir(data).filePath(QStringLiteral("settings.ini")), &error)->value(QStringLiteral("picture"), QStringLiteral("language")),
                 RunnerSpec::larpLanguage());
    }

    // XSEmu Reloaded: larp v1.3.1 (the pin) keeps its F10 choices in its files too: the environment does
    // not overwrite them; a newer release than the map knows is written as the nearest one before it
    void syncWritesV131AndNewer()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.3.1"), data, frameRate(QStringLiteral("60")), kOwnLanguage);
        QVERIFY(w.viaFile.contains(QStringLiteral("LARP_FRAME_RATE")));
        QVERIFY(!w.notes.join(QLatin1Char('\n')).contains(QStringLiteral("list of its settings files")));
        QString error;
        QCOMPARE(LarpIni::load(QDir(data).filePath(QStringLiteral("settings.ini")), &error)->value(QStringLiteral("picture"), QStringLiteral("frame_rate")),
                 QStringLiteral("60"));
        const auto tokens = larp().tokens(QStringLiteral("C:/games/x"), {}, QStringLiteral("1234ABCD"), QStringLiteral("lockhart"), 0);
        QVERIFY(!larp().processEnvironment(tokens, {}, false, frameRate(QStringLiteral("60")), w.viaFile).contains(QStringLiteral("LARP_FRAME_RATE")));

        const auto newer = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.3.2"), data, frameRate(QStringLiteral("30")), kOwnLanguage);
        QVERIFY(newer.viaFile.contains(QStringLiteral("LARP_FRAME_RATE")));
        QVERIFY(newer.notes.join(QLatin1Char('\n')).contains(QStringLiteral("v1.3.1")));
        QCOMPARE(LarpIni::load(QDir(data).filePath(QStringLiteral("settings.ini")), &error)->value(QStringLiteral("picture"), QStringLiteral("frame_rate")),
                 QStringLiteral("30"));
    }

    void syncWritesMfgOff()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        const QHash<QString, bool> choices{{QStringLiteral("mfgUnlocker"), false}};
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, {}, choices);
        QVERIFY(w.viaFile.contains(QStringLiteral("LARP_MFG_UNLOCKER")));
        // larp's own values for it: 0 off, 1 on (extra.rs's OFF_ON)
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("menu_style.ini"))), QByteArray("display_mode = borderless\nmfg_unlocker = 0\n"));
        const auto on = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, {}, {{QStringLiteral("mfgUnlocker"), true}});
        QVERIFY(on.viaFile.contains(QStringLiteral("LARP_MFG_UNLOCKER")));
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("menu_style.ini"))), QByteArray("display_mode = borderless\nmfg_unlocker = 1\n"));
    }

    void syncDefaultTouchesNothing()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        const QByteArray before = readAll(QDir(data).filePath(QStringLiteral("settings.ini")));
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, frameRate(QString()),
                                                           {{QStringLiteral("launcherLanguage"), false}, {QStringLiteral("mfgUnlocker"), false}});
        QVERIFY(!w.viaFile.contains(QStringLiteral("LARP_FRAME_RATE")));
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("settings.ini"))), before);
    }

    void envSkipsViaFile()
    {
        const auto tokens = larp().tokens(QStringLiteral("C:/games/x"), {}, QStringLiteral("1234ABCD"), QStringLiteral("lockhart"), 0);
        qputenv("LARP_FRAME_RATE", "30"); // one inherited from Windows would win over the file
        const QProcessEnvironment via = larp().processEnvironment(tokens, {}, false, frameRate(QStringLiteral("60")), {QStringLiteral("LARP_FRAME_RATE")});
        QVERIFY(!via.contains(QStringLiteral("LARP_FRAME_RATE")));
        const QProcessEnvironment env = larp().processEnvironment(tokens, {}, false, frameRate(QStringLiteral("60")));
        QCOMPARE(env.value(QStringLiteral("LARP_FRAME_RATE")), QStringLiteral("60"));
        qunsetenv("LARP_FRAME_RATE");
        QVERIFY(!larp().settingEnvironment(frameRate(QStringLiteral("60")), {QStringLiteral("LARP_FRAME_RATE")}).contains(qMakePair(QStringLiteral("LARP_FRAME_RATE"), QStringLiteral("60"))));
    }

    void syncUnknownVersionFallsBack()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        const QByteArray settings = readAll(QDir(data).filePath(QStringLiteral("settings.ini")));
        const QByteArray menu = readAll(QDir(data).filePath(QStringLiteral("menu_style.ini")));
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.1.12"), data, frameRate(QStringLiteral("60")), {{QStringLiteral("mfgUnlocker"), true}});
        QVERIFY(w.viaFile.isEmpty());
        QVERIFY(!w.notes.isEmpty());
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("settings.ini"))), settings);
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("menu_style.ini"))), menu);
        const auto tokens = larp().tokens(QStringLiteral("C:/games/x"), {}, QStringLiteral("1234ABCD"), QStringLiteral("lockhart"), 0);
        QCOMPARE(larp().processEnvironment(tokens, {}, false, frameRate(QStringLiteral("60")), w.viaFile).value(QStringLiteral("LARP_FRAME_RATE")), QStringLiteral("60"));
    }

    void syncMissingFileFallsBack()
    {
        QTemporaryDir dir;
        copied(dir, QStringLiteral("menu_style.ini"));
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), dir.path(), frameRate(QStringLiteral("60")), {});
        QVERIFY(!w.viaFile.contains(QStringLiteral("LARP_FRAME_RATE")));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("settings.ini"))));
        QVERIFY(!w.notes.isEmpty());
    }

    void syncReadOnlyFallsBack()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        const QString path = QDir(data).filePath(QStringLiteral("settings.ini"));
        const QByteArray before = readAll(path);
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::ReadUser));
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, frameRate(QStringLiteral("60")), {});
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser);
        QVERIFY(!w.viaFile.contains(QStringLiteral("LARP_FRAME_RATE")));
        QVERIFY(!w.notes.isEmpty());
        QCOMPARE(readAll(path), before);
    }

    void syncValueLarpLacksStaysOnTheEnvironment()
    {
        // a value the catalog offers but this larp's file does not take goes as before, with a note
        RunnerSpec spec = larp();
        for (RunnerSpec::Setting& s : spec.settings) {
            if (s.key == QLatin1String("frameRate")) {
                s.values << QStringLiteral("45");
                s.labels << QStringLiteral("45");
            }
        }
        QTemporaryDir dir;
        const QString data = titleData(dir);
        const auto w = LarpSettingsSync::writeBeforeLaunch(spec, QStringLiteral("v1.2.4"), data, frameRate(QStringLiteral("45")), {});
        QVERIFY(!w.viaFile.contains(QStringLiteral("LARP_FRAME_RATE")));
        QVERIFY(!w.notes.isEmpty());
    }

    void readBackSeesF10()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        QString error;
        auto settings = LarpIni::load(QDir(data).filePath(QStringLiteral("settings.ini")), &error);
        settings->set(QStringLiteral("picture"), QStringLiteral("frame_rate"), QStringLiteral("40"));
        QVERIFY(settings->save(QDir(data).filePath(QStringLiteral("settings.ini")), &error));
        auto menu = LarpIni::load(QDir(data).filePath(QStringLiteral("menu_style.ini")), &error);
        menu->set(QString(), QStringLiteral("mfg_unlocker"), QStringLiteral("1"));
        QVERIFY(menu->save(QDir(data).filePath(QStringLiteral("menu_style.ini")), &error));
        const auto rb = LarpSettingsSync::readBack(larp(), QStringLiteral("v1.2.4"), data);
        QCOMPARE(rb.settings.value(QStringLiteral("frameRate")).toString(), QStringLiteral("40"));
        QVERIFY(rb.options.value(QStringLiteral("mfgUnlocker")));
        QVERIFY(rb.options.contains(QStringLiteral("mfgUnlocker")));
        QVERIFY(!rb.settings.contains(QStringLiteral("keptMips"))); // no key in larp's files
        QVERIFY(LarpSettingsSync::readBack(larp(), QStringLiteral("v1.1.12"), data).settings.isEmpty());
    }

    // --- Task 4: at Play, at the session's end and on Game details -----------------------------------

    void detailsPageReadsFile()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        setFrameRateIn(data, QStringLiteral("40"));
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        QCOMPARE(shownSetting(settings, id, QStringLiteral("frameRate")), QString());
        // what Game details does when it opens with the game closed
        const QStringList taken = LarpSettingsSync::adopt(settings, larp(), id, LarpSettingsSync::readBack(larp(), QStringLiteral("v1.2.4"), data));
        QVERIFY(taken.contains(QStringLiteral("frameRate")));
        QCOMPARE(shownSetting(settings, id, QStringLiteral("frameRate")), QStringLiteral("40"));
        // and it says which settings the F10 menu changes too
        const QSet<QString> f10 = LarpSettingsSync::covered(larp(), QStringLiteral("v1.2.4"));
        QVERIFY(f10.contains(QStringLiteral("frameRate")));
        QVERIFY(f10.contains(QStringLiteral("mfgUnlocker")));
        QVERIFY(!f10.contains(QStringLiteral("keptMips")));
        QVERIFY(LarpSettingsSync::covered(larp(), QStringLiteral("v1.1.12")).isEmpty());
    }

    void adoptKeepsALauncherChange()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        settings.setGameOverride(id, QStringLiteral("frameRate"), QStringLiteral("60"));
        LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, settings.gameOverrides(id), kOwnLanguage);
        LarpSettingsSync::remember(settings, larp(), id, LarpSettingsSync::readBack(larp(), QStringLiteral("v1.2.4"), data));
        // changed in the launcher with the game closed: the file still says 60 until the next Play
        settings.setGameOverride(id, QStringLiteral("frameRate"), QStringLiteral("30"));
        QVERIFY(LarpSettingsSync::adopt(settings, larp(), id, LarpSettingsSync::readBack(larp(), QStringLiteral("v1.2.4"), data)).isEmpty());
        QCOMPARE(settings.gameOverrides(id).value(QStringLiteral("frameRate")).toString(), QStringLiteral("30"));
        // a value never seen is not taken over a choice of the launcher's own
        AppSettings other(dir.filePath(QStringLiteral("other.ini")));
        other.setGameOverride(id, QStringLiteral("frameRate"), QStringLiteral("30"));
        // (the file's other values the launcher has no choice for, such as reflex, are taken)
        QVERIFY(!LarpSettingsSync::adopt(other, larp(), id, LarpSettingsSync::readBack(larp(), QStringLiteral("v1.2.4"), data))
                     .contains(QStringLiteral("frameRate")));
        QCOMPARE(other.gameOverrides(id).value(QStringLiteral("frameRate")).toString(), QStringLiteral("30"));
    }

    // --- Task 5: the one-time move, with Undo ---------------------------------------------------------

    void migrationKeepsEnvValue()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        QCOMPARE(frameRateIn(data), QStringLiteral("default")); // the base environment's 60 won over it before
        const auto m = LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data);
        QVERIFY(m.done);
        QVERIFY2(m.changes.contains(QStringLiteral("frame_rate: default \u2192 60")), qPrintable(m.changes.join(QLatin1Char('|'))));
        LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, settings.gameOverrides(id), settings.runnerOptions(QStringLiteral("larp"), id));
        QCOMPARE(frameRateIn(data), QStringLiteral("60"));
        QVERIFY(QFileInfo::exists(QDir(data).filePath(QStringLiteral("settings.ini.antes-sincronizar.bak"))));
        QVERIFY(QFileInfo::exists(QDir(data).filePath(QStringLiteral("menu_style.ini.antes-sincronizar.bak"))));
        QVERIFY(!settings.larpFileSync(QStringLiteral("larp"), id).isEmpty());
    }

    void migrationEnvWinsOverFile()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        setFrameRateIn(data, QStringLiteral("40"));
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        settings.setGameOverride(id, QStringLiteral("frameRate"), QStringLiteral("60"));
        QVERIFY(LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data).done);
        LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, settings.gameOverrides(id), settings.runnerOptions(QStringLiteral("larp"), id));
        QCOMPARE(frameRateIn(data), QStringLiteral("60"));
        QCOMPARE(settings.gameOverrides(id).value(QStringLiteral("frameRate")).toString(), QStringLiteral("60"));
    }

    void migrationOnlyOnce()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        QVERIFY(LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data).done);
        const QVariantMap overrides = settings.gameOverrides(id);
        const QByteArray bak = readAll(QDir(data).filePath(QStringLiteral("settings.ini.antes-sincronizar.bak")));
        setFrameRateIn(data, QStringLiteral("30"));
        const auto again = LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data);
        QVERIFY(!again.done);
        QVERIFY(again.changes.isEmpty());
        QCOMPARE(settings.gameOverrides(id), overrides);
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("settings.ini.antes-sincronizar.bak"))), bak);
        // nor without a known version, or with no file yet (tried again at the next Play, unmarked)
        QTemporaryDir empty;
        AppSettings other(dir.filePath(QStringLiteral("other.ini")));
        QVERIFY(!LarpSettingsSync::migrateOnce(other, larp(), QStringLiteral("v1.1.12"), id, data).done);
        QVERIFY(!LarpSettingsSync::migrateOnce(other, larp(), QStringLiteral("v1.2.4"), id, empty.path()).done);
        QVERIFY(other.larpFileSync(QStringLiteral("larp"), id).isEmpty());
    }

    void migrationUndo()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        QVERIFY(LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data).done);
        LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, settings.gameOverrides(id), settings.runnerOptions(QStringLiteral("larp"), id));
        QVERIFY(readAll(QDir(data).filePath(QStringLiteral("settings.ini"))) != readAll(QDir(kFixtures).filePath(QStringLiteral("settings.ini"))));
        QString error;
        QVERIFY2(LarpSettingsSync::undoMigration(settings, QStringLiteral("larp"), id, data, &error), qPrintable(error));
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("settings.ini"))), readAll(QDir(kFixtures).filePath(QStringLiteral("settings.ini"))));
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("menu_style.ini"))), readAll(QDir(kFixtures).filePath(QStringLiteral("menu_style.ini"))));
        QVERIFY(LarpSettingsSync::declined(settings, QStringLiteral("larp"), id)); // Undo lasts: never moved again
        QVERIFY(!settings.gameOverrides(id).contains(QStringLiteral("frameRate"))); // the game's choices as before
        QVERIFY(!LarpSettingsSync::undoMigration(settings, QStringLiteral("larp"), id, data, &error));
        const QByteArray undone = readAll(QDir(data).filePath(QStringLiteral("settings.ini")));
        QVERIFY(!LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data).done);
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("settings.ini"))), undone);
        // Game details can take it up again: the next Play moves them
        LarpSettingsSync::reactivate(settings, QStringLiteral("larp"), id);
        QVERIFY(!LarpSettingsSync::declined(settings, QStringLiteral("larp"), id));
        QVERIFY(LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data).done);
    }

    // the base environment's LARP_PROMPTS=auto and LARP_DS_TRIGGERS=1 won over the F10 menu: they move
    // into menu_style.ini like the frame rate, and leave the catalog's base environment
    void migrationRetiredMenuKeys()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        const auto m = LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data);
        QVERIFY(m.done);
        QVERIFY2(m.changes.contains(QStringLiteral("prompts: (none) \u2192 auto")), qPrintable(m.changes.join(QLatin1Char('|'))));
        QVERIFY2(m.changes.contains(QStringLiteral("ds_triggers: (none) \u2192 1")), qPrintable(m.changes.join(QLatin1Char('|'))));
        LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data, settings.gameOverrides(id), kOwnLanguage);
        const auto menu = LarpIni::load(QDir(data).filePath(QStringLiteral("menu_style.ini")), nullptr);
        QCOMPARE(menu->value({}, QStringLiteral("prompts")), QStringLiteral("auto"));
        QCOMPARE(menu->value({}, QStringLiteral("ds_triggers")), QStringLiteral("1"));
        QCOMPARE(menu->value({}, QStringLiteral("display_mode")), QStringLiteral("borderless"));
        // a choice of the launcher's own is what goes, as it went over the base one before
        QTemporaryDir dir2;
        const QString data2 = titleData(dir2);
        AppSettings chosen(dir2.filePath(QStringLiteral("launcher.ini")));
        chosen.setGameOverride(id, QStringLiteral("prompts"), QStringLiteral("xbox"));
        QVERIFY(LarpSettingsSync::migrateOnce(chosen, larp(), QStringLiteral("v1.2.4"), id, data2).done);
        LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), data2, chosen.gameOverrides(id), kOwnLanguage);
        QCOMPARE(LarpIni::load(QDir(data2).filePath(QStringLiteral("menu_style.ini")), nullptr)->value({}, QStringLiteral("prompts")), QStringLiteral("xbox"));
        // none of the three is in the catalog's base environment any more
        const QProcessEnvironment env = larp().processEnvironment({}, {}, false, {});
        for (const auto& [name, value] : LarpSettingsSync::retiredEnvironment())
            QVERIFY2(!env.contains(name), qPrintable(name));
    }

    // where the files do not hold them (Undo, a larp the map does not know, no file yet), the retired
    // base variables still go through the environment, as before
    void retiredStayOnEnvironmentWhenNotSynced()
    {
        QTemporaryDir dir;
        const QString data = titleData(dir);
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        const auto names = [](const QList<QPair<QString, QString>>& list) {
            QStringList out;
            for (const auto& [name, value] : list)
                out << name + QLatin1Char('=') + value;
            out.sort();
            return out;
        };
        const QStringList all{QStringLiteral("LARP_DS_TRIGGERS=1"), QStringLiteral("LARP_FRAME_RATE=60"), QStringLiteral("LARP_PROMPTS=auto")};
        QCOMPARE(names(LarpSettingsSync::environmentStillNeeded(settings, larp(), QStringLiteral("v1.2.4"), id, data, {})), all); // not moved yet
        QCOMPARE(names(LarpSettingsSync::environmentStillNeeded(settings, larp(), QStringLiteral("v1.1.12"), id, data, {})), all);
        QVERIFY(LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, data).done);
        QVERIFY(LarpSettingsSync::environmentStillNeeded(settings, larp(), QStringLiteral("v1.2.4"), id, data, {}).isEmpty());
        QCOMPARE(names(LarpSettingsSync::environmentStillNeeded(settings, larp(), QStringLiteral("v1.1.12"), id, data, {})), all);
        QString error;
        QVERIFY(LarpSettingsSync::undoMigration(settings, QStringLiteral("larp"), id, data, &error));
        QCOMPARE(names(LarpSettingsSync::environmentStillNeeded(settings, larp(), QStringLiteral("v1.2.4"), id, data, {})), all);
        QVERIFY(LarpSettingsSync::environmentStillNeeded(settings, larp(), QStringLiteral("v1.2.4"), id, QString(), {}).size() == 3);
    }

    // A check run by hand on COPIES of a player's real files (XSEMU_LARP_REAL_COPY: a folder holding a
    // copy of settings.ini and menu_style.ini; never the originals): migrate, write and read back with the
    // choices of that player's launcher keep every comment line and the file's own language.
    void realCopyCycle()
    {
        const QString folder = qEnvironmentVariable("XSEMU_LARP_REAL_COPY");
        if (folder.isEmpty())
            QSKIP("XSEMU_LARP_REAL_COPY is not set");
        Language::install(*QCoreApplication::instance(), QString()); // the launcher's automatic choice: the system's
        const QString path = QDir(folder).filePath(QStringLiteral("settings.ini"));
        const QByteArray before = readAll(path);
        QVERIFY(!before.isEmpty());
        const auto comments = [](const QByteArray& text) {
            QList<QByteArray> out;
            for (const QByteArray& line : text.split('\n')) {
                if (line.trimmed().startsWith(';') || line.trimmed().startsWith('['))
                    out << line;
            }
            return out;
        };
        const QString language = LarpIni::load(path, nullptr)->value(QStringLiteral("picture"), QStringLiteral("language"));
        QTemporaryDir dir;
        AppSettings settings(dir.filePath(QStringLiteral("launcher.ini")));
        const QString id = QStringLiteral("Game.Pkg");
        settings.setGameOverride(id, QStringLiteral("frameRate"), QStringLiteral("60"));
        settings.setGameOverride(id, QStringLiteral("resolution"), QStringLiteral("1920x1080"));
        settings.setRunnerOption(QStringLiteral("larp"), QStringLiteral("mfgUnlocker"), false);
        const auto m = LarpSettingsSync::migrateOnce(settings, larp(), QStringLiteral("v1.2.4"), id, folder);
        QVERIFY(m.done);
        qInfo().noquote() << "changes:" << m.changes.join(QStringLiteral(", ")) << "| launcher language:" << Language::current();
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v1.2.4"), folder, settings.gameOverrides(id),
                                                           settings.runnerOptions(QStringLiteral("larp"), id));
        qInfo().noquote() << "via file:" << QStringList(w.viaFile.begin(), w.viaFile.end()).join(QStringLiteral(", ")) << "| notes:" << w.notes.join(QStringLiteral(" / "));
        const auto rb = LarpSettingsSync::readBack(larp(), QStringLiteral("v1.2.4"), folder);
        QCOMPARE(rb.settings.value(QStringLiteral("frameRate")).toString(), QStringLiteral("60"));
        const QByteArray after = readAll(path);
        QCOMPARE(comments(after), comments(before));
        QCOMPARE(LarpIni::load(path, nullptr)->value(QStringLiteral("picture"), QStringLiteral("language")), language);
        // every line that was there is still there, but for the keys written
        int kept = 0;
        const QList<QByteArray> afterLines = after.split('\n');
        for (const QByteArray& line : before.split('\n'))
            kept += afterLines.contains(line) ? 1 : 0;
        qInfo().noquote() << "lines kept as they were:" << kept << "of" << before.split('\n').size();
        QVERIFY(kept >= before.split('\n').size() - 4);
    }

#ifdef XSEMU_FAKE_EMULATOR_PATH
    void launchWritesThenRuns()
    {
        QString data;
        const Game game = installFakeLarp(&data);
        QVERIFY(game.isValid());
        auto settings = freshSettings(game);
        settings->setGameOverride(game.titleId(), QStringLiteral("frameRate"), QStringLiteral("60"));
        Run run(*settings);
        const QJsonObject env = startAndRecord(run, game);
        QVERIFY2(!env.isEmpty(), "the run started and recorded its environment");
        QVERIFY2(!env.contains(QStringLiteral("LARP_FRAME_RATE")), qPrintable(QJsonDocument(env).toJson()));
        QVERIFY(env.contains(QStringLiteral("LARP_DATA_DIR"))); // the rest as before
        QCOMPARE(frameRateIn(data), QStringLiteral("60"));
        QVERIFY(stop(run));
    }

    void sessionEndAdoptsF10()
    {
        QString data;
        const Game game = installFakeLarp(&data);
        QVERIFY(game.isValid());
        auto settings = freshSettings(game);
        settings->setGameOverride(game.titleId(), QStringLiteral("frameRate"), QStringLiteral("60"));
        {
            Run run(*settings);
            QVERIFY(!startAndRecord(run, game).isEmpty());
            QCOMPARE(frameRateIn(data), QStringLiteral("60"));
            setFrameRateIn(data, QStringLiteral("40")); // the player picks 40 in the F10 menu
            QVERIFY(stop(run));
        }
        QCOMPARE(settings->gameOverrides(game.titleId()).value(QStringLiteral("frameRate")).toString(), QStringLiteral("40"));
        Run again(*settings);
        QVERIFY(!startAndRecord(again, game).isEmpty());
        QCOMPARE(frameRateIn(data), QStringLiteral("40"));
        QVERIFY(stop(again));
    }

    void undoThenPlayKeepsTheEnvironment()
    {
        QString data;
        const Game game = installFakeLarp(&data);
        QVERIFY(game.isValid());
        auto settings = freshSettings(game);
        {
            Run run(*settings);
            QVERIFY(!startAndRecord(run, game).isEmpty());
            QVERIFY(stop(run));
        }
        QVERIFY(!settings->larpFileSync(QStringLiteral("larp"), game.titleId()).isEmpty());
        QString error;
        QVERIFY2(LarpSettingsSync::undoMigration(*settings, QStringLiteral("larp"), game.titleId(), data, &error), qPrintable(error));
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("settings.ini"))), readAll(QDir(kFixtures).filePath(QStringLiteral("settings.ini"))));
        Run again(*settings);
        const QJsonObject env = startAndRecord(again, game);
        QVERIFY(!env.isEmpty());
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("settings.ini"))), readAll(QDir(kFixtures).filePath(QStringLiteral("settings.ini"))));
        QCOMPARE(readAll(QDir(data).filePath(QStringLiteral("menu_style.ini"))), readAll(QDir(kFixtures).filePath(QStringLiteral("menu_style.ini"))));
        QCOMPARE(env.value(QStringLiteral("LARP_FRAME_RATE")).toString(), QStringLiteral("60"));
        QCOMPARE(env.value(QStringLiteral("LARP_PROMPTS")).toString(), QStringLiteral("auto"));
        QCOMPARE(env.value(QStringLiteral("LARP_DS_TRIGGERS")).toString(), QStringLiteral("1"));
        QVERIFY(stop(again));
        QVERIFY(LarpSettingsSync::declined(*settings, QStringLiteral("larp"), game.titleId()));
    }

    void noWriteWhileRunning()
    {
        QString data;
        const Game game = installFakeLarp(&data);
        QVERIFY(game.isValid());
        auto settings = freshSettings(game);
        settings->setGameOverride(game.titleId(), QStringLiteral("frameRate"), QStringLiteral("60"));
        {
            Run run(*settings);
            QVERIFY(!startAndRecord(run, game).isEmpty());
            settings->setGameOverride(game.titleId(), QStringLiteral("frameRate"), QStringLiteral("30"));
            QTest::qWait(300);
            QCOMPARE(frameRateIn(data), QStringLiteral("60"));
            QVERIFY(stop(run));
        }
        QCOMPARE(frameRateIn(data), QStringLiteral("60"));
        QCOMPARE(settings->gameOverrides(game.titleId()).value(QStringLiteral("frameRate")).toString(), QStringLiteral("30"));
        Run again(*settings);
        QVERIFY(!startAndRecord(again, game).isEmpty());
        QCOMPARE(frameRateIn(data), QStringLiteral("30"));
        QVERIFY(stop(again));
    }
#endif
};

QTEST_GUILESS_MAIN(TestLarpSettings)
#include "tst_larpsettings.moc"
