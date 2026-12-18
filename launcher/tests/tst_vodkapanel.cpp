// XSEmu Reloaded, block 3: the page of VODKA's own settings.ini (VodkaSettingsPanel).
#include "core/VodkaSettingsFile.h"
#include "core/VodkaVersions.h"
#include "pages/VodkaSettingsPanel.h"
#include "theme/Theme.h"

#include <QComboBox>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

QString make(const QString& path)
{
    QByteArray text = "[picture]\n\n";
    for (const auto& k : VodkaVersions::keys())
        if (k.section == QLatin1String("picture") && text.indexOf("[untested]") < 0)
            text += "; label.\n; Values: x.\n" + k.key.toUtf8() + " = default\n\n";
    text += "[untested]\n\n";
    for (const auto& k : VodkaVersions::keys())
        if (k.section == QLatin1String("untested"))
            text += "; label.\n; Values: x.\n" + k.key.toUtf8() + " = default\n\n";
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(text);
    return path;
}

}

class TestVodkaPanel : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { Theme::instance().install(*qApp); }

    void showsWhatTheFileHoldsAndWritesWhatIsChosen()
    {
        QTemporaryDir dir;
        const QString ini = make(dir.filePath(QStringLiteral("settings.ini")));
        VodkaSettingsPanel panel;
        panel.setTarget(ini, false);
        QVERIFY(panel.rowCount() > 100);
        QComboBox* box = panel.combo(QStringLiteral("frame_rate"));
        QVERIFY(box);
        QVERIFY(box->isEnabled());
        QCOMPARE(box->currentData().toString(), QStringLiteral("default"));
        box->setCurrentIndex(box->findData(QStringLiteral("30")));
        emit box->activated(box->currentIndex());
        QCOMPARE(VodkaSettingsFile::value(ini, QStringLiteral("frame_rate")), QStringLiteral("30"));
    }

    void aChangeMadeElsewhereShowsWithoutTouchingTheFile()
    {
        QTemporaryDir dir;
        const QString ini = make(dir.filePath(QStringLiteral("settings.ini")));
        VodkaSettingsPanel panel;
        panel.setTarget(ini, false);
        QString error;
        QVERIFY(VodkaSettingsFile::set(ini, QStringLiteral("picture"), QStringLiteral("frame_rate"), QStringLiteral("60"), &error)); // the F10 menu
        QTRY_COMPARE_WITH_TIMEOUT(panel.combo(QStringLiteral("frame_rate"))->currentData().toString(), QStringLiteral("60"), 3000);
    }

    void aValueNobodyListedIsShownAsItIsAndKept()
    {
        QTemporaryDir dir;
        const QString ini = make(dir.filePath(QStringLiteral("settings.ini")));
        QString error;
        QVERIFY(VodkaSettingsFile::set(ini, QStringLiteral("picture"), QStringLiteral("frame_rate"), QStringLiteral("77"), &error));
        VodkaSettingsPanel panel;
        panel.setTarget(ini, false);
        QComboBox* box = panel.combo(QStringLiteral("frame_rate"));
        QVERIFY(box->currentText().contains(QStringLiteral("77")));
        QCOMPARE(VodkaSettingsFile::value(ini, QStringLiteral("frame_rate")), QStringLiteral("77")); // untouched
    }

    void noFileMeansNothingToEditAndNothingIsMade()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("settings.ini"));
        VodkaSettingsPanel panel;
        panel.setTarget(ini, false);
        QVERIFY(!panel.combo(QStringLiteral("frame_rate"))->isEnabled());
        QVERIFY(!QFile::exists(ini));
    }

    void experimentalIsFoldedAndOpens()
    {
        VodkaSettingsPanel panel;
        QVERIFY(!panel.experimentalShown());
        panel.setExperimentalShown(true);
        QVERIFY(panel.experimentalShown());
    }

    void theStripShowsOnlyWhileTheGameIsOpen()
    {
        QTemporaryDir dir;
        const QString ini = make(dir.filePath(QStringLiteral("settings.ini")));
        VodkaSettingsPanel panel;
        panel.show();
        panel.setTarget(ini, true);
        QVERIFY(panel.openStripShown());
        panel.setTarget(ini, false);
        QVERIFY(!panel.openStripShown());
        // while open, the controls stay usable: F10 does the same thing live
        panel.setTarget(ini, true);
        QVERIFY(panel.combo(QStringLiteral("frame_rate"))->isEnabled());
    }
};

QTEST_MAIN(TestVodkaPanel)
#include "tst_vodkapanel.moc"
