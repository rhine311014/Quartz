// 20260915 ZJH U-06：幅值曲线的纯几何——纵轴范围覆盖曲线/候选/±阈值/0 并留 5%、值↔像素往返、过阈值计数、坏值不炸
#include <doctest/doctest.h>
#include "ProfileMath.h"
#include <cmath>
#include <limits>
using namespace quartz::ui;

TEST_CASE("ProfileMath: 纵轴范围") {
    ProfileScale s = profileScale({10.0, 50.0, 30.0}, {-40.0, 25.0}, 20.0);
    // min = -40, max = 50，极差 90，5% = 4.5
    CHECK(s.dMin == doctest::Approx(-44.5));
    CHECK(s.dMax == doctest::Approx(54.5));
    s = profileScale({5.0, 6.0}, {}, 100.0);   // ±阈值撑开范围：-100 ~ 100
    CHECK(s.dMin < -100.0);
    CHECK(s.dMax > 100.0);
    s = profileScale({}, {}, 0.0);               // 全空：±1
    CHECK(s.dMin == doctest::Approx(-1.0));
    CHECK(s.dMax == doctest::Approx(1.0));
    s = profileScale({std::numeric_limits<double>::quiet_NaN(), 3.0}, {}, 0.0);   // NaN 跳过
    CHECK(s.dMax > 3.0);
}

TEST_CASE("ProfileMath: 值与像素往返、过阈值计数、QVariantList 转换") {
    const ProfileScale s{-10.0, 90.0};
    CHECK(valueToY(90.0, s, 20, 100) == doctest::Approx(20.0));    // 最大值在上沿
    CHECK(valueToY(-10.0, s, 20, 100) == doctest::Approx(120.0));  // 最小值在下沿
    CHECK(valueToY(40.0, s, 20, 100) == doctest::Approx(70.0));
    CHECK(yToValue(70.0, s, 20, 100) == doctest::Approx(40.0));
    CHECK(yToValue(valueToY(12.5, s, 20, 100), s, 20, 100) == doctest::Approx(12.5));
    CHECK(valueToY(1.0, ProfileScale{1.0, 1.0}, 20, 100) == doctest::Approx(20.0));   // 零极差不除零
    CHECK(passingCandidates({30.0, -25.0, 10.0, std::numeric_limits<double>::quiet_NaN()}, 20.0) == 2);
    CHECK(passingCandidates({}, 20.0) == 0);
    const QVector<double> v = toDoubles(QVariantList{1, 2.5, QStringLiteral("x")});
    REQUIRE(v.size() == 3);
    CHECK(v[1] == doctest::Approx(2.5));
    CHECK(v[2] == doctest::Approx(0.0));
}
