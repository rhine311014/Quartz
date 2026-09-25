#pragma once
// 20260925 ZJH B2 第二段（阿丘「变量链接」窗口 blbc3.png：左边模块、右边类型/名称/值）：
// **跨节点引用改成「选」**。判定的 useNodes 与规则左右字段、几何运算的 nodeA/nodeB、发送模板里的 {名.字段}——
// 原先全靠手敲：得先知道上游节点叫什么、它有哪些输出字段、字段名怎么拼，敲错一个字就读一个不存在的键，不报错。
//
// 本文件是不含部件的那一半：候选从哪来、怎么排、哪些参数要给「选…」。选择窗在 FieldPickerDialog。
// 候选只在界面上现算，不改 ParamSpec、不进参数签名。
#include "Flow.h"
#include "ToolRegistry.h"

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

namespace quartz::ui {

// 20260925 ZJH 一个候选字段
struct FieldCand {
    QString strNode;      // 节点名
    QString strField;     // 字段名（写进参数的就是「节点名.字段名」）
    QString strDisplay;   // 字段的中文显示名（算子 outputFields 给的）
    QString strUnit;      // 单位
    int     nType = 0;    // QMetaType::Type
    bool    bNumeric = false;   // 数值类（判定只收这一类）
};

// 20260925 ZJH **全部上游节点**：沿入边往回做广度优先，所有祖先都算，不只沿第一个前驱那一条链——
// 判定常常同时吃两条支路的结果。按流程拓扑序排（成环时退回存放顺序）。不含自己
QStringList upstreamNodes(const vision::Flow& flow, const QString& strNode);

// 20260925 ZJH 上游每个节点的输出字段（造一个临时实例问 outputFields，与「输出」页同一个做法）。
// bNumericOnly：只留数值类（判定规则比的是数）。按上游节点的拓扑序、每个节点内按算子声明的顺序
QVector<FieldCand> fieldCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                   const QString& strNode, bool bNumericOnly);

// 20260925 ZJH 这个参数要不要给「选…」、选什么。返回 NodeRefFormat 的整数值；-1 = 不给。
// 输入图键（imageFrom / imageFromB）不在此列——它们已经有下拉与多键选择器；PLC 写表是整张表，另有表格编辑器的计划
int pickerFormatOf(const QString& strType, const QString& strKey);

// 20260925 ZJH 试跑值预览：单值直接写，多值写前三个再报个数（「1.2, 3.4, 5.6 …（共 30 个）」）；空 = 「—」
QString scalarPreview(const QVariantList& lst);

}
