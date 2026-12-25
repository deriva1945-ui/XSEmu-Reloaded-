#include "core/ModMenu.h"

#include "core/Language.h"
#include "core/ModMenuUpdate.h"
#include "core/Paths.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

namespace ModMenu {

namespace {

const QString kProxy = QStringLiteral("xinput1_4.dll");
const QString kNew = QStringLiteral(".xsemu-new");
const QString kOld = QStringLiteral(".xsemu-old");

// A relative path that stays inside its folder: no drive, no root, no "..".
bool isInside(const QString& rel)
{
    if (rel.isEmpty() || QDir::isAbsolutePath(rel) || rel.contains(QLatin1Char(':')) || rel.startsWith(QLatin1Char('/')))
        return false;
    const QStringList parts = rel.split(QLatin1Char('/'));
    return std::none_of(parts.cbegin(), parts.cend(), [](const QString& p) { return p.isEmpty() || p == QLatin1String("..") || p == QLatin1String("."); });
}

QByteArray sha256Of(const QString& path, qint64* bytes = nullptr)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f))
        return {};
    if (bytes)
        *bytes = f.size();
    return hash.result().toHex();
}

bool readJson(const QString& path, QJsonObject* out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QByteArray data = f.readAll();
    if (data.startsWith("\xEF\xBB\xBF"))
        data.remove(0, 3);
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    *out = doc.object();
    return true;
}

bool parsePackage(const QJsonObject& o, const QString& dir, Package* out, QString* error)
{
    Package p;
    p.dir = dir;
    p.json = o;
    p.name = o.value(QLatin1String("nombre")).toString();
    p.version = o.value(QLatin1String("version")).toString();
    p.license = o.value(QLatin1String("licencia")).toString();
    QSet<QString> seen;
    for (const QJsonValue& v : o.value(QLatin1String("archivos")).toArray()) {
        const QJsonObject f = v.toObject();
        File file;
        file.path = f.value(QLatin1String("ruta")).toString().replace(QLatin1Char('\\'), QLatin1Char('/'));
        file.bytes = f.value(QLatin1String("bytes")).toInteger(-1);
        file.sha256 = f.value(QLatin1String("sha256")).toString().toLower().toLatin1();
        if (!isInside(file.path) || seen.contains(file.path.toLower())) {
            if (error)
                *error = XT("The mod menu's package names a file it may not install: %1").arg(file.path);
            return false;
        }
        seen.insert(file.path.toLower());
        p.files << file;
    }
    if (p.version.isEmpty() || p.files.isEmpty()) {
        if (error)
            *error = XT("The mod menu's package has no version or no files.");
        return false;
    }
    *out = p;
    return true;
}

// The installed record, when there is one that reads.
bool readRecord(const QString& programDir, Package* out, QJsonObject* raw = nullptr)
{
    QJsonObject o;
    if (!readJson(QDir(programDir).filePath(recordPath()), &o))
        return false;
    if (raw)
        *raw = o;
    return parsePackage(o, programDir, out, nullptr);
}

// The folders the list makes, deepest first.
QStringList foldersOf(const QList<File>& files)
{
    QSet<QString> dirs;
    for (const File& f : files) {
        QString d = QFileInfo(f.path).path();
        while (!d.isEmpty() && d != QLatin1String(".")) {
            dirs.insert(d);
            d = QFileInfo(d).path();
        }
    }
    QStringList out(dirs.cbegin(), dirs.cend());
    std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) { return a.count(QLatin1Char('/')) > b.count(QLatin1Char('/')) || (a.count(QLatin1Char('/')) == b.count(QLatin1Char('/')) && a < b); });
    return out;
}

QString freeBackupName(const QDir& dir)
{
    QString name = kProxy + QStringLiteral(".bak");
    for (int i = 1; QFileInfo::exists(dir.filePath(name)); ++i)
        name = kProxy + QStringLiteral(".bak%1").arg(i);
    return name;
}

} // namespace

QString recordPath()
{
    return QStringLiteral("shvi/alicuecanov6/paquete.json");
}

QString shippedDir()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("mods/AlicuecanoV6"));
}

QString updatesDir()
{
    return QDir(Paths::modsDir()).filePath(QStringLiteral("paquetes/AlicuecanoV6"));
}

QString bundledDir()
{
    const QByteArray env = qgetenv("XSEMU_MODMENU_PACKAGE");
    if (!env.isEmpty())
        return QString::fromLocal8Bit(env);
    const QString shipped = shippedDir();
    const QString updated = updatesDir();
    Package a;
    Package b;
    if (!readPackage(updated, &b, nullptr))
        return shipped;
    if (!readPackage(shipped, &a, nullptr))
        return updated;
    return ModMenuUpdate::compareVersions(b.version, a.version) > 0 ? updated : shipped;
}

bool readPackage(const QString& dir, Package* out, QString* error)
{
    QJsonObject o;
    if (!readJson(QDir(dir).filePath(QStringLiteral("paquete.json")), &o)) {
        if (error)
            *error = XT("The mod menu's package is missing or unreadable: %1").arg(QDir::toNativeSeparators(dir));
        return false;
    }
    return parsePackage(o, dir, out, error);
}

bool verifyPackage(const Package& package, QString* error)
{
    const QDir dir(package.dir);
    for (const File& f : package.files) {
        qint64 bytes = -1;
        const QByteArray sum = sha256Of(dir.filePath(f.path), &bytes);
        if (sum.isEmpty() || (f.bytes >= 0 && bytes != f.bytes) || sum != f.sha256) {
            if (error)
                *error = XT("A file of the mod menu's package does not match its SHA-256: %1").arg(f.path);
            return false;
        }
    }
    return true;
}

bool appliesTo(const QString& runnerId)
{
    return runnerId == QLatin1String("larp") || runnerId == QLatin1String("larp-amd") || runnerId == QLatin1String("larp-arc")
        || runnerId == QLatin1String("vodka") || runnerId == QLatin1String("vodka-rdna") || runnerId == QLatin1String("vodka-continued");
}

bool untestedOn(const QString& runnerId)
{
    // VODKA: confirmed by the player, it behaves as larp
    return runnerId == QLatin1String("larp-arc") || runnerId == QLatin1String("vodka-rdna") || runnerId == QLatin1String("vodka-continued");
}

QString untestedNotice(const QString& runnerName)
{
    return XT("Not tried with %1 yet: if the menu does not show up or the game fails, turn it off here.").arg(runnerName);
}

void addEnvironment(const QString& runnerId, const QString& modsRoot, QProcessEnvironment* environment)
{
    if (!environment || !appliesTo(runnerId))
        return;
    const QString data = dataDir(modsRoot);
    QDir().mkpath(data);
    environment->insert(QString::fromLatin1(kDataEnv), QDir::toNativeSeparators(data));
}

bool isShviProxy(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 64 * 1024 * 1024)
        return false;
    const QByteArray data = f.readAll().toLower();
    static const QByteArray wide = QByteArray("s\0h\0v\0i\0_\0c\0o\0r\0e\0.\0d\0l\0l", 26);
    return data.contains("shvi_core.dll") || data.contains(wide);
}

Status status(const QString& programDir, const Package* bundled)
{
    Status s;
    const QDir dir(programDir);
    const QString proxy = dir.filePath(kProxy);
    const bool hasProxy = QFileInfo::exists(proxy);
    const bool ours = hasProxy && isShviProxy(proxy);
    Package record;
    if (readRecord(programDir, &record)) {
        s.version = record.version;
        s.state = ours && bundled && record.version == bundled->version ? State::Installed : State::Outdated;
        s.foreignXinput = hasProxy && !ours;
        return s;
    }
    if (ours) {
        s.state = State::Outdated;
        s.byHand = true;
        return s;
    }
    s.foreignXinput = hasProxy;
    return s;
}

bool install(const Package& package, const QString& programDir, QString* error, QString* note)
{
    if (note)
        note->clear();
    const QDir src(package.dir);
    const QDir dst(programDir);
    if (!dst.exists()) {
        if (error)
            *error = XT("The runner's program folder is not there: %1").arg(QDir::toNativeSeparators(programDir));
        return false;
    }
    if (!verifyPackage(package, error))
        return false;

    Package previous;
    QJsonObject previousRaw;
    const bool hadRecord = readRecord(programDir, &previous, &previousRaw);
    QString backup = previousRaw.value(QLatin1String("copiaXinput")).toString();
    const QString proxy = dst.filePath(kProxy);
    const bool foreign = QFileInfo::exists(proxy) && !isShviProxy(proxy);

    // 1. stage every file beside its place, and check the copy
    QStringList staged;
    const auto dropStaged = [&] {
        for (const QString& s : std::as_const(staged))
            QFile::remove(s);
    };
    for (const File& f : package.files) {
        const QString to = dst.filePath(f.path);
        const QString tmp = to + kNew;
        if (!dst.mkpath(QFileInfo(f.path).path())) {
            dropStaged();
            if (error)
                *error = XT("Could not make the folder for %1.").arg(f.path);
            return false;
        }
        QFile::remove(tmp);
        if (!QFile::copy(src.filePath(f.path), tmp) || sha256Of(tmp) != f.sha256) {
            QFile::remove(tmp);
            dropStaged();
            if (error)
                *error = XT("Could not copy %1 into the runner's folder.").arg(f.path);
            return false;
        }
        staged << tmp;
    }

    // 2. swap them in; on a failure put back what was swapped
    struct Swap { QString to; QString old; };
    QList<Swap> done;
    QString backupNow;
    const auto rollBack = [&] {
        for (auto it = done.crbegin(); it != done.crend(); ++it) {
            QFile::remove(it->to);
            if (!it->old.isEmpty())
                QFile::rename(it->old, it->to);
        }
        dropStaged();
    };
    for (const File& f : package.files) {
        const QString to = dst.filePath(f.path);
        Swap swap{to, {}};
        if (QFileInfo::exists(to)) {
            if (f.path.compare(kProxy, Qt::CaseInsensitive) == 0 && foreign) {
                backupNow = freeBackupName(dst);
                swap.old = dst.filePath(backupNow);
            } else {
                swap.old = to + kOld;
                QFile::remove(swap.old);
            }
            if (!QFile::rename(to, swap.old)) {
                rollBack();
                if (error)
                    *error = XT("%1 is in use or read-only. Close the game and try again.").arg(f.path);
                return false;
            }
        }
        done << swap;
        if (!QFile::rename(to + kNew, to)) {
            rollBack();
            if (error)
                *error = XT("Could not put %1 in place.").arg(f.path);
            return false;
        }
        staged.removeAll(to + kNew);
    }

    // 3. the record: the package's list and what was set aside. XSEmu Reloaded: written before what the
    // swap kept is dropped, so a record that cannot be written puts everything back as it was
    if (!backupNow.isEmpty())
        backup = backupNow;
    QJsonObject record = package.json;
    if (!backup.isEmpty())
        record.insert(QLatin1String("copiaXinput"), backup);
    record.insert(QLatin1String("instaladoPor"), QStringLiteral("XSEmu Reloaded"));
    dst.mkpath(QFileInfo(recordPath()).path());
    QSaveFile out(dst.filePath(recordPath()));
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(record).toJson(QJsonDocument::Indented)) < 0 || !out.commit()) {
        rollBack();
        for (const QString& d : foldersOf(package.files))
            dst.rmdir(d); // only the folders the swap made and left empty
        if (error)
            *error = XT("The mod menu's record could not be written, so it was not put in place.");
        return false;
    }

    // 4. drop what the swap kept, and the files an older version had that this one does not
    for (const Swap& s : std::as_const(done)) {
        if (s.old.endsWith(kOld))
            QFile::remove(s.old);
    }
    if (hadRecord) {
        QSet<QString> now;
        for (const File& f : package.files)
            now.insert(f.path.toLower());
        for (const File& f : std::as_const(previous.files)) {
            if (!now.contains(f.path.toLower()))
                QFile::remove(dst.filePath(f.path));
        }
    }
    if (!backupNow.isEmpty() && note)
        *note = XT("There was another xinput1_4.dll in the runner's folder: it is kept as %1 and comes back when you remove the mod menu.").arg(backup);
    return true;
}

bool remove(const QString& programDir, const Package* bundled, QString* error, QString* note)
{
    if (note)
        note->clear();
    const QDir dst(programDir);
    Package list;
    QJsonObject raw;
    const bool hadRecord = readRecord(programDir, &list, &raw);
    if (!hadRecord) {
        if (!bundled || !isShviProxy(dst.filePath(kProxy))) {
            if (error)
                *error = XT("The mod menu is not installed here.");
            return false;
        }
        list = *bundled; // installed by hand: the bundled list says what it is made of
    }

    QStringList stuck;
    for (const File& f : std::as_const(list.files)) {
        const QString path = dst.filePath(f.path);
        if (!QFileInfo::exists(path))
            continue;
        // the proxy goes only while it is ScriptHook VI's: another program's xinput1_4.dll stays
        if (f.path.compare(kProxy, Qt::CaseInsensitive) == 0 && !isShviProxy(path))
            continue;
        if (!QFile::remove(path))
            stuck << f.path;
    }
    if (!stuck.isEmpty()) {
        if (error)
            *error = XT("Some files are in use or read-only (close the game and try again): %1").arg(stuck.join(QStringLiteral(", ")));
        return false;
    }
    QFile::remove(dst.filePath(recordPath()));

    const QString backup = raw.value(QLatin1String("copiaXinput")).toString();
    if (!backup.isEmpty() && isInside(backup) && QFileInfo::exists(dst.filePath(backup))) {
        if (!QFileInfo::exists(dst.filePath(kProxy)) && QFile::rename(dst.filePath(backup), dst.filePath(kProxy))) {
            if (note)
                *note = XT("The xinput1_4.dll that was there before is back in place.");
        } else if (note) {
            *note = XT("The earlier xinput1_4.dll is still kept as %1.").arg(backup);
        }
    }
    for (const QString& d : foldersOf(list.files))
        dst.rmdir(d); // only when empty
    dst.rmdir(QFileInfo(recordPath()).path());
    return true;
}

QString dataDir(const QString& modsRoot)
{
    return QDir(modsRoot).filePath(QStringLiteral("data/AlicuecanoV6"));
}

QStringList settingsFiles()
{
    return {QStringLiteral("ajustes.ini"), QStringLiteral("garaje.txt"), QStringLiteral("lugares.txt")};
}

QStringList settingsIn(const QString& programDir)
{
    QStringList out;
    if (programDir.isEmpty())
        return out;
    const QDir menu(QDir(programDir).filePath(QStringLiteral("shvi/alicuecanov6")));
    for (const QString& name : settingsFiles()) {
        if (QFileInfo(menu.filePath(name)).isFile())
            out << name;
    }
    return out;
}

namespace {
QString takenPath(const QString& dataDir) { return QDir(dataDir).filePath(QStringLiteral("taken.json")); }
QSet<QByteArray> takenSums(const QString& dataDir)
{
    QJsonObject o;
    QSet<QByteArray> out;
    if (readJson(takenPath(dataDir), &o)) {
        for (const QJsonValue& v : o.value(QLatin1String("sha256")).toArray())
            out.insert(v.toString().toLatin1());
    }
    return out;
}
}

QStringList pendingSettings(const QString& programDir, const QString& dataDir)
{
    QStringList out;
    const QSet<QByteArray> taken = takenSums(dataDir);
    const QDir menu(QDir(programDir).filePath(QStringLiteral("shvi/alicuecanov6")));
    for (const QString& name : settingsIn(programDir)) {
        const QByteArray sum = sha256Of(menu.filePath(name));
        if (!taken.contains(sum) && sha256Of(QDir(dataDir).filePath(name)) != sum)
            out << name;
    }
    return out;
}

bool takeSettings(const QString& programDir, const QString& dataDir, QStringList* taken, QString* error)
{
    if (taken)
        taken->clear();
    const QDir menu(QDir(programDir).filePath(QStringLiteral("shvi/alicuecanov6")));
    if (!QDir().mkpath(dataDir)) {
        if (error)
            *error = XT("Could not make %1.").arg(QDir::toNativeSeparators(dataDir));
        return false;
    }
    const QDir to(dataDir);
    QSet<QByteArray> sums = takenSums(dataDir);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    for (const QString& name : settingsIn(programDir)) {
        const QString target = to.filePath(name);
        if (QFileInfo::exists(target) && !QFile::rename(target, to.filePath(name + QStringLiteral(".antes-") + stamp))) {
            if (error)
                *error = XT("Could not keep the earlier %1 aside.").arg(QDir::toNativeSeparators(target));
            return false;
        }
        if (!QFile::copy(menu.filePath(name), target)) {
            if (error)
                *error = XT("Could not copy %1 to %2.").arg(name, QDir::toNativeSeparators(dataDir));
            return false;
        }
        QFile(target).setPermissions(QFile(target).permissions() | QFileDevice::WriteOwner);
        sums.insert(sha256Of(target));
        if (taken)
            *taken << name;
    }
    QJsonArray list;
    for (const QByteArray& sum : std::as_const(sums))
        list.append(QString::fromLatin1(sum));
    QSaveFile out(takenPath(dataDir));
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(QJsonObject{{QStringLiteral("sha256"), list}}).toJson(QJsonDocument::Indented));
        out.commit();
    }
    return true;
}

bool setAside(const QString& programDir, const Package* bundled, const QString& into, int* moved, QString* error)
{
    if (moved)
        *moved = 0;
    const QDir from(programDir);
    Package list;
    if (!readRecord(programDir, &list)) {
        if (!bundled) {
            if (error)
                *error = XT("This copy of the launcher does not carry the mod menu's package.");
            return false;
        }
        list = *bundled;
    }
    QStringList paths;
    for (const File& f : std::as_const(list.files))
        paths << f.path;
    paths << recordPath();
    if (!paths.contains(kProxy, Qt::CaseInsensitive))
        paths << kProxy;
    const QDir to(into);
    for (const QString& rel : std::as_const(paths)) {
        const QString source = from.filePath(rel);
        if (!QFileInfo(source).isFile() || (rel.compare(kProxy, Qt::CaseInsensitive) == 0 && !isShviProxy(source)))
            continue;
        const QString target = to.filePath(rel);
        if (!QDir().mkpath(QFileInfo(target).absolutePath()) || QFileInfo::exists(target)
            || (!QFile::rename(source, target) && !(QFile::copy(source, target) && QFile::remove(source)))) {
            if (error)
                *error = XT("Could not move %1 to %2. Close the game and try again; what was moved stays there.")
                             .arg(QDir::toNativeSeparators(rel), QDir::toNativeSeparators(into));
            return false;
        }
        if (moved)
            ++*moved;
    }
    for (const QString& d : foldersOf(list.files))
        from.rmdir(d); // only when empty
    from.rmdir(QFileInfo(recordPath()).path());
    return true;
}

}
