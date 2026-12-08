#pragma once

// XSEmu Reloaded: a runner's own cache folder (larp: <runner folder>\cache, with its compiled
// pipelines, shaders, images and DirectStorage index) for the player: how big it is, a backup of it
// in the launcher's data, putting a backup back, and clearing it. A backup records the GPU and driver
// it was made with: compiled pipelines only work with the same GPU and driver, so a restore onto
// another one is allowed but said to be of no use for them.
//
//   <launcher data>/cache-backups/<runner>/<yyyyMMdd-HHmmss>/cache/...      the copy (CopyVerify)
//   <launcher data>/cache-backups/<runner>/<yyyyMMdd-HHmmss>/backup.json    GPU, driver, size, when
//
// Only the newest backup of each runner is kept (a cache can be several GB).
//
// The driver watch remembers the GPU and driver seen last (<launcher data>/gpu-driver.json), so the
// launcher can say when the driver changed: the runner then recompiles its pipelines, and larp's
// NVIDIA driver profile is checked again.

#include "CopyVerify.h"

#include <QDateTime>
#include <QList>
#include <QString>

namespace CacheTools {

struct Backup {
    QString path;   // its folder
    QString runner;
    QDateTime at;
    QString gpu;
    QString driver;
    qint64 bytes = 0;
};

// The runner's cache folder: <runner dir>/cache.
QString cacheDir(const QString& runnerDir);
// Bytes and files in the cache folder (walks it: call it off the UI thread).
struct Size {
    qint64 bytes = 0;
    int files = 0;
};
Size size(const QString& cacheDir);

QString backupsRoot(const QString& launcherData, const QString& runner);
// Every backup of the runner, newest first.
QList<Backup> backups(const QString& launcherData, const QString& runner);
// Copies the cache folder, proven by hash, then deletes the older backups of the runner.
bool backup(const QString& launcherData, const QString& runner, const QString& cacheDir, const QString& gpu,
            const QString& driver, const CopyVerify::Progress& progress, const std::atomic_bool* cancel,
            QString* error, Backup* made = nullptr);
// Puts the backup's copy in place of the cache folder: copied beside it first, then swapped, so a
// failed copy leaves the cache as it was.
bool restore(const Backup& backup, const QString& cacheDir, const CopyVerify::Progress& progress,
             const std::atomic_bool* cancel, QString* error);
// Deletes what is inside the cache folder and keeps the folder. Refuses a folder not named "cache".
bool clear(const QString& cacheDir, QString* error);
// Whether a backup's pipelines fit this GPU and driver (unknown values match).
bool fits(const Backup& backup, const QString& gpu, const QString& driver);

// The driver watch: records gpu and driver as the last seen; true when they differ from the
// record before (a first record is no change). *before: the previous driver.
bool driverChanged(const QString& launcherData, const QString& gpu, const QString& driver, QString* before = nullptr);
// The driver (and GPU, when that changed too) seen before the last change, until the player dismissed
// the notice; empty when there is none.
QString driverNotice(const QString& launcherData);
void dismissDriverNotice(const QString& launcherData);

}
