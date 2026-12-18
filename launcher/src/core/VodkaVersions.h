#pragma once

// XSEmu Reloaded: what the launcher knows about VODKA versions (runners/vodka-versions.json, built in;
// scripts/gen_vodka_versions.py makes it from the catalog, with no download): which LARP_* variable is
// which key of its per-title settings.ini, whether going from one version to another keeps its shader
// cache, and the copies of its settings kept before a version changes.

#include "LarpSettingsMap.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace VodkaVersions {

// The settings.ini keys the launcher shares with the game's F10 menu for this version; nullopt for a
// version older than the first one the list covers, or one that is not a version (a build's commit).
// *mapped: the version the list was made for ("v0.7.2")
std::optional<QList<LarpKey>> settingsFor(const QString& version, QString* mapped = nullptr);

// The oldest version VODKA's own launcher offers ("0.4.15").
QString minVersion();

// Whether a shader cache made by one version works in another, from VODKA's CHANGELOG: the versions
// between two rebuild points share one.
enum class Cache { Same, Rebuilds, Unknown };
Cache cache(const QString& from, const QString& to);

// Before a version change: copies of every game's settings.ini (data/*/settings.ini) and of bindings.ini
// as <name>.v<version>.bak beside them, the newest `keep` of each kept. Returns the copies made.
QStringList keepSettings(const QString& runnerDir, const QString& version, int keep = 5);

// Every key of VODKA's settings.ini the launcher can show, in the file's order (runners/vodka-versions.json:
// what VODKA's own commented file lists). label: VODKA's name for a [picture] key, empty for the others;
// values: what it takes, "default" first; empty for a range, which is shown and not edited.
struct Key {
    QString key;
    QString section; // "picture" or "untested"
    QString label;
    QStringList values;
};
const QList<Key>& keys();

}
