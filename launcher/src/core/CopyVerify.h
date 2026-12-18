#pragma once

// XSEmu Reloaded: copying a folder or a file so that the copy is proven the same: every file is read,
// written and read back, and its SHA-256 compared with the source's. A copy is made under <to>.part
// and renamed to <to> only when every file matched, so <to> is never half a copy. The source is only
// read. Used by the save copies before each session, the cache's backup and restore, and the import
// from XSEmu.

#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

namespace CopyVerify {

using Progress = std::function<void(qint64 done, qint64 total)>;

// Bytes of every file under dir (a file: its size); skip: first-level names left out.
qint64 treeBytes(const QString& dir, const QStringList& skip = {});
// Copies the folder `from` to `to`, which must not exist. False with *error (nothing left at `to`) when
// a file could not be read, written or did not match, or when cancel was set.
bool copyTree(const QString& from, const QString& to, const QStringList& skip = {}, const Progress& progress = {},
              const std::atomic_bool* cancel = nullptr, QString* error = nullptr);
// Copies one file to `to` (replaced only once the copy matched).
bool copyFile(const QString& from, const QString& to, QString* error = nullptr);
// The SHA-256 of a file, hex; empty when it cannot be read.
QByteArray sha256(const QString& path);

// Fast path for what can be made again (the shader cache): the system copies the file to <to>.part, size and
// time are compared, and it is put in place in one step. No hash: a wrong byte on the disk would not show.
// Never for saves or settings (those use copyFile / copyTree, which read the copy back).
bool copyFast(const QString& from, const QString& to, QString* error = nullptr);
struct Job {
    QString from;
    QString to;
    qint64 size = 0;
};
// copyFast for each job, `threads` at a time (low disk priority). onFile(bytes) is called once per file done,
// one call at a time. False with *error (empty when cancelled) at the first failure; what was copied stays, whole.
bool copyMany(const QList<Job>& jobs, int threads, const std::function<void(qint64 bytes)>& onFile, const std::atomic_bool* cancel,
              QString* error);

}
