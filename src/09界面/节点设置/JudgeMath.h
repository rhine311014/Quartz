#pragma once
// 20260914 ZJH M1-T5（学基恩士 K5「判定页」）的**纯逻辑层**：两件事，都不碰部件、不碰 Solution。
//
// ① 「±公差」→ 上下限。操作员看着当前值 80.3，说"±2%"，得到 78.7 / 81.9 写回 diameterMin/Max。
//    这比手填两个数快得多，也不容易把上下限填反（填反之后每一件都判 NG，现场会以为相机坏了）。
// ② 一条检查项的上下限**存在哪两个参数键里**。这层对应关系算子没有统一声明：找圆是 diameterMin/Max
//    （`<字段>Min/Max` 惯例），卡尺与浓淡是裸的 min/max，圆度只有 roundnessMax（单边）。判定页要改的
//    正是这两个键，猜错了会把公差写进一个不存在的参数——setParam 会拒，但用户看到的只是"改不了"。
//    所以按算子的 ParamSpec 表来解析：只认 tier==Judge 的规格（那正是"判定用参数"的标签），
//    先找 `<字段>Min/Max`，找不到再回落到 min/max；两边各自可缺（单边限）。
#include "ParamSpec.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

struct ToleranceRange {
    double dMin = 0.0;
    double dMax = 0.0;
};

// 20260914 ZJH dTol：绝对公差（单位同 dValue）或百分比（bPercent 时 2 表示 ±2%）。
// 结果按 nDecimals 四舍五入——写回参数的数要与参数规格的小数位一致，否则界面显示 78.694 而参数表里
// 是 78.69，用户会以为改没生效。负公差按绝对值处理：±(-2) 没有意义，写它的人想表达的就是 ±2
ToleranceRange toleranceRange(double dValue, double dTol, bool bPercent, int nDecimals);

struct LimitKeys {
    QString strMinKey;   // 空 = 这一项没有下限参数（单边）
    QString strMaxKey;   // 空 = 没有上限参数
    bool found() const { return !strMinKey.isEmpty() || !strMaxKey.isEmpty(); }
};

// 20260914 ZJH strField 是 CheckItem::strSource 里点号后面那一段（「找圆.diameter」→ "diameter"）。
// 只在 tier==Judge 的规格里找——Field/Expert 里也可能有叫 xxxMin 的（比如搜索范围 scaleRowMin），
// 那些是算法参数不是判定限，改了会把算子搞坏
LimitKeys limitKeysFor(const QVector<abi::ParamSpec>& vecSpecs, const QString& strField);

// 20260914 ZJH 「找圆.diameter」→ "diameter"。没有点号时原样返回（strSource 理论上总有点号，但界面不赌上游）
QString fieldOfSource(const QString& strSource);

// 20260915 ZJH M8-T2（U-17）：运行画面直改上下限前的合法性检查。返回空串 = 可以写；否则是给用户看的原因。
// 只查两条：不是数（NaN / inf）不能写；两边都有限值时下限不能大于上限——写反之后每一件都判 NG，现场会以为
// 相机坏了。单边限（keys 只有一边）只查那一边，另一栏填什么都不看；两边都没有键说明这一项根本没有可改的参数
QString limitEditError(const LimitKeys& keys, double dMin, double dMax);

}
