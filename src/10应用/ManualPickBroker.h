#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5b：手动选点端口（align::IManualPickPort）的组合根实现——引擎线程 ↔ 运行画面就地点选。
//
// 规格：04 §4.6「重试与手动兜底」、08 UI-36、10 章 S-HSK-12 / QU-10 / X-66、08 §9 Q7；差异登记表 P2-5b 节。
// BV 的手动选点是工作线程 SendMessage 同步弹模态对话框；Quartz 按用户的界面规矩（09-30「主界面就地做、不弹窗」）改成：运行画面在该位置的那一格图上
// 就地点选（顶部提示条 + 倒计时 + 确认 / 放弃），引擎这边仍按端口约定「发起 → 每 20 ms 查一次 → 超时 / 停止就撤销」。
//
// 为什么要一层「每个 BV 工位一个端口」（portFor）：每个引擎各自从 1 开始数请求号，几个工位同时要人点时请求号会撞；本类给界面的是自己的全进程唯一号，
// 端口按（工位, 引擎请求号）对号。
// 坐标（R-119 ④）：画面那一格显示的是相机原图，而引擎要的是定位节点坐标系（取图变换之后）的点——界面交回原图上的点与那一帧的图幅，
// 本类在主线程按节点参数换算（setPointMapper，组合根给 bvPickToNodePoint：bv::transferPoint）再交给引擎。
// 线程：beginPick / pollPick / cancelPick 在对位引擎线程上调（只碰一把短锁，投递到主线程不等）；setUiSink / answer / setAvailable 在主线程。
// 生命期：本对象必须比全部引擎活得久（main.cpp 里声明在 AlignAssembler 之前）；投递出去还没执行的事件随本对象析构作废（Qt 按接收者清队列）。
// ============================================================================
#include "AlignHooks.h"        // ui::AlignManualPickPrompt / AlignManualPickAnswer：界面层的两份 POD
#include "IManualPickPort.h"   // align::IManualPickPort：引擎要的端口

#include <QHash>       // 请求表、端口表
#include <QObject>     // 投递到主线程的上下文对象
#include <QPointF>     // 点
#include <QString>     // 工位名、节点名
#include <atomic>      // 界面在不在
#include <functional>  // 界面回调、坐标换算
#include <memory>      // 端口对象
#include <mutex>       // 请求表的锁

namespace quartz::app {

// 20261031 ZJH 手动选点中转：引擎线程登记请求，主线程交给界面，界面的回答再交回引擎
class ManualPickBroker {
public:
    ManualPickBroker();  // 20261031 ZJH 构造：投递上下文对象建在当前（主）线程
    ~ManualPickBroker();  // 20261031 ZJH 析构：端口与还没执行的投递随之作废
    ManualPickBroker(const ManualPickBroker&) = delete;              // 20261007 ZJH 不可拷贝：端口指针交给了引擎
    ManualPickBroker& operator=(const ManualPickBroker&) = delete;   // 20261007 ZJH 不可赋值

    // 20261007 ZJH 主线程：界面的两个入口——来一次请求（fnBegin）、引擎撤销了一次请求（fnWithdraw：超时 / 停止）。不给 = 界面不可用
    void setUiSink(std::function<void(const ui::AlignManualPickPrompt&)> fnBegin, std::function<void(quint64 nId)> fnWithdraw);
    // 20261007 ZJH 任意线程：界面此刻能不能接手动选点（主窗口在、没在关）。假时 beginPick 直接失败（引擎按「界面不可用」回失败）
    void setAvailable(bool bAvailable) { m_bAvailable.store(bAvailable); }
    // 20261007 ZJH 原图上的点 → 定位节点坐标系（参数：工位、节点、原图宽高、点）。不给 = 原样（不换算）
    using PointMapFn = std::function<QPointF(const QString& strStation, const QString& strNode, int nWidth, int nHeight, const QPointF& ptRaw)>;
    void setPointMapper(PointMapFn fn) { m_fnMap = std::move(fn); }  // 20261031 ZJH 组合根在主线程注入，不给就不换算
    // 20261007 ZJH 控制线程：BV 工位 strWorkstation 的端口（第一次要时建，之后同一个；本对象持有）。AlignAssembler::setManualPickPortProvider 用
    align::IManualPickPort* portFor(const QString& strWorkstation);
    // 20261007 ZJH 主线程：界面回答了一次请求（确认 / 放弃 / 倒计时到期）。不认识的号（已撤销、已回答）忽略。确认时按换算后的点交给引擎。
    // 20261007 ZJH P2-5b 评审 M1：确认的点不在定位失败那一帧上（回答的帧时刻 ≠ 请求的，请求带了时刻才核）→ 拒收、按没选成
    void answer(const ui::AlignManualPickAnswer& a);
    int pendingCount() const;   // 20261007 ZJH 还在等界面的请求数（用例与诊断）

private:
    class Port;                // 20261007 ZJH 一个 BV 工位的端口（IManualPickPort 的实现，转回本对象）
    friend class Port;         // 20261031 ZJH 端口要转调本类私有的 begin / poll / cancel

    // 20261007 ZJH 一次请求的记录
    struct Entry {
        QString strWorkstation;                                        // 20261007 ZJH BV 工位
        quint64 nEngineId = 0;                                         // 20261007 ZJH 引擎给的请求号
        QString strStation;                                            // 20261007 ZJH 位置工位（换算坐标用）
        QString strNode;                                               // 20261007 ZJH 定位节点（换算坐标用）
        qint64 nFrameTsUs = 0;                                         // 20261007 ZJH P2-5b 评审 M1：定位失败那一帧的采集时刻（回答要点在这一帧上；0 = 引擎没给，不核）
        align::ManualPickState eState = align::ManualPickState::Pending;   // 20261007 ZJH 状态
        align::ManualPickResult result;                                // 20261007 ZJH 点好时的结果（定位节点坐标系）
    };

    bool begin(const QString& strWs, const align::ManualPickRequest& req, QString* pErr);       // 20261007 ZJH 引擎线程：登记并投递
    align::ManualPickState poll(const QString& strWs, quint64 nEngineId, align::ManualPickResult* pOut);   // 20261007 ZJH 引擎线程：查
    void cancel(const QString& strWs, quint64 nEngineId);                                        // 20261007 ZJH 引擎线程：撤销并投递
    static QString key(const QString& strWs, quint64 nEngineId);                                 // 20261007 ZJH 端口侧的键

    QObject m_ctx;                                         // 20261007 ZJH 投递目标（建在主线程：invokeMethod 的闭包在主线程执行）
    std::atomic<bool> m_bAvailable{false};                 // 20261007 ZJH 界面在不在
    std::function<void(const ui::AlignManualPickPrompt&)> m_fnBegin;   // 20261007 ZJH 界面入口：来请求
    std::function<void(quint64)> m_fnWithdraw;             // 20261007 ZJH 界面入口：撤销
    PointMapFn m_fnMap;                                    // 20261007 ZJH 坐标换算
    mutable std::mutex m_mutex;                            // 20261007 ZJH 护下面三项
    QHash<quint64, Entry> m_mapEntries;                    // 20261007 ZJH 界面号 → 记录
    QHash<QString, quint64> m_mapByEngine;                 // 20261007 ZJH （工位#引擎号）→ 界面号
    quint64 m_nNextId = 0;                                 // 20261007 ZJH 界面号计数（全进程唯一）
    QHash<QString, std::shared_ptr<align::IManualPickPort>> m_mapPorts;   // 20261007 ZJH 工位 → 端口（只在控制线程建）
};

}  // namespace quartz::app
