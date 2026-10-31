#pragma once
// 20260915 ZJH M3-T5（报警 O-08 的界面侧底座）：报警中心——一份进程内的报警台账 + 几条报警源规则。
// 谁往里报：相机链路断开、看门狗静默（来自 AlarmBridge，主线程）、SPC 违规（SpcStore）、连续 NG N 件与
// 最近 M 件良率低于阈值（本类按记录流自己算）。谁来看：AlarmPanel（表 + 确认）与运行画面底栏的一句提示。
// **同源同文的未确认报警不重复入账**——相机断了会每秒来一条"断开"，台账里只该有一条，直到有人确认。
// 台账是环形的（缺省 500 条），最旧的先丢；计划里的 SQLite 报警历史表**本轮没做**（RecordStore 还没落地，先内存）。
// 20261021 ZJH HC13-P5：落盘改走按天的 JSON 行文件（AlarmJournal，经 setJournal 接）：新增 / 计次 / 确认都留痕，开机恢复未确认的；确认记审计。
// 只在主线程用（来源信号都已由各自的桥投到主线程），不加锁；QCoreApplication 下可测（TestAlarmCenter.cpp）
#include "RecordView.h"

#include <QHash>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QVector>
#include <functional>   // 20261021 ZJH HC13-P5：落盘出口

namespace quartz::ui {

enum class AlarmLevel { Warn, Error };  // 20261031 ZJH 报警级别：警告、错误

// 20261031 ZJH 台账里的一条报警
struct AlarmRecord {
    quint64    nId = 0;         // 从 1 起，进程内唯一
    qint64     nTsMs = 0;       // 发生时刻（epoch ms）
    AlarmLevel level = AlarmLevel::Warn;  // 20261031 ZJH 报警级别
    QString    strSource;       // 来源（"相机 Sim1" / "工位 工位1" / "SPC 工位1/找圆/直径" / "看门狗 xxx"）
    QString    strText;         // 一句人话
    bool       bAcked = false;  // 20261031 ZJH 是否已被确认
    qint64     nAckTsMs = 0;    // 20261031 ZJH 确认时刻（epoch ms），未确认为 0
    // 20260915 ZJH 真机 12 工位复现的报警洪水：SPC 每件都报、文案里带件号，谁都不与谁"同文"，台账每秒进几十条，
    // 面板每条都整表重摆，主线程 25 s 后就再也回不来。去重命中的那条改成**计次 + 记最近件号**，文案里不再带件号
    int        nRepeat = 1;     // 同源同文未确认期间又来了几次（含第一次）
    quint64    nPartNo = 0;     // 最近一次的件号（0 = 无）
    // 20261021 ZJH HC13-P5（设计 R5-5）：跨重启认同一条的身份号（「本进程起始时刻-进程内号」）。落盘的事件按它记，开机恢复的未确认报警沿用它——
    // 确认时按原身份号写确认事件，下次开机就不再恢复它。尾部追加
    QString    strUid;
};

// 20260915 ZJH 两条按记录流算的规则。nNgStreak：连续 NG 达到这么多件报一次；nYieldWindow/dYieldMin：最近 M 件的
// 良率低于阈值报一次（回升到阈值之上后再跌破才会再报，不会每件都报）
struct AlarmRules {
    int    nNgStreak   = 3;  // 20261031 ZJH 连续 NG 达到这么多件报一次
    int    nYieldWindow = 50;  // 20261031 ZJH 良率滑窗的件数（最近 M 件）
    double dYieldMin   = 0.90;  // 20261031 ZJH 良率下限，滑窗良率低于它报一次
};

// 20261031 ZJH 报警中心：进程内的报警台账加按记录流算的规则，只在主线程用
class AlarmCenter : public QObject {
    Q_OBJECT
public:
    explicit AlarmCenter(int nCapacity = 500, QObject* pParent = nullptr);  // 20261031 ZJH nCapacity 是台账最多留几条，满了丢最旧

    void       setRules(const AlarmRules& rules) { m_rules = rules; }       // 20261031 ZJH 换一套报警规则
    AlarmRules rules() const { return m_rules; }  // 20261031 ZJH 当前的报警规则

    // 20261021 ZJH HC13-P5（设计 R5-5）：落盘出口（组合根接 AlarmJournal::record）。strEvent = "raise"（新增）/ "repeat"（去重计次）/ "ack"（确认）；
    // 在调用 raise / ack 的线程上同步调（主线程），实现方不许阻塞。空 = 不落盘（用例）
    using JournalFn = std::function<void(const QString& strEvent, const AlarmRecord& rec)>;
    void setJournal(JournalFn fn) { m_fnJournal = std::move(fn); }  // 20261031 ZJH 接落盘出口，空函数表示不落盘
    // 20261021 ZJH HC13-P5：开机恢复上一次运行留下的未确认报警（AlarmJournal::loadUnacked 的结果）：按原样入账（身份号、时刻、计次不变，
    // 进程内号重新分配），不再写一遍日志出口；同源同文已经有一条未确认的就跳过。返回恢复了几条
    int restore(const QVector<AlarmRecord>& vecRecords);

    // 20260915 ZJH 入账。同源同文且尚未确认的已有一条时不新增，返回那条的 id（去重）；否则新增并发 raised
    // 20260915 ZJH 去重命中时那条 nRepeat++、nPartNo 换成最新，并发 changed（面板合并重摆，不怕频）
    quint64 raise(AlarmLevel level, const QString& strSource, const QString& strText, quint64 nPartNo = 0);
    bool    ack(quint64 nId);      // 确认一条；不存在或已确认返回 false
    int     ackAll();              // 返回本次确认了几条
    void    clear();               // 清空台账与规则的滑窗状态（换方案/停机）
    int     activeCount() const;   // 未确认条数
    QVector<AlarmRecord> records() const;   // 最新在前
    const AlarmRecord*   find(quint64 nId) const;  // 20261031 ZJH 按进程内号找一条，找不到返回空指针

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
    // 20261021 ZJH HC13-P3（设计 R3-3）：相机采集侧丢帧（池借不到 / 采集队列满：帧根本没建出来，工位看不见、出不了漏检记录）。
    // 组合根的统计定时器按增量喂（有增量才调）；错误级、同源同文去重计次
    void onCameraLoss(const QString& strCam, quint64 nNewLost);

signals:
    void raised(const quartz::ui::AlarmRecord& rec);   // 新增了一条（去重命中的不发）
    void changed();                                    // 任何新增/确认/清空之后（面板据此整表重摆）

private:
    QVector<AlarmRecord>            m_vecRecords;     // 最旧在前
    quint64                         m_nNextId = 1;    // 20261031 ZJH 下一条报警要用的进程内号，从 1 起
    int                             m_nCapacity;      // 20261031 ZJH 台账容量，满了丢最旧
    AlarmRules                      m_rules;          // 20261031 ZJH 当前的报警规则
    QHash<QString, int>             m_mapNgStreak;    // 工位 → 当前连续 NG 件数
    QHash<QString, QVector<bool>>   m_mapRecent;      // 工位 → 最近 M 件的 OK/NG（滑窗）
    QHash<QString, bool>            m_mapYieldLow;    // 工位 → 是否已处于"良率低"态（回升后清）
    JournalFn                       m_fnJournal;      // 20261021 ZJH HC13-P5：落盘出口（空 = 不落盘）
    QString                         m_strSession;     // 20261021 ZJH HC13-P5：本进程的身份号前缀（构造时刻，36 进制）
    void journal(const QString& strEvent, const AlarmRecord& rec) { if (m_fnJournal) m_fnJournal(strEvent, rec); }   // 20261021 ZJH 交给落盘出口
};

}

Q_DECLARE_METATYPE(quartz::ui::AlarmRecord)  // 20261031 ZJH 让 AlarmRecord 能装进 QVariant 与排队信号
