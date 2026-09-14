// 20260913 ZJH HC4-T2：HALCON 临时内存缓存策略。
//
// 这条出口的判据刻意**不测性能**——五轮交错实测下来三档的吞吐区间完全重叠（209–216 /
// 214–226 / 210–220 轮/秒），把它写成断言只会得到一条随机红灯。真正要钉住的是三件事：
//   ① 策略**真的设进了 HALCON**（从 HALCON 读回来，不是读我们自己存的副本——
//      读副本只能验证「我们记得自己设过」，那和「设进去了」不是一回事）；
//   ② 缺省是 Idle，且环境变量能覆盖（现场不改代码就能做 A/B）；
//   ③ init() 之后策略已经生效——它必须在**起任何工位线程之前**设好，
//      因为每线程的缓存是线程起来后才建的，事后再改收不回已经缓起来的那部分。
#include "HalconEngine.h"
#include <doctest/doctest.h>
#include <QString>

using namespace quartz::vision;
using Policy = HalconEngine::MemCachePolicy;

TEST_CASE("HALCON 内存缓存 ①: 三档都能设进去并读得回来") {
    QString strErr;
    REQUIRE_MESSAGE(HalconEngine::init(&strErr), strErr.toStdString());
    const Policy saved = HalconEngine::memCachePolicy();   // 跑完要还原，别影响别的用例

    for (Policy p : {Policy::Exclusive, Policy::Shared, Policy::Idle}) {
        INFO("policy = " << HalconEngine::memCachePolicyName(p).toStdString());
        REQUIRE_MESSAGE(HalconEngine::setMemCachePolicy(p, &strErr), strErr.toStdString());
        // 20260913 ZJH 从 HALCON 读回来——这一条才是「真的设进去了」的证据
        CHECK(HalconEngine::memCachePolicy() == p);
    }

    REQUIRE(HalconEngine::setMemCachePolicy(saved, &strErr));
    CHECK(HalconEngine::memCachePolicy() == saved);
}

TEST_CASE("HALCON 内存缓存 ②: 缺省是 Idle，环境变量可覆盖") {
    // 20260913 ZJH 缺省选 Idle 的依据是本机实测：4 线程 × 12 MP，五轮交错取中位——
    // exclusive 3233 MB / shared 3001 MB / idle **651 MB**，而三档吞吐区间完全重叠。
    // 省 2.58 GB 却量不出吞吐代价，所以缺省切到 Idle（见 docs/架构基线-HC4.md）
    const QByteArray baSaved = qgetenv("QUARTZ_HALCON_MEM_CACHE");

    qunsetenv("QUARTZ_HALCON_MEM_CACHE");
    CHECK(HalconEngine::defaultMemCachePolicy() == Policy::Idle);

    qputenv("QUARTZ_HALCON_MEM_CACHE", "exclusive");
    CHECK(HalconEngine::defaultMemCachePolicy() == Policy::Exclusive);
    qputenv("QUARTZ_HALCON_MEM_CACHE", "shared");
    CHECK(HalconEngine::defaultMemCachePolicy() == Policy::Shared);
    qputenv("QUARTZ_HALCON_MEM_CACHE", "IDLE");        // 大小写不敏感
    CHECK(HalconEngine::defaultMemCachePolicy() == Policy::Idle);
    qputenv("QUARTZ_HALCON_MEM_CACHE", "  shared  ");  // 前后空白要吃掉
    CHECK(HalconEngine::defaultMemCachePolicy() == Policy::Shared);
    qputenv("QUARTZ_HALCON_MEM_CACHE", "nonsense");    // 认不出的值 = 当没写，走缺省
    CHECK(HalconEngine::defaultMemCachePolicy() == Policy::Idle);

    if (baSaved.isEmpty()) qunsetenv("QUARTZ_HALCON_MEM_CACHE");
    else qputenv("QUARTZ_HALCON_MEM_CACHE", baSaved);
}

TEST_CASE("HALCON 内存缓存 ③: 策略名能进日志与报文") {
    CHECK(HalconEngine::memCachePolicyName(Policy::Exclusive) == QStringLiteral("exclusive"));
    CHECK(HalconEngine::memCachePolicyName(Policy::Shared) == QStringLiteral("shared"));
    CHECK(HalconEngine::memCachePolicyName(Policy::Idle) == QStringLiteral("idle"));
}
