// 20261010 ZJH Q1-5 主干头节点「动作」（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、裁定 Q1-b）
#include "AsmToolsAction.h"
#include "AsmTrunk.h"         // sectionRuns / sectionField / kTypeAction
#include "CheckItem.h"        // abi::kFieldOk
#include "ToolContext.h"      // abi::ToolContext
#include <QCoreApplication>   // QCoreApplication::translate
#include <QMetaType>

namespace quartz::assembly {

namespace {

// 20261010 ZJH 一个输出字段的自描述
abi::FieldDesc field(const char* szName, const QString& strDisplay, int nType) {
    abi::FieldDesc f;                           // 20261010 ZJH 新字段
    f.strName = QLatin1String(szName);          // 20261010 ZJH 字段名（结果表键）
    f.strDisplay = strDisplay;                  // 20261010 ZJH 显示名
    f.nType = nType;                            // 20261010 ZJH 类型
    return f;                                   // 20261010 ZJH 返回
}

// 20261010 ZJH 各段（与主干的门一一对应；20261011 ZJH Q2a-T5 加标定段）
constexpr AsmSection kSections[] = {AsmSection::Target, AsmSection::Object, AsmSection::Compute, AsmSection::Loop, AsmSection::Recheck, AsmSection::Calib,
                                    AsmSection::Pick};   // 20261013 ZJH Q9c-T3 拾取段

}   // namespace

AsmActionTool::AsmActionTool(std::shared_ptr<AsmRuntimeDirectory> pDir) : m_pDir(std::move(pDir)) {}  // 20261031 ZJH 收下运行时目录

QString AsmActionTool::typeName() const { return QLatin1String(kTypeAction); }    // 20261031 ZJH 注册类型名
QString AsmActionTool::displayName() const { return QStringLiteral("动作"); }       // 20261010 ZJH 显示名（插件同款，界面按 Tools 上下文译）
QString AsmActionTool::category() const { return QStringLiteral("装配"); }        // 20261010 ZJH 类别

// 20261031 ZJH 参数声明：本轮动作与来源两项，首次调用时造好、之后复用
const QVector<abi::ParamSpec>& AsmActionTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = [] {  // 20261031 ZJH 函数内静态：只初始化一次
        abi::ParamSpec act;   // 20261010 ZJH 本轮动作：枚举（越界值在校验里就被拒——坏命令不会被钳成「全流程」）
        act.strKey = QStringLiteral("action");         // 20261031 ZJH 参数键，中枢下发临时参数时按它改
        act.strLabel = QStringLiteral("本轮动作");         // 20261031 ZJH 界面标签
        act.tier = abi::ParamTier::Expert;             // 20261031 ZJH 专家层：现场一般不动
        act.strGroup = QStringLiteral("动作");           // 20261031 ZJH 界面分组
        act.type = abi::ParamType::Enum;               // 20261031 ZJH 枚举类型
        act.varDefault = 0;  // 20261031 ZJH 缺省 0 = 无动作
        // 20261031 ZJH 各动作的文字，下标与动作号一一对应
        act.lstEnumText = {QStringLiteral("无"), QStringLiteral("拍目标"), QStringLiteral("拍对象"), QStringLiteral("计算"), QStringLiteral("复检"), QStringLiteral("全流程"),
                           QStringLiteral("标定"), QStringLiteral("拾取示教"), QStringLiteral("拾取")};   // 20261011 ZJH Q2a-T5 动作 6；20261013 ZJH Q9c-T3 动作 7 / 8
        for (int n = 0; n <= kAsmMaxAction; ++n) act.lstEnumValue << n;   // 20261013 ZJH Q9c-T3 值 = 0…上限（与文字一一对应，上限一处定）
        act.strTip = QStringLiteral("触发中枢每次触发都临时改它（跑完自动恢复）；IO 沿直接触发时用这里存着的值");                    // 20261031 ZJH 悬停说明
        abi::ParamSpec src;   // 20261010 ZJH 来源：中枢临时写，界面不显示
        src.strKey = QStringLiteral("source");  // 20261031 ZJH 参数键
        src.strLabel = QStringLiteral("来源");    // 20261031 ZJH 界面标签
        src.tier = abi::ParamTier::Hidden;      // 20261031 ZJH 隐藏层：界面不显示
        src.strGroup = QStringLiteral("动作");    // 20261031 ZJH 界面分组
        src.type = abi::ParamType::Enum;        // 20261031 ZJH 枚举类型
        src.varDefault = 0;                     // 20261031 ZJH 缺省 0：来源不明，界面显示为软触发
        src.lstEnumText = {QStringLiteral("软触发"), QStringLiteral("手动"), QStringLiteral("PLC"), QStringLiteral("IO"), QStringLiteral("机器人")};  // 20261031 ZJH 各来源的文字，与来源枚举一一对应
        src.lstEnumValue = {0, 1, 2, 3, 4};     // 20261031 ZJH 取值 0 到 4
        return QVector<abi::ParamSpec>{act, src};  // 20261031 ZJH 交回动作、来源两项声明
    }();
    return s_vec;   // 20261010 ZJH 返回
}

// 20261031 ZJH 输出：动作号与名、各段布尔、通过标志与错误码
QVector<abi::FieldDesc> AsmActionTool::outputFields() const {
    QVector<abi::FieldDesc> vec;   // 20261010 ZJH 输出
    vec << field("action", QStringLiteral("动作号"), QMetaType::Int) << field("actionName", QStringLiteral("动作"), QMetaType::QString);  // 20261031 ZJH 动作号与动作名
    for (AsmSection s : kSections) vec << field(sectionField(s).toLatin1().constData(), sectionField(s), QMetaType::Bool);   // 20261010 ZJH 各段布尔（20261011 ZJH Q2a-T5 六段）
    vec << field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool) << field("err", QStringLiteral("错误码"), QMetaType::Int);       // 20261031 ZJH 通过与错误码
    return vec;   // 20261010 ZJH 返回
}

// 20261031 ZJH 校验参数后收下动作与来源
bool AsmActionTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261010 ZJH 副本上校验（填缺省；枚举越界拒绝）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;  // 20261031 ZJH 校验不过原样返回假，pErr 说原因
    m_nAction = checked.value(QStringLiteral("action")).toInt();   // 20261010 ZJH 动作
    m_nSource = checked.value(QStringLiteral("source")).toInt();   // 20261010 ZJH 来源
    return true;   // 20261010 ZJH 成功
}

// 20261031 ZJH 写出本轮动作和各段开关，并把动作记进工步追踪
abi::ToolStatus AsmActionTool::run(abi::ToolContext& ctx) {
    AsmAction eAction = AsmAction::None;                            // 20261010 ZJH 本轮动作
    const bool bValid = actionFromInt(m_nAction, &eAction);         // 20261010 ZJH 0 不是可下发的动作
    AsmSource eSource = AsmSource::Unknown;                         // 20261010 ZJH 来源
    sourceFromInt(m_nSource, &eSource);  // 20261031 ZJH 认不出来源就保持不明
    abi::ResultTable& t = ctx.table();                              // 20261010 ZJH 结果表
    t.setScalar(ctx.strNode, QStringLiteral("action"), {m_nAction});  // 20261031 ZJH 动作号原样写出
    t.setScalar(ctx.strNode, QStringLiteral("actionName"), {actionText(bValid ? eAction : AsmAction::None)});  // 20261031 ZJH 动作名：无效动作按「无」显示
    // 20261010 ZJH 各段布尔：没有有效动作时全假（门全关，这一轮什么都不做）
    for (AsmSection s : kSections) t.setScalar(ctx.strNode, sectionField(s), {bValid && sectionRuns(s, eAction)});
    t.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bValid});  // 20261031 ZJH 有效动作才算通过
    t.setScalar(ctx.strNode, QStringLiteral("err"), {bValid ? 0 : static_cast<int>(AsmErr::UnknownCommand)});  // 20261031 ZJH 无效动作报未知命令
    // 20261010 ZJH 服务：按工位名取运行时（工步追踪要知道这一轮是哪个动作）；取不到 = 没经装配器装配
    const std::shared_ptr<AsmRuntime> pRt = m_pDir ? m_pDir->runtime(ctx.pRun->strStation) : nullptr;
    if (!pRt) {  // 20261031 ZJH 取不到运行时：本工位没经装配器装配
        ctx.strError = QCoreApplication::translate("AsmToolsAction", "装配工位「%1」没有运行时（没有经装配器装配）").arg(ctx.pRun->strStation);  // 20261031 ZJH 说明原因
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 返回配置错，原因已写进 strError
    }
    // 20261010 ZJH 评审 C1：只有装配工位运行器跑的这一轮才记进工步追踪（编辑区试跑不留假记录；后面的工步会拒绝执行）
    if (pRt->isProductionCall(ctx.pRun->nRunSeq, ctx.strNode))
        pRt->noteAction(ctx.pRun->nRunSeq, bValid ? eAction : AsmAction::None, eSource);   // 20261010 ZJH 记一笔
    if (!bValid) ctx.strError = QCoreApplication::translate("AsmToolsAction", "本轮没有动作（动作号 %1），各段都不跑").arg(m_nAction);   // 20261010 ZJH 说明（不算失败）
    return abi::ToolStatus::Ok;   // 20261010 ZJH 头节点本身总是跑成；判不判 NG 看 ok
}

// 20261031 ZJH 存动作与来源
void AsmActionTool::save(QJsonObject& o) const {
    o.insert(QStringLiteral("action"), m_nAction);   // 20261010 ZJH 动作
    o.insert(QStringLiteral("source"), m_nSource);   // 20261010 ZJH 来源
}

// 20261031 ZJH 读回动作与来源（下次 applyParams 再校验）
void AsmActionTool::load(const QJsonObject& o) {
    m_nAction = o.value(QStringLiteral("action")).toInt();   // 20261010 ZJH 动作
    m_nSource = o.value(QStringLiteral("source")).toInt();   // 20261010 ZJH 来源
}

}   // namespace quartz::assembly
