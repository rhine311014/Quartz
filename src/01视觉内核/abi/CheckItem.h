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
// header-only 常量，不进导出表也不动任何结构布局，kAbiVersion 不动
inline constexpr const char* kFieldSkipped = "skipped";   // 引擎给「不适用」（条件没放行）的节点写的标记，值 "branch"；判定 / 通信节点据此当它不参与
inline constexpr const char* kFieldBranch  = "branch";    // bool ×1：条件节点的放行结论，引擎读它决定下游走不走
// 20260928 ZJH ⑤b 逐个检测（设计 docs/superpowers/specs/2026-09-28-quartz-per-instance-inspection-design.md 修订 v2 R6 / R7）：skipped 标记的两种值。
// 第一个元素是原因；noinstance 另带第二个元素 = 源节点名（判定点名用）。单跑播种「不适用」只认 branch（noinstance 不是分支没走）
inline constexpr const char* kSkipBranch     = "branch";       // 条件没放行，这一支本件不适用（④）
inline constexpr const char* kSkipNoInstance = "noinstance";   // 逐个检测的源这一件一个都没有（没跑成 / 一个都没找到）——区内「没有可测」
// 20260928 ZJH ⑤b 引擎写回区内节点时另写的**保留字段名**（别的算子不许输出同名字段，TestToolCatalog 遍历拦）
inline constexpr const char* kFieldOks         = "oks";           // Bool 列表（each 轴）：逐个的结论；ok 仍是单值 = 全部个的与（Ruling ⑤b-h）
inline constexpr const char* kFieldPayloadInst = "payloadInst";   // Int ×1：无轴载荷（剖面、边候选…）留的是第几个（0 起）
inline constexpr const char* kFieldSegPrefix   = "seg_";          // <节点>.seg_<轴>：各个在该轴上的段长（Ruling ⑤b-v：字段名不能带点，键按最后一个点切节点名）
inline constexpr const char* kAxisEach         = "each";          // 写回后的逐个列表的轴名（独立轴名，不与区内二级匹配自己的 instance 轴混）
// 20260928 ZJH ⑤b 检查项 QVariantMap 上引擎盖的两个键（CheckItem 结构体的对应字段 P3 加；先按键读写，经 CheckItem 往返会吞未知键）
inline constexpr const char* kItemInst = "inst";   // 这一项属于第几个（0 起）；没有 = 不是逐个的
inline constexpr const char* kItemNote = "note";   // 这一项的原因（引擎补的 NaN 项写这一个为什么没量）

// 20260903 ZJH 检查项：一条「实测值对限值」的判定，算子产出、判定算子汇总、界面列表显示。header-only，
// 不进 abi 的导出表与结构布局（kAbiVersion 不动）。存进 ResultTable 时用 toVariant() 变成 QVariantMap，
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
