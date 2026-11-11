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
    bool bThumbThisTime = false;   // 20261111 ZJH 这一件主路按规则做了缩略图（NG 必做；OK 过了节流）——各路沿用同一个决定，不各自再节流
    if (pSrc && m_fnThumb) {                 // 20261031 ZJH 有像素且有缩图函数才做图
        if (bNg) {  // 20261031 ZJH NG 件
            bThumbThisTime = true;  // 20261111 ZJH NG：各路也做
            // NG 一定做：缩略图 + 回看大图（要看的就是它）
            e.imgPreview = m_fnThumb(*pSrc, kPreviewSide);
            // 20261031 ZJH 缩略图从回看大图再缩一次，大图为空则缩略图也空
            e.imgThumb = e.imgPreview.isNull() ? QImage() : e.imgPreview.scaled(kThumbSide, kThumbSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        } else {  // 20261031 ZJH OK 件
            // OK 按工位节流：线速高时不做每件，主线程不能被缩略图拖住
            qint64& nLast = m_mapLastOkThumbMs[e.strStation];
            if (nLast == 0 || e.nTsMs - nLast >= m_nOkThumbIntervalMs) {  // 20261031 ZJH 这个工位第一张，或离上一张够久才做
                e.imgThumb = m_fnThumb(*pSrc, kThumbSide);                // 20261031 ZJH 做一张缩略图
                bThumbThisTime = true;   // 20261111 ZJH 主路做了：各路也做
                nLast = e.nTsMs;  // 20261031 ZJH 记下这一张的时刻
            }
        }
    }
    // 20261111 ZJH 多路工位：拆成各路，每一路按与主路同样的规则留缩略图 / 回看大图（NG 一定做；OK 沿用主路这一件的节流结论）。拆法由注入的函数给
    // （运行画面网格同一个 recordViewForTile），这里只管把各路的图缩成小图。像素来源与主路同一个优先级：显示出口的缩小图，没有才用原帧
    if (m_fnSplit && m_fnThumb) {
        const QVector<HistoryRouteSource> vecSrc = m_fnSplit(view);   // 20261111 ZJH 各路的记录视图
        if (vecSrc.size() >= 2) {   // 20261111 ZJH 两路及以上才算多路；单路不留
            e.vecRoutes.reserve(vecSrc.size());   // 20261111 ZJH 按路数预留
            for (const HistoryRouteSource& src : vecSrc) {   // 20261111 ZJH 逐路
                HistoryRouteImage ri;   // 20261111 ZJH 这一路的小图
                ri.strLabel = src.strLabel;   // 20261111 ZJH 路名
                if (src.view.pReduced == view.pReduced && src.view.pFrame == view.pFrame) {   // 20261111 ZJH 这一路用的就是主路那张像素：直接沿用主路的图（隐式共享，不重复缩）
                    ri.imgThumb = e.imgThumb;       // 20261111 ZJH 沿用主路缩略图
                    ri.imgPreview = e.imgPreview;   // 20261111 ZJH 沿用主路回看大图
                } else {   // 20261111 ZJH 别的路：取它自己的像素来源
                    const HalconCpp::HImage* pRouteSrc = nullptr;   // 20261111 ZJH 这一路的像素来源
                    if (src.view.pReduced && src.view.pReduced->hoImage.IsInitialized()) pRouteSrc = &src.view.pReduced->hoImage;   // 20261111 ZJH 优先显示出口缩过的
                    else if (src.view.pFrame && src.view.pFrame->hoImage.IsInitialized()) pRouteSrc = &src.view.pFrame->hoImage;   // 20261111 ZJH 没缩过就用原帧
                    if (pRouteSrc && bNg) {   // 20261111 ZJH NG：回看大图 + 由它缩的缩略图
                        ri.imgPreview = m_fnThumb(*pRouteSrc, kPreviewSide);   // 20261111 ZJH 回看大图
                        ri.imgThumb = ri.imgPreview.isNull() ? QImage() : ri.imgPreview.scaled(kThumbSide, kThumbSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);   // 20261111 ZJH 缩略图
                    } else if (pRouteSrc && bThumbThisTime) {   // 20261111 ZJH OK：主路这一件做了缩略图，这一路也做
                        ri.imgThumb = m_fnThumb(*pRouteSrc, kThumbSide);   // 20261111 ZJH 缩略图
                    }
                }
                e.vecRoutes.push_back(std::move(ri));   // 20261111 ZJH 收下这一路
            }
        }
    }
    m_vecEntries.push_back(e);  // 20261031 ZJH 入账（最旧在前）
    while (m_vecEntries.size() > m_nCapacity) m_vecEntries.removeFirst();  // 20261031 ZJH 超容量从最旧的丢
    // 20260915 ZJH 回看大图只留最近 nNgPreviews 张：从新往旧数，超出的把大图放掉（缩略图与检查项留着）
    // 20261111 ZJH 评审：预算按「张数」计——多路件每路一张，N 路件占 N 张，全台账的大图总数不超过 nNgPreviews（最新的先保；一件放不下时保它靠前的几路）
    int nUsed = 0;   // 20261111 ZJH 已经占用的大图张数
    for (qsizetype i = m_vecEntries.size() - 1; i >= 0; --i) {   // 20260929 ZJH 从新往旧数；下标与容器同型
        HistoryEntry& entry = m_vecEntries[i];   // 20261111 ZJH 这一件
        bool bRoutePreview = false;   // 20261111 ZJH 各路里有没有留着大图的（没有就当单路件按主路大图算）
        for (const HistoryRouteImage& ri : entry.vecRoutes) bRoutePreview = bRoutePreview || !ri.imgPreview.isNull();
        if (!bRoutePreview) {   // 20261111 ZJH 单路件（或各路都没大图）：主路大图占一张
            if (entry.imgPreview.isNull()) continue;   // 20261031 ZJH 没大图的跳过
            if (nUsed < m_nNgPreviews) ++nUsed;        // 20261111 ZJH 预算还够：留下，占一张
            else entry.imgPreview = QImage();          // 20261031 ZJH 超出张数的放掉大图
            continue;                                  // 20261111 ZJH 下一件
        }
        bool bAnyKept = false;   // 20261111 ZJH 这一件有没有路的大图留下来
        for (HistoryRouteImage& ri : entry.vecRoutes) {   // 20261111 ZJH 多路件：逐路占一张（第一路 = 主路，与主路大图共用同一份像素，不重复计）
            if (ri.imgPreview.isNull()) continue;   // 20261111 ZJH 这一路没大图
            if (nUsed < m_nNgPreviews) { ++nUsed; bAnyKept = true; }   // 20261111 ZJH 预算还够：留下，占一张
            else ri.imgPreview = QImage();   // 20261111 ZJH 超出：这一路的大图放掉（缩略图留着）
        }
        if (!bAnyKept) entry.imgPreview = QImage();   // 20261111 ZJH 一路都没留下：主路大图（与某一路共用像素）也放掉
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
