#pragma once

// XSEmu Reloaded, plan 6: the deep diagnosis, for one session the player chose (the analyser's design,
// 7.6 and 8b). It is offered on Game details' "What happened" card after a crash whose cause the
// classifier is not sure of, or after stalls in two sessions in a row. Accepted, it arms the game's next
// Play (the override tuning/deepDiagnosis); that session then runs with
//   - LARP_D3D12_DRED=1, larp's detail of a lost graphics device,
//   - the video memory read every second instead of every 2 s, all of it kept (kVramKept),
//   - how the game's frames reach the screen (PresentWatch), when Windows lets the launcher read it,
// and its report gets a "deep" block. The end of the session disarms it, whatever ended it: one session.
// larp's LARP_LOG is not set: its values are not documented and a verbose log could cost frames.
//
// What it costs, said before: about 1 % of the CPU and a bigger report.
//
// Performance Log Users (PerfLogGroup): the first time the player accepts, and only when they are not in
// the group, the card also offers to add them (one Windows prompt, explained first). The change goes in
// the change log (TuningLog, kind "system") with its way back; declined, the diagnosis runs without the
// present measurement.

#include "PerfLogGroup.h"
#include "PresentWatch.h"
#include "RunnerSetup.h"
#include "TuningLog.h"

#include <QJsonObject>
#include <QList>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

class AppSettings;

namespace DeepDiagnosis {

constexpr const char* kArmedKey = "tuning/deepDiagnosis";             // game override: the next session is diagnosed
constexpr const char* kDeclinedKey = "tuning/deepDiagnosisDeclined";  // the report ("at") the player said Not now to
constexpr const char* kPerfLogEntryKey = "perfLogGroup";              // TuningLog's key for the group change
constexpr int kPollMs = 1000;     // the memory poll while diagnosing (2000 otherwise)
constexpr int kVramKept = 3600;   // an hour of samples at 1 s
constexpr int kStallsRepeated = 3; // stalls in a session that count as "stalls", two sessions in a row

enum class Offer { None, UnclearCrash, RepeatedStalls };

// Whether a session's report (and the one before it) calls for the offer.
Offer offerFor(const QJsonObject& report, const QJsonObject& previous);
// The offer to show now: offerFor, unless the game is armed already, or the player said Not now to this report.
Offer pending(const AppSettings& settings, const QString& titleId, const QJsonObject& report, const QJsonObject& previous);

bool armed(const AppSettings& settings, const QString& titleId);
void arm(AppSettings& settings, const QString& titleId);
void disarm(AppSettings& settings, const QString& titleId);
void decline(AppSettings& settings, const QString& titleId, const QJsonObject& report);

// The session's environment: LARP_D3D12_DRED=1 (over whatever the game's settings said).
void prepare(QProcessEnvironment& environment);

// What a diagnosed session measured, for the report's "deep" block.
struct Measured {
    PresentWatch::Start present = PresentWatch::Start::NotSupported;
    QString presentError;
    PresentWatch::Counts counts;
    QList<qint64> vramSamples; // every kPollMs, oldest first
    int pollMs = kPollMs;
};
QJsonObject block(const Measured& m);

// The "deep" block in words, one line each (the card and the bug report).
QStringList describe(const QJsonObject& deep, qint64 vramCardBytes);

// Whether the card offers Performance Log Users now: the player is not in it (membership No) and it was
// not offered before.
bool offerPermission(const AppSettings& settings, PerfLogGroup::Membership membership);
// Adds the player through the elevator (Windows' prompt) and, done, records it in the change log; done(ok,
// error) on context's thread. program is the launcher's own executable.
void joinPerfLog(RunnerSetup::Elevator& elevator, const QString& program, TuningLog::Log& log, const QString& titleId,
                 QObject* context, std::function<void(bool ok, const QString& error)> done);
// The change log's way back: takes the player out (Windows' prompt again) and marks the entry undone.
void leavePerfLog(RunnerSetup::Elevator& elevator, const QString& program, TuningLog::Log& log, const QString& entryId,
                  QObject* context, std::function<void(bool ok, const QString& error)> done);

// The texts the card shows.
QString offerText(Offer offer);
QString costText();
QString permissionText();

} // namespace DeepDiagnosis
