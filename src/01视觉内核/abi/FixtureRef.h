#pragma once
// ============================================================================
// 20261101 ZJH 位置修正（Fixture）的「参考位姿已设」判据与「把这一帧设为基准」要写的键——算子与界面共用的唯一一份。
// 用户 11-01 拍板「基准只用按钮设，不自动设」：
//   · 算子（06检测工具/17位置修正 FixtureParams::fromSet）按它判这一轮发不发基准；
//   · 界面（09界面 工具面板的黄条 / 「把这一帧设为基准」按钮）按它判显示「还没设基准」还是「基准：…」，按钮点了按它写哪几个键。
// 两边各写一份迟早走岔（界面说已设、算子却报没设，现场就再也对不上了），所以放在 abi 下：算子插件只链 quartz_abi，
// 界面经 quartz_vision 传递链到它；依赖方向不变（09界面 不包含 06检测工具 的文件）。
// 纯头文件、只用 Qt Core 与 ParamSet 的导出成员：不进导出表、不改任何结构布局、kAbiVersion 不动。线程：无状态，任意线程可调
// ============================================================================
#include "ParamSet.h"

#include <QString>
#include <cmath>

namespace quartz::abi {

inline constexpr const char* kFixtureType = "Fixture";        // 20261101 ZJH 位置修正的类型名（界面按它认「这是位置修正」）
inline constexpr double kFixtureRefCol2Default = 100.0;       // 20261101 ZJH 第二参考点列的缺省（与规格表 refCol2 同值：缺省 (0, 100) 不与第一点重合）

// 20261101 ZJH 参考位姿已设吗（纯值版）：标记为真，或（老方案兼容）参考值有一项不是缺省。
// 为什么不按「方案里有没有 refTaught 这个键」判：引擎在交给算子之前先 ParamSet::validate，缺键已被补成缺省「假」，
// 分不出「老方案没这个键」与「新方案写了假」。所以退一步：标记 OR 参考值非缺省——老方案（参考值手抄过）照旧算已设，
// 新插进来的位置修正参考值全是缺省，算未设。代价：标记写了假、参考值却非缺省时也算已设——将来做「清除基准」要连参考值一起清回缺省
// 参数: bFlag - refTaught 键的值；strKind - 基准来源（point / pointAngle / twoPoints）；其余 - 五个参考值
// 返回: 真 = 已设（算子照常发基准）；假 = 未设（算子报「还没设基准」、不发基准）
inline bool fixtureRefTaught(bool bFlag, const QString& strKind, double dRefRow, double dRefCol, double dRefAngle, double dRefRow2, double dRefCol2) {
    const bool bRefMoved = dRefRow != 0.0 || dRefCol != 0.0 || dRefAngle != 0.0;   // 20261101 ZJH 第一点或参考角动过（缺省全是 0）
    // 20261101 ZJH 两点来源再看第二点：它的缺省是 (0, 100)（不是 0），按「不等于缺省」判；别的来源不读第二点，不算
    const bool bRef2Moved = strKind == QLatin1String("twoPoints") && (dRefRow2 != 0.0 || dRefCol2 != kFixtureRefCol2Default);
    return bFlag || bRefMoved || bRef2Moved;   // 20261101 ZJH 三者任一成立就算已设
}

// 20261101 ZJH 参考位姿已设吗（参数集版）：没写的键按规格缺省读——界面手里的节点参数是稀疏的（没改过的键不在），算子手里的是补齐过的，两边同一结论
// 参数: params - 位置修正节点的参数（可稀疏）
// 返回: 同上
inline bool fixtureRefTaught(const ParamSet& params) {
    // 20261101 ZJH 逐键取值，缺键取规格缺省（refTaught 假、来源单点、参考值 0、第二点 (0, 100)）
    return fixtureRefTaught(params.value(QStringLiteral("refTaught"), false).toBool(), params.value(QStringLiteral("sourceKind"), QStringLiteral("point")).toString(),
                            params.value(QStringLiteral("refRow"), 0.0).toDouble(), params.value(QStringLiteral("refCol"), 0.0).toDouble(),
                            params.value(QStringLiteral("refAngle"), 0.0).toDouble(), params.value(QStringLiteral("refRow2"), 0.0).toDouble(),
                            params.value(QStringLiteral("refCol2"), kFixtureRefCol2Default).toDouble());
}

// 20261101 ZJH 「把这一帧设为基准」要写的键：本节点这一帧输出的 cur* 抄进 ref*（两点时 curRow2 / curCol2 抄进 refRow2 / refCol2），并 refTaught = 真。
// 一次写完（界面推一条多键命令 = 一步撤销）。这一帧该有的值不全是有限数时不出参数（*pbOk 假）——按钮此时本该灰着，这里再兜一道
// 参数: strKind - 基准来源；dCur* - 本节点这一帧的 curRow / curCol / curAngle / curRow2 / curCol2（没有的给 NaN）；pbOk - 回填能不能设（可空）
// 返回: 要写的参数（能设时 6 或 4 个键；不能设时为空集）
inline ParamSet fixtureTeachParams(const QString& strKind, double dCurRow, double dCurCol, double dCurAngle, double dCurRow2, double dCurCol2, bool* pbOk = nullptr) {
    ParamSet ps;                                                     // 20261101 ZJH 要写的键值
    const bool bTwo = strKind == QLatin1String("twoPoints");         // 20261101 ZJH 两点来源：还要第二点
    const bool bAngle = strKind == QLatin1String("pointAngle");      // 20261101 ZJH 点 + 角度：角度必须量到
    bool bOk = std::isfinite(dCurRow) && std::isfinite(dCurCol);     // 20261101 ZJH 第一点必须有限
    if (bAngle) bOk = bOk && std::isfinite(dCurAngle);               // 20261101 ZJH 点 + 角度：角度也要有限
    if (bTwo) bOk = bOk && std::isfinite(dCurRow2) && std::isfinite(dCurCol2);   // 20261101 ZJH 两点：第二点也要有限
    if (pbOk) *pbOk = bOk;                                           // 20261101 ZJH 回填能不能设
    if (!bOk) return ps;                                             // 20261101 ZJH 不全：空集，调用方不写
    // 20261101 ZJH 参考角规格量程 ±180°：先归一到 [−180, 180]（匹配给的角度可能在别的周期里），免得写进去被静默钳位成另一个角
    const double dAngle = std::isfinite(dCurAngle) ? std::remainder(dCurAngle, 360.0) : 0.0;   // 20261101 ZJH 单点来源恒 0；NaN 也当 0（单点不读它）
    ps.set(QStringLiteral("refRow"), dCurRow);       // 20261101 ZJH 参考行 = 这一帧当前行（含偏移，与算子比较的口径一致）
    ps.set(QStringLiteral("refCol"), dCurCol);       // 20261101 ZJH 参考列 = 这一帧当前列
    ps.set(QStringLiteral("refAngle"), dAngle);      // 20261101 ZJH 参考角 = 这一帧当前角（归一后）
    // 20261101 ZJH 两点来源：第二个参考点也抄
    if (bTwo) {
        ps.set(QStringLiteral("refRow2"), dCurRow2);  // 20261101 ZJH 第二参考点行
        ps.set(QStringLiteral("refCol2"), dCurCol2);  // 20261101 ZJH 第二参考点列
    }
    ps.set(QStringLiteral("refTaught"), true);       // 20261101 ZJH 已设标记：参考值恰好全是缺省（原点）时也算设过
    return ps;                                       // 20261101 ZJH 交回要写的键值
}

}   // namespace quartz::abi
