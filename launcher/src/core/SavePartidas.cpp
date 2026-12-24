#include "core/SavePartidas.h"

#include "core/CopyVerify.h"
#include "core/Language.h"
#include "core/SaveSnapshots.h"
#include "core/SaveZip.h"

#include <chrono>
#include <filesystem>
#include <system_error>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTemporaryDir>

namespace SavePartidas {

namespace {

bool setFolderTime(const QString& folder, const QDateTime& at)
{
    std::error_code failed;
    const auto since = std::chrono::milliseconds(QDateTime::currentDateTimeUtc().msecsTo(at));
    std::filesystem::last_write_time(QFileInfo(folder).filesystemAbsoluteFilePath(),
                                     std::filesystem::file_time_type::clock::now()
                                         + std::chrono::duration_cast<std::filesystem::file_time_type::duration>(since), failed);
    return !failed;
}

constexpr qint64 kMaxManifest = 8 * 1024 * 1024;
const QStringList kSettingsFiles{QStringLiteral("settings.ini"), QStringLiteral("menu_style.ini")};

bool fail(QString* error, const QString& why)
{
    if (error)
        *error = why;
    return false;
}

// One path segment that is a plain name: no separators, no dots only, no drive.
bool plainName(const QString& s)
{
    return !s.isEmpty() && s != QLatin1String(".") && s != QLatin1String("..") && !s.contains(QLatin1Char('/'))
        && !s.contains(QLatin1Char('\\')) && !s.contains(QLatin1Char(':')) && s.size() <= 200;
}

// A relative path inside the zip: forward slashes only, every part a plain name.
bool safeRelative(const QString& path)
{
    if (path.isEmpty() || path.size() > 1024)
        return false;
    for (const QString& part : path.split(QLatin1Char('/')))
        if (!plainName(part))
            return false;
    return true;
}

}

QString suggestedName(const QString& gameName, const QDateTime& at)
{
    const QString label = SaveSnapshots::fileLabel(gameName);
    return QStringLiteral("%1 - partidas - %2%3").arg(label.isEmpty() ? QStringLiteral("XSEmu") : label,
                                                       at.toString(QStringLiteral("yyyy-MM-dd HH-mm")), QLatin1String(kExtension));
}

bool write(const QString& zipPath, const Game& game, const QString& launcherVersion, const QList<Source>& sources, bool withSettings,
           QString* error, int* filesOut)
{
    if (!plainName(game.titleId) || sources.isEmpty())
        return fail(error, XT("There are no saves to put in the file."));
    QList<SaveZip::File> files;
    QJsonArray runners;
    for (const Source& source : sources) {
        if (!plainName(source.runner))
            return fail(error, XT("There are no saves to put in the file."));
        const QString savesDir = QDir(source.titleDir).filePath(QStringLiteral("saves"));
        if (!QFileInfo(savesDir).isDir())
            continue;
        const QString root = QStringLiteral("partidas/%1/%2/saves").arg(source.runner, game.titleId);
        const QList<SaveZip::File> own = SaveZip::filesOf(savesDir, root);
        if (own.isEmpty())
            continue;
        QJsonArray list;
        const auto add = [&](const SaveZip::File& f) {
            QFile file(f.path);
            const QByteArray hash = CopyVerify::sha256(f.path);
            if (hash.isEmpty() || !file.exists())
                return false;
            list.append(QJsonObject{{QStringLiteral("path"), f.name}, {QStringLiteral("bytes"), file.size()},
                                    {QStringLiteral("sha256"), QString::fromLatin1(hash)}});
            files << f;
            return true;
        };
        // a save's date is its folder's, which a ZIP does not keep
        QJsonArray folders;
        QDirIterator dirs(savesDir, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (dirs.hasNext()) {
            const QFileInfo dir(dirs.next());
            folders.append(QJsonObject{{QStringLiteral("path"), root + QLatin1Char('/') + QDir(savesDir).relativeFilePath(dir.filePath())},
                                       {QStringLiteral("modified"), dir.lastModified().toUTC().toString(Qt::ISODateWithMs)}});
        }
        for (const SaveZip::File& f : own)
            if (!add(f))
                return fail(error, XT("Could not read %1.").arg(QDir::toNativeSeparators(f.path)));
        if (withSettings) {
            for (const QString& name : kSettingsFiles) {
                const QString path = QDir(source.titleDir).filePath(name);
                if (QFileInfo(path).isFile()
                    && !add({QStringLiteral("ajustes/%1/%2/%3").arg(source.runner, game.titleId, name), path}))
                    return fail(error, XT("Could not read %1.").arg(QDir::toNativeSeparators(path)));
            }
        }
        runners.append(QJsonObject{{QStringLiteral("runner"), source.runner}, {QStringLiteral("origen"), source.origin},
                                   {QStringLiteral("format"), source.format}, {QStringLiteral("files"), list},
                                   {QStringLiteral("folders"), folders}});
    }
    if (files.isEmpty())
        return fail(error, XT("There are no saves to put in the file."));
    const QJsonObject manifest{{QStringLiteral("schema"), QLatin1String(kSchema)},
                               {QStringLiteral("version"), 1},
                               {QStringLiteral("createdAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                               {QStringLiteral("launcher"), launcherVersion},
                               {QStringLiteral("game"), QJsonObject{{QStringLiteral("package"), game.package},
                                                                    {QStringLiteral("titleId"), game.titleId},
                                                                    {QStringLiteral("name"), game.name}}},
                               {QStringLiteral("includesSettings"), withSettings},
                               {QStringLiteral("runners"), runners}};
    QTemporaryDir scratch;
    if (!scratch.isValid())
        return fail(error, XT("Could not make a scratch folder."));
    const QString manifestPath = scratch.filePath(QStringLiteral("manifest.json"));
    QFile out(manifestPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented)) < 0 || !out.flush())
        return fail(error, XT("Could not write %1.").arg(QDir::toNativeSeparators(manifestPath)));
    out.close();
    files.prepend({QStringLiteral("manifest.json"), manifestPath});
    if (!SaveZip::write(zipPath, files, error))
        return false;
    if (filesOut)
        *filesOut = int(files.size()) - 1;
    return true;
}

bool open(const QString& zipPath, const QString& emptyDir, Opened* opened, QString* error)
{
    if (!SaveZip::extract(zipPath, emptyDir, error))
        return false;
    const QString bad = XT("This file is not a valid saves file, so nothing was imported.");
    QFile mf(QDir(emptyDir).filePath(QStringLiteral("manifest.json")));
    if (!mf.exists() || mf.size() > kMaxManifest || !mf.open(QIODevice::ReadOnly))
        return fail(error, bad);
    const QJsonObject m = QJsonDocument::fromJson(mf.readAll()).object();
    mf.close();
    if (m.value(QLatin1String("schema")).toString() != QLatin1String(kSchema) || m.value(QLatin1String("version")).toInt() != 1)
        return fail(error, bad);
    Opened result;
    const QJsonObject g = m.value(QLatin1String("game")).toObject();
    result.game = {g.value(QLatin1String("package")).toString(), g.value(QLatin1String("titleId")).toString(),
                   g.value(QLatin1String("name")).toString()};
    result.includesSettings = m.value(QLatin1String("includesSettings")).toBool();
    if (!plainName(result.game.titleId))
        return fail(error, bad);
    QSet<QString> listed;
    for (const QJsonValue& rv : m.value(QLatin1String("runners")).toArray()) {
        const QJsonObject r = rv.toObject();
        Runner runner{r.value(QLatin1String("runner")).toString(), r.value(QLatin1String("origen")).toString(),
                      r.value(QLatin1String("format")).toString(), {}, {}};
        if (!plainName(runner.runner))
            return fail(error, bad);
        const QString savesPrefix = QStringLiteral("partidas/%1/%2/saves/").arg(runner.runner, result.game.titleId);
        const QString settingsPrefix = QStringLiteral("ajustes/%1/%2/").arg(runner.runner, result.game.titleId);
        bool anySettings = false;
        for (const QJsonValue& fv : r.value(QLatin1String("files")).toArray()) {
            const QJsonObject f = fv.toObject();
            const QString path = f.value(QLatin1String("path")).toString();
            const bool isSave = path.startsWith(savesPrefix);
            const bool isSetting = path.startsWith(settingsPrefix) && kSettingsFiles.contains(path.mid(settingsPrefix.size()));
            if (!safeRelative(path) || (!isSave && !isSetting) || listed.contains(path))
                return fail(error, bad);
            const QString disk = QDir(emptyDir).filePath(path);
            const QFileInfo info(disk);
            if (!info.isFile() || info.isSymLink() || info.size() != f.value(QLatin1String("bytes")).toVariant().toLongLong()
                || QString::fromLatin1(CopyVerify::sha256(disk)) != f.value(QLatin1String("sha256")).toString())
                return fail(error, bad);
            listed.insert(path);
            anySettings = anySettings || isSetting;
        }
        runner.saves = QDir(emptyDir).filePath(savesPrefix.chopped(1));
        if (!QFileInfo(runner.saves).isDir())
            return fail(error, bad);
        for (const QJsonValue& fv : r.value(QLatin1String("folders")).toArray()) {
            const QString path = fv.toObject().value(QLatin1String("path")).toString();
            const QDateTime at = QDateTime::fromString(fv.toObject().value(QLatin1String("modified")).toString(), Qt::ISODateWithMs);
            const QFileInfo dir(QDir(emptyDir).filePath(path));
            if (safeRelative(path) && path.startsWith(savesPrefix) && at.isValid() && dir.isDir() && !dir.isSymLink())
                runner.dated = setFolderTime(dir.filePath(), at) || runner.dated;
        }
        if (anySettings)
            runner.settings = QDir(emptyDir).filePath(settingsPrefix.chopped(1));
        result.runners << runner;
    }
    if (result.runners.isEmpty())
        return fail(error, bad);
    // nothing in the file may be left out of the manifest
    QDirIterator all(emptyDir, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (all.hasNext()) {
        const QString rel = QDir(emptyDir).relativeFilePath(all.next());
        if (rel != QLatin1String("manifest.json") && !listed.contains(rel))
            return fail(error, bad);
    }
    if (opened)
        *opened = result;
    return true;
}

}
