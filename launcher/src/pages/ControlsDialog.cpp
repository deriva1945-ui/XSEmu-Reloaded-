#include "ControlsDialog.h"

#include "app/Services.h"
#include "core/ControlsIni.h"
#include "core/Language.h"
#include "core/Runner.h"
#include "theme/Theme.h"
#include "widgets/Button.h"
#include "widgets/Dialog.h"
#include "widgets/InfoNote.h"
#include "widgets/Text.h"
#include "widgets/Toggle.h"

#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPointer>
#include <QVBoxLayout>

namespace {

const QString kSetting = QStringLiteral("controlsFile");

// the value of the runner's controlsFile setting that means "this game's own file"; empty: none
QString ownFileValue(const RunnerSpec& spec)
{
    for (const RunnerSpec::Setting& s : spec.settings) {
        if (s.key == kSetting) {
            for (const QString& v : s.values) {
                if (!v.isEmpty())
                    return v;
            }
        }
    }
    return {};
}

}

void openControlsEditor(QWidget* window, Services& s, const RunnerSpec& spec, const QString& startTitle)
{
    const QString runnerDir = spec.homeDir();
    const QString example = ControlsIni::exampleFile(spec.installDir());
    QList<ControlsIni::Entry> entries;
    if (!example.isEmpty()) {
        QFile f(example);
        if (f.open(QIODevice::ReadOnly))
            entries = ControlsIni::describe(QString::fromUtf8(f.readAll()));
    }
    const QString own = ownFileValue(spec);

    auto* d = new Dialog(window, 640);
    d->setObjectName(QStringLiteral("controlsEditor"));
    d->setTitle(XT("%1 controls").arg(spec.name));
    auto* intro = new Label(XT("Mouse and keyboard keys, as larp's controls.ini has them. Several keys for one action go with commas (W, UP); none leaves it unbound; an empty field is larp's default. larp reads the file when the game starts, and its F10 controls page saves to it too."),
                            Label::Style::Small, Theme::Role::Text2);
    intro->setWordWrap(true);
    d->body()->addWidget(intro);

    auto* which = new QComboBox;
    which->setObjectName(QStringLiteral("controlsFileFor"));
    which->addItem(XT("All games (controls.ini)"), QString());
    for (const Game& g : s.library.games())
        which->addItem(g.title(), g.titleId());
    d->body()->addWidget(which);

    auto* ownRow = new QWidget;
    auto* oh = new QHBoxLayout(ownRow);
    oh->setContentsMargins(0, 0, 0, 0);
    oh->addWidget(new Label(XT("This game uses its own controls"), Label::Style::Small, Theme::Role::Text2), 1);
    auto* ownToggle = new Toggle;
    ownToggle->setObjectName(QStringLiteral("controlsOwnFile"));
    oh->addWidget(ownToggle);
    d->body()->addWidget(ownRow);
    auto* where = new Label({}, Label::Style::Caption, Theme::Role::Text3);
    where->setWordWrap(true);
    d->body()->addWidget(where);

    auto* form = new QWidget;
    auto* grid = new QGridLayout(form);
    grid->setContentsMargins(0, 4, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(6);
    d->body()->addWidget(form);
    if (entries.isEmpty()) {
        auto* none = new InfoNote(XT("larp's controls.example.ini was not found in its folder, so only the keys already in the file are listed."));
        d->body()->addWidget(none);
    }

    auto* problem = new Label({}, Label::Style::Caption, Theme::Role::Danger);
    problem->setWordWrap(true);
    problem->hide();
    d->body()->addWidget(problem);

    struct Row {
        QString key;
        QLineEdit* edit;
    };
    auto rows = std::make_shared<QList<Row>>();
    auto path = std::make_shared<QString>();
    auto* save = new Button(XT("Save"), Button::Variant::Primary, Button::Size::Small);
    save->setObjectName(QStringLiteral("controlsSave"));

    const auto validate = [rows, save, problem] {
        QStringList bad;
        for (const Row& r : *rows) {
            const bool ok = ControlsIni::validValue(r.edit->text());
            r.edit->setProperty("invalid", !ok);
            if (!ok)
                bad << r.key;
        }
        save->setEnabled(bad.isEmpty());
        problem->setVisible(!bad.isEmpty());
        if (!bad.isEmpty())
            problem->setText(XT("Not a key name: %1. Use names such as W, SPACE, MOUSE4, separated by commas.").arg(bad.join(QStringLiteral(", "))));
    };

    const auto load = [=, &s] {
        const QString titleId = which->currentData().toString();
        const bool gameOwn = !titleId.isEmpty() && !own.isEmpty() && s.settings.gameOverrides(titleId).value(kSetting).toString() == own;
        ownRow->setVisible(!titleId.isEmpty() && !own.isEmpty());
        ownToggle->blockSignals(true);
        ownToggle->setChecked(gameOwn);
        ownToggle->blockSignals(false);
        const bool editable = titleId.isEmpty() || gameOwn;
        *path = titleId.isEmpty() ? ControlsIni::sharedFile(runnerDir)
                : gameOwn         ? ControlsIni::gameFile(runnerDir, titleId)
                                  : QString();
        where->setText(path->isEmpty() ? XT("This game uses the controls all games share. Turn its own controls on to change them for it alone.")
                       : QFileInfo::exists(*path) ? XT("File: %1").arg(QDir::toNativeSeparators(*path))
                                                  : XT("File: %1 (made when you save)").arg(QDir::toNativeSeparators(*path)));
        // the game's own file starts as the shared one
        const QString from = !path->isEmpty() && QFileInfo::exists(*path) ? *path : ControlsIni::sharedFile(runnerDir);
        const ControlsIni ini = ControlsIni::read(from);
        while (QLayoutItem* item = grid->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        rows->clear();
        QStringList keys;
        QHash<QString, ControlsIni::Entry> byKey;
        for (const ControlsIni::Entry& e : entries) {
            keys << e.key;
            byKey.insert(e.key, e);
        }
        for (const QString& k : ini.keys()) {
            if (!keys.contains(k))
                keys << k;
        }
        int r = 0;
        for (const QString& k : keys) {
            auto* name = new Label(k, Label::Style::Small, Theme::Role::Text);
            auto* edit = new QLineEdit(ini.value(k));
            edit->setObjectName(QStringLiteral("controlsKey-") + k);
            edit->setProperty("framed", true);
            edit->setPlaceholderText(byKey.value(k).value);
            edit->setEnabled(editable);
            const QString help = byKey.value(k).help;
            if (!help.isEmpty()) {
                name->setToolTip(help);
                edit->setToolTip(help);
            }
            grid->addWidget(name, r, 0);
            grid->addWidget(edit, r, 1);
            QObject::connect(edit, &QLineEdit::textChanged, save, validate);
            rows->append({k, edit});
            ++r;
        }
        save->setEnabled(editable);
        validate();
        save->setEnabled(save->isEnabled() && editable);
    };

    QObject::connect(which, &QComboBox::currentIndexChanged, d, load);
    QObject::connect(ownToggle, &Toggle::toggled, d, [=, &s](bool on) {
        const QString titleId = which->currentData().toString();
        if (titleId.isEmpty())
            return;
        if (on)
            s.settings.setGameOverride(titleId, kSetting, own);
        else
            s.settings.clearGameOverride(titleId, kSetting);
        load();
    });

    auto* cancel = new Button(XT("Close"), Button::Variant::Secondary, Button::Size::Small);
    QObject::connect(cancel, &Button::clicked, d, &Dialog::dismiss);
    QObject::connect(save, &Button::clicked, d, [=] {
        if (path->isEmpty())
            return;
        ControlsIni ini = ControlsIni::read(QFileInfo::exists(*path) ? *path : ControlsIni::sharedFile(runnerDir));
        for (const Row& r : *rows)
            ini.set(r.key, r.edit->text());
        QString error;
        if (!ini.save(*path, &error)) {
            problem->setText(error);
            problem->show();
            return;
        }
        d->dismiss();
    });
    d->addButton(cancel);
    d->addButton(save);

    const int start = which->findData(startTitle);
    which->setCurrentIndex(start < 0 ? 0 : start);
    load();
    d->open();
}
