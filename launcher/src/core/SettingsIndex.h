#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// XSEmu Reloaded, block 6: the index of the launcher's Settings. It says which section every setting
// lives in, which settings are advanced, and what the search finds. It changes no key: every name
// below is the one the ini, SettingsProfile and XsemuImport already use. Titles are the English
// words the rows are made with (the page translates them when it shows them).
namespace SettingsIndex {

struct Entry {
    QString section;  // a sectionIds() id
    QString title;    // the row's English title (or the group's, where a setting is not a plain row)
    QString key;      // the ini key behind it; empty for a read-only line or an action
    bool advanced = false;
    bool ownToggle = false; // an advanced setting its section already hides behind its own link
    bool notBuilt = false;  // a row kept visible but switched off because XSEmu Core cannot do it yet: basic view hides it
};

struct Group {
    QString id;       // "play", "library", "emulation", "connection", "appearance", "launcher"
    QStringList sections;
};

// The sections in SettingsPage::Section order.
QStringList sectionIds();
// How the sub-navigation groups them.
QList<Group> groups();
// Every setting of every section.
const QList<Entry>& entries();

// The entries of one section, and the one a row title belongs to (null when none).
QList<Entry> entriesOf(const QString& section);
const Entry* find(const QString& section, const QString& title);

// Whether the query (words, any case) is all found in the entry's English title, its translated
// title or its section's names. Keys are not searched.
bool matches(const Entry& entry, const QString& query, const QString& translatedTitle, const QString& sectionTitles);

}
