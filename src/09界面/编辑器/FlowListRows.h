#pragma once
// 20260914 ZJH M1-T7c：向导视图（FlowListView）的纯逻辑层——把草稿流程按**拓扑序**摊成一张表，每行序号 / 名 / 类型 /
// 最近一轮的结果与耗时（来自 NodeBrief，按节点名合并；没跑到的节点"没有结果"）。
// 拓扑序用 Flow::topoOrder（同层按名字，稳定）；草稿成环（正常操作路径下 connect 已经挡住，防御外部塞进来的）时
// 退回 nodes 的存放顺序，列表不空着。不含任何 QWidget，TestFlowListRows.cpp 离屏钉住
#include "DisplayPack.h"
#include "Flow.h"
#include "ToolStatus.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

struct FlowListRow {
    int             nIndex = 0;        // 从 1 起的序号（拓扑序）
    QString         strName;
    QString         strType;
    bool            bHasResult = false;   // 最近一轮有没有这个节点的结论（没跑到 = 没有）
    bool            bOk = false;
    abi::ToolStatus status = abi::ToolStatus::Ok;
    qint64          nUs = 0;
    QString         strError;
    // 20260918 ZJH 用户 09-18 节点勾选：这个节点在流程里是不是启用的。状态为 Skipped 时靠它分清两种情形——
    // 勾掉了（「已停用」）还是这一轮只跑了别的节点（「未重跑」，它上一轮的结论仍然作数）
    bool            bEnabled = true;
};

QVector<FlowListRow> flowListRows(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs);
// 20260914 ZJH 结果列文字：没结果「—」；跑完且 Ok 档按 bOk 给「OK/NG」；其它状态给中文（未找到/输入错/配置错/失败/超时/已停止）
QString flowRowResultText(const FlowListRow& row);
// 20260925 ZJH A5c：**一个节点这一轮的状态该怎么说**——流程清单与画布卡片共用这一份。
// 原先卡片把 status 非 Ok 的一律画成红色「NG」，而同屏清单写的是「配置错 / 已停止」——
// 同一个节点两处说法不一样，而「NG」（量出来超差）与「配置错」（根本没量）是完全不同的两件事，处置也不同。
// bEnabled 只在 Skipped 时有用：勾掉的说「已停用」，这一轮没轮到的说「未重跑」
QString nodeStatusText(abi::ToolStatus status, bool bOk, bool bEnabled);
// 20260914 ZJH 耗时列文字：没结果「—」；否则「0.2 ms」（一位小数）
QString flowRowTimeText(const FlowListRow& row);

}
