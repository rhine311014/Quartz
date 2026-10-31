// 20260927 ZJH ②：见 NodeRefCheck.h 头注
#include "NodeRefCheck.h"
#include "ToolText.h"   // 20260930 ZJH P6h：abi::toolText（报错里引用的参数名按界面语言）
#include "Expr.h"   // 20260929 ZJH P5c：计算规则的写法检查（编译表达式、引用在不在列表处）
#include "CalcRules.h"   // 20260929 ZJH P5e-1：计算规则的解析与计算节点同一份（裁定 P5-r）
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b：逐个检测区（执行顺序、读者视图、区的问题）
#include "PlcWordNames.h"   // 20261029 ZJH 全仓审核：PLC 写分配表的 format / wordOrder 白名单与 scale 规则（与运行期同一份）

#include "NodeRefs.h"
#include "ToolRegistry.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>        // 20260928 ZJH ⑤a：实例源 → 受影响的跟随节点（有序，文案稳定）
#include <QMetaType>
#include <QQueue>
#include <QRegularExpression>
#include <QSet>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {

// 20260928 ZJH ⑤a：字段名参数——值是「本节点另一个节点槽所指节点」的**字段名**（不是节点名，改名同步不用动，所以不在 nodeRefSlots）。
// 运行期按「节点.字段」读一个数（ToolHelpers.h 的 readUpstreamNumber：文字 / 多值都当接线错误）。
// Ruling ②-d 把它们留给 ⑤a：原先体检看不见，拼错、接到列表 / 文字都要到运行期才 BadInput
struct FieldParam {
    const char* szType;      // 算子类型
    const char* szKey;       // 字段名参数的键
    const char* szNodeKey;   // 它读的是哪个节点槽里的节点
};
// 20261031 ZJH 全部字段名参数的登记
const FieldParam kFieldParams[] = {
    {"PixelToPhysical", "valueField", "nodeA"},   // 长度 / 面积两种模式读 nodeA 的这个字段（PixelToPhysicalTool::run 的长度 / 面积分支）
    {"Fixture", "angleField", "nodeB"},           // 点 + 角度模式读 nodeB 的这个字段（FixtureTool::run 的点 + 角度分支）
};

// 20260928 ZJH ⑤a：多值接单值时给人看的话——按持有者说实话（运行期怎么失败、该怎么改），PLC 读额外指路到它的单值字段
QString multiValueText(const QString& strHolderType, const QString& strRef, const QString& strTargetNode, const QString& strTargetType) {
    // 20261031 ZJH 上游是 PLC 读时，额外指路到它的单值字段
    const QString strPlcHint = strTargetType == QLatin1String("PlcRead")
                                   ? QCoreApplication::translate("NodeRefCheck", "（只读 1 个值时改读「%1.value」）").arg(strTargetNode)
                                   : QString();
    if (strHolderType == QLatin1String("Judge")) {  // 20261031 ZJH 持有者是判定
        // 20261031 ZJH 判定：改多值取法或读单值字段
        return QCoreApplication::translate("NodeRefCheck", "「%1」一轮有多个值（找到几个就几个），规则只比一个数——把本规则的「多值取法」改成每个都在限内 / 取最小 / 取最大，"
                              "或读对应的单值字段（只是排第 1 的）%2").arg(strRef, strPlcHint);
    }
    if (strHolderType == QLatin1String("PlcWrite")) {  // 20261031 ZJH 持有者是 PLC 写
        // 20261031 ZJH PLC 写：一行只写一个值
        return QCoreApplication::translate("NodeRefCheck", "「%1」一轮有多个值，PLC 一行只写一个——改填单值字段（只是排第 1 的）%2；逐个写出暂不支持").arg(strRef, strPlcHint);
    }
    // 20261031 ZJH 其余持有者：改填单值字段
    return QCoreApplication::translate("NodeRefCheck", "「%1」一轮有多个值，这里只接一个值——改填单值字段%2").arg(strRef, strPlcHint);
}

// 20260927 ZJH 空着就一定出错的引用槽（运行期必读）。按依赖键被藏起来时不算（先过 slotActive）
bool isRequired(const QString& strType, const QString& strKey) {
    static const QSet<QString> s_set = {  // 20261031 ZJH 类型与键拼成的必填槽集合
        QStringLiteral("GeoCalc/nodeA"), QStringLiteral("GeoCalc/nodeB"),                 // 几何运算两个元素都读
        QStringLiteral("Fixture/nodeA"), QStringLiteral("Fixture/nodeB"),                 // nodeB 只在点+角度 / 两点模式可见
        // 20260927 ZJH ② 复查 C1：像素转物理只有 nodeA 必填。nodeB 两点模式下可见但**可选**——留空时算子读 nodeA 自己的
        // row1/col1/row2/col2（PixelToPhysicalTool::run 的两点分支，规格提示原话「留空则改从上游节点的 row2/col2 取」），
        // 那是拟合直线接像素转物理量线段长的推荐用法。原先把「可见」当成「必填」，推荐用法挂红标、清空 nodeB 被提交闸拦
        QStringLiteral("PixelToPhysical/nodeA"),
        QStringLiteral("ImageMath/imageFromB"),                                           // 图像运算第二张图
        // 20260927 ZJH ④：条件源只在比较类写法下可见（「总是执行」时藏起来，先过 slotActive），可见就必读——空着运行期报配置错
        QStringLiteral("Condition/source"),
        // 20261021 ZJH Q16a 评审 B-I8：点集拟合的点来源、数据历史统计的值——空着每帧都是接线错误
        QStringLiteral("FitPoints/pointsFrom"), QStringLiteral("DataHistory/valueFrom")
    };
    return s_set.contains(strType + QLatin1Char('/') + strKey);  // 20261031 ZJH 在集合里就是必填
}

// 20260927 ZJH 规格里这个键的定义；没有返回空指针
const abi::ParamSpec* specOf(const QVector<abi::ParamSpec>& vecSpecs, const QString& strKey) {
    for (const abi::ParamSpec& spec : vecSpecs) {  // 20261031 ZJH 逐个规格
        if (spec.strKey == strKey) return &spec;   // 20261031 ZJH 键相同：就是它
    }
    return nullptr;  // 20261031 ZJH 规格里没有这个键
}

// 20260927 ZJH 这个槽此刻用不用：规格声明了依赖键时，依赖键的有效值要在 lstShowWhen 里（面板藏起来的槽运行期也不读）。
// ④ 起判据挪进 NodeRefs（refSlotActive），引擎的汇合检查与这里共用同一个——两处口径不许分叉
bool slotActive(const abi::ParamSpec& spec, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& params) {
    return refSlotActive(spec, vecSpecs, params);  // 20261031 ZJH 与引擎共用同一个判据
}

// 20260927 ZJH 像不像一个数：填成「12.5」「-0.5」「1.5e3」「12,5」（逗号小数）都算
bool looksLikeNumber(const QString& strItem) {
    bool bOk = false;  // 20261031 ZJH 能否按数字解析
    strItem.toDouble(&bOk);  // 20261031 ZJH 先按点作小数点试
    if (bOk) return true;    // 20261031 ZJH 解析得了：像数
    QString strComma = strItem;  // 20261031 ZJH 再试逗号小数
    strComma.replace(QLatin1Char(','), QLatin1Char('.'));  // 20261031 ZJH 逗号换成点
    strComma.toDouble(&bOk);     // 20261031 ZJH 再解析一次
    return bOk;                  // 20261031 ZJH 交回能否解析
}

// 20260927 ZJH 「名.字段」按最后一个点切（与 NodeRefs 同口径：点不能在最前）
// 20260927 ZJH ② 复查 C6：点后面还得有字段名。「卡尺.」切出来字段是空串，原先当成整节点引用跳过了字段检查，
// 运行期 hasScalar("卡尺.") / hasImage("图像源.") 必然查不到——这里就判它写法不对
bool shapedFieldRef(const QString& strItem) {
    const QString strTrim = strItem.trimmed();                      // 20261031 ZJH 去掉首尾空白
    const qsizetype nDot = strTrim.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点的位置
    return nDot > 0 && nDot < strTrim.size() - 1;                   // 20261031 ZJH 点不在最前且点后还有字段名
}

// 20260927 ZJH ② 复查 R2（K14）：分号列表里有没有「只含空白」的项。判定 useNodes 运行期是 split(';', SkipEmptyParts) 之后
// 再 trim（JudgeParams::fromSet）：「 」不是空串、不被跳过，trim 成空节点名留在列表里，每件「缺字段：.ok」。
// 列出引用的 refsIn / refItemsIn 把空项丢了，体检得自己按运行期的切法看一遍
bool nameListHasBlankItem(const QString& strValue) {
    for (const QString& s : strValue.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {  // 20261031 ZJH 按运行期的切法：去掉空串后逐项
        if (s.trimmed().isEmpty()) return true;  // 20261031 ZJH 去空白后空了：就是空白项
    }
    return false;  // 20261031 ZJH 没有空白项
}

// 20260927 ZJH ② 复查 R2（K2）：「ruleNValue」→ N（1..9）；不是这个形状返回 0
int judgeValueRuleOf(const QString& strField) {
    static const QRegularExpression s_reVal(QStringLiteral("^rule(\\d)Value$"));  // 20261031 ZJH 匹配规则值字段名的正则
    const QRegularExpressionMatch m = s_reVal.match(strField);                    // 20261031 ZJH 匹配字段名
    return m.hasMatch() ? m.captured(1).toInt() : 0;  // 20261031 ZJH 匹配上交回规则序号，否则 0
}

// 20260927 ZJH 判定规则键 rule{k}Left / rule{k}Right：返回 k（1..4），pbLeft 写哪一侧；不是规则键返回 0
int judgeRuleOf(const QString& strKey, bool* pbLeft) {
    static const QRegularExpression s_re(QStringLiteral("^rule(\\d)(Left|Right)$"));  // 20261031 ZJH 匹配规则左右键的正则
    const QRegularExpressionMatch m = s_re.match(strKey);  // 20261031 ZJH 匹配参数键
    if (!m.hasMatch()) return 0;  // 20261031 ZJH 不是规则键
    if (pbLeft) *pbLeft = m.captured(2) == QLatin1String("Left");                     // 20261031 ZJH 写回是不是左侧
    return m.captured(1).toInt();  // 20261031 ZJH 交回规则序号
}

// 20260927 ZJH 发送结果的内建占位符（SendResultParams 按精确名匹配）
bool isBuiltinPlaceholder(const QString& strItem) {
    // 20261031 ZJH 内建的四个占位符按精确名比
    return strItem == QLatin1String("station") || strItem == QLatin1String("seq") || strItem == QLatin1String("partNo") ||
           strItem == QLatin1String("result");
}

// 20260927 ZJH 体检上下文：拓扑序下标、祖先集缓存、输出字段查询
struct Checker {
    const Flow&         flow;  // 20261031 ZJH 要体检的流程
    const ToolRegistry& registry;                     // 20261031 ZJH 注册表：查规格与输出字段
    QHash<QString, int> mapOrder;                     // 节点 → 执行顺序下标（⑤b 起 = 逐个检测区收缩后的顺序，与引擎同一个）；成环时为空（不做顺序判断）
    InstanceRegions     regions;                      // 20260928 ZJH ⑤b：逐个检测区（与引擎同一个纯函数）
    QHash<QString, QSet<QString>> mapAncestors;       // 祖先集缓存
    QVector<RefIssue>   vecOut;                       // 20261031 ZJH 体检结果

    // 20261031 ZJH 构造：算执行顺序与逐个检测区，记下每个节点的顺序下标
    Checker(const Flow& f, const ToolRegistry& r) : flow(f), registry(r) {
        QString strErr;  // 20261031 ZJH 拓扑排序失败的原因（成环时有）
        const QStringList lstTopo = Flow::topoOrder(flow, &strErr);  // 20261031 ZJH 拓扑序，成环时为空
        // 20260928 ZJH ⑤b（内核评审 m1）：「谁先跑」按引擎的执行顺序判——逐个检测区收缩后区内连续，与拓扑序可能不同；成环时两者都空
        regions = computeInstanceRegions(flow, lstTopo, instanceTypeInfoFor(registry));
        const QStringList& lstOrder = regions.lstOrder;              // 20261031 ZJH 引擎的执行顺序
        // 20261031 ZJH 节点名到顺序下标
        for (int i = 0; i < lstOrder.size(); ++i) mapOrder.insert(lstOrder.at(i), i);
    }

    // 20260928 ZJH ⑤b R8：读者看目标输出字段的视图（区外读区内 → 多值·逐个 + oks），与拾取器同一个函数 readerFieldsOf
    const abi::FieldDesc* readerFieldOf(const QString& strReader, const FlowNode& target, const QString& strField, QVector<abi::FieldDesc>* pHold) {
        // 20261031 ZJH 按读者视图取目标的输出字段
        *pHold = readerFieldsOf(regions, strReader, target.strName, registry.outputFields(target.strType));
        for (const abi::FieldDesc& fd : *pHold) {  // 20261031 ZJH 逐个字段
            if (fd.strName == strField) return &fd;  // 20261031 ZJH 找到这个字段
        }
        return nullptr;  // 20261031 ZJH 没有这个字段
    }

    // 沿前驱广度优先找全部祖先（带环保护）
    const QSet<QString>& ancestorsOf(const QString& strNode) {
        auto it = mapAncestors.find(strNode);  // 20261031 ZJH 先查缓存
        if (it != mapAncestors.end()) return it.value();  // 20261031 ZJH 算过：直接交回
        QSet<QString> set;                     // 20261031 ZJH 祖先集
        QQueue<QString> queue;                 // 20261031 ZJH 广度优先的待访问队列
        queue.enqueue(strNode);                // 20261031 ZJH 从本节点出发
        while (!queue.isEmpty()) {             // 20261031 ZJH 队列空了就找完
            const QString strCur = queue.dequeue();  // 20261031 ZJH 取出一个节点
            for (const QString& strPred : flow.predecessors(strCur)) {  // 20261031 ZJH 它的每个前驱
                if (set.contains(strPred) || strPred == strNode) continue;  // 20261031 ZJH 访问过的或回到起点的跳过
                set.insert(strPred);                 // 20261031 ZJH 收进祖先集
                queue.enqueue(strPred);              // 20261031 ZJH 再往上找
            }
        }
        return mapAncestors.insert(strNode, set).value();  // 20261031 ZJH 存进缓存并交回
    }

    // 20261031 ZJH 取一个类型的输出字段描述，字段表留在 pHold 里让指针有效
    const abi::FieldDesc* fieldOf(const QString& strType, const QString& strField, QVector<abi::FieldDesc>* pHold) {
        *pHold = registry.outputFields(strType);  // 20261031 ZJH 这个类型声明的输出字段
        for (const abi::FieldDesc& fd : *pHold) {  // 20261031 ZJH 逐个字段
            if (fd.strName == strField) return &fd;  // 20261031 ZJH 找到这个字段
        }
        return nullptr;  // 20261031 ZJH 没有这个字段
    }

    // 这个节点这一轮有没有「节点.image」：启用的看自己声明没有；停用的看能不能从首前驱转发（FlowEngine::forwardImageOfSkipped 同一判据）
    bool imageAvailable(const QString& strNode, QSet<QString>& setSeen) {
        if (setSeen.contains(strNode)) return false;   // 环保护
        setSeen.insert(strNode);                       // 20261031 ZJH 记为已走过
        const FlowNode* pNode = flow.node(strNode);    // 20261031 ZJH 这个节点
        if (!pNode || !registry.has(pNode->strType)) return false;  // 20261031 ZJH 节点不在或类型没登记：没有图
        bool bDeclares = false;                        // 20261031 ZJH 它是否声明了图输出
        for (const abi::FieldDesc& fd : registry.outputFields(pNode->strType)) {  // 20261031 ZJH 逐个输出字段
            if (fd.strName == QLatin1String("image")) { bDeclares = true; break; }  // 20261031 ZJH 声明了图
        }
        if (!bDeclares) return false;  // 20261031 ZJH 不出图：没有
        if (pNode->bEnabled) return true;  // 20261031 ZJH 启用且出图：有
        const QStringList lstPreds = flow.predecessors(strNode);  // 20261031 ZJH 停用：看首前驱能否转发过来
        // 20261031 ZJH 有首前驱且首前驱有图
        return !lstPreds.isEmpty() && imageAvailable(lstPreds.first(), setSeen);
    }

    // 20261031 ZJH 记一条问题：持有者、键、种类、文案，可选目标、级别与出问题的项
    void add(const QString& strNode, const QString& strKey, RefIssueCode code, const QString& strText,
             const QString& strTarget = QString(), const QString& strField = QString(), RefIssueLevel level = RefIssueLevel::Error,
             const QString& strItem = QString()) {
        RefIssue issue;  // 20261031 ZJH 新的一条问题
        issue.strNode = strNode;  // 20261031 ZJH 持有者
        issue.strKey = strKey;    // 20261031 ZJH 参数键
        issue.level = level;      // 20261031 ZJH 级别
        issue.code = code;        // 20261031 ZJH 种类
        issue.strTargetNode = strTarget;  // 20261031 ZJH 引用的节点
        issue.strTargetField = strField;  // 20261031 ZJH 引用的字段
        issue.strText = strText;   // 20261031 ZJH 给人看的话
        issue.strItem = strItem;   // 20260927 ZJH ② 复查 R2（K3）：没有目标的写法问题带上出问题的那一项，身份才分得开
        vecOut.push_back(issue);   // 20261031 ZJH 收进结果
    }

    // 20260927 ZJH ② 复查 R2（K2）：判定节点 node 的规则 nRule 两侧有效值是不是都空。两侧都空时判定算子给 ruleNValue 写空列表，
    // 读它的规则每件都缺字段、判不合格——本节点自引用与别的判定读它，是同一种运行期失败，共用这一处
    bool judgeRuleEmpty(const FlowNode& node, int nRule) const {
        // 20261031 ZJH 一侧的有效值是否为空
        const auto fnSide = [&](const char* szSide) {
            // 20261031 ZJH 拼出规则这一侧的键，取有效值
            return effectiveRefValue(node.strType, node.params, QStringLiteral("rule%1%2").arg(nRule).arg(QLatin1String(szSide)), &registry)
                .trimmed()
                .isEmpty();
        };
        return fnSide("Left") && fnSide("Right");  // 20261031 ZJH 两侧都空才算
    }

    // 一个引用目标与持有者的先后关系：祖先 = 好；后代或无连线但排在后面 = 这一轮读不到；无连线排在前面 = 碰巧
    void checkOrder(const QString& strHolder, const QString& strKey, const NodeRefTarget& t) {
        if (ancestorsOf(strHolder).contains(t.strNode)) return;  // 20261031 ZJH 目标是祖先：顺序正确
        const bool bDescendant = ancestorsOf(t.strNode).contains(strHolder);  // 20261031 ZJH 目标是不是本节点的后代
        // 20261031 ZJH 两者都有执行顺序下标
        const bool bOrderKnown = mapOrder.contains(strHolder) && mapOrder.contains(t.strNode);
        // 20261031 ZJH 后代，或没有连线但排在后面：这一轮读不到
        if (bDescendant || (bOrderKnown && mapOrder.value(t.strNode) > mapOrder.value(strHolder))) {
            // 20261031 ZJH 报：目标在后面才跑
            add(strHolder, strKey, RefIssueCode::RunsLater,
                bDescendant ? QCoreApplication::translate("NodeRefCheck", "「%1」在本节点之后才跑（它在本节点下游），这一轮读不到它的值").arg(t.strNode)
                            : QCoreApplication::translate("NodeRefCheck", "「%1」与本节点没有连线，按名字排序它排在本节点之后，这一轮读不到它的值——请连一根线").arg(t.strNode),
                t.strNode, t.strField);
            return;  // 20261031 ZJH 报过了
        }
        // 20261031 ZJH 没有连线但碰巧排在前面：提醒连一根线
        add(strHolder, strKey, RefIssueCode::Unordered,
            QCoreApplication::translate("NodeRefCheck", "「%1」与本节点没有连线，只是按名字排序碰巧先跑，改名可能翻转——请连一根线").arg(t.strNode), t.strNode, t.strField,
            RefIssueLevel::Warning);
    }

    // 一个字段引用的种类检查
    // 20260928 ZJH ⑤a：需要按 RefNeed（与拾取器同一判据）；**多值接单值升为错误**——运行期不再取第一个（判定 / PLC 写判配置错、
    // 模板整条不发、读数算子 BadInput），编辑期就拦下，文案按持有者说实话
    void checkKind(const FlowNode& holder, const QString& strKey, RefNeed need, const NodeRefTarget& t, const abi::FieldDesc& fd,
                   const QString& strTargetType) {
        const QString& strHolder = holder.strName;  // 20261031 ZJH 持有者名
        const FieldKind kind = fieldKindOf(fd);     // 20261031 ZJH 目标字段的种类
        const QString strRef = t.strNode + QLatin1Char('.') + t.strField;  // 20261031 ZJH 「节点.字段」原文，报文里用
        const bool bImageLike = kind == FieldKind::Image || kind == FieldKind::Frame;  // 20261031 ZJH 图与坐标系都算图像类
        const bool bList = kind == FieldKind::List || fd.bMultiRow;                    // 20261031 ZJH 多值：列表或逐行字段
        // 结构列表：元素是检查项 / 叠加（Map）或位姿（嵌套列表），逐个转文字是空串
        const bool bStructList = bList && (fd.nElemType == QMetaType::QVariantMap || fd.nElemType == QMetaType::QVariantList || fd.nElemType == 0);
        switch (need) {  // 20261031 ZJH 按需要分
        case RefNeed::Image:  // 20261031 ZJH 要图
            // 20261031 ZJH 不是图：读不到输入图
            if (kind != FieldKind::Image) add(strHolder, strKey, RefIssueCode::KindMismatch, QCoreApplication::translate("NodeRefCheck", "「%1」不是图像，这里读不到输入图").arg(strRef), t.strNode, t.strField);
            return;           // 20261031 ZJH 查完
        case RefNeed::Numeric:  // 20261031 ZJH 要一个数
            if (bImageLike) {   // 20261031 ZJH 给了图像类
                // 20261031 ZJH 报：这里要数值
                add(strHolder, strKey, RefIssueCode::KindMismatch, QCoreApplication::translate("NodeRefCheck", "「%1」是图像 / 坐标系，这里要的是数值").arg(strRef), t.strNode, t.strField);
            } else if (bList) {  // 20261031 ZJH 给了多值
                // 20261031 ZJH 报：多值接单值（按持有者说怎么改）
                add(strHolder, strKey, RefIssueCode::KindList, multiValueText(holder.strType, strRef, t.strNode, strTargetType), t.strNode, t.strField);
            } else if (kind == FieldKind::Text) {  // 20261031 ZJH 给了文本：提醒
                // 20261031 ZJH 提醒：文本内容不是数字时不合格
                add(strHolder, strKey, RefIssueCode::KindText, QCoreApplication::translate("NodeRefCheck", "「%1」是文本，内容不是数字时这一项每件都不合格").arg(strRef), t.strNode,
                    t.strField, RefIssueLevel::Warning);
            }
            return;  // 20261031 ZJH 查完
        case RefNeed::NumericOrList:  // 20261031 ZJH 要一个数或数值列表
            if (bImageLike) {         // 20261031 ZJH 给了图像类
                // 20261031 ZJH 报：这里要数值
                add(strHolder, strKey, RefIssueCode::KindMismatch, QCoreApplication::translate("NodeRefCheck", "「%1」是图像 / 坐标系，这里要的是数值").arg(strRef), t.strNode, t.strField);
            } else if (bList && !isNumericList(fd)) {  // 20261031 ZJH 列表的元素不是数
                // 20261031 ZJH 报：列表元素不是数，多值取法比不了
                add(strHolder, strKey, RefIssueCode::KindMismatch,
                    QCoreApplication::translate("NodeRefCheck", "「%1」的每个值不是数（检查项 / 叠加 / 文字 / 位姿），多值取法只比数").arg(strRef), t.strNode, t.strField);
            } else if (kind == FieldKind::Text) {  // 20261031 ZJH 给了文本：提醒
                // 20261031 ZJH 提醒：文本内容不是数字时不合格
                add(strHolder, strKey, RefIssueCode::KindText, QCoreApplication::translate("NodeRefCheck", "「%1」是文本，内容不是数字时这一项每件都不合格").arg(strRef), t.strNode,
                    t.strField, RefIssueLevel::Warning);
            }
            return;  // 20261031 ZJH 查完
        case RefNeed::Scalar:  // 20261031 ZJH 发送模板：要一个数或文字
            if (bImageLike) {  // 20261031 ZJH 给了图像类
                // 20261031 ZJH 报：图像发不出去
                add(strHolder, strKey, RefIssueCode::KindMismatch, QCoreApplication::translate("NodeRefCheck", "模板里的「{%1}」是图像 / 坐标系，发不出去").arg(strRef), t.strNode, t.strField);
            } else if (bList) {  // 20261031 ZJH 给了多值
                // 20261031 ZJH 报：模板里只能放单值字段
                add(strHolder, strKey, RefIssueCode::KindList,
                    QCoreApplication::translate("NodeRefCheck", "模板里的「{%1}」一轮有多个值，模板里只能放一个值的字段——改填单值字段（只是排第 1 的）；逐个发出暂不支持").arg(strRef),
                    t.strNode, t.strField);
            }
            return;  // 20261031 ZJH 查完
        case RefNeed::ScalarOrIndexed:  // 20261031 ZJH 条件源 / 计算规则
            // 20260928 ZJH ⑤a：条件有「第几个值」，数值 / 文字列表可以；结构列表取出来是空串、静默不放行——错误。
            // 原先这里借用模板的文案（「模板里的…发不出去」），条件源接到图时说错了地方，一并改正
            if (bImageLike) {
                // 20260929 ZJH P5c：计算规则也走这一档——报文按持有者说
                add(strHolder, strKey, RefIssueCode::KindMismatch,
                    QCoreApplication::translate("NodeRefCheck", "「%1」是图像 / 坐标系，%2判不了").arg(strRef, holder.strType == QLatin1String("Calc") ? QCoreApplication::translate("NodeRefCheck", "计算规则") : QCoreApplication::translate("NodeRefCheck", "条件")),
                    t.strNode, t.strField);
            } else if (bStructList) {  // 20261031 ZJH 结构列表：取出来是空的
                // 20261031 ZJH 报：结构列表用不了
                add(strHolder, strKey, RefIssueCode::KindMismatch,
                    holder.strType == QLatin1String("Calc")
                        ? QCoreApplication::translate("NodeRefCheck", "「%1」的每个值是检查项 / 叠加 / 位姿这类结构，计算规则用不了（要数、文字或真假）").arg(strRef)
                        : QCoreApplication::translate("NodeRefCheck", "「%1」的每个值是检查项 / 叠加 / 位姿这类结构，条件比不了（取出来是空的，这一支永远不走）").arg(strRef),
                    t.strNode, t.strField);
            }
            return;  // 20261031 ZJH 查完
        case RefNeed::Ok:  // 20261031 ZJH 判定点名的节点：不按字段查
        case RefNeed::Node:  // 20261031 ZJH 整节点引用：不按字段查
            return;          // 20261031 ZJH 查完
        }
    }

    // 20260928 ZJH ⑤a：字段名参数（kFieldParams）。按有效值拼成「节点.字段」，与引用同一套查法；运行期文字一律当接线错误，
    // 所以接文字是**错误**（不是 KindText 提醒）。节点槽空着 / 不在流程里 / 停用 / 类型未登记时跳过——那几种在节点槽上已经报过
    void checkFieldParams(const FlowNode& node, const QVector<abi::ParamSpec>& vecSpecs) {
        for (const FieldParam& fp : kFieldParams) {  // 20261031 ZJH 逐条字段名参数登记
            if (node.strType != QLatin1String(fp.szType)) continue;               // 20261031 ZJH 不是这个类型的
            const QString strKey = QLatin1String(fp.szKey);                       // 20261031 ZJH 字段名参数的键
            const abi::ParamSpec* pSpec = specOf(vecSpecs, strKey);               // 20261031 ZJH 它的规格
            if (!pSpec || !slotActive(*pSpec, vecSpecs, node.params)) continue;   // 这个模式下面板藏着、运行期也不读
            // 20261031 ZJH 它读的节点（另一个节点槽的有效值）
            const QString strNodeName = effectiveRefValue(node.strType, node.params, QLatin1String(fp.szNodeKey), &registry).trimmed();
            // 20261031 ZJH 那个节点，没填为空
            const FlowNode* pTarget = strNodeName.isEmpty() ? nullptr : flow.node(strNodeName);
            // 20261031 ZJH 节点不在、停用或类型没登记：节点槽那边已报过
            if (!pTarget || !pTarget->bEnabled || !registry.has(pTarget->strType)) continue;
            // 20261031 ZJH 字段名的有效值
            const QString strField = effectiveRefValue(node.strType, node.params, strKey, &registry);
            const QString strLabel = pSpec->strLabel.isEmpty() ? strKey : abi::toolText(pSpec->strLabel);   // 20260930 ZJH P6h：参数名按界面语言
            if (strField.trimmed().isEmpty()) {  // 20261031 ZJH 字段名空着
                // 20261031 ZJH 报：必须填
                add(node.strName, strKey, RefIssueCode::RequiredEmpty, QCoreApplication::translate("NodeRefCheck", "「%1」必须填").arg(strLabel), strNodeName);
                continue;
            }
            QVector<abi::FieldDesc> vecHold;  // 20261031 ZJH 留住字段表
            const abi::FieldDesc* pFd = readerFieldOf(node.strName, *pTarget, strField, &vecHold);   // 20260928 ZJH ⑤b：按读者看（R8）
            if (!pFd) {                       // 20261031 ZJH 没有这个字段
                // 20261031 ZJH 报：没有这个输出字段
                add(node.strName, strKey, RefIssueCode::FieldMissing,
                    QCoreApplication::translate("NodeRefCheck", "「%1」（%2）没有输出字段「%3」").arg(strNodeName, pTarget->strType, strField), strNodeName, strField);
                continue;
            }
            const FieldKind kind = fieldKindOf(*pFd);  // 20261031 ZJH 字段种类
            const QString strRef = strNodeName + QLatin1Char('.') + strField;  // 20261031 ZJH 拼成「节点.字段」报文里用
            if (kind == FieldKind::Image || kind == FieldKind::Frame) {        // 20261031 ZJH 图像类
                // 20261031 ZJH 报：这里要数值
                add(node.strName, strKey, RefIssueCode::KindMismatch, QCoreApplication::translate("NodeRefCheck", "「%1」是图像 / 坐标系，这里要的是数值").arg(strRef), strNodeName, strField);
            } else if (kind == FieldKind::List || pFd->bMultiRow) {            // 20261031 ZJH 多值
                // 20261031 ZJH 报：多值接单值（按持有者说怎么改）
                add(node.strName, strKey, RefIssueCode::KindList, multiValueText(node.strType, strRef, strNodeName, pTarget->strType), strNodeName, strField);
            } else if (kind != FieldKind::Numeric) {  // 20261031 ZJH 文字等非数值：运行期当接线错误
                // 20261031 ZJH 报：这里要一个数
                add(node.strName, strKey, RefIssueCode::KindMismatch,
                    QCoreApplication::translate("NodeRefCheck", "「%1」是文字，这里要一个数（运行时文字一律当接线错误）").arg(strRef), strNodeName, strField);
            }
        }
    }

    // 20261031 ZJH 查一个节点持有的全部引用；节点停用时它的问题全降成提示
    void checkNode(const FlowNode& node) {
        const qsizetype nFirst = vecOut.size();   // 本节点的问题从这里开始（持有者停用时统一降级）
        // 20261011 ZJH Q2d：触发工位没填目标——提醒（不是错误：刚插进来的就是空的，错误会被提交闸拦住、插都插不进去）
        if (node.strType == QLatin1String("TriggerStation") && node.params.value(QStringLiteral("target")).toString().trimmed().isEmpty()) {   // i18n: skip（类型名）
            // 20261031 ZJH 提醒：没填目标工位
            add(node.strName, QStringLiteral("target"), RefIssueCode::TriggerTargetEmpty,
                QCoreApplication::translate("NodeRefCheck", "没填目标工位：跑到这里报配置错——在「目标工位」里选一个软触发工位"), QString(), QString(), RefIssueLevel::Warning);
        }
        // 20261031 ZJH 本节点的参数规格
        const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(node.strType);
        for (const NodeRefSlot& slot : refSlotsFor(node.strType)) {     // 20261031 ZJH 逐个引用槽
            const abi::ParamSpec* pSpec = specOf(vecSpecs, slot.strKey);  // 20261031 ZJH 这个槽的规格
            if (!pSpec) continue;                                       // 这个算子没有这个键（不吃图的算子没有 imageFrom）
            if (!slotActive(*pSpec, vecSpecs, node.params)) continue;   // 面板藏起来的槽运行期也不读
            checkSlot(node, slot, *pSpec);  // 20261031 ZJH 查这个槽
        }
        checkFieldParams(node, vecSpecs);   // 20260928 ZJH ⑤a：取值字段 / 角度字段
        if (!node.bEnabled) {               // 20261031 ZJH 持有者停用
            // 20260927 ZJH 持有者停用：它这一轮不跑，引用读不读得到都不影响结果——全降为提示，不进任何闸
            for (qsizetype i = nFirst; i < vecOut.size(); ++i) {   // 20260929 ZJH 只降级本节点新增的那几条
                vecOut[i].level = RefIssueLevel::Warning;          // 20261031 ZJH 降为提示
                vecOut[i].strText += QCoreApplication::translate("NodeRefCheck", "（本节点已停用，不影响这一轮）");  // 20261031 ZJH 文案里说明本节点已停用
            }
        }
    }

    // 20261031 ZJH 查一个引用槽：先查空与写法，再逐个目标查存在、顺序、停用、字段与种类
    void checkSlot(const FlowNode& node, const NodeRefSlot& slot, const abi::ParamSpec& spec) {
        const QString& strKey = slot.strKey;  // 20261031 ZJH 参数键
        // 20261031 ZJH 槽的有效值
        const QString strValue = effectiveRefValue(node.strType, node.params, strKey, &registry);
        const RefNeed need = refNeedOf(node.strType, strKey, node.params, &registry);   // 20260928 ZJH ⑤a：与拾取器同一判据
        bool bLeft = false;                   // 20261031 ZJH 是不是规则左侧
        // 20261031 ZJH 判定规则的序号，不是判定或不是规则键为 0
        const int nRule = node.strType == QLatin1String("Judge") ? judgeRuleOf(strKey, &bLeft) : 0;
        // 单张输入图（不是多键）：运行期整个值原样当一个键用，不拆逗号、不 trim
        const bool bSingleImage = (strKey == QLatin1String("imageFrom") || strKey == QLatin1String("imageFromB")) && !spec.bMultiKey;

        if (strValue.trimmed().isEmpty()) {  // 20261031 ZJH 值空着或只有空白
            // 20260927 ZJH ② 复查 R2（K13）：单张输入图显式写成空串 / 只有空白——算子原样取值（ParamSet 只在缺键时补缺省），
            // 每帧「没有输入图」。去模糊的空串 effectiveRefValue 已按算子回退成「图像源.image」，走不到这里
            if (strKey == QLatin1String("imageFrom") && bSingleImage) {
                // 20261031 ZJH 输入图空着：每帧没有输入图
                add(node.strName, strKey, RefIssueCode::RequiredEmpty,
                    strValue.isEmpty() ? QCoreApplication::translate("NodeRefCheck", "「%1」空着，运行时每帧都没有输入图——请连线，或在下拉里选").arg(spec.strLabel.isEmpty() ? strKey : abi::toolText(spec.strLabel))
                                       : QCoreApplication::translate("NodeRefCheck", "「%1」只有空白，运行时对不上任何图——请连线，或在下拉里选").arg(spec.strLabel.isEmpty() ? strKey : abi::toolText(spec.strLabel)));
                return;  // 20261031 ZJH 报过了，不再往下查
            }
            // 20260927 ZJH ② 复查 R2（K14）：参与节点只有空白（「 」）——运行期按分号拆、跳过空串后再 trim，留下一个空节点名，每件 NG
            if (slot.format == NodeRefFormat::NameList && nameListHasBlankItem(strValue)) {
                // 20261031 ZJH 参与节点只有空白：运行时多出一个空节点名
                add(node.strName, strKey, RefIssueCode::Whitespace, QCoreApplication::translate("NodeRefCheck", "只填了空白，运行时会当成一个空节点名、每件都不合格——清空它（= 全部上游），或填节点名"));
                return;  // 20261031 ZJH 报过了
            }
            // 判定规则只填一侧：挂在**空着的这一侧**（先填左、再填右的正常录入不会在填第一半时被拦）
            // 20260928 ZJH ⑤a（Ruling ⑤-d）：右字段可空——空 = 拿左字段直接比上下限，只剩「只填了右侧」一种（左字段空着每件判不合格）
            if (nRule > 0) {
                const QString strOther = QStringLiteral("rule%1Right").arg(nRule);  // 20261031 ZJH 同一条规则的右侧键
                // 20261031 ZJH 这一侧是左侧且右侧填了：只填了右侧
                if (bLeft && !effectiveRefValue(node.strType, node.params, strOther, &registry).trimmed().isEmpty()) {
                    // 20261031 ZJH 报：左侧空着每件判不合格
                    add(node.strName, strKey, RefIssueCode::OneSided,
                        QCoreApplication::translate("NodeRefCheck", "规则 %1 只填了右侧，左侧空着每件都判不合格——左侧填「节点.字段」（右侧可空：空 = 拿左字段直接比上下限）").arg(nRule));
                }
            } else if (isRequired(node.strType, strKey)) {  // 20261031 ZJH 其余空着的槽：必填的才报
                // 20261031 ZJH 报：必须填
                add(node.strName, strKey, RefIssueCode::RequiredEmpty, QCoreApplication::translate("NodeRefCheck", "「%1」必须填").arg(spec.strLabel.isEmpty() ? strKey : abi::toolText(spec.strLabel)));
            }
            return;  // 20261031 ZJH 空着就没有目标可查
        }
        // 运行期不 trim 的槽（单键输入图、第二张图、整节点名）：首尾空白会让它对不上
        const bool bRawAtRuntime = (strKey == QLatin1String("imageFrom") && !spec.bMultiKey) || strKey == QLatin1String("imageFromB") ||
                                   slot.format == NodeRefFormat::BareName;
        if (bRawAtRuntime && strValue != strValue.trimmed()) {  // 20261031 ZJH 首尾有空白：运行时对不上
            // 20261031 ZJH 报：删掉空白
            add(node.strName, strKey, RefIssueCode::Whitespace, QCoreApplication::translate("NodeRefCheck", "「%1」首尾有空白，运行时对不上——删掉空白").arg(strValue));
            return;  // 20261031 ZJH 报过了
        }
        // 写法检查（按格式）
        switch (slot.format) {
        case NodeRefFormat::FieldRef: {  // 20261031 ZJH 单个「名.字段」
            const QString strItem = strValue.trimmed();  // 20261031 ZJH 去首尾空白
            if (looksLikeNumber(strItem)) {              // 20261031 ZJH 填成了数字
                // 20261031 ZJH 报：规则两侧都要填字段，常数填上下限
                add(node.strName, strKey, RefIssueCode::NumberLiteral,
                    QCoreApplication::translate("NodeRefCheck", "填的是数字「%1」：规则两侧都要填「节点.字段」，常数请填在上下限里").arg(strItem));
                return;  // 20261031 ZJH 报过了
            }
            if (!shapedFieldRef(strItem)) {  // 20261031 ZJH 不是「名.字段」形状
                // 20261031 ZJH 报：写法不对
                add(node.strName, strKey, RefIssueCode::BadShape, QCoreApplication::translate("NodeRefCheck", "「%1」不是「节点.字段」的写法").arg(strItem));
                return;                      // 20261031 ZJH 报过了
            }
            break;
        }
        case NodeRefFormat::FieldRefList:  // 20261031 ZJH 逗号分隔的输入图
            // 20260927 ZJH ② 复查 R2（K15）：单张输入图运行期把整个值当**一个**键（不拆逗号）。按列表逐项查会让
            // 「图像源.image,预处理.image」两项都合法而放行，运行期每帧「没有输入图」
            if (bSingleImage && strValue.contains(QLatin1Char(','))) {
                // 20261031 ZJH 报：单张输入图里有逗号
                add(node.strName, strKey, RefIssueCode::BadShape,
                    QCoreApplication::translate("NodeRefCheck", "「%1」里有逗号：这里只能填一张图「节点.image」（多张图只有景深融合 / 光度立体收）").arg(strValue.trimmed()), QString(),
                    QString(), RefIssueLevel::Error, strValue.trimmed());
                return;  // 20261031 ZJH 报过了
            }
            for (const QString& strItem : refItemsIn(slot.format, strValue)) {  // 20261031 ZJH 逐项查写法
                // 20260927 ZJH ② 复查 R2（K3）：带上出问题的那一项，同键第二个坏项才算新引入
                if (!shapedFieldRef(strItem))
                    add(node.strName, strKey, RefIssueCode::BadShape, QCoreApplication::translate("NodeRefCheck", "「%1」不是「节点.字段」的写法").arg(strItem), QString(), QString(),
                        RefIssueLevel::Error, strItem);
            }
            break;
        case NodeRefFormat::JsonRowsKey:  // 20261031 ZJH PLC 写分配表
            if (!checkRows(node.strName, strKey, strValue)) return;   // 表本身坏了：报过了，不再往下查
            break;
        case NodeRefFormat::JsonRowsExpr:  // 20261031 ZJH 计算节点规则表
            if (!checkExprRows(node, strKey, strValue)) return;   // 20260929 ZJH P5c：整段不是 JSON 数组：报过了，不再往下查
            break;
        case NodeRefFormat::Template: {    // 20261031 ZJH 发送结果模板
            // 20261031 ZJH 缺字段策略：不是「留空」就整条发不出去（按错误报）
            const bool bFail = node.params.value(QStringLiteral("onMissing"), QStringLiteral("fail")).toString() != QLatin1String("empty");
            for (const QString& strItem : refItemsIn(slot.format, strValue)) {  // 20261031 ZJH 逐个占位符
                if (isBuiltinPlaceholder(strItem) || shapedFieldRef(strItem)) continue;  // 20261031 ZJH 内建占位符或「名.字段」：合法
                // 20260927 ZJH ② 复查 C7：空占位符「{}」「{ }」运行期也匹配（SendResultParams 的正则是 [^{}]*），查不到字段，
                // 缺字段策略为 fail 时整条发不出去
                add(node.strName, strKey, RefIssueCode::TemplatePlaceholder,
                    strItem.isEmpty() ? QCoreApplication::translate("NodeRefCheck", "模板里有空的占位符「{}」，运行时查不到任何字段——删掉它，或填「节点.字段」")
                                      : QCoreApplication::translate("NodeRefCheck", "模板里的「{%1}」既不是内建占位符（station / seq / partNo / result），也不是「节点.字段」").arg(strItem),
                    QString(), QString(), bFail ? RefIssueLevel::Error : RefIssueLevel::Warning, strItem);   // 20260927 ZJH ② 复查 R2（K3）
            }
            break;
        }
        case NodeRefFormat::BareName:  // 20261031 ZJH 整节点名：运行期不拆，写法无可查
            break;
        case NodeRefFormat::NameList:  // 20261031 ZJH 分号分隔的节点名
            // 20260927 ZJH ② 复查 R2（K14）：「卡尺; 」这种末尾带空白项的，运行期多出一个空节点名（见 nameListHasBlankItem）
            if (nameListHasBlankItem(strValue)) {
                // 20261031 ZJH 报：有只含空白的项
                add(node.strName, strKey, RefIssueCode::Whitespace,
                    QCoreApplication::translate("NodeRefCheck", "「%1」里有只含空白的项（分号之间只有空格），运行时会当成一个空节点名、每件都不合格——删掉多余的分号和空格").arg(strValue));
            }
            break;
        }
        // 逐个目标
        const QVector<NodeRefTarget> vecTargets = refsIn(slot.format, strValue);
        // 20261031 ZJH 值是不是还是规格缺省（占位值）
        const bool bIsDefault = strValue.trimmed() == spec.varDefault.toString().trimmed();
        bool bPlaceholderReported = false;  // 20261031 ZJH 同一槽的占位值只报一条
        for (const NodeRefTarget& t : vecTargets) {  // 20261031 ZJH 逐个引用目标
            // 20260927 ZJH ② 复查 R2（K6）：字段类格式里「名.」这种没字段名的项上面已报写法不对；splitFieldRef 仍把它切成
            // 「整节点」目标，再往下会多报与写法无关的停用 / 顺序问题，把人引错地方——跳过
            if (t.strField.isEmpty() && slot.format != NodeRefFormat::BareName && slot.format != NodeRefFormat::NameList) continue;
            if (t.strNode == node.strName) {  // 20261031 ZJH 读的是本节点自己
                // 判定引用本节点**前面**规则的 ruleNValue：运行期按 1→4 顺序算、立刻写表，读得到
                bool bEarlierRule = false;
                if (nRule > 0) {              // 20261031 ZJH 是判定规则
                    const int nRef = judgeValueRuleOf(t.strField);  // 20261031 ZJH 读的是本判定第几条规则的值
                    bEarlierRule = nRef > 0 && nRef < nRule;        // 20261031 ZJH 读前面规则的值是允许的
                    // 20260927 ZJH ② 复查 C5：前面那条规则两侧都空着时，判定算子给它的 ruleNValue 写的是空列表，
                    // 引用它的这一条每件都缺字段、判不合格——读得到的前提是那条规则真的在算
                    if (bEarlierRule) {
                        if (judgeRuleEmpty(node, nRef)) {  // 20261031 ZJH 前面那条规则两侧都空着
                            // 20261031 ZJH 报：那条规则的值每件都是空的
                            add(node.strName, strKey, RefIssueCode::EmptyRuleRef,
                                QCoreApplication::translate("NodeRefCheck", "规则 %1 两侧都空着，它的值每件都是空的，这条规则每件都判不合格").arg(nRef), t.strNode, t.strField);
                        }
                    }
                }
                // 20261031 ZJH 不是读前面的规则：报自引用
                if (!bEarlierRule) add(node.strName, strKey, RefIssueCode::SelfRef, QCoreApplication::translate("NodeRefCheck", "读的是本节点自己，这一轮还没算出这个值"), t.strNode, t.strField);
                continue;
            }
            // 20261031 ZJH 目标节点
            const FlowNode* pTarget = flow.node(t.strNode);
            if (!pTarget) {  // 20261031 ZJH 目标不在流程里
                if (bIsDefault) {  // 20261031 ZJH 还是缺省占位值
                    // 还是规格缺省的占位值：同一槽合并成一条，说清楚该怎么改（光度立体的缺省是四个「光N」，别让人以为要去建四个节点）
                    if (!bPlaceholderReported) {
                        // 20261031 ZJH 报：占位值指的节点不在
                        add(node.strName, strKey, RefIssueCode::DefaultPlaceholder,
                            QCoreApplication::translate("NodeRefCheck", "还是缺省的占位值「%1」，流程里没有这个节点——请连线，或在下拉 / 选择器里选").arg(strValue.trimmed()), t.strNode);
                        bPlaceholderReported = true;  // 20261031 ZJH 同槽只报这一次
                    }
                } else {  // 20261031 ZJH 用户填的名字
                    // 20261031 ZJH 报：节点不在流程里
                    add(node.strName, strKey, RefIssueCode::NodeMissing, QCoreApplication::translate("NodeRefCheck", "「%1」不在流程里").arg(t.strNode), t.strNode, t.strField);
                }
                continue;
            }
            checkOrder(node.strName, strKey, t);  // 20261031 ZJH 查执行顺序（跑在后面 / 没连线）
            if (!registry.has(pTarget->strType)) {  // 20261031 ZJH 目标类型没登记
                // 20261031 ZJH 报：类型未登记，核不了输出
                add(node.strName, strKey, RefIssueCode::TypeUnregistered,
                    QCoreApplication::translate("NodeRefCheck", "「%1」的类型 %2 未登记（插件未加载？），没法核对它的输出").arg(t.strNode, pTarget->strType), t.strNode);
                continue;
            }
            if (!pTarget->bEnabled) {  // 20261031 ZJH 目标已停用
                if (need == RefNeed::Image) {  // 20261031 ZJH 要的是图
                    // 停用的出图节点会把首前驱的图转发成自己的 image——转得下来就不算错
                    QSet<QString> setSeen;
                    if (t.strField == QLatin1String("image") && imageAvailable(t.strNode, setSeen)) continue;  // 20261031 ZJH 图能经首前驱转发下来：不算错
                    // 20261031 ZJH 报：图转发不下来
                    add(node.strName, strKey, RefIssueCode::TargetDisabled, QCoreApplication::translate("NodeRefCheck", "「%1」已停用，它的图转发不下来").arg(t.strNode), t.strNode, t.strField);
                } else {  // 20261031 ZJH 要的是值
                    // 20261031 ZJH 报：这一轮没有它的值
                    add(node.strName, strKey, RefIssueCode::TargetDisabled, QCoreApplication::translate("NodeRefCheck", "「%1」已停用，这一轮没有它的值").arg(t.strNode), t.strNode, t.strField);
                }
                continue;
            }
            if (need == RefNeed::Ok) {  // 20261031 ZJH 判定点名的节点
                QVector<abi::FieldDesc> vecHold;  // 20261031 ZJH 留住字段表
                // 20261031 ZJH 不出「通过」字段：报
                if (!fieldOf(pTarget->strType, QStringLiteral("ok"), &vecHold))
                    add(node.strName, strKey, RefIssueCode::NoOk, QCoreApplication::translate("NodeRefCheck", "「%1」不出「通过」，判定点不了它").arg(t.strNode), t.strNode);
                continue;
            }
            // 20261021 ZJH Q16a 评审 A-A14 / B-I8：点集拟合按整节点读上游的 rows / cols 两列（数值列表）——上游不出这两列就是接错了
            //   （卡尺、找圆只出单值），原先恒判通过、要到运行期每帧报输入错；编辑期就报
            if (node.strType == QLatin1String("FitPoints") && strKey == QLatin1String("pointsFrom") && t.strField.isEmpty()) {
                QVector<abi::FieldDesc> vecHoldRows, vecHoldCols;   // 20261021 ZJH 两份各自的承载（readerFieldOf 可能指进去）
                // 20261031 ZJH 上游的 rows 字段（按读者看）
                const abi::FieldDesc* pRows = readerFieldOf(node.strName, *pTarget, QStringLiteral("rows"), &vecHoldRows);
                // 20261031 ZJH 上游的 cols 字段
                const abi::FieldDesc* pCols = readerFieldOf(node.strName, *pTarget, QStringLiteral("cols"), &vecHoldCols);
                // 20261031 ZJH 缺一列或不是数值列表：接错了
                if (!pRows || !pCols || !isNumericList(*pRows) || !isNumericList(*pCols)) {
                    // 20261031 ZJH 报：上游不出点列表
                    add(node.strName, strKey, RefIssueCode::FieldMissing,
                        QCoreApplication::translate("NodeRefCheck", "「%1」（%2）不出点列表（rows / cols 两个数值列表），点集拟合读不了——接斑点、匹配、卡尺阵列这类逐个出点的工具")
                            .arg(t.strNode, pTarget->strType),
                        t.strNode);
                }
                continue;
            }
            if (t.strField.isEmpty()) continue;   // 整节点引用（nodeA/nodeB）：读哪些字段写死在算子里
            QVector<abi::FieldDesc> vecHold;      // 20261031 ZJH 留住字段表，让下面的指针有效
            const abi::FieldDesc* pFd = readerFieldOf(node.strName, *pTarget, t.strField, &vecHold);   // 20260928 ZJH ⑤b：按读者看（R8）
            if (!pFd) {  // 20261031 ZJH 目标没有这个输出字段
                // 20261031 ZJH 报：没有这个字段
                add(node.strName, strKey, RefIssueCode::FieldMissing,
                    QCoreApplication::translate("NodeRefCheck", "「%1」（%2）没有输出字段「%3」").arg(t.strNode, pTarget->strType, t.strField), t.strNode, t.strField);
                continue;
            }
            // 20260927 ZJH ② 复查 R2（K2）：读**别的**判定的 ruleNValue，而那条规则两侧都空——字段是静态声明的、种类也对，
            // 可运行期写的是空列表，这边每件「缺字段」不合格（与读本节点前面规则同一种失败，见上面自引用分支）
            if (pTarget->strType == QLatin1String("Judge")) {
                const int nRef = judgeValueRuleOf(t.strField);  // 20261031 ZJH 读的是它第几条规则的值
                if (nRef > 0 && judgeRuleEmpty(*pTarget, nRef)) {  // 20261031 ZJH 那条规则两侧都空着
                    // 20261031 ZJH 报：那条规则的值每件都是空的
                    add(node.strName, strKey, RefIssueCode::EmptyRuleRef,
                        QCoreApplication::translate("NodeRefCheck", "「%1」的规则 %2 两侧都空着，它的值每件都是空的，读它的这一项每件都判不合格").arg(t.strNode).arg(nRef), t.strNode,
                        t.strField);
                    continue;
                }
            }
            checkKind(node, strKey, need, t, *pFd, pTarget->strType);  // 20261031 ZJH 查字段种类接不接得上
        }
    }

    // 20260929 ZJH P5c：计算节点规则本身的写法（与 CalcParams::parseRules 同口径：JSON 数组、每条要名字与表达式、表达式要编译得过，语法错带行列），
    // 外加「标量处接多值字段」——运行期那条会报「有 N 个值」；汇总函数的参数与下标的被取者不算（引擎标的 bListOk）。整段不是 JSON 数组返回 false
    // 20260929 ZJH P5e-1（裁定 P5-r）：写法改由公共目录那一份解析判（calc::parseRules，与计算节点应用参数同一份）——名字重复、级别拼错、
    // 上下限不是数 / 下限大于上限也在这里报；每处毛病一条 BadRule。引用的种类照查：表达式编译得过就查（别处写错不耽误——改好了就会读这些引用）
    bool checkExprRows(const FlowNode& node, const QString& strKey, const QString& strValue) {
        QVector<calc::CalcRule> vecRules;                        // 20261031 ZJH 拆出的各条规则
        QString strErr;  // 20261031 ZJH 整段拆不成时的原因
        if (!calc::parseRules(strValue, &vecRules, &strErr)) {   // 整段不是 JSON 数组：拆不成条
            add(node.strName, strKey, RefIssueCode::BadRule, QCoreApplication::translate("NodeRefCheck", "计算%1").arg(strErr));   // 「计算规则不是合法的 JSON：…」
            return false;  // 20261031 ZJH 整段坏了，不再往下查
        }
        for (int i = 0; i < vecRules.size(); ++i) {  // 20261031 ZJH 逐条规则
            const calc::CalcRule& rule = vecRules[i];  // 20261031 ZJH 这一条
            // 20261031 ZJH 说明里怎么称呼这一条：有名字带名字
            const QString strWhere = rule.strName.isEmpty() ? QCoreApplication::translate("NodeRefCheck", "第 %1 条规则").arg(i + 1) : QCoreApplication::translate("NodeRefCheck", "第 %1 条规则「%2」").arg(i + 1).arg(rule.strName);
            // 身份带那一条的表达式原文，没有表达式时带名字（不用行号：上面插一条不该让原有的坏项变成「新引入」，同分配表的做法）
            const QString strIdent = rule.strExpr.trimmed().isEmpty() ? rule.strName : rule.strExpr;
            for (const calc::RuleIssue& is : rule.vecIssues) {  // 20261031 ZJH 这一条的每处毛病
                // 20261031 ZJH 报：规则写法有毛病
                add(node.strName, strKey, RefIssueCode::BadRule, strWhere + is.strText, QString(), QString(), RefIssueLevel::Error, strIdent);
            }
            if (rule.strExpr.trimmed().isEmpty()) continue;   // 没有表达式：没有引用可查
            expr::Error e;  // 20261031 ZJH 编译错误信息
            const expr::ProgramPtr pProg = rule.pProg ? rule.pProg : expr::compile(rule.strExpr, &e);   // 别处写错时解析没编译它，这里另编
            if (!pProg) continue;                              // 语法错：上面已报
            for (const expr::Reference& r : pProg->references()) {                  // 20261031 ZJH 表达式里的每处引用
                if (r.bListOk) continue;                                            // 汇总函数的参数、下标的被取者：多值也行
                const FlowNode* pTarget = flow.node(r.strNode);                    // 20261031 ZJH 引用的节点
                if (!pTarget || !registry.has(pTarget->strType)) continue;         // 节点不在 / 类型没登记：逐个目标那里另报
                QVector<abi::FieldDesc> vecHold;  // 20261031 ZJH 留住字段表
                // 20261031 ZJH 引用的字段（按读者看）
                const abi::FieldDesc* pFd = readerFieldOf(node.strName, *pTarget, r.strField, &vecHold);
                if (!pFd) continue;                                                  // 没这个字段：逐个目标那里另报
                if (!(fieldKindOf(*pFd) == FieldKind::List || pFd->bMultiRow)) continue;   // 单值字段：正好
                // 20261031 ZJH 报：标量处接了多值字段
                add(node.strName, strKey, RefIssueCode::KindList,
                    QCoreApplication::translate("NodeRefCheck", "%1里的 {%2} 是多值字段（这一件可能不止一个值），用在只收一个值的地方：用 [k] 取第几个，或 min / max / sum / avg / count 汇总")
                        .arg(strWhere, r.strKey),
                    r.strNode, r.strField);
            }
        }
        return true;  // 20261031 ZJH 整段是 JSON 数组
    }

    // PLC 写分配表本身的写法（与 PlcWriteParams 的 parseRows 同口径）；坏了返回 false
    // 20261029 ZJH 全仓审核相邻问题：原来只核 key，「同口径」名不副实——format / wordOrder / scale 写错编辑期查不出；现在三栏一起核
    bool checkRows(const QString& strHolder, const QString& strKey, const QString& strValue) {
        QJsonParseError err;  // 20261031 ZJH 解析错误信息
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析整张表
        if (err.error != QJsonParseError::NoError) {  // 20261031 ZJH 不是合法 JSON
            // 20261031 ZJH 报：分配表不是合法 JSON
            add(strHolder, strKey, RefIssueCode::BadRows, QCoreApplication::translate("NodeRefCheck", "PLC 分配表不是合法的 JSON：%1").arg(err.errorString()));
            return false;  // 20261031 ZJH 表坏了
        }
        if (!doc.isArray()) {  // 20261031 ZJH 不是数组
            // 20261031 ZJH 报：要一个数组
            add(strHolder, strKey, RefIssueCode::BadRows, QCoreApplication::translate("NodeRefCheck", "PLC 分配表要是一个数组（[ … ]）"));
            return false;      // 20261031 ZJH 表坏了
        }
        const QJsonArray arr = doc.array();  // 20261031 ZJH 各行
        bool bOk = true;                     // 20261031 ZJH 整张表能不能用
        for (int i = 0; i < arr.size(); ++i) {  // 20261031 ZJH 逐行
            if (!arr.at(i).isObject()) {        // 20261031 ZJH 这一行不是对象
                // 20261031 ZJH 报：这一行不是对象
                add(strHolder, strKey, RefIssueCode::BadRows, QCoreApplication::translate("NodeRefCheck", "PLC 分配表第 %1 行不是 { … } 对象").arg(i + 1));
                bOk = false;                    // 20261031 ZJH 表坏了
                continue;
            }
            const QJsonObject oRow = arr.at(i).toObject();   // 20261029 ZJH 这一行（下面 format / wordOrder / scale 也要读）
            // 20261031 ZJH 这一行的 key，去首尾空白
            const QString strRowKey = oRow.value(QStringLiteral("key")).toString().trimmed();
            if (strRowKey.isEmpty()) {                       // 20261031 ZJH key 没填
                // 20261031 ZJH 报：没填 key
                add(strHolder, strKey, RefIssueCode::BadRows, QCoreApplication::translate("NodeRefCheck", "PLC 分配表第 %1 行没有填 key").arg(i + 1));
                bOk = false;  // 20261031 ZJH 表坏了
            } else if (!shapedFieldRef(strRowKey)) {         // 20261031 ZJH key 不是「名.字段」形状
                // 20260927 ZJH ② 复查 R2（K3）：身份带那一项的 key 原文（不用行号：上面插一行不该让原有的坏项变成「新引入」）
                add(strHolder, strKey, RefIssueCode::BadShape, QCoreApplication::translate("NodeRefCheck", "PLC 分配表第 %1 行的 key「%2」不是「节点.字段」的写法").arg(i + 1).arg(strRowKey),
                    QString(), QString(), RefIssueLevel::Error, strRowKey);
            }
            // 20261029 ZJH 全仓审核相邻问题：与运行期 PlcWriteParams::parseRows 同口径（白名单与乘数规则是 abi/PlcWordNames.h 同一份）——
            // 缺键取缺省（u16 / highFirst / 1）；有键但不是字符串或不在白名单里、乘数为 0 或非有限，运行期整表拒绝（ConfigError），这里当场报。
            // 身份带「key + 哪一栏 + 原文」（不用行号，同上）
            const QJsonValue valFormat = oRow.value(QStringLiteral("format"));   // 20261029 ZJH 这一行写的 format（可能缺）
            if (!valFormat.isUndefined()) {   // 20261029 ZJH 写了：原文必须在白名单里
                const QString strFormat = valFormat.isString() ? valFormat.toString() : valFormat.toVariant().toString();   // 20261029 ZJH 原文（非字符串按文字形式点名）
                if (!valFormat.isString() || !abi::plcFormatKnown(strFormat)) {   // 20261029 ZJH 不是字符串或不认识：运行期整表拒绝
                    // 20261031 ZJH 报：format 不认识
                    add(strHolder, strKey, RefIssueCode::BadRows,
                        QCoreApplication::translate("NodeRefCheck", "PLC 分配表第 %1 行的 format「%2」不认识，只认 u16 / s16 / u32 / s32 / f32（区分大小写）").arg(i + 1).arg(strFormat),
                        QString(), QString(), RefIssueLevel::Error, strRowKey + QStringLiteral("|format|") + strFormat);
                    bOk = false;   // 20261029 ZJH 表坏了（运行期一个字都不写）
                }
            }
            const QJsonValue valOrder = oRow.value(QStringLiteral("wordOrder"));   // 20261029 ZJH 这一行写的字序（可能缺）
            if (!valOrder.isUndefined()) {   // 20261029 ZJH 写了：原文必须在白名单里
                const QString strOrder = valOrder.isString() ? valOrder.toString() : valOrder.toVariant().toString();   // 20261029 ZJH 原文
                if (!valOrder.isString() || !abi::plcOrderKnown(strOrder)) {   // 20261029 ZJH 不是字符串或不认识：运行期整表拒绝
                    // 20261031 ZJH 报：wordOrder 不认识
                    add(strHolder, strKey, RefIssueCode::BadRows,
                        QCoreApplication::translate("NodeRefCheck", "PLC 分配表第 %1 行的 wordOrder「%2」不认识，只认 highFirst / lowFirst（区分大小写）").arg(i + 1).arg(strOrder),
                        QString(), QString(), RefIssueLevel::Error, strRowKey + QStringLiteral("|wordOrder|") + strOrder);
                    bOk = false;   // 20261029 ZJH 表坏了
                }
            }
            const double dScale = oRow.value(QStringLiteral("scale")).toDouble(1.0);   // 20261029 ZJH 乘数（缺键 / 不是数按 1，同运行期）
            if (!abi::plcScaleUsable(dScale)) {   // 20261029 ZJH 0 或非有限：运行期整表拒绝
                // 20261031 ZJH 报：scale 不能用
                add(strHolder, strKey, RefIssueCode::BadRows,
                    QCoreApplication::translate("NodeRefCheck", "PLC 分配表第 %1 行的 scale 为 %2，必须是非零有限值").arg(i + 1).arg(dScale),
                    QString(), QString(), RefIssueLevel::Error, strRowKey + QStringLiteral("|scale|") + QString::number(dScale));
                bOk = false;   // 20261029 ZJH 表坏了
            }
        }
        return bOk;   // 20261029 ZJH 表能不能用（坏了调用方不再往下查引用）
    }

    // ---- 20260927 ZJH ④ 条件跳过的编辑期体检（设计修订 v2 R13）----
    // 支配集：从起点到 N 的每条路都经过的节点（含 N 自己）。某个条件 G 支配 N = G 不放行时 N 必然不适用（引擎的规则：
    // 前驱全都不适用或是关着的门才不适用，恰好等价于「每条路都被关着的门挡住」）。DAG 按拓扑序一遍即得：
    // Dom(N) = {N} ∪ ⋂ Dom(前驱)。成环时不算（mapOrder 为空，环本身另有报错）
    QHash<QString, QSet<QString>> mapDom;
    // 20261031 ZJH 按拓扑序算每个节点的支配集（只算一次，成环时不算）
    void buildDominators() {
        if (!mapDom.isEmpty() || mapOrder.isEmpty()) return;  // 20261031 ZJH 算过了，或成环没有拓扑序
        QStringList lstOrder;  // 20261031 ZJH 按拓扑序排好的节点名
        for (int i = 0; i < mapOrder.size(); ++i) lstOrder << QString();  // 20261031 ZJH 先占好位置
        for (auto it = mapOrder.cbegin(); it != mapOrder.cend(); ++it) lstOrder[it.value()] = it.key();   // 下标 → 名字
        // 20261011 ZJH Q2d：按「拆门图」算（与引擎 FlowInstance::outputDominators 同口径）——经一条边来的支配集 = 前驱的支配集 +
        //（前驱是条件时）这条边走的出口点（普通出边「门·条件」、默认支「门·默认」）。入边先按终点归拢：要知道每条边是不是默认支
        QHash<QString, QVector<const FlowEdge*>> mapIn;
        // 20261031 ZJH 入边按终点归拢
        for (const FlowEdge& e : flow.edges) mapIn[e.strTo].push_back(&e);
        for (const QString& strNode : lstOrder) {  // 20261031 ZJH 按拓扑序逐个节点
            QSet<QString> set;                     // 20261031 ZJH 这个节点的支配集
            bool bFirst = true;                    // 20261031 ZJH 第一条入边直接取，其余求交
            for (const FlowEdge* pE : mapIn.value(strNode)) {  // 20261031 ZJH 逐条入边
                const auto itPred = mapDom.constFind(pE->strFrom);  // 20261031 ZJH 前驱的支配集
                if (itPred == mapDom.cend()) continue;   // 20261031 ZJH 前驱不在执行顺序里、还没算出支配集：这条边不参与求交
                QSet<QString> setVia = itPred.value();   // 20261011 ZJH 经这条边来的支配集
                const FlowNode* pFrom = flow.node(pE->strFrom);     // 20261031 ZJH 前驱节点
                // 20261031 ZJH 前驱是条件：加上这条边走的出口点
                if (pFrom && pFrom->strType == QLatin1String("Condition")) setVia.insert(gateExitPoint(pE->strFrom, pE->isElse()));
                if (bFirst) { set = setVia; bFirst = false; }       // 20261031 ZJH 第一条入边：直接取
                else set.intersect(setVia);  // 20261031 ZJH 其余入边：求交
            }
            set.insert(strNode);             // 20261031 ZJH 自己也算支配自己
            mapDom.insert(strNode, set);     // 20261031 ZJH 记下这个节点的支配集
        }
    }
    // 条件节点的有效参数（没写的键取规格缺省）
    QString gateParam(const FlowNode& n, const QString& strKey) const {
        return effectiveRefValue(n.strType, n.params, strKey, &registry);  // 20261031 ZJH 有效参数
    }
    // 20261031 ZJH 比较类的操作（会关门的条件）
    static bool isComparingOp(const QString& strOp) {
        // 20261031 ZJH 判真假或等于 / 不等于才算比较
        return strOp == QLatin1String("isTrue") || strOp == QLatin1String("isFalse") || strOp == QLatin1String("equals") || strOp == QLatin1String("notEquals");
    }
    // 孤门：会关门（比较类）的条件，且流程里没有同源（条件源去空白后相同）的兄弟条件——它不放行的件没有别的支接住
    bool lonelyGate(const FlowNode& g) const {
        if (!isComparingOp(gateParam(g, QStringLiteral("op")))) return false;   // 「总是执行」不关门
        // 20261011 ZJH Q2d：连出默认支的门不算孤门——它不放行的件走默认支，有支接住
        for (const FlowEdge& e : flow.edges) {
            if (e.strFrom == g.strName && e.isElse()) return false;             // 20261031 ZJH 连出了默认支：不算孤门
        }
        const QString strSource = gateParam(g, QStringLiteral("source")).trimmed();  // 20261031 ZJH 本门的条件源
        for (const FlowNode& other : flow.nodes) {  // 20261031 ZJH 找同源的兄弟条件
            if (other.strName == g.strName || other.strType != QLatin1String("Condition")) continue;  // 20261031 ZJH 自己与非条件节点不看
            // 20260928 ZJH ④ 终审复查 R1：兄弟与引擎分组同口径——「总是执行」的不进组、停用的不进组（④-o），都不算兄弟
            if (!other.bEnabled || !isComparingOp(gateParam(other, QStringLiteral("op")))) continue;
            if (gateParam(other, QStringLiteral("source")).trimmed() == strSource) return false;   // 有兄弟：按「几支分流」看待
        }
        return true;  // 20261031 ZJH 没有兄弟：孤门
    }
    // 支配 N 的第一个孤门（不含 N 自己）；没有返回空
    QString lonelyGateOver(const QString& strNode) const {
        const auto itDom = mapDom.constFind(strNode);  // 20261031 ZJH 本节点的支配集
        if (itDom == mapDom.cend()) return QString();  // 20261031 ZJH 没有支配信息
        for (const FlowNode& g : flow.nodes) {         // 20261031 ZJH 逐个条件节点
            // 20261031 ZJH 不是本节点、是条件、且支配本节点
            if (g.strName == strNode || g.strType != QLatin1String("Condition") || !itDom.value().contains(g.strName)) continue;
            if (lonelyGate(g)) return g.strName;       // 20261031 ZJH 是孤门：就是它
        }
        return QString();  // 20261031 ZJH 没有孤门管着
    }
    // 20260928 ZJH ⑤a：这个类型声明了 base 输出没有（会发基准的节点：三个匹配、位置修正……）
    bool declaresBase(const QString& strType) {
        QVector<abi::FieldDesc> vecHold;  // 20261031 ZJH 留住字段表
        return fieldOf(strType, QStringLiteral("base"), &vecHold) != nullptr;  // 20261031 ZJH 声明了 base 输出
    }
    // 20260928 ZJH ⑤a：节点 strNode 这一轮的基准从哪来——沿首前驱往上，第一个启用且声明了 base 输出的节点（与引擎 mapEffBase 的接力同一规矩：
    // 停用的、不发基准的、条件节点都只是把基准接力传下去）。它是能找到多个的实例源 → 返回它；它是位置修正、且此刻读的 nodeA / nodeB
    // 是多实例源 → 返回那个源、*pVia = 位置修正（基准用实例源第 1 个的位置算出来，多实例被「洗」成一个）；否则返回空。
    // 局限（写明不建模）：汇合处引擎取第一个没被判不适用的前驱，这里取首前驱；没找到 / 位置修正失败时引擎回退上游基准（那一件已判 NG）
    QString multiBaseSourceOf(const QString& strNode, QString* pVia) {
        QSet<QString> setSeen;  // 20261031 ZJH 走过的节点，防环
        const QStringList lstFirst = flow.predecessors(strNode);  // 20261031 ZJH 本节点的前驱
        QString strCur = lstFirst.isEmpty() ? QString() : lstFirst.first();  // 20261031 ZJH 从首前驱开始往上
        while (!strCur.isEmpty() && !setSeen.contains(strCur)) {             // 20261031 ZJH 一直往上，到根或碰到环为止
            setSeen.insert(strCur);  // 20261031 ZJH 记为已走过
            const FlowNode* p = flow.node(strCur);  // 20261031 ZJH 当前前驱节点
            if (!p) return QString();               // 20261031 ZJH 断链：不下结论
            // 20261031 ZJH 启用、类型已登记、且会发基准：基准就从它来
            if (p->bEnabled && registry.has(p->strType) && declaresBase(p->strType)) {
                // 20261031 ZJH 它自己就是多实例源
                if (isMultiInstanceSource(p->strType, p->params, &registry)) return strCur;
                if (p->strType == QLatin1String("Fixture")) {  // 20261031 ZJH 位置修正：看它读的点来自哪里
                    // 20261031 ZJH 位置修正的参数规格
                    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(p->strType);
                    // 20261031 ZJH 两个取点的槽逐个看
                    for (const QString& strKey : {QStringLiteral("nodeA"), QStringLiteral("nodeB")}) {
                        const abi::ParamSpec* pSpec = specOf(vecSpecs, strKey);             // 20261031 ZJH 这个槽的规格
                        if (!pSpec || !slotActive(*pSpec, vecSpecs, p->params)) continue;   // 这个模式不读这个槽
                        // 20261031 ZJH 槽里填的源节点名
                        const QString strSrc = effectiveRefValue(p->strType, p->params, strKey, &registry).trimmed();
                        // 20261031 ZJH 源节点，没填为空
                        const FlowNode* pSrc = strSrc.isEmpty() ? nullptr : flow.node(strSrc);
                        // 20261031 ZJH 源启用且是多实例源：基准是被它洗成一个的
                        if (pSrc && pSrc->bEnabled && isMultiInstanceSource(pSrc->strType, pSrc->params, &registry)) {
                            if (pVia) *pVia = strCur;  // 20261031 ZJH 记下中间那个位置修正
                            return strSrc;             // 20261031 ZJH 交回多实例源
                        }
                    }
                }
                return QString();   // 基准来自单实例的节点
            }
            const QStringList lstPreds = flow.predecessors(strCur);  // 20261031 ZJH 这个节点不发基准：基准原样接力，再往上
            strCur = lstPreds.isEmpty() ? QString() : lstPreds.first();  // 20261031 ZJH 取首前驱，到根时为空
        }
        return QString();  // 20261031 ZJH 到根了：没有多实例源
    }
    // 跟随节点那一条的话：按什么排、每帧会不会换、怎么办（产品评审第 3 条）
    QString baseFirstFollowerText(const QString& strSrc, const QString& strVia) {
        const FlowNode* pSrc = flow.node(strSrc);  // 20261031 ZJH 实例源节点
        int nMax = 0;  // 20261031 ZJH 查找个数上限，0 表示找全部
        if (pSrc) isMultiInstanceSource(pSrc->strType, pSrc->params, &registry, &nMax);  // 20261031 ZJH 读出上限
        // 20261031 ZJH 「找全部」或「最多找几个」
        const QString strHow = nMax == 0 ? QCoreApplication::translate("NodeRefCheck", "找全部") : QCoreApplication::translate("NodeRefCheck", "最多找 %1 个").arg(nMax);
        // 20261031 ZJH 缺省说法：按分数排的第一个
        QString strWhich = QCoreApplication::translate("NodeRefCheck", "按分数排第 1 的那个（每次可能换一个）");
        // 20261031 ZJH 形状匹配才有排序方式参数
        const QString strSort = pSrc && pSrc->strType == QLatin1String("ShapeMatch") ? effectiveRefValue(pSrc->strType, pSrc->params, QStringLiteral("sortBy"), &registry)
                                                                                    : QString();
        // 20261031 ZJH 按行排：最上面的那个
        if (strSort == QLatin1String("row")) strWhich = QCoreApplication::translate("NodeRefCheck", "最上面的那个");
        else if (strSort == QLatin1String("col")) strWhich = QCoreApplication::translate("NodeRefCheck", "最左边的那个");  // 20261031 ZJH 按列排：最左边的那个
        // 20261031 ZJH 基准直接来自源，或经位置修正转来
        const QString strFrom = strVia.isEmpty() ? QCoreApplication::translate("NodeRefCheck", "跟着「%1」（%2）的位置量").arg(strSrc, strHow)
                                                 : QCoreApplication::translate("NodeRefCheck", "基准经「%1」来自「%2」（%3）").arg(strVia, strSrc, strHow);
        // 20260928 ZJH ⑤b：「怎么办」改指「逐个检测」开关；源已经开了却还报到这里 = 本节点没进逐个检测（不能逐个跑 / 区不合法），说实话
        const bool bSourceOn = pSrc && effectiveRefValue(pSrc->strType, pSrc->params, QStringLiteral("perInstance"), &registry).trimmed() == QLatin1String("true");
        // 20261031 ZJH 源开了逐个检测与没开，给的出路不同
        const QString strFix = bSourceOn ? QCoreApplication::translate("NodeRefCheck", "「%1」开了逐个检测，但本节点没跟着逐个跑（见「%1」与本节点的体检）").arg(strSrc)
                                         : QCoreApplication::translate("NodeRefCheck", "要每个都量，打开「%1」的「逐个检测」（专家参数）").arg(strSrc);
        // 20261031 ZJH 拼成一整句：量了哪个、怎么办
        return QCoreApplication::translate("NodeRefCheck", "%1：只量了%2，其余没量——只量这一个就够的话可忽略；%3").arg(strFrom, strWhich, strFix);
    }
    // 20260928 ZJH ⑤b：逐个检测区的问题（区的纯函数算好的，这里只转成体检条目）。同一持有者同一参数同一句话只出一条——
    // 嵌套 / 重叠两个源各记了一份（两个区都要不合法），体检里合成一条
    void checkInstanceRegions(const QString& strOnly) {
        QSet<QString> setSeen;  // 20261031 ZJH 已出过的问题（去重）
        for (const InstanceIssue& is : regions.vecIssues) {  // 20261031 ZJH 逐条区的问题
            if (!strOnly.isEmpty() && is.strNode != strOnly) continue;  // 20261031 ZJH 只查一个节点时跳过别的
            // 20261031 ZJH 持有者、参数键与文案拼成去重键
            const QString strDedup = is.strNode + QLatin1Char('\x1f') + is.strKey + QLatin1Char('\x1f') + is.strText;
            if (setSeen.contains(strDedup)) continue;                   // 20261031 ZJH 出过：不重复
            setSeen.insert(strDedup);  // 20261031 ZJH 记下
            // 20261031 ZJH 转成体检条目，错误或提醒照区的判断
            add(is.strNode, is.strKey, RefIssueCode::PerInstance, is.strText, is.strSource, QString(),
                is.bError ? RefIssueLevel::Error : RefIssueLevel::Warning);
        }
    }
    // 20260928 ZJH ⑤b P5c（设计修订 v2 R2 / R13）：三个匹配的固定穴位与体量提醒，都挂在「查找个数」上：
    //   · 示教了穴位、查找个数不是 0 且 ≤ 穴位数——多放的件根本查不出来，「穴位外」永远是 0（归位要先找得到才分得出穴位内外）；
    //   · 开了逐个检测、查找个数 0（找全部）且没示教穴位——节拍与记录量随找到的个数线性涨（每个都跑一遍区内节点、检查项乘 N）
    // 穴位数只数有 r / c 的元素（与算子的解析同口径：缺坐标的不认）；视觉内核不依赖算子插件，这里自己数
    void checkCavities(const QString& strOnly) {
        for (const FlowNode& f : flow.nodes) {  // 20261031 ZJH 逐个节点
            if (!strOnly.isEmpty() && f.strName != strOnly) continue;        // 20261031 ZJH 只查一个节点时跳过别的
            if (!f.bEnabled || !isInstanceSourceType(f.strType)) continue;   // 只看三个匹配
            const int nCav = cavityCountOf(effectiveRefValue(f.strType, f.params, QStringLiteral("cavities"), &registry));   // 示教的穴位数（20260928 ZJH ⑤b P6：与示教页同一个函数）
            // 20260928 ZJH ⑤b P6（R11）：穴位是按旧模型示教的——示教时存的模型指纹与现值对不上（重训、换模型区域 / 原点 / 模板之后件落点会变）
            const QString strFp = effectiveRefValue(f.strType, f.params, QStringLiteral("cavityFp"), &registry).trimmed();
            // 20261029 ZJH 全仓审核 A2-8：判定改走 cavityFingerprintMatches（新算法含模型区域；10-29 之前存的老指纹按老算法认）
            if (nCav > 0 && !strFp.isEmpty() && !cavityFingerprintMatches(strFp, f.strType, f.params, &registry)) {
                // 20261031 ZJH 穴位指纹对不上：提醒按新模型核对
                add(f.strName, QStringLiteral("cavities"), RefIssueCode::Cavity,
                    QCoreApplication::translate("NodeRefCheck", "模型改过，穴位是按旧模型示教的——到「穴位」页核对，或按新模型重新归位"),
                    QString(), QString(), RefIssueLevel::Warning);
            }
            bool bOk = false;     // 20261031 ZJH 查找个数能否读成整数
            // 20261031 ZJH 查找个数的有效值
            const int nMax = effectiveRefValue(f.strType, f.params, QStringLiteral("numMatches"), &registry).trimmed().toInt(&bOk);
            if (!bOk) continue;   // 读不出查找个数（插件没加载）：不下结论
            if (nCav > 0 && nMax != 0 && nMax <= nCav) {  // 20261031 ZJH 查找个数不够装下穴位数
                // 20261031 ZJH 提醒查找个数至少填穴位数加 1
                add(f.strName, QStringLiteral("numMatches"), RefIssueCode::Cavity,
                    QCoreApplication::translate("NodeRefCheck", "示教了 %1 个穴，查找个数只有 %2：多放的件查不出来，「穴位外」永远是 0——查找个数至少填 %3（穴位数 + 1）")
                        .arg(nCav).arg(nMax).arg(nCav + 1),
                    QString(), QString(), RefIssueLevel::Warning);
            }
            // 20261031 ZJH 是否开了逐个检测
            const bool bPerInstance = effectiveRefValue(f.strType, f.params, QStringLiteral("perInstance"), &registry).trimmed() == QLatin1String("true");
            if (nCav == 0 && nMax == 0 && bPerInstance) {  // 20261031 ZJH 找全部、没示教穴位又逐个检测
                // 20261031 ZJH 提醒节拍与记录量随个数增长
                add(f.strName, QStringLiteral("numMatches"), RefIssueCode::Cavity,
                    QCoreApplication::translate("NodeRefCheck", "查找个数 0 = 找全部：逐个检测的节拍与记录量随找到的个数线性增加（每个都跑一遍、检查项乘个数）——料盘个数固定时填上个数，或示教穴位"),
                    QString(), QString(), RefIssueLevel::Warning);
            }
        }
    }
    // 20260928 ZJH ⑤a：基准只量第一个（提醒，两头都挂：跟随节点上一条；实例源的「查找个数」上一条列出受影响的下游）
    void checkBaseChannel(const QString& strOnly) {
        QMap<QString, QStringList> mapFollowers;   // 实例源 → 受影响的跟随节点（有序，文案稳定）
        for (const FlowNode& f : flow.nodes) {     // 20261031 ZJH 逐个节点
            if (!f.bEnabled || !followsBase(f.strType, f.params, &registry)) continue;  // 20261031 ZJH 停用的、不读基准的不看
            QString strVia;                        // 20261031 ZJH 中间的位置修正（有的话）
            const QString strSrc = multiBaseSourceOf(f.strName, &strVia);               // 20261031 ZJH 这个节点的基准是否来自多实例源
            if (strSrc.isEmpty()) continue;        // 20261031 ZJH 不是：没问题
            // 20260928 ZJH ⑤b：在这个源的（合法）逐个检测区里的跟随者每个都量，不再提醒（内核评审 m13：只撤本区的，区内二级匹配找多个时照报）
            if (regions.mapRegionOf.value(f.strName) == strSrc) continue;
            mapFollowers[strSrc] << f.strName;     // 20261031 ZJH 记到源名下，源那一条要列出它
            if (!strOnly.isEmpty() && f.strName != strOnly) continue;  // 20261031 ZJH 只查一个节点时跳过别的
            // 20261031 ZJH 跟随节点上挂一条提醒
            add(f.strName, QString(), RefIssueCode::BaseFirstOnly, baseFirstFollowerText(strSrc, strVia), strSrc, QString(), RefIssueLevel::Warning);
        }
        for (auto it = mapFollowers.cbegin(); it != mapFollowers.cend(); ++it) {  // 20261031 ZJH 逐个实例源
            if (!strOnly.isEmpty() && it.key() != strOnly) continue;              // 20261031 ZJH 只查一个节点时跳过别的
            QStringList lstNames;  // 20261031 ZJH 受影响下游的名字
            // 20261031 ZJH 最多列 5 个名字
            for (int i = 0; i < it.value().size() && i < 5; ++i) lstNames << QCoreApplication::translate("NodeRefCheck", "「%1」").arg(it.value().at(i));
            // 20261031 ZJH 超过 5 个只报总数
            if (it.value().size() > 5) lstNames << QCoreApplication::translate("NodeRefCheck", "等 %1 个").arg(it.value().size());
            // 20261031 ZJH 实例源的「查找个数」上挂一条提醒
            add(it.key(), QStringLiteral("numMatches"), RefIssueCode::BaseFirstOnly,
                QCoreApplication::translate("NodeRefCheck", "下游%1跟着本节点的位置量，只量排第 1 的那个——要每个都量，打开本节点的「逐个检测」（专家参数）").arg(lstNames.join(QString())),
                QString(), QString(), RefIssueLevel::Warning);
        }
    }
    // 20261031 ZJH 条件跳过的几条检查：条件写法、汇合读分支、孤门管输出、判定全被孤门管
    void checkGates(const QString& strOnly) {
        buildDominators();  // 20261031 ZJH 先算支配关系
        // ① 条件节点本身的写法；判定停用
        for (const FlowNode& n : flow.nodes) {
            if (!strOnly.isEmpty() && n.strName != strOnly) continue;  // 20261031 ZJH 只查一个节点时跳过别的
            if (n.strType == QLatin1String("Judge") && !n.bEnabled) {  // 20261031 ZJH 停用的判定
                // 20261031 ZJH 提醒：每件判不合格
                add(n.strName, QString(), RefIssueCode::JudgeDisabled, QCoreApplication::translate("NodeRefCheck", "判定已停用：工位每件判不合格"), QString(), QString(),
                    RefIssueLevel::Warning);
            }
            if (n.strType != QLatin1String("Condition") || !n.bEnabled) continue;  // 20261031 ZJH 只看启用的条件节点
            const QString strOp = gateParam(n, QStringLiteral("op"));              // 20261031 ZJH 比较方式
            if (!isComparingOp(strOp)) {  // 20261031 ZJH 还没设比较
                // 20261031 ZJH 提醒：每件都放行
                add(n.strName, QStringLiteral("op"), RefIssueCode::GateUnset, QCoreApplication::translate("NodeRefCheck", "还没设条件：现在每件都放行"), QString(), QString(),
                    RefIssueLevel::Warning);
                continue;
            }
            if ((strOp == QLatin1String("equals") || strOp == QLatin1String("notEquals")) && gateParam(n, QStringLiteral("value")).trimmed().isEmpty()) {  // 20261031 ZJH 等于 / 不等于却没填比较值
                // 20261031 ZJH 报：运行时配置错
                add(n.strName, QStringLiteral("value"), RefIssueCode::GateValueEmpty,
                    QCoreApplication::translate("NodeRefCheck", "比较值没填：运行时报配置错（「不等于（空）」会每件都放行）"));
            }
            if (strOp == QLatin1String("isTrue") || strOp == QLatin1String("isFalse")) {  // 20261031 ZJH 判真假：看条件源是不是文字
                NodeRefTarget t;  // 20261031 ZJH 条件源的引用目标
                // 20261031 ZJH 条件源按「名.字段」拆
                const QVector<NodeRefTarget> vecT = refsIn(NodeRefFormat::FieldRef, gateParam(n, QStringLiteral("source")));
                if (!vecT.isEmpty()) t = vecT.first();  // 20261031 ZJH 取第一个目标
                // 20261031 ZJH 源节点
                const FlowNode* pSrc = t.strNode.isEmpty() ? nullptr : flow.node(t.strNode);
                QVector<abi::FieldDesc> vecHold;        // 20261031 ZJH 留住字段表，让下面的指针有效
                // 20261031 ZJH 源字段的描述
                const abi::FieldDesc* pFd = pSrc ? fieldOf(pSrc->strType, t.strField, &vecHold) : nullptr;
                // 20260928 ZJH ⑤a：文字列表（码文全部……）按「第几个值」取出来也是文字，同样判不了真假
                if (pFd && (fieldKindOf(*pFd) == FieldKind::Text || (fieldKindOf(*pFd) == FieldKind::List && pFd->nElemType == QMetaType::QString))) {
                    // 20261031 ZJH 文字字段判不了真假：报
                    add(n.strName, QStringLiteral("op"), RefIssueCode::GateTextTruth,
                        QCoreApplication::translate("NodeRefCheck", "「%1.%2」是文字，判不了真假——用「等于」比较").arg(t.strNode, t.strField), t.strNode, t.strField);
                }
            }
        }
        if (mapDom.isEmpty()) return;   // 成环：下面几条要支配关系
        // ② 汇合读分支数据（与引擎 §3.4 同一规矩；豁免同 FlowEngine::readsBranchSafely）
        for (const FlowNode& n : flow.nodes) {
            if (!strOnly.isEmpty() && n.strName != strOnly) continue;  // 20261031 ZJH 只查一个节点时跳过别的
            if (!n.bEnabled) continue;  // 20261031 ZJH 停用的不看
            // 20261031 ZJH 判定、条件、PLC 写、发送结果、计算有自己的豁免，不在这里查
            if (n.strType == QLatin1String("Judge") || n.strType == QLatin1String("Condition") || n.strType == QLatin1String("PlcWrite")
                || n.strType == QLatin1String("SendResult") || n.strType == QLatin1String("Calc")) continue;   // 20260929 ZJH P5c：计算同判定
            const QSet<QString> setDomN = mapDom.value(n.strName);  // 20261031 ZJH 支配本节点的点
            const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(n.strType);  // 20261031 ZJH 本节点的参数规格
            for (const NodeRefSlot& slot : refSlotsFor(n.strType)) {                  // 20261031 ZJH 逐个引用槽
                const abi::ParamSpec* pSpec = specOf(vecSpecs, slot.strKey);          // 20261031 ZJH 这个槽的规格
                if (!pSpec || !slotActive(*pSpec, vecSpecs, n.params)) continue;      // 20261031 ZJH 没有或此刻不用：不看
                // 20261031 ZJH 槽里引用的每个目标
                for (const NodeRefTarget& t : refsIn(slot.format, effectiveRefValue(n.strType, n.params, slot.strKey, &registry))) {
                    if (!ancestorsOf(n.strName).contains(t.strNode)) continue;   // 不是上游：已按「跑在后面 / 没连线」报过，不重复
                    const auto itDomD = mapDom.constFind(t.strNode);             // 20261031 ZJH 支配目标的点
                    if (itDomD == mapDom.cend()) continue;                       // 20261031 ZJH 没有支配信息：不看
                    for (const QString& strPoint : itDomD.value()) {             // 20261031 ZJH 逐个支配目标的点
                        // 20261011 ZJH Q2d：看门的出口点（拆门图）。真节点不看：门本体「关」关的是它的某一支，由那一支的出口点管——
                        // 原来看门本体，if / else 两支汇合后的节点也归门管（两条来路都经过门），读其中一支的数据漏报，运行时每件配置错
                        QString strGate;      // 出口点所属的门
                        bool bElse = false;   // 是不是默认支那个出口点
                        if (!parseGateExitPoint(strPoint, &strGate, &bElse)) continue;      // 20261031 ZJH 不是门的出口点：不看
                        if (strGate == t.strNode || setDomN.contains(strPoint)) continue;   // 读条件自己的输出 / 本节点也归这一支管：没问题
                        const FlowNode* pGate = flow.node(strGate);  // 20261031 ZJH 门节点
                        if (!pGate || pGate->strType != QLatin1String("Condition")) continue;  // 20261031 ZJH 不是条件节点：不看
                        // 20260928 ZJH ④ 终审复查 R1：启用的「总是执行」从不关门（引擎永远不会让它那一支不适用），不报；停用的每件都关，照报。
                        // 20261011 ZJH Q2d：默认支反过来——停用的门每件都走默认支（从不关），不报；启用的「总是执行」默认支永远不走，照报
                        if (!bElse && pGate->bEnabled && !isComparingOp(gateParam(*pGate, QStringLiteral("op")))) continue;
                        if (bElse && !pGate->bEnabled) continue;  // 20261031 ZJH 停用的门默认支每件都走：不报
                        // 20261011 ZJH Q2d 评审 A-M1：默认支那头反过来——门放行时默认支不走，读不到的是「放行时」（原来两头写同一句，说反了）
                        const QString strText = bElse
                            ? QCoreApplication::translate("NodeRefCheck", "「%1」在条件「%2」的默认支上，本节点不在这一支（有不经过它的来路）：「%2」放行时读不到——"
                                                           "删掉从分支连来的线，或在每支里各放一个").arg(t.strNode, strGate)
                            : QCoreApplication::translate("NodeRefCheck", "「%1」归条件「%2」管，本节点不归它管（有不经过「%2」的来路）：「%2」不放行时读不到——"
                                                           "删掉从分支连来的线，或在每支里各放一个").arg(t.strNode, strGate);
                        // 20261031 ZJH 报：汇合后读了分支里的数据
                        add(n.strName, slot.strKey, RefIssueCode::JoinReadsBranch, strText, t.strNode, t.strField);
                        break;   // 一个目标报一次
                    }
                }
            }
        }
        // ③ 孤门管着 PLC 写 / 发送结果：它不放行的件这个节点不跑，下游这一件收不到数据
        for (const FlowNode& n : flow.nodes) {
            if (!strOnly.isEmpty() && n.strName != strOnly) continue;  // 20261031 ZJH 只查一个节点时跳过别的
            // 20261031 ZJH 只看启用的 PLC 写与发送结果
            if (!n.bEnabled || (n.strType != QLatin1String("PlcWrite") && n.strType != QLatin1String("SendResult"))) continue;
            const QString strGate = lonelyGateOver(n.strName);         // 20261031 ZJH 支配它的孤门
            if (strGate.isEmpty()) continue;  // 20261031 ZJH 没有：不报
            // 20261031 ZJH 提醒：门不放行的件收不到数据
            add(n.strName, QString(), RefIssueCode::GateStarvesOutput,
                QCoreApplication::translate("NodeRefCheck", "条件「%1」不放行的件本节点不跑，PLC / 上位机这一件收不到数据——把它连到条件之外").arg(strGate), strGate, QString(),
                RefIssueLevel::Warning);
        }
        // ④ 全部判定都被孤门管着：那些门不放行的件没有一个判定参与，判不合格（J3）
        QStringList lstJudges;
        for (const FlowNode& n : flow.nodes) {  // 20261031 ZJH 收齐启用的判定
            if (n.strType == QLatin1String("Judge") && n.bEnabled) lstJudges << n.strName;  // 20261031 ZJH 启用的判定
        }
        bool bAllStarved = !lstJudges.isEmpty();  // 20261031 ZJH 有判定才可能全被管着
        for (const QString& strJ : lstJudges) {   // 20261031 ZJH 逐个判定
            if (lonelyGateOver(strJ).isEmpty()) { bAllStarved = false; break; }  // 20261031 ZJH 有一个不归孤门管就不算
        }
        if (bAllStarved) {                        // 20261031 ZJH 全部判定都归孤门管
            for (const QString& strJ : lstJudges) {  // 20261031 ZJH 逐个判定挂提醒
                if (!strOnly.isEmpty() && strJ != strOnly) continue;  // 20261031 ZJH 只查一个节点时跳过别的
                const QString strGate = lonelyGateOver(strJ);         // 20261031 ZJH 管着它的孤门
                // 20261031 ZJH 提醒：门不放行的件判不合格
                add(strJ, QString(), RefIssueCode::GateStarvesOutput,
                    QCoreApplication::translate("NodeRefCheck", "条件「%1」不放行的件没有一个判定参与，判不合格——在条件之外留一个判定").arg(strGate), strGate, QString(),
                    RefIssueLevel::Warning);
            }
        }
    }
};

}   // namespace

// 20261031 ZJH 按约定判一个输出字段的种类
FieldKind fieldKindOf(const abi::FieldDesc& fd) {
    switch (fd.nType) {  // 20261031 ZJH 按字段的元类型分
    case QMetaType::UnknownType:  // 20261031 ZJH 未知类型：坐标系或图
        return fd.strName == QLatin1String("base") ? FieldKind::Frame : FieldKind::Image;   // K1 约定（守护用例钉住白名单）
    case QMetaType::Double: case QMetaType::Float:  // 20261031 ZJH 浮点数
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:  // 20261031 ZJH 整数
    case QMetaType::Short: case QMetaType::UShort: case QMetaType::Bool:                    // 20261031 ZJH 短整数与布尔
        return FieldKind::Numeric;   // 数值口径含 Bool（判定可以拿「找到没有」当 0/1 比）
    case QMetaType::QString:         // 20261031 ZJH 字符串
        return FieldKind::Text;      // 20261031 ZJH 归文本：当数用时内容要能解析成数
    case QMetaType::QVariantList:    // 20261031 ZJH 多值、检查项、叠加都声明成变体列表
        return FieldKind::List;      // 20261031 ZJH 归列表：元素是什么另看 nElemType
    default:  // 20261031 ZJH 其它类型
        return FieldKind::Other;     // 20261031 ZJH 图、数、文字、列表之外的都归其它
    }
}

// 20261031 ZJH 字段是不是元素为数值的列表
bool isNumericList(const abi::FieldDesc& fd) {
    if (fieldKindOf(fd) != FieldKind::List) return false;   // 不是列表
    // 20260928 ZJH ⑤a：元素类型按与标量同一口径判数值（含 Bool）——借 fieldKindOf 判一个「元素类型的标量」，口径不会走岔
    abi::FieldDesc elem;
    elem.nType = fd.nElemType;  // 20261031 ZJH 元素类型当作标量类型来判
    return fd.nElemType != 0 && fieldKindOf(elem) == FieldKind::Numeric;  // 20261031 ZJH 声明了元素类型且是数值才算
}

// 20261031 ZJH 这个参数要的是什么样的引用
RefNeed refNeedOf(const QString& strType, const QString& strKey, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    // 20261031 ZJH 输入图键：要一张图
    if (strKey == QLatin1String("imageFrom") || strKey == QLatin1String("imageFromB")) return RefNeed::Image;
    // 20260928 ZJH ⑤a P4：判定规则左字段选了「多值取法」→ 一个数或数值列表（右字段仍只收一个值）
    if (strType == QLatin1String("Judge")) {
        bool bLeft = false;  // 20261031 ZJH 是不是规则左侧
        const int nRule = judgeRuleOf(strKey, &bLeft);  // 20261031 ZJH 第几条规则
        if (nRule > 0 && bLeft) {                       // 20261031 ZJH 规则左侧
            // 20261031 ZJH 这条规则的多值取法
            const QString strAgg = effectiveRefValue(strType, params, QStringLiteral("rule%1Agg").arg(nRule), pRegistry);
            // 20261031 ZJH 选了多值取法：一个数或数值列表
            if (!strAgg.isEmpty() && strAgg != QLatin1String("none")) return RefNeed::NumericOrList;
        }
    }
    // 20260927 ZJH ④：条件源是真假、数或文字都行（模板名是文字）；⑤a：有「第几个值」，数值 / 文字列表也行
    if (strType == QLatin1String("Condition") && strKey == QLatin1String("source")) return RefNeed::ScalarOrIndexed;
    for (const FieldParam& fp : kFieldParams) {  // 20261031 ZJH 逐个字段名参数登记
        if (strType == QLatin1String(fp.szType) && strKey == QLatin1String(fp.szKey)) return RefNeed::Numeric;   // 字段名参数：读一个数
    }
    for (const NodeRefSlot& slot : nodeRefSlots()) {                 // 20261031 ZJH 逐个引用槽登记
        // 20261031 ZJH 键不同、或类型不符：不是这一条
        if (slot.strKey != strKey || (!slot.strType.isEmpty() && slot.strType != strType)) continue;
        switch (slot.format) {  // 20261031 ZJH 按槽的格式分
        case NodeRefFormat::FieldRef:     return RefNeed::Numeric;   // 判定规则左右
        case NodeRefFormat::JsonRowsKey:  return RefNeed::Numeric;   // PLC 写表
        case NodeRefFormat::JsonRowsExpr: return RefNeed::ScalarOrIndexed;   // 20260929 ZJH P5c：计算规则——数 / 文字 / 真假或它们的列表（标量处的多值由规则写法检查另报）
        case NodeRefFormat::Template:     return RefNeed::Scalar;    // 发送结果模板
        case NodeRefFormat::NameList:     return RefNeed::Ok;        // 判定 useNodes
        case NodeRefFormat::BareName:     return RefNeed::Node;      // 20261031 ZJH 位置修正等的 nodeA / nodeB：只认节点
        case NodeRefFormat::FieldRefList: return RefNeed::Image;     // 目前只有输入图键用这个格式
        }
    }
    return RefNeed::Node;   // 不是引用参数
}

// 20261031 ZJH 这个字段能否接到这种需要上
bool fieldFits(const abi::FieldDesc& fd, RefNeed need) {
    const FieldKind kind = fieldKindOf(fd);  // 20261031 ZJH 字段种类
    const bool bList = kind == FieldKind::List || fd.bMultiRow;  // 20261031 ZJH 是否多值（列表或逐行字段）
    switch (need) {  // 20261031 ZJH 按需要分
    case RefNeed::Image:         return kind == FieldKind::Image;  // 20261031 ZJH 要图：只收图
    case RefNeed::Numeric:       return !bList && kind == FieldKind::Numeric;  // 20261031 ZJH 要一个数：只收单个数值
    // 20261031 ZJH 一个数，或带轴的数值列表
    case RefNeed::NumericOrList: return (!bList && kind == FieldKind::Numeric) || (isNumericList(fd) && !fd.strAxis.isEmpty());
    // 20261031 ZJH 一个数或一段文字
    case RefNeed::Scalar:        return !bList && (kind == FieldKind::Numeric || kind == FieldKind::Text);
    case RefNeed::ScalarOrIndexed:  // 20261031 ZJH 一个数 / 文字或它们的列表
        // 列表：元素是数或文字才行（结构 / 位姿取出来是空串）；标量：数或文字
        if (bList) return fd.nElemType != 0 && fd.nElemType != QMetaType::QVariantMap && fd.nElemType != QMetaType::QVariantList;
        return kind == FieldKind::Numeric || kind == FieldKind::Text;  // 20261031 ZJH 标量：数或文字
    case RefNeed::Ok:  // 20261031 ZJH 要「通过」：不按字段收
    case RefNeed::Node:          return true;  // 20261031 ZJH 只认节点：不按字段收
    }
    return false;      // 20261031 ZJH 未知需要：不收
}

// 20261031 ZJH 在节点上改一个键会新引入哪些错误（前后各体检一次求差）
QVector<RefIssue> newRefErrorsForEdit(const Flow& flow, const QString& strNode, const QString& strKey, const QVariant& value,
                                      const ToolRegistry& registry) {
    if (!flow.node(strNode)) return {};  // 20261031 ZJH 节点不在流程里：没有可比的
    // 「只填一侧」只认挂在被编辑键上的（先填左、再填右的正常录入不会在填第一半时被另一侧拦住）
    const auto fnGate = [&strNode, &strKey](const QVector<RefIssue>& vec) {
        QVector<RefIssue> vecOut;        // 20261031 ZJH 过滤后的问题
        for (const RefIssue& i : vec) {  // 20261031 ZJH 逐条
            // 20261031 ZJH 只填一侧的问题只认挂在被编辑键上的
            if (i.code == RefIssueCode::OneSided && (i.strNode != strNode || i.strKey != strKey)) continue;
            vecOut.push_back(i);         // 20261031 ZJH 其余照收
        }
        return vecOut;                   // 20261031 ZJH 交回过滤后的问题
    };
    // 20261031 ZJH 改之前的问题
    const QVector<RefIssue> vecBefore = fnGate(checkNodeRefs(flow, registry));
    Flow flowAfter = flow;               // 20261031 ZJH 拷一份流程来改
    flowAfter.node(strNode)->params.set(strKey, value);  // 20261031 ZJH 在拷贝上改这个键
    // 20261031 ZJH 改之后的问题与之前求差：新引入的错误
    return newRefErrors(vecBefore, fnGate(checkNodeRefs(flowAfter, registry)));
}

// 20261031 ZJH 整份流程体检，strOnly 非空时只查这一个节点持有的引用
QVector<RefIssue> checkNodeRefs(const Flow& flow, const ToolRegistry& registry, const QString& strOnly) {
    Checker checker(flow, registry);  // 20261031 ZJH 体检器，持有流程与注册表
    for (const FlowNode& node : flow.nodes) {  // 20261031 ZJH 逐个节点
        if (!strOnly.isEmpty() && node.strName != strOnly) continue;   // 只查这一个节点
        checker.checkNode(node);   // 20261031 ZJH 查这个节点持有的引用
    }
    checker.checkGates(strOnly);   // 20260927 ZJH ④：条件跳过的几条（要看整条流程的支配关系，逐节点查不出来）
    checker.checkBaseChannel(strOnly);   // 20260928 ZJH ⑤a：基准只量第一个（隐式通道，要沿首前驱链往上找）
    checker.checkInstanceRegions(strOnly);   // 20260928 ZJH ⑤b：逐个检测区的问题
    checker.checkCavities(strOnly);          // 20260928 ZJH ⑤b P5c：固定穴位与体量的提醒
    return checker.vecOut;                   // 20261031 ZJH 交回全部问题
}

// 20261031 ZJH 给人看的一整句：持有者、参数中文名与文案
QString describeRefIssue(const RefIssue& issue, const Flow& flow, const ToolRegistry& registry) {
    QString strLabel = issue.strKey;   // 参数中文名：规格里有就用它
    // 20261031 ZJH 持有者在流程里
    if (const FlowNode* pNode = flow.node(issue.strNode)) {
        // 20261031 ZJH 在它的规格里找这个参数
        if (const abi::ParamSpec* pSpec = specOf(registry.paramSpecs(pNode->strType), issue.strKey)) {
            if (!pSpec->strLabel.isEmpty()) strLabel = abi::toolText(pSpec->strLabel);   // 20260930 ZJH P6h：参数名按界面语言
        }
    }
    // 20261031 ZJH 拼成「持有者」参数名：文案
    return QCoreApplication::translate("NodeRefCheck", "「%1」%2：%3").arg(issue.strNode, strLabel, issue.strText);
}

// 20261031 ZJH 装载留痕：一个工位的全部引用问题，一条一行
QStringList refIssueLogLines(const QString& strStation, const Flow& flow, const ToolRegistry& registry) {
    QStringList lst;  // 20261031 ZJH 日志行
    for (const RefIssue& issue : checkNodeRefs(flow, registry)) {  // 20261031 ZJH 逐条问题
        // 20261031 ZJH 工位、描述与级别拼一行
        lst << QStringLiteral("%1：%2（%3）").arg(strStation, describeRefIssue(issue, flow, registry),
                                                   issue.level == RefIssueLevel::Error ? QStringLiteral("错误") : QStringLiteral("提醒"));
    }
    return lst;  // 20261031 ZJH 交回日志行
}

// 20261031 ZJH 问题的身份：持有者、键、种类、目标与出问题的那一项
QString refIssueIdentity(const RefIssue& issue) {
    // 20260927 ZJH ② 复查 R2（K3）：末尾加出问题的那一项（没有目标的写法问题才有），同键不同坏项身份分得开
    return QStringLiteral("%1|%2|%3|%4|%5|%6")
        .arg(issue.strNode, issue.strKey)
        .arg(static_cast<int>(issue.code))
        .arg(issue.strTargetNode, issue.strTargetField, issue.strItem);
}

// 20261031 ZJH 新引入的错误：之后的错误里，之前没有同一身份错误的那些
QVector<RefIssue> newRefErrors(const QVector<RefIssue>& vecBefore, const QVector<RefIssue>& vecAfter) {
    QSet<QString> setBeforeErr;   // 之前就是错误的身份（提示不收）
    for (const RefIssue& issue : vecBefore) {  // 20261031 ZJH 收齐之前的错误身份
        if (issue.level == RefIssueLevel::Error) setBeforeErr.insert(refIssueIdentity(issue));  // 20261031 ZJH 只收错误，提示不当底
    }
    QVector<RefIssue> vecOut;                  // 20261031 ZJH 新引入的错误
    for (const RefIssue& issue : vecAfter) {   // 20261031 ZJH 逐条之后的问题
        if (issue.level != RefIssueLevel::Error) continue;                    // 提示不拦
        if (setBeforeErr.contains(refIssueIdentity(issue))) continue;          // 原来就是这条错误：不算新引入
        vecOut.push_back(issue);               // 20261031 ZJH 新引入的错误
    }
    return vecOut;   // 新引入的错误（含提示升成错误的）
}

// 20261031 ZJH 待应用流程相对方案现行流程新引入的引用错误
QVector<RefIssue> newRefErrorsAgainstLive(const Flow& flowLive, const NodeNameMap& mapLiveToCur, const Flow& flowToApply,
                                          const ToolRegistry& registry) {
    Flow flowBefore = flowLive;   // 方案现行流程的一份拷贝，改写成草稿名空间
    if (!mapLiveToCur.isEmpty()) {  // 20261031 ZJH 有改名映射才要改写
        for (FlowNode& node : flowBefore.nodes) {  // 20261031 ZJH 逐个节点
            // 引用按有效值改写（稀疏节点靠缺省读的也改到），与画布改名同一个函数；映射一次查完，连环改名不串
            rewriteNodeRefs(node.strType, node.params, mapLiveToCur, &registry);
            node.strName = mapLiveToCur.value(node.strName, node.strName);   // 节点名换成草稿名（没改过名的原样）
        }
        for (FlowEdge& edge : flowBefore.edges) {  // 20261031 ZJH 逐条连线
            edge.strFrom = mapLiveToCur.value(edge.strFrom, edge.strFrom);   // 连线两端也换
            edge.strTo = mapLiveToCur.value(edge.strTo, edge.strTo);         // 20261031 ZJH 终点也换
        }
    }
    return newRefErrors(checkNodeRefs(flowBefore, registry), checkNodeRefs(flowToApply, registry));   // 同一名字空间里比
}

}   // namespace quartz::vision
