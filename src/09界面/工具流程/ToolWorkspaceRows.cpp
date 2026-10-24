// 20261011 ZJH Q2b-T5 工具工作区的显示模型（见头文件）
#include "ToolWorkspaceRows.h"
#include "CheckItem.h"      // abi::kFieldOk：点名列表的卡片写「通过」
#include "NodeRefCheck.h"   // fieldKindOf：结果页签不列多值
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：节点上的开放标记（readNodeExposes）
#include "ToolConnect.h"    // paramConnectors：图像 / 引用页签与体检同一份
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
    for (const abi::FieldDesc& fd : registry.outputFields(strType)) {
        if (fd.strName == strField) return fd.strDisplay.isEmpty() ? strField : fd.strDisplay;
    }
    return strField;
}

// 20261011 ZJH 某类型某参数键的显示名（插件原文；没有 = 键名）
QString paramLabel(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& s : vecSpecs) {
        if (s.strKey == strKey) return s.strLabel.isEmpty() ? strKey : s.strLabel;
    }
    return strKey;
}

// 20261011 ZJH 规格缺省补齐后的参数（有效值口径）
abi::ParamSet filledParams(const vision::FlowNode& node, const QVector<abi::ParamSpec>& vecSpecs) {
    abi::ParamSet filled = node.params;
    for (const abi::ParamSpec& s : vecSpecs) {
        if (!filled.contains(s.strKey)) filled.set(s.strKey, s.varDefault);
    }
    return filled;
}

// 20261021 ZJH Q17 评审 B-F5：页签悬停全文——拼一行属性面板的行再交 paramTooltip（说明 + 键名 · 范围 · 缺省 · 只能取奇数）
QString hoverOf(const abi::ParamSpec& s) {
    PropertyRow row;                  // 20261021 ZJH 只填 paramTooltip 用得到的字段
    row.strKey = s.strKey;
    row.strTip = trTool(s.strTip);    // 20261021 ZJH 插件原文按界面语言
    row.strSuffix = s.strSuffix;
    row.type = s.type;
    row.varMin = s.varMin;
    row.varMax = s.varMax;
    row.varDefault = s.varDefault;
    row.nDecimals = s.nDecimals;
    for (const QString& strText : s.lstEnumText) row.lstEnumText << trTool(strText);
    row.lstEnumValue = s.lstEnumValue;
    row.bOddOnly = s.bOddOnly;
    return paramTooltip(row);
}

// 20261011 ZJH 一个数值页签
WsParamTab numberTab(const abi::ParamSpec& s, const abi::ParamSet& filled, bool bExtra) {
    WsParamTab t;
    t.strKey = s.strKey;
    t.strLabel = s.strLabel.isEmpty() ? s.strKey : s.strLabel;
    t.eKind = WsTabKind::Number;
    t.bInt = s.type == abi::ParamType::Int;                         // 20261011 ZJH 整数步长 1
    t.nDecimals = t.bInt ? 0 : std::max(0, s.nDecimals);
    t.dValue = filled.value(s.strKey).toDouble();
    t.dStep = t.bInt ? 1.0 : std::pow(10.0, -t.nDecimals);          // 20261011 ZJH 小数：最后一位加减 1
    t.bOddOnly = t.bInt && s.bOddOnly;                              // 20261021 ZJH Q17 评审 B-F6：只收奇数
    if (t.bOddOnly) t.dStep = 2.0;                                  // 20261021 ZJH 奇数之间隔 2（步长 1 往下走会被拨回原值，永远走不动）
    t.bHasRange = s.varMin.isValid() && s.varMax.isValid();
    t.dMin = s.varMin.toDouble();
    t.dMax = s.varMax.toDouble();
    t.strValue = t.bInt ? QString::number(std::llround(t.dValue)) : QString::number(t.dValue, 'f', t.nDecimals);
    t.bExtra = bExtra;
    t.strTier = wsTierName(s.tier);   // 20261021 ZJH Q17-P1：档（悬停与「+」分组）
    t.strTip = s.strTip;              // 20261021 ZJH Q17-P1：悬停提示
    t.strSuffix = s.strSuffix;        // 20261021 ZJH Q17-P1：单位后缀
    t.strHover = hoverOf(s);          // 20261021 ZJH Q17 评审 B-F5：悬停全文
    return t;
}

// 20261021 ZJH Q17-P1：能不能做左边参数行的页签（数值 / 下拉 / 开关 / 文字 / 路径）；区域与按钮另进训练区
bool editableKind(const abi::ParamSpec& s) {
    return s.type != abi::ParamType::Roi && s.type != abi::ParamType::Button;
}

// 20261021 ZJH Q17-P1：一个参数此刻的值写成文字（「+」菜单的右列、页签上的值）
QString valueText(const abi::ParamSpec& s, const QVariant& v) {
    switch (s.type) {
    case abi::ParamType::Int:
        return QString::number(v.toLongLong());
    case abi::ParamType::Double:
        return QString::number(v.toDouble(), 'f', std::max(0, s.nDecimals));
    case abi::ParamType::Bool:
        return v.toBool() ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "开") : QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "关");
    case abi::ParamType::Enum:
        for (int i = 0; i < s.lstEnumValue.size(); ++i) {   // 20261021 ZJH 取值对应的显示文字（插件原文）
            if (s.lstEnumValue[i].toString() == v.toString()) return i < s.lstEnumText.size() ? s.lstEnumText[i] : v.toString();
        }
        return v.toString();
    case abi::ParamType::Roi:
        return QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "区域");
    case abi::ParamType::Button:
        return QString();
    default:
        return v.toString();   // 20261021 ZJH 文字 / 路径
    }
}

// 20261021 ZJH Q17-P1：一个参数页签（任何种类；数值同老口径）
WsParamTab paramTab(const abi::ParamSpec& s, const abi::ParamSet& filled, bool bExtra) {
    if (s.type == abi::ParamType::Int || s.type == abi::ParamType::Double) return numberTab(s, filled, bExtra);
    WsParamTab t;
    t.strKey = s.strKey;
    t.strLabel = s.strLabel.isEmpty() ? s.strKey : s.strLabel;
    t.varValue = filled.value(s.strKey);
    t.strValue = valueText(s, t.varValue);
    t.bExtra = bExtra;
    t.strTier = wsTierName(s.tier);
    t.strTip = s.strTip;
    t.strSuffix = s.strSuffix;
    t.strHover = hoverOf(s);   // 20261021 ZJH Q17 评审 B-F5：悬停全文
    switch (s.type) {
    case abi::ParamType::Enum:
        t.eKind = WsTabKind::Enum;
        for (const QVariant& v : s.lstEnumValue) t.lstEnumValues << v.toString();   // 20261021 ZJH 取值
        t.lstEnumRaw = s.lstEnumValue;                                             // 20261021 ZJH Q17 评审 A-5：规格原值（写回用）
        t.lstEnumTexts = s.lstEnumText;                                            // 20261021 ZJH 显示文字（插件原文）
        break;
    case abi::ParamType::Bool:
        t.eKind = WsTabKind::Bool;
        break;
    case abi::ParamType::File:
    case abi::ParamType::Folder:
        t.eKind = WsTabKind::Path;
        t.bFolder = s.type == abi::ParamType::Folder;
        t.strFileFilter = s.strFileFilter;
        break;
    case abi::ParamType::Roi:
        t.eKind = WsTabKind::Roi;
        t.bTraining = true;   // 20261021 ZJH 右上训练区
        break;
    case abi::ParamType::Button:
        t.eKind = WsTabKind::Button;
        t.bTraining = true;
        break;
    default: {   // 20261021 ZJH 文字：多行 / JSON 表弹编辑框
        t.eKind = WsTabKind::Text;
        const QString strV = t.varValue.toString().trimmed();
        t.bMultiLine = strV.contains(QLatin1Char('\n')) || strV.startsWith(QLatin1Char('[')) || strV.startsWith(QLatin1Char('{'));
        break;
    }
    }
    return t;
}

}  // namespace

bool wsParamVisible(const abi::ParamSpec& spec, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& filled) {
    const abi::ParamSpec* pCur = &spec;   // 20261021 ZJH 当前核到的那一行
    for (int nDepth = 0; nDepth < 8; ++nDepth) {
        if (!vision::refSlotActive(*pCur, vecSpecs, filled)) return false;              // 20261021 ZJH 这一层不满足
        if (pCur->strDependKey.isEmpty() || pCur->lstShowWhen.isEmpty()) return true;   // 20261021 ZJH 没有再往上的依赖
        const abi::ParamSpec* pDep = nullptr;                                            // 20261021 ZJH 依赖键那一行
        for (const abi::ParamSpec& s : vecSpecs) {
            if (s.strKey == pCur->strDependKey) { pDep = &s; break; }
        }
        if (!pDep) return true;   // 20261021 ZJH 依赖键不在本工具：按显示算（同属性面板）
        pCur = pDep;              // 20261021 ZJH 再看依赖键那一行自己显不显示
    }
    return true;
}

QString wsTierName(abi::ParamTier eTier) {
    switch (eTier) {
    case abi::ParamTier::Field: return QStringLiteral("现场");   // i18n: skip（档名是模型里的键，界面另译）
    case abi::ParamTier::Judge: return QStringLiteral("判定");   // i18n: skip（档名是模型里的键，界面另译）
    case abi::ParamTier::Expert: return QStringLiteral("专家");   // i18n: skip（档名是模型里的键，界面另译）
    case abi::ParamTier::Display: return QStringLiteral("显示");   // i18n: skip（档名是模型里的键，界面另译）
    case abi::ParamTier::Hidden: return QStringLiteral("隐藏");   // i18n: skip（档名是模型里的键，界面另译）
    }
    return QString();
}

WsScope wsScopeOf(const QString& strType, const WsParamTab& tab) {
    if (tab.eKind == WsTabKind::Button) return WsScope::None;   // 20261024 ZJH 按钮不是参数
    // 20261024 ZJH 连线随方案（合成取流程的、配方里不写，见 composeSolution）；其余随配方
    return vision::connectionKeysFor(strType).contains(tab.strKey) ? WsScope::Solution : WsScope::Recipe;
}

void clearWsScopes(WsModel& model) {
    for (WsParamTab& t : model.vecParams) t.eScope = WsScope::None;   // 20261024 ZJH 逐个清
}

WsModel buildWorkspace(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strNode,
                       const QStringList& lstExtraParams, const QStringList& lstExtraResults,
                       const std::function<QString(const QString& strKey)>& fnValue) {
    WsModel m;                                              // 20261011 ZJH 结果（缺省无效）
    const vision::FlowNode* pNode = flowEff.node(strNode);  // 20261011 ZJH 选中的工具
    if (!pNode) return m;                                   // 20261011 ZJH 没选 / 不在
    m.bValid = true;
    m.strNode = strNode;
    m.strType = pNode->strType;
    m.bCondition = pNode->strType == QLatin1String("Condition");   // i18n: skip（类型名）
    m.bEnabled = pNode->bEnabled;
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);
    const abi::ParamSet filled = filledParams(*pNode, vecSpecs);
    // 20261015 ZJH Q13c-T3：节点上的开放标记（参数键 → 开放名、字段 → 开放名）；开放了的一律露成页签、带开放名
    QHash<QString, QString> mapExpParam;    // 20261015 ZJH 开放了的参数
    QHash<QString, QString> mapExpResult;   // 20261015 ZJH 开放了的结果
    for (const vision::ExposeItem& it : vision::readNodeExposes(*pNode)) {   // 20261015 ZJH 坏项读的时候已跳过
        if (it.eKind == vision::ExposeKind::Param) mapExpParam.insert(it.strRef, it.strName);   // 20261015 ZJH 参数
        else mapExpResult.insert(it.strRef, it.strName);                                        // 20261015 ZJH 结果
    }
    // 20261011 ZJH ① 图像与引用页签（与体检同一份连接器）
    for (const ParamConnector& c : paramConnectors(flowEff, registry, strNode)) {
        WsParamTab t;
        t.strKey = c.strKey;
        t.strLabel = c.strLabel;
        t.eKind = c.bImage ? WsTabKind::Image : WsTabKind::Ref;
        t.format = c.format;
        t.strValue = c.strValue;
        t.bUnset = c.bUnset;
        if (c.bImage) {   // 20261021 ZJH Q17：多张输入图按规格 bMultiKey 认（悬停提示带上规格里的层序要求）
            for (const abi::ParamSpec& sp : vecSpecs) {
                if (sp.strKey != c.strKey) continue;
                t.bMultiKey = sp.bMultiKey;
                t.strTip = sp.strTip;
            }
        }
        m.vecParams.push_back(t);
    }
    // 20261011 ZJH ② 参数页签。20261021 ZJH Q17-P1（设计 R1，取舍 D-d）：不只数值——数值 / 下拉 / 开关 / 文字 / 路径都做页签，
    //   现场档、此刻显示（依赖链往上都满足）的前三个缺省露出；现场档的区域与按钮进右上训练区；其余（含判定 / 专家 / 显示档）进「+」候选，按档分组
    QSet<QString> setConn;   // 20261021 ZJH 连接器已经做成页签的键（图像 / 引用：不再按值编辑）
    for (const WsParamTab& t : m.vecParams) setConn.insert(t.strKey);
    auto specOf = [&vecSpecs](const QString& strKey) -> const abi::ParamSpec* {
        for (const abi::ParamSpec& s : vecSpecs) {
            if (s.strKey == strKey) return &s;
        }
        return nullptr;
    };
    QStringList lstEditKeys;    // 20261021 ZJH 现场档、显示着的可编辑参数（规格顺序）：缺省露出从这里取
    QStringList lstOfferKeys;   // 20261021 ZJH 不是隐藏档、显示着、不是连接器的全部参数：「+」从这里出
    for (const abi::ParamSpec& s : vecSpecs) {
        if (s.tier == abi::ParamTier::Hidden || setConn.contains(s.strKey) || !wsParamVisible(s, vecSpecs, filled)) continue;
        lstOfferKeys << s.strKey;
        if (s.tier == abi::ParamTier::Field && editableKind(s)) lstEditKeys << s.strKey;
    }
    // 20261021 ZJH 「+」加过的：节点上存的（取舍 D-b）在前，会话里刚加的在后
    QStringList lstExtraP, lstExtraR;   // 20261021 ZJH 合起来的参数键 / 结果字段
    vision::readNodeWsTabs(*pNode, &lstExtraP, &lstExtraR);
    for (const QString& strK : lstExtraParams) {   // 20261021 ZJH 会话里刚加的（节点上存的在前，去重）
        if (!lstExtraP.contains(strK)) lstExtraP << strK;
    }
    for (const QString& strK : lstExtraResults) {   // 20261021 ZJH 结果同理
        if (!lstExtraR.contains(strK)) lstExtraR << strK;
    }
    QStringList lstShown;   // 20261011 ZJH 已做成页签的
    for (const QString& strKey : lstEditKeys) {   // 20261021 ZJH 缺省露出的前三个
        if (lstShown.size() >= kWsBasicParams) break;
        m.vecParams.push_back(paramTab(*specOf(strKey), filled, false));
        lstShown << strKey;
    }
    for (const QString& strKey : lstOfferKeys) {   // 20261021 ZJH 现场档的区域与按钮：右上训练区
        const abi::ParamSpec* p = specOf(strKey);
        if (p->tier != abi::ParamTier::Field || editableKind(*p)) continue;
        m.vecParams.push_back(paramTab(*p, filled, false));
        lstShown << strKey;
    }
    for (const QString& strKey : lstExtraP) {   // 20261021 ZJH 「+」加的（不认识的键 / 此刻藏着的跳过）
        if (!lstOfferKeys.contains(strKey) || lstShown.contains(strKey)) continue;
        m.vecParams.push_back(paramTab(*specOf(strKey), filled, true));
        lstShown << strKey;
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
        for (const QString& strKey : lstOfferKeys) {
            const abi::ParamSpec* p = specOf(strKey);
            if (p->tier != eTier || lstShown.contains(strKey)) continue;
            WsMoreItem it;
            it.strKey = strKey;
            it.strLabel = p->strLabel.isEmpty() ? strKey : p->strLabel;
            it.strTier = wsTierName(eTier);
            it.strValue = valueText(*p, filled.value(strKey));
            m.vecMoreParams.push_back(it);
            m.lstMoreParams << strKey;
        }
    }
    // 20261011 ZJH ③ 结果页签：单值与图（多值、叠加、检查项不列）；前四个 + 「+」加的；其余进候选
    QVector<abi::FieldDesc> vecCand;   // 20261011 ZJH 能做结果页签的字段（声明顺序）
    for (const abi::FieldDesc& fd : registry.outputFields(pNode->strType)) {
        if (fd.bMultiRow || vision::fieldKindOf(fd) == vision::FieldKind::List) continue;
        vecCand.push_back(fd);
    }
    QStringList lstShownRes;   // 20261011 ZJH 已做成页签的字段
    auto resultTab = [&](const abi::FieldDesc& fd, bool bExtra) {
        WsResultTab r;
        r.strField = fd.strName;
        r.strLabel = fd.strDisplay.isEmpty() ? fd.strName : fd.strDisplay;
        r.bImage = vision::fieldKindOf(fd) == vision::FieldKind::Image;
        r.strValue = (!r.bImage && fnValue) ? fnValue(strNode + QLatin1Char('.') + fd.strName) : QString();
        r.bExtra = bExtra;
        r.strExposed = mapExpResult.value(fd.strName);   // 20261015 ZJH Q13c-T3：开放名（没开放 = 空）
        return r;
    };
    for (const abi::FieldDesc& fd : vecCand) {
        if (lstShownRes.size() >= kWsBasicResults) break;
        m.vecResults.push_back(resultTab(fd, false));
        lstShownRes << fd.strName;
    }
    for (const QString& strField : lstExtraR) {   // 20261021 ZJH Q17-P1：节点上存的 + 会话里加的
        if (lstShownRes.contains(strField)) continue;
        for (const abi::FieldDesc& fd : vecCand) {
            if (fd.strName != strField) continue;
            m.vecResults.push_back(resultTab(fd, true));
            lstShownRes << strField;
        }
    }
    for (const abi::FieldDesc& fd : vecCand) {   // 20261015 ZJH Q13c-T3：开放了的结果一律露着（排在「+」加的后面）
        if (!mapExpResult.contains(fd.strName) || lstShownRes.contains(fd.strName)) continue;   // 20261015 ZJH 没开放 / 已经露着
        m.vecResults.push_back(resultTab(fd, true));  // 20261015 ZJH 按「+」加的那类建结果页签
        lstShownRes << fd.strName;  // 20261015 ZJH 记为已露，后面不再进「更多」候选
    }
    for (const abi::FieldDesc& fd : vecCand) {
        if (!lstShownRes.contains(fd.strName)) m.lstMoreResults << fd.strName;
    }
    // 20261011 ZJH ④ 前序卡片：它读谁（按槽位顺序），外加跟随基准时的第一个前驱
    for (const vision::NodeRefHit& hit : vision::referencedTargets(pNode->strType, pNode->params, vecSpecs)) {
        const vision::FlowNode* pSrc = flowEff.node(hit.target.strNode);
        if (!pSrc) continue;   // 20261011 ZJH 指着不在的：页签标黄就够了
        WsCard c;
        c.strNode = pSrc->strName;
        c.strType = pSrc->strType;
        c.strTabKey = hit.strKey;
        if (hit.format == vision::NodeRefFormat::NameList) c.strLabel = fieldLabel(registry, pSrc->strType, QLatin1String(abi::kFieldOk));   // 20261011 ZJH 点名：读它的「通过」
        else if (hit.target.strField.isEmpty()) c.strLabel = QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "整个工具");                                                            // 20261011 ZJH 整节点引用
        else c.strLabel = fieldLabel(registry, pSrc->strType, hit.target.strField);
        c.strOtherKey = hit.target.strField;   // 20261011 ZJH 源的字段
        m.vecPred.push_back(c);
    }
    const QStringList lstPred = flowEff.predecessors(strNode);   // 20261011 ZJH 前驱（边的顺序）
    if (!lstPred.isEmpty() && vision::followsBase(pNode->strType, pNode->params, &registry)) {
        if (const vision::FlowNode* pFirst = flowEff.node(lstPred.first())) {
            m.vecPred.push_back(WsCard{pFirst->strName, pFirst->strType, QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "基准"), QString(), ToolEdgeKind::Data});   // 20261011 ZJH 基准沿第一个前驱
        }
    }
    // 20261011 ZJH ⑤ 输入触发：不带数据的入边
    for (const QString& strP : lstPred) {
        const ToolEdgeKind eKind = toolEdgeKind(flowEff, &registry, strP, strNode);
        if (eKind == ToolEdgeKind::Data) continue;
        const vision::FlowNode* pP = flowEff.node(strP);
        if (!pP) continue;
        // 20261011 ZJH Q2d：从条件连进来的写「条件」/「默认」（MERLIC 卡片写源工具与分支名），其余写「触发」
        const QString strLabel = eKind == ToolEdgeKind::Gate       ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "条件")
                                 : eKind == ToolEdgeKind::GateElse ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "默认")
                                                                    : QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "触发");
        m.vecTrigIn.push_back(WsCard{strP, pP->strType, strLabel, QString(), eKind});
    }
    // 20261011 ZJH ⑥ 后续卡片：谁读它（按拓扑序、槽位顺序），外加以它为第一前驱、跟随基准的
    QString strErr;   // 20261011 ZJH 成环说明（不用）
    QStringList lstOrder = vision::Flow::topoOrder(flowEff, &strErr);
    if (lstOrder.size() != flowEff.nodes.size()) {
        lstOrder.clear();
        for (const vision::FlowNode& n : flowEff.nodes) lstOrder << n.strName;
    }
    for (const QString& strN : lstOrder) {
        if (strN == strNode) continue;
        const vision::FlowNode* pN = flowEff.node(strN);
        if (!pN) continue;
        const QVector<abi::ParamSpec> vecSpecsN = registry.paramSpecs(pN->strType);
        for (const vision::NodeRefHit& hit : vision::referencedTargets(pN->strType, pN->params, vecSpecsN)) {
            if (hit.target.strNode != strNode) continue;
            QString strTab = hit.target.strField;                                                        // 20261011 ZJH 出自哪个结果页签
            if (hit.format == vision::NodeRefFormat::NameList) strTab = QLatin1String(abi::kFieldOk);    // 20261011 ZJH 点名读「通过」
            m.vecSucc.push_back(WsCard{strN, pN->strType, paramLabel(vecSpecsN, hit.strKey), strTab, ToolEdgeKind::Data, hit.strKey});   // 20261011 ZJH 带上读它的参数键（断开用）
        }
        const QStringList lstPredN = flowEff.predecessors(strN);
        if (!lstPredN.isEmpty() && lstPredN.first() == strNode && vision::followsBase(pN->strType, pN->params, &registry)) {
            m.vecSucc.push_back(WsCard{strN, pN->strType, QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "基准"), QString(), ToolEdgeKind::Data});
        }
    }
    // 20261011 ZJH ⑦ 输出触发：不带数据的出边（按边的顺序）
    for (const vision::FlowEdge& e : flowEff.edges) {
        if (e.strFrom != strNode) continue;
        const ToolEdgeKind eKind = toolEdgeKind(flowEff, &registry, strNode, e.strTo);
        if (eKind == ToolEdgeKind::Data) continue;
        const vision::FlowNode* pS = flowEff.node(e.strTo);
        if (!pS) continue;
        if (eKind == ToolEdgeKind::GateElse) {   // 20261011 ZJH Q2d：条件的默认支单列（工作区下沿的「默认」页签）
            m.vecElseOut.push_back(WsCard{e.strTo, pS->strType, QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "默认"), QString(), eKind});
            continue;
        }
        m.vecTrigOut.push_back(WsCard{e.strTo, pS->strType, eKind == ToolEdgeKind::Gate ? QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "条件") : QCoreApplication::translate("quartz::ui::ToolWorkspaceRows", "触发"), QString(), eKind});
    }
    // 20261021 ZJH Q17 评审 B-F3：文字页签是引用（发送模板这类）时记下格式——部件给「选引用…」、编辑器写之前过引用闸
    for (WsParamTab& t : m.vecParams) {
        if (t.eKind == WsTabKind::Text) t.nRefFormat = pickerFormatOf(pNode->strType, t.strKey);
    }
    for (WsParamTab& t : m.vecParams) t.eScope = wsScopeOf(m.strType, t);   // 20261024 ZJH P2-a5：小标「方案 / 配方」
    return m;   // 20261011 ZJH 返回
}

WsModel buildGroupWorkspace(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strGroup, const QStringList& lstMembers,
                            const QHash<QString, QStringList>& mapExtraParams, const QHash<QString, QStringList>& mapExtraResults,
                            const std::function<QString(const QString& strKey)>& fnValue) {
    WsModel m;   // 20261011 ZJH 结果（缺省无效）
    // 20261011 ZJH 成员按拓扑序走（页签与卡片按流程前后排；MERLIC 图像取最后加的工具）
    QString strErr;   // 20261011 ZJH 成环说明（不用）
    QStringList lstOrder = vision::Flow::topoOrder(flowEff, &strErr);
    if (lstOrder.size() != flowEff.nodes.size()) {
        lstOrder.clear();
        for (const vision::FlowNode& n : flowEff.nodes) lstOrder << n.strName;
    }
    QStringList lstIn;   // 20261011 ZJH 在流程里的成员（拓扑序）
    for (const QString& n : lstOrder) {
        if (lstMembers.contains(n)) lstIn << n;
    }
    if (strGroup.isEmpty() || lstIn.size() < 2) return m;   // 20261011 ZJH 不成群组：无效
    const QSet<QString> setMembers(lstIn.cbegin(), lstIn.cend());
    m.bValid = true;
    m.bGroup = true;
    m.strNode = strGroup;
    m.strType = QString::fromLatin1(kToolGroupType);
    m.lstMembers = lstMembers;
    m.bEnabled = false;   // 20261011 ZJH 有一个成员启用就算启用（下面逐个看）
    QVector<WsParamTab> vecImage, vecRef, vecNum;   // 20261011 ZJH 按种类分开收：图像 → 引用 → 数值（MERLIC 图标参数在左）
    QSet<QString> setCard;   // 20261011 ZJH 卡片去重：（列, 工具, 页签, 种类）——同一组外工具连到同一页签只留一张
    auto addCard = [&setCard](QVector<WsCard>& vec, const QString& strList, const WsCard& c) {
        const QString strKey = strList + QChar(0x1f) + c.strNode + QChar(0x1f) + c.strTabKey + QChar(0x1f) + QString::number(static_cast<int>(c.eKind));
        if (setCard.contains(strKey)) return;
        setCard.insert(strKey);
        vec.push_back(c);
    };
    for (const QString& strM : lstIn) {
        const vision::FlowNode* pM = flowEff.node(strM);
        if (!pM) continue;
        if (pM->bEnabled) m.bEnabled = true;
        // 20261011 ZJH 成员自己的工作区模型（「+」加过的照带）——下面只挑跨边界的
        const WsModel mm = buildWorkspace(flowEff, registry, strM, mapExtraParams.value(strM), mapExtraResults.value(strM), fnValue);
        auto idOf = [&strM](const QString& strKey) { return strKey.isEmpty() ? QString() : strM + QLatin1Char('.') + strKey; };   // 20261011 ZJH 页签标识
        // 20261011 ZJH ① 参数：图像 / 引用读组外的、或标黄的（必填没连 / 连的不在）；数值照成员自己露着的（常用 + 「+」加的）
        for (WsParamTab t : mm.vecParams) {
            t.strOwner = strM;
            if (t.eKind != WsTabKind::Image && t.eKind != WsTabKind::Ref) {   // 20261021 ZJH Q17-P1：数值之外的可编辑页签同样照露
                if (!t.bTraining) vecNum.push_back(t);                          // 20261021 ZJH 区域 / 按钮（训练区）不进群组
                continue;
            }
            bool bOutside = false;   // 20261011 ZJH 读组外的工具
            for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) bOutside = bOutside || !setMembers.contains(tg.strNode);
            if (!bOutside && !t.bUnset) continue;   // 20261011 ZJH 组内连组内的、没连的可选：不露
            (t.eKind == WsTabKind::Image ? vecImage : vecRef).push_back(t);
        }
        // 20261011 ZJH ② 结果：组外在读的 + 「+」加过的（同普通工具：多值、叠加不列）
        QStringList lstReadOut;   // 20261011 ZJH 组外在读的字段
        for (const WsCard& c : mm.vecSucc) {
            if (!setMembers.contains(c.strNode) && !c.strTabKey.isEmpty() && !lstReadOut.contains(c.strTabKey)) lstReadOut << c.strTabKey;
        }
        const QStringList lstExtraR = mapExtraResults.value(strM);
        QHash<QString, QString> mapExpR;   // 20261015 ZJH Q13c-T3：成员开放了的结果（字段 → 开放名）——照露（同 MERLIC：组合前加成 MVApp 结果的那一类）
        for (const vision::ExposeItem& it : vision::readNodeExposes(*pM)) {  // 20261015 ZJH 读这个成员节点上的全部开放标记
            if (it.eKind == vision::ExposeKind::Result) mapExpR.insert(it.strRef, it.strName);  // 20261015 ZJH 只收结果类（参数类另由参数页签处理）
        }
        for (const abi::FieldDesc& fd : registry.outputFields(pM->strType)) {
            if (fd.bMultiRow || vision::fieldKindOf(fd) == vision::FieldKind::List) continue;
            const bool bOut = lstReadOut.contains(fd.strName);
            const bool bExtra = lstExtraR.contains(fd.strName);
            const bool bExposed = mapExpR.contains(fd.strName);   // 20261015 ZJH Q13c-T3：开放了
            if (!bOut && !bExtra && !bExposed) continue;  // 20261015 ZJH 组外没读、没「+」加、也没开放：群组里不露
            WsResultTab r;
            r.strField = fd.strName;
            r.strLabel = fd.strDisplay.isEmpty() ? fd.strName : fd.strDisplay;
            r.bImage = vision::fieldKindOf(fd) == vision::FieldKind::Image;
            r.strValue = (!r.bImage && fnValue) ? fnValue(strM + QLatin1Char('.') + fd.strName) : QString();
            r.bExtra = (bExtra || bExposed) && !bOut;   // 20261015 ZJH Q13c-T3：开放了的同「+」加的
            r.strExposed = mapExpR.value(fd.strName);   // 20261015 ZJH Q13c-T3：开放名
            r.strOwner = strM;
            m.vecResults.push_back(r);
        }
        // 20261011 ZJH ③ 卡片：只连组外的；页签键换成标识，记下是哪个成员
        for (WsCard c : mm.vecPred) {
            if (setMembers.contains(c.strNode)) continue;
            c.strOwner = strM;
            c.strTabKey = idOf(c.strTabKey);
            addCard(m.vecPred, QStringLiteral("p"), c);
        }
        for (WsCard c : mm.vecSucc) {
            if (setMembers.contains(c.strNode)) continue;
            c.strOwner = strM;
            c.strTabKey = idOf(c.strTabKey);
            addCard(m.vecSucc, QStringLiteral("s"), c);
        }
        for (WsCard c : mm.vecTrigIn) {
            if (setMembers.contains(c.strNode)) continue;
            c.strOwner = strM;
            addCard(m.vecTrigIn, QStringLiteral("i"), c);
        }
        // 20261011 ZJH 输出触发：条件成员的两支也并在这一列（群组没有分支页签；卡片上写着「条件」/「默认」）
        for (const QVector<WsCard>* pVec : {&mm.vecTrigOut, &mm.vecElseOut}) {
            for (WsCard c : *pVec) {
                if (setMembers.contains(c.strNode)) continue;
                c.strOwner = strM;
                addCard(m.vecTrigOut, QStringLiteral("o"), c);
            }
        }
    }
    m.vecParams << vecImage << vecRef << vecNum;
    // 20261024 ZJH P2-a5：小标按页签所属成员的类型定
    for (WsParamTab& t : m.vecParams) {
        const vision::FlowNode* pOwner = flowEff.node(t.strOwner);   // 20261024 ZJH 这个页签属于哪个成员
        t.eScope = pOwner ? wsScopeOf(pOwner->strType, t) : WsScope::None;   // 20261024 ZJH 成员不在：不标
    }
    return m;   // 20261011 ZJH 返回
}

}  // namespace quartz::ui
