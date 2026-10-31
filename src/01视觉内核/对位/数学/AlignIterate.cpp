// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：精度判定与迭代决策的实现（接口说明见 AlignIterate.h）
#include "AlignIterate.h"
#include <cmath>    // std::fabs
#include <cstddef>  // std::size_t

namespace quartz::align {

namespace {

// 20261005 ZJH 三轴都达标：|D| ≤ εD ∧ |Y| ≤ εY ∧ |X| ≤ εX（含等号；NaN 一律不达标）
bool withinXyd(const Pose& pose, const AlignPrecision& prec) {
    return std::fabs(pose.dDeg) <= prec.dD && std::fabs(pose.dY) <= prec.dY && std::fabs(pose.dX) <= prec.dX;  // 20261005 ZJH 返回是否达标
}

// 20261005 ZJH 只看 XY：|Y| ≤ εY ∧ |X| ≤ εX（XY 类平台不看角）
bool withinXy(const Pose& pose, const AlignPrecision& prec) {
    return std::fabs(pose.dY) <= prec.dY && std::fabs(pose.dX) <= prec.dX;  // 20261005 ZJH 返回是否达标
}

// 20261005 ZJH 平台是否按「平台偏差 X、Y」判定（XYPD / XY / X / Y，BAT:26491、26521）
bool judgesPlatformXy(PlatformType eType) {
    return eType == PlatformType::XYPD || eType == PlatformType::XY || eType == PlatformType::X || eType == PlatformType::Y;  // 20261005 ZJH 返回
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 判定
// ---------------------------------------------------------------------------

AlignFinishState isAlignFinished(int nTimes, bool bMul, PlatformType eType, const Pose& poseProduct, const Pose& posePlatform,
                                 const AlignPrecision& prec) {
    const bool bWithinTimes = (nTimes <= prec.nMaxTimes);  // 20261005 ZJH 次数未超：n ≤ M
    bool bOk = false;                                      // 20261005 ZJH 是否达标
    // 20261005 ZJH bMul 只对 XYPD 生效：比平台偏差 D、Y、X（BAT:26444-26488）
    if (bMul && eType == PlatformType::XYPD) {
        bOk = withinXyd(posePlatform, prec);  // 20261005 ZJH 平台三轴
    } else if (judgesPlatformXy(eType)) {     // 20261031 ZJH XY 类平台：只按平台偏差 X、Y 判
        bOk = withinXy(posePlatform, prec);   // 20261005 ZJH XYPD / XY / X / Y：平台 X、Y（不看角）
    } else {                 // 20261031 ZJH 其余平台：按产品偏差三轴判
        bOk = withinXyd(poseProduct, prec);   // 20261005 ZJH XYD、UVW 等：产品偏差三轴
    }
    AlignFinishState state;  // 20261005 ZJH 结果
    state.bSuccess = bOk;    // 20261005 ZJH m_bIsAlignerSuccess = 是否达标
    // 20261005 ZJH n ≤ M：达标才结束；n > M：必结束（成功与否看达标）
    state.bFinished = bWithinTimes ? bOk : true;
    return state;  // 20261005 ZJH 返回
}

// 20261031 ZJH 按精度类型判单次是否达标：产品偏差或平台偏差三轴
bool isAlignPrecisionFinished(const Pose& poseProduct, const Pose& posePlatform, const AlignPrecision& prec) {
    // 20261005 ZJH 类型 0：产品偏差三轴
    if (prec.eType == PrecisionType::Product) {
        return withinXyd(poseProduct, prec);  // 20261005 ZJH 返回是否达标
    }
    // 20261005 ZJH 类型 1：平台偏差三轴
    if (prec.eType == PrecisionType::Platform) {
        return withinXyd(posePlatform, prec);  // 20261005 ZJH 返回是否达标
    }
    return false;  // 20261005 ZJH 其它值（导入越界）：switch default 恒 FALSE
}

// 20261031 ZJH 判对位次数是否已用尽
bool isAlignTimeFinished(int nTimes, int nMaxTimes) {
    return nTimes > nMaxTimes;  // 20261005 ZJH n > M 即次数用尽
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 迭代决策
// ---------------------------------------------------------------------------

AlignStatus decideIterateRound(const IterateConfig& cfg, int nRound, const Pose& poseProduct, const Pose& posePlatform,
                               IterateDecision* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nMax = cfg.prec.nMaxTimes;  // 20261005 ZJH 最大次数 M
    // 20261005 ZJH M < 0：BV 循环一轮不跑就回成功（未对位报成功），本库拒绝（【修】）；轮次也必须在 [0, M]
    if (nMax < 0 || nRound < 0 || nRound > nMax) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const bool bOffsetNoSend = cfg.bTargetOffsetEnabled && !cfg.bSendTargetOffsetToPlc;  // 20261005 ZJH 补偿开、不发 PLC
    const bool bOffsetSend = cfg.bTargetOffsetEnabled && cfg.bSendTargetOffsetToPlc;     // 20261005 ZJH 补偿开、发 PLC
    IterateDecision dec;  // 20261005 ZJH 决策
    // 20261005 ZJH ① 一次对位模式（XVA:58240-58420）：算完即动、动完即回成功，不判精度
    if (cfg.bAlignOneTime) {
        dec.eAction = IterateAction::MoveAndReplySuccess;      // 20261005 ZJH 动作
        dec.bCheckOverRun = true;                              // 20261005 ZJH 先判超限
        dec.bOverRunAddsTargetOffset = cfg.bTargetOffsetEnabled;  // 20261005 ZJH C + 原始补偿（直接相加）
        dec.bMove = true;                                      // 20261005 ZJH 下发
        dec.bMoveAddsTargetOffset = bOffsetNoSend;             // 20261005 ZJH 不发 PLC 时补偿叠进运动量
        dec.bSnapAfterMove = false;                            // 20261005 ZJH 不再拍
        dec.bReply = true;                                     // 20261005 ZJH 回复
        dec.bReplySuccess = true;                              // 20261005 ZJH 回成功
        dec.bReplyWithBackupAbs = bOffsetSend;                 // 20261005 ZJH 发 PLC 时附带补偿后绝对位
        dec.nReportTimes = nRound + 1;                         // 20261005 ZJH 次数记 i+1
        *pOut = dec;                                           // 20261005 ZJH 写出
        return AlignStatus::Ok;                                // 20261005 ZJH 成功
    }
    // 20261005 ZJH ② 第 i≥1 轮判 IsAlignFinished(i+1)；第 0 轮不判（XVA:58437 的 i!=0）
    if (nRound != 0) {
        dec.finish = isAlignFinished(nRound + 1, cfg.bMul, cfg.eType, poseProduct, posePlatform, cfg.prec);  // 20261005 ZJH 判定
        // 20261005 ZJH 结束：成功或次数用尽
        if (dec.finish.bFinished) {
            dec.nReportTimes = nRound;  // 20261005 ZJH 次数记 i
            dec.bReply = true;          // 20261005 ZJH 回复
            // 20261005 ZJH 达标
            if (dec.finish.bSuccess) {
                dec.bReplySuccess = true;  // 20261005 ZJH 回成功
                // 20261005 ZJH 补偿开、不发 PLC：再走一步（残差 + 补偿）
                if (bOffsetNoSend) {
                    dec.eAction = IterateAction::ExtraMoveAndReplySuccess;  // 20261005 ZJH 动作
                    dec.bCheckOverRun = true;                               // 20261005 ZJH 判超限
                    dec.bOverRunAddsTargetOffset = true;                    // 20261005 ZJH C + 原始补偿
                    dec.bMove = true;                                       // 20261005 ZJH 下发
                    dec.bMoveAddsTargetOffset = true;                       // 20261005 ZJH A + 补偿
                } else {  // 20261031 ZJH 补偿不开或发 PLC：不再走一步
                    dec.eAction = IterateAction::ReplySuccess;  // 20261005 ZJH 直接回成功
                    dec.bCheckOverRun = bOffsetSend;            // 20261005 ZJH 发 PLC 时先判 C + 补偿超限
                    dec.bOverRunAddsTargetOffset = bOffsetSend;  // 20261005 ZJH 同上
                    dec.bReplyWithBackupAbs = bOffsetSend;      // 20261005 ZJH 补偿后绝对位写 B+72
                }
            } else {  // 20261031 ZJH 次数用尽仍未达标
                dec.eAction = IterateAction::ReplyFailNumOver;  // 20261005 ZJH 次数用尽仍不达标
                dec.bReplySuccess = false;                      // 20261005 ZJH 回失败（eMulAlignNumOver）
            }
            *pOut = dec;             // 20261005 ZJH 写出
            return AlignStatus::Ok;  // 20261005 ZJH 成功
        }
    }
    // 20261005 ZJH ③ 未结束（含第 0 轮）：判超限（C，不含补偿）→ 下发 A（不含补偿）
    dec.eAction = IterateAction::MoveAndSnap;   // 20261005 ZJH 动作
    dec.bCheckOverRun = true;                   // 20261005 ZJH 判超限
    dec.bOverRunAddsTargetOffset = false;       // 20261005 ZJH 循环中不带补偿
    dec.bMove = true;                           // 20261005 ZJH 下发
    dec.bMoveAddsTargetOffset = false;          // 20261005 ZJH 循环中不带补偿
    dec.bSnapAfterMove = (nRound < nMax);       // 20261005 ZJH 还有下一轮才拍；M=0 时落到循环外
    dec.nReportTimes = nRound + 1;              // 20261005 ZJH 次数记 i+1
    // 20261005 ZJH 没有下一轮（只可能是 M=0）：循环外直接回成功、不判精度（X-49【兼】，XVA:58883）
    if (!dec.bSnapAfterMove) {
        dec.bReply = true;         // 20261005 ZJH 回复
        dec.bReplySuccess = true;  // 20261005 ZJH 回成功
    }
    *pOut = dec;             // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH 用给定的逐轮偏差模拟整段迭代，统计拍照、下发次数与最终结果
AlignStatus simulateIterate(const IterateConfig& cfg, const std::vector<IterateRoundOffsets>& vecRounds, IterateTrace* pTrace) {
    // 20261005 ZJH 输出指针校验与 M 校验
    if (pTrace == nullptr || cfg.prec.nMaxTimes < 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    IterateTrace trace;  // 20261005 ZJH 局部轨迹
    // 20261005 ZJH BV 循环 for i = 0…M
    for (int i = 0; i <= cfg.prec.nMaxTimes; ++i) {
        // 20261005 ZJH 需要第 i 轮的偏差但调用方没给
        if (static_cast<std::size_t>(i) >= vecRounds.size()) {
            return AlignStatus::NotEnoughPoints;  // 20261005 ZJH 偏差序列不够
        }
        ++trace.nSnaps;  // 20261005 ZJH 每轮先拍对象
        const IterateRoundOffsets& round = vecRounds[static_cast<std::size_t>(i)];  // 20261005 ZJH 本轮偏差
        IterateDecision dec;  // 20261005 ZJH 本轮决策
        // 20261005 ZJH 决策（参数已校验，不会失败）
        const AlignStatus eDec = decideIterateRound(cfg, i, round.poseProduct, round.posePlatform, &dec);
        // 20261005 ZJH 兜底透传
        if (eDec != AlignStatus::Ok) {
            return eDec;  // 20261005 ZJH 透传
        }
        trace.vecActions.push_back(dec.eAction);  // 20261005 ZJH 记录动作
        // 20261005 ZJH 下发计数
        if (dec.bMove) {
            ++trace.nMoves;  // 20261005 ZJH 一次 MMVA
        }
        // 20261005 ZJH 本轮回复即结束
        if (dec.bReply) {
            trace.bSuccess = dec.bReplySuccess;                                        // 20261005 ZJH 结果
            trace.bFailNumOver = (dec.eAction == IterateAction::ReplyFailNumOver);     // 20261005 ZJH 失败原因
            trace.nReportTimes = dec.nReportTimes;                                     // 20261005 ZJH 次数
            *pTrace = trace;                                                           // 20261005 ZJH 写出
            return AlignStatus::Ok;                                                    // 20261005 ZJH 成功
        }
    }
    // 20261005 ZJH 走不到：M ≥ 1 时第 M 轮必结束，M = 0 时第 0 轮必回复；兜底按「序列不够」处理
    return AlignStatus::NotEnoughPoints;
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 拍对象时的轴位来源
// ---------------------------------------------------------------------------

ObjectAxisSource selectObjectAxisSource(const ObjectAxisSourceInput& in) {
    const bool bLaterAutoRound = in.bAutoAlign && in.nAlignTime > 1;  // 20261005 ZJH 自驱闭环且不是第 1 次拍对象
    // 20261005 ZJH ① 不要求每次询问 ∧ 第 2 轮起：信任视觉自己上轮下发的绝对位，不通信（XVA:20343-20347）
    if (!in.bAskStagePosEachMove && bLaterAutoRound) {
        return ObjectAxisSource::LastMoveAbsolute;  // 20261005 ZJH S-ITR-06
    }
    // 20261005 ZJH ② 对象各位置共用拍照轴位（XVA:20350-20368）
    if (in.bObjectPosSame) {
        // 20261005 ZJH 每次都问 ∧ 第 2 轮起：通信读；其余复制缓存
        return (in.bAskStagePosEachMove && bLaterAutoRound) ? ObjectAxisSource::ReadPlc : ObjectAxisSource::CachedObjectAxis;
    }
    // 20261005 ZJH ③ 指令自带轴位（XVA:20371-20381）
    if (in.bCmdParamAxisPosEnable) {
        // 20261005 ZJH 第 2 轮起通信读；非自驱或首轮用指令参数
        return bLaterAutoRound ? ObjectAxisSource::ReadPlc : ObjectAxisSource::CommandParam;
    }
    return ObjectAxisSource::ReadPlc;  // 20261005 ZJH ④ 其余一律通信读 PLC（XVA:20384）
}

// 20261031 ZJH 算下发到位后平台的当前轴位
Axis3 currentAxisAfterMove(const Axis3& axisSent, const Axis3& axisObjectSnap, PlatformType eType) {
    // 20261005 ZJH XYPD：D 装在目标侧，「D 角度不累加」——X、Y 取下发值，D 保持对象拍照时的读数（XVA:58337-58357）
    if (eType == PlatformType::XYPD) {
        return Axis3{axisSent.dX, axisSent.dY, axisObjectSnap.dD};  // 20261005 ZJH 返回混合轴位
    }
    return axisSent;  // 20261005 ZJH 其余平台：当前位 = 下发并到位的绝对位 A（XVA:58360）
}

}  // namespace quartz::align
