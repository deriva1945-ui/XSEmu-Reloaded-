// XSEmu Reloaded, block 3: TV mode, the gamepad's game menu and the text size.
#include "app/Services.h"
#include "core/DevFixtures.h"
#include "shell/PauseMenu.h"
#include "shell/TvMode.h"
#include "theme/Theme.h"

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

QTEST_MAIN(TestBlock3Ui)
#include "tst_block3ui.moc"
