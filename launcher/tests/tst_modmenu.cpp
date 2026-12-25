// The AlicuecanoV6 mod menu beside larp.exe (ModMenu): reading and checking its package, install, update,
// remove, an install by hand without the launcher's record, and another program's xinput1_4.dll, which
// is kept as xinput1_4.dll.bak and comes back on remove. Every package here is made up in a temporary folder.
#include "ModMenu.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

namespace {

void write(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(data);
}

QByteArray read(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// A package folder with these files and a paquete.json listing them (with a UTF-8 BOM, as PowerShell writes it).
void makePackage(const QString& dir, const QString& version, const QMap<QString, QByteArray>& files)
{
    QJsonArray list;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        write(QDir(dir).filePath(it.key()), it.value());
        list.append(QJsonObject{{QStringLiteral("ruta"), it.key()},
                                {QStringLiteral("bytes"), qint64(it.value().size())},
                                {QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(it.value(), QCryptographicHash::Sha256).toHex())}});
    }
    const QJsonObject o{{QStringLiteral("nombre"), QStringLiteral("AlicuecanoV6")},
                        {QStringLiteral("version"), version},
                        {QStringLiteral("licencia"), QStringLiteral("GPL-3.0-or-later")},
                        {QStringLiteral("archivos"), list}};
    write(QDir(dir).filePath(QStringLiteral("paquete.json")), QByteArray("\xEF\xBB\xBF") + QJsonDocument(o).toJson());
}

const QByteArray kProxyV1 = QByteArray("MZ proxy v1 loads shvi\\shvi_core.dll");
const QByteArray kProxyV2 = QByteArray("MZ proxy v2 loads shvi\\SHVI_CORE.DLL");
const QByteArray kOther = QByteArray("MZ another program's xinput");

QMap<QString, QByteArray> v1Files()
{
    return {{QStringLiteral("xinput1_4.dll"), kProxyV1},
            {QStringLiteral("shvi/shvi_core.dll"), "core v1"},
            {QStringLiteral("shvi/plugins/alicuecanov6.asi"), "asi v1"},
            {QStringLiteral("shvi/alicuecanov6/idiomas/en.txt"), "en v1"},
            {QStringLiteral("shvi/alicuecanov6/idiomas/old.txt"), "dropped in v2"},
            {QStringLiteral("licencias/scripthook-vi/LICENSE"), "GPL"}};
}

QMap<QString, QByteArray> v2Files()
{
    QMap<QString, QByteArray> f = v1Files();
    f.remove(QStringLiteral("shvi/alicuecanov6/idiomas/old.txt"));
    f[QStringLiteral("xinput1_4.dll")] = kProxyV2;
    f[QStringLiteral("shvi/plugins/alicuecanov6.asi")] = "asi v2";
    f[QStringLiteral("shvi/alicuecanov6/idiomas/ja.txt")] = "ja v2";
    return f;
}

} // namespace

class TestModMenu : public QObject {
    Q_OBJECT

private slots:
    void readsAndVerifiesThePackage()
    {
        QTemporaryDir tmp;
        makePackage(tmp.filePath(QStringLiteral("pkg")), QStringLiteral("1"), v1Files());
        ModMenu::Package p;
        QString error;
        QVERIFY2(ModMenu::readPackage(tmp.filePath(QStringLiteral("pkg")), &p, &error), qPrintable(error));
        QCOMPARE(p.version, QStringLiteral("1"));
        QCOMPARE(p.files.size(), 6);
        QVERIFY2(ModMenu::verifyPackage(p, &error), qPrintable(error));

        // a changed file fails the SHA-256 check, and install refuses before touching the folder
        write(tmp.filePath(QStringLiteral("pkg/shvi/shvi_core.dll")), "core tampered");
        QVERIFY(!ModMenu::verifyPackage(p, &error));
        QVERIFY(error.contains(QStringLiteral("shvi/shvi_core.dll")));
        QDir().mkpath(tmp.filePath(QStringLiteral("bin")));
        QVERIFY(!ModMenu::install(p, tmp.filePath(QStringLiteral("bin")), &error));
        QVERIFY(QDir(tmp.filePath(QStringLiteral("bin"))).isEmpty());
    }

    void refusesPathsOutsideThePackage()
    {
        QTemporaryDir tmp;
        makePackage(tmp.path(), QStringLiteral("1"), {{QStringLiteral("../evil.dll"), "x"}});
        ModMenu::Package p;
        QString error;
        QVERIFY(!ModMenu::readPackage(tmp.path(), &p, &error));
        QVERIFY(!error.isEmpty());
    }

    void installsUpdatesAndRemoves()
    {
        QTemporaryDir tmp;
        const QString bin = tmp.filePath(QStringLiteral("bin"));
        QDir().mkpath(bin);
        write(QDir(bin).filePath(QStringLiteral("larp.exe")), "runner");
        write(QDir(bin).filePath(QStringLiteral("shvi/alicuecanov6/ajustes.ini")), "the player's settings");
        makePackage(tmp.filePath(QStringLiteral("v1")), QStringLiteral("1"), v1Files());
        makePackage(tmp.filePath(QStringLiteral("v2")), QStringLiteral("2"), v2Files());
        ModMenu::Package p1, p2;
        QVERIFY(ModMenu::readPackage(tmp.filePath(QStringLiteral("v1")), &p1, nullptr));
        QVERIFY(ModMenu::readPackage(tmp.filePath(QStringLiteral("v2")), &p2, nullptr));

        QCOMPARE(ModMenu::status(bin, &p1).state, ModMenu::State::NotInstalled);

        QString error, note;
        QVERIFY2(ModMenu::install(p1, bin, &error, &note), qPrintable(error));
        QVERIFY(note.isEmpty());
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("xinput1_4.dll"))), kProxyV1);
        QVERIFY(QFileInfo::exists(QDir(bin).filePath(ModMenu::recordPath())));
        ModMenu::Status s = ModMenu::status(bin, &p1);
        QCOMPARE(s.state, ModMenu::State::Installed);
        QCOMPARE(s.version, QStringLiteral("1"));
        // against a newer bundled package, it is out of date
        QCOMPARE(ModMenu::status(bin, &p2).state, ModMenu::State::Outdated);

        // update: changed files swapped, the file v2 dropped is gone, the player's file stays, nothing staged left
        QVERIFY2(ModMenu::install(p2, bin, &error, &note), qPrintable(error));
        QCOMPARE(ModMenu::status(bin, &p2).state, ModMenu::State::Installed);
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("shvi/plugins/alicuecanov6.asi"))), QByteArray("asi v2"));
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("shvi/alicuecanov6/idiomas/old.txt"))));
        QVERIFY(QFileInfo::exists(QDir(bin).filePath(QStringLiteral("shvi/alicuecanov6/idiomas/ja.txt"))));
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("shvi/alicuecanov6/ajustes.ini"))), QByteArray("the player's settings"));
        QStringList leftovers;
        for (QDirIterator it(bin, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString f = it.next();
            if (f.endsWith(QLatin1String(".xsemu-new")) || f.endsWith(QLatin1String(".xsemu-old")))
                leftovers << f;
        }
        QVERIFY2(leftovers.isEmpty(), qPrintable(leftovers.join(QLatin1Char(' '))));

        // remove: only the listed files and the folders they leave empty; larp and the player's file stay
        QVERIFY2(ModMenu::remove(bin, &p2, &error, &note), qPrintable(error));
        QCOMPARE(ModMenu::status(bin, &p2).state, ModMenu::State::NotInstalled);
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("xinput1_4.dll"))));
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("shvi/shvi_core.dll"))));
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("shvi/plugins"))));
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("licencias"))));
        QVERIFY(QFileInfo::exists(QDir(bin).filePath(QStringLiteral("larp.exe"))));
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("shvi/alicuecanov6/ajustes.ini"))), QByteArray("the player's settings"));
        QVERIFY(!ModMenu::remove(bin, &p2, &error)); // nothing left to remove
    }

    void keepsAnotherXinputAndPutsItBack()
    {
        QTemporaryDir tmp;
        const QString bin = tmp.filePath(QStringLiteral("bin"));
        write(QDir(bin).filePath(QStringLiteral("xinput1_4.dll")), kOther);
        write(QDir(bin).filePath(QStringLiteral("xinput1_4.dll.bak")), "an older backup of someone else");
        makePackage(tmp.filePath(QStringLiteral("v1")), QStringLiteral("1"), v1Files());
        ModMenu::Package p;
        QVERIFY(ModMenu::readPackage(tmp.filePath(QStringLiteral("v1")), &p, nullptr));

        ModMenu::Status s = ModMenu::status(bin, &p);
        QCOMPARE(s.state, ModMenu::State::NotInstalled);
        QVERIFY(s.foreignXinput);

        QString error, note;
        QVERIFY2(ModMenu::install(p, bin, &error, &note), qPrintable(error));
        QVERIFY(note.contains(QStringLiteral("xinput1_4.dll.bak1")));
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("xinput1_4.dll.bak1"))), kOther);
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("xinput1_4.dll.bak"))), QByteArray("an older backup of someone else"));
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("xinput1_4.dll"))), kProxyV1);

        // an update keeps the record of what was set aside
        makePackage(tmp.filePath(QStringLiteral("v2")), QStringLiteral("2"), v2Files());
        ModMenu::Package p2;
        QVERIFY(ModMenu::readPackage(tmp.filePath(QStringLiteral("v2")), &p2, nullptr));
        QVERIFY2(ModMenu::install(p2, bin, &error, &note), qPrintable(error));
        QVERIFY(note.isEmpty());

        QVERIFY2(ModMenu::remove(bin, &p2, &error, &note), qPrintable(error));
        QVERIFY(!note.isEmpty());
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("xinput1_4.dll"))), kOther);
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("xinput1_4.dll.bak1"))));
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("xinput1_4.dll.bak"))), QByteArray("an older backup of someone else"));
    }

    // XSEmu Reloaded: a record that cannot be written leaves the runner's folder as it was
    void aRecordThatCannotBeWrittenPutsEverythingBack()
    {
        QTemporaryDir tmp;
        const QString bin = tmp.filePath(QStringLiteral("bin"));
        write(QDir(bin).filePath(QStringLiteral("xinput1_4.dll")), kOther);
        QVERIFY(QDir().mkpath(QDir(bin).filePath(ModMenu::recordPath()))); // a folder where the record goes
        makePackage(tmp.filePath(QStringLiteral("v1")), QStringLiteral("1"), v1Files());
        ModMenu::Package p;
        QVERIFY(ModMenu::readPackage(tmp.filePath(QStringLiteral("v1")), &p, nullptr));

        QString error, note;
        QVERIFY(!ModMenu::install(p, bin, &error, &note));
        QVERIFY(!error.isEmpty());
        QVERIFY(note.isEmpty());
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("xinput1_4.dll"))), kOther);
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("xinput1_4.dll.bak"))));
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("shvi/shvi_core.dll"))));
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("shvi/plugins/alicuecanov6.asi"))));
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("licencias/scripthook-vi/LICENSE"))));
        QDirIterator it(bin, QDir::Files, QDirIterator::Subdirectories);
        QStringList left;
        while (it.hasNext())
            left << QDir(bin).relativeFilePath(it.next());
        QCOMPARE(left, QStringList{QStringLiteral("xinput1_4.dll")});
    }

    void installedByHand()
    {
        QTemporaryDir tmp;
        const QString bin = tmp.filePath(QStringLiteral("bin"));
        makePackage(tmp.filePath(QStringLiteral("v1")), QStringLiteral("1"), v1Files());
        ModMenu::Package p;
        QVERIFY(ModMenu::readPackage(tmp.filePath(QStringLiteral("v1")), &p, nullptr));
        // the same files, copied by hand: no record
        const QMap<QString, QByteArray> files = v1Files();
        for (auto it = files.cbegin(); it != files.cend(); ++it)
            write(QDir(bin).filePath(it.key()), it.value());
        write(QDir(bin).filePath(QStringLiteral("shvi/trainer_original.asi.bak")), "the player's own backup");

        const ModMenu::Status s = ModMenu::status(bin, &p);
        QCOMPARE(s.state, ModMenu::State::Outdated);
        QVERIFY(s.byHand);
        QVERIFY(!s.foreignXinput);

        // updating takes it over without setting the proxy aside
        QString error, note;
        QVERIFY2(ModMenu::install(p, bin, &error, &note), qPrintable(error));
        QVERIFY(note.isEmpty());
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("xinput1_4.dll.bak"))));
        QCOMPARE(ModMenu::status(bin, &p).state, ModMenu::State::Installed);

        // and a removal with no record goes by the bundled list
        QFile::remove(QDir(bin).filePath(ModMenu::recordPath()));
        QVERIFY2(ModMenu::remove(bin, &p, &error, &note), qPrintable(error));
        QVERIFY(!QFileInfo::exists(QDir(bin).filePath(QStringLiteral("xinput1_4.dll"))));
        QCOMPARE(read(QDir(bin).filePath(QStringLiteral("shvi/trainer_original.asi.bak"))), QByteArray("the player's own backup"));
    }

    void appliesToVodkaAndIntelArc()
    {
        QVERIFY(ModMenu::appliesTo(QStringLiteral("vodka")));
        QVERIFY(ModMenu::appliesTo(QStringLiteral("larp-arc")));
        QVERIFY(ModMenu::appliesTo(QStringLiteral("vodka-continued")));
        QVERIFY(ModMenu::untestedOn(QStringLiteral("vodka-continued")));
        QVERIFY(!ModMenu::appliesTo(QStringLiteral("victory")));
        // only larp for Intel Arc has not been tried with the menu and says so; VODKA, confirmed by the
        // player, behaves as larp does
        QVERIFY(!ModMenu::untestedOn(QStringLiteral("vodka")));
        QVERIFY(ModMenu::untestedOn(QStringLiteral("larp-arc")));
        QVERIFY(!ModMenu::untestedOn(QStringLiteral("larp")));
        QVERIFY(!ModMenu::untestedOn(QStringLiteral("larp-amd")));
        QVERIFY(ModMenu::untestedNotice(QStringLiteral("larp-arc")).contains(QStringLiteral("larp-arc")));
    }

    void onlyLarpTakesIt()
    {
        QVERIFY(ModMenu::appliesTo(QStringLiteral("larp")));
        QVERIFY(ModMenu::appliesTo(QStringLiteral("larp-amd")));
        QVERIFY(!ModMenu::appliesTo(QStringLiteral("xsemu-core")));
    }
};

QTEST_GUILESS_MAIN(TestModMenu)
#include "tst_modmenu.moc"
