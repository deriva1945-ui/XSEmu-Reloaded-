// XSEmu Reloaded: NVIDIA Streamline for larp (Streamline.h). The real catalog's pin; when a game's
// choices need it and when it is offered (NVIDIA only); unpacking only the production DLLs and the
// licence from a made-up SDK zip (no network: the download is a file:// address); a zip that is not the
// pinned one, a missing file or a failed signature leaving nothing behind; and the folder following
// larp.exe into a new copy.

#include "Runner.h"
#include "RunnerCatalog.h"
#include "Streamline.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QtEndian>

namespace {

const QStringList kDlls{QStringLiteral("sl.interposer.dll"), QStringLiteral("sl.common.dll"), QStringLiteral("sl.dlss_g.dll"),
                        QStringLiteral("sl.reflex.dll"), QStringLiteral("sl.pcl.dll")};

void put(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(bytes);
}

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString sha256(const QByteArray& bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

quint32 crc32(const QByteArray& bytes)
{
    quint32 crc = 0xFFFFFFFFu;
    for (const char c : bytes) {
        crc ^= static_cast<unsigned char>(c);
        for (int k = 0; k < 8; ++k)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

// A stored ZIP of every file under root (names relative to root)
QByteArray zipOf(const QString& root)
{
    const auto u16 = [](quint16 v) { QByteArray b(2, '\0'); qToLittleEndian(v, b.data()); return b; };
    const auto u32 = [](quint32 v) { QByteArray b(4, '\0'); qToLittleEndian(v, b.data()); return b; };
    QByteArray body, directory;
    quint16 count = 0;
    QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QByteArray bytes = readAll(path);
        const QByteArray name = QDir(root).relativeFilePath(path).toUtf8();
        const quint32 crc = crc32(bytes);
        const quint32 offset = quint32(body.size());
        const QByteArray common = u16(20) + u16(0x0800) + u16(0) + u16(0) + u16(0x21) + u32(crc) + u32(quint32(bytes.size()))
            + u32(quint32(bytes.size())) + u16(quint16(name.size())) + u16(0);
        body += u32(0x04034b50) + common + name + bytes;
        directory += u32(0x02014b50) + u16(20) + common + u16(0) + u16(0) + u16(0) + u32(0) + u32(offset) + name;
        ++count;
    }
    return body + directory + u32(0x06054b50) + u16(0) + u16(0) + u16(count) + u16(count) + u32(quint32(directory.size()))
        + u32(quint32(body.size())) + u16(0);
}

RunnerSpec::StreamlinePin pinFor(const QString& zipPath)
{
    const QByteArray bytes = readAll(zipPath);
    RunnerSpec::StreamlinePin pin = Runners::find(QStringLiteral("larp"))->streamline;
    pin.url = QUrl::fromLocalFile(zipPath).toString();
    pin.size = bytes.size();
    pin.sha256 = sha256(bytes);
    return pin;
}

bool alwaysSigned(const QString&, QString*)
{
    return true;
}

} // namespace

class TestStreamline : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    // A made-up SDK zip the way NVIDIA lays its release out: the production DLLs in bin/x64, the
    // development and debug builds below it, the licence at the top; wrapper: one top-level folder
    QString sdkZip(const QString& name, const QString& wrapper = {}, const QStringList& leaveOut = {})
    {
        const QString root = m_dir.filePath(QStringLiteral("sdk-") + name);
        QDir(root).removeRecursively();
        const QString top = wrapper.isEmpty() ? root : QDir(root).filePath(wrapper);
        for (const QString& dll : kDlls) {
            if (!leaveOut.contains(dll)) {
                put(QDir(top).filePath(QStringLiteral("bin/x64/") + dll), "production " + dll.toUtf8());
            }
            put(QDir(top).filePath(QStringLiteral("bin/x64/development/") + dll), "development " + dll.toUtf8());
        }
        put(QDir(top).filePath(QStringLiteral("bin/x64/sl.nis.dll")), "not wanted");
        put(QDir(top).filePath(QStringLiteral("bin/x64/reflex.license.txt")), "reflex licence");
        put(QDir(top).filePath(QStringLiteral("include/sl.h")), "header");
        if (!leaveOut.contains(QStringLiteral("license.txt")))
            put(QDir(top).filePath(QStringLiteral("license.txt")), "MIT License\nCopyright (c) NVIDIA\n");
        const QString zip = m_dir.filePath(QStringLiteral("streamline-%1.zip").arg(name));
        put(zip, zipOf(root));
        return zip;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QVERIFY(Runners::find(QStringLiteral("larp")));
    }

    void theCatalogPinsTheSdkForLarpOnly()
    {
        const RunnerSpec& larp = *Runners::find(QStringLiteral("larp"));
        const RunnerSpec::StreamlinePin& pin = larp.streamline;
        QVERIFY(pin.present());
        QCOMPARE(pin.version, QStringLiteral("v2.14.16"));
        QCOMPARE(pin.url, QStringLiteral("https://github.com/NVIDIA-RTX/Streamline/releases/download/v2.14.16/streamline-sdk-v2.14.16.zip"));
        QCOMPARE(pin.size, qint64(276016170));
        QCOMPARE(pin.sha256, QStringLiteral("32041e51db0cab709a271b72a352281b690c2abbd669a827809401a5dd23956b"));
        QCOMPARE(pin.licence, QStringLiteral("MIT"));
        QCOMPARE(pin.zipDir, QStringLiteral("bin/x64"));
        QCOMPARE(pin.files, kDlls);
        QCOMPARE(pin.licenceFile, QStringLiteral("license.txt"));
        QVERIFY(pin.neededBySettings.contains(qMakePair(QStringLiteral("fgBackend"), QStringLiteral("streamline"))));
        QCOMPARE(pin.neededByOptions, QStringList{QStringLiteral("mfgUnlocker")});
        // AMD's larp has no Streamline frame generation
        if (const RunnerSpec* amd = Runners::find(QStringLiteral("larp-amd")))
            QVERIFY(!amd->streamline.present());
    }

    void aPinThatCannotBeTrustedIsRefused_data()
    {
        QTest::addColumn<QString>("field");
        QTest::addColumn<QJsonValue>("value");
        QTest::newRow("plain http") << QStringLiteral("url") << QJsonValue(QStringLiteral("http://example.com/sdk.zip"));
        QTest::newRow("no SHA-256") << QStringLiteral("sha256") << QJsonValue(QStringLiteral("abc"));
        QTest::newRow("upper-case SHA-256") << QStringLiteral("sha256") << QJsonValue(QString(64, QLatin1Char('A')));
        QTest::newRow("no size") << QStringLiteral("size") << QJsonValue(0);
        QTest::newRow("not a DLL") << QStringLiteral("files") << QJsonValue(QJsonArray{QStringLiteral("sl.interposer.exe")});
        QTest::newRow("a path, not a name") << QStringLiteral("files") << QJsonValue(QJsonArray{QStringLiteral("../sl.common.dll")});
        QTest::newRow("zipDir outside") << QStringLiteral("zipDir") << QJsonValue(QStringLiteral("../bin"));
        QTest::newRow("unknown setting") << QStringLiteral("neededBySettings") << QJsonValue(QJsonObject{{QStringLiteral("nope"), QStringLiteral("x")}});
        QTest::newRow("unknown switch") << QStringLiteral("neededByOptions") << QJsonValue(QJsonArray{QStringLiteral("nope")});
    }

    void aPinThatCannotBeTrustedIsRefused()
    {
        QFETCH(QString, field);
        QFETCH(QJsonValue, value);
        QJsonObject doc = QJsonDocument::fromJson(RunnerCatalog::builtIn()).object();
        QJsonArray runners = doc.value(QStringLiteral("runners")).toArray();
        bool changed = false;
        for (qsizetype i = 0; i < runners.size(); ++i) {
            QJsonObject r = runners.at(i).toObject();
            if (r.value(QStringLiteral("id")).toString() != QLatin1String("larp"))
                continue;
            QJsonObject pin = r.value(QStringLiteral("streamline")).toObject();
            pin.insert(field, value);
            r.insert(QStringLiteral("streamline"), pin);
            runners.replace(i, r);
            changed = true;
        }
        QVERIFY(changed);
        doc.insert(QStringLiteral("runners"), runners);
        const RunnerCatalog catalog = RunnerCatalog::parse(QJsonDocument(doc).toJson());
        QVERIFY(catalog.skippedIds.contains(QStringLiteral("larp")));
        QVERIFY2(catalog.skipped.join(QLatin1Char('\n')).contains(QStringLiteral("streamline.") + field), qPrintable(catalog.skipped.join(QLatin1Char('\n'))));
    }

    void neededOnlyForTheChoicesThatUseIt()
    {
        const RunnerSpec& larp = *Runners::find(QStringLiteral("larp"));
        QVERIFY(!Streamline::needed(larp, {}, {}));
        QVERIFY(Streamline::needed(larp, {}, {{QStringLiteral("fgBackend"), QStringLiteral("streamline")}}));
        QVERIFY(!Streamline::needed(larp, {}, {{QStringLiteral("fgBackend"), QString()}}));
        QVERIFY(Streamline::needed(larp, {{QStringLiteral("mfgUnlocker"), true}}, {}));
        QVERIFY(!Streamline::needed(larp, {{QStringLiteral("mfgUnlocker"), false}}, {}));
        if (const RunnerSpec* amd = Runners::find(QStringLiteral("larp-amd")))
            QVERIFY(!Streamline::needed(*amd, {{QStringLiteral("mfgUnlocker"), true}}, {{QStringLiteral("fgBackend"), QStringLiteral("streamline")}}));
    }

    void offeredOnNvidiaWhenMissing()
    {
        const RunnerSpec& larp = *Runners::find(QStringLiteral("larp"));
        const QString exe = m_dir.filePath(QStringLiteral("offer/Larp/bin/larp.exe"));
        put(exe, "larp");
        const QVariantMap streamline{{QStringLiteral("fgBackend"), QStringLiteral("streamline")}};
        QVERIFY(Streamline::shouldOffer(larp, exe, Streamline::kNvidiaVendorId, {}, streamline));
        QVERIFY(!Streamline::shouldOffer(larp, exe, 0x1002, {}, streamline)); // AMD
        QVERIFY(!Streamline::shouldOffer(larp, exe, 0x8086, {}, streamline)); // Intel
        QVERIFY(!Streamline::shouldOffer(larp, exe, Streamline::kNvidiaVendorId, {}, {}));
        QVERIFY(!Streamline::shouldOffer(larp, QString(), Streamline::kNvidiaVendorId, {}, streamline)); // larp not installed

        // what is installed is checked against the pin: here, the made-up zip's
        const QString zip = sdkZip(QStringLiteral("offer"));
        RunnerSpec made = larp;
        made.streamline = pinFor(zip);
        QVERIFY(Streamline::shouldOffer(made, exe, Streamline::kNvidiaVendorId, {}, streamline));
        QString error;
        QVERIFY2(Streamline::unpack(zip, made.streamline, Streamline::folderFor(exe), &error, alwaysSigned), qPrintable(error));
        QVERIFY(!Streamline::shouldOffer(made, exe, Streamline::kNvidiaVendorId, {}, streamline));
        // a newer pin is offered again
        RunnerSpec newer = made;
        newer.streamline.version = QStringLiteral("v9.9.9");
        QVERIFY(Streamline::shouldOffer(newer, exe, Streamline::kNvidiaVendorId, {}, streamline));
    }

    void unpacksOnlyTheProductionDllsAndTheLicence_data()
    {
        QTest::addColumn<QString>("wrapper");
        QTest::newRow("at the zip's root") << QString();
        QTest::newRow("under one folder") << QStringLiteral("streamline-sdk-v2.14.16");
    }

    void unpacksOnlyTheProductionDllsAndTheLicence()
    {
        QFETCH(QString, wrapper);
        const QString zip = sdkZip(QStringLiteral("unpack-%1").arg(wrapper.isEmpty() ? QStringLiteral("root") : QStringLiteral("wrapped")), wrapper);
        const QString folder = m_dir.filePath(QStringLiteral("unpack-%1/bin/streamline").arg(QTest::currentDataTag()).replace(QLatin1Char(' '), QLatin1Char('-')));
        const RunnerSpec::StreamlinePin pin = pinFor(zip);
        QString signedOne;
        QString error;
        QVERIFY2(Streamline::unpack(zip, pin, folder, &error,
                                    [&](const QString& dll, QString*) {
                                        signedOne = dll;
                                        return true;
                                    }),
                 qPrintable(error));
        QCOMPARE(QFileInfo(signedOne).fileName(), QStringLiteral("sl.interposer.dll"));
        QStringList expected = kDlls;
        expected << QStringLiteral("LICENSE.txt") << QStringLiteral("reflex.license.txt") << QStringLiteral("streamline.json");
        expected.sort(Qt::CaseInsensitive);
        QStringList present = QDir(folder).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
        present.sort(Qt::CaseInsensitive);
        QCOMPARE(present, expected);
        for (const QString& dll : kDlls)
            QCOMPARE(readAll(QDir(folder).filePath(dll)), QByteArray("production " + dll.toUtf8()));
        QCOMPARE(readAll(QDir(folder).filePath(QStringLiteral("LICENSE.txt"))), QByteArray("MIT License\nCopyright (c) NVIDIA\n"));
        QCOMPARE(readAll(QDir(folder).filePath(QStringLiteral("reflex.license.txt"))), QByteArray("reflex licence"));
        QVERIFY(!QFileInfo::exists(folder + QStringLiteral(".part")));
        QVERIFY(Streamline::installed(pin, folder));
        // the record names the pin and each file's SHA-256
        const QJsonObject record = QJsonDocument::fromJson(readAll(Streamline::recordPath(folder))).object();
        QCOMPARE(record.value(QStringLiteral("version")).toString(), pin.version);
        QCOMPARE(record.value(QStringLiteral("sha256")).toString(), pin.sha256);
        QCOMPARE(record.value(QStringLiteral("files")).toObject().value(QStringLiteral("sl.pcl.dll")).toString(), sha256("production sl.pcl.dll"));
        // the zip is only read
        QVERIFY(QFileInfo::exists(zip));
    }

    void aMissingFileOrABadSignatureLeavesWhatWasThere_data()
    {
        QTest::addColumn<QString>("leaveOut");
        QTest::addColumn<bool>("signedOk");
        QTest::newRow("no sl.pcl.dll") << QStringLiteral("sl.pcl.dll") << true;
        QTest::newRow("no licence") << QStringLiteral("license.txt") << true;
        QTest::newRow("not signed by NVIDIA") << QString() << false;
    }

    void aMissingFileOrABadSignatureLeavesWhatWasThere()
    {
        QFETCH(QString, leaveOut);
        QFETCH(bool, signedOk);
        const QString folder = m_dir.filePath(QStringLiteral("bad-%1/streamline").arg(QTest::currentDataTag()).replace(QLatin1Char(' '), QLatin1Char('-')));
        put(QDir(folder).filePath(QStringLiteral("sl.interposer.dll")), "what was there");
        const QString zip = sdkZip(QStringLiteral("bad"), QString(), leaveOut.isEmpty() ? QStringList() : QStringList{leaveOut});
        QString error;
        QVERIFY(!Streamline::unpack(zip, pinFor(zip), folder, &error, [&](const QString&, QString* why) {
            *why = QStringLiteral("unsigned");
            return signedOk;
        }));
        QVERIFY(!error.isEmpty());
        if (!signedOk)
            QCOMPARE(error, QStringLiteral("unsigned"));
        QCOMPARE(readAll(QDir(folder).filePath(QStringLiteral("sl.interposer.dll"))), QByteArray("what was there"));
        QCOMPARE(QDir(folder).entryList(QDir::Files).size(), 1);
        QVERIFY(!QFileInfo::exists(folder + QStringLiteral(".part")));
        QVERIFY(!QFileInfo::exists(folder + QStringLiteral(".old")));
    }

    void notAZipIsRefused()
    {
        const QString zip = m_dir.filePath(QStringLiteral("notazip.zip"));
        put(zip, "this is not a zip");
        const QString folder = m_dir.filePath(QStringLiteral("notazip/streamline"));
        QString error;
        QVERIFY(!Streamline::unpack(zip, pinFor(zip), folder, &error, alwaysSigned));
        QVERIFY(!error.isEmpty());
        QVERIFY(!QFileInfo::exists(folder));
    }

    void aNewerPinReplacesTheOldCopy()
    {
        const QString folder = m_dir.filePath(QStringLiteral("replace/streamline"));
        const QString zip = sdkZip(QStringLiteral("replace"));
        RunnerSpec::StreamlinePin pin = pinFor(zip);
        QString error;
        put(QDir(folder).filePath(QStringLiteral("sl.old.dll")), "an older SDK's plugin");
        QVERIFY2(Streamline::unpack(zip, pin, folder, &error, alwaysSigned), qPrintable(error));
        QVERIFY(!QFileInfo::exists(QDir(folder).filePath(QStringLiteral("sl.old.dll"))));
        QVERIFY(!QFileInfo::exists(folder + QStringLiteral(".old")));
        QVERIFY(Streamline::installed(pin, folder));
        // a damaged file is not "installed"
        put(QDir(folder).filePath(QStringLiteral("sl.common.dll")), QByteArray());
        QVERIFY(!Streamline::installed(pin, folder));
    }

    void theDownloadIsCheckedUnpackedAndDeleted_data()
    {
        QTest::addColumn<QString>("tamper"); // "", "sha256", "size", "missing"
        QTest::addColumn<bool>("ok");
        QTest::newRow("the pinned zip") << QString() << true;
        QTest::newRow("another SHA-256") << QStringLiteral("sha256") << false;
        QTest::newRow("larger than pinned") << QStringLiteral("size") << false;
        QTest::newRow("not there") << QStringLiteral("missing") << false;
    }

    void theDownloadIsCheckedUnpackedAndDeleted()
    {
        QFETCH(QString, tamper);
        QFETCH(bool, ok);
        const QString zip = sdkZip(QStringLiteral("download"));
        RunnerSpec::StreamlinePin pin = pinFor(zip);
        if (tamper == QLatin1String("sha256"))
            pin.sha256 = QString(64, QLatin1Char('0'));
        else if (tamper == QLatin1String("size"))
            pin.size -= 10;
        else if (tamper == QLatin1String("missing"))
            pin.url = QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("nowhere.zip"))).toString();
        const QString tag = QString::fromLatin1(QTest::currentDataTag()).replace(QLatin1Char(' '), QLatin1Char('-'));
        const QString folder = m_dir.filePath(QStringLiteral("dl-%1/Larp/bin/streamline").arg(tag));
        const QString downloads = m_dir.filePath(QStringLiteral("dl-%1/downloads").arg(tag));
        StreamlineInstall install(pin, folder, downloads);
        install.setSignatureCheck(alwaysSigned);
        QSignalSpy done(&install, &StreamlineInstall::finished);
        install.start();
        QVERIFY(done.wait(20000));
        QCOMPARE(done.first().at(0).toBool(), ok);
        QCOMPARE(done.first().at(1).toString().isEmpty(), ok);
        QCOMPARE(Streamline::installed(pin, folder), ok);
        if (!ok)
            QVERIFY(!QFileInfo::exists(folder));
        // the 263 MB zip is never left behind
        QVERIFY(!QFileInfo::exists(install.zipPath()));
        QCOMPARE(QDir(downloads).entryList(QDir::Files).size(), 0);
    }

    void theFolderFollowsLarpIntoANewCopy()
    {
        const QString oldExe = m_dir.filePath(QStringLiteral("carry/app.old/Larp/bin/larp.exe"));
        const QString newExe = m_dir.filePath(QStringLiteral("carry/app/Larp/bin/larp.exe"));
        put(oldExe, "old");
        put(newExe, "new");
        put(QDir(Streamline::folderFor(oldExe)).filePath(QStringLiteral("sl.interposer.dll")), "streamline");
        put(QDir(Streamline::folderFor(oldExe)).filePath(QStringLiteral("streamline.json")), "{}");
        QString error;
        QVERIFY2(Streamline::carry(oldExe, newExe, &error), qPrintable(error));
        QCOMPARE(readAll(QDir(Streamline::folderFor(newExe)).filePath(QStringLiteral("sl.interposer.dll"))), QByteArray("streamline"));
        // copied, never moved: the kept copy still has its own
        QCOMPARE(readAll(QDir(Streamline::folderFor(oldExe)).filePath(QStringLiteral("sl.interposer.dll"))), QByteArray("streamline"));
        // a new copy that already has one keeps it
        put(QDir(Streamline::folderFor(oldExe)).filePath(QStringLiteral("sl.interposer.dll")), "older");
        QVERIFY(Streamline::carry(oldExe, newExe, &error));
        QCOMPARE(readAll(QDir(Streamline::folderFor(newExe)).filePath(QStringLiteral("sl.interposer.dll"))), QByteArray("streamline"));
        // nothing to carry is no failure
        QVERIFY(Streamline::carry(m_dir.filePath(QStringLiteral("carry/none/larp.exe")), newExe, &error));
    }

#ifdef Q_OS_WIN
    void anUnsignedDllIsNotNvidias()
    {
        const QString dll = m_dir.filePath(QStringLiteral("unsigned.dll"));
        put(dll, "MZ not really a program");
        QString why;
        QVERIFY(!Streamline::signedByNvidia(dll, &why));
        QVERIFY(!why.isEmpty());
    }
#endif
};

QTEST_GUILESS_MAIN(TestStreamline)
#include "tst_streamline.moc"
