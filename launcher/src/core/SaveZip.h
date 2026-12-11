#pragma once

// XSEmu Reloaded: a folder of saves as one .zip, written with what the launcher already has (Qt's own
// deflate through qCompress, no other library) and read back with SaveNativeZip. A zip is written under
// <zip>.part, then read back into a scratch folder and every file's SHA-256 compared with its source's
// (CopyVerify::sha256); only then is it renamed to <zip>. The sources are only read.

#include <QDateTime>
#include <QList>
#include <QString>

namespace SaveZip {

struct File {
    QString name; // its name in the zip, with forward slashes: "saves/0009/scid/slot/0"
    QString path; // the file on disk
};

// Every file under dir (hidden ones too) as <prefix>/<relative path>.
QList<File> filesOf(const QString& dir, const QString& prefix);
// Writes the files to zipPath, which must not exist. False with *error, and nothing at zipPath.
bool write(const QString& zipPath, const QList<File>& files, QString* error);
// Extracts zipPath into emptyDir (made when missing; must be empty). False with *error.
bool extract(const QString& zipPath, const QString& emptyDir, QString* error);
// One entry's bytes; empty when it is not there or the zip cannot be read.
QByteArray read(const QString& zipPath, const QString& name);
// The newest modification time of the files under dir (invalid when it has none).
QDateTime newestIn(const QString& dir);

}
