#include "TuningLog.h"

#include "AppSettings.h"
#include "Paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

namespace TuningLog {

namespace {

const QString kAppBarAutoHide = QStringLiteral("windowBarAutoHide");

bool same(const QVariant& a, const QVariant& b)
{
    if (!a.isValid() || !b.isValid())
        return a.isValid() == b.isValid();
    if (a.typeId() == QMetaType::Bool || b.typeId() == QMetaType::Bool)
        return a.toBool() == b.toBool();
    return a.toString() == b.toString();
}

QString newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
}

QJsonObject toJson(const Entry& e)
{
    QJsonObject o{{QStringLiteral("id"), e.id},
                  {QStringLiteral("batch"), e.batch},
                  {QStringLiteral("at"), e.at.toString(Qt::ISODate)},
                  {QStringLiteral("titleId"), e.titleId},
                  {QStringLiteral("rule"), e.rule},
                  {QStringLiteral("kind"), e.kind},
                  {QStringLiteral("key"), e.key},
                  {QStringLiteral("label"), e.label},
                  {QStringLiteral("from"), e.from},
                  {QStringLiteral("to"), e.to}};
    if (e.value.isValid())
        o.insert(QStringLiteral("value"), QJsonValue::fromVariant(e.value));
    if (e.hadBefore)
        o.insert(QStringLiteral("before"), QJsonValue::fromVariant(e.before));
    if (e.undone)
        o.insert(QStringLiteral("undone"), true);
    return o;
}

Entry fromJson(const QJsonObject& o)
{
    Entry e;
    e.id = o.value(QLatin1String("id")).toString();
    e.batch = o.value(QLatin1String("batch")).toString();
    e.at = QDateTime::fromString(o.value(QLatin1String("at")).toString(), Qt::ISODate);
    e.titleId = o.value(QLatin1String("titleId")).toString();
    e.rule = o.value(QLatin1String("rule")).toString();
    e.kind = o.value(QLatin1String("kind")).toString();
    e.key = o.value(QLatin1String("key")).toString();
    e.label = o.value(QLatin1String("label")).toString();
    e.from = o.value(QLatin1String("from")).toString();
    e.to = o.value(QLatin1String("to")).toString();
    if (o.contains(QLatin1String("value")))
        e.value = o.value(QLatin1String("value")).toVariant();
    e.hadBefore = o.contains(QLatin1String("before"));
    if (e.hadBefore)
        e.before = o.value(QLatin1String("before")).toVariant();
    e.undone = o.value(QLatin1String("undone")).toBool();
    return e;
}

QVariant appValue(const AppSettings& s, const QString& key)
{
    if (key == kAppBarAutoHide)
        return s.windowGameBarAutoHide();
    return {};
}

bool setAppValue(AppSettings& s, const QString& key, const QVariant& v)
{
    if (key == kAppBarAutoHide) {
        s.setWindowGameBarAutoHide(v.toBool());
        return true;
    }
    return false;
}

} // namespace

QString defaultPath()
{
    return QDir(Paths::launcherDataDir()).filePath(QStringLiteral("tuning-log.json"));
}

Log::Log(const QString& path)
    : m_path(path)
{
    load();
}

void Log::load()
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QByteArray data = f.readAll();
    f.close();
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        // keep what was there; never lose it
        const QString bad = m_path + QStringLiteral(".bad");
        QFile::remove(bad);
        QFile::copy(m_path, bad);
        return;
    }
    const QJsonObject root = doc.object();
    for (const QJsonValue& v : root.value(QLatin1String("changes")).toArray()) {
        const Entry e = fromJson(v.toObject());
        if (!e.id.isEmpty() && !e.titleId.isEmpty())
            m_entries << e;
    }
    const QJsonObject dismissed = root.value(QLatin1String("dismissed")).toObject();
    for (auto it = dismissed.begin(); it != dismissed.end(); ++it) {
        QStringList keys;
        for (const QJsonValue& k : it.value().toArray())
            if (!k.toString().isEmpty())
                keys << k.toString();
        if (!keys.isEmpty())
            m_dismissed.insert(it.key(), keys);
    }
}

bool Log::save() const
{
    QJsonArray changes;
    for (const Entry& e : m_entries)
        changes << toJson(e);
    QJsonObject dismissed;
    for (auto it = m_dismissed.begin(); it != m_dismissed.end(); ++it)
        dismissed.insert(it.key(), QJsonArray::fromStringList(it.value()));
    const QJsonObject root{{QStringLiteral("version"), 1}, {QStringLiteral("changes"), changes}, {QStringLiteral("dismissed"), dismissed}};
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return f.commit();
}

int Log::indexOf(const QString& entryId) const
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries.at(i).id == entryId)
            return i;
    return -1;
}

QList<Entry> Log::entries(const QString& titleId) const
{
    QList<Entry> out;
    for (auto it = m_entries.crbegin(); it != m_entries.crend(); ++it)
        if (it->titleId == titleId)
            out << *it;
    return out;
}

QString Log::apply(AppSettings& settings, const QString& titleId, const QList<TuningRules::Proposal>& proposals)
{
    const QString batch = newId();
    const QDateTime at = QDateTime::currentDateTimeUtc();
    int recorded = 0;
    for (const TuningRules::Proposal& p : proposals) {
        if (p.advice())
            continue;
        Entry e;
        e.id = newId();
        e.batch = batch;
        e.at = at;
        e.titleId = titleId;
        e.rule = p.rule.dismissKey();
        e.label = p.label;
        e.from = p.from;
        e.to = p.to;
        if (!p.stepKey.isEmpty()) {
            e.kind = QStringLiteral("step");
            e.key = p.stepKey;
        } else if (!p.appKey.isEmpty()) {
            e.kind = QStringLiteral("app");
            e.key = p.appKey;
            const QVariant before = appValue(settings, p.appKey);
            if (!before.isValid())
                continue; // a setting this log does not know
            e.hadBefore = true;
            e.before = before;
            e.value = p.appValue;
            setAppValue(settings, p.appKey, p.appValue);
        } else if (!p.change.key.isEmpty()) {
            e.kind = QStringLiteral("override");
            e.key = p.change.key;
            const QVariantMap now = settings.gameOverrides(titleId);
            e.hadBefore = now.contains(p.change.key);
            if (e.hadBefore)
                e.before = now.value(p.change.key);
            e.value = p.change.value;
            if (p.change.value.isValid())
                settings.setGameOverride(titleId, p.change.key, p.change.value);
            else
                settings.clearGameOverride(titleId, p.change.key);
        } else {
            continue;
        }
        m_entries << e;
        ++recorded;
    }
    if (!recorded)
        return {};
    while (m_entries.size() > kMaxEntries)
        m_entries.removeFirst();
    save();
    return batch;
}

QString Log::recordSystem(const QString& titleId, const QString& key, const QString& label, const QString& from, const QString& to)
{
    Entry e;
    e.id = newId();
    e.batch = newId();
    e.at = QDateTime::currentDateTimeUtc();
    e.titleId = titleId;
    e.kind = QStringLiteral("system");
    e.key = key;
    e.label = label;
    e.from = from;
    e.to = to;
    m_entries << e;
    while (m_entries.size() > kMaxEntries)
        m_entries.removeFirst();
    save();
    return e.id;
}

Entry Log::openSystem(const QString& key) const
{
    for (auto it = m_entries.crbegin(); it != m_entries.crend(); ++it) {
        if (it->kind == QLatin1String("system") && it->key == key && !it->undone)
            return *it;
    }
    return {};
}

Result Log::undo(AppSettings& settings, const QString& entryId)
{
    const int i = indexOf(entryId);
    if (i < 0)
        return Result::Unknown;
    Entry& e = m_entries[i];
    if (e.undone)
        return Result::AlreadyUndone;
    if (e.kind == QLatin1String("step") || e.kind == QLatin1String("system"))
        return Result::NeedsStep;

    Result r = Result::Undone;
    if (e.kind == QLatin1String("app")) {
        if (!same(appValue(settings, e.key), e.value))
            r = Result::Kept;
        else
            setAppValue(settings, e.key, e.before);
    } else {
        const QVariantMap now = settings.gameOverrides(e.titleId);
        if (!same(now.value(e.key), e.value))
            r = Result::Kept;
        else if (e.hadBefore)
            settings.setGameOverride(e.titleId, e.key, e.before);
        else
            settings.clearGameOverride(e.titleId, e.key);
    }
    e.undone = true;
    save();
    return r;
}

QList<Result> Log::undoBatch(AppSettings& settings, const QString& batch)
{
    QStringList ids;
    for (const Entry& e : m_entries)
        if (e.batch == batch)
            ids << e.id;
    QList<Result> out;
    for (const QString& id : ids)
        out << undo(settings, id);
    return out;
}

void Log::markUndone(const QString& entryId)
{
    const int i = indexOf(entryId);
    if (i < 0 || m_entries.at(i).undone)
        return;
    m_entries[i].undone = true;
    save();
}

QStringList Log::dismissed(const QString& titleId) const
{
    return m_dismissed.value(titleId);
}

void Log::dismiss(const QString& titleId, const QString& dismissKey)
{
    QStringList& keys = m_dismissed[titleId];
    if (keys.contains(dismissKey))
        return;
    keys << dismissKey;
    save();
}

} // namespace TuningLog
