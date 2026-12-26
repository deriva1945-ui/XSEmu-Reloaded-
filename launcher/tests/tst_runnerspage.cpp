// The Runners page's cards shut to one strip each: the name, its chips, the version and the main action,
// with what needs the player still named while shut. A click on the strip or its chevron, or Space on the
// chevron, opens the full card; Expand all / Collapse all opens or shuts every card; which cards are
// open is kept in the settings and comes back after a restart.
#include "AppSettings.h"
#include "Paths.h"
#include "Runner.h"
#include "RunnerCatalog.h"
#include "RunnerManager.h"
#include "app/Services.h"
#include "DevFixtures.h"
#include "Game.h"
#include "Language.h"
#include "PcCheck.h"
#include "SaveSnapshots.h"
#include "Library.h"
#include "pages/GameDetailsPage.h"
#include "shell/MainWindow.h"
#include "shell/Page.h"
#include "pages/LibraryPage.h"
#include "pages/LibraryList.h"
#include "pages/SettingsPage.h"
#include "widgets/SegmentedControl.h"
#include "widgets/SearchBox.h"
#include "pages/RunnerUi.h"
#include "widgets/PlayRail.h"
#include "pages/RunnersPage.h"
#include "theme/Theme.h"
#include "widgets/Badge.h"
#include "widgets/Button.h"
#include "widgets/CoverTile.h"
#include "widgets/Shell.h"
#include "widgets/Text.h"

#include <QScopeGuard>
#include <QAbstractButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QLabel>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

const QString kAvailable = QStringLiteral("clancy");
const QString kInstalled = QStringLiteral("darner");

// A curated runner with a setup step on this OS (larp's NVIDIA driver profile on Windows; Linux skips it).
QString runnerWithSetup()
{
    for (const RunnerSpec& spec : Runners::curated())
        if (!spec.setup.isEmpty() && spec.id != kAvailable && spec.id != kInstalled)
            return spec.id;
    return {};
}

Shell* card(QWidget& page, const QString& id) { return page.findChild<Shell*>(QStringLiteral("runner-") + id); }
bool open(QWidget& page, const QString& id) { return !card(page, id)->panel()->isHidden(); }
template <typename T>
T* part(QWidget& page, const QString& name, const QString& id) { return card(page, id)->findChild<T*>(name + id); }
bool shownInStrip(QWidget& page, QWidget* w, const QString& id) { return w && w->isVisibleTo(card(page, id)->header()); }

RunnerManager::Status installed(const QString& id)
{
    RunnerManager::Status st;
    st.state = RunnerManager::State::Installed;
    st.pinnedVersion = st.installedVersion = Runners::find(id)->pinnedVersion();
    st.executable = QCoreApplication::applicationFilePath(); // a file that is there, so it counts as runnable
    return st;
}

}

class TestRunnersPage : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void theExpandedListSurvivesTheSettingsFile();
    void cardsStartShutAsOneStripWithTheirMainAction();
    void aClickOnTheStripOrTheChevronOpensAndShutsIt();
    void theChevronOpensItFromTheKeyboard();
    void expandAllOpensEveryCardAndCollapseAllShutsThem();
    void openCardsComeBackAfterARestart();
    void whatNeedsThePlayerIsNamedOnAShutCard();
    void withNothingStoredTheInstalledAndTheRecommendedStartOpen();
    void aCopyToRepairShowsRepairInTheStrip();
    void everyCatalogRunnerHasAVisibleCardOnAnyGpu();
    void theMainRunnerGoesFirstIsMarkedAndCanBeTakenOff();
    void theRailBeforePlayShowsTheRunnerAndShadersAndNeverOverlaps();
    void theLibraryListShowsTheChosenGamesCardAndNeverOverlaps();
    void theRunnerStripsAndTheHeaderNeverOverlap();
    void screenshotsOfTheMockUpScreens();

private:
    QTemporaryDir m_dir;
};

void TestRunnersPage::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    qputenv("XSEMU_LAUNCHER_DATA", m_dir.filePath(QStringLiteral("launcher")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", m_dir.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DATA_ROOT", m_dir.filePath(QStringLiteral("xcl")).toUtf8());
    qputenv("XCL_DXIL_CACHE", m_dir.filePath(QStringLiteral("dxil")).toUtf8());
    qputenv("XSEMU_GPU", "10de:NVIDIA fixture");
    qputenv("XSEMU_REDUCED_MOTION", "1");
    // the offscreen platform sees only the fonts it is given: Bahnschrift, the mock-up's titles
    for (const QString& font : {QStringLiteral("C:/Windows/Fonts/bahnschrift.ttf")})
        if (QFile::exists(font))
            QFontDatabase::addApplicationFont(font);
    Theme::instance().install(*qApp);
    QVERIFY(Runners::find(kAvailable) && Runners::find(kInstalled));
}

void TestRunnersPage::init()
{
    AppSettings(Paths::settingsFile()).setExpandedRunners({});
}

void TestRunnersPage::theExpandedListSurvivesTheSettingsFile()
{
    {
        AppSettings settings(Paths::settingsFile());
        settings.setRunnerExpanded(kInstalled, true);
        settings.setRunnerExpanded(kAvailable, true);
        settings.setRunnerExpanded(kInstalled, false);
    }
    QCOMPARE(AppSettings(Paths::settingsFile()).expandedRunners(), QStringList{kAvailable});
    AppSettings(Paths::settingsFile()).setExpandedRunners({});
    QCOMPARE(AppSettings(Paths::settingsFile()).expandedRunners(), QStringList{});
    // XSEmu Reloaded: an empty list is still a choice the player made
    QVERIFY(AppSettings(Paths::settingsFile()).hasExpandedRunners());
}

void TestRunnersPage::cardsStartShutAsOneStripWithTheirMainAction()
{
    Services s;
    s.runners.simulateForScreenshot(kInstalled, installed(kInstalled));
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));

    for (const RunnerSpec* spec : s.runners.specs())
        QVERIFY2(!open(page, spec->id), qPrintable(spec->id + QStringLiteral(" starts open")));
    // not installed: its pinned version and Install, in the strip
    auto* install = part<QAbstractButton>(page, QStringLiteral("rowAction-"), kAvailable);
    QVERIFY(shownInStrip(page, install, kAvailable));
    QCOMPARE(install->text(), QStringLiteral("Install"));
    auto* version = part<QLabel>(page, QStringLiteral("runnerVersion-"), kAvailable);
    QVERIFY(shownInStrip(page, version, kAvailable));
    QVERIFY(version->text().contains(Runners::find(kAvailable)->pinnedVersion()));
    // installed: its version and the Installed chip, and no button to press
    QVERIFY(!shownInStrip(page, part<QAbstractButton>(page, QStringLiteral("rowAction-"), kInstalled), kInstalled));
    QVERIFY(part<QLabel>(page, QStringLiteral("runnerVersion-"), kInstalled)->text().contains(Runners::find(kInstalled)->pinnedVersion()));
    bool chip = false;
    for (const Badge* b : card(page, kInstalled)->header()->findChildren<Badge*>())
        chip = chip || (b->isVisibleTo(card(page, kInstalled)->header()) && b->text() == QStringLiteral("Installed"));
    QVERIFY(chip);
    // the strip is one line: far shorter than an open card
    QVERIFY(card(page, kAvailable)->height() < 72);
}

void TestRunnersPage::aClickOnTheStripOrTheChevronOpensAndShutsIt()
{
    Services s;
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));

    auto* chevron = part<QAbstractButton>(page, QStringLiteral("runnerToggle-"), kAvailable);
    QVERIFY(chevron);
    QCOMPARE(chevron->accessibleName(), QStringLiteral("Show %1's details").arg(Runners::find(kAvailable)->name));
    chevron->click();
    QVERIFY(open(page, kAvailable));
    QCOMPARE(s.settings.expandedRunners(), QStringList{kAvailable});
    QCOMPARE(chevron->accessibleName(), QStringLiteral("Hide %1's details").arg(Runners::find(kAvailable)->name));
    // open, the card's own actions take over from the strip's
    QVERIFY(!shownInStrip(page, part<QAbstractButton>(page, QStringLiteral("rowAction-"), kAvailable), kAvailable));
    QVERIFY(!shownInStrip(page, part<QLabel>(page, QStringLiteral("runnerVersion-"), kAvailable), kAvailable));
    QVERIFY(part<QAbstractButton>(page, QStringLiteral("install-"), kAvailable)->isVisibleTo(&page));
    QTRY_VERIFY(card(page, kAvailable)->height() > 120);
    for (const RunnerSpec* spec : s.runners.specs())
        QCOMPARE(open(page, spec->id), spec->id == kAvailable);

    // a click on the strip itself, away from its buttons
    QWidget* strip = card(page, kAvailable)->header();
    QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(strip->width() / 2, strip->height() / 2));
    QVERIFY(!open(page, kAvailable));
    QVERIFY(s.settings.expandedRunners().isEmpty());
    QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(strip->width() / 2, strip->height() / 2));
    QVERIFY(open(page, kAvailable));
}

void TestRunnersPage::theChevronOpensItFromTheKeyboard()
{
    Services s;
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));

    auto* chevron = part<QAbstractButton>(page, QStringLiteral("runnerToggle-"), kInstalled);
    QVERIFY(chevron->focusPolicy() & Qt::TabFocus);
    chevron->setFocus(Qt::TabFocusReason);
    QTest::keyClick(chevron, Qt::Key_Space);
    QVERIFY(open(page, kInstalled));
    QTest::keyClick(chevron, Qt::Key_Space);
    QVERIFY(!open(page, kInstalled));
}

void TestRunnersPage::expandAllOpensEveryCardAndCollapseAllShutsThem()
{
    Services s;
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));

    auto* all = page.findChild<QAbstractButton*>(QStringLiteral("expandAllRunners"));
    QVERIFY(all && all->isVisibleTo(&page));
    QCOMPARE(all->text(), QStringLiteral("Expand all"));
    all->click();
    for (const RunnerSpec* spec : s.runners.specs())
        QVERIFY2(open(page, spec->id), qPrintable(spec->id + QStringLiteral(" stayed shut")));
    QCOMPARE(all->text(), QStringLiteral("Collapse all"));
    all->click();
    for (const RunnerSpec* spec : s.runners.specs())
        QVERIFY(!open(page, spec->id));
    QCOMPARE(all->text(), QStringLiteral("Expand all"));

    // one card open is enough to make it shut them all
    part<QAbstractButton>(page, QStringLiteral("runnerToggle-"), kAvailable)->click();
    QCOMPARE(all->text(), QStringLiteral("Collapse all"));
    all->click();
    QVERIFY(!open(page, kAvailable));
    QVERIFY(s.settings.expandedRunners().isEmpty());
}

void TestRunnersPage::openCardsComeBackAfterARestart()
{
    {
        Services s;
        RunnersPage page(s);
        part<QAbstractButton>(page, QStringLiteral("runnerToggle-"), kInstalled)->click();
        QVERIFY(open(page, kInstalled));
    }
    Services s;
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    for (const RunnerSpec* spec : s.runners.specs())
        QCOMPARE(open(page, spec->id), spec->id == kInstalled);
}

void TestRunnersPage::whatNeedsThePlayerIsNamedOnAShutCard()
{
    Services s;
    // an update to the installed runner
    RunnerManager::Status update = installed(kInstalled);
    update.state = RunnerManager::State::UpdateAvailable;
    update.updateVersion = QStringLiteral("v2099.01.01.01");
    update.updateVerified = true;
    s.runners.simulateForScreenshot(kInstalled, update);
    // a setup step that failed on an installed runner, where this OS has one
    const QString setup = runnerWithSetup();
    const QString step = setup.isEmpty() ? QString() : Runners::find(setup)->setup.first().key;
    if (!setup.isEmpty()) {
        s.runners.simulateForScreenshot(setup, installed(setup));
        s.settings.setRunnerSetup(setup, step, {{QStringLiteral("outcome"), QStringLiteral("failed")}, {QStringLiteral("line"), QStringLiteral("refused")}});
    }
    // an install that failed
    RunnerManager::Status failed;
    failed.state = RunnerManager::State::Failed;
    failed.pinnedVersion = Runners::find(kAvailable)->pinnedVersion();
    failed.error = QStringLiteral("The download stopped.");
    s.runners.simulateForScreenshot(kAvailable, failed);

    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    QVERIFY(!open(page, kInstalled) && !open(page, kAvailable));

    const auto chips = [&page](const QString& id) {
        QStringList out;
        for (const Badge* b : card(page, id)->header()->findChildren<Badge*>())
            if (b->isVisibleTo(card(page, id)->header()))
                out << b->text();
        return out;
    };
    QVERIFY2(chips(kInstalled).contains(QStringLiteral("Update available: v2099.01.01.01")), qPrintable(chips(kInstalled).join(QLatin1Char('|'))));
    auto* updateButton = part<QAbstractButton>(page, QStringLiteral("rowAction-"), kInstalled);
    QVERIFY(shownInStrip(page, updateButton, kInstalled));
    QCOMPARE(updateButton->text(), QStringLiteral("Update"));

    QVERIFY(chips(kAvailable).contains(QStringLiteral("Install failed")));
    QCOMPARE(part<QAbstractButton>(page, QStringLiteral("rowAction-"), kAvailable)->text(), QStringLiteral("Try again"));
    QCOMPARE(part<Badge>(page, QStringLiteral("runnerStatus-"), kAvailable)->toolTip(), failed.error);

    if (setup.isEmpty())
        QSKIP("No curated runner has a setup step on this OS.");
    QVERIFY(!open(page, setup));
    QVERIFY2(chips(setup).contains(QStringLiteral("Setup failed")), qPrintable(chips(setup).join(QLatin1Char('|'))));
    QVERIFY(part<Badge>(page, QStringLiteral("runnerAttention-"), setup)->toolTip().startsWith(Runners::find(setup)->setup.first().label));
    // the step set now: the chip goes
    s.settings.setRunnerSetup(setup, step, {{QStringLiteral("outcome"), QStringLiteral("done")}});
    QVERIFY(!chips(setup).contains(QStringLiteral("Setup failed")));
}

// XSEmu Reloaded (decision 7): with no choice stored, the installed runners and the one recommended for
// the GPU start open, every other card shut; the first click stores what is open on screen.
void TestRunnersPage::withNothingStoredTheInstalledAndTheRecommendedStartOpen()
{
    AppSettings(Paths::settingsFile()).forgetExpandedRunners();
    Services s;
    QVERIFY(!s.settings.hasExpandedRunners());
    s.runners.simulateForScreenshot(kInstalled, installed(kInstalled));
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));

    QSet<QString> wanted{kInstalled};
    const QString recommended = RunnerUi::recommendation(s).runnerId;
    if (!recommended.isEmpty())
        wanted.insert(recommended);
    for (const RunnerSpec* spec : s.runners.specs())
        QVERIFY2(open(page, spec->id) == wanted.contains(spec->id), qPrintable(spec->id));
    QVERIFY(!s.settings.hasExpandedRunners());

    if (!wanted.contains(kAvailable))
        part<QAbstractButton>(page, QStringLiteral("runnerToggle-"), kAvailable)->click();
    else
        part<QAbstractButton>(page, QStringLiteral("runnerToggle-"), kInstalled)->click();
    QVERIFY(s.settings.hasExpandedRunners());
    QSet<QString> shown;
    for (const RunnerSpec* spec : s.runners.specs())
        if (open(page, spec->id))
            shown.insert(spec->id);
    const QStringList stored = s.settings.expandedRunners();
    QCOMPARE(QSet<QString>(stored.cbegin(), stored.cend()), shown);
}

// XSEmu Reloaded: a copy at its pin that lacks a fetched file (Task 2's state) offers Repair in its strip.
void TestRunnersPage::aCopyToRepairShowsRepairInTheStrip()
{
    Services s;
    RunnerManager::Status repair = installed(kAvailable);
    repair.state = RunnerManager::State::UpdateAvailable;
    repair.updateVersion = repair.installedVersion;
    s.runners.simulateForScreenshot(kAvailable, repair);
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    QVERIFY(!open(page, kAvailable));
    auto* action = part<QAbstractButton>(page, QStringLiteral("rowAction-"), kAvailable);
    QVERIFY(shownInStrip(page, action, kAvailable));
    QCOMPARE(action->text(), QStringLiteral("Repair"));
}

// XSEmu Reloaded: no card may be left out for the graphics card (larp-amd went missing from an NVIDIA PC's
// list): every runner of the real catalogue has a visible strip, with its Install, whatever the GPU is.
void TestRunnersPage::everyCatalogRunnerHasAVisibleCardOnAnyGpu()
{
    QFile file(QStringLiteral(XSEMU_REAL_RUNNER_CATALOG_FILE));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const RunnerCatalog real = RunnerCatalog::parse(file.readAll());
    QVERIFY(real.usable());
    Services s;
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    // the fetch of the list lands on a page that is already on screen
    const QStringList ids = Runners::useCatalog(real, RunnerCatalog::Source::Fetched, QDateTime::currentDateTimeUtc());
    for (const QString& id : ids)
        emit s.runners.catalogChanged(id);
    QTest::qWait(50);
    for (const int width : {1000, 700}) {
    page.resize(width, 800);
    QTest::qWait(50);
    for (const char* gpu : {"10de:NVIDIA fixture", "1002:AMD fixture", "8086:Intel fixture"}) {
        qputenv("XSEMU_GPU", gpu);
        for (const QString& id : {QStringLiteral("larp"), QStringLiteral("larp-amd"), QStringLiteral("larp-arc"), QStringLiteral("vodka")}) {
            QVERIFY2(card(page, id), qPrintable(id + QStringLiteral(" has no card with ") + QString::fromLatin1(gpu)));
            QVERIFY2(card(page, id)->isVisible(), qPrintable(id + QStringLiteral(" is hidden")));
            QVERIFY2(card(page, id)->height() > 20, qPrintable(id + QStringLiteral(" has no height")));
            // and its name whole, so the three larp builds can be told apart
            auto* name = card(page, id)->titleLabel();
            QVERIFY2(name->text() == name->fullText(), qPrintable(id + QStringLiteral(" cut to ") + name->text() + QStringLiteral(" w=%1 card=%2 need=%3").arg(name->width()).arg(card(page, id)->width()).arg(QFontMetrics(name->font()).horizontalAdvance(name->fullText()))));
        }
    }
    qputenv("XSEMU_GPU", "10de:NVIDIA fixture");
    }
}

// XSEmu Reloaded: "Set as main" puts one installed runner first and marks it; Play uses it for games without
// their own choice; only one at a time; the same button takes it off.
void TestRunnersPage::theMainRunnerGoesFirstIsMarkedAndCanBeTakenOff()
{
    Services s;
    QStringList ids;
    for (const RunnerSpec* spec : s.runners.specs())
        if (!spec->shipsWithLauncher() && spec->id != kAvailable)
            ids << spec->id;
    QVERIFY(ids.size() >= 2);
    for (const QString& id : ids)
        s.runners.simulateForScreenshot(id, installed(id));
    s.settings.setDefaultRunner({});
    RunnersPage page(s);
    page.resize(1000, 800);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    const auto firstOf = [&] {
        QString best;
        int y = 1 << 30;
        for (const QString& id : ids) {
            const int top = card(page, id)->mapTo(&page, QPoint(0, 0)).y();
            if (top < y) { y = top; best = id; }
        }
        return best;
    };
    const auto mark = [&](const QString& id) {
        for (const Badge* b : card(page, id)->header()->findChildren<Badge*>())
            if (b->isVisibleTo(card(page, id)->header()) && b->text() == QStringLiteral("Main"))
                return true;
        return false;
    };
    const QString last = ids.last();
    QVERIFY(firstOf() != last);
    auto* button = part<QAbstractButton>(page, QStringLiteral("default-"), last);
    QCOMPARE(button->text(), QStringLiteral("Set as main"));
    button->click();
    QTest::qWait(50);
    QCOMPARE(s.settings.defaultRunner(), last);
    QCOMPARE(s.runners.defaultRunner(s.settings), last); // what Play uses
    QCOMPARE(firstOf(), last);
    QVERIFY(mark(last));
    // one at a time
    const QString other = ids.first();
    part<QAbstractButton>(page, QStringLiteral("default-"), other)->click();
    QTest::qWait(50);
    QCOMPARE(s.settings.defaultRunner(), other);
    QCOMPARE(firstOf(), other);
    QVERIFY2(mark(other), "other not marked");
    QVERIFY2(!mark(last), "last still marked");
    QCOMPARE(part<QAbstractButton>(page, QStringLiteral("default-"), other)->text(), QStringLiteral("Remove as main"));
    // taken off: no main, no mark
    part<QAbstractButton>(page, QStringLiteral("default-"), other)->click();
    QTest::qWait(50);
    QVERIFY(s.settings.defaultRunner().isEmpty());
    QVERIFY(!mark(other) && !mark(last));
}

// XSEmu Reloaded ("Trama + Carril"): Game details shows the steps before Play as square nodes; their text
// wraps under each square, so nothing overlaps at any width.
void TestRunnersPage::theRailBeforePlayShowsTheRunnerAndShadersAndNeverOverlaps()
{
    Services s;
    QStringList ids; // the catalog is the real one by now, so ask it which runners there are
    for (const RunnerSpec* spec : s.runners.specs())
        if (!spec->shipsWithLauncher())
            ids << spec->id;
    QVERIFY(ids.size() >= 2);
    const QString kInstalled = ids.first();
    const QString kAvailable = ids.last();
    s.runners.simulateForScreenshot(kInstalled, installed(kInstalled));
    s.settings.setFirstLaunchDone(true);
    QVERIFY(DevFixtures::materialize(QStringLiteral(XSEMU_FIXTURES_DIR "/games"), m_dir.filePath(QStringLiteral("games"))));
    s.settings.setGameFolders({m_dir.filePath(QStringLiteral("games"))});
    s.library.rescanNow();
    QVERIFY(!s.library.games().isEmpty());
    const Game game = s.library.games().first();
    s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), kInstalled);
    MainWindow window(s);
    window.resize(1280, 900);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.showGameDetails(game);
    QApplication::processEvents();
    GameDetailsPage& page = *window.gameDetailsPage();
    auto* rail = page.findChild<PlayRail*>(QStringLiteral("playRail"));
    QVERIFY(rail);
    QCOMPARE(rail->nodeCount(), 5);
    const QStringList order = {QStringLiteral("Runner"), QStringLiteral("Gamepad"), QStringLiteral("Shaders"), QStringLiteral("Saves"), QStringLiteral("Mods")};
    for (int i = 0; i < order.size(); ++i)
        QCOMPARE(rail->titles().at(i)->text(), order.at(i));
    QCOMPARE(rail->state(0), PlayRail::State::Done);
    QVERIFY(!rail->details().at(0)->text().isEmpty());
    // the gamepad: a pad found is done, none leaves the square open and says keyboard and mouse
    PcCheck::setGamepadsForTests(1);
    window.showGameDetails(game);
    QTest::qWait(30);
    QCOMPARE(rail->state(1), PlayRail::State::Done);
    PcCheck::setGamepadsForTests(0);
    window.showGameDetails(game);
    QTest::qWait(30);
    QCOMPARE(rail->state(1), PlayRail::State::Pending);
    // the saves: no copy yet is open; with a copy it is done and says when
    QVERIFY(SaveSnapshots::list(Paths::launcherDataDir(), game.titleId()).isEmpty());
    QCOMPARE(rail->state(3), PlayRail::State::Pending);
    {
        QTemporaryDir saves;
        QVERIFY(saves.isValid());
        QVERIFY(QFile(saves.filePath(QStringLiteral("a.sav"))).open(QIODevice::WriteOnly));
        QString error;
        QVERIFY2(SaveSnapshots::take(Paths::launcherDataDir(), game.titleId(), kInstalled, saves.path(), QStringLiteral("manual"), &error), qPrintable(error));
        window.showGameDetails(game);
        QTest::qWait(30);
        QCOMPARE(rail->state(3), PlayRail::State::Done);
        QVERIFY(rail->details().at(3)->text().contains(QStringLiteral("copy")));
    }
    // a click on a node asks for its page
    QSignalSpy runners(&page, &GameDetailsPage::manageRunners);
    QSignalSpy warm(&page, &GameDetailsPage::warmupRequested);
    QSignalSpy savesPage(&page, &GameDetailsPage::manageSaves);
    QSignalSpy modsPage(&page, &GameDetailsPage::manageMods);
    emit rail->nodeActivated(0);
    emit rail->nodeActivated(1);
    emit rail->nodeActivated(2);
    emit rail->nodeActivated(3);
    emit rail->nodeActivated(4);
    QCOMPARE(runners.size(), 2);
    QCOMPARE(warm.size(), 1);
    QCOMPARE(savesPage.size(), 1);
    QCOMPARE(savesPage.first().first().toString(), game.titleId());
    QCOMPARE(modsPage.size(), 1);
    QTest::mouseClick(rail->marks().at(3), Qt::LeftButton);
    QCOMPARE(savesPage.size(), 2);
    // not installed: the first node is open, not done
    s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), kAvailable);
    window.showGameDetails(game);
    QTest::qWait(30);
    QCOMPARE(rail->state(0), PlayRail::State::Pending);
    s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), kInstalled);
    // nothing overlaps, in the smallest window, in the longest languages and at wider ones
    for (const QString& lang : {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("ru"), QStringLiteral("fr")}) {
        Language::install(*qApp, lang);
        for (const QSize size : {QSize(960, 600), QSize(1280, 900), QSize(1000, 700)}) {
            window.resize(size);
            window.showGameDetails(game);
            QTest::qWait(40);
            // "Before you play", its strip of cells and the rail, one under the other
            auto* railTitle = page.findChild<Label*>(QStringLiteral("railTitle"));
            auto* railStrip = page.findChild<QWidget*>(QStringLiteral("railStrip"));
            QVERIFY(railTitle && railStrip);
            QVERIFY2(railTitle->geometry().bottom() < railStrip->geometry().top(), qPrintable(lang));
            QVERIFY2(railStrip->geometry().bottom() < rail->geometry().top(), qPrintable(lang));
            QCOMPARE(railStrip->height(), 7);
            QVERIFY2(railTitle->height() >= railTitle->heightForWidth(railTitle->width()), qPrintable(lang));
            QRect previous;
            for (int i = 0; i < rail->nodeCount(); ++i) {
                const QString where = QStringLiteral("%1 %2x%3 node %4").arg(lang).arg(size.width()).arg(size.height()).arg(i);
                const QRect mark = rail->marks().at(i)->geometry();
                const QRect title = rail->titles().at(i)->geometry();
                const QRect detail = rail->details().at(i)->geometry();
                QVERIFY2(mark.bottom() < title.top(), qPrintable(where));
                QVERIFY2(title.bottom() < detail.top(), qPrintable(where));
                QVERIFY2(rail->rect().contains(detail) && rail->rect().contains(title), qPrintable(where));
                // the text has the room it needs: wrapped, never cut off
                for (Label* l : {rail->titles().at(i), rail->details().at(i)})
                    QVERIFY2(l->height() >= l->heightForWidth(l->width()), qPrintable(where));
                if (i > 0) {
                    QVERIFY2(detail.left() > rail->details().at(i - 1)->geometry().right(), qPrintable(where));
                    QVERIFY2(title.left() > rail->titles().at(i - 1)->geometry().right(), qPrintable(where));
                }
            }
            if (rail->noteVisible()) {
                const QRect note = rail->noteText()->parentWidget()->geometry();
                QVERIFY2(note.top() > rail->details().at(0)->geometry().bottom(), qPrintable(lang));
                QVERIFY2(rail->rect().contains(note), qPrintable(lang));
                QVERIFY2(rail->noteText()->geometry().right() < rail->noteAction()->geometry().left() || !rail->noteAction()->isVisible(), qPrintable(lang));
            }
        }
    }
    // the library's covers (6 px corners, a 20 px gap): no two tiles touch, in the smallest window and in the long languages
    s.settings.setLibraryView(QStringLiteral("grid"));
    const auto backToList = qScopeGuard([&s] { s.settings.setLibraryView(QStringLiteral("list")); }); // the next test starts from the default
    for (const QString& lang : {QStringLiteral("de"), QStringLiteral("ru")}) {
        Language::install(*qApp, lang);
        window.resize(960, 600);
        window.showPage(Page::Library);
        for (int settle = 0; settle < 6; ++settle) { QApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest); QTest::qWait(25); }
        for (int pass = 0; pass < 4; ++pass)
            QApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        QList<CoverTile*> tiles;
        const auto visibleTiles = [&] {
            tiles = window.libraryPage()->findChildren<CoverTile*>();
            tiles.removeIf([](CoverTile* t) { return !t->isVisible(); });
            return tiles.size() >= 2;
        };
        QTRY_VERIFY_WITH_TIMEOUT(visibleTiles(), 3000);
        for (int pass = 0; pass < 4; ++pass)
            QApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        for (int a = 0; a < tiles.size(); ++a) {
            for (int b = a + 1; b < tiles.size(); ++b) {
                const QRect ra(tiles.at(a)->mapTo(&window, QPoint(0, 0)), tiles.at(a)->size());
                const QRect rb(tiles.at(b)->mapTo(&window, QPoint(0, 0)), tiles.at(b)->size());
                QVERIFY2(!ra.intersects(rb), qPrintable(lang));
            }
        }
    }
    Language::install(*qApp, QStringLiteral("en"));
    PcCheck::setGamepadsForTests(-1);
    s.settings.setLibraryView(QStringLiteral("list"));
}

namespace {

QRect inWindow(QWidget* w, QWidget& window) { return QRect(w->mapTo(&window, QPoint(0, 0)), w->size()); }

// The library with the fixture games and the first catalog runner installed, as the tests below need it.
struct LibraryRig {
    Services s;
    Game game;
    QString runner;
    explicit LibraryRig(const QTemporaryDir& dir)
    {
        for (const RunnerSpec* spec : s.runners.specs())
            if (!spec->shipsWithLauncher() && runner.isEmpty())
                runner = spec->id;
        s.runners.simulateForScreenshot(runner, installed(runner));
        s.settings.setFirstLaunchDone(true);
        DevFixtures::materialize(QStringLiteral(XSEMU_FIXTURES_DIR "/games"), dir.filePath(QStringLiteral("games")));
        s.settings.setGameFolders({dir.filePath(QStringLiteral("games"))});
        s.library.rescanNow();
        if (!s.library.games().isEmpty())
            game = s.library.games().first();
        s.settings.setGameOverride(game.titleId(), QStringLiteral("runner"), runner);
    }
};

}

void TestRunnersPage::theLibraryListShowsTheChosenGamesCardAndNeverOverlaps()
{
    LibraryRig rig(m_dir);
    Services& s = rig.s;
    QVERIFY(rig.game.isValid());
    QCOMPARE(s.settings.libraryView(), QStringLiteral("list")); // the mock-up's view is the default
    MainWindow window(s);
    window.resize(1280, 900);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.showPage(Page::Library);
    QApplication::processEvents();
    LibraryPage& page = *window.libraryPage();
    auto* list = page.findChild<QWidget*>(QStringLiteral("libraryList"));
    auto* view = page.findChild<SegmentedControl*>(QStringLiteral("libraryView"));
    auto* card = page.findChild<LibraryCard*>(QStringLiteral("libraryCard"));
    QVERIFY(list && view && card);
    QVERIFY(list->isVisible());
    QCOMPARE(view->currentIndex(), 0);
    const QList<LibraryRow*> rows = page.findChildren<LibraryRow*>();
    QCOMPARE(rows.size(), s.library.games().size());
    QVERIFY(rows.size() >= 2);
    // one row is chosen and the card is its game; a click on another chooses it
    int checked = 0;
    for (LibraryRow* row : rows)
        checked += row->isChecked() ? 1 : 0;
    QCOMPARE(checked, 1);
    LibraryRow* other = nullptr;
    for (LibraryRow* row : rows)
        if (!row->isChecked())
            other = row;
    QVERIFY(other);
    QTest::mouseClick(other, Qt::LeftButton);
    QVERIFY(other->isChecked());
    QCOMPARE(card->title()->text(), other->text());
    QCOMPARE(card->rail()->nodeCount(), 5);
    QVERIFY(!other->summary().isEmpty());
    // the card's rail goes where the details page's does
    QSignalSpy runners(&page, &LibraryPage::manageRunners);
    QSignalSpy warm(&page, &LibraryPage::warmupRequested);
    QSignalSpy saves(&page, &LibraryPage::manageSaves);
    QSignalSpy mods(&page, &LibraryPage::manageMods);
    QSignalSpy details(&page, &LibraryPage::detailsRequested);
    for (int i = 0; i < 5; ++i)
        emit card->rail()->nodeActivated(i);
    QCOMPARE(runners.size(), 2);
    QCOMPARE(warm.size(), 1);
    QCOMPARE(saves.size(), 1);
    QCOMPARE(mods.size(), 1);
    QCOMPARE(saves.first().first().toString(), other->titleId());
    QTest::mouseClick(card->details(), Qt::LeftButton);
    QCOMPARE(details.size(), 1);
    // nothing overlaps, in the smallest window, in the longest languages and at wider ones
    for (const QString& lang : {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("ru"), QStringLiteral("fr")}) {
        Language::install(*qApp, lang);
        for (const QSize size : {QSize(960, 600), QSize(1000, 700), QSize(1280, 900)}) {
            window.resize(size);
            window.showPage(Page::Library);
            for (int settle = 0; settle < 6; ++settle) { QApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest); QTest::qWait(25); }
            const QString where = QStringLiteral("%1 %2x%3").arg(lang).arg(size.width()).arg(size.height());
            // the rows a language change rebuilds are laid out on the next turns of the event loop
            const auto overlaps = [&page, &window, card] {
                QStringList out;
                QList<LibraryRow*> now = page.findChildren<LibraryRow*>();
                now.removeIf([](LibraryRow* r) { return !r->isVisible(); });
                for (int a = 0; a < now.size(); ++a) {
                    const QRect ra = inWindow(now.at(a), window);
                    if (ra.intersects(inWindow(card, window)))
                        out << QStringLiteral("row %1,%2 %3x%4 on the card").arg(ra.x()).arg(ra.y()).arg(ra.width()).arg(ra.height());
                    for (int b = a + 1; b < now.size(); ++b)
                        if (ra.intersects(inWindow(now.at(b), window)))
                            out << QStringLiteral("rows %1 and %2").arg(a).arg(b);
                }
                return out.join(QStringLiteral("; "));
            };
            QTRY_VERIFY2(overlaps().isEmpty(), qPrintable(where + QStringLiteral(" ") + overlaps()));
            // a shader scan or a runner can refresh the card at any moment: what it changed is laid out
            // before it is measured
            for (int pass = 0; pass < 4; ++pass)
                QApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
            // the card: the title has its room, Play and Details clear of the rail and of each other
            Label* title = card->title();
            QVERIFY2(title->height() >= title->heightForWidth(title->width()), qPrintable(where));
            const QRect play = inWindow(card->play(), window);
            const QRect more = inWindow(card->details(), window);
            const QRect rail = inWindow(card->rail(), window);
            QVERIFY2(!play.intersects(rail) && !more.intersects(rail) && !play.intersects(more), qPrintable(where));
            QVERIFY2(inWindow(card, window).contains(play) && inWindow(card, window).contains(more), qPrintable(where));
            PlayRail* r = card->rail();
            for (int i = 0; i < r->nodeCount(); ++i) {
                const QString node = where + QStringLiteral(" node %1").arg(i);
                const auto box = [](QWidget* w) { return QStringLiteral("%1,%2 %3x%4").arg(w->x()).arg(w->y()).arg(w->width()).arg(w->height()); };
                QVERIFY2(r->marks().at(i)->geometry().bottom() < r->titles().at(i)->geometry().top(),
                         qPrintable(node + QStringLiteral(" mark ") + box(r->marks().at(i)) + QStringLiteral(" title ") + box(r->titles().at(i)) + QStringLiteral(" rail ") + box(r)));
                QVERIFY2(r->titles().at(i)->geometry().bottom() < r->details().at(i)->geometry().top(), qPrintable(node));
                for (Label* l : {r->titles().at(i), r->details().at(i)})
                    QVERIFY2(l->height() >= l->heightForWidth(l->width()), qPrintable(node));
                if (i > 0)
                    QVERIFY2(r->details().at(i)->geometry().left() > r->details().at(i - 1)->geometry().right(), qPrintable(node));
            }
            // the header: the view switch, the search and Add games side by side, never on each other
            QList<QWidget*> actions{view, page.searchBox()};
            for (int a = 0; a < actions.size(); ++a)
                QVERIFY2(actions.at(a)->isVisible(), qPrintable(where));
            QVERIFY2(!inWindow(view, window).intersects(inWindow(page.searchBox(), window)), qPrintable(where));
        }
    }
    Language::install(*qApp, QStringLiteral("en"));
    // the switch: grid, kept in the settings, and back
    view->setCurrentIndex(1);
    QTest::qWait(30);
    QCOMPARE(s.settings.libraryView(), QStringLiteral("grid"));
    QVERIFY(!list->isVisible());
    QVERIFY(!page.findChildren<CoverTile*>().isEmpty());
    view->setCurrentIndex(0);
    QTest::qWait(30);
    QCOMPARE(s.settings.libraryView(), QStringLiteral("list"));
    QVERIFY(list->isVisible());
}

// "Trama + Carril": every runner on one line (its emblem, its whole name, its chips, its version, its
// button), the header's buttons whole and the GPU in the line under the title, in the smallest window
// and the long languages; nothing overlaps.
void TestRunnersPage::theRunnerStripsAndTheHeaderNeverOverlap()
{
    Services s;
    // the tests before this one change the runner list: one of the runners it has now is installed and main
    QVERIFY(!s.runners.specs().isEmpty());
    const QString main = Runners::find(kInstalled) ? kInstalled : s.runners.specs().first()->id;
    s.runners.simulateForScreenshot(main, installed(main));
    for (const QString& lang : {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("ru"), QStringLiteral("fr"), QStringLiteral("es")}) {
        Language::install(*qApp, lang);
        RunnersPage page(s);
        s.settings.setDefaultRunner(main); // its Main chip in the strip too
        for (const int width : {712, 1032}) {
            page.resize(width, 600);
            page.show();
            QVERIFY(QTest::qWaitForWindowExposed(&page));
            for (int settle = 0; settle < 6; ++settle) { // the strips fit after their layouts have run
                QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
                QTest::qWait(25);
            }
            const QString where = QStringLiteral("%1 %2").arg(lang).arg(width);
            auto* gpu = page.findChild<Label*>(QStringLiteral("detectedGpu"));
            QVERIFY2(gpu && gpu->isVisible() && gpu->text().contains(s.hardware.gpuLabel()), qPrintable(where));
            QVERIFY2(gpu->height() >= gpu->heightForWidth(gpu->width()), qPrintable(where));
            QList<QWidget*> actions;
            for (const char* name : {"findExistingInstalls", "xsemuImportButton", "addCustomRunner", "checkRunnerUpdates"})
                if (auto* b = page.findChild<QWidget*>(QString::fromLatin1(name)); b && b->isVisible())
                    actions << b;
            QVERIFY(actions.size() >= 3);
            for (int a = 0; a < actions.size(); ++a) {
                const QRect ra(actions.at(a)->mapTo(&page, QPoint()), actions.at(a)->size());
                QVERIFY2(actions.at(a)->width() >= actions.at(a)->sizeHint().width(), qPrintable(where + QStringLiteral(" ") + actions.at(a)->objectName()));
                QVERIFY2(page.rect().contains(ra), qPrintable(where + QStringLiteral(" ") + actions.at(a)->objectName()));
                QVERIFY2(!ra.intersects(QRect(gpu->mapTo(&page, QPoint()), gpu->size())), qPrintable(where));
                for (int b = a + 1; b < actions.size(); ++b)
                    QVERIFY2(!ra.intersects(QRect(actions.at(b)->mapTo(&page, QPoint()), actions.at(b)->size())), qPrintable(where));
            }
            for (const RunnerSpec* spec : s.runners.specs()) {
                Shell* c = card(page, spec->id);
                if (!c || !c->isVisible())
                    continue;
                const QString who = where + QStringLiteral(" ") + spec->id;
                QVERIFY2(c->header()->height() <= 64, qPrintable(who));
                // the name whole
                ElidedLabel* name = c->titleLabel();
                QTRY_VERIFY2_WITH_TIMEOUT(QFontMetrics(name->font()).horizontalAdvance(name->fullText()) <= name->width() + 2,
                                          qPrintable(who + QStringLiteral(" name %1 of %2").arg(name->width()).arg(QFontMetrics(name->font()).horizontalAdvance(name->fullText()))), 2000);
                QList<QWidget*> parts;
                for (QObject* o : c->header()->children())
                    if (auto* w = qobject_cast<QWidget*>(o); w && w->isVisibleTo(c->header()))
                        parts << w;
                for (int a = 0; a < parts.size(); ++a) {
                    QVERIFY2(c->header()->rect().contains(parts.at(a)->geometry()), qPrintable(who + QStringLiteral(" ") + parts.at(a)->objectName()));
                    for (int b = a + 1; b < parts.size(); ++b)
                        QVERIFY2(!parts.at(a)->geometry().intersects(parts.at(b)->geometry()),
                                 qPrintable(who + QStringLiteral(" ") + parts.at(a)->objectName() + QStringLiteral(" / ") + parts.at(b)->objectName()));
                }
            }
        }
    }
    s.settings.setDefaultRunner({});
    Language::install(*qApp, QStringLiteral("en"));
}

// The four screens of the mock-up, dark, for comparing by eye: set XSEMU_SHOTS_DIR to get them.
void TestRunnersPage::screenshotsOfTheMockUpScreens()
{
    const QString dir = qEnvironmentVariable("XSEMU_SHOTS_DIR");
    if (dir.isEmpty())
        QSKIP("XSEMU_SHOTS_DIR is not set");
    QDir().mkpath(dir);
    Theme::instance().setMode(Theme::Mode::Dark);
    LibraryRig rig(m_dir);
    rig.s.settings.setLanguage(QStringLiteral("es"));
    Language::install(*qApp, QStringLiteral("es"));
    MainWindow window(rig.s);
    window.resize(1280, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const auto shot = [&](Page p, const QString& name) {
        window.showPage(p);
        QTest::qWait(150);
        QVERIFY(window.grab().save(QDir(dir).filePath(name)));
    };
    shot(Page::Library, QStringLiteral("1 Biblioteca.png"));
    window.showGameDetails(rig.game);
    QTest::qWait(150);
    QVERIFY(window.grab().save(QDir(dir).filePath(QStringLiteral("2 Ficha del juego.png"))));
    shot(Page::Settings, QStringLiteral("3 Ajustes.png"));
    shot(Page::Runners, QStringLiteral("4 Runners.png"));
    window.resize(960, 600);
    shot(Page::Library, QStringLiteral("5 Biblioteca 960x600.png"));
    Language::install(*qApp, QStringLiteral("en"));
}

QTEST_MAIN(TestRunnersPage)
#include "tst_runnerspage.moc"
