// 20260907 ZJH SM P2：区域编辑的纯逻辑——多边形 ROI 换算（Task 6）与累加会话状态机（Task 8）。界面本体无法在 QCoreApplication 下构造，走人工验收
#include <doctest/doctest.h>
#include "RegionEditSession.h"
#include "ViewGeometry.h"
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
using namespace quartz::ui;
using namespace HalconCpp;
namespace { Hlong areaOf(const HRegion& r) { double a = 0, b = 0; return r.AreaCenter(&a, &b); } }   // 20260908 ZJH SM Task 8：会话/图形换算两个用例共用的取面积辅助函数
TEST_CASE("多边形 ROI: 正多边形生成 → HTuple → 回 map 恒等；少于 3 点拒绝") {
    const QVariantMap sq = regularPolygonRoi(4, 100.0, 100.0, 50.0);
    const QVariantList rows = sq.value("rows").toList(), cols = sq.value("cols").toList();
    REQUIRE(rows.size() == 4);
    CHECK(rows[0].toDouble() == doctest::Approx(50.0));  CHECK(cols[0].toDouble() == doctest::Approx(100.0));   // 顶
    CHECK(rows[1].toDouble() == doctest::Approx(100.0)); CHECK(cols[1].toDouble() == doctest::Approx(150.0));   // 右
    CHECK(rows[2].toDouble() == doctest::Approx(150.0)); CHECK(cols[2].toDouble() == doctest::Approx(100.0));   // 底
    CHECK(rows[3].toDouble() == doctest::Approx(100.0)); CHECK(cols[3].toDouble() == doctest::Approx(50.0));    // 左
    HTuple htR, htC; QString strErr;
    REQUIRE(polygonRoiToTuples(sq, &htR, &htC, &strErr));
    CHECK(htR.Length() == 4);
    const QVariantMap back = tuplesToPolygonRoi(htR, htC);
    for (int i = 0; i < 4; ++i) {
        CHECK(back.value("rows").toList()[i].toDouble() == doctest::Approx(rows[i].toDouble()));
        CHECK(back.value("cols").toList()[i].toDouble() == doctest::Approx(cols[i].toDouble()));
    }
    QVariantMap two{{"rows", QVariantList{0.0, 1.0}}, {"cols", QVariantList{0.0, 1.0}}};
    CHECK_FALSE(polygonRoiToTuples(two, &htR, &htC, &strErr));
    CHECK(strErr.contains("3"));
    // 20260907 ZJH 修复轮 1 minor(d)：只断言消息里有个"3"太松——凑巧含数字"3"不代表真的在说"顶点数不够"，
    // 一并断言关键词"顶点"，把断言钉在 ViewGeometry.cpp 实际写的那句"多边形至少 3 个顶点，收到 %1 个"上
    CHECK(strErr.contains(QStringLiteral("顶点")));
    QVariantMap mismatch{{"rows", QVariantList{0.0, 1.0, 2.0}}, {"cols", QVariantList{0.0, 1.0}}};
    CHECK_FALSE(polygonRoiToTuples(mismatch, &htR, &htC, &strErr));
    // 20260907 ZJH 修复轮 1 minor(d)：原用例只断言换算失败（false），没断言 pErr 说的是不是真的"数量不一致"
    // 这条原因——补上，对应 ViewGeometry.cpp 那句"多边形 rows/cols 数量不一致（%1/%2）"
    CHECK(strErr.contains(QStringLiteral("不一致")));
    // 20260907 ZJH 修复轮 1 minor(d)：regularPolygonRoi 的顶点数下限钉在 3（ViewGeometry.cpp 用
    // std::max(3, nVertices)），传 2 应该被夹到 3，不是"生成一个 2 点的退化多边形"
    const QVariantMap clamped = regularPolygonRoi(2, 0.0, 0.0, 10.0);
    CHECK(clamped.value("rows").toList().size() == 3);
    CHECK(clamped.value("cols").toList().size() == 3);
}
// 20260908 ZJH SM Task 8：RegionEditSession 会话状态机——加/撤销/清空的累计面积精确；初始区域参与累计但清空一并清掉
TEST_CASE("区域会话: 加/撤销/清空的累计面积精确；初始区域参与累计但清空一并清掉") {
    RegionEditSession s;
    CHECK_FALSE(s.active());
    HRegion init; init.GenRectangle1(0.0, 0.0, 4.0, 9.0);   // 50 px
    s.begin(RegionEditSession::Kind::Mask, "工位1", "形状匹配", init, true);
    CHECK(s.active());
    CHECK(areaOf(s.accumulated()) == 50);
    HRegion a; a.GenRectangle1(20.0, 20.0, 29.0, 29.0);    // 100 px
    HRegion b; b.GenRectangle1(40.0, 40.0, 49.0, 49.0);    // 100 px，与 a 不交
    s.add(a); CHECK(areaOf(s.accumulated()) == 150); CHECK(s.shapeCount() == 1);
    s.add(b); CHECK(areaOf(s.accumulated()) == 250);
    CHECK(s.undo()); CHECK(areaOf(s.accumulated()) == 150);
    CHECK(s.undo()); CHECK(areaOf(s.accumulated()) == 50);
    CHECK_FALSE(s.undo());                                 // 初始区域不是「一笔」，撤不掉
    s.add(a); s.clear();
    CHECK(s.empty()); CHECK(areaOf(s.accumulated()) == 0); CHECK(s.shapeCount() == 0);
    s.end(); CHECK_FALSE(s.active());
    CHECK(RegionEditSession::paramKey(RegionEditSession::Kind::Clutter) == "clutterFile");
    CHECK(RegionEditSession::fileSuffix(RegionEditSession::Kind::Mask) == ".mask.hobj");
}
// 20260908 ZJH SM Task 8：四种图形（rect1/rect2/circle/polygon）→ HRegion 换算，未知形状拒绝
TEST_CASE("区域会话: 四种图形转区域面积精确") {
    HRegion r; QString strErr;
    REQUIRE(RegionEditSession::shapeToRegion("rect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 9.0}, {"c2", 9.0}}, &r, &strErr));
    CHECK(areaOf(r) == 100);
    REQUIRE(RegionEditSession::shapeToRegion("rect2", QVariantMap{{"row", 50.0}, {"col", 50.0}, {"phi", 0.0}, {"len1", 4.5}, {"len2", 4.5}}, &r, &strErr));
    HRegion ref2; ref2.GenRectangle2(50.0, 50.0, 0.0, 4.5, 4.5);
    CHECK(areaOf(r) == areaOf(ref2));
    REQUIRE(RegionEditSession::shapeToRegion("circle", QVariantMap{{"row", 50.0}, {"col", 50.0}, {"radius", 10.0}}, &r, &strErr));
    HRegion refC; refC.GenCircle(50.0, 50.0, 10.0);
    CHECK(areaOf(r) == areaOf(refC));
    REQUIRE(RegionEditSession::shapeToRegion("polygon", QVariantMap{{"rows", QVariantList{0.0, 0.0, 9.0, 9.0}}, {"cols", QVariantList{0.0, 9.0, 9.0, 0.0}}}, &r, &strErr));
    CHECK(areaOf(r) == 100);
    // 20260908 ZJH 复审 Important 2：钉住"闭合多边形去重"这条分支——首顶点在末尾重复一次（HALCON 交互式
    // drawing object 可能回传的形态），面积应与上面的开放四边形完全相同，不因为多了一个重复点而算错
    REQUIRE(RegionEditSession::shapeToRegion("polygon", QVariantMap{{"rows", QVariantList{0.0, 0.0, 9.0, 9.0, 0.0}}, {"cols", QVariantList{0.0, 9.0, 9.0, 0.0, 0.0}}}, &r, &strErr));
    CHECK(areaOf(r) == 100);
    CHECK_FALSE(RegionEditSession::shapeToRegion("hexagon", QVariantMap{}, &r, &strErr));
}

// 20260919 ZJH 用户 09-19「训练模型还是很麻烦」+ 点名看创科：掩模会话加了**擦除**与**还原**
// （创科 CKVisionBuilder 的屏蔽编辑是「无/屏蔽/恢复」三档笔、奥普特 Smart3 有「擦除屏蔽」与「还原」）。
// 这一组用例照的是本次唯一一处真正容易写错的地方：**各笔必须按顺序折叠**。
// 先把全部加入笔并起来、再统一减去全部擦除笔，在"加 A → 擦 B → 再加 C"这种顺序上会给出**不同的**结果，
// 而"擦过之后再补一笔"恰恰是用户最常做的动作。
TEST_CASE("RegionEditSession 09-19: 擦除与还原——各笔按顺序折叠") {
    RegionEditSession ses;

    // 100×100 的方块当初始区域（代表盘上已有的那份掩模），面积 10000
    HRegion init;
    init.GenRectangle1(0.0, 0.0, 99.0, 99.0);
    ses.begin(RegionEditSession::Kind::Mask, QStringLiteral("工位1"), QStringLiteral("形状匹配"), init, true);
    CHECK(areaOf(ses.accumulated()) == 10000);

    // 擦掉左上角 50×50（面积 2500）→ 剩 7500
    HRegion hole;
    hole.GenRectangle1(0.0, 0.0, 49.0, 49.0);
    ses.erase(hole);
    CHECK(ses.shapeCount() == 1);
    CHECK(areaOf(ses.accumulated()) == 7500);

    // 20260919 ZJH 本组的要害：**擦完再补一笔，补的那块必须真的回来**。
    // 补一个与刚擦掉那块完全重合的方块 → 面积回到 10000。
    // 若实现是"先并所有加入笔、再统一减所有擦除笔"，这一笔会被那次统一的减法重新擦掉，这里会得到 7500
    ses.add(hole);
    CHECK(ses.shapeCount() == 2);
    CHECK(areaOf(ses.accumulated()) == 10000);

    // 撤销那一补 → 回到 7500（撤的是最后一笔，不论它是加还是擦）
    CHECK(ses.undo());
    CHECK(areaOf(ses.accumulated()) == 7500);

    // 20260919 ZJH 还原 = 丢掉各笔、**留着初始区域**；清空 = 连初始区域一起清。两者是两件事
    ses.erase(hole);
    CHECK(areaOf(ses.accumulated()) == 7500);
    ses.restore();
    CHECK(ses.shapeCount() == 0);
    CHECK(areaOf(ses.accumulated()) == 10000);   // 盘上原有那份还在
    ses.clear();
    CHECK(ses.empty());                          // 清空才是清成空白

    // 擦到一个像素不剩也不能崩：整块擦掉 → 空区域
    ses.begin(RegionEditSession::Kind::Mask, QStringLiteral("工位1"), QStringLiteral("形状匹配"), init, true);
    ses.erase(init);
    CHECK(ses.empty());
    // 空区域上再擦一笔仍然是空（差集对空集是安全的）
    ses.erase(hole);
    CHECK(ses.empty());
    ses.end();
}
