#include "core/SaveSnapshots.h"

#include "core/CopyVerify.h"
#include "core/Language.h"
#include "core/SaveZip.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSysInfo>

#include <algorithm>

namespace SaveSnapshots {

namespace {

const QString kStamp = QStringLiteral("yyyyMMdd-HHmmss"); // the folders from before
const QString kName = QStringLiteral("yyyy-MM-dd HH-mm"); // in a zip's name
const QString kOriginals = QStringLiteral("XSEmu original");
const QString kMigrated = QStringLiteral("migrated.json");

bool hasFiles(const QString& dir)
{
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    return it.hasNext();
}

bool safeName(const QString& name)
{
    return !name.isEmpty() && !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\')) && !name.startsWith(QLatin1Char('.'));
}

bool safePart(const QString& part)
{
    if (part.isEmpty())
        return true;
    if (QDir::isAbsolutePath(part) || part.contains(QLatin1Char('\\')))
        return false;
    for (const QString& piece : part.split(QLatin1Char('/'))) {
        if (piece.isEmpty() || piece == QLatin1String(".") || piece == QLatin1String(".."))
            return false;
    }
    return true;
}

QJsonObject readJson(const QString& path)
{
    QFile in(path);
    return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
}

bool writeJson(const QString& path, const QJsonObject& o)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(QJsonDocument(o).toJson(QJsonDocument::Indented)) >= 0 && out.commit();
}

QString sidecarOf(const QString& zip) { return zip.chopped(4) + QStringLiteral(".json"); }

QJsonObject metaOf(const Snapshot& s)
{
    return s.legacy ? readJson(QDir(s.path).filePath(QStringLiteral("snapshot.json"))) : readJson(sidecarOf(s.path));
}

QString metaPath(const Snapshot& s)
{
    return s.legacy ? QDir(s.path).filePath(QStringLiteral("snapshot.json")) : sidecarOf(s.path);
}

// the name a copy goes by in the cloud folder: the one it had there, the folder it was made from, its own
QString cloudNameOf(const Snapshot& s, const QJsonObject& meta)
{
    if (meta.contains(QLatin1String("cloudName")))
        return meta.value(QLatin1String("cloudName")).toString();
    if (meta.contains(QLatin1String("legacyFolder")))
        return meta.value(QLatin1String("legacyFolder")).toString();
    return QFileInfo(s.path).fileName();
}

void fill(Snapshot& s, const QJsonObject& o)
{
    s.saves = o.value(QLatin1String("saves")).toString();
    s.reason = o.value(QLatin1String("reason")).toString();
    for (const QJsonValue& v : o.value(QLatin1String("extra")).toArray())
        s.extra << v.toString();
    s.bytes = o.value(QLatin1String("bytes")).toInteger();
    s.tag = o.value(QLatin1String("tag")).toString();
    s.pinned = o.value(QLatin1String("pinned")).toBool();
    s.host = o.value(QLatin1String("host")).toString();
    s.fromCloud = o.value(QLatin1String("fromCloud")).toBool();
    s.part = o.value(QLatin1String("part")).toString();
}

// " (n)" at the end of a zip's name: the n-th copy of that minute
int sequenceOf(const Snapshot& s)
{
    if (s.legacy)
        return QFileInfo(s.path).fileName().mid(16).toInt();
    static const QRegularExpression re(QStringLiteral(R"( \((\d+)\)$)"));
    const auto m = re.match(QFileInfo(s.path).completeBaseName());
    return m.hasMatch() ? m.captured(1).toInt() : 1;
}

QSet<QString> migratedIn(const QString& runnerDir)
{
    QSet<QString> out;
    for (const QJsonValue& v : readJson(QDir(runnerDir).filePath(kMigrated)).value(QLatin1String("folders")).toArray())
        out.insert(v.toString());
    return out;
}

void zipsIn(const QString& dir, const QString& game, const QString& runner, QList<Snapshot>& out)
{
    static const QRegularExpression timeInName(QStringLiteral(R"((\d{4}-\d{2}-\d{2} \d{2}-\d{2})(?: \(\d+\))?$)"));
    const QDir d(dir);
    for (const QString& name : d.entryList({QStringLiteral("*.zip")}, QDir::Files)) {
        Snapshot s;
        s.path = QDir::cleanPath(d.filePath(name));
        s.game = game;
        s.runner = runner;
        const QJsonObject o = readJson(sidecarOf(s.path));
        fill(s, o);
        s.at = QDateTime::fromString(o.value(QLatin1String("at")).toString(), Qt::ISODateWithMs);
        if (!s.at.isValid())
            s.at = QDateTime::fromString(o.value(QLatin1String("at")).toString(), Qt::ISODate);
        if (!s.at.isValid()) {
            const auto m = timeInName.match(QFileInfo(name).completeBaseName());
            if (m.hasMatch())
                s.at = QDateTime::fromString(m.captured(1), kName);
        }
        if (!s.at.isValid())
            s.at = QFileInfo(s.path).lastModified();
        if (s.bytes == 0)
            s.bytes = QFileInfo(s.path).size();
        s.at = s.at.toLocalTime();
        if (s.at.isValid())
            out << s;
    }
}

QList<Snapshot> listOf(const QString& gameDir, const QString& game)
{
    QList<Snapshot> out;
    const QDir g(gameDir);
    for (const QString& runner : g.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir r(g.filePath(runner));
        zipsIn(r.path(), game, runner, out);
        zipsIn(r.filePath(kOriginals), game, runner, out);
        // the folders from before, those no zip stands for yet
        const QSet<QString> migrated = migratedIn(r.path());
        for (const QString& stamp : r.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (stamp.endsWith(QLatin1String(".part")) || stamp == kOriginals || migrated.contains(stamp))
                continue;
            QFile f(r.filePath(stamp + QStringLiteral("/snapshot.json")));
            if (!f.open(QIODevice::ReadOnly))
                continue;
            Snapshot s;
            s.path = QDir::cleanPath(r.filePath(stamp));
            s.game = game;
            s.runner = runner;
            s.legacy = true;
            fill(s, QJsonDocument::fromJson(f.readAll()).object());
            s.at = QDateTime::fromString(stamp.left(15), kStamp);
            if (s.at.isValid())
                out << s;
        }
    }
    std::sort(out.begin(), out.end(), [](const Snapshot& a, const Snapshot& b) {
        if (a.at != b.at)
            return a.at > b.at;
        if (sequenceOf(a) != sequenceOf(b))
            return sequenceOf(a) > sequenceOf(b);
        return a.path > b.path;
    });
    return out;
}

QString runnerDirOf(const QString& launcherData, const QString& game, const QString& runner)
{
    return QDir(root(launcherData)).filePath(game + QLatin1Char('/') + runner);
}

// Writes the files as <dir>/<label> - <at>.zip (or "(n)") and its .json. *zip: the zip.
bool writeCopy(const QString& dir, const QString& label, const QDateTime& at, const QList<SaveZip::File>& files, QJsonObject meta, QString* zip,
               QString* error)
{
    QDir().mkpath(dir);
    const QString base = fileLabel(label) + QStringLiteral(" - ") + at.toLocalTime().toString(kName);
    // the n-th copy of the same minute is "(n)", one more than the last there: a name is never used twice
    int last = 0;
    for (const QString& f : QDir(dir).entryList({base + QStringLiteral("*")}, QDir::Files)) {
        QString stem = f;
        for (const QString& end : {QStringLiteral(".zip.part"), QStringLiteral(".zip"), QStringLiteral(".json")}) {
            if (stem.endsWith(end)) {
                stem.chop(end.size());
                break;
            }
        }
        if (stem == base)
            last = qMax(last, 1);
        else if (stem.startsWith(base + QStringLiteral(" (")) && stem.endsWith(QLatin1Char(')')))
            last = qMax(last, stem.mid(base.size() + 2).chopped(1).toInt());
    }
    QString name = last == 0 ? base : base + QStringLiteral(" (%1)").arg(last + 1);
    const QString path = QDir(dir).filePath(name + QStringLiteral(".zip"));
    if (!SaveZip::write(path, files, error))
        return false;
    meta.insert(QStringLiteral("at"), at.toUTC().toString(Qt::ISODateWithMs));
    meta.insert(QStringLiteral("label"), label);
    meta.insert(QStringLiteral("sha256"), QString::fromLatin1(CopyVerify::sha256(path)));
    if (!writeJson(sidecarOf(path), meta)) {
        QFile::remove(path);
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(sidecarOf(path)));
        return false;
    }
    if (zip)
        *zip = QDir::cleanPath(path);
    return true;
}

Snapshot made(const QString& zip, const QString& game, const QString& runner, const QJsonObject& meta, const QDateTime& at)
{
    Snapshot s;
    s.path = zip;
    s.game = game;
    s.runner = runner;
    fill(s, meta);
    s.at = at;
    return s;
}

// a hash of the files' names and contents: the same save packed twice has the same one
QString sourceHash(const QList<SaveZip::File>& files)
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    for (const SaveZip::File& f : files) {
        h.addData(f.name.toUtf8());
        h.addData("\n");
        h.addData(CopyVerify::sha256(f.path));
        h.addData("\n");
    }
    return QString::fromLatin1(h.result().toHex());
}

void prune(const QString& launcherData, const QString& game, const QString& runner, int keep)
{
    QList<Snapshot> mine = listOf(QDir(root(launcherData)).filePath(game), game);
    mine.removeIf([&runner](const Snapshot& s) {
        return s.runner != runner || s.pinned || s.legacy || s.reason == QLatin1String("xsemu")
            || QFileInfo(QFileInfo(s.path).absolutePath()).fileName() == kOriginals;
    });
    // the only copy is never removed
    for (qsizetype i = qMax(1, keep); i < mine.size(); ++i) {
        QFile::remove(sidecarOf(mine.at(i).path));
        QFile::remove(mine.at(i).path);
    }
}

}

QString root(const QString& launcherData) { return QDir(launcherData).filePath(QStringLiteral("save-snapshots")); }

QString fileLabel(const QString& text)
{
    QString out;
    for (const QChar c : text) {
        if (c.unicode() < 32 || QStringLiteral("<>:\"/\\|?*").contains(c))
            out += QLatin1Char(' ');
        else
            out += c;
    }
    out = out.simplified().left(60);
    while (out.endsWith(QLatin1Char('.')) || out.endsWith(QLatin1Char(' ')))
        out.chop(1);
    return out.isEmpty() ? QStringLiteral("Saves") : out;
}

QString savesFolder(const QString& targetRoot)
{
    if (targetRoot.isEmpty())
        return {};
    const QString saves = QDir::cleanPath(targetRoot + QStringLiteral("/../.."));
    return QFileInfo(saves).fileName().compare(QLatin1String("saves"), Qt::CaseInsensitive) == 0 ? saves : QString();
}

bool take(const QString& launcherData, const QString& game, const QString& runner, const QString& saves, const QString& reason, QString* error, Snapshot* out,
          int keep, const QStringList& extraFiles, const QString& label)
{
    if (!safeName(game) || !safeName(runner)) {
        if (error)
            *error = XT("Not a game or runner the launcher knows.");
        return false;
    }
    if (saves.isEmpty() || !QFileInfo(saves).isDir() || !hasFiles(saves))
        return true;
    // the copies from before get their zip first, so the limit below counts them too
    migrateLegacy(launcherData, game, nullptr, nullptr);
    QList<SaveZip::File> files = SaveZip::filesOf(saves, QStringLiteral("saves"));
    // the files kept with the saves (larp's settings files), each that is there
    QStringList extra;
    for (const QString& file : extraFiles) {
        const QFileInfo info(file);
        if (!info.isFile() || !safeName(info.fileName()) || extra.contains(info.fileName()))
            continue;
        files << SaveZip::File{QStringLiteral("extra/") + info.fileName(), info.absoluteFilePath()};
        extra << info.fileName();
    }
    QJsonObject meta{{QStringLiteral("saves"), QDir::cleanPath(saves)},
                     {QStringLiteral("reason"), reason},
                     {QStringLiteral("host"), QSysInfo::machineHostName()},
                     {QStringLiteral("bytes"), CopyVerify::treeBytes(saves)}};
    if (!extra.isEmpty())
        meta.insert(QStringLiteral("extra"), QJsonArray::fromStringList(extra));
    const QDateTime at = QDateTime::currentDateTime();
    QString zip;
    if (!writeCopy(runnerDirOf(launcherData, game, runner), label.isEmpty() ? game : label, at, files, meta, &zip, error))
        return false;
    if (out)
        *out = made(zip, game, runner, meta, at);
    prune(launcherData, game, runner, keep);
    return true;
}

bool packOriginal(const QString& launcherData, const QString& game, const QString& runner, const QString& label, const QString& originalSaves,
                  const QString& part, const QString& targetSaves, QString* error, Snapshot* out, bool* same)
{
    if (same)
        *same = false;
    if (!safeName(game) || !safeName(runner) || !safePart(part)) {
        if (error)
            *error = XT("Not a game or runner the launcher knows.");
        return false;
    }
    const QString source = part.isEmpty() ? originalSaves : QDir(originalSaves).filePath(part);
    if (!QFileInfo(source).isDir() || !hasFiles(source))
        return true;
    const QList<SaveZip::File> files = SaveZip::filesOf(source, part.isEmpty() ? QStringLiteral("saves") : QStringLiteral("saves/") + part);
    const QString hash = sourceHash(files);
    const QString dir = QDir(runnerDirOf(launcherData, game, runner)).filePath(kOriginals);
    QList<Snapshot> there;
    zipsIn(dir, game, runner, there);
    for (const Snapshot& s : std::as_const(there)) {
        if (readJson(sidecarOf(s.path)).value(QLatin1String("sourceHash")).toString() == hash) {
            if (same)
                *same = true;
            return true;
        }
    }
    QJsonObject meta{{QStringLiteral("saves"), QDir::cleanPath(targetSaves)},
                     {QStringLiteral("reason"), QStringLiteral("xsemu")},
                     {QStringLiteral("host"), QSysInfo::machineHostName()},
                     {QStringLiteral("bytes"), CopyVerify::treeBytes(source)},
                     {QStringLiteral("pinned"), true},
                     {QStringLiteral("source"), QDir::toNativeSeparators(QDir::cleanPath(source))},
                     {QStringLiteral("sourceHash"), hash}};
    if (!part.isEmpty())
        meta.insert(QStringLiteral("part"), part);
    QDateTime at = SaveZip::newestIn(source);
    if (!at.isValid())
        at = QDateTime::currentDateTime();
    QString zip;
    if (!writeCopy(dir, label, at, files, meta, &zip, error))
        return false;
    if (out)
        *out = made(zip, game, runner, meta, at);
    return true;
}

QList<Snapshot> list(const QString& launcherData, const QString& game)
{
    if (!safeName(game))
        return {};
    return listOf(QDir(root(launcherData)).filePath(game), game);
}

bool migrateLegacy(const QString& launcherData, const QString& game, int* count, QString* error)
{
    if (count)
        *count = 0;
    QStringList games;
    if (game.isEmpty())
        games = QDir(root(launcherData)).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    else if (safeName(game))
        games << game;
    bool ok = true;
    for (const QString& g : std::as_const(games)) {
        const QDir gameDir(QDir(root(launcherData)).filePath(g));
        for (const QString& runner : gameDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QDir r(gameDir.filePath(runner));
            QSet<QString> migrated = migratedIn(r.path());
            bool changed = false;
            for (const QString& stamp : r.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (stamp.endsWith(QLatin1String(".part")) || stamp == kOriginals || migrated.contains(stamp))
                    continue;
                const QString folder = r.filePath(stamp);
                const QDateTime at = QDateTime::fromString(stamp.left(15), kStamp);
                if (!at.isValid() || !QFileInfo::exists(QDir(folder).filePath(QStringLiteral("snapshot.json"))))
                    continue;
                const QString saves = QDir(folder).filePath(QStringLiteral("saves"));
                if (!hasFiles(saves))
                    continue; // nothing to put in a zip: it stays listed as it is
                QList<SaveZip::File> files = SaveZip::filesOf(saves, QStringLiteral("saves"));
                if (QFileInfo(QDir(folder).filePath(QStringLiteral("extra"))).isDir())
                    files << SaveZip::filesOf(QDir(folder).filePath(QStringLiteral("extra")), QStringLiteral("extra"));
                QJsonObject meta = readJson(QDir(folder).filePath(QStringLiteral("snapshot.json")));
                meta.insert(QStringLiteral("legacyFolder"), stamp);
                QString why;
                if (!writeCopy(r.path(), meta.value(QLatin1String("label")).toString(g), at, files, meta, nullptr, &why)) {
                    ok = false;
                    if (error)
                        *error = why;
                    continue;
                }
                migrated.insert(stamp);
                changed = true;
                if (count)
                    ++*count;
                // written after each one: a zip made is never made twice
                QStringList names(migrated.begin(), migrated.end());
                names.sort();
                writeJson(r.filePath(kMigrated), QJsonObject{{QStringLiteral("folders"), QJsonArray::fromStringList(names)}});
            }
            Q_UNUSED(changed);
        }
    }
    return ok;
}

QByteArray readFile(const Snapshot& snapshot, const QString& name)
{
    if (snapshot.legacy) {
        QFile f(QDir(snapshot.path).filePath(name));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    return SaveZip::read(snapshot.path, name);
}

bool isCopy(const Snapshot& snapshot, const QString& path)
{
    if (path.isEmpty())
        return false;
    if (QDir::cleanPath(snapshot.path) == QDir::cleanPath(path))
        return true;
    return !snapshot.legacy && QFileInfo(QDir::cleanPath(path)).absolutePath() == QFileInfo(snapshot.path).absolutePath()
        && readJson(sidecarOf(snapshot.path)).value(QLatin1String("legacyFolder")).toString() == QFileInfo(QDir::cleanPath(path)).fileName();
}

bool restore(const QString& launcherData, const Snapshot& snapshot, QString* error, bool withSettings)
{
    if (snapshot.saves.isEmpty() || !safePart(snapshot.part)) {
        if (error)
            *error = XT("This copy of the saves is incomplete.");
        return false;
    }
    // the copy is unpacked beside the saves first (keeping the newest below may drop this very copy)
    const QString staging = snapshot.saves + QStringLiteral(".restoring");
    QDir(staging).removeRecursively();
    QString extraDir;
    if (snapshot.legacy) {
        const QString copy = QDir(snapshot.path).filePath(QStringLiteral("saves"));
        if (!QFileInfo(copy).isDir()) {
            if (error)
                *error = XT("This copy of the saves is incomplete.");
            return false;
        }
        if (!CopyVerify::copyTree(copy, QDir(staging).filePath(QStringLiteral("saves")), {}, {}, nullptr, error)) {
            QDir(staging).removeRecursively();
            return false;
        }
        extraDir = QDir(snapshot.path).filePath(QStringLiteral("extra"));
    } else {
        const QString sha = readJson(sidecarOf(snapshot.path)).value(QLatin1String("sha256")).toString();
        if (!QFileInfo(snapshot.path).isFile() || (!sha.isEmpty() && QString::fromLatin1(CopyVerify::sha256(snapshot.path)) != sha)) {
            if (error)
                *error = XT("The copy %1 is damaged (it is not as it was written), so the saves were left as they are.")
                             .arg(QDir::toNativeSeparators(snapshot.path));
            return false;
        }
        if (!SaveZip::extract(snapshot.path, staging, error)) {
            QDir(staging).removeRecursively();
            return false;
        }
        extraDir = QDir(staging).filePath(QStringLiteral("extra"));
    }
    const QString incoming = QDir(staging).filePath(QStringLiteral("saves"));
    const QString from = snapshot.part.isEmpty() ? incoming : QDir(incoming).filePath(snapshot.part);
    if (!QFileInfo(from).isDir()) {
        QDir(staging).removeRecursively();
        if (error)
            *error = XT("This copy of the saves is incomplete.");
        return false;
    }
    // then what is there now: a restore can be undone like a session
    const QString beside = QFileInfo(QDir::cleanPath(snapshot.saves)).absolutePath(); // the title's folder, where the extra files live
    QStringList extraNow;
    for (const QString& name : snapshot.extra)
        extraNow << QDir(beside).filePath(name);
    const QString label = metaOf(snapshot).value(QLatin1String("label")).toString();
    if (!take(launcherData, snapshot.game, snapshot.runner, snapshot.saves, QStringLiteral("restore"), error, nullptr, kKeep, extraNow,
              label)) {
        QDir(staging).removeRecursively();
        return false;
    }
    // only that save, or the whole folder
    const QString target = snapshot.part.isEmpty() ? snapshot.saves : QDir(snapshot.saves).filePath(snapshot.part);
    const QString outgoing = target + QStringLiteral(".replaced");
    QDir(outgoing).removeRecursively();
    QDir().mkpath(QFileInfo(target).absolutePath());
    if (QFileInfo::exists(target) && !QDir().rename(target, outgoing)) {
        QDir(staging).removeRecursively();
        if (error)
            *error = XT("%1 is in use: close the game and try again.").arg(QDir::toNativeSeparators(target));
        return false;
    }
    if (!QDir().rename(from, target)) {
        QDir().rename(outgoing, target);
        QDir(staging).removeRecursively();
        if (error)
            *error = XT("Could not put the copy in place at %1.").arg(QDir::toNativeSeparators(target));
        return false;
    }
    QDir(outgoing).removeRecursively(); // its copy is the "restore" snapshot just taken
    // the files kept with the saves go back too; one that cannot is said, the saves are back all the same
    QStringList failed;
    for (const QString& name : withSettings ? snapshot.extra : QStringList()) {
        const QString file = QDir(extraDir).filePath(name);
        const QString to = QDir(beside).filePath(name);
        if (!safeName(name) || !QFileInfo::exists(file))
            continue;
        if (QFileInfo::exists(to))
            QFile::setPermissions(to, QFile::permissions(to) | QFile::WriteOwner | QFile::WriteUser);
        QString why;
        if (!CopyVerify::copyFile(file, to, &why))
            failed << QStringLiteral("%1 (%2)").arg(name, why);
    }
    QDir(staging).removeRecursively();
    if (!failed.isEmpty() && error)
        *error = XT("The saves are back, but these files could not be put back: %1").arg(failed.join(QStringLiteral(", ")));
    return true;
}

bool setTag(const Snapshot& snapshot, const QString& tag, bool pinned, QString* error)
{
    const QString file = metaPath(snapshot);
    if (!QFileInfo::exists(file) && snapshot.legacy) {
        if (error)
            *error = XT("Could not read %1.").arg(QDir::toNativeSeparators(file));
        return false;
    }
    QJsonObject o = readJson(file);
    const QString clean = tag.simplified().left(80);
    if (clean.isEmpty())
        o.remove(QStringLiteral("tag"));
    else
        o.insert(QStringLiteral("tag"), clean);
    if (pinned)
        o.insert(QStringLiteral("pinned"), true);
    else
        o.remove(QStringLiteral("pinned"));
    if (!writeJson(file, o)) {
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(file));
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
    QString dir = QDir(cloudRoot(cloudFolder)).filePath(snapshot.game + QLatin1Char('/') + snapshot.runner);
    if (!snapshot.legacy && QFileInfo(QFileInfo(snapshot.path).absolutePath()).fileName() == kOriginals)
        dir = QDir(dir).filePath(kOriginals);
    const QString to = QDir(dir).filePath(QFileInfo(snapshot.path).fileName());
    if (!snapshot.legacy) {
        if (QFileInfo::exists(to))
            return true;
        QDir().mkpath(dir);
        // the .json first: a zip there always has its .json
        if (!CopyVerify::copyFile(sidecarOf(snapshot.path), sidecarOf(to), error))
            return false;
        if (!CopyVerify::copyFile(snapshot.path, to, error)) {
            QFile::remove(sidecarOf(to));
            return false;
        }
        return true;
    }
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
    const QList<Snapshot> mine = list(launcherData, game);
    QHash<QString, QString> here;
    QSet<QString> have; // runner \n name in the cloud \n host
    for (const Snapshot& s : mine) {
        if (!here.contains(s.runner) && !s.saves.isEmpty() && s.part.isEmpty())
            here.insert(s.runner, s.saves);
        have.insert(s.runner + QLatin1Char('\n') + cloudNameOf(s, metaOf(s)) + QLatin1Char('\n') + s.host);
    }
    // the folders from before that a zip stands for count as had too
    for (const QString& runner : QDir(QDir(root(launcherData)).filePath(game)).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString dir = runnerDirOf(launcherData, game, runner);
        for (const QString& stamp : migratedIn(dir))
            have.insert(runner + QLatin1Char('\n') + stamp + QLatin1Char('\n') + readJson(QDir(dir).filePath(stamp + QStringLiteral("/snapshot.json"))).value(QLatin1String("host")).toString());
    }
    for (const Snapshot& s : listOf(from, game)) {
        if (!here.contains(s.runner))
            continue;
        const QString name = QFileInfo(s.path).fileName();
        if (have.contains(s.runner + QLatin1Char('\n') + name + QLatin1Char('\n') + s.host))
            continue;
        QString runnerDir = runnerDirOf(launcherData, game, s.runner);
        if (!s.legacy && QFileInfo(QFileInfo(s.path).absolutePath()).fileName() == kOriginals)
            runnerDir = QDir(runnerDir).filePath(kOriginals);
        QDir().mkpath(runnerDir);
        QJsonObject meta = metaOf(s);
        meta.insert(QStringLiteral("saves"), here.value(s.runner));
        meta.insert(QStringLiteral("fromCloud"), true);
        meta.insert(QStringLiteral("cloudName"), name);
        if (!s.legacy) {
            const QString base = QFileInfo(name).completeBaseName();
            QString localName = base;
            for (int n = 2; QFileInfo::exists(QDir(runnerDir).filePath(localName + QStringLiteral(".zip"))); ++n)
                localName = base + QStringLiteral(" (%1)").arg(n);
            const QString to = QDir(runnerDir).filePath(localName + QStringLiteral(".zip"));
            if (!CopyVerify::copyFile(s.path, to + QStringLiteral(".part"), error))
                return false;
            if (!writeJson(sidecarOf(to), meta) || !QFile::rename(to + QStringLiteral(".part"), to)) {
                QFile::remove(to + QStringLiteral(".part"));
                QFile::remove(sidecarOf(to));
                if (error)
                    *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(to));
                return false;
            }
        } else {
            QString localName = name;
            for (int n = 2; QDir(runnerDir).exists(localName); ++n)
                localName = name.left(15) + QStringLiteral("-%1").arg(n);
            const QString to = QDir(runnerDir).filePath(localName);
            const QString part = to + QStringLiteral(".part");
            QDir(part).removeRecursively();
            if (!CopyVerify::copyTree(s.path, part, {}, {}, nullptr, error))
                return false;
            if (!writeJson(QDir(part).filePath(QStringLiteral("snapshot.json")), meta) || !QDir().rename(part, to)) {
                QDir(part).removeRecursively();
                if (error)
                    *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(to));
                return false;
            }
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
