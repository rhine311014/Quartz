#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P1-4（D 阶段，计划「P1-4 组合根」）：对位的接线——把方案的 align 段变成一组活着的对位引擎，
// 接到本机已经装好的位置工位与 PLC 通道上（照 LinkAssembler：另起一个类，不塞进 SolutionAssembler）。
//
// ======================= 五条决定 =======================
// ① 方案没有 align 段（出货方案都没有）时什么都不建，build 直接成功：单机检测路径一行对位代码都不跑。
// ② 每个 BV 工位一套：PLC 字读写适配器（BvChannelWordIo，包方案 comm 段里的一条 04 通道）+ 运行数据（AlignDataStore，
//    <recipes>/align/<工位>/）+ 引擎（AlignEngine，自己一条线程）。全部引擎共用一个位置端口（AssemblerPositionPort）。
// ③ 引用对不上在 build 当场失败并点名（工位 / 节点 / 通道不在、位置工位不是本机软触发工位、运行数据读坏）——
//    「PLC 发了指令、对位那边什么都没发生」是现场最难查的一类故障。
//    20261006 ZJH 评审补：位置工位的相机又喂给非位置工位（F5）、品种要做 2v2 方式 7/8 重构而定位节点不出 aux0 / aux1（F1）同样当场点名失败；
//    20261006 ZJH P2-2b：尺寸复核由引擎执行（S-IN-04），原来「P1 不执行、装配期点名告警」（F5）撤掉。
//    20261007 ZJH P2 收口 M3 / M4：按运行数据核的两件（辅助点、取图变换一致）不通过时**只拒该 BV 工位**（不建它的引擎、点名进告警），别的工位照常；
//    BV 粗定位节点的辅助点不足只告警（运行期该位置回失败 3003）。
// ④ 拆工位钩子（SolutionAssembler::setBeforeTeardownHook，build 时挂上）盖住全部重装路径（应用拓扑、编辑器重装、换型、标定重装、
//    设备窗口重建、从机收推送、退出）：暂停接收新指令 → 关位置端口（在途拍照立刻回失败）→ 在**一个共同截止**内等全部引擎把手上这条指令的
//    「失败」回给 PLC（最多 nTeardownSettleMs，与引擎个数无关）→ 停引擎（线程收尾写一次「挂起」状态）→ 解绑 PLC 适配器。
//    钩子在 stopAll 最前面调，所以**引擎一定先于 PLC 通道停**，停机状态写得出去。
//    20261006 ZJH 评审 F2：每次装配都记下装配器的代次；启动前代次对不上（重装时装配器换了一代、对位接线没跟着重建）就拒绝启动，不碰悬空的通道。
// ⑤ 结构配置没变的工位跨重装复用同一套对象（引擎、协议层、运行数据），只把字读写适配器重新绑到新建的通道上——
//    编辑器在产线运行中停手 1.5 s 就会自动重装，每次都重建引擎会丢掉 FCHK 握手状态与粘滞补偿号（BV 只有挂起 / 恢复，没有重建）。
// =======================================================
// 启停跟运行控制走（组合根负责）：产线启动 = assembler.startAll 之后 start()；产线停止 = stop() 之后 assembler.stopAll；
// 退出 = stop(true)（写「软件退出」3，S-HSK-08）。build / start / stop / beforeTeardown 只在控制线程（主线程）上调，彼此串行。
// ============================================================================
#include "AlignConfig.h"             // align::AlignConfig：方案 align 段
#include "AlignDataStore.h"          // align::AlignDataStore：运行数据
#include "AlignEngine.h"             // align::AlignEngine：引擎
#include "AssemblerPositionPort.h"   // 位置端口（生产实现）
#include "CommErrorKind.h"           // comm::CommErrorKind：04 的失败分类（组合根两边都看得见）
#include "IBvWordIo.h"               // align::IBvWordIo：引擎访问 PLC 的接口
#include <QHash>                     // 20261007 ZJH P2 收口 M3：逐工位的拒绝原因与告警
#include <QSet>                      // 位置工位名集合
#include <QString>                   // 名字与报错
#include <QStringList>               // 告警
#include <atomic>                    // 适配器的通道指针
#include <functional>                // 20261007 ZJH P2-5b 手动选点端口来源与事件监听
#include <memory>                    // unique_ptr
#include <vector>                    // 工位槽

namespace quartz::comm {
class ICommChannel;   // 20261006 ZJH 前置声明：适配器只存指针
}
namespace quartz::vision {
class Solution;   // 20261006 ZJH 前置声明：build 只读它
}

namespace quartz::app {

class SolutionAssembler;   // 20261006 ZJH 前置声明：build 借用它

// ----------------------------------------------------------------------------
// 20261006 ZJH IBvWordIo 的生产适配器：BV 语义层（模块 01，不许包含 04 的头）→ 方案 comm 段里的一条 04 通道。
// 失败分类逐值映射（CommErrorKind ↔ BvIoError，上层只按分类处置、绝不解析文案）；读写字数超过通道单帧上限时不发、记 Encode；
// 心跳的 ReOpenComm 转给通道（只投递不等）。通道对象每次装配都会换：引擎停着时由 AlignAssembler::build 重新绑定。
// 线程：读写只在对位引擎线程上调（通道本身线程安全，几个工位共用一条通道也行）；bind 只在控制线程、引擎停着时调。
// ----------------------------------------------------------------------------
class BvChannelWordIo final : public align::IBvWordIo {
public:
    explicit BvChannelWordIo(const QString& strChannel) : m_strChannel(strChannel) {}   // 20261006 ZJH 记下通道名（报错点名用）
    // 20261006 ZJH 绑到这一次装配建出来的通道（空指针 = 解绑：之后每一笔都按链路不通失败）
    void bind(comm::ICommChannel* pChannel) { m_pChannel.store(pChannel); }
    comm::ICommChannel* channel() const { return m_pChannel.load(); }   // 20261006 ZJH 当前绑的通道
    const QString& channelName() const { return m_strChannel; }         // 20261006 ZJH 通道名
    int maxWords() const;                                                // 20261006 ZJH 通道单帧字数上限（没绑为 0）

    // ---- align::IBvWordIo ----
    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, align::BvIoError* pError, QString* pMsg) override;
    bool writeWords(int nAddr, const QVector<quint16>& vecWords, align::BvIoError* pError, QString* pMsg) override;  // 20261031 ZJH 把一串字写到 PLC 起始地址，失败按分类回报
    bool readWordsOpenLinkOnReject(int nAddr, int nCount, QVector<quint16>* pOut, align::BvIoError* pError, QString* pMsg) override;  // 20261031 ZJH 读字，PLC 拒绝时让通道按协议补发开链路，本笔仍算失败
    void reopenIfFaulted() override;  // 20261031 ZJH 心跳发现上一笔超时后一直没恢复时，让通道重开（只投递不等）

    static align::BvIoError toBvError(comm::CommErrorKind eKind);   // 20261006 ZJH 04 的失败分类 → 01 的失败分类（逐值同名）

private:
    // 20261006 ZJH 发之前的检查：没绑通道 → LinkDown；字数不在 [1, 上限] → Encode（不发）。通过返回通道指针，不通过返回空并写分类与原文
    comm::ICommChannel* precheck(int nCount, align::BvIoError* pError, QString* pMsg) const;

    QString m_strChannel;                                  // 20261006 ZJH 通道名
    std::atomic<comm::ICommChannel*> m_pChannel{nullptr};  // 20261006 ZJH 借用的通道（归 SolutionAssembler 的通道池）
};

// ----------------------------------------------------------------------------
// 20261006 ZJH 对位接线
// ----------------------------------------------------------------------------
class AlignAssembler {
public:
    AlignAssembler();    // 20261031 ZJH 构造：此时什么都不建，build 时才建引擎
    ~AlignAssembler();   // 20261006 ZJH 停引擎、关端口、摘掉挂在装配器上的钩子——所以**必须先于装配器析构**（声明在装配器之后）
    AlignAssembler(const AlignAssembler&) = delete;              // 20261006 ZJH 不可拷贝：持线程
    AlignAssembler& operator=(const AlignAssembler&) = delete;   // 20261006 ZJH 不可赋值

    // ---- 装配之前的设定（控制线程；build 时生效）----
    void setDataRoot(const QString& strRecipesDir) { m_strDataRoot = strRecipesDir; }   // 20261006 ZJH 运行数据根（缺省 Paths::recipes()；用例给临时目录）
    void setEngineOptions(const align::AlignEngineOptions& opts) { m_engineOpts = opts; }   // 20261006 ZJH 引擎选项（缺省 = BV 口径；用例调短节拍）
    void setPortOptions(const AlignPortOptions& opts) { m_port.setOptions(opts); }      // 20261006 ZJH 位置端口选项（输出键名等）
    void setTeardownSettleMs(int nMs) { m_nTeardownSettleMs = nMs < 0 ? 0 : nMs; }      // 20261006 ZJH 重装前等在途指令回复的上限（缺省 2000 ms）
    // 20261006 ZJH 状态监听：挂到现有与之后新建的每个引擎上（引擎线程上调，不得阻塞；P1-6 的 AlignBridge 投回主线程）
    void setStatusListener(align::AlignEngineStatusListener fn);
    // 20261007 ZJH P2-5b 手动选点端口的来源（S-HSK-12、QU-10）：按 BV 工位名给一个端口（组合根的 ManualPickBroker::portFor；端口由它持有、长于引擎）。
    // 每次 build 给全部引擎重设（引擎此时都停着）；不给 = 不接（开着手动选点时按「界面没接上」失败）
    using ManualPickPortFn = std::function<align::IManualPickPort*(const QString& strWorkstation)>;
    void setManualPickPortProvider(ManualPickPortFn fn);  // 20261031 ZJH 设手动选点端口来源，下次 build 时给全部引擎重设
    // 20261007 ZJH P2-5b FCPI 切显示工位的监听（S-CMD-17 / UI-14）：参数 = BV 工位名、P1 原值。挂到现有与之后新建的每个引擎上（引擎线程上调，不得阻塞）
    using DisplaySwitchFn = std::function<void(const QString& strWorkstation, int nIndex)>;
    void setDisplaySwitchListener(DisplaySwitchFn fn);    // 20261031 ZJH 设切显示工位的监听，现有与新建的引擎都挂上
    // 20261007 ZJH P2-5b FPEP / FPCP 品种动作的监听：参数 = BV 工位名、事件。挂法同上（引擎线程上调，不得阻塞）
    using ProductOpFn = std::function<void(const QString& strWorkstation, const align::AlignProductOpEvent& ev)>;
    void setProductOpListener(ProductOpFn fn);            // 20261031 ZJH 设品种动作的监听，现有与新建的引擎都挂上

    // 20261006 ZJH 按方案的 align 段装配。装配器必须**已经 build 过**（位置工位与 PLC 通道要从它那里取）。
    // 第一次调时把拆工位钩子挂到装配器上。失败时内部回到「什么都没建」，与 SolutionAssembler / LinkAssembler 的回滚同款
    bool build(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr);
    // 20261006 ZJH 起全部引擎（assembler.startAll 之后调）：先开位置端口。任一起不来就把已起的停掉、返回假（原因点名工位）
    bool start(QString* pErr);
    // 20261006 ZJH 停全部引擎（assembler.stopAll 之前调）：bExit = 真写「软件退出」3，否则「挂起」2（S-HSK-08，选项开时）。停机中不回复 PLC。
    // 20261006 ZJH 评审 F1 / F7：先对全部引擎置停止标志、端口立「正在关」旗（端口里的等锁、等门片间看到就收场），再逐个收线程、最后关门——
    // 引擎同时收尾，总耗时 ≈ 最慢的一个；不会因为端口还开着而在等相机控制锁里耗过强杀时限
    void stop(bool bExit = false);
    // 20261006 ZJH 拆工位钩子的本体（SolutionAssembler::stopAll / build 开头调）：暂停接收 → 关端口 → 共同截止内等在途指令回完失败 → 停引擎
    //（见文件头 ④）；最后把 PLC 适配器从即将被析构的通道上解绑
    void beforeTeardown();
    // 20261006 ZJH 评审 F2：作废这一次装配（控制线程）：停并拆掉全部引擎、关端口，回到「什么都没建」。组合根在对位接线之后的检查失败时调
    //（例：位置工位又被主从件号源驱动）——不留一个已经装好、门开着的对位，免得下一次「启动」绕过那条拒绝
    void discard();

    // ---- 查询（控制线程）----
    bool isActive() const { return !m_vecSlots.empty(); }   // 20261006 ZJH 方案里有对位工位
    bool isRunning() const;                                  // 20261006 ZJH 有引擎在跑
    bool usesStation(const QString& strStation) const { return m_setStations.contains(strStation); }   // 20261006 ZJH 这个工位是对位位置工位（无头循环别替它软触发）
    QStringList positionStations() const { return QStringList(m_setStations.cbegin(), m_setStations.cend()); }   // 20261006 ZJH 全部位置工位（组合根查「别人也在驱动它」）
    QStringList workstationNames() const;                    // 20261006 ZJH BV 工位名
    align::AlignEngine* engine(const QString& strWorkstation);       // 20261006 ZJH 按名找引擎（没有返回空；重装后要重新取）
    align::AlignDataStore* store(const QString& strWorkstation);     // 20261006 ZJH 按名找运行数据
    AssemblerPositionPort& port() { return m_port; }         // 20261006 ZJH 位置端口（用例与诊断）
    const align::AlignConfig& config() const { return m_cfg; }   // 20261006 ZJH 最近一次装配的 align 段
    const QStringList& warnings() const { return m_lstWarnings; }   // 20261006 ZJH 装配告警（寄存器区重叠 QZ-14、导入恢复；20261007 ZJH 加辅助点不足、被拒的工位）
    // 20261007 ZJH P2 收口 M3：这个 BV 工位在最近一次装配里被拒的原因（配置错误：不出辅助点的别的节点类型、取图变换不一致…；空 = 没被拒）
    QString rejectionOf(const QString& strWorkstation) const;
    // 20261007 ZJH P2 收口 M3：这个 BV 工位最近一次装配的告警（BV 粗定位节点辅助点不足：该位置拍照会回失败 3003）
    QStringList warningsOf(const QString& strWorkstation) const;

    // 20261006 ZJH 设备窗口在线改了相机参数（setCameraFeature 成功之后调）：曝光 / 增益的「基准」跟着换（见 AssemblerPositionPort::noteBaselineFeature）
    void noteCameraFeature(const QString& strCamera, const QString& strKey, const QString& strValue);

private:
    // 20261006 ZJH 一个 BV 工位的一套对象。成员声明顺序即析构逆序：引擎最先析构（它借用适配器与运行数据）
    struct Slot {
        QString strName;                                   // 20261006 ZJH BV 工位名
        QString strKey;                                    // 20261006 ZJH 复用判据：结构配置 + 选项 + 数据根 + 通道上限的规范化文本
        std::unique_ptr<BvChannelWordIo> pIo;              // 20261006 ZJH PLC 字读写
        std::unique_ptr<align::AlignDataStore> pStore;     // 20261006 ZJH 运行数据
        std::unique_ptr<align::AlignEngine> pEngine;       // 20261006 ZJH 引擎
    };

    void clearAll();      // 20261006 ZJH 停并拆掉全部工位（回到「什么都没建」）
    // 20261007 ZJH P2-5b 给一个工位的引擎挂上状态监听、FCPI / 品种动作监听与手动选点端口（build 收尾与各 set* 共用）
    void wireEngine(Slot& slot) const;
    void detachHook();    // 20261006 ZJH 把挂在装配器上的钩子摘掉
    // 20261006 ZJH 评审 F7：停全部在跑的引擎——先全部置停止标志、再逐个收线程（总耗时 ≈ 最慢的一个，不逐个相加）
    void stopEngines(bool bExit);
    // 20261006 ZJH 评审 F5（R-019 补）：位置工位的相机不许再喂给非位置工位——那个工位会被无头循环 / 件号源另外软触发（不经控制锁、
    // 与引擎的 triggerCamera 并发调同一个插件句柄），触发出来的帧还会被引擎上膛的请求当成定位图收下。违反时写原因（点名两个工位与相机）
    bool checkSharedCameras(const QSet<QString>& setStations, SolutionAssembler& assembler, QString* pErr) const;
    // 20261006 ZJH 评审 F1：品种要做 2v2 方式 7/8 的重构（R-002）时，该侧的定位节点类型必须输出 aux0 与 aux1（按端口选项的键名）；
    // 不输出就点名失败（工位、品种、位置、节点、缺的键），不让生产环境静默拿 (0,0) 去重构。
    // 20261007 ZJH P2-4a：BV 粗定位节点另按「这个品种在这个位置的模板实际能出哪些辅助点」逐品种核
    //（tools::bv::auxCapabilityOfNodeParams；品种模板里没有这个品种 = 不知道、不拦）；101 仍只有 aux0（D-058）。
    // 20261007 ZJH P2-4a 评审 M1（R-110 订正）：交集只算引擎可能试到的模板——模板 0（导入补的占位除外）+ 该侧品种开了候补且有效的候补
    //（align::alignCandidateTryMask）；评审 m4：BV 粗定位节点同样先核端口键名（aux x / y 键、auxMask 键），配错装配期点名
    // 20261007 ZJH P2 收口 M3（D-058 订正）：BV 粗定位节点的能力不足不再拒——写进 *pWarnings（点名工位 / 品种 / 位置 / 节点 / 缺的键：该位置拍照会回失败 3003），
    // 装配照常（运行期 auxMask 兜底，R-111）；别的节点类型不出、端口键名配错仍返回假，由 build 只拒这个 BV 工位
    bool checkAuxOutputs(const align::AlignWorkstationConfig& ws, const align::AlignDataStore& store, SolutionAssembler& assembler, QString* pErr,
                         QStringList* pWarnings) const;
    // 20261007 ZJH P2 收口 M4：取图变换是位置级的——同一位置映射的 BV 粗定位节点（目标 / 对象 / 标定 / 虚拟对象）的八个变换键规范化后必须一样，
    // 不一样返回假并点名（位置、工位、节点、键与两边的值），由 build 只拒这个 BV 工位
    bool checkTransferConsistency(const align::AlignWorkstationConfig& ws, SolutionAssembler& assembler, QString* pErr) const;
    // 20261006 ZJH 一个工位的引擎选项：组合根的缺省 + 工位 extra.engineOptions 的覆盖（D-011 规则、X-23 开关、QZ-23 丢帧）；值不对返回假并点名
    bool engineOptionsFor(const align::AlignWorkstationConfig& ws, align::AlignEngineOptions* pOut, QString* pErr) const;
    // 20261006 ZJH 复用判据：两次装配这几样逐字相同才复用同一套对象
    QString slotKey(const align::AlignSystemConfig& sys, const align::AlignWorkstationConfig& ws, const align::AlignEngineOptions& opts) const;

    QString m_strDataRoot;                          // 20261006 ZJH 运行数据根（空 = Paths::recipes()）
    align::AlignEngineOptions m_engineOpts;         // 20261006 ZJH 引擎选项缺省
    int m_nTeardownSettleMs = 2000;                 // 20261006 ZJH 重装前等在途指令回复的上限
    align::AlignEngineStatusListener m_fnListener;  // 20261006 ZJH 状态监听
    ManualPickPortFn m_fnPickPort;                  // 20261007 ZJH P2-5b 手动选点端口的来源
    DisplaySwitchFn m_fnDisplaySwitch;              // 20261007 ZJH P2-5b FCPI 监听
    ProductOpFn m_fnProductOp;                      // 20261007 ZJH P2-5b 品种动作监听
    SolutionAssembler* m_pAssembler = nullptr;      // 20261006 ZJH 挂了钩子的装配器（借用）
    quint64 m_nBuiltGeneration = 0;                 // 20261006 ZJH 评审 F2：最近一次成功 build 时装配器的代次（start 前核对）
    AssemblerPositionPort m_port;                   // 20261006 ZJH 位置端口：**声明在 m_vecSlots 之前**——引擎借用它，逆序析构时引擎先死
    std::vector<std::unique_ptr<Slot>> m_vecSlots;  // 20261006 ZJH 每个 BV 工位一套
    align::AlignConfig m_cfg;                       // 20261006 ZJH 最近一次装配的 align 段
    QSet<QString> m_setStations;                    // 20261006 ZJH 被对位用作位置的工位名
    QStringList m_lstWarnings;                      // 20261006 ZJH 装配告警
    QHash<QString, QString> m_mapRejected;          // 20261007 ZJH P2 收口 M3：被拒的 BV 工位 → 原因
    QHash<QString, QStringList> m_mapWsWarnings;    // 20261007 ZJH P2 收口 M3：BV 工位 → 它的告警
};

}  // namespace quartz::app
