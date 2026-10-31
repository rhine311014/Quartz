// 20261007 ZJH BV 对位复刻 P2-5a：按品种编辑模板的纯逻辑层（设计说明见 BvTemplateEdit.h；这里只补「为什么这么写」）
#include "BvTemplateEdit.h"

#include "AlignConfig.h"      // 20261007 ZJH 节点 → BV 工位（位置映射）
#include "AlignDataStore.h"   // 20261007 ZJH 品种名与当前品种
#include "AlignProduct.h"     // 20261007 ZJH 品种表结构与缺省品种名
#include "BvProductTable.h"   // 20261007 ZJH P2 收口 m4：「品种模板」外层解析 / 写出与下标上限（abi 唯一实现）
#include "ParamSet.h"         // 20261007 ZJH 单键校验（与 Solution::setParam、插件同一个 validate）
#include "Solution.h"         // 20261007 ZJH 读节点参数、setParam 写回
#include "ToolRegistry.h"     // 20261007 ZJH 参数规格

#include <QCoreApplication>   // 20261007 ZJH 界面文字的翻译（本文件不是 QObject：一律 QCoreApplication::translate，上下文 quartz::ui::BvTemplateEdit）
#include <QHash>              // 20261007 ZJH 精定位标签表
#include <QJsonArray>         // 20261007 ZJH 候补数组
#include <QRegularExpression>  // 20261007 ZJH 掩模格的分隔符
#include <QJsonDocument>      // 20261007 ZJH 文本 ↔ JSON
#include <QSet>               // 20261007 ZJH 选择项去重
#include <algorithm>          // 20261007 ZJH std::sort
#include <cmath>              // 20261007 ZJH std::floor
#include <memory>             // 20261007 ZJH P2-5a 评审 M6：品种表快照（shared_ptr）
#include <utility>            // 20261007 ZJH P2-5a 评审 M6：std::pair（四类 Mark 表）

namespace quartz::ui {

namespace {

constexpr int kMaxSlot = 4;               // 20261007 ZJH 候补最多 4 个（模板 0 + 候补 1..4，bv::kBvCandidateCount − 1）
constexpr int kMaxProductIndex = abi::bvproducts::kMaxProductIndex;   // 20261007 ZJH 品种下标上限（P2 收口 m4：取 abi 的唯一定义，插件同一个）
constexpr int kNoRecord = -2;             // 20261007 ZJH recordedTarget 的「没记过 / 记坏了」

// 20261007 ZJH 两个 JSON 值相同：数按值（805 与 805.0 同）、对象按键逐个、数组按项逐个、其余照 QJsonValue 的相等
bool sameJson(const QJsonValue& a, const QJsonValue& b) {
    if (a.isDouble() && b.isDouble()) return a.toDouble() == b.toDouble();   // 20261007 ZJH 数：按值（JSON 往返的 double 逐位还原，不必容差）
    if (a.isObject() && b.isObject()) {   // 20261007 ZJH 对象：键集合相同、逐键相同
        const QJsonObject oa = a.toObject();                                     // 20261007 ZJH 左
        const QJsonObject ob = b.toObject();                                     // 20261007 ZJH 右
        if (oa.keys() != ob.keys()) return false;                                // 20261007 ZJH 键不同
        for (auto it = oa.constBegin(); it != oa.constEnd(); ++it) {             // 20261007 ZJH 逐键
            if (!sameJson(it.value(), ob.value(it.key()))) return false;         // 20261007 ZJH 有一键不同
        }
        return true;                                                             // 20261007 ZJH 全同
    }
    if (a.isArray() && b.isArray()) {   // 20261007 ZJH 数组：项数相同、逐项相同
        const QJsonArray aa = a.toArray();                                       // 20261007 ZJH 左
        const QJsonArray ab = b.toArray();                                       // 20261007 ZJH 右
        if (aa.size() != ab.size()) return false;                                // 20261007 ZJH 项数不同
        for (int i = 0; i < aa.size(); ++i) {                                    // 20261007 ZJH 逐项
            if (!sameJson(aa.at(i), ab.at(i))) return false;                     // 20261007 ZJH 有一项不同
        }
        return true;                                                             // 20261007 ZJH 全同
    }
    return a == b;   // 20261007 ZJH 文本 / 布尔 / null：照常比
}

// 20261007 ZJH 一条路径拆成的一段：对象键或数组下标
struct PathToken {
    bool    bIndex = false;   // 20261007 ZJH 真 = 数组下标
    int     nIndex = 0;       // 20261007 ZJH 下标
    QString strKey;           // 20261007 ZJH 键
};

// 20261007 ZJH "lines[0].caliperNum" → [lines][0][caliperNum]。格式不对返回假
bool tokenizePath(const QString& strPath, QVector<PathToken>* pOut) {
    pOut->clear();                                                               // 20261007 ZJH 清空
    if (strPath.isEmpty()) return false;                                         // 20261007 ZJH 空路径
    for (const QString& strSeg : strPath.split(QLatin1Char('.'))) {              // 20261007 ZJH 按点分段
        QString strRest = strSeg;                                                // 20261007 ZJH 这一段（键 + 若干个 [n]）
        const qsizetype nBr = strRest.indexOf(QLatin1Char('['));                 // 20261007 ZJH 第一个方括号
        const QString strKey = nBr < 0 ? strRest : strRest.left(nBr);            // 20261007 ZJH 键
        if (strKey.isEmpty()) return false;                                      // 20261007 ZJH 段首必须是键
        pOut->push_back(PathToken{false, 0, strKey});                            // 20261007 ZJH 键
        strRest = nBr < 0 ? QString() : strRest.mid(nBr);                        // 20261007 ZJH 剩下的下标部分
        while (!strRest.isEmpty()) {                                             // 20261007 ZJH 逐个 [n]
            const qsizetype nClose = strRest.indexOf(QLatin1Char(']'));          // 20261007 ZJH 右括号
            if (!strRest.startsWith(QLatin1Char('[')) || nClose < 2) return false;   // 20261007 ZJH 不是 [数]
            bool bOk = false;                                                    // 20261007 ZJH 是不是整数
            const int n = strRest.mid(1, nClose - 1).toInt(&bOk);                // 20261007 ZJH 下标
            if (!bOk || n < 0) return false;                                     // 20261007 ZJH 下标非法
            pOut->push_back(PathToken{true, n, QString()});                      // 20261007 ZJH 下标
            strRest = strRest.mid(nClose + 1);                                   // 20261007 ZJH 下一个
        }
    }
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261007 ZJH 沿路径往下写一个值（每一段都必须已在：只改值、不长新键）
bool setAlong(QJsonValue* pCur, const QVector<PathToken>& vecTok, int i, const QJsonValue& value) {
    if (i == vecTok.size()) {   // 20261007 ZJH 到叶子：换值
        *pCur = value;                                                           // 20261007 ZJH 写
        return true;                                                             // 20261007 ZJH 成功
    }
    const PathToken& t = vecTok.at(i);                                           // 20261007 ZJH 这一段
    if (t.bIndex) {   // 20261007 ZJH 数组下标
        if (!pCur->isArray()) return false;                                      // 20261007 ZJH 不是数组
        QJsonArray arr = pCur->toArray();                                        // 20261007 ZJH 拷出来改
        if (t.nIndex >= arr.size()) return false;                                // 20261007 ZJH 越界
        QJsonValue child = arr.at(t.nIndex);                                     // 20261007 ZJH 子
        if (!setAlong(&child, vecTok, i + 1, value)) return false;               // 20261007 ZJH 往下
        arr[t.nIndex] = child;                                                   // 20261007 ZJH 放回
        *pCur = arr;                                                             // 20261007 ZJH 换上
        return true;                                                             // 20261007 ZJH 成功
    }
    if (!pCur->isObject()) return false;                                         // 20261007 ZJH 不是对象
    QJsonObject obj = pCur->toObject();                                          // 20261007 ZJH 拷出来改
    if (!obj.contains(t.strKey)) return false;                                   // 20261007 ZJH 键不在
    QJsonValue child = obj.value(t.strKey);                                      // 20261007 ZJH 子
    if (!setAlong(&child, vecTok, i + 1, value)) return false;                   // 20261007 ZJH 往下
    obj.insert(t.strKey, child);                                                 // 20261007 ZJH 放回
    *pCur = obj;                                                                 // 20261007 ZJH 换上
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261007 ZJH 精定位编辑器里键的先后（表里的按表序，不在表里的排后面按字母）。同一份输入永远同一顺序
const QStringList& fineKeyOrder() {
    static const QStringList s_lst{                                                                 // 20261007 ZJH 只建一次
        QStringLiteral("lines"), QStringLiteral("circle"), QStringLiteral("lineAngleType"), QStringLiteral("corner"), QStringLiteral("gray"),  // 20261007 ZJH 先后表的一段
        QStringLiteral("filter"), QStringLiteral("circleResult"), QStringLiteral("centerOffset"), QStringLiteral("radiusInspect"),  // 20261007 ZJH 先后表的一段
        QStringLiteral("cornerResult"), QStringLiteral("check"),                                    // 20261007 ZJH 先后表的一段
        // 20261007 ZJH 一条线 / 一个圆里的键：几何在前、卡尺在中、取边在后
        QStringLiteral("enable"), QStringLiteral("caliperNum"), QStringLiteral("startX"), QStringLiteral("startY"), QStringLiteral("endX"), QStringLiteral("endY"),  // 20261007 ZJH 先后表的一段
        QStringLiteral("centerX"), QStringLiteral("centerY"), QStringLiteral("radius"), QStringLiteral("arcStart"), QStringLiteral("arcSpan"),  // 20261007 ZJH 先后表的一段
        QStringLiteral("searchLen"), QStringLiteral("projectLen"), QStringLiteral("searchRotation"), QStringLiteral("outward"),  // 20261007 ZJH 先后表的一段
        QStringLiteral("contrast"), QStringLiteral("filterHalfWidth"), QStringLiteral("outPointNum"), QStringLiteral("polarity"),  // 20261007 ZJH 先后表的一段
        QStringLiteral("sortByScore"), QStringLiteral("dualEdge"), QStringLiteral("fitPointIndex"), QStringLiteral("mask"), QStringLiteral("judgeGray")};  // 20261007 ZJH 先后表的一段
    return s_lst;   // 20261007 ZJH 交回
}

// 20261007 ZJH 一个对象的键按 fineKeyOrder 排
QStringList orderedKeys(const QJsonObject& o) {
    QStringList lst = o.keys();                                                  // 20261007 ZJH 原键（字母序）
    const QStringList& lstOrder = fineKeyOrder();                                // 20261007 ZJH 先后表
    std::stable_sort(lst.begin(), lst.end(), [&lstOrder](const QString& a, const QString& b) {      // 20261007 ZJH 按表序稳定排
        const qsizetype na = lstOrder.indexOf(a), nb = lstOrder.indexOf(b);      // 20261007 ZJH 表序（不在表里 −1）
        const qsizetype ka = na < 0 ? 10000 : na, kb = nb < 0 ? 10000 : nb;      // 20261007 ZJH 不在表里排后
        return ka < kb;                                                          // 20261007 ZJH 稳定：同序按原字母序
    });
    return lst;   // 20261007 ZJH 交回
}

// 20261007 ZJH 一个数组是不是「对象数组」（找线），否则当叶子（逐卡尺掩模）
bool isObjectArray(const QJsonArray& arr) {
    for (const QJsonValue& v : arr) {                                                               // 20261007 ZJH 逐项看
        if (!v.isObject()) return false;   // 20261007 ZJH 有一项不是对象
    }
    return !arr.isEmpty();                 // 20261007 ZJH 空数组当叶子
}

// 20261007 ZJH 递归摊平：对象 → 组行 + 子行；对象数组 → 每项一个组行（在数组同一层，标签「找线 i+1」）；其余叶子
void flattenFine(const QJsonObject& o, const QString& strPrefix, int nDepth, QVector<BvFineRow>* pOut) {
    for (const QString& strKey : orderedKeys(o)) {   // 20261007 ZJH 按固定先后
        const QJsonValue v = o.value(strKey);                                    // 20261007 ZJH 值
        const QString strPath = strPrefix.isEmpty() ? strKey : strPrefix + QLatin1Char('.') + strKey;   // 20261007 ZJH 完整路径
        if (v.isObject()) {   // 20261007 ZJH 子对象：组行 + 下一层
            pOut->push_back(BvFineRow{strPath, bvFineLabel(strKey), nDepth, true, QJsonValue()});   // 20261007 ZJH 组行
            flattenFine(v.toObject(), strPath, nDepth + 1, pOut);                                   // 20261007 ZJH 下一层
            continue;                                                                               // 20261007 ZJH 下一个
        }
        if (v.isArray() && isObjectArray(v.toArray())) {   // 20261007 ZJH 对象数组：每项一个组行
            const QJsonArray arr = v.toArray();                                  // 20261007 ZJH 数组
            for (int i = 0; i < arr.size(); ++i) {                               // 20261007 ZJH 逐项
                const QString strItem = strPath + QStringLiteral("[%1]").arg(i);  // 20261007 ZJH 项路径
                const QString strLabel = QStringLiteral("%1 %2").arg(bvFineLabel(strKey)).arg(i + 1);   // 20261007 ZJH 「找线 1」
                pOut->push_back(BvFineRow{strItem, strLabel, nDepth, true, QJsonValue()});          // 20261007 ZJH 这一项的组行
                flattenFine(arr.at(i).toObject(), strItem, nDepth + 1, pOut);                       // 20261007 ZJH 下一层
            }
            continue;                                                                               // 20261007 ZJH 下一个
        }
        pOut->push_back(BvFineRow{strPath, bvFineLabel(strKey), nDepth, false, v});   // 20261007 ZJH 叶子
    }
}

// 20261007 ZJH 一格文字 → 布尔（认不出返回假）
bool parseBoolText(const QString& strText, bool* pOut) {
    const QString s = strText.trimmed().toLower();                               // 20261007 ZJH 去空白、小写
    static const QStringList s_lstTrue{QStringLiteral("1"), QStringLiteral("true"), QStringLiteral("是"), QStringLiteral("开"), QStringLiteral("on"), QStringLiteral("yes")};   // 20261007 ZJH 认的写法（数据，不是界面文字）i18n: skip
    static const QStringList s_lstFalse{QStringLiteral("0"), QStringLiteral("false"), QStringLiteral("否"), QStringLiteral("关"), QStringLiteral("off"), QStringLiteral("no")};   // 20261007 ZJH 同上 i18n: skip
    if (s_lstTrue.contains(s)) { *pOut = true; return true; }                    // 20261007 ZJH 真
    if (s_lstFalse.contains(s)) { *pOut = false; return true; }                  // 20261007 ZJH 假
    return false;                                                                // 20261007 ZJH 认不出
}

// 20261007 ZJH 方案里的节点（没有返回空）
const vision::FlowNode* nodeOf(const vision::Solution& sol, const QString& strStation, const QString& strNode) {
    const vision::StationDef* pDef = sol.station(strStation);                    // 20261007 ZJH 工位
    return pDef ? pDef->flow.node(strNode) : nullptr;                            // 20261007 ZJH 节点
}

}  // namespace

QString bvRoughLocateType() { return QStringLiteral("BvRoughLocate"); }   // 20261007 ZJH 与 BvRoughLocateTool::staticTypeName 逐字相同
QString bvKeyProducts() { return QStringLiteral("products"); }            // 20261007 ZJH 品种模板
QString bvKeyEditSlot() { return QStringLiteral("editSlot"); }            // 20261007 ZJH 编辑缓冲属于哪一份
QString bvKeyFine() { return QStringLiteral("fine"); }                    // 20261007 ZJH 精定位
QString bvKeyToolType() { return QStringLiteral("toolType"); }            // 20261007 ZJH 工具类型
QString bvKeyCandidates() { return QStringLiteral("candidates"); }        // 20261007 ZJH 候补数组

bool operator==(const BvSlotRef& a, const BvSlotRef& b) { return a.nProduct == b.nProduct && a.nSlot == b.nSlot; }   // 20261007 ZJH 两项都同
bool operator!=(const BvSlotRef& a, const BvSlotRef& b) { return !(a == b); }                                      // 20261007 ZJH 有一项不同

QString bvSlotText(const BvSlotRef& r) { return QStringLiteral("%1/%2").arg(r.nProduct).arg(r.nSlot); }   // 20261007 ZJH "品种/槽"

// 20261031 ZJH 解析 editSlot 里记的「品种/槽」文字（编辑缓冲属于哪一份），格式不对或越界返回假
bool bvSlotFromText(const QString& strText, BvSlotRef* pOut) {
    const QStringList lst = strText.trimmed().split(QLatin1Char('/'));           // 20261007 ZJH 两段
    if (lst.size() != 2) return false;                                           // 20261007 ZJH 段数不对
    bool bOk1 = false, bOk2 = false;                                             // 20261007 ZJH 是不是整数
    const int nProduct = lst.at(0).toInt(&bOk1);                                 // 20261007 ZJH 品种
    const int nSlot = lst.at(1).toInt(&bOk2);                                    // 20261007 ZJH 槽
    // 20261007 ZJH 都是整数、品种 −1..上限、槽 0..4（顶层只有槽 0）
    if (!bOk1 || !bOk2 || nProduct < -1 || nProduct > kMaxProductIndex || nSlot < 0 || nSlot > kMaxSlot) return false;  // 20261007 ZJH 越界：认不出
    if (nProduct == -1 && nSlot != 0) return false;                              // 20261007 ZJH 顶层只有模板 0 能就地编辑
    if (pOut) *pOut = BvSlotRef{nProduct, nSlot};                                // 20261007 ZJH 交出
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 训练图、掩模文件名里的片段「p品种c槽」，顶层为空串
QString bvSlotFileTag(const BvSlotRef& r) {
    if (r.nProduct < 0) return QString();                                        // 20261007 ZJH 顶层：老文件名一个字不变
    return QStringLiteral("p%1c%2").arg(r.nProduct).arg(r.nSlot);                // 20261007 ZJH 只用 ASCII（文件名在哪台机器上都认）
}

QString bvSlotLabel(int nSlot) { return nSlot <= 0 ? QCoreApplication::translate("quartz::ui::BvTemplateEdit", "模板 0") : QCoreApplication::translate("quartz::ui::BvTemplateEdit", "候补 %1").arg(nSlot); }   // 20261007 ZJH 给人看的槽名

// 20261031 ZJH 解析品种模板文本：空串是空表，坏了点名原因
bool bvParseProducts(const QString& strText, BvProductSets* pOut, QString* pErr) {
    // 20261007 ZJH P2 收口 m4：交给 abi 的唯一实现（与插件 parseProducts 外层、导入 productsToParamText 逐字同一口径），这里只出界面文案
    BvProductSets sets;                                                          // 20261007 ZJH 输出（全部通过才交出）
    QString strDetail;                                                           // 20261007 ZJH 出错处（语法原文 / 键）
    int nBad = -1;                                                               // 20261007 ZJH 值不是对象的那个品种
    switch (abi::bvproducts::parse(strText, &sets, &strDetail, &nBad)) {         // 20261031 ZJH 按解析结果分
        case abi::bvproducts::ParseError::None:  // 20261031 ZJH 解析成功
            if (pOut) *pOut = sets;                                              // 20261007 ZJH 交出
            return true;                                                         // 20261007 ZJH 成功
        case abi::bvproducts::ParseError::NotObject:  // 20261031 ZJH 整体不是 JSON 对象
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种模板不是 JSON 对象：%1").arg(strDetail);  // 20261007 ZJH 交出原因（给人看的话）
            return false;                                                        // 20261007 ZJH 拒绝
        case abi::bvproducts::ParseError::BadKey:     // 20261031 ZJH 有键不是品种下标
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种模板的键「%1」不是品种下标").arg(strDetail);  // 20261007 ZJH 交出原因（给人看的话）
            return false;                                                        // 20261007 ZJH 拒绝
        case abi::bvproducts::ParseError::BadValue:   // 20261031 ZJH 有品种的值不是对象
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 的模板集不是 JSON 对象").arg(nBad + 1);  // 20261007 ZJH 交出原因（给人看的话）
            return false;                                                        // 20261007 ZJH 拒绝
    }
    return false;   // 20261007 ZJH 不可达（枚举全覆盖）
}

// 20261031 ZJH 品种模板写成紧凑 JSON 文本（空表为空串）
QString bvProductsText(const BvProductSets& sets) {
    return abi::bvproducts::toText(sets);   // 20261007 ZJH P2 收口 m4：唯一实现（空表 = 空串，节点按「不分品种」；紧凑、插件按原文判「没变」）
}

// 20261031 ZJH 这一份有没有模板：模板 0 随品种在，候补看是不是对象
bool bvSlotConfigured(const BvProductSets& sets, const BvSlotRef& r) {
    if (r.nProduct < 0 || !sets.contains(r.nProduct)) return false;              // 20261007 ZJH 品种不在
    if (r.nSlot == 0) return true;                                               // 20261007 ZJH 模板 0 恒配置
    if (r.nSlot < 0 || r.nSlot > kMaxSlot) return false;                         // 20261007 ZJH 槽号越界
    const QJsonArray arr = sets.value(r.nProduct).value(bvKeyCandidates()).toArray();   // 20261007 ZJH 候补数组
    return r.nSlot - 1 < arr.size() && arr.at(r.nSlot - 1).isObject();          // 20261007 ZJH 是对象才算配置
}

// 20261031 ZJH 取这一份的模板级键（不含候补数组），没配置为空对象
QJsonObject bvSlotTemplate(const BvProductSets& sets, const BvSlotRef& r) {
    if (!bvSlotConfigured(sets, r)) return QJsonObject();                        // 20261007 ZJH 没配置
    if (r.nSlot == 0) {   // 20261007 ZJH 模板 0：品种对象去掉候补数组
        QJsonObject o = sets.value(r.nProduct);                                  // 20261007 ZJH 品种对象
        o.remove(bvKeyCandidates());                                             // 20261007 ZJH 去候补
        return o;                                                                // 20261007 ZJH 交回
    }
    return sets.value(r.nProduct).value(bvKeyCandidates()).toArray().at(r.nSlot - 1).toObject();   // 20261007 ZJH 候补那一项
}

// 20261031 ZJH 把一份模板写进去：槽 0 可新建品种，候补要求品种已在
bool bvSetSlotTemplate(BvProductSets* pSets, const BvSlotRef& r, const QJsonObject& tpl, QString* pErr) {
    if (r.nProduct < 0 || r.nProduct > kMaxProductIndex || r.nSlot < 0 || r.nSlot > kMaxSlot) {   // 20261007 ZJH 目标越界
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "没有这一份模板：品种 %1 · 槽 %2").arg(r.nProduct + 1).arg(r.nSlot);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                            // 20261007 ZJH 拒绝
    }
    QJsonObject oTpl = tpl;                                                      // 20261007 ZJH 写进去的一份
    oTpl.remove(bvKeyCandidates());                                              // 20261007 ZJH 模板本身不带候补数组
    if (r.nSlot == 0) {   // 20261007 ZJH 模板 0：保留原有的候补（品种原来没有 = 新建这个品种）
        const QJsonValue vCand = pSets->value(r.nProduct).value(bvKeyCandidates());   // 20261007 ZJH 原候补
        if (!vCand.isUndefined() && !vCand.isNull()) oTpl.insert(bvKeyCandidates(), vCand);   // 20261007 ZJH 原样留着
        pSets->insert(r.nProduct, oTpl);                                         // 20261007 ZJH 换上
        return true;                                                             // 20261007 ZJH 成功
    }
    if (!pSets->contains(r.nProduct)) {   // 20261007 ZJH 候补要求品种已在（先有模板 0）
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 还没有模板 0，先建它再建候补").arg(r.nProduct + 1);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                            // 20261007 ZJH 拒绝
    }
    QJsonObject oSet = pSets->value(r.nProduct);                                 // 20261007 ZJH 品种对象
    QJsonArray arr = oSet.value(bvKeyCandidates()).toArray();                    // 20261007 ZJH 候补数组（没有 / 不是数组 = 空）
    while (arr.size() < r.nSlot) arr.append(QJsonValue());                       // 20261007 ZJH 补 null（位置即候补号，不能挤掉空位）
    arr[r.nSlot - 1] = oTpl;                                                     // 20261007 ZJH 写这一项
    oSet.insert(bvKeyCandidates(), arr);                                         // 20261007 ZJH 放回
    pSets->insert(r.nProduct, oSet);                                             // 20261007 ZJH 换上
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 清掉一个候补（置空，模板 0 不能清）
bool bvClearSlot(BvProductSets* pSets, const BvSlotRef& r, QString* pErr) {
    if (r.nSlot == 0) {   // 20261007 ZJH 模板 0 不能清（要去掉整个品种用 removeProduct）
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "模板 0 不能清掉：要去掉这个品种在这里的模板，用「删除本品种模板」");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                            // 20261007 ZJH 拒绝
    }
    if (!bvSlotConfigured(*pSets, r)) {   // 20261007 ZJH 本来就没有
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 的%2本来就没有模板").arg(r.nProduct + 1).arg(bvSlotLabel(r.nSlot));  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                            // 20261007 ZJH 拒绝
    }
    QJsonObject oSet = pSets->value(r.nProduct);                                 // 20261007 ZJH 品种对象
    QJsonArray arr = oSet.value(bvKeyCandidates()).toArray();                    // 20261007 ZJH 候补数组
    arr[r.nSlot - 1] = QJsonValue();                                             // 20261007 ZJH 置 null（后面的候补号不变）
    oSet.insert(bvKeyCandidates(), arr);                                         // 20261007 ZJH 放回
    pSets->insert(r.nProduct, oSet);                                             // 20261007 ZJH 换上
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 按路径取精定位里的值，路径不在交回未定义
QJsonValue bvJsonAt(const QJsonObject& o, const QString& strPath) {
    QVector<PathToken> vecTok;                                                   // 20261007 ZJH 路径段
    if (!tokenizePath(strPath, &vecTok)) return QJsonValue(QJsonValue::Undefined);   // 20261007 ZJH 格式不对
    QJsonValue cur(o);                                                           // 20261007 ZJH 从根往下走
    for (const PathToken& t : vecTok) {   // 20261007 ZJH 逐段
        if (t.bIndex) {   // 20261007 ZJH 下标
            if (!cur.isArray() || t.nIndex >= cur.toArray().size()) return QJsonValue(QJsonValue::Undefined);  // 20261007 ZJH 不是数组 / 越界
            cur = cur.toArray().at(t.nIndex);                                    // 20261007 ZJH 进这一项
        } else {          // 20261007 ZJH 键
            if (!cur.isObject() || !cur.toObject().contains(t.strKey)) return QJsonValue(QJsonValue::Undefined);  // 20261007 ZJH 不是对象 / 没这个键
            cur = cur.toObject().value(t.strKey);                                // 20261007 ZJH 进这一键
        }
    }
    return cur;   // 20261007 ZJH 交回
}

// 20261031 ZJH 按路径写精定位里的值（路径必须已在）
bool bvJsonSet(QJsonObject* pObj, const QString& strPath, const QJsonValue& value) {
    QVector<PathToken> vecTok;                                                   // 20261007 ZJH 路径段
    if (!pObj || !tokenizePath(strPath, &vecTok)) return false;                  // 20261007 ZJH 格式不对
    QJsonValue root(*pObj);                                                      // 20261007 ZJH 根
    if (!setAlong(&root, vecTok, 0, value)) return false;                        // 20261007 ZJH 路径不在
    *pObj = root.toObject();                                                     // 20261007 ZJH 换上
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 精定位键换成中文标签，不认识的原样
QString bvFineLabel(const QString& strKey) {
    // 20261007 ZJH 键 → 中文标签（BV 界面上的叫法；键表见插件 BvFineModel.h 的 fineToJson 注释）
    static const QHash<QString, const char*> s_map{                                                 // 20261007 ZJH 只建一次
        {QStringLiteral("lines"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "找线")},         // 20261007 ZJH 键 lines 的标签
        {QStringLiteral("circle"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "找圆")},        // 20261007 ZJH 键 circle 的标签
        {QStringLiteral("caliperNum"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "卡尺数")},  // 20261007 ZJH 键 caliperNum 的标签
        {QStringLiteral("startX"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "起点 X")},      // 20261007 ZJH 键 startX 的标签
        {QStringLiteral("startY"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "起点 Y")},      // 20261007 ZJH 键 startY 的标签
        {QStringLiteral("endX"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "终点 X")},        // 20261007 ZJH 键 endX 的标签
        {QStringLiteral("endY"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "终点 Y")},        // 20261007 ZJH 键 endY 的标签
        {QStringLiteral("searchLen"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "搜索长")},   // 20261007 ZJH 键 searchLen 的标签
        {QStringLiteral("projectLen"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "投影长")},  // 20261007 ZJH 键 projectLen 的标签
        {QStringLiteral("searchRotation"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "搜索方向（弧度）")},  // 20261007 ZJH 键 searchRotation 的标签
        {QStringLiteral("contrast"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "对比度")},    // 20261007 ZJH 键 contrast 的标签
        {QStringLiteral("filterHalfWidth"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "滤波半宽")},  // 20261007 ZJH 键 filterHalfWidth 的标签
        {QStringLiteral("outPointNum"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "剔除点数")},  // 20261007 ZJH 键 outPointNum 的标签
        {QStringLiteral("polarity"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "极性（0 暗→亮 / 1 亮→暗 / 2 不关心）")},  // 20261007 ZJH 键 polarity 的标签
        {QStringLiteral("sortByScore"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "按分数排序")},  // 20261007 ZJH 键 sortByScore 的标签
        {QStringLiteral("dualEdge"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "双边缘")},    // 20261007 ZJH 键 dualEdge 的标签
        {QStringLiteral("fitPointIndex"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "拟合点序号")},  // 20261007 ZJH 键 fitPointIndex 的标签
        {QStringLiteral("mask"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "逐卡尺掩模（1 = 不用）")},  // 20261007 ZJH 键 mask 的标签
        {QStringLiteral("judgeGray"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "灰度管控")},  // 20261007 ZJH 键 judgeGray 的标签
        {QStringLiteral("enable"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "启用")},        // 20261007 ZJH 键 enable 的标签
        {QStringLiteral("low"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "下限")},           // 20261007 ZJH 键 low 的标签
        {QStringLiteral("high"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "上限")},          // 20261007 ZJH 键 high 的标签
        {QStringLiteral("start"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "起始")},         // 20261007 ZJH 键 start 的标签
        {QStringLiteral("length"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "跨度")},        // 20261007 ZJH 键 length 的标签
        {QStringLiteral("centerX"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "中心 X")},     // 20261007 ZJH 键 centerX 的标签
        {QStringLiteral("centerY"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "中心 Y")},     // 20261007 ZJH 键 centerY 的标签
        {QStringLiteral("radius"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "半径")},        // 20261007 ZJH 键 radius 的标签
        {QStringLiteral("arcStart"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "起始角（弧度）")},  // 20261007 ZJH 键 arcStart 的标签
        {QStringLiteral("arcSpan"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "张角（弧度）")},  // 20261007 ZJH 键 arcSpan 的标签
        {QStringLiteral("outward"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "离心搜索")},   // 20261007 ZJH 键 outward 的标签
        {QStringLiteral("lineAngleType"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "角度类型（0 任意 / 1 水平 / 2 垂直）")},  // 20261007 ZJH 键 lineAngleType 的标签
        {QStringLiteral("corner"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "夹角与返回角")},  // 20261007 ZJH 键 corner 的标签
        {QStringLiteral("angleCheck"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "夹角检测")},  // 20261007 ZJH 键 angleCheck 的标签
        {QStringLiteral("angleReal"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "夹角真值（度）")},  // 20261007 ZJH 键 angleReal 的标签
        {QStringLiteral("angleRange"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "波动范围（度）")},  // 20261007 ZJH 键 angleRange 的标签
        {QStringLiteral("angleMode"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "夹角处理（0 判定 / 1 修正线 1 / 2 修正线 2）")},  // 20261007 ZJH 键 angleMode 的标签
        {QStringLiteral("searchAngle"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "返回角（0 粗定位 / 1 线 1 / 2 线 2）")},  // 20261007 ZJH 键 searchAngle 的标签
        {QStringLiteral("gray"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "灰度检测")},      // 20261007 ZJH 键 gray 的标签
        {QStringLiteral("xLength"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "X 长")},       // 20261007 ZJH 键 xLength 的标签
        {QStringLiteral("yLength"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "Y 长")},       // 20261007 ZJH 键 yLength 的标签
        {QStringLiteral("xRotation"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "旋转（弧度）")},  // 20261007 ZJH 键 xRotation 的标签
        {QStringLiteral("skew"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "斜切（弧度）")},  // 20261007 ZJH 键 skew 的标签
        {QStringLiteral("meanRange"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "均值上下限")},  // 20261007 ZJH 键 meanRange 的标签
        {QStringLiteral("minMean"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "均值下限")},   // 20261007 ZJH 键 minMean 的标签
        {QStringLiteral("maxMean"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "均值上限")},   // 20261007 ZJH 键 maxMean 的标签
        {QStringLiteral("stdRange"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "标准差上下限")},  // 20261007 ZJH 键 stdRange 的标签
        {QStringLiteral("minStd"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "标准差下限")},  // 20261007 ZJH 键 minStd 的标签
        {QStringLiteral("maxStd"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "标准差上限")},  // 20261007 ZJH 键 maxStd 的标签
        {QStringLiteral("filter"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "找线预处理")},  // 20261007 ZJH 键 filter 的标签
        {QStringLiteral("mode"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "方式")},          // 20261007 ZJH 键 mode 的标签
        {QStringLiteral("halfWidth"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "半宽")},     // 20261007 ZJH 键 halfWidth 的标签
        {QStringLiteral("circleResult"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "输出模式（0 圆心 / 1 水平直径 / 2 竖直直径）")},  // 20261007 ZJH 键 circleResult 的标签
        {QStringLiteral("centerOffset"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "圆心偏移")},  // 20261007 ZJH 键 centerOffset 的标签
        {QStringLiteral("coordMode"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "坐标系（0 直角 / 1 极坐标）")},  // 20261007 ZJH 键 coordMode 的标签
        {QStringLiteral("moveMode"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "偏移方式（0 像素 / 1 半径倍）")},  // 20261007 ZJH 键 moveMode 的标签
        {QStringLiteral("lengthX"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "偏移 X（像素）")},  // 20261007 ZJH 键 lengthX 的标签
        {QStringLiteral("lengthY"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "偏移 Y（像素）")},  // 20261007 ZJH 键 lengthY 的标签
        {QStringLiteral("radiusX"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "偏移 X（半径倍）")},  // 20261007 ZJH 键 radiusX 的标签
        {QStringLiteral("radiusY"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "偏移 Y（半径倍）")},  // 20261007 ZJH 键 radiusY 的标签
        {QStringLiteral("angle"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "极角（度）")},   // 20261007 ZJH 键 angle 的标签
        {QStringLiteral("radiusInspect"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "半径检测")},  // 20261007 ZJH 键 radiusInspect 的标签
        {QStringLiteral("min"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "下限")},           // 20261007 ZJH 键 min 的标签
        {QStringLiteral("max"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "上限")},           // 20261007 ZJH 键 max 的标签
        {QStringLiteral("cornerResult"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "输出模式（0..10）")},  // 20261007 ZJH 键 cornerResult 的标签
        {QStringLiteral("check"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "检查模板")},     // 20261007 ZJH 键 check 的标签
        {QStringLiteral("patternRect"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "区域训练框")},  // 20261007 ZJH 键 patternRect 的标签
        {QStringLiteral("quickRect"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "几何训练框")},  // 20261007 ZJH 键 quickRect 的标签
        {QStringLiteral("x"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "左")},               // 20261007 ZJH 键 x 的标签
        {QStringLiteral("y"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "上")},               // 20261007 ZJH 键 y 的标签
        {QStringLiteral("w"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "宽")},               // 20261007 ZJH 键 w 的标签
        {QStringLiteral("h"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "高")},               // 20261007 ZJH 键 h 的标签
        {QStringLiteral("modelX"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "参考点 X")},    // 20261007 ZJH 键 modelX 的标签
        {QStringLiteral("modelY"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "参考点 Y")},    // 20261007 ZJH 键 modelY 的标签
        {QStringLiteral("coarseScale"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "最粗金字塔层")},  // 20261007 ZJH 键 coarseScale 的标签
        {QStringLiteral("accuracy"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "精度（1 / 2 / 4）")},  // 20261007 ZJH 键 accuracy 的标签
        {QStringLiteral("trainAngleLow"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "训练角下限")},  // 20261007 ZJH 键 trainAngleLow 的标签
        {QStringLiteral("trainAngleHigh"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "训练角上限")},  // 20261007 ZJH 键 trainAngleHigh 的标签
        {QStringLiteral("cycleNumber"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "对称周期")},  // 20261007 ZJH 键 cycleNumber 的标签
        {QStringLiteral("grau"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "颗粒度")},        // 20261007 ZJH 键 grau 的标签
        {QStringLiteral("noiseThre"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "对比度阈值")},  // 20261007 ZJH 键 noiseThre 的标签
        {QStringLiteral("lengthThre"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "最短轮廓")},  // 20261007 ZJH 键 lengthThre 的标签
        {QStringLiteral("searchNum"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "个数")},     // 20261007 ZJH 键 searchNum 的标签
        {QStringLiteral("acceptScore"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "相似度")},  // 20261007 ZJH 键 acceptScore 的标签
        {QStringLiteral("searchAngleLow"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "搜索角下限")},  // 20261007 ZJH 键 searchAngleLow 的标签
        {QStringLiteral("searchAngleHigh"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "搜索角上限")},  // 20261007 ZJH 键 searchAngleHigh 的标签
        {QStringLiteral("sizeLow"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "缩放下限")},   // 20261007 ZJH 键 sizeLow 的标签
        {QStringLiteral("sizeHigh"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "缩放上限")},  // 20261007 ZJH 键 sizeHigh 的标签
        {QStringLiteral("sharpEnable"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "清晰度复核")},  // 20261007 ZJH 键 sharpEnable 的标签
        {QStringLiteral("sharpThre"), QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "清晰度阈值")}};  // 20261007 ZJH 键 sharpThre 的标签
    const auto it = s_map.constFind(strKey);                                     // 20261007 ZJH 查表
    return it == s_map.constEnd() ? strKey : QCoreApplication::translate("quartz::ui::BvTemplateEdit", it.value());   // 20261007 ZJH 不认识的原样
}

// 20261031 ZJH 精定位配置摊平成表的行（组与叶子）
QVector<BvFineRow> bvFineRows(const QJsonObject& fine) {
    QVector<BvFineRow> vec;                                                      // 20261007 ZJH 输出
    flattenFine(fine, QString(), 0, &vec);                                       // 20261007 ZJH 递归摊平
    return vec;                                                                  // 20261007 ZJH 交回
}

// 20261031 ZJH 用户在一格里敲的字换成与原值同类型的值，认不出说原因
bool bvFineParseCell(const QJsonValue& original, const QString& strText, QJsonValue* pOut, QString* pErr) {
    if (original.isBool()) {   // 20261007 ZJH 布尔：是 / 否、1 / 0、true / false
        bool b = false;                                                          // 20261007 ZJH 结果
        if (!parseBoolText(strText, &b)) {                                                          // 20261007 ZJH 认不出
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "「%1」不是 是 / 否（也认 1 / 0）").arg(strText.trimmed());  // 20261007 ZJH 交出原因（给人看的话）
            return false;                                                        // 20261007 ZJH 认不出
        }
        *pOut = QJsonValue(b);                                                   // 20261007 ZJH 交出
        return true;                                                             // 20261007 ZJH 成功
    }
    if (original.isDouble()) {   // 20261007 ZJH 数
        bool bOk = false;                                                        // 20261007 ZJH 是不是数
        const double d = strText.trimmed().toDouble(&bOk);                       // 20261007 ZJH 解析
        if (!bOk || !std::isfinite(d)) {                                                            // 20261007 ZJH 不是有限的数
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "「%1」不是数").arg(strText.trimmed());  // 20261007 ZJH 交出原因（给人看的话）
            return false;                                                        // 20261007 ZJH 认不出
        }
        *pOut = QJsonValue(d);                                                   // 20261007 ZJH 交出（整数值写出 JSON 时不带小数点）
        return true;                                                             // 20261007 ZJH 成功
    }
    if (original.isArray()) {   // 20261007 ZJH 逐卡尺掩模：空格或逗号分开的 1 / 0
        QJsonArray arr;                                                          // 20261007 ZJH 结果
        const QStringList lst = strText.split(QRegularExpression(QStringLiteral("[\\s,，]+")), Qt::SkipEmptyParts);   // 20261007 ZJH 拆（全角逗号也认）i18n: skip
        for (const QString& s : lst) {   // 20261007 ZJH 逐个
            bool b = false;                                                      // 20261007 ZJH 这一个
            if (!parseBoolText(s, &b)) {                                                            // 20261007 ZJH 这一个认不出
                if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "掩模只收 1 / 0，「%1」认不出").arg(s);  // 20261007 ZJH 交出原因（给人看的话）
                return false;                                                    // 20261007 ZJH 认不出
            }
            arr.append(b);                                                       // 20261007 ZJH 收下
        }
        *pOut = arr;                                                             // 20261007 ZJH 交出（空文本 = 不掩模）
        return true;                                                             // 20261007 ZJH 成功
    }
    if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "这一格不能直接改");                                    // 20261007 ZJH 组行 / 文本
    return false;                                                                // 20261007 ZJH 拒绝
}

// 20261031 ZJH 一格的显示文字：布尔写是或否、数按 12 位有效数字、掩模写空格分开的 1 与 0，都能被上面的解析原样认回
QString bvFineCellText(const QJsonValue& value) {
    if (value.isBool()) return value.toBool() ? QCoreApplication::translate("quartz::ui::BvTemplateEdit", "是") : QCoreApplication::translate("quartz::ui::BvTemplateEdit", "否");             // 20261007 ZJH 布尔
    if (value.isDouble()) return QString::number(value.toDouble(), 'g', 12);     // 20261007 ZJH 数（12 位有效数字：2.5 → "2.5"、20 → "20"）
    if (value.isArray()) {   // 20261007 ZJH 掩模：1 / 0 空格分开
        QStringList lst;                                                         // 20261007 ZJH 逐个
        for (const QJsonValue& v : value.toArray()) lst << (v.toBool() ? QStringLiteral("1") : QStringLiteral("0"));  // 20261007 ZJH 逐个 1 / 0
        return lst.join(QLatin1Char(' '));                                       // 20261007 ZJH 交回
    }
    return value.toString();   // 20261007 ZJH 其余照字面
}

// 20261031 ZJH 两份模板在给定的键上是否相同
bool bvSameTemplate(const QVariantMap& a, const QVariantMap& b, const QStringList& lstKeys) {
    for (const QString& k : lstKeys) {   // 20261007 ZJH 逐键
        if (k == bvKeyFine()) {   // 20261007 ZJH 精定位文本去首尾空白比（插件也这样读）
            if (a.value(k).toString().trimmed() != b.value(k).toString().trimmed()) return false;   // 20261007 ZJH 文本不同
            continue;                                                                               // 20261007 ZJH 下一个
        }
        if (!sameJson(QJsonValue::fromVariant(a.value(k)), QJsonValue::fromVariant(b.value(k)))) return false;   // 20261007 ZJH 按值比
    }
    return true;   // 20261007 ZJH 全同
}

// 20261031 ZJH 一个 BV 工位全部位置的模板入口（目标、对象、标定、虚拟对象，没映射的不列）
QVector<BvTemplateEntry> bvTemplateEntries(const QJsonObject& alignSegment, const QString& strWorkstation) {
    QVector<BvTemplateEntry> vec;                                                // 20261007 ZJH 输出
    align::AlignConfig cfg;                                                      // 20261007 ZJH 对位配置
    QString strErr;                                                              // 20261007 ZJH 解析原因（不报：段坏了就没有入口）
    if (!align::AlignConfig::fromJson(alignSegment, &cfg, &strErr)) return vec;  // 20261007 ZJH 坏段：空表
    const align::AlignWorkstationConfig* pWs = cfg.workstation(strWorkstation);  // 20261007 ZJH 这个 BV 工位
    if (!pWs) return vec;                                                        // 20261007 ZJH 没有：空表
    QVector<align::AlignPositionConfig> vecPos = pWs->vecPositions;              // 20261007 ZJH 位置映射（按位置号排）
    std::sort(vecPos.begin(), vecPos.end(), [](const align::AlignPositionConfig& a, const align::AlignPositionConfig& b) { return a.nIndex < b.nIndex; });  // 20261007 ZJH 按位置号
    for (const align::AlignPositionConfig& pos : vecPos) {   // 20261007 ZJH 逐个位置
        // 20261007 ZJH 四类 Mark 按 BV 产品管理页的顺序（目标 / 对象 / 标定 / 虚拟对象）；没映射的不列
        const std::pair<const align::AlignMarkRef*, const char*> arrKinds[] = {                     // 20261007 ZJH 四类 Mark（类别名）
            {&pos.target, QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "目标")},                 // 20261007 ZJH 目标
            {&pos.object, QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "对象")},                 // 20261007 ZJH 对象
            {&pos.calib, QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "标定")},                  // 20261007 ZJH 标定
            {&pos.virtualObject, QT_TRANSLATE_NOOP("quartz::ui::BvTemplateEdit", "虚拟对象")}};     // 20261007 ZJH 虚拟对象
        for (const auto& kind : arrKinds) {   // 20261007 ZJH 逐类
            if (kind.first->strNode.isEmpty()) continue;                         // 20261007 ZJH 这一类不做
            vec.push_back(BvTemplateEntry{pos.nIndex, QCoreApplication::translate("quartz::ui::BvTemplateEdit", kind.second), pos.strStation, kind.first->strNode});  // 20261007 ZJH 收下一个入口
        }
    }
    return vec;   // 20261007 ZJH 交回
}

// 20261031 ZJH 右键菜单里一个入口的文字：「位置 N · 类别（节点）」
QString bvTemplateEntryLabel(const BvTemplateEntry& e) {
    return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "位置 %1 · %2（%3）").arg(e.nPosition + 1).arg(e.strKind, e.strNode);   // 20261007 ZJH 位置 1 起
}

// ============================================================================
// 20261007 ZJH 编辑器
// ============================================================================

BvTemplateEditor::BvTemplateEditor(vision::Solution& solution, const vision::ToolRegistry& registry)
    : m_solution(solution), m_registry(registry) {}

bool BvTemplateEditor::hooksReady() const { return m_hooks.fnDefaultTemplate && m_hooks.fnCheckTemplate; }   // 20261007 ZJH 两个必需钩子

// 20261031 ZJH 节点在方案里且是 BV 粗定位
bool BvTemplateEditor::isBvNode(const QString& strStation, const QString& strNode) const {
    const vision::FlowNode* pNode = nodeOf(m_solution, strStation, strNode);     // 20261007 ZJH 节点
    return pNode && pNode->strType == bvRoughLocateType();                       // 20261007 ZJH 是 BV 粗定位
}

// 20261031 ZJH 按品种管模板：BV 节点且品种模板非空
bool BvTemplateEditor::perProduct(const QString& strStation, const QString& strNode) const {
    return isBvNode(strStation, strNode) && !productSets(strStation, strNode).isEmpty();   // 20261007 ZJH 品种模板非空
}

// 20261031 ZJH 模板级键：钩子给的缺省模板的键（没接钩子为空）
QStringList BvTemplateEditor::templateKeys() const {
    return m_hooks.fnDefaultTemplate ? m_hooks.fnDefaultTemplate().keys() : QStringList();   // 20261007 ZJH 缺省模板的键（字母序，稳定）
}

bool BvTemplateEditor::isTemplateKey(const QString& strKey) const { return templateKeys().contains(strKey); }   // 20261007 ZJH 查表

// 20261031 ZJH 节点参数的有效值：写过用写的，没写过用规格缺省
QVariant BvTemplateEditor::effectiveParam(const QString& strStation, const QString& strNode, const QString& strKey) const {
    const vision::FlowNode* pNode = nodeOf(m_solution, strStation, strNode);     // 20261007 ZJH 节点
    if (!pNode) return QVariant();                                               // 20261007 ZJH 不在方案里
    if (pNode->params.contains(strKey)) return pNode->params.value(strKey);      // 20261007 ZJH 写过：用写的
    for (const abi::ParamSpec& s : m_registry.paramSpecs(pNode->strType)) {      // 20261007 ZJH 没写过：规格缺省
        if (s.strKey == strKey) return s.varDefault;                                                // 20261007 ZJH 找到：规格缺省
    }
    return QVariant();   // 20261007 ZJH 规格里也没有
}

// 20261031 ZJH 编辑缓冲：顶层全部模板级键的有效值
QVariantMap BvTemplateEditor::flatTemplate(const QString& strStation, const QString& strNode) const {
    QVariantMap m;                                                               // 20261007 ZJH 输出
    for (const QString& k : templateKeys()) m.insert(k, effectiveParam(strStation, strNode, k));   // 20261007 ZJH 逐个模板级键
    return m;                                                                    // 20261007 ZJH 交回
}

// 20261031 ZJH 解析节点的品种模板（坏了为空表，原因交出）
BvProductSets BvTemplateEditor::productSets(const QString& strStation, const QString& strNode, QString* pErr) const {
    BvProductSets sets;                                                          // 20261007 ZJH 输出（坏了 = 空表，原因交 pErr）
    bvParseProducts(effectiveParam(strStation, strNode, bvKeyProducts()).toString(), &sets, pErr);  // 20261007 ZJH 坏了 = 空表，原因交 pErr
    return sets;                                                                 // 20261007 ZJH 交回
}

// 20261031 ZJH 编辑记账记的那一份（没记或坏了交回品种 -2）
BvSlotRef BvTemplateEditor::recordedTarget(const QString& strStation, const QString& strNode) const {
    BvSlotRef r;                                                                 // 20261007 ZJH 解析结果
    if (!bvSlotFromText(effectiveParam(strStation, strNode, bvKeyEditSlot()).toString(), &r)) return BvSlotRef{kNoRecord, 0};   // 20261007 ZJH 没记 / 坏了
    return r;                                                                    // 20261007 ZJH 记的
}

// 20261031 ZJH 缺省目标：对位当前品种有模板就是它的模板 0，否则下标最小的品种
BvSlotRef BvTemplateEditor::defaultTarget(const QString& strStation, const QString& strNode) const {
    const BvProductSets sets = productSets(strStation, strNode);                 // 20261007 ZJH 品种模板
    if (sets.isEmpty()) return BvSlotRef{-1, 0};                                 // 20261007 ZJH 不分品种：顶层模板 0
    const int nCur = alignCurrentProduct(strStation, strNode);                   // 20261007 ZJH 对位当前品种
    if (sets.contains(nCur)) return BvSlotRef{nCur, 0};                          // 20261007 ZJH 它有模板：就它（BV 打开模板设置看的就是当前产品的）
    return BvSlotRef{sets.firstKey(), 0};                                        // 20261007 ZJH 否则下标最小的（同导入定顶层的口径）
}

// 20261031 ZJH 条上显示的目标：记的有效就用它，否则缺省目标
BvSlotRef BvTemplateEditor::currentTarget(const QString& strStation, const QString& strNode) const {
    const BvProductSets sets = productSets(strStation, strNode);                 // 20261007 ZJH 品种模板
    if (sets.isEmpty()) return BvSlotRef{-1, 0};                                 // 20261007 ZJH 不分品种
    const BvSlotRef rec = recordedTarget(strStation, strNode);                   // 20261007 ZJH 记的
    if (rec.nProduct >= 0 && bvSlotConfigured(sets, rec)) return rec;            // 20261007 ZJH 记的有效
    return defaultTarget(strStation, strNode);                                   // 20261007 ZJH 没记 / 那一份没了：缺省目标
}

// 20261031 ZJH 写回目标：缓冲载入的那一份，按品种的节点没记过账返回假
bool BvTemplateEditor::writeTarget(const QString& strStation, const QString& strNode, BvSlotRef* pOut) const {
    const BvProductSets sets = productSets(strStation, strNode);                 // 20261007 ZJH 品种模板
    if (sets.isEmpty()) {   // 20261007 ZJH 不分品种：缓冲就是本体（顶层模板 0），没有「写回」可言，但目标是确定的
        if (pOut) *pOut = BvSlotRef{-1, 0};                                      // 20261007 ZJH 顶层
        return true;                                                             // 20261007 ZJH 确定
    }
    const BvSlotRef rec = recordedTarget(strStation, strNode);                   // 20261007 ZJH 记的
    if (rec.nProduct < 0 || !bvSlotConfigured(sets, rec)) return false;          // 20261007 ZJH 没记过 / 记的那一份没了：不知道缓冲属于哪一份
    if (pOut) *pOut = rec;                                                       // 20261007 ZJH 交出
    return true;                                                                 // 20261007 ZJH 确定
}

// 20261031 ZJH 节点映射在哪个 BV 工位、哪个位置、哪一类 Mark，没映射返回假
bool BvTemplateEditor::positionOf(const QString& strStation, const QString& strNode, QString* pWs, int* pPos, QString* pKind) const {
    align::AlignConfig cfg;                                                      // 20261007 ZJH 对位配置
    QString strErr;                                                              // 20261007 ZJH 解析原因（不报：没有对位就是空）
    if (!align::AlignConfig::fromJson(m_solution.align, &cfg, &strErr)) return false;   // 20261007 ZJH 段坏了 / 没有
    for (const align::AlignWorkstationConfig& ws : cfg.vecWorkstations) {   // 20261007 ZJH 逐个 BV 工位
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {     // 20261007 ZJH 逐个位置
            if (pos.strStation != strStation) continue;                          // 20261007 ZJH 不是这个 Quartz 工位
            // 20261007 ZJH 四类 Mark 按目标 / 对象 / 标定 / 虚拟对象的顺序找映射到这个节点的那一类
            const std::pair<const align::AlignMarkRef*, const char*> arrKinds[] = {
                {&pos.target, "target"}, {&pos.object, "object"}, {&pos.calib, "calib"}, {&pos.virtualObject, "virtualObject"}};   // 20261007 ZJH 四类
            for (const auto& kind : arrKinds) {   // 20261007 ZJH 逐类
                if (kind.first->strNode != strNode) continue;                    // 20261007 ZJH 不是这一类
                if (pWs) *pWs = ws.strName;                                      // 20261007 ZJH BV 工位
                if (pPos) *pPos = pos.nIndex;                                    // 20261007 ZJH 位置号
                if (pKind) *pKind = QString::fromLatin1(kind.second);            // 20261007 ZJH 类别
                return true;                                                     // 20261007 ZJH 找到
            }
        }
    }
    return false;   // 20261007 ZJH 没映射
}

// 20261031 ZJH 映射了这个节点的 BV 工位（没有为空串）
QString BvTemplateEditor::workstationOf(const QString& strStation, const QString& strNode) const {
    QString strWs;                                                               // 20261007 ZJH BV 工位
    return positionOf(strStation, strNode, &strWs, nullptr, nullptr) ? strWs : QString();   // 20261007 ZJH 映射了才有
}

// 20261031 ZJH 对位运行数据品种表里的全部品种下标
QVector<int> BvTemplateEditor::alignProducts(const QString& strStation, const QString& strNode) const {
    QVector<int> vec;                                                            // 20261007 ZJH 输出
    if (!m_hooks.fnStore) return vec;                                            // 20261007 ZJH 没接运行数据
    const QString strWs = workstationOf(strStation, strNode);                    // 20261007 ZJH BV 工位
    if (strWs.isEmpty()) return vec;                                             // 20261007 ZJH 不在对位里
    align::AlignDataStore* pStore = m_hooks.fnStore(strWs);                      // 20261007 ZJH 运行数据
    if (!pStore || !pStore->isLoaded()) return vec;                              // 20261007 ZJH 没装好
    for (int i = 0; i < pStore->productCount(); ++i) vec.push_back(i);           // 20261007 ZJH 0..N−1
    return vec;                                                                  // 20261007 ZJH 交回
}

// 20261031 ZJH 那个 BV 工位的当前品种（不知道为 -1）
int BvTemplateEditor::alignCurrentProduct(const QString& strStation, const QString& strNode) const {
    if (!m_hooks.fnStore) return -1;                                             // 20261007 ZJH 没接运行数据
    const QString strWs = workstationOf(strStation, strNode);                    // 20261007 ZJH BV 工位
    if (strWs.isEmpty()) return -1;                                              // 20261007 ZJH 不在对位里
    align::AlignDataStore* pStore = m_hooks.fnStore(strWs);                      // 20261007 ZJH 运行数据
    if (!pStore || !pStore->isLoaded()) return -1;                               // 20261007 ZJH 没装好
    return pStore->currentIndex();                                               // 20261007 ZJH 当前品种
}

// 20261031 ZJH 品种下拉的各项：有模板的与运行数据里的品种都列，按下标排
QVector<BvTemplateEditor::ProductChoice> BvTemplateEditor::productChoices(const QString& strStation, const QString& strNode) const {
    const BvProductSets sets = productSets(strStation, strNode);                 // 20261007 ZJH 有模板的品种
    QSet<int> setIdx;                                                            // 20261007 ZJH 列哪些下标
    for (auto it = sets.cbegin(); it != sets.cend(); ++it) setIdx.insert(it.key());   // 20261007 ZJH 有模板的都列
    QStringList lstNames;                                                        // 20261007 ZJH 运行数据里的品种名（下标对齐）
    const QString strWs = workstationOf(strStation, strNode);                    // 20261007 ZJH BV 工位
    align::AlignDataStore* pStore = (m_hooks.fnStore && !strWs.isEmpty()) ? m_hooks.fnStore(strWs) : nullptr;   // 20261007 ZJH 运行数据
    if (pStore && pStore->isLoaded()) {   // 20261007 ZJH 有运行数据：品种表里的全列（没有模板的也列，好新建）
        const std::shared_ptr<const align::AlignProductTable> pTable = pStore->products();   // 20261007 ZJH 品种表快照
        for (int i = 0; i < pTable->vecProducts.size(); ++i) {                                      // 20261007 ZJH 品种表的每一个
            setIdx.insert(i);                                                    // 20261007 ZJH 列上
            lstNames << pTable->vecProducts.at(i).strName;                       // 20261007 ZJH 名字
        }
    }
    const int nCur = alignCurrentProduct(strStation, strNode);                   // 20261007 ZJH 当前品种
    QList<int> lstIdx = setIdx.values();                                         // 20261007 ZJH 排序
    std::sort(lstIdx.begin(), lstIdx.end());                                                        // 20261007 ZJH 按下标排
    QVector<ProductChoice> vec;                                                  // 20261007 ZJH 输出
    for (int i : lstIdx) {   // 20261007 ZJH 逐个品种
        ProductChoice c;                                                         // 20261007 ZJH 一项
        c.nProduct = i;                                                                             // 20261007 ZJH 下标
        c.bHasTemplates = sets.contains(i);                                                         // 20261007 ZJH 这里有没有它的模板
        c.bCurrent = (i == nCur);                                                                   // 20261007 ZJH 是不是当前品种
        c.strLabel = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1").arg(i + 1);                                   // 20261007 ZJH 1 起编号（与对位窗口、导入报告一致）
        const QString strName = i < lstNames.size() ? lstNames.at(i) : QString();   // 20261007 ZJH 名字
        if (!strName.isEmpty() && strName != align::alignDefaultProductName()) c.strLabel += QCoreApplication::translate("quartz::ui::BvTemplateEdit", "（%1）").arg(strName);   // 20261007 ZJH 起过名才带
        if (c.bCurrent) c.strLabel += QCoreApplication::translate("quartz::ui::BvTemplateEdit", " · 当前");                             // 20261007 ZJH 当前品种
        if (!c.bHasTemplates) c.strLabel += QCoreApplication::translate("quartz::ui::BvTemplateEdit", " · 无模板");                     // 20261007 ZJH 这里没有它的模板
        vec.push_back(c);                                                                           // 20261007 ZJH 收下
    }
    return vec;   // 20261007 ZJH 交回
}

// 20261031 ZJH 规范化一份模板：从 BV 缺省起换上模板级键，再按规格校验与钳位
bool BvTemplateEditor::normalizeTemplate(const QVariantMap& raw, QVariantMap* pOut, QString* pErr) const {
    if (!m_hooks.fnDefaultTemplate) {   // 20261007 ZJH 没接钩子
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "按品种编辑模板没有接上（组合根没注入钩子）");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    QVariantMap m = m_hooks.fnDefaultTemplate();                                 // 20261007 ZJH 从 BV 新建缺省起
    for (auto it = raw.cbegin(); it != raw.cend(); ++it) {   // 20261007 ZJH 只取模板级键（candidates 等别的键不混进来）
        if (m.contains(it.key())) m.insert(it.key(), it.value());                                   // 20261007 ZJH 是模板级键才换
    }
    abi::ParamSet ps;                                                            // 20261007 ZJH 交给单键校验
    for (auto it = m.cbegin(); it != m.cend(); ++it) ps.set(it.key(), it.value());                  // 20261007 ZJH 逐键放进参数集
    QVector<abi::ParamSpec> vecSub;                                              // 20261007 ZJH 模板级键的那部分规格
    for (const abi::ParamSpec& s : m_registry.paramSpecs(bvRoughLocateType())) {                    // 20261007 ZJH 逐个规格
        if (m.contains(s.strKey)) vecSub.push_back(s);                                              // 20261007 ZJH 模板级键的规格
    }
    if (!abi::ParamSet::validate(vecSub, ps, pErr)) return false;               // 20261007 ZJH 钳位、枚举越表拒绝（与 setParam 同一个）
    if (pOut) *pOut = ps.toMap();                                                // 20261007 ZJH 交出
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 一份模板合不合法：先单键规范化，再跨键校验
bool BvTemplateEditor::checkTemplate(const QVariantMap& tpl, QString* pErr) const {
    QVariantMap norm;                                                            // 20261007 ZJH 规范化之后
    if (!normalizeTemplate(tpl, &norm, pErr)) return false;                      // 20261007 ZJH 单键
    if (!m_hooks.fnCheckTemplate) {   // 20261007 ZJH 没接钩子
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "按品种编辑模板没有接上（组合根没注入钩子）");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    return m_hooks.fnCheckTemplate(norm, pErr);                                  // 20261007 ZJH 跨键（插件同一个函数）
}

// 20261031 ZJH 写一个节点参数（走方案的校验、热更新、审计）
bool BvTemplateEditor::writeParam(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) {
    QStringList lstFixes;                                                        // 20261007 ZJH 钳位说明（这里写的都是校验过的值，不会有）
    return m_solution.setParam(strStation, strNode, strKey, value, m_registry, pErr, &lstFixes);   // 20261007 ZJH 校验 / 热更新 / 审计同一条路
}

// 20261031 ZJH 整份品种模板一次写回节点
bool BvTemplateEditor::writeProducts(const QString& strStation, const QString& strNode, const BvProductSets& sets, QString* pErr) {
    return writeParam(strStation, strNode, bvKeyProducts(), bvProductsText(sets), pErr);   // 20261007 ZJH 整份品种模板一次写（插件只让变了的那一份失效）
}

// 20261031 ZJH 给人看的一份模板名：「品种 N · 模板 0」或「顶层模板 0」
QString BvTemplateEditor::slotName(const BvSlotRef& r) const {
    if (r.nProduct < 0) return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "顶层模板 0");                                 // 20261007 ZJH 不分品种
    return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 · %2").arg(r.nProduct + 1).arg(bvSlotLabel(r.nSlot));     // 20261007 ZJH 1 起编号
}

// 20261031 ZJH 缓冲与目标模板不同的键（只收真变了的）
bool BvTemplateEditor::flatDiff(const QString& strStation, const QString& strNode, const QVariantMap& tpl, QVariantMap* pDiff, QString* pErr) const {
    pDiff->clear();                                                              // 20261007 ZJH 先清
    QVariantMap norm;                                                            // 20261007 ZJH 规范化的目标模板
    if (!normalizeTemplate(tpl, &norm, pErr)) return false;                      // 20261007 ZJH 品种模板里的值都能过单键（节点收得下它），防御
    const QVariantMap flat = flatTemplate(strStation, strNode);                  // 20261007 ZJH 此刻的缓冲
    for (const QString& k : templateKeys()) {   // 20261007 ZJH 逐键：只收不同的（审计与热更新只记真变了的）
        if (bvSameTemplate(flat, norm, {k})) continue;                           // 20261007 ZJH 相同：不写
        pDiff->insert(k, norm.value(k));                                         // 20261007 ZJH 要写的值
    }
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 把一份模板载入缓冲并记账，一次批量写、审计记一条
bool BvTemplateEditor::loadTarget(const QString& strStation, const QString& strNode, const BvSlotRef& r, QString* pErr, bool* pWrote, QStringList* pDropped) {
    if (pWrote) *pWrote = false;                                                 // 20261007 ZJH 先当没写
    if (pDropped) pDropped->clear();                                             // 20261007 ZJH 先清
    const BvProductSets sets = productSets(strStation, strNode);                 // 20261007 ZJH 品种模板
    if (!bvSlotConfigured(sets, r)) {   // 20261007 ZJH 那一份没有模板
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "%1 还没有模板：先新建").arg(slotName(r));  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                            // 20261007 ZJH 拒绝
    }
    QVariantMap mapBatch;                                                        // 20261007 ZJH 一次批量写的全部键
    if (!flatDiff(strStation, strNode, bvSlotTemplate(sets, r).toVariantMap(), &mapBatch, pErr)) return false;   // 20261007 ZJH 缓冲与那一份不同的键
    if (pDropped) *pDropped = mapBatch.keys();                                   // 20261007 ZJH 被盖掉的缓冲键（记账键不算）
    const QString strOldRec = effectiveParam(strStation, strNode, bvKeyEditSlot()).toString();   // 20261007 ZJH 原来记的账
    if (strOldRec != bvSlotText(r)) mapBatch.insert(bvKeyEditSlot(), bvSlotText(r));   // 20261007 ZJH 记账（与载入同一批）
    if (mapBatch.isEmpty()) return true;                                         // 20261007 ZJH 对上了、账也记过：一个字不写
    // 20261007 ZJH 审计合成一条：从哪一份切到哪一份、载入了几个键（评审 M5：不再逐键记十几条）
    BvSlotRef recOld;                                                            // 20261007 ZJH 原来记的那一份
    // 20261031 ZJH 改前一栏：原来记过账就写那一份的名字，否则如实说没记过
    const QString strFrom = bvSlotFromText(strOldRec, &recOld) ? slotName(recOld)
                                                               : QCoreApplication::translate("quartz::ui::BvTemplateEdit", "（没记过编辑目标）");   // 20261007 ZJH 改前一栏
    const int nKeys = static_cast<int>(mapBatch.size()) - (mapBatch.contains(bvKeyEditSlot()) ? 1 : 0);   // 20261007 ZJH 载入的模板级键数
    // 20261007 ZJH P2-5a 复审 Minor 2：一个模板参数都没载（缓冲本来就与那一份一致，只补记账）——审计如实写「记录编辑目标」，
    // 与真正的载入分开（原来写「载入 0 个模板参数」，读审计的人会以为载入出了问题）
    const QString strTo = nKeys > 0
                              ? QCoreApplication::translate("quartz::ui::BvTemplateEdit", "编辑目标切到 %1（载入 %2 个模板参数）").arg(slotName(r)).arg(nKeys)   // 20261007 ZJH 真载入
                              : QCoreApplication::translate("quartz::ui::BvTemplateEdit", "记录编辑目标 %1（缓冲与它一致，没有载入参数）").arg(slotName(r));    // 20261007 ZJH 只记账
    if (!m_solution.setParams(strStation, strNode, mapBatch, m_registry, pErr, strFrom, strTo)) return false;   // 20261007 ZJH 一次批量写（工位只入队一份参数）
    if (pWrote) *pWrote = true;                                                  // 20261007 ZJH 写过
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 缓冲与当前目标对齐：对不上就按品种模板重载，绝不反向
bool BvTemplateEditor::syncFlat(const QString& strStation, const QString& strNode, bool* pReloaded, QString* pErr, QStringList* pDropped) {
    if (pReloaded) *pReloaded = false;                                           // 20261007 ZJH 先当没写
    if (pDropped) pDropped->clear();                                             // 20261007 ZJH 先清
    if (!isBvNode(strStation, strNode) || !hooksReady()) return true;            // 20261007 ZJH 不归本层 / 没接钩子：什么都不做
    QString strParseErr;                                                         // 20261007 ZJH 品种模板坏了的原因
    const BvProductSets sets = productSets(strStation, strNode, &strParseErr);   // 20261007 ZJH 品种模板
    if (!strParseErr.isEmpty()) {   // 20261007 ZJH 坏了：不碰缓冲（节点自己会拒收整份参数并报）
        if (pErr) *pErr = strParseErr;                                                              // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    if (sets.isEmpty()) return true;                                             // 20261007 ZJH 不分品种：缓冲就是模板本身
    const BvSlotRef target = currentTarget(strStation, strNode);                 // 20261007 ZJH 该是哪一份（记的有效就是它，否则缺省目标）
    // 20261007 ZJH 缓冲按那一份重载（对上了一个键都不写）。绝不反向——品种模板是产线在用的，缓冲只是副本。
    // 20261007 ZJH 评审 C1：同一批里**记账**（editSlot = 这一份）——之后的写回只认它，PLC 再切品种也不会漂走。
    // 原来「没记过的不补记」：缓冲不属于任何一份，写回时现算「对位当前品种」当目标，PLC 一切品种就整套盖到别的品种上
    return loadTarget(strStation, strNode, target, pErr, pReloaded, pDropped);   // 20261007 ZJH 载入 + 记账（一次批量写）
}

// 20261031 ZJH 记过账才写回（没记过账的缓冲不属于任何一份）
bool BvTemplateEditor::mirrorIfRecorded(const QString& strStation, const QString& strNode, QString* pErr) {
    if (!perProduct(strStation, strNode)) return true;                           // 20261007 ZJH 不分品种：没有可写回的
    if (!writeTarget(strStation, strNode, nullptr)) return true;                 // 20261007 ZJH 没记过账：缓冲不属于任何一份，不写
    return mirror(strStation, strNode, nullptr, pErr);                           // 20261007 ZJH 记过：写回它
}

// 20261031 ZJH 把缓冲写回它记的那一份品种模板，不合法或相同都不写
bool BvTemplateEditor::mirror(const QString& strStation, const QString& strNode, bool* pWrote, QString* pErr) {
    if (pWrote) *pWrote = false;                                                 // 20261007 ZJH 先当没写
    if (!perProduct(strStation, strNode)) return true;                           // 20261007 ZJH 不分品种 / 不是 BV 节点：缓冲就是本体，没有可写回的
    if (!hooksReady()) {   // 20261007 ZJH 没接钩子
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "按品种编辑模板没有接上（组合根没注入钩子）");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    BvSlotRef target;                                                            // 20261007 ZJH 写回哪一份
    // 20261007 ZJH 评审 C1：只写缓冲载入的那一份（editSlot 记的）。没记过账就拒写——绝不现算缺省目标（对位当前品种会随 PLC 切品种漂走）
    if (!writeTarget(strStation, strNode, &target)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "还不知道下面这套参数属于哪个品种的哪一份：先在「BV 模板」条上选品种 / 模板槽（这次改动没写回）");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 拒写
    }
    const QVariantMap flat = flatTemplate(strStation, strNode);                  // 20261007 ZJH 缓冲
    QString strWhy;                                                              // 20261007 ZJH 不合法的原因
    QVariantMap norm;                                                            // 20261007 ZJH 规范化的缓冲
    // 20261007 ZJH 先过插件同一套规则：不合法不写（产线那份不被坏值盖掉），点名是哪一份、哪个键
    if (!normalizeTemplate(flat, &norm, &strWhy) || !m_hooks.fnCheckTemplate(norm, &strWhy)) {      // 20261007 ZJH 单键 + 跨键
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "%1 没有写回：%2").arg(slotName(target), strWhy);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    BvProductSets sets = productSets(strStation, strNode);                       // 20261007 ZJH 品种模板
    QVariantMap normOld;                                                         // 20261007 ZJH 那一份规范化之后
    // 20261007 ZJH 那一份与缓冲相同：不写（不白白置脏、不让节点白判一次失效）
    if (normalizeTemplate(bvSlotTemplate(sets, target).toVariantMap(), &normOld, nullptr) && bvSameTemplate(norm, normOld, templateKeys())) return true;  // 20261007 ZJH 与那一份相同：不写
    if (!bvSetSlotTemplate(&sets, target, QJsonObject::fromVariantMap(norm), pErr)) return false;   // 20261007 ZJH 换上缓冲
    if (!writeProducts(strStation, strNode, sets, pErr)) return false;           // 20261007 ZJH 写回（节点只让这一份的懒训练缓存失效）
    if (pWrote) *pWrote = true;                                                  // 20261007 ZJH 写过
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 换编辑目标：记过账的先写回原目标，再载入新目标并记账，被盖掉的改动交出键名
bool BvTemplateEditor::selectTarget(const QString& strStation, const QString& strNode, const BvSlotRef& r, QString* pErr, QString* pNote,
                                    QStringList* pDropped) {
    if (pNote) pNote->clear();                                                   // 20261007 ZJH 先清
    if (pDropped) pDropped->clear();                                             // 20261007 ZJH P2-5a 复审 Minor 3：先清
    if (!perProduct(strStation, strNode)) {   // 20261007 ZJH 不分品种：只有顶层模板 0
        if (r == BvSlotRef{-1, 0}) return true;                                  // 20261007 ZJH 就是它
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "这个节点不分品种（品种模板为空）：先「新建品种模板」");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    if (!bvSlotConfigured(productSets(strStation, strNode), r)) {   // 20261007 ZJH 那一份没有模板：不动缓冲
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "%1 还没有模板：先新建").arg(slotName(r));  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    QString strMirrorErr;                                                        // 20261007 ZJH 写回原目标的问题
    // 20261007 ZJH P2-5a 复审 Minor 3：缓冲「本该属于」的那一份——记过账就是它，没记过账是条上显示的那一份（缺省目标）
    BvSlotRef rOwn;                                                              // 20261007 ZJH 缓冲本该属于的那一份
    if (!writeTarget(strStation, strNode, &rOwn)) rOwn = currentTarget(strStation, strNode);   // 20261007 ZJH 没记过账：显示的那一份
    // 20261007 ZJH 先把缓冲写回原目标（每次改动之后本来就写回过，这里兜底；评审 C1：记过账才写）；写不回去的坏值从没进过产线，换走即丢弃、说一句
    if (!mirrorIfRecorded(strStation, strNode, &strMirrorErr) && pNote) *pNote = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "没写回的改动已丢弃：%1").arg(strMirrorErr);  // 20261007 ZJH 写回原目标（失败只说一句）
    // 20261007 ZJH P2-5a 复审 Minor 3：写回之后缓冲与它本该属于的那一份还有不同的键 = 没写回的改动（写回被拒的坏值、没记账时改的），
    // 下面载入新目标会把它们盖掉——交出键名让条上点名（原来静默盖掉）
    if (pDropped) {
        QVariantMap mapDiff;                                                     // 20261007 ZJH 缓冲与那一份不同的键
        if (flatDiff(strStation, strNode, bvSlotTemplate(productSets(strStation, strNode), rOwn).toVariantMap(), &mapDiff, nullptr)) *pDropped = mapDiff.keys();   // 20261007 ZJH 交出键名
    }
    return loadTarget(strStation, strNode, r, pErr);                             // 20261007 ZJH 载入新目标并记账（一次批量写）
}

// 20261031 ZJH 新建一份模板：新品种或新候补，建好即选中它
bool BvTemplateEditor::createSlot(const QString& strStation, const QString& strNode, const BvSlotRef& r, NewFrom from, QString* pErr) {
    if (!isBvNode(strStation, strNode) || !hooksReady()) {   // 20261007 ZJH 不归本层 / 没接钩子
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "按品种编辑模板没有接上（组合根没注入钩子）");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    if (r.nProduct < 0 || r.nProduct > kMaxProductIndex || r.nSlot < 0 || r.nSlot > kMaxSlot) {   // 20261007 ZJH 目标越界
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "没有这一份模板：品种 %1 · 槽 %2").arg(r.nProduct + 1).arg(r.nSlot);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    BvProductSets sets = productSets(strStation, strNode);                       // 20261007 ZJH 品种模板（可能为空：这一下把节点变成按品种）
    if (bvSlotConfigured(sets, r)) {   // 20261007 ZJH 已经有了
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "%1 已经有模板了").arg(slotName(r));  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    if (r.nSlot > 0 && !sets.contains(r.nProduct)) {   // 20261007 ZJH 候补要先有模板 0
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 还没有模板 0，先建它再建候补").arg(r.nProduct + 1);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    // 20261007 ZJH 先把手上的改动写回（拷当前要拷的是写回之后那份；评审 C1：记过账才写）；写不回去就不建（不把坏值拷进新的一份）
    if (!mirrorIfRecorded(strStation, strNode, pErr)) return false;                                 // 20261007 ZJH 先写回手上的改动
    sets = productSets(strStation, strNode);                                     // 20261007 ZJH 写回之后重读
    const QVariantMap flat = flatTemplate(strStation, strNode);                  // 20261007 ZJH 缓冲（拷当前 / 缺省沿用工具类型都要它）
    const bool bConvert = sets.isEmpty();                                        // 20261007 ZJH 评审 M4：这一下把不分品种的节点转成按品种
    // 20261007 ZJH 顶层模板集（模板 0 = 缓冲 + 顶层候补）：转换时拷给每个品种、拷当前时拷给新品种
    QJsonObject oTopSet = QJsonObject::fromVariantMap(flat);                     // 20261007 ZJH 模板 0
    {
        const QJsonDocument docCand = QJsonDocument::fromJson(effectiveParam(strStation, strNode, bvKeyCandidates()).toString().toUtf8());   // 20261007 ZJH 顶层候补
        if (docCand.isArray()) oTopSet.insert(bvKeyCandidates(), docCand.array());   // 20261007 ZJH 有就带上
    }
    if (bConvert) {   // 20261007 ZJH 评审 M4：运行数据品种表里的别的品种原来都用顶层这一套——各拷一份，转换后不变成未训练
        for (int k : alignProducts(strStation, strNode)) {                       // 20261007 ZJH 逐个品种
            if (k != r.nProduct) sets.insert(k, oTopSet);                        // 20261007 ZJH 别的品种：拷顶层（r 那个品种下面按所选方式建）
        }
    }
    if (from == NewFrom::CopyCurrent) {   // 20261007 ZJH 拷
        if (r.nSlot == 0) {   // 20261007 ZJH 新品种：拷当前目标所在品种的整套（模板 0 + 候补）
            BvSlotRef cur;                                                       // 20261007 ZJH 当前目标（评审 C1：记过账的那一份；没记过按显示的那一份）
            if (!writeTarget(strStation, strNode, &cur)) cur = currentTarget(strStation, strNode);   // 20261007 ZJH 没记过：显示的那一份
            if (cur.nProduct >= 0 && !bConvert) {                                                   // 20261007 ZJH 原来按品种
                sets.insert(r.nProduct, sets.value(cur.nProduct));               // 20261007 ZJH 整套
            } else {   // 20261007 ZJH 原来不分品种：拷顶层模板 0 + 顶层候补
                sets.insert(r.nProduct, oTopSet);                                // 20261007 ZJH 收下
            }
        } else {   // 20261007 ZJH 新候补：拷本品种的模板 0
            if (!bvSetSlotTemplate(&sets, r, bvSlotTemplate(sets, BvSlotRef{r.nProduct, 0}), pErr)) return false;  // 20261007 ZJH 拷本品种模板 0
        }
    } else {   // 20261007 ZJH 缺省：BV 新建缺省，工具类型沿用当前这份，精定位空（= 该类型新建缺省），没有训练图
        QVariantMap d = m_hooks.fnDefaultTemplate();                             // 20261007 ZJH 新建缺省
        d.insert(bvKeyToolType(), flat.value(bvKeyToolType()));                  // 20261007 ZJH 工具类型沿用（这个位置用的是什么工具）
        QVariantMap norm;                                                        // 20261007 ZJH 规范化
        if (!normalizeTemplate(d, &norm, pErr)) return false;                                       // 20261007 ZJH 规范化
        if (!bvSetSlotTemplate(&sets, r, QJsonObject::fromVariantMap(norm), pErr)) return false;   // 20261007 ZJH 写进去
    }
    QString strWhy;                                                              // 20261007 ZJH 新那一份合不合法
    if (!checkTemplate(bvSlotTemplate(sets, r).toVariantMap(), &strWhy)) {                          // 20261007 ZJH 新那一份合不合法
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "%1 没有建成：%2").arg(slotName(r), strWhy);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    if (!writeProducts(strStation, strNode, sets, pErr)) return false;           // 20261007 ZJH 写进节点
    return loadTarget(strStation, strNode, r, pErr);                             // 20261007 ZJH 建好即选中（刚写回过，不再写回）
}

// 20261031 ZJH 「新建」把不分品种的节点转成按品种时，要为哪些品种生成模板（已按品种为空表）
QVector<int> BvTemplateEditor::productsForConvert(const QString& strStation, const QString& strNode, int nRequested) const {
    if (!isBvNode(strStation, strNode) || perProduct(strStation, strNode)) return {};   // 20261007 ZJH 已经按品种（或不是 BV）：不是转换
    QVector<int> vec = alignProducts(strStation, strNode);                      // 20261007 ZJH 运行数据品种表里的全部品种
    if (nRequested >= 0 && !vec.contains(nRequested)) vec.push_back(nRequested);  // 20261007 ZJH 点名建的那个（运行数据里没有也建）
    std::sort(vec.begin(), vec.end());                                           // 20261007 ZJH 按下标
    return vec;                                                                  // 20261007 ZJH 交回
}

// 20261031 ZJH 清掉一个候补（模板 0 不能清），正在编辑它就退回本品种的模板 0
bool BvTemplateEditor::clearSlot(const QString& strStation, const QString& strNode, const BvSlotRef& r, QString* pErr) {
    if (!perProduct(strStation, strNode)) {   // 20261007 ZJH 不分品种：没有候补可清
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "这个节点不分品种（品种模板为空）");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    BvSlotRef rec;                                                               // 20261007 ZJH 评审 C1：缓冲载入的那一份
    const bool bRecorded = writeTarget(strStation, strNode, &rec);               // 20261007 ZJH 记过账没有
    const bool bEditing = bRecorded && rec == r;                                 // 20261007 ZJH 正在编辑它吗
    if (!bEditing && !mirrorIfRecorded(strStation, strNode, pErr)) return false;  // 20261007 ZJH 手上的改动先写回（编辑的就是它：要清掉的，不写）
    BvProductSets sets = productSets(strStation, strNode);                       // 20261007 ZJH 品种模板
    if (!bvClearSlot(&sets, r, pErr)) return false;                              // 20261007 ZJH 清（模板 0 / 本来就没有：拒）
    if (!writeProducts(strStation, strNode, sets, pErr)) return false;           // 20261007 ZJH 写进节点
    if (!bEditing) return true;                                                  // 20261007 ZJH 不是正在编辑的：缓冲不动
    return loadTarget(strStation, strNode, BvSlotRef{r.nProduct, 0}, pErr);      // 20261007 ZJH 退回本品种的模板 0
}

// 20261031 ZJH 删掉一个品种在这里的整套模板，正在编辑它就退回缺省目标
bool BvTemplateEditor::removeProduct(const QString& strStation, const QString& strNode, int nProduct, QString* pErr) {
    BvProductSets sets = productSets(strStation, strNode);                       // 20261007 ZJH 品种模板
    if (!sets.contains(nProduct)) {   // 20261007 ZJH 本来就没有
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 在这里本来就没有模板").arg(nProduct + 1);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    BvSlotRef rec;                                                               // 20261007 ZJH 评审 C1：缓冲载入的那一份
    const bool bRecorded = writeTarget(strStation, strNode, &rec);               // 20261007 ZJH 记过账没有
    const bool bEditing = bRecorded && rec.nProduct == nProduct;                 // 20261007 ZJH 正在编辑它吗
    if (!bEditing && !mirrorIfRecorded(strStation, strNode, pErr)) return false;  // 20261007 ZJH 手上的改动先写回
    sets.remove(nProduct);                                                       // 20261007 ZJH 删整套
    if (!writeProducts(strStation, strNode, sets, pErr)) return false;           // 20261007 ZJH 写进节点（删光 = 空串 = 不分品种）
    if (sets.isEmpty()) {   // 20261007 ZJH 删光了：节点不分品种，缓冲就是本体，记账清掉
        return effectiveParam(strStation, strNode, bvKeyEditSlot()).toString().isEmpty() ? true     // 20261007 ZJH 没记过：不写
                                                                                          : writeParam(strStation, strNode, bvKeyEditSlot(), QString(), pErr);  // 20261007 ZJH 记过：清掉
    }
    if (!bEditing) return true;                                                  // 20261007 ZJH 不是正在编辑的：缓冲不动
    return loadTarget(strStation, strNode, defaultTarget(strStation, strNode), pErr);   // 20261007 ZJH 退回缺省目标
}

// 20261031 ZJH 把一个品种的整套模板换成没训练的占位：参数沿用，训练图与掩模清空，候补全清
bool BvTemplateEditor::resetProductUntrained(const QString& strStation, const QString& strNode, int nProduct, QString* pErr) {
    BvProductSets sets = productSets(strStation, strNode);                       // 20261007 ZJH 品种模板
    if (!sets.contains(nProduct)) {   // 20261007 ZJH 本来就没有
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 在这里本来就没有模板").arg(nProduct + 1);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    BvSlotRef rec;                                                               // 20261007 ZJH 缓冲载入的那一份
    const bool bRecorded = writeTarget(strStation, strNode, &rec);               // 20261007 ZJH 记过账没有
    const bool bEditing = bRecorded && rec.nProduct == nProduct;                 // 20261007 ZJH 正在编辑它吗
    if (!bEditing && !mirrorIfRecorded(strStation, strNode, pErr)) return false;  // 20261007 ZJH 手上的改动先写回（编辑的就是它：要作废的，不写）
    sets = productSets(strStation, strNode);                                     // 20261007 ZJH 写回之后重读
    QJsonObject oTpl = bvSlotTemplate(sets, BvSlotRef{nProduct, 0});             // 20261007 ZJH 模板 0 的参数（不含 candidates）
    oTpl.insert(QStringLiteral("refImage"), QString());                          // 20261007 ZJH 训练图清空 = 未训练（BV 删的就是模板目录里的训练产物）
    oTpl.insert(QStringLiteral("maskFile"), QString());                          // 20261007 ZJH 掩模文件一并清空
    sets.insert(nProduct, oTpl);                                                 // 20261007 ZJH 整套换成占位（候补随之没有）
    if (!writeProducts(strStation, strNode, sets, pErr)) return false;           // 20261007 ZJH 写进节点（节点只让这个品种的懒训练缓存失效）
    if (!bEditing) return true;                                                  // 20261007 ZJH 不是正在编辑的：缓冲不动
    return loadTarget(strStation, strNode, BvSlotRef{nProduct, 0}, pErr);        // 20261007 ZJH 按占位重载缓冲
}

// 20261031 ZJH 复制品种：目的品种的整套模板换成源品种的
bool BvTemplateEditor::copyProduct(const QString& strStation, const QString& strNode, int nSrc, int nDst, QString* pErr) {
    // 20261007 ZJH 源品种没有模板：没有可拷的（调用方按 BV「拷空目录」另行处理）
    if (!productSets(strStation, strNode).contains(nSrc)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 在这里没有模板").arg(nSrc + 1);   // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                // 20261007 ZJH 失败
    }
    if (nSrc == nDst) return true;                                                   // 20261007 ZJH 拷给自己：什么都不用做
    if (nDst < 0) {                                                                  // 20261007 ZJH 目的品种号非法
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "目的品种号 %1 不对").arg(nDst + 1);   // 20261007 ZJH 交出原因
        return false;                                                                // 20261007 ZJH 失败
    }
    if (!mirrorIfRecorded(strStation, strNode, pErr)) return false;                  // 20261007 ZJH 手上的改动先写回（写进它记的那一份）
    BvProductSets sets = productSets(strStation, strNode);                           // 20261007 ZJH 写回之后的品种模板
    sets.insert(nDst, sets.value(nSrc));                                             // 20261007 ZJH 整套换成源的（模板 0 + candidates）
    if (!writeProducts(strStation, strNode, sets, pErr)) return false;               // 20261007 ZJH 写进节点（节点只让 nDst 的懒训练缓存失效）
    const BvSlotRef rec = recordedTarget(strStation, strNode);                       // 20261007 ZJH 缓冲记的那一份
    if (rec.nProduct != nDst) return true;                                           // 20261007 ZJH 缓冲不属于目的品种：不动
    // 20261007 ZJH 缓冲正载着目的品种的某一份：按新内容重载（那个候补拷过来以后没配置了就退回模板 0）
    const BvSlotRef target = bvSlotConfigured(sets, rec) ? rec : BvSlotRef{nDst, 0};
    return loadTarget(strStation, strNode, target, pErr);                            // 20261007 ZJH 重载并记账
}

// 20261031 ZJH 提交闸：模板级键改成这个值之后模板还合不合法（空串 = 放行）
QString BvTemplateEditor::checkFlatEdit(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value) const {
    if (!isBvNode(strStation, strNode) || !hooksReady() || !isTemplateKey(strKey)) return QString();   // 20261007 ZJH 不归这道闸：放行
    QVariantMap flat = flatTemplate(strStation, strNode);                        // 20261007 ZJH 缓冲
    flat.insert(strKey, value);                                                  // 20261007 ZJH 换上这一改
    QString strWhy;                                                              // 20261007 ZJH 不合法的原因
    if (!checkTemplate(flat, &strWhy)) return strWhy;                            // 20261007 ZJH 单键 + 跨键（插件同一套）
    return QString();                                                            // 20261007 ZJH 放行
}

// 20261031 ZJH 当前缓冲的精定位配置（全键，缺省已填），工具类型没有精定位段、没接钩子或现有的解析不了都返回假
bool BvTemplateEditor::fineObject(const QString& strStation, const QString& strNode, QJsonObject* pOut, int* pToolType, QString* pErr) const {
    const QVariantMap flat = flatTemplate(strStation, strNode);                  // 20261007 ZJH 缓冲
    const int nType = flat.value(bvKeyToolType()).toString().toInt();            // 20261007 ZJH 工具类型
    if (pToolType) *pToolType = nType;                                           // 20261007 ZJH 交出
    // 20261007 ZJH 只有这五种有精定位段（101 = 只有粗定位）
    if (nType != 102 && nType != 103 && nType != 104 && nType != 105 && nType != 302) {             // 20261007 ZJH 不是精定位类型
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "工具类型 %1 没有精定位段").arg(nType);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    if (!m_hooks.fnNormalizeFine) {   // 20261007 ZJH 没接钩子
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "按品种编辑模板没有接上（组合根没注入钩子）");  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    return m_hooks.fnNormalizeFine(nType, flat.value(bvKeyFine()).toString(), pOut, pErr);   // 20261007 ZJH 全键（缺省已填）
}

// 20261031 ZJH 改精定位的一个值：校验、写缓冲，再按需写回品种模板
bool BvTemplateEditor::setFineValue(const QString& strStation, const QString& strNode, const QString& strPath, const QJsonValue& value, QString* pErr, bool bMirror) {
    QJsonObject oFine;                                                           // 20261007 ZJH 当前精定位
    if (!fineObject(strStation, strNode, &oFine, nullptr, pErr)) return false;   // 20261007 ZJH 没有精定位段 / 现有的坏了
    if (bvJsonAt(oFine, strPath).isUndefined() || !bvJsonSet(&oFine, strPath, value)) {   // 20261007 ZJH 路径不在
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "精定位参数里没有 %1").arg(strPath);  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                               // 20261007 ZJH 失败
    }
    const QString strText = QString::fromUtf8(QJsonDocument(oFine).toJson(QJsonDocument::Compact));   // 20261007 ZJH 新文本
    const QString strWhy = checkFlatEdit(strStation, strNode, bvKeyFine(), strText);   // 20261007 ZJH 先过闸（越界点名到 fine.…）
    if (!strWhy.isEmpty()) {                                                                        // 20261007 ZJH 闸拦下了
        if (pErr) *pErr = strWhy;                                                                   // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                            // 20261007 ZJH 拒：fine 不动
    }
    if (!writeParam(strStation, strNode, bvKeyFine(), strText, pErr)) return false;   // 20261007 ZJH 写缓冲
    if (!bMirror) return true;                                                   // 20261007 ZJH 评审 m9：写回由调用方安排（对位指令进行中推迟）
    return mirror(strStation, strNode, nullptr, pErr);                           // 20261007 ZJH 写回品种模板
}

// ============================================================================
// 20261007 ZJH P2-5a 评审修正：模板的相机参数（M6）、辅助点能力提示（m1）、引擎忙（m9）、模板设置窗口的锁（M3）
// ============================================================================

BvSlotCamera BvTemplateEditor::slotCamera(const QString& strStation, const QString& strNode, const BvSlotRef& r) const {
    BvSlotCamera cam;                                                            // 20261007 ZJH 输出（缺省：不知道）
    if (r.nProduct < 0 || r.nSlot < 0 || r.nSlot > kMaxSlot || !m_hooks.fnStore) return cam;   // 20261007 ZJH 顶层 / 越界 / 没接运行数据
    QString strWs, strKind;                                                      // 20261007 ZJH BV 工位、Mark 类别
    int nPos = -1;                                                               // 20261007 ZJH 位置号
    if (!positionOf(strStation, strNode, &strWs, &nPos, &strKind)) return cam;   // 20261007 ZJH 没映射
    // 20261007 ZJH 模板级曝光表只有目标 / 对象两侧（BV All{Target,Object}SearchShutter）；标定 / 虚拟对象 Mark 不按模板切
    if (strKind != QLatin1String("target") && strKind != QLatin1String("object")) return cam;
    align::AlignDataStore* pStore = m_hooks.fnStore(strWs);                      // 20261007 ZJH 运行数据
    if (!pStore || !pStore->isLoaded()) return cam;                              // 20261007 ZJH 没装好
    const std::shared_ptr<const align::AlignProductTable> pTable = pStore->products();   // 20261007 ZJH 品种表快照
    if (!pTable || r.nProduct >= pTable->vecProducts.size()) return cam;         // 20261007 ZJH 品种表里没有这个品种
    const align::AlignProduct& prod = pTable->vecProducts.at(r.nProduct);        // 20261007 ZJH 这个品种
    const align::AlignTemplateSet& ts = (strKind == QLatin1String("target")) ? prod.target : prod.object;   // 20261007 ZJH 这一侧
    if (nPos < 0 || nPos >= ts.vecShutters.size()) return cam;                   // 20261007 ZJH 表里没有这个位置
    const align::AlignSearchShutter& sh = ts.vecShutters.at(nPos)[static_cast<size_t>(r.nSlot)];   // 20261007 ZJH 这一份的设置
    align::AlignConfig cfg;                                                      // 20261007 ZJH 结构配置（按模板切曝光的开关）
    QString strErr;                                                              // 20261007 ZJH 解析原因（不报）
    if (align::AlignConfig::fromJson(m_solution.align, &cfg, &strErr)) {         // 20261007 ZJH 能解析
        if (const align::AlignWorkstationConfig* pWs = cfg.workstation(strWs)) cam.bSearchShutter = pWs->options.bSearchShutter;   // 20261007 ZJH 开关
    }
    cam.bKnown = true;                                                           // 20261007 ZJH 查到了
    cam.bShutter = sh.bShutterEnable;                                            // 20261007 ZJH 模板级曝光开没开
    cam.dShutterMs = sh.dShutterMs;                                              // 20261007 ZJH 曝光（ms）
    cam.bGain = sh.bGainEnable;                                                  // 20261007 ZJH 模板级增益开没开
    cam.dGain = sh.dGain;                                                        // 20261007 ZJH 增益
    cam.bGamma = sh.bGammaEnable;                                                // 20261007 ZJH 模板级 Gamma 开没开
    cam.dGamma = sh.dGamma;                                                      // 20261007 ZJH Gamma
    return cam;                                                                  // 20261007 ZJH 交回
}

// 20261031 ZJH 调机态把相机原图变换成工作图用的节点参数，必要时换成这一份的 Gamma
QVariantMap BvTemplateEditor::workImageParams(const QString& strStation, const QString& strNode) const {
    QVariantMap m;                                                               // 20261007 ZJH 输出
    const vision::FlowNode* pNode = nodeOf(m_solution, strStation, strNode);     // 20261007 ZJH 节点
    if (!pNode) return m;                                                        // 20261007 ZJH 不在方案里
    for (const abi::ParamSpec& s : m_registry.paramSpecs(pNode->strType)) m.insert(s.strKey, s.varDefault);   // 20261007 ZJH 规格缺省打底
    const QVariantMap mWritten = pNode->params.toMap();                          // 20261007 ZJH 写过的
    for (auto it = mWritten.cbegin(); it != mWritten.cend(); ++it) m.insert(it.key(), it.value());   // 20261007 ZJH 覆盖
    BvSlotRef r;                                                                 // 20261007 ZJH 写回目标
    if (!perProduct(strStation, strNode) || !writeTarget(strStation, strNode, &r)) return m;   // 20261007 ZJH 不分品种 / 没记过账：照节点
    const BvSlotCamera cam = slotCamera(strStation, strNode, r);                 // 20261007 ZJH 这一份的相机参数
    // 20261007 ZJH 评审 M6：产线拍这一份时按它的模板级 Gamma 做软件变换（引擎 captureAndSearch ②：只在按模板切曝光开着时切）——训练图同口径
    if (cam.bKnown && cam.bSearchShutter && cam.bGamma) m.insert(QStringLiteral("gamma"), cam.dGamma);   // 20261007 ZJH 换成这一份的 Gamma
    return m;                                                                    // 20261007 ZJH 交回
}

// 20261031 ZJH 写回目标那一份开了模板级曝光、增益或 Gamma 时给条上的提醒（没开为空串）
QString BvTemplateEditor::cameraHint(const QString& strStation, const QString& strNode) const {
    BvSlotRef r;                                                                 // 20261007 ZJH 写回目标
    if (!perProduct(strStation, strNode) || !writeTarget(strStation, strNode, &r)) return QString();   // 20261007 ZJH 不分品种 / 没记过账
    const BvSlotCamera cam = slotCamera(strStation, strNode, r);                 // 20261007 ZJH 这一份的相机参数
    if (!cam.bKnown || !cam.bSearchShutter) return QString();                    // 20261007 ZJH 产线不按模板切曝光：不提醒
    QStringList lstParts;                                                        // 20261007 ZJH 提醒的几句
    if (cam.bShutter || cam.bGain) {   // 20261007 ZJH 模板级曝光 / 增益：编辑时不切相机，只提醒
        QStringList lst;                                                         // 20261007 ZJH 开着的几项
        // 20261007 ZJH 曝光（20261026 ZJH P2-c4：显示 µs，同设备窗口；评审：整数 µs 定点写——缺省 'g' 在 ≥ 1 s 时会写成 1e+06）
        if (cam.bShutter) lst << QCoreApplication::translate("quartz::ui::BvTemplateEdit", "曝光 %1 µs").arg(cam.dShutterMs * 1000.0, 0, 'f', 0);
        if (cam.bGain) lst << QCoreApplication::translate("quartz::ui::BvTemplateEdit", "增益 %1").arg(cam.dGain);              // 20261007 ZJH 增益
        // 20261007 ZJH 不在编辑时切相机（不与产线争相机，差异登记表 P2-5a 评审修正节）：只提醒
        lstParts << QCoreApplication::translate("quartz::ui::BvTemplateEdit", "该模板在产线按 %1 取图，当前预览帧没有切换，训练前请确认图像一致")
                        .arg(lst.join(QCoreApplication::translate("quartz::ui::BvTemplateEdit", " / ")));   // 20261007 ZJH 曝光 / 增益提醒
    }
    // 20261007 ZJH P2-5a 复审 Minor 8（差异登记表 D-209）：训练图按这一份**自己的** Gamma 变换（workImageParams）；产线的引擎按**指令起始候补**取
    // Gamma 并跨指令沿用（m_mapStickyGamma）——搜到这一份时用的未必是它自己的 Gamma。两者口径不同，条上说清
    if (cam.bGamma) {
        // 20261031 ZJH 训练图与产线取图的 Gamma 口径不同：说清以产线为准
        lstParts << QCoreApplication::translate("quartz::ui::BvTemplateEdit", "训练图按这一份自己的 Gamma %1 变换；产线按指令起始候补的 Gamma 取图并跨指令沿用，"
                                                                              "两者不同时以产线为准核对图像").arg(cam.dGamma);   // 20261007 ZJH Gamma 口径
    }
    return lstParts.join(QCoreApplication::translate("quartz::ui::BvTemplateEdit", "；"));   // 20261007 ZJH 没开任何一项是空串
}

// 20261031 ZJH 写回目标那一份的品种在这个位置还缺不缺对位方式要的辅助点（不缺为空串）
QString BvTemplateEditor::auxWarning(const QString& strStation, const QString& strNode) const {
    if (!m_hooks.fnAuxShortfall) return QString();                               // 20261007 ZJH 没接：不提示
    BvSlotRef r;                                                                 // 20261007 ZJH 写回目标
    if (!perProduct(strStation, strNode) || !writeTarget(strStation, strNode, &r)) return QString();   // 20261007 ZJH 不分品种 / 没记过账
    QString strWs, strKind;                                                      // 20261007 ZJH BV 工位、Mark 类别
    int nPos = -1;                                                               // 20261007 ZJH 位置号
    if (!positionOf(strStation, strNode, &strWs, &nPos, &strKind)) return QString();   // 20261007 ZJH 没映射
    if (strKind != QLatin1String("target") && strKind != QLatin1String("object")) return QString();   // 20261007 ZJH 只有目标 / 对象出辅助点
    const vision::FlowNode* pNode = nodeOf(m_solution, strStation, strNode);     // 20261007 ZJH 节点
    if (!pNode) return QString();                                                // 20261007 ZJH 防御
    return m_hooks.fnAuxShortfall(m_solution.align, strWs, nPos, strKind == QLatin1String("object"), r.nProduct, pNode->params.toMap());   // 20261007 ZJH 组合根算
}

// 20261031 ZJH 这个节点所在 BV 工位的对位引擎正在执行指令吗
bool BvTemplateEditor::engineBusy(const QString& strStation, const QString& strNode) const {
    if (!m_hooks.fnEngineBusy) return false;                                     // 20261007 ZJH 没接：按不忙
    const QString strWs = workstationOf(strStation, strNode);                    // 20261007 ZJH BV 工位
    return !strWs.isEmpty() && m_hooks.fnEngineBusy(strWs);                      // 20261007 ZJH 在执行指令
}

// 20261031 ZJH 模板设置窗口里这个键能不能改：交回不能改的原因（空 = 能改）
QString BvTemplateEditor::setupWindowLockReason(const QString& strStation, const QString& strNode, const QString& strKey) const {
    // 20261007 ZJH P2 收口 m1：取图变换生效的 BV 节点——这个窗口按相机原图训练 / 画掩模（没有 R-119 取图变换），训练图与掩模的坐标都会错；
    // 不分品种也锁，去主界面「BV 模板」条（它在变换后的工作图上做）
    const bool bTrainKey = strKey == QLatin1String("train") || strKey == QLatin1String("editMask") || strKey == QLatin1String("trainRequest")
                           || strKey == QLatin1String("maskFile");                // 20261007 ZJH 训练 / 掩模（掩模会话写 maskFile）
    // 20261031 ZJH 训练或掩模键、BV 节点、接了取图变换钩子
    if (bTrainKey && isBvNode(strStation, strNode) && m_hooks.fnTransferActive) {
        const vision::FlowNode* pNode = nodeOf(m_solution, strStation, strNode);   // 20261007 ZJH 节点（isBvNode 已保证在）
        // 20261031 ZJH 节点开着取图变换
        if (pNode != nullptr && m_hooks.fnTransferActive(pNode->params.toMap())) {
            // 20261031 ZJH 返回原因：去主界面「BV 模板」条上训练与画掩模
            return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "这个节点开了取图变换（旋转 / 镜像 / Bayer / 形态学 / Gamma）：训练与掩模要在变换后的图上做，"
                                                                             "请在主界面调机态「BV 模板」条上训练 / 画掩模（这里只读）");
        }
    }
    if (!perProduct(strStation, strNode)) return QString();                      // 20261007 ZJH 不分品种（或不是 BV）：窗口照常改
    // 20261007 ZJH 模板级键、品种模板本身、记账键，以及会写训练图 / 掩模的两个按钮
    const bool bLocked = isTemplateKey(strKey) || strKey == bvKeyProducts() || strKey == bvKeyEditSlot() || strKey == bvKeyCandidates()
                         || strKey == QLatin1String("train") || strKey == QLatin1String("editMask") || strKey == QLatin1String("trainRequest");
    if (!bLocked) return QString();                                              // 20261007 ZJH 节点级键：照常（仍过提交闸）
    return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "这个节点按品种管模板：按品种的模板请在主界面调机态「BV 模板」条上改（这里只读）");   // 20261007 ZJH 原因
}

// 20261031 ZJH 取图变换是位置级的：把这个节点的变换键同步到同一位置登记的其余 BV 节点
bool BvTemplateEditor::syncTransfer(const QString& strStation, const QString& strNode, const QString& strKey, QStringList* pSynced, QString* pErr) {
    if (pSynced) pSynced->clear();                                               // 20261007 ZJH 先清
    if (!m_hooks.fnTransferKeys) return true;                                    // 20261007 ZJH 钩子没接：不同步
    const QStringList lstAll = m_hooks.fnTransferKeys();                         // 20261007 ZJH 八个变换键
    // 20261007 ZJH 这次要同步的键：给了键只同步它（不是变换键什么都不做）；空 = 八个都看（整体刷新、撤回）
    const QStringList lstKeys = strKey.isEmpty() ? lstAll : (lstAll.contains(strKey) ? QStringList{strKey} : QStringList());
    if (lstKeys.isEmpty() || !isBvNode(strStation, strNode)) return true;        // 20261007 ZJH 不是变换键 / 不是 BV 节点
    if (!positionOf(strStation, strNode, nullptr, nullptr, nullptr)) return true;   // 20261007 ZJH 没映射在对位配置里：不是位置的定位节点
    align::AlignConfig cfg;                                                      // 20261007 ZJH 对位配置
    QString strCfgErr;                                                           // 20261007 ZJH 解析原因（positionOf 已解析过，这里不会失败）
    if (!align::AlignConfig::fromJson(m_solution.align, &cfg, &strCfgErr)) return true;  // 20261031 ZJH 解析不了就不同步
    QStringList lstPeers;                                                        // 20261007 ZJH 同一位置工位里登记的其余 BV 节点
    for (const align::AlignWorkstationConfig& ws : cfg.vecWorkstations) {       // 20261007 ZJH 逐个 BV 工位
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {          // 20261007 ZJH 逐个位置
            if (pos.strStation != strStation) continue;                          // 20261007 ZJH 不是这个 Quartz 工位
            for (const QString& strPeer : {pos.target.strNode, pos.object.strNode, pos.calib.strNode, pos.virtualObject.strNode}) {   // 20261007 ZJH 四类
                if (strPeer.isEmpty() || strPeer == strNode || lstPeers.contains(strPeer)) continue;   // 20261007 ZJH 空 / 自己 / 重复
                if (isBvNode(strStation, strPeer)) lstPeers << strPeer;          // 20261007 ZJH 只同步 BV 粗定位节点
            }
        }
    }
    QStringList lstFailed;   // 20261007 ZJH 写失败的（点名）
    // 20261031 ZJH 逐个同位置的节点同步
    for (const QString& strPeer : lstPeers) {
        QVariantMap mapDiff;   // 20261007 ZJH 与源节点不同的键（源节点的有效值）
        // 20261031 ZJH 只比这次要同步的键
        for (const QString& k : lstKeys) {
            const QVariant vSrc = effectiveParam(strStation, strNode, k);        // 20261007 ZJH 源节点（写过的或规格缺省）
            if (effectiveParam(strStation, strPeer, k).toString() != vSrc.toString()) mapDiff.insert(k, vSrc);   // 20261007 ZJH 不同才写
        }
        if (mapDiff.isEmpty()) continue;                                         // 20261007 ZJH 已经一样
        QString strErr;                                                          // 20261007 ZJH 写失败的原因
        // 20261007 ZJH 一次批量写（校验 / 热更新 / 审计同 setParam 一条路，逐键记审计）
        if (!m_solution.setParams(strStation, strPeer, mapDiff, m_registry, &strErr)) {
            lstFailed << QStringLiteral("%1：%2").arg(strPeer, strErr);          // i18n: skip（节点名 + 原因）
            continue;
        }
        if (pSynced) *pSynced << strPeer;                                        // 20261007 ZJH 记下
    }
    if (lstFailed.isEmpty()) return true;                                        // 20261007 ZJH 都写成
    if (pErr) *pErr = QCoreApplication::translate("quartz::ui::BvTemplateEdit", "取图变换没同步到同一位置的：%1").arg(lstFailed.join(QStringLiteral("；")));   // 20261007 ZJH 点名（分隔符；i18n: skip）
    return false;                                                                // 20261007 ZJH 有失败
}

// ============================================================================
// 20261007 ZJH P2-5a 评审 Minor：纯函数
// ============================================================================

bool bvTemplateEditGate(bool bInSetup, const std::function<bool()>& fnRequireEnterSetup, const std::function<bool()>& fnRequireEditParams) {
    if (!bInSetup && !(fnRequireEnterSetup && fnRequireEnterSetup())) return false;   // 20261007 ZJH 还在生产态：先要进调机的能力（取消就到此为止）
    return fnRequireEditParams && fnRequireEditParams();                         // 20261007 ZJH 再要改参数的能力
}

// 20261031 ZJH 「删除本品种模板」第一下的确认话（品种放句首）
QString bvRemoveProductAsk(int nProduct, bool bLast) {
    if (bLast) {   // 20261007 ZJH 最后一个：如实说删掉之后会怎样
        // 20261031 ZJH 最后一个品种：说清删掉后节点不分品种、这套参数成为共用模板
        return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1：再点一次「删除本品种在这里的模板」确认——这是最后一个品种模板，删掉后这个节点不分品种，"
                                                                         "下面这套参数成为所有品种共用的模板").arg(nProduct + 1);
    }
    // 20261031 ZJH 返回确认话：删掉这个品种在这个位置的整套模板
    return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1：再点一次「删除本品种在这里的模板」确认删掉它在这个位置的整套模板（拍照会报未训练）").arg(nProduct + 1);
}

// 20261031 ZJH 「清掉这个候补」第一下的确认话
QString bvClearSlotAsk(int nProduct, int nSlot) {
    // 20261031 ZJH 返回确认话（品种放句首）
    return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 的%2：再点一次「清掉这个候补」确认清掉").arg(nProduct + 1).arg(bvSlotLabel(nSlot));
}

// 20261031 ZJH 不分品种的节点点「新建」第一下的确认话：点名要生成模板的品种
QString bvConvertAsk(const QVector<int>& vecProducts, bool bCopy, int nRequested) {
    QStringList lst;                                                             // 20261007 ZJH 品种号（1 起）
    for (int k : vecProducts) lst << QString::number(k + 1);                     // 20261007 ZJH 逐个
    // 20261007 ZJH 多的时候只写首尾（状态行窄）
    const QString strList = lst.size() > 4 ? QStringLiteral("%1…%2").arg(lst.first(), lst.last()) : lst.join(QStringLiteral("、"));   // 20261007 ZJH 品种表文字 i18n: skip
    // 20261007 ZJH 拷当前：全部品种各拷一份现在这套
    if (bCopy || nRequested < 0) {
        // 20261031 ZJH 返回确认话：全部品种各拷一份现在这套
        return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "再点一次「新建」确认：这个节点改成按品种管模板，将为品种 %1 生成按品种模板（各拷一份现在这套）")
            .arg(strList);
    }
    // 20261007 ZJH P2-5a 复审 Minor 7：BV 缺省——点名的那个品种拿到的是 BV 新建缺省（没有训练图），产线拍它会报未训练；别的品种照拷现在这套。
    // 「品种 k」放句首（状态行窄，省略号吃句尾，评审 m11 同一口径）
    return QCoreApplication::translate("quartz::ui::BvTemplateEdit", "品种 %1 改用 BV 缺省、产线拍它会报未训练；再点一次「新建」确认：这个节点改成按品种管模板，"
                                                                     "将为品种 %2 生成按品种模板（其余各拷一份现在这套）")
        .arg(nRequested + 1).arg(strList);
}

}  // namespace quartz::ui
