// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 4 条）：BV 寄存器协议语义层的实现（接口与规格说明见 BvLink.h）
#include "BvLink.h"
#include <algorithm>   // std::clamp / std::max
#include <limits>      // std::numeric_limits：int16 范围
#include <thread>      // std::this_thread::sleep_for：MMVA 轮询间隔

namespace quartz::align {

namespace {

// 20261005 ZJH 有符号 16 位 → 线上的无符号字（位模式不变）
quint16 toWord(std::int16_t n) {
    return static_cast<quint16>(static_cast<std::uint16_t>(n));   // 20261005 ZJH 例：−1 → 0xFFFF
}

// 20261005 ZJH 线上的无符号字 → 有符号 16 位（位模式不变）
std::int16_t fromWord(quint16 w) {
    return static_cast<std::int16_t>(w);   // 20261005 ZJH 例：0xFFFF → −1
}

// 20261005 ZJH 一个 int32 追加成两个字：低字在低地址（S-FRM-04；BvNumeric 的拆分与 BV DoubleWordToWord 同口径）
void appendDword(std::int32_t nValue, QVector<quint16>* pWords) {
    std::int16_t nLow = 0;                     // 20261005 ZJH 低 16 位
    std::int16_t nHigh = 0;                    // 20261005 ZJH 高 16 位
    bvSplitDWord(nValue, &nLow, &nHigh);       // 20261005 ZJH 拆
    pWords->push_back(toWord(nLow));           // 20261005 ZJH 低字在前
    pWords->push_back(toWord(nHigh));          // 20261005 ZJH 高字在后
}

// 20261005 ZJH 已经过的毫秒数（单调时钟）
std::int64_t elapsedMs(std::chrono::steady_clock::time_point tStart) {
    const auto dur = std::chrono::steady_clock::now() - tStart;                        // 20261005 ZJH 时长
    return std::chrono::duration_cast<std::chrono::milliseconds>(dur).count();         // 20261005 ZJH 换成毫秒
}

// 20261005 ZJH 报告：编帧失败（一帧都没写）
BvIoReport encodeFailure() {
    BvIoReport rep;                       // 20261005 ZJH 报告
    rep.bOk = false;                      // 20261005 ZJH 失败
    rep.eError = BvIoError::Encode;       // 20261005 ZJH 分类：我方编不出
    return rep;                           // 20261005 ZJH 返回
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 自由函数
// ---------------------------------------------------------------------------

int bvPollDelayMs(BvPollStatus eStatus) {
    // 20261005 ZJH 主循环：没收到指令（含读失败、清零失败）Sleep(80)；处理完一条指令 Sleep(5)（VA.cpp:1295、1335、5688）
    switch (eStatus) {
        case BvPollStatus::NoTrigger:   return kBvPollIdleMs;       // 20261005 ZJH 未触发
        case BvPollStatus::ReadFailed:  return kBvPollIdleMs;       // 20261005 ZJH 读失败
        case BvPollStatus::BadReply:    return kBvPollIdleMs;       // 20261005 ZJH 应答不对
        case BvPollStatus::ClearFailed: return kBvPollIdleMs;       // 20261005 ZJH 清零失败：ReceiveCommPlcReg 返回 FALSE
        case BvPollStatus::Command:     return kBvAfterCommandMs;   // 20261005 ZJH 指令处理完
    }
    return kBvPollIdleMs;   // 20261005 ZJH 兜底（已全覆盖）
}

// 20261031 ZJH 这一类指令要不要报警
bool bvCommandClassAlarms(BvCommandClass eClass) {
    // 20261005 ZJH 报警的：未知 / 已注释 / 换算失败（报警 5001）、握手失败；不报警的：正常、视觉主动、握手前 P1≠10 的 FCHK
    switch (eClass) {
        case BvCommandClass::Normal:            return false;   // 20261005 ZJH 交执行体
        case BvCommandClass::Commented:         return true;    // 20261005 ZJH 报警 5001
        case BvCommandClass::VisionSide:        return false;   // 20261005 ZJH 只清触发
        case BvCommandClass::Unknown:           return true;    // 20261005 ZJH 报警 5001
        case BvCommandClass::AxisConvertFailed: return true;    // 20261005 ZJH 按未知
        case BvCommandClass::HandshakeRejected: return true;    // 20261005 ZJH 「握手失败」
        case BvCommandClass::HandshakeIgnored:  return false;   // 20261005 ZJH 静默丢弃
    }
    return true;   // 20261005 ZJH 兜底（已全覆盖）
}

// 20261031 ZJH 指令分类的英文名，供日志用
const char* bvCommandClassName(BvCommandClass eClass) {
    // 20261005 ZJH 日志用英文名
    switch (eClass) {
        case BvCommandClass::Normal:            return "Normal";              // 20261005 ZJH 正常
        case BvCommandClass::Commented:         return "Commented";           // 20261005 ZJH 已注释
        case BvCommandClass::VisionSide:        return "VisionSide";          // 20261005 ZJH 视觉主动码
        case BvCommandClass::Unknown:           return "Unknown";             // 20261005 ZJH 未知
        case BvCommandClass::AxisConvertFailed: return "AxisConvertFailed";   // 20261005 ZJH 换算失败
        case BvCommandClass::HandshakeRejected: return "HandshakeRejected";   // 20261005 ZJH 握手失败
        case BvCommandClass::HandshakeIgnored:  return "HandshakeIgnored";    // 20261005 ZJH 握手前的非法 FCHK
    }
    return "Unknown";   // 20261005 ZJH 兜底（已全覆盖）
}

// 20261031 ZJH MMVA 等待状态的英文名，供日志用
const char* bvMmvaStateName(BvMmvaState eState) {
    // 20261005 ZJH 日志用英文名
    switch (eState) {
        case BvMmvaState::Idle:        return "Idle";          // 20261005 ZJH 未下发
        case BvMmvaState::Waiting:     return "Waiting";       // 20261005 ZJH 等待中
        case BvMmvaState::Arrived:     return "Arrived";       // 20261005 ZJH 到位
        case BvMmvaState::Rejected:    return "Rejected";      // 20261005 ZJH 判失败
        case BvMmvaState::TimedOut:    return "TimedOut";      // 20261005 ZJH 超时
        case BvMmvaState::Stopped:     return "Stopped";       // 20261005 ZJH 被停止
        case BvMmvaState::ClearFailed: return "ClearFailed";   // 20261005 ZJH 清零失败
        case BvMmvaState::SendFailed:  return "SendFailed";    // 20261005 ZJH 下发失败
        case BvMmvaState::LinkDown:    return "LinkDown";      // 20261005 ZJH 等待中链路不通
    }
    return "Idle";   // 20261005 ZJH 兜底（已全覆盖）
}

// ---------------------------------------------------------------------------
// 20261005 ZJH BvLink
// ---------------------------------------------------------------------------

BvLink::BvLink(IBvWordIo* pIo, const BvLinkOptions& opts)
    : m_pIo(pIo),                                                        // 20261005 ZJH 借用字读写接口
      m_opts(opts),                                                      // 20261005 ZJH 存配置
      m_map(opts.nBaseAddr, opts.eMode, opts.bCombined, opts.areas) {}   // 20261005 ZJH 由配置建寄存器地图

// 20261031 ZJH 指令的回显码，按当前寄存器模式取
int BvLink::echoCode(BvCmd eCmd) const {
    return bvEchoCode(eCmd, m_opts.eMode);   // 20261005 ZJH 按模式取码
}

// 20261031 ZJH 结果种类换成写给 PLC 的结果码，双字与单字取值不同
int BvLink::resultCode(BvResultKind eKind) const {
    const bool bDword = (m_opts.eMode == BvRegMode::DoubleWord);   // 20261005 ZJH 双字模式
    // 20261005 ZJH 05 §7.3 表逐行
    switch (eKind) {
        case BvResultKind::Ok:             return bDword ? 0 : 1;                           // 20261005 ZJH 成功
        case BvResultKind::Fail:           return bDword ? -1 : 2;                          // 20261005 ZJH 失败
        case BvResultKind::PrecisionRetry: return bDword ? m_opts.nRePlcSymbol : 3;         // 20261005 ZJH FACOOver
        case BvResultKind::FtocOk:         return bDword ? m_opts.nRePlcSymbolFtoc : 1;     // 20261005 ZJH FTOC 成功
        case BvResultKind::FalpLastOne:    return bDword ? 1 : 3;                           // 20261005 ZJH FALP 结果号 1（末颗）
        case BvResultKind::FalpEmptyTray:  return bDword ? -1 : 2;                          // 20261005 ZJH FALP 其它结果号（空盘，同失败）
        case BvResultKind::FalpResult2:    return bDword ? 2 : 3;                           // 20261005 ZJH FALP 单结果版 bResult==2（分体）
    }
    return bDword ? -1 : 2;   // 20261005 ZJH 兜底（已全覆盖）
}

// 20261031 ZJH 把一串整数按当前模式拆成字追加到 pWords，单字越界返回假
bool BvLink::appendScalars(const std::vector<int>& vecValues, QVector<quint16>* pWords) const {
    // 20261005 ZJH 逐值追加
    for (int nValue : vecValues) {
        // 20261005 ZJH 双字：每值拆成低字、高字（e_U=0，整数原样）
        if (m_opts.eMode == BvRegMode::DoubleWord) {
            appendDword(static_cast<std::int32_t>(nValue), pWords);   // 20261005 ZJH 两个字
            continue;                                                 // 20261005 ZJH 下一个
        }
        // 20261005 ZJH 单字：超出 int16 就拒绝（QZ-22【修】；BV 交给 DLL，基恩士会打出 8 位十六进制的非法帧）
        if (nValue < std::numeric_limits<std::int16_t>::min() || nValue > std::numeric_limits<std::int16_t>::max()) {
            return false;   // 20261005 ZJH 编不出
        }
        pWords->push_back(toWord(static_cast<std::int16_t>(nValue)));   // 20261005 ZJH 一个字
    }
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 从寄存器 eStart 起编一帧整数值，该模式没有这个寄存器或越界返回假
bool BvLink::frameScalars(BvReg eStart, const std::vector<int>& vecValues, BvFrame* pOut) const {
    const int nAddr = m_map.addr(eStart);   // 20261005 ZJH 起址
    // 20261005 ZJH 该模式没有这个寄存器
    if (nAddr < 0) {
        return false;   // 20261005 ZJH 编不出
    }
    BvFrame frame;            // 20261005 ZJH 新帧
    frame.nAddr = nAddr;      // 20261005 ZJH 起址
    // 20261005 ZJH 值 → 字
    if (!appendScalars(vecValues, &frame.vecWords)) {
        return false;   // 20261005 ZJH 单字越界
    }
    *pOut = frame;   // 20261005 ZJH 写出
    return true;     // 20261005 ZJH 成功
}

// 20261031 ZJH 编视觉触发帧
bool BvLink::frameTrigger(BvFrame* pOut) const {
    // 20261005 ZJH 视觉触发只写 1（VISION_CMD_VAL_TRIGGERED）；本类没有任何写 0 的路径（S-HSK-05）
    return frameScalars(BvReg::VisionCmdTrigger, {1}, pOut);
}

// 20261031 ZJH 编清 PLC 触发帧
bool BvLink::frameClearPlcTrigger(BvFrame* pOut) const {
    // 20261005 ZJH 清 PLC 触发：B+0 = 0（双字写 1 个双字 = 2 个字，单字写 1 个字；G1 #3 `WRS DM00100.H 0002 0000 0000`）
    return frameScalars(BvReg::PlcCmdTrigger, {0}, pOut);
}

// 20261031 ZJH 三轴物理量按倍率整数化，可按 YXD 交换前两个槽位
bool BvLink::packXyd(const Axis3& v, bool bApplyYxd, std::array<std::int32_t, 3>* pOut, AlignStatus* pStatus) const {
    std::int32_t nX = 0;   // 20261005 ZJH X 整数
    std::int32_t nY = 0;   // 20261005 ZJH Y 整数
    std::int32_t nD = 0;   // 20261005 ZJH D 整数
    AlignStatus eSt = bvPackDouble(v.dX, m_opts.exp.nX, &nX);   // 20261005 ZJH X 用 e_X
    // 20261005 ZJH Y 用 e_Y（前一步成功才继续）
    if (eSt == AlignStatus::Ok) {
        eSt = bvPackDouble(v.dY, m_opts.exp.nY, &nY);           // 20261031 ZJH Y 整数化
    }
    // 20261005 ZJH D 用 e_D
    if (eSt == AlignStatus::Ok) {
        eSt = bvPackDouble(v.dD, m_opts.exp.nD, &nD);  // 20261031 ZJH D 整数化
    }
    // 20261005 ZJH 回报状态（可空）
    if (pStatus != nullptr) {
        *pStatus = eSt;   // 20261005 ZJH 整数化状态
    }
    // 20261005 ZJH 任一轴整数化失败（越界 / 非有限）：不出结果
    if (eSt != AlignStatus::Ok || pOut == nullptr) {
        return false;   // 20261005 ZJH 失败
    }
    // 20261005 ZJH YXD：只交换前两个槽位，指数仍跟物理轴（S-REG-10、AC-15）
    if (bApplyYxd && m_opts.bYxd) {
        *pOut = {nY, nX, nD};   // 20261005 ZJH [Y, X, D]
    } else {                    // 20261031 ZJH 不交换：按 X、Y、D 顺序
        *pOut = {nX, nY, nD};   // 20261005 ZJH [X, Y, D]
    }
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 三个整数按倍率还原成物理轴位，可按 YXD 交换
Axis3 BvLink::unpackXyd(const std::array<std::int32_t, 3>& anRaw, bool bApplyYxd) const {
    Axis3 axis;   // 20261005 ZJH 结果
    // 20261005 ZJH YXD：X 取 v[1]、Y 取 v[0]，D 仍取 v[2]（XYD.cpp:7080-7097）
    if (bApplyYxd && m_opts.bYxd) {
        axis.dX = bvUnpack(anRaw[1], m_opts.exp.nX);   // 20261005 ZJH X
        axis.dY = bvUnpack(anRaw[0], m_opts.exp.nY);   // 20261005 ZJH Y
    } else {  // 20261031 ZJH 不交换：v0 是 X、v1 是 Y
        axis.dX = bvUnpack(anRaw[0], m_opts.exp.nX);   // 20261005 ZJH X
        axis.dY = bvUnpack(anRaw[1], m_opts.exp.nY);   // 20261005 ZJH Y
    }
    axis.dD = bvUnpack(anRaw[2], m_opts.exp.nD);       // 20261005 ZJH D
    return axis;                                       // 20261005 ZJH 返回物理量
}

// 20261031 ZJH 从寄存器 eStart 起编一帧双字值
bool BvLink::frameDwords(BvReg eStart, const std::vector<std::int32_t>& vecValues, BvFrame* pOut) const {
    const int nAddr = m_map.addr(eStart);   // 20261005 ZJH 起址（B + 偏移）
    // 20261005 ZJH 该模式没有这个寄存器，或输出为空
    if (nAddr < 0 || pOut == nullptr) {
        return false;   // 20261005 ZJH 编不出
    }
    return frameAbsoluteDwords(nAddr, vecValues, pOut);   // 20261005 ZJH 起址已是绝对地址
}

// 20261031 ZJH 编目标轴位帧：三轴整数化后写到 MOVE_POS
bool BvLink::frameMovePos(const Axis3& v, bool bApplyYxd, BvFrame* pOut) const {
    std::array<std::int32_t, 3> anVals{};   // 20261005 ZJH 三个整数
    // 20261005 ZJH 整数化
    if (!packXyd(v, bApplyYxd, &anVals)) {
        return false;   // 20261005 ZJH 越界 / 非有限
    }
    return frameDwords(BvReg::MovePosX, {anVals[0], anVals[1], anVals[2]}, pOut);   // 20261005 ZJH B+64（单字 B+26）
}

// 20261031 ZJH 编备用轴位帧：三轴整数化后写到 MOVE_POS 备用区
bool BvLink::frameBackup(const Axis3& v, bool bApplyYxd, BvFrame* pOut) const {
    std::array<std::int32_t, 3> anVals{};   // 20261005 ZJH 三个整数
    // 20261005 ZJH 整数化
    if (!packXyd(v, bApplyYxd, &anVals)) {
        return false;   // 20261005 ZJH 越界 / 非有限
    }
    return frameDwords(BvReg::MovePosXBackup, {anVals[0], anVals[1], anVals[2]}, pOut);   // 20261005 ZJH B+72（单字 B+34）
}

// 20261031 ZJH 从绝对地址起编一帧双字值，不加基址
bool BvLink::frameAbsoluteDwords(int nAddr, const std::vector<std::int32_t>& vecValues, BvFrame* pOut) const {
    // 20261005 ZJH 地址为负或输出为空
    if (nAddr < 0 || pOut == nullptr) {
        return false;   // 20261005 ZJH 编不出
    }
    BvFrame frame;         // 20261005 ZJH 新帧
    frame.nAddr = nAddr;   // 20261005 ZJH 绝对起址（不加 B）
    frame.vecWords.reserve(static_cast<qsizetype>(vecValues.size()) * 2);   // 20261005 ZJH 每值 2 个字
    // 20261005 ZJH 逐值拆成低字、高字
    for (std::int32_t nValue : vecValues) {
        appendDword(nValue, &frame.vecWords);   // 20261005 ZJH 低字在前
    }
    *pOut = frame;   // 20261005 ZJH 写出
    return true;     // 20261005 ZJH 成功
}

// 20261031 ZJH 一串双字按每包上限切成多帧，各帧地址顺延
std::vector<BvFrame> BvLink::splitAbsoluteDwords(int nAddr, const std::vector<std::int32_t>& vecValues) const {
    std::vector<BvFrame> vecFrames;   // 20261005 ZJH 结果
    const int nMaxValues = std::max(1, m_opts.nMaxWriteRegAddrNum / 2);   // 20261005 ZJH 每包最多几个双字（缺省 200/2 = 100）
    const int nTotal = static_cast<int>(vecValues.size());              // 20261005 ZJH 总值数
    // 20261005 ZJH 逐包切（VA.cpp:42040-42080：第 i 包地址 = 起址 + 2·max·i）
    for (int nStart = 0, i = 0; nStart < nTotal; nStart += nMaxValues, ++i) {
        const int nCount = std::min(nMaxValues, nTotal - nStart);   // 20261005 ZJH 本包值数
        std::vector<std::int32_t> vecPart(vecValues.begin() + nStart, vecValues.begin() + nStart + nCount);   // 20261005 ZJH 本包内容
        BvFrame frame;   // 20261005 ZJH 本包帧
        // 20261005 ZJH 编帧（地址非负时不会失败）
        if (frameAbsoluteDwords(nAddr + 2 * nMaxValues * i, vecPart, &frame)) {
            vecFrames.push_back(frame);   // 20261005 ZJH 收一包
        }
    }
    return vecFrames;   // 20261005 ZJH 全部包
}

// 20261031 ZJH 编合帧结果块：触发、码、结果码与三个轴位一帧写完
bool BvLink::frameCombinedBlock(int nCode, int nResult, const std::array<std::int32_t, 3>& anAxis, int nValues, BvFrame* pOut) const {
    const int nAddr = m_map.addr(BvReg::VisionCmdTrigger);   // 20261005 ZJH 起址 B+50（单字 B+20）
    // 20261005 ZJH 块至少要放得下 [1, 码, R] 与 3 个轴值
    if (nAddr < 0 || pOut == nullptr) {
        return false;   // 20261005 ZJH 编不出
    }
    BvFrame frame;         // 20261005 ZJH 新帧
    frame.nAddr = nAddr;   // 20261005 ZJH 起址
    // 20261005 ZJH 双字：nValues 个 int32，轴位占最后 3 个（XYD.cpp:45874-45889 TransAxisCmdData）
    if (m_opts.eMode == BvRegMode::DoubleWord) {
        // 20261005 ZJH 块长不足 6 个值放不下
        if (nValues < 6) {
            return false;   // 20261005 ZJH 编不出
        }
        std::vector<std::int32_t> vecVals(static_cast<std::size_t>(nValues), 0);   // 20261005 ZJH 全 0（P2…P5 写 0）
        vecVals[0] = 1;                                                            // 20261005 ZJH 视觉触发
        vecVals[1] = nCode;                                                        // 20261005 ZJH 回显码
        vecVals[2] = nResult;                                                      // 20261005 ZJH 结果码
        vecVals[static_cast<std::size_t>(nValues - 3)] = anAxis[0];                // 20261005 ZJH 轴 1
        vecVals[static_cast<std::size_t>(nValues - 2)] = anAxis[1];                // 20261005 ZJH 轴 2
        vecVals[static_cast<std::size_t>(nValues - 1)] = anAxis[2];                // 20261005 ZJH 轴 3
        // 20261005 ZJH 逐值拆字
        for (std::int32_t nValue : vecVals) {
            appendDword(nValue, &frame.vecWords);   // 20261005 ZJH 低字在前
        }
        *pOut = frame;   // 20261005 ZJH 写出
        return true;     // 20261005 ZJH 成功
    }
    // 20261005 ZJH 单字：nValues 个字，前 3 个是 16 位的 [1, 码, R]，轴位是最后 6 个字（每轴低字、高字）
    if (nValues < 9) {
        return false;   // 20261005 ZJH 放不下
    }
    // 20261005 ZJH 头三个值（16 位，越界拒绝）
    if (!appendScalars({1, nCode, nResult}, &frame.vecWords)) {
        return false;   // 20261005 ZJH 编不出
    }
    // 20261005 ZJH 中间补 0 到 nValues − 6 个字
    while (frame.vecWords.size() < nValues - 6) {
        frame.vecWords.push_back(0);   // 20261005 ZJH P2…P4 写 0
    }
    // 20261005 ZJH 三个轴各拆成低字、高字（DoubleWordToWord，低字按有符号 16 位）
    for (std::int32_t nAxis : anAxis) {
        appendDword(nAxis, &frame.vecWords);   // 20261005 ZJH 低、高
    }
    *pOut = frame;   // 20261005 ZJH 写出
    return true;     // 20261005 ZJH 成功
}

// 20261031 ZJH 读块的字按当前模式还原成值
std::vector<std::int32_t> BvLink::blockValues(const QVector<quint16>& vecWords) const {
    std::vector<std::int32_t> vecVals;   // 20261005 ZJH 结果
    // 20261005 ZJH 双字：两两拼（低字在前）
    if (m_opts.eMode == BvRegMode::DoubleWord) {
        // 20261005 ZJH 每两个字一个值（奇数个字时最后一个落单的字丢弃——调用方先核过字数）
        for (qsizetype i = 0; i + 1 < vecWords.size(); i += 2) {
            vecVals.push_back(bvJoinDWord(fromWord(vecWords[i]), fromWord(vecWords[i + 1])));   // 20261005 ZJH 一个 int32
        }
        return vecVals;   // 20261005 ZJH 返回
    }
    // 20261005 ZJH 单字：每字按 int16 符号扩展（P 参数、码、触发都是 16 位）
    for (quint16 w : vecWords) {
        vecVals.push_back(fromWord(w));   // 20261005 ZJH 一个值
    }
    return vecVals;   // 20261005 ZJH 返回
}

// 20261031 ZJH 读一笔字，不重试，把成败归类写进报告
bool BvLink::readOnce(int nAddr, int nCount, QVector<quint16>* pWords, BvIoReport* pReport, bool bOpenLinkOnReject) {
    BvIoReport rep;                          // 20261005 ZJH 本次报告
    BvIoError eErr = BvIoError::None;        // 20261005 ZJH 失败分类
    QString strMsg;                          // 20261005 ZJH 失败原文
    bool bRead = false;                      // 20261005 ZJH 这一笔读成没成
    // 20261005 ZJH 有字读写接口才读：轮询读指令块允许被拒后补发开链路，其余读不允许（评审 R3，VA.cpp:6856-6883 只在轮询里）
    if (m_pIo != nullptr) {
        // 20261031 ZJH 按调用方要求选补发开链路或普通读
        bRead = bOpenLinkOnReject ? m_pIo->readWordsOpenLinkOnReject(nAddr, nCount, pWords, &eErr, &strMsg)
                                  : m_pIo->readWords(nAddr, nCount, pWords, &eErr, &strMsg);   // 20261005 ZJH 一笔读（不重发）
    }
    // 20261005 ZJH 没有字读写接口：按链路不通
    if (m_pIo == nullptr) {
        rep.bOk = false;                     // 20261005 ZJH 失败
        rep.eError = BvIoError::LinkDown;    // 20261005 ZJH 无链路
        rep.nFailedFrame = 0;                // 20261005 ZJH 第 0 帧
    } else if (!bRead) {                     // 20261031 ZJH 读失败：按接口给的分类记下
        rep.bOk = false;                     // 20261005 ZJH 读失败（不重试）
        rep.eError = eErr;                   // 20261005 ZJH 分类
        rep.strMsg = strMsg;                 // 20261005 ZJH 原文
        rep.nFailedFrame = 0;                // 20261005 ZJH 第 0 帧
    } else {  // 20261031 ZJH 读成功
        rep.nFramesDone = 1;                 // 20261005 ZJH 一帧读成功
    }
    // 20261005 ZJH 回报（可空）
    if (pReport != nullptr) {
        *pReport = rep;   // 20261005 ZJH 写出
    }
    return rep.bOk;   // 20261005 ZJH 结果
}

// 20261031 ZJH 轮询一次 PLC 指令块：读、清触发、解码分类，握手门在这里把关
BvPollStatus BvLink::pollCommand(BvCommand* pOut, BvIoReport* pReport) {
    // 20261005 ZJH 评审 R8：新的一轮轮询意味着上一条指令已经结束（BV 主循环执行完指令才回到循环头）；
    // 引擎忘了调 finishCommand 时在这里兜底，心跳最多耽误一拍
    m_bCommandActive = false;
    const int nWords = m_map.readBlockWords();   // 20261005 ZJH 读块字数（双字 14/20、单字 6/12）
    QVector<quint16> vecWords;                   // 20261005 ZJH 读回的字
    // 20261005 ZJH ① 读 B+0 起整块（通道在发送前清接收队列，S-FRM-05）；失败按未触发。
    // 只有这一种读允许被拒后补发开链路（串口 62 的 E1 → CR，S-FRM-02、05 §2.3.1「读指令块时」）
    if (!readOnce(m_map.addr(BvReg::PlcCmdTrigger), nWords, &vecWords, pReport, true)) {
        return BvPollStatus::ReadFailed;   // 20261005 ZJH 读失败（串口 62 的 E1 也走这里）
    }
    // 20261005 ZJH 字数不等于读块长度：按未触发（XYD.cpp:10578-10582）
    if (vecWords.size() != nWords) {
        return BvPollStatus::BadReply;   // 20261005 ZJH 应答不对
    }
    const std::vector<std::int32_t> vecVals = blockValues(vecWords);   // 20261005 ZJH 字 → 值
    // 20261005 ZJH v0 == 0：未触发；**任何非 0 都算触发**（日志里 14 也受理，§13 裁定 7）
    if (vecVals.empty() || vecVals[0] == 0) {
        return BvPollStatus::NoTrigger;   // 20261005 ZJH 未触发
    }
    // 20261005 ZJH ② 读到触发：下一帧一定是写 B+0=0（S-HSK-01）；失败则本轮作废、下一轮还会读到同一触发
    BvFrame clear;   // 20261005 ZJH 清零帧
    // 20261005 ZJH 编帧（不会失败：B+0 在两种模式下都存在）
    if (!frameClearPlcTrigger(&clear)) {
        // 20261005 ZJH 回报编帧失败
        if (pReport != nullptr) {
            *pReport = encodeFailure();   // 20261005 ZJH 编不出
        }
        return BvPollStatus::ClearFailed;   // 20261005 ZJH 不执行
    }
    const BvIoReport repClear = writeFrames({clear});   // 20261005 ZJH 写清零
    // 20261005 ZJH 回报清零结果（可空）
    if (pReport != nullptr) {
        *pReport = repClear;   // 20261005 ZJH 写出
    }
    // 20261005 ZJH 清零失败：本轮作废（ReceiveCommPlcReg 返回 FALSE，VA.cpp:6914-6917）
    if (!repClear.bOk) {
        return BvPollStatus::ClearFailed;   // 20261005 ZJH 不执行
    }
    m_bCommandActive = true;   // 20261005 ZJH 评审 R8：触发已清、指令交出——从此到 finishCommand 不写心跳
    // 20261005 ZJH 输出指针为空：触发已清，只是调用方不要内容
    if (pOut == nullptr) {
        return BvPollStatus::Command;   // 20261005 ZJH 已受理
    }

    // 20261005 ZJH ③ 解析：码、P、块尾轴位、类别
    BvCommand cmd;                                   // 20261005 ZJH 新指令
    cmd.vecBlock = vecVals;                          // 20261005 ZJH 整块留底
    cmd.nTrigger = vecVals[0];                       // 20261005 ZJH 触发值
    cmd.nCode = vecVals.size() > 1 ? vecVals[1] : 0;  // 20261005 ZJH 指令码
    cmd.nParamCount = (m_opts.eMode == BvRegMode::DoubleWord) ? 5 : 4;   // 20261005 ZJH 单字没有 P5
    // 20261005 ZJH P 参数：v[2..]（PLC 侧不用的位填 0）
    for (int k = 0; k < cmd.nParamCount; ++k) {
        const std::size_t nIdx = static_cast<std::size_t>(2 + k);   // 20261005 ZJH 块内下标
        cmd.anP[static_cast<std::size_t>(k)] = (nIdx < vecVals.size()) ? vecVals[nIdx] : 0;   // 20261005 ZJH 取值
    }
    const BvCommandInfo* pInfo = bvFindCommandByCode(cmd.nCode, m_opts.eMode, m_opts.bCompatSingleFgtcDwordCode);   // 20261005 ZJH 查表
    // 20261005 ZJH 分类
    if (pInfo == nullptr) {
        cmd.eClass = BvCommandClass::Unknown;   // 20261005 ZJH 表外值（230 等）
    } else {                      // 20261031 ZJH 查到了：按表项分类
        cmd.eCmd = pInfo->eCmd;   // 20261005 ZJH 指令
        // 20261005 ZJH 按大类
        switch (pInfo->eKind) {
            case BvCmdKind::PlcCommand:      cmd.eClass = BvCommandClass::Normal; break;       // 20261005 ZJH 正常
            case BvCmdKind::VisionInitiated: cmd.eClass = BvCommandClass::VisionSide; break;   // 20261005 ZJH 2/3/4/66
            case BvCmdKind::Commented:       cmd.eClass = BvCommandClass::Commented; break;    // 20261005 ZJH 已注释
        }
        // 20261005 ZJH 合帧且该指令带轴：取块尾 3 个轴位（双字取最后 3 个值；单字最后 6 个字两两拼）
        if (cmd.eClass == BvCommandClass::Normal && pInfo->bTakesAxisInCombined && m_opts.bCombined) {
            std::array<std::int32_t, 3> anRaw{};   // 20261005 ZJH 块尾原值
            // 20261005 ZJH 按模式取
            if (m_opts.eMode == BvRegMode::DoubleWord) {
                const std::size_t n = vecVals.size();   // 20261005 ZJH 值数（= 10）
                anRaw = {vecVals[n - 3], vecVals[n - 2], vecVals[n - 1]};   // 20261005 ZJH 最后 3 个值
            } else {  // 20261031 ZJH 单字：最后 6 个字两两拼成 3 个值
                const qsizetype n = vecWords.size();    // 20261005 ZJH 字数（= 12）
                // 20261005 ZJH 最后 6 个字：(L,H) × 3（WordToDoubleWord）
                for (int a = 0; a < 3; ++a) {
                    const qsizetype nL = n - 6 + 2 * a;   // 20261005 ZJH 低字下标
                    anRaw[static_cast<std::size_t>(a)] = bvJoinDWord(fromWord(vecWords[nL]), fromWord(vecWords[nL + 1]));   // 20261005 ZJH 拼
                }
            }
            cmd.anAxisRaw = anRaw;   // 20261005 ZJH 留原值
            // 20261005 ZJH 只有 XYD 平台能换算（ConvertToPlatformXYDAxisPos）；其它平台按换算失败 → 未知（S-REG-11，触发已清）
            if (m_opts.ePlatform == PlatformType::XYD) {
                cmd.axis = unpackXyd(anRaw, true);   // 20261005 ZJH 按 YXD 槽位与倍率换算
                cmd.bHasAxis = true;                 // 20261005 ZJH 指令自带轴位
            } else {  // 20261031 ZJH 非 XYD 平台
                cmd.eClass = BvCommandClass::AxisConvertFailed;   // 20261005 ZJH 按未知处理
            }
        }
    }
    const bool bFchk10 = (cmd.eCmd == BvCmd::FCHK && cmd.anP[0] == kBvFchkHandshakeP1);   // 20261005 ZJH 合法的握手
    // 20261005 ZJH ④ 特殊握手门（VA.cpp:1364-1392）：握手成功前只接受 P1==10 的 FCHK，其它一律丢弃、不回复
    if (m_opts.bUseSpecialComm && !m_bSpecialDone) {
        // 20261005 ZJH 握手前的分流
        if (bFchk10) {
            cmd.eClass = BvCommandClass::Normal;   // 20261005 ZJH 放行（引擎调 handleFchk 回复）
        } else if (cmd.eCmd == BvCmd::FCHK) {                 // 20261031 ZJH 握手前 P1 不是 10 的 FCHK
            cmd.eClass = BvCommandClass::HandshakeIgnored;    // 20261005 ZJH P1≠10 的 FCHK：静默
        } else {  // 20261031 ZJH 握手前的其它指令
            cmd.eClass = BvCommandClass::HandshakeRejected;   // 20261005 ZJH 其它：报「握手失败」
        }
    }
    // 20261005 ZJH P1==10 的 FCHK 一到就置握手成功（BV 先置旗、再回复，回复失败也不复位）
    if (bFchk10) {
        m_bSpecialDone = true;   // 20261005 ZJH 握手成功
    }
    *pOut = cmd;                    // 20261005 ZJH 写出
    return BvPollStatus::Command;   // 20261005 ZJH 已受理
}

// 20261031 ZJH 读当前平台轴位，按 YXD 设置决定槽位
bool BvLink::readCurrentAxis(Axis3* pOut, BvIoReport* pReport) {
    QVector<quint16> vecWords;   // 20261005 ZJH 读回的字
    // 20261005 ZJH B+14（单字 B+6）起 3 个双字 = 6 个字（G1 #5 `RDS DM00114.H 0006`）；不重试
    if (!readOnce(m_map.addr(BvReg::CurPosX), 6, &vecWords, pReport, otherReadsOpenLink())) {
        return false;   // 20261005 ZJH 读失败
    }
    // 20261005 ZJH 字数不对：按解析失败（eCommProRegAnalysizeReadDataErr）
    if (vecWords.size() != 6) {
        // 20261005 ZJH 回报
        if (pReport != nullptr) {
            pReport->bOk = false;                   // 20261005 ZJH 失败
            pReport->eError = BvIoError::Decode;    // 20261005 ZJH 格式不对
        }
        return false;   // 20261005 ZJH 失败
    }
    std::array<std::int32_t, 3> anRaw{};   // 20261005 ZJH 三个 int32
    // 20261005 ZJH 两两拼（轴位在两种模式下都是 32 位）
    for (int a = 0; a < 3; ++a) {
        anRaw[static_cast<std::size_t>(a)] = bvJoinDWord(fromWord(vecWords[2 * a]), fromWord(vecWords[2 * a + 1]));   // 20261005 ZJH 低字在前
    }
    // 20261005 ZJH 输出（可空）
    if (pOut != nullptr) {
        *pOut = unpackXyd(anRaw, true);   // 20261005 ZJH 按 YXD 设置决定槽位
    }
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 读备用轴位，不做 YXD 交换
bool BvLink::readBackupAxis(Axis3* pOut, BvIoReport* pReport) {
    QVector<quint16> vecWords;   // 20261005 ZJH 读回的字
    // 20261005 ZJH B+22（单字 B+14）起 3 个双字
    if (!readOnce(m_map.addr(BvReg::CurPosXBackup), 6, &vecWords, pReport, otherReadsOpenLink())) {
        return false;   // 20261005 ZJH 读失败
    }
    // 20261005 ZJH 字数不对
    if (vecWords.size() != 6) {
        // 20261005 ZJH 回报
        if (pReport != nullptr) {
            pReport->bOk = false;                   // 20261005 ZJH 失败
            pReport->eError = BvIoError::Decode;    // 20261005 ZJH 格式不对
        }
        return false;   // 20261005 ZJH 失败
    }
    std::array<std::int32_t, 3> anRaw{};   // 20261005 ZJH 三个 int32
    // 20261005 ZJH 两两拼
    for (int a = 0; a < 3; ++a) {
        anRaw[static_cast<std::size_t>(a)] = bvJoinDWord(fromWord(vecWords[2 * a]), fromWord(vecWords[2 * a + 1]));   // 20261005 ZJH 低字在前
    }
    // 20261005 ZJH 输出（可空）
    if (pOut != nullptr) {
        *pOut = unpackXyd(anRaw, false);   // 20261005 ZJH 直接 X=v0、Y=v1、D=v2，不做 YXD 交换（K-19）
    }
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 读两组相机轴位，双字与单字的布局不同
bool BvLink::readCamAxisPair(std::array<Vec2, 2>* pOut, BvIoReport* pReport) {
    const bool bWord = (m_opts.eMode == BvRegMode::SingleWord);   // 20261006 ZJH 单字模式
    const int nDwords = bWord ? 4 : 6;                             // 20261006 ZJH 双字读 6 个、单字读 4 个（XYD.cpp:20868 / 20880）
    QVector<quint16> vecWords;                                     // 20261006 ZJH 读回的字
    // 20261006 ZJH 起址同备用轴位：双字 B+22、单字 B+14（RREG_PLATFORM_CURRENT_POS_X_BACKUP[_WORD]）；32 位值，一次读完
    if (!readOnce(m_map.addr(BvReg::CurPosXBackup), 2 * nDwords, &vecWords, pReport, otherReadsOpenLink())) {
        return false;   // 20261006 ZJH 读失败（不重试，同 MNPS / MPSB）
    }
    // 20261006 ZJH 字数不对：按格式错
    if (vecWords.size() != 2 * nDwords) {
        // 20261006 ZJH 回报
        if (pReport != nullptr) {
            pReport->bOk = false;                   // 20261006 ZJH 失败
            pReport->eError = BvIoError::Decode;    // 20261006 ZJH 格式不对
        }
        return false;   // 20261006 ZJH 失败
    }
    std::vector<std::int32_t> vecRaw;   // 20261006 ZJH 拼好的 int32
    // 20261006 ZJH 两两拼（低字在前）
    for (int a = 0; a < nDwords; ++a) {
        // 20261031 ZJH 第 a 个值由低字、高字拼成
        vecRaw.push_back(bvJoinDWord(fromWord(vecWords[2 * a]), fromWord(vecWords[2 * a + 1])));
    }
    const int nSecond = bWord ? 2 : 3;   // 20261006 ZJH 第 2 组的起点：双字 v3、单字 v2（双字隔一个值，照 BV）
    // 20261006 ZJH 输出（可空）：X 用 e_X、Y 用 e_Y，不做 YXD 交换
    if (pOut != nullptr) {
        (*pOut)[0] = Vec2{bvUnpack(vecRaw[0], m_opts.exp.nX), bvUnpack(vecRaw[1], m_opts.exp.nY)};   // 20261006 ZJH 第 1 组 (v0, v1)
        // 20261031 ZJH 第 2 组：从 nSecond 起取 X、Y
        (*pOut)[1] = Vec2{bvUnpack(vecRaw[static_cast<std::size_t>(nSecond)], m_opts.exp.nX),
                          bvUnpack(vecRaw[static_cast<std::size_t>(nSecond + 1)], m_opts.exp.nY)};       // 20261006 ZJH 第 2 组
    }
    return true;   // 20261006 ZJH 成功
}

// 20261031 ZJH 从绝对地址读 nCount 个双字
bool BvLink::readAbsoluteDwords(int nAddr, int nCount, std::vector<std::int32_t>* pOut, BvIoReport* pReport) {
    // 20261005 ZJH 数量非正或地址为负：编不出
    if (nCount <= 0 || nAddr < 0) {
        // 20261005 ZJH 回报
        if (pReport != nullptr) {
            *pReport = encodeFailure();   // 20261005 ZJH 编不出
        }
        return false;   // 20261005 ZJH 失败
    }
    QVector<quint16> vecWords;   // 20261005 ZJH 读回的字
    // 20261005 ZJH 一次读 2·nCount 个字
    if (!readOnce(nAddr, 2 * nCount, &vecWords, pReport, otherReadsOpenLink())) {
        return false;   // 20261005 ZJH 读失败
    }
    // 20261005 ZJH 字数不对
    if (vecWords.size() != 2 * nCount) {
        // 20261005 ZJH 回报
        if (pReport != nullptr) {
            pReport->bOk = false;                   // 20261005 ZJH 失败
            pReport->eError = BvIoError::Decode;    // 20261005 ZJH 格式不对
        }
        return false;   // 20261005 ZJH 失败
    }
    // 20261005 ZJH 输出（可空）
    if (pOut != nullptr) {
        pOut->clear();   // 20261005 ZJH 清空
        // 20261005 ZJH 两两拼
        for (qsizetype i = 0; i + 1 < vecWords.size(); i += 2) {
            pOut->push_back(bvJoinDWord(fromWord(vecWords[i]), fromWord(vecWords[i + 1])));   // 20261005 ZJH 一个 int32
        }
    }
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 从绝对地址读 nCount 个字，原样给出
bool BvLink::readAbsoluteWords(int nAddr, int nCount, QVector<quint16>* pOut, BvIoReport* pReport) {
    // 20261006 ZJH 数量非正或地址为负：编不出
    if (nCount <= 0 || nAddr < 0) {
        // 20261006 ZJH 回报
        if (pReport != nullptr) {
            *pReport = encodeFailure();   // 20261006 ZJH 编不出
        }
        return false;   // 20261006 ZJH 失败
    }
    QVector<quint16> vecWords;   // 20261006 ZJH 读回的字
    // 20261006 ZJH 一次读 nCount 个字（不重试，同其它读）
    if (!readOnce(nAddr, nCount, &vecWords, pReport, otherReadsOpenLink())) {
        return false;   // 20261006 ZJH 读失败
    }
    // 20261006 ZJH 字数不对：按解析失败（AnalyzePlcNewName 的 AnalyzeAswReadReg 失败）
    if (vecWords.size() != nCount) {
        // 20261006 ZJH 回报
        if (pReport != nullptr) {
            pReport->bOk = false;                   // 20261006 ZJH 失败
            pReport->eError = BvIoError::Decode;    // 20261006 ZJH 格式不对
        }
        return false;   // 20261006 ZJH 失败
    }
    // 20261006 ZJH 输出（可空）
    if (pOut != nullptr) {
        *pOut = vecWords;  // 20261031 ZJH 原样给出
    }
    return true;   // 20261006 ZJH 成功
}

// 20261031 ZJH 写手动选点标志：告诉 PLC 视觉弹没弹出手动选点框
BvIoReport BvLink::writeManualSearchFlag(bool bShow) {
    BvFrame frame;   // 20261006 ZJH B+56（单字 B+23）一个整数值
    // 20261006 ZJH 编帧：1 = 视觉弹出了手动选点框（PLC_CMD_VAL_TRIGGERED），0 = 关了
    if (!frameScalars(BvReg::VisionP2, {bShow ? 1 : 0}, &frame)) {
        return encodeFailure();   // 20261006 ZJH 编不出（地址表里没有，不会发生）
    }
    return writeFrames({frame});   // 20261006 ZJH 一帧，不补触发
}

// 20261031 ZJH 逐帧写，任一帧失败就停，不重试
BvIoReport BvLink::writeFrames(const std::vector<BvFrame>& vecFrames) {
    BvIoReport rep;   // 20261005 ZJH 报告（缺省成功）
    // 20261005 ZJH 逐帧写
    for (std::size_t i = 0; i < vecFrames.size(); ++i) {
        BvIoError eErr = BvIoError::None;   // 20261005 ZJH 本帧失败分类
        QString strMsg;                     // 20261005 ZJH 本帧失败原文
        // 20261005 ZJH 没有字读写接口：按链路不通
        const bool bOk = (m_pIo != nullptr) && m_pIo->writeWords(vecFrames[i].nAddr, vecFrames[i].vecWords, &eErr, &strMsg);
        // 20261005 ZJH 本帧失败：后续一律不发、不重试、不补触发（X-63 照抄）
        if (!bOk) {
            rep.bOk = false;                                                          // 20261005 ZJH 失败
            rep.nFailedFrame = static_cast<int>(i);                                   // 20261005 ZJH 第几帧
            rep.eError = (m_pIo == nullptr) ? BvIoError::LinkDown : eErr;             // 20261005 ZJH 分类
            rep.strMsg = strMsg;                                                      // 20261005 ZJH 原文
            return rep;                                                               // 20261005 ZJH 中止
        }
        ++rep.nFramesDone;   // 20261005 ZJH 已写成一帧
    }
    return rep;   // 20261005 ZJH 全部成功
}

// 20261031 ZJH 只回显码再补触发，不带结果码
BvIoReport BvLink::replyCodeOnly(BvCmd eCmd) {
    const int nCode = echoCode(eCmd);   // 20261005 ZJH 回显码
    BvFrame frameCode;                  // 20261005 ZJH [码] 帧
    BvFrame frameTrig;                  // 20261005 ZJH 触发帧
    // 20261005 ZJH 编帧：B+52（单字 B+21）只写 1 个值；任何一帧编不出就一帧都不写
    if (nCode < 0 || !frameScalars(BvReg::VisionCmdData, {nCode}, &frameCode) || !frameTrigger(&frameTrig)) {
        return encodeFailure();   // 20261005 ZJH 编不出
    }
    return writeFrames({frameCode, frameTrig});   // 20261005 ZJH [码] → 触发（总是补写）
}

// 20261031 ZJH 按指令回结果：单字 FACO 精度未达与合帧分支单独处理，其余走分体
BvIoReport BvLink::replyResult(BvCmd eCmd, BvResultKind eKind, const std::vector<BvFrame>& vecPreData,
                               const std::vector<std::int32_t>& vecExtras) {
    const BvCommandInfo* pInfo = bvCommandInfo(eCmd);   // 20261005 ZJH 表项
    const int nCode = echoCode(eCmd);                   // 20261005 ZJH 回显码
    // 20261005 ZJH 未知指令或该模式没有码：编不出
    if (pInfo == nullptr || nCode < 0) {
        return encodeFailure();   // 20261005 ZJH 编不出
    }
    const int nResult = resultCode(eKind);   // 20261005 ZJH 结果码 R
    std::vector<BvFrame> vecFrames = vecPreData;   // 20261005 ZJH 先写数据块（Bench → MOVE_POS / BK / T，调用方给定顺序）
    BvFrame frame;                                 // 20261005 ZJH 结果块帧
    BvFrame frameTrig;                             // 20261005 ZJH 触发帧
    // 20261005 ZJH 触发帧每条分支都可能用到，先编好
    if (!frameTrigger(&frameTrig)) {
        return encodeFailure();   // 20261005 ZJH 编不出
    }
    // 20261005 ZJH 单字模式 FACO 精度未达（XYD.cpp:22380-22413）：无论分体合帧都在 B+20 写 [1, 码, 3]；分体时调用方又补一次触发（X-27）
    if (m_opts.eMode == BvRegMode::SingleWord && eCmd == BvCmd::FACO && eKind == BvResultKind::PrecisionRetry) {
        // 20261005 ZJH 编 [1, 码, R]
        if (!frameScalars(BvReg::VisionCmdTrigger, {1, nCode, nResult}, &frame)) {
            return encodeFailure();   // 20261005 ZJH 编不出
        }
        vecFrames.push_back(frame);   // 20261005 ZJH 结果块（自带触发）
        // 20261005 ZJH 分体：BV 调用方照样再写一次触发（共两次，照抄）
        if (!m_opts.bCombined) {
            vecFrames.push_back(frameTrig);   // 20261005 ZJH 第二次触发
        }
        return writeFrames(vecFrames);   // 20261005 ZJH 依次写
    }
    // 20261005 ZJH 评审 R4：FALP 结果号版（末颗 / 其它结果号）的打包函数没有合帧分支（XYD.cpp:40070-40130），任何模式都分体写
    const bool bFalpNumber = (eKind == BvResultKind::FalpLastOne || eKind == BvResultKind::FalpEmptyTray);
    // 20261005 ZJH 有合帧分支且合帧：B+50 起 [1, 码, R]，不再单独写触发
    if (pInfo->bResultCombinedBranch && m_opts.bCombined && !bFalpNumber) {
        // 20261005 ZJH FALP 单结果版的合帧分支只看 bResult 真假（XYD.cpp:38130 `bResult ? 0 : -1`）：bResult==2 写成功码
        const int nCombinedResult = (eKind == BvResultKind::FalpResult2) ? resultCode(BvResultKind::Ok) : nResult;
        // 20261005 ZJH 编帧（G3 #7 `D150 起 [1, 10, 0]`）
        if (!frameScalars(BvReg::VisionCmdTrigger, {1, nCode, nCombinedResult}, &frame)) {
            return encodeFailure();   // 20261005 ZJH 编不出
        }
        vecFrames.push_back(frame);      // 20261005 ZJH 结果块（自带触发）
        return writeFrames(vecFrames);   // 20261005 ZJH 依次写
    }
    // 20261005 ZJH 否则：B+52 起 [码, R, 附加值…]，再写触发（G1 结果块 `WRS DM00152.H 0004 000A 0000 0000 0000`）
    return replySplit(nCode, nResult, vecPreData, vecExtras);
}

// 20261031 ZJH 分体回复：数据块、结果块、触发依次写
BvIoReport BvLink::replySplit(int nCode, int nResult, const std::vector<BvFrame>& vecPreData,
                              const std::vector<std::int32_t>& vecExtras) {
    std::vector<BvFrame> vecFrames = vecPreData;   // 20261005 ZJH 先写数据块（调用方给定顺序）
    BvFrame frame;                                 // 20261005 ZJH 结果块帧
    BvFrame frameTrig;                             // 20261005 ZJH 触发帧
    std::vector<int> vecVals = {nCode, nResult};   // 20261005 ZJH 码与结果
    // 20261005 ZJH 追加附加值（FGSP 产品号、辅助号；FGAC 次数；FCHB 的 0）
    for (std::int32_t nExtra : vecExtras) {
        vecVals.push_back(static_cast<int>(nExtra));   // 20261005 ZJH 一个附加值
    }
    // 20261005 ZJH 编结果块与触发帧：任何一帧编不出就一帧都不写
    if (!frameScalars(BvReg::VisionCmdData, vecVals, &frame) || !frameTrigger(&frameTrig)) {
        return encodeFailure();   // 20261005 ZJH 编不出（单字越界）
    }
    vecFrames.push_back(frame);      // 20261005 ZJH 结果块
    vecFrames.push_back(frameTrig);  // 20261005 ZJH 视觉触发（G1 n+1 `WRS DM00150.H 0002 0001 0000`）
    return writeFrames(vecFrames);   // 20261005 ZJH 依次写，失败即停
}

// 20261031 ZJH FALP 按结果号回复：只有 1 特判，其余同失败
BvIoReport BvLink::replyFalpResultNumber(int nResultNumber, const std::vector<BvFrame>& vecPreData) {
    const int nCode = echoCode(BvCmd::FALP);   // 20261005 ZJH 双字 38 / 单字 29
    // 20261005 ZJH 结果号只特判 1（末颗），其它一律与失败同码（空盘 2 也是，X-30 照抄）
    const BvResultKind eKind = (nResultNumber == 1) ? BvResultKind::FalpLastOne : BvResultKind::FalpEmptyTray;
    return replySplit(nCode, resultCode(eKind), vecPreData, {});   // 20261005 ZJH 没有合帧分支：任何模式都分体写再补触发
}

// 20261031 ZJH 用原始码回复结果，没有合帧分支
BvIoReport BvLink::replyRawResult(int nRawCode, BvResultKind eKind, const std::vector<BvFrame>& vecPreData,
                                  const std::vector<std::int32_t>& vecExtras) {
    return replySplit(nRawCode, resultCode(eKind), vecPreData, vecExtras);   // 20261005 ZJH 原码 + R，无合帧分支
}

// 20261031 ZJH 设计内不回复的几类指令，修正开关开时改回失败
BvIoReport BvLink::replySilentAsFailure(const BvCommand& cmd, bool* pbReplied) {
    // 20261005 ZJH 缺省没回复
    if (pbReplied != nullptr) {
        *pbReplied = false;   // 20261005 ZJH 未回
    }
    // 20261005 ZJH 修正开关关（缺省）：照 BV 设计内不回复（X-55【兼】）
    if (!m_opts.bReplyFailInsteadOfSilence) {
        return BvIoReport();   // 20261005 ZJH 空报告（成功、零帧）
    }
    bool bCovered = false;   // 20261005 ZJH 这一类是否属于「设计内的不回复」
    // 20261005 ZJH 按类判（10 章 §4.1 第 5 条、X-55：未知 / 已注释指令、握手前的指令；换算失败按未知）
    switch (cmd.eClass) {
        case BvCommandClass::Normal:            bCovered = false; break;   // 20261005 ZJH 交执行体回复
        case BvCommandClass::Commented:         bCovered = true;  break;   // 20261005 ZJH 已注释
        case BvCommandClass::VisionSide:        bCovered = false; break;   // 20261005 ZJH 2/3/4/66：BV 不回也不报警，不在 X-55 之列
        case BvCommandClass::Unknown:           bCovered = true;  break;   // 20261005 ZJH 未知码
        case BvCommandClass::AxisConvertFailed: bCovered = true;  break;   // 20261005 ZJH 按未知
        case BvCommandClass::HandshakeRejected: bCovered = true;  break;   // 20261005 ZJH 握手前的指令
        case BvCommandClass::HandshakeIgnored:  bCovered = true;  break;   // 20261005 ZJH 握手前 P1≠10 的 FCHK
    }
    // 20261005 ZJH 不属于这几类：什么都不写
    if (!bCovered) {
        return BvIoReport();   // 20261005 ZJH 空报告
    }
    BvIoReport rep = replyRawResult(cmd.nCode, BvResultKind::Fail);   // 20261005 ZJH B+52 [原码, 失败] → 触发
    // 20261005 ZJH 回报已回复（写失败也算尝试过，调用方看 rep）
    if (pbReplied != nullptr) {
        *pbReplied = true;   // 20261005 ZJH 已回
    }
    return rep;   // 20261005 ZJH 写结果
}

// 20261031 ZJH 回结果并带轴位：合帧一帧写完，分体则轴位、结果、触发三帧
BvIoReport BvLink::replyResultWithAxis(BvCmd eCmd, BvResultKind eKind, const Axis3& axis,
                                       const std::vector<BvFrame>& vecPreData) {
    const int nCode = echoCode(eCmd);   // 20261005 ZJH 回显码
    // 20261005 ZJH 未知指令：编不出
    if (nCode < 0) {
        return encodeFailure();   // 20261005 ZJH 编不出
    }
    const int nResult = resultCode(eKind);   // 20261005 ZJH 结果码
    std::array<std::int32_t, 3> anAxis{};    // 20261005 ZJH 轴位整数（按 YXD 排）
    // 20261005 ZJH 整数化（越界 / 非有限：一帧都不写）
    if (!packXyd(axis, true, &anAxis)) {
        return encodeFailure();   // 20261005 ZJH 编不出
    }
    std::vector<BvFrame> vecFrames = vecPreData;   // 20261005 ZJH 先写数据块（Bench、跨工位区…）
    // 20261005 ZJH 合帧：一帧写满读块长度
    if (m_opts.bCombined) {
        int nValues = m_map.readBlockValues();   // 20261005 ZJH 双字 10、单字 12
        // 20261005 ZJH FOBJ 拍完即对位的块少 1（XYD.cpp:47190 GetReadDataNum()−1，X-28【兼】）；开修正开关才写满
        if (eCmd == BvCmd::FOBJ && !m_opts.bFixFobjAfterSearchBlock) {
            nValues -= 1;   // 20261005 ZJH 照抄：X 落在 B+62
        }
        BvFrame frame;   // 20261005 ZJH 合帧块
        // 20261005 ZJH 编帧
        if (!frameCombinedBlock(nCode, nResult, anAxis, nValues, &frame)) {
            return encodeFailure();   // 20261005 ZJH 编不出
        }
        vecFrames.push_back(frame);      // 20261005 ZJH 结果 + 轴位一帧（自带触发）
        return writeFrames(vecFrames);   // 20261005 ZJH 依次写
    }
    BvFrame frameAxis;   // 20261005 ZJH 轴位帧
    BvFrame frameRes;    // 20261005 ZJH 结果帧
    BvFrame frameTrig;   // 20261005 ZJH 触发帧
    // 20261005 ZJH 分体：MOVE_POS 写轴 → B+52 [码, R] → B+50=1（G2 #6 #7 #8）
    if (!frameDwords(BvReg::MovePosX, {anAxis[0], anAxis[1], anAxis[2]}, &frameAxis) ||
        !frameScalars(BvReg::VisionCmdData, {nCode, nResult}, &frameRes) || !frameTrigger(&frameTrig)) {
        return encodeFailure();   // 20261005 ZJH 编不出
    }
    vecFrames.push_back(frameAxis);   // 20261005 ZJH 轴位
    vecFrames.push_back(frameRes);    // 20261005 ZJH 结果
    vecFrames.push_back(frameTrig);   // 20261005 ZJH 触发
    return writeFrames(vecFrames);    // 20261005 ZJH 依次写，失败即停
}

// 20261031 ZJH 处理 FCHK 握手：P1 为 10 才回码并置握手成功，否则按修正开关决定回失败还是不回
BvIoReport BvLink::handleFchk(const BvCommand& cmd, bool* pbReplied) {
    // 20261005 ZJH 缺省没回复
    if (pbReplied != nullptr) {
        *pbReplied = false;   // 20261005 ZJH 未回
    }
    // 20261005 ZJH 不是 FCHK：调用方用错了，什么也不回复
    if (cmd.eCmd != BvCmd::FCHK) {
        return BvIoReport();   // 20261005 ZJH 空报告（成功、零帧）
    }
    // 20261005 ZJH P1 ≠ 10：照 BV 什么也不回复（VA.cpp:4586）；X-55 修正开关打开时回 [码, 失败] + 触发（评审 R6）
    if (cmd.anP[0] != kBvFchkHandshakeP1) {
        // 20261005 ZJH 开关关（缺省）：不回
        if (!m_opts.bReplyFailInsteadOfSilence) {
            return BvIoReport();   // 20261005 ZJH 空报告（成功、零帧）
        }
        BvIoReport repFail = replyRawResult(cmd.nCode, BvResultKind::Fail);   // 20261005 ZJH B+52 [码, 失败] → 触发
        // 20261005 ZJH 回报已回复
        if (pbReplied != nullptr) {
            *pbReplied = true;   // 20261005 ZJH 已回（写失败也算尝试过）
        }
        return repFail;   // 20261005 ZJH 写结果
    }
    m_bSpecialDone = true;                            // 20261005 ZJH 握手成功（pollCommand 已置，这里幂等）
    BvIoReport rep = replyCodeOnly(BvCmd::FCHK);      // 20261005 ZJH B+52 [50]（单字 [31]）+ 触发
    // 20261005 ZJH 回报已回复
    if (pbReplied != nullptr) {
        *pbReplied = true;   // 20261005 ZJH 已回（写失败也算「尝试过」，调用方看 rep）
    }
    return rep;   // 20261005 ZJH 返回写结果
}

// 20261031 ZJH MMVA 载荷：没给前一位置就是绝对目标，给了就是逐轴差值
Axis3 BvLink::mmvaPayload(const Axis3& axisAbs, const Axis3* pPrev) {
    // 20261005 ZJH 没给前一位置：绝对目标
    if (pPrev == nullptr) {
        return axisAbs;   // 20261005 ZJH 原样
    }
    // 20261005 ZJH 给了：逐轴相减（物理量上减，再整数化，XYD.cpp:16426-16442）
    Axis3 delta;                              // 20261005 ZJH 差值
    delta.dX = axisAbs.dX - pPrev->dX;        // 20261005 ZJH X
    delta.dY = axisAbs.dY - pPrev->dY;        // 20261005 ZJH Y
    delta.dD = axisAbs.dD - pPrev->dD;        // 20261005 ZJH D
    return delta;                             // 20261005 ZJH 相对量
}

// 20261031 ZJH 下发 MMVA：编帧写出并进入等待，失败时置下发失败
bool BvLink::startMmva(const Axis3& axisAbs, const Axis3* pPrev, BvMmvaWait* pWait) {
    // 20261005 ZJH 上下文为空：无处记录
    if (pWait == nullptr) {
        return false;   // 20261005 ZJH 失败
    }
    *pWait = BvMmvaWait();                          // 20261005 ZJH 重置上下文
    pWait->axisAbsTarget = axisAbs;                 // 20261005 ZJH 绝对目标（到位后当前平台位）
    pWait->axisPayload = mmvaPayload(axisAbs, pPrev);   // 20261005 ZJH 载荷
    const int nMmvaCode = echoCode(BvCmd::MMVA);    // 20261005 ZJH 双字 3 / 单字 10
    std::vector<BvFrame> vecFrames;                 // 20261005 ZJH 要写的帧
    bool bBuilt = packXyd(pWait->axisPayload, true, &pWait->anPayload);   // 20261005 ZJH 载荷整数化（按 YXD 排）
    // 20261005 ZJH 合帧：一帧 B+50 起 [1, 3, 0, 0, 0, 0, 0, X, Y, D]（单字 [1, 10, 0×4, XL, XH, YL, YH, DL, DH]），R 位写 0
    if (bBuilt && m_opts.bCombined) {
        BvFrame frame;   // 20261005 ZJH 合帧块
        bBuilt = frameCombinedBlock(nMmvaCode, 0, pWait->anPayload, m_map.readBlockValues(), &frame);   // 20261005 ZJH 编帧
        vecFrames.push_back(frame);   // 20261005 ZJH 一帧
    } else if (bBuilt) {              // 20261031 ZJH 分体模式
        // 20261005 ZJH 分体：B+64 写 3 个双字（单字 B+26，同样 32 位）→ B+52 写 1 个值 3（单字 B+21 写 10）→ B+50=1
        BvFrame frameAxis;   // 20261005 ZJH 轴位帧
        BvFrame frameCode;   // 20261005 ZJH 码帧
        BvFrame frameTrig;   // 20261005 ZJH 触发帧
        // 20261031 ZJH 编三帧，任一编不出整体为假
        bBuilt = frameDwords(BvReg::MovePosX, {pWait->anPayload[0], pWait->anPayload[1], pWait->anPayload[2]}, &frameAxis) &&
                 frameScalars(BvReg::VisionCmdData, {nMmvaCode}, &frameCode) && frameTrigger(&frameTrig);   // 20261005 ZJH 编三帧
        vecFrames = {frameAxis, frameCode, frameTrig};   // 20261005 ZJH 顺序固定：轴位 → 指令 → 触发（G1 验收要点）
    }
    // 20261005 ZJH 编不出（越界 / 非有限）：一帧都不写，按下发失败（BV 未定义行为，【修】）
    if (!bBuilt || nMmvaCode < 0) {
        pWait->report = encodeFailure();             // 20261005 ZJH 报告
        pWait->eState = BvMmvaState::SendFailed;     // 20261005 ZJH 失败
        return false;                                // 20261005 ZJH 失败
    }
    pWait->report = writeFrames(vecFrames);   // 20261005 ZJH 依次写，每帧等应答
    // 20261005 ZJH 任一帧失败：返回失败，调用的指令按失败回复（S-MV-01）；不清 PLC 触发
    if (!pWait->report.bOk) {
        pWait->eState = BvMmvaState::SendFailed;   // 20261005 ZJH 失败
        return false;                              // 20261005 ZJH 失败
    }
    pWait->eState = BvMmvaState::Waiting;                 // 20261005 ZJH 进入等待
    pWait->tStart = std::chrono::steady_clock::now();     // 20261005 ZJH 从下发完成起计时（VA.cpp:40046-40047）
    return true;                                          // 20261005 ZJH 已下发
}

// 20261031 ZJH MMVA 等到位的一轮：读块判定、查超时，正常判定结束才清 PLC 触发（超时与断链不清）
BvMmvaState BvLink::stepMmva(BvMmvaWait* pWait) {
    // 20261005 ZJH 上下文为空或不在等待：原样返回
    if (pWait == nullptr) {
        return BvMmvaState::Idle;   // 20261005 ZJH 无
    }
    if (pWait->eState != BvMmvaState::Waiting) {   // 20261031 ZJH 已不在等待：直接返回结论
        return pWait->eState;   // 20261005 ZJH 已结束
    }
    const int nWords = m_map.readBlockWords();     // 20261005 ZJH 读块字数（与轮询同长，S-REG-02）
    QVector<quint16> vecWords;                     // 20261005 ZJH 读回的字
    BvIoReport repRead;                            // 20261005 ZJH 读报告
    ++pWait->nPolls;                               // 20261005 ZJH 计数
    BvMmvaState eVerdict = BvMmvaState::Waiting;   // 20261005 ZJH 本轮判定，缺省继续等
    // 20261005 ZJH 读一次。MMVA 等到位读收到 E1 照 BV 不补开链路（VA.cpp:40085-40107 只按 eAswCmdErr 继续等，评审 R3）
    const bool bRead = readOnce(m_map.addr(BvReg::PlcCmdTrigger), nWords, &vecWords, &repRead, otherReadsOpenLink());
    // 20261005 ZJH 读块发不出去（链路不通）：BV 的 SendCommInfo 失败即 return FALSE（不看超时、不清 B+0）
    if (!bRead && repRead.eError == BvIoError::LinkDown) {
        pWait->report = repRead;                 // 20261005 ZJH 留详情
        pWait->eState = BvMmvaState::LinkDown;   // 20261005 ZJH 失败
        return pWait->eState;                    // 20261005 ZJH 返回
    }
    // 20261005 ZJH 读超时 / 被拒 / 字数不对：本轮没读到，继续等（AnalyzeAswPlcDrivePlatformMoveCompleted 返回 eAswCmdErr）
    if (bRead && vecWords.size() == nWords) {
        const std::vector<std::int32_t> vecVals = blockValues(vecWords);   // 20261005 ZJH 字 → 值
        pWait->vecLastBlock = vecVals;                                     // 20261005 ZJH 留底
        // 20261005 ZJH v0 == 0：PLC 还没回，继续等
        if (vecVals.size() >= 3 && vecVals[0] != 0) {
            const int nMmvaCode = echoCode(BvCmd::MMVA);                                  // 20261005 ZJH 3 / 10
            const int nOkCode = (m_opts.eMode == BvRegMode::DoubleWord) ? 0 : 1;          // 20261005 ZJH 成功码 0 / 1
            // 20261005 ZJH v1 ≠ MMVA 码：PLC 回了别的指令 → 判失败（这条新指令随之丢失，X-61 照抄）
            if (vecVals[1] != nMmvaCode) {
                eVerdict = BvMmvaState::Rejected;   // 20261005 ZJH 失败
            } else if (vecVals[2] == nOkCode) {     // 20261031 ZJH 回的是 MMVA 码且结果为成功码
                eVerdict = BvMmvaState::Arrived;    // 20261005 ZJH 到位成功
            } else {  // 20261031 ZJH 回的是 MMVA 码但结果不是成功码
                eVerdict = BvMmvaState::Rejected;   // 20261005 ZJH 其它值一律失败（K-23：源码 `=` 写成比较，结果等价）
            }
        }
    }
    // 20261005 ZJH 超时检查放在判定之后（VA.cpp:40137 在 bMoveCompleted 赋值之后照样检查）：超时直接失败、**不清** B+0（X-60 照抄）
    if (elapsedMs(pWait->tStart) >= m_opts.nMmvaTimeoutMs) {
        pWait->eState = BvMmvaState::TimedOut;   // 20261005 ZJH 超时
        return pWait->eState;                    // 20261005 ZJH 返回
    }
    // 20261005 ZJH 还没结束：继续等
    if (eVerdict == BvMmvaState::Waiting) {
        return BvMmvaState::Waiting;   // 20261005 ZJH 继续
    }
    // 20261005 ZJH 正常结束（成功或失败）后写 B+0=0（VA.cpp:40155）
    BvFrame clear;   // 20261005 ZJH 清零帧
    // 20261005 ZJH 编帧并写
    if (!frameClearPlcTrigger(&clear)) {
        pWait->report = encodeFailure();             // 20261005 ZJH 编不出（不会发生）
        pWait->eState = BvMmvaState::ClearFailed;    // 20261005 ZJH 按失败
        return pWait->eState;                        // 20261005 ZJH 返回
    }
    pWait->report = writeFrames({clear});   // 20261005 ZJH 清零
    // 20261005 ZJH 清零失败：MMVA 按失败（BV return FALSE）
    if (!pWait->report.bOk) {
        pWait->eState = BvMmvaState::ClearFailed;   // 20261005 ZJH 失败
        return pWait->eState;                       // 20261005 ZJH 返回
    }
    pWait->eState = eVerdict;   // 20261005 ZJH 到位 / 判失败
    return pWait->eState;       // 20261005 ZJH 返回
}

// 20261031 ZJH 在一个时间分片内反复轮询 MMVA，到位、失败、被停或分片用完才返回
BvMmvaState BvLink::waitMmva(BvMmvaWait* pWait, const std::atomic<bool>* pStop, int nSliceMs) {
    // 20261005 ZJH 上下文为空
    if (pWait == nullptr) {
        return BvMmvaState::Idle;   // 20261005 ZJH 无
    }
    const int nSlice = std::clamp(nSliceMs, 1, kBvMaxWaitSliceMs);          // 20261005 ZJH 本次最多阻塞多久（≤ 50 ms）
    const int nPoll = std::max(0, m_opts.nMmvaPollIntervalMs);              // 20261005 ZJH 轮询间隔（生产 1 ms）
    const auto tSlice = std::chrono::steady_clock::now();                   // 20261005 ZJH 分片起点
    // 20261005 ZJH 循环直到结束或分片用完
    while (pWait->eState == BvMmvaState::Waiting) {
        // 20261005 ZJH 每轮先查停止标志（VA.cpp:40066-40069）：立即失败、不清 B+0（S-MV-06）
        if (pStop != nullptr && pStop->load(std::memory_order_relaxed)) {
            pWait->eState = BvMmvaState::Stopped;   // 20261005 ZJH 被停止
            break;                                  // 20261005 ZJH 结束
        }
        // 20261005 ZJH 读一次并判定
        if (stepMmva(pWait) != BvMmvaState::Waiting) {
            break;   // 20261005 ZJH 已结束
        }
        // 20261005 ZJH 分片用完：交还引擎，下一拍再来（不阻塞在一次投递里）
        if (elapsedMs(tSlice) >= nSlice) {
            break;   // 20261005 ZJH 返回 Waiting
        }
        // 20261005 ZJH 轮询间隔（Sleep(1)）
        if (nPoll > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(nPoll));   // 20261005 ZJH 休眠
        }
    }
    return pWait->eState;   // 20261005 ZJH 当前状态
}

// 20261031 ZJH 重置心跳计时起点
void BvLink::resetHeartbeatClock(std::int64_t nNowMs) {
    m_nLastBeatMs = nNowMs;   // 20261005 ZJH 计时起点（BV 在启动延时之后取 GetTickCount，VA.cpp:1152）
}

// 20261031 ZJH 心跳是否到期
bool BvLink::heartbeatDue(std::int64_t nNowMs) const {
    return nNowMs - m_nLastBeatMs > m_opts.nHeartbeatPeriodMs;   // 20261005 ZJH 严格大于（VA.cpp:1213）
}

// 20261031 ZJH 心跳一拍：指令中推迟，到期则先重开故障链路再写在线状态
BvStatusWrite BvLink::heartbeat(std::int64_t nNowMs, BvIoReport* pReport) {
    // 20261005 ZJH 评审 R8：指令进行中（含 MMVA 等待）一帧 B+48 都不写、也不重新计时——BV 的心跳只在主循环头部（VA.cpp:1207-1245），
    // 指令执行与 MMVA 循环（VA.cpp:40062-40151）里没有心跳；指令结束后的下一拍到期照写
    if (m_bCommandActive) {
        return BvStatusWrite::InCommand;   // 20261005 ZJH 推迟
    }
    // 20261005 ZJH 没到期：不写
    if (!heartbeatDue(nNowMs)) {
        return BvStatusWrite::NotDue;   // 20261005 ZJH 未到期
    }
    m_nLastBeatMs = nNowMs;   // 20261005 ZJH 到期即重新计时（BV 无论选项开不开都重置）
    // 20261005 ZJH 评审 R1/R2：BV 到期先调 ReOpenComm（状态 ∉ {成功, 停止} 才重开），再写在线状态；
    // 超时不断链的通道在这里把「上一笔超时、至今没恢复」的链路关掉重开（实现只投递，随后的状态写排在它后面）
    if (m_pIo != nullptr) {
        m_pIo->reopenIfFaulted();   // 20261005 ZJH 健康的链路什么都不做
    }
    // 20261005 ZJH 在线状态选项关：不写
    if (!m_opts.bVisionOnlineStatus) {
        return BvStatusWrite::Disabled;   // 20261005 ZJH 关
    }
    return writeStatus(BvVisionStatus::Online, pReport);   // 20261005 ZJH 每次都写 1，不翻转（VA.cpp:1225-1239）
}

// 20261031 ZJH 写挂起状态，每次挂起只写一次
BvStatusWrite BvLink::writeSuspended(BvIoReport* pReport) {
    // 20261005 ZJH 选项关：不写
    if (!m_opts.bVisionOnlineStatus) {
        return BvStatusWrite::Disabled;   // 20261005 ZJH 关
    }
    // 20261005 ZJH 评审 R8：指令进行中不写（BV 的挂起状态也只在主循环里、两条指令之间写，VA.cpp:5636-5684）
    if (m_bCommandActive) {
        return BvStatusWrite::InCommand;   // 20261005 ZJH 推迟，挂起旗不动（指令结束后再写这一次 2）
    }
    // 20261005 ZJH 本次挂起已写过：只写一次（VA.cpp:5636-5684 的 bWrtWorkStatus）
    if (m_bSuspendWritten) {
        return BvStatusWrite::AlreadyWritten;   // 20261005 ZJH 不再写
    }
    m_bSuspendWritten = true;                                 // 20261005 ZJH 写过（BV 不论写成没写成都置旗）
    return writeStatus(BvVisionStatus::Suspended, pReport);   // 20261005 ZJH 写 2
}

// 20261031 ZJH 写软件退出状态
BvStatusWrite BvLink::writeExit(BvIoReport* pReport) {
    // 20261005 ZJH 选项关：不写
    if (!m_opts.bVisionOnlineStatus) {
        return BvStatusWrite::Disabled;   // 20261005 ZJH 关
    }
    return writeStatus(BvVisionStatus::SoftExit, pReport);   // 20261005 ZJH 写 3（VA.cpp:5693-5739）
}

// 20261031 ZJH 把视觉状态写到状态寄存器
BvStatusWrite BvLink::writeStatus(BvVisionStatus eStatus, BvIoReport* pReport) {
    BvFrame frame;   // 20261005 ZJH 状态帧：B+48 写 1 个值（双字 2 个字、单字 1 个字）
    // 20261005 ZJH 编帧
    if (!frameScalars(BvReg::VisionStatus, {static_cast<int>(eStatus)}, &frame)) {
        // 20261005 ZJH 回报编帧失败
        if (pReport != nullptr) {
            *pReport = encodeFailure();   // 20261005 ZJH 编不出
        }
        return BvStatusWrite::Failed;   // 20261005 ZJH 失败
    }
    const BvIoReport rep = writeFrames({frame});   // 20261005 ZJH 写
    // 20261005 ZJH 回报（可空）
    if (pReport != nullptr) {
        *pReport = rep;   // 20261005 ZJH 写出
    }
    return rep.bOk ? BvStatusWrite::Written : BvStatusWrite::Failed;   // 20261005 ZJH 结果
}

}  // namespace quartz::align
