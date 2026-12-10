#include "core/CloudFolders.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

// "My Drive" in the languages Google Drive for desktop names it in
const QStringList& myDriveNames()
{
    static const QStringList names = {
        QStringLiteral("My Drive"),        QStringLiteral("Mi unidad"),     QStringLiteral("Meine Ablage"),
        QStringLiteral("Mon Drive"),       QStringLiteral("Il mio Drive"),  QStringLiteral("Meu Drive"),
        QStringLiteral("O meu disco"),     QStringLiteral("Mój dysk"),      QStringLiteral("Мой диск"),
        QStringLiteral("マイドライブ"),    QStringLiteral("내 드라이브"),   QStringLiteral("我的云端硬盘"),
        QStringLiteral("我的雲端硬碟"),    QStringLiteral("Mijn Drive"),    QStringLiteral("Min enhet"),
    };
    return names;
}

// beside "My Drive": the shared drives and the other computers, which are never the player's own
bool notMyDrive(const QString& name)
{
    static const QStringList others = {
        QStringLiteral("Shared drives"),    QStringLiteral("Unidades compartidas"), QStringLiteral("Geteilte Ablagen"),
        QStringLiteral("Drive partagés"),   QStringLiteral("Drives partagés"),      QStringLiteral("Drive condivisi"),
        QStringLiteral("Drives compartilhados"), QStringLiteral("Drives partilhados"), QStringLiteral("Dyski współdzielone"),
        QStringLiteral("Общие диски"),      QStringLiteral("共有ドライブ"),         QStringLiteral("공유 드라이브"),
        QStringLiteral("共享云端硬盘"),     QStringLiteral("共用雲端硬碟"),         QStringLiteral("Other computers"),
        QStringLiteral("Computers"),        QStringLiteral("Otros ordenadores"),    QStringLiteral("Ordenadores"),
        QStringLiteral("Weitere Computer"), QStringLiteral("Autres ordinateurs"),   QStringLiteral("Altri computer"),
        QStringLiteral("Outros computadores"), QStringLiteral("Inne komputery"),   QStringLiteral("Другие компьютеры"),
        QStringLiteral("その他のパソコン"), QStringLiteral("다른 컴퓨터"),          QStringLiteral("其他计算机"),
        QStringLiteral("其他電腦"),
    };
    return name.startsWith(QLatin1Char('.')) || name.startsWith(QLatin1Char('$')) || others.contains(name, Qt::CaseInsensitive)
           || name.compare(QLatin1String("System Volume Information"), Qt::CaseInsensitive) == 0;
}

void collect(const QJsonValue& v, QStringList& mirrors, QStringList& mounts)
{
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        for (auto it = o.begin(); it != o.end(); ++it) {
            if (it.value().isString() && !it.value().toString().isEmpty()) {
                if (it.key() == QLatin1String("mirror_path"))
                    mirrors << it.value().toString();
                else if (it.key() == QLatin1String("mount_point_path"))
                    mounts << it.value().toString();
            } else {
                collect(it.value(), mirrors, mounts);
            }
        }
    } else if (v.isArray()) {
        for (const QJsonValue& e : v.toArray())
            collect(e, mirrors, mounts);
    }
}

// a mount point names a drive letter ("G", "G:", "G:\") or a folder
QString mountRoot(const QString& mount)
{
    QString m = mount.trimmed();
    if (m.size() <= 3 && !m.isEmpty() && m.at(0).isLetter() && (m.size() == 1 || m.at(1) == QLatin1Char(':')))
        return m.left(1).toUpper() + QStringLiteral(":/");
    return m;
}

// a folder that is either My Drive itself (mirroring) or a volume holding it (streaming)
QString myDriveAt(const QString& path)
{
    if (path.isEmpty() || !QFileInfo(path).isDir())
        return {};
    const QString inside = CloudFolders::myDriveIn(path);
    return inside.isEmpty() ? QString() : inside;
}

} // namespace

QString CloudFolders::proposedIn(const QString& drive)
{
    return drive.isEmpty() ? QString() : QDir(drive).filePath(QStringLiteral("XSEmu Reloaded"));
}

QString CloudFolders::myDriveIn(const QString& volumeRoot)
{
    const QDir root(volumeRoot);
    if (volumeRoot.isEmpty() || !root.exists())
        return {};
    const QStringList folders = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QString& name : myDriveNames()) {
        for (const QString& f : folders) {
            if (f.compare(name, Qt::CaseInsensitive) == 0)
                return QDir::cleanPath(root.filePath(f));
        }
    }
    QString only;
    for (const QString& f : folders) {
        if (notMyDrive(f))
            continue;
        if (!only.isEmpty())
            return {}; // more than one could be it: none is offered
        only = f;
    }
    return only.isEmpty() ? QString() : QDir::cleanPath(root.filePath(only));
}

QStringList CloudFolders::preferencePaths(const QByteArray& json)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError)
        return {};
    QStringList mirrors;
    QStringList mounts;
    collect(doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object()), mirrors, mounts);
    QStringList out = mirrors;
    for (const QString& m : std::as_const(mounts))
        out << mountRoot(m);
    out.removeDuplicates();
    return out;
}

QString CloudFolders::googleDrive()
{
    if (qEnvironmentVariableIsSet("XSEMU_TEST_GOOGLE_DRIVE")) {
        const QString test = qEnvironmentVariable("XSEMU_TEST_GOOGLE_DRIVE");
        return myDriveAt(test);
    }
#ifdef Q_OS_WIN
    // streaming: a fixed drive labelled "Google Drive"; no disc, removable or network drive is asked
    const UINT oldMode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    const DWORD drives = GetLogicalDrives();
    QString found;
    for (int i = 2; i < 26 && found.isEmpty(); ++i) { // C: onwards
        if (!(drives & (1u << i)))
            continue;
        const wchar_t root[] = {wchar_t(L'A' + i), L':', L'\\', 0};
        if (GetDriveTypeW(root) != DRIVE_FIXED)
            continue;
        wchar_t label[MAX_PATH + 1] = {};
        if (!GetVolumeInformationW(root, label, MAX_PATH + 1, nullptr, nullptr, nullptr, nullptr, 0))
            continue;
        if (QString::fromWCharArray(label).compare(QLatin1String("Google Drive"), Qt::CaseInsensitive) == 0)
            found = myDriveAt(QString::fromWCharArray(root));
    }
    SetErrorMode(oldMode);
    if (!found.isEmpty())
        return found;

    // mirroring (and a streamed drive with another label): DriveFS's preferences
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Google\\DriveFS", 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return {};
    DWORD type = 0;
    DWORD bytes = 0;
    QByteArray json;
    if (RegQueryValueExW(key, L"PerAccountPreferences", nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS && type == REG_SZ
        && bytes > 0 && bytes < 1024 * 1024) {
        std::wstring text(bytes / sizeof(wchar_t) + 1, L'\0');
        DWORD got = bytes;
        if (RegQueryValueExW(key, L"PerAccountPreferences", nullptr, &type, reinterpret_cast<BYTE*>(text.data()), &got) == ERROR_SUCCESS)
            json = QString::fromWCharArray(text.c_str()).toUtf8();
    }
    RegCloseKey(key);
    for (const QString& path : preferencePaths(json)) {
        // a mirrored folder is My Drive itself; a mount point holds it
        if (QFileInfo(path).isDir() && path.size() > 3) {
            const QString inside = CloudFolders::myDriveIn(path);
            return inside.isEmpty() ? QDir::cleanPath(path) : inside;
        }
        const QString inside = myDriveAt(path);
        if (!inside.isEmpty())
            return inside;
    }
#endif
    return {};
}
