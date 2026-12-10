#pragma once

#include "core/EmulatorController.h"
#include "core/GameOverrides.h"
#include "core/GameTuning.h"
#include "core/Game.h"
#include "core/TuningLog.h"
#include "core/TuningRules.h"

#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QSpacerItem>
#include <QWidget>
#include <memory>

class ArtworkCard;
class Badge;
class Button;
class DetailsHero;
class InfoCard;
class Label;
class ModsCard;
class ElidedLabel;
class QScrollArea;
class RunProfileEditor;
class RunsWithSelector;
class SegmentedControl;
class StreamlineInstall;
class Services;
class Toggle;

// Game details (Game details page): the hero band with cover, title (or the game's logo) and play
// record; the action bar (Play / Warm up, shader state, Open folder, more); and five cards: the game's
// facts, the shader cache as far as the launcher can tell, the last run, its artwork (ArtworkCard),
// per-game overrides for what the game's runner takes (GameOverrides: the console, a runner's switches
// and choices, or the XSEmu Core's settings), and the game's own run profile when it has one.
// Reached from a cover tile; Back returns.
class GameDetailsPage : public QWidget {
    Q_OBJECT
public:
    explicit GameDetailsPage(Services& services, QWidget* parent = nullptr);
    void setGame(const Game& game);
    RunsWithSelector* runsWith() const { return m_runsWith; }
    Game game() const { return m_game; }

signals:
    void back();
    void playRequested(const Game& game);
    void warmupRequested(const Game& game);
    void manageRunners();
    void manageMods(const QString& titleId);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void refresh();
    void refreshOverrides();
    void refreshCrashes();
    void addSessionReport(const QJsonObject& report);
    void addDeepDiagnosis(const QJsonObject& report); // XSEmu Reloaded, plan 6
    void offerPerfLogGroup();
    QWidget* undoSessionButton(); // XSEmu Reloaded: a reversible session
    void addCrashDoctor(const GameTuning::Diagnosis& diag, const RunnerSpec& runner, bool applied);
    void addMemoryAssistant(const RunnerSpec* runner);
    void addLarpSyncNotice(const RunnerSpec* runner);
    void addStreamlineOffer(const RunnerSpec* runner); // XSEmu Reloaded: NVIDIA Streamline for larp
    void addPcScan(const RunnerSpec* runner); // XSEmu Reloaded, plan 4: "This PC" and Analyze my PC
    void openPcScan(bool asked);
    QString pcScanNote() const;
    // XSEmu Reloaded, plan 5: what TuningRules reads for this game, and the log of what it applied
    TuningRules::Inputs tuningInputs(const RunnerSpec* runner) const;
    TuningLog::Log& tuningLog();
    QString remedyText(const QList<GameTuning::Change>& changes) const;
    void chooseOverride(int index, const QVariant& value);
    void refreshRunProfile();
    void requestPlay();
    void addToSteam();
    void gameScripts();
    void reportProblem();
    void onStats();
    void onExit(const EmulatorController::ExitInfo& info);

    Services& m_s;
    Game m_game;
    QScrollArea* m_scroll = nullptr;
    DetailsHero* m_hero;
    Button* m_primary;
    Button* m_secondary;
    Badge* m_state;
    RunsWithSelector* m_runsWith;
    Button* m_openFolder;
    Button* m_more;
    InfoCard* m_gameCard;
    InfoCard* m_cacheCard;
    InfoCard* m_runCard;
    InfoCard* m_crashCard; // XSEmu Reloaded: a third-party runner's crash record for the game
    ArtworkCard* m_artCard;
    ModsCard* m_mods;
    InfoCard* m_overrides;
    Label* m_overridesNote;
    InfoCard* m_profileCard;
    Toggle* m_ownProfile;
    RunProfileEditor* m_profileEditor;
    Label* m_profileNote;
    QList<GameOverrides::Row> m_overrideRows; // the card's rows as last refreshed
    QList<QWidget*> m_overrideControls;       // each row's control (SegmentedControl, or QLineEdit for a number)
    QString m_overrideError;                  // the last choice the card could not store, said in its note
    Label* m_presetNote = nullptr;           // what the active quality preset sets
    Label* m_consoleNote = nullptr;          // why the console row is pinned, when the runner has one preset
    QWidget* m_bar = nullptr;
    QSpacerItem* m_gapAfterActions = nullptr;
    QSpacerItem* m_gapBeforeFolder = nullptr;
    int m_barStage = 0; // 0: every label; each step above trades a label for its icon
    void applyBarStage(int stage);
    Label* m_overrideCount = nullptr;
    Button* m_overrideReset = nullptr;
    QString m_runLog; // the log the Last run card links to; empty when none
    ElidedLabel* m_folderPath = nullptr; // the Game card's folder row

    // the run in flight, for the last-run record
    QString m_runId;
    double m_fpsSum = 0;
    int m_fpsSamples = 0;
    qint64 m_stalls = 0;
    quint64 m_lastSample = 0; // the stats sample already added to the sums
    double m_worstMs = 0;
    qint64 m_heldPeak = -1;
    qint64 m_freeMinMb = -1;

    Label* m_pcScanNote = nullptr; // the This PC row's note, rebuilt with the overrides card
    std::unique_ptr<TuningLog::Log> m_tuningLog;
    QString m_pcScanFor;           // the game the background scan was last checked for

    // XSEmu Reloaded: NVIDIA Streamline's download, which outlives the card's rows (Streamline.h)
    QPointer<StreamlineInstall> m_streamline;
    int m_streamlinePercent = 0;
    QString m_streamlineResult; // the last download's error, said in the row until the next try
    QSet<QString> m_streamlineDeclined; // games whose offer got "Not now" since the launcher started
};
