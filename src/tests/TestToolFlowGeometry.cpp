// 20261011 ZJH Q2b-T1 工具流程几何的用例：自动分层排布、直角连线、连线分类、搜索、「本轮没执行」（设计 §2）。
// 纯函数，QCoreApplication 里跑；参数规格用 build 下真实插件（与 TestNodeRefCheck 同一种装法）
#include <doctest/doctest.h>
#include "FlowGroups.h"   // 20261011 ZJH Q2d-T10：群组
#include "PluginHost.h"
#include "ToolFlowGeometry.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QLineF>
#include <cmath>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;

namespace {

// 20261011 ZJH 真实插件注册表（规格缺省值、基准跟随都要它）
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

// 20261011 ZJH 造一个节点
FlowNode mk(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

// 20261011 ZJH 连一条边
void link(Flow& f, const QString& a, const QString& b) { f.edges << FlowEdge{a, b}; }

// 20261011 ZJH 原型第 7 版的那条：图像源 → 形状匹配 → 几何运算 → {卡尺, 斑点} → 判定（20261103 ZJH 中间原是位置修正，随它删掉换成同样有 nodeA 引用、不吃图的几何运算；排布与连线判据只看拓扑）
Flow protoFlow() {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
            << mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("斑点"), QStringLiteral("Blob")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("几何运算"));
    link(f, QStringLiteral("几何运算"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("几何运算"), QStringLiteral("斑点"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    link(f, QStringLiteral("斑点"), QStringLiteral("判定"));
    return f;
}

// 20261011 ZJH 原型那条再加：判定 → {存图, 条件 → 复判}，外加一条跨三行的长线 形状匹配 → 判定
Flow richFlow() {
    Flow f = protoFlow();
    f.nodes << mk(QStringLiteral("存图"), QStringLiteral("SendResult")) << mk(QStringLiteral("条件"), QStringLiteral("Condition"))
            << mk(QStringLiteral("复判"), QStringLiteral("SendResult"));
    link(f, QStringLiteral("判定"), QStringLiteral("存图"));
    link(f, QStringLiteral("判定"), QStringLiteral("条件"));
    link(f, QStringLiteral("条件"), QStringLiteral("复判"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("判定"));
    return f;
}

// 20261011 ZJH 两个数近似相等
bool approxEq(double a, double b) { return std::abs(a - b) < 1e-6; }

// 20261011 ZJH 一段线是否进了矩形内部（内部 = 四边各缩 0.5 px；贴边走不算）
bool segmentEntersRect(const QPointF& p1, const QPointF& p2, const QRectF& rc) {
    const QRectF in = rc.adjusted(0.5, 0.5, -0.5, -0.5);   // 20261011 ZJH 内部
    if (approxEq(p1.x(), p2.x())) {
        // 20261011 ZJH 竖段：x 在内部左右之间、且 y 区间与内部上下区间相交
        const double y1 = std::min(p1.y(), p2.y()), y2 = std::max(p1.y(), p2.y());
        return p1.x() > in.left() && p1.x() < in.right() && y2 > in.top() && y1 < in.bottom();
    }
    // 20261011 ZJH 横段：同理
    const double x1 = std::min(p1.x(), p2.x()), x2 = std::max(p1.x(), p2.x());
    return p1.y() > in.top() && p1.y() < in.bottom() && x2 > in.left() && x1 < in.right();
}

}  // namespace

TEST_CASE("Q2b-T1 排布：一条链竖成一列，行号逐个加一") {
    Flow f;
    f.nodes << mk(QStringLiteral("A"), QStringLiteral("ImageSource")) << mk(QStringLiteral("B"), QStringLiteral("Blob"))
            << mk(QStringLiteral("C"), QStringLiteral("Judge"));
    link(f, QStringLiteral("A"), QStringLiteral("B"));
    link(f, QStringLiteral("B"), QStringLiteral("C"));
    const ToolFlowLayout lay = toolFlowLayout(f);
    REQUIRE(lay.bValid);
    CHECK(lay.nRows == 3);
    CHECK(lay.mapCell.value(QStringLiteral("A")).nRow == 0);
    CHECK(lay.mapCell.value(QStringLiteral("B")).nRow == 1);
    CHECK(lay.mapCell.value(QStringLiteral("C")).nRow == 2);
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("A")).dX, 0.0));
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("B")).dX, 0.0));
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("C")).dX, 0.0));
    CHECK(approxEq(lay.dWidth, 1.0));
    CHECK(lay.lstOrder == QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")});
}

TEST_CASE("Q2b-T1 排布：分叉两格、汇合居中——原型第 7 版那条（链 0.5、卡尺 0、斑点 1、判定 0.5）") {
    const ToolFlowLayout lay = toolFlowLayout(protoFlow());
    REQUIRE(lay.bValid);
    CHECK(lay.nRows == 5);
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("图像源")).dX, 0.5));
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("形状匹配")).dX, 0.5));
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("几何运算")).dX, 0.5));
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("卡尺")).dX, 0.0));
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("斑点")).dX, 1.0));
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("判定")).dX, 0.5));
    CHECK(lay.mapCell.value(QStringLiteral("卡尺")).nRow == 3);
    CHECK(lay.mapCell.value(QStringLiteral("判定")).nRow == 4);
    CHECK(approxEq(lay.dWidth, 2.0));
}

TEST_CASE("Q2b-T1 排布：两条互不相连的链并排；跨行的边按最长路分层") {
    Flow f;
    f.nodes << mk(QStringLiteral("A"), QStringLiteral("ImageSource")) << mk(QStringLiteral("B"), QStringLiteral("Blob"))
            << mk(QStringLiteral("C"), QStringLiteral("ImageSource")) << mk(QStringLiteral("D"), QStringLiteral("Blob"));
    link(f, QStringLiteral("A"), QStringLiteral("B"));
    link(f, QStringLiteral("C"), QStringLiteral("D"));
    const ToolFlowLayout lay = toolFlowLayout(f);
    REQUIRE(lay.bValid);
    CHECK(lay.nRows == 2);
    const double dA = lay.mapCell.value(QStringLiteral("A")).dX, dC = lay.mapCell.value(QStringLiteral("C")).dX;
    CHECK(approxEq(std::abs(dA - dC), 1.0));                                                   // 20261011 ZJH 两根并排、隔一格
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("B")).dX, dA));                            // 20261011 ZJH 各自的下一个在自己正下方
    CHECK(approxEq(lay.mapCell.value(QStringLiteral("D")).dX, dC));
    // 20261011 ZJH 跨行：A → B → C、A → C：C 在第 2 行
    Flow g;
    g.nodes << mk(QStringLiteral("A"), QStringLiteral("ImageSource")) << mk(QStringLiteral("B"), QStringLiteral("Blob"))
            << mk(QStringLiteral("C"), QStringLiteral("Judge"));
    link(g, QStringLiteral("A"), QStringLiteral("B"));
    link(g, QStringLiteral("B"), QStringLiteral("C"));
    link(g, QStringLiteral("A"), QStringLiteral("C"));
    const ToolFlowLayout lay2 = toolFlowLayout(g);
    REQUIRE(lay2.bValid);
    CHECK(lay2.mapCell.value(QStringLiteral("C")).nRow == 2);
}

TEST_CASE("Q2b-T1 排布：空流程与成环给无效布局，不崩") {
    CHECK_FALSE(toolFlowLayout(Flow()).bValid);
    Flow f;
    f.nodes << mk(QStringLiteral("A"), QStringLiteral("Blob")) << mk(QStringLiteral("B"), QStringLiteral("Blob"));
    link(f, QStringLiteral("A"), QStringLiteral("B"));
    link(f, QStringLiteral("B"), QStringLiteral("A"));
    const ToolFlowLayout lay = toolFlowLayout(f);
    CHECK_FALSE(lay.bValid);
    CHECK(routeToolFlow(f, &reg(), lay, ToolFlowMetrics()).isEmpty());
}

TEST_CASE("Q2b-T1 连线：每段横或竖，起点在源框底边、终点在目标框顶边，不穿任何别的方框") {
    const Flow f = richFlow();
    const ToolFlowMetrics m;
    const ToolFlowLayout lay = toolFlowLayout(f);
    REQUIRE(lay.bValid);
    const QVector<RoutedEdge> vec = routeToolFlow(f, &reg(), lay, m);
    REQUIRE(vec.size() == f.edges.size());
    for (const RoutedEdge& e : vec) {
        INFO("边：", (e.strFrom + QStringLiteral("→") + e.strTo).toStdString());
        REQUIRE(e.poly.size() >= 2);
        const QRectF rcFrom = toolBoxRect(lay, e.strFrom, m), rcTo = toolBoxRect(lay, e.strTo, m);
        REQUIRE_FALSE(rcFrom.isEmpty());
        CHECK(approxEq(e.poly.first().y(), rcFrom.bottom()));
        CHECK(e.poly.first().x() >= rcFrom.left());
        CHECK(e.poly.first().x() <= rcFrom.right());
        CHECK(approxEq(e.poly.last().y(), rcTo.top()));
        CHECK(e.poly.last().x() >= rcTo.left());
        CHECK(e.poly.last().x() <= rcTo.right());
        for (int i = 1; i < e.poly.size(); ++i) {
            const QPointF a = e.poly.at(i - 1), b = e.poly.at(i);
            CHECK((approxEq(a.x(), b.x()) || approxEq(a.y(), b.y())));   // 20261011 ZJH 横或竖
            for (const QString& strOther : lay.lstOrder) {
                if (strOther == e.strFrom || strOther == e.strTo) continue;
                INFO("别的框：", strOther.toStdString());
                CHECK_FALSE(segmentEntersRect(a, b, toolBoxRect(lay, strOther, m)));
            }
        }
    }
}

TEST_CASE("Q2b-T1 连线：同一通道里区间重叠的不同源走不同高度；跨行的长线走绕行道；同输入同输出") {
    const Flow f = richFlow();
    const ToolFlowMetrics m;
    const ToolFlowLayout lay = toolFlowLayout(f);
    const QVector<RoutedEdge> vec = routeToolFlow(f, &reg(), lay, m);
    // 20261011 ZJH 收所有横段：（源、y、x 区间）
    struct HSeg { QString strFrom; double dY, dX1, dX2; };
    QVector<HSeg> vecH;
    for (const RoutedEdge& e : vec) {
        for (int i = 1; i < e.poly.size(); ++i) {
            const QPointF a = e.poly.at(i - 1), b = e.poly.at(i);
            if (approxEq(a.y(), b.y()) && !approxEq(a.x(), b.x())) vecH.push_back({e.strFrom, a.y(), std::min(a.x(), b.x()), std::max(a.x(), b.x())});
        }
    }
    // 20261011 ZJH 不同源、同一高度的横段不许重叠（区间相交超过一个点）
    for (int i = 0; i < vecH.size(); ++i) {
        for (int j = i + 1; j < vecH.size(); ++j) {
            if (vecH[i].strFrom == vecH[j].strFrom || !approxEq(vecH[i].dY, vecH[j].dY)) continue;
            const double dOverlap = std::min(vecH[i].dX2, vecH[j].dX2) - std::max(vecH[i].dX1, vecH[j].dX1);
            INFO("源：", vecH[i].strFrom.toStdString(), " / ", vecH[j].strFrom.toStdString());
            CHECK(dOverlap <= 0.5);
        }
    }
    // 20261011 ZJH 长线 形状匹配（第 1 行）→ 判定（第 4 行）：至少 5 个点（出、到通道、到绕行道、下到目标上方通道、到目标）
    const RoutedEdge* pLong = nullptr;
    for (const RoutedEdge& e : vec) {
        if (e.strFrom == QStringLiteral("形状匹配") && e.strTo == QStringLiteral("判定")) pLong = &e;
    }
    REQUIRE(pLong != nullptr);
    CHECK(pLong->poly.size() >= 5);
    // 20261011 ZJH 确定性
    const QVector<RoutedEdge> vec2 = routeToolFlow(f, &reg(), toolFlowLayout(f), m);
    REQUIRE(vec2.size() == vec.size());
    for (int i = 0; i < vec.size(); ++i) CHECK(vec2.at(i).poly == vec.at(i).poly);
    // 20261011 ZJH 外接矩形把全部方框与连线都包进去
    const QRectF rcAll = toolFlowBounds(lay, vec, m);
    for (const QString& s : lay.lstOrder) CHECK(rcAll.contains(toolBoxRect(lay, s, m)));
    for (const RoutedEdge& e : vec) {
        for (const QPointF& p : e.poly) CHECK(rcAll.contains(p));   // 20261011 ZJH 逐点（纯竖线的外接矩形宽 0，QRectF::contains 一律给假）
    }
}

TEST_CASE("Q2b-T1 连线分类：条件源 = 门；输入图 / 判定点名 = 数据；跟随基准的第一前驱 = 数据；只连线 = 触发") {
    Flow f = richFlow();
    // 20261011 ZJH 判定点名卡尺（斑点没点名）
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));
    CHECK(toolEdgeKind(f, &reg(), QStringLiteral("条件"), QStringLiteral("复判")) == ToolEdgeKind::Gate);
    CHECK(toolEdgeKind(f, &reg(), QStringLiteral("卡尺"), QStringLiteral("判定")) == ToolEdgeKind::Data);
    CHECK(toolEdgeKind(f, &reg(), QStringLiteral("斑点"), QStringLiteral("判定")) == ToolEdgeKind::Trigger);
    // 20261011 ZJH 卡尺跟随基准、几何运算是它的第一个前驱
    CHECK(toolEdgeKind(f, &reg(), QStringLiteral("几何运算"), QStringLiteral("卡尺")) == ToolEdgeKind::Data);
    // 20261011 ZJH 形状匹配缺省读「图像源.image」
    CHECK(toolEdgeKind(f, &reg(), QStringLiteral("图像源"), QStringLiteral("形状匹配")) == ToolEdgeKind::Data);
    // 20261011 ZJH 卡尺再加一个第二前驱（图像源以外的、它不读的）：触发
    link(f, QStringLiteral("形状匹配"), QStringLiteral("卡尺"));
    CHECK(toolEdgeKind(f, &reg(), QStringLiteral("形状匹配"), QStringLiteral("卡尺")) == ToolEdgeKind::Trigger);
    // 20261011 ZJH 没有注册表：认不出缺省，只认条件门
    CHECK(toolEdgeKind(f, nullptr, QStringLiteral("图像源"), QStringLiteral("形状匹配")) == ToolEdgeKind::Trigger);
    CHECK(toolEdgeKind(f, nullptr, QStringLiteral("条件"), QStringLiteral("复判")) == ToolEdgeKind::Gate);
    // 20261011 ZJH 连线结果里的种类与单独判的一致
    const ToolFlowLayout lay = toolFlowLayout(f);
    for (const RoutedEdge& e : routeToolFlow(f, &reg(), lay, ToolFlowMetrics())) {
        CHECK(e.eKind == toolEdgeKind(f, &reg(), e.strFrom, e.strTo));
    }
}

TEST_CASE("Q2b-T1 搜索：按实例名或类型显示名、不分大小写、按排布顺序") {
    Flow f = protoFlow();
    f.node(QStringLiteral("卡尺"))->strName = QStringLiteral("Width");   // 20261011 ZJH 改名（边也跟着改）
    for (FlowEdge& e : f.edges) {
        if (e.strFrom == QStringLiteral("卡尺")) e.strFrom = QStringLiteral("Width");
        if (e.strTo == QStringLiteral("卡尺")) e.strTo = QStringLiteral("Width");
    }
    const ToolFlowLayout lay = toolFlowLayout(f);
    auto fnDisplay = [](const QString& strType) { return strType == QStringLiteral("Caliper") ? QStringLiteral("卡尺工具") : strType; };
    CHECK(toolFlowSearch(lay, f, QStringLiteral("width"), fnDisplay) == QStringList{QStringLiteral("Width")});
    CHECK(toolFlowSearch(lay, f, QStringLiteral("卡尺"), fnDisplay) == QStringList{QStringLiteral("Width")});   // 20261011 ZJH 按类型显示名
    CHECK(toolFlowSearch(lay, f, QStringLiteral("blob"), fnDisplay) == QStringList{QStringLiteral("斑点")});
    const QStringList lstAll = toolFlowSearch(lay, f, QStringLiteral("几何"), fnDisplay);   // 20261011 ZJH 几何运算（20261103 ZJH 原是位置修正，随它删掉换成几何运算）
    CHECK(lstAll == QStringList{QStringLiteral("几何运算")});
    CHECK(toolFlowSearch(lay, f, QString(), fnDisplay).isEmpty());   // 20261011 ZJH 空查询不中
}

TEST_CASE("Q2b-T1 本轮没执行：没跑过一律不打斜纹；跑过之后不在结果里或跳过才打") {
    QHash<QString, NodeBrief> map;
    NodeBrief ok;
    ok.strNode = QStringLiteral("A");
    ok.status = abi::ToolStatus::Ok;
    map.insert(ok.strNode, ok);
    NodeBrief ng = ok;
    ng.strNode = QStringLiteral("B");
    ng.status = abi::ToolStatus::NotFound;
    map.insert(ng.strNode, ng);
    NodeBrief sk = ok;
    sk.strNode = QStringLiteral("C");
    sk.status = abi::ToolStatus::Skipped;
    map.insert(sk.strNode, sk);
    CHECK_FALSE(toolNotExecuted(QStringLiteral("D"), map, false));   // 20261011 ZJH 没跑过
    CHECK_FALSE(toolNotExecuted(QStringLiteral("A"), map, true));
    CHECK_FALSE(toolNotExecuted(QStringLiteral("B"), map, true));    // 20261011 ZJH 不通过也是执行了
    CHECK(toolNotExecuted(QStringLiteral("C"), map, true));          // 20261011 ZJH 跳过
    CHECK(toolNotExecuted(QStringLiteral("D"), map, true));          // 20261011 ZJH 不在结果里（运行到此截掉的）
}

TEST_CASE("Q2b 评审 I3 基准接力：形状匹配 → 条件 / 预处理 → 卡尺，前一条边带着基准（卡尺跟随基准、中间的不自己发基准）算数据") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
            << mk(QStringLiteral("条件"), QStringLiteral("Condition")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("预处理"), QStringLiteral("Preprocess")) << mk(QStringLiteral("卡尺2"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
    f.node(QStringLiteral("条件"))->params.set(QStringLiteral("source"), QStringLiteral("形状匹配.score"));
    link(f, QStringLiteral("图像源"), QStringLiteral("形状匹配"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("条件"));
    link(f, QStringLiteral("条件"), QStringLiteral("卡尺"));
    link(f, QStringLiteral("形状匹配"), QStringLiteral("预处理"));
    link(f, QStringLiteral("预处理"), QStringLiteral("卡尺2"));
    link(f, QStringLiteral("卡尺"), QStringLiteral("判定"));
    // 20261011 ZJH 条件读形状匹配（数据）；把条件的源清掉之后，这条边照样带着基准往下接力（卡尺跟随基准）——仍是数据
    Flow g = f;
    g.node(QStringLiteral("条件"))->params.set(QStringLiteral("source"), QString());
    CHECK(toolEdgeKind(g, &reg(), QStringLiteral("形状匹配"), QStringLiteral("条件")) == ToolEdgeKind::Data);
    // 20261011 ZJH 预处理不读形状匹配，但它把基准接力给卡尺2——数据
    CHECK(toolEdgeKind(f, &reg(), QStringLiteral("形状匹配"), QStringLiteral("预处理")) == ToolEdgeKind::Data);
    // 20261011 ZJH 判定不跟随基准、也没有往下接力的：卡尺 → 判定 若判定不读卡尺仍是触发
    CHECK(toolEdgeKind(f, &reg(), QStringLiteral("卡尺"), QStringLiteral("判定")) == ToolEdgeKind::Trigger);
}

TEST_CASE("Q2d-T5 边的种类：条件的默认支是 GateElse，条件支照旧 Gate") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("甲"), QStringLiteral("Caliper")) << mk(QStringLiteral("乙"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("甲"));
    f.edges << FlowEdge{QStringLiteral("门"), QStringLiteral("乙"), QString::fromLatin1(kBranchElse)};
    CHECK(toolEdgeKind(f, nullptr, QStringLiteral("门"), QStringLiteral("甲")) == ToolEdgeKind::Gate);
    CHECK(toolEdgeKind(f, nullptr, QStringLiteral("门"), QStringLiteral("乙")) == ToolEdgeKind::GateElse);
}

TEST_CASE("Q2d-T6 默认支从条件框底边左四分之一处出、条件支从右四分之一处出——两支的源端分得开") {
    Flow f;
    f.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("甲"), QStringLiteral("Caliper")) << mk(QStringLiteral("乙"), QStringLiteral("Caliper"));
    link(f, QStringLiteral("图像源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("甲"));
    f.edges << FlowEdge{QStringLiteral("门"), QStringLiteral("乙"), QString::fromLatin1(kBranchElse)};
    const ToolFlowMetrics m;
    const ToolFlowLayout lay = toolFlowLayout(f);
    REQUIRE(lay.bValid);
    const QRectF rcGate = toolBoxRect(lay, QStringLiteral("门"), m);
    const QVector<RoutedEdge> vec = routeToolFlow(f, nullptr, lay, m);
    const RoutedEdge* pPass = nullptr;
    const RoutedEdge* pElse = nullptr;
    for (const RoutedEdge& e : vec) {
        if (e.strFrom == QStringLiteral("门") && e.strTo == QStringLiteral("甲")) pPass = &e;
        if (e.strFrom == QStringLiteral("门") && e.strTo == QStringLiteral("乙")) pElse = &e;
    }
    REQUIRE(pPass != nullptr);
    REQUIRE(pElse != nullptr);
    REQUIRE(pPass->poly.size() >= 2);
    REQUIRE(pElse->poly.size() >= 2);
    CHECK(pElse->eKind == ToolEdgeKind::GateElse);
    CHECK(pPass->poly.first().x() == doctest::Approx(rcGate.left() + rcGate.width() * 0.75));
    CHECK(pElse->poly.first().x() == doctest::Approx(rcGate.left() + rcGate.width() * 0.25));
}

TEST_CASE("Q2d-T10 群组收成一个点：成员换成群组框、组内边不画、组外边连到群组框（种类照原边）；没有群组原样") {
    Flow f;
    f.nodes << mk(QStringLiteral("源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("门"), QStringLiteral("Condition"))
            << mk(QStringLiteral("A"), QStringLiteral("Caliper")) << mk(QStringLiteral("B"), QStringLiteral("Caliper"))
            << mk(QStringLiteral("判定"), QStringLiteral("Judge")) << mk(QStringLiteral("X"), QStringLiteral("Blob"));
    link(f, QStringLiteral("源"), QStringLiteral("门"));
    link(f, QStringLiteral("门"), QStringLiteral("A"));
    link(f, QStringLiteral("A"), QStringLiteral("B"));
    link(f, QStringLiteral("B"), QStringLiteral("判定"));
    link(f, QStringLiteral("源"), QStringLiteral("X"));
    link(f, QStringLiteral("X"), QStringLiteral("判定"));
    const CollapsedFlow plain = collapseGroups(f, nullptr);
    CHECK(plain.flow.toJson() == f.toJson());   // 20261011 ZJH 没有群组：原样
    setFlowGroups(f, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("A"), QStringLiteral("B")}}});
    const CollapsedFlow cf = collapseGroups(f, nullptr);
    CHECK(cf.flow.node(QStringLiteral("组合")) != nullptr);
    CHECK(cf.flow.node(QStringLiteral("A")) == nullptr);
    CHECK(cf.flow.node(QStringLiteral("B")) == nullptr);
    CHECK(cf.mapMemberToGroup.value(QStringLiteral("B")) == QStringLiteral("组合"));
    const ToolFlowLayout lay = toolFlowLayout(cf.flow);
    REQUIRE(lay.bValid);
    const QVector<RoutedEdge> vec = routeToolFlow(cf.flow, nullptr, lay, ToolFlowMetrics(), &cf.mapKind);
    bool bGateIn = false;    // 20261011 ZJH 门 → 组合：照原边（门 → A）是条件门
    bool bOut = false;       // 20261011 ZJH 组合 → 判定
    bool bInner = false;     // 20261011 ZJH A → B 不该画
    for (const RoutedEdge& e : vec) {
        if (e.strFrom == QStringLiteral("门") && e.strTo == QStringLiteral("组合")) bGateIn = e.eKind == ToolEdgeKind::Gate;
        if (e.strFrom == QStringLiteral("组合") && e.strTo == QStringLiteral("判定")) bOut = true;
        if (e.strFrom == QStringLiteral("A") || e.strTo == QStringLiteral("B")) bInner = true;
    }
    CHECK(bGateIn);
    CHECK(bOut);
    CHECK_FALSE(bInner);
}
