#include "core/CacheTools.h"

#include "core/Language.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace CacheTools {

namespace {

const QString kStamp = QStringLiteral("yyyyMMdd-HHmmss");

bool safeName(const QString& name)
{
    return !name.isEmpty() && !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\')) && !name.startsWith(QLatin1Char('.'));
}

bool writeJson(const QString& path, const QJsonObject& o)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return f.commit();
}

QJsonObject readJson(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool isCacheFolder(const QString& dir)
{
    const QFileInfo fi(dir);
    return fi.fileName().compare(QLatin1String("cache"), Qt::CaseInsensitive) == 0 && !QDir(dir).isRoot();
}

}

QString cacheDir(const QString& runnerDir) { return runnerDir.isEmpty() ? QString() : QDir(runnerDir).filePath(QStringLiteral("cache")); }

Size size(const QString& dir)
{
    Size s;
    if (dir.isEmpty())
        return s;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        s.bytes += it.fileInfo().size();
        ++s.files;
    }
    return s;
}

QString backupsRoot(const QString& launcherData, const QString& runner)
{
    return QDir(launcherData).filePath(QStringLiteral("cache-backups/") + runner);
}

QList<Backup> backups(const QString& launcherData, const QString& runner)
{
    QList<Backup> out;
    if (!safeName(runner))
        return out;
    const QDir r(backupsRoot(launcherData, runner));
    for (const QString& stamp : r.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (stamp.contains(QLatin1Char('.')))
            continue;
        const QJsonObject o = readJson(r.filePath(stamp + QStringLiteral("/backup.json")));
        if (o.isEmpty() || !QFileInfo(r.filePath(stamp + QStringLiteral("/cache"))).isDir())
            continue;
        Backup b;
        b.path = QDir::cleanPath(r.filePath(stamp));
        b.runner = runner;
        b.at = QDateTime::fromString(stamp, kStamp);
        b.gpu = o.value(QLatin1String("gpu")).toString();
        b.driver = o.value(QLatin1String("driver")).toString();
        b.bytes = o.value(QLatin1String("bytes")).toInteger();
        if (b.at.isValid())
            out << b;
    }
    std::sort(out.begin(), out.end(), [](const Backup& a, const Backup& b) { return a.at > b.at; });
    return out;
}

bool backup(const QString& launcherData, const QString& runner, const QString& dir, const QString& gpu, const QString& driver,
            const CopyVerify::Progress& progress, const std::atomic_bool* cancel, QString* error, Backup* made)
{
    if (!safeName(runner)) {
        if (error)
            *error = XT("Not a runner the launcher knows.");
        return false;
    }
    if (!QFileInfo(dir).isDir()) {
        if (error)
            *error = XT("The runner has no cache yet.");
        return false;
    }
    const QDir r(backupsRoot(launcherData, runner));
    QString stamp = QDateTime::currentDateTime().toString(kStamp);
    while (QFileInfo::exists(r.filePath(stamp)) || QFileInfo::exists(r.filePath(stamp + QStringLiteral(".part"))))
        stamp = QDateTime::fromString(stamp, kStamp).addSecs(1).toString(kStamp);
    const QString part = r.filePath(stamp + QStringLiteral(".part"));
    if (!QDir().mkpath(part)) {
        if (error)
            *error = XT("Could not create %1.").arg(QDir::toNativeSeparators(part));
        return false;
    }
    if (!CopyVerify::copyTree(dir, QDir(part).filePath(QStringLiteral("cache")), {}, progress, cancel, error)) {
        QDir(part).removeRecursively();
        return false;
    }
    const qint64 bytes = CopyVerify::treeBytes(QDir(part).filePath(QStringLiteral("cache")));
    QJsonObject o;
    o.insert(QStringLiteral("runner"), runner);
    o.insert(QStringLiteral("gpu"), gpu);
    o.insert(QStringLiteral("driver"), driver);
    o.insert(QStringLiteral("bytes"), bytes);
    o.insert(QStringLiteral("from"), QDir::toNativeSeparators(dir));
    if (!writeJson(QDir(part).filePath(QStringLiteral("backup.json")), o) || !QDir().rename(part, r.filePath(stamp))) {
        QDir(part).removeRecursively();
        if (error)
            *error = XT("Could not finish the backup in %1.").arg(QDir::toNativeSeparators(r.path()));
        return false;
    }
    // only the newest is kept
    for (const Backup& b : backups(launcherData, runner)) {
        if (QFileInfo(b.path).fileName() != stamp)
            QDir(b.path).removeRecursively();
    }
    if (made) {
        made->path = QDir::cleanPath(r.filePath(stamp));
        made->runner = runner;
        made->at = QDateTime::fromString(stamp, kStamp);
        made->gpu = gpu;
        made->driver = driver;
        made->bytes = bytes;
    }
    return true;
}

bool restore(const Backup& b, const QString& dir, const CopyVerify::Progress& progress, const std::atomic_bool* cancel, QString* error)
{
    if (!isCacheFolder(dir)) {
        if (error)
            *error = XT("%1 is not a runner's cache folder.").arg(QDir::toNativeSeparators(dir));
        return false;
    }
    const QString copy = dir + QStringLiteral(".restoring");
    const QString old = dir + QStringLiteral(".replaced");
    QDir(copy).removeRecursively();
    QDir(copy + QStringLiteral(".part")).removeRecursively();
    if (!CopyVerify::copyTree(QDir(b.path).filePath(QStringLiteral("cache")), copy, {}, progress, cancel, error))
        return false;
    QDir(old).removeRecursively();
    if (QFileInfo::exists(dir) && !QDir().rename(dir, old)) {
        QDir(copy).removeRecursively();
        if (error)
            *error = XT("The cache is in use: close the game and try again.");
        return false;
    }
    if (!QDir().rename(copy, dir)) {
        QDir().rename(old, dir);
        QDir(copy).removeRecursively();
        if (error)
            *error = XT("Could not put the backup in place of the cache.");
        return false;
    }
    QDir(old).removeRecursively();
    return true;
}

bool clear(const QString& dir, QString* error)
{
    if (!isCacheFolder(dir)) {
        if (error)
            *error = XT("%1 is not a runner's cache folder.").arg(QDir::toNativeSeparators(dir));
        return false;
    }
    bool ok = true;
    const QDir d(dir);
    for (const QFileInfo& fi : d.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
        const bool gone = fi.isDir() && !fi.isSymLink() ? QDir(fi.filePath()).removeRecursively() : QFile::remove(fi.filePath());
        ok = ok && gone;
    }
    if (!ok && error)
        *error = XT("Some files in the cache could not be deleted: close the game and try again.");
    return ok;
}

bool fits(const Backup& b, const QString& gpu, const QString& driver)
{
    const bool gpuOk = b.gpu.isEmpty() || gpu.isEmpty() || b.gpu == gpu;
    const bool driverOk = b.driver.isEmpty() || driver.isEmpty() || b.driver == driver;
    return gpuOk && driverOk;
}

bool driverChanged(const QString& launcherData, const QString& gpu, const QString& driver, QString* before)
{
    if (driver.isEmpty())
        return false;
    const QString path = QDir(launcherData).filePath(QStringLiteral("gpu-driver.json"));
    const QJsonObject o = readJson(path);
    const QString was = o.value(QLatin1String("driver")).toString();
    const QString wasGpu = o.value(QLatin1String("gpu")).toString();
    if (before)
        *before = was;
    if (was == driver && wasGpu == gpu)
        return false;
    QDir().mkpath(launcherData);
    QJsonObject now;
    now.insert(QStringLiteral("gpu"), gpu);
    now.insert(QStringLiteral("driver"), driver);
    if (!was.isEmpty())
        now.insert(QStringLiteral("noticeFrom"), wasGpu == gpu ? was : wasGpu + QStringLiteral(" ") + was);
    else if (o.contains(QLatin1String("noticeFrom")))
        now.insert(QStringLiteral("noticeFrom"), o.value(QLatin1String("noticeFrom")));
    writeJson(path, now);
    return !was.isEmpty();
}

QString driverNotice(const QString& launcherData)
{
    return readJson(QDir(launcherData).filePath(QStringLiteral("gpu-driver.json"))).value(QLatin1String("noticeFrom")).toString();
}

void dismissDriverNotice(const QString& launcherData)
{
    const QString path = QDir(launcherData).filePath(QStringLiteral("gpu-driver.json"));
    QJsonObject o = readJson(path);
    if (o.isEmpty())
        return;
    o.remove(QStringLiteral("noticeFrom"));
    writeJson(path, o);
}

}
