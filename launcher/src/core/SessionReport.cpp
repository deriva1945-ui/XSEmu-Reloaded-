#include "SessionReport.h"

#include "Diagnosis.h"
#include "GpuProcessMemory.h"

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
    return QJsonObject{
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

}
