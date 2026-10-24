// 20260925 ZJH A3b：见 NodeRefs.h 头注
#include "NodeRefs.h"

#include "Expr.h"           // 20260929 ZJH P5c：计算节点规则里的引用（抽取、改名；文字里的花括号不算）
#include "ToolRegistry.h"   // 20260927 ZJH ②：有效值要取规格缺省
#include "CheckItem.h"      // 20261012 ZJH Q5 评审 A-5：abi::kFieldBase（会发基准 = 输出声明里有 base）

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <functional>

namespace quartz::vision {

namespace {

// 20260927 ZJH ②：「名.字段」按**最后一个点**切成名与字段（字段是简单标识符，不含点；节点名可以带点）。
// 不是这个形状（没有点、点在最前）返回 false。改写（renameFieldRef）与列出（refsIn）共用这一处，两边判得永远一样
bool splitFieldRef(const QString& strRef, QString* pName, QString* pField) {
    const QString strTrim = strRef.trimmed();
    const qsizetype nDot = strTrim.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点的位置（字段名不含点）
    if (nDot <= 0) return false;                     // 不是「名.字段」这个形状（例如规则右边填的是数字「12」）
    if (pName) *pName = strTrim.left(nDot);
    if (pField) *pField = strTrim.mid(nDot + 1);
    return true;
}

// 20260925 ZJH 发送结果模板里的 {…} 占位符。改写与列出共用这一个正则
const QRegularExpression& templateRe() {
    // 20260927 ZJH ② 复查 C7：与运行期 expandSendTemplate 同一个正则（[^{}]*）——空占位符「{}」运行期也算一个，查和跑必须看到同一批
    static const QRegularExpression s_re(QStringLiteral("\\{([^{}]*)\\}"));
    return s_re;
}

// 20260925 ZJH 「名.字段」里把名换掉。名与字段按**最后一个点**切：字段是简单标识符，不含点；
// 名映射里没有就原样返回。整词比较——「卡尺阵列.width」的名是「卡尺阵列」，与「卡尺」不相等，碰不到
QString renameFieldRef(const QString& strRef, const NodeNameMap& mapName) {
    QString strName;
    if (!splitFieldRef(strRef, &strName, nullptr)) return strRef;   // 不是「名.字段」这个形状（例如规则右边填的是数字）：不动
    const auto it = mapName.constFind(strName);
    if (it == mapName.cend()) return strRef;
    const QString strTrim = strRef.trimmed();
    return it.value() + strTrim.mid(strTrim.lastIndexOf(QLatin1Char('.')));   // 新名 + 「.字段」
}

// 20260925 ZJH 按分隔符拆开逐项改写；**一项都没变就返回原串**——不能因为拆了又拼把空白"规范化"掉，
// 那会让一个没被引用的节点也被当成"参数改过"
QString rewriteList(const QString& strValue, QChar chSep, const std::function<QString(const QString&)>& fnOne) {
    QStringList lst = strValue.split(chSep);
    bool bChanged = false;
    for (QString& s : lst) {
        const QString strNew = fnOne(s);
        if (strNew != s) { s = strNew; bChanged = true; }
    }
    return bChanged ? lst.join(chSep) : strValue;
}

QString rewriteOne(NodeRefFormat format, const QString& strValue, const NodeNameMap& mapName) {
    switch (format) {
    case NodeRefFormat::FieldRef:
        return renameFieldRef(strValue, mapName);
    case NodeRefFormat::FieldRefList:
        return rewriteList(strValue, QLatin1Char(','), [&](const QString& s) { return renameFieldRef(s, mapName); });
    case NodeRefFormat::BareName: {
        const auto it = mapName.constFind(strValue.trimmed());
        return it == mapName.cend() ? strValue : it.value();
    }
    case NodeRefFormat::NameList:
        return rewriteList(strValue, QLatin1Char(';'), [&](const QString& s) {
            const auto it = mapName.constFind(s.trimmed());
            return it == mapName.cend() ? s : it.value();
        });
    case NodeRefFormat::Template: {
        // 20260925 ZJH {名.字段} 逐个改；内建占位符 {station} {seq} {partNo} {result} 没有点号，renameFieldRef 原样返回
        QString strOut;
        qsizetype nLast = 0;
        bool bChanged = false;
        auto itMatch = templateRe().globalMatch(strValue);
        while (itMatch.hasNext()) {
            const QRegularExpressionMatch m = itMatch.next();
            const QString strInner = m.captured(1);
            const QString strNew = renameFieldRef(strInner, mapName);
            strOut += strValue.mid(nLast, m.capturedStart(0) - nLast);
            strOut += QLatin1Char('{') + strNew + QLatin1Char('}');
            nLast = m.capturedEnd(0);
            if (strNew != strInner) bChanged = true;
        }
        if (!bChanged) return strValue;
        strOut += strValue.mid(nLast);
        return strOut;
    }
    case NodeRefFormat::JsonRowsKey: {
        // 20260925 ZJH 解析不了（用户手敲坏了）就原样返回：这里不是校验 JSON 的地方，算子自己会报
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray()) return strValue;
        QJsonArray arr = doc.array();
        bool bChanged = false;
        for (qsizetype i = 0; i < arr.size(); ++i) {
            QJsonObject o = arr[i].toObject();
            const QString strKey = o.value(QStringLiteral("key")).toString();
            const QString strNew = renameFieldRef(strKey, mapName);
            if (strNew != strKey) { o.insert(QStringLiteral("key"), strNew); arr[i] = o; bChanged = true; }
        }
        // 没变就原串返回：重新序列化会改掉用户原来的空白与键顺序，看起来像是"改过"
        return bChanged ? QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)) : strValue;
    }
    case NodeRefFormat::JsonRowsExpr: {
        // 20260929 ZJH P5c：同分配表——解析不了原样返回；每行 expr 交表达式引擎改（只改引用里的节点名，整词；文字里的花括号不碰）；没变原串返回
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray()) return strValue;
        QJsonArray arr = doc.array();
        bool bChanged = false;
        const auto fnRename = [&mapName](const QString& strNode) {
            const auto it = mapName.constFind(strNode);
            return it == mapName.cend() ? strNode : it.value();
        };
        for (qsizetype i = 0; i < arr.size(); ++i) {
            QJsonObject o = arr[i].toObject();
            const QString strExpr = o.value(QStringLiteral("expr")).toString();
            const QString strNew = expr::renameReferences(strExpr, fnRename);
            if (strNew != strExpr) { o.insert(QStringLiteral("expr"), strNew); arr[i] = o; bChanged = true; }
        }
        return bChanged ? QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)) : strValue;
    }
    }
    return strValue;
}

}   // namespace

const QVector<NodeRefSlot>& nodeRefSlots() {
    // 20260925 ZJH 类型名取各算子的 staticTypeName()（这里写字面量：01视觉内核不依赖算子插件）
    static const QVector<NodeRefSlot> s_vec = {
        {QString(), QStringLiteral("imageFrom"), NodeRefFormat::FieldRefList},    // 所有吃图的算子；景深融合/光度立体是多键
        {QString(), QStringLiteral("imageFromB"), NodeRefFormat::FieldRefList},   // 图像运算的第二张图
        {QStringLiteral("GeoCalc"), QStringLiteral("nodeA"), NodeRefFormat::BareName},
        {QStringLiteral("GeoCalc"), QStringLiteral("nodeB"), NodeRefFormat::BareName},
        {QStringLiteral("Fixture"), QStringLiteral("nodeA"), NodeRefFormat::BareName},
        {QStringLiteral("Fixture"), QStringLiteral("nodeB"), NodeRefFormat::BareName},
        {QStringLiteral("PixelToPhysical"), QStringLiteral("nodeA"), NodeRefFormat::BareName},
        {QStringLiteral("PixelToPhysical"), QStringLiteral("nodeB"), NodeRefFormat::BareName},
        {QStringLiteral("Judge"), QStringLiteral("useNodes"), NodeRefFormat::NameList},
        // 判定规则 1~4 的左右字段（JudgeParams::key：rule%1Left / rule%1Right，kRules = 4）
        {QStringLiteral("Judge"), QStringLiteral("rule1Left"), NodeRefFormat::FieldRef},
        {QStringLiteral("Judge"), QStringLiteral("rule1Right"), NodeRefFormat::FieldRef},
        {QStringLiteral("Judge"), QStringLiteral("rule2Left"), NodeRefFormat::FieldRef},
        {QStringLiteral("Judge"), QStringLiteral("rule2Right"), NodeRefFormat::FieldRef},
        {QStringLiteral("Judge"), QStringLiteral("rule3Left"), NodeRefFormat::FieldRef},
        {QStringLiteral("Judge"), QStringLiteral("rule3Right"), NodeRefFormat::FieldRef},
        {QStringLiteral("Judge"), QStringLiteral("rule4Left"), NodeRefFormat::FieldRef},
        {QStringLiteral("Judge"), QStringLiteral("rule4Right"), NodeRefFormat::FieldRef},
        {QStringLiteral("SendResult"), QStringLiteral("template"), NodeRefFormat::Template},
        {QStringLiteral("PlcWrite"), QStringLiteral("rows"), NodeRefFormat::JsonRowsKey},
        {QStringLiteral("Calc"), QStringLiteral("rules"), NodeRefFormat::JsonRowsExpr},   // 20260929 ZJH P5c：计算节点的规则
        // 20260927 ZJH ④ 条件跳过：条件节点的条件源「节点.字段」（改名同步、「选…」按钮、引擎的条件源检查都靠这一行）
        {QStringLiteral("Condition"), QStringLiteral("source"), NodeRefFormat::FieldRef},
        // 20261021 ZJH Q16a-P3：点集拟合读上游节点的 rows / cols（裸节点名）；Q16a-P4：数据历史读一个「节点.字段」
        {QStringLiteral("FitPoints"), QStringLiteral("pointsFrom"), NodeRefFormat::BareName},
        {QStringLiteral("DataHistory"), QStringLiteral("valueFrom"), NodeRefFormat::FieldRef},
    };
    return s_vec;
}

bool refSlotActive(const abi::ParamSpec& spec, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& params) {
    if (spec.strDependKey.isEmpty() || spec.lstShowWhen.isEmpty()) return true;   // 没声明依赖：一直显示、一直读
    QString strDep;   // 依赖键的有效值：写了取写的，没写取规格缺省
    if (params.contains(spec.strDependKey)) {
        strDep = params.value(spec.strDependKey).toString();
    } else {
        for (const abi::ParamSpec& s : vecSpecs) {
            if (s.strKey == spec.strDependKey) { strDep = s.varDefault.toString(); break; }
        }
    }
    for (const QVariant& v : spec.lstShowWhen) {
        if (v.toString() == strDep) return true;   // 依赖键的值在显示条件里：这个槽用着
    }
    return false;   // 面板藏起来的槽运行期也不读
}

QVector<NodeRefHit> referencedTargets(const QString& strType, const abi::ParamSet& params, const QVector<abi::ParamSpec>& vecSpecs) {
    // 20260927 ZJH 先按规格把没写的键补成缺省（有效值口径），再交给 effectiveRefValue——去模糊空 imageFrom 的回退也在那里，一处定
    abi::ParamSet filled = params;
    for (const abi::ParamSpec& s : vecSpecs) {
        if (!filled.contains(s.strKey)) filled.set(s.strKey, s.varDefault);
    }
    QVector<NodeRefHit> vecHits;   // 20260928 ZJH ⑤b：逐项保留槽位键、格式与字段（不去重：同一节点经两个槽引用要分别看）
    for (const NodeRefSlot& slot : refSlotsFor(strType)) {
        const abi::ParamSpec* pSpec = nullptr;
        for (const abi::ParamSpec& s : vecSpecs) {
            if (s.strKey == slot.strKey) { pSpec = &s; break; }
        }
        if (!pSpec) continue;                                    // 这个算子没有这个键（不吃图的算子没有 imageFrom）
        if (!refSlotActive(*pSpec, vecSpecs, filled)) continue;  // 面板藏起来的槽（位置修正「单点」下的 nodeB）运行期不读
        const QString strValue = effectiveRefValue(strType, filled, slot.strKey, nullptr);
        for (const NodeRefTarget& t : refsIn(slot.format, strValue)) vecHits.push_back({slot.strKey, slot.format, t});
    }
    return vecHits;   // 按槽位顺序
}

QStringList referencedNodes(const QString& strType, const abi::ParamSet& params, const QVector<abi::ParamSpec>& vecSpecs) {
    // 20260928 ZJH ⑤b：改成 referencedTargets 去重后的节点名——两处口径不许分叉（汇合检查与逐个检测区用的是同一份引用）
    QStringList lst;   // 被引用的节点名，去重，按槽位顺序
    for (const NodeRefHit& hit : referencedTargets(strType, params, vecSpecs)) {
        if (!lst.contains(hit.target.strNode)) lst << hit.target.strNode;
    }
    return lst;
}

QString effectiveRefValue(const QString& strType, const abi::ParamSet& params, const QString& strKey, const ToolRegistry* pRegistry) {
    QString strValue;
    if (params.contains(strKey)) {
        strValue = params.value(strKey).toString();   // 写了：取写的
    } else if (pRegistry) {
        for (const abi::ParamSpec& spec : pRegistry->paramSpecs(strType)) {
            if (spec.strKey == strKey) { strValue = spec.varDefault.toString(); break; }   // 没写：规格缺省（与算子缺键时的回退同一口径）
        }
    }
    // 20260927 ZJH 去模糊的 imageFrom 空串 = 读「图像源.image」（DeblurParams 的回退），与算子同口径
    if (strValue.isEmpty() && strKey == QLatin1String("imageFrom") && strType == QLatin1String("Deblur")) strValue = QStringLiteral("图像源.image");
    return strValue;
}

QStringList rewriteNodeRefs(const QString& strType, abi::ParamSet& params, const NodeNameMap& mapName, const ToolRegistry* pRegistry) {
    QStringList lstChanged;
    if (mapName.isEmpty()) return lstChanged;
    for (const NodeRefSlot& slot : nodeRefSlots()) {
        if (!slot.strType.isEmpty() && slot.strType != strType) continue;   // 这个键不属于这个算子
        // 20260927 ZJH ②：没写的键——不带注册表时照旧跳过；带注册表时按有效值（规格缺省）改，碰到了才写成显式键
        if (!params.contains(slot.strKey) && !pRegistry) continue;
        const QString strOld = effectiveRefValue(strType, params, slot.strKey, pRegistry);
        if (strOld.isEmpty()) continue;   // 没有可改的引用
        const QString strNew = rewriteOne(slot.format, strOld, mapName);
        if (strNew == strOld) continue;
        params.set(slot.strKey, strNew);
        lstChanged << slot.strKey;
    }
    return lstChanged;
}

QStringList nodesReferencing(const Flow& flow, const QString& strName, const ToolRegistry* pRegistry) {
    // 20260925 ZJH 复用改写的解析：把 strName 映射成一个不可能是节点名的哨兵，看谁的参数"会被改"——
    // 解析规则只写一份，查引用与改引用永远是同一个判据
    const NodeNameMap mapProbe{{strName, QStringLiteral("\x01probe")}};
    QStringList lst;
    for (const FlowNode& n : flow.nodes) {
        if (n.strName == strName) continue;   // 自己引用自己不算（也不该发生）
        abi::ParamSet params = n.params;
        if (!rewriteNodeRefs(n.strType, params, mapProbe, pRegistry).isEmpty()) lst << n.strName;
    }
    return lst;
}

QVector<NodeRefTarget> refsIn(NodeRefFormat format, const QString& strValue) {
    QVector<NodeRefTarget> vec;   // 按值里出现的先后
    // 一项「名.字段」：是这个形状才收
    const auto fnField = [&vec](const QString& strItem) {
        NodeRefTarget t;
        if (splitFieldRef(strItem, &t.strNode, &t.strField)) vec.push_back(t);
    };
    // 一项整节点名：去空白后非空才收
    const auto fnName = [&vec](const QString& strItem) {
        const QString strName = strItem.trimmed();
        if (!strName.isEmpty()) vec.push_back(NodeRefTarget{strName, QString()});
    };
    switch (format) {
    case NodeRefFormat::FieldRef:
        fnField(strValue);   // 单个「名.字段」
        break;
    case NodeRefFormat::FieldRefList:
        for (const QString& s : strValue.split(QLatin1Char(','))) fnField(s);   // 多键输入图：逗号分隔，与改写同一分隔符
        break;
    case NodeRefFormat::BareName:
        fnName(strValue);   // 整个值就是一个节点名
        break;
    case NodeRefFormat::NameList:
        for (const QString& s : strValue.split(QLatin1Char(';'))) fnName(s);    // 判定 useNodes：分号分隔
        break;
    case NodeRefFormat::Template: {
        auto itMatch = templateRe().globalMatch(strValue);
        while (itMatch.hasNext()) fnField(itMatch.next().captured(1));   // 内建占位符没有点号，fnField 天然跳过
        break;
    }
    case NodeRefFormat::JsonRowsKey: {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray()) break;   // 解析不了：不在这里报（算子自己会报）
        for (const QJsonValue& v : doc.array()) fnField(v.toObject().value(QStringLiteral("key")).toString());
        break;
    }
    case NodeRefFormat::JsonRowsExpr: {
        // 20260929 ZJH P5c：每行 expr 里的引用，按出现先后（文字里的花括号不算）；解析不了不在这里报（算子与体检会报）
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray()) break;
        for (const QJsonValue& v : doc.array()) {
            for (const expr::Reference& r : expr::referencesIn(v.toObject().value(QStringLiteral("expr")).toString()))
                vec.push_back(NodeRefTarget{r.strNode, r.strField});
        }
        break;
    }
    }
    return vec;
}

QStringList refItemsIn(NodeRefFormat format, const QString& strValue) {
    QStringList lst;   // 去首尾空白、非空的原始项
    const auto fnAdd = [&lst](const QString& s) {
        const QString t = s.trimmed();
        if (!t.isEmpty()) lst << t;
    };
    switch (format) {
    case NodeRefFormat::FieldRef:
    case NodeRefFormat::BareName:
        fnAdd(strValue);   // 整个值一项
        break;
    case NodeRefFormat::FieldRefList:
        for (const QString& s : strValue.split(QLatin1Char(','))) fnAdd(s);
        break;
    case NodeRefFormat::NameList:
        for (const QString& s : strValue.split(QLatin1Char(';'))) fnAdd(s);
        break;
    case NodeRefFormat::Template: {
        auto itMatch = templateRe().globalMatch(strValue);
        // 内建占位符也在里面，由调用方分辨。20260927 ZJH ② 复查 C7：空占位符去空白后也留一项（空串），交给体检报
        while (itMatch.hasNext()) lst << itMatch.next().captured(1).trimmed();
        break;
    }
    case NodeRefFormat::JsonRowsKey: {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray()) break;   // 表坏了另有检查，这里不拆
        for (const QJsonValue& v : doc.array()) fnAdd(v.toObject().value(QStringLiteral("key")).toString());
        break;
    }
    case NodeRefFormat::JsonRowsExpr: {
        // 20260929 ZJH P5c：每处引用一项「节点.字段」（规范写法：去了花括号里的空白）
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray()) break;   // 表坏了另有检查，这里不拆
        for (const QJsonValue& v : doc.array()) {
            for (const expr::Reference& r : expr::referencesIn(v.toObject().value(QStringLiteral("expr")).toString())) lst << r.strKey;
        }
        break;
    }
    }
    return lst;
}

QVector<NodeRefSlot> refSlotsFor(const QString& strType) {
    QVector<NodeRefSlot> vec;
    for (const NodeRefSlot& slot : nodeRefSlots()) {
        if (slot.strType.isEmpty() || slot.strType == strType) vec.push_back(slot);   // 类型为空 = 所有类型都有
    }
    return vec;
}

bool isConnectionFormat(NodeRefFormat format) {
    // 20261024 ZJH P2-a5：整个值就是引用的四种（工作区的连线页签认的也是这四种）；模板 / 整表里夹着引用的不算
    return format == NodeRefFormat::FieldRefList || format == NodeRefFormat::FieldRef || format == NodeRefFormat::BareName || format == NodeRefFormat::NameList;
}

QStringList connectionKeysFor(const QString& strType) {
    QStringList lst;   // 20261024 ZJH 结果（登记表顺序）
    for (const NodeRefSlot& slot : refSlotsFor(strType)) {   // 20261024 ZJH 这个类型的引用槽
        if (isConnectionFormat(slot.format) && !lst.contains(slot.strKey)) lst << slot.strKey;   // 20261024 ZJH 连线：收下
    }
    return lst;   // 20261024 ZJH 交回
}

QString renamedResultKey(const QString& strKey, const QString& strOld, const QString& strNew) {
    const qsizetype nDot = strKey.lastIndexOf(QLatin1Char('.'));   // 字段不含点：最后一个点左边整段是节点名
    // 20260926 ZJH 没有点、点在最前（没有节点名）、或节点名不是整词等于旧名：不是这个节点的键
    if (nDot <= 0 || QStringView(strKey).left(nDot) != strOld) return QString();
    return strNew + strKey.mid(nDot);   // 新名 + 「.字段」
}

const QVector<BaseFollowSpec>& baseFollowerSpecs() {
    // 20260928 ZJH ⑤a：类型名写字面量（01视觉内核不依赖算子插件，与 nodeRefSlots 同）。条件照各算子 run() 里读 ctx.hoBase 的分支登记——
    // 三个评审一致点名：只按类型登记会误报（形状匹配缺省整幅图搜索，根本不看基准）
    static const QVector<BaseFollowSpec> s_vec = {
        {QStringLiteral("ShapeMatch"), QStringLiteral("searchMode"), {QStringLiteral("roi")}},          // 只在「指定区域」搜索时框跟随基准（二级精定位）
        {QStringLiteral("DeformableMatch"), QStringLiteral("searchMode"), {QStringLiteral("roi")}},     // 同上
        {QStringLiteral("NccMatch"), QStringLiteral("searchMode"), {QStringLiteral("roi")}},            // 20260928 ZJH HALCON 优化段 2：NCC 新增搜索区，同上
        {QStringLiteral("NccMatch"), QStringLiteral("cavities"), {}},                                   // 20260928 ZJH ⑤b P5b：示教了穴位时穴位跟随基准（R9）；与「搜索区」那条任一满足就读
        {QStringLiteral("ShapeMatch"), QStringLiteral("cavities"), {}},                                 // 20260928 ZJH ⑤b P5b：同上（与「指定区域」那条任一满足就读）
        {QStringLiteral("DeformableMatch"), QStringLiteral("cavities"), {}},                            // 同上
        {QStringLiteral("VariationCompare"), QStringLiteral("alignByBase"), {QStringLiteral("true")}},  // 只在「按基准摆正」时
        {QStringLiteral("Caliper"), QString(), {}},
        {QStringLiteral("FindCircle"), QString(), {}},
        {QStringLiteral("Blob"), QString(), {}},
        {QStringLiteral("Gray"), QString(), {}},
        {QStringLiteral("FitLine"), QString(), {}},
        {QStringLiteral("BarCode"), QString(), {}},
        {QStringLiteral("DataCode"), QString(), {}},
        {QStringLiteral("Ocr"), QString(), {}},
        {QStringLiteral("ColorRecognize"), QString(), {}},   // 20261021 ZJH Q16c：颜色识别的识别框跟随基准（同读码 / OCR 的 rect1）
        {QStringLiteral("Rectify"), QString(), {}},          // 摆正 / 极坐标 / 裁切三种模式都读
        {QStringLiteral("FindEllipse"), QString(), {}},
        {QStringLiteral("FindRect"), QString(), {}},
        {QStringLiteral("FindCorner"), QString(), {}},
        {QStringLiteral("CaliperArray"), QString(), {}},
        {QStringLiteral("ContourDefect"), QString(), {}},
        {QStringLiteral("ImageQuality"), QString(), {}},
        {QStringLiteral("SurfaceTexture"), QString(), {}},
        {QStringLiteral("ScratchLines"), QString(), {}},
        {QStringLiteral("TrendEdge"), QString(), {}},   // 20260930 ZJH P8a：路径跟随基准（同卡尺阵列）
        // 20260930 ZJH P7（裁定 P7-g）：深度学习节点只在「检测区域 = 矩形」时读基准（框跟着件摆正后裁）；全图不读，也就不进逐个检测区、只跑一次
        {QStringLiteral("DlClassify"), QStringLiteral("region"), {QStringLiteral("rect")}},
        {QStringLiteral("DlAnomaly"), QStringLiteral("region"), {QStringLiteral("rect")}},
        {QStringLiteral("DlSegment"), QStringLiteral("region"), {QStringLiteral("rect")}},
    };
    return s_vec;
}

bool followsBase(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    // 20260928 ZJH ⑤b P5b：同一类型可以登记多条，任一条满足就读（原先第一条就定了）
    for (const BaseFollowSpec& spec : baseFollowerSpecs()) {
        if (spec.strType != strType) continue;
        if (spec.strDependKey.isEmpty()) return true;   // 无条件跟随
        const QString strValue = effectiveRefValue(strType, params, spec.strDependKey, pRegistry).trimmed();   // 依赖键的有效值
        const bool bHit = spec.lstWhen.isEmpty() ? (!strValue.isEmpty() && strValue != QLatin1String("[]"))   // 有内容就读（cavities）
                                                 : spec.lstWhen.contains(strValue);                            // 有效值在取值集里才读
        if (bHit) return true;
    }
    return false;   // 没登记 / 条件都不满足：不读基准
}

bool isMultiInstanceSource(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry, int* pnMax) {
    if (strType != QLatin1String("ShapeMatch") && strType != QLatin1String("NccMatch") && strType != QLatin1String("DeformableMatch")) return false;
    bool bOk = false;
    const int nMax = effectiveRefValue(strType, params, QStringLiteral("numMatches"), pRegistry).trimmed().toInt(&bOk);
    if (!bOk) return false;   // 读不出有效值：不下结论
    if (pnMax) *pnMax = nMax;
    return nMax != 1;         // 灰度 / 形变的 0 = 找全部（形变描述符档会把 0 钳成 1，那一档多报一条提醒，可接受）
}

QString baseProducerOf(const Flow& flow, const ToolRegistry& registry, const QString& strNode) {
    QSet<QString> setSeen;   // 20261012 ZJH 环保护（草稿理论上无环，宁可返回空也不在界面线程里转死）
    QStringList lstPred = flow.predecessors(strNode);
    QString strCur = lstPred.isEmpty() ? QString() : lstPred.first();   // 20261012 ZJH 从首前驱开始往上
    while (!strCur.isEmpty() && !setSeen.contains(strCur)) {
        setSeen.insert(strCur);
        const FlowNode* p = flow.node(strCur);
        if (!p) return QString();   // 20261012 ZJH 断链（不会发生）
        if (p->bEnabled && registry.has(p->strType)) {   // 20261012 ZJH 停用的只接力，不发
            for (const abi::FieldDesc& fd : registry.outputFields(p->strType)) {
                if (fd.strName == QLatin1String(abi::kFieldBase)) return strCur;   // 20261012 ZJH 它发基准
            }
        }
        lstPred = flow.predecessors(strCur);
        strCur = lstPred.isEmpty() ? QString() : lstPred.first();
    }
    return QString();   // 20261012 ZJH 到根了：一路没有发基准的
}

}   // namespace quartz::vision
