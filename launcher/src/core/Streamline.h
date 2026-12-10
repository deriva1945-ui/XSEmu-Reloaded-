#pragma once

#include "Runner.h"

#include <QCryptographicHash>
#include <QFile>
#include <QHash>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QVariantMap>

#include <functional>

class QNetworkAccessManager;

// XSEmu Reloaded: NVIDIA Streamline's runtime for larp. larp's packages lack it, and larp looks for
// sl.interposer.dll and its plugins in <its executable's folder>\streamline (or LARP_STREAMLINE_DIR, or
// \dlss); without them its Streamline frame generation (LARP_FG_BACKEND=streamline) and the MFG
// unlocker stay off. The catalog pins the SDK release (RunnerSpec::StreamlinePin): it is fetched only
// when the player says yes, on an NVIDIA card, for a choice that needs it; the zip must have the pinned
// size and SHA-256, only the production x64 DLLs named there and the licence are taken from it, and the
// zip is deleted afterwards. The folder follows the runner through its updates (carry).
namespace Streamline {

constexpr quint32 kNvidiaVendorId = 0x10DE;

// <the folder of executable>\streamline
QString folderFor(const QString& executable);
// The record of what is there, in the folder: the pinned version, the zip's SHA-256 and each file's.
QString recordPath(const QString& folder);
// Whether this game's choices need it: one of the settings at the value that needs it, or a switch on.
bool needed(const RunnerSpec& spec, const QHash<QString, bool>& choices, const QVariantMap& overrides);
// Whether the pinned version is in folder: every DLL, the licence and the record naming the pin.
bool installed(const RunnerSpec::StreamlinePin& pin, const QString& folder);
// Whether to offer it for this game: the runner pins it, the GPU is NVIDIA's, a choice needs it and the
// installed runner (executable, empty: not installed) lacks it.
bool shouldOffer(const RunnerSpec& spec, const QString& executable, quint32 gpuVendorId, const QHash<QString, bool>& choices,
                 const QVariantMap& overrides);

// Whether dll carries a valid Authenticode signature by NVIDIA (WinVerifyTrust, offline: no revocation
// fetch). Elsewhere than Windows: true, nothing to ask.
bool signedByNvidia(const QString& dll, QString* why = nullptr);
using SignatureCheck = std::function<bool(const QString& dll, QString* why)>;

// Takes pin.files from pin.zipDir of the zip (at its root or under its one top-level folder; nothing from
// any other folder, development or debug builds included) and pin.licenceFile, as LICENSE.txt, into
// folder, with the record. Built in <folder>.part and put in place only when every file is there and
// sl.interposer.dll passes check, replacing what was there. The zip is only read.
bool unpack(const QString& zip, const RunnerSpec::StreamlinePin& pin, const QString& folder, QString* error,
            const SignatureCheck& check = signedByNvidia);

// After an update, a rollback or a rebuild: copies the streamline folder beside the old executable to
// the new one when the new one has none, proven by SHA-256 (CopyVerify). True when there was nothing to
// carry or the copy matched.
bool carry(const QString& oldExecutable, const QString& newExecutable, QString* error = nullptr);

} // namespace Streamline

// One fetch of the pinned zip into downloadDir, checked, unpacked into folder and deleted.
class StreamlineInstall : public QObject {
    Q_OBJECT
public:
    StreamlineInstall(const RunnerSpec::StreamlinePin& pin, const QString& folder, const QString& downloadDir, QObject* parent = nullptr);
    ~StreamlineInstall() override;

    void setSignatureCheck(Streamline::SignatureCheck check) { m_check = std::move(check); }
    // The zip's path while it downloads and is unpacked (removed at the end, whatever happened).
    QString zipPath() const;
    void start();
    void cancel();
    bool running() const { return m_reply != nullptr; }

signals:
    void progress(qint64 done, qint64 total);
    void finished(bool ok, const QString& error);

private:
    void done(bool ok, const QString& error);

    RunnerSpec::StreamlinePin m_pin;
    QString m_folder;
    QString m_downloadDir;
    Streamline::SignatureCheck m_check = Streamline::signedByNvidia;
    QNetworkAccessManager* m_net = nullptr;
    QPointer<QNetworkReply> m_reply;
    QFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_bytes = 0;
    bool m_finished = false;
};
