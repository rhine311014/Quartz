#pragma once
// 20260913 ZJH HC6-T6：从机代理（架构文档 §8.3）。从机那一端的「总机」：
// 收主机的命令、派给本机工位、把结果送回去，断网时把结果缓着、重连后补发。
//
// 命令怎么执行**不在本类**：它派给 `IStationExecutor`（生产上就是 `LocalExecutor`）。
// 于是从机跑一个工位与主机跑一个本机工位走的是同一段代码——这是 T5 那个接口的第二个用处。
//
// ======================= 失联缓冲：三条决定与它们的代价 =======================
// **① 有界，不是无界。** 一次长断网就能把从机内存吃光，而那台机上还跑着产线。
// 与本项目每一跳一样，这里也必须有界。
//
// **② 环满时丢最旧。** 断网期间产线仍在跑，主机重连后最想知道的是「现在什么情况」；
// 丢最旧能让缓冲始终是最近 N 条。代价是断网初期的记录会先没。
//
// **③ 丢了多少必须上报**（走心跳的 `nUplinkDropped`，累计值）。这一条比前两条都重要：
// 「主机知道自己缺了 37 条」与「主机以为自己拿到了全部」是完全不同的两件事——
// 追溯时前者是可接受的结论，后者是事故。
//
// 补发**按原顺序**，且每拍 poll 有上限：重连那一瞬间把几百条一次灌出去，会把那一拍
// 变成一次长阻塞，等于刚恢复就先把节拍拖垮一次。
// ===========================================================================
#include "IStationExecutor.h"
#include "LinkSession.h"
#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>
#include <functional>

namespace quartz::link {

// 20261031 ZJH 从机代理：收主机命令派给本机工位，把结果缓起来再送回主机
class SlaveAgent {
public:
    // 20260913 ZJH 进程级动作（Start/Stop/SwitchProduct）不是某个工位的事，也不该由本类
    // 自己去动引擎——那是组合根的职责。做成注入：认不认识这个动作由本类判，怎么做由外面定
    using ControlFn = std::function<bool(const QString& strAction, const QString& strArg, QString* pErr)>;
    // 20260913 ZJH 取图：主机点某一帧要看图时调它，返回已编码的图像字节（JPEG/PNG 由实现定）。
    // 不接的话取图请求被明确拒绝——**不是静默不理**，那会让主机界面上的「取图」按钮永远转圈
    using ImageFn = std::function<bool(const QString& strStation, quint64 nFrameId, int nQuality,
                                       QByteArray* pOut, QString* pErr)>;
    // 20260913 ZJH 心跳要填的运行状况，由组合根从各工位统计里汇总。本类只负责把它送上去
    using StatusFn = std::function<HeartbeatMsg()>;
    // 20260914 ZJH HC9：件号对齐。主机说「工位 X 下一次触发是第 N 件」，怎么落到发号器上
    // 由拥有者决定（发号器是按**相机**分的，而这条消息按工位寻址——那层映射归组合根）
    using PartBaseFn = std::function<bool(const QString& strStation, quint64 nNextPartNo, QString* pErr)>;

    // 20261031 ZJH 从机代理参数
    struct Config {
        // 20260914 ZJH 失联缓冲上限（条），**架构文档 §8.7 的缺省**（HC6 落地时我写的是 512，
        // HC7 接线时核文档改回 1000）。按一条 10 fps 的线算约 100 s；再长的断网本来就该靠
        // 本机落盘而不是靠内存缓冲
        int nMaxBufferedRecords = 1000;
        // 每拍 poll 最多补发多少条。见类注释：重连瞬间一次灌完会把那一拍变成长阻塞
        int nResendPerPoll      = 64;
        // 图像分片大小。256 KiB：单帧载荷上限是 64 MiB，但一片太大就会长时间占住链路，
        // 让心跳与命令排在它后面——取图是最不急的那件事，不该挡住别的
        int nImageChunkBytes    = 256 * 1024;
        // 20261015 ZJH Q13a 评审 A-C2：工位收下推来的流程时，指纹当场改成推来那份的（HC10 原行为，缺省）。
        // 应用是异步的（组合根投到主线程重装、忙时还要等）就关掉：由真装上之后的登记来改（LinkAssembler::buildSlave），
        // 免得旧流程的记录在装上之前盖着新指纹被主机收下
        bool bFlowVersionOnPush = true;
    };

    // 20261031 ZJH 从机代理的累计计数，任意线程经 stats 读快照
    struct Stats {
        quint64 nRecordsSent     = 0;   // 20261031 ZJH 已交给发送通道并从缓冲摘掉的记录条数
        quint64 nRecordsBuffered = 0;   // 当前缓着几条
        quint64 nRecordsDropped  = 0;   // 环满丢掉的累计条数，随心跳上报
        quint64 nCmdOk           = 0;   // 20261031 ZJH 照做成功的命令条数
        quint64 nCmdRejected     = 0;   // 20261031 ZJH 被拒的命令条数
        quint64 nImageChunksSent = 0;   // 20261031 ZJH 已发出的图像分片数
    };

    // 20260914 ZJH HC7：吃 ILinkSender 而不是 LinkSession，理由同 RemoteExecutor
    SlaveAgent(const Config& cfg, ILinkSender& sender);

    // 20260913 ZJH 登记本机工位。名字要与主机方案里的工位名一致，对不上的命令会被明确拒绝
    // （而不是静默丢——主机会以为它照做了）。指针只是借用，所有权在组合根
    void addStation(const QString& strStation, IStationExecutor* pExecutor);

    void setControl(ControlFn fn) { m_control = std::move(fn); }  // 20261031 ZJH 记下控制回调，不接则控制命令一律拒
    void setImageProvider(ImageFn fn) { m_image = std::move(fn); }  // 20261031 ZJH 记下取图回调，不接则取图请求一律拒
    void setPartBase(PartBaseFn fn) { m_partBase = std::move(fn); }  // 20261031 ZJH 记下件号对齐回调，不接则 PartBase 一律拒
    void setStatusProvider(StatusFn fn);  // 20261031 ZJH 记下心跳运行状况的提供者
    // 20261018 ZJH Q13f-T1（设计 R3）：本机产线此刻的状态（状态码、状态位、出错原因），随每拍心跳报给主机。**任意线程**（组合根在 stateChanged 时调）；
    // 没调过 = 心跳不带 line 段（主机当「不知道」）
    void setLineStatus(int nCode, quint16 nBits, const QString& strError);
    // 20261018 ZJH Q13f-T1（设计 R2）：工位门。关着时主机发来的触发、改参一律拒（「从机产线没有在跑」），推送、件号基准、控制、对时、取图照收。
    // **任意线程**；关门时取派发同一把锁——返回时正在派的那一条已经派完（调用方随后停工位，链路线程不会在工位正在停的时候碰它）。缺省开着
    void setStationsOpen(bool bOpen);
    bool stationsOpen() const;   // 20261018 ZJH Q13f-T1：工位门开没开（任意线程）
    // 20261019 ZJH Q13f 评审 A-C2 / B-C1（HC9）：清掉各工位记的「最后一次出结果的件号」（心跳从此不带，直到下一条带件号的记录）。
    // 组合根在从机起线 / 停线时调（同时把发号器撤回没对齐）：上一轮的件号不能留到主机重立基准之后拿去比对。任意线程
    void resetPartTracking();
    // 20260914 ZJH HC10：登记这个工位**现在跑的那份方案**的指纹（`flowFingerprint`）。
    // 之后这一站的每条记录都盖上它、每拍心跳都报它。拥有者在装配时从本机方案算一次；
    // 主机推方案成功时本类自己从推来的那份重算——**报的永远是实际在跑的，不是被告知的**。
    // 任意线程；0 表示未知（主机对 0 不判）
    void setFlowVersion(const QString& strStation, quint32 nFlowVersion);

    // 20260914 ZJH 工位线程发布记录时调进来，**任意线程**。
    // **一律先进缓冲，绝不在这里发**——HC6 里这里是「在线就直发」，那在替身上没问题，
    // 一接真 socket 就成了在工位线程上碰链路线程的 socket（Qt 的 socket 有线程亲和，
    // Debug 版直接断言，Release 版是数据竞争）。真正发出去由 poll() 在链路线程上做，
    // 最多晚一个 tick（缺省 5 ms）。顺带把「在线/离线两条路」合成了一条，少一处会走歪的分支
    void onRecord(const vision::RunRecord& rec);

    // 20260914 ZJH 心跳的载荷。由拥有者接到会话的 setHeartbeatPayload 上——
    // 本类不再自己去动会话（它现在只认 ILinkSender，碰不到会话那些单线程的 setter）
    QByteArray heartbeatPayload() const;

    // 20260913 ZJH 会话的 frameSink 接到这里。返回值表示这一帧有没有被消化
    bool dispatch(const LinkFrame& frame);

    // 20260913 ZJH 推进：补发缓冲。与本目录其它类一样**不自己起线程**，由拥有者按节拍调
    void poll(qint64 nNowUs);

    Stats stats() const;  // 20261031 ZJH 计数的快照，加锁读

private:
    // 20260913 ZJH 每条命令都回一条 Ack，nAckSeq 是那条命令帧的 seq。
    // 没有它的话，主机那边 `send()` 返回的 true 只是「发出去了」，永远等不到「做成了没有」
    void ack(quint32 nCmdSeq, bool bOk, const QString& strError);
    IStationExecutor* executorOf(const QString& strStation) const;  // 20261031 ZJH 按工位名找执行器，没登记返回空
    void handlePushFlow(const LinkFrame& f);                        // 20261031 ZJH 处理推方案命令
    void handleSetParam(const LinkFrame& f);                        // 20261031 ZJH 处理改参数命令，受工位门约束
    void handleTrigger(const LinkFrame& f);  // 20261031 ZJH 处理触发命令，受工位门约束
    void handleControl(const LinkFrame& f);  // 20261031 ZJH 处理控制命令，只认三种动作
    void handleRequestImage(const LinkFrame& f);                    // 20261031 ZJH 处理取图请求，按片发回图像字节
    void handleTimeSync(const LinkFrame& f, qint64 nNowUs);         // 20261031 ZJH 处理对时请求，nNowUs 是收到的时刻 t2
    void handlePartBase(const LinkFrame& f);                        // 20261031 ZJH 处理件号对齐命令
    // 20260913 ZJH 把一条记录编成 RunRecordMsg。像素一概不上线（LinkMessage.h 的明文），
    // 但 bHasFrame 照实带——主机要分得清「没检到」与「检出不合格」
    static QByteArray encodeRecord(const vision::RunRecord& rec, quint32 nFlowVersion);
    void bufferLocked(const QByteArray& payload);  // 20261031 ZJH 把一条已编码的记录放进失联缓冲，调用方须已持有 m_mutex

    Config                             m_cfg;      // 20261031 ZJH 代理参数，构造时已夹过一次
    ILinkSender*                       m_pSender;  // 20261031 ZJH 发消息的通道，借用不持有
    QHash<QString, IStationExecutor*>  m_mapStations;  // 20261031 ZJH 工位名到执行器，执行器归组合根所有
    ControlFn                          m_control;      // 20261031 ZJH 控制回调
    ImageFn                            m_image;        // 20261031 ZJH 取图回调
    PartBaseFn                         m_partBase;     // 20261031 ZJH 件号对齐回调
    // 20260914 ZJH 每个工位最后一次出结果的件号，随心跳上报供主机比对。
    // 受 m_mutex 保护：onRecord 在工位线程上写，heartbeatPayload 在链路线程上读
    QHash<QString, quint64>            m_mapLastPartNo;
    // 20260914 ZJH HC10：每个工位现在跑的方案指纹。受 m_mutex 保护：setFlowVersion 在
    // 装配期或链路线程（推方案）上写，onRecord 在工位线程上读，heartbeatPayload 在链路线程上读
    QHash<QString, quint32>            m_mapFlowVersion;
    StatusFn                           m_status;             // 20261031 ZJH 心跳运行状况的提供者
    // 20261018 ZJH Q13f-T1：产线状态快照（受 m_mutex 保护：setLineStatus 在界面线程写，heartbeatPayload 在链路线程读）
    bool                               m_bHasLine = false;   // 20261018 ZJH 设过没有
    int                                m_nLineCode = 0;      // 20261018 ZJH 状态码
    quint16                            m_nLineBits = 0;      // 20261018 ZJH 状态位
    QString                            m_strLineError;       // 20261018 ZJH 出错原因
    // 20261018 ZJH Q13f-T1：工位门。触发 / 改参派发期间一直持着它（关门的人等在途那一条派完）；与 m_mutex 分开——派发里的应答要取 m_mutex 记统计
    mutable QMutex                     m_gateMutex;
    bool                               m_bStationsOpen = true;   // 20261018 ZJH 门开着（缺省开：不经装配器的用法与原来一样）
    mutable QMutex                     m_mutex;    // 护缓冲与统计（onRecord 任意线程）
    QList<QByteArray>                  m_lstBuffer;              // 20261031 ZJH 待上送的记录，最旧的在前
    Stats                              m_stats;                  // 20261031 ZJH 累计计数，受 m_mutex 保护
};

}
