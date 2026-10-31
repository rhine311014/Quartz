#pragma once
// 20260914 ZJH M1-T7b：节点整体复制/粘贴（含参数，跨工位）——纯逻辑层。
// 编码：选中的节点（名/类型/参数/坐标/extra）+ **两端都在选中集里**的边，序列化成 JSON 字节串，放进系统剪贴板
// （MIME 类型 kMimeFlowNodes）；跨工位、跨窗口自然成立，进程内两个编辑器也能互粘。
// 粘贴：按 addNode 的去重规则起名（"卡尺" 已占就是 "卡尺 2"），参数整份覆盖成剪贴板里的（Solution 那边的把关照旧在
// 应用/setParam 那一层），内部边按新名字重连；整个粘贴是撤销栈上的**一步**宏——Ctrl+Z 一次全回去。
// 只连内部边：指向选中集外的边在目标工位/位置未必存在对端，也不是用户"复制这几个节点"的本意
#include "Flow.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

class FlowCanvasModel;  // 20261031 ZJH 前置声明，粘贴函数只收引用

constexpr const char* kMimeFlowNodes = "application/x-quartz-flownodes";  // 20261031 ZJH 系统剪贴板里节点数据的 MIME 类型

// 20260914 ZJH 选中集编码成字节串。lstNames 里不存在于 flow 的名字跳过；一个都没有返回空字节串
QByteArray encodeFlowNodes(const vision::Flow& flow, const QStringList& lstNames);
// 20260914 ZJH 反序列化。格式坏了返回 false（pErr 说明），两个出参不动
bool decodeFlowNodes(const QByteArray& data, QVector<vision::FlowNode>* pNodes, QVector<vision::FlowEdge>* pEdges, QString* pErr);
// 20260914 ZJH 粘贴进模型：每个节点坐标加 (dOffsetX, dOffsetY)；作为一步宏推进模型的撤销栈；返回粘贴出来的新名字
// （与剪贴板里的顺序一致）。数据坏了或没有节点返回空表且栈不动
QStringList pasteFlowNodes(FlowCanvasModel& model, const QByteArray& data, double dOffsetX, double dOffsetY);

}
