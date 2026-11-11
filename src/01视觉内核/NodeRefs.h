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

class ToolRegistry;   // 20260927 ZJH ②：按有效值改写 / 查引用时要取规格缺省（只用指针，不拉头文件）

// 20260925 ZJH 一个参数里装的引用是什么格式
enum class NodeRefFormat {
    FieldRefList,   // 「名.字段」，可逗号分隔多个（imageFrom 的多键形式）
    BareName,       // 整个值就是一个节点名（nodeA / nodeB）
    NameList,       // 节点名列表，分号分隔（判定 useNodes）
    FieldRef,       // 单个「名.字段」（判定规则左右字段）；不是这个形状（比如填的是数字）就原样
    Template,       // 文本里的 {名.字段} 占位符（发送结果模板）；内建占位符 {station} 等没有点号，天然不受影响
    JsonRowsKey,    // JSON 数组，每个对象的 "key" 是「名.字段」（PLC 写分配表）
    JsonRowsExpr,   // 20260929 ZJH P5c：JSON 数组，每个对象的 "expr" 是表达式，里面的 {名.字段} 是引用（计算节点的规则；文字里的花括号不算）
};

// 20261031 ZJH 一条引用槽登记：哪种算子的哪个参数键存的是引用、按什么格式写
struct NodeRefSlot {
    QString       strType;   // 算子类型名；空串 = 所有类型都有这个键（输入图键）
    QString       strKey;    // 参数键
    NodeRefFormat format;    // 20261031 ZJH 这个键的值怎么解析（裸名 / 名单 / 字段 / 模板 / 表）
};

// 20260925 ZJH 全部登记。见头注：新算子带引用参数必须加在这里
const QVector<NodeRefSlot>& nodeRefSlots();

// 20260925 ZJH 旧名 → 新名
using NodeNameMap = QHash<QString, QString>;

// 20260927 ZJH ②：一个引用槽此刻的**有效值**——参数里写了取写的；没写（稀疏配方）取规格缺省（pRegistry 为空时当没写 = 空串）；
// 去模糊的 imageFrom 写成空串时算子退回「图像源.image」，这里同口径。改写、查引用、体检都经这一处，口径不会走岔
QString effectiveRefValue(const QString& strType, const abi::ParamSet& params, const QString& strKey, const ToolRegistry* pRegistry);

// 20260925 ZJH 按映射改写一个节点参数里的引用；映射外的名字原样不动。返回真的改了的参数键（可能为空）。
// 只有值真变了才写回 params——没变的键不碰，免得 JSON 这类值被"重新格式化"成等价但不同的字符串
// 20260927 ZJH ②：pRegistry 非空时按**有效值**改写——没写的引用键先按规格缺省补出来，改名碰到它才写成显式键。
// 原先只改显式写了的键：随仓库发的配方里吃图节点都没写 imageFrom，靠缺省「图像源.image」在跑，
// 把「图像源」改名之后它们全体悬空，而改名同步一个都没改到
QStringList rewriteNodeRefs(const QString& strType, abi::ParamSet& params, const NodeNameMap& mapName,
                            const ToolRegistry* pRegistry = nullptr);

// 20260925 ZJH 流程里哪些节点的参数引用了 strName（给删除前点名、改名同步用）。按流程顺序返回节点名
// 20260927 ZJH ②：pRegistry 非空时按有效值查（没写 imageFrom 的节点按缺省「图像源.image」也算引用了「图像源」）
QStringList nodesReferencing(const Flow& flow, const QString& strName, const ToolRegistry* pRegistry = nullptr);

// 20260927 ZJH ②：一个引用目标。strField 为空 = 整节点引用（BareName / NameList），否则是「节点.字段」
struct NodeRefTarget {
    QString strNode;    // 被引用的节点名
    QString strField;   // 被引用的输出字段；整节点引用时为空
};

// 20260927 ZJH ②：这个格式的值里引用了哪些「节点[.字段]」——给编辑期引用体检用。**解析与改写同一套**（同一个切分函数、
// 同一个模板正则、同样的分隔符），查和改永远不会走岔：FieldRef 按最后一个点切，不是「名.字段」形状（空、没有点）的项不算引用；
// 模板只认带点的 {名.字段}（{station} 等内建占位符没有点，天然跳过）；PLC 表 JSON 解析不了 → 空（算子自己会报）。
// 注意：形如「12.5」的值按形状也会切成 节点「12」字段「5」——要不要把它当常数，由调用方按槽位语义判（判定规则两边都必须是字段）
QVector<NodeRefTarget> refsIn(NodeRefFormat format, const QString& strValue);

// 20260927 ZJH ②：这个算子类型有哪些引用槽（类型为空的登记 = 所有类型都有，比如输入图键）。按登记顺序
QVector<NodeRefSlot> refSlotsFor(const QString& strType);

// 20261024 ZJH P2-a5（设计 P2a-11，用户 10-24 选 A）：这个格式是不是「连线」——整个值就是引用（输入图、裸节点名、节点名列表、单个「名.字段」）。
// 连线归方案：合成时取流程的、抽配方时不写；文本 / 整表里夹着引用的（发送模板、PLC 分配表、计算规则）不算，仍随配方。工作区的连线页签同一判定
bool isConnectionFormat(NodeRefFormat format);
// 20261024 ZJH P2-a5：这个算子类型的连线键（登记表里格式是连线的那些，含所有类型都有的吃图键）
QStringList connectionKeysFor(const QString& strType);
// 20261024 ZJH P2-a5（评审第二轮重要 2）：流程节点 extra 里的标记——「流程文件里这个节点的连线是重置出来的缺省，不是谁接的」。
// 老程序把配方没设定的节点按缺省重置、连 recipeUnset 一起写进流程文件；本程序写流程时摘掉 recipeUnset（配方层的），
// 节点仍靠不住时改记这个（流程层的，合成时打、写流程时留）。带它的节点合成时连线算靠不住（老配方沿用自己的）；
// 有人接线（setParam / setParams / 画布绑定改到连线键）就撤
inline constexpr char kConnResetKey[] = "connReset";

// 20260927 ZJH ②：这个格式的值拆出来的**原始项**（去首尾空白、去空项），不管是不是「名.字段」形状——给体检查写法用
//（填成数字、全角句点、只填了节点名……refsIn 会把它们跳过，这里要拿到才能报）。
// FieldRef = 整个值一项；FieldRefList / NameList 按分隔符；BareName 一项；Template = 每个 {…} 的内容；JsonRowsKey = 每行的 key
QStringList refItemsIn(NodeRefFormat format, const QString& strValue);

// 20260927 ZJH ④：一个参数槽此刻用不用——规格声明了依赖键时，依赖键的有效值要在 lstShowWhen 里（面板藏起来的槽运行期也不读）。
// 原是 NodeRefCheck.cpp 的内部函数，挪到这里给引擎的汇合检查共用：两处判据必须是同一个，否则体检不报的引擎却报（或反过来）
bool refSlotActive(const abi::ParamSpec& spec, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& params);

// 20261102 ZJH P4-4（用户 11-01 现场走查第 4 条「图片文件夹选成了文件」）：参数此刻在界面上按哪种类型摆——图像源的「图片路径」（imageFile，规格写 File）
// 在「图像来源 = 图片文件夹」（source = folder）时按 Folder 摆（选目录），其余照规格。属性表（PropertyModel::reload）与工作区路径页签共用这一处，口径不分家。
// 不写进 ParamSpec：规格是算子的静态声明，主从两端靠它算参数签名，同一个键的类型不能随别的参数漂移。params 给节点存的值或有效值都行（source 缺键 = 相机采集）
abi::ParamType effectiveParamType(const abi::ParamSpec& spec, const abi::ParamSet& params);

// 20261111 ZJH 几何运算「取卡尺的边」下拉里此刻不可选的取值：geo 是几何运算节点，strEdgeKey 是 edgeA / edgeB（对应读 nodeA / nodeB 那个节点）；
// 所选节点在流程里是卡尺、且它的量测模式（有效值：没写取规格缺省）是单边找位（pos）时，第二边（edge2）与两边中点（mid）没有数据，返回这两项；
// 其余情形（不是几何运算、键不对、没选节点、节点不在、不是卡尺、边对模式）返回空。只管「不让再选」，当前值已是这两项时不改它（运行时照报「是单边模式」）
QStringList geoCalcEdgeOffValues(const Flow& flow, const FlowNode& geo, const QString& strEdgeKey, const ToolRegistry* pRegistry);

// 20260927 ZJH ④ 条件跳过：这个节点的参数此刻引用了哪些节点（去重、按槽位顺序）。只看用着的槽（refSlotActive），
// 值按有效值（没写的键取规格缺省，去模糊的空 imageFrom 回退「图像源.image」）。引擎在 instantiate 与 applyParams 两处都重算——
// 只在建实例时算的话，热改参数之后汇合检查会拿着旧引用误报或漏报（三路评审的 BLOCKER）
QStringList referencedNodes(const QString& strType, const abi::ParamSet& params, const QVector<abi::ParamSpec>& vecSpecs);

// 20260928 ZJH ⑤b 逐个检测：带槽位与字段的引用——逐个检测区要分「读的是源节点的逐个字段（row / col…）还是节点级字段（count / found）」、
// 「读的是不是图（imageFrom）」。与 referencedNodes 同一口径（有效值、只算用着的槽、按槽位顺序），referencedNodes 就是它去重后的节点名
struct NodeRefHit {
    QString       strKey;   // 参数键（imageFrom / nodeA / rule1Left …）
    NodeRefFormat format;   // 这个槽的格式
    NodeRefTarget target;   // 引用目标；整节点引用（BareName / NameList）时 strField 为空
};
// 20261031 ZJH 带槽位键与格式的引用目标清单，逐个检测区据此分辨读的是逐个字段还是节点级字段
QVector<NodeRefHit> referencedTargets(const QString& strType, const abi::ParamSet& params, const QVector<abi::ParamSpec>& vecSpecs);

// 20260926 ZJH P3 复查 R14：结果表的键「节点.字段」（ResultTable::keyOf）在节点改名后的新键。与 renameFieldRef 同口径：
// 按**最后一个点**切、节点名整词等于 strOld 才换——节点名可以带点（「卡尺」与「卡尺.左」并存时，
// 「卡尺.左.edgePos」的节点是「卡尺.左」，改「卡尺」碰不到它）。不属于 strOld 的键返回空串
QString renamedResultKey(const QString& strKey, const QString& strOld, const QString& strNew);

// 20260928 ZJH ⑤a：**隐式的数据通道——基准**。读 ctx.hoBase（ROI / 搜索框 / 摆正跟随上游基准）的算子，带条件：依赖键的有效值在
// 取值集里才读（依赖键空 = 一直读）。连线只定执行顺序，基准沿首前驱链接力、不写在任何参数里——上游是能找到多个的实例源时，
// 跟随它的节点只按排第 1 的那个去量，其余的没量，而且没有任何引用能让体检看见。
// **新算子读 ctx.hoBase 必须来这里登记**（写进 src/06检测工具/README.md 检查清单）；TestFieldDecl 扫算子源码对账，漏登记会红
// 20260928 ZJH ⑤b P5b（R9）：同一类型可以登记多条，任一条满足就读（形状匹配「指定区域」或「示教了穴位」）
struct BaseFollowSpec {
    QString     strType;        // 算子类型名（staticTypeName）
    QString     strDependKey;   // 读不读基准取决于哪个参数；空 = 一直读
    QStringList lstWhen;        // 依赖键取这些值时才读；空（且依赖键不空）= 依赖键「有内容」就读（非空、不是空数组 []——cavities 这类列表参数）
};
const QVector<BaseFollowSpec>& baseFollowerSpecs();  // 20261031 ZJH 全部读基准的算子登记表（进程内只建一次）
// 这个节点此刻读不读基准（参数没写的键按规格缺省；pRegistry 为空时没写的键当空串）
bool followsBase(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry);
// 20261101 ZJH 与上面对称：**发基准**的算子登记（同一个结构：依赖键空 = 跑成了就发；不空 = 依赖键取这些值时才发）。
// 引擎拿它认「基准提供者」：提供者这一轮没发基准（失败 / 配置错 / 没找到），跟随它的下游不在错误位置量、按失败报真原因（用户 11-01）。
// 为什么不按「输出字段里声明了 base」认：找顶点声明了 base、却只在开了「输出基准」时才发——按声明认，它没开时失败一次就会把下游全挡下。
// 漏登记的后果是退回老行为（下游拿单位阵 / 更上游的基准照量），不会误挡；TestFieldDecl 扫算子源码对账，漏登记会红
const QVector<BaseFollowSpec>& baseProducerSpecs();
// 这个节点此刻是不是基准提供者（口径同 followsBase）
bool producesBase(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry);
// 20260928 ZJH ⑤a：实例源（形状 / 灰度 / 形变匹配）此刻会不会找到多个——numMatches 有效值 ≠ 1（0 = 找全部）。
// *pnMax 回写上限（0 = 全部）；读不出有效值（插件没加载、没有缺省）不下结论（返回假）。其余类型恒假
bool isMultiInstanceSource(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry, int* pnMax = nullptr);
// 20261012 ZJH Q5 评审 A-5：节点 strNode 这一轮的基准由谁发——沿首前驱往上，第一个启用且声明了 base 输出的节点（与引擎的基准接力同一规矩：
// 停用的、不发基准的节点只是把基准原样传下去；注册表里没有的类型不算）。到根都没有返回空串（基准恒为单位阵：参考系就是图像坐标）。
// 取样 / 一键调优据此判断「ROI 在参考系里、要这一帧的基准才换算得了」。
// 20261101 ZJH F2：「发不发」改按 producesBase 判（与引擎同口径：找顶点只有开了「输出基准」才算），工具面板「跟随：X」也用它
QString baseProducerOf(const Flow& flow, const ToolRegistry& registry, const QString& strNode);

}   // namespace quartz::vision
