// 20260914 ZJH 跨线协调（架构线 → 界面线）：主从三个推送出口的桥。
//
// 这一层要守的只有一件事，但它失败起来极难查：**跨线程投递必须真的到得了主线程，且参数不丢**。
// 忘了注册元类型的后果是**运行期静默失效**——Qt 只在控制台吐一句 "Cannot queue arguments of type"，
// 界面上表现为"主从状态永远不更新"，而那时你会去查链路、查回调、查接线，最后才想到是元类型。
// 所以这里专门有一条用例真的从**另一条线程**发，再等事件循环，断言收到且内容一字不差。
#include <doctest/doctest.h>

#include "LinkBridge.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QThread>

using namespace quartz::ui;
using namespace quartz::link;

TEST_CASE("LinkBridge: 同线程投递也要过事件循环，参数一字不差") {
    LinkBridge bridge;
    QSignalSpy spy(&bridge, &LinkBridge::linkStateChanged);

    bridge.postLinkState(QStringLiteral("从机A"), SessionState::Handshaking);
    // 20260914 ZJH QueuedConnection：即便在同一条线程上调，信号也要等事件循环转一圈才发出来。
    // 断言"投递之后立刻还没到"，是为了钉住它确实是排队而不是直连——直连的话它会在链路线程上
    // 直接跑进界面代码，那是必崩的
    CHECK(spy.count() == 0);
    QCoreApplication::processEvents();
    REQUIRE(spy.count() == 1);
    CHECK(spy.at(0).at(0).toString() == QStringLiteral("从机A"));
    CHECK(spy.at(0).at(1).value<SessionState>() == SessionState::Handshaking);
}

TEST_CASE("LinkBridge: 从另一条线程发，主线程收得到——元类型没注册这条会红") {
    LinkBridge bridge;
    QSignalSpy spy(&bridge, &LinkBridge::linkStateChanged);

    // 20260914 ZJH 真起一条线程发。这是本文件存在的理由：元类型没注册时，Qt 会在跨线程投递那一刻
    // 拒绝排队并往控制台吐一句话，信号**永远不会到**——而同线程的那条用例照样通过（值不必经过
    // 元类型系统），于是漏掉它的话，问题只会在真机上出现
    QThread* pThread = QThread::create([&bridge] {
        bridge.postLinkState(QStringLiteral("从机B"), SessionState::Online);
    });
    pThread->start();
    REQUIRE(pThread->wait(3000));
    delete pThread;

    // 20260914 ZJH 投递是排到本线程（桥所在线程）的事件队列，转一圈才拿得到
    for (int i = 0; i < 50 && spy.count() == 0; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(2);
    }
    REQUIRE(spy.count() == 1);
    CHECK(spy.at(0).at(0).toString() == QStringLiteral("从机B"));
    CHECK(spy.at(0).at(1).value<SessionState>() == SessionState::Online);
}

TEST_CASE("LinkBridge: 件号错位与恢复共用一个出口，两个方向都带得动原因") {
    LinkBridge bridge;
    QSignalSpy spy(&bridge, &LinkBridge::partAlignChanged);

    bridge.postPartAlign(QStringLiteral("工位2"), false,
                         QStringLiteral("从机报第 128 件，主机在第 125 件"));
    bridge.postPartAlign(QStringLiteral("工位2"), true, QString());
    QCoreApplication::processEvents();

    REQUIRE(spy.count() == 2);
    CHECK_FALSE(spy.at(0).at(1).toBool());
    CHECK(spy.at(0).at(2).toString().contains(QStringLiteral("128")));   // 两个数要原样带到
    // 20260914 ZJH 恢复方向也要发：界面据此把告警**熄灭**。只发错位不发恢复的话，点完「复位对齐」
    // 屏幕上那条红字会一直挂着，操作员会以为没修好而反复点
    CHECK(spy.at(1).at(1).toBool());
    CHECK(spy.at(1).at(0).toString() == QStringLiteral("工位2"));
}

TEST_CASE("LinkBridge: 全线判定整条带过来，两张名单不丢") {
    LinkBridge bridge;
    QSignalSpy spy(&bridge, &LinkBridge::verdictReady);

    PartVerdict v;
    v.nPartKey = 4211;
    v.bOk = false;
    v.bTimedOut = true;
    v.lstMissing = {QStringLiteral("工位3")};
    v.lstNotOk = {QStringLiteral("工位1")};
    v.nReported = 2;
    v.nExpected = 3;
    v.nSpanUs = 18500;
    bridge.postVerdict(v);
    QCoreApplication::processEvents();

    REQUIRE(spy.count() == 1);
    const auto got = spy.at(0).at(0).value<PartVerdict>();
    CHECK(got.nPartKey == 4211);
    CHECK_FALSE(got.bOk);
    CHECK(got.bTimedOut);
    // 20260914 ZJH 两张名单**必须分开带到**：架构线文档 §3 Q2 的原话——「没检」与「检出不合格」
    // 绝不能显示成同一个红。lstMissing 是没到的（可能是从机掉线），lstNotOk 是判了不合格的（真有坏件），
    // 现场处置完全不同：前者去查网络，后者去查工艺
    REQUIRE(got.lstMissing.size() == 1);
    CHECK(got.lstMissing.first() == QStringLiteral("工位3"));
    REQUIRE(got.lstNotOk.size() == 1);
    CHECK(got.lstNotOk.first() == QStringLiteral("工位1"));
    CHECK(got.nReported == 2);
    CHECK(got.nExpected == 3);
    CHECK(got.nSpanUs == 18500);
}

// 20261018 ZJH Q13f-T5（设计 R9）：那头从机的产线状态——从链路线程发，主线程收到、四个字段一个不丢
TEST_CASE("Q13f-T5 LinkBridge: the slave line status crosses threads with every field") {
    LinkBridge bridge;
    QSignalSpy spy(&bridge, &LinkBridge::slaveLineChanged);
    QThread* pThread = QThread::create([&bridge] {
        bridge.postSlaveLine(QStringLiteral("从机A"), true, 0x0004, QStringLiteral("装不上"));
    });
    pThread->start();
    REQUIRE(pThread->wait(3000));
    delete pThread;
    for (int i = 0; i < 50 && spy.count() == 0; ++i) {   // 20261018 ZJH 转事件循环等投递
        QCoreApplication::processEvents();
        QThread::msleep(2);
    }
    REQUIRE(spy.count() == 1);
    CHECK(spy.at(0).at(0).toString() == QStringLiteral("从机A"));
    CHECK(spy.at(0).at(1).toBool());
    CHECK(spy.at(0).at(2).toInt() == 0x0004);
    CHECK(spy.at(0).at(3).toString() == QStringLiteral("装不上"));
}
