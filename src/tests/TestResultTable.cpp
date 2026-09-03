// 20260902 ZJH 结果表是算子之间唯一的数据通道，键格式与三种表的存取必须钉死
#include <doctest/doctest.h>
#include "ResultTable.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"
#include "Paths.h"
#include <QDir>
#include <cmath>

using namespace quartz::abi;

TEST_CASE("ResultTable: 标量键为 节点.字段，单值即 N=1") {
    ResultTable t;
    t.setScalar("卡尺", "width", {12.5});
    t.setScalar("找圆", "radius", {3.0, 3.1});
    CHECK(ResultTable::keyOf("卡尺", "width") == "卡尺.width");
    REQUIRE(t.hasScalar("卡尺.width"));
    CHECK(t.scalar("卡尺.width").size() == 1);
    CHECK(t.scalar("卡尺.width")[0].toDouble() == doctest::Approx(12.5));
    CHECK(t.scalar("找圆.radius").size() == 2);
    CHECK(t.scalarKeys().size() == 2);
}

TEST_CASE("ResultTable: 坐标系表与图像表存取") {
    ResultTable t;
    HalconCpp::HHomMat2D hoMat;
    hoMat.HomMat2dIdentity();
    hoMat = hoMat.HomMat2dTranslate(10.0, 20.0);
    t.setFrameMat("匹配", "base", hoMat);
    REQUIRE(t.hasFrameMat("匹配.base"));
    const HalconCpp::HTuple ht = t.frameMat("匹配.base").ConvertToTuple();
    REQUIRE(ht.Length() == 6);
    CHECK(ht[2].D() == doctest::Approx(10.0));               // 20260902 ZJH 平移 x 是第 3 个元素
    CHECK(t.frameMat("没有.这个").ConvertToTuple()[0].D() == doctest::Approx(1.0));   // 缺键给单位阵
    HalconCpp::HImage hoImg;
    hoImg.GenImageConst("byte", 32, 16);
    t.setImage("源", "image", hoImg);
    REQUIRE(t.hasImage("源.image"));
    CHECK(t.image("源.image").Width() == 32);
}

TEST_CASE("ResultTable: 缺键返回空并 has 为 false；点云槽位只存不解释") {
    ResultTable t;
    CHECK_FALSE(t.hasScalar("x.y"));
    CHECK(t.scalar("x.y").isEmpty());
    CHECK_FALSE(t.hasFrameMat("x.y"));
    CHECK_FALSE(t.hasImage("x.y"));
    t.setPointCloud("3d", "cloud", QByteArray("raw"));
    CHECK(t.pointCloud("3d.cloud") == QByteArray("raw"));
    t.clear();
    CHECK(t.scalarKeys().isEmpty());
}

TEST_CASE("CheckItem/OverlayItem: toVariant/fromVariant 往返，经 ResultTable 标量表存取") {
    using namespace quartz::abi;
    CheckItem item;
    item.strName = "直径"; item.strSource = "找圆.diameter"; item.dValue = 42.5; item.dMin = 40.0; item.dMax = 44.0; item.strUnit = "px"; item.bOk = true;
    CheckItem unlimited;
    unlimited.strName = "分数"; unlimited.strSource = "形状匹配.score"; unlimited.dValue = 0.9; unlimited.dMin = 0.7;   // dMax 缺省 1e9 = 不限
    ResultTable table;
    table.setScalar("找圆", kFieldItems, checkItemsToList({item, unlimited}));
    const QVector<CheckItem> back = checkItemsFromList(table.scalar("找圆.items"));
    REQUIRE(back.size() == 2);
    CHECK(back[0].strName == "直径");
    CHECK(back[0].strSource == "找圆.diameter");
    CHECK(back[0].dValue == doctest::Approx(42.5));
    CHECK(back[0].dMin == doctest::Approx(40.0));
    CHECK(back[0].strUnit == "px");
    CHECK(back[0].bOk);
    CHECK(CheckItem::unlimited(back[1].dMax));
    CHECK_FALSE(CheckItem::unlimited(back[1].dMin));
    CHECK(CheckItem::inRange(42.5, 40.0, 44.0));
    CHECK_FALSE(CheckItem::inRange(45.0, 40.0, 44.0));
    CHECK(CheckItem::inRange(123456.0, -1e9, 1e9));                 // 不限
    CHECK_FALSE(CheckItem::inRange(std::nan(""), -1e9, 1e9));      // 20260903 ZJH NaN 永远不在范围内：量不到就是不合格
    OverlayItem poly;
    poly.kind = OverlayKind::Polyline; poly.color = OverlayColor::Ok; poly.pts = {QPointF(1.5, 2.5), QPointF(3.0, 4.0)};
    OverlayItem circle;
    circle.kind = OverlayKind::Circle; circle.color = OverlayColor::Ng; circle.dRow = 10; circle.dCol = 20; circle.dRadius = 5;
    OverlayItem text;
    text.kind = OverlayKind::Text; text.color = OverlayColor::Info; text.pts = {QPointF(7, 8)}; text.strText = "OK";
    table.setScalar("找圆", kFieldOverlay, overlaysToList({poly, circle, text}));
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("找圆.overlay"));
    REQUIRE(ov.size() == 3);
    CHECK(ov[0].kind == OverlayKind::Polyline);
    CHECK(ov[0].color == OverlayColor::Ok);
    REQUIRE(ov[0].pts.size() == 2);
    CHECK(ov[0].pts[1] == QPointF(3.0, 4.0));
    CHECK(ov[1].kind == OverlayKind::Circle);
    CHECK(ov[1].dRadius == doctest::Approx(5.0));
    CHECK(ov[2].strText == "OK");
    CHECK(ov[2].pts.first() == QPointF(7, 8));
    CHECK(OverlayItem::fromVariant(QVariantMap()).kind == OverlayKind::Polyline);   // 空 map 不崩，取缺省
}

TEST_CASE("PathExpand: ${ENV} 展开、未设置的保留原样、相对路径落到 recipes 目录") {
    using namespace quartz::abi;
    qputenv("QZ_PATHEXPAND_TEST", "E:/somewhere");
    CHECK(expandEnv("${QZ_PATHEXPAND_TEST}/images") == "E:/somewhere/images");
    CHECK(expandEnv("plain/path") == "plain/path");
    CHECK(expandEnv("${QZ_PATHEXPAND_UNSET_XYZ}/a") == "${QZ_PATHEXPAND_UNSET_XYZ}/a");   // 20260903 ZJH 未设置就保留，让错误看得见
    qunsetenv("QZ_PATHEXPAND_TEST");
    CHECK(resolveRecipePath("assets/工位1/形状匹配.shm") == quartz::foundation::Paths::recipes() + "/assets/工位1/形状匹配.shm");
    CHECK(resolveRecipePath("E:/abs/x.png") == "E:/abs/x.png");
    CHECK(resolveRecipePath("") == "");
}
