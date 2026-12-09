// XSEmu Reloaded, plan 3: the session classifier and its rules (runners/diagnosis-rules.json).
#include "Diagnosis.h"

#include <QTest>

using Diagnosis::Category;

class TestDiagnosis : public QObject {
    Q_OBJECT
private slots:
    void builtInRulesLoad();
    void categories_data();
    void categories();
    void rulesThatDoNotParse();
    void nestedGroups();
};

namespace {
QVariantMap crash(const QString& module, const QVariantMap& more = {})
{
    QVariantMap f{{QStringLiteral("endedBy"), QStringLiteral("crash")},
                  {QStringLiteral("exitCode"), 3221225477u},
                  {QStringLiteral("runSeconds"), 900},
                  {QStringLiteral("crashModule"), module}};
    for (auto it = more.cbegin(); it != more.cend(); ++it)
        f.insert(it.key(), it.value());
    return f;
}
}

void TestDiagnosis::builtInRulesLoad()
{
    QString why;
    const Diagnosis::Rules rules = Diagnosis::builtIn(&why);
    QVERIFY2(why.isEmpty(), qPrintable(why));
    QVERIFY(rules.size() >= 10);
}

void TestDiagnosis::categories_data()
{
    QTest::addColumn<QVariantMap>("facts");
    QTest::addColumn<int>("category");
    QTest::addColumn<QString>("rule");
    QTest::addColumn<bool>("sure");

    QTest::newRow("device lost, heap at 512") << QVariantMap{{"endedBy", "deviceRemoved"}, {"heapAtDefault", true}}
                                              << int(Category::DeviceLost) << "device-lost-heap" << true;
    QTest::newRow("device lost in the driver") << crash("nvwgf2umx.dll") << int(Category::DeviceLost) << "device-lost" << true;
    QTest::newRow("hung code") << QVariantMap{{"endedBy", "crash"}, {"exitCode", 2289696774u}} << int(Category::DeviceLost) << "device-lost" << true;
    QTest::newRow("mod menu") << crash("xinput1_4.dll", {{"modsLoaded", "mod menu (xinput1_4.dll, shvi)"}, {"modMenuAction", "vehiculo crear"}})
                              << int(Category::ModCrash) << "mod-menu" << true;
    QTest::newRow("xinput without the mod menu is not the mod menu") << crash("xinput1_4.dll") << int(Category::Unknown) << "" << false;
    QTest::newRow("a plugin") << crash("SomePlugin.dll", {{"crashModuleIsMod", true}}) << int(Category::ModCrash) << "mod-plugin" << true;
    QTest::newRow("video memory") << crash("larp-image-0123.dll", {{"vramNearLimit", true}}) << int(Category::OutOfVram) << "out-of-video-memory" << false;
    QTest::newRow("system memory") << crash("larp-image-0123.dll", {{"ramFreeMinMb", 300}}) << int(Category::OutOfRam) << "out-of-system-memory" << false;
    QTest::newRow("ram unknown is not low") << crash("larp-image-0123.dll", {{"ramFreeMinMb", -1}}) << int(Category::GameCrash) << "game-code" << true;
    QTest::newRow("experimental, crash") << crash("larp-image-0123.dll", {{"riskyOn", true}}) << int(Category::Experimental) << "experimental-switches" << false;
    QTest::newRow("experimental, quick end") << QVariantMap{{"endedBy", "byItself"}, {"runSeconds", 40}, {"riskyOn", true}}
                                             << int(Category::Experimental) << "experimental-switches" << false;
    QTest::newRow("mod in the stack") << crash("larp-image-0123.dll", {{"stackModules", "larp-image-0123.dll shvi.dll KERNEL32.DLL"}})
                                      << int(Category::ModCrash) << "mod-in-stack" << false;
    QTest::newRow("game code") << crash("larp-image-0123.dll") << int(Category::GameCrash) << "game-code" << true;
    QTest::newRow("larp itself") << crash("larp.exe") << int(Category::LarpCrash) << "larp-itself" << true;
    QTest::newRow("larp's own dll") << crash("larp_gpu.dll") << int(Category::LarpCrash) << "larp-itself" << true;
    QTest::newRow("stopped") << QVariantMap{{"endedBy", "stopped"}, {"runSeconds", 10}} << int(Category::CleanExit) << "closed-by-player" << true;
    QTest::newRow("long clean exit") << QVariantMap{{"endedBy", "byItself"}, {"runSeconds", 3600}} << int(Category::CleanExit) << "closed-by-player" << true;
    QTest::newRow("quick clean exit") << QVariantMap{{"endedBy", "byItself"}, {"runSeconds", 30}} << int(Category::CleanExit) << "quick-clean-exit" << false;
    QTest::newRow("no evidence") << QVariantMap{{"endedBy", "crash"}, {"exitCode", 5}} << int(Category::Unknown) << "" << false;
}

void TestDiagnosis::categories()
{
    QFETCH(QVariantMap, facts);
    QFETCH(int, category);
    QFETCH(QString, rule);
    QFETCH(bool, sure);
    const Diagnosis::Result r = Diagnosis::classify(Diagnosis::builtIn(), facts);
    QCOMPARE(int(r.category), category);
    QCOMPARE(r.ruleId, rule);
    QCOMPARE(r.sure, sure);
    if (!rule.isEmpty())
        QVERIFY(!r.source.isEmpty());
}

void TestDiagnosis::rulesThatDoNotParse()
{
    QString why;
    QVERIFY(Diagnosis::load("not json", &why).isEmpty());
    QVERIFY(!why.isEmpty());
    why.clear();
    Diagnosis::load(R"({"version":1,"rules":[{"id":"x","category":"nonsense","certainty":"sure","source":"0123456789","when":{"all":[]},"offer":[]}]})", &why);
    QVERIFY(why.contains(QStringLiteral("nonsense")));
    why.clear();
    Diagnosis::load(R"({"version":1,"rules":[{"id":"x","category":"cleanExit","certainty":"sure","source":"0123456789","when":{"all":[{"fact":"nope","eq":1}]},"offer":[]}]})", &why);
    QVERIFY(why.contains(QStringLiteral("nope")));
}

void TestDiagnosis::nestedGroups()
{
    QString why;
    const Diagnosis::Rules rules = Diagnosis::load(R"({"version":1,"rules":[{"id":"n","category":"gameCrash","certainty":"possible","source":"0123456789",
        "when":{"any":[{"all":[{"fact":"runSeconds","gte":10},{"fact":"runSeconds","lt":20}]},{"fact":"crashModule","ne":"a.dll"}]},"offer":["clearCache"]}]})", &why);
    QVERIFY2(why.isEmpty(), qPrintable(why));
    QCOMPARE(Diagnosis::classify(rules, {{"runSeconds", 15}, {"crashModule", "a.dll"}}).ruleId, QStringLiteral("n"));
    QCOMPARE(Diagnosis::classify(rules, {{"runSeconds", 25}, {"crashModule", "a.dll"}}).ruleId, QString());
    QCOMPARE(Diagnosis::classify(rules, {{"runSeconds", 25}, {"crashModule", "b.dll"}}).offer, QStringList{QStringLiteral("clearCache")});
}

QTEST_GUILESS_MAIN(TestDiagnosis)
#include "tst_diagnosis.moc"
