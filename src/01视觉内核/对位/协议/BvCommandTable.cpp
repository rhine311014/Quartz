// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 2 条）：指令码表数据与查表（接口说明见 BvCommandTable.h）
#include "BvCommandTable.h"

namespace quartz::align {

namespace {

// 20261005 ZJH 列的含义（与 BvCommandInfo 同序）：指令、名字、双字码、单字码、大类、合帧带轴、结果有合帧分支、P1 范围。
// 码抄 CPP.h:410-600；「合帧带轴」抄 XYD.cpp 双字（10550-11985）/ 单字（11987-13382）解析分支，按「未注释的
// ConvertToPlatformXYDAxisPos 调用」逐条扫过：两种模式的集合**完全相同**（20 条），所以一列够用。
// 评审 R5 修正：FCBP（XYD.cpp:10746-10786 / 12180-12217）与 FAFO（11775-11810 / 13175-13209）两种模式下带轴分支**整段注释**，
// 实际走 m_nPType = m_nPNum − 3、不取块尾——原表误标为带轴，合帧时会多吞块尾、少读一次 B+14，已改为不带；
// 「结果有合帧分支」抄 03 §1.2.4「仅分体」一栏（FVAL 回复「同 FAAL」、FBPF 回复带 ⟨R⟩，按有分支计）
constexpr BvCmdKind kPlc = BvCmdKind::PlcCommand;        // 20261005 ZJH 简写：正常 PLC 指令
constexpr BvCmdKind kVis = BvCmdKind::VisionInitiated;   // 20261005 ZJH 简写：视觉主动
constexpr BvCmdKind kCmt = BvCmdKind::Commented;         // 20261005 ZJH 简写：解析分支已注释

// 20261005 ZJH 全表构造：函数内静态，首次调用时建一次（线程安全初始化）
std::vector<BvCommandInfo> buildTable() {
    return {  // 20261031 ZJH 逐行列出全部指令，返回整张表
        // 20261005 ZJH 指令             名字    双字 单字  大类  带轴   合帧分支 P1
        // 20261005 ZJH ---- 视觉主动 ----
        {BvCmd::MNPS, "MNPS",   2,   9, kVis, false, false, true},    // 20261005 ZJH 寄存器版 MNPS = 读 B+14
        {BvCmd::MMVA, "MMVA",   3,  10, kVis, false, false, true},    // 20261005 ZJH 视觉下发轴位
        {BvCmd::MMVR, "MMVR",   4,  11, kVis, false, false, false},   // 20261005 ZJH 没有打包函数
        {BvCmd::MPSB, "MPSB",  66,  75, kVis, false, false, false},   // 20261005 ZJH 读备用轴位
        // 20261005 ZJH ---- 标定 / 关联 ----
        {BvCmd::FCLB, "FCLB",  10,   5, kPlc, true,  true,  true},    // 20261005 ZJH 标定（P1 只做 nMarkType=1）
        {BvCmd::FCBS, "FCBS",  11,  21, kPlc, true,  true,  false},   // 20261005 ZJH 分步标定
        {BvCmd::FCPR, "FCPR",  13,  79, kPlc, false, false, false},   // 20261005 ZJH 相机轴标定
        {BvCmd::FCBP, "FCBP",  90,  90, kPlc, false, false, false},   // 20261005 ZJH 自动关联（带轴分支已注释，评审 R5）
        {BvCmd::FDRP, "FDRP",  64,  74, kPlc, false, false, false},   // 20261005 ZJH 基准拾取
        {BvCmd::FDRS, "FDRS", 203, 203, kPlc, false, false, false},   // 20261005 ZJH 分步基准拾取
        {BvCmd::FGTH, "FGTH", 202, 202, kPlc, false, false, false},   // 20261005 ZJH 点胶示教
        {BvCmd::FCAR, "FCAR", 101, 101, kPlc, false, false, false},   // 20261005 ZJH 贴合轴注册
        // 20261005 ZJH ---- 目标拍照 ----
        {BvCmd::FTGT, "FTGT",  20,   6, kPlc, true,  true,  true},    // 20261005 ZJH 目标拍照
        {BvCmd::FTGC, "FTGC",  21,  17, kPlc, true,  true,  true},    // 20261005 ZJH 目标候补拍照
        {BvCmd::FTGG, "FTGG",  23,  33, kPlc, false, false, false},   // 20261005 ZJH 取目标像素坐标
        {BvCmd::FGTC, "FGTC",  63,  69, kPlc, false, false, false},   // 20261005 ZJH 单字解析用 63 比（X-39）
        {BvCmd::FCNO, "FCNO",  83,  83, kPlc, true,  false, true},    // 20261005 ZJH 结果块不看合帧开关
        // 20261005 ZJH ---- 对象拍照 ----
        {BvCmd::FOBJ, "FOBJ",  25,   7, kPlc, true,  true,  true},    // 20261005 ZJH 对象拍照
        {BvCmd::FOBC, "FOBC",  26,  18, kPlc, true,  true,  true},    // 20261005 ZJH 对象候补拍照
        {BvCmd::FOBS, "FOBS",  27,  -1, kCmt, false, false, false},   // 20261005 ZJH 无解析分支，单字表也没有
        {BvCmd::FOBG, "FOBG",  28,  36, kPlc, false, false, false},   // 20261005 ZJH 取对象像素坐标
        {BvCmd::FGAP, "FGAP",  24,  16, kPlc, false, false, false},   // 20261005 ZJH 对象相对图像中心
        {BvCmd::FCNT, "FCNT",  51,  15, kPlc, true,  false, true},    // 20261005 ZJH 结果块不看合帧开关
        {BvCmd::FTOC, "FTOC",  99,  99, kPlc, true,  true,  false},   // 20261005 ZJH 目标对象同拍
        // 20261005 ZJH ---- 对位计算 ----
        {BvCmd::FACO, "FACO",  30,  13, kPlc, false, true,  true},    // 20261005 ZJH 只算偏差
        {BvCmd::FALG, "FALG",  31,  14, kPlc, false, true,  true},    // 20261005 ZJH 一次对位
        {BvCmd::FAAL, "FAAL",  32,   8, kPlc, true,  true,  true},    // 20261005 ZJH 自驱闭环对位
        {BvCmd::FVAL, "FVAL",  35,  35, kPlc, true,  true,  false},   // 20261005 ZJH 虚拟自动对位（回复同 FAAL）
        {BvCmd::FAAC, "FAAC",  33,  19, kPlc, true,  true,  true},    // 20261005 ZJH 候补自动对位
        {BvCmd::FXYA, "FXYA",  37,  23, kPlc, true,  true,  true},    // 20261005 ZJH XY+D 自动对位
        {BvCmd::FAHL, "FAHL",  34,  45, kCmt, false, false, false},   // 20261005 ZJH 已注释
        {BvCmd::FABO, "FABO",  36,  48, kCmt, false, false, false},   // 20261005 ZJH 已注释
        {BvCmd::FOLC, "FOLC",  29,  28, kCmt, false, false, false},   // 20261005 ZJH 已注释（单字码 28，与 FALP 的单字 29 不冲突）
        {BvCmd::FAAO, "FAAO",  52,  62, kCmt, false, false, false},   // 20261005 ZJH 已注释
        {BvCmd::FMCO, "FMCO",  94,  94, kPlc, false, false, false},   // 20261005 ZJH 多补偿偏差
        {BvCmd::FALP, "FALP",  38,  29, kPlc, true,  true,  false},   // 20261005 ZJH 拾取（单结果版有合帧分支；结果号版没有，见 BvLink 的结果号回复）
        {BvCmd::FWEL, "FWEL",  60,  70, kPlc, true,  false, false},   // 20261005 ZJH 焊接 XY
        {BvCmd::FSOL, "FSOL",  96,  96, kPlc, true,  false, false},   // 20261005 ZJH 焊接 XYD（单字解析用双字码 96 比，两码相同无害）
        {BvCmd::FGLU, "FGLU", 201, 201, kPlc, false, false, false},   // 20261005 ZJH 点胶
        {BvCmd::FBPF, "FBPF", 301, 301, kPlc, true,  true,  false},   // 20261005 ZJH 折弯预对位
        // 20261005 ZJH ---- 功能 ----
        {BvCmd::FRST, "FRST",   1,   1, kPlc, false, false, true},    // 20261005 ZJH 复位：只写 [码]
        {BvCmd::FCHK, "FCHK",  50,  31, kPlc, false, false, true},    // 20261005 ZJH 特殊握手：只写 [码]
        {BvCmd::FCHB, "FCHB",  57,  32, kPlc, false, true,  false},   // 20261005 ZJH ACF 检测
        {BvCmd::FCHC, "FCHC",  65,  73, kPlc, false, true,  false},   // 20261005 ZJH 候补 ACF 检测
        {BvCmd::FINS, "FINS",  86,  86, kPlc, false, false, false},   // 20261005 ZJH 有无检测
        {BvCmd::FBIS, "FBIS", 100, 100, kCmt, false, false, false},   // 20261005 ZJH 已注释
        {BvCmd::FQRC, "FQRC",  85,  85, kPlc, false, false, false},   // 20261005 ZJH 读 SN
        {BvCmd::FQRI, "FQRI",  97,  97, kPlc, false, false, false},   // 20261005 ZJH 读码
        {BvCmd::FSPE, "FSPE",  68,  77, kPlc, false, false, false},   // 20261005 ZJH 切换曝光
        {BvCmd::FWLD, "FWLD",  53,  38, kPlc, false, false, false},   // 20261005 ZJH 取平台坐标
        {BvCmd::FWDR, "FWDR",  61,  71, kPlc, false, false, false},   // 20261005 ZJH 取旋转半径
        {BvCmd::FGOW, "FGOW",  62,  72, kPlc, true,  false, false},   // 20261005 ZJH 对象平台坐标
        {BvCmd::FGTW, "FGTW",  91,  91, kPlc, true,  false, false},   // 20261005 ZJH 目标平台坐标 + 轴位
        {BvCmd::FAFO, "FAFO",  92,  92, kPlc, false, false, false},   // 20261005 ZJH 目标固定补偿（带轴分支已注释，评审 R5）
        {BvCmd::FGTP, "FGTP",  93,  93, kPlc, true,  false, false},   // 20261005 ZJH 目标像素坐标 + 轴位
        {BvCmd::FCPI, "FCPI",  81,  81, kPlc, false, false, false},   // 20261005 ZJH 切换工位
        // 20261005 ZJH ---- 对位参数 ----
        {BvCmd::FSPC, "FSPC",   5,   4, kPlc, false, false, true},    // 20261005 ZJH 切换产品
        {BvCmd::FGSP, "FGSP",   6,  20, kPlc, false, false, true},    // 20261005 ZJH 取当前产品：[码,R,产品号,辅助号]
        {BvCmd::FSSV, "FSSV",   7,  58, kPlc, false, false, true},    // 20261005 ZJH 保存产品
        {BvCmd::FGAL, "FGAL",  14,  39, kPlc, false, false, true},    // 20261005 ZJH 取精度：BK + ⟨R⟩s
        {BvCmd::FALL, "FALL",  15,  40, kPlc, false, false, true},    // 20261005 ZJH 设精度
        {BvCmd::FGAC, "FGAC",  16,  41, kPlc, false, false, true},    // 20261005 ZJH 取最大次数：[码,R,次数]
        {BvCmd::FALC, "FALC",  17,  42, kPlc, false, false, true},    // 20261005 ZJH 设最大次数
        {BvCmd::FGOF, "FGOF",  18,  50, kPlc, false, false, true},    // 20261005 ZJH 取补偿：BK + ⟨R⟩s
        {BvCmd::FOFS, "FOFS",  19,  51, kPlc, false, false, true},    // 20261005 ZJH 设补偿
        {BvCmd::FGPO, "FGPO",  67,  76, kPlc, false, false, true},    // 20261005 ZJH 取最终偏差：BK + ⟨R⟩s
        {BvCmd::FVAS, "FVAS",  58,  68, kPlc, false, false, false},   // 20261005 ZJH 虚拟 Mark 开关
        {BvCmd::FPEP, "FPEP",  87,  87, kPlc, false, false, false},   // 20261005 ZJH 清空产品
        {BvCmd::FPCP, "FPCP",  88,  88, kPlc, false, false, false},   // 20261005 ZJH 复制产品
        {BvCmd::FPRN, "FPRN",  89,  89, kPlc, false, false, false},   // 20261005 ZJH 重命名产品
        {BvCmd::FCCI, "FCCI", 200, 200, kPlc, false, false, true},    // 20261005 ZJH 复制标定
        {BvCmd::FVPC, "FVPC",  95,  95, kPlc, false, false, false},   // 20261005 ZJH 虚拟位置模式
    };
}

}  // namespace

// 20261031 ZJH 整张指令码表，进程内只建一次
const std::vector<BvCommandInfo>& bvCommandTable() {
    static const std::vector<BvCommandInfo> s_vecTable = buildTable();   // 20261005 ZJH 首次调用时建一次
    return s_vecTable;                                                   // 20261005 ZJH 返回常量引用
}

// 20261031 ZJH 按指令枚举查表项，查不到返回空指针
const BvCommandInfo* bvCommandInfo(BvCmd eCmd) {
    // 20261005 ZJH 未知指令没有表项
    if (eCmd == BvCmd::Unknown) {
        return nullptr;   // 20261005 ZJH 无
    }
    // 20261005 ZJH 线性查（约 75 行）
    for (const BvCommandInfo& info : bvCommandTable()) {
        // 20261005 ZJH 命中即返回
        if (info.eCmd == eCmd) {
            return &info;   // 20261005 ZJH 找到
        }
    }
    return nullptr;   // 20261005 ZJH 表外（不应发生）
}

// 20261031 ZJH 按 PLC 发来的码与寄存器模式反查指令
const BvCommandInfo* bvFindCommandByCode(int nCode, BvRegMode eMode, bool bCompatSingleFgtcDwordCode) {
    // 20261005 ZJH 逐行比对（BV 也是按固定顺序逐条比 m_nCmdVal / m_nVCmdValue；两表各自无重码，先后不影响结果）
    for (const BvCommandInfo& info : bvCommandTable()) {
        int nTableCode = -1;   // 20261005 ZJH 本行在该模式下用来比的码
        // 20261005 ZJH 按模式取码
        switch (eMode) {
            case BvRegMode::DoubleWord:         // 20261031 ZJH 双字模式
                nTableCode = info.nDwordCode;   // 20261005 ZJH 双字比 m_nCmdVal
                break;
            case BvRegMode::SingleWord:         // 20261031 ZJH 单字模式
                nTableCode = info.nWordCode;    // 20261005 ZJH 单字比 m_nVCmdValue
                // 20261005 ZJH X-39 兼容开关：BV 单字解析把 FGTC 拿双字码 63 比（XYD.cpp:12349）
                if (info.eCmd == BvCmd::FGTC && bCompatSingleFgtcDwordCode) {
                    nTableCode = info.nDwordCode;   // 20261005 ZJH 照 BV：收 63、不收 69
                }
                break;
        }
        // 20261005 ZJH 单字表没有的指令（FOBS）不参与比对
        if (nTableCode < 0) {
            continue;   // 20261005 ZJH 跳过
        }
        // 20261005 ZJH 码相等即命中
        if (nTableCode == nCode) {
            return &info;   // 20261005 ZJH 找到
        }
    }
    return nullptr;   // 20261005 ZJH 未知码（如日志里出现过的 230）
}

// 20261031 ZJH 指令完成后要回写的回显码，未知指令或单字表没有时为 −1
int bvEchoCode(BvCmd eCmd, BvRegMode eMode) {
    const BvCommandInfo* pInfo = bvCommandInfo(eCmd);   // 20261005 ZJH 表项
    // 20261005 ZJH 未知指令没有回显码
    if (pInfo == nullptr) {
        return -1;   // 20261005 ZJH 无
    }
    // 20261005 ZJH 双字回 m_nCmdVal、单字回 m_nVCmdValue（单字表没有时为 −1）
    return eMode == BvRegMode::DoubleWord ? pInfo->nDwordCode : pInfo->nWordCode;
}

// 20261031 ZJH 指令的 4 字母名，用于日志与界面
const char* bvCommandName(BvCmd eCmd) {
    const BvCommandInfo* pInfo = bvCommandInfo(eCmd);   // 20261005 ZJH 表项
    // 20261005 ZJH 未知 → 固定字样
    if (pInfo == nullptr) {
        return "UNKNOWN";   // 20261005 ZJH 未知
    }
    return pInfo->pszName;   // 20261005 ZJH 4 字母名
}

}  // namespace quartz::align
