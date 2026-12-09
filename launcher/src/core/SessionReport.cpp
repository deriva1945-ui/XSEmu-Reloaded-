#include "SessionReport.h"

#include <QFile>
#include <QRegularExpression>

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

}
