#include "SessionScripts.h"

#include "Language.h"
#include "ProcessTree.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>
#include <memory>

SessionScripts::Command SessionScripts::command(const QString& script)
{
    const QString path = QDir::toNativeSeparators(script.trimmed());
    if (path.isEmpty())
        return {};
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("ps1"))
        return {QStringLiteral("powershell.exe"),
                {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"), QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                 QStringLiteral("-File"), path}};
    if (ext == QLatin1String("cmd") || ext == QLatin1String("bat"))
        return {QStringLiteral("cmd.exe"), {QStringLiteral("/d"), QStringLiteral("/c"), path}};
    if (ext == QLatin1String("sh"))
        return {QStringLiteral("sh"), {path}};
    return {path, {}};
}

QString SessionScripts::scriptFor(const QVariantMap& overrides, const QString& event, const QString& global)
{
    const QString own = overrides.value(QStringLiteral("script/") + event).toString().trimmed();
    return own.isEmpty() ? global.trimmed() : own;
}

SessionScripts::SessionScripts(QObject* parent)
    : QObject(parent)
{
}

bool SessionScripts::run(const QString& script, const QString& event, const QProcessEnvironment& variables, QString* error, int timeoutMs)
{
    const Command c = command(script);
    if (!c.valid())
        return false;
    if (!QFileInfo::exists(script)) {
        if (error)
            *error = XT("The %1 script is not there: %2").arg(event, QDir::toNativeSeparators(script));
        return false;
    }
    auto* p = new ProcessTree(this); // a script's own children are stopped with it
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString& k : variables.keys())
        env.insert(k, variables.value(k));
    env.insert(QStringLiteral("XSEMU_EVENT"), event);
    p->setProcessEnvironment(env);
    p->setWorkingDirectory(QFileInfo(script).absolutePath());
    p->setProcessChannelMode(QProcess::MergedChannels);
    auto* timer = new QTimer(p);
    timer->setSingleShot(true);
    timer->setInterval(timeoutMs);
    auto timedOut = std::make_shared<bool>(false);
    connect(timer, &QTimer::timeout, p, [p, timedOut] {
        *timedOut = true;
        p->killTree();
    });
    connect(p, &QProcess::readyReadStandardOutput, this, [this, p, event] {
        while (p->canReadLine()) {
            const QString line = QString::fromLocal8Bit(p->readLine()).trimmed();
            if (!line.isEmpty())
                emit output(XT("Script %1: %2").arg(event, line));
        }
    });
    connect(p, &QProcess::finished, this, [this, p, event, timedOut](int code, QProcess::ExitStatus) {
        const QString rest = QString::fromLocal8Bit(p->readAll()).trimmed();
        if (!rest.isEmpty())
            emit output(XT("Script %1: %2").arg(event, rest));
        emit output(*timedOut ? XT("Script %1: stopped after running too long.").arg(event)
                              : XT("Script %1: ended with code %2.").arg(event).arg(code));
        --m_running;
        emit done(event, code, *timedOut);
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, event](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        emit output(XT("Script %1: could not start: %2").arg(event, p->errorString()));
        --m_running;
        emit done(event, -1, false);
        p->deleteLater();
    });
    ++m_running;
    emit output(XT("Script %1: %2").arg(event, QDir::toNativeSeparators(script)));
    p->startTree(c.program, c.arguments);
    timer->start();
    return true;
}
