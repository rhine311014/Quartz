// 20261019 ZJH Q14a 操作员界面设计器的几何纯函数（设计 R1 / R2 / R9）。
// 设计页与运行画面只把鼠标位置 / 部件尺寸递进来，判据全在 UiGeometry：吸网格、夹进工作区、映射到中央区（相邻的边映射后仍相邻）、
// 等比缩放不放大、群组对齐六种、手柄命中与改大小（吸网格、最小尺寸、不出工作区、贴边小控件推另一条边）、一群一起挪、遮挡比例
#include <doctest/doctest.h>

#include "UiGeometry.h"

using namespace quartz::ui;

TEST_CASE("Q14a UiGeometry: snapping rounds to the nearest grid line, symmetric for negatives, off for grid 1 or less") {
    CHECK(uiSnap(14, 10) == 10);
    CHECK(uiSnap(15, 10) == 20);   // 20261019 ZJH 正好一半：进位
    CHECK(uiSnap(16, 10) == 20);
    CHECK(uiSnap(0, 10) == 0);
    CHECK(uiSnap(-14, 10) == -10);
    CHECK(uiSnap(-16, 10) == -20);
    CHECK(uiSnap(17, 1) == 17);    // 20261019 ZJH 网格 1：不吸
    CHECK(uiSnap(17, 0) == 17);
}

TEST_CASE("Q14a UiGeometry: clamping moves a rect inside and shrinks one larger than the view") {
    const QSize szView(1200, 800);
    CHECK(uiClampInto(QRect(1150, 790, 100, 100), szView) == QRect(1100, 700, 100, 100));
    CHECK(uiClampInto(QRect(-5, -5, 10, 10), szView) == QRect(0, 0, 10, 10));
    CHECK(uiClampInto(QRect(100, 100, 2000, 10), szView) == QRect(0, 100, 1200, 10));   // 20261019 ZJH 比工作区还宽：缩到工作区宽、贴左
    CHECK(uiClampInto(QRect(10, 10, 50, 50), szView) == QRect(10, 10, 50, 50));         // 20261019 ZJH 本来就在里面：不动
    CHECK(uiClampInto(QRect(10, 10, 0, 5), szView) == QRect(10, 10, 0, 5));             // 20261019 ZJH 零尺寸原样（调用方先补）
}

TEST_CASE("Q14a UiGeometry: mapping scales each axis on its own and keeps shared edges shared") {
    const QSize szDesign(1200, 800);
    CHECK(uiMapRect(QRect(202, 0, 696, 800), szDesign, szDesign) == QRect(202, 0, 696, 800));   // 20261019 ZJH 1 : 1 原样
    // 20261019 ZJH 横 1.25、纵 0.5：各按各的比例
    CHECK(uiMapRect(QRect(400, 400, 400, 200), szDesign, QSize(1500, 400)) == QRect(500, 200, 500, 100));
    // 20261019 ZJH 左右两块严丝合缝：映射到 1001 宽（600 × 1001 / 1200 = 500.5）也共用同一条边，不叠不裂
    const QSize szHost(1001, 613);
    const QRect rcA = uiMapRect(QRect(0, 0, 600, 400), szDesign, szHost);
    const QRect rcB = uiMapRect(QRect(600, 0, 600, 400), szDesign, szHost);
    CHECK(rcA.x() + rcA.width() == rcB.x());
    CHECK(rcB.x() + rcB.width() == 1001);   // 20261019 ZJH 贴右缘的映射后仍贴右缘
    CHECK(rcA.height() == rcB.height());
    CHECK(uiMapRect(QRect(0, 0, 1, 1), szDesign, QSize(100, 100)).size() == QSize(1, 1));   // 20261019 ZJH 不到 1 像素取 1
    CHECK(uiMapRect(QRect(5, 5, 10, 10), QSize(0, 0), QSize(100, 100)) == QRect(5, 5, 10, 10));   // 20261019 ZJH 设计尺寸非法：原样
}

TEST_CASE("Q14a UiGeometry: the designer fit scale never enlarges and keeps the aspect ratio") {
    CHECK(uiFitScale(QSize(1200, 800), QSize(600, 800)) == doctest::Approx(0.5).epsilon(1e-9));
    CHECK(uiFitScale(QSize(1200, 800), QSize(1200, 400)) == doctest::Approx(0.5).epsilon(1e-9));
    CHECK(uiFitScale(QSize(1200, 800), QSize(2400, 1600)) == 1.0);   // 20261019 ZJH 不放大
    CHECK(uiFitScale(QSize(1200, 800), QSize(0, 0)) == 1.0);         // 20261019 ZJH 还没尺寸：先按 1 : 1
    CHECK(uiFitScale(QSize(0, 800), QSize(600, 600)) == 1.0);
}

TEST_CASE("Q14a UiGeometry: six group alignments follow the last selected rect and keep every size") {
    const QVector<QRect> vec{QRect(10, 10, 100, 50), QRect(200, 100, 60, 30)};   // 20261019 ZJH 主控件是第二个（最后选中）
    const auto alignedA = [&](UiAlign e) { return uiAlignRects(vec, 1, e).at(0); };
    CHECK(alignedA(UiAlign::Left) == QRect(200, 10, 100, 50));
    CHECK(alignedA(UiAlign::HCenter) == QRect(180, 10, 100, 50));   // 20261019 ZJH 200 + (60 − 100) / 2
    CHECK(alignedA(UiAlign::Right) == QRect(160, 10, 100, 50));     // 20261019 ZJH 右边 = 260
    CHECK(alignedA(UiAlign::Top) == QRect(10, 100, 100, 50));
    CHECK(alignedA(UiAlign::VCenter) == QRect(10, 90, 100, 50));    // 20261019 ZJH 100 + (30 − 50) / 2
    CHECK(alignedA(UiAlign::Bottom) == QRect(10, 80, 100, 50));     // 20261019 ZJH 下边 = 130
    for (UiAlign e : {UiAlign::Left, UiAlign::HCenter, UiAlign::Right, UiAlign::Top, UiAlign::VCenter, UiAlign::Bottom}) {
        CHECK(uiAlignRects(vec, 1, e).at(1) == vec.at(1));   // 20261019 ZJH 主控件不动
    }
    CHECK(uiAlignRects(vec, 2, UiAlign::Left) == vec);    // 20261019 ZJH 主控件越界：原样
    CHECK(uiAlignRects(vec, -1, UiAlign::Left) == vec);
}

TEST_CASE("Q14a UiGeometry: handles sit on corners and edge midpoints and corners win over edges") {
    const QRect rc(100, 100, 200, 100);
    CHECK(uiHandleRect(rc, UiHandle::TopLeft, 8) == QRect(96, 96, 8, 8));
    CHECK(uiHandleRect(rc, UiHandle::Right, 8) == QRect(296, 146, 8, 8));       // 20261019 ZJH 右边中点 (300, 150)
    CHECK(uiHandleRect(rc, UiHandle::BottomRight, 8) == QRect(296, 196, 8, 8));
    CHECK(uiHandleRect(rc, UiHandle::None, 8) == QRect());
    CHECK(uiHandleAt(rc, QPoint(100, 100), 8) == UiHandle::TopLeft);
    CHECK(uiHandleAt(rc, QPoint(300, 150), 8) == UiHandle::Right);
    CHECK(uiHandleAt(rc, QPoint(200, 100), 8) == UiHandle::Top);
    CHECK(uiHandleAt(rc, QPoint(100, 200), 8) == UiHandle::BottomLeft);
    CHECK(uiHandleAt(rc, QPoint(150, 150), 8) == UiHandle::None);   // 20261019 ZJH 块体中间：不是手柄（是移动）
    CHECK(uiHandleAt(QRect(0, 0, 10, 10), QPoint(3, 3), 8) == UiHandle::TopLeft);   // 20261019 ZJH 小控件上角与边的方块重叠：角优先
}

TEST_CASE("Q14a UiGeometry: resizing snaps moved edges, respects the minimum and the view, and pushes back an undersized widget at the border") {
    const QSize szView(1200, 800);
    const QSize szMin(40, 30);
    const QRect rc(100, 100, 200, 100);
    CHECK(uiResizeRect(rc, UiHandle::BottomRight, QPoint(33, 17), szMin, szView, 10) == QRect(100, 100, 230, 120));   // 20261019 ZJH 右 333→330、下 217→220
    CHECK(uiResizeRect(rc, UiHandle::BottomRight, QPoint(33, 17), szMin, szView, 0) == QRect(100, 100, 233, 117));    // 20261019 ZJH 不吸
    CHECK(uiResizeRect(rc, UiHandle::Left, QPoint(250, 0), szMin, szView, 10) == QRect(260, 100, 40, 100));           // 20261019 ZJH 拖过头：左边让到最小宽
    CHECK(uiResizeRect(rc, UiHandle::TopLeft, QPoint(-500, -500), szMin, szView, 10) == QRect(0, 0, 300, 200));       // 20261019 ZJH 不出左上
    CHECK(uiResizeRect(rc, UiHandle::Right, QPoint(2000, 0), szMin, szView, 10) == QRect(100, 100, 1100, 100));      // 20261019 ZJH 不出右缘
    CHECK(uiResizeRect(rc, UiHandle::Top, QPoint(0, 95), szMin, szView, 0) == QRect(100, 170, 200, 30));             // 20261019 ZJH 上边让到最小高
    CHECK(uiResizeRect(rc, UiHandle::None, QPoint(10, 10), szMin, szView, 10) == rc);
    // 20261019 ZJH 旧文件里比下限还小、贴着右缘的控件：右边已顶到 1200、宽仍不够 80 → 整块往左推
    CHECK(uiResizeRect(QRect(1150, 0, 50, 50), UiHandle::Right, QPoint(5, 0), QSize(80, 30), szView, 10) == QRect(1120, 0, 80, 50));
}

TEST_CASE("Q14a UiGeometry: every handle centre and the remaining resize edges, caps and minimums") {
    const QRect rc(100, 100, 200, 100);   // 20261019 ZJH 评审 B-17：八个手柄的中心都核
    CHECK(uiHandleRect(rc, UiHandle::Top, 8) == QRect(196, 96, 8, 8));           // 20261019 ZJH (200, 100)
    CHECK(uiHandleRect(rc, UiHandle::TopRight, 8) == QRect(296, 96, 8, 8));      // 20261019 ZJH (300, 100)
    CHECK(uiHandleRect(rc, UiHandle::Bottom, 8) == QRect(196, 196, 8, 8));       // 20261019 ZJH (200, 200)
    CHECK(uiHandleRect(rc, UiHandle::BottomLeft, 8) == QRect(96, 196, 8, 8));    // 20261019 ZJH (100, 200)
    CHECK(uiHandleRect(rc, UiHandle::Left, 8) == QRect(96, 146, 8, 8));          // 20261019 ZJH (100, 150)
    CHECK(uiHandleAt(rc, QPoint(300, 100), 8) == UiHandle::TopRight);
    CHECK(uiHandleAt(rc, QPoint(200, 200), 8) == UiHandle::Bottom);
    CHECK(uiHandleAt(rc, QPoint(100, 150), 8) == UiHandle::Left);
    CHECK(uiHandleAt(rc, QPoint(300, 200), 8) == UiHandle::BottomRight);
    const QSize szView(1200, 800);
    const QSize szMin(40, 30);
    CHECK(uiResizeRect(rc, UiHandle::BottomRight, QPoint(0, 2000), szMin, szView, 10) == QRect(100, 100, 200, 700));   // 20261019 ZJH 往下拖出界：下边封顶在 800，不整块上移
    CHECK(uiResizeRect(rc, UiHandle::Bottom, QPoint(0, -95), szMin, szView, 0) == QRect(100, 100, 200, 30));           // 20261019 ZJH 下边往上拖过头：守最小高
    CHECK(uiResizeRect(rc, UiHandle::BottomLeft, QPoint(-17, 23), szMin, szView, 10) == QRect(80, 100, 220, 120));     // 20261019 ZJH 左下：左边与下边
    CHECK(uiResizeRect(rc, UiHandle::TopRight, QPoint(23, -17), szMin, szView, 10) == QRect(100, 80, 220, 120));       // 20261019 ZJH 右上：右边与上边
    CHECK(uiResizeRect(rc, UiHandle::Bottom, QPoint(5, 23), szMin, szView, 10) == QRect(100, 100, 200, 120));          // 20261019 ZJH 下边：只动下边
    CHECK(uiResizeRect(rc, UiHandle::TopLeft, QPoint(500, 500), szMin, szView, 0) == QRect(260, 170, 40, 30));         // 20261019 ZJH 左上往里拖过头：守最小尺寸
}

TEST_CASE("Q14a UiGeometry: a group move stops at the bottom edge too") {
    const QVector<QRect> vec{QRect(100, 100, 100, 100), QRect(300, 150, 50, 50)};   // 20261019 ZJH 评审 B-18
    CHECK(uiMoveGroup(vec, 1, QPoint(0, 2000), QSize(1200, 800), 10) == QVector<QRect>{QRect(100, 700, 100, 100), QRect(300, 750, 50, 50)});
}

TEST_CASE("Q14a UiGeometry: a group move snaps the primary, keeps relative offsets and stops the whole group at the border") {
    const QSize szView(1200, 800);
    const QVector<QRect> vec{QRect(100, 100, 100, 100), QRect(300, 150, 50, 50)};   // 20261019 ZJH 主控件是第二个
    CHECK(uiMoveGroup(vec, 1, QPoint(13, 6), szView, 10) == QVector<QRect>{QRect(110, 110, 100, 100), QRect(310, 160, 50, 50)});   // 20261019 ZJH 主控件 (313,156) 吸成 (310,160)
    CHECK(uiMoveGroup(vec, 1, QPoint(2000, 0), szView, 10) == QVector<QRect>{QRect(950, 100, 100, 100), QRect(1150, 150, 50, 50)});   // 20261019 ZJH 整群顶到右缘停下
    CHECK(uiMoveGroup(vec, 1, QPoint(-500, -500), szView, 10) == QVector<QRect>{QRect(0, 0, 100, 100), QRect(200, 50, 50, 50)});
    CHECK(uiMoveGroup(vec, 1, QPoint(1, 0), szView, 0) == QVector<QRect>{QRect(101, 100, 100, 100), QRect(301, 150, 50, 50)});   // 20261019 ZJH 方向键：按像素
    CHECK(uiMoveGroup(vec, 5, QPoint(1, 0), szView, 0) == vec);   // 20261019 ZJH 主控件越界：原样
}

TEST_CASE("Q14a UiGeometry: the covered fraction counts only widgets above and the union of their overlaps") {
    const QRect rcT(0, 0, 100, 100);
    CHECK(uiCoveredFraction({rcT}, 0) == 0.0);
    CHECK(uiCoveredFraction({rcT, QRect(50, 0, 100, 100)}, 0) == doctest::Approx(0.5).epsilon(1e-9));
    CHECK(uiCoveredFraction({rcT, QRect(50, 0, 100, 100), QRect(0, 50, 100, 100)}, 0) == doctest::Approx(0.75).epsilon(1e-9));   // 20261019 ZJH 并集，重叠的那一角不算两次
    CHECK(uiCoveredFraction({QRect(0, 0, 100, 100), rcT}, 1) == 0.0);    // 20261019 ZJH 下面的不算
    CHECK(uiCoveredFraction({rcT, QRect(100, 0, 10, 10)}, 0) == 0.0);    // 20261019 ZJH 边挨着不算盖
    CHECK(uiCoveredFraction({rcT, QRect(-10, -10, 200, 200)}, 0) == 1.0);
    CHECK(uiCoveredFraction({rcT}, 3) == 0.0);                           // 20261019 ZJH 越界
}
