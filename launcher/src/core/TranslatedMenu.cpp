#include "TranslatedMenu.h"

#include "CopyVerify.h"
#include "Language.h"
#include "Paths.h"
#include "Runner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace TranslatedMenu {

namespace {

QString kept() { return QString::fromLatin1(kProgram); }

bool matches(const QString& path, const Package& package)
{
    return QFileInfo(path).size() == package.bytes && CopyVerify::sha256(path).toLower() == package.sha256;
}

} // namespace

QString Package::program() const { return QDir(dir).filePath(kept()); }

Package carried(const QString& runnerId)
{
    Package p;
    if (!runnerId.startsWith(QLatin1String("vodka")))
        return p;
    const QString root = qEnvironmentVariable("XSEMU_F10_DIR", QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("f10")));
    p.dir = QDir(root).filePath(runnerId);
    QFile f(QDir(p.dir).filePath(QStringLiteral("paquete.json")));
    if (!f.open(QIODevice::ReadOnly) || !QFileInfo(p.program()).isFile())
        return p;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o.value(QLatin1String("runner")).toString() != runnerId)
        return p;
    p.version = o.value(QLatin1String("version")).toString();
    p.bytes = o.value(QLatin1String("bytes")).toInteger(-1);
    p.sha256 = o.value(QLatin1String("sha256")).toString().toLatin1().toLower();
    return p;
}

bool hides(const QString& runnerId, const QString& optionKey)
{
    return optionKey == QLatin1String(kOption) && !carried(runnerId).valid();
}

QString unavailable(const QString& runnerId, const QString& installedVersion)
{
    const Package p = carried(runnerId);
    if (!p.valid())
        return XT("This copy of the launcher does not carry the translated program.");
    if (installedVersion.isEmpty())
        return XT("It works with %1, once it is installed.").arg(p.version);
    if (installedVersion.compare(p.version, Qt::CaseInsensitive) != 0)
        return XT("It works with %1 only and you have %2, so the original program runs, with its menu in English.").arg(p.version, installedVersion);
    return {};
}

Choice choose(const RunnerSpec& spec, const QString& program, const QString& installedVersion, const QHash<QString, bool>& choices)
{
    Choice c{program, false, {}};
    const RunnerSpec::Option* option = nullptr;
    for (const RunnerSpec::Option& o : spec.options) {
        if (o.key == QLatin1String(kOption))
            option = &o;
    }
    if (!option || program.isEmpty())
        return c;
    const QString beside = QFileInfo(program).absoluteDir().filePath(kept());
    const bool on = RunnerSpec::optionOn(*option, choices);
    const QString why = on ? unavailable(spec.id, installedVersion) : QString();
    if (!on || !why.isEmpty()) {
        QFile::remove(beside); // the launcher's own file, by its name
        c.note = why;
        return c;
    }
    const Package p = carried(spec.id);
    if (!matches(beside, p)) {
        const QString fresh = beside + QStringLiteral(".new");
        QFile::remove(fresh);
        if (!QFile::copy(p.program(), fresh) || !matches(fresh, p) || (QFileInfo::exists(beside) && !QFile::remove(beside))
            || !QFile::rename(fresh, beside)) {
            QFile::remove(fresh);
            c.note = XT("The program with the translated F10 menu could not be put in place, so the original runs.");
            return c;
        }
    }
    c.program = beside;
    c.translated = true;
    return c;
}

void addEnvironment(const Choice& choice, QProcessEnvironment* environment)
{
    const QString name = QStringLiteral("LARP_OVERLAY_LANG");
    if (!choice.translated || !environment || !environment->value(name).isEmpty())
        return;
    const Language::Info* info = Language::find(Language::current());
    environment->insert(name, info ? QString(info->locale).replace(QLatin1Char('_'), QLatin1Char('-')) : QStringLiteral("en-US"));
}

bool placed()
{
    for (const char* id : {"vodka", "vodka-rdna"}) {
        const RunnerSpec* spec = Runners::find(QString::fromLatin1(id));
        const QString app = spec ? spec->installDir() : QDir(Paths::runnerDir(QString::fromLatin1(id))).filePath(QStringLiteral("app"));
        if (QFileInfo::exists(QDir(app).filePath(kept())))
            return true;
    }
    return false;
}

}
