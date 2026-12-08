#include "SessionCheckpoint.h"

#include "AppSettings.h"
#include "Language.h"
#include "ModLibrary.h"
#include "SaveSnapshots.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace SessionCheckpoint {

QString file(const QString& launcherData, const QString& titleId)
{
    return QDir(launcherData).filePath(QStringLiteral("sessions/%1.checkpoint.json").arg(titleId));
}

bool save(const QString& launcherData, const QString& titleId, const Checkpoint& c)
{
    QJsonArray mods;
    for (const Checkpoint::Mod& m : c.mods)
        mods.append(QJsonObject{{QStringLiteral("id"), m.id}, {QStringLiteral("enabled"), m.enabled}});
    const QJsonObject o{{QStringLiteral("at"), c.at.toString(Qt::ISODate)},
                        {QStringLiteral("runner"), c.runner},
                        {QStringLiteral("overrides"), QJsonObject::fromVariantMap(c.overrides)},
                        {QStringLiteral("mods"), mods},
                        {QStringLiteral("saveSnapshot"), c.saveSnapshot}};
    const QString path = file(launcherData, titleId);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(QJsonDocument(o).toJson(QJsonDocument::Indented)) >= 0 && out.commit();
}

Checkpoint load(const QString& launcherData, const QString& titleId)
{
    Checkpoint c;
    QFile f(file(launcherData, titleId));
    if (!f.open(QIODevice::ReadOnly))
        return c;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    c.at = QDateTime::fromString(o.value(QLatin1String("at")).toString(), Qt::ISODate);
    c.runner = o.value(QLatin1String("runner")).toString();
    c.overrides = o.value(QLatin1String("overrides")).toObject().toVariantMap();
    for (const QJsonValue& v : o.value(QLatin1String("mods")).toArray())
        c.mods.append({v.toObject().value(QLatin1String("id")).toString(), v.toObject().value(QLatin1String("enabled")).toBool(true)});
    c.saveSnapshot = o.value(QLatin1String("saveSnapshot")).toString();
    return c;
}

Checkpoint take(const AppSettings& settings, const ModLibrary& mods, const QString& titleId, const QString& runner, const QString& saveSnapshot)
{
    Checkpoint c;
    c.at = QDateTime::currentDateTime();
    c.runner = runner;
    c.overrides = settings.gameOverrides(titleId);
    for (const ModSlot& s : mods.order(titleId))
        c.mods.append({s.id, s.enabled});
    c.saveSnapshot = saveSnapshot;
    return c;
}

bool restore(AppSettings& settings, const ModLibrary& mods, const QString& launcherData, const QString& titleId, const Checkpoint& c,
             Result* result, QString* error)
{
    Result r;
    // the settings: every key as it was, and none it did not have
    const QVariantMap now = settings.gameOverrides(titleId);
    for (auto it = now.cbegin(); it != now.cend(); ++it) {
        if (!c.overrides.contains(it.key())) {
            settings.clearGameOverride(titleId, it.key());
            ++r.settings;
        }
    }
    for (auto it = c.overrides.cbegin(); it != c.overrides.cend(); ++it) {
        if (now.value(it.key()) != it.value()) {
            settings.setGameOverride(titleId, it.key(), it.value());
            ++r.settings;
        }
    }
    // the mods: on or off, then each in its place (a mod removed since stays removed)
    int place = 0;
    for (const Checkpoint::Mod& m : c.mods) {
        const QList<ModSlot> order = mods.order(titleId);
        qsizetype at = -1;
        for (qsizetype i = 0; i < order.size(); ++i) {
            if (order.at(i).id == m.id)
                at = i;
        }
        if (at < 0)
            continue;
        if (order.at(at).enabled != m.enabled) {
            mods.setEnabled(titleId, m.id, m.enabled);
            ++r.mods;
        }
        if (at != place) {
            mods.move(titleId, m.id, place);
            ++r.mods;
        }
        ++place;
    }
    bool ok = true;
    if (!c.saveSnapshot.isEmpty()) {
        for (const SaveSnapshots::Snapshot& s : SaveSnapshots::list(launcherData, titleId)) {
            if (QDir::cleanPath(s.path) == QDir::cleanPath(c.saveSnapshot)) {
                ok = SaveSnapshots::restore(launcherData, s, error);
                r.saves = ok;
                break;
            }
        }
        if (!r.saves && ok && error)
            *error = XT("The copy of the saves from before that session is no longer in the history; the saves were left as they are.");
        ok = ok && r.saves;
    }
    if (result)
        *result = r;
    return ok;
}

}
