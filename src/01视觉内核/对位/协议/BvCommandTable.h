#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 2 条）：指令码表（S-REG-03、05-AC-07、C-14、05 §4）。
//
// 规格：05 §4.1（PLC → 视觉）、§4.2（视觉主动）、§4.3（忽略的值）；03 §1.2.4（哪些结果包有合帧分支）。
// 源：CommProtocolProcess.h（下称 CPP.h）:410-505 双字表、:512-600 单字表；XYD.cpp:10550-11985 / 11987-13382 解析分支。
// 要点：
//   · 码**写死、不可配置**（C-14：全仓只有 XYD.h 构造函数给 m_nCmdVal / m_nVCmdValue 赋值）；
//   · 双字表与单字表编号**不同**，同一条指令按模式取各自的码，回显码也按模式（双字回 m_nCmdVal、单字回 m_nVCmdValue）；
//   · 解析分支已被注释的码（FAHL / FABO / FOLC / FAAO / FOBS / FBIS）PLC 发来按未知处理：清触发、不回复、报警 5001；
//   · 视觉主动的 MNPS / MMVA / MMVR / MPSB 由 PLC 发来时：清触发、不回复、不报警（05 §4.3、S-HSK-07）；
//   · 「合帧时块尾带轴位」按解析分支逐条核过（只有调了 ConvertToPlatformXYDAxisPos 的分支才带；FCBP / FAFO 的带轴分支已注释，不带）；
//   · 「结果包有合帧分支」决定触发怎么补：有 → 只在分体时单独写 B+50=1；没有 → 无论哪种模式都补写（03 §1.2.4）。
// 已登记的【修】（X-39，单字模式，P2-2c 起执行）：BV 单字解析把 FGTC 拿双字码 63 比（XYD.cpp:12349），PLC 发单字码 69 被判未知；
//   缺省按单字表收 69（修正），开关 bCompatSingleFgtcDwordCode 打开时照 BV 收 63。
// ============================================================================
#include "BvRegisterMap.h"   // BvRegMode
#include <vector>            // std::vector：全表

namespace quartz::align {

// 20261005 ZJH 全部指令（名字同 BV 4 字母指令名；取值先后无含义）
enum class BvCmd {
    Unknown,   // 20261005 ZJH 不在表里
    // 20261005 ZJH ---- 视觉主动（PLC 发来时只清触发）----
    MNPS,      // 20261005 ZJH 读当前轴位（寄存器版不发码，直接读 B+14）
    MMVA,      // 20261005 ZJH 下发目标轴位并等到位
    MMVR,      // 20261005 ZJH 相对移动（只有名字、没有打包函数）
    MPSB,      // 20261005 ZJH 读备用轴位（B+22）
    // 20261005 ZJH ---- 标定 / 关联 ----
    FCLB,      // 20261005 ZJH 标定
    FCBS,      // 20261005 ZJH 分步标定
    FCPR,      // 20261005 ZJH 相机轴标定
    FCBP,      // 20261005 ZJH 自动关联
    FDRP,      // 20261005 ZJH 基准拾取
    FDRS,      // 20261005 ZJH 分步基准拾取
    FGTH,      // 20261005 ZJH 点胶示教
    FCAR,      // 20261005 ZJH 贴合轴注册
    // 20261005 ZJH ---- 目标拍照 ----
    FTGT,      // 20261005 ZJH 目标拍照
    FTGC,      // 20261005 ZJH 目标候补拍照
    FTGG,      // 20261005 ZJH 取目标像素坐标
    FGTC,      // 20261005 ZJH 目标相对图像中心的偏差
    FCNO,      // 20261005 ZJH 目标拍照、对象置于图像中心
    // 20261005 ZJH ---- 对象拍照 ----
    FOBJ,      // 20261005 ZJH 对象拍照
    FOBC,      // 20261005 ZJH 对象候补拍照
    FOBS,      // 20261005 ZJH 已废（无解析分支，按未知）
    FOBG,      // 20261005 ZJH 取对象像素坐标
    FGAP,      // 20261005 ZJH 对象相对图像中心的偏差
    FCNT,      // 20261005 ZJH 对象拍照、目标置于图像中心
    FTOC,      // 20261005 ZJH 目标与对象同时拍
    // 20261005 ZJH ---- 对位计算 ----
    FACO,      // 20261005 ZJH 只算偏差
    FALG,      // 20261005 ZJH 一次对位（回绝对目标）
    FAAL,      // 20261005 ZJH 视觉自驱闭环对位
    FVAL,      // 20261005 ZJH 虚拟自动对位
    FAAC,      // 20261005 ZJH 候补自动对位
    FXYA,      // 20261005 ZJH XY+D 自动对位
    FAHL,      // 20261005 ZJH 已注释（按未知）
    FABO,      // 20261005 ZJH 已注释（按未知）
    FOLC,      // 20261005 ZJH 已注释（按未知）
    FAAO,      // 20261005 ZJH 已注释（按未知）
    FMCO,      // 20261005 ZJH 多补偿偏差
    FALP,      // 20261005 ZJH 拾取
    FWEL,      // 20261005 ZJH 焊接（XY）
    FSOL,      // 20261005 ZJH 焊接（XYD）
    FGLU,      // 20261005 ZJH 点胶
    FBPF,      // 20261005 ZJH 折弯预对位 + foam 检测
    // 20261005 ZJH ---- 功能 ----
    FRST,      // 20261005 ZJH 复位
    FCHK,      // 20261005 ZJH 特殊握手
    FCHB,      // 20261005 ZJH ACF 检测
    FCHC,      // 20261005 ZJH 候补 ACF 检测
    FINS,      // 20261005 ZJH 有无检测
    FBIS,      // 20261005 ZJH 已注释（按未知）
    FQRC,      // 20261005 ZJH 读 SN 存档
    FQRI,      // 20261005 ZJH 读码
    FSPE,      // 20261005 ZJH 切换曝光
    FWLD,      // 20261005 ZJH 取平台坐标
    FWDR,      // 20261005 ZJH 取旋转半径
    FGOW,      // 20261005 ZJH 对象平台坐标
    FGTW,      // 20261005 ZJH 目标平台坐标 + 轴位
    FAFO,      // 20261005 ZJH 目标固定补偿
    FGTP,      // 20261005 ZJH 目标像素坐标 + 轴位
    FCPI,      // 20261005 ZJH 切换工位
    // 20261005 ZJH ---- 对位参数 ----
    FSPC,      // 20261005 ZJH 切换产品
    FGSP,      // 20261005 ZJH 取当前产品
    FSSV,      // 20261005 ZJH 保存产品
    FGAL,      // 20261005 ZJH 取精度
    FALL,      // 20261005 ZJH 设精度
    FGAC,      // 20261005 ZJH 取最大对位次数
    FALC,      // 20261005 ZJH 设最大次数
    FGOF,      // 20261005 ZJH 取补偿
    FOFS,      // 20261005 ZJH 设补偿
    FGPO,      // 20261005 ZJH 取最终偏差
    FVAS,      // 20261005 ZJH 虚拟 Mark 开关
    FPEP,      // 20261005 ZJH 清空产品
    FPCP,      // 20261005 ZJH 复制产品
    FPRN,      // 20261005 ZJH 重命名产品
    FCCI,      // 20261005 ZJH 复制标定
    FVPC       // 20261005 ZJH 虚拟位置模式
};

// 20261005 ZJH 指令的大类：决定「PLC 发来这个码」时的处置
enum class BvCmdKind {
    PlcCommand,        // 20261005 ZJH 正常的 PLC 指令（是否已实现由引擎判断，未实现按未知处理并注明）
    VisionInitiated,   // 20261005 ZJH 视觉主动的 MNPS / MMVA / MMVR / MPSB：PLC 发来只清触发、不回复、不报警
    Commented          // 20261005 ZJH 解析分支已注释：PLC 发来清触发、不回复、报警 5001
};

// 20261005 ZJH 一条指令的表项
struct BvCommandInfo {
    BvCmd eCmd = BvCmd::Unknown;              // 20261005 ZJH 指令
    const char* pszName = "";                 // 20261005 ZJH 4 字母名（"FCLB"）
    int nDwordCode = 0;                       // 20261005 ZJH 双字码 m_nCmdVal
    int nWordCode = -1;                       // 20261005 ZJH 单字码 m_nVCmdValue；−1 = 单字表没有（FOBS）
    BvCmdKind eKind = BvCmdKind::PlcCommand;  // 20261005 ZJH 大类
    bool bTakesAxisInCombined = false;        // 20261005 ZJH 合帧时读块尾带 3 个轴位（解析分支调了 ConvertToPlatformXYDAxisPos；双字 / 单字两种模式的集合相同）
    bool bResultCombinedBranch = false;       // 20261005 ZJH 结果包有合帧分支（合帧写 B+50 [1,码,R]；只在分体时单独补触发）
    bool bP1Scope = false;                    // 20261005 ZJH P1 要实现的指令（10 章 §1.2）；其余由引擎按「未实现」处理
};

// 20261005 ZJH 全表（每条指令一行，含已注释与视觉主动的码）
const std::vector<BvCommandInfo>& bvCommandTable();

// 20261005 ZJH 按指令查表项；BvCmd::Unknown 或表外返回空
const BvCommandInfo* bvCommandInfo(BvCmd eCmd);

// 20261005 ZJH PLC 发来的码 → 表项（按模式比 m_nCmdVal / m_nVCmdValue）。查不到返回空（= 未知码）。
// bCompatSingleFgtcDwordCode：单字模式下 FGTC 照 BV 拿双字码 63 比（X-39 兼容开关，缺省关 = 收单字码 69）
const BvCommandInfo* bvFindCommandByCode(int nCode, BvRegMode eMode, bool bCompatSingleFgtcDwordCode = false);

// 20261005 ZJH 回显码：双字模式回双字码、单字模式回单字码；该模式没有这条指令返回 −1
int bvEchoCode(BvCmd eCmd, BvRegMode eMode);

// 20261005 ZJH 指令名（"FCLB"）；未知返回 "UNKNOWN"
const char* bvCommandName(BvCmd eCmd);

}  // namespace quartz::align
