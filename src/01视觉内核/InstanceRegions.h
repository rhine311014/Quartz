#pragma once
// 20260928 ZJH ⑤b 逐个检测（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R2 / R5）：
// 「逐个检测区」的纯逻辑——源节点（打开了「逐个检测」的匹配）找到的每一个，哪些下游节点各跑一遍；区里有什么问题；执行顺序怎么排。
//
// 为什么是一个纯函数、而且谁都来调它：引擎（每轮 run 开头现算，Ruling ⑤b-b）、编辑期体检、字段拾取器、画布外框必须对「谁在区里」
// 给出同一个答案——体检说在、引擎却没展开（或反过来），就是 ⑤a 那种「看着对、其实只量了第一个」的静默错。
// 类型信息由调用方给（InstanceTypeInfo）：引擎手里是 FlowInstance 的算子实例，体检手里是 ToolRegistry，本函数两种都不依赖。
#include "FieldDesc.h"   // readerFieldsOf：读者看目标输出字段的视图
#include "Flow.h"
#include "NodeRefs.h"   // NodeRefHit：带槽位与字段的引用

#include <QHash>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace quartz::vision {

// 20260928 ZJH 调用方提供的类型信息（四个回调都必须给；引擎与体检各自用手里的东西实现）
struct InstanceTypeInfo {
    std::function<bool(const QString& strType)> fnDeclaresBase;                   // 这个类型声明了 base 输出（会发基准：三个匹配、位置修正）
    std::function<bool(const FlowNode& node)> fnFollowsBase;                      // 这个节点此刻读不读基准（followsBase 的有效值口径）
    std::function<QString(const FlowNode& node, const QString& strKey)> fnParam;  // 参数有效值的文字形式（没写取规格缺省）
    std::function<QVector<NodeRefHit>(const FlowNode& node)> fnRefs;              // 参数此刻引用了哪些「节点[.字段]」（只算用着的槽）
};

// 20260928 ZJH 区的问题种类（体检据此出错误 / 提醒；文案在 strText 里，前缀一律「逐个检测：」）
enum class InstanceIssueCode {
    Nested,             // 错误：区里又有节点打开了逐个检测（暂不支持逐个里再逐个）
    Overlap,            // 错误：一个节点同时跟着两个源逐个跑
    Between,            // 错误：不能逐个跑的节点夹在两个区内节点之间（排不出先后）
    MultiCycle,         // 错误：两个区互相接在对方中间，收缩后成环
    ImageOut,           // 错误：区外的节点读区里节点的图（每个一张，外面拿不到）
    OutputReads,        // 错误：区外的 PLC 写 / 发送结果读区里的字段（对外只发工位总结论，用户裁定 2）
    NotDownstream,      // 错误：区外、又不在它后面的节点经 nodeA / nodeB 读区里的节点（跑的时候还没逐个跑完）
    GateReadsSource,    // 错误：源与区之间的条件读源的逐个字段 / 区里的字段（条件不逐个判，会按第 1 个定整支）
    CannotPerInstance,  // 错误：跟着源的位置、却不能逐个跑的节点（有跨次状态 / 比单一参考 / 多图算子）
    EmptyRegion,        // 提醒：开了逐个检测，但没有节点跟着它量
    SingleMatch,        // 提醒：查找个数是 1
    SortByScore,        // 提醒：结果按分数排，同一位置每件的编号会变
    // 20261103 ZJH 原有 FixtureLimits（区内位置修正开了偏移 / 旋转上限）随位置修正算子删掉（用户 11-03）；只在内存里用、不落盘，删值不影响老数据
    FindAll,            // 提醒：查找个数 0 = 找全部，节拍与记录量随个数增加
};

// 20261031 ZJH 体检发现的一条逐个检测问题：挂在哪个节点、是错误还是提醒、怎么说
struct InstanceIssue {
    QString           strNode;       // 挂在哪个节点上
    QString           strKey;        // 哪个参数键（没有就空）
    bool              bError = true;  // 错误（区本轮不展开）/ 提醒
    InstanceIssueCode code = InstanceIssueCode::Nested;  // 20261031 ZJH 问题种类
    QString           strText;       // 给人看的话（含「怎么改」；不含持有者名，调用方自己拼——与 RefIssue 同约定，持有者自称「本节点」）
    QString           strSource;     // 相关的源节点
    // 20260930 ZJH P6h：运行期由源节点报的那一份——不带「逐个检测：」前缀、主语是持有者名。原来由 strText 按中文原文去前缀、
    // 替换「本节点」得来，界面换成英文就截不到；现在与 strText 在产生处各拼一次（见 InstanceRegions.cpp 的 addIssue）
    QString           strRuntimeText;
};

// 20261031 ZJH 一个逐个检测区：源节点与跟着它逐个跑的区内节点
struct InstanceRegion {
    QString     strSource;       // 源节点（打开了「逐个检测」的匹配）
    QStringList lstMembers;      // 区内节点（按传入的拓扑序）
    bool        bValid = true;   // 有错误 → 运行期不展开，按今天逐节点跑（Ruling ⑤b-c）
    QString     strFirstError;   // 不展开时源节点报的原因（第一条错误的原文）
};

// 20261031 ZJH 整条流程的逐个检测区计算结果：各区、执行顺序与体检问题
struct InstanceRegions {
    QVector<InstanceRegion> vecRegions;   // 每个源一个（含不合法的），按拓扑序
    QHash<QString, QString> mapRegionOf;  // **合法区**的区内节点 → 源（不合法的区运行期不展开，字段照原声明看）
    QStringList             lstOrder;     // 执行顺序：每个合法区收缩成一点后的拓扑序再展开；没有合法区时 = 传入的拓扑序（逐字不变）
    QVector<InstanceIssue>  vecIssues;    // 体检用
    // 源节点的区（没有返回空指针）
    const InstanceRegion* regionOf(const QString& strSource) const;
};

// 20260928 ZJH 源类型：三个匹配（找得到多个的实例源）
bool isInstanceSourceType(const QString& strType);

// 20260928 ZJH 可逐个跑的类型（**正向登记**，Ruling ⑤b-a：新算子不登记就不会被逐个跑，更不会每帧写 N 次 PLC）
enum class PerInstanceClass {
    Unknown,    // 没登记（第三方 / 新加的算子）：不逐个跑
    Eligible,   // 可以逐个跑（测量、定位、图像处理）
    Consumer,   // 在外面用区的结果：判定、条件、PLC 读 / 写、发送结果、图像源——不逐个跑也不报错
    Cannot,     // 不能逐个跑：比单一参考的差分比对、多图算子；跟着源的位置时报错
};
PerInstanceClass perInstanceClassOf(const QString& strType);  // 20261031 ZJH 查一个算子类型的逐个分类，没登记的返回 Unknown
// 这个节点此刻能不能逐个跑。*pstrWhy 回写不能的原因（Consumer / Unknown 时为空——它们本就在外面用）。
// 预处理带条件：帧平均 ≥ 2 有跨次状态（会把 N 个当 N 帧攒），不能逐个跑
bool canRunPerInstance(const FlowNode& node, const InstanceTypeInfo& info, QString* pstrWhy);

// 20260928 ZJH R5 源的「第 i 个视图」：标量字段 ← 逐个列表字段（区内节点按节点名读源的 row / col / angle 时拿到第 i 个）。
// base（坐标系）← bases（六元组）也在表里；没有列表的标量（count / found…）不在表里——守护用例两个方向对账
const QVector<QPair<QString, QString>>& instanceViewFields(const QString& strType);
// 源的节点级字段（与个无关）：视图不改它们
const QStringList& instanceNodeLevelFields();

// 20260928 ZJH 主函数。lstTopo = Flow::topoOrder 的结果（调用方已有就传进来，不重算）
InstanceRegions computeInstanceRegions(const Flow& flow, const QStringList& lstTopo, const InstanceTypeInfo& info);

// 20260928 ZJH R8 字段视图按读者分：目标在**合法区**里、读者不在同一个区 → 目标的单值字段按「多值·逐个」看（each 轴，元素类型取原声明，
// 显示名加「（逐个）」），另多一个 oks（通过（逐个））；图 / 坐标系、保留字段（ok…）、本来就是列表的照原样。
// 读者与目标同区（含区内读源——源不在区里，源的标量在区内是「这一个的」）或目标不在区里 → 原声明。体检与拾取器共用这一处
QVector<abi::FieldDesc> readerFieldsOf(const InstanceRegions& regions, const QString& strReader, const QString& strTarget,
                                       const QVector<abi::FieldDesc>& vecDeclared);

class ToolRegistry;  // 20261031 ZJH 前置声明，下面几个函数只用它的指针或引用
// 20260928 ZJH ⑤b P6（R9 / R11）：示教的穴位数——cavities 参数（JSON [{r,c}]）里有 r / c 的元素个数（与算子的解析同口径：缺坐标的不认）；空 / 坏 JSON = 0
int cavityCountOf(const QString& strJson);
// 20260928 ZJH ⑤b P6（R11）：模型指纹——决定「找到的件落在哪」的参数（参考图、模型文件、模型区域、训练计数；形状匹配另加模板列表与原点偏移；
// 形变匹配另加模式）的有效值摘要。示教穴位时存进 cavityFp；与现值对不上 = 穴位是按旧模型示教的（体检提醒）。不是三个匹配返回空
// 20261029 ZJH 全仓审核 A2-8：模型区域是 QVariantMap，原来取 toString 得空串、拖了区域指纹不变——复合值改为紧凑 JSON（键序稳定）再拼
// 20261112 ZJH 走查三：形状匹配的指纹只算「决定件位置」的内容——每份**已训练**的模板（有参考图）的参考图 + 模型框 + 原点，再加模型文件与重训计数；
// 模板的名字、启停、单模板与「只有第 0 份且内容相同的清单」两种写法都不进指纹（原来整串 templates 进去，单模板加第二份 / 改名 / 启停都误报「模型改过」）。
// 没训练的份（没有参考图）不参与。灰度 / 形变匹配不变
QString cavityModelFingerprint(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry);
// 20261029 ZJH 全仓审核 A2-8：存的指纹 strStored 与现值对不对得上（体检与「穴位」页的过期判定都走它，不再直接比 cavityModelFingerprint）。
// 新算法对得上，或 10-29 之前的老算法（复合值取空串）对得上，都算没过期——老指纹里模型区域那一段本来就是空的，比不了它，
// 不能因为换了算法把已示教的穴位一次性全报「模型改过」
// 20261112 ZJH 走查三：再认 10-29 起存的 V1（整串 templates 进指纹）——内容没变（连名字、启停都没动）就不算过期；三代算法依次试，现行的先
bool cavityFingerprintMatches(const QString& strStored, const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry);
// 20261029 ZJH 全仓审核 A2-8：把流程里按老算法存的穴位指纹（老算法对得上、新算法对不上）换成新算法的，返回换了几个。
// 装载方案 / 配方时调（loadSolutionFile）：以装载这一刻的模型区域为准，之后再拖区域就查得出。老算法也对不上的（真过期）不碰，留给体检报
int upgradeLegacyCavityFingerprints(Flow& flow, const ToolRegistry* pRegistry);
// 20260928 ZJH ⑤b P6（R11）：穴位改动的审计摘要——「6 个穴」→「5 个穴（删 3 号）」；示教 / 清空 / 加 / 改位置各有说法（整段 JSON 进审计看不懂）
struct CavityChange {
    QString strFrom;   // 改之前（「6 个穴」）
    QString strTo;     // 改之后（「5 个穴（删 3 号）」）
};
CavityChange cavityChangeSummary(const QString& strOldJson, const QString& strNewJson);  // 20261031 ZJH 由前后两份穴位 JSON 生成审计用的改动摘要

// 20260928 ZJH 体检 / 拾取器 / 画布 / 用例用：按 ToolRegistry 取类型信息（参数有效值按规格缺省补齐）。
// 返回的回调按指针捕获 registry——registry 必须比返回值活得久（它们都是在同一个函数里现用现丢）
InstanceTypeInfo instanceTypeInfoFor(const ToolRegistry& registry);

}   // namespace quartz::vision
