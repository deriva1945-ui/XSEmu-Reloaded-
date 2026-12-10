// XSEmu Reloaded: the AlicuecanoV6 mod menu updates apart from the launcher (ModMenuUpdate). Versions
// compare as numbers, the old date-stamped ones older than any 1.x; an offer comes from a release whose
// manifest names a newer version; an install checks the zip's SHA-256 and every file of the package before
// it swaps the package in, keeps the one it replaced, and leaves everything as it was when any step fails.
// No network: the release list, the manifests and the "zip" (a file naming a folder to copy) are made up.
#include "ModMenu.h"
#include "ModMenuUpdate.h"
#include "Release.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <memory>

namespace {

void write(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(data);
}

QByteArray read(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString sha(const QByteArray& data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

void makePackage(const QString& dir, const QString& version, const QByteArray& asi)
{
    const QMap<QString, QByteArray> files{{QStringLiteral("xinput1_4.dll"), "MZ proxy"},
                                          {QStringLiteral("shvi/plugins/alicuecanov6.asi"), asi}};
    QJsonArray list;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        write(QDir(dir).filePath(it.key()), it.value());
        list.append(QJsonObject{{QStringLiteral("ruta"), it.key()},
                                {QStringLiteral("bytes"), qint64(it.value().size())},
                                {QStringLiteral("sha256"), sha(it.value())}});
    }
    const QJsonObject o{{QStringLiteral("nombre"), QStringLiteral("AlicuecanoV6")},
                        {QStringLiteral("version"), version},
                        {QStringLiteral("archivos"), list}};
    write(QDir(dir).filePath(QStringLiteral("paquete.json")), QJsonDocument(o).toJson());
}

// the fake zip names the folder its "contents" are copied from
bool fakeUnzip(const QString& zip, const QString& dir, QString* error)
{
    const QString from = QString::fromUtf8(read(zip));
    if (!QFileInfo(from).isDir()) {
        *error = QStringLiteral("not a zip");
        return false;
    }
    QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString to = QDir(dir).filePath(QDir(from).relativeFilePath(file));
        QDir().mkpath(QFileInfo(to).absolutePath());
        if (!QFile::copy(file, to))
            return false;
    }
    return true;
}

QString installedVersion(const QString& dir)
{
    ModMenu::Package p;
    return ModMenu::readPackage(dir, &p, nullptr) ? p.version : QString();
}

QJsonObject release(const QString& tag, const QString& manifestUrl, const QString& zipName, bool prerelease = false)
{
    QJsonArray assets;
    assets.append(QJsonObject{{QStringLiteral("name"), QString::fromLatin1(ModMenuUpdate::kManifestAsset)},
                              {QStringLiteral("browser_download_url"), manifestUrl}});
    assets.append(QJsonObject{{QStringLiteral("name"), zipName},
                              {QStringLiteral("browser_download_url"), QStringLiteral("https://example.invalid/") + zipName}});
    return {{QStringLiteral("tag_name"), tag}, {QStringLiteral("prerelease"), prerelease}, {QStringLiteral("assets"), assets}};
}

QByteArray manifest(const QString& version)
{
    return QJsonDocument(QJsonObject{{QStringLiteral("esquema"), 1},
                                     {QStringLiteral("nombre"), QStringLiteral("AlicuecanoV6")},
                                     {QStringLiteral("version"), version},
                                     {QStringLiteral("zip"), QStringLiteral("AlicuecanoV6-%1.zip").arg(version)},
                                     {QStringLiteral("bytes"), 10},
                                     {QStringLiteral("sha256"), QString(64, QLatin1Char('a'))}})
        .toJson();
}

} // namespace

class TestModMenuUpdate : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_tmp;
    QString m_target;

    // a "zip" of a package of version, and its SHA-256
    QPair<QString, QString> zipOf(const QString& version, const QByteArray& asi = "asi")
    {
        const QString source = m_tmp->filePath(QStringLiteral("src/") + version);
        makePackage(source, version, asi);
        const QString zip = m_tmp->filePath(QStringLiteral("AlicuecanoV6-%1.zip").arg(version));
        write(zip, source.toUtf8());
        return {zip, sha(source.toUtf8())};
    }

private slots:
    void init()
    {
        m_tmp = std::make_unique<QTemporaryDir>();
        QVERIFY(m_tmp->isValid());
        m_target = m_tmp->filePath(QStringLiteral("data/mods/paquetes/AlicuecanoV6"));
    }
    void cleanup() { m_tmp.reset(); }

    void versionsCompareAsNumbers()
    {
        QVERIFY(ModMenuUpdate::compareVersions(QStringLiteral("1.0.1"), QStringLiteral("1.0.0")) > 0);
        QVERIFY(ModMenuUpdate::compareVersions(QStringLiteral("1.10.0"), QStringLiteral("1.9.3")) > 0);
        QCOMPARE(ModMenuUpdate::compareVersions(QStringLiteral("v1.2.0"), QStringLiteral("1.2.0")), 0);
        QVERIFY(ModMenuUpdate::compareVersions(QStringLiteral("1.0.0"), QStringLiteral("2026.12.10.2149")) > 0);
        QVERIFY(ModMenuUpdate::compareVersions(QStringLiteral("2026.12.10.2149"), QStringLiteral("2026.12.08.1400")) > 0);
        QVERIFY(ModMenuUpdate::compareVersions(QStringLiteral("1.0.0"), QString()) > 0);
        QVERIFY(ModMenuUpdate::compareVersions(QStringLiteral("1.1.0-pre.1"), QStringLiteral("1.1.0")) < 0);
    }

    void theRepositoryPlaceholderIsNone()
    {
        qputenv("XSEMU_MODMENU_REPOSITORY", "OWNER/alicuecanov6-menu");
        QVERIFY(ModMenuUpdate::repository().isEmpty());
        QVERIFY(ModMenuUpdate::apiReleases().isEmpty());
        qputenv("XSEMU_MODMENU_REPOSITORY", "someone/alicuecanov6-menu");
        QCOMPARE(ModMenuUpdate::repository(), QStringLiteral("someone/alicuecanov6-menu"));
        QCOMPARE(ModMenuUpdate::apiReleases(), QStringLiteral("https://api.github.com/repos/someone/alicuecanov6-menu/releases?per_page=20"));
        qunsetenv("XSEMU_MODMENU_REPOSITORY");
    }

    void theOfferIsTheNewestNewerRelease()
    {
        QJsonArray list;
        list.append(release(QStringLiteral("v1.2.0-pre.1"), QStringLiteral("https://m/pre"), QStringLiteral("AlicuecanoV6-1.2.0-pre.1.zip"), true));
        list.append(release(QStringLiteral("v1.1.0"), QStringLiteral("https://m/110"), QStringLiteral("AlicuecanoV6-1.1.0.zip")));
        list.append(release(QStringLiteral("v1.0.0"), QStringLiteral("https://m/100"), QStringLiteral("AlicuecanoV6-1.0.0.zip")));
        const QByteArray releases = QJsonDocument(list).toJson();
        QStringList asked;
        const ModMenuUpdate::Fetch fetch = [&asked](const QUrl& url, QString*, int) {
            asked << url.toString();
            if (url.path() == QLatin1String("/pre"))
                return manifest(QStringLiteral("1.2.0-pre.1"));
            if (url.path() == QLatin1String("/110"))
                return manifest(QStringLiteral("1.1.0"));
            return manifest(QStringLiteral("1.0.0"));
        };
        ModMenuUpdate::Offer offer;
        QString error;
        QVERIFY2(ModMenuUpdate::findOffer(releases, QStringLiteral("1.0.0"), false, fetch, &offer, &error), qPrintable(error));
        QVERIFY(offer.valid());
        QCOMPARE(offer.version, QStringLiteral("1.1.0"));
        QCOMPARE(offer.zipUrl, QStringLiteral("https://example.invalid/AlicuecanoV6-1.1.0.zip"));
        QVERIFY(!asked.contains(QStringLiteral("https://m/pre"))); // a pre-release is not even read
        // with pre-releases, the pre-release is newer
        QVERIFY(ModMenuUpdate::findOffer(releases, QStringLiteral("1.0.0"), true, fetch, &offer, &error));
        QCOMPARE(offer.version, QStringLiteral("1.2.0-pre.1"));
        // up to date: no offer, no error
        QVERIFY(ModMenuUpdate::findOffer(releases, QStringLiteral("1.1.0"), false, fetch, &offer, &error));
        QVERIFY(!offer.valid());
        // the date-stamped package before 1.0.0 takes any release
        QVERIFY(ModMenuUpdate::findOffer(releases, QStringLiteral("2026.12.10.2149"), false, fetch, &offer, &error));
        QCOMPARE(offer.version, QStringLiteral("1.1.0"));
        // not a list
        QVERIFY(!ModMenuUpdate::findOffer("{}", QStringLiteral("1.0.0"), false, fetch, &offer, &error));
        QVERIFY(!error.isEmpty());
    }

    void installSwapsInAndKeepsTheEarlier()
    {
        const auto first = zipOf(QStringLiteral("1.0.0"), "asi 1.0.0");
        QString error;
        QVERIFY2(ModMenuUpdate::installZip(first.first, first.second, QStringLiteral("1.0.0"), m_target, &error, fakeUnzip), qPrintable(error));
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.0.0"));
        QVERIFY(ModMenuUpdate::previousVersion(m_target).isEmpty());

        const auto second = zipOf(QStringLiteral("1.1.0"), "asi 1.1.0");
        QVERIFY2(ModMenuUpdate::installZip(second.first, second.second, QStringLiteral("1.1.0"), m_target, &error, fakeUnzip), qPrintable(error));
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.1.0"));
        QCOMPARE(read(m_target + QStringLiteral("/shvi/plugins/alicuecanov6.asi")), QByteArray("asi 1.1.0"));
        QCOMPARE(ModMenuUpdate::previousVersion(m_target), QStringLiteral("1.0.0"));
        QVERIFY(!QFileInfo::exists(m_target + QStringLiteral(".nuevo")));

        // back to the earlier one, and forward again
        QVERIFY2(ModMenuUpdate::restorePrevious(m_target, &error), qPrintable(error));
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.0.0"));
        QCOMPARE(ModMenuUpdate::previousVersion(m_target), QStringLiteral("1.1.0"));
        QVERIFY(ModMenuUpdate::restorePrevious(m_target, &error));
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.1.0"));
    }

    void aBadDownloadChangesNothing()
    {
        const auto good = zipOf(QStringLiteral("1.0.0"));
        QString error;
        QVERIFY(ModMenuUpdate::installZip(good.first, good.second, QStringLiteral("1.0.0"), m_target, &error, fakeUnzip));

        // the SHA-256 does not match
        const auto next = zipOf(QStringLiteral("1.1.0"));
        QVERIFY(!ModMenuUpdate::installZip(next.first, QString(64, QLatin1Char('0')), QStringLiteral("1.1.0"), m_target, &error, fakeUnzip));
        QVERIFY(!error.isEmpty());
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.0.0"));

        // the package names another version than the manifest
        QVERIFY(!ModMenuUpdate::installZip(next.first, next.second, QStringLiteral("1.2.0"), m_target, &error, fakeUnzip));
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.0.0"));

        // a file does not match paquete.json
        const QString source = QString::fromUtf8(read(next.first));
        write(source + QStringLiteral("/shvi/plugins/alicuecanov6.asi"), "tampered");
        QVERIFY(!ModMenuUpdate::installZip(next.first, next.second, QStringLiteral("1.1.0"), m_target, &error, fakeUnzip));
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.0.0"));

        // the unzip fails
        write(next.first, "nowhere");
        QVERIFY(!ModMenuUpdate::installZip(next.first, sha("nowhere"), QStringLiteral("1.1.0"), m_target, &error, fakeUnzip));
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.0.0"));
        QVERIFY(!QFileInfo::exists(m_target + QStringLiteral(".nuevo")));
        QVERIFY(ModMenuUpdate::previousVersion(m_target).isEmpty());

        // nothing kept: nothing to go back to
        QVERIFY(!ModMenuUpdate::restorePrevious(m_target, &error));
        QCOMPARE(installedVersion(m_target), QStringLiteral("1.0.0"));
    }

    void theUpdateIsUsedWhileNewer()
    {
        // with XSEMU_MODMENU_PACKAGE (tests) that one is used as it is; without, bundledDir() takes the
        // update only while it is newer than what the launcher carries
        qputenv("XSEMU_MODMENU_PACKAGE", m_target.toUtf8());
        QCOMPARE(ModMenu::bundledDir(), m_target);
        qunsetenv("XSEMU_MODMENU_PACKAGE");
    }
};

QTEST_GUILESS_MAIN(TestModMenuUpdate)
#include "tst_modmenuupdate.moc"
