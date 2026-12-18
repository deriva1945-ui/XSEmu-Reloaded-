#include "VodkaVersions.h"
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

}
