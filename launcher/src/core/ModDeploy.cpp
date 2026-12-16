#include "ModDeploy.h"
#include "core/Language.h"

#include "Game.h"
#include "ModMenu.h"
#include "RunnerUpdate.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSaveFile>
#include <QSet>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

QString journalPath(const QString& root, const QString& game) { return QDir(root).filePath(QStringLiteral("applied/%1.json").arg(game)); }
QString backupDir(const QString& root, const QString& game) { return QDir(root).filePath(QStringLiteral("applied/%1-backup").arg(game)); }

bool writeJournal(const QString& path, const QJsonObject& o)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return f.commit();
}

// a folder undo() may delete whole: only ever <parent>/.xsemu-mods/<game>
bool isLinkedFolder(const QString& path, const QString& game)
{
    const QFileInfo info(path);
    return !path.isEmpty() && info.fileName() == game && QFileInfo(info.path()).fileName() == QLatin1String(".xsemu-mods");
}

QString exts(const QStringList& extensions)
{
    QStringList dotted;
    for (const QString& e : extensions)
        dotted << QLatin1Char('.') + e;
    return dotted.join(QStringLiteral(", "));
}

QString pluginFolder(const QString& into)
{
    QString rel = into;
    for (const QLatin1String root : {QLatin1String("{installDir}/"), QLatin1String("{runnerDir}/")}) {
        if (rel.startsWith(root))
            rel = rel.mid(root.size());
    }
    return QDir::toNativeSeparators(rel) + QDir::separator();
}

}

namespace ModDeploy {

Plan plan(const ModLibrary& library, const QString& game)
{
    Plan p;
    QMap<QString, QPair<QString, QString>> files;   // lowercase path -> {path, source}
    QMap<QString, QPair<QString, QString>> plugins; // lowercase name -> {name, source}
    QMap<QString, QStringList> owners;              // "f:"/"p:" + key -> mods in load order
    for (const ModSlot& slot : library.order(game)) {
        if (!slot.enabled)
            continue;
        const auto mod = library.mod(slot.id);
        if (!mod)
            continue;
        p.mods << mod->id;
        if (mod->preinstalled) {
            p.modMenu = true; // its files go beside the runner's program, not with the plugins
            p.menuAllowedOn = library.menuAllowedRunners();
            continue;
        }
        if (mod->plugin)
            p.pluginMods << mod->id;
        const QDir dir(library.filesDir(mod->id));
        for (const QString& f : mod->files) {
            const QString name = mod->plugin ? QFileInfo(f).fileName() : f;
            const QString key = name.toLower();
            (mod->plugin ? plugins : files).insert(key, {name, dir.filePath(f)});
            QStringList& who = owners[(mod->plugin ? QStringLiteral("p:") : QStringLiteral("f:")) + key];
            if (who.isEmpty() || who.last() != mod->id)
                who << mod->id;
        }
    }
    for (auto it = files.cbegin(); it != files.cend(); ++it)
        p.files << it.value();
    for (auto it = plugins.cbegin(); it != plugins.cend(); ++it)
        p.plugins << it.value();
    for (auto it = owners.cbegin(); it != owners.cend(); ++it) {
        if (it.value().size() < 2)
            continue;
        const QString key = it.key().mid(2);
        const auto& source = it.key().startsWith(QLatin1Char('p')) ? plugins : files;
        p.conflicts << Conflict{source.value(key).first, it.value()};
    }
    return p;
}

QString linkedFolder(const Game& game)
{
    const QFileInfo folder(game.folder);
    return QDir(folder.absolutePath()).filePath(QStringLiteral(".xsemu-mods/") + game.titleId());
}

#ifdef Q_OS_WIN
const QString kLinkingDrive = QStringLiteral("an NTFS drive");
#else
const QString kLinkingDrive = QStringLiteral("a file system that keeps hard links (such as ext4, Btrfs or XFS; not FAT or exFAT)");
#endif

bool hardLink(const QString& existing, const QString& link)
{
#ifdef Q_OS_WIN
    return CreateHardLinkW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(link).utf16()),
                           reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(existing).utf16()), nullptr)
           != 0;
#else
    return ::link(QFile::encodeName(existing).constData(), QFile::encodeName(link).constData()) == 0;
#endif
}

Applied apply(const RunnerSpec& spec, const Plan& plan, const QString& modsRoot, const Game& game,
              const QList<QPair<QString, QString>>& runnerTokens, const QString& runnerProgram)
{
    Applied a;
    a.gameFolder = game.folder;
    const QString id = game.titleId();
    bool menuStuck = false;
    // what any earlier run left, for any game: plugins of another game may sit in this runner's folder
    const QDir applied(QDir(modsRoot).filePath(QStringLiteral("applied")));
    for (const QFileInfo& f : applied.entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        if (ownerRunning(modsRoot, f.completeBaseName())) {
            a.error = XT("Another XSEmu Reloaded is playing a game with mods; close it before Play.");
            return a;
        }
        QString why;
        bool menuOnly = false;
        if (!undo(modsRoot, f.completeBaseName(), &why, &menuOnly)) {
            // XSEmu Reloaded: only the earlier run's mod menu is stuck (its xinput1_4.dll in use): the
            // game still starts, without the menu this time, and the next start takes it away
            if (menuOnly) {
                menuStuck = true;
                a.skipped << XT("The mod menu an earlier run put beside the runner could not be taken away yet, so this run plays without it: %1").arg(why);
                continue;
            }
            a.error = XT("The mods an earlier run put in place could not all be taken out: %1").arg(why);
            return a;
        }
    }
    // the mod menu: beside the runner's program, for larp, larp-amd, larp-arc and VODKA
    const QString programDir = runnerProgram.isEmpty() ? QString() : QFileInfo(runnerProgram).absolutePath();
    ModMenu::Package menuPackage;
    bool menu = false;
    // XSEmu Reloaded: on a runner it has not been tried with, the menu needs the player's own yes for it
    const bool untestedNo = plan.modMenu && ModMenu::untestedOn(spec.id) && !plan.menuAllowedOn.contains(spec.id);
    if (untestedNo)
        a.skipped << XT("The mod menu has not been tried with %1, so it plays without it. To use it anyway, turn on \u201CUse it with %1 too\u201D beside the menu on the Mods page.").arg(spec.name);
    const bool wantMenu = plan.modMenu && !untestedNo;
    if (menuStuck) {
        // the earlier run's menu is still there: nothing more is put in place or taken away this time
    } else if (ModMenu::appliesTo(spec.id) && !programDir.isEmpty() && QFileInfo(programDir).isDir()) {
        const bool haveMenu = ModMenu::readPackage(ModMenu::bundledDir(), &menuPackage, nullptr);
        const ModMenu::Status st = ModMenu::status(programDir, haveMenu ? &menuPackage : nullptr);
        if (st.byHand) {
            if (plan.modMenu)
                a.skipped << XT("A mod menu installed by hand is in %1's folder and plays as it is; Runners > %1 moves it to the launcher.").arg(spec.name);
        } else if (wantMenu && haveMenu) {
            menu = true;
        } else if (!wantMenu && st.state != ModMenu::State::NotInstalled) {
            // the earlier Install button's copy: off on the Mods page means off
            QString why;
            if (!ModMenu::remove(programDir, haveMenu ? &menuPackage : nullptr, &why))
                a.skipped << XT("The mod menu is off, but its files beside %1 could not be taken away: %2").arg(spec.name, why);
        } else if (wantMenu) {
            a.skipped << XT("This copy of the launcher does not carry the mod menu's package.");
        }
    } else if (plan.modMenu && !ModMenu::appliesTo(spec.id)) {
        a.skipped << XT("The mod menu plays only with larp and VODKA, so %1 plays without it.").arg(spec.name);
    }

    if (plan.files.isEmpty() && plan.plugins.isEmpty() && !menu)
        return a;
    const qsizetype others = plan.mods.size() - (plan.modMenu ? 1 : 0);
    bool linkFiles = false;
    QList<QPair<QString, QString>> plugins;
    if (!spec.mods.loadsMods()) {
        if (others > 0)
            a.skipped << XT("%1 doesn't load mods, so %2 plays without its %3 enabled.").arg(spec.name, game.title()).arg(others);
    } else {
        linkFiles = spec.mods.gameFiles && !plan.files.isEmpty();
        if (!spec.mods.gameFiles && !plan.files.isEmpty())
            a.skipped << XT("%1 doesn't load mods that replace game files; %2 of them are left out.").arg(spec.name).arg(plan.files.size());
        for (const auto& plugin : plan.plugins) {
            if (spec.mods.pluginsInto.isEmpty())
                continue;
            if (spec.mods.pluginExtensions.contains(QFileInfo(plugin.first).suffix().toLower()))
                plugins << plugin;
            else
                a.skipped << XT("%1 loads only %2 plugins, so %3 is left out.").arg(spec.name, exts(spec.mods.pluginExtensions), plugin.first);
        }
        if (spec.mods.pluginsInto.isEmpty() && !plan.plugins.isEmpty())
            a.skipped << XT("%1 doesn't load plugin mods; %2 of them are left out.").arg(spec.name).arg(plan.plugins.size());
    }
    if (!linkFiles && plugins.isEmpty() && !menu)
        return a;

    // the record first, so whatever happens next can be undone
    const QString linked = linkFiles ? linkedFolder(game) : QString();
    const QString into = plugins.isEmpty() ? QString() : QDir::cleanPath(RunnerSpec::expand(spec.mods.pluginsInto, runnerTokens));
    QJsonObject journal{{QStringLiteral("runner"), spec.id}, {QStringLiteral("linked"), linked}, {QStringLiteral("into"), into},
                        {QStringLiteral("pid"), QCoreApplication::applicationPid()},
                        {QStringLiteral("started"), QString::number(processStartedAt(QCoreApplication::applicationPid()))}};
    QJsonArray entries;
    for (const auto& plugin : std::as_const(plugins))
        entries.append(QJsonObject{{QStringLiteral("name"), plugin.first}, {QStringLiteral("original"), QFileInfo::exists(QDir(into).filePath(plugin.first))}});
    journal.insert(QStringLiteral("plugins"), entries);
    journal.insert(QStringLiteral("createdInto"), !into.isEmpty() && !QFileInfo::exists(into));
    journal.insert(QStringLiteral("modMenu"), menu ? programDir : QString());
    const QString record = journalPath(modsRoot, id);
    if (!writeJournal(record, journal)) {
        a.error = XT("Could not write %1.").arg(QDir::toNativeSeparators(record));
        return a;
    }
    const auto failed = [&](const QString& message) {
        QString undoError;
        undo(modsRoot, id, &undoError);
        a.error = undoError.isEmpty() ? message : message + QLatin1Char(' ') + undoError;
        a.gameFolder = game.folder;
        a.files = a.plugins = 0;
        a.modMenu = false;
        return a;
    };

    if (linkFiles) {
        QDir(linked).removeRecursively();
        if (!QDir().mkpath(linked))
            return failed(XT("Could not make %1 for the game's mods.").arg(QDir::toNativeSeparators(linked)));
        QMap<QString, QString> replaced; // lowercase path -> the game's own spelling, else the mod's
        for (const auto& file : plan.files)
            replaced.insert(file.first.toLower(), file.first);
        const QDir root(game.folder);
        QDirIterator it(game.folder, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo info = it.fileInfo();
            const QString rel = root.relativeFilePath(info.filePath());
            const QString to = QDir(linked).filePath(rel);
            if (info.isDir()) {
                QDir().mkpath(to);
                continue;
            }
            if (const auto r = replaced.find(rel.toLower()); r != replaced.end()) {
                r.value() = rel;
                continue;
            }
            QDir().mkpath(QFileInfo(to).absolutePath());
            if (!hardLink(info.isSymLink() ? info.canonicalFilePath() : info.filePath(), to))
                return failed(XT("Could not link %1 into %2: mods that replace game files need the game on %3 whose folder holding it can be written to.")
                                  .arg(QDir::toNativeSeparators(rel), QDir::toNativeSeparators(linked), kLinkingDrive));
        }
        for (const auto& file : plan.files) {
            const QString to = QDir(linked).filePath(replaced.value(file.first.toLower()));
            QDir().mkpath(QFileInfo(to).absolutePath());
            if (!hardLink(file.second, to) && !QFile::copy(file.second, to))
                return failed(XT("Could not put the mod file %1 into %2.").arg(QDir::toNativeSeparators(file.first), QDir::toNativeSeparators(linked)));
            ++a.files;
        }
        a.gameFolder = linked;
    }

    if (!plugins.isEmpty()) {
        const QString backup = backupDir(modsRoot, id);
        QDir().mkpath(into);
        for (const auto& plugin : std::as_const(plugins)) {
            const QString target = QDir(into).filePath(plugin.first);
            if (QFileInfo::exists(target)) {
                QDir().mkpath(backup);
                if (!QFile::rename(target, QDir(backup).filePath(plugin.first)))
                    return failed(XT("Could not move %1 aside for the plugin of that name.").arg(QDir::toNativeSeparators(target)));
            }
            if (!QFile::copy(plugin.second, target))
                return failed(XT("Could not copy the plugin %1 into %2.").arg(plugin.first, QDir::toNativeSeparators(into)));
            ++a.plugins;
        }
    }

    if (menu) {
        QString why, note;
        if (!ModMenu::install(menuPackage, programDir, &why, &note)) {
            // the menu is an extra: if it cannot be put there the game still starts, without it (the plugins and
            // game files above stay), and the reason goes to the run's log
            a.skipped << XT("Could not put the mod menu beside %1, so it plays without it: %2").arg(spec.name, why);
            if (!linkFiles && plugins.isEmpty()) {
                QString undoError;
                undo(modsRoot, id, &undoError);
            }
            return a;
        }
        a.modMenu = true;
        if (!note.isEmpty())
            a.notes << note;
        if (ModMenu::untestedOn(spec.id))
            a.notes << ModMenu::untestedNotice(spec.name);
    }
    return a;
}

bool undo(const QString& modsRoot, const QString& game, QString* error, bool* menuOnly)
{
    if (menuOnly)
        *menuOnly = false;
    const QString record = journalPath(modsRoot, game);
    if (!QFileInfo::exists(record))
        return true;
    if (ownerRunning(modsRoot, game)) {
        if (error)
            *error = QStringLiteral("another XSEmu Reloaded that is still running put them in place.");
        return false;
    }
    QFile f(record);
    const QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    f.close();
    if (o.isEmpty()) {
        if (error)
            *error = XT("%1 could not be read.").arg(QDir::toNativeSeparators(record));
        return false;
    }
    QStringList problems;
    const QString into = o.value(QLatin1String("into")).toString();
    const QString backup = backupDir(modsRoot, game);
    for (const QJsonValue& v : o.value(QLatin1String("plugins")).toArray()) {
        const QString name = v.toObject().value(QLatin1String("name")).toString();
        if (name.isEmpty() || into.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')))
            continue;
        const QString target = QDir(into).filePath(name);
        const QString kept = QDir(backup).filePath(name);
        if (QFileInfo::exists(kept)) {
            // XSEmu Reloaded: the runner's folder may be gone since (an uninstall, a reinstall); the
            // player's file still goes back, into the folder made again
            if (QFileInfo::exists(target) && !QFile::remove(target))
                problems << QStringLiteral("could not remove %1").arg(QDir::toNativeSeparators(target));
            else if (!QDir().mkpath(into) || !QFile::rename(kept, target))
                problems << QStringLiteral("could not put %1 back").arg(QDir::toNativeSeparators(target));
        } else if (!v.toObject().value(QLatin1String("original")).toBool() && QFileInfo::exists(target) && !QFile::remove(target)) {
            problems << QStringLiteral("could not remove %1").arg(QDir::toNativeSeparators(target));
        }
    }
    if (o.value(QLatin1String("createdInto")).toBool() && !into.isEmpty())
        QDir().rmdir(into);
    // the mod menu, while the launcher's record of it is there (a record of its own install)
    const QString programDir = o.value(QLatin1String("modMenu")).toString();
    QString menuProblem;
    if (!programDir.isEmpty() && QFileInfo::exists(QDir(programDir).filePath(ModMenu::recordPath()))) {
        QString why;
        if (!ModMenu::remove(programDir, nullptr, &why))
            menuProblem = XT("the mod menu beside the runner: %1").arg(why);
    }
    if (problems.isEmpty())
        QDir(backup).removeRecursively();
    const QString linked = o.value(QLatin1String("linked")).toString();
    if (!linked.isEmpty()) {
        if (!isLinkedFolder(linked, game))
            problems << XT("%1 is not a linked folder the launcher makes").arg(QDir::toNativeSeparators(linked));
        else if (QFileInfo::exists(linked) && !QDir(linked).removeRecursively())
            problems << QStringLiteral("could not remove %1").arg(QDir::toNativeSeparators(linked));
        else
            QDir().rmdir(QFileInfo(linked).path());
    }
    if (problems.isEmpty() && !menuProblem.isEmpty()) {
        // XSEmu Reloaded: all else is undone; the record keeps only the menu, under a name of its own so
        // a new run of this game can write its own record, and the next start tries it again
        const QString menuGame = game.endsWith(QLatin1String(".menu")) ? game : game + QStringLiteral(".menu");
        if (writeJournal(journalPath(modsRoot, menuGame), QJsonObject{{QStringLiteral("modMenu"), programDir}})) {
            if (menuGame != game)
                QFile::remove(record);
            if (menuOnly)
                *menuOnly = true;
        }
        if (error)
            *error = menuProblem + QLatin1Char('.');
        return false;
    }
    if (!menuProblem.isEmpty())
        problems << menuProblem;
    if (!problems.isEmpty()) {
        if (error)
            *error = problems.join(QStringLiteral("; ")) + QLatin1Char('.');
        return false;
    }
    QFile::remove(record);
    return true;
}

QStringList undoAll(const QString& modsRoot)
{
    QStringList left;
    const QDir dir(QDir(modsRoot).filePath(QStringLiteral("applied")));
    for (const QFileInfo& f : dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        if (!undo(modsRoot, f.completeBaseName()))
            left << f.completeBaseName();
    }
    return left;
}

qint64 processStartedAt(qint64 pid)
{
    if (pid <= 0)
        return 0;
#ifdef Q_OS_WIN
    // PROCESS_QUERY_LIMITED_INFORMATION is granted for the same user's processes at any integrity
    // level, so a launcher of this user (whose data this is) can always be read
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!h)
        return 0;
    FILETIME created{}, exited{}, kernel{}, user{};
    DWORD code = 0;
    const bool ok = GetProcessTimes(h, &created, &exited, &kernel, &user) && GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
    CloseHandle(h);
    return ok ? qint64((quint64(created.dwHighDateTime) << 32) | created.dwLowDateTime) : 0;
#else
    // field 22 of /proc/<pid>/stat, after the command name in parentheses: its start in clock ticks
    QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!stat.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray line = stat.readAll();
    const QList<QByteArray> fields = line.mid(line.lastIndexOf(')') + 2).split(' ');
    return fields.size() > 19 ? fields.at(19).toLongLong() : 0;
#endif
}

bool ownerRunning(const QString& modsRoot, const QString& game)
{
    QFile f(journalPath(modsRoot, game));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const qint64 pid = qint64(o.value(QLatin1String("pid")).toDouble());
    const qint64 started = o.value(QLatin1String("started")).toString().toLongLong(); // a string: a FILETIME does not fit a double
    // the pid alone may belong to another program by now (a reboot, a crash long ago): it is the
    // launcher that wrote the record only while the process with that pid started when it did
    return pid != QCoreApplication::applicationPid() && started != 0 && processStartedAt(pid) == started;
}

QString appliedFor(const QString& modsRoot, const QString& game)
{
    QFile f(journalPath(modsRoot, game));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String("runner")).toString();
}

QString describe(const RunnerSpec& spec)
{
    const RunnerSpec::ModLoading& m = spec.mods;
    QString text;
    if (!m.loadsMods())
        text = XT("This runner doesn't load mods.");
    else if (m.gameFiles && !m.pluginsInto.isEmpty())
        text = XT("Mods that replace game files play from a linked copy of the game's folder; plugin mods (%1) go in its %2 folder for the run.")
                   .arg(exts(m.pluginExtensions), pluginFolder(m.pluginsInto));
    else if (m.gameFiles)
        text = XT("Mods that replace game files play from a linked copy of the game's folder. It loads no plugin mods.");
    else
        text = XT("Plugin mods (%1) go in its %2 folder for the run. It loads no mods that replace game files.")
                   .arg(exts(m.pluginExtensions), pluginFolder(m.pluginsInto));
    return m.note.isEmpty() ? text : text + QLatin1Char(' ') + m.note;
}

bool isLarp(const RunnerSpec& spec)
{
    return spec.id == QLatin1String("larp") || spec.id.startsWith(QLatin1String("larp-"));
}

namespace {

bool isModFile(const QString& name)
{
    return name.endsWith(QLatin1String(".dll"), Qt::CaseInsensitive) || name.endsWith(QLatin1String(".asi"), Qt::CaseInsensitive);
}

QStringList modFilesIn(const QString& dir)
{
    QStringList out;
    if (dir.isEmpty())
        return out;
    for (const QString& name : QDir(dir).entryList(QDir::Files | QDir::Hidden | QDir::System, QDir::Name)) {
        if (isModFile(name))
            out << name;
    }
    return out;
}

QString globalModsDir(const LarpLoader& loader)
{
    return loader.localAppData.isEmpty() ? QString() : QDir(loader.localAppData).filePath(QStringLiteral("larp/mods"));
}

// v1.2.6 is the first larp that leaves an .asi beside ViceHook.dll to ViceHook (ASI_HOSTS)
bool leavesAsiToHost(const QString& version)
{
    if (version.isEmpty())
        return true; // unknown: do not warn
    return !RunnerUpdate::isNewerTag(QStringLiteral("v1.2.6-rc.1"), version);
}

}

QStringList loaderWarnings(const RunnerSpec& spec, const Plan& plan, const LarpLoader& loader)
{
    QStringList out;
    if (!isLarp(spec))
        return out;
    QSet<QString> ours;
    bool asi = false;
    bool host = false;
    bool winmm = false;
    for (const auto& [name, from] : plan.plugins) {
        ours.insert(name.toLower());
        asi = asi || name.endsWith(QLatin1String(".asi"), Qt::CaseInsensitive);
        host = host || name.compare(QLatin1String("ViceHook.dll"), Qt::CaseInsensitive) == 0;
        winmm = winmm || name.compare(QLatin1String("winmm.dll"), Qt::CaseInsensitive) == 0
                || name.compare(QLatin1String("MFGUnlocker.dll"), Qt::CaseInsensitive) == 0;
    }
    // the folders larp looks in after <Larp>\mods, where the launcher puts plugins
    const QString exeDir = loader.program.isEmpty() ? QString() : QFileInfo(loader.program).absolutePath();
    const QString binMods = exeDir.isEmpty() ? QString() : QDir(exeDir).filePath(QStringLiteral("mods"));
    const QString global = globalModsDir(loader);
    for (const QString& dir : {binMods, global}) {
        for (const QString& name : modFilesIn(dir)) {
            if (ours.contains(name.toLower()))
                out << XT("larp skips %1 in %2: a mod of this game has a file of the same name, which loads first.")
                           .arg(name, QDir::toNativeSeparators(dir));
        }
    }
    const QStringList globalFiles = modFilesIn(global);
    if (!globalFiles.isEmpty())
        out << XT("larp also loads %1 file(s) from %2 in every game, outside the launcher's mods: %3.")
                   .arg(globalFiles.size())
                   .arg(QDir::toNativeSeparators(global), globalFiles.join(QStringLiteral(", ")));
    const bool winmmBeside = !exeDir.isEmpty() && QFileInfo::exists(QDir(exeDir).filePath(QStringLiteral("winmm.dll")));
    if (loader.mfgUnlocker && (winmm || winmmBeside))
        out << XT("The multi frame generation unlocker is on and a winmm.dll or MFGUnlocker.dll is there too: larp may load the wrong one. Keep only one of them.");
    if (host && asi && !leavesAsiToHost(loader.version))
        out << XT("This larp (%1) loads every .asi itself, also the ones ViceHook.dll loads, so they may run twice or fail: ViceHook plugins need larp v1.2.6 or newer.")
                   .arg(loader.version);
    return out;
}

QStringList larpLoads(const Plan& plan, bool modMenu, const LarpLoader& loader)
{
    QStringList out;
    if (modMenu)
        out << QStringLiteral("mod menu (xinput1_4.dll, shvi)");
    for (const auto& [name, from] : plan.plugins)
        out << QStringLiteral("plugin %1").arg(name);
    const QString exeDir = loader.program.isEmpty() ? QString() : QFileInfo(loader.program).absolutePath();
    if (!exeDir.isEmpty() && QFileInfo::exists(QDir(exeDir).filePath(QStringLiteral("winmm.dll"))))
        out << QStringLiteral("winmm.dll beside larp.exe");
    if (!exeDir.isEmpty()) {
        for (const QString& name : modFilesIn(QDir(exeDir).filePath(QStringLiteral("mods"))))
            out << QStringLiteral("bin\\mods\\%1").arg(name);
    }
    for (const QString& name : modFilesIn(globalModsDir(loader)))
        out << QStringLiteral("%LOCALAPPDATA%\\larp\\mods\\%1").arg(name);
    return out;
}

}
