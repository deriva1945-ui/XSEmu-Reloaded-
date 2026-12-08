#include "core/RunnerReports.h"

#include "core/Language.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

#include <algorithm>

namespace RunnerReports {

void SessionPerf::add(double fps, double msPerFrame)
{
    if (fps > 0)
        m_fps << fps;
    if (msPerFrame > m_worstMs)
        m_worstMs = msPerFrame;
}

void SessionPerf::clear()
{
    m_fps.clear();
    m_worstMs = -1;
}

SessionPerf::Summary SessionPerf::summary() const
{
    Summary s;
    s.samples = int(m_fps.size());
    s.worstMs = m_worstMs;
    if (m_fps.isEmpty())
        return s;
    double sum = 0;
    for (double f : m_fps)
        sum += f;
    s.average = sum / double(m_fps.size());
    QList<double> sorted = m_fps;
    std::sort(sorted.begin(), sorted.end());
    const qsizetype slowest = std::max<qsizetype>(1, sorted.size() / 100);
    double low = 0;
    for (qsizetype i = 0; i < slowest; ++i)
        low += sorted.at(i);
    s.low1 = low / double(slowest);
    const double median = sorted.at(sorted.size() / 2);
    bool in = false;
    for (double f : m_fps) {
        const bool under = f < median * 0.6;
        if (under && !in)
            ++s.dips;
        in = under;
    }
    return s;
}

qint64 sizeOf(const QString& path)
{
    const QFileInfo info(path);
    return info.isFile() ? info.size() : 0;
}

int stallsSince(const QString& path, qint64 from)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return 0;
    if (from > f.size())
        from = 0; // the runner started the file again
    f.seek(from);
    int stalls = 0;
    while (!f.atEnd()) {
        if (f.readLine().trimmed().startsWith("stall:"))
            ++stalls;
    }
    return stalls;
}

QString titleDataDir(const QString& runnerData, const QString& titleId)
{
    if (runnerData.isEmpty() || titleId.isEmpty())
        return {};
    const QDir data(runnerData);
    for (const QString& name : data.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (name.compare(titleId, Qt::CaseInsensitive) == 0)
            return QDir::cleanPath(data.filePath(name));
    }
    return {};
}

CrashReport crashes(const QString& titleDataDir)
{
    CrashReport r;
    if (titleDataDir.isEmpty())
        return r;
    const QDir dir(titleDataDir);
    QFile log(dir.filePath(QStringLiteral("crashes.log")));
    if (log.open(QIODevice::ReadOnly)) {
        r.lastLogged = QFileInfo(log).lastModified();
        QHash<QString, int> counts;
        QStringList order;
        while (!log.atEnd()) {
            const QString line = QString::fromUtf8(log.readLine()).trimmed();
            if (!line.startsWith(QLatin1String("larp: ")))
                continue;
            const QString summary = line.mid(6);
            ++r.total;
            if (!counts.contains(summary))
                order << summary;
            ++counts[summary];
        }
        for (const QString& s : std::as_const(order))
            r.kinds << CrashKind{s, counts.value(s)};
        std::stable_sort(r.kinds.begin(), r.kinds.end(), [](const CrashKind& a, const CrashKind& b) { return a.count > b.count; });
    }
    const QDir temp(dir.filePath(QStringLiteral("temp")));
    static const QRegularExpression stamp(QStringLiteral("-(\\d{8}-\\d{6})-\\d+\\.crash\\.log$"));
    for (const QFileInfo& f : temp.entryInfoList({QStringLiteral("*.crash.log")}, QDir::Files)) {
        GameLog g{f.absoluteFilePath(), f.lastModified(), {}};
        if (const auto m = stamp.match(f.fileName()); m.hasMatch()) {
            const QDateTime at = QDateTime::fromString(m.captured(1), QStringLiteral("yyyyMMdd-HHmmss"));
            if (at.isValid())
                g.at = at;
        }
        QFile text(f.absoluteFilePath());
        if (text.open(QIODevice::ReadOnly)) {
            for (int i = 0; i < 40 && !text.atEnd(); ++i) {
                const QString line = QString::fromUtf8(text.readLine()).trimmed();
                if (line.startsWith(QLatin1String("Game Running Time:"))) {
                    g.runningTime = line.mid(18).trimmed();
                    break;
                }
            }
        }
        r.gameLogs << g;
    }
    std::sort(r.gameLogs.begin(), r.gameLogs.end(), [](const GameLog& a, const GameLog& b) { return a.at > b.at; });
    for (const QFileInfo& f : temp.entryInfoList({QStringLiteral("*.dmp")}, QDir::Files)) {
        r.dumps << Dump{f.absoluteFilePath(), f.size(), f.lastModified()};
        r.dumpBytes += f.size();
    }
    std::sort(r.dumps.begin(), r.dumps.end(), [](const Dump& a, const Dump& b) { return a.modified > b.modified; });
    return r;
}

bool deleteOldDumps(const QString& titleDataDir, int keep, qint64* freed, QString* error)
{
    if (freed)
        *freed = 0;
    const CrashReport r = crashes(titleDataDir);
    QStringList stuck;
    for (qsizetype i = std::max(0, keep); i < r.dumps.size(); ++i) {
        const Dump& d = r.dumps.at(i);
        // only a dump in the title's temp folder
        if (QFileInfo(d.path).absolutePath() != QFileInfo(QDir(titleDataDir).filePath(QStringLiteral("temp"))).absoluteFilePath())
            continue;
        // to the Recycle Bin, never deleted outright: the player can still take one back
        if (QFile::moveToTrash(d.path)) {
            if (freed)
                *freed += d.bytes;
        } else {
            stuck << QDir::toNativeSeparators(d.path);
        }
    }
    if (!stuck.isEmpty()) {
        if (error)
            *error = XT("Could not move %1 to the Recycle Bin (the game may still have it open).").arg(stuck.join(QStringLiteral(", ")));
        return false;
    }
    return true;
}

}
