// 20260919 ZJH 模型区体检（用户 09-19「训练模型还是很麻烦」，看过大恒 GxCtrlSys 的
// QShapeModelTeachWidget::getDifferenceMeanGray 之后做的加强版）。这一组用例钉三件事：
//   ① **纹理块要被照出来**——这是全组最要紧的一条，09-17 现场就栽在这里：点阵纹理件框进去训出
//      549243 个模型点，训练"成功"了、跑起来又慢又不准。体检要在框完那一刻就说出来；
//   ② 一块有干净轮廓的地方要判"可以"，不能把好框也报警——见红就慌会让用户把够用的框反复改；
//   ③ 平坦无边缘、以及与背景不分的两种坏情形各自说对原因，而不是一句笼统的"不行"。
#include <doctest/doctest.h>

#include "ModelHealth.h"

#include <HalconCpp.h>
#include <QVariantMap>

using namespace quartz::ui;
using namespace HalconCpp;

namespace {

QVariantMap roiOf(double dR1, double dC1, double dR2, double dC2) {
    return QVariantMap{{QStringLiteral("r1"), dR1}, {QStringLiteral("c1"), dC1},
                       {QStringLiteral("r2"), dR2}, {QStringLiteral("c2"), dC2}};
}

HImage constImage(Hlong nW, Hlong nH, double dGray) {
    HImage img;
    img.GenImageConst("byte", nW, nH);
    return img.ScaleImage(0.0, dGray);
}

}   // namespace

TEST_CASE("ModelHealth 09-19: 有干净轮廓的一块判「可以」") {
    // 400×400 暗底，中间一个 120×120 的亮方块。框住方块 + 一圈余量：
    // 方块的四条边就是模型要匹的轮廓，边缘占比不高不低，正是一块理想的模型区
    HImage img = constImage(400, 400, 40.0);
    HRegion block;
    block.GenRectangle1(140.0, 140.0, 259.0, 259.0);
    img = img.PaintRegion(block, 210.0, HTuple("fill"));

    const ModelHealth h = checkModelRoi(img, roiOf(120.0, 120.0, 279.0, 279.0));
    REQUIRE_MESSAGE(h.bValid, h.strVerdict.toStdString());
    CHECK_FALSE(h.bWarn);                       // 好框不报警
    CHECK(h.strVerdict.contains(QStringLiteral("可以")));
    CHECK(h.dContrast > 12.0);                  // 与周围确实不一样亮
    CHECK(h.dEdgeRatio > 0.01);                 // 有边缘
    CHECK(h.dEdgeRatio < 0.35);                 // 但不是满屏都是边缘
}

TEST_CASE("ModelHealth 09-19: 纹理块要被照出来（09-17 那个坑）") {
    // 20260919 ZJH 用棋盘格模拟点阵纹理：每个格子 2 px，整块全是边缘。
    // 09-17 的现场是一个表面带点阵纹理的件，框进去训出 549243 个模型点——
    // 训练不报错，跑起来又慢又不准。体检要在框完那一刻就说出来
    HImage img = constImage(400, 400, 40.0);
    HRegion dots;
    dots.GenEmptyRegion();
    for (Hlong r = 100; r < 300; r += 4) {
        for (Hlong c = 100; c < 300; c += 4) {
            HRegion one;
            one.GenRectangle1(static_cast<double>(r), static_cast<double>(c),
                              static_cast<double>(r + 1), static_cast<double>(c + 1));
            dots = dots.Union2(one);
        }
    }
    img = img.PaintRegion(dots, 220.0, HTuple("fill"));

    const ModelHealth h = checkModelRoi(img, roiOf(110.0, 110.0, 289.0, 289.0));
    REQUIRE_MESSAGE(h.bValid, h.strVerdict.toStdString());
    CHECK(h.bWarn);                                             // 必须报警
    CHECK(h.dEdgeRatio > 0.35);                                 // 边缘占比顶上去了
    CHECK(h.strVerdict.contains(QStringLiteral("纹理")));        // 而且说出是纹理，不是一句笼统的"不行"
    CHECK(h.strVerdict.contains(QStringLiteral("纹理模板")));    // 并给出出路（专家档那个开关）
}

TEST_CASE("ModelHealth 09-19: 平坦一片、与背景不分，各自说对原因") {
    // ① 整幅同一个灰度：框在哪都既没边缘、也与周围没差别
    {
        const ModelHealth h = checkModelRoi(constImage(400, 400, 128.0), roiOf(100.0, 100.0, 299.0, 299.0));
        REQUIRE(h.bValid);
        CHECK(h.bWarn);
        CHECK(h.dEdgeRatio < 0.01);
        CHECK(h.dContrast < 12.0);
        CHECK(h.strVerdict.contains(QStringLiteral("边缘")));
        CHECK(h.strVerdict.contains(QStringLiteral("一样亮")));   // 两个毛病都点到
    }
    // ② 有边缘、但框内外亮度几乎一样：能建模型，只是整幅找时容易匹到别处——提醒，**不**报警
    {
        // 暗底上铺两块细长亮条（有边缘），框内外的平均灰度靠控制亮条密度做到接近
        HImage img = constImage(400, 400, 100.0);
        HRegion bars;
        bars.GenEmptyRegion();
        for (Hlong r = 0; r < 400; r += 40) {
            HRegion one;
            one.GenRectangle1(static_cast<double>(r), 0.0, static_cast<double>(r + 8), 399.0);
            bars = bars.Union2(one);
        }
        img = img.PaintRegion(bars, 160.0, HTuple("fill"));
        const ModelHealth h = checkModelRoi(img, roiOf(100.0, 100.0, 299.0, 299.0));
        REQUIRE(h.bValid);
        CHECK(h.dEdgeRatio > 0.01);      // 边缘是有的
        CHECK(h.dContrast < 12.0);       // 但框内外亮度差不多（条纹整幅都有）
        CHECK_FALSE(h.bWarn);            // 这不是致命问题，不标红
        CHECK(h.strVerdict.contains(QStringLiteral("搜索范围")));   // 给的是"缩搜索范围"这条出路
    }
}

TEST_CASE("ModelHealth 09-19: 量不了的几种情形各自说清，且不崩") {
    // 没有图
    {
        const ModelHealth h = checkModelRoi(HImage(), roiOf(0.0, 0.0, 10.0, 10.0));
        CHECK_FALSE(h.bValid);
        CHECK(h.strVerdict.contains(QStringLiteral("工作图")));
    }
    // 没有框（键不全）
    {
        const ModelHealth h = checkModelRoi(constImage(100, 100, 50.0), QVariantMap());
        CHECK_FALSE(h.bValid);
        CHECK(h.strVerdict.contains(QStringLiteral("还没框")));
    }
    // 框退化成一条线
    {
        const ModelHealth h = checkModelRoi(constImage(400, 400, 50.0), roiOf(10.0, 10.0, 10.5, 200.0));
        CHECK_FALSE(h.bValid);
        CHECK(h.strVerdict.contains(QStringLiteral("太小")));
    }
    // 20260919 ZJH 框的角写反（r1 > r2）不该崩，也不该量成空——实际拖框时松手的方向决定角的顺序，
    // 而界面那一层并不保证先小后大
    {
        HImage img = constImage(400, 400, 40.0);
        HRegion block;
        block.GenRectangle1(140.0, 140.0, 259.0, 259.0);
        img = img.PaintRegion(block, 210.0, HTuple("fill"));
        const ModelHealth h = checkModelRoi(img, roiOf(279.0, 279.0, 120.0, 120.0));
        REQUIRE(h.bValid);
        CHECK(h.dEdgeRatio > 0.01);
    }
    // 框超出图幅：钳进去照样量得出，不抛
    {
        const ModelHealth h = checkModelRoi(constImage(400, 400, 50.0), roiOf(-50.0, -50.0, 9999.0, 9999.0));
        CHECK(h.bValid);
    }
}
