#include "LarpSettingsMap.h"
#include "RunnerUpdate.h"

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QByteArray larpSettingsMapBuiltIn(); // generated from runners/larp-settings-map.json (cmake/EmbedFile.cmake)

namespace {

QString bare(const QString& version)
{
    const QString v = version.trimmed();
    return v.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? v.mid(1) : v;
}

const QHash<QString, QList<LarpKey>>& map()
{
    static const QHash<QString, QList<LarpKey>> parsed = [] {
        QHash<QString, QList<LarpKey>> out;
        const QJsonObject versions = QJsonDocument::fromJson(larpSettingsMapBuiltIn()).object().value(QLatin1String("versions")).toObject();
        for (auto it = versions.begin(); it != versions.end(); ++it) {
            QList<LarpKey> keys;
            for (const QJsonValue& v : it.value().toArray()) {
                const QJsonObject o = v.toObject();
                LarpKey k;
                k.variable = o.value(QLatin1String("variable")).toString();
                k.file = o.value(QLatin1String("file")).toString();
                k.section = o.value(QLatin1String("section")).toString();
                k.key = o.value(QLatin1String("key")).toString();
                for (const QJsonValue& value : o.value(QLatin1String("values")).toArray())
                    k.values << value.toString();
                if (!k.variable.isEmpty() && !k.key.isEmpty() && !k.file.isEmpty())
                    keys << k;
            }
            out.insert(bare(it.key()), keys);
        }
        return out;
    }();
    return parsed;
}

}

namespace LarpSettingsMap {

std::optional<QList<LarpKey>> forVersion(const QString& version, QString* mapped)
{
    if (mapped)
        mapped->clear();
    const QString v = bare(version);
    if (v.isEmpty())
        return std::nullopt;
    const auto it = map().constFind(v);
    if (it != map().constEnd()) {
        if (mapped)
            *mapped = QLatin1Char('v') + v;
        return *it;
    }
    // the nearest listed version before it: larp keeps its files' keys from one release to the next,
    // so a newer larp's F10 choices are not overwritten by the environment (it only adds keys)
    QString best;
    for (auto k = map().constBegin(); k != map().constEnd(); ++k) {
        const QString candidate = QLatin1Char('v') + k.key();
        if (!RunnerUpdate::isNewerTag(QLatin1Char('v') + v, candidate))
            continue;
        if (best.isEmpty() || RunnerUpdate::isNewerTag(candidate, best))
            best = candidate;
    }
    if (best.isEmpty())
        return std::nullopt;
    if (mapped)
        *mapped = best;
    return map().value(bare(best));
}

std::optional<LarpKey> find(const QList<LarpKey>& keys, const QString& variable)
{
    for (const LarpKey& k : keys) {
        if (k.variable == variable)
            return k;
    }
    return std::nullopt;
}

}
