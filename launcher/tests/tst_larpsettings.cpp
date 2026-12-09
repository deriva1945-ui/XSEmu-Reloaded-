// XSEmu Reloaded: one source for larp's settings. The map of which LARP_* variable is which key of
// larp's per-title settings.ini or menu_style.ini, by larp version (runners/larp-settings-map.json,
// made by scripts/gen_larp_settings_map.py from larp's source).

#include "LarpSettingsMap.h"

#include <QTest>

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
};

QTEST_GUILESS_MAIN(TestLarpSettings)
#include "tst_larpsettings.moc"
