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
    const QString strTrim = strRef.trimmed();                       // 20261031 ZJH 去掉首尾空白再切
    const qsizetype nDot = strTrim.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点的位置（字段名不含点）
    if (nDot <= 0) return false;                     // 不是「名.字段」这个形状（例如规则右边填的是数字「12」）
    if (pName) *pName = strTrim.left(nDot);          // 20261031 ZJH 点左边整段是节点名
    if (pField) *pField = strTrim.mid(nDot + 1);     // 20261031 ZJH 点右边是字段名
    return true;  // 20261031 ZJH 是「名.字段」形状
}

// 20260925 ZJH 发送结果模板里的 {…} 占位符。改写与列出共用这一个正则
const QRegularExpression& templateRe() {
    // 20260927 ZJH ② 复查 C7：与运行期 expandSendTemplate 同一个正则（[^{}]*）——空占位符「{}」运行期也算一个，查和跑必须看到同一批
    static const QRegularExpression s_re(QStringLiteral("\\{([^{}]*)\\}"));
    return s_re;  // 20261031 ZJH 交回进程内唯一的正则
}

// 20260925 ZJH 「名.字段」里把名换掉。名与字段按**最后一个点**切：字段是简单标识符，不含点；
// 名映射里没有就原样返回。整词比较——「卡尺阵列.width」的名是「卡尺阵列」，与「卡尺」不相等，碰不到
QString renameFieldRef(const QString& strRef, const NodeNameMap& mapName) {
    QString strName;  // 20261031 ZJH 切出来的节点名
    if (!splitFieldRef(strRef, &strName, nullptr)) return strRef;   // 不是「名.字段」这个形状（例如规则右边填的是数字）：不动
    const auto it = mapName.constFind(strName);                     // 20261031 ZJH 在改名映射里找这个名
    if (it == mapName.cend()) return strRef;                        // 20261031 ZJH 映射里没有：原样
    const QString strTrim = strRef.trimmed();                       // 20261031 ZJH 去掉首尾空白后的原文
    return it.value() + strTrim.mid(strTrim.lastIndexOf(QLatin1Char('.')));   // 新名 + 「.字段」
}

// 20260925 ZJH 按分隔符拆开逐项改写；**一项都没变就返回原串**——不能因为拆了又拼把空白"规范化"掉，
// 那会让一个没被引用的节点也被当成"参数改过"
QString rewriteList(const QString& strValue, QChar chSep, const std::function<QString(const QString&)>& fnOne) {
    QStringList lst = strValue.split(chSep);  // 20261031 ZJH 按分隔符拆成各项
    bool bChanged = false;                    // 20261031 ZJH 有没有哪一项变了
    for (QString& s : lst) {                  // 20261031 ZJH 逐项改写
        const QString strNew = fnOne(s);      // 20261031 ZJH 这一项改写后的样子
        if (strNew != s) { s = strNew; bChanged = true; }  // 20261031 ZJH 变了就换上并记下
    }
    return bChanged ? lst.join(chSep) : strValue;          // 20261031 ZJH 有变化才重新拼，否则交回原串
}

// 20261031 ZJH 按格式改写一个参数值里的引用，没变就交回原串
QString rewriteOne(NodeRefFormat format, const QString& strValue, const NodeNameMap& mapName) {
    switch (format) {  // 20261031 ZJH 按引用格式分支
    case NodeRefFormat::FieldRef:  // 20261031 ZJH 单个「名.字段」
        return renameFieldRef(strValue, mapName);  // 20261031 ZJH 换掉节点名
    case NodeRefFormat::FieldRefList:              // 20261031 ZJH 逗号分隔的多个「名.字段」
        // 20261031 ZJH 逐项按「名.字段」改写
        return rewriteList(strValue, QLatin1Char(','), [&](const QString& s) { return renameFieldRef(s, mapName); });
    case NodeRefFormat::BareName: {                // 20261031 ZJH 整个值就是一个节点名
        const auto it = mapName.constFind(strValue.trimmed());  // 20261031 ZJH 按去空白后的名字找映射
        return it == mapName.cend() ? strValue : it.value();    // 20261031 ZJH 映射里有就换成新名，否则原样
    }
    case NodeRefFormat::NameList:  // 20261031 ZJH 分号分隔的节点名列表
        // 20261031 ZJH 逐项按整节点名改写
        return rewriteList(strValue, QLatin1Char(';'), [&](const QString& s) {
            const auto it = mapName.constFind(s.trimmed());  // 20261031 ZJH 按去空白后的名字找映射
            return it == mapName.cend() ? s : it.value();    // 20261031 ZJH 有就换成新名，否则原样
        });
    case NodeRefFormat::Template: {  // 20261031 ZJH 发送模板里的占位符
        // 20260925 ZJH {名.字段} 逐个改；内建占位符 {station} {seq} {partNo} {result} 没有点号，renameFieldRef 原样返回
        QString strOut;
        qsizetype nLast = 0;         // 20261031 ZJH 上一处占位符结束的位置
        bool bChanged = false;       // 20261031 ZJH 有没有哪个占位符变了
        auto itMatch = templateRe().globalMatch(strValue);  // 20261031 ZJH 逐个找占位符
        while (itMatch.hasNext()) {  // 20261031 ZJH 还有下一处占位符
            const QRegularExpressionMatch m = itMatch.next();  // 20261031 ZJH 这一处匹配
            const QString strInner = m.captured(1);            // 20261031 ZJH 花括号里的内容
            const QString strNew = renameFieldRef(strInner, mapName);  // 20261031 ZJH 按「名.字段」改写
            strOut += strValue.mid(nLast, m.capturedStart(0) - nLast);  // 20261031 ZJH 先抄上一处到这一处之间的原文
            strOut += QLatin1Char('{') + strNew + QLatin1Char('}');     // 20261031 ZJH 再写改写后的占位符
            nLast = m.capturedEnd(0);  // 20261031 ZJH 记下这一处的结尾
            if (strNew != strInner) bChanged = true;                    // 20261031 ZJH 有变化就记下
        }
        if (!bChanged) return strValue;  // 20261031 ZJH 一个都没变：交回原串
        strOut += strValue.mid(nLast);   // 20261031 ZJH 抄上最后一处之后的原文
        return strOut;                   // 20261031 ZJH 交回改写后的模板
    }
    case NodeRefFormat::JsonRowsKey: {   // 20261031 ZJH PLC 写分配表：每行 key 是「名.字段」
        // 20260925 ZJH 解析不了（用户手敲坏了）就原样返回：这里不是校验 JSON 的地方，算子自己会报
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析整张表
        if (err.error != QJsonParseError::NoError || !doc.isArray()) return strValue;  // 20261031 ZJH 解析不了或不是数组：原样
        QJsonArray arr = doc.array();  // 20261031 ZJH 拷一份来改
        bool bChanged = false;         // 20261031 ZJH 有没有哪一行变了
        for (qsizetype i = 0; i < arr.size(); ++i) {  // 20261031 ZJH 逐行
            QJsonObject o = arr[i].toObject();        // 20261031 ZJH 这一行的对象
            const QString strKey = o.value(QStringLiteral("key")).toString();  // 20261031 ZJH 这一行的 key
            const QString strNew = renameFieldRef(strKey, mapName);            // 20261031 ZJH 按「名.字段」改写
            // 20261031 ZJH 变了就写回这一行并记下
            if (strNew != strKey) { o.insert(QStringLiteral("key"), strNew); arr[i] = o; bChanged = true; }
        }
        // 没变就原串返回：重新序列化会改掉用户原来的空白与键顺序，看起来像是"改过"
        return bChanged ? QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)) : strValue;
    }
    case NodeRefFormat::JsonRowsExpr: {  // 20261031 ZJH 计算节点的规则表：每行 expr 里有引用
        // 20260929 ZJH P5c：同分配表——解析不了原样返回；每行 expr 交表达式引擎改（只改引用里的节点名，整词；文字里的花括号不碰）；没变原串返回
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析整张表
        if (err.error != QJsonParseError::NoError || !doc.isArray()) return strValue;  // 20261031 ZJH 解析不了或不是数组：原样
        QJsonArray arr = doc.array();  // 20261031 ZJH 拷一份来改
        bool bChanged = false;         // 20261031 ZJH 有没有哪一行变了
        // 20261031 ZJH 给表达式引擎用的改名函数：映射里有就换，否则原样
        const auto fnRename = [&mapName](const QString& strNode) {
            const auto it = mapName.constFind(strNode);  // 20261031 ZJH 在映射里找
            return it == mapName.cend() ? strNode : it.value();  // 20261031 ZJH 有就换成新名
        };
        for (qsizetype i = 0; i < arr.size(); ++i) {             // 20261031 ZJH 逐行
            QJsonObject o = arr[i].toObject();                   // 20261031 ZJH 这一行的对象
            const QString strExpr = o.value(QStringLiteral("expr")).toString();  // 20261031 ZJH 这一行的表达式
            const QString strNew = expr::renameReferences(strExpr, fnRename);    // 20261031 ZJH 交表达式引擎改引用里的节点名
            // 20261031 ZJH 变了就写回这一行并记下
            if (strNew != strExpr) { o.insert(QStringLiteral("expr"), strNew); arr[i] = o; bChanged = true; }
        }
        // 20261031 ZJH 有变化才重新紧凑序列化，否则交回原串
        return bChanged ? QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)) : strValue;
    }
    }
    return strValue;  // 20261031 ZJH 未知格式：原样
}

}   // namespace

// 20261031 ZJH 全部引用槽登记表（进程内只建一次）
const QVector<NodeRefSlot>& nodeRefSlots() {
    // 20260925 ZJH 类型名取各算子的 staticTypeName()（这里写字面量：01视觉内核不依赖算子插件）
    static const QVector<NodeRefSlot> s_vec = {
        {QString(), QStringLiteral("imageFrom"), NodeRefFormat::FieldRefList},    // 所有吃图的算子；景深融合/光度立体是多键
        {QString(), QStringLiteral("imageFromB"), NodeRefFormat::FieldRefList},   // 图像运算的第二张图
        {QStringLiteral("GeoCalc"), QStringLiteral("nodeA"), NodeRefFormat::BareName},
        {QStringLiteral("GeoCalc"), QStringLiteral("nodeB"), NodeRefFormat::BareName},
        // 20261109 ZJH 对位 Mark 取数：五个键都是引用 → 连线键（配方合成取方案那份、改名跟着改；工具组合跟方案，用户 11-09 拍板）
        {QStringLiteral("MarkPick"), QStringLiteral("pointFrom"), NodeRefFormat::BareName},
        {QStringLiteral("MarkPick"), QStringLiteral("xFrom"), NodeRefFormat::FieldRef},
        {QStringLiteral("MarkPick"), QStringLiteral("yFrom"), NodeRefFormat::FieldRef},
        {QStringLiteral("MarkPick"), QStringLiteral("angleFrom"), NodeRefFormat::FieldRef},
        {QStringLiteral("MarkPick"), QStringLiteral("lineFrom"), NodeRefFormat::NameList},
        // 20261103 ZJH 位置修正（Fixture）的 nodeA / nodeB 随算子删掉（用户 11-03「位置修正整个删掉」；老方案装载时节点被摘掉，见 RetiredTools.h）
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
    return s_vec;  // 20261031 ZJH 交回登记表
}

// 20261031 ZJH 这个参数槽此刻用不用：依赖键的有效值在显示条件里才用
// 20261102 ZJH P4-4：参数此刻在界面上按哪种类型摆（见头文件）
abi::ParamType effectiveParamType(const abi::ParamSpec& spec, const abi::ParamSet& params) {
    // 20261102 ZJH 图像源的「图片路径」：规格写 File（单张图片选文件），来源是图片文件夹时按 Folder 摆（选目录）。
    // 原规则在 PropertyModel::reload 里（20260918 ZJH P2）；工作区路径页签原来按规格摆，选成了文件（用户 11-01 第 4 条）——提到这里两边共用
    if (spec.type == abi::ParamType::File && spec.strKey == QLatin1String("imageFile")
        && params.value(QStringLiteral("source")).toString() == QLatin1String("folder")) {
        return abi::ParamType::Folder;   // 20261102 ZJH 来源是文件夹：选目录
    }
    return spec.type;   // 20261102 ZJH 其余照规格
}

bool refSlotActive(const abi::ParamSpec& spec, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& params) {
    if (spec.strDependKey.isEmpty() || spec.lstShowWhen.isEmpty()) return true;   // 没声明依赖：一直显示、一直读
    QString strDep;   // 依赖键的有效值：写了取写的，没写取规格缺省
    if (params.contains(spec.strDependKey)) {  // 20261031 ZJH 依赖键写了：取写的
        strDep = params.value(spec.strDependKey).toString();                      // 20261031 ZJH 写的值
    } else {          // 20261031 ZJH 没写：取规格缺省
        for (const abi::ParamSpec& s : vecSpecs) {  // 20261031 ZJH 在规格表里找依赖键
            if (s.strKey == spec.strDependKey) { strDep = s.varDefault.toString(); break; }  // 20261031 ZJH 找到：取它的缺省值
        }
    }
    for (const QVariant& v : spec.lstShowWhen) {   // 20261031 ZJH 逐个显示条件值
        if (v.toString() == strDep) return true;   // 依赖键的值在显示条件里：这个槽用着
    }
    return false;   // 面板藏起来的槽运行期也不读
}

// 20261031 ZJH 节点参数此刻引用了哪些目标（带槽位键与格式），只算用着的槽
QVector<NodeRefHit> referencedTargets(const QString& strType, const abi::ParamSet& params, const QVector<abi::ParamSpec>& vecSpecs) {
    // 20260927 ZJH 先按规格把没写的键补成缺省（有效值口径），再交给 effectiveRefValue——去模糊空 imageFrom 的回退也在那里，一处定
    abi::ParamSet filled = params;
    for (const abi::ParamSpec& s : vecSpecs) {  // 20261031 ZJH 逐个规格键
        if (!filled.contains(s.strKey)) filled.set(s.strKey, s.varDefault);  // 20261031 ZJH 没写的键补成规格缺省
    }
    QVector<NodeRefHit> vecHits;   // 20260928 ZJH ⑤b：逐项保留槽位键、格式与字段（不去重：同一节点经两个槽引用要分别看）
    for (const NodeRefSlot& slot : refSlotsFor(strType)) {                   // 20261031 ZJH 这个类型的每个引用槽
        const abi::ParamSpec* pSpec = nullptr;  // 20261031 ZJH 这个槽的规格
        for (const abi::ParamSpec& s : vecSpecs) {               // 20261031 ZJH 在规格表里找
            if (s.strKey == slot.strKey) { pSpec = &s; break; }  // 20261031 ZJH 找到就记下
        }
        if (!pSpec) continue;                                    // 这个算子没有这个键（不吃图的算子没有 imageFrom）
        if (!refSlotActive(*pSpec, vecSpecs, filled)) continue;  // 面板藏起来的槽（位置修正「单点」下的 nodeB）运行期不读
        const QString strValue = effectiveRefValue(strType, filled, slot.strKey, nullptr);  // 20261031 ZJH 槽的有效值
        // 20261031 ZJH 拆出值里的每个引用，连同槽位键与格式记下
        for (const NodeRefTarget& t : refsIn(slot.format, strValue)) vecHits.push_back({slot.strKey, slot.format, t});
    }
    return vecHits;   // 按槽位顺序
}

// 20261031 ZJH 节点参数此刻引用了哪些节点（去重、按槽位顺序）
QStringList referencedNodes(const QString& strType, const abi::ParamSet& params, const QVector<abi::ParamSpec>& vecSpecs) {
    // 20260928 ZJH ⑤b：改成 referencedTargets 去重后的节点名——两处口径不许分叉（汇合检查与逐个检测区用的是同一份引用）
    QStringList lst;   // 被引用的节点名，去重，按槽位顺序
    for (const NodeRefHit& hit : referencedTargets(strType, params, vecSpecs)) {  // 20261031 ZJH 逐个引用目标
        if (!lst.contains(hit.target.strNode)) lst << hit.target.strNode;         // 20261031 ZJH 没收过的节点名才收
    }
    return lst;  // 20261031 ZJH 交回节点名清单
}

// 20261031 ZJH 引用槽的有效值：写了取写的，没写取规格缺省
QString effectiveRefValue(const QString& strType, const abi::ParamSet& params, const QString& strKey, const ToolRegistry* pRegistry) {
    QString strValue;  // 20261031 ZJH 有效值
    if (params.contains(strKey)) {                    // 20261031 ZJH 参数里写了这个键
        strValue = params.value(strKey).toString();   // 写了：取写的
    } else if (pRegistry) {  // 20261031 ZJH 没写且有注册表：取规格缺省
        for (const abi::ParamSpec& spec : pRegistry->paramSpecs(strType)) {                // 20261031 ZJH 在这个类型的规格里找
            if (spec.strKey == strKey) { strValue = spec.varDefault.toString(); break; }   // 没写：规格缺省（与算子缺键时的回退同一口径）
        }
    }
    // 20260927 ZJH 去模糊的 imageFrom 空串 = 读「图像源.image」（DeblurParams 的回退），与算子同口径
    if (strValue.isEmpty() && strKey == QLatin1String("imageFrom") && strType == QLatin1String("Deblur")) strValue = QStringLiteral("图像源.image");
    return strValue;  // 20261031 ZJH 交回有效值
}

// 20261111 ZJH 几何运算 edgeA / edgeB 下拉里此刻不可选的取值（见头文件）
QStringList geoCalcEdgeOffValues(const Flow& flow, const FlowNode& geo, const QString& strEdgeKey, const ToolRegistry* pRegistry) {
    if (geo.strType != QLatin1String("GeoCalc")) return {};  // 20261111 ZJH 只管几何运算节点
    // 20261111 ZJH 边下拉对应读哪个节点：edgeA ↔ nodeA、edgeB ↔ nodeB，别的键不管
    QString strNodeKey;
    if (strEdgeKey == QLatin1String("edgeA")) strNodeKey = QStringLiteral("nodeA");
    else if (strEdgeKey == QLatin1String("edgeB")) strNodeKey = QStringLiteral("nodeB");
    else return {};  // 20261111 ZJH 不是边下拉
    const QString strUp = effectiveRefValue(geo.strType, geo.params, strNodeKey, pRegistry).trimmed();  // 20261111 ZJH 所选上游节点名（有效值）
    if (strUp.isEmpty()) return {};  // 20261111 ZJH 没选节点
    const FlowNode* pUp = flow.node(strUp);  // 20261111 ZJH 它在流程里的节点
    if (!pUp || pUp->strType != QLatin1String("Caliper")) return {};  // 20261111 ZJH 不在 / 不是卡尺：边的取法不受限
    // 20261111 ZJH 卡尺的量测模式（有效值）：单边找位 pos 只有第一边，第二边与两边中点没有数据
    if (effectiveRefValue(pUp->strType, pUp->params, QStringLiteral("mode"), pRegistry) != QLatin1String("pos")) return {};
    return {QStringLiteral("edge2"), QStringLiteral("mid")};  // 20261111 ZJH 这两项置灰
}

// 20261031 ZJH 按改名映射改写节点参数里的引用，交回真改了的键
QStringList rewriteNodeRefs(const QString& strType, abi::ParamSet& params, const NodeNameMap& mapName, const ToolRegistry* pRegistry) {
    QStringList lstChanged;  // 20261031 ZJH 改过的参数键
    if (mapName.isEmpty()) return lstChanged;  // 20261031 ZJH 没有要改的名字
    for (const NodeRefSlot& slot : nodeRefSlots()) {                        // 20261031 ZJH 逐个引用槽登记
        if (!slot.strType.isEmpty() && slot.strType != strType) continue;   // 这个键不属于这个算子
        // 20260927 ZJH ②：没写的键——不带注册表时照旧跳过；带注册表时按有效值（规格缺省）改，碰到了才写成显式键
        if (!params.contains(slot.strKey) && !pRegistry) continue;
        const QString strOld = effectiveRefValue(strType, params, slot.strKey, pRegistry);  // 20261031 ZJH 这个槽的有效值
        if (strOld.isEmpty()) continue;   // 没有可改的引用
        const QString strNew = rewriteOne(slot.format, strOld, mapName);                    // 20261031 ZJH 按格式改写
        if (strNew == strOld) continue;   // 20261031 ZJH 没变：不碰这个键
        params.set(slot.strKey, strNew);  // 20261031 ZJH 写回改写后的值
        lstChanged << slot.strKey;        // 20261031 ZJH 记下改了哪个键
    }
    return lstChanged;                    // 20261031 ZJH 交回改过的键
}

// 20261031 ZJH 流程里哪些节点的参数引用了这个名字
QStringList nodesReferencing(const Flow& flow, const QString& strName, const ToolRegistry* pRegistry) {
    // 20260925 ZJH 复用改写的解析：把 strName 映射成一个不可能是节点名的哨兵，看谁的参数"会被改"——
    // 解析规则只写一份，查引用与改引用永远是同一个判据
    const NodeNameMap mapProbe{{strName, QStringLiteral("\x01probe")}};
    QStringList lst;  // 20261031 ZJH 引用了它的节点名
    for (const FlowNode& n : flow.nodes) {    // 20261031 ZJH 逐个节点
        if (n.strName == strName) continue;   // 自己引用自己不算（也不该发生）
        abi::ParamSet params = n.params;      // 20261031 ZJH 拷一份参数试改，不动原节点
        // 20261031 ZJH 试改有键变了就说明引用了它
        if (!rewriteNodeRefs(n.strType, params, mapProbe, pRegistry).isEmpty()) lst << n.strName;
    }
    return lst;  // 20261031 ZJH 交回引用者
}

// 20261031 ZJH 拆出一个参数值里引用的全部「节点[.字段]」
QVector<NodeRefTarget> refsIn(NodeRefFormat format, const QString& strValue) {
    QVector<NodeRefTarget> vec;   // 按值里出现的先后
    // 一项「名.字段」：是这个形状才收
    const auto fnField = [&vec](const QString& strItem) {
        NodeRefTarget t;          // 20261031 ZJH 这一项的引用目标
        if (splitFieldRef(strItem, &t.strNode, &t.strField)) vec.push_back(t);  // 20261031 ZJH 能切成「名.字段」才收
    };
    // 一项整节点名：去空白后非空才收
    const auto fnName = [&vec](const QString& strItem) {
        const QString strName = strItem.trimmed();  // 20261031 ZJH 去首尾空白后的节点名
        if (!strName.isEmpty()) vec.push_back(NodeRefTarget{strName, QString()});  // 20261031 ZJH 非空才收（整节点引用，字段为空）
    };
    switch (format) {        // 20261031 ZJH 按格式拆
    case NodeRefFormat::FieldRef:  // 20261031 ZJH 单个「名.字段」
        fnField(strValue);   // 单个「名.字段」
        break;
    case NodeRefFormat::FieldRefList:  // 20261031 ZJH 逗号分隔的多个「名.字段」
        for (const QString& s : strValue.split(QLatin1Char(','))) fnField(s);   // 多键输入图：逗号分隔，与改写同一分隔符
        break;
    case NodeRefFormat::BareName:      // 20261031 ZJH 整个值就是节点名
        fnName(strValue);   // 整个值就是一个节点名
        break;
    case NodeRefFormat::NameList:      // 20261031 ZJH 分号分隔的节点名列表
        for (const QString& s : strValue.split(QLatin1Char(';'))) fnName(s);    // 判定 useNodes：分号分隔
        break;
    case NodeRefFormat::Template: {    // 20261031 ZJH 发送模板
        auto itMatch = templateRe().globalMatch(strValue);               // 20261031 ZJH 逐个找占位符
        while (itMatch.hasNext()) fnField(itMatch.next().captured(1));   // 内建占位符没有点号，fnField 天然跳过
        break;
    }
    case NodeRefFormat::JsonRowsKey: {  // 20261031 ZJH PLC 写分配表
        QJsonParseError err;            // 20261031 ZJH 解析错误信息
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析整张表
        if (err.error != QJsonParseError::NoError || !doc.isArray()) break;   // 解析不了：不在这里报（算子自己会报）
        // 20261031 ZJH 每行的 key 按「名.字段」收
        for (const QJsonValue& v : doc.array()) fnField(v.toObject().value(QStringLiteral("key")).toString());
        break;
    }
    case NodeRefFormat::JsonRowsExpr: {  // 20261031 ZJH 计算节点的规则表
        // 20260929 ZJH P5c：每行 expr 里的引用，按出现先后（文字里的花括号不算）；解析不了不在这里报（算子与体检会报）
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析整张表
        if (err.error != QJsonParseError::NoError || !doc.isArray()) break;          // 20261031 ZJH 解析不了：不在这里报
        for (const QJsonValue& v : doc.array()) {  // 20261031 ZJH 逐行
            // 20261031 ZJH 每行表达式里的引用，按出现先后收
            for (const expr::Reference& r : expr::referencesIn(v.toObject().value(QStringLiteral("expr")).toString()))
                vec.push_back(NodeRefTarget{r.strNode, r.strField});
        }
        break;
    }
    }
    return vec;  // 20261031 ZJH 交回引用目标
}

// 20261031 ZJH 拆出一个参数值里的原始项（不管写法对不对），体检查写法用
QStringList refItemsIn(NodeRefFormat format, const QString& strValue) {
    QStringList lst;   // 去首尾空白、非空的原始项
    // 20261031 ZJH 去首尾空白后非空才收
    const auto fnAdd = [&lst](const QString& s) {
        const QString t = s.trimmed();  // 20261031 ZJH 去首尾空白
        if (!t.isEmpty()) lst << t;     // 20261031 ZJH 非空才收
    };
    switch (format) {                   // 20261031 ZJH 按格式拆
    case NodeRefFormat::FieldRef:       // 20261031 ZJH 单个「名.字段」
    case NodeRefFormat::BareName:       // 20261031 ZJH 单个节点名
        fnAdd(strValue);   // 整个值一项
        break;
    case NodeRefFormat::FieldRefList:   // 20261031 ZJH 逗号分隔的多项
        for (const QString& s : strValue.split(QLatin1Char(','))) fnAdd(s);  // 20261031 ZJH 逐项收
        break;
    case NodeRefFormat::NameList:       // 20261031 ZJH 分号分隔的节点名
        for (const QString& s : strValue.split(QLatin1Char(';'))) fnAdd(s);  // 20261031 ZJH 逐项收
        break;
    case NodeRefFormat::Template: {     // 20261031 ZJH 发送模板
        auto itMatch = templateRe().globalMatch(strValue);                   // 20261031 ZJH 逐个找占位符
        // 内建占位符也在里面，由调用方分辨。20260927 ZJH ② 复查 C7：空占位符去空白后也留一项（空串），交给体检报
        while (itMatch.hasNext()) lst << itMatch.next().captured(1).trimmed();
        break;
    }
    case NodeRefFormat::JsonRowsKey: {  // 20261031 ZJH PLC 写分配表
        QJsonParseError err;            // 20261031 ZJH 解析错误信息
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析整张表
        if (err.error != QJsonParseError::NoError || !doc.isArray()) break;   // 表坏了另有检查，这里不拆
        // 20261031 ZJH 每行的 key 原文一项
        for (const QJsonValue& v : doc.array()) fnAdd(v.toObject().value(QStringLiteral("key")).toString());
        break;
    }
    case NodeRefFormat::JsonRowsExpr: {  // 20261031 ZJH 计算节点的规则表
        // 20260929 ZJH P5c：每处引用一项「节点.字段」（规范写法：去了花括号里的空白）
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析整张表
        if (err.error != QJsonParseError::NoError || !doc.isArray()) break;   // 表坏了另有检查，这里不拆
        for (const QJsonValue& v : doc.array()) {  // 20261031 ZJH 逐行
            // 20261031 ZJH 每行表达式里的每处引用一项
            for (const expr::Reference& r : expr::referencesIn(v.toObject().value(QStringLiteral("expr")).toString())) lst << r.strKey;
        }
        break;
    }
    }
    return lst;  // 20261031 ZJH 交回原始项
}

// 20261031 ZJH 这个算子类型有哪些引用槽（含所有类型都有的）
QVector<NodeRefSlot> refSlotsFor(const QString& strType) {
    QVector<NodeRefSlot> vec;  // 20261031 ZJH 结果
    for (const NodeRefSlot& slot : nodeRefSlots()) {  // 20261031 ZJH 逐条登记
        if (slot.strType.isEmpty() || slot.strType == strType) vec.push_back(slot);   // 类型为空 = 所有类型都有
    }
    return vec;  // 20261031 ZJH 交回，按登记顺序
}

// 20261031 ZJH 这个格式是不是「连线」
bool isConnectionFormat(NodeRefFormat format) {
    // 20261024 ZJH P2-a5：整个值就是引用的四种（工作区的连线页签认的也是这四种）；模板 / 整表里夹着引用的不算
    return format == NodeRefFormat::FieldRefList || format == NodeRefFormat::FieldRef || format == NodeRefFormat::BareName || format == NodeRefFormat::NameList;
}

// 20261031 ZJH 这个类型的连线键
QStringList connectionKeysFor(const QString& strType) {
    QStringList lst;   // 20261024 ZJH 结果（登记表顺序）
    for (const NodeRefSlot& slot : refSlotsFor(strType)) {   // 20261024 ZJH 这个类型的引用槽
        if (isConnectionFormat(slot.format) && !lst.contains(slot.strKey)) lst << slot.strKey;   // 20261024 ZJH 连线：收下
    }
    return lst;   // 20261024 ZJH 交回
}

// 20261031 ZJH 结果表的键在节点改名后的新键，不属于旧名的交回空
QString renamedResultKey(const QString& strKey, const QString& strOld, const QString& strNew) {
    const qsizetype nDot = strKey.lastIndexOf(QLatin1Char('.'));   // 字段不含点：最后一个点左边整段是节点名
    // 20260926 ZJH 没有点、点在最前（没有节点名）、或节点名不是整词等于旧名：不是这个节点的键
    if (nDot <= 0 || QStringView(strKey).left(nDot) != strOld) return QString();
    return strNew + strKey.mid(nDot);   // 新名 + 「.字段」
}

// 20261031 ZJH 全部读基准的算子登记表（进程内只建一次）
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
    return s_vec;  // 20261031 ZJH 交回登记表
}

namespace {
// 20261101 ZJH 按登记表判这个节点此刻命不命中（followsBase / producesBase 共用；原是 followsBase 的函数体，挪出来不改判据）
bool matchesBaseSpecs(const QVector<BaseFollowSpec>& vecSpecs, const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    // 20260928 ZJH ⑤b P5b：同一类型可以登记多条，任一条满足就读（原先第一条就定了）
    for (const BaseFollowSpec& spec : vecSpecs) {
        if (spec.strType != strType) continue;          // 20261031 ZJH 不是这个类型的登记
        if (spec.strDependKey.isEmpty()) return true;   // 无条件跟随
        const QString strValue = effectiveRefValue(strType, params, spec.strDependKey, pRegistry).trimmed();   // 依赖键的有效值
        const bool bHit = spec.lstWhen.isEmpty() ? (!strValue.isEmpty() && strValue != QLatin1String("[]"))   // 有内容就读（cavities）
                                                 : spec.lstWhen.contains(strValue);                            // 有效值在取值集里才读
        if (bHit) return true;  // 20261031 ZJH 任一条满足就读
    }
    return false;   // 没登记 / 条件都不满足：不读基准
}
}   // namespace

// 20261031 ZJH 这个节点此刻读不读基准
bool followsBase(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    return matchesBaseSpecs(baseFollowerSpecs(), strType, params, pRegistry);   // 20261101 ZJH 判据挪进共用函数，逐字不变
}

// 20261101 ZJH 全部发基准的算子登记表（进程内只建一次）。条件照各算子 run() 里 setFrameMat(kFieldBase) 的分支登记
const QVector<BaseFollowSpec>& baseProducerSpecs() {
    static const QVector<BaseFollowSpec> s_vec = {
        {QStringLiteral("ShapeMatch"), QString(), {}},        // 20261101 ZJH 找到就发（第 1 个 / 第一个有料穴的位姿）
        {QStringLiteral("NccMatch"), QString(), {}},          // 20261101 ZJH 同上
        {QStringLiteral("DeformableMatch"), QString(), {}},   // 20261101 ZJH 同上（位姿有效才发）
        // 20261103 ZJH 位置修正（Fixture）随算子删掉：匹配自己就发基准，下游直接跟它（用户 11-03）；BV 粗定位随第 3 刀删掉
        {QStringLiteral("FindCorner"), QStringLiteral("emitBase"), {QStringLiteral("true")}},   // 20261101 ZJH 只在开了「输出基准」时发
    };
    return s_vec;  // 20261101 ZJH 交回登记表
}

// 20261101 ZJH 这个节点此刻是不是基准提供者
bool producesBase(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry) {
    return matchesBaseSpecs(baseProducerSpecs(), strType, params, pRegistry);   // 20261101 ZJH 与 followsBase 同一判据
}

// 20261031 ZJH 实例源此刻会不会找到多个，上限写回 pnMax
bool isMultiInstanceSource(const QString& strType, const abi::ParamSet& params, const ToolRegistry* pRegistry, int* pnMax) {
    // 20261031 ZJH 只有三种匹配算子算实例源
    if (strType != QLatin1String("ShapeMatch") && strType != QLatin1String("NccMatch") && strType != QLatin1String("DeformableMatch")) return false;
    bool bOk = false;         // 20261031 ZJH 有效值能否读成整数
    // 20261031 ZJH 查找个数的有效值
    const int nMax = effectiveRefValue(strType, params, QStringLiteral("numMatches"), pRegistry).trimmed().toInt(&bOk);
    if (!bOk) return false;   // 读不出有效值：不下结论
    if (pnMax) *pnMax = nMax;  // 20261031 ZJH 回写上限
    return nMax != 1;         // 灰度 / 形变的 0 = 找全部（形变描述符档会把 0 钳成 1，那一档多报一条提醒，可接受）
}

// 20261031 ZJH 沿首前驱往上，找这一轮发基准的节点
QString baseProducerOf(const Flow& flow, const ToolRegistry& registry, const QString& strNode) {
    QSet<QString> setSeen;   // 20261012 ZJH 环保护（草稿理论上无环，宁可返回空也不在界面线程里转死）
    QStringList lstPred = flow.predecessors(strNode);                   // 20261031 ZJH 当前节点的前驱
    QString strCur = lstPred.isEmpty() ? QString() : lstPred.first();   // 20261012 ZJH 从首前驱开始往上
    while (!strCur.isEmpty() && !setSeen.contains(strCur)) {            // 20261031 ZJH 沿首前驱往上，碰到环就停
        setSeen.insert(strCur);     // 20261031 ZJH 记为已走过
        const FlowNode* p = flow.node(strCur);           // 20261031 ZJH 前驱节点
        if (!p) return QString();   // 20261012 ZJH 断链（不会发生）
        // 20261012 ZJH 停用的只接力，不发。20261101 ZJH F2：判「发不发」改用 producesBase（与引擎认基准提供者同口径）——
        // 原来看「输出字段里声明了 base」：找顶点声明了 base、却只在开了「输出基准」时才发，没开时被当成提供者，
        // 界面说卡尺跟着找顶点走、其实跟的是更上游的匹配
        if (p->bEnabled && registry.has(p->strType) && producesBase(p->strType, p->params, &registry)) return strCur;   // 20261101 ZJH 它这一轮发基准
        lstPred = flow.predecessors(strCur);  // 20261031 ZJH 再往上一级
        strCur = lstPred.isEmpty() ? QString() : lstPred.first();  // 20261031 ZJH 取首前驱，到根时为空
    }
    return QString();   // 20261012 ZJH 到根了：一路没有发基准的
}

}   // namespace quartz::vision
