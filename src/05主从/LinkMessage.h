#pragma once
// 20260913 ZJH HC6-T3：主从消息集（架构文档 §8.5）。每条消息负责把自己变成 `LinkFrame::payload`，
// 以及从 payload 还原回来。帧怎么走线在 LinkFrame.h，本文件只管**里面装什么**。
//
// 三条贯穿全文件的约定：
//
// **① 控制消息用 UTF-8 JSON，只有 ImageChunk 用二进制。** 像素塞进 JSON 要先 base64——
// 体积涨三分之一，编解码还慢。控制消息量小、可读性值钱（抓包就能看懂），所以用 JSON。
//
// **② 解码一律「返回 false + 给原因」，绝不抛、绝不静默退化。** Qt 的 `toInt()` 对字符串
// 返回 0、`toString()` 对数字返回空，靠这种静默退化会让「类型写错的报文」变成「合法但全零的
// 命令」——从机会去触发一个不存在的工位。所以每个必填字段都显式验类型。
//
// **③ 同协议大版本下，多出来的字段一律忽略而不是报错。** 这是滚动升级的前提：
// 新版本给某条消息加了字段，老版本收到必须照常工作；报错的话，任何一次加字段都变成一次停线升级。
#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QtGlobal>

namespace quartz::link {

// ========================= 握手 =========================

struct HelloMsg {          // 主 → 从
    quint16 nProtocolVersion = 1;  // 20261031 ZJH 主机的协议版本，从机按它判兼容
    QString strSoftwareVersion;    // 20261031 ZJH 主机软件版本，不同则拒绝握手
    QString strHalconVersion;      // 20261031 ZJH 主机 HALCON 版本，不同则拒绝握手
    QString strPassword;    // 见下面 passwordAccepted 的注释：这是配错机器的护栏，不是安全机制
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, HelloMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，字段缺失或类型不对返回 false 并写原因
};

// 20260914 ZJH HC11：算子类型名 → （参数键 → 签名）。签名由 abi/ParamSignature.h 算，两端同一份实现
using ToolSpecMap = QHash<QString, QMap<QString, QString>>;

struct HelloAckMsg {       // 从 → 主
    quint16     nProtocolVersion = 1;  // 20261031 ZJH 从机的协议版本
    QString     strSoftwareVersion;    // 20261031 ZJH 从机软件版本
    QString     strHalconVersion;      // 20261031 ZJH 从机 HALCON 版本
    QStringList lstTools;   // 本机已加载的算子类型名，供主机推方案前比对
    // 20260914 ZJH HC11：每个算子的参数规格签名表。握手一次报一次（不进心跳——它是静态的，
    // 27 个算子约几 KB，每 500 ms 带一遍是浪费）。**只比名字挡不住版本漂移**：
    // 同名 `Caliper` 装着旧版插件时握手照过，主机推带新键的方案过去，旧算子把新键静默丢掉，
    // 主机判 NG 的东西从机判 OK 而两边都不报错。缺这个键 = 老版本从机 ⇒ 主机不判（未知不算错）
    ToolSpecMap mapToolSpecs;
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, HelloAckMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20260913 ZJH 架构文档 §8.4 的明文：「协议版本、软件版本、HALCON 版本，任一不同拒绝并记日志」。
// 严到这个程度是有道理的——主从两端跑同一份方案，**HALCON 版本不同意味着同一张图可能算出
// 不同的数**，那种「两台机结果对不上」最难查；软件版本不同则意味着算子实现可能已经变了。
// 代价是滚动升级必须两端同时做，这是本设计接受的取舍。
// 不兼容时 pWhy 写明是**哪一个**不同以及对端报的是什么，好让现场直接看出该升哪一台
bool handshakeCompatible(const HelloMsg& local, const HelloAckMsg& remote, QString* pWhy);

// 20260913 ZJH 口令校验。**这不是安全机制**——v1 明确不加密，口令明文过局域网，
// 能抓包的人就能拿到。它是**配错机器的护栏**：防止把这台从机接到隔壁那条线的主机上。
// 即便如此，pWhy 里也绝不写出任何一方的口令：日志会被拷来拷去、截图发到群里，
// 口令跟着走就从「护栏」变成真问题了。
// 两端都为空 ⇒ 放行（单机与实验室场景不该被护栏挡住）；一端有一端无 ⇒ 拒（多半是漏配）
bool passwordAccepted(const QString& strLocal, const QString& strRemote, QString* pWhy);

// 20260913 ZJH 推方案前逐节点比对（架构文档 §8.4）：流程里用到而对端没有的算子。
// 不比对的话，方案推过去、从机跑到那个节点才报错——那时产线已经在跑了。
// 结果**去重且保持首次出现的顺序**：同一个算子在流程里用了三次，报文不该说三遍
QStringList missingTools(const QStringList& lstRequired, const QStringList& lstAvailable);

// 20260913 ZJH HC6-T5：参数值与 `SetParamMsg::strValueJson` 之间的换算，主从两端共用一份。
//
// `strValueJson` 装的是**一个裸 JSON 值**：`12.5`、`3`、`true`、`"文字"`。不自造类型标记，
// 也不外面再套一层对象——套一层的话线上会变成 `{"v":12.5}`，抓包时多一层壳，而选 JSON
// 本来就是为了抓包能看懂。
//
// 实现上借 Qt 的编解码器（临时包成单元素数组再剥掉方括号），不手写字符串转义：
// 转义表自己写一份是经典的出错点，而带引号、反斜杠、中文的参数值现场都会出现。
QString encodeParamValue(const QVariant& value);
// 20260913 ZJH 解不出来一律 false + 给原因，绝不退化成「缺省值」——一个类型写错的
// 改参报文变成「合法但为 0 的参数」，从机会照着那个 0 去跑
bool    decodeParamValue(const QString& strValueJson, QVariant* pOut, QString* pErr);

// ========================= 主 → 从 的命令 =========================

struct PushFlowMsg {
    QString    strStation;    // 20261031 ZJH 目标工位名
    QByteArray flowJson;      // 整段 Flow 的 JSON，原样转发不解释
    quint32    nFlowVersion = 0;  // 20261031 ZJH 流程版本戳，由主机给出
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, PushFlowMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20261031 ZJH 改参数命令：哪个工位、哪个节点、哪个参数键改成什么值
struct SetParamMsg {
    QString strStation, strNode, strKey;  // 20261031 ZJH 工位名、节点名、参数键
    QString strValueJson;     // 值按 JSON 编码（数字/字符串/布尔都能装），避免自造类型标记
    QByteArray toPayload() const;         // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, SetParamMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20261031 ZJH 触发命令：让从机的某个工位拍这一件
struct TriggerMsg {
    QString strStation;        // 20261031 ZJH 目标工位名
    quint64 nPartNo = 0;       // 20261031 ZJH 主机给这一件的件号，结果要带着它回来
    qint64  nMasterTsUs = 0;   // 主机时间戳，供从机按时钟偏移折算
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, TriggerMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20261031 ZJH 控制命令：启动、停止、切换产品
struct ControlMsg {
    // 20260913 ZJH 用字符串而不是枚举值上线：加一种控制动作时老版本收到能原样拒绝并说清楚
    // 「不认识的控制动作 XXX」，而不是把一个陌生的整数当成某个已知动作执行
    QString strAction;         // "Start" / "Stop" / "SwitchProduct"
    QString strArg;            // SwitchProduct 时是方案编号
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, ControlMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20260914 ZJH HC9：件号对齐（架构文档 §8.6）。硬触发的工位主机发不了触发，
// 所以改为告诉它「下一次触发是第几件」，从机自己往下数。
// 发的时机：链路上线时、以及显式复位时。**偏差超限时不自动重发**——那会把一次真故障
// （相机多打了一下 / 漏打了一下）悄悄抹平，而 §8.6 要的是「立即报警并要求复位」
struct PartBaseMsg {
    QString strStation;        // 20261031 ZJH 目标工位名
    quint64 nNextPartNo = 0;   // 0 = 撤销对齐
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, PartBaseMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20261031 ZJH 取图请求：主机要看某一帧时向从机要图
struct RequestImageMsg {
    QString strStation;  // 20261031 ZJH 工位名
    quint64 nFrameId = 0;  // 20261031 ZJH 要哪一帧
    int     nQuality = 80;  // 20261031 ZJH 压缩质量
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, RequestImageMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// ========================= 从 → 主 的上报 =========================

// 20260913 ZJH 上线的运行记录**只带主机需要的那些字段**——汇总要件号与判定，追溯要时间戳与耗时。
// 显示包、叠加图元、尤其是**像素一概不上线**：主机要看图时另发 RequestImage，按 ImageChunk 取。
// 把图挂在每条记录上会让一条 10 fps 的线占满百兆网，而绝大多数记录根本没人看
struct RunRecordMsg {
    QString strStation;  // 20261031 ZJH 产出这条记录的工位名
    quint64 nPartNo = 0;  // 20261031 ZJH 这一件的件号，0 表示未知
    quint64 nRunSeq = 0;  // 20261031 ZJH 工位自己的运行序号
    bool    bOk = false;  // 20261031 ZJH 这一轮的判定，合格为真
    qint64  nTotalUs = 0;  // 20261031 ZJH 这一轮的总耗时，微秒
    qint64  nDoneTsUs = 0;  // 20261031 ZJH 这一轮完成时刻，从机时钟微秒
    // 20260913 ZJH HC6-T5：这一轮**本来有没有帧**。不带它的话，从机的软触发超时记录
    // （压根没拍到图）与一条真的判了不合格的记录在主机那头长得一模一样，而架构文档 §16-4
    // 明说「报文要让人一眼分得清『没检』与『检出不合格』」。
    // 语义沿用 07适配层/README 已立的契约：**为真也可能没有像素**——那一轮有帧，只是像素不上线。
    // 缺省为真、缺字段时保持真：老版本发来的报文里没有这个键，而它们绝大多数是正常记录；
    // 判不判合格本来就由 bOk 说了算，这个键只影响主机怎么**解释**一条 NG
    bool    bHasFrame = true;
    // 20260914 ZJH HC10：这条记录是**用哪一份方案**算出来的（`flowFingerprint`）。主机拿它与
    // 自己那份比，对不上的记录**丢弃并告警**——架构文档 §8.7「方案版本戳保证重连后不用旧方案」。
    // 为什么记录上也要带、不只靠心跳：心跳最快 500 ms 一拍，10 fps 的线上那是五条记录；
    // 换型之后头几条旧方案的结果要是进了汇总，就是给一批按旧规格检的件盖了新规格的章。
    // 0 = 未知（老版本从机没这个键），主机对 0 一律不判
    quint32 nFlowVersion = 0;
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, RunRecordMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20261031 ZJH 从机心跳：链路保活之外顺带上报运行状况
struct HeartbeatMsg {
    quint64 nFrames = 0;  // 20261031 ZJH 从机累计帧数
    quint64 nQueueDropped = 0;  // 20261031 ZJH 从机队列丢掉的帧数
    double  dFps = 0.0;         // 20261031 ZJH 从机当前帧率
    bool    bCameraOnline = false;  // 20261031 ZJH 从机相机是否在线
    quint32 nFlowVersion = 0;    // 20261031 ZJH 整机一个的方案版本，纯透传
    quint64 nTriggerCount = 0;   // 硬触发下与主机对齐件号用（§8.6：偏差超 1 立即报警）
    // 20260913 ZJH HC6-T6：失联期间**被丢掉的上报条数**（累计）。断网时从机把结果缓进有界环，
    // 环满丢最旧；这个数是主机唯一能知道「那一段有个洞」的途径。
    // 「主机知道自己缺了 37 条」与「主机以为自己拿到了全部」是完全不同的两件事——
    // 追溯时前者是可接受的结论，后者是事故
    quint64 nUplinkDropped = 0;
    // 20260914 ZJH HC9：每个工位**最后一次出结果的件号**。主机拿它与自己的 PLC 件号比，
    // 差得离谱就说明从机那边的编号已经与主机错开了（相机多打了一下或漏打了一下）——
    // 而错开之后每条记录看着都正常，汇总照样「凑齐」，只是凑的是别的件的数据。
    // 那是这一整套里最安静也最贵的一种错，只有比对才看得出来
    QHash<QString, quint64> mapLastPartNo;
    // 20260914 ZJH HC10：每个工位**现在跑的那份方案**的指纹。与 nFlowVersion（整机一个、
    // 纯透传）不同，这个按工位分——一台从机跑三个工位时三份方案各自有各自的指纹。
    // 主机拿它与自己方案里同名工位的指纹比，于是**不需要任何人先推一次方案**就能发现
    // 「两台机的方案文件本来就不一样」——那是现场最常见的形状：主机上改了，忘了同步到从机
    QHash<QString, quint32> mapFlowVersion;
    // 20261018 ZJH Q13f-T1（设计 R3）：从机的产线状态。主机按它对账发启动、远程工位的触发认它、界面显示。
    // 老版本从机不带这一段：bHasLine = 假 = 不知道（主机不发启动、触发照旧发）
    bool    bHasLine = false;   // 20261018 ZJH 心跳里有没有 line 段
    int     nLineCode = 0;      // 20261018 ZJH 状态码（lineStateCode：MERLIC 的按位编码）
    quint16 nLineBits = 0;      // 20261018 ZJH 状态位（lineStatusBits：就绪 / 运行 / 出错 / 接管 / 忙 / 停机 / 未装配 / 启动中）
    QString strLineError;       // 20261018 ZJH 出错态时的原因（不在出错态为空）
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, HeartbeatMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20261031 ZJH 从机上报的告警
struct AlarmMsg {
    QString strLevel, strModule, strText;  // 20261031 ZJH 级别、来源模块、告警文本
    QByteArray toPayload() const;          // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, AlarmMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20260913 ZJH 图像分片：**唯一走二进制的一条**。载荷 = 定长头 + 裸字节，理由见文件头注释
struct ImageChunkMsg {
    QString    strStation;  // 20261031 ZJH 图来自哪个工位
    quint64    nFrameId = 0;  // 20261031 ZJH 哪一帧的图
    quint32    nChunkIndex = 0;  // 20261031 ZJH 本片是第几片，从 0 起
    quint32    nChunkCount = 0;  // 20261031 ZJH 这一帧一共几片
    QByteArray bytes;            // 20261031 ZJH 本片的裸字节
    QByteArray toPayload() const;  // 20261031 ZJH 编成定长头加裸字节的二进制载荷
    static bool fromPayload(const QByteArray& payload, ImageChunkMsg* pOut, QString* pErr);  // 20261031 ZJH 从二进制载荷解出，失败返回 false 并写原因
};

// ========================= 时间同步与应答 =========================

struct TimeSyncMsg {           // 主 → 从
    qint64 nT1Us = 0;          // 20261031 ZJH 主机发出请求的时刻 t1
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, TimeSyncMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20260913 ZJH 四时间戳往返法（架构文档 §8.4）：t1 主发、t2 从收、t3 从回、t4 主收。
// 偏移 = ((t2−t1) + (t3−t4)) / 2，往返 = (t4−t1) − (t3−t2)。主机自己有 t1 与 t4，
// 所以回包里带上 t1 是为了让主机能把乱序/重复的应答**对上号**，不是冗余
struct TimeSyncAckMsg {        // 从 → 主
    qint64 nT1Us = 0, nT2Us = 0, nT3Us = 0;  // 20261031 ZJH 原样带回的 t1、从机收到时刻 t2、从机回包时刻 t3
    QByteArray toPayload() const;            // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, TimeSyncAckMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

// 20261031 ZJH 通用应答：对某一帧说成或不成，不成时带原因
struct AckMsg {
    quint32 nAckSeq = 0;       // 被应答的那一帧的 seq
    bool    bOk = false;       // 20261031 ZJH 对端是否照做了
    QString strError;          // 20261031 ZJH 不成时的原因，排障的唯一线索
    QByteArray toPayload() const;  // 20261031 ZJH 编成 JSON 载荷
    static bool fromPayload(const QByteArray& payload, AckMsg* pOut, QString* pErr);  // 20261031 ZJH 从载荷解出，失败返回 false 并写原因
};

}
