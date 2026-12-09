#pragma once

// XSEmu Reloaded, plan 5: the settings Analyze my PC proposes for one game ("Reloaded has analyzed your
// PC"). The rules are runners/tuning-rules.json, built into the launcher (no download) and checked by
// scripts/check_tuning_rules.py; their "when" is the classifier's (Diagnosis::checkWhen / holds). Here
// they only propose: TuningLog applies a choice of them, reversibly, after the player's yes. Design,
// section 7.2.
//
// Facts (a QVariantMap, built by facts()): gpuVendor ("nvidia", "amd", "intel", "other"), vramGiB, ramGiB,
// displayWidth, displayHeight, refreshHz, hdr, nvidiaProfile / hags / gameMode ("yes", "no", "unknown"),
// powerSaver, ramBelowRated, diskFreeGiB, diskHdd, barAutoHide, console ("lockhart", "anaconda"),
// resolutionAboveDisplay, fpsSessions, fpsLowRatio, frameRateTarget, and option.<key> / setting.<key> for
// each of the game's runner's switches and choices as they stand. A fact not known is left out, and a
// test on a missing fact fails: nothing is proposed on a guess.

#include "GameTuning.h"
#include "PcScan.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

struct RunnerSpec;

namespace TuningRules {

enum class Kind { Option, Setting, Console, Step, App, Advice };
enum class Risk { Low, Medium, High };

struct Rule {
    QString id;
    int revision = 1;
    bool sure = false;
    QString source;
    QJsonObject when;
    Kind kind = Kind::Advice;
    QString key;      // the switch, choice, setup step or app setting; empty for a console or advice
    QJsonValue value; // what it is set to; "$fitDisplay" and "$fpsFit" are worked out from the facts
    QString label;    // English; empty: the switch's or choice's own label
    QString why;      // English
    Risk risk = Risk::Low;
    bool recommended = false;
    QStringList presets; // "stable", "balanced", "quality"
    QString dismissKey() const { return id + QLatin1Char('@') + QString::number(revision); }
};
using Rules = QList<Rule>;

// The rules in `json`; empty, with *why, when it is not a valid rules file (nothing is half loaded).
Rules load(const QByteArray& json, QString* why = nullptr);
const Rules& builtIn(QString* why = nullptr);

struct Inputs {
    PcScan::Result scan;   // Analyze my PC's last scan (with HardwareInfo's GPU and memory in it)
    bool scanned = false;  // false: only the GPU and memory below are known
    quint32 gpuVendorId = 0;
    quint64 vramBytes = 0, ramBytes = 0;
    const RunnerSpec* runner = nullptr; // the runner the game runs with; null: no switch or choice is proposed
    QHash<QString, bool> options;       // AppSettings::runnerOptions(runner, titleId)
    QVariantMap overrides;              // AppSettings::gameOverrides(titleId)
    QString defaultConsole = QStringLiteral("lockhart"); // AppSettings::defaultDeviceType
    bool barAutoHide = true;            // AppSettings::windowGameBarAutoHide
    QList<QJsonObject> reports;         // the game's last session reports, newest first (SessionReport::load)
};

QVariantMap facts(const Inputs& in);

struct Proposal {
    Rule rule;
    QString label;          // translated: the rule's label, or the switch's or choice's
    QString why;            // translated
    QString from, to;       // what it is now and what it becomes, in words; empty for advice
    GameTuning::Change change; // for a switch, a choice or the console: the game override it sets
    QString stepKey;        // for a setup step: RunnerSpec::SetupStep::key
    QString appKey;         // for an app setting: "windowBarAutoHide"
    QVariant appValue;
    bool advice() const { return rule.kind == Kind::Advice; }
    bool inPreset(const QString& preset) const { return rule.presets.contains(preset); }
};

// Every rule that holds and would change something, in the file's order, but for those whose
// dismissKey() is in `dismissed` (the player chose not to see them again; a new revision is proposed again).
QList<Proposal> propose(const Rules& rules, const Inputs& in, const QStringList& dismissed = {});

// The next frame-rate cap below `target` among the choices (60 -> 40 -> 30), and the largest
// resolution choice that fits the monitor; empty: none. fpsLowRatio is the lower of the last two
// sessions' 1% low frame rate over the cap.
QString fpsFit(int target, const QStringList& choices);
QString fitDisplay(int displayWidth, int displayHeight, const QStringList& choices);

QString vendorName(quint32 vendorId); // "nvidia", "amd", "intel", "other"; empty for 0

}
