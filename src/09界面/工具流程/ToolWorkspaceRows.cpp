// 20261011 ZJH Q2b-T5 工具工作区的显示模型（见头文件）
#include "ToolWorkspaceRows.h"
#include "CheckItem.h"      // abi::kFieldOk：点名列表的卡片写「通过」
#include "NodeRefs.h"       // 20261102 ZJH P4-4：vision::effectiveParamType（路径页签选目录还是选文件，与属性表共用）
#include "NodeRefCheck.h"   // fieldKindOf：结果页签不列多值
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：节点上的开放标记（readNodeExposes）
#include "ToolConnect.h"    // paramConnectors：图像 / 引用页签与体检同一份
#include "PlcEdit.h"        // 20261101 ZJH P2-3：PLC 写分配表的摘要（不露 JSON）
#include "FieldPicker.h"    // 20261021 ZJH Q17 评审 B-F3：pickerFormatOf（文字页签是不是引用）
#include "I18n.h"           // 20261021 ZJH Q17 评审 B-F5：trTool（悬停说明按界面语言）
#include "PropertyModel.h"  // 20261021 ZJH Q17 评审 B-F5：paramTooltip（悬停全文与属性面板同一份）

#include <QCoreApplication>
#include <QSet>
#include <cmath>

namespace quartz::ui {

namespace {

// 20261011 ZJH 某类型某输出字段的显示名（插件原文；没有 = 字段名）
QString fieldLabel(const vision::ToolRegistry& registry, const QString& strType, const QString& strField) {
    // 20261031 ZJH 在该类型声明的输出字段里找这个字段
    for (const abi::FieldDesc& fd : registry.outputFields(strType)) {
        if (fd.strName == strField) return fd.strDisplay.isEmpty() ? strField : fd.strDisplay;  // 20261031 ZJH 找到了：有显示名用显示名，否则用字段名
    }
    return strField;  // 20261031 ZJH 类型里没有这个字段，原样返回字段名
}

// 20261011 ZJH 某类型某参数键的显示名（插件原文；没有 = 键名）
QString paramLabel(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    // 20261031 ZJH 在规格表里找这个键
    for (const abi::ParamSpec& s : vecSpecs) {
        if (s.strKey == strKey) return s.strLabel.isEmpty() ? strKey : s.strLabel;  // 20261031 ZJH 找到了：有显示名用显示名，否则用键名
    }
    return strKey;  // 20261031 ZJH 规格里没有这个键，原样返回键名
}

// 20261011 ZJH 规格缺省补齐后的参数（有效值口径）
abi::ParamSet filledParams(const vision::FlowNode& node, const QVector<abi::ParamSpec>& vecSpecs) {
    abi::ParamSet filled = node.params;  // 20261031 ZJH 先拷节点上写过的参数
    // 20261031 ZJH 逐条规格补缺省
    for (const abi::ParamSpec& s : vecSpecs) {
        if (!filled.contains(s.strKey)) filled.set(s.strKey, s.varDefault);  // 20261031 ZJH 节点没写的键取规格缺省值
    }
    return filled;  // 20261031 ZJH 返回补齐后的有效参数
}

// 20261021 ZJH Q17 评审 B-F5：页签悬停全文——拼一行属性面板的行再交 paramTooltip（说明 + 键名 · 范围 · 缺省 · 只能取奇数）
QString hoverOf(const abi::ParamSpec& s) {
    PropertyRow row;                  // 20261021 ZJH 只填 paramTooltip 用得到的字段
    row.strKey = s.strKey;            // 20261031 ZJH 键名，悬停里要显示
    row.strTip = trTool(s.strTip);    // 20261021 ZJH 插件原文按界面语言
    row.strSuffix = s.strSuffix;      // 20261031 ZJH 单位后缀
    row.type = s.type;                // 20261031 ZJH 参数类型，决定范围与缺省的写法
    row.varMin = s.varMin;            // 20261031 ZJH 下限
    row.varMax = s.varMax;            // 20261031 ZJH 上限
    row.varDefault = s.varDefault;    // 20261031 ZJH 缺省值
    row.nDecimals = s.nDecimals;      // 20261031 ZJH 小数位
    for (const QString& strText : s.lstEnumText) row.lstEnumText << trTool(strText);  // 20261031 ZJH 下拉的显示文字按界面语言翻
    row.lstEnumValue = s.lstEnumValue;  // 20261031 ZJH 下拉的取值
    row.bOddOnly = s.bOddOnly;          // 20261031 ZJH 只收奇数的标记
    return paramTooltip(row);           // 20261031 ZJH 交属性面板同一个函数拼出悬停全文
}

// 20261011 ZJH 一个数值页签
WsParamTab numberTab(const abi::ParamSpec& s, const abi::ParamSet& filled, bool bExtra) {
    WsParamTab t;  // 20261031 ZJH 要返回的数值页签
    t.strKey = s.strKey;  // 20261031 ZJH 参数键
    t.strLabel = s.strLabel.isEmpty() ? s.strKey : s.strLabel;      // 20261031 ZJH 显示名，规格没写就用键名
    t.eKind = WsTabKind::Number;  // 20261031 ZJH 种类：数值
    t.bInt = s.type == abi::ParamType::Int;                         // 20261011 ZJH 整数步长 1
    t.nDecimals = t.bInt ? 0 : std::max(0, s.nDecimals);            // 20261031 ZJH 整数没有小数位，小数位不许为负
    t.dValue = filled.value(s.strKey).toDouble();                   // 20261031 ZJH 此刻的有效值
    t.dStep = t.bInt ? 1.0 : std::pow(10.0, -t.nDecimals);          // 20261011 ZJH 小数：最后一位加减 1
    t.bOddOnly = t.bInt && s.bOddOnly;                              // 20261021 ZJH Q17 评审 B-F6：只收奇数
    if (t.bOddOnly) t.dStep = 2.0;                                  // 20261021 ZJH 奇数之间隔 2（步长 1 往下走会被拨回原值，永远走不动）
    t.bHasRange = s.varMin.isValid() && s.varMax.isValid();         // 20261031 ZJH 上下限都写了才算有范围
    t.dMin = s.varMin.toDouble();  // 20261031 ZJH 下限，没范围时不用
    t.dMax = s.varMax.toDouble();  // 20261031 ZJH 上限，没范围时不用
    // 20261031 ZJH 页签上的值文字：整数四舍五入，小数按小数位定长
    t.strValue = t.bInt ? QString::number(std::llround(t.dValue)) : QString::number(t.dValue, 'f', t.nDecimals);
    t.bExtra = bExtra;                // 20261031 ZJH 是否为加号加出来的
    t.strTier = wsTierName(s.tier);   // 20261021 ZJH Q17-P1：档（悬停与「+」分组）
    t.strTip = s.strTip;              // 20261021 ZJH Q17-P1：悬停提示
    t.strSuffix = s.strSuffix;        // 20261021 ZJH Q17-P1：单位后缀
    t.strHover = hoverOf(s);          // 20261021 ZJH Q17 评审 B-F5：悬停全文
    return t;  // 20261031 ZJH 返回建好的数值页签
}

// 20261021 ZJH Q17-P1：能不能做左边参数行的页签（数值 / 下拉 / 开关 / 文字 / 路径）；区域与按钮另进训练区
bool editableKind(const abi::ParamSpec& s) {
    return s.type != abi::ParamType::Roi && s.type != abi::ParamType::Button;  // 20261031 ZJH 区域与按钮之外的种类都能放进参数行
}

// 20261021 ZJH Q17-P1：一个参数此刻的值写成文字（「+」菜单的右列、页签上的值）
QString valueText(const abi::ParamSpec& s, const QVariant& v) {
    // 20261031 ZJH 按参数类型分别写成文字
    switch (s.type) {
    case abi::ParamType::Int:  // 20261031 ZJH 整数
        return QString::number(v.toLongLong());  // 20261031 ZJH 按整数写
    case abi::ParamType::Double:                 // 20261031 ZJH 小数
        return QString::number(v.toDouble(), 'f', std::max(0, s.nDecimals));  // 20261031 ZJH 按规格的小数位写，不许为负
    case abi::ParamType::Bool:                   // 20261031 ZJH 开关
        // 20261031 ZJH 开关写成开或关，经翻译表取当前语言
        return v.toBool() ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "开") : QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "关");
    case abi::ParamType::Enum:                   // 20261031 ZJH 下拉
        for (int i = 0; i < s.lstEnumValue.size(); ++i) {   // 20261021 ZJH 取值对应的显示文字（插件原文）
            // 20261031 ZJH 值相同时取同位的显示文字，显示文字缺了就写原值
            if (s.lstEnumValue[i].toString() == v.toString()) return i < s.lstEnumText.size() ? s.lstEnumText[i] : v.toString();
        }
        return v.toString();  // 20261031 ZJH 取值表里找不到，原样写值
    case abi::ParamType::Roi:  // 20261031 ZJH 区域
        return QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "区域");  // 20261031 ZJH 区域不写具体坐标，只写区域两字
    case abi::ParamType::Button:  // 20261031 ZJH 按钮
        return QString();         // 20261031 ZJH 按钮没有值
    default:                   // 20261031 ZJH 其余种类
        return v.toString();   // 20261021 ZJH 文字 / 路径
    }
}

// 20261021 ZJH Q17-P1：一个参数页签（任何种类；数值同老口径）
WsParamTab paramTab(const abi::ParamSpec& s, const abi::ParamSet& filled, bool bExtra) {
    // 20261031 ZJH 数值类直接走数值页签的老口径
    if (s.type == abi::ParamType::Int || s.type == abi::ParamType::Double) return numberTab(s, filled, bExtra);
    WsParamTab t;  // 20261031 ZJH 要返回的页签
    t.strKey = s.strKey;  // 20261031 ZJH 参数键
    t.strLabel = s.strLabel.isEmpty() ? s.strKey : s.strLabel;  // 20261031 ZJH 显示名，规格没写就用键名
    t.varValue = filled.value(s.strKey);                        // 20261031 ZJH 此刻的有效值
    t.strValue = valueText(s, t.varValue);                      // 20261031 ZJH 值的显示文字
    t.bExtra = bExtra;  // 20261031 ZJH 是否为加号加出来的
    t.strTier = wsTierName(s.tier);  // 20261031 ZJH 档名，悬停与加号分组用
    t.strTip = s.strTip;             // 20261031 ZJH 悬停提示，插件原文
    t.strSuffix = s.strSuffix;       // 20261031 ZJH 单位后缀
    t.strHover = hoverOf(s);   // 20261021 ZJH Q17 评审 B-F5：悬停全文
    // 20261031 ZJH 按参数类型定页签种类与附加内容
    switch (s.type) {
    case abi::ParamType::Enum:       // 20261031 ZJH 下拉
        t.eKind = WsTabKind::Enum;   // 20261031 ZJH 种类：下拉
        for (const QVariant& v : s.lstEnumValue) t.lstEnumValues << v.toString();   // 20261021 ZJH 取值
        t.lstEnumRaw = s.lstEnumValue;                                             // 20261021 ZJH Q17 评审 A-5：规格原值（写回用）
        t.lstEnumTexts = s.lstEnumText;                                            // 20261021 ZJH 显示文字（插件原文）
        break;
    case abi::ParamType::Bool:  // 20261031 ZJH 开关
        t.eKind = WsTabKind::Bool;  // 20261031 ZJH 种类：开关，点一下切换
        break;
    case abi::ParamType::File:      // 20261031 ZJH 文件
    case abi::ParamType::Folder:    // 20261031 ZJH 文件夹
        t.eKind = WsTabKind::Path;  // 20261031 ZJH 种类：路径
        // 20261031 ZJH 文件夹类型选文件夹，否则选文件——20261102 ZJH P4-4（用户 11-01 第 4 条）：按此刻的有效类型判（图片文件夹来源的「图片路径」选目录），
        // 与属性表同一口径（vision::effectiveParamType；原来按规格判，图片文件夹来源也弹选文件框）
        t.bFolder = vision::effectiveParamType(s, filled) == abi::ParamType::Folder;
        t.strFileFilter = s.strFileFilter;             // 20261031 ZJH 文件框的扩展名过滤器
        break;
    case abi::ParamType::Roi:  // 20261031 ZJH 区域
        t.eKind = WsTabKind::Roi;                      // 20261031 ZJH 种类：区域，点了进图上框选
        t.bTraining = true;   // 20261021 ZJH 右上训练区
        break;
    case abi::ParamType::Button:                       // 20261031 ZJH 按钮
        t.eKind = WsTabKind::Button;                   // 20261031 ZJH 种类：按钮，如训练、编辑掩模
        t.bTraining = true;  // 20261031 ZJH 按钮也放右上训练区
        break;
    default: {   // 20261021 ZJH 文字：多行 / JSON 表弹编辑框
        t.eKind = WsTabKind::Text;  // 20261031 ZJH 种类：文字
        const QString strV = t.varValue.toString().trimmed();  // 20261031 ZJH 去掉首尾空白后看内容
        // 20261031 ZJH 含换行或以方括号花括号开头的按多行或表格内容处理，弹编辑框
        t.bMultiLine = strV.contains(QLatin1Char('\n')) || strV.startsWith(QLatin1Char('[')) || strV.startsWith(QLatin1Char('{'));
        break;
    }
    }
    return t;  // 20261031 ZJH 返回建好的页签
}

}  // namespace

// 20261031 ZJH 参数此刻显不显示：沿依赖链往上逐层核，最多 8 层
bool wsParamVisible(const abi::ParamSpec& spec, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& filled) {
    const abi::ParamSpec* pCur = &spec;   // 20261021 ZJH 当前核到的那一行
    // 20261031 ZJH 逐层往上走，限深防规格写成环
    for (int nDepth = 0; nDepth < 8; ++nDepth) {
        if (!vision::refSlotActive(*pCur, vecSpecs, filled)) return false;              // 20261021 ZJH 这一层不满足
        if (pCur->strDependKey.isEmpty() || pCur->lstShowWhen.isEmpty()) return true;   // 20261021 ZJH 没有再往上的依赖
        const abi::ParamSpec* pDep = nullptr;                                            // 20261021 ZJH 依赖键那一行
        // 20261031 ZJH 在规格表里找依赖键那一行
        for (const abi::ParamSpec& s : vecSpecs) {
            if (s.strKey == pCur->strDependKey) { pDep = &s; break; }                    // 20261031 ZJH 找到即停
        }
        if (!pDep) return true;   // 20261021 ZJH 依赖键不在本工具：按显示算（同属性面板）
        pCur = pDep;              // 20261021 ZJH 再看依赖键那一行自己显不显示
    }
    return true;                  // 20261031 ZJH 走满 8 层仍没结论，按显示算
}

// 20261031 ZJH 档枚举转成插件原文的档名
QString wsTierName(abi::ParamTier eTier) {
    // 20261031 ZJH 每一档对应一个中文名
    switch (eTier) {
    case abi::ParamTier::Field: return QStringLiteral("现场");   // i18n: skip（档名是模型里的键，界面另译）
    case abi::ParamTier::Judge: return QStringLiteral("判定");   // i18n: skip（档名是模型里的键，界面另译）
    case abi::ParamTier::Expert: return QStringLiteral("专家");   // i18n: skip（档名是模型里的键，界面另译）
    case abi::ParamTier::Display: return QStringLiteral("显示");   // i18n: skip（档名是模型里的键，界面另译）
    case abi::ParamTier::Hidden: return QStringLiteral("隐藏");   // i18n: skip（档名是模型里的键，界面另译）
    }
    return QString();  // 20261031 ZJH 认不出的档返回空
}

// 20261031 ZJH 页签存在哪一层：按钮不标，连线随方案，其余随配方
WsScope wsScopeOf(const QString& strType, const WsParamTab& tab) {
    if (tab.eKind == WsTabKind::Button) return WsScope::None;   // 20261024 ZJH 按钮不是参数
    // 20261024 ZJH 连线随方案（合成取流程的、配方里不写，见 composeSolution）；其余随配方
    return vision::connectionKeysFor(strType).contains(tab.strKey) ? WsScope::Solution : WsScope::Recipe;
}

// 20261031 ZJH 老的单文件方案不分层，把每个页签的小标清掉
void clearWsScopes(WsModel& model) {
    for (WsParamTab& t : model.vecParams) t.eScope = WsScope::None;   // 20261024 ZJH 逐个清
}

// 20261102 ZJH P3-2：露着的结果里有没有像素单位的（见头文件：按字段描述的单位，「px」「px2」「px²」都以 px 打头）
bool wsHasPixelResult(const WsModel& model) {
    // 20261102 ZJH 逐个结果页签看
    for (const WsResultTab& r : model.vecResults) {
        if (r.bImage) continue;   // 20261102 ZJH 图像结果没有单位：跳过
        if (r.strUnit.trimmed().startsWith(QLatin1String("px"), Qt::CaseInsensitive)) return true;   // 20261102 ZJH 单位以 px 打头：像素结果
    }
    return false;   // 20261102 ZJH 一个像素结果都没有
}

// 20261104 ZJH P2a：「未标定」提示该不该露（原 ToolWorkspace::refreshCalibHint 里那一行判据，抽出来给右栏共用）
bool wsCalibHintDue(const WsModel& model, bool bAsmMode, bool bStationCalibrated) {
    return model.bValid && !bAsmMode && !bStationCalibrated && wsHasPixelResult(model);   // 20261104 ZJH 四条都满足才露
}

// 20261104 ZJH P2a：出单个工具的右栏模型（口径见头文件）
WsSideModel buildSideParams(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strNode) {
    WsSideModel m;                                          // 20261104 ZJH 结果（缺省无效）
    const vision::FlowNode* pNode = flowEff.node(strNode);  // 20261104 ZJH 选中的工具
    if (!pNode) return m;                                   // 20261104 ZJH 没选 / 不在：无效
    m.bValid = true;              // 20261104 ZJH 找到了工具
    m.strNode = strNode;          // 20261104 ZJH 工具名
    m.strType = pNode->strType;   // 20261104 ZJH 类型名
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);   // 20261104 ZJH 这个类型的参数规格
    const abi::ParamSet filled = filledParams(*pNode, vecSpecs);                    // 20261104 ZJH 规格缺省补齐后的有效参数（依赖链按有效值判）
    QSet<QString> setConn;   // 20261104 ZJH 连接器的键（输入图 / 引用：工作区页签上连，不按值编辑）
    for (const ParamConnector& c : paramConnectors(flowEff, registry, strNode)) setConn.insert(c.strKey);   // 20261104 ZJH 与工作区同一份连接器
    QHash<QString, QString> mapExpParam;   // 20261104 ZJH 开放了的参数（键 → 开放名）
    for (const vision::ExposeItem& it : vision::readNodeExposes(*pNode)) {   // 20261104 ZJH 节点上的开放标记（坏项读的时候已跳过）
        if (it.eKind == vision::ExposeKind::Param) mapExpParam.insert(it.strRef, it.strName);   // 20261104 ZJH 只要参数类
    }
    // 20261104 ZJH 三档依次出组（判定 → 专家 → 显示，同原型与「+」菜单的分组顺序），组内按规格顺序
    for (const abi::ParamTier eTier : {abi::ParamTier::Judge, abi::ParamTier::Expert, abi::ParamTier::Display}) {
        WsSideGroup g;                  // 20261104 ZJH 这一组
        g.eTier = eTier;                // 20261104 ZJH 档
        g.strTier = wsTierName(eTier);  // 20261104 ZJH 档名（插件原文写法）
        for (const abi::ParamSpec& s : vecSpecs) {   // 20261104 ZJH 逐条规格
            if (s.tier != eTier) continue;                                 // 20261104 ZJH 不是这一档（现场档是工作区卡片、隐藏档不露）
            if (setConn.contains(s.strKey) || !editableKind(s)) continue;  // 20261104 ZJH 连接器、区域、按钮不进右栏（工作区页签 / 训练区）
            if (!wsParamVisible(s, vecSpecs, filled)) continue;            // 20261104 ZJH 依赖链此刻不满足：不露（改了上游当场重算）
            WsParamTab t = paramTab(s, filled, false);                     // 20261104 ZJH 一行 = 工作区页签同一份（值、范围、下拉、单位、悬停）
            t.strExposed = mapExpParam.value(s.strKey);                    // 20261104 ZJH 开放名（没开放 = 空）
            if (t.eKind == WsTabKind::Text) t.nRefFormat = pickerFormatOf(pNode->strType, t.strKey);   // 20261104 ZJH 文字行是引用时记下格式（同工作区）
            t.eScope = wsScopeOf(m.strType, t);                            // 20261104 ZJH 小标「方案 / 配方」（同工作区）
            g.vecRows.push_back(t);                                        // 20261104 ZJH 收下
        }
        if (!g.vecRows.isEmpty()) m.vecGroups.push_back(g);   // 20261104 ZJH 空组不列
    }
    // 20261104 ZJH PLC 写的分配表：值文字写摘要、不按多行（同工作区 P2-3 的口径）
    if (pNode->strType == QLatin1String(kPlcWriteType)) {
        const int nStart = filled.value(QStringLiteral("address"), 0).toInt();                                // 20261104 ZJH 起始地址
        const QString strSummary = plcRowsSummary(filled.value(QStringLiteral("rows")).toString(), nStart);   // 20261104 ZJH 摘要
        for (WsSideGroup& g : m.vecGroups) {   // 20261104 ZJH 逐组
            for (WsParamTab& t : g.vecRows) {  // 20261104 ZJH 逐行
                if (t.strKey != QLatin1String("rows") || t.eKind != WsTabKind::Text) continue;   // 20261104 ZJH 只管分配表那一行
                t.strValue = strSummary;   // 20261104 ZJH 摘要
                t.bMultiLine = false;      // 20261104 ZJH 不弹原文
            }
        }
    }
    return m;   // 20261104 ZJH 交回
}

// 20261104 ZJH P2a：群组的右栏模型（没有参数）
WsSideModel buildSideGroupParams(const QString& strGroup, const QStringList& lstMembers) {
    WsSideModel m;                                             // 20261104 ZJH 结果（缺省无效）
    if (strGroup.isEmpty() || lstMembers.size() < 2) return m;   // 20261104 ZJH 不成群组：无效（同 buildGroupWorkspace）
    m.bValid = true;                                   // 20261104 ZJH 有效
    m.bGroup = true;                                   // 20261104 ZJH 群组
    m.strNode = strGroup;                              // 20261104 ZJH 群组名（标题写它）
    m.strType = QString::fromLatin1(kToolGroupType);   // 20261104 ZJH 群组的专用类型名（同工作区）
    return m;                                          // 20261104 ZJH 一组都没有
}

// 20261104 ZJH P2a：老的单文件方案不分层，清掉每一行的小标
void clearWsSideScopes(WsSideModel& model) {
    for (WsSideGroup& g : model.vecGroups) {                    // 20261104 ZJH 逐组
        for (WsParamTab& t : g.vecRows) t.eScope = WsScope::None;   // 20261104 ZJH 逐行清
    }
}

// 20261104 ZJH P2a：右栏所有行的键
QStringList wsSideKeys(const WsSideModel& model) {
    QStringList lst;                                        // 20261104 ZJH 交回的键
    for (const WsSideGroup& g : model.vecGroups) {          // 20261104 ZJH 逐组
        for (const WsParamTab& t : g.vecRows) lst << t.strKey;   // 20261104 ZJH 逐行
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH P3c：检测排法里某一类工具缺省露哪几项结果（口径见头文件）
QStringList wsFieldBasicResults(const QString& strType, const abi::ParamSet& filled) {
    if (strType != QLatin1String("Caliper")) return {};   // i18n: skip（类型名）——别的工具照旧取前四个
    // 20261104 ZJH 卡尺：量测值 + 边 1 的行列；边对量宽才有第二条边（单边找位的 edge2* 恒是 NaN，露着只是一格「—」）
    QStringList lst{QStringLiteral("value"), QStringLiteral("edge1Row"), QStringLiteral("edge1Col")};
    if (filled.value(QStringLiteral("mode")).toString() != QLatin1String("pos")) lst << QStringLiteral("edge2Row") << QStringLiteral("edge2Col");   // 20261104 ZJH 边对：再加边 2
    return lst;   // 20261104 ZJH 交回
}

// 20261031 ZJH 出单个工具的工作区模型：参数与结果页签、前后卡片、触发卡片与加号候选
WsModel buildWorkspace(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strNode,
                       const QStringList& lstExtraParams, const QStringList& lstExtraResults,
                       const std::function<QString(const QString& strKey)>& fnValue, WsLayout eLayout) {
    WsModel m;                                              // 20261011 ZJH 结果（缺省无效）
    const bool bField = eLayout == WsLayout::Field;         // 20261104 ZJH P2b：检测排法（现场档全部上卡，不封顶）
    const vision::FlowNode* pNode = flowEff.node(strNode);  // 20261011 ZJH 选中的工具
    if (!pNode) return m;                                   // 20261011 ZJH 没选 / 不在
    m.bValid = true;  // 20261031 ZJH 找到了工具，模型有效
    m.strNode = strNode;  // 20261031 ZJH 选中的工具名
    m.strType = pNode->strType;  // 20261031 ZJH 它的类型名
    m.bCondition = pNode->strType == QLatin1String("Condition");   // i18n: skip（类型名）
    m.bEnabled = pNode->bEnabled;  // 20261031 ZJH 是否启用
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 这个类型的参数规格
    const abi::ParamSet filled = filledParams(*pNode, vecSpecs);                   // 20261031 ZJH 规格缺省补齐后的有效参数
    // 20261015 ZJH Q13c-T3：节点上的开放标记（参数键 → 开放名、字段 → 开放名）；开放了的一律露成页签、带开放名
    QHash<QString, QString> mapExpParam;    // 20261015 ZJH 开放了的参数
    QHash<QString, QString> mapExpResult;   // 20261015 ZJH 开放了的结果
    for (const vision::ExposeItem& it : vision::readNodeExposes(*pNode)) {   // 20261015 ZJH 坏项读的时候已跳过
        if (it.eKind == vision::ExposeKind::Param) mapExpParam.insert(it.strRef, it.strName);   // 20261015 ZJH 参数
        else mapExpResult.insert(it.strRef, it.strName);                                        // 20261015 ZJH 结果
    }
    // 20261011 ZJH ① 图像与引用页签（与体检同一份连接器）
    for (const ParamConnector& c : paramConnectors(flowEff, registry, strNode)) {
        WsParamTab t;  // 20261031 ZJH 一个图像或引用页签
        t.strKey = c.strKey;  // 20261031 ZJH 参数键
        t.strLabel = c.strLabel;  // 20261031 ZJH 显示名
        t.eKind = c.bImage ? WsTabKind::Image : WsTabKind::Ref;  // 20261031 ZJH 输入图的连接器做图像页签，其余做引用页签
        t.format = c.format;      // 20261031 ZJH 引用格式
        t.strValue = c.strValue;  // 20261031 ZJH 此刻连着什么，没连为空
        t.bUnset = c.bUnset;      // 20261031 ZJH 必填没连上或连的不在，页签标黄
        if (c.bImage) {   // 20261021 ZJH Q17：多张输入图按规格 bMultiKey 认（悬停提示带上规格里的层序要求）
            // 20261031 ZJH 在规格里找这个键，取多图标记与提示
            for (const abi::ParamSpec& sp : vecSpecs) {
                if (sp.strKey != c.strKey) continue;  // 20261031 ZJH 不是这个键就跳过
                t.bMultiKey = sp.bMultiKey;           // 20261031 ZJH 是否要多张输入图
                t.strTip = sp.strTip;                 // 20261031 ZJH 悬停提示
            }
        }
        m.vecParams.push_back(t);                     // 20261031 ZJH 收下这个页签
    }
    // 20261011 ZJH ② 参数页签。20261021 ZJH Q17-P1（设计 R1，取舍 D-d）：不只数值——数值 / 下拉 / 开关 / 文字 / 路径都做页签，
    //   现场档、此刻显示（依赖链往上都满足）的前三个缺省露出；现场档的区域与按钮进右上训练区；其余（含判定 / 专家 / 显示档）进「+」候选，按档分组
    QSet<QString> setConn;   // 20261021 ZJH 连接器已经做成页签的键（图像 / 引用：不再按值编辑）
    for (const WsParamTab& t : m.vecParams) setConn.insert(t.strKey);  // 20261031 ZJH 记下已经做成连接器页签的键
    // 20261031 ZJH 按键找规格行的小工具，找不到返回空指针
    auto specOf = [&vecSpecs](const QString& strKey) -> const abi::ParamSpec* {
        // 20261031 ZJH 线性找规格表
        for (const abi::ParamSpec& s : vecSpecs) {
            if (s.strKey == strKey) return &s;  // 20261031 ZJH 找到即返回它的地址
        }
        return nullptr;         // 20261031 ZJH 没有这个键
    };
    QStringList lstEditKeys;    // 20261021 ZJH 现场档、显示着的可编辑参数（规格顺序）：缺省露出从这里取
    QStringList lstOfferKeys;   // 20261021 ZJH 不是隐藏档、显示着、不是连接器的全部参数：「+」从这里出
    // 20261031 ZJH 逐条规格筛出能露的参数
    for (const abi::ParamSpec& s : vecSpecs) {
        // 20261031 ZJH 隐藏档、已是连接器、此刻因依赖不显示的都跳过
        if (s.tier == abi::ParamTier::Hidden || setConn.contains(s.strKey) || !wsParamVisible(s, vecSpecs, filled)) continue;
        lstOfferKeys << s.strKey;  // 20261031 ZJH 进加号候选的总表
        if (s.tier == abi::ParamTier::Field && editableKind(s)) lstEditKeys << s.strKey;  // 20261031 ZJH 现场档的可编辑参数进缺省露出表
    }
    // 20261021 ZJH 「+」加过的：节点上存的（取舍 D-b）在前，会话里刚加的在后
    QStringList lstExtraP, lstExtraR;   // 20261021 ZJH 合起来的参数键 / 结果字段
    vision::readNodeWsTabs(*pNode, &lstExtraP, &lstExtraR);  // 20261031 ZJH 读节点上存着的加号页签
    for (const QString& strK : lstExtraParams) {   // 20261021 ZJH 会话里刚加的（节点上存的在前，去重）
        if (!lstExtraP.contains(strK)) lstExtraP << strK;    // 20261031 ZJH 没有才追加，避免重复
    }
    for (const QString& strK : lstExtraResults) {   // 20261021 ZJH 结果同理
        if (!lstExtraR.contains(strK)) lstExtraR << strK;    // 20261031 ZJH 没有才追加，避免重复
    }
    QStringList lstShown;   // 20261011 ZJH 已做成页签的
    for (const QString& strKey : lstEditKeys) {   // 20261021 ZJH 缺省露出的前三个（20261104 ZJH P2b：检测排法全部露）
        if (!bField && lstShown.size() >= kWsBasicParams) break;  // 20261031 ZJH 露够三个就停（20261104 ZJH 只在旧样子里封顶）
        m.vecParams.push_back(paramTab(*specOf(strKey), filled, false));  // 20261031 ZJH 按规格建页签，不是加号加的
        lstShown << strKey;                        // 20261031 ZJH 记为已露
    }
    for (const QString& strKey : lstOfferKeys) {   // 20261021 ZJH 现场档的区域与按钮：右上训练区
        const abi::ParamSpec* p = specOf(strKey);  // 20261031 ZJH 取这个键的规格
        if (p->tier != abi::ParamTier::Field || editableKind(*p)) continue;  // 20261031 ZJH 只收现场档的区域与按钮
        m.vecParams.push_back(paramTab(*p, filled, false));                  // 20261031 ZJH 建页签，它会被摆进训练区
        lstShown << strKey;                     // 20261031 ZJH 记为已露
    }
    for (const QString& strKey : lstExtraP) {   // 20261021 ZJH 「+」加的（不认识的键 / 此刻藏着的跳过）
        if (!lstOfferKeys.contains(strKey) || lstShown.contains(strKey)) continue;  // 20261031 ZJH 不在候选里或已经露着的跳过
        m.vecParams.push_back(paramTab(*specOf(strKey), filled, true));             // 20261031 ZJH 按加号加的那类建页签，能收起
        lstShown << strKey;                     // 20261031 ZJH 记为已露
    }
    // 20261015 ZJH Q13c-T3：开放了的参数一律露着（排在「+」加的后面，跨会话也在）。Q13c 评审 B-M2：不论档位（页面「添加」开放的专家档参数也露）
    for (const abi::ParamSpec& s : vecSpecs) {
        if (!editableKind(s) || !mapExpParam.contains(s.strKey) || lstShown.contains(s.strKey) || setConn.contains(s.strKey)) continue;   // 20261015 ZJH 区域 / 按钮 / 没开放 / 已经露着
        m.vecParams.push_back(paramTab(s, filled, true));  // 20261015 ZJH 按「+」加的那类建页签（bExtra = 真，能收起）
        lstShown << s.strKey;  // 20261015 ZJH 记为已露，后面不再进「更多」候选
    }
    for (WsParamTab& t : m.vecParams) t.strExposed = mapExpParam.value(t.strKey);   // 20261015 ZJH Q13c-T3：页签带开放名（没开放 = 空）
    // 20261021 ZJH 「+」候选：按档分组（现场 → 判定 → 专家 → 显示），组内规格顺序
    for (const abi::ParamTier eTier : {abi::ParamTier::Field, abi::ParamTier::Judge, abi::ParamTier::Expert, abi::ParamTier::Display}) {
        // 20261031 ZJH 组内按规格顺序收这一档还没露的
        for (const QString& strKey : lstOfferKeys) {
            const abi::ParamSpec* p = specOf(strKey);  // 20261031 ZJH 取这个键的规格
            if (p->tier != eTier || lstShown.contains(strKey)) continue;  // 20261031 ZJH 不是这一档或已经露着的跳过
            WsMoreItem it;  // 20261031 ZJH 加号菜单里的一项
            it.strKey = strKey;                        // 20261031 ZJH 参数键
            it.strLabel = p->strLabel.isEmpty() ? strKey : p->strLabel;   // 20261031 ZJH 显示名，规格没写就用键名
            it.strTier = wsTierName(eTier);            // 20261031 ZJH 档名，菜单按它分组
            it.strValue = valueText(*p, filled.value(strKey));            // 20261031 ZJH 此刻的值文字，写在菜单项右边
            m.vecMoreParams.push_back(it);             // 20261031 ZJH 收进候选项
            m.lstMoreParams << strKey;                 // 20261031 ZJH 键表与候选项同序同数
        }
    }
    // 20261011 ZJH ③ 结果页签：单值与图（多值、叠加、检查项不列）；前四个 + 「+」加的；其余进候选
    QVector<abi::FieldDesc> vecCand;   // 20261011 ZJH 能做结果页签的字段（声明顺序）
    // 20261031 ZJH 筛出能做结果页签的字段
    for (const abi::FieldDesc& fd : registry.outputFields(pNode->strType)) {
        if (fd.bMultiRow || vision::fieldKindOf(fd) == vision::FieldKind::List) continue;  // 20261031 ZJH 多行与列表类的不做页签
        vecCand.push_back(fd);         // 20261031 ZJH 收进候选
    }
    QStringList lstShownRes;   // 20261011 ZJH 已做成页签的字段
    // 20261031 ZJH 把一个字段建成结果页签的小工具
    auto resultTab = [&](const abi::FieldDesc& fd, bool bExtra) {
        WsResultTab r;         // 20261031 ZJH 要返回的结果页签
        r.strField = fd.strName;  // 20261031 ZJH 字段名
        r.strLabel = fd.strDisplay.isEmpty() ? fd.strName : fd.strDisplay;  // 20261031 ZJH 显示名，没写就用字段名
        r.bImage = vision::fieldKindOf(fd) == vision::FieldKind::Image;     // 20261031 ZJH 图像字段做图标页签
        // 20261031 ZJH 不是图才取上次的值文字，按工具名点字段名去问
        r.strValue = (!r.bImage && fnValue) ? fnValue(strNode + QLatin1Char('.') + fd.strName) : QString();
        r.bExtra = bExtra;  // 20261031 ZJH 是否为加号加出来的
        r.strExposed = mapExpResult.value(fd.strName);   // 20261015 ZJH Q13c-T3：开放名（没开放 = 空）
        r.strUnit = fd.strUnit;   // 20261102 ZJH P3-2：字段描述里的单位（「未标定」提示认像素结果用）
        return r;           // 20261031 ZJH 返回建好的结果页签
    };
    // 20261104 ZJH P3c：检测排法里这一类工具有自己的缺省读数（卡尺按量测模式），没有就照旧取前四个
    const QStringList lstFieldBasic = bField ? wsFieldBasicResults(pNode->strType, filled) : QStringList();
    if (!lstFieldBasic.isEmpty()) {
        // 20261104 ZJH 按给的顺序露（候选里没有的字段跳过：插件改了输出也不出空读数）
        for (const QString& strField : lstFieldBasic) {
            for (const abi::FieldDesc& fd : vecCand) {
                if (fd.strName != strField || lstShownRes.contains(strField)) continue;   // 20261104 ZJH 不是它 / 已露
                m.vecResults.push_back(resultTab(fd, false));                            // 20261104 ZJH 建结果页签，不是加号加的
                lstShownRes << strField;                                                 // 20261104 ZJH 记为已露
            }
        }
    } else {
        // 20261031 ZJH 缺省露出前四个结果
        for (const abi::FieldDesc& fd : vecCand) {
            if (lstShownRes.size() >= kWsBasicResults) break;  // 20261031 ZJH 露够四个就停
            m.vecResults.push_back(resultTab(fd, false));      // 20261031 ZJH 建结果页签，不是加号加的
            lstShownRes << fd.strName;                // 20261031 ZJH 记为已露
        }
    }
    for (const QString& strField : lstExtraR) {   // 20261021 ZJH Q17-P1：节点上存的 + 会话里加的
        if (lstShownRes.contains(strField)) continue;  // 20261031 ZJH 已经露着的跳过
        // 20261031 ZJH 在候选里找这个字段
        for (const abi::FieldDesc& fd : vecCand) {
            if (fd.strName != strField) continue;      // 20261031 ZJH 不是这个字段就跳过
            m.vecResults.push_back(resultTab(fd, true));  // 20261031 ZJH 建结果页签，能收起
            lstShownRes << strField;                      // 20261031 ZJH 记为已露
        }
    }
    for (const abi::FieldDesc& fd : vecCand) {   // 20261015 ZJH Q13c-T3：开放了的结果一律露着（排在「+」加的后面）
        if (!mapExpResult.contains(fd.strName) || lstShownRes.contains(fd.strName)) continue;   // 20261015 ZJH 没开放 / 已经露着
        m.vecResults.push_back(resultTab(fd, true));  // 20261015 ZJH 按「+」加的那类建结果页签
        lstShownRes << fd.strName;  // 20261015 ZJH 记为已露，后面不再进「更多」候选
    }
    // 20261031 ZJH 剩下没露的结果进加号候选
    for (const abi::FieldDesc& fd : vecCand) {
        if (!lstShownRes.contains(fd.strName)) m.lstMoreResults << fd.strName;  // 20261031 ZJH 没露才进候选
    }
    // 20261011 ZJH ④ 前序卡片：它读谁（按槽位顺序），外加跟随基准时的第一个前驱
    for (const vision::NodeRefHit& hit : vision::referencedTargets(pNode->strType, pNode->params, vecSpecs)) {
        const vision::FlowNode* pSrc = flowEff.node(hit.target.strNode);  // 20261031 ZJH 它读的那个工具
        if (!pSrc) continue;   // 20261011 ZJH 指着不在的：页签标黄就够了
        WsCard c;              // 20261031 ZJH 一张前序卡片
        c.strNode = pSrc->strName;  // 20261031 ZJH 源工具名
        c.strType = pSrc->strType;  // 20261031 ZJH 源工具的类型
        c.strTabKey = hit.strKey;   // 20261031 ZJH 落到本工具的哪个参数页签
        if (hit.format == vision::NodeRefFormat::NameList) c.strLabel = fieldLabel(registry, pSrc->strType, QLatin1String(abi::kFieldOk));   // 20261011 ZJH 点名：读它的「通过」
        else if (hit.target.strField.isEmpty()) c.strLabel = QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "整个工具");                                                            // 20261011 ZJH 整节点引用
        else c.strLabel = fieldLabel(registry, pSrc->strType, hit.target.strField);  // 20261031 ZJH 单字段引用：写源字段的显示名
        c.strOtherKey = hit.target.strField;   // 20261011 ZJH 源的字段
        m.vecPred.push_back(c);                // 20261031 ZJH 收进前序卡片
    }
    const QStringList lstPred = flowEff.predecessors(strNode);   // 20261011 ZJH 前驱（边的顺序）
    // 20261031 ZJH 有前驱且本工具跟随基准时，加一张基准卡片
    if (!lstPred.isEmpty() && vision::followsBase(pNode->strType, pNode->params, &registry)) {
        // 20261031 ZJH 第一个前驱还在流程里才加
        if (const vision::FlowNode* pFirst = flowEff.node(lstPred.first())) {
            m.vecPred.push_back(WsCard{pFirst->strName, pFirst->strType, QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "基准"), QString(), ToolEdgeKind::Data});   // 20261011 ZJH 基准沿第一个前驱
        }
        // 20261101 ZJH F2（用户 11-01「卡尺跟着谁走看不出来」）：实际发基准的那一个（沿首前驱往上、跳过只接力的；与引擎同口径）。
        // 基准卡片写的是首前驱，它常常只是接力的（预处理、找顶点没开输出基准），标题旁这一句才是真正的提供者
        m.strFollowBase = vision::baseProducerOf(flowEff, registry, strNode);
    }
    // 20261011 ZJH ⑤ 输入触发：不带数据的入边
    for (const QString& strP : lstPred) {
        const ToolEdgeKind eKind = toolEdgeKind(flowEff, &registry, strP, strNode);  // 20261031 ZJH 这条入边的种类
        if (eKind == ToolEdgeKind::Data) continue;  // 20261031 ZJH 带数据的边已在前序卡片里，跳过
        const vision::FlowNode* pP = flowEff.node(strP);  // 20261031 ZJH 源工具
        if (!pP) continue;  // 20261031 ZJH 源不在就跳过
        // 20261011 ZJH Q2d：从条件连进来的写「条件」/「默认」（MERLIC 卡片写源工具与分支名），其余写「触发」
        const QString strLabel = eKind == ToolEdgeKind::Gate       ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "条件")
                                 : eKind == ToolEdgeKind::GateElse ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "默认")
                                                                    : QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "触发");
        m.vecTrigIn.push_back(WsCard{strP, pP->strType, strLabel, QString(), eKind});  // 20261031 ZJH 收进输入触发卡片
    }
    // 20261011 ZJH ⑥ 后续卡片：谁读它（按拓扑序、槽位顺序），外加以它为第一前驱、跟随基准的
    QString strErr;   // 20261011 ZJH 成环说明（不用）
    QStringList lstOrder = vision::Flow::topoOrder(flowEff, &strErr);  // 20261031 ZJH 拓扑序，后续卡片按流程前后排
    // 20261031 ZJH 拓扑序不全说明成环，退回按节点声明顺序
    if (lstOrder.size() != flowEff.nodes.size()) {
        lstOrder.clear();  // 20261031 ZJH 丢掉残缺的排序
        for (const vision::FlowNode& n : flowEff.nodes) lstOrder << n.strName;  // 20261031 ZJH 按节点表的顺序列全
    }
    // 20261031 ZJH 逐个看别的工具读不读本工具
    for (const QString& strN : lstOrder) {
        if (strN == strNode) continue;  // 20261031 ZJH 跳过本工具自己
        const vision::FlowNode* pN = flowEff.node(strN);  // 20261031 ZJH 取这个工具
        if (!pN) continue;              // 20261031 ZJH 不在就跳过
        const QVector<abi::ParamSpec> vecSpecsN = registry.paramSpecs(pN->strType);                      // 20261031 ZJH 它的参数规格
        // 20261031 ZJH 它引用的每个目标
        for (const vision::NodeRefHit& hit : vision::referencedTargets(pN->strType, pN->params, vecSpecsN)) {
            if (hit.target.strNode != strNode) continue;  // 20261031 ZJH 不是指向本工具的跳过
            QString strTab = hit.target.strField;                                                        // 20261011 ZJH 出自哪个结果页签
            if (hit.format == vision::NodeRefFormat::NameList) strTab = QLatin1String(abi::kFieldOk);    // 20261011 ZJH 点名读「通过」
            m.vecSucc.push_back(WsCard{strN, pN->strType, paramLabel(vecSpecsN, hit.strKey), strTab, ToolEdgeKind::Data, hit.strKey});   // 20261011 ZJH 带上读它的参数键（断开用）
        }
        const QStringList lstPredN = flowEff.predecessors(strN);  // 20261031 ZJH 它的前驱，看第一个是不是本工具
        // 20261031 ZJH 本工具是它的第一前驱且它跟随基准，加一张基准卡片
        if (!lstPredN.isEmpty() && lstPredN.first() == strNode && vision::followsBase(pN->strType, pN->params, &registry)) {
            // 20261031 ZJH 后续基准卡片，标签写基准
            m.vecSucc.push_back(WsCard{strN, pN->strType, QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "基准"), QString(), ToolEdgeKind::Data});
        }
    }
    // 20261011 ZJH ⑦ 输出触发：不带数据的出边（按边的顺序）
    for (const vision::FlowEdge& e : flowEff.edges) {
        if (e.strFrom != strNode) continue;  // 20261031 ZJH 只看本工具发出的边
        const ToolEdgeKind eKind = toolEdgeKind(flowEff, &registry, strNode, e.strTo);  // 20261031 ZJH 这条出边的种类
        if (eKind == ToolEdgeKind::Data) continue;  // 20261031 ZJH 带数据的边已在后续卡片里，跳过
        const vision::FlowNode* pS = flowEff.node(e.strTo);  // 20261031 ZJH 目标工具
        if (!pS) continue;                       // 20261031 ZJH 目标不在就跳过
        if (eKind == ToolEdgeKind::GateElse) {   // 20261011 ZJH Q2d：条件的默认支单列（工作区下沿的「默认」页签）
            // 20261031 ZJH 默认支卡片，标签写默认
            m.vecElseOut.push_back(WsCard{e.strTo, pS->strType, QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "默认"), QString(), eKind});
            continue;
        }
        // 20261031 ZJH 条件支写条件，普通触发写触发
        m.vecTrigOut.push_back(WsCard{e.strTo, pS->strType, eKind == ToolEdgeKind::Gate ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "条件") : QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "触发"), QString(), eKind});
    }
    // 20261021 ZJH Q17 评审 B-F3：文字页签是引用（发送模板这类）时记下格式——部件给「选引用…」、编辑器写之前过引用闸
    for (WsParamTab& t : m.vecParams) {
        if (t.eKind == WsTabKind::Text) t.nRefFormat = pickerFormatOf(pNode->strType, t.strKey);  // 20261031 ZJH 文字页签记下引用格式，不是引用时为负一
    }
    for (WsParamTab& t : m.vecParams) t.eScope = wsScopeOf(m.strType, t);   // 20261024 ZJH P2-a5：小标「方案 / 配方」
    // 20261111 ZJH 几何运算「取卡尺的边」：所选卡尺是单边模式时，第二边 / 两边中点列着但灰掉（当前值已是它们时不改值）；说明与属性表同一句
    for (WsParamTab& t : m.vecParams) {
        if (t.eKind != WsTabKind::Enum) continue;   // 20261111 ZJH 只有下拉页签
        // 20261111 ZJH 评审：用追加不用覆盖——别处（相机灰项等）可能已往 lstEnumOff 里放了灰掉的取值，顺序一换就会互相冲掉
        const QStringList lstGeoOff = vision::geoCalcEdgeOffValues(flowEff, *pNode, t.strKey, &registry);   // 20261111 ZJH 不可选的取值
        t.lstEnumOff += lstGeoOff;                                       // 20261111 ZJH 追加到已有的灰项后面
        if (!lstGeoOff.isEmpty()) t.strEnumOffWhy = geoCalcEdgeOffWhy();   // 20261111 ZJH 灰项的悬停说明（只在几何运算给出灰项时写）
    }
    // 20261101 ZJH P2-3（用户 11-01 现场走查：输出分配表是 JSON 原文、工作区显示 []）：PLC 写的分配表格写摘要「N 项 · D起–D止」/「点这里选要写的结果」，
    // 不再按 JSON 弹原文编辑框（部件点它开表格）；「+」右列同样写摘要。地址从起始地址参数起算（有效值，缺了取规格缺省）
    if (pNode->strType == QLatin1String(kPlcWriteType)) {
        const int nStart = filled.value(QStringLiteral("address"), 0).toInt();                       // 20261101 ZJH 起始地址
        const QString strSummary = plcRowsSummary(filled.value(QStringLiteral("rows")).toString(), nStart);   // 20261101 ZJH 摘要
        // 20261101 ZJH 分配表页签：值文字换成摘要、不按多行弹框
        for (WsParamTab& t : m.vecParams) {
            if (t.strKey != QLatin1String("rows") || t.eKind != WsTabKind::Text) continue;   // 20261101 ZJH 只管分配表那一格
            t.strValue = strSummary;   // 20261101 ZJH 页签上写摘要
            t.bMultiLine = false;      // 20261101 ZJH 不弹原文编辑框
        }
        // 20261101 ZJH 「+」右列：同样写摘要
        for (WsMoreItem& it : m.vecMoreParams) {
            if (it.strKey == QLatin1String("rows")) it.strValue = strSummary;   // 20261101 ZJH 只管分配表那一项
        }
    }
    return m;   // 20261011 ZJH 返回
}

// 20261031 ZJH 出群组的工作区模型：只露连到组外的参数、结果与卡片
WsModel buildGroupWorkspace(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strGroup, const QStringList& lstMembers,
                            const QHash<QString, QStringList>& mapExtraParams, const QHash<QString, QStringList>& mapExtraResults,
                            const std::function<QString(const QString& strKey)>& fnValue, WsLayout eLayout) {
    WsModel m;   // 20261011 ZJH 结果（缺省无效）
    // 20261011 ZJH 成员按拓扑序走（页签与卡片按流程前后排；MERLIC 图像取最后加的工具）
    QString strErr;   // 20261011 ZJH 成环说明（不用）
    QStringList lstOrder = vision::Flow::topoOrder(flowEff, &strErr);  // 20261031 ZJH 拓扑序，成员按流程前后排
    // 20261031 ZJH 拓扑序不全说明成环，退回按节点声明顺序
    if (lstOrder.size() != flowEff.nodes.size()) {
        lstOrder.clear();  // 20261031 ZJH 丢掉残缺的排序
        for (const vision::FlowNode& n : flowEff.nodes) lstOrder << n.strName;  // 20261031 ZJH 按节点表的顺序列全
    }
    QStringList lstIn;   // 20261011 ZJH 在流程里的成员（拓扑序）
    // 20261031 ZJH 按拓扑序挑出在流程里的成员
    for (const QString& n : lstOrder) {
        if (lstMembers.contains(n)) lstIn << n;             // 20261031 ZJH 是成员才收
    }
    if (strGroup.isEmpty() || lstIn.size() < 2) return m;   // 20261011 ZJH 不成群组：无效
    const QSet<QString> setMembers(lstIn.cbegin(), lstIn.cend());  // 20261031 ZJH 成员集合，判组内组外用
    m.bValid = true;  // 20261031 ZJH 群组成立，模型有效
    m.bGroup = true;  // 20261031 ZJH 标成群组
    m.strNode = strGroup;  // 20261031 ZJH 工具名写群组名
    m.strType = QString::fromLatin1(kToolGroupType);  // 20261031 ZJH 类型写群组的专用类型名
    m.lstMembers = lstMembers;                        // 20261031 ZJH 成员表按调用方给的原样带上
    m.bEnabled = false;   // 20261011 ZJH 有一个成员启用就算启用（下面逐个看）
    QVector<WsParamTab> vecImage, vecRef, vecNum;   // 20261011 ZJH 按种类分开收：图像 → 引用 → 数值（MERLIC 图标参数在左）
    QSet<QString> setCard;   // 20261011 ZJH 卡片去重：（列, 工具, 页签, 种类）——同一组外工具连到同一页签只留一张
    // 20261031 ZJH 加卡片的小工具：同一列里同一键只加一次
    auto addCard = [&setCard](QVector<WsCard>& vec, const QString& strList, const WsCard& c) {
        // 20261031 ZJH 去重键由列、工具、页签、种类用不可见分隔符拼成
        const QString strKey = strList + QChar(0x1f) + c.strNode + QChar(0x1f) + c.strTabKey + QChar(0x1f) + QString::number(static_cast<int>(c.eKind));
        if (setCard.contains(strKey)) return;  // 20261031 ZJH 已经有了就不再加
        setCard.insert(strKey);                // 20261031 ZJH 记下这个键
        vec.push_back(c);                      // 20261031 ZJH 收进这一列
    };
    // 20261031 ZJH 逐个成员挑跨边界的页签与卡片
    for (const QString& strM : lstIn) {
        const vision::FlowNode* pM = flowEff.node(strM);  // 20261031 ZJH 取成员节点
        if (!pM) continue;  // 20261031 ZJH 成员不在流程里就跳过
        if (pM->bEnabled) m.bEnabled = true;              // 20261031 ZJH 有一个成员启用，群组就算启用
        // 20261011 ZJH 成员自己的工作区模型（「+」加过的照带）——下面只挑跨边界的
        const WsModel mm = buildWorkspace(flowEff, registry, strM, mapExtraParams.value(strM), mapExtraResults.value(strM), fnValue, eLayout);
        auto idOf = [&strM](const QString& strKey) { return strKey.isEmpty() ? QString() : strM + QLatin1Char('.') + strKey; };   // 20261011 ZJH 页签标识
        // 20261011 ZJH ① 参数：图像 / 引用读组外的、或标黄的（必填没连 / 连的不在）；数值照成员自己露着的（常用 + 「+」加的）
        for (WsParamTab t : mm.vecParams) {
            t.strOwner = strM;  // 20261031 ZJH 记下这个页签属于哪个成员
            if (t.eKind != WsTabKind::Image && t.eKind != WsTabKind::Ref) {   // 20261021 ZJH Q17-P1：数值之外的可编辑页签同样照露
                if (!t.bTraining) vecNum.push_back(t);                          // 20261021 ZJH 区域 / 按钮（训练区）不进群组
                continue;
            }
            bool bOutside = false;   // 20261011 ZJH 读组外的工具
            // 20261031 ZJH 引用里有任何一个目标不是成员，就算读组外
            for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) bOutside = bOutside || !setMembers.contains(tg.strNode);
            if (!bOutside && !t.bUnset) continue;   // 20261011 ZJH 组内连组内的、没连的可选：不露
            (t.eKind == WsTabKind::Image ? vecImage : vecRef).push_back(t);  // 20261031 ZJH 图像页签与引用页签分开收
        }
        // 20261011 ZJH ② 结果：组外在读的 + 「+」加过的（同普通工具：多值、叠加不列）
        QStringList lstReadOut;   // 20261011 ZJH 组外在读的字段
        // 20261031 ZJH 看成员的后续卡片里哪些字段被组外读着
        for (const WsCard& c : mm.vecSucc) {
            // 20261031 ZJH 组外工具读的、有页签键的、没收过的字段记下
            if (!setMembers.contains(c.strNode) && !c.strTabKey.isEmpty() && !lstReadOut.contains(c.strTabKey)) lstReadOut << c.strTabKey;
        }
        const QStringList lstExtraR = mapExtraResults.value(strM);           // 20261031 ZJH 这个成员加号加过的结果
        QHash<QString, QString> mapExpR;   // 20261015 ZJH Q13c-T3：成员开放了的结果（字段 → 开放名）——照露（同 MERLIC：组合前加成 MVApp 结果的那一类）
        for (const vision::ExposeItem& it : vision::readNodeExposes(*pM)) {  // 20261015 ZJH 读这个成员节点上的全部开放标记
            if (it.eKind == vision::ExposeKind::Result) mapExpR.insert(it.strRef, it.strName);  // 20261015 ZJH 只收结果类（参数类另由参数页签处理）
        }
        // 20261031 ZJH 逐个看成员能做页签的输出字段
        for (const abi::FieldDesc& fd : registry.outputFields(pM->strType)) {
            if (fd.bMultiRow || vision::fieldKindOf(fd) == vision::FieldKind::List) continue;   // 20261031 ZJH 多行与列表类的不做页签
            const bool bOut = lstReadOut.contains(fd.strName);    // 20261031 ZJH 组外在读
            const bool bExtra = lstExtraR.contains(fd.strName);   // 20261031 ZJH 加号加过
            const bool bExposed = mapExpR.contains(fd.strName);   // 20261015 ZJH Q13c-T3：开放了
            if (!bOut && !bExtra && !bExposed) continue;  // 20261015 ZJH 组外没读、没「+」加、也没开放：群组里不露
            WsResultTab r;  // 20261031 ZJH 一个结果页签
            r.strField = fd.strName;                      // 20261031 ZJH 字段名
            r.strLabel = fd.strDisplay.isEmpty() ? fd.strName : fd.strDisplay;  // 20261031 ZJH 显示名，没写就用字段名
            r.bImage = vision::fieldKindOf(fd) == vision::FieldKind::Image;     // 20261031 ZJH 图像字段做图标页签
            // 20261031 ZJH 不是图才取上次的值文字，按成员名点字段名去问
            r.strValue = (!r.bImage && fnValue) ? fnValue(strM + QLatin1Char('.') + fd.strName) : QString();
            r.bExtra = (bExtra || bExposed) && !bOut;   // 20261015 ZJH Q13c-T3：开放了的同「+」加的
            r.strExposed = mapExpR.value(fd.strName);   // 20261015 ZJH Q13c-T3：开放名
            r.strUnit = fd.strUnit;                     // 20261102 ZJH P3-2：字段描述里的单位（「未标定」提示认像素结果用）
            r.strOwner = strM;  // 20261031 ZJH 记下属于哪个成员
            m.vecResults.push_back(r);                  // 20261031 ZJH 收进结果页签
        }
        // 20261011 ZJH ③ 卡片：只连组外的；页签键换成标识，记下是哪个成员
        for (WsCard c : mm.vecPred) {
            if (setMembers.contains(c.strNode)) continue;  // 20261031 ZJH 组内连组内的不出卡片
            c.strOwner = strM;  // 20261031 ZJH 记下是哪个成员连出去的
            c.strTabKey = idOf(c.strTabKey);               // 20261031 ZJH 页签键换成成员点键的标识
            addCard(m.vecPred, QStringLiteral("p"), c);    // 20261031 ZJH 收进前序列，同一组外工具同一页签只留一张
        }
        // 20261031 ZJH 后续卡片同理：只留连到组外的
        for (WsCard c : mm.vecSucc) {
            if (setMembers.contains(c.strNode)) continue;  // 20261031 ZJH 组内的跳过
            c.strOwner = strM;  // 20261031 ZJH 记下是哪个成员
            c.strTabKey = idOf(c.strTabKey);               // 20261031 ZJH 页签键换成成员点键的标识
            addCard(m.vecSucc, QStringLiteral("s"), c);    // 20261031 ZJH 收进后续列
        }
        // 20261031 ZJH 输入触发同理
        for (WsCard c : mm.vecTrigIn) {
            if (setMembers.contains(c.strNode)) continue;  // 20261031 ZJH 组内的跳过
            c.strOwner = strM;  // 20261031 ZJH 记下是哪个成员
            addCard(m.vecTrigIn, QStringLiteral("i"), c);  // 20261031 ZJH 收进输入触发列
        }
        // 20261011 ZJH 输出触发：条件成员的两支也并在这一列（群组没有分支页签；卡片上写着「条件」/「默认」）
        for (const QVector<WsCard>* pVec : {&mm.vecTrigOut, &mm.vecElseOut}) {
            // 20261031 ZJH 两支里连到组外的才收
            for (WsCard c : *pVec) {
                if (setMembers.contains(c.strNode)) continue;  // 20261031 ZJH 组内的跳过
                c.strOwner = strM;  // 20261031 ZJH 记下是哪个成员
                addCard(m.vecTrigOut, QStringLiteral("o"), c);  // 20261031 ZJH 收进输出触发列
            }
        }
    }
    m.vecParams << vecImage << vecRef << vecNum;                     // 20261031 ZJH 按图像、引用、数值的顺序拼成参数页签
    // 20261024 ZJH P2-a5：小标按页签所属成员的类型定
    for (WsParamTab& t : m.vecParams) {
        const vision::FlowNode* pOwner = flowEff.node(t.strOwner);   // 20261024 ZJH 这个页签属于哪个成员
        t.eScope = pOwner ? wsScopeOf(pOwner->strType, t) : WsScope::None;   // 20261024 ZJH 成员不在：不标
    }
    return m;   // 20261011 ZJH 返回
}

namespace {
// 20261104 ZJH P2b：一串工具名写成「A」「B」（按出现的先后、去重）
QString quotedNodes(const QStringList& lstNodes) {
    QString str;   // 20261104 ZJH 交回的字
    for (const QString& strNode : lstNodes) str += QStringLiteral("「") + strNode + QStringLiteral("」");   // i18n: skip（引号拼工具名）
    return str;    // 20261104 ZJH 交回
}
}  // namespace

// 20261104 ZJH P2b：标题那一句的各段（口径见头文件）
QVector<WsInputSeg> wsInputSegments(const WsModel& model) {
    QVector<WsInputSeg> vec;            // 20261104 ZJH 交回的各段
    if (!model.bValid) return vec;      // 20261104 ZJH 没选工具：一段都没有
    QVector<const WsParamTab*> vecConn;  // 20261104 ZJH 连接器（输入图 / 引用；模型顺序）
    for (const WsParamTab& t : model.vecParams) {
        if (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) vecConn.push_back(&t);   // 20261104 ZJH 只收连接器
    }
    // 20261104 ZJH 一个连接器都没有：说接在前序 / 输入触发卡片上的工具后面；都没有 = 工位的第一个工具（群组不说）
    if (vecConn.isEmpty()) {
        QStringList lstNodes;   // 20261104 ZJH 卡片上的工具（去重、保序）
        for (const QVector<WsCard>* pVec : {&model.vecPred, &model.vecTrigIn}) {   // 20261104 ZJH 前序在前、输入触发在后
            for (const WsCard& c : *pVec) {
                if (!lstNodes.contains(c.strNode)) lstNodes << c.strNode;   // 20261104 ZJH 没收过才收
            }
        }
        if (!lstNodes.isEmpty()) {   // 20261104 ZJH 有卡片
            vec.push_back(WsInputSeg{QString(), QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "← 接在%1后面").arg(quotedNodes(lstNodes)), false});
        } else if (!model.bGroup) {  // 20261104 ZJH 单个工具、前面什么都没有
            vec.push_back(WsInputSeg{QString(), QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "工位的第一个工具"), false});
        }
        return vec;   // 20261104 ZJH 交回
    }
    const bool bSingle = vecConn.size() == 1;   // 20261104 ZJH 只有一个连接器：不写参数名
    for (const WsParamTab* p : vecConn) {       // 20261104 ZJH 一个连接器一段
        QStringList lstNodes;   // 20261104 ZJH 它引用的工具（去重、保序）
        for (const vision::NodeRefTarget& tg : vision::refsIn(p->format, p->strValue)) {
            if (!tg.strNode.isEmpty() && !lstNodes.contains(tg.strNode)) lstNodes << tg.strNode;   // 20261104 ZJH 没收过才收
        }
        if (lstNodes.isEmpty() && !p->strValue.trimmed().isEmpty()) lstNodes << p->strValue.trimmed();   // 20261104 ZJH 填了但拆不出引用（形状不对）：原样写
        QString strState;    // 20261104 ZJH 这一段的状态那半句
        bool bWarn = false;  // 20261104 ZJH 标黄
        if (lstNodes.isEmpty()) {   // 20261104 ZJH 没连
            bWarn = p->bUnset;      // 20261104 ZJH 必填没连标黄；可不连的不标
            strState = p->bUnset ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "必填，还没连")
                                 : QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "没连");
        } else if (p->bUnset) {     // 20261104 ZJH 连着但连不上（工具不在 / 字段不在 / 还是占位缺省）
            bWarn = true;           // 20261104 ZJH 标黄
            strState = QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "%1连不上").arg(quotedNodes(lstNodes));
        } else {                    // 20261104 ZJH 连着、连得上
            strState = QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "接在%1后面").arg(quotedNodes(lstNodes));
        }
        const QString strName = p->strOwner.isEmpty() ? trTool(p->strLabel) : p->strOwner + QLatin1Char('.') + trTool(p->strLabel);   // 20261104 ZJH 参数名（群组写「成员.名」）
        QString strText;   // 20261104 ZJH 这一段的字
        if (bSingle) strText = strState;   // 20261104 ZJH 只有一个：不写参数名
        else if (lstNodes.isEmpty() || p->bUnset) strText = QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "%1：%2").arg(strName, strState);   // 20261104 ZJH 状态句：「名：状态」
        else strText = strName + strState;   // 20261104 ZJH 连着：「名接在…后面」（一句话读下来）
        if (vec.isEmpty()) strText = QStringLiteral("← ") + strText;   // i18n: skip（箭头）——第一段前面带箭头
        vec.push_back(WsInputSeg{p->tabId(), strText, bWarn});   // 20261104 ZJH 收下
    }
    return vec;   // 20261104 ZJH 交回
}

// 20261104 ZJH P2b：各段拼成一句
QString wsInputLine(const QVector<WsInputSeg>& vecSegs) {
    QStringList lst;   // 20261104 ZJH 各段的字
    for (const WsInputSeg& s : vecSegs) lst << s.strText;   // 20261104 ZJH 按先后
    return lst.join(QStringLiteral(" · "));   // i18n: skip（分隔符）
}

// 20261104 ZJH P2b：读数上的大字
QString wsReadoutText(const WsResultTab& r) {
    return r.strValue.isEmpty() ? QStringLiteral("—") : r.strValue;   // i18n: skip（占位横线）——没有上次的值写「—」
}

// 20261104 ZJH P2b：按检查项打「没过」
void markWsResultNg(WsModel& model, const QSet<QString>& setNgSources) {
    for (WsResultTab& r : model.vecResults) {   // 20261104 ZJH 逐项
        const QString strSource = (r.strOwner.isEmpty() ? model.strNode : r.strOwner) + QLatin1Char('.') + r.strField;   // 20261104 ZJH 检查项来源的写法「工具.字段」
        r.bNg = !r.bImage && setNgSources.contains(strSource);   // 20261104 ZJH 图像结果不打；在没过的来源里才打
    }
}

namespace {
// 20261104 ZJH P2 评审第 5 条：把一份模型里的「值」抹掉，只剩样子（口径见头文件 wsSameShape）
WsModel shapeOnly(WsModel m) {
    for (WsParamTab& t : m.vecParams) {   // 20261104 ZJH 逐个参数页签 / 卡片
        if (t.eKind == WsTabKind::Image || t.eKind == WsTabKind::Ref) continue;   // 20261104 ZJH 连接器的值就是连线：算样子，不抹
        t.strValue.clear();      // 20261104 ZJH 显示的字
        t.dValue = 0.0;          // 20261104 ZJH 数值
        t.varValue = QVariant(); // 20261104 ZJH 下拉 / 开关 / 文字 / 路径 / 区域的值
    }
    for (WsResultTab& r : m.vecResults) {   // 20261104 ZJH 逐个结果
        r.strValue.clear();   // 20261104 ZJH 上次的值
        r.bNg = false;        // 20261104 ZJH 没过标红
    }
    for (WsMoreItem& it : m.vecMoreParams) it.strValue.clear();   // 20261104 ZJH 「+」候选右列此刻的值（菜单弹出时按此刻的模型摆）
    // 20261104 ZJH P3c：图下说明项的大字与悬停（可选的边几条每轮都变；标识与名算样子）
    for (WsReadoutNote& n : m.vecNotes) {
        n.strValue.clear();   // 20261104 ZJH 大字
        n.strTip.clear();     // 20261104 ZJH 悬停（可能带着值）
    }
    return m;   // 20261104 ZJH 交回只剩样子的那一份
}
}  // namespace

// 20261104 ZJH P2 评审第 5 条：样子一样不一样（口径见头文件）——两份都把值抹掉再逐字段比
bool wsSameShape(const WsModel& a, const WsModel& b) {
    return shapeOnly(a) == shapeOnly(b);   // 20261104 ZJH 抹掉值以后全部相同 = 只有值变了
}

// 20261104 ZJH P2 评审第 4 条：这一行写的是摘要（口径见头文件）
bool wsRowShowsSummary(const WsParamTab& t) {
    // 20261104 ZJH 文字行、不按多行弹框（多行有自己的编辑框，本来就只读）、显示的字与原值不同（buildWorkspace / buildSideParams 换成了摘要）
    return t.eKind == WsTabKind::Text && !t.bMultiLine && t.strValue != t.varValue.toString();
}

}  // namespace quartz::ui
