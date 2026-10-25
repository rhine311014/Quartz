#pragma once
// 20261025 ZJH P2-b3b（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b3 细则」）：通讯插件实例的撤 / 重做——方案会话撤销栈的反向命令用。
// 通讯插件实例在整机文件（config/comm_plugins.json）里、不在方案里，方案快照盖不住：撤 / 重做经 CommHooks 做（宿主存盘、记审计）。
// 每一下动手前核对宿主此刻是不是这一步该在的样子（撤销：这一步做完的样子；重做：做之前的样子）——别处（导入配置、另一处界面）改过就拒、说原因，不盖掉。
// 起 / 停不进栈（是操作，同运动页点动；开机启动随起停记，见取舍 B-d）
#include "CommUiTypes.h"

#include <QString>
#include <functional>

namespace quartz::ui {

using CommUndoFn = std::function<bool(QString* pWhy)>;   // 20261025 ZJH 交回假 = 没做成（*pWhy 写原因）；交回真但 *pWhy 有字 = 做成了、有告警

// 20261025 ZJH 一步：名字 + 撤 / 重做
struct CommUndoStep {
    QString    strText;   // 20261025 ZJH 步名（顶栏悬停、底栏「已撤销：…」）
    CommUndoFn fnUndo;    // 20261025 ZJH 撤
    CommUndoFn fnRedo;    // 20261025 ZJH 重做
};

// 20261025 ZJH 两份实例的配置一样不一样：插件、名字、访问等级、日志级别、参数（运行态、开机启动不比）
bool commSameConfig(const CommUiInstance& a, const CommUiInstance& b);
// 20261025 ZJH 宿主此刻这个编号的实例（没有 / 没接钩子 = 假）
bool commFindInstance(const CommHooks& hooks, int nId, CommUiInstance* pOut);

// 20261025 ZJH 改了一个实例（before / after = 宿主改前 / 改后的样子）：撤 = 按改前再改一次，重做 = 按改后（运行中的照钩子重起）
CommUndoStep commUpdateStep(const CommHooks& hooks, const CommUiInstance& before, const CommUiInstance& after);
// 20261025 ZJH 加了一个实例（added = 宿主刚加上的样子）：撤 = 删掉，重做 = 按原编号、原配置加回（停着）
CommUndoStep commAddStep(const CommHooks& hooks, const CommUiInstance& added);
// 20261025 ZJH 删了一个实例（removed = 删之前宿主的样子，含开机启动与运行态）：撤 = 按原编号、原配置加回，原来在跑的再起；重做 = 再删
CommUndoStep commRemoveStep(const CommHooks& hooks, const CommUiInstance& removed);

}   // namespace quartz::ui
