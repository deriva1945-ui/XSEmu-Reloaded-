#include "SessionLearning.h"

#include "AppSettings.h"
#include "Language.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace SessionLearning {

namespace {
constexpr quint32 kOutOfMemoryExit = 0xC0000409u; // the crash doctor's StackBuffer: wrong GPU or VRAM ran out
}

bool Session::bad() const
{
    if (quint32(exitCode) == kOutOfMemoryExit)
        return true;
    return minutes > 0 && double(stalls) / minutes >= kBadStallsPerMin;
}

bool Session::good() const
{
    return exitCode == 0 && minutes >= kGoodMinutes && double(stalls) / minutes < kGoodStallsPerMin;
}

QString historyFile(const QString& launcherData, const QString& titleId)
{
    return QDir(launcherData).filePath(QStringLiteral("sessions/%1.json").arg(titleId));
}

QList<Session> history(const QString& launcherData, const QString& titleId)
{
    QList<Session> out;
    QFile f(historyFile(launcherData, titleId));
    if (!f.open(QIODevice::ReadOnly))
        return out;
    for (const QJsonValue& v : QJsonDocument::fromJson(f.readAll()).array()) {
        const QJsonObject o = v.toObject();
        Session s;
        s.at = QDateTime::fromString(o.value(QLatin1String("at")).toString(), Qt::ISODate);
        s.minutes = o.value(QLatin1String("minutes")).toInt();
        s.stalls = o.value(QLatin1String("stalls")).toInt();
        s.exitCode = o.value(QLatin1String("exitCode")).toInt();
        s.level = o.value(QLatin1String("level")).toInt();
        out.append(s);
    }
    return out;
}

bool record(const QString& launcherData, const QString& titleId, const Session& session)
{
    QList<Session> all = history(launcherData, titleId);
    all.append(session);
    while (all.size() > kKeep)
        all.removeFirst();
    QJsonArray a;
    for (const Session& s : all)
        a.append(QJsonObject{{QStringLiteral("at"), s.at.toString(Qt::ISODate)},
                             {QStringLiteral("minutes"), s.minutes},
                             {QStringLiteral("stalls"), s.stalls},
                             {QStringLiteral("exitCode"), s.exitCode},
                             {QStringLiteral("level"), s.level}});
    const QString path = historyFile(launcherData, titleId);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && out.write(QJsonDocument(a).toJson(QJsonDocument::Compact)) >= 0 && out.commit();
}

QList<GameTuning::Change> changesFor(int level, const QString& runnerId)
{
    using GameTuning::Change;
    QList<Change> out;
    if (level >= 1)
        out << Change{QStringLiteral("keptMips"), QStringLiteral("1024")};
    if (level >= 2) {
        out.last().value = QStringLiteral("512");
        out << Change{QStringLiteral("option/%1/streamBudget").arg(runnerId), true};
    }
    if (level >= 3)
        out << Change{QStringLiteral("device_type"), QStringLiteral("lockhart")};
    return out;
}

int nextLevel(const QList<Session>& sessions, int current)
{
    if (sessions.isEmpty())
        return current;
    if (sessions.last().bad())
        return qMin(kLevels, current + 1);
    if (current == 0 || sessions.size() < kGoodRun)
        return current;
    // three good sessions in a row, all at this step
    for (qsizetype i = sessions.size() - kGoodRun; i < sessions.size(); ++i) {
        if (!sessions.at(i).good() || sessions.at(i).level != current)
            return current;
    }
    return current - 1;
}

int currentLevel(const AppSettings& settings, const QString& titleId)
{
    return settings.gameOverrides(titleId).value(QStringLiteral("tuning/adaptiveLevel")).toInt();
}

int learn(AppSettings& settings, const QString& launcherData, const QString& titleId, const QString& runnerId, Session session, bool* changed)
{
    const int now = currentLevel(settings, titleId);
    session.level = now;
    record(launcherData, titleId, session);
    const int next = nextLevel(history(launcherData, titleId), now);
    if (changed)
        *changed = next != now;
    if (next == now)
        return now;
    const QString source = QString::fromLatin1(kSource);
    GameTuning::undo(settings, titleId, source);
    if (next > 0)
        GameTuning::apply(settings, titleId, source, changesFor(next, runnerId));
    if (next > 0)
        settings.setGameOverride(titleId, QStringLiteral("tuning/adaptiveLevel"), next);
    else
        settings.clearGameOverride(titleId, QStringLiteral("tuning/adaptiveLevel"));
    return next;
}

double warmupSeconds(const QList<WarmupRun>& runs, const QString& runnerId)
{
    QList<double> rates;
    qint64 most = 0;
    for (const WarmupRun& r : runs) {
        if (r.runnerId != runnerId || r.tookS < 5 || r.done <= 0)
            continue;
        rates << double(r.done) / r.tookS;
        most = qMax(most, qMax(r.total, r.done));
    }
    if (rates.isEmpty() || most <= 0)
        return -1;
    std::sort(rates.begin(), rates.end());
    const double median = rates.size() % 2 ? rates.at(rates.size() / 2) : (rates.at(rates.size() / 2 - 1) + rates.at(rates.size() / 2)) / 2;
    return median > 0 ? double(most) / median : -1;
}

QString durationText(double seconds)
{
    if (seconds < 0)
        return {};
    if (seconds < 90)
        return XT("about a minute");
    const int minutes = int(std::lround(seconds / 60));
    if (minutes < 90)
        return XT("about %1 minutes").arg(minutes);
    return XT("about %1 hours").arg(QString::number(seconds / 3600, 'f', 1));
}

}
