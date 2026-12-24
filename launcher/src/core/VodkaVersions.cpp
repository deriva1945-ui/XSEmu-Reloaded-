#include "VodkaVersions.h"
#include "CopyVerify.h"
#include "DiskSpace.h"
#include "RunnerUpdate.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

QByteArray vodkaVersionsBuiltIn(); // generated from runners/vodka-versions.json (cmake/EmbedFile.cmake)

namespace {

const QJsonObject& doc()
{
    static const QJsonObject parsed = QJsonDocument::fromJson(vodkaVersionsBuiltIn()).object();
    return parsed;
}

// "v0.7.2" for "0.7.2" or "v0.7.2"; empty for anything that is not a dotted version
QString tag(const QString& version)
{
    static const QRegularExpression dotted(QStringLiteral(R"(\A[vV]?(\d+(\.\d+)*)\z)"));
    const auto m = dotted.match(version.trimmed());
    return m.hasMatch() ? QLatin1Char('v') + m.captured(1) : QString();
}

bool atLeast(const QString& version, const QString& floor)
{
    return version == floor || RunnerUpdate::isNewerTag(version, floor);
}

QString sanitized(const QString& version)
{
    QString out;
    for (const QChar c : version) {
        if (c.isLetterOrNumber() || c == QLatin1Char('.') || c == QLatin1Char('-'))
            out += c;
    }
    if (out.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        out.remove(0, 1);
    return out;
}

void keepNewest(const QString& dir, const QString& name, const QString& current, int keep)
{
    QFileInfoList copies = QDir(dir).entryInfoList({name + QStringLiteral(".v*.bak")}, QDir::Files, QDir::Time);
    int kept = 0;
    for (const QFileInfo& f : std::as_const(copies)) {
        if (f.fileName() == current || ++kept < keep)
            continue;
        QFile::remove(f.absoluteFilePath());
    }
}

bool copyOver(const QString& from, const QString& to)
{
    QFile::remove(to);
    return QFile::copy(from, to);
}

}

namespace VodkaVersions {

std::optional<QList<LarpKey>> settingsFor(const QString& version, QString* mapped)
{
    if (mapped)
        mapped->clear();
    const QString v = tag(version);
    const QString since = tag(doc().value(QLatin1String("settingsSince")).toString());
    if (v.isEmpty() || since.isEmpty() || !atLeast(v, since))
        return std::nullopt;
    QList<LarpKey> keys;
    for (const QJsonValue& value : doc().value(QLatin1String("settings")).toArray()) {
        const QJsonObject o = value.toObject();
        LarpKey k;
        k.variable = o.value(QLatin1String("variable")).toString();
        k.file = o.value(QLatin1String("file")).toString();
        k.section = o.value(QLatin1String("section")).toString();
        k.key = o.value(QLatin1String("key")).toString();
        for (const QJsonValue& x : o.value(QLatin1String("values")).toArray())
            k.values << x.toString();
        if (!k.variable.isEmpty() && !k.key.isEmpty() && !k.file.isEmpty())
            keys << k;
    }
    if (mapped)
        *mapped = since;
    return keys;
}

QString minVersion() { return doc().value(QLatin1String("minVersion")).toString(); }

Cache cache(const QString& from, const QString& to)
{
    const QString a = tag(from);
    const QString b = tag(to);
    if (a.isEmpty() || b.isEmpty())
        return Cache::Unknown;
    for (const QJsonValue& value : doc().value(QLatin1String("cacheEpochs")).toArray()) {
        const QString edge = tag(value.toString());
        if (!edge.isEmpty() && atLeast(a, edge) != atLeast(b, edge))
            return Cache::Rebuilds;
    }
    return Cache::Same;
}

QStringList keepSettings(const QString& runnerDir, const QString& version, int keep)
{
    QStringList made;
    const QString v = sanitized(version);
    if (v.isEmpty() || runnerDir.isEmpty())
        return made;
    const auto one = [&](const QString& dir, const QString& name) {
        const QString file = QDir(dir).filePath(name);
        if (!QFileInfo::exists(file))
            return;
        const QString copy = name + QStringLiteral(".v") + v + QStringLiteral(".bak");
        if (copyOver(file, QDir(dir).filePath(copy)))
            made << QDir(dir).filePath(copy);
        keepNewest(dir, name, copy, std::max(1, keep));
    };
    one(runnerDir, QStringLiteral("bindings.ini"));
    const QDir data(QDir(runnerDir).filePath(QStringLiteral("data")));
    for (const QString& title : data.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        one(data.filePath(title), QStringLiteral("settings.ini"));
    return made;
}

const QList<Key>& keys()
{
    static const QList<Key> parsed = [] {
        QList<Key> out;
        for (const QJsonValue& value : doc().value(QLatin1String("keys")).toArray()) {
            const QJsonObject o = value.toObject();
            Key k;
            k.key = o.value(QLatin1String("key")).toString();
            k.section = o.value(QLatin1String("section")).toString();
            k.label = o.value(QLatin1String("label")).toString();
            for (const QJsonValue& x : o.value(QLatin1String("values")).toArray())
                k.values << x.toString();
            if (!k.key.isEmpty() && !k.section.isEmpty())
                out << k;
        }
        return out;
    }();
    return parsed;
}

QString keptDownload(const QString& runnerDir, const QString& version, const QString& assetName)
{
    const QString v = tag(version);
    if (runnerDir.isEmpty() || v.isEmpty() || assetName.isEmpty() || assetName != QFileInfo(assetName).fileName())
        return {};
    const QString file = QDir(runnerDir).filePath(QStringLiteral("saved-downloads/%1/%2").arg(v, assetName));
    return QFileInfo(file).isFile() ? file : QString();
}

bool keepDownload(const QString& runnerDir, const QString& version, const QString& archive, int keep)
{
    const QString v = tag(version);
    const QString oldest = tag(minVersion());
    if (runnerDir.isEmpty() || v.isEmpty() || oldest.isEmpty() || !atLeast(v, oldest) || !QFileInfo(archive).isFile())
        return false;
    const QDir root(QDir(runnerDir).filePath(QStringLiteral("saved-downloads")));
    const QString to = root.filePath(v + QLatin1Char('/') + QFileInfo(archive).fileName());
    if (!QDir().mkpath(QFileInfo(to).absolutePath()))
        return false;
    QFile::remove(to);
    if (!QFile::rename(archive, to))
        return false;
    QStringList versions = root.entryList({QStringLiteral("v*")}, QDir::Dirs | QDir::NoDotAndDotDot);
    std::sort(versions.begin(), versions.end(), [](const QString& a, const QString& b) { return RunnerUpdate::isNewerTag(a, b); });
    int kept = 1; // the one just kept always stays
    for (const QString& other : std::as_const(versions)) {
        if (other != v && ++kept > std::max(1, keep))
            QDir(root.filePath(other)).removeRecursively();
    }
    return true;
}

bool hasCache(const QString& runnerDir)
{
    const QDir cache(QDir(runnerDir).filePath(QStringLiteral("cache")));
    return cache.exists() && !cache.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
}

bool keepCache(const QString& runnerDir, const QString& launcherData, const QString& version,
               const std::function<void(qint64, qint64)>& progress, const std::atomic_bool* cancel, QString* error, qint64 spareBytes)
{
    if (!hasCache(runnerDir))
        return true;
    const QString v = sanitized(version);
    if (v.isEmpty() || launcherData.isEmpty()) {
        if (error)
            *error = QStringLiteral("no version to name the copy");
        return false;
    }
    const QString from = QDir(runnerDir).filePath(QStringLiteral("cache"));
    const QString root = QDir(launcherData).filePath(QStringLiteral("cache-backups/vodka-epochs"));
    const QString made = QDir(root).filePath(QStringLiteral("v") + v);
    const QString beside = made + QStringLiteral(".new");
    const qint64 need = CopyVerify::treeBytes(from);
    QDir().mkpath(root);
    const qint64 free = DiskSpace::freeBytes(root);
    if (free >= 0 && free < need + spareBytes) {
        if (error)
            *error = QStringLiteral("the copy needs %1 MB and the disk has %2 MB free").arg(need / (1024 * 1024)).arg(free / (1024 * 1024));
        return false;
    }
    QDir(beside).removeRecursively(); // the rest of a copy that stopped
    if (!CopyVerify::copyTree(from, QDir(beside).filePath(QStringLiteral("cache")), {}, progress, cancel, error)) {
        QDir(beside).removeRecursively();
        return false;
    }
    // whole: it takes the place of an earlier copy of the same version, and the oldest ones go
    QDir(made).removeRecursively();
    if (!QDir().rename(beside, made)) {
        QDir(beside).removeRecursively();
        if (error)
            *error = QStringLiteral("could not put the copy in place");
        return false;
    }
    const QFileInfoList all = QDir(root).entryInfoList({QStringLiteral("v*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
    int kept = 0;
    for (const QFileInfo& d : all) {
        if (d.fileName().endsWith(QStringLiteral(".new")) || d.absoluteFilePath() == QFileInfo(made).absoluteFilePath() || ++kept < 2)
            continue;
        QDir(d.absoluteFilePath()).removeRecursively();
    }
    return true;
}

}
