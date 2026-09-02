#pragma once
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>

namespace quartz::abi {

enum class ParamTier { Field, Judge, Expert, Display };   // 现场 / 判定 / 专家 / 显示
enum class ParamType { Bool, Int, Double, Text, Enum, Button, Roi };

// 20260902 ZJH 算子静态声明参数（spec §2 原则 4）：界面按它渲染，没有手写的算子对话框；
// Roi 由界面层的在图编辑器处理，值以 JSON 存
struct ParamSpec {
    QString      strKey;
    QString      strLabel;
    ParamTier    tier = ParamTier::Field;
    QString      strGroup;
    ParamType    type = ParamType::Double;
    QVariant     varDefault, varMin, varMax;
    int          nDecimals = 2;
    QStringList  lstEnumText;
    QVariantList lstEnumValue;
    QString      strSuffix;
    QString      strTip;
    QString      strDependKey;
    QVariantList lstShowWhen;
    bool         bOddOnly = false;
};

}
