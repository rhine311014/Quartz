#pragma once
// 20260929 ZJH M9 C6b（设计 §1「C6 细化」，总体计划 M9-T4「报警塔灯经 IO 输出」）：三色塔灯 + 蜂鸣器，经一台 IO 设备的输出点亮。
// 状态只有三种：停机（黄）、运行（绿）、报警（红 + 蜂鸣）；报警压过另外两种。报警有多个来源（每台掉线的相机、组合根转来的报警中心），
// 任一来源在就报警，全部撤了才回到运行 / 停机。线程：运行状态在控制线程设，报警在监视线程与界面线程设——内部一把锁
#include "IoDevice.h"

#include <QJsonObject>
#include <QMutex>
#include <QSet>
#include <QString>

namespace quartz::vision {

// 20260929 ZJH 方案 io.tower 段：{device, green, yellow, red, buzzer}，线号 -1 = 这一路没接
struct TowerLightConfig {
    QString strDevice;  // 20261031 ZJH 塔灯接在哪台 IO 设备上（io.devices 的键），空 = 没配
    int     nGreen = -1;  // 20261031 ZJH 绿灯（运行）的输出线号
    int     nYellow = -1;  // 20261031 ZJH 黄灯（停机）的输出线号
    int     nRed = -1;     // 20261031 ZJH 红灯（报警）的输出线号
    int     nBuzzer = -1;  // 20261031 ZJH 蜂鸣器（报警）的输出线号
    // 段为空返回 true 且 strDevice 为空（= 没配塔灯）；配了设备却一路都没接、或线号小于 -1，拒绝并说明
    static bool fromJson(const QJsonObject& o, TowerLightConfig* pOut, QString* pErr);
};

// 20261031 ZJH 三色塔灯加蜂鸣器：按产线状态与报警来源点灯
class TowerLight {
public:
    enum class State { Idle, Running, Alarm };                    // 20261031 ZJH 停机、运行、报警

    TowerLight(IoDevice* pDevice, const TowerLightConfig& cfg);   // 设备归调用方所有，须比本对象活得久

    void  setRunning(bool bRunning);                          // 产线起 / 停
    void  setAlarm(const QString& strSource, bool bOn);       // 某个报警来源出现 / 撤销（同一来源重复设无害）
    State state() const;  // 20261031 ZJH 当前状态，报警优先
    QString lastError() const;                                // 最近一次写输出失败的原因（空 = 没失败过）

private:
    void applyLocked();                                       // 按当前状态写四路输出（锁内调）

    IoDevice*        m_pDevice = nullptr;                     // 20261031 ZJH 塔灯接的 IO 设备，不归本对象
    TowerLightConfig m_cfg;  // 20261031 ZJH 塔灯配置：设备名与四路线号，写输出只用到线号
    mutable QMutex   m_mutex;  // 20261031 ZJH 护运行状态、报警来源与错误文本（const 方法也要加锁）
    bool             m_bRunning = false;                      // 20261031 ZJH 产线是否在运行
    QSet<QString>    m_setAlarms;                             // 当前还在的报警来源
    QString          m_strLastError;  // 20261031 ZJH 最近一次写输出失败的原因
};

}
