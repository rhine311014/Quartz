#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P1-6b（计划「P1-6 最小界面」第 3 条）：对位界面钩子（ui::AlignHooks）的组合根实现——
// 把对位窗口与运行画面的对位面板接到对位接线（AlignAssembler）、装配器（SolutionAssembler）、BV 导入（importBvAlign）与
// 状态桥（ui::AlignBridge）上。
//
// 为什么另起一类、不全写成 main.cpp 里的 lambda：钩子的停起顺序、导入之后的重装、引擎状态到界面行的映射都要能在测试进程里直接驱动
//（main.cpp 进不了测试目标）。main.cpp 只负责造它、给它「全量重装」这一条路（与设备窗口重建同一套 assembleOnly / assembleAndStart）、
// 把 makeHooks() 交给 AlignWindow 与运行画面。
//
// ======================= 八个钩子的做法（20261007 ZJH P2-3 评审 M1 加 fnReloadToolParams）=======================
// fnSolution   方案本身（界面只改 align 段并置脏）。
// fnStore      对位接线持有的运行数据（AlignAssembler::store；没装配好的工位给空指针，界面如实说「运行数据不能用」）。
// fnRebuild    只重装对位（结构改动不必停产线）：拆工位钩子同款收尾（暂停接收 → 关位置端口 → 共同截止内等在途指令把失败回给 PLC
//              → 停引擎 → 解绑 PLC 适配器）→ 按方案 align 段 AlignAssembler::build（结构没变的工位沿用原引擎）→ 品种数补齐
//             （ensureProductCount：改了品种数，引擎停着时界面也立刻看得到新品种）→ bRunAfter 且产线在跑才起引擎。
// fnImport     先问一声别处的草稿（BeforeImportFn，取消 = 不导入）→ importBvAlign（失败什么都不动，原样回报告）→ 立即存方案（SaveFn）
//              → 方案的工位 / 相机 / 通道 / align 段都换了，走全量重装（ReassembleFn）：原来产线在跑才起产线，**对位不在全量重装里起**——
//              产线起来之后原来对位在跑才由这里单独起，起不来只告警、产线照跑（评审 m2：带「不支持」标记导入时引擎必拒起，
//              不能让它把整条产线回滚停掉）。导入成功而重装失败不算导入失败（方案与数据已经换了），原因进 lstWarnings。
// fnStatus     每个 BV 工位一行：结构配置（装配好的那份；没装配好时解析方案里的 align 段，按文本相同缓存）+ 状态桥的主线程缓存
//              + 引擎是否在跑（原子量）+ 通道状态（原子量）。**一次也不调 AlignEngine::status()**——不碰引擎的状态锁，
//              界面每 500 ms / 1 s 取一次也不跟引擎线程抢（计划「fnStatus 要便宜」）。
// fnStartStop  停：AlignAssembler::stop（写一次挂起 2）。起：没有装配好的对位工位、或产线没在跑都拒绝并说明——
//              对位引擎随产线起停（位置工位与 PLC 通道是产线的一部分），这里不替人把产线拉起来。
// fnRunning    AlignAssembler::isRunning。
// fnReloadToolParams  20261007 ZJH P2-3 评审 M1：按工位名找装配好的引擎、调 AlignEngine::reloadToolParams（只置旗，不阻塞）；没有这个工位的引擎什么都不做。
// 审计不在这里记：界面模型（AlignPageModel）已经记了，组合根不重复。
// =============================================================
// 线程：钩子与 attachStatusListener 只在界面线程（主线程）上调；状态监听在引擎线程上只调 AlignBridge::postStatus（值拷贝 + 投递）。
// 生命周期：AlignBridge 必须比挂着监听的引擎活得久（main.cpp 里声明在 AlignAssembler 之前：逆序析构时对位接线先停引擎、最后一次报状态时桥还在）；
// 本对象必须比拿着钩子的窗口活得久（main.cpp 里声明在方案之后、运行画面与对位窗口之前）。
// ============================================================================
#include "AlignConfig.h"   // align::AlignConfig：没装配好时解析方案 align 段的缓存
#include "AlignEngineTypes.h"   // 20261007 ZJH P2-5b align::AlignVirtualTeachRequest / AlignVirtualTeachState（示教两份 POD 的互换）
#include "AlignHooks.h"    // ui::AlignHooks、ui::AlignStationStatus、ui::AlignImportOutcome
#include "AlignImport.h"   // AlignImportOptions、importBvAlign

#include <QJsonObject>     // 方案 align 段的缓存键
#include <QString>         // 名字与报错
#include <QVector>         // 状态表
#include <functional>      // 全量重装回调

namespace quartz::vision {
class Solution;       // 20261006 ZJH 前置声明：钩子改它的 align 段、导入换它的几段
class ToolRegistry;   // 20261006 ZJH 前置声明：导入时造节点做重训校验
}
namespace quartz::ui {
class AlignBridge;        // 20261006 ZJH 前置声明：状态桥（07 适配层）
struct AlignBridgeEntry;  // 20261006 ZJH 前置声明：桥缓存里的一项（状态行映射的输入）
}
namespace quartz::comm {
class ICommChannel;       // 20261006 ZJH 前置声明：PLC 通道（状态行映射只读它的状态）
}
namespace quartz::align {
class AlignDataStore;   // 20261006 ZJH 前置声明：运行数据（fnStore 的返回）
}

namespace quartz::app {

class AlignAssembler;      // 20261006 ZJH 前置声明：对位接线
class SolutionAssembler;   // 20261006 ZJH 前置声明：装配器（产线在不在跑、通道状态）

class AlignWiring {
public:
    // 20261006 ZJH 全量重装：停链路 → 停装配器 → 按方案装配；bRunLine 才起产线（链路 → 工位），bRunAlign 才起对位引擎（只在产线起来之后；
    // 起不来整条回滚，同 assembleAndStart）。失败返回假并写原因。组合根给 main.cpp 里与设备窗口重建同一套的 assembleOnly / assembleAndStart；用例给自己的。
    // 评审 m2：importDir 一律传 bRunAlign = 假、自己在产线起来之后起对位（起不来只告警）
    using ReassembleFn = std::function<bool(bool bRunLine, bool bRunAlign, QString* pErr)>;

    // 20261006 ZJH 全部按引用借用（组合根的栈对象，见文件头生命周期）
    AlignWiring(vision::Solution& solution, const vision::ToolRegistry& registry, SolutionAssembler& assembler,
                AlignAssembler& alignAsm, ui::AlignBridge& bridge);
    AlignWiring(const AlignWiring&) = delete;              // 20261006 ZJH 不可拷贝：钩子捕获的是 this
    AlignWiring& operator=(const AlignWiring&) = delete;   // 20261006 ZJH 不可赋值

    void setReassembleFn(ReassembleFn fn) { m_fnReassemble = std::move(fn); }   // 20261006 ZJH 导入后的全量重装（不给 = 导入后只提示重启生效）
    // 20261006 ZJH 导入成功、重装之后调（不论重装成败：方案的工位已经整批换过）。组合根用它让运行画面按方案重铺工位网格与左栏，
    // 并照换型那一套作废别处的旧快照（节点设置窗口、图集批次、试跑真发…，评审 M3）。bRebuilt = 按新方案全量重装成功了没有
    //（真 = 运行已按当前方案装过，组合根据此让编辑器作废它欠着的那次重装，评审 m9）
    void setAfterImportFn(std::function<void(bool bRebuilt)> fn) { m_fnAfterImport = std::move(fn); }
    // 20261006 ZJH 评审 m8：导入成功、**重装之前**立即存方案（组合根给与关窗存盘同一口径的 saveSolutionFile / solutionSavePath）。
    // 运行数据与资产此刻已在盘上，方案文件跟着落盘，装配或之后哪一步崩了，重启读到的方案与运行数据也是同一份。失败只告警（关窗时脏则存兜底）
    void setSaveFn(std::function<bool(QString* pErr)> fn) { m_fnSave = std::move(fn); }
    // 20261006 ZJH 评审 m9：导入之前给别处的草稿一个了断（组合根接编辑器的 settleDraftBeforeRecipeSwitch：应用 / 丢弃 / 取消）。
    // 返回假 = 不导入（*pWhy 写原因），方案、运行数据、资产一个字不动。不给 = 直接导入
    void setBeforeImportFn(std::function<bool(QString* pWhy)> fn) { m_fnBeforeImport = std::move(fn); }
    // 20261006 ZJH 导入的基础选项（数据根、相机映射；bAllowUnsupported 每次由界面给）。生产留缺省；用例与 Debug 夹具填相机映射
    void setImportOptions(const AlignImportOptions& opt) { m_importBase = opt; }
    const AlignImportOptions& importOptions() const { return m_importBase; }   // 20261006 ZJH 当前的基础选项
    // 20261006 ZJH 把状态桥挂到对位接线的状态监听上（现有与之后新建的引擎都挂；引擎线程上只调 bridge.postStatus）
    void attachStatusListener();
    // 20261006 ZJH 一整套钩子（捕获 this：本对象必须比拿着钩子的窗口活得久）
    ui::AlignHooks makeHooks();

    // ---- 钩子本体（界面线程；用例直接调）----
    vision::Solution* solution() { return &m_solution; }                 // 20261006 ZJH fnSolution
    align::AlignDataStore* store(const QString& strWorkstation);         // 20261006 ZJH fnStore（没有给空指针）
    bool rebuild(bool bRunAfter, QString* pErr);                         // 20261006 ZJH fnRebuild（见文件头）
    bool importDir(const QString& strDir, const ui::AlignImportChoice& choice, ui::AlignImportOutcome* pOut);   // 20261006 ZJH fnImport（见文件头；20261007 ZJH P2-5b 选项结构）
    QVector<ui::AlignStationStatus> status() const;                      // 20261006 ZJH fnStatus（见文件头：不碰引擎的状态锁）
    // 20261006 ZJH 状态表的一行（纯函数，用例直接驱动）：ws 结构配置；pEntry 状态桥的主线程缓存（可空 = 引擎从没报过）；
    // bAssembled 对位接线里有这个工位；bRunning 引擎在跑；pChannel 这一代通道池里它的 PLC 通道（可空 = 不在当前装配里）
    static ui::AlignStationStatus stationStatusOf(const align::AlignWorkstationConfig& ws, const ui::AlignBridgeEntry* pEntry,
                                                  bool bAssembled, bool bRunning, const comm::ICommChannel* pChannel);
    bool startStop(bool bStart, QString* pErr);                          // 20261006 ZJH fnStartStop
    bool running() const;                                                // 20261006 ZJH fnRunning
    void reloadToolParams(const QString& strWorkstation);                // 20261007 ZJH P2-3 评审 M1 fnReloadToolParams（见文件头）
    // 20261007 ZJH P2-5a 评审 m9：这个 BV 工位的对位引擎此刻在执行一条指令（在跑且 inCommand；任意线程读原子量）。没装配 / 没在跑 = 假
    bool engineBusy(const QString& strWorkstation) const;
    // 20261007 ZJH P2-5b fnVirtualTeach：投一步虚拟对象示教给这个工位的引擎（AlignEngine::postVirtualTeach；不阻塞）。没装配 / 没在跑 / 排队满返回假并写原因
    // 20261007 ZJH P2-5b 评审 m3：*pnRequestId（可空）交回引擎分配的请求号
    bool virtualTeach(const QString& strWorkstation, const ui::AlignTeachRequest& req, quint64* pnRequestId, QString* pErr);
    // 20261007 ZJH P2-5b fnVirtualTeachState：引擎状态快照里的示教状态（取一次快照，碰引擎的状态锁：只在示教页等结果时调）。没装配返回假
    bool virtualTeachState(const QString& strWorkstation, ui::AlignTeachState* pOut) const;
    // 20261007 ZJH P2-5b 两份 POD 的互换（纯函数，用例直接核）
    static align::AlignVirtualTeachRequest toEngineTeach(const ui::AlignTeachRequest& req);
    static ui::AlignTeachState fromEngineTeach(const align::AlignVirtualTeachState& st);

private:
    // 20261006 ZJH 状态表按哪份结构配置列工位：装配好的那份；没装配好时解析方案的 align 段（文本没变不重新解析）；都没有返回空指针
    const align::AlignConfig* statusConfig() const;
    // 20261006 ZJH 装配好的每个工位的品种数补齐到结构配置要求的个数（只补不删，S-CFG-08）；失败写原因（点名工位）
    bool ensureProductCounts(QString* pErr);

    vision::Solution& m_solution;              // 20261006 ZJH 方案（借用）
    const vision::ToolRegistry& m_registry;    // 20261006 ZJH 注册表（借用，导入时用）
    SolutionAssembler& m_assembler;            // 20261006 ZJH 装配器（借用）
    AlignAssembler& m_alignAsm;                // 20261006 ZJH 对位接线（借用）
    ui::AlignBridge& m_bridge;                 // 20261006 ZJH 状态桥（借用）
    ReassembleFn m_fnReassemble;               // 20261006 ZJH 全量重装
    std::function<void(bool)> m_fnAfterImport;  // 20261006 ZJH 导入成功之后的通知（参数 = 全量重装成功没有）
    std::function<bool(QString*)> m_fnSave;    // 20261006 ZJH 评审 m8：导入成功后立即存方案
    std::function<bool(QString*)> m_fnBeforeImport;   // 20261006 ZJH 评审 m9：导入前的草稿了断（假 = 不导入）
    AlignImportOptions m_importBase;           // 20261006 ZJH 导入的基础选项
    mutable QJsonObject m_joCfgCache;          // 20261006 ZJH 状态表缓存：上次解析的方案 align 段原文
    mutable align::AlignConfig m_cfgCache;     // 20261006 ZJH 状态表缓存：解析结果
    mutable bool m_bCfgCacheValid = false;     // 20261006 ZJH 缓存里有没有东西
    mutable bool m_bCfgCacheOk = false;        // 20261006 ZJH 上次解析成功没有（失败时状态表为空）
};

}  // namespace quartz::app
