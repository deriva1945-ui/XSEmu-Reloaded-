#pragma once

// XSEmu Reloaded: VODKA's per-title settings.ini, read and written as its own F10 menu does: the text is read
// again just before a change, only the one key's line is replaced, the result goes to a temporary file that is
// renamed over the original, and the whole is done again when the file changed in between (the F10 menu or
// VODKA's own launcher wrote another key). A busy file (VODKA has it open) is tried again up to 20 times.
// Nothing here copies the values: the page asks the file every time.

#include <QObject>
#include <QString>
#include <QTimer>

class QFileSystemWatcher;

namespace VodkaSettingsFile {

// "" when the file is missing, has no such key or cannot be read; "default" is a value like any other
QString value(const QString& path, const QString& key);
// Changes one key (added at the end of its section when the file lacks it). False, with *error, when the
// file is missing (VODKA makes it at its first start; nothing is invented) or cannot be written.
bool set(const QString& path, const QString& section, const QString& key, const QString& value, QString* error);

}

// Tells when the file changed under us, grouped: a burst of writes is one signal 300 ms after the last. A
// rename over the file ends a watch on the file itself, so the folder is watched too and the file added again.
class VodkaSettingsWatcher : public QObject {
    Q_OBJECT
public:
    explicit VodkaSettingsWatcher(QObject* parent = nullptr);
    void watch(const QString& path); // empty: stop
    QString path() const { return m_path; }
    bool watching(const QString& what) const; // for tests: is this file or folder watched now

signals:
    void changed();

private:
    void rearm();
    QFileSystemWatcher* m_watcher;
    QTimer m_debounce;
    QString m_path;
};
