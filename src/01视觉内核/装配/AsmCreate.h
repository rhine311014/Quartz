#pragma once
// 20261011 ZJH Q2e-T3 新建 / 删除装配工位与向导的选项目录（设计 docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md §2、§1 表）。
// 新建、删除都是方案层事务：失败时方案一个字节不动，成功记审计。组合根那一跳（忙时拒、整份重装、重铺）在 src/10应用/AssemblyAssembler.cpp。
// 选项目录与缺省定义只收相机名 / 通道名：本模块不依赖通信层（分层规则），通道由组合根取了交进来
#include "AssemblyDef.h"   // AssemblyDef
#include "AsmTrunk.h"      // AsmTableChange
#include <QHash>         // 20261107 ZJH S2 一拍组：位置名 → 取图来源键
#include <QMap>          // 20261014 ZJH Q10c-T4 采集序列 → 问题
#include <QPair>         // 20261012 ZJH Q9a 评审 A-I2：（工位名, 定义）
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {
class Solution;
}

namespace quartz::assembly {

// 20261011 ZJH 向导里的一个选项（工艺模板、运控平台、安装方式、触发来源、运动输出）
struct AsmChoice {
    QString strId;            // 选项键（guide / recheck / pick / place；xyd / uvw / robot；fixed / follow；manual / plc / io / robot / opcua；sim / plc）  // 20261102 ZJH 触发来源去掉 bv（BV 兼容随 BV 删了）
    QString strLabel;         // 显示名（界面语言）
    bool bAvailable = true;   // 现在能不能选
    QString strWhyNot;        // 不能选的原因（哪一段提供 / 缺什么）
};

// 20261107 ZJH 对位方式（S1，用户 11-07「单相机双位置时为什么是一个对象一个目标，我的产品上有两个 mark 这样都做不了」
// 「现场会有情况是将产品对位到固定 mark 上，也有可能是将产品对到另一件上」）：新建方案框、加工位框、① 拍照位置页按「对位方式 + Mark 数」生成位置表。
// 只在界面与生成里用，不进方案文件（方案里存的是生成出来的位置表；反查 asmAlignLayoutOf 从位置表认回来）
enum class AsmAlignMode : int {
    Custom = 0,      // 20261107 ZJH 自定义：位置表是逐行手改的，认不出是下面三种之一
    Reference = 1,   // 20261107 ZJH 对基准：产品 N 个 Mark 对事先设好的图像位置（没有实物目标 Mark）——N 行「目标+对象」，只许固定安装
    Fixture = 2,     // 20261107 ZJH 对治具上的固定 Mark：N 行目标（拍一次留着）+ N 行对象
    Other = 3,       // 20261107 ZJH 对另一件：N 行目标（每次拍）+ N 行对象
};
// 20261107 ZJH 一张位置表认出来的样子：哪种方式、几个 Mark（认不出 = Custom、0）
struct AsmAlignLayout {
    AsmAlignMode eMode = AsmAlignMode::Custom;   // 20261107 ZJH 对位方式
    int nMarks = 0;                              // 20261107 ZJH Mark 数（= 点数）
};
// 20261107 ZJH 对位方式的选项目录（ref / fixture / other；不含自定义——自定义只认不选）
QVector<AsmChoice> asmAlignModeChoices();
// 20261107 ZJH 对位方式的显示名（已过翻译；Custom = 「自定义」）与悬停说明（含「一台相机看几个 Mark 时每个 Mark 框自己的搜索区」）
QString asmAlignModeText(AsmAlignMode eMode);
QString asmAlignModeTip(AsmAlignMode eMode);
// 20261107 ZJH 选项键（ref / fixture / other / custom）与反查（认不得交回假、不写输出）
QString asmAlignModeKey(AsmAlignMode eMode);
bool asmAlignModeFromKey(const QString& strKey, AsmAlignMode* pOut);
// 20261107 ZJH 这种方式最多几个 Mark：点数上限 kAsmMaxPoints 与「每个 Mark 占几行 × N ≤ kAsmMaxPositions」取小（对基准 1 行、另两种 2 行）；Custom = 0
int asmAlignMaxMarks(AsmAlignMode eMode);
// 20261107 ZJH 方式与 Mark 数合不合规矩：交回空 = 合，否则一句原因（Custom 拒「选一种」；N 越界拒并说上限与现在的数）
QString asmAlignMarksProblem(AsmAlignMode eMode, int nMarks);
// 20261107 ZJH 按「对位方式 + Mark 数 + 相机表」生成位置表（只有目标 / 对象 / 目标+对象行；标定点照旧由 addMissingCalibPoints 补）：
// 点 k（1…N）的相机 = lstCameras[(k−1) % 台数]（单相机 = 全在它上面）；对基准每个点一行「上料k」（目标+对象、固定安装）；
// 另两种每个点「目标k」「对象k」两行挨着（对另一件的目标每次拍）；位置工位名留空（建工位时按「装配名·位置名」各起一个，两个位置不共用位置工位）。
// 方式 / N 不合规矩、没有相机：交回假、*pErr 说原因、*pOut 不动
bool asmAlignPositions(AsmAlignMode eMode, int nMarks, const QStringList& lstCameras, QVector<AsmPosition>* pOut, QString* pErr);
// 20261107 ZJH 反查：一张位置表像哪种方式、几个 Mark——只看目标 / 对象 / 目标+对象行（标定点、料不算）：全是目标+对象、点号正好 1…N 各一行 = 对基准；
// 全是目标 / 对象、点 1…N 各恰好一个目标一个对象、目标全拍一次留着 = 对治具上的固定 Mark、全每次拍 = 对另一件；别的（混着、缺伴、点号跳号、没有这些行）= 自定义
AsmAlignLayout asmAlignLayoutOf(const QVector<AsmPosition>& vecPositions);
// 20261107 ZJH ① 页改对位方式 / Mark 数：按新方式重排 def 的位置表，交回新表（*pOut）。尽量保留：
//   · 同一个点同一种用途的行整行留着（位置工位、训好的 Mark、相机、安装、看哪个 Mark、定位方式、标定基准位）；对象 ↔ 目标+对象在同一个点上就地换用途（位置工位与产品 Mark 留着，
//     缺省名 对象k ↔ 上料k 跟着换，起过的名字不动）；对治具 ↔ 对另一件只换「目标从哪来」；
//   · 新加的行（新点、对基准换回来补的目标）挂这个点原来的相机，新点按表里用到的相机轮流分（单相机 = 全在它上面）；
//   · 标定点、料行原样留着（只有生产行都没了的相机，它的标定点跟着去掉）；用到目标+对象的相机整台改固定安装（目标+对象只许固定）。
// 丢的：点号大于新 N 的行、改成对基准时的目标行（它们的位置工位连训好的 Mark 与卡槽一起删）。strAsm = 装配工位名（新行的位置工位名不撞留下的行）。
// 只拾取（没有核心段）、方式 / N 不合规矩、表放不下（超过 kAsmMaxPositions）：交回假、*pErr 说原因
bool asmRelayoutPositions(const AssemblyDef& def, const QString& strAsm, AsmAlignMode eMode, int nMarks, QVector<AsmPosition>* pOut, QString* pErr);

// 20261107 ZJH S2（用户 11-07「产品上是两个 mark，不是直接拍一次就搞定了吗」）：调机「拍」的一拍组——生产时同一台相机、同一个拍照阶段的几个位置本来就只曝光一次
// （取图口按相机去重），调机 ① 页的「拍」按同一个口径分组：一组只取一次图、钉给组里每个位置工位、一步撤销。
// 位置属于哪一侧（同生产拍照阶段的分法，见 captureRole）：0 = 目标侧（目标）、1 = 对象侧（对象、目标+对象）、2 = 料、3 = 标定点
int asmShotSide(AsmRole eRole);
// 20261107 ZJH S2 分组：同一台相机（非空）+ 同一侧 + 同一种安装 + 同一个取图来源的位置算一组；相机空的各自一组。
// mapSourceKey：位置名 → 取图来源键（相机来源写 camera 或不给；读盘来源 =「种类|路径」——读同一个文件夹 / 同一张图才算同一个来源）。
// 组按表里第一次出现的顺序、组内按表序；交回每组的位置名
QVector<QStringList> asmShotGroups(const QVector<AsmPosition>& vecPositions, const QHash<QString, QString>& mapSourceKey);

// 20261011 ZJH 缺省工位名：「装配1」「装配2」…（不撞方案里任何工位名）
QString nextAssemblyName(const vision::Solution& sol);
// 20261011 ZJH Q2e-T5 同上，只给工位名（界面的向导手上没有方案对象）
QString nextAssemblyName(const QStringList& lstStations);
// 20261011 ZJH 缺省定义：第一台相机两行（目标1、对象1，点 1）；有通道时运动走 PLC（第一个通道）否则仿真；触发缺省手动（PLC 命令字关）。
// 没有相机时位置表空（向导第 1 步据此说「先加相机」）
AssemblyDef defaultAssemblyDef(const QStringList& lstCameras, const QStringList& lstChannels);
// 20261026 ZJH P2-f2a（设计 docs/superpowers/specs/2026-10-26-quartz-p2f2-calib-first-design.md 裁定 P2f2-1）：每台有目标 / 对象 / 料位置的相机缺一个标定点就补
// （点号 0、名「标定点k」第一个空着的、安装方式跟这台相机）——标定看它自己的 Mark，不借产品 Mark。表满（kAsmMaxPositions）不补。交回补了几个
int addMissingCalibPoints(AssemblyDef* pDef);
// 20261011 ZJH 新建：放一个装配工位（软触发、本机、不带相机）→ applyPositionTable（位置工位、主干、卡槽）；失败方案原样、成功记审计
bool createAssemblyStation(vision::Solution* pSol, const QString& strName, const AssemblyDef& def, AsmTableChange* pChange, QString* pErr);
// 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件，没办法像检测一样选自己的文件」）：这个装配工位名下的每个位置工位，
// 第一个图像源改读 strSource（folder / file）+ strFile——新建方案框 / 加工位框选了图片文件夹 / 单张图片时，建好之后、重装之前叫。
// strSource 空或 camera：什么都不动（缺省就是相机）。不记审计（新建那一条已记）；不是装配工位 / 来源不认得交回假、*pErr 说原因
bool setPositionImageSources(vision::Solution* pSol, const QString& strAsm, const QString& strSource, const QString& strFile, QString* pErr);
// 20261011 ZJH 删除：只认装配工位；连它拥有的位置工位、记录工位一起删（标定目录不动）；pRemoved 收删掉的工位名；成功记审计
bool removeAssemblyStation(vision::Solution* pSol, const QString& strName, QStringList* pRemoved, QString* pErr);
// 20261011 ZJH Q2e-T4 向导改设置：位置表、平台轴向、运动输出（种类 / 通道）、PLC 命令字触发（开关 / 通道）、可选工段取 def 的，
// 其余（模板、品种表与当前品种、超限、基址与轮询、仿真设置、卡槽）一律取方案现行那份——向导手上那份可能比方案旧（同评审 I2 的教训）。
// 走 applyPositionTable（位置工位增删、主干重生成、卡槽对齐、位置表变了记「拍照位置表」审计）；设置变了另记一条「装配工位设置/<名>」。失败方案原样
bool applyAssemblySettings(vision::Solution* pSol, const QString& strName, const AssemblyDef& def, AsmTableChange* pChange, QString* pErr);
// 20261011 ZJH Q2e 评审 B-I2：向导管的那些字段（同 applyAssemblySettings 的合并清单）是不是一样——一样就没有要生效的改动（不重装、产线不停）
// 20261011 ZJH Q4-T6：物理平台（stage）也归向导管
bool sameAssemblySettings(const AssemblyDef& a, const AssemblyDef& b);
// 20261011 ZJH Q4-T6 两份物理平台一样不一样（构型；UVW 构型 / 滑块 / 用到的各轴连接点与 σ / 允许转角 / 四轴门限；θXY 轴向）
bool sameStage(const align::StageParam& a, const align::StageParam& b);

// 20261011 ZJH 选项目录（设计 §1 表：后续段才有的灰掉并写明哪一段提供）
QVector<AsmChoice> asmTemplateChoices();                       // 工艺模板
// 20261013 ZJH Q9b 评审 B-M4：第 nSkipRow 行换成目标 / 对象时该给的点号——别的行里缺这个用途的伴的最小点号（有目标没对象的点给对象…）；
// 没有缺伴的给「最大点号 + 1」（不超过 8；表里还没有点给 1）；标定点给 0
int asmPairPoint(const AssemblyDef& def, int nSkipRow, AsmRole eRole);
// 20261013 ZJH Q9c-T6 工艺模板的一句话（阶段板、看板、审计共用）：「引导对位」「贴装」「拾取」，叠加的段跟在后面——「贴装 + 拾取 + 复检」
QString asmTemplateText(const AssemblyDef& def);
QVector<AsmChoice> asmPlatformChoices();                       // 运控平台
QVector<AsmChoice> asmMountChoices();                          // 安装方式
// 触发来源（PLC 要有字读写通道）；20261012 ZJH Q9a-T4 机器人请求要有文本通道；20261018 ZJH Q13e-T5 数字 I/O 要方案里有 IO 设备
QVector<AsmChoice> asmTriggerChoices(bool bHasChannels, bool bHasTextChannels = false, bool bHasIoDevices = false);
// 20261018 ZJH Q13e-T5 向导启用数字 I/O 时第一根动作线的缺省动作：有闭环段 = 全流程；没有（贴装 / 闭环关了）= 计算；只拾取 = 拾取
int asmIoDefaultAction(const AssemblyDef& def);
// 20261013 ZJH Q10a-T6 相机同步的选项（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §5）：soft 软触发并行总能选；
// io IO 硬触发同步要方案里有 IO 设备（没有就灰并说去设备窗口 IO 页加一台）
QVector<AsmChoice> asmSyncChoices(bool bHasIoDevices);
// 20261014 ZJH Q10c-T4 采集序列下拉的目录（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §6）：第一项「基本」（键空：
// 每台相机按方案参数各拍一张），其后方案里的每条序列（mapProblems：序列名 → 问题，空 = 可用）——有问题的灰并说出处；硬触发同步时除「基本」全灰（裁定 Q10c-R7）
QVector<AsmChoice> asmAcqSequenceChoices(const QMap<QString, QStringList>& mapProblems, bool bHwSync);
// 20261014 ZJH Q10c-T4 这个装配定义有哪些拍照阶段（向导「采集序列」行的阶段下拉）：有核心段 → 拍目标、拍对象；有复检段 → 复检；有拾取段 → 拾取；标定走位恒有
QVector<AsmShot> asmAcqShots(const AssemblyDef& def);
// 运动输出（PLC 要有字读写通道）；20261012 ZJH Q9a-T3 机械手（文本协议）要运控平台是机械手、方案里有文本通道
// 20261014 ZJH Q11b-T4 运动插件（厂商运动控制器）要方案里有运动设备（方案 motion.devices）
QVector<AsmChoice> asmMotionChoices(bool bHasChannels, bool bHasTextChannels = false, bool bRobotStage = false, bool bHasMotionDevices = false);

// 20261012 ZJH Q9a 评审 A-I2：文本通道一条只给一个用处（裁定 Q9a-R5 推广到跨工位）——各装配工位（工位名, 定义）的机械手运动输出、
// 机器人请求用到的文本通道两两不同。一问一答发前要丢旧、对端主动来的行要被取走，两个用处共用一条就互相抢。重复了返回 false 并点名两个用处
bool asmCheckTextChannelClaims(const QVector<QPair<QString, AssemblyDef>>& vecDefs, QString* pErr);

// 20261018 ZJH Q13e 评审 B-I4 / A-M4（设计 §7 R10）：同一台方案 IO 设备上——数字 I/O 的握手输出线只许一个写者（不能与别的装配工位的握手线 / 相机同步线、
// 塔灯、普通工位的结果输出线同一根）；数字 I/O 的动作输入线只许一个读者（不能与别的装配工位的动作线、普通工位的 IO 触发线同一根）。
// 不涉及数字 I/O 的共用（普通工位之间、塔灯与结果线之间）照旧不管——那是老方案里就有的写法。撞了返回 false 并点名设备、线号与双方
bool asmCheckIoLineClaims(const vision::Solution& sol, const QVector<QPair<QString, AssemblyDef>>& vecDefs, QString* pErr);
// 20261029 ZJH 审核 A6-6：同一套占用口径里，IO 设备 strDevice 的输出线 nLine 被谁占着（给人看的占用方，如「工位「X」的 OK 输出」「塔灯（黄）」
// 「装配工位「X」的数字 I/O「忙」」「装配工位「X」的相机同步线」；按收集顺序；没人占 = 空）。设备窗口手动写输出前用（产线在跑时拒写被占用的线）
QStringList asmIoOutputClaimants(const vision::Solution& sol, const QVector<QPair<QString, AssemblyDef>>& vecDefs, const QString& strDevice, int nLine);

}   // namespace quartz::assembly
