#pragma once
// 20261029 ZJH 全仓审核相邻问题（审核 S7 的编辑期一侧）：「PLC 写」分配表里 format / wordOrder 的白名单与 scale 的取值规则。
// 运行期（06检测工具/00公共/PlcWordCodec.h → PlcWriteParams::parseRows）与编辑期体检（01视觉内核/NodeRefCheck 的 checkRows）共用这一份——
// 原来白名单只在 PlcWordCodec.h 里，体检只核 key，分配表写错要到产线跑起来才报 ConfigError。
// 内核不许包含检测工具目录（依赖方向规则，见 TestSourceRules），所以下沉到 abi（同 CalcRules / Expr 的做法）。
// header-only、全部 inline：不进导出表、不改任何结构布局，kAbiVersion 不动
#include <QLatin1String>
#include <QString>
#include <cmath>   // std::isfinite

namespace quartz::abi {

// 20261029 ZJH format 白名单（从 PlcWordCodec.h 挪来，口径不变）。参数：s - format 原文；返回：是不是 u16 / s16 / u32 / s32 / f32 之一（区分大小写）
inline bool plcFormatKnown(const QString& s) {
    return s == QLatin1String("u16") || s == QLatin1String("s16") || s == QLatin1String("u32")
        || s == QLatin1String("s32") || s == QLatin1String("f32");   // 20261029 ZJH 五档之一才算认识
}

// 20261029 ZJH 字序白名单（从 PlcWordCodec.h 挪来，口径不变）。参数：s - wordOrder 原文；返回：是不是 highFirst / lowFirst 之一（区分大小写）
inline bool plcOrderKnown(const QString& s) {
    return s == QLatin1String("highFirst") || s == QLatin1String("lowFirst");   // 20261029 ZJH 两档之一才算认识
}

// 20261029 ZJH 乘数能不能用（调用方按 QJsonValue::toDouble(1.0) 取值：缺键 / 不是数按 1）。
// 参数：dScale - 乘数；返回：有限且非零。为 0 会把每个读数都压成 0 写进 PLC——「看着成功的错」，必须拦
inline bool plcScaleUsable(double dScale) {
    return std::isfinite(dScale) && dScale != 0.0;   // 20261029 ZJH 有限、非零才算能用
}

}   // namespace quartz::abi
