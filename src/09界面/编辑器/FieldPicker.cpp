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

// 20261031 ZJH 找出某节点的全部上游节点，按流程拓扑序排，不含自己
QStringList upstreamNodes(const vision::Flow& flow, const QString& strNode) {
    // 入边表：谁 → 我
    QHash<QString, QStringList> mapPreds;
    for (const vision::FlowEdge& e : flow.edges) mapPreds[e.strTo] << e.strFrom;  // 20261031 ZJH 建入边表：每条边记到终点名下
    // 广度优先往回找全部祖先
    QSet<QString> setSeen;
    QQueue<QString> queue;  // 20261031 ZJH 待处理的节点队列
    queue.enqueue(strNode);  // 20261031 ZJH 从自己开始往回找
    while (!queue.isEmpty()) {  // 20261031 ZJH 队列空了就找完了
        const QString strCur = queue.dequeue();  // 20261031 ZJH 取出一个节点
        for (const QString& strPred : mapPreds.value(strCur)) {              // 20261031 ZJH 看它的每个直接前驱
            if (strPred == strNode || setSeen.contains(strPred)) continue;   // 自己不算；环上不绕圈
            setSeen.insert(strPred);             // 20261031 ZJH 记为祖先
            queue.enqueue(strPred);              // 20261031 ZJH 接着往回找它的前驱
        }
    }
    // 按拓扑序排（与流程清单同一个顺序，用户看着眼熟）；成环时退回存放顺序
    QString strErr;
    QStringList lstOrder = vision::Flow::topoOrder(flow, &strErr);  // 20261031 ZJH 流程的拓扑序
    if (lstOrder.size() != flow.nodes.size()) {                     // 20261031 ZJH 拓扑序没排全说明成环
        lstOrder.clear();  // 20261031 ZJH 丢掉不完整的拓扑序
        for (const vision::FlowNode& n : flow.nodes) lstOrder << n.strName;  // 20261031 ZJH 退回按存放顺序
    }
    QStringList lst;       // 20261031 ZJH 按顺序挑出的祖先
    for (const QString& s : lstOrder) if (setSeen.contains(s)) lst << s;     // 20261031 ZJH 按顺序收下是祖先的节点
    return lst;            // 20261031 ZJH 返回全部上游节点
}

// 20260928 ZJH ⑤a：能找到多个的实例源，它的单值字段只是排第 1 的那个——候选的显示名上说清（个数 / 找到 / 通过是全部的汇总，不标）。
// 只在拾取器里说、不进体检：sortBy=score 时「第 1 个 = 最好的那个」是正当用法（Ruling ⑤-g），提醒只会是噪声
// 20260928 ZJH ⑤b：读者在这个源的逐个检测区里（bThisOne）——源的标量在每一个里就是「这一个的」，不再说「只是排第 1 的」（产品评审 PM10）
QString candDisplay(const abi::FieldDesc& fd, bool bMultiSrc, bool bThisOne) {
    const QString strShown = trToolField(fd.strDisplay);   // 20260930 ZJH P6g：插件给的显示名按界面语言（含核心接的「（逐个）」）
    if (!bMultiSrc || fd.nType == QMetaType::QVariantList) return strShown;  // 20261031 ZJH 本节点不是多实例源，或字段本身是多值时，不加说明
    // 20261031 ZJH 个数、找到、通过这三个是全部的汇总，不加说明
    if (fd.strName == QLatin1String("count") || fd.strName == QLatin1String("found") || fd.strName == QLatin1String(abi::kFieldOk)) return strShown;
    // 20261031 ZJH 显示名为空时用字段名，后面按是否在区内补一句说明
    return (strShown.isEmpty() ? fd.strName : strShown) + (bThisOne ? QCoreApplication::translate("quartz::ui::FieldPicker", "（这一个的）") : QCoreApplication::translate("quartz::ui::FieldPicker", "（只是排第 1 的）"));
}

// 20260928 ZJH ⑤b：拾取器用的逐个检测区（每次打开选择窗算一次，O(V+E)）
vision::InstanceRegions pickerRegions(const vision::Flow& flow, const vision::ToolRegistry& registry) {
    QString strErr;  // 20261031 ZJH 拓扑序失败时的原因，这里不用
    // 20261031 ZJH 按拓扑序和注册表里的实例类型信息算区
    return vision::computeInstanceRegions(flow, vision::Flow::topoOrder(flow, &strErr), vision::instanceTypeInfoFor(registry));
}

QVector<FieldCand> fieldCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry,  // 20261031 ZJH 列出某节点全部上游的输出字段，可只留数值类或去掉图像与坐标系
                                   const QString& strNode, bool bNumericOnly, bool bNoImages) {
    QVector<FieldCand> vec;  // 20261031 ZJH 候选字段
    const vision::InstanceRegions regions = pickerRegions(flow, registry);   // 20260928 ZJH ⑤b
    for (const QString& strUp : upstreamNodes(flow, strNode)) {              // 20261031 ZJH 逐个上游节点
        const vision::FlowNode* pNode = flow.node(strUp);                    // 20261031 ZJH 取这个节点
        if (!pNode) continue;  // 20261031 ZJH 节点不在流程里就跳过
        const auto pTool = registry.create(pNode->strType);   // 临时实例，只为问它有哪些输出
        if (!pTool) continue;                                  // 插件没加载：这个节点给不出候选
        const bool bMultiSrc = vision::isMultiInstanceSource(pNode->strType, pNode->params, &registry);   // 20260928 ZJH ⑤a
        const bool bThisOne = regions.mapRegionOf.value(strNode) == strUp;   // 20260928 ZJH ⑤b：读者在这个源的逐个检测区里
        const QVector<abi::FieldDesc> vecFields = vision::readerFieldsOf(regions, strNode, strUp, pTool->outputFields());   // 20260928 ZJH ⑤b：按读者看
        for (const abi::FieldDesc& fd : vecFields) {  // 20261031 ZJH 逐个输出字段
            FieldCand c;  // 20261031 ZJH 一个候选
            c.strNode = strUp;                        // 20261031 ZJH 所属节点
            c.strField = fd.strName;                  // 20261031 ZJH 字段名
            c.strDisplay = candDisplay(fd, bMultiSrc, bThisOne);   // 20260928 ZJH ⑤a：多实例源的单值字段标「（只是排第 1 的）」；⑤b 区内标「（这一个的）」
            c.strUnit = trTool(fd.strUnit);   // 20260930 ZJH P6g：单位上屏译（个 → pcs）
            c.nType = fd.nType;           // 20261031 ZJH 字段类型
            c.nElemType = fd.nElemType;   // 20260928 ZJH ⑤a：类型列按声明写「多值·小数」
            c.bNumeric = vision::fieldKindOf(fd) == vision::FieldKind::Numeric;   // 20260927 ZJH ②：与引用体检同一口径（含 Bool）
            if (bNumericOnly && !c.bNumeric) continue;  // 20261031 ZJH 只要数值时去掉非数值字段
            // 20260927 ZJH ④：条件源不列图像 / 坐标系（与体检的「标量」同一口径：fieldKindOf 判）
            if (bNoImages) {
                const vision::FieldKind kind = vision::fieldKindOf(fd);  // 20261031 ZJH 按引用体检的口径分类
                if (kind == vision::FieldKind::Image || kind == vision::FieldKind::Frame) continue;  // 20261031 ZJH 图像与坐标系不列
            }
            vec.push_back(c);  // 20261031 ZJH 收下这个候选
        }
    }
    return vec;                // 20261031 ZJH 返回全部候选
}

// 20261031 ZJH 按参数要什么收候选，候选工具取已连上的全部上游
QVector<FieldCand> fieldCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                   const QString& strNode, vision::RefNeed need) {
    return fieldCandidatesFrom(flow, registry, strNode, need, upstreamNodes(flow, strNode));   // 20261011 ZJH Q2b-T2：候选工具 = 已连上的上游
}

// 20261031 ZJH 按参数要什么收候选，候选工具由调用方给
QVector<FieldCand> fieldCandidatesFrom(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                       const QString& strNode, vision::RefNeed need, const QStringList& lstSources) {
    QVector<FieldCand> vec;                     // 20261031 ZJH 候选字段
    const vision::InstanceRegions regions = pickerRegions(flow, registry);   // 20260928 ZJH ⑤b
    for (const QString& strUp : lstSources) {   // 20261011 ZJH Q2b-T2：候选工具由调用方给（原为 upstreamNodes）
        const vision::FlowNode* pNode = flow.node(strUp);     // 20261031 ZJH 取这个节点
        if (!pNode) continue;                   // 20261031 ZJH 节点不在流程里就跳过
        const auto pTool = registry.create(pNode->strType);   // 临时实例，只为问它有哪些输出
        if (!pTool) continue;                                  // 插件没加载：这个节点给不出候选
        const bool bMultiSrc = vision::isMultiInstanceSource(pNode->strType, pNode->params, &registry);   // 20260928 ZJH ⑤a
        const bool bThisOne = regions.mapRegionOf.value(strNode) == strUp;   // 20260928 ZJH ⑤b：读者在这个源的逐个检测区里
        const QVector<abi::FieldDesc> vecFields = vision::readerFieldsOf(regions, strNode, strUp, pTool->outputFields());   // 20260928 ZJH ⑤b：按读者看
        for (const abi::FieldDesc& fd : vecFields) {          // 20261031 ZJH 逐个输出字段
            if (!vision::fieldFits(fd, need)) continue;       // 20260928 ZJH ⑤a：与引用体检同一判据
            FieldCand c;  // 20261031 ZJH 一个候选
            c.strNode = strUp;                // 20261031 ZJH 所属节点
            c.strField = fd.strName;          // 20261031 ZJH 字段名
            c.strDisplay = candDisplay(fd, bMultiSrc, bThisOne);   // 20260928 ZJH ⑤a：多实例源的单值字段标「（只是排第 1 的）」；⑤b 区内标「（这一个的）」
            c.strUnit = trTool(fd.strUnit);   // 20260930 ZJH P6g：单位上屏译（个 → pcs）
            c.nType = fd.nType;               // 20261031 ZJH 字段类型
            c.nElemType = fd.nElemType;       // 20261031 ZJH 列表字段的元素类型
            c.bNumeric = vision::fieldKindOf(fd) == vision::FieldKind::Numeric;  // 20261031 ZJH 数值类与否，与引用体检同一口径
            vec.push_back(c);                 // 20261031 ZJH 收下这个候选
        }
    }
    return vec;  // 20261031 ZJH 返回全部候选
}

// 20261031 ZJH 上游有多值字段时给一句提示：有几个、举一个例子、先改多值取法
QString multiValueHint(const QVector<FieldCand>& vecWithLists) {
    int nLists = 0;  // 20261031 ZJH 多值字段个数
    QString strExample;  // 20261031 ZJH 举例用的字段名
    for (const FieldCand& c : vecWithLists) {  // 20261031 ZJH 逐个候选看
        if (c.nType != QMetaType::QVariantList) continue;  // 20261031 ZJH 只看多值字段
        if (strExample.isEmpty()) strExample = c.strDisplay.isEmpty() ? c.strField : c.strDisplay;  // 20261031 ZJH 第一个多值字段当例子，显示名空时用字段名
        ++nLists;  // 20261031 ZJH 多值字段计数
    }
    if (nLists == 0) return QString();  // 20261031 ZJH 没有多值字段时不提示
    // 20261031 ZJH 提示写个数与例子
    return QCoreApplication::translate("quartz::ui::FieldPicker", "另有 %1 个多值字段（如「%2」）：先把本规则的「多值取法」改成每个都在限内 / 取最小 / 取最大，再来选")
        .arg(QString::number(nLists), strExample);
}

// 20261031 ZJH 这个参数要不要给「选…」：返回引用格式的整数值，-1 表示不给
int pickerFormatOf(const QString& strType, const QString& strKey) {
    // 20261031 ZJH 在引用槽表里找这个参数
    for (const vision::NodeRefSlot& slot : vision::nodeRefSlots()) {
        if (slot.strKey != strKey) continue;  // 20261031 ZJH 键名不同就跳过
        if (!slot.strType.isEmpty() && slot.strType != strType) continue;  // 20261031 ZJH 槽限定了算子类型且不是这个类型就跳过
        switch (slot.format) {                // 20261031 ZJH 按槽的引用格式分
        case vision::NodeRefFormat::BareName:  // 20261031 ZJH 只写节点名
        case vision::NodeRefFormat::NameList:  // 20261031 ZJH 节点名单
        case vision::NodeRefFormat::FieldRef:  // 20261031 ZJH 节点名点字段
        case vision::NodeRefFormat::Template:  // 20261031 ZJH 发送模板里的引用
            return static_cast<int>(slot.format);  // 20261031 ZJH 这四种给「选…」，返回格式值
        default:         // 20261031 ZJH 其余格式不给
            return -1;   // 输入图键已有下拉；PLC 写表是整张表
        }
    }
    return -1;           // 20261031 ZJH 表里没有这个参数，不给
}

// 20261031 ZJH 输出字段类型写成人话：小数、整数、是否、文字，其余用 Qt 类型名
QString fieldTypeText(int nType) {
    switch (nType) {  // 20261031 ZJH 按 Qt 元类型分
    // 20261031 ZJH 浮点类写小数
    case QMetaType::Double: case QMetaType::Float: return QCoreApplication::translate("quartz::ui::FieldPicker", "小数");
    // 20261031 ZJH 各种整型写整数
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
    // 20261031 ZJH 短整型也写整数
    case QMetaType::Short: case QMetaType::UShort: return QCoreApplication::translate("quartz::ui::FieldPicker", "整数");
    // 20261031 ZJH 布尔写是否
    case QMetaType::Bool: return QCoreApplication::translate("quartz::ui::FieldPicker", "是否");
    // 20261031 ZJH 字符串写文字
    case QMetaType::QString: return QCoreApplication::translate("quartz::ui::FieldPicker", "文字");
    default: {  // 20261031 ZJH 其余类型
        const char* szName = QMetaType(nType).name();  // 20261031 ZJH 取 Qt 的类型名
        return szName ? QString::fromLatin1(szName) : QStringLiteral("—");  // 20261031 ZJH 有类型名就用它，否则写破折号
    }
    }
}

// 20261031 ZJH 按字段声明写类型：列表写多值加元素类型，检查项与叠加写中文名
QString fieldTypeText(const abi::FieldDesc& fd) {
    if (fd.nType != QMetaType::QVariantList) return fieldTypeText(fd.nType);   // 标量：老口径
    // 20261031 ZJH 检查项字段
    if (fd.strName == QLatin1String(abi::kFieldItems)) return QCoreApplication::translate("quartz::ui::FieldPicker", "检查项");
    // 20261031 ZJH 叠加字段
    if (fd.strName == QLatin1String(abi::kFieldOverlay)) return QCoreApplication::translate("quartz::ui::FieldPicker", "叠加");
    if (fd.nElemType == QMetaType::QVariantList) return QCoreApplication::translate("quartz::ui::FieldPicker", "多值·位姿");   // 元素是六元组（bases）
    // 20261031 ZJH 元素类型不明或是结构的，只写多值
    if (fd.nElemType == 0 || fd.nElemType == QMetaType::QVariantMap) return QCoreApplication::translate("quartz::ui::FieldPicker", "多值");
    return QCoreApplication::translate("quartz::ui::FieldPicker", "多值·%1").arg(fieldTypeText(fd.nElemType));   // 多值·小数 / 多值·文字 …
}

// 20260928 ZJH ⑤b：一个值写成文字。逐个检测写回时给没跑成的那一个补占位——数值补 NaN、其余补无效值（R7）；
// 原先 NaN 写成「nan」、无效值写成空串，看着像算子吐了个怪数。NaN 写 strNan（悬停列表写「没量到」、预览写「—」），无效值一律「—」
QString valueText(const QVariant& v, const QString& strNan) {
    if (!v.isValid()) return QStringLiteral("—");   // 非数值字段的占位
    // 20261031 ZJH 一个值写成文字：无效值写破折号，NaN 写 strNan，数值保留 6 位有效数字
    bool bOk = false;
    const double d = v.toDouble(&bOk);              // 20261031 ZJH 试着转成数，bOk 记转没转成
    if (!bOk) return v.toString();                  // 文字照原样
    return std::isnan(d) ? strNan : QString::number(d, 'g', 6);  // 20261031 ZJH NaN 写 strNan，其余按 6 位有效数字
}

// 20261031 ZJH 多值逐个带序号列全，最多 64 个，给悬停提示用
QString scalarListing(const QVariantList& lst) {
    // 20260928 ZJH ⑤a：逐个带序号（1 起，与匹配轮廓上标的序号对上），最多列 64 个，其余报个数
    constexpr int kMax = 64;
    if (lst.isEmpty()) return QString();  // 20261031 ZJH 空列表不列
    const int nFirstType = lst.first().typeId();  // 20261031 ZJH 第一个元素的类型
    if (nFirstType == QMetaType::QVariantMap || nFirstType == QMetaType::QVariantList) return QString();   // 结构 / 位姿：逐个转文字是空串，不列
    QStringList lstLines;                 // 20261031 ZJH 逐行文字
    for (int i = 0; i < lst.size() && i < kMax; ++i) {  // 20261031 ZJH 列前 64 个
        lstLines << QCoreApplication::translate("quartz::ui::FieldPicker", "%1：%2").arg(i + 1).arg(valueText(lst.at(i), QCoreApplication::translate("quartz::ui::FieldPicker", "没量到")));   // 20260928 ZJH ⑤b：占位不写 nan
    }
    // 20261031 ZJH 超出 64 个的报个数
    if (lst.size() > kMax) lstLines << QCoreApplication::translate("quartz::ui::FieldPicker", "…等 %1 个").arg(lst.size() - kMax);
    return lstLines.join(QLatin1Char('\n'));  // 20261031 ZJH 每个一行
}

// 20260928 ZJH ⑤a P5：元素本身是列表的（目前只有 bases，六元组）不列；其余照列
bool listedOnResultPages(const abi::FieldDesc& fd) {
    return fd.nElemType != QMetaType::QVariantList;   // true = 列出来
}

// 20261031 ZJH 按算子的输出声明逐行列结果页，值从上次试跑的标量表里取
QVector<NodeResultRow> nodeResultRows(const QString& strNode, const QVector<abi::FieldDesc>& vecFields,
                                      const QHash<QString, QVariantList>& mapScalars) {
    QVector<NodeResultRow> vec;                   // 20261031 ZJH 结果页的各行
    for (const abi::FieldDesc& fd : vecFields) {  // 20261031 ZJH 逐个输出字段
        if (!listedOnResultPages(fd)) continue;   // 20260928 ZJH ⑤a P5：位姿列表（bases）不列——本期没有消费方
        NodeResultRow r;                 // 20261031 ZJH 一行
        r.strField = fd.strName;                     // 20261031 ZJH 字段名
        r.strDisplay = trToolField(fd.strDisplay);   // 20260930 ZJH P6g
        r.strType = fieldTypeText(fd);   // 20260928 ZJH ⑤a：按声明写（多值·小数 / 检查项 …）
        r.strUnit = trTool(fd.strUnit);   // 20260930 ZJH P6g
        const auto it = mapScalars.constFind(strNode + QLatin1Char('.') + fd.strName);  // 20261031 ZJH 按节点名点字段名查上次试跑的值
        r.bHasValue = (it != mapScalars.constEnd() && !it->isEmpty());                  // 20261031 ZJH 查到且非空才算有值
        r.strValue = r.bHasValue ? scalarPreview(*it) : QStringLiteral("—");     // 20261031 ZJH 有值写预览，没有写破折号
        if (r.bHasValue && it->size() > 1) r.strValueTip = scalarListing(*it);   // 20260928 ZJH ⑤a：悬停逐个带序号列全
        // 20260928 ZJH ⑤a：同轴的其它字段（同序、第 i 个是同一个目标）写进类型列的悬停
        if (!fd.strAxis.isEmpty()) {
            QStringList lstPeers;  // 20261031 ZJH 同轴的其它字段显示名
            for (const abi::FieldDesc& other : vecFields) {  // 20261031 ZJH 逐个看全部字段
                // 20261031 ZJH 不是自己且同轴的，收下它的显示名
                if (other.strName != fd.strName && other.strAxis == fd.strAxis) lstPeers << QCoreApplication::translate("quartz::ui::FieldPicker", "「%1」").arg(other.strDisplay.isEmpty() ? other.strName : trToolField(other.strDisplay));
            }
            // 20261031 ZJH 有同轴字段时写进类型列悬停提示
            if (!lstPeers.isEmpty()) r.strTypeTip = QCoreApplication::translate("quartz::ui::FieldPicker", "与%1同序：第 i 个是同一个目标（找到几个就几个，没产出时为空）").arg(lstPeers.join(QCoreApplication::translate("quartz::ui::FieldPicker", "、")));
        }
        vec.push_back(r);  // 20261031 ZJH 收下这一行
    }
    return vec;            // 20261031 ZJH 返回结果页的各行
}

// 20261031 ZJH 多值预览：单值直接写，多值写前三个再报个数，空写破折号
QString scalarPreview(const QVariantList& lst) {
    if (lst.isEmpty()) return QStringLiteral("—");  // 20261031 ZJH 空列表写破折号
    // 20260928 ZJH ⑤a：元素是结构（检查项 / 叠加）或嵌套列表（位姿）时逐个转文字全是空串，原先显示成「, , （共 3 个）」——只报个数
    const int nFirstType = lst.first().typeId();    // 20261031 ZJH 第一个元素的类型
    // 20261031 ZJH 元素是结构或嵌套列表时只报个数
    if (nFirstType == QMetaType::QVariantMap || nFirstType == QMetaType::QVariantList) return QCoreApplication::translate("quartz::ui::FieldPicker", "（共 %1 个）").arg(lst.size());
    auto one = [](const QVariant& v) { return valueText(v, QStringLiteral("—")); };   // 20260928 ZJH ⑤b：占位写「—」（预览只有几个字的地方）
    if (lst.size() == 1) return one(lst.first());   // 20261031 ZJH 只有一个时直接写
    QStringList lstHead;  // 20261031 ZJH 前几个的文字
    for (int i = 0; i < 3 && i < lst.size(); ++i) lstHead << one(lst.at(i));          // 20261031 ZJH 取前三个
    const QString strMore = lst.size() > 3 ? QStringLiteral(" …") : QString();        // 20261031 ZJH 超过三个时补省略号
    // 20261031 ZJH 写前三个、省略号与总个数
    return QCoreApplication::translate("quartz::ui::FieldPicker", "%1%2（共 %3 个）").arg(lstHead.join(QStringLiteral(", ")), strMore).arg(lst.size());
}

// 20261031 ZJH 节点名单打开选择窗时勾哪些：空值全勾，否则按原值
QStringList nameListInitialChecks(const QString& strCurrent, const QStringList& lstNodes) {
    if (strCurrent.trimmed().isEmpty()) return lstNodes;   // 空 = 全部上游：全勾
    QStringList lst;  // 20261031 ZJH 原值里的名字
    // 20261031 ZJH 按分号拆开，去首尾空白
    for (const QString& s : strCurrent.split(QLatin1Char(';'), Qt::SkipEmptyParts)) lst << s.trimmed();
    return lst;       // 20261031 ZJH 返回要勾的名字
}

// 20261031 ZJH 节点名单确定时写回什么：全勾且原值空时写空串，否则按上游顺序收勾上的
QString nameListResult(const QStringList& lstChecked, const QString& strCurrent, const QStringList& lstNodes) {
    // 原值为空、候选全都还勾着：用户没动，保持空（「全部上游」与「列出此刻全部」语义不同——新连的上游进不进）
    if (strCurrent.trimmed().isEmpty()) {
        bool bAll = !lstNodes.isEmpty();  // 20261031 ZJH 有候选才可能全勾
        // 20261031 ZJH 有一个没勾就不是全勾
        for (const QString& s : lstNodes) if (!lstChecked.contains(s)) { bAll = false; break; }
        if (bAll) return QString();       // 20261031 ZJH 全勾时写回空串，保持全部上游
    }
    QStringList lstOut;                   // 20261031 ZJH 写回的名字
    for (const QString& s : lstNodes) if (lstChecked.contains(s)) lstOut << s;   // 按上游顺序
    for (const QString& s : strCurrent.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {    // 20261031 ZJH 再看原值里的每个名字
        const QString t = s.trimmed();    // 20261031 ZJH 去首尾空白
        if (!t.isEmpty() && !lstNodes.contains(t) && !lstOut.contains(t)) lstOut << t;   // 不在候选里的原样保留
    }
    return lstOut.join(QLatin1Char(';'));  // 20261031 ZJH 用分号连起来写回
}

// 20260928 ZJH ⑤b R8：见头注。每次现算区（O(V+E)，与拾取器同一个 pickerRegions）——结果页 / 输出页换节点时才调，不在热路径上
QVector<abi::FieldDesc> outsideViewFields(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode,
                                          QString* pstrRegion) {
    if (pstrRegion) pstrRegion->clear();  // 20261031 ZJH 先清空带回的区名
    const vision::FlowNode* pNode = flow.node(strNode);  // 20261031 ZJH 取这个节点
    if (!pNode) return {};                                                                  // 节点不在这份流程里（刚删 / 改名）：没有可列的
    const QVector<abi::FieldDesc> vecDeclared = registry.outputFields(pNode->strType);     // 有缓存；插件没加载时为空
    const vision::InstanceRegions regions = pickerRegions(flow, registry);                 // 20261031 ZJH 算一次逐个检测区
    if (pstrRegion) *pstrRegion = regions.mapRegionOf.value(strNode);                      // 只认合法区（区有错时引擎不展开，字段仍是单值）
    return vision::readerFieldsOf(regions, QString(), strNode, vecDeclared);                // 读者名空 = 区外的人（结果页 / 输出页 / 上位机）
}

// 20261031 ZJH 输出页整页置灰时提示行与悬停写的那句话
QString instanceOutputNote(const QString& strRegion) {
    // 20261031 ZJH 带上所在区的源名
    return QCoreApplication::translate("quartz::ui::FieldPicker", "逐个结果不对外发：本节点在「%1」的逐个检测区里，对外只发工位总结论（每一个的结果在界面、记录库里看）").arg(strRegion);
}

}
