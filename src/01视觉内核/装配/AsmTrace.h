#pragma once
// 20261010 ZJH Q1-5 工步追踪（CONTEXT.md「工步追踪」；设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.8、裁定 Q1-i）。
// 每次触发一条：走过哪些节点、各自的开始时刻（相对本轮第一个开跑的节点）、耗时和结果；复合节点的子步挂在它自己的节点下。
// 最近 50 条环形保存；界面按改动计数决定要不要重取快照
#include "AsmTypes.h"
#include "SkipReason.h"      // vision::SkipReason（没跑的原因）
#include "ToolStatus.h"      // abi::ToolStatus
#include <QMutex>
#include <QString>
#include <QVector>
#include <atomic>
#include <deque>

namespace quartz::assembly {

// 20261010 ZJH 复合节点的一个子步（闭环对位每轮的拍对象 / 计算 / 下发 / 等到位）
struct AsmTraceSub {
    int     nRound = 0;       // 第几轮（从 1 起）
    QString strStep;          // 子步名
    qint64  nStartUs = 0;     // 开始偏移（相对本轮第一个开跑的节点，微秒；复合节点按自己记的绝对时刻换算）
    qint64  nUs = 0;          // 耗时（微秒）
    bool    bOk = true;       // 结论
    QString strNote;          // 备注（偏差、轴位、失败原因……）
};

// 20261010 ZJH 一个节点在这次触发里的情况
struct AsmTraceNode {
    QString              strNode;                              // 节点名
    qint64               nStartUs = -1;                        // 开始偏移（微秒）；-1 = 没跑
    qint64               nUs = 0;                              // 耗时（微秒）
    abi::ToolStatus      status = abi::ToolStatus::Ok;         // 状态
    vision::SkipReason   skip = vision::SkipReason::None;      // 没跑的原因
    QString              strErr;                               // 错误 / 说明
    QVector<AsmTraceSub> vecSub;                               // 复合节点的子步
};

// 20261010 ZJH 一次触发
struct AsmTraceEntry {
    quint64               nRunSeq = 0;                         // 轮次号（与运行记录同一个数）
    AsmAction             eAction = AsmAction::None;           // 动作
    AsmSource             eSource = AsmSource::Unknown;        // 来源
    QString               strProduct;                          // 品种
    quint64               nPartNo = 0;                         // 件号
    qint64                nWallMs = 0;                         // 墙钟（毫秒）
    qint64                nTotalUs = 0;                        // 流程总耗时（微秒）
    bool                  bOk = false;                         // 判定
    bool                  bHasFrame = true;                    // 有没有跑（false = 等帧超时，一个节点都没跑）
    bool                  bAborted = false;                    // 被中止
    QString               strSummary;                          // 一句话结论（第一个出错节点的原因，或空）
    QVector<AsmTraceNode> vecNodes;                            // 各节点（执行顺序）
};

// 20261010 ZJH 追踪环：线程安全（工位线程推、界面线程取快照）
class AsmTraceRing {
public:
    explicit AsmTraceRing(int nCapacity = 50);     // 20261031 ZJH 容量缺省 50 条，小于 1 按 1
    void push(AsmTraceEntry entry);                // 推一条，满了丢最旧
    QVector<AsmTraceEntry> snapshot() const;       // 按时间先后（最旧在前）
    quint64 revision() const;                      // 改动计数（每推一条加一）
    int capacity() const { return m_nCapacity; }   // 20261031 ZJH 容量（构造时定）

private:
    int                        m_nCapacity;        // 容量
    mutable QMutex             m_mutex;            // 保护 m_deque
    std::deque<AsmTraceEntry>  m_deque;            // 条目（最旧在前）
    std::atomic<quint64>       m_nRevision{0};     // 改动计数
};

}   // namespace quartz::assembly
