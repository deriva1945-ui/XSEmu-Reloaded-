// XSEmu Reloaded, plan 5: the settings Analyze my PC proposes (runners/tuning-rules.json, TuningRules).
#include "AppSettings.h"
#include "Runner.h"
#include "TuningRules.h"

#include <QJsonObject>
#include <QTest>

using TuningRules::Inputs;
using TuningRules::Proposal;

class TestTuningRules : public QObject {
    Q_OBJECT
private slots:
    void builtInRulesLoad();
    void rulesThatDoNotParse();
    void factsFromTheScan();
    void unknownFactsProposeNothing();
    void smallCardOnNvidia();
    void amdRunnerHasNoNvidiaStep();
    void nothingWhenAlreadySet();
    void dismissedUntilANewRevision();
    void fitDisplayAndFpsFit();
    void frameRateFromSessions();
    void adviceChangesNothing();
    void presetsNeverHoldHighRisk();
};

namespace {
constexpr quint64 kGiB = 1024ull * 1024 * 1024;

const RunnerSpec* larp()
{
    const RunnerSpec* r = Runners::find(QStringLiteral("larp"));
    Q_ASSERT(r);
    return r;
}

// A well-provisioned PC with every scan fact known and nothing to propose but what each test adds
Inputs goodPc(const RunnerSpec* runner = larp())
{
    Inputs in;
    in.scanned = true;
    in.gpuVendorId = GameTuning::kVendorNvidia;
    in.vramBytes = 16 * kGiB;
    in.ramBytes = 64 * kGiB;
    in.scan.display.width = 2560;
    in.scan.display.height = 1440;
    in.scan.display.refreshHz = 144;
    in.scan.display.hdr = PcScan::Tri::No;
    in.scan.nvidiaProfile = PcScan::Tri::Yes;
    in.scan.hags = PcScan::Tri::Yes;
    in.scan.gameMode = PcScan::Tri::Yes;
    in.scan.powerPlanGuid = QStringLiteral("381b4222-f694-41f0-9685-ff5bb260df2e");
    in.scan.ram.ratedMts = 6000;
    in.scan.ram.configuredMts = 6000;
    in.scan.gameDisk.freeBytes = qint64(500) * qint64(kGiB);
    in.scan.gameDisk.ssd = PcScan::Tri::Yes;
    in.runner = runner;
    in.barAutoHide = true;
    return in;
}

QStringList ids(const QList<Proposal>& ps)
{
    QStringList out;
    for (const Proposal& p : ps)
        out << p.rule.id;
    return out;
}

const Proposal* byId(const QList<Proposal>& ps, const QString& id)
{
    for (const Proposal& p : ps) {
        if (p.rule.id == id)
            return &p;
    }
    return nullptr;
}

QJsonObject report(double fps)
{
    return QJsonObject{{QStringLiteral("fpsAverage"), fps}};
}
}

void TestTuningRules::builtInRulesLoad()
{
    QString why;
    const TuningRules::Rules& rules = TuningRules::builtIn(&why);
    QVERIFY2(why.isEmpty(), qPrintable(why));
    QVERIFY(rules.size() >= 10);
}

void TestTuningRules::rulesThatDoNotParse()
{
    QString why;
    QVERIFY(TuningRules::load("not json", &why).isEmpty());
    QVERIFY(!why.isEmpty());
    const QByteArray unknownFact = R"({"version":1,"rules":[{"id":"x","revision":1,"certainty":"sure",
        "source":"a long enough source","why":"a long enough reason","risk":"low",
        "when":{"all":[{"fact":"nope","eq":1}]},"change":{"kind":"advice"},"label":"Something"}]})";
    QVERIFY(TuningRules::load(unknownFact, &why).isEmpty());
    QVERIFY(why.contains(QLatin1String("nope")));
    const QByteArray highInPreset = R"({"version":1,"rules":[{"id":"x","revision":1,"certainty":"sure",
        "source":"a long enough source","why":"a long enough reason","risk":"high","presets":["stable"],
        "when":{"all":[{"fact":"ramGiB","gte":1}]},"change":{"kind":"option","key":"preload","value":false}}]})";
    QVERIFY(TuningRules::load(highInPreset, &why).isEmpty());
    QVERIFY(why.contains(QLatin1String("high-risk")));
}

void TestTuningRules::factsFromTheScan()
{
    Inputs in = goodPc();
    in.scan.powerPlanGuid = QStringLiteral("a1841308-3542-4fcb-a0c1-bf6a7d4f0e5b");
    in.scan.ram.configuredMts = 4800;
    in.scan.gameDisk.ssd = PcScan::Tri::No;
    const QVariantMap f = TuningRules::facts(in);
    QCOMPARE(f.value("gpuVendor").toString(), QStringLiteral("nvidia"));
    QCOMPARE(f.value("vramGiB").toDouble(), 16.0);
    QCOMPARE(f.value("powerSaver").toBool(), true);
    QCOMPARE(f.value("ramBelowRated").toBool(), true);
    QCOMPARE(f.value("diskHdd").toBool(), true);
    QCOMPARE(f.value("nvidiaProfile").toString(), QStringLiteral("yes"));
    QCOMPARE(f.value("console").toString(), QStringLiteral("lockhart"));
    QCOMPARE(f.value("option.skipIntro").toBool(), true);
    QCOMPARE(f.value("setting.frameRate").toString(), QString());
    QCOMPARE(f.value("frameRateTarget").toInt(), 60);
    QCOMPARE(f.value("fpsSessions").toInt(), 0);
    QVERIFY(!f.contains("fpsLowRatio"));
}

void TestTuningRules::unknownFactsProposeNothing()
{
    // No scan and no GPU: nothing about the PC is guessed
    Inputs in;
    in.runner = larp();
    QCOMPARE(ids(TuningRules::propose(TuningRules::builtIn(), in)), QStringList());
}

void TestTuningRules::smallCardOnNvidia()
{
    Inputs in = goodPc();
    in.vramBytes = 8 * kGiB;
    in.scan.nvidiaProfile = PcScan::Tri::No;
    const QList<Proposal> ps = TuningRules::propose(TuningRules::builtIn(), in);
    const QStringList got = ids(ps);
    QVERIFY2(got.contains("nvidia-profile"), qPrintable(got.join(',')));
    QVERIFY(got.contains("vram-kept-mips"));
    QVERIFY(got.contains("vram-stream-budget"));
    // the console is Series S already: nothing to change there
    QVERIFY(!got.contains("vram-console"));
    const Proposal* mips = byId(ps, "vram-kept-mips");
    QCOMPARE(mips->change.key, QStringLiteral("keptMips"));
    QCOMPARE(mips->change.value.toString(), QStringLiteral("512"));
    QCOMPARE(mips->from, QStringLiteral("Default"));
    QCOMPARE(mips->to, QStringLiteral("512"));
    const Proposal* budget = byId(ps, "vram-stream-budget");
    QCOMPARE(budget->change.key, AppSettings::gameOptionKey("larp", "streamBudget"));
    QCOMPARE(budget->change.value.toBool(), true);
    QCOMPARE(byId(ps, "nvidia-profile")->stepKey, QStringLiteral("nvidiaProfile"));

    in.overrides.insert("device_type", "anaconda");
    QVERIFY(ids(TuningRules::propose(TuningRules::builtIn(), in)).contains("vram-console"));
}

void TestTuningRules::amdRunnerHasNoNvidiaStep()
{
    Inputs in = goodPc(Runners::find(QStringLiteral("larp-amd")));
    QVERIFY(in.runner);
    in.gpuVendorId = GameTuning::kVendorAmd;
    in.options.insert("mfgUnlocker", true); // larp-amd has no such switch
    const QStringList got = ids(TuningRules::propose(TuningRules::builtIn(), in));
    QVERIFY(!got.contains("nvidia-profile"));
    QVERIFY(!got.contains("mfg-not-nvidia"));

    Inputs onLarp = goodPc();
    onLarp.gpuVendorId = GameTuning::kVendorAmd;
    onLarp.options.insert("mfgUnlocker", true);
    QVERIFY(ids(TuningRules::propose(TuningRules::builtIn(), onLarp)).contains("mfg-not-nvidia"));
}

void TestTuningRules::nothingWhenAlreadySet()
{
    Inputs in = goodPc();
    in.vramBytes = 8 * kGiB;
    in.overrides.insert("keptMips", "512");
    in.options.insert("streamBudget", true);
    const QStringList got = ids(TuningRules::propose(TuningRules::builtIn(), in));
    QVERIFY(!got.contains("vram-kept-mips"));
    QVERIFY(!got.contains("vram-stream-budget"));
    QCOMPARE(TuningRules::propose(TuningRules::builtIn(), goodPc()).size(), 0);
}

void TestTuningRules::dismissedUntilANewRevision()
{
    Inputs in = goodPc();
    in.barAutoHide = false;
    const TuningRules::Rules& rules = TuningRules::builtIn();
    const QList<Proposal> ps = TuningRules::propose(rules, in);
    const Proposal* bar = byId(ps, "bar-auto-hide");
    QVERIFY(bar);
    QCOMPARE(bar->appKey, QStringLiteral("windowBarAutoHide"));
    QCOMPARE(bar->appValue.toBool(), true);
    const QString key = bar->rule.dismissKey();
    QVERIFY(!ids(TuningRules::propose(rules, in, {key})).contains("bar-auto-hide"));
    TuningRules::Rules newer = rules;
    for (TuningRules::Rule& r : newer) {
        if (r.id == QLatin1String("bar-auto-hide"))
            ++r.revision;
    }
    QVERIFY(ids(TuningRules::propose(newer, in, {key})).contains("bar-auto-hide"));
}

void TestTuningRules::fitDisplayAndFpsFit()
{
    const QStringList res{"", "3840x2160", "2560x1440", "1920x1080", "1280x720"};
    QCOMPARE(TuningRules::fitDisplay(2560, 1440, res), QStringLiteral("2560x1440"));
    QCOMPARE(TuningRules::fitDisplay(1920, 1200, res), QStringLiteral("1920x1080"));
    QCOMPARE(TuningRules::fitDisplay(800, 600, res), QString());
    const QStringList fps{"", "30", "40", "60"};
    QCOMPARE(TuningRules::fpsFit({report(44), report(52)}, fps), QStringLiteral("40"));
    QCOMPARE(TuningRules::fpsFit({report(25)}, fps), QStringLiteral("30"));
    QCOMPARE(TuningRules::fpsFit({}, fps), QString());

    Inputs in = goodPc();
    in.scan.display.width = 1920;
    in.scan.display.height = 1080;
    in.overrides.insert("resolution", "2560x1440");
    const QList<Proposal> ps = TuningRules::propose(TuningRules::builtIn(), in);
    const Proposal* r = byId(ps, "resolution-above-display");
    QVERIFY(r);
    QCOMPARE(r->change.value.toString(), QStringLiteral("1920x1080"));
}

void TestTuningRules::frameRateFromSessions()
{
    Inputs in = goodPc();
    in.reports = {report(41), report(39)};
    QList<Proposal> ps = TuningRules::propose(TuningRules::builtIn(), in);
    const Proposal* fr = byId(ps, "frame-rate-fit");
    QVERIFY2(fr, qPrintable(ids(ps).join(',')));
    QCOMPARE(fr->change.key, QStringLiteral("frameRate"));
    QCOMPARE(fr->change.value.toString(), QStringLiteral("30"));
    // one session is not enough, and a run that keeps up proposes nothing
    in.reports = {report(30)};
    QVERIFY(!ids(TuningRules::propose(TuningRules::builtIn(), in)).contains("frame-rate-fit"));
    in.reports = {report(59), report(58)};
    QVERIFY(!ids(TuningRules::propose(TuningRules::builtIn(), in)).contains("frame-rate-fit"));
}

void TestTuningRules::adviceChangesNothing()
{
    Inputs in = goodPc();
    in.scan.gameMode = PcScan::Tri::No;
    in.scan.hags = PcScan::Tri::No;
    in.scan.gameDisk.freeBytes = qint64(10) * qint64(kGiB);
    const QList<Proposal> ps = TuningRules::propose(TuningRules::builtIn(), in);
    QCOMPARE(ids(ps), (QStringList{"advice-disk-space", "advice-game-mode", "advice-hags"}));
    for (const Proposal& p : ps) {
        QVERIFY(p.advice());
        QVERIFY(p.change.key.isEmpty());
        QVERIFY(p.from.isEmpty());
        QVERIFY(!p.label.isEmpty());
        QVERIFY(!p.why.isEmpty());
        QVERIFY(p.rule.presets.isEmpty());
    }
}

void TestTuningRules::presetsNeverHoldHighRisk()
{
    for (const TuningRules::Rule& r : TuningRules::builtIn()) {
        if (r.risk == TuningRules::Risk::High)
            QVERIFY2(r.presets.isEmpty(), qPrintable(r.id));
    }
}

QTEST_GUILESS_MAIN(TestTuningRules)
#include "tst_tuningrules.moc"
