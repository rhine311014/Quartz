// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 3 条）：P 参数解码的实现（接口说明见 BvParamDecode.h）
#include "BvParamDecode.h"
#include <cstddef>            // std::size_t：表下标
#include <cstdlib>            // std::abs：FMCO 数量取绝对值
#include <initializer_list>   // std::initializer_list：指令集合判断

namespace quartz::align {

namespace {

// 20261005 ZJH 简写，表里读着短一点
constexpr BvParamKind kUn = BvParamKind::Unused;             // 20261005 ZJH 不用
constexpr BvParamKind kIx = BvParamKind::Index;              // 20261005 ZJH P−1
constexpr BvParamKind kRw = BvParamKind::Raw;                // 20261005 ZJH 原值
constexpr BvParamKind kPc = BvParamKind::PositionCode;       // 20261005 ZJH 位置码
constexpr BvParamKind kCs = BvParamKind::CandidateStart;     // 20261005 ZJH 起始候补
constexpr BvParamKind kAs = BvParamKind::AlignAfterSearch;   // 20261005 ZJH 拍完即对位码
constexpr BvParamKind kSp = BvParamKind::Special;            // 20261005 ZJH 独立编码

using Row = std::array<BvParamKind, 5>;   // 20261005 ZJH 一条指令 P1..P5 的解码方式

// 20261005 ZJH 每条指令 P1..P5 的解码方式。依据：05 §4.1「PLC 参数」列、03 §1.3.1 不减 1 的例外清单、03 §2 各节。
// P1 范围的指令逐条回源码分发器核过；P2 以后期次的指令按规格表填，标 kSp 的到对应期次再展开
Row rowOf(BvCmd eCmd) {
    switch (eCmd) {  // 20261031 ZJH 按指令分派各参数槽的解码方式
        // 20261005 ZJH ---- 不是 PLC 指令 / 已注释：参数一律不用 ----
        case BvCmd::Unknown:
        case BvCmd::MNPS:  // 20261031 ZJH 视觉主动：读 B+14
        case BvCmd::MMVA:  // 20261031 ZJH 视觉主动：下发轴位
        case BvCmd::MMVR:  // 20261031 ZJH 视觉主动：没有打包函数
        case BvCmd::MPSB:  // 20261031 ZJH 视觉主动：读备用轴位
        case BvCmd::FOBS:  // 20261031 ZJH 无解析分支、单字表也没有，按未知处理
        case BvCmd::FAHL:  // 20261031 ZJH 解析分支已注释
        case BvCmd::FABO:  // 20261031 ZJH 解析分支已注释
        case BvCmd::FOLC:  // 20261031 ZJH 解析分支已注释
        case BvCmd::FAAO:  // 20261031 ZJH 解析分支已注释
        case BvCmd::FBIS:  // 20261031 ZJH 解析分支已注释
            return Row{kUn, kUn, kUn, kUn, kUn};   // 20261005 ZJH 全不用
        // 20261005 ZJH ---- 标定 / 关联 ----
        case BvCmd::FCLB: return Row{kRw, kIx, kUn, kUn, kUn};   // 20261005 ZJH P1 Mark 类型（不减 1），P2 标定号
        case BvCmd::FCBS: return Row{kRw, kIx, kUn, kUn, kUn};   // 20261005 ZJH P1 步骤（不减 1），P2 标定号
        case BvCmd::FCPR: return Row{kIx, kRw, kUn, kUn, kUn};   // 20261005 ZJH P1 标定号，P2 类型（不减 1）
        case BvCmd::FCBP: return Row{kSp, kSp, kSp, kSp, kUn};   // 20261005 ZJH 独立编码（03 §2.40）
        case BvCmd::FDRP: return Row{kRw, kIx, kUn, kUn, kUn};   // 20261005 ZJH P1 角度号（不减 1），P2 扩展号（越界钳 0）
        case BvCmd::FDRS: return Row{kRw, kIx, kRw, kIx, kUn};   // 20261005 ZJH P1 功能，P2 位置（5=全部），P3 角度号，P4 扩展号（钳 0）
        case BvCmd::FGTH: return Row{kIx, kIx, kIx, kUn, kUn};   // 20261005 ZJH P1 位置，P2 起始模板，P3 扩展号（钳 0）
        case BvCmd::FCAR: return Row{kRw, kRw, kUn, kUn, kUn};   // 20261005 ZJH P1 / P2 都是类型码
        // 20261005 ZJH ---- 目标拍照 ----
        case BvCmd::FTGT: return Row{kPc, kIx, kIx, kAs, kUn};   // 20261005 ZJH 位置码、多目标号（钳 [0,8)）、扩展号、拍完即对位
        case BvCmd::FTGC: return Row{kPc, kCs, kIx, kIx, kAs};   // 20261005 ZJH 位置码、起始候补、多目标号、扩展号、拍完即对位
        case BvCmd::FTGG: return Row{kIx, kUn, kUn, kUn, kUn};   // 20261005 ZJH 位置
        case BvCmd::FGTC: return Row{kIx, kCs, kUn, kUn, kUn};   // 20261005 ZJH 位置、模板
        case BvCmd::FCNO: return Row{kPc, kUn, kUn, kUn, kUn};   // 20261005 ZJH 位置码
        // 20261005 ZJH ---- 对象拍照 ----
        case BvCmd::FOBJ: return Row{kPc, kUn, kIx, kAs, kUn};   // 20261005 ZJH 位置码、P2 已无作用、扩展号、拍完即对位
        case BvCmd::FOBC: return Row{kPc, kCs, kIx, kIx, kAs};   // 20261005 ZJH 同 FTGC
        case BvCmd::FOBG: return Row{kIx, kUn, kUn, kUn, kUn};   // 20261005 ZJH 位置（分发器 2982 减 1）
        case BvCmd::FGAP: return Row{kIx, kIx, kUn, kUn, kUn};   // 20261005 ZJH 位置、模板（两者都减 1）
        case BvCmd::FCNT: return Row{kPc, kUn, kUn, kUn, kUn};   // 20261005 ZJH 位置码
        case BvCmd::FTOC: return Row{kSp, kSp, kUn, kUn, kUn};   // 20261005 ZJH 独立编码（03 §2.48）
        // 20261005 ZJH ---- 对位计算 ----
        case BvCmd::FACO:
        case BvCmd::FALG:  // 20261031 ZJH 与 FACO 同一套参数解法
        case BvCmd::FAAL:  // 20261031 ZJH 与 FACO 同一套参数解法
        case BvCmd::FVAL:  // 20261031 ZJH 与 FACO 同一套参数解法
            return Row{kIx, kIx, kIx, kUn, kUn};   // 20261005 ZJH 补偿号、多目标号或下料补偿号、扩展号或目标固定补偿号（bvDecodeAlignFamily）
        case BvCmd::FAAC:  // 20261031 ZJH 带起始候补的对位
        case BvCmd::FXYA:  // 20261031 ZJH 与 FAAC 同一套参数解法
            return Row{kIx, kCs, kIx, kIx, kUn};   // 20261005 ZJH 补偿号、起始候补、多目标 / 下料、扩展 / 目标固定
        case BvCmd::FMCO: return Row{kRw, kUn, kUn, kUn, kUn};   // 20261005 ZJH 补偿个数（不减 1，<1 取绝对值）
        case BvCmd::FALP: return Row{kIx, kSp, kUn, kUn, kUn};   // 20261005 ZJH 补偿号；P2 <100 扩展号、≥100 多吸头模式（05 §5.4）
        case BvCmd::FWEL:  // 20261031 ZJH 与 FSOL 同一套参数解法
        case BvCmd::FSOL:  // 20261031 ZJH 补偿号加起始模板
            return Row{kIx, kIx, kUn, kUn, kUn};   // 20261005 ZJH 补偿号、起始模板
        case BvCmd::FGLU: return Row{kIx, kSp, kSp, kUn, kUn};   // 20261005 ZJH 胶路补偿号；P2≤0→1、P3∉1..5→3 后再用
        case BvCmd::FBPF: return Row{kIx, kRw, kIx, kSp, kUn};   // 20261005 ZJH 起始模板、模式 0..3、补偿号、折弯平台号
        // 20261005 ZJH ---- 功能 ----
        case BvCmd::FRST: return Row{kUn, kUn, kUn, kUn, kUn};   // 20261005 ZJH 无参数
        case BvCmd::FCHK: return Row{kRw, kUn, kUn, kUn, kUn};   // 20261005 ZJH P1 必须是 10（不减 1）
        case BvCmd::FCHB: return Row{kPc, kCs, kUn, kUn, kUn};   // 20261005 ZJH 位置码、起始候补
        case BvCmd::FCHC: return Row{kPc, kIx, kIx, kUn, kUn};   // 20261005 ZJH 位置码、起始候补 s、终止候补 e
        case BvCmd::FINS: return Row{kRw, kPc, kUn, kUn, kUn};   // 20261005 ZJH P1 相机类型（不减 1）、位置码
        case BvCmd::FQRC: return Row{kUn, kUn, kUn, kUn, kUn};   // 20261005 ZJH 无参数
        case BvCmd::FQRI: return Row{kIx, kCs, kUn, kUn, kUn};   // 20261005 ZJH 位置、模板（10 = 沿用上次成功）
        case BvCmd::FSPE: return Row{kRw, kPc, kIx, kUn, kUn};   // 20261005 ZJH P1 类型（不减 1）、位置码、候补
        case BvCmd::FWLD: return Row{kRw, kIx, kUn, kUn, kUn};   // 20261005 ZJH P1 类型（不减 1）、Mark
        case BvCmd::FWDR: return Row{kRw, kIx, kUn, kUn, kUn};   // 20261005 ZJH P1 类型（不减 1）、Mark（P2=5 用全部）
        case BvCmd::FGOW: return Row{kIx, kCs, kUn, kUn, kUn};   // 20261005 ZJH 位置、模板
        case BvCmd::FGTW: return Row{kPc, kSp, kSp, kSp, kUn};   // 20261005 ZJH 位置码；其余跨 PC 目标字段（P2 期次）
        case BvCmd::FGTP: return Row{kPc, kSp, kSp, kSp, kUn};   // 20261005 ZJH 同 FGTW
        case BvCmd::FAFO: return Row{kRw, kPc, kIx, kIx, kUn};   // 20261005 ZJH 步骤 0/1/2、位置码、补偿号、扩展号
        case BvCmd::FCPI: return Row{kRw, kUn, kUn, kUn, kUn};   // 20261005 ZJH 工位号（不减 1）
        // 20261005 ZJH ---- 对位参数 ----
        case BvCmd::FSPC: return Row{kIx, kIx, kUn, kUn, kUn};   // 20261005 ZJH 产品号（大小品种时 P2 小品种）
        case BvCmd::FGSP: return Row{kUn, kUn, kUn, kUn, kUn};   // 20261005 ZJH 无参数
        case BvCmd::FSSV: return Row{kIx, kIx, kUn, kUn, kUn};   // 20261005 ZJH 产品号（P1=0 → −1 表示当前产品）
        case BvCmd::FGAL: return Row{kRw, kUn, kUn, kUn, kUn};   // 20261005 ZJH 精度类型（未使用）
        case BvCmd::FALL: return Row{kRw, kUn, kUn, kUn, kUn};   // 20261005 ZJH 类型（未使用；寄存器版 P2–P4 置 0）
        case BvCmd::FGAC: return Row{kUn, kUn, kUn, kUn, kUn};   // 20261005 ZJH 无参数
        case BvCmd::FALC: return Row{kRw, kUn, kUn, kUn, kUn};   // 20261005 ZJH 次数（不减 1）
        case BvCmd::FGOF: return Row{kIx, kUn, kUn, kUn, kUn};   // 20261005 ZJH 补偿号（−1 回基础补偿）
        case BvCmd::FOFS: return Row{kIx, kUn, kUn, kUn, kUn};   // 20261005 ZJH 补偿号（寄存器版只读 P1）
        case BvCmd::FGPO: return Row{kUn, kUn, kUn, kUn, kUn};   // 20261005 ZJH 无参数
        case BvCmd::FVAS: return Row{kRw, kUn, kUn, kUn, kUn};   // 20261005 ZJH 开关 0 / 1（不减 1）
        case BvCmd::FPEP:  // 20261031 ZJH 产品管理类，参数各自独立编码
        case BvCmd::FPCP:  // 20261031 ZJH 产品管理类，参数各自独立编码
        case BvCmd::FPRN:  // 20261031 ZJH 产品管理类，参数各自独立编码
            return Row{kSp, kSp, kSp, kSp, kUn};   // 20261005 ZJH 产品管理（P2 期次）
        case BvCmd::FCCI: return Row{kIx, kIx, kUn, kUn, kUn};   // 20261005 ZJH 源、目的
        case BvCmd::FVPC: return Row{kRw, kRw, kUn, kUn, kUn};   // 20261005 ZJH 对象模式、目标模式 0..4（越界钳 0）
    }
    return Row{kUn, kUn, kUn, kUn, kUn};   // 20261005 ZJH 兜底（已全覆盖）
}

// 20261005 ZJH eCmd 是否在列表里
bool isOneOf(BvCmd eCmd, std::initializer_list<BvCmd> lst) {
    // 20261005 ZJH 逐个比
    for (BvCmd e : lst) {
        // 20261005 ZJH 命中
        if (e == eCmd) {
            return true;   // 20261005 ZJH 在
        }
    }
    return false;   // 20261005 ZJH 不在
}

// 20261005 ZJH 往集合里追加 [nFrom, nFrom+nCount)
void appendRange(std::vector<int>* pVec, int nFrom, int nCount) {
    // 20261005 ZJH 依次追加（nCount ≤ 0 时什么都不加，与 BV 的 for 循环一致）
    for (int i = 0; i < nCount; ++i) {
        pVec->push_back(nFrom + i);   // 20261005 ZJH 一个位置
    }
}

// 20261005 ZJH 2VS4 虚拟模式表：模式 0..3 → 两个位置；nBase=4 是目标侧（4..7）、0 是对象侧（0..3）
bool virtualPair(int nMode, int nBase, std::vector<int>* pVec) {
    // 20261005 ZJH 0→{b,b+1}、1→{b+2,b+3}、2→{b,b+2}、3→{b+1,b+3}（VA.cpp 14203-14242）
    switch (nMode) {
        case 0: pVec->assign({nBase, nBase + 1}); return true;       // 20261005 ZJH 前一对
        case 1: pVec->assign({nBase + 2, nBase + 3}); return true;   // 20261005 ZJH 后一对
        case 2: pVec->assign({nBase, nBase + 2}); return true;       // 20261005 ZJH 隔一取
        case 3: pVec->assign({nBase + 1, nBase + 3}); return true;   // 20261005 ZJH 隔一取（错位）
        default: return false;                                       // 20261005 ZJH 非法模式值（BV return FALSE、不回复）
    }
}

}  // namespace

// 20261031 ZJH 查某条指令第 nSlot 个参数（1 到 5）的解码方式
BvParamKind bvParamKind(BvCmd eCmd, int nSlot) {
    // 20261005 ZJH 槽号只有 1..5
    if (nSlot < 1 || nSlot > 5) {
        return BvParamKind::Unused;   // 20261005 ZJH 越界当不用
    }
    return rowOf(eCmd)[static_cast<std::size_t>(nSlot - 1)];   // 20261005 ZJH 查表
}

// 20261031 ZJH 多目标号钳到合法范围
int bvClampMultiTarget(int nIndex) {
    // 20261005 ZJH 越出 [0, 8) 归 0（VA.cpp:1955-1958 / 3198-3201）
    return (nIndex < 0 || nIndex >= kBvMultiTargetMax) ? 0 : nIndex;
}

// 20261031 ZJH 扩展号钳到 0 到 nMaxNum
int bvClampExtension(int nIndex, int nMaxNum) {
    // 20261005 ZJH 越出 [0, MaxNum] 归 0（FDRP / FDRS / FGTH）
    return (nIndex < 0 || nIndex > nMaxNum) ? 0 : nIndex;
}

// 20261031 ZJH 虚拟位置模式钳到 0 到 4
int bvClampFvpcMode(int nMode) {
    // 20261005 ZJH 越出 0..4 归 0
    return (nMode < 0 || nMode > 4) ? 0 : nMode;
}

// 20261031 ZJH FGLU 的 P2 规整
int bvFgluP2(int nRaw) {
    // 20261005 ZJH P2 ≤ 0 改为 1
    return nRaw <= 0 ? 1 : nRaw;
}

// 20261031 ZJH FGLU 的 P3 规整
int bvFgluP3(int nRaw) {
    // 20261005 ZJH P3 不在 1..5 改为 3
    return (nRaw < 1 || nRaw > 5) ? 3 : nRaw;
}

// 20261031 ZJH FMCO 的补偿个数规整
int bvFmcoCount(int nRaw) {
    // 20261005 ZJH P1 < 1 取绝对值（P1=0 仍是 0：BV 回「成功、0 组」，X-51 照抄）
    return nRaw < 1 ? std::abs(nRaw) : nRaw;
}

// 20261031 ZJH 起始候补按规则 S 解码
BvCandidateStart bvDecodeCandidateStart(int nRaw) {
    BvCandidateStart out;           // 20261005 ZJH 结果，缺省从 0 起
    const int nIdx = nRaw - 1;      // 20261005 ZJH P−1
    // 20261005 ZJH [0,5) 取它本身
    if (nIdx >= 0 && nIdx < kBvCandidateNum) {
        out.nIndex = nIdx;          // 20261005 ZJH 指定起始候补
    } else if (nIdx == 9) {         // 20261031 ZJH P−1 等于 9（PLC 发 10）
        // 20261005 ZJH PLC 发 10：用该位置上次成功的模板号
        out.bUseLastSuccess = true;   // 20261005 ZJH 交引擎查
    }
    // 20261005 ZJH 其它值：取 0（out 缺省）
    return out;   // 20261005 ZJH 返回
}

// 20261031 ZJH 拍完即对位的参数解码：按取值区间分绝对 / 相对 / 不对位
BvAlignAfterSearch bvDecodeAlignAfterSearch(int v, bool bEnabled) {
    BvAlignAfterSearch out;   // 20261005 ZJH 缺省不对位
    // 20261005 ZJH 选项关：不论 v 是多少都不对位（VA.cpp:1852-1867 包在 EnableAlignAfterSearch 里）
    if (!bEnabled) {
        return out;   // 20261005 ZJH 不对位
    }
    // 20261005 ZJH 1..99：绝对目标，补偿号 v−1
    if (v >= 1 && v <= 99) {
        out.eType = BvAlignAfterSearchType::Absolute;   // 20261005 ZJH m_nAlignType = 1
        out.nOffsetIndex = v - 1;                       // 20261005 ZJH 补偿号
    } else if (v > 100) {  // 20261031 ZJH 大于 100 走相对偏差
        // 20261005 ZJH >100：相对偏差，补偿号 v−101
        out.eType = BvAlignAfterSearchType::Relative;   // 20261005 ZJH m_nAlignType = 2
        out.nOffsetIndex = v - 101;                     // 20261005 ZJH 补偿号
    }
    // 20261005 ZJH 0、100、负数：不对位（out 缺省）
    return out;   // 20261005 ZJH 返回
}

// 20261031 ZJH 位置码展开成位置下标集合，按指令族与选项取法不同
BvPositionError bvDecodePositionCode(BvCmd eCmd, int nP1, const BvPositionOptions& opts, BvPositionSet* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return BvPositionError::NotSupported;   // 20261005 ZJH 无处写结果
    }
    pOut->vecPos.clear();         // 20261005 ZJH 清空结果
    pOut->nDistanceIndex = 0;     // 20261005 ZJH 缺省不置距离索引
    const int nCode = nP1 - 1;                    // 20261005 ZJH 码 = P1−1
    const int nN = opts.nPositionNum;             // 20261005 ZJH 位置数 N
    const int nHalf = nN / 2;                     // 20261005 ZJH N/2（整除）
    const int nQuarter = nN / 4;                  // 20261005 ZJH N/4（整除）
    // 20261005 ZJH 目标族与对象族（码 11 / 19 / 20 / 21 / 22 的取法按族不同）
    const bool bTargetFamily = isOneOf(eCmd, {BvCmd::FTGT, BvCmd::FTGC, BvCmd::FCNO, BvCmd::FGTW, BvCmd::FGTP});
    const bool bObjectFamily = isOneOf(eCmd, {BvCmd::FOBJ, BvCmd::FOBC});  // 20261031 ZJH 对象拍照族

    // 20261005 ZJH 码 0–3：单个位置 {码}
    if (nCode >= 0 && nCode <= 3) {
        // 20261005 ZJH FGTP 不支持（03 §2.43）
        if (!isOneOf(eCmd, {BvCmd::FTGT, BvCmd::FTGC, BvCmd::FOBJ, BvCmd::FOBC, BvCmd::FCNO, BvCmd::FCNT,
                            BvCmd::FGTW, BvCmd::FSPE, BvCmd::FCHB, BvCmd::FCHC, BvCmd::FINS})) {
            return BvPositionError::NotSupported;   // 20261005 ZJH 参数错误
        }
        pOut->vecPos.push_back(nCode);   // 20261005 ZJH 单个位置（不核 < N，下游搜索时才失败）
        return BvPositionError::Ok;      // 20261005 ZJH 成功
    }
    // 20261005 ZJH 码 4：全部 [0, N)
    if (nCode == 4) {
        // 20261005 ZJH 支持的指令
        if (!isOneOf(eCmd, {BvCmd::FTGT, BvCmd::FTGC, BvCmd::FOBJ, BvCmd::FOBC, BvCmd::FCNO, BvCmd::FCNT,
                            BvCmd::FGTW, BvCmd::FGTP, BvCmd::FSPE, BvCmd::FCHB, BvCmd::FCHC})) {
            return BvPositionError::NotSupported;   // 20261005 ZJH 参数错误
        }
        appendRange(&pOut->vecPos, 0, nN);   // 20261005 ZJH 0..N−1
        return BvPositionError::Ok;          // 20261005 ZJH 成功
    }
    // 20261005 ZJH 码 9、10：单个位置 码−7（即 2、3）
    if (nCode == 9 || nCode == 10) {
        // 20261005 ZJH 只有 FTGT、FTGC
        if (!isOneOf(eCmd, {BvCmd::FTGT, BvCmd::FTGC})) {
            return BvPositionError::NotSupported;   // 20261005 ZJH 参数错误
        }
        pOut->vecPos.push_back(nCode - 7);   // 20261005 ZJH 2 或 3
        return BvPositionError::Ok;          // 20261005 ZJH 成功
    }
    // 20261005 ZJH 码 11：目标族后半、对象族前半（各有虚拟模式）；FCNT / FCHB / FCHC 前半；FAFO 按步骤
    if (nCode == 11) {
        // 20261005 ZJH 目标族
        if (bTargetFamily) {
            // 20261005 ZJH 点胶平台上的 FTGC 取前半
            if (eCmd == BvCmd::FTGC && opts.bDispensingPlatform) {
                appendRange(&pOut->vecPos, 0, nHalf);   // 20261005 ZJH 前半
                return BvPositionError::Ok;             // 20261005 ZJH 成功
            }
            // 20261005 ZJH 目标虚拟模式启用：按模式取 {4..7} 里的两个
            if (opts.nTargetVirtualMode >= 0) {
                // 20261005 ZJH 模式非法：BV return FALSE、不回复
                if (!virtualPair(opts.nTargetVirtualMode, 4, &pOut->vecPos)) {
                    return BvPositionError::BadVirtualMode;   // 20261005 ZJH 非法模式
                }
                return BvPositionError::Ok;   // 20261005 ZJH 成功
            }
            appendRange(&pOut->vecPos, nHalf, nN - nHalf);   // 20261005 ZJH 后半 [N/2, N)
            return BvPositionError::Ok;                      // 20261005 ZJH 成功
        }
        // 20261005 ZJH 对象族
        if (bObjectFamily) {
            // 20261005 ZJH 对象虚拟模式启用：按模式取 {0..3} 里的两个
            if (opts.nObjectVirtualMode >= 0) {
                // 20261005 ZJH 模式非法：BV return FALSE、不回复
                if (!virtualPair(opts.nObjectVirtualMode, 0, &pOut->vecPos)) {
                    return BvPositionError::BadVirtualMode;   // 20261005 ZJH 非法模式
                }
                return BvPositionError::Ok;   // 20261005 ZJH 成功
            }
            appendRange(&pOut->vecPos, 0, nHalf);   // 20261005 ZJH 前半 [0, N/2)
            return BvPositionError::Ok;             // 20261005 ZJH 成功
        }
        // 20261005 ZJH FCNT、FCHB、FCHC：前半
        if (isOneOf(eCmd, {BvCmd::FCNT, BvCmd::FCHB, BvCmd::FCHC})) {
            appendRange(&pOut->vecPos, 0, nHalf);   // 20261005 ZJH 前半
            return BvPositionError::Ok;             // 20261005 ZJH 成功
        }
        // 20261005 ZJH FAFO：目标步后半、对象步前半
        if (eCmd == BvCmd::FAFO) {
            // 20261005 ZJH 按步骤取半
            if (opts.bFafoTargetStep) {
                appendRange(&pOut->vecPos, nHalf, nN - nHalf);   // 20261005 ZJH 后半
            } else {                      // 20261031 ZJH 对象步取前半
                appendRange(&pOut->vecPos, 0, nHalf);            // 20261005 ZJH 前半
            }
            return BvPositionError::Ok;   // 20261005 ZJH 成功
        }
        return BvPositionError::NotSupported;   // 20261005 ZJH 其它指令不支持码 11
    }
    // 20261005 ZJH 码 12：后半（只有 FCHB）
    if (nCode == 12) {
        // 20261005 ZJH 只有 FCHB
        if (eCmd != BvCmd::FCHB) {
            return BvPositionError::NotSupported;   // 20261005 ZJH 参数错误
        }
        appendRange(&pOut->vecPos, nHalf, nN - nHalf);   // 20261005 ZJH 后半
        return BvPositionError::Ok;                      // 20261005 ZJH 成功
    }
    // 20261005 ZJH 码 14–17：单个位置 码−10（即 4–7）
    if (nCode >= 14 && nCode <= 17) {
        // 20261005 ZJH 只有 FTGT、FTGC、FGTW、FGTP
        if (!isOneOf(eCmd, {BvCmd::FTGT, BvCmd::FTGC, BvCmd::FGTW, BvCmd::FGTP})) {
            return BvPositionError::NotSupported;   // 20261005 ZJH 参数错误
        }
        pOut->vecPos.push_back(nCode - 10);   // 20261005 ZJH 4..7
        return BvPositionError::Ok;           // 20261005 ZJH 成功
    }
    // 20261005 ZJH 码 19：目标 {N/2 … N/2+N/4−1}；对象 [0, N/4)；FSPE 按类型取半
    if (nCode == 19) {
        // 20261005 ZJH 目标侧（FTGT / FTGC）：FTGT 置目标距离索引 19。
        // 20261006 ZJH P2-2b 评审 m7：FTGC 不置——BV FTGC 执行体只把 m_nCheckTargetDistanceIndex 清 0（VA:16030 / 16269），码 19 分支不赋值（16203-16224）
        if (eCmd == BvCmd::FTGT || eCmd == BvCmd::FTGC) {
            appendRange(&pOut->vecPos, nHalf, nQuarter);                // 20261005 ZJH 后半的前四分之一
            pOut->nDistanceIndex = (eCmd == BvCmd::FTGT) ? 19 : 0;      // 20261005 ZJH m_nCheckTargetDistanceIndex = 19（只有 FTGT）
            return BvPositionError::Ok;                                 // 20261005 ZJH 成功
        }
        // 20261005 ZJH 对象侧（FOBJ / FOBC）：FOBJ 置对象距离索引 19，FOBC 不置
        if (bObjectFamily) {
            appendRange(&pOut->vecPos, 0, nQuarter);   // 20261005 ZJH 前四分之一
            pOut->nDistanceIndex = (eCmd == BvCmd::FOBJ) ? 19 : 0;   // 20261005 ZJH 只有 FOBJ 置
            return BvPositionError::Ok;                // 20261005 ZJH 成功
        }
        // 20261005 ZJH FSPE：类型 0 取后半、类型 1 取前半
        if (eCmd == BvCmd::FSPE) {
            // 20261005 ZJH 按类型
            if (opts.nFspeType == 0) {
                appendRange(&pOut->vecPos, nHalf, nN - nHalf);   // 20261005 ZJH 后半（目标）
                return BvPositionError::Ok;                      // 20261005 ZJH 成功
            }
            if (opts.nFspeType == 1) {  // 20261031 ZJH 类型 1 取前半
                appendRange(&pOut->vecPos, 0, nHalf);            // 20261005 ZJH 前半（对象）
                return BvPositionError::Ok;                      // 20261005 ZJH 成功
            }
            return BvPositionError::NotSupported;   // 20261005 ZJH 其它类型
        }
        return BvPositionError::NotSupported;   // 20261005 ZJH 其它指令不支持码 19
    }
    // 20261005 ZJH 码 20：目标 {N/2+N/4 … N−1}；对象 {N/4 … N/4+N/4−1}（VA.cpp 14300-14311、20193-20203）
    if (nCode == 20) {
        // 20261005 ZJH 目标侧：FTGT 置目标距离索引 20（20261006 ZJH P2-2b 评审 m7：FTGC 不置，同码 19）
        if (eCmd == BvCmd::FTGT || eCmd == BvCmd::FTGC) {
            appendRange(&pOut->vecPos, nHalf + nQuarter, nQuarter);   // 20261005 ZJH 后半的后四分之一
            pOut->nDistanceIndex = (eCmd == BvCmd::FTGT) ? 20 : 0;    // 20261005 ZJH 目标距离索引（只有 FTGT）
            return BvPositionError::Ok;                               // 20261005 ZJH 成功
        }
        // 20261005 ZJH 对象侧：FOBJ 置对象距离索引 20
        if (bObjectFamily) {
            appendRange(&pOut->vecPos, nQuarter, nQuarter);           // 20261005 ZJH 前半的后四分之一
            pOut->nDistanceIndex = (eCmd == BvCmd::FOBJ) ? 20 : 0;    // 20261005 ZJH 只有 FOBJ 置
            return BvPositionError::Ok;                               // 20261005 ZJH 成功
        }
        return BvPositionError::NotSupported;   // 20261005 ZJH 其它指令不支持码 20
    }
    // 20261005 ZJH 码 21 / 22：目标 {4,6} / {5,7}，对象 {0,2} / {1,3}（只有 FTGC、FOBC）
    if (nCode == 21 || nCode == 22) {
        // 20261005 ZJH FTGC：目标侧
        if (eCmd == BvCmd::FTGC) {
            pOut->vecPos = (nCode == 21) ? std::vector<int>{4, 6} : std::vector<int>{5, 7};   // 20261005 ZJH 目标对
            return BvPositionError::Ok;                                                       // 20261005 ZJH 成功
        }
        // 20261005 ZJH FOBC：对象侧
        if (eCmd == BvCmd::FOBC) {
            pOut->vecPos = (nCode == 21) ? std::vector<int>{0, 2} : std::vector<int>{1, 3};   // 20261005 ZJH 对象对
            return BvPositionError::Ok;                                                       // 20261005 ZJH 成功
        }
        return BvPositionError::NotSupported;   // 20261005 ZJH 其它指令不支持
    }
    // 20261005 ZJH 码 ≥ 256：掩码，m = 码 − 255 = P1 − 256，第 i 位为 1 就含位置 i（i < N）
    if (nCode >= kBvPositionMaskBase) {
        // 20261005 ZJH 支持掩码的指令
        if (!isOneOf(eCmd, {BvCmd::FTGT, BvCmd::FTGC, BvCmd::FOBJ, BvCmd::FOBC, BvCmd::FCNO, BvCmd::FCNT,
                            BvCmd::FSPE, BvCmd::FCBP})) {
            return BvPositionError::NotSupported;   // 20261005 ZJH 参数错误
        }
        const int nMask = nCode - (kBvPositionMaskBase - 1);   // 20261005 ZJH m = 码 − 255
        // 20261005 ZJH 逐位检查（位置号 < N，且不超过 int 位宽）
        for (int i = 0; i < nN && i < 31; ++i) {
            const int nBit = 1 << i;   // 20261005 ZJH 第 i 位
            // 20261005 ZJH 该位为 1 就含位置 i
            if ((nMask & nBit) == nBit) {
                pOut->vecPos.push_back(i);   // 20261005 ZJH 收一个位置
            }
        }
        return BvPositionError::Ok;   // 20261005 ZJH 成功
    }
    return BvPositionError::NotSupported;   // 20261005 ZJH 其它码：eCmdParamIsError（BV 多数不回复）
}

// 20261031 ZJH 对位族指令的参数解码：按系统与平台选项决定各槽的含义
bool bvDecodeAlignFamily(BvCmd eCmd, const std::array<int, 5>& anP, const BvAlignFamilyOptions& opts, BvAlignFamilyParams* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return false;   // 20261005 ZJH 无处写
    }
    BvAlignFamilyParams out;                       // 20261005 ZJH 结果（缺省值见结构体）
    out.nMultiTargetIndex = opts.nPrevMultiTargetIndex;   // 20261005 ZJH 多目标关时沿用旧值（BV 成员不被改写）
    out.nOffsetIndex = bvParamIndex(anP[0]);       // 20261005 ZJH 补偿号 = P1−1（P1=0 → −1 = 只用基础补偿）
    // 20261005 ZJH FACO / FALG / FAAL / FVAL：P2 多目标或下料、P3 扩展或目标固定
    if (isOneOf(eCmd, {BvCmd::FACO, BvCmd::FALG, BvCmd::FAAL, BvCmd::FVAL})) {
        // 20261005 ZJH P2：多目标开 → 多目标号；否则 → 下料补偿号
        if (opts.bMultiTarget) {
            out.nMultiTargetIndex = bvParamIndex(anP[1]);   // 20261005 ZJH 多目标号（下面统一钳位）
        } else {  // 20261031 ZJH 多目标关：P2 是下料补偿号
            out.nBenchOffsetIndex = bvParamIndex(anP[1]);   // 20261005 ZJH 下料补偿号
        }
        // 20261005 ZJH P3：多扩展开 → 扩展号（FAAL / FVAL 还要 AlignExProduct）；否则 → 目标固定补偿号
        if (opts.bMultiCalibExtension) {
            const bool bNeedExProduct = (eCmd == BvCmd::FAAL || eCmd == BvCmd::FVAL);   // 20261005 ZJH 寄存器协议下的额外条件
            // 20261005 ZJH 条件满足才取扩展号；不满足时扩展号与目标固定号都留缺省 0（VA.cpp 3399-3406）
            if (!bNeedExProduct || opts.bAlignExProduct) {
                out.nExProductIndex = bvParamIndex(anP[2]);   // 20261005 ZJH 扩展号
            }
        } else {  // 20261031 ZJH 多扩展关：P3 是目标固定补偿号
            out.nTarFixOffsetIndex = bvParamIndex(anP[2]);    // 20261005 ZJH 目标固定补偿号
        }
    } else if (eCmd == BvCmd::FAAC || eCmd == BvCmd::FXYA) {  // 20261031 ZJH 带起始候补的两条对位指令
        // 20261005 ZJH FAAC / FXYA：P2 起始候补，P3 多目标或下料（下料缺省 −1），P4 扩展或目标固定
        out.nStartCandidate = bvParamIndex(anP[1]);   // 20261005 ZJH 起始候补 = P2−1
        out.nBenchOffsetIndex = -1;                   // 20261005 ZJH 下料补偿缺省 −1（VA.cpp:3582）
        // 20261005 ZJH P3：多目标开 → 多目标号；否则 → 下料补偿号
        if (opts.bMultiTarget) {
            out.nMultiTargetIndex = bvParamIndex(anP[2]);   // 20261005 ZJH 多目标号
        } else {  // 20261031 ZJH 多目标关：P3 是下料补偿号
            out.nBenchOffsetIndex = bvParamIndex(anP[2]);   // 20261005 ZJH 下料补偿号
        }
        // 20261005 ZJH P4：多扩展开 → 扩展号（两种协议都要 AlignExProduct）；否则 → 目标固定补偿号
        if (opts.bMultiCalibExtension) {
            // 20261005 ZJH 需要 AlignExProduct
            if (opts.bAlignExProduct) {
                out.nExProductIndex = bvParamIndex(anP[3]);   // 20261005 ZJH 扩展号
            }
        } else {  // 20261031 ZJH 多扩展关：P4 是目标固定补偿号
            out.nTarFixOffsetIndex = bvParamIndex(anP[3]);    // 20261005 ZJH 目标固定补偿号
        }
        // 20261005 ZJH FXYA：解析出的下料补偿号与目标固定补偿号被丢弃（03 §2.20、VA.cpp:3902）
        if (eCmd == BvCmd::FXYA) {
            out.bBenchAndTarFixUsed = false;   // 20261005 ZJH 执行体不用这两个号
        }
    } else {            // 20261031 ZJH 其它指令不属于对位族
        return false;   // 20261005 ZJH 不是对位族
    }
    out.nMultiTargetIndex = bvClampMultiTarget(out.nMultiTargetIndex);   // 20261005 ZJH 无论开没开，都对当前值钳 [0,8)
    *pOut = out;   // 20261005 ZJH 写出
    return true;   // 20261005 ZJH 成功
}

}  // namespace quartz::align
