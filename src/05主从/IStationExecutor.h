#pragma once
// 20260913 ZJH HC6-T5：工位执行器（架构文档 §8.3）。
//
// 这个接口就是「**单机是主从的特例**」那句话在代码里的落点：主机侧的调度只认本接口，
// 本机工位交给 `LocalExecutor`（一行网络代码都不碰），远程工位交给 `RemoteExecutor`
// （把四个动作编成消息发给从机）。`StationDef::strExecutor` 的取值 `"local"` / `"slave:<名字>"`
// 就是选哪一个实现的那个键。
//
// 四个动作按架构文档：**推方案、改参数、触发、收结果**。前三个是主 → 从的命令，
// 第四个是反方向，所以做成回调而不是返回值。
//
// ======================= 必须先读懂的一条：返回值两边不是一个意思 =======================
// **本地的 true = 做完了；远程的 true = 发出去了。**
// 远程那一端，命令在网线上飞、从机可能还没收到、收到了也可能拒绝（版本、节点名、参数越界）。
// 调用方**绝不能**把远程的 true 当成「从机已经照做」——那正是「推了方案就以为新方案在跑」
// 这类现场事故的来源。从机的否定应答走 `Ack{bOk=false}`，由会话层派发，不在本接口里等。
// 之所以不做成「等应答再返回」：那会让主机的调度循环阻塞在网络往返上，一台从机没响应
// 就能把整条线的节拍拖垮——而这正是本项目从头到尾在避免的事。
// =====================================================================================
#include "RunRecord.h"
#include <QByteArray>
#include <QString>
#include <QVariant>
#include <QtGlobal>

namespace quartz::link {

// 20261031 ZJH 工位执行器的抽象基类：主机调度只认它，本机与远程各有一个实现
class IStationExecutor {
public:
    virtual ~IStationExecutor() = default;  // 20261031 ZJH 虚析构，经基类指针删派生执行器时才能析构干净

    // 20261031 ZJH 本执行器负责的工位名，主机按它把结果与工位对上
    virtual QString station() const = 0;

    // 20260913 ZJH 能不能接活。本机看工位跑没跑起来，远程看会话在不在线。
    // 调用方据此决定是跳过这一站还是报警——**不要**拿它当「上一条命令成功了没有」
    virtual bool isReady() const = 0;

    // 20260913 ZJH 整段换流程。flowJson 原样转发不解释（与 `PushFlowMsg` 同款立场）：
    // 解释它是工位那一端的事，中间层多解释一次就多一处版本要对齐
    virtual bool pushFlow(const QByteArray& flowJson, quint32 nFlowVersion, QString* pErr) = 0;

    // 20261031 ZJH 改单个节点的单个参数：strNode 节点名、strKey 参数键、value 新值，失败原因写进 pErr
    virtual bool setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) = 0;

    // 20260913 ZJH 触发一次。nPartNo 是主机给这一件的号，**结果必须带着它回来**，
    // 否则主机没法把结果与触发对上，PartAggregator 按件号汇总就落空了。
    // nMasterTsUs 是主机时间戳，从机按时钟偏移折算（TimeSync 的用处）；本机执行器忽略它——
    // 本机就是主机，没有偏移可折算
    virtual bool trigger(quint64 nPartNo, qint64 nMasterTsUs, QString* pErr) = 0;

    // 20260913 ZJH 收结果。两边都产出 `vision::RunRecord`，于是 PartAggregator 这类下游
    // 一个字都不用改就能同时吃本地与远程的结果——这就是本接口存在的全部意义。
    // 远程记录的 `pFrame` 恒为空（像素不上线，见 LinkMessage.h），但 `bHasFrame` 照实说
    // 「那一轮本来有没有帧」，语义与 07适配层/README 已立的契约一致
    virtual void setRecordSink(vision::RecordPublisher fn) = 0;
};

}
