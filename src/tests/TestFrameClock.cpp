// 20260909 ZJH U1-e A（设计 §3.3/§3.6）：文件来源工位的内部节拍器。守三件事——连续模式按 fps 真的在出帧
// 且帧号递增、软触发模式只有 tick() 才出帧、stop() 幂等且必须及时返回（周期睡眠切小段的理由就在这条上：
// fps 低时整段睡下去会让「停止」按钮卡住整整一个周期）。不依赖 Qt 事件循环，也不碰相机与 HALCON
#include <doctest/doctest.h>
#include "FrameClock.h"
#include <QElapsedTimer>
#include <QMutex>
#include <QThread>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20260909 ZJH 收帧用：推帧回调在节拍线程上跑，读写都走锁（同 TestSolutionAssembler.cpp 的 Collector 手法）
struct FrameSink {
    QMutex               mutex;
    std::vector<FramePtr> vec;
    FrameClock::PushFn push() {
        return [this](const FramePtr& p) { QMutexLocker l(&mutex); vec.push_back(p); };
    }
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    FramePtr at(size_t i) { QMutexLocker l(&mutex); return vec.at(i); }
};

}

TEST_CASE("FrameClock: 连续模式按 fps 出帧、帧号递增、元数据齐全") {
    FrameSink sink;
    FrameClock clock(QStringLiteral("工位1"), 20.0, TriggerSource::Continuous);
    QString strErr;
    REQUIRE_MESSAGE(clock.start(sink.push(), true, &strErr), strErr.toStdString());
    // 20260909 ZJH 20 fps 跑 1 秒理论 20 帧，慢机器上打对折仍应 ≥10——阈值定得宽是有意的：这条用例要证明的是
    // 「节拍器真的在按周期出帧」，不是拿它当帧率精度的秒表（那是 soak 的事）
    QThread::msleep(1000);
    const size_t nCount = sink.count();
    CHECK(nCount >= 10);
    CHECK(clock.framesProduced() >= 10);

    const FramePtr p0 = sink.at(0);
    REQUIRE(p0);
    CHECK(p0->nFrameId == 1);                                  // 帧号从 1 起自增
    CHECK(p0->strCamera == QStringLiteral("文件回放"));          // 界面/日志上一眼看出这帧不是相机来的
    CHECK(p0->source == TriggerSource::Continuous);
    CHECK(p0->nTsUs > 0);
    // 20260909 ZJH 修复轮 1（M3）：件号 = 帧号（一帧一件）。恒 0 会让界面件号位一直显示「件号 —」
    CHECK(p0->nPartNo == p0->nFrameId);
    CHECK_FALSE(static_cast<bool>(p0->pKeepAlive));                          // 不占任何池块（设计 §3.3 的理由）
    // 帧号严格递增
    for (size_t i = 1; i < nCount; ++i) CHECK(sink.at(i)->nFrameId == sink.at(i - 1)->nFrameId + 1);
    clock.stop();
}

TEST_CASE("FrameClock: 软触发模式只有 tick() 出帧，一次一帧") {
    FrameSink sink;
    FrameClock clock(QStringLiteral("工位软"), 20.0, TriggerSource::Software);
    QString strErr;
    REQUIRE_MESSAGE(clock.start(sink.push(), false, &strErr), strErr.toStdString());
    QThread::msleep(300);                       // 20260909 ZJH 不连续：没人 tick 就一帧都不该有（20 fps 跑 300 ms 本该出 6 帧）
    CHECK(sink.count() == 0);
    CHECK(clock.tick());
    CHECK(sink.count() == 1);
    CHECK(clock.tick());
    CHECK(sink.count() == 2);
    CHECK(sink.at(1)->source == TriggerSource::Software);
    CHECK(sink.at(1)->nFrameId == 2);
    CHECK(clock.framesProduced() == 2);
    clock.stop();
    CHECK_FALSE(clock.tick());                  // 停了之后 tick 不再出帧
    CHECK(sink.count() == 2);
}

// 20260909 ZJH 修复轮 1（M2）：fps 两端都钳（原来只钳下界，上界大开会让周期算成 0 微秒、线程满速忙等）
TEST_CASE("FrameClock: 构造期 fps 两端钳到 [0.1,200]，0 与负数退回缺省 10") {
    CHECK(FrameClock(QStringLiteral("x"), 1e9, TriggerSource::Continuous).fps() == doctest::Approx(200.0));
    CHECK(FrameClock(QStringLiteral("x"), 0.001, TriggerSource::Continuous).fps() == doctest::Approx(0.1));
    CHECK(FrameClock(QStringLiteral("x"), 0.0, TriggerSource::Continuous).fps() == doctest::Approx(10.0));
    CHECK(FrameClock(QStringLiteral("x"), -3.0, TriggerSource::Continuous).fps() == doctest::Approx(10.0));
    CHECK(FrameClock(QStringLiteral("x"), 25.0, TriggerSource::Continuous).fps() == doctest::Approx(25.0));
}

TEST_CASE("FrameClock: 未 start 时 tick 返回假；start 需要非空推帧函数；重复 start 拒绝") {
    FrameClock clock(QStringLiteral("工位1"), 10.0, TriggerSource::Continuous);
    CHECK_FALSE(clock.tick());
    QString strErr;
    CHECK_FALSE(clock.start(FrameClock::PushFn(), true, &strErr));   // 空推帧函数 = 帧无处可去，是配置错不是"没事发生"
    CHECK_FALSE(strErr.isEmpty());
    FrameSink sink;
    REQUIRE(clock.start(sink.push(), true, &strErr));
    CHECK_FALSE(clock.start(sink.push(), true, &strErr));            // 已在跑
    clock.stop();
}

TEST_CASE("FrameClock: stop 幂等且 ≤200 ms 返回（低 fps 也不能等满一个周期）") {
    FrameSink sink;
    // 20260909 ZJH 0.5 fps = 2 秒一帧。整段 sleep 的实现会让 stop() 等到本周期结束才回（最坏 2 秒），
    // 切成 ≤50 ms 小段之后上界只剩一小段——这条用例就是钉住这个上界的
    FrameClock clock(QStringLiteral("工位慢"), 0.5, TriggerSource::Continuous);
    QString strErr;
    REQUIRE(clock.start(sink.push(), true, &strErr));
    QThread::msleep(100);
    QElapsedTimer timer;
    timer.start();
    clock.stop();
    CHECK(timer.elapsed() <= 200);
    clock.stop();                     // 幂等：再停一次不崩、不挂
    clock.stop();
    CHECK(timer.elapsed() <= 400);
}
