// XSEmu Reloaded: where the player turns the mod menu on (a game's Mods card), the untested notice shows
// beside its switch for the one runner the menu has not been tried with (larp for Intel Arc), and
// not for larp or VODKA. Every package, runner and game here is made up.
#include "core/DevFixtures.h"
#include "ModLibrary.h"
#include "ModMenu.h"
#include "app/Services.h"
#include "pages/ModsCard.h"
#include "theme/Theme.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"
#include "core/Paths.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

void writePackage(const QString& dir)
{
    const QMap<QString, QByteArray> files{{QStringLiteral("xinput1_4.dll"), "MZ proxy"}, {QStringLiteral("shvi/shvi_core.dll"), "core"}};
    QJsonArray list;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        QDir().mkpath(QFileInfo(QDir(dir).filePath(it.key())).absolutePath());
        QFile f(QDir(dir).filePath(it.key()));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(it.value());
        list.append(QJsonObject{{QStringLiteral("ruta"), it.key()},
                                {QStringLiteral("bytes"), qint64(it.value().size())},
                                {QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(it.value(), QCryptographicHash::Sha256).toHex())}});
    }
    QFile f(QDir(dir).filePath(QStringLiteral("paquete.json")));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("nombre"), QStringLiteral("AlicuecanoV6")},
                                      {QStringLiteral("version"), QStringLiteral("2026.12.08.1400")},
                                      {QStringLiteral("licencia"), QStringLiteral("GPL-3.0-or-later")},
                                      {QStringLiteral("archivos"), list}})
                .toJson());
}

} // namespace

class TestModsCard : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    // the card of the first fixture game, played with this runner
    QString noticeWith(const QString& runner, bool* rowThere)
    {
        Services s;
        s.settings.setArtLookups(false);
        s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
        s.library.rescanNow();
        if (!QTest::qWaitFor([&] { return !s.library.games().isEmpty(); }, 10000))
            return QStringLiteral("no game");
        const Game game = s.library.games().first();
        s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), runner);
        ModsCard card(s, false);
        card.setGame(game);
        *rowThere = card.findChild<QWidget*>(QStringLiteral("mod-") + ModLibrary::modMenuId()) != nullptr;
        const auto* label = card.findChild<Label*>(QStringLiteral("modUntested-") + ModLibrary::modMenuId());
        // XSEmu Reloaded: beside the notice, the player's own yes for that runner, off until given
        auto* yes = card.findChild<Toggle*>(QStringLiteral("modUntestedYes-") + runner);
        if (label && !yes)
            return QStringLiteral("no yes beside the notice");
        if (!label && yes)
            return QStringLiteral("a yes without the notice");
        if (yes) {
            if (yes->isChecked() || ModLibrary(Paths::modsDir()).menuAllowedWith(runner))
                return QStringLiteral("the yes was on before it was given");
            yes->click();
            if (!ModLibrary(Paths::modsDir()).menuAllowedWith(runner))
                return QStringLiteral("the yes was not kept");
            if (!ModLibrary(Paths::modsDir()).setMenuAllowedWith(runner, false))
                return QStringLiteral("could not reset the yes");
        }
        return label ? label->text() : QString();
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        qputenv("XSEMU_LAUNCHER_DATA", m_dir.filePath(QStringLiteral("launcher")).toUtf8());
        qputenv("XSEMU_RUNNERS_DIR", m_dir.filePath(QStringLiteral("runners")).toUtf8());
        qputenv("XCL_DATA_ROOT", m_dir.filePath(QStringLiteral("xcl")).toUtf8());
        qputenv("XSEMU_GPU", "10de:NVIDIA fixture");
        writePackage(m_dir.filePath(QStringLiteral("package")));
        qputenv("XSEMU_MODMENU_PACKAGE", m_dir.filePath(QStringLiteral("package")).toUtf8());
        Theme::instance().install(*qApp);
        QVERIFY(DevFixtures::materialize(QStringLiteral(XSEMU_FIXTURES_DIR "/games"), m_dir.filePath(QStringLiteral("games"))));
    }

    void saysNothingWithVodkaEither()
    {
        bool row = false;
        const QString text = noticeWith(QStringLiteral("vodka"), &row);
        QVERIFY(row);
        QVERIFY2(text.isEmpty(), qPrintable(text)); // no notice and no switch of its own
    }

    void saysItIsUntestedWithLarpForIntelArc()
    {
        bool row = false;
        const QString text = noticeWith(QStringLiteral("larp-arc"), &row);
        QVERIFY(row);
        QVERIFY2(!text.isEmpty(), "no notice beside the menu's switch");
        QVERIFY(text.contains(QStringLiteral("larp")));
        QCOMPARE(text, ModMenu::untestedNotice(QStringLiteral("larp (LarpCity) \u00B7 Intel Arc")));
    }

    void saysNothingWithLarp()
    {
        bool row = false;
        const QString text = noticeWith(QStringLiteral("larp"), &row);
        QVERIFY(row);
        QVERIFY(text.isEmpty());
    }
};

QTEST_MAIN(TestModsCard)
#include "tst_modscard.moc"
