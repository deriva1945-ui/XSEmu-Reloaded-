#include "core/SaveSnapshots.h"

#include "core/CopyVerify.h"
#include "core/Language.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSysInfo>

#include <algorithm>

namespace SaveSnapshots {

namespace {

const QString kStamp = QStringLiteral("yyyyMMdd-HHmmss");

bool hasFiles(const QString& dir)
{
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    return it.hasNext();
}

bool safeName(const QString& name)
{
    return !name.isEmpty() && !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\')) && !name.startsWith(QLatin1Char('.'));
}

QJsonObject metaOf(const QString& folder)
{
    QFile in(QDir(folder).filePath(QStringLiteral("snapshot.json")));
    return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
}

QList<Snapshot> listOf(const QString& gameDir, const QString& game)
{
    QList<Snapshot> out;
    const QDir g(gameDir);
    for (const QString& runner : g.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir r(g.filePath(runner));
        for (const QString& stamp : r.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (stamp.endsWith(QLatin1String(".part")))
                continue;
            QFile f(r.filePath(stamp + QStringLiteral("/snapshot.json")));
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            Snapshot s;
            s.path = QDir::cleanPath(r.filePath(stamp));
            s.game = game;
            s.runner = runner;
            s.saves = o.value(QLatin1String("saves")).toString();
            s.reason = o.value(QLatin1String("reason")).toString();
            s.at = QDateTime::fromString(stamp.left(15), kStamp);
            for (const QJsonValue& v : o.value(QLatin1String("extra")).toArray())
                s.extra << v.toString();
            s.bytes = o.value(QLatin1String("bytes")).toInteger();
            s.tag = o.value(QLatin1String("tag")).toString();
            s.pinned = o.value(QLatin1String("pinned")).toBool();
            s.host = o.value(QLatin1String("host")).toString();
            s.fromCloud = o.value(QLatin1String("fromCloud")).toBool();
            if (s.at.isValid())
                out << s;
        }
    }
    // two in the same second are <stamp> and <stamp>-2, -3...: the later one first
    const auto seq = [](const Snapshot& s) { return QFileInfo(s.path).fileName().mid(16).toInt(); };
    std::sort(out.begin(), out.end(), [&seq](const Snapshot& a, const Snapshot& b) { return a.at != b.at ? a.at > b.at : seq(a) > seq(b); });
    return out;
}

}

QString root(const QString& launcherData) { return QDir(launcherData).filePath(QStringLiteral("save-snapshots")); }

QString savesFolder(const QString& targetRoot)
{
    if (targetRoot.isEmpty())
        return {};
    const QString saves = QDir::cleanPath(targetRoot + QStringLiteral("/../.."));
    return QFileInfo(saves).fileName().compare(QLatin1String("saves"), Qt::CaseInsensitive) == 0 ? saves : QString();
}

bool take(const QString& launcherData, const QString& game, const QString& runner, const QString& saves, const QString& reason, QString* error, Snapshot* made,
          int keep, const QStringList& extraFiles)
{
    if (!safeName(game) || !safeName(runner)) {
        if (error)
            *error = XT("Not a game or runner the launcher knows.");
        return false;
    }
    if (saves.isEmpty() || !QFileInfo(saves).isDir() || !hasFiles(saves))
        return true;
    const QDir dir(QDir(root(launcherData)).filePath(game + QLatin1Char('/') + runner));
    // one clock reading: a second taken in the same second is <stamp>-2, then -3 (after the highest there)
    const QString base = QDateTime::currentDateTime().toString(kStamp);
    QString stamp = base;
    int highest = 0;
    for (const QString& name : dir.entryList({base + QLatin1Char('*')}, QDir::Dirs | QDir::NoDotAndDotDot))
        highest = qMax(highest, name.size() == base.size() ? 1 : name.mid(base.size() + 1).toInt());
    if (highest > 0)
        stamp = base + QStringLiteral("-%1").arg(highest + 1);
    const QString folder = dir.filePath(stamp);
    if (!CopyVerify::copyTree(saves, QDir(folder).filePath(QStringLiteral("saves")), {}, {}, nullptr, error)) {
        QDir(folder).removeRecursively();
        return false;
    }
    const qint64 bytes = CopyVerify::treeBytes(saves);
    // the files kept with the saves (larp's settings files), each that is there
    QStringList extra;
    for (const QString& file : extraFiles) {
        const QFileInfo info(file);
        if (!info.isFile() || !safeName(info.fileName()) || extra.contains(info.fileName()))
            continue;
        if (!CopyVerify::copyFile(file, QDir(folder).filePath(QStringLiteral("extra/") + info.fileName()), error)) {
            QDir(folder).removeRecursively();
            return false;
        }
        extra << info.fileName();
    }
    QJsonObject about{{QStringLiteral("saves"), QDir::cleanPath(saves)},
                      {QStringLiteral("reason"), reason},
                      {QStringLiteral("host"), QSysInfo::machineHostName()},
                      {QStringLiteral("bytes"), bytes}};
    if (!extra.isEmpty())
        about.insert(QStringLiteral("extra"), QJsonArray::fromStringList(extra));
    QSaveFile meta(QDir(folder).filePath(QStringLiteral("snapshot.json")));
    if (!meta.open(QIODevice::WriteOnly)
        || meta.write(QJsonDocument(about).toJson(QJsonDocument::Indented))
               < 0
        || !meta.commit()) {
        QDir(folder).removeRecursively();
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(meta.fileName()));
        return false;
    }
    if (made) {
        *made = Snapshot{QDir::cleanPath(folder), game, runner, QDir::cleanPath(saves), QDateTime::fromString(stamp.left(15), kStamp), reason, bytes};
        made->extra = extra;
    }
    // the newest `keep` of this game and runner, besides the ones tagged as kept
    QList<Snapshot> mine = listOf(QDir(root(launcherData)).filePath(game), game);
    mine.removeIf([&runner](const Snapshot& s) { return s.runner != runner || s.pinned; });
    for (qsizetype i = qMax(1, keep); i < mine.size(); ++i)
        QDir(mine.at(i).path).removeRecursively();
    return true;
}

QList<Snapshot> list(const QString& launcherData, const QString& game)
{
    if (!safeName(game))
        return {};
    return listOf(QDir(root(launcherData)).filePath(game), game);
}

bool restore(const QString& launcherData, const Snapshot& snapshot, QString* error)
{
    const QString copy = QDir(snapshot.path).filePath(QStringLiteral("saves"));
    if (snapshot.saves.isEmpty() || !QFileInfo(copy).isDir()) {
        if (error)
            *error = XT("This copy of the saves is incomplete.");
        return false;
    }
    // the copy beside the saves first (keeping the newest kKeep below may drop this very snapshot)
    const QString incoming = snapshot.saves + QStringLiteral(".restoring");
    const QString outgoing = snapshot.saves + QStringLiteral(".replaced");
    QDir(incoming).removeRecursively();
    QDir(outgoing).removeRecursively();
    if (!CopyVerify::copyTree(copy, incoming, {}, {}, nullptr, error))
        return false;
    // then what is there now: a restore can be undone like a session
    const QString beside = QFileInfo(QDir::cleanPath(snapshot.saves)).absolutePath(); // the title's folder, where the extra files live
    QStringList extraNow;
    for (const QString& name : snapshot.extra)
        extraNow << QDir(beside).filePath(name);
    if (!take(launcherData, snapshot.game, snapshot.runner, snapshot.saves, QStringLiteral("restore"), error, nullptr, kKeep, extraNow)) {
        QDir(incoming).removeRecursively();
        return false;
    }
    if (QFileInfo::exists(snapshot.saves) && !QDir().rename(snapshot.saves, outgoing)) {
        QDir(incoming).removeRecursively();
        if (error)
            *error = XT("%1 is in use: close the game and try again.").arg(QDir::toNativeSeparators(snapshot.saves));
        return false;
    }
    if (!QDir().rename(incoming, snapshot.saves)) {
        QDir().rename(outgoing, snapshot.saves);
        QDir(incoming).removeRecursively();
        if (error)
            *error = XT("Could not put the copy in place at %1.").arg(QDir::toNativeSeparators(snapshot.saves));
        return false;
    }
    QDir(outgoing).removeRecursively(); // its copy is the "restore" snapshot just taken
    // the files kept with the saves go back too; one that cannot is said, the saves are back all the same
    QStringList failed;
    for (const QString& name : snapshot.extra) {
        const QString from = QDir(snapshot.path).filePath(QStringLiteral("extra/") + name);
        const QString to = QDir(beside).filePath(name);
        if (!safeName(name) || !QFileInfo::exists(from))
            continue;
        if (QFileInfo::exists(to))
            QFile::setPermissions(to, QFile::permissions(to) | QFile::WriteOwner | QFile::WriteUser);
        QString why;
        if (!CopyVerify::copyFile(from, to, &why))
            failed << QStringLiteral("%1 (%2)").arg(name, why);
    }
    if (!failed.isEmpty() && error)
        *error = XT("The saves are back, but these files could not be put back: %1").arg(failed.join(QStringLiteral(", ")));
    return true;
}

bool setTag(const Snapshot& snapshot, const QString& tag, bool pinned, QString* error)
{
    QFile in(QDir(snapshot.path).filePath(QStringLiteral("snapshot.json")));
    if (!in.open(QIODevice::ReadOnly)) {
        if (error)
            *error = XT("Could not read %1.").arg(QDir::toNativeSeparators(in.fileName()));
        return false;
    }
    QJsonObject o = QJsonDocument::fromJson(in.readAll()).object();
    in.close();
    const QString clean = tag.simplified().left(80);
    if (clean.isEmpty())
        o.remove(QStringLiteral("tag"));
    else
        o.insert(QStringLiteral("tag"), clean);
    if (pinned)
        o.insert(QStringLiteral("pinned"), true);
    else
        o.remove(QStringLiteral("pinned"));
    QSaveFile out(in.fileName());
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(o).toJson(QJsonDocument::Indented)) < 0 || !out.commit()) {
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(in.fileName()));
        return false;
    }
    return true;
}

QString cloudRoot(const QString& cloudFolder) { return QDir(cloudFolder).filePath(QStringLiteral("XSEmu Reloaded/save-history")); }

bool toCloud(const Snapshot& snapshot, const QString& cloudFolder, QString* error)
{
    if (cloudFolder.isEmpty() || !QFileInfo(cloudFolder).isDir()) {
        if (error)
            *error = XT("The cloud folder %1 is not there.").arg(QDir::toNativeSeparators(cloudFolder));
        return false;
    }
    if (!safeName(snapshot.game) || !safeName(snapshot.runner))
        return false;
    const QString to = QDir(cloudRoot(cloudFolder)).filePath(snapshot.game + QLatin1Char('/') + snapshot.runner + QLatin1Char('/') + QFileInfo(snapshot.path).fileName());
    if (QFileInfo::exists(QDir(to).filePath(QStringLiteral("snapshot.json"))))
        return true;
    QDir(to).removeRecursively(); // a copy cut short before
    const QString part = to + QStringLiteral(".part");
    QDir(part).removeRecursively();
    QDir().mkpath(QFileInfo(part).absolutePath());
    if (!CopyVerify::copyTree(snapshot.path, part, {}, {}, nullptr, error))
        return false;
    if (!QDir().rename(part, to)) {
        QDir(part).removeRecursively();
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    return true;
}

bool pullFromCloud(const QString& launcherData, const QString& cloudFolder, const QString& game, int* copied, QString* error)
{
    if (copied)
        *copied = 0;
    if (!safeName(game))
        return false;
    const QString from = QDir(cloudRoot(cloudFolder)).filePath(game);
    if (!QFileInfo(from).isDir())
        return true;
    // the saves folder on this PC for each runner: another PC's path means nothing here, so a copy
    // comes back only for a runner this PC has copied before, and is pointed at its folder here
    QHash<QString, QString> here;
    for (const Snapshot& mine : list(launcherData, game)) {
        if (!here.contains(mine.runner) && !mine.saves.isEmpty())
            here.insert(mine.runner, mine.saves);
    }
    for (const Snapshot& s : listOf(from, game)) {
        if (!here.contains(s.runner))
            continue;
        // a copy is the same one when its name and the PC that took it match (a copy pulled before
        // keeps the name it had in the cloud folder); two PCs that copied in the same second differ
        const QString name = QFileInfo(s.path).fileName();
        const QString host = metaOf(s.path).value(QLatin1String("host")).toString();
        const QDir runnerDir(QDir(root(launcherData)).filePath(game + QLatin1Char('/') + s.runner));
        bool have = false;
        int highest = 0;
        for (const QString& local : runnerDir.entryList({name.left(15) + QLatin1Char('*')}, QDir::Dirs | QDir::NoDotAndDotDot)) {
            highest = qMax(highest, local.size() == 15 ? 1 : local.mid(16).toInt());
            const QJsonObject m = metaOf(runnerDir.filePath(local));
            const QString was = m.value(QLatin1String("cloudName")).toString(local);
            if (was == name && m.value(QLatin1String("host")).toString() == host)
                have = true;
        }
        if (have)
            continue;
        QString localName = name;
        if (runnerDir.exists(name))
            localName = name.left(15) + QStringLiteral("-%1").arg(highest + 1);
        const QString to = runnerDir.filePath(localName);
        QDir(to).removeRecursively();
        const QString part = to + QStringLiteral(".part");
        QDir(part).removeRecursively();
        QDir().mkpath(QFileInfo(part).absolutePath());
        if (!CopyVerify::copyTree(s.path, part, {}, {}, nullptr, error))
            return false;
        QFile metaIn(QDir(part).filePath(QStringLiteral("snapshot.json")));
        QJsonObject meta = metaIn.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(metaIn.readAll()).object() : QJsonObject();
        metaIn.close();
        meta.insert(QStringLiteral("saves"), here.value(s.runner));
        meta.insert(QStringLiteral("fromCloud"), true);
        meta.insert(QStringLiteral("cloudName"), name);
        QSaveFile metaOut(metaIn.fileName());
        if (!metaOut.open(QIODevice::WriteOnly) || metaOut.write(QJsonDocument(meta).toJson(QJsonDocument::Indented)) < 0 || !metaOut.commit()
            || !QDir().rename(part, to)) {
            QDir(part).removeRecursively();
            if (error)
                *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(to));
            return false;
        }
        if (copied)
            ++*copied;
    }
    return true;
}

QList<CloudNotice> cloudNotices(const QString& launcherData, const QString& game)
{
    struct Seen {
        QDateTime mine;
        QHash<QString, QList<QDateTime>> theirs; // by host
    };
    QHash<QString, Seen> byRunner;
    QStringList order;
    for (const Snapshot& s : list(launcherData, game)) {
        if (s.reason != QLatin1String("session") || !s.at.isValid())
            continue;
        if (!byRunner.contains(s.runner))
            order << s.runner;
        Seen& seen = byRunner[s.runner];
        if (!s.fromCloud)
            seen.mine = qMax(seen.mine, s.at);
        else if (!s.host.isEmpty())
            seen.theirs[s.host] << s.at;
    }
    QList<CloudNotice> out;
    for (const QString& runner : order) {
        const Seen& seen = byRunner.value(runner);
        QStringList hosts = seen.theirs.keys();
        hosts.sort();
        for (const QString& host : hosts) {
            const QList<QDateTime>& at = seen.theirs.value(host);
            const QDateTime newest = *std::max_element(at.begin(), at.end());
            if (seen.mine.isValid() && newest <= seen.mine)
                continue;
            CloudNotice n{runner, host, newest, seen.mine, false};
            n.conflict = seen.mine.isValid() && std::any_of(at.begin(), at.end(), [&seen](const QDateTime& d) { return d < seen.mine; });
            out << n;
        }
    }
    return out;
}

}
