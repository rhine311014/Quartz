#include "ParamSet.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::abi {

// 20260922 ZJH 见头文件
QUARTZ_ABI_API QVariantMap ParamSet::toMap() const { return m_map; }

// 20261031 ZJH 比快照与当前，算出取消时要写回的键与旧值（规则见头文件）
QUARTZ_ABI_API QVariantMap paramsToRollback(const ParamSet& snapshot, const ParamSet& current) {
    QVariantMap mapOut;  // 20261031 ZJH 要写回的键 → 快照里的旧值
    const QVariantMap mapSnap = snapshot.toMap();  // 20261031 ZJH 开窗时的快照
    const QVariantMap mapCur  = current.toMap();   // 20261031 ZJH 此刻正在用的参数
    // 20261031 ZJH 逐个看快照里的键，新加的键不在快照里，自然不管
    for (auto it = mapSnap.constBegin(); it != mapSnap.constEnd(); ++it) {
        const auto itCur = mapCur.constFind(it.key());  // 20261031 ZJH 在当前参数里找同名键
        // 20260922 ZJH 键还在、值也一样：一个字都不用动。**这一条很重要**——
        // 无差别地把整份快照写回去，会让每个键都走一遍 setParam（置脏、审计、热更新回调），
        // 把一次"什么都没改的取消"变成一整轮参数下发
        if (itCur != mapCur.constEnd() && itCur.value() == it.value()) continue;
        mapOut.insert(it.key(), it.value());  // 20261031 ZJH 值被改过或键被删了，记下要写回旧值
    }
    return mapOut;   // 空表 = 没改过，调用方据此可以一句提示都不用出
}


void ParamSet::set(const QString& strKey, const QVariant& value) { m_map.insert(strKey, value); }  // 20261031 ZJH 写入或覆盖一个键
QVariant ParamSet::value(const QString& strKey, const QVariant& varDefault) const { return m_map.value(strKey, varDefault); }  // 20261031 ZJH 读一个键，没有就给缺省值
bool ParamSet::contains(const QString& strKey) const { return m_map.contains(strKey); }            // 20261031 ZJH 有没有这个键
QStringList ParamSet::keys() const { return m_map.keys(); }  // 20261031 ZJH 全部键名
QJsonObject ParamSet::toJson() const { return QJsonObject::fromVariantMap(m_map); }                // 20261031 ZJH 整份转成 JSON，存方案用
ParamSet ParamSet::fromJson(const QJsonObject& o) { ParamSet ps; ps.m_map = o.toVariantMap(); return ps; }  // 20261031 ZJH 从 JSON 整份读回，不做校验

// 20261031 ZJH 按参数声明校验并修正一份参数：能修的修并记下，不能修的整体拒绝
bool ParamSet::validate(const QVector<ParamSpec>& specs, ParamSet& io, QString* pErr, QStringList* pCorrections) {
    // 20260903 ZJH 全改在副本上（终审 I4）：spec §5.6 的「拒绝」必须是「什么都没变」。原来边改 io 边校验，
    // 枚举拒绝时前面几个键的缺省填入与钳制已经写进 io 了，界面回显的是一份既没被接受也不等于用户输入的参数
    ParamSet out = io;
    // 20260903 ZJH 入口清空：调用方常复用同一个 strErr，上一轮的旧错误留着会被当成本轮的
    if (pErr) pErr->clear();
    // 20260903 ZJH 修正条目也先攒在局部：拒绝时一条都不该追加给调用方
    QStringList lstFixes;
    // 20261031 ZJH 逐条参数声明核对
    for (const ParamSpec& spec : specs) {
        if (!out.contains(spec.strKey)) { out.set(spec.strKey, spec.varDefault); continue; }   // 20260902 ZJH 缺省填入不算修正
        const QVariant varOld = out.value(spec.strKey);  // 20261031 ZJH 校验前的原值，比对与写修正记录用
        switch (spec.type) {  // 20261031 ZJH 按参数类型分别校验
        case ParamType::Int: {  // 20261031 ZJH 整数：钳到上下界，再按奇数约束修
            qlonglong n = varOld.toLongLong();           // 20261031 ZJH 先按 64 位整数取值，防大数截断
            if (spec.varMin.isValid() && n < spec.varMin.toLongLong()) n = spec.varMin.toLongLong();  // 20261031 ZJH 低于下界就钳到下界
            if (spec.varMax.isValid() && n > spec.varMax.toLongLong()) n = spec.varMax.toLongLong();  // 20261031 ZJH 高于上界就钳到上界
            // 20260902 ZJH 奇数约束：偶数加一；加一越上界就减二，仍是奇数且不越界
            if (spec.bOddOnly && n % 2 == 0) { n += 1; if (spec.varMax.isValid() && n > spec.varMax.toLongLong()) n -= 2; }
            if (n != varOld.toLongLong()) {  // 20261031 ZJH 值被改过才写回并记一条修正
                out.set(spec.strKey, n);     // 20261031 ZJH 写回修正后的值
                lstFixes << QStringLiteral("%1: %2 -> %3").arg(spec.strKey).arg(varOld.toLongLong()).arg(n);  // 20261031 ZJH 修正记录形如「键: 旧 -> 新」
            }
            break;
        }
        case ParamType::Double: {  // 20261031 ZJH 浮点：只钳上下界
            double d = varOld.toDouble();  // 20261031 ZJH 原值转浮点
            if (spec.varMin.isValid() && d < spec.varMin.toDouble()) d = spec.varMin.toDouble();  // 20261031 ZJH 低于下界就钳到下界
            if (spec.varMax.isValid() && d > spec.varMax.toDouble()) d = spec.varMax.toDouble();  // 20261031 ZJH 高于上界就钳到上界
            if (d != varOld.toDouble()) {  // 20261031 ZJH 值被改过才写回并记一条修正
                out.set(spec.strKey, d);   // 20261031 ZJH 写回修正后的值
                lstFixes << QStringLiteral("%1: %2 -> %3").arg(spec.strKey).arg(varOld.toDouble()).arg(d);  // 20261031 ZJH 记一条修正
            }
            break;
        }
        case ParamType::Enum: {  // 20261031 ZJH 枚举：值必须在枚举表里
            // 20260902 ZJH 枚举没有「最近的合法值」，改不了就拒绝，让界面回显原因
            if (!spec.lstEnumValue.contains(varOld)) {
                if (pErr) *pErr = QCoreApplication::translate("ParamSet", "键 %1 的值 %2 不在枚举表内").arg(spec.strKey, varOld.toString());  // 20261031 ZJH 写拒绝原因：哪个键、什么值不在表内
                return false;   // 20260903 ZJH io 与 pCorrections 一个字都没动过
            }
            break;
        }
        // 20260918 ZJH P2：File / Folder 的值就是一个路径字符串，校验规则与 Text 逐字相同——
        // 不在这里查「文件存不存在」：方案可能在另一台机器上编辑（路径此刻不存在很正常），存在性由算子自己在运行时报
        case ParamType::Bool: case ParamType::Text: case ParamType::Button: case ParamType::Roi:
        case ParamType::File: case ParamType::Folder:  // 20261031 ZJH 布尔、文本、按钮、区域、文件、文件夹这几类不校验
            break;
        }
    }
    // 20260903 ZJH 全程无拒绝才落地：到这里 out 是完整校验过的一份，整体换给调用方
    io = out;
    if (pCorrections) *pCorrections << lstFixes;  // 20261031 ZJH 全部通过后才把修正记录交给调用方
    return true;  // 20261031 ZJH 校验通过，io 已换成修正后的值
}

}
