#include "GameTuning.h"

#include "AppSettings.h"
#include "Language.h"
#include "Runner.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace GameTuning {

namespace {

constexpr quint64 kGiB = 1024ull * 1024 * 1024;

QString optionKey(const QString& runnerId, const char* key)
{
    return AppSettings::gameOptionKey(runnerId.isEmpty() ? QStringLiteral("larp") : runnerId, QString::fromLatin1(key));
}

bool same(const QVariant& a, const QVariant& b)
{
    if (!a.isValid() || !b.isValid())
        return a.isValid() == b.isValid();
    if (a.typeId() == QMetaType::Bool || b.typeId() == QMetaType::Bool)
        return a.toBool() == b.toBool();
    return a.toString() == b.toString();
}

QString gib(quint64 bytes)
{
    return QString::number(double(bytes) / double(kGiB), 'f', bytes % kGiB == 0 ? 0 : 1);
}

} // namespace

QString journalKey(const QString& source) { return QStringLiteral("tuning/") + source; }

bool applied(const AppSettings& settings, const QString& titleId, const QString& source)
{
    return settings.gameOverrides(titleId).contains(journalKey(source));
}

QList<Change> appliedChanges(const AppSettings& settings, const QString& titleId, const QString& source)
{
    QList<Change> out;
    const QVariantList entries = settings.gameOverrides(titleId).value(journalKey(source)).toMap().value(QStringLiteral("changes")).toList();
    for (const QVariant& v : entries) {
        const QVariantMap e = v.toMap();
        out << Change{e.value(QStringLiteral("key")).toString(), e.value(QStringLiteral("value"))};
    }
    return out;
}

void apply(AppSettings& settings, const QString& titleId, const QString& source, const QList<Change>& changes)
{
    if (applied(settings, titleId, source))
        undo(settings, titleId, source);
    const QVariantMap before = settings.gameOverrides(titleId);
    QVariantList entries;
    for (const Change& c : changes) {
        QVariantMap e{{QStringLiteral("key"), c.key}};
        if (c.value.isValid())
            e.insert(QStringLiteral("value"), c.value);
        if (before.contains(c.key))
            e.insert(QStringLiteral("before"), before.value(c.key));
        entries << e;
        if (c.value.isValid())
            settings.setGameOverride(titleId, c.key, c.value);
        else
            settings.clearGameOverride(titleId, c.key);
    }
    settings.setGameOverride(titleId, journalKey(source),
                             QVariantMap{{QStringLiteral("at"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}, {QStringLiteral("changes"), entries}});
}

bool undo(AppSettings& settings, const QString& titleId, const QString& source, QStringList* kept)
{
    const QVariantMap now = settings.gameOverrides(titleId);
    if (!now.contains(journalKey(source)))
        return false;
    const QVariantList entries = now.value(journalKey(source)).toMap().value(QStringLiteral("changes")).toList();
    for (const QVariant& v : entries) {
        const QVariantMap e = v.toMap();
        const QString key = e.value(QStringLiteral("key")).toString();
        if (key.isEmpty() || key.startsWith(QLatin1String("tuning/")))
            continue;
        if (!same(now.value(key), e.value(QStringLiteral("value")))) {
            if (kept)
                *kept << key;
            continue;
        }
        if (e.contains(QStringLiteral("before")))
            settings.setGameOverride(titleId, key, e.value(QStringLiteral("before")));
        else
            settings.clearGameOverride(titleId, key);
    }
    settings.clearGameOverride(titleId, journalKey(source));
    return true;
}

bool inEffect(const AppSettings& settings, const QString& titleId, const QList<Change>& changes)
{
    const QVariantMap now = settings.gameOverrides(titleId);
    for (const Change& c : changes) {
        if (!same(now.value(c.key), c.value))
            return false;
    }
    return true;
}

// --- crash doctor ---------------------------------------------------------------------------------

Diagnosis diagnose(int exitCode, const QString& runnerId, quint32 vendorId, quint64 vramBytes)
{
    Diagnosis d;
    d.exitCode = exitCode;
    const bool smallCard = vramBytes > 0 && vramBytes <= 12 * kGiB + kGiB / 2;
    switch (quint32(exitCode)) {
    case 0x887A0005u:
        d.cause = Cause::DeviceRemoved;
        d.title = XT("The graphics device was removed");
        d.explanation = XT("The GPU driver stopped the game. LarpCity's list of crashes gives two remedies: the NVIDIA driver profile with a larger shader heap, and running as a Series S on cards with 8 to 12 GB.");
        d.nvidiaProfile = vendorId == kVendorNvidia;
        if (smallCard || vramBytes == 0)
            d.changes << Change{QStringLiteral("device_type"), QStringLiteral("lockhart")};
        break;
    case 0xC0000005u:
        d.cause = Cause::AccessViolation;
        if (vendorId == kVendorAmd) {
            d.title = XT("A crash in AMD's shader compiler");
            d.explanation = XT("On Radeon cards this crash is AMD's shader compiler (amdxc64.dll). LarpCity's AMD build, its compiler guard and a cleared cache fix it: shaders built before keep causing it.");
            d.clearCache = true;
            if (runnerId == QLatin1String("larp-amd"))
                d.changes << Change{optionKey(runnerId, "compilerGuard"), true};
            else
                d.otherRunner = QStringLiteral("larp-amd");
        } else {
            d.title = XT("An access violation");
            d.explanation = XT("The game read or wrote memory it does not own. LarpCity's list gives no remedy for it outside AMD cards: a newer larp, or the game's crash log in a bug report.");
        }
        break;
    case 0xC0000409u:
        d.cause = Cause::StackBuffer;
        d.title = XT("The wrong GPU, or video memory ran out");
        d.explanation = XT("Usually the game ran on the integrated GPU, or the card's memory filled up. The remedy lowers the stream budget to 2000 MB, and on cards with 12 GB or less keeps 512 MB for texture detail.");
        d.changes << Change{optionKey(runnerId, "streamBudget"), true};
        if (smallCard)
            d.changes << Change{QStringLiteral("keptMips"), QStringLiteral("512")};
        break;
    case 0x80000003u:
        d.cause = Cause::MissingGraphicsFile;
        d.title = XT("A game file is missing");
        d.explanation = XT("The game could not find ttdb_graphics.ttpf, which must be exactly 34,411,776 bytes. Repair the game's files to put it back.");
        d.checkGraphicsFile = true;
        break;
    default:
        break;
    }
    return d;
}

QString riskyOptionWhy(const QString& runnerId, const QString& key)
{
    if (!runnerId.startsWith(QLatin1String("larp")))
        return {};
    if (key == QLatin1String("mfgUnlocker"))
        return XT("Experimental: it forces DLSS multi frame generation past what the card and driver offer, and can close the game at its start.");
    if (key == QLatin1String("preload"))
        return XT("Experimental: it reads the game's data ahead and needs much more memory; with memory or video memory short the game can close at its start.");
    if (key == QLatin1String("keepPipelines"))
        return XT("Only for PCs with 64 GB of memory or more: below that, memory runs out and the game closes.");
    return {};
}

void addRiskyOptions(Diagnosis& d, const RunnerSpec& spec, const QHash<QString, bool>& choices, bool suspicious)
{
    if (!suspicious)
        return;
    QStringList why;
    for (const RunnerSpec::Option& option : spec.options) {
        const QString risk = riskyOptionWhy(spec.id, option.key);
        if (risk.isEmpty() || !RunnerSpec::optionOn(option, choices))
            continue;
        d.riskyOptions << option.label;
        why << QStringLiteral("%1: %2").arg(option.label, risk);
        const Change off{AppSettings::gameOptionKey(spec.id, option.key), false};
        if (!d.changes.contains(off))
            d.changes << off;
    }
    if (d.riskyOptions.isEmpty())
        return;
    const QString list = why.join(QLatin1Char(' '));
    if (d.cause == Cause::Unknown) {
        d.cause = Cause::RiskyOptions;
        d.title = XT("Experimental switches were on");
        d.explanation = XT("The game closed soon after it started while these switches of %1 were on. %2 The remedy turns them off for this game only; Undo turns them back on.")
                            .arg(spec.name, list);
    } else {
        d.explanation += QLatin1Char(' ') + XT("These switches were on too and may be the cause: %1").arg(list);
    }
}

QStringList riskyOptionsOn(const RunnerSpec& spec, const QHash<QString, bool>& choices)
{
    QStringList out;
    for (const RunnerSpec::Option& option : spec.options) {
        if (riskyOptionWhy(spec.id, option.key).isEmpty() || !RunnerSpec::optionOn(option, choices))
            continue;
        QStringList how;
        for (const auto& [name, value] : option.environment)
            how << name + QLatin1Char('=') + value;
        how << option.arguments;
        out << (how.isEmpty() ? option.label : QStringLiteral("%1 (%2)").arg(option.label, how.join(QLatin1Char(' '))));
    }
    return out;
}

bool suspiciousRun(const QVariantMap& lastRun)
{
    if (lastRun.contains(QStringLiteral("exitCode")))
        return true;
    return lastRun.value(QStringLiteral("ended")).toString() == QLatin1String("byItself")
           && lastRun.value(QStringLiteral("seconds")).toLongLong() < kShortRunSeconds;
}

// --- memory assistant -----------------------------------------------------------------------------

VramAdvice vramAdvice(quint64 vramBytes, const QString& runnerId)
{
    VramAdvice a;
    a.vramBytes = vramBytes;
    if (vramBytes == 0)
        return a;
    if (vramBytes <= 8 * kGiB + kGiB / 2) {
        a.summary = XT("%1 GB of video memory: Series S, 512 MB for texture detail and the lower stream budget.").arg(gib(vramBytes));
        a.changes << Change{QStringLiteral("device_type"), QStringLiteral("lockhart")} << Change{QStringLiteral("keptMips"), QStringLiteral("512")}
                  << Change{optionKey(runnerId, "streamBudget"), true};
    } else if (vramBytes <= 12 * kGiB + kGiB / 2) {
        a.summary = XT("%1 GB of video memory: Series S and 512 MB for texture detail.").arg(gib(vramBytes));
        a.changes << Change{QStringLiteral("device_type"), QStringLiteral("lockhart")} << Change{QStringLiteral("keptMips"), QStringLiteral("512")};
    }
    return a;
}

// --- Series X balance -----------------------------------------------------------------------------

QString seriesXResolution(quint64 vramBytes, int displayWidth, int displayHeight, const QStringList& choices)
{
    if (vramBytes == 0 || vramBytes > 12 * kGiB + kGiB / 2)
        return {};
    const bool small = vramBytes <= 8 * kGiB + kGiB / 2;
    int maxW = small ? 1920 : 2560, maxH = small ? 1080 : 1440;
    if (displayWidth > 0 && displayHeight > 0) {
        maxW = qMin(maxW, displayWidth);
        maxH = qMin(maxH, displayHeight);
    }
    QString best;
    qint64 bestArea = 0;
    for (const QString& c : choices) {
        const QStringList p = c.split(QLatin1Char('x'));
        if (p.size() != 2)
            continue;
        const int w = p[0].toInt(), h = p[1].toInt();
        if (w <= 0 || h <= 0 || w > maxW || h > maxH)
            continue;
        if (qint64(w) * h > bestArea) {
            bestArea = qint64(w) * h;
            best = c;
        }
    }
    return best;
}

VramAdvice seriesXBalance(const RunnerSpec& spec, const SeriesXPc& pc, const QHash<QString, bool>& choices)
{
    VramAdvice a;
    a.vramBytes = pc.vramBytes;
    const auto setting = [&spec](const char* key) -> const RunnerSpec::Setting* {
        for (const RunnerSpec::Setting& s : spec.settings) {
            if (s.key == QLatin1String(key))
                return &s;
        }
        return nullptr;
    };
    const auto option = [&spec](const char* key) -> const RunnerSpec::Option* {
        for (const RunnerSpec::Option& o : spec.options) {
            if (o.key == QLatin1String(key))
                return &o;
        }
        return nullptr;
    };
    QStringList said;
    if (pc.vramBytes > 0 && pc.vramBytes <= 12 * kGiB + kGiB / 2) {
        if (const RunnerSpec::Setting* s = setting("keptMips"); s && s->values.contains(QStringLiteral("512")))
            a.changes << Change{QStringLiteral("keptMips"), QStringLiteral("512")};
        if (const RunnerSpec::Setting* s = setting("resolution")) {
            if (const QString r = seriesXResolution(pc.vramBytes, pc.displayWidth, pc.displayHeight, s->values); !r.isEmpty()) {
                a.changes << Change{QStringLiteral("resolution"), r};
                said << r;
            }
        }
        said << XT("512 MB for texture detail");
        if (pc.vramBytes <= 8 * kGiB + kGiB / 2 && option("streamBudget")) {
            a.changes << Change{optionKey(spec.id, "streamBudget"), true};
            said << XT("the lower stream budget");
        }
    }
    if (const RunnerSpec::Option* o = option("preload"); o && pc.ramBytes > 0 && pc.ramBytes < 17 * kGiB && RunnerSpec::optionOn(*o, choices)) {
        a.changes << Change{optionKey(spec.id, "preload"), false};
        said << XT("preload off");
    }
    if (const RunnerSpec::Option* o = option("keepPipelines"); o && pc.ramBytes > 0 && pc.ramBytes < 60 * kGiB && RunnerSpec::optionOn(*o, choices)) {
        a.changes << Change{optionKey(spec.id, "keepPipelines"), false};
        said << XT("keeping every pipeline off");
    }
    if (a.any())
        a.summary = XT("Series X on this PC (%1 GB of video memory, %2 GB of memory): %3.")
                        .arg(pc.vramBytes ? gib(pc.vramBytes) : QStringLiteral("?"), pc.ramBytes ? gib(pc.ramBytes) : QStringLiteral("?"),
                             said.join(QStringLiteral(", ")));
    return a;
}

QString balanceSeriesX(AppSettings& settings, const QString& titleId, const RunnerSpec& spec, const QString& deviceType,
                       const SeriesXPc& pc)
{
    const QString source = QString::fromLatin1(kSeriesXSource);
    if (deviceType != QLatin1String("anaconda") || !settings.seriesXBalance()) {
        QStringList kept;
        if (!undo(settings, titleId, source, &kept))
            return {};
        return deviceType == QLatin1String("anaconda") ? XT("Series X balance: off, the settings it chose were taken back.")
                                                       : XT("Series S: the settings the Series X balance chose were taken back.");
    }
    const VramAdvice balance = seriesXBalance(spec, pc, settings.runnerOptions(spec.id, titleId));
    const QList<Change> had = appliedChanges(settings, titleId, source);
    const QVariantMap now = settings.gameOverrides(titleId);
    const auto ours = [&](const QString& key) {
        for (const Change& c : had) {
            if (c.key == key)
                return same(now.value(key), c.value);
        }
        return false;
    };
    QList<Change> wanted;
    for (const Change& c : balance.changes) {
        if (!now.contains(c.key) || ours(c.key)) // a value the player chose himself stays
            wanted << c;
    }
    if (wanted == had)
        return {};
    undo(settings, titleId, source);
    if (wanted.isEmpty())
        return XT("Series X balance: nothing to change on this PC any more, its settings were taken back.");
    apply(settings, titleId, source, wanted);
    return balance.summary;
}

// --- graphics file --------------------------------------------------------------------------------

GraphicsFile graphicsFile(const QString& gameDir, int depth)
{
    GraphicsFile out;
    if (gameDir.isEmpty())
        return out;
    QList<QPair<QString, int>> queue{{gameDir, 0}};
    int visited = 0;
    while (!queue.isEmpty() && visited < 400) {
        const auto [dir, level] = queue.takeFirst();
        ++visited;
        const QFileInfo file(QDir(dir).filePath(QString::fromLatin1(kGraphicsFileName)));
        if (file.isFile()) {
            out.path = file.absoluteFilePath();
            out.bytes = file.size();
            out.state = out.bytes == kGraphicsFileBytes ? GraphicsFile::State::Right : GraphicsFile::State::WrongSize;
            return out;
        }
        if (level >= depth)
            continue;
        const QFileInfoList subs = QDir(dir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
        for (const QFileInfo& sub : subs)
            queue.append({sub.absoluteFilePath(), level + 1});
    }
    return out;
}

// --- cache cost -----------------------------------------------------------------------------------

CacheCost cacheCost(const QString& releaseNotes)
{
    const auto word = [](const QString& w) {
        const QString x = w.toLower();
        return x == QLatin1String("none") ? CacheCost::None : x == QLatin1String("partial") ? CacheCost::Partial : CacheCost::Full;
    };
    // LarpCity's headline first: "Shader cache impact: NONE vs v1.2.4", and from v1.3.0 a section
    // "Shader cache impact" whose lines say "Shader translation: FULL, once" and "Pipelines: ..."; the
    // older "Cache: NONE" label after them (a release's notes may also mention other releases' labels)
    static const QRegularExpression impact(QStringLiteral("cache\\s+impact\\W{0,6}(none|partial|full)\\b"), QRegularExpression::CaseInsensitiveOption);
    if (const QRegularExpressionMatch m = impact.match(releaseNotes); m.hasMatch())
        return word(m.captured(1));
    static const QRegularExpression translation(QStringLiteral("shader\\s+translation\\W{0,6}(none|partial|full)\\b"), QRegularExpression::CaseInsensitiveOption);
    if (const QRegularExpressionMatch m = translation.match(releaseNotes); m.hasMatch())
        return word(m.captured(1));
    static const QRegularExpression re(QStringLiteral("\\bcache\\s*[:=]\\s*\\**\\s*(none|partial|full|shader-change)\\b"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(releaseNotes);
    if (!m.hasMatch())
        return CacheCost::Unknown;
    return m.captured(1).compare(QLatin1String("shader-change"), Qt::CaseInsensitive) == 0 ? CacheCost::Full : word(m.captured(1));
}

QString cacheCostText(CacheCost cost)
{
    switch (cost) {
    case CacheCost::None: return XT("This version keeps the shader cache: no rebuild at the first start.");
    case CacheCost::Partial: return XT("This version rebuilds part of the shader cache: the first start takes a while longer.");
    case CacheCost::Full: return XT("This version rebuilds the whole shader cache: the first start compiles shaders again, which can take many minutes.");
    case CacheCost::Unknown: break;
    }
    return {};
}

}
