#include "Language.h"

// XSEmu Reloaded (2026-12-07). See Language.h.

#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QTranslator>

static void initI18nResources() { Q_INIT_RESOURCE(i18n); }

namespace {

QString g_current = QStringLiteral("en");

// A translator over one language's JSON file: the English text is the key, whatever its context.
class JsonTranslator : public QTranslator {
public:
    bool load(const QString& code)
    {
        QFile f(QStringLiteral(":/i18n/%1.json").arg(code));
        if (!f.open(QIODevice::ReadOnly))
            return false;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        for (auto it = o.begin(); it != o.end(); ++it) {
            const QString text = it.value().toString();
            if (!text.isEmpty() && !it.key().startsWith(QLatin1Char('@')))
                m_texts.insert(it.key(), text);
        }
        return true;
    }
    bool isEmpty() const override { return m_texts.isEmpty(); }
    QString translate(const char* context, const char* sourceText, const char* disambiguation, int n) const override
    {
        Q_UNUSED(context);
        Q_UNUSED(disambiguation);
        Q_UNUSED(n);
        if (!sourceText)
            return {};
        return m_texts.value(QString::fromUtf8(sourceText));
    }

private:
    QHash<QString, QString> m_texts;
};

}

namespace Language {

const QList<Info>& all()
{
    static const QList<Info> list = {
        {QStringLiteral("es"), QStringLiteral("Español (España)"), QStringLiteral("es_ES"), QStringLiteral("es")},
        {QStringLiteral("es-mx"), QStringLiteral("Español (México)"), QStringLiteral("es_MX"), QStringLiteral("es")},
        {QStringLiteral("en"), QStringLiteral("English"), QStringLiteral("en_US"), QStringLiteral("en")},
        {QStringLiteral("fr"), QStringLiteral("Français"), QStringLiteral("fr_FR"), QStringLiteral("fr")},
        {QStringLiteral("de"), QStringLiteral("Deutsch"), QStringLiteral("de_DE"), QStringLiteral("de")},
        {QStringLiteral("it"), QStringLiteral("Italiano"), QStringLiteral("it_IT"), QStringLiteral("it")},
        {QStringLiteral("pt-br"), QStringLiteral("Português (Brasil)"), QStringLiteral("pt_BR"), QStringLiteral("pt-BR")},
        {QStringLiteral("pl"), QStringLiteral("Polski"), QStringLiteral("pl_PL"), QStringLiteral("pl")},
        {QStringLiteral("ru"), QStringLiteral("Русский"), QStringLiteral("ru_RU"), QStringLiteral("ru")},
        {QStringLiteral("ja"), QStringLiteral("日本語"), QStringLiteral("ja_JP"), QString()},
        {QStringLiteral("ko"), QStringLiteral("한국어"), QStringLiteral("ko_KR"), QString()},
        {QStringLiteral("zh-hans"), QStringLiteral("简体中文"), QStringLiteral("zh_CN"), QStringLiteral("zh-CN")},
        {QStringLiteral("zh-hant"), QStringLiteral("繁體中文"), QStringLiteral("zh_TW"), QStringLiteral("zh-TW")},
    };
    return list;
}

const Info* find(const QString& code)
{
    for (const Info& info : all()) {
        if (info.code.compare(code.trimmed(), Qt::CaseInsensitive) == 0)
            return &info;
    }
    return nullptr;
}

QString systemCode()
{
    const QLocale system = QLocale::system();
    switch (system.language()) {
    case QLocale::Spanish:
        // Spain keeps Castilian; Mexico and the rest of the Americas get the Latin American one
        return system.territory() == QLocale::Spain || system.territory() == QLocale::AnyTerritory ? QStringLiteral("es") : QStringLiteral("es-mx");
    case QLocale::English: return QStringLiteral("en");
    case QLocale::French: return QStringLiteral("fr");
    case QLocale::German: return QStringLiteral("de");
    case QLocale::Italian: return QStringLiteral("it");
    case QLocale::Portuguese: return QStringLiteral("pt-br");
    case QLocale::Polish: return QStringLiteral("pl");
    case QLocale::Russian: return QStringLiteral("ru");
    case QLocale::Japanese: return QStringLiteral("ja");
    case QLocale::Korean: return QStringLiteral("ko");
    case QLocale::Chinese:
        return system.script() == QLocale::TraditionalChineseScript || system.territory() == QLocale::Taiwan
                       || system.territory() == QLocale::HongKong || system.territory() == QLocale::Macao
                   ? QStringLiteral("zh-hant")
                   : QStringLiteral("zh-hans");
    default: return QStringLiteral("en");
    }
}

QString resolve(const QString& chosen)
{
    if (const Info* info = find(chosen))
        return info->code;
    return systemCode();
}

QString install(QCoreApplication& app, const QString& chosen)
{
    initI18nResources();
    const QString code = resolve(chosen);
    const Info* info = find(code);
    if (info)
        QLocale::setDefault(QLocale(info->locale));
    if (code != QLatin1String("en")) {
        auto* translator = new JsonTranslator;
        if (translator->load(code) && !translator->isEmpty()) {
            translator->setParent(&app);
            app.installTranslator(translator);
        } else {
            delete translator;
        }
    }
    g_current = code;
    return code;
}

QString current() { return g_current; }

QPair<int, int> coverage(const QString& code)
{
    initI18nResources();
    QFile f(QStringLiteral(":/i18n/%1.json").arg(code));
    if (!f.open(QIODevice::ReadOnly))
        return {0, 0};
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    int done = 0, total = 0;
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (it.key().startsWith(QLatin1Char('@')))
            continue;
        ++total;
        if (!it.value().toString().isEmpty())
            ++done;
    }
    return {done, total};
}

}
