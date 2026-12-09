#include "BugReport.h"

#include "Format.h"
#include "Language.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>


namespace BugReport {

QString markdown(const Info& i)
{
    // the issue is LarpCity's, in English: its maintainers read it
    QStringList out;
    out << QStringLiteral("### System");
    out << QStringLiteral("- Runner: %1 %2").arg(i.runnerName, i.runnerVersion.isEmpty() ? QStringLiteral("(version unknown)") : i.runnerVersion);
    out << QStringLiteral("- GPU: %1%2").arg(i.gpu.isEmpty() ? QStringLiteral("unknown") : i.gpu,
                                             i.vramBytes ? QStringLiteral(" (%1 VRAM)").arg(Format::gigabytes(qint64(i.vramBytes), 0)) : QString());
    out << QStringLiteral("- Driver: %1").arg(i.driver.isEmpty() ? QStringLiteral("unknown") : i.driver);
    out << QStringLiteral("- CPU: %1").arg(i.cpu.isEmpty() ? QStringLiteral("unknown") : i.cpu);
    if (i.ramBytes)
        out << QStringLiteral("- RAM: %1 GB").arg(qint64((i.ramBytes + (512ULL << 20)) >> 30));
    out << QStringLiteral("- OS: %1").arg(i.os);
    if (!i.console.isEmpty())
        out << QStringLiteral("- Console: %1").arg(i.console);
    out << QStringLiteral("- Launcher: XSEmu Reloaded %1").arg(i.launcherVersion);
    if (i.exited) {
        out << QString() << QStringLiteral("### Last run");
        out << QStringLiteral("- Exit code: %1 (0x%2)%3")
                   .arg(i.exitCode)
                   .arg(quint32(i.exitCode), 8, 16, QLatin1Char('0'))
                   .arg(i.cause.isEmpty() ? QString() : QStringLiteral(": ") + i.cause);
    } else if (i.endedBySelfAfter >= 0) {
        out << QString() << QStringLiteral("### Last run");
        out << QStringLiteral("- The game ended by itself after %1 s (exit code 0)").arg(i.endedBySelfAfter);
    }
    if (!i.experimental.isEmpty()) {
        out << QString() << QStringLiteral("### Experimental switches on");
        out << QStringLiteral("- ") + i.experimental.join(QStringLiteral("\n- "));
    }
    if (!i.loaded.isEmpty()) {
        out << QString() << QStringLiteral("### Loaded in the last run");
        out << QStringLiteral("- ") + i.loaded.join(QStringLiteral("\n- "));
    }
    out << QString() << QStringLiteral("### Variables");
    out << (i.variables.isEmpty() ? QStringLiteral("- none beyond the defaults") : QStringLiteral("- `") + i.variables.join(QStringLiteral("`\n- `")) + QLatin1Char('`'));
    out << QString() << QStringLiteral("### Mods");
    out << (i.mods.isEmpty() ? QStringLiteral("- none") : QStringLiteral("- ") + i.mods.join(QStringLiteral("\n- ")));
    out << QString() << QStringLiteral("### What happened") << QStringLiteral("<!-- what you did, what you expected, what happened instead -->");
    out << QString() << QStringLiteral("### Logs") << QStringLiteral("<!-- attach the ZIP files -->");
    return out.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString sanitize(const QString& text, const QString& home, const QString& user)
{
    QString t = text;
    if (!home.isEmpty()) {
        const QString h = QDir::cleanPath(home);
        for (const QString& form : {QDir::toNativeSeparators(h), QDir::fromNativeSeparators(h), QString(h).replace(QLatin1Char('/'), QStringLiteral("\\\\"))})
            t.replace(form, QStringLiteral("%USERPROFILE%"), Qt::CaseInsensitive);
    }
    if (user.size() >= 3) {
        const QRegularExpression word(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(user)), QRegularExpression::CaseInsensitiveOption);
        t.replace(word, QStringLiteral("<user>"));
    }
    return t;
}

QStringList reportedVariables(const QStringList& environment)
{
    QStringList out;
    for (const QString& entry : environment) {
        const qsizetype eq = entry.indexOf(QLatin1Char('='));
        if (eq <= 0 || !entry.startsWith(QLatin1String("LARP_")))
            continue;
        const QString value = entry.mid(eq + 1);
        // a path says nothing LarpCity needs and may carry the player's name
        if (value.isEmpty() || value.contains(QLatin1Char('\\')) || value.contains(QLatin1Char('/')) || value.contains(QLatin1Char(':')))
            continue;
        out << entry;
    }
    out.sort();
    return out;
}

namespace {

quint32 crc32(const QByteArray& data)
{
    quint32 crc = 0xFFFFFFFFu;
    for (const char ch : data) {
        crc ^= quint8(ch);
        for (int k = 0; k < 8; ++k)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void le16(QByteArray& b, quint16 v) { b.append(char(v & 0xFF)).append(char(v >> 8)); }
void le32(QByteArray& b, quint32 v)
{
    le16(b, quint16(v & 0xFFFF));
    le16(b, quint16(v >> 16));
}

// A ZIP with each file stored as it is (logs of at most kMaxFileBytes each), names in UTF-8.
QByteArray storedZip(const QList<QPair<QByteArray, QByteArray>>& entries)
{
    QByteArray out;
    QByteArray central;
    for (const auto& [name, data] : entries) {
        const quint32 offset = quint32(out.size());
        const quint32 crc = crc32(data);
        const auto header = [&](QByteArray& b, bool centralEntry) {
            le32(b, centralEntry ? 0x02014b50u : 0x04034b50u);
            if (centralEntry)
                le16(b, 20); // made by
            le16(b, 20);      // needed to extract
            le16(b, 0x0800);  // UTF-8 names
            le16(b, 0);       // stored
            le16(b, 0);       // time
            le16(b, 0x21);    // date: 1980-01-01
            le32(b, crc);
            le32(b, quint32(data.size()));
            le32(b, quint32(data.size()));
            le16(b, quint16(name.size()));
            le16(b, 0); // extra
            if (centralEntry) {
                le16(b, 0); // comment
                le16(b, 0); // disk
                le16(b, 0); // internal attributes
                le32(b, 0); // external attributes
                le32(b, offset);
            }
            b.append(name);
        };
        header(out, false);
        out.append(data);
        header(central, true);
    }
    const quint32 centralAt = quint32(out.size());
    out.append(central);
    le32(out, 0x06054b50u);
    le16(out, 0);
    le16(out, 0);
    le16(out, quint16(entries.size()));
    le16(out, quint16(entries.size()));
    le32(out, quint32(central.size()));
    le32(out, centralAt);
    le16(out, 0);
    return out;
}

}

bool writeZip(const QString& zipPath, const QList<File>& files, const QString& home, const QString& user, int* added, QString* error)
{
    if (added)
        *added = 0;
    QList<QPair<QByteArray, QByteArray>> entries;
    for (const File& f : files) {
        if (f.source.endsWith(QLatin1String(".dmp"), Qt::CaseInsensitive))
            continue;
        QFile in(f.source);
        if (!in.open(QIODevice::ReadOnly))
            continue;
        if (in.size() > kMaxFileBytes)
            in.seek(in.size() - kMaxFileBytes);
        entries.append({f.name.toUtf8(), sanitize(QString::fromUtf8(in.readAll()), home, user).toUtf8()});
    }
    QDir().mkpath(QFileInfo(zipPath).absolutePath());
    QSaveFile out(zipPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(storedZip(entries)) < 0 || !out.commit()) {
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(zipPath));
        return false;
    }
    if (added)
        *added = int(entries.size());
    return true;
}

QString cpuName()
{
#ifdef Q_OS_WIN
    const QSettings reg(QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"), QSettings::NativeFormat);
    return reg.value(QStringLiteral("ProcessorNameString")).toString().simplified();
#else
    QFile f(QStringLiteral("/proc/cpuinfo"));
    if (f.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : f.readAll().split('\n')) {
            if (line.startsWith("model name"))
                return QString::fromUtf8(line.mid(line.indexOf(':') + 1)).simplified();
        }
    }
    return {};
#endif
}

}
