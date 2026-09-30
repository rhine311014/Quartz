// 20260915 ZJH M3-T4：历史台账（见 HistoryStore.h 头注）
#include "HistoryStore.h"
#include "Thumbnail.h"

#include <HalconCpp.h>
#include <QDateTime>
#include <QElapsedTimer>
#include "Logger.h"   // 20260915 ZJH 入账耗时诊断

namespace quartz::ui {

namespace {
constexpr int kThumbSide = 160;
constexpr int kPreviewSide = 640;
}

HistoryStore::HistoryStore(int nCapacity, int nNgPreviews, QObject* pParent)
    : QObject(pParent), m_nCapacity(nCapacity < 1 ? 1 : nCapacity), m_nNgPreviews(nNgPreviews < 0 ? 0 : nNgPreviews),
      m_fnThumb([](const HalconCpp::HImage& ho, int nSide) { return thumbnailOf(ho, nSide); }),
      m_fnClock([] { return QDateTime::currentMSecsSinceEpoch(); }) {}

void HistoryStore::onRecord(const quartz::ui::RecordView& view) {
    QElapsedTimer timer;
    timer.start();
    HistoryEntry e;
    e.strStation = view.strStation;
    e.nRunSeq = view.nRunSeq;
    e.nPartNo = view.pFrame ? view.pFrame->nPartNo : 0;
    e.nTsMs = m_fnClock ? m_fnClock() : QDateTime::currentMSecsSinceEpoch();
    e.bOk = view.bOk;
    e.bAborted = view.bAborted;
    e.nLatencyUs = view.nLatencyUs;
    e.pDisplay = view.pDisplay;
    // 20260915 ZJH 像素来源：优先显示出口的缩小图（小、便宜），没有就用原帧；两者都没有这一条就没有图
    const HalconCpp::HImage* pSrc = nullptr;
    if (view.pReduced && view.pReduced->hoImage.IsInitialized()) pSrc = &view.pReduced->hoImage;
    else if (view.pFrame && view.pFrame->hoImage.IsInitialized()) pSrc = &view.pFrame->hoImage;
    const bool bNg = !e.bOk && !e.bAborted;
    if (pSrc && m_fnThumb) {
        if (bNg) {
            // NG 一定做：缩略图 + 回看大图（要看的就是它）
            e.imgPreview = m_fnThumb(*pSrc, kPreviewSide);
            e.imgThumb = e.imgPreview.isNull() ? QImage() : e.imgPreview.scaled(kThumbSide, kThumbSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        } else {
            // OK 按工位节流：线速高时不做每件，主线程不能被缩略图拖住
            qint64& nLast = m_mapLastOkThumbMs[e.strStation];
            if (nLast == 0 || e.nTsMs - nLast >= m_nOkThumbIntervalMs) {
                e.imgThumb = m_fnThumb(*pSrc, kThumbSide);
                nLast = e.nTsMs;
            }
        }
    }
    m_vecEntries.push_back(e);
    while (m_vecEntries.size() > m_nCapacity) m_vecEntries.removeFirst();
    // 20260915 ZJH 回看大图只留最近 nNgPreviews 张：从新往旧数，超出的把大图放掉（缩略图与检查项留着）
    int nKept = 0;
    for (qsizetype i = m_vecEntries.size() - 1; i >= 0; --i) {   // 20260929 ZJH 从新往旧数；下标与容器同型
        if (m_vecEntries[i].imgPreview.isNull()) continue;
        if (++nKept > m_nNgPreviews) m_vecEntries[i].imgPreview = QImage();
    }
    emit changed();
    if (timer.elapsed() > 50) QZ_LOGW("HistoryStore", QStringLiteral("入账耗时 %1 ms（有图 %2，NG %3）").arg(timer.elapsed()).arg(pSrc != nullptr).arg(bNg));
}

QVector<HistoryEntry> HistoryStore::entries() const {
    QVector<HistoryEntry> out;
    out.reserve(m_vecEntries.size());
    for (qsizetype i = m_vecEntries.size() - 1; i >= 0; --i) out.push_back(m_vecEntries[i]);   // 20260929 ZJH 最新在前
    return out;
}

QVector<HistoryEntry> HistoryStore::ngEntries() const {
    QVector<HistoryEntry> out;
    for (qsizetype i = m_vecEntries.size() - 1; i >= 0; --i) {   // 20260929 ZJH 最新在前
        const HistoryEntry& e = m_vecEntries[i];
        if (!e.bOk && !e.bAborted) out.push_back(e);
    }
    return out;
}

const HistoryEntry* HistoryStore::find(const QString& strStation, quint64 nRunSeq) const {
    for (const HistoryEntry& e : m_vecEntries) if (e.strStation == strStation && e.nRunSeq == nRunSeq) return &e;
    return nullptr;
}

void HistoryStore::clear() {
    m_vecEntries.clear();
    m_mapLastOkThumbMs.clear();
    emit changed();
}

}
