#include "AppSettings.h"
#include "Paths.h"
#include "Runner.h"
#include "RunnerCatalog.h"
#include "RunnerDetect.h"
#include "RunnerManager.h"
#include "SaveStore.h"
#include "SaveSync.h"
#include "SaveTransfer.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>

using namespace Qt::StringLiterals;

namespace {

// A made-up title.
const SaveTransfer::Title kTitle{u"ContosoStudios.SaveFixture"_s, u"1A2B3C4D"_s, u"Save Fixture"_s};
const auto kProfile = u"1A2B3C4D/saves/0009000000000001/00000000-0000-0000-0000-00001a2b3c4d"_s;

bool put(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray read(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Every file and folder under root gets this time, so its save time reads the same on any format.
void stamp(const QString& root, const QDateTime& at)
{
    namespace fs = std::filesystem;
    const auto when = fs::file_time_type::clock::now() + std::chrono::milliseconds(at.toMSecsSinceEpoch() - QDateTime::currentMSecsSinceEpoch());
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    QStringList paths{root};
    while (it.hasNext())
        paths << it.next();
    for (const QString& p : paths)
        fs::last_write_time(fs::path(p.toStdWString()), when);
}

QString sha(const QByteArray& bytes) { return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()); }

Saves::Snapshot slot(const QString& name, const QByteArray& data)
{
    return {name, u"Fixture slot"_s, {}, {{u"Save Game Data"_s, data}, {u"Save Game Header"_s, "fixture header"}}};
}

// One save container in a runner's data folder, in the layout every larp and VIctory build keeps.
bool save(const QString& data, const Saves::Snapshot& snapshot)
{
    QString error;
    const bool ok = SaveStore::write(QDir(data).filePath(kProfile), SaveStore::Format::Victory, snapshot, &error);
    if (!ok)
        qWarning("%s", qPrintable(error));
    return ok;
}

// A game folder as a runner's own configure step leaves it: MicrosoftGame.config beside the program.
bool game(const QString& dir)
{
    return put(QDir(dir).filePath(u"MicrosoftGame.config"_s),
               "<?xml version=\"1.0\"?><Game configVersion=\"1\"><Identity Name=\"ContosoStudios.SaveFixture\" Publisher=\"CN=Contoso\" Version=\"1.0.0.0\"/>"
               "<TitleId>1A2B3C4D</TitleId><ShellVisuals DefaultDisplayName=\"Save Fixture\"/></Game>")
        && put(QDir(dir).filePath(u"game.exe"_s), "MZ fixture game");
}

// A PC with LarpCity's packages set up before the launcher, laid out as their GitHub releases unpack
// (their file names; the programs are stand-ins), and the homes older runners left behind.
struct Pc {
    RunnerDetect::Places places;
    QString downloads, desktop, drive, appData, localAppData, runners;
    QString larp, larpProgram, larpAmd, larpAmdProgram, older;
    QString configuredGame, foundGame;
};

Pc buildPc(const QTemporaryDir& temp)
{
    Pc pc;
    const auto at = [&temp](const QString& rel) { return QDir::cleanPath(temp.filePath(rel)); };
    pc.downloads = at(u"Users/player/Downloads"_s);
    pc.desktop = at(u"Users/player/Desktop"_s);
    pc.drive = at(u"D"_s);
    pc.appData = at(u"Users/player/AppData/Roaming"_s);
    pc.localAppData = at(u"Users/player/AppData/Local"_s);
    pc.runners = at(u"Users/player/AppData/Local/XSEmuReloaded/runners"_s);

    // LarpCity's NVIDIA FULL zip unpacked in Downloads (one Larp\ folder) and set up once
    pc.larpProgram = pc.downloads + u"/larp-v1.2.3-windows-FULL"_s;
    pc.larp = pc.larpProgram + u"/Larp"_s;
    pc.configuredGame = at(u"E/Deep/folders/the/game/lives/here"_s);
    put(pc.larp + u"/bin/larp.exe"_s, "larp stand-in");
    put(pc.larp + u"/bin/launch.ps1"_s, "");
    put(pc.larp + u"/controls.example.ini"_s, "");
    put(pc.larp + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.3 (Windows NVIDIA)\n");
    put(pc.larp + u"/options.ini"_s, ("frame_rate = 60\ngame_dir = " + QDir::toNativeSeparators(pc.configuredGame) + "\n").toUtf8());
    put(pc.larp + u"/cache/shaders/a.bin"_s, "translated");
    put(pc.larp + u"/cache/dstorage/b.bin"_s, "kept");
    save(pc.larp + u"/data"_s, slot(u"slot_1"_s, "larp"));
    game(pc.configuredGame);

    // its AMD FULL zip on another drive's games folder
    pc.larpAmdProgram = pc.drive + u"/Games/larp-v1.2.4-amd"_s;
    pc.larpAmd = pc.larpAmdProgram + u"/Larp"_s;
    put(pc.larpAmd + u"/bin/larp.exe"_s, "larp-amd stand-in");
    put(pc.larpAmd + u"/controls.example.ini"_s, "");
    put(pc.larpAmd + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.4 (Windows AMD)\n");
    put(pc.larpAmd + u"/cache/pipelines/p.bin"_s, "pipelines");
    save(pc.larpAmd + u"/data"_s, slot(u"slot_2"_s, "amd"));

    // the home every VIctory build shared, left by a runner played before
    save(pc.localAppData + u"/victory/data"_s, slot(u"slot_4"_s, "lineage"));

    // the runner folder of an earlier XSEmu copy, kept on the Desktop
    pc.older = pc.desktop + u"/xsemu-larp-amd"_s;
    put(pc.older + u"/app/Larp/bin/larp.exe"_s, "older stand-in");
    put(pc.older + u"/runner.json"_s, R"({"id": "larp-amd", "version": "v1.2.2-amd", "executable": "Larp/bin/larp.exe"})");
    save(pc.older + u"/data"_s, slot(u"slot_3"_s, "older"));

    // a game in a games folder, and the launcher's own runner folder, which is never searched
    pc.foundGame = pc.drive + u"/Games/Contoso"_s;
    game(pc.foundGame);
    put(pc.runners + u"/larp/app/Larp/bin/larp.exe"_s, "the launcher's own");

    pc.places.shallow = {pc.downloads, pc.desktop, pc.drive + u"/Games"_s};
    pc.places.drives = {pc.drive};
    pc.places.appData = pc.appData;
    pc.places.localAppData = pc.localAppData;
    pc.places.skip = {pc.runners};
    return pc;
}

QList<const RunnerSpec*> specs()
{
    QList<const RunnerSpec*> out;
    for (const RunnerSpec& r : Runners::curated())
        out << &r;
    return out;
}

const RunnerDetect::Install* byId(const RunnerDetect::Result& r, const QString& id, const QString& folder = {})
{
    for (const RunnerDetect::Install& i : r.installs) {
        if (i.runnerId == id && (folder.isEmpty() || i.folder == folder))
            return &i;
    }
    return nullptr;
}

QString env(const RunnerSpec& spec, const QString& name)
{
    QString value = spec.processEnvironment(spec.tokens({}, {}, kTitle.package, u"lockhart"_s, 0), {}, false).value(name);
    return QDir::cleanPath(value.replace(u'\\', u'/'));
}

// The built-in catalog with each runner changed by edit; restored by the destructor.
struct Catalog {
    explicit Catalog(const std::function<void(RunnerSpec&)>& edit)
    {
        RunnerCatalog c = RunnerCatalog::parse(RunnerCatalog::builtIn());
        for (RunnerSpec& r : c.runners)
            edit(r);
        Runners::useCatalog(c, RunnerCatalog::Source::BuiltIn, QDateTime::currentDateTimeUtc());
    }
    ~Catalog() { Runners::useCatalog(RunnerCatalog::parse(RunnerCatalog::builtIn()), RunnerCatalog::Source::BuiltIn, QDateTime::currentDateTimeUtc()); }
};

}

class TestRunnerDetect : public QObject {
    Q_OBJECT

    QTemporaryDir m_temp;
    Pc m_pc;
    QString m_launcherData;

    // A launcher on the fixture PC: its own runner folders and data where the PC keeps them.
    void reset()
    {
        QDir(m_pc.runners).removeRecursively();
        QDir(m_launcherData).removeRecursively();
        Paths::setAdoptedRunners({});
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_temp.isValid());
        m_pc = buildPc(m_temp);
        m_launcherData = m_temp.filePath(u"launcher"_s);
        qputenv("XSEMU_RUNNERS_DIR", m_pc.runners.toUtf8());
        qputenv("XSEMU_LAUNCHER_DATA", m_launcherData.toUtf8());
    }

    void init() { reset(); }

    // The built-in list is XSEmu Reloaded's: LarpCity's larp for NVIDIA, AMD and Intel Arc.
    void theListIsLarpCitys()
    {
        QStringList ids;
        for (const RunnerSpec* s : specs())
            ids << s->id;
        QVERIFY2(ids.contains(u"larp"_s) && ids.contains(u"larp-amd"_s) && ids.contains(u"larp-arc"_s), qPrintable(ids.join(u' ')));
    }

    // Linux (docs/launcher-linux.md): installs inside Wine prefixes (Steam's compatdata, the launcher's
    // own) are found, larp's Linux package keeps its home under ~/.local/share/larp and ~/.cache/larp,
    // the homes of runners played before are save sources in each prefix, and Steam's game folders are
    // never walked.
    void findsInstallsThroughWinePrefixesAndLinuxHomes()
    {
        QTemporaryDir root;
        const QString home = root.filePath(u"home"_s);
        const QString launcher = root.filePath(u"launcher"_s);
        const QString steam = home + u"/.local/share/Steam"_s;
        const QString user = steam + u"/steamapps/compatdata/4242/pfx/drive_c/users/steamuser"_s;
        // the AMD package unpacked in a Proton prefix's Downloads, its home beside its program
        const QString amd = user + u"/Downloads/larp-v1.2.4-amd/Larp"_s;
        QVERIFY(put(amd + u"/bin/larp.exe"_s, "larp-amd stand-in"));
        QVERIFY(put(amd + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.4 (Windows AMD)\n"));
        QVERIFY(save(amd + u"/data"_s, slot(u"slot_1"_s, "amd in a prefix")));
        // the Linux package in ~/Games, run by its own linux/run.sh before the launcher
        const QString linux = home + u"/Games/larp-linux/Larp"_s;
        QVERIFY(put(linux + u"/bin/larp.exe"_s, "larp stand-in"));
        QVERIFY(put(linux + u"/linux/run.sh"_s, "#!/usr/bin/env bash\n"));
        QVERIFY(put(linux + u"/controls.example.ini"_s, ""));
        QVERIFY(put(linux + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.3 (Linux / Proton)\n"));
        QVERIFY(save(home + u"/.local/share/larp/data"_s, slot(u"slot_2"_s, "larp on Linux")));
        QVERIFY(QDir().mkpath(home + u"/.cache/larp/pipelines"_s));
        // the launcher's own prefix with an older runner's home in it; the launcher's other data is never searched
        QVERIFY(save(launcher + u"/prefixes/larp/pfx/drive_c/users/steamuser/AppData/Local/victory/data"_s, slot(u"slot_3"_s, "victory's prefix")));
        QVERIFY(put(launcher + u"/mods/m/bin/larp.exe"_s, "a file in the mod library"));
        // a game Steam installed is not walked into
        QVERIFY(game(steam + u"/steamapps/common/Contoso"_s));
        QVERIFY(game(home + u"/Games/Fabrikam"_s));

        // a prefix copied from another PC, its profile another account's, reached through a link at ~/.wine
        // (a symbolic link: on Windows QFile::link makes a shortcut, so the prefix is put there itself)
        const QString copied = root.filePath(u"elsewhere/wine-prefix"_s);
        QVERIFY(QDir().mkpath(copied + u"/drive_c/users/alice/AppData/Local"_s));
        for (const QString& shared : {u"Public"_s, u"Default"_s, u"Default User"_s, u"All Users"_s})
            QVERIFY(QDir().mkpath(copied + u"/drive_c/users/"_s + shared));
        QVERIFY(QDir().mkpath(copied + u"/drive_c/Games/larp"_s));
        const QString wine = home + u"/.wine"_s;
#ifdef Q_OS_WIN
        QVERIFY(QDir().rename(copied, wine));
        const QString scanned = wine;
#else
        QVERIFY(QFile::link(copied, wine));
        const QString scanned = copied; // the link's target, the way a picked folder arrives
#endif

        QProcessEnvironment env;
        env.insert(u"HOME"_s, home);
        env.insert(u"USER"_s, u"player"_s);
        const RunnerDetect::Places places = RunnerDetect::Places::linuxPc(env, launcher);
        QCOMPARE(places.prefixes.size(), 3);
        const auto alice = places.prefixOf(scanned + u"/drive_c/Games/larp"_s); // the folder a scan was pointed at
        QVERIFY(alice);
        QCOMPARE(alice->localAppData, QDir::cleanPath(home + u"/.wine/drive_c/users/alice/AppData/Local"_s));
        QVERIFY(places.shallow.contains(QDir::cleanPath(user + u"/Downloads"_s)));
        QVERIFY(places.prefixOf(amd));
        QVERIFY(!places.prefixOf(linux));

        const auto found = RunnerDetect::scan(places, specs());
        const auto* a = byId(found, u"larp-amd"_s);
        QVERIFY(a);
        QCOMPARE(a->folder, QDir::cleanPath(amd));
        QCOMPARE(a->home, QDir::cleanPath(amd));
        QCOMPARE(a->saves, 1);
        QVERIFY(!byId(found, u"larp"_s, QDir::cleanPath(launcher + u"/mods/m"_s)));
        const auto* l = byId(found, u"larp"_s);
        QVERIFY(l);
        QCOMPARE(l->home, QDir::cleanPath(home + u"/.local/share/larp"_s));
        QCOMPARE(l->cache, QDir::cleanPath(home + u"/.cache/larp"_s));
        QCOMPARE(l->saves, 1);
        QStringList saveHomes;
        for (const RunnerDetect::SaveHome& s : found.saves)
            saveHomes << s.data;
        QVERIFY2(saveHomes.contains(QDir::cleanPath(launcher + u"/prefixes/larp/pfx/drive_c/users/steamuser/AppData/Local/victory/data"_s)),
                 qPrintable(saveHomes.join(u'\n')));
        QVERIFY(found.games.contains(QDir::cleanPath(home + u"/Games/Fabrikam"_s)));
        QVERIFY(!found.games.contains(QDir::cleanPath(steam + u"/steamapps/common/Contoso"_s)));
    }

    // Each package is found where its player left it and named as the runner it is: BUILD.txt tells
    // the NVIDIA build from the AMD one.
    void findsEachKind()
    {
        const auto found = RunnerDetect::scan(m_pc.places, specs());
        QVERIFY(!found.cancelled);

        const auto* larp = byId(found, u"larp"_s);
        QVERIFY(larp);
        QCOMPARE(larp->folder, m_pc.larp);
        // the catalog's program is Larp/bin/larp.exe: the folder above Larp\ plays {installDir}
        QCOMPARE(larp->program, m_pc.larpProgram);
        QCOMPARE(larp->home, m_pc.larp);
        QVERIFY(larp->cache.isEmpty());
        QCOMPARE(larp->version, QString::fromLatin1(Runners::kCustomVersion));
        QVERIFY(!larp->pinned);
        QCOMPARE(larp->saves, 1);

        const auto* amd = byId(found, u"larp-amd"_s, m_pc.larpAmd);
        QVERIFY(amd);
        QCOMPARE(amd->program, m_pc.larpAmdProgram);
        QCOMPARE(amd->home, m_pc.larpAmd);
        QCOMPARE(amd->saves, 1);

        // an earlier XSEmu copy's runner folder says what it holds in its install record
        const auto* older = byId(found, u"larp-amd"_s, m_pc.older);
        QVERIFY(older);
        QCOMPARE(older->program, m_pc.older + u"/app"_s);
        QCOMPARE(older->home, m_pc.older);
        QCOMPARE(older->version, u"v1.2.2-amd"_s);
        QVERIFY(!older->pinned);

        // the launcher's own runner folder is not an install found on the PC
        for (const auto& i : found.installs)
            QVERIFY2(!i.folder.startsWith(m_pc.runners), qPrintable(i.folder));
        QCOMPARE(found.installs.size(), 3);

        // the game in a games folder, and the one larp's options.ini names far below any searched level
        QVERIFY(found.games.contains(m_pc.foundGame));
        QVERIFY(found.games.contains(m_pc.configuredGame));

        // every data folder with saves: the found installs' homes and the one an older runner left
        QStringList data;
        for (const auto& home : found.saves)
            data << home.data;
        QVERIFY(data.contains(m_pc.larp + u"/data"_s));
        QVERIFY(data.contains(m_pc.larpAmd + u"/data"_s));
        QVERIFY(data.contains(m_pc.localAppData + u"/victory/data"_s));
        QVERIFY(data.contains(m_pc.older + u"/data"_s));
        QCOMPARE(data.size(), 4);
    }

    // vodka-rdna keeps its saves under its own app folder: they are found to import (copied, never
    // moved), without an install of it on this PC.
    void findsVodkaRdnaSaves()
    {
        QTemporaryDir own;
        QVERIFY(own.isValid());
        const Pc pc = buildPc(own);
        const QString data = pc.appData + u"/app.vglalala.vodka-rdna/data"_s;
        QVERIFY(save(data, slot(u"slot_5"_s, "rdna")));
        const auto found = RunnerDetect::scan(pc.places, specs());
        const QString label = u"vodka-rdna in %1"_s.arg(QDir::toNativeSeparators(pc.appData + u"/app.vglalala.vodka-rdna"_s));
        bool seen = false;
        for (const auto& home : found.saves)
            seen = seen || (home.data == data && home.label == label && home.saves > 0);
        QVERIFY(seen);
        QVERIFY(!byId(found, u"vodka-rdna"_s));
    }

    // vodka-rdna's package is VODKA's layout with its own play.ps1 (or its README), and each is named as
    // itself. Its launcher keeps its home in its own app data folder, whose config names the game folder,
    // or beside it when its config is there; play.ps1 keeps the game's program in play.txt beside vodka.exe.
    void tellsVodkaRdnaFromVodka()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto at = [&root](const QString& rel) { return QDir::cleanPath(root.filePath(rel)); };
        RunnerDetect::Places places;
        places.shallow = {at(u"Downloads"_s)};
        places.appData = at(u"AppData/Roaming"_s);
        places.localAppData = at(u"AppData/Local"_s);
        const QString vodka = at(u"Downloads/vodka"_s);
        const QString rdna = at(u"Downloads/vodka-rdna"_s);
        const QString portable = at(u"Downloads/vodka-rdna-portable"_s);
        for (const QString& pkg : {vodka, rdna, portable}) {
            QVERIFY(put(pkg + u"/vodka.exe"_s, "vodka stand-in"));
            QVERIFY(put(pkg + u"/vodka-launcher.exe"_s, ""));
        }
        QVERIFY(put(rdna + u"/play.ps1"_s, ""));
        QVERIFY(put(portable + u"/README.md"_s, "# vodka-rdna\n"));
        const QString launcherGame = at(u"F/Elsewhere/rdna/game"_s);
        const QString playedGame = at(u"G/Played/from/play"_s);
        QVERIFY(game(launcherGame) && game(playedGame));
        const QJsonObject paths{{u"gameDir"_s, QDir::toNativeSeparators(launcherGame)}};
        QVERIFY(put(places.appData + u"/app.vglalala.vodka-rdna/launcher-config.json"_s, QJsonDocument(QJsonObject{{u"paths"_s, paths}}).toJson()));
        QVERIFY(save(places.appData + u"/app.vglalala.vodka-rdna/data"_s, slot(u"slot_1"_s, "vodka-rdna")));
        QVERIFY(put(portable + u"/launcher-config.json"_s, "{}"));
        QVERIFY(save(portable + u"/data"_s, slot(u"slot_2"_s, "portable")));
        QVERIFY(put(portable + u"/play.txt"_s, "\xEF\xBB\xBF" + QDir::toNativeSeparators(playedGame + u"/game.exe"_s).toUtf8() + "\r\n"));

        const auto found = RunnerDetect::scan(places, specs());
        QCOMPARE(found.installs.size(), 3);
        const auto* v = byId(found, u"vodka"_s);
        QVERIFY(v);
        QCOMPARE(v->folder, vodka);
        QCOMPARE(v->home, vodka);
        const auto* r = byId(found, u"vodka-rdna"_s, rdna);
        QVERIFY(r);
        QCOMPARE(r->program, rdna);
        QCOMPARE(r->home, places.appData + u"/app.vglalala.vodka-rdna"_s);
        QCOMPARE(r->saves, 1);
        const auto* p = byId(found, u"vodka-rdna"_s, portable);
        QVERIFY(p);
        QCOMPARE(p->home, portable);
        QCOMPARE(p->saves, 1);
        QVERIFY(found.games.contains(launcherGame));
        QVERIFY(found.games.contains(playedGame));
        QStringList data;
        for (const auto& home : found.saves)
            data << home.data;
        QVERIFY(data.contains(places.appData + u"/app.vglalala.vodka-rdna/data"_s));
        QVERIFY(data.contains(portable + u"/data"_s));
        QCOMPARE(data.size(), 2);
    }

    // Vodka Continued's package is found by its own program, vodka-continued.exe, beside its own launcher. That
    // launcher keeps VODKA's app id, so its home is VODKA's app data folder, whose config names the game folder,
    // or beside it when its config is there (a portable install). A VODKA folder it was unpacked over, as its
    // README asks, is one install, found as Vodka Continued with that home.
    void findsVodkaContinued()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto at = [&root](const QString& rel) { return QDir::cleanPath(root.filePath(rel)); };
        RunnerDetect::Places places;
        places.shallow = {at(u"Downloads"_s)};
        places.appData = at(u"AppData/Roaming"_s);
        places.localAppData = at(u"AppData/Local"_s);
        const QString continued = at(u"Downloads/vodka-continued"_s);
        const QString over = at(u"Downloads/vodka"_s);
        const QString portable = at(u"Downloads/vodka-continued-portable"_s);
        for (const QString& pkg : {continued, over, portable}) {
            QVERIFY(put(pkg + u"/vodka-continued.exe"_s, "vodka-continued stand-in"));
            QVERIFY(put(pkg + u"/vodka-continued-launcher.exe"_s, ""));
        }
        QVERIFY(put(over + u"/vodka.exe"_s, "vodka stand-in"));
        QVERIFY(put(over + u"/vodka-launcher.exe"_s, ""));
        const QString launcherGame = at(u"F/Elsewhere/continued/game"_s);
        QVERIFY(game(launcherGame));
        const QJsonObject paths{{u"gameDir"_s, QDir::toNativeSeparators(launcherGame)}};
        QVERIFY(put(places.appData + u"/app.skuza.vodka/launcher-config.json"_s, QJsonDocument(QJsonObject{{u"paths"_s, paths}}).toJson()));
        QVERIFY(save(places.appData + u"/app.skuza.vodka/data"_s, slot(u"slot_1"_s, "continued")));
        QVERIFY(put(portable + u"/launcher-config.json"_s, "{}"));
        QVERIFY(save(portable + u"/data"_s, slot(u"slot_2"_s, "portable")));

        const auto found = RunnerDetect::scan(places, specs());
        QCOMPARE(found.installs.size(), 3);
        const auto* c = byId(found, u"vodka-continued"_s, continued);
        QVERIFY(c);
        QCOMPARE(c->program, continued);
        QCOMPARE(c->executable, continued + u"/vodka-continued.exe"_s);
        QCOMPARE(c->home, places.appData + u"/app.skuza.vodka"_s);
        QCOMPARE(c->saves, 1);
        const auto* o = byId(found, u"vodka-continued"_s, over);
        QVERIFY(o);
        QCOMPARE(o->home, places.appData + u"/app.skuza.vodka"_s);
        QCOMPARE(o->executable, over + u"/vodka-continued.exe"_s);
        QVERIFY(!byId(found, u"vodka"_s));
        const auto* p = byId(found, u"vodka-continued"_s, portable);
        QVERIFY(p);
        QCOMPARE(p->home, portable);
        QCOMPARE(p->saves, 1);
        QVERIFY(found.games.contains(launcherGame));
        QStringList data;
        for (const auto& home : found.saves)
            data << home.data;
        QVERIFY(data.contains(places.appData + u"/app.skuza.vodka/data"_s));
        QVERIFY(data.contains(portable + u"/data"_s));
        QCOMPARE(data.size(), 2);
    }

    // A package whose BUILD.txt names neither build is larp when it carries LarpCity's controls file.
    void tellsThePackagesApart()
    {
        const QString plain = m_temp.filePath(u"plain/Larp"_s);
        put(plain + u"/bin/larp.exe"_s, "another larp");
        put(plain + u"/controls.example.ini"_s, "");
        const auto nvidia = RunnerDetect::identify(plain + u"/bin/larp.exe"_s, m_pc.places, specs());
        QVERIFY(nvidia);
        QCOMPARE(nvidia->runnerId, u"larp"_s);
        put(plain + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.4 (Windows AMD)\n");
        const auto amd = RunnerDetect::identify(plain + u"/bin/larp.exe"_s, m_pc.places, specs());
        QVERIFY(amd);
        QCOMPARE(amd->runnerId, u"larp-amd"_s);
    }

    // LarpCity's Intel Arc package (BUILD.txt: "Windows Intel Arc") is larp-arc, never larp, even though
    // it carries controls.example.ini and no "AMD"; the NVIDIA and AMD packages stay what they were.
    void anArcPackageIsNotLarp()
    {
        const QString arc = m_temp.filePath(u"arc/Larp"_s);
        put(arc + u"/bin/larp.exe"_s, "arc stand-in");
        put(arc + u"/controls.example.ini"_s, "");
        put(arc + u"/BUILD.txt"_s, "LarpCity v1.3.1 - Windows Intel Arc (FULL)\nBranch: release/arc-v1.3.1\n");
        const auto found = RunnerDetect::identify(arc + u"/bin/larp.exe"_s, m_pc.places, specs());
        QVERIFY(found);
        QCOMPARE(found->runnerId, u"larp-arc"_s);
        for (const auto& [text, id] : {std::pair{"LarpCity v1.3.1 - Windows NVIDIA (FULL)\n", u"larp"_s},
                                       std::pair{"LarpCity v1.3.1 - Windows AMD (FULL)\n", u"larp-amd"_s}}) {
            put(arc + u"/BUILD.txt"_s, text);
            const auto other = RunnerDetect::identify(arc + u"/bin/larp.exe"_s, m_pc.places, specs());
            QVERIFY(other);
            QCOMPARE(other->runnerId, id);
        }
    }

    // A program whose SHA-256 is the catalog's is the pinned version, and the hash wins over every mark.
    void pinnedProgramsMatch()
    {
        const QString larpSha = sha(read(m_pc.larp + u"/bin/larp.exe"_s));
        Catalog catalog([&](RunnerSpec& r) {
            if (r.id == u"larp"_s)
                r.fileSha256 = {{u"Larp/bin/larp.exe"_s, larpSha}};
        });
        const auto found = RunnerDetect::scan(m_pc.places, specs());
        const auto* larp = byId(found, u"larp"_s);
        QVERIFY(larp && larp->pinned);
        QCOMPARE(larp->version, Runners::find(u"larp"_s)->pinnedVersion());
        // the AMD package with larp's program is larp
        const QString amd = m_temp.filePath(u"amd-with-larp/Larp"_s);
        put(amd + u"/bin/larp.exe"_s, read(m_pc.larp + u"/bin/larp.exe"_s));
        put(amd + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.4 (Windows AMD)\n");
        const auto swapped = RunnerDetect::identify(amd + u"/bin/larp.exe"_s, m_pc.places, specs());
        QVERIFY(swapped);
        QCOMPARE(swapped->runnerId, u"larp"_s);
        QVERIFY(swapped->pinned);
    }

    void cancels()
    {
        std::atomic_bool stop{true};
        const auto found = RunnerDetect::scan(m_pc.places, specs(), &stop);
        QVERIFY(found.cancelled);
        QVERIFY(found.installs.isEmpty());
    }

    // "Scan a folder…" walks deeper than the known places.
    void scansAPickedFolder()
    {
        const QString deep = m_temp.filePath(u"F/a/b/c/larp-amd/Larp"_s);
        put(deep + u"/bin/larp.exe"_s, "larp-amd stand-in");
        put(deep + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.4 (Windows AMD)\n");
        RunnerDetect::Places places = m_pc.places;
        places.shallow = {m_temp.filePath(u"F"_s)};
        places.drives.clear();
        QVERIFY(RunnerDetect::scan(places, specs()).installs.isEmpty());
        const auto found = RunnerDetect::scan(places, specs(), nullptr, RunnerDetect::kFolderDepth);
        QVERIFY(byId(found, u"larp-amd"_s, QDir::cleanPath(deep)));
    }

    // Use in place: installed where it is, its saves, settings and cache where they were; an uninstall
    // removes only the launcher's records.
    void usesAnInstallInPlace()
    {
        AppSettings settings(m_temp.filePath(u"settings.ini"_s));
        RunnerManager runners;
        runners.setSettings(&settings);
        const auto found = RunnerDetect::scan(m_pc.places, specs());
        const auto* larp = byId(found, u"larp"_s);
        QVERIFY(larp);
        QString error;
        QSignalSpy adopted(&runners, &RunnerManager::adopted);
        // nothing is adopted until the player accepts the terms its files come under
        QVERIFY(!runners.adopt(*larp, RunnerManager::Adoption::InPlace, &error));
        QVERIFY2(error.contains(u"Accept the terms"_s), qPrintable(error));
        QVERIFY(!runners.hasInstall(u"larp"_s));
        runners.acceptTerms((*larp).runnerId, runners.spec((*larp).runnerId)->termsKey());
        QVERIFY2(runners.adopt(*larp, RunnerManager::Adoption::InPlace, &error), qPrintable(error));
        QCOMPARE(adopted.count(), 1);

        const auto status = runners.status(u"larp"_s);
        // a custom version is offered the pin
        QCOMPARE(status.state, runners.spec(u"larp"_s)->isPinned() ? RunnerManager::State::UpdateAvailable : RunnerManager::State::Installed);
        QCOMPARE(status.installedVersion, QString::fromLatin1(Runners::kCustomVersion));
        QCOMPARE(QDir::cleanPath(status.executable), m_pc.larp + u"/bin/larp.exe"_s);
        QCOMPARE(status.adoptedProgram, m_pc.larp);
        QVERIFY(runners.isRunnable(u"larp"_s));

        const RunnerSpec& spec = *runners.spec(u"larp"_s);
        QCOMPARE(QDir::cleanPath(spec.installDir()), m_pc.larpProgram);
        QCOMPARE(env(spec, u"LARP_DATA_DIR"_s), m_pc.larp + u"/data"_s);
        QCOMPARE(env(spec, u"LARP_CACHE_DIR"_s), m_pc.larp + u"/cache"_s);
        QCOMPARE(env(spec, u"LARP_DLSS_PATH"_s), m_pc.larp + u"/bin/dlss"_s);
        QCOMPARE(QDir::cleanPath(spec.resolvedCacheDir()), m_pc.larp + u"/cache"_s);

        // its first run here empties nothing of the cache it made
        QVERIFY(spec.clearCachesOfOtherVersions().isEmpty());
        QVERIFY(QFileInfo::exists(m_pc.larp + u"/cache/shaders/a.bin"_s));

        // its saves are the runner's own: the save sync reads and writes them where they are
        const auto targets = SaveTransfer::targets(kTitle, settings, {&spec});
        QCOMPARE(QDir::cleanPath(targets.first().root), QDir::cleanPath(m_pc.larp + u"/data/"_s + kProfile));

        // the launcher never moves or rolls back the player's folder
        QVERIFY(!runners.relocate(u"larp"_s, m_temp.filePath(u"elsewhere"_s), RunnerManager::Relocation::Move, &error));
        QVERIFY(!runners.rollback(u"larp"_s, &error));

        QSignalSpy gone(&runners, &RunnerManager::uninstalled);
        QVERIFY2(runners.uninstall(u"larp"_s, &error), qPrintable(error));
        QVERIFY(gone.wait(10000));
        QVERIFY(gone.first().at(1).toBool());
        QVERIFY(!runners.hasInstall(u"larp"_s));
        QVERIFY(!Paths::adoptedRunner(u"larp"_s));
        for (const QString& kept : {u"/bin/larp.exe"_s, u"/options.ini"_s, u"/cache/shaders/a.bin"_s, u"/data/"_s + kProfile})
            QVERIFY2(QFileInfo::exists(m_pc.larp + kept), qPrintable(kept));
        QCOMPARE(QDir::cleanPath(runners.spec(u"larp"_s)->installDir()), QDir::cleanPath(m_pc.runners + u"/larp/app"_s));
    }

    // Copy into XSEmu: the package as the catalog lays it out, its saves and cache beside it; the
    // original stays as it was.
    void copiesAnInstall()
    {
        AppSettings settings(m_temp.filePath(u"settings.ini"_s));
        RunnerManager runners;
        runners.setSettings(&settings);
        const auto found = RunnerDetect::scan(m_pc.places, specs());
        const auto* amd = byId(found, u"larp-amd"_s, m_pc.larpAmd);
        QVERIFY(amd);
        QSignalSpy adopted(&runners, &RunnerManager::adopted);
        QString error;
        runners.acceptTerms(amd->runnerId, runners.spec(amd->runnerId)->termsKey());
        QVERIFY2(runners.adopt(*amd, RunnerManager::Adoption::Copy, &error), qPrintable(error));
        QCOMPARE(runners.status(u"larp-amd"_s).state, RunnerManager::State::Installing);
        QVERIFY(!runners.busyReason(u"larp-amd"_s).isEmpty());
        QVERIFY(adopted.wait(20000));
        QVERIFY2(adopted.first().at(1).toBool(), qPrintable(adopted.first().at(2).toString()));
        const QString own = m_pc.runners + u"/larp-amd"_s;
        const auto status = runners.status(u"larp-amd"_s);
        QCOMPARE(QDir::cleanPath(status.executable), own + u"/app/Larp/bin/larp.exe"_s);
        QVERIFY(status.adoptedProgram.isEmpty());
        QCOMPARE(read(status.executable), QByteArray("larp-amd stand-in"));
        QVERIFY(QFileInfo::exists(own + u"/data/"_s + kProfile));
        QCOMPARE(read(own + u"/cache/pipelines/p.bin"_s), QByteArray("pipelines"));
        const RunnerSpec& spec = *runners.spec(u"larp-amd"_s);
        QCOMPARE(env(spec, u"LARP_DATA_DIR"_s), own + u"/data"_s);
        // nothing of the original moved
        QVERIFY(QFileInfo::exists(m_pc.larpAmd + u"/bin/larp.exe"_s));
        QVERIFY(QFileInfo::exists(m_pc.larpAmd + u"/data/"_s + kProfile));
        QVERIFY(QFileInfo::exists(m_pc.larpAmd + u"/cache/pipelines/p.bin"_s));
        // a second adoption of an installed runner is refused
        QVERIFY(!runners.adopt(*amd, RunnerManager::Adoption::InPlace, &error));
    }

    // An earlier XSEmu copy's runner folder copies as it is laid out: its app\ is the program, its data folder
    // the saves.
    void copiesAnEarlierXsemuFolder()
    {
        AppSettings settings(m_temp.filePath(u"settings.ini"_s));
        RunnerManager runners;
        runners.setSettings(&settings);
        const auto found = RunnerDetect::scan(m_pc.places, specs());
        const auto* older = byId(found, u"larp-amd"_s, m_pc.older);
        QVERIFY(older);
        QSignalSpy adopted(&runners, &RunnerManager::adopted);
        QString error;
        runners.acceptTerms((*older).runnerId, runners.spec((*older).runnerId)->termsKey());
        QVERIFY2(runners.adopt(*older, RunnerManager::Adoption::Copy, &error), qPrintable(error));
        QVERIFY(adopted.wait(20000));
        QVERIFY2(adopted.first().at(1).toBool(), qPrintable(adopted.first().at(2).toString()));
        const QString own = m_pc.runners + u"/larp-amd"_s;
        QCOMPARE(QDir::cleanPath(runners.status(u"larp-amd"_s).executable), own + u"/app/Larp/bin/larp.exe"_s);
        QCOMPARE(read(own + u"/app/Larp/bin/larp.exe"_s), QByteArray("older stand-in"));
        QVERIFY(QFileInfo::exists(own + u"/data/"_s + kProfile));
        QCOMPARE(runners.status(u"larp-amd"_s).installedVersion, u"v1.2.2-amd"_s);
        QVERIFY(QFileInfo::exists(m_pc.older + u"/app/Larp/bin/larp.exe"_s));
    }

    // Cancel stops a copy between files and takes away what it made; the original is untouched.
    void cancelStopsACopy()
    {
        const QString big = m_temp.filePath(u"big/Larp"_s);
        put(big + u"/bin/larp.exe"_s, "larp-amd stand-in");
        put(big + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.4 (Windows AMD)\n");
        for (int i = 0; i < 3000; ++i)
            put(big + u"/cache/shaders/"_s + QString::number(i) + u".bin"_s, QByteArray(256, 'x'));
        AppSettings settings(m_temp.filePath(u"settings.ini"_s));
        RunnerManager runners;
        runners.setSettings(&settings);
        const auto found = RunnerDetect::identify(big + u"/bin/larp.exe"_s, m_pc.places, specs());
        QVERIFY(found && found->runnerId == u"larp-amd"_s);
        QSignalSpy adopted(&runners, &RunnerManager::adopted);
        QString error;
        runners.acceptTerms((*found).runnerId, runners.spec((*found).runnerId)->termsKey());
        QVERIFY2(runners.adopt(*found, RunnerManager::Adoption::Copy, &error), qPrintable(error));
        runners.cancel();
        QVERIFY(adopted.wait(20000));
        QVERIFY(!adopted.first().at(1).toBool());
        QVERIFY(adopted.first().at(2).toString().isEmpty()); // stopped by the player: no error to show
        QVERIFY(!runners.hasInstall(u"larp-amd"_s));
        QVERIFY(runners.busyReason(u"larp-amd"_s).isEmpty());
        const QString own = m_pc.runners + u"/larp-amd"_s;
        for (const QString& made : {u"/app"_s, u"/app.part"_s, u"/cache"_s, u"/cache.part"_s})
            QVERIFY2(!QFileInfo::exists(own + made), qPrintable(made));
        QVERIFY(QFileInfo::exists(big + u"/cache/shaders/2999.bin"_s));
        QVERIFY(runners.status(u"larp-amd"_s).error.isEmpty());
    }

    // An install whose layout is not the catalog's cannot run in place, and says so.
    void refusesInPlaceForAnotherLayout()
    {
        AppSettings settings(m_temp.filePath(u"settings.ini"_s));
        RunnerManager runners;
        runners.setSettings(&settings);
        const QString renamed = m_temp.filePath(u"renamed/MyLarp"_s);
        put(renamed + u"/bin/larp.exe"_s, "renamed stand-in");
        put(renamed + u"/BUILD.txt"_s, "Larp Community Enhanced Fork v1.2.3 (Windows NVIDIA)\n");
        const auto found = RunnerDetect::identify(renamed + u"/bin/larp.exe"_s, m_pc.places, specs());
        QVERIFY(found);
        QCOMPARE(found->runnerId, u"larp"_s);
        QVERIFY(found->program.isEmpty());
        QString error;
        runners.acceptTerms((*found).runnerId, runners.spec((*found).runnerId)->termsKey());
        QVERIFY(!runners.adopt(*found, RunnerManager::Adoption::InPlace, &error));
        QVERIFY2(error.contains(u"Copy it into"_s), qPrintable(error));
        QVERIFY(!runners.hasInstall(u"larp"_s));
    }

    // An install used in place and older than the pin updates to the launcher's own copy and keeps its
    // saves, settings and cache: larp's catalog empties no cache at a version change.
    void updateKeepsTheData()
    {
        const QString asset = m_temp.filePath(u"assets/larp.exe"_s);
        put(asset, "the pinned larp");
        Catalog catalog([&](RunnerSpec& r) {
            if (r.id != u"larp"_s)
                return;
            r.linuxBuild.support = RunnerSpec::LinuxSupport::Supported;
            r.assetName = u"larp.exe"_s;
            r.assetUrl = QUrl::fromLocalFile(asset).toString();
            r.assetSha256 = sha(read(asset));
            r.fileSha256.clear();
            r.executable = u"larp.exe"_s;
        });
        const QString player = m_temp.filePath(u"player-larp"_s);
        put(player + u"/larp.exe"_s, "an older larp");
        put(player + u"/controls.example.ini"_s, "");
        put(player + u"/cache/shaders/old.bin"_s, "old translation");
        put(player + u"/cache/dstorage/keep.bin"_s, "kept");
        QVERIFY(save(player + u"/data"_s, slot(u"slot_1"_s, "progress")));
        AppSettings settings(m_temp.filePath(u"settings.ini"_s));
        RunnerManager runners;
        runners.setSettings(&settings);
        const auto found = RunnerDetect::identify(player + u"/larp.exe"_s, m_pc.places, specs());
        QVERIFY(found && found->runnerId == u"larp"_s && !found->pinned);
        QString error;
        runners.acceptTerms((*found).runnerId, runners.spec((*found).runnerId)->termsKey());
        QVERIFY2(runners.adopt(*found, RunnerManager::Adoption::InPlace, &error), qPrintable(error));
        QCOMPARE(runners.status(u"larp"_s).updateVersion, runners.spec(u"larp"_s)->pinnedVersion());

        QSignalSpy done(&runners, &RunnerManager::installFinished);
        QVERIFY2(runners.install(u"larp"_s, &error), qPrintable(error));
        QVERIFY(done.wait(30000));
        QVERIFY2(done.first().at(1).toBool(), qPrintable(done.first().at(2).toString()));
        const auto status = runners.status(u"larp"_s);
        QCOMPARE(status.state, RunnerManager::State::Installed);
        QCOMPARE(QDir::cleanPath(status.executable), m_pc.runners + u"/larp/app/larp.exe"_s);
        QVERIFY(status.adoptedProgram.isEmpty());
        QCOMPARE(status.adoptedHome, QDir::cleanPath(player));
        QCOMPARE(read(player + u"/larp.exe"_s), QByteArray("an older larp")); // never written to
        const RunnerSpec& spec = *runners.spec(u"larp"_s);
        QCOMPARE(env(spec, u"LARP_DATA_DIR"_s), QDir::cleanPath(player + u"/data"_s));
        QVERIFY(spec.clearCachesOfOtherVersions().isEmpty());
        QVERIFY(QFileInfo::exists(player + u"/cache/shaders/old.bin"_s)); // larp reuses its cache across versions
        QVERIFY(QFileInfo::exists(player + u"/cache/dstorage/keep.bin"_s));
        QVERIFY(QFileInfo::exists(player + u"/data/"_s + kProfile));

        QSignalSpy gone(&runners, &RunnerManager::uninstalled);
        QVERIFY(runners.uninstall(u"larp"_s, &error));
        QVERIFY(gone.wait(10000));
        QVERIFY(QFileInfo::exists(player + u"/data/"_s + kProfile));
    }

    // The saves of found installs are sources of the save sync: at Play the newest copy is converted
    // into the runner's folder, what it replaces is backed up, and the found folder is never written.
    void foundSavesReachTheSync()
    {
        AppSettings settings(m_temp.filePath(u"settings.ini"_s));
        const auto found = RunnerDetect::scan(m_pc.places, specs());
        QMap<QString, QString> homes;
        for (const auto& home : found.saves)
            homes.insert(home.label, home.data);
        settings.addFoundSaves(homes);
        settings.addFoundSaves(homes); // a second scan adds nothing
        QCOMPARE(settings.foundSaves().size(), 4);

        // the AMD runner the launcher installed has its own slot_1, older than the found larp's
        const RunnerSpec* amd = Runners::find(u"larp-amd"_s);
        const auto target = SaveTransfer::targets(kTitle, settings, {amd}).first();
        QVERIFY(save(QDir(Paths::runnerDir(amd->id)).filePath(u"data"_s), slot(u"slot_1"_s, "older in the runner")));
        const QList<SaveTransfer::Target> sources = SaveTransfer::retiredTargets(kTitle, settings, specs());
        const auto fromLarp = [this](const SaveTransfer::Target& t) { return QDir::cleanPath(t.root).startsWith(m_pc.larp + u"/data"_s); };
        QVERIFY(std::any_of(sources.cbegin(), sources.cend(), fromLarp));

        // the found copy is the newer one
        for (const auto& s : sources) {
            if (fromLarp(s))
                stamp(s.root, QDateTime::currentDateTimeUtc().addSecs(3600));
        }
        // the two copies differ and were never synced: the newer one wins when the player says so (the
        // dialog at Play), and the slot it replaces is backed up
        const auto plan = SaveSync::plan(kTitle, target, sources, m_launcherData);
        QVERIFY(plan.hasConflicts());
        // every found folder offers what it has: larp's slot_1 against the runner's own, the AMD package's
        // slot_2, the earlier XSEmu folder's slot_3 and the older runner's home's slot_4
        QCOMPARE(plan.steps.size(), 4);
        for (const auto& step : plan.steps) {
            if (step.container == u"slot_1"_s) {
                QCOMPARE(step.kind, SaveSync::Step::Kind::Conflict);
                const auto larpSource = std::find_if(sources.cbegin(), sources.cend(), fromLarp);
                QCOMPARE(step.source.runner, larpSource->runner);
            } else {
                QCOMPARE(step.kind, SaveSync::Step::Kind::Copy);
            }
        }
        const auto result = SaveSync::apply(plan, SaveSync::Resolve::Newest, m_launcherData);
        QVERIFY2(result.errors.isEmpty(), qPrintable(result.errors.join(u'\n')));
        QCOMPARE(result.copied.size(), 4);
        QCOMPARE(std::count_if(result.copied.cbegin(), result.copied.cend(), [](const SaveSync::Outcome& o) { return o.replaced; }), 1);
        QString error;
        const auto now = SaveStore::read(target.root, SaveStore::Format::Victory, u"slot_1"_s, &error);
        QVERIFY2(now, qPrintable(error));
        QCOMPARE(now->blobs.value(u"Save Game Data"_s), QByteArray("larp"));
        // the slot it replaced is in a backup
        QCOMPARE(SaveTransfer::backups(target, m_launcherData).size(), 1);
        // and the found copy is as it was
        const auto kept = SaveStore::read(QDir(m_pc.larp).filePath(u"data/"_s + kProfile), SaveStore::Format::Victory, u"slot_1"_s, &error);
        QVERIFY(kept && kept->blobs.value(u"Save Game Data"_s) == QByteArray("larp"));
    }

    // A runner the catalog no longer lists leaves its folder in the Runners folder: its saves are a source.
    void removedRunnersAreSources()
    {
        AppSettings settings(m_temp.filePath(u"settings.ini"_s));
        const QString left = m_pc.runners + u"/victory-nvidia"_s;
        put(left + u"/runner.json"_s, R"({"id": "victory-nvidia", "version": "v2026.11.29.04", "executable": "victory.exe"})");
        QVERIFY(save(left + u"/data"_s, slot(u"slot_9"_s, "removed")));
        const auto sources = SaveTransfer::retiredTargets(kTitle, settings, specs());
        const auto it = std::find_if(sources.cbegin(), sources.cend(), [](const SaveTransfer::Target& t) { return t.runner == u"removed:victory-nvidia"_s; });
        QVERIFY(it != sources.cend());
        QCOMPARE(QDir::cleanPath(it->root), QDir::cleanPath(left + u"/data/"_s + kProfile));
        QCOMPARE(SaveTransfer::retiredName(it->runner), u"victory-nvidia (removed)"_s);
        // a curated runner's own folder is not one
        QVERIFY(std::none_of(sources.cbegin(), sources.cend(), [](const SaveTransfer::Target& t) { return t.runner == u"removed:larp"_s; }));
    }
};

QTEST_MAIN(TestRunnerDetect)
#include "tst_runnerdetect.moc"
