#include "DiscordPresence.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QUrl>
#include <QtEndian>

DiscordPresence::DiscordPresence(QObject* parent)
    : QObject(parent)
{
    for (int i = 0; i < 10; ++i)
        m_pipes << QStringLiteral("discord-ipc-%1").arg(i);
}

DiscordPresence::~DiscordPresence()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
    }
}

QByteArray DiscordPresence::frame(quint32 op, const QJsonObject& body)
{
    const QByteArray json = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QByteArray out(8, Qt::Uninitialized);
    qToLittleEndian<quint32>(op, out.data());
    qToLittleEndian<quint32>(quint32(json.size()), out.data() + 4);
    return out + json;
}

bool DiscordPresence::takeFrame(QByteArray& buffer, quint32* op, QJsonObject* body)
{
    if (buffer.size() < 8)
        return false;
    const quint32 length = qFromLittleEndian<quint32>(buffer.constData() + 4);
    if (length > 64 * 1024) { // nothing Discord sends is that long: drop what cannot be a frame
        buffer.clear();
        return false;
    }
    if (quint32(buffer.size()) < 8 + length)
        return false;
    if (op)
        *op = qFromLittleEndian<quint32>(buffer.constData());
    if (body)
        *body = QJsonDocument::fromJson(buffer.mid(8, length)).object();
    buffer.remove(0, 8 + length);
    return true;
}

QJsonObject DiscordPresence::handshake(const QString& clientId)
{
    return QJsonObject{{QStringLiteral("v"), 1}, {QStringLiteral("client_id"), clientId}};
}

QString DiscordPresence::imageKey(const QString& value)
{
    static const QRegularExpression asset(QStringLiteral("^[A-Za-z0-9_-]{1,64}$"));
    const QString v = value.trimmed();
    if (asset.match(v).hasMatch())
        return v.toLower(); // Discord keeps asset names in lower case
    const QUrl url(v, QUrl::StrictMode);
    if (url.isValid() && url.scheme() == QLatin1String("https") && !url.host().isEmpty() && url.userInfo().isEmpty() && v.size() <= 256)
        return url.toString(QUrl::FullyEncoded);
    return {};
}

QJsonObject DiscordPresence::setActivity(qint64 pid, const QString& title, const QDateTime& start, const QString& nonce, const Art& art)
{
    QJsonObject args{{QStringLiteral("pid"), pid}};
    if (title.isEmpty()) {
        args.insert(QStringLiteral("activity"), QJsonValue::Null);
    } else {
        QJsonObject activity{{QStringLiteral("details"), title.left(128)}};
        if (start.isValid())
            activity.insert(QStringLiteral("timestamps"), QJsonObject{{QStringLiteral("start"), start.toSecsSinceEpoch()}});
        QJsonObject assets;
        if (const QString large = imageKey(art.largeImage); !large.isEmpty()) {
            assets.insert(QStringLiteral("large_image"), large);
            if (!art.largeText.isEmpty())
                assets.insert(QStringLiteral("large_text"), art.largeText.left(128));
        }
        if (!assets.isEmpty())
            activity.insert(QStringLiteral("assets"), assets);
        args.insert(QStringLiteral("activity"), activity);
    }
    return QJsonObject{{QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY")}, {QStringLiteral("args"), args}, {QStringLiteral("nonce"), nonce}};
}

QString DiscordPresence::clientIdFor(const QString& own, const QString& builtIn)
{
    if (validClientId(own.trimmed()))
        return own.trimmed();
    return validClientId(builtIn) ? builtIn : QString();
}

DiscordPresence::Art DiscordPresence::artFor(const QString& title, const QString& coverUrl, const QString& coverAsset)
{
    Art art;
    art.largeImage = imageKey(coverUrl);
    if (art.largeImage.isEmpty())
        art.largeImage = imageKey(coverAsset);
    if (!art.largeImage.isEmpty())
        art.largeText = title;
    return art;
}

bool DiscordPresence::validClientId(const QString& clientId)
{
    static const QRegularExpression re(QStringLiteral("^[0-9]{17,20}$"));
    return re.match(clientId).hasMatch();
}

bool DiscordPresence::connected() const { return m_socket && m_socket->state() == QLocalSocket::ConnectedState && m_handshook; }

void DiscordPresence::start(const QString& clientId, const QString& title, const QDateTime& since, const Art& art)
{
    stop();
    if (!validClientId(clientId) || title.isEmpty())
        return;
    m_clientId = clientId;
    m_title = title;
    m_since = since;
    m_art = art;
    m_pipe = 0;
    tryNext();
}

void DiscordPresence::tryNext()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    if (m_pipe >= m_pipes.size())
        return; // Discord is not running: nothing to do
    m_socket = new QLocalSocket(this);
    m_buffer.clear();
    m_handshook = false;
    connect(m_socket, &QLocalSocket::connected, this, [this] { send(Handshake, handshake(m_clientId)); });
    connect(m_socket, &QLocalSocket::readyRead, this, &DiscordPresence::onReadyRead);
    QLocalSocket* socket = m_socket;
    connect(m_socket, &QLocalSocket::errorOccurred, this, [this, socket](QLocalSocket::LocalSocketError) {
        if (socket != m_socket || m_handshook)
            return; // an older pipe's, or it went away mid-session: leave it
        socket->disconnect(this); // one error moves on once
        ++m_pipe;
        QMetaObject::invokeMethod(this, &DiscordPresence::tryNext, Qt::QueuedConnection);
    });
    m_socket->connectToServer(m_pipes.at(m_pipe));
}

void DiscordPresence::onReadyRead()
{
    m_buffer += m_socket->readAll();
    quint32 op = 0;
    QJsonObject body;
    while (takeFrame(m_buffer, &op, &body)) {
        if (op == Close) {
            m_socket->abort();
            return;
        }
        // the first frame Discord sends is READY, the answer to the handshake
        if (!m_handshook && body.value(QStringLiteral("evt")).toString() == QLatin1String("READY")) {
            m_handshook = true;
            send(Frame, setActivity(QCoreApplication::applicationPid(), m_title, m_since, QString::number(++m_nonce), m_art));
            emit ready();
        }
    }
}

void DiscordPresence::send(quint32 op, const QJsonObject& body)
{
    if (m_socket && m_socket->state() == QLocalSocket::ConnectedState) {
        m_socket->write(frame(op, body));
        m_socket->flush();
    }
}

void DiscordPresence::stop()
{
    if (!m_socket)
        return;
    if (m_handshook) {
        send(Frame, setActivity(QCoreApplication::applicationPid(), {}, {}, QString::number(++m_nonce)));
        m_socket->waitForBytesWritten(200);
    }
    m_socket->disconnect(this);
    m_socket->disconnectFromServer();
    m_socket->deleteLater();
    m_socket = nullptr;
    m_handshook = false;
}
