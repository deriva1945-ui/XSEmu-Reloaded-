#pragma once

// XSEmu Reloaded (2026-12-07): the launcher's languages, the same 13 the games it runs offer.
//
// Every text people see goes through XT("English text") (or a QObject's tr()); the translation of each
// language is launcher/i18n/<code>.json, {"English text": "translation"}, built into the launcher.
// A text with no translation stays in English. The choice is AppSettings' "ui/language" ("" = the
// system's language when it is one of the 13, else English) and applies at the next start.
//
//   Language::install(app, settings.language());   // main.cpp, before any widget exists
//   label->setText(XT("Settings"));
//   label->setText(XT("%1 installed").arg(name));

#include <QCoreApplication>
#include <QList>
#include <QString>

class QCoreApplication;

namespace Language {

struct Info {
    QString code;      // "es", "es-mx", "en", "fr", "de", "it", "pt-br", "pl", "ru", "ja", "ko", "zh-hans", "zh-hant"
    QString native;    // its own name: "Español (España)", "日本語"
    QString locale;    // the QLocale name: "es_ES"
    QString larp;      // the tag LARP_LANGUAGE takes for it; empty: larp has no such language (English then)
};

// The 13 languages, in the order the games list them.
const QList<Info>& all();
const Info* find(const QString& code);
// The system's language as one of the 13 ("es-mx" for Spanish in Mexico or Latin America, "zh-hant" for
// Traditional Chinese), else "en".
QString systemCode();
// The code in use: the chosen one when it is known, else systemCode().
QString resolve(const QString& chosen);

// Installs the translation of resolve(chosen) on the application and sets QLocale's default to it.
// Returns the code in use.
QString install(QCoreApplication& app, const QString& chosen);
// The code install() put in place ("en" before it ran).
QString current();

// How many of the texts of a language's file have a translation, for Settings (done, total).
QPair<int, int> coverage(const QString& code);

}

// The translation of an English text in the language in use (context "XSEmu").
inline QString XT(const char* text) { return QCoreApplication::translate("XSEmu", text); }
// The same for a text that is not in the code (the runner list's labels and descriptions).
inline QString XTs(const QString& text) { return text.isEmpty() ? text : QCoreApplication::translate("XSEmu", text.toUtf8().constData()); }
