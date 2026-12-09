// XSEmu Reloaded, plan 5: "Reloaded has analyzed your PC" (TuningPanel) in Analyze my PC's dialog.
#include "AppSettings.h"
#include "GameTuning.h"
#include "Runner.h"
#include "RunnerSetup.h"
#include "TuningLog.h"
#include "TuningRules.h"
#include "pages/TuningPanel.h"
#include "widgets/Button.h"
#include "widgets/Toggle.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

namespace {
constexpr quint64 kGiB = 1024ull * 1024 * 1024;
const QString kTitle = QStringLiteral("1234ABCD");
} // namespace

class TestTuningPanel : public QObject {
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void recommendedStartOnAndPresetsSwitch();
    void applyThenPutBack();
    void dismissAndNotNow();
    void nvidiaStepRunsThroughRunnerSetupAndUndoes();

private:
    TuningRules::Inputs inputs() const;
    TuningPanel* panel();
    template <typename T> T* find(const QString& name) { return m_panel->findChild<T*>(name); }

    QTemporaryDir* m_dir = nullptr;
    AppSettings* m_settings = nullptr;
    RunnerSetup* m_setup = nullptr;
    TuningLog::Log* m_log = nullptr;
    TuningPanel* m_panel = nullptr;
    const RunnerSpec* m_runner = nullptr; // null: larp from the catalog
    bool m_profileSet = true;
};

TuningRules::Inputs TestTuningPanel::inputs() const
{
    const RunnerSpec* larp = m_runner ? m_runner : Runners::find(QStringLiteral("larp"));
    TuningRules::Inputs in;
    in.scanned = true;
    in.gpuVendorId = GameTuning::kVendorNvidia;
    in.vramBytes = 8 * kGiB; // a small card: the memory rules hold
    in.ramBytes = 64 * kGiB;
    in.scan.display.width = 2560;
    in.scan.display.height = 1440;
    in.scan.display.refreshHz = 144;
    in.scan.display.hdr = PcScan::Tri::Yes; // HDR on with larp's switch off: Maximum quality only
    in.scan.nvidiaProfile = m_profileSet ? PcScan::Tri::Yes : PcScan::Tri::No;
    in.scan.hags = PcScan::Tri::Yes;
    in.scan.gameMode = PcScan::Tri::No; // advice
    in.scan.powerPlanGuid = QStringLiteral("381b4222-f694-41f0-9685-ff5bb260df2e");
    in.scan.gameDisk.freeBytes = qint64(500) * qint64(kGiB);
    in.scan.gameDisk.ssd = PcScan::Tri::Yes;
    in.runner = larp;
    in.options = m_settings->runnerOptions(larp->id, kTitle);
    in.overrides = m_settings->gameOverrides(kTitle);
    in.barAutoHide = m_settings->windowGameBarAutoHide();
    return in;
}

TuningPanel* TestTuningPanel::panel()
{
    m_panel = new TuningPanel(*m_settings, *m_setup, *m_log, kTitle, [this] { return inputs(); });
    m_panel->resize(620, 800);
    m_panel->show();
    return m_panel;
}

void TestTuningPanel::init()
{
    m_dir = new QTemporaryDir;
    m_settings = new AppSettings(m_dir->filePath("s.ini"));
    m_settings->setWindowGameBarAutoHide(false);
    m_setup = new RunnerSetup(*m_settings);
    m_log = new TuningLog::Log(m_dir->filePath("tuning-log.json"));
    m_runner = nullptr;
    m_profileSet = true;
}

void TestTuningPanel::cleanup()
{
    delete m_panel;
    m_panel = nullptr;
    delete m_log;
    delete m_setup;
    delete m_settings;
    delete m_dir;
}

void TestTuningPanel::recommendedStartOnAndPresetsSwitch()
{
    panel();
    const QStringList on = m_panel->selected();
    QVERIFY2(on.contains("vram-kept-mips"), qPrintable(on.join(',')));
    QVERIFY(on.contains("vram-stream-budget"));
    QVERIFY(on.contains("bar-auto-hide"));
    QVERIFY(!on.contains("hdr-display"));
    QVERIFY(find<Toggle>("tuningPick:hdr-display"));
    QVERIFY(!find<Toggle>("tuningPick:hdr-display")->isChecked());
    QVERIFY(find<QWidget>("tuningAdvice:advice-game-mode")); // advice has no switch
    QVERIFY(!find<Toggle>("tuningPick:advice-game-mode"));

    m_panel->choosePreset("quality");
    QVERIFY(m_panel->selected().contains("hdr-display"));
    QVERIFY(!m_panel->selected().contains("vram-stream-budget")); // not in Maximum quality
    m_panel->choosePreset("stable");
    QVERIFY(!m_panel->selected().contains("hdr-display"));
    QVERIFY(m_panel->selected().contains("vram-stream-budget"));

    // a switch the player turns off stays off
    m_panel->choosePreset(QString());
    Toggle* mips = find<Toggle>("tuningPick:vram-kept-mips");
    QVERIFY(mips);
    mips->click();
    QVERIFY(!m_panel->selected().contains("vram-kept-mips"));
    QVERIFY(m_settings->gameOverrides(kTitle).isEmpty()); // nothing applied without Apply
}

void TestTuningPanel::applyThenPutBack()
{
    panel();
    find<Toggle>("tuningPick:vram-stream-budget")->click(); // leave this one as it is
    Button* apply = find<Button>("tuningApply");
    QVERIFY(apply);
    apply->click();
    QTRY_COMPARE(m_settings->gameOverrides(kTitle).value("keptMips").toString(), QStringLiteral("512"));
    QVERIFY(m_settings->windowGameBarAutoHide());
    QVERIFY(!m_settings->gameOverrides(kTitle).contains(AppSettings::gameOptionKey("larp", "streamBudget")));
    QCOMPARE(m_log->entries(kTitle).size(), 2);
    // what was applied is no longer proposed; what was left still is
    QTRY_VERIFY(!find<Toggle>("tuningPick:vram-kept-mips"));
    QVERIFY(find<Toggle>("tuningPick:vram-stream-budget"));

    const QString batch = m_log->entries(kTitle).first().batch;
    Button* putBack = nullptr;
    QTRY_VERIFY((putBack = find<Button>("tuningUndoBatch:" + batch)));
    putBack->click();
    QTRY_VERIFY(!m_settings->gameOverrides(kTitle).contains("keptMips"));
    QVERIFY(!m_settings->windowGameBarAutoHide());
    for (const TuningLog::Entry& e : m_log->entries(kTitle))
        QVERIFY(e.undone);
    QTRY_VERIFY(find<Toggle>("tuningPick:vram-kept-mips")); // proposed again
}

void TestTuningPanel::dismissAndNotNow()
{
    panel();
    Button* dismiss = find<Button>("tuningDismiss:hdr-display");
    QVERIFY(dismiss);
    dismiss->click();
    QTRY_VERIFY(!find<Toggle>("tuningPick:hdr-display"));
    QCOMPARE(m_log->dismissed(kTitle), QStringList{"hdr-display@1"});

    find<Toggle>("tuningPick:vram-stream-budget")->click(); // left for later
    find<Button>("tuningApply")->click();
    QTRY_COMPARE(m_log->entries(kTitle).size(), 2);
    Button* later = nullptr;
    QTRY_VERIFY((later = find<Button>("tuningLater")));
    QVERIFY(find<Toggle>("tuningPick:vram-stream-budget"));
    later->click();
    QTRY_VERIFY(!find<Button>("tuningApply"));
    QVERIFY(!find<Toggle>("tuningPick:vram-stream-budget"));
    // the log stays, with its way back
    QVERIFY(find<Button>("tuningUndo:" + m_log->entries(kTitle).first().id));
}

void TestTuningPanel::nvidiaStepRunsThroughRunnerSetupAndUndoes()
{
    // larp, with its NVIDIA profile step played by the stand-in (no administrator needed here)
    using Step = RunnerSpec::SetupStep;
    using O = Step::Outcome;
    RunnerSpec spec = *Runners::find(QStringLiteral("larp"));
    Step step;
    for (const Step& s : spec.setup)
        if (s.key == QLatin1String("nvidiaProfile"))
            step = s;
    QCOMPARE(step.key, QStringLiteral("nvidiaProfile"));
    step.program = QStringLiteral(XSEMU_FAKE_SETUP_STEP);
    step.check.reset();
    step.apply = {{QStringLiteral("set")}, {{0, O::Done}, {1, O::Failed}, {2, O::NeedsAdmin}}};
    step.undo = Step::Command{{QStringLiteral("remove")}, {{0, O::Done}, {2, O::NeedsAdmin}}};
    step.elevate = Step::Elevate::Never;
    step.state.clear();
    spec.setup = {step};
    m_runner = &spec;
    m_profileSet = false;
    const QString state = m_dir->filePath("setting");
    qputenv("FAKE_SETUP_STATE", state.toUtf8());
    qputenv("FAKE_SETUP_LOG", m_dir->filePath("log.txt").toUtf8());
    qputenv("FAKE_SETUP_ELEVATED", "1");

    panel();
    QVERIFY(m_panel->selected().contains("nvidia-profile"));
    find<Button>("tuningApply")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!m_log->entries(kTitle).isEmpty() && m_log->entries(kTitle).first().kind == QLatin1String("step"), 30000);
    QVERIFY(QFile::exists(state));
    TuningLog::Entry e;
    for (const TuningLog::Entry& x : m_log->entries(kTitle))
        if (x.kind == QLatin1String("step"))
            e = x;
    QCOMPARE(e.key, QStringLiteral("nvidiaProfile"));
    Button* undo = nullptr;
    QTRY_VERIFY((undo = find<Button>("tuningUndo:" + e.id)));
    undo->click();
    QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(state), 30000);
    QTRY_VERIFY([&] {
        for (const TuningLog::Entry& x : m_log->entries(kTitle))
            if (x.id == e.id)
                return x.undone;
        return false;
    }());
    delete m_panel; // before `spec` goes
    m_panel = nullptr;
    qunsetenv("FAKE_SETUP_ELEVATED");
}

QTEST_MAIN(TestTuningPanel)
#include "tst_tuningpanel.moc"
