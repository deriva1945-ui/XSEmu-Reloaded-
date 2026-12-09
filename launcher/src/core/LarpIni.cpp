#include "LarpIni.h"
#include "core/Language.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QRegularExpression>
#include <QStringDecoder>

namespace {

bool startsWithComment(const QString& t)
{
    return t.startsWith(QLatin1Char(';')) || t.startsWith(QLatin1Char('#'));
}

// a line's key and value, when it is a `key = value` line (larp's entry())
bool entry(const QString& line, QString* key, QString* value)
{
    const QString t = line.trimmed();
    if (t.isEmpty() || startsWithComment(t) || t.startsWith(QLatin1Char('[')))
        return false;
    const qsizetype eq = t.indexOf(QLatin1Char('='));
    if (eq < 0)
        return false;
    if (key)
        *key = t.left(eq).trimmed();
    if (value) {
        QString v = t.mid(eq + 1);
        const qsizetype c = v.indexOf(QRegularExpression(QStringLiteral("[;#]")));
        if (c >= 0)
            v.truncate(c);
        *value = v.trimmed();
    }
    return true;
}

// a `key = value` line's inline comment, from its `;` or `#` on, trailing spaces left out
QString inlineComment(const QString& line)
{
    const qsizetype eq = line.indexOf(QLatin1Char('='));
    if (eq < 0)
        return {};
    const QString value = line.mid(eq + 1);
    const qsizetype c = value.indexOf(QRegularExpression(QStringLiteral("[;#]")));
    if (c < 0)
        return {};
    QString out = value.mid(c);
    while (!out.isEmpty() && out.back().isSpace())
        out.chop(1);
    return out;
}

bool sameKey(const QString& a, const QString& b) { return a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0; }

}

std::optional<LarpIni> LarpIni::load(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.exists()) {
        if (error)
            *error = XT("%1 is not there.").arg(QDir::toNativeSeparators(path));
        return std::nullopt;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = XT("%1 could not be read: %2").arg(QDir::toNativeSeparators(path), f.errorString());
        return std::nullopt;
    }
    const QByteArray bytes = f.readAll();
    QString text;
    if (bytes.startsWith("\xff\xfe") || bytes.startsWith("\xfe\xff")) {
        QStringDecoder decode(bytes.startsWith("\xff\xfe") ? QStringDecoder::Utf16LE : QStringDecoder::Utf16BE);
        text = decode(bytes.mid(2));
    } else {
        QStringDecoder decode(QStringDecoder::Utf8);
        text = decode(bytes.startsWith("\xef\xbb\xbf") ? bytes.mid(3) : bytes);
    }
    LarpIni ini;
    ini.m_newline = text.contains(QLatin1String("\r\n")) ? QStringLiteral("\r\n") : QStringLiteral("\n");
    ini.m_finalNewline = text.isEmpty() || text.endsWith(QLatin1Char('\n'));
    QString body = text;
    if (ini.m_finalNewline && !body.isEmpty())
        body.chop(body.endsWith(ini.m_newline) ? ini.m_newline.size() : 1);
    ini.m_lines = body.isEmpty() ? QStringList() : body.split(ini.m_newline);
    return ini;
}

int LarpIni::lineOf(const QString& key) const
{
    for (int i = int(m_lines.size()) - 1; i >= 0; --i) {
        QString k;
        if (entry(m_lines[i], &k, nullptr) && sameKey(k, key))
            return i;
    }
    return -1;
}

bool LarpIni::has(const QString& key) const { return lineOf(key) >= 0; }

QString LarpIni::value(const QString& section, const QString& key) const
{
    Q_UNUSED(section) // larp finds a key by its last line, in any section
    const int i = lineOf(key);
    if (i < 0)
        return {};
    QString v;
    entry(m_lines[i], nullptr, &v);
    return v;
}

void LarpIni::set(const QString& section, const QString& key, const QString& value)
{
    const QString line = QStringLiteral("%1 = %2").arg(key.trimmed(), value);
    if (const int i = lineOf(key); i >= 0) {
        const QString comment = inlineComment(m_lines[i]);
        m_lines[i] = comment.isEmpty() ? line : line + QLatin1Char(' ') + comment;
        return;
    }
    int start = -1; // the section's header, or -1: the file's start (no section)
    int end = int(m_lines.size());
    if (!section.isEmpty()) {
        const QString header = QStringLiteral("[%1]").arg(section);
        for (int i = 0; i < m_lines.size(); ++i) {
            if (m_lines[i].trimmed().compare(header, Qt::CaseInsensitive) == 0) {
                start = i;
                break;
            }
        }
        if (start < 0) {
            m_lines << QString() << header << line;
            return;
        }
    }
    for (int i = start + 1; i < m_lines.size(); ++i) {
        if (m_lines[i].trimmed().startsWith(QLatin1Char('['))) {
            end = i;
            break;
        }
    }
    int after = start;
    for (int i = end - 1; i > start; --i) {
        if (entry(m_lines[i], nullptr, nullptr)) {
            after = i;
            break;
        }
    }
    if (section.isEmpty() && after < 0)
        after = end - 1; // a file without section and without entries: at its end
    m_lines.insert(after + 1, line);
}

QString LarpIni::text() const
{
    QString out = m_lines.join(m_newline);
    if (m_finalNewline && !m_lines.isEmpty())
        out += m_newline;
    return out;
}

bool LarpIni::save(const QString& path, QString* error) const
{
    const QString backup = path + QStringLiteral(".bak");
    if (QFileInfo::exists(path)) {
        if (QFileInfo::exists(backup)) {
            QFile::setPermissions(backup, QFile::permissions(backup) | QFile::WriteOwner | QFile::WriteUser);
            QFile::remove(backup);
        }
        if (!QFile::copy(path, backup)) {
            if (error)
                *error = XT("A copy of %1 could not be made before changing it.").arg(QDir::toNativeSeparators(path));
            return false;
        }
        QFile::setPermissions(backup, QFile::permissions(backup) | QFile::WriteOwner | QFile::WriteUser);
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(text().toUtf8()) < 0 || !f.commit()) {
        if (error)
            *error = XT("%1 could not be written: %2").arg(QDir::toNativeSeparators(path), f.errorString());
        return false;
    }
    return true;
}
