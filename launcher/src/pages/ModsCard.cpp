#include "ModsCard.h"
#include "core/Language.h"

#include "app/Services.h"
#include "core/Format.h"
#include "core/ModDeploy.h"
#include "core/ModLibrary.h"
#include "core/ModMenu.h"
#include "core/Paths.h"
#include "widgets/Badge.h"
#include "widgets/Button.h"
#include "widgets/Icon.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

#include <QHBoxLayout>
#include <QHash>
#include <QVBoxLayout>

namespace {

Label* wrapped(const QString& text, Label::Style style, Theme::Role role)
{
    auto* label = new Label(text, style, role);
    label->setWordWrap(true);
    return label;
}

QString files(int n) { return n == 1 ? XT("1 file") : XT("%1 files").arg(n); }

}

ModsCard::ModsCard(Services& services, bool manage, QWidget* parent)
    : Shell(XT("Mods"), QStringLiteral("mods"), parent)
    , m_s(services)
    , m_manage(manage)
    , m_count(new Badge({}, Theme::Tone::Neutral, Badge::Kind::Chip))
{
    m_count->setObjectName(QStringLiteral("modsCount"));
    addHeaderWidget(m_count);
    setCard(true);
    setObjectName(QStringLiteral("modsCard"));
    setFooter(XT("A later mod wins a file two mods carry. The game's own folder is never changed."));
    connect(&m_s.settings, &AppSettings::changed, this, [this](const QString& key) {
        if (key == QLatin1String(AppSettings::Key::GameOverrides) || key == QLatin1String(AppSettings::Key::DefaultRunner))
            refresh();
    });
    // XSEmu Reloaded: the "takes effect at the next Play" line follows the game starting and ending
    connect(&m_s.emulator, &EmulatorController::stateChanged, this, &ModsCard::refreshLater);
}

// the rows are rebuilt once the click or switch that changed them has returned: rebuilding deletes
// the widget whose signal is still running
void ModsCard::refreshLater()
{
    QMetaObject::invokeMethod(this, &ModsCard::refresh, Qt::QueuedConnection);
}

void ModsCard::setGame(const Game& game)
{
    m_game = game;
    refresh();
}

void ModsCard::refresh()
{
    QVBoxLayout* layout = body();
    while (QLayoutItem* item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    if (!m_game.isValid())
        return;
    const QString id = m_game.titleId();
    const ModLibrary lib(Paths::modsDir());
    const QList<ModSlot> order = lib.order(id);
    const ModDeploy::Plan plan = ModDeploy::plan(lib, id);
    bool first = true;
    const auto add = [&](QWidget* w) {
        if (!std::exchange(first, false))
            layout->addWidget(Panel::rule());
        layout->addWidget(w);
    };

    const RunnerSpec* runner = m_s.emulator.runnerFor(m_game);
    const bool loads = runner && runner->mods.loadsMods();
    const QString without = runner && !loads && !plan.mods.isEmpty() ? XT(" The game plays without them.") : QString();
    auto* how = wrapped(runner ? QStringLiteral("%1: %2%3").arg(runner->name, ModDeploy::describe(*runner), without)
                               : XT("Pick a runner for this game to play its mods."),
                        Label::Style::Small, runner && !loads && !plan.mods.isEmpty() ? Theme::Role::Warning : Theme::Role::Text2);
    how->setObjectName(QStringLiteral("modsHow"));
    how->setContentsMargins(22, 12, 22, 12);
    add(how);
    // XSEmu Reloaded: a change while the game plays touches nothing of the run; it is for the next Play
    if (m_s.emulator.isActive() && m_s.emulator.game().titleId() == id) {
        auto* playing = wrapped(XT("The game is playing: what you change here takes effect at the next Play. The files in place for this run stay until it ends."),
                                Label::Style::Small, Theme::Role::Warning);
        playing->setObjectName(QStringLiteral("modsWhilePlaying"));
        playing->setContentsMargins(22, 12, 22, 12);
        add(playing);
    }
    // XSEmu Reloaded: larp's own loader against these mods (name clashes, the global folder, winmm.dll
    // with the MFG unlocker, ViceHook plugins on an older larp); warnings only
    if (runner && ModDeploy::isLarp(*runner)) {
        ModDeploy::LarpLoader loader;
        const RunnerManager::Status st = m_s.runners.status(runner->id);
        loader.program = st.executable;
        loader.version = st.installedVersion;
        const QHash<QString, bool> choices = m_s.settings.runnerOptions(runner->id, id);
        for (const RunnerSpec::Option& option : runner->options) {
            if (option.key == QLatin1String("mfgUnlocker"))
                loader.mfgUnlocker = RunnerSpec::optionOn(option, choices);
        }
        loader.localAppData = qEnvironmentVariable("LOCALAPPDATA");
        const QStringList warnings = ModDeploy::loaderWarnings(*runner, plan, loader);
        if (!warnings.isEmpty()) {
            auto* warn = wrapped(warnings.join(QLatin1Char('\n')), Label::Style::Small, Theme::Role::Warning);
            warn->setObjectName(QStringLiteral("modsLoaderWarnings"));
            warn->setContentsMargins(22, 12, 22, 12);
            add(warn);
        }
    }

    const qsizetype enabled = plan.mods.size();
    m_count->setText(order.isEmpty() ? XT("None") : XT("%1 of %2 on").arg(enabled).arg(order.size()));
    m_count->setTone(enabled > 0 ? Theme::Tone::Success : Theme::Tone::Neutral);

    if (order.isEmpty()) {
        auto* empty = wrapped(m_manage ? XT("No mods for this game yet. Add one from a .zip or a folder.")
                                       : XT("No mods for this game yet. Add one on the Mods page."),
                              Label::Style::Small, Theme::Role::Text3);
        empty->setObjectName(QStringLiteral("modsEmpty"));
        empty->setContentsMargins(22, 12, 22, 12);
        add(empty);
        return;
    }

    // what each enabled mod wins and loses to the others
    QHash<QString, int> wins;
    QHash<QString, QStringList> losesTo;
    QHash<QString, int> lost;
    for (const ModDeploy::Conflict& c : plan.conflicts) {
        const QString winner = c.mods.last();
        for (const QString& m : c.mods.mid(0, c.mods.size() - 1)) {
            ++wins[winner];
            ++lost[m];
            if (!losesTo[m].contains(winner))
                losesTo[m] << winner;
        }
    }
    QHash<QString, QString> names;
    for (const ModSlot& slot : order) {
        if (const auto m = lib.mod(slot.id))
            names.insert(slot.id, m->name);
    }

    for (qsizetype i = 0; i < order.size(); ++i) {
        const ModSlot slot = order.at(i);
        const auto mod = lib.mod(slot.id);
        if (!mod)
            continue;
        auto* row = new QWidget;
        row->setObjectName(QStringLiteral("mod-") + mod->id);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(22, 10, 22, 10);
        h->setSpacing(12);
        auto* icon = new IconView(mod->plugin ? QStringLiteral("chip") : QStringLiteral("mods"), slot.enabled ? Theme::Role::Text2 : Theme::Role::Text3, 18);
        icon->setFixedSize(18, 18);
        h->addWidget(icon, 0, Qt::AlignTop);
        auto* text = new QVBoxLayout;
        text->setSpacing(2);
        auto* title = new QHBoxLayout;
        title->setSpacing(8);
        title->addWidget(new Label(QStringLiteral("%1. %2").arg(i + 1).arg(mod->name), Label::Style::SmallStrong, slot.enabled ? Theme::Role::Text : Theme::Role::Text3));
        if (!mod->version.isEmpty())
            title->addWidget(new Label(QStringLiteral("v") + mod->version, Label::Style::Caption, Theme::Role::Text3));
        if (mod->preinstalled) {
            auto* pre = new Badge(XT("Preinstalled"), Theme::Tone::Accent, Badge::Kind::Chip);
            pre->setObjectName(QStringLiteral("modPreinstalled-") + mod->id);
            pre->setToolTip(XT("Comes with the launcher. Each Play puts it beside larp's program, and closing the game takes it away."));
            title->addWidget(pre);
        } else if (mod->plugin) {
            title->addWidget(new Badge(XT("Plugin"), Theme::Tone::Neutral, Badge::Kind::Chip));
        }
        if (slot.enabled && lost.value(mod->id) > 0) {
            auto* conflict = new Badge(XT("Conflict"), Theme::Tone::Warning, Badge::Kind::Chip);
            conflict->setObjectName(QStringLiteral("modConflict-") + mod->id);
            title->addWidget(conflict);
        }
        title->addStretch(1);
        text->addLayout(title);
        QStringList line{files(int(mod->files.size())), Format::bytes(mod->bytes)};
        if (mod->preinstalled)
            line.prepend(XT("Mod menu, F4 in the game; larp and VODKA"));
        if (!slot.enabled) {
            line << XT("Off");
        } else {
            if (wins.value(mod->id) > 0)
                line << QStringLiteral("wins %1 over earlier mods").arg(files(wins.value(mod->id)));
            if (lost.value(mod->id) > 0) {
                QStringList to;
                for (const QString& w : losesTo.value(mod->id))
                    to << names.value(w, w);
                line << QStringLiteral("loses %1 to %2").arg(files(lost.value(mod->id)), to.join(QStringLiteral(", ")));
            }
        }
        auto* detail = wrapped(line.join(QStringLiteral("  ·  ")), Label::Style::Caption, Theme::Role::Text3);
        detail->setToolTip(mod->files.mid(0, 20).join(QLatin1Char('\n')) + (mod->files.size() > 20 ? QStringLiteral("\n…") : QString()));
        text->addWidget(detail);
        // the menu has not been tried with this game's runner (larp for Intel Arc): said beside its switch
        if (mod->preinstalled && runner && ModMenu::untestedOn(runner->id)) {
            auto* untested = wrapped(ModMenu::untestedNotice(runner->name), Label::Style::CaptionMedium, Theme::Role::Warning);
            untested->setObjectName(QStringLiteral("modUntested-") + mod->id);
            text->addWidget(untested);
            // XSEmu Reloaded: the switch alone does not take it there; the player's own yes for this runner
            // does (ModLibrary::menuAllowedWith), kept for the runner, off until given
            auto* yesRow = new QHBoxLayout;
            yesRow->setSpacing(8);
            auto* yes = new Toggle;
            yes->setObjectName(QStringLiteral("modUntestedYes-") + runner->id);
            yes->setChecked(ModLibrary(Paths::modsDir()).menuAllowedWith(runner->id));
            yes->setToolTip(XT("Without this, %1 plays without the mod menu and the run's log says why.").arg(runner->name));
            auto* yesText = new Label(XT("Use it with %1 too").arg(runner->name), Label::Style::Caption, Theme::Role::Text2);
            yesRow->addWidget(yes, 0, Qt::AlignVCenter);
            yesRow->addWidget(yesText, 0, Qt::AlignVCenter);
            yesRow->addStretch(1);
            text->addLayout(yesRow);
            const QString runnerId = runner->id;
            connect(yes, &Toggle::toggled, this, [this, id, runnerId](bool checked) {
                ModLibrary(Paths::modsDir()).setMenuAllowedWith(runnerId, checked);
                emit changed(id);
                refreshLater();
            });
        }
        h->addLayout(text, 1);

        auto* up = new Button({}, Button::Variant::Ghost, Button::Size::Tiny, QStringLiteral("chevron-up"));
        up->setToolTip(XT("Load earlier"));
        up->setObjectName(QStringLiteral("modUp-") + mod->id);
        up->setEnabled(i > 0);
        auto* down = new Button({}, Button::Variant::Ghost, Button::Size::Tiny, QStringLiteral("chevron-down"));
        down->setToolTip(XT("Load later (wins its files)"));
        down->setObjectName(QStringLiteral("modDown-") + mod->id);
        down->setEnabled(i + 1 < order.size());
        h->addWidget(up, 0, Qt::AlignVCenter);
        h->addWidget(down, 0, Qt::AlignVCenter);
        const QString modId = mod->id;
        connect(up, &Button::clicked, this, [this, id, modId, i] {
            ModLibrary(Paths::modsDir()).move(id, modId, int(i) - 1);
            emit changed(id);
            refreshLater();
        });
        connect(down, &Button::clicked, this, [this, id, modId, i] {
            ModLibrary(Paths::modsDir()).move(id, modId, int(i) + 1);
            emit changed(id);
            refreshLater();
        });
        if (m_manage && !mod->preinstalled) {
            auto* remove = new Button({}, Button::Variant::Ghost, Button::Size::Tiny, QStringLiteral("trash"));
            remove->setToolTip(XT("Remove from the library"));
            remove->setObjectName(QStringLiteral("modRemove-") + mod->id);
            h->addWidget(remove, 0, Qt::AlignVCenter);
            connect(remove, &Button::clicked, this, [this, id, modId] {
                ModLibrary(Paths::modsDir()).remove(modId);
                emit changed(id);
                refreshLater();
            });
        }
        auto* on = new Toggle;
        on->setObjectName(QStringLiteral("modEnabled-") + mod->id);
        on->setChecked(slot.enabled);
        on->setToolTip(slot.enabled ? XT("On for this game") : XT("Off for this game"));
        h->addSpacing(4);
        h->addWidget(on, 0, Qt::AlignVCenter);
        connect(on, &Toggle::toggled, this, [this, id, modId](bool checked) {
            ModLibrary(Paths::modsDir()).setEnabled(id, modId, checked);
            emit changed(id);
            refreshLater();
        });
        add(row);
    }
}
