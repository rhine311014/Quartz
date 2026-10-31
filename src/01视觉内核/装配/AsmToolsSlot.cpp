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

QString AsmShotPhaseTool::typeName() const { return QLatin1String(kTypeShotPhase); }  // 20261031 ZJH 注册类型名
QString AsmShotPhaseTool::displayName() const { return QStringLiteral("拍照阶段"); }   // 20261011 ZJH 显示名（插件同款，界面按 Tools 上下文译）
QString AsmShotPhaseTool::category() const { return QStringLiteral("装配"); }         // 20261011 ZJH 类别

// 20261031 ZJH 参数声明只有一个「phase」，首次调用时造好、之后一直复用
const QVector<abi::ParamSpec>& AsmShotPhaseTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = [] {  // 20261031 ZJH 函数内静态：线程安全地只初始化一次
        abi::ParamSpec ph;   // 20261011 ZJH 这一拍的阶段：枚举（越界值在校验里就被拒，不会被钳成别的阶段）
        ph.strKey = QStringLiteral("phase");           // 20261031 ZJH 参数键，位置端口临时下发时按它改
        ph.strLabel = QStringLiteral("拍照阶段");          // 20261031 ZJH 界面标签
        ph.tier = abi::ParamTier::Expert;              // 20261031 ZJH 专家层：现场一般不动
        ph.strGroup = QStringLiteral("拍照阶段");          // 20261031 ZJH 界面分组
        ph.type = abi::ParamType::Enum;                // 20261031 ZJH 枚举类型
        ph.varDefault = static_cast<int>(AsmShot::Target);             // 20261031 ZJH 缺省是拍目标
        ph.lstEnumText = {QStringLiteral("拍目标"), QStringLiteral("拍对象"), QStringLiteral("复检"), QStringLiteral("标定走位"), QStringLiteral("拾取")};   // 20261013 ZJH Q9c-T3 拾取
        for (int n = 0; n <= kAsmMaxShot; ++n) ph.lstEnumValue << n;   // 20261013 ZJH Q9c-T3 值 = 0…上限（上限一处定）
        ph.strTip = QStringLiteral("位置端口每次拍照都临时改它（跑完自动恢复）；单独试跑这个工位时用这里存着的值");  // 20261031 ZJH 悬停说明
        return QVector<abi::ParamSpec>{ph};  // 20261031 ZJH 交回只含阶段一项的声明表
    }();
    return s_vec;   // 20261011 ZJH 返回
}

// 20261031 ZJH 输出：阶段号、阶段名，以及给阶段门当条件源的各个布尔
QVector<abi::FieldDesc> AsmShotPhaseTool::outputFields() const {
    QVector<abi::FieldDesc> vec;   // 20261011 ZJH 输出
    vec << field("phase", QStringLiteral("阶段号"), QMetaType::Int) << field("phaseName", QStringLiteral("阶段"), QMetaType::QString)  // 20261031 ZJH 依次追加各输出字段
        << field("target", QStringLiteral("拍目标"), QMetaType::Bool) << field("object", QStringLiteral("拍对象"), QMetaType::Bool)
        << field("recheck", QStringLiteral("复检"), QMetaType::Bool) << field("calib", QStringLiteral("标定走位"), QMetaType::Bool)
        << field("pick", QStringLiteral("拾取"), QMetaType::Bool)   // 20261013 ZJH Q9c-T3
        << field("incoming", QStringLiteral("来料（拍目标、拍对象或拍料）"), QMetaType::Bool);
    return vec;   // 20261011 ZJH 返回
}

// 20261031 ZJH 校验参数后收下阶段号，越界的枚举值在校验里被拒
bool AsmShotPhaseTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验（填缺省；枚举越界拒绝）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;  // 20261031 ZJH 校验不过原样返回假，pErr 说原因
    m_nPhase = checked.value(QStringLiteral("phase")).toInt();   // 20261011 ZJH 阶段
    return true;   // 20261011 ZJH 成功
}

// 20261031 ZJH 按阶段写出各个布尔，供同工位的阶段门判断开不开
abi::ToolStatus AsmShotPhaseTool::run(abi::ToolContext& ctx) {
    const AsmShot eShot = static_cast<AsmShot>(m_nPhase);   // 20261011 ZJH 参数层已拒越界值
    abi::ResultTable& t = ctx.table();                      // 20261011 ZJH 结果表
    t.setScalar(ctx.strNode, QStringLiteral("phase"), {m_nPhase});  // 20261031 ZJH 阶段号
    t.setScalar(ctx.strNode, QStringLiteral("phaseName"), {shotText(eShot)});  // 20261031 ZJH 阶段名（已译）
    t.setScalar(ctx.strNode, QStringLiteral("target"), {eShot == AsmShot::Target});  // 20261031 ZJH 这一拍是不是拍目标
    t.setScalar(ctx.strNode, QStringLiteral("object"), {eShot == AsmShot::Object});  // 20261031 ZJH 这一拍是不是拍对象
    t.setScalar(ctx.strNode, QStringLiteral("recheck"), {eShot == AsmShot::Recheck});  // 20261031 ZJH 这一拍是不是复检
    t.setScalar(ctx.strNode, QStringLiteral("calib"), {eShot == AsmShot::Calib});      // 20261031 ZJH 这一拍是不是标定走位
    t.setScalar(ctx.strNode, QStringLiteral("pick"), {eShot == AsmShot::Pick});   // 20261013 ZJH Q9c-T3
    // 20261011 ZJH 来料预检门的条件：拍目标或拍对象（复检、标定走位都不是来料）；20261013 ZJH Q9c-T3 拍料也算来料（裁定 Q9c-R12）
    t.setScalar(ctx.strNode, QStringLiteral("incoming"), {eShot == AsmShot::Target || eShot == AsmShot::Object || eShot == AsmShot::Pick});
    return abi::ToolStatus::Ok;   // 20261011 ZJH 总是跑成；不写 ok（不判 NG）
}

// 20261031 ZJH 只存阶段号
void AsmShotPhaseTool::save(QJsonObject& o) const {
    o.insert(QStringLiteral("phase"), m_nPhase);   // 20261011 ZJH 阶段
}

// 20261031 ZJH 读回阶段号（不另做校验，越界值在下次 applyParams 时被拒）
void AsmShotPhaseTool::load(const QJsonObject& o) {
    m_nPhase = o.value(QStringLiteral("phase")).toInt();   // 20261011 ZJH 阶段
}

}   // namespace quartz::assembly
