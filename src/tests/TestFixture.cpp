// 20260913 ZJH M2-T1 位置修正节点。四组用例，覆盖从「矩阵口径对不对」到「下游 ROI 真的跟着走」：
//   ① **像素口径**（本节点的命门）：基准必须把参考点**精确**映到当前点。
//      `vector_angle_to_rigid` 按 point_2d 口径解矩阵，而下游消费 base 用的是像素口径，两者在带旋转时
//      差整 1 px——算子里靠喂坐标前 +0.5 对齐。这一条直接把它钉死，且特意跑 180°（两套口径差得最开的姿态）。
//   ② 三种来源与判定项：point / pointAngle / twoPoints（含尺度）、偏移量与旋转量的上限、角度环绕。
//   ③ **端到端**（总体计划 M2-T1 的验收判据）：合成图上找圆给圆心、拟合直线给角度，图整体旋转之后
//      下游卡尺的 ROI 跟着走、量出同一个宽度；并用「不接基准」的对照证明这条断言有分辨力。
//   ④ 参数校验与错误路径：必填项、两点重合、上游缺字段（接线错误 BadInput）与上游 NaN（业务 NG）。
#include <doctest/doctest.h>
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QPointF>       // 20261029 ZJH ⑤：逐点比对两种基准时用的参考点
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
constexpr double kPi = 3.14159265358979323846;

std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}
// 20260913 ZJH 手工喂一个「上游节点」：位置修正只读结果表里的标量，不吃图，所以单元测试可以完全
// 不碰 HALCON 图像，直接把上游量到的数写进表里。这让 ① ② ④ 三组用例既快又没有图像噪声干扰
// 20260913 ZJH 节点名必须走 QString::fromUtf8：源文件是 UTF-8，用 QLatin1String 会把中文的多字节
// 按 Latin-1 逐字节解释成乱码，写进表里的键与算子按 QStringLiteral 查的键对不上，
// 表现是「明明喂了数据却报上游缺字段」。本文件第一版就踩了这个，记在这里免得再犯
void putPoint(ResultTable& table, const char* szNode, double dRow, double dCol) {
    table.setScalar(QString::fromUtf8(szNode), QStringLiteral("row"), {dRow});
    table.setScalar(QString::fromUtf8(szNode), QStringLiteral("col"), {dCol});
}
void putAngle(ResultTable& table, const char* szNode, double dPhiDeg) {
    table.setScalar(QString::fromUtf8(szNode), QStringLiteral("phi"), {dPhiDeg});
}
// 20261101 ZJH 读一个标量的第一个值，键不在时交回 NaN——不能直接 [0]：Debug 版 Qt 对空列表取下标会弹断言框，测试进程静默挂住
double firstOrNaN(const ResultTable& table, const char* szKey) {
    const QVariantList lst = table.scalar(QString::fromUtf8(szKey));   // 20261101 ZJH 这个键的值
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble();   // 20261101 ZJH 没有就 NaN
}
}   // namespace

// ============================================================================
// ① 像素口径
// ============================================================================
// 20260913 ZJH 判据只有一条，但它是整个节点的地基：**基准必须把参考点精确映到当前点**，
// 且「映」用的是下游真正会用的那个函数 abi::transformBasePoint（像素口径）。
// 若算子忘了给构造原语的坐标 +0.5，这条在带旋转时会差整 1 px——所以三个角度里必须有 180°，
// 那是两套口径差得最开的姿态；0° 则是「纯平移下两套口径恒等」的对照，证明差异确实来自旋转。
TEST_CASE("位置修正 ①: 基准把参考点精确映到当前点（像素口径，含 180° 姿态）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Fixture"));
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "Fixture");
    CHECK(pTool->category() == "定位");

    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("位置修正");
    ParamSet ps;
    ps.set("sourceKind", QStringLiteral("pointAngle"));
    ps.set("nodeA", QStringLiteral("找圆"));
    ps.set("nodeB", QStringLiteral("拟合线"));
    ps.set("refRow", 100.0); ps.set("refCol", 150.0); ps.set("refAngle", 0.0);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    for (double dAngleDeg : {0.0, 30.0, 180.0, -47.5}) {
        const double dCurRow = 230.0, dCurCol = 310.0;
        putPoint(table, "找圆", dCurRow, dCurCol);
        putAngle(table, "拟合线", dAngleDeg);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        const HHomMat2D hoBase = table.frameMat(QStringLiteral("位置修正.base"));
        const BasePoint pt = transformBasePoint(hoBase, 100.0, 150.0);
        INFO("角度=" << dAngleDeg << " 参考点(100,150) 经基准落到 (" << pt.dRow << ", " << pt.dCol
             << ")，应为 (" << dCurRow << ", " << dCurCol << ")");
        // 20260913 ZJH 用绝对偏差而不是 Approx 的相对 epsilon：坐标量级在数百，相对 1e-3 就有 0.3 px 容差，
        // 比要分辨的 1 px 口径差只小三倍，那样两套口径都可能「通过」。这里给 1e-6，只允许浮点噪声
        CHECK(std::fabs(pt.dRow - dCurRow) < 1e-6);
        CHECK(std::fabs(pt.dCol - dCurCol) < 1e-6);
        // 基准的旋转分量就是「当前角 − 参考角」
        CHECK(rotationOfBase(hoBase) == doctest::Approx(dAngleDeg * kPi / 180.0).epsilon(1e-9));
        // 刚体：尺度恒为 1
        CHECK(radiusScaleOfBase(hoBase) == doctest::Approx(1.0).epsilon(1e-9));
    }

    // 20260913 ZJH 分辨力自证：若实现漏了 +0.5（即按 point_2d 口径建矩阵），180° 时参考点会落到
    // 偏 1 px 的地方。这里手工按**错误**的口径建一个矩阵，确认它确实过不了上面那条判据——
    // 否则上面的断言可能只是恒真
    {
        HHomMat2D hoWrong;
        hoWrong.VectorAngleToRigid(100.0, 150.0, 0.0, 230.0, 310.0, kPi);   // 没有 +0.5
        const BasePoint ptWrong = transformBasePoint(hoWrong, 100.0, 150.0);
        const double dDev = std::hypot(ptWrong.dRow - 230.0, ptWrong.dCol - 310.0);
        INFO("按 point_2d 口径建的矩阵，180° 时偏差 = " << dDev << " px");
        CHECK(dDev > 1.0);   // 实际是 √2 ≈ 1.414（行列各差 1 px）
    }
}

// ============================================================================
// ② 三种来源与判定
// ============================================================================
TEST_CASE("位置修正 ②: 三种来源、尺度校正、偏移量与旋转量判定、角度环绕") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Fixture"));
    REQUIRE(pTool);
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("位置修正");
    QString strErr;

    // ---- point：只跟平移，不校正旋转 ----
    {
        ParamSet ps;
        ps.set("sourceKind", QStringLiteral("point"));
        ps.set("nodeA", QStringLiteral("找圆"));
        ps.set("refRow", 100.0); ps.set("refCol", 100.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        putPoint(table, "找圆", 130.0, 140.0);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        const HHomMat2D hoBase = table.frameMat(QStringLiteral("位置修正.base"));
        CHECK(rotationOfBase(hoBase) == doctest::Approx(0.0).scale(1.0));   // 不校正旋转
        const BasePoint pt = transformBasePoint(hoBase, 0.0, 0.0);
        CHECK(pt.dRow == doctest::Approx(30.0).epsilon(1e-9));              // 纯平移 (+30, +40)
        CHECK(pt.dCol == doctest::Approx(40.0).epsilon(1e-9));
        CHECK(table.scalar("位置修正.shift")[0].toDouble() == doctest::Approx(std::hypot(30.0, 40.0)));
        // 单点来源不校正旋转 ⇒ 只有「偏移量」一条检查项，不产出恒真的「旋转量」行
        const QVector<CheckItem> items = checkItemsFromList(table.scalar("位置修正.items"));
        REQUIRE(items.size() == 1);
        CHECK(items[0].strName == "偏移量");
    }

    // ---- pointAngle：偏移量与旋转量两条判定都在，且上限真的起作用 ----
    {
        ParamSet ps;
        ps.set("sourceKind", QStringLiteral("pointAngle"));
        ps.set("nodeA", QStringLiteral("找圆"));
        ps.set("nodeB", QStringLiteral("拟合线"));
        ps.set("refRow", 100.0); ps.set("refCol", 100.0); ps.set("refAngle", 10.0);
        ps.set("shiftMax", 50.0); ps.set("rotTol", 5.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        // 偏 (3,4) = 5 px、转 3°：两条都在限内
        putPoint(table, "找圆", 103.0, 104.0);
        putAngle(table, "拟合线", 13.0);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("位置修正.shift")[0].toDouble() == doctest::Approx(5.0));
        CHECK(table.scalar("位置修正.rotation")[0].toDouble() == doctest::Approx(3.0));
        CHECK(table.scalar("位置修正.ok")[0].toBool());
        const QVector<CheckItem> items = checkItemsFromList(table.scalar("位置修正.items"));
        REQUIRE(items.size() == 2);
        CHECK(items[0].strName == "偏移量");
        CHECK(items[1].strName == "旋转量");
        // 偏移超限：ok=false，状态仍 Ok（来料偏位是业务结果，不是设备故障），报文点名两个数
        putPoint(table, "找圆", 160.0, 100.0);   // 偏 60 px > 50
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("位置修正.ok")[0].toBool());
        CHECK(ctx.strError.contains(QStringLiteral("偏位")));
        // 旋转超限（位置回到限内，只让角度超）
        putPoint(table, "找圆", 103.0, 104.0);
        putAngle(table, "拟合线", 30.0);          // 转 20° > 5°
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("位置修正.ok")[0].toBool());
        // 20260913 ZJH 角度环绕：参考 10°、当前 −175°，真实旋转量是 175°（不是 −185°，更不是 185°）。
        // 直接相减会跳到 −185，折不回来的话「转了多少」这条判定在 ±180 附近全错
        putAngle(table, "拟合线", -175.0);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("位置修正.rotation")[0].toDouble() == doctest::Approx(175.0));
    }

    // ---- twoPoints：角度由连线定；开尺度后按两点距离比缩放 ----
    {
        ParamSet ps;
        ps.set("sourceKind", QStringLiteral("twoPoints"));
        ps.set("nodeA", QStringLiteral("孔1"));
        ps.set("nodeB", QStringLiteral("孔2"));
        ps.set("refRow", 100.0); ps.set("refCol", 100.0);
        ps.set("refRow2", 100.0); ps.set("refCol2", 200.0);   // 参考：沿列方向、长度 100 ⇒ 参考角 0°
        REQUIRE(pTool->applyParams(ps, &strErr));
        // 当前：两点沿行方向、长度 100（整体转了 −90°，因为行向下为正）
        putPoint(table, "孔1", 100.0, 100.0);
        putPoint(table, "孔2", 200.0, 100.0);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("位置修正.curAngle")[0].toDouble() == doctest::Approx(-90.0));
        CHECK(table.scalar("位置修正.curScale")[0].toDouble() == doctest::Approx(1.0));   // 未开尺度
        // 基准把第二个参考点映到第二个当前点——这才是「两点定位姿」真正该满足的关系
        {
            const HHomMat2D hoBase = table.frameMat(QStringLiteral("位置修正.base"));
            const BasePoint pt2 = transformBasePoint(hoBase, 100.0, 200.0);
            CHECK(std::fabs(pt2.dRow - 200.0) < 1e-6);
            CHECK(std::fabs(pt2.dCol - 100.0) < 1e-6);
        }
        // 开尺度：当前两点距离 150、参考 100 ⇒ 尺度 1.5，且第二点仍要精确落位
        ps.set("useScale", true);
        REQUIRE(pTool->applyParams(ps, &strErr));
        putPoint(table, "孔2", 100.0, 250.0);   // 同方向、长度 150
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("位置修正.curScale")[0].toDouble() == doctest::Approx(1.5));
        const HHomMat2D hoBase = table.frameMat(QStringLiteral("位置修正.base"));
        CHECK(radiusScaleOfBase(hoBase) == doctest::Approx(1.5).epsilon(1e-6));
        const BasePoint pt2 = transformBasePoint(hoBase, 100.0, 200.0);
        CHECK(std::fabs(pt2.dRow - 100.0) < 1e-6);
        CHECK(std::fabs(pt2.dCol - 250.0) < 1e-6);
    }

    // ---- 偏移：加在当前位姿上（当前图坐标）----
    {
        ParamSet ps;
        ps.set("sourceKind", QStringLiteral("point"));
        ps.set("nodeA", QStringLiteral("找圆"));
        ps.set("refRow", 100.0); ps.set("refCol", 100.0);
        ps.set("offsetRow", 7.0); ps.set("offsetCol", -3.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        putPoint(table, "找圆", 100.0, 100.0);   // 没偏，但有偏移参数
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("位置修正.curRow")[0].toDouble() == doctest::Approx(107.0));
        CHECK(table.scalar("位置修正.curCol")[0].toDouble() == doctest::Approx(97.0));
        const BasePoint pt = transformBasePoint(table.frameMat(QStringLiteral("位置修正.base")), 100.0, 100.0);
        CHECK(pt.dRow == doctest::Approx(107.0).epsilon(1e-9));
        CHECK(pt.dCol == doctest::Approx(97.0).epsilon(1e-9));
    }
}

// ============================================================================
// ⑤ 20261029 ZJH 全仓审核 A5 第 2、3 条：角度只在「真校正旋转」的来源里进基准，且进了就同时进判定、输出与矩阵
// ============================================================================
// 20261029 ZJH 第 2 条：单点来源「只跟平移」，可 refAngle（先按点+角度示教过再切回单点，值还留着）与专家档 offsetAngle
// 原先照样进 VectorAngleToRigid，基准带着 offsetAngle − refAngle 的旋转发出去，下游 ROI 绕当前点转走；单点不出「旋转量」项、
// 不画方向线，现场看不出来。判据：单点来源下基准的旋转分量恒为 0，参考点精确平移到当前点，curAngle / rotation 都是 0。
// 20261029 ZJH 第 3 条：两点 + 校正尺度时 offsetAngle 只进了 curAngle / rotation，矩阵走 VectorToSimilarity 只吃两对点，
// 偏移角完全没进去——同一组参数开关一个「校正尺度」，下游 ROI 的旋转差一个偏移角。判据：尺度分支的基准旋转 = rotation 输出，
// 且尺度为 1 时与不开尺度的刚体基准逐点相同
TEST_CASE("位置修正 ⑤: 单点来源基准不带 refAngle / offsetAngle 的旋转；两点 + 校正尺度时偏移角进基准矩阵") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Fixture"));   // 20261029 ZJH 从插件目录建位置修正实例
    REQUIRE(pTool);                                                            // 20261029 ZJH 插件没装上就没得测
    ResultTable table;                                                         // 20261029 ZJH 手工喂上游标量的结果表
    RunContext rc; rc.pTable = &table;                                         // 20261029 ZJH 运行上下文指向这张表
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("位置修正");              // 20261029 ZJH 本节点名 = 输出键前缀
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因

    // 20261029 ZJH 第 2 条：单点来源 + 残留 refAngle 30° + 偏移角 10°
    SUBCASE("单点来源：refAngle 与 offsetAngle 都不进基准，只发纯平移") {
        ParamSet ps;                                                           // 20261029 ZJH 单点来源参数
        ps.set("sourceKind", QStringLiteral("point"));                         // 20261029 ZJH 只跟平移
        ps.set("nodeA", QStringLiteral("找圆"));                                // 20261029 ZJH 位置来源
        ps.set("refRow", 100.0); ps.set("refCol", 100.0);                      // 20261029 ZJH 参考点
        ps.set("refAngle", 30.0);                                              // 20261029 ZJH 先按点+角度示教过留下的参考角（单点下被隐藏，值还在）
        ps.set("offsetAngle", 10.0);                                           // 20261029 ZJH 专家档偏移角
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261029 ZJH 参数合法，必须收下
        putPoint(table, "找圆", 130.0, 140.0);                                  // 20261029 ZJH 当前点偏 (+30, +40)
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);                            // 20261029 ZJH 正常量到
        const HHomMat2D hoBase = table.frameMat(QStringLiteral("位置修正.base"));   // 20261029 ZJH 发出去的基准
        INFO("单点来源基准的旋转 = " << rotationOfBase(hoBase) * 180.0 / kPi << "°（应为 0）");
        CHECK(std::fabs(rotationOfBase(hoBase)) < 1e-9);                       // 20261029 ZJH 关键判据：单点不校正旋转
        // 20261029 ZJH 参考点精确平移到当前点，参考系里离参考点远的点也只平移（带旋转的话这一点会被甩开几十 px）
        const BasePoint ptRef = transformBasePoint(hoBase, 100.0, 100.0);      // 20261029 ZJH 参考点经基准
        CHECK(std::fabs(ptRef.dRow - 130.0) < 1e-6);                           // 20261029 ZJH 落到当前行
        CHECK(std::fabs(ptRef.dCol - 140.0) < 1e-6);                           // 20261029 ZJH 落到当前列
        const BasePoint ptFar = transformBasePoint(hoBase, 0.0, 300.0);        // 20261029 ZJH 离参考点约 224 px 的点
        CHECK(std::fabs(ptFar.dRow - 30.0) < 1e-6);                            // 20261029 ZJH 纯平移 +30
        CHECK(std::fabs(ptFar.dCol - 340.0) < 1e-6);                           // 20261029 ZJH 纯平移 +40
        // 20261029 ZJH 诊断输出与矩阵同一口径：单点来源的当前角与旋转量都是 0（不再是偏移角、也不再是 offset − ref）
        CHECK(table.scalar("位置修正.curAngle")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
        CHECK(table.scalar("位置修正.rotation")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
    }

    // 20261029 ZJH 第 3 条：两点来源，参考沿列方向长 100（参考角 0°）、当前沿行方向（当前角 −90°），偏移角 20°
    SUBCASE("两点 + 校正尺度：偏移角进基准，旋转与 rotation 输出一致、尺度为 1 时与刚体基准逐点相同") {
        ParamSet ps;                                                           // 20261029 ZJH 两点来源参数
        ps.set("sourceKind", QStringLiteral("twoPoints"));                     // 20261029 ZJH 角度由 A→B 连线定
        ps.set("nodeA", QStringLiteral("孔1"));                                 // 20261029 ZJH 第一点来源
        ps.set("nodeB", QStringLiteral("孔2"));                                 // 20261029 ZJH 第二点来源
        ps.set("refRow", 100.0); ps.set("refCol", 100.0);                      // 20261029 ZJH 参考第一点
        ps.set("refRow2", 100.0); ps.set("refCol2", 200.0);                    // 20261029 ZJH 参考第二点：沿列、长 100 ⇒ 参考角 0°
        ps.set("offsetAngle", 20.0);                                           // 20261029 ZJH 偏移角 20°
        putPoint(table, "孔1", 100.0, 100.0);                                   // 20261029 ZJH 当前第一点
        putPoint(table, "孔2", 200.0, 100.0);                                   // 20261029 ZJH 当前第二点：沿行、长 100 ⇒ 当前角 −90°、尺度 1
        // 20261029 ZJH 先不开尺度：刚体分支（VectorAngleToRigid 本来就带偏移角），作对照
        ps.set("useScale", false);                                             // 20261029 ZJH 关尺度
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);                            // 20261029 ZJH 量到
        const HHomMat2D hoRigid = table.frameMat(QStringLiteral("位置修正.base"));   // 20261029 ZJH 刚体基准
        CHECK(table.scalar("位置修正.rotation")[0].toDouble() == doctest::Approx(-70.0));   // 20261029 ZJH −90 + 20
        // 20261029 ZJH 再开尺度：同一组点、尺度恰为 1，基准必须与刚体分支一样
        ps.set("useScale", true);                                              // 20261029 ZJH 开尺度
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);                            // 20261029 ZJH 量到
        const double dRotOutDeg = table.scalar("位置修正.rotation")[0].toDouble();   // 20261029 ZJH 节点自己报的旋转量
        CHECK(dRotOutDeg == doctest::Approx(-70.0));                           // 20261029 ZJH 输出本来就带偏移角（原先也对）
        CHECK(table.scalar("位置修正.curAngle")[0].toDouble() == doctest::Approx(-70.0));   // 20261029 ZJH 当前角同上
        const HHomMat2D hoScale = table.frameMat(QStringLiteral("位置修正.base"));   // 20261029 ZJH 尺度分支的基准
        INFO("尺度分支基准旋转 = " << rotationOfBase(hoScale) * 180.0 / kPi << "°，rotation 输出 = " << dRotOutDeg << "°");
        CHECK(rotationOfBase(hoScale) == doctest::Approx(dRotOutDeg * kPi / 180.0).epsilon(1e-9));   // 20261029 ZJH 关键判据：矩阵与输出一致
        CHECK(radiusScaleOfBase(hoScale) == doctest::Approx(1.0).epsilon(1e-9));   // 20261029 ZJH 尺度恰为 1
        // 20261029 ZJH 逐点与刚体基准相同：参考第一点、参考第二点、一个远处的点
        for (const QPointF& pt : {QPointF(100.0, 100.0), QPointF(200.0, 100.0), QPointF(-50.0, 300.0)}) {   // 20261029 ZJH x = 列、y = 行
            const BasePoint a = transformBasePoint(hoRigid, pt.y(), pt.x());   // 20261029 ZJH 刚体基准的落点
            const BasePoint b = transformBasePoint(hoScale, pt.y(), pt.x());   // 20261029 ZJH 尺度基准的落点
            INFO("参考点 (" << pt.y() << ", " << pt.x() << ")：刚体 (" << a.dRow << ", " << a.dCol << ")，尺度 (" << b.dRow << ", " << b.dCol << ")");
            CHECK(std::fabs(a.dRow - b.dRow) < 1e-6);                          // 20261029 ZJH 行一致
            CHECK(std::fabs(a.dCol - b.dCol) < 1e-6);                          // 20261029 ZJH 列一致
        }
        // 20261029 ZJH 尺度不为 1 时：旋转仍等于输出、参考第一点仍精确落到当前第一点（偏移角绕当前点转，不挪它）
        putPoint(table, "孔2", 250.0, 100.0);                                   // 20261029 ZJH 当前第二点：沿行、长 150 ⇒ 尺度 1.5
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);                            // 20261029 ZJH 量到
        const HHomMat2D hoScale15 = table.frameMat(QStringLiteral("位置修正.base"));   // 20261029 ZJH 尺度 1.5 的基准
        CHECK(radiusScaleOfBase(hoScale15) == doctest::Approx(1.5).epsilon(1e-6));   // 20261029 ZJH 尺度照旧
        CHECK(rotationOfBase(hoScale15) == doctest::Approx(-70.0 * kPi / 180.0).epsilon(1e-9));   // 20261029 ZJH 旋转带偏移角
        const BasePoint pt1 = transformBasePoint(hoScale15, 100.0, 100.0);     // 20261029 ZJH 参考第一点经基准
        CHECK(std::fabs(pt1.dRow - 100.0) < 1e-6);                             // 20261029 ZJH 落到当前第一点（行）
        CHECK(std::fabs(pt1.dCol - 100.0) < 1e-6);                             // 20261029 ZJH 落到当前第一点（列）
    }
}

// ============================================================================
// ④ 参数校验与错误路径（放在 ③ 之前，因为它不需要图，跑得快）
// ============================================================================
TEST_CASE("位置修正 ④: 参数校验、上游缺字段 BadInput、上游 NaN 业务 NG、往返") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Fixture"));
    REQUIRE(pTool);
    QString strErr;
    ParamSet ps;

    // 20261101 ZJH 位置来源没选：参数照收（拒收会让整条流程实例化失败、整个工位起不来），跑的时候报配置错——判据见 ⑥
    CHECK(pTool->applyParams(ps, &strErr));
    ps.set("nodeA", QStringLiteral("找圆"));
    REQUIRE(pTool->applyParams(ps, &strErr));           // 单点来源只要 A 就够
    // 点+角度 / 两点 都要 B——20261101 ZJH F2：没选 B 也参数照收（拒收会让整条流程起不来），跑的时候报配置错，判据见 ⑥
    ps.set("sourceKind", QStringLiteral("pointAngle"));
    CHECK(pTool->applyParams(ps, &strErr));
    ps.set("sourceKind", QStringLiteral("twoPoints"));
    CHECK(pTool->applyParams(ps, &strErr));
    ps.set("nodeB", QStringLiteral("孔2"));
    // 两点来源：两个参考点重合要在参数层拒绝（方向与距离都没有定义）
    ps.set("refRow", 50.0); ps.set("refCol", 60.0);
    ps.set("refRow2", 50.0); ps.set("refCol2", 60.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("重合")));
    // 拒绝 = 一个字都没改：改回合法值应当立刻能过
    ps.set("refCol2", 160.0);
    REQUIRE(pTool->applyParams(ps, &strErr));

    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("位置修正");

    // ---- 上游缺字段 = 接线错误 → BadInput，报文点名缺哪个键 ----
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("找圆.row")));
    CHECK_FALSE(table.scalar("位置修正.ok")[0].toBool());

    // ---- 上游字段是字符串 = 同样按接线错误处理（toDouble() 会静默得 0，不能放行）----
    table.setScalar(QStringLiteral("找圆"), QStringLiteral("row"), {QStringLiteral("abc")});
    table.setScalar(QStringLiteral("找圆"), QStringLiteral("col"), {100.0});
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("不是数值")));

    // ---- 20260928 ZJH ⑤a：上游字段是多值（一图多件时的 rows……）= 接线错误 → BadInput 并点名几个值，不静默取第一个 ----
    table.setScalar(QStringLiteral("找圆"), QStringLiteral("row"), {100.0, 250.0});
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains(QStringLiteral("2 个值")));

    // ---- 上游 NaN = 业务结果（这一帧没量到）→ 状态 Ok、ok=false、**不发 base** ----
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    putPoint(table, "找圆", dNaN, dNaN);
    putPoint(table, "孔2", 100.0, 200.0);
    ctx.strError.clear();
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("位置修正.ok")[0].toBool());
    CHECK(ctx.strError.contains(QStringLiteral("没量到")));
    // 20260913 ZJH 关键：**基准没发**，于是下游经 ResultTable::frameMat 拿到单位阵、ROI 停在参考位置。
    // 20261101 ZJH 走引擎时下游不再照量：跟随基准的下游见到这条链断了，这一轮按失败报「上游没出位置基准」（TestFlowEngine 20261101）
    // 反过来若发一个含 NaN 的矩阵，下游每个 ROI 的中心都会变成 NaN，HALCON 报出来的错误码与真实原因无关
    CHECK_FALSE(table.hasFrameMat(QStringLiteral("位置修正.base")));
    // 参考位姿已知，叠加照画——现场一眼看得出「基准该在哪，而这一帧什么都没量到」
    CHECK(overlaysFromList(table.scalar("位置修正.overlay")).size() >= 2);

    // ---- save/load 往返逐位一致 ----
    QJsonObject o; pTool->save(o);
    CHECK(o.value("sourceKind").toString() == "twoPoints");
    CHECK(o.value("refCol2").toDouble() == doctest::Approx(160.0));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("Fixture"));
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}

// ============================================================================
// ⑥ 20261101 ZJH 用户 11-01 现场试用「位置修正根本没法用」：基准只用「把这一帧设为基准」按钮设，不自动设
// ============================================================================
// 20261101 ZJH 现场经过：把位置修正插到轮廓匹配后面，参考位姿缺省 (0, 0)，基准就把 (0, 0) 搬到当前匹配点上——下游四个卡尺整体
// 甩出几百像素，全报「量不到边」，看不出真正原因。改法：加一个隐藏参数 refTaught 记「参考位姿已设」，没设时照常算当前位姿、
// 写 cur* 输出与叠加（按钮要取它们），但不发基准、报配置错；没选位置来源也在跑的时候报配置错（不再在参数层拒收）。
// 老方案没有这个键：参考值有一个非零（两点时第二点不等于缺省 (0, 100)）就算已设
TEST_CASE("位置修正 ⑥: 未设基准报配置错不发基准、cur* 照写；没选来源报配置错；老方案按参考值兼容") {
    ToolRegistry registry;                                                     // 20261101 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadTool(registry, QStringLiteral("Fixture"));   // 20261101 ZJH 从插件目录建位置修正实例
    REQUIRE(pTool);                                                            // 20261101 ZJH 插件没装上就没得测
    ResultTable table;                                                         // 20261101 ZJH 手工喂上游标量的结果表
    RunContext rc; rc.pTable = &table;                                         // 20261101 ZJH 运行上下文指向这张表
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("位置修正");              // 20261101 ZJH 本节点名 = 输出键前缀
    QString strErr;                                                            // 20261101 ZJH applyParams 的拒绝原因

    // 20261101 ZJH refTaught 是隐藏参数：键在、值在，属性表不渲染（只由按钮写）
    bool bSawTaught = false;                                                   // 20261101 ZJH 规格表里有没有这个键
    for (const ParamSpec& s : pTool->paramSpecs()) {                           // 20261101 ZJH 逐条规格找
        if (s.strKey != QStringLiteral("refTaught")) continue;                 // 20261101 ZJH 不是它：看下一条
        bSawTaught = true;                                                     // 20261101 ZJH 找到了
        CHECK(s.tier == ParamTier::Hidden);                                    // 20261101 ZJH 不上属性表
        CHECK(s.type == ParamType::Bool);                                      // 20261101 ZJH 布尔
        CHECK_FALSE(s.varDefault.toBool());                                    // 20261101 ZJH 缺省假（新加的位置修正一律未设）
    }
    CHECK(bSawTaught);                                                         // 20261101 ZJH 必须声明了

    SUBCASE("没选位置来源：参数照收，跑的时候报配置错、说人话") {
        ParamSet ps;                                                           // 20261101 ZJH 全缺省：nodeA 空
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261101 ZJH 参数层不拒（拒了整条流程起不来）
        CHECK(pTool->run(ctx) == ToolStatus::ConfigError);                     // 20261101 ZJH 关键判据：配置错
        INFO("原因：" << ctx.strError.toStdString());
        CHECK(ctx.strError.contains(QStringLiteral("还没选位置来源")));          // 20261101 ZJH 现场看得懂的文案
        CHECK(ctx.strError.contains(QStringLiteral("位置来源")));               // 20261101 ZJH 点名去哪儿选
        CHECK_FALSE(table.hasFrameMat(QStringLiteral("位置修正.base")));        // 20261101 ZJH 不发基准
        CHECK_FALSE(table.scalar("位置修正.ok")[0].toBool());                   // 20261101 ZJH 不通过
    }

    // 20261101 ZJH F2 小尾巴：点+角度 / 两点来源下没选 B 原来在参数层拒收——会让整条流程实例化失败（工位起不来、试跑一帧都不出），
    // 与 nodeA 同一个坑。改成参数照收、跑的时候报配置错并说清去哪儿选
    SUBCASE("点+角度 / 两点没选 B：参数照收，跑的时候报配置错「还没选角度来源 / 第二点来源」") {
        ParamSet ps;                                                           // 20261101 ZJH 选了位置来源、没选 B
        ps.set("nodeA", QStringLiteral("匹配"));                                // 20261101 ZJH 位置来源
        ps.set("sourceKind", QStringLiteral("pointAngle"));                    // 20261101 ZJH 点 + 角度
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261101 ZJH 关键判据：参数层不拒
        putPoint(table, "匹配", 30.0, 40.0);                                    // 20261101 ZJH 位置来源有值
        CHECK(pTool->run(ctx) == ToolStatus::ConfigError);                     // 20261101 ZJH 配置错
        INFO("原因：" << ctx.strError.toStdString());
        CHECK(ctx.strError.contains(QStringLiteral("还没选角度来源")));          // 20261101 ZJH 说清缺的是角度来源
        CHECK_FALSE(table.hasFrameMat(QStringLiteral("位置修正.base")));        // 20261101 ZJH 不发基准
        ps.set("sourceKind", QStringLiteral("twoPoints"));                     // 20261101 ZJH 两点
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261101 ZJH 同样不拒
        CHECK(pTool->run(ctx) == ToolStatus::ConfigError);                     // 20261101 ZJH 配置错
        CHECK(ctx.strError.contains(QStringLiteral("还没选第二点来源")));        // 20261101 ZJH 说清缺的是第二点来源
    }

    SUBCASE("单点、参考位姿全 0、没有 refTaught 键：未设基准——cur* 照写、叠加照画、不发基准、报配置错") {
        ParamSet ps;                                                           // 20261101 ZJH 新插进来的位置修正：只选了来源
        ps.set("nodeA", QStringLiteral("匹配"));                                // 20261101 ZJH 位置来源
        ps.set("offsetRow", 2.0);                                              // 20261101 ZJH 偏移照样进 cur*（与已设时同一口径，示教 = cur*）
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261101 ZJH 参数合法
        putPoint(table, "匹配", 230.0, 310.0);                                  // 20261101 ZJH 当前点
        CHECK(pTool->run(ctx) == ToolStatus::ConfigError);                     // 20261101 ZJH 关键判据：未设基准 = 配置错
        INFO("原因：" << ctx.strError.toStdString());
        CHECK(ctx.strError.contains(QStringLiteral("还没设基准")));             // 20261101 ZJH 说清是什么没做
        CHECK(ctx.strError.contains(QStringLiteral("把这一帧设为基准")));       // 20261101 ZJH 说清怎么做
        CHECK_FALSE(table.hasFrameMat(QStringLiteral("位置修正.base")));        // 20261101 ZJH 关键判据：不发基准（原来把 (0,0) 搬到当前点发出去）
        CHECK(table.scalar("位置修正.curRow")[0].toDouble() == doctest::Approx(232.0));   // 20261101 ZJH 当前行（含偏移），按钮取它
        CHECK(table.scalar("位置修正.curCol")[0].toDouble() == doctest::Approx(310.0));   // 20261101 ZJH 当前列
        CHECK(table.scalar("位置修正.curAngle")[0].toDouble() == doctest::Approx(0.0).scale(1.0));   // 20261101 ZJH 单点不校正旋转：0
        CHECK(std::isnan(table.scalar("位置修正.shift")[0].toDouble()));       // 20261101 ZJH 没有参考就没有偏移量
        CHECK_FALSE(table.scalar("位置修正.ok")[0].toBool());                   // 20261101 ZJH 不通过
        CHECK(overlaysFromList(table.scalar("位置修正.overlay")).size() >= 2);  // 20261101 ZJH 当前位姿的十字照画（现场看得到要设的是哪儿）
    }

    SUBCASE("按钮设过基准：refTaught = 真，参考位姿全 0 也照发基准") {
        ParamSet ps;                                                           // 20261101 ZJH 参考恰在原点、已设
        ps.set("nodeA", QStringLiteral("匹配"));                                // 20261101 ZJH 位置来源
        ps.set("refTaught", true);                                             // 20261101 ZJH 按钮写的标记
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261101 ZJH 参数合法
        putPoint(table, "匹配", 30.0, 40.0);                                    // 20261101 ZJH 当前点
        REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());   // 20261101 ZJH 正常
        REQUIRE(table.hasFrameMat(QStringLiteral("位置修正.base")));            // 20261101 ZJH 发了基准
        const BasePoint pt = transformBasePoint(table.frameMat(QStringLiteral("位置修正.base")), 0.0, 0.0);   // 20261101 ZJH 参考点经基准
        CHECK(std::fabs(pt.dRow - 30.0) < 1e-6);                               // 20261101 ZJH 落到当前行
        CHECK(std::fabs(pt.dCol - 40.0) < 1e-6);                               // 20261101 ZJH 落到当前列
        QJsonObject o; pTool->save(o);                                         // 20261101 ZJH 存盘
        CHECK(o.value("refTaught").toBool());                                  // 20261101 ZJH 标记存进去了
    }

    SUBCASE("老方案没有 refTaught 键、参考位姿非零：算已设，照发基准") {
        ParamSet ps;                                                           // 20261101 ZJH 加这个键之前存的方案
        ps.set("nodeA", QStringLiteral("匹配"));                                // 20261101 ZJH 位置来源
        ps.set("refRow", 100.0); ps.set("refCol", 150.0);                      // 20261101 ZJH 早先手抄的参考位姿
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261101 ZJH 参数合法
        putPoint(table, "匹配", 130.0, 190.0);                                  // 20261101 ZJH 当前点
        REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());   // 20261101 ZJH 关键判据：老方案行为不变
        CHECK(table.hasFrameMat(QStringLiteral("位置修正.base")));              // 20261101 ZJH 发了基准
        QJsonObject o; pTool->save(o);                                         // 20261101 ZJH 存盘：写成显式已设
        CHECK(o.value("refTaught").toBool());                                  // 20261101 ZJH 往返稳定
    }

    SUBCASE("两点：未设时 cur* 含第二点；老方案只动过第二点也算已设") {
        ParamSet ps;                                                           // 20261101 ZJH 两点来源、参考全缺省
        ps.set("sourceKind", QStringLiteral("twoPoints"));                     // 20261101 ZJH 两点
        ps.set("nodeA", QStringLiteral("孔1"));                                 // 20261101 ZJH 第一点来源
        ps.set("nodeB", QStringLiteral("孔2"));                                 // 20261101 ZJH 第二点来源
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261101 ZJH 参数合法（缺省两参考点不重合）
        putPoint(table, "孔1", 100.0, 100.0);                                   // 20261101 ZJH 当前第一点
        putPoint(table, "孔2", 200.0, 100.0);                                   // 20261101 ZJH 当前第二点：沿行 ⇒ 当前角 −90°
        CHECK(pTool->run(ctx) == ToolStatus::ConfigError);                     // 20261101 ZJH 缺省参考 (0,0)-(0,100) 不算已设
        CHECK_FALSE(table.hasFrameMat(QStringLiteral("位置修正.base")));        // 20261101 ZJH 不发基准
        CHECK(firstOrNaN(table, "位置修正.curRow2") == doctest::Approx(200.0));   // 20261101 ZJH 第二点行，按钮取它填 refRow2
        CHECK(firstOrNaN(table, "位置修正.curCol2") == doctest::Approx(100.0));   // 20261101 ZJH 第二点列
        CHECK(table.scalar("位置修正.curAngle")[0].toDouble() == doctest::Approx(-90.0));  // 20261101 ZJH 当前角照算
        ps.set("refCol2", 160.0);                                              // 20261101 ZJH 老方案：只抄过第二点（第一点恰在原点）
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());   // 20261101 ZJH 参数合法
        REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());   // 20261101 ZJH 第二点不等于缺省：算已设
        CHECK(table.hasFrameMat(QStringLiteral("位置修正.base")));              // 20261101 ZJH 发了基准
        CHECK(firstOrNaN(table, "位置修正.curRow2") == doctest::Approx(200.0));   // 20261101 ZJH 已设时第二点也照写
    }
}

// ============================================================================
// ③ 端到端（总体计划 M2-T1 的验收判据）
// ============================================================================
namespace {
// 20260913 ZJH 合成参考图 400×400，暗底 40，三个特征各司其职：
//   · 亮圆盘 (100, 200) r=30      —— 给找圆定**位置**
//   · 亮横条 rows 240..260        —— 它的上边（row 240）给拟合直线定**角度**
//   · 亮竖条 cols 290..310, rows 300..380 —— 给卡尺量宽度 20，用来检验「ROI 有没有跟着走」
// 三个特征都在离图心 (200,200) 约 150 px 以内，整体旋转 10° 后仍全部在视野内
HImage synthFixtureScene() {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion disc;  disc.GenCircle(100.0, 200.0, 30.0);
    HRegion band;  band.GenRectangle1(240.0, 20.0, 260.0, 380.0);
    HRegion bar;   bar.GenRectangle1(300.0, 290.0, 380.0, 310.0);
    return img.PaintRegion(disc, 220.0, "fill").PaintRegion(band, 220.0, "fill").PaintRegion(bar, 220.0, "fill");
}
// 量一遍场景：找圆给圆心、拟合直线给横条上边的角度。两个算子都用**同一套参数**跑参考图与当前图，
// 差别只在图本身——这正是现场的用法（定位器的搜索范围要覆盖来料的变化量）
struct Measured { double dRow = 0, dCol = 0, dPhiDeg = 0; };
Measured measureScene(ITool* pCircle, ITool* pLine, const HImage& img, ResultTable* pTable) {
    pTable->setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = pTable;
    ToolContext ctxC(rc); ctxC.strNode = QStringLiteral("找圆");
    REQUIRE(pCircle->run(ctxC) == ToolStatus::Ok);
    ToolContext ctxL(rc); ctxL.strNode = QStringLiteral("拟合线");
    REQUIRE(pLine->run(ctxL) == ToolStatus::Ok);
    Measured m;
    m.dRow = pTable->scalar(QStringLiteral("找圆.row"))[0].toDouble();
    m.dCol = pTable->scalar(QStringLiteral("找圆.col"))[0].toDouble();
    m.dPhiDeg = pTable->scalar(QStringLiteral("拟合线.phi"))[0].toDouble();
    REQUIRE_FALSE(std::isnan(m.dRow));
    REQUIRE_FALSE(std::isnan(m.dPhiDeg));
    return m;
}
}   // namespace

TEST_CASE("位置修正 ③ 端到端: 找圆圆心 + 拟合直线角建基准，图旋转后卡尺 ROI 跟随") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pCircle = loadTool(registry, QStringLiteral("FindCircle"));
    std::unique_ptr<ITool> pLine = loadTool(registry, QStringLiteral("FitLine"));
    std::unique_ptr<ITool> pFixture = loadTool(registry, QStringLiteral("Fixture"));
    std::unique_ptr<ITool> pCaliper = loadTool(registry, QStringLiteral("Caliper"));
    REQUIRE(pCircle); REQUIRE(pLine); REQUIRE(pFixture); REQUIRE(pCaliper);
    QString strErr;

    // 定位器参数：搜索范围要覆盖来料变化（这里是 10° 的整体旋转），所以拟合直线给足垂直搜索半宽
    {
        ParamSet ps;
        ps.set("circleRoi", QVariantMap{{"row", 100.0}, {"col", 200.0}, {"radius", 30.0}});
        ps.set("numMeasures", 40);
        ps.set("diameterMin", -1e9); ps.set("diameterMax", 1e9);
        REQUIRE_MESSAGE(pCircle->applyParams(ps, &strErr), strErr.toStdString());
    }
    {
        ParamSet ps;
        // 横条上边名义在 row 240、沿列铺开；len2=50 的垂直搜索带足以罩住 10° 旋转带来的偏移
        ps.set("lineRoi", QVariantMap{{"row", 240.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 80.0}, {"len2", 50.0}});
        ps.set("numMeasures", 30);
        ps.set("angleRef", 0.0); ps.set("angleTol", 1e9);
        REQUIRE_MESSAGE(pLine->applyParams(ps, &strErr), strErr.toStdString());
    }

    const HImage imgRef = synthFixtureScene();
    ResultTable tabRef;
    const Measured mRef = measureScene(pCircle.get(), pLine.get(), imgRef, &tabRef);
    INFO("参考图量到：圆心(" << mRef.dRow << ", " << mRef.dCol << ") 角度=" << mRef.dPhiDeg);
    CHECK(mRef.dRow == doctest::Approx(100.0).epsilon(0.01));
    CHECK(mRef.dCol == doctest::Approx(200.0).epsilon(0.01));
    CHECK(std::fabs(mRef.dPhiDeg) < 0.05);   // 横条上边是水平的

    // ---- 卡尺在参考图上量竖条宽度 = 20 ----
    {
        ParamSet ps;
        // ROI 中心骑在竖条上（rows 300..380、cols 290..310 ⇒ 中心 (340, 300)），沿列扫描量宽
        ps.set("measureRoi", QVariantMap{{"row", 340.0}, {"col", 300.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 10.0}});
        ps.set("min", 15.0); ps.set("max", 25.0);
        REQUIRE_MESSAGE(pCaliper->applyParams(ps, &strErr), strErr.toStdString());
    }
    double dRefEdgeRow = 0.0, dRefEdgeCol = 0.0;
    {
        RunContext rc; rc.pTable = &tabRef;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("卡尺");
        REQUIRE(pCaliper->run(ctx) == ToolStatus::Ok);
        CHECK(tabRef.scalar("卡尺.value")[0].toDouble() == doctest::Approx(20.0).epsilon(0.05));
        CHECK(tabRef.scalar("卡尺.ok")[0].toBool());
        // 20260913 ZJH 记下参考图上量到的**第一条边的落点**。它才是「ROI 有没有跟着走」的强判据——
        // 宽度在小转角下区分力太弱：竖条转 10° 之后，一个没跟着走的 ROI 照样能斜着切到它、
        // 量出 20/cos10° ≈ 20.3 这种「看着也对」的数（第一版用例就是栽在这里）
        dRefEdgeRow = tabRef.scalar("卡尺.edge1Row")[0].toDouble();
        dRefEdgeCol = tabRef.scalar("卡尺.edge1Col")[0].toDouble();
        REQUIRE_FALSE(std::isnan(dRefEdgeCol));
    }

    // ---- 当前图 = 参考图整体绕图心旋转 10° ----
    // 20260913 ZJH 用 HALCON 自己的 affine_trans_image 生成，于是「特征搬到哪去了」由构造保证，
    // 不靠我另算一遍坐标（与 TestBaseTransform 判据 2、TestCaliper A1 同一手法）
    const double dRotRad = 10.0 * kPi / 180.0;
    HHomMat2D hoRot; hoRot.HomMat2dIdentity();
    hoRot = hoRot.HomMat2dRotate(dRotRad, 200.0, 200.0);
    const HImage imgCur = imgRef.AffineTransImage(hoRot, "bilinear", "false");

    ResultTable tabCur;
    const Measured mCur = measureScene(pCircle.get(), pLine.get(), imgCur, &tabCur);
    INFO("当前图量到：圆心(" << mCur.dRow << ", " << mCur.dCol << ") 角度=" << mCur.dPhiDeg);
    // 旋转确实发生了：角度约等于 10°，圆心也挪了位置
    CHECK(mCur.dPhiDeg == doctest::Approx(10.0).epsilon(0.02));
    CHECK(std::hypot(mCur.dRow - mRef.dRow, mCur.dCol - mRef.dCol) > 10.0);

    // ---- 位置修正：参考位姿 = 参考图量到的那一组 ----
    {
        ParamSet ps;
        ps.set("sourceKind", QStringLiteral("pointAngle"));
        ps.set("nodeA", QStringLiteral("找圆"));
        ps.set("nodeB", QStringLiteral("拟合线"));
        ps.set("refRow", mRef.dRow); ps.set("refCol", mRef.dCol); ps.set("refAngle", mRef.dPhiDeg);
        REQUIRE_MESSAGE(pFixture->applyParams(ps, &strErr), strErr.toStdString());
    }
    {
        RunContext rc; rc.pTable = &tabCur;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("位置修正");
        REQUIRE(pFixture->run(ctx) == ToolStatus::Ok);
        CHECK(tabCur.scalar("位置修正.ok")[0].toBool());
        CHECK(tabCur.scalar("位置修正.rotation")[0].toDouble() == doctest::Approx(10.0).epsilon(0.02));
    }

    // ---- 关键判据：卡尺不改一个参数，接上基准后在旋转图上仍量出宽 20 ----
    const HHomMat2D hoBase = tabCur.frameMat(QStringLiteral("位置修正.base"));
    // 20260913 ZJH 真值：参考图上那条边**物理上**被转到哪去了，由生成当前图的同一个矩阵 hoRot 给出，
    // 不靠我另算一遍（transformBasePoint 与 affine_trans_image 同属像素口径）
    const BasePoint ptTrue = transformBasePoint(hoRot, dRefEdgeRow, dRefEdgeCol);
    double dWithBaseDev = 0.0, dNoBaseDev = 0.0;
    {
        RunContext rc; rc.pTable = &tabCur;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("卡尺");
        ctx.hoBase = hoBase;
        REQUIRE(pCaliper->run(ctx) == ToolStatus::Ok);
        const double dRow = tabCur.scalar("卡尺.edge1Row")[0].toDouble();
        const double dCol = tabCur.scalar("卡尺.edge1Col")[0].toDouble();
        REQUIRE_FALSE(std::isnan(dCol));
        dWithBaseDev = std::hypot(dRow - ptTrue.dRow, dCol - ptTrue.dCol);
        INFO("接基准：量到宽 " << tabCur.scalar("卡尺.value")[0].toDouble()
             << "，边落在 (" << dRow << ", " << dCol << ")，真值 (" << ptTrue.dRow << ", " << ptTrue.dCol
             << ")，偏差 " << dWithBaseDev << " px");
        CHECK(tabCur.scalar("卡尺.value")[0].toDouble() == doctest::Approx(20.0).epsilon(0.05));
        CHECK(tabCur.scalar("卡尺.ok")[0].toBool());
        // **核心判据**：量到的那条边就落在「参考边被同一个旋转搬过去」的地方，1 px 以内
        CHECK(dWithBaseDev < 1.0);
    }
    // ---- 分辨力自证：不接基准（单位阵）时，量到的边明显不在该在的地方 ----
    // 没有这一条，上面那句「偏差 < 1 px」可能只是因为竖条恰好还在原处，用例对基准是否生效零区分力。
    // 注意判据不能只看**宽度**：竖条转 10° 之后，一个没跟着走的 ROI 照样能斜着切到它、量出
    // 20/cos10° ≈ 20.3 这种落在判定窗内的数——第一版用例就是这么误判成通过的
    {
        RunContext rc; rc.pTable = &tabCur;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("卡尺");
        ctx.hoBase.HomMat2dIdentity();
        REQUIRE(pCaliper->run(ctx) == ToolStatus::Ok);
        const double dRow = tabCur.scalar("卡尺.edge1Row")[0].toDouble();
        const double dCol = tabCur.scalar("卡尺.edge1Col")[0].toDouble();
        dNoBaseDev = std::isnan(dCol) ? 1e9 : std::hypot(dRow - ptTrue.dRow, dCol - ptTrue.dCol);
        INFO("不接基准：量到宽 " << tabCur.scalar("卡尺.value")[0].toDouble()
             << "，边偏差 " << dNoBaseDev << " px");
        CHECK(dNoBaseDev > 5.0);                    // 没跟上：边落点明显偏掉（或压根量不到）
        CHECK(dNoBaseDev > dWithBaseDev * 5.0);     // 两者差一个量级，判据确实在分辨「跟没跟上」
    }
}
