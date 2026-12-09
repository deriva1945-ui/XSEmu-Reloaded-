#include "LarpSettingsSync.h"
#include "core/Language.h"

#include "LarpIni.h"
#include "LarpSettingsMap.h"

#include <QDir>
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

}

bool appliesTo(const QString& runnerId) { return runnerId == QLatin1String("larp") || runnerId == QLatin1String("larp-amd"); }

Written writeBeforeLaunch(const RunnerSpec& spec, const QString& version, const QString& titleData, const QVariantMap& overrides,
                          const QHash<QString, bool>& choices, const QList<QPair<QString, QString>>& tokens)
{
    Written out;
    if (!appliesTo(spec.id) || titleData.isEmpty())
        return out;
    const auto keys = LarpSettingsMap::forVersion(version);
    if (!keys) {
        out.notes << XT("larp %1 is not in the launcher's list of its settings files: its settings go as environment variables, as before.")
                         .arg(version.isEmpty() ? XT("(version unknown)") : version);
        return out;
    }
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
    const auto keys = LarpSettingsMap::forVersion(version);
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

}
