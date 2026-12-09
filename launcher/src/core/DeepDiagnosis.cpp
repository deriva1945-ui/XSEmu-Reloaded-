#include "core/DeepDiagnosis.h"

#include "core/AppSettings.h"
#include "core/Format.h"
#include "core/Language.h"

#include <QJsonArray>

namespace DeepDiagnosis {

namespace {

bool unclearCrash(const QJsonObject& r)
{
    const QString endedBy = r.value(QStringLiteral("endedBy")).toString();
    if (endedBy != QLatin1String("crash") && endedBy != QLatin1String("deviceRemoved"))
        return false;
    const QJsonObject d = r.value(QStringLiteral("diagnosis")).toObject();
    return !d.value(QStringLiteral("sure")).toBool();
}

int stalls(const QJsonObject& r)
{
    return r.isEmpty() ? -1 : r.value(QStringLiteral("stalls")).toInt(-1);
}

QString presentKey(PresentWatch::Start s)
{
    switch (s) {
    case PresentWatch::Start::Started: return QStringLiteral("measured");
    case PresentWatch::Start::NoPermission: return QStringLiteral("noPermission");
    case PresentWatch::Start::Failed: return QStringLiteral("failed");
    case PresentWatch::Start::NotSupported: break;
    }
    return QStringLiteral("notSupported");
}

} // namespace

Offer offerFor(const QJsonObject& report, const QJsonObject& previous)
{
    if (report.isEmpty() || !report.value(QStringLiteral("runner")).toString().startsWith(QLatin1String("larp")))
        return Offer::None;
    if (unclearCrash(report))
        return Offer::UnclearCrash;
    if (stalls(report) >= kStallsRepeated && stalls(previous) >= kStallsRepeated)
        return Offer::RepeatedStalls;
    return Offer::None;
}

Offer pending(const AppSettings& settings, const QString& titleId, const QJsonObject& report, const QJsonObject& previous)
{
    if (titleId.isEmpty() || armed(settings, titleId))
        return Offer::None;
    // a report that was itself a diagnosed session already has its detail
    if (report.contains(QStringLiteral("deep")))
        return Offer::None;
    const QString at = report.value(QStringLiteral("at")).toString();
    if (!at.isEmpty() && settings.gameOverrides(titleId).value(QString::fromLatin1(kDeclinedKey)).toString() == at)
        return Offer::None;
    return offerFor(report, previous);
}

bool armed(const AppSettings& settings, const QString& titleId)
{
    return !titleId.isEmpty() && settings.gameOverrides(titleId).value(QString::fromLatin1(kArmedKey)).toBool();
}

void arm(AppSettings& settings, const QString& titleId)
{
    if (!titleId.isEmpty())
        settings.setGameOverride(titleId, QString::fromLatin1(kArmedKey), true);
}

void disarm(AppSettings& settings, const QString& titleId)
{
    if (armed(settings, titleId))
        settings.clearGameOverride(titleId, QString::fromLatin1(kArmedKey));
}

void decline(AppSettings& settings, const QString& titleId, const QJsonObject& report)
{
    const QString at = report.value(QStringLiteral("at")).toString();
    if (!titleId.isEmpty() && !at.isEmpty())
        settings.setGameOverride(titleId, QString::fromLatin1(kDeclinedKey), at);
}

void prepare(QProcessEnvironment& environment)
{
    environment.insert(QStringLiteral("LARP_D3D12_DRED"), QStringLiteral("1"));
}

QJsonObject block(const Measured& m)
{
    QJsonArray vram;
    qint64 peak = -1;
    int peakAt = -1;
    for (int i = 0; i < m.vramSamples.size(); ++i) {
        const qint64 v = m.vramSamples.at(i);
        vram.append(double(v));
        if (v > peak) {
            peak = v;
            peakAt = i;
        }
    }
    QJsonObject present{{QStringLiteral("state"), presentKey(m.present)}};
    if (!m.presentError.isEmpty())
        present.insert(QStringLiteral("error"), m.presentError);
    if (m.present == PresentWatch::Start::Started) {
        const QJsonObject counts = PresentWatch::toJson(PresentWatch::classify(m.counts), m.counts);
        for (auto it = counts.begin(); it != counts.end(); ++it)
            present.insert(it.key(), it.value());
    }
    return QJsonObject{
        {QStringLiteral("version"), 1},
        {QStringLiteral("dred"), true},
        {QStringLiteral("present"), present},
        {QStringLiteral("vram"), QJsonObject{
             {QStringLiteral("everyMs"), m.pollMs},
             {QStringLiteral("samples"), vram},
             {QStringLiteral("peak"), double(peak)},
             {QStringLiteral("peakAtSeconds"), peakAt < 0 ? -1.0 : double(peakAt) * m.pollMs / 1000.0},
         }},
    };
}

QStringList describe(const QJsonObject& deep, qint64 vramCardBytes)
{
    QStringList out;
    if (deep.isEmpty())
        return out;
    const QJsonObject present = deep.value(QStringLiteral("present")).toObject();
    const QString state = present.value(QStringLiteral("state")).toString();
    if (state == QLatin1String("measured"))
        out << XT("Frames to the screen: %1").arg(PresentWatch::describe(PresentWatch::fromKey(present.value(QStringLiteral("mode")).toString())));
    else if (state == QLatin1String("noPermission"))
        out << XT("Frames to the screen: not measured (Windows did not let the launcher read them; see Performance Log Users).");
    else if (state == QLatin1String("failed"))
        out << XT("Frames to the screen: not measured (%1).").arg(present.value(QStringLiteral("error")).toString());
    const QJsonObject vram = deep.value(QStringLiteral("vram")).toObject();
    const qint64 peak = vram.value(QStringLiteral("peak")).toInteger(-1);
    if (peak > 0) {
        const QString when = Format::duration(qint64(vram.value(QStringLiteral("peakAtSeconds")).toDouble()));
        if (vramCardBytes > 0)
            out << XT("Video memory, read every second: peak %1 of %2 (%3%), %4 into the session.")
                       .arg(Format::bytes(peak), Format::bytes(vramCardBytes))
                       .arg(qRound(100.0 * double(peak) / double(vramCardBytes)))
                       .arg(when);
        else
            out << XT("Video memory, read every second: peak %1, %2 into the session.").arg(Format::bytes(peak), when);
    }
    if (deep.value(QStringLiteral("dred")).toBool())
        out << XT("larp's detail of a lost graphics card (DRED) was on: if the card was lost, larp's crash record says where.");
    return out;
}

bool offerPermission(const AppSettings& settings, PerfLogGroup::Membership membership)
{
    return membership == PerfLogGroup::Membership::No && !settings.perfLogOffered();
}

void joinPerfLog(RunnerSetup::Elevator& elevator, const QString& program, TuningLog::Log& log, const QString& titleId,
                 QObject* context, std::function<void(bool, const QString&)> done)
{
    TuningLog::Log* logp = &log;
    PerfLogGroup::change(elevator, program, true, PerfLogGroup::currentUserSid(), context,
                         [logp, titleId, done](bool ok, const QString& error) {
                             if (ok && logp->openSystem(QString::fromLatin1(kPerfLogEntryKey)).id.isEmpty())
                                 logp->recordSystem(titleId, QString::fromLatin1(kPerfLogEntryKey),
                                                    XT("Windows group %1").arg(PerfLogGroup::groupName()), XT("Not a member"), XT("Member"));
                             done(ok, error);
                         });
}

void leavePerfLog(RunnerSetup::Elevator& elevator, const QString& program, TuningLog::Log& log, const QString& entryId,
                  QObject* context, std::function<void(bool, const QString&)> done)
{
    TuningLog::Log* logp = &log;
    PerfLogGroup::change(elevator, program, false, PerfLogGroup::currentUserSid(), context,
                         [logp, entryId, done](bool ok, const QString& error) {
                             if (ok)
                                 logp->markUndone(entryId);
                             done(ok, error);
                         });
}

QString offerText(Offer offer)
{
    switch (offer) {
    case Offer::UnclearCrash:
        return XT("The cause of this crash is not clear. A deep diagnosis of the next session can tell more.");
    case Offer::RepeatedStalls:
        return XT("The game stalled in the last two sessions. A deep diagnosis of the next session can tell why.");
    case Offer::None:
        break;
    }
    return {};
}

QString costText()
{
    return XT("For one session only: larp records the detail of a lost graphics card, the video memory is read every "
              "second and, if Windows allows it, the launcher sees how the frames reach the screen. It costs about 1 % "
              "of the CPU and a bigger report, and turns itself off when the session ends.");
}

QString permissionText()
{
    return XT("To see how the frames reach the screen, Windows asks that your account be in its Performance Log Users "
              "group. Adding it takes one Windows permission prompt and it stays (it lets this Windows account read the "
              "system's performance data), and it works from your next sign-in. The change log keeps a way back that takes "
              "you out of the group. Without it, the diagnosis still runs, without that measurement.");
}

} // namespace DeepDiagnosis
