#include "Diagnosis.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

QByteArray diagnosisRulesBuiltIn(); // generated from runners/diagnosis-rules.json (cmake/EmbedFile.cmake)

namespace Diagnosis {

namespace {

const QStringList& factNames()
{
    static const QStringList names{
        QStringLiteral("endedBy"), QStringLiteral("exitCode"), QStringLiteral("runSeconds"), QStringLiteral("crashModule"),
        QStringLiteral("crashModuleIsMod"), QStringLiteral("crashCode"), QStringLiteral("stackModules"), QStringLiteral("heapAtDefault"),
        QStringLiteral("shaderHeapMiB"), QStringLiteral("deviceRemovedLine"), QStringLiteral("vramNearLimit"), QStringLiteral("ramFreeMinMb"),
        QStringLiteral("riskyOn"), QStringLiteral("modsLoaded"), QStringLiteral("modMenuAction"), QStringLiteral("gpuVendor")};
    return names;
}
const QStringList& offers()
{
    static const QStringList o{QStringLiteral("nvidiaProfile"), QStringLiteral("turnOffRisky"), QStringLiteral("vramAssistant"),
                               QStringLiteral("clearCache"), QStringLiteral("disableMods"), QStringLiteral("otherRunner"),
                               QStringLiteral("checkGraphicsFile")};
    return o;
}
const QStringList& ops()
{
    static const QStringList o{QStringLiteral("eq"), QStringLiteral("ne"), QStringLiteral("in"), QStringLiteral("matches"),
                               QStringLiteral("lt"), QStringLiteral("gte")};
    return o;
}

bool checkGroup(const QJsonObject& g, const KnownFact& known, const QString& rule, QString* why);

bool checkTest(const QJsonValue& v, const KnownFact& known, const QString& rule, QString* why)
{
    if (!v.isObject()) {
        *why = QStringLiteral("rule %1: a test that is not an object").arg(rule);
        return false;
    }
    const QJsonObject t = v.toObject();
    if (!t.contains(QLatin1String("fact")))
        return checkGroup(t, known, rule, why);
    const QString fact = t.value(QLatin1String("fact")).toString();
    if (!known(fact)) {
        *why = QStringLiteral("rule %1: unknown fact \"%2\"").arg(rule, fact);
        return false;
    }
    if (t.size() != 2) {
        *why = QStringLiteral("rule %1: a test on %2 needs exactly one of %3").arg(rule, fact, ops().join(QLatin1Char('/')));
        return false;
    }
    for (auto it = t.begin(); it != t.end(); ++it) {
        if (it.key() == QLatin1String("fact"))
            continue;
        if (!ops().contains(it.key())) {
            *why = QStringLiteral("rule %1: unknown test \"%2\"").arg(rule, it.key());
            return false;
        }
        if (it.key() == QLatin1String("matches") && !QRegularExpression(it.value().toString()).isValid()) {
            *why = QStringLiteral("rule %1: the pattern \"%2\" does not compile").arg(rule, it.value().toString());
            return false;
        }
        if (it.key() == QLatin1String("in") && !it.value().isArray()) {
            *why = QStringLiteral("rule %1: \"in\" needs a list").arg(rule);
            return false;
        }
        if ((it.key() == QLatin1String("lt") || it.key() == QLatin1String("gte")) && !it.value().isDouble()) {
            *why = QStringLiteral("rule %1: \"%2\" needs a number").arg(rule, it.key());
            return false;
        }
    }
    return true;
}

bool checkGroup(const QJsonObject& g, const KnownFact& known, const QString& rule, QString* why)
{
    if (g.isEmpty()) {
        *why = QStringLiteral("rule %1: an empty group").arg(rule);
        return false;
    }
    for (auto it = g.begin(); it != g.end(); ++it) {
        if (it.key() != QLatin1String("all") && it.key() != QLatin1String("any")) {
            *why = QStringLiteral("rule %1: a group holds \"all\" and \"any\" only, not \"%2\"").arg(rule, it.key());
            return false;
        }
        if (!it.value().isArray()) {
            *why = QStringLiteral("rule %1: \"%2\" needs a list").arg(rule, it.key());
            return false;
        }
        for (const QJsonValue& v : it.value().toArray()) {
            if (!checkTest(v, known, rule, why))
                return false;
        }
    }
    return true;
}

bool equal(const QVariant& fact, const QJsonValue& want)
{
    if (want.isBool())
        return fact.toBool() == want.toBool();
    if (want.isDouble()) {
        bool ok = false;
        const double d = fact.toDouble(&ok);
        return ok && d == want.toDouble();
    }
    return fact.toString().compare(want.toString(), Qt::CaseInsensitive) == 0;
}

bool holdsGroup(const QJsonObject& g, const QVariantMap& facts);

bool test(const QJsonObject& t, const QVariantMap& facts)
{
    if (!t.contains(QLatin1String("fact")))
        return holdsGroup(t, facts);
    const QString name = t.value(QLatin1String("fact")).toString();
    if (!facts.contains(name))
        return false;
    const QVariant fact = facts.value(name);
    if (t.contains(QLatin1String("eq")))
        return equal(fact, t.value(QLatin1String("eq")));
    if (t.contains(QLatin1String("ne")))
        return !equal(fact, t.value(QLatin1String("ne")));
    if (t.contains(QLatin1String("in"))) {
        for (const QJsonValue& v : t.value(QLatin1String("in")).toArray()) {
            if (equal(fact, v))
                return true;
        }
        return false;
    }
    if (t.contains(QLatin1String("matches"))) {
        const QRegularExpression re(t.value(QLatin1String("matches")).toString(), QRegularExpression::CaseInsensitiveOption);
        return re.match(fact.toString()).hasMatch();
    }
    bool ok = false;
    const double d = fact.toDouble(&ok);
    if (!ok)
        return false;
    if (t.contains(QLatin1String("lt")))
        return d < t.value(QLatin1String("lt")).toDouble();
    if (t.contains(QLatin1String("gte")))
        return d >= t.value(QLatin1String("gte")).toDouble();
    return false;
}

bool holdsGroup(const QJsonObject& g, const QVariantMap& facts)
{
    if (g.contains(QLatin1String("all"))) {
        for (const QJsonValue& v : g.value(QLatin1String("all")).toArray()) {
            if (!test(v.toObject(), facts))
                return false;
        }
    }
    if (g.contains(QLatin1String("any"))) {
        const QJsonArray any = g.value(QLatin1String("any")).toArray();
        bool one = false;
        for (const QJsonValue& v : any) {
            if (test(v.toObject(), facts)) {
                one = true;
                break;
            }
        }
        if (!one)
            return false;
    }
    return true;
}

}

bool checkWhen(const QJsonObject& when, const KnownFact& known, const QString& rule, QString* why)
{
    QString local;
    return checkGroup(when, known, rule, why ? why : &local);
}

bool holds(const QJsonObject& when, const QVariantMap& facts)
{
    return holdsGroup(when, facts);
}

QString categoryId(Category c)
{
    switch (c) {
    case Category::DeviceLost: return QStringLiteral("deviceLost");
    case Category::OutOfVram: return QStringLiteral("outOfVram");
    case Category::OutOfRam: return QStringLiteral("outOfRam");
    case Category::GameCrash: return QStringLiteral("gameCrash");
    case Category::LarpCrash: return QStringLiteral("larpCrash");
    case Category::ModCrash: return QStringLiteral("modCrash");
    case Category::Experimental: return QStringLiteral("experimental");
    case Category::CleanExit: return QStringLiteral("cleanExit");
    case Category::Unknown: break;
    }
    return QStringLiteral("unknown");
}

Category categoryFrom(const QString& id)
{
    for (Category c : {Category::DeviceLost, Category::OutOfVram, Category::OutOfRam, Category::GameCrash, Category::LarpCrash,
                       Category::ModCrash, Category::Experimental, Category::CleanExit}) {
        if (categoryId(c) == id)
            return c;
    }
    return Category::Unknown;
}

Rules load(const QByteArray& json, QString* why)
{
    QString local;
    QString* w = why ? why : &local;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (!doc.isObject()) {
        *w = QStringLiteral("not a rules file: %1").arg(err.errorString());
        return {};
    }
    const QJsonObject root = doc.object();
    if (root.value(QLatin1String("version")).toInt() != 1) {
        *w = QStringLiteral("rules version %1 is not 1").arg(root.value(QLatin1String("version")).toInt());
        return {};
    }
    Rules out;
    for (const QJsonValue& v : root.value(QLatin1String("rules")).toArray()) {
        const QJsonObject o = v.toObject();
        Rule r;
        r.id = o.value(QLatin1String("id")).toString();
        if (r.id.isEmpty()) {
            *w = QStringLiteral("a rule without an id");
            return {};
        }
        const QString cat = o.value(QLatin1String("category")).toString();
        r.category = categoryFrom(cat);
        if (r.category == Category::Unknown) {
            *w = QStringLiteral("rule %1: unknown category \"%2\"").arg(r.id, cat);
            return {};
        }
        const QString certainty = o.value(QLatin1String("certainty")).toString();
        if (certainty != QLatin1String("sure") && certainty != QLatin1String("possible")) {
            *w = QStringLiteral("rule %1: certainty is \"sure\" or \"possible\"").arg(r.id);
            return {};
        }
        r.sure = certainty == QLatin1String("sure");
        r.source = o.value(QLatin1String("source")).toString();
        if (r.source.size() < 10) {
            *w = QStringLiteral("rule %1: no source").arg(r.id);
            return {};
        }
        r.when = o.value(QLatin1String("when")).toObject();
        if (!checkGroup(r.when, [](const QString& f) { return factNames().contains(f); }, r.id, w))
            return {};
        for (const QJsonValue& x : o.value(QLatin1String("offer")).toArray()) {
            if (!offers().contains(x.toString())) {
                *w = QStringLiteral("rule %1: unknown offer \"%2\"").arg(r.id, x.toString());
                return {};
            }
            r.offer << x.toString();
        }
        out.append(r);
    }
    return out;
}

const Rules& builtIn(QString* why)
{
    static QString error;
    static const Rules rules = load(diagnosisRulesBuiltIn(), &error);
    if (why)
        *why = error;
    return rules;
}

Result classify(const Rules& rules, const QVariantMap& facts)
{
    for (const Rule& r : rules) {
        if (holds(r.when, facts))
            return {r.category, r.id, r.sure, r.source, r.offer};
    }
    return {};
}

}
