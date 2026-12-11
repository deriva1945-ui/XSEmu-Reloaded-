#include "core/SaveZip.h"

#include "core/CopyVerify.h"
#include "core/Language.h"
#include "core/SaveNativeZip.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTemporaryDir>

#include <algorithm>
#include <array>

namespace SaveZip {

namespace {

quint32 crc32(QByteArrayView data)
{
    static constexpr auto table = [] {
        std::array<quint32, 256> values{};
        for (quint32 i = 0; i < values.size(); ++i) {
            quint32 crc = i;
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
            values[i] = crc;
        }
        return values;
    }();
    quint32 crc = 0xffffffffu;
    for (const unsigned char byte : data)
        crc = (crc >> 8) ^ table[(crc ^ byte) & 0xff];
    return ~crc;
}

// raw deflate from Qt's zlib: qCompress gives a 4-byte length, a 2-byte zlib header, the deflate data
// and a 4-byte Adler-32
QByteArray deflate(const QByteArray& data)
{
    if (data.isEmpty())
        return {};
    const QByteArray z = qCompress(data, 6);
    if (z.size() <= 10)
        return {};
    return z.mid(6, z.size() - 10);
}

struct Written {
    QByteArray name;
    quint16 method = 0;
    quint16 time = 0;
    quint16 date = 0;
    quint32 crc = 0;
    quint32 packed = 0;
    quint32 size = 0;
    quint32 offset = 0;
};

void dosTime(const QDateTime& when, quint16* time, quint16* date)
{
    QDateTime t = when.isValid() ? when.toLocalTime() : QDateTime::currentDateTime();
    if (t.date().year() < 1980)
        t = QDateTime(QDate(1980, 1, 1), QTime(0, 0));
    *time = quint16((t.time().hour() << 11) | (t.time().minute() << 5) | (t.time().second() / 2));
    *date = quint16(((t.date().year() - 1980) << 9) | (t.date().month() << 5) | t.date().day());
}

void header(QDataStream& out, const Written& w)
{
    out << quint16(20) << quint16(0x0800) << w.method << w.time << w.date << w.crc << w.packed << w.size << quint16(w.name.size())
        << quint16(0);
}

bool fail(QString* error, const QString& message)
{
    if (error)
        *error = message;
    return false;
}

}

QList<File> filesOf(const QString& dir, const QString& prefix)
{
    QList<File> out;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString rel = QDir(dir).relativeFilePath(it.filePath());
        out << File{prefix.isEmpty() ? rel : prefix + QLatin1Char('/') + rel, it.filePath()};
    }
    std::sort(out.begin(), out.end(), [](const File& a, const File& b) { return a.name < b.name; });
    return out;
}

QDateTime newestIn(const QString& dir)
{
    QDateTime newest;
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QDateTime t = it.fileInfo().lastModified();
        if (!newest.isValid() || t > newest)
            newest = t;
    }
    return newest;
}

bool write(const QString& zipPath, const QList<File>& files, QString* error)
{
    if (QFileInfo::exists(zipPath))
        return fail(error, XT("%1 is there already.").arg(QDir::toNativeSeparators(zipPath)));
    const QString part = zipPath + QStringLiteral(".part");
    QFile::remove(part);
    QDir().mkpath(QFileInfo(zipPath).absolutePath());
    QHash<QString, QByteArray> hashes; // name -> SHA-256 of the bytes written
    {
        QFile zip(part);
        if (!zip.open(QIODevice::WriteOnly))
            return fail(error, XT("Could not write %1.").arg(QDir::toNativeSeparators(zipPath)));
        QList<Written> written;
        for (const File& f : files) {
            QFile in(f.path);
            if (!in.open(QIODevice::ReadOnly)) {
                zip.close();
                QFile::remove(part);
                return fail(error, XT("Could not read %1.").arg(QDir::toNativeSeparators(f.path)));
            }
            const QByteArray data = in.readAll();
            in.close();
            Written w;
            w.name = f.name.toUtf8();
            w.size = quint32(data.size());
            w.crc = crc32(data);
            dosTime(QFileInfo(f.path).lastModified(), &w.time, &w.date);
            QByteArray body = deflate(data);
            if (!body.isEmpty() && body.size() < data.size()) {
                w.method = 8;
            } else {
                body = data;
                w.method = 0;
            }
            w.packed = quint32(body.size());
            w.offset = quint32(zip.pos());
            QByteArray head;
            QDataStream out(&head, QIODevice::WriteOnly);
            out.setByteOrder(QDataStream::LittleEndian);
            out << quint32(0x04034b50);
            header(out, w);
            if (zip.write(head + w.name) < 0 || zip.write(body) != body.size()) {
                zip.close();
                QFile::remove(part);
                return fail(error, XT("Could not write %1.").arg(QDir::toNativeSeparators(zipPath)));
            }
            hashes.insert(f.name, QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
            written << w;
        }
        const quint32 directory = quint32(zip.pos());
        QByteArray central;
        QDataStream out(&central, QIODevice::WriteOnly);
        out.setByteOrder(QDataStream::LittleEndian);
        for (const Written& w : std::as_const(written)) {
            out << quint32(0x02014b50) << quint16(20);
            header(out, w);
            out << quint16(0) << quint16(0) << quint16(0) << quint32(0) << w.offset;
            out.writeRawData(w.name.constData(), int(w.name.size()));
        }
        const quint32 directorySize = quint32(central.size()); // before the end record goes in
        out << quint32(0x06054b50) << quint16(0) << quint16(0) << quint16(written.size()) << quint16(written.size()) << directorySize
            << directory << quint16(0);
        if (zip.write(central) != central.size() || !zip.flush()) {
            zip.close();
            QFile::remove(part);
            return fail(error, XT("Could not write %1.").arg(QDir::toNativeSeparators(zipPath)));
        }
        zip.close();
    }
    // read back: every file out of the zip must have the SHA-256 of what was put in
    QTemporaryDir scratch;
    QString why;
    if (!scratch.isValid() || !SaveNativeZip::extract(part, scratch.path(), {}, &why)) {
        QFile::remove(part);
        return fail(error, XT("The copy %1 could not be read back: %2").arg(QDir::toNativeSeparators(zipPath), why));
    }
    for (auto it = hashes.cbegin(); it != hashes.cend(); ++it) {
        if (CopyVerify::sha256(QDir(scratch.path()).filePath(it.key())) != it.value()) {
            QFile::remove(part);
            return fail(error, XT("The copy %1 did not match its files; nothing was kept.").arg(QDir::toNativeSeparators(zipPath)));
        }
    }
    if (!QFile::rename(part, zipPath)) {
        QFile::remove(part);
        return fail(error, XT("Could not write %1.").arg(QDir::toNativeSeparators(zipPath)));
    }
    return true;
}

bool extract(const QString& zipPath, const QString& emptyDir, QString* error)
{
    QDir().mkpath(emptyDir);
    if (!QDir(emptyDir).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot))
        return fail(error, XT("%1 is not empty.").arg(QDir::toNativeSeparators(emptyDir)));
    return SaveNativeZip::extract(zipPath, emptyDir, {}, error);
}

QByteArray read(const QString& zipPath, const QString& name)
{
    QTemporaryDir scratch;
    if (!scratch.isValid() || !SaveNativeZip::extract(zipPath, scratch.path(), {}, nullptr))
        return {};
    QFile f(QDir(scratch.path()).filePath(name));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

}
