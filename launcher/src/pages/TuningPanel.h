#pragma once

// XSEmu Reloaded, plan 5: "Reloaded has analyzed your PC", inside Analyze my PC's dialog.
//
// One line per proposal (TuningRules::propose) with a switch; the recommended ones start on. The
// presets Stable, Balanced and Maximum quality switch on the lines of that preset; "Show all" also
// lists the proposals no preset holds. "Apply selected" sets them through TuningLog (a setup step
// runs first through RunnerSetup, with Windows' prompt, and is recorded only when it worked), "Not now"
// closes the list, and each line has "Don't propose this again". Below, this game's changes with
// "Put back" per change and per batch. Nothing is applied without the player's click.

#include "core/Runner.h"
#include "core/TuningLog.h"
#include "core/TuningRules.h"

#include <QHash>
#include <QWidget>
#include <functional>

class AppSettings;
class RunnerSetup;
class QVBoxLayout;
class Toggle;

class TuningPanel : public QWidget {
    Q_OBJECT
public:
    // `inputs` is asked again at each refresh (after an apply, an undo or a dismiss).
    TuningPanel(AppSettings& settings, RunnerSetup& setup, TuningLog::Log& log, const QString& titleId,
                std::function<TuningRules::Inputs()> inputs, QWidget* parent = nullptr);

    void refresh();
    // "stable", "balanced", "quality"; empty: the recommended ones
    void choosePreset(const QString& preset);
    void setShowAll(bool on);
    void applySelected();

    QList<TuningRules::Proposal> proposals() const { return m_proposals; }
    QStringList selected() const; // rule ids switched on

signals:
    void changed(); // something was applied, put back or dismissed

private:
    void build();
    void addLog();
    void undoEntry(const TuningLog::Entry& e);
    const RunnerSpec::SetupStep* step(const QString& key) const;

    AppSettings& m_settings;
    RunnerSetup& m_setup;
    TuningLog::Log& m_log;
    QString m_titleId;
    std::function<TuningRules::Inputs()> m_inputs;
    const RunnerSpec* m_runner = nullptr;
    QList<TuningRules::Proposal> m_proposals;
    QHash<QString, bool> m_on; // rule id -> switched on
    QString m_preset;
    bool m_showAll = false;
    bool m_later = false;
    QString m_status;
    QVBoxLayout* m_lay = nullptr;
};
