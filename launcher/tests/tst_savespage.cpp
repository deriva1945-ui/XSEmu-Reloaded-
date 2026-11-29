#include "AppSettings.h"
#include "CustomRunner.h"
#include "Paths.h"
#include "SaveTransfer.h"
#include "app/Services.h"
#include "shell/MainWindow.h"
#include "theme/Theme.h"
#include "widgets/ProgressBlock.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class TestSavesPage : public QObject {
    Q_OBJECT
private slots:
    void savesPageTransfersAndRestoresASlot();
    void customRunnerIsASaveSourceAndTarget();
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
    SaveTransfer::Target core;
    SaveTransfer::Target victory;
    for (const auto& target : SaveTransfer::targets(s.settings, s.runners.specs())) {
        if (target.runner == QLatin1String("xsemu"))
            core = target;
        else if (target.runner == QLatin1String("victory-nvidia"))
            victory = target;
    }
    QVERIFY(core.format && victory.format);
    QString error;
    QVERIFY2(SaveStore::write(core.root, *core.format, incoming, &error), qPrintable(error));
    QVERIFY2(SaveStore::write(victory.root, *victory.format, previous, &error), qPrintable(error));
    MainWindow w(s);
    w.resize(1280, 720);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.showPage(Page::Saves);
    QTRY_VERIFY(w.findChild<QAbstractButton*>(QStringLiteral("transferSave-xsemu-") + slot));
    auto* transfer = w.findChild<QAbstractButton*>(QStringLiteral("transferSave-xsemu-") + slot);
    // the page is filled by a scan and laid out a moment after the row exists; a click on a row that is
    // visible but not yet laid out (height 0) is not a click on the button at all
    QTRY_VERIFY(transfer->isVisibleTo(&w) && transfer->height() > 0);
    QTest::mouseClick(transfer, Qt::LeftButton);
    auto* destination = w.findChild<QComboBox*>(QStringLiteral("saveDestination"));
    auto* proceed = w.findChild<QAbstractButton*>(QStringLiteral("continueSaveOperation"));
    QVERIFY(destination && proceed);
    const int targetIndex = destination->findData(victory.runner);
    QVERIFY(targetIndex >= 0);
    destination->setCurrentIndex(targetIndex);
    QTest::mouseClick(proceed, Qt::LeftButton);
    const auto* progress = w.findChild<ProgressBlock*>(QStringLiteral("saveOperation"));
    QVERIFY(progress);
    QTRY_COMPARE(progress->state(), ProgressBlock::State::Finished);
    const auto copied = SaveStore::read(victory.root, *victory.format, slot, &error);
    QVERIFY2(copied, qPrintable(error));
    QCOMPARE(copied->blobs, incoming.blobs);

    QTRY_VERIFY(w.findChild<QAbstractButton*>(QStringLiteral("restoreSave-victory-nvidia")));
    QTest::mouseClick(w.findChild<QAbstractButton*>(QStringLiteral("restoreSave-victory-nvidia")), Qt::LeftButton);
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
    SaveTransfer::Target target;
    for (const auto& candidate : SaveTransfer::targets(s.settings, s.runners.specs())) {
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
    auto* transfer = w.findChild<QAbstractButton*>(QStringLiteral("transferSave-") + custom->id + QLatin1Char('-') + slot);
    QTRY_VERIFY2(transfer && transfer->isVisibleTo(&w) && transfer->height() > 0, "the custom runner's slot is a transfer source");
    QTest::mouseClick(transfer, Qt::LeftButton);
    auto* destination = w.findChild<QComboBox*>(QStringLiteral("saveDestination"));
    QVERIFY(destination);
    QVERIFY2(destination->findData(custom->id) < 0, "a slot is not offered to its own runner");
    QVERIFY2(destination->findData(QStringLiteral("xsemu")) >= 0, "the built-in runner is a destination");
}

QTEST_MAIN(TestSavesPage)
#include "tst_savespage.moc"
