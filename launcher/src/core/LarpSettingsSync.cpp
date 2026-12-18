#include "LarpSettingsSync.h"
#include "AppSettings.h"
#include "core/Language.h"

#include "LarpIni.h"
#include "LarpSettingsMap.h"
#include "VodkaVersions.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>

namespace LarpSettingsSync {

namespace {

const QString kDefault = QStringLiteral("default");

// an option that sets its variable to 1 while on and nothing while off, against a key of two values
// (larp's off and on, in that order)
bool isSwitch(const QString& value, const LarpKey& key) { return value == QLatin1String("1") && key.values.size() == 2; }

struct Want {
    LarpKey key;
    QString value;
};

// XSEmu Reloaded: VODKA keeps its settings in the same kind of settings.ini, and its keys are listed by
// VodkaVersions; larp's by LarpSettingsMap
bool isVodka(const QString& runnerId) { return runnerId == QLatin1String("vodka"); }

std::optional<QList<LarpKey>> keysFor(const QString& runnerId, const QString& version, QString* mapped = nullptr)
{
    return isVodka(runnerId) ? VodkaVersions::settingsFor(version, mapped) : LarpSettingsMap::forVersion(version, mapped);
}

// the variables larp's catalog entry used to set for every run: VODKA's never set any
QList<QPair<QString, QString>> retiredFor(const QString& runnerId)
{
    return isVodka(runnerId) ? QList<QPair<QString, QString>>() : retiredEnvironment();
}

}

// larp-arc (Intel Arc, v1.3.1) shares the other builds' settings.ini
bool appliesTo(const QString& runnerId)
{
    return runnerId == QLatin1String("vodka") || runnerId == QLatin1String("larp") || runnerId == QLatin1String("larp-amd") || runnerId == QLatin1String("larp-arc");
}

Written writeBeforeLaunch(const RunnerSpec& spec, const QString& version, const QString& titleData, const QVariantMap& overrides,
                          const QHash<QString, bool>& choices, const QList<QPair<QString, QString>>& tokens)
{
    Written out;
    if (!appliesTo(spec.id) || titleData.isEmpty())
        return out;
    QString mapped;
    const auto keys = keysFor(spec.id, version, &mapped);
    if (!keys) {
        out.notes << XT("larp %1 is not in the launcher's list of its settings files: its settings go as environment variables, as before.")
                         .arg(version.isEmpty() ? XT("(version unknown)") : version);
        return out;
    }
    if (!isVodka(spec.id) && mapped.compare(version.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? version : QLatin1Char('v') + version, Qt::CaseInsensitive) != 0)
        out.notes << XT("larp %1 is newer than the launcher's list of its settings files: they are written as larp %2 kept them.").arg(version, mapped);
    QList<QPair<QString, QString>> values = tokens;
    values << qMakePair(QStringLiteral("larpLanguage"), RunnerSpec::larpLanguage());

    QList<Want> wants;
    for (const RunnerSpec::Setting& s : spec.settings) {
        const QString value = RunnerSpec::settingValue(s, overrides);
        if (s.variable.isEmpty() || value.isEmpty())
            continue; // the default: the file keeps what it has (the F10 menu's choice)
        const auto key = LarpSettingsMap::find(*keys, s.variable);
        if (!key)
            continue;
        if (!key->values.isEmpty() && !key->values.contains(value)) {
            out.notes << XT("%1 = %2 is not a value larp %3 takes in its %4: it goes as an environment variable.").arg(s.variable, value, version, key->file);
            continue;
        }
        wants << Want{*key, value};
    }
    for (const RunnerSpec::Option& o : spec.options) {
        const bool on = RunnerSpec::optionOn(o, choices);
        for (const auto& [name, template_] : o.environment) {
            const auto key = LarpSettingsMap::find(*keys, name);
            if (!key)
                continue;
            const QString value = RunnerSpec::expand(template_, values);
            if (isSwitch(value, *key)) {
                wants << Want{*key, key->values.at(on ? 1 : 0)};
            } else if (on) {
                if (value.contains(QLatin1Char('{')) || (!key->values.isEmpty() && !key->values.contains(value))) {
                    out.notes << XT("%1 = %2 is not a value larp %3 takes in its %4: it goes as an environment variable.").arg(name, value, version, key->file);
                    continue;
                }
                wants << Want{*key, value};
            }
        }
    }

    // by file: each written once, only when something changes
    QMap<QString, QList<Want>> byFile;
    for (const Want& w : wants)
        byFile[w.key.file] << w;
    for (auto it = byFile.begin(); it != byFile.end(); ++it) {
        const QString path = QDir(titleData).filePath(it.key());
        QStringList names;
        for (const Want& w : it.value())
            names << w.key.variable;
        if (!QFileInfo::exists(path)) {
            out.notes << XT("%1 is not there yet (larp makes it at its first start): %2 go as environment variables this time.")
                             .arg(QDir::toNativeSeparators(path), names.join(QStringLiteral(", ")));
            continue;
        }
        QString error;
        auto ini = LarpIni::load(path, &error);
        if (!ini) {
            out.notes << XT("%1: %2 go as environment variables this time.").arg(error, names.join(QStringLiteral(", ")));
            continue;
        }
        bool changed = false;
        for (const Want& w : it.value()) {
            if (ini->value(w.key.section, w.key.key) != w.value || !ini->has(w.key.key)) {
                ini->set(w.key.section, w.key.key, w.value);
                changed = true;
            }
        }
        if (changed) {
            if (!QFileInfo(path).isWritable()) {
                out.notes << XT("%1 cannot be written (read only): %2 go as environment variables this time.")
                                 .arg(QDir::toNativeSeparators(path), names.join(QStringLiteral(", ")));
                continue;
            }
            if (!ini->save(path, &error)) {
                out.notes << XT("%1: %2 go as environment variables this time.").arg(error, names.join(QStringLiteral(", ")));
                continue;
            }
        }
        for (const QString& name : names)
            out.viaFile.insert(name);
    }
    return out;
}

ReadBack readBack(const RunnerSpec& spec, const QString& version, const QString& titleData)
{
    ReadBack out;
    if (!appliesTo(spec.id) || titleData.isEmpty())
        return out;
    const auto keys = keysFor(spec.id, version);
    if (!keys)
        return out;
    QHash<QString, std::optional<LarpIni>> files;
    const auto file = [&](const QString& name) -> const std::optional<LarpIni>& {
        if (!files.contains(name))
            files.insert(name, LarpIni::load(QDir(titleData).filePath(name), nullptr));
        return files[name];
    };
    for (const RunnerSpec::Setting& s : spec.settings) {
        const auto key = s.variable.isEmpty() ? std::nullopt : LarpSettingsMap::find(*keys, s.variable);
        if (!key)
            continue;
        const auto& ini = file(key->file);
        if (!ini || !ini->has(key->key))
            continue;
        QString value = ini->value(key->section, key->key);
        if (value.compare(kDefault, Qt::CaseInsensitive) == 0)
            value.clear();
        if (s.values.contains(value))
            out.settings.insert(s.key, value);
    }
    for (const RunnerSpec::Option& o : spec.options) {
        for (const auto& [name, template_] : o.environment) {
            const auto key = LarpSettingsMap::find(*keys, name);
            if (!key || !isSwitch(template_, *key))
                continue;
            const auto& ini = file(key->file);
            if (!ini || !ini->has(key->key))
                continue;
            const QString value = ini->value(key->section, key->key);
            if (value == key->values.at(1))
                out.options.insert(o.key, true);
            else if (value == key->values.at(0) || value.compare(kDefault, Qt::CaseInsensitive) == 0)
                out.options.insert(o.key, false);
        }
    }
    return out;
}

QString seenKey(const QString& runnerId) { return QStringLiteral("larpFiles/") + runnerId; }

namespace {
QString optionSeen(const QString& key) { return QStringLiteral("option/") + key; }
}

void remember(AppSettings& settings, const RunnerSpec& spec, const QString& titleId, const ReadBack& files)
{
    QVariantMap seen;
    for (auto it = files.settings.begin(); it != files.settings.end(); ++it)
        seen.insert(it.key(), it.value());
    for (auto it = files.options.begin(); it != files.options.end(); ++it)
        seen.insert(optionSeen(it.key()), it.value());
    if (settings.gameOverrides(titleId).value(seenKey(spec.id)).toMap() != seen)
        settings.setGameOverride(titleId, seenKey(spec.id), seen);
}

QStringList adopt(AppSettings& settings, const RunnerSpec& spec, const QString& titleId, const ReadBack& files)
{
    QStringList changed;
    const QVariantMap overrides = settings.gameOverrides(titleId);
    const QVariantMap seen = overrides.value(seenKey(spec.id)).toMap();
    const QHash<QString, bool> choices = settings.runnerOptions(spec.id, titleId);
    for (const RunnerSpec::Setting& s : spec.settings) {
        if (!files.settings.contains(s.key))
            continue;
        const QString file = files.settings.value(s.key).toString();
        const QString mine = RunnerSpec::settingValue(s, overrides);
        if (file == mine)
            continue;
        // changed in the file since the launcher last looked, or never seen and the launcher has no choice
        const bool take = seen.contains(s.key) ? seen.value(s.key).toString() != file : mine.isEmpty();
        if (!take)
            continue;
        if (file.isEmpty())
            settings.clearGameOverride(titleId, s.key);
        else
            settings.setGameOverride(titleId, s.key, file);
        changed << s.key;
    }
    for (const RunnerSpec::Option& o : spec.options) {
        if (!files.options.contains(o.key))
            continue;
        const bool file = files.options.value(o.key);
        if (file == RunnerSpec::optionOn(o, choices))
            continue;
        const QString key = optionSeen(o.key);
        const bool take = seen.contains(key) ? seen.value(key).toBool() != file : !choices.contains(o.key);
        if (!take)
            continue;
        settings.setGameOverride(titleId, AppSettings::gameOptionKey(spec.id, o.key), file);
        changed << o.key;
    }
    remember(settings, spec, titleId, files);
    return changed;
}

QSet<QString> covered(const RunnerSpec& spec, const QString& version)
{
    QSet<QString> out;
    const auto keys = keysFor(spec.id, version);
    if (!appliesTo(spec.id) || !keys)
        return out;
    for (const RunnerSpec::Setting& s : spec.settings) {
        if (!s.variable.isEmpty() && LarpSettingsMap::find(*keys, s.variable))
            out.insert(s.key);
    }
    for (const RunnerSpec::Option& o : spec.options) {
        for (const auto& [name, template_] : o.environment) {
            if (LarpSettingsMap::find(*keys, name))
                out.insert(o.key);
        }
    }
    return out;
}

QList<QPair<QString, QString>> retiredEnvironment()
{
    return {qMakePair(QStringLiteral("LARP_FRAME_RATE"), QStringLiteral("60")), qMakePair(QStringLiteral("LARP_PROMPTS"), QStringLiteral("auto")),
            qMakePair(QStringLiteral("LARP_DS_TRIGGERS"), QStringLiteral("1"))};
}

namespace {
const QString kBackup = QStringLiteral(".antes-sincronizar.bak");
const QStringList kFiles{QStringLiteral("settings.ini"), QStringLiteral("menu_style.ini")};

// what a file's key says now, "(none)" when it is not there
QString inFile(QHash<QString, std::optional<LarpIni>>& files, const QString& titleData, const LarpKey& key)
{
    if (!files.contains(key.file))
        files.insert(key.file, LarpIni::load(QDir(titleData).filePath(key.file), nullptr));
    const auto& ini = files[key.file];
    return ini && ini->has(key.key) ? ini->value(key.section, key.key) : QStringLiteral("(none)");
}
}

Migration migrateOnce(AppSettings& settings, const RunnerSpec& spec, const QString& version, const QString& titleId, const QString& titleData)
{
    Migration m;
    if (!appliesTo(spec.id) || titleData.isEmpty() || !settings.larpFileSync(spec.id, titleId).isEmpty())
        return m;
    const auto keys = keysFor(spec.id, version);
    if (!keys)
        return m;
    QStringList there;
    for (const QString& name : kFiles) {
        if (QFileInfo::exists(QDir(titleData).filePath(name)))
            there << name;
    }
    if (there.isEmpty())
        return m;
    for (const QString& name : std::as_const(there)) {
        const QString path = QDir(titleData).filePath(name);
        QFile::remove(path + kBackup);
        if (!QFile::copy(path, path + kBackup))
            return m; // no copy, no move: tried again at the next Play
    }

    const QVariantMap was = settings.gameOverrides(titleId);
    // the retired base environment won over the file: a setting that offers the value takes it as the
    // game's choice; one the launcher has no setting for (or none with that value) goes into the file now
    QList<QPair<LarpKey, QString>> direct;
    for (const auto& [name, value] : retiredFor(spec.id)) {
        const auto key = LarpSettingsMap::find(*keys, name);
        if (!key)
            continue;
        const RunnerSpec::Setting* setting = nullptr;
        for (const RunnerSpec::Setting& s : spec.settings) {
            if (s.variable == name)
                setting = &s;
        }
        if (setting && !RunnerSpec::settingValue(*setting, was).isEmpty())
            continue; // the launcher's own choice went over the base one, and still does
        if (setting && setting->values.contains(value))
            settings.setGameOverride(titleId, setting->key, value);
        else if (key->values.isEmpty() || key->values.contains(value))
            direct << qMakePair(*key, value);
    }
    // where nothing was set the file was what the game applied: it becomes the game's choice
    settings.clearGameOverride(titleId, seenKey(spec.id));
    adopt(settings, spec, titleId, readBack(spec, version, titleData));

    // what the first write will change in the files
    const QVariantMap overrides = settings.gameOverrides(titleId);
    const QHash<QString, bool> choices = settings.runnerOptions(spec.id, titleId);
    QHash<QString, std::optional<LarpIni>> files;
    for (const auto& [key, value] : std::as_const(direct)) {
        const QString path = QDir(titleData).filePath(key.file);
        auto ini = LarpIni::load(path, nullptr);
        const QString now = inFile(files, titleData, key);
        if (!ini || now == value)
            continue;
        ini->set(key.section, key.key, value);
        if (ini->save(path, nullptr)) {
            m.changes << QStringLiteral("%1: %2 \u2192 %3").arg(key.key, now, value);
            files.remove(key.file); // read again below
        }
    }
    for (const RunnerSpec::Setting& s : spec.settings) {
        const QString value = RunnerSpec::settingValue(s, overrides);
        const auto key = s.variable.isEmpty() ? std::nullopt : LarpSettingsMap::find(*keys, s.variable);
        if (!key || value.isEmpty() || (!key->values.isEmpty() && !key->values.contains(value)))
            continue;
        if (const QString now = inFile(files, titleData, *key); now != value)
            m.changes << QStringLiteral("%1: %2 → %3").arg(key->key, now, value);
    }
    const QList<QPair<QString, QString>> tokens{qMakePair(QStringLiteral("larpLanguage"), RunnerSpec::larpLanguage())};
    for (const RunnerSpec::Option& o : spec.options) {
        const bool on = RunnerSpec::optionOn(o, choices);
        for (const auto& [name, template_] : o.environment) {
            const auto key = LarpSettingsMap::find(*keys, name);
            if (!key)
                continue;
            const QString value = RunnerSpec::expand(template_, tokens);
            QString want;
            if (isSwitch(value, *key))
                want = key->values.at(on ? 1 : 0);
            else if (on && (key->values.isEmpty() || key->values.contains(value)))
                want = value;
            if (want.isEmpty())
                continue;
            if (const QString now = inFile(files, titleData, *key); now != want)
                m.changes << QStringLiteral("%1: %2 → %3").arg(key->key, now, want);
        }
    }

    // the game's choices before, for Undo (null: it had none)
    const QVariantMap now = settings.gameOverrides(titleId);
    QVariantMap before;
    QSet<QString> names(was.keyBegin(), was.keyEnd());
    for (auto it = now.keyBegin(); it != now.keyEnd(); ++it)
        names.insert(*it);
    for (const QString& k : std::as_const(names)) {
        if (k != seenKey(spec.id) && was.value(k) != now.value(k))
            before.insert(k, was.contains(k) ? was.value(k) : QVariant::fromValue(nullptr));
    }
    settings.setLarpFileSync(spec.id, titleId,
                             {{QStringLiteral("notice"), true},
                              {QStringLiteral("at"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                              {QStringLiteral("before"), before},
                              {QStringLiteral("changes"), m.changes}});
    m.done = true;
    return m;
}

bool undoMigration(AppSettings& settings, const QString& runnerId, const QString& titleId, const QString& titleData, QString* error)
{
    const QVariantMap state = settings.larpFileSync(runnerId, titleId);
    if (state.isEmpty() || state.value(QStringLiteral("declined")).toBool()) {
        if (error)
            *error = XT("larp's settings were not moved for this game.");
        return false;
    }
    for (const QString& name : kFiles) {
        const QString path = QDir(titleData).filePath(name);
        if (!QFileInfo::exists(path + kBackup))
            continue;
        QFile::setPermissions(path, QFile::permissions(path) | QFile::WriteOwner | QFile::WriteUser);
        QFile::remove(path);
        if (!QFile::copy(path + kBackup, path)) {
            if (error)
                *error = XT("%1 could not be put back from %2.").arg(QDir::toNativeSeparators(path), QDir::toNativeSeparators(path + kBackup));
            return false;
        }
        QFile::remove(path + kBackup);
    }
    const QVariantMap before = state.value(QStringLiteral("before")).toMap();
    for (auto it = before.begin(); it != before.end(); ++it) {
        if (it.value().isNull() || !it.value().isValid())
            settings.clearGameOverride(titleId, it.key());
        else
            settings.setGameOverride(titleId, it.key(), it.value());
    }
    settings.clearGameOverride(titleId, seenKey(runnerId));
    // declined: not moved again, the environment as before, until Game details takes it up again
    settings.setLarpFileSync(runnerId, titleId,
                             {{QStringLiteral("declined"), true}, {QStringLiteral("at"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}});
    return true;
}

bool declined(const AppSettings& settings, const QString& runnerId, const QString& titleId)
{
    return settings.larpFileSync(runnerId, titleId).value(QStringLiteral("declined")).toBool();
}

void reactivate(AppSettings& settings, const QString& runnerId, const QString& titleId) { settings.clearLarpFileSync(runnerId, titleId); }

bool inEffect(const AppSettings& settings, const RunnerSpec& spec, const QString& version, const QString& titleId)
{
    const QVariantMap state = settings.larpFileSync(spec.id, titleId);
    return appliesTo(spec.id) && !state.isEmpty() && !state.value(QStringLiteral("declined")).toBool() && keysFor(spec.id, version);
}

QList<QPair<QString, QString>> environmentStillNeeded(const AppSettings& settings, const RunnerSpec& spec, const QString& version,
                                                      const QString& titleId, const QString& titleData, const QSet<QString>& viaFile)
{
    QList<QPair<QString, QString>> out;
    if (!appliesTo(spec.id))
        return out;
    const bool synced = inEffect(settings, spec, version, titleId) && !titleData.isEmpty();
    const auto keys = keysFor(spec.id, version);
    for (const auto& pair : retiredFor(spec.id)) {
        if (viaFile.contains(pair.first))
            continue;
        const auto key = keys ? LarpSettingsMap::find(*keys, pair.first) : std::nullopt;
        if (synced && key && QFileInfo::exists(QDir(titleData).filePath(key->file)))
            continue;
        out << pair;
    }
    return out;
}

}
