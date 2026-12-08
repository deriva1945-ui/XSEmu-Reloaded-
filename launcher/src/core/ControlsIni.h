#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// XSEmu Reloaded: larp's mouse and keyboard controls file (controls.ini: "key = value" lines, '#' and
// ';' comments). The launcher edits it in place: every comment and line it does not change stays as it
// was, and the file before each write is kept as controls.ini.bak. A game can have its own file
// (controls-<title id>.ini, the runner's controlsFile setting): it starts as a copy of the shared one.
class ControlsIni {
public:
    struct Entry {
        QString key;   // "move_up"
        QString value; // the example's value: "W"
        QString help;  // the comment lines above it in the example, joined
    };

    static ControlsIni read(const QString& path);
    static ControlsIni parse(const QString& text);
    QString text() const;

    bool has(const QString& key) const;
    QString value(const QString& key) const;
    // Sets a key's value on its own line (the first one), or adds it at the end; an empty value
    // removes the line, so larp uses its own default.
    void set(const QString& key, const QString& value);
    QStringList keys() const;

    // Writes it, keeping what was there as <path>.bak first.
    bool save(const QString& path, QString* error) const;

    // The keys an example file sets, each with the comment above it (what it does, the keys it takes).
    static QList<Entry> describe(const QString& exampleText);
    // A value is key names separated by commas (W, UP, MOUSE4), "none", or a number.
    static bool validValue(const QString& value);

    static QString sharedFile(const QString& runnerDir);
    static QString gameFile(const QString& runnerDir, const QString& titleId);
    // larp's controls.example.ini in the install folder, up to two folders down; empty: none.
    static QString exampleFile(const QString& installDir);
    // A game's own file starts as a copy of the shared one (when there is one). True when it exists after.
    static bool ensureGameFile(const QString& path, const QString& shared);

private:
    static int lineOf(const QStringList& lines, const QString& key);
    QStringList m_lines;
};
