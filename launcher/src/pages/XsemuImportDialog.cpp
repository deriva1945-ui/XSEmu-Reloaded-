#include "XsemuImportDialog.h"

#include "app/Services.h"
#include "core/Format.h"
#include "core/Language.h"
#include "core/Paths.h"
#include "core/SaveTransfer.h"
#include "core/XsemuImport.h"
#include "widgets/Button.h"
#include "widgets/Dialog.h"
#include "widgets/Text.h"
#include "theme/Theme.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QSettings>
#include <QThread>
#include <QVBoxLayout>

#include <memory>

bool xsemuImportAvailable()
{
    const QString root = XsemuImport::defaultRoot();
    return !root.isEmpty() && (QFileInfo(QDir(root).filePath(QStringLiteral("runners"))).isDir()
                               || QFileInfo(QDir(root).filePath(QStringLiteral("XSEmuLauncher/settings.ini"))).isFile());
}

void openXsemuImport(QWidget* window, Services& s)
{
    auto* d = new Dialog(window, 520);
    d->setObjectName(QStringLiteral("xsemuImport"));
    d->setTitle(XT("Import from XSEmu"));
    auto* lead = new Label(XT("Copies what the original XSEmu launcher kept on this PC into XSEmu Reloaded: saves, the cache, the controls, "
                              "the mod menu's settings, play time and per-game settings. XSEmu's folders are only read. Where both have a file, "
                              "the newer one stays and the other is backed up first; the saves get a copy before anything (Saves page)."),
                           Label::Style::Small, Theme::Role::Text2);
    lead->setWordWrap(true);
    d->body()->addWidget(lead);
    d->body()->addSpacing(10);
    auto* list = new Label(XT("Looking at %1…").arg(QDir::toNativeSeparators(XsemuImport::defaultRoot())), Label::Style::Small, Theme::Role::Text);
    list->setObjectName(QStringLiteral("xsemuImportList"));
    list->setWordWrap(true);
    list->setTextInteractionFlags(Qt::TextSelectableByMouse);
    d->body()->addWidget(list);
    d->body()->addSpacing(8);
    auto* status = new Label({}, Label::Style::SmallMedium, Theme::Role::Text2);
    status->setObjectName(QStringLiteral("xsemuImportStatus"));
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    d->body()->addWidget(status);

    auto* go = new Button(XT("Import"), Button::Variant::Primary, Button::Size::Small);
    go->setObjectName(QStringLiteral("xsemuImportGo"));
    go->setEnabled(false);
    auto* close = new Button(XT("Close"), Button::Variant::Secondary, Button::Size::Small);
    auto* stop = new Button(XT("Cancel"), Button::Variant::Ghost, Button::Size::Small);
    stop->setVisible(false);
    d->addButton(stop, true);
    d->addButton(close);
    d->addButton(go);
    QObject::connect(close, &Button::clicked, d, &Dialog::dismiss);

    auto plan = std::make_shared<XsemuImport::Plan>();
    auto cancel = std::make_shared<std::atomic_bool>(false);
    QPointer<Dialog> self(d);
    QObject::connect(stop, &Button::clicked, d, [cancel] { cancel->store(true); });
    // closing the dialog while it copies stops the copy at the next file
    QObject::connect(d, &Dialog::closed, d, [cancel] { cancel->store(true); });

    // the plan walks XSEmu's cache to size it: off the UI thread
    const QString root = XsemuImport::defaultRoot();
    QThread* look = QThread::create([plan, root] {
        *plan = XsemuImport::plan(root, Paths::runnersDir(), Paths::launcherDataDir(), Paths::modsDir());
    });
    QObject::connect(look, &QThread::finished, look, &QObject::deleteLater);
    QObject::connect(look, &QThread::finished, d, [self, plan, list, go] {
        if (!self)
            return;
        if (plan->empty()) {
            list->setText(XT("Nothing to bring over: no XSEmu folder at %1.").arg(QDir::toNativeSeparators(plan->root)));
            return;
        }
        QStringList lines;
        for (const XsemuImport::Item& item : plan->items)
            lines << (item.bytes > 0 ? QStringLiteral("•  %1 — %2").arg(item.what, Format::bytes(item.bytes)) : QStringLiteral("•  %1").arg(item.what));
        lines << QString() << XT("Up to %1 to copy, on this disk.").arg(Format::bytes(plan->bytes));
        list->setText(lines.join(QLatin1Char('\n')));
        go->setEnabled(true);
    });
    look->start();

    QObject::connect(go, &Button::clicked, d, [&s, self, plan, cancel, go, stop, close, status] {
        if (s.emulator.isActive()) {
            status->setText(XT("Close the game first."));
            status->setRole(Theme::Role::Danger);
            return;
        }
        go->setEnabled(false);
        close->setEnabled(false);
        stop->setVisible(true);
        status->setRole(Theme::Role::Text2);
        status->setText(XT("Copying…"));
        QHash<QString, QString> packages;
        for (const Game& g : s.library.games()) {
            if (!g.xboxTitleId.isEmpty())
                packages.insert(g.xboxTitleId.toUpper(), g.titleId());
        }
        const QString data = Paths::launcherDataDir();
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
            result->ok = XsemuImport::run(*plan, data, settings, packages, progress, cancel.get(), &result->report, &result->error);
        });
        QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        QObject::connect(worker, &QThread::finished, qApp, [&s, self, result, go, stop, close, status] {
            // the launcher's own settings read the merged play time and per-game settings
            s.settings.reload();
            if (!self)
                return;
            stop->setVisible(false);
            close->setEnabled(true);
            const XsemuImport::Report& r = result->report;
            QStringList lines;
            if (!result->ok)
                lines << result->error;
            lines << XT("%1 file(s) copied (%2), %3 already the same, %4 newer here and kept.")
                         .arg(r.copied).arg(Format::bytes(r.bytes)).arg(r.same).arg(r.keptHere);
            if (r.snapshots > 0)
                lines << XT("The saves were copied first (%1 copy/copies, on the Saves page).").arg(r.snapshots);
            if (!r.backup.isEmpty())
                lines << XT("What was replaced is in %1.").arg(QDir::toNativeSeparators(r.backup));
            lines << r.notes;
            status->setText(lines.join(QLatin1Char('\n')));
            status->setRole(result->ok ? Theme::Role::Success : Theme::Role::Danger);
            go->setEnabled(!result->ok);
        });
        worker->start();
    });
    d->open();
}
