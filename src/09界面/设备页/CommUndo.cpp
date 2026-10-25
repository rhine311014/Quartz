#include "CommUndo.h"

#include <QCoreApplication>
#include <memory>

namespace quartz::ui {

namespace {

// 20261025 ZJH 原因后面接一句（原来没有就是它）
void appendWhy(QString* pWhy, const QString& strMore) {
    if (!pWhy || strMore.isEmpty()) return;
    *pWhy = pWhy->isEmpty() ? strMore : *pWhy + QCoreApplication::translate("quartz::ui::CommUndo", "；") + strMore;
}

// 20261025 ZJH 没接这个钩子：做不了
bool noHook(QString* pWhy) {
    if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::CommUndo", "没接通讯钩子：这一步做不了");
    return false;   // 20261025 ZJH 没做成
}

// 20261025 ZJH 把宿主那一份的配置项抄进 pDst（编号、开机启动、运行态不动）
void copyConfigFields(CommUiInstance* pDst, const CommUiInstance& src) {
    pDst->strPlugin = src.strPlugin;
    pDst->strName = src.strName;
    pDst->nAccess = src.nAccess;
    pDst->strLogLevel = src.strLogLevel;
    pDst->objParams = src.objParams;
}

// 20261025 ZJH 宿主此刻这个编号要正是 expect 那一份（插件与配置都一样）；不是：别处改过 / 删了，拒
bool expectInstance(const CommHooks& hooks, const CommUiInstance& expect, QString* pWhy) {
    CommUiInstance now;   // 20261025 ZJH 宿主此刻
    if (commFindInstance(hooks, expect.nId, &now) && commSameConfig(now, expect)) return true;
    if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::CommUndo", "通讯实例「%1」在撤销记录之外改过或删了：这一步没动").arg(expect.strName);
    return false;   // 20261025 ZJH 对不上
}

// 20261025 ZJH 这个编号此刻要空着（按原编号加回）
bool expectFree(const CommHooks& hooks, const CommUiInstance& inst, QString* pWhy) {
    CommUiInstance now;   // 20261025 ZJH 占着这个编号的
    if (!commFindInstance(hooks, inst.nId, &now)) return true;
    if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::CommUndo", "编号 %1 已经有实例「%2」：「%3」加不回来").arg(inst.nId).arg(now.strName, inst.strName);
    return false;   // 20261025 ZJH 占着
}

// 20261025 ZJH 删掉 inst（核对是它才删；运行着的宿主先停）
bool removeIt(const CommHooks& hooks, const CommUiInstance& inst, QString* pWhy) {
    if (!expectInstance(hooks, inst, pWhy)) return false;
    if (!hooks.fnRemove) return noHook(pWhy);
    return hooks.fnRemove(inst.nId, pWhy);   // 20261025 ZJH 删成了：存盘没成写在 *pWhy（告警）
}

// 20261025 ZJH 按原编号、原配置加回 *pInst；加回后回读宿主收下的样子记回 *pInst（评审 1：宿主会收拾，下一下按它核对）。
// bStartIfRunning 且它原来在跑：再起（起不来算告警，配置已经回来了）
bool restoreIt(const CommHooks& hooks, CommUiInstance* pInst, bool bStartIfRunning, QString* pWhy) {
    if (!expectFree(hooks, *pInst, pWhy)) return false;
    if (!hooks.fnRestore) return noHook(pWhy);
    if (!hooks.fnRestore(*pInst, pWhy)) return false;   // 20261025 ZJH 宿主拒了（重名……原因已写）
    CommUiInstance now;   // 20261025 ZJH 宿主收下的样子
    if (commFindInstance(hooks, pInst->nId, &now)) copyConfigFields(pInst, now);
    if (!bStartIfRunning || pInst->eState != CommUiState::Running) return true;   // 20261025 ZJH 原来停着：加回来就是了
    QString strStart;   // 20261025 ZJH 起不来的原因 / 起来了的问题
    if (!hooks.fnStart) {
        appendWhy(pWhy, QCoreApplication::translate("quartz::ui::CommUndo", "「%1」加回来了，但没接启动钩子，没起").arg(pInst->strName));
        return true;
    }
    if (!hooks.fnStart(pInst->nId, &strStart)) {
        appendWhy(pWhy, QCoreApplication::translate("quartz::ui::CommUndo", "「%1」加回来了，但起不来：%2").arg(pInst->strName, strStart));
        return true;
    }
    appendWhy(pWhy, strStart);
    // 20261025 ZJH 评审 6：含控制的再起来，外部系统又能远程控制产线——说一句（同「启动」按钮，撤销没有确认框）
    if (pInst->nAccess & kCommUiControl) {
        appendWhy(pWhy, QCoreApplication::translate("quartz::ui::CommUndo", "「%1」按原样起来了，含控制：外部系统又能远程控制产线").arg(pInst->strName));
    }
    return true;   // 20261025 ZJH 加回来、起来了
}

}   // namespace

bool commSameConfig(const CommUiInstance& a, const CommUiInstance& b) {
    return a.strPlugin == b.strPlugin && a.strName == b.strName && a.nAccess == b.nAccess && a.strLogLevel == b.strLogLevel && a.objParams == b.objParams;
}

bool commFindInstance(const CommHooks& hooks, int nId, CommUiInstance* pOut) {
    if (!hooks.fnInstances || nId <= 0) return false;   // 20261025 ZJH 没接钩子 / 没编号
    for (const CommUiInstance& i : hooks.fnInstances()) {   // 20261025 ZJH 按编号找
        if (i.nId != nId) continue;
        if (pOut) *pOut = i;
        return true;
    }
    return false;   // 20261025 ZJH 没有
}

CommUndoStep commUpdateStep(const CommHooks& hooks, const CommUiInstance& before, const CommUiInstance& after) {
    CommUndoStep s;
    s.strText = QCoreApplication::translate("quartz::ui::CommUndo", "改通讯实例「%1」").arg(after.strName);
    // 20261025 ZJH 评审 1：改前 / 改后都记「宿主落定的样子」——改前是读盘原样（缺键、多键、越界原样留着），按它改回去宿主存的是收拾过的那一份；
    // 每一下做成了回读宿主、记回来，下一下按它核对（不然撤完再重做必被拒）
    struct State {
        CommUiInstance before;   // 20261025 ZJH 改前（宿主落定的样子）
        CommUiInstance after;    // 20261025 ZJH 改后（同上）
    };
    const auto pState = std::make_shared<State>(State{before, after});
    // 20261025 ZJH 从 from 改成 to：宿主此刻要正是 from；开机启动由钩子保留（只由起停改，取舍 B-d）；做成了回读记进 *pSettled
    const auto fnApply = [hooks](CommUiInstance from, CommUiInstance to, CommUiInstance* pSettled, QString* pWhy) {
        if (!expectInstance(hooks, from, pWhy)) return false;
        if (!hooks.fnUpdate) return noHook(pWhy);
        if (!hooks.fnUpdate(to, pWhy)) return false;   // 20261025 ZJH 宿主拒了；运行中的再起不来交回真、*pWhy 写原因
        CommUiInstance now;   // 20261025 ZJH 宿主收拾之后的样子
        if (commFindInstance(hooks, to.nId, &now)) copyConfigFields(pSettled, now);
        return true;
    };
    s.fnUndo = [fnApply, pState](QString* pWhy) { return fnApply(pState->after, pState->before, &pState->before, pWhy); };
    s.fnRedo = [fnApply, pState](QString* pWhy) { return fnApply(pState->before, pState->after, &pState->after, pWhy); };
    return s;
}

CommUndoStep commAddStep(const CommHooks& hooks, const CommUiInstance& added) {
    CommUndoStep s;
    s.strText = QCoreApplication::translate("quartz::ui::CommUndo", "添加通讯实例「%1」").arg(added.strName);
    const auto pInst = std::make_shared<CommUiInstance>(added);   // 20261025 ZJH 加回之后记宿主收下的样子
    s.fnUndo = [hooks, pInst](QString* pWhy) { return removeIt(hooks, *pInst, pWhy); };
    s.fnRedo = [hooks, pInst](QString* pWhy) { return restoreIt(hooks, pInst.get(), false, pWhy); };   // 20261025 ZJH 加的时候是停着的
    return s;
}

CommUndoStep commRemoveStep(const CommHooks& hooks, const CommUiInstance& removed) {
    CommUndoStep s;
    s.strText = QCoreApplication::translate("quartz::ui::CommUndo", "删除通讯实例「%1」").arg(removed.strName);
    const auto pInst = std::make_shared<CommUiInstance>(removed);   // 20261025 ZJH 运行态留着（再撤一次照样再起）；配置跟宿主收下的
    s.fnUndo = [hooks, pInst](QString* pWhy) { return restoreIt(hooks, pInst.get(), true, pWhy); };
    s.fnRedo = [hooks, pInst](QString* pWhy) { return removeIt(hooks, *pInst, pWhy); };
    return s;
}

}   // namespace quartz::ui
