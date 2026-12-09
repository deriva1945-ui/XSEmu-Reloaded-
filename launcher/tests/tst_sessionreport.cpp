// XSEmu Reloaded, plan 3: what larp, the game and the mods left about a session (SessionReport).
#include "SessionReport.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class TestSessionReport : public QObject {
    Q_OBJECT
private slots:
    void crashEntries();
    void crashesOnlySinceTheStart();
    void playLogFacts();
    void lastModMenuAction();
};

namespace {
const char* kCrashes =
    "unix time 1700000000, process 4242\n"
    "larp: unhandled exception 0xc0000005 at larp-image-0123456789abcdef.dll+0x116f575 (read 0x9c: nothing mapped there)\n"
    "  rax 0x0 rbx 0x1\n"
    "  #0  larp-image-0123456789abcdef.dll+0x116f575\n"
    "  #1  KERNEL32.DLL+0x2dda7\n"
    "\n"
    "unix time 1700000100, process 5151\n"
    "larp: unhandled exception 0xc0000409 at shvi.dll+0x1a2b (stack buffer overrun)\n"
    "  title said: out of memory in streaming\n"
    "  #0  shvi.dll+0x1a2b\n"
    "\n"
    // two crashes at once: larp's own lines mixed
    "unix time unix time 17000002001700000200, process , process 66\n"
    "\n"
    "larp: unhandled exception 0xc0000005 at nvwgf2umx.dll+0x55836 (read 0x25cc71600: reserved, never committed)\n";
}

void TestSessionReport::crashEntries()
{
    const QList<SessionReport::CrashEntry> e = SessionReport::parseCrashes(QString::fromUtf8(kCrashes));
    QCOMPARE(e.size(), 3);
    QCOMPARE(e[0].unixTime, qint64(1700000000));
    QCOMPARE(e[0].pid, qint64(4242));
    QCOMPARE(e[0].code, quint32(0xC0000005u));
    QCOMPARE(e[0].module, QStringLiteral("larp-image-0123456789abcdef.dll"));
    QCOMPARE(e[0].offset, quint64(0x116f575));
    QCOMPARE(e[0].detail, QStringLiteral("read 0x9c: nothing mapped there"));
    QCOMPARE(e[0].stack.size(), 2);
    QCOMPARE(e[0].stack[1], QStringLiteral("KERNEL32.DLL+0x2dda7"));
    QCOMPARE(e[1].code, quint32(0xC0000409u));
    QCOMPARE(e[1].module, QStringLiteral("shvi.dll"));
    QCOMPARE(e[1].titleSaid, QStringLiteral("out of memory in streaming"));
    // the mixed one: its header is unreadable, its exception is not
    QCOMPARE(e[2].unixTime, qint64(-1));
    QCOMPARE(e[2].pid, qint64(-1));
    QCOMPARE(e[2].module, QStringLiteral("nvwgf2umx.dll"));
    QVERIFY(e[2].summary.startsWith(QStringLiteral("unhandled exception 0xc0000005")));
}

void TestSessionReport::crashesOnlySinceTheStart()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("crashes.log"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("unix time 1, process 1\nlarp: unhandled exception 0xc0000005 at old.dll+0x1\n\n");
    f.close();
    const qint64 from = QFileInfo(path).size();
    QVERIFY(f.open(QIODevice::Append));
    f.write("unix time 2, process 2\nlarp: unhandled exception 0xc0000005 at new.dll+0x2\n");
    f.close();
    const auto e = SessionReport::crashesSince(path, from);
    QCOMPARE(e.size(), 1);
    QCOMPARE(e[0].module, QStringLiteral("new.dll"));
    QVERIFY(SessionReport::crashesSince(dir.filePath(QStringLiteral("none.log")), 0).isEmpty());
    // a log that shrank (larp started it again) is read from its start
    QCOMPARE(SessionReport::crashesSince(path, 1 << 20).size(), 2);
}

void TestSessionReport::playLogFacts()
{
    const QString text = QStringLiteral(
        "console        Xbox Series S\n"
        "nv profile     shader heap: 512 MiB, the driver's default (`larp nv-profile` raises it)\n"
        "[asesor] El heap de shaders de NVIDIA está en 512 MiB por defecto (puede causar cierres 0x887A0005 Device Lost).\n"
        "[advisor] Desktop RAM is running at 4800 MT/s (rated 6000 MT/s: XMP/EXPO appears off in BIOS).\n"
        "gpu            host GPU device removed after a submission of 3 lists; device removed: DXGI_ERROR_DEVICE_HUNG\n");
    const SessionReport::PlayLogFacts p = SessionReport::playLogFacts(text);
    QCOMPARE(p.shaderHeapMiB, 512);
    QVERIFY(p.heapAtDefault);
    QCOMPARE(p.ramMts, 4800);
    QCOMPARE(p.ramRatedMts, 6000);
    QCOMPARE(p.advisor.size(), 2);
    QCOMPARE(p.deviceRemoved.size(), 1);
    QVERIFY(p.deviceRemoved[0].contains(QStringLiteral("DEVICE_HUNG")));

    const SessionReport::PlayLogFacts raised = SessionReport::playLogFacts(QStringLiteral("nv profile     shader heap: 2048 MiB\n"));
    QCOMPARE(raised.shaderHeapMiB, 2048);
    QVERIFY(!raised.heapAtDefault);
    const SessionReport::PlayLogFacts none = SessionReport::playLogFacts(QStringLiteral("in no profile, shader heap not set (the driver's 512 MiB)\n"));
    QCOMPARE(none.shaderHeapMiB, 512);
    QVERIFY(none.heapAtDefault);
    QCOMPARE(SessionReport::playLogFacts(QString()).shaderHeapMiB, -1);
}

void TestSessionReport::lastModMenuAction()
{
    const QString log = QStringLiteral(
        "[01:28:28.426] [plugin] alicuecanov6: rendimiento: 9.599 ms por frame de media\n"
        "[01:28:30.000] [plugin] alicuecanov6: accion: teletransporte waypoint\n"
        "[01:28:31.000] [plugin] alicuecanov6: accion: vehiculo crear id=12\n"
        "[01:28:32.000] other: line\n");
    QCOMPARE(SessionReport::lastAction(log), QStringLiteral("vehiculo crear id=12"));
    QVERIFY(SessionReport::lastAction(QStringLiteral("nothing\n")).isEmpty());
}

QTEST_GUILESS_MAIN(TestSessionReport)
#include "tst_sessionreport.moc"
