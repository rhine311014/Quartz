#pragma once
// 20260914 ZJH HC7-T1：方案里的主从链路段（架构文档 §8）。纯解析，不碰网络。
//
// 方案文件长这样（**没有 `link` 段就是单机**，一行网络代码都不跑——这正是
// 「单机是主从的特例」的落法，也保证所有既有方案一个字不改、行为完全不变）：
//
// ```json
// "link": {
//   "role": "master",                  // standalone（缺省） / master / slave
//   "password": "线体A",                // 配错机器的护栏，不是安全机制；两端都空 = 不校验
//   "listenPort": 7300,                // 从机用：等主机连进来
//   "slaves": [                        // 主机用：每台从机一条
//     {"name": "从机A", "host": "192.168.1.20", "port": 7300}
//   ]
// }
// ```
//
// 工位靠 `StationDef::executor` 认领：`"local"` 在本机跑，`"slave:从机A"` 派给上面那台。
// 名字对不上的**装配期就拒绝并点名**，不等到运行时那个工位静默不跑——
// 「方案推上去了但那一站什么都没发生」是现场最难查的一类故障。
#include "PartAggregator.h"
#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::link {

enum class LinkRole {
    Standalone,   // 没有 link 段，或显式写了 standalone：不起任何链路
    Master,
    Slave,
};

const char* linkRoleName(LinkRole role);

struct SlaveEndpoint {
    QString strName;          // 与 `executor: "slave:<名字>"` 对应
    QString strHost;
    quint16 nPort = 7300;     // 架构文档 §8.4 的缺省
};

// 20260914 ZJH HC8：件号从哪来（架构文档 §8.6）。用户 2026-09-14 裁定走 **PLC 件号寄存器**。
// `Counter`（主机自己数）**有意不实现**：断电重启后与 PLC 对不上，硬触发时还会与从机的
// 触发计数漂移——留一个认得出名字但明确拒绝的取值，好过悄悄回落成另一种行为
enum class PartSourceKind { None, Plc };

struct PartSourceConfig {
    PartSourceKind kind = PartSourceKind::None;
    QString strChannel;              // 通道名，与方案 comm 段里的一致
    int     nAddress = 0;
    int     nWords = 1;              // 1 = 16 位，2 = 32 位
    bool    bHighWordFirst = true;
    int     nPollMs = 20;            // 架构文档 §7：边沿轮询缺省 20 ms
    quint64 nIdleValue = 0;          // 这个值表示「当前没有件」
};

struct LinkConfig {
    LinkRole               role = LinkRole::Standalone;
    // 20260914 ZJH 只有主机侧有意义：全线的件号由主机定，从机跟着走（§8.2「PLC 全线唯一出口」）
    PartSourceConfig       partSource;
    QString                strPassword;
    quint16                nListenPort = 7300;    // 从机侧
    QVector<SlaveEndpoint> vecSlaves;             // 主机侧

    // 20260914 ZJH 下面这些的缺省值**逐条来自架构文档**，不是我现编的：
    // §8.4 心跳 500 ms / 连续 3 次判失联 / 退避 100 ms 起翻倍封顶 5 s / 对时每 10 s；
    // §8.6 汇总窗口 2 s；§8.7 失联缓冲 1000 条
    int nHeartbeatMs          = 500;
    int nMissesToLose         = 3;
    int nBackoffStartMs       = 100;
    int nBackoffMaxMs         = 5000;
    int nTimeSyncMs           = 10'000;
    int nUplinkBufferRecords  = 1000;
    int nAggregateWindowMs    = 2000;
    int nAggregateMaxPending  = 256;
    MissingPolicy missing     = MissingPolicy::MissingIsNg;   // 架构文档 §16-4，用户裁定

    // 20260914 ZJH 解析失败**返回 false 并给原因**，不静默回落。
    // 这与界面那边「认不出的图像引擎名一律回落 halcon」是**有意不同**的两套规矩：
    // 引擎名写错了最多是换一种画法，而 role 写错意味着**整台机的身份错了**——
    // 一台本该当主机的机器悄悄以单机身份起来，整条线的从机全部没人管，
    // 而界面上看不出任何异常。这种错必须当场炸出来
    static bool fromJson(const QJsonObject& o, LinkConfig* pOut, QString* pErr);
    QJsonObject toJson() const;

    const SlaveEndpoint* slave(const QString& strName) const;
};

// 20260914 ZJH `"slave:从机A"` → `"从机A"`；`"local"`、空、以及 `"slave:"`（冒号后没名字）都返回空。
// 判「是不是本机」用 isLocalExecutor 而不是自己比字符串——全仓已经有六处在比 `== "local"`，
// 再多一处就再多一处将来会漏改的地方
QString slaveNameOf(const QString& strExecutor);
bool    isLocalExecutor(const QString& strExecutor);

// 20260914 ZJH HC10：这个算子类型是不是「只许主机用」的那一类。
// 架构文档 §8.2 的表写明「PLC：主机是**全线唯一出口**，从机**不碰 PLC**」——
// 理由不是洁癖：一条线上有两个地方能写 PLC，写进去的顺序就不再由任何人控制，
// 而 PLC 那边看到的是两个互相矛盾的信号。
//
// **推方案时真的拦一下**，而不是指望没人这么配——「指望没人这么配」在产线上从来不成立。
// 拦的时候要报明是哪个工位的哪个节点，不然现场只知道「推不动」
bool isMasterOnlyTool(const QString& strToolType);

// 20260914 ZJH 检查一段 Flow JSON 里有没有只许主机用的算子。
// 有就返回 false 并在 pErr 里点名（工位 + 节点 + 算子类型）；解不开 JSON 也返回 false。
// strStation 只用于报文，本函数不认识工位表
bool flowAllowedOnSlave(const QString& strStation, const QByteArray& flowJson, QString* pErr);

}
