#include "SavesPage.h"
#include "core/Language.h"

#include "PageScaffold.h"
#include "RunnerUi.h"
#include "app/Services.h"
#include "core/Format.h"
#include "core/Paths.h"
#include "core/SaveSnapshots.h"
#include "core/CloudFolders.h"

#include <QFileInfo>
#include "core/SaveArchive.h"
#include "core/SaveImport.h"
#include "core/SavePartidas.h"
#include <QTemporaryDir>
#include "core/SaveSync.h"
#include "pages/settings/SettingsKit.h"
#include "widgets/Badge.h"
#include "widgets/Button.h"
#include "widgets/Icon.h"
#include "widgets/Motion.h"
#include "widgets/Shell.h"
#include "widgets/Dialog.h"
#include "widgets/InfoNote.h"
#include "widgets/OfferLine.h"
#include "widgets/PageHeader.h"
#include "widgets/ProgressBlock.h"
#include "widgets/SegmentedControl.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"
#include <QLineEdit>
#include <QTimer>

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDesktopServices>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QThreadPool>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>
#include <utility>

namespace {

QString when(const QDateTime& time)
{
    if (!time.isValid())
        return XT("Time unknown");
    // the date and the time, always both: "10/12/26, 23:41"
    const QDateTime local = time.toLocalTime();
    return QLocale().toString(local.date(), QLocale::ShortFormat) + QStringLiteral(", ") + local.time().toString(QStringLiteral("HH:mm"));
}

Label* wrapped(const QString& text, Label::Style style = Label::Style::Small, Theme::Role role = Theme::Role::Text2)
{
    auto* label = new Label(text, style, role);
    label->setWordWrap(true);
    return label;
}

// One row of a runner's panel: a glyph tile, a title over a muted line, and trailing buttons. The
// row warms on hover.
class SaveRow : public QWidget {
public:
    SaveRow(const QString& icon, const QString& title, const QString& line)
        : m_hover(new Tween(this))
        , m_row(new QHBoxLayout(this))
    {
        setAttribute(Qt::WA_Hover);
        m_row->setContentsMargins(22, 12, 22, 12);
        m_row->setSpacing(12);
        auto* tile = new IconView(icon, Theme::Role::Text2, 16);
        tile->setFixedSize(16, 16);
        auto* box = new QWidget;
        box->setFixedSize(34, 34);
        auto* bl = new QHBoxLayout(box);
        bl->setContentsMargins(9, 9, 9, 9);
        bl->addWidget(tile);
        box->setObjectName(QStringLiteral("tile"));
        m_tile = box;
        m_row->addWidget(box);
        auto* text = new QVBoxLayout;
        text->setSpacing(2);
        text->addWidget(wrapped(title, Label::Style::SmallStrong, Theme::Role::Text));
        if (!line.isEmpty())
            text->addWidget(wrapped(line, Label::Style::Caption, Theme::Role::Text3));
        m_row->addLayout(text, 1);
        connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }
    void addButton(QWidget* w) { m_row->addWidget(w, 0, Qt::AlignVCenter); }

protected:
    void enterEvent(QEnterEvent*) override { m_hover->to(1); }
    void leaveEvent(QEvent*) override { m_hover->to(0); }
    void paintEvent(QPaintEvent*) override
    {
        const Palette& c = Theme::instance().palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (m_hover->value() > 0) {
            QColor fill = c.hover;
            fill.setAlphaF(fill.alphaF() * m_hover->value());
            QPainterPath area;
            area.addRect(rect());
            for (QWidget* w = parentWidget(); w; w = w->parentWidget()) {
                if (auto* panel = qobject_cast<Panel*>(w)) {
                    QPainterPath corners;
                    corners.addRoundedRect(QRectF(QRect(mapFrom(panel, QPoint(0, 0)), panel->size())).adjusted(1, 1, -1, -1), panel->radius() - 1, panel->radius() - 1);
                    area = area.intersected(corners);
                    break;
                }
            }
            p.fillPath(area, fill);
        }
        p.setPen(QPen(c.border, 1));
        p.setBrush(Motion::mix(c.surface, c.raised, m_hover->value()));
        p.drawRoundedRect(QRectF(m_tile->geometry()).adjusted(0.5, 0.5, -0.5, -0.5), 9, 9);
    }

private:
    Tween* m_hover;
    QHBoxLayout* m_row;
    QWidget* m_tile = nullptr;
};

QString installedGameVersion(const Library& library, const SaveTransfer::Title& title)
{
    QString version;
    for (const Game& game : library.games()) {
        if (game.titleId() != title.package || game.version.isEmpty())
            continue;
        if (!version.isEmpty() && version != game.version)
            return {};
        version = game.version;
    }
    return version;
}

}

SavesPage::SavesPage(Services& services, QWidget* parent)
    : QWidget(parent)
    , m_s(services)
    , m_tabs(new SegmentedControl({XT("Now"), XT("Copies"), XT("Export and import"), XT("Where they are")}))
    , m_rows(new QVBoxLayout)
    , m_copies(new QVBoxLayout)
    , m_places(new QVBoxLayout)
    , m_inventory(new QWidget)
    , m_rescan(new Button(XT("Refresh"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("refresh")))
    , m_import(new Button(XT("Import saves…"), Button::Variant::Primary, Button::Size::Small))
    , m_exportAll(new Button(XT("Export all saves…"), Button::Variant::Secondary, Button::Size::Small))
    , m_idleNote(wrapped({}, Label::Style::Small))
    , m_progress(new ProgressBlock)
{
    setObjectName(QStringLiteral("savesPage"));
    m_import->setObjectName(QStringLiteral("importSaves"));
    m_exportAll->setObjectName(QStringLiteral("exportAllSaves"));
    m_progress->setObjectName(QStringLiteral("saveOperation"));
    m_progress->setActionText({});
    auto page = makePageScaffold(this, XT("Saves"));
    m_header = page.header;
    m_game = SettingsKit::dropdown({}, {}, 240);
    m_game->setObjectName(QStringLiteral("savesGame"));
    page.header->addAction(m_game);
    syncTitles();
    connect(&m_s.library, &Library::gamesChanged, this, [this] {
        syncTitles();
        if (isVisible())
            refresh();
    });
    connect(m_game, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0 || index >= m_titles.size())
            return;
        m_title = m_titles.at(index);
        m_inventory->setEnabled(false); // the rows shown are the last title's until the new scan lands
        refresh();
    });
    page.header->addAction(m_rescan);
    m_tabs->setObjectName(QStringLiteral("savesTabs"));
    m_tabs->setAccessibleName(XT("Saves"));
    page.content->addWidget(m_tabs, 0, Qt::AlignLeft);
    connect(m_tabs, &SegmentedControl::currentChanged, this, [this](int i) { showTab(Tab(i)); });
    page.content->addWidget(m_idleNote);
    page.content->addWidget(m_progress);
    m_idleNote->hide();
    m_progress->hide();
    page.content->addWidget(m_inventory);
    page.content->addStretch();

    auto* stack = new QVBoxLayout(m_inventory);
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(0);
    const auto addPage = [this, stack](QVBoxLayout* rows) {
        auto* w = new QWidget;
        auto* v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(16);
        rows->setContentsMargins(0, 0, 0, 0);
        rows->setSpacing(16);
        v->addLayout(rows);
        w->setVisible(m_pages.isEmpty());
        stack->addWidget(w);
        m_pages << w;
        return v;
    };
    QVBoxLayout* now = addPage(m_rows);
    now->insertWidget(0, new InfoNote(XT("Saves are grouped by runner. Export a slot to share a ZIP or transfer it to another runner. "
                                                       "A matching target slot is backed up first. The launcher can’t read mission, completion or playtime from these saves.")));
    addPage(m_copies);
    auto* exchange = new QVBoxLayout;
    addPage(exchange);
    addPage(m_places);
    {
        auto* card = new Shell(XT("Export and import"), QStringLiteral("external"));
        card->setObjectName(QStringLiteral("savesExchange"));
        card->setCard(true);
        auto* out = new SaveRow(QStringLiteral("external"), XT("Export all saves"),
                                XT("One file with the saves of every runner, to keep or to take to another PC. Nothing is uploaded."));
        out->addButton(m_exportAll);
        auto* in = new SaveRow(QStringLiteral("save"), XT("Import saves"),
                               XT("From one of those files, a save ZIP or a folder. The saves here are copied first, and you choose what to do with each slot that is different."));
        in->addButton(m_import);
        card->body()->addWidget(out);
        card->body()->addWidget(Panel::rule());
        card->body()->addWidget(in);
        exchange->addWidget(card);
    }

    connect(m_rescan, &Button::clicked, this, &SavesPage::refresh);
    connect(m_import, &Button::clicked, this, &SavesPage::chooseImportSource);
    connect(m_exportAll, &Button::clicked, this, &SavesPage::exportAll);
    connect(&m_s.settings, &AppSettings::changed, this, [this](const QString& key) {
        if (isVisible() && (key == QLatin1String(AppSettings::Key::GameOverrides) || key == QLatin1String(AppSettings::Key::RunProfile)
                            || key == QLatin1String(AppSettings::Key::RunnerLocations) || key == QLatin1String(AppSettings::Key::RunnersFolder)))
            refresh();
    });
    connect(&m_s.runners, &RunnerManager::relocated, this, [this] {
        if (isVisible())
            refresh();
    });
    connect(&m_s.gate, &ProcessGate::changed, this, [this] {
        const bool blocked = !m_s.gate.isFree() && m_s.gate.owner() != ProcessGate::Owner::Saves;
        const bool external = m_s.gate.lastExternal().busy();
        m_idleNote->setText(blocked || external ? XT("Close the game or stop warm-up before working with saves.") : QString());
        m_idleNote->setVisible(blocked || external);
    });
}

QString SavesPage::runnerName(const QString& id) const
{
    const RunnerSpec* spec = m_s.runners.spec(id);
    // Custom runners can share a name and a description; the source tells them apart.
    if (spec)
        return RunnerUi::displayName(*spec, m_s.runners.specs());
    const QString retired = SaveTransfer::retiredName(id);
    return retired.isEmpty() ? id : retired;
}

void SavesPage::syncTitles()
{
    m_titles = SaveTransfer::titles(m_s.library.games());
    qsizetype index = m_titles.isEmpty() ? -1 : 0;
    for (qsizetype i = 0; m_title && i < m_titles.size(); ++i) {
        if (m_titles.at(i).package == m_title->package)
            index = i;
    }
    m_title = index < 0 ? std::nullopt : std::optional<SaveTransfer::Title>(m_titles.at(index));
    {
        const QSignalBlocker block(m_game);
        m_game->clear();
        for (const SaveTransfer::Title& title : m_titles)
            m_game->addItem(title.name, title.package);
        m_game->setCurrentIndex(int(index));
    }
    m_game->setVisible(m_titles.size() > 1);
    m_import->setEnabled(m_title.has_value() && !m_busy);
    m_exportAll->setEnabled(m_title.has_value() && !m_busy);
    m_header->setSubtitle(m_title && m_titles.size() == 1 ? m_title->name : XT("Saves for each runner, with backups and transfers"));
}

void SavesPage::showGame(const QString& titleId)
{
    for (qsizetype i = 0; i < m_titles.size(); ++i) {
        if (m_titles.at(i).package == titleId) {
            m_game->setCurrentIndex(int(i));
            return;
        }
    }
}

void SavesPage::showTab(Tab tab)
{
    m_tabs->setCurrentIndex(int(tab));
    for (int i = 0; i < m_pages.size(); ++i)
        m_pages.at(i)->setVisible(i == int(tab));
}

void SavesPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refresh();
}

void SavesPage::refresh()
{
    if (m_scanning || m_busy) {
        m_rescanPending = true;
        return;
    }
    if (!m_title) {
        render({});
        return;
    }
    m_scanning = true;
    m_rescan->setEnabled(false);
    const QPointer<SavesPage> self = this;
    const QString appData = Paths::launcherDataDir();
    const auto retired = SaveTransfer::retiredTargets(*m_title, m_s.settings, m_s.runners.specs());
    const auto targets = SaveTransfer::targets(*m_title, m_s.settings, m_s.runners.specs()) + retired;
    QThreadPool::globalInstance()->start([self, appData, targets, retiredCount = retired.size(), package = m_title->package] {
        QList<Inventory> inventory;
        for (qsizetype i = 0; i < targets.size(); ++i) {
            const auto& target = targets[i];
            Inventory runner;
            runner.target = target;
            if (target.format) {
                runner.entries = SaveStore::list(target.root, *target.format, &runner.warning);
                // a retired Core is a source only: no backup is ever restored into it
                if (i < targets.size() - retiredCount)
                    runner.backups = SaveTransfer::backups(target, appData);
            }
            inventory.append(std::move(runner));
        }
        QMetaObject::invokeMethod(qApp, [self, package, inventory = std::move(inventory)] {
            if (!self)
                return;
            self->m_scanning = false;
            self->m_rescan->setEnabled(!self->m_busy);
            // a scan of another title, or one a later change made stale, is never shown: its rows
            // would pair one title's slots with another title's destinations
            if (std::exchange(self->m_rescanPending, false) || !self->m_title || self->m_title->package != package) {
                self->refresh();
                return;
            }
            self->render(inventory);
            self->m_inventory->setEnabled(!self->m_busy);
        });
    });
}

void SavesPage::render(const QList<Inventory>& inventory)
{
    for (QVBoxLayout* rows : {m_rows, m_copies, m_places}) {
        while (QLayoutItem* item = rows->takeAt(0)) {
            delete item->widget();
            delete item;
        }
    }
    renderPlaces(inventory);
    if (!m_title) {
        auto* empty = wrapped(XT("No game in the library names its title id in its MicrosoftGame.config, so there are no save folders to look in. "
                                             "Add a game folder on the Library page."));
        empty->setObjectName(QStringLiteral("savesNoGame"));
        m_rows->addWidget(empty);
        return;
    }
    if (const auto sync = SaveSync::last(*m_title, Paths::launcherDataDir())) {
        const auto slot = [](const SaveSync::Outcome& o) { return o.display.isEmpty() ? o.container : QStringLiteral("%1 (%2)").arg(o.display, o.container); };
        QStringList parts;
        for (const SaveSync::Outcome& o : sync->copied)
            parts << XT("brought %1 over from %2%3").arg(slot(o), runnerName(o.from),
                                                                     o.replaced ? XT(", backing up the slot it replaced") : QString());
        for (const SaveSync::Outcome& o : sync->kept)
            parts << XT("kept its own %1").arg(slot(o));
        for (const SaveSync::Outcome& o : sync->deferred)
            parts << XT("left %1 for you to choose at Play (it changed in %2 too)").arg(slot(o), runnerName(o.from));
        for (const QString& error : sync->errors)
            parts << XT("couldn't sync %1").arg(error);
        if (!parts.isEmpty()) {
            auto* note = new InfoNote(XT("Automatic sync for %1, %2: %3.").arg(runnerName(sync->runner), when(sync->at), parts.join(QStringLiteral("; "))));
            note->setObjectName(QStringLiteral("saveSyncNote"));
            m_rows->addWidget(note);
        }
    }
    // XSEmu Reloaded: the runners with nothing to show share one card below, rather than a card each that says so
    QStringList without;
    for (const Inventory& runner : inventory) {
        const auto& target = runner.target;
        const qsizetype count = runner.entries.size();
        if (count == 0 && target.format && runner.warning.isEmpty() && m_s.runners.spec(target.runner)) {
            without << runnerName(target.runner);
            continue;
        }
        auto* card = new Shell(runnerName(target.runner), count > 0 ? QStringLiteral("runner-bold") : QStringLiteral("runner"));
        card->setObjectName(QStringLiteral("saveRunner-") + target.runner);
        card->setCard(true);
        card->addHeaderWidget(new Badge(!target.format ? XT("Unverified") : count == 1 ? XT("1 save")
                                        : XT("%1 saves").arg(count),
                                        !target.format ? Theme::Tone::Warning : count > 0 ? Theme::Tone::Success : Theme::Tone::Neutral, Badge::Kind::Chip));
        if (const RunnerSpec* spec = m_s.runners.spec(target.runner)) {
            if (Badge* vendor = RunnerUi::vendorBadge(*spec))
                card->addHeaderWidget(vendor);
        }
        QVBoxLayout* layout = card->body();
        const SaveTransfer::Title title = *m_title;
        const QString game = title.name;
        bool first = true;
        const auto add = [&](QWidget* w) {
            if (!std::exchange(first, false))
                layout->addWidget(Panel::rule());
            layout->addWidget(w);
        };
        const auto note = [&](const QString& text, Theme::Role role) {
            auto* label = wrapped(text, Label::Style::Small, role);
            label->setContentsMargins(22, 14, 22, 14);
            add(label);
        };
        const bool retired = !m_s.runners.spec(target.runner) && !SaveTransfer::retiredName(target.runner).isEmpty();
        if (retired && target.runner.startsWith(QLatin1String("found:")))
            note(XT("Saves of an install set up before XSEmu Reloaded. They stay where they are; the save sync reads them when a game starts, and you can transfer them to a runner."), Theme::Role::Text2);
        else if (retired)
            note(XT("This launcher no longer runs this runner. Its saves stay where they are; transfer them to a runner to keep playing."), Theme::Role::Text2);
        if (!target.format)
            note(XT("Saves and transfers for %1 aren’t verified for this runner yet.").arg(game.isEmpty() ? XT("this game") : game), Theme::Role::Text2);
        if (!runner.warning.isEmpty())
            note(runner.warning, Theme::Role::Warning);
        for (const SaveStore::Entry& entry : runner.entries) {
            auto* row = new SaveRow(QStringLiteral("save"), entry.display.isEmpty() ? entry.name : entry.display,
                                    XT("Slot %1  ·  %2  ·  %3").arg(entry.name, when(entry.modified), Format::bytes(entry.bytes)));
            auto* transfer = new Button(XT("Transfer…"), Button::Variant::Secondary, Button::Size::Tiny, QStringLiteral("refresh"));
            auto* exportButton = new Button(XT("Share ZIP…"), Button::Variant::Ghost, Button::Size::Tiny, QStringLiteral("external"));
            transfer->setObjectName(QStringLiteral("transferSave-") + target.runner + QLatin1Char('-') + entry.name);
            exportButton->setObjectName(QStringLiteral("exportSave-") + target.runner + QLatin1Char('-') + entry.name);
            row->addButton(transfer);
            row->addButton(exportButton);
            add(row);
            connect(exportButton, &Button::clicked, this, [this, title, target, entry] { exportZip(title, target, entry); });
            connect(transfer, &Button::clicked, this, [this, title, target, entry] {
                chooseTarget(title, XT("Transfer save"), XT("Copy slot %1 from %2. The source stays as it is.")
                             .arg(entry.name, this->runnerName(target.runner)), target.runner, [this, target, entry](SaveTransfer::Target dest) {
                    const QString appData = Paths::launcherDataDir();
                    runJob(XT("Transferring save"), XT("Transferred to %1.").arg(this->runnerName(dest.runner)),
                           {target.runner, dest.runner}, [target, entry, dest, appData](const Saves::Progress& progress) {
                        QString error;
                        const auto snapshot = SaveStore::read(target.root, *target.format, entry.name, &error);
                        if (snapshot)
                            SaveTransfer::install(dest, *snapshot, appData, progress, &error);
                        return error;
                    });
                });
            });
        }
        m_rows->addWidget(card);
    }
    if (!without.isEmpty()) {
        auto* card = new Shell(XT("No saves yet"), QStringLiteral("runner"));
        card->setObjectName(QStringLiteral("savesNoneYet"));
        card->setCard(true);
        auto* names = wrapped(without.join(QStringLiteral(", ")), Label::Style::Small, Theme::Role::Text2);
        names->setContentsMargins(22, 14, 22, 0);
        card->body()->addWidget(names);
        auto* how = wrapped(XT("Their saves show up here after you play with them."), Label::Style::Small, Theme::Role::Text3);
        how->setContentsMargins(22, 4, 22, 14);
        card->body()->addWidget(how);
        m_rows->addWidget(card);
    }
    // XSEmu Reloaded: the save history (SaveSnapshots): the copies taken before each session, by hand
    // or before a restore, newest first, each with its tag; the cloud folder's copies come back too
    const QString appData = Paths::launcherDataDir();
    // the copies from before (folders) get their zip, once; the folders stay as they were
    SaveSnapshots::migrateLegacy(appData, m_title->package, nullptr, nullptr);
    const QList<SaveSnapshots::Snapshot> snapshots = SaveSnapshots::list(appData, m_title->package);
    const QString cloud = m_s.settings.saveCloudFolder();
    if (!snapshots.isEmpty()) {
        auto* card = new Shell(XT("Save history"), QStringLiteral("clock"));
        card->setObjectName(QStringLiteral("saveSnapshots"));
        card->setCard(true);
        card->addHeaderWidget(new Badge(XT("Newest %1 kept").arg(m_s.settings.saveHistoryKeep()), Theme::Tone::Neutral, Badge::Kind::Chip));
        // a copy now, of the folder the newest copy of the whole folder came from
        SaveSnapshots::Snapshot newest = snapshots.first();
        for (const SaveSnapshots::Snapshot& s : snapshots) {
            if (s.part.isEmpty() && !s.saves.isEmpty()) {
                newest = s;
                break;
            }
        }
        const QString label = m_title->name;
        auto* now = new Button(XT("Copy now"), Button::Variant::Secondary, Button::Size::Tiny);
        now->setObjectName(QStringLiteral("snapshotNow"));
        card->addHeaderWidget(now);
        connect(now, &Button::clicked, this, [this, newest, appData, cloud, label] {
            const int keep = m_s.settings.saveHistoryKeep();
            runJob(XT("Copying the saves"), XT("A copy of the saves is in the history."), {newest.runner},
                   [newest, appData, cloud, keep, label](const Saves::Progress&) {
                QString error;
                SaveSnapshots::Snapshot made;
                if (!SaveSnapshots::take(appData, newest.game, newest.runner, newest.saves, QStringLiteral("manual"), &error, &made, keep, {}, label))
                    return error;
                if (!cloud.isEmpty() && !made.path.isEmpty())
                    SaveSnapshots::toCloud(made, cloud, &error);
                return error;
            });
        });
        // where the zips are: each copy is a .zip named with its date and time, to open or keep anywhere
        auto* folder = new Button(XT("Open folder"), Button::Variant::Ghost, Button::Size::Tiny);
        folder->setObjectName(QStringLiteral("snapshotFolder"));
        const QString folderPath = QDir(SaveSnapshots::root(appData)).filePath(m_title->package);
        folder->setToolTip(QDir::toNativeSeparators(folderPath));
        card->addHeaderWidget(folder);
        connect(folder, &Button::clicked, this, [folderPath] { QDesktopServices::openUrl(QUrl::fromLocalFile(folderPath)); });
        if (!cloud.isEmpty()) {
            auto* pull = new Button(XT("Get from the cloud folder"), Button::Variant::Ghost, Button::Size::Tiny);
            pull->setObjectName(QStringLiteral("snapshotPull"));
            pull->setToolTip(QDir::toNativeSeparators(SaveSnapshots::cloudRoot(cloud)));
            card->addHeaderWidget(pull);
            connect(pull, &Button::clicked, this, [this, appData, cloud, game = newest.game, runner = newest.runner] {
                runJob(XT("Getting copies from the cloud folder"), XT("The history has the copies the cloud folder held."), {runner},
                       [appData, cloud, game](const Saves::Progress&) {
                    QString error;
                    int copied = 0;
                    SaveSnapshots::pullFromCloud(appData, cloud, game, &copied, &error);
                    return error;
                });
            });
        }
        QVBoxLayout* layout = card->body();
        bool first = true;
        // another PC that played after this one, from the copies the cloud folder brought back
        for (const SaveSnapshots::CloudNotice& n : SaveSnapshots::cloudNotices(appData, m_title->package)) {
            const QString text = n.conflict
                ? XT("%1 and this PC took turns playing with %2: neither has every session. %1's newest copy is from %3; restore the one you want to keep, after copying this PC's with Copy now.")
                      .arg(n.host, n.runner, when(n.theirs))
                : XT("%1 played with %2 after this PC: its newest copy is from %3. Restore it to carry on where you left off there.")
                      .arg(n.host, n.runner, when(n.theirs));
            auto* notice = wrapped(text, Label::Style::Small, n.conflict ? Theme::Role::Warning : Theme::Role::Text2);
            notice->setObjectName(n.conflict ? QStringLiteral("cloudConflict") : QStringLiteral("cloudNewer"));
            notice->setContentsMargins(22, 14, 22, 14);
            if (!std::exchange(first, false))
                layout->addWidget(Panel::rule());
            layout->addWidget(notice);
        }
        // XSEmu Reloaded: OneDrive offered once as the cloud folder, while none is chosen; until it is
        // answered it stays through this run's refreshes
        const QString oneDrive = qEnvironmentVariable("OneDrive");
        bool cloudOffered = false;
        if (cloud.isEmpty() && !oneDrive.isEmpty() && QFileInfo(oneDrive).isDir()
            && (m_cloudOfferLive || !m_s.settings.offered(QStringLiteral("saveCloud")))) {
            cloudOffered = true;
            m_s.settings.setOffered(QStringLiteral("saveCloud"));
            m_cloudOfferLive = true;
            auto* offer = new OfferLine(XT("OneDrive is on this PC. Keep a copy of each of these there too, so another PC can bring them back?"),
                                        XT("Use OneDrive"));
            offer->setObjectName(QStringLiteral("saveCloudOffer"));
            offer->setContentsMargins(22, 10, 22, 10);
            if (!std::exchange(first, false))
                layout->addWidget(Panel::rule());
            layout->addWidget(offer);
            connect(offer, &OfferLine::accepted, this, [this, oneDrive] {
                m_cloudOfferLive = false;
                m_s.settings.setSaveCloudFolder(oneDrive);
                QTimer::singleShot(0, this, &SavesPage::refresh);
            });
            connect(offer, &OfferLine::declined, this, [this] {
                m_cloudOfferLive = false;
                QTimer::singleShot(0, this, &SavesPage::refresh); // Google Drive's line, if it has one, comes next
            });
        }
        // XSEmu Reloaded: then Google Drive for desktop, the same way, once (CloudFolders::googleDrive,
        // read from this PC only, and only while no cloud folder is chosen and this line is still owed)
        if (cloud.isEmpty() && !cloudOffered && (m_googleOfferLive || !m_s.settings.offered(QStringLiteral("saveCloudGoogle")))) {
            const QString myDrive = CloudFolders::googleDrive();
            if (!myDrive.isEmpty()) {
                m_s.settings.setOffered(QStringLiteral("saveCloudGoogle"));
                m_googleOfferLive = true;
                auto* offer = new OfferLine(XT("Google Drive is on this PC. Keep a copy of each of these there too, so another PC can bring them back?"),
                                            XT("Use Google Drive"));
                offer->setObjectName(QStringLiteral("saveCloudGoogleOffer"));
                offer->setToolTip(QDir::toNativeSeparators(CloudFolders::proposedIn(myDrive)));
                offer->setContentsMargins(22, 10, 22, 10);
                if (!std::exchange(first, false))
                    layout->addWidget(Panel::rule());
                layout->addWidget(offer);
                connect(offer, &OfferLine::accepted, this, [this, myDrive, layout] {
                    m_googleOfferLive = false;
                    const QString proposed = CloudFolders::proposedIn(myDrive);
                    if (!QDir().mkpath(proposed)) {
                        auto* why = wrapped(XT("Could not make %1.").arg(QDir::toNativeSeparators(proposed)), Label::Style::Small, Theme::Role::Warning);
                        why->setObjectName(QStringLiteral("saveCloudGoogleError"));
                        why->setContentsMargins(22, 10, 22, 10);
                        layout->addWidget(why);
                        return;
                    }
                    m_s.settings.setSaveCloudFolder(proposed);
                    QTimer::singleShot(0, this, &SavesPage::refresh);
                });
                connect(offer, &OfferLine::declined, this, [this] { m_googleOfferLive = false; });
            }
        }
        for (const SaveSnapshots::Snapshot& snap : snapshots) {
            if (!std::exchange(first, false))
                layout->addWidget(Panel::rule());
            const QString what = snap.reason == QLatin1String("restore")   ? XT("Before a restore")
                                 : snap.reason == QLatin1String("manual")    ? XT("Copied by hand")
                                 : snap.reason == QLatin1String("import")    ? XT("Before the import")
                                 : snap.reason == QLatin1String("uninstall") ? XT("Before uninstalling")
                                 : snap.reason == QLatin1String("xsemu")     ? XT("XSEmu original")
                                                                             : XT("Before a session");
            QString title = XT("%1 with %2").arg(what, runnerName(snap.runner));
            // one save of XSEmu: its own name (the folder of that save)
            if (!snap.part.isEmpty())
                title += QStringLiteral("  ·  ") + snap.part.section(QLatin1Char('/'), -1).section(QLatin1Char('~'), 0, 0);
            if (!snap.tag.isEmpty())
                title = QStringLiteral("“%1”  ·  %2").arg(snap.tag, title);
            QString detail = XT("%1  ·  %2").arg(when(snap.at), Format::bytes(snap.bytes));
            if (snap.reason == QLatin1String("xsemu"))
                detail = XT("Saved %1  ·  %2").arg(when(snap.at), Format::bytes(snap.bytes));
            if (snap.pinned)
                detail += QStringLiteral("  ·  ") + XT("kept");
            if (!snap.legacy)
                detail += QStringLiteral("  ·  ") + QFileInfo(snap.path).fileName();
            auto* row = new SaveRow(snap.pinned ? QStringLiteral("save") : QStringLiteral("clock"), title, detail);
            row->setToolTip(QDir::toNativeSeparators(snap.path));
            auto* tag = new Button(XT("Tag"), Button::Variant::Ghost, Button::Size::Tiny);
            tag->setObjectName(QStringLiteral("tagSnapshot-") + QFileInfo(snap.path).fileName());
            row->addButton(tag);
            auto* restore = new Button(XT("Restore"), Button::Variant::Secondary, Button::Size::Tiny);
            restore->setObjectName(QStringLiteral("restoreSnapshot-") + QFileInfo(snap.path).fileName());
            row->addButton(restore);
            layout->addWidget(row);
            connect(tag, &Button::clicked, this, [this, snap] { tagSnapshot(snap); });
            connect(restore, &Button::clicked, this, [this, snap, appData] {
                const auto go = [this, snap, appData](bool withSettings) {
                    runJob(XT("Restoring the saves"), XT("The saves are as they were %1. What was there is kept as a copy too.").arg(when(snap.at)),
                           {snap.runner}, [snap, appData, withSettings](const Saves::Progress&) {
                        QString error;
                        SaveSnapshots::restore(appData, snap, &error, withSettings);
                        return error;
                    });
                };
                if (snap.extra.isEmpty()) {
                    go(false);
                    return;
                }
                // the saves and the runner's settings are separate: the settings come back only when asked for
                auto* dialog = new Dialog(window(), 440);
                dialog->setTitle(XT("Restore the saves"));
                dialog->body()->addWidget(wrapped(XT("Only the saves go back. What is there now is copied first, so the restore can be undone.")));
                auto* settingsRow = new QHBoxLayout;
                auto* alsoSettings = new Toggle;
                alsoSettings->setObjectName(QStringLiteral("restoreWithSettings"));
                settingsRow->addWidget(alsoSettings);
                settingsRow->addWidget(wrapped(XT("Also restore the runner's settings from that day")), 1);
                dialog->body()->addLayout(settingsRow);
                auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary);
                auto* ok = new Button(XT("Restore"), Button::Variant::Primary);
                dialog->addButton(cancel);
                dialog->addButton(ok);
                connect(cancel, &Button::clicked, dialog, &Dialog::dismiss);
                connect(ok, &Button::clicked, this, [dialog, alsoSettings, go] {
                    const bool with = alsoSettings->isChecked();
                    dialog->dismiss();
                    go(with);
                });
                dialog->open();
            });
        }
        m_copies->addWidget(card);
    }
    renderSlotCopies(inventory);
    if (m_copies->count() == 0) // isEmpty() is also true while its page is not on screen
        m_copies->addWidget(new InfoNote(XT("No copies yet. One is made before each session, before a save is replaced and before an import.")));
}

// The copy of one slot kept when a transfer, an import or the sync replaced it, newest first
void SavesPage::renderSlotCopies(const QList<Inventory>& inventory)
{
    struct Copy {
        SaveTransfer::Target target;
        SaveTransfer::Backup backup;
    };
    QList<Copy> copies;
    for (const Inventory& runner : inventory) {
        for (const auto& backup : runner.backups)
            copies.append({runner.target, backup});
    }
    if (copies.isEmpty())
        return;
    std::stable_sort(copies.begin(), copies.end(), [](const Copy& a, const Copy& b) { return a.backup.modified > b.backup.modified; });
    auto* card = new Shell(XT("Copies of single slots"), QStringLiteral("save"));
    card->setObjectName(QStringLiteral("slotCopies"));
    card->setCard(true);
    bool first = true;
    for (const Copy& copy : std::as_const(copies)) {
        const SaveTransfer::Target target = copy.target;
        const SaveTransfer::Backup backup = copy.backup;
        auto* row = new SaveRow(QStringLiteral("clock"),
                                (backup.slot.isEmpty() ? XT("Backup") : XT("Backup of slot %1").arg(backup.slot)) + QStringLiteral("  ·  ") + runnerName(target.runner),
                                XT("Made %1, before a save replaced it").arg(when(backup.modified)));
        auto* restore = new Button(XT("Restore"), Button::Variant::Secondary, Button::Size::Tiny);
        restore->setObjectName(QStringLiteral("restoreSave-") + target.runner);
        row->addButton(restore);
        if (!std::exchange(first, false))
            card->body()->addWidget(Panel::rule());
        card->body()->addWidget(row);
        connect(restore, &Button::clicked, this, [this, target, backup] {
            const QString appData = Paths::launcherDataDir();
            runJob(XT("Restoring backup"), XT("Restored backup to %1.").arg(this->runnerName(target.runner)),
                   {target.runner}, [target, backup, appData](const Saves::Progress& progress) {
                QString error;
                SaveTransfer::restore(target, backup, appData, progress, &error);
                return error;
            });
        });
    }
    m_copies->addWidget(card);
}

// Every folder the page reads or writes, with what it is for
void SavesPage::renderPlaces(const QList<Inventory>& inventory)
{
    auto* card = new Shell(XT("Where they are"), QStringLiteral("folder"));
    card->setObjectName(QStringLiteral("savePlaces"));
    card->setCard(true);
    bool first = true;
    const auto add = [&](const QString& icon, const QString& name, const QString& role, const QString& folder) {
        const QString path = QDir::toNativeSeparators(QDir::cleanPath(folder));
        const bool there = QFileInfo(folder).isDir();
        auto* row = new SaveRow(icon, name + QStringLiteral("  ·  ") + (there ? role : XT("No folder yet")), path);
        row->setToolTip(path);
        if (there) {
            auto* open = new Button(XT("Open folder"), Button::Variant::Ghost, Button::Size::Tiny);
            row->addButton(open);
            connect(open, &Button::clicked, this, [folder] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder)); });
        }
        if (!std::exchange(first, false))
            card->body()->addWidget(Panel::rule());
        card->body()->addWidget(row);
    };
    for (const Inventory& runner : inventory) {
        const QString saves = SaveSnapshots::savesFolder(runner.target.root);
        const bool source = !m_s.runners.spec(runner.target.runner);
        add(QStringLiteral("runner"), runnerName(runner.target.runner), source ? XT("Only read") : XT("Played and saved here"),
            saves.isEmpty() ? runner.target.root : saves);
    }
    const QString appData = Paths::launcherDataDir();
    add(QStringLiteral("clock"), XT("Save history"), XT("Copies of the launcher"), SaveSnapshots::root(appData));
    add(QStringLiteral("save"), XT("Copies of single slots"), XT("Copies of the launcher"), QDir(appData).filePath(QStringLiteral("save-backups")));
    if (const QString cloud = m_s.settings.saveCloudFolder(); !cloud.isEmpty())
        add(QStringLiteral("external"), XT("Cloud folder"), XT("Copies of the launcher"), SaveSnapshots::cloudRoot(cloud));
    m_places->addWidget(card);
}

void SavesPage::exportZip(const SaveTransfer::Title& title, const SaveTransfer::Target& source, const SaveStore::Entry& entry)
{
    QString path = QFileDialog::getSaveFileName(window(), XT("Share a save as ZIP"),
                                                QDir::home().filePath(QStringLiteral("XSEmu-save.zip")), QStringLiteral("ZIP archives (*.zip)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive))
        path += QStringLiteral(".zip");
    const QString version = installedGameVersion(m_s.library, title);
    runJob(XT("Creating share ZIP"), XT("ZIP saved. Share the file only with people you trust."),
           {source.runner}, [source, entry, path, version](const Saves::Progress& progress) {
        QString error;
        const auto snapshot = SaveStore::read(source.root, *source.format, entry.name, &error);
        if (snapshot)
            SaveArchive::write(path, {source.runner, version, *snapshot}, progress, &error);
        return error;
    });
}

void SavesPage::exportAll()
{
    if (!m_title)
        return;
    const SaveTransfer::Title title = *m_title;
    auto* dialog = new Dialog(window(), 460);
    dialog->setTitle(XT("Export all saves"));
    dialog->body()->addWidget(wrapped(XT("One file with the saves of every runner. Share it only with people you trust: it holds the saves as they are. Nothing is uploaded and the saves stay where they are.")));
    auto* row = new QHBoxLayout;
    auto* settings = new Toggle;
    settings->setObjectName(QStringLiteral("exportWithSettings"));
    row->addWidget(settings);
    row->addWidget(wrapped(XT("Also include the runner's settings (kept apart from the saves)")), 1);
    dialog->body()->addLayout(row);
    auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary);
    auto* ok = new Button(XT("Export…"), Button::Variant::Primary);
    dialog->addButton(cancel);
    dialog->addButton(ok);
    connect(cancel, &Button::clicked, dialog, &Dialog::dismiss);
    connect(ok, &Button::clicked, this, [this, dialog, settings, title] {
        const bool withSettings = settings->isChecked();
        dialog->dismiss();
        QString path = QFileDialog::getSaveFileName(window(), XT("Export all saves"),
                                                    QDir::home().filePath(SavePartidas::suggestedName(title.name, QDateTime::currentDateTime())),
                                                    QStringLiteral("Saves (*.xsemu-partidas)"));
        if (path.isEmpty())
            return;
        if (!path.endsWith(QLatin1String(SavePartidas::kExtension), Qt::CaseInsensitive))
            path += QLatin1String(SavePartidas::kExtension);
        QList<SavePartidas::Source> sources;
        QStringList involved;
        for (const auto& target : SaveTransfer::targets(title, m_s.settings, m_s.runners.specs())) {
            const QString saves = SaveSnapshots::savesFolder(target.root);
            if (!target.format || saves.isEmpty())
                continue;
            sources.append({target.runner, runnerName(target.runner),
                            *target.format == SaveStore::Format::Core ? QStringLiteral("core") : QStringLiteral("victory"),
                            QFileInfo(saves).absolutePath()});
            involved << target.runner;
        }
        const SavePartidas::Game game{title.package, title.id, title.name};
        runJob(XT("Exporting all saves"), XT("File saved. Share it only with people you trust."), involved,
               [game, sources, path, withSettings](const Saves::Progress&) {
            QString error;
            SavePartidas::write(path, game, QStringLiteral(XSEMU_VERSION), sources, withSettings, &error);
            return error;
        });
    });
    dialog->open();
}

void SavesPage::chooseImportSource()
{
    auto* dialog = new Dialog(window(), 480);
    dialog->setTitle(XT("Import saves"));
    dialog->body()->addWidget(wrapped(XT("Choose a save ZIP or folder from XSEmu, a community-runtime runner, or Xbox connected storage. The launcher detects the format and leaves the source untouched.")));
    auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary);
    auto* folder = new Button(XT("Choose folder…"), Button::Variant::Secondary);
    auto* zip = new Button(XT("Choose ZIP…"), Button::Variant::Primary);
    dialog->addButton(cancel);
    dialog->addButton(folder);
    dialog->addButton(zip);
    connect(cancel, &Button::clicked, dialog, &Dialog::dismiss);
    connect(folder, &Button::clicked, this, [this, dialog] {
        dialog->dismiss();
        importSaves(true);
    });
    connect(zip, &Button::clicked, this, [this, dialog] {
        dialog->dismiss();
        importSaves(false);
    });
    dialog->open();
}

void SavesPage::importSaves(bool folder)
{
    const QString path = folder ? QFileDialog::getExistingDirectory(window(), XT("Choose a save folder"))
                                : QFileDialog::getOpenFileName(window(), XT("Choose a save ZIP"), {}, QStringLiteral("Saves (*.zip *.xsemu-partidas)"));
    if (!path.isEmpty())
        importFrom(path);
}

struct SavesPage::Incoming {
    struct Conflict {
        Saves::Snapshot theirs;
        QDateTime mine; // invalid: this PC's could not be read
    };
    QList<Saves::Snapshot> fresh; // slots this PC does not have
    QList<Conflict> conflicts;    // slots it has, and different
    int same = 0;                 // slots it has already
};

void SavesPage::importFrom(const QString& path)
{
    if (!m_title)
        return;
    chooseTarget(*m_title, XT("Import saves"), XT("Choose which runner gets the save slots found in this source."), {},
                 [this, path, title = *m_title](SaveTransfer::Target target) {
        const auto incoming = std::make_shared<Incoming>();
        runJob(XT("Reading saves"), {}, {target.runner}, [target, path, incoming](const Saves::Progress& progress) {
            QString error;
            // a saves file of this launcher (.xsemu-partidas): checked whole, then the saves of the runner chosen
            // (or the first one in it) are read from the unpacked copy; its settings files are never applied
            QTemporaryDir unpacked;
            QString source = path;
            bool dated = true;
            if (path.endsWith(QLatin1String(SavePartidas::kExtension), Qt::CaseInsensitive)) {
                SavePartidas::Opened opened;
                if (!unpacked.isValid())
                    return XT("Could not make a scratch folder.");
                if (!SavePartidas::open(path, unpacked.filePath(QStringLiteral("x")), &opened, &error))
                    return error;
                source = opened.runners.first().saves;
                dated = opened.runners.first().dated;
                for (const auto& r : opened.runners) {
                    if (r.runner == target.runner) {
                        source = r.saves;
                        dated = r.dated;
                    }
                }
            }
            auto saves = SaveImport::read(source, progress, &error);
            if (!saves)
                return error;
            for (auto& save : *saves) {
                if (!dated)
                    save.modified = {}; // unpacked just now: that is not when it was saved
                if (!SaveStore::exists(target.root, *target.format, save.name)) {
                    incoming->fresh.append(save);
                    continue;
                }
                QString unread;
                const auto mine = SaveStore::read(target.root, *target.format, save.name, &unread);
                if (mine && mine->display == save.display && mine->blobs == save.blobs)
                    ++incoming->same;
                else
                    incoming->conflicts.append({save, mine ? mine->modified : QDateTime()});
            }
            return QString();
        }, [this, title, target, incoming] {
            if (incoming->conflicts.isEmpty())
                installSaves(title, target, incoming->fresh, incoming->same);
            else
                chooseConflicts(title, target, incoming);
        });
    });
}

// The slots this PC has and are different: the newest is marked and chosen, and nothing is written until
// Continue.
void SavesPage::chooseConflicts(const SaveTransfer::Title& title, const SaveTransfer::Target& target, const std::shared_ptr<Incoming>& incoming)
{
    auto* dialog = new Dialog(window(), 520);
    dialog->setObjectName(QStringLiteral("saveConflicts"));
    dialog->setTitle(XT("These slots are different here"));
    dialog->body()->addWidget(wrapped(XT("Choose which one %1 keeps for each slot. The newest is marked when both dates are known. What is here is copied first, and the file is not changed.")
                                          .arg(runnerName(target.runner))));
    auto picks = std::make_shared<QList<SegmentedControl*>>();
    for (const Incoming::Conflict& c : std::as_const(incoming->conflicts)) {
        // with a date missing nothing is called newer, and what is here stays unless the player says so
        const bool both = c.theirs.modified.isValid() && c.mine.isValid();
        const bool theirsNewer = both && c.theirs.modified > c.mine;
        const bool mineNewer = both && c.mine > c.theirs.modified;
        const auto dated = [](const QString& line, bool newest) { return newest ? line + QStringLiteral("  ·  ") + XT("the newest") : line; };
        dialog->body()->addSpacing(10);
        auto* row = new QHBoxLayout;
        row->setSpacing(12);
        auto* text = new QVBoxLayout;
        text->setSpacing(2);
        text->addWidget(wrapped(c.theirs.display.isEmpty() ? c.theirs.name : c.theirs.display, Label::Style::SmallStrong, Theme::Role::Text));
        text->addWidget(wrapped(dated(XT("In the file: %1").arg(when(c.theirs.modified)), theirsNewer), Label::Style::Caption,
                                theirsNewer ? Theme::Role::Text : Theme::Role::Text3));
        text->addWidget(wrapped(dated(XT("On this PC: %1").arg(when(c.mine)), mineNewer), Label::Style::Caption,
                                mineNewer ? Theme::Role::Text : Theme::Role::Text3));
        row->addLayout(text, 1);
        auto* pick = new SegmentedControl({XT("The file's"), XT("Mine")});
        pick->setObjectName(QStringLiteral("saveConflict-") + c.theirs.name);
        pick->setAccessibleName(c.theirs.display.isEmpty() ? c.theirs.name : c.theirs.display);
        pick->setCurrentIndex(theirsNewer ? 0 : 1);
        row->addWidget(pick, 0, Qt::AlignVCenter);
        dialog->body()->addLayout(row);
        *picks << pick;
    }
    auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary);
    auto* go = new Button(XT("Continue"), Button::Variant::Primary);
    go->setObjectName(QStringLiteral("importChosenSaves"));
    dialog->addButton(cancel);
    dialog->addButton(go);
    connect(cancel, &Button::clicked, dialog, &Dialog::dismiss);
    connect(go, &Button::clicked, this, [this, dialog, picks, incoming, title, target] {
        QList<Saves::Snapshot> chosen = incoming->fresh;
        qsizetype left = incoming->same;
        for (qsizetype i = 0; i < picks->size(); ++i) {
            if (picks->at(i)->currentIndex() == 0)
                chosen.append(incoming->conflicts.at(i).theirs);
            else
                ++left;
        }
        dialog->dismiss();
        installSaves(title, target, chosen, left);
    });
    dialog->open();
}

void SavesPage::installSaves(const SaveTransfer::Title& title, const SaveTransfer::Target& target, const QList<Saves::Snapshot>& saves, qsizetype left)
{
    const QString appData = Paths::launcherDataDir();
    const QString done = saves.isEmpty() ? XT("Nothing was changed: the saves of %1 stay as they were.").arg(runnerName(target.runner))
                         : left == 0     ? XT("Imported to %1.").arg(runnerName(target.runner))
                                         : XT("Imported to %1. Slots put in: %2. Left as they were: %3.").arg(runnerName(target.runner)).arg(saves.size()).arg(left);
    runJob(XT("Importing saves"), done, {target.runner}, [target, saves, appData, title](const Saves::Progress&) {
        QString error;
        if (saves.isEmpty())
            return error;
        // the saves as they are now go to the history first; if that fails, nothing is imported
        const QString folder = SaveSnapshots::savesFolder(target.root);
        if (!folder.isEmpty() && !SaveSnapshots::take(appData, title.package, target.runner, folder, QStringLiteral("import"), &error,
                                                      nullptr, SaveSnapshots::kKeep, {}, title.name))
            return error;
        qsizetype imported = 0;
        for (const auto& save : saves) {
            if (!SaveTransfer::install(target, save, appData, {}, &error))
                return imported == 0 ? error : XT("Import stopped after %1 of %2 slots: %3").arg(imported).arg(saves.size()).arg(error);
            ++imported;
        }
        return QString();
    });
}

void SavesPage::chooseTarget(const SaveTransfer::Title& game, const QString& title, const QString& description, const QString& excludedRunner,
                             std::function<void(SaveTransfer::Target)> choose)
{
    auto* dialog = new Dialog(window(), 480);
    dialog->setTitle(title);
    dialog->body()->addWidget(wrapped(description));
    QList<SaveTransfer::Target> destinations;
    QList<QPair<QString, QVariant>> names;
    for (const auto& target : SaveTransfer::targets(game, m_s.settings, m_s.runners.specs())) {
        if (target.format && target.runner != excludedRunner) {
            destinations.append(target);
            names.append({this->runnerName(target.runner), target.runner});
        }
    }
    auto* combo = SettingsKit::dropdown(names, names.value(0).second, 240);
    combo->setObjectName(QStringLiteral("saveDestination"));
    {
        // The popup does not ellipsize long rows on its own, so cap them here;
        // the full name stays in the tooltip. 560 px fits the usual popup.
        const QFontMetrics fm(combo->font());
        for (int i = 0; i < combo->count(); ++i) {
            const QString full = combo->itemText(i);
            const QString short_ = fm.elidedText(full, Qt::ElideRight, 560);
            if (short_ != full) {
                combo->setItemText(i, short_);
                combo->setItemData(i, full, Qt::ToolTipRole);
            }
        }
    }
    dialog->body()->addWidget(combo);
    dialog->body()->addWidget(new InfoNote(XT("If the runner has a matching slot, the launcher verifies a backup before replacing it.")));
    auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary);
    auto* apply = new Button(XT("Continue"), Button::Variant::Primary);
    apply->setObjectName(QStringLiteral("continueSaveOperation"));
    apply->setEnabled(!destinations.isEmpty());
    dialog->addButton(cancel);
    dialog->addButton(apply);
    connect(cancel, &Button::clicked, dialog, &Dialog::dismiss);
    connect(apply, &Button::clicked, dialog, [dialog, combo, destinations, choose = std::move(choose)] {
        const int index = combo->currentIndex();
        if (index < 0 || index >= destinations.size())
            return;
        const auto destination = destinations.at(index);
        dialog->dismiss();
        choose(destination);
    });
    dialog->open();
}

void SavesPage::runJob(const QString& title, const QString& success, const QStringList& involved, Job job, std::function<void()> then)
{
    if (m_busy)
        return;
    QString why = m_s.gate.blockedReason(ProcessGate::Action::LaunchGame);
    for (const QString& runner : involved) {
        if (!why.isEmpty())
            break;
        why = m_s.runners.busyReason(runner);
    }
    m_progress->setTitle(title);
    m_progress->setNote({});
    m_progress->show();
    if (!why.isEmpty() || !m_s.gate.acquire(ProcessGate::Owner::Saves, title, {})) {
        m_progress->setState(ProgressBlock::State::Failed);
        m_progress->setFraction(-1);
        m_progress->setSubtitle(why.isEmpty() ? XT("Wait for the emulator to stop.") : why);
        return;
    }

    m_busy = true;
    m_inventory->setEnabled(false);
    m_rescan->setEnabled(false);
    m_import->setEnabled(false);
    m_exportAll->setEnabled(false);
    m_progress->setState(ProgressBlock::State::Running);
    m_progress->setSubtitle(XT("Preparing local save files"));
    m_progress->setFraction(-1);
    const QString marker = m_s.gate.busyMarker();
    const QPointer<SavesPage> self = this;
    QThreadPool::globalInstance()->start([self, marker, success, job = std::move(job), then = std::move(then)] {
        const QString blocked = ProcessGate::externalFor(marker, true).reason();
        const QString error = !blocked.isEmpty() ? blocked : job([self](qint64 done, qint64 total) {
            QMetaObject::invokeMethod(qApp, [self, done, total] {
                if (self)
                    self->showProgress(done, total);
            });
        });
        QMetaObject::invokeMethod(qApp, [self, success, error, then] {
            if (!self)
                return;
            self->m_busy = false;
            self->m_s.gate.release(ProcessGate::Owner::Saves);
            self->m_inventory->setEnabled(true);
            self->m_import->setEnabled(self->m_title.has_value());
            self->m_exportAll->setEnabled(self->m_title.has_value());
            if (error.isEmpty() && then) {
                self->m_progress->hide();
                then();
                return;
            }
            self->m_progress->setState(error.isEmpty() ? ProgressBlock::State::Finished : ProgressBlock::State::Failed);
            self->m_progress->setSubtitle(error.isEmpty() ? success : error);
            self->m_progress->setFraction(error.isEmpty() ? 1 : -1);
            self->refresh();
        });
    });
}

void SavesPage::showProgress(qint64 done, qint64 total)
{
    if (total <= 0)
        return;
    m_progress->setFraction(double(done) / double(total));
    m_progress->setSubtitle(XT("%1 of %2").arg(Format::bytes(done), Format::bytes(total)));
}

void SavesPage::showArchiveProgressForScreenshot()
{
    m_progress->setTitle(XT("Creating share ZIP"));
    m_progress->setState(ProgressBlock::State::Running);
    showProgress(384 * 1024, 640 * 1024);
    m_progress->show();
}

// XSEmu Reloaded: a snapshot's tag and whether the history keeps it whatever the limit
void SavesPage::tagSnapshot(const SaveSnapshots::Snapshot& snap)
{
    auto* d = new Dialog(window(), 420);
    d->setObjectName(QStringLiteral("tagSnapshotDialog"));
    d->setTitle(XT("Tag this copy"));
    auto* name = new QLineEdit(snap.tag);
    name->setProperty("framed", true);
    name->setPlaceholderText(XT("Before the last mission"));
    name->setMaxLength(80);
    d->body()->addWidget(name);
    auto* keepRow = new QHBoxLayout;
    keepRow->addWidget(new Label(XT("Keep it whatever the limit"), Label::Style::Small, Theme::Role::Text2), 1);
    auto* keep = new Toggle;
    keep->setChecked(snap.pinned);
    keepRow->addWidget(keep);
    d->body()->addLayout(keepRow);
    auto* problem = new Label({}, Label::Style::Caption, Theme::Role::Danger);
    problem->setWordWrap(true);
    problem->hide();
    d->body()->addWidget(problem);
    auto* cancel = new Button(XT("Cancel"), Button::Variant::Secondary, Button::Size::Small);
    auto* save = new Button(XT("Save"), Button::Variant::Primary, Button::Size::Small);
    connect(cancel, &Button::clicked, d, &Dialog::dismiss);
    connect(save, &Button::clicked, d, [this, d, snap, name, keep, problem] {
        QString error;
        if (!SaveSnapshots::setTag(snap, name->text(), keep->isChecked(), &error)) {
            problem->setText(error);
            problem->show();
            return;
        }
        d->dismiss();
        QTimer::singleShot(0, this, [this] { refresh(); });
    });
    d->addButton(cancel);
    d->addButton(save);
    d->open();
}
