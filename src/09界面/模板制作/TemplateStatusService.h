#pragma once
// ============================================================================
// 20261015 ZJH Q12c-T3 模板状态服务（裁定 Q12c-R2；设计 docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md §2；见 TestTemplateStatusService.cpp）。
// 模板状态面板与装配看板「当前品种的模板」原来每 5 s 在界面线程上整份读全方案的版本清单（64 条 × 200 版一次约 120 ms，网络盘卡住就是整窗冻住）。
// 改成：界面线程只拍快照（templateStatusSnapshot，不碰盘），读盘挪到本服务的后台线程（templateStatusRead + 清单缓存），结果投回界面线程发 rowsReady；
// 两块面板共用这一份结果。
//
// 请求的合并：同一拍（同一次事件处理）里的请求并成一次，到下一拍才拍快照发读——训练生效时「参数写了」与「训练结束」两次通知之间先登记版本，
// 快照拍在登记之后（评审 A-M2）；同一时刻至多一次在读，在读时再来的请求只记「欠一次」，读完立刻补读一次。
// 网络盘卡住时轮询不会越叠越多，也不会饿死：普通请求不作废在读的那次，读完照样交（比盘上晚一拍，裁定 R2 的代价）。
// 作废（invalidate）：方案 / 品种换了，在读的那次（旧方案的快照）交回来也丢掉，并补读——只有这时才丢在途结果。
// 读得慢：一次读超过 kSlowReadMs 还没回来发 readSlow，面板据此写「版本库读了多久还没回来」（评审 A-M9：改前是整窗冻住、很显眼，改后不能静默变旧）。
// 只在界面线程用（方案只归界面线程，ADR 0013 第 4 条）。
// ============================================================================
#include "BackgroundIo.h"     // 后台读盘线程
#include "TemplateStatus.h"   // TemplateStatusSnapshot / TemplateStatusRow / TemplateManifestCache

#include <QElapsedTimer>
#include <QObject>
#include <QVector>

#include <functional>
#include <memory>

class QTimer;  // 20261031 ZJH 前置声明：下一拍与读得慢提醒用的定时器

namespace quartz::ui {

// 20261031 ZJH 模板状态服务：界面线程拍快照，后台线程读版本库，结果投回界面线程供两块面板共用
class TemplateStatusService : public QObject {
    Q_OBJECT
public:
    using SnapshotFn = std::function<TemplateStatusSnapshot()>;   // 20261015 ZJH 界面线程上拍快照（组合根给：templateStatusSnapshot(方案, 注册表, recipes, -1)）
    static constexpr int kSlowReadMs = 15000;                     // 20261015 ZJH 一次读超过这么久还没回来算「读得慢」（毫秒）
    explicit TemplateStatusService(SnapshotFn fnSnapshot, QObject* pParent = nullptr);  // 20261031 ZJH 构造：fnSnapshot 是界面线程上拍快照的函数
    ~TemplateStatusService() override;   // 20261015 ZJH 限时停读盘线程（BackgroundIo::kStopWaitMs；网络盘卡住不无限等）

    void setSnapshotFn(SnapshotFn fn);   // 20261015 ZJH 换快照来源（等于换了方案：作废在读的那次）
    void request();                      // 20261015 ZJH 要一份新的（同一拍的并成一次，下一拍才发；在读就只记欠一次）
    void invalidate();                   // 20261015 ZJH 方案 / 品种换了：在读那次的结果到了也丢，并补读
    bool hasRows() const { return m_bHasRows; }                     // 20261015 ZJH 交过结果没有（没有 = 面板写「读取中」）
    QVector<TemplateStatusRow> rows() const { return m_vecRows; }   // 20261015 ZJH 最近一次结果（隐式共享，拷贝便宜）
    bool reading() const { return m_bInFlight; }                    // 20261015 ZJH 有一次在读
    qint64 readingForMs() const { return m_bInFlight ? m_tRead.elapsed() : 0; }   // 20261015 ZJH 在读的那次读了多久（没在读 = 0）
    // 20261015 ZJH 在读的那次已经算「读得慢」——由提醒定时器到点时置位（不按 elapsed 现算：粗定时器可能早到几毫秒，到点那一刻现算会是假）
    bool isReadSlow() const { return m_bInFlight && m_bSlow; }

    // ---- 20261015 ZJH 用例用 ----
    void setReadDelayForTest(int nMs) { m_nTestDelayMs = nMs; }        // 后台每次读之前先睡这么久（造慢盘；按片睡，停的时候不拖）
    void setReadThrowForTest(bool bThrow) { m_bTestThrow = bThrow; }   // 后台读直接抛异常（核「读失败不卡死」）
    void setSlowReadMsForTest(int nMs) { m_nSlowReadMs = nMs; }        // 「读得慢」的门限（缺省 kSlowReadMs）
    int completedReads() const { return m_nCompleted; }                // 交出去的结果数
    int droppedReads() const { return m_nDropped; }                    // 被作废丢掉 / 读失败的结果数
    int dispatchedReads() const { return static_cast<int>(m_nGen); }   // 发出去的读次数
    bool idle() const;   // 20261015 ZJH 没有等发的、没有在读、没欠、没有没跑的收尾

signals:
    void rowsReady();   // 20261015 ZJH 新的一份到了（界面线程；rows() 取）
    void readSlow();    // 20261015 ZJH 在读的那次超过「读得慢」门限还没回来（面板写明；新的一份到了再收起）

private:
    void kick();       // 20261015 ZJH 下一拍到了：把这一拍攒下的请求发出去（在读就记欠一次）
    void dispatch();   // 20261015 ZJH 拍快照、发一次读
    void onRead(quint64 nGen, bool bOk, const QVector<TemplateStatusRow>& vecRows);   // 20261015 ZJH 界面线程收结果

    SnapshotFn m_fnSnapshot;                        // 20261015 ZJH 快照来源
    QVector<TemplateStatusRow> m_vecRows;           // 20261015 ZJH 最近一次结果
    bool m_bHasRows = false;                        // 20261015 ZJH 交过结果
    bool m_bWanted = false;                         // 20261015 ZJH 这一拍有人要（下一拍发）
    bool m_bInFlight = false;                       // 20261015 ZJH 有一次在读
    bool m_bOwe = false;                            // 20261015 ZJH 欠一次（在读时又来了请求）
    bool m_bSlow = false;                           // 20261015 ZJH 在读的那次已过「读得慢」门限（提醒定时器到点置位，读回来 / 再发时清）
    quint64 m_nGen = 0;                             // 20261015 ZJH 发出去的读的代号（逐次加一）
    quint64 m_nValidFrom = 1;                       // 20261015 ZJH 代号小于它的结果作废（invalidate 把它推到下一个代号）
    QElapsedTimer m_tRead;                          // 20261015 ZJH 在读的那次从什么时候开始
    int m_nSlowReadMs = kSlowReadMs;                // 20261015 ZJH 「读得慢」的门限
    int m_nTestDelayMs = 0;                         // 20261015 ZJH 用例：后台读前先睡
    bool m_bTestThrow = false;                      // 20261015 ZJH 用例：后台读直接抛异常
    int m_nCompleted = 0;                           // 20261015 ZJH 用例读：交出去的结果数
    int m_nDropped = 0;                             // 20261015 ZJH 用例读：丢掉的结果数
    QTimer* m_pKick = nullptr;                      // 20261015 ZJH 下一拍（0 ms 单发；同一拍的请求并成一次）
    QTimer* m_pSlow = nullptr;                      // 20261015 ZJH 读得慢的提醒（单发，读一发出去就起、回来就停）
    std::shared_ptr<TemplateManifestCache> m_pCache;   // 20261015 ZJH 清单缓存（只在读盘线程上用；shared_ptr：线程放手后照样有得用）
    BackgroundIo m_io;                              // 20261015 ZJH 读盘线程（最后声明 = 最先析构；析构里也先显式停）
};

}   // namespace quartz::ui
