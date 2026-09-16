// 20260914 ZJH 用户 09-14 要求的「预览」态用的帧桥。
//
// 只有一条行为要守，但它很要紧：**只留最新一帧，旧的立即释放**。
// 理由不是性能上的讲究——`abi::FramePtr` 每持有一份就钉住一块帧池块，而池是定长的。预览时相机脱离
// 触发按帧率一直产，界面若来不及取就会攒住越来越多的块，最后把池吃光；那时候连"退出预览、把产线
// 重新拉起来"都拿不到块，等于用一个只为看画面的功能把机器锁死了。
//
// 用 use_count 直接断言"被覆盖的那一份当场释放了"，而不是断言"取到的是最后一帧"——后者在
// 实现改成"队列但只取队尾"时照样通过，而那种实现仍然会攒住块。
#include <doctest/doctest.h>

#include "PreviewBridge.h"

#include <QSignalSpy>

using namespace quartz;
using namespace quartz::ui;

namespace {

// 20260914 ZJH 造一帧。不放真图——本类对像素一无所知，只搬 shared_ptr；nFrameId 用来认出是哪一帧
abi::FramePtr makeFrame(quint64 nId) {
    auto p = std::make_shared<abi::Frame>();
    p->nFrameId = nId;
    return p;
}

}   // namespace

TEST_CASE("PreviewBridge: 取走的是最新一帧，且格子随即清空") {
    PreviewBridge bridge;
    CHECK(bridge.takeLatest() == nullptr);   // 还没来过帧：拿到空指针

    bridge.postFrame(makeFrame(1));
    bridge.postFrame(makeFrame(2));
    bridge.postFrame(makeFrame(3));

    const abi::FramePtr pGot = bridge.takeLatest();
    REQUIRE(pGot != nullptr);
    CHECK(pGot->nFrameId == 3);   // 中间那两帧被覆盖掉了
    // 20260914 ZJH 取走即清空：不清的话界面会把同一帧反复画，看上去像相机卡住了
    CHECK(bridge.takeLatest() == nullptr);
}

TEST_CASE("PreviewBridge: 被覆盖的那一帧当场释放——帧池块不许攒") {
    PreviewBridge bridge;
    // 20260914 ZJH 外面留一份引用，用 use_count 看桥里那一份有没有真的被放掉。
    // 这是本文件的核心断言：断言"取到的是最后一帧"在"队列但只取队尾"的实现下照样通过，
    // 而那种实现仍然会把帧池块攒光——只有 use_count 能把两者分开
    abi::FramePtr pFirst = makeFrame(1);
    CHECK(pFirst.use_count() == 1);
    bridge.postFrame(pFirst);
    CHECK(pFirst.use_count() == 2);        // 桥里持有一份

    bridge.postFrame(makeFrame(2));
    // 20260914 ZJH 第二帧一进来，第一帧就该被放掉——**不是**等到 takeLatest 才放
    CHECK(pFirst.use_count() == 1);

    bridge.postFrame(makeFrame(3));
    CHECK(pFirst.use_count() == 1);        // 连着来多少帧，第一帧都不该回来
}

TEST_CASE("PreviewBridge: 每帧都发信号——宁可多空转几次槽，也不能漏发导致画面卡住") {
    PreviewBridge bridge;
    QSignalSpy spy(&bridge, &PreviewBridge::framePosted);
    bridge.postFrame(makeFrame(1));
    bridge.postFrame(makeFrame(2));
    CHECK(spy.count() == 2);
    // 20260914 ZJH 为什么不做"没人取时就不发"这种优化：漏发一次界面就停在旧帧上，而用户正盯着它拧镜头。
    // 多发几次的代价只是界面线程多跑一次 takeLatest 拿到空指针就返回，便宜得多
    (void)bridge.takeLatest();
    bridge.postFrame(makeFrame(3));
    CHECK(spy.count() == 3);
}

TEST_CASE("PreviewBridge: clear() 放掉压着的那一帧——退出预览时要把块还给池") {
    PreviewBridge bridge;
    abi::FramePtr pFrame = makeFrame(7);
    bridge.postFrame(pFrame);
    CHECK(pFrame.use_count() == 2);
    // 20260914 ZJH 退出预览时若不清，这一帧会一直钉着一块帧池块，而那块正是产线重新启动时要用的
    bridge.clear();
    CHECK(pFrame.use_count() == 1);
    CHECK(bridge.takeLatest() == nullptr);
}
