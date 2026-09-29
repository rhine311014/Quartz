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

// 20260922 ZJH **多条剖面的切分**（用户 09-22：「找线工具要像康耐视基恩士一样显示找线的曲线图」）。
// 卡尺只有一个量测框 ⇒ 一条波形；拟合直线有 numMeasures 个量测区（缺省 30）⇒ 30 条，
// 首尾相接扁平存在同一个数组里，每条多长由算子另给的 profileLen 字段说了算。
//
// 为什么这三行值得单测：**切错步长比没有这张图更糟**。相邻两条会被接成一条锯齿曲线，
// 看起来像"信号噪声极大"，用户据此把阈值调高——而真实波形其实很干净。
// 图是拿来做判断的，宁可退化成一条长曲线，也不能给一张错的。
TEST_CASE("剖面切分: 宁可退化成一条，也不给一张锯齿错图") {
    SUBCASE("正常：1200 个点、每条 40 ⇒ 30 条") {
        const ProfileSplit s = profileSplit(1200, 40);
        CHECK(s.nLen == 40);
        CHECK(s.nCurves == 30);
    }

    SUBCASE("卡尺那种单条：不给长度 ⇒ 整条就是一条") {
        // 卡尺不输出 profileLen，界面取到空表传 0。行为必须与加这个功能之前逐字相同
        const ProfileSplit s = profileSplit(256, 0);
        CHECK(s.nLen == 256);
        CHECK(s.nCurves == 1);
    }

    SUBCASE("**除不尽就整个退化**——最后那条残缺的会在图上拖出一条不存在的斜线") {
        const ProfileSplit s = profileSplit(1205, 40);   // 1205 = 30×40 + 5
        CHECK(s.nCurves == 1);
        CHECK(s.nLen == 1205);
    }

    SUBCASE("长度比总长还大：数对不上，退化") {
        const ProfileSplit s = profileSplit(40, 100);
        CHECK(s.nCurves == 1);
        CHECK(s.nLen == 40);
    }

    SUBCASE("每条只有 1 个点：画不成曲线，多半是调用方传错了，退化") {
        const ProfileSplit s = profileSplit(30, 1);
        CHECK(s.nCurves == 1);
        CHECK(s.nLen == 30);
    }

    SUBCASE("负数长度不许把条数算成负的或除零") {
        const ProfileSplit s = profileSplit(100, -5);
        CHECK(s.nCurves == 1);
        CHECK(s.nLen == 100);
    }

    SUBCASE("没数据：两个都是 0，调用方据此整块隐藏") {
        const ProfileSplit s = profileSplit(0, 40);
        CHECK(s.nLen == 0);
        CHECK(s.nCurves == 0);
    }
}

// 20260928 ZJH ⑤b P4（R14）：逐个检测里剖面只留一个（payloadInst）——顶部那行标出是第几个的；不是逐个的逐字同原来
TEST_CASE("⑤b P4 幅值曲线顶部: 逐个的加「幅值曲线 · #k」，不是逐个的原样") {
    CHECK(profileHeaderText(20.0, 3, 5, -1) == QStringLiteral("阈值 20 · 3 / 5 个候选过阈值 · 拖红线改阈值"));
    CHECK(profileHeaderText(20.0, 3, 5, 2) == QStringLiteral("幅值曲线 · #3 · 阈值 20 · 3 / 5 个候选过阈值 · 拖红线改阈值"));
    CHECK(profileHeaderText(12.5, 0, 0, 0) == QStringLiteral("幅值曲线 · #1 · 阈值 12.5 · 0 / 0 个候选过阈值 · 拖红线改阈值"));
}

// 20260928 ZJH ⑤b P5a（R9）：固定穴位模式的剖面标「幅值曲线 · 3 号穴」
TEST_CASE("⑤b P5a 幅值曲线顶部: 穴位模式写「k 号穴」") {
    CHECK(profileHeaderText(20.0, 3, 5, 2, true) == QStringLiteral("幅值曲线 · 3 号穴 · 阈值 20 · 3 / 5 个候选过阈值 · 拖红线改阈值"));
}
