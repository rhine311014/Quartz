// 20260909 ZJH U1-d Task 3 修复轮 1（I1 附带）：节点卡「运行到此」▶ 热区的几何契约回归。
//
// 为什么只测几何、不测事件：NodeItem 是 QGraphicsObject，构造函数里要读主题令牌、造 QFont、算
// QFontMetricsF——那些都要求进程里先有 QGuiApplication，而本测试可执行文件起的是 QCoreApplication
// （见 TestMain.cpp）。把整个测试二进制升级成 QApplication 会连带要求平台插件（headless 跑还得部署
// qoffscreen.dll，见项目已知陷阱），代价与风险都远超本条要守的东西。
//
// 那么这里守的是什么：`runButtonRect()` 是 static、纯函数、只由两个编译期常量决定，不碰任何图元状态，
// 因而可以在没有 QGuiApplication 的进程里直接调。它同时是**三处**判断的唯一判据——mousePressEvent
// （命中即发 runRequested）、mouseReleaseEvent（修复轮 1 I1：命中即吃掉、不让基类把选中挪过来）、
// paint（画三角）。这块矩形一旦被改歪（比如有人把标题条高度或卡片宽度调了却忘了这里），三处会一起
// 走样且没有任何编译错误。本用例把它钉住。
//
// 没被本用例覆盖的部分，如实记在这里：`mouseReleaseEvent` 的重写本身（"按下点在热区内就不调基类"）
// 需要真的送一个 QGraphicsSceneMouseEvent 才能验，超出本文件的手段范围，靠一次性驱动程序 + 走查覆盖。
#include "NodeItem.h"

#include <doctest/doctest.h>

using quartz::ui::NodeItem;

TEST_CASE("NodeItem 运行到此热区几何") {
    const QRectF rcRun = NodeItem::runButtonRect();

    SUBCASE("热区是贴着标题条右上角的正方形，边长等于标题条高") {
        // 20260909 ZJH 正方形、边长 = kHeadH：设计给的手感值，也是"点得中"的下限（24 px 约等于一个
        // 常规工具栏按钮）。宽高分别断言而不是只比面积——写成长方形同样能凑出面积
        CHECK(rcRun.width() == doctest::Approx(static_cast<double>(NodeItem::kHeadH)));
        CHECK(rcRun.height() == doctest::Approx(static_cast<double>(NodeItem::kHeadH)));
        CHECK(rcRun.top() == doctest::Approx(0.0));                                            // 顶边与卡片顶边齐平
        CHECK(rcRun.right() == doctest::Approx(static_cast<double>(NodeItem::kNodeW)));        // 右边与卡片右边齐平
        CHECK(rcRun.bottom() == doctest::Approx(static_cast<double>(NodeItem::kHeadH)));       // 底边不越过标题条
    }

    SUBCASE("热区落在标题条内，不侵占卡片体") {
        // 20260909 ZJH 卡片体（kHeadH 以下）是显示运行态两行文字的地方，双击那里将来可能有别的语义；
        // 热区一旦下探进去，用户点"OK / 12.3 ms"那两行就会莫名其妙跑一次流程
        const QPointF ptBody(NodeItem::kNodeW - 2.0, NodeItem::kHeadH + 5.0);   // 体内右上角附近
        CHECK_FALSE(rcRun.contains(ptBody));
    }

    SUBCASE("标题文字起始处不在热区内") {
        // 20260909 ZJH 标题从左侧 kTextMargin（10）处开始画。那一带必须不属于热区，否则用户双击标题
        // 改名时会先触发一次「运行到此」
        CHECK_FALSE(rcRun.contains(QPointF(10.0, NodeItem::kHeadH / 2.0)));
        CHECK_FALSE(rcRun.contains(QPointF(NodeItem::kNodeW - NodeItem::kHeadH - 1.0, NodeItem::kHeadH / 2.0)));
    }

    SUBCASE("热区中心命中") {
        // 20260909 ZJH 正向断言：三角形画在这块矩形内缩 5 px 处，中心点必然命中
        CHECK(rcRun.contains(rcRun.center()));
        CHECK(rcRun.contains(QPointF(NodeItem::kNodeW - 2.0, 2.0)));   // 右上角内侧一点
    }

    SUBCASE("标题可用宽扣掉热区之后仍为正") {
        // 20260909 ZJH rebuildTextCache/paint 用 kNodeW - 2*kTextMargin - kHeadH 当标题省略宽。若哪天卡片
        // 变窄或标题条变高把它算成负数，QFontMetricsF::elidedText 会退化成空串，卡片上再也看不到节点名
        const double dTitleW = NodeItem::kNodeW - 2.0 * 10.0 - NodeItem::kHeadH;   // 10 = NodeItem.cpp 的 kTextMargin
        CHECK(dTitleW > 0.0);
    }
}
