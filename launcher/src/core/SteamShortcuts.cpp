#include "SteamShortcuts.h"

#include "Language.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace SteamShortcuts {

namespace {

constexpr char kEnd = 0x08;

bool readCString(const QByteArray& b, qsizetype* at, QString* out)
{
    const qsizetype end = b.indexOf('\0', *at);
    if (end < 0)
        return false;
    *out = QString::fromUtf8(b.constData() + *at, end - *at);
    *at = end + 1;
    return true;
}

bool readMap(const QByteArray& b, qsizetype* at, Node* map, int depth)
{
    if (depth > 32)
        return false;
    while (*at < b.size()) {
        const char type = b.at(*at);
        ++*at;
        if (type == kEnd)
            return true;
        Node n;
        if (!readCString(b, at, &n.key))
            return false;
        if (type == 0x00) {
            n.type = Node::Type::Map;
            if (!readMap(b, at, &n, depth + 1))
                return false;
        } else if (type == 0x01) {
            n.type = Node::Type::String;
            if (!readCString(b, at, &n.text))
                return false;
        } else if (type == 0x02) {
            if (*at + 4 > b.size())
                return false;
            n.type = Node::Type::Int;
            const auto* p = reinterpret_cast<const uchar*>(b.constData() + *at);
            n.number = qint32(quint32(p[0]) | quint32(p[1]) << 8 | quint32(p[2]) << 16 | quint32(p[3]) << 24);
            *at += 4;
        } else {
            return false;
        }
        map->children.append(n);
    }
    return false;
}

void writeNode(QByteArray& out, const Node& n)
{
    out.append(char(n.type));
    out.append(n.key.toUtf8());
    out.append('\0');
    switch (n.type) {
    case Node::Type::Map:
        for (const Node& c : n.children)
            writeNode(out, c);
        out.append(kEnd);
        break;
    case Node::Type::String:
        out.append(n.text.toUtf8());
        out.append('\0');
        break;
    case Node::Type::Int: {
        const quint32 v = quint32(n.number);
        out.append(char(v & 0xFF)).append(char(v >> 8 & 0xFF)).append(char(v >> 16 & 0xFF)).append(char(v >> 24 & 0xFF));
        break;
    }
    }
}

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

}

const Node* Node::child(const QString& name) const
{
    for (const Node& c : children) {
        if (c.key.compare(name, Qt::CaseInsensitive) == 0)
            return &c;
    }
    return nullptr;
}

Node* Node::child(const QString& name)
{
    for (Node& c : children) {
        if (c.key.compare(name, Qt::CaseInsensitive) == 0)
            return &c;
    }
    return nullptr;
}

QString Node::string(const QString& name) const
{
    const Node* c = child(name);
    return c && c->type == Type::String ? c->text : QString();
}

qint32 Node::integer(const QString& name) const
{
    const Node* c = child(name);
    return c && c->type == Type::Int ? c->number : 0;
}

void Node::set(const QString& name, const QString& value)
{
    Node* c = child(name);
    if (!c) {
        children.append(Node{Type::String, name, {}, 0, {}});
        c = &children.last();
    }
    c->type = Type::String;
    c->text = value;
}

void Node::set(const QString& name, qint32 value)
{
    Node* c = child(name);
    if (!c) {
        children.append(Node{Type::Int, name, {}, 0, {}});
        c = &children.last();
    }
    c->type = Type::Int;
    c->number = value;
}

bool parse(const QByteArray& bytes, Node* root)
{
    *root = Node{};
    qsizetype at = 0;
    Node top;
    if (!readMap(bytes, &at, &top, 0) || at != bytes.size() || top.children.size() != 1 || top.children.first().type != Node::Type::Map)
        return false;
    *root = top.children.first();
    return true;
}

QByteArray serialize(const Node& root)
{
    QByteArray out;
    writeNode(out, root);
    out.append(kEnd);
    return out;
}

quint32 appId(const QString& quotedExe, const QString& appName) { return crc32((quotedExe + appName).toUtf8()) | 0x80000000u; }

const Node* find(const Node& root, const QString& launchOptions)
{
    for (const Node& c : root.children) {
        if (c.type == Node::Type::Map && c.string(QStringLiteral("LaunchOptions")).trimmed() == launchOptions.trimmed())
            return &c;
    }
    return nullptr;
}

quint32 upsert(Node* root, const Shortcut& s)
{
    const quint32 id = appId(s.exe, s.appName);
    Node* entry = nullptr;
    for (Node& c : root->children) {
        if (c.type == Node::Type::Map && c.string(QStringLiteral("LaunchOptions")).trimmed() == s.launchOptions.trimmed()
            && c.string(QStringLiteral("Exe")).compare(s.exe, Qt::CaseInsensitive) == 0)
            entry = &c;
    }
    if (!entry) {
        int next = 0;
        for (const Node& c : root->children)
            next = qMax(next, c.key.toInt() + 1);
        root->children.append(Node{Node::Type::Map, QString::number(next), {}, 0, {}});
        entry = &root->children.last();
        entry->set(QStringLiteral("IsHidden"), 0);
        entry->set(QStringLiteral("AllowDesktopConfig"), 1);
        entry->set(QStringLiteral("AllowOverlay"), 1);
        entry->set(QStringLiteral("OpenVR"), 0);
        entry->set(QStringLiteral("Devkit"), 0);
        entry->set(QStringLiteral("DevkitGameID"), QString());
        entry->set(QStringLiteral("DevkitOverrideAppID"), 0);
        entry->set(QStringLiteral("LastPlayTime"), 0);
        entry->set(QStringLiteral("FlatpakAppID"), QString());
        entry->children.append(Node{Node::Type::Map, QStringLiteral("tags"), {}, 0, {}});
    }
    entry->set(QStringLiteral("appid"), qint32(id));
    entry->set(QStringLiteral("AppName"), s.appName);
    entry->set(QStringLiteral("Exe"), s.exe);
    entry->set(QStringLiteral("StartDir"), s.startDir);
    entry->set(QStringLiteral("icon"), s.icon);
    entry->set(QStringLiteral("ShortcutPath"), QString());
    entry->set(QStringLiteral("LaunchOptions"), s.launchOptions);
    return id;
}

QString steamDir()
{
#ifdef Q_OS_WIN
    const QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"), QSettings::NativeFormat);
    const QString dir = QDir::fromNativeSeparators(reg.value(QStringLiteral("SteamPath")).toString());
    return !dir.isEmpty() && QFileInfo(dir).isDir() ? QDir::cleanPath(dir) : QString();
#else
    for (const QString& d : {QDir::homePath() + QStringLiteral("/.steam/steam"), QDir::homePath() + QStringLiteral("/.local/share/Steam")}) {
        if (QFileInfo(d).isDir())
            return d;
    }
    return {};
#endif
}

QStringList users(const QString& steam)
{
    if (steam.isEmpty())
        return {};
    QList<QPair<QDateTime, QString>> found;
    const QDir userdata(QDir(steam).filePath(QStringLiteral("userdata")));
    for (const QString& id : userdata.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool number = false;
        id.toULongLong(&number);
        const QString config = userdata.filePath(id + QStringLiteral("/config"));
        if (!number || id == QLatin1String("0") || !QFileInfo(config).isDir())
            continue;
        const QFileInfo local(QDir(config).filePath(QStringLiteral("localconfig.vdf")));
        found.append({local.exists() ? local.lastModified() : QFileInfo(config).lastModified(), userdata.filePath(id)});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    QStringList out;
    for (const auto& f : found)
        out << f.second;
    return out;
}

QString playArgument(const QStringList& arguments)
{
    const qsizetype i = arguments.indexOf(QLatin1String(kPlay));
    return i >= 0 && i + 1 < arguments.size() ? arguments.at(i + 1).trimmed() : QString();
}

bool steamRunning()
{
#ifdef Q_OS_WIN
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return false;
    PROCESSENTRY32W e{};
    e.dwSize = sizeof(e);
    bool running = false;
    for (BOOL ok = Process32FirstW(snap, &e); ok && !running; ok = Process32NextW(snap, &e))
        running = _wcsicmp(e.szExeFile, L"steam.exe") == 0;
    CloseHandle(snap);
    return running;
#else
    return false;
#endif
}

bool exportGame(const QString& userDir, const Shortcut& shortcut, const Art& art, Export* done, QString* error, bool checkSteam)
{
    const auto fail = [error](const QString& why) {
        if (error)
            *error = why;
        return false;
    };
    if (checkSteam && steamRunning())
        return fail(XT("Steam is open. Close Steam (Steam \u2192 Exit), then try again: Steam rewrites its shortcuts when it quits."));
    const QString config = QDir(userDir).filePath(QStringLiteral("config"));
    if (!QFileInfo(config).isDir())
        return fail(XT("No Steam user folder at %1.").arg(QDir::toNativeSeparators(userDir)));
    const QString file = QDir(config).filePath(QStringLiteral("shortcuts.vdf"));
    Node root;
    root.key = QStringLiteral("shortcuts");
    QString backup;
    if (QFileInfo::exists(file)) {
        QFile in(file);
        if (!in.open(QIODevice::ReadOnly))
            return fail(XT("Could not read %1.").arg(QDir::toNativeSeparators(file)));
        if (!parse(in.readAll(), &root))
            return fail(XT("%1 is not in the format Steam writes, so it is left as it is.").arg(QDir::toNativeSeparators(file)));
        backup = file + QStringLiteral(".xsemu.bak");
        QFile::remove(backup);
        if (!QFile::copy(file, backup))
            return fail(XT("Could not keep a copy of %1.").arg(QDir::toNativeSeparators(file)));
    }
    const quint32 id = upsert(&root, shortcut);
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(serialize(root)) < 0 || !out.commit())
        return fail(XT("Could not write %1.").arg(QDir::toNativeSeparators(file)));

    int copied = 0;
    const QString grid = QDir(config).filePath(QStringLiteral("grid"));
    QDir().mkpath(grid);
    const auto put = [&](const QString& from, const QString& name) {
        if (from.isEmpty() || !QFileInfo::exists(from))
            return;
        const QString ext = QFileInfo(from).suffix().isEmpty() ? QStringLiteral("png") : QFileInfo(from).suffix().toLower();
        const QString to = QDir(grid).filePath(name + QLatin1Char('.') + ext);
        QFile::remove(to);
        if (QFile::copy(from, to))
            ++copied;
    };
    const QString n = QString::number(id);
    put(art.grid, n + QLatin1Char('p'));
    put(art.hero, n + QStringLiteral("_hero"));
    put(art.logo, n + QStringLiteral("_logo"));
    if (done)
        *done = {file, backup, id, copied};
    return true;
}

}
