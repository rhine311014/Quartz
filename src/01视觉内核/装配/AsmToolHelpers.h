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
    return f;  // 20261031 ZJH 交回填好的字段描述
}

// 20261010 ZJH 一个逐位置（逐点）的列表字段：同一工步里轴名相同的列表，同一下标是同一个位置 / 点
inline abi::FieldDesc listField(const char* szName, const QString& strDisplay, int nElemType, const QString& strUnit = QString(),
                                const QString& strAxis = QStringLiteral("position")) {
    abi::FieldDesc f = field(szName, strDisplay, QMetaType::QVariantList, strUnit);  // 20261031 ZJH 先按列表类型造出基本字段，再补多行信息
    f.bMultiRow = true;       // 20261010 ZJH 多行
    f.nElemType = nElemType;  // 20261010 ZJH 元素类型
    f.strAxis = strAxis;      // 20261010 ZJH 平行列表的轴名
    return f;                 // 20261031 ZJH 交回列表字段描述
}

// 20261010 ZJH 整数参数
inline abi::ParamSpec intSpec(const char* szKey, const QString& strLabel, const QString& strGroup, int nDef, int nMin, int nMax, const QString& strSuffix,
                              const QString& strTip, abi::ParamTier tier = abi::ParamTier::Field) {
    abi::ParamSpec s;  // 20261031 ZJH 新的参数规格
    s.strKey = QLatin1String(szKey);  // 20261031 ZJH 参数键（方案里存的名字）
    s.strLabel = strLabel;            // 20261031 ZJH 界面上的标签
    s.tier = tier;                    // 20261031 ZJH 属性表分层：现场 / 判定 / 专家等，缺省现场
    s.strGroup = strGroup;            // 20261031 ZJH 界面分组
    s.type = abi::ParamType::Int;     // 20261031 ZJH 整数类型
    s.varDefault = nDef;              // 20261031 ZJH 缺省值
    s.varMin = nMin;                  // 20261031 ZJH 下限
    s.varMax = nMax;                  // 20261031 ZJH 上限
    s.strSuffix = strSuffix;          // 20261031 ZJH 数值后缀（单位）
    s.strTip = strTip;                // 20261031 ZJH 悬停说明
    return s;  // 20261031 ZJH 交回整数参数规格
}

// 20261010 ZJH 浮点参数
inline abi::ParamSpec dblSpec(const char* szKey, const QString& strLabel, const QString& strGroup, double dDef, double dMin, double dMax, int nDecimals,
                              const QString& strSuffix, const QString& strTip, abi::ParamTier tier = abi::ParamTier::Field) {
    abi::ParamSpec s;  // 20261031 ZJH 新的参数规格
    s.strKey = QLatin1String(szKey);  // 20261031 ZJH 参数键
    s.strLabel = strLabel;            // 20261031 ZJH 界面上的标签
    s.tier = tier;                    // 20261031 ZJH 层级
    s.strGroup = strGroup;            // 20261031 ZJH 界面分组
    s.type = abi::ParamType::Double;  // 20261031 ZJH 浮点类型
    s.varDefault = dDef;              // 20261031 ZJH 缺省值
    s.varMin = dMin;                  // 20261031 ZJH 下限
    s.varMax = dMax;                  // 20261031 ZJH 上限
    s.nDecimals = nDecimals;          // 20261031 ZJH 显示的小数位数
    s.strSuffix = strSuffix;          // 20261031 ZJH 数值后缀（单位）
    s.strTip = strTip;                // 20261031 ZJH 悬停说明
    return s;  // 20261031 ZJH 交回浮点参数规格
}

// 20261011 ZJH 布尔参数
inline abi::ParamSpec boolSpec(const char* szKey, const QString& strLabel, const QString& strGroup, bool bDef, const QString& strTip,
                               abi::ParamTier tier = abi::ParamTier::Field) {
    abi::ParamSpec s;  // 20261031 ZJH 新的参数规格
    s.strKey = QLatin1String(szKey);  // 20261031 ZJH 参数键
    s.strLabel = strLabel;            // 20261031 ZJH 界面上的标签
    s.tier = tier;                    // 20261031 ZJH 层级
    s.strGroup = strGroup;            // 20261031 ZJH 界面分组
    s.type = abi::ParamType::Bool;    // 20261031 ZJH 布尔类型
    s.varDefault = bDef;              // 20261031 ZJH 缺省值
    s.strTip = strTip;                // 20261031 ZJH 悬停说明
    return s;  // 20261031 ZJH 交回布尔参数规格
}

// 20261011 ZJH 枚举参数（取值 0、1、2…，与文字一一对应）
inline abi::ParamSpec enumSpec(const char* szKey, const QString& strLabel, const QString& strGroup, int nDef, const QStringList& lstText, const QString& strTip,
                               abi::ParamTier tier = abi::ParamTier::Field) {
    abi::ParamSpec s;  // 20261031 ZJH 新的参数规格
    s.strKey = QLatin1String(szKey);  // 20261031 ZJH 参数键
    s.strLabel = strLabel;            // 20261031 ZJH 界面上的标签
    s.tier = tier;                    // 20261031 ZJH 层级
    s.strGroup = strGroup;            // 20261031 ZJH 界面分组
    s.type = abi::ParamType::Enum;    // 20261031 ZJH 枚举类型
    s.varDefault = nDef;              // 20261031 ZJH 缺省取值（文字的下标）
    s.lstEnumText = lstText;          // 20261031 ZJH 各取值的显示文字
    for (int i = 0; i < lstText.size(); ++i) s.lstEnumValue << i;   // 20261011 ZJH 值 = 下标
    s.strTip = strTip;                // 20261031 ZJH 悬停说明
    return s;  // 20261031 ZJH 交回枚举参数规格
}

// 20261010 ZJH 三元组写进结果表（x / y / d 三个键）
inline void putTriple(abi::ToolContext& ctx, const char* szX, const char* szY, const char* szD, double dX, double dY, double dD) {
    ctx.table().setScalar(ctx.strNode, QLatin1String(szX), {dX});  // 20261031 ZJH 写 X 分量，挂在本节点名下
    ctx.table().setScalar(ctx.strNode, QLatin1String(szY), {dY});  // 20261031 ZJH 写 Y 分量
    ctx.table().setScalar(ctx.strNode, QLatin1String(szD), {dD});  // 20261031 ZJH 写角度分量
}

// 20261010 ZJH 位姿 → 简短文字（子步备注、原因里用；单位 mm / 度，4 位小数）
inline QString poseText(const align::Pose& p) {
    return QStringLiteral("(%1, %2, %3°)").arg(p.dX, 0, 'f', 4).arg(p.dY, 0, 'f', 4).arg(p.dDeg, 0, 'f', 4);   // i18n: skip（数字格式）
}

}   // namespace quartz::assembly::toolhelp
