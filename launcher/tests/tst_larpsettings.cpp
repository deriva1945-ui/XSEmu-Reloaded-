// XSEmu Reloaded: one source for larp's settings. The map of which LARP_* variable is which key of
// larp's per-title settings.ini or menu_style.ini, by larp version (runners/larp-settings-map.json,
// made by scripts/gen_larp_settings_map.py from larp's source).

#include "LarpIni.h"
#include "LarpSettingsMap.h"
#include "LarpSettingsSync.h"
#include "Runner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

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
}

class TestLarpSettings : public QObject {
    Q_OBJECT
private slots:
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

    void mapUnknownVersion() { QVERIFY(!LarpSettingsMap::forVersion(QStringLiteral("v9.9.9")).has_value()); }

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
        const auto w = LarpSettingsSync::writeBeforeLaunch(larp(), QStringLiteral("v9.9.9"), data, frameRate(QStringLiteral("60")), {{QStringLiteral("mfgUnlocker"), true}});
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
        QVERIFY(LarpSettingsSync::readBack(larp(), QStringLiteral("v9.9.9"), data).settings.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestLarpSettings)
#include "tst_larpsettings.moc"
