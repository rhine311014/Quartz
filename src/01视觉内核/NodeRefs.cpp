// 20260925 ZJH A3b：见 NodeRefs.h 头注
#include "NodeRefs.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <functional>

namespace quartz::vision {

namespace {

// 20260925 ZJH 「名.字段」里把名换掉。名与字段按**最后一个点**切：字段是简单标识符，不含点；
// 名映射里没有就原样返回。整词比较——「卡尺阵列.width」的名是「卡尺阵列」，与「卡尺」不相等，碰不到
QString renameFieldRef(const QString& strRef, const NodeNameMap& mapName) {
    const QString strTrim = strRef.trimmed();
    const int nDot = strTrim.lastIndexOf(QLatin1Char('.'));
    if (nDot <= 0) return strRef;                    // 不是「名.字段」这个形状（例如规则右边填的是数字）：不动
    const QString strName = strTrim.left(nDot);
    const auto it = mapName.constFind(strName);
    if (it == mapName.cend()) return strRef;
    return it.value() + strTrim.mid(nDot);           // 新名 + 「.字段」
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
        static const QRegularExpression s_re(QStringLiteral("\\{([^{}]+)\\}"));
        QString strOut;
        qsizetype nLast = 0;
        bool bChanged = false;
        auto itMatch = s_re.globalMatch(strValue);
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
    };
    return s_vec;
}

QStringList rewriteNodeRefs(const QString& strType, abi::ParamSet& params, const NodeNameMap& mapName) {
    QStringList lstChanged;
    if (mapName.isEmpty()) return lstChanged;
    for (const NodeRefSlot& slot : nodeRefSlots()) {
        if (!slot.strType.isEmpty() && slot.strType != strType) continue;   // 这个键不属于这个算子
        if (!params.contains(slot.strKey)) continue;
        const QString strOld = params.value(slot.strKey).toString();
        const QString strNew = rewriteOne(slot.format, strOld, mapName);
        if (strNew == strOld) continue;
        params.set(slot.strKey, strNew);
        lstChanged << slot.strKey;
    }
    return lstChanged;
}

QStringList nodesReferencing(const Flow& flow, const QString& strName) {
    // 20260925 ZJH 复用改写的解析：把 strName 映射成一个不可能是节点名的哨兵，看谁的参数"会被改"——
    // 解析规则只写一份，查引用与改引用永远是同一个判据
    const NodeNameMap mapProbe{{strName, QStringLiteral("\x01probe")}};
    QStringList lst;
    for (const FlowNode& n : flow.nodes) {
        if (n.strName == strName) continue;   // 自己引用自己不算（也不该发生）
        abi::ParamSet params = n.params;
        if (!rewriteNodeRefs(n.strType, params, mapProbe).isEmpty()) lst << n.strName;
    }
    return lst;
}

QString renamedResultKey(const QString& strKey, const QString& strOld, const QString& strNew) {
    const int nDot = strKey.lastIndexOf(QLatin1Char('.'));   // 字段不含点：最后一个点左边整段是节点名
    // 20260926 ZJH 没有点、点在最前（没有节点名）、或节点名不是整词等于旧名：不是这个节点的键
    if (nDot <= 0 || QStringView(strKey).left(nDot) != strOld) return QString();
    return strNew + strKey.mid(nDot);   // 新名 + 「.字段」
}

}   // namespace quartz::vision
