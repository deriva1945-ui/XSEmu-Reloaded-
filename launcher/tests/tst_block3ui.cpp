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
#include "core/PcCheck.h"
#include "shell/MainWindow.h"
#include "widgets/ChoiceCard.h"
#include "widgets/OfferLine.h"
#include "widgets/SearchBox.h"
#include "widgets/SegmentedControl.h"

#include <QAccessibleInterface>
#include <QLineEdit>
#include <QVBoxLayout>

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
    void keyboardReachesEveryControlAndShowsIt();
    void gamepadOffersTvModeOnce();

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

// Tab walks the controls in the order they are laid out, each one a screen reader can name, and the
// focus ring is the same accent pen everywhere, firmer in high contrast
void TestBlock3Ui::keyboardReachesEveryControlAndShowsIt()
{
    QWidget host;
    auto* v = new QVBoxLayout(&host);
    auto* search = new SearchBox(QStringLiteral("Search games"));
    auto* seg = new SegmentedControl({QStringLiteral("Default"), QStringLiteral("On"), QStringLiteral("Off")});
    seg->setAccessibleName(QStringLiteral("Frame generation"));
    auto* toggle = new Toggle;
    toggle->setAccessibleName(QStringLiteral("Offline mode"));
    auto* card = new ChoiceCard(QStringLiteral("Series X"), QStringLiteral("Higher resolution targets"), QStringLiteral("Needs more memory."));
    auto* button = new Button(QStringLiteral("Play"));
    for (QWidget* w : {static_cast<QWidget*>(search), static_cast<QWidget*>(seg), static_cast<QWidget*>(toggle), static_cast<QWidget*>(card), static_cast<QWidget*>(button)})
        v->addWidget(w);
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));
    host.activateWindow();
    search->setFocus(Qt::TabFocusReason);
    QTRY_VERIFY(search->findChild<QLineEdit*>()->hasFocus());
    const QList<QWidget*> order{seg, toggle, card, button};
    for (QWidget* expected : order) {
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), expected);
    }
    for (QWidget* w : {static_cast<QWidget*>(search->findChild<QLineEdit*>()), static_cast<QWidget*>(seg), static_cast<QWidget*>(toggle), static_cast<QWidget*>(card), static_cast<QWidget*>(button)}) {
        QAccessibleInterface* a = QAccessible::queryAccessibleInterface(w);
        QVERIFY(a);
        QVERIFY2(!a->text(QAccessible::Name).isEmpty(), qPrintable(QString::fromLatin1(w->metaObject()->className())));
    }
    QAccessibleInterface* segA = QAccessible::queryAccessibleInterface(seg);
    QCOMPARE(segA->text(QAccessible::Value), QStringLiteral("Default"));
    seg->setFocus(Qt::TabFocusReason);
    QTest::keyClick(seg, Qt::Key_Right);
    QCOMPARE(segA->text(QAccessible::Value), QStringLiteral("On"));
    QCOMPARE(card->accessibleDescription(), QStringLiteral("Higher resolution targets Needs more memory."));

    QCOMPARE(Theme::focusPen().color(), Theme::instance().palette().accent);
    QCOMPARE(Theme::focusPen().widthF(), 2.0);
    Theme::instance().setHighContrast(true);
    QCOMPARE(Theme::focusPen().widthF(), 3.0);
    Theme::instance().setHighContrast(false);
}

// with a gamepad connected, the library offers TV mode in one line, once; "Open TV mode" opens it
void TestBlock3Ui::gamepadOffersTvModeOnce()
{
    PcCheck::setGamepadsForTests(1);
    Services s;
    s.settings.setFirstLaunchDone(true);
    s.settings.setArtLookups(false);
    {
        MainWindow w(s);
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* offer = w.findChild<OfferLine*>(QStringLiteral("tvModeOffer"));
        QTRY_VERIFY(offer && offer->isVisible());
        QVERIFY(s.settings.offered(QStringLiteral("tvMode")));
        offer->yesButton()->click();
        QVERIFY(!offer->isVisible());
        auto* tv = w.findChild<TvMode*>();
        QTRY_VERIFY(tv && tv->isVisible());
    }
    {
        MainWindow w(s);
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::qWait(50);
        QVERIFY(!w.findChild<OfferLine*>(QStringLiteral("tvModeOffer"))); // offered once only
    }
    PcCheck::setGamepadsForTests(-1);
}

QTEST_MAIN(TestBlock3Ui)
#include "tst_block3ui.moc"
