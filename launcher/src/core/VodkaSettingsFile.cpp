#include "VodkaSettingsFile.h"
#include "LarpIni.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QThread>

namespace {

QByteArray bytes(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

}

namespace VodkaSettingsFile {

QString value(const QString& path, const QString& key)
{
    const auto ini = LarpIni::load(path, nullptr);
    return ini && ini->has(key) ? ini->value(QString(), key) : QString();
}

bool set(const QString& path, const QString& section, const QString& key, const QString& value, QString* error)
{
    QString why;
    for (int attempt = 0; attempt < 20; ++attempt) {
        if (!QFileInfo::exists(path)) {
            if (error)
                *error = QStringLiteral("%1 is not there yet").arg(QDir::toNativeSeparators(path));
            return false;
        }
        const QByteArray before = bytes(path);
        auto ini = LarpIni::load(path, &why);
        if (!ini) {
            QThread::msleep(25);
            continue;
        }
        if (ini->has(key) && ini->value(section, key) == value)
            return true; // already so
        ini->set(section, key, value);
        if (bytes(path) != before) {
            QThread::msleep(5); // someone wrote between our read and now: read again
            continue;
        }
        if (ini->save(path, &why))
            return true;
        QThread::msleep(25);
    }
    if (error)
        *error = why;
    return false;
}

}

VodkaSettingsWatcher::VodkaSettingsWatcher(QObject* parent)
    : QObject(parent)
    , m_watcher(new QFileSystemWatcher(this))
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(300);
    connect(&m_debounce, &QTimer::timeout, this, [this] {
        rearm();
        emit changed();
    });
    const auto touched = [this] { m_debounce.start(); };
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, touched);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, touched);
}

void VodkaSettingsWatcher::watch(const QString& path)
{
    if (!m_watcher->files().isEmpty())
        m_watcher->removePaths(m_watcher->files());
    if (!m_watcher->directories().isEmpty())
        m_watcher->removePaths(m_watcher->directories());
    m_debounce.stop();
    m_path = path;
    rearm();
}

void VodkaSettingsWatcher::rearm()
{
    if (m_path.isEmpty())
        return;
    const QString dir = QFileInfo(m_path).absolutePath();
    if (!m_watcher->directories().contains(dir) && QFileInfo(dir).isDir())
        m_watcher->addPath(dir);
    if (!m_watcher->files().contains(m_path) && QFileInfo::exists(m_path))
        m_watcher->addPath(m_path);
}

bool VodkaSettingsWatcher::watching(const QString& what) const
{
    return m_watcher->files().contains(what) || m_watcher->directories().contains(what);
}
