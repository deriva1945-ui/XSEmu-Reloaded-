#include "RunnerUpdate.h"

#include "Language.h"

#include "Paths.h"
#include "Release.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace {

// A check that hangs must not leave the page saying "Checking" forever.
constexpr int kTimeoutMs = 15000;
// XSEmu Reloaded: a list of versions is read page by page: the most a Gitea serves in one, and a stop
// for a forge whose pages never end.
constexpr int kListPage = 50;
constexpr int kListPages = 20;
// how many SHA256SUMS.txt are asked for at once: a forge refuses a burst
constexpr int kSumsAtOnce = 4;

QString hexDigest(const QJsonValue& value)
{
    static const QRegularExpression notHex(QStringLiteral("[^0-9a-f]"));
    QString s = value.toString().trimmed().toLower();
    if (s.startsWith(QLatin1String("sha256:")))
        s = s.mid(7);
    return s.size() == 64 && !s.contains(notHex) ? s : QString();
}

// The "owner/name" a REST path needs, from the repository a spec names on its forge. Empty for a
// source on no forge (a feed's local checkout): there is no API to ask about it.
QString repoPath(const RunnerSpec& spec)
{
    QString path = spec.repo.trimmed();
    if (path.startsWith(QLatin1String("https://github.com/"), Qt::CaseInsensitive))
        path = path.mid(19);
    else if (path.contains(QLatin1String("://")) || QDir::isAbsolutePath(path))
        return {};
    if (path.endsWith(QLatin1String(".git"), Qt::CaseInsensitive))
        path.chop(4);
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    return parts.size() == 2 ? parts.join(QLatin1Char('/')) : QString();
}

// A GET with the headers every request of a check carries.
QNetworkRequest requestFor(const QUrl& url, bool github)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("XSEmuReloaded/%1").arg(QStringLiteral(XSEMU_VERSION)));
    request.setRawHeader("Accept", github ? "application/vnd.github+json" : "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(kTimeoutMs);
    return request;
}

// One GET of the repository's REST API. GitHub and Gitea/Forgejo name the same resources under
// /repos/{owner}/{repo}/ and answer in the same shapes as far as a check reads them; they differ in
// where the API lives (RunnerUpdate::apiBase) and how a page size is asked for.
QNetworkRequest apiRequest(const RunnerSpec& spec, const QString& endpoint, int count, int page = 1)
{
    QUrl url = RunnerUpdate::apiBase(spec);
    QString path = url.path();
    if (path.endsWith(QLatin1Char('/')))
        path.chop(1);
    url.setPath(path + QStringLiteral("/repos/%1/%2").arg(repoPath(spec), endpoint));
    const bool github = spec.forge.isEmpty();
    if (count > 0) {
        QString query = (github ? QStringLiteral("per_page=%1") : QStringLiteral("limit=%1")).arg(count);
        if (!github && endpoint == QLatin1String("commits"))
            query += QStringLiteral("&stat=false&verification=false&files=false"); // the ids and dates only
        if (page > 1)
            query += QStringLiteral("&page=%1").arg(page);
        url.setQuery(query);
    }
    return requestFor(url, github);
}

// Why an API request was not answered, for the quiet error line.
QString refusal(const RunnerSpec& spec, int status, const QString& errorString)
{
    if (status == 403 || status == 429)
        return XT("%1's rate limit was reached").arg(spec.forgeName());
    if (status > 0)
        return XT("%1 answered %2").arg(spec.forgeName()).arg(status);
    return RunnerSpec::forPeople(errorString);
}

QString suffixOf(const QString& name)
{
    if (name.endsWith(QLatin1String(".tar.gz"), Qt::CaseInsensitive))
        return QStringLiteral(".tar.gz");
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    return dot > 0 ? name.mid(dot).toLower() : QString();
}

// The pinned asset's name as the release `tag` would name it: the pinned version (the tag less a
// leading v) moved to the new one, and each commit id in it (7 to 40 hex digits between separators)
// any commit id of the same length: VIctory-SandBar-0.3.0-e8d65e5a.zip -> VIctory-SandBar-0.4.0-<8 hex>.zip.
// scripts/pin_runners.py (asset_pattern) follows the same rule.
QRegularExpression assetShape(const QString& pinned, const QString& pinnedTag, const QString& tag)
{
    const auto plain = [](const QString& t) { return t.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? t.mid(1) : t; };
    static const QRegularExpression commit(QStringLiteral("(?<![0-9A-Za-z])[0-9a-f]{7,40}(?![0-9A-Za-z])"));
    const auto shape = [](const QString& part) {
        QString out;
        qsizetype last = 0;
        for (auto it = commit.globalMatch(part); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            out += QRegularExpression::escape(part.mid(last, m.capturedStart() - last)) + QStringLiteral("[0-9a-f]{%1}").arg(m.capturedLength());
            last = m.capturedEnd();
        }
        return out + QRegularExpression::escape(part.mid(last));
    };
    const QString version = plain(pinnedTag);
    const QStringList parts = version.isEmpty() ? QStringList{pinned} : pinned.split(version);
    QStringList shaped;
    for (const QString& part : parts)
        shaped << shape(part);
    return QRegularExpression(QRegularExpression::anchoredPattern(shaped.join(QRegularExpression::escape(plain(tag)))));
}

// XSEmu Reloaded: a copy that lost its file lists it with no bytes. One that links to the file
// elsewhere (Gitea and Forgejo: type "external") says 0 bytes too, and it does have it.
bool lostItsFile(const QJsonObject& asset)
{
    return asset.contains(QLatin1String("size")) && asset.value(QLatin1String("size")).toInteger(-1) == 0
        && asset.value(QLatin1String("type")).toString() != QLatin1String("external");
}

// The asset of a release that stands in for the pinned one: the same name, else the pinned name with
// its version replaced by the new tag, else the one name of the pinned name's shape (assetShape), else
// the one asset with the pinned asset's kind of file.
// The download address an answer names: https, or this machine (a file, or plain http to it: the
// tests' servers). Anything else leaves the release without an asset, so no update is offered from it.
QString downloadable(const QJsonValue& value)
{
    const QString text = value.toString();
    const QUrl url(text);
    if (url.isValid() && url.isLocalFile())
        return text;
    if (!url.isValid() || url.host().isEmpty())
        return {};
    if (url.scheme() == QLatin1String("https"))
        return text;
    const bool local = url.host() == QLatin1String("localhost") || QHostAddress(url.host()).isLoopback();
    return url.scheme() == QLatin1String("http") && local ? text : QString();
}

QJsonObject pickAsset(const QJsonArray& assets, const RunnerSpec& spec, const QString& tag)
{
    QList<QJsonObject> usable;
    for (const QJsonValue& value : assets) {
        const QJsonObject o = value.toObject();
        if (o.value(QLatin1String("name")).toString().isEmpty())
            continue;
        if (o.value(QLatin1String("state")).toString(QLatin1String("uploaded")) != QLatin1String("uploaded"))
            continue;
        if (lostItsFile(o))
            continue;
        usable << o;
    }
    const auto byName = [&usable](const QString& name) {
        for (const QJsonObject& o : usable) {
            if (o.value(QLatin1String("name")).toString() == name)
                return o;
        }
        return QJsonObject{};
    };
    if (const QJsonObject exact = byName(spec.assetName); !exact.isEmpty())
        return exact;
    if (!spec.releaseTag.isEmpty() && spec.assetName.contains(spec.releaseTag)) {
        QString expected = spec.assetName;
        expected.replace(spec.releaseTag, tag);
        if (const QJsonObject renamed = byName(expected); !renamed.isEmpty())
            return renamed;
    }
    // XSEmu Reloaded: builds that share one release tag each name their own zip (assetPattern): the one
    // uploaded asset whose whole name matches. None or several: the steps below decide.
    if (!spec.assetPattern.isEmpty()) {
        const QRegularExpression pattern(QRegularExpression::anchoredPattern(spec.assetPattern));
        if (pattern.isValid()) {
            QList<QJsonObject> matching;
            for (const QJsonObject& o : usable) {
                if (!downloadable(o.value(QLatin1String("browser_download_url"))).isEmpty() && pattern.match(o.value(QLatin1String("name")).toString()).hasMatch())
                    matching << o;
            }
            if (matching.size() == 1)
                return matching.first();
        }
    }
    // the version picker knows every name this build's zip has had: another build's is never taken for it
    if (!spec.history.assetPattern.isEmpty() && spec.assetPattern == spec.history.assetPattern)
        return {};
    if (!spec.assetName.isEmpty() && !spec.releaseTag.isEmpty()) {
        const QRegularExpression shape = assetShape(spec.assetName, spec.releaseTag, tag);
        QList<QJsonObject> shaped;
        for (const QJsonObject& o : usable) {
            if (shape.match(o.value(QLatin1String("name")).toString()).hasMatch())
                shaped << o;
        }
        if (shaped.size() == 1)
            return shaped.first();
    }
    const QString suffix = suffixOf(spec.assetName);
    if (!suffix.isEmpty()) {
        QList<QJsonObject> sameKind;
        for (const QJsonObject& o : usable) {
            if (o.value(QLatin1String("name")).toString().endsWith(suffix, Qt::CaseInsensitive))
                sameKind << o;
        }
        if (sameKind.size() == 1)
            return sameKind.first();
    }
    return {};
}

// XSEmu Reloaded: the address of the release's SHA256SUMS.txt (a Gitea or Forgejo release publishes
// no digests; its sums file lists them). Empty when it has none.
QString sumsUrlOf(const QJsonArray& assets)
{
    for (const QJsonValue& value : assets) {
        const QJsonObject o = value.toObject();
        const QString name = o.value(QLatin1String("name")).toString();
        if ((name == QLatin1String("SHA256SUMS.txt") || name == QLatin1String("sha256.txt"))
            && !lostItsFile(o)
            && o.value(QLatin1String("state")).toString(QLatin1String("uploaded")) == QLatin1String("uploaded"))
            return downloadable(o.value(QLatin1String("browser_download_url")));
    }
    return {};
}

// XSEmu Reloaded: the release's update archive for the full one it picked: the same name with FULL
// replaced by UPDATE (larp-v1.2.5-windows-FULL.zip -> larp-v1.2.5-windows-UPDATE.zip).
void pickUpdateAsset(const QJsonArray& assets, const QString& fullName, RunnerUpdate::Entry* entry)
{
    const bool haveSums = !entry->sumsUrl.isEmpty(); // its digest may come from the sums file later
    if (!fullName.contains(QLatin1String("FULL")))
        return;
    QString want = fullName;
    want.replace(QLatin1String("FULL"), QLatin1String("UPDATE"));
    for (const QJsonValue& value : assets) {
        const QJsonObject o = value.toObject();
        if (o.value(QLatin1String("name")).toString() != want || o.value(QLatin1String("state")).toString(QLatin1String("uploaded")) != QLatin1String("uploaded"))
            continue;
        entry->updateAssetName = want;
        entry->updateAssetUrl = downloadable(o.value(QLatin1String("browser_download_url")));
        entry->updateSha256 = hexDigest(o.value(QLatin1String("digest")));
        if (entry->updateAssetUrl.isEmpty() || (entry->updateSha256.isEmpty() && !haveSums)) {
            // an update archive is only taken when it can be checked
            entry->updateAssetName.clear();
            entry->updateAssetUrl.clear();
            entry->updateSha256.clear();
        }
        return;
    }
}

// Empty when the body is a release; else why it is not.
QString readRelease(const QByteArray& body, const RunnerSpec& spec, RunnerUpdate::Entry* entry)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return XT("%1's answer was not a release").arg(spec.forgeName());
    const QJsonObject release = doc.object();
    const QString tag = release.value(QLatin1String("tag_name")).toString().trimmed();
    if (tag.isEmpty())
        return XT("the release has no tag");
    entry->kind = RunnerUpdate::Kind::Release;
    entry->tag = tag;
    entry->prerelease = release.value(QLatin1String("prerelease")).toBool();
    entry->publishedAt = QDateTime::fromString(release.value(QLatin1String("published_at")).toString(), Qt::ISODate);
    entry->notes = release.value(QLatin1String("body")).toString();
    entry->pageUrl = release.value(QLatin1String("html_url")).toString();
    if (!spec.ownsTag(tag))
        return {}; // another build's release (XSEmu Reloaded: tagPattern)
    const QJsonObject asset = pickAsset(release.value(QLatin1String("assets")).toArray(), spec, tag);
    if (asset.isEmpty())
        return {}; // a release nothing here can take: version() stays empty and no update is offered
    entry->assetName = asset.value(QLatin1String("name")).toString();
    entry->assetUrl = downloadable(asset.value(QLatin1String("browser_download_url")));
    // Assets uploaded before GitHub published digests have none, and Gitea and Forgejo publish none:
    // the update is then unverified.
    entry->sha256 = hexDigest(asset.value(QLatin1String("digest")));
    entry->sumsUrl = sumsUrlOf(release.value(QLatin1String("assets")).toArray());
    pickUpdateAsset(release.value(QLatin1String("assets")).toArray(), entry->assetName, entry);
    return {};
}

bool readCommitObject(const QJsonObject& object, RunnerUpdate::Entry* entry)
{
    static const QRegularExpression notHex(QStringLiteral("[^0-9a-f]"));
    const QString sha = object.value(QLatin1String("sha")).toString().trimmed().toLower();
    if (sha.size() != 40 || sha.contains(notHex))
        return false;
    entry->kind = RunnerUpdate::Kind::Commit;
    entry->commit = sha;
    entry->publishedAt = QDateTime::fromString(object.value(QLatin1String("commit")).toObject()
                                                   .value(QLatin1String("committer")).toObject()
                                                   .value(QLatin1String("date")).toString(),
                                               Qt::ISODate);
    return true;
}

QString readCommit(const QByteArray& body, const RunnerSpec& spec, RunnerUpdate::Entry* entry)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isArray())
        return XT("%1's answer was not a list of commits").arg(spec.forgeName());
    entry->kind = RunnerUpdate::Kind::Commit;
    const QJsonArray commits = doc.array();
    if (commits.isEmpty())
        return {};
    if (!readCommitObject(commits.first().toObject(), entry))
        return XT("the newest commit has no id");
    return {};
}

QJsonObject entryToJson(const RunnerUpdate::Entry& entry)
{
    QJsonObject o{{QStringLiteral("kind"), entry.kind == RunnerUpdate::Kind::Release ? QStringLiteral("release") : QStringLiteral("commit")}};
    if (entry.kind == RunnerUpdate::Kind::Release) {
        o.insert(QStringLiteral("tag"), entry.tag);
        o.insert(QStringLiteral("asset"), entry.assetName);
        o.insert(QStringLiteral("url"), entry.assetUrl);
        o.insert(QStringLiteral("sha256"), entry.sha256);
        o.insert(QStringLiteral("prerelease"), entry.prerelease);
        if (!entry.notes.isEmpty())
            o.insert(QStringLiteral("notes"), entry.notes);
        if (!entry.pageUrl.isEmpty())
            o.insert(QStringLiteral("page"), entry.pageUrl);
        if (!entry.updateAssetName.isEmpty())
            o.insert(QStringLiteral("update"), QJsonObject{{QStringLiteral("asset"), entry.updateAssetName}, {QStringLiteral("url"), entry.updateAssetUrl}, {QStringLiteral("sha256"), entry.updateSha256}});
        if (!entry.sumsUrl.isEmpty())
            o.insert(QStringLiteral("sums"), entry.sumsUrl);
    } else {
        o.insert(QStringLiteral("commit"), entry.commit);
        o.insert(QStringLiteral("tag"), entry.tag);
    }
    if (entry.publishedAt.isValid())
        o.insert(QStringLiteral("publishedAt"), entry.publishedAt.toUTC().toString(Qt::ISODate));
    if (!entry.from.isEmpty())
        o.insert(QStringLiteral("from"), entry.from);
    if (entry.pinned)
        o.insert(QStringLiteral("pinned"), true);
    return o;
}

RunnerUpdate::Entry entryFromJson(const QJsonObject& o)
{
    RunnerUpdate::Entry entry;
    const QString kind = o.value(QLatin1String("kind")).toString();
    if (kind == QLatin1String("release")) {
        entry.kind = RunnerUpdate::Kind::Release;
        entry.tag = o.value(QLatin1String("tag")).toString();
        entry.assetName = o.value(QLatin1String("asset")).toString();
        entry.assetUrl = o.value(QLatin1String("url")).toString();
        entry.sha256 = o.value(QLatin1String("sha256")).toString();
        entry.prerelease = o.value(QLatin1String("prerelease")).toBool();
        entry.notes = o.value(QLatin1String("notes")).toString();
        entry.pageUrl = o.value(QLatin1String("page")).toString();
        const QJsonObject update = o.value(QLatin1String("update")).toObject();
        entry.updateAssetName = update.value(QLatin1String("asset")).toString();
        entry.updateAssetUrl = update.value(QLatin1String("url")).toString();
        entry.updateSha256 = update.value(QLatin1String("sha256")).toString();
        entry.sumsUrl = o.value(QLatin1String("sums")).toString();
        entry.pinned = o.value(QLatin1String("pinned")).toBool();
    } else if (kind == QLatin1String("commit")) {
        entry.kind = RunnerUpdate::Kind::Commit;
        entry.commit = o.value(QLatin1String("commit")).toString();
        entry.tag = o.value(QLatin1String("tag")).toString();
    }
    entry.publishedAt = QDateTime::fromString(o.value(QLatin1String("publishedAt")).toString(), Qt::ISODate);
    entry.from = RunnerSpec::forPeople(o.value(QLatin1String("from")).toString());
    return entry;
}

// A whole page of releases, in the order GitHub lists them (newest first). Releases whose asset this
// launcher cannot take are left out: there is nothing to install for them.
QList<RunnerUpdate::Entry> readReleaseList(const QByteArray& body, const RunnerSpec& spec, QString* why)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isArray()) {
        *why = XT("%1's answer was not a list of releases").arg(spec.forgeName());
        return {};
    }
    QList<RunnerUpdate::Entry> out;
    for (const QJsonValue& value : doc.array()) {
        const QJsonObject release = value.toObject();
        if (release.value(QLatin1String("draft")).toBool())
            continue;
        const QString tag = release.value(QLatin1String("tag_name")).toString().trimmed();
        if (tag.isEmpty() || !spec.ownsTag(tag))
            continue;
        const QJsonObject asset = pickAsset(release.value(QLatin1String("assets")).toArray(), spec, tag);
        if (asset.isEmpty())
            continue;
        RunnerUpdate::Entry entry;
        entry.kind = RunnerUpdate::Kind::Release;
        entry.tag = tag;
        entry.prerelease = release.value(QLatin1String("prerelease")).toBool();
        entry.publishedAt = QDateTime::fromString(release.value(QLatin1String("published_at")).toString(), Qt::ISODate);
        entry.assetName = asset.value(QLatin1String("name")).toString();
        entry.assetUrl = downloadable(asset.value(QLatin1String("browser_download_url")));
        entry.sha256 = hexDigest(asset.value(QLatin1String("digest")));
        entry.notes = release.value(QLatin1String("body")).toString();
        entry.pageUrl = release.value(QLatin1String("html_url")).toString();
        entry.sumsUrl = sumsUrlOf(release.value(QLatin1String("assets")).toArray());
        pickUpdateAsset(release.value(QLatin1String("assets")).toArray(), entry.assetName, &entry);
        if (!entry.version().isEmpty())
            out << entry;
    }
    return out;
}

// XSEmu Reloaded: the newest of this runner's own releases in a list (its tags, its kind of release),
// for a runner whose repository publishes other builds too. Nothing found leaves the entry empty.
QString readNewestOwnRelease(const QByteArray& body, const RunnerSpec& spec, RunnerUpdate::Entry* entry)
{
    QString why;
    const QList<RunnerUpdate::Entry> all = readReleaseList(body, spec, &why);
    if (!why.isEmpty())
        return why;
    const RunnerUpdate::Entry* best = nullptr;
    for (const RunnerUpdate::Entry& e : all) {
        if (e.prerelease && !spec.prereleaseVersions)
            continue;
        if (spec.requireSha256 && !e.verified() && e.sumsUrl.isEmpty())
            continue; // XSEmu Reloaded: never offered without a published SHA-256 (the sums file is read afterwards)
        if (!best || RunnerUpdate::isNewerTag(e.tag, best->tag))
            best = &e;
    }
    if (best)
        *entry = *best;
    else
        entry->kind = RunnerUpdate::Kind::Release;
    return {};
}

QList<RunnerUpdate::Entry> readTagList(const QByteArray& body, const RunnerSpec& spec, QString* why)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isArray()) {
        *why = XT("%1's answer was not a list of tags").arg(spec.forgeName());
        return {};
    }
    QList<RunnerUpdate::Entry> out;
    for (const QJsonValue& value : doc.array()) {
        const QJsonObject tag = value.toObject();
        const QString name = tag.value(QLatin1String("name")).toString().trimmed();
        RunnerUpdate::Entry entry;
        if (name.isEmpty() || !readCommitObject(tag.value(QLatin1String("commit")).toObject(), &entry))
            continue;
        entry.tag = name;
        out << entry;
    }
    return out;
}

QList<RunnerUpdate::Entry> readCommitList(const QByteArray& body, const RunnerSpec& spec, QString* why)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isArray()) {
        *why = XT("%1's answer was not a list of commits").arg(spec.forgeName());
        return {};
    }
    QList<RunnerUpdate::Entry> out;
    for (const QJsonValue& value : doc.array()) {
        RunnerUpdate::Entry entry;
        if (readCommitObject(value.toObject(), &entry))
            out << entry;
    }
    return out;
}

// What a mirror listed: its digest, its sums file and its update archive's digest are the mirror's own
// word, so only a version the runner list pins keeps one.
void fromMirror(RunnerUpdate::Entry* entry, const QString& label)
{
    entry->from = label;
    if (!entry->pinned)
        entry->sha256.clear();
    entry->sumsUrl.clear();
    entry->updateSha256.clear();
    entry->updateAssetName.clear();
    entry->updateAssetUrl.clear();
}

QList<qint64> numericParts(const QString& tag)
{
    QString text = tag.trimmed();
    if (text.startsWith(QLatin1Char('v')) || text.startsWith(QLatin1Char('V')))
        text.remove(0, 1);
    QList<qint64> parts;
    for (const QString& part : text.split(QRegularExpression(QStringLiteral("[^0-9]+")), Qt::SkipEmptyParts)) {
        bool ok = false;
        const qint64 n = part.toLongLong(&ok);
        if (!ok || parts.size() == 8)
            return {};
        parts << n;
    }
    return parts;
}

}

QHash<QString, QString> RunnerUpdate::parseSha256Sums(const QByteArray& text)
{
    static const QRegularExpression line(QStringLiteral("^([0-9A-Fa-f]{64})\\s+\\*?(.+?)\\s*$"));
    QHash<QString, QString> sums;
    for (const QString& raw : QString::fromUtf8(text).split(QLatin1Char('\n'))) {
        const QRegularExpressionMatch m = line.match(raw.trimmed());
        if (m.hasMatch())
            sums.insert(m.captured(2), m.captured(1).toLower());
    }
    return sums;
}

QString RunnerUpdate::Entry::version() const
{
    switch (kind) {
    case Kind::Release: return assetName.isEmpty() || assetUrl.isEmpty() ? QString() : tag;
    case Kind::Commit: return commit.isEmpty() ? QString() : QStringLiteral("commit ") + commit.left(7);
    case Kind::None: break;
    }
    return {};
}

bool RunnerUpdate::Entry::verified() const
{
    if (kind == Kind::Commit)
        return commit.size() == 40 && from.isEmpty(); // a mirror could list a commit its source never had
    // XSEmu Reloaded: a digest a mirror published is the mirror's word, never the project's
    // (one the runner list pins is the list's, not the mirror's)
    return kind == Kind::Release && sha256.size() == 64 && (from.isEmpty() || pinned);
}

bool RunnerUpdate::Entry::isNewerThan(const QString& installed) const
{
    const QString current = installed.trimmed();
    if (version().isEmpty() || current.isEmpty())
        return false;
    if (kind == Kind::Commit)
        return !commit.startsWith(current, Qt::CaseInsensitive) && !current.startsWith(commit, Qt::CaseInsensitive);
    return isNewerTag(tag, current);
}

RunnerUpdate::RunnerUpdate(QObject* parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
{
    load();
}

QUrl RunnerUpdate::apiBase(const RunnerSpec& spec)
{
    if (!spec.forge.isEmpty()) {
        QString forge = spec.forge.trimmed();
        while (forge.endsWith(QLatin1Char('/')))
            forge.chop(1);
        return QUrl(forge + QStringLiteral("/api/v1"));
    }
    QString base = qEnvironmentVariable("XSEMU_GITHUB_API").trimmed();
    if (base.isEmpty())
        base = QStringLiteral("https://api.github.com");
    return QUrl(base);
}

bool RunnerUpdate::canAsk(const RunnerSpec& spec) { return !repoPath(spec).isEmpty(); }

bool RunnerUpdate::isNewerTag(const QString& candidate, const QString& installed)
{
    const QString a = candidate.trimmed();
    const QString b = installed.trimmed();
    if (a.isEmpty() || b.isEmpty())
        return false;
    // XSEmu Reloaded: a two-part tag (v1.4-rc.1, v1.4) is read as v1.4.0; the launcher's own version
    // rule (Release.cpp) stays as it was.
    static const QRegularExpression twoParts(QStringLiteral(R"(\A([vV]?[0-9]+\.[0-9]+)(?=\z|-))"));
    const QString fa = QString(a).replace(twoParts, QStringLiteral("\\1.0"));
    const QString fb = QString(b).replace(twoParts, QStringLiteral("\\1.0"));
    const ReleaseVersion va = ReleaseVersion::parse(fa);
    const ReleaseVersion vb = ReleaseVersion::parse(fb);
    if (va.valid() && vb.valid())
        return newerThan(fa, fb);
    const QList<qint64> pa = numericParts(a);
    const QList<qint64> pb = numericParts(b);
    if (pa.isEmpty() || pb.isEmpty())
        return false;
    for (int i = 0; i < qMin(pa.size(), pb.size()); ++i) {
        if (pa[i] != pb[i])
            return pa[i] > pb[i];
    }
    return pa.size() > pb.size();
}

QString RunnerUpdate::cachePath() const { return QDir(Paths::launcherDataDir()).filePath(QStringLiteral("runner-updates.json")); }

void RunnerUpdate::load()
{
    m_entries.clear();
    m_entryAt.clear();
    m_checkedAt = {};
    m_quietError.clear();
    m_simulated = false;
    QFile f(cachePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    m_checkedAt = QDateTime::fromString(root.value(QLatin1String("checkedAt")).toString(), Qt::ISODate);
    m_versions.clear();
    m_versionsAt.clear();
    m_versionsError.clear();
    const QJsonObject runners = root.value(QLatin1String("runners")).toObject();
    for (auto it = runners.begin(); it != runners.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        const Entry entry = entryFromJson(o);
        if (!entry.version().isEmpty())
            m_entries.insert(it.key(), entry);
        if (o.contains(QLatin1String("checkedAt"))) {
            const QDateTime at = QDateTime::fromString(o.value(QLatin1String("checkedAt")).toString(), Qt::ISODate);
            if (at.isValid())
                m_entryAt.insert(it.key(), at);
        }
        const QJsonArray versions = o.value(QLatin1String("versions")).toArray();
        if (!versions.isEmpty() || o.contains(QLatin1String("versionsAt"))) {
            QList<Entry> list;
            for (const QJsonValue& v : versions) {
                const Entry listed = entryFromJson(v.toObject());
                if (!listed.version().isEmpty())
                    list << listed;
            }
            m_versions.insert(it.key(), list);
            m_versionsAt.insert(it.key(), QDateTime::fromString(o.value(QLatin1String("versionsAt")).toString(), Qt::ISODate));
        }
    }
}

bool RunnerUpdate::check(const QList<const RunnerSpec*>& runners, bool partial)
{
    if (m_outstanding > 0)
        return false;
    QList<const RunnerSpec*> todo;
    QStringList seen;
    for (const RunnerSpec* runner : runners) {
        if (!runner || runner->shipsWithLauncher() || seen.contains(runner->id) || repoPath(*runner).isEmpty() || runner->retired())
            continue;
        if (runner->install != RunnerSpec::Install::ReleaseAsset && runner->install != RunnerSpec::Install::BuildFromSource)
            continue;
        seen << runner->id;
        todo << runner;
    }
    if (todo.isEmpty())
        return false;
    if (m_simulated) {
        // a real pass replaces invented screenshot results rather than mixing with them
        m_entries.clear();
        m_entryAt.clear();
        m_checkedAt = {};
        m_simulated = false;
    }
    m_partialPass = partial;
    m_passIds = seen;
    m_anyFailed = false;
    m_firstError.clear();
    m_quietError.clear();
    for (const RunnerSpec* runner : std::as_const(todo))
        ask(Pending{runner->id, runner->forChannel(m_channels.value(runner->id))});
    emit changed(); // after the requests are counted, so the page shows it is asking from the first moment
    return true;
}

void RunnerUpdate::ask(const Pending& pending)
{
    const RunnerSpec at = pending.spec.homes().at(pending.home);
    // XSEmu Reloaded: a runner that shares its repository with other builds reads the release list and
    // keeps its own tags (RunnerSpec::tagPattern); releases/latest would name another build's release.
    const bool listed = at.install == RunnerSpec::Install::ReleaseAsset && !at.tagPattern.isEmpty();
    const QNetworkRequest request = listed ? apiRequest(at, QStringLiteral("releases"), 30)
                                    : at.install == RunnerSpec::Install::ReleaseAsset ? apiRequest(at, QStringLiteral("releases/latest"), 0)
                                                                                      : apiRequest(at, QStringLiteral("commits"), 1);
    QNetworkReply* reply = m_net->get(request);
    ++m_outstanding;
    connect(reply, &QNetworkReply::finished, this, [this, reply, pending] { answer(reply, pending); });
}

bool RunnerUpdate::askNext(Pending pending)
{
    // A copy lags its source, so its newest commit may be older than the pin: commits are only taken
    // from the runner's own home.
    if (pending.spec.install != RunnerSpec::Install::ReleaseAsset)
        return false;
    const QList<RunnerSpec> homes = pending.spec.homes();
    while (++pending.home < homes.size()) {
        if (!repoPath(homes.at(pending.home)).isEmpty()) {
            ask(pending);
            return true;
        }
    }
    return false;
}

void RunnerUpdate::answer(QNetworkReply* reply, Pending pending)
{
    reply->deleteLater();
    --m_outstanding;
    const RunnerSpec at = pending.spec.homes().at(pending.home);
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    const bool answered = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
    Entry entry;
    QString why;
    if (answered && at.install == RunnerSpec::Install::ReleaseAsset && !at.tagPattern.isEmpty())
        why = readNewestOwnRelease(body, at, &entry);
    else if (answered)
        why = at.install == RunnerSpec::Install::ReleaseAsset ? readRelease(body, at, &entry) : readCommit(body, at, &entry);
    else if (status != 404)
        why = refusal(at, status, reply->errorString());
    // a copy with nothing to install says nothing about the home that failed before it
    if (answered && why.isEmpty() && entry.version().isEmpty() && pending.home > 0 && !pending.firstError.isEmpty())
        why = XT("%1 has no release this launcher can install").arg(at.sourceLabel());
    if (answered && why.isEmpty()) {
        if (pending.home > 0) {
            // A mirror's digest is the mirror's word, not the project's: what it offers is unverified.
            entry.from = at.sourceLabel();
            entry.sha256.clear();
            entry.sumsUrl.clear(); // its sums file is the mirror's word too
            if (entry.updateSha256.isEmpty()) {
                entry.updateAssetName.clear();
                entry.updateAssetUrl.clear();
            }
        } else if (!entry.version().isEmpty() && !entry.sumsUrl.isEmpty()
                   && (entry.sha256.isEmpty() || (!entry.updateAssetName.isEmpty() && entry.updateSha256.isEmpty()))) {
            // XSEmu Reloaded: the forge publishes its digests in the release's SHA256SUMS.txt; the
            // entry is stored when that answers.
            askSums(pending, entry);
            emit changed();
            return;
        }
        if (entry.version().isEmpty())
            m_entries.remove(pending.id);
        else
            m_entries.insert(pending.id, entry);
    } else {
        // A home that failed (a network error, a timeout, any HTTP error, an answer that is not a
        // release) hands the question to the next one; 404 everywhere is "no releases", not a failure.
        if (!why.isEmpty()) {
            pending.allNotFound = false;
            if (pending.firstError.isEmpty())
                pending.firstError = why;
        }
        if (askNext(pending)) {
            emit changed();
            return;
        }
        if (pending.allNotFound) {
            m_entries.remove(pending.id);
        } else {
            m_anyFailed = true;
            if (m_firstError.isEmpty())
                m_firstError = pending.firstError;
        }
    }
    if (m_outstanding == 0)
        finishPass();
    else
        emit changed();
}

void RunnerUpdate::askSums(const Pending& pending, const Entry& entry)
{
    const RunnerSpec at = pending.spec.homes().at(pending.home);
    QNetworkReply* reply = m_net->get(requestFor(QUrl(entry.sumsUrl), at.forge.isEmpty()));
    ++m_outstanding;
    connect(reply, &QNetworkReply::finished, this, [this, reply, pending, entry] { answerSums(reply, pending, entry); });
}

void RunnerUpdate::answerSums(QNetworkReply* reply, const Pending& pending, Entry entry)
{
    reply->deleteLater();
    --m_outstanding;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    const RunnerSpec at = pending.spec.homes().at(pending.home);
    const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
    if (!ok && status != 404) {
        // a timeout, a network error or a refusal says nothing about the zip: like any failing home,
        // keep the previous answer and say so quietly
        m_anyFailed = true;
        if (m_firstError.isEmpty())
            m_firstError = refusal(at, status, reply->errorString());
        if (m_outstanding == 0)
            finishPass();
        else
            emit changed();
        return;
    }
    if (ok) {
        const QHash<QString, QString> sums = parseSha256Sums(body);
        if (entry.sha256.isEmpty())
            entry.sha256 = sums.value(entry.assetName);
        if (!entry.updateAssetName.isEmpty() && entry.updateSha256.isEmpty())
            entry.updateSha256 = sums.value(entry.updateAssetName);
    }
    if (!entry.updateAssetName.isEmpty() && entry.updateSha256.isEmpty()) {
        // an update archive is only taken when it can be checked
        entry.updateAssetName.clear();
        entry.updateAssetUrl.clear();
    }
    if (at.requireSha256 && !entry.verified())
        m_entries.remove(pending.id); // a 404 or not listed or not downloadable: never offered
    else
        m_entries.insert(pending.id, entry);
    if (m_outstanding == 0)
        finishPass();
    else
        emit changed();
}

bool RunnerUpdate::fetchVersions(const RunnerSpec& spec)
{
    // a runner the user added only ever installs the commit they imported: there is no version to pick
    if (spec.custom || m_simulated || m_fetches.contains(spec.id))
        return false;
    if (repoPath(spec).isEmpty())
        return false;
    ListFetch fetch;
    fetch.spec = spec.forHistory();
    m_fetches.insert(spec.id, fetch);
    m_versionsError.remove(spec.id);
    askLists(spec.id);
    emit versionsChanged(spec.id); // the dialog says it is asking
    return true;
}

void RunnerUpdate::askLists(const QString& id)
{
    ListFetch& fetch = m_fetches[id];
    const RunnerSpec at = fetch.spec.homes().at(fetch.home);
    fetch.failed = false;
    fetch.error.clear();
    fetch.releases.clear();
    fetch.tags.clear();
    fetch.commits.clear();
    if (at.install == RunnerSpec::Install::ReleaseAsset) {
        fetch.outstanding = 1;
        askList(at, id, ListKind::Releases);
    } else {
        fetch.outstanding = 2;
        askList(at, id, ListKind::Tags);
        askList(at, id, ListKind::Commits);
    }
}

void RunnerUpdate::askList(const RunnerSpec& at, const QString& id, ListKind kind, int page)
{
    const QString endpoint = kind == ListKind::Releases ? QStringLiteral("releases")
                             : kind == ListKind::Tags   ? QStringLiteral("tags")
                                                        : QStringLiteral("commits");
    const QNetworkRequest request = apiRequest(at, endpoint, kListPage, page);
    QNetworkReply* reply = m_net->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, kind, page] { answerList(reply, id, kind, page); });
}

void RunnerUpdate::answerList(QNetworkReply* reply, const QString& id, ListKind kind, int page)
{
    reply->deleteLater();
    auto it = m_fetches.find(id);
    if (it == m_fetches.end())
        return;
    const RunnerSpec at = it->spec.homes().at(it->home);
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (reply->error() != QNetworkReply::NoError || status < 200 || status >= 300) {
        it->failed = true;
        if (it->error.isEmpty())
            it->error = status == 404 ? XT("the repository was not found") : refusal(at, status, reply->errorString());
    } else {
        QString why;
        QList<Entry> parsed;
        if (kind == ListKind::Releases)
            parsed = readReleaseList(body, at, &why);
        else if (kind == ListKind::Tags)
            parsed = readTagList(body, at, &why);
        else
            parsed = readCommitList(body, at, &why);
        if (!why.isEmpty()) {
            it->failed = true;
            if (it->error.isEmpty())
                it->error = why;
        } else {
            (kind == ListKind::Releases ? it->releases : kind == ListKind::Tags ? it->tags : it->commits) += parsed;
            // XSEmu Reloaded: every version, so every page; a build's commits stay the recent ones
            const QByteArray link = reply->rawHeader("Link");
            const bool more = link.isEmpty() ? QJsonDocument::fromJson(body).array().size() >= kListPage : link.contains("rel=\"next\"");
            if (more && kind != ListKind::Commits && page < kListPages) {
                askList(at, id, kind, page + 1);
                return;
            }
        }
    }
    --it->outstanding;
    if (it->outstanding == 0)
        finishList(id);
    else
        emit versionsChanged(id);
}

bool RunnerUpdate::askListSums(const QString& id)
{
    ListFetch& fetch = m_fetches[id];
    fetch.sumsAsked = true;
    // a mirror's sums file is the mirror's word, not the project's: only the runner's own home is asked
    if (fetch.home != 0 || fetch.failed || fetch.spec.install != RunnerSpec::Install::ReleaseAsset)
        return false;
    const QList<Entry> before = m_versions.value(id);
    for (int i = 0; i < fetch.releases.size(); ++i) {
        Entry& entry = fetch.releases[i];
        const auto lacks = [&entry] { return entry.sha256.isEmpty() || (!entry.updateAssetName.isEmpty() && entry.updateSha256.isEmpty()); };
        if (entry.sumsUrl.isEmpty() || entry.pinned || !lacks())
            continue;
        // what the same file said last time is not asked for again
        for (const Entry& old : before) {
            if (old.sumsUrl != entry.sumsUrl || old.assetName != entry.assetName || !old.verified() || old.publishedAt != entry.publishedAt)
                continue;
            entry.sha256 = old.sha256;
            if (old.updateAssetName == entry.updateAssetName)
                entry.updateSha256 = old.updateSha256;
        }
        if (lacks())
            fetch.sumsTodo << i;
    }
    for (int i = 0; i < kSumsAtOnce; ++i)
        askNextSums(id);
    return fetch.outstanding > 0;
}

void RunnerUpdate::askNextSums(const QString& id)
{
    ListFetch& fetch = m_fetches[id];
    if (fetch.sumsTodo.isEmpty())
        return;
    const int i = fetch.sumsTodo.takeFirst();
    QNetworkReply* reply = m_net->get(requestFor(QUrl(fetch.releases.at(i).sumsUrl), fetch.spec.homes().at(fetch.home).forge.isEmpty()));
    ++fetch.outstanding;
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, i] { answerListSums(reply, id, i); });
}

void RunnerUpdate::answerListSums(QNetworkReply* reply, const QString& id, int index)
{
    reply->deleteLater();
    auto it = m_fetches.find(id);
    if (it == m_fetches.end())
        return;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (index >= 0 && index < it->releases.size()) {
        Entry& entry = it->releases[index];
        // a 404, a refusal or a sums file that does not list the zip leaves the version unverified
        if (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300) {
            const QHash<QString, QString> sums = parseSha256Sums(body);
            if (entry.sha256.isEmpty())
                entry.sha256 = sums.value(entry.assetName);
            if (!entry.updateAssetName.isEmpty() && entry.updateSha256.isEmpty())
                entry.updateSha256 = sums.value(entry.updateAssetName);
        }
        if (!entry.updateAssetName.isEmpty() && entry.updateSha256.isEmpty()) {
            // an update archive is only taken when it can be checked
            entry.updateAssetName.clear();
            entry.updateAssetUrl.clear();
        }
    }
    --it->outstanding;
    askNextSums(id);
    if (it->outstanding == 0)
        finishList(id);
    else
        emit versionsChanged(id);
}

void RunnerUpdate::finishList(const QString& id)
{
    // XSEmu Reloaded: a version the runner list pins is known, whoever serves it
    for (Entry& entry : m_fetches[id].releases) {
        static const QRegularExpression early(QStringLiteral("-(rc|pre|beta|alpha|test)"), QRegularExpression::CaseInsensitiveOption);
        entry.prerelease = entry.prerelease || early.match(entry.tag).hasMatch();
        if (const QString known = m_fetches[id].spec.history.assetSha256.value(entry.tag); !known.isEmpty()) {
            entry.sha256 = known;
            entry.pinned = true;
        }
    }
    if (!m_fetches[id].sumsAsked && askListSums(id)) {
        emit versionsChanged(id);
        return;
    }
    ListFetch& asking = m_fetches[id];
    const bool empty = !asking.failed && asking.spec.install == RunnerSpec::Install::ReleaseAsset && asking.releases.isEmpty();
    asking.answeredEmpty = asking.answeredEmpty || empty;
    const bool join = !asking.spec.history.assetSha256.isEmpty();
    if (join && !asking.failed) {
        // the first home that lists a version is the one it comes from
        asking.answered = true;
        for (Entry entry : std::as_const(asking.releases)) {
            if (asking.home > 0)
                fromMirror(&entry, asking.spec.homes().at(asking.home).sourceLabel());
            const auto same = std::find_if(asking.joined.begin(), asking.joined.end(), [&entry](const Entry& e) { return e.tag == entry.tag; });
            if (same == asking.joined.end())
                asking.joined << entry;
            else if (same->publishedAt.date().year() <= 1970) // a copy that lost the date
                same->publishedAt = entry.publishedAt;
        }
    }
    if (asking.failed || empty || join) {
        // the next home with a repository on a forge is asked for the whole list again, and so is it
        // when this one has no releases (a new home before its first release, as the update check's 404)
        if (asking.firstError.isEmpty())
            asking.firstError = asking.error;
        const QList<RunnerSpec> homes = asking.spec.homes();
        for (int next = asking.home + 1; next < homes.size(); ++next) {
            if (!repoPath(homes.at(next)).isEmpty()) {
                asking.home = next;
                askLists(id);
                emit versionsChanged(id);
                return;
            }
        }
    }
    ListFetch fetch = m_fetches.take(id);
    if (join && fetch.answered) {
        fetch.failed = false;
        fetch.home = 0; // each entry already says where it was found
        fetch.releases = fetch.joined;
        std::stable_sort(fetch.releases.begin(), fetch.releases.end(), [](const Entry& a, const Entry& b) { return isNewerTag(a.tag, b.tag); });
    }
    if (fetch.failed && fetch.answeredEmpty) {
        fetch.failed = false;
        fetch.releases.clear();
    }
    if (fetch.failed) {
        const QString why = fetch.firstError.isEmpty() ? fetch.error : fetch.firstError;
        m_versionsError.insert(id, why.isEmpty() ? XT("the list could not be fetched") : why);
        emit versionsChanged(id);
        return;
    }
    if (fetch.home > 0) {
        const QString from = fetch.spec.homes().at(fetch.home).sourceLabel();
        for (QList<Entry>* list : {&fetch.releases, &fetch.tags, &fetch.commits}) {
            for (Entry& entry : *list)
                fromMirror(&entry, from);
        }
    }
    QList<Entry> list;
    if (fetch.spec.install == RunnerSpec::Install::ReleaseAsset) {
        list = fetch.releases;
    } else {
        list = fetch.commits;
        for (Entry& entry : list) {
            for (const Entry& tag : fetch.tags) {
                if (tag.commit.startsWith(entry.commit, Qt::CaseInsensitive)) {
                    entry.tag = tag.tag; // a named release of that commit
                    break;
                }
            }
        }
        for (const Entry& tag : fetch.tags) {
            bool listed = false;
            for (const Entry& entry : std::as_const(list)) {
                if (entry.commit.startsWith(tag.commit, Qt::CaseInsensitive)) {
                    listed = true;
                    break;
                }
            }
            if (!listed)
                list << tag;
        }
    }
    m_versions.insert(id, list);
    m_versionsAt.insert(id, QDateTime::currentDateTimeUtc());
    m_versionsError.remove(id);
    save();
    emit versionsChanged(id);
}

void RunnerUpdate::finishPass()
{
    m_quietError = m_anyFailed ? (m_firstError.isEmpty() ? XT("the check did not finish") : m_firstError) : QString();
    // The time on the page is the last time every answer came back: a failed pass keeps the previous
    // one so "checked 2 h ago" never reads as if this pass had found nothing new.
    // A pass over one runner (an install asking for itself) says nothing about the others, so it leaves
    // the page's time alone and only dates its own runner.
    if (!m_anyFailed) {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        if (!m_partialPass)
            m_checkedAt = now;
        for (const QString& id : std::as_const(m_passIds))
            m_entryAt.insert(id, now);
    }
    save();
    emit changed();
    emit finished(!m_anyFailed, m_anyFailed ? XT("Couldn't check for updates: %1.").arg(m_quietError) : QString());
}

void RunnerUpdate::save() const
{
    if (m_simulated)
        return;
    QDir().mkpath(QFileInfo(cachePath()).absolutePath());
    QJsonObject runners;
    QStringList ids = m_entries.keys();
    for (const QString& id : m_versions.keys()) {
        if (!ids.contains(id))
            ids << id;
    }
    for (const QString& id : std::as_const(ids)) {
        QJsonObject o;
        const Entry entry = m_entries.value(id);
        if (!entry.version().isEmpty())
            o = entryToJson(entry);
        if (m_entryAt.contains(id) && !o.isEmpty())
            o.insert(QStringLiteral("checkedAt"), m_entryAt.value(id).toUTC().toString(Qt::ISODate));
        QJsonArray versions;
        for (const Entry& listed : m_versions.value(id)) {
            if (!listed.version().isEmpty())
                versions.append(entryToJson(listed));
        }
        if (m_versionsAt.contains(id)) {
            o.insert(QStringLiteral("versions"), versions);
            o.insert(QStringLiteral("versionsAt"), m_versionsAt.value(id).toUTC().toString(Qt::ISODate));
        }
        if (!o.isEmpty())
            runners.insert(id, o);
    }
    QSaveFile file(cachePath());
    if (!file.open(QIODevice::WriteOnly))
        return;
    const QJsonObject root{{QStringLiteral("checkedAt"), m_checkedAt.toUTC().toString(Qt::ISODate)},
                           {QStringLiteral("runners"), runners}};
    if (file.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) > 0)
        file.commit();
}

void RunnerUpdate::simulateForScreenshot(const QHash<QString, Entry>& entries, const QDateTime& checkedAt, const QString& quietError,
                                         const QHash<QString, QList<Entry>>& versions)
{
    m_entries = entries;
    m_entryAt.clear();
    for (auto it = entries.begin(); it != entries.end(); ++it)
        m_entryAt.insert(it.key(), checkedAt);
    m_checkedAt = checkedAt;
    m_quietError = quietError;
    m_versions = versions;
    m_versionsAt.clear();
    for (auto it = versions.cbegin(); it != versions.cend(); ++it)
        m_versionsAt.insert(it.key(), checkedAt);
    m_simulated = true;
    emit changed();
}
