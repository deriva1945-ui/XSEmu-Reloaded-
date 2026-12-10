#include "core/Streamline.h"

#include "core/CopyVerify.h"
#include "core/Language.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

#include <limits>

#include <miniz.h>

#ifdef Q_OS_WIN
#include <windows.h>
#include <softpub.h>
#include <wincrypt.h>
#include <wintrust.h>
#endif

namespace {

constexpr qint64 kMaxFileBytes = qint64(128) * 1024 * 1024; // one DLL or the licence: far below this
const QString kLicence = QStringLiteral("LICENSE.txt");
const QString kInterposer = QStringLiteral("sl.interposer.dll");

size_t readZip(void* opaque, mz_uint64 offset, void* buffer, size_t size)
{
    auto* file = static_cast<QFile*>(opaque);
    if (offset > quint64(std::numeric_limits<qint64>::max()) || size > size_t(std::numeric_limits<qint64>::max()) || !file->seek(qint64(offset)))
        return 0;
    const qint64 count = file->read(static_cast<char*>(buffer), qint64(size));
    return count > 0 ? size_t(count) : 0;
}

size_t writeFile(void* opaque, mz_uint64, const void* buffer, size_t size)
{
    auto* file = static_cast<QFile*>(opaque);
    return file->write(static_cast<const char*>(buffer), qint64(size)) == qint64(size) ? size : 0;
}

QString sha256Of(const QString& path)
{
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !h.addData(&f))
        return {};
    return QString::fromLatin1(h.result().toHex());
}

bool fail(QString* error, const QString& why)
{
    if (error)
        *error = why;
    return false;
}

// "bin/x64/sl.common.dll" or "<one folder>/bin/x64/sl.common.dll", compared without case; nothing else
bool sameEntry(const QString& entry, const QString& wanted)
{
    if (entry.compare(wanted, Qt::CaseInsensitive) == 0)
        return true;
    const qsizetype slash = entry.indexOf(QLatin1Char('/'));
    return slash > 0 && entry.mid(slash + 1).compare(wanted, Qt::CaseInsensitive) == 0;
}

} // namespace

QString Streamline::folderFor(const QString& executable)
{
    if (executable.isEmpty())
        return {};
    return QDir(QFileInfo(executable).absolutePath()).filePath(QStringLiteral("streamline"));
}

QString Streamline::recordPath(const QString& folder)
{
    return QDir(folder).filePath(QStringLiteral("streamline.json"));
}

bool Streamline::needed(const RunnerSpec& spec, const QHash<QString, bool>& choices, const QVariantMap& overrides)
{
    const RunnerSpec::StreamlinePin& pin = spec.streamline;
    if (!pin.present())
        return false;
    for (const auto& [key, value] : pin.neededBySettings) {
        for (const RunnerSpec::Setting& s : spec.settings) {
            if (s.key == key && RunnerSpec::settingValue(s, overrides) == value)
                return true;
        }
    }
    for (const QString& key : pin.neededByOptions) {
        for (const RunnerSpec::Option& o : spec.options) {
            if (o.key == key && RunnerSpec::optionOn(o, choices))
                return true;
        }
    }
    return false;
}

bool Streamline::installed(const RunnerSpec::StreamlinePin& pin, const QString& folder)
{
    if (!pin.present() || folder.isEmpty())
        return false;
    QFile f(recordPath(folder));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject record = QJsonDocument::fromJson(f.readAll()).object();
    if (record.value(QStringLiteral("version")).toString() != pin.version || record.value(QStringLiteral("sha256")).toString() != pin.sha256)
        return false;
    const QDir dir(folder);
    for (const QString& file : pin.files) {
        if (QFileInfo(dir.filePath(file)).size() <= 0)
            return false;
    }
    return QFileInfo::exists(dir.filePath(kLicence));
}

bool Streamline::shouldOffer(const RunnerSpec& spec, const QString& executable, quint32 gpuVendorId, const QHash<QString, bool>& choices,
                             const QVariantMap& overrides)
{
    return spec.streamline.present() && gpuVendorId == kNvidiaVendorId && !executable.isEmpty() && needed(spec, choices, overrides)
        && !installed(spec.streamline, folderFor(executable));
}

bool Streamline::signedByNvidia(const QString& dll, QString* why)
{
#ifdef Q_OS_WIN
    const std::wstring path = QDir::toNativeSeparators(dll).toStdWString();
    WINTRUST_FILE_INFO file{};
    file.cbStruct = sizeof file;
    file.pcwszFilePath = path.c_str();
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    WINTRUST_DATA data{};
    data.cbStruct = sizeof data;
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL; // offline: nothing is fetched to check it
    const LONG result = WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
    bool ok = false;
    if (result == ERROR_SUCCESS) {
        CRYPT_PROVIDER_DATA* provider = WTHelperProvDataFromStateData(data.hWVTStateData);
        CRYPT_PROVIDER_SGNR* signer = provider ? WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0) : nullptr;
        CRYPT_PROVIDER_CERT* cert = signer ? WTHelperGetProvCertFromChain(signer, 0) : nullptr;
        QString name;
        if (cert && cert->pCert) {
            wchar_t buffer[256] = {};
            CertGetNameStringW(cert->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, buffer, 256);
            name = QString::fromWCharArray(buffer);
        }
        ok = name.startsWith(QLatin1String("NVIDIA"), Qt::CaseInsensitive);
        if (!ok && why)
            *why = XT("%1 is signed by %2, not by NVIDIA.").arg(QFileInfo(dll).fileName(), name.isEmpty() ? XT("someone unknown") : name);
    } else if (why) {
        *why = XT("%1 has no valid signature (0x%2).").arg(QFileInfo(dll).fileName()).arg(quint32(result), 8, 16, QLatin1Char('0'));
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
    return ok;
#else
    Q_UNUSED(dll)
    Q_UNUSED(why)
    return true;
#endif
}

bool Streamline::unpack(const QString& zipPath, const RunnerSpec::StreamlinePin& pin, const QString& folder, QString* error, const SignatureCheck& check)
{
    if (!pin.present() || folder.isEmpty())
        return fail(error, XT("Nothing to unpack."));
    QFile zipFile(zipPath);
    if (!zipFile.open(QIODevice::ReadOnly))
        return fail(error, XT("Could not read %1.").arg(QDir::toNativeSeparators(zipPath)));
    mz_zip_archive zip{};
    zip.m_pRead = readZip;
    zip.m_pIO_opaque = &zipFile;
    if (!mz_zip_reader_init(&zip, mz_uint64(zipFile.size()), 0))
        return fail(error, XT("The NVIDIA Streamline download is not a valid ZIP file."));
    struct Closer {
        mz_zip_archive* z;
        ~Closer() { mz_zip_reader_end(z); }
    } closer{&zip};

    // what each wanted file is called inside the zip
    const QString dirPrefix = QDir::cleanPath(pin.zipDir).replace(QLatin1Char('\\'), QLatin1Char('/')) + QLatin1Char('/');
    QList<QPair<QString, QString>> wanted; // path inside the zip -> name in the folder
    for (const QString& file : pin.files)
        wanted.append({dirPrefix + file, file});
    wanted.append({QDir::cleanPath(pin.licenceFile).replace(QLatin1Char('\\'), QLatin1Char('/')), kLicence});
    QHash<QString, mz_uint> found;
    QList<QPair<QString, QString>> licences;
    const mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip, i, &stat))
            return fail(error, XT("The NVIDIA Streamline download is damaged."));
        const QString name = QString::fromUtf8(stat.m_filename).replace(QLatin1Char('\\'), QLatin1Char('/'));
        for (const auto& [inZip, out] : std::as_const(wanted)) {
            if (!sameEntry(name, inZip))
                continue;
            if (found.contains(out))
                return fail(error, XT("The NVIDIA Streamline download holds %1 more than once.").arg(inZip));
            if (stat.m_is_directory || stat.m_is_encrypted || qint64(stat.m_uncomp_size) > kMaxFileBytes)
                return fail(error, XT("%1 in the NVIDIA Streamline download cannot be used.").arg(inZip));
            found.insert(out, i);
        }
        // NVIDIA's own licences for what is beside the DLLs (reflex.license.txt, nvngx_dlss.license.txt)
        // go with them too
        const qsizetype slash = name.indexOf(QLatin1Char('/'));
        for (const QString& path : {name, slash > 0 ? name.mid(slash + 1) : QString()}) {
            if (!path.startsWith(dirPrefix, Qt::CaseInsensitive))
                continue;
            const QString file = path.mid(dirPrefix.size());
            if (file.contains(QLatin1Char('/')) || !file.endsWith(QLatin1String(".license.txt"), Qt::CaseInsensitive) || found.contains(file)
                || stat.m_is_directory || stat.m_is_encrypted || qint64(stat.m_uncomp_size) > kMaxFileBytes)
                continue;
            found.insert(file, i);
            licences.append({name, file});
        }
    }
    for (const auto& [inZip, out] : std::as_const(wanted)) {
        if (!found.contains(out))
            return fail(error, XT("%1 is not in the NVIDIA Streamline download.").arg(inZip));
    }
    wanted += licences;

    const QString part = folder + QStringLiteral(".part");
    QDir(part).removeRecursively();
    if (!QDir().mkpath(part))
        return fail(error, XT("Could not make the folder for %1.").arg(QDir::toNativeSeparators(folder)));
    const auto abandon = [&](const QString& why) {
        QDir(part).removeRecursively();
        return fail(error, why);
    };
    QJsonObject files;
    for (const auto& [inZip, out] : std::as_const(wanted)) {
        const QString to = QDir(part).filePath(out);
        QFile f(to);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return abandon(XT("Could not write %1.").arg(QDir::toNativeSeparators(to)));
        const bool ok = mz_zip_reader_extract_to_callback(&zip, found.value(out), writeFile, &f, 0);
        f.close();
        if (!ok)
            return abandon(XT("%1 in the NVIDIA Streamline download could not be unpacked.").arg(inZip));
        files.insert(out, sha256Of(to));
    }
    if (check) {
        QString why;
        if (!check(QDir(part).filePath(kInterposer), &why))
            return abandon(why.isEmpty() ? XT("%1 is not signed by NVIDIA.").arg(kInterposer) : why);
    }
    const QJsonObject record{{QStringLiteral("version"), pin.version},
                             {QStringLiteral("sha256"), pin.sha256},
                             {QStringLiteral("source"), pin.url},
                             {QStringLiteral("licence"), pin.licence},
                             {QStringLiteral("files"), files}};
    QSaveFile r(recordPath(part));
    if (!r.open(QIODevice::WriteOnly) || r.write(QJsonDocument(record).toJson()) <= 0 || !r.commit())
        return abandon(XT("Could not write %1.").arg(QDir::toNativeSeparators(recordPath(folder))));
    // the old copy goes only once the new one is whole
    const QString previous = folder + QStringLiteral(".old");
    QDir(previous).removeRecursively();
    if (QFileInfo::exists(folder) && !QDir().rename(folder, previous))
        return abandon(XT("%1 is in use; close the game and try again.").arg(QDir::toNativeSeparators(folder)));
    if (!QDir().rename(part, folder)) {
        QDir().rename(previous, folder);
        return abandon(XT("Could not move %1 into place.").arg(QDir::toNativeSeparators(folder)));
    }
    QDir(previous).removeRecursively();
    return true;
}

bool Streamline::carry(const QString& oldExecutable, const QString& newExecutable, QString* error)
{
    const QString from = folderFor(oldExecutable);
    const QString to = folderFor(newExecutable);
    if (from.isEmpty() || to.isEmpty() || !QFileInfo(from).isDir() || QFileInfo::exists(to)
        || QFileInfo(from).canonicalFilePath() == QFileInfo(to).canonicalFilePath())
        return true;
    return CopyVerify::copyTree(from, to, {}, {}, nullptr, error);
}

StreamlineInstall::StreamlineInstall(const RunnerSpec::StreamlinePin& pin, const QString& folder, const QString& downloadDir, QObject* parent)
    : QObject(parent)
    , m_pin(pin)
    , m_folder(folder)
    , m_downloadDir(downloadDir)
{
}

StreamlineInstall::~StreamlineInstall()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
    }
    m_file.close();
    QFile::remove(zipPath());
}

QString StreamlineInstall::zipPath() const
{
    return QDir(m_downloadDir).filePath(QStringLiteral("streamline-%1.zip").arg(m_pin.version));
}

void StreamlineInstall::start()
{
    if (m_reply)
        return;
    m_finished = false;
    if (!m_pin.present())
        return done(false, XT("This runner does not use NVIDIA Streamline."));
    QDir().mkpath(m_downloadDir);
    m_file.setFileName(zipPath());
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return done(false, XT("Could not write %1.").arg(QDir::toNativeSeparators(zipPath())));
    m_hash.reset();
    m_bytes = 0;
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    QNetworkRequest req{QUrl(m_pin.url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("XSEmuReloaded"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(30000);
    m_reply = m_net->get(req);
    QNetworkReply* const reply = m_reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        if (reply != m_reply)
            return;
        const QByteArray bytes = reply->readAll();
        m_bytes += bytes.size();
        if (m_bytes > m_pin.size) { // more than the pinned zip: never the pinned one
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
            m_reply = nullptr;
            return done(false, XT("The NVIDIA Streamline download is larger than the pinned one, so it was not used."));
        }
        if (m_file.write(bytes) != bytes.size()) {
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
            m_reply = nullptr;
            return done(false, XT("Could not write %1.").arg(QDir::toNativeSeparators(zipPath())));
        }
        m_hash.addData(bytes);
        emit progress(m_bytes, m_pin.size);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (reply != m_reply)
            return;
        reply->deleteLater();
        m_reply = nullptr;
        if (reply->error() != QNetworkReply::NoError)
            return done(false, XT("NVIDIA Streamline could not be downloaded: %1").arg(reply->errorString()));
        const QByteArray rest = reply->readAll();
        m_bytes += rest.size();
        if (!rest.isEmpty() && (m_bytes > m_pin.size || m_file.write(rest) != rest.size()))
            return done(false, XT("The NVIDIA Streamline download is larger than the pinned one, so it was not used."));
        m_hash.addData(rest);
        m_file.close();
        if (m_bytes != m_pin.size || QString::fromLatin1(m_hash.result().toHex()) != m_pin.sha256)
            return done(false, XT("The NVIDIA Streamline download does not match the pinned SHA-256, so it was not used."));
        QString error;
        const bool ok = Streamline::unpack(zipPath(), m_pin, m_folder, &error, m_check);
        done(ok, error);
    });
}

void StreamlineInstall::cancel()
{
    if (!m_reply)
        return;
    m_reply->disconnect(this);
    m_reply->abort();
    m_reply->deleteLater();
    m_reply = nullptr;
    done(false, XT("Cancelled."));
}

void StreamlineInstall::done(bool ok, const QString& error)
{
    if (m_finished)
        return;
    m_finished = true;
    m_file.close();
    QFile::remove(zipPath()); // 263 MB: never left behind
    emit finished(ok, error);
}
