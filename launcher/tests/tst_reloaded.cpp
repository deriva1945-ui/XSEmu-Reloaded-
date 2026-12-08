// XSEmu Reloaded's own pieces without a UI: what the game bar reads in larp's window title.
#include "ProgressParsers.h"

#include <QTest>

class TestReloaded : public QObject {
    Q_OBJECT

private slots:
    void windowTitleGivesTheFrameRate()
    {
        const auto t = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4 59 fps 17.1 ms/frame"));
        QCOMPARE(t.fps, 59.0);
        QCOMPARE(t.msPerFrame, 17.1);
        QVERIFY(!t.loadingPipelines);
        const auto comma = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4 59,5 FPS 16,8 ms / frame"));
        QCOMPARE(comma.fps, 59.5);
        QCOMPARE(comma.msPerFrame, 16.8);
    }

    void windowTitleGivesThePipelines()
    {
        const auto count = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4 Loading cached pipelines 1200/4800"));
        QVERIFY(count.loadingPipelines);
        QCOMPARE(count.pipelinesDone, 1200);
        QCOMPARE(count.pipelinesTotal, 4800);
        QCOMPARE(count.fps, -1.0);
        const auto pct = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4 Compiling pipelines 37%"));
        QCOMPARE(pct.pipelinesDone, 37);
        QCOMPARE(pct.pipelinesTotal, 100);
        const auto bare = ProgressParsers::windowTitle(QStringLiteral("Loading pipeline cache"));
        QVERIFY(bare.loadingPipelines);
        QCOMPARE(bare.pipelinesTotal, -1);
    }

    void aTitleWithoutStatsSaysNothing()
    {
        const auto t = ProgressParsers::windowTitle(QStringLiteral("LarpCity v1.2.4"));
        QCOMPARE(t.fps, -1.0);
        QCOMPARE(t.msPerFrame, -1.0);
        QVERIFY(!t.loadingPipelines);
        QVERIFY(!ProgressParsers::windowTitle({}).loadingPipelines);
    }
};

QTEST_GUILESS_MAIN(TestReloaded)
#include "tst_reloaded.moc"
