#include "ModMenuUpdate.h"

#include "AppSettings.h"
#include "Language.h"
#include "ModMenu.h"
#include "Paths.h"
#include "ProcessGate.h"
#include "Release.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QThread>
#include <QUrl>

#include <algorithm>

namespace ModMenuUpdate {

namespace {

const QString kPrevious = QStringLiteral(".anterior");
const QString kStaging = QStringLiteral(".nuevo");
const QString kSwap = QStringLiteral(".cambio");

QList<int> numbersOf(const QString& v)
{
    QString text = v.trimmed();
    if (text.startsWith(QLatin1Char('v')) || text.startsWith(QLatin1Char('V')))
        text = text.mid(1);
    QList<int> out;
    for (const QString& part : text.section(QLatin1Char('-'), 0, 0).split(QLatin1Char('.'))) {
        bool ok = false;
        const int n = part.toInt(&ok);
        if (!ok)
            return {};
        out << n;
    }
    return out;
}

bool fail(QString* error, const QString& why)
{
    if (error)
        *error = why;
    return false;
}

QJsonObject jsonObject(QByteArray bytes)
{
    if (bytes.startsWith("\xEF\xBB\xBF"))
        bytes.remove(0, 3);
    const QJsonDocument doc = QJsonDocument::fromJson(bytes);
    return doc.isObject() ? doc.object() : QJsonObject{};
}

bool removeTree(const QString& dir)
{
    QDir d(dir);
    return !d.exists() || d.removeRecursively();
}

}

QString repository()
{
    QString repo = qEnvironmentVariable("XSEMU_MODMENU_REPOSITORY").trimmed();
#ifdef XSEMU_MODMENU_REPOSITORY
    if (repo.isEmpty())
        repo = QStringLiteral(XSEMU_MODMENU_REPOSITORY).trimmed();
#endif
    if (repo.startsWith(QLatin1String("OWNER/")) || repo.count(QLatin1Char('/')) != 1)
        return {};
    return repo;
}

QString apiReleases()
{
    const QString repo = repository();
    return repo.isEmpty() ? QString() : QStringLiteral("https://api.github.com/repos/%1/releases?per_page=20").arg(repo);
}

int compareVersions(const QString& a, const QString& b)
{
    const ReleaseVersion ra = ReleaseVersion::parse(a);
    const ReleaseVersion rb = ReleaseVersion::parse(b);
    if (ra.valid() && rb.valid())
        return compare(ra, rb);
    if (ra.valid() != rb.valid())
        return ra.valid() ? 1 : -1; // a numbered version is newer than a date-stamped one, or none
    const QList<int> na = numbersOf(a);
    const QList<int> nb = numbersOf(b);
    for (qsizetype i = 0; i < std::max(na.size(), nb.size()); ++i) {
        const int x = na.value(i, 0);
        const int y = nb.value(i, 0);
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

bool findOffer(const QByteArray& releases, const QString& installed, bool prereleases, const Fetch& fetch, Offer* out,
               QString* error)
{
    *out = Offer{};
    const QJsonDocument doc = QJsonDocument::fromJson(releases);
    if (!doc.isArray())
        return fail(error, XT("The release list is not what GitHub sends."));
    for (const QJsonValue& v : doc.array()) {
        const QJsonObject release = v.toObject();
        if (release.value(QLatin1String("draft")).toBool())
            continue;
        if (release.value(QLatin1String("prerelease")).toBool() && !prereleases)
            continue;
        const QString manifestUrl = releaseAssetUrl(release, QString::fromLatin1(kManifestAsset));
        if (manifestUrl.isEmpty())
            continue;
        QString why;
        const QJsonObject manifest = jsonObject(fetch(QUrl(manifestUrl), &why, 30000));
        if (!why.isEmpty())
            return fail(error, XT("Could not read %1: %2").arg(QString::fromLatin1(kManifestAsset), why));
        Offer o;
        o.version = manifest.value(QLatin1String("version")).toString().trimmed();
        o.zipName = manifest.value(QLatin1String("zip")).toString().trimmed();
        o.sha256 = manifest.value(QLatin1String("sha256")).toString().trimmed().toLower();
        o.bytes = manifest.value(QLatin1String("bytes")).toInteger(-1);
        o.zipUrl = o.zipName.isEmpty() || o.zipName.contains(QLatin1Char('/')) || o.zipName.contains(QLatin1Char('\\'))
                       ? QString()
                       : releaseAssetUrl(release, o.zipName);
        o.tag = release.value(QLatin1String("tag_name")).toString();
        o.notes = release.value(QLatin1String("body")).toString();
        o.page = release.value(QLatin1String("html_url")).toString();
        if (!o.valid() || manifest.value(QLatin1String("nombre")).toString() != QLatin1String("AlicuecanoV6"))
            continue;
        if (compareVersions(o.version, installed) <= 0)
            continue;
        if (!out->valid() || compareVersions(o.version, out->version) > 0)
            *out = o;
    }
    return true;
}

bool installZip(const QString& zip, const QString& sha256, const QString& expectedVersion, const QString& target,
                QString* error, const Unzip& unzip)
{
    if (fileSha256(zip) != sha256.toLower())
        return fail(error, XT("The downloaded mod menu does not match its SHA-256. Nothing was changed."));
    const QString staging = target + kStaging;
    if (!removeTree(staging) || !QDir().mkpath(staging))
        return fail(error, XT("Could not make %1.").arg(QDir::toNativeSeparators(staging)));
    QString why;
    const bool unpacked = unzip ? unzip(zip, staging, &why) : UpdateService::unzip(zip, staging, &why);
    ModMenu::Package package;
    if (!unpacked || !ModMenu::readPackage(staging, &package, &why) || !ModMenu::verifyPackage(package, &why)
        || (!expectedVersion.isEmpty() && package.version != expectedVersion)) {
        removeTree(staging);
        if (why.isEmpty())
            why = XT("The package names version %1, not %2.").arg(package.version, expectedVersion);
        return fail(error, XT("The mod menu's update is not usable (%1). Nothing was changed.").arg(why));
    }

    // swap: the one in use becomes the kept one, the new one goes in; a failure puts the earlier back
    const QString previous = target + kPrevious;
    const QString oldPrevious = previous + kSwap;
    const bool hadTarget = QFileInfo(target).isDir();
    removeTree(oldPrevious);
    if (hadTarget && QFileInfo::exists(previous) && !QDir().rename(previous, oldPrevious)) {
        removeTree(staging);
        return fail(error, XT("Could not move %1 aside.").arg(QDir::toNativeSeparators(previous)));
    }
    if (hadTarget && !QDir().rename(target, previous)) {
        QDir().rename(oldPrevious, previous);
        removeTree(staging);
        return fail(error, XT("The mod menu's folder is in use (%1). Close the game and try again.").arg(QDir::toNativeSeparators(target)));
    }
    QDir().mkpath(QFileInfo(target).absolutePath());
    if (!QDir().rename(staging, target)) {
        if (hadTarget)
            QDir().rename(previous, target);
        QDir().rename(oldPrevious, previous);
        removeTree(staging);
        return fail(error, XT("Could not put the mod menu's update in place. The earlier one stays."));
    }
    removeTree(oldPrevious);
    return true;
}

QString previousVersion(const QString& target)
{
    ModMenu::Package p;
    return ModMenu::readPackage(target + kPrevious, &p, nullptr) ? p.version : QString();
}

bool restorePrevious(const QString& target, QString* error)
{
    const QString previous = target + kPrevious;
    ModMenu::Package p;
    QString why;
    if (!ModMenu::readPackage(previous, &p, &why) || !ModMenu::verifyPackage(p, &why))
        return fail(error, XT("There is no earlier mod menu to go back to (%1).").arg(why));
    const QString swap = target + kSwap;
    removeTree(swap);
    const bool hadTarget = QFileInfo(target).isDir();
    if (hadTarget && !QDir().rename(target, swap))
        return fail(error, XT("The mod menu's folder is in use (%1). Close the game and try again.").arg(QDir::toNativeSeparators(target)));
    if (!QDir().rename(previous, target)) {
        if (hadTarget)
            QDir().rename(swap, target);
        return fail(error, XT("Could not put the earlier mod menu back."));
    }
    if (hadTarget)
        QDir().rename(swap, previous);
    return true;
}

}

ModMenuUpdater::ModMenuUpdater(AppSettings& settings, ProcessGate& gate, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_gate(gate)
    , m_fetch(&UpdateService::httpFetch)
    , m_download(&UpdateService::httpDownload)
{
    refresh();
}

ModMenuUpdater::~ModMenuUpdater()
{
    m_cancel.store(true);
    if (m_thread)
        m_thread->wait(10000);
}

void ModMenuUpdater::refresh()
{
    if (m_status.busy())
        return;
    ModMenu::Package p;
    m_status.installed = ModMenu::readPackage(ModMenu::bundledDir(), &p, nullptr) ? p.version : QString();
    m_status.previous = ModMenuUpdate::previousVersion(ModMenu::updatesDir());
}

bool ModMenuUpdater::canChange(QString* why) const
{
    const auto no = [why](const QString& reason) {
        if (why)
            *why = reason;
        return false;
    };
    if (why)
        why->clear();
    if (m_status.busy())
        return no(XT("An update is already running."));
    if (!m_gate.isFree())
        return no(XT("XSEmu is busy with %1. Stop it before updating.").arg(m_gate.ownerTitle().isEmpty() ? QStringLiteral("a game") : m_gate.ownerTitle()));
    if (const ProcessGate::External other = m_gate.external(); other.busy())
        return no(other.reason());
    return true;
}

void ModMenuUpdater::setState(State state, const QString& message)
{
    m_status.state = state;
    m_status.message = message;
    emit changed();
}

void ModMenuUpdater::post(std::function<void()> f)
{
    QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection);
}

void ModMenuUpdater::start(std::function<void()> job)
{
    if (m_thread) {
        m_thread->wait();
        m_thread = nullptr;
    }
    m_cancel.store(false);
    QThread* t = QThread::create(std::move(job));
    m_thread = t;
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    connect(t, &QThread::finished, this, [this, t] {
        if (m_thread == t)
            m_thread = nullptr;
    });
    t->start();
}

void ModMenuUpdater::check()
{
    if (m_status.busy())
        return;
    refresh();
    if (ModMenuUpdate::repository().isEmpty()) {
        setState(State::Idle, XT("This build has no repository for the mod menu's releases yet."));
        return;
    }
    setState(State::Checking, XT("Checking for updates..."));
    const QString installed = m_status.installed;
    const bool prereleases = m_settings.prereleaseUpdates();
    const UpdateService::Fetch fetch = m_fetch;
    start([this, installed, prereleases, fetch] {
        QString error;
        const QByteArray list = fetch(QUrl(ModMenuUpdate::apiReleases()), &error, 30000);
        ModMenuUpdate::Offer offer;
        if (error.isEmpty())
            ModMenuUpdate::findOffer(list, installed, prereleases, fetch, &offer, &error);
        post([this, offer, error] {
            m_status.offer = offer;
            if (!error.isEmpty())
                setState(State::Failed, XT("Could not read the mod menu's releases: %1").arg(error));
            else if (offer.valid())
                setState(State::Available, XT("AlicuecanoV6 %1 is available.").arg(offer.version));
            else
                setState(State::UpToDate, XT("The mod menu is up to date."));
        });
    });
}

void ModMenuUpdater::install()
{
    QString why;
    if (!canChange(&why) || !m_status.offer.valid()) {
        setState(State::Failed, why.isEmpty() ? XT("Check for an update first.") : why);
        return;
    }
    if (!m_gate.acquire(ProcessGate::Owner::Update, QStringLiteral("the mod menu update"), [this] { m_cancel.store(true); })) {
        setState(State::Failed, XT("Something else is running the emulator. An update needs the launcher idle."));
        return;
    }
    const ModMenuUpdate::Offer offer = m_status.offer;
    const QString target = ModMenu::updatesDir();
    const UpdateService::Download download = m_download;
    const ModMenuUpdate::Unzip unzip = m_unzip;
    setState(State::Downloading, XT("Downloading AlicuecanoV6 %1...").arg(offer.version));
    start([this, offer, target, download, unzip] {
        QDir().mkpath(QFileInfo(target).absolutePath());
        const QString zip = QDir(QFileInfo(target).absolutePath()).filePath(offer.zipName);
        QString error;
        const bool got = download(QUrl(offer.zipUrl), zip, [this](qint64 done, qint64 total) {
            post([this, done, total] {
                m_status.done = done;
                m_status.total = total;
                emit changed();
            });
            return !m_cancel.load();
        }, &error);
        bool ok = false;
        if (got) {
            post([this] { setState(State::Applying, XT("Checking and installing the mod menu...")); });
            ok = ModMenuUpdate::installZip(zip, offer.sha256, offer.version, target, &error, unzip);
        } else if (error.isEmpty()) {
            error = XT("The download stopped.");
        }
        QFile::remove(zip);
        post([this, ok, error, offer] {
            if (m_gate.owner() == ProcessGate::Owner::Update)
                m_gate.release(ProcessGate::Owner::Update);
            m_status.done = m_status.total = -1;
            m_status.state = State::Idle; // not busy, so refresh() reads the new versions
            refresh();
            if (ok) {
                m_status.offer = {};
                setState(State::Installed, XT("AlicuecanoV6 %1 is installed. It is used from the next Play.").arg(offer.version));
            } else {
                setState(State::Failed, error);
            }
        });
    });
}

void ModMenuUpdater::restorePrevious()
{
    QString why;
    if (!canChange(&why)) {
        setState(State::Failed, why);
        return;
    }
    const bool ok = ModMenuUpdate::restorePrevious(ModMenu::updatesDir(), &why);
    refresh();
    if (ok)
        setState(State::Installed, XT("AlicuecanoV6 %1 is back in use.").arg(m_status.installed));
    else
        setState(State::Failed, why);
}
