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
#include <QDate>
#include <QFileInfo>
#include <QString>
#include <QTemporaryDir>
#include <QThread>              // 20261029 ZJH 审核 A2-18：逻辑处理器数
#include <algorithm>            // 20261029 ZJH std::max
#include <condition_variable>   // 20261029 ZJH 审核 A2-18：让设了预算的线程都活着
#include <mutex>
#include <thread>
#include <vector>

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

// ============================================================================
// 20260929 ZJH 讲义精读 P3：运行时库与授权信息（get_system）
// ============================================================================
TEST_CASE("HalconEngine 讲义精读 P3: 到期天数——ISO 日期 / 带时间 / 永久 / 过期 / 乱写") {
    const QDate today(2026, 9, 29);
    CHECK(HalconEngine::daysToExpiry(QStringLiteral("2026-10-29"), today) == 30);
    CHECK(HalconEngine::daysToExpiry(QStringLiteral("2026-09-29"), today) == 0);                 // 今天到期
    CHECK(HalconEngine::daysToExpiry(QStringLiteral("2026-10-01T23:59:59"), today) == 2);        // 带时间也吃
    CHECK(HalconEngine::daysToExpiry(QStringLiteral("2026-09-19"), today) == -10);               // 已过期为负
    CHECK(HalconEngine::daysToExpiry(QStringLiteral("permanent"), today) == -1);                 // 永久：不适用
    CHECK(HalconEngine::daysToExpiry(QStringLiteral("PERMANENT"), today) == -1);
    CHECK(HalconEngine::daysToExpiry(QString(), today) == -1);
    CHECK(HalconEngine::daysToExpiry(QStringLiteral("not-a-date"), today) == -1);
}

TEST_CASE("HalconEngine 讲义精读 P3: 本机运行时信息读得到——版本、库路径、授权有效，摘要一行说全") {
    REQUIRE(HalconEngine::init(nullptr));
    const HalconRuntimeInfo info = HalconEngine::runtimeInfo();
    INFO(HalconEngine::runtimeSummary(info).toStdString());
    CHECK(info.strVersion.startsWith(QStringLiteral("26.")));   // 本机是 26.05
    CHECK_FALSE(info.strFileVersion.isEmpty());
    CHECK(info.strLibrary.contains(QStringLiteral("halcon"), Qt::CaseInsensitive));   // 实际加载的库
    CHECK(info.bXl);                                              // 本工程定义了 HC_LARGE_IMAGES，链的是 XL 版
    CHECK(info.bLicenseValid);                                    // 本机能跑全量用例，授权必然有效
    CHECK_FALSE(info.strExpiry.isEmpty());                        // 到期日或 permanent，总有一个
    // 20260929 ZJH 模块 / 最高版本**不断言非空**：本机开发授权实测这两格就是空的（文档：取不到给空串），
    // 换成运行时授权才有。只钉「空的时候摘要写未取到、授权段落不留空格子」
    CHECK_FALSE(HalconEngine::licenseText(info).contains(QStringLiteral("最高  ")));
    // 20260929 ZJH 摘要与授权段落里该有的词
    const QString strSummary = HalconEngine::runtimeSummary(info);
    CHECK(strSummary.contains(info.strVersion));
    CHECK(strSummary.contains(info.strLibrary));
    CHECK(strSummary.contains(QStringLiteral("XL 版")));
    const QString strLic = HalconEngine::licenseText(info);
    CHECK_FALSE(strLic.contains(QStringLiteral("授权无效")));
    // 20260929 ZJH 无效授权的措辞（手造一份，不依赖本机状态）
    HalconRuntimeInfo bad;
    CHECK(HalconEngine::licenseText(bad) == QStringLiteral("授权无效"));
}

// ============================================================================
// 20260929 ZJH 讲义精读 P4：实数 FFT 优化数据的生成与读取（写临时目录，绝不碰真实 config）
// ============================================================================
TEST_CASE("HalconEngine 讲义精读 P4: 图幅清单解析——格式、下限、空清单都说清") {
    QVector<QSize> vec;
    QString strErr;
    REQUIRE(HalconEngine::parseFftSizes(QStringLiteral("5472x3648, 2048X2048"), &vec, &strErr));
    REQUIRE(vec.size() == 2);
    CHECK(vec[0] == QSize(5472, 3648));
    CHECK(vec[1] == QSize(2048, 2048));              // x 不分大小写、逗号后空格也认
    CHECK_FALSE(HalconEngine::parseFftSizes(QStringLiteral("5472"), &vec, &strErr));
    CHECK(strErr.contains(QStringLiteral("宽x高")));
    CHECK_FALSE(HalconEngine::parseFftSizes(QStringLiteral("4x4"), &vec, &strErr));   // 宽高都要 ≥ 8
    CHECK_FALSE(HalconEngine::parseFftSizes(QStringLiteral("axb"), &vec, &strErr));
    CHECK_FALSE(HalconEngine::parseFftSizes(QString(), &vec, &strErr));
    CHECK(strErr.contains(QStringLiteral("没给图幅")));
    CHECK(HalconEngine::fftOptimizationPath().endsWith(QStringLiteral("/config/halcon_fft_optimization.dat")));
}

TEST_CASE("HalconEngine 讲义精读 P4: 生成优化数据写到给定路径、不留 .tmp；读得回来；坏路径说清") {
    REQUIRE(HalconEngine::init(nullptr));
    QTemporaryDir tmp;   // 用例一律写临时目录：exe 目录就是用户现场
    REQUIRE(tmp.isValid());
    const QString strPath = tmp.filePath(QStringLiteral("sub/halcon_fft_optimization.dat"));   // 子目录不存在也要能建
    QString strErr;
    REQUIRE_MESSAGE(HalconEngine::optimizeRftAndSave({QSize(256, 256)}, strPath, &strErr), strErr.toStdString());
    CHECK(QFileInfo(strPath).size() > 0);
    CHECK_FALSE(QFileInfo::exists(strPath + QStringLiteral(".tmp")));   // 先写临时文件再换名，换完不留
    CHECK(HalconEngine::loadFftOptimization(strPath, &strErr));
    // 20260929 ZJH 坏路径：读失败给原因；空图幅清单直接拒
    CHECK_FALSE(HalconEngine::loadFftOptimization(tmp.filePath(QStringLiteral("no_such.dat")), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(HalconEngine::optimizeRftAndSave({}, strPath, &strErr));
}

// ============================================================================
// 20261029 ZJH 审核 A2-18 / A6-3：setThreadNum 设完要读回核对。各线程的 HALCON 专属线程预算（tsp_thread_num）之和超过逻辑处理器数时，
// 20261029 ZJH 后设的线程 SetSystem 不抛异常、读回 -1（Q12b 10-15 实测）——原来照样返回真，调用方的 Warn 永远报不出来
// ============================================================================
TEST_CASE("Audit A2-18 HalconEngine::setThreadNum reads tsp_thread_num back: a thread whose budget did not take (sum over the processors) gets false with the read-back value; budgets are released when the threads end") {
    REQUIRE(HalconEngine::init(nullptr));
    const int nThreads = std::max(2, QThread::idealThreadCount());   // 20261029 ZJH 线程数 = 逻辑处理器数：每条设 2，总和必超
    struct Row {
        bool    bOk = false;      // 20261029 ZJH setThreadNum 的返回
        Hlong   nRead = 0;        // 20261029 ZJH 设完读回的值
        QString strErr;           // 20261029 ZJH setThreadNum 交出的原因
    };
    std::vector<Row> vecRows(static_cast<size_t>(nThreads));   // 20261029 ZJH 每条线程一行
    std::mutex mtx;                 // 20261029 ZJH 护下面两个
    std::condition_variable cv;     // 20261029 ZJH 放线程走 / 等线程设完
    bool bRelease = false;          // 20261029 ZJH 放它们结束（之前一直活着：专属预留随线程活着）
    int nSet = 0;                   // 20261029 ZJH 设完了几条
    std::vector<std::thread> vecTh;  // 20261029 ZJH 线程
    for (int i = 0; i < nThreads; ++i) {   // 20261029 ZJH 逐条起
        vecTh.emplace_back([&, i] {
            Row& r = vecRows[static_cast<size_t>(i)];                  // 20261029 ZJH 本线程那一行
            r.bOk = HalconEngine::setThreadNum(2, &r.strErr);          // 20261029 ZJH 被测：设 2
            try {
                r.nRead = HalconCpp::HSystem::GetSystem("tsp_thread_num")[0].L();   // 20261029 ZJH 自己再读一次（对照）
            } catch (...) {
                r.nRead = 0;                                           // 20261029 ZJH 读不到
            }
            std::unique_lock<std::mutex> lk(mtx);                      // 20261029 ZJH 报到、等放行
            ++nSet;
            cv.notify_all();
            cv.wait(lk, [&] { return bRelease; });                     // 20261029 ZJH 活到放行（预留不提前放掉）
        });
    }
    {
        std::unique_lock<std::mutex> lk(mtx);                          // 20261029 ZJH 等全部设完
        cv.wait(lk, [&] { return nSet == nThreads; });
    }
    int nFallen = 0;                // 20261029 ZJH 没设上（读回 ≠ 2）的条数
    for (int i = 0; i < nThreads; ++i) {   // 20261029 ZJH 逐条核：返回值与读回一致
        const Row& r = vecRows[static_cast<size_t>(i)];
        INFO("thread " << i << " read " << static_cast<long long>(r.nRead) << " err " << r.strErr.toStdString());
        CHECK(r.bOk == (r.nRead == 2));                                // 20261029 ZJH 读回 ≠ 所设就得返回假（原来一律真）
        if (r.nRead != 2) {                                            // 20261029 ZJH 落空的那条
            ++nFallen;
            CHECK(r.strErr.contains(QString::number(r.nRead)));        // 20261029 ZJH 原因里带读回值
        }
    }
    CHECK(nFallen > 0);             // 20261029 ZJH 前提：总和超了，确有落空的（否则这条用例什么都没测到）
    {
        std::lock_guard<std::mutex> lk(mtx);                           // 20261029 ZJH 放行
        bRelease = true;
    }
    cv.notify_all();
    for (std::thread& th : vecTh) th.join();   // 20261029 ZJH 收线程
    // 20261029 ZJH 这段测：线程结束后专属预留放掉了——新起一条线程设 2 照样设得上（也保证本用例不把后面的用例拖进「总和已超」）
    bool bFreshOk = false;          // 20261029 ZJH 新线程设成了没有
    QString strFreshErr;            // 20261029 ZJH 新线程的原因
    std::thread thFresh([&] { bFreshOk = HalconEngine::setThreadNum(2, &strFreshErr); });
    thFresh.join();
    INFO("fresh thread: " << strFreshErr.toStdString());
    CHECK(bFreshOk);
}
