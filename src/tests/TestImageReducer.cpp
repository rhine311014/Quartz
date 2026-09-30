// 20260913 ZJH HC2-T1：显示出口的降采样内核。三组判据各照住一个设计选择——
//   ① levelFor 的选级口径：**取不小于目标尺寸的最后一级**（选过头就是欠采样，
//      量测界面上等于把一行缺陷抹掉；选不足则白扛大图）；
//   ② 逐级减半而不是一次大倍率缩（HC2 设计 §2 实测：一次大倍率 weighted 反而更贵）；
//   ③ 缩出来的图**不引用源图内存**——这是整条出口的意义所在：产出之后源帧（相机池块）
//      必须能立刻还回去。用「源图析构后缩小图仍可读」来钉。
#include "ImageReducer.h"
#include <doctest/doctest.h>
#include <QString>
#include <HalconCpp.h>

using namespace quartz::ui;
using namespace HalconCpp;

namespace {

// 行方向线性渐变：降采样后每一行的均值应当与源图同一行带的均值接近，
// 纯色图看不出插值是否真的做了，渐变能
HImage makeRamp(int nW, int nH) {
    HImage hoImg;
    // 20260929 ZJH 规范审查 P1-1：参考点行列（第 4、5 个参数）在这个重载里是 Hlong，传整数 0，不传 0.0
    hoImg.GenImageGrayRamp(0.0, 255.0 / (nW > 1 ? nW - 1 : 1), 0.0, 0, 0, nW, nH);
    return hoImg;
}

}

TEST_CASE("降采样 ①: levelFor 取不小于目标尺寸的最后一级") {
    // 20260913 ZJH 判据是**适口后真正上屏的尺寸**，不是调用方给的目标框（见 ImageReducer.h）。
    // 6576×4384 放进 1920×1080：适口比 = min(1920/6576, 1080/4384) = 0.2464（**高度**是约束轴），
    // 上屏 1620×1080。层 1=3288×2192、层 2=1644×1096 都 ≥ 上屏，层 3=822×548 不够 ⇒ 停在层 2
    CHECK(ImageReducer::levelFor(6576, 4384, 1920, 1080) == 2);
    // 放进 800×600：适口比 = min(0.1217, 0.1369) = 0.1217（宽度是约束轴），上屏 800×533。
    // 层 3=822×548 仍 ≥ 上屏，层 4=411×274 不够 ⇒ 停在层 3
    CHECK(ImageReducer::levelFor(6576, 4384, 800, 600) == 3);
    // 目标比源还大：一级都不降
    CHECK(ImageReducer::levelFor(640, 480, 1920, 1080) == 0);
    // 正好相等：不降
    CHECK(ImageReducer::levelFor(1920, 1080, 1920, 1080) == 0);
    // 20260913 ZJH 长宽比严重不匹配（线扫图）：8192×128 放进 1920×1080，适口比
    // = min(1920/8192, 1080/128) = 0.234，**宽度**是约束轴，上屏只有 1920×30。
    // 层 2=2048×32 仍 ≥ 上屏，层 3=1024×16 宽度不够 ⇒ 停在层 2。
    // 这一条是本组最要紧的：按「目标框两轴都要 ≥」的错口径判，高度 128 一开始就小于 1080，
    // 会得出「一级都不能降」，白扛一张 8192 宽的图上界面线程
    CHECK(ImageReducer::levelFor(8192, 128, 1920, 1080) == 2);
    // 非法入参不崩、不返回负数
    CHECK(ImageReducer::levelFor(0, 0, 1920, 1080) == 0);
    CHECK(ImageReducer::levelFor(6576, 4384, 0, 0) == 0);
}

TEST_CASE("降采样 ②: reduceTo 出的图是逐级减半的那一级，尺寸不小于目标") {
    const HImage hoSrc = makeRamp(6576, 4384);
    DisplayImage img;
    QString strErr;
    REQUIRE_MESSAGE(ImageReducer::reduceTo(hoSrc, 1920, 1080, &img, &strErr), strErr.toStdString());
    CHECK(img.nLevel == 2);
    CHECK(img.nSrcWidth == 6576);
    CHECK(img.nSrcHeight == 4384);
    // 层 2 = ceil(ceil(6576/2)/2) × ceil(ceil(4384/2)/2)
    CHECK(static_cast<int>(img.hoImage.Width()) == 1644);
    CHECK(static_cast<int>(img.hoImage.Height()) == 1096);
    // 不欠采样：适口上屏是 1620×1080，层 2 的两轴都不小于它
    CHECK(static_cast<int>(img.hoImage.Width()) >= 1620);
    CHECK(static_cast<int>(img.hoImage.Height()) >= 1080);
    CHECK(img.dScale == doctest::Approx(1644.0 / 6576.0));
    CHECK(img.nReduceUs > 0);

    // 目标比源大：原样返回，不放大（放大是界面的事，出口不做）
    DisplayImage img2;
    REQUIRE(ImageReducer::reduceTo(makeRamp(640, 480), 1920, 1080, &img2, &strErr));
    CHECK(img2.nLevel == 0);
    CHECK(static_cast<int>(img2.hoImage.Width()) == 640);
    CHECK(img2.dScale == doctest::Approx(1.0));
}

TEST_CASE("降采样 ③: 缩出来的图不引用源图内存——源没了它仍可读") {
    // 20260913 ZJH 这是整条出口存在的理由：产出缩小图之后，源帧（相机池块）必须能立刻归还。
    // 若 reduce 出来的图与源共享像素（HALCON 的 full_domain / 某些零拷贝路径就会这样），
    // 池块一还就是悬垂读，而且多半读不出崩溃、只是画面花——最难查的那一类
    DisplayImage img;
    QString strErr;
    {
        const HImage hoSrc = makeRamp(2048, 1536);
        REQUIRE_MESSAGE(ImageReducer::reduceTo(hoSrc, 512, 384, &img, &strErr), strErr.toStdString());
    }   // hoSrc 在这里析构
    // 源已经没了：把整张图读一遍，值域必须还是渐变该有的样子
    HTuple htMin, htMax, htRange;
    img.hoImage.MinMaxGray(img.hoImage, 0, &htMin, &htMax, &htRange);
    CHECK(htMin[0].D() >= 0.0);
    CHECK(htMax[0].D() > 100.0);            // 渐变到 255 附近，不该是一片 0
    CHECK(htMax[0].D() <= 255.0);
}

TEST_CASE("降采样 ④: 灰度分布保住——降采样不是把图弄坏") {
    // 行方向渐变，降采样后整体均值应与源图接近（逐级减半是盒式平均，均值几乎不变）
    const HImage hoSrc = makeRamp(4096, 1024);
    // 20260913 ZJH HALCON C++ 绑定偏差：Intensity **返回**均值、只出一个偏差参数，
    // 不是 void + 两个出参（与 MinMaxGray 的 void + 三出参又不一样，每个都得先读头文件）
    HTuple htDevSrc;
    const HTuple htMeanSrc = hoSrc.Intensity(hoSrc, &htDevSrc);

    DisplayImage img;
    QString strErr;
    REQUIRE_MESSAGE(ImageReducer::reduceTo(hoSrc, 1024, 256, &img, &strErr), strErr.toStdString());
    HTuple htDevDst;
    const HTuple htMeanDst = img.hoImage.Intensity(img.hoImage, &htDevDst);
    INFO("src mean=" << htMeanSrc[0].D() << " dst mean=" << htMeanDst[0].D());
    CHECK(htMeanDst[0].D() == doctest::Approx(htMeanSrc[0].D()).epsilon(0.01));
}

TEST_CASE("降采样 ⑤: 空图与坏入参给出错误而不是崩") {
    DisplayImage img;
    QString strErr;
    HImage hoEmpty;   // 未初始化
    CHECK_FALSE(ImageReducer::reduceTo(hoEmpty, 1920, 1080, &img, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 目标尺寸非正：明确拒绝，不要悄悄按缺省值干活
    CHECK_FALSE(ImageReducer::reduceTo(makeRamp(640, 480), 0, 0, &img, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // pOut 为空指针也不能崩
    CHECK_FALSE(ImageReducer::reduceTo(makeRamp(640, 480), 320, 240, nullptr, &strErr));
}
