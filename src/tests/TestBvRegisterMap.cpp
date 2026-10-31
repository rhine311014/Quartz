// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 1、2 条）：寄存器地图与指令码表。
// 期望值逐条抄自 05 章 §3.1 / §3.2 / §3.3 / §3.4 与 §4.1–§4.3 的表（不从被测表反推），用例名以规格编号开头
#include <doctest/doctest.h>
#include "BvCommandTable.h"
#include "BvRegisterMap.h"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace quartz::align;

namespace {

// 20261005 ZJH 某模式下全部寄存器的 {偏移 → 字宽}（偏移相对 B）
std::map<int, int> offsetsOf(BvRegMode eMode) {
    std::map<int, int> mapOut;   // 20261005 ZJH 结果
    // 20261005 ZJH 遍历全部寄存器，收该模式下存在的
    for (BvReg eReg : bvAllRegs()) {
        BvRegSpec spec;   // 20261005 ZJH 规格
        if (bvRegSpec(eReg, eMode, &spec)) {
            mapOut[spec.nOffset] = spec.nWords;   // 20261005 ZJH 记偏移与宽度
        }
    }
    return mapOut;
}

}  // namespace

TEST_CASE("S-REG-01 双字模式地址集合严格等于 05 §3.1（每项 2 个字，含 B+100），05-AC-05") {
    // 20261005 ZJH 05 §3.1 两张表的全部偏移：PLC 写 0..36（步长 2）、视觉写 48..86（步长 2）、B+100
    std::map<int, int> mapExpect;
    for (int n = 0; n <= 36; n += 2) mapExpect[n] = 2;   // 20261005 ZJH 触发、码、P1..P5、当前 / 备用 / 第二组轴位
    for (int n = 48; n <= 86; n += 2) mapExpect[n] = 2;  // 20261005 ZJH 状态、视觉触发、回显、P1..P5、移动 / 备份 / 第二组
    mapExpect[100] = 2;                                  // 20261005 ZJH VISION_PLATFORM_TEMP_POS
    CHECK(offsetsOf(BvRegMode::DoubleWord) == mapExpect);
    // 20261005 ZJH 几个关键地址点名核（B=100：现场 WS0）
    const BvRegisterMap m(100, BvRegMode::DoubleWord, false);
    CHECK(m.addr(BvReg::PlcCmdTrigger) == 100);
    CHECK(m.addr(BvReg::PlcCmdData) == 102);
    CHECK(m.addr(BvReg::PlcCmdP5) == 112);
    CHECK(m.addr(BvReg::CurPosX) == 114);          // 20261005 ZJH G1 #5 读 DM114
    CHECK(m.addr(BvReg::CurPosXBackup) == 122);
    CHECK(m.addr(BvReg::VisionStatus) == 148);
    CHECK(m.addr(BvReg::VisionCmdTrigger) == 150);  // 20261005 ZJH G1 #9 写 DM150
    CHECK(m.addr(BvReg::VisionCmdData) == 152);    // 20261005 ZJH G1 #8 写 DM152
    CHECK(m.addr(BvReg::VisionP1) == 154);         // 20261005 ZJH 结果码 R
    CHECK(m.addr(BvReg::MovePosX) == 164);         // 20261005 ZJH G1 #7 写 DM164
    CHECK(m.addr(BvReg::MovePosTemp) == 170);      // 20261005 ZJH FWEL / FSOL 偏移起址 B+64+6
    CHECK(m.addr(BvReg::MovePosXBackup) == 172);   // 20261005 ZJH BK / Bench
    CHECK(m.addr(BvReg::MovePosTemp2) == 186);
    CHECK(m.addr(BvReg::VisionPlatformTempPos) == 200);
    CHECK(m.words(BvReg::VisionStatus) == 2);
    CHECK(m.scalarWords() == 2);
    // 20261005 ZJH 方向：B+0..B+37 PLC 写，B+48 起视觉写
    BvRegSpec spec;
    REQUIRE(bvRegSpec(BvReg::CurPosTemp2, BvRegMode::DoubleWord, &spec));
    CHECK(spec.eDir == BvRegDir::PlcToVision);
    REQUIRE(bvRegSpec(BvReg::VisionStatus, BvRegMode::DoubleWord, &spec));
    CHECK(spec.eDir == BvRegDir::VisionToPlc);
    CHECK(std::string(spec.pszMacro) == "RREG_VISION_STATUS");
}

TEST_CASE("S-REG-01 单字模式地址集合严格等于 05 §3.2（没有 P5、第 4 轴备用、第二组、B+100；轴位类仍 32 位）") {
    const std::map<int, int> mapExpect = {
        {0, 1}, {1, 1},                                   // 20261005 ZJH PLC 触发 / 指令码（单字）
        {2, 1}, {3, 1}, {4, 1}, {5, 1},                   // 20261005 ZJH P1..P4（没有 P5）
        {6, 2}, {8, 2}, {10, 2}, {12, 2},                 // 20261005 ZJH 当前 X / Y / D / TEMP（32 位）
        {14, 2}, {16, 2}, {18, 2},                        // 20261005 ZJH 备用 X / Y / D（32 位）
        {20, 1}, {21, 1},                                 // 20261005 ZJH 视觉触发 / 回显码
        {22, 1}, {23, 1}, {24, 1}, {25, 1},               // 20261005 ZJH 回复 P1（结果码）…P4
        {26, 2}, {28, 2}, {30, 2}, {32, 2},               // 20261005 ZJH 移动 X / Y / D / TEMP（32 位）
        {34, 2}, {36, 2}, {38, 2},                        // 20261005 ZJH 移动备用 X / Y / D（32 位）
        {48, 1},                                          // 20261005 ZJH 视觉状态
    };
    CHECK(offsetsOf(BvRegMode::SingleWord) == mapExpect);
    const BvRegisterMap m(100, BvRegMode::SingleWord, true);
    CHECK_FALSE(m.has(BvReg::PlcCmdP5));
    CHECK_FALSE(m.has(BvReg::VisionP5));
    CHECK_FALSE(m.has(BvReg::VisionPlatformTempPos));
    CHECK(m.addr(BvReg::PlcCmdP5) == -1);          // 20261005 ZJH 没有就是 −1，绝不落到 B 上
    CHECK(m.words(BvReg::PlcCmdP5) == 0);
    CHECK(m.addr(BvReg::VisionCmdTrigger) == 120);  // 20261005 ZJH B+20
    CHECK(m.addr(BvReg::MovePosX) == 126);         // 20261005 ZJH B+26（G4 / MMVA 单字）
    CHECK(m.scalarWords() == 1);
}

TEST_CASE("S-REG-01 每工位至少预留 88 个字；双字表最高用到 B+87") {
    CHECK(kBvMinStationWords == 88);
    int nMaxEnd = 0;   // 20261005 ZJH 除 B+100 外的最大「偏移 + 宽度」
    for (const auto& [nOff, nWords] : offsetsOf(BvRegMode::DoubleWord)) {
        if (nOff != 100) nMaxEnd = std::max(nMaxEnd, nOff + nWords);
    }
    CHECK(nMaxEnd == 88);
}

TEST_CASE("S-REG-01 绝对地址区不加 B（T、二维码、跨工位、在线补偿、相机轴、CIM），缺省值同 BV 结构体，05-AC-05") {
    BvAbsoluteAreas areas;   // 20261005 ZJH 缺省
    CHECK(areas.nTempAddr == 200);
    CHECK(areas.nQrDataAddr == 0);
    CHECK(areas.nRwObjAddr == 1000);
    CHECK(areas.nOnlineOffsetAddr == 300);
    CHECK(areas.nCamAxisAddr == 2000);
    CHECK(areas.nCimPlatformXydAddr == 5000);
    CHECK(areas.nCimOffsetAddr == 5100);
    CHECK(areas.nCimSoftwareVersionAddr == 5700);
    areas.nTempAddr = 1000;   // 20261005 ZJH 现场 WS1
    const BvRegisterMap m(200, BvRegMode::DoubleWord, false, areas);
    CHECK(m.tempAddr() == 1000);        // 20261005 ZJH 不是 1200
    CHECK(m.tempAddr(4) == 1004);
    CHECK(m.areas().nRwObjAddr == 1000);   // 20261005 ZJH G2 跨工位写 D1000（B=200 也不加）
}

TEST_CASE("S-REG-02 读块长度：双字分体 7、合帧 10 个双字；单字分体 6、合帧 12 个字，05-AC-06") {
    CHECK(bvReadBlockValues(BvRegMode::DoubleWord, false) == 7);
    CHECK(bvReadBlockValues(BvRegMode::DoubleWord, true) == 10);
    CHECK(bvReadBlockValues(BvRegMode::SingleWord, false) == 6);
    CHECK(bvReadBlockValues(BvRegMode::SingleWord, true) == 12);
    CHECK(bvReadBlockWords(BvRegMode::DoubleWord, false) == 14);   // 20261005 ZJH G1 `RDS DM00100.H 0014`
    CHECK(bvReadBlockWords(BvRegMode::DoubleWord, true) == 20);    // 20261005 ZJH G3 读 20 个字
    CHECK(bvReadBlockWords(BvRegMode::SingleWord, false) == 6);
    CHECK(bvReadBlockWords(BvRegMode::SingleWord, true) == 12);
    const BvRegisterMap m(100, BvRegMode::DoubleWord, true);
    CHECK(m.readBlockValues() == 10);
    CHECK(m.readBlockWords() == 20);
}

TEST_CASE("S-REG-03 指令码表：双字 / 单字码逐条等于 05 §4.1 表（P1 指令与视觉主动码），05-AC-07") {
    // 20261005 ZJH {指令, 双字码, 单字码}：抄 05 §4.1 / §4.2
    const std::vector<std::tuple<BvCmd, int, int>> vecExpect = {
        {BvCmd::FCLB, 10, 5},   {BvCmd::FTGT, 20, 6},   {BvCmd::FTGC, 21, 17},  {BvCmd::FOBJ, 25, 7},
        {BvCmd::FOBC, 26, 18},  {BvCmd::FCNT, 51, 15},  {BvCmd::FCNO, 83, 83},  {BvCmd::FACO, 30, 13},
        {BvCmd::FALG, 31, 14},  {BvCmd::FAAL, 32, 8},   {BvCmd::FAAC, 33, 19},  {BvCmd::FXYA, 37, 23},
        {BvCmd::FRST, 1, 1},    {BvCmd::FCHK, 50, 31},  {BvCmd::FSPC, 5, 4},    {BvCmd::FGSP, 6, 20},
        {BvCmd::FSSV, 7, 58},   {BvCmd::FGAL, 14, 39},  {BvCmd::FALL, 15, 40},  {BvCmd::FGAC, 16, 41},
        {BvCmd::FALC, 17, 42},  {BvCmd::FGOF, 18, 50},  {BvCmd::FOFS, 19, 51},  {BvCmd::FGPO, 67, 76},
        {BvCmd::FCCI, 200, 200}, {BvCmd::MNPS, 2, 9},   {BvCmd::MMVA, 3, 10},   {BvCmd::MMVR, 4, 11},
        {BvCmd::MPSB, 66, 75},  {BvCmd::FCBS, 11, 21},  {BvCmd::FCPR, 13, 79},  {BvCmd::FCBP, 90, 90},
        {BvCmd::FDRP, 64, 74},  {BvCmd::FTGG, 23, 33},  {BvCmd::FGTC, 63, 69},  {BvCmd::FOBG, 28, 36},
        {BvCmd::FGAP, 24, 16},  {BvCmd::FTOC, 99, 99},  {BvCmd::FVAL, 35, 35},  {BvCmd::FMCO, 94, 94},
        {BvCmd::FALP, 38, 29},  {BvCmd::FWEL, 60, 70},  {BvCmd::FBPF, 301, 301}, {BvCmd::FCHB, 57, 32},
        {BvCmd::FCHC, 65, 73},  {BvCmd::FSPE, 68, 77},  {BvCmd::FWLD, 53, 38},  {BvCmd::FVPC, 95, 95},
    };
    for (const auto& [eCmd, nDw, nW] : vecExpect) {
        INFO(std::string(bvCommandName(eCmd)));
        CHECK(bvEchoCode(eCmd, BvRegMode::DoubleWord) == nDw);   // 20261005 ZJH 双字回显 m_nCmdVal
        CHECK(bvEchoCode(eCmd, BvRegMode::SingleWord) == nW);    // 20261005 ZJH 单字回显 m_nVCmdValue
        const BvCommandInfo* pDw = bvFindCommandByCode(nDw, BvRegMode::DoubleWord);
        REQUIRE(pDw != nullptr);
        CHECK(pDw->eCmd == eCmd);                                // 20261005 ZJH 双字码 → 指令
        const BvCommandInfo* pW = bvFindCommandByCode(nW, BvRegMode::SingleWord);
        REQUIRE(pW != nullptr);
        CHECK(pW->eCmd == eCmd);                                 // 20261005 ZJH 单字码 → 指令
    }
}

TEST_CASE("S-REG-03 两张表各自没有重码；每条指令名唯一；码写死（表是常量，没有任何改码的接口，C-14）") {
    std::set<int> setDw;              // 20261005 ZJH 双字码
    std::set<int> setW;               // 20261005 ZJH 单字码
    std::set<std::string> setName;    // 20261005 ZJH 名字
    for (const BvCommandInfo& info : bvCommandTable()) {
        INFO(std::string(info.pszName));
        CHECK(setDw.insert(info.nDwordCode).second);
        if (info.nWordCode >= 0) CHECK(setW.insert(info.nWordCode).second);
        CHECK(setName.insert(info.pszName).second);
        CHECK(std::string(info.pszName).size() == 4);
        CHECK(bvCommandInfo(info.eCmd) == &info);   // 20261005 ZJH 按指令查回自己
    }
    CHECK(bvCommandTable().size() >= 70);
}

TEST_CASE("S-HSK-07 表里的「已注释」码与「视觉主动」码：FAHL/FABO/FOLC/FAAO/FOBS/FBIS 与 2/3/4/66（05 §4.3）") {
    const std::vector<std::pair<int, BvCmdKind>> vecDw = {
        {34, BvCmdKind::Commented}, {36, BvCmdKind::Commented}, {29, BvCmdKind::Commented},
        {52, BvCmdKind::Commented}, {27, BvCmdKind::Commented}, {100, BvCmdKind::Commented},
        {2, BvCmdKind::VisionInitiated}, {3, BvCmdKind::VisionInitiated},
        {4, BvCmdKind::VisionInitiated}, {66, BvCmdKind::VisionInitiated},
    };
    for (const auto& [nCode, eKind] : vecDw) {
        INFO((std::string("dword code ") + std::to_string(nCode)));
        const BvCommandInfo* p = bvFindCommandByCode(nCode, BvRegMode::DoubleWord);
        REQUIRE(p != nullptr);
        CHECK(p->eKind == eKind);
    }
    // 20261005 ZJH 单字：FAHL 45、FABO 48、FOLC 28、FAAO 62、FBIS 100；9/10/11/75 视觉主动；FOBS 单字表没有
    for (int nCode : {45, 48, 28, 62, 100}) {
        const BvCommandInfo* p = bvFindCommandByCode(nCode, BvRegMode::SingleWord);
        REQUIRE(p != nullptr);
        CHECK(p->eKind == BvCmdKind::Commented);
    }
    for (int nCode : {9, 10, 11, 75}) {
        const BvCommandInfo* p = bvFindCommandByCode(nCode, BvRegMode::SingleWord);
        REQUIRE(p != nullptr);
        CHECK(p->eKind == BvCmdKind::VisionInitiated);
    }
    CHECK(bvEchoCode(BvCmd::FOBS, BvRegMode::SingleWord) == -1);
    // 20261005 ZJH 表外值（日志里出现过 230）
    CHECK(bvFindCommandByCode(230, BvRegMode::DoubleWord) == nullptr);
    CHECK(bvFindCommandByCode(0, BvRegMode::DoubleWord) == nullptr);
    CHECK(bvFindCommandByCode(-1, BvRegMode::SingleWord) == nullptr);
    // 20261005 ZJH FOLC 的单字码 28 不与 FALP 的单字码 29 冲突；双字 29 是 FOLC（已注释）
    REQUIRE(bvFindCommandByCode(29, BvRegMode::SingleWord) != nullptr);
    CHECK(bvFindCommandByCode(29, BvRegMode::SingleWord)->eCmd == BvCmd::FALP);
}

TEST_CASE("S-REG-11 合帧带轴的指令集合与解析分支一致；结果合帧分支集合与 03 §1.2.4 一致") {
    // 20261005 ZJH 带轴：解析分支里**未注释地**调了 ConvertToPlatformXYDAxisPos 的（XYD.cpp 双字 10550-11985、单字 11987-13382
    // 逐条扫过，两种模式的集合完全相同，共 20 条）。评审 R5：FCBP、FAFO 的带轴分支在两种模式下都整段注释，不带轴
    const std::set<BvCmd> setAxis = {BvCmd::FBPF, BvCmd::FCLB, BvCmd::FCBS, BvCmd::FTGT, BvCmd::FTGC,
                                     BvCmd::FCNO, BvCmd::FOBJ, BvCmd::FOBC, BvCmd::FCNT, BvCmd::FTOC, BvCmd::FAAL,
                                     BvCmd::FVAL, BvCmd::FAAC, BvCmd::FXYA, BvCmd::FALP, BvCmd::FWEL, BvCmd::FSOL,
                                     BvCmd::FGOW, BvCmd::FGTW, BvCmd::FGTP};
    CHECK(setAxis.size() == 20);
    // 20261005 ZJH 「仅分体补触发」：FCLB、FCBS、FTGT、FTGC、FOBJ、FOBC、FTOC、FACO、FALG、FAAL、FAAC、FXYA、FALP、FCHB、FCHC（+FVAL、FBPF）
    const std::set<BvCmd> setCombined = {BvCmd::FCLB, BvCmd::FCBS, BvCmd::FTGT, BvCmd::FTGC, BvCmd::FOBJ, BvCmd::FOBC,
                                         BvCmd::FTOC, BvCmd::FACO, BvCmd::FALG, BvCmd::FAAL, BvCmd::FAAC, BvCmd::FXYA,
                                         BvCmd::FALP, BvCmd::FCHB, BvCmd::FCHC, BvCmd::FVAL, BvCmd::FBPF};
    for (const BvCommandInfo& info : bvCommandTable()) {
        INFO(std::string(info.pszName));
        CHECK(info.bTakesAxisInCombined == (setAxis.count(info.eCmd) == 1));
        CHECK(info.bResultCombinedBranch == (setCombined.count(info.eCmd) == 1));
    }
    // 20261005 ZJH FACO / FALG 不带轴（解析只取 P1..P3），FCNT / FCNO 结果块不看合帧开关
    CHECK_FALSE(bvCommandInfo(BvCmd::FACO)->bTakesAxisInCombined);
    CHECK_FALSE(bvCommandInfo(BvCmd::FCNT)->bResultCombinedBranch);
    // 20261005 ZJH 评审 R5：FCBP / FAFO 合帧下不取块尾（BV 另读 B+14）
    CHECK_FALSE(bvCommandInfo(BvCmd::FCBP)->bTakesAxisInCombined);
    CHECK_FALSE(bvCommandInfo(BvCmd::FAFO)->bTakesAxisInCombined);
}

TEST_CASE("S-REG-03 X-39【修】单字模式 FGTC：缺省收单字码 69；兼容开关打开时照 BV 收双字码 63") {
    const BvCommandInfo* p = bvFindCommandByCode(69, BvRegMode::SingleWord);
    REQUIRE(p != nullptr);
    CHECK(p->eCmd == BvCmd::FGTC);
    CHECK(bvFindCommandByCode(63, BvRegMode::SingleWord) == nullptr);
    const BvCommandInfo* pCompat = bvFindCommandByCode(63, BvRegMode::SingleWord, true);
    REQUIRE(pCompat != nullptr);
    CHECK(pCompat->eCmd == BvCmd::FGTC);
    CHECK(bvFindCommandByCode(69, BvRegMode::SingleWord, true) == nullptr);
    // 20261005 ZJH 双字模式不受开关影响
    REQUIRE(bvFindCommandByCode(63, BvRegMode::DoubleWord, true) != nullptr);
    CHECK(bvFindCommandByCode(63, BvRegMode::DoubleWord, true)->eCmd == BvCmd::FGTC);
}

TEST_CASE("S-REG-03 P1 范围的指令集合等于 10 章 §1.2（视觉主动只要 MMVA、MNPS）") {
    const std::set<BvCmd> setP1 = {BvCmd::FRST, BvCmd::FCHK, BvCmd::FSPC, BvCmd::FGSP, BvCmd::FSSV, BvCmd::FGAL,
                                   BvCmd::FALL, BvCmd::FGAC, BvCmd::FALC, BvCmd::FGOF, BvCmd::FOFS, BvCmd::FGPO,
                                   BvCmd::FTGT, BvCmd::FTGC, BvCmd::FOBJ, BvCmd::FOBC, BvCmd::FCNT, BvCmd::FCNO,
                                   BvCmd::FACO, BvCmd::FALG, BvCmd::FAAL, BvCmd::FAAC, BvCmd::FXYA, BvCmd::FCLB,
                                   BvCmd::FCCI, BvCmd::MMVA, BvCmd::MNPS};
    for (const BvCommandInfo& info : bvCommandTable()) {
        INFO(std::string(info.pszName));
        CHECK(info.bP1Scope == (setP1.count(info.eCmd) == 1));
    }
    CHECK(std::string(bvCommandName(BvCmd::Unknown)) == "UNKNOWN");
}
