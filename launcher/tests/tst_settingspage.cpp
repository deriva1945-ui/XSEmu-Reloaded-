// Block 6: Settings reordered. Nothing may be lost in the new order: every key that has a control is
// in the index once, every row the pages build is in the index, and the search, the advanced view and
// the remembered section work on the real page. No game needed.
#include "AppSettings.h"
#include "Paths.h"
#include "SettingsIndex.h"
#include "SettingsProfile.h"
#include "app/Services.h"
#include "pages/SettingsPage.h"
#include "pages/settings/SettingsKit.h"
#include "theme/Theme.h"

#include <QAbstractButton>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

// Every key the Settings page has a control for, with the section it lived in before block 6. A
// renamed key or a moved row fails here.
const QList<QPair<QString, QString>>& storedKeys()
{
    static const QList<QPair<QString, QString>> keys = {
        {"console/defaultDeviceType", "console"}, {"console/seriesXBalance", "console"},
        {"network/offline", "network"}, {"network/storeOfflineError", "network"},
        {"warmup/xsemu", "shaders"}, {"shaders/cacheDir", "shaders"},
        {"emulator/runProfile", "runProfile"}, {"overlay/default", "overlay"},
        {"library/folders", "gameFolders"}, {"runners/folder", "gameFolders"}, {"covers/lookups", "gameFolders"},
        {"covers/steamGridDbKey", "gameFolders"},
        {"xcl/keyboard_mouse", "input"}, {"xcl/mouse_sensitivity", "input"},
        {"ui/theme", "graphics"}, {"ingame/windowBarAutoHide", "graphics"}, {"xcl/display_mode", "graphics"},
        {"xcl/present", "graphics"}, {"xcl/d3d12_adapter", "graphics"}, {"xcl/raytracing", "graphics"},
        {"xcl/log_level", "logs"}, {"logs/crashDumps", "logs"},
        {"update/automatic", "updates"}, {"update/prereleases", "updates"}, {"update/lastChecked", "updates"},
        {"saves/autoSync", "saves"}, {"saves/historyKeep", "saves"}, {"saves/cloudFolder", "saves"},
        {"ui/language", "language"},
        {"play/keepAwake", "session"}, {"play/discordPresence", "session"}, {"play/discordClientId", "session"},
        {"play/discordCoverAsset", "session"}, {"play/discordStatusText", "session"}, {"play/gamepadMenu", "session"}, {"play/gamePause", "session"},
        {"play/gamePauseLimitMinutes", "session"}, {"play/adaptiveMemory", "session"}, {"play/scriptStart", "session"},
        {"play/scriptEnd", "session"},
        {"app/textScale", "accessibility"}, {"app/reduceMotion", "accessibility"}, {"app/highContrast", "accessibility"},
        {"app/tvModeAtStart", "accessibility"},
        {"linux/tool", "linux"}, {"linux/proton", "linux"}, {"linux/umuRun", "linux"}, {"linux/wine", "linux"},
    };
    return keys;
}

SettingsKit::Row* rowTitled(QWidget* page, const QString& title)
{
    for (auto* row : page->findChildren<SettingsKit::Row*>()) {
        if (row->sourceTitle() == title)
            return row;
    }
    return nullptr;
}

}

class TestSettingsPage : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void everySectionIsInOneGroup();
    void everyStoredKeyHasOneSpec();
    void specsKeepTheStoredKeys();
    void advancedIsOffByDefaultAndNotShared();
    void everyRowOfTheOldPagesIsInTheIndex();
    void basicHidesAdvancedAndUnavailableRowsAndAdvancedBringsThemBack();
    void searchFindsAdvancedRowsAndMarksThem();
    void searchMatchesInEnglishAndTheActiveLanguage();
    void noMatchSaysSo();
    void lastSectionIsRememberedById();
    void settingsFitsTheSmallestWindow();

private:
    QTemporaryDir m_dir;
};

void TestSettingsPage::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    qputenv("XSEMU_LAUNCHER_DATA", m_dir.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", m_dir.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DATA_ROOT", m_dir.filePath(QStringLiteral("xcl")).toUtf8());
    qputenv("XCL_DXIL_CACHE", m_dir.filePath(QStringLiteral("dxil")).toUtf8());
    qputenv("XSEMU_GPU", "10de:NVIDIA fixture");
    qputenv("XSEMU_REDUCED_MOTION", "1");
    Theme::instance().install(*qApp);
}

void TestSettingsPage::init()
{
    AppSettings s(Paths::settingsFile());
    s.setSettingsAdvanced(false);
    s.setSettingsSection({});
}

void TestSettingsPage::everySectionIsInOneGroup()
{
    for (const QString& id : SettingsIndex::sectionIds()) {
        int n = 0;
        for (const SettingsIndex::Group& g : SettingsIndex::groups())
            n += g.sections.count(id);
        QCOMPARE_EQ(n, 1);
        QVERIFY2(!SettingsIndex::entriesOf(id).isEmpty(), qPrintable(id));
    }
}

void TestSettingsPage::everyStoredKeyHasOneSpec()
{
    for (const auto& [key, section] : storedKeys()) {
        int n = 0;
        for (const SettingsIndex::Entry& e : SettingsIndex::entries())
            n += e.key == key ? 1 : 0;
        QVERIFY2(n == 1, qPrintable(key + QStringLiteral(" appears %1 times").arg(n)));
    }
    // and the index names no key that has no control
    for (const SettingsIndex::Entry& e : SettingsIndex::entries()) {
        if (e.key.isEmpty() || e.key == QLatin1String("update/lastChecked") || e.key == QLatin1String("library/folders"))
            continue;
        const bool known = std::any_of(storedKeys().begin(), storedKeys().end(), [&](const auto& k) { return k.first == e.key; });
        QVERIFY2(known, qPrintable(e.key));
    }
}

void TestSettingsPage::specsKeepTheStoredKeys()
{
    for (const auto& [key, section] : storedKeys()) {
        const auto hit = std::find_if(SettingsIndex::entries().begin(), SettingsIndex::entries().end(), [&](const SettingsIndex::Entry& e) { return e.key == key; });
        QVERIFY2(hit != SettingsIndex::entries().end(), qPrintable(key));
        QCOMPARE(hit->section, section);
    }
}

void TestSettingsPage::advancedIsOffByDefaultAndNotShared()
{
    QTemporaryDir dir;
    AppSettings fresh(dir.filePath(QStringLiteral("settings.ini")));
    QVERIFY(!fresh.settingsAdvanced());
    QVERIFY(fresh.settingsSection().isEmpty());
    fresh.setSettingsAdvanced(true);
    QVERIFY(fresh.settingsAdvanced());
    for (const SettingsProfile::KeySpec& spec : SettingsProfile::keys())
        QVERIFY2(!spec.key.contains(QLatin1String("settingsAdvanced")) && !spec.key.contains(QLatin1String("settingsSection")), qPrintable(spec.key));
    // what sends data out stays off
    QVERIFY(!fresh.discordPresence());
    QVERIFY(!fresh.checkForUpdates());
}

void TestSettingsPage::everyRowOfTheOldPagesIsInTheIndex()
{
    Services s;
    SettingsPage page(s);
    const QStringList ids = SettingsIndex::sectionIds();
    int rows = 0;
    for (int i = 0; i < ids.size(); ++i) {
#ifndef Q_OS_LINUX
        if (ids[i] == QLatin1String("linux"))
            continue;
#endif
        QWidget* section = page.sectionPage(SettingsPage::Section(i));
        for (auto* row : section->findChildren<SettingsKit::Row*>()) {
            ++rows;
            QVERIFY2(SettingsIndex::find(ids[i], row->sourceTitle()), qPrintable(ids[i] + QStringLiteral(": ") + row->sourceTitle()));
        }
    }
    QVERIFY(rows > 40);
}

void TestSettingsPage::basicHidesAdvancedAndUnavailableRowsAndAdvancedBringsThemBack()
{
    Services s;
    SettingsPage page(s);
    page.resize(1000, 700);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    page.showSection(SettingsPage::Section::Graphics);
    QWidget* graphics = page.sectionPage(SettingsPage::Section::Graphics);
    auto* raytracing = rowTitled(graphics, QStringLiteral("Raytracing"));
    auto* scaling = rowTitled(graphics, QStringLiteral("Scaling"));
    auto* theme = rowTitled(graphics, QStringLiteral("Theme"));
    QVERIFY(raytracing && scaling && theme);
    QVERIFY(!page.showAdvanced());
    QVERIFY(raytracing->isHidden());
    QVERIFY(scaling->isHidden());
    QVERIFY(!theme->isHidden());
    page.setShowAdvanced(true);
    QVERIFY(AppSettings(Paths::settingsFile()).settingsAdvanced());
    QVERIFY(!raytracing->isHidden());
    QVERIFY(!scaling->isHidden()); // switched off, as before
    QVERIFY(!scaling->isEnabled() || scaling->isUnavailable());
    page.setShowAdvanced(false);
    QVERIFY(raytracing->isHidden());
}

void TestSettingsPage::searchFindsAdvancedRowsAndMarksThem()
{
    Services s;
    SettingsPage page(s);
    page.resize(1000, 700);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    page.setSearch(QStringLiteral("raytracing"));
    auto buttons = page.findChildren<QPushButton*>(QStringLiteral("settingsResult"));
    QCOMPARE(buttons.size(), 1);
    QVERIFY(buttons[0]->toolTip().contains(QStringLiteral("Advanced")));
    buttons[0]->click();
    QVERIFY(page.showAdvanced());
    QCOMPARE(page.currentSectionId(), QStringLiteral("graphics"));
    auto* row = rowTitled(page.sectionPage(SettingsPage::Section::Graphics), QStringLiteral("Raytracing"));
    QVERIFY(row && !row->isHidden());
}

void TestSettingsPage::searchMatchesInEnglishAndTheActiveLanguage()
{
    const SettingsIndex::Entry* e = SettingsIndex::find(QStringLiteral("graphics"), QStringLiteral("Raytracing"));
    QVERIFY(e);
    QVERIFY(SettingsIndex::matches(*e, QStringLiteral("ray"), QStringLiteral("Trazado de rayos"), QStringLiteral("Graphics")));
    QVERIFY(SettingsIndex::matches(*e, QStringLiteral("TRAZADO rayos"), QStringLiteral("Trazado de rayos"), QStringLiteral("Graphics")));
    QVERIFY(SettingsIndex::matches(*e, QStringLiteral("graphics"), QStringLiteral("Trazado de rayos"), QStringLiteral("Graphics")));
    QVERIFY(!SettingsIndex::matches(*e, QStringLiteral("discord"), QStringLiteral("Trazado de rayos"), QStringLiteral("Graphics")));
    QVERIFY(!SettingsIndex::matches(*e, QStringLiteral("  "), QStringLiteral("x"), QStringLiteral("y")));
}

void TestSettingsPage::noMatchSaysSo()
{
    Services s;
    SettingsPage page(s);
    page.setSearch(QStringLiteral("zzzqqq"));
    QVERIFY(page.findChildren<QPushButton*>(QStringLiteral("settingsResult")).isEmpty());
    page.setSearch({});
    QVERIFY(page.findChildren<QPushButton*>(QStringLiteral("settingsResult")).isEmpty());
}

void TestSettingsPage::lastSectionIsRememberedById()
{
    {
        Services s;
        SettingsPage page(s);
        page.showSection(SettingsPage::Section::About);
        QCOMPARE(AppSettings(Paths::settingsFile()).settingsSection(), QStringLiteral("about"));
    }
    Services s2;
    SettingsPage again(s2);
    QCOMPARE(again.currentSectionId(), QStringLiteral("about"));
}

void TestSettingsPage::settingsFitsTheSmallestWindow()
{
    Services s;
    SettingsPage page(s);
    page.resize(960, 600);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    auto* search = page.findChild<QWidget*>(QStringLiteral("settingsSearch"));
    QVERIFY(search);
    const QRect box = search->rect().translated(search->mapTo(&page, QPoint(0, 0)));
    QVERIFY2(box.right() < 220 && box.left() >= 0, qPrintable(QStringLiteral("search at %1..%2").arg(box.left()).arg(box.right())));
    QVERIFY(box.height() > 20);
    page.setSearch(QStringLiteral("o"));
    for (auto* b : page.findChildren<QPushButton*>(QStringLiteral("settingsResult"))) {
        if (!b->isVisible())
            continue;
        const QRect r = b->rect().translated(b->mapTo(&page, QPoint(0, 0)));
        QVERIFY2(r.right() <= 220, qPrintable(b->text()));
    }
}

QTEST_MAIN(TestSettingsPage)
#include "tst_settingspage.moc"
