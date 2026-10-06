// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 3 条）：P 参数解码。
// 期望值抄 03 章 §1.3 / §1.4 / §1.5、05 章 §5.2 / §5.3 与 10 章 S-REG-05…07 的用例，用例名以规格编号开头
#include <doctest/doctest.h>
#include "BvParamDecode.h"
#include <string>
#include <vector>

using namespace quartz::align;

namespace {

// 20261005 ZJH 展开位置码，失败时返回带错误码的空集合（便于一行断言）
std::vector<int> positions(BvCmd eCmd, int nP1, BvPositionOptions opts = BvPositionOptions(), BvPositionError* pErr = nullptr,
                           int* pDistance = nullptr) {
    BvPositionSet set;                                                    // 20261005 ZJH 结果
    const BvPositionError e = bvDecodePositionCode(eCmd, nP1, opts, &set);   // 20261005 ZJH 展开
    if (pErr != nullptr) *pErr = e;                                       // 20261005 ZJH 回报错误
    if (pDistance != nullptr) *pDistance = set.nDistanceIndex;            // 20261005 ZJH 回报距离索引
    return set.vecPos;
}

// 20261005 ZJH N 个位置的选项
BvPositionOptions withN(int nN) {
    BvPositionOptions o;   // 20261005 ZJH 缺省
    o.nPositionNum = nN;   // 20261005 ZJH 位置数
    return o;
}

}  // namespace

TEST_CASE("S-REG-05 从 1 起编号：P−1 往下游传，P=0 原样得 −1（绝不改成 0），05-AC-10") {
    CHECK(bvParamIndex(1) == 0);
    CHECK(bvParamIndex(5) == 4);
    CHECK(bvParamIndex(0) == -1);   // 20261005 ZJH PLC 填 0 → −1（下游当「不使用 / 缺省」）
    CHECK(bvParamIndex(-3) == -4);
    // 20261005 ZJH P1 范围指令的 Index 槽
    CHECK(bvParamKind(BvCmd::FCLB, 2) == BvParamKind::Index);   // 20261005 ZJH 标定号
    CHECK(bvParamKind(BvCmd::FACO, 1) == BvParamKind::Index);   // 20261005 ZJH 补偿号
    CHECK(bvParamKind(BvCmd::FSPC, 1) == BvParamKind::Index);   // 20261005 ZJH 产品号
    CHECK(bvParamKind(BvCmd::FGOF, 1) == BvParamKind::Index);   // 20261005 ZJH 补偿号（−1 回基础补偿）
    CHECK(bvParamKind(BvCmd::FCCI, 1) == BvParamKind::Index);
    CHECK(bvParamKind(BvCmd::FCCI, 2) == BvParamKind::Index);
    CHECK(bvParamKind(BvCmd::FTGT, 3) == BvParamKind::Index);   // 20261005 ZJH 扩展号
    CHECK(bvParamKind(BvCmd::FTGT, 1) == BvParamKind::PositionCode);
    CHECK(bvParamKind(BvCmd::FTGC, 2) == BvParamKind::CandidateStart);
    CHECK(bvParamKind(BvCmd::FTGT, 4) == BvParamKind::AlignAfterSearch);
    CHECK(bvParamKind(BvCmd::FTGC, 5) == BvParamKind::AlignAfterSearch);
    CHECK(bvParamKind(BvCmd::FOBJ, 4) == BvParamKind::AlignAfterSearch);
    CHECK(bvParamKind(BvCmd::FOBC, 5) == BvParamKind::AlignAfterSearch);
    CHECK(bvParamKind(BvCmd::FOBJ, 2) == BvParamKind::Unused);   // 20261005 ZJH 「检测」已无作用
    CHECK(bvParamKind(BvCmd::FRST, 1) == BvParamKind::Unused);
    CHECK(bvParamKind(BvCmd::FACO, 0) == BvParamKind::Unused);   // 20261005 ZJH 槽号越界
    CHECK(bvParamKind(BvCmd::FACO, 6) == BvParamKind::Unused);
}

TEST_CASE("S-REG-05 不减 1 的例外：FCLB/FCBS P1、FCPR P2、FCPI P1、FWLD/FWDR/FINS/FSPE P1、FDRP/FDRS 角度号、FALC/FMCO 数量、FVAS/FVPC、FCHK P1") {
    struct Slot { BvCmd eCmd; int nSlot; };   // 20261005 ZJH 一个槽
    const std::vector<Slot> vecRaw = {
        {BvCmd::FCLB, 1}, {BvCmd::FCBS, 1}, {BvCmd::FCPR, 2}, {BvCmd::FCPI, 1}, {BvCmd::FWLD, 1},
        {BvCmd::FWDR, 1}, {BvCmd::FINS, 1}, {BvCmd::FSPE, 1}, {BvCmd::FDRP, 1}, {BvCmd::FDRS, 3},
        {BvCmd::FALC, 1}, {BvCmd::FMCO, 1}, {BvCmd::FVAS, 1}, {BvCmd::FVPC, 1}, {BvCmd::FVPC, 2},
        {BvCmd::FCHK, 1},
    };
    for (const Slot& s : vecRaw) {
        INFO((std::string(bvCommandName(s.eCmd)) + " P" + std::to_string(s.nSlot)));
        CHECK(bvParamKind(s.eCmd, s.nSlot) == BvParamKind::Raw);
    }
}

TEST_CASE("S-REG-05 钳位例外：多目标号越出 [0,8)→0、扩展号越界→0、FVPC 模式越界→0、FGLU P2≤0→1 且 P3∉1..5→3、FMCO P1<1 取绝对值") {
    CHECK(bvClampMultiTarget(0) == 0);
    CHECK(bvClampMultiTarget(7) == 7);
    CHECK(bvClampMultiTarget(8) == 0);
    CHECK(bvClampMultiTarget(-1) == 0);    // 20261005 ZJH PLC 填 0 → −1 → 钳 0（这是多目标号唯一被钳的地方）
    CHECK(bvClampExtension(3, 3) == 3);    // 20261005 ZJH [0, MaxNum] 闭区间
    CHECK(bvClampExtension(4, 3) == 0);
    CHECK(bvClampExtension(-1, 3) == 0);
    CHECK(bvClampFvpcMode(4) == 4);
    CHECK(bvClampFvpcMode(5) == 0);
    CHECK(bvClampFvpcMode(-1) == 0);
    CHECK(bvFgluP2(0) == 1);
    CHECK(bvFgluP2(-2) == 1);
    CHECK(bvFgluP2(2) == 2);
    CHECK(bvFgluP3(0) == 3);
    CHECK(bvFgluP3(6) == 3);
    CHECK(bvFgluP3(5) == 5);
    CHECK(bvFgluP3(1) == 1);
    CHECK(bvFmcoCount(-4) == 4);
    CHECK(bvFmcoCount(0) == 0);            // 20261005 ZJH 0 组（BV 回「成功、0 组」，X-51 照抄）
    CHECK(bvFmcoCount(3) == 3);
}

TEST_CASE("S-REG-06 位置码表：FTGT P1=12 拍后半；P1=259 → 掩码 3 → {0,1}；P1=260 → {2}；FGTP P1=1 参数错误（03-AC-11）") {
    BvPositionError e = BvPositionError::Ok;
    CHECK(positions(BvCmd::FTGT, 12, withN(4)) == std::vector<int>{2, 3});   // 20261005 ZJH 码 11：目标族后半
    CHECK(positions(BvCmd::FTGT, 12, withN(2)) == std::vector<int>{1});
    CHECK(positions(BvCmd::FTGT, 259, withN(4)) == std::vector<int>{0, 1});  // 20261005 ZJH m = 3
    CHECK(positions(BvCmd::FTGT, 260, withN(4)) == std::vector<int>{2});     // 20261005 ZJH m = 4
    CHECK(positions(BvCmd::FGTP, 1, withN(4), &e).empty());                  // 20261005 ZJH FGTP 不支持单个位置
    CHECK(e == BvPositionError::NotSupported);
}

TEST_CASE("S-REG-06 位置码表逐码：0–3 单个、4 全部、9/10 → 2/3、11 按族、12 后半、14–17 → 4–7、19/20 四分之一、21/22、≥256 掩码、其它报错") {
    BvPositionError e = BvPositionError::Ok;
    int nDist = -1;
    // 20261005 ZJH 0–3：单个位置 {码}，不核 < N
    CHECK(positions(BvCmd::FOBJ, 1) == std::vector<int>{0});
    CHECK(positions(BvCmd::FCNT, 4) == std::vector<int>{3});
    CHECK(positions(BvCmd::FINS, 2) == std::vector<int>{1});
    // 20261005 ZJH 4：全部
    CHECK(positions(BvCmd::FOBC, 5, withN(4)) == std::vector<int>{0, 1, 2, 3});
    CHECK(positions(BvCmd::FGTP, 5, withN(2)) == std::vector<int>{0, 1});
    CHECK(positions(BvCmd::FINS, 5, withN(2), &e).empty());   // 20261005 ZJH FINS 不支持 4
    CHECK(e == BvPositionError::NotSupported);
    // 20261005 ZJH 9 / 10：只有 FTGT、FTGC
    CHECK(positions(BvCmd::FTGC, 10) == std::vector<int>{2});
    CHECK(positions(BvCmd::FTGT, 11) == std::vector<int>{3});
    CHECK(positions(BvCmd::FOBJ, 10, BvPositionOptions(), &e).empty());
    CHECK(e == BvPositionError::NotSupported);
    // 20261005 ZJH 11：对象族前半；FCNT / FCHB / FCHC 前半；FTGC 点胶平台前半
    CHECK(positions(BvCmd::FOBJ, 12, withN(4)) == std::vector<int>{0, 1});
    CHECK(positions(BvCmd::FCNT, 12, withN(4)) == std::vector<int>{0, 1});
    CHECK(positions(BvCmd::FCNO, 12, withN(4)) == std::vector<int>{2, 3});   // 20261005 ZJH FCNO 属目标族
    BvPositionOptions oDisp = withN(4);
    oDisp.bDispensingPlatform = true;
    CHECK(positions(BvCmd::FTGC, 12, oDisp) == std::vector<int>{0, 1});
    CHECK(positions(BvCmd::FTGT, 12, oDisp) == std::vector<int>{2, 3});      // 20261005 ZJH 只有 FTGC 受点胶影响
    // 20261005 ZJH 11 + 2VS4 虚拟模式：目标 0→{4,5}…3→{5,7}；对象 0→{0,1}…3→{1,3}；非法值 BadVirtualMode
    BvPositionOptions oVirt = withN(8);
    oVirt.nTargetVirtualMode = 2;
    oVirt.nObjectVirtualMode = 3;
    CHECK(positions(BvCmd::FTGT, 12, oVirt) == std::vector<int>{4, 6});
    CHECK(positions(BvCmd::FOBC, 12, oVirt) == std::vector<int>{1, 3});
    oVirt.nObjectVirtualMode = 4;
    CHECK(positions(BvCmd::FOBJ, 12, oVirt, &e).empty());
    CHECK(e == BvPositionError::BadVirtualMode);   // 20261005 ZJH BV return FALSE、不回复
    // 20261005 ZJH 12：只有 FCHB 后半
    CHECK(positions(BvCmd::FCHB, 13, withN(4)) == std::vector<int>{2, 3});
    CHECK(positions(BvCmd::FCHC, 13, withN(4), &e).empty());
    // 20261005 ZJH 14–17 → 4–7
    CHECK(positions(BvCmd::FTGT, 15, withN(8)) == std::vector<int>{4});
    CHECK(positions(BvCmd::FGTW, 18, withN(8)) == std::vector<int>{7});
    CHECK(positions(BvCmd::FOBJ, 15, withN(8), &e).empty());
    // 20261005 ZJH 19：目标 {N/2 … N/2+N/4−1} 置距离 19；FOBJ 前四分之一置 19、FOBC 不置
    CHECK(positions(BvCmd::FTGT, 20, withN(8), nullptr, &nDist) == std::vector<int>{4, 5});
    CHECK(nDist == 19);
    CHECK(positions(BvCmd::FOBJ, 20, withN(8), nullptr, &nDist) == std::vector<int>{0, 1});
    CHECK(nDist == 19);
    CHECK(positions(BvCmd::FOBC, 20, withN(8), nullptr, &nDist) == std::vector<int>{0, 1});
    CHECK(nDist == 0);
    CHECK(positions(BvCmd::FTGT, 20, withN(2)).empty());   // 20261005 ZJH N=2 时 N/4=0：空集合（照 BV 的 for 循环）
    // 20261006 ZJH P2-2b 评审 m7（R-093）：FTGC 码 19 同样取位置，但 BV 执行体只把距离索引清 0、从不置 19 / 20（VA:16030、16203-16224）
    CHECK(positions(BvCmd::FTGC, 20, withN(8), nullptr, &nDist) == std::vector<int>{4, 5});
    CHECK(nDist == 0);
    // 20261005 ZJH 20：目标 {N/2+N/4 … N−1}、对象 {N/4 …}
    CHECK(positions(BvCmd::FTGT, 21, withN(8), nullptr, &nDist) == std::vector<int>{6, 7});
    CHECK(nDist == 20);
    CHECK(positions(BvCmd::FTGC, 21, withN(8), nullptr, &nDist) == std::vector<int>{6, 7});
    CHECK(nDist == 0);                                      // 20261006 ZJH P2-2b 评审 m7：FTGC 不置（原期望 20）
    CHECK(positions(BvCmd::FOBJ, 21, withN(8), nullptr, &nDist) == std::vector<int>{2, 3});
    CHECK(nDist == 20);
    // 20261005 ZJH FSPE 码 19：类型 0 后半、1 前半
    BvPositionOptions oSpe = withN(4);
    CHECK(positions(BvCmd::FSPE, 20, oSpe) == std::vector<int>{2, 3});
    oSpe.nFspeType = 1;
    CHECK(positions(BvCmd::FSPE, 20, oSpe) == std::vector<int>{0, 1});
    // 20261005 ZJH 21 / 22：FTGC 目标 {4,6} / {5,7}，FOBC 对象 {0,2} / {1,3}
    CHECK(positions(BvCmd::FTGC, 22) == std::vector<int>{4, 6});
    CHECK(positions(BvCmd::FTGC, 23) == std::vector<int>{5, 7});
    CHECK(positions(BvCmd::FOBC, 22) == std::vector<int>{0, 2});
    CHECK(positions(BvCmd::FOBC, 23) == std::vector<int>{1, 3});
    CHECK(positions(BvCmd::FTGT, 22, BvPositionOptions(), &e).empty());
    CHECK(e == BvPositionError::NotSupported);
    // 20261005 ZJH ≥256：掩码只取 < N 的位
    CHECK(positions(BvCmd::FCNO, 256 + 15, withN(2)) == std::vector<int>{0, 1});   // 20261005 ZJH m = 15，N=2 只有 0、1
    CHECK(positions(BvCmd::FCBP, 257, withN(4)) == std::vector<int>{0});
    CHECK(positions(BvCmd::FGTW, 257, withN(4), &e).empty());   // 20261005 ZJH FGTW 不支持掩码
    // 20261005 ZJH 其它码：5..8、13（非 FCHB）、18、23+、P1=0（码 −1）一律参数错误
    for (int nP1 : {0, 6, 7, 8, 9, 19, 24, 100, 255}) {
        INFO(("P1 = " + std::to_string(nP1)));
        positions(BvCmd::FTGT, nP1, withN(4), &e);
        CHECK(e == BvPositionError::NotSupported);
    }
}

TEST_CASE("S-REG-07 拍完即对位码：v=5 → 补偿号 4、绝对；v=105 → 补偿号 4、相对；v=0 / 100 / 负数 → 只回 R（05-AC-11）") {
    BvAlignAfterSearch r = bvDecodeAlignAfterSearch(5, true);
    CHECK(r.eType == BvAlignAfterSearchType::Absolute);
    CHECK(r.nOffsetIndex == 4);
    r = bvDecodeAlignAfterSearch(105, true);
    CHECK(r.eType == BvAlignAfterSearchType::Relative);
    CHECK(r.nOffsetIndex == 4);
    r = bvDecodeAlignAfterSearch(1, true);          // 20261005 ZJH G2 的 P5=1：绝对、补偿号 0
    CHECK(r.eType == BvAlignAfterSearchType::Absolute);
    CHECK(r.nOffsetIndex == 0);
    r = bvDecodeAlignAfterSearch(99, true);
    CHECK(r.eType == BvAlignAfterSearchType::Absolute);
    CHECK(r.nOffsetIndex == 98);
    r = bvDecodeAlignAfterSearch(101, true);
    CHECK(r.eType == BvAlignAfterSearchType::Relative);
    CHECK(r.nOffsetIndex == 0);
    for (int v : {0, 100, -1, -105}) {
        INFO(("v = " + std::to_string(v)));
        r = bvDecodeAlignAfterSearch(v, true);
        CHECK(r.eType == BvAlignAfterSearchType::None);
        CHECK(r.nOffsetIndex == -1);
    }
    // 20261005 ZJH 选项 EnableAlignAfterSearch 关：一律不对位
    r = bvDecodeAlignAfterSearch(5, false);
    CHECK(r.eType == BvAlignAfterSearchType::None);
}

TEST_CASE("S-REG-05 起始候补规则 S：P−1 ∈ [0,5) 取本身；PLC 发 10 用上次成功模板；其它取 0（03 §1.5）") {
    CHECK(bvDecodeCandidateStart(1).nIndex == 0);
    CHECK(bvDecodeCandidateStart(5).nIndex == 4);
    CHECK_FALSE(bvDecodeCandidateStart(5).bUseLastSuccess);
    CHECK(bvDecodeCandidateStart(10).bUseLastSuccess);
    CHECK(bvDecodeCandidateStart(0).nIndex == 0);     // 20261005 ZJH P−1 = −1 → 0
    CHECK(bvDecodeCandidateStart(6).nIndex == 0);     // 20261005 ZJH 5 越界 → 0
    CHECK_FALSE(bvDecodeCandidateStart(6).bUseLastSuccess);
    CHECK(bvDecodeCandidateStart(11).nIndex == 0);
}

TEST_CASE("S-REG-05 对位族复用字段（03 §1.3.5）：FACO / FAAL / FAAC 的 P2/P3/P4 随多目标、多扩展与 AlignExProduct 切换") {
    BvAlignFamilyParams p;
    BvAlignFamilyOptions o;   // 20261005 ZJH 缺省：全关
    // 20261005 ZJH FACO 全关：P2→下料、P3→目标固定
    REQUIRE(bvDecodeAlignFamily(BvCmd::FACO, {3, 2, 4, 0, 0}, o, &p));
    CHECK(p.nOffsetIndex == 2);
    CHECK(p.nBenchOffsetIndex == 1);
    CHECK(p.nTarFixOffsetIndex == 3);
    CHECK(p.nExProductIndex == 0);
    CHECK(p.nMultiTargetIndex == 0);
    // 20261005 ZJH PLC 全填 0：补偿号 −1（只用基础补偿）、下料 −1、目标固定 −1（下游拒收、粘滞，执行体的事）
    REQUIRE(bvDecodeAlignFamily(BvCmd::FALG, {0, 0, 0, 0, 0}, o, &p));
    CHECK(p.nOffsetIndex == -1);
    CHECK(p.nBenchOffsetIndex == -1);
    CHECK(p.nTarFixOffsetIndex == -1);
    // 20261005 ZJH 多目标开：P2→多目标号（钳 [0,8)），下料留缺省 0
    o.bMultiTarget = true;
    REQUIRE(bvDecodeAlignFamily(BvCmd::FACO, {1, 3, 1, 0, 0}, o, &p));
    CHECK(p.nMultiTargetIndex == 2);
    CHECK(p.nBenchOffsetIndex == 0);
    REQUIRE(bvDecodeAlignFamily(BvCmd::FACO, {1, 9, 1, 0, 0}, o, &p));
    CHECK(p.nMultiTargetIndex == 0);   // 20261005 ZJH 8 越界 → 0
    // 20261005 ZJH 多目标关时沿用上一次的多目标号（BV 成员不被改写），但仍钳位
    o.bMultiTarget = false;
    o.nPrevMultiTargetIndex = 5;
    REQUIRE(bvDecodeAlignFamily(BvCmd::FACO, {1, 3, 1, 0, 0}, o, &p));
    CHECK(p.nMultiTargetIndex == 5);
    // 20261005 ZJH 多扩展开：FACO 直接取扩展号；FAAL 还要 AlignExProduct，否则扩展号与目标固定都留 0
    o = BvAlignFamilyOptions();
    o.bMultiCalibExtension = true;
    REQUIRE(bvDecodeAlignFamily(BvCmd::FACO, {1, 1, 3, 0, 0}, o, &p));
    CHECK(p.nExProductIndex == 2);
    CHECK(p.nTarFixOffsetIndex == 0);
    REQUIRE(bvDecodeAlignFamily(BvCmd::FAAL, {1, 1, 3, 0, 0}, o, &p));
    CHECK(p.nExProductIndex == 0);
    CHECK(p.nTarFixOffsetIndex == 0);
    o.bAlignExProduct = true;
    REQUIRE(bvDecodeAlignFamily(BvCmd::FAAL, {1, 1, 3, 0, 0}, o, &p));
    CHECK(p.nExProductIndex == 2);
    // 20261005 ZJH FAAC：P2 起始候补，P3 下料（缺省 −1），P4 扩展 / 目标固定
    o = BvAlignFamilyOptions();
    REQUIRE(bvDecodeAlignFamily(BvCmd::FAAC, {2, 3, 4, 5, 0}, o, &p));
    CHECK(p.nOffsetIndex == 1);
    CHECK(p.nStartCandidate == 2);
    CHECK(p.nBenchOffsetIndex == 3);
    CHECK(p.nTarFixOffsetIndex == 4);
    CHECK(p.bBenchAndTarFixUsed);
    o.bMultiTarget = true;
    REQUIRE(bvDecodeAlignFamily(BvCmd::FAAC, {2, 3, 4, 5, 0}, o, &p));
    CHECK(p.nBenchOffsetIndex == -1);   // 20261005 ZJH 多目标开：下料留缺省 −1
    CHECK(p.nMultiTargetIndex == 3);
    // 20261005 ZJH FXYA：下料与目标固定被丢弃
    REQUIRE(bvDecodeAlignFamily(BvCmd::FXYA, {2, 3, 4, 5, 0}, o, &p));
    CHECK_FALSE(p.bBenchAndTarFixUsed);
    // 20261005 ZJH 不是对位族
    CHECK_FALSE(bvDecodeAlignFamily(BvCmd::FTGT, {1, 1, 1, 1, 1}, o, &p));
}
