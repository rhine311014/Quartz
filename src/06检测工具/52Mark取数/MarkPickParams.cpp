#include "MarkPickParams.h"
#include "ToolHelpers.h"   // 20261109 ZJH spec / validateParams 的唯一出处
namespace quartz::tools {
// 20261109 ZJH 参数规格表：五个引用键（见头文件），都是现场档，界面上 ③ 页的取数一行改它们
const QVector<abi::ParamSpec>& MarkPickParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261109 ZJH 首次调用时构造一次，之后复用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261109 ZJH 两个短别名，下面的行写得下
        QVector<abi::ParamSpec> v;  // 20261109 ZJH 按界面显示顺序逐个加入
        // 20261109 ZJH 按点：点取哪个工具（读它的 row / col；卡尺取边对中点、线取两端中点）
        abi::ParamSpec sp = spec("pointFrom", "点取自", T::Field, "取数", P::Text, QString());
        sp.strTip = QStringLiteral("按点：Mark 的点取哪个工具的点（匹配中心、圆心、交点、斑中心……）。X、Y 都按坐标选了时不用它");
        v.push_back(sp);  // 20261109 ZJH 加进规格表
        // 20261109 ZJH 按坐标：X 单取一个字段
        abi::ParamSpec sx = spec("xFrom", "X 取自", T::Field, "取数", P::Text, QString());
        sx.strTip = QStringLiteral("按坐标：X（列）取哪个工具的哪个输出，例如卡尺的边 1 列；要与「Y 取自」一起填");
        v.push_back(sx);  // 20261109 ZJH 加进规格表
        // 20261109 ZJH 按坐标：Y 单取一个字段
        abi::ParamSpec sy = spec("yFrom", "Y 取自", T::Field, "取数", P::Text, QString());
        sy.strTip = QStringLiteral("按坐标：Y（行）取哪个工具的哪个输出，例如另一把卡尺的边 1 行；要与「X 取自」一起填");
        v.push_back(sy);  // 20261109 ZJH 加进规格表
        // 20261109 ZJH 角度取一个工具的角度输出（匹配角度、直线方向、矩形角度、顶点朝向）
        abi::ParamSpec sa = spec("angleFrom", "角度取自", T::Field, "取数", P::Text, QString());
        sa.strTip = QStringLiteral("角度取哪个工具的哪个角度（匹配角度、直线方向、矩形角度、顶点朝向）；空 = 不出角度（0°）。各工具的正负号这里统一换成对位口径（顺时针为正）");
        v.push_back(sa);  // 20261109 ZJH 加进规格表
        // 20261109 ZJH 两点连线：两个节点名，分号隔开，角度 = 第一个点指向第二个点的方向
        abi::ParamSpec sl = spec("lineFrom", "角度按两点连线", T::Field, "取数", P::Text, QString());
        sl.strTip = QStringLiteral("角度按两个点的连线：填两个工具名、用分号隔开（「孔A;孔B」），方向从第一个指向第二个；填了就不用「角度取自」");
        v.push_back(sl);  // 20261109 ZJH 加进规格表
        return v;         // 20261109 ZJH 交回完整规格表
    }();
    return s_vecSpecs;    // 20261109 ZJH 返回同一份静态表
}
// 20261109 ZJH 校验参数集（缺键填缺省），通过后写进成员
bool MarkPickParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261109 ZJH 拷一份，校验会就地改写
    if (!validateParams(specs(), c, pErr, "MarkPick")) return false;   // 20261109 ZJH 校验不过一个字都不改
    m_strPointFrom = c.value(QStringLiteral("pointFrom")).toString().trimmed();   // 20261109 ZJH 按点
    m_strXFrom = c.value(QStringLiteral("xFrom")).toString().trimmed();           // 20261109 ZJH 按坐标 X
    m_strYFrom = c.value(QStringLiteral("yFrom")).toString().trimmed();           // 20261109 ZJH 按坐标 Y
    m_strAngleFrom = c.value(QStringLiteral("angleFrom")).toString().trimmed();   // 20261109 ZJH 角度字段
    m_strLineFrom = c.value(QStringLiteral("lineFrom")).toString().trimmed();     // 20261109 ZJH 两点连线
    return true;  // 20261109 ZJH 校验通过、成员已更新
}
// 20261109 ZJH 全部参数写进配方 JSON（五个键都写：存一次之后逐字稳定）
void MarkPickParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("pointFrom"), m_strPointFrom);   // 20261109 ZJH 按点
    o.insert(QStringLiteral("xFrom"), m_strXFrom);           // 20261109 ZJH 按坐标 X
    o.insert(QStringLiteral("yFrom"), m_strYFrom);           // 20261109 ZJH 按坐标 Y
    o.insert(QStringLiteral("angleFrom"), m_strAngleFrom);   // 20261109 ZJH 角度字段
    o.insert(QStringLiteral("lineFrom"), m_strLineFrom);     // 20261109 ZJH 两点连线
}
// 20261109 ZJH 从配方 JSON 恢复：转成参数集走同一条校验，失败原因不往外报
void MarkPickParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
