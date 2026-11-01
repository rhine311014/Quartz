#pragma once
// 20261101 ZJH P2-3（用户 11-01 现场走查：「输出分配表」是 JSON 原文，工作区显示 []，单击双击都没反应）：
// 「PLC 写」输出分配表的行模型、读写与地址跨度——界面（表格编辑、摘要）与用例共用一份。
// 写出的 JSON 形状与运行期 PlcWriteParams::parseRows 解析的完全一致（键 key / format / wordOrder / scale），参数键 rows 不改（主从两端的参数签名靠它）。
// header-only、全部 inline：不进导出表、不改任何结构布局，kAbiVersion 不动
#include "PlcWordNames.h"   // 20261101 ZJH format / wordOrder 白名单（与运行期同一份）

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QVector>

namespace quartz::abi {

// 20261101 ZJH 输出分配表的一行（界面侧的原样模型：格式与字序存原文，认不认识由白名单另判）
struct PlcRowSpec {
    QString strKey;                                   // 20261101 ZJH 结果字段「节点.字段」
    QString strFormat = QStringLiteral("u16");        // 20261101 ZJH 寄存器格式原文（u16 / s16 / u32 / s32 / f32；缺键时运行期取 u16）
    QString strOrder = QStringLiteral("highFirst");   // 20261101 ZJH 32 位格式两个字的先后原文（highFirst / lowFirst；缺键时运行期取 highFirst）
    double dScale = 1.0;                              // 20261101 ZJH 乘数（工程值乘它再取整写进 PLC；缺键时运行期取 1）
};

// 20261101 ZJH 两行逐字段相等（用例比较、界面判「改没改」）
inline bool operator==(const PlcRowSpec& a, const PlcRowSpec& b) {
    return a.strKey == b.strKey && a.strFormat == b.strFormat && a.strOrder == b.strOrder && a.dScale == b.dScale;   // 20261101 ZJH 四个字段全同才相等
}

// 20261101 ZJH 一个值占几个字：16 位格式 1 个、32 位格式 2 个（与 PlcWordCodec.h 的 plcWordsPerValue 同口径；认不出的按运行期回落的 u16 算 1）
inline int plcFormatWords(const QString& strFormat) {
    const bool bWide = strFormat == QLatin1String("u32") || strFormat == QLatin1String("s32") || strFormat == QLatin1String("f32");   // 20261101 ZJH 三种 32 位格式
    return bWide ? 2 : 1;   // 20261101 ZJH 32 位占两个字，其余占一个
}

// 20261101 ZJH 读分配表原文：空文本 = 空表（真）；不是 JSON 数组、某行不是对象 = 假（*pOut 清空）；各键缺了取运行期的缺省
inline bool plcRowsFromJson(const QString& strJson, QVector<PlcRowSpec>* pOut) {
    if (!pOut) return false;   // 20261101 ZJH 没给输出容器：读不了
    pOut->clear();             // 20261101 ZJH 先清空
    const QString s = strJson.trimmed();   // 20261101 ZJH 去掉首尾空白的原文
    if (s.isEmpty()) return true;          // 20261101 ZJH 空文本等同空表（同运行期）
    QJsonParseError err{};                 // 20261101 ZJH 解析的出错信息
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &err);   // 20261101 ZJH 按 UTF-8 解析
    if (err.error != QJsonParseError::NoError || !doc.isArray()) return false;   // 20261101 ZJH 不是合法的 JSON 数组：读不了
    const QJsonArray arr = doc.array();    // 20261101 ZJH 各行
    // 20261101 ZJH 逐行取四个键
    for (const QJsonValue& v : arr) {
        if (!v.isObject()) {   // 20261101 ZJH 这一行不是对象：整表读不了
            pOut->clear();     // 20261101 ZJH 不交半张表
            return false;      // 20261101 ZJH 读不了
        }
        const QJsonObject o = v.toObject();   // 20261101 ZJH 这一行
        PlcRowSpec row;                       // 20261101 ZJH 读出的一行
        row.strKey = o.value(QStringLiteral("key")).toString().trimmed();                          // 20261101 ZJH 结果字段（同运行期去首尾空白）
        row.strFormat = o.value(QStringLiteral("format")).toString(QStringLiteral("u16"));        // 20261101 ZJH 格式原文，缺键取 u16
        row.strOrder = o.value(QStringLiteral("wordOrder")).toString(QStringLiteral("highFirst"));   // 20261101 ZJH 字序原文，缺键取 highFirst
        row.dScale = o.value(QStringLiteral("scale")).toDouble(1.0);                              // 20261101 ZJH 乘数，缺键或不是数按 1
        pOut->append(row);   // 20261101 ZJH 收下
    }
    return true;   // 20261101 ZJH 读完
}

// 20261101 ZJH 写分配表原文：紧凑 JSON 数组，每行写 key / format / scale，32 位格式再写 wordOrder（16 位用不到字序，不写）
inline QString plcRowsToJson(const QVector<PlcRowSpec>& vecRows) {
    QJsonArray arr;   // 20261101 ZJH 各行
    // 20261101 ZJH 逐行写成对象
    for (const PlcRowSpec& row : vecRows) {
        QJsonObject o;   // 20261101 ZJH 这一行
        o.insert(QStringLiteral("key"), row.strKey);         // 20261101 ZJH 结果字段
        o.insert(QStringLiteral("format"), row.strFormat);   // 20261101 ZJH 格式
        o.insert(QStringLiteral("scale"), row.dScale);       // 20261101 ZJH 乘数
        if (plcFormatWords(row.strFormat) == 2) o.insert(QStringLiteral("wordOrder"), row.strOrder);   // 20261101 ZJH 32 位才写字序
        arr.append(o);   // 20261101 ZJH 收进数组
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));   // 20261101 ZJH 紧凑一行（参数里存的就是它）
}

// 20261101 ZJH 每行的起始地址：从 nStart 起按行依次占字（与运行期「按行顺序依次占用寄存器」同口径）
inline QVector<int> plcRowStarts(int nStart, const QVector<PlcRowSpec>& vecRows) {
    QVector<int> vecStarts;               // 20261101 ZJH 交回
    vecStarts.reserve(vecRows.size());    // 20261101 ZJH 一行一个
    int nAt = nStart;                     // 20261101 ZJH 下一行从哪个地址起
    // 20261101 ZJH 逐行记起点、往后挪它占的字数
    for (const PlcRowSpec& row : vecRows) {
        vecStarts.append(nAt);                 // 20261101 ZJH 这一行的起点
        nAt += plcFormatWords(row.strFormat);  // 20261101 ZJH 下一行接着它
    }
    return vecStarts;   // 20261101 ZJH 交回各行起点
}

// 20261101 ZJH 整张表一共占几个字
inline int plcRowsWordCount(const QVector<PlcRowSpec>& vecRows) {
    int nWords = 0;   // 20261101 ZJH 累计
    for (const PlcRowSpec& row : vecRows) nWords += plcFormatWords(row.strFormat);   // 20261101 ZJH 逐行加它占的字数
    return nWords;    // 20261101 ZJH 交回
}

}   // namespace quartz::abi
