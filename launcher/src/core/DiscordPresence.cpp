#include "DiscordPresence.h"

#include "AppSettings.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QUrl>
#include <QtEndian>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
#ifdef Q_OS_WIN
QString pipePath(const QString& name)
{
    static const QString prefix = QStringLiteral(R"(\\.\pipe\)");
    return name.startsWith(prefix) ? name : prefix + name;
}
#endif

// Whether a pipe has an instance free to connect to right now, without connecting and without waiting:
// QLocalSocket waits up to 5 s on a busy pipe, which a session must never do on the UI thread.
bool pipeFree(const QString& name)
{
#ifdef Q_OS_WIN
    return WaitNamedPipeW(reinterpret_cast<const wchar_t*>(pipePath(name).utf16()), 1) != 0;
#else
    Q_UNUSED(name);
    return true; // a Unix socket connects without waiting
#endif
}
} // namespace

QStringList DiscordPresence::defaultPipeNames()
{
    QStringList names;
    for (int i = 0; i < 10; ++i)
        names << QStringLiteral("discord-ipc-%1").arg(i);
    return names;
}

bool DiscordPresence::running(const QStringList& pipes)
{
    for (const QString& name : pipes) {
#ifdef Q_OS_WIN
        // there and free, or there and busy: either way Discord is running
        if (WaitNamedPipeW(reinterpret_cast<const wchar_t*>(pipePath(name).utf16()), 1) || GetLastError() == ERROR_SEM_TIMEOUT)
            return true;
#else
        if (QFileInfo::exists(QDir::isAbsolutePath(name) ? name : QDir(QDir::tempPath()).filePath(name)))
            return true;
        if (const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR"); !runtime.isEmpty() && QFileInfo::exists(QDir(runtime).filePath(name)))
            return true;
#endif
    }
    return false;
}

bool DiscordPresence::takeOffer(AppSettings& settings, const QStringList& pipes, const QString& builtIn)
{
    if (settings.discordOffered() || settings.discordPresence() || clientIdFor(settings.discordClientId(), builtIn).isEmpty())
        return false;
    if (!running(pipes))
        return false; // asked another time, when Discord is open
    settings.setDiscordOffered(true);
    return true;
}

DiscordPresence::DiscordPresence(QObject* parent)
    : QObject(parent)
    , m_pipes(defaultPipeNames())
{
    m_retry.setInterval(kRetryMs);
    connect(&m_retry, &QTimer::timeout, this, &DiscordPresence::retry);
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

DiscordPresence::Shape DiscordPresence::shapeFor(const QString& stored)
{
    return stored.trimmed().toLower() == QLatin1String("app") ? Shape::AppName : Shape::Title;
}

QJsonObject DiscordPresence::setActivity(qint64 pid, const QString& title, const QDateTime& start, const QString& nonce, const Art& art, Shape shape)
{
    QJsonObject args{{QStringLiteral("pid"), pid}};
    if (title.isEmpty()) {
        args.insert(QStringLiteral("activity"), QJsonValue::Null);
    } else {
        // details, timestamps (seconds), assets and instance false (what discord-rpc sends); on top of that,
        // unless Discord refused it, type 0 (Playing) and status_display_type: 2 shows the title next to the name
        QJsonObject activity{{QStringLiteral("details"), title.left(128)}, {QStringLiteral("instance"), false}};
        if (shape != Shape::Classic) {
            activity.insert(QStringLiteral("type"), 0);
            activity.insert(QStringLiteral("status_display_type"), shape == Shape::Title ? 2 : 0);
        }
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

namespace {
struct GameApp {
    const char* key; // DiscordPresence::titleKey() of the game's Game::titleId()
    const char* appId;
};
// the title XSEmu was first tried with
constexpr GameApp kGames[] = {
    {"6b8e98f1a05eff44ddf7d86cdb6e420ba99f7bc496a0e20d5ddde4d47cbb8207", "1580380360829698162"},
};

// an ID this launcher ships (the general application or a game's): never "the player's own"
bool shippedId(const QString& id)
{
    if (id == QLatin1String(DiscordPresence::kBuiltInClientId))
        return true;
    for (const GameApp& g : kGames) {
        if (id == QLatin1String(g.appId))
            return true;
    }
    return false;
}
}

QByteArray DiscordPresence::titleKey(const QString& titleId)
{
    return QCryptographicHash::hash(titleId.trimmed().toLower().toUtf8(), QCryptographicHash::Sha256).toHex();
}

QString DiscordPresence::appIdForKey(const QByteArray& key)
{
    for (const GameApp& g : kGames) {
        if (key == g.key)
            return QString::fromLatin1(g.appId);
    }
    return QString::fromLatin1(kBuiltInClientId);
}

QString DiscordPresence::appIdForGame(const QString& titleId)
{
    return titleId.trimmed().isEmpty() ? QString::fromLatin1(kBuiltInClientId) : appIdForKey(titleKey(titleId));
}

QString DiscordPresence::clientIdFor(const QString& own, const QString& builtIn)
{
    // an own ID that is one this launcher ships counts as none: it would hide the game's own application
    if (validClientId(own.trimmed()) && !shippedId(own.trimmed()))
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

void DiscordPresence::start(const QString& clientId, const QString& title, const QDateTime& since, const Art& art, Shape shape)
{
    stop();
    if (!validClientId(clientId) || title.isEmpty())
        return;
    m_clientId = clientId;
    m_title = title;
    m_since = since;
    m_art = art;
    m_shape = shape;
    m_activityNonce.clear();
    m_active = true;
    m_retry.start();
    m_pipe = 0;
    tryNext();
}

void DiscordPresence::retry()
{
    if (!m_active || connected())
        return;
    m_pipe = 0; // from the first pipe again, whatever the last try was doing
    tryNext();
}

void DiscordPresence::drop()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_buffer.clear();
    m_handshook = false;
}

void DiscordPresence::tryNext()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_handshook = false;
    while (m_pipe < m_pipes.size() && !pipeFree(m_pipes.at(m_pipe)))
        ++m_pipe;
    if (m_pipe >= m_pipes.size())
        return; // Discord is not running: the timer tries again
    m_socket = new QLocalSocket(this);
    m_buffer.clear();
    m_handshook = false;
    connect(m_socket, &QLocalSocket::connected, this, [this] { send(Handshake, handshake(m_clientId)); });
    connect(m_socket, &QLocalSocket::readyRead, this, &DiscordPresence::onReadyRead);
    QLocalSocket* socket = m_socket;
    connect(m_socket, &QLocalSocket::disconnected, this, [this, socket] {
        if (socket == m_socket && m_handshook)
            QMetaObject::invokeMethod(this, &DiscordPresence::drop, Qt::QueuedConnection); // Discord closed or restarted
    });
    connect(m_socket, &QLocalSocket::errorOccurred, this, [this, socket](QLocalSocket::LocalSocketError) {
        if (socket != m_socket || m_handshook)
            return; // an older pipe's, or it went away mid-session: disconnected() drops it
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
        if (op == Close) { // Discord said goodbye: tried again at the next tick
            drop();
            return;
        }
        // the first frame Discord sends is READY, the answer to the handshake
        if (!m_handshook && body.value(QStringLiteral("evt")).toString() == QLatin1String("READY")) {
            m_handshook = true;
            m_activityNonce = QString::number(++m_nonce);
            send(Frame, setActivity(QCoreApplication::applicationPid(), m_title, m_since, m_activityNonce, m_art, m_shape));
            emit ready();
            continue;
        }
        // Discord refused the fuller activity (an older or stricter one): once per session, send today's classic
        // shape instead. An error for any other nonce (the clearing, say) is none of this.
        if (m_handshook && m_shape != Shape::Classic && !m_activityNonce.isEmpty()
            && body.value(QStringLiteral("evt")).toString() == QLatin1String("ERROR")
            && body.value(QStringLiteral("nonce")).toString() == m_activityNonce) {
            qInfo("Discord no aceptó la actividad completa; se usa la clásica");
            m_shape = Shape::Classic;
            m_activityNonce = QString::number(++m_nonce);
            send(Frame, setActivity(QCoreApplication::applicationPid(), m_title, m_since, m_activityNonce, m_art, m_shape));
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
    m_active = false;
    m_retry.stop();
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
