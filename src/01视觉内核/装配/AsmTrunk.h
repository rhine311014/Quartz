#pragma once
// 20261010 ZJH Q1-2 主干生成与位置工位增删（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、裁定 Q1-b / Q1-d）。
// 主干 = 工艺模板「引导贴装」生成、锁定的工步序列：头节点「动作」出各段布尔（20261011 ZJH Q2a-T5 六段），每段一个条件门（复用现有条件跳过），
// 门后是本段的内置工步。一个拍照工步拍同一用途的全部位置，所以主干结构与拍照位置表的个数无关——改表只增删位置工位
#include "AssemblyDef.h"
#include "CpkConfig.h"   // 20261109 ZJH CPK 统计 P2：对位固定键与 RecordValueSpec
#include "Flow.h"
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 前置声明：只用指针与引用
struct StationDef;  // 20261031 ZJH 前置声明：工位定义
}

namespace quartz::assembly {

// 20261010 ZJH 主干节点名（界面、用例、触发中枢共用；改名 = 改方案格式）
namespace trunk {
inline const QString kAction = QStringLiteral("动作");                 // i18n: skip（节点名是数据）
inline const QString kGateTarget = QStringLiteral("门·拍目标");        // i18n: skip
inline const QString kCapTarget = QStringLiteral("拍照定位·目标");     // i18n: skip
inline const QString kGateObject = QStringLiteral("门·拍对象");        // i18n: skip
inline const QString kCapObject = QStringLiteral("拍照定位·对象");     // i18n: skip
inline const QString kGateCompute = QStringLiteral("门·计算");         // i18n: skip
// 20261011 ZJH Q2a-T3 计算段拆成五个工步（原 Q1 的「对位计算」一个节点）；节点名不能含「→」（连线比对用它作分隔）
inline const QString kPixelToWorld = QStringLiteral("像素转世界");     // i18n: skip
inline const QString kCompensate = QStringLiteral("补偿");             // i18n: skip
inline const QString kAlignSolve = QStringLiteral("对位求解");         // i18n: skip
inline const QString kJudge = QStringLiteral("超限与精度判定");        // i18n: skip
inline const QString kMotionOut = QStringLiteral("运动输出");          // i18n: skip
inline const QString kGateLoop = QStringLiteral("门·闭环");            // i18n: skip
inline const QString kLoop = QStringLiteral("闭环对位");               // i18n: skip
inline const QString kGateRecheck = QStringLiteral("门·复检");         // i18n: skip
inline const QString kRecheck = QStringLiteral("复检");                // i18n: skip
// 20261011 ZJH Q2a-T5 标定段（动作 6）：走位 → 求解 → 存
inline const QString kGateCalib = QStringLiteral("门·标定");           // i18n: skip
inline const QString kCalibWalk = QStringLiteral("标定走位");          // i18n: skip
inline const QString kCalibSolve = QStringLiteral("标定求解");         // i18n: skip
inline const QString kCalibSave = QStringLiteral("存标定");            // i18n: skip
// 20261013 ZJH Q9c-T3 拾取段（动作 7 / 8）：拍料 → 拾取求解
inline const QString kGatePick = QStringLiteral("门·拾取");            // i18n: skip
inline const QString kCapPart = QStringLiteral("拍照定位·料");         // i18n: skip
inline const QString kPickSolve = QStringLiteral("拾取求解");          // i18n: skip
}   // namespace trunk

// 20261010 ZJH 主干节点类型（内置工具的注册名 + 条件插件）
inline constexpr const char* kTypeAction = "AsmAction";
inline constexpr const char* kTypeCapture = "AsmCapture";             // 20261031 ZJH 拍照定位工步
inline constexpr const char* kTypePixelToWorld = "AsmPixelToWorld";   // 20261011 ZJH Q2a-T3 计算段五个工步
inline constexpr const char* kTypeCompensate = "AsmCompensate";       // 20261031 ZJH 补偿工步
inline constexpr const char* kTypeAlignSolve = "AsmAlignSolve";       // 20261031 ZJH 对位求解工步
inline constexpr const char* kTypeJudge = "AsmJudge";                 // 20261031 ZJH 超限与精度判定工步
inline constexpr const char* kTypeMotionOut = "AsmMotionOut";         // 20261031 ZJH 运动输出工步
inline constexpr const char* kTypeLoop = "AsmClosedLoop";             // 20261031 ZJH 闭环对位工步
inline constexpr const char* kTypeRecheck = "AsmRecheck";         // 20261031 ZJH 复检工步
inline constexpr const char* kTypeCalibWalk = "AsmCalibWalk";     // 20261011 ZJH Q2a-T5 标定段三个工步
inline constexpr const char* kTypeCalibSolve = "AsmCalibSolve";   // 20261031 ZJH 标定求解工步
inline constexpr const char* kTypeCalibSave = "AsmCalibSave";   // 20261031 ZJH 存标定工步
inline constexpr const char* kTypePick = "AsmPick";             // 20261013 ZJH Q9c-T3 拾取求解
inline constexpr const char* kTypeCondition = "Condition";      // 20261031 ZJH 段门用的条件插件类型名

// 20261010 ZJH 主干的段（每段一个门）；20261011 ZJH Q2a-T5 加标定段
enum class AsmSection : int {
    Target = 0,    // 20261010 ZJH 拍目标段
    Object = 1,    // 20261010 ZJH 拍对象段
    Compute = 2,   // 20261010 ZJH 计算段
    Loop = 3,      // 20261010 ZJH 闭环段
    Recheck = 4,   // 20261010 ZJH 复检段
    Calib = 5,     // 20261011 ZJH 标定段
    Pick = 6,      // 20261013 ZJH Q9c-T3 拾取段（动作 7 / 8；只拾取模板恒在，另两种按 sections.pick）
};
// 20261010 ZJH 这一段在这个动作里跑不跑（动作节点与阶段板共用这一张表）
bool sectionRuns(AsmSection eSection, AsmAction eAction);
// 20261010 ZJH 动作节点为这一段输出的布尔字段名（doTarget / doObject / doCompute / doLoop / doRecheck）
QString sectionField(AsmSection eSection);
// 20261011 ZJH Q2e 可选工段：这一段在这个定义里生成了没有（拍目标 / 拍对象 / 计算 / 标定段总在；闭环、复检按 def.sections）
bool sectionPresent(const AssemblyDef& def, AsmSection eSection);
// 20261011 ZJH Q2e：这个动作在这个定义里能不能发——全流程要有闭环段（复检段有就跑、没有也能发）；复检要有复检段；其余总能发。
// 不能时 *pWhy 说原因（阶段板灰按钮的悬停提示、中枢拒绝的回复都用它）
bool actionAvailable(const AssemblyDef& def, AsmAction eAction, QString* pWhy);

// 20261010 ZJH 主干清单的一项（阶段板据此排卡片）
struct AsmTrunkStep {
    QString            strNode;      // 节点名
    QString            strType;      // 节点类型
    int                nStage = 0;   // 阶段：0 = 头节点，1–4 = 来料预检 / 核心装配引导 / 机构动作与安全互锁 / 贴后质检与自补偿
    bool               bGate = false;   // 是不是门
    QVector<AsmAction> vecActions;   // 跑在哪些动作里（头节点 = 全部五个）
};
// 20261010 ZJH 主干清单（按执行顺序）
QVector<AsmTrunkStep> trunkSteps(const AssemblyDef& def);

// 20261109 ZJH CPK 统计 P2（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4「P2 定」）：对位工位每件随件落盘的固定键——
// 产品偏差 P = 超限与精度判定 dX / dY / dD（只「计算」那一件有）；复检偏差 = 复检 dX / dY / dD（每次复检）；
// 贴合残差 = 复检 dX / dY / dD 且这一件判 OK（同触发中枢的残差环）。键名见 vision::kCpkAsm*。装配器给装配工位的运行器注入（StationRunner::setFixedRecordValues）
vision::RecordValueSpecs asmRecordValueSpecs();

// 20261010 ZJH 生成主干：pOld 里同名节点的参数、位置、启用状态保留（门的参数与拍照工步的用途除外：那是结构，永远按生成的写）
vision::Flow generateTrunk(const AssemblyDef& def, const vision::Flow* pOld);
// 20261010 ZJH 结构校验：节点集合、类型、连线、门参数、拍照用途与生成结果一致；不一致返回 false 并点名
bool trunkMatches(const vision::Flow& flow, const AssemblyDef& def, QString* pWhy);
// 20261011 ZJH Q2a-T5 主干升级：方案里结构不对的装配工位主干（旧版本存的、少了新段）按生成器重生成——同名节点的参数、位置照留，
// 记审计、方案置脏；定义读不出 / 不合法的装配工位与普通工位不碰。返回升级了几个，pUpgraded 追加工位名。组合根在装配前调
int upgradeAssemblyTrunks(vision::Solution* pSol, QStringList* pUpgraded);

// 20261011 ZJH Q2e-T3 位置工位的归属键（extra 里，值 = 所属装配工位名；记录工位的归属键见 AsmSlots.h kRecordOwnerKey）
inline constexpr const char* kPositionOwnerKey = "assemblyOwner";
// 20261010 ZJH 位置工位名：「<装配工位>·<位置名>」
QString positionStationName(const QString& strAsm, const QString& strPosition);
// 20261102 ZJH 第 2 刀（评审：「位置工位名没写就按装配工位名拼」散在四处）：一个位置的位置工位名——表里写了用它，没写按 positionStationName 拼
QString positionStationOf(const QString& strAsm, const AsmPosition& pos);
// 20261010 ZJH 新建位置工位：软触发、一台相机、流程 = 图像源 → 粗定位「Mark」（未训练），extra.assemblyOwner = 所属装配工位
// 20261027 ZJH A2-a2b strLocator：空 = Mark 模板（20261102 ZJH 第 3 刀起是形状匹配 ShapeMatch，原 BvRoughLocate），corner = 找顶点（FindCorner）；定位节点都叫「Mark」（strMarkNode 不变，卡槽挂法不动）
vision::StationDef makePositionStation(const QString& strName, const QString& strCamera, const QString& strOwner, const QString& strLocator = QString());
// 20261027 ZJH A2-a2b 定位方式对应的定位节点类型（20261105 ZJH P6-1：七种——ShapeMatch / NccMatch / DeformableMatch / FindCircle / FindRect / FindCorner / Blob）
QString positionLocatorType(const QString& strLocator);
// 20261105 ZJH P6-1 这个节点类型是不是某种定位方式的定位节点（改表时只在这些之间换；现场手工换成别的类型的不动）
bool isPositionLocatorType(const QString& strType);
// 20261105 ZJH P6-1 定位节点的输出怎么读成「主点 x / y、角度、分数」（位置端口用）：键空 = 不用这一项
struct AsmLocatorOutputs {
    QString strX;              // 主点 x（列）的输出键
    QString strY;              // 主点 y（行）的输出键
    QString strAngle;          // 角度（度）的输出键；空 = 不出角度（按 0）
    bool    bNegateAngle = false;   // 角度要取反（HALCON 逆时针为正 → 对位库正向 θ = −φ）
    QString strScore;          // 分数的输出键；空 = 不出分数（按 0）
    QString strFound;          // 「找到」的输出键（有且为假 = 没找到）；空 = 不看
    QString strCount;          // 「个数」的输出键（有且 ≤ 0 = 没找到）；空 = 不看
};
// 20261105 ZJH P6-1 按定位节点类型给读法（匹配类读 col / row、角度取反、看 found；找圆 / Blob 只出位置；找顶点读 x / y、角度另由请求给 dir）。
// 认不得的类型交回假、*pOut 不动（端口按它自己的缺省键读）
bool asmLocatorOutputs(const QString& strType, AsmLocatorOutputs* pOut);
// 20261027 ZJH A2 评审严重 1：定位节点的初始参数——Mark 模板空（未训练）；找顶点开「输出基准」（位置工位后面挂的卡槽跟着顶点走）
abi::ParamSet positionLocatorParams(const QString& strLocator);
// 20261013 ZJH Q10a-T4 位置工位 / 记录工位的触发方式跟装配定义的相机同步：关 = 软触发；开 = 硬触发同步（带同步线的设备、线号、脉宽）
void applySyncTrigger(vision::StationDef* pSt, const AsmSyncDef& sync);

// 20261010 ZJH 改拍照位置表的结果
struct AsmTableChange {
    QStringList lstAdded;     // 新建的位置工位
    QStringList lstRemoved;   // 删掉的位置工位（只删本装配工位拥有的）
    QStringList lstKept;      // 保留的位置工位（流程原样，相机按新表）
    QStringList lstSlotsDropped;   // 20261011 ZJH Q2a-T9 位置删掉了、跟着去掉的卡槽名
};
// 20261010 ZJH 改拍照位置表：补位置工位名 → 校验 → 增删位置工位 → 写回定义 → 重生成主干；任何一步失败方案原样不动
bool applyPositionTable(vision::Solution* pSol, const QString& strAsm, const AssemblyDef& defNew, AsmTableChange* pChange, QString* pErr);
// 20261010 ZJH 评审 I2：界面改表只交位置行——其余字段（品种、平台、超限、运动、PLC）一律取方案里现行那份，再走 applyPositionTable。
// 界面手上缓存的定义可能比方案旧（期间换过品种），整份交回去会把品种悄悄写回旧值
bool applyPositionRows(vision::Solution* pSol, const QString& strAsm, const QVector<AsmPosition>& vecRows, AsmTableChange* pChange, QString* pErr);

}   // namespace quartz::assembly
