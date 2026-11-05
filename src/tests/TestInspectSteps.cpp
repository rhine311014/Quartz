// 20261103 ZJH S1b 检测工位调机态步骤条的纯模型（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P1「步骤条行」表）：
// 六步各自的做完 / 未做 / 标黄判据、一句说明、点它去哪；工具类型归哪一步；还没有这类工具时工具库展开哪几类
#include <doctest/doctest.h>
#include "InspectSteps.h"

using namespace quartz::ui;
using namespace quartz::vision;

namespace {

// 20261103 ZJH 按（名字, 类型）串成一条链：第一个接第二个、第二个接第三个……（拓扑序 = 给的顺序）
Flow chain(const QVector<QPair<QString, QString>>& vecNodes) {
    Flow f;                                    // 20261103 ZJH 要交回的流程
    for (const auto& pr : vecNodes) {          // 20261103 ZJH 逐个工具
        FlowNode n;                            // 20261103 ZJH 这一个
        n.strName = pr.first;                  // 20261103 ZJH 名字
        n.strType = pr.second;                 // 20261103 ZJH 类型
        f.nodes.push_back(n);                  // 20261103 ZJH 收下
    }
    for (int i = 1; i < vecNodes.size(); ++i) f.edges.push_back({vecNodes.at(i - 1).first, vecNodes.at(i).first});   // 20261103 ZJH 前一个接后一个
    return f;                                  // 20261103 ZJH 交回
}

// 20261103 ZJH 一条简报：合格 / 不合格、状态、原因
NodeBrief brief(const QString& strNode, bool bOk, quartz::abi::ToolStatus status = quartz::abi::ToolStatus::Ok, const QString& strError = QString()) {
    NodeBrief b;            // 20261103 ZJH 简报
    b.strNode = strNode;    // 20261103 ZJH 哪个工具
    b.bOk = bOk;            // 20261103 ZJH 合格与否
    b.status = status;      // 20261103 ZJH 执行状态
    b.strError = strError;  // 20261103 ZJH 原因
    b.nUs = 1000;           // 20261103 ZJH 1 ms
    return b;               // 20261103 ZJH 交回
}

// 20261103 ZJH 取第 step 步（inspectSteps 恒交 6 项、按枚举顺序）
InspectStepInfo stepOf(const QVector<InspectStepInfo>& vec, InspectStep step) {
    return vec.value(static_cast<int>(step));   // 20261103 ZJH 越界给缺省（用例里先 REQUIRE 了 6 项）
}

}  // namespace

TEST_CASE("InspectSteps: an empty flow is six todo steps in order, each telling what is missing; tool steps go to the library, the rest to their page") {
    const QVector<InspectStepInfo> vec = inspectSteps(Flow{}, {}, false, InspectStepFacts{});   // 20261103 ZJH 什么都没有
    REQUIRE(vec.size() == kInspectStepCount);   // 20261103 ZJH 恒为六步
    for (int i = 0; i < kInspectStepCount; ++i) {
        CHECK(vec.at(i).step == static_cast<InspectStep>(i));        // 20261103 ZJH 顺序 = 枚举顺序
        CHECK(vec.at(i).state == InspectStepState::Todo);            // 20261103 ZJH 全是未做
    }
    CHECK(stepOf(vec, InspectStep::Camera).strWhy == QStringLiteral("还没有图像源"));
    CHECK(stepOf(vec, InspectStep::Camera).eGo == InspectStepGo::Library);   // 20261103 ZJH 没有图像源：去工具库
    CHECK(stepOf(vec, InspectStep::Locate).strWhy == QStringLiteral("还没有定位工具"));
    CHECK(stepOf(vec, InspectStep::Locate).eGo == InspectStepGo::Library);
    CHECK(stepOf(vec, InspectStep::Measure).strWhy == QStringLiteral("还没有测量工具"));
    CHECK(stepOf(vec, InspectStep::Measure).eGo == InspectStepGo::Library);
    CHECK(stepOf(vec, InspectStep::Judge).strWhy == QStringLiteral("还没有判定项"));
    CHECK(stepOf(vec, InspectStep::Judge).eGo == InspectStepGo::Page);
    CHECK(stepOf(vec, InspectStep::Output).strWhy == QStringLiteral("还没配"));
    CHECK(stepOf(vec, InspectStep::Output).eGo == InspectStepGo::Page);
    CHECK(stepOf(vec, InspectStep::Run).strWhy == QStringLiteral("还差 5 步"));
    CHECK(stepOf(vec, InspectStep::Run).eGo == InspectStepGo::Page);
}

TEST_CASE("InspectSteps camera: an image source that has not run is todo (no frame yet); a grabbed frame is done; a failed grab is yellow with the recent-runs reason; briefs are ignored before any run") {
    const Flow f = chain({{QStringLiteral("图像源"), QStringLiteral("ImageSource")}});   // 20261103 ZJH 只有图像源
    {
        const InspectStepInfo s = stepOf(inspectSteps(f, {}, false, {}), InspectStep::Camera);   // 20261103 ZJH 还没跑
        CHECK(s.state == InspectStepState::Todo);
        CHECK(s.strWhy == QStringLiteral("还没取到图"));
        CHECK(s.eGo == InspectStepGo::Tool);                 // 20261103 ZJH 有图像源：点它选中它
        CHECK(s.strTool == QStringLiteral("图像源"));
    }
    {
        const InspectStepInfo s = stepOf(inspectSteps(f, {brief(QStringLiteral("图像源"), true)}, true, {}), InspectStep::Camera);   // 20261103 ZJH 取到图
        CHECK(s.state == InspectStepState::Done);
        CHECK(s.strWhy == QStringLiteral("图像源"));
        CHECK(s.strTool == QStringLiteral("图像源"));
    }
    {
        // 20261103 ZJH 取图失败：标黄，原因 = 「最近一次」那一行（未找到 · 原因第一行）
        const QVector<NodeBrief> vecB = {brief(QStringLiteral("图像源"), false, quartz::abi::ToolStatus::NotFound, QStringLiteral("文件夹里没有图\n第二行不写"))};
        const InspectStepInfo s = stepOf(inspectSteps(f, vecB, true, {}), InspectStep::Camera);
        CHECK(s.state == InspectStepState::Warn);
        CHECK(s.strWhy.startsWith(QStringLiteral("图像源 ")));
        CHECK(s.strWhy.contains(QStringLiteral("文件夹里没有图")));
        CHECK_FALSE(s.strWhy.contains(QStringLiteral("第二行")));   // 20261103 ZJH 只取原因第一行（同「最近一次」）
        CHECK(s.strTool == QStringLiteral("图像源"));
        // 20261103 ZJH 同一份简报、还没跑过：一概不看
        CHECK(stepOf(inspectSteps(f, vecB, false, {}), InspectStep::Camera).state == InspectStepState::Todo);
    }
}

TEST_CASE("InspectSteps locate / measure: tools of the step's catalog categories make it done (first name, or 'X 等 N 个'); a failed one turns it yellow and points at that tool; disabled tools and other categories do not count") {
    // 20261103 ZJH 图像源 → 轮廓匹配 → 拟合直线 → 卡尺 → 预处理
    const Flow f = chain({{QStringLiteral("图像源"), QStringLiteral("ImageSource")}, {QStringLiteral("匹配1"), QStringLiteral("ShapeMatch")},
                          {QStringLiteral("直线1"), QStringLiteral("FitLine")}, {QStringLiteral("卡尺 2"), QStringLiteral("Caliper")},
                          {QStringLiteral("预处理1"), QStringLiteral("Preprocess")}});
    {
        const QVector<InspectStepInfo> vec = inspectSteps(f, {}, false, {});   // 20261103 ZJH 还没跑
        const InspectStepInfo loc = stepOf(vec, InspectStep::Locate);         // 20261103 ZJH 匹配 + 定位两类
        CHECK(loc.state == InspectStepState::Done);
        CHECK(loc.strWhy == QStringLiteral("匹配1 等 2 个"));
        CHECK(loc.eGo == InspectStepGo::Tool);
        CHECK(loc.strTool == QStringLiteral("匹配1"));                       // 20261103 ZJH 去这一类第一个（拓扑序）
        const InspectStepInfo mea = stepOf(vec, InspectStep::Measure);        // 20261103 ZJH 只有卡尺（预处理是采集类，不算）
        CHECK(mea.state == InspectStepState::Done);
        CHECK(mea.strWhy == QStringLiteral("卡尺 2"));
        CHECK(mea.strTool == QStringLiteral("卡尺 2"));
    }
    {
        // 20261103 ZJH 卡尺 2 没找到边、直线 1 超差：测量、定位都标黄，各指向没过的那个
        const QVector<NodeBrief> vecB = {brief(QStringLiteral("图像源"), true), brief(QStringLiteral("匹配1"), true), brief(QStringLiteral("直线1"), false),
                                         brief(QStringLiteral("卡尺 2"), false, quartz::abi::ToolStatus::NotFound, QStringLiteral("没找到边"))};
        const QVector<InspectStepInfo> vec = inspectSteps(f, vecB, true, {});
        const InspectStepInfo mea = stepOf(vec, InspectStep::Measure);
        CHECK(mea.state == InspectStepState::Warn);
        CHECK(mea.strWhy.startsWith(QStringLiteral("卡尺 2 ")));
        CHECK(mea.strWhy.contains(QStringLiteral("没找到边")));
        CHECK(mea.strTool == QStringLiteral("卡尺 2"));
        const InspectStepInfo loc = stepOf(vec, InspectStep::Locate);
        CHECK(loc.state == InspectStepState::Warn);
        CHECK(loc.strWhy == QStringLiteral("直线1 NG"));
        CHECK(loc.strTool == QStringLiteral("直线1"));                       // 20261103 ZJH 指向没过的，不是第一个
    }
    {
        // 20261103 ZJH 读码、AI 也算测量（检测类）；停用的匹配不算定位
        Flow g = chain({{QStringLiteral("图像源"), QStringLiteral("ImageSource")}, {QStringLiteral("匹配1"), QStringLiteral("ShapeMatch")},
                        {QStringLiteral("码1"), QStringLiteral("BarCode")}, {QStringLiteral("分类1"), QStringLiteral("DlClassify")}});
        g.nodes[1].bEnabled = false;   // 20261103 ZJH 停用匹配
        const QVector<InspectStepInfo> vec = inspectSteps(g, {}, false, {});
        CHECK(stepOf(vec, InspectStep::Locate).state == InspectStepState::Todo);
        CHECK(stepOf(vec, InspectStep::Locate).eGo == InspectStepGo::Library);
        CHECK(stepOf(vec, InspectStep::Measure).state == InspectStepState::Done);
        CHECK(stepOf(vec, InspectStep::Measure).strWhy == QStringLiteral("码1 等 2 个"));
    }
}

// 20261104 ZJH P1 评审第 7 条：工具名是人起的，里面可能就有「%1」——「X 等 N 个」走多参 arg（一次替换），名字里的 %1 不会被下一次 arg 当成占位符吃掉
TEST_CASE("InspectSteps locate: a tool name containing %1 stays intact in 'X 等 N 个' (one multi-arg replacement, not chained arg)") {
    // 20261104 ZJH 两个定位工具，第一个的名字里带「%1」
    const Flow f = chain({{QStringLiteral("定位%1"), QStringLiteral("FitLine")}, {QStringLiteral("直线 2"), QStringLiteral("FitLine")}});
    const InspectStepInfo loc = stepOf(inspectSteps(f, {}, false, {}), InspectStep::Locate);   // 20261104 ZJH 还没跑：做完、写有什么
    CHECK(loc.state == InspectStepState::Done);
    CHECK(loc.strWhy == QStringLiteral("定位%1 等 2 个"));   // 20261104 ZJH 链式 .arg(名).arg(2) 会写成「定位2 等 %2 个」
    CHECK(loc.strTool == QStringLiteral("定位%1"));          // 20261104 ZJH 点它去的那个名字也原样
}

TEST_CASE("InspectSteps judge: limit sheet rows make it done ('N 项'), rows that did not pass turn it yellow ('N 项没过'), no rows is todo; it always goes to its page") {
    InspectStepFacts facts;   // 20261103 ZJH 上下限总表
    facts.nLimitRows = 4;     // 20261103 ZJH 4 项
    CHECK(stepOf(inspectSteps(Flow{}, {}, false, facts), InspectStep::Judge).state == InspectStepState::Done);
    CHECK(stepOf(inspectSteps(Flow{}, {}, false, facts), InspectStep::Judge).strWhy == QStringLiteral("4 项"));
    facts.nLimitFails = 2;    // 20261103 ZJH 2 项没过
    const InspectStepInfo s = stepOf(inspectSteps(Flow{}, {}, false, facts), InspectStep::Judge);
    CHECK(s.state == InspectStepState::Warn);
    CHECK(s.strWhy == QStringLiteral("2 项没过"));
    CHECK(s.eGo == InspectStepGo::Page);
    facts.nLimitRows = 0;     // 20261103 ZJH 没有项：没过的数不看
    CHECK(stepOf(inspectSteps(Flow{}, {}, false, facts), InspectStep::Judge).state == InspectStepState::Todo);
}

// 20261104 ZJH P3 评审第 4 条：与总表判定列同一个口径——缺值不算没过（不标黄），说明里另带一句「N 项缺值」，与表上的琥珀「缺值」对得上
TEST_CASE("P3fix InspectSteps judge: missing items are not failures; the line says how many are missing next to how many failed") {
    InspectStepFacts facts;     // 20261104 ZJH 3 项：1 项 NG、1 项缺值
    facts.nLimitRows = 3;
    facts.nLimitFails = 1;
    facts.nLimitMissing = 1;
    const InspectStepInfo s = stepOf(inspectSteps(Flow{}, {}, false, facts), InspectStep::Judge);
    CHECK(s.state == InspectStepState::Warn);
    CHECK(s.strWhy == QStringLiteral("1 项没过，1 项缺值"));
    facts.nLimitFails = 0;      // 20261104 ZJH 没有 NG、只有缺值：不标黄，说几项、几项缺值
    const InspectStepInfo s2 = stepOf(inspectSteps(Flow{}, {}, false, facts), InspectStep::Judge);
    CHECK(s2.state == InspectStepState::Done);
    CHECK(s2.strWhy == QStringLiteral("3 项，1 项缺值"));
    facts.nLimitMissing = 0;    // 20261104 ZJH 都量到、都过：原样「3 项」
    CHECK(stepOf(inspectSteps(Flow{}, {}, false, facts), InspectStep::Judge).strWhy == QStringLiteral("3 项"));
}

TEST_CASE("InspectSteps output: open recipe results or a send-result / PLC-write tool make it done; a failed one turns it yellow; PLC read alone does not count") {
    {
        InspectStepFacts facts;     // 20261103 ZJH 3 个开放的配方结果
        facts.nRecipeResults = 3;
        const InspectStepInfo s = stepOf(inspectSteps(Flow{}, {}, false, facts), InspectStep::Output);
        CHECK(s.state == InspectStepState::Done);
        CHECK(s.strWhy == QStringLiteral("3 个配方结果"));
        CHECK(s.eGo == InspectStepGo::Page);
    }
    const Flow fSend = chain({{QStringLiteral("图像源"), QStringLiteral("ImageSource")}, {QStringLiteral("发送1"), QStringLiteral("SendResult")}});
    CHECK(stepOf(inspectSteps(fSend, {}, false, {}), InspectStep::Output).state == InspectStepState::Done);
    CHECK(stepOf(inspectSteps(fSend, {}, false, {}), InspectStep::Output).strWhy == QStringLiteral("发送1"));
    const Flow fWrite = chain({{QStringLiteral("图像源"), QStringLiteral("ImageSource")}, {QStringLiteral("写1"), QStringLiteral("PlcWrite")}});
    const InspectStepInfo sBad = stepOf(inspectSteps(fWrite, {brief(QStringLiteral("图像源"), true),
                                                              brief(QStringLiteral("写1"), false, quartz::abi::ToolStatus::Failed, QStringLiteral("PLC 没连上"))}, true, {}),
                                        InspectStep::Output);
    CHECK(sBad.state == InspectStepState::Warn);
    CHECK(sBad.strWhy.contains(QStringLiteral("写1")));
    CHECK(sBad.strWhy.contains(QStringLiteral("PLC 没连上")));
    const Flow fRead = chain({{QStringLiteral("图像源"), QStringLiteral("ImageSource")}, {QStringLiteral("读1"), QStringLiteral("PlcRead")}});
    CHECK(stepOf(inspectSteps(fRead, {}, false, {}), InspectStep::Output).state == InspectStepState::Todo);
}

TEST_CASE("InspectSteps run: done only when the five steps before it are done ('可以开跑'); otherwise todo counting what is left, yellow ones included") {
    const Flow f = chain({{QStringLiteral("图像源"), QStringLiteral("ImageSource")}, {QStringLiteral("匹配1"), QStringLiteral("ShapeMatch")},
                          {QStringLiteral("卡尺1"), QStringLiteral("Caliper")}, {QStringLiteral("发送1"), QStringLiteral("SendResult")}});
    const QVector<NodeBrief> vecOk = {brief(QStringLiteral("图像源"), true), brief(QStringLiteral("匹配1"), true), brief(QStringLiteral("卡尺1"), true),
                                      brief(QStringLiteral("发送1"), true)};   // 20261103 ZJH 全过
    InspectStepFacts facts;   // 20261103 ZJH 判定 2 项、都过
    facts.nLimitRows = 2;
    const InspectStepInfo sDone = stepOf(inspectSteps(f, vecOk, true, facts), InspectStep::Run);
    CHECK(sDone.state == InspectStepState::Done);
    CHECK(sDone.strWhy == QStringLiteral("可以开跑"));
    facts.nLimitFails = 1;    // 20261103 ZJH 判定标黄：运行还差 1 步
    const InspectStepInfo sLeft = stepOf(inspectSteps(f, vecOk, true, facts), InspectStep::Run);
    CHECK(sLeft.state == InspectStepState::Todo);
    CHECK(sLeft.strWhy == QStringLiteral("还差 1 步"));
}

TEST_CASE("InspectSteps: tool types map to steps by catalog category (image source, locate + match, measure + code + AI, judge, send / PLC write), others belong to none; names and library categories per step") {
    CHECK(inspectStepOfType(QStringLiteral("ImageSource")) == InspectStep::Camera);
    CHECK(inspectStepOfType(QStringLiteral("Preprocess")) == InspectStep::Count);   // 20261103 ZJH 采集类里的预处理不是相机
    CHECK(inspectStepOfType(QStringLiteral("ShapeMatch")) == InspectStep::Locate);
    CHECK(inspectStepOfType(QStringLiteral("FitLine")) == InspectStep::Locate);
    CHECK(inspectStepOfType(QStringLiteral("Caliper")) == InspectStep::Measure);
    CHECK(inspectStepOfType(QStringLiteral("DataCode")) == InspectStep::Measure);
    CHECK(inspectStepOfType(QStringLiteral("DlAnomaly")) == InspectStep::Measure);
    CHECK(inspectStepOfType(QStringLiteral("Judge")) == InspectStep::Judge);
    CHECK(inspectStepOfType(QStringLiteral("Calc")) == InspectStep::Judge);
    CHECK(inspectStepOfType(QStringLiteral("SendResult")) == InspectStep::Output);
    CHECK(inspectStepOfType(QStringLiteral("PlcWrite")) == InspectStep::Output);
    CHECK(inspectStepOfType(QStringLiteral("PlcRead")) == InspectStep::Count);
    CHECK(inspectStepOfType(QStringLiteral("Condition")) == InspectStep::Count);
    CHECK(inspectStepOfType(QStringLiteral("NoSuchTool")) == InspectStep::Count);
    CHECK(inspectStepName(InspectStep::Camera) == QStringLiteral("相机"));
    CHECK(inspectStepName(InspectStep::Run) == QStringLiteral("运行"));
    CHECK(inspectStepName(InspectStep::Count).isEmpty());
    CHECK(inspectStepCategories(InspectStep::Camera) == QVector<ToolCategory>{ToolCategory::Acquire});
    CHECK(inspectStepCategories(InspectStep::Locate) == QVector<ToolCategory>({ToolCategory::Match, ToolCategory::Locate}));
    CHECK(inspectStepCategories(InspectStep::Measure) == QVector<ToolCategory>({ToolCategory::Measure, ToolCategory::Code, ToolCategory::Ai}));
    CHECK(inspectStepCategories(InspectStep::Judge).isEmpty());
}
