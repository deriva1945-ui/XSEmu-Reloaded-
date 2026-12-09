#include "TuningRules.h"

#include "AppSettings.h"
#include "Diagnosis.h"
#include "Language.h"
#include "Runner.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSize>

#include <algorithm>
#include <limits>
#include <optional>

QByteArray tuningRulesBuiltIn(); // generated from runners/tuning-rules.json (cmake/EmbedFile.cmake)

namespace TuningRules {

namespace {

const char* const kPowerSaver = "a1841308-3542-4fcb-a0c1-bf6a7d4f0e5b";
constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

const QStringList& factNames()
{
    static const QStringList names{
        QStringLiteral("gpuVendor"), QStringLiteral("vramGiB"), QStringLiteral("ramGiB"), QStringLiteral("displayWidth"),
        QStringLiteral("displayHeight"), QStringLiteral("refreshHz"), QStringLiteral("hdr"), QStringLiteral("nvidiaProfile"),
        QStringLiteral("hags"), QStringLiteral("gameMode"), QStringLiteral("powerSaver"), QStringLiteral("ramBelowRated"),
        QStringLiteral("diskFreeGiB"), QStringLiteral("diskHdd"), QStringLiteral("barAutoHide"), QStringLiteral("console"),
        QStringLiteral("resolutionAboveDisplay"), QStringLiteral("fpsSessions"), QStringLiteral("fpsLowRatio"),
        QStringLiteral("frameRateTarget")};
    return names;
}

bool knownFact(const QString& f)
{
    if (f.startsWith(QLatin1String("option.")) || f.startsWith(QLatin1String("setting.")))
        return f.indexOf(QLatin1Char('.')) + 1 < f.size();
    return factNames().contains(f);
}

const QStringList& computed()
{
    static const QStringList c{QStringLiteral("$fitDisplay"), QStringLiteral("$fpsFit")};
    return c;
}

std::optional<Kind> kindFrom(const QString& s)
{
    if (s == QLatin1String("option")) return Kind::Option;
    if (s == QLatin1String("setting")) return Kind::Setting;
    if (s == QLatin1String("console")) return Kind::Console;
    if (s == QLatin1String("step")) return Kind::Step;
    if (s == QLatin1String("app")) return Kind::App;
    if (s == QLatin1String("advice")) return Kind::Advice;
    return std::nullopt;
}

std::optional<Risk> riskFrom(const QString& s)
{
    if (s == QLatin1String("low")) return Risk::Low;
    if (s == QLatin1String("medium")) return Risk::Medium;
    if (s == QLatin1String("high")) return Risk::High;
    return std::nullopt;
}

// "1920x1080" -> {1920, 1080}; {0, 0} when it is not a size
QSize sizeOf(const QString& s)
{
    const QStringList p = s.split(QLatin1Char('x'));
    if (p.size() != 2)
        return {};
    bool a = false, b = false;
    const int w = p[0].toInt(&a), h = p[1].toInt(&b);
    return a && b && w > 0 && h > 0 ? QSize(w, h) : QSize();
}

const RunnerSpec::Setting* settingOf(const RunnerSpec* spec, const QString& key)
{
    if (!spec)
        return nullptr;
    for (const RunnerSpec::Setting& s : spec->settings) {
        if (s.key == key)
            return &s;
    }
    return nullptr;
}

const RunnerSpec::Option* optionOf(const RunnerSpec* spec, const QString& key)
{
    if (!spec)
        return nullptr;
    for (const RunnerSpec::Option& o : spec->options) {
        if (o.key == key)
            return &o;
    }
    return nullptr;
}

// A setting's value as the game has it: the override when the runner declares it, else its default ("")
QString settingValue(const RunnerSpec::Setting& s, const QVariantMap& overrides)
{
    const QString v = overrides.value(s.key).toString();
    return s.values.contains(v) ? v : QString();
}

QString settingLabel(const RunnerSpec::Setting& s, const QString& value)
{
    const int i = s.values.indexOf(value);
    return i >= 0 && i < s.labels.size() ? s.labels[i] : value;
}

bool optionOn(const RunnerSpec::Option& o, const QHash<QString, bool>& options)
{
    return options.value(o.key, o.on);
}

QString onOff(bool on)
{
    return on ? XT("On") : XT("Off");
}

QString consoleText(const QString& console)
{
    return console == QLatin1String("anaconda") ? XT("Series X") : QStringLiteral("Series S");
}

QString consoleOf(const Inputs& in)
{
    const QString c = in.overrides.value(QStringLiteral("device_type")).toString();
    return c.isEmpty() ? in.defaultConsole : c;
}

int frameRateTarget(const Inputs& in)
{
    // the runner's own default is 60 (larp's "Default (60)")
    const RunnerSpec::Setting* s = settingOf(in.runner, QStringLiteral("frameRate"));
    const int chosen = s ? settingValue(*s, in.overrides).toInt() : 0;
    return chosen > 0 ? chosen : 60;
}

}

QString vendorName(quint32 vendorId)
{
    switch (vendorId) {
    case 0: return {};
    case GameTuning::kVendorNvidia: return QStringLiteral("nvidia");
    case GameTuning::kVendorAmd: return QStringLiteral("amd");
    case GameTuning::kVendorIntel: return QStringLiteral("intel");
    default: return QStringLiteral("other");
    }
}

Rules load(const QByteArray& json, QString* why)
{
    QString local;
    QString* w = why ? why : &local;
    w->clear();
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        *w = QStringLiteral("not JSON: %1").arg(err.errorString());
        return {};
    }
    const QJsonObject root = doc.object();
    if (root.value(QLatin1String("version")).toInt() != 1 || !root.value(QLatin1String("rules")).isArray()) {
        *w = QStringLiteral("not a version 1 rules file with a list of rules");
        return {};
    }
    Rules out;
    QStringList ids;
    for (const QJsonValue& v : root.value(QLatin1String("rules")).toArray()) {
        const QJsonObject o = v.toObject();
        Rule r;
        r.id = o.value(QLatin1String("id")).toString();
        if (r.id.isEmpty() || ids.contains(r.id)) {
            *w = QStringLiteral("rule \"%1\": no id, or one used twice").arg(r.id);
            return {};
        }
        ids << r.id;
        r.revision = o.value(QLatin1String("revision")).toInt(0);
        const QString certainty = o.value(QLatin1String("certainty")).toString();
        r.sure = certainty == QLatin1String("sure");
        r.source = o.value(QLatin1String("source")).toString();
        r.why = o.value(QLatin1String("why")).toString();
        r.label = o.value(QLatin1String("label")).toString();
        const std::optional<Risk> risk = riskFrom(o.value(QLatin1String("risk")).toString());
        if (r.revision < 1 || (!r.sure && certainty != QLatin1String("possible")) || r.source.size() < 10 || r.why.size() < 10 || !risk) {
            *w = QStringLiteral("rule %1: needs a revision, a certainty, a source, a reason (why) and a risk").arg(r.id);
            return {};
        }
        r.risk = *risk;
        r.recommended = o.value(QLatin1String("recommended")).toBool();
        for (const QJsonValue& p : o.value(QLatin1String("presets")).toArray()) {
            const QString preset = p.toString();
            if (preset != QLatin1String("stable") && preset != QLatin1String("balanced") && preset != QLatin1String("quality")) {
                *w = QStringLiteral("rule %1: unknown preset \"%2\"").arg(r.id, preset);
                return {};
            }
            r.presets << preset;
        }
        r.when = o.value(QLatin1String("when")).toObject();
        if (!Diagnosis::checkWhen(r.when, knownFact, r.id, w))
            return {};
        const QJsonObject change = o.value(QLatin1String("change")).toObject();
        const std::optional<Kind> kind = kindFrom(change.value(QLatin1String("kind")).toString());
        if (!kind) {
            *w = QStringLiteral("rule %1: a change needs a kind").arg(r.id);
            return {};
        }
        r.kind = *kind;
        r.key = change.value(QLatin1String("key")).toString();
        r.value = change.value(QLatin1String("value"));
        const bool needsKey = r.kind == Kind::Option || r.kind == Kind::Setting || r.kind == Kind::Step || r.kind == Kind::App;
        if (needsKey && r.key.isEmpty()) {
            *w = QStringLiteral("rule %1: its change names no key").arg(r.id);
            return {};
        }
        if (r.value.isString() && r.value.toString().startsWith(QLatin1Char('$')) && !computed().contains(r.value.toString())) {
            *w = QStringLiteral("rule %1: unknown computed value \"%2\"").arg(r.id, r.value.toString());
            return {};
        }
        if ((r.kind == Kind::App || r.kind == Kind::Advice) && r.label.isEmpty()) {
            *w = QStringLiteral("rule %1: needs a label to show").arg(r.id);
            return {};
        }
        if (r.kind == Kind::Advice && (!r.presets.isEmpty() || r.recommended)) {
            *w = QStringLiteral("rule %1: advice changes nothing, so no preset applies it").arg(r.id);
            return {};
        }
        if (r.risk == Risk::High && !r.presets.isEmpty()) {
            *w = QStringLiteral("rule %1: a high-risk change is never in a preset").arg(r.id);
            return {};
        }
        out.append(r);
    }
    return out;
}

const Rules& builtIn(QString* why)
{
    static QString error;
    static const Rules rules = load(tuningRulesBuiltIn(), &error);
    if (why)
        *why = error;
    return rules;
}

QString fpsFit(const QList<QJsonObject>& reports, const QStringList& choices)
{
    double low = std::numeric_limits<double>::max();
    int sessions = 0;
    for (const QJsonObject& r : reports.mid(0, 2)) {
        const double avg = r.value(QLatin1String("fpsAverage")).toDouble(-1);
        if (avg > 0) {
            low = std::min(low, avg);
            ++sessions;
        }
    }
    if (sessions == 0)
        return {};
    QString best, lowest;
    int bestRate = 0, lowestRate = std::numeric_limits<int>::max();
    for (const QString& c : choices) {
        const int rate = c.toInt();
        if (rate <= 0)
            continue;
        if (rate <= low && rate > bestRate) {
            bestRate = rate;
            best = c;
        }
        if (rate < lowestRate) {
            lowestRate = rate;
            lowest = c;
        }
    }
    return best.isEmpty() ? lowest : best;
}

QString fitDisplay(int displayWidth, int displayHeight, const QStringList& choices)
{
    QString best;
    qint64 bestArea = 0;
    for (const QString& c : choices) {
        const QSize s = sizeOf(c);
        if (s.isEmpty() || s.width() > displayWidth || s.height() > displayHeight)
            continue;
        const qint64 area = qint64(s.width()) * s.height();
        if (area > bestArea) {
            bestArea = area;
            best = c;
        }
    }
    return best;
}

QVariantMap facts(const Inputs& in)
{
    QVariantMap f;
    const quint32 vendor = in.gpuVendorId ? in.gpuVendorId : in.scan.gpuVendorId;
    if (vendor)
        f.insert(QStringLiteral("gpuVendor"), vendorName(vendor));
    const quint64 vram = in.vramBytes ? in.vramBytes : in.scan.vramBytes;
    if (vram)
        f.insert(QStringLiteral("vramGiB"), double(vram) / kGiB);
    const quint64 ram = in.ramBytes ? in.ramBytes : in.scan.ramBytes;
    if (ram)
        f.insert(QStringLiteral("ramGiB"), double(ram) / kGiB);
    f.insert(QStringLiteral("barAutoHide"), in.barAutoHide);
    f.insert(QStringLiteral("console"), consoleOf(in));

    if (in.scanned) {
        const PcScan::Result& s = in.scan;
        if (s.display.width > 0 && s.display.height > 0) {
            f.insert(QStringLiteral("displayWidth"), s.display.width);
            f.insert(QStringLiteral("displayHeight"), s.display.height);
        }
        if (s.display.refreshHz > 0)
            f.insert(QStringLiteral("refreshHz"), s.display.refreshHz);
        if (s.display.hdr != PcScan::Tri::Unknown)
            f.insert(QStringLiteral("hdr"), s.display.hdr == PcScan::Tri::Yes);
        if (vendor == GameTuning::kVendorNvidia)
            f.insert(QStringLiteral("nvidiaProfile"), PcScan::triText(s.nvidiaProfile));
        f.insert(QStringLiteral("hags"), PcScan::triText(s.hags));
        f.insert(QStringLiteral("gameMode"), PcScan::triText(s.gameMode));
        if (!s.powerPlanGuid.isEmpty())
            f.insert(QStringLiteral("powerSaver"), s.powerPlanGuid == QLatin1String(kPowerSaver));
        if (s.ram.configuredMts > 0 && s.ram.ratedMts > 0)
            f.insert(QStringLiteral("ramBelowRated"), s.ram.configuredMts * 10 < s.ram.ratedMts * 9);
        if (s.gameDisk.freeBytes >= 0)
            f.insert(QStringLiteral("diskFreeGiB"), double(s.gameDisk.freeBytes) / kGiB);
        if (s.gameDisk.ssd != PcScan::Tri::Unknown)
            f.insert(QStringLiteral("diskHdd"), s.gameDisk.ssd == PcScan::Tri::No);
    }

    if (in.runner) {
        for (const RunnerSpec::Option& o : in.runner->options)
            f.insert(QStringLiteral("option.") + o.key, optionOn(o, in.options));
        for (const RunnerSpec::Setting& s : in.runner->settings)
            f.insert(QStringLiteral("setting.") + s.key, settingValue(s, in.overrides));
        if (const RunnerSpec::Setting* res = settingOf(in.runner, QStringLiteral("resolution"));
            res && f.contains(QStringLiteral("displayWidth"))) {
            const QSize size = sizeOf(settingValue(*res, in.overrides));
            f.insert(QStringLiteral("resolutionAboveDisplay"),
                     !size.isEmpty() && (size.width() > in.scan.display.width || size.height() > in.scan.display.height));
        }
        if (settingOf(in.runner, QStringLiteral("frameRate"))) {
            const int target = frameRateTarget(in);
            f.insert(QStringLiteral("frameRateTarget"), target);
            int sessions = 0;
            double ratio = std::numeric_limits<double>::max();
            for (const QJsonObject& r : in.reports.mid(0, 2)) {
                const double avg = r.value(QLatin1String("fpsAverage")).toDouble(-1);
                if (avg > 0) {
                    ++sessions;
                    ratio = std::min(ratio, avg / target);
                }
            }
            f.insert(QStringLiteral("fpsSessions"), sessions);
            if (sessions > 0)
                f.insert(QStringLiteral("fpsLowRatio"), ratio);
        }
    }
    return f;
}

QList<Proposal> propose(const Rules& rules, const Inputs& in, const QStringList& dismissed)
{
    const QVariantMap f = facts(in);
    QList<Proposal> out;
    for (const Rule& r : rules) {
        if (dismissed.contains(r.dismissKey()) || !Diagnosis::holds(r.when, f))
            continue;
        Proposal p;
        p.rule = r;
        p.label = XTs(r.label);
        p.why = XTs(r.why);
        switch (r.kind) {
        case Kind::Option: {
            const RunnerSpec::Option* o = optionOf(in.runner, r.key);
            if (!o)
                continue;
            const bool now = optionOn(*o, in.options), want = r.value.toBool();
            if (now == want)
                continue;
            if (p.label.isEmpty())
                p.label = o->label;
            p.from = onOff(now);
            p.to = onOff(want);
            p.change = {AppSettings::gameOptionKey(in.runner->id, r.key), want};
            break;
        }
        case Kind::Setting: {
            const RunnerSpec::Setting* s = settingOf(in.runner, r.key);
            if (!s)
                continue;
            QString want = r.value.toString();
            if (want == QLatin1String("$fitDisplay"))
                want = fitDisplay(in.scan.display.width, in.scan.display.height, s->values);
            else if (want == QLatin1String("$fpsFit"))
                want = fpsFit(in.reports, s->values);
            const QString now = settingValue(*s, in.overrides);
            if ((want.isEmpty() && r.value.toString().startsWith(QLatin1Char('$'))) || !s->values.contains(want) || want == now)
                continue;
            if (p.label.isEmpty())
                p.label = s->label;
            p.from = settingLabel(*s, now);
            p.to = settingLabel(*s, want);
            p.change = {r.key, want};
            break;
        }
        case Kind::Console: {
            const QString now = consoleOf(in), want = r.value.toString();
            if (now == want)
                continue;
            if (p.label.isEmpty())
                p.label = XT("Console");
            p.from = consoleText(now);
            p.to = consoleText(want);
            p.change = {QStringLiteral("device_type"), want};
            break;
        }
        case Kind::Step: {
            bool has = false;
            if (in.runner) {
                for (const RunnerSpec::SetupStep& st : in.runner->setup)
                    has = has || st.key == r.key;
            }
            if (!has)
                continue;
            for (const RunnerSpec::SetupStep& st : in.runner->setup) {
                if (st.key == r.key && p.label.isEmpty())
                    p.label = st.label;
            }
            p.from = XT("Not set");
            p.to = XT("Set");
            p.stepKey = r.key;
            break;
        }
        case Kind::App: {
            if (r.key != QLatin1String("windowBarAutoHide") || in.barAutoHide == r.value.toBool())
                continue;
            p.from = onOff(in.barAutoHide);
            p.to = onOff(r.value.toBool());
            p.appKey = r.key;
            p.appValue = r.value.toBool();
            break;
        }
        case Kind::Advice:
            break;
        }
        out.append(p);
    }
    return out;
}

}
