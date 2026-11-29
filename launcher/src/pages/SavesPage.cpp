#include "SavesPage.h"

#include "PageScaffold.h"
#include "app/Services.h"
#include "core/Format.h"
#include "core/Paths.h"
#include "core/SaveArchive.h"
#include "core/SaveImport.h"
#include "pages/settings/SettingsKit.h"
#include "widgets/Badge.h"
#include "widgets/Button.h"
#include "widgets/Card.h"
#include "widgets/Dialog.h"
#include "widgets/InfoNote.h"
#include "widgets/PageHeader.h"
#include "widgets/ProgressBlock.h"
#include "widgets/Text.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLocale>
#include <QPointer>
#include <QThreadPool>
#include <QVBoxLayout>

#include <utility>

namespace {

QString when(const QDateTime& time)
{
    return time.isValid() ? QLocale().toString(time.toLocalTime(), QLocale::ShortFormat) : QStringLiteral("Time unknown");
}

Label* wrapped(const QString& text, Label::Style style = Label::Style::Small, Theme::Role role = Theme::Role::Text2)
{
    auto* label = new Label(text, style, role);
    label->setWordWrap(true);
    return label;
}

QString installedGameVersion(const Library& library)
{
    QString version;
    for (const Game& game : library.games()) {
        if (game.titleId() != SaveTransfer::titleId() || game.version.isEmpty())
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
    , m_rows(new QVBoxLayout)
    , m_inventory(new QWidget)
    , m_rescan(new Button(QStringLiteral("Refresh"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("refresh")))
    , m_import(new Button(QStringLiteral("Import saves…"), Button::Variant::Primary, Button::Size::Small))
    , m_idleNote(wrapped({}, Label::Style::Small))
    , m_progress(new ProgressBlock)
{
    setObjectName(QStringLiteral("savesPage"));
    m_import->setObjectName(QStringLiteral("importSaves"));
    m_progress->setObjectName(QStringLiteral("saveOperation"));
    m_progress->setActionText({});
    auto page = makePageScaffold(this, QStringLiteral("Saves"));
    page.header->setSubtitle(QStringLiteral("Grand Theft Auto VI"));
    page.header->addAction(m_rescan);
    page.header->addAction(m_import);
    page.content->addWidget(new InfoNote(QStringLiteral("Saves are grouped by runner. Export a slot to share a ZIP or transfer it to another runner. "
                                                       "A matching target slot is backed up first. The launcher can’t read mission, completion or playtime from these saves.")));
    page.content->addWidget(m_idleNote);
    page.content->addWidget(m_progress);
    m_idleNote->hide();
    m_progress->hide();
    m_inventory->setLayout(m_rows);
    m_rows->setContentsMargins(0, 0, 0, 0);
    m_rows->setSpacing(12);
    page.content->addWidget(m_inventory);
    page.content->addStretch();

    connect(m_rescan, &Button::clicked, this, &SavesPage::refresh);
    connect(m_import, &Button::clicked, this, &SavesPage::chooseImportSource);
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
        m_idleNote->setText(blocked || external ? QStringLiteral("Close the game or stop warm-up before working with saves.") : QString());
        m_idleNote->setVisible(blocked || external);
    });
}

QString SavesPage::runnerName(const QString& id) const
{
    const RunnerSpec* spec = m_s.runners.spec(id);
    return spec ? spec->name : id;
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
    m_scanning = true;
    m_rescan->setEnabled(false);
    const QPointer<SavesPage> self = this;
    const QString appData = Paths::launcherDataDir();
    const auto targets = SaveTransfer::targets(m_s.settings, m_s.runners.specs());
    QThreadPool::globalInstance()->start([self, appData, targets] {
        QList<Inventory> inventory;
        for (const auto& target : targets) {
            Inventory runner;
            runner.target = target;
            if (target.format) {
                runner.entries = SaveStore::list(target.root, *target.format, &runner.warning);
                runner.backups = SaveTransfer::backups(target, appData);
            }
            inventory.append(std::move(runner));
        }
        QMetaObject::invokeMethod(qApp, [self, inventory = std::move(inventory)] {
            if (!self)
                return;
            self->m_scanning = false;
            self->m_rescan->setEnabled(!self->m_busy);
            self->render(inventory);
            if (std::exchange(self->m_rescanPending, false))
                self->refresh();
        });
    });
}

void SavesPage::render(const QList<Inventory>& inventory)
{
    while (QLayoutItem* item = m_rows->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const Inventory& runner : inventory) {
        const auto& target = runner.target;
        auto* card = new Card(Card::Kind::Surface, Metrics::RadiusXl);
        card->setObjectName(QStringLiteral("saveRunner-") + target.runner);
        auto* layout = new QVBoxLayout(card);
        layout->setContentsMargins(18, 12, 18, 12);
        layout->setSpacing(8);
        auto* header = new QHBoxLayout;
        header->addWidget(wrapped(this->runnerName(target.runner), Label::Style::Title, Theme::Role::Text), 1);
        const qsizetype count = runner.entries.size();
        header->addWidget(new Badge(!target.format ? QStringLiteral("Unverified") : count == 1 ? QStringLiteral("1 save")
                                    : QStringLiteral("%1 saves").arg(count),
                                    count > 0 ? Theme::Tone::Success : Theme::Tone::Neutral));
        layout->addLayout(header);
        if (!target.format)
            layout->addWidget(wrapped(QStringLiteral("GTA VI saves and transfer aren’t verified for this runner.")));
        else if (count == 0 && runner.warning.isEmpty())
            layout->addWidget(wrapped(QStringLiteral("No GTA VI saves found in this launcher runner’s save folder.")));
        if (!runner.warning.isEmpty())
            layout->addWidget(wrapped(runner.warning));
        for (const SaveStore::Entry& entry : runner.entries) {
            auto* row = new QHBoxLayout;
            auto* details = new QVBoxLayout;
            details->setSpacing(3);
            const QString title = entry.display.isEmpty() ? entry.name : entry.display;
            details->addWidget(wrapped(title, Label::Style::SmallStrong, Theme::Role::Text));
            details->addWidget(wrapped(QStringLiteral("Slot %1  ·  %2  ·  %3").arg(entry.name, when(entry.modified), Format::bytes(entry.bytes)),
                                       Label::Style::Caption, Theme::Role::Text3));
            row->addLayout(details, 1);
            auto* transfer = new Button(QStringLiteral("Transfer…"), Button::Variant::Secondary, Button::Size::Tiny);
            auto* exportButton = new Button(QStringLiteral("Share ZIP…"), Button::Variant::Secondary, Button::Size::Tiny);
            transfer->setObjectName(QStringLiteral("transferSave-") + target.runner + QLatin1Char('-') + entry.name);
            exportButton->setObjectName(QStringLiteral("exportSave-") + target.runner + QLatin1Char('-') + entry.name);
            row->addWidget(transfer);
            row->addWidget(exportButton);
            layout->addLayout(row);
            connect(exportButton, &Button::clicked, this, [this, target, entry] { exportZip(target, entry); });
            connect(transfer, &Button::clicked, this, [this, target, entry] {
                chooseTarget(QStringLiteral("Transfer save"), QStringLiteral("Copy slot %1 from %2. The source stays as it is.")
                             .arg(entry.name, this->runnerName(target.runner)), target.runner, [this, target, entry](SaveTransfer::Target dest) {
                    const QString appData = Paths::launcherDataDir();
                    runJob(QStringLiteral("Transferring save"), QStringLiteral("Transferred to %1.").arg(this->runnerName(dest.runner)),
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
        if (!runner.backups.isEmpty())
            layout->addWidget(wrapped(QStringLiteral("Backups"), Label::Style::Caps, Theme::Role::Text3));
        for (const auto& backup : runner.backups) {
            auto* row = new QHBoxLayout;
            row->addWidget(wrapped(backup.slot.isEmpty() ? QStringLiteral("Backup from %1").arg(when(backup.modified))
                                                        : QStringLiteral("Slot %1  ·  Backup from %2").arg(backup.slot, when(backup.modified))), 1);
            auto* restore = new Button(QStringLiteral("Restore"), Button::Variant::Secondary, Button::Size::Tiny);
            restore->setObjectName(QStringLiteral("restoreSave-") + target.runner);
            row->addWidget(restore);
            layout->addLayout(row);
            connect(restore, &Button::clicked, this, [this, target, backup] {
                const QString appData = Paths::launcherDataDir();
                runJob(QStringLiteral("Restoring backup"), QStringLiteral("Restored backup to %1.").arg(this->runnerName(target.runner)),
                       {target.runner}, [target, backup, appData](const Saves::Progress& progress) {
                    QString error;
                    SaveTransfer::restore(target, backup, appData, progress, &error);
                    return error;
                });
            });
        }
        m_rows->addWidget(card);
    }
}

void SavesPage::exportZip(const SaveTransfer::Target& source, const SaveStore::Entry& entry)
{
    QString path = QFileDialog::getSaveFileName(window(), QStringLiteral("Share a save as ZIP"),
                                                QDir::home().filePath(QStringLiteral("XSEmu-save.zip")), QStringLiteral("ZIP archives (*.zip)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive))
        path += QStringLiteral(".zip");
    const QString version = installedGameVersion(m_s.library);
    runJob(QStringLiteral("Creating share ZIP"), QStringLiteral("ZIP saved. Share the file only with people you trust."),
           {source.runner}, [source, entry, path, version](const Saves::Progress& progress) {
        QString error;
        const auto snapshot = SaveStore::read(source.root, *source.format, entry.name, &error);
        if (snapshot)
            SaveArchive::write(path, {source.runner, version, *snapshot}, progress, &error);
        return error;
    });
}

void SavesPage::chooseImportSource()
{
    auto* dialog = new Dialog(window(), 480);
    dialog->setTitle(QStringLiteral("Import saves"));
    dialog->body()->addWidget(wrapped(QStringLiteral("Choose a save ZIP or folder from XSEmu, a VIctory runner, or Xbox connected storage. The launcher detects the format and leaves the source untouched.")));
    auto* cancel = new Button(QStringLiteral("Cancel"), Button::Variant::Secondary);
    auto* folder = new Button(QStringLiteral("Choose folder…"), Button::Variant::Secondary);
    auto* zip = new Button(QStringLiteral("Choose ZIP…"), Button::Variant::Primary);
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
    const QString path = folder ? QFileDialog::getExistingDirectory(window(), QStringLiteral("Choose a save folder"))
                                : QFileDialog::getOpenFileName(window(), QStringLiteral("Choose a save ZIP"), {}, QStringLiteral("ZIP archives (*.zip)"));
    if (path.isEmpty())
        return;
    chooseTarget(QStringLiteral("Import saves"), QStringLiteral("Choose which runner gets the save slots found in this source."), {},
                 [this, path](SaveTransfer::Target target) {
        const QString appData = Paths::launcherDataDir();
        runJob(QStringLiteral("Reading saves"), QStringLiteral("Imported to %1.").arg(this->runnerName(target.runner)),
               {target.runner}, [target, path, appData](const Saves::Progress& progress) {
            QString error;
            const auto saves = SaveImport::read(path, progress, &error);
            if (!saves)
                return error;
            qsizetype imported = 0;
            for (const auto& save : *saves) {
                if (!SaveTransfer::install(target, save, appData, {}, &error))
                    return imported == 0 ? error : QStringLiteral("Import stopped after %1 of %2 slots: %3").arg(imported).arg(saves->size()).arg(error);
                ++imported;
            }
            return QString();
        });
    });
}

void SavesPage::chooseTarget(const QString& title, const QString& description, const QString& excludedRunner,
                             std::function<void(SaveTransfer::Target)> choose)
{
    auto* dialog = new Dialog(window(), 480);
    dialog->setTitle(title);
    dialog->body()->addWidget(wrapped(description));
    QList<SaveTransfer::Target> destinations;
    QList<QPair<QString, QVariant>> names;
    for (const auto& target : SaveTransfer::targets(m_s.settings, m_s.runners.specs())) {
        if (target.format && target.runner != excludedRunner) {
            destinations.append(target);
            names.append({this->runnerName(target.runner), target.runner});
        }
    }
    auto* combo = SettingsKit::dropdown(names, names.value(0).second, 240);
    combo->setObjectName(QStringLiteral("saveDestination"));
    dialog->body()->addWidget(combo);
    dialog->body()->addWidget(new InfoNote(QStringLiteral("If the runner has a matching slot, the launcher verifies a backup before replacing it.")));
    auto* cancel = new Button(QStringLiteral("Cancel"), Button::Variant::Secondary);
    auto* apply = new Button(QStringLiteral("Continue"), Button::Variant::Primary);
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

void SavesPage::runJob(const QString& title, const QString& success, const QStringList& involved, Job job)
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
        m_progress->setSubtitle(why.isEmpty() ? QStringLiteral("Wait for the emulator to stop.") : why);
        return;
    }

    m_busy = true;
    m_inventory->setEnabled(false);
    m_rescan->setEnabled(false);
    m_import->setEnabled(false);
    m_progress->setState(ProgressBlock::State::Running);
    m_progress->setSubtitle(QStringLiteral("Preparing local save files"));
    m_progress->setFraction(-1);
    const QString marker = m_s.gate.busyMarker();
    const QPointer<SavesPage> self = this;
    QThreadPool::globalInstance()->start([self, marker, success, job = std::move(job)] {
        const QString blocked = ProcessGate::externalFor(marker, true).reason();
        const QString error = !blocked.isEmpty() ? blocked : job([self](qint64 done, qint64 total) {
            QMetaObject::invokeMethod(qApp, [self, done, total] {
                if (self)
                    self->showProgress(done, total);
            });
        });
        QMetaObject::invokeMethod(qApp, [self, success, error] {
            if (!self)
                return;
            self->m_busy = false;
            self->m_s.gate.release(ProcessGate::Owner::Saves);
            self->m_inventory->setEnabled(true);
            self->m_import->setEnabled(true);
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
    m_progress->setSubtitle(QStringLiteral("%1 of %2").arg(Format::bytes(done), Format::bytes(total)));
}

void SavesPage::showArchiveProgressForScreenshot()
{
    m_progress->setTitle(QStringLiteral("Creating share ZIP"));
    m_progress->setState(ProgressBlock::State::Running);
    showProgress(384 * 1024, 640 * 1024);
    m_progress->show();
}
