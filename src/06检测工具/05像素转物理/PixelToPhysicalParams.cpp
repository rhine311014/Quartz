#include "PixelToPhysicalParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

using T = abi::ParamTier;  // 20261031 ZJH 简写：参数分层（现场 / 判定 / 专家）
using P = abi::ParamType;  // 20261031 ZJH 简写：参数类型

// 20261031 ZJH 像素转物理的参数规格表：属性表按它排行，ParamSet::validate 按它钳位、填缺省。首次调用时建好，之后一直复用
const QVector<abi::ParamSpec>& PixelToPhysicalParams::specs() {
    // 20261031 ZJH 函数内静态量加立即调用的 lambda：整个进程只建一次，C++11 起初始化线程安全
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按属性表的显示顺序逐条追加

        // ---- 输出单位。标定本身不在这里选：它是工位的属性，由工位定义的 calibration 字段决定 ----
        abi::ParamSpec un = spec("unit", "输出单位", T::Field, "标定", P::Enum, QStringLiteral("um"));
        un.lstEnumText = {QStringLiteral("微米 µm"), QStringLiteral("毫米 mm")};  // 20261031 ZJH 下拉框显示的文字
        un.lstEnumValue = {QStringLiteral("um"), QStringLiteral("mm")};       // 20261031 ZJH 存盘的取值，与显示文字逐项对应
        un.strTip = QStringLiteral("标定文件内部一律毫米，这里只决定本节点输出与判定用什么单位");          // 20261031 ZJH 悬停提示
        v.push_back(un);  // 20261031 ZJH 入表

        // ---- 换算形状 ----
        // 20260913 ZJH 枚举文本里直接标出「精确 / 近似」：这是本节点最容易被误用的地方，
        // 提示写在下拉框里比写在 tip 里管用——现场多数人不会去悬停看提示
        abi::ParamSpec kd = spec("kind", "换算对象", T::Field, "换算", P::Enum, QStringLiteral("twoPoints"));
        // 20261031 ZJH 五档的显示文字，精确 / 近似直接写在字面上
        kd.lstEnumText = {QStringLiteral("两点距离（精确）"), QStringLiteral("单点坐标（精确）"),
                          QStringLiteral("圆直径（精确）"), QStringLiteral("长度值（近似）"),
                          QStringLiteral("面积值（近似）")};
        // 20261031 ZJH 存盘的取值，与显示文字逐项对应
        kd.lstEnumValue = {QStringLiteral("twoPoints"), QStringLiteral("point"),
                           QStringLiteral("circle"), QStringLiteral("length"), QStringLiteral("area")};
        // 20261031 ZJH 悬停提示：精确档与近似档的区别
        kd.strTip = QStringLiteral("精确档把端点各自映到世界再算，畸变多大都不影响；"
                                   "近似档只能在锚点处按局部比例折算，跨越大畸变区会有偏差——"
                                   "上游给的本来就是一个标量（卡尺宽度、斑点面积）时只能用近似档");
        v.push_back(kd);  // 20261031 ZJH 入表

        // 20261031 ZJH 上游节点名：文本参数，缺省空（必填，fromSet 拒绝空值）
        abi::ParamSpec na = spec("nodeA", "上游节点", T::Field, "换算", P::Text, QString());
        // 20261031 ZJH 悬停提示：各换算对象分别从上游读哪些字段
        na.strTip = QStringLiteral("取数的上游节点名。单点/圆读它的 row/col（圆另读 radius）；"
                                   "两点距离读 row1/col1、row2/col2；长度/面积读下面填的字段名");
        v.push_back(na);  // 20261031 ZJH 入表

        // 20261031 ZJH 第二节点：只在两点距离档用，可留空
        abi::ParamSpec nb = spec("nodeB", "第二节点", T::Field, "换算", P::Text, QString());
        nb.strDependKey = QStringLiteral("kind");  // 20261031 ZJH 显示条件看换算对象
        nb.lstShowWhen = {QStringLiteral("twoPoints")};  // 20261031 ZJH 只在两点距离档显示
        // 20261031 ZJH 悬停提示：留空时改读上游节点的第二个点
        nb.strTip = QStringLiteral("两点距离的第二个点从这个节点的 row/col 取；"
                                   "留空则改从上游节点的 row2/col2 取（拟合直线、几何运算给的就是这一对）");
        v.push_back(nb);  // 20261031 ZJH 入表

        // 20260929 ZJH ③ 修复（顺带）：缺省改「value」——原来是「width」、提示写「卡尺的 width」，可卡尺出的叫 value（全仓只有图像源出 width）
        abi::ParamSpec vf = spec("valueField", "取值字段", T::Field, "换算", P::Text, QStringLiteral("value"));
        vf.strDependKey = QStringLiteral("kind");  // 20261031 ZJH 显示条件看换算对象
        vf.lstShowWhen = {QStringLiteral("length"), QStringLiteral("area")};  // 20261031 ZJH 只在长度与面积档显示
        // 20261031 ZJH 悬停提示：举例说明字段名
        vf.strTip = QStringLiteral("要换算的标量字段名，例如卡尺的 value（量测值）、斑点的 area");
        v.push_back(vf);  // 20261031 ZJH 入表

        // 20260913 ZJH 方向对近似档的长度是**必需**的：非线性标定下「1 px 等于多少 mm」
        // 在同一点上横着量和竖着量并不相等（各向异性或畸变）。缺省 0 = 沿列方向（水平）
        abi::ParamSpec dd = spec("dirDeg", "长度方向", T::Expert, "换算", P::Double, 0.0);
        // 20261031 ZJH 量程 ±360°，两位小数，单位度
        dd.varMin = -360.0; dd.varMax = 360.0; dd.nDecimals = 2; dd.strSuffix = QStringLiteral("°");
        dd.strDependKey = QStringLiteral("kind");  // 20261031 ZJH 显示条件看换算对象
        dd.lstShowWhen = {QStringLiteral("length")};  // 20261031 ZJH 只在长度档显示
        // 20261031 ZJH 悬停提示：角度口径，以及方向填错的后果
        dd.strTip = QStringLiteral("这一段长度沿哪个方向量的（0° = 水平沿列，逆时针为正，与拟合直线的角度同源）。"
                                   "非线性标定下横竖两个方向的比例并不相等，方向填错读数就偏");
        v.push_back(dd);  // 20261031 ZJH 入表

        // ---- 判定（物理单位）----
        // 20260913 ZJH 这两条就是「判定页可按 mm 定上下限」在算子侧的落法。哨兵 ±1e9 = 不判
        abi::ParamSpec vmin = spec("valueMin", "下限", T::Judge, "判定", P::Double, -1e9);
        // 20261031 ZJH 量程放开到哨兵值，四位小数
        vmin.varMin = -1e9; vmin.varMax = 1e9; vmin.nDecimals = 4;
        vmin.strTip = QStringLiteral("按上面选的**物理单位**填，不是像素");  // 20261031 ZJH 悬停提示：按物理单位填
        v.push_back(vmin);  // 20261031 ZJH 入表
        // 20261031 ZJH 上限：缺省 1e9 即不判
        abi::ParamSpec vmax = spec("valueMax", "上限", T::Judge, "判定", P::Double, 1e9);
        vmax.varMin = -1e9; vmax.varMax = 1e9; vmax.nDecimals = 4;  // 20261031 ZJH 量程放开到哨兵值，四位小数
        vmax.strTip = QStringLiteral("按上面选的**物理单位**填，不是像素");        // 20261031 ZJH 悬停提示：按物理单位填
        v.push_back(vmax);  // 20261031 ZJH 入表
        return v;           // 20261031 ZJH 交出建好的规格表
    }();
    return s_vecSpecs;      // 20261031 ZJH 返回全进程共享的那一份
}

// 20261031 ZJH 把参数集校验后写进成员。上游节点名没填、长度 / 面积档没填字段名时返回假并写 pErr（这时成员已按新值写过）
bool PixelToPhysicalParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;   // 20260913 ZJH 校验会钳制与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "PixelToPhysical")) return false;  // 20261031 ZJH 钳位填缺省，越界落 WARN，枚举不认就拒绝（这时成员没动）
    m_strUnit       = c.value(QStringLiteral("unit")).toString();            // 20261031 ZJH 输出单位
    m_strKind       = c.value(QStringLiteral("kind")).toString();            // 20261031 ZJH 换算对象
    m_strNodeA      = c.value(QStringLiteral("nodeA")).toString();           // 20261031 ZJH 上游节点名
    m_strNodeB      = c.value(QStringLiteral("nodeB")).toString();           // 20261031 ZJH 第二节点名
    m_strValueField = c.value(QStringLiteral("valueField")).toString();      // 20261031 ZJH 标量字段名
    m_dDirDeg       = c.value(QStringLiteral("dirDeg")).toDouble();          // 20261031 ZJH 近似长度的方向（度）
    m_dValueMin     = c.value(QStringLiteral("valueMin")).toDouble();        // 20261031 ZJH 物理单位下的下限
    m_dValueMax     = c.value(QStringLiteral("valueMax")).toDouble();        // 20261031 ZJH 物理单位下的上限
    // 20260913 ZJH 上游节点名是**必填**：留空时下面每一帧都会去查一个空节点名，
    // 报「上游缺字段：.row」——那句话看不出是没填还是填错了，不如在装载时就说清楚
    if (m_strNodeA.trimmed().isEmpty()) {
        // 20261031 ZJH 拒绝原因：必须填上游节点名
        if (pErr) *pErr = QCoreApplication::translate("PixelToPhysicalParams", "像素转物理：必须填上游节点名");
        return false;  // 20261031 ZJH 拒绝
    }
    // 20261031 ZJH 长度或面积档却没填取值字段名：同样拒绝
    if ((m_strKind == QStringLiteral("length") || m_strKind == QStringLiteral("area"))
        && m_strValueField.trimmed().isEmpty()) {
        // 20261031 ZJH 拒绝原因：必须填取值字段名
        if (pErr) *pErr = QCoreApplication::translate("PixelToPhysicalParams", "像素转物理：换算长度/面积时必须填取值字段名");
        return false;  // 20261031 ZJH 拒绝
    }
    return true;       // 20261031 ZJH 接受
}

// 20261031 ZJH 把成员按键名写进 JSON 存配方，键名与规格表一一对应
void PixelToPhysicalParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("unit"), m_strUnit);  // 20261031 ZJH 输出单位
    o.insert(QStringLiteral("kind"), m_strKind);  // 20261031 ZJH 换算对象
    o.insert(QStringLiteral("nodeA"), m_strNodeA);  // 20261031 ZJH 上游节点名
    o.insert(QStringLiteral("nodeB"), m_strNodeB);  // 20261031 ZJH 第二节点名
    o.insert(QStringLiteral("valueField"), m_strValueField);  // 20261031 ZJH 标量字段名
    o.insert(QStringLiteral("dirDeg"), m_dDirDeg);            // 20261031 ZJH 长度方向（度）
    o.insert(QStringLiteral("valueMin"), m_dValueMin);        // 20261031 ZJH 下限
    o.insert(QStringLiteral("valueMax"), m_dValueMax);        // 20261031 ZJH 上限
}

// 20261031 ZJH 从配方 JSON 直接读回（不经校验），缺键取与规格表相同的缺省
void PixelToPhysicalParams::fromJson(const QJsonObject& o) {
    m_strUnit       = o.value(QStringLiteral("unit")).toString(QStringLiteral("um"));  // 20261031 ZJH 输出单位，缺省微米
    m_strKind       = o.value(QStringLiteral("kind")).toString(QStringLiteral("twoPoints"));     // 20261031 ZJH 换算对象，缺省两点距离
    m_strNodeA      = o.value(QStringLiteral("nodeA")).toString();                     // 20261031 ZJH 上游节点名，缺省空
    m_strNodeB      = o.value(QStringLiteral("nodeB")).toString();                     // 20261031 ZJH 第二节点名，缺省空
    m_strValueField = o.value(QStringLiteral("valueField")).toString(QStringLiteral("value"));   // 20260929 ZJH ③ 修复：与规格缺省同
    m_dDirDeg       = o.value(QStringLiteral("dirDeg")).toDouble(0.0);                 // 20261031 ZJH 长度方向，缺省 0°
    m_dValueMin     = o.value(QStringLiteral("valueMin")).toDouble(-1e9);              // 20261031 ZJH 下限，缺省 -1e9 即不判
    m_dValueMax     = o.value(QStringLiteral("valueMax")).toDouble(1e9);               // 20261031 ZJH 上限，缺省 1e9 即不判
}

}   // namespace quartz::tools
