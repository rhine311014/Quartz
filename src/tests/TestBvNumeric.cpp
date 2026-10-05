// 20261005 ZJH BetterVision 对位复刻 P1-1：PLC 数值整数化、生效指数与 32 位拆拼的规格用例（S-REG-08、S-REG-09、S-FRM-04）。
// 数值取自 docs/reference/bettervision/10-复刻规格与缺陷清单.md §3.8–3.9 与 05 章 §6、§14（AC-04、AC-12…14）
#include <doctest/doctest.h>
#include "BvNumeric.h"
#include <cmath>    // std::fabs / std::nan
#include <cstdint>  // std::int32_t / std::int16_t / std::uint8_t
#include <limits>   // std::numeric_limits

using namespace quartz::align;

TEST_CASE("S-REG-08 浮点写出 round_half_away(v·10^e)，仅 e>0 时乘：e=1 时 0.25→3、−0.25→−3、0.24→2；e≤0 不缩放；读入 n/10^e 不取整、e≤0 也除（K-17、K-18）") {
    std::int32_t nOut = 0;  // 20261005 ZJH 写出结果
    REQUIRE(bvPackDouble(0.25, 1, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 3);    // 20261005 ZJH 2.5 远离零 → 3
    REQUIRE(bvPackDouble(-0.25, 1, &nOut) == AlignStatus::Ok);
    CHECK(nOut == -3);   // 20261005 ZJH −2.5 远离零 → −3
    REQUIRE(bvPackDouble(0.24, 1, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 2);    // 20261005 ZJH 2.4 → 2
    REQUIRE(bvPackDouble(-0.24, 1, &nOut) == AlignStatus::Ok);
    CHECK(nOut == -2);   // 20261005 ZJH −2.4 → −2
    // 20261005 ZJH e≤0：不缩放（负指数被忽略），只做远离零取整
    REQUIRE(bvPackDouble(2.5, 0, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 3);
    REQUIRE(bvPackDouble(2.5, -2, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 3);    // 20261005 ZJH 不是 0.025 → 0
    REQUIRE(bvPackDouble(-7.49, -1, &nOut) == AlignStatus::Ok);
    CHECK(nOut == -7);
    // 20261005 ZJH 结构缺省倍率 4/4/5 的典型值
    REQUIRE(bvPackDouble(100.560383, 4, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 1005604);
    REQUIRE(bvPackDouble(-2.296628, 5, &nOut) == AlignStatus::Ok);
    CHECK(nOut == -229663);
    // 20261005 ZJH 读入：n=−5000、e=3 → −5.000（不取整）；e≤0 也除（e=−1 放大 10 倍）
    CHECK(bvUnpack(-5000, 3) == -5.0);
    CHECK(std::fabs(bvUnpack(12345, 4) - 1.2345) <= 1e-15);
    CHECK(bvUnpack(5, 0) == 5.0);
    CHECK(bvUnpack(5, -1) == 50.0);
    // 20261005 ZJH 【修】：BV 超出 int32 是未定义行为（直接强转），本库拒绝；NaN / Inf 拒绝
    CHECK(bvPackDouble(300000.0, 4, &nOut) == AlignStatus::OutOfRange);       // 20261005 ZJH 3e9 > int32
    CHECK(bvPackDouble(-300000.0, 4, &nOut) == AlignStatus::OutOfRange);
    CHECK(bvPackDouble(2147483647.4, 0, &nOut) == AlignStatus::Ok);           // 20261005 ZJH 上边界内
    CHECK(nOut == 2147483647);
    CHECK(bvPackDouble(2147483647.5, 0, &nOut) == AlignStatus::OutOfRange);   // 20261005 ZJH 进位后越界
    CHECK(bvPackDouble(-2147483648.4, 0, &nOut) == AlignStatus::Ok);          // 20261005 ZJH 下边界内
    CHECK(nOut == std::numeric_limits<std::int32_t>::min());
    CHECK(bvPackDouble(std::nan(""), 4, &nOut) == AlignStatus::NonFinite);
    CHECK(bvPackDouble(std::numeric_limits<double>::infinity(), 0, &nOut) == AlignStatus::NonFinite);
    CHECK(bvPackDouble(1.0, 4, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-REG-08 整数类（触发、码、结果、计数、序号）用 e_U=0 原样写；整数重载 e>0 时 (int)(n·10^e)") {
    std::int32_t nOut = 0;  // 20261005 ZJH 写出结果
    REQUIRE(bvPackInt(14, 0, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 14);      // 20261005 ZJH 触发值原样
    REQUIRE(bvPackInt(-1, 0, &nOut) == AlignStatus::Ok);
    CHECK(nOut == -1);      // 20261005 ZJH 结果码原样
    REQUIRE(bvPackInt(7, -3, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 7);       // 20261005 ZJH e≤0 原样
    REQUIRE(bvPackInt(7, 3, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 7000);    // 20261005 ZJH e>0 放大
    REQUIRE(bvPackInt(-12, 2, &nOut) == AlignStatus::Ok);
    CHECK(nOut == -1200);
    CHECK(bvPackInt(3000000, 4, &nOut) == AlignStatus::OutOfRange);  // 20261005 ZJH 3e10 越界
    CHECK(bvPackInt(1, 1, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-REG-09 生效指数：系统 3/3、工位 4/4/5、UsePlatformComm=0 → 5.9853 mm→5985、−10.2359 mm→−10236、0.5°→500；改为 1 → 5 mm→50000、0.5°→50000；e_U 恒 0") {
    const BvSystemUnitExp expSystem{3, 3};    // 20261005 ZJH 系统级 CommXYUnitExp=3、CommDUnitExp=3（现场实际）
    const BvUnitExp expStation{4, 4, 5, 2};   // 20261005 ZJH 工位三值 4/4/5；e_U 故意填 2，确认生效值仍是 0
    const BvUnitExp expSys = bvEffectiveUnitExp(false, expSystem, expStation);  // 20261005 ZJH UsePlatformComm=0
    CHECK(expSys.nX == 3);
    CHECK(expSys.nY == 3);
    CHECK(expSys.nD == 3);
    CHECK(expSys.nU == 0);
    std::int32_t nOut = 0;  // 20261005 ZJH 写出结果
    REQUIRE(bvPackDouble(5.9853, expSys.nX, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 5985);
    REQUIRE(bvPackDouble(-10.2359, expSys.nY, &nOut) == AlignStatus::Ok);
    CHECK(nOut == -10236);
    REQUIRE(bvPackDouble(0.5, expSys.nD, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 500);
    const BvUnitExp expSta = bvEffectiveUnitExp(true, expSystem, expStation);  // 20261005 ZJH UsePlatformComm=1
    CHECK(expSta.nX == 4);
    CHECK(expSta.nY == 4);
    CHECK(expSta.nD == 5);
    CHECK(expSta.nU == 0);
    REQUIRE(bvPackDouble(5.0, expSta.nX, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 50000);
    REQUIRE(bvPackDouble(0.5, expSta.nD, &nOut) == AlignStatus::Ok);
    CHECK(nOut == 50000);
    // 20261005 ZJH 结构缺省值：e_U=0、e_X=4、e_Y=4、e_D=5（CPP.h:19-28）
    const BvUnitExp expDefault;
    CHECK(expDefault.nX == 4);
    CHECK(expDefault.nY == 4);
    CHECK(expDefault.nD == 5);
    CHECK(expDefault.nU == 0);
}

TEST_CASE("S-FRM-04 32 位值低字在低地址；单字拆分 L=(int16)(D&0xFFFF)、H=(int16)(D>>16)：123456 → (−7616, 1)；MC 字节流里 5000 为 88 13 00 00") {
    std::int16_t nLow = 0;   // 20261005 ZJH 低字
    std::int16_t nHigh = 0;  // 20261005 ZJH 高字
    bvSplitDWord(123456, &nLow, &nHigh);
    CHECK(nLow == -7616);    // 20261005 ZJH 0xE240 按有符号解释
    CHECK(nHigh == 1);
    CHECK(bvJoinDWord(nLow, nHigh) == 123456);  // 20261005 ZJH 拼回
    bvSplitDWord(-1, &nLow, &nHigh);
    CHECK(nLow == -1);
    CHECK(nHigh == -1);
    CHECK(bvJoinDWord(nLow, nHigh) == -1);
    bvSplitDWord(-229663, &nLow, &nHigh);      // 20261005 ZJH 负数往返
    CHECK(bvJoinDWord(nLow, nHigh) == -229663);
    bvSplitDWord(32768, &nLow, &nHigh);        // 20261005 ZJH 0x8000 边界
    CHECK(nLow == -32768);
    CHECK(nHigh == 0);
    bvSplitDWord(std::numeric_limits<std::int32_t>::min(), &nLow, &nHigh);
    CHECK(nLow == 0);
    CHECK(nHigh == std::numeric_limits<std::int16_t>::min());
    CHECK(bvJoinDWord(nLow, nHigh) == std::numeric_limits<std::int32_t>::min());
    bvSplitDWord(5, nullptr, &nHigh);          // 20261005 ZJH 输出指针可空
    CHECK(nHigh == 0);
    const auto arrBytes = bvDWordToMcBytes(5000);  // 20261005 ZJH MC 3E 二进制
    CHECK(arrBytes[0] == 0x88);
    CHECK(arrBytes[1] == 0x13);
    CHECK(arrBytes[2] == 0x00);
    CHECK(arrBytes[3] == 0x00);
    const auto arrNeg = bvDWordToMcBytes(-2);      // 20261005 ZJH 负数补码
    CHECK(arrNeg[0] == 0xFE);
    CHECK(arrNeg[1] == 0xFF);
    CHECK(arrNeg[2] == 0xFF);
    CHECK(arrNeg[3] == 0xFF);
}
