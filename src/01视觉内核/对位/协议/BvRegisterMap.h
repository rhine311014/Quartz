#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 1 条）：寄存器地图（S-REG-01、S-REG-02、05-AC-05、05-AC-06）。
//
// 规格：05 §3（3.1 双字、3.2 单字、3.3 绝对地址区、3.4 读块长度）；源：RegisterAddressDef.h（下称 RAD.h）:73-129、227-268，
//       CommProtocolXYDFast.cpp（下称 XYD.cpp）:45797-45821（GetReadDataNum），vsVisionAlignDef.h:1808-1824（绝对区缺省）。
// 要点：
//   · 偏移都是**相对基址 B 的十进制字偏移**（RAD.h 的宏是十进制字符串，BV 用 atoi 后加到 B 上）；
//   · 双字模式每项占 2 个字（低字在低地址）；单字模式触发 / 指令码 / P 参数 / 结果是 1 个字，轴位类仍占 2 个字；
//   · 单字模式**没有** P5、没有回复 P5、没有「第 4 轴备用」与「第二组」；B+100 临时位只在双字表里；
//   · 绝对地址区（临时区 T、二维码区、跨工位区、在线补偿区、CIM、相机轴区）**不加 B**；
//   · 每个工位至少要预留 88 个字（双字表用到 B+87），RAD.h:170 注释写的 50 不够。
// 本文件只放表与地址计算，不做任何通信；表在这里一次建全（20261006 ZJH 单字模式自 P2-2c 起全路径执行：轮询、回复、MMVA、状态、手动选点标志）。
// ============================================================================
#include <vector>   // std::vector：全部寄存器的枚举列表

namespace quartz::align {

// 20261005 ZJH 寄存器字宽模式（BV m_bRegType，XML 键 RegiterType：1 双字 / 0 单字）
enum class BvRegMode {
    DoubleWord,   // 20261005 ZJH RegiterType=1：每项 32 位（现场配置）
    SingleWord    // 20261005 ZJH RegiterType=0：触发 / 码 / P / 结果 16 位，轴位类仍 32 位（20261006 ZJH P2-2c 起执行）
};

// 20261005 ZJH 数据方向：谁写谁读
enum class BvRegDir {
    PlcToVision,   // 20261005 ZJH PLC 写、视觉读
    VisionToPlc    // 20261005 ZJH 视觉写、PLC 读
};

// 20261005 ZJH 基址相对的全部寄存器（RAD.h 的宏一一对应；取值先后无含义，只按名字用）
enum class BvReg {
    PlcCmdTrigger,         // 20261005 ZJH RREG_PLC_CMD_TRIGGER：PLC 触发，非 0 即触发
    PlcCmdData,            // 20261005 ZJH RREG_PLC_CMD_DATA：指令码
    PlcCmdP1,              // 20261005 ZJH P1
    PlcCmdP2,              // 20261005 ZJH P2
    PlcCmdP3,              // 20261005 ZJH P3
    PlcCmdP4,              // 20261005 ZJH P4
    PlcCmdP5,              // 20261005 ZJH P5（单字模式没有）
    CurPosX,               // 20261005 ZJH 当前 X 轴位（合帧时是读块的第 8 个双字）
    CurPosY,               // 20261005 ZJH 当前 Y 轴位
    CurPosD,               // 20261005 ZJH 当前 D 轴位
    CurPosTemp,            // 20261005 ZJH 当前第 4 轴（四轴平台）
    CurPosXBackup,         // 20261005 ZJH 备用当前 X（寄存器版 MPSB、相机轴）
    CurPosYBackup,         // 20261005 ZJH 备用当前 Y
    CurPosDBackup,         // 20261005 ZJH 备用当前 D
    CurPosTempBackup,      // 20261005 ZJH 备用第 4 轴（单字模式没有）
    CurPosX2,              // 20261005 ZJH 第二组当前 X（本版没有使用者；单字模式没有）
    CurPosY2,              // 20261005 ZJH 第二组当前 Y
    CurPosD2,              // 20261005 ZJH 第二组当前 D
    CurPosTemp2,           // 20261005 ZJH 第二组第 4 轴
    VisionStatus,          // 20261005 ZJH 视觉状态：1 在线 / 2 挂起 / 3 软件退出
    VisionCmdTrigger,      // 20261005 ZJH 视觉触发：视觉只写 1，从不写 0
    VisionCmdData,         // 20261005 ZJH 回显指令码
    VisionP1,              // 20261005 ZJH 结果码 R
    VisionP2,              // 20261005 ZJH 附加回复值 P2（FGSP、FGAC；合帧带轴时写 0）
    VisionP3,              // 20261005 ZJH 附加回复值 P3
    VisionP4,              // 20261005 ZJH 附加回复值 P4
    VisionP5,              // 20261005 ZJH 附加回复值 P5（单字模式没有）
    MovePosX,              // 20261005 ZJH 移动位置 X（MMVA 目标、对位偏移 / 绝对目标、结果坐标）
    MovePosY,              // 20261005 ZJH 移动位置 Y
    MovePosD,              // 20261005 ZJH 移动位置 D
    MovePosTemp,           // 20261005 ZJH 移动第 4 轴；也是 FWEL / FSOL 偏移起址
    MovePosXBackup,        // 20261005 ZJH 移动备份 X（居中基准偏移、目标补偿绝对位、FGAL/FGOF/FGPO 结果）
    MovePosYBackup,        // 20261005 ZJH 移动备份 Y
    MovePosDBackup,        // 20261005 ZJH 移动备份 D
    MovePosTempBackup,     // 20261005 ZJH 移动备份第 4 轴（单字模式没有）
    MovePosX2,             // 20261005 ZJH 第二组移动 X（本版没有使用者；单字模式没有）
    MovePosY2,             // 20261005 ZJH 第二组移动 Y
    MovePosD2,             // 20261005 ZJH 第二组移动 D
    MovePosTemp2,          // 20261005 ZJH 第二组移动第 4 轴
    VisionPlatformTempPos  // 20261005 ZJH B+100「临时寄存器」：只在双字表里，实际只在点胶单字分支当 T+100 用
};

// 20261005 ZJH 一个寄存器在某模式下的规格
struct BvRegSpec {
    int nOffset = 0;                         // 20261005 ZJH 相对 B 的字偏移（十进制）
    int nWords = 0;                          // 20261005 ZJH 占几个字：1 或 2
    BvRegDir eDir = BvRegDir::PlcToVision;   // 20261005 ZJH 数据方向
    const char* pszMacro = "";               // 20261005 ZJH BV 宏名（对账与日志用）
};

// 20261005 ZJH 每个工位至少预留的字数：双字表最高用到 B+87（MOVE_POS_TEMP2 的高字），所以是 88
inline constexpr int kBvMinStationWords = 88;

// 20261005 ZJH 查 eReg 在 eMode 下的规格。该模式没有这个寄存器（如单字模式的 P5）返回 false、*pOut 不动
bool bvRegSpec(BvReg eReg, BvRegMode eMode, BvRegSpec* pOut);

// 20261005 ZJH 全部基址相对寄存器（枚举顺序），用例按它遍历地址集合
const std::vector<BvReg>& bvAllRegs();

// 20261005 ZJH 读块里有几个「值」（XYD.cpp:45797-45821 GetReadDataNum）：双字分体 7、合帧 10；单字分体 6、合帧 12。
// 同一长度同时用于：轮询读指令块、MMVA 到位轮询、合帧回复的块长（S-REG-02）
int bvReadBlockValues(BvRegMode eMode, bool bCombined);

// 20261005 ZJH 读块占几个字：双字 = 值数 × 2（14 / 20），单字 = 值数（6 / 12）
int bvReadBlockWords(BvRegMode eMode, bool bCombined);

// 20261005 ZJH 绝对地址区（05 §3.3）：都**不加 B**。缺省值取 BV 结构体缺省（vsVisionAlignDef.h:1808-1824、CPP.h:683-690），
// 导入 BV 配置时（P1-3）按现场值覆盖
struct BvAbsoluteAreas {
    int nTempAddr = 200;                  // 20261005 ZJH 临时区 T（TempRegAddress；FAFO、FGTW、FALP 多位置、拾取修正、平台拟合…）
    int nQrDataAddr = 0;                  // 20261005 ZJH 二维码区（QrDataRegAddr，强制单字）
    int nRwObjAddr = 1000;                // 20261005 ZJH 跨工位对象区（RWObjAddr，FVAL；强制双字）
    int nOnlineOffsetAddr = 300;          // 20261005 ZJH 在线补偿区（OnlineOffsetDataRegAddr，AOI；强制双字）
    int nCamAxisAddr = 2000;              // 20261005 ZJH 相机轴区（ReadCamAxisAddr）
    int nCimPlatformXydAddr = 5000;       // 20261005 ZJH CIM 运动量上传
    int nCimOffsetAddr = 5100;            // 20261005 ZJH CIM 补偿上传
    int nCimXydPrecisionAddr = 5200;      // 20261005 ZJH CIM 精度上传
    int nCimProductTolAddr = 5300;        // 20261005 ZJH CIM 标准差上传
    int nCimCamExposureAddr = 5400;       // 20261005 ZJH CIM 曝光增益上传
    int nCimModelAngleLimitAddr = 5500;   // 20261005 ZJH CIM 夹角检测上传
    int nCimProductIndexAddr = 5600;      // 20261005 ZJH CIM 产品序号上传
    int nCimSoftwareVersionAddr = 5700;   // 20261005 ZJH CIM 软件版本上传
};

// 20261005 ZJH 一个 BV 工位（一个通信口）的寄存器地图：基址 B、字宽模式、分体 / 合帧、绝对区
class BvRegisterMap {
public:
    // 20261005 ZJH nBaseAddr = B（RegAddress）；eMode = 双字 / 单字；bCombined = ReadWriteAxisPosWithCmd
    BvRegisterMap(int nBaseAddr, BvRegMode eMode, bool bCombined, const BvAbsoluteAreas& areas = BvAbsoluteAreas());

    int base() const { return m_nBaseAddr; }                   // 20261005 ZJH 基址 B
    BvRegMode mode() const { return m_eMode; }                 // 20261005 ZJH 字宽模式
    bool combined() const { return m_bCombined; }              // 20261005 ZJH 是否合帧
    const BvAbsoluteAreas& areas() const { return m_areas; }   // 20261005 ZJH 绝对区

    // 20261005 ZJH 该模式下有没有这个寄存器
    bool has(BvReg eReg) const;
    // 20261005 ZJH 绝对字地址 = B + 偏移；该模式没有这个寄存器返回 −1
    int addr(BvReg eReg) const;
    // 20261005 ZJH 占几个字；该模式没有返回 0
    int words(BvReg eReg) const;

    // 20261005 ZJH 临时区地址 = T + nOffsetWords（**不加 B**）
    int tempAddr(int nOffsetWords = 0) const { return m_areas.nTempAddr + nOffsetWords; }

    // 20261005 ZJH 读块值数 / 字数（见 bvReadBlockValues / bvReadBlockWords）
    int readBlockValues() const { return bvReadBlockValues(m_eMode, m_bCombined); }
    int readBlockWords() const { return bvReadBlockWords(m_eMode, m_bCombined); }

    // 20261005 ZJH 触发 / 指令码 / 结果 / P 参数这类「整数值」每个占几个字：双字 2、单字 1
    int scalarWords() const { return m_eMode == BvRegMode::DoubleWord ? 2 : 1; }

private:
    int m_nBaseAddr = 0;                                 // 20261005 ZJH 基址 B
    BvRegMode m_eMode = BvRegMode::DoubleWord;           // 20261005 ZJH 字宽模式
    bool m_bCombined = false;                            // 20261005 ZJH 合帧
    BvAbsoluteAreas m_areas;                             // 20261005 ZJH 绝对区
};

}  // namespace quartz::align
