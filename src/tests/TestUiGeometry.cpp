// 20261019 ZJH Q14a 操作员界面设计器的几何纯函数（设计 R1 / R2 / R9）。
// 设计页与运行画面只把鼠标位置 / 部件尺寸递进来，判据全在 UiGeometry：吸网格、夹进工作区、映射到中央区（相邻的边映射后仍相邻）、
// 等比缩放不放大、群组对齐六种、手柄命中与改大小（吸网格、最小尺寸、不出工作区、贴边小控件推另一条边）、一群一起挪、遮挡比例
#include <doctest/doctest.h>

#include "UiGeometry.h"
#include "GridShape.h"   // 20261109 ZJH G1：生产网格的行列（骨架分格照它）

#include <algorithm>     // 20261109 ZJH G1：std::min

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

// 20261109 ZJH G1（用户 11-09「界面这个和生产主界面显示不一致」）：设计页工位画面骨架的分格照生产网格——行列 = gridShape（不是格数开方），
// 一页最多 9 格只画第一页，标题逐格照标题表，按行先后铺满等分
TEST_CASE("G1 UiGeometry: the station grid skeleton splits like the production grid - rows and columns from gridShape, at most the first 9 titles, titles cell by cell, row-major equal cells") {
    const QRectF rc(10.0, 20.0, 600.0, 300.0);   // 20261109 ZJH 骨架矩形（左上角不在原点：核偏移也算进去）
    // 20261109 ZJH 格数 → 生产的行列（与 TestGridShape 的表同一口径；同时拿生产 gridShape 对一遍）
    struct Row { int nTitles, nRows, nCols; };
    const Row arrRows[] = {{1, 1, 1}, {2, 1, 2}, {3, 2, 2}, {4, 2, 2}, {5, 2, 3}, {6, 2, 3}, {7, 3, 3}, {9, 3, 3}, {10, 3, 3}};
    for (const Row& r : arrRows) {   // 20261109 ZJH 每一种格数
        QStringList lstTitles;   // 20261109 ZJH 标题表：格1 · 软触发 … 格N · 软触发
        for (int i = 1; i <= r.nTitles; ++i) lstTitles << QStringLiteral("格%1 · 软触发").arg(i);
        const QVector<UiGridCell> vec = uiStationGridCells(lstTitles, rc);   // 20261109 ZJH 被测
        const int nShown = std::min(r.nTitles, 9);   // 20261109 ZJH 只画第一页
        const GridShape shape = gridShape(nShown);   // 20261109 ZJH 生产的行列
        CAPTURE(r.nTitles);
        CHECK(shape.nRows == r.nRows);   // 20261109 ZJH 表与生产一致（表抄错时先在这里红）
        CHECK(shape.nCols == r.nCols);
        REQUIRE(vec.size() == nShown);   // 20261109 ZJH 格数 = min(标题数, 9)
        const double dW = rc.width() / r.nCols;    // 20261109 ZJH 每格宽
        const double dH = rc.height() / r.nRows;   // 20261109 ZJH 每格高
        for (int i = 0; i < nShown; ++i) {   // 20261109 ZJH 逐格：按行先后（同 StationGrid::layoutPage 的 nSlot / nCols、nSlot % nCols）
            CAPTURE(i);
            CHECK(vec.at(i).strTitle == lstTitles.at(i));   // 20261109 ZJH 标题逐格对上
            CHECK(vec.at(i).rc.x() == doctest::Approx(rc.x() + (i % r.nCols) * dW));
            CHECK(vec.at(i).rc.y() == doctest::Approx(rc.y() + (i / r.nCols) * dH));
            CHECK(vec.at(i).rc.width() == doctest::Approx(dW));
            CHECK(vec.at(i).rc.height() == doctest::Approx(dH));
        }
    }
    // 20261109 ZJH 超过 9 格：第 10 格起不画（生产在第二页）
    QStringList lstTen;   // 20261109 ZJH 十个标题
    for (int i = 1; i <= 10; ++i) lstTen << QStringLiteral("T%1").arg(i);
    const QVector<UiGridCell> vecTen = uiStationGridCells(lstTen, rc);
    QStringList lstGot;   // 20261109 ZJH 画出来的标题
    for (const UiGridCell& c : vecTen) lstGot << c.strTitle;
    CHECK(lstGot == lstTen.mid(0, 9));
    // 20261109 ZJH 标题表空：一格空标题、铺满
    const QVector<UiGridCell> vecNone = uiStationGridCells({}, rc);
    REQUIRE(vecNone.size() == 1);
    CHECK(vecNone.first().strTitle.isEmpty());
    CHECK(vecNone.first().rc == rc);
}

// ============================================================================
// 20261110 ZJH S1–S3 设计页易用性（用户 11-10「界面没有对齐，纯拖动不方便」）：贴边 + 参考线、等宽 / 等高 / 等距、一键整理
// ============================================================================

TEST_CASE("S1 UiGeometry: the snap threshold is 8 design px and never less than 6 screen px when the canvas is zoomed out") {
    CHECK(kUiPanelGap == 4);                 // 20261110 ZJH 标准缝（出厂布局 198 → 202）
    CHECK(uiSnapThreshold(1.0) == 8);        // 20261110 ZJH 1 : 1：8 设计像素
    CHECK(uiSnapThreshold(0.75) == 8);       // 20261110 ZJH 6 / 0.75 = 8：正好
    CHECK(uiSnapThreshold(0.5) == 12);       // 20261110 ZJH 缩到一半：12 设计像素 = 6 屏幕像素
    CHECK(uiSnapThreshold(0.4) == 15);       // 20261110 ZJH 6 / 0.4 = 15
    CHECK(uiSnapThreshold(0.0) == 8);        // 20261110 ZJH 缩放非法：按 8
    CHECK(uiSnapThreshold(-1.0) == 8);
}

TEST_CASE("S1 UiGeometry: a moved widget snaps to a neighbour with the standard gap, edge snapping beats the grid on that axis only, and the guide spans both widgets") {
    const QSize szView(1200, 800);
    const QVector<QRect> vecOthers{QRect(0, 0, 198, 400)};   // 20261110 ZJH 左栏：右边 198
    const QVector<QRect> vecStart{QRect(300, 100, 100, 100)};
    QVector<UiSnapGuide> vecGuides;
    // 20261110 ZJH 往左拖 95：左边到 205，离「198 + 4 = 202」差 3 → 吸成标准缝；纵向没有可贴的 → 照吸网格（100 本来就在格上）
    const QVector<QRect> vecOut = uiMoveGroupSnapped(vecStart, 0, QPoint(-95, 3), szView, 10, vecOthers, 8, 4, &vecGuides);
    REQUIRE(vecOut.size() == 1);
    CHECK(vecOut.at(0) == QRect(202, 100, 100, 100));   // 20261110 ZJH X = 202（不是网格上的 210 / 200），Y 吸网格（103 → 100）
    REQUIRE(vecGuides.size() == 1);
    CHECK(vecGuides.at(0) == UiSnapGuide{true, 202, 0, 400});   // 20261110 ZJH 竖线 x = 202，贯穿左栏（0–400）与被挪的那块（100–200）
    // 20261110 ZJH 阈值 0（按住 Alt）：与 uiMoveGroup 一模一样，没有参考线
    vecGuides << UiSnapGuide{};
    CHECK(uiMoveGroupSnapped(vecStart, 0, QPoint(-95, 3), szView, 10, vecOthers, 0, 4, &vecGuides) == uiMoveGroup(vecStart, 0, QPoint(-95, 3), szView, 10));
    CHECK(vecGuides.isEmpty());
    // 20261110 ZJH 离得远（差 9 > 8）：不贴，照吸网格
    CHECK(uiMoveGroupSnapped(vecStart, 0, QPoint(-89, 0), szView, 10, vecOthers, 8, 4, &vecGuides) == uiMoveGroup(vecStart, 0, QPoint(-89, 0), szView, 10));
    CHECK(vecGuides.isEmpty());
    // 20261110 ZJH 正好差 8：贴
    CHECK(uiMoveGroupSnapped(vecStart, 0, QPoint(-90, 0), szView, 10, vecOthers, 8, 4).at(0).x() == 202);
    // 20261110 ZJH 右边贴别人的左边，同样留缝：别的控件左边 400，我的右边吸到 396
    const QVector<QRect> vecRight = uiMoveGroupSnapped({QRect(100, 50, 200, 100)}, 0, QPoint(93, 0), szView, 0, {QRect(400, 0, 200, 300)}, 8, 4, &vecGuides);
    CHECK(vecRight.at(0) == QRect(196, 50, 200, 100));
    REQUIRE(vecGuides.size() == 1);
    CHECK(vecGuides.at(0) == UiSnapGuide{true, 396, 0, 300});
    // 20261110 ZJH 上下同理：我的上边吸到「别人的下边 + 4」
    const QVector<QRect> vecBelow = uiMoveGroupSnapped({QRect(50, 300, 100, 100)}, 0, QPoint(0, 107), szView, 0, {QRect(0, 0, 198, 400)}, 8, 4, &vecGuides);
    CHECK(vecBelow.at(0) == QRect(50, 404, 100, 100));
    REQUIRE(vecGuides.size() == 1);
    CHECK(vecGuides.at(0) == UiSnapGuide{false, 404, 0, 198});   // 20261110 ZJH 横线 y = 404，从 x = 0 到 198
}

TEST_CASE("S1 UiGeometry: same-direction edges align, a non-adjacent edge may sit flush on the other's opposite edge, and the workspace border snaps flush without a gap") {
    const QSize szView(1200, 800);
    QVector<UiSnapGuide> vecGuides;
    // 20261110 ZJH 左对左：别的控件在下面很远（纵向不重叠），我的左边 503 → 500
    const QVector<QRect> vecOthers{QRect(500, 300, 200, 100)};
    CHECK(uiMoveGroupSnapped({QRect(100, 50, 80, 80)}, 0, QPoint(403, 0), szView, 0, vecOthers, 8, 4, &vecGuides).at(0) == QRect(500, 50, 80, 80));
    REQUIRE(vecGuides.size() == 1);
    CHECK(vecGuides.at(0) == UiSnapGuide{true, 500, 50, 400});
    // 20261110 ZJH 右对右：我的右边 697 → 700
    CHECK(uiMoveGroupSnapped({QRect(100, 50, 80, 80)}, 0, QPoint(517, 0), szView, 0, vecOthers, 8, 4).at(0).x() == 620);
    // 20261110 ZJH 不挨着的：左对右平齐（我的左边 703 → 700，不留缝——只是对一条线）
    CHECK(uiMoveGroupSnapped({QRect(100, 50, 80, 80)}, 0, QPoint(603, 0), szView, 0, vecOthers, 8, 4).at(0).x() == 700);
    // 20261110 ZJH 挨着的（纵向有重叠）：同样的位置吸成标准缝 704，不贴死
    CHECK(uiMoveGroupSnapped({QRect(100, 320, 80, 40)}, 0, QPoint(603, 0), szView, 0, vecOthers, 8, 4).at(0).x() == 704);
    // 20261110 ZJH 上对上 / 下对下
    CHECK(uiMoveGroupSnapped({QRect(100, 50, 80, 80)}, 0, QPoint(0, 247), szView, 0, vecOthers, 8, 4).at(0).y() == 300);
    CHECK(uiMoveGroupSnapped({QRect(100, 50, 80, 80)}, 0, QPoint(0, 273), szView, 0, vecOthers, 8, 4).at(0).y() == 320);
    // 20261110 ZJH 工作区四边：平齐不留缝，横竖各一条线
    CHECK(uiMoveGroupSnapped({QRect(10, 10, 100, 100)}, 0, QPoint(-5, -4), szView, 0, {}, 8, 4, &vecGuides).at(0) == QRect(0, 0, 100, 100));
    REQUIRE(vecGuides.size() == 2);
    CHECK(vecGuides.contains(UiSnapGuide{true, 0, 0, 100}));
    CHECK(vecGuides.contains(UiSnapGuide{false, 0, 0, 100}));
    CHECK(uiMoveGroupSnapped({QRect(10, 10, 100, 100)}, 0, QPoint(1085, 685), szView, 0, {}, 8, 4).at(0) == QRect(1100, 700, 100, 100));
    // 20261110 ZJH 两个候选一样近：标准缝先于同向对齐。左栏右边 198（挨着，缝的线 202）、另一块左边 206（不挨着），我的左边 204：两头都差 2 → 202
    CHECK(uiMoveGroupSnapped({QRect(300, 100, 100, 100)}, 0, QPoint(-96, 0), szView, 0, {QRect(0, 0, 198, 400), QRect(206, 600, 100, 100)}, 8, 4).at(0).x() == 202);
    // 20261110 ZJH 更近的赢：我的左边 205 → 同向对齐的 206（差 1）而不是缝的 202（差 3）
    CHECK(uiMoveGroupSnapped({QRect(300, 100, 100, 100)}, 0, QPoint(-95, 0), szView, 0, {QRect(0, 0, 198, 400), QRect(206, 600, 100, 100)}, 8, 4).at(0).x() == 206);
}

TEST_CASE("S1 UiGeometry: a group snaps by its bounding box or by the grabbed widget, keeps its relative offsets, and never snaps out of the workspace") {
    const QSize szView(1200, 800);
    const QVector<QRect> vecStart{QRect(100, 100, 50, 50), QRect(200, 120, 50, 50)};
    // 20261110 ZJH 整群外接框的右边（393）吸到别人左边 400 的缝上（396）：两块都再挪 3，相对位置不变
    QVector<UiSnapGuide> vecGuides;
    const QVector<QRect> vecOut = uiMoveGroupSnapped(vecStart, 0, QPoint(143, 0), szView, 0, {QRect(400, 0, 100, 400)}, 8, 4, &vecGuides);
    REQUIRE(vecOut.size() == 2);
    CHECK(vecOut.at(0) == QRect(246, 100, 50, 50));
    CHECK(vecOut.at(1) == QRect(346, 120, 50, 50));
    REQUIRE(vecGuides.size() == 1);
    CHECK(vecGuides.at(0) == UiSnapGuide{true, 396, 0, 400});
    // 20261110 ZJH 抓着的那个（第 0 个）的左边对别人的左边：243 → 240（别的控件在下面，不挨着）
    const QVector<QRect> vecGrab = uiMoveGroupSnapped(vecStart, 0, QPoint(143, 0), szView, 0, {QRect(240, 600, 30, 30)}, 8, 4);
    CHECK(vecGrab.at(0).x() == 240);
    CHECK(vecGrab.at(1).x() == 340);
    // 20261110 ZJH 贴上之后整群会出工作区的候选作废：别人右边 1150（挨着），我的左边想吸到 1154，可我宽 50 → 右边 1204 出界；改贴工作区右缘（1200）
    CHECK(uiMoveGroupSnapped({QRect(900, 100, 50, 50)}, 0, QPoint(248, 0), szView, 0, {QRect(1000, 0, 150, 400)}, 8, 4).at(0) == QRect(1150, 100, 50, 50));
    // 20261110 ZJH 主控件越界：原样（同 uiMoveGroup）
    CHECK(uiMoveGroupSnapped(vecStart, 5, QPoint(10, 10), szView, 0, {}, 8, 4) == vecStart);
}

TEST_CASE("S1 UiGeometry: a resize snaps only the dragged edges, keeps the minimum size, stays in the workspace and falls back to the grid when nothing is near") {
    const QSize szView(1200, 800);
    const QSize szMin(160, 60);
    QVector<UiSnapGuide> vecGuides;
    // 20261110 ZJH 拖右边：右边 497，别人左边 502（挨着）→ 吸到 498（留 4）；上下不动；网格 10 本来会吸到 500
    const QRect rcR = uiResizeRectSnapped(QRect(300, 100, 100, 100), UiHandle::Right, QPoint(97, 33), QSize(20, 20), szView, 10, {QRect(502, 50, 100, 300)}, 8, 4, &vecGuides);
    CHECK(rcR == QRect(300, 100, 198, 100));
    REQUIRE(vecGuides.size() == 1);
    CHECK(vecGuides.at(0) == UiSnapGuide{true, 498, 50, 350});
    // 20261110 ZJH 阈值 0（Alt）：同 uiResizeRect
    CHECK(uiResizeRectSnapped(QRect(300, 100, 100, 100), UiHandle::Right, QPoint(97, 33), QSize(20, 20), szView, 10, {QRect(502, 50, 100, 300)}, 0, 4, &vecGuides)
          == uiResizeRect(QRect(300, 100, 100, 100), UiHandle::Right, QPoint(97, 33), QSize(20, 20), szView, 10));
    CHECK(vecGuides.isEmpty());
    // 20261110 ZJH 拖左上角：左边对别人的左边（同向 250）、上边贴工作区上缘；右下不动
    const QRect rcTl = uiResizeRectSnapped(QRect(300, 100, 200, 200), UiHandle::TopLeft, QPoint(-47, -95), QSize(20, 20), szView, 0, {QRect(250, 600, 50, 50)}, 8, 4, &vecGuides);
    CHECK(rcTl == QRect(250, 0, 250, 300));
    CHECK(vecGuides.size() == 2);
    // 20261110 ZJH 拖下边：下边 596 对别人的下边 598（同向）；左右上不动
    CHECK(uiResizeRectSnapped(QRect(0, 400, 200, 100), UiHandle::Bottom, QPoint(50, 96), QSize(20, 20), szView, 0, {QRect(902, 0, 298, 598)}, 8, 4) == QRect(0, 400, 200, 198));
    // 20261110 ZJH 贴上会小于最小尺寸：候选作废，照吸网格。左边 138、别人左边 142：贴上宽只剩 158 < 160 → 网格 140（宽 160）
    CHECK(uiResizeRectSnapped(QRect(100, 100, 200, 100), UiHandle::Left, QPoint(38, 0), szMin, szView, 10, {QRect(142, 500, 50, 50)}, 8, 4, &vecGuides) == QRect(140, 100, 160, 100));
    CHECK(vecGuides.isEmpty());
    // 20261110 ZJH 右边贴工作区右缘
    CHECK(uiResizeRectSnapped(QRect(900, 100, 200, 100), UiHandle::Right, QPoint(95, 0), QSize(20, 20), szView, 0, {}, 8, 4) == QRect(900, 100, 300, 100));
    // 20261110 ZJH 没抓手柄：原样
    CHECK(uiResizeRectSnapped(QRect(900, 100, 200, 100), UiHandle::None, QPoint(95, 0), QSize(20, 20), szView, 0, {}, 8, 4) == QRect(900, 100, 200, 100));
}

TEST_CASE("S2 UiGeometry: same width and same height follow the primary and keep every top-left corner") {
    const QVector<QRect> vecRects{QRect(0, 0, 50, 20), QRect(100, 10, 80, 30), QRect(300, 5, 120, 40)};
    CHECK(uiArrangeRects(vecRects, 2, UiArrange::SameWidth) == QVector<QRect>{QRect(0, 0, 120, 20), QRect(100, 10, 120, 30), QRect(300, 5, 120, 40)});
    CHECK(uiArrangeRects(vecRects, 0, UiArrange::SameHeight) == QVector<QRect>{QRect(0, 0, 50, 20), QRect(100, 10, 80, 20), QRect(300, 5, 120, 20)});
    CHECK(uiArrangeRects(vecRects, 7, UiArrange::SameWidth) == vecRects);                    // 20261110 ZJH 主控件越界：原样
    CHECK(uiArrangeRects({QRect(0, 0, 50, 20)}, 0, UiArrange::SameWidth) == QVector<QRect>{QRect(0, 0, 50, 20)});   // 20261110 ZJH 只有一个：原样
}

TEST_CASE("S2 UiGeometry: even spacing keeps both ends, orders by centre and makes every gap equal without accumulating rounding") {
    // 20261110 ZJH 三个：首块右边 100、末块左边 400、中间宽 50 → 间隔 125，中间挪到 225
    CHECK(uiArrangeRects({QRect(0, 0, 100, 10), QRect(110, 7, 50, 10), QRect(400, 3, 100, 10)}, 0, UiArrange::HSpace)
          == QVector<QRect>{QRect(0, 0, 100, 10), QRect(225, 7, 50, 10), QRect(400, 3, 100, 10)});
    // 20261110 ZJH 输入顺序打乱也一样（按中心排）；主控件是谁不影响
    CHECK(uiArrangeRects({QRect(400, 3, 100, 10), QRect(110, 7, 50, 10), QRect(0, 0, 100, 10)}, 1, UiArrange::HSpace)
          == QVector<QRect>{QRect(400, 3, 100, 10), QRect(225, 7, 50, 10), QRect(0, 0, 100, 10)});
    // 20261110 ZJH 四个、除不尽（空余 201 分三份）：三个间隔都是 67
    const QVector<QRect> vecFour = uiArrangeRects({QRect(0, 0, 100, 10), QRect(120, 0, 50, 10), QRect(180, 0, 50, 10), QRect(401, 0, 99, 10)}, 0, UiArrange::HSpace);
    CHECK(vecFour == QVector<QRect>{QRect(0, 0, 100, 10), QRect(167, 0, 50, 10), QRect(284, 0, 50, 10), QRect(401, 0, 99, 10)});
    // 20261110 ZJH 纵向
    CHECK(uiArrangeRects({QRect(5, 0, 10, 100), QRect(9, 300, 10, 100), QRect(1, 110, 10, 40)}, 0, UiArrange::VSpace)
          == QVector<QRect>{QRect(5, 0, 10, 100), QRect(9, 300, 10, 100), QRect(1, 180, 10, 40)});
    // 20261110 ZJH 放不下（中间的比空余还宽）：均匀地叠，两端照样不动
    CHECK(uiArrangeRects({QRect(0, 0, 100, 10), QRect(50, 0, 80, 10), QRect(120, 0, 100, 10)}, 0, UiArrange::HSpace)
          == QVector<QRect>{QRect(0, 0, 100, 10), QRect(70, 0, 80, 10), QRect(120, 0, 100, 10)});
    // 20261110 ZJH 不到三个：原样
    const QVector<QRect> vecTwo{QRect(0, 0, 10, 10), QRect(50, 0, 10, 10)};
    CHECK(uiArrangeRects(vecTwo, 0, UiArrange::HSpace) == vecTwo);
    CHECK(uiArrangeRects(vecTwo, 0, UiArrange::VSpace) == vecTwo);
}

TEST_CASE("S3 UiGeometry: tidy pulls near edges onto one line, turns small gaps and overlaps into the standard gap and sticks near edges to the workspace - on the user's real layout of 11-10") {
    const QSize szView(1200, 800);
    // 20261110 ZJH 用户 11-10 那份 配方2.recipe.layout.json 里 view2（工程师画面）此刻的矩形：左栏、工位画面、右栏页签、装配看板、数值（标签「CPK」）
    const QVector<QRect> vecView2{QRect(0, 0, 198, 400), QRect(202, 0, 696, 800), QRect(902, 602, 298, 198), QRect(902, 0, 298, 598), QRect(0, 400, 200, 400)};
    const QVector<QSize> vecMin2{QSize(120, 120), QSize(160, 120), QSize(200, 120), QSize(200, 200), QSize(60, 40)};
    const QVector<QRect> vecOut2 = uiTidyRects(vecView2, vecMin2, szView, 8, kUiPanelGap);
    REQUIRE(vecOut2.size() == 5);
    CHECK(vecOut2.at(0) == QRect(0, 0, 198, 400));       // 20261110 ZJH 左栏不动
    CHECK(vecOut2.at(1) == QRect(202, 0, 696, 800));     // 20261110 ZJH 工位画面不动
    CHECK(vecOut2.at(2) == QRect(902, 602, 298, 198));   // 20261110 ZJH 右栏页签不动
    CHECK(vecOut2.at(3) == QRect(902, 0, 298, 598));     // 20261110 ZJH 装配看板不动
    CHECK(vecOut2.at(4) == QRect(0, 404, 198, 396));     // 20261110 ZJH 数值：右边 200 → 198（与左栏齐、离工位画面 4），上边 400 → 404（离左栏 4）
    CHECK(vecOut2.at(4).x() + vecOut2.at(4).width() == vecOut2.at(0).x() + vecOut2.at(0).width());   // 20261110 ZJH 左列右边一条线
    CHECK(vecOut2.at(1).x() - (vecOut2.at(4).x() + vecOut2.at(4).width()) == kUiPanelGap);          // 20261110 ZJH 左列与中列之间是标准缝
    CHECK(uiTidyRects(vecOut2, vecMin2, szView, 8, kUiPanelGap) == vecOut2);                         // 20261110 ZJH 幂等
    // 20261110 ZJH 同一份文件里 view1（操作员画面，截图上那一屏）：左栏、工位画面、右栏页签、装配看板、CPK 面板、SPC 图
    const QVector<QRect> vecView1{QRect(0, 0, 198, 500), QRect(202, 0, 696, 500), QRect(902, 602, 298, 198), QRect(902, 0, 298, 598), QRect(202, 500, 696, 300), QRect(0, 500, 200, 300)};
    const QVector<QRect> vecOut1 = uiTidyRects(vecView1, {}, szView, 8, kUiPanelGap);
    CHECK(vecOut1 == QVector<QRect>{QRect(0, 0, 198, 500), QRect(202, 0, 696, 500), QRect(902, 602, 298, 198), QRect(902, 0, 298, 598), QRect(202, 504, 696, 296), QRect(0, 504, 198, 296)});
    CHECK(uiTidyRects(vecOut1, {}, szView, 8, kUiPanelGap) == vecOut1);
}

TEST_CASE("S3 UiGeometry: tidy sticks near edges to the workspace, prefers the line that already has a standard gap, respects minimum sizes and leaves a tidy layout alone") {
    const QSize szView(1200, 800);
    // 20261110 ZJH 贴边：只挪靠近的那条边（对边不动）
    CHECK(uiTidyRects({QRect(3, 5, 100, 100)}, {}, szView, 8, 4) == QVector<QRect>{QRect(0, 0, 103, 105)});
    CHECK(uiTidyRects({QRect(1000, 600, 195, 194)}, {}, szView, 8, 4) == QVector<QRect>{QRect(1000, 600, 200, 200)});
    CHECK(uiTidyRects({QRect(9, 9, 100, 100)}, {}, szView, 8, 4) == QVector<QRect>{QRect(9, 9, 100, 100)});   // 20261110 ZJH 差 9：不贴
    // 20261110 ZJH 拉齐：三条左边 300 / 300 / 305、三条右边 400 / 400 / 405（上下摞着但隔得远）→ 左边都到 300、右边都到 400（占的边多的赢）
    CHECK(uiTidyRects({QRect(300, 0, 100, 100), QRect(300, 200, 100, 100), QRect(305, 400, 100, 100)}, {}, szView, 8, 4)
          == QVector<QRect>{QRect(300, 0, 100, 100), QRect(300, 200, 100, 100), QRect(300, 400, 100, 100)});
    // 20261110 ZJH 一样多时：左边取小的、右边取大的（往外撑）
    CHECK(uiTidyRects({QRect(300, 0, 100, 100), QRect(305, 200, 100, 100)}, {}, szView, 8, 4) == QVector<QRect>{QRect(300, 0, 105, 100), QRect(300, 200, 105, 100)});
    CHECK(uiTidyRects({QRect(300, 0, 100, 100), QRect(300, 200, 105, 100)}, {}, szView, 8, 4) == QVector<QRect>{QRect(300, 0, 105, 100), QRect(300, 200, 105, 100)});
    // 20261110 ZJH 小重叠 → 标准缝：两块并排叠了 3 px，右边那块的左边退到「左边那块的右边 + 4」
    CHECK(uiTidyRects({QRect(100, 100, 200, 100), QRect(297, 100, 200, 100)}, {}, szView, 8, 4) == QVector<QRect>{QRect(100, 100, 200, 100), QRect(304, 100, 193, 100)});
    // 20261110 ZJH 大一点的缝（12）也收；再大（13）不管——那是有意留的空
    CHECK(uiTidyRects({QRect(100, 100, 200, 100), QRect(312, 100, 200, 100)}, {}, szView, 8, 4).at(1) == QRect(304, 100, 208, 100));
    CHECK(uiTidyRects({QRect(100, 100, 200, 100), QRect(313, 100, 200, 100)}, {}, szView, 8, 4).at(1) == QRect(313, 100, 200, 100));
    // 20261110 ZJH 不挨着的（另一个方向没重叠）不收缝
    CHECK(uiTidyRects({QRect(100, 100, 200, 100), QRect(302, 300, 200, 100)}, {}, szView, 8, 4).at(1) == QRect(302, 300, 200, 100));
    // 20261110 ZJH 会小于最小尺寸：那条线不动
    CHECK(uiTidyRects({QRect(100, 100, 200, 100), QRect(302, 100, 40, 100)}, {QSize(1, 1), QSize(40, 40)}, szView, 8, 4).at(1) == QRect(302, 100, 40, 100));
    CHECK(uiTidyRects({QRect(100, 100, 200, 100), QRect(302, 100, 40, 100)}, {QSize(1, 1), QSize(38, 40)}, szView, 8, 4).at(1) == QRect(304, 100, 38, 100));
    // 20261110 ZJH 比下限还小的旧控件：下限按它原来的尺寸算——不被卡住，也不再缩
    CHECK(uiTidyRects({QRect(3, 3, 30, 30)}, {QSize(160, 120)}, szView, 8, 4) == QVector<QRect>{QRect(0, 0, 33, 33)});
    // 20261110 ZJH 已经齐的原样；没有控件 / 阈值非法原样
    const QVector<QRect> vecTidy{QRect(0, 0, 198, 800), QRect(202, 0, 696, 800), QRect(902, 0, 298, 598), QRect(902, 602, 298, 198)};
    CHECK(uiTidyRects(vecTidy, {}, szView, 8, 4) == vecTidy);
    CHECK(uiTidyRects({}, {}, szView, 8, 4).isEmpty());
    CHECK(uiTidyRects({QRect(3, 5, 100, 100)}, {}, szView, 0, 4) == QVector<QRect>{QRect(3, 5, 100, 100)});
}

TEST_CASE("S3 UiGeometry: tidy is idempotent on 300 random layouts, never leaves the workspace, never shrinks below the floor and keeps who is left of / above whom") {
    const QSize szView(1200, 800);
    quint32 nSeed = 20261110u;   // 20261110 ZJH 固定种子的线性同余：每次跑一样
    const auto fnNext = [&nSeed](int nMod) {
        nSeed = nSeed * 1664525u + 1013904223u;
        return static_cast<int>((nSeed >> 8) % static_cast<quint32>(nMod));
    };
    int nChangedLayouts = 0;   // 20261110 ZJH 真整理过的有几份（防空转）
    for (int nCase = 0; nCase < 300; ++nCase) {
        const int nCount = 2 + fnNext(7);   // 20261110 ZJH 2–8 块
        QVector<QRect> vecRects;
        QVector<QSize> vecMin;
        for (int i = 0; i < nCount; ++i) {
            // 20261110 ZJH 位置落在 50 的格点附近再抖 ±6：造出「差几像素没对齐」「小缝 / 小重叠」这些整理要管的情形
            const int nW = 100 + 50 * fnNext(5) + fnNext(13) - 6;
            const int nH = 100 + 50 * fnNext(4) + fnNext(13) - 6;
            const int nX = std::clamp(50 * fnNext(20) + fnNext(13) - 6, 0, szView.width() - nW);
            const int nY = std::clamp(50 * fnNext(12) + fnNext(13) - 6, 0, szView.height() - nH);
            vecRects << QRect(nX, nY, nW, nH);
            vecMin << QSize(60, 40);
        }
        const QVector<QRect> vecOnce = uiTidyRects(vecRects, vecMin, szView, 8, kUiPanelGap);
        const QVector<QRect> vecTwice = uiTidyRects(vecOnce, vecMin, szView, 8, kUiPanelGap);
        CAPTURE(nCase);
        REQUIRE(vecOnce.size() == nCount);
        CHECK(vecTwice == vecOnce);   // 20261110 ZJH 幂等
        if (vecOnce != vecRects) ++nChangedLayouts;
        for (int i = 0; i < nCount; ++i) {
            const QRect& rc = vecOnce.at(i);
            CHECK(rc.x() >= 0);
            CHECK(rc.y() >= 0);
            CHECK(rc.x() + rc.width() <= szView.width());
            CHECK(rc.y() + rc.height() <= szView.height());
            CHECK(rc.width() >= 60);
            CHECK(rc.height() >= 40);
            for (int j = 0; j < nCount; ++j) {   // 20261110 ZJH 原来整块在左边 / 上面的，整理后中心仍在左边 / 上面
                const QRect& a = vecRects.at(i);
                const QRect& b = vecRects.at(j);
                if (a.x() + a.width() <= b.x()) CHECK(2 * rc.x() + rc.width() < 2 * vecOnce.at(j).x() + vecOnce.at(j).width());
                if (a.y() + a.height() <= b.y()) CHECK(2 * rc.y() + rc.height() < 2 * vecOnce.at(j).y() + vecOnce.at(j).height());
            }
        }
    }
    CHECK(nChangedLayouts >= 200);   // 20261110 ZJH 大多数随机布局确实被整理过
}
