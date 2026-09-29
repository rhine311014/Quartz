#pragma once
// 20260915 ZJH M3-T5（报警 O-08 的界面侧底座）：报警中心——一份进程内的报警台账 + 几条报警源规则。
// 谁往里报：相机链路断开、看门狗静默（来自 AlarmBridge，主线程）、SPC 违规（SpcStore）、连续 NG N 件与
// 最近 M 件良率低于阈值（本类按记录流自己算）。谁来看：AlarmPanel（表 + 确认）与运行画面底栏的一句提示。
// **同源同文的未确认报警不重复入账**——相机断了会每秒来一条"断开"，台账里只该有一条，直到有人确认。
// 台账是环形的（缺省 500 条），最旧的先丢；计划里的 SQLite 报警历史表**本轮没做**（RecordStore 还没落地，先内存）。
// 只在主线程用（来源信号都已由各自的桥投到主线程），不加锁；QCoreApplication 下可测（TestAlarmCenter.cpp）
#include "RecordView.h"

#include <QHash>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QVector>

namespace quartz::ui {

enum class AlarmLevel { Warn, Error };

struct AlarmRecord {
    quint64    nId = 0;         // 从 1 起，进程内唯一
    qint64     nTsMs = 0;       // 发生时刻（epoch ms）
    AlarmLevel level = AlarmLevel::Warn;
    QString    strSource;       // 来源（"相机 Sim1" / "工位 工位1" / "SPC 工位1/找圆/直径" / "看门狗 xxx"）
    QString    strText;         // 一句人话
    bool       bAcked = false;
    qint64     nAckTsMs = 0;
    // 20260915 ZJH 真机 12 工位复现的报警洪水：SPC 每件都报、文案里带件号，谁都不与谁"同文"，台账每秒进几十条，
    // 面板每条都整表重摆，主线程 25 s 后就再也回不来。去重命中的那条改成**计次 + 记最近件号**，文案里不再带件号
    int        nRepeat = 1;     // 同源同文未确认期间又来了几次（含第一次）
    quint64    nPartNo = 0;     // 最近一次的件号（0 = 无）
};

// 20260915 ZJH 两条按记录流算的规则。nNgStreak：连续 NG 达到这么多件报一次；nYieldWindow/dYieldMin：最近 M 件的
// 良率低于阈值报一次（回升到阈值之上后再跌破才会再报，不会每件都报）
struct AlarmRules {
    int    nNgStreak   = 3;
    int    nYieldWindow = 50;
    double dYieldMin   = 0.90;
};

class AlarmCenter : public QObject {
    Q_OBJECT
public:
    explicit AlarmCenter(int nCapacity = 500, QObject* pParent = nullptr);

    void       setRules(const AlarmRules& rules) { m_rules = rules; }
    AlarmRules rules() const { return m_rules; }

    // 20260915 ZJH 入账。同源同文且尚未确认的已有一条时不新增，返回那条的 id（去重）；否则新增并发 raised
    // 20260915 ZJH 去重命中时那条 nRepeat++、nPartNo 换成最新，并发 changed（面板合并重摆，不怕频）
    quint64 raise(AlarmLevel level, const QString& strSource, const QString& strText, quint64 nPartNo = 0);
    bool    ack(quint64 nId);      // 确认一条；不存在或已确认返回 false
    int     ackAll();              // 返回本次确认了几条
    void    clear();               // 清空台账与规则的滑窗状态（换方案/停机）
    int     activeCount() const;   // 未确认条数
    QVector<AlarmRecord> records() const;   // 最新在前
    const AlarmRecord*   find(quint64 nId) const;

public slots:
    // 20260915 ZJH 记录流（接桥的 recordReady，与 SpcStore 同一条：节流器会漏件，连续 NG 计数漏一件就错）
    void onRecord(const quartz::ui::RecordView& view);
    // 20260915 ZJH AlarmBridge::cameraLinkChanged 同签名
    void onCameraLink(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail);
    // 20260915 ZJH AlarmBridge::watchdogAlarm 同签名；nState 非 0 = 静默
    void onWatchdog(const QString& strWorker, int nState, qint64 nSilentMs);
    // 20260915 ZJH SPC 违规。不直接收 SpcKey（那是 09界面/统计 的类型，适配层不该反向依赖），组合根拆成三段字符串
    // 20260928 ZJH ⑤b P7（R13）：nCavity ≥ 0 = 分穴的序列（0 起），来源末尾加「/3 号穴」——报警按来源 + 文字去重，各穴各记一条
    void onSpcViolation(const QString& strStation, const QString& strNode, const QString& strItem, int nRule, quint64 nPartNo, int nCavity = -1);

signals:
    void raised(const quartz::ui::AlarmRecord& rec);   // 新增了一条（去重命中的不发）
    void changed();                                    // 任何新增/确认/清空之后（面板据此整表重摆）

private:
    QVector<AlarmRecord>            m_vecRecords;     // 最旧在前
    quint64                         m_nNextId = 1;
    int                             m_nCapacity;
    AlarmRules                      m_rules;
    QHash<QString, int>             m_mapNgStreak;    // 工位 → 当前连续 NG 件数
    QHash<QString, QVector<bool>>   m_mapRecent;      // 工位 → 最近 M 件的 OK/NG（滑窗）
    QHash<QString, bool>            m_mapYieldLow;    // 工位 → 是否已处于"良率低"态（回升后清）
};

}

Q_DECLARE_METATYPE(quartz::ui::AlarmRecord)
