#pragma once

// XSEmu Reloaded: which LARP_* variable is which key of larp's per-title files, by larp version
// (runners/larp-settings-map.json, built in; scripts/gen_larp_settings_map.py makes it from larp's
// source). A version not in it keeps every setting on the environment, as before.

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

struct LarpKey {
    QString variable;   // "LARP_FRAME_RATE"
    QString file;       // "settings.ini" or "menu_style.ini"
    QString section;    // "picture" or "untested"; empty for menu_style.ini
    QString key;        // "frame_rate"
    QStringList values; // what larp takes, its default first; empty: any text
};

namespace LarpSettingsMap {
// "v1.2.4" or "1.2.4"; nullopt when the version is not in the map. XSEmu Reloaded: a version the map
// does not list (a release newer than the launcher) takes the nearest listed one before it, whose name
// goes to *mapped ("v1.3.1"); nullopt only when none is before it, or the version is not one to compare
// (a build's commit)
std::optional<QList<LarpKey>> forVersion(const QString& version, QString* mapped = nullptr);
std::optional<LarpKey> find(const QList<LarpKey>& keys, const QString& variable);
}
