// 20260907 ZJH 网格排布：工位数 → 行列（设计 §2.1）；0 与 1 同 1×1；2 横排；>9 封顶 3×3
#include <doctest/doctest.h>
#include "GridShape.h"
#include <algorithm>
using quartz::ui::gridShape;
TEST_CASE("gridShape: 工位数到行列的映射") {
    struct Row { int n, r, c; } rows[] = {{0,1,1},{1,1,1},{2,1,2},{3,2,2},{4,2,2},{5,2,3},{6,2,3},{7,3,3},{9,3,3},{12,3,3}};
    for (const Row& x : rows) {
        const auto s = gridShape(x.n);
        CHECK_MESSAGE(s.nRows == x.r, "n=", x.n);
        CHECK_MESSAGE(s.nCols == x.c, "n=", x.n);
        CHECK(s.nRows * s.nCols >= std::min(x.n, 9));
    }
}
