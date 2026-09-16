// 20260915 ZJH M8-T3 第三刀：见 BoundLookup.h 头注
#include "BoundLookup.h"

#include <cmath>

namespace quartz::ui {

const abi::CheckItem* findCheckItem(const QVector<abi::CheckItem>& vec, const QString& strSource) {
    if (strSource.isEmpty()) return nullptr;
    for (const abi::CheckItem& ci : vec) if (ci.strSource == strSource) return &ci;
    for (const abi::CheckItem& ci : vec) if (ci.strName == strSource) return &ci;   // 显示名兜底
    return nullptr;
}

QString formatBoundValue(const abi::CheckItem& ci) {
    if (std::isnan(ci.dValue)) return QStringLiteral("—");
    QString str = QString::number(ci.dValue, 'g', 6);
    if (!ci.strUnit.isEmpty()) str += QStringLiteral(" ") + ci.strUnit;
    return str;
}

QString actionKey(BoundAction a) {
    switch (a) {
    case BoundAction::ToggleRun: return QStringLiteral("toggleRun");
    case BoundAction::NextFrame: return QStringLiteral("nextFrame");
    case BoundAction::AckAlarms: return QStringLiteral("ackAlarms");
    }
    return QString();
}

bool actionFromKey(const QString& strKey, BoundAction* pOut) {
    for (BoundAction a : allActions()) {
        if (actionKey(a) == strKey) { if (pOut) *pOut = a; return true; }
    }
    return false;
}

QString actionTitle(BoundAction a) {
    switch (a) {
    case BoundAction::ToggleRun: return QStringLiteral("启动 / 停止");
    case BoundAction::NextFrame: return QStringLiteral("下一帧");
    case BoundAction::AckAlarms: return QStringLiteral("确认全部报警");
    }
    return QString();
}

QVector<BoundAction> allActions() {
    return {BoundAction::ToggleRun, BoundAction::NextFrame, BoundAction::AckAlarms};
}

}
