#pragma once

// XSEmu Reloaded: the session classifier. After a larp session the launcher puts what it read
// (SessionReport) into facts, and the first rule of runners/diagnosis-rules.json whose "when" holds
// names the cause. The rules are data, built into the launcher (no download); the texts people read
// are the launcher's own, by category, so they are translated with the rest. Design, section 7.4.
//
// Facts (a QVariantMap): endedBy ("crash", "deviceRemoved", "byItself", "stopped", "error"), exitCode,
// runSeconds, crashModule (lower case), crashModuleIsMod, crashCode, stackModules (space separated),
// heapAtDefault, shaderHeapMiB, deviceRemovedLine, vramNearLimit, ramFreeMinMb, riskyOn, modsLoaded
// (one line each, joined by "; "), modMenuAction, gpuVendor. A fact that is missing fails every test on it.

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

namespace Diagnosis {

enum class Category { Unknown, DeviceLost, OutOfVram, OutOfRam, GameCrash, LarpCrash, ModCrash, Experimental, CleanExit };

struct Rule {
    QString id;
    Category category = Category::Unknown;
    bool sure = false;
    QString source;
    QJsonObject when;
    QStringList offer; // "nvidiaProfile", "turnOffRisky", "vramAssistant", "clearCache", "disableMods", "otherRunner", "checkGraphicsFile"
};
using Rules = QList<Rule>;

struct Result {
    Category category = Category::Unknown;
    QString ruleId;  // empty: no rule held
    bool sure = false;
    QString source;
    QStringList offer;
};

// The rules in `json`; empty, with *why, when it is not a valid rules file (nothing is half loaded).
Rules load(const QByteArray& json, QString* why = nullptr);
// The rules built into the launcher.
const Rules& builtIn(QString* why = nullptr);
Result classify(const Rules& rules, const QVariantMap& facts);

QString categoryId(Category c); // "deviceLost", as in the rules file

// The "when" of a rule, shared with runners/tuning-rules.json (TuningRules): groups of "all" and "any",
// each test one fact with one of eq, ne, in, matches, lt, gte. checkWhen says why one is malformed
// (a fact `known` refuses, an unknown test, a pattern that does not compile); holds evaluates it.
using KnownFact = std::function<bool(const QString& fact)>;
bool checkWhen(const QJsonObject& when, const KnownFact& known, const QString& rule, QString* why = nullptr);
bool holds(const QJsonObject& when, const QVariantMap& facts);
Category categoryFrom(const QString& id);

}
