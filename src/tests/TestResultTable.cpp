// 20260902 ZJH 结果表是算子之间唯一的数据通道，键格式与三种表的存取必须钉死
#include <doctest/doctest.h>
#include "ResultTable.h"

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
