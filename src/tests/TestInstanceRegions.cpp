// 20260928 ZJH ⑤b 逐个检测区（设计修订 v2 R2，Ruling ⑤b-a…d）：谁在区里、区里有什么问题、执行顺序。
// 用真实插件的规格与输出字段（PluginHost 装 build 下的 DLL），与体检同一份类型信息（instanceTypeInfoFor）
#include <doctest/doctest.h>

#include "InstanceRegions.h"
#include "PluginHost.h"
#include "ToolRegistry.h"

#include <QCoreApplication>

using namespace quartz;
using namespace quartz::vision;

namespace {

ToolRegistry& reg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

FlowNode mk(const QString& strName, const QString& strType, const QVariantMap& mapParams = {}) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    for (auto it = mapParams.cbegin(); it != mapParams.cend(); ++it) n.params.set(it.key(), it.value());
    return n;
}
void link(Flow& f, const QString& a, const QString& b) { f.edges << FlowEdge{a, b}; }

InstanceRegions regionsOf(const Flow& f) {
    QString strErr;
    const QStringList lstTopo = Flow::topoOrder(f, &strErr);
    REQUIRE(lstTopo.size() == f.nodes.size());
    return computeInstanceRegions(f, lstTopo, instanceTypeInfoFor(reg()));
}
int countIssues(const InstanceRegions& r, InstanceIssueCode code, const QString& strNode = QString()) {
    int n = 0;
    for (const InstanceIssue& i : r.vecIssues) {
        if (i.code == code && (strNode.isEmpty() || i.strNode == strNode)) ++n;
    }
    return n;
}
QString dump(const InstanceRegions& r) {
    QStringList lst;
    for (const InstanceIssue& i : r.vecIssues) lst << QStringLiteral("%1/%2:%3").arg(i.strNode, i.strKey, i.strText);
    return lst.join(QStringLiteral(" | "));
}
QVariantMap src(int nMatches = 6, const QString& strSort = QStringLiteral("row")) {
    return {{QStringLiteral("perInstance"), true}, {QStringLiteral("numMatches"), nMatches}, {QStringLiteral("sortBy"), strSort}};
}

// 图像源 → 形状匹配（逐个）→ 卡尺 → 找圆 → 几何运算（卡尺, 找圆）→ 判定 → PLC写（判定.ok）
Flow typical() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(QStringLiteral("找圆"), QStringLiteral("FindCircle"))
            << mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc"), {{QStringLiteral("nodeA"), QStringLiteral("卡尺")}, {QStringLiteral("nodeB"), QStringLiteral("找圆")}})
            << mk(QStringLiteral("判定"), QStringLiteral("Judge"), {{QStringLiteral("rule1Agg"), QStringLiteral("all")}, {QStringLiteral("rule1Left"), QStringLiteral("几何运算.distance")}})
            << mk(QStringLiteral("PLC写"), QStringLiteral("PlcWrite"), {{QStringLiteral("rows"), QStringLiteral("[{\"key\":\"判定.ok\",\"addr\":100}]")}});
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("找圆"));
    link(f, QStringLiteral("找圆"), QStringLiteral("几何运算"));
    link(f, QStringLiteral("几何运算"), QStringLiteral("判定"));
    link(f, QStringLiteral("判定"), QStringLiteral("PLC写"));
    return f;
}

}   // namespace

TEST_CASE("⑤b 逐个检测区: 没开逐个检测的方案——没有区、执行顺序与拓扑序逐字相同") {
    Flow f = typical();
    f.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("perInstance"), false);
    QString strErr;
    const QStringList lstTopo = Flow::topoOrder(f, &strErr);
    const InstanceRegions r = computeInstanceRegions(f, lstTopo, instanceTypeInfoFor(reg()));
    CHECK(r.vecRegions.isEmpty());
    CHECK(r.mapRegionOf.isEmpty());
    CHECK(r.vecIssues.isEmpty());
    CHECK(r.lstOrder == lstTopo);
}

TEST_CASE("⑤b 逐个检测区: 典型流程——跟随基准的卡尺 / 找圆 + 读它们的几何运算进区；判定、PLC 写不进；合法、区内连续") {
    const InstanceRegions r = regionsOf(typical());
    REQUIRE(r.vecRegions.size() == 1);
    const InstanceRegion& rg = r.vecRegions.first();
    CHECK(rg.strSource == QStringLiteral("形状匹配"));
    CHECK(rg.lstMembers == QStringList({QStringLiteral("卡尺"), QStringLiteral("找圆"), QStringLiteral("几何运算")}));
    CHECK_MESSAGE(rg.bValid, dump(r).toStdString());
    CHECK(r.mapRegionOf.value(QStringLiteral("几何运算")) == QStringLiteral("形状匹配"));
    CHECK_FALSE(r.mapRegionOf.contains(QStringLiteral("判定")));
    CHECK_FALSE(r.mapRegionOf.contains(QStringLiteral("PLC写")));
    CHECK(countIssues(r, InstanceIssueCode::OutputReads) == 0);   // PLC 写读的是判定.ok（区外），合法
    CHECK(r.regionOf(QStringLiteral("形状匹配")) == &r.vecRegions.first());
    CHECK(r.regionOf(QStringLiteral("卡尺")) == nullptr);
}

TEST_CASE("Q16a review A1 instance regions: fit points reading the source's whole point lists stays outside; reading an in-region blob joins the region") {
    // 20261021 ZJH 图像源 → 形状匹配（逐个）→ 斑点（跟随基准，区内）→ 点集拟合·区内（读斑点）；形状匹配 → 点集拟合·PCD（读源的 rows / cols 整份）
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
            << mk(QStringLiteral("斑点"), QStringLiteral("Blob"))
            << mk(QStringLiteral("点集拟合区内"), QStringLiteral("FitPoints"), {{QStringLiteral("pointsFrom"), QStringLiteral("斑点")}})
            << mk(QStringLiteral("点集拟合PCD"), QStringLiteral("FitPoints"), {{QStringLiteral("pointsFrom"), QStringLiteral("形状匹配")}});
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("斑点"));
    link(f, QStringLiteral("斑点"), QStringLiteral("点集拟合区内"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("点集拟合PCD"));
    const InstanceRegions r = regionsOf(f);
    REQUIRE(r.vecRegions.size() == 1);
    CHECK(r.vecRegions.first().lstMembers == QStringList({QStringLiteral("斑点"), QStringLiteral("点集拟合区内")}));
    CHECK_FALSE(r.mapRegionOf.contains(QStringLiteral("点集拟合PCD")));   // 20261021 ZJH 直接读源的整份列表：不逐个跑（逐个跑会拟合 N 遍同一个圆）
    CHECK_MESSAGE(r.vecRegions.first().bValid, dump(r).toStdString());
}

TEST_CASE("⑤b 逐个检测区: 源与区之间夹着不发基准的节点（整图预处理），跟随基准的节点照样进区；预处理自己不进") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
            << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"), {{QStringLiteral("imageFrom"), QStringLiteral("预处理.image")}});
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("预处理"));
    link(f, QStringLiteral("预处理"), QStringLiteral("卡尺"));
    const InstanceRegions r = regionsOf(f);
    REQUIRE(r.vecRegions.size() == 1);
    CHECK(r.vecRegions.first().lstMembers == QStringList({QStringLiteral("卡尺")}));
    CHECK_MESSAGE(r.vecRegions.first().bValid, dump(r).toStdString());
    // 执行顺序：预处理在区之前（卡尺读它的图，每个都读同一张）
    CHECK(r.lstOrder.indexOf(QStringLiteral("预处理")) < r.lstOrder.indexOf(QStringLiteral("卡尺")));
}

TEST_CASE("⑤b 逐个检测区: 夹心吸收——卡尺（区）→ 二值化 → 斑点（区），可逐个跑的二值化吸进区（Ruling ⑤b-d）") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(QStringLiteral("二值化"), QStringLiteral("Binarize"))
            << mk(QStringLiteral("斑点"), QStringLiteral("Blob"), {{QStringLiteral("imageFrom"), QStringLiteral("二值化.image")}});
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("二值化"));
    link(f, QStringLiteral("二值化"), QStringLiteral("斑点"));
    const InstanceRegions r = regionsOf(f);
    REQUIRE(r.vecRegions.size() == 1);
    CHECK(r.vecRegions.first().lstMembers == QStringList({QStringLiteral("卡尺"), QStringLiteral("二值化"), QStringLiteral("斑点")}));
    CHECK_MESSAGE(r.vecRegions.first().bValid, dump(r).toStdString());
}

TEST_CASE("⑤b 逐个检测区: 判定夹在两个区内节点之间——报「夹在中间」、区不合法（运行期不展开）、顺序退回拓扑序") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"))
            << mk(QStringLiteral("找圆"), QStringLiteral("FindCircle"));
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    link(f, QStringLiteral("判定"), QStringLiteral("找圆"));
    QString strErr;
    const QStringList lstTopo = Flow::topoOrder(f, &strErr);
    const InstanceRegions r = computeInstanceRegions(f, lstTopo, instanceTypeInfoFor(reg()));
    REQUIRE(r.vecRegions.size() == 1);
    CHECK(r.vecRegions.first().lstMembers == QStringList({QStringLiteral("卡尺"), QStringLiteral("找圆")}));   // 找圆的基准经判定接力自形状匹配
    CHECK(countIssues(r, InstanceIssueCode::Between, QStringLiteral("判定")) == 1);
    CHECK_FALSE(r.vecRegions.first().bValid);
    CHECK(r.vecRegions.first().strFirstError.contains(QStringLiteral("排不出先后")));
    // 20260930 ZJH P6h：运行期那份不带「逐个检测：」前缀、主语是持有者名（两处「本节点」都换）；面板那份带前缀、自称「本节点」。
    // 两份在产生处各拼一次（原来运行期那份由面板那份按中文截字得来）——中文下与原来逐字相同
    CHECK(r.vecRegions.first().strFirstError.startsWith(QStringLiteral("『判定』不在逐个检测里，却接在逐个的『卡尺』后面")));
    CHECK(r.vecRegions.first().strFirstError.contains(QStringLiteral("——把『判定』挪到逐个检测后面")));
    CHECK_FALSE(r.vecRegions.first().strFirstError.contains(QStringLiteral("本节点")));
    bool bPanelOk = false;   // 挂在判定上的「夹在中间」：面板那份
    for (const InstanceIssue& is : r.vecIssues) {
        if (is.code == InstanceIssueCode::Between && is.strNode == QStringLiteral("判定")) {
            bPanelOk = is.strText.startsWith(QStringLiteral("逐个检测：本节点不在逐个检测里")) && is.strText.contains(QStringLiteral("——把本节点挪到"));
        }
    }
    CHECK(bPanelOk);
    CHECK(r.mapRegionOf.isEmpty());   // 不合法的区不进成员表（字段照原声明看）
    CHECK(r.lstOrder == lstTopo);
}

TEST_CASE("⑤b 逐个检测区: 执行顺序——拓扑序里区内节点被别的节点隔开时，收缩后区内连续") {
    // 同一层按名字排：形状匹配之后就绪的是「卡尺」「尺寸判定」，卡尺(U+5361) 先；卡尺之后就绪「找圆」「尺寸判定」，尺(U+5C3A) < 找(U+627E) → 拓扑序把判定插在两个区内节点之间
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(QStringLiteral("找圆"), QStringLiteral("FindCircle"))
            << mk(QStringLiteral("尺寸判定"), QStringLiteral("Judge"), {{QStringLiteral("rule1Left"), QStringLiteral("形状匹配.count")}});
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("找圆"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("尺寸判定"));
    QString strErr;
    const QStringList lstTopo = Flow::topoOrder(f, &strErr);
    REQUIRE(lstTopo.indexOf(QStringLiteral("尺寸判定")) == lstTopo.indexOf(QStringLiteral("卡尺")) + 1);   // 前提：拓扑序确实隔开了
    const InstanceRegions r = computeInstanceRegions(f, lstTopo, instanceTypeInfoFor(reg()));
    REQUIRE(r.vecRegions.size() == 1);
    CHECK(r.vecRegions.first().lstMembers == QStringList({QStringLiteral("卡尺"), QStringLiteral("找圆")}));   // 只读 count 的判定不进区
    CHECK_MESSAGE(r.vecRegions.first().bValid, dump(r).toStdString());
    const qsizetype nCaliper = r.lstOrder.indexOf(QStringLiteral("卡尺"));   // 20260929 ZJH 卡尺在出队顺序里的下标
    CHECK(r.lstOrder.indexOf(QStringLiteral("找圆")) == nCaliper + 1);
    CHECK(r.lstOrder.size() == lstTopo.size());
    // 出队键取区内成员在拓扑序里的最小下标（扰动最小）：区（卡尺 = 下标 2）排在判定（下标 3）前面
    CHECK(r.lstOrder.indexOf(QStringLiteral("尺寸判定")) > r.lstOrder.indexOf(QStringLiteral("找圆")));
}

TEST_CASE("⑤b 逐个检测区: 基准来自区内位置修正（位置修正读源、自己发基准）的跟随者也进区") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
            << mk(QStringLiteral("位置修正"), QStringLiteral("Fixture"), {{QStringLiteral("nodeA"), QStringLiteral("形状匹配")}})
            << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("位置修正"));
    link(f, QStringLiteral("位置修正"), QStringLiteral("卡尺"));   // 卡尺的基准发出者是位置修正（区内），不是形状匹配
    const InstanceRegions r = regionsOf(f);
    REQUIRE(r.vecRegions.size() == 1);
    CHECK(r.vecRegions.first().lstMembers == QStringList({QStringLiteral("位置修正"), QStringLiteral("卡尺")}));
    CHECK_MESSAGE(r.vecRegions.first().bValid, dump(r).toStdString());
}

TEST_CASE("⑤b 逐个检测区: 区外读区里的图 / 区外 PLC 写与发送结果读区里的字段 / 区外非后代经 nodeA 读区内——都是错误") {
    Flow f = typical();
    // 几何校正跟随基准进区；一个不在形状匹配后面的 OCR 读它的图
    f.nodes << mk(QStringLiteral("几何校正"), QStringLiteral("Rectify")) << mk(QStringLiteral("OCR"), QStringLiteral("Ocr"), {{QStringLiteral("imageFrom"), QStringLiteral("几何校正.image")}})
            << mk(QStringLiteral("发送结果"), QStringLiteral("SendResult"), {{QStringLiteral("template"), QStringLiteral("{卡尺.value}")}})
            << mk(QStringLiteral("换算"), QStringLiteral("PixelToPhysical"), {{QStringLiteral("nodeA"), QStringLiteral("卡尺")}});
    link(f, QStringLiteral("形状匹配"), QStringLiteral("几何校正"));
    link(f, QStringLiteral("图像源"), QStringLiteral("OCR"));
    link(f, QStringLiteral("判定"), QStringLiteral("发送结果"));
    link(f, QStringLiteral("图像源"), QStringLiteral("换算"));
    f.node(QStringLiteral("PLC写"))->params.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"找圆.radius\",\"addr\":100}]"));
    const InstanceRegions r = regionsOf(f);
    CHECK_MESSAGE(countIssues(r, InstanceIssueCode::ImageOut, QStringLiteral("OCR")) == 1, dump(r).toStdString());
    CHECK(countIssues(r, InstanceIssueCode::OutputReads, QStringLiteral("PLC写")) == 1);
    CHECK(countIssues(r, InstanceIssueCode::OutputReads, QStringLiteral("发送结果")) == 1);
    CHECK(countIssues(r, InstanceIssueCode::NotDownstream, QStringLiteral("换算")) == 1);
    REQUIRE(r.vecRegions.size() == 1);
    CHECK_FALSE(r.vecRegions.first().bValid);
    // 判定读区里的字段（多值取法）是正常用法，不报
    for (const InstanceIssue& i : r.vecIssues) CHECK(i.strNode != QStringLiteral("判定"));
}

TEST_CASE("⑤b 逐个检测区: 嵌套、重叠、多区收缩成环——都是错误，涉及的区都不合法") {
    SUBCASE("嵌套：二级匹配也开了逐个检测、又跟着一级的基准") {
        Flow f;
        QVariantMap mapInner = src();
        mapInner.insert(QStringLiteral("searchMode"), QStringLiteral("roi"));   // 指定区域搜索：跟随上游基准
        f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("一级"), QStringLiteral("ShapeMatch"), src())
                << mk(QStringLiteral("二级"), QStringLiteral("ShapeMatch"), mapInner) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
        link(f, QStringLiteral("图像源"), QStringLiteral("一级"));
        link(f, QStringLiteral("一级"), QStringLiteral("二级"));
        link(f, QStringLiteral("二级"), QStringLiteral("卡尺"));
        const InstanceRegions r = regionsOf(f);
        CHECK_MESSAGE(countIssues(r, InstanceIssueCode::Nested, QStringLiteral("二级")) >= 1, dump(r).toStdString());
        for (const InstanceRegion& rg : r.vecRegions) CHECK_FALSE(rg.bValid);
        CHECK(r.mapRegionOf.isEmpty());
    }
    SUBCASE("重叠：几何运算同时读两个源各自区里的节点") {
        Flow f;
        f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("匹配1"), QStringLiteral("ShapeMatch"), src())
                << mk(QStringLiteral("匹配2"), QStringLiteral("NccMatch"), src()) << mk(QStringLiteral("卡尺1"), QStringLiteral("Caliper"))
                << mk(QStringLiteral("卡尺2"), QStringLiteral("Caliper"))
                << mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc"), {{QStringLiteral("nodeA"), QStringLiteral("卡尺1")}, {QStringLiteral("nodeB"), QStringLiteral("卡尺2")}});
        link(f, QStringLiteral("图像源"), QStringLiteral("匹配1"));
        link(f, QStringLiteral("图像源"), QStringLiteral("匹配2"));
        link(f, QStringLiteral("匹配1"), QStringLiteral("卡尺1"));
        link(f, QStringLiteral("匹配2"), QStringLiteral("卡尺2"));
        link(f, QStringLiteral("卡尺1"), QStringLiteral("几何运算"));
        link(f, QStringLiteral("卡尺2"), QStringLiteral("几何运算"));
        const InstanceRegions r = regionsOf(f);
        CHECK_MESSAGE(countIssues(r, InstanceIssueCode::Overlap, QStringLiteral("几何运算")) >= 1, dump(r).toStdString());
        REQUIRE(r.vecRegions.size() == 2);
        CHECK_FALSE(r.vecRegions[0].bValid);
        CHECK_FALSE(r.vecRegions[1].bValid);
    }
    SUBCASE("多区成环：a1→b1 且 b2→a2（b1 的首前驱是匹配2、a2 的首前驱是匹配1）") {
        Flow f;
        f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("匹配1"), QStringLiteral("ShapeMatch"), src())
                << mk(QStringLiteral("匹配2"), QStringLiteral("NccMatch"), src()) << mk(QStringLiteral("a1"), QStringLiteral("Caliper"))
                << mk(QStringLiteral("a2"), QStringLiteral("Caliper")) << mk(QStringLiteral("b1"), QStringLiteral("Caliper")) << mk(QStringLiteral("b2"), QStringLiteral("Caliper"));
        link(f, QStringLiteral("图像源"), QStringLiteral("匹配1"));
        link(f, QStringLiteral("图像源"), QStringLiteral("匹配2"));
        link(f, QStringLiteral("匹配1"), QStringLiteral("a1"));
        link(f, QStringLiteral("匹配1"), QStringLiteral("a2"));   // a2 的首前驱：匹配1
        link(f, QStringLiteral("匹配2"), QStringLiteral("b1"));   // b1 的首前驱：匹配2
        link(f, QStringLiteral("匹配2"), QStringLiteral("b2"));
        link(f, QStringLiteral("a1"), QStringLiteral("b1"));      // 区1 → 区2
        link(f, QStringLiteral("b2"), QStringLiteral("a2"));      // 区2 → 区1
        const InstanceRegions r = regionsOf(f);
        REQUIRE(r.vecRegions.size() == 2);
        CHECK(r.vecRegions[0].lstMembers.size() == 2);
        CHECK(r.vecRegions[1].lstMembers.size() == 2);
        CHECK_MESSAGE(countIssues(r, InstanceIssueCode::MultiCycle) == 2, dump(r).toStdString());
        CHECK_FALSE(r.vecRegions[0].bValid);
        CHECK_FALSE(r.vecRegions[1].bValid);
        CHECK(r.lstOrder.size() == f.nodes.size());   // 退回拓扑序，方案照样能跑
    }
}

TEST_CASE("⑤b 逐个检测区: 源与区之间的条件读源的逐个字段是错误；读与个无关的值不报；区内有不能逐个跑的节点是错误") {
    SUBCASE("条件读 形状匹配.templateName（多模板分流）") {
        Flow f;
        f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
                << mk(QStringLiteral("正面"), QStringLiteral("Condition"), {{QStringLiteral("source"), QStringLiteral("形状匹配.templateName")}, {QStringLiteral("op"), QStringLiteral("equals")}})
                << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
        link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
        link(f, QStringLiteral("形状匹配"), QStringLiteral("正面"));
        link(f, QStringLiteral("正面"), QStringLiteral("卡尺"));
        const InstanceRegions r = regionsOf(f);
        CHECK_MESSAGE(countIssues(r, InstanceIssueCode::GateReadsSource, QStringLiteral("正面")) == 1, dump(r).toStdString());
        REQUIRE(r.vecRegions.size() == 1);
        CHECK(r.vecRegions.first().lstMembers == QStringList({QStringLiteral("卡尺")}));
        CHECK_FALSE(r.vecRegions.first().bValid);
    }
    SUBCASE("条件读 形状匹配.count（与个无关）：合法") {
        Flow f;
        f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
                << mk(QStringLiteral("满盘"), QStringLiteral("Condition"), {{QStringLiteral("source"), QStringLiteral("形状匹配.count")}, {QStringLiteral("op"), QStringLiteral("isTrue")}})
                << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));
        link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
        link(f, QStringLiteral("形状匹配"), QStringLiteral("满盘"));
        link(f, QStringLiteral("满盘"), QStringLiteral("卡尺"));
        const InstanceRegions r = regionsOf(f);
        CHECK(countIssues(r, InstanceIssueCode::GateReadsSource) == 0);
        REQUIRE(r.vecRegions.size() == 1);
        CHECK_MESSAGE(r.vecRegions.first().bValid, dump(r).toStdString());
    }
    SUBCASE("差分比对跟着源的位置（按基准摆正）") {
        Flow f;
        f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
                << mk(QStringLiteral("差分"), QStringLiteral("VariationCompare"), {{QStringLiteral("alignByBase"), true}});
        link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
        link(f, QStringLiteral("形状匹配"), QStringLiteral("差分"));
        const InstanceRegions r = regionsOf(f);
        CHECK_MESSAGE(countIssues(r, InstanceIssueCode::CannotPerInstance, QStringLiteral("差分")) == 1, dump(r).toStdString());
    }
    SUBCASE("帧平均 ≥ 2 的预处理读区里的图") {
        Flow f;
        f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
                << mk(QStringLiteral("几何校正"), QStringLiteral("Rectify"))
                << mk(QStringLiteral("平均"), QStringLiteral("Preprocess"), {{QStringLiteral("imageFrom"), QStringLiteral("几何校正.image")}, {QStringLiteral("frameAvg"), 3}});
        link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
        link(f, QStringLiteral("形状匹配"), QStringLiteral("几何校正"));
        link(f, QStringLiteral("几何校正"), QStringLiteral("平均"));
        const InstanceRegions r = regionsOf(f);
        CHECK_MESSAGE(countIssues(r, InstanceIssueCode::CannotPerInstance, QStringLiteral("平均")) == 1, dump(r).toStdString());
        // 帧平均 1 的同一个节点可以逐个跑、进区
        f.node(QStringLiteral("平均"))->params.set(QStringLiteral("frameAvg"), 1);
        const InstanceRegions r2 = regionsOf(f);
        REQUIRE(r2.vecRegions.size() == 1);
        CHECK(r2.vecRegions.first().lstMembers.contains(QStringLiteral("平均")));
        CHECK(countIssues(r2, InstanceIssueCode::CannotPerInstance) == 0);
    }
    SUBCASE("深度学习节点：矩形框跟着各件的基准进区，全图不读基准、不进区（P7-g）") {
        Flow f;
        f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src())
                << mk(QStringLiteral("分类"), QStringLiteral("DlClassify"));
        link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
        link(f, QStringLiteral("形状匹配"), QStringLiteral("分类"));
        const InstanceRegions r = regionsOf(f);   // 缺省全图：不读基准，不进区（在外面对整图只跑一次），也不报错
        REQUIRE(r.vecRegions.size() == 1);
        CHECK_FALSE(r.vecRegions.first().lstMembers.contains(QStringLiteral("分类")));
        CHECK_MESSAGE(countIssues(r, InstanceIssueCode::CannotPerInstance) == 0, dump(r).toStdString());
        // 矩形框跟着各件的基准：可以逐个跑、进区
        f.node(QStringLiteral("分类"))->params.set(QStringLiteral("region"), QStringLiteral("rect"));
        const InstanceRegions r2 = regionsOf(f);
        REQUIRE(r2.vecRegions.size() == 1);
        CHECK(r2.vecRegions.first().lstMembers.contains(QStringLiteral("分类")));
        CHECK(countIssues(r2, InstanceIssueCode::CannotPerInstance) == 0);
    }
}

TEST_CASE("⑤b 逐个检测区: 提醒——区是空的、查找个数 1 / 0、按分数排、区内位置修正开了上限") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), src(1, QStringLiteral("score")));
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    InstanceRegions r = regionsOf(f);
    CHECK(countIssues(r, InstanceIssueCode::EmptyRegion, QStringLiteral("形状匹配")) == 1);
    CHECK(countIssues(r, InstanceIssueCode::SingleMatch, QStringLiteral("形状匹配")) == 1);
    CHECK(countIssues(r, InstanceIssueCode::SortByScore, QStringLiteral("形状匹配")) == 1);
    for (const InstanceIssue& i : r.vecIssues) CHECK_FALSE(i.bError);   // 全是提醒
    REQUIRE(r.vecRegions.size() == 1);
    CHECK(r.vecRegions.first().bValid);   // 提醒不让区不合法
    f.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("numMatches"), 0);
    f.node(QStringLiteral("形状匹配"))->params.set(QStringLiteral("sortBy"), QStringLiteral("row"));
    r = regionsOf(f);
    CHECK(countIssues(r, InstanceIssueCode::FindAll, QStringLiteral("形状匹配")) == 1);
    CHECK(countIssues(r, InstanceIssueCode::SortByScore) == 0);
    // 区内位置修正开了偏移上限
    f.nodes << mk(QStringLiteral("位置修正"), QStringLiteral("Fixture"), {{QStringLiteral("nodeA"), QStringLiteral("形状匹配")}, {QStringLiteral("shiftMax"), 2.0}});
    link(f, QStringLiteral("形状匹配"), QStringLiteral("位置修正"));
    r = regionsOf(f);
    CHECK_MESSAGE(countIssues(r, InstanceIssueCode::FixtureLimits, QStringLiteral("位置修正")) == 1, dump(r).toStdString());
    CHECK(countIssues(r, InstanceIssueCode::EmptyRegion) == 0);
}

TEST_CASE("⑤b 源的第 i 个视图: 三个匹配的视图表与输出声明两个方向对账；「逐个检测」开关缺省关、在专家档") {
    for (const QString& strType : {QStringLiteral("ShapeMatch"), QStringLiteral("NccMatch"), QStringLiteral("DeformableMatch")}) {
        INFO(strType.toStdString());
        CHECK(isInstanceSourceType(strType));
        const QVector<abi::FieldDesc> vecFields = reg().outputFields(strType);
        const QVector<QPair<QString, QString>>& vecView = instanceViewFields(strType);
        REQUIRE_FALSE(vecView.isEmpty());
        const auto fieldOf = [&vecFields](const QString& strName) -> const abi::FieldDesc* {
            for (const abi::FieldDesc& fd : vecFields) if (fd.strName == strName) return &fd;
            return nullptr;
        };
        // 视图表 → 声明：标量那一侧是单值（或坐标系 base），列表那一侧是 instance 轴列表
        for (const auto& pr : vecView) {
            INFO((pr.first + QStringLiteral(" ← ") + pr.second).toStdString());
            const abi::FieldDesc* pScalar = fieldOf(pr.first);
            const abi::FieldDesc* pList = fieldOf(pr.second);
            REQUIRE(pScalar);
            REQUIRE(pList);
            CHECK_FALSE(pScalar->bMultiRow);
            CHECK(pList->bMultiRow);
            CHECK(pList->strAxis == QStringLiteral("instance"));
        }
        // 声明 → 视图表：每个 instance 列表都在视图表里（否则区内读它的标量会拿到第 1 个）；
        // 20260928 ZJH ⑤b P5b：节点级的列表（固定穴位的各穴有料 cavityFilled：没有「这一个的」标量）除外
        for (const abi::FieldDesc& fd : vecFields) {
            if (fd.strAxis != QStringLiteral("instance")) continue;
            bool bFound = instanceNodeLevelFields().contains(fd.strName);
            for (const auto& pr : vecView) bFound = bFound || pr.second == fd.strName;
            CHECK_MESSAGE(bFound, fd.strName.toStdString());
        }
        // 每个单值字段要么在视图表里，要么是节点级（与个无关）
        for (const abi::FieldDesc& fd : vecFields) {
            if (fd.bMultiRow) continue;
            bool bFound = instanceNodeLevelFields().contains(fd.strName);
            for (const auto& pr : vecView) bFound = bFound || pr.first == fd.strName;
            CHECK_MESSAGE(bFound, fd.strName.toStdString());
        }
        // 开关：缺省关、专家档（Ruling ⑤b-u：现场档九项是用户精选的）
        bool bHasSwitch = false;
        for (const abi::ParamSpec& s : reg().paramSpecs(strType)) {
            if (s.strKey != QStringLiteral("perInstance")) continue;
            bHasSwitch = true;
            CHECK(s.type == abi::ParamType::Bool);
            CHECK(s.varDefault.toBool() == false);
            CHECK(s.tier == abi::ParamTier::Expert);
        }
        CHECK(bHasSwitch);
    }
}

TEST_CASE("⑤b 可逐个跑的类型: 已登记的每个算子类型都有归类（正向登记，新算子不归类就红——Ruling ⑤b-a）") {
    const QStringList lstTypes = reg().typeNames();
    REQUIRE(lstTypes.size() >= 40);
    for (const QString& strType : lstTypes) {
        CHECK_MESSAGE(perInstanceClassOf(strType) != PerInstanceClass::Unknown, strType.toStdString());
    }
    CHECK(perInstanceClassOf(QStringLiteral("PlcWrite")) == PerInstanceClass::Consumer);
    CHECK(perInstanceClassOf(QStringLiteral("VariationCompare")) == PerInstanceClass::Cannot);
    CHECK(perInstanceClassOf(QStringLiteral("Caliper")) == PerInstanceClass::Eligible);
    CHECK(perInstanceClassOf(QStringLiteral("第三方算子")) == PerInstanceClass::Unknown);
}
