#include "XsemuImportDialog.h"

#include "app/Services.h"
#include "core/DiskSpace.h"
#include "core/Format.h"
#include "core/Language.h"
#include "core/Paths.h"
#include "core/SaveTransfer.h"
#include "core/XsemuImport.h"
#include "widgets/Button.h"
#include "widgets/Dialog.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"
#include "theme/Theme.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QPointer>
#include <QSettings>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

bool xsemuImportAvailable()
{
    const QString root = XsemuImport::defaultRoot();
    return !root.isEmpty() && (QFileInfo(QDir(root).filePath(QStringLiteral("runners"))).isDir()
                               || QFileInfo(QDir(root).filePath(QStringLiteral("XSEmuLauncher/settings.ini"))).isFile());
}

void openXsemuImport(QWidget* window, Services& s)
{
    auto* d = new Dialog(window, 600);
    d->setObjectName(QStringLiteral("xsemuImport"));
    d->setTitle(XT("Import from XSEmu"));
    auto* lead = new Label(XT("Choose what to bring from the original XSEmu launcher on this PC. Nothing is overwritten: XSEmu's folders are only "
                              "read, what is here stays as it is, and where both differ XSEmu's is kept aside. Each of XSEmu's saves is packed "
                              "into a zip with the time it was saved, to restore it whenever you want (Saves page). What is unmarked needs your choice."),
                           Label::Style::Small, Theme::Role::Text2);
    lead->setWordWrap(true);
    d->body()->addWidget(lead);
    d->body()->addSpacing(10);
    auto* list = new Label(XT("Looking at %1…").arg(QDir::toNativeSeparators(XsemuImport::defaultRoot())), Label::Style::Small, Theme::Role::Text);
    list->setObjectName(QStringLiteral("xsemuImportList"));
    list->setWordWrap(true);
    d->body()->addWidget(list);
    auto* rows = new QWidget;
    rows->setObjectName(QStringLiteral("xsemuImportItems"));
    auto* rowsLayout = new QVBoxLayout(rows);
    rowsLayout->setContentsMargins(0, 0, 0, 0);
    rowsLayout->setSpacing(6);
    d->body()->addWidget(rows);
    d->body()->addSpacing(8);
    auto* total = new Label({}, Label::Style::SmallMedium, Theme::Role::Text);
    total->setObjectName(QStringLiteral("xsemuImportTotal"));
    total->setWordWrap(true);
    d->body()->addWidget(total);
    auto* status = new Label({}, Label::Style::SmallMedium, Theme::Role::Text2);
    status->setObjectName(QStringLiteral("xsemuImportStatus"));
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    d->body()->addWidget(status);

    auto* go = new Button(XT("Import the marked"), Button::Variant::Primary, Button::Size::Small);
    go->setObjectName(QStringLiteral("xsemuImportGo"));
    go->setEnabled(false);
    auto* close = new Button(XT("Close"), Button::Variant::Secondary, Button::Size::Small);
    auto* all = new Button(XT("Mark all"), Button::Variant::Ghost, Button::Size::Small);
    all->setObjectName(QStringLiteral("xsemuImportAll"));
    all->setVisible(false);
    auto* none = new Button(XT("Mark none"), Button::Variant::Ghost, Button::Size::Small);
    none->setObjectName(QStringLiteral("xsemuImportNone"));
    none->setVisible(false);
    auto* stop = new Button(XT("Cancel"), Button::Variant::Ghost, Button::Size::Small);
    stop->setVisible(false);
    d->addButton(all, true);
    d->addButton(none, true);
    d->addButton(stop, true);
    d->addButton(close);
    d->addButton(go);
    QObject::connect(close, &Button::clicked, d, &Dialog::dismiss);

    auto plan = std::make_shared<XsemuImport::Plan>();
    auto toggles = std::make_shared<QList<Toggle*>>();
    auto cancel = std::make_shared<std::atomic_bool>(false);
    QPointer<Dialog> self(d);
    QObject::connect(stop, &Button::clicked, d, [cancel] { cancel->store(true); });
    // closing the dialog while it copies stops the copy at the next file
    QObject::connect(d, &Dialog::closed, d, [cancel] { cancel->store(true); });

    QHash<QString, QString> packages;
    QHash<QString, QString> names;
    for (const Game& g : s.library.games()) {
        if (!g.xboxTitleId.isEmpty())
            packages.insert(g.xboxTitleId.toUpper(), g.titleId());
        names.insert(g.titleId(), g.title());
    }
    const auto leastFree = [] {
        const qint64 a = DiskSpace::freeBytes(Paths::launcherDataDir());
        const qint64 b = DiskSpace::freeBytes(Paths::runnersDir());
        return a < 0 ? b : b < 0 ? a : std::min(a, b);
    };
    constexpr qint64 kSpareBytes = 512LL * 1024 * 1024; // Windows and the launcher need some left
    const auto sum = [plan, toggles, total, go, leastFree] {
        qint64 bytes = 0;
        int marked = 0;
        for (int i = 0; i < toggles->size() && i < plan->items.size(); ++i) {
            if (toggles->at(i)->isChecked()) {
                bytes += plan->items.at(i).bytes;
                ++marked;
            }
        }
        QString line = XT("%1 of %2 marked · %3 to copy, on this disk.").arg(marked).arg(plan->items.size()).arg(Format::bytes(bytes));
        // the saves here are copied first and the cache lands in the runners folder: both disks are asked
        const qint64 free = leastFree();
        const bool fits = free < 0 || bytes + kSpareBytes <= free;
        if (!fits)
            line += QLatin1Char('\n') + XT("It does not fit: %1 free. Free up some space or unmark something.").arg(Format::bytes(free));
        total->setText(line);
        total->setRole(fits ? Theme::Role::Text : Theme::Role::Danger);
        go->setEnabled(marked > 0 && fits);
    };

    // the plan walks XSEmu's cache to size it: off the UI thread
    const QString root = XsemuImport::defaultRoot();
    const QString data = Paths::launcherDataDir();
    QThread* look = QThread::create([plan, root, data, packages, names] {
        *plan = XsemuImport::plan(root, Paths::runnersDir(), data, Paths::modsDir(), packages, names);
    });
    QObject::connect(look, &QThread::finished, look, &QObject::deleteLater);
    QObject::connect(look, &QThread::finished, d, [self, plan, toggles, list, rows, rowsLayout, all, none, sum] {
        if (!self)
            return;
        if (plan->empty()) {
            list->setText(XT("Nothing to bring over: no XSEmu folder at %1, or all of it is here already.").arg(QDir::toNativeSeparators(plan->root)));
            return;
        }
        list->hide();
        QString group;
        for (const XsemuImport::Item& item : std::as_const(plan->items)) {
            if (item.group != group) {
                group = item.group;
                auto* head = new Label(group, Label::Style::SmallStrong, Theme::Role::Text);
                if (rowsLayout->count() > 0)
                    rowsLayout->addSpacing(6);
                rowsLayout->addWidget(head);
            }
            auto* row = new QWidget(rows);
            auto* h = new QHBoxLayout(row);
            h->setContentsMargins(0, 0, 0, 0);
            h->setSpacing(10);
            auto* toggle = new Toggle(row);
            toggle->setObjectName(QStringLiteral("xsemuImportItem-") + item.id);
            toggle->setChecked(item.checked);
            h->addWidget(toggle, 0, Qt::AlignTop);
            auto* text = new QVBoxLayout;
            text->setSpacing(2);
            auto* what = new Label(item.bytes > 0 ? QStringLiteral("%1 — %2").arg(item.what, Format::bytes(item.bytes)) : item.what, Label::Style::Small,
                                   Theme::Role::Text);
            what->setWordWrap(true);
            text->addWidget(what);
            if (!item.detail.isEmpty()) {
                auto* detail = new Label(item.detail, Label::Style::Caption, item.conflicts > 0 ? Theme::Role::Warning : Theme::Role::Text3);
                detail->setWordWrap(true);
                text->addWidget(detail);
            }
            h->addLayout(text, 1);
            rowsLayout->addWidget(row);
            toggles->append(toggle);
            QObject::connect(toggle, &Toggle::toggled, row, [sum] { sum(); });
        }
        all->setVisible(true);
        none->setVisible(true);
        sum();
    });
    QObject::connect(all, &Button::clicked, d, [toggles] {
        for (Toggle* t : *toggles)
            t->setChecked(true);
    });
    QObject::connect(none, &Button::clicked, d, [toggles] {
        for (Toggle* t : *toggles)
            t->setChecked(false);
    });
    look->start();

    QObject::connect(go, &Button::clicked, d, [&s, self, plan, toggles, cancel, go, stop, close, all, none, status, packages, data] {
        if (s.emulator.isActive()) {
            status->setText(XT("Close the game first."));
            status->setRole(Theme::Role::Danger);
            return;
        }
        auto chosen = std::make_shared<XsemuImport::Plan>(*plan);
        for (int i = 0; i < toggles->size() && i < chosen->items.size(); ++i) {
            chosen->items[i].checked = toggles->at(i)->isChecked();
            toggles->at(i)->setEnabled(false);
        }
        go->setEnabled(false);
        close->setEnabled(false);
        all->setEnabled(false);
        none->setEnabled(false);
        stop->setVisible(true);
        status->setRole(Theme::Role::Text2);
        status->setText(XT("Copying…"));
        const QString ini = s.settings.fileName();
        struct Result { bool ok = false; QString error; XsemuImport::Report report; };
        auto result = std::make_shared<Result>();
        const CopyVerify::Progress progress = [self, status](qint64 done, qint64 total) {
            QMetaObject::invokeMethod(qApp, [self, status, done, total] {
                if (self)
                    status->setText(XT("Copying, each file checked: %1 of %2…").arg(Format::bytes(done), Format::bytes(total)));
            });
        };
        QThread* worker = QThread::create([=] {
            QSettings settings(ini, QSettings::IniFormat);
            result->ok = XsemuImport::run(*chosen, data, settings, packages, progress, cancel.get(), &result->report, &result->error);
        });
        QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        QObject::connect(worker, &QThread::finished, qApp, [&s, self, result, stop, close, status] {
            // the launcher's own settings read the play time and settings brought over
            s.settings.reload();
            if (!self)
                return;
            stop->setVisible(false);
            close->setEnabled(true);
            const XsemuImport::Report& r = result->report;
            QStringList lines;
            if (!result->ok)
                lines << result->error;
            lines << XT("%1 file(s) copied (%2), %3 already the same, %4 different here and kept as they are.")
                         .arg(r.copied).arg(Format::bytes(r.bytes)).arg(r.same).arg(r.keptHere);
            if (r.snapshots > 0)
                lines << XT("Before putting saves in, the ones here were copied (%1 copy/copies, on the Saves page).").arg(r.snapshots);
            if (!r.aside.isEmpty())
                lines << XT("XSEmu's files that differ from the ones here, and settings.ini as it was, are in %1.").arg(QDir::toNativeSeparators(r.aside));
            lines << r.notes;
            status->setText(lines.join(QLatin1Char('\n')));
            status->setRole(result->ok ? Theme::Role::Success : Theme::Role::Danger);
        });
        worker->start();
    });
    d->open();
}
