#include "SaveImport.h"
#include "SavePartidas.h"
#include "SaveZip.h"
#include "CopyVerify.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

using namespace Qt::StringLiterals;

namespace {

const QString kSlot = u"saves/0000000000000001/00000000-0000-0000-0000-000000000001/Player~333dc56ddffd8ea0/v10"_s;

bool put(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
}

QByteArray slurp(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QByteArray manifestBytes()
{
    QByteArray out;
    for (const auto& value : {u"Player"_s, u"Fictional checkpoint"_s, u"Save Game Header"_s, u"Save Game Data"_s}) {
        const QByteArray field = value.toUtf8();
        const auto length = qToLittleEndian(quint32(field.size()));
        out.append(reinterpret_cast<const char*>(&length), sizeof(length));
        out.append(field);
    }
    return out;
}

// A runner's <titleId> folder with one save and the two settings files.
QString makeTitle(const QString& root, const QString& runner)
{
    const QString title = root + u"/runners/"_s + runner + u"/data/1234ABCD"_s;
    put(title + u"/"_s + kSlot + u"/manifest"_s, manifestBytes());
    put(title + u"/"_s + kSlot + u"/0"_s, QByteArray::fromHex("ff01beefff"));
    put(title + u"/"_s + kSlot + u"/1"_s, QByteArray::fromHex("007f80ff"));
    put(title + u"/settings.ini"_s, "[picture]\nframe_rate = 60\n");
    put(title + u"/menu_style.ini"_s, "display_mode = borderless\n");
    return title;
}

QMap<QString, QByteArray> snapshot(const QString& dir)
{
    QMap<QString, QByteArray> out;
    QDirIterator it(dir, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        out.insert(QDir(dir).relativeFilePath(f), slurp(f) + QFileInfo(f).lastModified().toString(Qt::ISODateWithMs).toUtf8());
    }
    return out;
}

SavePartidas::Game game() { return {u"Game.Pkg"_s, u"1234ABCD"_s, u"Fictional game"_s}; }

}

class TestPartidas : public QObject {
    Q_OBJECT
private slots:
    void exportHasManifestAndNativeLayout();
    void exportHasNoAbsolutePathsOrUserName();
    void exportSettingsAreOptionalAndApart();
    void exportReadsSourcesOnly();
    void oldImportReadsTheNewExport();
    void openRejectsBadArchives_data();
    void openRejectsBadArchives();
    void suggestedNameHasTheExtension();
};

void TestPartidas::exportHasManifestAndNativeLayout()
{
    QTemporaryDir dir;
    const QString title = makeTitle(dir.path(), u"larp"_s);
    const QString zip = dir.filePath(u"out.xsemu-partidas"_s);
    QString error;
    int count = 0;
    QVERIFY2(SavePartidas::write(zip, game(), u"1.0"_s, {{u"larp"_s, u"larp"_s, u"victory"_s, title}}, false, &error, &count), qPrintable(error));
    QCOMPARE(count, 3);
    const QJsonObject m = QJsonDocument::fromJson(SaveZip::read(zip, u"manifest.json"_s)).object();
    QCOMPARE(m.value(u"schema"_s).toString(), u"xsemu-partidas"_s);
    QCOMPARE(m.value(u"version"_s).toInt(), 1);
    const QJsonArray files = m.value(u"runners"_s).toArray().first().toObject().value(u"files"_s).toArray();
    QCOMPARE(files.size(), 3);
    for (const QJsonValue& f : files) {
        const QString path = f.toObject().value(u"path"_s).toString();
        QVERIFY(path.startsWith(u"partidas/larp/1234ABCD/saves/"_s));
        QCOMPARE(f.toObject().value(u"sha256"_s).toString(), QString::fromLatin1(CopyVerify::sha256(title + u"/"_s + path.mid(u"partidas/larp/1234ABCD/"_s.size()))));
    }
}

void TestPartidas::exportHasNoAbsolutePathsOrUserName()
{
    QTemporaryDir dir;
    const QString title = makeTitle(dir.path(), u"larp"_s);
    const QString zip = dir.filePath(u"out.xsemu-partidas"_s);
    QString error;
    QVERIFY2(SavePartidas::write(zip, game(), u"1.0"_s, {{u"larp"_s, u"larp"_s, u"victory"_s, title}}, true, &error), qPrintable(error));
    const QString text = QString::fromUtf8(SaveZip::read(zip, u"manifest.json"_s));
    QVERIFY(!text.isEmpty());
    QVERIFY(!text.contains(dir.path()));
    QVERIFY(!text.contains(QDir::toNativeSeparators(dir.path())));
    QVERIFY(!text.contains(QDir::home().dirName(), Qt::CaseInsensitive) || QDir::home().dirName().size() < 4);
    QVERIFY(!text.contains(u"\\"_s.repeated(2)));
    QVERIFY(!text.contains(u"C:"_s));
}

void TestPartidas::exportSettingsAreOptionalAndApart()
{
    QTemporaryDir dir;
    const QString title = makeTitle(dir.path(), u"larp"_s);
    QString error;
    const QList<SavePartidas::Source> src{{u"larp"_s, u"larp"_s, u"victory"_s, title}};
    QVERIFY2(SavePartidas::write(dir.filePath(u"a.xsemu-partidas"_s), game(), u"1.0"_s, src, false, &error), qPrintable(error));
    QVERIFY2(SavePartidas::write(dir.filePath(u"b.xsemu-partidas"_s), game(), u"1.0"_s, src, true, &error), qPrintable(error));
    SavePartidas::Opened a, b;
    QVERIFY2(SavePartidas::open(dir.filePath(u"a.xsemu-partidas"_s), dir.filePath(u"ua"_s), &a, &error), qPrintable(error));
    QVERIFY2(SavePartidas::open(dir.filePath(u"b.xsemu-partidas"_s), dir.filePath(u"ub"_s), &b, &error), qPrintable(error));
    QVERIFY(!a.includesSettings);
    QVERIFY(a.runners.first().settings.isEmpty());
    QVERIFY(!QFileInfo::exists(dir.filePath(u"ua/ajustes"_s)));
    QVERIFY(b.includesSettings);
    QCOMPARE(slurp(b.runners.first().settings + u"/settings.ini"_s), QByteArray("[picture]\nframe_rate = 60\n"));
    // the settings are not inside the saves folder
    QVERIFY(!QFileInfo::exists(b.runners.first().saves + u"/settings.ini"_s));
}

void TestPartidas::exportReadsSourcesOnly()
{
    QTemporaryDir dir;
    const QString a = makeTitle(dir.path(), u"larp"_s);
    const QString b = makeTitle(dir.path(), u"vodka"_s);
    const auto before = snapshot(dir.path() + u"/runners"_s);
    QString error;
    QVERIFY2(SavePartidas::write(dir.filePath(u"out/x.xsemu-partidas"_s), game(), u"1.0"_s,
                                 {{u"larp"_s, u"larp"_s, u"victory"_s, a}, {u"vodka"_s, u"VODKA"_s, u"victory"_s, b}}, true, &error),
             qPrintable(error));
    SavePartidas::Opened o;
    QVERIFY2(SavePartidas::open(dir.filePath(u"out/x.xsemu-partidas"_s), dir.filePath(u"unpacked"_s), &o, &error), qPrintable(error));
    QCOMPARE(o.runners.size(), 2);
    QCOMPARE(snapshot(dir.path() + u"/runners"_s), before);
}

void TestPartidas::oldImportReadsTheNewExport()
{
    QTemporaryDir dir;
    const QString title = makeTitle(dir.path(), u"larp"_s);
    QString error;
    QVERIFY2(SavePartidas::write(dir.filePath(u"x.xsemu-partidas"_s), game(), u"1.0"_s, {{u"larp"_s, u"larp"_s, u"victory"_s, title}}, false, &error),
             qPrintable(error));
    SavePartidas::Opened o;
    QVERIFY2(SavePartidas::open(dir.filePath(u"x.xsemu-partidas"_s), dir.filePath(u"unpacked"_s), &o, &error), qPrintable(error));
    const auto saves = SaveImport::read(o.runners.first().saves, {}, &error);
    QVERIFY2(saves, qPrintable(error));
    QCOMPARE(saves->size(), 1);
    QCOMPARE(saves->first().name, u"Player"_s);
}

void TestPartidas::openRejectsBadArchives_data()
{
    QTest::addColumn<QString>("kind");
    for (const char* k : {"hash", "unlisted", "traversal", "hugeManifest", "truncated", "notManifest", "badPath", "emptyRunners"})
        QTest::newRow(k) << QString::fromLatin1(k);
}

void TestPartidas::openRejectsBadArchives()
{
    QFETCH(QString, kind);
    QTemporaryDir dir;
    const QString src = dir.filePath(u"src"_s);
    const QString file = u"partidas/larp/1234ABCD/saves/a/b/c.bin"_s;
    put(src + u"/c.bin"_s, "payload");
    put(src + u"/extra.bin"_s, "not in the manifest");
    const QByteArray sha = CopyVerify::sha256(src + u"/c.bin"_s);
    const auto manifest = [&](const QString& path, const QString& hash, bool runner = true) {
        QJsonObject f{{u"path"_s, path}, {u"bytes"_s, 7}, {u"sha256"_s, hash}};
        QJsonObject r{{u"runner"_s, u"larp"_s}, {u"origen"_s, u"larp"_s}, {u"format"_s, u"victory"_s}, {u"files"_s, QJsonArray{f}}};
        return QJsonDocument(QJsonObject{{u"schema"_s, u"xsemu-partidas"_s},
                                         {u"version"_s, 1},
                                         {u"game"_s, QJsonObject{{u"titleId"_s, u"1234ABCD"_s}}},
                                         {u"runners"_s, runner ? QJsonArray{r} : QJsonArray{}}}).toJson();
    };
    QByteArray m = manifest(file, QString::fromLatin1(sha));
    QList<SaveZip::File> files{{file, src + u"/c.bin"_s}};
    if (kind == u"hash"_s)
        m = manifest(file, u"00"_s.repeated(32));
    else if (kind == u"unlisted"_s)
        files << SaveZip::File{u"partidas/larp/1234ABCD/saves/a/extra.bin"_s, src + u"/extra.bin"_s};
    else if (kind == u"traversal"_s || kind == u"badPath"_s) {
        const QString p = kind == u"traversal"_s ? u"partidas/larp/1234ABCD/saves/../../x.bin"_s : u"partidas/larp/1234ABCD/saves\\a.bin"_s;
        m = manifest(p, QString::fromLatin1(sha));
        files = {{p, src + u"/c.bin"_s}};
    } else if (kind == u"hugeManifest"_s)
        m = QByteArray(9 * 1024 * 1024, ' ') + m;
    else if (kind == u"notManifest"_s)
        m = "this is not json";
    else if (kind == u"emptyRunners"_s)
        m = manifest(file, QString::fromLatin1(sha), false);
    put(src + u"/manifest.json"_s, m);
    files.prepend({u"manifest.json"_s, src + u"/manifest.json"_s});
    const QString zip = dir.filePath(u"bad.xsemu-partidas"_s);
    QString error;
    if (!SaveZip::write(zip, files, &error)) {
        // the writer itself refuses it: nothing to open
        QVERIFY(!QFileInfo::exists(zip));
        return;
    }
    if (kind == u"truncated"_s) {
        QByteArray bytes = slurp(zip);
        QVERIFY(put(zip, bytes.left(bytes.size() / 2)));
    }
    const QStringList before = QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
    SavePartidas::Opened o;
    QVERIFY(!SavePartidas::open(zip, dir.filePath(u"unpacked"_s), &o, &error));
    QVERIFY(!error.isEmpty());
    // nothing written outside the scratch folder
    QStringList after = QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
    after.removeAll(u"unpacked"_s);
    QCOMPARE(after, before);
    QVERIFY(!QFileInfo::exists(dir.filePath(u"x.bin"_s)));
}

void TestPartidas::suggestedNameHasTheExtension()
{
    const QString n = SavePartidas::suggestedName(u"Fictional: game?"_s, QDateTime(QDate(2026, 12, 18), QTime(9, 5)));
    QVERIFY(n.endsWith(u".xsemu-partidas"_s));
    QVERIFY(n.contains(u" - partidas - 2026-12-18 09-05"_s));
    QVERIFY(!n.contains(u'?') && !n.contains(u':'));
}

QTEST_GUILESS_MAIN(TestPartidas)
#include "tst_partidas.moc"
