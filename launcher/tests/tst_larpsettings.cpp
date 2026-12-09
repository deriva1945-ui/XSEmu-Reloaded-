// XSEmu Reloaded: one source for larp's settings. The map of which LARP_* variable is which key of
// larp's per-title settings.ini or menu_style.ini, by larp version (runners/larp-settings-map.json,
// made by scripts/gen_larp_settings_map.py from larp's source).

#include "LarpIni.h"
#include "LarpSettingsMap.h"

#include <QDir>
#include <QFile>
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
};

QTEST_GUILESS_MAIN(TestLarpSettings)
#include "tst_larpsettings.moc"
