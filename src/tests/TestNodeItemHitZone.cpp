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

// 20260914 ZJH M0-T5：卡片命中区域的几何契约。
//
// 守的是什么：NodeItem 原来**没有**重写 shape()，基类 QGraphicsItem::shape() 返回的是 boundingRect()，
// 而 boundingRect() 为了容下选中时那圈画在 -1 处、笔宽还向外占半像素的 2px 外框，四周各多留了 2px。
// 于是卡片外那一圈空白连同四个被圆角切掉的角落全是可点中的。后果不只是"点歪了也能选中"——卡片在画布上
// 密排时，相邻两张卡的这圈余量会**互相重叠**，落在重叠区的那一下由 Z 序决定归谁，用户看着自己点的是 A
// 却选中了 B；橡皮筋框选与连线的碰撞检测走的同样是 shape()，一并受影响。
//
// 能在这个进程里测的原因与本文件上半部分同理：cardShape() 是 static、纯函数、只由编译期常量决定，
// QPainterPath/QRectF 都是不需要 QGuiApplication 的几何类型（构造一个真 NodeItem 才需要，见文件头注）。
TEST_CASE("NodeItem 卡片命中区域") {
    const QPainterPath path = NodeItem::cardShape();
    const QRectF rcCard(0.0, 0.0, static_cast<double>(NodeItem::kNodeW),
                        static_cast<double>(NodeItem::kHeadH + NodeItem::kBodyH));

    SUBCASE("卡片中心与四条边的中点都在命中区内") {
        CHECK(path.contains(rcCard.center()));
        CHECK(path.contains(QPointF(rcCard.center().x(), 1.0)));                  // 上边中点内侧
        CHECK(path.contains(QPointF(rcCard.center().x(), rcCard.bottom() - 1.0)));   // 下边中点内侧
        CHECK(path.contains(QPointF(1.0, rcCard.center().y())));                  // 左边中点内侧
        CHECK(path.contains(QPointF(rcCard.right() - 1.0, rcCard.center().y())));
    }

    SUBCASE("四个圆角切掉的角落不在命中区内") {
        // 20260914 ZJH 圆角半径 6（NodeItem.cpp 的 kRadius）。正四角那一点落在圆弧外侧，是"看得见是空白"
        // 的地方——它必须点不中，否则两张斜对角相邻的卡片会在各自的角上互相抢点击
        CHECK_FALSE(path.contains(QPointF(0.5, 0.5)));                                   // 左上
        CHECK_FALSE(path.contains(QPointF(rcCard.right() - 0.5, 0.5)));                  // 右上
        CHECK_FALSE(path.contains(QPointF(0.5, rcCard.bottom() - 0.5)));                 // 左下
        CHECK_FALSE(path.contains(QPointF(rcCard.right() - 0.5, rcCard.bottom() - 0.5)));   // 右下
    }

    SUBCASE("卡片之外的那圈余量不在命中区内") {
        // 20260914 ZJH 这是这次修复的核心：boundingRect() 在四周各留了 2px 给选中外框，那圈余量
        // **不是**卡片。不重写 shape() 时下面四条全会失败（基类返回的正是 boundingRect）
        CHECK_FALSE(path.contains(QPointF(rcCard.center().x(), -1.0)));               // 卡片上方
        CHECK_FALSE(path.contains(QPointF(rcCard.center().x(), rcCard.bottom() + 1.0)));
        CHECK_FALSE(path.contains(QPointF(-1.0, rcCard.center().y())));               // 卡片左侧
        CHECK_FALSE(path.contains(QPointF(rcCard.right() + 1.0, rcCard.center().y())));
    }

    SUBCASE("命中区必须整个落在 boundingRect 之内（QGraphicsItem 的硬性契约）") {
        // 20260914 ZJH Qt 要求 shape() ⊆ boundingRect()，否则场景的索引会漏掉超出的那部分，
        // 表现为"某些角度点不中"或拖动后留残影。boundingRect 是卡片四周各放 2px
        const QRectF rcBounding(-2.0, -2.0, NodeItem::kNodeW + 4.0, NodeItem::kHeadH + NodeItem::kBodyH + 4.0);
        CHECK(rcBounding.contains(path.boundingRect()));
    }

    SUBCASE("「运行到此」热区仍整个落在命中区内") {
        // 20260914 ZJH 收窄 shape() 不能把上半部分那块 ▶ 热区切掉一角：它贴着标题条右上角，而右上角
        // 正是被圆角削掉的位置。热区中心与它的左下内侧必须仍然点得中，否则这次修复会顺手弄坏一个按钮
        const QRectF rcRun = NodeItem::runButtonRect();
        CHECK(path.contains(rcRun.center()));
        CHECK(path.contains(QPointF(rcRun.left() + 1.0, rcRun.bottom() - 1.0)));
    }
}

// 20260918 ZJH 用户 09-18 节点勾选：标题条左侧那个勾选框的热区。与右侧的 ▶ 是同一套讲究——
// 够大好点、不下探进卡片体、与 ▶ 不重叠（两者语义天差地别：一个跑一次，一个从此不跑，误触代价不对称）
TEST_CASE("NodeItem 启用勾选框热区几何") {
    const QRectF rcBox = NodeItem::enableBoxRect();
    const QRectF rcRun = NodeItem::runButtonRect();

    SUBCASE("贴着标题条左上角的正方形，边长等于标题条高") {
        CHECK(rcBox.width() == doctest::Approx(static_cast<double>(NodeItem::kHeadH)));
        CHECK(rcBox.height() == doctest::Approx(static_cast<double>(NodeItem::kHeadH)));
        CHECK(rcBox.left() == doctest::Approx(0.0));
        CHECK(rcBox.top() == doctest::Approx(0.0));
        CHECK(rcBox.bottom() == doctest::Approx(static_cast<double>(NodeItem::kHeadH)));   // 不下探进卡片体
    }

    SUBCASE("与运行热区不重叠") {
        // 20260918 ZJH 两块热区一左一右，中间隔着标题文字。重叠的话点一下会既跑一次又停用它，
        // 那是两个方向相反的动作同时发生
        CHECK_FALSE(rcBox.intersects(rcRun));
        CHECK(rcBox.right() <= rcRun.left());
    }

    SUBCASE("卡片体里的点不落在勾选框上") {
        const QPointF ptBody(4.0, NodeItem::kHeadH + 5.0);
        CHECK_FALSE(rcBox.contains(ptBody));
    }
}
