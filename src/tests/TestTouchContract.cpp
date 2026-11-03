// 20261012 ZJH Q5 easyTouch 合同用例（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §5）：
// 取样模块的参数键在本模块与插件各写一份（界面层不能包含检测工具的头文件）——这里装真插件，把建议原样写进工具、跑一次，
// 量到的与合成图的真值对得上，才算建议「能用」；建议里的键必须都在插件的 paramSpecs 里
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ResultTable.h"
#include "SyntheticEdge.h"
#include "ToolRegistry.h"
#include "TouchSample.h"
#include "BaseTransform.h"   // 20261012 ZJH Q5 评审 A-5：跟随基准的真卡尺
#include "Frame.h"           // 20261012 ZJH Q5 评审 A-4：喂给真图像源插件的帧
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QVariantMap>
#include <cmath>
#include <limits>   // 20261012 ZJH Q5 评审：结果表缺键时的 NaN
#include <memory>
#include <random>
#include <utility>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::vision::touch;

namespace {

// 20261012 ZJH 装插件并建一个工具（同 TestCaliper 的做法）
std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}

// 20261012 ZJH 建议里的键都在工具的 paramSpecs 里
bool keysKnown(const ITool& tool, const TouchProposal& p, QString* pMissing) {
    QStringList lstKeys = p.params.keys();
    if (!p.strRoiKey.isEmpty()) lstKeys << p.strRoiKey;
    for (const QString& k : lstKeys) {
        bool bFound = false;
        for (const ParamSpec& s : tool.paramSpecs()) bFound = bFound || s.strKey == k;
        if (!bFound) {
            *pMissing = k;
            return false;
        }
    }
    return true;
}

// 20261012 ZJH 把建议写进工具（叠在 base 上）、在图上跑一次，结果表交回
bool applyAndRun(ITool& tool, const TouchProposal& p, ParamSet base, const HalconCpp::HImage& img, const QString& strNode, ResultTable* pTable, QString* pErr) {
    if (!p.strRoiKey.isEmpty()) base.set(p.strRoiKey, p.roi);
    for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) base.set(it.key(), it.value());
    if (!tool.applyParams(base, pErr)) return false;
    pTable->setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = pTable;
    ToolContext ctx(rc);
    ctx.strNode = strNode;
    return tool.run(ctx) == ToolStatus::Ok;
}

// 20261012 ZJH 竖直暗条（同 TestTouchSample 的 renderBars；两份用例各自造图，互不依赖）
HalconCpp::HImage bars(const std::vector<std::pair<double, double>>& vecBars) {
    constexpr int nW = 200, nH = 200, nSub = 16;
    std::vector<double> vecLut(nW);
    for (int k = 0; k < nW; ++k) {
        double dSum = 0.0;
        for (int i = 0; i < nSub; ++i) {
            const double dX = k + (i + 0.5) / nSub - 0.5;
            double dIn = 0.0;
            for (const auto& b : vecBars) dIn += quartz::testing::stepBlurAt(dX, b.first, 0.8) - quartz::testing::stepBlurAt(dX, b.second, 0.8);
            dSum += 220.0 - 180.0 * dIn;
        }
        vecLut[static_cast<std::size_t>(k)] = dSum / nSub;
    }
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW * nH));
    std::mt19937 rng(17);
    std::normal_distribution<double> nd(0.0, 1.5);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            vecBuf[static_cast<std::size_t>(r * nW + c)] = static_cast<unsigned char>(std::clamp<long>(std::lround(vecLut[static_cast<std::size_t>(c)] + nd(rng)), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

}   // namespace

TEST_CASE("Q5-T1 合同：卡尺取样的建议写进真卡尺能跑通——单边量到的边与真值差 < 0.1 px，边对量到的宽度与真值差 < 0.1 px；建议的键都在插件里") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pTool);
    QString strErr, strMissing;
    // 20261012 ZJH ① 单边：竖直边 100.3
    const HalconCpp::HImage imgEdge = quartz::testing::renderStepEdge(200, 200, 100.3, true, 0.8, 2.0, 21);
    TouchOptions o;
    o.strCaliperMode = QStringLiteral("pos");
    TouchProposal p = touchPropose(imgEdge, TouchTool::Caliper, 100.0, 101.0, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), strMissing.toStdString());
    ParamSet base;
    base.set(QStringLiteral("mode"), QStringLiteral("pos"));
    ResultTable t1;
    REQUIRE_MESSAGE(applyAndRun(*pTool, p, base, imgEdge, QStringLiteral("卡尺"), &t1, &strErr), strErr.toStdString());
    REQUIRE_FALSE(t1.scalar(QStringLiteral("卡尺.edge1Col")).isEmpty());
    CHECK(std::fabs(t1.scalar(QStringLiteral("卡尺.edge1Col"))[0].toDouble() - 100.3) < 0.1);
    CHECK(std::fabs(t1.scalar(QStringLiteral("卡尺.value"))[0].toDouble()) < 0.2);   // 20261012 ZJH 有符号位置：框中心就在边上
    // 20261012 ZJH ② 边对：暗条 [80.4, 120.7]，光标在条里靠左边缘
    const HalconCpp::HImage imgBar = bars({{80.4, 120.7}});
    o.strCaliperMode = QStringLiteral("pairs");
    p = touchPropose(imgBar, TouchTool::Caliper, 100.0, 82.0, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), strMissing.toStdString());
    ParamSet basePairs;
    basePairs.set(QStringLiteral("mode"), QStringLiteral("pairs"));
    ResultTable t2;
    REQUIRE_MESSAGE(applyAndRun(*pTool, p, basePairs, imgBar, QStringLiteral("卡尺"), &t2, &strErr), strErr.toStdString());
    REQUIRE_FALSE(t2.scalar(QStringLiteral("卡尺.value")).isEmpty());
    CHECK(std::fabs(t2.scalar(QStringLiteral("卡尺.value"))[0].toDouble() - 40.3) < 0.1);
    // 20261012 ZJH ③ 预检与插件的跨键校验同口径：预检说合法的，插件也收
    CHECK(touchValidate(TouchTool::Caliper, p.roi, p.params, {{QStringLiteral("sigma"), 1.0}, {QStringLiteral("mode"), QStringLiteral("pairs")}}, &strErr));
}

// ============================================================================
// 20261012 ZJH Q5-T2 找圆与拟合直线的合同（顺带给 metrology 的量测方向定号：建议的极性找得到、反过来的找不到）
// ============================================================================

namespace {

// 20261012 ZJH 斜直线台阶边（过 (dR0, dC0)、沿边方向角 dDeg，法向左侧亮），4×4 子采样 + PSF 0.8 + 噪声 1.5
HalconCpp::HImage slantEdge(double dR0, double dC0, double dDeg) {
    constexpr int nW = 320, nH = 300, nSub = 4;
    const double dA = dDeg * 3.14159265358979323846 / 180.0;
    const double dNr = -std::cos(dA), dNc = -std::sin(dA);
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW * nH));
    std::mt19937 rng(41);
    std::normal_distribution<double> nd(0.0, 1.5);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            double dSum = 0.0;
            for (int i = 0; i < nSub; ++i) {
                for (int j = 0; j < nSub; ++j) {
                    const double dS = (r + (i + 0.5) / nSub - 0.5 - dR0) * dNr + (c + (j + 0.5) / nSub - 0.5 - dC0) * dNc;
                    dSum += quartz::testing::stepBlurAt(dS, 0.0, 0.8);
                }
            }
            vecBuf[static_cast<std::size_t>(r * nW + c)] = static_cast<unsigned char>(std::clamp<long>(std::lround(40.0 + 180.0 * dSum / (nSub * nSub) + nd(rng)), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

// 20261012 ZJH 极性反过来的一份建议
TouchProposal flipped(TouchProposal p) {
    const QString strTr = p.params.value(QStringLiteral("transition")).toString();
    p.params.insert(QStringLiteral("transition"), strTr == QStringLiteral("positive") ? QStringLiteral("negative") : QStringLiteral("positive"));
    return p;
}

}   // namespace

TEST_CASE("Q5-T2 合同：找圆取样的建议写进真找圆能跑通——亮盘 / 暗盘的圆心半径都与真值差 < 0.1 px；建议的极性找得到、反过来的找不到（metrology 圆的量测方向在这里定号）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("FindCircle"));
    REQUIRE(pTool);
    for (int nCase = 0; nCase < 2; ++nCase) {
        const bool bDark = nCase == 1;   // 20261012 ZJH 0 亮盘暗底、1 暗盘亮底
        INFO("dark=", bDark);
        const HalconCpp::HImage img = quartz::testing::renderDisc(320, 300, 150.3, 160.7, 60.4, 0.8, 1.5, 31 + nCase, bDark ? 220.0 : 40.0, bDark ? 40.0 : 220.0);
        TouchOptions o;
        const TouchProposal p = touchPropose(img, TouchTool::Circle, 150.3, 160.7 + 60.4 + 0.5, o);
        REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
        QString strErr, strMissing;
        CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), strMissing.toStdString());
        INFO("transition=", p.params.value(QStringLiteral("transition")).toString().toStdString());
        ResultTable t;
        REQUIRE_MESSAGE(applyAndRun(*pTool, p, ParamSet(), img, QStringLiteral("找圆"), &t, &strErr), strErr.toStdString());
        REQUIRE_FALSE(t.scalar(QStringLiteral("找圆.radius")).isEmpty());
        CHECK(std::fabs(t.scalar(QStringLiteral("找圆.row"))[0].toDouble() - 150.3) < 0.1);
        CHECK(std::fabs(t.scalar(QStringLiteral("找圆.col"))[0].toDouble() - 160.7) < 0.1);
        CHECK(std::fabs(t.scalar(QStringLiteral("找圆.radius"))[0].toDouble() - 60.4) < 0.1);
        ResultTable tf;   // 20261012 ZJH 反过来的极性：一条边都对不上，拟合不出圆
        applyAndRun(*pTool, flipped(p), ParamSet(), img, QStringLiteral("找圆"), &tf, &strErr);
        REQUIRE_FALSE(tf.scalar(QStringLiteral("找圆.radius")).isEmpty());
        CHECK(std::isnan(tf.scalar(QStringLiteral("找圆.radius"))[0].toDouble()));
    }
}

TEST_CASE("Q5-T2 合同：拟合直线取样的建议写进真拟合直线能跑通——角度与真值差 < 0.05°、线过真值线；反过来的极性找不到（metrology 线的量测方向在这里定号）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("FitLine"));
    REQUIRE(pTool);
    const HalconCpp::HImage img = slantEdge(150.0, 160.0, 20.0);
    TouchOptions o;
    const TouchProposal p = touchPropose(img, TouchTool::Line, 150.0, 160.0, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    QString strErr, strMissing;
    CHECK_MESSAGE(keysKnown(*pTool, p, &strMissing), strMissing.toStdString());
    INFO("transition=", p.params.value(QStringLiteral("transition")).toString().toStdString());
    ResultTable t;
    REQUIRE_MESSAGE(applyAndRun(*pTool, p, ParamSet(), img, QStringLiteral("拟合直线"), &t, &strErr), strErr.toStdString());
    REQUIRE_FALSE(t.scalar(QStringLiteral("拟合直线.phi")).isEmpty());
    CHECK(std::fabs(t.scalar(QStringLiteral("拟合直线.phi"))[0].toDouble() - 20.0) < 0.05);
    const double dA = 20.0 * 3.14159265358979323846 / 180.0;
    const double dR1 = t.scalar(QStringLiteral("拟合直线.row1"))[0].toDouble(), dC1 = t.scalar(QStringLiteral("拟合直线.col1"))[0].toDouble();
    CHECK(std::fabs((dR1 - 150.0) * -std::cos(dA) + (dC1 - 160.0) * -std::sin(dA)) < 0.1);   // 20261012 ZJH 起点到真值线的距离
    ResultTable tf;   // 20261012 ZJH 反过来的极性：拟合不出线
    applyAndRun(*pTool, flipped(p), ParamSet(), img, QStringLiteral("拟合直线"), &tf, &strErr);
    REQUIRE_FALSE(tf.scalar(QStringLiteral("拟合直线.phi")).isEmpty());
    CHECK(std::isnan(tf.scalar(QStringLiteral("拟合直线.phi"))[0].toDouble()));
}

// ============================================================================
// 20261012 ZJH Q5-T3 一键调优的合同：调优前真工具量错 / 量不到，调优后量对
// ============================================================================

TEST_CASE("Q5-T3 合同：卡尺单边阈值太低时「首条」先量到弱边，一键调优之后量到强边；找圆阈值太高时找不到，调优之后找得到且准") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pCal = loadTool(registry, QStringLiteral("Caliper"));
    std::unique_ptr<ITool> pCir = registry.create(QStringLiteral("FindCircle"));
    REQUIRE(pCal);
    REQUIRE(pCir);
    // 20261012 ZJH ① 卡尺：台阶 40 | 70（弱沿 90.2）| 220（强沿 100.3）
    constexpr int nW = 200, nH = 200, nSub = 16;
    std::vector<double> vecLut(nW);
    for (int k = 0; k < nW; ++k) {
        double dSum = 0.0;
        for (int i = 0; i < nSub; ++i) {
            const double dX = k + (i + 0.5) / nSub - 0.5;
            dSum += 40.0 + 30.0 * quartz::testing::stepBlurAt(dX, 90.2, 0.8) + 150.0 * quartz::testing::stepBlurAt(dX, 100.3, 0.8);
        }
        vecLut[static_cast<std::size_t>(k)] = dSum / nSub;
    }
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW * nH));
    for (int r = 0; r < nH; ++r) for (int c = 0; c < nW; ++c) vecBuf[static_cast<std::size_t>(r * nW + c)] = static_cast<unsigned char>(std::lround(vecLut[static_cast<std::size_t>(c)]));
    const HalconCpp::HImage img(HalconCpp::HImage("byte", nW, nH, vecBuf.data()));
    const QVariantMap roi{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 95.0}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("len1"), 15.0}, {QStringLiteral("len2"), 5.0}};
    ParamSet base;
    base.set(QStringLiteral("measureRoi"), roi);
    base.set(QStringLiteral("mode"), QStringLiteral("pos"));
    base.set(QStringLiteral("threshold"), 5.0);
    base.set(QStringLiteral("transition"), QStringLiteral("all"));
    QString strErr;
    ResultTable t0;
    REQUIRE_MESSAGE(applyAndRun(*pCal, TouchProposal(), base, img, QStringLiteral("卡尺"), &t0, &strErr), strErr.toStdString());
    CHECK(std::fabs(t0.scalar(QStringLiteral("卡尺.edge1Col"))[0].toDouble() - 90.2) < 0.2);   // 20261012 ZJH 调优前：首条是弱边
    QVariantMap cur;
    for (const QString& k : base.keys()) cur.insert(k, base.value(k));
    const TouchProposal p = touchTune(img, TouchTool::Caliper, QVariantMap(), cur);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    ResultTable t1;
    REQUIRE_MESSAGE(applyAndRun(*pCal, p, base, img, QStringLiteral("卡尺"), &t1, &strErr), strErr.toStdString());
    CHECK(std::fabs(t1.scalar(QStringLiteral("卡尺.edge1Col"))[0].toDouble() - 100.3) < 0.1);   // 20261012 ZJH 调优后：量到强边
    // 20261012 ZJH ② 找圆：阈值 200 找不到，调优后找得到
    const HalconCpp::HImage disc = quartz::testing::renderDisc(320, 300, 150.3, 160.7, 60.4, 0.8, 1.5, 33);
    ParamSet bc;
    bc.set(QStringLiteral("circleRoi"), QVariantMap{{QStringLiteral("row"), 150.0}, {QStringLiteral("col"), 161.0}, {QStringLiteral("radius"), 60.0}});
    bc.set(QStringLiteral("threshold"), 200.0);
    ResultTable c0;
    applyAndRun(*pCir, TouchProposal(), bc, disc, QStringLiteral("找圆"), &c0, &strErr);
    REQUIRE_FALSE(c0.scalar(QStringLiteral("找圆.radius")).isEmpty());   // 20261012 ZJH Q5 评审 A-11：先判长度再取值
    CHECK(std::isnan(c0.scalar(QStringLiteral("找圆.radius"))[0].toDouble()));
    QVariantMap curC;
    for (const QString& k : bc.keys()) curC.insert(k, bc.value(k));
    const TouchProposal q = touchTune(disc, TouchTool::Circle, QVariantMap(), curC);
    REQUIRE_MESSAGE(q.bOk, q.strWhy.toStdString());
    ResultTable c1;
    REQUIRE_MESSAGE(applyAndRun(*pCir, q, bc, disc, QStringLiteral("找圆"), &c1, &strErr), strErr.toStdString());
    CHECK(std::fabs(c1.scalar(QStringLiteral("找圆.radius"))[0].toDouble() - 60.4) < 0.1);
}

TEST_CASE("Q5-T3 合同：卡尺单边，前面那条同极性边比对比度的一半还强——一键调优把阈值抬过它，真卡尺「首条」量到强边") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pCal = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pCal);
    // 20261012 ZJH 台阶 20 | 100（上升沿 90.2，跳变 80）| 230（上升沿 100.3，跳变 130）：弱边幅值约强边的 0.6
    constexpr int nW = 200, nH = 200, nSub = 16;
    std::vector<double> vecLut(nW);
    for (int k = 0; k < nW; ++k) {
        double dSum = 0.0;
        for (int i = 0; i < nSub; ++i) {
            const double dX = k + (i + 0.5) / nSub - 0.5;
            dSum += 20.0 + 80.0 * quartz::testing::stepBlurAt(dX, 90.2, 0.8) + 130.0 * quartz::testing::stepBlurAt(dX, 100.3, 0.8);
        }
        vecLut[static_cast<std::size_t>(k)] = dSum / nSub;
    }
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW * nH));
    for (int r = 0; r < nH; ++r) for (int c = 0; c < nW; ++c) vecBuf[static_cast<std::size_t>(r * nW + c)] = static_cast<unsigned char>(std::lround(vecLut[static_cast<std::size_t>(c)]));
    const HalconCpp::HImage img(HalconCpp::HImage("byte", nW, nH, vecBuf.data()));
    ParamSet base;
    base.set(QStringLiteral("measureRoi"), QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 95.0}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("len1"), 15.0}, {QStringLiteral("len2"), 5.0}});
    base.set(QStringLiteral("mode"), QStringLiteral("pos"));
    base.set(QStringLiteral("threshold"), 5.0);
    base.set(QStringLiteral("transition"), QStringLiteral("all"));
    QString strErr;
    ResultTable t0;
    REQUIRE_MESSAGE(applyAndRun(*pCal, TouchProposal(), base, img, QStringLiteral("卡尺"), &t0, &strErr), strErr.toStdString());
    CHECK(std::fabs(t0.scalar(QStringLiteral("卡尺.edge1Col"))[0].toDouble() - 90.2) < 0.2);   // 20261012 ZJH 调优前：首条是弱边
    QVariantMap cur;
    for (const QString& k : base.keys()) cur.insert(k, base.value(k));
    const TouchProposal p = touchTune(img, TouchTool::Caliper, QVariantMap(), cur);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    INFO(p.strSummary.toStdString());
    ResultTable t1;
    REQUIRE_MESSAGE(applyAndRun(*pCal, p, base, img, QStringLiteral("卡尺"), &t1, &strErr), strErr.toStdString());
    CHECK(std::fabs(t1.scalar(QStringLiteral("卡尺.edge1Col"))[0].toDouble() - 100.3) < 0.1);   // 20261012 ZJH 调优后：阈值抬过弱边，量到强边
}

TEST_CASE("Q5-T5 合同：照抄键与取样选项读的键都在三个插件里——卡尺照抄模式与 σ、找圆 / 拟合直线照抄 σ；选项按插件缺省读得出模式与 σ") {
    for (const char* szType : {"Caliper", "FindCircle", "FitLine"}) {
        const std::string strType(szType);   // 20261012 ZJH INFO 要 std::string（const char* 会打成地址）
        INFO(strType);
        ToolRegistry registry;
        std::unique_ptr<ITool> pTool = loadTool(registry, QString::fromLatin1(szType));
        REQUIRE(pTool);
        QVariantMap mapDef;   // 20261012 ZJH 插件全部键的缺省
        for (const ParamSpec& s : pTool->paramSpecs()) mapDef.insert(s.strKey, s.varDefault);
        const TouchTool eTool = touchToolOf(QString::fromLatin1(szType));
        const QVariantMap mapCarry = touchCarryParams(eTool, mapDef);
        CHECK(mapCarry.contains(QStringLiteral("sigma")));
        CHECK(mapCarry.size() == (eTool == TouchTool::Caliper ? 6 : 1));   // 20261012 ZJH Q5 评审 A-6：卡尺另抄 edgeSelect；20261103 ZJH 再抄 method / minSnr / channel（键都在插件里）
        if (eTool == TouchTool::Caliper) CHECK(mapCarry.value(QStringLiteral("method")).toString() == QStringLiteral("threshold"));   // 20261103 ZJH 规格缺省是阈值档
        const TouchOptions o = touchOptionsFrom(mapDef, 6.0, 160.0);
        CHECK(o.dSigma == doctest::Approx(mapDef.value(QStringLiteral("sigma")).toDouble()));
        if (eTool == TouchTool::Caliper) CHECK(o.strCaliperMode == QStringLiteral("pairs"));
    }
}

// ============================================================================
// 20261012 ZJH Q5 评审修正（报告 .superpowers/sdd/2026-10-12-q5-easytouch/review-report-A.md）
// ============================================================================

namespace {

// 20261012 ZJH 竖直台阶剖面（同 TestTouchSample 的 renderSteps；两份用例各自造图）
HalconCpp::HImage steps(int nW, int nH, double dBase, const std::vector<std::pair<double, double>>& vecSteps, double dNoise = 1.0) {
    constexpr int nSub = 16;
    std::vector<double> vecLut(static_cast<std::size_t>(nW));
    for (int k = 0; k < nW; ++k) {
        double dSum = 0.0;
        for (int i = 0; i < nSub; ++i) {
            const double dX = k + (i + 0.5) / nSub - 0.5;
            double dV = dBase;
            for (const auto& s : vecSteps) dV += s.second * quartz::testing::stepBlurAt(dX, s.first, 0.8);
            dSum += dV;
        }
        vecLut[static_cast<std::size_t>(k)] = dSum / nSub;
    }
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH));
    std::mt19937 rng(29);
    std::normal_distribution<double> nd(0.0, dNoise > 0.0 ? dNoise : 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            const double dV = vecLut[static_cast<std::size_t>(c)] + (dNoise > 0.0 ? nd(rng) : 0.0);
            vecBuf[static_cast<std::size_t>(r) * static_cast<std::size_t>(nW) + static_cast<std::size_t>(c)] =
                static_cast<unsigned char>(std::clamp<long>(std::lround(dV), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

// 20261012 ZJH 同 applyAndRun，另给基准（跟随基准的工具按它把参考系的 ROI 变到这一帧）
bool applyAndRunBase(ITool& tool, const TouchProposal& p, ParamSet base, const HalconCpp::HImage& img, const QString& strNode, ResultTable* pTable,
                     QString* pErr, const HalconCpp::HHomMat2D& hoBase) {
    if (!p.strRoiKey.isEmpty()) base.set(p.strRoiKey, p.roi);
    for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) base.set(it.key(), it.value());
    if (!tool.applyParams(base, pErr)) return false;
    pTable->setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc;
    rc.pTable = pTable;
    ToolContext ctx(rc);
    ctx.strNode = strNode;
    ctx.hoBase = hoBase;
    return tool.run(ctx) == ToolStatus::Ok;
}

// 20261012 ZJH 结果表里某标量的第一个值（没有 = NaN；先判长度再取值）
double firstOf(const ResultTable& t, const char* szKey) {
    const QVariantList lst = t.scalar(QString::fromUtf8(szKey));
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble();
}

}   // namespace

TEST_CASE("Q5R-A1/A2 合同：单边取样在前面有一条 0.6 倍的同极性边时，写进真卡尺「首条」量到光标那条；边对之间夹一条反号弱边时量到建议的那一对") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pTool);
    QString strErr;
    // 20261012 ZJH ① 20 →(90.2，+80)→ 100 →(100.3，+130)→ 230，光标在强边上
    const HalconCpp::HImage img = steps(220, 200, 20.0, {{90.2, 80.0}, {100.3, 130.0}});
    TouchOptions o;
    o.strCaliperMode = QStringLiteral("pos");
    o.dPickRadiusPx = 6.0;
    const TouchProposal p = touchPropose(img, TouchTool::Caliper, 100.0, 100.8, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    ParamSet base;
    base.set(QStringLiteral("mode"), QStringLiteral("pos"));
    ResultTable t1;
    REQUIRE_MESSAGE(applyAndRun(*pTool, p, base, img, QStringLiteral("卡尺"), &t1, &strErr), strErr.toStdString());
    CHECK(std::fabs(firstOf(t1, "卡尺.edge1Col") - 100.3) < 0.1);
    // 20261012 ZJH ② 边对：230 →(80，−100)→ 130 →(85，+35)→ 165 →(95，+60)→ 225；光标在 82（暗侧），对边 95，中间 85 那条弱反号边要压过去
    const HalconCpp::HImage pair = steps(220, 200, 230.0, {{80.0, -100.0}, {85.0, 35.0}, {95.0, 60.0}});
    o.strCaliperMode = QStringLiteral("pairs");
    const TouchProposal q = touchPropose(pair, TouchTool::Caliper, 100.0, 82.0, o);
    REQUIRE_MESSAGE(q.bOk, q.strWhy.toStdString());
    ParamSet bp;
    bp.set(QStringLiteral("mode"), QStringLiteral("pairs"));
    ResultTable t2;
    REQUIRE_MESSAGE(applyAndRun(*pTool, q, bp, pair, QStringLiteral("卡尺"), &t2, &strErr), strErr.toStdString());
    INFO("width=", firstOf(t2, "卡尺.value"), " threshold=", q.params.value(QStringLiteral("threshold")).toDouble());
    CHECK(std::fabs(firstOf(t2, "卡尺.value") - 15.0) < 0.2);
    // 20261012 ZJH ③ 竞争边就在框里：20 →(95.8，+80)→ 100 →(100.3，+130)→ 230，只差 4.5 px——框收不短，要把阈值抬过 80
    const HalconCpp::HImage imgNear = steps(220, 200, 20.0, {{95.8, 80.0}, {100.3, 130.0}});
    o.strCaliperMode = QStringLiteral("pos");
    const TouchProposal r = touchPropose(imgNear, TouchTool::Caliper, 100.0, 101.0, o);
    REQUIRE_MESSAGE(r.bOk, r.strWhy.toStdString());
    ResultTable t3;
    REQUIRE_MESSAGE(applyAndRun(*pTool, r, base, imgNear, QStringLiteral("卡尺"), &t3, &strErr), strErr.toStdString());
    INFO("edge=", firstOf(t3, "卡尺.edge1Col"), " threshold=", r.params.value(QStringLiteral("threshold")).toDouble(), " len1=", r.roi.value(QStringLiteral("len1")).toDouble());
    CHECK(std::fabs(firstOf(t3, "卡尺.edge1Col") - 100.3) < 0.15);
    // 20261012 ZJH ④ 边对的对边弱（第一条的 0.43 倍）、旁边有 25 级的小起伏：3 × 噪声（75）高过对边（65），阈值要封顶在 0.8 × 65 以内，
    // 否则真卡尺看不见对边、配不成对。230 →(80，−150)→ 80 →(95，+65)→ 145，之后 105 / 110 / 115 / 120 处 ±25 的起伏
    const HalconCpp::HImage weak = steps(220, 200, 230.0, {{80.0, -150.0}, {95.0, 65.0}, {105.0, 25.0}, {110.0, -25.0}, {115.0, 25.0}, {120.0, -25.0}});
    o.strCaliperMode = QStringLiteral("pairs");
    const TouchProposal w = touchPropose(weak, TouchTool::Caliper, 100.0, 82.0, o);
    REQUIRE_MESSAGE(w.bOk, w.strWhy.toStdString());
    CHECK(w.params.value(QStringLiteral("threshold")).toDouble() <= 0.8 * w.dContrast + 0.5);
    ResultTable t4;
    REQUIRE_MESSAGE(applyAndRun(*pTool, w, bp, weak, QStringLiteral("卡尺"), &t4, &strErr), strErr.toStdString());
    INFO("width=", firstOf(t4, "卡尺.value"), " threshold=", w.params.value(QStringLiteral("threshold")).toDouble());
    CHECK(std::fabs(firstOf(t4, "卡尺.value") - 15.0) < 0.2);
}

TEST_CASE("Q5R-A6 合同：edgeSelect = last、后面有一条 0.53 倍的同极性边——调优把阈值抬过它，真卡尺「末条」量到最强那条") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pTool);
    QString strErr;
    const HalconCpp::HImage img = steps(220, 200, 20.0, {{90.2, 150.0}, {100.3, 80.0}});
    const QVariantMap roi{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 95.0}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("len1"), 15.0},
                          {QStringLiteral("len2"), 5.0}};
    ParamSet base;
    base.set(QStringLiteral("measureRoi"), roi);
    base.set(QStringLiteral("mode"), QStringLiteral("pos"));
    base.set(QStringLiteral("edgeSelect"), QStringLiteral("last"));
    base.set(QStringLiteral("threshold"), 5.0);
    base.set(QStringLiteral("transition"), QStringLiteral("all"));
    QVariantMap cur;
    for (const QString& k : base.keys()) cur.insert(k, base.value(k));
    const TouchProposal p = touchTune(img, TouchTool::Caliper, QVariantMap(), cur);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    ResultTable t;
    REQUIRE_MESSAGE(applyAndRun(*pTool, p, base, img, QStringLiteral("卡尺"), &t, &strErr), strErr.toStdString());
    INFO("threshold=", p.params.value(QStringLiteral("threshold")).toDouble());
    CHECK(std::fabs(firstOf(t, "卡尺.edge1Col") - 90.2) < 0.1);
}

TEST_CASE("Q5R-A4 合同：touchSourceImage 与真图像源插件出的图逐像素相同（彩图转灰、帧组第 k 帧）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pSrc = loadTool(registry, QStringLiteral("ImageSource"));
    REQUIRE(pSrc);
    const HalconCpp::HImage r = steps(64, 48, 40.0, {{30.3, 150.0}}, 0.0), g = steps(64, 48, 200.0, {{20.3, -100.0}}, 0.0), b = steps(64, 48, 90.0, {}, 0.0);
    const HalconCpp::HImage rgb = r.Compose3(g, b);
    for (const int nGroup : {1, 3}) {
        auto pFrame = std::make_shared<Frame>();
        pFrame->hoImage = rgb;
        pFrame->nGroupFrames = nGroup;
        ParamSet ps;
        ps.set(QStringLiteral("toGray"), true);
        ps.set(QStringLiteral("frameIndex"), nGroup > 1 ? 1 : 0);
        QString strErr;
        REQUIRE_MESSAGE(pSrc->applyParams(ps, &strErr), strErr.toStdString());
        ResultTable t;
        RunContext rc;
        rc.pTable = &t;
        rc.frame = pFrame;
        ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("图像源");
        REQUIRE(pSrc->run(ctx) == ToolStatus::Ok);
        const HalconCpp::HImage hoTool = t.image(QStringLiteral("图像源.image"));
        QVariantMap mapSrc;
        for (const QString& k : ps.keys()) mapSrc.insert(k, ps.value(k));
        const HalconCpp::HImage hoMine = touchSourceImage(rgb, nGroup, mapSrc, &strErr);
        REQUIRE(hoMine.IsInitialized());
        REQUIRE(hoTool.CountChannels().L() == hoMine.CountChannels().L());
        double dMaxDiff = 0.0;
        for (Hlong rr = 0; rr < 48; rr += 3) {
            for (Hlong cc = 0; cc < 64; cc += 3) dMaxDiff = std::max(dMaxDiff, std::fabs(hoTool.GetGrayval(rr, cc)[0].D() - hoMine.GetGrayval(rr, cc)[0].D()));
        }
        INFO("group=", nGroup);
        CHECK(dMaxDiff < 1e-9);
    }
}

TEST_CASE("Q5R-A5 合同：跟随基准的真卡尺——在平移旋转过的帧上取样、ROI 换回参考系写进去，带同一基准跑，量到光标那条边") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pTool);
    // 20261012 ZJH 这一帧：竖直边在第 100.3 列（暗→亮）；基准把参考系平移 (+7, +12) 并转 8°
    const HalconCpp::HImage img = steps(240, 220, 30.0, {{100.3, 170.0}});
    HalconCpp::HHomMat2D hoBase;
    hoBase.HomMat2dIdentity();
    // 20261012 ZJH 平移比量测框还长（40 px）：ROI 不换回参考系，工具会到别处量
    hoBase = hoBase.HomMat2dRotate(8.0 * 3.14159265358979323846 / 180.0, 110.0, 110.0).HomMat2dTranslate(7.0, 40.0);
    TouchOptions o;
    o.strCaliperMode = QStringLiteral("pos");
    TouchProposal p = touchPropose(img, TouchTool::Caliper, 110.0, 101.0, o);
    REQUIRE_MESSAGE(p.bOk, p.strWhy.toStdString());
    p.roi = touchRoiToBase(TouchTool::Caliper, p.roi, hoBase);   // 20261012 ZJH 写进工具前换回参考系
    ParamSet base;
    base.set(QStringLiteral("mode"), QStringLiteral("pos"));
    ResultTable t;
    QString strErr;
    REQUIRE_MESSAGE(applyAndRunBase(*pTool, p, base, img, QStringLiteral("卡尺"), &t, &strErr, hoBase), strErr.toStdString());
    CHECK(std::fabs(firstOf(t, "卡尺.edge1Col") - 100.3) < 0.1);
}
