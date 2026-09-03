// 20260903 ZJH 桥：工位线程上的发布回调 → 主线程信号，字段原样到达
#include <doctest/doctest.h>
#include "SignalBridge.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <thread>

using namespace quartz::vision;

TEST_CASE("SignalBridge: 跨线程发布在主线程发信号且字段正确") {
    quartz::ui::SignalBridge bridge;
    int nCalls = 0;
    QString strLastStation;
    quint64 nLastSeq = 0;
    bool bLastOk = false;
    Qt::HANDLE hSignalThread = nullptr;
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordPublished, &bridge,
                     [&](const QString& strStation, quint64 nRunSeq, bool bOk, bool, bool, qint64, quint64) {
                         ++nCalls; strLastStation = strStation; nLastSeq = nRunSeq; bLastOk = bOk; hSignalThread = QThread::currentThreadId();
                     });
    RecordPublisher publish = bridge.publisher();
    std::thread worker([&] {
        for (quint64 i = 1; i <= 5; ++i) {
            RunRecord rec;
            rec.strStation = "工位X";
            rec.nRunSeq = i;
            rec.bHasFrame = true;
            rec.report.bOk = (i % 2 == 1);
            publish(rec);
        }
    });
    worker.join();
    QElapsedTimer timer;
    timer.start();
    while (nCalls < 5 && timer.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // 20260903 ZJH 信号是 queued 的，要泵事件
    CHECK(nCalls == 5);
    CHECK(strLastStation == "工位X");
    CHECK(nLastSeq == 5);
    CHECK(bLastOk);
    CHECK(hSignalThread == QThread::currentThreadId());   // 在主线程发出，不在 worker 线程
}
