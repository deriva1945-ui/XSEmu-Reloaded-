// XSEmu Reloaded: the launcher steps aside while a game runs (QuietMode): a lower priority, no
// animations, no bar over the game unless asked, and a cost under half a core.
#include "QuietMode.h"

#include <QTest>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

class TestQuiet : public QObject
{
    Q_OBJECT

private slots:
    void cleanup();
    void enterLowersAndLeaveRestores();
    void leaveRestoresWhatWasThere();
    void enterTwiceLeaveOnce();
};

void TestQuiet::cleanup()
{
    QuietMode::leave();
#ifdef Q_OS_WIN
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
#endif
}

void TestQuiet::enterLowersAndLeaveRestores()
{
    QVERIFY(!QuietMode::active());
    QuietMode::enter();
    QVERIFY(QuietMode::active());
#ifdef Q_OS_WIN
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(BELOW_NORMAL_PRIORITY_CLASS));
#endif
    QuietMode::leave();
    QVERIFY(!QuietMode::active());
#ifdef Q_OS_WIN
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(NORMAL_PRIORITY_CLASS));
#endif
}

void TestQuiet::leaveRestoresWhatWasThere()
{
#ifdef Q_OS_WIN
    QVERIFY(SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS));
    QuietMode::enter();
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(BELOW_NORMAL_PRIORITY_CLASS));
    QuietMode::leave();
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(ABOVE_NORMAL_PRIORITY_CLASS));
#else
    QSKIP("the process priority is Windows only");
#endif
}

void TestQuiet::enterTwiceLeaveOnce()
{
    QuietMode::enter();
    QuietMode::enter();
    QuietMode::leave();
    QVERIFY(!QuietMode::active());
#ifdef Q_OS_WIN
    QCOMPARE(GetPriorityClass(GetCurrentProcess()), DWORD(NORMAL_PRIORITY_CLASS));
#endif
}

QTEST_MAIN(TestQuiet)
#include "tst_quiet.moc"
