#include "core/SaveSnapshots.h"

#include "core/CopyVerify.h"
#include "core/Language.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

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
            s.bytes = o.value(QLatin1String("bytes")).toInteger();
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

bool take(const QString& launcherData, const QString& game, const QString& runner, const QString& saves, const QString& reason, QString* error, Snapshot* made)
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
    QSaveFile meta(QDir(folder).filePath(QStringLiteral("snapshot.json")));
    if (!meta.open(QIODevice::WriteOnly)
        || meta.write(QJsonDocument(QJsonObject{{QStringLiteral("saves"), QDir::cleanPath(saves)},
                                                {QStringLiteral("reason"), reason},
                                                {QStringLiteral("bytes"), bytes}})
                          .toJson(QJsonDocument::Indented))
               < 0
        || !meta.commit()) {
        QDir(folder).removeRecursively();
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(meta.fileName()));
        return false;
    }
    if (made)
        *made = Snapshot{QDir::cleanPath(folder), game, runner, QDir::cleanPath(saves), QDateTime::fromString(stamp.left(15), kStamp), reason, bytes};
    // the newest kKeep of this game and runner
    QList<Snapshot> mine = listOf(QDir(root(launcherData)).filePath(game), game);
    mine.removeIf([&runner](const Snapshot& s) { return s.runner != runner; });
    for (qsizetype i = kKeep; i < mine.size(); ++i)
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
    if (!take(launcherData, snapshot.game, snapshot.runner, snapshot.saves, QStringLiteral("restore"), error)) {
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
    return true;
}

}
