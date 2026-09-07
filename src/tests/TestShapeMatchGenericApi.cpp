// 20260907 ZJH SM Task 1：本文件不测 Quartz 代码，测的是本计划依赖的 HALCON 26.05 通用形状模型行为。
// 任一条断言失败 = 计划前提不成立，先停下报告，不要改断言凑绿（spec §3.2 V1/V3/V6、裁定 R7/R8）
#include <doctest/doctest.h>
#include <QDir>
#include <QUuid>
#include <HalconCpp.h>
#include <cmath>
using namespace HalconCpp;
namespace {
// 20260907 ZJH 合成零件：200×200 暗底，中央一块 60×40 亮矩形 + 右下角一个亮圆（打破旋转对称，角度才唯一）
HImage synthPart() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;  dot.GenCircle(70.0, 140.0, 8.0);
    return img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
}
// 20260907 ZJH 训练一个通用形状模型：极性度量 + 指定训练域（ReduceDomain 裁掉背景，只留零件轮廓）
HShapeModel trainGeneric(const HImage& ref, const HRegion& domain) {
    HShapeModel model;
    model.CreateGenericShapeModel();
    model.SetGenericShapeModelParam(HTuple("metric"), HTuple("use_polarity"));
    model.TrainGenericShapeModel(ref.ReduceDomain(domain));
    return model;
}
}
TEST_CASE("HALCON 通用模型: 结果下标 0 起、'all' 与下标一致、hom_mat_2d 六元组、contrast 估计值可读（R3/R7）") {
    const HImage ref = synthPart();
    HRegion domain; domain.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    HShapeModel model = trainGeneric(ref, domain);
    model.SetGenericShapeModelParam(HTuple("min_score"), HTuple(0.6));
    Hlong nCount = 0;
    HGenericShapeModelResult res = model.FindGenericShapeModel(ref, &nCount);
    REQUIRE(nCount == 1);
    // 20260907 ZJH R7：MatchSelector="all" 取到的整表应与按下标 0 单独取到的一致——证明下标从 0 起、"all" 不是从 1 起
    const HTuple htAll = res.GetGenericShapeModelResult(HTuple("all"), "row");
    const HTuple htOne = res.GetGenericShapeModelResult(HTuple(static_cast<Hlong>(0)), "row");
    REQUIRE(htAll.Length() == 1);
    CHECK(htOne[0].D() == doctest::Approx(htAll[0].D()));
    CHECK(htOne[0].D() == doctest::Approx(100.0).epsilon(0.01));   // 原点 = 训练域重心 (100,110)
    // 20260907 ZJH hom_mat_2d 应是可直接喂给 HHomMat2D 的六元组，仿射变换模型原点应落回图上匹配位置
    const HTuple htHom = res.GetGenericShapeModelResult(HTuple(static_cast<Hlong>(0)), "hom_mat_2d");
    REQUIRE(htHom.Length() == 6);
    HHomMat2D hom(htHom);
    double dCol = 0;
    const double dRow = hom.AffineTransPoint2d(0.0, 0.0, &dCol);   // 模型原点 → 图上位置
    CHECK(dRow == doctest::Approx(100.0).epsilon(0.01));
    CHECK(dCol == doctest::Approx(110.0).epsilon(0.01));
    // 20260907 ZJH R3：'auto' 的对比度训练后读回是数值（非字符串占位），且 high >= low
    // 20260907 ZJH HALCON 偏差（HTupleElement.h 确认）：HTupleElementType::eElementTypeString，非 brief 草稿的
    // eTupleTypeString（HTuple.h:34 属另一枚举 HTupleType）
    const HTuple htLow = model.GetGenericShapeModelParam(HTuple("contrast_low"));
    const HTuple htHigh = model.GetGenericShapeModelParam(HTuple("contrast_high"));
    CHECK(htLow[0].Type() != HTupleElementType::eElementTypeString);
    CHECK(htHigh[0].D() >= htLow[0].D());
}
TEST_CASE("HALCON 通用模型: 写读 .shm 保留负区域与原点（V1）") {
    const HImage ref = synthPart();
    HRegion domain; domain.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    HShapeModel model;
    model.CreateGenericShapeModel();
    HRegion clutter; clutter.GenRectangle1(80.0, 160.0, 120.0, 190.0);   // 零件右侧，不与轮廓相交
    model.SetGenericShapeModelObject(clutter, HTuple("clutter_region"));
    model.TrainGenericShapeModel(ref.ReduceDomain(domain));
    model.SetGenericShapeModelParam(HTuple("origin_row"), HTuple(10.0));
    model.SetGenericShapeModelParam(HTuple("origin_column"), HTuple(20.0));
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_sm_api_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    const QString strFile = strDir + QStringLiteral("/m.gshm");
    model.WriteShapeModel(strFile.toStdString().c_str());
    HShapeModel back;
    back.ReadShapeModel(strFile.toStdString().c_str());
    // 20260907 ZJH V1：clutter_region、origin_row/column 三项落盘后读回必须原样保留
    CHECK(QString::fromUtf8(back.GetGenericShapeModelParam(HTuple("use_clutter"))[0].S().Text()) == QStringLiteral("true"));
    CHECK(back.GetGenericShapeModelParam(HTuple("origin_row"))[0].D() == doctest::Approx(10.0));
    CHECK(back.GetGenericShapeModelParam(HTuple("origin_column"))[0].D() == doctest::Approx(20.0));
    // 20260907 ZJH R8：设了原点之后轮廓相对原点——原点上移 10、左移 20 等价于轮廓下移右移
    const HXLDCont cont = back.GetShapeModelContours(1);
    HTuple rows, cols;
    cont.SelectObj(1).GetContourXld(&rows, &cols);
    double dMinRow = 1e9;
    for (Hlong i = 0; i < rows.Length(); ++i) dMinRow = std::min(dMinRow, rows[i].D());
    CHECK(dMinRow < 0.0);   // 矩形上沿在原点上方：原点在重心 (100,110)+(10,20)，矩形上沿 row 80 → 相对 -30
    QDir(strDir).removeRecursively();
}
TEST_CASE("HALCON 通用模型: 超时抛 9400（V3/R4）") {
    HImage big; big.GenImageConst("byte", 3000, 3000);
    big = big.ScaleImage(0.0, 30.0);
    const HImage part = synthPart();
    HRegion domain; domain.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    HShapeModel model = trainGeneric(part, domain);
    model.SetGenericShapeModelParam(HTuple("min_score"), HTuple(0.05));
    model.SetGenericShapeModelParam(HTuple("greediness"), HTuple(0.0));
    model.SetGenericShapeModelParam(HTuple("timeout"), HTuple(static_cast<Hlong>(1)));
    Herror nCode = 0;
    try {
        Hlong n = 0;
        model.FindGenericShapeModel(big, &n);
    } catch (const HException& e) {
        nCode = e.ErrorCode();
    }
    CHECK(nCode == 9400);
}
TEST_CASE("HALCON drawing object: 多边形 xld 参数名 row/column（V6）") {
    HDrawingObject poly;
    HTuple rows, cols;
    rows.Append(10.0).Append(10.0).Append(50.0).Append(50.0);
    cols.Append(10.0).Append(50.0).Append(50.0).Append(10.0);
    poly.CreateDrawingObjectXld(rows, cols);
    // 20260907 ZJH V6：未附着窗口的 HDrawingObject 是否允许 GetDrawingObjectParams 取值，属运行时未知行为——
    // 若抛异常则降级为 WARN（不判失败），台账记「V6 需在 P2 窗口内核实」，不拿断言凑绿
    try {
        const HTuple htRows = poly.GetDrawingObjectParams("row");
        const HTuple htCols = poly.GetDrawingObjectParams("column");
        CHECK(htRows.Length() == 4);
        CHECK(htCols.Length() == 4);
        CHECK(htRows[2].D() == doctest::Approx(50.0));
    } catch (const HException& e) {
        WARN_MESSAGE(false, "V6 需在 P2 窗口内核实：未附着窗口的 HDrawingObject 取参数抛出 HException，错误码=" << e.ErrorCode());
    }
}
