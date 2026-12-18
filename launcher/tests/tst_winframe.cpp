// Block 7: the window's frame on Windows 11 (snapping, snap layouts). The logic that decides it works on
// plain rectangles, so everything here runs without a window or the game. What Windows itself paints
// (the layouts flyout) is for the user to look at.
#include "shell/TitleBar.h"
#include "shell/WinFrame.h"
#include "theme/Theme.h"

#include <QTest>

using namespace WinFrame;

namespace {
// a 1280x800 window with the 32 px bar and the buttons at the right, at a device pixel ratio
HitInput input(qreal dpr, QPoint logical)
{
    HitInput in;
    in.windowSize = QSize(qRound(1280 * dpr), qRound(800 * dpr));
    in.border = qRound(6 * dpr);
    in.point = QPoint(qRound(logical.x() * dpr), qRound(logical.y() * dpr));
    in.titleBar = scaled(QRect(0, 0, 1280, 32), dpr);
    in.maxButton = scaled(QRect(1280 - 92, 0, 46, 32), dpr);
    in.interactive = {scaled(QRect(1280 - 138, 0, 46, 32), dpr), scaled(QRect(1280 - 46, 0, 46, 32), dpr)};
    return in;
}
}

class TestWinFrame : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { Theme::instance().install(*qApp); }

    void hitTestEdgesResizeWhenNormal_data()
    {
        QTest::addColumn<qreal>("dpr");
        QTest::newRow("1.0") << 1.0;
        QTest::newRow("1.5") << 1.5;
        QTest::newRow("2.0") << 2.0;
    }
    void hitTestEdgesResizeWhenNormal()
    {
        QFETCH(qreal, dpr);
        QCOMPARE(hitTest(input(dpr, {2, 400})), Hit::Left);
        QCOMPARE(hitTest(input(dpr, {1277, 400})), Hit::Right);
        QCOMPARE(hitTest(input(dpr, {600, 2})), Hit::Top);
        QCOMPARE(hitTest(input(dpr, {600, 797})), Hit::Bottom);
        QCOMPARE(hitTest(input(dpr, {2, 2})), Hit::TopLeft);
        QCOMPARE(hitTest(input(dpr, {1277, 2})), Hit::TopRight);
        QCOMPARE(hitTest(input(dpr, {2, 797})), Hit::BottomLeft);
        QCOMPARE(hitTest(input(dpr, {1277, 797})), Hit::BottomRight);
        // the 8 px border the user sees is still 6 + 2 inside: 8 px in is no longer an edge
        QCOMPARE(hitTest(input(dpr, {8, 400})), Hit::Client);
    }
    void hitTestEdgesDoNothingWhenMaximized()
    {
        HitInput in = input(1.0, {2, 400});
        in.maximized = true;
        QCOMPARE(hitTest(in), Hit::Client);
        in = input(1.0, {600, 2});
        in.maximized = true;
        QCOMPARE(hitTest(in), Hit::Caption);
    }
    void hitTestMaxButtonIsHtMaxButton_data() { hitTestEdgesResizeWhenNormal_data(); }
    void hitTestMaxButtonIsHtMaxButton()
    {
        QFETCH(qreal, dpr);
        QCOMPARE(hitTest(input(dpr, {1280 - 69, 16})), Hit::MaxButton);
        QCOMPARE(hitTest(input(dpr, {1280 - 93, 16})), Hit::Client); // the pixel before it is minimise
    }
    void hitTestEmptyTitleBarIsCaption()
    {
        QCOMPARE(hitTest(input(1.0, {500, 16})), Hit::Caption);
        QCOMPARE(hitTest(input(1.0, {1280 - 115, 16})), Hit::Client); // minimise
        QCOMPARE(hitTest(input(1.0, {1280 - 23, 16})), Hit::Client);  // close
        QCOMPARE(hitTest(input(1.0, {500, 100})), Hit::Client);       // below the bar
    }
    void hitTestHiddenTitleBarHasNoCaption()
    {
        HitInput in = input(1.0, {500, 16});
        in.titleBar = QRect();
        QCOMPARE(hitTest(in), Hit::Client);
    }
    void hitTestNegativeCoordinates()
    {
        // a monitor to the left: Windows gives negative screen points, but the point is relative to the window
        HitInput in = input(1.0, {500, 16});
        QCOMPARE(hitTest(in), Hit::Caption);
        in.point = QPoint(-1, 16); // just outside the window: not ours, never a caption
        QCOMPARE(hitTest(in), Hit::Left);
    }
    void hitTestGameAreaIsNeverCaption()
    {
        HitInput in = input(1.0, {500, 16});
        in.gameArea = QRect(0, 0, 1280, 800);
        QCOMPARE(hitTest(in), Hit::Client);
        in.point = QPoint(500, 2); // the edges still resize
        QCOMPARE(hitTest(in), Hit::Top);
    }
    void fullScreenIsAllClient()
    {
        HitInput in = input(1.0, {2, 2});
        in.fullScreen = true;
        QCOMPARE(hitTest(in), Hit::Client);
        in.point = QPoint(500, 16);
        QCOMPARE(hitTest(in), Hit::Client);
    }

    void maximizedFillsWorkArea_data()
    {
        QTest::addColumn<QRect>("work");
        // the taskbar at the bottom, the top, the left and the right of a 1920x1080 monitor
        QTest::newRow("bottom") << QRect(0, 0, 1920, 1040);
        QTest::newRow("top") << QRect(0, 40, 1920, 1040);
        QTest::newRow("left") << QRect(60, 0, 1860, 1080);
        QTest::newRow("right") << QRect(0, 0, 1860, 1080);
    }
    void maximizedFillsWorkArea()
    {
        QFETCH(QRect, work);
        const QRect monitor(0, 0, 1920, 1080);
        QCOMPARE(maximizedClient(monitor, work, {}), work);
        // a monitor to the left of the primary one (negative x)
        QCOMPARE(maximizedClient(monitor.translated(-1920, 0), work.translated(-1920, 0), {}), work.translated(-1920, 0));
    }
    void maximizedLeavesRoomForAutoHideTaskbar()
    {
        const QRect m(0, 0, 1920, 1080); // an auto-hidden taskbar takes no work area
        Edges e;
        e.bottom = true;
        QRect r = maximizedClient(m, m, e);
        QCOMPARE(r.bottom(), 1079 - 2);
        QCOMPARE(r.top(), 0);
        e = {};
        e.top = true;
        QCOMPARE(maximizedClient(m, m, e).top(), 2);
        e = {};
        e.left = true;
        QCOMPARE(maximizedClient(m, m, e).left(), 2);
        e = {};
        e.right = true;
        QCOMPARE(maximizedClient(m, m, e).right(), 1919 - 2);
    }
    void maximizedNeverLeavesTheMonitor()
    {
        // Windows hands over a rectangle that overhangs by the frame; it is not used: the work area is the truth,
        // and even a work area that overhangs is cut to the monitor
        const QRect monitor(-1920, 0, 1920, 1080);
        const QRect work(-1920, 0, 1920, 1040);
        const QRect r = maximizedClient(monitor, work.adjusted(-8, -8, 8, 0), {});
        QVERIFY(monitor.contains(r));
        QCOMPARE(r, work);
    }

    // the window can never be lost: Win+Z, a drag to an edge, a monitor unplugged, a resolution change
    void snappedWindowsAreLeftAlone()
    {
        const QList<QRect> screens = {QRect(0, 0, 1920, 1040)};
        const QList<QRect> snaps = {QRect(0, 0, 960, 1040), QRect(960, 0, 960, 1040), QRect(0, 0, 960, 520),
                                    QRect(960, 520, 960, 520), QRect(0, 0, 1920, 1040)};
        for (const QRect& s : snaps)
            QCOMPARE(rescueRect(s, screens), s);
    }
    void unpluggedMonitorBringsTheWindowBack()
    {
        const QList<QRect> screens = {QRect(0, 0, 1920, 1040)}; // the right-hand monitor is gone
        const QRect lost(2400, 200, 1280, 800);
        const QRect r = rescueRect(lost, screens);
        QVERIFY(screens[0].contains(r));
        QCOMPARE(r.size(), lost.size());
    }
    void offScreenOnEverySideComesBack_data()
    {
        QTest::addColumn<QRect>("frame");
        QTest::newRow("far left") << QRect(-5000, 100, 1280, 800);
        QTest::newRow("far right") << QRect(9000, 100, 1280, 800);
        QTest::newRow("above") << QRect(100, -900, 1280, 800);
        QTest::newRow("below") << QRect(100, 3000, 1280, 800);
        QTest::newRow("bar above the top edge") << QRect(100, -20, 1280, 800);
        QTest::newRow("only a sliver in") << QRect(-1270, 100, 1280, 800);
    }
    void offScreenOnEverySideComesBack()
    {
        QFETCH(QRect, frame);
        const QList<QRect> screens = {QRect(0, 0, 1920, 1040), QRect(-1920, 0, 1920, 1080)};
        const QRect r = rescueRect(frame, screens);
        // its title bar can be grabbed on some screen afterwards
        const QRect bar(r.left(), r.top(), r.width(), 32);
        bool reachable = false;
        for (const QRect& s : screens)
            reachable |= s.contains(QRect(bar.left(), bar.top(), qMin(96, bar.width()), 32));
        QVERIFY2(reachable, qPrintable(QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
    }
    void windowOnALeftMonitorStays()
    {
        const QList<QRect> screens = {QRect(0, 0, 1920, 1040), QRect(-1920, 0, 1920, 1080)};
        const QRect f(-1500, 100, 1000, 700);
        QCOMPARE(rescueRect(f, screens), f);
    }
    void windowBiggerThanTheScreenKeepsItsBarOnScreen()
    {
        const QRect small(0, 0, 1000, 560); // the launcher's 960x600 minimum on a tiny screen
        const QRect r = rescueRect(QRect(3000, 3000, 1280, 800), {small});
        QVERIFY(small.contains(r.topLeft()));
        QVERIFY(r.width() <= small.width() && r.height() <= small.height());
    }
    void noScreensChangesNothing()
    {
        const QRect f(10, 10, 100, 100);
        QCOMPARE(rescueRect(f, {}), f);
    }

    void titleBarGivesItsButtonRects()
    {
        TitleBar bar;
        bar.resize(1000, 32);
        bar.show();
        const QRect max = bar.maximiseRect(&bar);
        QCOMPARE(max.size(), QSize(46, 32));
        QCOMPARE(bar.buttonRects(&bar).size(), 2);
        for (const QRect& r : bar.buttonRects(&bar))
            QVERIFY(!r.intersects(max));
        QCOMPARE(max.right() + 46, bar.width() - 1); // minimise, maximise, close: maximise is in the middle
    }
    void windowButtonsFollowNcHover()
    {
        TitleBar bar;
        bar.resize(1000, 32);
        bar.show();
        QTest::qWait(30);
        const QRect max = bar.maximiseRect(&bar);
        const QImage before = bar.grab().toImage().copy(max);
        bar.setMaximiseHover(true);
        const QImage hovered = bar.grab().toImage().copy(max);
        bar.setMaximiseHover(false);
        const QImage after = bar.grab().toImage().copy(max);
        QVERIFY(before != hovered);
        QCOMPARE(after, before);
    }
};

QTEST_MAIN(TestWinFrame)
#include "tst_winframe.moc"
