#pragma once
// 20261011 ZJH Q2a-T9 阶段卡槽的挂载与对齐（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §6、裁定 Q2a-6 / Q2a-7）。
// 影响回复的卡槽挂进位置工位：图像源 → Mark → 阶段门 → 卡槽。
//   · 卡槽唯一的入边是阶段门：流程引擎按「或」汇合（任一前驱走了就跑），门不在唯一入边上就管不住它；
//   · 门的首前驱是 Mark：门不写基准、原样继承 Mark 的，卡槽再从门继承——这就是「自动跟随定位位姿」；输入图缺省就是「图像源.image」；
//   · 门的条件源是同工位里的「拍照阶段」节点（端口每次拍照临时下发 phase：0 拍目标 / 1 拍对象 / 2 复检 / 3 标定），
//     来料预检门看 incoming（拍目标或拍对象）、贴后质检门看 recheck；门允许落空（关着不判 NG）、参数整体锁定。
// 卡槽区的节点（拍照阶段、阶段门、卡槽）在节点 extra 里打 asmSlot 标记；摘除只动带标记的节点与连它们的线，别的一个字节不动
#include "AssemblyDef.h"
#include "Flow.h"
#include <QHash>     // 20261011 ZJH 评审 I2：卡槽节点的种子
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 前置声明：这里只用到指针和引用，免得引入整份方案头
}

namespace quartz::assembly {

// 20261011 ZJH 拍照阶段节点的类型名（内置工具）
inline constexpr const char* kTypeShotPhase = "AsmShotPhase";
// 20261011 ZJH 节点 extra 里的卡槽区标记键：值 = 卡槽名（卡槽节点）或 "*"（拍照阶段、阶段门这些卡槽区的固定节点）
inline constexpr const char* kSlotTagKey = "asmSlot";

// 20261011 ZJH 某个位置、某种挂法的卡槽（按卡槽表的顺序）
QVector<AsmSlot> slotsAt(const AssemblyDef& def, const QString& strPosition, AsmSlotMode eMode);
// 20261011 ZJH 节点是不是卡槽区的（带标记）
bool isSlotAreaNode(const vision::FlowNode& node);

// 20261011 ZJH 把卡槽挂进一份流程（位置工位或记录工位），使卡槽区与 vecSlots 一致：
// 不要的带标记节点连同连它们的线摘掉；要的已在且类型相同就留着（参数、启用、画布位置照留），类型变了换新节点；缺的新建；
// 拍照阶段与阶段门按用到的阶段增减，参数一律按生成的写；入边不对的整组重接。vecSlots 为空 = 全摘（流程回到挂之前的样子）。
// 卡槽区已经对齐时流程一个字节不变。流程里没有定位节点、或有不带标记的同名节点（现场自己加的）时拒绝并点名，流程不动
// 20261011 ZJH 评审 I2：pSeeds = 别的挂载处现有的卡槽节点（卡槽名 → 节点）——这里要新建的卡槽节点若有同名同类型的种子，参数、启用照搬（挂法改了、节点搬家时调好的不丢）
bool mountSlots(vision::Flow* pFlow, const QString& strMarkNode, const QVector<AsmSlot>& vecSlots, QString* pErr,
                const QHash<QString, vision::FlowNode>* pSeeds = nullptr);

// 20261011 ZJH Q2a-T10 记录工位（只记录的卡槽挂在这里）：归属键与它跟的拍照位置（与位置工位的 assemblyOwner 分开——改拍照位置表只删位置工位）
inline constexpr const char* kRecordOwnerKey = "assemblyRecordOwner";
inline constexpr const char* kRecordPositionKey = "assemblyRecordPosition";  // 20261031 ZJH 记录工位跟的拍照位置名（存在工位 extra 里）
// 20261011 ZJH 评审 C1：记录工位跟的位置工位名（身份：按它认记录工位，位置改名、互换名字时记录工位跟着原来的位置工位走、改名）
inline constexpr const char* kRecordForKey = "assemblyRecordFor";
// 20261011 ZJH Q2a-T10 记录工位名：「<装配工位>·<位置名>·记录」
QString recordStationName(const QString& strAsm, const QString& strPosition);

// 20261011 ZJH 卡槽对齐改了哪些工位
struct AsmSlotChange {
    QStringList lstMounted;   // 卡槽区变了的位置工位 / 记录工位（20261011 ZJH Q2a-T10 记录工位重抄了定位参数也算）
    QStringList lstAdded;     // 20261011 ZJH Q2a-T10 新建的记录工位
    QStringList lstRemoved;   // 20261011 ZJH Q2a-T10 删掉的记录工位
};

// 20261011 ZJH 按装配定义的卡槽表对齐这个装配工位的全部位置工位（影响回复的挂进去，没有的摘掉）。
// 20261011 ZJH Q2a-T10 只记录的进记录工位：有只记录卡槽的位置建 / 留它的记录工位（相机跟位置、定位节点抄位置工位的），没有的删掉。
// 先在工位副本上全部算好再落回方案：任何一处失败方案原样不动。不置脏、不记审计（调用方做）
bool syncSlotStations(vision::Solution* pSol, const QString& strAsm, const AssemblyDef& def, AsmSlotChange* pChange, QString* pErr);

// 20261011 ZJH 改卡槽表：取方案现行定义、只换卡槽表 → 校验 → 对齐工位 → 写回定义 → 置脏 → 记审计。任何一步失败方案原样不动
bool applySlotTable(vision::Solution* pSol, const QString& strAsm, const QVector<AsmSlot>& vecSlots, AsmSlotChange* pChange, QString* pErr);

// 20261011 ZJH Q2a-T11（设计 §6）：这个工位是不是某个装配工位的位置工位 / 记录工位；是的话 pFixedNodes 交回它由装配生成的固定节点
//（图像源、定位节点）。编辑器据此给这些节点与卡槽区节点加结构锁（删、改名、停用拒绝；参数照改）
bool assemblyPartStation(const vision::Solution& sol, const QString& strStation, QStringList* pFixedNodes);

}   // namespace quartz::assembly
