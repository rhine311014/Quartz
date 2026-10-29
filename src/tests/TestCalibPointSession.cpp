// 20260913 ZJH M5-T2 Q3：采点会话。
//
// 本类存在的理由只有一条：**指得出是哪一个点采错了**。所以这一份的核心用例也只有一条——
// 九个点里把第 4 个的机械坐标「输错一位」（100.0 敲成 10.0），会话必须点名第 4 个点。
//
// 为什么不能只看「谁的残差最大」：坏点会把最小二乘整体**拖歪**，拟合朝它让步之后，
// 每个点的残差都变大，最大残差未必落在真凶身上。留一法（逐个拿掉重解，看总残差改善多少）
// 才是可靠的判据——与 Q2 的留出法同一个思路：不要用参与拟合的数据去评判拟合本身。
//
// 五组判据：
//   ① 好点集：残差是数值噪声级，不误报离群点（**不冤枉好人**和**抓得住坏人**同样要紧）。
//   ② 输错一位的点被点名，且报得出「排除它能好多少倍」。
//   ③ 排除/恢复：现场怀疑某点时先排除看看，而不是直接删。
//   ④ 共线退化在采点**过程中**就报出来，不是等走完一圈。
//   ⑤ 点数不足时说还差几个；投影要 4 点、仿射要 3 点；非有限数当场拒收。
#include <doctest/doctest.h>
#include "CalibPointSession.h"
#include <cmath>

using namespace quartz::vision;

namespace {

constexpr double kPi = 3.14159265358979323846;

// 20260913 ZJH 合成真值：世界 = 相似变换(像素)。口径与 ICalibView 一致（X∥col、Y∥row）
struct Truth {
    double dScale, dTheta, dTx, dTy;
    void map(double dRow, double dCol, double* pX, double* pY) const {
        const double s = dScale * std::sin(dTheta), c = dScale * std::cos(dTheta);
        *pX = s * dRow + c * dCol + dTx;
        *pY = c * dRow - s * dCol + dTy;
    }
};

// 20260913 ZJH 九点走位：3×3 铺开，覆盖大半个画面（现场该这么走）
CalibPointSession makeNinePoints(const Truth& truth) {
    CalibPointSession sess;
    sess.setImageSize(1280, 960);
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CalibSessionPoint p;
            p.dRow = 120.0 + i * 350.0;
            p.dCol = 160.0 + j * 480.0;
            truth.map(p.dRow, p.dCol, &p.dXMm, &p.dYMm);
            p.pixelSource = CalibCoordSource::Upstream;   // 像素来自找圆这类上游节点
            p.worldSource = CalibCoordSource::Manual;     // 机械坐标是人手输的——正是最容易输错的那一路
            sess.addPoint(p);
        }
    }
    return sess;
}

const Truth kTruth{0.05, 18.0 * kPi / 180.0, 12.0, -7.5};

}   // namespace

// ============================================================================
// ① 好点集：不误报
// ============================================================================
// 20260913 ZJH 「抓得住坏人」与「不冤枉好人」同样要紧。一个动不动就点名好点的诊断，
// 现场用两次就再也不看了——那等于这个功能不存在
TEST_CASE("采点会话 ①: 九个好点——残差是噪声级，不误报离群点") {
    CalibPointSession sess = makeNinePoints(kTruth);
    const CalibSessionStatus& st = sess.status();
    INFO("提示：", st.strHint.toStdString());
    CHECK(st.bSolvable);
    CHECK(st.nEnabled == 9);
    CHECK(st.nNeeded == 0);
    CHECK_FALSE(st.bDegenerate);
    CHECK(st.dRmsMm < 1e-9);
    CHECK(st.nOutlierIndex == -1);                 // 不冤枉好人
    CHECK(st.lstAdvice.isEmpty());
    CHECK(st.strHint.contains(QStringLiteral("可以保存")));
    // 覆盖度：3×3 铺开应当盖住画面很大一块
    CHECK(st.dHullRatio > 0.4);   // 实测 0.547（3×3 网格的凸包 700×960 / 图 1280×960）
    for (const CalibSessionPoint& p : sess.points()) {
        CHECK(p.dResidualMm < 1e-9);
        CHECK_FALSE(p.bOutlier);
    }
}

// ============================================================================
// ② 输错一位的点被点名 —— 本文件的核心
// ============================================================================
// 20260913 ZJH 现场最常犯的错：机械坐标把 100.0 敲成 10.0。这一个点会把整个拟合拖歪，
// 九个点的残差全都变大。判据是**会话点名第 4 个点**，而不只是「总残差变大了」
TEST_CASE("采点会话 ②: 机械坐标输错一位的点被点名") {
    CalibPointSession sess = makeNinePoints(kTruth);
    const double dGoodRms = sess.status().dRmsMm;

    // 把第 4 个点（下标 3）的世界 X 掉一个数量级——「少敲了一个 0」
    CalibSessionPoint bad = sess.points()[3];
    const double dOrigX = bad.dXMm;
    bad.dXMm = dOrigX / 10.0;
    QString strErr;
    REQUIRE(sess.updatePoint(3, bad, &strErr));

    const CalibSessionStatus& st = sess.status();
    INFO("好点集 RMS ", dGoodRms, " mm → 掺入坏点后 ", st.dRmsMm, " mm；",
         "点名第 ", st.nOutlierIndex + 1, " 个点，增益 ", st.dOutlierGain, " 倍；",
         "残差最大的是第 ", st.nWorstIndex + 1, " 个");
    CHECK(st.bSolvable);                            // 仍然解得出——正是这一点让它难查
    CHECK(st.dRmsMm > dGoodRms);
    // **核心判据**：点名的就是第 4 个点（下标 3）
    CHECK(st.nOutlierIndex == 3);
    CHECK(st.dOutlierGain > 3.0);
    CHECK(sess.points()[3].bOutlier);
    // 建议里要说清「排除它能好多少」与「机械坐标是哪来的」——现场据此决定先核对什么
    REQUIRE_FALSE(st.lstAdvice.isEmpty());
    CHECK(st.lstAdvice.first().contains(QStringLiteral("第 4 个点")));
    CHECK(st.lstAdvice.first().contains(QStringLiteral("手输")));

    // 20260913 ZJH 把它排除掉，残差应当回到噪声级——这既确认了诊断没指错人，
    // 也确认了「排除」这条路对现场真的有用
    REQUIRE(sess.setEnabled(3, false, &strErr));
    const CalibSessionStatus& st2 = sess.status();
    CHECK(st2.nEnabled == 8);
    CHECK(st2.dRmsMm < 1e-9);
    CHECK(st2.nOutlierIndex == -1);
}

// 20260913 ZJH 平台没走到位就按了采集：机械坐标是对的，像素偏了一截。
// 与上一条是**另一路**来源出错，诊断同样要指得准
TEST_CASE("采点会话 ②: 像素侧采偏的点同样被点名") {
    CalibPointSession sess = makeNinePoints(kTruth);
    CalibSessionPoint bad = sess.points()[6];
    bad.dRow += 40.0;                               // 平台还差 40 px 没到位
    bad.dCol -= 25.0;
    QString strErr;
    REQUIRE(sess.updatePoint(6, bad, &strErr));

    const CalibSessionStatus& st = sess.status();
    INFO("点名第 ", st.nOutlierIndex + 1, " 个，增益 ", st.dOutlierGain, " 倍");
    CHECK(st.nOutlierIndex == 6);
    CHECK(st.dOutlierGain > 3.0);
}


// 20260913 ZJH 杠杆点（远离其余点的那一个）采错。
//
// **这一条原本是想证明「最大残差会指错人、只有留一法指得准」，实测把这个说法否掉了**：
// 杠杆点自己的残差 1.1576 mm 仍然是全场最大，总 RMS 0.4716 mm。九个铺开的好点把拟合按得很稳，
// 最小二乘并没有为了迁就那一个远点而整体转过去。前一条（坏点在网格中间）也是同样结论。
//
// 所以老实说：**单个粗大错误时，「看最大残差」与留一法给的是同一个答案。**
// 留一法真正多给的是另外两样东西，而它们才是本类保留它的理由：
//   · 一个**可执行的量**——「排除它总残差能好 4.7e11 倍」。最大残差只说「这个点看着最差」，
//     不回答「值不值得为它重跑一趟」；现场要的是后者。
//   · 一次**确认**——把它排除后残差确实回到噪声级，说明它是凶手而不是被拟合牵连的受害者。
// 什么时候两者才会分家（多个坏点互相掩护、好点本身很稀疏），本仓库的合成数据造不出来，
// 不硬造一个用例去撑一个没验证过的说法
TEST_CASE("采点会话 ②: 远处杠杆点采错时同样指得准") {
    CalibPointSession sess = makeNinePoints(kTruth);
    // 第 10 个点落在网格之外的远角——这就是杠杆点
    CalibSessionPoint lever;
    lever.dRow = 930.0;
    lever.dCol = 1240.0;
    kTruth.map(lever.dRow, lever.dCol, &lever.dXMm, &lever.dYMm);
    lever.dXMm += 1.5;                              // 机械坐标偏了 1.5 mm
    lever.dYMm -= 1.2;
    const int nLever = sess.addPoint(lever);
    REQUIRE(nLever == 9);

    const CalibSessionStatus& st = sess.status();
    INFO("总 RMS ", st.dRmsMm, " mm；残差最大的是第 ", st.nWorstIndex + 1,
         " 个（残差 ", sess.points()[st.nWorstIndex].dResidualMm, " mm）；",
         "杠杆点自己的残差 ", sess.points()[nLever].dResidualMm, " mm；",
         "留一法点名第 ", st.nOutlierIndex + 1, " 个，增益 ", st.dOutlierGain, " 倍");
    CHECK(st.bSolvable);
    // 留一法点名的是那个杠杆点
    CHECK(st.nOutlierIndex == nLever);
    CHECK(st.dOutlierGain > 3.0);
    // 实测：最大残差也落在它身上（1.1576 mm）。两条路同一个答案——见上面头注的说明
    CHECK(st.nWorstIndex == nLever);
    // 排除它之后残差回到噪声级，确认没指错人
    QString strErr;
    REQUIRE(sess.setEnabled(nLever, false, &strErr));
    CHECK(sess.status().dRmsMm < 1e-9);
}

// 20260913 ZJH **只报一个**。同时点出三个点只会让操作员不知道先动哪个；
// 让他重采一个、再看一遍，才是能收敛的流程
TEST_CASE("采点会话 ②: 两个坏点时也只点名一个，重采后再点下一个") {
    CalibPointSession sess = makeNinePoints(kTruth);
    QString strErr;
    CalibSessionPoint b1 = sess.points()[1];
    b1.dXMm /= 10.0;
    REQUIRE(sess.updatePoint(1, b1, &strErr));
    CalibSessionPoint b2 = sess.points()[5];
    b2.dYMm /= 10.0;
    REQUIRE(sess.updatePoint(5, b2, &strErr));

    const CalibSessionStatus& st = sess.status();
    INFO("两个坏点时点名第 ", st.nOutlierIndex + 1, " 个");
    // 只标一个离群点
    int nFlagged = 0;
    for (const CalibSessionPoint& p : sess.points()) {
        if (p.bOutlier) ++nFlagged;
    }
    CHECK(nFlagged <= 1);
    // 20260913 ZJH 两个坏点互相「掩护」时留一法可能一个都点不出（拿掉任一个，另一个还在拖）。
    // 这时至少要**不误报**——点名了就必须是这两个之一
    if (st.nOutlierIndex >= 0) {
        CHECK((st.nOutlierIndex == 1 || st.nOutlierIndex == 5));
    }
}

// ============================================================================
// ③ 排除与恢复
// ============================================================================
// 20260913 ZJH 现场怀疑某点时的第一反应是「先排除看看」，不是直接删——万一排除后更差还要能加回来。
// 所以点是 enabled 而不是 remove
TEST_CASE("采点会话 ③: 排除不是删除，可以再加回来") {
    CalibPointSession sess = makeNinePoints(kTruth);
    QString strErr;
    REQUIRE(sess.setEnabled(2, false, &strErr));
    CHECK(sess.count() == 9);                        // 点还在
    CHECK(sess.status().nEnabled == 8);              // 只是不参与
    REQUIRE(sess.setEnabled(2, true, &strErr));
    CHECK(sess.status().nEnabled == 9);

    // buildCalibration 只吃启用的点，且与直接 setNPoint 等价
    REQUIRE(sess.setEnabled(2, false, &strErr));
    CalibTable fromSession;
    REQUIRE_MESSAGE(sess.buildCalibration(&fromSession, &strErr), strErr.toStdString());
    CHECK(fromSession.points().size() == 8);
    CHECK(fromSession.mmPerPixel() == doctest::Approx(kTruth.dScale).epsilon(1e-9));
    // 解出来的模型对新点也准（这才叫标定，不是插值）
    double dTrueX = 0.0, dTrueY = 0.0, dX = 0.0, dY = 0.0;
    kTruth.map(700.0, 900.0, &dTrueX, &dTrueY);
    REQUIRE(fromSession.pixelToWorldMm(700.0, 900.0, &dX, &dY));
    CHECK(dX == doctest::Approx(dTrueX).epsilon(1e-9));
    CHECK(dY == doctest::Approx(dTrueY).epsilon(1e-9));
}

// ============================================================================
// ④ 退化与覆盖，在采点过程中就说
// ============================================================================
// 20260913 ZJH 等人走完九个点再告诉他「这些点排成了一条线」，他已经白走了一圈。
// 点一够就该判，判不出就说清为什么
TEST_CASE("采点会话 ④: 共线立刻报退化，点挤成一团报覆盖不足") {
    SUBCASE("共线") {
        CalibPointSession sess;
        sess.setImageSize(1280, 960);
        for (int i = 0; i < 5; ++i) {
            CalibSessionPoint p;
            p.dRow = 300.0;                          // 全在同一行
            p.dCol = 100.0 + i * 200.0;
            kTruth.map(p.dRow, p.dCol, &p.dXMm, &p.dYMm);
            sess.addPoint(p);
        }
        const CalibSessionStatus& st = sess.status();
        CHECK_FALSE(st.bSolvable);
        CHECK(st.bDegenerate);
        CHECK_FALSE(st.lstAdvice.isEmpty());
        CHECK(st.lstAdvice.first().contains(QStringLiteral("一条直线")));
    }
    SUBCASE("挤成一团") {
        CalibPointSession sess;
        sess.setImageSize(1280, 960);
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                CalibSessionPoint p;
                p.dRow = 470.0 + i * 12.0;           // 只在画面正中 24×24 px 的一小块里
                p.dCol = 630.0 + j * 12.0;
                kTruth.map(p.dRow, p.dCol, &p.dXMm, &p.dYMm);
                sess.addPoint(p);
            }
        }
        const CalibSessionStatus& st = sess.status();
        INFO("覆盖 ", st.dHullRatio * 100.0, "%");
        CHECK(st.bSolvable);                         // 解得出——正是这一点危险
        CHECK(st.dHullRatio < 0.01);
        REQUIRE_FALSE(st.lstAdvice.isEmpty());
        bool bMentionsCoverage = false;
        for (const QString& s : st.lstAdvice) {
            if (s.contains(QStringLiteral("覆盖"))) { bMentionsCoverage = true; break; }
        }
        CHECK(bMentionsCoverage);
        // 20261029 ZJH 全仓审核 A2-16：覆盖不足那条带百分数——只许一个 %（原来写成 %1%%，界面上显示两个）
        for (const QString& s : st.lstAdvice) {
            if (!s.contains(QStringLiteral("盖住画面"))) continue;   // 20261029 ZJH 只看覆盖那一条
            INFO("建议：", s.toStdString());                         // 20261029 ZJH 失败时看得到原文
            CHECK(s.contains(QLatin1Char('%')));                     // 20261029 ZJH 有百分号
            CHECK_FALSE(s.contains(QStringLiteral("%%")));           // 20261029 ZJH 只许一个
        }
    }
}

// ============================================================================
// ⑤ 点数与输入校验
// ============================================================================
TEST_CASE("采点会话 ⑤: 点数不足说还差几个，非有限数当场拒收") {
    CalibPointSession sess;
    CHECK(sess.status().nNeeded == 3);               // 仿射要 3 点
    CHECK_FALSE(sess.status().bSolvable);
    CHECK(sess.status().strHint.contains(QStringLiteral("还差 3 个")));

    sess.setProjective(true);
    CHECK(sess.status().nNeeded == 4);               // 投影要 4 点
    CHECK(sess.status().strHint.contains(QStringLiteral("投影")));
    sess.setProjective(false);

    CalibSessionPoint p;
    p.dRow = 100.0; p.dCol = 200.0; p.dXMm = 10.0; p.dYMm = 5.0;
    CHECK(sess.addPoint(p) == 0);
    CHECK(sess.status().nNeeded == 2);

    // 20260913 ZJH 非有限数当场拒收：放进去会让整个拟合变 NaN，现场看到的是「所有点残差都是 NaN」，
    // 完全指不出是哪一个点的问题——正是本类要避免的那种失效
    CalibSessionPoint bad = p;
    bad.dXMm = std::nan("");
    CHECK(sess.addPoint(bad) == -1);
    CHECK(sess.count() == 1);
    QString strErr;
    CHECK_FALSE(sess.updatePoint(0, bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("非有限数")));

    // 下标越界
    CHECK_FALSE(sess.updatePoint(9, p, &strErr));
    CHECK(strErr.contains(QStringLiteral("超出范围")));
    CHECK_FALSE(sess.removePoint(-1, &strErr));
    CHECK_FALSE(sess.setEnabled(9, false, &strErr));

    // 删除与清空
    CHECK(sess.removePoint(0, &strErr));
    CHECK(sess.count() == 0);
    sess.clear();
    CHECK(sess.count() == 0);
    CHECK_FALSE(sess.status().bSolvable);
}
