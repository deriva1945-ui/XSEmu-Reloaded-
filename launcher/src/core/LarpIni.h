#pragma once

// XSEmu Reloaded: larp's per-title settings.ini and menu_style.ini, read and changed the way larp's own
// code does it (crates/larp-hle/src/settings/file.rs): `key = value` lines under `[section]` headers,
// `;` or `#` comments, kept as their lines so a changed value replaces its one line and every comment
// stays. A key is found by its last line in the file, whatever its section (as larp reads it); a key
// the file lacks goes after its section's last entry, a section it lacks at the end. larp reads UTF-8
// and UTF-16 (a byte order mark says which); this writes UTF-8, as the F10 menu does.

#include <QString>
#include <QStringList>

#include <optional>

class LarpIni {
public:
    // nullopt (with *error) when the file is missing or cannot be read
    static std::optional<LarpIni> load(const QString& path, QString* error);
    // the key's value, trimmed and without an inline comment; "" when the file has no such key
    QString value(const QString& section, const QString& key) const;
    bool has(const QString& key) const;
    // replaces the key's line (its inline comment kept) or adds `key = value` at the end of the section
    // (of the file when section is empty)
    void set(const QString& section, const QString& key, const QString& value);
    // copies path to path + ".bak", then writes UTF-8 to a temporary file renamed over path
    bool save(const QString& path, QString* error) const;
    QString text() const;

private:
    int lineOf(const QString& key) const;
    QStringList m_lines;
    QString m_newline = QStringLiteral("\n");
    bool m_finalNewline = true;
};
