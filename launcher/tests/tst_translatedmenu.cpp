// XSEmu Reloaded: VODKA with its F10 menu in the player's language (TranslatedMenu.h): an option that is
// off by default, works with one version only and never touches the runner's own program.

#include "GameOverrides.h"
#include "AppSettings.h"
#include "Language.h"
#include "NvidiaProfile.h"
#include "Runner.h"
#include "TranslatedMenu.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

const QByteArray kOurs = "MZ vodka with a translated menu";
const QByteArray kOriginal = "MZ vodka";
const QHash<QString, bool> kOn{{QStringLiteral("translatedMenu"), true}};

void write(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

QByteArray read(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

const RunnerSpec& vodka() { return *Runners::find(QStringLiteral("vodka")); }

}

class TestTranslatedMenu : public QObject {
    Q_OBJECT
    std::unique_ptr<QTemporaryDir> m_tmp;
    QString m_app;     // the runner's folder
    QString m_exe;     // its own program
    QString m_ours;    // ours, beside it
    QString m_package;

    void carry(const QByteArray& sha = QCryptographicHash::hash(kOurs, QCryptographicHash::Sha256).toHex())
    {
        write(m_package + QStringLiteral("/vodka-f10.exe"), kOurs);
        write(m_package + QStringLiteral("/paquete.json"),
              QJsonDocument(QJsonObject{{QStringLiteral("runner"), QStringLiteral("vodka")},
                                        {QStringLiteral("version"), QStringLiteral("v0.9.2")},
                                        {QStringLiteral("bytes"), int(kOurs.size())},
                                        {QStringLiteral("sha256"), QString::fromLatin1(sha)}}).toJson());
    }

private slots:
    void init()
    {
        QStandardPaths::setTestModeEnabled(true);
        m_tmp = std::make_unique<QTemporaryDir>();
        qputenv("XSEMU_F10_DIR", m_tmp->filePath(QStringLiteral("f10")).toLocal8Bit());
        qputenv("XSEMU_RUNNERS_DIR", m_tmp->filePath(QStringLiteral("runners")).toLocal8Bit());
        m_package = m_tmp->filePath(QStringLiteral("f10/vodka"));
        m_app = m_tmp->filePath(QStringLiteral("runners/vodka/app"));
        m_exe = m_app + QStringLiteral("/vodka.exe");
        m_ours = m_app + QStringLiteral("/vodka-f10.exe");
        write(m_exe, kOriginal);
    }

    void bothRunnersOfferItAndItIsOff()
    {
        for (const char* id : {"vodka", "vodka-rdna"}) {
            const RunnerSpec* spec = Runners::find(QString::fromLatin1(id));
            QVERIFY(spec);
            const auto it = std::find_if(spec->options.cbegin(), spec->options.cend(), [](const RunnerSpec::Option& o) { return o.key == QLatin1String(TranslatedMenu::kOption); });
            QVERIFY(it != spec->options.cend());
            QVERIFY(!it->on);
            // LARP_OVERLAY_LANG never comes from the player's own environment
            QVERIFY(spec->clearEnvironment.contains(QStringLiteral("LARP_OVERLAY_LANG"))
                    || std::any_of(spec->settings.cbegin(), spec->settings.cend(), [](const RunnerSpec::Setting& s) { return s.variable == QLatin1String("LARP_OVERLAY_LANG"); }));
        }
    }

    void onItRunsBesideTheOriginalWhichStays()
    {
        carry();
        const auto c = TranslatedMenu::choose(vodka(), m_exe, QStringLiteral("v0.9.2"), kOn);
        QVERIFY(c.translated);
        QVERIFY(c.note.isEmpty());
        QCOMPARE(QDir::cleanPath(c.program), QDir::cleanPath(m_ours));
        QCOMPARE(read(m_ours), kOurs);
        QCOMPARE(read(m_exe), kOriginal);
        QVERIFY(!QFileInfo::exists(m_ours + QStringLiteral(".new")));

        // a changed file is put right before it runs
        write(m_ours, "something else");
        QVERIFY(TranslatedMenu::choose(vodka(), m_exe, QStringLiteral("v0.9.2"), kOn).translated);
        QCOMPARE(read(m_ours), kOurs);

        // off: the original, and nothing of ours is left
        const auto off = TranslatedMenu::choose(vodka(), m_exe, QStringLiteral("v0.9.2"), {});
        QCOMPARE(off.program, m_exe);
        QVERIFY(!off.translated && off.note.isEmpty());
        QCOMPARE(QDir(m_app).entryList(QDir::Files), QStringList{QStringLiteral("vodka.exe")});
        QCOMPARE(read(m_exe), kOriginal);
    }

    void anotherVersionRunsTheOriginalAndSaysWhy()
    {
        carry();
        write(m_ours, kOurs); // left from the version before an update
        const auto c = TranslatedMenu::choose(vodka(), m_exe, QStringLiteral("v0.9.1"), kOn);
        QCOMPARE(c.program, m_exe);
        QVERIFY(!c.translated);
        QVERIFY(c.note.contains(QStringLiteral("v0.9.2")) && c.note.contains(QStringLiteral("v0.9.1")));
        QVERIFY(!QFileInfo::exists(m_ours));
        QVERIFY(!TranslatedMenu::unavailable(QStringLiteral("vodka"), QString()).isEmpty());
        QVERIFY(TranslatedMenu::unavailable(QStringLiteral("vodka"), QStringLiteral("v0.9.2")).isEmpty());
    }

    void aDamagedBuildNeverRuns()
    {
        carry(QByteArray(64, 'a'));
        const auto c = TranslatedMenu::choose(vodka(), m_exe, QStringLiteral("v0.9.2"), kOn);
        QCOMPARE(c.program, m_exe);
        QVERIFY(!c.translated && !c.note.isEmpty());
        QCOMPARE(QDir(m_app).entryList(QDir::Files), QStringList{QStringLiteral("vodka.exe")});
    }

    void withoutTheBuildTheOptionIsNotListed()
    {
        const QString key = QString::fromLatin1(TranslatedMenu::kOption);
        const auto listed = [&] {
            AppSettings settings;
            const auto rows = GameOverrides::rows(settings, QStringLiteral("0x1"), &vodka(), {});
            return std::any_of(rows.cbegin(), rows.cend(), [&](const auto& row) { return row.key == AppSettings::gameOptionKey(QStringLiteral("vodka"), key); });
        };
        QVERIFY(TranslatedMenu::hides(QStringLiteral("vodka"), key));
        QVERIFY(!TranslatedMenu::hides(QStringLiteral("vodka"), QStringLiteral("vsync")));
        QVERIFY(!listed());
        QVERIFY(!TranslatedMenu::choose(vodka(), m_exe, QStringLiteral("v0.9.2"), kOn).translated);
        carry();
        QVERIFY(!TranslatedMenu::hides(QStringLiteral("vodka"), key));
        QVERIFY(listed());
        QVERIFY(TranslatedMenu::hides(QStringLiteral("vodka-rdna"), key)); // this one has no build here
        QVERIFY(!TranslatedMenu::carried(QStringLiteral("larp")).valid());
    }

    void theMenuFollowsTheLauncherUnlessTheGameNamesALanguage()
    {
        const QString name = QStringLiteral("LARP_OVERLAY_LANG");
        TranslatedMenu::Choice c{m_ours, true, {}};
        QProcessEnvironment env;
        TranslatedMenu::addEnvironment(c, &env);
        QCOMPARE(env.value(name), QStringLiteral("en-US")); // Language::current() before install()
        Language::install(*QCoreApplication::instance(), QStringLiteral("zh-hant"));
        env.remove(name);
        TranslatedMenu::addEnvironment(c, &env);
        QCOMPARE(env.value(name), QStringLiteral("zh-TW"));
        env.insert(name, QStringLiteral("en"));
        TranslatedMenu::addEnvironment(c, &env);
        QCOMPARE(env.value(name), QStringLiteral("en"));
        env.remove(name);
        c.translated = false;
        TranslatedMenu::addEnvironment(c, &env);
        QVERIFY(!env.contains(name));
        Language::install(*QCoreApplication::instance(), QStringLiteral("en"));
    }

    void theDriverProfileCoversIt()
    {
        QVERIFY(NvidiaProfile::executables().contains(QString::fromLatin1(TranslatedMenu::kProgram)));
        QVERIFY(!TranslatedMenu::placed());
        carry();
        QVERIFY(TranslatedMenu::choose(vodka(), m_exe, QStringLiteral("v0.9.2"), kOn).translated);
        QVERIFY(TranslatedMenu::placed());
    }
};

QTEST_MAIN(TestTranslatedMenu)
#include "tst_translatedmenu.moc"
