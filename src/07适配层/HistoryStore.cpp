// 20260915 ZJH M3-T4：历史台账（见 HistoryStore.h 头注）
#include "HistoryStore.h"
#include "Thumbnail.h"

#include <HalconCpp.h>
#include <QDateTime>
#include <QElapsedTimer>
#include "Logger.h"   // 20260915 ZJH 入账耗时诊断

namespace quartz::ui {

namespace {
constexpr int kThumbSide = 160;  // 20261031 ZJH 列表缩略图的长边上限（像素）
constexpr int kPreviewSide = 640;  // 20261031 ZJH NG 回看大图的长边上限（像素）
}

// 20261031 ZJH 构造：容量至少 1 条，大图张数不小于 0，缩略图与时钟用缺省实现
HistoryStore::HistoryStore(int nCapacity, int nNgPreviews, QObject* pParent)
    : QObject(pParent), m_nCapacity(nCapacity < 1 ? 1 : nCapacity), m_nNgPreviews(nNgPreviews < 0 ? 0 : nNgPreviews),
      m_fnThumb([](const HalconCpp::HImage& ho, int nSide) { return thumbnailOf(ho, nSide); }),
      m_fnClock([] { return QDateTime::currentMSecsSinceEpoch(); }) {}

// 20261031 ZJH 入账一条：拷标量与显示包指针，按需做缩略图与回看大图，绝不留帧
void HistoryStore::onRecord(const quartz::ui::RecordView& view) {
    QElapsedTimer timer;  // 20261031 ZJH 入账耗时计时，超时记警告
    timer.start();        // 20261031 ZJH 开始计时
    HistoryEntry e;       // 20261031 ZJH 这一件的台账行
    e.strStation = view.strStation;  // 20261031 ZJH 工位名
    e.nRunSeq = view.nRunSeq;        // 20261031 ZJH 运行序号，与工位名一起认这一件
    e.nPartNo = view.pFrame ? view.pFrame->nPartNo : 0;  // 20261031 ZJH 件号取帧上的，没帧为 0
    e.nTsMs = m_fnClock ? m_fnClock() : QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 入账时刻，测试可注入时钟
    e.bOk = view.bOk;                // 20261031 ZJH 工位结果
    e.bAborted = view.bAborted;      // 20261031 ZJH 是否被停止
    e.nLatencyUs = view.nLatencyUs;  // 20261031 ZJH 取帧到出结果的时延
    e.pDisplay = view.pDisplay;      // 20261031 ZJH 显示包只拷指针
    // 20260915 ZJH 像素来源：优先显示出口的缩小图（小、便宜），没有就用原帧；两者都没有这一条就没有图
    const HalconCpp::HImage* pSrc = nullptr;
    if (view.pReduced && view.pReduced->hoImage.IsInitialized()) pSrc = &view.pReduced->hoImage;  // 20261031 ZJH 优先用显示出口的缩小图
    else if (view.pFrame && view.pFrame->hoImage.IsInitialized()) pSrc = &view.pFrame->hoImage;   // 20261031 ZJH 没有缩小图就用原帧
    const bool bNg = !e.bOk && !e.bAborted;  // 20261031 ZJH NG：不合格且不是被停止的
    if (pSrc && m_fnThumb) {                 // 20261031 ZJH 有像素且有缩图函数才做图
        if (bNg) {  // 20261031 ZJH NG 件
            // NG 一定做：缩略图 + 回看大图（要看的就是它）
            e.imgPreview = m_fnThumb(*pSrc, kPreviewSide);
            // 20261031 ZJH 缩略图从回看大图再缩一次，大图为空则缩略图也空
            e.imgThumb = e.imgPreview.isNull() ? QImage() : e.imgPreview.scaled(kThumbSide, kThumbSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        } else {  // 20261031 ZJH OK 件
            // OK 按工位节流：线速高时不做每件，主线程不能被缩略图拖住
            qint64& nLast = m_mapLastOkThumbMs[e.strStation];
            if (nLast == 0 || e.nTsMs - nLast >= m_nOkThumbIntervalMs) {  // 20261031 ZJH 这个工位第一张，或离上一张够久才做
                e.imgThumb = m_fnThumb(*pSrc, kThumbSide);                // 20261031 ZJH 做一张缩略图
                nLast = e.nTsMs;  // 20261031 ZJH 记下这一张的时刻
            }
        }
    }
    m_vecEntries.push_back(e);  // 20261031 ZJH 入账（最旧在前）
    while (m_vecEntries.size() > m_nCapacity) m_vecEntries.removeFirst();  // 20261031 ZJH 超容量从最旧的丢
    // 20260915 ZJH 回看大图只留最近 nNgPreviews 张：从新往旧数，超出的把大图放掉（缩略图与检查项留着）
    int nKept = 0;
    for (qsizetype i = m_vecEntries.size() - 1; i >= 0; --i) {   // 20260929 ZJH 从新往旧数；下标与容器同型
        if (m_vecEntries[i].imgPreview.isNull()) continue;       // 20261031 ZJH 没大图的跳过
        if (++nKept > m_nNgPreviews) m_vecEntries[i].imgPreview = QImage();  // 20261031 ZJH 超出张数的放掉大图
    }
    emit changed();  // 20261031 ZJH 通知界面重摆
    // 20261031 ZJH 入账超过 50 毫秒记警告，带上有没有图、是不是 NG
    if (timer.elapsed() > 50) QZ_LOGW("HistoryStore", QStringLiteral("入账耗时 %1 ms（有图 %2，NG %3）").arg(timer.elapsed()).arg(pSrc != nullptr).arg(bNg));
}

// 20261031 ZJH 全部台账，最新在前
QVector<HistoryEntry> HistoryStore::entries() const {
    QVector<HistoryEntry> out;  // 20261031 ZJH 交回的拷贝
    out.reserve(m_vecEntries.size());  // 20261031 ZJH 按条数预留
    for (qsizetype i = m_vecEntries.size() - 1; i >= 0; --i) out.push_back(m_vecEntries[i]);   // 20260929 ZJH 最新在前
    return out;                        // 20261031 ZJH 交回最新在前的台账拷贝
}

// 20261031 ZJH 只含 NG 的台账（不含被停止的），最新在前
QVector<HistoryEntry> HistoryStore::ngEntries() const {
    QVector<HistoryEntry> out;  // 20261031 ZJH 交回的拷贝
    for (qsizetype i = m_vecEntries.size() - 1; i >= 0; --i) {   // 20260929 ZJH 最新在前
        const HistoryEntry& e = m_vecEntries[i];                 // 20261031 ZJH 当前这条
        if (!e.bOk && !e.bAborted) out.push_back(e);             // 20261031 ZJH 不合格且不是被停止的才收
    }
    return out;  // 20261031 ZJH 交回只含 NG 件的拷贝，最新在前
}

// 20261031 ZJH 按工位名与运行序号找一条，找不到返回空指针
const HistoryEntry* HistoryStore::find(const QString& strStation, quint64 nRunSeq) const {
    // 20261031 ZJH 逐条比对，命中就交回它的地址
    for (const HistoryEntry& e : m_vecEntries) if (e.strStation == strStation && e.nRunSeq == nRunSeq) return &e;
    return nullptr;  // 20261031 ZJH 没找到
}

// 20261031 ZJH 清空台账与 OK 缩略图节流记录，并通知界面
void HistoryStore::clear() {
    m_vecEntries.clear();  // 20261031 ZJH 清台账
    m_mapLastOkThumbMs.clear();  // 20261031 ZJH 清各工位上一张 OK 缩略图的时刻
    emit changed();              // 20261031 ZJH 通知界面重摆
}

}
