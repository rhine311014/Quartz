#pragma once
// 20260916 ZJH M8-T5（缺口存档 U-05「工具推荐向导」）：按目的给一条节点链骨架。静态推荐表（学基恩士 / 康耐视的
// "选检测类型 → 生成工具链"）+ 按注册表过滤（这台机器没装的算子跳过）；过滤后不到两个节点就不叫骨架（返回空，
// 界面不出向导按钮）。骨架只是起点：位置修正之类的节点参数还得现场调，但新人不必再从一张空画布猜"该先加什么"。
// 纯函数，不认识画布；把链变成节点与连线是 FlowEditController 的事
#include "ToolCatalog.h"

#include <QStringList>

namespace quartz::ui {

QStringList wizardChain(ToolPurpose p);                                             // 静态表：类型名序列（可能含未安装的）
QStringList wizardChainAvailable(ToolPurpose p, const QStringList& lstInstalled);   // 只留装了的；< 2 个返回空
QString     wizardChainText(const QStringList& lstTypes);                           // 「图像源 → 位置修正 → 斑点分析 → 判定」

}
