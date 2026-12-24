#include "RunnersPage.h"
#include "ControlsDialog.h"
#include "KnownIssuesDialog.h"
#include "core/Language.h"

#include "CustomRunnerDialog.h"
#include "FoundInstalls.h"
#include "XsemuImportDialog.h"
#include "PageScaffold.h"
#include "RunnerUi.h"
#include "app/Services.h"
#include "core/CustomRunner.h"
#include "core/CacheTools.h"
#include "core/Format.h"
#include "core/GameTuning.h"
#include "core/HardwareInfo.h"
#include "core/LaunchConfig.h"
#include "core/ModMenu.h"
#include "core/Paths.h"
#include "core/RunnerCatalog.h"
#include "core/RunnerUpdate.h"
#include "core/Toolchains.h"
#include "core/TranslatedMenu.h"
#include "settings/SettingsKit.h"
#include "widgets/Badge.h"
#include "widgets/FlowLayout.h"
#include "widgets/Button.h"
#include "widgets/Card.h"
#include "widgets/Dialog.h"
#include "widgets/Icon.h"
#include "widgets/InfoNote.h"
#include "widgets/Motion.h"
#include "widgets/PageHeader.h"
#include "widgets/PixelBar.h"
#include "widgets/Shell.h"
#include "widgets/Spinner.h"
#include "widgets/Text.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Toggle.h"
#include "widgets/CoverThumb.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QMouseEvent>
#include <QLocale>
#include <QApplication>
#include <QPointer>
#include <QThread>
#include <functional>
#include <memory>
#include <QUrl>
#include <algorithm>
#include <QGridLayout>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

namespace {

// The shut card's version with the page's square before it: filled, the copy on this PC; hollow, what
// Install gets.
class VersionLine : public Label {
public:
    VersionLine()
        : Label({}, Label::Style::Mono, Theme::Role::Text3)
    {
        setContentsMargins(14, 0, 0, 0);
    }
    void setInstalled(bool installed)
    {
        m_installed = installed;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Label::paintEvent(event);
        QPainter p(this);
        SettingsKit::paintMark(p, QPointF(4, height() / 2.0), m_installed);
    }

private:
    bool m_installed = false;
};

// One step row of an install: a glyph (done, working, waiting), the step name and what it is doing.
struct StepRow {
    QWidget* row;
    IconView* done;
    Spinner* spin;
    IconView* wait;
    Label* name;
    Label* detail;
};

StepRow makeStep(const QString& name)
{
    StepRow r;
    r.row = new QWidget;
    auto* h = new QHBoxLayout(r.row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);
    r.done = new IconView(QStringLiteral("check"), Theme::Role::Success, 14);
    r.spin = new Spinner(14);
    r.wait = new IconView(QStringLiteral("pending"), Theme::Role::Text3, 14);
    r.name = new Label(name, Label::Style::SmallMedium);
    r.name->setFixedWidth(170);
    r.detail = new Label({}, Label::Style::Small, Theme::Role::Text2);
    h->addWidget(r.done);
    h->addWidget(r.spin);
    h->addWidget(r.wait);
    h->addWidget(r.name);
    h->addWidget(r.detail, 1);
    return r;
}

// XSEmu Reloaded (decision 7): the runners whose cards are open. The player's choice once there is one;
// before that, the runners installed on this PC and the one recommended for its GPU.
QStringList openRunners(Services& s)
{
    if (s.settings.hasExpandedRunners())
        return s.settings.expandedRunners();
    using S = RunnerManager::State;
    QStringList ids;
    for (const RunnerSpec* r : s.runners.specs()) {
        const S state = s.runners.status(r->id).state;
        if (!r->shipsWithLauncher() && (state == S::Installed || state == S::UpdateAvailable || state == S::Installing))
            ids << r->id;
    }
    const QString recommended = RunnerUi::recommendation(s).runnerId;
    if (!recommended.isEmpty() && !ids.contains(recommended))
        ids << recommended;
    return ids;
}

// opens or shuts one card and stores every open one, so the list kept is the one on screen
void setRunnerOpen(Services& s, const QString& id, bool open)
{
    QStringList ids = openRunners(s);
    if (open && !ids.contains(id))
        ids << id;
    else if (!open)
        ids.removeAll(id);
    s.settings.setExpandedRunners(ids);
}

}

// A runner as a shell: its name, author and state chips in the strip; what it is, its options and
// its actions in the panel; the install steps under a hairline while it installs. Closed, the card is
// the strip alone, which then also carries the version and the main action, and a chip for what needs
// the player (a setup step that did not take, a build tool that is missing). A click on the strip or its
// chevron opens or closes it; which cards are open is kept in AppSettings::expandedRunners.
// A runner's emblem: the flat tile with initials of a game without art (CoverThumb), or the launcher's
// mark on a plain tile for its own runner.
class RunnerEmblem : public QWidget {
public:
    RunnerEmblem(const QString& name, bool brand)
        : m_name(name)
        , m_brand(brand ? new BrandMark(24, this) : nullptr)
    {
        setFixedSize(44, 44);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        if (m_brand)
            m_brand->move(10, 10);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }
    QSize sizeHint() const override { return {44, 44}; } // the strip counts it when it makes room for the name

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (!m_brand) {
            CoverThumb::paint(p, QRectF(rect()), {}, m_name, 4);
            return;
        }
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(Theme::color(Theme::Role::Sunken));
        p.drawRoundedRect(QRectF(rect()), 4, 4);
    }

private:
    QString m_name;
    BrandMark* m_brand;
};

class RunnerCard : public Shell {
public:
    std::function<void()> openMods; // the mod menu's Open Mods

    RunnerCard(Services& s, const RunnerSpec& spec)
        : Shell(spec.name)
        , m_s(s)
        , m_spec(spec) // a copy: the manager can erase the catalogue entry while this card is still alive
    {
        setObjectName(QStringLiteral("runner-") + spec.id);
        // the strip: the runner, who makes it and its state
        addHeaderLeading(new RunnerEmblem(spec.name, spec.shipsWithLauncher()));
        header()->setFixedHeight(64); // the mock-up's runner row: the emblem, the name, the chips
        m_chevron = new Button({}, Button::Variant::Ghost, Button::Size::Tiny, QStringLiteral("chevron-right"));
        m_chevron->setObjectName(QStringLiteral("runnerToggle-") + spec.id);
        m_chevron->setFocusPolicy(Qt::StrongFocus);
        addHeaderLeading(m_chevron);
        connect(m_chevron, &Button::clicked, this, [this] { setRunnerOpen(m_s, m_spec.id, !m_expanded); });
        header()->setCursor(Qt::PointingHandCursor);
        header()->installEventFilter(this);
        m_owner = new Label(RunnerUi::owner(spec), Label::Style::Small, Theme::Role::Text3);
        addHeaderAfterTitle(m_owner);
        m_attention = new Badge({}, Theme::Tone::Warning, Badge::Kind::Pill);
        m_attention->setObjectName(QStringLiteral("runnerAttention-") + spec.id);
        m_attention->setIcon(QStringLiteral("warning"));
        m_recommended = new Badge(XT("Recommended for your GPU"), Theme::Tone::Accent, Badge::Kind::Pill);
        m_recommended->setIcon(QStringLiteral("tick-circle-bold"));
        m_status = new Badge({}, Theme::Tone::Neutral, Badge::Kind::Chip);
        m_status->setObjectName(QStringLiteral("runnerStatus-") + spec.id);
        m_verify = new Badge({}, Theme::Tone::Neutral, Badge::Kind::Chip);
        m_verify->setObjectName(QStringLiteral("runnerUpdateVerify"));
        m_verify->setDotVisible(false);
        m_default = new Badge(XT("Main"), Theme::Tone::Accent, Badge::Kind::Outline);
        m_default->setDotVisible(false);
        addHeaderWidget(m_recommended);
        addHeaderWidget(m_default);
        addHeaderWidget(m_attention);
        addHeaderWidget(m_verify);
        addHeaderWidget(m_status);
        m_version = new VersionLine;
        m_version->setObjectName(QStringLiteral("runnerVersion-") + spec.id);
        addHeaderWidget(m_version);
        m_rowAction = new Button({}, Button::Variant::Secondary, Button::Size::Tiny);
        m_rowAction->setObjectName(QStringLiteral("rowAction-") + spec.id);
        addHeaderWidget(m_rowAction);

        // what it is and what it can do, with its actions on the right
        auto* top = new QWidget;
        auto* th = new QHBoxLayout(top);
        th->setContentsMargins(20, 18, 20, 18);
        th->setSpacing(24);
        auto* about = new QVBoxLayout;
        about->setSpacing(12);
        auto* summaryRow = new QWidget;
        auto* summaryLayout = new QHBoxLayout(summaryRow);
        summaryLayout->setContentsMargins(0, 0, 0, 0);
        summaryLayout->setSpacing(8);
        m_summary = new Label(spec.summary, Label::Style::Body, Theme::Role::Text);
        m_summary->setWordWrap(true);
        summaryLayout->addWidget(m_summary, 1);
        m_editSummary = new Button(XT("Edit description"), Button::Variant::Link, Button::Size::Tiny);
        m_editSummary->setObjectName(QStringLiteral("edit-") + spec.id);
        m_editSummary->setToolTip(XT("Change the line under %1's name. Only runners added from a local folder have an editable description.").arg(spec.name));
        m_editSummary->setVisible(spec.isLocal());
        summaryLayout->addWidget(m_editSummary, 0, Qt::AlignTop);
        about->addWidget(summaryRow);
        auto* capabilities = new FlowLayout(8, 6);
        if (Badge* b = RunnerUi::vendorBadge(spec))
            capabilities->addWidget(b);
        if (spec.pinsConsole()) {
            auto* console = new Badge(XT("%1 only").arg(LaunchConfig::consoleLabel(spec.consoleOnly)),
                                      Theme::Tone::Neutral, Badge::Kind::Outline);
            console->setObjectName(QStringLiteral("runnerConsole"));
            capabilities->addWidget(console);
        }
        m_precache = new Badge;
        m_precache->setObjectName(QStringLiteral("runnerPrecache"));
        capabilities->addWidget(m_precache);
        about->addLayout(capabilities);
        th->addLayout(about, 1);
        auto* right = new QVBoxLayout;
        right->setSpacing(8);
        m_versions = new Button(XT("Versions..."), Button::Variant::Link, Button::Size::Tiny, QStringLiteral("refresh"));
        m_versions->setObjectName(QStringLiteral("versions-") + spec.id);
        m_versions->setToolTip(XT("Install another release of %1, or an earlier one").arg(spec.name));
        right->addWidget(m_versions, 0, Qt::AlignRight);
        auto* actions = new QHBoxLayout;
        actions->setSpacing(8);
        actions->addStretch(1);
        m_makeDefault = new Button(XT("Set as main"), Button::Variant::Ghost, Button::Size::Small);
        m_makeDefault->setObjectName(QStringLiteral("default-") + spec.id);
        m_makeDefault->setToolTip(XT("The main runner goes first in the list and is the one Play uses for games without their own choice"));
        m_rollback = new Button(XT("Roll back"), Button::Variant::Ghost, Button::Size::Small, QStringLiteral("refresh"));
        m_rollback->setObjectName(QStringLiteral("rollback-") + spec.id);
        m_uninstall = new Button(XT("Uninstall"), Button::Variant::Ghost, Button::Size::Small);
        m_uninstall->setObjectName(QStringLiteral("uninstall-") + spec.id);
        m_locate = new Button(XT("Locate\u2026"), Button::Variant::Ghost, Button::Size::Small, QStringLiteral("folder"));
        m_locate->setObjectName(QStringLiteral("locate-") + spec.id);
        m_remove = new Button(XT("Remove"), Button::Variant::Ghost, Button::Size::Small, QStringLiteral("trash"));
        m_remove->setObjectName(QStringLiteral("remove-") + spec.id);
        m_rebuild = new Button(XT("Rebuild"), Button::Variant::Ghost, Button::Size::Small, QStringLiteral("refresh"));
        m_rebuild->setObjectName(QStringLiteral("rebuild-") + spec.id);
        m_rebuild->setToolTip(XT("Build %1 again from its pinned source, in place.").arg(spec.name));
        m_cancel = new Button(XT("Cancel"), Button::Variant::Secondary, Button::Size::Small);
        m_install = new Button(XT("Install"), Button::Variant::Primary, Button::Size::Small, QStringLiteral("download"));
        m_install->setObjectName(QStringLiteral("install-") + spec.id);
        for (Button* b : {m_makeDefault, m_rollback, m_uninstall, m_locate, m_remove, m_rebuild, m_cancel, m_install})
            actions->addWidget(b);
        right->addLayout(actions);
        m_detail = new Label({}, Label::Style::Caption, Theme::Role::Text3);
        m_detail->setAlignment(Qt::AlignRight);
        m_detail->setWordWrap(true);
        m_detail->setMaximumWidth(260);
        right->addWidget(m_detail, 0, Qt::AlignRight);
        m_note = new Label({}, Label::Style::Caption, Theme::Role::Danger);
        m_note->setObjectName(QStringLiteral("runnerNote-") + spec.id);
        m_note->setAlignment(Qt::AlignRight);
        m_note->setWordWrap(true);
        m_note->setMaximumWidth(260);
        m_note->hide();
        right->addWidget(m_note, 0, Qt::AlignRight);

        right->addStretch(1);
        th->addLayout(right);
        body()->addWidget(top);

        // why its build cannot run on this PC as it stands: a toolchain the launcher cannot supply
        m_blockedHolder = new QWidget;
        auto* bh = new QVBoxLayout(m_blockedHolder);
        bh->setContentsMargins(16, 0, 16, 16);
        m_blocked = new InfoNote({}, Theme::Tone::Warning, QStringLiteral("warning"));
        m_blocked->setObjectName(QStringLiteral("runnerBlocked-") + spec.id);
        bh->addWidget(m_blocked);
        m_blockedHolder->hide();
        body()->addWidget(m_blockedHolder);

        // where it comes from, how it is made and where it is kept, one labelled line each
        body()->addWidget(Panel::rule());
        auto* facts = new QWidget;
        auto* fg = new QGridLayout(facts);
        fg->setContentsMargins(20, 14, 20, 14);
        fg->setHorizontalSpacing(16);
        fg->setVerticalSpacing(10);
        fg->setColumnStretch(1, 1);
        const auto fact = [fg](const QString& name, QWidget* value) {
            const int r = fg->rowCount();
            auto* caption = new Label(name, Label::Style::Small, Theme::Role::Text3);
            caption->setMinimumWidth(72); // wider in the languages that need it: the column fits its longest
            fg->addWidget(caption, r, 0, Qt::AlignTop);
            fg->addWidget(value, r, 1);
            return caption;
        };
        // where it comes from ("From GitHub", "From Fluxer", "From Discord"), a link to its page there when it has one;
        // then, filled by refresh(), its repository, the pin, and the newest release when the check knows one
        auto* source = new QWidget;
        auto* sh = new QHBoxLayout(source);
        sh->setContentsMargins(0, 0, 0, 0);
        sh->setSpacing(12);
        if (!spec.isLocal() && !spec.fromLabel().isEmpty()) {
            QWidget* from = RunnerUi::sourceLink(spec, spec.fromLabel());
            from->setObjectName(QStringLiteral("runnerFrom-") + spec.id);
            sh->addWidget(from, 0, Qt::AlignVCenter);
        }
        m_repo = new Label({}, Label::Style::Mono, Theme::Role::Text2);
        m_repo->setObjectName(QStringLiteral("runnerSource-") + spec.id);
        m_repo->setWordWrap(true);
        sh->addWidget(m_repo, 1, Qt::AlignVCenter);
        fact(XT("Source"), source);
        // filled by refresh(): the mirror the installed copy came from, when its own forge did not serve it
        m_mirror = new Label({}, Label::Style::Mono, Theme::Role::Text2);
        m_mirror->setObjectName(QStringLiteral("runnerMirror-") + spec.id);
        m_mirror->setWordWrap(true);
        m_mirrorCaption = fact(XT("Mirror"), m_mirror);
        m_mirror->hide();
        m_mirrorCaption->hide();
        if (!spec.shipsWithLauncher()) {
            auto* made = new Label(RunnerUi::provenance(spec), Label::Style::Small, Theme::Role::Text2);
            made->setWordWrap(true);
            fact(XT("Build"), made);
        }
        // what its files come under: the runner's own licence and each third-party part, with where the
        // player stands with them; filled by refresh()
        if (!spec.terms.isEmpty()) {
            m_terms = new RunnerUi::TermsRow(m_s, spec);
            fact(XT("Terms"), m_terms);
        }
        if (!spec.shipsWithLauncher()) {
            auto* where = new QWidget;
            auto* wh = new QHBoxLayout(where);
            wh->setContentsMargins(0, 0, 0, 0);
            wh->setSpacing(12);
            m_path = new ElidedLabel(QDir::toNativeSeparators(spec.dataDir()), Label::Style::Mono, Theme::Role::Text2);
            wh->addWidget(m_path, 1);
            m_location = new Button(XT("Change..."), Button::Variant::Link, Button::Size::Tiny, QStringLiteral("folder"));
            m_location->setObjectName(QStringLiteral("location-") + spec.id);
            wh->addWidget(m_location);
            m_executable = new Button(XT("Open program folder"), Button::Variant::Link, Button::Size::Tiny, QStringLiteral("external"));
            wh->addWidget(m_executable);
            fact(XT("Kept in"), where);
        } else {
            m_location = new Button({}, Button::Variant::Link, Button::Size::Tiny);
            m_executable = new Button({}, Button::Variant::Link, Button::Size::Tiny);
            m_location->hide();
            m_executable->hide();
            m_location->setParent(facts);
            m_executable->setParent(facts);
        }
        body()->addWidget(facts);

        // what its author says the PC needs, then what to know before using it
        if (!spec.disclaimer.isEmpty()) {
            auto* holder = new QWidget;
            auto* hv = new QVBoxLayout(holder);
            hv->setContentsMargins(16, 0, 16, spec.note.isEmpty() ? 16 : 8);
            auto* disclaimer = new InfoNote(spec.disclaimer, Theme::Tone::Warning, QStringLiteral("warning"));
            disclaimer->setObjectName(QStringLiteral("disclaimer-") + spec.id);
            hv->addWidget(disclaimer);
            body()->addWidget(holder);
        }
        if (!spec.note.isEmpty()) {
            auto* holder = new QWidget;
            auto* hv = new QVBoxLayout(holder);
            hv->setContentsMargins(16, 0, 16, 16);
            hv->addWidget(new InfoNote(spec.note, Theme::Tone::Warning, QStringLiteral("warning")));
            body()->addWidget(holder);
        }

        // its own switches, one row each
        const QHash<QString, bool> choices = m_s.settings.runnerOptions(spec.id);
        for (const RunnerSpec::Option& option : spec.options) {
            if (TranslatedMenu::hides(spec.id, option.key))
                continue;
            body()->addWidget(Panel::rule());
            auto* row = new QWidget;
            auto* rh = new QHBoxLayout(row);
            rh->setContentsMargins(20, 14, 20, 14);
            rh->setSpacing(24);
            auto* text = new QVBoxLayout;
            text->setSpacing(3);
            text->addWidget(new Label(option.label, Label::Style::BodyMedium, Theme::Role::Text));
            auto* what = new Label(option.description, Label::Style::Small, Theme::Role::Text3);
            what->setWordWrap(true);
            text->addWidget(what);
            // XSEmu Reloaded: a switch that can close the game at its start says so under it
            if (const QString risk = GameTuning::riskyOptionWhy(spec.id, option.key); !risk.isEmpty()) {
                auto* warn = new Label(risk, Label::Style::Small, Theme::Role::Warning);
                warn->setObjectName(QStringLiteral("optionRisk-%1-%2").arg(spec.id, option.key));
                warn->setWordWrap(true);
                text->addWidget(warn);
            }
            // XSEmu Reloaded: the translated F10 menu is of one version; with another it changes nothing
            if (option.key == QLatin1String(TranslatedMenu::kOption)) {
                if (const QString why = TranslatedMenu::unavailable(spec.id, m_s.runners.status(spec.id).installedVersion); !why.isEmpty()) {
                    auto* only = new Label(why, Label::Style::Small, Theme::Role::Warning);
                    only->setObjectName(QStringLiteral("optionOnly-%1-%2").arg(spec.id, option.key));
                    only->setWordWrap(true);
                    text->addWidget(only);
                }
            }
            rh->addLayout(text, 1);
            auto* toggle = new Toggle;
            toggle->setObjectName(QStringLiteral("option-%1-%2").arg(spec.id, option.key));
            toggle->setChecked(RunnerSpec::optionOn(option, choices));
            toggle->setToolTip(option.description);
            connect(toggle, &Toggle::toggled, this, [this, key = option.key](bool on) { m_s.settings.setRunnerOption(m_spec.id, key, on); });
            rh->addWidget(toggle, 0, Qt::AlignVCenter);
            body()->addWidget(row);
        }
        if (!spec.options.isEmpty()) {
            auto* perGame = new Label(XT("Every game gets these switches as set here. A game's own Game settings, opened from its details page, can set them for that game alone."),
                                      Label::Style::Caption, Theme::Role::Text3);
            perGame->setWordWrap(true);
            perGame->setContentsMargins(20, 0, 20, 14);
            body()->addWidget(perGame);
        }

        // XSEmu Reloaded: the update channel, for a runner that publishes release candidates or pre-releases
        if (!spec.channels.isEmpty()) {
            body()->addWidget(Panel::rule());
            auto* row = new QWidget;
            row->setObjectName(QStringLiteral("channelRow-") + spec.id);
            auto* rh = new QHBoxLayout(row);
            rh->setContentsMargins(20, 14, 20, 14);
            rh->setSpacing(16);
            auto* text = new QVBoxLayout;
            text->setSpacing(2);
            text->addWidget(new Label(XT("Update channel"), Label::Style::BodyMedium, Theme::Role::Text));
            auto* what = new Label(XT("Which of %1's releases an update check offers. Every update must publish its SHA-256; the small update archive is used when there is one, else the full release.")
                                       .arg(spec.name),
                                   Label::Style::Small, Theme::Role::Text3);
            what->setWordWrap(true);
            text->addWidget(what);
            rh->addLayout(text, 1);
            QStringList labels{XT("Stable")};
            QStringList keys{QString()};
            for (const RunnerSpec::Channel& c : spec.channels) {
                labels << c.label;
                keys << c.key;
            }
            auto* channel = new SegmentedControl(labels);
            channel->setObjectName(QStringLiteral("channel-") + spec.id);
            channel->setCurrentIndex(qMax(0, int(keys.indexOf(m_s.settings.runnerChannel(spec.id)))));
            connect(channel, &SegmentedControl::currentChanged, this, [this, keys](int index) {
                if (index < 0 || index >= keys.size())
                    return;
                m_s.settings.setRunnerChannel(m_spec.id, keys.at(index));
                m_s.runners.checkForUpdates();
            });
            rh->addWidget(channel, 0, Qt::AlignVCenter);
            body()->addWidget(row);
        }

        // XSEmu Reloaded: larp's controls.ini editor, for a runner that has a controls file setting
        if (std::any_of(spec.settings.cbegin(), spec.settings.cend(), [](const RunnerSpec::Setting& st) { return st.key == QLatin1String("controlsFile"); })) {
            body()->addWidget(Panel::rule());
            auto* row = new QWidget;
            row->setObjectName(QStringLiteral("controlsRow-") + spec.id);
            auto* rh = new QHBoxLayout(row);
            rh->setContentsMargins(20, 14, 20, 14);
            rh->setSpacing(16);
            auto* text = new QVBoxLayout;
            text->setSpacing(2);
            text->addWidget(new Label(XT("Mouse and keyboard controls"), Label::Style::BodyMedium, Theme::Role::Text));
            auto* what = new Label(XT("Edit the keys in controls.ini, for all games or for one game alone. The file before each save is kept as controls.ini.bak."),
                                   Label::Style::Small, Theme::Role::Text3);
            what->setWordWrap(true);
            text->addWidget(what);
            rh->addLayout(text, 1);
            auto* edit = new Button(XT("Edit controls…"), Button::Variant::Secondary, Button::Size::Small);
            edit->setObjectName(QStringLiteral("editControls-") + spec.id);
            connect(edit, &Button::clicked, this, [this] {
                if (const RunnerSpec* sp = Runners::find(m_spec.id))
                    openControlsEditor(window(), m_s, *sp);
            });
            rh->addWidget(edit, 0, Qt::AlignVCenter);
            body()->addWidget(row);
        }

        // XSEmu Reloaded: the runner's open issues about this PC's graphics card, searched only on the click.
        // Hidden for a runner on its own forge (larp since v1.3.1): KnownIssues searches GitHub, where that repository is gone.
        if (spec.id.startsWith(QLatin1String("larp")) && !spec.repo.isEmpty() && spec.forge.isEmpty()) {
            body()->addWidget(Panel::rule());
            auto* row = new QWidget;
            row->setObjectName(QStringLiteral("knownIssuesRow-") + spec.id);
            auto* rh = new QHBoxLayout(row);
            rh->setContentsMargins(20, 14, 20, 14);
            rh->setSpacing(16);
            auto* text = new QVBoxLayout;
            text->setSpacing(2);
            text->addWidget(new Label(XT("Known problems for your graphics card"), Label::Style::BodyMedium, Theme::Role::Text));
            auto* what = new Label(XT("Searches %1's open issues on GitHub for your card's model. Nothing is sent until you press the button.").arg(spec.name),
                                   Label::Style::Small, Theme::Role::Text3);
            what->setWordWrap(true);
            text->addWidget(what);
            rh->addLayout(text, 1);
            auto* look = new Button(XT("Look for known problems"), Button::Variant::Secondary, Button::Size::Small);
            look->setObjectName(QStringLiteral("knownIssues-") + spec.id);
            connect(look, &Button::clicked, this, [this] {
                if (const RunnerSpec* sp = Runners::find(m_spec.id))
                    openKnownIssues(window(), m_s, *sp);
            });
            rh->addWidget(look, 0, Qt::AlignVCenter);
            body()->addWidget(row);
        }

        // what it needs set on this PC, each with its action, its undo and what it last answered here
        for (const RunnerSpec::SetupStep& step : spec.setup) {
            body()->addWidget(Panel::rule());
            auto* row = new QWidget;
            row->setObjectName(QStringLiteral("setupRow-%1-%2").arg(spec.id, step.key));
            auto* rh = new QHBoxLayout(row);
            rh->setContentsMargins(20, 14, 20, 14);
            rh->setSpacing(24);
            auto* text = new QVBoxLayout;
            text->setSpacing(3);
            text->addWidget(new Label(step.label, Label::Style::BodyMedium, Theme::Role::Text));
            auto* what = new Label(step.description, Label::Style::Small, Theme::Role::Text3);
            what->setWordWrap(true);
            text->addWidget(what);
            SetupRow r;
            r.key = step.key;
            r.status = new Label({}, Label::Style::SmallMedium, Theme::Role::Text2);
            r.status->setObjectName(QStringLiteral("setupStatus-%1-%2").arg(spec.id, step.key));
            r.status->setWordWrap(true);
            r.status->setTextInteractionFlags(Qt::TextSelectableByMouse);
            text->addWidget(r.status);
            rh->addLayout(text, 1);
            auto* buttons = new QVBoxLayout;
            buttons->setSpacing(6);
            r.apply = new Button(step.action, Button::Variant::Secondary, Button::Size::Small, QStringLiteral("lock"));
            r.apply->setObjectName(QStringLiteral("setup-%1-%2").arg(spec.id, step.key));
            buttons->addWidget(r.apply, 0, Qt::AlignRight);
            connect(r.apply, &Button::clicked, this, [this, step] { m_s.runnerSetup.run(m_spec, step, RunnerSetup::Mode::Apply, true); });
            if (step.undo) {
                r.undo = new Button(step.undoAction, Button::Variant::Ghost, Button::Size::Small);
                r.undo->setObjectName(QStringLiteral("setupUndo-%1-%2").arg(spec.id, step.key));
                buttons->addWidget(r.undo, 0, Qt::AlignRight);
                connect(r.undo, &Button::clicked, this, [this, step] {
                    // the undo may find nothing of its own to put back: its check says what is left. The card
                    // may be gone by then (a refreshed list), so the answer holds only the service and a copy
                    Services& services = m_s;
                    const RunnerSpec runner = m_spec;
                    services.runnerSetup.run(runner, step, RunnerSetup::Mode::Undo, true, [&services, runner, step](const RunnerSetup::Result&) {
                        if (step.check)
                            services.runnerSetup.run(runner, step, RunnerSetup::Mode::Quiet, false);
                    });
                });
            }
            buttons->addStretch(1);
            rh->addLayout(buttons);
            body()->addWidget(row);
            m_setup << r;
        }
        connect(&m_s.runnerSetup, &RunnerSetup::changed, this, [this](const QString& id) {
            if (id == m_spec.id)
                refresh();
        });

        // XSEmu Reloaded: the AlicuecanoV6 mod menu, a preinstalled mod: a link to the Mods page
        if (ModMenu::appliesTo(spec.id))
            buildModMenu();
        // XSEmu Reloaded: the runner's own cache (size, backup, restore, clear) and the driver watch
        if (ModMenu::appliesTo(spec.id) || QFileInfo(CacheTools::cacheDir(spec.homeDir())).isDir())
            buildCache();

        // what its keys do in the game
        if (!spec.keys.isEmpty()) {
            body()->addWidget(Panel::rule());
            auto* keys = new QWidget;
            keys->setObjectName(QStringLiteral("keys-") + spec.id);
            auto* kv = new QVBoxLayout(keys);
            kv->setContentsMargins(20, 14, 20, 14);
            kv->setSpacing(6);
            kv->addWidget(new Label(XT("Keys in the game"), Label::Style::BodyMedium, Theme::Role::Text));
            auto* grid = new QGridLayout;
            grid->setHorizontalSpacing(16);
            grid->setVerticalSpacing(4);
            for (int i = 0; i < spec.keys.size(); ++i) {
                auto* k = new Label(spec.keys.at(i).keys, Label::Style::SmallMedium, Theme::Role::Text);
                auto* a = new Label(spec.keys.at(i).action, Label::Style::Small, Theme::Role::Text2);
                a->setWordWrap(true);
                grid->addWidget(k, i, 0, Qt::AlignTop);
                grid->addWidget(a, i, 1);
            }
            grid->setColumnStretch(1, 1);
            kv->addLayout(grid);
            body()->addWidget(keys);
        }

        // the install steps, shown while installing and after a failure
        m_stepsRule = Panel::rule();
        body()->addWidget(m_stepsRule);
        m_steps = new QWidget;
        auto* sv = new QVBoxLayout(m_steps);
        sv->setContentsMargins(20, 16, 20, 16);
        sv->setSpacing(10);
        const bool build = spec.install == RunnerSpec::Install::BuildFromSource;
        for (const QString& n : {build ? XT("Download pinned source") : XT("Download release"),
                                 build ? XT("Build from source") : XT("Unpack and check"), XT("Install")}) {
            m_rows << makeStep(n);
            sv->addWidget(m_rows.last().row);
            m_bars << new PixelBar(PixelBar::Size::Medium);
            m_bars.last()->setContentsMargins(24, 0, 0, 0);
            auto* barRow = new QHBoxLayout;
            barRow->setContentsMargins(24, 0, 0, 0);
            barRow->addWidget(m_bars.last());
            sv->addLayout(barRow);
        }
        m_foot = new QWidget;
        auto* fh = new QHBoxLayout(m_foot);
        fh->setContentsMargins(0, 4, 0, 0);
        fh->setSpacing(6);
        fh->addWidget(new IconView(QStringLiteral("info"), Theme::Role::Text3, 12), 0, Qt::AlignTop);
        auto* footText = new Label(XT("Runs in the background; you can keep using XSEmu Reloaded."), Label::Style::Caption, Theme::Role::Text3);
        footText->setWordWrap(true);
        fh->addWidget(footText, 1);
        sv->addWidget(m_foot);
        m_error = new Label({}, Label::Style::Small, Theme::Role::Danger);
        m_error->setWordWrap(true);
        m_error->setTextInteractionFlags(Qt::TextSelectableByMouse);
        sv->addWidget(m_error);
        m_log = new Button(XT("Open install log"), Button::Variant::Link, Button::Size::Tiny, QStringLiteral("external"));
        m_log->setObjectName(QStringLiteral("installLog-") + spec.id);
        auto* logRow = new QHBoxLayout;
        logRow->addWidget(m_log);
        logRow->addStretch(1);
        sv->addLayout(logRow);
        body()->addWidget(m_steps);

        connect(m_install, &Button::clicked, this, [this] { RunnerUi::confirmInstall(window(), m_s, m_spec.id); });
        connect(m_cancel, &Button::clicked, this, [this] { m_s.runners.cancel(); });
        connect(m_rowAction, &Button::clicked, this, [this] {
            if (m_s.runners.status(m_spec.id).state == RunnerManager::State::Installing)
                m_s.runners.cancel();
            else
                RunnerUi::confirmInstall(window(), m_s, m_spec.id);
        });
        connect(m_rebuild, &Button::clicked, this, [this] {
            // Play runs what is installed; this builds it again from the pinned source
            // (a local folder as it is now) without moving anything.
            RunnerUi::withTerms(window(), m_s, m_spec.id, XT("rebuild"), [this] {
                QString error;
                if (!m_s.runners.install(m_spec.id, &error))
                    showNote(false, error);
            });
        });
        connect(m_editSummary, &Button::clicked, this, [this] {
            const RunnerSpec* live = m_s.runners.spec(m_spec.id);
            if (!live)
                return;
            auto* d = new Dialog(window(), 480);
            d->setObjectName(QStringLiteral("editRunnerDescription"));
            d->setTitle(XT("Edit description"));
            auto* lead = new Label(XT("Shown on %1's card. Clear it to restore the stock line.").arg(m_spec.name),
                                   Label::Style::Small, Theme::Role::Text2);
            lead->setWordWrap(true);
            d->body()->addWidget(lead);
            d->body()->addSpacing(12);
            auto* edit = new QLineEdit(live->summary);
            edit->setProperty("framed", true);
            edit->setMaxLength(CustomRunner::kLocalSummaryMaxLength);
            edit->selectAll();
            d->body()->addWidget(edit);
            auto* save = new Button(XT("Save"), Button::Variant::Primary, Button::Size::Small);
            auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary, Button::Size::Small);
            connect(cancel, &Button::clicked, d, &Dialog::dismiss);
            const QString id = m_spec.id;
            RunnerManager* runners = &m_s.runners;
            // The handler must outlive the card: saving replaces the card through catalogChanged,
            // and a failed install in the background may have taken the entry away already. It
            // touches only the dialog and the manager, and reports failures in the dialog itself.
            connect(save, &Button::clicked, d, [d, edit, id, runners, lead] {
                QString error;
                if (runners->setCustomSummary(id, edit->text(), &error))
                    d->dismiss();
                else {
                    lead->setText(error);
                    lead->setRole(Theme::Role::Danger);
                }
            });
            d->addButton(cancel);
            d->addButton(save);
            d->open();
            edit->setFocus();
        });
        connect(m_location, &Button::clicked, this, [this] { RunnerUi::changeLocation(window(), m_s, m_spec.id); });
        connect(m_locate, &Button::clicked, this, [this] { RunnerUi::locateCustomRunner(window(), m_s, m_spec.id); });
        connect(m_remove, &Button::clicked, this, [this] { RunnerUi::confirmRemoveCustomRunner(window(), m_s, m_spec.id); });
        connect(m_versions, &Button::clicked, this, [this] { RunnerUi::openVersionPicker(window(), m_s, m_spec.id); });
        connect(m_rollback, &Button::clicked, this, [this] {
            QString error;
            if (!m_s.runners.rollback(m_spec.id, &error)) {
                showNote(false, error);
                return;
            }
            showNote(true, XT("Put %1 back.").arg(RunnerUi::versionLabel(m_spec, m_s.runners.status(m_spec.id).installedVersion)));
        });
        connect(m_executable, &Button::clicked, this, [this] {
            const auto state = m_s.runners.status(m_spec.id);
            if (m_s.runners.isRunnable(m_spec.id))
                QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(state.executable).absolutePath()));
        });
        connect(&m_s.runners, &RunnerManager::relocated, this, [this](const QString& id, bool ok, const QString& message) {
            if (id == m_spec.id)
                showNote(ok, message);
        });
        connect(&m_s.runners, &RunnerManager::uninstalled, this, [this](const QString& id, bool ok, const QString& error) {
            if (id == m_spec.id)
                showNote(ok, error);
        });
        connect(&m_s.runners, &RunnerManager::customRunnerRemoved, this, [this](const QString& id, bool ok, const QString& error) {
            if (id == m_spec.id)
                showNote(ok, error);
        });
        connect(m_log, &Button::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_s.runners.installLogPath(m_spec.id))); });
        connect(m_uninstall, &Button::clicked, this, [this] { confirmUninstall(); });
        // one main runner at a time: setting another one replaces it, and clicking again on the main one takes it off
        connect(m_makeDefault, &Button::clicked, this, [this] {
            const bool isMain = m_s.settings.defaultRunner() == m_spec.id;
            m_s.settings.setDefaultRunner(isMain ? QString() : m_spec.id);
        });
        refresh();
    }

    // XSEmu Reloaded: Uninstall asks first and says what goes and what stays. The player's data stays
    // unless the switch (off) says otherwise, and then the saves are copied to the save history first.
    void confirmUninstall()
    {
        auto* d = new Dialog(window(), 520);
        d->setObjectName(QStringLiteral("uninstallDialog"));
        d->setIcon(QStringLiteral("trash"), int(Theme::Tone::Danger));
        d->setTitle(XT("Uninstall %1?").arg(m_spec.name));
        const QString folder = QDir::toNativeSeparators(m_spec.dataDir());
        auto* lead = new Label(XT("Deletes the program in %1. Your saves, game settings, controls and shader cache stay there, so installing it again picks up where you left off.")
                                   .arg(folder),
                               Label::Style::Small, Theme::Role::Text2);
        lead->setWordWrap(true);
        d->body()->addWidget(lead);
        d->body()->addSpacing(12);
        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->addWidget(new Label(XT("Also delete its saves, game settings and cache"), Label::Style::Small, Theme::Role::Text), 1);
        auto* all = new Toggle;
        all->setObjectName(QStringLiteral("uninstallDeleteData"));
        all->setChecked(false);
        h->addWidget(all);
        d->body()->addWidget(row);
        auto* note = new Label(XT("A copy of the saves goes to the save history first (Saves page). Without the cache, the next start translates every shader again."),
                               Label::Style::Caption, Theme::Role::Text3);
        note->setWordWrap(true);
        d->body()->addWidget(note);
        auto* problem = new Label({}, Label::Style::Caption, Theme::Role::Danger);
        problem->setWordWrap(true);
        problem->hide();
        d->body()->addWidget(problem);
        auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary, Button::Size::Small);
        connect(cancel, &Button::clicked, d, &Dialog::dismiss);
        d->addButton(cancel);
        auto* go = new Button(XT("Uninstall"), Button::Variant::Danger, Button::Size::Small);
        go->setObjectName(QStringLiteral("confirmUninstall"));
        connect(all, &Toggle::toggled, go, [go](bool on) { go->setText(on ? XT("Uninstall and delete data") : XT("Uninstall")); });
        connect(go, &Button::clicked, d, [this, d, all, problem] {
            QString error;
            if (!uninstallNow(all->isChecked() ? RunnerManager::UninstallData::Delete : RunnerManager::UninstallData::Keep, &error)) {
                problem->setText(error);
                problem->show();
                return;
            }
            d->dismiss();
        });
        d->addButton(go);
        d->open();
    }

    bool uninstallNow(RunnerManager::UninstallData how, QString* error)
    {
        // the setup state is read before the uninstall makes this runner not runnable
        Services& services = m_s;
        const RunnerSpec runner = m_spec;
        QList<RunnerSpec::SetupStep> undo;
        for (const RunnerSpec::SetupStep& step : runner.setup) {
            if (step.undo && services.runnerSetup.state(runner.id, step.key).outcome == RunnerSetup::Outcome::Done)
                undo << step;
        }
        const bool ok = services.runners.uninstall(runner.id, error, how);
        showNote(ok, ok ? QString() : *error);
        if (!ok)
            return false;
        {
            // XSEmu Reloaded: what the runner's setup steps changed on this PC (larp's NVIDIA driver
            // profile) goes too, unless another installed runner still has the same step set; through
            // Windows' prompt where it needs administrator rights.
            for (const RunnerSpec::SetupStep& step : std::as_const(undo)) {
                bool shared = false;
                for (const RunnerSpec& other : Runners::curated()) {
                    if (other.id == runner.id || !services.runners.isRunnable(other.id))
                        continue;
                    for (const RunnerSpec::SetupStep& theirs : other.setup)
                        shared = shared || (theirs.key == step.key && services.runnerSetup.state(other.id, theirs.key).outcome == RunnerSetup::Outcome::Done);
                }
                if (!shared)
                    services.runnerSetup.run(runner, step, RunnerSetup::Mode::Undo, true);
            }
        }
        return true;
    }

    QString runnerId() const { return m_spec.id; }
    bool expanded() const { return m_expanded; }

    // Empty: its build can run here. Otherwise the tool it waits for ("Rust"), which the card names
    // under its actions and, closed, in its strip.
    void setBlockedBy(const QString& tool)
    {
        if (tool == m_blockedTool)
            return;
        m_blockedTool = tool;
        m_blockedBy = tool.isEmpty() ? QString() : XT("Its build needs %1.").arg(tool);
        m_blocked->setText(m_blockedBy);
        m_blockedHolder->setVisible(!tool.isEmpty());
        refresh();
    }

    void refresh()
    {
        using S = RunnerManager::State;
        const RunnerManager::Status st = m_s.runners.status(m_spec.id);
        const RunnerUpdate::Entry known = m_s.runners.updates().entry(m_spec.id);
        const bool newerRelease = known.kind == RunnerUpdate::Kind::Release && !m_spec.custom && !known.tag.isEmpty()
                                  && RunnerUpdate::isNewerTag(known.tag, m_spec.pinnedVersion());
        m_repo->setText(RunnerUi::repoLine(m_spec, newerRelease ? known.tag : QString()));
        m_repo->setToolTip(m_spec.isLocal() ? QString() : m_spec.repo.isEmpty() ? m_spec.source.url : m_spec.repoUrl());
        const bool fromMirror = !st.installedVersion.isEmpty() && !st.installedFrom.isEmpty()
                                && st.installedFrom.compare(m_spec.sourceLabel(), Qt::CaseInsensitive) != 0;
        m_mirror->setText(fromMirror ? XT("%1 \u00B7 installed from this mirror").arg(st.installedFrom) : QString());
        m_mirror->setToolTip(fromMirror ? XT("%1 did not serve this copy, so it came from a mirror of the same repository.").arg(m_spec.sourceLabel()) : QString());
        m_mirror->setVisible(fromMirror);
        m_mirrorCaption->setVisible(fromMirror);
        if (m_terms)
            m_terms->refresh();
        RunnerUi::updateStatusBadge(m_status, st);
        const bool update = st.state == S::UpdateAvailable;
        m_verify->setVisible(update);
        if (update) {
            m_verify->setText(st.updateVerified ? XT("Verified") : XT("Unverified"));
            m_verify->setTone(st.updateVerified ? Theme::Tone::Success : Theme::Tone::Warning);
            m_verify->setToolTip(st.updateVerified
                                     ? (st.updateFromUpstream ? XT("The release publishes its SHA-256, and the download must match it before it is installed.")
                                                              : XT("The pinned release's SHA-256 is in the launcher's runner list."))
                                     : XT("This release publishes no SHA-256, so the download cannot be checked against the publisher's hash."));
        }
        RunnerUi::updatePrecacheBadge(m_precache, m_spec, m_s.settings.xsemuWarmup());
        refreshSetup();
        const bool isMain = m_s.settings.defaultRunner() == m_spec.id && m_s.runners.isRunnable(m_spec.id);
        m_default->setVisible(isMain);
        m_makeDefault->setText(isMain ? XT("Remove as main") : XT("Set as main"));
        const Runners::Recommendation rec = RunnerUi::recommendation(m_s);
        m_recommended->setText(RunnerUi::recommendedBadge(rec));
        m_recommended->setVisible(!m_spec.shipsWithLauncher() && rec.runnerId == m_spec.id);
        // a runner Windows 10 cannot start yet says so here, where its install state is, until the file is there
        const QString runtime = RunnerUi::runtimeWarning(m_spec);
        m_detail->setText(runtime.isEmpty() ? RunnerUi::statusDetail(m_s, m_spec, st) : runtime);
        m_detail->setToolTip(RunnerUi::runtimeWarningDetail(m_spec));
        m_detail->setMinimumWidth(qMin(260, QFontMetrics(m_detail->font()).horizontalAdvance(m_detail->text()) + 2));
        m_detail->setVisible(st.state != S::Failed);
        const bool leftOver = st.state == S::Failed && !st.installedVersion.isEmpty();
        const bool missing = st.state == S::Missing;
        // a curated runner is uninstalled (its files deleted); one the user added is removed (forget the
        // entry only), so no button on a custom card ever deletes the user's files
        m_uninstall->setVisible(!m_spec.custom && (st.state == S::Installed || st.state == S::UpdateAvailable || leftOver));
        const QString busy = m_s.runners.busyReason(m_spec.id);
        m_uninstall->setEnabled(busy.isEmpty());
        m_uninstall->setToolTip(busy);
        m_makeDefault->setVisible(m_s.runners.isRunnable(m_spec.id));
        m_cancel->setVisible(st.state == S::Installing);
        m_location->setVisible(!m_spec.shipsWithLauncher() && !missing
                               && (st.state == S::NotInstalled || st.state == S::Failed || st.state == S::Installed || st.state == S::UpdateAvailable));
        if (m_path)
            m_path->setFullText(QDir::toNativeSeparators(m_spec.dataDir()));
        m_location->setToolTip(XT("In %1. Keep its source, build, program and cache in another folder or drive.").arg(QDir::toNativeSeparators(m_spec.dataDir())));
        m_locate->setVisible(m_spec.custom && missing);
        m_locate->setEnabled(busy.isEmpty());
        m_locate->setToolTip(busy.isEmpty() ? XT("Pick the folder you moved it to. Its files are not copied or changed.")
                                            : busy);
        m_remove->setVisible(m_spec.custom);
        m_remove->setEnabled(busy.isEmpty());
        m_remove->setToolTip(busy.isEmpty() ? XT("Removes it from XSEmu Reloaded only; its files stay on disk.") : busy);
        m_executable->setVisible(m_spec.custom && (st.state == S::Installed || st.state == S::UpdateAvailable));
        // XSEmu Reloaded: also before a first install, so any version can be the first
        m_versions->setVisible(!m_spec.custom && !m_spec.shipsWithLauncher() && !st.retired && !missing && RunnerUpdate::canAsk(m_spec));
        m_versions->setEnabled(st.state != S::Installing);
        m_rollback->setVisible(!st.previousVersion.isEmpty()
                               && (st.state == S::Installed || st.state == S::UpdateAvailable || leftOver));
        m_rollback->setEnabled(busy.isEmpty());
        m_rollback->setText(st.previousVersion.isEmpty() ? XT("Roll back")
                                                         : XT("Roll back to %1").arg(RunnerUi::versionLabel(m_spec, st.previousVersion)));
        m_rollback->setToolTip(busy.isEmpty() ? XT("Put the copy kept from before the last install back.") : busy);
        m_install->setVisible(st.state == S::NotInstalled || st.state == S::UpdateAvailable || st.state == S::Failed);
        // a build whose toolchain is missing would download and then stop: the notice at the top says
        // what to install, and this button waits for it
        m_install->setEnabled(m_s.runners.busyId().isEmpty() && m_blockedBy.isEmpty());
        m_install->setToolTip(m_blockedBy.isEmpty() ? QString() : m_blockedBy);
        // a copy at its own version that lacks a file is offered that version again: a repair
        const bool repair = st.state == S::UpdateAvailable && st.updateVersion.compare(st.installedVersion, Qt::CaseInsensitive) == 0;
        m_install->setText(repair                          ? XT("Repair")
                           : st.state == S::UpdateAvailable ? XT("Update")
                           : leftOver                      ? XT("Reinstall")
                           : st.state == S::Failed         ? XT("Try again")
                                                           : XT("Install"));
        m_install->setIconName(st.state == S::UpdateAvailable || st.state == S::Failed ? QStringLiteral("refresh") : QStringLiteral("download"));
        // Play runs what is installed; a source build goes stale when its folder changes, so an
        // installed custom build offers to build it again in place (change locations to move it).
        const bool rebuildable = m_spec.custom && m_spec.install == RunnerSpec::Install::BuildFromSource
            && (st.state == S::Installed || st.state == S::UpdateAvailable);
        m_rebuild->setVisible(rebuildable);
        m_rebuild->setEnabled(rebuildable && busy.isEmpty());
        m_rebuild->setToolTip(busy.isEmpty() ? XT("Build %1 again from its pinned source, in place.").arg(m_spec.name) : busy);

        const bool failed = st.state != S::Installing && !st.error.isEmpty();
        m_steps->setVisible(st.state == S::Installing || failed);
        m_stepsRule->setVisible(st.state == S::Installing || failed);
        m_error->setVisible(failed);
        m_error->setText(st.state == S::Failed ? st.error : XT("The last update failed: %1").arg(st.error));
        m_log->setVisible((st.state == S::Installing || failed) && QFileInfo::exists(m_s.runners.installLogPath(m_spec.id)));
        m_foot->setVisible(st.state == S::Installing);
        const int phase = st.state == S::Failed ? m_lastPhase : st.progress.phase;
        if (st.state == S::Installing)
            m_lastPhase = phase;
        for (int i = 0; i < m_rows.size(); ++i) {
            const bool done = i < phase;
            const bool active = i == phase;
            m_rows[i].done->setVisible(done);
            m_rows[i].spin->setVisible(active && st.state == S::Installing);
            m_rows[i].wait->setVisible(!done && !(active && st.state == S::Installing));
            m_rows[i].name->setRole(done || active ? Theme::Role::Text : Theme::Role::Text3);
            m_bars[i]->setVisible(active && st.state == S::Installing);
            if (!active || st.state != S::Installing) {
                if (i == 0)
                    m_rows[i].detail->setText(done ? m_spec.pinnedVersion() : QString());
                else if (i == 2)
                    m_rows[i].detail->setText(XT("In ") + QDir::toNativeSeparators(QFileInfo(m_spec.dataDir()).path()));
                else if (!done)
                    m_rows[i].detail->clear();
                continue;
            }
            const RunnerManager::Progress& p = st.progress;
            QString text = RunnerUi::stepText(p.step);
            if (p.bytes && p.done >= 0)
                text = p.total > 0 ? XT("%1 of %2").arg(Format::bytes(p.done), Format::bytes(p.total)) : Format::bytes(p.done);
            else if (p.step == QLatin1String("Building") && p.done >= 0)
                text = XT("Compiled %1 crates").arg(p.done);
            else if (p.total > 0)
                text = XT("%1 \u00B7 %2 of %3").arg(RunnerUi::stepText(p.step)).arg(p.done).arg(p.total);
            if (!p.detail.isEmpty())
                text += QStringLiteral(" \u00B7 ") + p.detail;
            m_rows[i].detail->setText(text.left(110));
            m_bars[i]->setFraction(p.total > 0 && p.done >= 0 ? double(p.done) / double(p.total) : -1);
        }
        m_status->setToolTip(st.state == S::Failed ? st.error : QString());
        // an install that starts opens the card, so its steps, and a failure's reason, are in view
        const bool started = st.state == S::Installing && m_lastState != S::Installing;
        m_lastState = st.state;
        if (started)
            setRunnerOpen(m_s, m_spec.id, true);
        refreshStrip(st);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == header() && event->type() == QEvent::MouseButtonRelease) {
            auto* e = static_cast<QMouseEvent*>(event);
            if (e->button() == Qt::LeftButton && header()->rect().contains(e->position().toPoint())) {
                setRunnerOpen(m_s, m_spec.id, !m_expanded);
                return true;
            }
        }
        return Shell::eventFilter(watched, event);
    }

private:
    // What the strip says beyond the chips the open card has too: closed, the version, the main action
    // and what needs the player; open, the chevron turned down and the panel shown.
    void refreshStrip(const RunnerManager::Status& st)
    {
        using S = RunnerManager::State;
        const bool expanded = openRunners(m_s).contains(m_spec.id);
        if (expanded != m_expanded) {
            m_expanded = expanded;
            Motion::reveal(panel(), expanded);
        }
        m_chevron->setIconName(expanded ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right"));
        const QString what = expanded ? XT("Hide %1's details") : XT("Show %1's details");
        m_chevron->setToolTip(what.arg(m_spec.name));
        m_chevron->setAccessibleName(what.arg(m_spec.name));

        const bool installed = st.state == S::Installed || st.state == S::UpdateAvailable || st.state == S::BuiltIn;
        // installed: the copy it has; otherwise what Install takes, as its dialog names it (a repair of a
        // left-over copy newer than the pin takes that copy's version)
        const QString target = !st.updateVersion.isEmpty() ? st.updateVersion : !st.repairVersion.isEmpty() ? st.repairVersion : m_spec.pinnedVersion();
        const QString version = installed && !st.installedVersion.isEmpty() ? st.installedVersion : target;
        m_version->setText(version.isEmpty() || m_spec.shipsWithLauncher() ? QString() : RunnerUi::versionLabel(m_spec, version));
        m_version->setInstalled(installed);
        m_version->setToolTip(installed ? XT("The installed version") : XT("The version Install gets"));
        m_version->setVisible(!expanded && !m_version->text().isEmpty());

        // the main action: what Install says on the open card (Install, Update, Repair, Try again), or
        // Cancel while it installs
        const bool installing = st.state == S::Installing;
        m_rowAction->setVisible(!expanded && (!m_install->isHidden() || installing));
        if (installing) {
            m_rowAction->setText(XT("Cancel"));
            m_rowAction->setIconName({});
            m_rowAction->setVariant(Button::Variant::Secondary);
            m_rowAction->setEnabled(true);
            m_rowAction->setToolTip({});
        } else {
            m_rowAction->setText(m_install->text());
            m_rowAction->setIconName(m_install->iconName());
            m_rowAction->setVariant(st.state == S::UpdateAvailable ? Button::Variant::Soft : Button::Variant::Secondary);
            m_rowAction->setEnabled(m_install->isEnabled());
            m_rowAction->setToolTip(m_install->toolTip());
        }

        // what needs the player, named in the strip so a closed card still shows it
        using O = RunnerSpec::SetupStep::Outcome;
        QString attention;
        QString attentionTip;
        Theme::Tone tone = Theme::Tone::Warning;
        if (m_s.runners.isRunnable(m_spec.id) && !m_s.runnerSetup.running(m_spec.id)) {
            const quint32 vendor = m_s.hardware.info().gpuVendorId;
            for (const RunnerSpec::SetupStep& step : m_spec.setup) {
                const RunnerSetup::State state = m_s.runnerSetup.state(m_spec.id, step.key);
                if (!RunnerSetup::applies(step, vendor) || !state.outcome || state.settled())
                    continue;
                attention = state.outcome == O::Failed ? XT("Setup failed") : XT("Setup needed");
                attentionTip = QStringLiteral("%1: %2").arg(step.label, RunnerSetup::describe(step, state));
                tone = state.outcome == O::Failed ? Theme::Tone::Danger : Theme::Tone::Warning;
                break;
            }
        }
        if (attention.isEmpty() && !m_blockedTool.isEmpty() && !m_install->isHidden()) {
            attention = XT("Needs %1").arg(m_blockedTool);
            attentionTip = m_blockedBy;
        }
        m_attention->setText(attention);
        m_attention->setTone(tone);
        m_attention->setToolTip(attentionTip);
        m_attention->setVisible(!attention.isEmpty());
        fitStrip();
    }

    // XSEmu Reloaded: the name is what tells one runner from another (the three larp builds differ only at
    // its end), so the strip gives it all its width and the lesser chips and the version give way, the
    // least important first, instead of the name being cut to "larp (La...".
    void fitStrip()
    {
        for (QWidget* w : std::as_const(m_squeezed))
            w->setVisible(true);
        m_squeezed.clear();
        ElidedLabel* name = titleLabel();
        const int need = QFontMetrics(name->font()).horizontalAdvance(name->fullText()) + 2;
        const QList<QWidget*> giveWay{m_owner, m_version, m_verify, m_recommended, m_default, m_attention, m_status};
        const auto room = [this, name] {
            int taken = 0;
            int shown = 0;
            const QBoxLayout* row = static_cast<const QBoxLayout*>(header()->layout());
            for (int i = 0; i < row->count(); ++i) {
                QWidget* w = row->itemAt(i)->widget();
                if (!w || w == name || w->isHidden())
                    continue;
                taken += w->sizeHint().width();
                ++shown;
            }
            const QMargins m = row->contentsMargins();
            return width() - 2 - m.left() - m.right() - taken - row->spacing() * shown;
        };
        if (width() <= 2)
            return;
        for (QWidget* w : giveWay) {
            if (room() >= need)
                break;
            if (w->isHidden())
                continue;
            w->hide();
            m_squeezed << w;
        }
        // the name takes the width at once, not on a later pass
        header()->layout()->invalidate();
        header()->layout()->activate();
    }

    void resizeEvent(QResizeEvent* e) override
    {
        Shell::resizeEvent(e);
        if (!m_fitting) {
            m_fitting = true;
            fitStrip();
            m_fitting = false;
        }
    }

    // the mod menu's row: a preinstalled mod on the Mods page; here, a link there and what an install by
    // hand, or the copy an update kept for rollback, still holds
    void buildModMenu()
    {
        body()->addWidget(Panel::rule());
        auto* row = new QWidget;
        row->setObjectName(QStringLiteral("modMenu-") + m_spec.id);
        auto* rh = new QHBoxLayout(row);
        rh->setContentsMargins(20, 14, 20, 14);
        rh->setSpacing(24);
        auto* text = new QVBoxLayout;
        text->setSpacing(3);
        auto* head = new QHBoxLayout;
        head->setSpacing(8);
        head->addWidget(new Label(XT("AlicuecanoV6 (mod menu)"), Label::Style::BodyMedium, Theme::Role::Text));
        head->addWidget(new Badge(XT("Preinstalled"), Theme::Tone::Accent, Badge::Kind::Chip));
        head->addStretch(1);
        text->addLayout(head);
        auto* what = new Label(XT("A mod menu that opens in the game with F4, with ScriptHook VI, which loads it. It is on the Mods page, off until you turn it on there: "
                                  "each Play puts it beside %1's program and closing the game takes it away, so updating %1 never loses it. "
                                  "Its settings, saved cars and places are kept with the launcher's data. Both are free software under the GPL-3.0.")
                                   .arg(m_spec.name),
                               Label::Style::Small, Theme::Role::Text3);
        what->setWordWrap(true);
        text->addWidget(what);
        if (ModMenu::untestedOn(m_spec.id)) {
            auto* untested = new Label(ModMenu::untestedNotice(m_spec.name), Label::Style::SmallMedium, Theme::Role::Warning);
            untested->setObjectName(QStringLiteral("modMenuUntested-") + m_spec.id);
            untested->setWordWrap(true);
            text->addWidget(untested);
        }
        m_modStatus = new Label({}, Label::Style::SmallMedium, Theme::Role::Text2);
        m_modStatus->setObjectName(QStringLiteral("modMenuStatus-") + m_spec.id);
        m_modStatus->setWordWrap(true);
        m_modStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
        text->addWidget(m_modStatus);
        rh->addLayout(text, 1);
        auto* buttons = new QVBoxLayout;
        buttons->setSpacing(6);
        auto* open = new Button(XT("Open Mods"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("mods"));
        open->setObjectName(QStringLiteral("modMenuOpenMods-") + m_spec.id);
        buttons->addWidget(open, 0, Qt::AlignRight);
        m_modInstall = new Button(XT("Move to the launcher"), Button::Variant::Ghost, Button::Size::Small);
        m_modInstall->setObjectName(QStringLiteral("modMenuAdopt-") + m_spec.id);
        buttons->addWidget(m_modInstall, 0, Qt::AlignRight);
        buttons->addStretch(1);
        rh->addLayout(buttons);
        body()->addWidget(row);
        connect(open, &Button::clicked, this, [this] {
            if (openMods)
                openMods();
        });
        connect(m_modInstall, &Button::clicked, this, [this] { adoptModMenu(); });
        connect(&m_s.runners, &RunnerManager::changed, this, [this](const QString& id) {
            if (id == m_spec.id)
                refreshModMenu();
        });
        connect(&m_s.emulator, &EmulatorController::stateChanged, this, [this] { refreshModMenu(); });
        refreshModMenu();
    }

    QString modMenuFolder() const
    {
        const QString exe = m_s.runners.status(m_spec.id).executable;
        return exe.isEmpty() ? QString() : QFileInfo(exe).absolutePath();
    }

    // the same program folder in the copy an update keeps for rollback (<install>.old)
    QString modMenuOldFolder() const
    {
        const QString folder = modMenuFolder();
        const QString install = QDir::cleanPath(m_spec.installDir());
        if (folder.isEmpty() || install.isEmpty())
            return {};
        const QString rel = QDir(install).relativeFilePath(folder);
        if (rel.startsWith(QLatin1String("..")))
            return {};
        const QString old = QDir(install + QStringLiteral(".old")).filePath(rel);
        return QFileInfo(old).isDir() ? QDir::cleanPath(old) : QString();
    }

    // What the launcher could take over: an install by hand beside the program (moved, with its settings),
    // else the settings the rollback copy holds that the launcher has not taken yet (copied).
    struct MenuLeft {
        QString folder;
        bool byHand = false;
        QStringList settings;
    };
    MenuLeft modMenuLeftover() const
    {
        MenuLeft left;
        const QString folder = modMenuFolder();
        if (folder.isEmpty() || !QFileInfo(folder).isDir())
            return left;
        if (ModMenu::status(folder, nullptr).byHand) {
            left.folder = folder;
            left.byHand = true;
            left.settings = ModMenu::settingsIn(folder);
            return left;
        }
        const QString old = modMenuOldFolder();
        const QStringList pending = ModMenu::pendingSettings(old, ModMenu::dataDir(Paths::modsDir()));
        if (!pending.isEmpty()) {
            left.folder = old;
            left.settings = pending;
        }
        return left;
    }

    void refreshModMenu()
    {
        if (!m_modStatus)
            return;
        const MenuLeft left = modMenuLeftover();
        QString text;
        Theme::Role role = Theme::Role::Text3;
        if (m_modBusy) {
            text = XT("Working…");
        } else if (left.byHand) {
            text = XT("A mod menu installed by hand is in %1's folder: it plays as it is, and the launcher's does not. "
                      "Move to the launcher puts its files in the launcher's data (nothing is deleted) and keeps its settings.")
                       .arg(m_spec.name);
            role = Theme::Role::Warning;
        } else if (!left.folder.isEmpty()) {
            text = XT("The copy of %1 kept from before its update has the mod menu's settings (%2). Move to the launcher copies them; the copy stays as it is.")
                       .arg(m_spec.name, left.settings.join(QStringLiteral(", ")));
            role = Theme::Role::Warning;
        } else {
            text = XT("Turn it on or off, and set its load order, on the Mods page.");
        }
        // ScriptHook VI's sample trainer opens with F4 too: both at once fight over the key
        const QString folder = modMenuFolder();
        if (!folder.isEmpty() && QFileInfo::exists(QDir(folder).filePath(QStringLiteral("shvi/plugins/trainer.asi"))))
            text += QStringLiteral(" · ") + XT("shvi\\plugins\\trainer.asi is there too and also opens with F4: move it out of plugins.");
        if (!m_modNote.isEmpty())
            text += QStringLiteral("\n") + m_modNote;
        m_modStatus->setText(text);
        m_modStatus->setRole(m_modNoteError ? Theme::Role::Danger : role);

        const QString inUse = m_s.runners.busyReason(m_spec.id);
        const bool playing = m_s.emulator.isActive();
        const QString why = m_modBusy ? XT("It is running now.") : !inUse.isEmpty() ? inUse : playing ? XT("Close the game first.") : QString();
        m_modInstall->setVisible(!left.folder.isEmpty());
        m_modInstall->setEnabled(why.isEmpty());
        m_modInstall->setToolTip(!why.isEmpty() ? why
                                 : left.byHand ? XT("Moves its files to %1 and copies its settings beside the launcher's mod menu.")
                                                     .arg(QDir::toNativeSeparators(ModMenu::dataDir(Paths::modsDir())))
                                               : XT("Copies %1 to %2.").arg(left.settings.join(QStringLiteral(", ")), QDir::toNativeSeparators(ModMenu::dataDir(Paths::modsDir()))));
    }

    // take over what modMenuLeftover() found, on a worker thread: a move may copy across drives
    void adoptModMenu()
    {
        const MenuLeft left = modMenuLeftover();
        if (left.folder.isEmpty() || m_modBusy)
            return;
        m_modBusy = true;
        m_modNote.clear();
        m_modNoteError = false;
        refreshModMenu();
        struct Result { bool ok = false; QString error; QStringList taken; int moved = 0; QString into; };
        auto result = std::make_shared<Result>();
        const QString menuData = ModMenu::dataDir(Paths::modsDir());
        const QString packageDir = ModMenu::bundledDir();
        QThread* worker = QThread::create([result, left, menuData, packageDir] {
            result->ok = ModMenu::takeSettings(left.folder, menuData, &result->taken, &result->error);
            if (result->ok && left.byHand) {
                ModMenu::Package bundled;
                const bool haveBundled = ModMenu::readPackage(packageDir, &bundled, nullptr);
                result->into = QDir(menuData).filePath(QStringLiteral("installed-by-hand-") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
                result->ok = ModMenu::setAside(left.folder, haveBundled ? &bundled : nullptr, result->into, &result->moved, &result->error);
            }
        });
        QPointer<QObject> self(this);
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        connect(worker, &QThread::finished, this, [this, self, result] {
            if (!self)
                return;
            m_modBusy = false;
            m_modNoteError = !result->ok;
            QStringList done;
            if (!result->taken.isEmpty())
                done << XT("Settings taken: %1.").arg(result->taken.join(QStringLiteral(", ")));
            if (result->moved > 0)
                done << XT("%1 file(s) of the install by hand are in %2.").arg(result->moved).arg(QDir::toNativeSeparators(result->into));
            m_modNote = result->ok ? (done.isEmpty() ? XT("Done.") : done.join(QLatin1Char(' '))) : result->error;
            refreshModMenu();
        });
        worker->start();
    }

    // the runner's cache folder: compiled pipelines and shaders, kept between sessions
    void buildCache()
    {
        body()->addWidget(Panel::rule());
        auto* row = new QWidget;
        row->setObjectName(QStringLiteral("runnerCache-") + m_spec.id);
        auto* rh = new QHBoxLayout(row);
        rh->setContentsMargins(20, 14, 20, 14);
        rh->setSpacing(24);
        auto* text = new QVBoxLayout;
        text->setSpacing(3);
        text->addWidget(new Label(XT("Cache"), Label::Style::BodyMedium, Theme::Role::Text));
        auto* what = new Label(XT("The pipelines and shaders %1 compiled, so the game does not stutter building them again. "
                                  "They only work with the same GPU and driver: after a driver update %1 compiles them again.")
                                   .arg(m_spec.name),
                               Label::Style::Small, Theme::Role::Text3);
        what->setWordWrap(true);
        text->addWidget(what);
        m_cacheStatus = new Label({}, Label::Style::SmallMedium, Theme::Role::Text2);
        m_cacheStatus->setObjectName(QStringLiteral("runnerCacheStatus-") + m_spec.id);
        m_cacheStatus->setWordWrap(true);
        m_cacheStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
        text->addWidget(m_cacheStatus);
        rh->addLayout(text, 1);
        auto* buttons = new QVBoxLayout;
        buttons->setSpacing(6);
        m_cacheBackup = new Button(XT("Back up"), Button::Variant::Secondary, Button::Size::Small);
        m_cacheBackup->setObjectName(QStringLiteral("cacheBackup-") + m_spec.id);
        m_cacheRestore = new Button(XT("Restore backup"), Button::Variant::Ghost, Button::Size::Small);
        m_cacheRestore->setObjectName(QStringLiteral("cacheRestore-") + m_spec.id);
        m_cacheClear = new Button(XT("Clear"), Button::Variant::Ghost, Button::Size::Small);
        m_cacheClear->setObjectName(QStringLiteral("cacheClear-") + m_spec.id);
        m_cacheCancel = new Button(XT("Cancel"), Button::Variant::Ghost, Button::Size::Small);
        m_driverOk = new Button(XT("Got it"), Button::Variant::Ghost, Button::Size::Small);
        m_driverOk->setObjectName(QStringLiteral("driverNoticeOk-") + m_spec.id);
        for (Button* b : {m_cacheBackup, m_cacheRestore, m_cacheClear, m_cacheCancel, m_driverOk})
            buttons->addWidget(b, 0, Qt::AlignRight);
        buttons->addStretch(1);
        rh->addLayout(buttons);
        body()->addWidget(row);
        connect(m_cacheBackup, &Button::clicked, this, [this] { cacheJob(Job::Backup); });
        connect(m_cacheRestore, &Button::clicked, this, [this] {
            const QList<CacheTools::Backup> all = CacheTools::backups(Paths::launcherDataDir(), m_spec.id);
            if (all.isEmpty())
                return;
            const CacheTools::Backup& b = all.first();
            const HardwareInfo& hw = m_s.hardware.info();
            QString body = XT("The cache as it was %1 (%2) takes the place of the cache %3 has now.")
                               .arg(QLocale().toString(b.at, QLocale::ShortFormat), Format::bytes(b.bytes), m_spec.name);
            if (!CacheTools::fits(b, hw.gpuName, hw.driverVersion))
                body += QStringLiteral("\n\n") + XT("It was made with %1, driver %2, and this PC now has %3, driver %4: its pipelines will be compiled again anyway.")
                                                    .arg(b.gpu, b.driver, hw.gpuNameOrUnknown(), hw.driverVersion);
            confirm(XT("Restore the cache backup"), body, XT("Restore"), [this] { cacheJob(Job::Restore); });
        });
        connect(m_cacheClear, &Button::clicked, this, [this] {
            confirm(XT("Clear the cache"),
                    XT("Deletes everything in %1. It cannot be undone (back it up first to keep it): %2 builds it again as you play, "
                       "and the first sessions stutter while it does.")
                        .arg(QDir::toNativeSeparators(CacheTools::cacheDir(m_spec.homeDir())), m_spec.name),
                    XT("Clear"), [this] { cacheJob(Job::Clear); });
        });
        connect(m_cacheCancel, &Button::clicked, this, [this] {
            if (m_cacheStop)
                m_cacheStop->store(true);
        });
        connect(m_driverOk, &Button::clicked, this, [this] {
            CacheTools::dismissDriverNotice(Paths::launcherDataDir());
            refreshCache();
        });
        connect(&m_s.emulator, &EmulatorController::stateChanged, this, [this] { refreshCache(); });
        connect(&m_s.hardware, &HardwareMonitor::changed, this, [this] { watchDriver(); });
        watchDriver();
        measureCache();
    }

    // once the hardware is known: a changed driver is noted, and the runner's setup steps (larp's
    // NVIDIA driver profile) are checked again, quietly
    void watchDriver()
    {
        if (!m_s.hardware.ready())
            return;
        const HardwareInfo& hw = m_s.hardware.info();
        if (CacheTools::driverChanged(Paths::launcherDataDir(), hw.gpuName, hw.driverVersion)) {
            for (const RunnerSpec::SetupStep& step : m_spec.setup) {
                if (RunnerSetup::applies(step, hw.gpuVendorId) && m_s.runners.isRunnable(m_spec.id))
                    m_s.runnerSetup.run(m_spec, step, RunnerSetup::Mode::Quiet, false);
            }
        }
        refreshCache();
    }

    void confirm(const QString& title, const QString& text, const QString& action, std::function<void()> go)
    {
        auto* d = new Dialog(window(), 480);
        d->setTitle(title);
        auto* lead = new Label(text, Label::Style::Small, Theme::Role::Text2);
        lead->setWordWrap(true);
        d->body()->addWidget(lead);
        auto* ok = new Button(action, Button::Variant::Primary, Button::Size::Small);
        auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary, Button::Size::Small);
        connect(cancel, &Button::clicked, d, &Dialog::dismiss);
        connect(ok, &Button::clicked, d, [d, go = std::move(go)] {
            d->dismiss();
            go();
        });
        d->addButton(cancel);
        d->addButton(ok);
        d->open();
    }

    void measureCache()
    {
        const QString dir = CacheTools::cacheDir(m_spec.homeDir());
        QPointer<QObject> self(this);
        auto size = std::make_shared<CacheTools::Size>();
        QThread* worker = QThread::create([dir, size] { *size = CacheTools::size(dir); });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        connect(worker, &QThread::finished, this, [this, self, size] {
            if (!self)
                return;
            m_cacheBytes = size->bytes;
            refreshCache();
        });
        worker->start();
    }

    void refreshCache()
    {
        if (!m_cacheStatus)
            return;
        const HardwareInfo& hw = m_s.hardware.info();
        QStringList lines;
        Theme::Role role = Theme::Role::Text2;
        const QString notice = CacheTools::driverNotice(Paths::launcherDataDir());
        if (!notice.isEmpty()) {
            lines << XT("The GPU driver changed (%1 → %2): %3 compiles the pipelines again in the next sessions, and the game may stutter until it has. "
                        "Its setup steps were checked again.")
                         .arg(notice, hw.driverVersion, m_spec.name);
            role = Theme::Role::Warning;
        }
        if (m_cacheBusy)
            lines << m_cacheProgress;
        else
            lines << (m_cacheBytes < 0 ? XT("Measuring…") : m_cacheBytes == 0 ? XT("Empty.") : XT("%1 on disk.").arg(Format::bytes(m_cacheBytes)));
        const QList<CacheTools::Backup> all = CacheTools::backups(Paths::launcherDataDir(), m_spec.id);
        if (!all.isEmpty()) {
            const CacheTools::Backup& b = all.first();
            QString line = XT("Backup: %1, %2, made with %3 (driver %4).")
                               .arg(QLocale().toString(b.at, QLocale::ShortFormat), Format::bytes(b.bytes), b.gpu.isEmpty() ? XT("an unknown GPU") : b.gpu,
                                    b.driver.isEmpty() ? XT("unknown") : b.driver);
            if (m_s.hardware.ready() && !CacheTools::fits(b, hw.gpuName, hw.driverVersion))
                line += QLatin1Char(' ') + XT("This PC's GPU or driver is different now: its pipelines would be compiled again.");
            lines << line;
        }
        if (!m_cacheNote.isEmpty())
            lines << m_cacheNote;
        m_cacheStatus->setText(lines.join(QLatin1Char('\n')));
        m_cacheStatus->setRole(m_cacheNoteError ? Theme::Role::Danger : role);

        const bool playing = m_s.emulator.isActive();
        const QString inUse = m_s.runners.busyReason(m_spec.id);
        const QString why = playing ? XT("Close the game first.") : inUse;
        for (Button* b : {m_cacheBackup, m_cacheRestore, m_cacheClear}) {
            b->setVisible(!m_cacheBusy);
            b->setEnabled(why.isEmpty());
            b->setToolTip(why);
        }
        m_cacheRestore->setVisible(!m_cacheBusy && !all.isEmpty());
        m_cacheClear->setEnabled(why.isEmpty() && m_cacheBytes > 0);
        m_cacheBackup->setEnabled(why.isEmpty() && m_cacheBytes > 0);
        m_cacheCancel->setVisible(m_cacheBusy && m_cacheJob != Job::Clear);
        m_driverOk->setVisible(!notice.isEmpty() && !m_cacheBusy);
    }

    enum class Job { Backup, Restore, Clear };
    // a backup, restore or clear on a worker thread, with its progress in the status line
    void cacheJob(Job job)
    {
        if (m_cacheBusy || m_s.emulator.isActive())
            return;
        m_cacheBusy = true;
        m_cacheJob = job;
        m_cacheNote.clear();
        m_cacheNoteError = false;
        m_cacheProgress = XT("Working…");
        m_cacheStop = std::make_shared<std::atomic_bool>(false);
        refreshCache();
        const QString launcherData = Paths::launcherDataDir();
        const QString dir = CacheTools::cacheDir(m_spec.homeDir());
        const QString runner = m_spec.id;
        const HardwareInfo hw = m_s.hardware.info();
        const QList<CacheTools::Backup> all = CacheTools::backups(launcherData, runner);
        struct Result { bool ok = false; QString error; };
        auto result = std::make_shared<Result>();
        auto stop = m_cacheStop;
        QPointer<QObject> self(this);
        const QString verb = job == Job::Backup ? XT("Backing up") : job == Job::Restore ? XT("Restoring") : XT("Clearing");
        const CopyVerify::Progress progress = [self, this, verb](qint64 done, qint64 total) {
            QMetaObject::invokeMethod(qApp, [self, this, verb, done, total] {
                if (!self)
                    return;
                m_cacheProgress = XT("%1: %2 of %3, each file checked…").arg(verb, Format::bytes(done), Format::bytes(total));
                refreshCache();
            });
        };
        QThread* worker = QThread::create([=] {
            switch (job) {
            case Job::Backup: result->ok = CacheTools::backup(launcherData, runner, dir, hw.gpuName, hw.driverVersion, progress, stop.get(), &result->error); break;
            case Job::Restore: result->ok = !all.isEmpty() && CacheTools::restore(all.first(), dir, progress, stop.get(), &result->error); break;
            case Job::Clear: result->ok = CacheTools::clear(dir, &result->error); break;
            }
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        connect(worker, &QThread::finished, this, [this, self, result, job] {
            if (!self)
                return;
            m_cacheBusy = false;
            m_cacheNoteError = !result->ok;
            m_cacheNote = !result->ok ? result->error
                          : job == Job::Backup ? XT("Backed up, every file checked.")
                          : job == Job::Restore ? XT("Restored, every file checked.")
                                                : XT("Cleared.");
            m_cacheBytes = -1;
            measureCache();
            refreshCache();
        });
        worker->start();
    }

    // each setup step's status, and whether its buttons may run it now
    void refreshSetup()
    {
        using O = RunnerSpec::SetupStep::Outcome;
        const quint32 vendor = m_s.hardware.info().gpuVendorId;
        const bool installed = m_s.runners.isRunnable(m_spec.id);
        const bool busy = m_s.runnerSetup.running(m_spec.id);
        const QString inUse = m_s.runners.busyReason(m_spec.id);
        for (const SetupRow& r : std::as_const(m_setup)) {
            const auto it = std::find_if(m_spec.setup.cbegin(), m_spec.setup.cend(), [&r](const RunnerSpec::SetupStep& st) { return st.key == r.key; });
            if (it == m_spec.setup.cend())
                continue;
            const RunnerSpec::SetupStep& step = *it;
            const bool applies = RunnerSetup::applies(step, vendor);
            const RunnerSetup::State state = m_s.runnerSetup.state(m_spec.id, step.key);
            QString text = !applies ? XT("Not needed with this PC's GPU") : busy ? XT("Running\u2026") : RunnerSetup::describe(step, state);
            const bool problem = applies && !busy && state.outcome && !state.settled();
            if (problem && !state.line.isEmpty())
                text += QStringLiteral(" \u00B7 ") + state.line;
            r.status->setText(text);
            r.status->setRole(!applies || !state.outcome ? Theme::Role::Text3
                              : state.settled()          ? Theme::Role::Success
                              : state.outcome == O::Failed ? Theme::Role::Danger
                                                           : Theme::Role::Warning);
            const QString why = !installed ? XT("Install %1 first.").arg(m_spec.name)
                                : !inUse.isEmpty() ? inUse
                                : busy ? XT("It is running now.")
                                : !applies ? XT("This PC's GPU does not need it.")
                                           : QString();
            const QString admin = step.elevate == RunnerSpec::SetupStep::Elevate::Never
                                      ? QString()
                                      : XT(" Windows asks for administrator rights when it needs them; nothing runs as administrator otherwise.");
            r.apply->setEnabled(why.isEmpty());
            r.apply->setToolTip(why.isEmpty() ? XT("Runs %1's own command for it.%2").arg(m_spec.name, admin) : why);
            if (r.undo) {
                r.undo->setEnabled(why.isEmpty());
                r.undo->setToolTip(why.isEmpty() ? XT("Puts back what %1's own command changed.%2").arg(m_spec.name, admin) : why);
            }
        }
    }

    // what the last move or uninstall left to say; an error in danger
    void showNote(bool ok, const QString& message)
    {
        m_note->setText(message);
        m_note->setRole(ok ? Theme::Role::Text3 : Theme::Role::Danger);
        m_note->setVisible(!message.isEmpty());
    }

    Services& m_s;
    RunnerSpec m_spec;
    Button* m_chevron;
    Badge* m_attention;
    QWidget* m_owner = nullptr;
    QList<QWidget*> m_squeezed; // strip parts fitStrip() hid to give the name its width
    bool m_fitting = false;
    VersionLine* m_version;
    Button* m_rowAction;
    bool m_expanded = true; // the panel as built; refresh() closes it unless it is kept open
    Badge* m_recommended;
    Badge* m_precache;
    Badge* m_verify;
    Badge* m_status;
    Badge* m_default;
    Label* m_detail;
    Label* m_repo = nullptr;
    Label* m_mirror = nullptr;
    RunnerUi::TermsRow* m_terms = nullptr; // where the player stands with the runner's terms; null when it has none
    Label* m_mirrorCaption = nullptr;
    Label* m_summary = nullptr;
    Button* m_editSummary = nullptr;
    Button* m_makeDefault;
    Button* m_uninstall;
    Button* m_locate;
    Button* m_remove;
    Button* m_rebuild = nullptr;
    Button* m_cancel;
    Button* m_install;
    Button* m_location;
    Button* m_versions;
    Button* m_rollback;
    Button* m_executable;
    ElidedLabel* m_path = nullptr;
    Label* m_note;
    InfoNote* m_blocked = nullptr;
    QWidget* m_blockedHolder = nullptr;
    QString m_blockedTool;
    QString m_blockedBy;
    QWidget* m_steps;
    QWidget* m_stepsRule;
    QList<StepRow> m_rows;
    struct SetupRow {
        QString key;
        Label* status = nullptr;
        Button* apply = nullptr;
        Button* undo = nullptr;
    };
    QList<SetupRow> m_setup;
    Label* m_modStatus = nullptr;
    Label* m_cacheStatus = nullptr;
    Button* m_cacheBackup = nullptr;
    Button* m_cacheRestore = nullptr;
    Button* m_cacheClear = nullptr;
    Button* m_cacheCancel = nullptr;
    Button* m_driverOk = nullptr;
    bool m_cacheBusy = false;
    bool m_cacheNoteError = false;
    Job m_cacheJob = Job::Backup;
    qint64 m_cacheBytes = -1;
    QString m_cacheNote;
    QString m_cacheProgress;
    std::shared_ptr<std::atomic_bool> m_cacheStop;
    Button* m_modInstall = nullptr; // Move to the launcher
    bool m_modBusy = false;
    bool m_modNoteError = false;
    QString m_modNote;
    QList<PixelBar*> m_bars;
    QWidget* m_foot;
    Label* m_error;
    Button* m_log;
    int m_lastPhase = 0;
    RunnerManager::State m_lastState = RunnerManager::State::NotInstalled;
};

RunnersPage::RunnersPage(Services& services, QWidget* parent)
    : QWidget(parent)
    , m_s(services)
{
    const PageScaffold page = makePageScaffold(this, XT("Runners"));
    auto* find = new Button(XT("Find existing installs"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("search"));
    find->setObjectName(QStringLiteral("findExistingInstalls"));
    find->setToolTip(XT("Looks for runners you set up before XSEmu Reloaded, and the games and saves that go with them."));
    connect(find, &Button::clicked, this, [this] { openFoundInstalls(window(), m_s); });
    page.header->addAction(find);
    if (xsemuImportAvailable()) {
        auto* import = new Button(XT("Import from XSEmu"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("download"));
        import->setObjectName(QStringLiteral("xsemuImportButton"));
        import->setToolTip(XT("Copies the saves, cache, controls, mod menu settings and play time the original XSEmu launcher kept on this PC."));
        connect(import, &Button::clicked, this, [this] { openXsemuImport(window(), m_s); });
        page.header->addAction(import);
    }
    auto* add = new Button(XT("Add custom runner"), Button::Variant::Secondary, Button::Size::Small);
    add->setObjectName(QStringLiteral("addCustomRunner"));
    connect(add, &Button::clicked, this, [this] { openCustomRunnerDialog(window(), m_s); });
    page.header->addAction(add);
    // The installed runners' own repositories, asked on a click (and once at start): the results are
    // cached, and each card offers what is newer than the copy it has.
    auto* check = new Button(XT("Check for updates"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("refresh"));
    check->setObjectName(QStringLiteral("checkRunnerUpdates"));
    check->setToolTip(XT("Asks each installed runner's own repository, on GitHub or the forge it is on, for its newest release or commit. "
                                     "A runner shared on Fluxer, Discord or a website gets its new versions with the runner list. Nothing is installed without a click."));
    page.header->addAction(check);
    // the mock-up's header: the GPU said in the line under the title, not in a box among the buttons
    // (that box cut the buttons short at 1280 px in Spanish)
    page.header->setSubtitle(XT("Programs that can run your games. Your GPU: %1.").arg(m_s.hardware.gpuLabel()));
    page.header->subtitleLabel()->setObjectName(QStringLiteral("detectedGpu"));

    // where the runner list came from, with its Refresh, on the left; how old the cached update answers
    // are on the right; both small, above the cards
    auto* catalogLine = new Label({}, Label::Style::Caption, Theme::Role::Text3);
    catalogLine->setObjectName(QStringLiteral("runnerCatalogStatus"));
    auto* refreshList = new Button(XT("Refresh list"), Button::Variant::Ghost, Button::Size::Tiny, QStringLiteral("refresh"));
    refreshList->setObjectName(QStringLiteral("refreshRunnerCatalog"));
    refreshList->setToolTip(XT("Fetches the runner list from XSEmu's repository: new runners and newer pins. "
                                           "Then asks the installed runners' repositories for updates. Nothing is installed without a click."));
    auto* checked = new Label({}, Label::Style::Caption, Theme::Role::Text3);
    checked->setObjectName(QStringLiteral("runnerUpdateChecked"));
    checked->setAlignment(Qt::AlignRight);
    auto* checkedRow = new QHBoxLayout;
    checkedRow->setSpacing(6);
    checkedRow->addWidget(catalogLine, 0, Qt::AlignLeft | Qt::AlignVCenter);
    checkedRow->addWidget(refreshList, 0, Qt::AlignVCenter);
    checkedRow->addStretch(1);
    checkedRow->addWidget(checked, 0, Qt::AlignRight | Qt::AlignVCenter);
    page.content->addLayout(checkedRow);
    // a list entry left out, a list that was not used, or a saved list that could not be read: named
    auto* catalogNote = new InfoNote({}, Theme::Tone::Warning, QStringLiteral("warning"));
    catalogNote->setObjectName(QStringLiteral("runnerCatalogNotice"));
    catalogNote->hide();
    page.content->addWidget(catalogNote);
    const auto refreshCatalog = [this, catalogLine, refreshList, catalogNote] {
        const RunnerCatalogFetch& fetch = m_s.runners.catalogFetch();
        const Runners::CatalogState& state = Runners::catalogState();
        QString line;
        if (fetch.fetching())
            line = XT("Fetching the runner list...");
        else if (state.source == RunnerCatalog::Source::BuiltIn)
            line = XT("Runner list built into this launcher");
        else if (state.source == RunnerCatalog::Source::Cache)
            line = XT("Runner list saved %1").arg(Format::ago(state.at.toLocalTime()).toLower());
        else if (state.from.isEmpty())
            line = XT("Runner list fetched %1").arg(Format::ago(state.at.toLocalTime()).toLower());
        else
            line = XT("Runner list fetched %1 from %2").arg(Format::ago(state.at.toLocalTime()).toLower(), state.from);
        if (!fetch.fetching() && !fetch.error().isEmpty() && !fetch.rejected())
            line += XT(" \u00B7 couldn't refresh");
        catalogLine->setText(line);
        catalogLine->setToolTip(fetch.error());
        refreshList->setEnabled(!fetch.fetching());
        QStringList notes;
        if (fetch.rejected())
            notes << fetch.error();
        if (!state.problem.isEmpty())
            notes << state.problem;
        if (!state.skipped.isEmpty())
            notes << XT("Left out of the runner list: %1.").arg(state.skipped.join(QStringLiteral("; ")));
        catalogNote->setText(notes.join(QLatin1Char(' ')));
        catalogNote->setVisible(!notes.isEmpty());
    };
    refreshCatalog();
    connect(refreshList, &Button::clicked, this, [this] { m_s.runners.refreshCatalog(true); });
    connect(&m_s.runners, &RunnerManager::catalogStatusChanged, this, refreshCatalog);
    // What a source build needs from this PC, said before anyone starts a download: one notice naming
    // each missing tool and the runners it blocks, the pages that fix it, and Check again.
    m_toolRow = new QWidget;
    m_toolRow->setObjectName(QStringLiteral("toolchainRow"));
    auto* toolsBox = new QVBoxLayout(m_toolRow);
    toolsBox->setContentsMargins(0, 0, 0, 6);
    toolsBox->setSpacing(8);
    auto* toolLine = new QHBoxLayout;
    toolLine->setSpacing(10);
    m_toolNote = new InfoNote({}, Theme::Tone::Warning, QStringLiteral("warning"));
    m_toolNote->setObjectName(QStringLiteral("toolchainNotice"));
    toolLine->addWidget(m_toolNote, 1);
    m_toolCheck = new Button(XT("Check again"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("refresh"));
    m_toolCheck->setObjectName(QStringLiteral("checkToolchains"));
    m_toolCheck->setToolTip(XT("Asks this PC again whether the tools a source build needs are installed."));
    toolLine->addWidget(m_toolCheck, 0, Qt::AlignVCenter);
    toolsBox->addLayout(toolLine);
    m_toolLinks = new QWidget;
    m_toolLinkRow = new FlowLayout(8, 6);
    m_toolLinks->setLayout(m_toolLinkRow);
    toolsBox->addWidget(m_toolLinks);
    m_toolRow->hide();
    page.content->addWidget(m_toolRow);
    connect(m_toolCheck, &Button::clicked, this, [this] {
        m_toolCheck->setEnabled(false);
        m_toolCheck->setText(XT("Checking..."));
        m_s.toolchains.check(toolsNeeded());
    });
    connect(&m_s.toolchains, &Toolchains::changed, this, [this] {
        m_toolCheck->setEnabled(true);
        m_toolCheck->setText(XT("Check again"));
        refreshToolchains();
    });
    refreshToolchains();

    const auto head = [](const QString& title, Label** count) {
        auto* w = new QWidget;
        auto* h = new QHBoxLayout(w);
        h->setContentsMargins(0, 12, 0, 2);
        h->setSpacing(8);
        h->addWidget(new Label(title, Label::Style::RailTitle));
        *count = new Label({}, Label::Style::Number, Theme::Role::Text3);
        h->addWidget(*count);
        h->addStretch(1);
        return w;
    };
    m_installedHead = head(XT("On this PC"), &m_installedCount);
    m_availableHead = head(XT("Available to install"), &m_availableCount);
    m_noneHere = new Label(XT("None yet. Install one from the list below and it moves up here."), Label::Style::Small, Theme::Role::Text3);
    m_noneHere->setObjectName(QStringLiteral("noRunnersHere"));
    m_noneHere->setWordWrap(true);
    // every card open or every card shut, for both lists: open while any card is open, it shuts them
    m_expandAll = new Button({}, Button::Variant::Ghost, Button::Size::Tiny);
    m_expandAll->setObjectName(QStringLiteral("expandAllRunners"));
    static_cast<QHBoxLayout*>(m_installedHead->layout())->addWidget(m_expandAll, 0, Qt::AlignVCenter);
    connect(m_expandAll, &Button::clicked, this, [this] {
        if (anyExpanded()) {
            m_s.settings.setExpandedRunners({});
            return;
        }
        QStringList ids;
        for (const RunnerSpec* r : RunnerUi::displayOrder(m_s, m_busy))
            ids << r->id;
        m_s.settings.setExpandedRunners(ids);
    });
    m_list = new QVBoxLayout;
    m_list->setSpacing(10);
    page.content->addLayout(m_list);
    for (const RunnerSpec* runner : m_s.runners.specs()) {
        auto* card = new RunnerCard(m_s, *runner);
        card->openMods = [this] { emit manageMods(); };
        m_cards.insert(runner->id, card);
    }
    const Runners::Recommendation rec = RunnerUi::recommendation(m_s);
    auto* why = new Label(rec.reason, Label::Style::Caption, Theme::Role::Text2);
    why->setObjectName(QStringLiteral("recommendationReason"));
    why->setWordWrap(true);
    page.content->addSpacing(12);
    page.content->addWidget(why);
    auto* foot = new Label(XT("Pick a runner per game in its details. Community runners are projects by their authors, run as separate programs. "
                                          "XSEmu Reloaded installs the pinned version; when the runner's own repository has a newer release or commit, its card offers that update as a click."),
                           Label::Style::Caption, Theme::Role::Text3);
    foot->setWordWrap(true);
    page.content->addSpacing(4);
    page.content->addWidget(foot);
    page.content->addStretch(1);
    reorder();
    refreshExpandAll();

    const auto refreshChecked = [this, check, checked] {
        RunnerUpdate& updates = m_s.runners.updates();
        bool installed = false;
        for (const RunnerSpec* runner : m_s.runners.specs())
            installed = installed || (!runner->shipsWithLauncher() && m_s.runners.hasInstall(runner->id));
        const bool checking = updates.checking();
        check->setEnabled(!checking && installed);
        check->setText(checking ? XT("Checking...") : XT("Check for updates"));
        const QDateTime at = updates.checkedAt().toLocalTime();
        if (updates.failed()) {
            const QString ago = at.isValid() ? Format::ago(at) : QString();
            checked->setText(ago.isEmpty() ? XT("Couldn't check runner updates")
                                           : XT("Couldn't check runner updates \u00B7 last check %1").arg(ago));
        } else if (checking) {
            checked->setText(XT("Asking the runners' repositories for their newest releases and commits..."));
        } else if (at.isValid()) {
            const QString ago = Format::ago(at);
            checked->setText(ago == XT("Just now") ? XT("Runner updates checked just now")
                                                              : XT("Runner updates checked %1").arg(ago));
        } else {
            checked->setText(installed ? XT("Runner updates not checked yet") : XT("No runners installed yet"));
        }
        checked->setRole(updates.failed() ? Theme::Role::Text2 : Theme::Role::Text3);
        checked->setToolTip(updates.failed() ? updates.quietError() : QString());
    };
    refreshChecked();
    connect(check, &Button::clicked, this, [this] { m_s.runners.checkForUpdates(); });
    connect(&m_s.runners, &RunnerManager::updatesChanged, this, [this, refreshChecked] {
        refreshChecked();
        for (RunnerCard* c : std::as_const(m_cards))
            c->refresh();
        // an update makes a runner build again: what it needs may have changed with it
        refreshToolchains();
    });
    // the first install makes the button usable, and an uninstall can take the last one away
    connect(&m_s.runners, &RunnerManager::stateChanged, this, [refreshChecked](const QString&) { refreshChecked(); });
    connect(&m_s.runners, &RunnerManager::catalogChanged, this, [this, refreshChecked](const QString&) {
        refreshChecked();
        refreshToolchains();
    });

    connect(&m_s.runners, &RunnerManager::catalogChanged, this, [this](const QString& id) {
        // removed from the catalogue, or changed enough to need a new card: reorder() builds the one
        // the current spec calls for. deleteLater, because a card's own button may be what removed it.
        if (RunnerCard* card = m_cards.take(id)) {
            m_list->removeWidget(card);
            card->hide();
            card->deleteLater();
        }
        reorder();
    });
    connect(&m_s.runners, &RunnerManager::changed, this, [this](const QString& id) {
        if (installingId() != m_busy || onPc() != m_onPc)
            reorder();
        for (RunnerCard* c : std::as_const(m_cards))
            c->refresh();
        // installing or removing one changes which runners a build would wait on, so the notice and
        // the blocked cards are taken from the cached probe again rather than left as they were
        refreshToolchains();
        Q_UNUSED(id);
    });
    // a game or a pre-cache starting or ending changes what a runner may do (Uninstall waits for it)
    const auto refreshCards = [this] {
        for (RunnerCard* c : std::as_const(m_cards))
            c->refresh();
    };
    connect(&m_s.emulator, &EmulatorController::stateChanged, this, refreshCards);
    connect(&m_s.warmup, &WarmupController::stateChanged, this, refreshCards);
    connect(&m_s.settings, &AppSettings::changed, this, [this] {
        if (m_s.settings.defaultRunner() != m_main)
            reorder(); // the main runner changed: it goes first
        for (RunnerCard* c : std::as_const(m_cards))
            c->refresh();
        refreshExpandAll();
    });
    connect(&m_s.hardware, &HardwareMonitor::changed, this, [this, header = page.header, why] {
        header->setSubtitle(XT("Programs that can run your games. Your GPU: %1.").arg(m_s.hardware.gpuLabel()));
        why->setText(RunnerUi::recommendation(m_s).reason);
        reorder();
        for (RunnerCard* c : std::as_const(m_cards))
            c->refresh();
    });
}

bool RunnersPage::anyExpanded() const
{
    return std::any_of(m_cards.cbegin(), m_cards.cend(), [](const RunnerCard* c) { return c->expanded(); });
}

void RunnersPage::refreshExpandAll()
{
    const bool open = anyExpanded();
    m_expandAll->setText(open ? XT("Collapse all") : XT("Expand all"));
    m_expandAll->setIconName(open ? QStringLiteral("chevron-up") : QStringLiteral("chevron-down"));
}

QStringList RunnersPage::toolsNeeded() const
{
    QStringList out;
    for (const RunnerSpec* runner : m_s.runners.specs()) {
        for (const QString& tool : runner->requiredTools()) {
            if (!out.contains(tool))
                out << tool;
        }
    }
    return out;
}

void RunnersPage::refreshToolchains()
{
    // Only the runners that would build now: one already installed has nothing to compile, and its
    // card has no Install to disable.
    using S = RunnerManager::State;
    QList<RunnerTools> runners;
    for (const RunnerSpec* runner : m_s.runners.specs()) {
        const QStringList tools = runner->requiredTools();
        if (tools.isEmpty())
            continue;
        const S state = m_s.runners.status(runner->id).state;
        if (state == S::Installed || state == S::Installing || state == S::Missing)
            continue;
        runners.append(RunnerTools{runner->id, runner->name, tools});
    }
    const ToolchainReport report = m_s.toolchains.report();
    const ToolchainNotice notice = noticeFor(report, runners);
    m_toolNote->setText(notice.text);
    m_toolRow->setVisible(!notice.text.isEmpty());
    // the pages that fix what is missing, one link each; rebuilt only when that list changes, since
    // an install's progress runs this on every chunk and a button replaced mid-press loses its click
    if (notice.actions != m_toolLinkActions) {
        m_toolLinkActions = notice.actions;
        for (QWidget* w : std::as_const(m_toolLinkButtons)) {
            m_toolLinkRow->removeWidget(w);
            w->deleteLater();
        }
        m_toolLinkButtons.clear();
        for (const QString& action : notice.actions) {
            const QString label = action.section(QLatin1Char('|'), 0, 0);
            const QString url = action.section(QLatin1Char('|'), 1);
            if (url.isEmpty())
                continue;
            auto* link = new Button(XT("Get %1").arg(label), Button::Variant::Link, Button::Size::Tiny, QStringLiteral("external"));
            link->setObjectName(QStringLiteral("toolchainLink-") + label);
            connect(link, &Button::clicked, this, [url] { QDesktopServices::openUrl(QUrl(url)); });
            m_toolLinkRow->addWidget(link);
            m_toolLinkButtons << link;
        }
    }
    m_toolLinks->setVisible(!m_toolLinkButtons.isEmpty());
    // each blocked card says which tool it waits for, and its Install stays disabled until it lands
    for (RunnerCard* card : std::as_const(m_cards)) {
        QString why;
        if (notice.blockedIds.contains(card->runnerId())) {
            for (const RunnerSpec* runner : m_s.runners.specs()) {
                if (runner->id != card->runnerId())
                    continue;
                for (const QString& tool : runner->requiredTools()) {
                    const ToolCheck* check = report.find(tool);
                    if (check && check->state != ToolCheck::State::Ready) {
                        // short enough to sit under the card's actions without wrapping across the panel
                        const QString shortName = check->state == ToolCheck::State::MissingWindowsSdk
                                                      ? XT("the Windows SDK")
                                                      : tool == QLatin1String("msvc") ? XT("the C++ build tools") : check->name;
                        why = shortName;
                        break;
                    }
                }
                break;
            }
        }
        card->setBlockedBy(why);
    }
}

QString RunnersPage::installingId() const
{
    for (const RunnerSpec* runner : m_s.runners.specs())
        if (m_s.runners.status(runner->id).state == RunnerManager::State::Installing)
            return runner->id;
    return {};
}

QSet<QString> RunnersPage::onPc() const
{
    using S = RunnerManager::State;
    QSet<QString> out;
    for (const RunnerSpec* r : m_s.runners.specs()) {
        const S state = m_s.runners.status(r->id).state;
        if (r->shipsWithLauncher() || state == S::Installed || state == S::UpdateAvailable || state == S::Installing)
            out.insert(r->id);
    }
    return out;
}

void RunnersPage::reorder()
{
    m_busy = installingId();
    m_onPc = onPc();
    m_main = m_s.settings.defaultRunner();
    for (RunnerCard* c : std::as_const(m_cards))
        m_list->removeWidget(c);
    m_list->removeWidget(m_installedHead);
    m_list->removeWidget(m_noneHere);
    m_list->removeWidget(m_availableHead);
    QList<RunnerCard*> here;
    QList<RunnerCard*> available;
    for (const RunnerSpec* r : RunnerUi::displayOrder(m_s, m_busy)) {
        // a runner the catalogue gained after this page was built has no card yet
        auto card = m_cards.constFind(r->id);
        if (card == m_cards.cend()) {
            card = m_cards.insert(r->id, new RunnerCard(m_s, *r));
            (*card)->openMods = [this] { emit manageMods(); };
        }
        (m_onPc.contains(r->id) ? here : available) << *card;
    }
    m_installedCount->setText(QString::number(here.size()));
    // one that can no longer be installed keeps its card, which says why, and is not counted as available
    m_availableCount->setText(QString::number(std::count_if(available.cbegin(), available.cend(), [this](const RunnerCard* c) {
        return !m_s.runners.status(m_cards.key(const_cast<RunnerCard*>(c))).retired;
    })));
    m_list->addWidget(m_installedHead);
    m_list->addWidget(m_noneHere);
    m_noneHere->setVisible(here.isEmpty());
    m_installedCount->setVisible(!here.isEmpty());
    for (RunnerCard* c : std::as_const(here)) {
        m_list->addWidget(c);
        // adding a widget reparents (and hides) it: a card (re)built after the page was
        // shown stays invisible until it is shown again (an edited description rebuilds
        // its card)
        c->show();
    }
    m_availableHead->setVisible(!available.isEmpty());
    m_list->addWidget(m_availableHead);
    for (RunnerCard* c : std::as_const(available)) {
        m_list->addWidget(c);
        c->show();
    }
}
