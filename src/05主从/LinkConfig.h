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
#include "LinkMessage.h"   // 20260914 ZJH HC11：ToolSpecMap
#include "PartAggregator.h"
#include <QByteArray>
#include <QSet>
#include <QStringList>
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::link {

// 20261031 ZJH 本机在链路里的身份，决定装配时起不起链路、起哪一端
enum class LinkRole {
    Standalone,   // 没有 link 段，或显式写了 standalone：不起任何链路
    Master,
    Slave,
};

// 20261031 ZJH 身份的英文名，即 link 段 role 键的取值，toJson 写回时用
const char* linkRoleName(LinkRole role);

// 20261031 ZJH 主机侧配置里的一台从机：名字、地址、端口
struct SlaveEndpoint {
    QString strName;          // 与 `executor: "slave:<名字>"` 对应
    QString strHost;          // 20261031 ZJH 从机的 IP 地址或主机名
    quint16 nPort = 7300;     // 架构文档 §8.4 的缺省
};

// 20260914 ZJH HC8：件号从哪来（架构文档 §8.6）。用户 2026-09-14 裁定走 **PLC 件号寄存器**。
// `Counter`（主机自己数）**有意不实现**：断电重启后与 PLC 对不上，硬触发时还会与从机的
// 触发计数漂移——留一个认得出名字但明确拒绝的取值，好过悄悄回落成另一种行为
enum class PartSourceKind { None, Plc };

// 20261031 ZJH 方案里件号源的配置，解析后交给 PlcPartSource
struct PartSourceConfig {
    PartSourceKind kind = PartSourceKind::None;  // 20261031 ZJH 缺省没有件号源，配了 plc 才读寄存器
    QString strChannel;              // 通道名，与方案 comm 段里的一致
    int     nAddress = 0;            // 20261031 ZJH 件号寄存器地址
    int     nWords = 1;              // 1 = 16 位，2 = 32 位
    bool    bHighWordFirst = true;   // 20261031 ZJH 32 位件号时高字在前还是低字在前
    int     nPollMs = 20;            // 架构文档 §7：边沿轮询缺省 20 ms
    quint64 nIdleValue = 0;          // 这个值表示「当前没有件」
};

// 20260914 ZJH HC12：停线时写给 PLC 的那个字（可选）。这才是产线**真正会停**的原因——
// 软件自己只能做到「不再触发工位」，传送带停不停要 PLC 看这个字。
// 写在**件号源那条线程**上（一次 PLC 往返最长 2 s，不能挂链路线程或界面线程），
// 所以**配了它就必须配 partSource**——装配期就拒，不留到运行期
struct HoldOutputConfig {
    QString strChannel;        // 20261031 ZJH 停线字所在的通道名
    int     nAddress   = -1;   // < 0 = 没配
    int     nHoldValue = 1;    // 停线时写的值
    int     nRunValue  = 0;    // 人工复位放行时写的值
    bool    configured() const { return nAddress >= 0; }  // 20261031 ZJH 地址非负才算配了停线字
};

// 20261031 ZJH 方案 link 段解析后的全部内容，单机时只有 role 有意义
struct LinkConfig {
    LinkRole               role = LinkRole::Standalone;  // 20261031 ZJH 缺省单机，没有 link 段就停在这里
    // 20260914 ZJH 只有主机侧有意义：全线的件号由主机定，从机跟着走（§8.2「PLC 全线唯一出口」）
    PartSourceConfig       partSource;
    QString                strPassword;           // 20261031 ZJH 两端比对的口令，空表示本端不校验
    quint16                nListenPort = 7300;    // 从机侧
    QVector<SlaveEndpoint> vecSlaves;             // 主机侧

    // 20260914 ZJH 下面这些的缺省值**逐条来自架构文档**，不是我现编的：
    // §8.4 心跳 500 ms / 连续 3 次判失联 / 退避 100 ms 起翻倍封顶 5 s / 对时每 10 s；
    // §8.6 汇总窗口 2 s；§8.7 失联缓冲 1000 条
    int nHeartbeatMs          = 500;
    int nMissesToLose         = 3;  // 20261031 ZJH 连续漏几次心跳判失联
    int nBackoffStartMs       = 100;  // 20261031 ZJH 重连退避的起点，毫秒
    int nBackoffMaxMs         = 5000;  // 20261031 ZJH 重连退避的封顶，毫秒
    int nTimeSyncMs           = 10'000;  // 20261031 ZJH 多久对一次时，毫秒
    int nUplinkBufferRecords  = 1000;    // 20261031 ZJH 从机失联缓冲最多攒几条记录
    int nAggregateWindowMs    = 2000;    // 20261031 ZJH 件号汇总等齐各工位的窗口，毫秒
    int nAggregateMaxPending  = 256;     // 20261031 ZJH 件号汇总同时挂着的件数上限
    MissingPolicy missing     = MissingPolicy::MissingIsNg;   // 架构文档 §16-4，用户裁定
    // 20260914 ZJH HC12：停线闸（用户 2026-09-14 裁定「错数据 ⇒ **默认**停线 + 人工复位」）。
    // 「默认」是用户的原话，所以留一个开关；关掉之后件号错位 / 方案不一致 / 规格不一致
    // 照样报警、照样丢那一站的记录，只是不停线——关它得是有意的，不是缺省
    bool             bStopLineOnError = true;
    HoldOutputConfig holdOutput;  // 20261031 ZJH 停线时写给 PLC 的那个字，可不配

    // 20260914 ZJH 解析失败**返回 false 并给原因**，不静默回落。
    // 这与界面那边「认不出的图像引擎名一律回落 halcon」是**有意不同**的两套规矩：
    // 引擎名写错了最多是换一种画法，而 role 写错意味着**整台机的身份错了**——
    // 一台本该当主机的机器悄悄以单机身份起来，整条线的从机全部没人管，
    // 而界面上看不出任何异常。这种错必须当场炸出来
    static bool fromJson(const QJsonObject& o, LinkConfig* pOut, QString* pErr);
    // 20261031 ZJH 按方案 link 段的格式写回 JSON，与 fromJson 互逆
    QJsonObject toJson() const;

    // 20261031 ZJH 按名字找从机端点，找不到返回空指针
    const SlaveEndpoint* slave(const QString& strName) const;
};

// 20260914 ZJH `"slave:从机A"` → `"从机A"`；`"local"`、空、以及 `"slave:"`（冒号后没名字）都返回空。
// 判「是不是本机」用 isLocalExecutor 而不是自己比字符串——全仓已经有六处在比 `== "local"`，
// 再多一处就再多一处将来会漏改的地方
QString slaveNameOf(const QString& strExecutor);
// 20261031 ZJH 执行器串是不是指本机，空串也算本机
bool    isLocalExecutor(const QString& strExecutor);

// 20260914 ZJH HC10：这个算子类型是不是「只许主机用」的那一类。
// 架构文档 §8.2 的表写明「PLC：主机是**全线唯一出口**，从机**不碰 PLC**」——
// 理由不是洁癖：一条线上有两个地方能写 PLC，写进去的顺序就不再由任何人控制，
// 而 PLC 那边看到的是两个互相矛盾的信号。
//
// **推方案时真的拦一下**，而不是指望没人这么配——「指望没人这么配」在产线上从来不成立。
// 拦的时候要报明是哪个工位的哪个节点，不然现场只知道「推不动」
bool isMasterOnlyTool(const QString& strToolType);

// 20260914 ZJH HC10：**流程指纹**（架构文档 §8.7「方案版本戳保证重连后不用旧方案」的落点）。
//
// 为什么是「指纹」而不是「递增的版本号」：版本号要有人维护、要跨重启持久化，而且它只回答
// 「你收到我第几次推送了没有」；指纹回答的是**「你现在跑的到底是不是我以为的那一份」**——
// 后者才是真问题。而且两边各自从自己那份流程算，**不需要任何人先推一次方案**就能比对，
// 于是「两台机的方案文件本来就不一样」这种最常见的情形当场就能发现。
//
// 规范化的两条：
//   * **节点按名字排序**——书写顺序与执行无关（`Flow::topoOrder` 注释明写「顺序与节点在
//     JSON 里的书写顺序无关，稳定可复现」），排序能消掉一类假不一致；
//   * **边保持原序**——`Flow::predecessors` 返回的前驱是「按 edges 里出现的顺序」，
//     边序是有语义的，排序会把真的改动藏起来。
//
// **画布坐标 `pos` 不进指纹**：挪一下节点位置是纯装饰改动，把它算进去的话，
// 两台机只要有人拖过一次节点就报「方案不一致」——与参数指纹排除显示类字段是同一个道理。
//
// 算不出来（JSON 坏、不是对象）返回 **0**，含义是「未知」，比对方一律不判不一致——
// 拿一个算错的指纹去报警，比不报警更糟
quint32 flowFingerprint(const QByteArray& flowJson);

// 20260914 ZJH HC11：**参数指纹**（用户 2026-09-14 裁定：规格不一致时**拒绝推送**，报明哪个算子哪些键对不上）。
//
// 流程指纹（HC10）比的是方案文件本身；这条比的是**算子插件的参数规格**——同一份方案推到装着
// 旧版算子的从机上，流程指纹一致，旧算子把新键静默丢掉，主机判 NG 的从机判 OK 而两边都不报错。
// 握手只比算子名字挡不住它（名字没变），三个版本号也挡不住（实践中都恒为 "0.1"）。
//
// 三条规矩：
//   * **只比交集**——setTools 是本方案用到的算子；从机多装少装一个用不到的插件不该握不上手；
//   * **主机自己没有的算子不判**（写进 pUnverifiable）——那时主机连指纹都算不出，
//     文案要写成「这个节点两端都没法校验」而不是「缺键」，前者才会让人去装插件；
//   * **从机没报（remote 为空）不判**——老版本从机，未知不算错。
// 不一致时 pWhy **点名算子与键**，两边的签名都带上：现场拿着这句话能直接对照两台机的插件版本
QSet<QString> toolTypesOf(const QByteArray& flowJson);
// 20261031 ZJH 比对两端算子参数规格，只看本方案用到的算子，不一致时在 pWhy 里点名
bool toolSpecsCompatible(const ToolSpecMap& local, const ToolSpecMap& remote, const QSet<QString>& setTools,
                         QString* pWhy, QStringList* pUnverifiable = nullptr);

// 20260914 ZJH 检查一段 Flow JSON 里有没有只许主机用的算子。
// 有就返回 false 并在 pErr 里点名（工位 + 节点 + 算子类型）；解不开 JSON 也返回 false。
// strStation 只用于报文，本函数不认识工位表
bool flowAllowedOnSlave(const QString& strStation, const QByteArray& flowJson, QString* pErr);

}
