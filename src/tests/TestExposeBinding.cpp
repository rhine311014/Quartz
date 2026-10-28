// 20261019 ZJH Q14c-T1：操作员画面控件连开放项的纯逻辑（设计 docs/superpowers/specs/2026-10-19-quartz-q14c-expose-widgets-design.md R1–R12）。
// 下拉的项与过滤、按名字找、参数值与缺省、显示文字、组合框值清单、灯、参数控件的状态与只读原因。算子用本文件的假算子，不加载插件
#include <doctest/doctest.h>
#include "ExposeBinding.h"   // 被测
#include "Solution.h"
#include "SolutionInterface.h"
#include "ToolRegistry.h"
#include "abi/ITool.h"

#include <QJsonArray>
#include <QMetaType>

#include <cmath>    // 20261019 ZJH Q14f 评审：std::nan
#include <limits>   // 20261019 ZJH Q14f 评审：无穷
#include <memory>
#include <string>   // 20261019 ZJH Q14f 评审：INFO 里的字

using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::ui;

namespace {

// 20261019 ZJH 假算子：布尔、整数（带范围与单位）、小数（带范围与小数位）、整数选项、文字；输出布尔 / 整数 / 小数 / 文字
class BindSpyTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("BindSpy"); }
    QString displayName() const override { return QStringLiteral("连接侦察"); }
    QString category() const override { return QStringLiteral("测试"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = [] {
            const auto spec = [](const char* szKey, ParamType eType, const QVariant& def) {   // 20261019 ZJH 造一条规格
                ParamSpec p;
                p.strKey = QString::fromLatin1(szKey);
                p.strLabel = p.strKey;
                p.type = eType;
                p.varDefault = def;
                return p;
            };
            ParamSpec count = spec("count", ParamType::Int, 5);   // 20261019 ZJH 整数 0–100、单位 ms
            count.varMin = 0;
            count.varMax = 100;
            count.strSuffix = QStringLiteral("ms");
            ParamSpec gain = spec("gain", ParamType::Double, 1.0);   // 20261019 ZJH 小数 0.5–2、3 位
            gain.varMin = 0.5;
            gain.varMax = 2.0;
            gain.nDecimals = 4;   // 20261019 ZJH 评审 B-G9：与「没规格回落 3 位」分得开
            ParamSpec mode = spec("mode", ParamType::Enum, 1);   // 20261019 ZJH 整数选项
            mode.lstEnumText = {QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三")};
            mode.lstEnumValue = {QVariant(1), QVariant(2)};   // 20261019 ZJH 故意少一个：文字表长，取较短的
            ParamSpec free = spec("free", ParamType::Int, 7);   // 20261019 ZJH 整数、没写范围
            ParamSpec ratio = spec("ratio", ParamType::Double, 0.5);   // 20261019 ZJH 小数、没写范围（评审 B-G9：±1e9）
            ParamSpec nodef = spec("nodef", ParamType::Int, QVariant());   // 20261019 ZJH 整数、没有缺省（评审 A-2：没有值不可改）
            ParamSpec half = spec("half", ParamType::Int, 3);   // 20261019 ZJH Q14f 评审 B-E06：只写了下限
            half.varMin = 0;
            ParamSpec shape = spec("shape", ParamType::Enum, QStringLiteral("circle"));   // 20261019 ZJH Q14f 评审 A-M1：值是文字的选项（对外是 STRING）
            shape.lstEnumText = {QStringLiteral("圆"), QStringLiteral("方")};
            shape.lstEnumValue = {QVariant(QStringLiteral("circle")), QVariant(QStringLiteral("square"))};
            return QVector<ParamSpec>{spec("flag", ParamType::Bool, false), count, gain, mode, spec("name", ParamType::Text, QStringLiteral("abc")), free, ratio, nodef, shape, half};
        }();
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override {
        const auto field = [](const char* szName, int nType) {   // 20261019 ZJH 造一个输出字段
            FieldDesc f;
            f.strName = QString::fromLatin1(szName);
            f.nType = nType;
            return f;
        };
        return {field("ok", QMetaType::Bool), field("n", QMetaType::Int), field("score", QMetaType::Double), field("text", QMetaType::QString)};
    }
    bool applyParams(const ParamSet&, QString*) override { return true; }
    ToolStatus run(ToolContext&) override { return ToolStatus::Ok; }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

// 20261019 ZJH 注册表（按进程只建一次）
ToolRegistry& bindRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        QString strErr;
        s_registry.registerTool(QStringLiteral("BindSpy"), [] { return std::unique_ptr<ITool>(new BindSpyTool); }, &strErr);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261019 ZJH 一项开放
ExposeItem item(ExposeKind eKind, const char* szRef, const QString& strName, ExposeType eType, int nSlot) {
    ExposeItem it;
    it.eKind = eKind;
    it.strRef = QString::fromLatin1(szRef);
    it.strName = strName;
    it.eType = eType;
    it.nSlot = nSlot;
    return it;
}

// 20261019 ZJH 方案：甲（本机，节点「测」开放全部）、乙（从机，节点「测」开放一个参数）
Solution bindSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("连接"));
    StationDef a;
    a.strName = QStringLiteral("甲");
    FlowNode na;
    na.strName = QStringLiteral("测");
    na.strType = QStringLiteral("BindSpy");
    na.params.set(QStringLiteral("count"), 42);   // 20261019 ZJH 写过的
    writeNodeExposes(na, {item(ExposeKind::Param, "count", QStringLiteral("计数"), ExposeType::DInt, 0),
                          item(ExposeKind::Param, "gain", QStringLiteral("增益"), ExposeType::Real, 0),
                          item(ExposeKind::Param, "flag", QStringLiteral("开关"), ExposeType::Bool, 0),
                          item(ExposeKind::Param, "mode", QStringLiteral("模式"), ExposeType::DInt, 1),
                          item(ExposeKind::Param, "name", QStringLiteral("名字"), ExposeType::String, 0),
                          item(ExposeKind::Param, "free", QStringLiteral("短整"), ExposeType::Int, 0),
                          item(ExposeKind::Result, "ok", QStringLiteral("合格"), ExposeType::Bool, 0),
                          item(ExposeKind::Result, "score", QStringLiteral("分数"), ExposeType::Real, 0),
                          item(ExposeKind::Result, "text", QStringLiteral("说明"), ExposeType::String, 0),
                          item(ExposeKind::Param, "ratio", QStringLiteral("比例"), ExposeType::Real, 1),
                          item(ExposeKind::Param, "nodef", QStringLiteral("无缺省"), ExposeType::DInt, 2)});
    a.flow.nodes.push_back(na);
    sol.stations.push_back(a);
    StationDef b;
    b.strName = QStringLiteral("乙");
    b.strExecutor = QStringLiteral("slave:从机A");
    FlowNode nb;
    nb.strName = QStringLiteral("测");
    nb.strType = QStringLiteral("BindSpy");
    writeNodeExposes(nb, {item(ExposeKind::Param, "gain", QStringLiteral("远增益"), ExposeType::Real, 1),
                          item(ExposeKind::Result, "ok", QStringLiteral("远合格"), ExposeType::Bool, 1)});   // 20261019 ZJH 评审 B-D7：从机工位的结果
    b.flow.nodes.push_back(nb);
    sol.stations.push_back(b);
    return sol;
}

// 20261019 ZJH 按名字取下拉项
UiExposeEntry entryNamed(const QVector<UiExposeEntry>& vec, const QString& strName) {
    for (const UiExposeEntry& e : vec) {
        if (e.strName == strName) return e;
    }
    FAIL("no entry " << strName.toStdString());
    return UiExposeEntry();
}

}   // namespace

TEST_CASE("Q14f expose binding: slider, radio group and text box filter params; slider needs a spec range; radio uses the combo list; text box decimals; previews") {
    const Solution sol = bindSolution();
    const QVector<UiExposeEntry> vec = uiExposeEntriesOf(sol, bindRegistry());
    CHECK(exposeFitsKind(QStringLiteral("paramSlider"), entryNamed(vec, QStringLiteral("计数"))));
    CHECK(exposeFitsKind(QStringLiteral("paramSlider"), entryNamed(vec, QStringLiteral("增益"))));
    CHECK_FALSE(exposeFitsKind(QStringLiteral("paramSlider"), entryNamed(vec, QStringLiteral("模式"))));   // 20261019 ZJH 选项型：用组合框 / 单选组
    CHECK_FALSE(exposeFitsKind(QStringLiteral("paramSlider"), entryNamed(vec, QStringLiteral("名字"))));   // 20261019 ZJH 文字
    CHECK_FALSE(exposeFitsKind(QStringLiteral("paramSlider"), entryNamed(vec, QStringLiteral("分数"))));   // 20261019 ZJH 结果
    CHECK(exposeFitsKind(QStringLiteral("paramRadio"), entryNamed(vec, QStringLiteral("模式"))));
    CHECK(exposeFitsKind(QStringLiteral("paramRadio"), entryNamed(vec, QStringLiteral("名字"))));
    CHECK_FALSE(exposeFitsKind(QStringLiteral("paramRadio"), entryNamed(vec, QStringLiteral("开关"))));   // 20261019 ZJH 布尔：用复选框
    CHECK(exposeFitsKind(QStringLiteral("paramText"), entryNamed(vec, QStringLiteral("名字"))));
    CHECK(exposeFitsKind(QStringLiteral("paramText"), entryNamed(vec, QStringLiteral("计数"))));
    CHECK_FALSE(exposeFitsKind(QStringLiteral("paramText"), entryNamed(vec, QStringLiteral("模式"))));   // 20261019 ZJH 选项型打不出选项
    CHECK_FALSE(exposeFitsKind(QStringLiteral("paramText"), entryNamed(vec, QStringLiteral("开关"))));
    CHECK_FALSE(exposeFitsKind(QStringLiteral("paramText"), entryNamed(vec, QStringLiteral("说明"))));   // 20261019 ZJH 结果
    const auto stateOf = [&sol](const char* szKind, const char* szName, const QVariantMap& mapProps) {   // 20261019 ZJH 算一个状态
        const ExposeBinding b = exposeBindingOf(sol, bindRegistry(), QString::fromUtf8(szName));
        return exposeParamStateOf(QString::fromLatin1(szKind), mapProps, b, exposeParamValue(sol, b), true, QString());
    };
    ExposeWidgetState s = stateOf("paramSlider", "计数", {});
    CHECK(s.bEditable);
    CHECK(s.dMin == 0.0);
    CHECK(s.dMax == 100.0);
    CHECK(s.nDecimals == 0);
    CHECK(s.value.toInt() == 42);
    s = stateOf("paramSlider", "短整", {});   // 20261019 ZJH 规格没写上下限
    CHECK(s.bBound);
    CHECK_FALSE(s.bEditable);
    CHECK(s.strTip == QStringLiteral("「短整」的规格没有上下限：滑动条要量程（用数字调整框）"));
    s = stateOf("paramSpin", "短整", {});   // 20261019 ZJH 调整框照样能改（±范围）
    CHECK(s.bEditable);
    s = stateOf("paramRadio", "模式", {});
    CHECK(s.bEditable);
    CHECK(s.vecItems.size() == 2);
    s = stateOf("paramRadio", "名字", {});   // 20261019 ZJH 文字参数没有选项、也没填值清单
    CHECK_FALSE(s.bEditable);
    CHECK(s.strTip.contains(QStringLiteral("值清单")));
    s = stateOf("paramRadio", "名字", {{QStringLiteral("items"), QStringLiteral("a=甲;b=乙")}});   // 20261019 ZJH 自定义值清单优先
    CHECK(s.bEditable);
    CHECK(s.vecItems.size() == 2);
    s = stateOf("paramText", "增益", {{QStringLiteral("decimals"), 2}});
    CHECK(s.bEditable);
    CHECK(s.nDecimals == 2);
    s = stateOf("paramText", "计数", {{QStringLiteral("decimals"), 3}});
    CHECK(s.nDecimals == -1);   // 20261019 ZJH 整数参数原样显示（评审 A-M3：-1 = 不按小数位）
    CHECK(stateOf("paramText", "名字", {}).nDecimals == -1);   // 20261019 ZJH 文字原样
    CHECK(exposePreviewState(QStringLiteral("paramSlider"), {{QStringLiteral("expose"), QStringLiteral("计数")}}).value.toInt() == 50);
    CHECK(exposePreviewState(QStringLiteral("paramRadio"), {{QStringLiteral("expose"), QStringLiteral("模式")}}).vecItems.size() == 1);
    // 20261019 ZJH 评审 B-D5：单选组预览按自定义值清单（设计时看得出几行）；组合框照旧一项
    const ExposeWidgetState sPrev = exposePreviewState(QStringLiteral("paramRadio"), {{QStringLiteral("expose"), QStringLiteral("模式")}, {QStringLiteral("items"), QStringLiteral("1=甲;2=乙;3=丙")}});
    REQUIRE(sPrev.vecItems.size() == 3);   // 20261019 ZJH 先判长度再取（Q14f 变异 E10：越界断言弹框会挂住）
    CHECK(sPrev.vecItems.at(2).strText == QStringLiteral("丙"));
    CHECK(exposePreviewState(QStringLiteral("paramCombo"), {{QStringLiteral("expose"), QStringLiteral("模式")}, {QStringLiteral("items"), QStringLiteral("1=甲;2=乙")}}).vecItems.size() == 1);
    CHECK(exposePreviewState(QStringLiteral("paramText"), {{QStringLiteral("expose"), QStringLiteral("名字")}}).value.toString() == QStringLiteral("〈名字〉"));
}

TEST_CASE("Q14f review expose binding: text box input is converted strictly (not a number, not an integer, nan, inf, type range) while spec ranges are left to the write") {
    const Solution sol = bindSolution();
    const auto conv = [&sol](const char* szName, const char* szText, QString* pWhy) {   // 20261019 ZJH 一项开放 + 打的字 → 值
        pWhy->clear();
        return exposeValueFromText(exposeBindingOf(sol, bindRegistry(), QString::fromUtf8(szName)), QString::fromUtf8(szText), pWhy);
    };
    QString strWhy;
    QVariant v = conv("计数", " 70 ", &strWhy);
    CHECK(v.typeId() == QMetaType::Int);
    CHECK(v.toInt() == 70);   // 20261019 ZJH 去空白
    CHECK(conv("计数", "1e2", &strWhy).toInt() == 100);   // 20261019 ZJH 科学记数是整数也收
    CHECK(conv("计数", "150", &strWhy).toInt() == 150);   // 20261019 ZJH 规格范围外不拒：写的时候钳并说改正
    CHECK_FALSE(conv("计数", "3.7", &strWhy).isValid());
    CHECK(strWhy == QStringLiteral("「3.7」不是整数"));
    CHECK_FALSE(conv("计数", "abc", &strWhy).isValid());
    CHECK(strWhy == QStringLiteral("「abc」不是数"));
    CHECK_FALSE(conv("计数", "", &strWhy).isValid());
    CHECK_FALSE(strWhy.isEmpty());
    for (const char* sz : {"nan", "inf", "-inf", "infinity"}) {   // 20261019 ZJH 评审 A-I1：Qt 认这几个、但不是有限数
        INFO(std::string(sz));
        CHECK_FALSE(conv("计数", sz, &strWhy).isValid());
        CHECK_FALSE(conv("增益", sz, &strWhy).isValid());
        CHECK(strWhy.endsWith(QStringLiteral("不是数")));
    }
    v = conv("增益", "1.25", &strWhy);
    CHECK(v.typeId() == QMetaType::Double);
    CHECK(v.toDouble() == 1.25);
    // 20261019 ZJH 评审 B-D2：没写范围的 16 位整数按 ±32767（同调整框）；小数按 ±10 亿
    CHECK(conv("短整", "-32768", &strWhy).toInt() == -32768);
    CHECK_FALSE(conv("短整", "70000", &strWhy).isValid());
    CHECK(strWhy.contains(QStringLiteral("超出范围")));
    CHECK(strWhy.contains(QStringLiteral("32767")));
    CHECK(conv("比例", "1e8", &strWhy).toDouble() == 1e8);
    CHECK_FALSE(conv("比例", "2e9", &strWhy).isValid());
    CHECK(conv("名字", "  x y ", &strWhy).toString() == QStringLiteral("  x y "));   // 20261019 ZJH 文字原样（不去空白）
    CHECK_FALSE(conv("模式", "1", &strWhy).isValid());   // 20261019 ZJH 选项：文本框不连（防御）
    CHECK_FALSE(strWhy.isEmpty());
    // 20261019 ZJH 评审 A-I1：调整框那条路也不放 nan / inf
    const ExposeBinding bCount = exposeBindingOf(sol, bindRegistry(), QStringLiteral("计数"));
    const ExposeBinding bGain = exposeBindingOf(sol, bindRegistry(), QStringLiteral("增益"));
    CHECK_FALSE(exposeWriteValue(bCount, QVariant(std::nan(""))).isValid());
    CHECK_FALSE(exposeWriteValue(bCount, QVariant(QStringLiteral("nan"))).isValid());
    CHECK_FALSE(exposeWriteValue(bGain, QVariant(std::numeric_limits<double>::infinity())).isValid());
    CHECK_FALSE(exposeWriteValue(bGain, QVariant(QStringLiteral("nan"))).isValid());
    CHECK(exposeWriteValue(bGain, QVariant(1.5)).toDouble() == 1.5);
}

TEST_CASE("Q14f review expose binding: a choice param whose values are text is not offered to the text box; the slider keeps the spec range while the spin box widens") {
    Solution sol = bindSolution();
    StationDef c;   // 20261019 ZJH 丙：开放一个值是文字的选项（对外是 STRING）
    c.strName = QStringLiteral("丙");
    FlowNode nc;
    nc.strName = QStringLiteral("形");
    nc.strType = QStringLiteral("BindSpy");
    writeNodeExposes(nc, {item(ExposeKind::Param, "shape", QStringLiteral("形状"), ExposeType::String, 0),
                          item(ExposeKind::Param, "half", QStringLiteral("半边"), ExposeType::DInt, 0)});
    c.flow.nodes.push_back(nc);
    sol.stations.push_back(c);
    const UiExposeEntry e = entryNamed(uiExposeEntriesOf(sol, bindRegistry()), QStringLiteral("形状"));
    CHECK(e.bChoiceSpec);
    CHECK(e.eType == ExposeType::String);
    CHECK_FALSE(exposeFitsKind(QStringLiteral("paramText"), e));   // 20261019 ZJH 评审 A-M1：打显示名会被参数拒
    CHECK(exposeFitsKind(QStringLiteral("paramRadio"), e));
    CHECK(exposeFitsKind(QStringLiteral("paramCombo"), e));
    CHECK(exposeEntryOf(exposeBindingOf(sol, bindRegistry(), QStringLiteral("形状"))).bChoiceSpec);   // 20261019 ZJH 运行时同一个判据
    // 20261019 ZJH 评审 B-D3：方案值 150 超出规格 0–100——滑动条量程照规格、调整框撑开照原样显示
    sol.stations[0].flow.nodes[0].params.set(QStringLiteral("count"), 150);
    const ExposeBinding b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("计数"));
    const ExposeWidgetState sSlider = exposeParamStateOf(QStringLiteral("paramSlider"), {}, b, exposeParamValue(sol, b), true, QString());
    CHECK(sSlider.dMax == 100.0);
    CHECK(sSlider.value.toInt() == 150);
    const ExposeWidgetState sSpin = exposeParamStateOf(QStringLiteral("paramSpin"), {}, b, exposeParamValue(sol, b), true, QString());
    CHECK(sSpin.dMax == 150.0);
    // 20261019 ZJH 评审 B-E06：规格只写了下限——滑动条也要量程（两头都要有）
    const ExposeBinding bHalf = exposeBindingOf(sol, bindRegistry(), QStringLiteral("半边"));
    const ExposeWidgetState sHalf = exposeParamStateOf(QStringLiteral("paramSlider"), {}, bHalf, exposeParamValue(sol, bHalf), true, QString());
    CHECK(sHalf.bBound);
    CHECK_FALSE(sHalf.bEditable);
    CHECK(sHalf.strTip.contains(QStringLiteral("滑动条要量程")));
    // 20261019 ZJH 评审 B-E05：文本框的小数位 0–8（属性 9 钳成 8）
    const ExposeBinding bGain = exposeBindingOf(sol, bindRegistry(), QStringLiteral("增益"));
    CHECK(exposeParamStateOf(QStringLiteral("paramText"), {{QStringLiteral("decimals"), 8}}, bGain, exposeParamValue(sol, bGain), true, QString()).nDecimals == 8);
    CHECK(exposeParamStateOf(QStringLiteral("paramText"), {{QStringLiteral("decimals"), 9}}, bGain, exposeParamValue(sol, bGain), true, QString()).nDecimals == 8);
}

TEST_CASE("Q14e expose binding: tables take any expose, function plots take numeric results only") {
    UiExposeEntry e;
    e.eKind = ExposeKind::Result;
    e.eType = ExposeType::String;
    CHECK(exposeFitsKind(QStringLiteral("table"), e));
    CHECK_FALSE(exposeFitsKind(QStringLiteral("functionPlot"), e));   // 20261019 ZJH 文字结果画不了
    e.eType = ExposeType::Bool;
    CHECK(exposeFitsKind(QStringLiteral("functionPlot"), e));   // 20261019 ZJH 布尔结果画成 0 / 1
    e.eType = ExposeType::Real;
    CHECK(exposeFitsKind(QStringLiteral("functionPlot"), e));
    e.eKind = ExposeKind::Param;
    CHECK_FALSE(exposeFitsKind(QStringLiteral("functionPlot"), e));   // 20261019 ZJH 参数的值不随件变
    CHECK(exposeFitsKind(QStringLiteral("table"), e));
}

TEST_CASE("Q14c expose binding: entries list every expose with kind, type and whether the param spec is a number; widget kinds filter them") {
    const Solution sol = bindSolution();
    const QVector<UiExposeEntry> vec = uiExposeEntriesOf(sol, bindRegistry());
    REQUIRE(vec.size() == 11);   // 20261019 ZJH 甲的 11 项；乙在从机上，不列（评审 B-G8：参数改了不下发、结果到不了本机）
    CHECK(vec[0].strName == QStringLiteral("计数"));   // 20261019 ZJH 工位顺序 × 节点 × 项
    for (const UiExposeEntry& e : vec) CHECK(e.strStation == QStringLiteral("甲"));
    const UiExposeEntry count = entryNamed(vec, QStringLiteral("计数"));
    CHECK(count.eKind == ExposeKind::Param);
    CHECK(count.eType == ExposeType::DInt);
    CHECK(count.strStation == QStringLiteral("甲"));
    CHECK(count.strNode == QStringLiteral("测"));
    CHECK(count.bNumberSpec);
    CHECK(entryNamed(vec, QStringLiteral("增益")).bNumberSpec);
    CHECK_FALSE(entryNamed(vec, QStringLiteral("模式")).bNumberSpec);   // 20261019 ZJH 选项型
    CHECK_FALSE(entryNamed(vec, QStringLiteral("开关")).bNumberSpec);
    CHECK_FALSE(entryNamed(vec, QStringLiteral("合格")).bNumberSpec);   // 20261019 ZJH 结果不取规格
    CHECK(uiExposeEntryText(count) == QStringLiteral("计数 — 甲 · 参数 DINT"));
    CHECK(uiExposeEntryText(entryNamed(vec, QStringLiteral("合格"))) == QStringLiteral("合格 — 甲 · 结果 BOOL"));

    // 20261019 ZJH 过滤矩阵：种类 × 项 → 能不能连
    struct Row { const char* szName; bool bSpin, bCheck, bCombo, bLabel, bLight; };
    const Row rows[] = {
        {"计数", true, false, true, true, true},     // 20261019 ZJH 数字参数
        {"增益", true, false, true, true, true},     // 20261019 ZJH 小数参数
        {"短整", true, false, true, true, true},     // 20261019 ZJH INT 参数
        {"模式", false, false, true, true, true},    // 20261019 ZJH 选项型 DINT：只有组合框
        {"开关", false, true, false, true, true},    // 20261019 ZJH BOOL 参数：复选框
        {"名字", false, false, true, true, false},   // 20261019 ZJH STRING 参数：组合框（自定义清单）、灯不连
        {"合格", false, false, false, true, true},   // 20261019 ZJH 结果：只能看
        {"分数", false, false, false, true, true},
        {"说明", false, false, false, true, false},
    };
    for (const Row& r : rows) {
        const UiExposeEntry e = entryNamed(vec, QString::fromUtf8(r.szName));
        INFO(std::string(r.szName));
        CHECK(exposeFitsKind(QStringLiteral("paramSpin"), e) == r.bSpin);
        CHECK(exposeFitsKind(QStringLiteral("paramCheck"), e) == r.bCheck);
        CHECK(exposeFitsKind(QStringLiteral("paramCombo"), e) == r.bCombo);
        CHECK(exposeFitsKind(QStringLiteral("label"), e) == r.bLabel);
        CHECK(exposeFitsKind(QStringLiteral("indicator"), e) == r.bLight);
        CHECK_FALSE(exposeFitsKind(QStringLiteral("numeric"), e));   // 20261019 ZJH 别的种类不连
    }
}

TEST_CASE("Q14c expose binding: names match case-insensitively after trimming; empty, missing, slave, missing spec and locked are named") {
    Solution sol = bindSolution();
    ExposeBinding b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("  计数 "));
    CHECK(b.bFound);
    CHECK(b.strName == QStringLiteral("计数"));
    CHECK(b.item.strRef == QStringLiteral("count"));
    CHECK(b.bHasSpec);
    CHECK(b.spec.strKey == QStringLiteral("count"));
    CHECK(b.strBlock.isEmpty());

    // 20261019 ZJH 不分大小写：给一个拉丁名字
    writeNodeExposes(sol.stations[0].flow.nodes[0], {item(ExposeKind::Param, "gain", QStringLiteral("Gain"), ExposeType::Real, 0)});
    b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("gAIN"));
    CHECK(b.bFound);
    CHECK(b.item.strName == QStringLiteral("Gain"));
    CHECK(b.strName == QStringLiteral("gAIN"));   // 20261019 ZJH 填的原样留着
    CHECK(exposeParamStateOf(QStringLiteral("paramSpin"), QVariantMap(), b, 1.0, true, QString()).strText == QStringLiteral("Gain"));   // 20261019 ZJH 评审 B-G9：找到了用方案里的写法

    sol = bindSolution();
    b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("   "));
    CHECK_FALSE(b.bFound);
    CHECK(b.strBlock == QStringLiteral("没有连开放项：在属性「开放项」里选"));
    b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("没这个"));
    CHECK_FALSE(b.bFound);
    CHECK(b.strBlock == QStringLiteral("找不到开放项「没这个」"));

    b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("远增益"));   // 20261019 ZJH 从机
    CHECK(b.bFound);
    CHECK(b.bHasSpec);
    CHECK(b.strBlock == QStringLiteral("「远增益」在从机工位「乙」上：这里改的不会下发到从机——请到从机上改"));

    b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("远合格"));   // 20261019 ZJH 评审 B-D7：从机工位的结果到不了本机
    CHECK(b.bFound);
    CHECK(b.strBlock == QStringLiteral("「远合格」在从机工位「乙」上：开放结果到不了本机，请在从机上看"));
    b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("合格"));   // 20261019 ZJH 结果：不取规格、不填原因
    CHECK(b.bFound);
    CHECK_FALSE(b.bHasSpec);
    CHECK(b.strBlock.isEmpty());

    sol.stations[0].flow.nodes[0].strType = QStringLiteral("NoSuchTool");   // 20261019 ZJH 类型认不得：没有规格
    b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("计数"));
    CHECK_FALSE(b.bHasSpec);
    CHECK(b.strBlock == QStringLiteral("找不到参数「count」的规格（节点类型 NoSuchTool）"));

    sol = bindSolution();
    sol.stations[0].flow.nodes[0].extra.insert(QLatin1String(kLockedParamsKey), QJsonArray{QStringLiteral("count")});   // 20261019 ZJH 锁一个键
    b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("计数"));
    CHECK(b.strBlock == QStringLiteral("参数「count」已锁定"));
    CHECK(exposeBindingOf(sol, bindRegistry(), QStringLiteral("增益")).strBlock.isEmpty());   // 20261019 ZJH 别的键不锁

    const UiExposeEntry e = exposeEntryOf(exposeBindingOf(sol, bindRegistry(), QStringLiteral("增益")));   // 20261019 ZJH 反推的下拉项与列表同一个判据
    CHECK(e.strName == QStringLiteral("增益"));
    CHECK(e.eType == ExposeType::Real);
    CHECK(e.strStation == QStringLiteral("甲"));
    CHECK(e.bNumberSpec);
}

TEST_CASE("Q14c expose binding: param value falls back to the spec default; display text by type, decimals, unit and choice text") {
    Solution sol = bindSolution();
    const ToolRegistry& reg = bindRegistry();
    CHECK(exposeParamValue(sol, exposeBindingOf(sol, reg, QStringLiteral("计数"))).toInt() == 42);   // 20261019 ZJH 写过的
    CHECK(exposeParamValue(sol, exposeBindingOf(sol, reg, QStringLiteral("增益"))).toDouble() == 1.0);   // 20261019 ZJH 规格缺省
    CHECK_FALSE(exposeParamValue(sol, exposeBindingOf(sol, reg, QStringLiteral("合格"))).isValid());    // 20261019 ZJH 结果：没有方案值
    CHECK_FALSE(exposeParamValue(sol, exposeBindingOf(sol, reg, QStringLiteral("没这个"))).isValid());

    CHECK(exposeDisplayText(QVariant(), ExposeType::Real, 3, QString()) == QStringLiteral("—"));
    CHECK(exposeDisplayText(true, ExposeType::Bool, 3, QStringLiteral("ms")) == QStringLiteral("是"));   // 20261019 ZJH 布尔不接单位
    CHECK(exposeDisplayText(false, ExposeType::Bool, 3, QString()) == QStringLiteral("否"));
    CHECK(exposeDisplayText(0.1f, ExposeType::Real, 3, QString()) == QStringLiteral("0.100"));   // 20261019 ZJH float 尾数不露
    CHECK(exposeDisplayText(1.23456, ExposeType::Real, 0, QString()) == QStringLiteral("1"));
    CHECK(exposeDisplayText(1.5, ExposeType::Real, 12, QString()) == QStringLiteral("1.50000000"));   // 20261019 ZJH 小数位钳到 8
    CHECK(exposeDisplayText(-3, ExposeType::DInt, 3, QStringLiteral("ms")) == QStringLiteral("-3 ms"));
    CHECK(exposeDisplayText(7, ExposeType::Int, 3, QString()) == QStringLiteral("7"));
    CHECK(exposeDisplayText(QStringLiteral("好"), ExposeType::String, 3, QString()) == QStringLiteral("好"));

    CHECK(exposeParamText(exposeBindingOf(sol, reg, QStringLiteral("计数")), 42, -1) == QStringLiteral("42 ms"));   // 20261019 ZJH 规格单位
    CHECK(exposeParamText(exposeBindingOf(sol, reg, QStringLiteral("增益")), 1.0, -1) == QStringLiteral("1.0000"));  // 20261019 ZJH 规格小数位
    {   // 20261019 ZJH 评审 B-G9：没有规格时小数回落 3 位
        Solution solNoSpec = bindSolution();
        solNoSpec.stations[0].flow.nodes[0].strType = QStringLiteral("NoSuchTool");
        CHECK(exposeParamText(exposeBindingOf(solNoSpec, reg, QStringLiteral("增益")), 1.5, -1) == QStringLiteral("1.500"));
    }
    CHECK(exposeParamText(exposeBindingOf(sol, reg, QStringLiteral("增益")), 1.0, 1) == QStringLiteral("1.0"));     // 20261019 ZJH 控件给的优先
    CHECK(exposeParamText(exposeBindingOf(sol, reg, QStringLiteral("模式")), 2, -1) == QStringLiteral("二"));       // 20261019 ZJH 选项文字
    CHECK(exposeParamText(exposeBindingOf(sol, reg, QStringLiteral("模式")), 9, -1) == QStringLiteral("9"));        // 20261019 ZJH 不在表里原样
    CHECK(exposeParamText(exposeBindingOf(sol, reg, QStringLiteral("开关")), true, -1) == QStringLiteral("是"));
    CHECK(exposeParamText(exposeBindingOf(sol, reg, QStringLiteral("计数")), QVariant(), -1) == QStringLiteral("—"));
}

TEST_CASE("Q14c expose binding: combo items - the custom list wins, coerced to the param type, bad and duplicate entries skipped; else the choice table") {
    const Solution sol = bindSolution();
    const ToolRegistry& reg = bindRegistry();
    const ExposeBinding mode = exposeBindingOf(sol, reg, QStringLiteral("模式"));
    QVector<ExposeChoice> vec = exposeComboItems(QString(), mode);   // 20261019 ZJH 选项表：两张取较短的
    REQUIRE(vec.size() == 2);
    CHECK(vec[0] == ExposeChoice{QVariant(1), QStringLiteral("一")});
    CHECK(vec[1] == ExposeChoice{QVariant(2), QStringLiteral("二")});
    vec = exposeComboItems(QStringLiteral("2=第二；9=不在表里; 1 ; 2=重复\n"), mode);   // 20261019 ZJH 自定义：全角分号、只写值、不在表里、重复
    REQUIRE(vec.size() == 2);
    CHECK(vec[0] == ExposeChoice{QVariant(2), QStringLiteral("第二")});
    CHECK(vec[1] == ExposeChoice{QVariant(1), QStringLiteral("1")});

    const ExposeBinding count = exposeBindingOf(sol, reg, QStringLiteral("计数"));
    CHECK(exposeComboItems(QString(), count).isEmpty());   // 20261019 ZJH 整数参数没有选项表
    vec = exposeComboItems(QStringLiteral("10=慢=档;x=坏;20"), count);   // 20261019 ZJH 显示里还有等号；换不成整数的跳过
    REQUIRE(vec.size() == 2);
    CHECK(vec[0] == ExposeChoice{QVariant(10), QStringLiteral("慢=档")});
    CHECK(vec[1].value.typeId() == QMetaType::Int);
    CHECK(vec[1].strText == QStringLiteral("20"));
    vec = exposeComboItems(QStringLiteral("a=甲;b"), exposeBindingOf(sol, reg, QStringLiteral("名字")));   // 20261019 ZJH 文字参数
    REQUIRE(vec.size() == 2);
    CHECK(vec[1] == ExposeChoice{QVariant(QStringLiteral("b")), QStringLiteral("b")});
    CHECK(exposeComboItems(QStringLiteral("1=一"), exposeBindingOf(sol, reg, QStringLiteral("合格"))).isEmpty());   // 20261019 ZJH 结果没有规格

    ParamSpec spec;
    spec.type = ParamType::Double;
    CHECK(exposeCoerce(QStringLiteral(" 1.5 "), spec).toDouble() == 1.5);
    CHECK_FALSE(exposeCoerce(QStringLiteral("1,5"), spec).isValid());
    spec.type = ParamType::Bool;
    CHECK(exposeCoerce(QStringLiteral("TRUE"), spec) == QVariant(true));
    CHECK(exposeCoerce(QStringLiteral("0"), spec) == QVariant(false));
    CHECK_FALSE(exposeCoerce(QStringLiteral("是"), spec).isValid());
    spec.type = ParamType::Folder;
    CHECK(exposeCoerce(QStringLiteral(" d:/x "), spec) == QVariant(QStringLiteral("d:/x")));
    spec.type = ParamType::Roi;
    CHECK_FALSE(exposeCoerce(QStringLiteral("1"), spec).isValid());
}

TEST_CASE("Q14c expose binding: the light, and result lookup by node and key, usable only when valid") {
    CHECK(exposeLightOf(QVariant()) == ExposeLight::None);
    CHECK(exposeLightOf(true) == ExposeLight::Ok);
    CHECK(exposeLightOf(false) == ExposeLight::Ng);
    CHECK(exposeLightOf(3) == ExposeLight::Ok);
    CHECK(exposeLightOf(0) == ExposeLight::Ng);
    CHECK(exposeLightOf(-0.5f) == ExposeLight::Ok);
    CHECK(exposeLightOf(0.0) == ExposeLight::Ng);
    CHECK(exposeLightOf(QStringLiteral("1")) == ExposeLight::None);   // 20261019 ZJH 文字判不了

    const Solution sol = bindSolution();
    const ExposeBinding b = exposeBindingOf(sol, bindRegistry(), QStringLiteral("分数"));
    ExposedValue other;
    other.strNode = QStringLiteral("测");
    other.strRef = QStringLiteral("ok");
    ExposedValue mine;
    mine.strName = QStringLiteral("旧名字");   // 20261019 ZJH 改名前抄的：按节点 + 键照样认
    mine.strNode = QStringLiteral("测");
    mine.strRef = QStringLiteral("score");
    mine.value = 0.5f;
    const QVector<ExposedValue> vec{other, mine};
    const ExposedValue* p = exposedValueOf(vec, b);
    REQUIRE(p != nullptr);
    CHECK(p == &vec[1]);
    CHECK(exposedValueOf(vec, exposeBindingOf(sol, bindRegistry(), QStringLiteral("没这个"))) == nullptr);
    CHECK(exposedValueOf({other}, b) == nullptr);
    ExposedValue elsewhere = mine;   // 20261019 ZJH 评审 B-G9：同一个键、别的节点——不是它（按节点 + 键认）
    elsewhere.strNode = QStringLiteral("别处");
    CHECK(exposedValueOf({elsewhere}, b) == nullptr);

    mine.nFlags = exposeflag::kComputed;   // 20261019 ZJH 算了但没置有效（节点没跑成）
    CHECK_FALSE(exposedValueUsable(mine));
    mine.nFlags = exposeflag::kValid | exposeflag::kComputed;
    CHECK(exposedValueUsable(mine));
    mine.value = QVariant();   // 20261019 ZJH 有效标志但值空（防御）
    CHECK_FALSE(exposedValueUsable(mine));
}

TEST_CASE("Q14c expose binding: param widget state - range, decimals, unit, items, read-only reasons in order, exact tips") {
    Solution sol = bindSolution();
    const ToolRegistry& reg = bindRegistry();
    const QString strCtl = QStringLiteral("产线由 PLC 控制：接管后才能在本机操作");
    const QVariantMap noProps;

    ExposeBinding b = exposeBindingOf(sol, reg, QStringLiteral("计数"));
    ExposeWidgetState s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, b, 42, true, QString());
    CHECK(s.bBound);
    CHECK(s.bEditable);
    CHECK(s.value.toInt() == 42);
    CHECK(s.dMin == 0.0);
    CHECK(s.dMax == 100.0);
    CHECK(s.nDecimals == 0);   // 20261019 ZJH 整数参数不管属性
    CHECK(s.strSuffix == QStringLiteral(" ms"));
    CHECK(s.strTip == QStringLiteral("开放参数「计数」（甲 · 测）：改了记审计、下一件起生效"));
    CHECK(s.strText == QStringLiteral("计数"));   // 20261019 ZJH 文字空 = 开放项名

    s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, b, 42, false, strCtl);   // 20261019 ZJH 受控没接管
    CHECK(s.bBound);
    CHECK_FALSE(s.bEditable);
    CHECK(s.strTip == strCtl);
    CHECK(exposeParamStateOf(QStringLiteral("paramSpin"), noProps, b, 42, false, QString()).strTip == QStringLiteral("产线受控：接管后才能改"));
    CHECK(s.value.toInt() == 42);   // 20261019 ZJH 值照样显示

    b = exposeBindingOf(sol, reg, QStringLiteral("增益"));
    s = exposeParamStateOf(QStringLiteral("paramSpin"), QVariantMap{{QStringLiteral("decimals"), 2}}, b, 1.0, true, QString());
    CHECK(s.nDecimals == 2);
    CHECK(s.dMin == 0.5);
    CHECK(s.dMax == 2.0);
    CHECK(s.strSuffix.isEmpty());
    CHECK(exposeParamStateOf(QStringLiteral("paramSpin"), noProps, b, 1.0, true, QString()).nDecimals == 4);   // 20261019 ZJH 缺省 4
    CHECK(exposeParamStateOf(QStringLiteral("paramSpin"), QVariantMap{{QStringLiteral("decimals"), 20}}, b, 1.0, true, QString()).nDecimals == 8);

    s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(sol, reg, QStringLiteral("短整")), 7, true, QString());   // 20261019 ZJH 没写范围：INT 的范围
    CHECK(s.dMin == -32768.0);
    CHECK(s.dMax == 32767.0);
    CHECK(s.dStep == 1.0);   // 20261019 ZJH 评审 A-10：整数一步 1
    s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(sol, reg, QStringLiteral("短整")), 50000, true, QString());   // 20261019 ZJH 评审 A-2：方案值越界
    CHECK(s.dMax == 50000.0);   // 20261019 ZJH 范围包进方案此刻的值（不被钳成 32767）
    CHECK(s.dMin == -32768.0);
    s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(sol, reg, QStringLiteral("计数")), -5, true, QString());   // 20261019 ZJH Q14c 变异 E23：低于规格下限
    CHECK(s.dMin == -5.0);
    CHECK(s.dMax == 100.0);
    s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(sol, reg, QStringLiteral("比例")), 0.5, true, QString());   // 20261019 ZJH 评审 B-G9：REAL 没写范围
    CHECK(s.dMin == -1e9);
    CHECK(s.dMax == 1e9);
    CHECK(s.dStep == 0.01);   // 20261019 ZJH 评审 A-10：小数 4 位时一步 0.01
    CHECK(exposeParamStateOf(QStringLiteral("paramSpin"), QVariantMap{{QStringLiteral("decimals"), 1}}, exposeBindingOf(sol, reg, QStringLiteral("比例")), 0.5, true, QString()).dStep == 0.1);
    CHECK(exposeParamStateOf(QStringLiteral("paramSpin"), QVariantMap{{QStringLiteral("decimals"), 0}}, exposeBindingOf(sol, reg, QStringLiteral("比例")), 0.5, true, QString()).dStep == 1.0);
    // 20261019 ZJH 评审 A-2b：没有值（节点没写过、规格也没给缺省）——不可改
    {
        const ExposeBinding bNoDef = exposeBindingOf(sol, reg, QStringLiteral("无缺省"));
        CHECK_FALSE(exposeParamValue(sol, bNoDef).isValid());
        s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, bNoDef, QVariant(), true, QString());
        CHECK(s.bBound);
        CHECK_FALSE(s.bEditable);
        CHECK(s.strTip == QStringLiteral("「无缺省」此刻没有值（节点没写过、规格也没给缺省）"));
    }
    // 20261019 ZJH 评审 B-D3：插件没装（找不到规格）——说找不到规格，不说「连不了」
    {
        Solution solNoSpec = bindSolution();
        solNoSpec.stations[0].flow.nodes[0].strType = QStringLiteral("NoSuchTool");
        s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(solNoSpec, reg, QStringLiteral("计数")), 42, true, QString());
        CHECK_FALSE(s.bBound);
        CHECK(s.strTip == QStringLiteral("找不到参数「count」的规格（节点类型 NoSuchTool）"));
    }
    sol.stations[0].flow.nodes[0].params.set(QStringLiteral("free"), 1);
    writeNodeExposes(sol.stations[0].flow.nodes[0], {item(ExposeKind::Param, "free", QStringLiteral("长整"), ExposeType::DInt, 0)});
    s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(sol, reg, QStringLiteral("长整")), 1, true, QString());   // 20261019 ZJH DINT 的范围
    CHECK(s.dMin == -2147483648.0);
    CHECK(s.dMax == 2147483647.0);

    sol = bindSolution();
    s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(sol, reg, QStringLiteral("模式")), 1, true, QString());   // 20261019 ZJH 手填了选项型
    CHECK_FALSE(s.bBound);
    CHECK_FALSE(s.bEditable);
    CHECK(s.strTip == QStringLiteral("「模式」是参数 DINT：这个控件连不了"));
    s = exposeParamStateOf(QStringLiteral("paramCheck"), noProps, exposeBindingOf(sol, reg, QStringLiteral("合格")), QVariant(), true, QString());
    CHECK(s.strTip == QStringLiteral("「合格」是结果 BOOL：这个控件连不了"));
    s = exposeParamStateOf(QStringLiteral("paramCheck"), noProps, exposeBindingOf(sol, reg, QStringLiteral("没这个")), QVariant(), true, QString());
    CHECK_FALSE(s.bBound);
    CHECK(s.strTip == QStringLiteral("找不到开放项「没这个」"));
    CHECK(s.strText == QStringLiteral("没这个"));

    s = exposeParamStateOf(QStringLiteral("paramCheck"), QVariantMap{{QStringLiteral("text"), QStringLiteral("启用")}}, exposeBindingOf(sol, reg, QStringLiteral("开关")), false, true, QString());
    CHECK(s.bEditable);
    CHECK(s.strText == QStringLiteral("启用"));
    CHECK(s.vecItems.isEmpty());

    b = exposeBindingOf(sol, reg, QStringLiteral("模式"));   // 20261019 ZJH 组合框：只读属性、没有清单、受控的先后
    s = exposeParamStateOf(QStringLiteral("paramCombo"), noProps, b, 1, true, QString());
    CHECK(s.bEditable);
    CHECK(s.vecItems.size() == 2);
    s = exposeParamStateOf(QStringLiteral("paramCombo"), QVariantMap{{QStringLiteral("readOnly"), true}}, b, 1, false, strCtl);
    CHECK_FALSE(s.bEditable);
    CHECK(s.strTip == QStringLiteral("这个组合框设成了只读"));   // 20261019 ZJH 只读压过受控
    s = exposeParamStateOf(QStringLiteral("paramCombo"), QVariantMap{{QStringLiteral("readOnly"), true}}, exposeBindingOf(sol, reg, QStringLiteral("计数")), 42, true, QString());
    CHECK(s.strTip == QStringLiteral("这个组合框设成了只读"));   // 20261019 ZJH 评审 B-G9：只读压过没清单
    s = exposeParamStateOf(QStringLiteral("paramCombo"), noProps, exposeBindingOf(sol, reg, QStringLiteral("计数")), 42, false, strCtl);
    CHECK(s.vecItems.isEmpty());
    CHECK(s.strTip == QStringLiteral("没有值清单：在属性「值清单」里填（值=显示;值=显示）"));   // 20261019 ZJH 没清单压过受控
    s = exposeParamStateOf(QStringLiteral("paramCombo"), QVariantMap{{QStringLiteral("items"), QStringLiteral("1=一;42=答案")}}, exposeBindingOf(sol, reg, QStringLiteral("计数")), 42, false, strCtl);
    CHECK(s.vecItems.size() == 2);
    CHECK(s.strTip == strCtl);

    s = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(sol, reg, QStringLiteral("远增益")), 1.0, false, strCtl);   // 20261019 ZJH 从机压过受控
    CHECK(s.bBound);
    CHECK_FALSE(s.bEditable);
    CHECK(s.strTip == QStringLiteral("「远增益」在从机工位「乙」上：这里改的不会下发到从机——请到从机上改"));
    sol.stations[0].flow.nodes[0].extra.insert(QLatin1String(kLockedParamsKey), QJsonArray{QStringLiteral("*")});   // 20261019 ZJH 整个节点锁
    s = exposeParamStateOf(QStringLiteral("paramCombo"), QVariantMap{{QStringLiteral("readOnly"), true}}, exposeBindingOf(sol, reg, QStringLiteral("模式")), 1, true, QString());
    CHECK(s.strTip == QStringLiteral("参数「mode」已锁定"));   // 20261019 ZJH 锁定压过只读属性

    // 20261019 ZJH 设计页预览的示意状态
    ExposeWidgetState pv = exposePreviewState(QStringLiteral("paramSpin"), QVariantMap{{QStringLiteral("expose"), QStringLiteral(" 计数 ")}, {QStringLiteral("decimals"), 2}});
    CHECK(pv.bBound);
    CHECK(pv.bEditable);
    CHECK(pv.value.toDouble() == 0.0);
    CHECK(pv.dMin == 0.0);
    CHECK(pv.dMax == 100.0);
    CHECK(pv.nDecimals == 2);
    pv = exposePreviewState(QStringLiteral("paramCheck"), noProps);
    CHECK(pv.value == QVariant(false));
    CHECK(pv.strText == QStringLiteral("〈开放项〉"));
    pv = exposePreviewState(QStringLiteral("paramCombo"), QVariantMap{{QStringLiteral("expose"), QStringLiteral(" 模式 ")}});   // 20261019 ZJH 评审 B-G9：名字去空白
    REQUIRE(pv.vecItems.size() == 1);
    CHECK(pv.vecItems[0].strText == QStringLiteral("〈模式〉"));
    CHECK(exposeSameValue(pv.value, pv.vecItems[0].value));   // 20261019 ZJH 选中那一项

    // 20261019 ZJH 写之前换值、同值不写
    sol = bindSolution();
    CHECK(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("计数")), 41.5) == QVariant(42));   // 20261019 ZJH 四舍五入
    CHECK(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("计数")), 41.5).typeId() == QMetaType::Int);
    CHECK_FALSE(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("计数")), 3e10).isValid());   // 20261019 ZJH 超 int 不写（不让 llround 溢出）
    CHECK_FALSE(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("计数")), -3e10).isValid());  // 20261019 ZJH 评审 B-G9：低于 int 下限也不写
    CHECK_FALSE(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("计数")), QStringLiteral("x")).isValid());
    CHECK(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("增益")), 1.25) == QVariant(1.25));
    CHECK(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("开关")), true) == QVariant(true));
    CHECK(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("模式")), QVariant(2)) == QVariant(2));
    CHECK_FALSE(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("合格")), true).isValid());   // 20261019 ZJH 结果没有规格
    CHECK_FALSE(exposeWriteValue(exposeBindingOf(sol, reg, QStringLiteral("增益")), QVariant()).isValid());
    CHECK(exposeSameValue(QVariant(5), QVariant(5.0)));
    CHECK_FALSE(exposeSameValue(QVariant(5), QVariant(5.5)));
    CHECK(exposeSameValue(QVariant(true), QVariant(1)));
    CHECK_FALSE(exposeSameValue(QVariant(QStringLiteral("01")), QVariant(QStringLiteral("1"))));   // 20261019 ZJH 文字按文字比
    CHECK(exposeSameValue(QVariant(QStringLiteral("1")), QVariant(1)));   // 20261019 ZJH 文字与数：按文字比 "1" == "1"
    CHECK(exposeSameValue(QVariant(), QVariant()));
    CHECK_FALSE(exposeSameValue(QVariant(), QVariant(0)));

    // 20261019 ZJH 状态逐项比：只差一项就不等
    ExposeWidgetState a = exposeParamStateOf(QStringLiteral("paramSpin"), noProps, exposeBindingOf(sol, reg, QStringLiteral("增益")), 1.0, true, QString());
    ExposeWidgetState c = a;
    CHECK(a == c);
    c.value = 1.5;
    CHECK_FALSE(a == c);
    c = a;
    c.strTip += QStringLiteral("x");
    CHECK_FALSE(a == c);
}
