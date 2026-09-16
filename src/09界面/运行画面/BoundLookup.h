#pragma once
// 20260915 ZJH M8-T3 第三刀（缺口存档 U-01「控件库」）的纯逻辑层：数值 / 指示灯控件从一条记录里取自己绑的那一项，
// 按钮控件的动作键与中文名。不含 QWidget，用例直接钉：按来源找、找不到按显示名兜底、NaN 显示破折号、动作键存取往返
#include "CheckItem.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260915 ZJH 先按 strSource（「找圆.diameter」）精确找，找不到再按显示名（「直径」）找——布局文件里存的是来源键，
// 但现场也可能手填一个显示名；两个都没有返回 nullptr（控件显示「—」）
const abi::CheckItem* findCheckItem(const QVector<abi::CheckItem>& vec, const QString& strSource);

// 20260915 ZJH 「402.1 mm」；NaN → 「—」（量不到）；无单位不带空格
QString formatBoundValue(const abi::CheckItem& ci);

// 20260915 ZJH 按钮控件能绑的动作。故意只有三个：都是操作员本来就在顶栏点的事，只是现场想把它放大摆到画面里
enum class BoundAction { ToggleRun, NextFrame, AckAlarms };

QString actionKey(BoundAction a);                             // 存进布局的键："toggleRun" / "nextFrame" / "ackAlarms"
bool    actionFromKey(const QString& strKey, BoundAction* pOut);   // 认不出返回假
QString actionTitle(BoundAction a);                           // 按钮缺省文字：「启动 / 停止」「下一帧」「确认全部报警」
QVector<BoundAction> allActions();

}
