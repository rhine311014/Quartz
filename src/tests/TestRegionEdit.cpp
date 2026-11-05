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
namespace {
// 20260929 ZJH 规范审查（变异那一轮暴露的用例顺序依赖）：HALCON 的区域按系统图幅裁剪，进程里没建过更大的图时只有 128×128；
// 建过更大的图，系统图幅会自动撑开。本文件几条用例的区域超过 128 px——全量里总有别的用例先建过大图，所以一直是绿的；
// 单独跑本文件（-SourceFilter）时就被裁成 128×128，「全图 200×160」只剩 16384 px。先建一张够大的图把系统图幅撑开——
// 与现场一致：编辑区域之前必定已经载入过参考图
void ensureHalconCanvas() {
    HImage img;
    img.GenImageConst("byte", 1024, 1024);   // 只为撑开系统图幅，图本身不用
}
}   // namespace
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
// 20260929 ZJH 规范审查 P0-5：界面槽（还原 / 撤销 / 清空 / 完成）原来直接调 accumulated，里面的 Union2 / Difference
// 一抛就穿过 Qt 事件循环，与产线同一进程的界面直接 terminate。tryAccumulated 接住并交回原因
TEST_CASE("区域会话 规范审查 P0-5: 累计区域出错时 tryAccumulated 不抛、交回原因、不动输出；正常时与 accumulated 一致") {
    RegionEditSession s;
    // 20260929 ZJH 未初始化的区域当初始区域：Union2 必抛（HALCON 默认构造的对象是未初始化句柄）
    s.begin(RegionEditSession::Kind::Mask, "工位1", "形状匹配", HRegion(), true);
    HRegion hoOut;
    hoOut.GenRectangle1(0.0, 0.0, 1.0, 1.0);   // 4 px 的哨兵：失败时不许被改动
    QString strErr;
    bool bOk = true;
    CHECK_NOTHROW(bOk = s.tryAccumulated(&hoOut, &strErr));
    CHECK_FALSE(bOk);
    INFO("原因：", strErr.toStdString());
    CHECK_FALSE(strErr.isEmpty());
    CHECK(areaOf(hoOut) == 4);                 // 输出原样
    // 20260929 ZJH 正常会话：与 accumulated 同一结果
    RegionEditSession ok;
    HRegion init;
    init.GenRectangle1(0.0, 0.0, 4.0, 9.0);    // 50 px
    ok.begin(RegionEditSession::Kind::Mask, "工位1", "形状匹配", init, true);
    HRegion a;
    a.GenRectangle1(20.0, 20.0, 29.0, 29.0);   // 100 px
    ok.add(a);
    CHECK(ok.tryAccumulated(&hoOut, &strErr));
    CHECK(areaOf(hoOut) == 150);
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

// 20260921 ZJH 全图填充 + 画笔（用户 09-21 两轮：「掩模少了自由路径和全图填充，自由路径可以把
// 全图填充的抠出来」；随后纠正「这个自由路径不对，是像画笔一样直接画，可以调整画笔大小，默认 30PX」）。
//
// 第一版我把自由路径做成了「描一圈闭合轮廓再填充」—— 用户沿弧边拖一圈，结果整块扇形被涂掉。
// 画笔要的是「沿轨迹刷出一条**有宽度的带子**」：轨迹折线 → 细线区域 → 按画笔半径圆形膨胀。
// 下面第一条钉的就是这个差别，它是那次返工的回归闸。
// 20261104 ZJH P5-6（用户 11-04「画弧线他自动把起点和终点连起来」）：一段半圆弧——弦的中点（起点与终点连线的中间）是空的，弧上是实的
TEST_CASE("P5-6 RegionEdit: a brush arc does not join its start and end") {
    ensureHalconCanvas();   // 20261104 ZJH 轨迹伸到 128 px 以外
    QString strErr;
    QVariantList rows, cols;   // 20261104 ZJH 圆心 (150, 150)、半径 100 的上半圆弧，从左端点画到右端点
    for (int i = 0; i <= 180; ++i) {
        const double dA = 3.14159265358979 * i / 180.0;
        rows << 150.0 - 100.0 * std::sin(dA);
        cols << 150.0 - 100.0 * std::cos(dA);
    }
    HRegion reg;
    REQUIRE_MESSAGE(RegionEditSession::shapeToRegion(QStringLiteral("freehand"), QVariantMap{{"rows", rows}, {"cols", cols}, {"brush", 20.0}}, &reg, &strErr),
                    strErr.toStdString());
    HRegion probeChord; probeChord.GenCircle(150.0, 150.0, 6.0);   // 20261104 ZJH 弦的中点（= 圆心）
    CHECK(areaOf(reg.Intersection(probeChord)) == 0);
    HRegion probeChordSide; probeChordSide.GenCircle(150.0, 100.0, 4.0);   // 20261104 ZJH 弦上离端点 50 px 的一点
    CHECK(areaOf(reg.Intersection(probeChordSide)) == 0);
    HRegion probeArc; probeArc.GenCircle(50.0, 150.0, 3.0);         // 20261104 ZJH 弧顶
    CHECK(areaOf(reg.Intersection(probeArc)) > 0);
}

TEST_CASE("区域会话 09-21: 画笔刷出的是带子，不是把轨迹围起来填满") {
    ensureHalconCanvas();   // 20260929 ZJH 轨迹伸到 140 px 以外，超过 HALCON 缺省的 128 裁剪
    QString strErr;

    // 一条 C 形轨迹（三边，开口朝右）。若按"闭合多边形填充"算，中间那块会被整个填掉；
    // 按画笔算，只有沿着三条边的一圈带子
    QVariantList rows, cols;
    const double dTop = 40.0, dBot = 140.0, dLeft = 40.0, dRight = 140.0;
    for (double c = dRight; c >= dLeft; c -= 1.0) { rows << dTop; cols << c; }   // 上边：右 → 左
    for (double r = dTop; r <= dBot; r += 1.0)    { rows << r;    cols << dLeft; }  // 左边：上 → 下
    for (double c = dLeft; c <= dRight; c += 1.0) { rows << dBot; cols << c; }   // 下边：左 → 右
    QVariantMap path{{"rows", rows}, {"cols", cols}, {"brush", 30.0}};
    HRegion regBrush;
    REQUIRE_MESSAGE(RegionEditSession::shapeToRegion(QStringLiteral("freehand"), path, &regBrush, &strErr),
                    strErr.toStdString());

    // ==== 要害：C 形的**几何中心**必须是空的 ====
    // 那一点离三条边都有 50 px，远超 15 px 的笔半径；若实现退回"闭合填充"，它会被涂上
    const double dCenR = (dTop + dBot) / 2, dCenC = (dLeft + dRight) / 2;
    HRegion probe; probe.GenCircle(dCenR, dCenC, 6.0);
    INFO("C 形中心那一小块被涂到的面积 = " << areaOf(regBrush.Intersection(probe)));
    CHECK(areaOf(regBrush.Intersection(probe)) == 0);

    // 20261104 ZJH P5-6：开口那一侧（起点 (40,140) 与终点 (140,140) 之间）也必须是空的——轨迹不闭合，首尾不连
    HRegion probeGap; probeGap.GenCircle(dCenR, dRight, 6.0);
    INFO("C 形开口中点被涂到的面积 = " << areaOf(regBrush.Intersection(probeGap)));
    CHECK(areaOf(regBrush.Intersection(probeGap)) == 0);

    // 而带子本身当然要在：轨迹上任取一点，附近必须是实的
    HRegion onPath; onPath.GenCircle(dTop, (dLeft + dRight) / 2, 3.0);
    CHECK(areaOf(regBrush.Intersection(onPath)) > 0);

    // 面积量级：三条边合计约 300 px 长、30 px 宽 ≈ 9000，加上端头两个半圆。
    // 给一个宽区间即可——这里要钉的是"带子"而不是精确到像素的形态学结果
    const Hlong nArea = areaOf(regBrush);
    INFO("带子面积 = " << nArea);
    CHECK(nArea > 7000);
    CHECK(nArea < 13000);
    // 若按闭合填充算，中间 100×100 会被填上，面积至少两万——用这条把两种实现彻底分开
    CHECK(nArea < 20000);
}

TEST_CASE("区域会话 09-21: 画笔宽度真的跟着「画笔大小」走") {
    ensureHalconCanvas();   // 20260929 ZJH 直线伸到第 180 列，超过 HALCON 缺省的 128 裁剪
    QString strErr;
    QVariantList rows, cols;
    for (double c = 20.0; c <= 180.0; c += 1.0) { rows << 100.0; cols << c; }   // 一条 161 px 的直线
    HRegion regThin, regFat;
    QVariantMap thin{{"rows", rows}, {"cols", cols}, {"brush", 10.0}};
    QVariantMap fat {{"rows", rows}, {"cols", cols}, {"brush", 40.0}};
    REQUIRE(RegionEditSession::shapeToRegion(QStringLiteral("freehand"), thin, &regThin, &strErr));
    REQUIRE(RegionEditSession::shapeToRegion(QStringLiteral("freehand"), fat,  &regFat,  &strErr));
    const Hlong nThin = areaOf(regThin), nFat = areaOf(regFat);
    INFO("10 px 笔 = " << nThin << "，40 px 笔 = " << nFat);
    // 直线笔迹面积 ≈ 长 × 宽 + 端头圆；宽度四倍，面积应当明显更大（不做精确倍数，形态学有端头效应）
    CHECK(nFat > nThin * 3);
    // 细笔必须真的细：10 px 笔在 161 px 长的线上不该超过 2500
    CHECK(nThin < 2500);

    // 20260921 ZJH 缺省：不带 brush 键时按 30 px（与界面缺省一致），不能静默退化成 1 px 的发丝线
    QVariantMap noBrush{{"rows", rows}, {"cols", cols}};
    HRegion regDef;
    REQUIRE(RegionEditSession::shapeToRegion(QStringLiteral("freehand"), noBrush, &regDef, &strErr));
    const Hlong nDef = areaOf(regDef);
    INFO("不带 brush 键时的面积 = " << nDef << "（应当接近 30 px 笔）");
    CHECK(nDef > nThin * 2);
}

TEST_CASE("区域会话 09-21: 全图填充盖满，再用画笔擦出一条道") {
    // 用户 09-21 要的那个流程：全图填充 + 加入 → 画笔 + 擦除。
    // 这一条钉的是"擦得掉"这件事，以及笔的**顺序**有意义
    ensureHalconCanvas();   // 20260929 ZJH 全图 200×160，超过 HALCON 缺省的 128 裁剪
    const double dH = 200.0, dW = 160.0;
    QVariantMap full{{"r1", 0.0}, {"c1", 0.0}, {"r2", dH - 1}, {"c2", dW - 1}};
    HRegion regFull; QString strErr;
    REQUIRE_MESSAGE(RegionEditSession::shapeToRegion(QStringLiteral("fullimage"), full, &regFull, &strErr),
                    strErr.toStdString());
    CHECK(areaOf(regFull) == static_cast<Hlong>(dH * dW));   // 盖满：面积 = 行 × 列

    QVariantList rows, cols;
    for (double c = 20.0; c <= 140.0; c += 1.0) { rows << 100.0; cols << c; }
    QVariantMap stroke{{"rows", rows}, {"cols", cols}, {"brush", 30.0}};
    HRegion regStroke;
    REQUIRE(RegionEditSession::shapeToRegion(QStringLiteral("freehand"), stroke, &regStroke, &strErr));
    const Hlong nStroke = areaOf(regStroke);

    RegionEditSession ses;
    ses.begin(RegionEditSession::Kind::Mask, QStringLiteral("工位1"), QStringLiteral("节点"), HRegion(), false);
    ses.addStroke(regFull, RegionEditSession::StrokeMode::Add);       // 全图填充 → 加入
    ses.addStroke(regStroke, RegionEditSession::StrokeMode::Erase);   // 画笔 → 擦除
    INFO("盖满 " << static_cast<Hlong>(dH * dW) << " − 擦掉 " << nStroke);
    CHECK(areaOf(ses.accumulated()) == static_cast<Hlong>(dH * dW) - nStroke);
    CHECK(ses.shapeCount() == 2);

    // 顺序**有意义**：反过来先擦后盖，擦那一笔作用在空区域上等于什么都没做，最后剩整幅图。
    // accumulated() 按笔的顺序折叠正是为了这个（09-19 加擦除时定的）
    RegionEditSession ses2;
    ses2.begin(RegionEditSession::Kind::Mask, QStringLiteral("工位1"), QStringLiteral("节点"), HRegion(), false);
    ses2.addStroke(regStroke, RegionEditSession::StrokeMode::Erase);
    ses2.addStroke(regFull, RegionEditSession::StrokeMode::Add);
    CHECK(areaOf(ses2.accumulated()) == static_cast<Hlong>(dH * dW));

    // 撤销把"擦"那一笔退回去
    CHECK(ses.undo());
    CHECK(areaOf(ses.accumulated()) == static_cast<Hlong>(dH * dW));
}
