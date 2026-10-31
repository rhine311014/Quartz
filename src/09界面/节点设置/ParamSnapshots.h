#pragma once
// 20260925 ZJH P1 复查 R3：**节点设置窗口「取消」要退回的那几份参数快照**，按（工位, 节点）逐个存。
//
// 原先窗口只存一份快照、只在 open() 取：从左侧节点栏换到节点 B 时 switchTarget 不重取，
// 「取消」（以及降权自动回滚）拿着 A 的快照对 B 当前的参数求差，**把 A 的值写进 B**——
// B 与 A 同类型时（两个卡尺、两个形状匹配）B 的 ROI、模板、阈值被静默改成 A 的，
// 同时 A 自己那些没确认的改动反倒一个都没退。审计里只有「参数 X 从 b 改成 a」，看不出是回滚写错了人。
//
// 改成：开窗后每碰到一个节点，就在**第一次碰到的那一刻**记下它的参数；「取消」逐节点各退各的。
// 抽成不含 QWidget 的小类，是为了在测试进程（只有 QCoreApplication）里把这条缺陷钉住。
#include "Solution.h"
#include "ToolRegistry.h"

#include <QPair>
#include <QString>
#include <QVector>
#include <functional>   // 20261007 ZJH P2-5a 评审 M3：回滚时跳过哪些键

namespace quartz::ui {

// 20261031 ZJH 节点设置窗口的参数快照集：按工位与节点各存一份，取消时各退各的
class ParamSnapshots {
public:
    // 20260925 ZJH 记下（工位, 节点）此刻的参数。**同一节点已有快照则不动**：
    // 基线是开窗后第一次碰到它的那一刻，之后来回切回来、或同一节点再 open 一次，都不能把中途的改动当成新基线。
    // 节点不在方案里返回 false（什么都不记——回滚一份来路不明的值比不回滚更糟）
    bool take(const vision::Solution& sol, const QString& strStation, const QString& strNode);

    // 20260925 ZJH 丢掉全部快照（「确定」、回滚完之后、换了配方之后）
    void clear() { m_vecSnaps.clear(); }
    bool isEmpty() const { return m_vecSnaps.isEmpty(); }  // 20261031 ZJH 一份快照都没有
    int  count() const { return static_cast<int>(m_vecSnaps.size()); }  // 20261031 ZJH 已记了几个节点

    // 20260925 ZJH 逐节点退回快照，返回写回了几个键。
    // 走 Solution::setParam（校验、置脏、审计、热更新全在那一层），只写**真的变过**的键（abi::paramsToRollback）。
    // 两种情形跳过整个节点、记日志：节点已不在方案里（被删/改名，不该凭空加回来）；
    // 节点**类型变了**（编辑器把同名节点换成了别的算子——旧类型的键写进新类型，要么被拒、要么撞上同名不同义的键）。
    // 单键失败不中断：回滚要尽力把能退的都退回去，半途停下会留下一份新旧混杂的参数。
    // 两边先按规格补齐缺省再比（开窗时"没写、按缺省在跑"的键也要退得回去）；
    // 开窗时带着 A3c「本配方尚未设定」标记的节点，退完把标记还回去
    // 20260927 ZJH ② 复查 R2（K17）：pTouched 非空时回填真的写回过键的 (工位, 节点)——快照可以跨工位，
    // 调用方要逐个通知（只报当前那一个，别的工位的编辑器角标 / 应用高亮停在回滚前）
    // 20261007 ZJH BV 对位复刻 P2-5a 评审 M3：fnSkipKey（可空）对某个（工位, 节点, 键）返回真 = 这个键不退（模板设置窗口里按品种 BV 节点锁着的键：
    // 开窗以来改动它们的是主界面「BV 模板」条，退回去等于把别的目标的值写进当前目标）
    using SkipKeyFn = std::function<bool(const QString& strStation, const QString& strNode, const QString& strKey)>;
    // 20261031 ZJH 逐节点退回，pTouched 回填写过键的工位与节点，fnSkipKey 指定不退的键
    int rollback(vision::Solution& sol, const vision::ToolRegistry& registry, QVector<QPair<QString, QString>>* pTouched = nullptr,
                 const SkipKeyFn& fnSkipKey = SkipKeyFn()) const;

private:
    // 20261031 ZJH 一个节点开窗以来第一次被碰到时的样子
    struct Snap {
        QString       strStation;   // 快照属于哪个工位……
        QString       strNode;      // ……哪个节点
        QString       strType;      // 取快照时的算子类型；回滚时对不上就跳过
        abi::ParamSet params;       // 那一刻的参数（原样，可能是稀疏的；回滚时再按规格补齐）
        bool          bRecipeUnset;  // 那一刻是否带 A3c 的「本配方尚未设定」标记；回滚后要恢复
    };
    QVector<Snap> m_vecSnaps;   // 开窗以来碰过的节点，按首次碰到的先后排
};

}
