#pragma once
// 20261011 ZJH Q2a-T3 装配内置工具共用的小函数（原在 AsmToolsSteps.cpp 的匿名命名空间里，计算段五个工步也要用，搬到这里）：
// 输出字段、参数规格的造法，结果表写三元组，位姿的简短文字。只给装配内置工具的 .cpp 用
#include "ParamSpec.h"     // abi::ParamSpec
#include "FieldDesc.h"     // abi::FieldDesc
#include "ToolContext.h"   // abi::ToolContext
#include "AlignTypes.h"    // align::Pose
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariantList>

namespace quartz::assembly::toolhelp {

// 20261010 ZJH 一个标量输出字段
inline abi::FieldDesc field(const char* szName, const QString& strDisplay, int nType, const QString& strUnit = QString()) {
    abi::FieldDesc f;                    // 20261010 ZJH 新字段
    f.strName = QLatin1String(szName);   // 20261010 ZJH 字段名
    f.strDisplay = strDisplay;           // 20261010 ZJH 显示名
    f.nType = nType;                     // 20261010 ZJH 类型
    f.strUnit = strUnit;                 // 20261010 ZJH 单位
    return f;
}

// 20261010 ZJH 一个逐位置（逐点）的列表字段：同一工步里轴名相同的列表，同一下标是同一个位置 / 点
inline abi::FieldDesc listField(const char* szName, const QString& strDisplay, int nElemType, const QString& strUnit = QString(),
                                const QString& strAxis = QStringLiteral("position")) {
    abi::FieldDesc f = field(szName, strDisplay, QMetaType::QVariantList, strUnit);
    f.bMultiRow = true;       // 20261010 ZJH 多行
    f.nElemType = nElemType;  // 20261010 ZJH 元素类型
    f.strAxis = strAxis;      // 20261010 ZJH 平行列表的轴名
    return f;
}

// 20261010 ZJH 整数参数
inline abi::ParamSpec intSpec(const char* szKey, const QString& strLabel, const QString& strGroup, int nDef, int nMin, int nMax, const QString& strSuffix,
                              const QString& strTip, abi::ParamTier tier = abi::ParamTier::Field) {
    abi::ParamSpec s;
    s.strKey = QLatin1String(szKey);
    s.strLabel = strLabel;
    s.tier = tier;
    s.strGroup = strGroup;
    s.type = abi::ParamType::Int;
    s.varDefault = nDef;
    s.varMin = nMin;
    s.varMax = nMax;
    s.strSuffix = strSuffix;
    s.strTip = strTip;
    return s;
}

// 20261010 ZJH 浮点参数
inline abi::ParamSpec dblSpec(const char* szKey, const QString& strLabel, const QString& strGroup, double dDef, double dMin, double dMax, int nDecimals,
                              const QString& strSuffix, const QString& strTip, abi::ParamTier tier = abi::ParamTier::Field) {
    abi::ParamSpec s;
    s.strKey = QLatin1String(szKey);
    s.strLabel = strLabel;
    s.tier = tier;
    s.strGroup = strGroup;
    s.type = abi::ParamType::Double;
    s.varDefault = dDef;
    s.varMin = dMin;
    s.varMax = dMax;
    s.nDecimals = nDecimals;
    s.strSuffix = strSuffix;
    s.strTip = strTip;
    return s;
}

// 20261011 ZJH 布尔参数
inline abi::ParamSpec boolSpec(const char* szKey, const QString& strLabel, const QString& strGroup, bool bDef, const QString& strTip,
                               abi::ParamTier tier = abi::ParamTier::Field) {
    abi::ParamSpec s;
    s.strKey = QLatin1String(szKey);
    s.strLabel = strLabel;
    s.tier = tier;
    s.strGroup = strGroup;
    s.type = abi::ParamType::Bool;
    s.varDefault = bDef;
    s.strTip = strTip;
    return s;
}

// 20261011 ZJH 枚举参数（取值 0、1、2…，与文字一一对应）
inline abi::ParamSpec enumSpec(const char* szKey, const QString& strLabel, const QString& strGroup, int nDef, const QStringList& lstText, const QString& strTip,
                               abi::ParamTier tier = abi::ParamTier::Field) {
    abi::ParamSpec s;
    s.strKey = QLatin1String(szKey);
    s.strLabel = strLabel;
    s.tier = tier;
    s.strGroup = strGroup;
    s.type = abi::ParamType::Enum;
    s.varDefault = nDef;
    s.lstEnumText = lstText;
    for (int i = 0; i < lstText.size(); ++i) s.lstEnumValue << i;   // 20261011 ZJH 值 = 下标
    s.strTip = strTip;
    return s;
}

// 20261010 ZJH 三元组写进结果表（x / y / d 三个键）
inline void putTriple(abi::ToolContext& ctx, const char* szX, const char* szY, const char* szD, double dX, double dY, double dD) {
    ctx.table().setScalar(ctx.strNode, QLatin1String(szX), {dX});
    ctx.table().setScalar(ctx.strNode, QLatin1String(szY), {dY});
    ctx.table().setScalar(ctx.strNode, QLatin1String(szD), {dD});
}

// 20261010 ZJH 位姿 → 简短文字（子步备注、原因里用；单位 mm / 度，4 位小数）
inline QString poseText(const align::Pose& p) {
    return QStringLiteral("(%1, %2, %3°)").arg(p.dX, 0, 'f', 4).arg(p.dY, 0, 'f', 4).arg(p.dDeg, 0, 'f', 4);   // i18n: skip（数字格式）
}

}   // namespace quartz::assembly::toolhelp
