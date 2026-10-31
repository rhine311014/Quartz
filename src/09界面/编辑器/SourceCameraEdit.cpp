// 20261026 ZJH P2-c3 图像源页就地改相机（见头文件）
#include "SourceCameraEdit.h"

#include "Solution.h"      // 20261026 ZJH 方案（setCameraFeature / restoreCameraFeature）
#include "UndoSession.h"   // 20261026 ZJH 撤销栈（recordAction）

#include <QCoreApplication>   // 20261026 ZJH 文案翻译
#include <QJsonObject>        // 20261026 ZJH 方案的 cameras 段
#include <QJsonValue>         // 20261026 ZJH 方案里的原值（数 / 文本原样放回）
#include <algorithm>          // 20261026 ZJH std::max（相对误差的分母）
#include <cmath>              // 20261026 ZJH std::abs（数值比较）

namespace quartz::ui {

namespace {

// 20261026 ZJH 方案里这台相机这个键的原值（JSON：可能是数也可能是文本，撤销按原样放回）
QJsonValue planValue(const vision::Solution& sol, const QString& strCamera, const QString& strKey) {
    return sol.cameras.value(strCamera).toObject().value(QStringLiteral("features")).toObject().value(strKey);   // 20261026 ZJH 没写 = Undefined
}

// 20261026 ZJH 撤 / 重做：值下发给相机、方案里放回原样。相机不收（掉线、此刻范围变了）方案照样放回、交回告警——同设备窗口：
// 撤销以方案为准，当成没做成会让这一步一直撤不动、挡住更早的撤销
bool putFeature(vision::Solution& sol, const SourceCameraHooks& hooks, const QString& strCamera, const QString& strKey, const QString& strCamValue,
                const QJsonValue& jvPlan, QString* pWhy) {
    QString strErr;   // 20261026 ZJH 相机没收的原因
    const bool bCamOk = hooks.fnApplyLive && hooks.fnApplyLive(strCamera, strKey, strCamValue, &strErr);   // 20261026 ZJH 先下发
    QString strPlanErr;   // 20261026 ZJH 方案放不回的原因
    if (!sol.restoreCameraFeature(strCamera, strKey, jvPlan, &strPlanErr)) {   // 20261026 ZJH 方案里没这台相机：真没做成
        if (pWhy) *pWhy = strPlanErr;   // 20261026 ZJH 原因
        return false;                   // 20261026 ZJH 栈拨回原位
    }
    if (!bCamOk && pWhy) {   // 20261026 ZJH 做成了、有告警
        // 20261031 ZJH 相机没收：方案照样放回，说清原因与何时生效
        *pWhy = QCoreApplication::translate("quartz::ui::SourceCameraEdit", "相机 %1 没收 %2（%3）——方案已放回，重装相机后按方案生效")
                    .arg(strCamera, strKey, strErr.isEmpty() ? QCoreApplication::translate("quartz::ui::SourceCameraEdit", "没接相机") : strErr);
    }
    if (hooks.fnAfterPut) hooks.fnAfterPut(strCamera);   // 20261026 ZJH 页面 / 设备窗口跟上
    return true;   // 20261026 ZJH 方案放回了
}

}   // namespace

// 20261031 ZJH 两个参数值是否相同：都能读成数就按数比，否则按文本比
bool sameFeatureValue(const QString& a, const QString& b) {
    bool bNumA = false;                    // 20261026 ZJH a 是不是数
    bool bNumB = false;                    // 20261026 ZJH b 是不是数
    const double dA = a.toDouble(&bNumA);  // 20261026 ZJH 按数读
    const double dB = b.toDouble(&bNumB);  // 20261031 ZJH 按数读
    if (bNumA && bNumB) return std::abs(dA - dB) <= 1e-9 * std::max(1.0, std::abs(dA));   // 20261026 ZJH 都是数：按数比（相对 1e-9）
    return a == b;   // 20261026 ZJH 否则按文本
}

// 20261031 ZJH 方案里这台相机这个键的值，转成文本，没写返回空串
QString solutionCameraFeature(const vision::Solution& sol, const QString& strCamera, const QString& strKey) {
    const QJsonValue jv = planValue(sol, strCamera, strKey);   // 20261026 ZJH 方案里的值
    if (jv.isString()) return jv.toString();                   // 20261026 ZJH 文本原样
    if (jv.isDouble()) return QString::number(jv.toDouble(), 'g', 15);   // 20261026 ZJH 数：按文本给（15 位有效数字，不丢精度）
    if (jv.isBool()) return jv.toBool() ? QStringLiteral("true") : QStringLiteral("false");   // 20261026 ZJH 布尔
    return QString();   // 20261026 ZJH 没写
}

// 20261031 ZJH 就地改一台相机的一个参数：先下发相机再写方案，真变了才记一步撤销
bool writeSourceCameraFeature(vision::Solution& sol, UndoSession* pSession, const SourceCameraHooks& hooks, const QString& strCamera,
                              const QString& strKey, const QString& strValue, const QString& strLabel, QString* pMsg) {
    if (!sol.cameras.contains(strCamera)) {   // 20261026 ZJH 缺省模拟相机（方案里没有这一台）：没地方写方案值
        // 20261031 ZJH 说清要先在设备窗口把它加进方案
        if (pMsg) *pMsg = QCoreApplication::translate("quartz::ui::SourceCameraEdit", "相机 %1 没写进方案（是缺省模拟相机）：先在顶栏「设备」里把它加入方案").arg(strCamera);
        return false;   // 20261026 ZJH 拒
    }
    if (!hooks.fnApplyLive) {   // 20261026 ZJH 没接相机（无头 / 用例没给钩子）
        // 20261031 ZJH 说清没接相机所以改不了
        if (pMsg) *pMsg = QCoreApplication::translate("quartz::ui::SourceCameraEdit", "没接相机：%1 改不了").arg(strLabel);
        return false;   // 20261026 ZJH 拒
    }
    // 20261026 ZJH 撤销要下发的旧值：相机此刻的值（同设备窗口评审 7：表上那份可能是旧的，下发前现读一次）；读不回来就用方案原值
    vision::FeatureInfo fi;   // 20261026 ZJH 相机此刻
    QString strInfoErr;       // 20261026 ZJH 读不回的原因（不用）
    // 20261031 ZJH 撤销要下发的旧值：先现读相机此刻的值
    QString strCamBefore = (hooks.fnFeatureInfo && hooks.fnFeatureInfo(strCamera, strKey, &fi, &strInfoErr)) ? fi.strValue : QString();
    if (strCamBefore.isEmpty()) strCamBefore = solutionCameraFeature(sol, strCamera, strKey);  // 20261031 ZJH 读不回就用方案原值
    const QJsonValue jvPlanBefore = planValue(sol, strCamera, strKey);   // 20261026 ZJH 方案里的原值
    QString strErr;   // 20261026 ZJH 写不进去的原因
    if (!hooks.fnApplyLive(strCamera, strKey, strValue, &strErr)) {   // 20261026 ZJH 相机先收；不收就不改方案
        // 20261031 ZJH 相机拒收：说原因，方案不动
        if (pMsg) *pMsg = QCoreApplication::translate("quartz::ui::SourceCameraEdit", "%1 没写进相机：%2").arg(strLabel, strErr);
        return false;   // 20261026 ZJH 没做成
    }
    if (!sol.setCameraFeature(strCamera, strKey, strValue, &strErr)) {   // 20261026 ZJH 写方案
        // 20261031 ZJH 方案写不进：说原因
        if (pMsg) *pMsg = QCoreApplication::translate("quartz::ui::SourceCameraEdit", "%1 没写进方案：%2").arg(strLabel, strErr);
        return false;   // 20261026 ZJH 没做成
    }
    const QJsonValue jvPlanAfter = planValue(sol, strCamera, strKey);   // 20261026 ZJH 写完回读（数 / 文本按方案里实际的样子放回）
    QString strShown = strValue;   // 20261026 ZJH 相机可能把值落到自己的步进上：回读一次，读不回就显示写进去的
    // 20261031 ZJH 回读相机实际落下的值，读不回就显示写进去的
    if (hooks.fnFeatureInfo && hooks.fnFeatureInfo(strCamera, strKey, &fi, &strInfoErr)) strShown = fi.strValue;
    // 20261026 ZJH 调机态、真变了才登记（相机此刻的值变了，或方案里的值变了；评审 I1：按数比，「8000.0000」与「8000」不算变）
    const bool bChanged = !sameFeatureValue(strCamBefore, strValue) || jvPlanBefore != jvPlanAfter;
    // 20261031 ZJH 有撤销栈且真变了才登记
    if (pSession && bChanged) {
        const QString strText = QCoreApplication::translate("quartz::ui::SourceCameraEdit", "改相机 %1 的%2").arg(strCamera, strLabel);   // 20261026 ZJH 步名（同设备窗口）
        vision::Solution* pSol = &sol;   // 20261026 ZJH 方案活得比栈久（组合根栈上）
        // 20261031 ZJH 登记一步：撤销与重做各自下发对应的值并放回方案
        pSession->recordAction(strText,
                               [pSol, hooks, strCamera, strKey, strCamBefore, jvPlanBefore](QString* pWhy) {   // 20261026 ZJH 撤销：旧值下发、方案放回
                                   // 20261031 ZJH 下发旧值，方案放回原样
                                   return putFeature(*pSol, hooks, strCamera, strKey, strCamBefore, jvPlanBefore, pWhy);
                               },
                               [pSol, hooks, strCamera, strKey, strValue, jvPlanAfter](QString* pWhy) {   // 20261026 ZJH 重做：新值下发、方案放回
                                   // 20261031 ZJH 下发新值，方案放回写后的样子
                                   return putFeature(*pSol, hooks, strCamera, strKey, strValue, jvPlanAfter, pWhy);
                               },
                               QStringLiteral("cam/%1/%2").arg(strCamera, strKey));   // 20261026 ZJH 与设备窗口同一个合并键：连拖 1 s 合一步
    }
    // 20261031 ZJH 告诉调用方生效的值
    if (pMsg) *pMsg = QCoreApplication::translate("quartz::ui::SourceCameraEdit", "%1 = %2 已生效").arg(strLabel, strShown);
    return true;   // 20261026 ZJH 做成了
}

}   // namespace quartz::ui
