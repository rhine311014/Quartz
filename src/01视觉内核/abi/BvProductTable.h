#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2 收口 m4：「品种模板」参数（BV 粗定位节点的 products）外层的解析与写出——唯一一份实现。
//
// 原来三处各写一份（界面 BvTemplateEdit 的 bvParseProducts / bvProductsText、插件 BvRoughLocateParams 的 parseProducts、
// 导入用的 bv::productsToParamText），品种下标上限 9998 也有两份。界面层不许包含 06检测工具/00公共、插件只许用底座 / abi / 06/00公共
//（TestSourceRules 依赖方向），两边都看得见的只有 abi——照「计算规则」的先例（CalcRules 从 06/00公共 搬进 abi：界面、内核、插件三方共用的契约）
// 放这里：header-only、只用 QtCore，不进导出表、不改任何结构布局、kAbiVersion 不动。
// 本文件只管外层：文本 ↔ {品种下标 → 该品种的模板集对象}；每个模板集里面的键（模板 0 铺平 + candidates）由各方自己按需校验（插件逐项跨键校验，界面只搬运）。
// 规则：空串（去首尾空白后）= 不分品种 → 空表；否则必须是 JSON 对象，键是规范十进制的品种下标 0..kBvMaxProductIndex（"01" 与 "1" 会撞，拒），
// 值必须是对象。写出：键按下标升序、紧凑 JSON；空表写空串（节点按「不分品种」）。插件按原文判「没变」，三方写出逐字相同才不会白训一遍。
// ============================================================================
#include <QJsonDocument>   // 文本 ↔ JSON
#include <QJsonObject>     // 一个品种的模板集
#include <QMap>            // 品种下标 → 模板集（按下标有序）
#include <QString>         // 文本

namespace quartz::abi::bvproducts {

// 20261007 ZJH 品种下标上限（0 起；BV 品种号 1..9999）。插件钳 product 参数、界面与导入校验键，全用这一个
inline constexpr int kMaxProductIndex = 9998;

// 20261007 ZJH 外层解析的结论（调用方按自己的翻译上下文出文案）
enum class ParseError {
    None,        // 20261007 ZJH 通过
    NotObject,   // 20261007 ZJH 不是 JSON 对象（*pDetail = JSON 语法错误的原文）
    BadKey,      // 20261007 ZJH 键不是规范的品种下标（*pDetail = 那个键）
    BadValue     // 20261007 ZJH 值不是对象（*pnProduct = 那个品种下标）
};

// 20261007 ZJH 解析整份文本。全部通过才写 *pOut；失败时 *pDetail / *pnProduct 说是哪一处
inline ParseError parse(const QString& strText, QMap<int, QJsonObject>* pOut, QString* pDetail = nullptr, int* pnProduct = nullptr) {
    QMap<int, QJsonObject> mapSets;                                    // 20261007 ZJH 输出（全部通过才交出）
    const QString strT = strText.trimmed();                            // 20261007 ZJH 去首尾空白
    // 20261007 ZJH 空：不分品种
    if (strT.isEmpty()) {
        if (pOut != nullptr) *pOut = mapSets;                          // 20261007 ZJH 空表
        return ParseError::None;                                       // 20261007 ZJH 通过
    }
    QJsonParseError jerr;                                              // 20261007 ZJH JSON 语法错误
    const QJsonDocument doc = QJsonDocument::fromJson(strT.toUtf8(), &jerr);   // 20261007 ZJH 解析
    // 20261007 ZJH 必须是对象
    if (jerr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pDetail != nullptr) *pDetail = jerr.errorString();         // 20261007 ZJH 语法错误原文
        return ParseError::NotObject;                                  // 20261007 ZJH 拒
    }
    const QJsonObject o = doc.object();                                // 20261007 ZJH 整份
    // 20261007 ZJH 逐个品种
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        bool bNum = false;                                             // 20261007 ZJH 键是不是整数
        const int nProduct = it.key().toInt(&bNum);                    // 20261007 ZJH 品种下标
        // 20261007 ZJH 键必须是规范十进制的下标
        if (!bNum || nProduct < 0 || nProduct > kMaxProductIndex || it.key() != QString::number(nProduct)) {
            if (pDetail != nullptr) *pDetail = it.key();               // 20261007 ZJH 那个键
            return ParseError::BadKey;                                 // 20261007 ZJH 拒
        }
        // 20261007 ZJH 值必须是对象
        if (!it.value().isObject()) {
            if (pnProduct != nullptr) *pnProduct = nProduct;           // 20261007 ZJH 那个品种
            return ParseError::BadValue;                               // 20261007 ZJH 拒
        }
        mapSets.insert(nProduct, it.value().toObject());               // 20261007 ZJH 收下
    }
    if (pOut != nullptr) *pOut = mapSets;                              // 20261007 ZJH 全部通过才交出
    return ParseError::None;                                           // 20261007 ZJH 通过
}

// 20261007 ZJH 写出：键 = 规范十进制下标（QJsonObject 按键排序写出）、紧凑 JSON；空表 = 空串
inline QString toText(const QMap<int, QJsonObject>& mapSets) {
    if (mapSets.isEmpty()) return QString();                           // 20261007 ZJH 空表：不分品种
    QJsonObject o;                                                     // 20261007 ZJH 整份
    for (auto it = mapSets.cbegin(); it != mapSets.cend(); ++it) o.insert(QString::number(it.key()), it.value());   // 20261007 ZJH 逐个品种
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));   // 20261007 ZJH 紧凑文本
}

}  // namespace quartz::abi::bvproducts
