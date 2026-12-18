#include "core/XsemuImport.h"

#include "core/Format.h"
#include "core/Language.h"
#include "core/ModMenu.h"
#include "core/SaveSnapshots.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>

#include <algorithm>

namespace XsemuImport {

namespace {

const QString kStamp = QStringLiteral("yyyyMMdd-HHmmss");
const QStringList kTitleSettings{QStringLiteral("settings.ini"), QStringLiteral("menu_style.ini")};

bool leftBehind(const QString& name)
{
    return name.endsWith(QLatin1String(".dmp"), Qt::CaseInsensitive) || name.endsWith(QLatin1String(".part"), Qt::CaseInsensitive);
}

// the files under dir (relative paths), without what stays behind and the first-level names in skip
QStringList filesUnder(const QString& dir, const QStringList& skip = {})
{
    QStringList out;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (leftBehind(it.fileName()))
            continue;
        const QString rel = QDir(dir).relativeFilePath(it.filePath());
        if (!skip.isEmpty() && skip.contains(rel.section(QLatin1Char('/'), 0, 0), Qt::CaseInsensitive))
            continue;
        out << rel;
    }
    out.sort();
    return out;
}

qint64 bytesOf(const QString& dir, const QStringList& rels)
{
    qint64 total = 0;
    for (const QString& rel : rels)
        total += QFileInfo(QDir(dir).filePath(rel)).size();
    return total;
}

bool sameFile(const QFileInfo& a, const QFileInfo& b)
{
    if (a.size() != b.size())
        return false;
    if (a.lastModified() == b.lastModified())
        return true;
    return CopyVerify::sha256(a.filePath()) == CopyVerify::sha256(b.filePath());
}

// how many of the files are here and different (by size, which is cheap; the copy itself checks fully)
int differing(const QString& from, const QString& to, const QStringList& rels, bool full)
{
    int n = 0;
    for (const QString& rel : rels) {
        const QFileInfo dst(QDir(to).filePath(rel));
        if (!dst.exists())
            continue;
        const QFileInfo src(QDir(from).filePath(rel));
        if (full ? !sameFile(src, dst) : src.size() != dst.size())
            ++n;
    }
    return n;
}

// a save folder's saves: the folders three levels down (<xuid>/<scid>/<save>) when every file is in
// one, else the whole folder as one ("")
QStringList partsOf(const QString& saves)
{
    QSet<QString> parts;
    bool loose = false;
    for (const QString& rel : filesUnder(saves)) {
        const QStringList segs = rel.split(QLatin1Char('/'));
        if (segs.size() >= 4)
            parts.insert(segs.mid(0, 3).join(QLatin1Char('/')));
        else
            loose = true;
    }
    if (loose || parts.isEmpty())
        return {QString()};
    QStringList out(parts.begin(), parts.end());
    out.sort();
    return out;
}

QByteArray hashOf(const QString& dir)
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    for (const QString& rel : filesUnder(dir)) {
        h.addData(rel.toUtf8());
        h.addData(CopyVerify::sha256(QDir(dir).filePath(rel)));
    }
    return h.result();
}

bool hasFiles(const QString& dir) { return !filesUnder(dir).isEmpty(); }

QString compact(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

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

// the settings of XSEmu's settings.ini that mean the same here and only fill what is not set
bool generalKey(const QString& key)
{
    static const QStringList exact{QStringLiteral("games/play"),      QStringLiteral("games/overrides"),  QStringLiteral("runners/options"),
                                   QStringLiteral("runners/setup"),   QStringLiteral("runners/folder"),   QStringLiteral("runners/locations"),
                                   QStringLiteral("runners/custom"),  QStringLiteral("runners/terms"),    QStringLiteral("runners/catalogUrl"),
                                   QStringLiteral("emulator/path"),   QStringLiteral("emulator/busyMarker"), QStringLiteral("shaders/cacheDir"),
                                   QStringLiteral("app/firstLaunchDone"), QStringLiteral("app/quickStartStep"), QStringLiteral("saves/found"),
                                   QStringLiteral("covers/lookups"),  QStringLiteral("core/settingsSchema")};
    static const QStringList prefixes{QStringLiteral("update/"), QStringLiteral("migrations/"), QStringLiteral("warmup/"), QStringLiteral("diagnosis/")};
    if (exact.contains(key))
        return false;
    for (const QString& p : prefixes) {
        if (key.startsWith(p))
            return false;
    }
    return true;
}

// keys of `theirs` (two levels: id -> {name: value}) not set in `mine`, and set there differently
void compareNested(const QJsonObject& theirs, const QJsonObject& mine, int* add, int* differ)
{
    *add = 0;
    *differ = 0;
    for (auto it = theirs.begin(); it != theirs.end(); ++it) {
        const QJsonObject other = it.value().toObject();
        const QJsonObject entry = mine.value(it.key()).toObject();
        for (auto o = other.begin(); o != other.end(); ++o) {
            if (!entry.contains(o.key()))
                ++*add;
            else if (entry.value(o.key()) != o.value())
                ++*differ;
        }
    }
}

int fillNested(const QJsonObject& theirs, QJsonObject& mine)
{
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
        if (!entry.isEmpty())
            mine.insert(it.key(), entry);
    }
    return added;
}

struct Copier {
    const QString root;      // XSEmu's folder, for the names kept aside
    const QString asideRoot; // xsemu-import\<stamp>
    const CopyVerify::Progress& progress;
    const std::atomic_bool* cancel;
    Report& report;
    qint64 total = 0;
    qint64 done = 0;
    bool asideUsed = false;

    QElapsedTimer sinceReport;

    // the interface hears of it about every 100 ms (and at the end), not once per file
    void step(qint64 bytes)
    {
        done += bytes;
        if (!progress)
            return;
        if (!sinceReport.isValid() || sinceReport.elapsed() >= 100 || done >= total) {
            sinceReport.restart();
            progress(done, total);
        }
    }

    // like files(), for what can be made again: the new ones are copied `threads` at a time, by size and time
    bool fastFiles(const QString& from, const QString& to, const QStringList& rels, QString* error, int threads = 4)
    {
        QList<CopyVerify::Job> jobs;
        for (const QString& rel : rels) {
            if (cancelled(error))
                return false;
            const QFileInfo src(QDir(from).filePath(rel));
            const QFileInfo dst(QDir(to).filePath(rel));
            if (!dst.exists()) {
                jobs.append({src.filePath(), dst.filePath(), src.size()});
                continue;
            }
            if (sameFile(src, dst)) {
                ++report.same;
            } else {
                ++report.keptHere; // the one here stays; XSEmu's goes aside
                const QString aside = QDir(asideRoot).filePath(QStringLiteral("XSEmu/") + QDir(root).relativeFilePath(src.filePath()));
                if (!CopyVerify::copyFast(src.filePath(), aside, error))
                    return false;
                asideUsed = true;
            }
            step(src.size());
        }
        const bool ok = CopyVerify::copyMany(
            jobs, threads,
            [this](qint64 bytes) {
                ++report.copied;
                report.bytes += bytes;
                step(bytes);
            },
            cancel, error);
        if (!ok && error && error->isEmpty())
            cancelled(error);
        return ok;
    }

    bool cancelled(QString* error) const
    {
        if (cancel && cancel->load()) {
            if (error)
                *error = XT("Cancelled. What was copied so far stays; nothing was lost.");
            return true;
        }
        return false;
    }

    // one file: new here (copied), the same (nothing), or here and different (kept; XSEmu's aside)
    bool file(const QString& from, const QString& to, QString* error, bool keepAside = true)
    {
        const QFileInfo src(from);
        const QFileInfo dst(to);
        if (dst.exists()) {
            if (sameFile(src, dst)) {
                ++report.same;
            } else {
                ++report.keptHere;
                if (keepAside) {
                    const QString aside = QDir(asideRoot).filePath(QStringLiteral("XSEmu/") + QDir(root).relativeFilePath(from));
                    QFile::remove(aside);
                    if (!CopyVerify::copyFile(from, aside, error))
                        return false;
                    asideUsed = true;
                }
            }
            step(src.size());
            return true;
        }
        QDir().mkpath(dst.absolutePath());
        if (!CopyVerify::copyFile(from, to, error))
            return false;
        // the copy keeps XSEmu's time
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

    bool files(const QString& from, const QString& to, const QStringList& rels, QString* error, bool keepAside = true)
    {
        for (const QString& rel : rels) {
            if (cancelled(error))
                return false;
            if (!file(QDir(from).filePath(rel), QDir(to).filePath(rel), error, keepAside))
                return false;
        }
        return true;
    }
};

QString gameName(const QHash<QString, QString>& names, const QString& key, const QString& title)
{
    const QString n = names.value(key);
    if (!n.isEmpty())
        return n;
    return key.startsWith(QLatin1String("titleid-")) ? XT("Game %1").arg(title.toUpper()) : key;
}

}

QJsonObject jsonValue(const QSettings& settings, const QString& key)
{
    const QVariant v = settings.value(key);
    if (v.typeId() == QMetaType::QVariantMap)
        return QJsonObject::fromVariantMap(v.toMap());
    // written without quotes, a JSON object is split by QSettings at its commas: joined back
    const QString text = v.typeId() == QMetaType::QStringList ? v.toStringList().join(QLatin1Char(',')) : v.toString();
    return QJsonDocument::fromJson(text.toUtf8()).object();
}

qint64 addPlayTime(const QJsonObject& theirs, QJsonObject& mine)
{
    const qint64 secs = theirs.value(QLatin1String("seconds")).toInteger();
    const qint64 brought = mine.value(QLatin1String("xsemuSeconds")).toInteger();
    const qint64 add = secs - brought;
    if (add > 0) {
        mine.insert(QStringLiteral("seconds"), mine.value(QLatin1String("seconds")).toInteger() + add);
        mine.insert(QStringLiteral("xsemuSeconds"), secs);
    }
    const QDateTime theirLast = QDateTime::fromString(theirs.value(QLatin1String("last")).toString(), Qt::ISODate);
    const QDateTime myLast = QDateTime::fromString(mine.value(QLatin1String("last")).toString(), Qt::ISODate);
    if (theirLast.isValid() && (!myLast.isValid() || theirLast > myLast)) {
        mine.insert(QStringLiteral("last"), theirs.value(QLatin1String("last")));
        if (theirs.contains(QLatin1String("lastRun")))
            mine.insert(QStringLiteral("lastRun"), theirs.value(QLatin1String("lastRun")));
    }
    return qMax<qint64>(0, add);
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

Plan plan(const QString& root, const QString& runnersDir, const QString& launcherData, const QString& modsDir, const QHash<QString, QString>& packages,
          const QHash<QString, QString>& names)
{
    Plan p;
    p.root = root;
    if (root.isEmpty() || !QFileInfo(root).isDir())
        return p;
    // never this launcher's own folders
    if (QDir::cleanPath(root).compare(QDir::cleanPath(QFileInfo(runnersDir).absolutePath()), Qt::CaseInsensitive) == 0)
        return p;
    const QString launcher = QDir(root).filePath(QStringLiteral("XSEmuLauncher"));
    const QString ini = QDir(launcher).filePath(QStringLiteral("settings.ini"));
    const QString myIni = QDir(launcherData).filePath(QStringLiteral("settings.ini"));

    // the settings first: play time and per-game settings, by game
    if (QFileInfo(ini).isFile()) {
        const QSettings theirs(ini, QSettings::IniFormat);
        const QSettings mine(myIni, QSettings::IniFormat);
        const QJsonObject theirPlay = jsonValue(theirs, QStringLiteral("games/play"));
        const QJsonObject myPlay = jsonValue(mine, QStringLiteral("games/play"));
        for (auto it = theirPlay.begin(); it != theirPlay.end(); ++it) {
            const QJsonObject t = it.value().toObject();
            const QJsonObject m = myPlay.value(it.key()).toObject();
            const qint64 secs = t.value(QLatin1String("seconds")).toInteger();
            const qint64 here = m.value(QLatin1String("seconds")).toInteger();
            const qint64 brought = m.value(QLatin1String("xsemuSeconds")).toInteger();
            const qint64 add = secs - brought;
            if (add <= 0)
                continue;
            Item item;
            item.kind = Item::Kind::PlayTime;
            item.id = QStringLiteral("play/") + it.key();
            item.key = it.key();
            item.group = gameName(names, it.key(), {});
            item.what = XT("Play time");
            item.from = ini;
            if (brought > 0) {
                item.detail = XT("%1 more played in XSEmu since the last import: here it will be %2.").arg(Format::playTime(add), Format::playTime(here + add));
            } else if (here <= 0) {
                item.detail = XT("%1 played in XSEmu: here it will be the same.").arg(Format::playTime(secs));
            } else {
                // both have hours and none were brought before: maybe XSEmu's are counted here already
                item.detail = XT("%1 in XSEmu and %2 here: they are added up, %3 in all. If XSEmu's hours are already counted here, leave it unmarked.")
                                  .arg(Format::playTime(secs), Format::playTime(here), Format::playTime(here + add));
                item.checked = false;
                item.conflicts = 1;
            }
            p.items << item;
        }
        const QJsonObject theirOver = jsonValue(theirs, QStringLiteral("games/overrides"));
        const QJsonObject myOver = jsonValue(mine, QStringLiteral("games/overrides"));
        for (auto it = theirOver.begin(); it != theirOver.end(); ++it) {
            int add = 0;
            int differ = 0;
            compareNested(QJsonObject{{it.key(), it.value()}}, myOver, &add, &differ);
            if (add == 0)
                continue;
            Item item;
            item.kind = Item::Kind::GameSettings;
            item.id = QStringLiteral("overrides/") + it.key();
            item.key = it.key();
            item.group = gameName(names, it.key(), {});
            item.what = XT("Game settings");
            item.from = ini;
            item.conflicts = differ;
            item.detail = differ > 0 ? XT("%1 setting(s) not set here are added; %2 set differently here stay as they are.").arg(add).arg(differ)
                                     : XT("%1 setting(s) not set here are added.").arg(add);
            p.items << item;
        }
    }

    // by runner: the saves and data of each game, the cache, the controls, the mod menu's settings
    const QDir runners(QDir(root).filePath(QStringLiteral("runners")));
    for (const QString& id : runners.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!ModMenu::appliesTo(id) && !QFileInfo(QDir(runnersDir).filePath(id)).isDir())
            continue;
        const QString src = runners.filePath(id);
        const QString dst = QDir(runnersDir).filePath(id);
        const QString runnerGroup = XT("Runner %1").arg(id);
        for (const QString& base : {QString(), QStringLiteral("app/")}) {
            const QString where = base.isEmpty() ? QString() : XT(" (from its program folder)");
            const QString data = QDir(src).filePath(base + QStringLiteral("data"));
            const QString dstData = QDir(dst).filePath(QStringLiteral("data"));
            if (QFileInfo(data).isDir()) {
                for (const QString& title : QDir(data).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                    const QString game = packages.value(title.toUpper(), QStringLiteral("titleid-") + title.toUpper());
                    const QString name = gameName(names, game, title);
                    const QString from = QDir(data).filePath(title);
                    const QString to = QDir(dstData).filePath(title);
                    // its saves
                    const QString saves = QDir(from).filePath(QStringLiteral("saves"));
                    const QStringList saveFiles = filesUnder(saves);
                    if (!saveFiles.isEmpty()) {
                        Item item;
                        item.kind = Item::Kind::Saves;
                        item.id = QStringLiteral("saves/%1/%2data/%3").arg(id, base, title);
                        item.group = name;
                        item.what = XT("Saves with %1%2").arg(id, where);
                        item.from = saves;
                        item.to = QDir(to).filePath(QStringLiteral("saves"));
                        item.key = game;
                        item.runner = id;
                        item.label = name;
                        item.parts = partsOf(saves);
                        item.bytes = bytesOf(saves, saveFiles);
                        int fresh = 0;
                        for (const QString& part : std::as_const(item.parts)) {
                            const QString mine = part.isEmpty() ? item.to : QDir(item.to).filePath(part);
                            const QString theirs = part.isEmpty() ? saves : QDir(saves).filePath(part);
                            if (!hasFiles(mine))
                                ++fresh;
                            else if (part.isEmpty() ? differing(theirs, mine, filesUnder(theirs), true) > 0 : hashOf(theirs) != hashOf(mine))
                                ++item.conflicts;
                        }
                        const int count = item.parts.size();
                        QStringList says{XT("%1 save(s), each packed into a zip with the time it was saved (Saves page, \"XSEmu original\").").arg(count)};
                        if (fresh > 0)
                            says << XT("%1 not here yet: put in.").arg(fresh);
                        if (item.conflicts > 0)
                            says << XT("%1 different from the one here: the one here stays; XSEmu's can be restored from its zip.").arg(item.conflicts);
                        item.detail = says.join(QLatin1Char(' '));
                        p.items << item;
                    }
                    // larp's settings files of the game
                    QStringList settingsFiles;
                    for (const QString& f : kTitleSettings) {
                        if (QFileInfo(QDir(from).filePath(f)).isFile())
                            settingsFiles << f;
                    }
                    if (!settingsFiles.isEmpty()) {
                        Item item;
                        item.kind = Item::Kind::Files;
                        item.id = QStringLiteral("titlesettings/%1/%2data/%3").arg(id, base, title);
                        item.group = name;
                        item.what = XT("%1's settings of the game%2").arg(id, where);
                        item.from = from;
                        item.to = to;
                        item.files = settingsFiles;
                        item.bytes = bytesOf(from, settingsFiles);
                        item.conflicts = differing(from, to, settingsFiles, true);
                        item.detail = item.conflicts > 0
                            ? XT("%1. Different here: the ones here stay, XSEmu's are kept aside.").arg(settingsFiles.join(QStringLiteral(", ")))
                            : settingsFiles.join(QStringLiteral(", "));
                        p.items << item;
                    }
                    // the rest of its data (records, storage), without temp
                    const QStringList skip = QStringList{QStringLiteral("saves"), QStringLiteral("temp")} + kTitleSettings;
                    const QStringList rest = filesUnder(from, skip);
                    if (!rest.isEmpty()) {
                        Item item;
                        item.kind = Item::Kind::Tree;
                        item.id = QStringLiteral("titledata/%1/%2data/%3").arg(id, base, title);
                        item.group = name;
                        item.what = XT("Other data with %1%2 (records, storage)").arg(id, where);
                        item.from = from;
                        item.to = to;
                        item.skip = skip;
                        item.bytes = bytesOf(from, rest);
                        item.conflicts = differing(from, to, rest, false);
                        item.detail = XT("%1 file(s).").arg(rest.size());
                        p.items << item;
                    }
                }
                // the runner's own records beside the games (stalls.log)
                QStringList records;
                for (const QString& f : QDir(data).entryList(QDir::Files | QDir::Hidden)) {
                    if (!leftBehind(f))
                        records << f;
                }
                if (!records.isEmpty()) {
                    Item item;
                    item.kind = Item::Kind::Files;
                    item.id = QStringLiteral("records/%1/%2data").arg(id, base);
                    item.group = runnerGroup;
                    item.what = XT("Records%1").arg(where);
                    item.from = data;
                    item.to = dstData;
                    item.files = records;
                    item.bytes = bytesOf(data, records);
                    item.conflicts = differing(data, dstData, records, false);
                    item.detail = records.join(QStringLiteral(", "));
                    p.items << item;
                }
            }
            const QString cache = QDir(src).filePath(base + QStringLiteral("cache"));
            if (QFileInfo(cache).isDir()) {
                const QStringList files = filesUnder(cache);
                if (!files.isEmpty()) {
                    Item item;
                    item.kind = Item::Kind::Tree;
                    item.fast = true;
                    item.id = QStringLiteral("cache/%1/%2").arg(id, base);
                    item.group = runnerGroup;
                    item.what = XT("Shader cache%1").arg(where);
                    item.from = cache;
                    item.to = QDir(dst).filePath(QStringLiteral("cache"));
                    item.bytes = bytesOf(cache, files);
                    item.conflicts = differing(cache, item.to, files, false);
                    item.detail = item.conflicts > 0
                        ? XT("%1 file(s); %2 different here stay as they are (XSEmu's kept aside).").arg(files.size()).arg(item.conflicts)
                        : XT("%1 file(s): the games start with fewer stutters.").arg(files.size());
                    p.items << item;
                }
            }
            const QString controls = QDir(src).filePath(base + QStringLiteral("controls.ini"));
            if (QFileInfo(controls).isFile()) {
                Item item;
                item.kind = Item::Kind::Files;
                item.id = QStringLiteral("controls/%1/%2").arg(id, base);
                item.group = runnerGroup;
                item.what = XT("Controls%1").arg(where);
                item.from = QFileInfo(controls).absolutePath();
                item.to = dst;
                item.files = {QStringLiteral("controls.ini")};
                item.bytes = QFileInfo(controls).size();
                item.conflicts = differing(item.from, item.to, item.files, true);
                item.detail = item.conflicts > 0 ? XT("Different here: the ones here stay, XSEmu's are kept aside.") : XT("controls.ini");
                p.items << item;
            }
        }
        const QString program = modMenuProgramDir(QDir(src).filePath(QStringLiteral("app")));
        const QStringList menuFiles = ModMenu::settingsIn(program);
        if (!menuFiles.isEmpty()) {
            Item item;
            item.kind = Item::Kind::Files;
            item.id = QStringLiteral("modmenu/%1").arg(id);
            item.group = runnerGroup;
            item.what = XT("The mod menu's settings");
            item.from = QDir(program).filePath(QStringLiteral("shvi/alicuecanov6"));
            item.to = ModMenu::dataDir(modsDir);
            item.files = menuFiles;
            item.bytes = bytesOf(item.from, menuFiles);
            item.conflicts = differing(item.from, item.to, menuFiles, true);
            const int same = menuFiles.size() - item.conflicts
                - int(std::count_if(menuFiles.begin(), menuFiles.end(), [&item](const QString& f) { return !QFileInfo::exists(QDir(item.to).filePath(f)); }));
            if (same == menuFiles.size())
                continue; // the same here already
            item.detail = item.conflicts > 0 ? XT("%1. Different here: the ones here stay, XSEmu's are kept aside.").arg(menuFiles.join(QStringLiteral(", ")))
                                             : menuFiles.join(QStringLiteral(", "));
            p.items << item;
        }
    }

    // once: the runner switches, the general settings, the save sync's records
    if (QFileInfo(ini).isFile()) {
        const QSettings theirs(ini, QSettings::IniFormat);
        const QSettings mine(myIni, QSettings::IniFormat);
        int add = 0;
        int differ = 0;
        compareNested(jsonValue(theirs, QStringLiteral("runners/options")), jsonValue(mine, QStringLiteral("runners/options")), &add, &differ);
        if (add > 0) {
            Item item;
            item.kind = Item::Kind::RunnerOptions;
            item.id = QStringLiteral("runneroptions");
            item.group = XT("General");
            item.what = XT("Runner switches");
            item.from = ini;
            item.conflicts = differ;
            item.detail = differ > 0 ? XT("%1 setting(s) not set here are added; %2 set differently here stay as they are.").arg(add).arg(differ)
                                     : XT("%1 setting(s) not set here are added.").arg(add);
            p.items << item;
        }
        QStringList general;
        for (const QString& key : theirs.allKeys()) {
            if (generalKey(key) && !mine.contains(key))
                general << key;
        }
        if (!general.isEmpty()) {
            Item item;
            item.kind = Item::Kind::General;
            item.id = QStringLiteral("general");
            item.group = XT("General");
            item.what = XT("General settings");
            item.from = ini;
            item.files = general;
            item.detail = XT("Only those not set here: %1.").arg(general.join(QStringLiteral(", ")));
            p.items << item;
        }
    }
    const QString sync = QDir(launcher).filePath(QStringLiteral("save-sync"));
    const QStringList syncFiles = filesUnder(sync);
    if (!syncFiles.isEmpty()) {
        Item item;
        item.kind = Item::Kind::Tree;
        item.id = QStringLiteral("savesync");
        item.group = XT("General");
        item.what = XT("The save sync's records");
        item.from = sync;
        item.to = QDir(launcherData).filePath(QStringLiteral("save-sync"));
        item.bytes = bytesOf(sync, syncFiles);
        item.conflicts = differing(sync, item.to, syncFiles, false);
        item.detail = XT("%1 file(s).").arg(syncFiles.size());
        p.items << item;
    }
    // by game, then by runner, then the general ones, each group together, in the order found
    const QString general = XT("General");
    const auto rank = [&general](const Item& i) { return i.group == general ? 2 : (i.kind == Item::Kind::Saves || !i.key.isEmpty() || i.id.startsWith(QLatin1String("title"))) ? 0 : 1; };
    std::stable_sort(p.items.begin(), p.items.end(), [&rank](const Item& a, const Item& b) {
        if (rank(a) != rank(b))
            return rank(a) < rank(b);
        return a.group.localeAwareCompare(b.group) < 0;
    });
    for (const Item& item : std::as_const(p.items)) {
        if (item.checked)
            p.bytes += item.bytes;
    }
    return p;
}

void mergeSettings(const QString& fromIni, QSettings& to, QStringList* notes)
{
    const QSettings from(fromIni, QSettings::IniFormat);
    const QJsonObject theirPlay = jsonValue(from, QStringLiteral("games/play"));
    QJsonObject play = jsonValue(to, QStringLiteral("games/play"));
    int games = 0;
    for (auto it = theirPlay.begin(); it != theirPlay.end(); ++it) {
        QJsonObject mine = play.value(it.key()).toObject();
        if (addPlayTime(it.value().toObject(), mine) > 0 || mine != play.value(it.key()).toObject()) {
            play.insert(it.key(), mine);
            ++games;
        }
    }
    if (games > 0) {
        to.setValue(QStringLiteral("games/play"), compact(play));
        if (notes)
            *notes << XT("Play time of %1 game(s) added from XSEmu.").arg(games);
    }
    QJsonObject over = jsonValue(to, QStringLiteral("games/overrides"));
    if (const int added = fillNested(jsonValue(from, QStringLiteral("games/overrides")), over); added > 0) {
        to.setValue(QStringLiteral("games/overrides"), compact(over));
        if (notes)
            *notes << XT("%1 per-game setting(s) taken from XSEmu.").arg(added);
    }
    QJsonObject options = jsonValue(to, QStringLiteral("runners/options"));
    if (const int added = fillNested(jsonValue(from, QStringLiteral("runners/options")), options); added > 0) {
        to.setValue(QStringLiteral("runners/options"), compact(options));
        if (notes)
            *notes << XT("%1 runner switch(es) taken from XSEmu.").arg(added);
    }
    to.sync();
}

bool run(const Plan& plan, const QString& launcherData, QSettings& settings, const QHash<QString, QString>& packages,
         const CopyVerify::Progress& progress, const std::atomic_bool* cancel, Report* report, QString* error)
{
    Report local;
    Report& r = report ? *report : local;
    r = Report{};
    const QString stamp = QDateTime::currentDateTime().toString(kStamp);
    const QString asideRoot = QDir(launcherData).filePath(QStringLiteral("xsemu-import/") + stamp);
    Copier copier{plan.root, asideRoot, progress, cancel, r};
    for (const Item& item : plan.items) {
        if (item.checked)
            copier.total += item.bytes;
    }

    // the order: the settings (quick), the saves, then the rest, the shader cache last (the largest)
    const auto rank = [](const Item& i) {
        switch (i.kind) {
        case Item::Kind::PlayTime:
        case Item::Kind::GameSettings:
        case Item::Kind::RunnerOptions:
        case Item::Kind::General:
            return 0;
        case Item::Kind::Saves:
            return 1;
        case Item::Kind::Files:
            return 2;
        case Item::Kind::Tree:
            return i.id.startsWith(QLatin1String("cache/")) ? 4 : 3;
        }
        return 3;
    };
    QList<Item> items;
    for (const Item& item : plan.items) {
        if (item.checked)
            items << item;
    }
    std::stable_sort(items.begin(), items.end(), [&rank](const Item& a, const Item& b) { return rank(a) < rank(b); });

    bool settingsKept = false;
    const auto keepSettings = [&](QString* why) {
        if (settingsKept)
            return true;
        settingsKept = true;
        const QString mine = settings.fileName();
        if (!QFileInfo::exists(mine))
            return true;
        if (!CopyVerify::copyFile(mine, QDir(asideRoot).filePath(QStringLiteral("before/settings.ini")), why))
            return false;
        copier.asideUsed = true;
        return true;
    };

    for (const Item& item : std::as_const(items)) {
        if (copier.cancelled(error))
            return false;
        QString why;
        bool ok = true;
        switch (item.kind) {
        case Item::Kind::PlayTime: {
            if (!(ok = keepSettings(&why)))
                break;
            const QSettings from(item.from, QSettings::IniFormat);
            QJsonObject play = jsonValue(settings, QStringLiteral("games/play"));
            QJsonObject mine = play.value(item.key).toObject();
            const qint64 added = addPlayTime(jsonValue(from, QStringLiteral("games/play")).value(item.key).toObject(), mine);
            play.insert(item.key, mine);
            settings.setValue(QStringLiteral("games/play"), compact(play));
            settings.sync();
            if (added > 0)
                r.notes << XT("Play time of %1: %2 added from XSEmu, %3 in all.")
                               .arg(item.group, Format::playTime(added), Format::playTime(mine.value(QLatin1String("seconds")).toInteger()));
            break;
        }
        case Item::Kind::GameSettings:
        case Item::Kind::RunnerOptions: {
            if (!(ok = keepSettings(&why)))
                break;
            const QSettings from(item.from, QSettings::IniFormat);
            const QString key = item.kind == Item::Kind::GameSettings ? QStringLiteral("games/overrides") : QStringLiteral("runners/options");
            QJsonObject theirs = jsonValue(from, key);
            if (item.kind == Item::Kind::GameSettings)
                theirs = QJsonObject{{item.key, theirs.value(item.key)}};
            QJsonObject mine = jsonValue(settings, key);
            const int added = fillNested(theirs, mine);
            if (added > 0) {
                settings.setValue(key, compact(mine));
                settings.sync();
                r.notes << (item.kind == Item::Kind::GameSettings ? XT("%1: %2 setting(s) taken from XSEmu.").arg(item.group).arg(added)
                                                                  : XT("%1 runner switch(es) taken from XSEmu.").arg(added));
            }
            break;
        }
        case Item::Kind::General: {
            if (!(ok = keepSettings(&why)))
                break;
            const QSettings from(item.from, QSettings::IniFormat);
            int added = 0;
            for (const QString& key : item.files) {
                if (!settings.contains(key) && from.contains(key)) {
                    settings.setValue(key, from.value(key));
                    ++added;
                }
            }
            settings.sync();
            if (added > 0)
                r.notes << XT("%1 general setting(s) taken from XSEmu.").arg(added);
            break;
        }
        case Item::Kind::Saves: {
            // a title the plan did not know the game of, when run is told it
            const QString game = item.key.startsWith(QLatin1String("titleid-")) ? packages.value(item.key.mid(8), item.key) : item.key;
            // what is not here yet, by save
            QStringList fresh;
            bool wholeAdds = false;
            for (const QString& part : item.parts) {
                const QString theirs = part.isEmpty() ? item.from : QDir(item.from).filePath(part);
                const QString mine = part.isEmpty() ? item.to : QDir(item.to).filePath(part);
                if (part.isEmpty()) {
                    for (const QString& rel : filesUnder(theirs))
                        wholeAdds = wholeAdds || !QFileInfo::exists(QDir(mine).filePath(rel));
                } else if (!hasFiles(mine)) {
                    fresh << part;
                }
            }
            // 1. a copy of the saves here, before anything is put in
            if ((wholeAdds || !fresh.isEmpty()) && hasFiles(item.to)) {
                SaveSnapshots::Snapshot made;
                if (!(ok = SaveSnapshots::take(launcherData, game, item.runner, item.to, QStringLiteral("import"), &why, &made, SaveSnapshots::kKeep, {},
                                               item.label)))
                    break;
                if (!made.path.isEmpty())
                    ++r.snapshots;
            }
            // 2. each of XSEmu's saves into its zip, with the time it was saved
            for (const QString& part : item.parts) {
                SaveSnapshots::Snapshot made;
                if (!(ok = SaveSnapshots::packOriginal(launcherData, game, item.runner, item.label, item.from, part, item.to, &why, &made)))
                    break;
                if (!made.path.isEmpty())
                    ++r.originals;
            }
            if (!ok)
                break;
            // 3. what is not here, put in; a save here that differs stays as it is
            for (const QString& part : item.parts) {
                if (copier.cancelled(error))
                    return false;
                const QString theirs = part.isEmpty() ? item.from : QDir(item.from).filePath(part);
                const QString mine = part.isEmpty() ? item.to : QDir(item.to).filePath(part);
                if (part.isEmpty()) {
                    if (!(ok = copier.files(theirs, mine, filesUnder(theirs), &why, false)))
                        break;
                    continue;
                }
                const qint64 bytes = CopyVerify::treeBytes(theirs);
                if (fresh.contains(part)) {
                    QDir(mine).removeRecursively(); // an empty folder only (it has no files)
                    QDir().mkpath(QFileInfo(mine).absolutePath());
                    if (!(ok = CopyVerify::copyTree(theirs, mine, {}, {}, cancel, &why)))
                        break;
                    r.copied += int(filesUnder(theirs).size());
                    r.bytes += bytes;
                } else if (hashOf(theirs) == hashOf(mine)) {
                    ++r.same;
                } else {
                    ++r.keptHere;
                    r.notes << XT("%1: a save here differs from XSEmu's (%2); the one here stays, XSEmu's is in its zip on the Saves page.")
                                   .arg(item.group, part.section(QLatin1Char('/'), -1));
                }
                copier.step(bytes);
            }
            break;
        }
        case Item::Kind::Files:
            ok = copier.files(item.from, item.to, item.files, &why);
            break;
        case Item::Kind::Tree:
            ok = item.fast ? copier.fastFiles(item.from, item.to, filesUnder(item.from, item.skip), &why)
                           : copier.files(item.from, item.to, filesUnder(item.from, item.skip), &why);
            break;
        }
        if (!ok) {
            if (copier.cancelled(error))
                return false;
            r.failed << QStringLiteral("%1 · %2: %3").arg(item.group, item.what, why);
        }
    }
    if (r.originals > 0)
        r.notes << XT("%1 of XSEmu's saves packed into zips, each with the time it was saved (Saves page, \"XSEmu original\").").arg(r.originals);
    if (copier.asideUsed)
        r.aside = asideRoot;
    if (!r.failed.isEmpty()) {
        if (error)
            *error = XT("Some things could not be brought over (the rest were):\n%1").arg(r.failed.join(QLatin1Char('\n')));
        return false;
    }
    return true;
}

}
