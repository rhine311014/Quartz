#pragma once
#include "Flow.h"
#include "ITool.h"
#include "LogThrottle.h"
#include "NodeRefs.h"     // 20260928 ZJH ⑤b：FlowInstance::refTargets 的元素类型 NodeRefHit
#include "RunContext.h"
#include "SkipReason.h"   // 20260927 ZJH ④：NodeReport 带跳过原因
#include "ToolRegistry.h"
#include <QHash>   // 20260927 ZJH ④：FlowInstance::refs
#include <QSet>    // 20261011 ZJH Q2d：FlowInstance::elsePreds / elseGates
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>   // 20260927 ZJH ③：run 的节点开始回调
#include <map>
#include <memory>

namespace quartz::vision {

// 20260903 ZJH 一次运行的报告（spec §5.4）：bOk 只是「全部节点 Ok」的汇总，不是产品判定（判定归判定算子，§2 原则 3）；
// bAborted 与 bOk 分开：被停止不是失败
struct NodeReport {
    QString         strName;  // 20261031 ZJH 节点名
    abi::ToolStatus status = abi::ToolStatus::Ok;  // 20261031 ZJH 这一轮的状态码，缺省 Ok
    qint64          nUs = 0;                       // 20261031 ZJH 这个节点耗时（微秒）
    QString         strErr;                        // 20261031 ZJH 出错说明，Ok 时为空
    // 20260927 ZJH ④：status 为 Skipped 时是哪一种跳过（其余状态恒为 None）。**尾部追加**，既有字段顺序不动
    SkipReason      skipReason = SkipReason::None;
    // 20260928 ZJH ⑤b P3a：逐个检测的个数——区内节点 = 这一件逐个跑了几个；源 = 这一件找到几个；-1 = 不是逐个的。
    // 画布卡片「6 个 · 72.0 ms」、源徽标「逐个 ×6」用。**尾部追加**（宿主内部结构，不跨 DLL）
    int             nInstances = -1;
    // 20260928 ZJH ⑤b P5a（R9）：逐个检测的源这一件是固定穴位模式（出了 cavityFilled）——源与区内节点置真，界面「第几个」写成「k 号穴」。**尾部追加**
    bool            bCavity = false;
};
// 20261031 ZJH 整条流程一轮的报告：汇总标志、总耗时与逐节点报告
struct RunReport {
    bool                bOk = false;  // 20261031 ZJH 全部节点都 Ok 才为真（不是产品判定）
    bool                bAborted = false;  // 20261031 ZJH 本轮被停止标志打断
    qint64              nTotalUs = 0;      // 20261031 ZJH 整轮耗时（微秒）
    QVector<NodeReport> nodes;             // 20261031 ZJH 逐节点报告，按执行顺序
    // 20260928 ZJH ⑤b P4（R14）：这一轮真的只跑了区内第几个（0 起）；-1 = 没有（整条跑、单跑全部个、请求的个数越界退回全跑）。
    // 界面据此写「（只跑了 #3）」——照请求说话会在退回全跑时说假话。**尾部追加**（宿主内部结构，不跨 DLL）
    int                 nOnlyInstance = -1;
    // 20260928 ZJH ⑤b P6（R11）：试跑要求时（InstanceRunOpts::bRecordInputBases）记下每个真跑了的节点看到的输入基准（位姿六元组，
    // abi::homToTuple）。穴位示教按 inv(它) 把当前图上找到的位置反投影回参考系；逐个跑的个不记（源不在区里）。产线不记。**尾部追加**
    QHash<QString, QVariantList> inputBases;
};

// 20260928 ZJH ⑤b P4（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R14）：试跑的逐个选项。
// 产线（StationRunner / 无头）不传，行为逐字不变
struct InstanceRunOpts {
    // 单跑的目标在逐个检测区里时只跑第几个（0 起）：节点设置窗口「看 #3」时的改参自动单跑，调一个参数不必等 N 个都跑完。
    // 其余个记跳过（沿用上次）、不拷表不调节点体；-1 = 全部；越界（源这一轮个数变少）退回全部（Ruling ⑤b-af）；整条跑 / 运行到此不看它
    int nOnly = -1;
    // 区内每一个跑完（隔离表还在）回调一次：第几个（0 起）、这一个的隔离表、这一个跑了的区内节点。
    // 逐个的图（区内几何校正的输出等）不写回主表，试跑执行器靠它收下来给界面看（R14）；回调里不许改表
    std::function<void(int nInst, const abi::ResultTable& ti, const QStringList& lstRan)> fnInstanceDone;
    // 20260928 ZJH ⑤b P6（R11）：记下各节点看到的输入基准（RunReport::inputBases），穴位示教要用；产线不开
    bool bRecordInputBases = false;
};

// 20260903 ZJH 实例化后的流程：算子有状态（模板、缓存），一个工位线程独占一份；flow 是实例化时的参数快照
// 20260903 ZJH 终审 M5：`flow` 只是实例化那一刻的快照。改它**不会**同步 `order`/`tools`/`preds`——
// 加节点、删节点、改连线之后必须重新 instantiate，否则 run() 按老的 order 走、在 tools/preds 里查不到新名字
// （查不到会抛 std::out_of_range，被 run() 自己接住转成 Failed）。热更新参数走 applyParams，那条路才会同步快照
struct FlowInstance {
    Flow                                              flow;    // 20261031 ZJH 实例化那一刻的流程快照（参数热更新会同步）
    QStringList                                       order;   // 拓扑序
    std::map<QString, std::unique_ptr<abi::ITool>>    tools;   // 20260903 ZJH std::map：QHash 要求值可拷贝，unique_ptr 不行
    std::map<QString, QStringList>                    preds;   // 每节点的前驱（按连线顺序）
    LogThrottle throttle;   // 20260903 ZJH 非 Ok 节点日志节流，每实例一份（工位线程独占）
    // 20260927 ZJH ④ 条件跳过：每个节点的参数此刻引用了哪些节点（NodeRefs::referencedNodes：有效值 + 只算用着的槽）。
    // 汇合检查用它：走了的节点读了不适用节点的数据就报配置错。instantiate 与 applyParams **两处都重算**——只在建实例时算，
    // 热改参数（把汇合节点的输入图改回图像源、切位置修正的来源模式）之后会拿旧引用误报或漏报（三路评审的 BLOCKER）
    QHash<QString, QStringList> refs;
    // 20260928 ZJH ⑤b 逐个检测：每个节点的参数此刻引用了哪些「节点[.字段]」（NodeRefs::referencedTargets，带槽位与字段）。
    // 逐个检测区要分「读的是源的逐个字段还是节点级字段」「读的是不是图」；与 refs 同一口径、同两处重算（instantiate / applyParams）
    QHash<QString, QVector<NodeRefHit>> refTargets;
    // 20260928 ZJH ④ 终审复查 R1（Ruling ④-p）：输出节点（PLC 写 / 发送结果）的**严格支配点**（每条从起点来的路都经过的节点，不含自己）。
    // 它们前驱全不适用时（落空、J3、条件源失败：各支全关），只要没有哪个支配它的节点不适用 / 是关着的门，就照跑——
    // 那是汇合在所有分支之后的输出，本件的 NG 要经它送出去，不能让 PLC 握手丢；被某个关着的门支配 = 分支里的输出，照旧不适用。
    // 支配只看连线，连线不热改，instantiate 算一次即可（applyParams 不用重算）
    QHash<QString, QStringList> outputDominators;
    // 20261011 ZJH Q2d：经「默认支」连来的前驱——节点 → 门名集合。取活判据按边分（FlowRun::edgeLive）：默认支在门放行时不活，
    // 普通边在门关着时不活。连线不热改，instantiate 算一次（与 preds 同一份快照）
    QHash<QString, QSet<QString>> elsePreds;
    QSet<QString>                 elseGates;   // 20261011 ZJH Q2d：连出过默认支的门（同源条件组里有它就不判落空）
};

// 20260903 ZJH 全静态无成员，可重入（spec §5.4）。v1 串行；节点间查停止标志与截止时间
class FlowEngine {
public:
    // 20260903 ZJH validate → 拓扑序 → 逐节点 create、按 ParamSpec 校验参数、applyParams；任一失败返回 false 并说明节点
    // 20260908 ZJH U1-d Task2：registry 改 const ToolRegistry&——ToolRegistry::create/paramSpecs/has 全是 const，
    // Flow::validate 收的也是 const ToolRegistry*，本函数体内从没写过 registry，非 const 只是历史遗留（裁定见
    // U1-d 设计 §4.2 注 3：实现只读就该改 const，裁定权在实施者）。LocalFlowRunner 的工作对象只存了 const 引用，
    // 不改这个签名它编不过；StationRunner/HeadlessRunner/既有测试传的都是非 const 左值引用，绑定到 const& 天然兼容，不用改调用点
    static bool instantiate(const Flow& flow, const ToolRegistry& registry, FlowInstance& out, QString* pErr);
    // 20260903 ZJH 停止标志置位：当前节点记 Aborted、后面不跑、bAborted=true；截止已过：该节点记 Timeout、继续记后面的；
    // 节点 Failed 不中断后续（判定算子要看见缺值）；算子抛出的异常（不该发生）转 Failed 并记文本
    // 20260908 ZJH U1-d 本地「运行到此」：strStopAfter 非空且命中 inst.order 里某个节点名——跑完该节点（含）后正常收尾，
    // 其后节点不执行也不进 rep.nodes；这不是中止，bAborted 不置位。名字不在 order 里（含缺省空串）时判断永远不成立，
    // 等价于跑完整条流程，调用方不必先查节点是否存在
    // 20260918 ZJH 用户 09-18「单个节点运行」：strOnly 非空且命中 inst.order 里某个节点名——**只跑这一个**，
    // 其余节点一律记 Skipped（不跑、不算失败）。上游的结果由调用方预先塞进 rc.pTable（LocalFlowRunner 留着
    // 上一轮那张表），所以这个节点读 imageFrom / nodeA 时拿到的仍是上一次的真结果。
    // 与 strStopAfter 的关系：两者都给时 strOnly 优先（"只跑这一个"本就比"跑到这里为止"更窄）；
    // 名字不在 order 里（含缺省空串）时判断永远不成立，等价于按 strStopAfter 的老行为，调用方不必先查节点是否存在
    // 20260927 ZJH ③（试跑通信替身）：fnNodeStart 非空时，每个**真跑**的节点在进算子之前回调一次（节点名）；
    // 停用 / 单跑时被跳过 / 截止已过 / 停止短路的节点不回调。本地试跑用它给每条通信调用标上节点名——算子调 ICommAccess
    // 时不带自己是谁。不属于插件 ABI（引擎内部接口），产线的调用方不传，行为不变
    // 20260927 ZJH ④ 条件跳过（设计 docs/superpowers/specs/2026-09-27-quartz-conditional-skip-design.md 修订 v2）：
    //   · 条件节点（typeName()=="Condition"）跑完读 <条件>.branch，不放行 / 出错 / 被停用 = 关门；有前驱、且每个前驱都不适用或是关着的门的节点
    //     **不适用**：记 Skipped（原因 Branch）、写 <节点>.skipped="branch"、转发图、继承基准，不算失败；
    //   · 条件的条件源本轮没跑成或被跳过：条件不跑、同样不适用（不出红行）；
    //   · 走了的节点读了不适用节点的数据（判定 / 条件 / PLC 写 / 发送结果除外）：不跑，报配置错；
    //   · 图转发、基准继承、跑时取基准一律取第一个没被判不适用的前驱；
    //   · J1 停用的判定写 ok=false；J3 最后一个判定处理完仍没有一个判定真跑、且此前没别的 NG → 在最后一个不适用的判定上写 ok=false；
    //     同源条件一组都按值没放行（落空）、源节点正常、此前没别的 NG、且没全勾「落空也算合格」→ 在最后求值的那个条件上写 ok=false；
    //   · 单跑不算分支，只从上一轮表里的 branch 标记播种；目标不适用就记「不适用」并收尾（不强制执行，R4）
    // 20260928 ZJH ⑤b 逐个检测（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R2–R7 / R14）：
    //   · 每轮开头按 inst.flow 现算逐个检测区（没有开「逐个检测」的匹配就不算）；执行顺序改走区收缩后的拓扑序（没有合法区时与 order 逐字相同）；
    //   · 源找到 N 个：区内节点对每一个各跑一遍——结果表用隔离的副本（先删掉区内节点的键、写上源的第 i 个视图），基准表里发出者是源的条目换成第 i 个的位姿；
    //     跑完按声明合并写回主表（标量成逐个列表、ok 单值 + oks……见 InstanceRun.h），每个区内节点只出一条合并的报告；
    //   · 源没跑成 / 一个都没找到：区内节点记跳过（没有可测），写 skipped={"noinstance", 源}；区不合法：不展开、源跑成了也记配置错；
    //   · 单跑的目标在区里：只重跑区内它的祖先 + 它；运行到此落在区里：每一个跑到它为止
    //   · 20260928 ZJH P4：instOpts 见 InstanceRunOpts（只跑第 k 个、每一个跑完的回调）；产线不传
    // 20261101 ZJH 基准缺口（用户 11-01「位置修正根本没法用」）：基准提供者（NodeRefs::producesBase）真跑了却没发 base（失败 / 配置错 / 没找到），
    //   这条基准链就标上「断在它这里」与它的原因，随基准沿首前驱接力；跟随基准的节点（followsBase）见到就不跑、记 Failed
    //  「上游「X」没出位置基准：X 的原因」。被挡下的提供者不另起缺口（下游点名根因）；停用的提供者只接力；链上没有提供者的照旧拿单位阵；
    //   逐个检测的某一个位姿有效时，源的缺口在这一个里换成它的位姿
    static RunReport run(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter = QString(),
                         const QString& strOnly = QString(), const std::function<void(const QString&)>& fnNodeStart = {},
                         const InstanceRunOpts& instOpts = InstanceRunOpts());
    // 20260903 ZJH 热更新入口：按该算子的 ParamSpec 校验修正后 applyParams，并把修正后的值写回 inst.flow 的快照；两轮之间调
    static bool applyParams(FlowInstance& inst, const QString& strNode, const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);
};

}
