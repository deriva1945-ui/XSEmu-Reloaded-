#include <chrono>
#include <filesystem>
#include <QTimeZone>
#include "core/SavePartidas.h"
#include "widgets/SegmentedControl.h"
#include "core/Paths.h"
#include "core/SaveSnapshots.h"
#include "pages/SavesPage.h"
#include "AppSettings.h"
#include "CustomRunner.h"
#include "Paths.h"
#include "SaveSnapshots.h"
#include "CloudFolders.h"
#include "SaveTransfer.h"
#include "app/Services.h"
#include "widgets/Button.h"
#include "widgets/OfferLine.h"
#include "shell/MainWindow.h"
#include "theme/Theme.h"
#include "widgets/ProgressBlock.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QScrollArea>
#include <QDirIterator>
#include <QTemporaryDir>
#include <QTest>

namespace {

// A made-up game in the library: its MicrosoftGame.config names an identity and a title id, which
// is what the Saves page finds the title's save folders by.
SaveTransfer::Title addGame(Services& s, const QString& root, const QString& identity, const QString& titleId)
{
    const QString folder = QDir(root).filePath(QStringLiteral("games/") + identity);
    QDir().mkpath(folder);
    QFile config(QDir(folder).filePath(QStringLiteral("MicrosoftGame.config")));
    if (config.open(QIODevice::WriteOnly))
        config.write(QStringLiteral("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<Game configVersion=\"1\">\n"
                                    "  <Identity Name=\"%1\" Publisher=\"CN=Example\" Version=\"1.2.0.0\" />\n  <TitleId>%2</TitleId>\n"
                                    "  <ExecutableList><Executable Name=\"Fixture.exe\" Id=\"Game\" /></ExecutableList>\n"
                                    "  <ShellVisuals DefaultDisplayName=\"%1\" PublisherDisplayName=\"Contoso\" />\n</Game>\n")
                         .arg(identity, titleId)
                         .toUtf8());
    config.close();
    s.settings.setGameFolders({QDir(root).filePath(QStringLiteral("games"))});
    s.library.rescanNow();
    for (const Game& game : s.library.games()) {
        if (game.identityName == identity)
            return SaveTransfer::titleOf(game).value_or(SaveTransfer::Title{});
    }
    return {};
}

// A click is hit-tested where the widget sits on screen, so a button that exists but is not laid out
// yet (height 0), or one laid out below its list's fold, is never clicked: the press lands on the
// page, the signal does not fire, and what the test looks for next is never built. The page also
// rebuilds its rows after every job, so the button is looked up again on each poll instead of held.
// Waits until the named button is laid out, scrolls it into its list's view, and clicks it; false
// when it never got there.
bool clickInView(QWidget* root, const QString& name)
{
    const auto ready = [root, &name]() -> QAbstractButton* {
        auto* button = root->findChild<QAbstractButton*>(name);
        if (!button || !button->isVisibleTo(root) || button->height() <= 0)
            return nullptr;
        for (QWidget* parent = button->parentWidget(); parent; parent = parent->parentWidget()) {
            if (auto* area = qobject_cast<QScrollArea*>(parent)) {
                area->ensureWidgetVisible(button, 0, 0);
                if (!area->viewport()->rect().contains(QRect(button->mapTo(area->viewport(), QPoint()), button->size())))
                    return nullptr;
                break;
            }
        }
        return button;
    };
    if (!QTest::qWaitFor([&] { return ready() != nullptr; }, 5000))
        return false;
    QTest::mouseClick(ready(), Qt::LeftButton);
    return true;
}

}

class TestSavesPage : public QObject {
    Q_OBJECT
private slots:
    void savesPageTransfersAndRestoresASlot();
    void customRunnerIsASaveSourceAndTarget();
    void importAsksAboutEachSlotThatIsDifferent();
    void theSavesShownAreThoseOfThePickedGame();
    void anotherPcThatPlayedAfterIsNamed();
    void oneDriveIsOfferedOnceAsTheCloudFolder();
    void googleDriveIsFoundInItsFolders();
    void googleDriveIsOfferedAfterOneDrive();
};

void TestSavesPage::savesPageTransfersAndRestoresASlot()
{
    QTemporaryDir roots;
    QVERIFY(roots.isValid());
    qputenv("XSEMU_LAUNCHER_DATA", roots.filePath(QStringLiteral("app")).toUtf8());
    qputenv("XCL_DATA_ROOT", roots.filePath(QStringLiteral("core")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", roots.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DXIL_CACHE", roots.filePath(QStringLiteral("dxil")).toUtf8());
    Theme::instance().install(*qApp);
    Services s;
    s.settings.setFirstLaunchDone(true);

    const QString slot = QStringLiteral("SARC0015");
    const auto time = QDateTime::currentDateTimeUtc();
    const Saves::Snapshot incoming{slot, QStringLiteral("Fixture slot"), time,
                                    {{QStringLiteral("Save Game Data"), "from Core"}}};
    const Saves::Snapshot previous{slot, QStringLiteral("Other fixture slot"), time,
                                    {{QStringLiteral("Save Game Data"), "old VIctory"}}};
    const SaveTransfer::Title title = addGame(s, roots.path(), QStringLiteral("ContosoStudios.SaveFixture"), QStringLiteral("1A2B3C4D"));
    QCOMPARE(title.id, QStringLiteral("1A2B3C4D"));
    SaveTransfer::Target core;
    SaveTransfer::Target victory;
    for (const auto& target : SaveTransfer::targets(title, s.settings, s.runners.specs())) {
        if (target.runner == QLatin1String("sandbar"))
            victory = target;
    }
    // the legacy Core 0.3.0 ran: the launcher no longer runs it, but its saves stay a source
    QVERIFY(SaveTransfer::retiredTargets(title, s.settings, s.runners.specs()).isEmpty());
    core = SaveTransfer::Target{QStringLiteral("xsemu"),
                                QDir(roots.filePath(QStringLiteral("core"))).filePath(QStringLiteral("ContosoStudios.SaveFixture/gamesave/00000000-0000-0000-0000-00001a2b3c4d")),
                                SaveStore::Format::Core};
    QVERIFY(victory.format);
    QString error;
    QVERIFY2(SaveStore::write(core.root, *core.format, incoming, &error), qPrintable(error));
    const auto retired = SaveTransfer::retiredTargets(title, s.settings, s.runners.specs());
    QCOMPARE(retired.size(), 1);
    QCOMPARE(retired.first().runner, QStringLiteral("xsemu"));
    QCOMPARE(QDir::cleanPath(retired.first().root), QDir::cleanPath(core.root));
    QVERIFY2(SaveStore::write(victory.root, *victory.format, previous, &error), qPrintable(error));
    MainWindow w(s);
    w.resize(1280, 720);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showPage(Page::Saves);
    QVERIFY2(clickInView(&w, QStringLiteral("transferSave-xsemu-") + slot), "the Core's slot has a Transfer button to click");
    auto* destination = w.findChild<QComboBox*>(QStringLiteral("saveDestination"));
    auto* proceed = w.findChild<QAbstractButton*>(QStringLiteral("continueSaveOperation"));
    QVERIFY(destination && proceed);
    const int targetIndex = destination->findData(victory.runner);
    QVERIFY(targetIndex >= 0);
    destination->setCurrentIndex(targetIndex);
    QVERIFY2(clickInView(&w, QStringLiteral("continueSaveOperation")), "the transfer dialog's Continue can be clicked");
    const auto* progress = w.findChild<ProgressBlock*>(QStringLiteral("saveOperation"));
    QVERIFY(progress);
    QTRY_COMPARE(progress->state(), ProgressBlock::State::Finished);
    const auto copied = SaveStore::read(victory.root, *victory.format, slot, &error);
    QVERIFY2(copied, qPrintable(error));
    QCOMPARE(copied->blobs, incoming.blobs);

    w.findChild<SavesPage*>()->showTab(SavesPage::Tab::Copies);
    QVERIFY2(clickInView(&w, QStringLiteral("restoreSave-sandbar")), "the backup the transfer made has a Restore button to click");
    QCOMPARE(progress->state(), ProgressBlock::State::Running);
    QTRY_COMPARE(progress->state(), ProgressBlock::State::Finished);
    const auto restored = SaveStore::read(victory.root, *victory.format, slot, &error);
    QVERIFY2(restored, qPrintable(error));
    QCOMPARE(restored->blobs, previous.blobs);
}

// A runner the user added is a save location like the curated ones: it has its own card on Saves,
// its slots transfer out, and the transfer dialog offers it as a destination.
void TestSavesPage::customRunnerIsASaveSourceAndTarget()
{
    QTemporaryDir roots;
    QVERIFY(roots.isValid());
    qputenv("XSEMU_LAUNCHER_DATA", roots.filePath(QStringLiteral("app")).toUtf8());
    qputenv("XCL_DATA_ROOT", roots.filePath(QStringLiteral("core")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", roots.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DXIL_CACHE", roots.filePath(QStringLiteral("dxil")).toUtf8());
    Theme::instance().install(*qApp);

    const QJsonObject source{{QStringLiteral("commit"), QString(40, QLatin1Char('a'))},
                             {QStringLiteral("tree"), QString(40, QLatin1Char('b'))},
                             {QStringLiteral("needsTables"), false},
                             {QStringLiteral("precache"), QStringLiteral("warm")}};
    const auto custom = CustomRunner::victory(QStringLiteral("fixture/victory"), source);
    QVERIFY(custom);
    {
        AppSettings seed(Paths::settingsFile());
        seed.setCustomRunner(custom->repo, source.toVariantMap());
    }
    Services s;
    s.settings.setFirstLaunchDone(true);

    const QString slot = QStringLiteral("SARC0015");
    const Saves::Snapshot incoming{slot, QStringLiteral("Custom runner slot"), QDateTime::currentDateTimeUtc(),
                                   {{QStringLiteral("Save Game Data"), "from the fork"}}};
    const SaveTransfer::Title title = addGame(s, roots.path(), QStringLiteral("ContosoStudios.SaveFixture"), QStringLiteral("1A2B3C4D"));
    SaveTransfer::Target target;
    for (const auto& candidate : SaveTransfer::targets(title, s.settings, s.runners.specs())) {
        if (candidate.runner == custom->id)
            target = candidate;
    }
    QVERIFY2(target.format, "the custom runner has a save format");
    QString error;
    QVERIFY2(SaveStore::write(target.root, *target.format, incoming, &error), qPrintable(error));

    MainWindow w(s);
    w.resize(1280, 720);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showPage(Page::Saves);
    QTRY_VERIFY(w.findChild<QWidget*>(QStringLiteral("saveRunner-") + custom->id));
    QVERIFY2(clickInView(&w, QStringLiteral("transferSave-") + custom->id + QLatin1Char('-') + slot), "the custom runner's slot is a transfer source");
    auto* destination = w.findChild<QComboBox*>(QStringLiteral("saveDestination"));
    QVERIFY(destination);
    QVERIFY2(destination->findData(custom->id) < 0, "a slot is not offered to its own runner");
    QVERIFY2(destination->findData(QStringLiteral("darner")) >= 0, "a curated runner is a destination");
    QVERIFY2(destination->findData(QStringLiteral("xsemu")) < 0, "a removed Core is never a destination");
}

// Without a game whose config names its title id there is nowhere to look; with two, the page shows
// the saves of the one picked, each title in its own save folders.
// Importing a file: a slot this PC lacks goes in, one it has the same is left, and each different one is
// asked about with the newest chosen; what is replaced is in the history and in the copies by slot.
void TestSavesPage::importAsksAboutEachSlotThatIsDifferent()
{
    QTemporaryDir roots;
    QVERIFY(roots.isValid());
    qputenv("XSEMU_LAUNCHER_DATA", roots.filePath(QStringLiteral("app")).toUtf8());
    qputenv("XCL_DATA_ROOT", roots.filePath(QStringLiteral("core")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", roots.filePath(QStringLiteral("runners")).toUtf8());
    Theme::instance().install(*qApp);
    Services s;
    s.settings.setFirstLaunchDone(true);
    const SaveTransfer::Title title = addGame(s, roots.path(), QStringLiteral("ContosoStudios.ImportFixture"), QStringLiteral("1A2B3C4E"));
    SaveTransfer::Target here;
    for (const auto& target : SaveTransfer::targets(title, s.settings, s.runners.specs())) {
        if (target.runner == QLatin1String("sandbar"))
            here = target;
    }
    QVERIFY(here.format);
    const QDateTime now = QDateTime::fromSecsSinceEpoch(QDateTime::currentSecsSinceEpoch(), QTimeZone::utc());
    const auto save = [](const QString& slot, const QDateTime& at, const QByteArray& data) {
        return Saves::Snapshot{slot, slot, at, {{QStringLiteral("Save Game Data"), data}}};
    };
    SaveTransfer::Target there = here;
    there.root = QDir(roots.filePath(QStringLiteral("other"))).filePath(title.id + QStringLiteral("/saves/0000000000000001/") + title.scid());
    QString error;
    // a slot's date is its folder's
    const auto put = [&error](const SaveTransfer::Target& t, const Saves::Snapshot& one) {
        const auto folders = [&t] {
            QStringList all;
            QDirIterator it(t.root, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext())
                all << it.next();
            return all;
        };
        const QStringList before = folders();
        if (!SaveStore::write(t.root, *t.format, one, &error))
            return false;
        for (const QString& dir : folders()) {
            if (!before.contains(dir))
                std::filesystem::last_write_time(QFileInfo(dir).filesystemAbsoluteFilePath(), std::filesystem::file_time_type::clock::now()
                                                     + std::chrono::seconds(QDateTime::currentDateTimeUtc().secsTo(one.modified)));
        }
        return true;
    };
    QVERIFY2(put(here, save("SARC0001", now, "same")), qPrintable(error));
    QVERIFY2(put(here, save("SARC0002", now.addDays(-2), "mine, older")), qPrintable(error));
    QVERIFY2(put(here, save("SARC0003", now, "mine, newer")), qPrintable(error));
    QVERIFY2(put(there, save("SARC0001", now, "same")), qPrintable(error));
    QVERIFY2(put(there, save("SARC0002", now, "file, newer")), qPrintable(error));
    QVERIFY2(put(there, save("SARC0003", now.addDays(-2), "file, older")), qPrintable(error));
    QVERIFY2(put(there, save("SARC0004", now, "only in the file")), qPrintable(error));

    MainWindow w(s);
    w.resize(1280, 720);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showPage(Page::Saves);
    auto* page = w.findChild<SavesPage*>();
    QVERIFY(page);
    QTRY_VERIFY(w.findChild<QWidget*>(QStringLiteral("saveRunner-sandbar")));
    // through a saves file, which keeps those dates
    const QString file = roots.filePath(QStringLiteral("other.xsemu-partidas"));
    QVERIFY2(SavePartidas::write(file, {title.package, title.id, title.name}, QStringLiteral("test"),
                                 {{here.runner, QStringLiteral("own"), QStringLiteral("victory"), QDir(roots.filePath(QStringLiteral("other"))).filePath(title.id)}}, false, &error),
             qPrintable(error));
    page->importFrom(file);
    auto* destination = w.findChild<QComboBox*>(QStringLiteral("saveDestination"));
    QVERIFY(destination);
    destination->setCurrentIndex(destination->findData(here.runner));
    QVERIFY(clickInView(&w, QStringLiteral("continueSaveOperation")));
    QTRY_VERIFY2(w.findChild<QWidget*>(QStringLiteral("importChosenSaves")), "the slots that differ are asked about");
    QVERIFY(!w.findChild<QWidget*>(QStringLiteral("saveConflict-SARC0001")));
    QVERIFY(!w.findChild<QWidget*>(QStringLiteral("saveConflict-SARC0004")));
    QCOMPARE(w.findChild<SegmentedControl*>(QStringLiteral("saveConflict-SARC0002"))->currentIndex(), 0);
    QCOMPARE(w.findChild<SegmentedControl*>(QStringLiteral("saveConflict-SARC0003"))->currentIndex(), 1);
    // nothing is written before the answer
    QVERIFY(!SaveStore::exists(here.root, *here.format, QStringLiteral("SARC0004")));
    QVERIFY(clickInView(&w, QStringLiteral("importChosenSaves")));
    const auto* progress = w.findChild<ProgressBlock*>(QStringLiteral("saveOperation"));
    QTRY_VERIFY(progress->isVisible() && progress->state() == ProgressBlock::State::Finished);
    const auto data = [&](const QString& slot) {
        const auto got = SaveStore::read(here.root, *here.format, slot, &error);
        return got ? got->blobs.first() : QByteArray();
    };
    QCOMPARE(data("SARC0001"), QByteArray("same"));
    QCOMPARE(data("SARC0002"), QByteArray("file, newer"));
    QCOMPARE(data("SARC0003"), QByteArray("mine, newer"));
    QCOMPARE(data("SARC0004"), QByteArray("only in the file"));
    const auto backups = SaveTransfer::backups(here, Paths::launcherDataDir());
    QCOMPARE(backups.size(), 1);
    QCOMPARE(backups.first().slot, QStringLiteral("SARC0002"));
    QCOMPARE(SaveSnapshots::list(Paths::launcherDataDir(), title.package).first().reason, QStringLiteral("import"));
}

void TestSavesPage::theSavesShownAreThoseOfThePickedGame()
{
    QTemporaryDir roots;
    QVERIFY(roots.isValid());
    qputenv("XSEMU_LAUNCHER_DATA", roots.filePath(QStringLiteral("app")).toUtf8());
    qputenv("XCL_DATA_ROOT", roots.filePath(QStringLiteral("core")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", roots.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DXIL_CACHE", roots.filePath(QStringLiteral("dxil")).toUtf8());
    Theme::instance().install(*qApp);
    Services s;
    s.settings.setFirstLaunchDone(true);
    MainWindow w(s);
    w.resize(1280, 720);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showPage(Page::Saves);
    QTRY_VERIFY(w.findChild<QWidget*>(QStringLiteral("savesNoGame")));
    auto* import = w.findChild<QWidget*>(QStringLiteral("importSaves"));
    auto* picker = w.findChild<QComboBox*>(QStringLiteral("savesGame"));
    QVERIFY(import && picker);
    QVERIFY(!import->isEnabled());
    auto* exportAll = w.findChild<QWidget*>(QStringLiteral("exportAllSaves"));
    QVERIFY(exportAll);
    QVERIFY(!exportAll->isEnabled()); // no game: nothing to export
    QVERIFY(!picker->isVisible());

    const SaveTransfer::Title first = addGame(s, roots.path(), QStringLiteral("ContosoStudios.SaveFixture"), QStringLiteral("1A2B3C4D"));
    const SaveTransfer::Title second = addGame(s, roots.path(), QStringLiteral("FabrikamGames.OtherFixture"), QStringLiteral("0BADF00D"));
    QCOMPARE(second.scid(), QStringLiteral("00000000-0000-0000-0000-00000badf00d"));
    SaveTransfer::Target victory;
    for (const auto& target : SaveTransfer::targets(second, s.settings, s.runners.specs())) {
        if (target.runner == QLatin1String("sandbar"))
            victory = target;
    }
    QVERIFY(victory.format);
    QVERIFY(victory.root.contains(QStringLiteral("/0BADF00D/")));
    QString error;
    QVERIFY2(SaveStore::write(victory.root, *victory.format,
                              {QStringLiteral("SARC0042"), QStringLiteral("Other title"), QDateTime::currentDateTimeUtc(), {{QStringLiteral("Save Game Data"), "b"}}},
                              &error),
             qPrintable(error));
    QTRY_VERIFY(picker->isVisible());
    QCOMPARE(picker->count(), 2);
    QVERIFY(import->isEnabled());
    const QString slot = QStringLiteral("transferSave-sandbar-SARC0042");
    picker->setCurrentIndex(picker->findData(second.package));
    QTRY_VERIFY(w.findChild<QWidget*>(slot));
    picker->setCurrentIndex(picker->findData(first.package));
    QTRY_VERIFY(!w.findChild<QWidget*>(slot));
    QTRY_VERIFY(w.findChild<QWidget*>(QStringLiteral("savesNoneYet"))); // the runners without saves share one card
    QVERIFY(!w.findChild<QWidget*>(QStringLiteral("saveRunner-sandbar")));
}

// The save history names another PC whose copies, brought back from the cloud folder, are newer than
// this PC's sessions, and says when the two took turns (a conflict).
void TestSavesPage::anotherPcThatPlayedAfterIsNamed()
{
    QTemporaryDir roots;
    QVERIFY(roots.isValid());
    qputenv("XSEMU_LAUNCHER_DATA", roots.filePath(QStringLiteral("app")).toUtf8());
    qputenv("XCL_DATA_ROOT", roots.filePath(QStringLiteral("core")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", roots.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DXIL_CACHE", roots.filePath(QStringLiteral("dxil")).toUtf8());
    Theme::instance().install(*qApp);
    Services s;
    s.settings.setFirstLaunchDone(true);
    MainWindow w(s);
    w.resize(1280, 720);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showPage(Page::Saves);
    const SaveTransfer::Title first = addGame(s, roots.path(), QStringLiteral("ContosoStudios.SaveFixture"), QStringLiteral("1A2B3C4D"));
    const SaveTransfer::Title second = addGame(s, roots.path(), QStringLiteral("FabrikamGames.OtherFixture"), QStringLiteral("0BADF00D"));
    auto copy = [&](const QString& stamp, const QString& host, bool fromCloud) {
        const QString folder = SaveSnapshots::root(Paths::launcherDataDir()) + QLatin1Char('/') + first.package + QStringLiteral("/larp/") + stamp;
        QVERIFY(QDir().mkpath(folder + QStringLiteral("/saves")));
        QJsonObject o{{QStringLiteral("reason"), QStringLiteral("session")}, {QStringLiteral("host"), host}};
        if (fromCloud)
            o.insert(QStringLiteral("fromCloud"), true);
        QFile f(folder + QStringLiteral("/snapshot.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(o).toJson());
    };
    copy(QStringLiteral("20261201-100000"), QStringLiteral("HERE"), false);
    copy(QStringLiteral("20261204-100000"), QStringLiteral("OTHER-PC"), true);
    auto* picker = w.findChild<QComboBox*>(QStringLiteral("savesGame"));
    QVERIFY(picker);
    QTRY_COMPARE(picker->count(), 2);
    picker->setCurrentIndex(picker->findData(second.package));
    picker->setCurrentIndex(picker->findData(first.package));
    QTRY_VERIFY(w.findChild<QLabel*>(QStringLiteral("cloudNewer")));
    QVERIFY(w.findChild<QLabel*>(QStringLiteral("cloudNewer"))->text().contains(QStringLiteral("OTHER-PC")));
    QVERIFY(!w.findChild<QLabel*>(QStringLiteral("cloudConflict")));

    copy(QStringLiteral("20261130-100000"), QStringLiteral("OTHER-PC"), true); // it played before this PC too
    picker->setCurrentIndex(picker->findData(second.package));
    picker->setCurrentIndex(picker->findData(first.package));
    QTRY_VERIFY(w.findChild<QLabel*>(QStringLiteral("cloudConflict")));
}

// with OneDrive on the PC and no cloud folder, the save history offers it in one line, once; the answer
// "Use OneDrive" makes it the cloud folder
void TestSavesPage::oneDriveIsOfferedOnceAsTheCloudFolder()
{
    QTemporaryDir roots;
    QVERIFY(roots.isValid());
    qputenv("XSEMU_LAUNCHER_DATA", roots.filePath(QStringLiteral("app")).toUtf8());
    qputenv("XCL_DATA_ROOT", roots.filePath(QStringLiteral("core")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", roots.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DXIL_CACHE", roots.filePath(QStringLiteral("dxil")).toUtf8());
    const QString oneDrive = roots.filePath(QStringLiteral("OneDrive"));
    QVERIFY(QDir().mkpath(oneDrive));
    const QByteArray realOneDrive = qgetenv("OneDrive");
    qputenv("OneDrive", oneDrive.toUtf8());
    qputenv("XSEMU_TEST_GOOGLE_DRIVE", QByteArray()); // no Google Drive here, whatever this PC has
    Theme::instance().install(*qApp);
    Services s;
    s.settings.setFirstLaunchDone(true);
    QVERIFY(s.settings.saveCloudFolder().isEmpty());
    MainWindow w(s);
    w.resize(1280, 720);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showPage(Page::Saves);
    const SaveTransfer::Title first = addGame(s, roots.path(), QStringLiteral("ContosoStudios.SaveFixture"), QStringLiteral("1A2B3C4D"));
    const SaveTransfer::Title second = addGame(s, roots.path(), QStringLiteral("FabrikamGames.OtherFixture"), QStringLiteral("0BADF00D"));
    const QString folder = SaveSnapshots::root(Paths::launcherDataDir()) + QLatin1Char('/') + first.package + QStringLiteral("/larp/20261201-100000");
    QVERIFY(QDir().mkpath(folder + QStringLiteral("/saves")));
    QFile f(folder + QStringLiteral("/snapshot.json"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("reason"), QStringLiteral("session")}}).toJson());
    f.close();
    auto* picker = w.findChild<QComboBox*>(QStringLiteral("savesGame"));
    QVERIFY(picker);
    QTRY_COMPARE(picker->count(), 2);
    picker->setCurrentIndex(picker->findData(second.package));
    picker->setCurrentIndex(picker->findData(first.package));
    QTRY_VERIFY(w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer")));
    QVERIFY(s.settings.offered(QStringLiteral("saveCloud")));
    // still there after the page draws again, until it is answered
    picker->setCurrentIndex(picker->findData(second.package));
    picker->setCurrentIndex(picker->findData(first.package));
    // the rows answer once the new title's scan has landed
    QTRY_VERIFY(w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer"))
                && w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer"))->yesButton()->isEnabled());
    w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer"))->yesButton()->click();
    QCOMPARE(s.settings.saveCloudFolder(), oneDrive);
    QTRY_VERIFY(!w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer")));
    if (realOneDrive.isEmpty())
        qunsetenv("OneDrive");
    else
        qputenv("OneDrive", realOneDrive);
}

// XSEmu Reloaded: Google Drive for desktop's "My Drive", found in made-up folders laid out as its
// streamed drive is (no Google Drive needed on this PC)
void TestSavesPage::googleDriveIsFoundInItsFolders()
{
    QTemporaryDir roots;
    QVERIFY(roots.isValid());
    const auto make = [&](const QString& volume, const QStringList& folders) {
        const QString root = roots.filePath(volume);
        for (const QString& f : folders)
            QDir().mkpath(QDir(root).filePath(f));
        QDir().mkpath(root);
        return root;
    };
    // its name in the account's language, beside the shared drives and the hidden shortcuts
    const QString spanish = make(QStringLiteral("es"), {QStringLiteral(".shortcut-targets-by-id"), QStringLiteral("Unidades compartidas"),
                                                         QStringLiteral("Mi unidad")});
    QCOMPARE(CloudFolders::myDriveIn(spanish), QDir::cleanPath(spanish + QStringLiteral("/Mi unidad")));
    // a language not in the list: the one folder that is not shared drives or other computers
    const QString other = make(QStringLiteral("xx"), {QStringLiteral("Shared drives"), QStringLiteral("Other computers"), QStringLiteral("Mi Disku")});
    QCOMPARE(CloudFolders::myDriveIn(other), QDir::cleanPath(other + QStringLiteral("/Mi Disku")));
    // two that could be it, or none: nothing is offered
    QVERIFY(CloudFolders::myDriveIn(make(QStringLiteral("two"), {QStringLiteral("Uno"), QStringLiteral("Dos")})).isEmpty());
    QVERIFY(CloudFolders::myDriveIn(make(QStringLiteral("none"), {QStringLiteral("Shared drives")})).isEmpty());
    QVERIFY(CloudFolders::myDriveIn(roots.filePath(QStringLiteral("missing"))).isEmpty());
    QCOMPARE(CloudFolders::proposedIn(QStringLiteral("G:/My Drive")), QStringLiteral("G:/My Drive/XSEmu Reloaded"));

    // DriveFS's preferences: each account's mirrored folder, then its mount point as a drive root
    const QByteArray prefs = R"({"per_account_preferences":[{"key":"1","value":{"mount_point_path":"G","mirror_path":"D:\\Drive"}},)"
                             R"({"key":"2","value":{"mount_point_path":"H:\\"}}]})";
    QCOMPARE(CloudFolders::preferencePaths(prefs), (QStringList{QStringLiteral("D:\\Drive"), QStringLiteral("G:/"), QStringLiteral("H:/")}));
    QVERIFY(CloudFolders::preferencePaths("not json").isEmpty());

    // the whole search, pointed at a made-up volume
    const QByteArray real = qgetenv("XSEMU_TEST_GOOGLE_DRIVE");
    qputenv("XSEMU_TEST_GOOGLE_DRIVE", spanish.toUtf8());
    QCOMPARE(CloudFolders::googleDrive(), QDir::cleanPath(spanish + QStringLiteral("/Mi unidad")));
    qputenv("XSEMU_TEST_GOOGLE_DRIVE", QByteArray());
    QVERIFY(CloudFolders::googleDrive().isEmpty());
    qputenv("XSEMU_TEST_GOOGLE_DRIVE", real);
}

// OneDrive's line first; once it is turned down, Google Drive's, once; accepting it makes
// "<My Drive>/XSEmu Reloaded" the cloud folder
void TestSavesPage::googleDriveIsOfferedAfterOneDrive()
{
    QTemporaryDir roots;
    QVERIFY(roots.isValid());
    qputenv("XSEMU_LAUNCHER_DATA", roots.filePath(QStringLiteral("app")).toUtf8());
    qputenv("XCL_DATA_ROOT", roots.filePath(QStringLiteral("core")).toUtf8());
    qputenv("XSEMU_RUNNERS_DIR", roots.filePath(QStringLiteral("runners")).toUtf8());
    qputenv("XCL_DXIL_CACHE", roots.filePath(QStringLiteral("dxil")).toUtf8());
    const QString oneDrive = roots.filePath(QStringLiteral("OneDrive"));
    QVERIFY(QDir().mkpath(oneDrive));
    const QString volume = roots.filePath(QStringLiteral("GoogleDrive"));
    QVERIFY(QDir().mkpath(volume + QStringLiteral("/My Drive")));
    QVERIFY(QDir().mkpath(volume + QStringLiteral("/Shared drives")));
    const QByteArray realOneDrive = qgetenv("OneDrive");
    qputenv("OneDrive", oneDrive.toUtf8());
    qputenv("XSEMU_TEST_GOOGLE_DRIVE", volume.toUtf8());
    Theme::instance().install(*qApp);
    Services s;
    s.settings.setFirstLaunchDone(true);
    MainWindow w(s);
    w.resize(1280, 720);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showPage(Page::Saves);
    const SaveTransfer::Title title = addGame(s, roots.path(), QStringLiteral("ContosoStudios.SaveFixture"), QStringLiteral("1A2B3C4D"));
    const QString folder = SaveSnapshots::root(Paths::launcherDataDir()) + QLatin1Char('/') + title.package + QStringLiteral("/larp/20261201-100000");
    QVERIFY(QDir().mkpath(folder + QStringLiteral("/saves")));
    QFile f(folder + QStringLiteral("/snapshot.json"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("reason"), QStringLiteral("session")}}).toJson());
    f.close();
    auto* picker = w.findChild<QComboBox*>(QStringLiteral("savesGame"));
    QVERIFY(picker);
    QTRY_VERIFY(picker->findData(title.package) >= 0);
    picker->setCurrentIndex(picker->findData(title.package));
    // one line at a time: OneDrive's
    QTRY_VERIFY(w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer"))
                && w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer"))->noButton()->isEnabled());
    QVERIFY(!w.findChild<OfferLine*>(QStringLiteral("saveCloudGoogleOffer")));
    QVERIFY(!s.settings.offered(QStringLiteral("saveCloudGoogle")));
    w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer"))->noButton()->click();
    QTRY_VERIFY(!w.findChild<OfferLine*>(QStringLiteral("saveCloudOffer")));
    QTRY_VERIFY(w.findChild<OfferLine*>(QStringLiteral("saveCloudGoogleOffer"))
                && w.findChild<OfferLine*>(QStringLiteral("saveCloudGoogleOffer"))->yesButton()->isEnabled());
    QVERIFY(s.settings.offered(QStringLiteral("saveCloudGoogle")));
    QVERIFY(s.settings.saveCloudFolder().isEmpty());
    w.findChild<OfferLine*>(QStringLiteral("saveCloudGoogleOffer"))->yesButton()->click();
    const QString chosen = QDir::cleanPath(volume + QStringLiteral("/My Drive/XSEmu Reloaded"));
    QCOMPARE(s.settings.saveCloudFolder(), chosen);
    QVERIFY(QFileInfo(chosen).isDir());
    QTRY_VERIFY(!w.findChild<OfferLine*>(QStringLiteral("saveCloudGoogleOffer")));
    if (realOneDrive.isEmpty())
        qunsetenv("OneDrive");
    else
        qputenv("OneDrive", realOneDrive);
    qunsetenv("XSEMU_TEST_GOOGLE_DRIVE");
}

QTEST_MAIN(TestSavesPage)
#include "tst_savespage.moc"
