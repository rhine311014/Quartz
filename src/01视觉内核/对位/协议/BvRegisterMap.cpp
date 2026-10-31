// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 1 条）：寄存器地图的表与地址计算（接口说明见 BvRegisterMap.h）
#include "BvRegisterMap.h"
#include <iterator>   // std::size：表的行数

namespace quartz::align {

namespace {

// 20261005 ZJH 一行表：寄存器、双字规格、单字规格（单字没有该寄存器时 bSingle=false）
struct RegRow {
    BvReg eReg;            // 20261005 ZJH 哪个寄存器
    BvRegDir eDir;         // 20261005 ZJH 方向
    const char* pszMacro;  // 20261005 ZJH BV 宏名（双字表的名字；单字表名字多一个 _WORD 后缀）
    int nDwOffset;         // 20261005 ZJH 双字模式偏移（宽度恒 2 个字）
    bool bSingle;          // 20261005 ZJH 单字模式有没有它
    int nSwOffset;         // 20261005 ZJH 单字模式偏移
    int nSwWords;          // 20261005 ZJH 单字模式宽度（1 或 2）
};

// 20261005 ZJH 全表。双字列抄 RAD.h:73-129，单字列抄 RAD.h:227-268；顺序与 BvReg 枚举一致
constexpr RegRow kRows[] = {
    // 20261005 ZJH ---- PLC 写、视觉读：指令块 ----
    {BvReg::PlcCmdTrigger,         BvRegDir::PlcToVision, "RREG_PLC_CMD_TRIGGER",                   0, true,  0, 1},
    {BvReg::PlcCmdData,            BvRegDir::PlcToVision, "RREG_PLC_CMD_DATA",                      2, true,  1, 1},
    {BvReg::PlcCmdP1,              BvRegDir::PlcToVision, "RREG_PLC_CMD_PARAM_P1",                  4, true,  2, 1},
    {BvReg::PlcCmdP2,              BvRegDir::PlcToVision, "RREG_PLC_CMD_PARAM_P2",                  6, true,  3, 1},
    {BvReg::PlcCmdP3,              BvRegDir::PlcToVision, "RREG_PLC_CMD_PARAM_P3",                  8, true,  4, 1},
    {BvReg::PlcCmdP4,              BvRegDir::PlcToVision, "RREG_PLC_CMD_PARAM_P4",                 10, true,  5, 1},
    {BvReg::PlcCmdP5,              BvRegDir::PlcToVision, "RREG_PLC_CMD_PARAM_P5",                 12, false, 0, 0},
    // 20261005 ZJH ---- PLC 写、视觉读：当前轴位（单字模式也是 32 位）----
    {BvReg::CurPosX,               BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_X",           14, true,  6, 2},
    {BvReg::CurPosY,               BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_Y",           16, true,  8, 2},
    {BvReg::CurPosD,               BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_D",           18, true, 10, 2},
    {BvReg::CurPosTemp,            BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_TEMP",        20, true, 12, 2},
    {BvReg::CurPosXBackup,         BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_X_BACKUP",    22, true, 14, 2},
    {BvReg::CurPosYBackup,         BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_Y_BACKUP",    24, true, 16, 2},
    {BvReg::CurPosDBackup,         BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_D_BACKUP",    26, true, 18, 2},
    {BvReg::CurPosTempBackup,      BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_TEMP_BACKUP", 28, false, 0, 0},
    {BvReg::CurPosX2,              BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_X2",          30, false, 0, 0},
    {BvReg::CurPosY2,              BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_Y2",          32, false, 0, 0},
    {BvReg::CurPosD2,              BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_D2",          34, false, 0, 0},
    {BvReg::CurPosTemp2,           BvRegDir::PlcToVision, "RREG_PLATFORM_CURRENT_POS_TEMP2",       36, false, 0, 0},
    // 20261005 ZJH ---- 视觉写、PLC 读：状态与回复块 ----
    {BvReg::VisionStatus,          BvRegDir::VisionToPlc, "RREG_VISION_STATUS",                    48, true, 48, 1},
    {BvReg::VisionCmdTrigger,      BvRegDir::VisionToPlc, "RREG_VISION_CMD_TRIGGER",               50, true, 20, 1},
    {BvReg::VisionCmdData,         BvRegDir::VisionToPlc, "RREG_VISION_CMD_DATA",                  52, true, 21, 1},
    {BvReg::VisionP1,              BvRegDir::VisionToPlc, "RREG_VISION_CMD_PARAM_P1",              54, true, 22, 1},
    {BvReg::VisionP2,              BvRegDir::VisionToPlc, "RREG_VISION_CMD_PARAM_P2",              56, true, 23, 1},
    {BvReg::VisionP3,              BvRegDir::VisionToPlc, "RREG_VISION_CMD_PARAM_P3",              58, true, 24, 1},
    {BvReg::VisionP4,              BvRegDir::VisionToPlc, "RREG_VISION_CMD_PARAM_P4",              60, true, 25, 1},
    {BvReg::VisionP5,              BvRegDir::VisionToPlc, "RREG_VISION_CMD_PARAM_P5",              62, false, 0, 0},
    // 20261005 ZJH ---- 视觉写、PLC 读：移动轴位（单字模式也是 32 位）----
    {BvReg::MovePosX,              BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_X",              64, true, 26, 2},
    {BvReg::MovePosY,              BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_Y",              66, true, 28, 2},
    {BvReg::MovePosD,              BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_D",              68, true, 30, 2},
    {BvReg::MovePosTemp,           BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_TEMP",           70, true, 32, 2},
    {BvReg::MovePosXBackup,        BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_X_BACKUP",       72, true, 34, 2},
    {BvReg::MovePosYBackup,        BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_Y_BACKUP",       74, true, 36, 2},
    {BvReg::MovePosDBackup,        BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_D_BACKUP",       76, true, 38, 2},
    {BvReg::MovePosTempBackup,     BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_TEMP_BACKUP",    78, false, 0, 0},
    {BvReg::MovePosX2,             BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_X2",             80, false, 0, 0},
    {BvReg::MovePosY2,             BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_Y2",             82, false, 0, 0},
    {BvReg::MovePosD2,             BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_D2",             84, false, 0, 0},
    {BvReg::MovePosTemp2,          BvRegDir::VisionToPlc, "RREG_PLATFORM_MOVE_POS_TEMP2",          86, false, 0, 0},
    // 20261005 ZJH ---- 名义上的临时寄存器（只在双字表）----
    {BvReg::VisionPlatformTempPos, BvRegDir::VisionToPlc, "RREG_VISION_PLATFORM_TEMP_POS",        100, false, 0, 0},
};

// 20261005 ZJH 按枚举找表行（表很短，线性查即可）；找不到返回空
const RegRow* findRow(BvReg eReg) {
    // 20261005 ZJH 遍历全表
    for (const RegRow& row : kRows) {
        // 20261005 ZJH 命中即返回该行
        if (row.eReg == eReg) {
            return &row;   // 20261005 ZJH 找到
        }
    }
    return nullptr;   // 20261005 ZJH 表里没有（不应发生：表与枚举一一对应，用例钉住）
}

}  // namespace

// 20261031 ZJH 查一个寄存器在给定模式下的偏移、宽度、方向与宏名
bool bvRegSpec(BvReg eReg, BvRegMode eMode, BvRegSpec* pOut) {
    const RegRow* pRow = findRow(eReg);   // 20261005 ZJH 表行
    // 20261005 ZJH 表里没有或输出指针为空：不写
    if (pRow == nullptr || pOut == nullptr) {
        return false;   // 20261005 ZJH 查不到
    }
    // 20261005 ZJH 按模式取规格
    switch (eMode) {
        case BvRegMode::DoubleWord:            // 20261031 ZJH 双字模式：每项固定占 2 个字
            pOut->nOffset = pRow->nDwOffset;   // 20261005 ZJH 双字偏移
            pOut->nWords = 2;                  // 20261005 ZJH 双字模式每项 2 个字
            break;
        case BvRegMode::SingleWord:            // 20261031 ZJH 单字模式：先看单字表有没有这一项
            // 20261005 ZJH 单字表没有这项（P5、第 4 轴备用、第二组、B+100）
            if (!pRow->bSingle) {
                return false;   // 20261005 ZJH 该模式无此寄存器
            }
            pOut->nOffset = pRow->nSwOffset;   // 20261005 ZJH 单字偏移
            pOut->nWords = pRow->nSwWords;     // 20261005 ZJH 单字宽度（1 或 2）
            break;
    }
    pOut->eDir = pRow->eDir;           // 20261005 ZJH 方向
    pOut->pszMacro = pRow->pszMacro;   // 20261005 ZJH 宏名
    return true;                       // 20261005 ZJH 查到
}

// 20261031 ZJH 全部寄存器的枚举列表，按表序
const std::vector<BvReg>& bvAllRegs() {
    // 20261005 ZJH 由表生成一次（函数内静态，线程安全初始化）
    static const std::vector<BvReg> s_vecAll = [] {
        std::vector<BvReg> vec;                  // 20261005 ZJH 结果
        vec.reserve(std::size(kRows));           // 20261005 ZJH 一次分配
        // 20261005 ZJH 按表序收集
        for (const RegRow& row : kRows) {
            vec.push_back(row.eReg);             // 20261005 ZJH 收一个
        }
        return vec;                              // 20261005 ZJH 全部寄存器
    }();
    return s_vecAll;   // 20261005 ZJH 返回常量引用
}

// 20261031 ZJH 读块里有几个值：按模式与合帧 / 分体取
int bvReadBlockValues(BvRegMode eMode, bool bCombined) {
    // 20261005 ZJH XYD.cpp:45797-45821 原样
    switch (eMode) {
        case BvRegMode::DoubleWord: return bCombined ? 10 : 7;   // 20261005 ZJH 双字：合帧 10、分体 7 个双字
        case BvRegMode::SingleWord: return bCombined ? 12 : 6;   // 20261005 ZJH 单字：合帧 12、分体 6 个字
    }
    return 7;   // 20261005 ZJH 兜底（已全覆盖）
}

// 20261031 ZJH 读块占几个字：值数按模式换成字数
int bvReadBlockWords(BvRegMode eMode, bool bCombined) {
    const int nValues = bvReadBlockValues(eMode, bCombined);   // 20261005 ZJH 值数
    // 20261005 ZJH 双字每值 2 个字，单字每值 1 个字
    return eMode == BvRegMode::DoubleWord ? nValues * 2 : nValues;   // 20261005 ZJH 字数
}

// 20261031 ZJH 构造：记下基址、模式、合帧与否、绝对地址区
BvRegisterMap::BvRegisterMap(int nBaseAddr, BvRegMode eMode, bool bCombined, const BvAbsoluteAreas& areas)
    : m_nBaseAddr(nBaseAddr), m_eMode(eMode), m_bCombined(bCombined), m_areas(areas) {}   // 20261005 ZJH 只存配置，地址按需算

// 20261031 ZJH 当前模式下有没有这个寄存器
bool BvRegisterMap::has(BvReg eReg) const {
    BvRegSpec spec;                              // 20261005 ZJH 规格占位
    return bvRegSpec(eReg, m_eMode, &spec);      // 20261005 ZJH 该模式查得到即有
}

// 20261031 ZJH 这个寄存器的绝对地址，没有时为 −1
int BvRegisterMap::addr(BvReg eReg) const {
    BvRegSpec spec;   // 20261005 ZJH 规格
    // 20261005 ZJH 该模式没有：−1（调用方据此拒绝编帧，绝不写到 B 上）
    if (!bvRegSpec(eReg, m_eMode, &spec)) {
        return -1;   // 20261005 ZJH 无此寄存器
    }
    return m_nBaseAddr + spec.nOffset;   // 20261005 ZJH 绝对地址 = B + 偏移
}

// 20261031 ZJH 这个寄存器占几个字，没有时为 0
int BvRegisterMap::words(BvReg eReg) const {
    BvRegSpec spec;   // 20261005 ZJH 规格
    // 20261005 ZJH 该模式没有：0 个字
    if (!bvRegSpec(eReg, m_eMode, &spec)) {
        return 0;   // 20261005 ZJH 无此寄存器
    }
    return spec.nWords;   // 20261005 ZJH 宽度
}

}  // namespace quartz::align
