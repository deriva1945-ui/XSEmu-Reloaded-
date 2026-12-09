#pragma once

// XSEmu Reloaded, plan 5: the record of the settings Analyze my PC applied, in
// <launcher data>/tuning-log.json, and taking them back.
//
//   apply()      sets every accepted proposal (a game override, or a launcher setting) and records each
//                change with what it held before, under one batch. A setup step (larp's NVIDIA profile)
//                is recorded only: the page runs it through RunnerSetup, with Windows' prompt, first.
//   undo()       takes one change back, but only where the setting still holds what apply() wrote: a
//                choice the player made since is kept. A step answers NeedsStep: the page runs the
//                step's own undo and then calls markUndone().
//   dismiss()    "Don't propose this again", by the rule's id@revision, per game.
//
// The file is small (at most kMaxEntries changes) and written whole through QSaveFile. A file that
// does not parse is kept beside as tuning-log.json.bad and the log starts empty.

#include "TuningRules.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

class AppSettings;

namespace TuningLog {

constexpr int kMaxEntries = 300;

struct Entry {
    QString id;      // unique in the log
    QString batch;   // the Apply it came from
    QDateTime at;    // UTC
    QString titleId;
    QString rule;    // the rule's id@revision
    QString kind;    // "override", "app", "step" or "system" (plan 6: a change to Windows, such as a group)
    QString key;     // the game override key, the launcher setting or the setup step
    QString label, from, to; // in words, as the page showed them
    QVariant value;  // what apply() wrote (none for a step)
    bool hadBefore = false;
    QVariant before;
    bool undone = false;
};

enum class Result {
    Undone,        // put back as it was
    Kept,          // the player changed it since: left alone (the entry counts as undone)
    NeedsStep,     // a setup step: the caller undoes it, then markUndone()
    AlreadyUndone,
    Unknown,       // no such entry
};

class Log {
public:
    explicit Log(const QString& path);

    // Newest first.
    QList<Entry> entries(const QString& titleId) const;
    // Applies the proposals that change something (advice is skipped); returns the batch's id, empty
    // when nothing was recorded.
    QString apply(AppSettings& settings, const QString& titleId, const QList<TuningRules::Proposal>& proposals);
    Result undo(AppSettings& settings, const QString& entryId);
    // In the batch's order; a step answers NeedsStep like undo().
    QList<Result> undoBatch(AppSettings& settings, const QString& batch);
    void markUndone(const QString& entryId);
    // Plan 6: records a change made to Windows itself (kind "system"), already done by the caller; its undo
    // answers NeedsStep. Returns the entry's id.
    QString recordSystem(const QString& titleId, const QString& key, const QString& label, const QString& from, const QString& to);
    // The newest "system" entry for key that is not undone; empty id when none.
    Entry openSystem(const QString& key) const;

    QStringList dismissed(const QString& titleId) const;
    void dismiss(const QString& titleId, const QString& dismissKey);

    QString path() const { return m_path; }

private:
    void load();
    bool save() const;
    int indexOf(const QString& entryId) const;

    QString m_path;
    QList<Entry> m_entries; // oldest first
    QHash<QString, QStringList> m_dismissed;
};

// <launcher data>/tuning-log.json
QString defaultPath();

} // namespace TuningLog
