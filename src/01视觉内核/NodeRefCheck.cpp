// 20260927 ZJH ②：见 NodeRefCheck.h 头注
#include "NodeRefCheck.h"

#include "NodeRefs.h"
#include "ToolRegistry.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaType>
#include <QQueue>
#include <QRegularExpression>
#include <QSet>

namespace quartz::vision {

namespace {

// 20260927 ZJH 这个引用槽要的是什么
enum class Need {
    Image,      // 输入图键：每个目标必须是图
    Numeric,    // 判定规则两侧、PLC 写表的 key：要数值
    Scalar,     // 发送结果模板：数值或文本都行，图 / 坐标系不行
    Ok,         // 判定 useNodes：目标要出「通过」
    Node        // 几何运算 / 位置修正 / 像素转物理的 nodeA/nodeB：只认节点（读哪些字段写死在算子里）
};

Need needOf(const NodeRefSlot& slot) {
    if (slot.strKey == QLatin1String("imageFrom") || slot.strKey == QLatin1String("imageFromB")) return Need::Image;
    switch (slot.format) {
    case NodeRefFormat::FieldRef:    return Need::Numeric;   // 判定规则左右
    case NodeRefFormat::JsonRowsKey: return Need::Numeric;   // PLC 写表
    case NodeRefFormat::Template:    return Need::Scalar;    // 发送结果模板
    case NodeRefFormat::NameList:    return Need::Ok;        // 判定 useNodes
    case NodeRefFormat::BareName:    return Need::Node;
    case NodeRefFormat::FieldRefList: return Need::Image;    // 目前只有输入图键用这个格式
    }
    return Need::Node;
}

// 20260927 ZJH 空着就一定出错的引用槽（运行期必读）。按依赖键被藏起来时不算（先过 slotActive）
bool isRequired(const QString& strType, const QString& strKey) {
    static const QSet<QString> s_set = {
        QStringLiteral("GeoCalc/nodeA"), QStringLiteral("GeoCalc/nodeB"),                 // 几何运算两个元素都读
        QStringLiteral("Fixture/nodeA"), QStringLiteral("Fixture/nodeB"),                 // nodeB 只在点+角度 / 两点模式可见
        // 20260927 ZJH ② 复查 C1：像素转物理只有 nodeA 必填。nodeB 两点模式下可见但**可选**——留空时算子读 nodeA 自己的
        // row1/col1/row2/col2（PixelToPhysicalTool.cpp:164，规格提示原话「留空则改从上游节点的 row2/col2 取」），
        // 那是拟合直线接像素转物理量线段长的推荐用法。原先把「可见」当成「必填」，推荐用法挂红标、清空 nodeB 被提交闸拦
        QStringLiteral("PixelToPhysical/nodeA"),
        QStringLiteral("ImageMath/imageFromB")                                            // 图像运算第二张图
    };
    return s_set.contains(strType + QLatin1Char('/') + strKey);
}

// 20260927 ZJH 规格里这个键的定义；没有返回空指针
const abi::ParamSpec* specOf(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& spec : vecSpecs) {
        if (spec.strKey == strKey) return &spec;
    }
    return nullptr;
}

// 20260927 ZJH 这个槽此刻用不用：规格声明了依赖键时，依赖键的有效值要在 lstShowWhen 里（面板藏起来的槽运行期也不读）
bool slotActive(const abi::ParamSpec& spec, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& params) {
    if (spec.strDependKey.isEmpty() || spec.lstShowWhen.isEmpty()) return true;
    QString strDep;
    if (params.contains(spec.strDependKey)) strDep = params.value(spec.strDependKey).toString();
    else if (const abi::ParamSpec* pDep = specOf(vecSpecs, spec.strDependKey)) strDep = pDep->varDefault.toString();
    for (const QVariant& v : spec.lstShowWhen) {
        if (v.toString() == strDep) return true;
    }
    return false;
}

// 20260927 ZJH 像不像一个数：填成「12.5」「-0.5」「1.5e3」「12,5」（逗号小数）都算
bool looksLikeNumber(const QString& strItem) {
    bool bOk = false;
    strItem.toDouble(&bOk);
    if (bOk) return true;
    QString strComma = strItem;
    strComma.replace(QLatin1Char(','), QLatin1Char('.'));
    strComma.toDouble(&bOk);
    return bOk;
}

// 20260927 ZJH 「名.字段」按最后一个点切（与 NodeRefs 同口径：点不能在最前）
// 20260927 ZJH ② 复查 C6：点后面还得有字段名。「卡尺.」切出来字段是空串，原先当成整节点引用跳过了字段检查，
// 运行期 hasScalar("卡尺.") / hasImage("图像源.") 必然查不到——这里就判它写法不对
bool shapedFieldRef(const QString& strItem) {
    const QString strTrim = strItem.trimmed();
    const int nDot = strTrim.lastIndexOf(QLatin1Char('.'));
    return nDot > 0 && nDot < strTrim.size() - 1;
}

// 20260927 ZJH 判定规则键 rule{k}Left / rule{k}Right：返回 k（1..4），pbLeft 写哪一侧；不是规则键返回 0
int judgeRuleOf(const QString& strKey, bool* pbLeft) {
    static const QRegularExpression s_re(QStringLiteral("^rule(\\d)(Left|Right)$"));
    const QRegularExpressionMatch m = s_re.match(strKey);
    if (!m.hasMatch()) return 0;
    if (pbLeft) *pbLeft = m.captured(2) == QLatin1String("Left");
    return m.captured(1).toInt();
}

// 20260927 ZJH 发送结果的内建占位符（SendResultParams 按精确名匹配）
bool isBuiltinPlaceholder(const QString& strItem) {
    return strItem == QLatin1String("station") || strItem == QLatin1String("seq") || strItem == QLatin1String("partNo") ||
           strItem == QLatin1String("result");
}

// 20260927 ZJH 体检上下文：拓扑序下标、祖先集缓存、输出字段查询
struct Checker {
    const Flow&         flow;
    const ToolRegistry& registry;
    QHash<QString, int> mapOrder;                     // 节点 → Flow::topoOrder 下标；成环时为空（不做顺序判断）
    QHash<QString, QSet<QString>> mapAncestors;       // 祖先集缓存
    QVector<RefIssue>   vecOut;

    Checker(const Flow& f, const ToolRegistry& r) : flow(f), registry(r) {
        QString strErr;
        const QStringList lstOrder = Flow::topoOrder(flow, &strErr);
        for (int i = 0; i < lstOrder.size(); ++i) mapOrder.insert(lstOrder.at(i), i);
    }

    // 沿前驱广度优先找全部祖先（带环保护）
    const QSet<QString>& ancestorsOf(const QString& strNode) {
        auto it = mapAncestors.find(strNode);
        if (it != mapAncestors.end()) return it.value();
        QSet<QString> set;
        QQueue<QString> queue;
        queue.enqueue(strNode);
        while (!queue.isEmpty()) {
            const QString strCur = queue.dequeue();
            for (const QString& strPred : flow.predecessors(strCur)) {
                if (set.contains(strPred) || strPred == strNode) continue;
                set.insert(strPred);
                queue.enqueue(strPred);
            }
        }
        return mapAncestors.insert(strNode, set).value();
    }

    const abi::FieldDesc* fieldOf(const QString& strType, const QString& strField, QVector<abi::FieldDesc>* pHold) {
        *pHold = registry.outputFields(strType);
        for (const abi::FieldDesc& fd : *pHold) {
            if (fd.strName == strField) return &fd;
        }
        return nullptr;
    }

    // 这个节点这一轮有没有「节点.image」：启用的看自己声明没有；停用的看能不能从首前驱转发（FlowEngine::forwardImageOfSkipped 同一判据）
    bool imageAvailable(const QString& strNode, QSet<QString>& setSeen) {
        if (setSeen.contains(strNode)) return false;   // 环保护
        setSeen.insert(strNode);
        const FlowNode* pNode = flow.node(strNode);
        if (!pNode || !registry.has(pNode->strType)) return false;
        bool bDeclares = false;
        for (const abi::FieldDesc& fd : registry.outputFields(pNode->strType)) {
            if (fd.strName == QLatin1String("image")) { bDeclares = true; break; }
        }
        if (!bDeclares) return false;
        if (pNode->bEnabled) return true;
        const QStringList lstPreds = flow.predecessors(strNode);
        return !lstPreds.isEmpty() && imageAvailable(lstPreds.first(), setSeen);
    }

    void add(const QString& strNode, const QString& strKey, RefIssueCode code, const QString& strText,
             const QString& strTarget = QString(), const QString& strField = QString(), RefIssueLevel level = RefIssueLevel::Error) {
        RefIssue issue;
        issue.strNode = strNode;
        issue.strKey = strKey;
        issue.level = level;
        issue.code = code;
        issue.strTargetNode = strTarget;
        issue.strTargetField = strField;
        issue.strText = strText;
        vecOut.push_back(issue);
    }

    // 一个引用目标与持有者的先后关系：祖先 = 好；后代或无连线但排在后面 = 这一轮读不到；无连线排在前面 = 碰巧
    void checkOrder(const QString& strHolder, const QString& strKey, const NodeRefTarget& t) {
        if (ancestorsOf(strHolder).contains(t.strNode)) return;
        const bool bDescendant = ancestorsOf(t.strNode).contains(strHolder);
        const bool bOrderKnown = mapOrder.contains(strHolder) && mapOrder.contains(t.strNode);
        if (bDescendant || (bOrderKnown && mapOrder.value(t.strNode) > mapOrder.value(strHolder))) {
            add(strHolder, strKey, RefIssueCode::RunsLater,
                bDescendant ? QStringLiteral("「%1」在本节点之后才跑（它在本节点下游），这一轮读不到它的值").arg(t.strNode)
                            : QStringLiteral("「%1」与本节点没有连线，按名字排序它排在本节点之后，这一轮读不到它的值——请连一根线").arg(t.strNode),
                t.strNode, t.strField);
            return;
        }
        add(strHolder, strKey, RefIssueCode::Unordered,
            QStringLiteral("「%1」与本节点没有连线，只是按名字排序碰巧先跑，改名可能翻转——请连一根线").arg(t.strNode), t.strNode, t.strField,
            RefIssueLevel::Warning);
    }

    // 一个字段引用的种类检查
    void checkKind(const QString& strHolder, const QString& strKey, Need need, const NodeRefTarget& t, const abi::FieldDesc& fd) {
        const FieldKind kind = fieldKindOf(fd);
        const QString strRef = t.strNode + QLatin1Char('.') + t.strField;
        const bool bImageLike = kind == FieldKind::Image || kind == FieldKind::Frame;
        switch (need) {
        case Need::Image:
            if (kind != FieldKind::Image) add(strHolder, strKey, RefIssueCode::KindMismatch, QStringLiteral("「%1」不是图像，这里读不到输入图").arg(strRef), t.strNode, t.strField);
            return;
        case Need::Numeric:
            if (bImageLike) {
                add(strHolder, strKey, RefIssueCode::KindMismatch, QStringLiteral("「%1」是图像 / 坐标系，这里要的是数值").arg(strRef), t.strNode, t.strField);
            } else if (kind == FieldKind::Text) {
                add(strHolder, strKey, RefIssueCode::KindText, QStringLiteral("「%1」是文本，内容不是数字时这一项每件都不合格").arg(strRef), t.strNode,
                    t.strField, RefIssueLevel::Warning);
            } else if (kind == FieldKind::List || fd.bMultiRow) {
                add(strHolder, strKey, RefIssueCode::KindList, QStringLiteral("「%1」是多值字段，这里只取第一个值").arg(strRef), t.strNode, t.strField,
                    RefIssueLevel::Warning);
            }
            return;
        case Need::Scalar:
            if (bImageLike) add(strHolder, strKey, RefIssueCode::KindMismatch, QStringLiteral("模板里的「{%1}」是图像 / 坐标系，发不出去").arg(strRef), t.strNode, t.strField);
            return;
        case Need::Ok:
        case Need::Node:
            return;
        }
    }

    void checkNode(const FlowNode& node) {
        const int nFirst = vecOut.size();   // 本节点的问题从这里开始（持有者停用时统一降级）
        const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(node.strType);
        for (const NodeRefSlot& slot : refSlotsFor(node.strType)) {
            const abi::ParamSpec* pSpec = specOf(vecSpecs, slot.strKey);
            if (!pSpec) continue;                                       // 这个算子没有这个键（不吃图的算子没有 imageFrom）
            if (!slotActive(*pSpec, vecSpecs, node.params)) continue;   // 面板藏起来的槽运行期也不读
            checkSlot(node, slot, *pSpec);
        }
        if (!node.bEnabled) {
            // 20260927 ZJH 持有者停用：它这一轮不跑，引用读不读得到都不影响结果——全降为提示，不进任何闸
            for (int i = nFirst; i < vecOut.size(); ++i) {
                vecOut[i].level = RefIssueLevel::Warning;
                vecOut[i].strText += QStringLiteral("（本节点已停用，不影响这一轮）");
            }
        }
    }

    void checkSlot(const FlowNode& node, const NodeRefSlot& slot, const abi::ParamSpec& spec) {
        const QString& strKey = slot.strKey;
        const QString strValue = effectiveRefValue(node.strType, node.params, strKey, &registry);
        const Need need = needOf(slot);
        bool bLeft = false;
        const int nRule = node.strType == QLatin1String("Judge") ? judgeRuleOf(strKey, &bLeft) : 0;

        if (strValue.trimmed().isEmpty()) {
            // 判定规则只填一侧：挂在**空着的这一侧**（先填左、再填右的正常录入不会在填第一半时被拦）
            if (nRule > 0) {
                const QString strOther = QStringLiteral("rule%1%2").arg(nRule).arg(bLeft ? QStringLiteral("Right") : QStringLiteral("Left"));
                if (!effectiveRefValue(node.strType, node.params, strOther, &registry).trimmed().isEmpty()) {
                    add(node.strName, strKey, RefIssueCode::OneSided,
                        QStringLiteral("规则 %1 只填了一侧，这条规则每件都判不合格——两侧都要填「节点.字段」").arg(nRule));
                }
            } else if (isRequired(node.strType, strKey)) {
                add(node.strName, strKey, RefIssueCode::RequiredEmpty, QStringLiteral("「%1」必须填").arg(spec.strLabel.isEmpty() ? strKey : spec.strLabel));
            }
            return;
        }
        // 运行期不 trim 的槽（单键输入图、第二张图、整节点名）：首尾空白会让它对不上
        const bool bRawAtRuntime = (strKey == QLatin1String("imageFrom") && !spec.bMultiKey) || strKey == QLatin1String("imageFromB") ||
                                   slot.format == NodeRefFormat::BareName;
        if (bRawAtRuntime && strValue != strValue.trimmed()) {
            add(node.strName, strKey, RefIssueCode::Whitespace, QStringLiteral("「%1」首尾有空白，运行时对不上——删掉空白").arg(strValue));
            return;
        }
        // 写法检查（按格式）
        switch (slot.format) {
        case NodeRefFormat::FieldRef: {
            const QString strItem = strValue.trimmed();
            if (looksLikeNumber(strItem)) {
                add(node.strName, strKey, RefIssueCode::NumberLiteral,
                    QStringLiteral("填的是数字「%1」：规则两侧都要填「节点.字段」，常数请填在上下限里").arg(strItem));
                return;
            }
            if (!shapedFieldRef(strItem)) {
                add(node.strName, strKey, RefIssueCode::BadShape, QStringLiteral("「%1」不是「节点.字段」的写法").arg(strItem));
                return;
            }
            break;
        }
        case NodeRefFormat::FieldRefList:
            for (const QString& strItem : refItemsIn(slot.format, strValue)) {
                if (!shapedFieldRef(strItem)) add(node.strName, strKey, RefIssueCode::BadShape, QStringLiteral("「%1」不是「节点.字段」的写法").arg(strItem));
            }
            break;
        case NodeRefFormat::JsonRowsKey:
            if (!checkRows(node.strName, strKey, strValue)) return;   // 表本身坏了：报过了，不再往下查
            break;
        case NodeRefFormat::Template: {
            const bool bFail = node.params.value(QStringLiteral("onMissing"), QStringLiteral("fail")).toString() != QLatin1String("empty");
            for (const QString& strItem : refItemsIn(slot.format, strValue)) {
                if (isBuiltinPlaceholder(strItem) || shapedFieldRef(strItem)) continue;
                // 20260927 ZJH ② 复查 C7：空占位符「{}」「{ }」运行期也匹配（SendResultParams 的正则是 [^{}]*），查不到字段，
                // 缺字段策略为 fail 时整条发不出去
                add(node.strName, strKey, RefIssueCode::TemplatePlaceholder,
                    strItem.isEmpty() ? QStringLiteral("模板里有空的占位符「{}」，运行时查不到任何字段——删掉它，或填「节点.字段」")
                                      : QStringLiteral("模板里的「{%1}」既不是内建占位符（station / seq / partNo / result），也不是「节点.字段」").arg(strItem),
                    QString(), QString(), bFail ? RefIssueLevel::Error : RefIssueLevel::Warning);
            }
            break;
        }
        case NodeRefFormat::BareName:
        case NodeRefFormat::NameList:
            break;
        }
        // 逐个目标
        const QVector<NodeRefTarget> vecTargets = refsIn(slot.format, strValue);
        const bool bIsDefault = strValue.trimmed() == spec.varDefault.toString().trimmed();
        bool bPlaceholderReported = false;
        for (const NodeRefTarget& t : vecTargets) {
            if (t.strNode == node.strName) {
                // 判定引用本节点**前面**规则的 ruleNValue：运行期按 1→4 顺序算、立刻写表，读得到
                bool bEarlierRule = false;
                if (nRule > 0) {
                    static const QRegularExpression s_reVal(QStringLiteral("^rule(\\d)Value$"));
                    const QRegularExpressionMatch m = s_reVal.match(t.strField);
                    bEarlierRule = m.hasMatch() && m.captured(1).toInt() < nRule;
                    // 20260927 ZJH ② 复查 C5：前面那条规则两侧都空着时，判定算子给它的 ruleNValue 写的是空列表，
                    // 引用它的这一条每件都缺字段、判不合格——读得到的前提是那条规则真的在算
                    if (bEarlierRule) {
                        const int nRef = m.captured(1).toInt();
                        const auto fnSide = [&](const char* szSide) {
                            return effectiveRefValue(node.strType, node.params, QStringLiteral("rule%1%2").arg(nRef).arg(QLatin1String(szSide)), &registry)
                                .trimmed().isEmpty();
                        };
                        if (fnSide("Left") && fnSide("Right")) {
                            add(node.strName, strKey, RefIssueCode::EmptyRuleRef,
                                QStringLiteral("规则 %1 两侧都空着，它的值每件都是空的，这条规则每件都判不合格").arg(nRef), t.strNode, t.strField);
                        }
                    }
                }
                if (!bEarlierRule) add(node.strName, strKey, RefIssueCode::SelfRef, QStringLiteral("读的是本节点自己，这一轮还没算出这个值"), t.strNode, t.strField);
                continue;
            }
            const FlowNode* pTarget = flow.node(t.strNode);
            if (!pTarget) {
                if (bIsDefault) {
                    // 还是规格缺省的占位值：同一槽合并成一条，说清楚该怎么改（光度立体的缺省是四个「光N」，别让人以为要去建四个节点）
                    if (!bPlaceholderReported) {
                        add(node.strName, strKey, RefIssueCode::DefaultPlaceholder,
                            QStringLiteral("还是缺省的占位值「%1」，流程里没有这个节点——请连线，或在下拉 / 选择器里选").arg(strValue.trimmed()), t.strNode);
                        bPlaceholderReported = true;
                    }
                } else {
                    add(node.strName, strKey, RefIssueCode::NodeMissing, QStringLiteral("「%1」不在流程里").arg(t.strNode), t.strNode, t.strField);
                }
                continue;
            }
            checkOrder(node.strName, strKey, t);
            if (!registry.has(pTarget->strType)) {
                add(node.strName, strKey, RefIssueCode::TypeUnregistered,
                    QStringLiteral("「%1」的类型 %2 未登记（插件未加载？），没法核对它的输出").arg(t.strNode, pTarget->strType), t.strNode);
                continue;
            }
            if (!pTarget->bEnabled) {
                if (need == Need::Image) {
                    // 停用的出图节点会把首前驱的图转发成自己的 image——转得下来就不算错
                    QSet<QString> setSeen;
                    if (t.strField == QLatin1String("image") && imageAvailable(t.strNode, setSeen)) continue;
                    add(node.strName, strKey, RefIssueCode::TargetDisabled, QStringLiteral("「%1」已停用，它的图转发不下来").arg(t.strNode), t.strNode, t.strField);
                } else {
                    add(node.strName, strKey, RefIssueCode::TargetDisabled, QStringLiteral("「%1」已停用，这一轮没有它的值").arg(t.strNode), t.strNode, t.strField);
                }
                continue;
            }
            if (need == Need::Ok) {
                QVector<abi::FieldDesc> vecHold;
                if (!fieldOf(pTarget->strType, QStringLiteral("ok"), &vecHold))
                    add(node.strName, strKey, RefIssueCode::NoOk, QStringLiteral("「%1」不出「通过」，判定点不了它").arg(t.strNode), t.strNode);
                continue;
            }
            if (t.strField.isEmpty()) continue;   // 整节点引用（nodeA/nodeB）：读哪些字段写死在算子里
            QVector<abi::FieldDesc> vecHold;
            const abi::FieldDesc* pFd = fieldOf(pTarget->strType, t.strField, &vecHold);
            if (!pFd) {
                add(node.strName, strKey, RefIssueCode::FieldMissing,
                    QStringLiteral("「%1」（%2）没有输出字段「%3」").arg(t.strNode, pTarget->strType, t.strField), t.strNode, t.strField);
                continue;
            }
            checkKind(node.strName, strKey, need, t, *pFd);
        }
    }

    // PLC 写分配表本身的写法（与 PlcWriteParams 的 parseRows 同口径）；坏了返回 false
    bool checkRows(const QString& strHolder, const QString& strKey, const QString& strValue) {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError) {
            add(strHolder, strKey, RefIssueCode::BadRows, QStringLiteral("PLC 分配表不是合法的 JSON：%1").arg(err.errorString()));
            return false;
        }
        if (!doc.isArray()) {
            add(strHolder, strKey, RefIssueCode::BadRows, QStringLiteral("PLC 分配表要是一个数组（[ … ]）"));
            return false;
        }
        const QJsonArray arr = doc.array();
        bool bOk = true;
        for (int i = 0; i < arr.size(); ++i) {
            if (!arr.at(i).isObject()) {
                add(strHolder, strKey, RefIssueCode::BadRows, QStringLiteral("PLC 分配表第 %1 行不是 { … } 对象").arg(i + 1));
                bOk = false;
                continue;
            }
            const QString strRowKey = arr.at(i).toObject().value(QStringLiteral("key")).toString().trimmed();
            if (strRowKey.isEmpty()) {
                add(strHolder, strKey, RefIssueCode::BadRows, QStringLiteral("PLC 分配表第 %1 行没有填 key").arg(i + 1));
                bOk = false;
            } else if (!shapedFieldRef(strRowKey)) {
                add(strHolder, strKey, RefIssueCode::BadShape, QStringLiteral("PLC 分配表第 %1 行的 key「%2」不是「节点.字段」的写法").arg(i + 1).arg(strRowKey));
            }
        }
        return bOk;
    }
};

}   // namespace

FieldKind fieldKindOf(const abi::FieldDesc& fd) {
    switch (fd.nType) {
    case QMetaType::UnknownType:
        return fd.strName == QLatin1String("base") ? FieldKind::Frame : FieldKind::Image;   // K1 约定（守护用例钉住白名单）
    case QMetaType::Double: case QMetaType::Float:
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
    case QMetaType::Short: case QMetaType::UShort: case QMetaType::Bool:
        return FieldKind::Numeric;   // 数值口径含 Bool（判定可以拿「找到没有」当 0/1 比）
    case QMetaType::QString:
        return FieldKind::Text;
    case QMetaType::QVariantList:
        return FieldKind::List;
    default:
        return FieldKind::Other;
    }
}

QVector<RefIssue> checkNodeRefs(const Flow& flow, const ToolRegistry& registry, const QString& strOnly) {
    Checker checker(flow, registry);
    for (const FlowNode& node : flow.nodes) {
        if (!strOnly.isEmpty() && node.strName != strOnly) continue;   // 只查这一个节点
        checker.checkNode(node);
    }
    return checker.vecOut;
}

QString describeRefIssue(const RefIssue& issue, const Flow& flow, const ToolRegistry& registry) {
    QString strLabel = issue.strKey;   // 参数中文名：规格里有就用它
    if (const FlowNode* pNode = flow.node(issue.strNode)) {
        if (const abi::ParamSpec* pSpec = specOf(registry.paramSpecs(pNode->strType), issue.strKey)) {
            if (!pSpec->strLabel.isEmpty()) strLabel = pSpec->strLabel;
        }
    }
    return QStringLiteral("「%1」%2：%3").arg(issue.strNode, strLabel, issue.strText);
}

QStringList refIssueLogLines(const QString& strStation, const Flow& flow, const ToolRegistry& registry) {
    QStringList lst;
    for (const RefIssue& issue : checkNodeRefs(flow, registry)) {
        lst << QStringLiteral("%1：%2（%3）").arg(strStation, describeRefIssue(issue, flow, registry),
                                                   issue.level == RefIssueLevel::Error ? QStringLiteral("错误") : QStringLiteral("提醒"));
    }
    return lst;
}

QString refIssueIdentity(const RefIssue& issue) {
    return QStringLiteral("%1|%2|%3|%4|%5").arg(issue.strNode, issue.strKey).arg(static_cast<int>(issue.code)).arg(issue.strTargetNode, issue.strTargetField);
}

QVector<RefIssue> newRefErrors(const QVector<RefIssue>& vecBefore, const QVector<RefIssue>& vecAfter) {
    QSet<QString> setBeforeErr;   // 之前就是错误的身份（提示不收）
    for (const RefIssue& issue : vecBefore) {
        if (issue.level == RefIssueLevel::Error) setBeforeErr.insert(refIssueIdentity(issue));
    }
    QVector<RefIssue> vecOut;
    for (const RefIssue& issue : vecAfter) {
        if (issue.level != RefIssueLevel::Error) continue;                    // 提示不拦
        if (setBeforeErr.contains(refIssueIdentity(issue))) continue;          // 原来就是这条错误：不算新引入
        vecOut.push_back(issue);
    }
    return vecOut;   // 新引入的错误（含提示升成错误的）
}

}   // namespace quartz::vision
