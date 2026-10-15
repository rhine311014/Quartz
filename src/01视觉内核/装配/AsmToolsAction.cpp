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

AsmActionTool::AsmActionTool(std::shared_ptr<AsmRuntimeDirectory> pDir) : m_pDir(std::move(pDir)) {}

QString AsmActionTool::typeName() const { return QLatin1String(kTypeAction); }
QString AsmActionTool::displayName() const { return QStringLiteral("动作"); }       // 20261010 ZJH 显示名（插件同款，界面按 Tools 上下文译）
QString AsmActionTool::category() const { return QStringLiteral("装配"); }        // 20261010 ZJH 类别

const QVector<abi::ParamSpec>& AsmActionTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = [] {
        abi::ParamSpec act;   // 20261010 ZJH 本轮动作：枚举（越界值在校验里就被拒——坏命令不会被钳成「全流程」）
        act.strKey = QStringLiteral("action");
        act.strLabel = QStringLiteral("本轮动作");
        act.tier = abi::ParamTier::Expert;
        act.strGroup = QStringLiteral("动作");
        act.type = abi::ParamType::Enum;
        act.varDefault = 0;
        act.lstEnumText = {QStringLiteral("无"), QStringLiteral("拍目标"), QStringLiteral("拍对象"), QStringLiteral("计算"), QStringLiteral("复检"), QStringLiteral("全流程"),
                           QStringLiteral("标定"), QStringLiteral("拾取示教"), QStringLiteral("拾取")};   // 20261011 ZJH Q2a-T5 动作 6；20261013 ZJH Q9c-T3 动作 7 / 8
        for (int n = 0; n <= kAsmMaxAction; ++n) act.lstEnumValue << n;   // 20261013 ZJH Q9c-T3 值 = 0…上限（与文字一一对应，上限一处定）
        act.strTip = QStringLiteral("触发中枢每次触发都临时改它（跑完自动恢复）；IO 沿直接触发时用这里存着的值");
        abi::ParamSpec src;   // 20261010 ZJH 来源：中枢临时写，界面不显示
        src.strKey = QStringLiteral("source");
        src.strLabel = QStringLiteral("来源");
        src.tier = abi::ParamTier::Hidden;
        src.strGroup = QStringLiteral("动作");
        src.type = abi::ParamType::Enum;
        src.varDefault = 0;
        src.lstEnumText = {QStringLiteral("软触发"), QStringLiteral("手动"), QStringLiteral("PLC"), QStringLiteral("IO"), QStringLiteral("机器人")};
        src.lstEnumValue = {0, 1, 2, 3, 4};
        return QVector<abi::ParamSpec>{act, src};
    }();
    return s_vec;   // 20261010 ZJH 返回
}

QVector<abi::FieldDesc> AsmActionTool::outputFields() const {
    QVector<abi::FieldDesc> vec;   // 20261010 ZJH 输出
    vec << field("action", QStringLiteral("动作号"), QMetaType::Int) << field("actionName", QStringLiteral("动作"), QMetaType::QString);
    for (AsmSection s : kSections) vec << field(sectionField(s).toLatin1().constData(), sectionField(s), QMetaType::Bool);   // 20261010 ZJH 各段布尔（20261011 ZJH Q2a-T5 六段）
    vec << field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool) << field("err", QStringLiteral("错误码"), QMetaType::Int);
    return vec;   // 20261010 ZJH 返回
}

bool AsmActionTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261010 ZJH 副本上校验（填缺省；枚举越界拒绝）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_nAction = checked.value(QStringLiteral("action")).toInt();   // 20261010 ZJH 动作
    m_nSource = checked.value(QStringLiteral("source")).toInt();   // 20261010 ZJH 来源
    return true;   // 20261010 ZJH 成功
}

abi::ToolStatus AsmActionTool::run(abi::ToolContext& ctx) {
    AsmAction eAction = AsmAction::None;                            // 20261010 ZJH 本轮动作
    const bool bValid = actionFromInt(m_nAction, &eAction);         // 20261010 ZJH 0 不是可下发的动作
    AsmSource eSource = AsmSource::Unknown;                         // 20261010 ZJH 来源
    sourceFromInt(m_nSource, &eSource);
    abi::ResultTable& t = ctx.table();                              // 20261010 ZJH 结果表
    t.setScalar(ctx.strNode, QStringLiteral("action"), {m_nAction});
    t.setScalar(ctx.strNode, QStringLiteral("actionName"), {actionText(bValid ? eAction : AsmAction::None)});
    // 20261010 ZJH 各段布尔：没有有效动作时全假（门全关，这一轮什么都不做）
    for (AsmSection s : kSections) t.setScalar(ctx.strNode, sectionField(s), {bValid && sectionRuns(s, eAction)});
    t.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bValid});
    t.setScalar(ctx.strNode, QStringLiteral("err"), {bValid ? 0 : static_cast<int>(AsmErr::UnknownCommand)});
    // 20261010 ZJH 服务：按工位名取运行时（工步追踪要知道这一轮是哪个动作）；取不到 = 没经装配器装配
    const std::shared_ptr<AsmRuntime> pRt = m_pDir ? m_pDir->runtime(ctx.pRun->strStation) : nullptr;
    if (!pRt) {
        ctx.strError = QCoreApplication::translate("AsmToolsAction", "装配工位「%1」没有运行时（没有经装配器装配）").arg(ctx.pRun->strStation);
        return abi::ToolStatus::ConfigError;
    }
    // 20261010 ZJH 评审 C1：只有装配工位运行器跑的这一轮才记进工步追踪（编辑区试跑不留假记录；后面的工步会拒绝执行）
    if (pRt->isProductionCall(ctx.pRun->nRunSeq, ctx.strNode))
        pRt->noteAction(ctx.pRun->nRunSeq, bValid ? eAction : AsmAction::None, eSource);   // 20261010 ZJH 记一笔
    if (!bValid) ctx.strError = QCoreApplication::translate("AsmToolsAction", "本轮没有动作（动作号 %1），各段都不跑").arg(m_nAction);   // 20261010 ZJH 说明（不算失败）
    return abi::ToolStatus::Ok;   // 20261010 ZJH 头节点本身总是跑成；判不判 NG 看 ok
}

void AsmActionTool::save(QJsonObject& o) const {
    o.insert(QStringLiteral("action"), m_nAction);   // 20261010 ZJH 动作
    o.insert(QStringLiteral("source"), m_nSource);   // 20261010 ZJH 来源
}

void AsmActionTool::load(const QJsonObject& o) {
    m_nAction = o.value(QStringLiteral("action")).toInt();   // 20261010 ZJH 动作
    m_nSource = o.value(QStringLiteral("source")).toInt();   // 20261010 ZJH 来源
}

}   // namespace quartz::assembly
