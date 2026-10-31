// 20261006 ZJH BetterVision 对位复刻 P2-3：虚拟对象 Mark 与位置虚拟的引擎接线——FVAS / FVPC 两条指令、虚拟对象示教（界面在 P2-5）、
// 位置虚拟的实拍子集与补角点、虚拟对象 Mark 的回放、对位工具里锁存的两项参数（D-149）。
// 规格：02 §2.5.1（分派）、§2.5.5（按产品尺寸补虚拟角点）、§2.5.6（虚拟对象 Mark）、§2.3.12（标定后的虚拟位置拷贝）；
//       03 §1.4（码 11）、§1.7（虚拟位置模式）、§2.17（X-33）、§2.26 FVAS、§2.45 FVPC；08 §4.4.2（计算虚拟对象位置对话框）；
//       10 章 S-PIX-09、S-NUM-10、S-REG-05、X-26、X-33。
// 源：vsXYDVisionAlign.cpp（下称 VA）5423-5440 / 67004-67110（FVAS）、5519-5544 / 30035-30227（FVPC）、41666（读产品尺寸）、
//     38360-38662（FVOJ 拍虚拟对象）、38667-38790（SetAndSaveVirtualMarkOffset）、20936-21230（单相机 FOBJ）；
//     vsBaseVisionAlign.cpp（下称 BVA）38502-38523（求偏移前设扩展号）、40445-40470（SetCurProductVirtualAln）；
//     vsBaseAlignTool.cpp（下称 BAT）24074-24457（求偏移）、24480-24632（回放）、26581-26644（a0）；vsAlignTool_FVAL.cpp（下称 FV）961-1031（手输偏移）；
//     DlgCalcuVirtualObject.cpp 1140-1230（对话框：拍对象前 SetDefaultObjectSearchMarkPos、拍虚拟对象前 SetDefaultVirtualObjectSearchMarkPos）。
//
// 已登记的偏离（差异登记表「P2-3 虚拟」一节）：D-149 FVAS / FVPC 尺寸只落盘、对位工具重载才换（照 BV，修正开关 bApplyVirtualParamsNow）；
//   D-150 FVPC 读尺寸失败回 FVPC 自己的失败、品种不改（X-26）；D-152 实拍子集越出位置数按没开；D-153 分派 / Case3 参数 / 回放失败记码；
//   D-154 示教的取图、曝光、换算失败、扩展号越界。
// 20261007 ZJH 评审修正（差异登记表「P2-3 评审修正」一节）：界面改品种后重载对位工具（reloadToolParams，D-149 订正）；位置虚拟只在 8 位生效、
//   否则两侧都按没开（D-152 订正，含标定虚拟拷贝 R-103 订正）；存偏移的扩展号越界一项不写、回失败（D-154 ④ 订正）。
#include "AlignEngine.h"
#include "AlignOutput.h"            // absoluteBaseAxisIndex：a0 的下标（含位置虚拟的取法）
#include "AlignPixelToPlatform.h"   // imageToPlatformSlot：示教求偏移的像素 → 平台
#include "AlignVirtual.h"           // 虚拟对象求偏移 / 回放、位置虚拟实拍子集 / 补角点
#include <QCoreApplication>         // QCoreApplication::translate：报错在产生处翻译
#include <algorithm>                // std::max
#include <array>                    // 实拍的两个位置、两组产品尺寸
#include <vector>                   // 点列、偏移表

namespace quartz::align {

namespace {

// 20261006 ZJH 数学库返回状态的名字（英文标识符，只进说明与日志）
const char* virtualStatusName(AlignStatus eStatus) {
    switch (eStatus) {                                                   // 20261006 ZJH 枚举全覆盖、不写 default
        case AlignStatus::Ok:              return "Ok";                  // 20261006 ZJH 成功
        case AlignStatus::NotSupported:    return "NotSupported";        // 20261006 ZJH 组合不支持
        case AlignStatus::InvalidArgument: return "InvalidArgument";     // 20261006 ZJH 参数非法
        case AlignStatus::NotEnoughPoints: return "NotEnoughPoints";     // 20261006 ZJH 点数不足
        case AlignStatus::Singular:        return "Singular";            // 20261006 ZJH 退化
        case AlignStatus::CalibInvalid:    return "CalibInvalid";        // 20261006 ZJH 标定无效
        case AlignStatus::NonFinite:       return "NonFinite";           // 20261006 ZJH 非有限
        case AlignStatus::OutOfRange:      return "OutOfRange";          // 20261006 ZJH 越界
        case AlignStatus::NoSolution:      return "NoSolution";          // 20261011 ZJH Q4 平台正解无实根
        case AlignStatus::Inconsistent:    return "Inconsistent";        // 20261011 ZJH Q4 四轴读数矛盾
    }
    return "?";   // 20261006 ZJH 兜底（已全覆盖）
}

// 20261006 ZJH 示教步骤的名字（日志）
const char* teachOpName(AlignVirtualTeachOp eOp) {
    switch (eOp) {                                                   // 20261006 ZJH 枚举全覆盖、不写 default
        case AlignVirtualTeachOp::SnapObject:    return "SnapObject";      // 20261006 ZJH 拍对象
        case AlignVirtualTeachOp::SnapVirtual:   return "SnapVirtual";     // 20261006 ZJH 拍虚拟对象
        case AlignVirtualTeachOp::Compute:       return "Compute";         // 20261006 ZJH 求偏移
        case AlignVirtualTeachOp::ComputeManual: return "ComputeManual";   // 20261006 ZJH 手输偏移
        case AlignVirtualTeachOp::Save:          return "Save";            // 20261006 ZJH 存偏移
    }
    return "?";   // 20261006 ZJH 兜底（已全覆盖）
}

}  // namespace

// ============================================================================
// 20261006 ZJH FVAS（58/68）虚拟 Mark 开关（03 §2.26、S-REG-05）
// ============================================================================

void AlignEngine::cmdFvas(const BvCommand& cmd) {
    // 20261006 ZJH P1 原值不减 1（S-REG-05）：≠ 0 为开（VA:5423-5440）
    const bool bOn = (cmd.anP[0] != 0);
    // 20261006 ZJH OnlineSetProductVirtualAln（VA:67004-67047）：CheckSysParamIsSafe（start 已整体校验）→ CheckProductIsSafe，失败回 [58, −1]
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FVAS, BvResultKind::Fail);  // 20261031 ZJH 回 FVAS 失败
        return;       // 20261031 ZJH 结束本指令
    }
    QString strErr;   // 20261006 ZJH 落盘失败原因
    // 20261006 ZJH SetCurProductVirtualAln（B:40445-40470）：改当前品种的使能并立即落盘（SaveProductDataInfo 整份写，FALL / FALC 的内存改动一并落）。
    // 落盘失败：BV 内存里已改、回失败；Quartz 原子落盘，内存与盘都不变、回失败（同 D-117 口径）
    if (!persistProductEdit(m_nProduct, [bOn](AlignProduct& product) { product.bVirtualObjectEnable = bOn; }, &strErr)) {
        setError(AlignErrCode::SaveProductDataFail, {}, strErr);  // 20261031 ZJH 记落盘失败原因
        replyResult(BvCmd::FVAS, BvResultKind::Fail);             // 20261031 ZJH 回 FVAS 失败
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH D-149：BV 只改品种、不改对位工具里的那份（工具要到切品种 / 重启才重载），对位仍用锁存值；修正开关打开时同步换
    if (m_opts.bApplyVirtualParamsNow) {
        m_bToolVirtualObjectEnable = bOn;  // 20261031 ZJH 对位工具里的锁存值也立即换
    }
    // 20261031 ZJH 日志记下品种号与开关结果
    logProcess(bOn ? QCoreApplication::translate("AlignEngine", "FVAS：品种 %1 虚拟对象 Mark 开（已落盘）").arg(m_nProduct + 1)
                   : QCoreApplication::translate("AlignEngine", "FVAS：品种 %1 虚拟对象 Mark 关（已落盘）").arg(m_nProduct + 1));
    setError(AlignErrCode::Ok);                    // 20261006 ZJH 成功
    replyResult(BvCmd::FVAS, BvResultKind::Ok);    // 20261006 ZJH B+52 [58, 0] → 触发（「总是」一栏，没有合帧分支，03 §1.2.4）
}

// ============================================================================
// 20261006 ZJH FVPC（95/95）虚拟位置模式与产品尺寸（03 §2.45、S-REG-05、X-26）
// ============================================================================

void AlignEngine::cmdFvpc(const BvCommand& cmd) {
    // 20261006 ZJH P1 对象虚拟号、P2 目标虚拟号：原值不减 1，越出 0..4 归 0（VA:5519-5544）
    const int nObj = bvClampFvpcMode(cmd.anP[0]);   // 20261006 ZJH 0 关、k = 模式 k−1
    const int nTar = bvClampFvpcMode(cmd.anP[1]);   // 20261006 ZJH 同上（目标）
    // 20261006 ZJH OnlineSetPositionVirtualIndex（VA:30035-30075）：CheckSysParamIsSafe → 当前品种为空（eProductDataIsNull），失败回 [95, −1]
    if (!productAvailable(nullptr)) {
        replyResult(BvCmd::FVPC, BvResultKind::Fail);      // 20261031 ZJH 回 FVPC 失败
        return;                  // 20261031 ZJH 结束本指令
    }
    const bool bSys = m_ws.options.bPositionVirtualMode;   // 20261006 ZJH 系统总开关
    PositionVirtualInfo pvNew;   // 20261006 ZJH BV 新建的 CProductPositionVirtualInfo（缺省两侧关、模式 0；关掉的一侧模式回 0）
    bool bNeedSize = true;       // 20261006 ZJH 要不要读产品尺寸
    // 20261006 ZJH 系统开：改两侧模式（0 关、k 开模式 k−1），任一侧开着才读尺寸（VA:30085-30128；03 §2.45「两种情况都读尺寸」不准，R-097）
    if (bSys) {
        pvNew.bObjectEnable = (nObj != 0);                          // 20261006 ZJH 对象侧
        pvNew.nObjectMode = (nObj != 0) ? nObj - 1 : 0;             // 20261006 ZJH 对象模式
        pvNew.bTargetEnable = (nTar != 0);                          // 20261006 ZJH 目标侧
        pvNew.nTargetMode = (nTar != 0) ? nTar - 1 : 0;             // 20261006 ZJH 目标模式
        bNeedSize = pvNew.bObjectEnable || pvNew.bTargetEnable;    // 20261006 ZJH 两侧都关不读
    }
    std::array<Vec2, 2> arrSize{};   // 20261006 ZJH 两组 XY：[0] = 对象 L1 / W1、[1] = 目标 L2 / W2
    // 20261006 ZJH 读尺寸：CommuciateGetProductSize（VA:41666）复用「两相机轴」寄存器块（双字 B+22 起 6 个、单字 B+14 起 4 个）
    if (bNeedSize) {
        BvIoReport rep;   // 20261006 ZJH 读的结果
        if (!m_pLink->readCamAxisPair(&arrSize, &rep)) {  // 20261031 ZJH 读两组尺寸，失败时进这里
            noteIoError(rep);   // 20261006 ZJH 通信状态
            // 20261031 ZJH 按通信错误种类记码并带原因
            setError(ioErrorCode(rep.eError), {}, QCoreApplication::translate("AlignEngine", "读产品尺寸失败：%1").arg(rep.strMsg));
            // 20261006 ZJH X-26【修】：BV 这里调的是 FCPR 的回复函数（VA:30154 ReportCamCalibResult），PLC 收不到 FVPC 应答；Quartz 回 FVPC 自己的失败。
            // D-150：BV 读之前已把新模式写进品种与对位工具（内存，未落盘）；Quartz 一样都不改
            replyResult(BvCmd::FVPC, BvResultKind::Fail);
            return;   // 20261031 ZJH 结束本指令
        }
    }
    QString strErr;   // 20261006 ZJH 落盘失败原因
    // 20261006 ZJH 写品种并落盘（SaveProductDataInfo，VA:30200-30215）：系统开时换位置虚拟设置；读了尺寸就换四个尺寸（其余尺寸项不动）
    const bool bSaved = persistProductEdit(m_nProduct, [&](AlignProduct& product) {
        if (bSys) {   // 20261031 ZJH 系统开：换位置虚拟设置
            product.positionVirtual = pvNew;              // 20261006 ZJH 位置虚拟
        }
        if (bNeedSize) {  // 20261031 ZJH 读了尺寸：换四个尺寸
            product.size.dObjectL1 = arrSize[0].dX;       // 20261006 ZJH 对象长
            product.size.dObjectW1 = arrSize[0].dY;       // 20261006 ZJH 对象宽
            product.size.dTargetL2 = arrSize[1].dX;       // 20261006 ZJH 目标长
            product.size.dTargetW2 = arrSize[1].dY;       // 20261006 ZJH 目标宽
        }
    }, &strErr);  // 20261031 ZJH 落盘失败原因写进它
    // 20261006 ZJH 落盘失败：回失败（内存与盘都不变）
    if (!bSaved) {
        setError(AlignErrCode::SaveProductDataFail, {}, strErr);  // 20261031 ZJH 记落盘失败原因
        replyResult(BvCmd::FVPC, BvResultKind::Fail);             // 20261031 ZJH 回 FVPC 失败
        return;  // 20261031 ZJH 结束本指令
    }
    // 20261006 ZJH D-149：BV 只把位置虚拟模式同时写进对位工具（Quartz 每条指令现取，自然生效），尺寸只写品种；修正开关打开时尺寸也立即生效
    if (m_opts.bApplyVirtualParamsNow && bNeedSize) {
        m_toolProductSize.dObjectL1 = arrSize[0].dX;   // 20261006 ZJH 对象长
        m_toolProductSize.dObjectW1 = arrSize[0].dY;   // 20261006 ZJH 对象宽
        m_toolProductSize.dTargetL2 = arrSize[1].dX;   // 20261006 ZJH 目标长
        m_toolProductSize.dTargetW2 = arrSize[1].dY;   // 20261006 ZJH 目标宽
    }
    // 20261031 ZJH 日志记下系统开关、两侧模式与读到的尺寸
    logProcess(QCoreApplication::translate("AlignEngine", "FVPC：系统虚拟模式 %1，对象 %2、目标 %3%4")
                   .arg(bSys ? 1 : 0).arg(nObj).arg(nTar)
                   .arg(bNeedSize ? QCoreApplication::translate("AlignEngine", "，产品尺寸 L1 %1 W1 %2 L2 %3 W2 %4")
                                        .arg(arrSize[0].dX, 0, 'f', 6).arg(arrSize[0].dY, 0, 'f', 6).arg(arrSize[1].dX, 0, 'f', 6).arg(arrSize[1].dY, 0, 'f', 6)
                                  : QString()));
    setError(AlignErrCode::Ok);                    // 20261006 ZJH 成功
    replyResult(BvCmd::FVPC, BvResultKind::Ok);    // 20261006 ZJH B+52 [95, 0] → 触发（「总是」一栏）
}

// ============================================================================
// 20261006 ZJH 位置虚拟的模式、实拍子集、a0、闭环拍对象
// ============================================================================

int AlignEngine::positionVirtualMode(MarkSide eSide) const {
    // 20261006 ZJH 系统总开关关：品种标志不起作用（BV 各处先判 m_bEnableTargetAndObjectPositionVirtualMode）
    if (!m_ws.options.bPositionVirtualMode) {
        return -1;  // 20261031 ZJH 按没开
    }
    // 20261007 ZJH 评审 m5（D-152 订正，§4.1 第 1 条）：位置数不是 8 时两侧都按没开。BV 拍照 / 已拍好 / 闭环 / FAFO / 标定拷贝的位置下标都按
    // 4VS4 八相机写死（Case3 只有 8 位），分离 4 位开对象侧时会拿对象模板拍目标相机 {2,3}、FAFO 不查对象 OK 与标定就写进品种、
    // 标定后把对象槽盖到目标标定槽并落盘——随后的对位又必在 Case3 越界。Quartz 统一按普通口径（对位分派照旧回 −10，D-152）
    if (positionNum() != kPositionVirtualMarkNum) {
        return -1;  // 20261031 ZJH 按没开
    }
    bool bOk = false;                                                // 20261006 ZJH 当前品种取到没有
    const AlignProduct product = effectiveProduct(m_nProduct, &bOk);  // 20261006 ZJH 现取（BV 读 pCurProductData / 对位工具参数，FVPC 两边同写）
    // 20261006 ZJH 取不到品种：按没开
    if (!bOk) {
        return -1;  // 20261031 ZJH 按没开
    }
    const PositionVirtualInfo& pv = product.positionVirtual;   // 20261006 ZJH 品种的位置虚拟
    // 20261006 ZJH 按侧给模式（关着给 −1）
    if (eSide == MarkSide::Target) {
        return pv.bTargetEnable ? pv.nTargetMode : -1;         // 20261031 ZJH 目标侧开着才给模式
    }
    return pv.bObjectEnable ? pv.nObjectMode : -1;             // 20261031 ZJH 对象侧开着才给模式
}

// 20261031 ZJH 取某一侧位置虚拟生效时的实拍两位置，没开或越界返回假
bool AlignEngine::positionVirtualPair(MarkSide eSide, std::array<int, 2>* pPair) const {
    const int nMode = positionVirtualMode(eSide);   // 20261006 ZJH 该侧模式
    // 20261006 ZJH 没开
    if (nMode < 0) {
        return false;               // 20261031 ZJH 不生效
    }
    std::array<int, 2> arrPair{};   // 20261006 ZJH 实拍两位置（目标从 4 起）
    // 20261006 ZJH 模式非法（Quartz 读入与 FVPC 都钳在 0..3，不可达）
    if (!positionVirtualRealPair(eSide == MarkSide::Target, nMode, &arrPair)) {
        return false;               // 20261031 ZJH 不生效
    }
    const int nN = positionNum();   // 20261006 ZJH 位置数
    // 20261006 ZJH D-152：实拍子集越出位置数（分离 4 位开目标虚拟等）——BV .at() 越界，Quartz 按没开。
    // 20261007 ZJH 评审 m5 起 positionVirtualMode 已只在 8 位给模式，这里只是防御（不可达）
    if (arrPair[0] >= nN || arrPair[1] >= nN) {
        return false;  // 20261031 ZJH 不生效
    }
    // 20261006 ZJH 输出（可空）
    if (pPair != nullptr) {
        *pPair = arrPair;  // 20261031 ZJH 写出实拍两位置
    }
    return true;   // 20261006 ZJH 生效
}

// 20261031 ZJH 对位分派用的该侧虚拟模式，只认分离 8 位且总开关开，取本条指令锁存的品种
int AlignEngine::sideVirtualMode(MarkSide eSide) const {
    // 20261006 ZJH 只有分离 8 位、开着总开关才有（BAT:18453、20269、21760、23030 的「m_iMarkNum == 8」；不分离 8 位没有对应的 NvsN，加分离条件不改结果）
    if (!m_ws.bTargetObjectSeparate || !m_ws.options.bPositionVirtualMode || positionNum() != kPositionVirtualMarkNum) {
        return -1;  // 20261031 ZJH 不满足条件：没有
    }
    const PositionVirtualInfo& pv = m_prodCmd.positionVirtual;   // 20261006 ZJH 本条指令的品种（对位工具里的那份）
    // 20261006 ZJH 按侧给模式
    if (eSide == MarkSide::Target) {
        return pv.bTargetEnable ? pv.nTargetMode : -1;           // 20261031 ZJH 目标侧开着才给模式
    }
    return pv.bObjectEnable ? pv.nObjectMode : -1;               // 20261031 ZJH 对象侧开着才给模式
}

// 20261031 ZJH 按当前位置虚拟设置算 a0，即对位输出的基准轴位取对象哪个拍照轴位
int AlignEngine::absoluteBaseIndexNow() const {
    AbsoluteBaseRule rule;                                            // 20261006 ZJH a0 规则（02 §2.8、BAT:26581-26644）
    rule.bSeparate = m_ws.bTargetObjectSeparate;                      // 20261006 ZJH 分离
    rule.bPositionVirtualSystem = m_ws.options.bPositionVirtualMode;  // 20261006 ZJH 系统总开关
    // 20261006 ZJH 品种对象侧位置虚拟（现取：对位工具里的位置虚拟设置与品种同步）。20261007 ZJH 评审 m5：经 positionVirtualMode 取，
    // 位置数不是 8 时按没开——对象实际按普通口径拍前半，a0 也按前半最后一个取（BV 按模式取的那一格此时是陈旧轴位）
    const int nObjMode = positionVirtualMode(MarkSide::Object);       // 20261007 ZJH −1 = 没开
    rule.bObjectVirtual = (nObjMode >= 0);                            // 20261006 ZJH 对象虚拟
    rule.nObjectVirtualMode = std::max(0, nObjMode);                  // 20261006 ZJH 模式（没开时不用）
    return absoluteBaseAxisIndex(rule, positionNum());   // 20261006 ZJH 下标（越界 −1）
}

// 20261031 ZJH 把品种里的虚拟对象使能与产品尺寸锁存进对位工具
void AlignEngine::latchToolParams(int nProduct) {
    bool bOk = false;                                               // 20261006 ZJH 品种取到没有
    const AlignProduct product = effectiveProduct(nProduct, &bOk);  // 20261006 ZJH 存档 + 内存改动（BV SetProductAlignerParam 整份拷进对位工具）
    m_bToolVirtualObjectEnable = bOk && product.bVirtualObjectEnable;          // 20261006 ZJH 虚拟对象使能
    m_toolProductSize = bOk ? product.size : ProductSizeInfo();                // 20261006 ZJH 产品尺寸
}

// 20261031 ZJH 界面改了品种后，在引擎线程里按请求重新锁存对位工具参数
void AlignEngine::consumeToolReload() {
    // 20261007 ZJH 评审 M1：没有界面的重载请求：什么都不做（取并清，两个请求之间只锁一次）
    if (!m_bToolReloadPending.exchange(false)) {
        return;                    // 20261031 ZJH 没有请求就返回
    }
    latchToolParams(m_nProduct);   // 20261007 ZJH 按当前品种（存档 + 内存改动）重新锁存，FVAS / FVPC 之前落盘的改动也随之生效（BV 同：重载取整份品种参数）
    // 20261031 ZJH 日志记下按哪个品种重新锁存
    logProcess(QCoreApplication::translate("AlignEngine", "对位工具重载：界面改了品种参数，按品种 %1 重新取虚拟对象使能与产品尺寸").arg(m_nProduct + 1));
}

// 20261031 ZJH 闭环对位时对象侧要拍的位置：对象虚拟时只拍实拍两位置
std::vector<int> AlignEngine::loopObjectPositions() const {
    std::array<int, 2> arrPair{};   // 20261006 ZJH 对象实拍两位置
    // 20261006 ZJH 分离 ∧ 系统开 ∧ 品种对象虚拟开：只拍实拍两位置（FAAL VA:58031-58075、FAAC 6097-6160）
    if (m_ws.bTargetObjectSeparate && positionVirtualPair(MarkSide::Object, &arrPair)) {
        return {arrPair[0], arrPair[1]};  // 20261031 ZJH 只拍这两个
    }
    // 20261006 ZJH 否则对象侧：X-33【修】BV 在「系统开、品种对象没开」时 FAAL 拍后半、FAAC 拍 {0,1,2,3}，Quartz 一律前半（不分离全部）
    return objectPositions();
}

// ============================================================================
// 20261006 ZJH 虚拟对象 Mark 的回放与位置虚拟的补角点
// ============================================================================

std::vector<Vec2> AlignEngine::virtualObjectOffsetTable() const {
    const int nLen = std::max(0, positionNum() * (1 + m_ws.nCalibExtensionNum));   // 20261006 ZJH N·(1 + 扩展数)（BV SetVirtualObjectMarkPatternNum）
    std::vector<Vec2> vecTable(static_cast<std::size_t>(nLen));                    // 20261006 ZJH 全 0 起（BV 加载时 resize 补零）
    // 20261006 ZJH 逐项拷品种表（表短的补 0，长出去的不要）
    for (int k = 0; k < nLen && k < m_prodCmd.vecVirtualObjectOffset.size(); ++k) {
        const OffsetEntry& e = m_prodCmd.vecVirtualObjectOffset[k];                // 20261006 ZJH 第 k 项
        vecTable[static_cast<std::size_t>(k)] = Vec2{e.dX, e.dY};                 // 20261006 ZJH 只要 X / Y（D 恒 0）
    }
    return vecTable;   // 20261006 ZJH 返回
}

// 20261031 ZJH 品种开着虚拟对象时，把对象点换成按偏移表回放出的虚拟点
bool AlignEngine::applyVirtualObject(std::vector<CoordPos>* pvecObj) {
    // 20261006 ZJH 品种（对位工具里锁存的那份，D-149）没开虚拟对象：原样
    if (!m_prodCmd.bVirtualObjectEnable) {
        return true;                 // 20261031 ZJH 不换
    }
    std::vector<CoordPos> vecVirt;   // 20261006 ZJH 回放出的虚拟点
    // 20261006 ZJH ConvertObjectPltfmPtToVirtualPltfmPt（BAT:24480-24632）：过实点建 Mark 坐标系，按偏移表第 i + N·e 项（分离第 i 项）回放
    const AlignStatus eSt = replayVirtualObject(*pvecObj, virtualObjectOffsetTable(), m_ws.layout(), m_nExProductIndex, &vecVirt);
    // 20261006 ZJH 回放不成：位置数组合不支持（分离只认 4 位、不分离 2..6 位）、Mark 坐标系退化、偏移表下标越界——BV 返回 FALSE 不设码，Quartz 记 −7（D-153）
    if (eSt != AlignStatus::Ok) {
        // 20261031 ZJH 回放失败：记负 7 并带上状态、位置数与是否分离
        return alignFailed(AlignError::ObjectOffsetFailed,
                           QCoreApplication::translate("AlignEngine", "虚拟对象 Mark 回放失败（%1）：位置数 %2（%3）求不出 Mark 坐标系或偏移表不够")
                               .arg(QString::fromLatin1(virtualStatusName(eSt))).arg(positionNum())
                               .arg(m_ws.bTargetObjectSeparate ? QCoreApplication::translate("AlignEngine", "分离")
                                                               : QCoreApplication::translate("AlignEngine", "不分离")));
    }
    // 20261006 ZJH 回放日志：每个点的实点 → 虚拟点（BV「补偿前虚拟对象平台坐标%d」）
    for (std::size_t i = 0; i < vecVirt.size() && i < pvecObj->size(); ++i) {
        // 20261031 ZJH 日志逐点记下实点与虚拟点
        logProcess(QCoreApplication::translate("AlignEngine", "虚拟对象 Mark[%1]：(%2, %3) → (%4, %5)")
                       .arg(static_cast<int>(i) + 1).arg((*pvecObj)[i].vPos.dX, 0, 'f', 6).arg((*pvecObj)[i].vPos.dY, 0, 'f', 6)
                       .arg(vecVirt[i].vPos.dX, 0, 'f', 6).arg(vecVirt[i].vPos.dY, 0, 'f', 6));
    }
    *pvecObj = vecVirt;   // 20261006 ZJH 换成虚拟点（角度 0、辅助点 0）
    return true;          // 20261006 ZJH 成功
}

// 20261031 ZJH 按该侧产品尺寸由实拍两角补出另外两角
bool AlignEngine::completeSideCorners(MarkSide eSide, int nMode, std::vector<CoordPos>* pvecSide) const {
    // 20261006 ZJH 该侧尺寸：对象 L1 / W1、目标 L2 / W2（对位工具里锁存的那份，D-149）
    const double dLength = (eSide == MarkSide::Target) ? m_prodCmd.size.dTargetL2 : m_prodCmd.size.dObjectL1;
    const double dWidth = (eSide == MarkSide::Target) ? m_prodCmd.size.dTargetW2 : m_prodCmd.size.dObjectW1;  // 20261031 ZJH 该侧宽
    // 20261006 ZJH scAffineRect 补角点（02 §2.5.5 模式表、S-NUM-10 的 skew 约定）；尺寸 ≤ 0 / 模式非法 / 点不够返回非 Ok，一个点都不改
    return completeVirtualCornersSide(nMode, dLength, dWidth, pvecSide) == AlignStatus::Ok;
}

// ============================================================================
// 20261006 ZJH 虚拟对象示教（BV「计算虚拟对象位置」对话框 CDlgCalcuVirtualObject，08 §4.4.2；界面在 P2-5）
// ============================================================================

void AlignEngine::executeVirtualTeach(const AlignVirtualTeachRequest& req) {
    m_eLastError = AlignErrCode::Ok;   // 20261006 ZJH 每步开始清错误（同 executeCommand 的 InitErrCode）
    m_vecLastErrorPos.clear();         // 20261006 ZJH 清出错位置
    m_strLastError.clear();            // 20261006 ZJH 清说明
    logProcess(QStringLiteral("+示教[%1]:开始执行 位置 %2 扩展 %3").arg(QString::fromLatin1(teachOpName(req.eOp))).arg(req.nPos + 1).arg(req.nEx + 1));   // i18n: skip
    QString strWhy;     // 20261006 ZJH 失败原因
    bool bOk = false;   // 20261006 ZJH 这一步成没成
    // 20261006 ZJH 按步骤分派（枚举全覆盖、不写 default）
    switch (req.eOp) {
        case AlignVirtualTeachOp::SnapObject:           // 20261031 ZJH 拍对象
            bOk = teachSnapObject(req.nPos, &strWhy);   // 20261006 ZJH 拍对象
            break;
        case AlignVirtualTeachOp::SnapVirtual:          // 20261031 ZJH 拍虚拟对象
            bOk = teachSnapVirtual(req.nPos, &strWhy);  // 20261006 ZJH 拍虚拟对象
            break;
        case AlignVirtualTeachOp::Compute:              // 20261031 ZJH 求偏移
            bOk = teachCompute(req.nEx, &strWhy);       // 20261006 ZJH 求偏移
            break;
        case AlignVirtualTeachOp::ComputeManual:        // 20261031 ZJH 手输偏移
            bOk = teachComputeManual(req.nEx, req.vecManual, &strWhy);   // 20261006 ZJH 手输偏移
            break;
        case AlignVirtualTeachOp::Save:                 // 20261031 ZJH 存偏移
            bOk = teachSave(req.nEx, req.vecOffsets, &strWhy);           // 20261006 ZJH 存偏移
            break;
    }
    m_teach.bLastOk = bOk;                              // 20261006 ZJH 结果
    m_teach.strLastError = bOk ? QString() : strWhy;    // 20261006 ZJH 失败原因
    ++m_teach.nSeq;                                     // 20261006 ZJH 做完一步（界面等它涨）
    m_teach.nLastRequestId = req.nRequestId;            // 20261007 ZJH P2-5b 评审 m3：回显这一步的请求号（与 nSeq 同一次快照发布）
    logProcess(QStringLiteral("-示教[%1]:%2").arg(QString::fromLatin1(teachOpName(req.eOp)), bOk ? QStringLiteral("OK") : QStringLiteral("NG")));   // i18n: skip
    publishStatus();                                    // 20261006 ZJH 刷快照（里面抄两张结果槽的 OK）
}

// 20261031 ZJH 把对象与虚拟对象两张结果槽的 OK 抄进示教状态，供界面显示
void AlignEngine::refreshTeachSlots() {
    const int nN = std::max(0, positionNum());   // 20261006 ZJH 位置数
    m_teach.vecObjectOk = QVector<bool>(nN, false);    // 20261006 ZJH 对象结果槽 OK
    m_teach.vecVirtualOk = QVector<bool>(nN, false);   // 20261006 ZJH 虚拟对象结果槽 OK
    // 20261006 ZJH 逐位置抄（槽表短于 N 时缺的按没有）
    for (int p = 0; p < nN; ++p) {
        // 20261031 ZJH 对象槽在范围内且 OK
        m_teach.vecObjectOk[p] = (p < m_search.vecObject.size()) && m_search.vecObject[p].bValid;
        // 20261031 ZJH 虚拟对象槽在范围内且 OK
        m_teach.vecVirtualOk[p] = (p < m_vecVirtualSlots.size()) && m_vecVirtualSlots[p].bValid;
    }
}

// 20261031 ZJH 示教拍对象一个位置
bool AlignEngine::teachSnapObject(int nPos, QString* pWhy) {
    return teachSnapOne(nPos, false, pWhy);   // 20261006 ZJH 对象
}

// 20261031 ZJH 示教拍虚拟对象一个位置
bool AlignEngine::teachSnapVirtual(int nPos, QString* pWhy) {
    return teachSnapOne(nPos, true, pWhy);    // 20261006 ZJH 虚拟对象
}

// 20261031 ZJH 示教拍一个位置：取轴位、按需切曝光、采图定位、写结果槽，对象槽另行落盘
bool AlignEngine::teachSnapOne(int nPos, bool bVirtual, QString* pWhy) {
    const int nN = positionNum();   // 20261006 ZJH 位置数
    // 20261006 ZJH 失败收尾：记码、原因交给示教状态
    auto failWith = [&](AlignErrCode eCode, const QString& strMsg) -> bool {
        setError(eCode, {nPos}, strMsg);   // 20261006 ZJH 记码
        *pWhy = strMsg;                    // 20261006 ZJH 原因
        return false;                      // 20261006 ZJH 恒假
    };
    // 20261006 ZJH 位置越界（对话框按钮只有位置 1、2，界面另传时防御）
    if (nPos < 0 || nPos >= nN) {
        // 20261031 ZJH 位置越界：记参数错误
        return failWith(AlignErrCode::CmdParamIsError, QCoreApplication::translate("AlignEngine", "示教位置 %1 不在 1..%2").arg(nPos + 1).arg(nN));
    }
    // 20261006 ZJH 当前品种可用（不可用时 productAvailable 已记码）
    if (!productAvailable(nullptr)) {
        *pWhy = m_strLastError;  // 20261031 ZJH 原因交给示教状态
        return false;            // 20261031 ZJH 失败
    }
    // 20261006 ZJH FVOJ（VA:38390-38404）：当前品种没开虚拟对象就返回失败——读的是品种数据（现取），不受 D-149 锁存影响
    if (bVirtual) {
        bool bProdOk = false;                                                // 20261006 ZJH 取到没有
        const AlignProduct product = effectiveProduct(m_nProduct, &bProdOk);  // 20261006 ZJH 品种（存档 + 内存改动）
        if (!bProdOk || !product.bVirtualObjectEnable) {                     // 20261031 ZJH 取不到品种或没开虚拟对象
            // 20261031 ZJH 记虚拟 Mark 设置失败
            return failWith(AlignErrCode::SetVirtualAlnFail, QCoreApplication::translate("AlignEngine", "当前品种没有开启虚拟对象 Mark"));
        }
    }
    const AlignPositionConfig* pPos = m_ws.position(nPos);   // 20261006 ZJH 位置映射
    const QString strNode = (pPos == nullptr) ? QString() : (bVirtual ? pPos->virtualObject.strNode : pPos->object.strNode);   // 20261006 ZJH 定位节点
    // 20261006 ZJH 定位工具无效（BV m_bValidObjectSearchTool / m_bValidVirtualSearchTool 假即返回失败）
    if (positionStation(nPos).isEmpty() || strNode.isEmpty()) {
        // 20261031 ZJH 没映射工位或定位节点：按侧记码与原因
        return failWith(bVirtual ? AlignErrCode::SetVirtualAlnFail : AlignErrCode::ObjectSearchToolInvalid,
                        bVirtual ? QCoreApplication::translate("AlignEngine", "位置没有映射工位或虚拟对象定位节点")
                                 : QCoreApplication::translate("AlignEngine", "位置没有映射工位或对象定位节点"));
    }
    // 20261006 ZJH 对话框在拍之前先填分离时的另一半（DlgCalcuVirtualObject.cpp:1154 / 1203）：对象 SetDefaultObjectSearchMarkPos(TRUE)、
    // 虚拟对象 SetDefaultVirtualObjectSearchMarkPos(TRUE)（VA:31629-31650：后半填 (0,0,0) + OK、轴位清零），求偏移时「全部 OK」才能通过
    if (bVirtual) {
        if (m_vecVirtualSlots.size() != nN) {  // 20261031 ZJH 槽数与位置数不符
            m_vecVirtualSlots.resize(nN);   // 20261006 ZJH 防御：形状跟位置数
        }
        if (m_ws.bTargetObjectSeparate) {                   // 20261031 ZJH 分离工位才填后半
            for (int p = nN / 2; p < nN; ++p) {             // 20261031 ZJH 后半逐个填 0 并置 OK
                m_vecVirtualSlots[p] = AlignSearchSlot();   // 20261006 ZJH 坐标 0、轴位 0
                m_vecVirtualSlots[p].bValid = true;         // 20261006 ZJH OK
            }
        }
    } else {                       // 20261031 ZJH 对象侧
        setDefaultObjectSlots();   // 20261006 ZJH 分离时对象后半填 (0,0,0) + OK
    }
    Axis3 axis;   // 20261006 ZJH 平台当前轴位
    // 20261006 ZJH 1. 通信取当前轴位（CommuciateGetPlatformAxisAbsPos：读 B+14，不看「位置一致」与指令带轴，VA:20958 / 38420）
    if (!readPlcAxis(&axis)) {
        *pWhy = m_strLastError;   // 20261006 ZJH readPlcAxis 已记码
        return false;             // 20261031 ZJH 失败
    }
    // 20261006 ZJH 写轴位槽：对象 SetObjectPlatformPos + SetTempObjectPlatformAxisPos（示教不在自动对位里，两份都写，VA:20989-20993）；
    // 虚拟对象 SetVirtualPlatformPos（VA:38433）
    if (bVirtual) {
        m_vecVirtualSlots[nPos].axisPlatform = axis;            // 20261006 ZJH 虚拟对象拍照轴位
    } else {  // 20261031 ZJH 对象侧两份轴位都写
        m_vecObjectAxisAlign[nPos] = axis;                      // 20261006 ZJH 交给对位库的对象轴位
        m_search.vecObject[nPos].axisPlatform = axis;           // 20261006 ZJH Temp 槽
        if (nPos < m_vecObjectAxisKnown.size()) {               // 20261031 ZJH 防御越界
            m_vecObjectAxisKnown[nPos] = true;                  // 20261006 ZJH 有值了
        }
    }
    // 20261006 ZJH 2. 开着搜索曝光（EnableSearchShutter）：切曝光、Sleep(200)、采图（VA:21027-21040 / 38478-38490）；没开时 BV 用实时帧，
    // Quartz 照样采一帧新的（D-154，PLC 不可见）。虚拟对象的模板级曝光表 AllVirtualObjectSearchShutter 没导成有类型字段（原样在品种 extra），不切
    if (m_ws.options.bSearchShutter) {
        if (!bVirtual) {  // 20261031 ZJH 对象侧切模板曝光
            bool bGamma = false;                                        // 20261006 ZJH 这个（位置, 候补 0）开没开 Gamma
            applyTemplateExposure(MarkSide::Object, nPos, 0, &bGamma);  // 20261006 ZJH SwitchToObjectSearchShutter(nPos)：失败只报警
        } else {          // 20261031 ZJH 虚拟对象侧不切曝光
            // 20261031 ZJH 日志说明虚拟对象不切曝光
            logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]虚拟对象模板曝光表没有导入，不切曝光").arg(nPos + 1));
        }
        // 20261006 ZJH 等 200 ms（分片看停止标志）
        if (!sleepSliced(200)) {
            // 20261031 ZJH 等待中被停止：记停止并失败
            return failWith(AlignErrCode::EngineStopped, QCoreApplication::translate("AlignEngine", "示教拍照等待时停止运行"));
        }
    }
    PosRequest req;                                  // 20261006 ZJH 一个位置的请求
    req.nPosition = nPos;                            // 20261006 ZJH 位置号
    req.strStation = positionStation(nPos);          // 20261006 ZJH 工位
    req.strMarkNode = strNode;                       // 20261006 ZJH 对象 / 虚拟对象定位节点
    req.nCandStart = 0;                              // 20261006 ZJH 只用模板 0（ExecuteAln*Search(nPos, 0)）
    req.nCandEnd = 0;                                // 20261006 ZJH 同上
    // 20261006 ZJH 跨指令保持的软件 Gamma（切曝光与 FSPE 设的）
    if (m_mapStickyGamma.contains(nPos)) {
        req.optGamma = m_mapStickyGamma.value(nPos);  // 20261031 ZJH 带上该位置的软件 Gamma
    }
    req.nAuxMask = bVirtual ? 0 : alignAuxMaskAt(m_ws.layout(), m_prodCmd.solve, nPos);   // 20261006 ZJH 对象槽之后还给对位用：按对位要的辅助点要；虚拟对象只要主点
    req.nProduct = m_nProduct;                       // 20261006 ZJH 当前品种的模板
    const int nTimeout = req.optGamma.has_value() ? std::max(m_opts.nSnapTimeoutMs, m_opts.nSnapTimeoutGammaMs) : m_opts.nSnapTimeoutMs;   // 20261006 ZJH 取图上限
    QVector<PosResult> vecRes;   // 20261006 ZJH 结果
    QString strErr;              // 20261006 ZJH 端口给的原因
    const bool bSnap = m_pPort->snapAndSearch({req}, &vecRes, m_bStop, nTimeout, &strErr);   // 20261006 ZJH 3. 采图 + 模板 0 搜
    feedWatchdog();              // 20261006 ZJH 端口可能阻塞到上限
    // 20261006 ZJH 结果个数不对：端口实现错，按采图失败
    if (vecRes.size() != 1) {
        // 20261031 ZJH 结果个数不对：按采图失败记
        return failWith(AlignErrCode::CameraGrabFailed, QCoreApplication::translate("AlignEngine", "位置端口回的结果个数不对"));
    }
    const PosResult& r = vecRes[0];   // 20261006 ZJH 这一个位置的结果
    // 20261006 ZJH 拿到帧就记图像尺寸（BV m_vImageSearch）
    if (r.eSnap == PosSnapStatus::Ok) {
        noteImageSize(r.nPosition, r.nImageWidth, r.nImageHeight);  // 20261031 ZJH 记下这一帧的宽高
    }
    // 20261006 ZJH 采图失败：不搜、不写结果槽（BV SnapSearchImage 失败直接返回）
    if (!bSnap) {
        noteSnapFailure(vecRes, strErr);   // 20261006 ZJH 按结局归类记码
        *pWhy = m_strLastError;            // 20261031 ZJH 原因交给示教状态
        return false;                      // 20261031 ZJH 失败
    }
    // 20261006 ZJH 4. 写结果槽：成功写 (x, y, θ)、OK；失败写 (0,0,0)、NG（BV SetMarkImagePos(p, FALSE, (0,0,0))，VA:38520-38530）
    AlignSearchSlot& slot = bVirtual ? m_vecVirtualSlots[nPos] : m_search.vecObject[nPos];   // 20261006 ZJH 该侧的槽
    const Axis3 axisKeep = slot.axisPlatform;   // 20261006 ZJH 轴位上面刚写过，保留
    slot.coord = CoordPos();                    // 20261006 ZJH 先清
    slot.bValid = r.bOk;                        // 20261006 ZJH OK 与否
    slot.nCandidate = 0;                        // 20261006 ZJH 模板 0
    // 20261006 ZJH 成功：主点、角度；对象槽另拷辅助点（之后的对位重构可能要用）
    if (r.bOk) {
        slot.coord.vPos = Vec2{r.dX, r.dY};     // 20261006 ZJH 主点
        slot.coord.dAngle = r.dAngleDeg;        // 20261006 ZJH 角度
        if (!bVirtual) {                        // 20261031 ZJH 对象槽才拷辅助点
            for (std::size_t a = 0; a < slot.coord.arrAux.size() && a < r.arrAux.size(); ++a) {  // 20261031 ZJH 逐个辅助点拷
                slot.coord.arrAux[a] = Vec2{r.arrAux[a].dX, r.arrAux[a].dY};   // 20261006 ZJH 辅助点坐标
                slot.coord.arrAuxAngle[a] = r.arrAux[a].dAngle;                // 20261006 ZJH 辅助点角度
            }
        }
    }
    slot.axisPlatform = axisKeep;               // 20261006 ZJH 轴位
    // 20261006 ZJH 对象槽落盘（SaveObjectPosInfo：不在自动对位里就存，VA:21123-21126）；虚拟对象槽不落盘（BV 没有 SaveVirtualPosInfo）
    if (!bVirtual) {
        persistSearch(false, true);             // 20261031 ZJH 写盘保存对象结果槽
    }
    // 20261006 ZJH 定位失败
    if (!r.bOk) {
        // 20261006 ZJH 定位节点报未训练：按定位工具无效记（同拍照族，D-103），否则 2032
        if (!noteUntrained(vecRes, bVirtual ? AlignErrCode::SetVirtualAlnFail : AlignErrCode::ObjectSearchToolInvalid)) {
            // 20261031 ZJH 其余定位失败记 2032
            setError(AlignErrCode::SearchToolSearchFailed, {nPos});
        }
        *pWhy = bVirtual ? QCoreApplication::translate("AlignEngine", "[位置%1]虚拟对象定位失败").arg(nPos + 1)  // 20261031 ZJH 按侧给失败原因
                         : QCoreApplication::translate("AlignEngine", "[位置%1]对象定位失败").arg(nPos + 1);
        return false;  // 20261031 ZJH 失败
    }
    // 20261031 ZJH 日志记下示教结果与拍照轴位
    logProcess(QCoreApplication::translate("AlignEngine", "[位置%1]示教%2：(%3, %4, %5)，轴位 (%6, %7, %8)")
                   .arg(nPos + 1)
                   .arg(bVirtual ? QCoreApplication::translate("AlignEngine", "虚拟对象") : QCoreApplication::translate("AlignEngine", "对象"))
                   .arg(r.dX, 0, 'f', 3).arg(r.dY, 0, 'f', 3).arg(r.dAngleDeg, 0, 'f', 3)
                   .arg(axis.dX, 0, 'f', 6).arg(axis.dY, 0, 'f', 6).arg(axis.dD, 0, 'f', 6));
    setError(AlignErrCode::Ok);   // 20261006 ZJH 成功
    return true;                  // 20261006 ZJH 成功
}

// 20261031 ZJH 示教求虚拟对象偏移：核标定、结果槽与 D 轴，像素换平台后求每个位置的偏移
bool AlignEngine::teachCompute(int nEx, QString* pWhy) {
    // 20261006 ZJH 失败收尾：BV 只回 FALSE（对话框弹提示），Quartz 记 2036 eSetVirtualAlnFail
    auto failWith = [&](const QString& strMsg) -> bool {
        setError(AlignErrCode::SetVirtualAlnFail, {}, strMsg);   // 20261006 ZJH 记码
        *pWhy = strMsg;                                          // 20261006 ZJH 原因
        return false;                                            // 20261006 ZJH 恒假
    };
    // 20261006 ZJH 当前品种可用
    if (!productAvailable(nullptr)) {
        *pWhy = m_strLastError;  // 20261031 ZJH 原因交给示教状态
        return false;            // 20261031 ZJH 失败
    }
    // 20261006 ZJH BVA:38502-38511：求偏移前先 SetAlignExProductIndex(nEx)——对位工具的扩展号粘滞，之后的对位沿用（R-101 照抄；越界归 0）
    m_nExProductIndex = clampExIndex(nEx);
    const int nN = positionNum();                 // 20261006 ZJH 位置数
    const int e = m_nExProductIndex;              // 20261006 ZJH 扩展号
    const AlignLayout layout = m_ws.layout();     // 20261006 ZJH 形态
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261006 ZJH 当前品种的标定
    // 20261006 ZJH 没有标定记录
    if (!pRec) {
        // 20261031 ZJH 没有标定：失败
        return failWith(QCoreApplication::translate("AlignEngine", "品种 %1 没有标定数据").arg(m_nProduct + 1));
    }
    std::vector<CalibInfo> vecCalib;   // 20261006 ZJH 全部结果槽
    for (const AlignCalibSlot& slot : pRec->vecSlots) {  // 20261031 ZJH 拷出全部标定槽结果
        vecCalib.push_back(slot.info);                   // 20261031 ZJH 收集该槽标定结果
    }
    std::vector<CalibParam> vecParam;  // 20261006 ZJH 每个位置的标定参数
    for (const AlignCalibPosition& pos : pRec->vecPositions) {  // 20261031 ZJH 拷出各位置的标定参数
        vecParam.push_back(pos.param);  // 20261031 ZJH 收集该位置参数
    }
    // 20261006 ZJH ① 标定槽 k + N·e 存在就必须有效（BAT:24076-24086；不存在的 BV 跳过，Quartz 换算时再失败）
    for (int k = 0; k < nN; ++k) {
        const int c = k + nN * e;   // 20261006 ZJH 槽号
        if (c >= 0 && c < static_cast<int>(vecCalib.size()) && !vecCalib[static_cast<std::size_t>(c)].bValid) {  // 20261031 ZJH 槽存在但无效
            // 20261031 ZJH 标定槽无效：失败并点名槽号
            return failWith(QCoreApplication::translate("AlignEngine", "标定槽 %1 还没有有效的标定结果").arg(c + 1));
        }
    }
    // 20261006 ZJH ② 对象与虚拟对象结果全 OK、个数 = N（BAT:24088-24110）
    if (m_vecVirtualSlots.size() != nN || m_search.vecObject.size() != nN || m_vecObjectAxisAlign.size() != nN) {
        // 20261031 ZJH 结果槽数与位置数不一致：失败
        return failWith(QCoreApplication::translate("AlignEngine", "结果槽个数与位置数 %1 不一致").arg(nN));
    }
    // 20261031 ZJH 逐个位置核两张结果槽是否 OK
    for (int p = 0; p < nN; ++p) {
        // 20261006 ZJH 对象
        if (!m_search.vecObject[p].bValid) {
            // 20261031 ZJH 对象没定位成功：失败
            return failWith(QCoreApplication::translate("AlignEngine", "对象位置 %1 没有定位成功").arg(p + 1));
        }
        // 20261006 ZJH 虚拟对象
        if (!m_vecVirtualSlots[p].bValid) {
            // 20261031 ZJH 虚拟对象没定位成功：失败
            return failWith(QCoreApplication::translate("AlignEngine", "虚拟对象位置 %1 没有定位成功").arg(p + 1));
        }
    }
    // 20261006 ZJH ③ D 轴一致（BAT:24117-24135 分离、24315-24329 不分离；差 > 1e−6 即失败）
    std::vector<Axis3> vecObjAxis(m_vecObjectAxisAlign.begin(), m_vecObjectAxisAlign.end());   // 20261006 ZJH 对象拍照轴位
    std::vector<Axis3> vecVirtAxis;                                                           // 20261006 ZJH 虚拟对象拍照轴位
    for (const AlignSearchSlot& s : m_vecVirtualSlots) {  // 20261031 ZJH 逐个虚拟对象槽取拍照轴位
        vecVirtAxis.push_back(s.axisPlatform);            // 20261031 ZJH 收集轴位
    }
    if (!virtualObjectAxesConsistent(vecObjAxis, vecVirtAxis, m_ws.bTargetObjectSeparate)) {  // 20261031 ZJH D 轴不一致
        // 20261031 ZJH 失败并说明原因
        return failWith(QCoreApplication::translate("AlignEngine", "虚拟对象与对象拍照时的 D 轴不一致（差超过 1e-6）"));
    }
    // 20261006 ZJH ④ 像素 → 平台（GetObjectMarkPlatformPosEX / GetVirtualMarkPltfmPosEX，槽 c = i + N·e）。参与的位置：分离前半、不分离全部；
    // 换算失败 BV 沿用旧值，Quartz 直接失败（D-154）。对象换算结果写进 K-11 旧值表（BV 写成员 m_ObjectMarkPlatformPos）
    SlotLayout sl;                                       // 20261006 ZJH 槽布局（同对位计算）
    sl.nMarkNum = nN;                                    // 20261006 ZJH N
    sl.bExtensionEnabled = extensionEnabled();           // 20261006 ZJH 多扩展
    sl.nExtensionMax = m_ws.nCalibExtensionNum;          // 20261006 ZJH 扩展最大号
    sl.bSeparate = m_ws.bTargetObjectSeparate;           // 20261006 ZJH 分离
    sl.eTarAutoCalib = m_ws.options.eTargetAutoCalib;    // 20261006 ZJH 目标自标定模式
    const int nUse = m_ws.bTargetObjectSeparate ? nN / 2 : nN;   // 20261006 ZJH 参与的位置数
    std::vector<Vec2> vecObjPts(static_cast<std::size_t>(nN));   // 20261006 ZJH 对象平台点（不参与的为 0）
    std::vector<Vec2> vecVirtPts(static_cast<std::size_t>(nN));  // 20261006 ZJH 虚拟对象平台点
    if (m_vecObjectPlatCache.size() != static_cast<std::size_t>(nN)) {           // 20261031 ZJH 旧值表长度不对
        m_vecObjectPlatCache.assign(static_cast<std::size_t>(nN), CoordPos());   // 20261006 ZJH 旧值表长度跟位置数
    }
    // 20261031 ZJH 逐个参与的位置换算两套平台坐标
    for (int i = 0; i < nUse; ++i) {
        const int c = i + nN * e;   // 20261006 ZJH 槽号
        CoordPos op;                // 20261006 ZJH 对象平台坐标
        CoordPos vp;                // 20261006 ZJH 虚拟对象平台坐标
        // 20261031 ZJH 对象像点换平台坐标
        AlignStatus eSt = imageToPlatformSlot(vecCalib, vecParam, m_ws.platform, sl, c, m_search.vecObject[i].coord, m_vecObjectAxisAlign[i], &op);
        if (eSt != AlignStatus::Ok) {  // 20261031 ZJH 换算失败
            // 20261031 ZJH 失败并点名位置与状态
            return failWith(QCoreApplication::translate("AlignEngine", "对象位置 %1 换算平台坐标失败（%2）").arg(i + 1).arg(QString::fromLatin1(virtualStatusName(eSt))));
        }
        // 20261031 ZJH 虚拟对象像点换平台坐标
        eSt = imageToPlatformSlot(vecCalib, vecParam, m_ws.platform, sl, c, m_vecVirtualSlots[i].coord, m_vecVirtualSlots[i].axisPlatform, &vp);
        if (eSt != AlignStatus::Ok) {  // 20261031 ZJH 换算失败
            // 20261031 ZJH 失败并点名位置与状态
            return failWith(QCoreApplication::translate("AlignEngine", "虚拟对象位置 %1 换算平台坐标失败（%2）").arg(i + 1).arg(QString::fromLatin1(virtualStatusName(eSt))));
        }
        m_vecObjectPlatCache[static_cast<std::size_t>(i)] = op;   // 20261006 ZJH 旧值表（BV 原地写成员）
        vecObjPts[static_cast<std::size_t>(i)] = op.vPos;          // 20261006 ZJH 对象主点
        vecVirtPts[static_cast<std::size_t>(i)] = vp.vPos;         // 20261006 ZJH 虚拟对象主点
    }
    std::vector<Vec2> vecOff;   // 20261006 ZJH 求出的偏移（N 个，分离时后半为 0）
    // 20261006 ZJH ⑤ 求偏移（BAT:24152-24290 分离、24330-24455 不分离；位置数组合不支持或 Mark 坐标系退化即失败）
    const AlignStatus eSt = calcVirtualObjectOffsets(vecObjPts, vecVirtPts, layout, &vecOff);
    if (eSt != AlignStatus::Ok) {  // 20261031 ZJH 求偏移失败
        // 20261031 ZJH 失败并说明支持的位置数
        return failWith(QCoreApplication::translate("AlignEngine", "求虚拟对象偏移失败（%1）：只支持分离 4 位、不分离 2..6 位")
                            .arg(QString::fromLatin1(virtualStatusName(eSt))));
    }
    m_teach.vecOffsets = QVector<Vec2>(vecOff.begin(), vecOff.end());   // 20261006 ZJH 交给界面（存不存由界面再投 Save）
    // 20261006 ZJH 日志：每个位置的偏移
    for (std::size_t i = 0; i < vecOff.size(); ++i) {
        // 20261031 ZJH 日志逐个记下偏移
        logProcess(QCoreApplication::translate("AlignEngine", "虚拟对象偏移[%1]：(%2, %3)").arg(static_cast<int>(i) + 1)
                       .arg(vecOff[i].dX, 0, 'f', 6).arg(vecOff[i].dY, 0, 'f', 6));
    }
    setError(AlignErrCode::Ok);   // 20261006 ZJH 成功
    return true;                  // 20261006 ZJH 成功
}

// 20261031 ZJH 示教手输虚拟对象偏移：核标定、对象结果与 D 轴后原样收下
bool AlignEngine::teachComputeManual(int nEx, const QVector<Vec2>& vecManual, QString* pWhy) {
    // 20261006 ZJH 失败收尾（同 teachCompute）
    auto failWith = [&](const QString& strMsg) -> bool {
        setError(AlignErrCode::SetVirtualAlnFail, {}, strMsg);   // 20261006 ZJH 记码
        *pWhy = strMsg;                                          // 20261006 ZJH 原因
        return false;                                            // 20261006 ZJH 恒假
    };
    // 20261006 ZJH 当前品种可用
    if (!productAvailable(nullptr)) {
        *pWhy = m_strLastError;  // 20261031 ZJH 原因交给示教状态
        return false;            // 20261031 ZJH 失败
    }
    // 20261006 ZJH BVA:38514-38523：同样先 SetAlignExProductIndex(nEx)（粘滞，越界归 0）
    m_nExProductIndex = clampExIndex(nEx);
    const int nN = positionNum();   // 20261006 ZJH 位置数
    const int e = m_nExProductIndex;   // 20261006 ZJH 扩展号
    const std::shared_ptr<const AlignCalibRecord> pRec = m_pStore->calib(m_nProduct);   // 20261006 ZJH 标定
    // 20261006 ZJH ① 标定槽存在就必须有效（FV:963-972）
    if (pRec) {
        for (int k = 0; k < nN; ++k) {  // 20261031 ZJH 逐个位置的标定槽
            const int c = k + nN * e;   // 20261006 ZJH 槽号
            if (c >= 0 && c < pRec->vecSlots.size() && !pRec->vecSlots[c].info.bValid) {  // 20261031 ZJH 槽存在但无效
                // 20261031 ZJH 标定槽无效：失败并点名槽号
                return failWith(QCoreApplication::translate("AlignEngine", "标定槽 %1 还没有有效的标定结果").arg(c + 1));
            }
        }
    }
    // 20261006 ZJH ② 对象结果全 OK（FV:974-982）
    for (int p = 0; p < nN; ++p) {
        if (p >= m_search.vecObject.size() || !m_search.vecObject[p].bValid) {  // 20261031 ZJH 槽缺失或没定位成功
            // 20261031 ZJH 对象没定位成功：失败
            return failWith(QCoreApplication::translate("AlignEngine", "对象位置 %1 没有定位成功").arg(p + 1));
        }
    }
    // 20261006 ZJH ③ 对象各次拍照的 D 轴一致（FV:984-989，全部对象轴位都比，不分前后半）
    const std::vector<Axis3> vecObjAxis(m_vecObjectAxisAlign.begin(), m_vecObjectAxisAlign.end());   // 20261006 ZJH 对象轴位
    if (!virtualObjectAxesConsistent(vecObjAxis, std::vector<Axis3>(), false)) {                     // 20261031 ZJH D 轴不一致
        // 20261031 ZJH 失败并说明原因
        return failWith(QCoreApplication::translate("AlignEngine", "对象各次拍照的 D 轴不一致（差超过 1e-6）"));
    }
    std::vector<Vec2> vecOut;   // 20261006 ZJH 交回的偏移
    // 20261006 ZJH ④ 只收不分离 2 位、个数 = N，手输值原样（FV:990-1031；BV 另算 Mark 坐标系角只为日志，Quartz 不算，D-154）
    const AlignStatus eSt = manualVirtualObjectOffsets(std::vector<Vec2>(vecManual.begin(), vecManual.end()), m_ws.layout(), &vecOut);
    if (eSt != AlignStatus::Ok) {  // 20261031 ZJH 收不下
        // 20261031 ZJH 按原因给出不支持或个数不对的说明
        return failWith(eSt == AlignStatus::NotSupported
                            ? QCoreApplication::translate("AlignEngine", "手输虚拟对象偏移只支持不分离 2 位置")
                            : QCoreApplication::translate("AlignEngine", "手输偏移个数 %1 与位置数 %2 不一致").arg(vecManual.size()).arg(nN));
    }
    m_teach.vecOffsets = QVector<Vec2>(vecOut.begin(), vecOut.end());   // 20261006 ZJH 交给界面
    setError(AlignErrCode::Ok);   // 20261006 ZJH 成功
    return true;                  // 20261006 ZJH 成功
}

// 20261031 ZJH 示教存偏移：品种开着虚拟对象时，把偏移写进第 nEx 扩展块并落盘
bool AlignEngine::teachSave(int nEx, const QVector<Vec2>& vecOffsets, QString* pWhy) {
    // 20261006 ZJH SetAndSaveVirtualMarkOffset（VA:38667-38790）：CheckSysParamIsSafe → CheckProductIsSafe → CheckObjectSearchToolValid
    if (!productAvailable(nullptr) || !objectToolsValid()) {
        *pWhy = m_strLastError;   // 20261006 ZJH 已记码
        return false;             // 20261031 ZJH 失败
    }
    bool bProdOk = false;                                                // 20261006 ZJH 取到没有
    const AlignProduct product = effectiveProduct(m_nProduct, &bProdOk);  // 20261006 ZJH 品种数据（现取，不受 D-149 锁存影响）
    // 20261006 ZJH 品种没开虚拟对象：什么都不改、返回成功（VA:38772「if (TRUE == m_bVirtualObjectMarkEnable)」之外直接 return TRUE）
    if (!bProdOk || !product.bVirtualObjectEnable) {
        // 20261031 ZJH 日志说明没开虚拟对象，不改品种
        logProcess(QCoreApplication::translate("AlignEngine", "存虚拟对象偏移：当前品种没开虚拟对象 Mark，什么都不改"));
        setError(AlignErrCode::Ok);  // 20261031 ZJH 按成功处理
        return true;                 // 20261031 ZJH 什么都不改也回成功
    }
    const int nN = positionNum();   // 20261006 ZJH 位置数
    // 20261006 ZJH 个数必须等于位置数（VA:38776-38779，否则返回 FALSE）
    if (vecOffsets.size() != nN) {
        // 20261031 ZJH 拼出个数不一致的说明
        const QString strMsg = QCoreApplication::translate("AlignEngine", "要存的偏移个数 %1 与位置数 %2 不一致").arg(vecOffsets.size()).arg(nN);
        setError(AlignErrCode::SetVirtualAlnFail, {}, strMsg);  // 20261031 ZJH 记虚拟 Mark 设置失败
        *pWhy = strMsg;  // 20261031 ZJH 原因交给示教状态
        return false;    // 20261031 ZJH 失败
    }
    // 20261006 ZJH 扩展号（界面所选，不改对位工具的扩展号）。20261007 ZJH 评审 m1（D-154 ④ 订正）：越出 [0, 扩展数] 时 BV 逐项
    // SetVirtualObjectMarkOffset(k + N·e) 下标越界返回 FALSE、不写（vsAlignToolParam.cpp:4938-4949），且不看返回值照样回 TRUE——一项都写不进；
    // Quartz 一项不写、这一步回失败并点名（修前按 0 写进了第 0 块）。只到界面，PLC 不可见。
    //（求偏移 / 手输经 SetAlignExProductIndex，BV 那里越界本就归 0，BAT:24896-24908，照抄）
    if (nEx < 0 || nEx > m_ws.nCalibExtensionNum) {
        // 20261031 ZJH 拼出扩展号越界的说明
        const QString strMsg = QCoreApplication::translate("AlignEngine", "存虚拟对象偏移的扩展号 %1 不在 0..%2（扩展数）：一项都没写")
                                   .arg(nEx).arg(m_ws.nCalibExtensionNum);   // 20261007 ZJH 点名扩展号与合法范围
        setError(AlignErrCode::SetVirtualAlnFail, {}, strMsg);   // 20261007 ZJH 记 2036（同示教其余失败）
        *pWhy = strMsg;                                          // 20261007 ZJH 原因交给示教状态
        return false;                                            // 20261007 ZJH 失败
    }
    const int e = nEx;                                     // 20261006 ZJH 扩展号（已核在 [0, 扩展数]）
    const int nLen = nN * (1 + m_ws.nCalibExtensionNum);   // 20261006 ZJH 偏移表应有的项数
    QString strErr;   // 20261006 ZJH 落盘失败原因
    // 20261006 ZJH 写第 k + N·e 项并落盘（SaveProductDataInfo 整份写）；表短的先补 0 到 N·(1 + 扩展数)
    const bool bSaved = persistProductEdit(m_nProduct, [&](AlignProduct& p) {
        if (p.vecVirtualObjectOffset.size() < nLen) {  // 20261031 ZJH 表短于应有项数
            p.vecVirtualObjectOffset.resize(nLen);   // 20261006 ZJH 补 0
        }
        for (int k = 0; k < nN; ++k) {               // 20261031 ZJH 逐个位置写一项
            p.vecVirtualObjectOffset[k + nN * e] = OffsetEntry{vecOffsets[k].dX, vecOffsets[k].dY, 0.0};   // 20261006 ZJH Mark 坐标系 mm，D 恒 0
        }
    }, &strErr);  // 20261031 ZJH 落盘失败原因写进它
    // 20261006 ZJH 落盘失败（BV 不检查 SaveProductDataInfo，照样回成功；Quartz 回失败、内存也不变）
    if (!bSaved) {
        setError(AlignErrCode::SaveProductDataFail, {}, strErr);  // 20261031 ZJH 记落盘失败原因
        *pWhy = strErr;  // 20261031 ZJH 原因交给示教状态
        return false;    // 20261031 ZJH 失败
    }
    // 20261031 ZJH 日志记下品种、扩展号与写入项数
    logProcess(QCoreApplication::translate("AlignEngine", "存虚拟对象偏移：品种 %1、扩展 %2，%3 项").arg(m_nProduct + 1).arg(e + 1).arg(nN));
    setError(AlignErrCode::Ok);   // 20261006 ZJH 成功（对位工具的偏移表随即生效：BV SetObjectMarkToVirtualMarkOffset，Quartz 每条指令现取）
    return true;                  // 20261006 ZJH 成功
}

}  // namespace quartz::align
