// 20261015 ZJH Q13c-T4「配方参数和结果」页显示模型的用例（设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R8）：
// 两张表按类型、位号排；本工位的行可改、别的工位只读；参数值取方案（没写取规格缺省）、结果值按名字对最近一轮；核对出的问题进说明并计数；
// 「添加」候选只给本工位、按节点顺序参数在前，不列已开放 / 锁定 / 不能开放的；值与标志的文字。算子用真插件里的模板（Template）
#include <doctest/doctest.h>
#include "ExposePageRows.h"      // 被测
#include "Flow.h"                // kLockedParamsKey
#include "PluginHost.h"
#include "Solution.h"
#include "SolutionInterface.h"   // writeNodeExposes
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>   // 20261015 ZJH 手造读不了的项

#include <utility>   // 20261015 ZJH std::pair

using namespace quartz::vision;
using namespace quartz::ui;

namespace {

// 20261015 ZJH 插件注册表（按进程只加载一次）
ToolRegistry& pageRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261015 ZJH 一项开放
ExposeItem pageItem(ExposeKind eKind, const char* szRef, const char* szName, ExposeType eType, int nSlot) {
    ExposeItem it;
    it.eKind = eKind;
    it.strRef = QString::fromUtf8(szRef);
    it.strName = QString::fromUtf8(szName);
    it.eType = eType;
    it.nSlot = nSlot;
    return it;
}

// 20261015 ZJH 三个工位：甲、乙本机，丙远程；各两个模板节点「模板」「模板2」
Solution threeStations() {
    Solution sol = Solution::makeEmpty(QStringLiteral("页面"));
    for (const char* sz : {"甲", "乙", "丙"}) {
        StationDef def;
        def.strName = QString::fromUtf8(sz);
        def.strExecutor = def.strName == QStringLiteral("丙") ? QStringLiteral("slave:从机A") : QStringLiteral("local");
        for (const char* szNode : {"模板", "模板2"}) {
            FlowNode node;
            node.strName = QString::fromUtf8(szNode);
            node.strType = QStringLiteral("Template");
            def.flow.nodes.push_back(node);
        }
        sol.stations.push_back(def);
    }
    return sol;
}

FlowNode& nodeOf(Solution& sol, const char* szStation, const char* szNode) {   // 20261015 ZJH 取节点（测试里一定在）
    return *sol.station(QString::fromUtf8(szStation))->flow.node(QString::fromUtf8(szNode));
}

}   // namespace

TEST_CASE("Q13c-T4 expose page: rows are grouped by type then slot; only the open station's rows are editable; parameter values come from the solution and result values from the last record by name") {
    REQUIRE(pageRegistry().has(QStringLiteral("Template")));
    Solution sol = threeStations();
    writeNodeExposes(nodeOf(sol, "甲", "模板"), {pageItem(ExposeKind::Param, "delayMs", "延时", ExposeType::DInt, 0),
                                               pageItem(ExposeKind::Result, "width", "宽度", ExposeType::DInt, 1),
                                               pageItem(ExposeKind::Result, "ok", "通过", ExposeType::Bool, 0)});
    writeNodeExposes(nodeOf(sol, "甲", "模板2"), {pageItem(ExposeKind::Param, "simulateFail", "失败开关", ExposeType::Bool, 0)});
    writeNodeExposes(nodeOf(sol, "乙", "模板"), {pageItem(ExposeKind::Result, "width", "乙宽度", ExposeType::DInt, 0)});
    nodeOf(sol, "甲", "模板").params.set(QStringLiteral("delayMs"), 30);   // 20261015 ZJH 写了的取写的；模板2 的 simulateFail 没写取缺省（否）
    ExposedValue vWidth;   // 20261015 ZJH 甲最近一轮：宽度 64
    vWidth.strName = QStringLiteral("宽度");
    vWidth.strNode = QStringLiteral("模板");   // 20261015 ZJH Q13c 评审 B-Q4：页面按节点 + 引用认项
    vWidth.strRef = QStringLiteral("width");
    vWidth.eType = ExposeType::DInt;
    vWidth.value = 64;
    vWidth.nFlags = exposeflag::kValid | exposeflag::kComputed;
    ExposedValue vOk;      // 20261015 ZJH 甲最近一轮：通过（多值取了第一个）
    vOk.strName = QStringLiteral("通过改名前");   // 20261015 ZJH 记录里还是改名之前的名字：照样按节点 + 引用对上（不用等下一轮）
    vOk.strNode = QStringLiteral("模板");
    vOk.strRef = QStringLiteral("ok");
    vOk.eType = ExposeType::Bool;
    vOk.value = true;
    vOk.nFlags = exposeflag::kValid | exposeflag::kComputed | exposeflag::kMulti;
    const ExposePageModel m = buildExposePage(sol, QStringLiteral("甲"), &pageRegistry(), {{QStringLiteral("甲"), {vWidth, vOk}}});
    REQUIRE(m.vecParams.size() == 2);
    CHECK(m.vecParams[0].strName == QStringLiteral("失败开关"));   // 20261015 ZJH BOOL 排在 DINT 前
    CHECK(m.vecParams[0].strValue == QStringLiteral("否"));        // 20261015 ZJH 没写：规格缺省
    CHECK(m.vecParams[1].strName == QStringLiteral("延时"));
    CHECK(m.vecParams[1].strValue == QStringLiteral("30"));
    CHECK(m.vecParams[1].bEditable);
    REQUIRE(m.vecResults.size() == 3);
    CHECK(m.vecResults[0].strName == QStringLiteral("通过"));      // 20261015 ZJH BOOL 第 0 位
    CHECK(m.vecResults[1].strName == QStringLiteral("乙宽度"));    // 20261015 ZJH DINT 第 0 位
    CHECK(m.vecResults[2].strName == QStringLiteral("宽度"));      // 20261015 ZJH DINT 第 1 位
    CHECK(m.vecResults[0].strValue == QStringLiteral("是"));
    CHECK(m.vecResults[0].strNote == QStringLiteral("多个值，取了第一个"));
    CHECK(m.vecResults[2].strValue == QStringLiteral("64"));
    CHECK(m.vecResults[2].strNote.isEmpty());                      // 20261015 ZJH 有效、没有别的标志
    CHECK(m.vecResults[1].strValue.isEmpty());                     // 20261015 ZJH 乙没有记录
    CHECK(m.vecResults[1].strNote.isEmpty());                      // 20261015 ZJH 没有记录 = 什么都不说（有过记录却没有它才说「本轮没算」）
    CHECK_FALSE(m.vecResults[1].bEditable);                        // 20261015 ZJH 别的工位只读
    CHECK(m.vecResults[2].bEditable);
    CHECK(m.vecResults[2].strRefText.contains(QStringLiteral("甲")));
    CHECK(m.vecResults[2].strRefText.contains(QStringLiteral("图宽")));   // 20261015 ZJH 引用写显示名
    CHECK(m.nProblems == 0);
}

TEST_CASE("Q13c-T4 expose page: problems found by the check are shown on their rows and counted") {
    Solution sol = threeStations();
    writeNodeExposes(nodeOf(sol, "甲", "模板"), {pageItem(ExposeKind::Result, "width", "宽度", ExposeType::DInt, 0)});
    writeNodeExposes(nodeOf(sol, "乙", "模板"), {pageItem(ExposeKind::Result, "elapsedUs", "耗时", ExposeType::DInt, 0)});   // 20261015 ZJH 撞 DINT 第 0 位
    const ExposePageModel m = buildExposePage(sol, QStringLiteral("甲"), &pageRegistry(), {});
    CHECK(m.nProblems == 1);
    REQUIRE(m.vecResults.size() == 2);
    for (const ExposeRow& r : m.vecResults) {   // 20261015 ZJH 报在后出现的那一项（乙的）上
        if (r.strName == QStringLiteral("耗时")) CHECK_FALSE(r.strProblem.isEmpty());
        else CHECK(r.strProblem.isEmpty());
    }
}

TEST_CASE("Q13c-T4 expose page: add candidates come from the open local station only, params before results per node, skipping exposed, locked and unexposable ones") {
    Solution sol = threeStations();
    writeNodeExposes(nodeOf(sol, "甲", "模板"), {pageItem(ExposeKind::Param, "delayMs", "延时", ExposeType::DInt, 0),
                                               pageItem(ExposeKind::Result, "width", "宽度", ExposeType::DInt, 0)});
    nodeOf(sol, "甲", "模板2").extra.insert(QLatin1String(kLockedParamsKey), QJsonArray{QStringLiteral("delayMs")});   // 20261015 ZJH 锁定的参数不列
    const ExposePageModel m = buildExposePage(sol, QStringLiteral("甲"), &pageRegistry(), {});
    QStringList lst;   // 20261015 ZJH 「节点/键」
    for (const ExposeCand& c : m.vecCands) lst << c.strNode + QLatin1Char('/') + c.strRef;
    CHECK(lst == QStringList{QStringLiteral("模板/simulateFail"), QStringLiteral("模板/elapsedUs"), QStringLiteral("模板/ok"),
                             QStringLiteral("模板2/simulateFail"), QStringLiteral("模板2/elapsedUs"), QStringLiteral("模板2/width"), QStringLiteral("模板2/ok")});
    CHECK(buildExposePage(sol, QStringLiteral("丙"), &pageRegistry(), {}).vecCands.isEmpty());   // 20261015 ZJH 远程工位：没有候选
    CHECK(buildExposePage(sol, QStringLiteral("甲"), nullptr, {}).vecCands.isEmpty());           // 20261015 ZJH 没注册表：没有候选
}

TEST_CASE("Q13c-T4 expose page: value text and flag notes") {
    ExposedValue v;   // 20261015 ZJH 无效值：空
    v.eType = ExposeType::Real;
    CHECK(exposedValueText(v).isEmpty());
    v.value = 1.25f;
    CHECK(exposedValueText(v) == QStringLiteral("1.25"));
    v.eType = ExposeType::String;
    v.value = QStringLiteral("abc");
    CHECK(exposedValueText(v) == QStringLiteral("abc"));
    CHECK(exposedValueNote(0) == QStringLiteral("本轮没算"));
    CHECK(exposedValueNote(exposeflag::kValid | exposeflag::kComputed).isEmpty());
    CHECK(exposedValueNote(exposeflag::kComputed | exposeflag::kNotConvertible).contains(QStringLiteral("转不成")));
    CHECK(exposedValueNote(exposeflag::kValid | exposeflag::kComputed | exposeflag::kOutOfRange).contains(QStringLiteral("钳")));
    CHECK(exposedValueNote(exposeflag::kValid | exposeflag::kComputed | exposeflag::kTruncated).contains(QStringLiteral("截断")));
}

// 20261015 ZJH Q13c 评审 A-M6 / A-M5 / B-I2 / A-M1：有过记录却没有这一项 = 「本轮没算」（与页面就地改值同口径）；行带节点内序号与能改成的类型；读不了的项计数
TEST_CASE("Q13c-T4 expose page: a station with records but without this item reads not computed; rows carry the item index and the allowed types; unreadable items are counted") {
    Solution sol = threeStations();
    writeNodeExposes(nodeOf(sol, "甲", "模板"), {pageItem(ExposeKind::Result, "width", "宽度", ExposeType::DInt, 0),
                                               pageItem(ExposeKind::Result, "ok", "通过", ExposeType::Bool, 0)});
    QJsonArray arr = nodeOf(sol, "甲", "模板").extra.value(QLatin1String(kExposeKey)).toArray();   // 20261015 ZJH 再塞一项以后版本的类型
    arr.push_back(QJsonObject{{QStringLiteral("kind"), QStringLiteral("result")}, {QStringLiteral("ref"), QStringLiteral("elapsedUs")},
                              {QStringLiteral("name"), QStringLiteral("将来")}, {QStringLiteral("type"), QStringLiteral("LREAL")}, {QStringLiteral("slot"), 0}});
    nodeOf(sol, "甲", "模板").extra.insert(QLatin1String(kExposeKey), arr);
    ExposedValue vOther;   // 20261015 ZJH 甲有记录，但只有「通过」
    vOther.strNode = QStringLiteral("模板");
    vOther.strRef = QStringLiteral("ok");
    vOther.eType = ExposeType::Bool;
    vOther.value = false;
    vOther.nFlags = exposeflag::kValid | exposeflag::kComputed;
    const ExposePageModel m = buildExposePage(sol, QStringLiteral("甲"), &pageRegistry(), {{QStringLiteral("甲"), {vOther}}});
    REQUIRE(m.vecResults.size() == 2);
    const ExposeRow& rOk = m.vecResults[0].strName == QStringLiteral("通过") ? m.vecResults[0] : m.vecResults[1];
    const ExposeRow& rW = m.vecResults[0].strName == QStringLiteral("宽度") ? m.vecResults[0] : m.vecResults[1];
    CHECK(rOk.strValue == QStringLiteral("否"));
    CHECK(rW.strValue.isEmpty());
    CHECK(rW.strNote == QStringLiteral("本轮没算"));
    CHECK(rW.nItem == 0);                                            // 20261015 ZJH 节点内序号
    CHECK(rOk.nItem == 1);
    CHECK(rW.lstTypes == QStringList{QStringLiteral("DINT"), QStringLiteral("INT")});   // 20261015 ZJH 整数字段：可改 INT
    CHECK(rOk.lstTypes == QStringList{QStringLiteral("BOOL")});
    CHECK(m.nUnreadable == 1);
}

// 20261015 ZJH Q13c 评审：值的文字与说明的边界——六位有效、假写「否」、空 / 节点没跑成的说明
TEST_CASE("Q13c-T4 expose page: value text keeps six significant digits and false reads no; empty and failed-node flags have notes") {
    ExposedValue v;
    v.eType = ExposeType::Real;
    v.value = 1.2345678;
    CHECK(exposedValueText(v) == QStringLiteral("1.23457"));
    v.eType = ExposeType::Bool;
    v.value = false;
    CHECK(exposedValueText(v) == QStringLiteral("否"));
    CHECK(exposedValueNote(exposeflag::kComputed | exposeflag::kEmpty).contains(QStringLiteral("没有值")));
    CHECK(exposedValueNote(exposeflag::kComputed | exposeflag::kNodeFailed).contains(QStringLiteral("没跑成")));
}

// 20261015 ZJH Q13c 变异 P03：同一工位两个节点开放了同名字段（各自的 width）——值按节点 + 引用认，不串
TEST_CASE("Q13c mutation P03: result values are matched by node and reference, not by reference alone") {
    Solution sol = threeStations();
    writeNodeExposes(nodeOf(sol, "甲", "模板"), {pageItem(ExposeKind::Result, "width", "宽一", ExposeType::DInt, 0)});
    writeNodeExposes(nodeOf(sol, "甲", "模板2"), {pageItem(ExposeKind::Result, "width", "宽二", ExposeType::DInt, 1)});
    QVector<ExposedValue> vecLast;   // 20261015 ZJH 最近一轮：模板 = 11、模板2 = 22（模板2 排在前面，只按引用认就会认错）
    for (const auto& [szNode, nValue] : {std::pair<const char*, int>{"模板2", 22}, std::pair<const char*, int>{"模板", 11}}) {
        ExposedValue v;
        v.strNode = QString::fromUtf8(szNode);
        v.strRef = QStringLiteral("width");
        v.eType = ExposeType::DInt;
        v.value = nValue;
        v.nFlags = exposeflag::kValid | exposeflag::kComputed;
        vecLast.push_back(v);
    }
    const ExposePageModel m = buildExposePage(sol, QStringLiteral("甲"), &pageRegistry(), {{QStringLiteral("甲"), vecLast}});
    QHash<QString, QString> mapValue;   // 20261015 ZJH 名字 → 值文字
    for (const ExposeRow& r : m.vecResults) mapValue.insert(r.strName, r.strValue);
    CHECK(mapValue.value(QStringLiteral("宽一")) == QStringLiteral("11"));
    CHECK(mapValue.value(QStringLiteral("宽二")) == QStringLiteral("22"));
}

// 20261015 ZJH Q13c 变异 C16：本地试跑按草稿名记标量；草稿里节点改了名（还没进方案）——按草稿名抄到值，交回的节点名是方案名（页面按它认项）
TEST_CASE("Q13c mutation C16: local trial values are read by draft name and handed back under the solution name") {
    ExposeItem it = pageItem(ExposeKind::Result, "width", "宽度", ExposeType::DInt, 0);
    it.strStation = QStringLiteral("甲");
    it.strNode = QStringLiteral("模板");   // 20261015 ZJH 方案名
    const QHash<QString, QVariantList> mapScalars{{QStringLiteral("模板改.width"), QVariantList{64}}};   // 20261015 ZJH 试跑按草稿名记
    const QVector<ExposedValue> vec = localExposedValuesOf({it}, mapScalars, [](const QString& s) { return s == QStringLiteral("模板") ? QStringLiteral("模板改") : s; });
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].strNode == QStringLiteral("模板"));   // 20261015 ZJH 交回方案名
    CHECK(vec[0].value.toInt() == 64);                 // 20261015 ZJH 按草稿名抄到了
    CHECK((vec[0].nFlags & exposeflag::kValid) != 0);
    REQUIRE(findExposedValue(vec, QStringLiteral("模板"), QStringLiteral("width")) != nullptr);   // 20261015 ZJH 页面按方案名认得出
}
