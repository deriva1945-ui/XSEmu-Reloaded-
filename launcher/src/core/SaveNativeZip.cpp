#include "SaveNativeZip.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QVector>

#include "miniz.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace {

constexpr qint64 kMaxArchiveBytes = 512LL * 1024 * 1024;
constexpr qint64 kMaxEntryBytes = 256LL * 1024 * 1024;
constexpr qint64 kMaxTotalBytes = 512LL * 1024 * 1024;
constexpr mz_uint64 kMaxAllocation = 32ULL * 1024 * 1024;
constexpr int kMaxEntries = 4096;
constexpr int kMaxNameBytes = 512;
constexpr mz_uint kFlagDataDescriptor = 0x0008;
constexpr mz_uint kFlagUtf8 = 0x0800;

bool fail(QString* error, const QString& message)
{
    if (error)
        *error = message;
    return false;
}

quint16 read16(const void* data)
{
    const auto* bytes = static_cast<const unsigned char*>(data);
    return quint16(bytes[0] | (bytes[1] << 8));
}

quint32 read32(const void* data)
{
    const auto* bytes = static_cast<const unsigned char*>(data);
    return quint32(bytes[0]) | (quint32(bytes[1]) << 8) | (quint32(bytes[2]) << 16)
        | (quint32(bytes[3]) << 24);
}

size_t readArchive(void* opaque, mz_uint64 offset, void* buffer, size_t size)
{
    auto* file = static_cast<QFile*>(opaque);
    if (offset > quint64(std::numeric_limits<qint64>::max())
        || size > size_t(std::numeric_limits<qint64>::max()) || !file->seek(qint64(offset)))
        return 0;
    const qint64 count = file->read(static_cast<char*>(buffer), qint64(size));
    return count > 0 ? size_t(count) : 0;
}

void* allocateCapped(void*, size_t items, size_t size)
{
    if (size != 0 && items > size_t(kMaxAllocation) / size)
        return nullptr;
    const size_t bytes = items * size;
    if (bytes > size_t(kMaxAllocation))
        return nullptr;
    return std::malloc(bytes ? bytes : 1);
}

void freeCapped(void*, void* pointer)
{
    std::free(pointer);
}

void* reallocateCapped(void*, void* pointer, size_t items, size_t size)
{
    if (size != 0 && items > size_t(kMaxAllocation) / size)
        return nullptr;
    const size_t bytes = items * size;
    if (bytes > size_t(kMaxAllocation))
        return nullptr;
    return std::realloc(pointer, bytes ? bytes : 1);
}

bool validFooter(QFile& archive, qint64 size, QString* error)
{
    constexpr qint64 kFooterSearch = 22 + 65535;
    if (size < 22)
        return fail(error, QStringLiteral("The save archive is not a valid ZIP file."));
    const qint64 tailSize = qMin(size, kFooterSearch);
    if (!archive.seek(size - tailSize))
        return fail(error, QStringLiteral("Could not read the save archive."));
    const QByteArray tail = archive.read(tailSize);
    if (tail.size() != tailSize)
        return fail(error, QStringLiteral("Could not read the save archive."));
    for (qsizetype i = tail.size() - 22; i >= 0; --i) {
        if (read32(tail.constData() + i) != 0x06054b50u)
            continue;
        const quint16 commentSize = read16(tail.constData() + i + 20);
        if (i + 22 + commentSize != tail.size())
            continue;
        if (read16(tail.constData() + i + 4) != 0 || read16(tail.constData() + i + 6) != 0)
            return fail(error, QStringLiteral("Multi-part ZIP archives are not supported."));
        return true;
    }
    return fail(error, QStringLiteral("The save archive is not a valid ZIP file."));
}

bool validScratch(const QString& path, QString* root, QString* error)
{
    const QFileInfo info(path);
    if (!info.isAbsolute())
        return fail(error, QStringLiteral("The save scratch folder must be an absolute path."));
    if (!info.exists() || !info.isDir() || info.isSymLink() || info.isJunction())
        return fail(error, QStringLiteral("The save scratch folder must be an existing folder without links."));
    const QString resolved = info.canonicalFilePath();
    if (resolved.isEmpty())
        return fail(error, QStringLiteral("The save scratch folder cannot be resolved."));
    const QStringList existing = QDir(resolved).entryList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    if (!existing.isEmpty())
        return fail(error, QStringLiteral("The save scratch folder must be empty."));
#ifdef Q_OS_UNIX
    if (info.ownerId() != ::geteuid()
        || (info.permissions() & (QFileDevice::WriteGroup | QFileDevice::WriteOther)) != 0)
        return fail(error, QStringLiteral("The save scratch folder must be private to this user."));
#endif
    *root = QDir::cleanPath(resolved);
    return true;
}

bool unsafeCharacter(QChar character)
{
    const ushort value = character.unicode();
    return value < 0x20 || value == 0x7f || (value >= 0x80 && value <= 0x9f)
        || value == 0x061c || value == 0x200e || value == 0x200f
        || (value >= 0x202a && value <= 0x202e) || (value >= 0x2066 && value <= 0x2069)
        || value == 0x2028 || value == 0x2029 || value == 0xfeff;
}

const QStringList& deviceNames()
{
    static const QStringList names{
        QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL"),
        QStringLiteral("CLOCK$"), QStringLiteral("CONIN$"), QStringLiteral("CONOUT$"),
        QStringLiteral("COM0"), QStringLiteral("COM1"), QStringLiteral("COM2"), QStringLiteral("COM3"),
        QStringLiteral("COM4"), QStringLiteral("COM5"), QStringLiteral("COM6"), QStringLiteral("COM7"),
        QStringLiteral("COM8"), QStringLiteral("COM9"), QStringLiteral("LPT0"), QStringLiteral("LPT1"),
        QStringLiteral("LPT2"), QStringLiteral("LPT3"), QStringLiteral("LPT4"), QStringLiteral("LPT5"),
        QStringLiteral("LPT6"), QStringLiteral("LPT7"), QStringLiteral("LPT8"), QStringLiteral("LPT9"),
        QStringLiteral("COM\u00b9"), QStringLiteral("COM\u00b2"), QStringLiteral("COM\u00b3"),
        QStringLiteral("LPT\u00b9"), QStringLiteral("LPT\u00b2"), QStringLiteral("LPT\u00b3")};
    return names;
}

bool decodeName(const QByteArray& raw, bool utf8Flag, QString* text)
{
    if (raw.contains('\0'))
        return false;
    const QString decoded = QString::fromUtf8(raw);
    if (decoded.toUtf8() == raw) {
        *text = decoded;
        return true;
    }
    if (utf8Flag)
        return false;
    QString latin1;
    latin1.reserve(raw.size());
    for (const char byte : raw)
        latin1.append(QChar(static_cast<unsigned char>(byte)));
    *text = latin1;
    return true;
}

struct EntryName {
    QString relative;
    QString key;
    QStringList parts;
    QStringList keys;
};

bool validName(const QByteArray& raw, bool utf8Flag, EntryName* name, QString* error)
{
    if (raw.isEmpty() || raw.size() > kMaxNameBytes)
        return fail(error, QStringLiteral("The save archive contains an entry name that is too long."));
    QString text;
    if (!decodeName(raw, utf8Flag, &text))
        return fail(error, QStringLiteral("The save archive contains an entry name that is not valid UTF-8."));
    for (const QChar character : text) {
        if (unsafeCharacter(character))
            return fail(error, QStringLiteral("The save archive contains an entry name with control characters."));
    }
    text.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (text.endsWith(QLatin1Char('/')))
        text.chop(1);
    if (text.isEmpty() || text.startsWith(QLatin1Char('/')) || text.contains(QLatin1Char(':')))
        return fail(error, QStringLiteral("The save archive contains an unsafe entry path."));

    const QStringList parts = text.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    QStringList checked;
    QStringList keys;
    for (const QString& part : parts) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String("..")
            || part.endsWith(QLatin1Char('.')) || part.endsWith(QLatin1Char(' '))
            || part.size() > 255 || part.toUtf8().size() > 255)
            return fail(error, QStringLiteral("The save archive contains an unsafe entry path."));
        for (const QChar character : part) {
            if (QStringLiteral("<>\"|?*").contains(character))
                return fail(error, QStringLiteral("The save archive contains an entry name that is not portable."));
        }
        const QString device = part.section(QLatin1Char('.'), 0, 0).trimmed().toUpper();
        if (deviceNames().contains(device, Qt::CaseSensitive))
            return fail(error, QStringLiteral("The save archive contains a Windows device name."));
        checked.append(part);
        keys.append(part.normalized(QString::NormalizationForm_C).toCaseFolded());
    }
    const QString relative = checked.join(QLatin1Char('/'));
    if (relative.toUtf8().size() > kMaxNameBytes || QDir::isAbsolutePath(relative)
        || QDir::cleanPath(relative) != relative)
        return fail(error, QStringLiteral("The save archive contains an unsafe entry path."));

    name->relative = relative;
    name->parts = checked;
    name->keys = keys;
    name->key = keys.join(QLatin1Char('/'));
    return true;
}

struct Plan {
    EntryName name;
    mz_uint index = 0;
    mz_uint method = 0;
    mz_uint flags = 0;
    quint32 crc = 0;
    mz_uint64 compSize = 0;
    mz_uint64 uncompSize = 0;
    mz_uint64 localOffset = 0;
    mz_uint64 dataEnd = 0;
    bool directory = false;
};

bool verifyLocalHeader(mz_zip_archive& zip, Plan& plan, const QByteArray& rawName, quint64 archiveSize,
                       quint64 directoryOffset, QString* error)
{
    unsigned char header[30];
    if (mz_zip_read_archive_data(&zip, plan.localOffset, header, sizeof header) != sizeof header
        || read32(header) != 0x04034b50u)
        return fail(error, QStringLiteral("The save archive is damaged: a local header is missing."));
    const quint16 localFlags = read16(header + 6);
    const quint16 localMethod = read16(header + 8);
    const quint32 localCrc = read32(header + 14);
    const quint32 localComp = read32(header + 18);
    const quint32 localUncomp = read32(header + 22);
    const quint16 localNameLength = read16(header + 26);
    const quint16 localExtraLength = read16(header + 28);
    if (localFlags != plan.flags || localMethod != plan.method
        || localNameLength != quint16(rawName.size()))
        return fail(error, QStringLiteral("The save archive is damaged: a local header does not match."));
    char localName[kMaxNameBytes + 1];
    if (localNameLength != 0
        && mz_zip_read_archive_data(&zip, plan.localOffset + 30, localName, localNameLength)
            != localNameLength)
        return fail(error, QStringLiteral("The save archive is damaged: a local name is missing."));
    if (localNameLength != 0 && std::memcmp(localName, rawName.constData(), size_t(localNameLength)) != 0)
        return fail(error, QStringLiteral("The save archive is damaged: a local name does not match."));

    if ((plan.flags & kFlagDataDescriptor) == 0) {
        if (localCrc != plan.crc
            || (localComp != 0xffffffffu && quint64(localComp) != plan.compSize)
            || (localUncomp != 0xffffffffu && quint64(localUncomp) != plan.uncompSize))
            return fail(error, QStringLiteral("The save archive is damaged: local sizes do not match."));
    }

    const quint64 headerSize = 30ULL + localNameLength + localExtraLength;
    if (plan.localOffset > archiveSize || headerSize > archiveSize - plan.localOffset)
        return fail(error, QStringLiteral("The save archive is damaged: an entry header is out of range."));
    const quint64 dataOffset = plan.localOffset + headerSize;
    if (plan.compSize > archiveSize - dataOffset)
        return fail(error, QStringLiteral("The save archive is damaged: an entry extends past the file."));
    plan.dataEnd = dataOffset + plan.compSize;
    if (plan.dataEnd > directoryOffset)
        return fail(error, QStringLiteral("The save archive is damaged: an entry overlaps the directory."));
    return true;
}

bool createDirectories(const QString& root, const QStringList& parts, QString* error)
{
    QString parent = root;
    for (const QString& part : parts) {
        const QString path = QDir(parent).filePath(part);
        const QFileInfo info(path);
        if (info.exists() || info.isSymLink()) {
            if (info.isSymLink() || info.isJunction() || !info.isDir())
                return fail(error, QStringLiteral("The save scratch folder contains an unexpected entry."));
        } else {
            QDir directory(parent);
            if (!directory.mkdir(part)) {
                const QFileInfo created(path);
                if (created.isSymLink() || created.isJunction() || !created.isDir())
                    return fail(error, QStringLiteral("Could not create the save scratch subfolder \"%1\".")
                                           .arg(part));
            }
        }
        parent = path;
    }
    return true;
}

struct Sink {
    QFile* file = nullptr;
    qint64 entryBytes = 0;
    qint64 entryLimit = 0;
    qint64* done = nullptr;
    qint64 total = 0;
    const Saves::Progress* progress = nullptr;
    QString* error = nullptr;
    QString entryName;
    bool failed = false;
};

size_t writeEntry(void* opaque, mz_uint64 offset, const void* buffer, size_t size)
{
    auto* sink = static_cast<Sink*>(opaque);
    if (sink->failed)
        return 0;
    if (offset != mz_uint64(sink->entryBytes)
        || quint64(size) > quint64(sink->entryLimit) - quint64(sink->entryBytes)) {
        sink->failed = true;
        fail(sink->error, QStringLiteral("The save archive is damaged: \"%1\" expands past its size.")
                              .arg(sink->entryName));
        return 0;
    }
    const qint64 count = sink->file->write(static_cast<const char*>(buffer), qint64(size));
    if (count != qint64(size)) {
        sink->failed = true;
        const QString reason = sink->file->errorString();
        fail(sink->error, QStringLiteral("Could not write \"%1\" to the save scratch folder: %2")
                              .arg(sink->entryName, reason.isEmpty() ? QStringLiteral("the disk may be full")
                                                                     : reason));
        return 0;
    }
    sink->entryBytes += qint64(size);
    *sink->done += qint64(size);
    if (*sink->progress)
        (*sink->progress)(*sink->done, sink->total);
    return size;
}

class ReaderGuard {
public:
    explicit ReaderGuard(mz_zip_archive* archive)
        : m_archive(archive)
    {
    }
    ~ReaderGuard()
    {
        if (m_open)
            mz_zip_reader_end(m_archive);
    }
    void markOpen() { m_open = true; }

private:
    mz_zip_archive* m_archive;
    bool m_open = false;
};

}

bool SaveNativeZip::extract(const QString& archivePath, const QString& emptyScratchDirectory,
                            const Saves::Progress& progress, QString* error)
{
    if (error)
        error->clear();
    QString root;
    if (!validScratch(emptyScratchDirectory, &root, error))
        return false;

    QFileInfo archiveInfo(archivePath);
    if (!archiveInfo.isFile())
        return fail(error, QStringLiteral("Choose a regular save ZIP file."));
    QFile archive(archivePath);
    if (!archive.open(QIODevice::ReadOnly))
        return fail(error, archive.errorString());
    const qint64 archiveBytes = archive.size();
    if (archiveBytes <= 0)
        return fail(error, QStringLiteral("The save archive is empty."));
    if (archiveBytes > kMaxArchiveBytes)
        return fail(error, QStringLiteral("The save archive is larger than 512 MiB."));
    if (!validFooter(archive, archiveBytes, error))
        return false;

    mz_zip_archive zip{};
    zip.m_pRead = readArchive;
    zip.m_pIO_opaque = &archive;
    zip.m_pAlloc = allocateCapped;
    zip.m_pFree = freeCapped;
    zip.m_pRealloc = reallocateCapped;
    ReaderGuard guard(&zip);
    if (!mz_zip_reader_init(&zip, mz_uint64(archiveBytes),
                            MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY)) {
        switch (mz_zip_get_last_error(&zip)) {
        case MZ_ZIP_UNSUPPORTED_MULTIDISK:
            return fail(error, QStringLiteral("Multi-part ZIP archives are not supported."));
        case MZ_ZIP_TOO_MANY_FILES:
            return fail(error, QStringLiteral("The save archive contains too many entries."));
        case MZ_ZIP_UNSUPPORTED_CDIR_SIZE:
        case MZ_ZIP_ALLOC_FAILED:
            return fail(error, QStringLiteral("The save archive directory is too large."));
        default:
            return fail(error, QStringLiteral("The save archive is not a valid ZIP file."));
        }
    }
    guard.markOpen();
    if (mz_zip_get_archive_file_start_offset(&zip) != 0)
        return fail(error, QStringLiteral("The save archive has an unsupported ZIP layout."));
    if (mz_zip_is_zip64(&zip))
        return fail(error, QStringLiteral("ZIP64 save archives are not supported."));

    const mz_uint fileCount = mz_zip_reader_get_num_files(&zip);
    if (fileCount > mz_uint(kMaxEntries))
        return fail(error, QStringLiteral("The save archive contains too many entries."));

    const quint64 archiveSize = quint64(archiveBytes);
    const quint64 directoryOffset = zip.m_central_directory_file_ofs;
    if (directoryOffset > archiveSize)
        return fail(error, QStringLiteral("The save archive is damaged: its directory is out of range."));

    QVector<Plan> plans;
    plans.reserve(int(fileCount));
    for (mz_uint index = 0; index < fileCount; ++index) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip, index, &stat))
            return fail(error, QStringLiteral("The save archive is damaged: an entry cannot be read."));

        const mz_uint allowedFlags = 0x0002u | 0x0004u | kFlagDataDescriptor | kFlagUtf8;
        if (stat.m_is_encrypted || (stat.m_bit_flag & ~allowedFlags) != 0)
            return fail(error, QStringLiteral("Encrypted or unsupported save archive entries are not accepted."));
        if (stat.m_method != 0 && stat.m_method != MZ_DEFLATED)
            return fail(error, QStringLiteral("The save archive uses an unsupported compression method."));
        if (stat.m_method == 0 && (stat.m_bit_flag & 0x0006u) != 0)
            return fail(error, QStringLiteral("The save archive uses unsupported compression flags."));

        const quint32 attributes = stat.m_external_attr;
        const quint32 dosAttributes = attributes & 0xffffu;
        const quint32 unixType = (attributes >> 16) & 0xf000u;
        if (unixType == 0xa000u || (dosAttributes & 0x400u) != 0)
            return fail(error, QStringLiteral("Save archive links are not accepted."));
        if ((unixType != 0 && unixType != 0x8000u && unixType != 0x4000u)
            || (dosAttributes & 0x40u) != 0 || (dosAttributes & 0x4000u) != 0)
            return fail(error, QStringLiteral("Non-regular save archive entries are not accepted."));

        char nameBuffer[kMaxNameBytes + 2];
        const mz_uint nameLength = mz_zip_reader_get_filename(&zip, index, nameBuffer, sizeof nameBuffer);
        if (nameLength == 0 || nameLength > mz_uint(kMaxNameBytes + 1))
            return fail(error, QStringLiteral("The save archive contains an entry name that is too long."));
        const QByteArray rawName(nameBuffer, int(nameLength - 1));
        if (rawName.contains('\0'))
            return fail(error, QStringLiteral("The save archive contains an entry name with control characters."));
        const bool trailingSlash = rawName.endsWith('/') || rawName.endsWith('\\');
        const bool directory = trailingSlash || unixType == 0x4000u || (dosAttributes & 0x10u) != 0;
        if (unixType == 0x8000u && directory)
            return fail(error, QStringLiteral("The save archive contains a file entry marked as a directory."));

        Plan plan;
        plan.index = index;
        plan.method = stat.m_method;
        plan.flags = stat.m_bit_flag;
        plan.crc = stat.m_crc32;
        plan.compSize = stat.m_comp_size;
        plan.uncompSize = stat.m_uncomp_size;
        plan.localOffset = stat.m_local_header_ofs;
        plan.directory = directory;
        if (!validName(rawName, (stat.m_bit_flag & kFlagUtf8) != 0, &plan.name, error))
            return false;

        if (directory) {
            if (plan.uncompSize != 0 || plan.crc != 0 || (plan.method == 0 && plan.compSize != 0))
                return fail(error, QStringLiteral("The save archive contains a non-empty directory entry."));
        } else {
            if (plan.compSize == 0 && plan.uncompSize != 0)
                return fail(error, QStringLiteral("The save archive contains an empty entry with a size."));
            if (plan.method == 0 && plan.compSize != plan.uncompSize)
                return fail(error, QStringLiteral("The save archive is damaged: stored entry sizes differ."));
            if (plan.uncompSize == 0 && plan.crc != 0)
                return fail(error, QStringLiteral("The save archive contains an empty entry with a checksum."));
            if (plan.uncompSize > mz_uint64(kMaxEntryBytes))
                return fail(error, QStringLiteral("A save file exceeds the 256 MiB entry limit."));
        }
        if (!verifyLocalHeader(zip, plan, rawName, archiveSize, directoryOffset, error))
            return false;
        plans.append(plan);
    }

    QVector<QPair<quint64, quint64>> ranges;
    ranges.reserve(plans.size());
    for (const Plan& plan : plans)
        ranges.append({plan.localOffset, plan.dataEnd});
    std::sort(ranges.begin(), ranges.end());
    for (qsizetype i = 1; i < ranges.size(); ++i) {
        if (ranges.at(i).first < ranges.at(i - 1).second)
            return fail(error, QStringLiteral("The save archive contains overlapping entries."));
    }

    QSet<QString> files;
    QHash<QString, QString> directories;
    QSet<QString> explicitPaths;
    qint64 total = 0;
    for (const Plan& plan : plans) {
        const QString& key = plan.name.key;
        if (explicitPaths.contains(key))
            return fail(error, QStringLiteral("The save archive contains duplicate entries."));
        if (plan.directory) {
            if (files.contains(key))
                return fail(error, QStringLiteral("The save archive contains conflicting entries."));
            const auto existing = directories.constFind(key);
            if (existing != directories.cend() && existing.value() != plan.name.relative)
                return fail(error, QStringLiteral("The save archive contains conflicting folder spellings."));
            directories.insert(key, plan.name.relative);
        } else {
            if (files.contains(key))
                return fail(error, QStringLiteral("The save archive contains duplicate entries."));
            if (directories.contains(key))
                return fail(error, QStringLiteral("The save archive contains conflicting entries."));
            files.insert(key);
            if (plan.uncompSize > mz_uint64(kMaxTotalBytes - total))
                return fail(error, QStringLiteral("The save archive expands beyond the 512 MiB total limit."));
            total += qint64(plan.uncompSize);
        }
        for (qsizetype i = 1; i < plan.name.keys.size(); ++i) {
            const QString ancestorKey = plan.name.keys.mid(0, i).join(QLatin1Char('/'));
            const QString ancestorPath = plan.name.parts.mid(0, i).join(QLatin1Char('/'));
            if (files.contains(ancestorKey))
                return fail(error, QStringLiteral("The save archive contains conflicting entries."));
            const auto existing = directories.constFind(ancestorKey);
            if (existing != directories.cend()) {
                if (existing.value() != ancestorPath)
                    return fail(error, QStringLiteral("The save archive contains conflicting folder spellings."));
            } else {
                directories.insert(ancestorKey, ancestorPath);
            }
        }
        explicitPaths.insert(key);
    }

    if (progress)
        progress(0, total);
    qint64 done = 0;
    for (const Plan& plan : plans) {
        if (plan.directory) {
            if (!createDirectories(root, plan.name.parts, error))
                return false;
            continue;
        }
        if (!createDirectories(root, plan.name.parts.mid(0, plan.name.parts.size() - 1), error))
            return false;
        const QString path = QDir(root).filePath(plan.name.relative);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return fail(error, QStringLiteral("Could not create \"%1\" in the save scratch folder: %2")
                                   .arg(plan.name.relative, file.errorString()));
        Sink sink;
        sink.file = &file;
        sink.entryLimit = qint64(plan.uncompSize);
        sink.done = &done;
        sink.total = total;
        sink.progress = &progress;
        sink.error = error;
        sink.entryName = plan.name.relative;
        if (!mz_zip_reader_extract_to_callback(&zip, plan.index, writeEntry, &sink, 0)) {
            file.close();
            if (!sink.failed)
                fail(error, QStringLiteral("The save archive is damaged: \"%1\" failed its integrity check.")
                                .arg(plan.name.relative));
            return false;
        }
        if (sink.entryBytes != qint64(plan.uncompSize))
            return fail(error, QStringLiteral("The save archive is damaged: \"%1\" has an unexpected size.")
                                   .arg(plan.name.relative));
        if (!file.flush() || file.error() != QFileDevice::NoError)
            return fail(error, QStringLiteral("Could not finish writing \"%1\": %2")
                                   .arg(plan.name.relative, file.errorString()));
        file.close();
        if (file.error() != QFileDevice::NoError)
            return fail(error, QStringLiteral("Could not finish writing \"%1\": %2")
                                   .arg(plan.name.relative, file.errorString()));
    }
    if (done != total)
        return fail(error, QStringLiteral("The save archive is damaged: its contents changed size."));
    return true;
}
