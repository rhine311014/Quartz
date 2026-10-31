#include "TowerLight.h"
#include "Logger.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

// 20261031 ZJH 解析方案 io.tower 段：没配返回真且设备名为空，配错了拒绝并说明
bool TowerLightConfig::fromJson(const QJsonObject& o, TowerLightConfig* pOut, QString* pErr) {
    if (!pOut) return false;  // 20261031 ZJH 没给输出位置
    TowerLightConfig cfg;   // 先在局部装好，全部通过才搬出去
    if (o.isEmpty()) { *pOut = cfg; return true; }   // 没配塔灯
    cfg.strDevice = o.value(QStringLiteral("device")).toString();  // 20261031 ZJH 塔灯接在哪台 IO 设备上
    cfg.nGreen = o.value(QStringLiteral("green")).toInt(-1);       // 20261031 ZJH 绿灯输出线号，缺省 -1 = 不接
    cfg.nYellow = o.value(QStringLiteral("yellow")).toInt(-1);     // 20261031 ZJH 黄灯输出线号，缺省 -1 = 不接
    cfg.nRed = o.value(QStringLiteral("red")).toInt(-1);           // 20261031 ZJH 红灯输出线号，缺省 -1 = 不接
    cfg.nBuzzer = o.value(QStringLiteral("buzzer")).toInt(-1);     // 20261031 ZJH 蜂鸣器输出线号，缺省 -1 = 不接
    // 20261031 ZJH 配了塔灯却没指明设备：拒绝
    if (cfg.strDevice.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("TowerLight", "塔灯要指明 IO 设备（io.tower.device）"); return false; }
    for (int n : {cfg.nGreen, cfg.nYellow, cfg.nRed, cfg.nBuzzer}) {  // 20261031 ZJH 逐路核线号
        // 20261031 ZJH 小于 -1 的线号不认
        if (n < -1) { if (pErr) *pErr = QCoreApplication::translate("TowerLight", "塔灯线号只认 -1（不接）或 ≥ 0（当前 %1）").arg(n); return false; }
    }
    if (cfg.nGreen < 0 && cfg.nYellow < 0 && cfg.nRed < 0 && cfg.nBuzzer < 0) {  // 20261031 ZJH 四路一路都没接
        // 20261031 ZJH 说明四路全是 -1
        if (pErr) *pErr = QCoreApplication::translate("TowerLight", "塔灯一路都没接（green / yellow / red / buzzer 全是 -1）");
        return false;  // 20261031 ZJH 拒绝
    }
    *pOut = cfg;       // 20261031 ZJH 全部通过才整体搬出去
    return true;       // 20261031 ZJH 解析成功
}

// 20261031 ZJH 构造：记下 IO 设备与线号，并立刻点成停机
TowerLight::TowerLight(IoDevice* pDevice, const TowerLightConfig& cfg) : m_pDevice(pDevice), m_cfg(cfg) {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 写输出要在锁内
    applyLocked();   // 一上来就点成「停机」：不留上一个方案残留的灯态
}

// 20261031 ZJH 产线起 / 停：切运行或停机灯
void TowerLight::setRunning(bool bRunning) {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 与报警、读状态互斥
    m_bRunning = bRunning;        // 20261031 ZJH 记下运行状态
    applyLocked();                // 20261031 ZJH 按新状态重写四路输出
}

// 20261031 ZJH 一个报警来源出现或撤销：任一来源在就报警
void TowerLight::setAlarm(const QString& strSource, bool bOn) {
    QMutexLocker lock(&m_mutex);                    // 20261031 ZJH 与运行状态、读状态互斥
    const qsizetype nBefore = m_setAlarms.size();   // 20260930 ZJH 合 main：与 QSet::size 同型
    if (bOn) m_setAlarms.insert(strSource);         // 20261031 ZJH 出现：加进来源集合
    else m_setAlarms.remove(strSource);                 // 20261031 ZJH 撤销：移出来源集合
    if (m_setAlarms.size() != nBefore) applyLocked();   // 来源集合没变就不重写（重复报同一件事不闪灯）
}

// 20261031 ZJH 当前状态：报警、运行或停机
TowerLight::State TowerLight::state() const {
    QMutexLocker lock(&m_mutex);                       // 20261031 ZJH 持锁读
    if (!m_setAlarms.isEmpty()) return State::Alarm;   // 报警压过运行 / 停机
    return m_bRunning ? State::Running : State::Idle;  // 20261031 ZJH 没有报警：按运行与否
}

// 20261031 ZJH 最近一次写输出失败的原因
QString TowerLight::lastError() const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 持锁读
    return m_strLastError;        // 20261031 ZJH 空 = 没失败过
}

// 20261031 ZJH 按当前状态写四路输出（锁内调）：报警亮红灯并响蜂鸣器，否则运行亮绿灯、停机亮黄灯
void TowerLight::applyLocked() {
    if (!m_pDevice) return;                       // 20261031 ZJH 没有设备：不写
    const bool bAlarm = !m_setAlarms.isEmpty();   // 20261031 ZJH 有任一报警来源即报警
    const bool bGreen = !bAlarm && m_bRunning;    // 运行
    const bool bYellow = !bAlarm && !m_bRunning;  // 停机
    // 20261031 ZJH 四路输出：线号与该亮不亮（红灯与蜂鸣器都跟着报警）
    const struct { int nLine; bool bOn; } outs[] = {{m_cfg.nGreen, bGreen}, {m_cfg.nYellow, bYellow}, {m_cfg.nRed, bAlarm}, {m_cfg.nBuzzer, bAlarm}};
    for (const auto& o : outs) {     // 20261031 ZJH 逐路写
        if (o.nLine < 0) continue;   // 这一路没接
        QString strErr;              // 20261031 ZJH 写失败的原因
        if (!m_pDevice->writeOutput(o.nLine, o.bOn, &strErr)) {  // 20261031 ZJH 这一路写不进
            m_strLastError = strErr;   // 塔灯写不出不该拖垮产线：记下来、告警，照常跑
            // 20261031 ZJH 记警告：哪一路、原因
            QZ_LOGW("TowerLight", QStringLiteral("塔灯输出 %1 写不进：%2").arg(o.nLine).arg(strErr));
        }
    }
}

}
