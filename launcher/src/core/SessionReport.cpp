#include "SessionReport.h"

#include "DeepDiagnosis.h"
#include "Diagnosis.h"
#include "Format.h"
#include "GpuProcessMemory.h"
#include "Language.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace SessionReport {

namespace {

const QRegularExpression& headerRe()
{
    static const QRegularExpression re(QStringLiteral("^unix time (\\d+), process (\\d+)\\s*$"));
    return re;
}
const QRegularExpression& exceptionRe()
{
    static const QRegularExpression re(QStringLiteral("^unhandled exception 0x([0-9a-fA-F]+) at ([^\\s+]+)\\+0x([0-9a-fA-F]+)(?: \\((.*)\\))?"));
    return re;
}
const QRegularExpression& frameRe()
{
    static const QRegularExpression re(QStringLiteral("^#\\d+\\s+(\\S+\\+0x[0-9a-fA-F]+)"));
    return re;
}

}

QList<CrashEntry> parseCrashes(const QString& text)
{
    QList<CrashEntry> out;
    qint64 time = -1, pid = -1;
    bool sawHeader = false;
    CrashEntry* cur = nullptr;
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1String("unix time"))) {
            const auto m = headerRe().match(line);
            time = m.hasMatch() ? m.captured(1).toLongLong() : -1;
            pid = m.hasMatch() ? m.captured(2).toLongLong() : -1;
            sawHeader = true;
            cur = nullptr;
            continue;
        }
        if (line.startsWith(QLatin1String("larp: "))) {
            CrashEntry e;
            if (sawHeader) {
                e.unixTime = time;
                e.pid = pid;
            }
            sawHeader = false;
            e.summary = line.mid(6).trimmed();
            const auto m = exceptionRe().match(e.summary);
            if (m.hasMatch()) {
                e.code = m.captured(1).toUInt(nullptr, 16);
                e.module = m.captured(2);
                e.offset = m.captured(3).toULongLong(nullptr, 16);
                e.detail = m.captured(4);
            }
            out.append(e);
            cur = &out.last();
            continue;
        }
        if (!cur)
            continue;
        if (const auto f = frameRe().match(line); f.hasMatch()) {
            cur->stack << f.captured(1);
        } else if (line.startsWith(QLatin1String("title said"), Qt::CaseInsensitive)) {
            QString said = line.mid(10).trimmed();
            if (said.startsWith(QLatin1Char(':')))
                said = said.mid(1).trimmed();
            cur->titleSaid = said;
        }
    }
    return out;
}

QString readSince(const QString& path, qint64 from, qint64 maxBytes)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const qint64 size = f.size();
    qint64 start = from > size || from < 0 ? 0 : from;
    if (size - start > maxBytes)
        start = size - maxBytes;
    f.seek(start);
    return QString::fromUtf8(f.readAll());
}

QList<CrashEntry> crashesSince(const QString& path, qint64 from)
{
    return parseCrashes(readSince(path, from));
}

PlayLogFacts playLogFacts(const QString& text)
{
    PlayLogFacts p;
    static const QRegularExpression heap(QStringLiteral("shader heap: (\\d+) MiB"));
    static const QRegularExpression notSet(QStringLiteral("shader heap not set \\(the driver's (\\d+) MiB\\)"));
    static const QRegularExpression mts(QStringLiteral("(\\d+) MT/s"));
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        if (auto m = heap.match(line); m.hasMatch()) {
            p.shaderHeapMiB = m.captured(1).toInt();
        } else if (auto n = notSet.match(line); n.hasMatch()) {
            p.shaderHeapMiB = n.captured(1).toInt();
        }
        const bool heapWarning = line.contains(QLatin1String("0x887A0005"), Qt::CaseInsensitive) && line.contains(QLatin1String("512 MiB"));
        const bool ramWarning = line.contains(QLatin1String("MT/s")) && line.contains(QLatin1String("XMP/EXPO"));
        if (heapWarning || ramWarning)
            p.advisor << line;
        if (ramWarning) {
            auto it = mts.globalMatch(line);
            QList<int> v;
            while (it.hasNext())
                v << it.next().captured(1).toInt();
            if (v.size() >= 2) {
                p.ramMts = v[0];
                p.ramRatedMts = v[1];
            }
        }
        if (heapWarning && p.shaderHeapMiB < 0)
            p.shaderHeapMiB = 512;
        if (line.contains(QLatin1String("device removed"), Qt::CaseInsensitive) && !heapWarning)
            p.deviceRemoved << line;
    }
    p.heapAtDefault = p.shaderHeapMiB == 512;
    return p;
}

QString lastAction(const QString& text)
{
    const int at = text.lastIndexOf(QLatin1String("accion:"));
    if (at < 0)
        return {};
    int end = text.indexOf(QLatin1Char('\n'), at);
    if (end < 0)
        end = text.size();
    return text.mid(at + 7, end - at - 7).trimmed();
}

namespace {

// the DLL and .asi names in what larp loaded ("plugin Foo.dll", "winmm.dll beside larp.exe", "bin\mods\X.asi")
QStringList loadedFiles(const QStringList& loaded)
{
    static const QRegularExpression file(QStringLiteral("([A-Za-z0-9_.-]+\\.(?:dll|asi))"), QRegularExpression::CaseInsensitiveOption);
    QStringList out;
    for (const QString& line : loaded) {
        auto it = file.globalMatch(line);
        while (it.hasNext()) {
            const QString name = it.next().captured(1).toLower();
            if (!name.startsWith(QLatin1String("larp")))
                out << name;
        }
    }
    return out;
}

QString moduleOf(const QString& frame)
{
    const int plus = frame.indexOf(QLatin1String("+0x"));
    return (plus < 0 ? frame : frame.left(plus)).toLower();
}

QString hex8(quint32 v)
{
    return QStringLiteral("0x") + QString::number(v, 16).toUpper().rightJustified(8, QLatin1Char('0'));
}

QJsonArray strings(const QStringList& list)
{
    return QJsonArray::fromStringList(list);
}

}

QVariantMap facts(const Session& s, const QList<CrashEntry>& crashes, const PlayLogFacts& play, const QString& action)
{
    QVariantMap f{
        {QStringLiteral("endedBy"), s.endedBy},
        {QStringLiteral("exitCode"), double(quint32(s.exitCode))},
        {QStringLiteral("runSeconds"), s.runSeconds},
        {QStringLiteral("heapAtDefault"), play.heapAtDefault},
        {QStringLiteral("deviceRemovedLine"), !play.deviceRemoved.isEmpty()},
        {QStringLiteral("vramNearLimit"), GpuProcessMemory::nearLimit(s.vramSamples, s.vramCardBytes)},
        {QStringLiteral("ramFreeMinMb"), s.ramFreeMinMb},
        {QStringLiteral("riskyOn"), !s.riskyOn.isEmpty()},
        {QStringLiteral("modsLoaded"), s.loaded.join(QStringLiteral("; "))},
        {QStringLiteral("gpuVendor"), s.gpuVendor},
    };
    if (play.shaderHeapMiB >= 0)
        f.insert(QStringLiteral("shaderHeapMiB"), play.shaderHeapMiB);
    if (!action.isEmpty())
        f.insert(QStringLiteral("modMenuAction"), action);
    // the last crash of the session is the one that ended it
    if (!crashes.isEmpty()) {
        const CrashEntry& c = crashes.last();
        if (!c.module.isEmpty()) {
            const QString module = c.module.toLower();
            f.insert(QStringLiteral("crashModule"), module);
            f.insert(QStringLiteral("crashModuleIsMod"), loadedFiles(s.loaded).contains(module));
        }
        if (c.code != 0)
            f.insert(QStringLiteral("crashCode"), double(c.code));
        QStringList modules;
        for (const QString& frame : c.stack)
            modules << moduleOf(frame);
        f.insert(QStringLiteral("stackModules"), modules.join(QLatin1Char(' ')));
    }
    return f;
}

QJsonObject build(const Session& s)
{
    const QList<CrashEntry> crashes = s.crashesLog.isEmpty() ? QList<CrashEntry>{} : crashesSince(s.crashesLog, s.crashesFrom);
    PlayLogFacts play;
    // play.log is written anew each run: one older than the start is another run's
    if (!s.playLog.isEmpty()) {
        const QFileInfo info(s.playLog);
        if (info.exists() && (!s.startedAt.isValid() || info.lastModified() >= s.startedAt.addSecs(-2)))
            play = playLogFacts(readSince(s.playLog, 0));
    }
    const QString action = s.shviLog.isEmpty() ? QString() : lastAction(readSince(s.shviLog, s.shviFrom));
    const QVariantMap f = facts(s, crashes, play, action);
    const Diagnosis::Result d = Diagnosis::classify(Diagnosis::builtIn(), f);

    QJsonArray crashList;
    for (const CrashEntry& c : crashes) {
        crashList.append(QJsonObject{
            {QStringLiteral("unixTime"), c.unixTime},
            {QStringLiteral("pid"), c.pid},
            {QStringLiteral("summary"), c.summary},
            {QStringLiteral("code"), hex8(c.code)},
            {QStringLiteral("module"), c.module},
            {QStringLiteral("offset"), QStringLiteral("0x%1").arg(c.offset, 0, 16)},
            {QStringLiteral("detail"), c.detail},
            {QStringLiteral("stack"), strings(c.stack)},
            {QStringLiteral("titleSaid"), c.titleSaid},
        });
    }
    QJsonArray vram;
    for (qint64 v : s.vramSamples)
        vram.append(v);
    qint64 vramPeak = -1;
    for (qint64 v : s.vramSamples)
        vramPeak = qMax(vramPeak, v);
    QJsonObject report{
        {QStringLiteral("version"), 1},
        {QStringLiteral("titleId"), s.titleId},
        {QStringLiteral("runner"), s.runnerId},
        {QStringLiteral("runnerVersion"), s.runnerVersion},
        {QStringLiteral("startedAt"), s.startedAt.toUTC().toString(Qt::ISODate)},
        {QStringLiteral("at"), s.at.toUTC().toString(Qt::ISODate)},
        {QStringLiteral("runSeconds"), s.runSeconds},
        {QStringLiteral("endedBy"), s.endedBy},
        {QStringLiteral("exitCode"), hex8(quint32(s.exitCode))},
        {QStringLiteral("loaded"), strings(s.loaded)},
        {QStringLiteral("riskyOn"), strings(s.riskyOn)},
        {QStringLiteral("crashes"), crashList},
        {QStringLiteral("playLog"), QJsonObject{
             {QStringLiteral("shaderHeapMiB"), play.shaderHeapMiB},
             {QStringLiteral("heapAtDefault"), play.heapAtDefault},
             {QStringLiteral("ramMts"), play.ramMts},
             {QStringLiteral("ramRatedMts"), play.ramRatedMts},
             {QStringLiteral("advisor"), strings(play.advisor)},
             {QStringLiteral("deviceRemoved"), strings(play.deviceRemoved)},
         }},
        {QStringLiteral("modMenuAction"), action},
        {QStringLiteral("vram"), QJsonObject{{QStringLiteral("samples"), vram}, {QStringLiteral("cardBytes"), s.vramCardBytes}, {QStringLiteral("peak"), vramPeak}}},
        {QStringLiteral("ramFreeMinMb"), s.ramFreeMinMb},
        {QStringLiteral("stalls"), s.stalls},
        {QStringLiteral("fpsAverage"), s.fpsAverage},
        {QStringLiteral("fpsLow1"), s.fpsLow1},
        {QStringLiteral("diagnosis"), QJsonObject{
             {QStringLiteral("category"), Diagnosis::categoryId(d.category)},
             {QStringLiteral("rule"), d.ruleId},
             {QStringLiteral("sure"), d.sure},
             {QStringLiteral("source"), d.source},
             {QStringLiteral("offer"), strings(d.offer)},
         }},
        {QStringLiteral("facts"), QJsonObject::fromVariantMap(f)},
    };
    if (!s.deep.isEmpty())
        report.insert(QStringLiteral("deep"), s.deep);
    return report;
}

QString reportPath(const QString& launcherData, const QString& titleId, bool previous)
{
    return QDir(launcherData).filePath(QStringLiteral("sessions/%1.report%2.json").arg(titleId, previous ? QStringLiteral(".prev") : QString()));
}

bool save(const QString& launcherData, const QString& titleId, const QJsonObject& report, QString* why)
{
    const QString path = reportPath(launcherData, titleId);
    const QString prev = reportPath(launcherData, titleId, true);
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (why)
            *why = QStringLiteral("cannot make %1").arg(QFileInfo(path).absolutePath());
        return false;
    }
    if (QFileInfo::exists(path)) {
        QFile::remove(prev);
        QFile::copy(path, prev); // a copy: the new report replaces the old one only once it is whole
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(report).toJson()) < 0 || !out.commit()) {
        if (why)
            *why = out.errorString();
        return false;
    }
    return true;
}

QJsonObject load(const QString& launcherData, const QString& titleId, bool previous)
{
    QFile f(reportPath(launcherData, titleId, previous));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

Description describe(const QJsonObject& r)
{
    Description d;
    if (r.isEmpty())
        return d;
    const QString endedBy = r.value(QStringLiteral("endedBy")).toString();
    const QString code = r.value(QStringLiteral("exitCode")).toString();
    const QString time = Format::duration(r.value(QStringLiteral("runSeconds")).toInteger());
    bool ok = false;
    const QString name = Format::exitCodeName(int(code.mid(2).toUInt(&ok, 16)));
    const QString codeText = name.isEmpty() ? code : QStringLiteral("%1, %2").arg(code, name);
    if (endedBy == QLatin1String("crash"))
        d.ended = XT("Crashed after %1 (%2)").arg(time, codeText);
    else if (endedBy == QLatin1String("deviceRemoved"))
        d.ended = XT("The graphics card stopped answering after %1 (%2)").arg(time, codeText);
    else if (endedBy == QLatin1String("byItself"))
        d.ended = code == QLatin1String("0x00000000") ? XT("The game closed by itself after %1").arg(time)
                                                       : XT("The game closed by itself after %1 (%2)").arg(time, codeText);
    else if (endedBy == QLatin1String("stopped"))
        d.ended = XT("Closed from the launcher after %1").arg(time);
    else
        d.ended = XT("Ended after %1 (%2)").arg(time, codeText);

    const QJsonObject diag = r.value(QStringLiteral("diagnosis")).toObject();
    const QString category = diag.value(QStringLiteral("category")).toString();
    const QString rule = diag.value(QStringLiteral("rule")).toString();
    d.sure = diag.value(QStringLiteral("sure")).toBool();
    d.source = diag.value(QStringLiteral("source")).toString();
    if (rule == QLatin1String("device-lost-heap"))
        d.cause = XT("The graphics card was lost, with the NVIDIA shader heap at its default size");
    else if (rule == QLatin1String("mod-menu"))
        d.cause = XT("The mod menu");
    else if (rule == QLatin1String("mod-in-stack"))
        d.cause = XT("A mod was among the calls that led to the crash");
    else if (category == QLatin1String("deviceLost"))
        d.cause = XT("The graphics card was lost (the driver reset it or it stopped answering)");
    else if (category == QLatin1String("outOfVram"))
        d.cause = XT("The game ran out of video memory");
    else if (category == QLatin1String("outOfRam"))
        d.cause = XT("The PC ran out of free memory");
    else if (category == QLatin1String("modCrash"))
        d.cause = XT("A mod crashed");
    else if (category == QLatin1String("experimental"))
        d.cause = XT("An experimental switch was on");
    else if (category == QLatin1String("gameCrash"))
        d.cause = rule == QLatin1String("graphics-file") ? XT("The game's graphics file is missing or the wrong size") : XT("The game's own code crashed");
    else if (category == QLatin1String("larpCrash"))
        d.cause = XT("larp itself crashed");
    else if (category == QLatin1String("cleanExit"))
        d.cause = rule == QLatin1String("quick-clean-exit") ? XT("The game closed soon after it started, without an error") : XT("Nothing went wrong");

    // the evidence the classifier read
    const QJsonArray crashes = r.value(QStringLiteral("crashes")).toArray();
    if (!crashes.isEmpty()) {
        const QJsonObject c = crashes.last().toObject();
        d.evidence << XT("larp's crash record: %1 at %2").arg(c.value(QStringLiteral("code")).toString(), c.value(QStringLiteral("module")).toString());
    }
    const QJsonObject play = r.value(QStringLiteral("playLog")).toObject();
    if (const int heap = play.value(QStringLiteral("shaderHeapMiB")).toInt(-1); heap >= 0)
        d.evidence << (play.value(QStringLiteral("heapAtDefault")).toBool() ? XT("NVIDIA shader heap: %1 MiB, the driver's default").arg(heap)
                                                                             : XT("NVIDIA shader heap: %1 MiB").arg(heap));
    if (!play.value(QStringLiteral("deviceRemoved")).toArray().isEmpty())
        d.evidence << XT("play.log says the graphics device was removed");
    const QJsonObject vram = r.value(QStringLiteral("vram")).toObject();
    if (const qint64 peak = vram.value(QStringLiteral("peak")).toInteger(-1); peak > 0) {
        const qint64 card = vram.value(QStringLiteral("cardBytes")).toInteger();
        d.evidence << (card > 0 ? XT("Video memory at its highest: %1 of %2").arg(Format::bytes(peak), Format::bytes(card))
                                : XT("Video memory at its highest: %1").arg(Format::bytes(peak)));
    }
    if (const qint64 ram = r.value(QStringLiteral("ramFreeMinMb")).toInteger(-1); ram >= 0)
        d.evidence << XT("Free system memory at its lowest: %1").arg(Format::bytes(ram * 1024 * 1024));
    if (const QString action = r.value(QStringLiteral("modMenuAction")).toString(); !action.isEmpty())
        d.evidence << XT("The mod menu's last action: %1").arg(action);
    QStringList risky;
    for (const QJsonValue& v : r.value(QStringLiteral("riskyOn")).toArray())
        risky << v.toString();
    if (!risky.isEmpty())
        d.evidence << XT("Experimental switches on: %1").arg(risky.join(QStringLiteral(", ")));
    QStringList loaded;
    for (const QJsonValue& v : r.value(QStringLiteral("loaded")).toArray())
        loaded << v.toString();
    if (!loaded.isEmpty())
        d.evidence << XT("Loaded: %1").arg(loaded.join(QStringLiteral(" \u00B7 ")));

    // what to try, by the rules' offers
    for (const QJsonValue& v : diag.value(QStringLiteral("offer")).toArray()) {
        const QString o = v.toString();
        d.offers << o;
        if (o == QLatin1String("nvidiaProfile"))
            d.tries << XT("Set larp's NVIDIA driver profile, which raises the shader heap");
        else if (o == QLatin1String("turnOffRisky"))
            d.tries << XT("Turn off the experimental switches for this game");
        else if (o == QLatin1String("vramAssistant"))
            d.tries << XT("Use less video memory: the memory assistant's settings for this game");
        else if (o == QLatin1String("clearCache"))
            d.tries << XT("Clear larp's cache on the Runners page (a backup is made first)");
        else if (o == QLatin1String("disableMods"))
            d.tries << XT("Play once without mods: turn them off on the Mods card");
        else if (o == QLatin1String("otherRunner"))
            d.tries << XT("Try the other larp build, or report it to LarpCity");
        else if (o == QLatin1String("checkGraphicsFile"))
            d.tries << XT("Check the game's graphics file");
    }
    d.deep = DeepDiagnosis::describe(r.value(QStringLiteral("deep")).toObject(),
                                     r.value(QStringLiteral("vram")).toObject().value(QStringLiteral("cardBytes")).toInteger());
    return d;
}

}
