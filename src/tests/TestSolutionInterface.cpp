// 20261015 ZJH Q13c-T1：方案接口——开放参数与结果（设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R1–R8）。
// 纯逻辑：节点上开放项的读写、收齐、能开放成什么类型、核对（撞名 / 撞位 / 远程工位 / 锁定 / 引用 / 类型）、分位号、起名。
// 算子用本文件的内建假算子（参数与输出字段的类型一样不少），不加载插件
#include <doctest/doctest.h>
#include "SolutionInterface.h"   // 被测
#include "Solution.h"
#include "ToolRegistry.h"
#include "abi/ITool.h"
#include "Logger.h"   // 20261015 ZJH Q13c-T2：收审计行

#include <QJsonArray>
#include <QJsonObject>
#include <QDir>        // 20261015 ZJH Q13c-T2：审计临时目录
#include <QMetaType>
#include <QMutex>      // 20261015 ZJH Q13c-T2：内存日志槽的锁
#include <QUuid>       // 20261015 ZJH Q13c-T2：审计临时目录名

#include <cfloat>   // 20261015 ZJH Q13c 评审：FLT_MAX
#include <cmath>    // 20261019 ZJH Q14e：std::nan（多值里的 NaN）
#include <cstdint>  // 20261019 ZJH Q14e：INT32_MIN / INT32_MAX
#include <limits>   // 20261019 ZJH Q14e：无穷
#include <memory>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20261015 ZJH 假算子：参数与输出字段覆盖 R4 对应表的每一种
class ExposeSpyTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("ExpoSpy"); }
    QString displayName() const override { return QStringLiteral("开放侦察"); }
    QString category() const override { return QStringLiteral("测试"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = [] {
            const auto spec = [](const char* szKey, ParamType eType) {   // 20261015 ZJH 造一条规格
                ParamSpec p;
                p.strKey = QString::fromLatin1(szKey);
                p.strLabel = p.strKey;
                p.type = eType;
                return p;
            };
            ParamSpec eNum = spec("modeNum", ParamType::Enum);     // 20261015 ZJH 值全是整数的枚举
            eNum.lstEnumText = {QStringLiteral("一"), QStringLiteral("二")};
            eNum.lstEnumValue = {QVariant(1), QVariant(2)};
            ParamSpec eText = spec("modeText", ParamType::Enum);   // 20261015 ZJH 值是文字的枚举
            eText.lstEnumText = {QStringLiteral("快"), QStringLiteral("准")};
            eText.lstEnumValue = {QVariant(QStringLiteral("fast")), QVariant(QStringLiteral("exact"))};
            return QVector<ParamSpec>{spec("flag", ParamType::Bool), spec("count", ParamType::Int), spec("gain", ParamType::Double),
                                      spec("label", ParamType::Text), spec("model", ParamType::File), eNum, eText,
                                      spec("roi", ParamType::Roi), spec("train", ParamType::Button),
                                      spec("imageFrom", ParamType::Text)};   // 20261015 ZJH Q13c-T4：输入图键（引用槽，所有算子都有）
        }();
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override {
        const auto field = [](const char* szName, int nType, int nElem = 0) {   // 20261015 ZJH 造一个输出字段
            FieldDesc f;
            f.strName = QString::fromLatin1(szName);
            f.nType = nType;
            f.nElemType = nElem;
            return f;
        };
        return {field("ok", QMetaType::Bool), field("n", QMetaType::Int), field("score", QMetaType::Double), field("text", QMetaType::QString),
                field("scores", QMetaType::QVariantList, QMetaType::Double), field("items", QMetaType::QVariantList, QMetaType::QVariantMap),
                field("region", QMetaType::QVariantMap)};
    }
    bool applyParams(const ParamSet&, QString*) override { return true; }
    ToolStatus run(ToolContext&) override { return ToolStatus::Ok; }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

// 20261015 ZJH 注册表（按进程只建一次）
ToolRegistry& exposeRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        QString strErr;
        s_registry.registerTool(QStringLiteral("ExpoSpy"), [] { return std::unique_ptr<ITool>(new ExposeSpyTool); }, &strErr);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261015 ZJH 一项开放（工位、节点由收齐填）
ExposeItem item(ExposeKind eKind, const QString& strRef, const QString& strName, ExposeType eType, int nSlot) {
    ExposeItem it;
    it.eKind = eKind;
    it.strRef = strRef;
    it.strName = strName;
    it.eType = eType;
    it.nSlot = nSlot;
    return it;
}

// 20261015 ZJH 两个工位（甲本机、乙远程）各一个假算子节点
Solution twoStations() {
    Solution sol = Solution::makeEmpty(QStringLiteral("接口"));
    for (const QString& strName : {QStringLiteral("甲"), QStringLiteral("乙")}) {
        StationDef def;
        def.strName = strName;
        def.strExecutor = strName == QStringLiteral("乙") ? QStringLiteral("slave:从机A") : QStringLiteral("local");
        FlowNode node;
        node.strName = QStringLiteral("测");
        node.strType = QStringLiteral("ExpoSpy");
        def.flow.nodes.push_back(node);
        sol.stations.push_back(def);
    }
    return sol;
}

}   // namespace

TEST_CASE("Q13c interface: node exposes round-trip through the node's extra keys; broken entries are skipped with a warning; an empty list removes the key") {
    FlowNode node;
    node.strName = QStringLiteral("测");
    writeNodeExposes(node, {item(ExposeKind::Param, QStringLiteral("gain"), QStringLiteral("增益"), ExposeType::Real, 0),
                            item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 3)});
    QVector<ExposeItem> vec = readNodeExposes(node);
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].eKind == ExposeKind::Param);
    CHECK(vec[0].strRef == QStringLiteral("gain"));
    CHECK(vec[0].strName == QStringLiteral("增益"));
    CHECK(vec[0].eType == ExposeType::Real);
    CHECK(vec[1].nSlot == 3);
    CHECK(vec[1].strNode == QStringLiteral("测"));                     // 20261015 ZJH 读的时候带上节点
    // 20261015 ZJH 坏项：认不得的类型、没名字、负位号——跳过、说一声
    QJsonArray arr = node.extra.value(QLatin1String(kExposeKey)).toArray();
    arr.push_back(QJsonObject{{QStringLiteral("kind"), QStringLiteral("result")}, {QStringLiteral("ref"), QStringLiteral("x")},
                              {QStringLiteral("name"), QStringLiteral("x")}, {QStringLiteral("type"), QStringLiteral("LREAL")}, {QStringLiteral("slot"), 0}});
    arr.push_back(QJsonObject{{QStringLiteral("kind"), QStringLiteral("result")}, {QStringLiteral("ref"), QStringLiteral("y")},
                              {QStringLiteral("type"), QStringLiteral("REAL")}, {QStringLiteral("slot"), 0}});
    arr.push_back(QJsonObject{{QStringLiteral("kind"), QStringLiteral("param")}, {QStringLiteral("ref"), QStringLiteral("z")},
                              {QStringLiteral("name"), QStringLiteral("z")}, {QStringLiteral("type"), QStringLiteral("REAL")}, {QStringLiteral("slot"), -1}});
    node.extra.insert(QLatin1String(kExposeKey), arr);
    QStringList lstWarn;
    vec = readNodeExposes(node, &lstWarn);
    CHECK(vec.size() == 2);
    CHECK(lstWarn.size() == 3);
    // 20261015 ZJH Q13c 评审 A-M1：写回保留读不了的项（以后版本写的 LREAL、手改坏的）——三项原样留在数组末尾，认得的那两项换成新的一组
    writeNodeExposes(node, {vec[0]});
    const QJsonArray arrKept = node.extra.value(QLatin1String(kExposeKey)).toArray();
    REQUIRE(arrKept.size() == 4);                                         // 20261015 ZJH 1 项认得的 + 3 项读不了的
    CHECK(arrKept[1].toObject().value(QStringLiteral("type")).toString() == QStringLiteral("LREAL"));
    CHECK(readNodeExposes(node).size() == 1);
    // 20261015 ZJH 认得的项里本版本不认识的键（以后版本加的）写回时原样留着：unknown keys of a readable item survive
    QJsonArray arrExtra;
    QJsonObject oFuture = exposesToJson({vec[0]})[0].toObject();
    oFuture.insert(QStringLiteral("unit"), QStringLiteral("mm"));        // 20261015 ZJH 将来的字段
    arrExtra.push_back(oFuture);
    FlowNode nodeFuture;
    nodeFuture.strName = QStringLiteral("将来");
    nodeFuture.extra.insert(QLatin1String(kExposeKey), arrExtra);
    QVector<ExposeItem> vecFuture = readNodeExposes(nodeFuture);
    REQUIRE(vecFuture.size() == 1);
    vecFuture[0].strName = QStringLiteral("改了名");                     // 20261015 ZJH 本版本改了它
    writeNodeExposes(nodeFuture, vecFuture);
    CHECK(nodeFuture.extra.value(QLatin1String(kExposeKey)).toArray()[0].toObject().value(QStringLiteral("unit")).toString() == QStringLiteral("mm"));
    // 20261015 ZJH 空组且没有读不了的项：删键（没开放过的节点逐字节不变）
    writeNodeExposes(nodeFuture, {});
    CHECK_FALSE(nodeFuture.extra.contains(QLatin1String(kExposeKey)));
    // 20261015 ZJH 写法：类型名不分大小写读进来
    ExposeType eType = ExposeType::Bool;
    CHECK(exposeTypeFromName(QStringLiteral("dint"), &eType));
    CHECK(eType == ExposeType::DInt);
    CHECK_FALSE(exposeTypeFromName(QStringLiteral("LREAL"), &eType));
}

TEST_CASE("Q13c interface: exposes are collected across stations in order with their station and node; a station's result list keeps only its results") {
    Solution sol = twoStations();
    writeNodeExposes(sol.stations[0].flow.nodes[0], {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("得分"), ExposeType::Real, 0),
                                                    item(ExposeKind::Param, QStringLiteral("gain"), QStringLiteral("增益"), ExposeType::Real, 0)});
    writeNodeExposes(sol.stations[1].flow.nodes[0], {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("乙找到"), ExposeType::Bool, 0)});
    const QVector<ExposeItem> vec = collectExposes(sol);
    REQUIRE(vec.size() == 3);
    CHECK(vec[0].strStation == QStringLiteral("甲"));
    CHECK(vec[0].strNode == QStringLiteral("测"));
    CHECK(vec[2].strStation == QStringLiteral("乙"));
    const QVector<ExposeItem> vecRes = stationResultExposes(sol, QStringLiteral("甲"));
    REQUIRE(vecRes.size() == 1);   // 20261015 ZJH 只要甲的、只要结果
    CHECK(vecRes[0].strName == QStringLiteral("得分"));
}

TEST_CASE("Q13c interface: exposable types follow the R4 table; buttons, regions, images and record lists cannot be exposed") {
    ToolRegistry& reg = exposeRegistry();
    const QString strTool = QStringLiteral("ExpoSpy");
    QString strWhy;
    const auto types = [&](ExposeKind eKind, const char* szRef) { strWhy.clear(); return exposeTypesFor(eKind, strTool, QString::fromLatin1(szRef), reg, &strWhy); };
    CHECK(types(ExposeKind::Param, "flag") == QVector<ExposeType>{ExposeType::Bool});
    CHECK(types(ExposeKind::Param, "count") == QVector<ExposeType>{ExposeType::DInt, ExposeType::Int});
    CHECK(types(ExposeKind::Param, "gain") == QVector<ExposeType>{ExposeType::Real});
    CHECK(types(ExposeKind::Param, "label") == QVector<ExposeType>{ExposeType::String});
    CHECK(types(ExposeKind::Param, "model") == QVector<ExposeType>{ExposeType::String});
    CHECK(types(ExposeKind::Param, "modeNum") == QVector<ExposeType>{ExposeType::DInt, ExposeType::Int});   // 20261015 ZJH 值全是整数的枚举
    CHECK(types(ExposeKind::Param, "modeText") == QVector<ExposeType>{ExposeType::String});                  // 20261015 ZJH 值是文字的枚举
    CHECK(types(ExposeKind::Param, "roi").isEmpty());
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(types(ExposeKind::Param, "imageFrom").isEmpty());   // 20261015 ZJH Q13c-T4：引用别的工具的参数（文字型，但改它等于改连线）
    CHECK(strWhy.contains(QStringLiteral("引用")));
    CHECK(types(ExposeKind::Param, "train").isEmpty());
    CHECK(types(ExposeKind::Param, "nope").isEmpty());
    CHECK(strWhy.contains(QStringLiteral("nope")));
    CHECK(types(ExposeKind::Result, "ok") == QVector<ExposeType>{ExposeType::Bool});
    CHECK(types(ExposeKind::Result, "n") == QVector<ExposeType>{ExposeType::DInt, ExposeType::Int});
    CHECK(types(ExposeKind::Result, "score") == QVector<ExposeType>{ExposeType::Real});
    CHECK(types(ExposeKind::Result, "text") == QVector<ExposeType>{ExposeType::String});
    CHECK(types(ExposeKind::Result, "scores") == QVector<ExposeType>{ExposeType::Real});   // 20261015 ZJH 数值列表：取第一个值
    CHECK(types(ExposeKind::Result, "items").isEmpty());                                    // 20261015 ZJH 检查项列表：不能开放
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(types(ExposeKind::Result, "region").isEmpty());                                   // 20261015 ZJH 区域：不能开放
}

TEST_CASE("Q13c interface: the check names duplicate names (any case), slot clashes within one kind and type, remote stations, locked parameters, missing nodes, unknown references and wrong types") {
    Solution sol = twoStations();
    FlowNode& nodeA = sol.stations[0].flow.nodes[0];   // 20261015 ZJH 甲的节点（本机）
    nodeA.extra.insert(QLatin1String(kLockedParamsKey), QJsonArray{QStringLiteral("count")});   // 20261015 ZJH count 锁定
    writeNodeExposes(nodeA, {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("得分"), ExposeType::Real, 0),
                             item(ExposeKind::Result, QStringLiteral("scores"), QStringLiteral("得分"), ExposeType::Real, 1),    // 20261015 ZJH 撞名
                             item(ExposeKind::Result, QStringLiteral("n"), QStringLiteral("个数"), ExposeType::DInt, 0),
                             item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 0),
                             item(ExposeKind::Param, QStringLiteral("gain"), QStringLiteral("增益"), ExposeType::Real, 0),      // 20261015 ZJH 参数与结果分区：REAL 0 不算撞
                             item(ExposeKind::Result, QStringLiteral("text"), QStringLiteral("文字"), ExposeType::Real, 2),     // 20261015 ZJH 类型对不上
                             item(ExposeKind::Result, QStringLiteral("nope"), QStringLiteral("没有"), ExposeType::Real, 3),     // 20261015 ZJH 引用不在
                             item(ExposeKind::Param, QStringLiteral("count"), QStringLiteral("计数"), ExposeType::DInt, 0)});   // 20261015 ZJH 锁定
    writeNodeExposes(sol.stations[1].flow.nodes[0], {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("乙找到"), ExposeType::Bool, 0)});   // 20261015 ZJH 远程 + 与「找到」撞位
    QVector<ExposeItem> vec = collectExposes(sol);
    const QVector<ExposeProblem> vecProb = checkExposes(sol, vec, &exposeRegistry());
    const auto problemsOf = [&](int nIndex) {   // 20261015 ZJH 这一项的问题拼成一句
        QStringList lst;
        for (const ExposeProblem& p : vecProb) {
            if (p.nIndex == nIndex) lst << p.strWhy;
        }
        return lst.join(QLatin1Char('|'));
    };
    CHECK(problemsOf(0).isEmpty());                                   // 20261015 ZJH 得分：没问题
    CHECK(problemsOf(1).contains(QStringLiteral("已经用过")));        // 20261015 ZJH 撞名
    CHECK(problemsOf(2).isEmpty());                                   // 20261015 ZJH 个数：没问题
    CHECK(problemsOf(3).isEmpty());                                   // 20261015 ZJH 找到：没问题
    CHECK(problemsOf(4).isEmpty());                                   // 20261015 ZJH 增益：参数区的 REAL 0，与结果区不撞
    CHECK(problemsOf(5).contains(QStringLiteral("对不上")));          // 20261015 ZJH 文字开放成 REAL
    CHECK(problemsOf(6).contains(QStringLiteral("nope")));            // 20261015 ZJH 引用不在
    CHECK(problemsOf(7).contains(QStringLiteral("锁定")));            // 20261015 ZJH 锁定的参数
    CHECK(problemsOf(8).contains(QStringLiteral("远程")));            // 20261015 ZJH 远程工位
    CHECK(problemsOf(8).contains(QStringLiteral("BOOL 第 0 位")));     // 20261015 ZJH 与「找到」撞位
    // 20261015 ZJH 收齐之后节点改了名：引用的节点不在了
    sol.stations[0].flow.nodes[0].strName = QStringLiteral("改了名");
    const QVector<ExposeProblem> vecProb2 = checkExposes(sol, vec, nullptr);
    bool bMissing = false;   // 20261015 ZJH 报了「不在了」没有
    for (const ExposeProblem& p : vecProb2) bMissing = bMissing || p.strWhy.contains(QStringLiteral("不在了"));
    CHECK(bMissing);
    // 20261015 ZJH 名字不分大小写也算撞
    Solution sol2 = twoStations();
    writeNodeExposes(sol2.stations[0].flow.nodes[0], {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("Score"), ExposeType::Real, 0),
                                                     item(ExposeKind::Result, QStringLiteral("n"), QStringLiteral("score"), ExposeType::DInt, 0)});
    const QVector<ExposeProblem> vecProb3 = checkExposes(sol2, collectExposes(sol2), nullptr);
    REQUIRE(vecProb3.size() == 1);
    CHECK(vecProb3.first().nIndex == 1);
    CHECK(vecProb3.first().strWhy.contains(QStringLiteral("已经用过")));
}

TEST_CASE("Q13c interface: the next free slot is the smallest unused one per kind and type, so removing one never moves the others; names get a number when taken") {
    QVector<ExposeItem> vec = {item(ExposeKind::Result, QStringLiteral("a"), QStringLiteral("甲"), ExposeType::Real, 0),
                               item(ExposeKind::Result, QStringLiteral("b"), QStringLiteral("乙"), ExposeType::Real, 1),
                               item(ExposeKind::Result, QStringLiteral("c"), QStringLiteral("丙"), ExposeType::Real, 2),
                               item(ExposeKind::Param, QStringLiteral("d"), QStringLiteral("丁"), ExposeType::Real, 0)};
    CHECK(nextFreeSlot(vec, ExposeKind::Result, ExposeType::Real) == 3);
    CHECK(nextFreeSlot(vec, ExposeKind::Param, ExposeType::Real) == 1);    // 20261015 ZJH 参数区另算
    CHECK(nextFreeSlot(vec, ExposeKind::Result, ExposeType::DInt) == 0);   // 20261015 ZJH 别的类型另算
    vec.removeAt(1);                                                       // 20261015 ZJH 删掉乙（1 位）
    CHECK(vec[1].nSlot == 2);                                              // 20261015 ZJH 丙还是 2（位号写死在项里，不挪）
    CHECK(nextFreeSlot(vec, ExposeKind::Result, ExposeType::Real) == 1);   // 20261015 ZJH 空出来的 1 给下一个新项
    CHECK(uniqueExposeName(vec, QStringLiteral("丁")) == QStringLiteral("丁 2"));
    CHECK(uniqueExposeName(vec, QStringLiteral("戊")) == QStringLiteral("戊"));
    vec.push_back(item(ExposeKind::Result, QStringLiteral("e"), QStringLiteral("Score"), ExposeType::Real, 4));
    CHECK(uniqueExposeName(vec, QStringLiteral("score")) == QStringLiteral("score 2"));   // 20261015 ZJH 不分大小写
}

TEST_CASE("Q13c-T2 capture: values are converted per type with the validity flags; lists give their first value flagged multi; skipped or missing nodes are not computed") {
    using namespace quartz::vision::exposeflag;
    ResultTable table;   // 20261015 ZJH 一轮的结果表（标量一律是列表）
    table.setScalar(QStringLiteral("测"), QStringLiteral("ok"), {true});
    table.setScalar(QStringLiteral("测"), QStringLiteral("score"), {0.875});
    table.setScalar(QStringLiteral("测"), QStringLiteral("n"), {70000});
    table.setScalar(QStringLiteral("测"), QStringLiteral("scores"), {1.5, 2.5, 3.5});
    table.setScalar(QStringLiteral("测"), QStringLiteral("big"), {1e40});
    table.setScalar(QStringLiteral("测"), QStringLiteral("text"), {QStringLiteral("一二三四五六七八九十一二三四五六七八九十")});   // 20261015 ZJH 20 个汉字 = 60 字节
    table.setScalar(QStringLiteral("测"), QStringLiteral("word"), {QStringLiteral("abc")});
    table.setScalar(QStringLiteral("跳"), QStringLiteral("ok"), {true});
    table.setScalar(QStringLiteral("跳"), QLatin1String(kFieldSkipped), {QLatin1String(kSkipBranch)});   // 20261015 ZJH 条件分支没走
    const auto cap = [&](const char* szNode, const char* szRef, ExposeType eType) {   // 20261015 ZJH 抄一项
        ExposeItem it = item(ExposeKind::Result, QString::fromLatin1(szRef), QString::fromLatin1(szRef), eType, 0);
        it.strNode = QString::fromUtf8(szNode);
        return captureExposedValue(it, table);
    };
    ExposedValue v = cap("测", "ok", ExposeType::Bool);
    CHECK(v.value.toBool());
    CHECK(v.nFlags == (kValid | kComputed));
    v = cap("测", "score", ExposeType::Real);
    CHECK(v.value.toFloat() == 0.875f);
    CHECK(v.nFlags == (kValid | kComputed));
    v = cap("测", "n", ExposeType::DInt);
    CHECK(v.value.toInt() == 70000);
    v = cap("测", "n", ExposeType::Int);                    // 20261015 ZJH 16 位放不下：钳到 32767、标越界
    CHECK(v.value.toInt() == 32767);
    CHECK((v.nFlags & kOutOfRange) != 0);
    CHECK((v.nFlags & kValid) != 0);
    v = cap("测", "scores", ExposeType::Real);              // 20261015 ZJH 列表：取第一个、标多值
    CHECK(v.value.toFloat() == 1.5f);
    CHECK((v.nFlags & kMulti) != 0);
    v = cap("测", "big", ExposeType::Real);                 // 20261015 ZJH 超出 32 位浮点：钳、标越界
    CHECK((v.nFlags & kOutOfRange) != 0);
    v = cap("测", "text", ExposeType::String);              // 20261015 ZJH 超长：截到 32 字节、不劈字
    CHECK((v.nFlags & kTruncated) != 0);
    CHECK(v.value.toString().toUtf8().size() <= kExposeStringBytes);
    CHECK(v.value.toString() == QStringLiteral("一二三四五六七八九十"));   // 20261015 ZJH 10 个汉字 = 30 字节，第 11 个放不下
    v = cap("测", "word", ExposeType::Real);                // 20261015 ZJH 文字写进 REAL：转不了（不悄悄转）
    CHECK((v.nFlags & kNotConvertible) != 0);
    CHECK((v.nFlags & kValid) == 0);
    CHECK((v.nFlags & kComputed) != 0);
    v = cap("测", "word", ExposeType::Bool);                // 20261015 ZJH 文字写进 BOOL / DINT 同样转不了
    CHECK((v.nFlags & kNotConvertible) != 0);
    CHECK((v.nFlags & kValid) == 0);
    v = cap("测", "word", ExposeType::DInt);
    CHECK((v.nFlags & kNotConvertible) != 0);
    CHECK((v.nFlags & kValid) == 0);
    v = cap("跳", "ok", ExposeType::Bool);                  // 20261015 ZJH 分支没走：本轮没算
    CHECK(v.nFlags == 0);
    CHECK_FALSE(v.value.isValid());
    v = cap("测", "missing", ExposeType::Bool);             // 20261015 ZJH 没写这个字段：本轮没算
    CHECK(v.nFlags == 0);
}

TEST_CASE("Q14e capture: list outputs keep up to 256 converted values in lstValues; single values leave it empty") {
    using namespace quartz::vision::exposeflag;
    ResultTable table;   // 20261019 ZJH 一轮的结果表
    QVariantList lstMany;   // 20261019 ZJH 300 个值
    for (int i = 0; i < 300; ++i) lstMany << (i * 0.5);
    table.setScalar(QStringLiteral("测"), QStringLiteral("many"), lstMany);
    table.setScalar(QStringLiteral("测"), QStringLiteral("mixed"), {1.4, QStringLiteral("x"), std::nan(""), 1e12, -1e12});
    table.setScalar(QStringLiteral("测"), QStringLiteral("one"), {2.5});
    table.setScalar(QStringLiteral("测"), QStringLiteral("texts"), {QStringLiteral("甲"), QStringLiteral("一二三四五六七八九十一二三四五六七八九十")});
    table.setScalar(QStringLiteral("测"), QStringLiteral("flags"), {0, 2, QStringLiteral("x")});
    const auto cap = [&](const char* szRef, ExposeType eType) {   // 20261019 ZJH 抄一项
        ExposeItem it = item(ExposeKind::Result, QString::fromLatin1(szRef), QString::fromLatin1(szRef), eType, 0);
        it.strNode = QStringLiteral("测");
        return captureExposedValue(it, table);
    };
    ExposedValue v = cap("many", ExposeType::Real);
    REQUIRE(v.lstValues.size() == kExposeMaxValues);   // 20261019 ZJH 截到 256 个
    CHECK(v.lstValues.at(3).toFloat() == 1.5f);
    CHECK(v.lstValues.last().toFloat() == 127.5f);
    CHECK(v.value.toFloat() == 0.0f);   // 20261019 ZJH 首值照旧
    CHECK((v.nFlags & kMulti) != 0);
    v = cap("mixed", ExposeType::DInt);   // 20261019 ZJH 整数：取整、转不了的空、超范围钳
    REQUIRE(v.lstValues.size() == 5);
    CHECK(v.lstValues.at(0).toInt() == 1);
    CHECK_FALSE(v.lstValues.at(1).isValid());   // 20261019 ZJH 文字：空
    CHECK_FALSE(v.lstValues.at(2).isValid());   // 20261019 ZJH NaN：空
    CHECK(v.lstValues.at(3).toInt() == INT32_MAX);
    CHECK(v.lstValues.at(4).toInt() == INT32_MIN);
    v = cap("mixed", ExposeType::Int);   // 20261019 ZJH 16 位：钳到 ±32767 / -32768
    REQUIRE(v.lstValues.size() == 5);
    CHECK(v.lstValues.at(3).toInt() == 32767);
    CHECK(v.lstValues.at(4).toInt() == -32768);
    v = cap("mixed", ExposeType::Real);   // 20261019 ZJH 浮点：钳到 FLT_MAX 以内
    REQUIRE(v.lstValues.size() == 5);
    CHECK(v.lstValues.at(0).toFloat() == 1.4f);
    CHECK(v.lstValues.at(3).typeId() == QMetaType::Float);
    v = cap("one", ExposeType::Real);   // 20261019 ZJH 只有一个值：不抄
    CHECK(v.lstValues.isEmpty());
    CHECK(v.value.toFloat() == 2.5f);
    v = cap("texts", ExposeType::String);   // 20261019 ZJH 文字：每个截 32 字节
    REQUIRE(v.lstValues.size() == 2);
    CHECK(v.lstValues.at(0).toString() == QStringLiteral("甲"));
    CHECK(v.lstValues.at(1).toString() == QStringLiteral("一二三四五六七八九十"));
    v = cap("flags", ExposeType::Bool);   // 20261019 ZJH 布尔：非 0 即真、文字空
    REQUIRE(v.lstValues.size() == 3);
    CHECK_FALSE(v.lstValues.at(0).toBool());
    CHECK(v.lstValues.at(1).toBool());
    CHECK(v.lstValues.at(1).typeId() == QMetaType::Bool);
    CHECK_FALSE(v.lstValues.at(2).isValid());
    // 20261019 ZJH 评审 B-G16 / B-D6：非有限值——浮点 NaN 转不了、±无穷钳到 ±FLT_MAX；布尔 NaN 转不了；整数 ±无穷转不了（同首值）
    table.setScalar(QStringLiteral("测"), QStringLiteral("odd"), {std::nan(""), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), 1.0});
    v = cap("odd", ExposeType::Real);
    REQUIRE(v.lstValues.size() == 4);
    CHECK_FALSE(v.lstValues.at(0).isValid());
    CHECK(v.lstValues.at(1).toFloat() == FLT_MAX);
    CHECK(v.lstValues.at(2).toFloat() == -FLT_MAX);
    v = cap("odd", ExposeType::Bool);
    REQUIRE(v.lstValues.size() == 4);
    CHECK_FALSE(v.lstValues.at(0).isValid());
    CHECK_FALSE(v.lstValues.at(1).isValid());
    CHECK(v.lstValues.at(3).toBool());
    v = cap("odd", ExposeType::DInt);
    REQUIRE(v.lstValues.size() == 4);
    CHECK_FALSE(v.lstValues.at(1).isValid());
    CHECK_FALSE(v.lstValues.at(2).isValid());
    CHECK(v.lstValues.at(3).toInt() == 1);
}

namespace {
// 20261015 ZJH Q13c-T2：把日志接到内存里收审计行（同 TestRecipeManager 的做法；结束时复位日志单例并删目录）
struct ExposeAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;   // 20261015 ZJH 护 lines
        QStringList lines;      // 20261015 ZJH 收到的行
    };
    ExposeAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_expose_audit_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;   // 20261015 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~ExposeAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261015 ZJH 审计行（按到达顺序）里带 strWhat 的那些
    QStringList auditLines(const QString& strWhat) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& line : pMem->snapshot()) {
            if (line.contains(QStringLiteral("audit")) && line.contains(strWhat)) lst << line;
        }
        return lst;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};
}   // namespace

TEST_CASE("Q13c-T2 setNodeExposes: writes the node's extra key, marks dirty, audits and calls back with the station's result list; an unchanged list is a no-op") {
    ExposeAuditCapture cap;
    Solution sol = twoStations();
    QString strErr;
    int nCalls = 0;                  // 20261015 ZJH 回调次数
    QString strCalledStation;        // 20261015 ZJH 回调带的工位
    QVector<ExposeItem> vecCalled;   // 20261015 ZJH 回调带的清单
    sol.setExposesChanged([&](const QString& strStation, const QVector<ExposeItem>& vecResults) {
        ++nCalls;
        strCalledStation = strStation;
        vecCalled = vecResults;
    });
    const QVector<ExposeItem> vecTwo{item(ExposeKind::Param, QStringLiteral("gain"), QStringLiteral(" 增益 "), ExposeType::Real, 0),
                                     item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("得分"), ExposeType::Real, 0)};
    REQUIRE_MESSAGE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("测"), vecTwo, &exposeRegistry(), &strErr), strErr.toStdString());
    CHECK(sol.isDirty());
    const QVector<ExposeItem> vecRead = readNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测")));
    REQUIRE(vecRead.size() == 2);
    CHECK(vecRead[0].strName == QStringLiteral("增益"));   // 20261015 ZJH 名字去了首尾空白
    CHECK(nCalls == 1);
    CHECK(strCalledStation == QStringLiteral("甲"));
    REQUIRE(vecCalled.size() == 1);                        // 20261015 ZJH 回调的清单只有结果
    CHECK(vecCalled[0].strName == QStringLiteral("得分"));
    CHECK(vecCalled[0].strNode == QStringLiteral("测"));
    CHECK(vecCalled[0].strStation == QStringLiteral("甲"));
    const QStringList lstAudit = cap.auditLines(QStringLiteral("开放 甲/测"));   // 20261015 ZJH 一条审计，改后一栏带名字与类型
    REQUIRE(lstAudit.size() == 1);
    CHECK(lstAudit[0].contains(QStringLiteral("得分")));
    CHECK(lstAudit[0].contains(QStringLiteral("REAL")));
    sol.clearDirty();
    REQUIRE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("测"), vecTwo, &exposeRegistry(), &strErr));   // 20261015 ZJH 没变：真、不置脏、不回调、不记审计
    CHECK_FALSE(sol.isDirty());
    CHECK(nCalls == 1);
    CHECK(cap.auditLines(QStringLiteral("开放 甲/测")).size() == 1);
    REQUIRE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("测"), {}, &exposeRegistry(), &strErr));   // 20261015 ZJH 空 = 全取消：键删掉
    CHECK_FALSE(sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测"))->extra.contains(QLatin1String(kExposeKey)));
    CHECK(nCalls == 2);
    CHECK(vecCalled.isEmpty());
}

TEST_CASE("Q13c-T2 setNodeExposes: refuses blanks, negative slots, unknown places and problems the change brings in, but not problems already there") {
    Solution sol = twoStations();
    QString strErr;
    const auto set = [&](const QString& strStation, const QVector<ExposeItem>& vec) {   // 20261015 ZJH 写节点「测」
        strErr.clear();
        return sol.setNodeExposes(strStation, QStringLiteral("测"), vec, &exposeRegistry(), &strErr);
    };
    CHECK_FALSE(set(QStringLiteral("甲"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("   "), ExposeType::Bool, 0)}));   // 20261015 ZJH 空名
    CHECK_FALSE(set(QStringLiteral("甲"), {item(ExposeKind::Result, QString(), QStringLiteral("找到"), ExposeType::Bool, 0)}));             // 20261015 ZJH 空引用
    CHECK_FALSE(set(QStringLiteral("甲"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, -1)}));   // 20261015 ZJH 负位号
    CHECK_FALSE(sol.setNodeExposes(QStringLiteral("丙"), QStringLiteral("测"), {}, &exposeRegistry(), &strErr));   // 20261015 ZJH 工位不在
    CHECK(strErr.contains(QStringLiteral("丙")));
    CHECK_FALSE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("没有"), {}, &exposeRegistry(), &strErr));   // 20261015 ZJH 节点不在
    CHECK(strErr.contains(QStringLiteral("没有")));
    CHECK_FALSE(set(QStringLiteral("乙"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("远程"), ExposeType::Bool, 0)}));   // 20261015 ZJH 远程工位
    CHECK(strErr.contains(QStringLiteral("远程")));
    CHECK_FALSE(set(QStringLiteral("甲"), {item(ExposeKind::Result, QStringLiteral("region"), QStringLiteral("区域"), ExposeType::String, 0)}));   // 20261015 ZJH 不能开放的结果
    CHECK(strErr.contains(QStringLiteral("不能开放")));   // 20261015 ZJH Q13c 评审 B-M7：拒绝的原因要对（别的原因被拒也满足不了）
    CHECK_FALSE(set(QStringLiteral("甲"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 0),
                                          item(ExposeKind::Result, QStringLiteral("n"), QStringLiteral("找到"), ExposeType::DInt, 0)}));   // 20261015 ZJH 节点内撞名
    CHECK(strErr.contains(QStringLiteral("找到")));
    CHECK_FALSE(sol.isDirty());                                                     // 20261015 ZJH 拒了的一个字节都没写
    CHECK(collectExposes(sol).isEmpty());
    // 20261015 ZJH 方案里原来就有问题（手改文件让乙这个远程工位挂了开放项）：不挡甲的修改；甲新撞上已有的名字照样拒
    writeNodeExposes(*sol.station(QStringLiteral("乙"))->flow.node(QStringLiteral("测")),
                     {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("旧项"), ExposeType::Bool, 0)});
    CHECK(set(QStringLiteral("甲"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 1)}));
    CHECK_FALSE(set(QStringLiteral("甲"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("旧项"), ExposeType::Bool, 1)}));   // 20261015 ZJH 撞已有的名字
    CHECK(strErr.contains(QStringLiteral("旧项")));
    CHECK_FALSE(set(QStringLiteral("甲"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 0)}));   // 20261015 ZJH 撞已有的位号（BOOL 第 0 位）
    CHECK(strErr.contains(QStringLiteral("第 0 位")));   // 20261015 ZJH Q13c 评审 B-M7：是撞位号拒的
    // 20261015 ZJH 同一条原因文字再多一次也算新问题：第三个名字「旧项」撞第一处，原因文字与已有那条一字不差
    Solution sol3 = twoStations();
    StationDef third = sol3.stations[0];
    third.strName = QStringLiteral("丁");
    sol3.stations.push_back(third);
    writeNodeExposes(*sol3.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测")), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("旧项"), ExposeType::Bool, 0)});
    writeNodeExposes(*sol3.station(QStringLiteral("乙"))->flow.node(QStringLiteral("测")), {item(ExposeKind::Result, QStringLiteral("n"), QStringLiteral("旧项"), ExposeType::DInt, 0)});
    CHECK_FALSE(sol3.setNodeExposes(QStringLiteral("丁"), QStringLiteral("测"), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("旧项"), ExposeType::Real, 0)},
                                    &exposeRegistry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("旧项")));   // 20261015 ZJH Q13c 评审 B-M7：是撞名拒的
}

TEST_CASE("Q13c-T2 flowResultExposes: results only, in node order, with the station and node filled in") {
    Solution sol = twoStations();
    FlowNode second = sol.stations[0].flow.nodes[0];   // 20261015 ZJH 甲再加一个节点
    second.strName = QStringLiteral("二");
    sol.stations[0].flow.nodes.push_back(second);
    writeNodeExposes(sol.stations[0].flow.nodes[0], {item(ExposeKind::Param, QStringLiteral("gain"), QStringLiteral("增益"), ExposeType::Real, 0),
                                                     item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 0)});
    writeNodeExposes(sol.stations[0].flow.nodes[1], {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("得分"), ExposeType::Real, 0)});
    const QVector<ExposeItem> vec = flowResultExposes(QStringLiteral("甲"), sol.stations[0].flow);
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strName == QStringLiteral("找到"));
    CHECK(vec[0].strNode == QStringLiteral("测"));
    CHECK(vec[0].strStation == QStringLiteral("甲"));
    CHECK(vec[1].strName == QStringLiteral("得分"));
    CHECK(vec[1].strNode == QStringLiteral("二"));
    CHECK(stationResultExposes(sol, QStringLiteral("甲")).size() == 2);   // 20261015 ZJH 方案级的取法同一份
    CHECK(stationResultExposes(sol, QStringLiteral("丙")).isEmpty());     // 20261015 ZJH 不在的工位：空
}

TEST_CASE("Q13c-T2 exposesAuditText: names, kinds, types and slots, or a placeholder when empty") {
    CHECK(exposesAuditText({}) == QStringLiteral("（无）"));
    const QString str = exposesAuditText({item(ExposeKind::Param, QStringLiteral("gain"), QStringLiteral("增益"), ExposeType::Real, 2),
                                          item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 0)});
    CHECK(str.contains(QStringLiteral("增益")));
    CHECK(str.contains(QStringLiteral("REAL#2")));
    CHECK(str.contains(QStringLiteral("gain")));
    CHECK(str.contains(QStringLiteral("找到")));
    CHECK(str.contains(QStringLiteral("BOOL#0")));
}

namespace {
// 20261015 ZJH Q13c 评审：甲工位三个假算子节点「测」「二」「三」（乙照旧是远程）
Solution threeNodes() {
    Solution sol = twoStations();
    for (const char* sz : {"二", "三"}) {   // 20261015 ZJH 甲再加两个节点
        FlowNode node = sol.stations[0].flow.nodes[0];
        node.strName = QString::fromUtf8(sz);
        sol.stations[0].flow.nodes.push_back(node);
    }
    return sol;
}
}   // namespace

// 20261015 ZJH Q13c 评审 A-I1 / B-I1：方案里原来就撞着的，改名、删掉同组里的一项、给类型过时的项改名都放行；组变大照样拒
TEST_CASE("Q13c review: an existing clash does not block renames or removals; a stale type does not block a rename; a growing group is still refused") {
    QString strErr;
    // 20261015 ZJH ① 两项撞 REAL 第 0 位（手改文件）：给其中一项改名放行
    Solution sol = threeNodes();
    writeNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测")), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("x"), ExposeType::Real, 0)});
    writeNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("二")), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("y"), ExposeType::Real, 0)});
    CHECK_MESSAGE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("测"), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("z"), ExposeType::Real, 0)},
                                     &exposeRegistry(), &strErr), strErr.toStdString());
    // 20261015 ZJH 第三项再撞同一个位号：组变大，拒
    CHECK_FALSE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("三"), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("w"), ExposeType::Real, 0)},
                                   &exposeRegistry(), &strErr));
    // 20261015 ZJH ② 三项同名「X」：取消开放第一项放行（剩下两项原因文字里的「撞上的那一项」变了，也不算新问题）
    Solution sol2 = threeNodes();
    writeNodeExposes(*sol2.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测")), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("X"), ExposeType::Real, 0)});
    writeNodeExposes(*sol2.station(QStringLiteral("甲"))->flow.node(QStringLiteral("二")), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("X"), ExposeType::Real, 1)});
    writeNodeExposes(*sol2.station(QStringLiteral("甲"))->flow.node(QStringLiteral("三")), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("X"), ExposeType::Real, 2)});
    CHECK_MESSAGE(sol2.setNodeExposes(QStringLiteral("甲"), QStringLiteral("测"), {}, &exposeRegistry(), &strErr), strErr.toStdString());
    // 20261015 ZJH ③ 类型过时（ok 是布尔，写成了 REAL）：改名放行
    Solution sol3 = threeNodes();
    writeNodeExposes(*sol3.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测")), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("旧"), ExposeType::Real, 0)});
    CHECK_MESSAGE(sol3.setNodeExposes(QStringLiteral("甲"), QStringLiteral("测"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("新"), ExposeType::Real, 0)},
                                      &exposeRegistry(), &strErr), strErr.toStdString());
    // 20261015 ZJH 新加一个类型不对的项照样拒
    CHECK_FALSE(sol3.setNodeExposes(QStringLiteral("甲"), QStringLiteral("二"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("又"), ExposeType::Real, 1)},
                                    &exposeRegistry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("对不上")));
}

// 20261015 ZJH Q13c 评审 A-Q5 / A-M5 / V21：位号 0–255；同一节点同一引用开放两次拒；引用去首尾空白
TEST_CASE("Q13c review: slots stay within 0-255, the same reference cannot be exposed twice on one node, references are trimmed") {
    Solution sol = threeNodes();
    QString strErr;
    CHECK_FALSE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("测"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, kExposeMaxSlot + 1)},
                                   &exposeRegistry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("255")));
    CHECK(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("测"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, kExposeMaxSlot)},
                             &exposeRegistry(), &strErr));
    CHECK_FALSE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("二"), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("a"), ExposeType::Bool, 0),
                                                                               item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("b"), ExposeType::Bool, 1)},
                                   &exposeRegistry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("同一个")));
    CHECK(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("三"), {item(ExposeKind::Result, QStringLiteral("  score  "), QStringLiteral("得分"), ExposeType::Real, 0)},
                             &exposeRegistry(), &strErr));
    CHECK(readNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("三"))).value(0).strRef == QStringLiteral("score"));
    // 20261015 ZJH 手改文件写出的 300 号位：核对点名
    Solution sol2 = threeNodes();
    writeNodeExposes(*sol2.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测")), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("远"), ExposeType::Bool, 300)});
    const QVector<ExposeProblem> vecP = checkExposes(sol2, collectExposes(sol2), &exposeRegistry());
    REQUIRE(vecP.size() == 1);
    CHECK(vecP[0].eKind == ExposeProblemKind::SlotRange);
}

// 20261015 ZJH Q13c 评审 V3–V11 / A-M2 / A-M3：抄值的边界
TEST_CASE("Q13c review capture: non-finite numbers, lower bounds, exact-size strings, empty lists, and the item's identity copied into the value") {
    using namespace quartz::vision::exposeflag;
    ResultTable table;   // 20261015 ZJH 一轮的结果表
    table.setScalar(QStringLiteral("测"), QStringLiteral("nan"), {qQNaN()});
    table.setScalar(QStringLiteral("测"), QStringLiteral("inf"), {qInf()});
    table.setScalar(QStringLiteral("测"), QStringLiteral("neg"), {-40000});
    table.setScalar(QStringLiteral("测"), QStringLiteral("negbig"), {-1e40});
    table.setScalar(QStringLiteral("测"), QStringLiteral("short"), {QStringLiteral("ab")});
    table.setScalar(QStringLiteral("测"), QStringLiteral("exact"), {QString(32, QLatin1Char('a'))});   // 20261015 ZJH 恰好 32 字节
    table.setScalar(QStringLiteral("测"), QStringLiteral("empty"), {});
    const auto cap = [&](const char* szRef, ExposeType eType, int nSlot = 0) {   // 20261015 ZJH 抄一项
        ExposeItem it = item(ExposeKind::Result, QString::fromLatin1(szRef), QString::fromLatin1(szRef), eType, nSlot);
        it.strNode = QStringLiteral("测");
        return captureExposedValue(it, table);
    };
    ExposedValue v = cap("nan", ExposeType::DInt);
    CHECK((v.nFlags & kNotConvertible) != 0);
    CHECK((v.nFlags & kValid) == 0);
    v = cap("nan", ExposeType::Real);
    CHECK((v.nFlags & kNotConvertible) != 0);
    CHECK((v.nFlags & kValid) == 0);
    v = cap("nan", ExposeType::Bool);
    CHECK((v.nFlags & kNotConvertible) != 0);
    v = cap("inf", ExposeType::Real);                 // 20261015 ZJH 正无穷：钳到 FLT_MAX、标越界、有效
    CHECK((v.nFlags & kOutOfRange) != 0);
    CHECK((v.nFlags & kValid) != 0);
    CHECK(v.value.toFloat() == FLT_MAX);
    v = cap("inf", ExposeType::DInt);
    CHECK((v.nFlags & kNotConvertible) != 0);
    v = cap("neg", ExposeType::Int);                  // 20261015 ZJH 16 位下界
    CHECK(v.value.toInt() == -32768);
    CHECK((v.nFlags & kOutOfRange) != 0);
    v = cap("negbig", ExposeType::Real);              // 20261015 ZJH 负越界：钳到 -FLT_MAX
    CHECK(v.value.toFloat() == -FLT_MAX);
    CHECK((v.nFlags & kOutOfRange) != 0);
    v = cap("short", ExposeType::String);             // 20261015 ZJH 短字符串：不标截断
    CHECK(v.nFlags == (kValid | kComputed));
    v = cap("exact", ExposeType::String);             // 20261015 ZJH 恰好 32 字节：不截
    CHECK((v.nFlags & kTruncated) == 0);
    CHECK(v.value.toString().size() == 32);
    v = cap("empty", ExposeType::Real);               // 20261015 ZJH 跑了、空列表：算了、没有值
    CHECK(v.nFlags == (kComputed | kEmpty));
    CHECK_FALSE(v.value.isValid());
    v = cap("short", ExposeType::String, 7);          // 20261015 ZJH 名字、类型、位号、节点、引用都带进值里
    CHECK(v.nSlot == 7);
    CHECK(v.eType == ExposeType::String);
    CHECK(v.strName == QStringLiteral("short"));
    CHECK(v.strNode == QStringLiteral("测"));
    CHECK(v.strRef == QStringLiteral("short"));
}

// 20261015 ZJH Q13c 评审 V12–V14 / V16 / V18 / V20：坏项形状、与锁定参数同名的结果、审计文字、空名兜底
TEST_CASE("Q13c review: broken item shapes are skipped; a result named like a locked parameter is fine; audit text keeps kinds and percent signs; a blank base name falls back") {
    FlowNode node;
    node.strName = QStringLiteral("测");
    QJsonArray arr;
    arr.push_back(QJsonObject{{QStringLiteral("kind"), QStringLiteral("result")}, {QStringLiteral("ref"), QStringLiteral("ok")},
                              {QStringLiteral("name"), QStringLiteral("缺位号")}, {QStringLiteral("type"), QStringLiteral("BOOL")}});   // 20261015 ZJH 缺 slot 键
    arr.push_back(QJsonObject{{QStringLiteral("kind"), QStringLiteral("both")}, {QStringLiteral("ref"), QStringLiteral("ok")},
                              {QStringLiteral("name"), QStringLiteral("怪种类")}, {QStringLiteral("type"), QStringLiteral("BOOL")}, {QStringLiteral("slot"), 0}});   // 20261015 ZJH 认不得的种类
    arr.push_back(QJsonObject{{QStringLiteral("kind"), QStringLiteral("result")}, {QStringLiteral("name"), QStringLiteral("缺引用")},
                              {QStringLiteral("type"), QStringLiteral("BOOL")}, {QStringLiteral("slot"), 0}});   // 20261015 ZJH 缺引用
    node.extra.insert(QLatin1String(kExposeKey), arr);
    CHECK(readNodeExposes(node).isEmpty());
    // 20261015 ZJH 结果「flag」与锁定的参数「flag」同名：结果不报锁定
    Solution sol = twoStations();
    FlowNode& n = *sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测"));
    n.extra.insert(QLatin1String(kLockedParamsKey), QJsonArray{QStringLiteral("ok")});
    writeNodeExposes(n, {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 0)});
    CHECK(checkExposes(sol, collectExposes(sol), &exposeRegistry()).isEmpty());
    // 20261015 ZJH 审计文字：种类字、名字里的 %2 不被替换
    const QString strAudit = exposesAuditText({item(ExposeKind::Param, QStringLiteral("gain"), QStringLiteral("比例%2"), ExposeType::Real, 4),
                                               item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("找到"), ExposeType::Bool, 0)});
    CHECK(strAudit.contains(QStringLiteral("比例%2（参数 REAL#4 ← gain）")));
    CHECK(strAudit.contains(QStringLiteral("找到（结果 BOOL#0 ← ok）")));
    CHECK(uniqueExposeName({}, QStringLiteral("   ")) == QStringLiteral("开放项"));
}

// 20261015 ZJH Q13c 评审 A-Q3 / A-Q1 / B-I4 / A-M1：没跑成的节点、按运行流程筛、换流程丢掉的、读不了的计数
TEST_CASE("Q13c review: failed nodes lose validity, lists are filtered to the runner's flow, lost exposes are found, unreadable items are counted") {
    using namespace quartz::vision::exposeflag;
    QVector<ExposeItem> vecItems{item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("a"), ExposeType::Bool, 0),
                                 item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("b"), ExposeType::Bool, 1),
                                 item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("c"), ExposeType::Bool, 2)};
    vecItems[0].strNode = QStringLiteral("坏");
    vecItems[1].strNode = QStringLiteral("没找到");
    vecItems[2].strNode = QStringLiteral("没跑");
    QVector<ExposedValue> vecValues(3);
    for (ExposedValue& v : vecValues) v.nFlags = kValid | kComputed;
    markFailedNodeValues(vecValues, vecItems, {{QStringLiteral("坏"), ToolStatus::Failed}, {QStringLiteral("没找到"), ToolStatus::NotFound}});
    CHECK(vecValues[0].nFlags == (kComputed | kNodeFailed));
    CHECK(vecValues[1].nFlags == (kValid | kComputed));
    CHECK(vecValues[2].nFlags == (kValid | kComputed));
    // 20261015 ZJH 按运行流程筛：节点在且类型有这个字段的才留
    Solution sol = twoStations();
    QVector<ExposeItem> vecRun{item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("a"), ExposeType::Bool, 0),
                               item(ExposeKind::Result, QStringLiteral("nope"), QStringLiteral("b"), ExposeType::Bool, 1),
                               item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("c"), ExposeType::Bool, 2)};
    vecRun[0].strNode = QStringLiteral("测");
    vecRun[1].strNode = QStringLiteral("测");
    vecRun[2].strNode = QStringLiteral("改了名");
    const QVector<ExposeItem> vecKept = exposesRunnableOn(vecRun, sol.station(QStringLiteral("甲"))->flow, exposeRegistry());
    REQUIRE(vecKept.size() == 1);
    CHECK(vecKept[0].strName == QStringLiteral("a"));
    // 20261015 ZJH 换流程丢掉的：删掉的节点上的项算丢；改名的节点（开放项跟着走）不算
    Flow before = sol.station(QStringLiteral("甲"))->flow;
    FlowNode second = before.nodes[0];
    second.strName = QStringLiteral("二");
    before.nodes.push_back(second);
    writeNodeExposes(before.nodes[0], {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("留"), ExposeType::Bool, 0)});
    writeNodeExposes(before.nodes[1], {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("丢"), ExposeType::Bool, 1)});
    Flow after = before;
    after.nodes.removeLast();                       // 20261015 ZJH 删掉「二」
    after.nodes[0].strName = QStringLiteral("测改");   // 20261015 ZJH 「测」改了名（附加键跟着走）
    const QVector<ExposeItem> vecLost = exposesLostBy(before, after);
    REQUIRE(vecLost.size() == 1);
    CHECK(vecLost[0].strName == QStringLiteral("丢"));
    // 20261015 ZJH 读不了的项计数
    QJsonArray arr = sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测"))->extra.value(QLatin1String(kExposeKey)).toArray();
    arr.push_back(QJsonObject{{QStringLiteral("kind"), QStringLiteral("result")}, {QStringLiteral("ref"), QStringLiteral("ok")},
                              {QStringLiteral("name"), QStringLiteral("将来")}, {QStringLiteral("type"), QStringLiteral("LREAL")}, {QStringLiteral("slot"), 0}});
    sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("测"))->extra.insert(QLatin1String(kExposeKey), arr);
    CHECK(countUnreadableExposes(sol) == 1);
}

// 20261015 ZJH Q13c 评审 B-I4：换流程删掉了挂着开放项的节点——方案另记一条「开放 工位」审计，说清随节点一起没了
TEST_CASE("Q13c review replaceFlow: deleting a node that carries expose marks leaves an audit line naming them") {
    ExposeAuditCapture cap;
    Solution sol = threeNodes();
    writeNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("二")), {item(ExposeKind::Result, QStringLiteral("ok"), QStringLiteral("随节点走"), ExposeType::Bool, 0)});
    Flow flow = sol.station(QStringLiteral("甲"))->flow;
    flow.nodes.remove(1);   // 20261015 ZJH 删掉「二」
    QString strErr;
    REQUIRE_MESSAGE(sol.replaceFlow(QStringLiteral("甲"), flow, exposeRegistry(), &strErr), strErr.toStdString());
    const QStringList lst = cap.auditLines(QStringLiteral("开放 甲"));
    REQUIRE(lst.size() == 1);
    CHECK(lst[0].contains(QStringLiteral("随节点走")));
    CHECK(lst[0].contains(QStringLiteral("节点删了")));
}

// 20261015 ZJH Q13c 变异 S09：手改文件留下位号 300 的一项——改名时照样不许写回超范围的位号（核对把它当「原来就有的问题」放行，写入这一道挡住）；改回范围内才放行
TEST_CASE("Q13c mutation S09: setNodeExposes never writes a slot above 255, even for an item already out of range") {
    Solution sol = threeNodes();
    writeNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("二")), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("越界"), ExposeType::Real, 300)});
    QString strErr;
    CHECK_FALSE(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("二"), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("越界改名"), ExposeType::Real, 300)}, &exposeRegistry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("0–255")));
    CHECK(readNodeExposes(*sol.station(QStringLiteral("甲"))->flow.node(QStringLiteral("二"))).value(0).strName == QStringLiteral("越界"));   // 20261015 ZJH 没写
    CHECK(sol.setNodeExposes(QStringLiteral("甲"), QStringLiteral("二"), {item(ExposeKind::Result, QStringLiteral("score"), QStringLiteral("越界改名"), ExposeType::Real, 5)}, &exposeRegistry(), &strErr));
}
