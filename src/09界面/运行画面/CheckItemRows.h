#pragma once
#include "CheckItem.h"
#include <QString>
#include <QVector>

namespace quartz::ui {

enum class CheckRowState { Ok, Ng, Missing };

// 20260906 ZJH 检查项表的一行（U1 设计 §5）：五列文本 + 行状态，纯数据，表格控件只负责上色
struct CheckItemRow {
    QString strIndex, strName, strValue, strRange, strVerdict;
    CheckRowState state = CheckRowState::Ok;
};

// nodeFilter 空 = 全部；序号从 1 起；值 NaN → strValue "—" 且 Missing；±1e9 视为不限：范围显示「≥min」「≤max」「—」
QVector<CheckItemRow> checkItemRows(const QVector<quartz::abi::CheckItem>& vecItems, const QString& strNodeFilter);
QString formatRange(double dMin, double dMax, const QString& strUnit);   // 20260906 ZJH 单独暴露便于测试与复用

}
