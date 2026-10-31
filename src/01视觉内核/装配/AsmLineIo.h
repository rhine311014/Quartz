#pragma once
// ============================================================================
// 20261012 ZJH Q9a 一行一问一答的文本接口（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.4、裁定 Q9a-R3 / R4）。
// 机械手运动输出（AsmRobotDrive）与机器人请求（AsmRobotListener）只认它；实现在组合根（10 应用的 TextLineIo 绑 04 的文本通道），
// 01 不含 04（分层规则，同 align::IBvWordIo / BvChannelWordIo）。一行不带结束符。
// 约定（实现必须守住）：
//   · request：先丢掉之前已经到了、还没被取走的行（上一笔超时后迟到的应答不能被这一笔当成自己的），再发一行，等对端回的下一行。
//     20261012 ZJH Q9a 评审 A-I1：丢得掉的只是**发之前已经到了**的；发出之后才到的迟到行分不出来（文本协议没有序号）——
//     调用方自己兜（机械手驱动：到位行之后读位姿核对、读位姿拿到迟到行再问）；
//     单次时限由调用方给（实现可再钳到 ≤ 2000 ms）；**超时不重发**（重发会让机械手把同一个动作做两遍）；
//   · takeLine：取一行对端主动来的（运动的到位行、机器人请求），最多等 nWaitMs；没有返回 false；
//   · 任意线程可调，实现自己保证线程安全。
// ============================================================================
#include <QByteArray>
#include <QString>

namespace quartz::assembly {

// 20261031 ZJH 一行一问一答的文本接口：机械手驱动与机器人请求监听都只认它
class IAsmLineIo {
public:
    virtual ~IAsmLineIo() = default;  // 20261031 ZJH 虚析构：经接口指针删除实现时能完整析构
    // 20261012 ZJH 发一行等一行（发前丢掉之前到的行；不重发）。成功写 *pReply；超时写 *pbTimeout = true（可空）；失败写原因
    virtual bool request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, bool* pbTimeout, QString* pErr) = 0;
    // 20261012 ZJH 只发一行（回机器人请求的结果用）
    virtual bool sendLine(const QByteArray& line, QString* pErr) = 0;
    // 20261012 ZJH 取一行对端主动来的（最多等 nWaitMs；没有返回 false）
    virtual bool takeLine(QByteArray* pLine, int nWaitMs) = 0;
    // 20261012 ZJH 链路通着没有（界面显示用，不阻塞）
    virtual bool linkUp() const = 0;
};

}   // namespace quartz::assembly
