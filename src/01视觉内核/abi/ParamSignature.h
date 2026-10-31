#pragma once
// 20260914 ZJH HC11：算子参数规格的**签名**——主从两端比「同名算子的参数规格是不是同一套」用。
// header-only，不进导出表，不改布局，kAbiVersion 不动（与 CheckItem.h / BaseTransform.h 同款）。
//
// **实现只此一份，两端都从这里算。** 两份迟早漂，而漂的表现是「两台一模一样的机器握不上手」，
// 比漏检还难查。27 个算子插件一行都不用改：`ITool::paramSpecs()` 是常量表，主机侧自己算即可。
//
// 只签四样：strKey（作 map 的键）、type、varMin、varMax——这四样变了会**静默**改变判定
// （05主从/README「四种参数漂移」：主机有的键从机没有 ⇒ 没人读；从机范围更窄 ⇒ 钳位而修正记录被丢）。
// 不签 strLabel / strTip / strGroup / tier / nDecimals / strSuffix / strDependKey / lstShowWhen
// （纯显示，改一句提示措辞不该停线）、varDefault（只在配方缺键时起作用）、
// 枚举值集合（从机不认的枚举值 validate 已经响亮地拒了，放进来只会让签名对微调过敏）。
//
// **按 key 排序**（QMap 天然有序）：把参数挪进另一个分组是纯装饰改动，顺序敏感的比对会当场判不一致，
// 语义一个字没变——这类假警报出两次，人就开始绕过闸门了。
// **无界 ≠ 界为 0**：varMin/varMax 是 QVariant，无效表示不限，写成 "~"；否则哨兵那一族参数互相撞上。
#include "ParamSpec.h"
#include <QMap>
#include <QString>
#include <QVariant>
#include <QVector>

namespace quartz::abi {

// 20260914 ZJH 类型按**名字**签而不是按枚举值：枚举末尾追加新类型时旧类型的名字不变，
// 两端一老一新也不会因此把每个算子都判成不一致
inline QString paramTypeName(ParamType t) {
    switch (t) {  // 20261031 ZJH 枚举逐个映射成固定名字
        case ParamType::Bool:   return QStringLiteral("Bool");  // 20261031 ZJH 布尔
        case ParamType::Int:    return QStringLiteral("Int");   // 20261031 ZJH 整数
        case ParamType::Double: return QStringLiteral("Double");  // 20261031 ZJH 浮点
        case ParamType::Text:   return QStringLiteral("Text");    // 20261031 ZJH 文本
        case ParamType::Enum:   return QStringLiteral("Enum");    // 20261031 ZJH 枚举
        case ParamType::Button: return QStringLiteral("Button");  // 20261031 ZJH 按钮
        case ParamType::Roi:    return QStringLiteral("Roi");     // 20261031 ZJH 区域
        // 20260918 ZJH P2：新档同样按名字签。注意 File/Folder 与 Text 的**签名不同**——
        // 主机把某个参数从 Text 改成 File 时，从机若还是老版本，签名会判不一致并停线。这是对的：
        // 两端对同一个参数的理解确实不同了（一边弹文件框、一边是文本框），该让人知道
        case ParamType::File:   return QStringLiteral("File");
        case ParamType::Folder: return QStringLiteral("Folder");  // 20261031 ZJH 文件夹
    }
    return QStringLiteral("?%1").arg(static_cast<int>(t));   // 本版本不认识的类型：照实说不认识
}

// 20260914 ZJH 界值：无效 = 无界，写 "~"；有效一律按 double 打满 17 位有效数字，
// 两端算出来的字节才一样（Int 的 QVariant 与 Double 的 QVariant 装同一个数时也一样）
inline QString paramBoundText(const QVariant& v) {
    return v.isValid() ? QString::number(v.toDouble(), 'g', 17) : QStringLiteral("~");  // 20261031 ZJH 有界按 17 位有效数字写，无界写波浪号
}

// 一个参数的签名："类型|下界|上界"，如 "Double|0|100"、"Enum|~|~"
inline QString paramSignature(const ParamSpec& s) {
    return paramTypeName(s.type) + QLatin1Char('|') + paramBoundText(s.varMin) + QLatin1Char('|') + paramBoundText(s.varMax);  // 20261031 ZJH 拼成「类型|下界|上界」
}

// 一个算子全部参数的签名表：key → 签名，按 key 有序
inline QMap<QString, QString> paramSignatures(const QVector<ParamSpec>& specs) {
    QMap<QString, QString> map;  // 20261031 ZJH 键 → 签名，QMap 按键天然有序
    for (const ParamSpec& s : specs) map.insert(s.strKey, paramSignature(s));  // 20261031 ZJH 每个参数算一条签名
    return map;                  // 20261031 ZJH 返回整份签名表
}

}
