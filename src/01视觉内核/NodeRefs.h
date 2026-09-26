#pragma once
// 20260925 ZJH A3b（阿丘对照时挖出）：**节点参数里对别的节点的引用**，集中登记在一张表里。
//
// 为什么要这张表：Quartz 的连线只定执行顺序，节点读谁的数据靠参数里写的节点名——
// 输入图键「预处理.image」、几何运算的 nodeA、判定的 useNodes 与规则左右字段、发送结果模板里的 {卡尺.width}、
// PLC 写分配表里的 key……这些引用散在六七个算子里，格式各不相同，而且**没有任何地方知道它们是引用**。
// 后果：粘贴一组「卡尺 + 判定」，画布把新卡尺改名成「卡尺 2」、连线也重接了，但「判定 2」的参数原样照抄，
// **读的还是原来那个卡尺**——两个判定判的是同一个件的同一个量，而新卡尺的结果没人看。不报任何错。
//
// 改写的铁律：**按格式解析后整词替换**，绝不做子串替换——「卡尺」不能改到「卡尺阵列」头上。
//
// 新加一个带节点引用参数的算子，**必须**来这里登记一行（已写进 src/06检测工具/README.md 的新增算子检查清单）。
// 不登记的表现是：粘贴/改名之后那个参数悄悄指着旧节点，而且没有任何报错。
//
// 纯逻辑、不含部件：能在测试进程里真跑。改名同步（B2）也会用同一张表
#include "Flow.h"
#include "ParamSet.h"

#include <QHash>
#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20260925 ZJH 一个参数里装的引用是什么格式
enum class NodeRefFormat {
    FieldRefList,   // 「名.字段」，可逗号分隔多个（imageFrom 的多键形式）
    BareName,       // 整个值就是一个节点名（nodeA / nodeB）
    NameList,       // 节点名列表，分号分隔（判定 useNodes）
    FieldRef,       // 单个「名.字段」（判定规则左右字段）；不是这个形状（比如填的是数字）就原样
    Template,       // 文本里的 {名.字段} 占位符（发送结果模板）；内建占位符 {station} 等没有点号，天然不受影响
    JsonRowsKey,    // JSON 数组，每个对象的 "key" 是「名.字段」（PLC 写分配表）
};

struct NodeRefSlot {
    QString       strType;   // 算子类型名；空串 = 所有类型都有这个键（输入图键）
    QString       strKey;    // 参数键
    NodeRefFormat format;
};

// 20260925 ZJH 全部登记。见头注：新算子带引用参数必须加在这里
const QVector<NodeRefSlot>& nodeRefSlots();

// 20260925 ZJH 旧名 → 新名
using NodeNameMap = QHash<QString, QString>;

// 20260925 ZJH 按映射改写一个节点参数里的引用；映射外的名字原样不动。返回真的改了的参数键（可能为空）。
// 只有值真变了才写回 params——没变的键不碰，免得 JSON 这类值被"重新格式化"成等价但不同的字符串
QStringList rewriteNodeRefs(const QString& strType, abi::ParamSet& params, const NodeNameMap& mapName);

// 20260925 ZJH 流程里哪些节点的参数引用了 strName（给删除前点名、改名同步用）。按流程顺序返回节点名
QStringList nodesReferencing(const Flow& flow, const QString& strName);

// 20260926 ZJH P3 复查 R14：结果表的键「节点.字段」（ResultTable::keyOf）在节点改名后的新键。与 renameFieldRef 同口径：
// 按**最后一个点**切、节点名整词等于 strOld 才换——节点名可以带点（「卡尺」与「卡尺.左」并存时，
// 「卡尺.左.edgePos」的节点是「卡尺.左」，改「卡尺」碰不到它）。不属于 strOld 的键返回空串
QString renamedResultKey(const QString& strKey, const QString& strOld, const QString& strNew);

}   // namespace quartz::vision
