#pragma once

// XSEmu Reloaded (2026-12-10): updates of the AlicuecanoV6 mod menu, apart from the launcher's.
//
// The mod menu has its own repository and releases (XSEMU_MODMENU_REPOSITORY, set in
// launcher/cmake/Repositorios.cmake). A release carries AlicuecanoV6-<version>.zip (the package: paquete.json
// at its root) and alicuecanov6-manifest.json:
//
//   {"esquema": 1, "nombre": "AlicuecanoV6", "version": "1.0.1", "zip": "AlicuecanoV6-1.0.1.zip",
//    "bytes": 123, "sha256": "<hex of the zip>"}
//
// Nothing is asked of GitHub unless the player asks (Settings > Updates); nothing is installed while a game
// or a warm-up runs. An update lands in <mods>/paquetes/AlicuecanoV6 (ModMenu::updatesDir()), outside the
// launcher's folder, so a launcher update never loses it and the launcher needs no rebuild; ModMenu::
// bundledDir() takes it while it is newer than the package the launcher carries. The install checks the
// zip's SHA-256, unpacks it beside the target, checks every file against paquete.json, then swaps it in,
// keeping the one it replaces as AlicuecanoV6.anterior (restorePrevious() brings it back); a failure at
// any step leaves the earlier package as it was.

#include "UpdateService.h"

#include <QObject>
#include <QString>

#include <atomic>
#include <functional>

class AppSettings;
class ProcessGate;
class QThread;

namespace ModMenuUpdate {

inline constexpr const char* kManifestAsset = "alicuecanov6-manifest.json";

// "owner/name": XSEMU_MODMENU_REPOSITORY from the environment (tests), else the one built in. A value
// that still starts with "OWNER/" is the placeholder of Repositorios.cmake and counts as none.
QString repository();
// https://api.github.com/repos/<repository>/releases?per_page=20; empty without a repository.
QString apiReleases();

// <0 when a is older than b, 0 the same, >0 newer. "1.2.3" style versions; the date-stamped versions of
// the packages before 1.0.0 ("2026.12.10.2149", first number 1000 or more) are older than any of them.
int compareVersions(const QString& a, const QString& b);

struct Offer {
    QString version;
    QString tag;
    QString zipName;
    QString zipUrl;
    QString sha256; // lowercase hex of the zip
    qint64 bytes = -1;
    QString notes;  // the release's body
    QString page;   // the release's page
    bool valid() const { return !version.isEmpty() && !zipUrl.isEmpty() && sha256.size() == 64; }
};

using Fetch = std::function<QByteArray(const QUrl&, QString* error, int timeoutMs)>;
// From GitHub's release list (a JSON array): the newest release, not a draft (a pre-release only when
// prereleases), whose manifest names a version newer than installed. *out stays invalid when there is
// none. False with *error when the list or a manifest cannot be read.
bool findOffer(const QByteArray& releases, const QString& installed, bool prereleases, const Fetch& fetch, Offer* out,
               QString* error);

using Unzip = std::function<bool(const QString& zip, const QString& dir, QString* error)>;
// Installs a downloaded zip into target (see the header comment). expectedVersion: the manifest's, which
// the package's paquete.json must name; empty skips that check. unzip: UpdateService::unzip by default.
bool installZip(const QString& zip, const QString& sha256, const QString& expectedVersion, const QString& target,
                QString* error, const Unzip& unzip = {});
// The package kept by the last install (target + ".anterior"), its version; empty when there is none.
QString previousVersion(const QString& target);
// Swaps target with the kept one, so the kept one is in use and the other becomes the kept one.
bool restorePrevious(const QString& target, QString* error);

}

// The check and install the Settings page asks for, off the UI thread.
class ModMenuUpdater : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Checking, Downloading, Applying, UpToDate, Available, Installed, Failed };
    struct Status {
        State state = State::Idle;
        QString message;
        QString installed;         // the version in use (ModMenu::bundledDir()); empty without a package
        QString previous;          // the version kept by the last update; empty when none
        ModMenuUpdate::Offer offer;
        qint64 done = -1;
        qint64 total = -1;
        bool busy() const { return state == State::Checking || state == State::Downloading || state == State::Applying; }
    };

    explicit ModMenuUpdater(AppSettings& settings, ProcessGate& gate, QObject* parent = nullptr);
    ~ModMenuUpdater() override;

    Status status() const { return m_status; }
    // Re-reads the installed and kept versions (no network).
    void refresh();
    // Why an install or a rollback cannot start now, or empty.
    bool canChange(QString* why = nullptr) const;
    void check();
    void install();
    void restorePrevious();
    // Tests: replace the transport and the unzip.
    void setTransport(UpdateService::Fetch fetch, UpdateService::Download download) { m_fetch = std::move(fetch); m_download = std::move(download); }
    void setUnzip(ModMenuUpdate::Unzip unzip) { m_unzip = std::move(unzip); }

signals:
    void changed();

private:
    void setState(State state, const QString& message);
    void post(std::function<void()> f);
    void start(std::function<void()> job);

    AppSettings& m_settings;
    ProcessGate& m_gate;
    Status m_status;
    UpdateService::Fetch m_fetch;
    UpdateService::Download m_download;
    ModMenuUpdate::Unzip m_unzip;
    QThread* m_thread = nullptr;
    std::atomic<bool> m_cancel{false};
};
