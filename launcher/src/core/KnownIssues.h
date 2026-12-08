#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

// XSEmu Reloaded: the problems LarpCity's issue tracker has open for this PC's GPU. Asked only when
// the player presses "Look for known problems": one search of the runner's repository on GitHub (the
// API RunnerUpdate uses, XSEMU_GITHUB_API in the tests) for the card's model ("RTX 3060 Ti"), or on an
// AMD card without a model the issues labelled amd. Only the model goes in the search, nothing else.
class KnownIssues : public QObject {
    Q_OBJECT
public:
    struct Issue {
        int number = 0;
        QString title;
        QUrl url;
        QStringList labels;
        QString updated; // "2026-12-08"
    };

    // The card's model as people write it in issues ("RTX 3060 Ti", "RX 9070 XT", "Arc A770"); empty: none.
    static QString model(const QString& gpuName);
    // The search for the repository ("larpcity/larp"); invalid when there is nothing to search for.
    static QUrl searchUrl(const QString& repo, const QString& gpuName, quint32 vendorId);
    static QList<Issue> parse(const QByteArray& json, QString* error = nullptr);

    explicit KnownIssues(QObject* parent = nullptr);
    bool look(const QString& repo, const QString& gpuName, quint32 vendorId);

signals:
    void found(const QList<KnownIssues::Issue>& issues, const QString& error);

private:
    QNetworkAccessManager* m_net;
    QNetworkReply* m_reply = nullptr;
};
