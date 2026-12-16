// XSEmu Reloaded: the AlicuecanoV6 mod menu as a preinstalled mod. It is on every game's load order on the
// Mods page and cannot be removed, only turned off. ModDeploy puts it beside larp's program for a run and
// takes it away after (and at the next start when the launcher stopped mid-run). An install by hand is
// left alone until Runners moves it to the launcher, and the menu's settings move to the launcher's data
// without anything in the runner being deleted. Every package, runner and game here is made up.
#include "Game.h"
#include "Library.h"
#include "ModDeploy.h"
#include "ModLibrary.h"
#include "ModMenu.h"
#include "Runner.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTest>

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

const QByteArray kProxy = QByteArray("MZ proxy loads shvi\\shvi_core.dll");

QMap<QString, QByteArray> packageFiles()
{
    return {{QStringLiteral("xinput1_4.dll"), kProxy},
            {QStringLiteral("shvi/shvi_core.dll"), "core"},
            {QStringLiteral("shvi/plugins/alicuecanov6.asi"), "asi"},
            {QStringLiteral("shvi/alicuecanov6/idiomas/en.txt"), "en"},
            {QStringLiteral("licencias/alicuecanov6/LICENSE"), "GPL"}};
}

void makePackage(const QString& dir)
{
    QJsonArray list;
    const auto files = packageFiles();
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        write(QDir(dir).filePath(it.key()), it.value());
        list.append(QJsonObject{{QStringLiteral("ruta"), it.key()},
                                {QStringLiteral("bytes"), qint64(it.value().size())},
                                {QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(it.value(), QCryptographicHash::Sha256).toHex())}});
    }
    const QJsonObject o{{QStringLiteral("nombre"), QStringLiteral("AlicuecanoV6")},
                        {QStringLiteral("version"), QStringLiteral("2026.12.08.1400")},
                        {QStringLiteral("licencia"), QStringLiteral("GPL-3.0-or-later")},
                        {QStringLiteral("archivos"), list}};
    write(QDir(dir).filePath(QStringLiteral("paquete.json")), QByteArray("\xEF\xBB\xBF") + QJsonDocument(o).toJson());
}

QStringList filesUnder(const QString& root)
{
    QStringList out;
    QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        out << QDir(root).relativeFilePath(it.next());
    out.sort();
    return out;
}

} // namespace

class TestModMenuPlay : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_tmp;
    QString m_mods, m_install, m_bin, m_program;
    Game m_game;

    RunnerSpec larp(const QString& id = QStringLiteral("larp")) const
    {
        RunnerSpec r;
        r.id = id;
        r.name = id;
        r.mods.pluginsInto = QStringLiteral("{installDir}/Larp/mods");
        r.mods.pluginExtensions = {QStringLiteral("dll"), QStringLiteral("asi")};
        return r;
    }
    QList<QPair<QString, QString>> tokens() const { return {{QStringLiteral("installDir"), m_install}, {QStringLiteral("runnerDir"), m_install}}; }
    ModDeploy::Applied play(const RunnerSpec& spec) const
    {
        return ModDeploy::apply(spec, ModDeploy::plan(ModLibrary(m_mods), m_game.titleId()), m_mods, m_game, tokens(), m_program);
    }

private slots:
    void init()
    {
        m_tmp = std::make_unique<QTemporaryDir>();
        QVERIFY(m_tmp->isValid());
        makePackage(m_tmp->filePath(QStringLiteral("launcher/mods/AlicuecanoV6")));
        qputenv("XSEMU_MODMENU_PACKAGE", m_tmp->filePath(QStringLiteral("launcher/mods/AlicuecanoV6")).toUtf8());
        qputenv("XSEMU_RUNNERS_DIR", m_tmp->filePath(QStringLiteral("runners")).toUtf8());
        m_mods = m_tmp->filePath(QStringLiteral("data/mods"));
        // XSEmu Reloaded: the menu starts off in a new install; these play with it turned on
        QVERIFY(ModLibrary(m_mods).setPreinstalledOn(true));
        m_install = m_tmp->filePath(QStringLiteral("runners/larp/app"));
        m_bin = m_install + QStringLiteral("/Larp/bin");
        m_program = m_bin + QStringLiteral("/larp.exe");
        write(m_program, "MZ larp");
        const QString game = m_tmp->filePath(QStringLiteral("games/Coastline"));
        write(game + QStringLiteral("/MicrosoftGame.config"), R"(<?xml version="1.0" encoding="utf-8"?>
<Game configVersion="1">
  <Identity Name="Fixture.Coastline" Publisher="CN=Fixture" Version="1.0.0.0"/>
  <ExecutableList><Executable Name="Coastline.exe" Id="Game"/></ExecutableList>
  <ShellVisuals DefaultDisplayName="Coastline"/>
</Game>
)");
        write(game + QStringLiteral("/Coastline.exe"), "MZ game");
        m_game = Library::readGame(game);
        QVERIFY(m_game.isValid());
    }
    void cleanup()
    {
        qunsetenv("XSEMU_MODMENU_PACKAGE");
        m_tmp.reset();
    }

    void isOffInANewInstallUntilTurnedOn()
    {
        const ModLibrary fresh(m_tmp->filePath(QStringLiteral("fresh/mods")));
        QVERIFY(!fresh.preinstalledOn());
        QCOMPARE(fresh.order(m_game.titleId()).size(), 1);
        QVERIFY(!fresh.order(m_game.titleId()).first().enabled);
        QVERIFY(!ModDeploy::plan(fresh, m_game.titleId()).modMenu);
        // the player turns it on for a game: saved, so it stays on
        QVERIFY(fresh.setEnabled(m_game.titleId(), ModLibrary::modMenuId(), true));
        QVERIFY(fresh.order(m_game.titleId()).first().enabled);
        QVERIFY(ModDeploy::plan(fresh, m_game.titleId()).modMenu);
        // the migration of an install that used it turns it on where nothing was chosen; a choice wins
        const ModLibrary used(m_tmp->filePath(QStringLiteral("used/mods")));
        QVERIFY(used.setEnabled(QStringLiteral("Other.Game"), ModLibrary::modMenuId(), false));
        QVERIFY(used.setPreinstalledOn(true));
        QVERIFY(used.preinstalledOn());
        QVERIFY(used.order(m_game.titleId()).first().enabled);
        QVERIFY(!used.order(QStringLiteral("Other.Game")).first().enabled);
    }

    void isOnEveryGamesOrder()
    {
        const ModLibrary lib(m_mods);
        const QList<ModSlot> order = lib.order(m_game.titleId());
        QCOMPARE(order.size(), 1);
        QCOMPARE(order.first().id, ModLibrary::modMenuId());
        QVERIFY(order.first().enabled);
        const auto mod = lib.mod(ModLibrary::modMenuId());
        QVERIFY(mod && mod->preinstalled && mod->plugin);
        QCOMPARE(mod->version, QStringLiteral("2026.12.08.1400"));
        QCOMPARE(lib.modsFor(m_game.titleId()).first().game, m_game.titleId());
        // it cannot be removed, only turned off
        QString error;
        QVERIFY(!lib.remove(ModLibrary::modMenuId(), &error));
        QVERIFY(lib.setEnabled(m_game.titleId(), ModLibrary::modMenuId(), false));
        QVERIFY(!lib.order(m_game.titleId()).first().enabled);
        QVERIFY(!ModDeploy::plan(lib, m_game.titleId()).modMenu);
        // without the package the launcher carries, it is not there
        qputenv("XSEMU_MODMENU_PACKAGE", m_tmp->filePath(QStringLiteral("nowhere")).toUtf8());
        QVERIFY(lib.order(m_game.titleId()).isEmpty());
    }

    void playPutsItBesideTheProgramAndTakesItAway()
    {
        write(m_bin + QStringLiteral("/xinput1_4.dll"), "MZ another program's xinput");
        const ModDeploy::Applied a = play(larp());
        QVERIFY2(a.ok(), qPrintable(a.error));
        QVERIFY(a.modMenu);
        QCOMPARE(a.gameFolder, m_game.folder);
        QCOMPARE(read(m_bin + QStringLiteral("/shvi/plugins/alicuecanov6.asi")), QByteArray("asi"));
        QCOMPARE(read(m_bin + QStringLiteral("/xinput1_4.dll")), kProxy);
        QCOMPARE(read(m_bin + QStringLiteral("/xinput1_4.dll.bak")), QByteArray("MZ another program's xinput"));
        QCOMPARE(ModDeploy::appliedFor(m_mods, m_game.titleId()), QStringLiteral("larp"));
        // what the menu writes beside it while playing stays
        write(m_bin + QStringLiteral("/shvi/shvi.log"), "log");

        QString why;
        QVERIFY2(ModDeploy::undo(m_mods, m_game.titleId(), &why), qPrintable(why));
        QCOMPARE(filesUnder(m_bin), (QStringList{QStringLiteral("larp.exe"), QStringLiteral("shvi/shvi.log"), QStringLiteral("xinput1_4.dll")}));
        QCOMPARE(read(m_bin + QStringLiteral("/xinput1_4.dll")), QByteArray("MZ another program's xinput"));
        QVERIFY(ModDeploy::appliedFor(m_mods, m_game.titleId()).isEmpty());
    }

    void aRunLeftBehindIsUndoneAtTheNextStart()
    {
        QVERIFY(play(larp(QStringLiteral("larp-amd"))).modMenu); // the AMD build takes it too
        QVERIFY(QFileInfo::exists(m_bin + QStringLiteral("/shvi/plugins/alicuecanov6.asi")));
        QVERIFY(ModDeploy::undoAll(m_mods).isEmpty());
        QCOMPARE(filesUnder(m_bin), QStringList{QStringLiteral("larp.exe")});
    }

    void vodkaTakesItBesideVodkaExeLikeLarpWithNothingToTurnOn()
    {
        // vodka.exe sits at the root of its folder, with no Larp\\bin
        const QString root = m_tmp->filePath(QStringLiteral("runners/vodka/app"));
        write(root + QStringLiteral("/vodka.exe"), "MZ vodka");
        write(root + QStringLiteral("/xinput1_4.dll"), "MZ another program's xinput");
        QVERIFY(!ModLibrary(m_mods).menuAllowedWith(QStringLiteral("vodka"))); // no yes of its own is needed
        const ModDeploy::Applied a = ModDeploy::apply(larp(QStringLiteral("vodka")), ModDeploy::plan(ModLibrary(m_mods), m_game.titleId()), m_mods, m_game, tokens(),
                                                      root + QStringLiteral("/vodka.exe"));
        QVERIFY2(a.ok(), qPrintable(a.error));
        QVERIFY(a.modMenu);
        QCOMPARE(read(root + QStringLiteral("/xinput1_4.dll")), kProxy);
        QCOMPARE(read(root + QStringLiteral("/xinput1_4.dll.bak")), QByteArray("MZ another program's xinput"));
        QCOMPARE(read(root + QStringLiteral("/shvi/plugins/alicuecanov6.asi")), QByteArray("asi"));
        QVERIFY(a.skipped.isEmpty());
        QVERIFY(!a.notes.join(QLatin1Char('\n')).contains(QStringLiteral("not been tried"))); // confirmed: no notice
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
        QCOMPARE(filesUnder(root), (QStringList{QStringLiteral("vodka.exe"), QStringLiteral("xinput1_4.dll")}));
        QCOMPARE(read(root + QStringLiteral("/xinput1_4.dll")), QByteArray("MZ another program's xinput"));
    }

    void larpForIntelArcTakesItWithTheNotice()
    {
        QVERIFY(ModLibrary(m_mods).setMenuAllowedWith(QStringLiteral("larp-arc"), true));
        const ModDeploy::Applied a = play(larp(QStringLiteral("larp-arc")));
        QVERIFY2(a.ok(), qPrintable(a.error));
        QVERIFY(a.modMenu);
        QVERIFY(a.notes.join(QLatin1Char('\n')).contains(ModMenu::untestedNotice(QStringLiteral("larp-arc"))));
        // larp itself, which it has been tried with, carries no notice
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
        const ModDeploy::Applied b = play(larp());
        QVERIFY(b.modMenu);
        QVERIFY(!b.notes.join(QLatin1Char('\n')).contains(QStringLiteral("not been tried")));
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
    }

    void aMenuThatCannotBePutThereNeverStopsTheGame()
    {
        // a file where the menu's folder has to go: the install cannot finish
        write(m_bin + QStringLiteral("/shvi"), "a file, not a folder");
        const ModDeploy::Applied a = play(larp(QStringLiteral("vodka")));
        QVERIFY2(a.ok(), qPrintable(a.error)); // the game still starts
        QVERIFY(!a.modMenu);
        QVERIFY(!a.skipped.isEmpty() || !a.notes.isEmpty());
        QCOMPARE(filesUnder(m_bin), (QStringList{QStringLiteral("larp.exe"), QStringLiteral("shvi")})); // nothing half put in
        QVERIFY(ModDeploy::appliedFor(m_mods, m_game.titleId()).isEmpty());
    }

    // XSEmu Reloaded: the menu on for every game is not a yes to the runners it has not been tried with
    void anUntestedRunnerNeedsItsOwnYes()
    {
        const ModLibrary lib(m_mods);
        QVERIFY(lib.preinstalledOn());
        QVERIFY(!lib.menuAllowedWith(QStringLiteral("larp-arc")));
        const QString root = m_tmp->filePath(QStringLiteral("runners/larp-arc/app"));
        write(root + QStringLiteral("/larp.exe"), "MZ larp arc");
        const auto vodka = [&] { // the untested runner here is larp for Intel Arc
            return ModDeploy::apply(larp(QStringLiteral("larp-arc")), ModDeploy::plan(ModLibrary(m_mods), m_game.titleId()), m_mods, m_game, tokens(),
                                    root + QStringLiteral("/larp.exe"));
        };

        // no yes: Play goes on, without the menu, and the run's log says why
        const ModDeploy::Applied a = vodka();
        QVERIFY2(a.ok(), qPrintable(a.error));
        QVERIFY(!a.modMenu);
        QVERIFY(a.skipped.join(QLatin1Char('\n')).contains(QStringLiteral("not been tried with larp-arc")));
        QCOMPARE(filesUnder(root), QStringList{QStringLiteral("larp.exe")});
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));

        // the yes, kept for that runner only
        QVERIFY(lib.setMenuAllowedWith(QStringLiteral("larp-arc"), true));
        QVERIFY(ModLibrary(m_mods).menuAllowedWith(QStringLiteral("larp-arc")));
        QVERIFY(!ModLibrary(m_mods).menuAllowedWith(QStringLiteral("larp-amd")));
        const ModDeploy::Applied b = vodka();
        QVERIFY2(b.ok(), qPrintable(b.error));
        QVERIFY(b.modMenu);
        QCOMPARE(read(root + QStringLiteral("/xinput1_4.dll")), kProxy);
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));

        // taking the yes back puts it out again
        QVERIFY(lib.setMenuAllowedWith(QStringLiteral("larp-arc"), false));
        const ModDeploy::Applied c = vodka();
        QVERIFY(c.ok());
        QVERIFY(!c.modMenu);
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));

        // larp, which it has been tried with, needs none
        const ModDeploy::Applied d = play(larp());
        QVERIFY2(d.ok(), qPrintable(d.error));
        QVERIFY(d.modMenu);
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
    }

    // XSEmu Reloaded: VODKA is confirmed, so it follows the global switch alone; a per-runner yes stored
    // for it by an earlier version, on or off, changes nothing
    void vodkaFollowsOnlyTheGlobalSwitchWhateverWasStoredForIt()
    {
        const QString root = m_tmp->filePath(QStringLiteral("runners/vodka/app"));
        write(root + QStringLiteral("/vodka.exe"), "MZ vodka");
        const auto vodka = [&] {
            return ModDeploy::apply(larp(QStringLiteral("vodka")), ModDeploy::plan(ModLibrary(m_mods), m_game.titleId()), m_mods, m_game, tokens(),
                                    root + QStringLiteral("/vodka.exe"));
        };
        // a stored "no" for VODKA (the old per-runner switch left off) or nothing at all: still on
        QVERIFY(ModLibrary(m_mods).setMenuAllowedWith(QStringLiteral("larp-arc"), true)); // keeps its own
        const ModDeploy::Applied a = vodka();
        QVERIFY2(a.ok(), qPrintable(a.error));
        QVERIFY(a.modMenu);
        QVERIFY(a.skipped.isEmpty());
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
        // a "yes" for VODKA that an earlier version stored is ignored when read, and larp-arc's stays
        write(m_mods + QStringLiteral("/preinstalled.json"), R"({"alicuecanov6": true, "alicuecanov6.runners": {"vodka": true, "larp-arc": true}})");
        QVERIFY(!ModLibrary(m_mods).menuAllowedWith(QStringLiteral("vodka")));
        QCOMPARE(ModLibrary(m_mods).menuAllowedRunners(), QStringList{QStringLiteral("larp-arc")});
        QVERIFY(vodka().modMenu);
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
        // and it is dropped from the file the next time the player's choices are written
        QVERIFY(ModLibrary(m_mods).setMenuAllowedWith(QStringLiteral("larp-arc"), true));
        QVERIFY(!read(m_mods + QStringLiteral("/preinstalled.json")).contains("vodka"));
        QVERIFY(ModLibrary(m_mods).menuAllowedWith(QStringLiteral("larp-arc")));
        QVERIFY(ModLibrary(m_mods).preinstalledOn());
        QVERIFY(vodka().modMenu);
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
        // the global switch off turns it off, as with larp
        QVERIFY(ModLibrary(m_mods).setPreinstalledOn(false));
        const ModDeploy::Applied off = vodka();
        QVERIFY(off.ok());
        QVERIFY(!off.modMenu);
        QCOMPARE(filesUnder(root), QStringList{QStringLiteral("vodka.exe")});
    }

    // XSEmu Reloaded: an earlier run's menu that cannot be taken away (a file in use) never stops Play
    void aStuckMenuFromAnEarlierRunNeverStopsPlay()
    {
        QVERIFY(play(larp()).modMenu);
        // left behind (a crash), and one of its files cannot go: a folder with something in it stands there
        QVERIFY(QFile::remove(m_bin + QStringLiteral("/shvi/shvi_core.dll")));
        write(m_bin + QStringLiteral("/shvi/shvi_core.dll/held"), "in use");

        const ModDeploy::Applied a = play(larp());
        QVERIFY2(a.ok(), qPrintable(a.error)); // the game still starts
        QVERIFY(!a.modMenu);
        QVERIFY(a.skipped.join(QLatin1Char('\n')).contains(QStringLiteral("could not be taken away yet")));
        QVERIFY(QFileInfo::exists(m_mods + QStringLiteral("/applied/") + m_game.titleId() + QStringLiteral(".menu.json")));

        // once it can go, the next start takes it away and puts a fresh one
        QVERIFY(QDir(m_bin + QStringLiteral("/shvi/shvi_core.dll")).removeRecursively());
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
        const ModDeploy::Applied b = play(larp());
        QVERIFY2(b.ok(), qPrintable(b.error));
        QVERIFY(b.modMenu);
        QVERIFY(!QFileInfo::exists(m_mods + QStringLiteral("/applied/") + m_game.titleId() + QStringLiteral(".menu.json")));
        QCOMPARE(read(m_bin + QStringLiteral("/shvi/shvi_core.dll")), read(ModMenu::bundledDir() + QStringLiteral("/shvi/shvi_core.dll")));
        QVERIFY(ModDeploy::undoAll(m_mods).isEmpty());
        QCOMPARE(filesUnder(m_bin), QStringList{QStringLiteral("larp.exe")});
    }

    void playWithVodkaSetsTheMenusDataVariable()
    {
        QProcessEnvironment env;
        ModMenu::addEnvironment(QStringLiteral("vodka"), m_mods, &env);
        QVERIFY(env.contains(QString::fromLatin1(ModMenu::kDataEnv)));
        QVERIFY(QFileInfo(env.value(QString::fromLatin1(ModMenu::kDataEnv))).isDir());
        QProcessEnvironment other;
        ModMenu::addEnvironment(QStringLiteral("victory"), m_mods, &other);
        QVERIFY(other.isEmpty());
    }

    void otherRunnersPlayWithoutIt()
    {
        const ModDeploy::Applied a = play(larp(QStringLiteral("victory")));
        QVERIFY(a.ok());
        QVERIFY(!a.modMenu);
        QVERIFY(!a.skipped.isEmpty() && a.skipped.first().contains(QStringLiteral("only with larp")));
        QCOMPARE(filesUnder(m_bin), QStringList{QStringLiteral("larp.exe")});
    }

    void anInstallByHandIsLeftAsItIs()
    {
        write(m_bin + QStringLiteral("/xinput1_4.dll"), kProxy);
        write(m_bin + QStringLiteral("/shvi/plugins/alicuecanov6.asi"), "asi by hand");
        const ModDeploy::Applied a = play(larp());
        QVERIFY(a.ok());
        QVERIFY(!a.modMenu);
        QVERIFY(!a.skipped.isEmpty() && a.skipped.first().contains(QStringLiteral("by hand")));
        QVERIFY(ModDeploy::undo(m_mods, m_game.titleId()));
        QCOMPARE(read(m_bin + QStringLiteral("/shvi/plugins/alicuecanov6.asi")), QByteArray("asi by hand"));
    }

    void offTakesAwayTheEarlierInstallButtonsCopy()
    {
        ModMenu::Package package;
        QVERIFY(ModMenu::readPackage(ModMenu::bundledDir(), &package, nullptr));
        QString error;
        QVERIFY2(ModMenu::install(package, m_bin, &error), qPrintable(error));
        QVERIFY(ModLibrary(m_mods).setEnabled(m_game.titleId(), ModLibrary::modMenuId(), false));
        const ModDeploy::Applied a = play(larp());
        QVERIFY(a.ok());
        QVERIFY(!a.modMenu);
        QCOMPARE(filesUnder(m_bin), QStringList{QStringLiteral("larp.exe")});
    }

    void settingsMoveToTheLaunchersData()
    {
        // an install by hand with the player's settings, and a log of its own
        const QString menu = m_bin + QStringLiteral("/shvi/alicuecanov6");
        write(m_bin + QStringLiteral("/xinput1_4.dll"), kProxy);
        write(m_bin + QStringLiteral("/shvi/plugins/alicuecanov6.asi"), "asi by hand");
        write(m_bin + QStringLiteral("/shvi/shvi.log"), "log");
        write(menu + QStringLiteral("/ajustes.ini"), "idioma=es");
        write(menu + QStringLiteral("/garaje.txt"), "coche");
        const QString data = ModMenu::dataDir(m_mods);
        QCOMPARE(ModMenu::pendingSettings(m_bin, data), (QStringList{QStringLiteral("ajustes.ini"), QStringLiteral("garaje.txt")}));

        // an older ajustes.ini in the data is kept aside, never overwritten
        write(data + QStringLiteral("/ajustes.ini"), "idioma=en");
        QStringList taken;
        QString error;
        QVERIFY2(ModMenu::takeSettings(m_bin, data, &taken, &error), qPrintable(error));
        QCOMPARE(taken, (QStringList{QStringLiteral("ajustes.ini"), QStringLiteral("garaje.txt")}));
        QCOMPARE(read(data + QStringLiteral("/ajustes.ini")), QByteArray("idioma=es"));
        const QStringList kept = QDir(data).entryList({QStringLiteral("ajustes.ini.antes-*")}, QDir::Files);
        QCOMPARE(kept.size(), 1);
        QCOMPARE(read(QDir(data).filePath(kept.first())), QByteArray("idioma=en"));
        QCOMPARE(read(menu + QStringLiteral("/ajustes.ini")), QByteArray("idioma=es")); // the source is only read

        // taken once, they are not offered again, even after the menu changes its own copy
        QVERIFY(ModMenu::pendingSettings(m_bin, data).isEmpty());
        write(data + QStringLiteral("/ajustes.ini"), "idioma=fr");
        QVERIFY(ModMenu::pendingSettings(m_bin, data).isEmpty());

        // the install by hand moves aside whole, and nothing else in the folder moves
        ModMenu::Package package;
        QVERIFY(ModMenu::readPackage(ModMenu::bundledDir(), &package, nullptr));
        const QString aside = data + QStringLiteral("/installed-by-hand-1");
        int moved = 0;
        QVERIFY2(ModMenu::setAside(m_bin, &package, aside, &moved, &error), qPrintable(error));
        QCOMPARE(moved, 2);
        QCOMPARE(read(aside + QStringLiteral("/shvi/plugins/alicuecanov6.asi")), QByteArray("asi by hand"));
        QCOMPARE(read(aside + QStringLiteral("/xinput1_4.dll")), kProxy);
        QCOMPARE(filesUnder(m_bin), (QStringList{QStringLiteral("larp.exe"), QStringLiteral("shvi/alicuecanov6/ajustes.ini"),
                                                 QStringLiteral("shvi/alicuecanov6/garaje.txt"), QStringLiteral("shvi/shvi.log")}));
        // and the launcher's own goes in at the next Play
        QVERIFY(play(larp()).modMenu);
    }
};

QTEST_GUILESS_MAIN(TestModMenuPlay)
#include "tst_modmenuplay.moc"
