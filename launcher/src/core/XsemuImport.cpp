#include "core/XsemuImport.h"

#include "core/Language.h"
#include "core/ModMenu.h"
#include "core/SaveSnapshots.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace XsemuImport {

namespace {

const QString kStamp = QStringLiteral("yyyyMMdd-HHmmss");

bool leftBehind(const QString& name)
{
    return name.endsWith(QLatin1String(".dmp"), Qt::CaseInsensitive) || name.endsWith(QLatin1String(".part"), Qt::CaseInsensitive);
}

qint64 sourceBytes(const QString& dir)
{
    qint64 total = 0;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (!leftBehind(it.fileName()))
            total += it.fileInfo().size();
    }
    return total;
}

// The folder of the runner's program that has shvi\alicuecanov6 (app, app\bin, app\<name>\bin).
QString modMenuProgramDir(const QString& app)
{
    QStringList candidates{app, QDir(app).filePath(QStringLiteral("bin"))};
    for (const QString& sub : QDir(app).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        candidates << QDir(app).filePath(sub + QStringLiteral("/bin"));
    for (const QString& c : candidates) {
        if (QFileInfo(QDir(c).filePath(QStringLiteral("shvi/alicuecanov6"))).isDir())
            return QDir::cleanPath(c);
    }
    return {};
}

QJsonObject jsonOf(const QVariant& v)
{
    if (v.canConvert<QVariantMap>() && v.typeId() == QMetaType::QVariantMap)
        return QJsonObject::fromVariantMap(v.toMap());
    return QJsonDocument::fromJson(v.toString().toUtf8()).object();
}

QString compact(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

struct Copier {
    const QString backupRoot;
    const CopyVerify::Progress& progress;
    const std::atomic_bool* cancel;
    Report& report;
    qint64 total = 0;
    qint64 done = 0;
    bool backedUp = false;

    void step(qint64 bytes)
    {
        done += bytes;
        if (progress)
            progress(done, total);
    }

    bool same(const QFileInfo& a, const QFileInfo& b)
    {
        if (a.size() != b.size())
            return false;
        if (a.lastModified() == b.lastModified())
            return true;
        return CopyVerify::sha256(a.filePath()) == CopyVerify::sha256(b.filePath());
    }

    // one file: new here, the same, newer there (the one here backed up first), or newer here
    bool file(const QString& from, const QString& to, const QString& backupName, QString* error)
    {
        const QFileInfo src(from);
        const QFileInfo dst(to);
        if (dst.exists()) {
            if (same(src, dst)) {
                ++report.same;
                step(src.size());
                return true;
            }
            if (dst.lastModified() >= src.lastModified()) {
                ++report.keptHere;
                step(src.size());
                return true;
            }
            const QString keep = QDir(backupRoot).filePath(backupName);
            QDir().mkpath(QFileInfo(keep).absolutePath());
            if (!CopyVerify::copyFile(to, keep, error))
                return false;
            backedUp = true;
        } else {
            QDir().mkpath(dst.absolutePath());
        }
        if (!CopyVerify::copyFile(from, to, error))
            return false;
        // the copy keeps XSEmu's time, so the newer-wins rule reads it the same way next time
        QFile f(to);
        if (f.open(QIODevice::ReadWrite)) {
            f.setFileTime(src.lastModified(), QFileDevice::FileModificationTime);
            f.close();
        }
        ++report.copied;
        report.bytes += src.size();
        step(src.size());
        return true;
    }

    bool tree(const QString& from, const QString& to, const QString& backupPrefix, QString* error)
    {
        QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            if (cancel && cancel->load()) {
                if (error)
                    *error = XT("Cancelled. What was copied so far stays; nothing was lost.");
                return false;
            }
            if (leftBehind(it.fileName()))
                continue;
            const QString rel = QDir(from).relativeFilePath(it.filePath());
            if (!file(it.filePath(), QDir(to).filePath(rel), backupPrefix + QLatin1Char('/') + rel, error))
                return false;
        }
        return true;
    }
};

}

QString defaultRoot()
{
    if (qEnvironmentVariableIsSet("XSEMU_IMPORT_FROM"))
        return qEnvironmentVariable("XSEMU_IMPORT_FROM");
#ifdef Q_OS_WIN
    const QString local = qEnvironmentVariable("LOCALAPPDATA");
    return local.isEmpty() ? QString() : QDir(local).filePath(QStringLiteral("XSEmu"));
#else
    return {};
#endif
}

Plan plan(const QString& root, const QString& runnersDir, const QString& launcherData, const QString& modsDir)
{
    Plan p;
    p.root = root;
    if (root.isEmpty() || !QFileInfo(root).isDir())
        return p;
    // never this launcher's own folders
    if (QDir::cleanPath(root).compare(QDir::cleanPath(QFileInfo(runnersDir).absolutePath()), Qt::CaseInsensitive) == 0)
        return p;
    const QDir runners(QDir(root).filePath(QStringLiteral("runners")));
    for (const QString& id : runners.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!ModMenu::appliesTo(id) && !QFileInfo(QDir(runnersDir).filePath(id)).isDir())
            continue;
        const QString src = runners.filePath(id);
        const QString dst = QDir(runnersDir).filePath(id);
        for (const QString& base : {QString(), QStringLiteral("app/")}) {
            const QString data = QDir(src).filePath(base + QStringLiteral("data"));
            if (QFileInfo(data).isDir())
                p.items << Item{Item::Kind::Tree, XT("%1: saves and data").arg(id), data, QDir(dst).filePath(QStringLiteral("data")), sourceBytes(data)};
            const QString cache = QDir(src).filePath(base + QStringLiteral("cache"));
            if (QFileInfo(cache).isDir())
                p.items << Item{Item::Kind::Tree, XT("%1: cache").arg(id), cache, QDir(dst).filePath(QStringLiteral("cache")), sourceBytes(cache)};
            const QString controls = QDir(src).filePath(base + QStringLiteral("controls.ini"));
            if (QFileInfo(controls).isFile())
                p.items << Item{Item::Kind::File, XT("%1: controls").arg(id), controls, QDir(dst).filePath(QStringLiteral("controls.ini")),
                                QFileInfo(controls).size()};
        }
        const QString program = modMenuProgramDir(QDir(src).filePath(QStringLiteral("app")));
        if (!program.isEmpty() && !ModMenu::pendingSettings(program, ModMenu::dataDir(modsDir)).isEmpty())
            p.items << Item{Item::Kind::ModMenu, XT("%1: the mod menu's settings").arg(id), program, ModMenu::dataDir(modsDir), 0};
    }
    const QString launcher = QDir(root).filePath(QStringLiteral("XSEmuLauncher"));
    const QString ini = QDir(launcher).filePath(QStringLiteral("settings.ini"));
    if (QFileInfo(ini).isFile())
        p.items << Item{Item::Kind::Settings, XT("Play time and per-game settings"), ini, QDir(launcherData).filePath(QStringLiteral("settings.ini")), 0};
    const QString sync = QDir(launcher).filePath(QStringLiteral("save-sync"));
    if (QFileInfo(sync).isDir())
        p.items << Item{Item::Kind::SaveSync, XT("The save sync's records"), sync, QDir(launcherData).filePath(QStringLiteral("save-sync")), sourceBytes(sync)};
    for (const Item& item : std::as_const(p.items))
        p.bytes += item.bytes;
    return p;
}

void mergeSettings(const QString& fromIni, QSettings& to, QStringList* notes)
{
    QSettings from(fromIni, QSettings::IniFormat);
    // play time: the larger, the later last play and its last run
    const QJsonObject theirPlay = jsonOf(from.value(QStringLiteral("games/play")));
    QJsonObject play = jsonOf(to.value(QStringLiteral("games/play")));
    int playChanged = 0;
    for (auto it = theirPlay.begin(); it != theirPlay.end(); ++it) {
        const QJsonObject theirs = it.value().toObject();
        QJsonObject mine = play.value(it.key()).toObject();
        const bool had = !mine.isEmpty();
        bool changed = false;
        const qint64 secs = theirs.value(QLatin1String("seconds")).toInteger();
        if (secs > mine.value(QLatin1String("seconds")).toInteger()) {
            mine.insert(QStringLiteral("seconds"), secs);
            changed = true;
        }
        const QDateTime theirLast = QDateTime::fromString(theirs.value(QLatin1String("last")).toString(), Qt::ISODate);
        const QDateTime myLast = QDateTime::fromString(mine.value(QLatin1String("last")).toString(), Qt::ISODate);
        if (theirLast.isValid() && (!myLast.isValid() || theirLast > myLast)) {
            mine.insert(QStringLiteral("last"), theirs.value(QLatin1String("last")));
            if (theirs.contains(QLatin1String("lastRun")))
                mine.insert(QStringLiteral("lastRun"), theirs.value(QLatin1String("lastRun")));
            changed = true;
        }
        if (changed) {
            play.insert(it.key(), mine);
            ++playChanged;
        }
        Q_UNUSED(had);
    }
    if (playChanged > 0) {
        to.setValue(QStringLiteral("games/play"), compact(play));
        if (notes)
            *notes << XT("Play time of %1 game(s) taken from XSEmu (the larger of the two).").arg(playChanged);
    }
    // per-game overrides and runner switches: only what this launcher has not set
    const auto fill = [&](const QString& key, const QString& said) {
        const QJsonObject theirs = jsonOf(from.value(key));
        QJsonObject mine = jsonOf(to.value(key));
        int added = 0;
        for (auto it = theirs.begin(); it != theirs.end(); ++it) {
            QJsonObject entry = mine.value(it.key()).toObject();
            const QJsonObject other = it.value().toObject();
            for (auto o = other.begin(); o != other.end(); ++o) {
                if (!entry.contains(o.key())) {
                    entry.insert(o.key(), o.value());
                    ++added;
                }
            }
            mine.insert(it.key(), entry);
        }
        if (added > 0) {
            to.setValue(key, compact(mine));
            if (notes)
                *notes << said.arg(added);
        }
    };
    fill(QStringLiteral("games/overrides"), XT("%1 per-game setting(s) taken from XSEmu."));
    fill(QStringLiteral("runners/options"), XT("%1 runner switch(es) taken from XSEmu."));
    to.sync();
}

bool run(const Plan& plan, const QString& launcherData, QSettings& settings, const QHash<QString, QString>& packages,
         const CopyVerify::Progress& progress, const std::atomic_bool* cancel, Report* report, QString* error)
{
    Report local;
    Report& r = report ? *report : local;
    r = Report{};
    const QString stamp = QDateTime::currentDateTime().toString(kStamp);
    const QString backupRoot = QDir(launcherData).filePath(QStringLiteral("import-backups/") + stamp);
    Copier copier{backupRoot, progress, cancel, r};
    copier.total = plan.bytes;

    // first a copy of every title's saves in this launcher's runners
    QStringList seen;
    for (const Item& item : plan.items) {
        if (item.kind != Item::Kind::Tree || QFileInfo(item.to).fileName() != QLatin1String("data") || seen.contains(item.to))
            continue;
        seen << item.to;
        const QString runner = QFileInfo(QFileInfo(item.to).absolutePath()).fileName();
        for (const QString& title : QDir(item.to).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString saves = QDir(item.to).filePath(title + QStringLiteral("/saves"));
            if (!QFileInfo(saves).isDir())
                continue;
            SaveSnapshots::Snapshot made;
            QString why;
            if (!SaveSnapshots::take(launcherData, packages.value(title.toUpper(), QStringLiteral("titleid-") + title.toUpper()), runner, saves, QStringLiteral("import"), &why, &made)) {
                if (error)
                    *error = XT("The copy of the saves before the import could not be made, so nothing was imported: %1").arg(why);
                return false;
            }
            if (!made.path.isEmpty())
                ++r.snapshots;
        }
    }

    for (const Item& item : plan.items) {
        if (cancel && cancel->load()) {
            if (error)
                *error = XT("Cancelled. What was copied so far stays; nothing was lost.");
            return false;
        }
        const QString prefix = QDir(plan.root).relativeFilePath(item.from);
        switch (item.kind) {
        case Item::Kind::Tree:
        case Item::Kind::SaveSync:
            if (!copier.tree(item.from, item.to, prefix, error))
                return false;
            break;
        case Item::Kind::File:
            if (!copier.file(item.from, item.to, prefix, error))
                return false;
            break;
        case Item::Kind::ModMenu: {
            QStringList taken;
            if (!ModMenu::takeSettings(item.from, item.to, &taken, error))
                return false;
            if (!taken.isEmpty())
                r.notes << XT("The mod menu's settings taken from XSEmu: %1.").arg(taken.join(QStringLiteral(", ")));
            break;
        }
        case Item::Kind::Settings: {
            const QString mine = settings.fileName();
            if (QFileInfo::exists(mine)) {
                QDir().mkpath(backupRoot);
                if (!CopyVerify::copyFile(mine, QDir(backupRoot).filePath(QStringLiteral("settings.ini")), error))
                    return false;
                copier.backedUp = true;
            }
            mergeSettings(item.from, settings, &r.notes);
            break;
        }
        }
    }
    if (copier.backedUp)
        r.backup = backupRoot;
    return true;
}

}
