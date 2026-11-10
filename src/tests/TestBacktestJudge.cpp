// 20261011 ZJH Q2c-T7：回测判据的用例（设计 §6.3 表格逐行）。纯函数：
// 停止 / 训练失败 / 训练图找不到（原因按序）/ 退步（点名前 3 张）/ 通过（首次训练、没有样本、正常三种话）/ 跳过的不计 / 摘要往返。
#include <doctest/doctest.h>
#include "BacktestJudge.h"

#include <HalconCpp.h>

using namespace quartz::ui;

namespace {
QVariantMap judgeRoi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20261011 ZJH 训练图上找到了（分数 s）
EvalOutcome trainOk(double s) {
    EvalOutcome o;
    o.bRan = true;
    o.bFound = true;
    o.dScore = s;
    return o;
}
BacktestSample sample(const char* szName, bool bOld, double dOld, bool bNew, double dNew) {
    BacktestSample s;
    s.strPath = QStringLiteral("D:/data/images/2026-10-11/工位1/NG/") + QString::fromUtf8(szName);
    s.bOldRan = true;
    s.bOldFound = bOld;
    s.dOld = dOld;
    s.bNewRan = true;
    s.bNewFound = bNew;
    s.dNew = dNew;
    return s;
}
BacktestInputs baseInputs() {
    BacktestInputs in;
    in.bHasOnline = true;
    in.dThreshold = 0.7;
    in.train = trainOk(0.98);
    in.roi = judgeRoi(100, 100, 300, 400);
    in.strWhat = QStringLiteral("Mark");
    return in;
}
}   // namespace

TEST_CASE("Q2c-T7 回测判据：通过——不退步；新版本多找到也算；摘要写新旧各找到几张") {
    BacktestInputs in = baseInputs();
    in.samples << sample("a.bmp", true, 0.91, true, 0.93) << sample("b.bmp", false, 0.2, true, 0.88) << sample("c.bmp", false, 0.0, false, 0.1);
    const BacktestResult r = judgeBacktest(in);
    CHECK(r.bPass);
    CHECK(r.nSamples == 3);
    CHECK(r.nNewFound == 2);
    CHECK(r.nOldFound == 1);
    CHECK(r.dMin == doctest::Approx(0.88));
    CHECK(r.dMean == doctest::Approx(0.905));
    CHECK(r.strSummary.contains(QStringLiteral("新版本找到 2")));
    CHECK(r.strSummary.contains(QStringLiteral("旧版本 1")));
    CHECK(r.strReason.isEmpty());
}

TEST_CASE("Q2c-T7 回测判据：退步——旧版本找得到、新版本找不到就不过，点名前 3 张；候选在这张图上出错也算退步") {
    BacktestInputs in = baseInputs();
    in.samples << sample("1.bmp", true, 0.9, false, 0.5) << sample("2.bmp", true, 0.9, false, 0.4) << sample("3.bmp", true, 0.9, true, 0.9)
               << sample("4.bmp", true, 0.9, false, 0.3);
    BacktestSample err = sample("5.bmp", true, 0.9, false, 0.0);
    err.bNewRan = false;
    err.strError = QStringLiteral("训练失败");
    in.samples << err;
    const BacktestResult r = judgeBacktest(in);
    CHECK_FALSE(r.bPass);
    CHECK(r.lstRegressed.size() == 4);
    CHECK(r.strReason.contains(QStringLiteral("有 4 张旧版本找得到、新版本找不到")));
    CHECK(r.strReason.contains(QStringLiteral("1.bmp")));
    CHECK(r.strReason.contains(QStringLiteral("2.bmp")));
    CHECK(r.strReason.contains(QStringLiteral("4.bmp")));
    CHECK_FALSE(r.strReason.contains(QStringLiteral("5.bmp")));   // 20261011 ZJH 只点名前 3 张
}

TEST_CASE("Q2c-T7 回测判据：训练图上找不到——原因按序；训练出错原样带上；停止另有话") {
    // 20261011 ZJH clip_region（缺省开）按进程迄今最大图幅裁区域：先建一张够大的图，掩模才不被裁空（生产里掩模总画在参考图内）
    // 20261106 ZJH 订正：裁剪范围按线程算（本线程第一次碰 HALCON 时抄全局值、之后只随本线程建的图长），不是全进程见过的最大图——这里先建图管用，是因为用例与算子在同一条线程上（见 TestRegionClipThread.cpp）
    HalconCpp::HImage big;
    big.GenImageConst("byte", 1024, 1024);
    BacktestInputs in = baseInputs();
    in.train.bFound = false;
    in.train.dScore = 0.3;
    // 20261011 ZJH 框太小（短边 < 24 px）
    in.roi = judgeRoi(100, 100, 115, 300);
    BacktestResult r = judgeBacktest(in);
    CHECK_FALSE(r.bPass);
    CHECK(r.strReason.contains(QStringLiteral("模型框太小")));
    // 20261011 ZJH 掩模盖住中心
    in.roi = judgeRoi(100, 100, 300, 400);
    in.bHasMask = true;
    in.hoMask.GenRectangle1(190.0, 240.0, 210.0, 260.0);
    r = judgeBacktest(in);
    CHECK(r.strReason.contains(QStringLiteral("掩模盖住了模板中心")));
    // 20261011 ZJH 掩模几乎盖满（不盖中心也算）
    HalconCpp::HRegion a, b;
    a.GenRectangle1(100.0, 100.0, 300.0, 240.0);
    b.GenRectangle1(100.0, 260.0, 300.0, 400.0);
    in.hoMask = a.Union2(b);
    r = judgeBacktest(in);
    CHECK(r.strReason.contains(QStringLiteral("掩模几乎盖满了模型框")));
    // 20261011 ZJH 都不是：框里没东西
    in.bHasMask = false;
    r = judgeBacktest(in);
    CHECK(r.strReason.contains(QStringLiteral("训练图上都找不到")));
    CHECK(r.strReason.contains(QStringLiteral("Mark")));
    // 20261011 ZJH 训练出错：原样带上算子的话
    in.train.bRan = false;
    in.train.strError = QStringLiteral("模型点太少");
    r = judgeBacktest(in);
    CHECK_FALSE(r.bPass);
    CHECK(r.strReason.contains(QStringLiteral("模型点太少")));
    // 20261011 ZJH 停止：不过、标停止
    BacktestInputs stopped = baseInputs();
    stopped.bStopped = true;
    r = judgeBacktest(stopped);
    CHECK_FALSE(r.bPass);
    CHECK(r.bStopped);
    CHECK(r.strReason.contains(QStringLiteral("停止")));
}

TEST_CASE("Q2c-T7 回测判据：首次训练、没有样本、跳过的样本不计") {
    BacktestInputs first = baseInputs();
    first.bHasOnline = false;
    first.samples << sample("a.bmp", false, 0, true, 0.9) << sample("b.bmp", false, 0, false, 0.2);
    for (BacktestSample& s : first.samples) s.bOldRan = false;   // 20261011 ZJH 没有线上版本：旧的一批没跑
    BacktestResult r = judgeBacktest(first);
    CHECK(r.bPass);
    CHECK(r.strSummary.contains(QStringLiteral("首次训练")));
    CHECK(r.strSummary.contains(QStringLiteral("找到 1 张")));
    BacktestInputs none = baseInputs();
    r = judgeBacktest(none);
    CHECK(r.bPass);
    CHECK(r.strSummary.contains(QStringLiteral("没有可回测的生产图")));
    CHECK(r.dMin == doctest::Approx(0.98));   // 20261011 ZJH 没有样本时最低 / 平均按训练图分数
    // 20261011 ZJH 读坏的图（两边都没跑成）跳过、不计入
    BacktestInputs skip = baseInputs();
    BacktestSample bad;
    bad.strPath = QStringLiteral("坏.bmp");
    bad.strError = QStringLiteral("读图失败");
    skip.samples << bad << sample("ok.bmp", true, 0.9, true, 0.95);
    r = judgeBacktest(skip);
    CHECK(r.bPass);
    CHECK(r.nSamples == 1);
    CHECK(r.nSkipped == 1);
    // 20261011 ZJH 摘要写成 JSON（进版本清单）
    const QJsonObject o = r.toJson();
    CHECK(o.value(QStringLiteral("pass")).toBool());
    CHECK(o.value(QStringLiteral("n")).toInt() == 1);
    CHECK(o.value(QStringLiteral("skipped")).toInt() == 1);
    CHECK(o.value(QStringLiteral("summary")).toString() == r.strSummary);
}

// 20261026 ZJH P2-t3（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-5）：变差 = 退步，或线上找到的那批上
// 候选最低分比线上掉超过 0.1；严格判（门）不过、但模型成立（调机态照用）；训练图都找不到的不成立
TEST_CASE("P2-t3 backtest: a min score drop over 0.1 on the online-found samples is worse (strict fails, still applicable); 0.09 is fine") {
    BacktestInputs in = baseInputs();
    in.samples << sample("a.bmp", true, 0.92, true, 0.81) << sample("b.bmp", true, 0.85, true, 0.80);   // 20261026 ZJH 线上最低 0.85、候选 0.80：掉 0.05
    BacktestResult r = judgeBacktest(in);
    CHECK(r.bPass);
    CHECK_FALSE(r.bWorse);
    CHECK(r.bApplicable);
    CHECK(r.dOldMin == doctest::Approx(0.85));
    CHECK(r.dNewMinOnOld == doctest::Approx(0.80));
    in.samples.clear();
    in.samples << sample("a.bmp", true, 0.92, true, 0.81) << sample("b.bmp", true, 0.85, true, 0.74);   // 20261026 ZJH 掉 0.11
    r = judgeBacktest(in);
    CHECK_FALSE(r.bPass);
    CHECK(r.bWorse);
    CHECK(r.bApplicable);
    CHECK(r.strWorse.contains(QStringLiteral("0.85")));
    CHECK(r.strWorse.contains(QStringLiteral("0.74")));
    CHECK(r.toJson().value(QStringLiteral("worse")).toBool());
    in.samples.clear();
    in.samples << sample("a.bmp", true, 0.92, true, 0.83) << sample("b.bmp", true, 0.85, true, 0.76);   // 20261026 ZJH 掉 0.09：不算
    CHECK(judgeBacktest(in).bPass);
    // 20261026 ZJH 线上没找到的样本不进最低分比较（NG 图里没有件）
    in.samples.clear();
    in.samples << sample("a.bmp", true, 0.92, true, 0.90) << sample("c.bmp", false, 0.3, false, 0.05);
    CHECK(judgeBacktest(in).bPass);
}

TEST_CASE("P2-t3 backtest: a regression is worse and applicable with the counts; a candidate that cannot find itself is not applicable; stopped is neither") {
    BacktestInputs in = baseInputs();
    in.samples << sample("1.bmp", true, 0.9, false, 0.5) << sample("2.bmp", true, 0.9, true, 0.9);
    const BacktestResult r = judgeBacktest(in);
    CHECK_FALSE(r.bPass);
    CHECK(r.bWorse);
    CHECK(r.bApplicable);
    CHECK(r.strWorse.contains(QStringLiteral("1")));
    in.train.bFound = false;
    in.train.dScore = 0.3;
    CHECK_FALSE(judgeBacktest(in).bApplicable);
    BacktestInputs st = baseInputs();
    st.bStopped = true;
    CHECK_FALSE(judgeBacktest(st).bApplicable);
    CHECK_FALSE(judgeBacktest(st).bWorse);
}

// 20261026 ZJH P2-t3 评审：正好掉 0.10 不算变差；不变差时摘要里没有 worse 键，变差时 worseText 就是 strWorse
TEST_CASE("P2-t3 backtest: a drop of exactly 0.10 is not worse; the json carries worse and worseText only when worse") {
    BacktestInputs in = baseInputs();
    in.samples << sample("a.bmp", true, 0.90, true, 0.80);   // 20261026 ZJH 掉 0.10
    const BacktestResult r = judgeBacktest(in);
    CHECK(r.bPass);
    CHECK_FALSE(r.bWorse);
    CHECK_FALSE(r.toJson().contains(QStringLiteral("worse")));
    in.samples.clear();
    in.samples << sample("a.bmp", true, 0.90, true, 0.75);   // 20261026 ZJH 掉 0.15
    const BacktestResult rw = judgeBacktest(in);
    CHECK(rw.bWorse);
    CHECK(rw.toJson().value(QStringLiteral("worseText")).toString() == rw.strWorse);
}
