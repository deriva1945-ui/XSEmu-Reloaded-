#pragma once

// XSEmu Reloaded: Discord Rich Presence through the Discord app's own local IPC, with no SDK: the
// named pipe \\.\pipe\discord-ipc-N (N from 0 to 9; QLocalSocket names it "discord-ipc-N"), frames of
// a little-endian op code and length then UTF-8 JSON. Op 0 is the handshake ({"v":1,"client_id":...}),
// op 1 a command (SET_ACTIVITY), op 2 a close.
//
// Off by default: it runs only when the player turned it on in Settings and gave the application ID of
// a Discord application of their own (Discord's developer portal), which names what friends see. It
// says only "Playing <game>" and since when, with two pictures: the game's cover (the public address
// of the SteamGridDB image the launcher shows, or else an art asset of the player's application named
// "cover") and a small logo (the asset "logo"). No paths, no account, nothing else. Nothing goes anywhere
// but to the Discord app on this PC; when Discord is not running, nothing happens.
//
// One connection per session: connect at Play, set the activity, clear it and close at the end. No
// polling and nothing per frame.

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>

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
    // The activity's pictures: an art asset's name or an https address each; empty ones are left out.
    struct Art {
        QString largeImage; // the cover
        QString largeText;  // the game's name
        QString smallImage; // the logo
        QString smallText;  // "XSEmu Reloaded"
    };
    // Only an asset name (letters, digits, '_' and '-') or an https address passes; anything else is dropped.
    static QString imageKey(const QString& value);
    // SET_ACTIVITY for pid: details "Playing <title>" from start; an empty title clears the activity.
    static QJsonObject setActivity(qint64 pid, const QString& title, const QDateTime& start, const QString& nonce, const Art& art = {});
    // An application ID is a Discord snowflake: 17 to 20 digits.
    static bool validClientId(const QString& clientId);

    // The pipe names tried, in order ("discord-ipc-0" ... "discord-ipc-9"); a test sets its own.
    void setPipeNames(const QStringList& names) { m_pipes = names; }

    void start(const QString& clientId, const QString& title, const QDateTime& since, const Art& art = {});
    void stop();
    bool connected() const;

signals:
    void ready(); // Discord answered the handshake and the activity was sent

private:
    void tryNext();
    void onReadyRead();
    void send(quint32 op, const QJsonObject& body);

    QLocalSocket* m_socket = nullptr;
    QStringList m_pipes;
    int m_pipe = 0;
    QString m_clientId;
    QString m_title;
    QDateTime m_since;
    Art m_art;
    QByteArray m_buffer;
    bool m_handshook = false;
    int m_nonce = 0;
};
