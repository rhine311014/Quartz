// 20261010 ZJH Q1-2 主干生成与位置工位增删（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4）
#include "AsmTrunk.h"
#include "LegacyLocate.h"   // 20261102 ZJH 第 3 刀 P1 vision::kLegacyBvLocateType：改表时老的 BV 粗定位也认
#include "AsmCalibCore.h"     // 20261013 ZJH Q9b 评审 B-M2：改表时基准位跟着标定来源走
#include "LocatorParams.h"    // 20261105 ZJH P6 评审 3：定位节点参数的认主与按类型暂存（与合成配方同一份）
#include "AsmSlots.h"         // 20261011 ZJH Q2a-T9：改表后对齐卡槽
#include "AsmMarkChain.h"     // 20261109 ZJH 对位 Mark 工具链：换定位方式时取数里 Mark 的角度跟着换
#include "Audit.h"            // 20261010 ZJH Q1-14：改拍照位置表记审计（与 Solution::setParam 同样在改方案的地方记）
#include "RecipeDoc.h"        // 20261026 ZJH P2-f2a：标定点位置工位打方案级标记（kSolutionScopedKey）
#include "Solution.h"         // vision::Solution（位置工位增删的作用对象）
#include "Station.h"          // vision::StationDef、isAssemblyStation
#include <QCoreApplication>   // QCoreApplication::translate：报错文字过翻译
#include <QHash>              // 20261011 ZJH Q2a 评审 C1：位置工位 → 新位置名
#include <QJsonArray>         // 20261010 ZJH 评审 C2：锁定参数清单
#include <QSet>               // 连线 / 节点集合比对
#include <algorithm>          // 20261105 ZJH P6 评审 8：std::find_if 找改表前的那一行

namespace quartz::assembly {

namespace {

// 20261010 ZJH 位置工位的归属键（只删本装配工位拥有的位置工位；20261011 ZJH Q2e-T3 键名挪到头文件 kPositionOwnerKey，新建 / 删除也认它）
const QString kOwnerKey = QString::fromLatin1(kPositionOwnerKey);

// 20261105 ZJH P6-1 审计摘要里定位方式的写法（审计照旧中文；形状匹配是缺省、不写；找顶点仍写「找顶点」同原来）
QString auditLocatorText(const QString& strLocator) {
    if (strLocator == QLatin1String(kAsmLocatorNcc)) return QStringLiteral("灰度匹配");       // i18n: skip（审计）
    if (strLocator == QLatin1String(kAsmLocatorDeform)) return QStringLiteral("形变匹配");    // i18n: skip（审计）
    if (strLocator == QLatin1String(kAsmLocatorCircle)) return QStringLiteral("找圆");        // i18n: skip（审计）
    if (strLocator == QLatin1String(kAsmLocatorRect)) return QStringLiteral("找矩形");        // i18n: skip（审计）
    if (strLocator == QLatin1String(kAsmLocatorCorner)) return QStringLiteral("找顶点");      // i18n: skip（审计）
    if (strLocator == QLatin1String(kAsmLocatorBlob)) return QStringLiteral("Blob 质心");     // i18n: skip（审计）
    return strLocator;   // 20261105 ZJH 认不得：原样
}

// 20261010 ZJH Q1-14：拍照位置表的一句话（审计用，照旧中文：裁定 P6-g）——「目标1(相机1,目标,点1)；对象1(相机1,对象,点1)」
QString tableText(const AssemblyDef& def) {
    QStringList lst;   // 20261010 ZJH 每行一段
    // 20261031 ZJH 逐行拼一段，按用途写法不同
    for (const AsmPosition& p : def.vecPositions) {
        // 20261013 ZJH Q9b 评审 B-I5：设了标定基准位的行带上它（只改基准位也整份重装、真机按新位姿走位——审计要记得下）
        const QString strBase = p.bCalibBase ? QStringLiteral(",基准(%1,%2,%3)").arg(p.axisCalibBase.dX, 0, 'f', 3).arg(p.axisCalibBase.dY, 0, 'f', 3).arg(p.axisCalibBase.dD, 0, 'f', 3)   // i18n: skip（审计照旧中文）
                                             : QString();
        // 20261012 ZJH Q9b-T2 标定点不配对、不写点号
        if (p.eRole == AsmRole::Calib) {
            lst << QStringLiteral("%1(%2,标定点%3)").arg(p.strName, p.strCamera, strBase);   // i18n: skip（审计照旧中文）
            continue;
        }
        // 20261013 ZJH Q9c-T2 料：点号是料 Mark 的序号
        if (p.eRole == AsmRole::Part) {
            lst << QStringLiteral("%1(%2,料,Mark%3%4)").arg(p.strName, p.strCamera).arg(p.nPoint).arg(strBase);   // i18n: skip（审计照旧中文）
            continue;
        }
        // 20261026 ZJH P2-g1 加目标+对象
        const QString strRole = p.eRole == AsmRole::Target      ? QStringLiteral("目标")        // i18n: skip（审计照旧中文）
                                : p.eRole == AsmRole::TargetRef ? QStringLiteral("目标+对象")   // i18n: skip（审计照旧中文）
                                                                : QStringLiteral("对象");       // i18n: skip（审计照旧中文）
        // i18n: skip（审计照旧中文；20261026 ZJH P2-g2 每次拍、P2-g3 看哪个 Mark）
        const QString strEvery = (p.bTargetEvery ? QStringLiteral(",每次拍") : QString()) + (p.strLookAt.isEmpty() ? QString() : QStringLiteral(",看%1").arg(p.strLookAt))
                                 + (p.strLocator.isEmpty() ? QString() : QStringLiteral(",") + auditLocatorText(p.strLocator));   // i18n: skip（审计照旧中文；20261027 ZJH A2-a2b；20261105 ZJH P6-1 七种）
        lst << QStringLiteral("%1(%2,%3,点%4%5%6)").arg(p.strName, p.strCamera, strRole).arg(p.nPoint).arg(strBase, strEvery);   // i18n: skip（审计照旧中文）
    }
    return lst.isEmpty() ? QStringLiteral("（空）") : lst.join(QStringLiteral("；"));   // i18n: skip（审计照旧中文）
}
// 20261010 ZJH 主干节点的标记键（界面据此认出锁定的工步）与阶段号键
const QString kTrunkKey = QStringLiteral("asmTrunk");
const QString kStageKey = QStringLiteral("asmStage");  // 20261031 ZJH 阶段号键：节点在阶段板上落哪一列

// 20261010 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261010 ZJH 写出原因
    return false;               // 20261010 ZJH 统一返回失败
}

// 20261010 ZJH 一个主干工步的生成规格
struct StepSpec {
    QString     strNode;   // 节点名
    const char* szType;    // 类型
    int         nStage;    // 阶段
    bool        bHead;     // 头节点（动作）
    bool        bGate;     // 门
    AsmSection  eSection;  // 所在段（头节点无意义）
};

// 20261010 ZJH 引导贴装的主干（按执行顺序）：头 → 各段（20261011 ZJH Q2a-T5 六段），每段「门 → 工步」
const QVector<StepSpec>& guidePlaceSpecs() {
    static const QVector<StepSpec> s_vec = {  // 20261031 ZJH 函数内静态：只初始化一次
        {trunk::kAction, kTypeAction, 0, true, false, AsmSection::Target},  // 20261031 ZJH 头节点「动作」：每轮都跑
        {trunk::kGateTarget, kTypeCondition, 2, false, true, AsmSection::Target},
        {trunk::kCapTarget, kTypeCapture, 2, false, false, AsmSection::Target},
        {trunk::kGateObject, kTypeCondition, 2, false, true, AsmSection::Object},
        {trunk::kCapObject, kTypeCapture, 2, false, false, AsmSection::Object},
        {trunk::kGateCompute, kTypeCondition, 2, false, true, AsmSection::Compute},
        {trunk::kPixelToWorld, kTypePixelToWorld, 2, false, false, AsmSection::Compute},   // 20261011 ZJH Q2a-T3 计算段：五个工步串成链
        {trunk::kCompensate, kTypeCompensate, 2, false, false, AsmSection::Compute},
        {trunk::kAlignSolve, kTypeAlignSolve, 2, false, false, AsmSection::Compute},
        {trunk::kJudge, kTypeJudge, 2, false, false, AsmSection::Compute},
        {trunk::kMotionOut, kTypeMotionOut, 2, false, false, AsmSection::Compute},
        {trunk::kGateLoop, kTypeCondition, 3, false, true, AsmSection::Loop},
        {trunk::kLoop, kTypeLoop, 3, false, false, AsmSection::Loop},
        {trunk::kGateRecheck, kTypeCondition, 4, false, true, AsmSection::Recheck},
        {trunk::kRecheck, kTypeRecheck, 4, false, false, AsmSection::Recheck},
        // 20261011 ZJH Q2a-T5 标定段（动作 6）：阶段 5 = 阶段板的「标定」列（不属于贴装四个阶段：是维护动作）
        {trunk::kGateCalib, kTypeCondition, 5, false, true, AsmSection::Calib},
        {trunk::kCalibWalk, kTypeCalibWalk, 5, false, false, AsmSection::Calib},
        {trunk::kCalibSolve, kTypeCalibSolve, 5, false, false, AsmSection::Calib},
        {trunk::kCalibSave, kTypeCalibSave, 5, false, false, AsmSection::Calib},
        // 20261013 ZJH Q9c-T3 拾取段（动作 7 / 8）：阶段 2（核心装配引导，裁定 Q9c-R11）；排在标定段之后——一轮只跑一个动作，
        // 顺序只决定门的连法；放在最后，没开拾取的老方案主干逐节点不变
        {trunk::kGatePick, kTypeCondition, 2, false, true, AsmSection::Pick},
        {trunk::kCapPart, kTypeCapture, 2, false, false, AsmSection::Pick},
        {trunk::kPickSolve, kTypePick, 2, false, false, AsmSection::Pick},
    };
    return s_vec;   // 20261010 ZJH 返回
}

// 20261010 ZJH 门的结构参数（op / source / allowNone）：同一条件源只有一个门，allowNone 免得「没放行」被判落空
abi::ParamSet gateParams(AsmSection eSection) {
    abi::ParamSet ps;                                                                              // 20261010 ZJH 新参数
    ps.set(QStringLiteral("op"), QStringLiteral("isTrue"));                                        // 20261010 ZJH 条件源为真才放行
    ps.set(QStringLiteral("source"), trunk::kAction + QLatin1Char('.') + sectionField(eSection));  // 20261010 ZJH 动作节点的段布尔
    ps.set(QStringLiteral("allowNone"), true);                                                     // 20261010 ZJH 不放行不算落空
    return ps;                                                                                     // 20261010 ZJH 返回
}

// 20261010 ZJH 拍照工步的用途（结构参数：目标段拍目标、对象段拍对象；20261013 ZJH Q9c-T3 拾取段拍料）
int captureRoleOf(AsmSection eSection) {
    if (eSection == AsmSection::Pick) return static_cast<int>(AsmRole::Part);                       // 20261013 ZJH 拾取段 → 料
    return static_cast<int>(eSection == AsmSection::Object ? AsmRole::Object : AsmRole::Target);   // 20261010 ZJH 对象段 → 对象，其余 → 目标
}

}   // namespace

bool sectionPresent(const AssemblyDef& def, AsmSection eSection);   // 20261011 ZJH 下面定义（presentSpecs 先用）

namespace {

// 20261011 ZJH Q2e 可选工段：这个定义要生成的规格（关掉的闭环段 / 复检段整段不要）——连线、主干清单、生成、结构校验都从这一张表算
QVector<StepSpec> presentSpecs(const AssemblyDef& def) {
    QVector<StepSpec> vec;   // 20261011 ZJH 结果（顺序同规格表）
    // 20261031 ZJH 按规格表顺序，跳过没生成的段
    for (const StepSpec& s : guidePlaceSpecs()) {
        if (!s.bHead && !sectionPresent(def, s.eSection)) continue;   // 20261011 ZJH 这一段没生成
        vec.push_back(s);    // 20261031 ZJH 收下这一项
    }
    return vec;              // 20261031 ZJH 交回要生成的规格
}

// 20261010 ZJH 连线：每个门的前驱 = {动作, 上一段最后一个工步}，门后接本段工步
// 20261011 ZJH Q2e：按要生成的规格表连（关掉一段时，下一段的门接到再前一段的最后一个工步上）
QVector<vision::FlowEdge> guidePlaceEdges(const QVector<StepSpec>& vecSpecs) {
    QVector<vision::FlowEdge> vec;                           // 20261010 ZJH 结果
    QString strPrevStep;                                     // 20261010 ZJH 上一段最后一个工步（第一段没有）
    // 20261031 ZJH 按规格顺序逐项连线
    for (int i = 0; i < vecSpecs.size(); ++i) {
        const StepSpec& s = vecSpecs.at(i);   // 20261010 ZJH 第 i 项
        if (s.bHead) continue;                // 20261010 ZJH 头节点没有前驱
        if (s.bGate) {                        // 20261031 ZJH 门：接动作与上一段最后一个工步
            vec.push_back(vision::FlowEdge{trunk::kAction, s.strNode});                            // 20261010 ZJH 动作 → 门（门总会求值）
            if (!strPrevStep.isEmpty()) vec.push_back(vision::FlowEdge{strPrevStep, s.strNode});   // 20261010 ZJH 上一段 → 门（只排顺序）
        } else {  // 20261031 ZJH 工步：接本段前一个节点
            vec.push_back(vision::FlowEdge{vecSpecs.at(i - 1).strNode, s.strNode});   // 20261010 ZJH 本段的门 → 工步
            strPrevStep = s.strNode;                                                  // 20261010 ZJH 记下本段最后一个工步
        }
    }
    return vec;   // 20261010 ZJH 返回
}

// 20261010 ZJH 连线 → 「from→to」集合
QSet<QString> edgeKeys(const QVector<vision::FlowEdge>& vec) {
    QSet<QString> set;   // 20261010 ZJH 结果
    for (const vision::FlowEdge& e : vec) set.insert(e.strFrom + QStringLiteral("→") + e.strTo);   // 20261010 ZJH 逐条
    return set;          // 20261010 ZJH 返回
}

}   // namespace

// 20261031 ZJH 某段在某个动作里跑不跑
bool sectionRuns(AsmSection eSection, AsmAction eAction) {
    // 20261010 ZJH 一次触发只跑一个动作（ADR 0004）：全流程 = 拍目标段 + 闭环段 + 复检段
    switch (eSection) {
    case AsmSection::Target: return eAction == AsmAction::Target || eAction == AsmAction::Full;     // 20261010 ZJH 拍目标、全流程
    case AsmSection::Object: return eAction == AsmAction::Object;                                  // 20261010 ZJH 拍对象
    case AsmSection::Compute: return eAction == AsmAction::Compute;                                // 20261010 ZJH 计算
    case AsmSection::Loop: return eAction == AsmAction::Full;                                      // 20261010 ZJH 全流程（闭环里自己拍对象、计算、下发）
    case AsmSection::Recheck: return eAction == AsmAction::Recheck || eAction == AsmAction::Full;  // 20261010 ZJH 复检、全流程
    case AsmSection::Calib: return eAction == AsmAction::Calibrate;                                // 20261011 ZJH Q2a-T5 只跑在标定
    case AsmSection::Pick: return eAction == AsmAction::PickTeach || eAction == AsmAction::Pick;   // 20261013 ZJH Q9c-T3 拾取示教、拾取
    }
    return false;   // 20261010 ZJH 越界值：不跑
}

// 20261031 ZJH 段对应的动作节点输出字段名
QString sectionField(AsmSection eSection) {
    // 20261010 ZJH 动作节点的输出字段名（门的条件源 = 动作.<它>）
    switch (eSection) {
    case AsmSection::Target: return QStringLiteral("doTarget");  // 20261031 ZJH 拍目标段
    case AsmSection::Object: return QStringLiteral("doObject");  // 20261031 ZJH 拍对象段
    case AsmSection::Compute: return QStringLiteral("doCompute");  // 20261031 ZJH 计算段
    case AsmSection::Loop: return QStringLiteral("doLoop");        // 20261031 ZJH 闭环段
    case AsmSection::Recheck: return QStringLiteral("doRecheck");  // 20261031 ZJH 复检段
    case AsmSection::Calib: return QStringLiteral("doCalib");   // 20261011 ZJH Q2a-T5 标定段
    case AsmSection::Pick: return QStringLiteral("doPick");     // 20261013 ZJH Q9c-T3 拾取段
    }
    return QString();   // 20261010 ZJH 越界值：空
}

// 20261031 ZJH 这个定义生成不生成某一段
bool sectionPresent(const AssemblyDef& def, AsmSection eSection) {
    switch (eSection) {  // 20261031 ZJH 按段查定义里的开关
    case AsmSection::Loop: return def.hasLoop();         // 20261011 ZJH 闭环段：可选；20261013 ZJH Q9c-T2 按模板问（贴装、只拾取没有）
    case AsmSection::Recheck: return def.hasRecheck();   // 20261011 ZJH 复检段：可选；20261013 ZJH Q9c-T2 按模板问（只拾取没有）
    case AsmSection::Target:  // 20261031 ZJH 拍目标段：与下两项同属核心段
    case AsmSection::Object:  // 20261031 ZJH 拍对象段：核心段
    case AsmSection::Compute: return def.hasCore();           // 20261013 ZJH Q9c-T2 只拾取没有核心段
    case AsmSection::Calib: return true;                      // 20261011 ZJH 标定段总在
    case AsmSection::Pick: return def.hasPick();              // 20261013 ZJH Q9c-T3 拾取段：只拾取恒在，另两种按开关
    }
    return true;   // 20261011 ZJH 越界值：按在算（不凭空拿掉）
}

// 20261031 ZJH 这个定义能不能发某个动作，不能时 pWhy 说原因
bool actionAvailable(const AssemblyDef& def, AsmAction eAction, QString* pWhy) {
    // 20261011 ZJH 全流程 = 拍目标 + 闭环 + 复检：没有闭环就没有「全流程」可言；复检段有就跑、没有照样能发
    // 20261013 ZJH Q9c-T2 只拾取：拍目标 / 拍对象 / 计算 / 复检 / 全流程都没有（主干里没有这几段）
    const bool bCoreAction = eAction == AsmAction::Target || eAction == AsmAction::Object || eAction == AsmAction::Compute || eAction == AsmAction::Recheck
                             || eAction == AsmAction::Full;
    if (bCoreAction && !def.hasCore()) {  // 20261031 ZJH 核心动作但工位只拾取
        if (pWhy) *pWhy = QCoreApplication::translate("AsmTrunk", "这个工位只拾取：「%1」发不了（要对位 / 贴装请在向导第 1 步选引导对位或贴装）").arg(actionText(eAction));  // 20261031 ZJH 点名动作，提示回向导改模板
        return false;                     // 20261031 ZJH 发不了
    }
    if (eAction == AsmAction::Full && !def.hasLoop()) {   // 20261013 ZJH Q9c-T2 按模板问
        if (pWhy) {                       // 20261031 ZJH 调用方要原因才写
            // 20261013 ZJH Q9c-T2 贴装不生成闭环段：加不回来，原因照实说
            *pWhy = def.strTemplate == kAsmTemplatePlace
                        ? QCoreApplication::translate("AsmTrunk", "贴装不生成闭环段（零件放下后，上看相机拍不到它）：「全流程」发不了——用「计算」给出放置位姿")
                        : QCoreApplication::translate("AsmTrunk", "这个工位没生成闭环段：「全流程」发不了——用「计算」让 PLC 自己走位，或在向导第 2 步加回闭环");
        }
        return false;  // 20261031 ZJH 发不了
    }
    // 20261013 ZJH Q9c-T3 拾取示教 / 拾取要有拾取段
    if ((eAction == AsmAction::PickTeach || eAction == AsmAction::Pick) && !def.hasPick()) {
        if (pWhy) *pWhy = QCoreApplication::translate("AsmTrunk", "这个工位没生成拾取段：「%1」发不了——在向导第 1 步按下「拾取」").arg(actionText(eAction));  // 20261031 ZJH 点名动作，提示回向导开拾取
        return false;  // 20261031 ZJH 发不了
    }
    if (eAction == AsmAction::Recheck && !def.hasRecheck()) {   // 20261013 ZJH Q9c-T2 按模板问
        if (pWhy) *pWhy = QCoreApplication::translate("AsmTrunk", "这个工位没生成复检段：「复检」发不了——在向导第 1 步勾上「复检」");  // 20261031 ZJH 提示回向导勾复检
        return false;  // 20261031 ZJH 发不了
    }
    return true;   // 20261011 ZJH 拍目标 / 拍对象 / 计算 / 标定总能发
}

// 20261031 ZJH 把方案里结构与生成器不一致的装配工位主干按生成器重生成，交回升级个数
int upgradeAssemblyTrunks(vision::Solution* pSol, QStringList* pUpgraded) {
    if (!pSol) return 0;   // 20261011 ZJH 防御
    int nUpgraded = 0;     // 20261011 ZJH 升级了几个
    for (vision::StationDef& st : pSol->stations) {     // 20261031 ZJH 逐个工位看
        if (!vision::isAssemblyStation(st)) continue;   // 20261011 ZJH 普通工位不碰
        AssemblyDef def;                                 // 20261011 ZJH 定义
        // 20261011 ZJH 读不出 / 不合法的装配工位不碰：装配器会点名拒装，重生成只会掩盖原因
        if (!assemblyDefOf(st, &def, nullptr) || !def.validate(nullptr)) continue;
        QString strWhy;                                  // 20261011 ZJH 哪里不一致（审计用）
        if (trunkMatches(st.flow, def, &strWhy)) continue;   // 20261011 ZJH 已是新结构
        st.flow = generateTrunk(def, &st.flow);          // 20261011 ZJH 按生成器重生成（同名节点的参数、位置照留）
        ++nUpgraded;  // 20261031 ZJH 计数
        if (pUpgraded) *pUpgraded << st.strName;         // 20261031 ZJH 交回升级了的工位名
        // 20261011 ZJH 记审计：改前是哪里不一致、改后与生成器一致
        foundation::Audit::record(QStringLiteral("主干升级/%1").arg(st.strName), strWhy, QStringLiteral("按生成器重生成"));   // i18n: skip（审计照旧中文）
    }
    if (nUpgraded > 0) pSol->markDirty();   // 20261011 ZJH 方案改过（随方案存盘）
    return nUpgraded;                        // 20261011 ZJH 交回
}

// 20261031 ZJH 主干工步清单：节点名、类型、阶段、是不是门、跑在哪些动作里
QVector<AsmTrunkStep> trunkSteps(const AssemblyDef& def) {
    // 20261010 ZJH Q1 只有一种模板，主干与表的个数无关；20261011 ZJH Q2e：按可选工段过滤
    QVector<AsmTrunkStep> vec;   // 20261010 ZJH 结果
    for (const StepSpec& s : presentSpecs(def)) {  // 20261031 ZJH 按要生成的规格逐项
        AsmTrunkStep st;                           // 20261010 ZJH 一项
        st.strNode = s.strNode;                    // 20261010 ZJH 节点名
        st.strType = QLatin1String(s.szType);      // 20261010 ZJH 类型
        st.nStage = s.nStage;                      // 20261010 ZJH 阶段
        st.bGate = s.bGate;                        // 20261010 ZJH 是不是门
        // 20261010 ZJH 跑在哪些动作里：头节点全部（20261011 ZJH Q2a-T5 六个），其余按段查表
        for (int a = static_cast<int>(AsmAction::Target); a <= kAsmMaxAction; ++a) {   // 20261013 ZJH Q9c-T3 上限一处定（原来写死到标定：拾取段的动作清单为空、中枢不核它）
            const AsmAction eA = static_cast<AsmAction>(a);   // 20261010 ZJH 第 a 个动作
            if (s.bHead || sectionRuns(s.eSection, eA)) st.vecActions.push_back(eA);   // 20261031 ZJH 头节点每个动作都跑，其余按段查
        }
        vec.push_back(st);   // 20261010 ZJH 收下
    }
    return vec;   // 20261010 ZJH 返回
}

// 20261109 ZJH CPK 统计 P2：对位工位每件随件落盘的固定键（见头文件）
vision::RecordValueSpecs asmRecordValueSpecs() {
    // 20261109 ZJH 产品偏差 P：判定工步只在「计算」里跑（全流程走闭环，闭环里的「最后偏差」是收敛后的余量，不是来料偏差，不记）
    // 20261109 ZJH 复检偏差：复检工步写了就记（超容差判 NG 的那一件也记——算能力要全体，不能只看合格的）
    // 20261109 ZJH 贴合残差：同一组数只在这一件判 OK 时记（同触发中枢的残差环 / A 面看板的散点）
    return {
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmDx), trunk::kJudge, QStringLiteral("dX"), false},        // 20261109 ZJH 产品偏差 ΔX
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmDy), trunk::kJudge, QStringLiteral("dY"), false},        // 20261109 ZJH 产品偏差 ΔY
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmDtheta), trunk::kJudge, QStringLiteral("dD"), false},    // 20261109 ZJH 产品偏差 Δθ
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmRckDx), trunk::kRecheck, QStringLiteral("dX"), false},   // 20261109 ZJH 复检偏差 X
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmRckDy), trunk::kRecheck, QStringLiteral("dY"), false},   // 20261109 ZJH 复检偏差 Y
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmRckDd), trunk::kRecheck, QStringLiteral("dD"), false},   // 20261109 ZJH 复检偏差 D
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmResX), trunk::kRecheck, QStringLiteral("dX"), true},     // 20261109 ZJH 贴合残差 X（只 OK 件）
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmResY), trunk::kRecheck, QStringLiteral("dY"), true},     // 20261109 ZJH 贴合残差 Y
        vision::RecordValueSpec{QLatin1String(vision::kCpkAsmResTheta), trunk::kRecheck, QStringLiteral("dD"), true},   // 20261109 ZJH 贴合残差 θ
    };
}

// 20261031 ZJH 按定义生成主干流程，pOld 给出时同名同类型节点的参数与位置照留
vision::Flow generateTrunk(const AssemblyDef& def, const vision::Flow* pOld) {
    // 20261010 ZJH 结构由模板定；20261011 ZJH Q2e：再按可选工段过滤
    const QVector<StepSpec> vecSpecs = presentSpecs(def);   // 20261011 ZJH 要生成的规格
    vision::Flow flow;   // 20261010 ZJH 新主干
    int nRow = 0;        // 20261010 ZJH 画布上的行号（通用画布打开装配工位时不至于叠成一团）
    // 20261031 ZJH 按规格逐项生成节点
    for (const StepSpec& s : vecSpecs) {
        vision::FlowNode node;                         // 20261010 ZJH 新节点
        node.strName = s.strNode;                      // 20261010 ZJH 名字
        node.strType = QLatin1String(s.szType);        // 20261010 ZJH 类型
        node.dPosX = 220.0 * s.nStage;                 // 20261010 ZJH 按阶段分列
        node.dPosY = 90.0 * nRow++;                    // 20261010 ZJH 按顺序分行
        // 20261010 ZJH 旧主干里同名同类型的节点：参数、位置照搬（现场调过的值不丢）
        const vision::FlowNode* pOldNode = pOld ? pOld->node(s.strNode) : nullptr;
        if (pOldNode && pOldNode->strType == node.strType) {  // 20261031 ZJH 旧主干有同名同类型的节点
            node.params = pOldNode->params;     // 20261010 ZJH 参数
            node.dPosX = pOldNode->dPosX;       // 20261010 ZJH 位置
            node.dPosY = pOldNode->dPosY;       // 20261031 ZJH 纵向位置
            node.extra = pOldNode->extra;       // 20261010 ZJH 节点 extra（界面记的东西）
        }
        // 20261010 ZJH 评审 C2：主干节点一律启用，不照搬旧的启用状态——停用的门 = 那一段永远不跑；停用的头节点 / 工步 =
        // 该跑的不跑、工位照样判 OK（中枢另有一道核对兜底）
        node.bEnabled = true;
        // 20261010 ZJH 结构参数一律按生成的写：门的三个键、拍照工步的用途
        if (s.bGate) {
            const abi::ParamSet ps = gateParams(s.eSection);   // 20261010 ZJH 门参数
            for (const QString& strKey : ps.keys()) node.params.set(strKey, ps.value(strKey));  // 20261031 ZJH 逐键写成生成的值
        }
        if (node.strType == QLatin1String(kTypeCapture)) {                        // 20261031 ZJH 拍照工步：用途由所在段定
            node.params.set(QStringLiteral("role"), captureRoleOf(s.eSection));   // 20261010 ZJH 用途
        }
        // 20261010 ZJH 评审 C2：结构参数锁定（Solution::setParam / setParams 认这个标记拒改）——门整体锁，拍照工步只锁用途
        if (s.bGate) {
            node.extra.insert(QLatin1String(vision::kLockedParamsKey), QJsonArray{QStringLiteral("*")});  // 20261031 ZJH 门：参数整体锁定
        } else if (node.strType == QLatin1String(kTypeCapture)) {         // 20261031 ZJH 拍照工步：只锁用途
            node.extra.insert(QLatin1String(vision::kLockedParamsKey), QJsonArray{QStringLiteral("role")});  // 20261031 ZJH 只锁「role」一个键
        } else {  // 20261031 ZJH 其余工步
            node.extra.remove(QLatin1String(vision::kLockedParamsKey));   // 20261010 ZJH 其余工步的参数都是现场调的，不锁
        }
        node.extra.insert(kTrunkKey, true);       // 20261010 ZJH 主干标记（锁定）
        node.extra.insert(kStageKey, s.nStage);   // 20261010 ZJH 阶段号
        flow.nodes.push_back(node);               // 20261010 ZJH 收下
    }
    flow.edges = guidePlaceEdges(vecSpecs);   // 20261010 ZJH 连线按规则生成（旧的一律不要：连线是结构）
    if (pOld) flow.extra = pOld->extra;   // 20261010 ZJH 流程级 extra 照搬
    return flow;   // 20261010 ZJH 返回
}

// 20261031 ZJH 核对流程结构与生成器一致：节点、类型、连线、结构参数、启用，第一处不一致即报
bool trunkMatches(const vision::Flow& flow, const AssemblyDef& def, QString* pWhy) {
    const vision::Flow expected = generateTrunk(def, &flow);   // 20261010 ZJH 期望的结构（保留现场参数，只看结构）
    // 20261010 ZJH ① 缺节点 / 类型不对（按期望顺序报，第一处即根因）
    for (const vision::FlowNode& e : expected.nodes) {
        const vision::FlowNode* pHave = flow.node(e.strName);   // 20261010 ZJH 实际的
        if (!pHave) return fail(pWhy, QCoreApplication::translate("AsmTrunk", "主干缺节点「%1」").arg(e.strName));  // 20261031 ZJH 缺节点
        if (pHave->strType != e.strType) {                      // 20261031 ZJH 节点在但类型不对
            return fail(pWhy, QCoreApplication::translate("AsmTrunk", "主干节点「%1」的类型是 %2，应当是 %3").arg(e.strName, pHave->strType, e.strType));  // 20261031 ZJH 点名节点与两种类型
        }
    }
    // 20261010 ZJH ② 多出来的节点（Q1 的主干不能加节点；卡槽在 Q2）
    for (const vision::FlowNode& h : flow.nodes) {
        if (!expected.node(h.strName)) {  // 20261031 ZJH 期望里没有这个节点
            return fail(pWhy, QCoreApplication::translate("AsmTrunk", "主干多出节点「%1」（主干锁定，不能加节点）").arg(h.strName));  // 20261031 ZJH 主干锁定，不许加节点
        }
    }
    // 20261010 ZJH ③ 连线逐条比
    const QSet<QString> setHave = edgeKeys(flow.edges);       // 20261010 ZJH 实际
    const QSet<QString> setWant = edgeKeys(expected.edges);   // 20261010 ZJH 期望
    for (const QString& k : setWant) {                        // 20261031 ZJH 期望的每条线都要有
        if (!setHave.contains(k)) return fail(pWhy, QCoreApplication::translate("AsmTrunk", "主干缺连线「%1」").arg(k));  // 20261031 ZJH 缺线：点名
    }
    for (const QString& k : setHave) {                        // 20261031 ZJH 实际的每条线都要在期望里
        if (!setWant.contains(k)) return fail(pWhy, QCoreApplication::translate("AsmTrunk", "主干多出连线「%1」").arg(k));  // 20261031 ZJH 多线：点名
    }
    if (flow.edges.size() != expected.edges.size()) {         // 20261031 ZJH 集合一样但条数不一样
        return fail(pWhy, QCoreApplication::translate("AsmTrunk", "主干连线有重复"));   // 20261010 ZJH 集合相同但条数不同 = 重复边
    }
    // 20261010 ZJH ④ 结构参数：门的三个键、拍照用途
    for (const vision::FlowNode& e : expected.nodes) {
        const vision::FlowNode* pHave = flow.node(e.strName);   // 20261010 ZJH 实际的（上面已确认存在）
        if (e.strType == QLatin1String(kTypeCondition)) {       // 20261031 ZJH 门：逐个核三个结构参数
            for (const QString& strKey : {QStringLiteral("op"), QStringLiteral("source"), QStringLiteral("allowNone")}) {  // 20261031 ZJH 条件、条件源、允许落空
                if (pHave->params.value(strKey) != e.params.value(strKey)) {  // 20261031 ZJH 和生成的值不一样
                    return fail(pWhy, QCoreApplication::translate("AsmTrunk", "门「%1」的参数 %2 被改过").arg(e.strName, strKey));  // 20261031 ZJH 点名门与被改的键
                }
            }
        }
        // 20261010 ZJH 评审 C2：主干节点一律启用（门、头节点、工步）——停用的会让该跑的不跑
        if (!pHave->bEnabled) return fail(pWhy, QCoreApplication::translate("AsmTrunk", "主干节点「%1」被停用了（主干节点一律启用）").arg(e.strName));
        if (e.strType == QLatin1String(kTypeCapture)  // 20261031 ZJH 拍照工步的用途被改过
            && pHave->params.value(QStringLiteral("role")).toInt() != e.params.value(QStringLiteral("role")).toInt()) {
            return fail(pWhy, QCoreApplication::translate("AsmTrunk", "拍照工步「%1」的用途被改过").arg(e.strName));  // 20261031 ZJH 点名拍照工步
        }
    }
    return true;   // 20261010 ZJH 结构一致
}

// 20261031 ZJH 只换拍照位置行：其余以方案现行定义为准，再走完整的改表流程
bool applyPositionRows(vision::Solution* pSol, const QString& strAsm, const QVector<AsmPosition>& vecRows, AsmTableChange* pChange, QString* pErr) {
    const vision::StationDef* pSt = pSol ? pSol->station(strAsm) : nullptr;   // 20261010 ZJH 装配工位
    if (!pSt) return fail(pErr, QCoreApplication::translate("AsmTrunk", "工位「%1」不在方案里").arg(strAsm));  // 20261031 ZJH 装配工位不在方案里
    AssemblyDef def;   // 20261010 ZJH 方案里现行那份（品种、平台、超限、运动、PLC 都以它为准）
    if (!assemblyDefOf(*pSt, &def, pErr)) return false;   // 20261010 ZJH 不是装配工位 / 读不出
    def.vecPositions = vecRows;   // 20261010 ZJH 只换位置行
    return applyPositionTable(pSol, strAsm, def, pChange, pErr);   // 20261010 ZJH 校验 → 增删位置工位 → 写回 → 重生成主干 → 审计
}

// 20261031 ZJH 按相机同步设置写工位的触发方式
void applySyncTrigger(vision::StationDef* pSt, const AsmSyncDef& sync) {
    if (!pSt) return;  // 20261031 ZJH 防御：没有工位
    if (sync.bIo) {   // 20261013 ZJH 硬触发同步：等上膛、视觉 IO 输出打脉冲
        pSt->trigger = vision::TriggerMode::HwSync;  // 20261031 ZJH 硬触发同步
        pSt->strSyncDevice = sync.strDevice;         // 20261031 ZJH 打脉冲的 IO 设备
        pSt->nSyncLine = sync.nLine;                 // 20261031 ZJH 脉冲线号
        pSt->nSyncPulseMs = sync.nPulseMs;           // 20261031 ZJH 脉冲宽度（毫秒）
    } else {          // 20261013 ZJH 软触发（位置端口上膛再一起戳）；同步线的设置清回缺省（软触发不写这几个键）
        pSt->trigger = vision::TriggerMode::Software;  // 20261031 ZJH 软触发
        pSt->strSyncDevice.clear();                    // 20261031 ZJH 清掉同步设备
        pSt->nSyncLine = 0;  // 20261031 ZJH 线号回缺省
        pSt->nSyncPulseMs = 5;  // 20261031 ZJH 脉冲宽度回缺省 5 毫秒
    }
}

// 20261031 ZJH 位置工位名：装配工位名与位置名用间隔点连接
QString positionStationName(const QString& strAsm, const QString& strPosition) {
    return strAsm + QStringLiteral("·") + strPosition;   // 20261010 ZJH 「装配1·位置1」
}

// 20261102 ZJH 第 2 刀：一个位置的位置工位名（见头文件）
QString positionStationOf(const QString& strAsm, const AsmPosition& pos) {
    return pos.strStation.isEmpty() ? positionStationName(strAsm, pos.strName) : pos.strStation;   // 20261102 ZJH 写了用它，没写按装配工位名拼
}

// 20261031 ZJH 定位方式对应的定位节点类型
QString positionLocatorType(const QString& strLocator) {
    // 20261102 ZJH 第 3 刀 P1（U2 删 BV）：Mark 模板从 BV 粗定位换成形状匹配（三处模板一张参数页，U4）
    // 20261105 ZJH P6-1 七种定位方式（认不得的按形状匹配：读入时已经拒过，这里兜底）
    if (strLocator == QLatin1String(kAsmLocatorCorner)) return QStringLiteral("FindCorner");      // 20261027 ZJH 找顶点
    if (strLocator == QLatin1String(kAsmLocatorNcc)) return QStringLiteral("NccMatch");           // 20261105 ZJH 灰度匹配
    if (strLocator == QLatin1String(kAsmLocatorDeform)) return QStringLiteral("DeformableMatch"); // 20261105 ZJH 形变匹配
    if (strLocator == QLatin1String(kAsmLocatorCircle)) return QStringLiteral("FindCircle");      // 20261105 ZJH 找圆
    if (strLocator == QLatin1String(kAsmLocatorRect)) return QStringLiteral("FindRect");          // 20261105 ZJH 找矩形
    if (strLocator == QLatin1String(kAsmLocatorBlob)) return QStringLiteral("Blob");              // 20261105 ZJH Blob 质心
    return QStringLiteral("ShapeMatch");                                                          // 20261027 ZJH Mark 模板（形状匹配）
}

// 20261105 ZJH P6-1 见头文件
bool isPositionLocatorType(const QString& strType) {
    for (const char* psz : {"", kAsmLocatorNcc, kAsmLocatorDeform, kAsmLocatorCircle, kAsmLocatorRect, kAsmLocatorCorner, kAsmLocatorBlob}) {
        if (strType == positionLocatorType(QLatin1String(psz))) return true;   // 20261105 ZJH 七种之一
    }
    return false;
}

// 20261105 ZJH P6-1 见头文件（输出键与插件 outputs() 声明逐字对上：ShapeMatchTool / NccMatchTool / DeformableMatchTool / FindRectTool /
// FindCircleTool / BlobTool / FindCornerTool）
bool asmLocatorOutputs(const QString& strType, AsmLocatorOutputs* pOut) {
    AsmLocatorOutputs o;   // 20261105 ZJH 交回的读法
    if (strType == QLatin1String("ShapeMatch") || strType == QLatin1String("NccMatch") || strType == QLatin1String("DeformableMatch")) {
        o.strX = QStringLiteral("col");      // 20261105 ZJH 匹配类出 row / col（没有 x / y）
        o.strY = QStringLiteral("row");
        o.strAngle = QStringLiteral("angle");
        o.bNegateAngle = true;               // 20261105 ZJH HALCON 逆时针为正
        o.strScore = QStringLiteral("score");
        o.strFound = QStringLiteral("found");   // 20261105 ZJH 没找到时 found 为假（行列可能还留着上一次的数）
    } else if (strType == QLatin1String("FindRect")) {
        o.strX = QStringLiteral("col");      // 20261105 ZJH 中心
        o.strY = QStringLiteral("row");
        o.strAngle = QStringLiteral("angle");
        o.bNegateAngle = true;               // 20261105 ZJH 同 HALCON 的 phi
    } else if (strType == QLatin1String("FindCircle")) {
        o.strX = QStringLiteral("col");      // 20261105 ZJH 圆心；不出角度
        o.strY = QStringLiteral("row");
    } else if (strType == QLatin1String("Blob")) {
        o.strX = QStringLiteral("col");      // 20261105 ZJH 最大斑的中心；不出角度
        o.strY = QStringLiteral("row");
        o.strCount = QStringLiteral("count");   // 20261105 ZJH 一个斑都没有 = 没找到
    } else if (strType == QLatin1String("FindCorner")) {
        o.strX = QStringLiteral("x");        // 20261105 ZJH 找顶点自己出 x / y；角度键由请求给 dir（angle 是两边夹角）
        o.strY = QStringLiteral("y");
        o.strAngle = QStringLiteral("dir");
    } else if (strType == QLatin1String("GeoCalc")) {
        // 20261109 ZJH 对位 Mark 工具链上的几何运算（交点 / 中点）：结果点；不出角度（模板页就地看结果用）
        o.strX = QStringLiteral("col");
        o.strY = QStringLiteral("row");
    } else if (strType == QLatin1String("FitLine")) {
        // 20261109 ZJH 链上的找线：位置报起点、角度报方向（HALCON 逆时针为正，取反；模板页就地看结果用）
        o.strX = QStringLiteral("col1");
        o.strY = QStringLiteral("row1");
        o.strAngle = QStringLiteral("phi");
        o.bNegateAngle = true;
    } else if (strType == QLatin1String("Caliper")) {
        // 20261109 ZJH 链上的卡尺：位置报边 1（模板页就地看结果用）；边没找到时边 1 是 NaN（不看 count：单边模式边对数恒为 0）
        o.strX = QStringLiteral("edge1Col");
        o.strY = QStringLiteral("edge1Row");
    } else if (strType == QLatin1String("MarkPick")) {
        // 20261109 ZJH 对位 Mark 工具链的取数节点：已换成对位口径（x = 列、y = 行、角度顺时针为正），不取反；没取到 found 为假
        o.strX = QStringLiteral("x");
        o.strY = QStringLiteral("y");
        o.strAngle = QStringLiteral("angle");
        o.strFound = QStringLiteral("found");
        o.strScore = QStringLiteral("score");   // 20261109 ZJH 评审次要 9：点的来源的匹配分
    } else {
        return false;                        // 20261105 ZJH 认不得
    }
    if (pOut) *pOut = o;
    return true;
}

// 20261031 ZJH 定位方式对应的定位节点初始参数
abi::ParamSet positionLocatorParams(const QString& strLocator) {
    // 20261027 ZJH 找顶点：发基准；20261105 ZJH P6 评审 3：口径挪到视觉层（合成配方换位也用它），这里按类型取；带上认主
    abi::ParamSet ps = vision::locatorDefaultParams(positionLocatorType(strLocator));
    ps.set(QLatin1String(vision::kLocatorOfKey), positionLocatorType(strLocator));
    return ps;          // 20261031 ZJH 交回初始参数
}

// 20261031 ZJH 新建位置工位：一台相机、软触发，流程是图像源接定位节点
vision::StationDef makePositionStation(const QString& strName, const QString& strCamera, const QString& strOwner, const QString& strLocator) {
    vision::StationDef st;                                   // 20261010 ZJH 新位置工位
    st.strName = strName;                                    // 20261010 ZJH 名字
    st.lstCameras = QStringList{strCamera};                  // 20261010 ZJH 一台相机
    st.trigger = vision::TriggerMode::Software;              // 20261010 ZJH 软触发：位置端口上膛再触发
    st.nTriggerTimeoutMs = 1000;                             // 20261010 ZJH 等帧 1 s（拍照工步有自己的总超时）
    vision::FlowNode src;                                    // 20261010 ZJH 图像源
    src.strName = QStringLiteral("图像源");                   // i18n: skip（节点名是数据）
    src.strType = QStringLiteral("ImageSource");             // 20261031 ZJH 图像源类型
    src.params.set(QStringLiteral("toGray"), false);         // 20261010 ZJH 不转灰（粗定位自己处理通道；20261102 ZJH 形状匹配同样自己转灰，找顶点要原图）
    vision::FlowNode mark;                                   // 20261010 ZJH Mark 定位（粗定位，裁定 Q1-f；未训练，现场在位置工位里做模板；20261102 ZJH 第 3 刀起是形状匹配）
    mark.strName = QStringLiteral("Mark");                   // 20261031 ZJH 定位节点名（数据，不译）
    mark.strType = positionLocatorType(strLocator);          // 20261027 ZJH A2-a2b 按定位方式（缺省形状匹配；20261102 ZJH 第 3 刀前是 BV 粗定位）
    mark.params = positionLocatorParams(strLocator);         // 20261027 ZJH 评审严重 1：找顶点开「输出基准」
    mark.dPosY = 120.0;                                      // 20261010 ZJH 画布上放在图像源下面
    st.flow.nodes = {src, mark};                             // 20261010 ZJH 两个节点
    st.flow.edges = {vision::FlowEdge{src.strName, mark.strName}};   // 20261010 ZJH 图像源 → Mark
    st.extra.insert(kOwnerKey, strOwner);                    // 20261010 ZJH 归属（改表时只删自己的）
    return st;   // 20261010 ZJH 返回
}

// 20261031 ZJH 改拍照位置表：补名、卡槽跟随、校验，再增删位置工位、写回定义与主干、挂卡槽，失败整表还原
bool applyPositionTable(vision::Solution* pSol, const QString& strAsm, const AssemblyDef& defNew, AsmTableChange* pChange, QString* pErr) {
    if (!pSol) return fail(pErr, QCoreApplication::translate("AsmTrunk", "没有方案"));   // 20261010 ZJH 防御
    const vision::StationDef* pAsm = pSol->station(strAsm);   // 20261010 ZJH 装配工位
    if (!pAsm) return fail(pErr, QCoreApplication::translate("AsmTrunk", "方案里没有工位「%1」").arg(strAsm));  // 20261031 ZJH 装配工位不在方案里
    if (!vision::isAssemblyStation(*pAsm)) return fail(pErr, QCoreApplication::translate("AsmTrunk", "工位「%1」不是装配工位").arg(strAsm));  // 20261031 ZJH 不是装配工位
    // 20261010 ZJH ① 补位置工位名（界面加行时留空，按规则起名）
    AssemblyDef d = defNew;   // 20261010 ZJH 工作副本
    for (AsmPosition& p : d.vecPositions) {  // 20261031 ZJH 逐个位置补位置工位名
        if (p.strStation.trimmed().isEmpty()) p.strStation = positionStationName(strAsm, p.strName);  // 20261031 ZJH 名字留空：按规则起名
    }
    asmCalibBaseFollowSource(&d);   // 20261013 ZJH Q9b 评审 B-M2：基准位跟着标定来源走（加 / 删标定点后不留看不见的值）
    // 20261011 ZJH Q2a-T9 ①b 卡槽跟着位置工位走（评审 C1 修正：原来按位置名认，改名 / 互换名字会把卡槽丢掉或串到别的位置）：
    // 改表前的「位置名 → 位置工位」与新表的「位置工位 → 位置名」对上——位置改名、互换名字时卡槽改挂新名字（卡槽节点与参数在位置工位里，原样不动）；
    // 位置工位没了（真删了位置）才去掉，记进改动并作为告警交回界面（不因此拒绝改表）
    AssemblyDef defOld;                         // 20261011 ZJH 改表前的定义（读不出按空）
    assemblyDefOf(*pAsm, &defOld, nullptr);     // 20261031 ZJH 读改表前的定义，读不出就按空
    QHash<QString, QString> mapStationToName;   // 20261011 ZJH 新表：位置工位 → 位置名
    for (const AsmPosition& p : d.vecPositions) mapStationToName.insert(p.strStation, p.strName);  // 20261031 ZJH 新表：位置工位到位置名
    QStringList lstDropped;   // 20261011 ZJH 去掉的卡槽名
    // 20261031 ZJH 倒着扫卡槽表，删除时下标不乱
    for (qsizetype i = d.vecSlots.size() - 1; i >= 0; --i) {
        AsmSlot& s = d.vecSlots[i];                                   // 20261011 ZJH 这个卡槽
        const AsmPosition* pOld = defOld.positionNamed(s.strPosition);   // 20261011 ZJH 改表前这个名字是哪个位置
        QString strNewName;                                           // 20261011 ZJH 它在新表里叫什么
        if (pOld) strNewName = mapStationToName.value(pOld->strStation);              // 20261011 ZJH 同一个位置工位的新名字
        else if (d.positionNamed(s.strPosition)) strNewName = s.strPosition;          // 20261011 ZJH 改表前没这个名字（调用方已按新名字给）：新表里有就留
        if (strNewName.isEmpty()) {          // 20261031 ZJH 新表里找不到它的位置
            lstDropped.prepend(s.strName);   // 20261011 ZJH 位置真删了：记下（保持卡槽表顺序）
            d.vecSlots.removeAt(i);          // 20261031 ZJH 从卡槽表里去掉
        } else {  // 20261031 ZJH 位置还在
            s.strPosition = strNewName;      // 20261011 ZJH 跟上新名字
        }
    }
    // 20261010 ZJH ② 定义本身的规则
    if (!d.validate(pErr)) return false;
    // 20261010 ZJH ③ 方案层面的规则：相机要在方案里、位置工位名不能撞别的工位
    for (const AsmPosition& p : d.vecPositions) {
        if (!pSol->cameras.contains(p.strCamera)) {                    // 20261031 ZJH 相机不在方案里
            return fail(pErr, QCoreApplication::translate("AsmTrunk", "拍照位置「%1」的相机「%2」不在方案里").arg(p.strName, p.strCamera));  // 20261031 ZJH 拒绝并点名位置与相机
        }
        const vision::StationDef* pSt = pSol->station(p.strStation);   // 20261010 ZJH 同名工位
        if (!pSt) continue;   // 20261010 ZJH 不存在：稍后新建
        // 20261010 ZJH 已存在的必须是本装配工位拥有的位置工位（别的工位、装配工位自己都不行）
        if (pSt->strName == strAsm || pSt->extra.value(kOwnerKey).toString() != strAsm) {
            return fail(pErr, QCoreApplication::translate("AsmTrunk", "位置工位「%1」已是方案里的别的工位，不属于装配工位「%2」").arg(p.strStation, strAsm));  // 20261031 ZJH 拒绝：不顶掉别人的工位
        }
    }
    // 20261010 ZJH 以下开始改方案（20261011 ZJH Q2a-T9：只有最后挂卡槽可能失败——失败就把工位整表还原，方案原样）
    AssemblyDef defBefore;                         // 20261010 ZJH Q1-14：改前的表（审计用；读不进来按空表记）
    assemblyDefOf(*pAsm, &defBefore, nullptr);                      // 20261031 ZJH 读改前定义，读不进来按空表
    const QVector<vision::StationDef> vecBackup = pSol->stations;   // 20261011 ZJH Q2a-T9 还原用
    AsmTableChange chg;   // 20261010 ZJH 改动记录
    chg.lstSlotsDropped = lstDropped;   // 20261011 ZJH Q2a-T9 跟着去掉的卡槽
    QSet<QString> setWanted;   // 20261010 ZJH 新表要的位置工位
    for (const AsmPosition& p : d.vecPositions) setWanted.insert(p.strStation);  // 20261031 ZJH 收集新表要的位置工位名
    // 20261010 ZJH ④ 删：本装配工位拥有、新表不要的（倒着删，下标不乱）
    for (qsizetype i = pSol->stations.size() - 1; i >= 0; --i) {
        const vision::StationDef& st = pSol->stations.at(i);   // 20261010 ZJH 第 i 个工位
        if (st.extra.value(kOwnerKey).toString() == strAsm && !setWanted.contains(st.strName)) {  // 20261031 ZJH 本装配工位的、新表不要的
            chg.lstRemoved.prepend(st.strName);   // 20261010 ZJH 记下（保持方案里的顺序）
            pSol->stations.removeAt(i);           // 20261010 ZJH 删
        }
    }
    // 20261010 ZJH ⑤ 增 / 保留：保留的只改相机，流程一个字节不动（现场做的模板都在里面）。20261013 ZJH Q10a-T4 触发方式跟相机同步走（新建、保留都按它）
    for (const AsmPosition& p : d.vecPositions) {
        vision::StationDef* pSt = pSol->station(p.strStation);   // 20261010 ZJH 已有的
        if (pSt) {  // 20261031 ZJH 已有的位置工位：保留
            // 20261027 ZJH A2-a2b（裁定 A2-6）：定位方式改了——定位节点换类型（名字、画布位置、连线、卡槽挂法都不动；参数回缺省，现场重调）
            if (vision::FlowNode* pMark = pSt->flow.node(p.strMarkNode)) {
                const QString strWant = positionLocatorType(p.strLocator);  // 20261031 ZJH 新定位方式对应的类型
                // 20261027 ZJH 评审次要 8：只在这两种（Mark 模板 / 找顶点）之间换——现场手工换成别的类型的定位节点不动、参数不清
                // 20261102 ZJH 第 3 刀：老的 BV 粗定位也认（装载时本已换成形状匹配，这里兜底）
                // 20261105 ZJH P6-1：七种定位方式之间都换
                const bool bKnown = isPositionLocatorType(pMark->strType) || pMark->strType == QLatin1String(vision::kLegacyBvLocateType);
                // 20261105 ZJH P6 评审 8：这一行的定位方式改表前后一样——节点类型照现在的（现场在流程编辑器里手工换的灰度 / 形变匹配等，
                // 只改触发 / 相机的一次改表不该把它换回去）；新出现的这一行、或定位方式真改了才换
                const auto itOld = std::find_if(defOld.vecPositions.cbegin(), defOld.vecPositions.cend(),
                                                [&p](const AsmPosition& q) { return q.strStation == p.strStation; });
                const bool bLocatorChanged = itOld == defOld.vecPositions.cend() || itOld->strLocator != p.strLocator;
                if (bKnown && pMark->strType != strWant && bLocatorChanged) {   // 20261031 ZJH 是认得的类型且要变
                    // 20261105 ZJH P6-3（用户 11-05 拍板的三段之一）：换走之前把这一种的参数存进「locatorStash」（按类型分），换回来原样还原——
                    // 训过的模板（参考图、模型框、掩模文件指向）不丢；存在参数里（随配方：各配方各存各的），节点认不得的键原样保留。
                    // 20261105 ZJH P6 评审 3：此刻这份参数按节点现在的类型算（配方合成时认主对不上的已当场换过位——见 RecipeDoc；
                    // 这里还对不上只能是认主没跟上手改的类型，按类型算才不把别种的参数当成要换成的那种）
                    vision::swapLocatorParams(pMark, pMark->strType, strWant);
                    pMark->strType = strWant;  // 20261031 ZJH 换成新类型
                    pMark->extra.remove(QStringLiteral("recipeUnset"));    // 20261031 ZJH 撤掉「本配方尚未设定」标记
                    // 20261109 ZJH 对位 Mark 工具链：取数里取 Mark 角度的那一项换成新类型的角度字段（找圆 / Blob 不出角度就清掉）；链上别的工具不动
                    asmMarkPickReconcile(&pSt->flow, p.strMarkNode, strWant);
                } else if (isPositionLocatorType(pMark->strType) && pMark->params.value(QLatin1String(vision::kLocatorOfKey)).toString() != pMark->strType) {
                    // 20261105 ZJH P6 评审 3：老节点补上认主、没跟上类型的认主改对（之后存的配方都带对的）
                    pMark->params.set(QLatin1String(vision::kLocatorOfKey), pMark->strType);
                }
            }
            pSt->lstCameras = QStringList{p.strCamera};   // 20261010 ZJH 相机按新表
            applySyncTrigger(pSt, d.sync);                // 20261013 ZJH Q10a-T4 软触发 / 硬触发同步
            chg.lstKept << p.strStation;                  // 20261010 ZJH 记下
        } else {  // 20261031 ZJH 没有：新建
            pSol->stations.push_back(makePositionStation(p.strStation, p.strCamera, strAsm, p.strLocator));   // 20261010 ZJH 新建（20261027 ZJH A2-a2b 按定位方式）
            applySyncTrigger(&pSol->stations.last(), d.sync);   // 20261013 ZJH Q10a-T4
            chg.lstAdded << p.strStation;                 // 20261010 ZJH 记下
            pSt = &pSol->stations.last();                 // 20261026 ZJH 下面打标记用
        }
        // 20261026 ZJH P2-f2a（裁定 P2f2-2）：标定点的位置工位方案级——标定模板与配方 / 品种无关（换配方不丢、全缺省新配方里也是训练过的）；
        // 用途改走了就摘掉标记（回到随配方）
        // 20261026 ZJH 评审重要 2：节点带「本配方尚未设定」（老方案的标定点、当前配方没训过它）时先不打——打了的话流程里存的是规格缺省，
        // 别的配方里训好的那份被静默忽略；在这个配方里训过（标记撤了）之后，下一次改表再打
        const bool bUnset = std::any_of(pSt->flow.nodes.cbegin(), pSt->flow.nodes.cend(),
                                        [](const vision::FlowNode& n) { return n.extra.value(QStringLiteral("recipeUnset")).toBool(); });
        if (p.eRole == AsmRole::Calib && !bUnset) pSt->extra.insert(QLatin1String(vision::kSolutionScopedKey), true);  // 20261031 ZJH 标定点且已设定：打方案级标记
        else if (p.eRole != AsmRole::Calib) pSt->extra.remove(QLatin1String(vision::kSolutionScopedKey));              // 20261031 ZJH 不是标定点：摘掉方案级标记
    }
    // 20261010 ZJH ⑥ 写回装配工位（上面增删改过 stations，指针重取）：定义、主干、不带相机
    vision::StationDef* pAsmNow = pSol->station(strAsm);   // 20261010 ZJH 重取
    storeAssemblyDef(pAsmNow, d);                           // 20261010 ZJH 定义
    pAsmNow->flow = generateTrunk(d, &pAsmNow->flow);       // 20261010 ZJH 主干（同名节点参数保留）
    pAsmNow->lstCameras.clear();                            // 20261010 ZJH 装配工位自己不取图
    // 20261011 ZJH Q2a-T9 ⑦ 卡槽对齐：新建的位置工位挂上、去掉的卡槽摘掉（保留的位置工位卡槽区本来就对齐，不动）
    QString strSlotErr;   // 20261011 ZJH 挂不上的原因
    if (!syncSlotStations(pSol, strAsm, d, nullptr, &strSlotErr)) {  // 20261031 ZJH 挂卡槽失败
        pSol->stations = vecBackup;   // 20261011 ZJH 还原：方案原样
        return fail(pErr, strSlotErr);                      // 20261031 ZJH 报原因，方案已还原
    }
    pSol->markDirty();                                      // 20261010 ZJH 方案改过
    // 20261010 ZJH Q1-14：记审计——改前、改后两份表（设计 §6「改表即重生成主干、增删位置工位并记审计」）。
    // 20261011 ZJH Q2e-T4 表没变不记（向导回第 1 步只改了运动 / 触发 / 工段也走这里，否则审计里全是改前改后一样的行）
    const QString strTableBefore = tableText(defBefore);   // 20261011 ZJH 改前
    const QString strTableAfter = tableText(d);            // 20261011 ZJH 改后
    if (strTableBefore != strTableAfter) {                 // 20261031 ZJH 表变了才记审计
        foundation::Audit::record(QStringLiteral("拍照位置表/%1").arg(strAsm), strTableBefore, strTableAfter);   // i18n: skip（审计照旧中文）
    }
    // 20261011 ZJH Q2a-T9 卡槽跟着位置去掉了：另记一条
    if (!lstDropped.isEmpty()) {
        foundation::Audit::record(QStringLiteral("卡槽表/%1").arg(strAsm), QStringLiteral("位置删除，去掉卡槽：%1").arg(lstDropped.join(QStringLiteral("、"))),   // i18n: skip（审计照旧中文）
                                  QStringLiteral("剩 %1 个卡槽").arg(d.vecSlots.size()));   // i18n: skip（审计照旧中文）
    }
    if (pChange) *pChange = chg;                            // 20261010 ZJH 交回改动
    return true;   // 20261010 ZJH 成功
}

}   // namespace quartz::assembly
