#pragma once
// 20261015 ZJH Q13c-T1：方案接口——开放参数与结果（照 MERLIC 的「MVApp 参数 / 结果」；设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R1–R8）。
//
// 开放标记挂在**节点**上（FlowNode::extra 的 "expose" 数组，文件里与 name / type / params 平铺）：节点改名、删除、撤销、拷贝粘贴都自然带着它走。
// 一项 = 种类（参数 / 结果）、引用（参数键 / 输出字段名）、名字（全方案唯一，不分大小写）、类型、位号（类型内从 0 起，写死在项里）。
// 位号不按列表顺序排：删一项、挪节点、加新项都不让别的项的位号移动（MERLIC 删项会让后面的前移，PLC 映射静默错位）。
// 本层是纯逻辑：不认识界面、不碰运行时，可在临时方案上完整单测。改节点的写回走 Solution::setNodeExposes（直写现行方案：核对、置脏、审计、
// 回调热换运行器清单），编辑器在它外面再包一层可撤销命令（画布草稿不写已有节点的附加键，见 ADR 0029 第 6 条）。
#include "ExposeTypes.h"   // 20261015 ZJH Q13c-T2：类型、一项开放与一轮的值挪进轻头文件（RunRecord / StationRunner / Solution 只含它）
#include "Flow.h"
#include "abi/ResultTable.h"   // 20261015 ZJH Q13c-T2：从结果表抄值
#include "abi/ToolStatus.h"    // 20261015 ZJH Q13c 评审 A-Q3：按节点状态摘掉没跑成的值

#include <QHash>   // 20261015 ZJH markFailedNodeValues 的节点状态表

#include <QJsonArray>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace quartz::vision {  // 20261015 ZJH 视觉内核命名空间

class Solution;  // 20261015 ZJH 前置声明：只用引用，不拖方案层头文件
class ToolRegistry;  // 20261015 ZJH 前置声明：只用指针 / 引用

QString exposeKindName(ExposeKind eKind);                          // 20261015 ZJH JSON 写法："param" / "result"
bool    exposeKindFromName(const QString& strName, ExposeKind* pKind);  // 20261015 ZJH 反查种类；认不得返回假
QString exposeTypeName(ExposeType eType);                          // 20261015 ZJH JSON 与界面写法："BOOL" / "INT" / "DINT" / "REAL" / "STRING"
bool    exposeTypeFromName(const QString& strName, ExposeType* pType);  // 20261015 ZJH 反查类型（不分大小写）；认不得返回假

// 20261015 ZJH 读 / 写一个节点上的开放项。坏项（缺引用 / 名字、认不得的种类 / 类型、负位号）跳过，原因进 pWarn
QVector<ExposeItem> readNodeExposes(const FlowNode& node, QStringList* pWarn = nullptr);
QJsonArray          exposesToJson(const QVector<ExposeItem>& vecItems);  // 20261015 ZJH 一组 → JSON 数组（以每项原文为底再盖认得的键；不写工位、节点；也拿来比两组是否相同）
// 20261015 ZJH 写回一组。Q13c 评审 A-M1：节点上原有的、本版本读不了的项（以后版本加的类型等）原样留在数组末尾，不随改动丢；
// 一组为空且没有读不了的项 = 删掉这个键（老方案逐字节不变）
void                writeNodeExposes(FlowNode& node, const QVector<ExposeItem>& vecItems);
// 20261021 ZJH Q17-P1（设计 R1，取舍 D-b）：工具面板上用「+」加出来的参数 / 结果页签，存在节点附加键 wsTabs
//   （{"params":[键…],"results":[字段…]}）。界面摆法、不是工艺参数：不进参数签名、不进撤销栈。两组都空 = 删键（老方案逐字节不变）
inline constexpr const char* kWsTabsKey = "wsTabs";   // 20261021 ZJH 节点附加键名
void readNodeWsTabs(const FlowNode& node, QStringList* pParams, QStringList* pResults);   // 20261021 ZJH 读（键不在 / 坏 = 空表；非字符串项跳过）
void writeNodeWsTabs(FlowNode& node, const QStringList& lstParams, const QStringList& lstResults);   // 20261021 ZJH 写（去重保序；两组都空删键）
// 20261015 ZJH Q13c 评审 A-M1：全方案里读不了的开放项有几项（页面上提示「有 N 项读不了」）
int                 countUnreadableExposes(const Solution& sol);
// 20261015 ZJH Q13c 评审 B-I4：换流程时丢掉的开放项——before 里有、after 里找不到同名（不分大小写）开放项的那些（删节点带走的；
// 改名的节点附加键跟着走、名字还在，不算）。项带节点名，不带工位
QVector<ExposeItem> exposesLostBy(const Flow& before, const Flow& after);

// 20261015 ZJH 收齐全方案的开放项（按工位顺序、节点顺序、节点里的顺序），每项带工位与节点
QVector<ExposeItem> collectExposes(const Solution& sol);
// 20261015 ZJH 一个工位的开放结果（运行时抄值用）；工位不在返回空
QVector<ExposeItem> stationResultExposes(const Solution& sol, const QString& strStation);
// 20261015 ZJH Q13c-T2：一个工位流程里的开放结果（按节点顺序、节点里的顺序，带工位与节点）——运行器构造时用它（只有工位定义，没有方案）
// 20261015 ZJH Q13c 评审 B-I3：pWarn 非空时收读不了的项的原因（运行器构造时记日志）
QVector<ExposeItem> flowResultExposes(const QString& strStation, const Flow& flow, QStringList* pWarn = nullptr);
// 20261015 ZJH Q13c-T2：审计栏里的一组开放项（「名字（种类 类型#位号 ← 引用）」逐项，空组写「（无）」）
QString exposesAuditText(const QVector<ExposeItem>& vecItems);

// 20261015 ZJH 这个参数 / 输出字段能开放成哪些类型（第一个是缺省）；不能开放返回空并写原因（R4 对应表）。
// 参数按规格（ParamSpec），结果按算子自描述（FieldDesc）；认不得的引用也返回空
QVector<ExposeType> exposeTypesFor(ExposeKind eKind, const QString& strToolType, const QString& strRef, const ToolRegistry& registry, QString* pWhyNot);

// 20261015 ZJH Q13c 评审 A-I1：问题的类别——判「这次改动带进来的新问题」按类别 + 身份 / 分组比，不按原因文字（文字里带着名字，改名就变）
enum class ExposeProblemKind {
    SlotRange,       // 20261015 ZJH 位号不在 0–kExposeMaxSlot（单项）
    DuplicateName,   // 20261015 ZJH 名字撞（分组：不分大小写的名字）
    SlotClash,       // 20261015 ZJH 同种类同类型位号撞（分组：种类 | 类型 | 位号）
    DuplicateRef,    // 20261015 ZJH 同一节点同种类同引用开放了两次（分组：工位 | 节点 | 种类 | 引用；A-M5）
    MissingNode,     // 20261015 ZJH 节点不在（单项）
    RemoteStation,   // 20261015 ZJH 远程工位（单项）
    LockedParam,     // 20261015 ZJH 锁定的参数（单项）
    NotExposable,    // 20261015 ZJH 引用不在 / 不能开放（单项）
    TypeMismatch,    // 20261015 ZJH 类型对不上（单项）
};

// 20261015 ZJH 一项的问题。nIndex = 在 collectExposes 结果里的下标
struct ExposeProblem {
    int     nIndex = -1;   // 20261015 ZJH 哪一项
    QString strWhy;        // 20261015 ZJH 为什么（给人看）
    ExposeProblemKind eKind = ExposeProblemKind::NotExposable;   // 20261015 ZJH Q13c 评审 A-I1：类别
    // 20261015 ZJH Q13c 评审 A-I1：身份键——单项问题 = 工位 | 节点 | 种类 | 引用（不含名字）；分组问题 = 组键（见 ExposeProblemKind）
    QString strKey;
};
// 20261015 ZJH 核对全部开放项：名字撞（不分大小写）、同种类同类型位号撞、同节点重复引用、位号越界、远程工位、节点不在、
// 引用不在 / 类型不对 / 不能开放（pRegistry 非空时）、锁定的参数。没有问题返回空
QVector<ExposeProblem> checkExposes(const Solution& sol, const QVector<ExposeItem>& vecAll, const ToolRegistry* pRegistry);
// 20261015 ZJH Q13c 评审 A-I1：改后比改前**多出来**的问题——单项问题按「类别 | 身份」新出现；分组问题按组里的项数变多
// （原来就撞着的两项改名、删掉三项同名里的一项都不算新问题）。返回改后那份里的问题原文，按核对顺序
QVector<ExposeProblem> newExposeProblems(const QVector<ExposeItem>& vecBefore, const QVector<ExposeProblem>& vecProbBefore,
                                          const QVector<ExposeItem>& vecAfter, const QVector<ExposeProblem>& vecProbAfter);  // 20261015 ZJH 续行：改后的全方案清单与核对结果

// 20261015 ZJH 这个种类 × 类型里最小的空位号
int nextFreeSlot(const QVector<ExposeItem>& vecAll, ExposeKind eKind, ExposeType eType);
// 20261015 ZJH 不撞名的名字：strBase 没人用就是它，否则加序号（「得分 2」「得分 3」…）
QString uniqueExposeName(const QVector<ExposeItem>& vecAll, const QString& strBase);

// ---- Q13c-T2：运行时抄值 ----

// 20261015 ZJH 从结果表抄一项的值（结果表里标量一律是列表：取第一个值，多于一个标「多值」）。不碰 HALCON、不抛
ExposedValue captureExposedValue(const ExposeItem& item, const abi::ResultTable& table);
// 20261015 ZJH 抄一组（工位的开放结果清单）
QVector<ExposedValue> captureExposedValues(const QVector<ExposeItem>& vecItems, const abi::ResultTable& table);
// 20261015 ZJH Q13c 评审 A-Q3：按这一轮各节点的状态再过一道——节点没跑成（失败、配置错、输入坏、超时、中止）的值摘掉「有效」、标 kNodeFailed
// （值照留给人看）。vecValues 与 vecItems 一一对应；mapStatus = 节点 → 状态（没跑的节点不在表里：不动）
void markFailedNodeValues(QVector<ExposedValue>& vecValues, const QVector<ExposeItem>& vecItems, const QHash<QString, abi::ToolStatus>& mapStatus);
// 20261015 ZJH Q13c 评审 A-Q1：按运行器手上的流程筛清单——节点不在、或节点的类型没有这个输出字段的项丢掉（重装还没做完时热换进来的新名字 / 新类型）
QVector<ExposeItem> exposesRunnableOn(const QVector<ExposeItem>& vecItems, const Flow& flow, const ToolRegistry& registry);

}   // namespace quartz::vision
