#include "core/CopyVerify.h"

#include "core/Language.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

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
    out.close();
    out.setFileTime(QFileInfo(from).lastModified(), QFileDevice::FileModificationTime);
    if (sha256(to) != source.result().toHex()) {
        if (error)
            *error = XT("The copy of %1 does not match the original.").arg(QDir::toNativeSeparators(from));
        return false;
    }
    return true;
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
    if (QFileInfo::exists(to) && !QFile::remove(to)) {
        QFile::remove(part);
        if (error)
            *error = XT("Could not replace %1.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    if (!QFile::rename(part, to)) {
        QFile::remove(part);
        if (error)
            *error = XT("Could not put %1 in place.").arg(QDir::toNativeSeparators(to));
        return false;
    }
    return true;
}

}
