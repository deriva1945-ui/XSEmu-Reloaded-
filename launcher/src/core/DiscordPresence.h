#pragma once

// XSEmu Reloaded: Discord Rich Presence through the Discord app's own local IPC, with no SDK: the
// named pipe \\.\pipe\discord-ipc-N (N from 0 to 9; QLocalSocket names it "discord-ipc-N"), frames of
// a little-endian op code and length then UTF-8 JSON. Op 0 is the handshake ({"v":1,"client_id":...}),
// op 1 a command (SET_ACTIVITY), op 2 a close.
//
// Off by default. It speaks for the Discord application built into this launcher (kBuiltInClientId),
// whose name is what friends see as "Playing ...", or for one of the player's own set under Advanced in
// Settings. It says only the game's name (as "Playing ...", or just the application's name) and since when, with the game's cover: the public address of
// the SteamGridDB image the launcher shows, or else an art asset named under Advanced. No small picture,
// no buttons, no word about the launcher or the runner, no paths, no account. Nothing goes anywhere but
// to the Discord app on this PC; when Discord is not running, nothing happens.
//
// One connection per session: connect at Play, set the activity, clear it and close at the end. While the
// session lasts, a timer tries again every 45 s when Discord is not there (opened after Play, restarted,
// or it closed the pipe): one quiet try, nothing per frame, and nothing that waits on the UI thread.

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>

class AppSettings;
class QLocalSocket;

class DiscordPresence : public QObject {
    Q_OBJECT
public:
    enum Op : quint32 { Handshake = 0, Frame = 1, Close = 2 };

    explicit DiscordPresence(QObject* parent = nullptr);
    ~DiscordPresence() override;

    // The frame for op and its JSON body.
    static QByteArray frame(quint32 op, const QJsonObject& body);
    // Reads one whole frame from the front of buffer (removing it); false while it is not all there.
    static bool takeFrame(QByteArray& buffer, quint32* op, QJsonObject* body);
    static QJsonObject handshake(const QString& clientId);
    // The Discord application built into this launcher: its name is what friends see as "Playing ...".
    // The general one ("Partida"), for any game without an application of its own.
    static constexpr const char* kBuiltInClientId = "1579956750428409868";
    // XSEmu Reloaded: a game with a Discord application of its own (its name is then what friends see),
    // by the SHA-256 of its lower-cased Game::titleId(); any other game gets the general one
    // (kBuiltInClientId). Only the hash is kept here, never the game's name or identifier.
    static QString appIdForGame(const QString& titleId);
    // The key the table is kept by (hex SHA-256 of the trimmed, lower-cased titleId), and the lookup by it.
    static QByteArray titleKey(const QString& titleId);
    static QString appIdForKey(const QByteArray& key);
    // The ID to connect with: the player's own when it is a valid one and not one this launcher ships (the
    // general application's or a game's), else the built-in one, else none.
    static QString clientIdFor(const QString& own, const QString& builtIn = QString::fromLatin1(kBuiltInClientId));

    // The activity's picture: the game's cover, an art asset's name or an https address; empty is left out.
    struct Art {
        QString largeImage; // the cover
        QString largeText;  // the game's name
    };
    // A game's picture: its cover's public address, else the art asset named under Advanced, else none.
    static Art artFor(const QString& title, const QString& coverUrl, const QString& coverAsset);
    // Only an asset name (letters, digits, '_' and '-') or an https address passes; anything else is dropped.
    static QString imageKey(const QString& value);
    // What Discord shows next to the player's name in the member list: the game's title ("Playing <title>",
    // status_display_type 2) or the application's own name (what the application was called in the portal).
    // Classic is the shape discord-rpc sends, with no newer fields: the way back when Discord refuses the others.
    enum class Shape { Title, AppName, Classic };
    // "title" (the default) or "app", as stored in play/discordStatusText; anything else is the title.
    static Shape shapeFor(const QString& stored);
    // SET_ACTIVITY for pid: type 0 (Playing), details the game's name, from start (seconds), instance false and
    // status_display_type per shape; an empty title clears it.
    static QJsonObject setActivity(qint64 pid, const QString& title, const QDateTime& start, const QString& nonce, const Art& art = {},
                                   Shape shape = Shape::Title);
    // An application ID is a Discord snowflake: 17 to 20 digits.
    static bool validClientId(const QString& clientId);

    // The pipe names tried, in order ("discord-ipc-0" ... "discord-ipc-9"); a test sets its own.
    static QStringList defaultPipeNames();
    void setPipeNames(const QStringList& names) { m_pipes = names; }
    // Whether Discord is running on this PC: one of its pipes is there. It neither connects nor waits.
    static bool running(const QStringList& pipes = defaultPipeNames());
    // The one-time offer at Play: true only the first time Discord is open while the presence is off and
    // an ID is there to use; it is then noted, so it is never asked again whatever the answer.
    static bool takeOffer(AppSettings& settings, const QStringList& pipes = defaultPipeNames(),
                          const QString& builtIn = QString::fromLatin1(kBuiltInClientId));

    // How often a session without Discord tries again; a test sets a shorter one.
    static constexpr int kRetryMs = 45000;
    void setRetryInterval(int ms) { m_retry.setInterval(ms); }

    void start(const QString& clientId, const QString& title, const QDateTime& since, const Art& art = {}, Shape shape = Shape::Title);
    void stop();
    bool connected() const;
    bool active() const { return m_active; } // between start and stop, connected or still trying
    Shape shape() const { return m_shape; } // Classic once Discord refused the fuller one this session

signals:
    void ready(); // Discord answered the handshake and the activity was sent

private:
    void tryNext();
    void retry();
    void drop(); // the pipe went away mid-session: forget it; the timer tries again
    void onReadyRead();
    void send(quint32 op, const QJsonObject& body);

    QLocalSocket* m_socket = nullptr;
    QStringList m_pipes;
    int m_pipe = 0;
    QString m_clientId;
    QString m_title;
    QDateTime m_since;
    Art m_art;
    Shape m_shape = Shape::Title;
    QString m_activityNonce; // the nonce of the SET_ACTIVITY whose answer is awaited
    QByteArray m_buffer;
    bool m_handshook = false;
    bool m_active = false;
    QTimer m_retry;
    int m_nonce = 0;
};
