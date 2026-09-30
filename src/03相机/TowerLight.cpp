#include "TowerLight.h"
#include "Logger.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

bool TowerLightConfig::fromJson(const QJsonObject& o, TowerLightConfig* pOut, QString* pErr) {
    if (!pOut) return false;
    TowerLightConfig cfg;   // 先在局部装好，全部通过才搬出去
    if (o.isEmpty()) { *pOut = cfg; return true; }   // 没配塔灯
    cfg.strDevice = o.value(QStringLiteral("device")).toString();
    cfg.nGreen = o.value(QStringLiteral("green")).toInt(-1);
    cfg.nYellow = o.value(QStringLiteral("yellow")).toInt(-1);
    cfg.nRed = o.value(QStringLiteral("red")).toInt(-1);
    cfg.nBuzzer = o.value(QStringLiteral("buzzer")).toInt(-1);
    if (cfg.strDevice.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("TowerLight", "塔灯要指明 IO 设备（io.tower.device）"); return false; }
    for (int n : {cfg.nGreen, cfg.nYellow, cfg.nRed, cfg.nBuzzer}) {
        if (n < -1) { if (pErr) *pErr = QCoreApplication::translate("TowerLight", "塔灯线号只认 -1（不接）或 ≥ 0（当前 %1）").arg(n); return false; }
    }
    if (cfg.nGreen < 0 && cfg.nYellow < 0 && cfg.nRed < 0 && cfg.nBuzzer < 0) {
        if (pErr) *pErr = QCoreApplication::translate("TowerLight", "塔灯一路都没接（green / yellow / red / buzzer 全是 -1）");
        return false;
    }
    *pOut = cfg;
    return true;
}

TowerLight::TowerLight(IoDevice* pDevice, const TowerLightConfig& cfg) : m_pDevice(pDevice), m_cfg(cfg) {
    QMutexLocker lock(&m_mutex);
    applyLocked();   // 一上来就点成「停机」：不留上一个方案残留的灯态
}

void TowerLight::setRunning(bool bRunning) {
    QMutexLocker lock(&m_mutex);
    m_bRunning = bRunning;
    applyLocked();
}

void TowerLight::setAlarm(const QString& strSource, bool bOn) {
    QMutexLocker lock(&m_mutex);
    const qsizetype nBefore = m_setAlarms.size();   // 20260930 ZJH 合 main：与 QSet::size 同型
    if (bOn) m_setAlarms.insert(strSource);
    else m_setAlarms.remove(strSource);
    if (m_setAlarms.size() != nBefore) applyLocked();   // 来源集合没变就不重写（重复报同一件事不闪灯）
}

TowerLight::State TowerLight::state() const {
    QMutexLocker lock(&m_mutex);
    if (!m_setAlarms.isEmpty()) return State::Alarm;   // 报警压过运行 / 停机
    return m_bRunning ? State::Running : State::Idle;
}

QString TowerLight::lastError() const {
    QMutexLocker lock(&m_mutex);
    return m_strLastError;
}

void TowerLight::applyLocked() {
    if (!m_pDevice) return;
    const bool bAlarm = !m_setAlarms.isEmpty();
    const bool bGreen = !bAlarm && m_bRunning;    // 运行
    const bool bYellow = !bAlarm && !m_bRunning;  // 停机
    const struct { int nLine; bool bOn; } outs[] = {{m_cfg.nGreen, bGreen}, {m_cfg.nYellow, bYellow}, {m_cfg.nRed, bAlarm}, {m_cfg.nBuzzer, bAlarm}};
    for (const auto& o : outs) {
        if (o.nLine < 0) continue;   // 这一路没接
        QString strErr;
        if (!m_pDevice->writeOutput(o.nLine, o.bOn, &strErr)) {
            m_strLastError = strErr;   // 塔灯写不出不该拖垮产线：记下来、告警，照常跑
            QZ_LOGW("TowerLight", QStringLiteral("塔灯输出 %1 写不进：%2").arg(o.nLine).arg(strErr));
        }
    }
}

}
