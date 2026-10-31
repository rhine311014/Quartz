// 20261006 ZJH BetterVision 对位复刻 P2-3：虚拟对象 Mark（02 §2.5.6）与位置虚拟（02 §2.5.5、§2.3.12、03 §1.7）的数学用例（S-PIX-09 余下部分）。
// 数值：求偏移 / 回放按 02 §2.5.6 的公式与 BV 源码的「投影长度 + 分量符号」写法用 Python 双精度独立复算（.tmp_test 脚本，未入库）；
// 回放用 BV 样例 WS0/Jobs/001 的两组偏移 (8.473808, −8.310079)、(−8.201499, −8.317946)（07 §… VObjectOffset 原值）。
// 照抄的两个怪行为（cos θ < 0 时回放得镜像、N = 5 回放反向）各钉一条，出处是 02 §2.5.6 原文（规格写明，不登记为差异；20261007 ZJH 评审 m4 改引）。
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR
#include "AlignAngle.h"
#include "AlignPixelToPlatform.h"
#include "AlignVirtual.h"
#include <array>    // std::array
#include <vector>   // std::vector

using namespace quartz::align;

namespace {

// 20261006 ZJH 只有主点的点
CoordPos vpt(double dX, double dY) {
    CoordPos pos;             // 20261006 ZJH 角度、辅助点缺省 0
    pos.vPos = Vec2{dX, dY};  // 20261006 ZJH 主点
    return pos;               // 20261006 ZJH 返回
}

// 20261006 ZJH 刚体变换：绕原点转 dDeg 再平移 vShift
Vec2 rigid(const Vec2& p, double dDeg, const Vec2& vShift) {
    return rotateDeg(p, dDeg) + vShift;   // 20261006 ZJH R(θ)p + t
}

// 20261006 ZJH 不分离 N=2 的对象 / 虚拟对象平台坐标（Python 复算用的同一组）
const Vec2 kM0{-49.873, 1.237};   // 20261006 ZJH 对象位置 1
const Vec2 kM1{50.214, -0.912};   // 20261006 ZJH 对象位置 2
const Vec2 kV0{-41.402, -7.081};  // 20261006 ZJH 虚拟对象位置 1
const Vec2 kV1{42.011, -9.245};   // 20261006 ZJH 虚拟对象位置 2

}  // namespace

TEST_CASE("S-PIX-09 02 §2.5.6 虚拟对象 Mark 坐标系 x 轴：不分离 N=2 CH0→CH1、N=3/4 CH1→CH2、N=5 求偏移 CH2→CH3 / 回放 CH3→CH2、"
          "N=6 CH4 在 CH2CH3 上的垂足→CH4；分离只认 N=4（CH0→CH1）；其余 NotSupported，N=6 垂足不定 Singular") {
    double dDeg = 0.0;   // 20261006 ZJH 输出角
    // 20261006 ZJH N=2 不分离：∠(M0→M1)
    REQUIRE(virtualObjectAxisDeg({kM0, kM1}, AlignLayout{2, false}, false, &dDeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeg, -1.2300270156768733, 1e-12);
    // 20261006 ZJH N=4 不分离：CH1→CH2（朝左下，cos θ < 0）
    const std::vector<Vec2> vec4 = {Vec2{-50, -30}, Vec2{50, -30.4}, Vec2{-49.6, 30.2}, Vec2{50.3, 29.9}};
    REQUIRE(virtualObjectAxisDeg(vec4, AlignLayout{4, false}, false, &dDeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeg, 148.68225816025688, 1e-12);
    // 20261006 ZJH N=3 同样 CH1→CH2
    REQUIRE(virtualObjectAxisDeg({vec4[0], vec4[1], vec4[2]}, AlignLayout{3, false}, true, &dDeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeg, 148.68225816025688, 1e-12);
    // 20261006 ZJH N=5：求偏移 CH2→CH3、回放 CH3→CH2（照抄反向）
    const std::vector<Vec2> vec5 = {Vec2{-60, -20}, Vec2{60, -20.5}, Vec2{-60.2, 20}, Vec2{60.1, 19.6}, Vec2{0.3, 40.0}};
    REQUIRE(virtualObjectAxisDeg(vec5, AlignLayout{5, false}, false, &dDeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeg, -0.1905089554944614, 1e-12);
    REQUIRE(virtualObjectAxisDeg(vec5, AlignLayout{5, false}, true, &dDeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeg, 179.80949104450553, 1e-12);
    // 20261006 ZJH N=6：垂足 → CH4
    std::vector<Vec2> vec6 = vec5;
    vec6.push_back(Vec2{0.0, 0.0});
    REQUIRE(virtualObjectAxisDeg(vec6, AlignLayout{6, false}, false, &dDeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeg, 89.80949104450553, 1e-12);
    // 20261006 ZJH 分离 N=4：CH0→CH1
    REQUIRE(virtualObjectAxisDeg({kM0, kM1, Vec2{}, Vec2{}}, AlignLayout{4, true}, false, &dDeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeg, -1.2300270156768733, 1e-12);
    // 20261006 ZJH 不支持的组合：分离 N=2 / 8、不分离 N=1 / 7
    CHECK(virtualObjectAxisDeg({kM0, kM1}, AlignLayout{2, true}, false, &dDeg) == AlignStatus::NotSupported);
    CHECK(virtualObjectAxisDeg(std::vector<Vec2>(8), AlignLayout{8, true}, false, &dDeg) == AlignStatus::NotSupported);
    CHECK(virtualObjectAxisDeg({kM0}, AlignLayout{1, false}, false, &dDeg) == AlignStatus::NotSupported);
    CHECK(virtualObjectAxisDeg(std::vector<Vec2>(7), AlignLayout{7, false}, false, &dDeg) == AlignStatus::NotSupported);
    // 20261006 ZJH N=6 时 CH2 与 CH3 重合：垂足不定
    std::vector<Vec2> vecBad = vec6;
    vecBad[3] = vecBad[2];
    CHECK(virtualObjectAxisDeg(vecBad, AlignLayout{6, false}, false, &dDeg) == AlignStatus::Singular);
    // 20261006 ZJH 点数不够、输出空
    CHECK(virtualObjectAxisDeg({kM0}, AlignLayout{2, false}, false, &dDeg) == AlignStatus::InvalidArgument);
    CHECK(virtualObjectAxisDeg({kM0, kM1}, AlignLayout{2, false}, false, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-PIX-09 02 §2.5.6 求偏移（Python 独立复算）：不分离 N=2，off = sgn(cos θ)·((V−M)·u, (V−M)·v)") {
    std::vector<Vec2> vecOff;   // 20261006 ZJH 输出
    REQUIRE(calcVirtualObjectOffsets({kM0, kM1}, {kV0, kV1}, AlignLayout{2, false}, &vecOff) == AlignStatus::Ok);
    REQUIRE(vecOff.size() == 2);
    ALIGN_CHECK_NEAR(vecOff[0].dX, 8.647605320006324, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[0].dY, -8.134241650541142, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[1].dX, -8.022230509271997, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[1].dY, -8.507168486406359, 1e-12);
    // 20261006 ZJH 点数少于 N、输出空
    CHECK(calcVirtualObjectOffsets({kM0}, {kV0, kV1}, AlignLayout{2, false}, &vecOff) == AlignStatus::InvalidArgument);
    CHECK(calcVirtualObjectOffsets({kM0, kM1}, {kV0, kV1}, AlignLayout{2, false}, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-PIX-09 02 §2.5.6 求偏移带 sgn(cos θ)：不分离 N=4 的 x 轴 CH1→CH2 朝左下（cos θ < 0），四个偏移都按投影分量取号（Python 复算）") {
    const std::vector<Vec2> vecM = {Vec2{-50, -30}, Vec2{50, -30.4}, Vec2{-49.6, 30.2}, Vec2{50.3, 29.9}};   // 20261006 ZJH 对象
    const std::vector<Vec2> vecV = {Vec2{-42, -38}, Vec2{42, -38.5}, Vec2{-41.8, 22}, Vec2{42.2, 21.5}};     // 20261006 ZJH 虚拟对象
    std::vector<Vec2> vecOff;   // 20261006 ZJH 输出
    REQUIRE(calcVirtualObjectOffsets(vecM, vecV, AlignLayout{4, false}, &vecOff) == AlignStatus::Ok);
    REQUIRE(vecOff.size() == 4);
    const double arrX[4] = {10.992652731207075, -2.624135593465585, 10.92574988218756, -2.5536302833450115};   // 20261006 ZJH 期望 off_x
    const double arrY[4] = {-2.676113960780749, -11.078082523032002, -2.9509302790609224, -11.386350265821932};  // 20261006 ZJH 期望 off_y
    for (int i = 0; i < 4; ++i) {
        INFO("pos ", i);
        ALIGN_CHECK_NEAR(vecOff[static_cast<std::size_t>(i)].dX, arrX[i], 1e-12);
        ALIGN_CHECK_NEAR(vecOff[static_cast<std::size_t>(i)].dY, arrY[i], 1e-12);
    }
}

TEST_CASE("S-PIX-09 02 §2.5.6 回放：BV 样例 WS0 的两组偏移 → V = M + off_x·u + off_y·(−sin θ, cos θ)（Python 复算）；虚拟点角度 0、辅助点全 0") {
    CoordPos pos0 = vpt(kM0.dX, kM0.dY);   // 20261006 ZJH 对象 1（带角度与辅助点：回放后应清掉）
    pos0.dAngle = 1.7;
    pos0.arrAux[0] = Vec2{3.0, 4.0};
    const std::vector<CoordPos> vecObj = {pos0, vpt(kM1.dX, kM1.dY)};                          // 20261006 ZJH 对象两点
    const std::vector<Vec2> vecOff = {Vec2{8.473808, -8.310079}, Vec2{-8.201499, -8.317946}};   // 20261006 ZJH WS0 偏移
    std::vector<CoordPos> vecV;   // 20261006 ZJH 输出
    REQUIRE(replayVirtualObject(vecObj, vecOff, AlignLayout{2, false}, 0, &vecV) == AlignStatus::Ok);
    REQUIRE(vecV.size() == 2);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dX, -41.57953186205668, 1e-12);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dY, -7.2530660334313115, 1e-12);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dX, 41.835834738299674, 1e-12);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dY, -9.051972871794778, 1e-12);
    CHECK(vecV[0].dAngle == 0.0);              // 20261006 ZJH 角度 0
    CHECK(vecV[0].arrAux[0].dX == 0.0);        // 20261006 ZJH 辅助点 0
    CHECK(vecV[0].arrAux[0].dY == 0.0);
}

TEST_CASE("S-PIX-09 02 §2.5.6 往返：cos θ > 0 时求偏移再回放还原虚拟点（±1e-9）；产品整体刚体移动后用同一组偏移回放，虚拟点跟着刚体走") {
    std::vector<Vec2> vecOff;   // 20261006 ZJH 偏移
    REQUIRE(calcVirtualObjectOffsets({kM0, kM1}, {kV0, kV1}, AlignLayout{2, false}, &vecOff) == AlignStatus::Ok);
    std::vector<CoordPos> vecV;   // 20261006 ZJH 回放
    REQUIRE(replayVirtualObject({vpt(kM0.dX, kM0.dY), vpt(kM1.dX, kM1.dY)}, vecOff, AlignLayout{2, false}, 0, &vecV) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dX, kV0.dX, 1e-9);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dY, kV0.dY, 1e-9);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dX, kV1.dX, 1e-9);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dY, kV1.dY, 1e-9);
    // 20261006 ZJH 刚体移动：转 3.5° 再平移 (1.25, −0.75)
    const double dRot = 3.5;               // 20261006 ZJH 转角
    const Vec2 vShift{1.25, -0.75};        // 20261006 ZJH 平移
    const Vec2 vM0 = rigid(kM0, dRot, vShift), vM1 = rigid(kM1, dRot, vShift);   // 20261006 ZJH 移动后的实点
    REQUIRE(replayVirtualObject({vpt(vM0.dX, vM0.dY), vpt(vM1.dX, vM1.dY)}, vecOff, AlignLayout{2, false}, 0, &vecV) == AlignStatus::Ok);
    const Vec2 vExp0 = rigid(kV0, dRot, vShift), vExp1 = rigid(kV1, dRot, vShift);   // 20261006 ZJH 虚拟点的真值
    ALIGN_CHECK_NEAR(vecV[0].vPos.dX, vExp0.dX, 1e-9);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dY, vExp0.dY, 1e-9);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dX, vExp1.dX, 1e-9);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dY, vExp1.dY, 1e-9);
}

TEST_CASE("S-PIX-09 02 §2.5.6 照抄规格原文：Mark 连线朝左（cos θ < 0）时同一位姿求偏移再回放得镜像 2M − V；N=5 回放 x 轴 CH3→CH2 反向，同样镜像") {
    // 20261006 ZJH N=2：M0 在右、M1 在左（θ ≈ −179.43°）
    const Vec2 vA0{50.0, 0.5}, vA1{-50.0, -0.5}, vW0{41.0, -8.0}, vW1{-42.0, -8.5};   // 20261006 ZJH 实点与虚拟点
    std::vector<Vec2> vecOff;   // 20261006 ZJH 偏移
    REQUIRE(calcVirtualObjectOffsets({vA0, vA1}, {vW0, vW1}, AlignLayout{2, false}, &vecOff) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecOff[0].dX, -9.084545784065911, 1e-12);   // 20261006 ZJH Python 复算
    ALIGN_CHECK_NEAR(vecOff[0].dY, -8.409579531534876, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[1].dX, 7.919604029697526, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[1].dY, -8.079596030297473, 1e-12);
    std::vector<CoordPos> vecV;   // 20261006 ZJH 回放
    REQUIRE(replayVirtualObject({vpt(vA0.dX, vA0.dY), vpt(vA1.dX, vA1.dY)}, vecOff, AlignLayout{2, false}, 0, &vecV) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dX, 59.0, 1e-9);   // 20261006 ZJH 2·50 − 41
    ALIGN_CHECK_NEAR(vecV[0].vPos.dY, 9.0, 1e-9);    // 20261006 ZJH 2·0.5 − (−8)
    // 20261006 ZJH N=5：位置 3（CH2）的虚拟点
    const std::vector<Vec2> vec5 = {Vec2{-60, -20}, Vec2{60, -20.5}, Vec2{-60.2, 20}, Vec2{60.1, 19.6}, Vec2{0.3, 40.0}};   // 20261006 ZJH 对象
    std::vector<Vec2> vecV5 = vec5;   // 20261006 ZJH 虚拟对象：只改位置 3
    vecV5[2] = Vec2{-52.0, 12.0};
    REQUIRE(calcVirtualObjectOffsets(vec5, vecV5, AlignLayout{5, false}, &vecOff) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecOff[2].dX, 8.226554690956439, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[2].dY, -7.972690757623969, 1e-12);
    std::vector<CoordPos> vecObj5;   // 20261006 ZJH 回放输入
    for (const Vec2& p : vec5) vecObj5.push_back(vpt(p.dX, p.dY));
    REQUIRE(replayVirtualObject(vecObj5, vecOff, AlignLayout{5, false}, 0, &vecV) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecV[2].vPos.dX, -68.4, 1e-9);   // 20261006 ZJH 2·(−60.2) − (−52)
    ALIGN_CHECK_NEAR(vecV[2].vPos.dY, 28.0, 1e-9);    // 20261006 ZJH 2·20 − 12
}

TEST_CASE("S-PIX-09 02 §2.5.6 偏移表下标：不分离取 i + N·e，分离取 i（不按扩展号，照抄）；下标越界 InvalidArgument；分离 N=4 求偏移只算前半、后半 (0,0)") {
    // 20261006 ZJH 不分离 N=2、扩展号 1：取第 2、3 项
    const std::vector<Vec2> vecTab = {Vec2{1.0, 0.0}, Vec2{1.0, 0.0}, Vec2{0.0, 2.0}, Vec2{0.0, 3.0}};   // 20261006 ZJH 偏移表（两个扩展块）
    const std::vector<CoordPos> vecObj = {vpt(0.0, 0.0), vpt(10.0, 0.0)};                                // 20261006 ZJH θ = 0
    std::vector<CoordPos> vecV;   // 20261006 ZJH 输出
    REQUIRE(replayVirtualObject(vecObj, vecTab, AlignLayout{2, false}, 1, &vecV) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dY, 2.0, 1e-12);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dX, 10.0, 1e-12);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dY, 3.0, 1e-12);
    // 20261006 ZJH 扩展号 2：越界
    CHECK(replayVirtualObject(vecObj, vecTab, AlignLayout{2, false}, 2, &vecV) == AlignStatus::InvalidArgument);
    // 20261006 ZJH 分离 N=4、扩展号 1：仍取第 0、1 项
    REQUIRE(replayVirtualObject(vecObj, vecTab, AlignLayout{4, true}, 1, &vecV) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecV[0].vPos.dX, 1.0, 1e-12);
    ALIGN_CHECK_NEAR(vecV[1].vPos.dX, 11.0, 1e-12);
    // 20261006 ZJH 分离 N=4 求偏移：只算前半，后半 (0,0)；表长 N
    std::vector<Vec2> vecOff;   // 20261006 ZJH 输出
    REQUIRE(calcVirtualObjectOffsets({Vec2{0, 0}, Vec2{10, 0}, Vec2{5, 5}, Vec2{6, 6}}, {Vec2{1, 2}, Vec2{11, 3}, Vec2{9, 9}, Vec2{9, 9}},
                                     AlignLayout{4, true}, &vecOff) == AlignStatus::Ok);
    REQUIRE(vecOff.size() == 4);
    ALIGN_CHECK_NEAR(vecOff[0].dX, 1.0, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[0].dY, 2.0, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[1].dX, 1.0, 1e-12);
    ALIGN_CHECK_NEAR(vecOff[1].dY, 3.0, 1e-12);
    CHECK(vecOff[2].dX == 0.0);
    CHECK(vecOff[3].dY == 0.0);
}

TEST_CASE("S-PIX-09 02 §2.5.6 求偏移的 D 轴一致：差 ≤ 1e−6 照收、> 1e−6 拒；分离只看对象 / 虚拟轴位的前半（照抄 size()/2）；对象轴位为空拒") {
    const std::vector<Axis3> vecObj = {Axis3{0, 0, 1.0}, Axis3{5, 0, 1.0 + 1e-6}};   // 20261006 ZJH 对象两拍
    CHECK(virtualObjectAxesConsistent(vecObj, {Axis3{1, 1, 1.0}, Axis3{2, 2, 1.0 - 9e-7}}, false));
    CHECK_FALSE(virtualObjectAxesConsistent({Axis3{0, 0, 1.0}, Axis3{0, 0, 1.0 + 1.1e-6}}, {}, false));
    CHECK_FALSE(virtualObjectAxesConsistent(vecObj, {Axis3{0, 0, 1.0}, Axis3{0, 0, 1.0 + 2e-6}}, false));
    // 20261006 ZJH 分离 4 个轴位：只比前 2 个，后 2 个 D 再不同也照收
    CHECK(virtualObjectAxesConsistent({Axis3{0, 0, 2.0}, Axis3{0, 0, 2.0}, Axis3{0, 0, 9.0}, Axis3{0, 0, 9.0}},
                                      {Axis3{0, 0, 2.0}, Axis3{0, 0, 2.0}, Axis3{0, 0, 7.0}, Axis3{0, 0, 7.0}}, true));
    CHECK_FALSE(virtualObjectAxesConsistent({}, {}, false));
}

TEST_CASE("S-PIX-09 08 §4.4.2 手输偏移（NoVirtualSearch）：只收不分离 N=2、个数等于 N，原样交回") {
    std::vector<Vec2> vecOff;   // 20261006 ZJH 输出
    REQUIRE(manualVirtualObjectOffsets({Vec2{1.5, -2.5}, Vec2{-3.0, 4.0}}, AlignLayout{2, false}, &vecOff) == AlignStatus::Ok);
    REQUIRE(vecOff.size() == 2);
    CHECK(vecOff[0].dX == 1.5);
    CHECK(vecOff[1].dY == 4.0);
    CHECK(manualVirtualObjectOffsets({Vec2{}, Vec2{}}, AlignLayout{4, true}, &vecOff) == AlignStatus::NotSupported);
    CHECK(manualVirtualObjectOffsets({Vec2{}, Vec2{}, Vec2{}}, AlignLayout{3, false}, &vecOff) == AlignStatus::NotSupported);
    CHECK(manualVirtualObjectOffsets({Vec2{}}, AlignLayout{2, false}, &vecOff) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-PIX-09 03 §1.7 02 §2.3.12 位置虚拟的表：实拍子集（对象 0→{0,1}、1→{2,3}、2→{0,2}、3→{1,3}，目标 +4）、轴位下标（0/2/0/1、4/6/4/5）、"
          "标定后的虚拟位置拷贝（0→2 1→3 / 2→0 3→1 / 0→1 2→3 / 1→0 3→2，加 N·e；模式非法 −2）") {
    std::array<int, 2> arr{};   // 20261006 ZJH 输出
    const int arrObj[4][2] = {{0, 1}, {2, 3}, {0, 2}, {1, 3}};   // 20261006 ZJH 对象子集
    for (int m = 0; m < 4; ++m) {
        INFO("mode ", m);
        REQUIRE(positionVirtualRealPair(false, m, &arr));
        CHECK(arr[0] == arrObj[m][0]);
        CHECK(arr[1] == arrObj[m][1]);
        REQUIRE(positionVirtualRealPair(true, m, &arr));
        CHECK(arr[0] == arrObj[m][0] + 4);
        CHECK(arr[1] == arrObj[m][1] + 4);
    }
    CHECK_FALSE(positionVirtualRealPair(false, 4, &arr));
    CHECK_FALSE(positionVirtualRealPair(true, -1, &arr));
    // 20261006 ZJH 轴位下标
    CHECK(positionVirtualAxisIndex(false, 0) == 0);
    CHECK(positionVirtualAxisIndex(false, 1) == 2);
    CHECK(positionVirtualAxisIndex(false, 2) == 0);
    CHECK(positionVirtualAxisIndex(false, 3) == 1);
    CHECK(positionVirtualAxisIndex(true, 0) == 4);
    CHECK(positionVirtualAxisIndex(true, 1) == 6);
    CHECK(positionVirtualAxisIndex(true, 2) == 4);
    CHECK(positionVirtualAxisIndex(true, 3) == 5);
    CHECK(positionVirtualAxisIndex(false, 7) == -1);
    // 20261006 ZJH 标定拷贝：N = 8，扩展号 1 的槽 8..15
    CHECK(positionVirtualCalibCopyDest(0, 0, 8) == 2);
    CHECK(positionVirtualCalibCopyDest(0, 1, 8) == 3);
    CHECK(positionVirtualCalibCopyDest(0, 2, 8) == -1);
    CHECK(positionVirtualCalibCopyDest(0, 4, 8) == -1);   // 20261006 ZJH 目标位置不拷
    CHECK(positionVirtualCalibCopyDest(1, 2, 8) == 0);
    CHECK(positionVirtualCalibCopyDest(1, 3, 8) == 1);
    CHECK(positionVirtualCalibCopyDest(2, 0, 8) == 1);
    CHECK(positionVirtualCalibCopyDest(2, 2, 8) == 3);
    CHECK(positionVirtualCalibCopyDest(3, 1, 8) == 0);
    CHECK(positionVirtualCalibCopyDest(3, 3, 8) == 2);
    CHECK(positionVirtualCalibCopyDest(0, 9, 8) == 11);   // 20261006 ZJH 扩展号 1：r=1 → 3 + 8
    CHECK(positionVirtualCalibCopyDest(5, 0, 8) == -2);   // 20261006 ZJH 模式非法
}

TEST_CASE("S-PIX-09 02 §2.5.5 一侧补角点（CoordPos 版）：只改补出两点的主点，角度与辅助点原样；模式 / 尺寸非法一个点都不改") {
    std::vector<CoordPos> vecSide = {vpt(0.0, 0.0), vpt(100.0, 0.0), vpt(-7.0, -7.0), vpt(-8.0, -8.0)};   // 20261006 ZJH 模式 0：拍 q0 q1
    vecSide[2].dAngle = 2.5;                 // 20261006 ZJH 补出点原有的角度（BV 保留旧角度）
    vecSide[2].arrAux[1] = Vec2{9.0, 9.0};   // 20261006 ZJH 补出点原有的辅助点（保留）
    REQUIRE(completeVirtualCornersSide(0, 40.0, 50.0, &vecSide) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecSide[2].vPos.dX, 0.0, 1e-12);     // 20261006 ZJH q2 = q0 + W·(0, 1)
    ALIGN_CHECK_NEAR(vecSide[2].vPos.dY, 50.0, 1e-12);
    ALIGN_CHECK_NEAR(vecSide[3].vPos.dX, 100.0, 1e-12);   // 20261006 ZJH q3 = q1 + W·(0, 1)
    ALIGN_CHECK_NEAR(vecSide[3].vPos.dY, 50.0, 1e-12);
    CHECK(vecSide[2].dAngle == 2.5);
    CHECK(vecSide[2].arrAux[1].dX == 9.0);
    CHECK(vecSide[0].vPos.dX == 0.0);   // 20261006 ZJH 实拍点不动
    // 20261006 ZJH 模式 3：拍 q1 q3（右边，L 是 y 边长）→ 补 q0 q2
    std::vector<CoordPos> vecSide3 = {vpt(-1, -1), vpt(100.0, 0.0), vpt(-1, -1), vpt(100.0, 50.0)};
    REQUIRE(completeVirtualCornersSide(3, 100.0, 50.0, &vecSide3) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecSide3[0].vPos.dX, 0.0, 1e-9);
    ALIGN_CHECK_NEAR(vecSide3[0].vPos.dY, 0.0, 1e-9);
    ALIGN_CHECK_NEAR(vecSide3[2].vPos.dX, 0.0, 1e-9);
    ALIGN_CHECK_NEAR(vecSide3[2].vPos.dY, 50.0, 1e-9);
    // 20261006 ZJH 非法：尺寸 0、模式 4、点数不够
    std::vector<CoordPos> vecKeep = {vpt(0, 0), vpt(1, 0), vpt(5, 5), vpt(6, 6)};
    CHECK(completeVirtualCornersSide(0, 40.0, 0.0, &vecKeep) == AlignStatus::InvalidArgument);
    CHECK(completeVirtualCornersSide(4, 40.0, 50.0, &vecKeep) == AlignStatus::InvalidArgument);
    CHECK(vecKeep[2].vPos.dX == 5.0);
    std::vector<CoordPos> vecShort = {vpt(0, 0)};
    CHECK(completeVirtualCornersSide(0, 40.0, 50.0, &vecShort) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-PIX-06 02 §2.5.3 Case3 目标轴修正（BAT:36021-36114）：对象虚拟按模式取对象轴位（0/2/0/1），不虚拟取 [i mod N/2]、不看随平台；"
          "目标轴位由调用方给；平台规则、手动标定清零与目标固定补偿同 Case2") {
    const std::vector<Axis3> vecObjAxis = {Axis3{1, 10, 0}, Axis3{2, 20, 0}, Axis3{3, 30, 0}, Axis3{4, 40, 0}, Axis3{}, Axis3{}, Axis3{}, Axis3{}};   // 20261006 ZJH 对象轴位
    const AxisSign sign{1, -1, -1};   // 20261006 ZJH s
    const Axis3 axisTar{0.5, 1.5, 0};  // 20261006 ZJH 目标轴位（调用方选好的）
    TargetAxisRule rule;              // 20261006 ZJH 规则
    rule.eCase = AlignCase::SeparateVirtual;
    rule.eTargetMove = TargetMoveType::NoMove;
    Vec2 vDelta;                      // 20261006 ZJH 修正量
    // 20261006 ZJH 对象模式 1 → A_obj = [2] = (3, 30)：Δ = s⊙((3, 30) − (0.5, 1.5)) = (2.5, −28.5)
    rule.nObjectVirtualMode = 1;
    REQUIRE(targetAxisCorrection(vecObjAxis, axisTar, 5, 8, sign, rule, &vDelta) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vDelta.dX, 2.5, 1e-12);
    ALIGN_CHECK_NEAR(vDelta.dY, -28.5, 1e-12);
    // 20261006 ZJH 对象模式 3 → [1]
    rule.nObjectVirtualMode = 3;
    REQUIRE(targetAxisCorrection(vecObjAxis, axisTar, 6, 8, sign, rule, &vDelta) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vDelta.dX, 1.5, 1e-12);
    ALIGN_CHECK_NEAR(vDelta.dY, -18.5, 1e-12);
    // 20261006 ZJH 对象不虚拟：[i mod 4]（i = 7 → [3]），随平台与否都一样
    rule.nObjectVirtualMode = -1;
    REQUIRE(targetAxisCorrection(vecObjAxis, axisTar, 7, 8, sign, rule, &vDelta) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vDelta.dX, 3.5, 1e-12);
    ALIGN_CHECK_NEAR(vDelta.dY, -38.5, 1e-12);
    rule.eTargetMove = TargetMoveType::MoveByPlatform;
    REQUIRE(targetAxisCorrection(vecObjAxis, axisTar, 7, 8, sign, rule, &vDelta) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vDelta.dX, 3.5, 1e-12);
    // 20261006 ZJH 手动标定：清零
    rule.bManualCalibMode = true;
    REQUIRE(targetAxisCorrection(vecObjAxis, axisTar, 7, 8, sign, rule, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == 0.0);
    CHECK(vDelta.dY == 0.0);
    // 20261006 ZJH 目标固定补偿：清零之后再扣 s⊙(Q_obj,0 − Q_tar,N/2) = s⊙((1,1) − (0,0)) = (1, −1) → Δ = (−1, 1)
    rule.bEnableTargetFixOffset = true;
    rule.axisObjCalib0 = Axis3{1, 1, 0};
    REQUIRE(targetAxisCorrection(vecObjAxis, axisTar, 7, 8, sign, rule, &vDelta) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vDelta.dX, -1.0, 1e-12);
    ALIGN_CHECK_NEAR(vDelta.dY, 1.0, 1e-12);
    // 20261006 ZJH XY 平台：0（同 Case2）
    TargetAxisRule ruleXy;   // 20261006 ZJH 新规则
    ruleXy.eCase = AlignCase::SeparateVirtual;
    ruleXy.eType = PlatformType::XY;
    ruleXy.nObjectVirtualMode = 0;
    REQUIRE(targetAxisCorrection(vecObjAxis, axisTar, 4, 8, sign, ruleXy, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == 0.0);
    // 20261006 ZJH objectAxisIndexForTarget：Case3 取 i mod N/2
    CHECK(objectAxisIndexForTarget(AlignCase::SeparateVirtual, TargetMoveType::NoMove, 6, 8, 8) == 2);
}
