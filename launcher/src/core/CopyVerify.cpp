#include "core/CopyVerify.h"

#include "core/Language.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <mutex>
#include <thread>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace CopyVerify {

namespace {

constexpr qint64 kChunk = 4 * 1024 * 1024;

QString relative(const QString& root, const QString& path) { return QDir(root).relativeFilePath(path); }

bool skipped(const QString& rel, const QStringList& skip)
{
    return !skip.isEmpty() && skip.contains(rel.section(QLatin1Char('/'), 0, 0), Qt::CaseInsensitive);
}

// copies and hashes as it goes; then reads the copy back
bool copyOne(const QString& from, const QString& to, qint64* done, qint64 total, const Progress& progress, const std::atomic_bool* cancel, QString* error)
{
    QFile in(from);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error)
            *error = XT("Could not read %1.").arg(QDir::toNativeSeparators(from));
        return false;
    }
    if (!QDir().mkpath(QFileInfo(to).absolutePath())) {
        if (error)
            *error = XT("Could not make the folder for %1.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    QFile out(to);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    QCryptographicHash source(QCryptographicHash::Sha256);
    while (!in.atEnd()) {
        if (cancel && cancel->load()) {
            if (error)
                error->clear();
            return false;
        }
        const QByteArray chunk = in.read(kChunk);
        if (chunk.isEmpty() && in.error() != QFile::NoError) {
            if (error)
                *error = XT("Could not read %1.").arg(QDir::toNativeSeparators(from));
            return false;
        }
        source.addData(chunk);
        if (out.write(chunk) != chunk.size()) {
            if (error)
                *error = XT("Could not write %1 (is the drive full?).").arg(QDir::toNativeSeparators(to));
            return false;
        }
        if (done) {
            *done += chunk.size();
            if (progress)
                progress(*done, total);
        }
    }
    // the time goes on while the file is still open: Qt needs it open to set it
    out.setFileTime(QFileInfo(from).lastModified(), QFileDevice::FileModificationTime);
    out.close();
    if (sha256(to) != source.result().toHex()) {
        if (error)
            *error = XT("The copy of %1 does not match the original.").arg(QDir::toNativeSeparators(from));
        return false;
    }
    return true;
}


#ifdef Q_OS_WIN
// the path as Windows wants it for long names: \\?\C:\... or \\?\UNC\server\share\...
std::wstring longPath(const QString& path)
{
    QString native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    if (native.startsWith(QLatin1String("\\\\?\\")))
        return native.toStdWString();
    if (native.startsWith(QLatin1String("\\\\")))
        return (QStringLiteral("\\\\?\\UNC\\") + native.mid(2)).toStdWString();
    return (QStringLiteral("\\\\?\\") + native).toStdWString();
}
#endif

// puts `part` at `to`, replacing what is there in one step: `to` is never missing in between
bool replaceWith(const QString& part, const QString& to)
{
#ifdef Q_OS_WIN
    // someone else (the antivirus, a search indexer) may have `to` open for a moment: try again a few times
    for (int attempt = 0; attempt < 20; ++attempt) {
        if (MoveFileExW(longPath(part).c_str(), longPath(to).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        Sleep(25);
    }
    return false;
#else
    return QFile::rename(part, to) || (QFile::remove(to) && QFile::rename(part, to));
#endif
}

}

QByteArray sha256(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f))
        return {};
    return hash.result().toHex();
}

qint64 treeBytes(const QString& dir, const QStringList& skip)
{
    const QFileInfo info(dir);
    if (info.isFile())
        return info.size();
    qint64 bytes = 0;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (!skipped(relative(dir, it.filePath()), skip) && !it.fileInfo().isSymLink())
            bytes += it.fileInfo().size();
    }
    return bytes;
}

bool copyTree(const QString& from, const QString& to, const QStringList& skip, const Progress& progress, const std::atomic_bool* cancel, QString* error)
{
    if (!QFileInfo(from).isDir()) {
        if (error)
            *error = XT("%1 is not there.").arg(QDir::toNativeSeparators(from));
        return false;
    }
    if (QFileInfo::exists(to)) {
        if (error)
            *error = XT("%1 is there already.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    const QString part = to + QStringLiteral(".part");
    QDir(part).removeRecursively();
    if (!QDir().mkpath(part)) {
        if (error)
            *error = XT("Could not make %1.").arg(QDir::toNativeSeparators(part));
        return false;
    }
    const qint64 total = treeBytes(from, skip);
    qint64 done = 0;
    if (progress)
        progress(0, total);
    QDirIterator it(from, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        const QString rel = relative(from, info.filePath());
        if (skipped(rel, skip) || info.isSymLink())
            continue;
        const QString target = QDir(part).filePath(rel);
        const bool ok = info.isDir() ? QDir().mkpath(target) : copyOne(info.filePath(), target, &done, total, progress, cancel, error);
        if (!ok) {
            QDir(part).removeRecursively();
            return false;
        }
    }
    if (!QDir().rename(part, to)) {
        QDir(part).removeRecursively();
        if (error)
            *error = XT("Could not put the copy in place at %1.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    return true;
}

bool copyFile(const QString& from, const QString& to, QString* error)
{
    const QString part = to + QStringLiteral(".part");
    QFile::remove(part);
    if (!copyOne(from, part, nullptr, 0, {}, nullptr, error)) {
        QFile::remove(part);
        return false;
    }
    if (!replaceWith(part, to)) {
        QFile::remove(part);
        if (error)
            *error = XT("Could not put %1 in place.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    return true;
}


bool copyFast(const QString& from, const QString& to, QString* error)
{
    const QFileInfo src(from);
    if (!QDir().mkpath(QFileInfo(to).absolutePath())) {
        if (error)
            *error = XT("Could not make the folder for %1.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    const QString part = to + QStringLiteral(".part");
    QFile::remove(part);
    bool copied;
#ifdef Q_OS_WIN
    copied = CopyFileExW(longPath(from).c_str(), longPath(part).c_str(), nullptr, nullptr, nullptr, COPY_FILE_ALLOW_DECRYPTED_DESTINATION) != 0;
#else
    copied = QFile::copy(from, part);
#endif
    if (!copied) {
        QFile::remove(part);
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    QFileInfo made(part);
    if (made.size() != src.size()) {
        QFile::remove(part);
        if (error)
            *error = XT("The copy of %1 does not match the original.").arg(QDir::toNativeSeparators(from));
        return false;
    }
    if (made.lastModified() != src.lastModified()) {
        QFile f(part);
        if (f.open(QIODevice::ReadWrite)) {
            f.setFileTime(src.lastModified(), QFileDevice::FileModificationTime);
            f.close();
        }
    }
    if (!replaceWith(part, to)) {
        QFile::remove(part);
        if (error)
            *error = XT("Could not put %1 in place.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    return true;
}

bool copyMany(const QList<Job>& jobs, int threads, const std::function<void(qint64)>& onFile, const std::atomic_bool* cancel, QString* error)
{
    std::atomic<int> next{0};
    std::atomic_bool failed{false};
    std::mutex lock;
    QString firstError;
    const auto work = [&] {
#ifdef Q_OS_WIN
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN); // low disk priority: the PC stays usable
#endif
        for (;;) {
            const int i = next.fetch_add(1);
            if (i >= jobs.size() || failed.load() || (cancel && cancel->load()))
                return;
            QString why;
            if (!copyFast(jobs[i].from, jobs[i].to, &why)) {
                std::lock_guard<std::mutex> g(lock);
                if (!failed.exchange(true))
                    firstError = why;
                return;
            }
            std::lock_guard<std::mutex> g(lock);
            if (onFile)
                onFile(jobs[i].size);
        }
    };
    const int n = std::clamp(threads, 1, 16);
    std::vector<std::thread> pool;
    for (int t = 1; t < n; ++t)
        pool.emplace_back(work);
    work();
    for (std::thread& t : pool)
        t.join();
    if (failed.load()) {
        if (error)
            *error = firstError;
        return false;
    }
    if (cancel && cancel->load()) {
        if (error)
            error->clear();
        return false;
    }
    return true;
}

}
