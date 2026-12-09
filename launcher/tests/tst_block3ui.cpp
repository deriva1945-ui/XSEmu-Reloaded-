// XSEmu Reloaded, block 3: TV mode, the gamepad's game menu and the text size.
#include "app/Services.h"
#include "core/DevFixtures.h"
#include "shell/PauseMenu.h"
#include "shell/TvMode.h"
#include "core/AppSettings.h"
#include "pages/settings/SettingsKit.h"
#include "theme/Theme.h"
#include "widgets/Button.h"
#include "widgets/Toggle.h"

#include <QAccessible>
#include <cmath>

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestBlock3Ui : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void tvModeMovesPlaysAndLeaves();
    void pauseMenuChoosesAndCloses();
    void textScale();
    void highContrastMeetsTheRatio();
    void controlsHaveNamesForScreenReaders();

private:
    QTemporaryDir m_dir;
};

void TestBlock3Ui::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    qputenv("XSEMU_LAUNCHER_DATA", m_dir.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", m_dir.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DATA_ROOT", m_dir.filePath(QStringLiteral("xcl")).toUtf8());
    qputenv("XSEMU_GPU", "10de:NVIDIA fixture");
    Theme::instance().install(*qApp);
    QVERIFY(DevFixtures::materialize(QStringLiteral(XSEMU_FIXTURES_DIR "/games"), m_dir.filePath(QStringLiteral("games"))));
}

void TestBlock3Ui::tvModeMovesPlaysAndLeaves()
{
    Services s;
    s.settings.setArtLookups(false);
    s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
    s.library.rescanNow();
    QTRY_VERIFY(s.library.games().size() >= 2);

    TvMode tv(s);
    tv.resize(1400, 900);
    tv.open();
    QCOMPARE(tv.count(), int(s.library.games().size()));
    QCOMPARE(tv.current(), 0);
    tv.move(1, 0);
    QCOMPARE(tv.current(), 1);
    tv.move(-5, 0); // stops at the first
    QCOMPARE(tv.current(), 0);
    tv.move(0, 9); // nothing below: stays
    QCOMPARE(tv.current(), 0);
    QTest::keyClick(&tv, Qt::Key_Right);
    QCOMPARE(tv.current(), 1);

    QSignalSpy play(&tv, &TvMode::playRequested);
    QTest::keyClick(&tv, Qt::Key_Return);
    QCOMPARE(play.size(), 1);
    QVERIFY(!tv.isVisible());

    tv.open();
    QCOMPARE(tv.current(), 1); // the same game stays chosen
    QSignalSpy closed(&tv, &TvMode::closed);
    QTest::keyClick(&tv, Qt::Key_Escape);
    QCOMPARE(closed.size(), 1);
    QVERIFY(!tv.isVisible());
}

void TestBlock3Ui::pauseMenuChoosesAndCloses()
{
    Services s;
    PauseMenu menu(s.emulator);
    menu.open(QStringLiteral("Fixture"));
    QVERIFY(menu.isVisible());
    QCOMPARE(menu.current(), 0);
    QTest::keyClick(&menu, Qt::Key_Down);
    QTest::keyClick(&menu, Qt::Key_Down);
    QTest::keyClick(&menu, Qt::Key_Down); // stops at Force close
    QCOMPARE(menu.current(), 2);
    QTest::keyClick(&menu, Qt::Key_Up);
    QCOMPARE(menu.current(), 1);
    // no game runs: closing it does nothing but close the menu
    QTest::keyClick(&menu, Qt::Key_Return);
    QVERIFY(!menu.isVisible());
    QVERIFY(!s.emulator.isActive());
    menu.open({});
    QTest::keyClick(&menu, Qt::Key_Escape);
    QVERIFY(!menu.isVisible());
}

void TestBlock3Ui::textScale()
{
    QCOMPARE(Theme::font(12).pixelSize(), 12);
    Theme::setTextScale(1.5);
    QCOMPARE(Theme::font(12).pixelSize(), 18);
    QCOMPARE(Theme::mono(11).pixelSize(), 17);
    Theme::setTextScale(1.0);
    QCOMPARE(Theme::font(13).pixelSize(), 13);
}

namespace {
double luminance(const QColor& c)
{
    const auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
double ratio(const QColor& a, const QColor& b)
{
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
}

// High contrast: every text role reads at 7:1 (WCAG AAA) on the page and on a card, and the borders
// at 3:1 (WCAG's non-text contrast), in light and dark; it is a setting, applied at once.
void TestBlock3Ui::highContrastMeetsTheRatio()
{
    Theme& theme = Theme::instance();
    QVERIFY(!theme.highContrast());
    QVERIFY(ratio(theme.palette().text3, theme.palette().bg) < 7.0); // the normal palette does not
    QSignalSpy changed(&theme, &Theme::changed);
    for (const Theme::Mode mode : {Theme::Mode::Light, Theme::Mode::Dark}) {
        theme.setMode(mode);
        theme.setHighContrast(true);
        const Palette& p = theme.palette();
        for (const QColor& text : {p.text, p.text2, p.text3}) {
            QVERIFY2(ratio(text, p.bg) >= 7.0, qPrintable(text.name()));
            QVERIFY2(ratio(text, p.surface) >= 7.0, qPrintable(text.name()));
        }
        QVERIFY(ratio(p.border, p.surface) >= 3.0);
        QVERIFY(ratio(p.borderStrong, p.surface) >= 3.0);
        QVERIFY(ratio(p.accentText, p.bg) >= 4.5);
        theme.setHighContrast(false);
    }
    QVERIFY(changed.count() >= 4);
    theme.setMode(Theme::Mode::System);

    AppSettings settings(m_dir.filePath(QStringLiteral("hc.ini")));
    QVERIFY(!settings.highContrast());
    settings.setHighContrast(true);
    QVERIFY(AppSettings(m_dir.filePath(QStringLiteral("hc.ini"))).highContrast());
}

// A button that shows only an icon is named by its tooltip, and a settings row's control by the row's
// title with its help as the description, so a screen reader says what each one is.
void TestBlock3Ui::controlsHaveNamesForScreenReaders()
{
    Button icon({}, Button::Variant::Ghost, Button::Size::Small, QStringLiteral("more"));
    icon.setToolTip(QStringLiteral("More actions"));
    QCOMPARE(icon.accessibleName(), QStringLiteral("More actions"));
    icon.setToolTip(QStringLiteral("Other actions"));
    QCOMPARE(icon.accessibleName(), QStringLiteral("Other actions"));
    Button named(QStringLiteral("Play"));
    named.setToolTip(QStringLiteral("Starts the game"));
    QVERIFY(named.accessibleName().isEmpty()); // its text already names it

    SettingsKit::Row row(QStringLiteral("Offline mode"), QStringLiteral("Blocks the network."));
    auto* toggle = new Toggle;
    row.addControl(toggle);
    QCOMPARE(toggle->accessibleName(), QStringLiteral("Offline mode"));
    QCOMPARE(toggle->accessibleDescription(), QStringLiteral("Blocks the network."));
    auto* own = new Toggle;
    own->setAccessibleName(QStringLiteral("Its own name"));
    row.addControl(own);
    QCOMPARE(own->accessibleName(), QStringLiteral("Its own name"));
}

QTEST_MAIN(TestBlock3Ui)
#include "tst_block3ui.moc"
