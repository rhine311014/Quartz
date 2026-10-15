// 20261011 ZJH Q2a-T9 卡槽区的内置节点「拍照阶段」（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §6、裁定 Q2a-7）
#include "AsmToolsSlot.h"
#include "AsmSlots.h"         // kTypeShotPhase
#include "AsmTypes.h"         // AsmShot / shotText
#include "ToolContext.h"      // abi::ToolContext
#include <QMetaType>

namespace quartz::assembly {

namespace {

// 20261011 ZJH 一个输出字段的自描述
abi::FieldDesc field(const char* szName, const QString& strDisplay, int nType) {
    abi::FieldDesc f;                           // 20261011 ZJH 新字段
    f.strName = QLatin1String(szName);          // 20261011 ZJH 字段名（结果表键）
    f.strDisplay = strDisplay;                  // 20261011 ZJH 显示名
    f.nType = nType;                            // 20261011 ZJH 类型
    return f;                                   // 20261011 ZJH 返回
}

}   // namespace

QString AsmShotPhaseTool::typeName() const { return QLatin1String(kTypeShotPhase); }
QString AsmShotPhaseTool::displayName() const { return QStringLiteral("拍照阶段"); }   // 20261011 ZJH 显示名（插件同款，界面按 Tools 上下文译）
QString AsmShotPhaseTool::category() const { return QStringLiteral("装配"); }         // 20261011 ZJH 类别

const QVector<abi::ParamSpec>& AsmShotPhaseTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = [] {
        abi::ParamSpec ph;   // 20261011 ZJH 这一拍的阶段：枚举（越界值在校验里就被拒，不会被钳成别的阶段）
        ph.strKey = QStringLiteral("phase");
        ph.strLabel = QStringLiteral("拍照阶段");
        ph.tier = abi::ParamTier::Expert;
        ph.strGroup = QStringLiteral("拍照阶段");
        ph.type = abi::ParamType::Enum;
        ph.varDefault = static_cast<int>(AsmShot::Target);
        ph.lstEnumText = {QStringLiteral("拍目标"), QStringLiteral("拍对象"), QStringLiteral("复检"), QStringLiteral("标定走位"), QStringLiteral("拾取")};   // 20261013 ZJH Q9c-T3 拾取
        for (int n = 0; n <= kAsmMaxShot; ++n) ph.lstEnumValue << n;   // 20261013 ZJH Q9c-T3 值 = 0…上限（上限一处定）
        ph.strTip = QStringLiteral("位置端口每次拍照都临时改它（跑完自动恢复）；单独试跑这个工位时用这里存着的值");
        return QVector<abi::ParamSpec>{ph};
    }();
    return s_vec;   // 20261011 ZJH 返回
}

QVector<abi::FieldDesc> AsmShotPhaseTool::outputFields() const {
    QVector<abi::FieldDesc> vec;   // 20261011 ZJH 输出
    vec << field("phase", QStringLiteral("阶段号"), QMetaType::Int) << field("phaseName", QStringLiteral("阶段"), QMetaType::QString)
        << field("target", QStringLiteral("拍目标"), QMetaType::Bool) << field("object", QStringLiteral("拍对象"), QMetaType::Bool)
        << field("recheck", QStringLiteral("复检"), QMetaType::Bool) << field("calib", QStringLiteral("标定走位"), QMetaType::Bool)
        << field("pick", QStringLiteral("拾取"), QMetaType::Bool)   // 20261013 ZJH Q9c-T3
        << field("incoming", QStringLiteral("来料（拍目标、拍对象或拍料）"), QMetaType::Bool);
    return vec;   // 20261011 ZJH 返回
}

bool AsmShotPhaseTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验（填缺省；枚举越界拒绝）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_nPhase = checked.value(QStringLiteral("phase")).toInt();   // 20261011 ZJH 阶段
    return true;   // 20261011 ZJH 成功
}

abi::ToolStatus AsmShotPhaseTool::run(abi::ToolContext& ctx) {
    const AsmShot eShot = static_cast<AsmShot>(m_nPhase);   // 20261011 ZJH 参数层已拒越界值
    abi::ResultTable& t = ctx.table();                      // 20261011 ZJH 结果表
    t.setScalar(ctx.strNode, QStringLiteral("phase"), {m_nPhase});
    t.setScalar(ctx.strNode, QStringLiteral("phaseName"), {shotText(eShot)});
    t.setScalar(ctx.strNode, QStringLiteral("target"), {eShot == AsmShot::Target});
    t.setScalar(ctx.strNode, QStringLiteral("object"), {eShot == AsmShot::Object});
    t.setScalar(ctx.strNode, QStringLiteral("recheck"), {eShot == AsmShot::Recheck});
    t.setScalar(ctx.strNode, QStringLiteral("calib"), {eShot == AsmShot::Calib});
    t.setScalar(ctx.strNode, QStringLiteral("pick"), {eShot == AsmShot::Pick});   // 20261013 ZJH Q9c-T3
    // 20261011 ZJH 来料预检门的条件：拍目标或拍对象（复检、标定走位都不是来料）；20261013 ZJH Q9c-T3 拍料也算来料（裁定 Q9c-R12）
    t.setScalar(ctx.strNode, QStringLiteral("incoming"), {eShot == AsmShot::Target || eShot == AsmShot::Object || eShot == AsmShot::Pick});
    return abi::ToolStatus::Ok;   // 20261011 ZJH 总是跑成；不写 ok（不判 NG）
}

void AsmShotPhaseTool::save(QJsonObject& o) const {
    o.insert(QStringLiteral("phase"), m_nPhase);   // 20261011 ZJH 阶段
}

void AsmShotPhaseTool::load(const QJsonObject& o) {
    m_nPhase = o.value(QStringLiteral("phase")).toInt();   // 20261011 ZJH 阶段
}

}   // namespace quartz::assembly
