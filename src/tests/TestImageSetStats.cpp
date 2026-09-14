// 20260915 ZJH M3-T3：图集统计——按 (节点, 来源) 聚合、跳过没跑通与 NaN、均值/σ/极值；边距按极差、取整方向保样本、零极差不出死限
#include <doctest/doctest.h>
#include "ImageSetStats.h"
#include <cmath>
#include <limits>
using namespace quartz::ui;

namespace {
BatchItemResult item(bool bRan, const QVector<std::pair<QString, double>>& vecVals) {
    BatchItemResult r;
    r.bRan = bRan;
    auto pDisplay = std::make_shared<quartz::vision::DisplayPack>();
    for (const auto& pr : vecVals) {
        quartz::abi::CheckItem ci;
        ci.strNode = QStringLiteral("找圆"); ci.strName = pr.first; ci.strSource = QStringLiteral("找圆.") + pr.first; ci.dValue = pr.second; ci.strUnit = QStringLiteral("px");
        pDisplay->items.push_back(ci);
    }
    r.pDisplay = pDisplay;
    return r;
}
}   // namespace

TEST_CASE("ImageSetStats: 聚合与统计") {
    const double kNaN = std::numeric_limits<double>::quiet_NaN();
    QVector<BatchItemResult> vec;
    vec.push_back(item(true, {{"diameter", 400.0}, {"roundness", 2.0}}));
    vec.push_back(item(true, {{"diameter", 404.0}, {"roundness", kNaN}}));
    vec.push_back(item(false, {{"diameter", 999.0}}));   // 没跑通：不算
    vec.push_back(item(true, {{"diameter", 396.0}}));
    const QVector<ItemStats> stats = imageSetStats(QStringLiteral("工位1"), vec);
    REQUIRE(stats.size() == 2);
    CHECK(stats[0].strSource == "找圆.diameter");
    CHECK(stats[0].strStation == "工位1");
    CHECK(stats[0].n == 3);
    CHECK(stats[0].dMin == doctest::Approx(396.0));
    CHECK(stats[0].dMax == doctest::Approx(404.0));
    CHECK(stats[0].dMean == doctest::Approx(400.0));
    CHECK(stats[0].dSigma == doctest::Approx(std::sqrt(32.0 / 3.0)));
    CHECK(stats[1].strSource == "找圆.roundness");
    CHECK(stats[1].n == 1);   // NaN 那张跳过
    CHECK(imageSetStats(QStringLiteral("x"), {}).isEmpty());
}

TEST_CASE("ImageSetStats: 上下限建议——按极差放边距，取整方向保住样本，零极差不出死限") {
    ItemStats s;
    s.dMin = 396.0; s.dMax = 404.0; s.dMean = 400.0; s.n = 3;
    LimitProposal p = proposeLimits(s, 10.0, 2);   // 极差 8，边距 0.8
    CHECK(p.dMin == doctest::Approx(395.2));
    CHECK(p.dMax == doctest::Approx(404.8));
    p = proposeLimits(s, 0.0, 2);                  // 0 边距：就是 min/max 本身
    CHECK(p.dMin == doctest::Approx(396.0));
    CHECK(p.dMax == doctest::Approx(404.0));
    ItemStats t; t.dMin = 1.2345; t.dMax = 1.2355; t.dMean = 1.235; t.n = 2;
    p = proposeLimits(t, 0.0, 2);                  // 取整方向：下限向下 1.23，上限向上 1.24
    CHECK(p.dMin == doctest::Approx(1.23));
    CHECK(p.dMax == doctest::Approx(1.24));
    ItemStats z; z.dMin = 50.0; z.dMax = 50.0; z.dMean = 50.0; z.n = 5;
    p = proposeLimits(z, 10.0, 1);                 // 零极差：按 |均值| 的 10% 放宽 → 45 / 55
    CHECK(p.dMin == doctest::Approx(45.0));
    CHECK(p.dMax == doctest::Approx(55.0));
    ItemStats zero; zero.n = 2;                    // 全 0：放宽到不是死限
    p = proposeLimits(zero, 10.0, 2);
    CHECK(p.dMin < 0.0);
    CHECK(p.dMax > 0.0);
}
