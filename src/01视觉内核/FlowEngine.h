#pragma once
#include "Flow.h"
#include "ITool.h"
#include "LogThrottle.h"
#include "RunContext.h"
#include "SkipReason.h"   // 20260927 ZJH ④：NodeReport 带跳过原因
#include "ToolRegistry.h"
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
    QString         strName;
    abi::ToolStatus status = abi::ToolStatus::Ok;
    qint64          nUs = 0;
    QString         strErr;
    // 20260927 ZJH ④：status 为 Skipped 时是哪一种跳过（其余状态恒为 None）。**尾部追加**，既有字段顺序不动
    SkipReason      skipReason = SkipReason::None;
};
struct RunReport {
    bool                bOk = false;
    bool                bAborted = false;
    qint64              nTotalUs = 0;
    QVector<NodeReport> nodes;
};

// 20260903 ZJH 实例化后的流程：算子有状态（模板、缓存），一个工位线程独占一份；flow 是实例化时的参数快照
// 20260903 ZJH 终审 M5：`flow` 只是实例化那一刻的快照。改它**不会**同步 `order`/`tools`/`preds`——
// 加节点、删节点、改连线之后必须重新 instantiate，否则 run() 按老的 order 走、在 tools/preds 里查不到新名字
// （查不到会抛 std::out_of_range，被 run() 自己接住转成 Failed）。热更新参数走 applyParams，那条路才会同步快照
struct FlowInstance {
    Flow                                              flow;
    QStringList                                       order;   // 拓扑序
    std::map<QString, std::unique_ptr<abi::ITool>>    tools;   // 20260903 ZJH std::map：QHash 要求值可拷贝，unique_ptr 不行
    std::map<QString, QStringList>                    preds;   // 每节点的前驱（按连线顺序）
    LogThrottle throttle;   // 20260903 ZJH 非 Ok 节点日志节流，每实例一份（工位线程独占）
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
    static RunReport run(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter = QString(),
                         const QString& strOnly = QString(), const std::function<void(const QString&)>& fnNodeStart = {});
    // 20260903 ZJH 热更新入口：按该算子的 ParamSpec 校验修正后 applyParams，并把修正后的值写回 inst.flow 的快照；两轮之间调
    static bool applyParams(FlowInstance& inst, const QString& strNode, const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);
};

}
