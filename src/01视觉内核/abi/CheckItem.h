#pragma once
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <cmath>

namespace quartz::abi {

// 20260903 ZJH 结果表键名约定（S1 设计 §2.1）：所有算子共用这四个字段名，清单/判定/界面按它们找，不猜
inline constexpr const char* kFieldOk      = "ok";        // bool ×1：本节点判定
inline constexpr const char* kFieldItems   = "items";     // CheckItem 列表
inline constexpr const char* kFieldOverlay = "overlay";   // OverlayItem 列表
inline constexpr const char* kFieldBase    = "base";      // HHomMat2D：基准坐标系（S0-b3 已定）
// 20260927 ZJH ④ 条件跳过：两个**保留字段名**（别的算子不许输出同名字段，TestToolCatalog 遍历全部已登记算子拦）。
// header-only 常量，不进导出表也不动任何结构布局，kAbiVersion 保持 2
inline constexpr const char* kFieldSkipped = "skipped";   // 引擎给「不适用」（条件没放行）的节点写的标记，值 "branch"；判定 / 通信节点据此当它不参与
inline constexpr const char* kFieldBranch  = "branch";    // bool ×1：条件节点的放行结论，引擎读它决定下游走不走

// 20260903 ZJH 检查项：一条「实测值对限值」的判定，算子产出、判定算子汇总、界面列表显示。header-only，
// 不进 abi 的导出表与结构布局（kAbiVersion 保持 2）。存进 ResultTable 时用 toVariant() 变成 QVariantMap，
// 键名固定，两边都不手写字符串
struct CheckItem {
    QString strNode;        // 打包时由工位线程填，算子留空
    QString strName;        // 显示名，如「直径」
    QString strSource;      // 节点.字段，如「找圆.diameter」
    double  dValue = 0.0;
    double  dMin = -1e9;    // 20260903 ZJH ±1e9 视为不限：Double 参数没有「空」，用哨兵而不是另加一个 bool
    double  dMax = 1e9;
    QString strUnit;
    bool    bOk = false;

    static bool unlimited(double d) { return d <= -1e9 || d >= 1e9; }
    // 20260903 ZJH NaN 永远不在范围内：卡尺量不到边、找圆拟合失败时 value 是 NaN，必须判不合格而不是「没有限值就合格」
    static bool inRange(double dValue, double dMin, double dMax) {
        if (std::isnan(dValue)) return false;
        if (!unlimited(dMin) && dValue < dMin) return false;
        if (!unlimited(dMax) && dValue > dMax) return false;
        return true;
    }
    QVariantMap toVariant() const {
        QVariantMap m;
        m.insert(QStringLiteral("name"), strName);
        m.insert(QStringLiteral("source"), strSource);
        m.insert(QStringLiteral("value"), dValue);
        m.insert(QStringLiteral("min"), dMin);
        m.insert(QStringLiteral("max"), dMax);
        m.insert(QStringLiteral("unit"), strUnit);
        m.insert(QStringLiteral("ok"), bOk);
        return m;
    }
    static CheckItem fromVariant(const QVariantMap& m) {
        CheckItem it;
        it.strName = m.value(QStringLiteral("name")).toString();
        it.strSource = m.value(QStringLiteral("source")).toString();
        it.dValue = m.value(QStringLiteral("value"), 0.0).toDouble();
        it.dMin = m.value(QStringLiteral("min"), -1e9).toDouble();
        it.dMax = m.value(QStringLiteral("max"), 1e9).toDouble();
        it.strUnit = m.value(QStringLiteral("unit")).toString();
        it.bOk = m.value(QStringLiteral("ok"), false).toBool();
        return it;
    }
};

inline QVariantList checkItemsToList(const QVector<CheckItem>& vec) {
    QVariantList lst;
    for (const CheckItem& it : vec) lst.push_back(it.toVariant());
    return lst;
}
inline QVector<CheckItem> checkItemsFromList(const QVariantList& lst) {
    QVector<CheckItem> vec;
    for (const QVariant& v : lst) vec.push_back(CheckItem::fromVariant(v.toMap()));
    return vec;
}

}
