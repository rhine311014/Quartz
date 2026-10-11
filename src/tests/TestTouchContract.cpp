// 20261012 ZJH Q5 easyTouch 合同用例（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §5）：
// 取样模块的参数键在本模块与插件各写一份（界面层不能包含检测工具的头文件）——这里装真插件，把建议原样写进工具、跑一次，
// 量到的与合成图的真值对得上，才算建议「能用」；建议里的键必须都在插件的 paramSpecs 里
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ResultTable.h"
#include "SyntheticEdge.h"
#include "ToolRegistry.h"
#include "TouchSample.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QVariantMap>
#include <cmath>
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
