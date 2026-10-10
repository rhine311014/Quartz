#include "FieldPicker.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool / trToolField（插件给的显示串按界面语言译）

#include "CheckItem.h"      // 20260928 ZJH ⑤a：kFieldItems / kFieldOverlay（类型列写「检查项」「叠加」）
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b：候选按读者看（区外读区内 = 多值·逐个 + oks），与体检同一函数
#include "NodeRefCheck.h"   // 20260927 ZJH ②：数值口径与引用体检共用 fieldKindOf
#include "NodeRefs.h"

#include <QHash>
#include <QMetaType>
#include <QQueue>
#include <QSet>
#include <cmath>   // 20260928 ZJH ⑤b：std::isnan（逐个写回的占位）
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QStringList upstreamNodes(const vision::Flow& flow, const QString& strNode) {
    // 入边表：谁 → 我
    QHash<QString, QStringList> mapPreds;
    for (const vision::FlowEdge& e : flow.edges) mapPreds[e.strTo] << e.strFrom;
    // 广度优先往回找全部祖先
    QSet<QString> setSeen;
    QQueue<QString> queue;
    queue.enqueue(strNode);
    while (!queue.isEmpty()) {
        const QString strCur = queue.dequeue();
        for (const QString& strPred : mapPreds.value(strCur)) {
            if (strPred == strNode || setSeen.contains(strPred)) continue;   // 自己不算；环上不绕圈
            setSeen.insert(strPred);
            queue.enqueue(strPred);
        }
    }
    // 按拓扑序排（与流程清单同一个顺序，用户看着眼熟）；成环时退回存放顺序
    QString strErr;
    QStringList lstOrder = vision::Flow::topoOrder(flow, &strErr);
    if (lstOrder.size() != flow.nodes.size()) {
        lstOrder.clear();
        for (const vision::FlowNode& n : flow.nodes) lstOrder << n.strName;
    }
    QStringList lst;
    for (const QString& s : lstOrder) if (setSeen.contains(s)) lst << s;
    return lst;
}

// 20260928 ZJH ⑤a：能找到多个的实例源，它的单值字段只是排第 1 的那个——候选的显示名上说清（个数 / 找到 / 通过是全部的汇总，不标）。
// 只在拾取器里说、不进体检：sortBy=score 时「第 1 个 = 最好的那个」是正当用法（Ruling ⑤-g），提醒只会是噪声
// 20260928 ZJH ⑤b：读者在这个源的逐个检测区里（bThisOne）——源的标量在每一个里就是「这一个的」，不再说「只是排第 1 的」（产品评审 PM10）
QString candDisplay(const abi::FieldDesc& fd, bool bMultiSrc, bool bThisOne) {
    const QString strShown = trToolField(fd.strDisplay);   // 20260930 ZJH P6g：插件给的显示名按界面语言（含核心接的「（逐个）」）
    if (!bMultiSrc || fd.nType == QMetaType::QVariantList) return strShown;
    if (fd.strName == QLatin1String("count") || fd.strName == QLatin1String("found") || fd.strName == QLatin1String(abi::kFieldOk)) return strShown;
    return (strShown.isEmpty() ? fd.strName : strShown) + (bThisOne ? QCoreApplication::translate("quartz::ui::FieldPicker", "（这一个的）") : QCoreApplication::translate("quartz::ui::FieldPicker", "（只是排第 1 的）"));
}

// 20260928 ZJH ⑤b：拾取器用的逐个检测区（每次打开选择窗算一次，O(V+E)）
vision::InstanceRegions pickerRegions(const vision::Flow& flow, const vision::ToolRegistry& registry) {
    QString strErr;
    return vision::computeInstanceRegions(flow, vision::Flow::topoOrder(flow, &strErr), vision::instanceTypeInfoFor(registry));
}

QVector<FieldCand> fieldCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                   const QString& strNode, bool bNumericOnly, bool bNoImages) {
    QVector<FieldCand> vec;
    const vision::InstanceRegions regions = pickerRegions(flow, registry);   // 20260928 ZJH ⑤b
    for (const QString& strUp : upstreamNodes(flow, strNode)) {
        const vision::FlowNode* pNode = flow.node(strUp);
        if (!pNode) continue;
        const auto pTool = registry.create(pNode->strType);   // 临时实例，只为问它有哪些输出
        if (!pTool) continue;                                  // 插件没加载：这个节点给不出候选
        const bool bMultiSrc = vision::isMultiInstanceSource(pNode->strType, pNode->params, &registry);   // 20260928 ZJH ⑤a
        const bool bThisOne = regions.mapRegionOf.value(strNode) == strUp;   // 20260928 ZJH ⑤b：读者在这个源的逐个检测区里
        const QVector<abi::FieldDesc> vecFields = vision::readerFieldsOf(regions, strNode, strUp, pTool->outputFields());   // 20260928 ZJH ⑤b：按读者看
        for (const abi::FieldDesc& fd : vecFields) {
            FieldCand c;
            c.strNode = strUp;
            c.strField = fd.strName;
            c.strDisplay = candDisplay(fd, bMultiSrc, bThisOne);   // 20260928 ZJH ⑤a：多实例源的单值字段标「（只是排第 1 的）」；⑤b 区内标「（这一个的）」
            c.strUnit = trTool(fd.strUnit);   // 20260930 ZJH P6g：单位上屏译（个 → pcs）
            c.nType = fd.nType;
            c.nElemType = fd.nElemType;   // 20260928 ZJH ⑤a：类型列按声明写「多值·小数」
            c.bNumeric = vision::fieldKindOf(fd) == vision::FieldKind::Numeric;   // 20260927 ZJH ②：与引用体检同一口径（含 Bool）
            if (bNumericOnly && !c.bNumeric) continue;
            // 20260927 ZJH ④：条件源不列图像 / 坐标系（与体检的「标量」同一口径：fieldKindOf 判）
            if (bNoImages) {
                const vision::FieldKind kind = vision::fieldKindOf(fd);
                if (kind == vision::FieldKind::Image || kind == vision::FieldKind::Frame) continue;
            }
            vec.push_back(c);
        }
    }
    return vec;
}

QVector<FieldCand> fieldCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                   const QString& strNode, vision::RefNeed need) {
    return fieldCandidatesFrom(flow, registry, strNode, need, upstreamNodes(flow, strNode));   // 20261011 ZJH Q2b-T2：候选工具 = 已连上的上游
}

QVector<FieldCand> fieldCandidatesFrom(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                       const QString& strNode, vision::RefNeed need, const QStringList& lstSources) {
    QVector<FieldCand> vec;
    const vision::InstanceRegions regions = pickerRegions(flow, registry);   // 20260928 ZJH ⑤b
    for (const QString& strUp : lstSources) {   // 20261011 ZJH Q2b-T2：候选工具由调用方给（原为 upstreamNodes）
        const vision::FlowNode* pNode = flow.node(strUp);
        if (!pNode) continue;
        const auto pTool = registry.create(pNode->strType);   // 临时实例，只为问它有哪些输出
        if (!pTool) continue;                                  // 插件没加载：这个节点给不出候选
        const bool bMultiSrc = vision::isMultiInstanceSource(pNode->strType, pNode->params, &registry);   // 20260928 ZJH ⑤a
        const bool bThisOne = regions.mapRegionOf.value(strNode) == strUp;   // 20260928 ZJH ⑤b：读者在这个源的逐个检测区里
        const QVector<abi::FieldDesc> vecFields = vision::readerFieldsOf(regions, strNode, strUp, pTool->outputFields());   // 20260928 ZJH ⑤b：按读者看
        for (const abi::FieldDesc& fd : vecFields) {
            if (!vision::fieldFits(fd, need)) continue;       // 20260928 ZJH ⑤a：与引用体检同一判据
            FieldCand c;
            c.strNode = strUp;
            c.strField = fd.strName;
            c.strDisplay = candDisplay(fd, bMultiSrc, bThisOne);   // 20260928 ZJH ⑤a：多实例源的单值字段标「（只是排第 1 的）」；⑤b 区内标「（这一个的）」
            c.strUnit = trTool(fd.strUnit);   // 20260930 ZJH P6g：单位上屏译（个 → pcs）
            c.nType = fd.nType;
            c.nElemType = fd.nElemType;
            c.bNumeric = vision::fieldKindOf(fd) == vision::FieldKind::Numeric;
            vec.push_back(c);
        }
    }
    return vec;
}

QString multiValueHint(const QVector<FieldCand>& vecWithLists) {
    int nLists = 0;
    QString strExample;
    for (const FieldCand& c : vecWithLists) {
        if (c.nType != QMetaType::QVariantList) continue;
        if (strExample.isEmpty()) strExample = c.strDisplay.isEmpty() ? c.strField : c.strDisplay;
        ++nLists;
    }
    if (nLists == 0) return QString();
    return QCoreApplication::translate("quartz::ui::FieldPicker", "另有 %1 个多值字段（如「%2」）：先把本规则的「多值取法」改成每个都在限内 / 取最小 / 取最大，再来选")
        .arg(QString::number(nLists), strExample);
}

int pickerFormatOf(const QString& strType, const QString& strKey) {
    for (const vision::NodeRefSlot& slot : vision::nodeRefSlots()) {
        if (slot.strKey != strKey) continue;
        if (!slot.strType.isEmpty() && slot.strType != strType) continue;
        switch (slot.format) {
        case vision::NodeRefFormat::BareName:
        case vision::NodeRefFormat::NameList:
        case vision::NodeRefFormat::FieldRef:
        case vision::NodeRefFormat::Template:
            return static_cast<int>(slot.format);
        default:
            return -1;   // 输入图键已有下拉；PLC 写表是整张表
        }
    }
    return -1;
}

QString fieldTypeText(int nType) {
    switch (nType) {
    case QMetaType::Double: case QMetaType::Float: return QCoreApplication::translate("quartz::ui::FieldPicker", "小数");
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
    case QMetaType::Short: case QMetaType::UShort: return QCoreApplication::translate("quartz::ui::FieldPicker", "整数");
    case QMetaType::Bool: return QCoreApplication::translate("quartz::ui::FieldPicker", "是否");
    case QMetaType::QString: return QCoreApplication::translate("quartz::ui::FieldPicker", "文字");
    default: {
        const char* szName = QMetaType(nType).name();
        return szName ? QString::fromLatin1(szName) : QStringLiteral("—");
    }
    }
}

QString fieldTypeText(const abi::FieldDesc& fd) {
    if (fd.nType != QMetaType::QVariantList) return fieldTypeText(fd.nType);   // 标量：老口径
    if (fd.strName == QLatin1String(abi::kFieldItems)) return QCoreApplication::translate("quartz::ui::FieldPicker", "检查项");
    if (fd.strName == QLatin1String(abi::kFieldOverlay)) return QCoreApplication::translate("quartz::ui::FieldPicker", "叠加");
    if (fd.nElemType == QMetaType::QVariantList) return QCoreApplication::translate("quartz::ui::FieldPicker", "多值·位姿");   // 元素是六元组（bases）
    if (fd.nElemType == 0 || fd.nElemType == QMetaType::QVariantMap) return QCoreApplication::translate("quartz::ui::FieldPicker", "多值");
    return QCoreApplication::translate("quartz::ui::FieldPicker", "多值·%1").arg(fieldTypeText(fd.nElemType));   // 多值·小数 / 多值·文字 …
}

// 20260928 ZJH ⑤b：一个值写成文字。逐个检测写回时给没跑成的那一个补占位——数值补 NaN、其余补无效值（R7）；
// 原先 NaN 写成「nan」、无效值写成空串，看着像算子吐了个怪数。NaN 写 strNan（悬停列表写「没量到」、预览写「—」），无效值一律「—」
QString valueText(const QVariant& v, const QString& strNan) {
    if (!v.isValid()) return QStringLiteral("—");   // 非数值字段的占位
    bool bOk = false;
    const double d = v.toDouble(&bOk);
    if (!bOk) return v.toString();                  // 文字照原样
    return std::isnan(d) ? strNan : QString::number(d, 'g', 6);
}

QString scalarListing(const QVariantList& lst) {
    // 20260928 ZJH ⑤a：逐个带序号（1 起，与匹配轮廓上标的序号对上），最多列 64 个，其余报个数
    constexpr int kMax = 64;
    if (lst.isEmpty()) return QString();
    const int nFirstType = lst.first().typeId();
    if (nFirstType == QMetaType::QVariantMap || nFirstType == QMetaType::QVariantList) return QString();   // 结构 / 位姿：逐个转文字是空串，不列
    QStringList lstLines;
    for (int i = 0; i < lst.size() && i < kMax; ++i) {
        lstLines << QCoreApplication::translate("quartz::ui::FieldPicker", "%1：%2").arg(i + 1).arg(valueText(lst.at(i), QCoreApplication::translate("quartz::ui::FieldPicker", "没量到")));   // 20260928 ZJH ⑤b：占位不写 nan
    }
    if (lst.size() > kMax) lstLines << QCoreApplication::translate("quartz::ui::FieldPicker", "…等 %1 个").arg(lst.size() - kMax);
    return lstLines.join(QLatin1Char('\n'));
}

// 20260928 ZJH ⑤a P5：元素本身是列表的（目前只有 bases，六元组）不列；其余照列
bool listedOnResultPages(const abi::FieldDesc& fd) {
    return fd.nElemType != QMetaType::QVariantList;   // true = 列出来
}

QVector<NodeResultRow> nodeResultRows(const QString& strNode, const QVector<abi::FieldDesc>& vecFields,
                                      const QHash<QString, QVariantList>& mapScalars) {
    QVector<NodeResultRow> vec;
    for (const abi::FieldDesc& fd : vecFields) {
        if (!listedOnResultPages(fd)) continue;   // 20260928 ZJH ⑤a P5：位姿列表（bases）不列——本期没有消费方
        NodeResultRow r;
        r.strField = fd.strName;
        r.strDisplay = trToolField(fd.strDisplay);   // 20260930 ZJH P6g
        r.strType = fieldTypeText(fd);   // 20260928 ZJH ⑤a：按声明写（多值·小数 / 检查项 …）
        r.strUnit = trTool(fd.strUnit);   // 20260930 ZJH P6g
        const auto it = mapScalars.constFind(strNode + QLatin1Char('.') + fd.strName);
        r.bHasValue = (it != mapScalars.constEnd() && !it->isEmpty());
        r.strValue = r.bHasValue ? scalarPreview(*it) : QStringLiteral("—");
        if (r.bHasValue && it->size() > 1) r.strValueTip = scalarListing(*it);   // 20260928 ZJH ⑤a：悬停逐个带序号列全
        // 20260928 ZJH ⑤a：同轴的其它字段（同序、第 i 个是同一个目标）写进类型列的悬停
        if (!fd.strAxis.isEmpty()) {
            QStringList lstPeers;
            for (const abi::FieldDesc& other : vecFields) {
                if (other.strName != fd.strName && other.strAxis == fd.strAxis) lstPeers << QCoreApplication::translate("quartz::ui::FieldPicker", "「%1」").arg(other.strDisplay.isEmpty() ? other.strName : trToolField(other.strDisplay));
            }
            if (!lstPeers.isEmpty()) r.strTypeTip = QCoreApplication::translate("quartz::ui::FieldPicker", "与%1同序：第 i 个是同一个目标（找到几个就几个，没产出时为空）").arg(lstPeers.join(QCoreApplication::translate("quartz::ui::FieldPicker", "、")));
        }
        vec.push_back(r);
    }
    return vec;
}

QString scalarPreview(const QVariantList& lst) {
    if (lst.isEmpty()) return QStringLiteral("—");
    // 20260928 ZJH ⑤a：元素是结构（检查项 / 叠加）或嵌套列表（位姿）时逐个转文字全是空串，原先显示成「, , （共 3 个）」——只报个数
    const int nFirstType = lst.first().typeId();
    if (nFirstType == QMetaType::QVariantMap || nFirstType == QMetaType::QVariantList) return QCoreApplication::translate("quartz::ui::FieldPicker", "（共 %1 个）").arg(lst.size());
    auto one = [](const QVariant& v) { return valueText(v, QStringLiteral("—")); };   // 20260928 ZJH ⑤b：占位写「—」（预览只有几个字的地方）
    if (lst.size() == 1) return one(lst.first());
    QStringList lstHead;
    for (int i = 0; i < 3 && i < lst.size(); ++i) lstHead << one(lst.at(i));
    const QString strMore = lst.size() > 3 ? QStringLiteral(" …") : QString();
    return QCoreApplication::translate("quartz::ui::FieldPicker", "%1%2（共 %3 个）").arg(lstHead.join(QStringLiteral(", ")), strMore).arg(lst.size());
}

QStringList nameListInitialChecks(const QString& strCurrent, const QStringList& lstNodes) {
    if (strCurrent.trimmed().isEmpty()) return lstNodes;   // 空 = 全部上游：全勾
    QStringList lst;
    for (const QString& s : strCurrent.split(QLatin1Char(';'), Qt::SkipEmptyParts)) lst << s.trimmed();
    return lst;
}

QString nameListResult(const QStringList& lstChecked, const QString& strCurrent, const QStringList& lstNodes) {
    // 原值为空、候选全都还勾着：用户没动，保持空（「全部上游」与「列出此刻全部」语义不同——新连的上游进不进）
    if (strCurrent.trimmed().isEmpty()) {
        bool bAll = !lstNodes.isEmpty();
        for (const QString& s : lstNodes) if (!lstChecked.contains(s)) { bAll = false; break; }
        if (bAll) return QString();
    }
    QStringList lstOut;
    for (const QString& s : lstNodes) if (lstChecked.contains(s)) lstOut << s;   // 按上游顺序
    for (const QString& s : strCurrent.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString t = s.trimmed();
        if (!t.isEmpty() && !lstNodes.contains(t) && !lstOut.contains(t)) lstOut << t;   // 不在候选里的原样保留
    }
    return lstOut.join(QLatin1Char(';'));
}

// 20260928 ZJH ⑤b R8：见头注。每次现算区（O(V+E)，与拾取器同一个 pickerRegions）——结果页 / 输出页换节点时才调，不在热路径上
QVector<abi::FieldDesc> outsideViewFields(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode,
                                          QString* pstrRegion) {
    if (pstrRegion) pstrRegion->clear();
    const vision::FlowNode* pNode = flow.node(strNode);
    if (!pNode) return {};                                                                  // 节点不在这份流程里（刚删 / 改名）：没有可列的
    const QVector<abi::FieldDesc> vecDeclared = registry.outputFields(pNode->strType);     // 有缓存；插件没加载时为空
    const vision::InstanceRegions regions = pickerRegions(flow, registry);
    if (pstrRegion) *pstrRegion = regions.mapRegionOf.value(strNode);                      // 只认合法区（区有错时引擎不展开，字段仍是单值）
    return vision::readerFieldsOf(regions, QString(), strNode, vecDeclared);                // 读者名空 = 区外的人（结果页 / 输出页 / 上位机）
}

QString instanceOutputNote(const QString& strRegion) {
    return QCoreApplication::translate("quartz::ui::FieldPicker", "逐个结果不对外发：本节点在「%1」的逐个检测区里，对外只发工位总结论（每一个的结果在界面、记录库里看）").arg(strRegion);
}

}
