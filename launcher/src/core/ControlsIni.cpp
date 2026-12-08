#include "ControlsIni.h"

#include "Language.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

namespace {

QString keyOfLine(const QString& line)
{
    const QString t = line.trimmed();
    if (t.isEmpty() || t.startsWith(QLatin1Char('#')) || t.startsWith(QLatin1Char(';')) || t.startsWith(QLatin1Char('[')))
        return {};
    const qsizetype eq = t.indexOf(QLatin1Char('='));
    return eq <= 0 ? QString() : t.left(eq).trimmed().toLower();
}

QString valueOfLine(const QString& line)
{
    QString v = line.mid(line.indexOf(QLatin1Char('=')) + 1);
    // a comment after the value ("W   ; walk") is not part of it
    for (const QChar c : {QLatin1Char(';'), QLatin1Char('#')}) {
        const qsizetype at = v.indexOf(c);
        if (at >= 0)
            v = v.left(at);
    }
    return v.trimmed();
}

}

ControlsIni ControlsIni::parse(const QString& text)
{
    ControlsIni ini;
    QString t = text;
    t.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    ini.m_lines = t.split(QLatin1Char('\n'));
    if (!ini.m_lines.isEmpty() && ini.m_lines.last().isEmpty())
        ini.m_lines.removeLast();
    return ini;
}

ControlsIni ControlsIni::read(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return parse(QString::fromUtf8(f.readAll()));
}

QString ControlsIni::text() const { return m_lines.isEmpty() ? QString() : m_lines.join(QLatin1Char('\n')) + QLatin1Char('\n'); }

int ControlsIni::lineOf(const QStringList& lines, const QString& key)
{
    const QString k = key.trimmed().toLower();
    for (int i = 0; i < lines.size(); ++i) {
        if (keyOfLine(lines.at(i)) == k)
            return i;
    }
    return -1;
}

bool ControlsIni::has(const QString& key) const { return lineOf(m_lines, key) >= 0; }

QString ControlsIni::value(const QString& key) const
{
    const int i = lineOf(m_lines, key);
    return i < 0 ? QString() : valueOfLine(m_lines.at(i));
}

void ControlsIni::set(const QString& key, const QString& value)
{
    const QString k = key.trimmed().toLower();
    const QString v = value.trimmed();
    const int i = lineOf(m_lines, k);
    if (v.isEmpty()) {
        if (i >= 0)
            m_lines.removeAt(i);
        return;
    }
    if (i >= 0) {
        const QString& line = m_lines.at(i);
        // a comment after the old value stays after the new one
        const QString rest = line.mid(line.indexOf(QLatin1Char('=')) + 1);
        qsizetype at = rest.indexOf(QLatin1Char(';'));
        const qsizetype hash = rest.indexOf(QLatin1Char('#'));
        if (hash >= 0 && (at < 0 || hash < at))
            at = hash;
        const QString trailing = at < 0 ? QString() : QStringLiteral("   ") + rest.mid(at);
        m_lines[i] = k + QStringLiteral(" = ") + v + trailing;
        return;
    }
    m_lines.append(k + QStringLiteral(" = ") + v);
}

QStringList ControlsIni::keys() const
{
    QStringList out;
    for (const QString& line : m_lines) {
        const QString k = keyOfLine(line);
        if (!k.isEmpty() && !out.contains(k))
            out.append(k);
    }
    return out;
}

bool ControlsIni::save(const QString& path, QString* error) const
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (QFileInfo::exists(path)) {
        const QString bak = path + QStringLiteral(".bak");
        QFile::remove(bak);
        if (!QFile::copy(path, bak)) {
            if (error)
                *error = XT("Could not keep a copy of %1.").arg(QDir::toNativeSeparators(path));
            return false;
        }
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(text().toUtf8()) < 0 || !out.commit()) {
        if (error)
            *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(path));
        return false;
    }
    return true;
}

QList<ControlsIni::Entry> ControlsIni::describe(const QString& exampleText)
{
    QList<Entry> out;
    QStringList help;
    const ControlsIni ini = parse(exampleText);
    for (const QString& line : ini.m_lines) {
        const QString t = line.trimmed();
        if (t.isEmpty()) {
            help.clear();
            continue;
        }
        const QString k = keyOfLine(line);
        if (k.isEmpty()) {
            if (t.startsWith(QLatin1Char(';')) || t.startsWith(QLatin1Char('#')))
                help.append(t.mid(1).trimmed());
            continue;
        }
        bool known = false;
        for (const Entry& e : out)
            known = known || e.key == k;
        if (!known)
            out.append({k, valueOfLine(line), help.join(QLatin1Char(' '))});
        help.clear();
    }
    return out;
}

bool ControlsIni::validValue(const QString& value)
{
    static const QRegularExpression one(QStringLiteral("^(?:[A-Za-z0-9_]+|-?\\d+(?:\\.\\d+)?)$"));
    const QString v = value.trimmed();
    if (v.isEmpty())
        return true;
    for (const QString& part : v.split(QLatin1Char(','))) {
        if (!one.match(part.trimmed()).hasMatch())
            return false;
    }
    return true;
}

QString ControlsIni::sharedFile(const QString& runnerDir) { return QDir(runnerDir).filePath(QStringLiteral("controls.ini")); }

QString ControlsIni::gameFile(const QString& runnerDir, const QString& titleId)
{
    return QDir(runnerDir).filePath(QStringLiteral("controls-%1.ini").arg(titleId));
}

QString ControlsIni::exampleFile(const QString& installDir)
{
    if (installDir.isEmpty())
        return {};
    for (const QString& rel : {QStringLiteral("controls.example.ini"), QStringLiteral("Larp/controls.example.ini")}) {
        const QString p = QDir(installDir).filePath(rel);
        if (QFileInfo::exists(p))
            return p;
    }
    QDirIterator it(installDir, {QStringLiteral("controls.example.ini")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        if (QDir(installDir).relativeFilePath(p).count(QLatin1Char('/')) <= 2)
            return p;
    }
    return {};
}

bool ControlsIni::ensureGameFile(const QString& path, const QString& shared)
{
    if (QFileInfo::exists(path))
        return true;
    if (!QFileInfo::exists(shared))
        return false;
    QDir().mkpath(QFileInfo(path).absolutePath());
    return QFile::copy(shared, path);
}
