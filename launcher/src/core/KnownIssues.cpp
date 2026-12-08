#include "KnownIssues.h"

#include "Language.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrlQuery>

QString KnownIssues::model(const QString& gpuName)
{
    static const QRegularExpression re(QStringLiteral("\\b((?:RTX|GTX)\\s?\\d{3,4}(?:\\s?(?:Ti|SUPER))*|RX\\s?\\d{3,4}(?:\\s?(?:XTX|XT|GRE))?|Arc\\s?[AB]\\d{3})\\b"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(gpuName);
    return m.hasMatch() ? m.captured(1).simplified() : QString();
}

QUrl KnownIssues::searchUrl(const QString& repo, const QString& gpuName, quint32 vendorId)
{
    if (repo.isEmpty())
        return {};
    QString terms = QStringLiteral("repo:%1 is:issue is:open").arg(repo);
    const QString m = model(gpuName);
    if (!m.isEmpty())
        terms += QStringLiteral(" \"%1\"").arg(m);
    else if (vendorId == 0x1002)
        terms += QStringLiteral(" label:amd");
    else
        return {};
    QString base = qEnvironmentVariable("XSEMU_GITHUB_API").trimmed();
    if (base.isEmpty())
        base = QStringLiteral("https://api.github.com");
    QUrl url(base + QStringLiteral("/search/issues"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), terms);
    q.addQueryItem(QStringLiteral("sort"), QStringLiteral("updated"));
    q.addQueryItem(QStringLiteral("per_page"), QStringLiteral("20"));
    url.setQuery(q);
    return url;
}

QList<KnownIssues::Issue> KnownIssues::parse(const QByteArray& json, QString* error)
{
    QList<Issue> out;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = XT("GitHub's answer could not be read.");
        return out;
    }
    for (const QJsonValue& v : doc.object().value(QLatin1String("items")).toArray()) {
        const QJsonObject o = v.toObject();
        if (o.contains(QLatin1String("pull_request")))
            continue;
        Issue i;
        i.number = o.value(QLatin1String("number")).toInt();
        i.title = o.value(QLatin1String("title")).toString();
        i.url = QUrl(o.value(QLatin1String("html_url")).toString());
        i.updated = o.value(QLatin1String("updated_at")).toString().left(10);
        for (const QJsonValue& l : o.value(QLatin1String("labels")).toArray())
            i.labels << l.toObject().value(QLatin1String("name")).toString();
        // only a link to GitHub itself is opened
        if (i.number > 0 && i.url.scheme() == QLatin1String("https") && i.url.host() == QLatin1String("github.com"))
            out.append(i);
    }
    return out;
}

KnownIssues::KnownIssues(QObject* parent)
    : QObject(parent)
    , m_net(new QNetworkAccessManager(this))
{
}

bool KnownIssues::look(const QString& repo, const QString& gpuName, quint32 vendorId)
{
    const QUrl url = searchUrl(repo, gpuName, vendorId);
    if (!url.isValid() || m_reply)
        return false;
    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("XSEmuReloaded"));
    req.setTransferTimeout(15000);
    m_reply = m_net->get(req);
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        QNetworkReply* r = m_reply;
        m_reply = nullptr;
        r->deleteLater();
        QString error;
        QList<Issue> issues;
        if (r->error() != QNetworkReply::NoError)
            error = XT("GitHub could not be asked: %1").arg(r->errorString());
        else
            issues = parse(r->readAll(), &error);
        emit found(issues, error);
    });
    return true;
}
