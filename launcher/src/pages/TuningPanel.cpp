#include "TuningPanel.h"

#include "core/AppSettings.h"
#include "core/Language.h"
#include "core/DeepDiagnosis.h"
#include "core/RunnerSetup.h"
#include "widgets/Button.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

#include <QHBoxLayout>
#include <QLocale>
#include <QCoreApplication>
#include <QPointer>
#include <QTimer>
#include <QVBoxLayout>

using TuningRules::Proposal;

namespace {

const QStringList kPresets{QString(), QStringLiteral("stable"), QStringLiteral("balanced"), QStringLiteral("quality")};

QString riskText(TuningRules::Risk r)
{
    switch (r) {
    case TuningRules::Risk::Low: return XT("Low risk");
    case TuningRules::Risk::Medium: return XT("Medium risk");
    case TuningRules::Risk::High: return XT("High risk");
    }
    return {};
}

void clear(QLayout* lay)
{
    while (QLayoutItem* item = lay->takeAt(0)) {
        if (QWidget* w = item->widget())
            w->deleteLater();
        else if (QLayout* l = item->layout())
            clear(l);
        delete item;
    }
}

} // namespace

TuningPanel::TuningPanel(AppSettings& settings, RunnerSetup& setup, TuningLog::Log& log, const QString& titleId,
                         std::function<TuningRules::Inputs()> inputs, QWidget* parent)
    : QWidget(parent)
    , m_settings(settings)
    , m_setup(setup)
    , m_log(log)
    , m_titleId(titleId)
    , m_inputs(std::move(inputs))
{
    setObjectName(QStringLiteral("tuningPanel"));
    m_lay = new QVBoxLayout(this);
    m_lay->setContentsMargins(0, 0, 0, 0);
    m_lay->setSpacing(8);
    refresh();
}

void TuningPanel::refresh()
{
    const TuningRules::Inputs in = m_inputs();
    m_runner = in.runner;
    m_proposals = TuningRules::propose(TuningRules::builtIn(), in, m_log.dismissed(m_titleId));
    QHash<QString, bool> on;
    for (const Proposal& p : m_proposals) {
        if (p.advice())
            continue;
        const bool want = m_preset.isEmpty() ? p.rule.recommended : p.inPreset(m_preset);
        on.insert(p.rule.id, m_on.contains(p.rule.id) ? m_on.value(p.rule.id) : want);
    }
    m_on = on;
    build();
}

void TuningPanel::choosePreset(const QString& preset)
{
    m_preset = preset;
    for (const Proposal& p : m_proposals)
        if (!p.advice())
            m_on.insert(p.rule.id, preset.isEmpty() ? p.rule.recommended : p.inPreset(preset));
    build();
}

void TuningPanel::setShowAll(bool on)
{
    m_showAll = on;
    build();
}

QStringList TuningPanel::selected() const
{
    QStringList out;
    for (const Proposal& p : m_proposals)
        if (!p.advice() && m_on.value(p.rule.id))
            out << p.rule.id;
    return out;
}

const RunnerSpec::SetupStep* TuningPanel::step(const QString& key) const
{
    if (!m_runner)
        return nullptr;
    for (const RunnerSpec::SetupStep& s : m_runner->setup)
        if (s.key == key)
            return &s;
    return nullptr;
}

void TuningPanel::build()
{
    clear(m_lay);

    if (!m_status.isEmpty()) {
        auto* status = new Label(m_status, Label::Style::Caption, Theme::Role::Text2);
        status->setObjectName(QStringLiteral("tuningStatus"));
        status->setWordWrap(true);
        m_lay->addWidget(status);
    }

    QList<Proposal> changes, advice;
    for (const Proposal& p : m_proposals)
        (p.advice() ? advice : changes) << p;

    if (!m_later) {
        auto* title = new Label(XT("Reloaded has analyzed your PC"), Label::Style::Title, Theme::Role::Text);
        m_lay->addWidget(title);
        if (changes.isEmpty()) {
            auto* none = new Label(XT("Nothing to change for this game: its settings already suit this PC."), Label::Style::Small, Theme::Role::Text3);
            none->setObjectName(QStringLiteral("tuningNone"));
            none->setWordWrap(true);
            m_lay->addWidget(none);
        } else {
            auto* presets = new SegmentedControl({XT("Recommended"), XT("Stable"), XT("Balanced"), XT("Maximum quality")});
            presets->setObjectName(QStringLiteral("tuningPresets"));
            presets->setCurrentIndex(std::max(0, int(kPresets.indexOf(m_preset))));
            connect(presets, &SegmentedControl::currentChanged, this, [this](int i) {
                const QString preset = kPresets.value(i);
                QTimer::singleShot(0, this, [this, preset] { choosePreset(preset); });
            });
            m_lay->addWidget(presets);

            int hidden = 0;
            for (const Proposal& p : changes) {
                const bool listed = m_showAll || p.rule.recommended || !p.rule.presets.isEmpty() || m_on.value(p.rule.id);
                if (!listed) {
                    ++hidden;
                    continue;
                }
                auto* line = new QWidget;
                auto* h = new QHBoxLayout(line);
                h->setContentsMargins(0, 0, 0, 0);
                h->setSpacing(10);
                auto* pick = new Toggle;
                pick->setObjectName(QStringLiteral("tuningPick:") + p.rule.id);
                pick->setChecked(m_on.value(p.rule.id));
                pick->setAccessibleName(p.label);
                const QString id = p.rule.id;
                connect(pick, &Toggle::toggled, this, [this, id](bool v) { m_on.insert(id, v); });
                h->addWidget(pick, 0, Qt::AlignTop);
                auto* text = new QVBoxLayout;
                text->setSpacing(2);
                const QString change = p.from.isEmpty() && p.to.isEmpty() ? p.label : XT("%1: %2 → %3").arg(p.label, p.from, p.to);
                text->addWidget(new Label(change, Label::Style::SmallMedium, Theme::Role::Text));
                const QString meta = QStringLiteral("%1 · %2").arg(riskText(p.rule.risk), p.rule.sure ? XT("Sure") : XT("Likely"));
                auto* why = new Label(p.why + QStringLiteral("\n") + meta, Label::Style::Caption, Theme::Role::Text3);
                why->setWordWrap(true);
                why->setToolTip(XT("Source: %1").arg(p.rule.source));
                text->addWidget(why);
                h->addLayout(text, 1);
                auto* dismiss = new Button(XT("Don't propose this again"), Button::Variant::Link, Button::Size::Tiny);
                dismiss->setObjectName(QStringLiteral("tuningDismiss:") + p.rule.id);
                const QString key = p.rule.dismissKey();
                connect(dismiss, &Button::clicked, this, [this, key] {
                    m_log.dismiss(m_titleId, key);
                    QTimer::singleShot(0, this, [this] {
                        refresh();
                        emit changed();
                    });
                });
                h->addWidget(dismiss, 0, Qt::AlignTop);
                m_lay->addWidget(line);
            }

            auto* buttons = new QHBoxLayout;
            buttons->setSpacing(8);
            auto* apply = new Button(XT("Apply selected"), Button::Variant::Primary, Button::Size::Small);
            apply->setObjectName(QStringLiteral("tuningApply"));
            connect(apply, &Button::clicked, this, [this] { QTimer::singleShot(0, this, &TuningPanel::applySelected); });
            buttons->addWidget(apply);
            auto* later = new Button(XT("Not now"), Button::Variant::Secondary, Button::Size::Small);
            later->setObjectName(QStringLiteral("tuningLater"));
            connect(later, &Button::clicked, this, [this] {
                m_later = true;
                QTimer::singleShot(0, this, &TuningPanel::build);
            });
            buttons->addWidget(later);
            buttons->addStretch(1);
            if (hidden || m_showAll) {
                auto* all = new Button(m_showAll ? XT("Show fewer") : XT("Show all (%1 more)").arg(hidden), Button::Variant::Link, Button::Size::Tiny);
                all->setObjectName(QStringLiteral("tuningShowAll"));
                connect(all, &Button::clicked, this, [this] { QTimer::singleShot(0, this, [this] { setShowAll(!m_showAll); }); });
                buttons->addWidget(all);
            }
            m_lay->addLayout(buttons);
        }

        if (!advice.isEmpty()) {
            m_lay->addWidget(new Label(XT("Also worth knowing"), Label::Style::SmallStrong, Theme::Role::Text2));
            for (const Proposal& p : advice) {
                auto* a = new Label(p.label + QStringLiteral(": ") + p.why, Label::Style::Caption, Theme::Role::Text3);
                a->setObjectName(QStringLiteral("tuningAdvice:") + p.rule.id);
                a->setWordWrap(true);
                a->setToolTip(XT("Source: %1").arg(p.rule.source));
                m_lay->addWidget(a);
            }
        }
    }

    addLog();
}

void TuningPanel::addLog()
{
    const QList<TuningLog::Entry> entries = m_log.entries(m_titleId);
    if (entries.isEmpty())
        return;
    m_lay->addWidget(new Label(XT("Changes Reloaded made to this game"), Label::Style::SmallStrong, Theme::Role::Text2));
    QString batch;
    for (const TuningLog::Entry& e : entries) {
        if (e.batch != batch) {
            batch = e.batch;
            bool open = false;
            for (const TuningLog::Entry& o : entries)
                open = open || (o.batch == batch && !o.undone);
            auto* head = new QHBoxLayout;
            head->addWidget(new Label(QLocale().toString(e.at.toLocalTime(), QLocale::ShortFormat), Label::Style::Caption, Theme::Role::Text3));
            head->addStretch(1);
            if (open) {
                auto* all = new Button(XT("Put all back"), Button::Variant::Link, Button::Size::Tiny);
                all->setObjectName(QStringLiteral("tuningUndoBatch:") + batch);
                const QString b = batch;
                connect(all, &Button::clicked, this, [this, b] {
                    QTimer::singleShot(0, this, [this, b] {
                        for (const TuningLog::Entry& x : m_log.entries(m_titleId))
                            if (x.batch == b && !x.undone)
                                undoEntry(x);
                    });
                });
                head->addWidget(all);
            }
            m_lay->addLayout(head);
        }
        auto* row = new QHBoxLayout;
        const QString what = e.from.isEmpty() && e.to.isEmpty() ? e.label : XT("%1: %2 → %3").arg(e.label, e.from, e.to);
        row->addWidget(new Label(what, Label::Style::Small, e.undone ? Theme::Role::Text3 : Theme::Role::Text), 1);
        if (e.undone) {
            row->addWidget(new Label(XT("Put back"), Label::Style::Caption, Theme::Role::Text3));
        } else {
            auto* undo = new Button(XT("Put back as it was"), Button::Variant::Link, Button::Size::Tiny);
            undo->setObjectName(QStringLiteral("tuningUndo:") + e.id);
            connect(undo, &Button::clicked, this, [this, e] { QTimer::singleShot(0, this, [this, e] { undoEntry(e); }); });
            row->addWidget(undo);
        }
        m_lay->addLayout(row);
    }
}

void TuningPanel::undoEntry(const TuningLog::Entry& e)
{
    const TuningLog::Result r = m_log.undo(m_settings, e.id);
    if (r == TuningLog::Result::NeedsStep && e.kind == QLatin1String("system") && e.key == QLatin1String(DeepDiagnosis::kPerfLogEntryKey)) {
        // XSEmu Reloaded, plan 6: out of Windows' Performance Log Users again, through Windows' prompt
        QPointer<TuningPanel> self(this);
        const QString label = e.label;
        m_status = XT("Removing %1… Windows may ask for permission.").arg(label);
        build();
        DeepDiagnosis::leavePerfLog(m_setup.elevator(), QCoreApplication::applicationFilePath(), m_log, e.id, this, [self, label](bool ok, const QString& error) {
            if (!self)
                return;
            self->m_status = ok ? QString() : XT("%1 was not removed: %2").arg(label, error);
            self->refresh();
            emit self->changed();
        });
        return;
    }
    if (r == TuningLog::Result::NeedsStep) {
        const RunnerSpec::SetupStep* s = step(e.key);
        if (!s || !s->undo || !m_runner) {
            m_status = XT("%1 can be removed from the Runners page.").arg(e.label);
            build();
            return;
        }
        QPointer<TuningPanel> self(this);
        TuningLog::Log* log = &m_log;
        const QString id = e.id;
        const QString label = e.label;
        m_status = XT("Removing %1… Windows may ask for permission.").arg(label);
        build();
        const bool started = m_setup.run(*m_runner, *s, RunnerSetup::Mode::Undo, true, [self, log, id, label](const RunnerSetup::Result& res) {
            const bool ok = res.outcome == RunnerSetup::Outcome::Done || res.outcome == RunnerSetup::Outcome::NotApplicable;
            if (ok)
                log->markUndone(id);
            if (self) {
                self->m_status = ok ? QString() : XT("%1 was not removed: %2").arg(label, res.line);
                self->refresh();
                emit self->changed();
            }
        });
        if (!started) {
            m_status = XT("%1 is busy with another step; try again in a moment.").arg(m_runner->name);
            build();
        }
        return;
    }
    if (r == TuningLog::Result::Kept)
        m_status = XT("%1 was left as you set it since.").arg(e.label);
    refresh();
    emit changed();
}

void TuningPanel::applySelected()
{
    QList<Proposal> now, steps;
    for (const Proposal& p : m_proposals) {
        if (p.advice() || !m_on.value(p.rule.id))
            continue;
        (p.stepKey.isEmpty() ? now : steps) << p;
    }
    m_status.clear();
    if (!now.isEmpty())
        m_log.apply(m_settings, m_titleId, now);
    for (const Proposal& p : steps) {
        const RunnerSpec::SetupStep* s = step(p.stepKey);
        if (!s || !m_runner)
            continue;
        QPointer<TuningPanel> self(this);
        TuningLog::Log* log = &m_log;
        AppSettings* settings = &m_settings;
        const QString titleId = m_titleId;
        m_status = XT("Setting %1… Windows may ask for permission.").arg(p.label);
        const bool started = m_setup.run(*m_runner, *s, RunnerSetup::Mode::Apply, true, [self, log, settings, titleId, p](const RunnerSetup::Result& res) {
            const bool ok = res.outcome == RunnerSetup::Outcome::Done;
            if (ok)
                log->apply(*settings, titleId, {p});
            if (self) {
                self->m_status = ok ? QString() : XT("%1 was not set: %2").arg(p.label, res.line);
                self->refresh();
                emit self->changed();
            }
        });
        if (!started)
            m_status = XT("%1 is busy with another step; try again in a moment.").arg(m_runner->name);
    }
    m_on.clear();
    refresh();
    emit changed();
}
