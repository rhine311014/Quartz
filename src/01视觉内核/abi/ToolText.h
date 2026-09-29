#pragma once
// 20260930 ZJH P6h（裁定 P6-d / P6-e）：插件显示串（参数名、分组、枚举文字、单位…）的译文查表，上下文 "Tools"
//（resources/i18n/tools_en.ts，界面装译文时一并装上）。插件与内核拼报错句时要引用参数名，用它取当前界面语言的那一份；
// 没装译文（测试、无头、宿主）或表里没有（用户起的名）就原样返回。界面的 ui::trTool 也走这里——只有一处实现
#include <QCoreApplication>
#include <QString>

namespace quartz::abi {

// 20260930 ZJH 参数: strSource - 插件给的中文原文（参数名 / 检查项名 / 单位…）
// 返回: 当前界面语言的译文；空串、没装译文、查不到都原样返回
inline QString toolText(const QString& strSource) {
    if (strSource.isEmpty()) return strSource;   // 空串不查表（translate 对空原文也会去查）
    return QCoreApplication::translate("Tools", strSource.toUtf8().constData());   // 查不到原样返回
}

}
