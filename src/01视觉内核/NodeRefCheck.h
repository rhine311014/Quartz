#pragma once
// 20260927 ZJH ②（对照猫头鹰「编辑时就校验引用」）：节点参数里对别的节点的引用做**体检**。
//
// 为什么要有：Quartz 的连线只定执行顺序，节点读数据靠参数里写的「节点.字段」（NodeRefs.h 头注）。写错了——节点不在、
// 字段没有、读的是在它之后才跑的节点、要数值却给了图——编辑期一声不吭，上线后判定每件 NG、PLC 写整条失败、吃图算子报没有输入图。
// 这里把这些在编辑期就能看出来的错一条条列出来，给画布角标、属性面板、应用前确认、装载日志共用。
//
// 口径（设计稿与对抗评审 wf_ea9bf06e-390 的裁定）：
//   · 取**有效值**：参数里没写的引用键按规格缺省算（effectiveRefValue）——稀疏配方里吃图节点都靠缺省「图像源.image」在跑；
//   · 执行顺序按 Flow::topoOrder（同层按名字、确定）：目标排在本节点之后 → 这一轮读不到（Error）；
//     没有连线只是碰巧排在前面 → Warning（改个名就可能翻转）；
//   · 按规格的依赖键（strDependKey / lstShowWhen）过滤：面板藏起来的槽运行期也不读，不算引用；
//   · 停用：持有者停用 → 它的问题全降为 Warning（它不跑）；目标停用 → 标量读不到（Error），图看能不能被转发下来；
//   · 种类与运行期同宽：要数值却给了图 / 坐标系才是 Error，文本、多值只提醒（运行期取第一个值、能转成数就用）；
//   · 纯逻辑，只认 Flow 与 ToolRegistry，QCoreApplication 测试进程里能真跑；传哪一份流程（草稿名 / 方案名）由调用方决定
#include "Flow.h"
#include "FieldDesc.h"
#include "NodeRefs.h"   // 20260927 ZJH ② 复查 R3：NodeNameMap（方案名 → 草稿名）

#include <QString>
#include <QVector>

namespace quartz::vision {

class ToolRegistry;

// 20260927 ZJH 输出字段的**种类**（K1 约定法，不改 ABI）：FieldDesc 只有 QMetaType，图和坐标系都声明成 UnknownType——
// 名字是 base 的是坐标系，其余 UnknownType 是图（守护用例钉住白名单）；数值口径含 Bool（判定可以拿「找到没有」当 0/1 比）
enum class FieldKind {
    Numeric,   // 数值（含 Bool）
    Text,      // 字符串
    Image,     // 图（结果表的图槽）
    Frame,     // 坐标系（结果表的坐标系槽，base）
    List,      // QVariantList：多值 / 检查项 / 叠加
    Other      // 其它
};
FieldKind fieldKindOf(const abi::FieldDesc& fd);
// 20260928 ZJH ⑤a：元素是数值（含 Bool）的列表（FieldDesc::nElemType，abi v3）。判定「多值取法」的拾取器与体检按它收——
// 检查项 / 叠加（结构）、文本列表、位姿列表都不算
bool isNumericList(const abi::FieldDesc& fd);

// 20260927 ZJH 问题的级别：Error 会进应用前确认与面板提交闸；Warning 只提示
enum class RefIssueLevel { Error, Warning };

// 20260927 ZJH 问题的种类——给「这次新引入了哪些错」的差集比较用（与文案无关，文案会随名字变）
enum class RefIssueCode {
    NodeMissing,          // 引用的节点不在流程里
    DefaultPlaceholder,   // 还是规格缺省的占位值，而它指的节点不在
    SelfRef,              // 读的是自己
    RunsLater,            // 目标在本节点之后才跑
    Unordered,            // 没有连线，只是碰巧先跑（Warning）
    TypeUnregistered,     // 目标节点的类型未登记（插件未加载？）
    FieldMissing,         // 目标没有这个输出字段
    KindMismatch,         // 种类不对（要图给了数、要数给了图……）
    KindText,             // 文本字段接数值（Warning）
    KindList,             // 多值字段接单值（Warning）
    NoOk,                 // 判定点名的节点不出「通过」
    OneSided,             // 判定规则只填了一侧
    NumberLiteral,        // 填的是数字，不是「节点.字段」
    BadShape,             // 不是「节点.字段」的写法
    TemplatePlaceholder,  // 模板占位符既不是内建的也不是「节点.字段」
    RequiredEmpty,        // 必填的引用空着
    TargetDisabled,       // 目标节点已停用，这一轮没有它的值
    Whitespace,           // 首尾有空白，运行期不 trim，对不上
    BadRows,              // PLC 分配表本身写坏了
    EmptyRuleRef,         // 20260927 ZJH ② 复查 C5：判定读前面某条规则的值，而那条规则两侧都空着
    // 20260927 ZJH ④ 条件跳过（追加在末尾，既有取值不动）
    GateUnset,            // 条件还是「总是执行」：每件都放行（提醒）
    GateValueEmpty,       // 等于 / 不等于的比较值没填
    GateTextTruth,        // 文字字段配了「为真 / 为假」：判不了真假
    JoinReadsBranch,      // 汇合后的节点读了某个条件管着的节点：那个条件不放行时读不到
    GateStarvesOutput,    // 孤门（没有同源兄弟条件）管着 PLC 写 / 发送结果 / 全部判定：它不放行的件没人接（提醒）
    JudgeDisabled         // 判定停用：工位每件判不合格（提醒）
};

struct RefIssue {
    QString       strNode;          // 持有这个引用的节点
    QString       strKey;           // 参数键（判定「只填一侧」挂在空着的那一侧）
    RefIssueLevel level = RefIssueLevel::Error;
    RefIssueCode  code = RefIssueCode::NodeMissing;
    QString       strTargetNode;    // 被引用的节点（没有时为空）
    QString       strTargetField;   // 被引用的字段（整节点引用时为空）
    QString       strText;          // 给人看的一句话（不含持有者名，调用方自己拼）
    // 20260927 ZJH ② 复查 R2（K3）：没有目标的写法问题（模板坏占位符、列表 / PLC 表里写法不对的项）出问题的那一项原文。
    // 进身份：同一键上已有一条坏项时，再添一条不同的坏项要算新引入（原先两条身份相同，闸与留痕都当「原来就有」）
    QString       strItem;
};

// 20260927 ZJH 整份流程体检。strOnly 非空时只查这一个节点持有的引用（属性面板用），拓扑与目标仍按整份流程判
QVector<RefIssue> checkNodeRefs(const Flow& flow, const ToolRegistry& registry, const QString& strOnly = QString());

// 20260927 ZJH 同一个问题的身份（差集比较用）：持有者、键、种类、目标。名字空间由调用方保证一致
QString refIssueIdentity(const RefIssue& issue);

// 20260927 ZJH ② 复查 C2/C8：vecAfter 里的**错误**中，vecBefore 里没有「同一身份的错误」的那些（新引入的错误）。
// before 里的提示不当底：持有者停用时它的问题全降成提示，勾回启用后同一问题升成错误——那必须算新引入，
// 原先按身份不分级别比，勾回一个停用节点就能不经确认把错误带上线。名字空间由调用方先对齐
QVector<RefIssue> newRefErrors(const QVector<RefIssue>& vecBefore, const QVector<RefIssue>& vecAfter);

// 20260927 ZJH ② 复查 R3：待应用流程相对方案现行流程**新引入**的引用错误（应用前确认与应用留痕用）。
// 方案现行流程先按改名映射（方案名 → 草稿名）**整份改写**——节点名、连线、各节点参数里的引用（与画布改名同一个
// rewriteNodeRefs，按有效值）——再体检，与待应用流程的体检结果求 newRefErrors。
// 原先只把问题的持有者 / 目标两个名字换成草稿名，出问题那一项的原文（R2 的 K3 把它并进了身份）还是方案名：
// 给一个本来就写坏的项（如 PLC 表 key「卡尺.」）所在的节点改名后，老问题被当成新问题多问一次
QVector<RefIssue> newRefErrorsAgainstLive(const Flow& flowLive, const NodeNameMap& mapLiveToCur, const Flow& flowToApply,
                                          const ToolRegistry& registry);

// 20260927 ZJH 给人看的一整句：「持有者」参数中文名：文案。参数名取规格里的 strLabel（没有就用键名）。
// 面板、应用前确认、装载日志共用这一处，说法一致
QString describeRefIssue(const RefIssue& issue, const Flow& flow, const ToolRegistry& registry);

// 20260927 ZJH 装载后留痕用：一个工位的全部引用问题，每条一行「工位：描述（错误 / 提醒）」。
// 文案刻意不用「node X 状态:」句式——节点健康闸门的正则认那个句式，撞上会误判
QStringList refIssueLogLines(const QString& strStation, const Flow& flow, const ToolRegistry& registry);

}   // namespace quartz::vision
