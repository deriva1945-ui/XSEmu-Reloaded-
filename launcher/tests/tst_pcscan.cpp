// XSEmu Reloaded, plan 4: the scan of this PC (PcScan).
#include "PcScan.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

using PcScan::Tri;

class TestPcScan : public QObject {
    Q_OBJECT
private slots:
    void smbiosMemoryDevices();
    void smbiosBrokenTable();
    void jsonRoundTrip();
    void fingerprintFollowsTheHardware();
    void dueWhenAskedNewOrChanged();
    void saveAndLoad();
    void readsThisPc();
    void scannerOnlyWhenDue();
};

namespace {
void put16(QByteArray& b, int at, quint16 v)
{
    b[at] = char(v & 0xFF);
    b[at + 1] = char(v >> 8);
}

// One SMBIOS type 17 structure (version 2.7's 0x22 bytes) and its strings.
QByteArray memoryDevice(quint16 sizeMb, quint16 speed, quint16 configured, quint8 length = 0x22)
{
    QByteArray b(length, '\0');
    b[0] = char(17);
    b[1] = char(length);
    put16(b, 0x0C, sizeMb);
    b[0x10] = char(1); // device locator: string 1
    put16(b, 0x15, speed);
    if (length >= 0x22)
        put16(b, 0x20, configured);
    b.append("DIMM", 5); // "DIMM" and its NUL
    b.append('\0');      // the strings' end
    return b;
}

QByteArray otherStructure(quint8 type)
{
    QByteArray b(4, '\0');
    b[0] = char(type);
    b[1] = char(4);
    b.append("\0\0", 2); // no strings
    return b;
}
}

void TestPcScan::smbiosMemoryDevices()
{
    QByteArray table = otherStructure(0);
    table += memoryDevice(16384, 4800, 4400);
    table += memoryDevice(0, 0, 0); // an empty slot
    table += memoryDevice(16384, 5200, 4800);
    table += memoryDevice(8192, 3200, 0, 0x1C); // an older structure, without the configured speed
    table += otherStructure(127);
    const PcScan::RamSpeed r = PcScan::decodeSmbios(table);
    QCOMPARE(r.modules, 3);
    QCOMPARE(r.ratedMts, 5200);
    QCOMPARE(r.configuredMts, 4400);
}

void TestPcScan::smbiosBrokenTable()
{
    QByteArray table = memoryDevice(16384, 4800, 4400);
    table.chop(10); // cut inside its strings
    const PcScan::RamSpeed cut = PcScan::decodeSmbios(table);
    QVERIFY(cut.modules <= 1);
    QByteArray bad(3, '\x11'); // a length shorter than a header
    QCOMPARE(PcScan::decodeSmbios(bad).modules, 0);
    QByteArray zero = otherStructure(17);
    zero[1] = char(0); // a zero length must not loop
    QCOMPARE(PcScan::decodeSmbios(zero).modules, 0);
    QCOMPARE(PcScan::decodeSmbios({}).modules, 0);
}

void TestPcScan::jsonRoundTrip()
{
    PcScan::Result r;
    r.scannedAt = QDateTime(QDate(2026, 12, 9), QTime(12, 0), QTimeZone::utc());
    r.gpuName = QStringLiteral("NVIDIA GeForce RTX 4070");
    r.gpuVendorId = 0x10DE;
    r.driverVersion = QStringLiteral("566.36");
    r.vramBytes = 12ULL << 30;
    r.ramBytes = 32ULL << 30;
    r.display = {2560, 1440, 165, Tri::Yes};
    r.cpuName = QStringLiteral("AMD Ryzen 7 7800X3D 8-Core Processor");
    r.cpuCores = 8;
    r.cpuThreads = 16;
    r.ram = {2, 6000, 4800};
    r.gameDisk = {QStringLiteral("D:/Games/X"), QStringLiteral("D:/"), Tri::No, 123456789};
    r.cacheDisk = {QStringLiteral("C:/cache"), QStringLiteral("C:/"), Tri::Yes, 987654321};
    r.powerPlanGuid = QStringLiteral("381b4222-f694-41f0-9685-ff5bb260df2e");
    r.powerPlanName = QStringLiteral("Balanced");
    r.gameMode = Tri::Yes;
    r.hags = Tri::No;
    r.nvidiaProfile = Tri::Yes;
    r.nvidiaShaderHeapMiB = 1024;

    const QJsonObject o = r.toJson();
    const PcScan::Result back = PcScan::Result::fromJson(QJsonDocument::fromJson(QJsonDocument(o).toJson()).object());
    QCOMPARE(back.toJson(), o);
    QCOMPARE(back.display.hdr, Tri::Yes);
    QCOMPARE(back.gameDisk.ssd, Tri::No);
    QCOMPARE(back.gameDisk.freeBytes, qint64(123456789));
    QCOMPARE(back.ram.configuredMts, 4800);
    QCOMPARE(back.scannedAt, r.scannedAt);

    // nothing known: everything stays unknown, nothing is filled in
    const PcScan::Result none = PcScan::Result::fromJson(PcScan::Result().toJson());
    QCOMPARE(none.display.width, 0);
    QCOMPARE(none.hags, Tri::Unknown);
    QCOMPARE(none.gameDisk.freeBytes, qint64(-1));
    QCOMPARE(none.gameDisk.ssd, Tri::Unknown);
}

void TestPcScan::fingerprintFollowsTheHardware()
{
    PcScan::Result r;
    r.gpuName = QStringLiteral("GPU");
    r.driverVersion = QStringLiteral("1.0");
    r.ramBytes = 32ULL << 30;
    r.display = {1920, 1080, 60, Tri::No};
    const QString base = PcScan::fingerprint(r);

    PcScan::Result same = r;
    same.gameDisk.freeBytes = 5;
    same.powerPlanName = QStringLiteral("other");
    same.scannedAt = QDateTime::currentDateTimeUtc();
    QCOMPARE(PcScan::fingerprint(same), base);

    PcScan::Result c = r;
    c.gpuName = QStringLiteral("GPU 2");
    QVERIFY(PcScan::fingerprint(c) != base);
    c = r;
    c.driverVersion = QStringLiteral("1.1");
    QVERIFY(PcScan::fingerprint(c) != base);
    c = r;
    c.ramBytes = 64ULL << 30;
    QVERIFY(PcScan::fingerprint(c) != base);
    c = r;
    c.display.refreshHz = 144;
    QVERIFY(PcScan::fingerprint(c) != base);
    c = r;
    c.display.width = 2560;
    QVERIFY(PcScan::fingerprint(c) != base);
}

void TestPcScan::dueWhenAskedNewOrChanged()
{
    QVERIFY(PcScan::due(false, {}, QStringLiteral("a"), false));
    QVERIFY(!PcScan::due(true, QStringLiteral("a"), QStringLiteral("a"), false));
    QVERIFY(PcScan::due(true, QStringLiteral("a"), QStringLiteral("b"), false));
    QVERIFY(PcScan::due(true, QStringLiteral("a"), QStringLiteral("a"), true));
}

void TestPcScan::saveAndLoad()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    PcScan::Result r;
    QVERIFY(!PcScan::load(dir.path(), &r));
    r.gpuName = QStringLiteral("GPU");
    r.display = {1920, 1080, 60, Tri::No};
    r.scannedAt = QDateTime::currentDateTimeUtc();
    QString error;
    QVERIFY2(PcScan::save(dir.path(), r, &error), qPrintable(error));
    PcScan::Result back;
    QVERIFY(PcScan::load(dir.path(), &back));
    QCOMPARE(back.gpuName, r.gpuName);
    QCOMPARE(PcScan::fingerprint(back), PcScan::fingerprint(r));

    QFile f(PcScan::savedPath(dir.path()));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("not json");
    f.close();
    QVERIFY(!PcScan::load(dir.path(), &back));
}

void TestPcScan::readsThisPc()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const HardwareInfo hw = HardwareInfo::read();
    QElapsedTimer t;
    t.start();
    const PcScan::Result r = PcScan::read(hw, {dir.path(), dir.path()});
    const qint64 ms = t.elapsed();
    qInfo("scan: %lld ms, %dx%d@%d, CPU %s (%d/%d), RAM %d modules %d/%d MT/s, plan %s, disk free %lld",
          ms, r.display.width, r.display.height, r.display.refreshHz, qPrintable(r.cpuName), r.cpuCores,
          r.cpuThreads, r.ram.modules, r.ram.ratedMts, r.ram.configuredMts, qPrintable(r.powerPlanName),
          r.gameDisk.freeBytes);
    QVERIFY2(ms < 3000, qPrintable(QStringLiteral("the scan took %1 ms").arg(ms)));
    QVERIFY(r.scannedAt.isValid());
    QCOMPARE(r.gpuName, hw.gpuName);
    QCOMPARE(r.ramBytes, hw.totalRamBytes);
    QVERIFY(r.gameDisk.freeBytes > 0);
    QVERIFY(!r.gameDisk.root.isEmpty());
    QVERIFY(r.cpuThreads > 0);
    // what could not be read stays unknown, never half filled
    QVERIFY((r.display.width == 0) == (r.display.height == 0));
    QVERIFY(r.ram.configuredMts == 0 || r.ram.modules > 0);
    if (hw.gpuVendorId != 0x10DE) {
        QCOMPARE(r.nvidiaProfile, Tri::Unknown);
        QCOMPARE(r.nvidiaShaderHeapMiB, 0);
    }
#ifdef Q_OS_WIN
    QVERIFY(r.display.width > 0);
    QVERIFY(!r.cpuName.isEmpty());
    QVERIFY(r.cpuCores > 0);
    QVERIFY(!r.powerPlanGuid.isEmpty());
#endif
}

void TestPcScan::scannerOnlyWhenDue()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    HardwareInfo hw;
    hw.gpuName = QStringLiteral("Test GPU");
    hw.driverVersion = QStringLiteral("1.0");
    hw.totalRamBytes = 16ULL << 30;
    PcScanner scanner(dir.path());
    bool busy = true;
    scanner.setBusy([&busy] { return busy; });
    QVERIFY(!scanner.start(hw, {dir.path(), {}}, true)); // never during a game
    busy = false;

    QSignalSpy done(&scanner, &PcScanner::finished);
    QVERIFY(scanner.start(hw, {dir.path(), {}}, false));
    QVERIFY(!scanner.start(hw, {dir.path(), {}}, false)); // one at a time
    QVERIFY(done.wait(10000));
    QCOMPARE(done.takeFirst().at(0).toBool(), true); // none saved: scanned
    QVERIFY(!scanner.scanning());
    QVERIFY(QFile::exists(PcScan::savedPath(dir.path())));
    QVERIFY(scanner.hasResult());
    QCOMPARE(scanner.result().gpuName, hw.gpuName);

    QVERIFY(scanner.start(hw, {dir.path(), {}}, false));
    QVERIFY(done.wait(10000));
    QCOMPARE(done.takeFirst().at(0).toBool(), false); // same PC: the saved scan stands

    hw.driverVersion = QStringLiteral("1.1"); // a new driver
    QVERIFY(scanner.start(hw, {dir.path(), {}}, false));
    QVERIFY(done.wait(10000));
    QCOMPARE(done.takeFirst().at(0).toBool(), true);
    QCOMPARE(scanner.result().driverVersion, QStringLiteral("1.1"));

    QVERIFY(scanner.start(hw, {dir.path(), {}}, true)); // asked by hand
    QVERIFY(done.wait(10000));
    QCOMPARE(done.takeFirst().at(0).toBool(), true);

    // asked by hand while a background check runs: the click waits its turn and scans after it
    QVERIFY(scanner.start(hw, {dir.path(), {}}, false));
    QVERIFY(scanner.start(hw, {dir.path(), {}}, true));
    QTRY_COMPARE_WITH_TIMEOUT(done.count(), 2, 10000);
    QCOMPARE(done.at(0).at(0).toBool(), false);
    QCOMPARE(done.at(1).at(0).toBool(), true);
}

QTEST_GUILESS_MAIN(TestPcScan)
#include "tst_pcscan.moc"
