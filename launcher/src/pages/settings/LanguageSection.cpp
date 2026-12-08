#include "Sections.h"
#include "SettingsKit.h"

// XSEmu Reloaded (2026-12-08): Settings > Language. The launcher's 13 languages (Language.h), saved as
// AppSettings' ui/language and applied at the next start, with a button that starts it again now.

#include "app/Services.h"
#include "core/Language.h"
#include "core/ProcessGate.h"
#include "widgets/Button.h"
#include "widgets/InfoNote.h"

#include <QApplication>
#include <QComboBox>
#include <QProcess>

QWidget* SettingsSections::language(Services& s)
{
    const SettingsKit::Section sec = SettingsKit::makeSection(
        QStringLiteral("Language"),
        QStringLiteral("The launcher speaks 13 languages. Texts not translated yet stay in English."));

    sec.caps(QStringLiteral("Launcher"));
    QList<QPair<QString, QVariant>> items;
    const Language::Info* system = Language::find(Language::systemCode());
    items << qMakePair(XT("System language") + (system ? QStringLiteral(" (%1)").arg(system->native) : QString()), QVariant(QString()));
    for (const Language::Info& info : Language::all())
        items << qMakePair(info.native, QVariant(info.code));
    auto* box = SettingsKit::dropdown(items, s.settings.language(), 240);
    box->setObjectName(QStringLiteral("languageBox"));
    sec.row(QStringLiteral("Language"), QStringLiteral("Applies when the launcher starts again."), box);

    auto* restart = new Button(XT("Restart now"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("refresh"));
    restart->setObjectName(QStringLiteral("restartForLanguage"));
    restart->setEnabled(false);
    sec.row(QStringLiteral("Restart the launcher"), QStringLiteral("Not while a game or a warm-up is running."), restart);

    auto* note = new InfoNote({}, Theme::Tone::Neutral, QStringLiteral("info"));
    sec.add(note, 8);

    const auto sync = [&s, box, restart, note] {
        const QString chosen = box->currentData().toString();
        const bool changed = Language::resolve(chosen) != Language::current();
        restart->setEnabled(changed && s.gate.isFree());
        const QString code = Language::resolve(chosen);
        const QPair<int, int> cov = Language::coverage(code);
        if (code == QLatin1String("en") || cov.second == 0)
            note->setText(XT("English is the language the launcher is written in."));
        else
            note->setText(XT("%1: %2 of %3 texts translated.").arg(Language::find(code)->native).arg(cov.first).arg(cov.second));
    };
    QObject::connect(box, &QComboBox::currentIndexChanged, box, [&s, box, sync] {
        s.settings.setLanguage(box->currentData().toString());
        sync();
    });
    QObject::connect(&s.gate, &ProcessGate::changed, box, sync);
    QObject::connect(restart, &Button::clicked, restart, [&s] {
        if (!s.gate.isFree())
            return;
        if (QProcess::startDetached(QCoreApplication::applicationFilePath(), {}))
            QCoreApplication::quit();
    });
    sync();

    sec.caps(QStringLiteral("larp"));
    sec.row(QStringLiteral("F10 menu"),
            QStringLiteral("larp's own menu (F10) is part of larp, not of the launcher. With its switch on the runner's card, larp starts in the launcher's language; larp has no Japanese or Korean yet, so those start in English."));

    sec.finish();
    return sec.page;
}
